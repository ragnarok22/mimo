"""Run Assist over real loopback WebSocket and HTTP connections, with no hardware."""

import asyncio
from contextlib import asynccontextmanager
import io
import math
import os
import tempfile
import unittest
import wave
from array import array
from unittest.mock import patch

import miniaudio as ma
from aiohttp import WSMsgType, web
from yarl import URL

from voice.__main__ import launch
from voice.assist import Assist, Config
from voice.audio import Audio


def speech():
    buf = io.BytesIO()
    with wave.open(buf, "wb") as out:
        out.setparams((1, 2, 16000, 0, "NONE", ""))
        out.writeframes(array("h", (int(4096 * math.sin(i / 4)) for i in range(9600))).tobytes())
    return buf.getvalue()


async def event(ws, run, kind, **data):
    await ws.send_json({"type": "event", "id": run, "event": {"type": kind, "data": data}})


class AssistFixture(unittest.IsolatedAsyncioTestCase):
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

    async def begin_turn(self, **run_data):
        run = await self.next_input("assist_pipeline/run")
        self.assertEqual(run["pipeline"], "es")
        self.assertEqual(run["input"], {"sample_rate": 16000})
        self.assertEqual((run["start_stage"], run["end_stage"]), ("stt", "tts"))
        ws, rid = self.connections[-1], run["id"]
        await ws.send_json({"type": "result", "id": rid, "success": True})
        await event(ws, rid, "run-start", runner_data={"stt_binary_handler_id": 42}, **run_data)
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

    @asynccontextmanager
    async def native(self, **options):
        program = ".esphome/build/mimo-check/.pioenvs/mimo-check/program"
        with (
            tempfile.TemporaryDirectory() as prefs,
            patch.dict(
                os.environ,
                SDL_VIDEODRIVER="dummy",
                ESPHOME_PREFDIR=prefs,
                ESPHOME_SNAPSHOT_DIR=prefs,
                **options,
            ),
        ):
            native = asyncio.create_task(launch(program, self.config, self.audio))
            try:
                yield native
            finally:
                native.cancel()
                await asyncio.gather(native, return_exceptions=True)
