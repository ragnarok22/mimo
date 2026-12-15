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


class VoiceError(Exception):
    """A diagnostic safe to display, without transcripts, server URLs or secrets."""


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
    return VoiceError(f"Assist failed ({code}). Check the pipeline in Home Assistant.")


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
        trace = aiohttp.TraceConfig()
        trace.on_request_redirect.append(reject_redirect)
        timeout = aiohttp.ClientTimeout(total=40, sock_connect=8)
        async with aiohttp.ClientSession(timeout=timeout, trace_configs=[trace]) as session:
            self.session = session
            delay = 1
            while True:
                try:
                    url = self.config.url / "api/websocket"
                    async with session.ws_connect(url, heartbeat=20) as ws:
                        await self._authenticate(ws)
                        delay = 1
                        await self._receive(ws)
                except (aiohttp.ClientError, OSError, ValueError, TypeError, TimeoutError) as exc:
                    LOG.warning("Home Assistant connection failed (%s).", type(exc).__name__)
                LOG.warning("Disconnected. Retrying in %ss.", delay)
                await asyncio.sleep(delay)
                delay = min(30, delay * 2)

    async def _authenticate(self, ws):
        async with asyncio.timeout(10):
            if (await ws.receive_json()).get("type") != "auth_required":
                raise VoiceError("Unexpected Home Assistant handshake.")
            await ws.send_json({"type": "auth", "access_token": self.config.token})
            if (await ws.receive_json()).get("type") != "auth_ok":
                raise VoiceError("Authentication failed. Check the Home Assistant token.")

    async def _receive(self, ws):
        self.ws = ws
        self.emit("+")
        LOG.info("Connected to Assist. Tap the face or press Space to speak.")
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
            if op == ord("S"):
                await self.stop()
                if not self.ws or self.ws.closed:
                    self.emit("-")
                    continue
                self.audio.volume(value)
                self.turn = turn
                self.run_id += 2  # Reserve the next id for unsubscribe_events.
                self.events = asyncio.Queue(maxsize=128)
                self.task = asyncio.create_task(self._turn(self.ws, self.run_id, turn, self.events))
            elif op == ord("X") and self.turn == turn:
                await self.stop()
            elif op == ord("V"):
                self.audio.volume(value)

    async def _turn(self, ws, run_id, turn, events):
        request = {
            "id": run_id,
            "type": "assist_pipeline/run",
            "start_stage": "stt",
            "end_stage": "tts",
            "input": {"sample_rate": SAMPLE_RATE},
            "timeout": 60,
        }
        if self.config.pipeline:
            request["pipeline"] = self.config.pipeline

        def level(value):
            if self.events is events:
                self.emit("A", turn, value)

        try:
            async with asyncio.timeout(65):
                await ws.send_json(request)
                path = await self._pipeline(ws, turn, events)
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
            if not ws.closed:
                with contextlib.suppress(aiohttp.ClientError, OSError, TimeoutError):
                    async with asyncio.timeout(1):
                        await ws.send_json(
                            {"id": run_id + 1, "type": "unsubscribe_events", "subscription": run_id}
                        )

    async def _pipeline(self, ws, turn, events):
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
                        raise pipeline_error(msg.get("error", {}))
                    if msg["type"] != "event":
                        continue
                    event = msg["event"]
                    kind = event["type"]
                    data = event.get("data") or {}
                    if kind == "error":
                        raise pipeline_error(data)
                    if kind == "run-start" and handler is None:
                        handler = bytes([data["runner_data"]["stt_binary_handler_id"]])
                        capture_deadline.reschedule(
                            asyncio.get_running_loop().time() + CAPTURE_TIMEOUT
                        )
                        mic.enter_context(self.audio.capture(enqueue))
                    if handler and kind in ("stt-vad-end", "stt-end", "intent-start", "tts-start"):
                        mic.close()
                        capture_deadline.reschedule(None)
                        if kind == "stt-vad-end":
                            await ws.send_bytes(handler)
                        handler = None
                        self.emit("T", turn)
                    if kind == "intent-end":
                        silent_reply = True
                    elif kind == "tts-start":
                        silent_reply = False
                    elif kind == "tts-end":
                        path = data["tts_output"]["url"]
                    elif kind == "run-end":
                        if not path and not silent_reply:
                            raise VoiceError("Assist ended before completing the request.")
                        return path
