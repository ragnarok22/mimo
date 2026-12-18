"""Plan, validate and package only the public, unconfigured USB images."""

import hashlib
import json
import re
import shutil
from argparse import ArgumentParser
from pathlib import Path

CATALOG = Path("boards/release.json")
SLUG = re.compile(r"[a-z0-9]+(?:-[a-z0-9]+)*")


def version(tag):
    # Tags may contain slashes or characters with special meaning in gh asset names.
    if not tag:
        raise ValueError("Missing version")
    safe = re.sub(r"[^A-Za-z0-9._-]+", "-", tag)
    if safe != tag or len(safe) > 100:
        safe = f"{safe[:90]}-{hashlib.sha256(tag.encode()).hexdigest()[:10]}"
    return safe


def plan(catalog, tag):
    result = []
    for board, spec in catalog.items():
        if not SLUG.fullmatch(board) or not spec["profiles"]:
            raise ValueError("Invalid board or empty profile list")
        for profile, (config, project) in spec["profiles"].items():
            if not SLUG.fullmatch(profile) or not SLUG.fullmatch(project):
                raise ValueError("Invalid profile or ESPHome project")
            if not re.fullmatch(r"[a-z0-9/-]+\.yaml", config) or config.startswith("/"):
                raise ValueError("Invalid configuration path")
            result.append(
                {
                    "board": board,
                    "profile": profile,
                    "config": config,
                    "file": f"{board}-{profile}-{version(tag)}.bin",
                }
            )
    if not result or len({item["file"] for item in result}) != len(result):
        raise ValueError("Missing images or duplicate asset names")
    return result


def validate(data, spec, profile):
    # ESP image header and the project_name in esp_app_desc_t.
    offset = spec["app_offset"]
    if not offset + 112 < len(data) <= spec["flash_mb"] * 1024 * 1024:
        raise ValueError("Unexpected USB image size")
    for base in (0, offset):
        chip = int.from_bytes(data[base + 12 : base + 14], "little")
        flash = 1 << (data[base + 3] >> 4)
        if data[base] != 0xE9 or chip != spec["chip_id"] or flash != spec["flash_mb"]:
            raise ValueError("Wrong chip or flash capacity")
    project = spec["profiles"][profile][1]
    if data[offset + 80 : offset + 112].rstrip(b"\0") != project.encode():
        raise ValueError("Wrong ESPHome project")
    if data.count(f'<body data-profile="{profile}">'.encode()) != 1:
        raise ValueError("Missing or mismatched first-boot portal")
    if any(
        marker in data
        for marker in (b"YOUR_WIFI_SSID", b"ci-only", b"https://chat.invalid/v1")
    ):
        raise ValueError("Refusing a CI or personal build")


def collect(catalog, tag, directory):
    pending = {item["file"]: item for item in plan(catalog, tag)}
    if set(pending) != {p.name for p in directory.iterdir()}:
        raise ValueError("Incomplete or unexpected release assets")
    lines = []
    for name in sorted(pending):
        item = pending[name]
        data = (directory / name).read_bytes()
        validate(data, catalog[item["board"]], item["profile"])
        lines.append(f"{hashlib.sha256(data).hexdigest()}  {name}\n")
    (directory / "SHA256SUMS").write_text("".join(lines))


def main():
    parser = ArgumentParser()
    parser.add_argument("command", choices=["plan", "stage", "collect"])
    parser.add_argument("version")
    parser.add_argument("--file")
    args = parser.parse_args()
    catalog = json.loads(CATALOG.read_text())
    entries = plan(catalog, args.version)
    out = Path(".build/release")
    if args.command == "plan":
        print(json.dumps({"include": entries}, separators=(",", ":")))
    elif args.command == "stage":
        item = next(entry for entry in entries if entry["file"] == args.file)
        spec = catalog[item["board"]]
        project = spec["profiles"][item["profile"]][1]
        source = Path(".esphome/build") / project / "build/firmware.factory.bin"
        validate(source.read_bytes(), spec, item["profile"])
        out.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(source, out / item["file"])
    else:
        collect(catalog, args.version, out)


if __name__ == "__main__":
    main()
