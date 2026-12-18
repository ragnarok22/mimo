"""Release planning and fail-closed asset collection, including another board."""

import hashlib
import json
import runpy
import tempfile
import unittest
from pathlib import Path

release = runpy.run_path("scripts/firmware-release.py")
catalog = json.loads(release["CATALOG"].read_text())
plan, collect, validate = (release[name] for name in ("plan", "collect", "validate"))


def image(spec, profile):
    data = bytearray(120000)
    offset = spec["app_offset"]
    for base in (0, offset):
        data[base] = 0xE9
        data[base + 3] = (spec["flash_mb"].bit_length() - 1) << 4
        data[base + 12 : base + 14] = spec["chip_id"].to_bytes(2, "little")
    name = spec["profiles"][profile][1].encode()
    data[offset + 80 : offset + 80 + len(name)] = name
    data.extend(f'<body data-profile="{profile}">'.encode())
    return data


class ReleaseTests(unittest.TestCase):
    def test_board_and_profiles(self):
        entries = plan(catalog, "v1.2.3")
        names = {item["file"] for item in entries}
        for kind in ("factory", "assist", "hermes", "tailscale"):
            self.assertIn(f"waveshare-175c-{kind}-v1.2.3.bin", names)
        for item in entries:
            self.assertTrue(Path(item["config"]).is_file())
            self.assertNotIn(
                item["config"], ("device.yaml", "tailscale.yaml", "hermes.yaml")
            )

    def test_mixed_board_matrix_and_tag_paths(self):
        other = dict(
            catalog["waveshare-175c"], profiles={"factory": ["factory.yaml", "other"]}
        )
        entries = plan({**catalog, "extra": other}, "release/v1.2.3")
        self.assertEqual(len(entries), len(plan(catalog, "v1.2.3")) + 1)
        self.assertTrue(entries[-1]["file"].startswith("extra-factory-release-v1.2.3-"))
        self.assertTrue(all("/" not in item["file"] for item in entries))
        with self.assertRaises(ValueError):
            plan({"../extra": other}, "v1")

    def test_collection_and_image_guards(self):
        with tempfile.TemporaryDirectory() as tmp:
            out = Path(tmp)
            with self.assertRaises(ValueError):
                collect(catalog, "v1", out)
            expected = []
            for entry in plan(catalog, "v1"):
                spec, kind = catalog[entry["board"]], entry["profile"]
                data = image(spec, kind)
                for index in (0, 3, 12, spec["app_offset"] + 80, -2):
                    wrong = data.copy()
                    wrong[index] ^= 0x10 if index == 3 else 1
                    with self.assertRaises(ValueError):
                        validate(wrong, spec, kind)
                with self.assertRaises(ValueError):
                    validate(data + b"YOUR_WIFI_SSID", spec, kind)
                (out / entry["file"]).write_bytes(data)
                expected.append(f"{hashlib.sha256(data).hexdigest()}  {entry['file']}")
            extra = out / "private.bin"
            extra.touch()
            with self.assertRaises(ValueError):
                collect(catalog, "v1", out)
            extra.unlink()
            collect(catalog, "v1", out)
            self.assertEqual(
                sorted((out / "SHA256SUMS").read_text().splitlines()), sorted(expected)
            )
