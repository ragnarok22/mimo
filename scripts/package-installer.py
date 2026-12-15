"""Stage only the audited public profile and pinned Web Serial bundle for Pages."""

import hashlib
import io
import json
from pathlib import Path
import re
import shutil
import subprocess
import tarfile
from urllib.request import urlopen

FACTORY = Path(".esphome/build/mimo-voice/build/firmware.factory.bin")
DEST = Path(".build/installer")
BUNDLE = "https://github.com/espressif/esptool-js/releases/download/v0.7.1/esptool-js-0.7.1.tgz"
SHA256 = "2fec38259eaeb65aacfac87806625c2da6d2296da59c6dfaee7debba9f63f6b9"


def check_firmware(data):
    # Merged S3 bootloader at 0, partition table at 32 KiB, app at 64 KiB.
    if not 0x10070 < len(data) <= 0xFD0000 or len(data) % 4:
        raise ValueError("Unexpected image size")
    for offset in (0, 0x10000):
        if (data[offset] != 0xE9 or data[offset + 3] >> 4 != 5
                or data[offset + 12:offset + 14] != b"\x09\x00"):
            raise ValueError("Expected ESP32-S3 with 32 MB flash")
    if data[0x8000:0x8002] != b"\xaa\x50" or data[0x10050:0x10070].rstrip(b"\0") != b"mimo-voice":
        raise ValueError("A merged mimo-voice factory image is required")


def bundle():
    with urlopen(BUNDLE, timeout=45) as response:
        raw = response.read(2_000_000)
    if hashlib.sha256(raw).hexdigest() != SHA256:
        raise ValueError("Unexpected esptool-js release")
    with tarfile.open(fileobj=io.BytesIO(raw), mode="r:gz") as package:
        return {out: package.extractfile("package/" + name).read()
                for name, out in (("bundle.js", "esptool.mjs"), ("LICENSE", "esptool-LICENSE.txt"))}


def package():
    data = FACTORY.read_bytes()
    check_firmware(data)
    revision = subprocess.check_output(["git", "rev-parse", "HEAD"], text=True).strip()
    if not re.fullmatch("[0-9a-f]{40}", revision):
        raise ValueError("Missing build revision")
    manifest = {
        "board": "ESP32-S3-Touch-AMOLED-1.75C",
        "profile": "factory",
        "version": revision,
        "size": len(data),
        "sha256": hashlib.sha256(data).hexdigest(),
        # The ESP ROM/stub verifies flashed bytes via MD5.
        "md5": hashlib.md5(data, usedforsecurity=False).hexdigest(),
    }
    runtime = bundle()
    if DEST.exists():
        shutil.rmtree(DEST)
    DEST.mkdir(parents=True)
    for name in ("index.html", "app.mjs", "flash.mjs", "style.css"):
        shutil.copyfile(Path("installer") / name, DEST / name)
    for name, content in runtime.items():
        (DEST / name).write_bytes(content)
    (DEST / "mimo.factory.bin").write_bytes(data)
    (DEST / "firmware.json").write_text(json.dumps(manifest, indent=2) + "\n")
    print(f"Staged {revision[:8]} · {len(data)} bytes · SHA-256 {manifest['sha256']}")


if __name__ == "__main__":
    package()
