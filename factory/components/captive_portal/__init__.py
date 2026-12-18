"""Mimo's ESP32-only captive portal. Shared by the credential-free USB profiles."""

import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import web_server_base, wifi
from esphome.const import CONF_ID

from .page import render_page

DEPENDENCIES = ["wifi"]
AUTO_LOAD = ["web_server_base", "socket"]
DOMAIN = "captive_portal"
namespace = cg.esphome_ns.namespace(DOMAIN)
CaptivePortal = namespace.class_("CaptivePortal", cg.Component)
Mode = namespace.enum("Mode", is_class=True)
PROFILES = ("factory", "assist", "tailscale", "hermes")


def _sockets(config):
    web_server_base.consume_captive_dns_sockets(config, DOMAIN)
    return config


CONFIG_SCHEMA = cv.All(
    cv.Schema(
        {
            cv.GenerateID(): cv.declare_id(CaptivePortal),
            cv.Optional("profile", default="factory"): cv.one_of(*PROFILES),
        }
    ).extend(cv.COMPONENT_SCHEMA),
    cv.only_on_esp32,
    _sockets,
)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    cg.add_define("USE_CAPTIVE_PORTAL")
    wifi.request_wifi_scan_results_lock()
    profile = config["profile"]
    cg.add(var.set_mode(getattr(Mode, profile.capitalize())))
    cg.add(var.set_page(render_page(profile)))
