"""Wake-word detection, handoff and rearming with the native simulator."""

import asyncio
from unittest.mock import patch

from tests.voice_fixture import AssistFixture, event


class WakeTests(AssistFixture):
    async def test_wake_then_speech_in_one_run(self):
        await self.start()
        with patch("voice.pipeline.CAPTURE_TIMEOUT", 0.3):
            self.command("W")
            ws, rid = await self.begin_watch()
            await asyncio.sleep(0.35)
            self.assertTrue(self.frames.empty())
            await event(ws, rid, "wake_word-end", wake_word_output={"wake_word_id": "test"})
            await self.frame("L", 1)
            await event(ws, rid, "stt-start")
            await self.respond(ws, rid)
            await self.frame("T", 1)
            await self.next_input("unsubscribe_events")
            self.assertEqual(self.run_count, 1)
            self.assertEqual(self.audio_requests, [None])

    async def test_quiet_watch_timeout_and_manual_takeover(self):
        await self.start()
        self.command("W")
        ws, rid = await self.begin_watch()
        await event(ws, rid, "wake_word-end", wake_word_output={})
        await event(ws, rid, "error", code="wake-word-timeout")
        await self.frame("D", 1)
        await self.next_input("unsubscribe_events")
        self.command("W", 2)
        ws, rid = await self.begin_watch()
        self.command("S", 3)
        await self.next_input("unsubscribe_events")
        await self.begin_turn()
        await event(ws, rid, "stt-start")
        self.command("X", 3)
        await self.next_input("unsubscribe_events")
        self.assertTrue(self.frames.empty())

    async def test_missing_wake_provider(self):
        await self.start()
        self.command("W")
        ws, rid = await self.begin_watch()
        with self.assertLogs("mimo", "ERROR") as logs:
            await event(ws, rid, "error", code="wake-engine-missing", message="PRIVATE")
            await self.frame("E", 1)
        self.assertIn("make voice-check", logs.output[0])
        self.assertNotIn("PRIVATE", logs.output[0])

    async def test_native_wake_rearms_then_disables(self):
        async with self.native(MIMO_TEST_WAKE="1") as native:
            ws, rid = await self.begin_watch()
            await asyncio.sleep(1)
            await event(ws, rid, "stt-start")
            await asyncio.sleep(0.2)
            await self.respond(ws, rid)
            await self.next_input("unsubscribe_events")
            second = await self.next_input("assist_pipeline/run")
            self.assertEqual(second["start_stage"], "wake_word")
            unsub = await self.next_input("unsubscribe_events")
            self.assertEqual(unsub["subscription"], second["id"])
            self.assertEqual(await asyncio.wait_for(native, 4), 0)
            self.assertEqual(self.run_count, 2)
