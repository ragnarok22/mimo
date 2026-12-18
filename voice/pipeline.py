"""One Assist subscription and its ordered stream of PCM and server events."""

import asyncio
import contextlib
import re

import aiohttp

from .audio import SAMPLE_RATE
from .timing import TurnTiming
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
    def __init__(self, run_id, turn, wake, conversation_id=None):
        self.previous_id = conversation_id
        self.completed_intent = False
        self.conversation_id = None
        self.id = run_id
        self.turn = turn
        self.wake = wake
        self.events = asyncio.Queue(maxsize=128)
        self.timing = TurnTiming()
        self._stream_signalled = False

    def accept(self, msg):
        if msg.get("id") != self.id:
            return
        # Keep one audio-ready signal. Text deltas must never fill the control queue.
        if msg.get("type") == "event" and msg["event"]["type"] == "intent-progress":
            data = msg["event"].get("data") or {}
            delta = data.get("chat_log_delta")
            if isinstance(delta, dict) and delta.get("role") == "tool_result":
                self.timing.mark("tool-result")
            if self._stream_signalled or data.get("tts_start_streaming") is not True:
                return
            self._stream_signalled = True
            msg = {"type": "event", "event": {"type": "intent-progress"}}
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

    async def run(self, ws, pipeline, audio, emit, speak):
        timeout = 60 + (WAKE_TIMEOUT if self.wake else 0)
        request = {
            "id": self.id,
            "type": "assist_pipeline/run",
            "start_stage": "wake_word" if self.wake else "stt",
            "end_stage": "tts",
            "input": {"sample_rate": SAMPLE_RATE},
            "timeout": timeout,
        }
        if self.previous_id:
            request["conversation_id"] = self.previous_id
        if self.wake:
            request["input"].update(timeout=WAKE_TIMEOUT, audio_seconds_to_buffer=1)
        if pipeline:
            request["pipeline"] = pipeline

        async with asyncio.timeout(timeout + 5):
            await ws.send_json(request)
            await self._stream(ws, audio, emit, speak)

    async def _stream(self, ws, audio, emit, speak):
        waiting = self.wake
        handler = None
        stream_path = None
        started = False
        complete = False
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
                            return
                        raise pipeline_error(data)
                    if kind in ("run-start", "intent-end"):
                        output = data if kind == "run-start" else data.get("intent_output")
                        if isinstance(output, dict):
                            token = output.get("conversation_id")
                            if isinstance(token, str) and 0 < len(token) <= 256 and token.isprintable():
                                self.conversation_id = token
                    if kind == "run-start" and handler is None:
                        output = data.get("tts_output") or {}
                        if output.get("stream_response") is True:
                            stream_path = output.get("url")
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
                        self.timing.mark(kind)
                        emit("M", self.turn, MARKS[kind])
                    if (
                        kind == "intent-progress"
                        and stream_path
                        and not started
                        and not waiting
                        and handler is None
                    ):
                        speak(stream_path)
                        started = True
                    elif kind == "intent-end":
                        self.completed_intent = True
                        if isinstance(data.get("processed_locally"), bool):
                            self.timing.local = data["processed_locally"]
                        complete = not started  # Actions may finish without a spoken reply.
                    elif kind == "tts-start":
                        complete = False
                    elif kind == "tts-end" and not waiting:
                        if not started:
                            speak(data["tts_output"]["url"])
                            started = True
                        complete = True
                    elif kind == "run-end":
                        if not waiting and not complete:
                            raise VoiceError("Assist ended before completing the request.")
                        return
