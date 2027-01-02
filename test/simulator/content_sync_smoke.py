#!/usr/bin/env python3
"""Drive Sync Content in the headless X4 Classic simulator.

Checks that Settings lists it once its service is set, that new and changed
files arrive whole, that a replaced Bible opens on the same page, that a plan
this firmware cannot read leaves the old one in place, that a second sync
fetches nothing, and that a wrong token is reported. Usage:

    pio run -e simulator_x4c
    python3 test/simulator/content_sync_smoke.py .pio/build/simulator_x4c/program
"""

import argparse
import hashlib
import io
import json
import subprocess
import sys
import threading
import zipfile
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

from bible_smoke import REPO_ROOT, Card, Failure, Script, check, first_verse, go_home, open_from_home, page
from reading_plan_smoke import PLAN

TOKEN = "smoke-token"
NEWER_PLAN = PLAN.replace("crosspoint-plan\t1", "crosspoint-plan\t9")


class ContentServer:
    """A stand-in for crosspoint-content-api."""

    def __init__(self, files):
        self.files = files  # path to bytes
        self.sent = []
        server = self

        class Handler(BaseHTTPRequestHandler):
            def reply(self, status, data):
                self.send_response(status)
                self.send_header("Content-Length", str(len(data)))
                self.end_headers()
                self.wfile.write(data)

            def do_GET(self):
                digests = {hashlib.sha256(data).hexdigest(): path for path, data in server.files.items()}
                name = self.path.rsplit("/", 1)[-1]
                if self.headers["Authorization"] != f"Bearer {TOKEN}":
                    self.reply(401, b"{}")
                elif self.path == "/api/v1/files":
                    files = [{"path": p, "size": len(server.files[p]), "sha256": d} for d, p in digests.items()]
                    self.reply(200, json.dumps({"version": 1, "files": files}).encode())
                elif name in digests:
                    server.sent.append(digests[name])
                    self.reply(200, server.files[digests[name]])
                else:
                    self.reply(404, b"{}")

            def log_message(self, *args):
                pass

        self.http = ThreadingHTTPServer(("127.0.0.1", 0), Handler)
        self.url = f"http://127.0.0.1:{self.http.server_address[1]}"
        threading.Thread(target=self.http.serve_forever, daemon=True).start()

    def close(self):
        self.http.shutdown()
        self.http.server_close()


def connect(card, server, token=TOKEN):
    ssid = "Simulator WiFi (fake)"
    card.save("wifi.json", {"lastConnectedSsid": ssid, "credentials": [{"ssid": ssid, "password": ""}]})
    card.save("content-sync.json", {"url": server.url, "password": token})


def sync(result):
    # Settings is the last row of Home, and Sync Content the last but one of Settings.
    script = Script().screen("Library.*Settings").key("UP").key("ENTER").screen("File Transfer.*Sync Content")
    script.key("UP").key("UP").key("ENTER").screen(result)
    # The reader restarts to Home here. The simulator's restart does nothing, so Settings shows again.
    return script.key("BACK").wait("Silent restart.*home").screen("File Transfer.*Sync Content")


def changed(path):
    """The same book with other bytes. The card's own file must keep its date, which names its cache."""
    data = io.BytesIO(path.read_bytes())
    with zipfile.ZipFile(data, "a") as epub:
        epub.comment = b"second edition"
    return data.getvalue()


def case_update(program, out):
    card = Card(program, out, "content-update", bibles=("AAA",), state={"bible": "AAA", "book": "JHN", "chapter": 2})
    bible = card.sd / "Bibles/aaa.epub"
    plan = card.sd / "Bibles/reading-plan.txt"
    server = ContentServer({})
    try:
        script = open_from_home(page("A", "JHN", 2)).key("RIGHT").idle(500).key("RIGHT").idle(500)
        verse = first_verse(card.run(go_home(script)), "A", "JHN", 2)
        check(verse > 1, "the page turns did nothing")
        server.files = {
            "/Bibles/aaa.epub": changed(bible),
            "/Bibles/reading-plan.txt": PLAN.encode(),
            "/Devotionals/2027.epub": b"not opened here",
        }
        connect(card, server)
        card.run(sync("Files updated: 3"))
        for path, data in server.files.items():
            check((card.sd / path[1:]).read_bytes() == data, f"{path} did not arrive whole")
        check(not (card.cache / "content-sync.part").exists(), "the staged file was left behind")
        caches = list(card.cache.glob("epub_*"))
        check(len(caches) == 1, f"caches of the old Bible are left: {caches}")
        # The plan puts Daily Reading on Home too, which does not move the Bible from the end of the list.
        screens = card.run(go_home(open_from_home(page("A", "JHN", 2))))
        again = first_verse(screens, "A", "JHN", 2)
        check(again == verse, f"left at verse {verse}, opened the new file at verse {again}")

        server.sent.clear()
        card.run(sync("Everything is up to date"))
        check(server.sent == [], f"fetched again: {server.sent}")

        server.files["/Bibles/reading-plan.txt"] = NEWER_PLAN.encode()
        card.run(sync("Files that need newer firmware: 1"))
        check(plan.read_text() == PLAN, "a plan this firmware cannot read was installed")
    finally:
        server.close()
        card.close()


def case_token(program, out):
    card = Card(program, out, "content-token", bibles=("AAA",))
    server = ContentServer({"/Bibles/reading-plan.txt": PLAN.encode()})
    try:
        screens = card.run(
            Script().screen("Library.*Settings").key("UP").key("ENTER").screen("File Transfer").idle(300)
        )
        check(not any("Sync Content" in s for s in screens), "Sync Content is listed without a service")
        connect(card, server, token="wrong")
        card.run(sync("did not accept"))
        check(not (card.sd / "Bibles/reading-plan.txt").exists(), "a file arrived with the wrong token")
    finally:
        server.close()
        card.close()


CASES = {"update": case_update, "token": case_token}


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("program", type=Path, help="simulator binary, e.g. .pio/build/simulator_x4c/program")
    parser.add_argument("--out", type=Path, default=REPO_ROOT / "sim-artifacts/content-sync", help="folder for logs")
    parser.add_argument("--case", choices=sorted(CASES), action="append", help="run only this case")
    args = parser.parse_args()
    out = args.out.resolve()
    out.mkdir(parents=True, exist_ok=True)
    failed = 0
    for name in args.case or CASES:
        try:
            CASES[name](args.program.resolve(), out)
            print(f"PASS {name}")
        except (Failure, OSError, KeyError, subprocess.TimeoutExpired) as error:
            failed += 1
            print(f"FAIL {name}: {error}", file=sys.stderr)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
