#!/usr/bin/env python3
"""Drive the daily devotional in the headless X4 Classic simulator.

Checks that Home opens today's entry and keeps the page in it, that the calendar
opens another day, that waking keeps the place until the date changes, that the
devotional stays out of recent books, and that sync prefers today's entry. Usage:

    pio run -e simulator_x4c
    python3 test/simulator/devotional_smoke.py .pio/build/simulator_x4c/program
"""

import argparse
import subprocess
import sys
import time
from datetime import datetime, timedelta, timezone
from pathlib import Path

from bible_smoke import REPO_ROOT, Card, Failure, Script, SyncServer, check, go_home
from sample_book import make_sample_epub
from sample_devotional import make_sample_devotional

# Rows from the top of the reader menu to Toggle Bookmark.
MENU_BOOKMARK = 1
# The pages of one sample entry.
SAMPLE_PAGES = 3


def today():
    """The simulator's clock runs in UTC, and a new day starts at 4 AM."""
    return datetime.now(timezone.utc) - timedelta(hours=4)


def path(year=None):
    return f"/Devotionals/{year or today().year}.epub"


def add_year(card, year=None, days=None):
    target = card.sd / path(year)[1:]
    target.parent.mkdir(exist_ok=True)
    make_sample_devotional(target, days)


def entry(days=0):
    """What today's entry, or the one `days` later, shows."""
    return f"{today() + timedelta(days=days):%m%d}"


def new_card(program, out, name, days=None):
    card = Card(program, out, f"devotional-{name}", bibles=())
    add_year(card, days=days)
    return card


def open_from_home(target):
    # Home starts on the recent book; Library, Bible and then Daily Devotion follow.
    script = Script().screen("Daily Devotion")
    return script.key("DOWN").key("DOWN").key("DOWN").key("ENTER").screen(target)


def other_day():
    """The next day, or the day before on December 31, where the year stops."""
    return -1 if f"{today():%m%d}" == "1231" else 1


def open_other_day(script):
    month = f"{today():%B}"
    script.key("ENTER").screen(f"{month}.*Sun.*Sat")
    return script.key("RIGHT" if other_day() > 0 else "LEFT").key("ENTER").screen(entry(other_day()))


def case_home(program, out):
    card = new_card(program, out, "home")
    try:
        script = go_home(open_from_home(entry()).key("RIGHT").screen("Page|2/"))
        # Home selects the devotional again, and it opens on the page left.
        script.key("ENTER").idle(1500)
        screens = card.run(go_home(script))
        last_home = max(i for i, s in enumerate(screens) if "Flashcards" in s)
        check("2/" in screens[last_home - 1], f"the page was not kept: {screens[last_home - 1]}")
        check(card.load("recent.json")["books"][0]["path"] == "/Regular.txt", "the devotional entered recent books")
        check(card.load("state.json")["openEpubPath"] == path(), "state.json does not name the devotional")
    finally:
        card.close()


def case_calendar(program, out):
    card = new_card(program, out, "calendar")
    try:
        script = go_home(open_other_day(open_from_home(entry())))
        script.key("ENTER").screen(entry())  # from Home it is today again
        # Holding Open in the calendar goes to today.
        open_other_day(script)
        script.key("ENTER").screen("Hold: Today").key("ENTER", hold=700).screen(entry())
        script.key("ENTER").screen("Sun.*Sat").key("BACK").screen(entry())
        card.run(go_home(script))
    finally:
        card.close()


def add_bookmark(script, first=False):
    script.idle(300).key("ENTER", hold=700).screen("Calendar")
    for _ in range(MENU_BOOKMARK if first else 0):  # the menu opens on the last row used
        script.key("DOWN")
    script.key("ENTER").screen("Bookmark Added")


def case_menu(program, out):
    card = new_card(program, out, "menu")
    try:
        script = open_from_home(entry())
        add_bookmark(script, first=True)
        # A bookmark on a day's first page is not on the last page of the day before.
        script.idle(1500).key("RIGHT" if other_day() > 0 else "LEFT", hold=1000).screen(entry(other_day()))
        add_bookmark(script)
        script.idle(1500).key("LEFT").screen(f"{SAMPLE_PAGES}/{SAMPLE_PAGES}")
        add_bookmark(script)
        card.run(go_home(script))
    finally:
        card.close()


def case_hold(program, out):
    # With no long-press action and no embedded styles set, holding still skips a day.
    card = new_card(program, out, "hold")
    try:
        card.save("settings.json", {"longPressButtonBehavior": 0, "embeddedStyle": 0})
        there, back = ("RIGHT", "LEFT") if other_day() > 0 else ("LEFT", "RIGHT")
        script = open_from_home(entry()).key(there, hold=1000).screen(entry(other_day()))
        card.run(go_home(script.key(back, hold=1000).screen(entry())))
    finally:
        card.close()


def case_wake(program, out):
    card = new_card(program, out, "wake")
    try:
        card.run(open_other_day(open_from_home(entry())).idle(500).key("SLEEP").idle(1500))
        card.run(Script().screen(entry(other_day())).idle(300).key("SLEEP").idle(1500))
        check(card.load("devotional.json")["opened"] == f"{today():%Y-%m-%d}", "wrong date saved")
        card.save("devotional.json", {"version": 1, "opened": "2020-01-01"})
        card.run(Script().screen(entry()).idle(300))
    finally:
        card.close()


def case_years(program, out):
    """This year's file has only today's entry, so either way out of it is another year."""
    now = today()
    only_today = [(now.month, now.day)]
    card = new_card(program, out, "years", only_today)
    last, this, following = (f"{now.year + i}" for i in (-1, 0, 1))
    here = f"{entry()}.*of.*{this}"
    try:
        add_year(card, last)
        add_year(card, following)
        script = open_from_home(here)
        script.key("RIGHT", hold=1000).screen(f"0101.*of.*{following}")
        script.key("LEFT", hold=1000).screen(here)
        script.key("LEFT", hold=1000).screen(f"1231.*of.*{last}")
        # Turning pages crosses too, and back again to the last page.
        for _ in range(SAMPLE_PAGES):
            script.key("RIGHT").idle(700)
        script.screen(here)
        # So do presses made faster than the pages are drawn.
        for _ in range(SAMPLE_PAGES):
            script.key("RIGHT", gap=60)
        script.screen(f"0101.*of.*{following}").key("LEFT", hold=1000).screen(here)
        # The calendar shows the next year, and opens a day in it.
        script.key("ENTER").screen(f"{this}.*Sun.*Sat")
        script.key("DOWN", hold=800).screen(f"January.*{following}").key("LEFT", hold=800).screen(f"{this}.*Sun.*Sat")
        script.key("RIGHT").screen(f"January.*{following}")
        script.key("RIGHT").idle(500).key("ENTER").screen(f"0102.*of.*{following}")
        # Holding moves by a month: one repeat for each half second after the first.
        script.key("ENTER").screen(f"January.*{following}").key("DOWN", hold=800).screen(f"February.*{following}")
        script.key("LEFT", hold=800).screen(f"January.*{following}").key("ENTER").screen(f"0102.*of.*{following}")
        script.key("ENTER").screen(f"January.*{following}").key("ENTER", hold=700).screen(here)
        script.key("RIGHT", hold=1000).screen(f"0101.*of.*{following}")
        card.run(go_home(script))
        check(card.load("devotional.json")["year"] == now.year + 1, "the last year read was not saved")
        # Home goes back to this year.
        card.run(go_home(open_from_home(here)))

        # Waking on a new date moves from last year's file to this one's.
        card.save("devotional.json", {"version": 1, "opened": f"{last}-12-31", "year": now.year - 1})
        state = card.load("state.json")
        state.update(openEpubPath=path(last), lastSleepFromReader=True, readerActivityLoadCount=0)
        card.save("state.json", state)
        card.run(Script().screen(here).idle(300))
    finally:
        card.close()


def case_old_year(program, out):
    card = Card(program, out, "devotional-old-year", bibles=())
    try:
        add_year(card, today().year - 2)
        card.run(go_home(open_from_home("No devotional for this year")))
        # That counts as today's opening, so waking stays in this file.
        check(card.load("devotional.json")["opened"] == f"{today():%Y-%m-%d}", "the opening was not saved")
    finally:
        card.close()


def case_missing(program, out):
    card = Card(program, out, "devotional-missing", bibles=())
    try:
        screens = card.run(Script().screen("Library.*Settings").idle(300))
        check(not any("Devotion" in s for s in screens), "Home lists a devotional that is not there")
        (card.sd / "Devotionals").mkdir()
        make_sample_epub(card.sd / path()[1:])
        card.run(go_home(open_from_home("No dated entries found")))
    finally:
        card.close()


def case_sync(program, out):
    card = new_card(program, out, "sync")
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

        def spine(progress):
            return int(progress["progress"].split("DocFragment[")[1].split("]")[0])

        # Today's entry goes up although no page was turned.
        card.run(open_from_home(entry()).idle(800).key("SLEEP").wait("Sync on sleep: progress upload"))
        check(len(server.uploads) == 1, f"{len(server.uploads)} uploads")
        today = spine(server.progress)

        # A newer place from another day does not replace today's.
        other = today + 1 if today < 300 else today - 1
        server.progress["progress"] = server.progress["progress"].replace(f"[{today}]", f"[{other}]", 1)
        server.progress["timestamp"] = int(time.time()) + 3600
        card.run(Script().screen(entry()).idle(800).key("SLEEP").wait("Sync on sleep: progress upload"))
        check(spine(server.progress) == today, f"the server kept entry {spine(server.progress)}")

        # After reading another day here, that place goes up, and the reader comes back to it.
        script = open_other_day(Script().screen(entry())).idle(500)
        script.key("ENTER", hold=700).screen("Calendar")
        # Sync Progress is the third row from the end.
        script.key("UP").key("UP").key("UP").key("ENTER")
        script.wait("Update progress response").wait("Silent restart").screen(entry(other_day()))
        card.run(script.idle(300))
        check(spine(server.progress) != today, "the move to another day was not uploaded")

        # A page turn is saved at once, so a dead battery cannot hide it from the next sync.
        check(not card.load("bible-sync.json")["records"][0]["moved"], "moved right after a sync")
        card.run(Script().screen(entry(other_day())).key("RIGHT").screen("2/").idle(500))
        check(card.load("bible-sync.json")["records"][0]["moved"], "the move was not saved while reading")
    finally:
        server.close()
        card.close()


CASES = {
    "home": case_home,
    "calendar": case_calendar,
    "menu": case_menu,
    "hold": case_hold,
    "wake": case_wake,
    "years": case_years,
    "old_year": case_old_year,
    "missing": case_missing,
    "sync": case_sync,
}


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("program", type=Path, help="simulator binary, e.g. .pio/build/simulator_x4c/program")
    parser.add_argument("--out", type=Path, default=REPO_ROOT / "sim-artifacts/devotional", help="folder for logs")
    parser.add_argument("--case", choices=sorted(CASES), action="append", help="run only this case")
    args = parser.parse_args()
    out = args.out.resolve()
    out.mkdir(parents=True, exist_ok=True)
    failed = 0
    for name in args.case or CASES:
        try:
            CASES[name](args.program.resolve(), out)
            print(f"PASS {name}")
        except (Failure, OSError, KeyError, IndexError, subprocess.TimeoutExpired) as error:
            failed += 1
            print(f"FAIL {name}: {error}", file=sys.stderr)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
