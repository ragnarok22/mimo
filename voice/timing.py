"""Local Assist timings. Keep only monotonic timestamps and the routing flag."""

import logging
from time import monotonic

LOG = logging.getLogger("mimo")


class TurnTiming:
    def __init__(self):
        self.times = {}
        self.local = None

    def mark(self, stage):
        if stage not in self.times:
            self.times[stage] = monotonic()

    async def measure_bytes(self, stream):
        async for chunk in stream:
            self.mark("bytes")
            yield chunk

    def _interval(self, first, last):
        if first not in self.times or last not in self.times:
            return "--"
        return f"{(self.times[last] - self.times[first]) * 1000:.0f}ms"

    def report(self):
        if "play" not in self.times:
            return
        LOG.info(
            "Assist latency | local=%s agent=%s tool_result_to_answer=%s "
            "request_to_bytes=%s bytes_to_play=%s speech_end_to_play=%s",
            {True: "yes", False: "no", None: "--"}[self.local],
            self._interval("intent-start", "intent-end"),
            self._interval("tool-result", "intent-end"),
            self._interval("request", "bytes"),
            self._interval("bytes", "play"),
            self._interval("stt-vad-end", "play"),
        )
