"""Validate the real merged factory binary and reject private lookalikes."""

import runpy
import unittest

module = runpy.run_path("scripts/package-installer.py")


class FirmwareTests(unittest.TestCase):
    def test_factory_embeds_the_self_contained_preview(self):
        page = runpy.run_path("scripts/preview-setup.py")["PAGE"]
        self.assertIn(b"<style>", page)
        self.assertIn(b"<script>", page)
        self.assertNotIn(b'<link rel="stylesheet"', page)
        self.assertNotIn(b"<script src=", page)
        self.assertEqual(module["FACTORY"].read_bytes().count(page), 1)

    def test_public_profile(self):
        verify = module["check_firmware"]
        data = module["FACTORY"].read_bytes()
        verify(data)
        for offset in (0, 3, 12, 0x8000, 0x10000, 0x1000C, 0x10050):
            with self.subTest(offset=offset):
                changed = bytearray(data)
                changed[offset] ^= 0x10
                with self.assertRaises(ValueError):
                    verify(changed)
        with self.assertRaises(ValueError):
            verify(data[0x10000:])
