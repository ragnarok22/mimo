"""Hermes protocol tests: loopback HTTP and injected desktop audio, no HA."""

import asyncio
import contextlib
import os
import struct
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

import miniaudio as ma
from aiohttp import web
from yarl import URL

from voice.__main__ import launch
from voice.audio import Audio as DesktopAudio
from voice.hermes import Hermes, HermesConfig, wav


class Audio:
    def __init__(self):
        self.closed = True
        self.played = []
        self.volume_value = None
        self.report = None

    def volume(self, value):
        self.volume_value = value

    @contextlib.contextmanager
    def capture(self, submit):
        self.closed = False
        loop = asyncio.get_running_loop()
        loud = struct.pack("<320h", *([1000] * 320))
        for frame in [loud] * 10 + [bytes(640)] * 35:
            loop.call_soon(submit, frame)
        try:
            yield
        finally:
            self.closed = True

    async def play(self, data, report):
        self.played.append(data)
        self.report = report
        report(80)


class HermesTests(unittest.IsolatedAsyncioTestCase):
    async def asyncSetUp(self):
        self.requests = []
        self.chat_ids = []
        self.reply = {
            "choices": [
                {
                    "finish_reason": "stop",
                    "message": {"role": "assistant", "content": "Mango OK"},
                }
            ]
        }
        self.gate = None
        self.native_mode = False
        self.chat_status = 200
        app = web.Application()
        app.router.add_get("/v1/models", self.models)
        app.router.add_post("/v1/audio/transcriptions", self.stt)
        app.router.add_post("/v1/chat/completions", self.chat)
        app.router.add_post("/v1/audio/speech", self.tts)
        self.runner = web.AppRunner(app)
        await self.runner.setup()
        await web.TCPSite(self.runner, "127.0.0.1", 0).start()
        self.addAsyncCleanup(self.runner.cleanup)
        url = URL(f"http://127.0.0.1:{self.runner.addresses[0][1]}/v1")
        self.config = HermesConfig(url, url, "chat-key", "audio-key")
        self.audio = Audio()
        self.frames = asyncio.Queue()
        self.provider = Hermes(
            self.config,
            self.audio,
            lambda op, turn=0, value=0: self.frames.put_nowait((op, turn, value)),
        )
        self.reader = asyncio.StreamReader()
        tasks = [
            asyncio.create_task(self.provider.connect()),
            asyncio.create_task(self.provider.controls(self.reader)),
        ]

        async def cleanup():
            if self.gate:
                self.gate.set()
            for task in tasks:
                task.cancel()
            await asyncio.gather(*tasks, return_exceptions=True)
            await self.provider.stop()

        self.addAsyncCleanup(cleanup)
        self.assertEqual(await self.frame(), ("+", 0, 0))

    async def models(self, request):
        self.assertEqual(request.headers["Authorization"], "Bearer chat-key")
        return web.json_response({"data": [{"id": "hermes-agent"}]})

    async def stt(self, request):
        self.assertNotIn("X-Hermes-Session-Id", request.headers)
        self.assertEqual(request.headers["Authorization"], "Bearer audio-key")
        form = await request.multipart()
        file = await form.next()
        self.assertEqual(file.name, "file")
        self.assertTrue((await file.read()).startswith(b"RIFF"))
        self.assertEqual(await (await form.next()).text(), "json")
        self.requests.append("stt")
        if self.native_mode:
            await asyncio.sleep(0.15)
        return web.json_response({"text": "Hola"})

    async def chat(self, request):
        session = request.headers["X-Hermes-Session-Id"]
        self.assertRegex(session, r"^[a-f0-9]{32}$")
        self.chat_ids.append(session)
        self.assertEqual(request.headers["Authorization"], "Bearer chat-key")
        self.assertEqual(
            await request.json(),
            {
                "model": "hermes-agent",
                "messages": [{"role": "user", "content": "Hola"}],
                "stream": False,
            },
        )
        self.requests.append("chat")
        if self.gate:
            await self.gate.wait()
        if self.chat_status == 302:
            raise web.HTTPFound("/v1/models")
        return web.json_response(self.reply, status=self.chat_status)

    async def tts(self, request):
        self.assertNotIn("X-Hermes-Session-Id", request.headers)
        self.assertEqual(request.headers["Authorization"], "Bearer audio-key")
        self.assertEqual(
            await request.json(), {"input": "Mango OK", "response_format": "wav"}
        )
        self.requests.append("tts")
        pcm = (
            struct.pack("<320h", *([1000] * 320)) * 50
            if self.native_mode
            else bytes(640)
        )
        return web.Response(body=wav(pcm), content_type="audio/wav")

    def command(self, op, turn=1, value=65):
        self.reader.feed_data(bytes([ord(op), turn, value]))

    async def frame(self):
        return await asyncio.wait_for(self.frames.get(), 3)

    async def until(self, op):
        async with asyncio.timeout(3):
            while True:
                frame = await self.frame()
                if frame[0] == op:
                    return frame

    async def test_follow_up_and_explicit_end(self):
        for turn in (1, 2, 3):
            if turn == 3:
                self.command("F")
            self.command("S", turn)
            await self.until("D")
        self.assertEqual(self.chat_ids[0], self.chat_ids[1])
        self.assertNotEqual(self.chat_ids[1], self.chat_ids[2])

    async def test_full_turn(self):
        self.command("S")
        expected = [
            ("T", 1, 0),
            ("M", 1, 0),
            ("M", 1, 1),
            ("M", 1, 2),
            ("M", 1, 3),
            ("M", 1, 4),
            ("M", 1, 5),
            ("A", 1, 80),
            ("D", 1, 0),
        ]
        self.assertEqual([await self.frame() for _ in expected], expected)
        self.assertEqual(self.requests, ["stt", "chat", "tts"])
        self.assertTrue(self.audio.closed)
        self.assertEqual(self.audio.volume_value, 65)
        self.audio.report(99)
        self.assertTrue(self.frames.empty())

    async def test_cancel_chat_no_replay(self):
        self.gate = asyncio.Event()
        self.command("S")
        await self.until("T")
        async with asyncio.timeout(3):
            while "chat" not in self.requests:
                await asyncio.sleep(0.001)
        self.command("X")
        async with asyncio.timeout(3):
            while self.provider.active is not None:
                await asyncio.sleep(0.001)
        self.gate.set()
        await asyncio.sleep(0.02)
        self.assertEqual(self.requests, ["stt", "chat"])
        self.assertFalse(self.audio.played)
        self.command("S", 2)
        self.assertEqual(await self.until("D"), ("D", 2, 0))
        self.assertEqual(self.requests, ["stt", "chat", "stt", "chat", "tts"])
        self.assertNotEqual(*self.chat_ids)

    async def test_partial_response_not_spoken(self):
        self.reply["hermes"] = {"partial": True}
        self.command("S")
        self.assertEqual(await self.until("E"), ("E", 1, 0))
        self.assertEqual(self.requests, ["stt", "chat"])

    async def test_redirect_not_followed(self):
        self.chat_status = 302
        self.command("S")
        self.assertEqual(await self.until("E"), ("E", 1, 0))
        self.assertEqual(self.requests, ["stt", "chat"])

    async def test_watch_never_records(self):
        self.command("W")
        self.assertEqual(await self.frame(), ("E", 1, 0))
        self.assertEqual(self.requests, [])
        self.assertTrue(self.audio.closed)

    async def test_cancel_playback_drops_late_amplitude(self):
        started = asyncio.Event()

        async def play(data, report):
            self.audio.report = report
            report(25)
            started.set()
            await asyncio.Future()

        self.audio.play = play
        self.command("S")
        await asyncio.wait_for(started.wait(), 3)
        await self.until("A")
        self.command("X")
        async with asyncio.timeout(3):
            while self.provider.active is not None:
                await asyncio.sleep(0.001)
        self.audio.report(255)
        self.assertTrue(self.frames.empty())

    async def test_cancel_capture(self):
        started = asyncio.Event()

        @contextlib.contextmanager
        def capture_silent(submit):
            self.audio.closed = False
            started.set()
            try:
                yield
            finally:
                self.audio.closed = True

        self.audio.capture = capture_silent
        self.command("S")
        await asyncio.wait_for(started.wait(), 3)
        self.command("X")
        async with asyncio.timeout(3):
            while not self.audio.closed:
                await asyncio.sleep(0.001)
        self.assertEqual(self.requests, [])
        self.assertTrue(self.frames.empty())

    async def test_bad_url(self):
        for bad in (
            "http://example.com/v1",
            "https://user:pass@example.com/v1",
            "https://example.com/v1?token=x",
        ):
            with self.assertRaises(ValueError):
                HermesConfig(URL(bad), self.config.audio_url, "x", "y")

    async def test_auth_rejection(self):
        self.chat_status = 401
        self.command("S")
        self.assertEqual(await self.until("E"), ("E", 1, 0))
        self.assertEqual(self.requests, ["stt", "chat"])

    async def test_native_first_boot_without_assist(self):
        from voice.__main__ import launch_profiles

        program = ".esphome/build/mimo-check/.pioenvs/mimo-check/program"
        with (
            tempfile.TemporaryDirectory() as prefs,
            patch.dict(os.environ, SDL_VIDEODRIVER="dummy", ESPHOME_PREFDIR=prefs),
        ):
            code = await asyncio.wait_for(
                launch_profiles(program, [(Hermes, self.config)], self.audio, onboard=True),
                15,
            )
        self.assertEqual(code, 0)
        self.assertEqual(self.requests, [])
        self.assertTrue(self.audio.closed)

    async def test_native_simulator(self):
        program = ".esphome/build/mimo-check/.pioenvs/mimo-check/program"
        if not Path(program).is_file():
            self.skipTest("Build smoke.yaml to run native simulator integration")

        # Exercise the real launcher, private socket, SDL UI and null speaker.
        # Use a timed synthetic take rather than a physical microphone.
        class NativeAudio(DesktopAudio):
            @contextlib.contextmanager
            def capture(self, submit):
                loop = asyncio.get_running_loop()
                loud = struct.pack("<320h", *([1000] * 320))
                frames = [loud] * 10 + [bytes(640)] * 35
                timers = [
                    loop.call_later(0.02 * i, submit, frame)
                    for i, frame in enumerate(frames)
                ]
                try:
                    yield
                finally:
                    for timer in timers:
                        timer.cancel()

        await self.provider.stop()
        # The synthetic speech response must last long enough for the UI to observe
        # playback and cancel the second turn.
        self.native_mode = True
        with (
            tempfile.TemporaryDirectory() as prefs,
            patch.dict(
                os.environ,
                SDL_VIDEODRIVER="dummy",
                ESPHOME_PREFDIR=prefs,
                ESPHOME_SNAPSHOT_DIR=prefs,
            ),
        ):
            code = await asyncio.wait_for(
                launch(
                    program,
                    self.config,
                    NativeAudio([ma.Backend.NULL]),
                    provider=Hermes,
                ),
                25,
            )
        self.assertEqual(code, 0)
        self.assertEqual(self.requests, ["stt", "chat", "tts"] * 2)
