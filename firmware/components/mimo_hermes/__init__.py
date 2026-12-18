"""Build-time configuration for Mimo's personal ESP32 voice profile."""

import re

import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import esp32, microphone, speaker
from esphome.const import CONF_ID

AUTO_LOAD = ["json"]
DEPENDENCIES = ["esp32", "microphone", "speaker", "psram", "network"]
Hermes = cg.esphome_ns.namespace("mimo_hermes").class_("Hermes", cg.Component)


def endpoint(value):
    match = re.fullmatch(
        r"https://[a-zA-Z0-9.-]+(?::([0-9]{1,5}))?(?:/[a-zA-Z0-9_-]+)*/v1", value
    )
    if not match or not 1 <= int(match[1] or 443) <= 65535 or len(value) > 256:
        raise cv.Invalid(
            "Use an HTTPS base URL ending in /v1 without credentials or query"
        )
    return value


def printable(limit):
    def validate(value):
        if not 1 <= len(value) <= limit or not re.fullmatch(r"[!-~]+", value):
            raise cv.Invalid("Expected printable ASCII without whitespace")
        return value

    return validate


key = cv.sensitive(cv.All(cv.string_strict, printable(512)))


def credentials(config):
    names = {"chat_url", "chat_key", "audio_url", "audio_key"}
    if config["from_setup"]:
        if names.intersection(config):
            raise cv.Invalid("Setup credentials must be entered on the device")
    elif not names.issubset(config):
        raise cv.Invalid("Both Hermes base URLs and keys are required")
    return config


CONFIG_SCHEMA = cv.All(
    cv.Schema(
        {
            cv.GenerateID(): cv.declare_id(Hermes),
            cv.Required("microphone"): cv.use_id(microphone.Microphone),
            cv.Required("speaker"): cv.use_id(speaker.Speaker),
            cv.Optional("from_setup", default=False): cv.boolean,
            cv.Optional("chat_url"): cv.All(cv.string_strict, endpoint),
            cv.Optional("chat_key"): key,
            cv.Optional("audio_url"): cv.All(cv.string_strict, endpoint),
            cv.Optional("audio_key"): key,
            cv.Optional("model", default="hermes-agent"): cv.All(
                cv.string_strict, printable(128)
            ),
            cv.Optional("speech_threshold", default=400): cv.int_range(
                min=1, max=32767
            ),
            cv.Optional("silence_ms", default=700): cv.int_range(min=200, max=3000),
        }
    ).extend(cv.COMPONENT_SCHEMA),
    credentials,
)


async def to_code(config):
    esp32.request_http_client()
    esp32.require_full_certificate_bundle()
    mic = await cg.get_variable(config["microphone"])
    output = await cg.get_variable(config["speaker"])
    var = cg.new_Pvariable(
        config[CONF_ID],
        mic,
        output,
        config.get("chat_url", ""),
        config.get("chat_key", ""),
        config.get("audio_url", ""),
        config.get("audio_key", ""),
        config["model"],
        config["speech_threshold"],
        config["silence_ms"],
    )
    await cg.register_component(var, config)
