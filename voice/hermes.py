"""Desktop-only Hermes provider using configured remote STT and TTS."""

import asyncio
import io
import json
import logging
import math
import struct
import wave
from dataclasses import dataclass, field

import aiohttp
from yarl import URL

from .transport import MAX_AUDIO, VoiceError

LOG = logging.getLogger("mimo")
RATE = 16000
FRAME = 640  # 20 ms, mono signed little-endian PCM
MAX_JSON = 1024 * 1024


def endpoint(value):
    url = URL(value)
    if (
        not url.host
        or url.user is not None
        or url.password is not None
        or url.query_string
        or url.fragment
        or url.path.rstrip("/") != "/v1"
        or (
            url.scheme != "https"
            and not (
                url.scheme == "http" and url.host in {"127.0.0.1", "::1", "localhost"}
            )
        )
    ):
        raise ValueError("Use HTTPS /v1 or loopback HTTP /v1")
    return URL(str(url).rstrip("/"))


@dataclass(frozen=True)
class HermesConfig:
    chat_url: URL
    audio_url: URL
    chat_key: str = field(repr=False)
    audio_key: str = field(repr=False)
    model: str = "hermes-agent"

    def __post_init__(self):
        for name in ("chat_url", "audio_url"):
            object.__setattr__(self, name, endpoint(getattr(self, name)))
        for key in (self.chat_key, self.audio_key):
            if (
                not key
                or len(key) > 4096
                or not key.isascii()
                or not key.isprintable()
                or any(c.isspace() for c in key)
            ):
                raise ValueError("Invalid Hermes credential")
        if not self.model.strip() or len(self.model) > 128:
            raise ValueError("Invalid Hermes model")


def wav(pcm):
    out = io.BytesIO()
    with wave.open(out, "wb") as f:
        f.setparams((1, 2, RATE, 0, "NONE", ""))
        f.writeframes(pcm)
    return out.getvalue()


async def capture(audio):
    """Bounded local endpointing; no audio is uploaded until speech ends."""
    queue = asyncio.Queue(maxsize=100)
    overflow = False
    accepting = True

    def submit(data):
        nonlocal overflow
        if not accepting:
            return
        if queue.full() or len(data) > FRAME * 10:
            overflow = True
        else:
            queue.put_nowait(data)

    frames = []
    preroll = []
    pending = bytearray()
    voiced = quiet = elapsed = 0
    try:
        with audio.capture(submit):
            async with asyncio.timeout(20):
                while True:
                    pending.extend(await queue.get())
                    if overflow:
                        raise VoiceError("Microphone queue overflow")
                    while len(pending) >= FRAME:
                        frame = bytes(pending[:FRAME])
                        del pending[:FRAME]
                        samples = struct.unpack("<320h", frame)
                        loud = math.sqrt(sum(x * x for x in samples) / 320) >= 350
                        elapsed += 1
                        if not frames and not loud:
                            preroll = (preroll + [frame])[-12:]
                            if elapsed >= 250:
                                raise VoiceError("No speech detected")
                            continue
                        if not frames:
                            frames.extend(preroll)
                        frames.append(frame)
                        voiced += int(loud)
                        quiet = 0 if loud else quiet + 1
                        if quiet >= 35 or len(frames) >= 750:
                            if voiced < 6:
                                raise VoiceError("No speech detected")
                            return wav(b"".join(frames))
    finally:
        accepting = False


class HermesAPI:
    def __init__(self, config):
        self.config = config

    async def request(
        self, method, path, *, audio=False, data=None, body=None, limit=MAX_JSON
    ):
        config = self.config
        base = config.audio_url if audio else config.chat_url
        key = config.audio_key if audio else config.chat_key
        try:
            async with (
                aiohttp.ClientSession(
                    timeout=aiohttp.ClientTimeout(
                        total=120 if method == "POST" else 8, sock_connect=5
                    ),
                    trust_env=False,
                    headers={"Authorization": f"Bearer {key}"},
                ) as session,
                session.request(
                    method, base / path, json=body, data=data, allow_redirects=False
                ) as response,
            ):
                if response.status != 200:
                    raise VoiceError(f"Hermes refused request (HTTP {response.status})")
                result = bytearray()
                async for chunk in response.content.iter_chunked(65536):
                    if len(result) + len(chunk) > limit:
                        raise VoiceError("Hermes response exceeds limit")
                    result.extend(chunk)
                return bytes(result), response.content_type
        except (aiohttp.ClientError, OSError, TimeoutError):
            raise VoiceError("Hermes connection failed or timed out") from None

    async def json(self, method, path, **kwargs):
        data, media = await self.request(method, path, **kwargs)
        try:
            if media != "application/json":
                raise ValueError
            value = json.loads(data)
            if not isinstance(value, dict):
                raise TypeError
            return value
        except (TypeError, ValueError, RecursionError):
            raise VoiceError("Invalid Hermes JSON response") from None

    async def check(self):
        models = (await self.json("GET", "models")).get("data")
        if not isinstance(models, list) or not any(
            isinstance(m, dict) and m.get("id") == self.config.model for m in models
        ):
            raise VoiceError("Hermes model not available")

    async def transcribe(self, recording):
        form = aiohttp.FormData()
        form.add_field("file", recording, filename="mimo.wav", content_type="audio/wav")
        form.add_field("response_format", "json")
        text = (
            await self.json("POST", "audio/transcriptions", audio=True, data=form)
        ).get("text")
        if not isinstance(text, str) or not text.strip() or len(text) > 4096:
            raise VoiceError("No usable transcript")
        return text.strip()

    async def ask(self, text):
        result = await self.json(
            "POST",
            "chat/completions",
            body={
                "model": self.config.model,
                "messages": [{"role": "user", "content": text}],
                "stream": False,
            },
        )
        flags = result.get("hermes")
        flags = flags if isinstance(flags, dict) else {}
        if (
            result.get("error")
            or flags.get("failed") is True
            or flags.get("partial") is True
            or flags.get("completed") is False
            or flags.get("error_code")
        ):
            raise VoiceError("Hermes turn incomplete")
        try:
            choice = result["choices"][0]
            message = choice["message"]
            text = message["content"]
            if (
                choice["finish_reason"] != "stop"
                or message["role"] != "assistant"
                or not isinstance(text, str)
                or not text.strip()
                or len(text) > 4096
            ):
                raise ValueError
        except (KeyError, IndexError, TypeError, ValueError):
            raise VoiceError("Hermes did not return a complete spoken reply") from None
        return text.strip()

    async def speak(self, text):
        data, media = await self.request(
            "POST",
            "audio/speech",
            audio=True,
            body={"input": text, "response_format": "wav"},
            limit=MAX_AUDIO,
        )
        if (
            media not in {"audio/wav", "audio/x-wav", "audio/wave"}
            or not data.startswith(b"RIFF")
            or data[8:12] != b"WAVE"
        ):
            raise VoiceError("Invalid Hermes speech audio")
        return data


class Hermes:
    """Same launcher lifecycle and three-byte wire protocol as Assist."""

    def __init__(self, config, audio, emit, *, recorder=capture):
        self.api = HermesAPI(config)
        self.audio = audio
        self.emit = emit
        self.recorder = recorder
        self.online = False
        self.task = None
        self.active = None

    async def connect(self):
        reported_failure = False
        while True:
            if self.active is None:
                try:
                    await self.api.check()
                    online = True
                except VoiceError as exc:
                    online = False
                    if not reported_failure:
                        LOG.warning(
                            "Hermes discovery failed: %s. Check HERMES_CHAT_URL, HERMES_CHAT_KEY and HERMES_MODEL.",
                            exc,
                        )
                    reported_failure = True
                else:
                    reported_failure = False
                if self.active is None and online != self.online:
                    self.online = online
                    self.emit("+" if online else "-")
                    LOG.info("Hermes %s.", "connected" if online else "disconnected")
            await asyncio.sleep(5)

    async def stop(self):
        self.active = None  # Retire before cancelling; reject queued audio callbacks.
        if self.task is not None:
            task, self.task = self.task, None
            task.cancel()
            await asyncio.gather(task, return_exceptions=True)

    async def controls(self, reader):
        try:
            while True:
                try:
                    op, turn, value = await reader.readexactly(3)
                except (asyncio.IncompleteReadError, ConnectionError):
                    return
                if op == ord("S"):
                    await self.stop()
                    if not self.online:
                        self.emit("-")
                        continue
                    self.audio.volume(min(value, 100))
                    token = object()
                    self.active = (turn, token)
                    self.task = asyncio.create_task(self._turn(turn, token))
                elif op == ord("X") and self.active and self.active[0] == turn:
                    await self.stop()
                elif op == ord("V"):
                    self.audio.volume(min(value, 100))
                elif op == ord("W"):
                    # No wake-word support; never open the microphone for Watch.
                    self.emit("E", turn)
        finally:
            await self.stop()

    async def _turn(self, turn, token):
        def send(op, value=0):
            if self.active == (turn, token):
                self.emit(op, turn, value)

        try:
            recording = await self.recorder(self.audio)
            send("T")
            send("M", 0)
            text = await self.api.transcribe(recording)
            send("M", 1)
            send("M", 2)
            reply = await self.api.ask(text)
            send("M", 3)
            send("M", 4)
            speech = await self.api.speak(reply)
            send("M", 5)
            async with asyncio.timeout(180):
                await self.audio.play(speech, lambda value: send("A", value))
            send("D")
        except VoiceError as exc:
            LOG.warning("Hermes voice turn failed: %s", exc)
            send("E")
        except Exception as exc:  # noqa: BLE001 - contain errors at the audio backend boundary
            # Audio backends can raise native exceptions. Never print upstream content.
            LOG.warning("Hermes voice turn failed (%s)", type(exc).__name__)
            send("E")
        finally:
            if self.active == (turn, token):
                self.active = None
