"""Default desktop audio devices. Only a live Assist turn opens a device."""

import asyncio
import contextlib
import sys
from math import sqrt

import miniaudio as ma

from .stream import PLAYBACK_RATE, PlaybackBuffer

SAMPLE_RATE = 16000
PERIOD_MS = 20


def amplitude(samples):
    """Normalize mono int16 RMS to one byte, leaving headroom for loud syllables."""
    rms = sqrt(sum(s * s for s in samples) / max(1, len(samples)))
    return min(255, round(rms / 24))


class Audio:
    def __init__(self, backends=None):
        self.backends = backends
        if backends is None and sys.platform == "darwin":
            self.backends = [ma.Backend.COREAUDIO]
        self._speaker = None
        self._volume = 0.5

    def volume(self, percent):
        self._volume = percent / 100
        if self._speaker:
            self._speaker.set_master_volume(self._volume)

    @contextlib.contextmanager
    def capture(self, submit):
        loop = asyncio.get_running_loop()

        def record():
            while True:
                samples = yield
                loop.call_soon_threadsafe(submit, samples.tobytes())

        with ma.CaptureDevice(
            nchannels=1, sample_rate=SAMPLE_RATE, buffersize_msec=PERIOD_MS, backends=self.backends
        ) as mic:
            if mic.backend.lower() == "null" and not self.backends:
                raise ma.MiniaudioError("No microphone")
            recorder = record()
            next(recorder)
            mic.start(recorder)
            yield

    async def play(self, data, report):
        """Play an already complete recording."""
        with contextlib.closing(
            ma.stream_memory(data, nchannels=1, sample_rate=PLAYBACK_RATE)
        ) as decoder:
            await self._play(decoder, report)

    async def play_stream(self, chunks, report):
        buffer = PlaybackBuffer()

        async def feed():
            async for chunk in chunks:
                buffer.source.chunks.put(chunk)
            buffer.source.chunks.put(None)

        async def listen():
            await buffer.ready.wait()
            with contextlib.closing(buffer.samples()) as samples:
                next(samples)
                await self._play(samples, report)

        worker = asyncio.create_task(asyncio.to_thread(buffer.decode))
        tasks = [asyncio.create_task(feed()), asyncio.create_task(listen())]
        try:
            await asyncio.gather(*tasks, asyncio.shield(worker))
        finally:
            buffer.stop()
            for task in tasks:
                task.cancel()
            await asyncio.gather(*tasks, worker, return_exceptions=True)

    async def _play(self, decoder, report):
        """Drive the mouth from samples requested by the actual playback callback."""
        loop = asyncio.get_running_loop()
        done = asyncio.Event()
        failure = None

        def output(decoder):
            nonlocal failure
            frames = yield b""
            try:
                while True:
                    block = decoder.send(frames)
                    loop.call_soon_threadsafe(report, amplitude(block))
                    frames = yield block
            except StopIteration:
                pass
            except (ma.MiniaudioError, ValueError, RuntimeError) as exc:
                failure = exc
            loop.call_soon_threadsafe(done.set)
            # The device thread must never stop or close its own device.
            while True:
                yield b""

        with ma.PlaybackDevice(
            nchannels=1, sample_rate=PLAYBACK_RATE, buffersize_msec=PERIOD_MS, backends=self.backends
        ) as speaker:
            if speaker.backend.lower() == "null" and not self.backends:
                raise ma.MiniaudioError("No speaker")
            speaker.set_master_volume(self._volume)
            stream = output(decoder)
            next(stream)
            self._speaker = speaker
            try:
                speaker.start(stream)
                await done.wait()
                if failure:
                    raise failure
                # Let the final queued device periods play before closing.
                await asyncio.sleep(2 * PERIOD_MS / 1000)
            finally:
                self._speaker = None
