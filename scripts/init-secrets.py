"""Generate per-checkout credentials without replacing an existing configuration."""

import base64
from pathlib import Path
import secrets

target = Path("secrets.yaml")
if not target.exists():
    template = Path("secrets.example.yaml").read_text()
    credentials = (
        template.replace("GENERATE_API", base64.b64encode(secrets.token_bytes(32)).decode())
        .replace("GENERATE_FALLBACK", secrets.token_hex(12))
    )
    with target.open("x") as file:
        target.chmod(0o600)
        file.write(credentials)
    print("Created secrets.yaml. Add Wi-Fi details before flashing.")
