"""Route a private simulator socket to exactly one configured voice session."""

import asyncio
import logging

from .transport import VoiceError


class VoiceRouter:
    def __init__(self, bindings, audio, emit):
        self.options = {kind.profile.id: (kind, config) for kind, config in bindings}
        self.audio = audio
        self.emit = emit
        self.provider = None
        self.connection = None
        self.owner = None

    async def close(self):
        # Retire events before cancelling. An audio callback may already be queued.
        self.owner = None
        if self.connection:
            self.connection.cancel()
            await asyncio.gather(self.connection, return_exceptions=True)
            self.connection = None
        if self.provider:
            await self.provider.stop()
            self.provider = None

    async def _connect(self, provider):
        try:
            await provider.connect()
        except Exception as exc:  # noqa: BLE001 - isolate adapter failure and keep the UI reachable
            # Keep the selector available after a configuration or authentication error.
            logging.getLogger("mimo").warning(
                "Voice connection failed (%s)", type(exc).__name__
            )
            await provider.stop()
            if self.provider is provider:
                self.emit("-")

    async def select(self, key, generation):
        await self.close()
        if key == 0:  # Leave onboarding without connecting to another service.
            self.emit("P", generation, key)
            return
        if key not in self.options:
            self.emit("-")
            return
        owner = self.owner = object()

        def forward(op, turn=0, value=0):
            if self.owner is owner:
                self.emit(op, turn, value)

        kind, config = self.options[key]
        self.provider = kind(config, self.audio, forward)
        # The acknowledgement separates all old events from the new connection.
        self.emit("P", generation, key)
        self.connection = asyncio.create_task(self._connect(self.provider))

    async def run(self, reader):
        try:
            while True:
                op, turn, value = await reader.readexactly(3)
                if op == ord("P"):
                    await self.select(value, turn)
                elif self.provider:
                    await self.provider.command(op, turn, value)
        except (asyncio.IncompleteReadError, ConnectionError):
            return
        finally:
            await self.close()


def profile_environment(bindings):
    if not bindings:
        raise VoiceError("Configure at least one voice provider in .env.")
    profiles = [kind.profile for kind, _ in bindings]
    return {
        "MIMO_VOICE_OPTIONS": str(sum(1 << p.id for p in profiles)),
        "MIMO_VOICE_WAKE": str(sum(1 << p.id for p in profiles if p.wake)),
    }
