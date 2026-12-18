"""Validation at the ESPHome build boundary."""

import unittest

from esphome import config_validation as cv

from firmware.components.mimo_hermes import endpoint, key


class FirmwareConfigTests(unittest.TestCase):
    def test_https_only(self):
        for url in ("https://hermes.invalid/v1", "https://gateway.invalid:8443/audio/v1"):
            self.assertEqual(endpoint(url), url)
        for url in (
            "http://localhost/v1",
            "https://user:token@host/v1",
            "https://host/v1?token=test",
            "https://host/v1#fragment",
            "https://host:65536/v1",
            "https://host/../v1",
            "https://host/v1\r\nHeader: value",
            "https://host",
        ):
            with self.subTest(url=url), self.assertRaises(cv.Invalid):
                endpoint(url)

    def test_bearer_header(self):
        self.assertEqual(key("test-token"), "test-token")
        for value in ("", "a b", "a\nContent-Type:test", "a\r", "x" * 513):
            with self.assertRaises(cv.Invalid):
                key(value)
