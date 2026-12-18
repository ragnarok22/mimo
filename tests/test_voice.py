"""Push-to-talk, interrupted turns and recovery on the loopback server."""

import asyncio
from types import SimpleNamespace
from unittest.mock import patch

from tests.voice_fixture import AssistFixture, event
from voice.assist import Assist
from voice.pipeline import PipelineRun


class VoiceTests(AssistFixture):
    async def test_follow_up_rotates_and_forgets(self):
        await self.start()
        for turn, expected in enumerate((None, "first", "rotated", None), 1):
            if turn == 4:
                self.command("F")
            self.command("S", turn)
            run = await self.next_input("assist_pipeline/run")
            self.assertEqual(run.get("conversation_id"), expected)
            rid = run["id"]
            ws = self.connections[-1]
            await event(ws, rid, "run-start", conversation_id="first",
                        runner_data={"stt_binary_handler_id": 42})
            await event(ws, rid, "stt-end")
            output = {"conversation_id": "rotated"} if turn == 2 else {}
            await event(ws, rid, "intent-end", intent_output=output)
            await event(ws, rid, "run-end")
            for op in ("T", "M", "M", "D"):
                await self.frame(op, turn)
            await self.next_input("unsubscribe_events")

    async def test_native_simulator(self):
        async with self.native() as native:
            for _ in range(2):
                ws, rid = await self.begin_turn()
                await asyncio.sleep(0.1)
                await self.respond(ws, rid)
                unsub = await self.next_input("unsubscribe_events")
                self.assertEqual(unsub["subscription"], rid)
            self.assertEqual(await asyncio.wait_for(native, 6), 0)
            self.assertEqual(self.audio_requests, [None, None])

    async def test_speech_volume_and_cancel(self):
        await self.start()
        self.command("S")
        ws, rid = await self.begin_turn()
        await self.respond(ws, rid)
        await self.frame("T", 1)
        self.assertEqual([await self.frame("M", 1) for _ in range(6)], list(range(6)))
        self.assertGreater(await self.frame("A", 1), 0)
        self.command("V", value=17)
        await asyncio.sleep(0.05)
        self.assertAlmostEqual(self.audio._speaker.get_master_volume(), 0.17, places=4)
        self.command("X")
        await self.next_input("unsubscribe_events")
        self.assertIsNone(self.audio._speaker)

    async def test_stop_during_capture_and_stale_event(self):
        await self.start()
        self.command("S")
        ws, rid = await self.begin_turn()
        self.command("X")
        self.assertEqual((await self.next_input("unsubscribe_events"))["subscription"], rid)
        self.command("S", 2)
        _, new_id = await self.begin_turn()
        self.assertGreater(new_id, rid + 1)
        await event(ws, rid, "error", code="late")
        await event(ws, new_id, "stt-end")
        await event(ws, new_id, "intent-end")
        await event(ws, new_id, "run-end")
        await self.frame("T", 2)
        self.assertEqual([await self.frame("M", 2) for _ in range(2)], [1, 3])
        await self.frame("D", 2)
        self.assertEqual(self.audio_requests, [])

    async def test_error_then_reconnect_without_replay(self):
        await self.start()
        self.command("S")
        ws, rid = await self.begin_turn()
        with self.assertLogs("mimo", "ERROR") as logs:
            await event(ws, rid, "error", code="stt-no-text-recognized", message="PRIVATE")
            await self.frame("E", 1)
        self.assertNotIn("PRIVATE", str(logs.output))
        self.command("S", 2)
        await self.begin_turn()
        await ws.close()
        await self.frame("-")
        await self.frame("+")
        self.assertEqual(len(self.connections), 2)
        self.assertEqual(self.run_count, 2)

    async def test_invalid_pipeline_and_missing_speech(self):
        await self.start()
        self.command("S")
        rid = (await self.next_input("assist_pipeline/run"))["id"]
        await self.connections[-1].send_json(
            {
                "type": "result",
                "id": rid,
                "success": False,
                "error": {"code": "pipeline-not-found"},
            }
        )
        await self.frame("E", 1)
        self.command("S", 2)
        ws, rid = await self.begin_turn()
        await event(ws, rid, "stt-end")
        await event(ws, rid, "intent-end")
        await event(ws, rid, "tts-start")
        await event(ws, rid, "run-end")
        await event(ws, rid, "error", code="timeout")
        await self.frame("T", 2)
        self.assertEqual([await self.frame("M", 2) for _ in range(3)], [1, 3, 4])
        await self.frame("E", 2)
        self.assertIsNone(self.audio._speaker)

    async def test_validation_failure_then_retry_on_same_connection(self):
        await self.start()
        with patch.object(self.audio, "capture", side_effect=AssertionError("Unexpected mic")):
            for turn, stage in enumerate(("speech-to-text", "text-to-speech", "PRIVATE"), 1):
                self.command("S", turn)
                run = await self.next_input("assist_pipeline/run")
                with self.assertLogs("mimo", "ERROR") as logs:
                    await self.connections[0].send_json(
                        {
                            "type": "result",
                            "id": run["id"],
                            "success": False,
                            "error": {
                                "code": "validation-error",
                                "message": f"the pipeline does not support {stage}",
                            },
                        }
                    )
                    await self.frame("E", turn)
                message = logs.output[0]
                self.assertIn("make voice-check", message)
                self.assertNotIn("PRIVATE", message)
                if stage != "PRIVATE":
                    self.assertIn(f"lacks {stage}", message)
                self.assertTrue(self.input.empty())
        self.command("S", 4)
        ws, rid = await self.begin_turn()
        await event(ws, rid, "stt-end")
        await event(ws, rid, "intent-end")
        await event(ws, rid, "run-end")
        await self.frame("T", 4)
        self.assertEqual([await self.frame("M", 4) for _ in range(2)], [1, 3])
        await self.frame("D", 4)
        self.assertEqual(len(self.connections), 1)

    async def test_capture_limit(self):
        await self.start()
        with patch("voice.pipeline.CAPTURE_TIMEOUT", 0.3):
            self.command("S")
            await self.begin_turn()
            await self.frame("E", 1)
            await self.next_input("unsubscribe_events")

    async def test_cancel_before_turn_starts(self):
        client = Assist(self.config, self.audio, lambda *_: self.fail("Unexpected event"))
        client.ws = SimpleNamespace(closed=False)
        reader = asyncio.StreamReader()
        reader.feed_data(bytes([ord("S"), 7, 65, ord("X"), 7, 0]))
        reader.feed_eof()
        await client.controls(reader)
        self.assertIsNone(client.active)
        self.assertIsNone(client.task)

    def test_run_filters_messages_before_enforcing_backpressure(self):
        run = PipelineRun(2, 7, False)
        for _ in range(run.events.maxsize):
            run.accept({"id": 2, "type": "result", "success": True})
        run.accept({"id": 1, "type": "result", "success": True})
        run.accept({"id": 2, "type": "event", "event": {"type": "intent-progress"}})
        with self.assertRaises(ConnectionError):
            run.accept({"id": 2, "type": "event", "event": {"type": "run-end"}})
