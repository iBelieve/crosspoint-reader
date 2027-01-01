#!/usr/bin/env python3
"""Drive the daily readings in the headless X4 Classic simulator.

Checks that Home opens the plan on the next unread reading, that turning pages
goes through the passages and marks the reading done, that the Bible keeps its
own place, that waking and switching versions stay in the reading, and that
Sunday's readings can be read and are tracked on their own. Usage:

    pio run -e simulator_x4c
    python3 test/simulator/reading_plan_smoke.py .pio/build/simulator_x4c/program
"""

import argparse
import subprocess
import sys
from datetime import timedelta
from pathlib import Path

from bible_smoke import REPO_ROOT, Card, Failure, Script, check, go_home, mark
from devotional_smoke import today

PLAN = """crosspoint-plan\t1
id\tsmoke
title\tSmoke Plan
part\tBeginnings
reading\t1\t1\t5\tGEN 1\tJHN 2:30-31
reading\t1\t2\t5\tGEN 2
reading\t1\t3\t5\tGEN 3
reading\t1\t4\t5\tEXO 1
reading\t1\t5\t5\tEXO 2
reading\t2\t1\t5\tJHN 3
date\tGEN 1\tc. 4000 BC
date\tJHN 2-3\tc. 27 AD
date\tEXO 1\tc. 1800 BC
"""
FIRST_READING = "Week 1, reading 1"


def sunday():
    """This week's Sunday."""
    return today() - timedelta(days=(today().weekday() + 1) % 7)


def new_card(program, out, name, done=(), plan=PLAN, sundays=False):
    card = Card(program, out, f"plan-{name}")
    (card.sd / "Bibles/reading-plan.txt").write_text(plan)
    # On a Sunday its readings would open instead of the plan's.
    lessons = f"crosspoint-lectionary\t1\n{sunday():%Y-%m-%d}\tSmoke Sunday\tEXO 1:2-3\tJHN 1\n"
    if sundays:
        (card.sd / "Bibles/lectionary.txt").write_text(lessons)
    progress = {"version": 1, "start": f"{sunday():%Y-%m-%d}", "done": list(done), "started": [], "lessons": []}
    card.save("plan-smoke.json", progress)
    return card


def open_plan(target):
    # Home starts on the recent book; Daily Reading follows.
    script = Script().screen("Daily Reading.*Flashcards.*Bible.*Library.*Settings")
    return script.key("DOWN").key("ENTER").screen(target)


def shows(screen, text):
    return text in " ".join(word.strip() for word in screen.split("|") if word.strip("\u00a0 "))


def done(card):
    # Without the date that each reading was finished on.
    return [reading[:2] for reading in card.load("plan-smoke.json")["done"]]


def case_read(program, out):
    card = new_card(program, out, "read")
    try:
        script = open_plan(FIRST_READING).key("ENTER").screen(mark("A", "GEN", 1))
        # The next passage starts inside a chapter, and turning back returns to the one before.
        script.key("RIGHT").screen(mark("A", "JHN", 2, 30)).key("LEFT").screen(mark("A", "GEN", 1))
        script.key("RIGHT").screen(mark("A", "JHN", 2, 30)).key("RIGHT").screen("Reading complete.*reading 2")
        script.key("RIGHT").screen(mark("A", "GEN", 2)).key("ENTER").screen("1 of 6 done")
        script.key("BACK").screen(mark("A", "GEN", 2))
        screens = card.run(go_home(script))
        check(done(card) == [[1, 1]], f"wrong readings done: {done(card)}")
        # Skipping a passage leaves the reading unread.
        script = open_plan("Week 1, reading 2")
        script.key("LEFT").key("ENTER", hold=700).screen("0 of 6 done").key("ENTER").screen(mark("A", "GEN", 1))
        script.key("RIGHT", hold=1000).screen(mark("A", "JHN", 2, 30)).key("RIGHT").screen("not read yet")
        script.key("RIGHT").screen(mark("A", "GEN", 1))  # Next returns to the skipped passage
        card.run(go_home(script))
        check(done(card) == [], f"a skipped passage counted as read: {done(card)}")
        check(any(shows(s, "Genesis 1 c. 4000 BC 1 ") for s in screens), "no date under the chapter's title")
        part = next(s for s in screens if mark("A", "JHN", 2, 30) in s)
        check(shows(part, "John 2 c. 27 AD 30 "), f"wrong start of the passage: {part}")
        check(mark("A", "JHN", 2, 31) in part and mark("A", "JHN", 2, 32) not in part, f"wrong verses: {part}")
        check(card.load("bible.json")["chapter"] == 0, "the reading moved the Bible's own place")
        check(card.load("recent.json")["books"][0]["path"] == "/Regular.txt", "the Bible entered recent books")
        # Home selects Daily Reading again after one.
        check("Daily Reading" in screens[-1], "Home did not return")
    finally:
        card.close()


def case_mark(program, out):
    card = new_card(program, out, "mark")
    try:
        script = open_plan(FIRST_READING).key("ENTER", hold=700).screen("1 of 6 done").key("RIGHT")
        script.screen("Week 1, reading 2").key("ENTER", hold=700).screen("2 of 6 done")
        script.key("ENTER", hold=700).screen("1 of 6 done")
        # Home shows the check mark once today's reading is done, and a blank calendar once it is undone.
        script.key("BACK").wait("Up to date in").screen("Daily Reading.*Settings").key("ENTER").screen("reading 2")
        script.key("LEFT").key("ENTER", hold=700).screen("0 of 6 done").key("BACK").wait("Reading due in")
        script.screen("Daily Reading.*Settings").key("ENTER").screen(FIRST_READING).key("ENTER", hold=700)
        card.run(go_home(script.screen("1 of 6 done")))
        check(done(card) == [[1, 1]], f"wrong readings done: {done(card)}")
        # The next unread reading is open the next time.
        card.run(go_home(open_plan("Week 1, reading 2")))
    finally:
        card.close()


def case_wake(program, out):
    card = new_card(program, out, "wake")
    try:
        script = open_plan(FIRST_READING).key("ENTER").screen(mark("A", "GEN", 1))
        card.run(script.key("RIGHT").screen(mark("A", "JHN", 2, 30)).idle(500).key("SLEEP").idle(1500))
        # Awake in the same passage, which still ends the reading.
        script = Script().screen(mark("A", "JHN", 2, 30)).key("RIGHT").screen("Reading complete")
        script.key("LEFT").screen(mark("A", "JHN", 2, 30))
        script = go_home(script).key("DOWN").key("DOWN").key("ENTER").screen(mark("A", "GEN", 1))
        card.run(script.idle(500).key("SLEEP").idle(1500))
        # The Bible was opened for itself, so the page after Genesis 1 is Genesis 2.
        card.run(go_home(Script().screen(mark("A", "GEN", 1)).key("RIGHT").screen(mark("A", "GEN", 2))))
    finally:
        card.close()


def case_switch(program, out):
    card = new_card(program, out, "switch")
    try:
        # The second version has an old place of its own. The Bible was last read in the first one.
        card.save("bible.json", {"version": 1, "bible": "BBB", "book": "GEN", "chapter": 2})
        script = Script().screen("Daily Reading.*Settings").key("UP").key("UP").key("UP").key("ENTER")
        card.run(go_home(script.screen(mark("B", "GEN", 2)).idle(500)))
        card.save("bible.json", {"version": 1, "bible": "AAA", "book": "JHN", "chapter": 1})
        script = open_plan(FIRST_READING).key("ENTER").screen(mark("A", "GEN", 1))
        script.key("RIGHT").screen(mark("A", "JHN", 2, 30)).idle(500)
        script.key("ENTER", hold=700).screen("Reading Plan").key("DOWN").key("ENTER")
        script.screen("BBB Test Bible").key("DOWN").key("ENTER").screen(mark("B", "JHN", 2, 30)).key("RIGHT").screen(
            "Reading complete"
        )
        # The Bible opens in the new version, at the chapter it was left at.
        script = go_home(script).key("DOWN").key("DOWN").key("ENTER").screen(mark("B", "JHN", 1))
        card.run(go_home(script))
        check(done(card) == [[1, 1]], f"wrong readings done: {done(card)}")
    finally:
        card.close()


def case_sunday(program, out):
    card = new_card(program, out, "sunday", done=[[1, d] for d in range(1, 6)], sundays=True)
    try:
        # It opens by itself on the Sunday only. Later it is the box to the left of the week's first reading.
        if today().date() == sunday().date():
            script = open_plan("Smoke Sunday")
        else:
            script = open_plan("Week 2, reading 1").key("UP").screen("Week 1, reading 1").key("LEFT")
        script.screen("Smoke Sunday.*Exodus 1:2.*3").key("ENTER").screen(mark("A", "EXO", 1, 2))
        script.key("RIGHT").screen(mark("A", "JHN", 1)).key("RIGHT").screen("Reading complete.*Next: week 2")
        screens = card.run(go_home(script))
        check(not any("1800" in s for s in screens), "a Sunday reading shows a date")
        check(card.load("plan-smoke.json")["lessons"] == [f"{sunday():%Y-%m-%d}"], "the Sunday was not marked done")
    finally:
        card.close()


def case_invalid(program, out):
    card = new_card(program, out, "invalid", plan=PLAN.replace("GEN 2", "GEN two"))
    try:
        script = open_plan("Reading plan not valid")
        card.run(script.key("ENTER").key("RIGHT").key("BACK").screen("Settings"))
    finally:
        card.close()


CASES = {
    "read": case_read,
    "mark": case_mark,
    "wake": case_wake,
    "switch": case_switch,
    "sunday": case_sunday,
    "invalid": case_invalid,
}


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("program", type=Path, help="simulator binary, e.g. .pio/build/simulator_x4c/program")
    parser.add_argument("--out", type=Path, default=REPO_ROOT / "sim-artifacts/reading-plan", help="folder for logs")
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
