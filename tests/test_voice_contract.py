"""Exercise the same wire contract against both desktop providers."""

import asyncio
import unittest
from unittest.mock import AsyncMock, Mock

from voice.assist import Assist
from voice.hermes import Hermes


class ProviderContractTests(unittest.IsolatedAsyncioTestCase):
    async def test_turn_ownership_and_stream_shutdown(self):
        for kind in (Assist, Hermes):
            with self.subTest(kind=kind):
                audio, emit = Mock(), Mock()
                provider = kind(Mock(), audio, emit)
                await provider.command(ord("S"), 7, 80)
                emit.assert_called_once_with("-")
                audio.volume.assert_not_called()

                provider.ws = Mock(closed=False)
                provider.online = True
                started = asyncio.Event()

                async def hold(*args, started=started):
                    started.set()
                    await asyncio.Future()

                provider._turn = hold
                await provider.command(ord("S"), 8, 45)
                await asyncio.wait_for(started.wait(), 1)
                audio.volume.assert_called_once_with(45)
                first = provider.task
                await provider.command(ord("X"), 7, 0)
                self.assertFalse(first.done())
                await provider.command(ord("X"), 8, 0)
                self.assertTrue(first.cancelled())
                self.assertIsNone(provider.active)

                reader = asyncio.StreamReader()
                reader.feed_data(b"S\x09\x56")
                reader.feed_eof()
                await provider.controls(reader)
                self.assertIsNone(provider.task)
                self.assertIsNone(provider.active)

    async def test_wake_is_opt_in(self):
        for kind in (Assist, Hermes):
            with self.subTest(kind=kind):
                emit = Mock()
                provider = kind(Mock(), Mock(), emit)
                provider.ws = Mock(closed=False)
                provider.online = True
                provider._turn = AsyncMock()
                await provider.command(ord("W"), 3, 70)
                if provider.profile.wake:
                    await provider.task
                    provider._turn.assert_awaited_once()
                else:
                    provider._turn.assert_not_called()
                    emit.assert_called_once_with("E", 3)
                await provider.stop()
