#!/usr/bin/env python3
"""AVR-11A: local HTTP server and browser launcher; no hardware writes."""
import hashlib
import functools
import http.server
import os
from pathlib import Path
import shutil
import subprocess
import sys
import webbrowser

ROOT = Path(__file__).resolve().parent
EXPECTED = "055163c1ad03c2cd10c31ca142f1b6e3a1f8ec23253850a23efe32edfa955a90"
PAGE = "urboot-only.html"
ALLOWED = {"/", "/" + PAGE, "/bin/urboot-only.bin"}

class Handler(http.server.SimpleHTTPRequestHandler):
    def do_GET(self):
        if self.path.split("?", 1)[0] not in ALLOWED:
            self.send_error(404)
            return
        if self.path.split("?", 1)[0] == "/":
            self.path = "/" + PAGE
        super().do_GET()

    def do_HEAD(self):
        if self.path.split("?", 1)[0] not in ALLOWED:
            self.send_error(404)
            return
        if self.path.split("?", 1)[0] == "/":
            self.path = "/" + PAGE
        super().do_HEAD()

    def end_headers(self):
        self.send_header("Cache-Control", "no-store")
        super().end_headers()

def check_files(root):
    if not (root / PAGE).is_file():
        raise RuntimeError("Missing " + PAGE)
    data = (root / "bin" / "urboot-only.bin").read_bytes()
    if len(data) != 32768 or hashlib.sha256(data).hexdigest() != EXPECTED:
        raise RuntimeError("Urboot image SHA-256/size mismatch; refusing to launch")
    print("IMAGE SHA-256 PASS: " + EXPECTED.upper(), flush=True)

def open_browser(url):
    # Prefer Chrome/Edge explicitly: WebUSB is required.
    folders = [os.environ.get(k) for k in ("PROGRAMFILES", "PROGRAMFILES(X86)", "LOCALAPPDATA")]
    relatives = ("Google/Chrome/Application/chrome.exe", "Microsoft/Edge/Application/msedge.exe")
    candidates = [Path(p) / rel for rel in relatives for p in folders if p]
    candidates += [Path(p) for name in ("chrome", "msedge", "chromium", "google-chrome")
                   if (p := shutil.which(name))]
    for exe in candidates:
        if exe.is_file():
            try:
                subprocess.Popen([str(exe), url])
                return True
            except OSError:
                continue
    print("Chrome/Edge not found automatically. Opening default browser.", flush=True)
    return webbrowser.open(url)

def make_server(root, ports=range(8767, 8778)):
    handler = functools.partial(Handler, directory=str(root))
    for port in ports:
        try:
            return http.server.ThreadingHTTPServer(("127.0.0.1", port), handler)
        except OSError as exc:
            last = exc
    raise RuntimeError("No free local port in requested range") from last

def main():
    check_files(ROOT)
    with make_server(ROOT) as server:
        url = f"http://localhost:{server.server_port}/{PAGE}"
        print("AVR-11A local server: " + url, flush=True)
        print("Keep this window open. Ctrl+C stops the server.", flush=True)
        try:
            if not open_browser(url):
                print("Open this URL in Chrome or Edge manually.", flush=True)
        except OSError as exc:
            print("Browser launch failed: " + str(exc), flush=True)
        try:
            server.serve_forever()
        except KeyboardInterrupt:
            print("\nServer stopped.", flush=True)

if __name__ == "__main__":
    try:
        main()
    except (OSError, RuntimeError) as exc:
        print("ERROR: " + str(exc), file=sys.stderr)
        sys.exit(1)
