"""Pipeline inspection, authentication and TTS boundaries."""

import asyncio
import io
import tempfile
import unittest
from contextlib import chdir
from pathlib import Path
from unittest.mock import patch

from yarl import URL

from voice.__main__ import check, settings
from voice.assist import Assist, Config, VoiceError, download
from voice.audio import amplitude
from tests.voice_fixture import AssistFixture


class VoiceSettingsTests(unittest.TestCase):
    def setUp(self):
        directory = self.enterContext(tempfile.TemporaryDirectory())
        self.enterContext(chdir(directory))

    def test_prompts_only_for_missing_credentials(self):
        for env, ask_url, ask_token in (
            (None, True, True),
            ("HA_URL=https://ha.test\nHA_TOKEN='  '", False, True),
            ("HA_URL=\nHA_TOKEN=fake", True, False),
            ('HA_URL="https://ha.test"\nHA_TOKEN=fake', False, False),
        ):
            with (
                self.subTest(env=env),
                patch("sys.stdin.isatty", return_value=True),
                patch("builtins.input", return_value="https://ha.test") as url_prompt,
                patch("getpass.getpass", return_value="fake") as token_prompt,
            ):
                if env is not None:
                    Path(".env").write_text(env)
                self.assertEqual(settings(), Config(URL("https://ha.test"), "fake"))
                self.assertEqual(url_prompt.called, ask_url)
                self.assertEqual(token_prompt.called, ask_token)

    def test_dotenv_overrides_toml_per_field(self):
        Path(".env").write_text("HA_URL=https://ha.test\nHA_TOKEN=")
        Path("voice.local.toml").write_text(
            'url = "https://old.test"\ntoken = "local"\npipeline = "es"'
        )
        self.assertEqual(settings(), Config(URL("https://ha.test"), "local", "es"))


class ConfigurationTests(AssistFixture):
    async def inspect(self, pipeline):
        config = Config(self.config.url, self.config.token, pipeline)
        with patch("sys.stdout", new_callable=io.StringIO) as output:
            task = asyncio.create_task(check(config))
            self.addCleanup(task.cancel)
            request = await self.next_input("assist_pipeline/pipeline/list")
            await self.connections[-1].send_json(
                {
                    "type": "result",
                    "id": request["id"],
                    "success": True,
                    "result": {
                        "preferred_pipeline": "en",
                        "pipelines": [
                            {
                                "id": "en",
                                "name": "English",
                                "stt_engine": None,
                                "tts_engine": None,
                            },
                            {
                                "id": "es",
                                "name": "Español",
                                "wake_word_entity": "wake_word.lab",
                                "wake_word_id": "hey_jarvis",
                                "conversation_engine": "conversation.demo",
                                "prefer_local_intents": False,
                                "stt_engine": "stt.whisper",
                                "tts_engine": "tts.piper",
                                "private": "PRIVATE",
                            },
                        ],
                    },
                }
            )
            await asyncio.wait_for(task, 3)
            return output.getvalue()

    async def test_inspect_preferred_and_override_without_voice_run(self):
        default = await self.inspect("")
        self.assertIn('"English" [selected, preferred]', default)
        self.assertIn("Speech-to-text: None", default)
        self.assertIn("Text-to-speech: None", default)
        override = await self.inspect("es")
        self.assertIn('"Español" [selected]', override)
        self.assertIn('"English" [preferred]', override)
        self.assertIn('pipeline = "es"', override)
        self.assertIn("wake_word.lab", override)
        self.assertIn("hey_jarvis", override)
        self.assertIn('Conversation agent: "conversation.demo"', override)
        self.assertIn("Prefer local commands: no", override)
        self.assertIn("stt.whisper", override)
        self.assertIn("tts.piper", override)
        self.assertNotIn("PRIVATE", override)
        self.assertNotIn(self.config.token, override)
        with self.assertRaisesRegex(VoiceError, "Selected assistant not found"):
            await self.inspect("absent")
        self.assertTrue(self.input.empty())
        self.assertEqual(self.run_count, 0)

    async def test_auth_rejected(self):
        self.reject_auth = True
        client = Assist(self.config, self.audio, lambda *_: self.fail("Unexpected event"))
        with self.assertRaisesRegex(VoiceError, "Authentication"):
            await asyncio.wait_for(client.connect(), 3)
        self.assertTrue(self.input.empty())

    async def test_audio_url_and_credentials(self):
        self.assertNotIn("fake", repr(self.config))
        for url in (
            "https://other.example/api/tts_proxy/x",
            "//other.example/file",
            "/api/config",
        ):
            with self.assertRaises(VoiceError):
                await download(None, self.config.url, url)
        for url in (
            "file:///tmp/demo",
            "https://user:pwd@example.org",
            "https://example.org/api",
        ):
            with self.assertRaises(ValueError):
                Config(URL(url), "fake")
        self.assertEqual(amplitude([0] * 32), 0)
        self.assertEqual(amplitude([-30000, 30000]), 255)
