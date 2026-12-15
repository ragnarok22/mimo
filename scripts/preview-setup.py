"""Connect the offline SDL preview to a loopback copy of the embedded Wi-Fi page."""

import json
import os
import socket
import subprocess
import sys
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from tempfile import TemporaryDirectory
from threading import Thread

PAGE = Path("factory/components/captive_portal/index.html").read_bytes()
NETWORKS = [
    {"ssid": "Coconut Club", "signal": -38, "locked": True},
    {"ssid": "Studio", "signal": -58, "locked": True},
    {"ssid": "Garden", "signal": -74, "locked": False},
]


class Preview(BaseHTTPRequestHandler):
    def log_message(self, *_):
        pass

    def reply(self, content, kind):
        self.send_response(200)
        self.send_header("Content-Type", kind)
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(content)

    def do_GET(self):
        if self.path == "/":
            self.reply(PAGE, "text/html; charset=utf-8")
        elif self.path == "/networks":
            data = {
                "preview": True,
                "device": "Cloudy-ab1234",
                "networks": NETWORKS,
                "status": "idle",
            }
            self.reply(json.dumps(data).encode(), "application/json")
        else:
            self.send_error(404)

    def do_POST(self):
        # Only mock events, never SSIDs or passwords. Refuse cross-origin requests.
        if (
            self.headers.get("Origin") != self.server.origin
            or self.headers.get("X-Mimo-Setup") != "1"
            or self.path not in {"/j", "/e", "/w", "/a", "/r"}
            or self.headers.get("Content-Length", "0") != "0"
        ):
            self.send_error(403)
            return
        self.server.channel.sendall(self.path[-1].encode())
        self.reply(b"OK", "text/plain")


if __name__ == "__main__":
    with ThreadingHTTPServer(("127.0.0.1", 0), Preview) as server:
        parent, child = socket.socketpair()
        with parent, child, TemporaryDirectory(prefix="mimo-setup-") as preferences:
            server.channel = parent
            server.origin = f"http://127.0.0.1:{server.server_port}"
            Thread(target=server.serve_forever, daemon=True).start()
            print(
                f"Open {server.origin} on this Mac. Demo only. Do not enter real credentials.",
                flush=True,
            )
            env = {
                **os.environ,
                "MIMO_SETUP": "1",
                "MIMO_SETUP_FD": str(child.fileno()),
            }
            env["ESPHOME_PREFDIR"] = preferences
            env.pop("MIMO_VOICE_FD", None)
            try:
                sys.exit(
                    subprocess.call([sys.argv[1]], pass_fds=(child.fileno(),), env=env)
                )
            except KeyboardInterrupt:
                sys.exit(130)
            finally:
                server.shutdown()
