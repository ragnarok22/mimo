"""One Assist subscription and its ordered stream of PCM and server events."""

import asyncio
import contextlib
import re

import aiohttp

from .audio import SAMPLE_RATE
from .transport import VoiceError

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


class RunRejected(VoiceError):
    """Home Assistant rejected the request before registering a subscription."""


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


class PipelineRun:
    def __init__(self, run_id, turn, wake):
        self.id = run_id
        self.turn = turn
        self.wake = wake
        self.events = asyncio.Queue(maxsize=128)

    def accept(self, msg):
        if msg.get("id") != self.id:
            return
        # Streaming text cannot block disconnect detection or displace a control event.
        if msg.get("type") == "event" and msg["event"]["type"] == "intent-progress":
            return
        if self.events.full():
            raise ConnectionError("Assist queue overflow")
        self.events.put_nowait(msg)

    async def unsubscribe(self, ws):
        if ws.closed:
            return
        with contextlib.suppress(aiohttp.ClientError, OSError, TimeoutError):
            async with asyncio.timeout(1):
                await ws.send_json(
                    {"id": self.id + 1, "type": "unsubscribe_events", "subscription": self.id}
                )

    async def run(self, ws, pipeline, audio, emit):
        timeout = 60 + (WAKE_TIMEOUT if self.wake else 0)
        request = {
            "id": self.id,
            "type": "assist_pipeline/run",
            "start_stage": "wake_word" if self.wake else "stt",
            "end_stage": "tts",
            "input": {"sample_rate": SAMPLE_RATE},
            "timeout": timeout,
        }
        if self.wake:
            request["input"].update(timeout=WAKE_TIMEOUT, audio_seconds_to_buffer=1)
        if pipeline:
            request["pipeline"] = pipeline

        async with asyncio.timeout(timeout + 5):
            await ws.send_json(request)
            return await self._stream(ws, audio, emit)

    async def _stream(self, ws, audio, emit):
        waiting = self.wake
        handler = None
        path = None
        silent_reply = False
        with contextlib.ExitStack() as mic:

            def enqueue(chunk):
                if handler and self.events.qsize() < 100:
                    self.events.put_nowait(chunk)

            async with asyncio.timeout(None) as capture_deadline:

                def start_deadline():
                    capture_deadline.reschedule(asyncio.get_running_loop().time() + CAPTURE_TIMEOUT)

                while True:
                    msg = await self.events.get()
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
                            start_deadline()
                        mic.enter_context(audio.capture(enqueue))
                    # An empty wake_word_output is a quiet end, not a detection.
                    detected = kind == "wake_word-end" and data.get("wake_word_output")
                    if waiting and handler and (detected or kind == "stt-start"):
                        waiting = False
                        start_deadline()
                        emit("L", self.turn)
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
                        emit("T", self.turn)
                    if kind in MARKS:
                        emit("M", self.turn, MARKS[kind])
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
