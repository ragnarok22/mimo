"""Exercise partial TTS responses without a microphone, network service or codec tools."""

import asyncio
import unittest
from unittest.mock import patch

import miniaudio as ma
from aiohttp import web

from tests.voice_fixture import AssistFixture, event, speech
from voice.stream import PLAYBACK_RATE, SpeechSource


class StreamingTests(AssistFixture):
    async def asyncSetUp(self):
        await super().asyncSetUp()
        self.release = asyncio.Event()
        self.addCleanup(self.release.set)
        self.body = speech()

    async def tts(self, request):
        self.audio_requests.append(request.headers.get("Authorization"))
        response = web.StreamResponse(headers={"Content-Type": "audio/wav"})
        await response.prepare(request)
        await response.write(self.body[:6000])
        await self.release.wait()
        try:
            await response.write(self.body[6000:])
            await response.write_eof()
        except ConnectionResetError:
            pass  # The client cancelled playback.
        return response

    async def begin(self, stream=True, url="/api/tts_proxy/test.wav"):
        await self.start()
        self.command("S")
        output = {"url": url, "stream_response": stream}
        ws, rid = await self.begin_turn(tts_output=output)
        await event(ws, rid, "stt-vad-end")
        await event(ws, rid, "stt-end")
        await event(ws, rid, "intent-start")
        await self.frame("T", 1)
        self.assertEqual([await self.frame("M", 1) for _ in range(3)], [0, 1, 2])
        return ws, rid

    async def finish(self, ws, rid):
        await event(ws, rid, "intent-end", processed_locally=False)
        await event(ws, rid, "tts-start")
        await event(ws, rid, "tts-end", tts_output={"url": "/api/tts_proxy/test.wav"})

    async def terminal(self):
        async with asyncio.timeout(3):
            while True:
                op, _, _ = await self.frames.get()
                if op not in ("M", "A"):
                    return op

    async def test_stream_before_intent_end_single_request_and_private_timings(self):
        ws, rid = await self.begin()
        with self.assertLogs("mimo", "INFO") as logs:
            await event(
                ws, rid, "intent-progress", chat_log_delta={"role": "tool_result", "content": "PRIVATE"}
            )
            for _ in range(2):
                await event(ws, rid, "intent-progress", tts_start_streaming=True)
            # Both the remainder of the HTTP body and intent-end are withheld.
            self.assertGreater(await self.frame("A", 1), 0)
            self.assertFalse(self.release.is_set())
            await self.finish(ws, rid)
            await event(ws, rid, "run-end")
            self.release.set()
            self.assertEqual(await self.terminal(), "D")
        self.assertEqual(self.audio_requests, [None])
        self.assertIsNone(self.audio._speaker)
        log = "\n".join(logs.output)
        self.assertIn("local=no", log)
        for field in ("agent", "tool_result_to_answer", "request_to_bytes", "bytes_to_play"):
            self.assertRegex(log, rf"\b{field}=\d+ms")
        self.assertNotIn("PRIVATE", log)
        self.assertNotIn("tts_proxy", log)

    async def test_non_streaming_agent_plays_at_tts_end_before_run_end_and_http_eof(self):
        ws, rid = await self.begin(stream=False)
        await self.finish(ws, rid)
        self.assertEqual([await self.frame("M", 1) for _ in range(3)], [3, 4, 5])
        self.assertGreater(await self.frame("A", 1), 0)
        self.release.set()
        await event(ws, rid, "run-end")
        self.assertEqual(await self.terminal(), "D")
        self.assertEqual(self.audio_requests, [None])

    async def test_cancel_during_stalled_body(self):
        ws, rid = await self.begin()
        await event(ws, rid, "intent-progress", tts_start_streaming=True)
        await self.frame("A", 1)
        self.command("X")
        async with asyncio.timeout(2):
            await self.next_input("unsubscribe_events")
        self.assertIsNone(self.audio._speaker)
        self.release.set()
        await self.finish(ws, rid)
        await event(ws, rid, "run-end")
        self.command("S", 2)
        await self.begin_turn()
        self.assertEqual(self.audio_requests, [None])
        while not self.frames.empty():
            self.assertEqual(self.frames.get_nowait()[0], "A")

    async def test_cancel_while_decoder_waits_for_header(self):
        self.body = b"RIFF"
        ws, rid = await self.begin()
        await event(ws, rid, "intent-progress", tts_start_streaming=True)
        async with asyncio.timeout(2):
            while "bytes" not in self.assist.active.timing.times:
                await asyncio.sleep(0.01)
            self.command("X")
            await self.next_input("unsubscribe_events")
        self.assertIsNone(self.audio._speaker)
        self.assertTrue(self.frames.empty())

    async def test_pipeline_error_aborts_early_playback(self):
        ws, rid = await self.begin()
        await event(ws, rid, "intent-progress", tts_start_streaming=True)
        await self.frame("A", 1)
        with self.assertLogs("mimo", "ERROR"):
            await event(ws, rid, "error", code="intent-failed")
            self.assertEqual(await self.terminal(), "E")
        self.assertIsNone(self.audio._speaker)

    async def test_incomplete_stream_cannot_report_success(self):
        ws, rid = await self.begin()
        await event(ws, rid, "intent-progress", tts_start_streaming=True)
        await self.frame("A", 1)
        with self.assertLogs("mimo", "ERROR"):
            await event(ws, rid, "intent-end")
            await event(ws, rid, "tts-start")
            await event(ws, rid, "run-end")
            self.assertEqual(await self.terminal(), "E")
        self.assertIsNone(self.audio._speaker)

    async def test_early_audio_checks_same_origin(self):
        ws, rid = await self.begin(url="https://other.example/api/tts_proxy/PRIVATE")
        with self.assertLogs("mimo", "ERROR") as logs:
            await event(ws, rid, "intent-progress", tts_start_streaming=True)
            self.assertEqual(await self.terminal(), "E")
        self.assertIn("Unexpected Assist audio URL", str(logs.output))
        self.assertNotIn("PRIVATE", str(logs.output))
        self.assertEqual(self.audio_requests, [])

    async def test_cumulative_limit_aborts_playback(self):
        ws, rid = await self.begin()
        with patch("voice.transport.MAX_AUDIO", 7000), self.assertLogs("mimo", "ERROR") as logs:
            await event(ws, rid, "intent-progress", tts_start_streaming=True)
            await self.frame("A", 1)
            self.release.set()
            self.assertEqual(await self.terminal(), "E")
        self.assertIn("16 MiB", str(logs.output))
        self.assertIsNone(self.audio._speaker)

    async def test_silent_reply_does_not_fetch_announced_url(self):
        ws, rid = await self.begin()
        await event(ws, rid, "intent-progress", chat_log_delta={"content": "PRIVATE"})
        await event(ws, rid, "intent-end")
        await event(ws, rid, "run-end")
        self.assertEqual(await self.terminal(), "D")
        self.assertEqual(self.audio_requests, [])


class DecoderTests(unittest.TestCase):
    def test_fragmented_resampling_matches_complete_audio(self):
        live = bytearray(speech())
        live[4:8] = live[40:44] = b"\xff" * 4
        # MPEG-1 Layer III, 44.1 kHz, 128 kb/s, unpadded silent frames.
        mp3 = (bytes.fromhex("ff fb 90 00") + bytes(413)) * 50
        for name, data in (("wav", speech()), ("live wav", bytes(live)), ("mp3", mp3)):
            with self.subTest(format=name):
                source = SpeechSource()
                for pos in range(0, len(data), 71):
                    source.chunks.put(data[pos : pos + 71])
                source.chunks.put(None)
                reference = ma.decode(data, nchannels=1, sample_rate=PLAYBACK_RATE).samples
                samples = b"".join(block.tobytes() for block in source.decoder())
                self.assertTrue(samples)
                self.assertEqual(samples, reference.tobytes())
