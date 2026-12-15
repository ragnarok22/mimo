"""Coordinate the simulator connection, one active voice turn and playback."""

import asyncio
import logging

import aiohttp
import miniaudio

from .pipeline import PipelineRun, RunRejected
from .transport import Config, VoiceError, connection, download, list_pipelines

# Keep the original import surface for desktop clients.
__all__ = ["Assist", "Config", "VoiceError", "download", "list_pipelines"]

LOG = logging.getLogger("mimo")


class Assist:
    def __init__(self, config, audio, emit):
        self.config = config
        self.audio = audio
        self.emit = emit
        self.ws = None
        self.task = None
        self.active = None
        self.run_id = 0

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
                if frame.type == aiohttp.WSMsgType.TEXT and self.active:
                    self.active.accept(frame.json())
        finally:
            self.ws = None
            self.emit("-")
            await self.stop()

    async def stop(self):
        if self.task:
            task, self.task = self.task, None
            # A queued task can be cancelled before its finally block ever runs.
            self.active = None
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
                self.run_id += 2  # Reserve the next id for unsubscribe_events.
                self.active = PipelineRun(self.run_id, turn, op == ord("W"))
                self.task = asyncio.create_task(self._turn(self.ws, self.active))
            elif op == ord("X") and self.active and self.active.turn == turn:
                await self.stop()
            elif op == ord("V"):
                self.audio.volume(value)

    async def _turn(self, ws, run):
        def level(value):
            if self.active is run:
                self.emit("A", run.turn, value)

        rejected = False
        try:
            path = await run.run(ws, self.config.pipeline, self.audio, self.emit)
            if path:
                data = await download(self.session, self.config.url, path)
                async with asyncio.timeout(180):
                    await self.audio.play(data, level)
            self.emit("D", run.turn)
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
            self.emit("E", run.turn)
        finally:
            if self.active is run:
                self.active = None
            if not rejected:
                await run.unsubscribe(ws)
