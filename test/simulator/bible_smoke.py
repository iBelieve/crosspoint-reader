#!/usr/bin/env python3
"""Drive the Bible reader in the headless X4 Classic simulator.

Checks that the Bible stays out of recent books, that Home reselects it, that
switching versions keeps the passage, that verse numbers can be hidden, that
a jump counts toward reading time, that a bookmark can be added from the end
screen, and that sync uploads a backward move. Usage:

    pio run -e simulator_x4c
    python3 test/simulator/bible_smoke.py .pio/build/simulator_x4c/program
"""

import argparse
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import threading
import time
import zipfile
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

WAIT_TIMEOUT_MS = 20000
REPO_ROOT = Path(__file__).resolve().parents[2]
FIXTURE = REPO_ROOT / "test/bible/fixtures/bsb-sample.epub"
BOOKS = [("Law", "GEN", "Genesis", 3), ("Law", "EXO", "Exodus", 2), ("Gospels", "JHN", "John", 3)]
LONG_CHAPTER = ("JHN", 2)
VERSES = 60


def word(number):
    """A digit-free word that names one verse."""
    return "v" + "".join("abcdefghij"[int(d)] for d in f"{number:02d}") + "x"


def chapter_xhtml(prefix, name, code, chapter):
    count = VERSES if (code, chapter) == LONG_CHAPTER else 3
    filler = " ".join(["words"] * (14 if prefix == "A" else 22))
    body = "".join(
        f'<p><span class="v"><sup>{v}</sup>&#160;</span>{prefix}{code.lower()}{word(chapter)}{word(v)} {filler}.</p>\n'
        for v in range(1, count + 1)
    )
    return (
        '<?xml version="1.0" encoding="UTF-8"?>\n<!DOCTYPE html>\n'
        f'<html xmlns="http://www.w3.org/1999/xhtml"><head><title>{code} {chapter}</title></head>\n'
        f'<body>\n<h2 class="chapter">{name} {chapter}</h2>\n{body}</body></html>\n'
    )


def make_bible(path, bible_id, prefix, books=BOOKS):
    index = f"crosspoint-bible\t1\nid\t{bible_id}\ntitle\t{bible_id} Test Bible\n"
    chapters = []
    group = None
    for name_of_group, code, name, count in books:
        if name_of_group != group:
            group = name_of_group
            index += f"group\t{group}\n"
        index += f"book\t{code}\t{count}\t{name}\t{name}\n"
        chapters += [(code, name, c) for c in range(1, count + 1)]
    with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED) as epub:
        epub.writestr("mimetype", "application/epub+zip", compress_type=zipfile.ZIP_STORED)
        epub.writestr("META-INF/crosspoint-bible.txt", index)
        epub.writestr(
            "META-INF/container.xml",
            '<?xml version="1.0"?><container version="1.0" xmlns="urn:oasis:names:tc:opendocument:xmlns:container">'
            '<rootfiles><rootfile full-path="content.opf" media-type="application/oebps-package+xml"/></rootfiles>'
            "</container>",
        )
        manifest = '<item id="ncx" href="toc.ncx" media-type="application/x-dtbncx+xml"/>'
        spine = points = ""
        for i, (code, name, c) in enumerate(chapters):
            href = f"c/{code}{c:03d}.xhtml"
            epub.writestr(href, chapter_xhtml(prefix, name, code, c))
            manifest += f'<item id="c{i}" href="{href}" media-type="application/xhtml+xml"/>'
            spine += f'<itemref idref="c{i}"/>'
            points += (
                f'<navPoint id="n{i}" playOrder="{i + 1}"><navLabel><text>{name} {c}</text></navLabel>'
                f'<content src="{href}"/></navPoint>'
            )
        epub.writestr(
            "toc.ncx",
            '<?xml version="1.0"?><ncx xmlns="http://www.daisy.org/z3986/2005/ncx/" version="2005-1">'
            f'<head><meta name="dtb:uid" content="{bible_id}"/></head><docTitle><text>{bible_id}</text></docTitle>'
            f"<navMap>{points}</navMap></ncx>",
        )
        epub.writestr(
            "content.opf",
            '<?xml version="1.0"?><package version="2.0" xmlns="http://www.idpf.org/2007/opf" unique-identifier="id">'
            '<metadata xmlns:dc="http://purl.org/dc/elements/1.1/">'
            f"<dc:title>{bible_id} Test Bible</dc:title><dc:language>en</dc:language>"
            f'<dc:identifier id="id">{bible_id}</dc:identifier></metadata>'
            f'<manifest>{manifest}</manifest><spine toc="ncx">{spine}</spine></package>',
        )


def mark(prefix, code, chapter, verse=1):
    return f"{prefix}{code.lower()}{word(chapter)}{word(verse)}"


def page(prefix, code, chapter):
    return f"{prefix}{code.lower()}{word(chapter)}"


class Script:
    def __init__(self):
        self.steps = []
        self.now = 0

    def key(self, key, hold=0, gap=250):
        self.now += gap
        self.steps.append(f"{self.now}:{key}" + (f":{hold}" if hold else ""))
        self.now += hold
        return self

    def wait(self, pattern):
        self.steps.append(f"{self.now}:WAIT:{pattern}")
        self.now = 0
        return self

    def screen(self, text):
        return self.wait(f"SCREEN:.*{text}")

    def idle(self, ms):
        self.now += ms
        return self

    def text(self):
        return ";".join([*self.steps, f"{self.now + 400}:QUIT"])


class Failure(Exception):
    pass


def check(condition, message):
    if not condition:
        raise Failure(message)


class Card:
    def __init__(self, program, out, name, bibles=("AAA", "BBB"), state=None, folder="Bibles"):
        self.program = program
        self.out = out
        self.name = name
        self.folder = folder
        self.temp = tempfile.TemporaryDirectory(prefix="crosspoint-bible-")
        self.sd = Path(self.temp.name) / "sd"
        self.cache = self.sd / ".crosspoint"
        self.cache.mkdir(parents=True)
        (self.sd / folder).mkdir()
        (self.sd / "Regular.txt").write_text("Regularbook text.\n")
        recent = {"books": [{"path": "/Regular.txt", "title": "Regular", "author": "", "coverBmpPath": ""}]}
        self.save("recent.json", recent)
        self.save("state.json", {"openEpubPath": "", "showBootScreen": False})
        if state:
            self.save("bible.json", {"version": 1, **state})
        for bible_id in bibles:
            make_bible(self.sd / folder / f"{bible_id.lower()}.epub", bible_id, bible_id[0])
        self.runs = 0

    def save(self, name, value):
        (self.cache / name).write_text(json.dumps(value))

    def load(self, name):
        return json.loads((self.cache / name).read_text())

    def run(self, script):
        env = {k: v for k, v in os.environ.items() if not k.startswith(("CROSSPOINT_SIM_", "CROSSPOINT_EMU_"))}
        env.update(
            SDL_VIDEODRIVER="dummy",
            SDL_RENDER_DRIVER="software",
            CROSSPOINT_SIM_SD=str(self.sd),
            CROSSPOINT_SIM_SCREEN_TEXT="1",
            CROSSPOINT_SIM_WAIT_TIMEOUT_MS=str(WAIT_TIMEOUT_MS),
            CROSSPOINT_SIM_HTTP_PORT="18182",
            CROSSPOINT_SIM_INPUT_SCRIPT=script.text(),
        )
        self.runs += 1
        log = self.out / f"{self.name}-{self.runs}.log"
        with log.open("w") as output:
            result = subprocess.run(
                [str(self.program)],
                cwd=self.temp.name,
                env=env,
                stdout=output,
                stderr=subprocess.STDOUT,
                timeout=180,
                check=False,
            )
        text = log.read_text(errors="replace")
        check(result.returncode == 0, f"simulator exited with {result.returncode}; see {log}")
        return [line.split("SCREEN: ", 1)[1] for line in text.splitlines() if "SCREEN: " in line]

    def close(self):
        self.temp.cleanup()


def open_from_home(target):
    # Home starts on the recent book. Going up from it wraps to Settings, Library and then Bible.
    script = Script().screen("Library.*Settings")
    return script.key("UP").key("UP").key("UP").key("ENTER").screen(target)


def go_home(script):
    return script.key("BACK").wait("Entering activity: Home").idle(300)


def open_menu(script):
    return script.key("ENTER", hold=700).screen("Go to Chapter")


def first_verse(screens, prefix, code, chapter):
    shown = [s for s in screens if page(prefix, code, chapter) in s]
    check(shown, f"no page of {prefix} {code} {chapter}")
    found = re.search(page(prefix, code, chapter) + r"v([a-j]{2})x", shown[-1])
    return int("".join(str("abcdefghij".index(ch)) for ch in found.group(1)))


def case_scan(program, out):
    card = Card(program, out, "scan", bibles=())
    try:
        # Thirty-two other EPUB names in /Bibles must not hide a Bible in /Bible.
        for i in range(32):
            (card.sd / "Bibles" / f"junk{i:02d}.epub").write_bytes(b"not a bible")
        (card.sd / "Bible").mkdir()
        make_bible(card.sd / "Bible" / "aaa.epub", "AAA", "A")
        start = page("A", "GEN", 1)
        screens = card.run(go_home(open_from_home(start)))
        check(any(start in s for s in screens), "a Bible in /Bible was hidden by 32 other EPUB names")
    finally:
        card.close()


def case_missing(program, out):
    card = Card(program, out, "missing", bibles=())
    try:
        card.run(go_home(open_from_home("No Bible on the SD card")))
    finally:
        card.close()


def case_fixture(program, out):
    card = Card(program, out, "fixture", bibles=())
    try:
        shutil.copy(FIXTURE, card.sd / "Bibles" / "bsb.epub")
        script = open_from_home("Psalm 1")
        script.key("ENTER").screen("Go to Book")
        script.key("DOWN").key("ENTER").screen("John 1")
        card.run(go_home(script))
        check(card.load("bible.json")["book"] == "JHN", "the one-chapter book did not open")
    finally:
        card.close()


def case_legacy(program, out):
    card = Card(program, out, "legacy", bibles=("AAA",), folder="Bible")
    try:
        start = page("A", "GEN", 1)
        screens = card.run(go_home(open_from_home(start)))
        check(card.load("state.json")["openEpubPath"] == "/Bible/aaa.epub", "the older folder did not open")
        check(any(start in s for s in screens), "the Bible in /Bible did not open")
    finally:
        card.close()


def case_home(program, out):
    card = Card(program, out, "home")
    try:
        start = page("A", "GEN", 1)
        script = go_home(open_from_home(start))
        script.key("ENTER").screen(start)
        # Holding next skips a chapter whatever the long-press setting is.
        script.key("RIGHT", hold=1000).screen(page("A", "GEN", 2))
        script.key("LEFT", hold=1000).screen(start)
        screens = card.run(script)
        check(card.load("recent.json")["books"][0]["path"] == "/Regular.txt", "the Bible entered recent books")
        check(card.load("state.json")["openEpubPath"] == "/Bibles/aaa.epub", "state.json does not name the Bible")
        reading = [s for s in screens if start in s]
        check(all("%" not in s.split(" | ")[-1] for s in reading), f"percentage shown: {reading[0]}")
    finally:
        card.close()


def case_switch(program, out):
    card = Card(program, out, "switch", state={"bible": "AAA", "book": "JHN", "chapter": 2})
    try:
        script = open_from_home(mark("A", "JHN", 2))
        # From the first page, the other version opens on its first page too.
        open_menu(script).key("DOWN").key("ENTER").screen("BBB Test Bible")
        script.key("DOWN").key("ENTER").screen(mark("B", "JHN", 2))
        open_menu(script).key("DOWN").key("ENTER").screen("BBB Test Bible")
        script.key("UP").key("ENTER").screen(mark("A", "JHN", 2))
        script.key("RIGHT").idle(500).key("RIGHT").idle(500)  # this page starts at a verse
        # From the picker, so the layout is unloaded when the switch starts.
        script.key("ENTER").screen("Go to Book")
        open_menu(script).key("DOWN").key("ENTER").screen("BBB Test Bible")
        script.key("DOWN").key("ENTER").screen(page("B", "JHN", 2))
        # Switching straight back returns to the page left.
        open_menu(script).key("DOWN").key("ENTER").screen("BBB Test Bible")
        script.key("UP").key("ENTER").screen(page("A", "JHN", 2))
        open_menu(script).key("DOWN").key("ENTER").screen("BBB Test Bible")
        script.key("DOWN").key("ENTER").screen(page("B", "JHN", 2))
        screens = card.run(go_home(script))
        first = next(i for i, s in enumerate(screens) if page("B", "JHN", 2) in s)
        check("John | 2 |" in screens[first], f"no chapter heading: {screens[first]}")
        arrived = next(i for i, s in enumerate(screens) if page("B", "JHN", 2) in s and mark("B", "JHN", 2) not in s)
        before, after = first_verse(screens[:arrived], "A", "JHN", 2), first_verse(screens, "B", "JHN", 2)
        returned = first_verse(screens[arrived:], "A", "JHN", 2)
        check(returned == before, f"left at verse {before}, came back at verse {returned}")
        check(before > 1, "the page turns did nothing")
        check(after <= before, f"left at verse {before}, arrived at verse {after}")
        shown = [s for s in screens if page("B", "JHN", 2) in s][-1]
        check(mark("B", "JHN", 2, before) in shown, f"verse {before} is not on the page reached")
        saved = card.load("bible.json")
        check((saved["bible"], saved["book"], saved["chapter"]) == ("BBB", "JHN", 2), f"saved {saved}")
        card.run(open_from_home(page("B", "JHN", 2)))
    finally:
        card.close()


def case_verses(program, out):
    card = Card(program, out, "verses", bibles=("AAA",))
    try:
        start = page("A", "GEN", 1)
        script = open_from_home(start)
        open_menu(script).key("DOWN").key("ENTER").idle(300).key("BACK").screen(start)
        screens = card.run(go_home(script))
        reading = [s.split(" | ") for s in screens if start in s]
        check(any(entry.startswith("2") and "/" not in entry for entry in reading[0]), f"no numbers: {reading[0]}")
        check(not any(entry.startswith("2") and "/" not in entry for entry in reading[-1]), f"numbers: {reading[-1]}")
        check(card.load("bible.json")["verseNumbers"] is False, "the choice was not saved")
    finally:
        card.close()


def case_bookmark(program, out):
    card = Card(program, out, "bookmark", bibles=("AAA",))
    try:
        make_bible(card.sd / "Bibles" / "bbb.epub", "BBB", "B", BOOKS[2:])
        script = open_from_home(page("A", "GEN", 1))
        # The picker unloads the layout, so the bookmark waits for the page.
        script.key("ENTER").screen("Go to Book")
        open_menu(script).key("DOWN").key("DOWN").key("DOWN").key("DOWN").key("ENTER").screen("Bookmark Added")
        open_menu(script).screen("Bookmarks")
        script.key("UP").key("UP").key("UP").key("ENTER").screen("BBB Test Bible")
        script.key("DOWN").key("ENTER").screen("Book not available")
        script.key("DOWN").key("ENTER").idle(400)
        script.key("ENTER").screen("BBB Test Bible").key("DOWN").key("ENTER").screen("Book not available")
        script.key("BACK").idle(400)
        script.key("ENTER").screen("BBB Test Bible").key("DOWN").key("ENTER").screen("Book not available")
        card.run(go_home(script.key("ENTER").screen(page("B", "JHN", 1))))
        check(card.load("bible.json")["bible"] == "BBB", "the offered chapter did not open")
    finally:
        card.close()


def case_end(program, out):
    last = page("A", "JHN", 3)
    # One version, no bookmarks yet: Toggle Bookmark is the fourth row.
    bookmark = ("DOWN", "DOWN", "DOWN", "ENTER")

    def add_bookmark(script):
        open_menu(script)
        for key in bookmark:
            script.key(key)
        return script.screen("Bookmark Added")

    card = Card(program, out, "end", bibles=("AAA",), state={"bible": "AAA", "book": "JHN", "chapter": 3})
    try:
        # A page turn onto the end screen keeps the last chapter loaded.
        script = open_from_home(last)
        script.key("RIGHT").screen("End of book")
        card.run(go_home(add_bookmark(script)))
    finally:
        card.close()

    state = {"bible": "AAA", "book": "JHN", "chapter": 2}
    card = Card(program, out, "end-return", bibles=("AAA",), state=state)
    try:
        # Make the long chapter the last one, so its first and last pages differ.
        make_bible(card.sd / "Bibles" / "aaa.epub", "AAA", "A", [*BOOKS[:2], ("Gospels", "JHN", "John", 2)])
        script = open_from_home(mark("A", "JHN", 2))
        script.key("RIGHT", hold=1000).screen("End of book")
        script.key("LEFT").screen(mark("A", "JHN", 2, VERSES))
        script.key("RIGHT").screen("End of book").key("LEFT").screen(mark("A", "JHN", 2, VERSES))
        script.key("LEFT", hold=1000).screen(mark("A", "JHN", 2))
        # Leaving the picker keeps this page instead of going back to the last one.
        script.key("ENTER").screen("Go to Book").key("BACK").screen(page("A", "JHN", 2))
        screens = card.run(go_home(script))
        check(first_verse(screens, "A", "JHN", 2) == 1, "the picker moved the reader after the end screen")
    finally:
        card.close()

    card = Card(program, out, "end-skip", bibles=("AAA",), state={"bible": "AAA", "book": "JHN", "chapter": 3})
    try:
        # A chapter skip onto the end screen drops the layout, so the bookmark waits.
        script = open_from_home(last)
        script.key("RIGHT", hold=1000).screen("End of book")
        card.run(go_home(add_bookmark(script)))
    finally:
        card.close()


def case_session(program, out):
    card = Card(program, out, "session", bibles=("AAA",))
    try:
        script = open_from_home(page("A", "GEN", 1)).idle(11500)
        script.key("ENTER").screen("Go to Book")
        script.key("DOWN").key("ENTER").screen("Go to: John 1")
        script.key("RIGHT").key("RIGHT").key("ENTER").screen(page("A", "JHN", 3))
        card.run(go_home(script))
        lines = (card.cache / "reading_sessions.jsonl").read_text().splitlines()
        check(len(lines) == 1, f"{len(lines)} sessions logged")
        check(json.loads(lines[0])["secs"] >= 10, lines[0])
    finally:
        card.close()


class SyncServer:
    """A stand-in KOSync server that keeps the last uploaded position."""

    def __init__(self):
        self.progress = None
        self.uploads = []
        server = self

        class Handler(BaseHTTPRequestHandler):
            def reply(self, status, body):
                data = json.dumps(body).encode()
                self.send_response(status)
                self.send_header("Content-Type", "application/json")
                self.send_header("Content-Length", str(len(data)))
                self.end_headers()
                self.wfile.write(data)

            def do_GET(self):
                document = self.path.split("?")[0].rsplit("/", 1)[-1]
                if server.progress and server.progress["document"] == document:
                    self.reply(200, server.progress)
                else:
                    self.reply(404, {})

            def do_PUT(self):
                body = json.loads(self.rfile.read(int(self.headers["Content-Length"])))
                body["timestamp"] = int(time.time())
                server.progress = body
                server.uploads.append(body)
                self.reply(200, {"document": body["document"], "timestamp": body["timestamp"]})

            def log_message(self, *args):
                pass

        self.http = ThreadingHTTPServer(("127.0.0.1", 0), Handler)
        self.url = f"http://127.0.0.1:{self.http.server_address[1]}"
        threading.Thread(target=self.http.serve_forever, daemon=True).start()

    def close(self):
        self.http.shutdown()
        self.http.server_close()


def sync_now(script, target):
    # Sync Progress is the row above Go Home.
    open_menu(script).key("UP").key("UP").key("ENTER")
    return script.wait("Update progress response").wait("Silent restart").screen(target)


def case_sync(program, out):
    card = Card(program, out, "sync", bibles=("AAA",), state={"bible": "AAA", "book": "JHN", "chapter": 1})
    server = SyncServer()
    try:
        ssid = "Simulator WiFi (fake)"
        card.save("wifi.json", {"lastConnectedSsid": ssid, "credentials": [{"ssid": ssid, "password": ""}]})
        # Strict KOSync, Smart sync, Sync On Sleep.
        card.save(
            "koreader.json",
            {
                "cfgVersion": 3,
                "username": "reader",
                "password": "test",
                "serverUrl": server.url,
                "serverType": 1,
                "syncBehavior": 1,
                "syncOnSleep": True,
            },
        )
        script = sync_now(open_from_home(page("A", "JHN", 1)), page("A", "JHN", 1))
        script.key("LEFT", hold=1000).screen(page("A", "EXO", 2))
        card.run(go_home(sync_now(script, page("A", "EXO", 2))))
        check(len(server.uploads) == 2, f"{len(server.uploads)} uploads")
        later, earlier = server.uploads
        check("DocFragment[6]" in later["progress"], later["progress"])
        check("DocFragment[5]" in earlier["progress"], earlier["progress"])
        check(earlier["percentage"] < later["percentage"], "the second upload is not earlier")

        # A move is on the card before the reader closes, in case the battery dies.
        check(not card.load("bible-sync.json")["records"][0]["moved"], "moved right after a sync")
        script = open_from_home(page("A", "EXO", 2))
        card.run(script.key("LEFT", hold=1000).screen(page("A", "EXO", 1)).idle(500))
        check(card.load("bible-sync.json")["records"][0]["moved"], "the move was not saved while reading")

        # Sync On Sleep, with the picker open.
        script = open_from_home(page("A", "EXO", 1))
        script.key("ENTER").screen("Go to Book")
        card.run(script.key("SLEEP").wait("Sync on sleep: progress upload"))
        check(len(server.uploads) == 3, f"{len(server.uploads)} uploads after sleep")
        check("DocFragment[4]" in server.uploads[2]["progress"], server.uploads[2]["progress"])

        # The end screen syncs the end of the last chapter. Skipping to it leaves no layout; a page turn keeps it.
        for count, hold in ((4, 1000), (5, 0)):
            card.save("bible.json", {"version": 1, "bible": "AAA", "book": "JHN", "chapter": 3})
            for progress in card.cache.glob("*/progress.bin"):
                progress.unlink()
            server.progress = None
            script = Script().screen(page("A", "JHN", 3))  # wakes in the reader
            script.key("RIGHT", hold=hold).screen("End of book")
            open_menu(script).key("UP").key("UP").key("ENTER")
            card.run(script.wait("Update progress response").wait("Silent restart"))
            check(len(server.uploads) == count, f"{len(server.uploads)} uploads after the end of the book")
            end = server.uploads[-1]
            check("DocFragment[8]" in end["progress"], end["progress"])
            check(end["percentage"] > 0.99, f"the end of the book is at {end['percentage']}")

        # From the end screen, a newer place known only by its percentage opens on the right page.
        sizes = [len(chapter_xhtml("A", name, code, c)) for _, code, name, n in BOOKS for c in range(1, n + 1)]
        middle = (sum(sizes[:6]) + sizes[6] / 2) / sum(sizes)
        card.save("bible.json", {"version": 1, "bible": "AAA", "book": "JHN", "chapter": 2})
        for progress in card.cache.glob("*/progress.bin"):
            progress.unlink()
        server.progress.update(progress="elsewhere", percentage=middle, timestamp=int(time.time()) + 3600)
        script = Script().screen(page("A", "JHN", 2)).idle(1500)
        script.key("RIGHT", hold=1000).screen(page("A", "JHN", 3))
        script.key("RIGHT", hold=1000).screen("End of book")
        open_menu(script).key("UP").key("UP").key("ENTER")
        screens = card.run(script.wait("Silent restart").screen(page("A", "JHN", 2)))
        verse = first_verse(screens, "A", "JHN", 2)
        check(VERSES * 0.3 < verse < VERSES * 0.7, f"the middle of the chapter opened at verse {verse}")

        # When asked to choose, the end screen names the last chapter and shows no page.
        settings = card.load("koreader.json")
        card.save("koreader.json", {**settings, "syncBehavior": 0})
        card.save("bible.json", {"version": 1, "bible": "AAA", "book": "JHN", "chapter": 3})
        for progress in card.cache.glob("*/progress.bin"):
            progress.unlink()
        script = Script().screen(page("A", "JHN", 3))
        script.key("RIGHT", hold=1000).screen("End of book")
        open_menu(script).key("UP").key("UP").key("ENTER")
        screens = card.run(script.screen("Upload local progress").idle(500))
        local = next(s for s in reversed(screens) if "Local:" in s).split("Local:", 1)[1]
        check("John 3" in local and "Page" not in local, f"the end of the book is shown as {local[:80]}")
    finally:
        server.close()
        card.close()


CASES = {
    "missing": case_missing,
    "scan": case_scan,
    "fixture": case_fixture,
    "home": case_home,
    "legacy": case_legacy,
    "switch": case_switch,
    "verses": case_verses,
    "bookmark": case_bookmark,
    "end": case_end,
    "session": case_session,
    "sync": case_sync,
}


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("program", type=Path, help="simulator binary, e.g. .pio/build/simulator_x4c/program")
    parser.add_argument("--out", type=Path, default=REPO_ROOT / "sim-artifacts/bible", help="folder for logs")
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
