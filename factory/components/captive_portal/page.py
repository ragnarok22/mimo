"""Build the one self-contained response served by both the ESP32 and the preview."""

from pathlib import Path
from textwrap import indent

ROOT = Path(__file__).parent


def render_page(profile="factory") -> str:
    html = (ROOT / "index.html").read_text(encoding="utf-8")
    assets = (
        ('<link rel="stylesheet" href="style.css" />', "style", "style.css"),
        ('<script src="setup.js"></script>', "script", "setup.js"),
    )
    for reference, tag, filename in assets:
        if html.count(reference) != 1:
            raise ValueError(f"Expected exactly one reference to {filename} in the Wi-Fi page")
        content = (ROOT / filename).read_text(encoding="utf-8")
        html = html.replace(reference, f"<{tag}>\n{indent(content, '      ')}    </{tag}>")
    return html.replace("<body>", f'<body data-profile="{profile}">')
