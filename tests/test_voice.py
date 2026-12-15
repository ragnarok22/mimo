"""Run Assist over real loopback WebSocket and HTTP connections, with no hardware."""

import asyncio
import io
import math
import os
import tempfile
import unittest
import wave
from array import array
from contextlib import chdir
from pathlib import Path
from unittest.mock import patch

import miniaudio as ma
from aiohttp import WSMsgType, web
from yarl import URL

from voice.__main__ import check, launch, settings
from voice.assist import Assist, Config, VoiceError, download
from voice.audio import Audio, amplitude


def speech():
    buf = io.BytesIO()
    with wave.open(buf, "wb") as out:
        out.setparams((1, 2, 16000, 0, "NONE", ""))
        out.writeframes(array("h", (int(4096 * math.sin(i / 4)) for i in range(9600))).tobytes())
    return buf.getvalue()


async def event(ws, run, kind, **data):
    await ws.send_json({"type": "event", "id": run, "event": {"type": kind, "data": data}})


class VoiceSettingsTests(unittest.TestCase):
    def setUp(self):
        directory = self.enterContext(tempfile.TemporaryDirectory())
        self.enterContext(chdir(directory))

    def test_prompts_only_for_missing_credentials(self):
        for env, ask_url, ask_token in (
            (None, True, True),
            ("HA_URL=https://ha.test\nHA_TOKEN='  '", False, True),
            ("HA_URL=\nHA_TOKEN=fake", True, False),
            ('HA_URL="https://ha.test"\nHA_TOKEN=fake', False, False),
        ):
            with (
                self.subTest(env=env),
                patch("sys.stdin.isatty", return_value=True),
                patch("builtins.input", return_value="https://ha.test") as url_prompt,
                patch("getpass.getpass", return_value="fake") as token_prompt,
            ):
                if env is not None:
                    Path(".env").write_text(env)
                self.assertEqual(settings(), Config(URL("https://ha.test"), "fake"))
                self.assertEqual(url_prompt.called, ask_url)
                self.assertEqual(token_prompt.called, ask_token)

    def test_dotenv_overrides_toml_per_field(self):
        Path(".env").write_text("HA_URL=https://ha.test\nHA_TOKEN=")
        Path("voice.local.toml").write_text(
            'url = "https://old.test"\ntoken = "local"\npipeline = "es"'
        )
        self.assertEqual(settings(), Config(URL("https://ha.test"), "local", "es"))


class VoiceTests(unittest.IsolatedAsyncioTestCase):
    async def asyncSetUp(self):
        self.input = asyncio.Queue()
        self.frames = asyncio.Queue()
        self.audio = Audio([ma.Backend.NULL])  # Never request a real microphone in CI.
        self.connections = []
        self.run_count = 0
        self.audio_requests = []
        self.reject_auth = False
        app = web.Application()
        app.router.add_get("/api/websocket", self.websocket)
        app.router.add_get("/api/tts_proxy/test.wav", self.tts)
        self.runner = web.AppRunner(app)
        await self.runner.setup()
        site = web.TCPSite(self.runner, "127.0.0.1", 0)
        await site.start()
        self.config = Config(URL(f"http://127.0.0.1:{self.runner.addresses[0][1]}"), "fake", "es")
        self.addAsyncCleanup(self.runner.cleanup)

    async def websocket(self, request):
        ws = web.WebSocketResponse()
        await ws.prepare(request)
        self.connections.append(ws)
        await ws.send_json({"type": "auth_required"})
        auth = await ws.receive_json()
        if auth != {"type": "auth", "access_token": "fake"} or self.reject_auth:
            await ws.send_json({"type": "auth_invalid"})
            return ws
        await ws.send_json({"type": "auth_ok"})
        async for msg in ws:
            value = msg.data if msg.type == WSMsgType.BINARY else msg.json()
            if isinstance(value, dict) and value["type"] == "assist_pipeline/run":
                self.run_count += 1
            await self.input.put(value)
        return ws

    async def tts(self, request):
        self.audio_requests.append(request.headers.get("Authorization"))
        return web.Response(body=speech(), content_type="audio/wav")

    async def next_input(self, kind):
        async with asyncio.timeout(8):
            while True:
                item = await self.input.get()
                if isinstance(item, bytes):
                    if kind == "pcm":
                        return item
                elif item["type"] == kind:
                    return item

    async def frame(self, op, turn=0):
        got, number, value = await asyncio.wait_for(self.frames.get(), 4)
        self.assertEqual((got, number), (op, turn))
        return value

    async def start(self):
        def emit(op, turn=0, value=0):
            self.frames.put_nowait((op, turn, value))

        self.assist = Assist(self.config, self.audio, emit)
        self.reader = asyncio.StreamReader()
        tasks = [
            asyncio.create_task(self.assist.connect()),
            asyncio.create_task(self.assist.controls(self.reader)),
        ]

        async def cleanup():
            for task in tasks:
                task.cancel()
            await asyncio.gather(*tasks, return_exceptions=True)
            await self.assist.stop()

        self.addAsyncCleanup(cleanup)
        await self.frame("+")

    def command(self, op, turn=1, value=65):
        self.reader.feed_data(bytes([ord(op), turn, value]))

    async def begin_turn(self):
        run = await self.next_input("assist_pipeline/run")
        self.assertEqual(run["pipeline"], "es")
        self.assertEqual(run["input"], {"sample_rate": 16000})
        self.assertEqual((run["start_stage"], run["end_stage"]), ("stt", "tts"))
        ws, rid = self.connections[-1], run["id"]
        await ws.send_json({"type": "result", "id": rid, "success": True})
        await event(ws, rid, "run-start", runner_data={"stt_binary_handler_id": 42})
        await event(ws, rid, "stt-start")
        pcm = await self.next_input("pcm")
        self.assertEqual(pcm[0], 42)
        self.assertGreater(len(pcm), 1)
        self.assertEqual(len(pcm) % 2, 1)
        return ws, rid

    async def respond(self, ws, rid):
        await event(ws, rid, "stt-vad-end")
        async with asyncio.timeout(3):
            while await self.next_input("pcm") != b"*":
                pass
        await event(ws, rid, "stt-end")
        await event(ws, rid, "intent-start")
        await event(ws, rid, "intent-end")
        await event(ws, rid, "tts-start")
        await asyncio.sleep(0.12)
        await event(ws, rid, "tts-end", tts_output={"url": "/api/tts_proxy/test.wav"})
        await event(ws, rid, "run-end")

    async def begin_watch(self):
        run = await self.next_input("assist_pipeline/run")
        self.assertEqual((run["start_stage"], run["end_stage"]), ("wake_word", "tts"))
        self.assertEqual(run["input"]["sample_rate"], 16000)
        self.assertGreater(run["timeout"], run["input"]["timeout"])
        self.assertEqual(run["pipeline"], "es")
        ws, rid = self.connections[-1], run["id"]
        await ws.send_json({"type": "result", "id": rid, "success": True})
        await event(ws, rid, "run-start", runner_data={"stt_binary_handler_id": 42})
        await event(ws, rid, "wake_word-start")
        self.assertEqual((await self.next_input("pcm"))[0], 42)
        return ws, rid

    async def test_wake_then_speech_in_one_run(self):
        await self.start()
        with patch("voice.assist.CAPTURE_TIMEOUT", 0.3):
            self.command("W")
            ws, rid = await self.begin_watch()
            await asyncio.sleep(0.35)
            self.assertTrue(self.frames.empty())
            await event(ws, rid, "wake_word-end", wake_word_output={"wake_word_id": "test"})
            await self.frame("L", 1)
            await event(ws, rid, "stt-start")
            await self.respond(ws, rid)
            await self.frame("T", 1)
            await self.next_input("unsubscribe_events")
            self.assertEqual(self.run_count, 1)
            self.assertEqual(self.audio_requests, [None])

    async def test_quiet_watch_timeout_and_manual_takeover(self):
        await self.start()
        self.command("W")
        ws, rid = await self.begin_watch()
        await event(ws, rid, "wake_word-end", wake_word_output={})
        await event(ws, rid, "error", code="wake-word-timeout")
        await self.frame("D", 1)
        await self.next_input("unsubscribe_events")
        self.command("W", 2)
        ws, rid = await self.begin_watch()
        self.command("S", 3)
        await self.next_input("unsubscribe_events")
        await self.begin_turn()
        await event(ws, rid, "stt-start")
        self.command("X", 3)
        await self.next_input("unsubscribe_events")
        self.assertTrue(self.frames.empty())

    async def test_missing_wake_provider(self):
        await self.start()
        self.command("W")
        ws, rid = await self.begin_watch()
        with self.assertLogs("mimo", "ERROR") as logs:
            await event(ws, rid, "error", code="wake-engine-missing", message="PRIVATE")
            await self.frame("E", 1)
        self.assertIn("make voice-check", logs.output[0])
        self.assertNotIn("PRIVATE", logs.output[0])

    async def test_native_wake_rearms_then_disables(self):
        program = ".esphome/build/mimo-check/.pioenvs/mimo-check/program"
        with (
            tempfile.TemporaryDirectory() as prefs,
            patch.dict(
                os.environ,
                SDL_VIDEODRIVER="dummy",
                ESPHOME_PREFDIR=prefs,
                ESPHOME_SNAPSHOT_DIR=prefs,
                MIMO_TEST_WAKE="1",
            ),
        ):
            native = asyncio.create_task(launch(program, self.config, self.audio))
            try:
                ws, rid = await self.begin_watch()
                await asyncio.sleep(1)
                await event(ws, rid, "stt-start")
                await asyncio.sleep(0.2)
                await self.respond(ws, rid)
                await self.next_input("unsubscribe_events")
                second = await self.next_input("assist_pipeline/run")
                self.assertEqual(second["start_stage"], "wake_word")
                unsub = await self.next_input("unsubscribe_events")
                self.assertEqual(unsub["subscription"], second["id"])
                self.assertEqual(await asyncio.wait_for(native, 4), 0)
                self.assertEqual(self.run_count, 2)
            finally:
                native.cancel()
                await asyncio.gather(native, return_exceptions=True)

    async def test_native_simulator(self):
        program = ".esphome/build/mimo-check/.pioenvs/mimo-check/program"
        with (
            tempfile.TemporaryDirectory() as prefs,
            patch.dict(os.environ, SDL_VIDEODRIVER="dummy", ESPHOME_PREFDIR=prefs),
        ):
            native = asyncio.create_task(launch(program, self.config, self.audio))
            try:
                for _ in range(2):
                    ws, rid = await self.begin_turn()
                    await asyncio.sleep(0.1)
                    await self.respond(ws, rid)
                    unsub = await self.next_input("unsubscribe_events")
                    self.assertEqual(unsub["subscription"], rid)
                self.assertEqual(await asyncio.wait_for(native, 6), 0)
                self.assertEqual(self.audio_requests, [None, None])
            finally:
                native.cancel()
                await asyncio.gather(native, return_exceptions=True)

    async def test_speech_volume_and_cancel(self):
        await self.start()
        self.command("S")
        ws, rid = await self.begin_turn()
        await self.respond(ws, rid)
        await self.frame("T", 1)
        self.assertEqual([await self.frame("M", 1) for _ in range(6)], list(range(6)))
        self.assertGreater(await self.frame("A", 1), 0)
        self.command("V", value=17)
        await asyncio.sleep(0.05)
        self.assertAlmostEqual(self.audio._speaker.get_master_volume(), 0.17, places=4)
        self.command("X")
        await self.next_input("unsubscribe_events")
        self.assertIsNone(self.audio._speaker)

    async def test_stop_during_capture_and_stale_event(self):
        await self.start()
        self.command("S")
        ws, rid = await self.begin_turn()
        self.command("X")
        self.assertEqual((await self.next_input("unsubscribe_events"))["subscription"], rid)
        self.command("S", 2)
        _, new_id = await self.begin_turn()
        self.assertGreater(new_id, rid + 1)
        await event(ws, rid, "error", code="late")
        await event(ws, new_id, "stt-end")
        await event(ws, new_id, "intent-end")
        await event(ws, new_id, "run-end")
        await self.frame("T", 2)
        self.assertEqual([await self.frame("M", 2) for _ in range(2)], [1, 3])
        await self.frame("D", 2)
        self.assertEqual(self.audio_requests, [])

    async def test_error_then_reconnect_without_replay(self):
        await self.start()
        self.command("S")
        ws, rid = await self.begin_turn()
        with self.assertLogs("mimo", "ERROR") as logs:
            await event(ws, rid, "error", code="stt-no-text-recognized", message="PRIVATE")
            await self.frame("E", 1)
        self.assertNotIn("PRIVATE", str(logs.output))
        self.command("S", 2)
        await self.begin_turn()
        await ws.close()
        await self.frame("-")
        await self.frame("+")
        self.assertEqual(len(self.connections), 2)
        self.assertEqual(self.run_count, 2)

    async def test_invalid_pipeline_and_missing_speech(self):
        await self.start()
        self.command("S")
        rid = (await self.next_input("assist_pipeline/run"))["id"]
        await self.connections[-1].send_json(
            {
                "type": "result",
                "id": rid,
                "success": False,
                "error": {"code": "pipeline-not-found"},
            }
        )
        await self.frame("E", 1)
        self.command("S", 2)
        ws, rid = await self.begin_turn()
        await event(ws, rid, "stt-end")
        await event(ws, rid, "intent-end")
        await event(ws, rid, "tts-start")
        await event(ws, rid, "run-end")
        await event(ws, rid, "error", code="timeout")
        await self.frame("T", 2)
        self.assertEqual([await self.frame("M", 2) for _ in range(3)], [1, 3, 4])
        await self.frame("E", 2)
        self.assertIsNone(self.audio._speaker)

    async def test_validation_failure_then_retry_on_same_connection(self):
        await self.start()
        with patch.object(self.audio, "capture", side_effect=AssertionError("Unexpected mic")):
            for turn, stage in enumerate(("speech-to-text", "text-to-speech", "PRIVATE"), 1):
                self.command("S", turn)
                run = await self.next_input("assist_pipeline/run")
                with self.assertLogs("mimo", "ERROR") as logs:
                    await self.connections[0].send_json(
                        {
                            "type": "result",
                            "id": run["id"],
                            "success": False,
                            "error": {
                                "code": "validation-error",
                                "message": f"the pipeline does not support {stage}",
                            },
                        }
                    )
                    await self.frame("E", turn)
                message = logs.output[0]
                self.assertIn("make voice-check", message)
                self.assertNotIn("PRIVATE", message)
                if stage != "PRIVATE":
                    self.assertIn(f"lacks {stage}", message)
                self.assertTrue(self.input.empty())
        self.command("S", 4)
        ws, rid = await self.begin_turn()
        await event(ws, rid, "stt-end")
        await event(ws, rid, "intent-end")
        await event(ws, rid, "run-end")
        await self.frame("T", 4)
        self.assertEqual([await self.frame("M", 4) for _ in range(2)], [1, 3])
        await self.frame("D", 4)
        self.assertEqual(len(self.connections), 1)

    async def inspect(self, pipeline):
        config = Config(self.config.url, self.config.token, pipeline)
        with patch("sys.stdout", new_callable=io.StringIO) as output:
            task = asyncio.create_task(check(config))
            self.addCleanup(task.cancel)
            request = await self.next_input("assist_pipeline/pipeline/list")
            await self.connections[-1].send_json(
                {
                    "type": "result",
                    "id": request["id"],
                    "success": True,
                    "result": {
                        "preferred_pipeline": "en",
                        "pipelines": [
                            {
                                "id": "en",
                                "name": "English",
                                "stt_engine": None,
                                "tts_engine": None,
                            },
                            {
                                "id": "es",
                                "name": "Español",
                                "wake_word_entity": "wake_word.lab",
                                "wake_word_id": "hey_jarvis",
                                "stt_engine": "stt.whisper",
                                "tts_engine": "tts.piper",
                                "private": "PRIVATE",
                            },
                        ],
                    },
                }
            )
            await asyncio.wait_for(task, 3)
            return output.getvalue()

    async def test_inspect_preferred_and_override_without_voice_run(self):
        default = await self.inspect("")
        self.assertIn('"English" [selected, preferred]', default)
        self.assertIn("Speech-to-text: None", default)
        self.assertIn("Text-to-speech: None", default)
        override = await self.inspect("es")
        self.assertIn('"Español" [selected]', override)
        self.assertIn('"English" [preferred]', override)
        self.assertIn('pipeline = "es"', override)
        self.assertIn("wake_word.lab", override)
        self.assertIn("hey_jarvis", override)
        self.assertIn("stt.whisper", override)
        self.assertIn("tts.piper", override)
        self.assertNotIn("PRIVATE", override)
        self.assertNotIn(self.config.token, override)
        with self.assertRaisesRegex(VoiceError, "Selected assistant not found"):
            await self.inspect("absent")
        self.assertTrue(self.input.empty())
        self.assertEqual(self.run_count, 0)

    async def test_capture_limit(self):
        await self.start()
        with patch("voice.assist.CAPTURE_TIMEOUT", 0.3):
            self.command("S")
            await self.begin_turn()
            await self.frame("E", 1)
            await self.next_input("unsubscribe_events")

    async def test_auth_rejected(self):
        self.reject_auth = True
        client = Assist(self.config, self.audio, lambda *_: self.fail("Unexpected event"))
        with self.assertRaisesRegex(VoiceError, "Authentication"):
            await asyncio.wait_for(client.connect(), 3)
        self.assertTrue(self.input.empty())

    async def test_audio_url_and_credentials(self):
        self.assertNotIn("fake", repr(self.config))
        for url in (
            "https://other.example/api/tts_proxy/x",
            "//other.example/file",
            "/api/config",
        ):
            with self.assertRaises(VoiceError):
                await download(None, self.config.url, url)
        for url in (
            "file:///tmp/demo",
            "https://user:pwd@example.org",
            "https://example.org/api",
        ):
            with self.assertRaises(ValueError):
                Config(URL(url), "fake")
        self.assertEqual(amplitude([0] * 32), 0)
        self.assertEqual(amplitude([-30000, 30000]), 255)
