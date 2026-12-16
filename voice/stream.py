"""Decode Assist speech off the audio callback and the asyncio event loop."""

import asyncio
import contextlib
from array import array
from queue import Empty, Full, Queue, SimpleQueue
from threading import Event

import miniaudio as ma

from .transport import MAX_AUDIO

PLAYBACK_RATE = 24000
BLOCK_FRAMES = PLAYBACK_RATE // 25  # 40 ms


class SpeechSource(ma.StreamableSource):
    """A single decoder reads the bounded HTTP body while it arrives."""

    def __init__(self):
        self.chunks = SimpleQueue()
        self.data = bytearray()
        self.position = 0
        self.eof = False
        self.format = ma.FileFormat.UNKNOWN
        self.window = 0

    def fill(self, end):
        while not self.eof and len(self.data) < end:
            chunk = self.chunks.get()
            if chunk is None:
                self.eof = True
            else:
                self.data.extend(chunk)

    def read(self, num_bytes):
        if self.position is None:
            return b""
        if self.format == ma.FileFormat.MP3 and num_bytes > 4096:
            # dr_mp3 requests all free space in its read-ahead window (up to
            # 64 KiB). Refill only what it consumed, keeping a full frame ahead.
            self.window = max(self.window, num_bytes)
            buffered = self.window - num_bytes
            num_bytes = max(1, 2048 - buffered)
        start = self.position
        self.fill(start + num_bytes)
        block = self.data[start : start + num_bytes]
        self.position += len(block)
        if (
            self.format == ma.FileFormat.WAV
            and block == b"\xff" * 4
            and self.data[start - 4 : start] == b"data"
        ):
            # Streaming WAVs use an unknown length. dr_wav would seek to EOF
            # for it. Give it a finite upper bound and stop on actual EOF.
            return MAX_AUDIO.to_bytes(4, "little")
        return bytes(block)

    def seek(self, offset, origin):
        # A live body has no known end. Do not block on optional trailer probes.
        if origin == ma.SeekOrigin.END:
            self.position = None
        elif origin == ma.SeekOrigin.START:
            self.position = offset
        elif self.position is not None:
            self.position += offset
        return True

    def decoder(self):
        self.fill(12)
        header = self.data[:12]
        if header[:4] == b"RIFF" and header[8:] == b"WAVE":
            self.format = ma.FileFormat.WAV
        elif header[:3] == b"ID3" or (len(header) > 1 and header[0] == 255 and header[1] >= 224):
            self.format = ma.FileFormat.MP3
        else:
            # Preserve other formats supported by the original in-memory decoder.
            self.fill(MAX_AUDIO + 1)
            return ma.stream_memory(bytes(self.data), nchannels=1, sample_rate=PLAYBACK_RATE)
        return ma.stream_any(
            self, self.format, nchannels=1, sample_rate=PLAYBACK_RATE, frames_to_read=BLOCK_FRAMES
        )


class PlaybackBuffer:
    """Bound decoded audio to a few periods. The speaker never waits on HTTP."""

    def __init__(self):
        self.source = SpeechSource()
        self.blocks = Queue(maxsize=6)
        self.stopped = Event()
        self.ready = asyncio.Event()
        self.loop = asyncio.get_running_loop()

    def stop(self):
        self.stopped.set()
        self.source.chunks.put(None)

    def _put(self, block):
        while not self.stopped.is_set():
            try:
                self.blocks.put(block, timeout=0.05)
                return
            except Full:
                continue

    def decode(self):
        started = False
        try:
            with contextlib.closing(self.source.decoder()) as decoder:
                for block in decoder:
                    if self.stopped.is_set():
                        return
                    self._put(block)
                    if not started:
                        self.loop.call_soon_threadsafe(self.ready.set)
                        started = True
            if not started:
                raise ma.DecodeError("No audio samples")
        finally:
            self._put(None)

    def samples(self):
        pending = array("h")
        frames = yield b""
        while True:
            while len(pending) < frames:
                try:
                    block = self.blocks.get_nowait()
                except Empty:
                    break
                if block is None:
                    if pending:
                        yield pending
                    return
                pending.extend(block)
            result = pending[:frames]
            del pending[:frames]
            frames = yield result
