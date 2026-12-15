"""Home Assistant Assist WebSocket client. All transport and UI events run on one loop."""

import asyncio
import contextlib
import logging
import re
from dataclasses import dataclass, field

import aiohttp
import miniaudio
from yarl import URL

from .audio import SAMPLE_RATE

LOG = logging.getLogger("mimo")
MAX_AUDIO = 16 * 1024 * 1024
CAPTURE_TIMEOUT = 20
WAKE_TIMEOUT = 300
QUIET_END = {
    "wake-word-timeout",
    "wake_word_detection_aborted",
    "no_wake_word",
    "timeout",
}


# Wire values shared with mimo::Mark. Send events only, never transcripts.
MARKS = {
    "stt-vad-end": 0,
    "stt-end": 1,
    "intent-start": 2,
    "intent-end": 3,
    "tts-start": 4,
    "tts-end": 5,
}


class VoiceError(Exception):
    """A diagnostic safe to display, without transcripts, server URLs or secrets."""


class RunRejected(VoiceError):
    """Home Assistant rejected the request before registering a subscription."""


@dataclass(frozen=True)
class Config:
    url: URL
    token: str = field(repr=False)
    pipeline: str = ""

    def __post_init__(self):
        if (
            self.url.scheme not in {"http", "https"}
            or not self.url.host
            or self.url.user is not None
            or self.url.password is not None
            or self.url.path != "/"
            or self.url.query_string
            or self.url.fragment
        ):
            raise ValueError("Use a Home Assistant base URL")
        if not self.token:
            raise ValueError("Missing Home Assistant token")


async def reject_redirect(*_):
    # Do not send the authentication message to a redirected WebSocket.
    raise VoiceError("Use the final Home Assistant URL, without redirects.")


async def download(session, base, path):
    url = base.join(URL(path))
    if (
        url.origin() != base.origin()
        or url.user is not None
        or url.password is not None
        or not url.path.startswith("/api/tts_proxy/")
    ):
        raise VoiceError("Unexpected Assist audio URL. Check the Home Assistant URL.")
    # HA's TTS proxy provides a short-lived URL. No Authorization header is needed.
    async with session.get(url, allow_redirects=False) as response:
        if response.status != 200:
            raise VoiceError(f"Could not fetch speech (HTTP {response.status}).")
        audio = bytearray()
        async for chunk in response.content.iter_chunked(65536):
            if len(audio) + len(chunk) > MAX_AUDIO:
                raise VoiceError("Speech exceeds the 16 MiB desktop limit.")
            audio.extend(chunk)
        if not audio:
            raise VoiceError("Empty speech response.")
        return bytes(audio)


def pipeline_error(data):
    code = data.get("code", "")
    if not isinstance(code, str) or not re.fullmatch(r"[a-z0-9_-]{1,64}", code):
        code = "unknown"
    if code in {"wake-engine-missing", "wake-provider-missing"}:
        return VoiceError(
            f"Assist failed ({code}). Select a wake word provider in Home Assistant "
            "and run 'make voice-check'. Push-to-talk is still available."
        )
    if code == "validation-error":
        # HA rejects an incomplete pipeline before opening the audio stream.
        # Match known reasons without logging arbitrary server text or transcripts.
        message = data.get("message")
        for stage in ("speech-to-text", "text-to-speech"):
            if message == f"the pipeline does not support {stage}":
                return VoiceError(
                    f"Assist failed ({code}). The selected assistant lacks {stage}. "
                    "Configure it in Home Assistant → Settings → Voice assistants "
                    "or run 'make voice-check' to inspect the selection."
                )
        return VoiceError(
            f"Assist failed ({code}). Run 'make voice-check' to check the selected "
            "assistant's speech-to-text and text-to-speech settings."
        )
    if code == "pipeline-not-found":
        return VoiceError(
            "Assist failed (pipeline-not-found). Run 'make voice-check' "
            "and update the pipeline ID in voice.local.toml."
        )
    return VoiceError(f"Assist failed ({code}). Check the pipeline in Home Assistant.")


@contextlib.asynccontextmanager
async def connection(config):
    trace = aiohttp.TraceConfig()
    trace.on_request_redirect.append(reject_redirect)
    timeout = aiohttp.ClientTimeout(total=40, sock_connect=8)
    async with (
        aiohttp.ClientSession(timeout=timeout, trace_configs=[trace]) as session,
        session.ws_connect(config.url / "api/websocket", heartbeat=20) as ws,
    ):
        async with asyncio.timeout(10):
            if (await ws.receive_json()).get("type") != "auth_required":
                raise VoiceError("Unexpected Home Assistant handshake.")
            await ws.send_json({"type": "auth", "access_token": config.token})
            if (await ws.receive_json()).get("type") != "auth_ok":
                raise VoiceError("Authentication failed. Check the Home Assistant token.")
        yield session, ws


async def list_pipelines(config):
    """Read Assist settings without subscribing, opening audio or running an intent."""
    try:
        async with asyncio.timeout(15), connection(config) as (_, ws):
            await ws.send_json({"id": 1, "type": "assist_pipeline/pipeline/list"})
            reply = await ws.receive_json()
            if reply.get("type") != "result" or reply.get("id") != 1 or not reply.get("success"):
                raise VoiceError("Home Assistant refused to list Assist pipelines. Check access.")
            result = reply["result"]
            pipelines = result["pipelines"]
            if not isinstance(pipelines, list) or not all(
                isinstance(item, dict)
                and isinstance(item.get("id"), str)
                and isinstance(item.get("name"), str)
                for item in pipelines
            ):
                raise VoiceError("Unexpected Assist pipeline list.")
            return result["preferred_pipeline"], pipelines
    except (
        aiohttp.ClientError,
        OSError,
        ValueError,
        TypeError,
        AttributeError,
        KeyError,
    ) as exc:
        raise VoiceError(f"Cannot inspect Assist pipelines ({type(exc).__name__}).") from None


class Assist:
    def __init__(self, config, audio, emit):
        self.config = config
        self.audio = audio
        self.emit = emit
        self.ws = None
        self.task = None
        self.events = None
        self.run_id = 0
        self.turn = 0

    async def connect(self):
        delay = 1
        while True:
            try:
                async with connection(self.config) as (self.session, ws):
                    delay = 1
                    await self._receive(ws)
            except (
                aiohttp.ClientError,
                OSError,
                ValueError,
                TypeError,
                TimeoutError,
            ) as exc:
                LOG.warning("Home Assistant connection failed (%s).", type(exc).__name__)
            LOG.warning("Disconnected. Retrying in %ss.", delay)
            await asyncio.sleep(delay)
            delay = min(30, delay * 2)

    async def _receive(self, ws):
        self.ws = ws
        self.emit("+")
        LOG.info("Connected. Space to speak. W streams microphone audio to HA for wake detection.")
        try:
            async for frame in ws:
                if frame.type != aiohttp.WSMsgType.TEXT:
                    continue
                msg = frame.json()
                if self.events is None or msg.get("id") != self.run_id:
                    continue
                # Ignore streaming text. Do not block disconnect detection on a full queue.
                if msg.get("type") == "event" and msg["event"]["type"] == "intent-progress":
                    continue
                if self.events.full():
                    raise ConnectionError("Assist queue overflow")
                self.events.put_nowait(msg)
        finally:
            self.ws = None
            self.emit("-")
            await self.stop()

    async def stop(self):
        if self.task:
            task, self.task = self.task, None
            task.cancel()
            await asyncio.gather(task, return_exceptions=True)

    async def controls(self, reader):
        while True:
            try:
                op, turn, value = await reader.readexactly(3)
            except (asyncio.IncompleteReadError, ConnectionError):
                return
            if op in (ord("S"), ord("W")):
                await self.stop()
                if not self.ws or self.ws.closed:
                    self.emit("-")
                    continue
                self.audio.volume(value)
                self.turn = turn
                self.run_id += 2  # Reserve the next id for unsubscribe_events.
                self.events = asyncio.Queue(maxsize=128)
                self.task = asyncio.create_task(
                    self._turn(self.ws, self.run_id, turn, self.events, op == ord("W"))
                )
            elif op == ord("X") and self.turn == turn:
                await self.stop()
            elif op == ord("V"):
                self.audio.volume(value)

    async def _turn(self, ws, run_id, turn, events, wake):
        timeout = 60 + (WAKE_TIMEOUT if wake else 0)
        request = {
            "id": run_id,
            "type": "assist_pipeline/run",
            "start_stage": "wake_word" if wake else "stt",
            "end_stage": "tts",
            "input": {"sample_rate": SAMPLE_RATE},
            "timeout": timeout,
        }
        if wake:
            request["input"].update(timeout=WAKE_TIMEOUT, audio_seconds_to_buffer=1)
        if self.config.pipeline:
            request["pipeline"] = self.config.pipeline

        def level(value):
            if self.events is events:
                self.emit("A", turn, value)

        rejected = False
        try:
            async with asyncio.timeout(timeout + 5):
                await ws.send_json(request)
                path = await self._pipeline(ws, turn, events, wake)
            if path:
                data = await download(self.session, self.config.url, path)
                async with asyncio.timeout(180):
                    await self.audio.play(data, level)
            self.emit("D", turn)
        except (
            VoiceError,
            miniaudio.MiniaudioError,
            aiohttp.ClientError,
            OSError,
            KeyError,
            TypeError,
            ValueError,
            RuntimeError,
        ) as exc:
            if isinstance(exc, VoiceError):
                rejected = isinstance(exc, RunRejected)
                LOG.error("%s", exc)
            elif isinstance(exc, TimeoutError):
                LOG.error("Voice timed out. Check microphone access and the Assist pipeline.")
            elif isinstance(exc, miniaudio.MiniaudioError):
                LOG.error("Audio failed. Check microphone permission, devices and TTS format.")
            else:
                LOG.error("Voice turn failed (%s).", type(exc).__name__)
            self.emit("E", turn)
        finally:
            if self.events is events:
                self.events = None
            if not rejected and not ws.closed:
                with contextlib.suppress(aiohttp.ClientError, OSError, TimeoutError):
                    async with asyncio.timeout(1):
                        await ws.send_json(
                            {
                                "id": run_id + 1,
                                "type": "unsubscribe_events",
                                "subscription": run_id,
                            }
                        )

    async def _pipeline(self, ws, turn, events, waiting):
        """Order PCM and HA events together. A cancelled turn owns its own queue."""
        handler = None
        path = None
        silent_reply = False
        with contextlib.ExitStack() as mic:

            def enqueue(chunk):
                if handler and events.qsize() < 100:
                    events.put_nowait(chunk)

            async with asyncio.timeout(None) as capture_deadline:
                while True:
                    msg = await events.get()
                    if isinstance(msg, bytes):
                        if handler:
                            await ws.send_bytes(handler + msg)
                        continue
                    if msg["type"] == "result" and not msg.get("success"):
                        raise RunRejected(str(pipeline_error(msg.get("error", {}))))
                    if msg["type"] != "event":
                        continue
                    event = msg["event"]
                    kind = event["type"]
                    data = event.get("data") or {}
                    if kind == "error":
                        if waiting and data.get("code") in QUIET_END:
                            return None
                        raise pipeline_error(data)
                    if kind == "run-start" and handler is None:
                        handler = bytes([data["runner_data"]["stt_binary_handler_id"]])
                        if not waiting:
                            capture_deadline.reschedule(
                                asyncio.get_running_loop().time() + CAPTURE_TIMEOUT
                            )
                        mic.enter_context(self.audio.capture(enqueue))
                    # HA can finish the wake stage without a detection. An empty
                    # wake_word_output must not wake the UI or start a new run.
                    if (
                        waiting
                        and handler
                        and (
                            (kind == "wake_word-end" and data.get("wake_word_output"))
                            or kind == "stt-start"
                        )
                    ):
                        waiting = False
                        capture_deadline.reschedule(
                            asyncio.get_running_loop().time() + CAPTURE_TIMEOUT
                        )
                        self.emit("L", turn)
                    if handler and kind in (
                        "stt-vad-end",
                        "stt-end",
                        "intent-start",
                        "tts-start",
                    ):
                        mic.close()
                        capture_deadline.reschedule(None)
                        if kind == "stt-vad-end":
                            await ws.send_bytes(handler)
                        handler = None
                        self.emit("T", turn)
                    if kind in MARKS:
                        self.emit("M", turn, MARKS[kind])
                    if kind == "intent-end":
                        silent_reply = True
                    elif kind == "tts-start":
                        silent_reply = False
                    elif kind == "tts-end":
                        path = data["tts_output"]["url"]
                    elif kind == "run-end":
                        if waiting:
                            return None
                        if not path and not silent_reply:
                            raise VoiceError("Assist ended before completing the request.")
                        return path
