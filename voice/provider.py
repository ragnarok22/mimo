"""Desktop voice lifecycle. The wire carries commands and events, never credentials."""

import asyncio
from abc import ABC, abstractmethod
from dataclasses import dataclass
from enum import IntEnum


class ProviderId(IntEnum):
    # Stable IDs shared with components/mimo/provider.h. Zero is the offline simulator.
    ASSIST = 1
    HERMES = 2


@dataclass(frozen=True)
class Profile:
    id: ProviderId
    wake: bool = False


class VoiceProvider(ABC):
    profile: Profile

    def __init__(self, audio, emit):
        self.audio = audio
        self.emit = emit
        self.task = None
        self.active = None
        self._turn_id = None
        self.conversation_id = None

    @abstractmethod
    async def connect(self):
        """Maintain the connection until cancelled, emitting + and - transitions."""

    @property
    @abstractmethod
    def ready(self) -> bool:
        """Can a new turn start now?"""

    @abstractmethod
    def begin(self, turn: int, watch: bool):
        """Install provider-specific state synchronously and return its coroutine."""

    async def stop(self):
        # Retire callbacks even if cancellation precedes the coroutine's first instruction.
        self.active = self._turn_id = None
        task, self.task = self.task, None
        if task is not None:
            task.cancel()
            await asyncio.gather(task, return_exceptions=True)

    async def command(self, op: int, turn: int, value: int):
        if op == ord("V"):
            self.audio.volume(min(100, value))
        elif op == ord("F") or (op == ord("X") and turn == self._turn_id):
            await self.stop()
            self.conversation_id = None
        elif op in (ord("S"), ord("W")):
            watch = op == ord("W")
            if watch and not self.profile.wake:
                self.emit("E", turn)
                return
            await self.stop()
            if not self.ready:
                self.emit("-")
                return
            self.audio.volume(min(100, value))
            self._turn_id = turn
            self.task = asyncio.create_task(self.begin(turn, watch))

    async def controls(self, reader):
        try:
            while True:
                await self.command(*await reader.readexactly(3))
        except (asyncio.IncompleteReadError, ConnectionError):
            return
        finally:
            await self.stop()
