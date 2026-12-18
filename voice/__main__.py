"""Launch the native simulator with a private, inherited voice-provider channel."""

import asyncio
import getpass
import json
import logging
import os
import socket
import sys
import tomllib
from pathlib import Path

from dotenv import dotenv_values
from yarl import URL

from .assist import Assist, Config, VoiceError, list_pipelines
from .audio import Audio
from .hermes import Hermes, HermesConfig
from .router import VoiceRouter, profile_environment


def settings(*, prompt=True):
    path = Path("voice.local.toml")
    try:
        env = dotenv_values(".env", interpolate=False)
        values = tomllib.loads(path.read_text()) if path.exists() else {}
        url = (env.get("HA_URL") or "").strip() or values.get("url", "").strip()
        token = (env.get("HA_TOKEN") or "").strip() or values.get("token", "").strip()
        if not prompt and not (url and token):
            return None
        if not url:
            url = input(
                "Home Assistant base URL (including http:// or https://): "
            ).strip()
        if not token:
            if not sys.stdin.isatty():
                raise VoiceError(
                    "Set HA_TOKEN in .env, set token in voice.local.toml or use a terminal."
                )
            token = getpass.getpass("Home Assistant long-lived access token: ").strip()
        config = Config(URL(url), token, values.get("pipeline", "").strip())
    except (ValueError, AttributeError, OSError, EOFError):
        raise VoiceError(
            "Check the base URL and token in .env, voice.local.toml or the prompts."
        ) from None
    if config.url.scheme == "http":
        logging.getLogger("mimo").warning(
            "HTTP sends token and audio unencrypted. Only use a trusted LAN."
        )
    return config


def hermes_settings():
    values = {**dotenv_values(".env", interpolate=False), **os.environ}
    try:
        return HermesConfig(
            URL(values.get("HERMES_CHAT_URL", "")),
            URL(values.get("HERMES_AUDIO_URL", "")),
            values.get("HERMES_CHAT_KEY", ""),
            values.get("HERMES_AUDIO_KEY", ""),
            values.get("HERMES_MODEL", "hermes-agent"),
        )
    except (ValueError, TypeError, AttributeError):
        raise VoiceError(
            "Set valid HERMES_CHAT_URL, HERMES_AUDIO_URL and separate keys in .env."
        ) from None


async def check(config):
    preferred, pipelines = await list_pipelines(config)
    selected = config.pipeline or preferred
    selected_pipeline = None
    for pipeline in pipelines:
        pid = pipeline["id"]
        markers = []
        if pid == selected:
            markers.append("selected")
            selected_pipeline = pipeline
        if pid == preferred:
            markers.append("preferred")
        label = f" [{', '.join(markers)}]" if markers else ""
        # Escape terminal controls, including those in custom pipeline names.
        print(f"{json.dumps(pipeline['name'], ensure_ascii=False)}{label}")
        print(f"  pipeline = {json.dumps(pid)}")
        for key, stage in (
            ("wake_word_entity", "Wake word provider"),
            ("wake_word_id", "Wake word"),
            ("conversation_engine", "Conversation agent"),
            ("stt_engine", "Speech-to-text"),
            ("tts_engine", "Text-to-speech"),
        ):
            engine = pipeline.get(key)
            print(f"  {stage}: {json.dumps(engine) if engine else 'None'}")
        local = pipeline.get("prefer_local_intents")
        if isinstance(local, bool):
            print(f"  Prefer local commands: {'yes' if local else 'no'}")
    if selected_pipeline is None:
        raise VoiceError(
            "Selected assistant not found. Check the pipeline ID in voice.local.toml."
        )
    if not selected_pipeline.get("stt_engine") or not selected_pipeline.get(
        "tts_engine"
    ):
        print(
            "Configure missing services in Home Assistant → Settings → Voice assistants."
        )
        print("Audio-native agents may handle both stages directly.")
    print("Configuration only. No audio was sent.")


def configured_profiles():
    profiles = []
    for kind, load in ((Assist, lambda: settings(prompt=False)), (Hermes, hermes_settings)):
        try:
            config = load()
        except VoiceError:
            logging.getLogger("mimo").info("Skipping unconfigured %s", kind.__name__)
            continue
        if config is not None:
            profiles.append((kind, config))
    return profiles


async def launch(program, config, audio, *, provider=Assist):
    return await launch_profiles(program, [(provider, config)], audio)


async def launch_profiles(program, bindings, audio, *, onboard=False):
    # There is no listening port. The simulator only inherits its end of this socket.
    parent, child = socket.socketpair()
    with parent, child:
        process = await asyncio.create_subprocess_exec(
            program,
            env={
                **{
                    k: v
                    for k, v in os.environ.items()
                    if not k.startswith("HERMES_") and k not in {"HA_TOKEN", "MIMO_ONBOARD"}
                },
                "MIMO_VOICE_FD": str(child.fileno()),
                **profile_environment(bindings),
                **({"MIMO_ONBOARD": "1"} if onboard else {}),
            },
            pass_fds=(child.fileno(),),
        )
        child.close()
        reader, writer = await asyncio.open_connection(sock=parent)

        def emit(op, turn=0, value=0):
            if not writer.is_closing():
                writer.write(bytes((ord(op), turn, value)))

        try:
            await VoiceRouter(bindings, audio, emit).run(reader)
        finally:
            writer.close()
            try:
                await asyncio.wait_for(process.wait(), 1)
            except TimeoutError:
                process.terminate()
                await process.wait()
        return process.returncode


if __name__ == "__main__":
    logging.basicConfig(level=logging.INFO, format="%(levelname)s %(message)s")
    try:
        if sys.argv[1] in {"--live", "--onboard"}:
            sys.exit(asyncio.run(launch_profiles(
                sys.argv[2], configured_profiles(), Audio(), onboard=sys.argv[1] == "--onboard"
            )))
        if sys.argv[1] == "--hermes":
            sys.exit(
                asyncio.run(
                    launch(sys.argv[2], hermes_settings(), Audio(), provider=Hermes)
                )
            )
        if sys.argv[1] == "--check":
            sys.exit(asyncio.run(check(settings())))
        sys.exit(asyncio.run(launch(sys.argv[1], settings(), Audio())))
    except VoiceError as exc:
        sys.exit(str(exc))
    except KeyboardInterrupt:
        sys.exit(130)
