"""Provider handoff does not leak connection or turn events across services."""

import asyncio
import unittest
from unittest.mock import Mock

from voice.assist import Assist
from voice.hermes import Hermes
from voice.router import VoiceRouter, profile_environment
from voice.transport import VoiceError


class SelectionTests(unittest.IsolatedAsyncioTestCase):
    async def test_selection_and_retired_events(self):
        events = []
        closed = []

        class Fake:
            def __init__(self, name, audio, emit):
                self.name = name
                self.emit = emit

            async def connect(self):
                self.emit("+")
                await asyncio.Future()

            async def stop(self):
                closed.append(self.name)
                self.emit("-")

        class A(Fake):
            profile = Assist.profile

        class B(Fake):
            profile = Hermes.profile

        bindings = [(A, "a"), (B, "b")]
        router = VoiceRouter(bindings, Mock(), lambda *frame: events.append(frame))
        self.addAsyncCleanup(router.close)
        self.assertEqual(
            profile_environment(bindings),
            {"MIMO_VOICE_OPTIONS": "6", "MIMO_VOICE_WAKE": "2"},
        )
        await router.select(1, 10)
        await asyncio.sleep(0)
        first = router.provider
        await router.select(2, 11)
        first.emit("A", 1, 23)
        await asyncio.sleep(0)
        self.assertEqual(closed, ["a"])
        self.assertEqual(events, [("P", 10, 1), ("+", 0, 0), ("P", 11, 2), ("+", 0, 0)])
        await router.select(99, 12)
        self.assertIsNone(router.provider)
        self.assertEqual(closed, ["a", "b"])

    def test_no_profiles(self):
        with self.assertRaises(VoiceError):
            profile_environment([])

    async def test_native_selection_and_restart(self):
        import os
        import tempfile
        from unittest.mock import patch

        from voice.__main__ import launch_profiles

        class FakeAssist(Assist):
            async def connect(self):
                self.emit("+")
                await asyncio.Future()

        class FakeHermes(Hermes):
            async def connect(self):
                self.emit("+")
                await asyncio.Future()

        program = ".esphome/build/mimo-check/.pioenvs/mimo-check/program"
        bindings = [(FakeAssist, Mock()), (FakeHermes, Mock())]
        with (
            tempfile.TemporaryDirectory() as prefs,
            patch.dict(
                os.environ,
                SDL_VIDEODRIVER="dummy",
                ESPHOME_PREFDIR=prefs,
                ESPHOME_SNAPSHOT_DIR=prefs,
                MIMO_TEST_SWITCH="1",
            ),
        ):
            for _ in range(2):
                code = await asyncio.wait_for(launch_profiles(program, bindings, Mock()), 15)
                self.assertEqual(code, 0)
                os.environ["MIMO_TEST_RESTORE_PROVIDER"] = "1"
