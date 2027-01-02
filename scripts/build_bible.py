#!/usr/bin/env python3
"""Build a Bible EPUB for the CrossPoint Bible reader.

    python3 scripts/build_bible.py                  # bsb.epub
    python3 scripts/build_bible.py --version kjv    # kjv.epub
    python3 scripts/build_bible.py --version ehv --source <USX folder or zip>

  bsb  Berean Standard Bible, from the official USX download.
  kjv  King James Version: eBible.org's eng-kjv text (66 books) with the
       paragraph, stanza and poetry line breaks of the 1873 Cambridge
       Paragraph Bible (engkjvcpb).
  ehv  Evangelical Heritage Version, from local USX files. It is copyrighted:
       keep its text and its EPUB out of this public repository.

Sources are downloaded unless local zip files are given. The output has one
XHTML file per chapter, an index at META-INF/crosspoint-bible.txt, and the
cover from scripts/bible_covers/<version>.png. Copy it to /Bibles/ on the SD
card. Only the Python standard library is needed.
"""

import argparse
import difflib
import http.client
import io
import os
import posixpath
import re
import sys
import tempfile
import urllib.request
import xml.etree.ElementTree as ET
import zipfile
import zlib
from pathlib import Path
from xml.sax.saxutils import escape

COVER_DIR = Path(__file__).resolve().parent / "bible_covers"
INDEX_PATH = "META-INF/crosspoint-bible.txt"
FORMAT_VERSION = 1
MAX_INDEX_BYTES = 8 * 1024
MAX_BOOKS = 100
MAX_CHAPTERS = 200
MAX_ID_BYTES = 12
MAX_TITLE_BYTES = 64
CHAPTER_COUNT = 1189

ZIP_TIME = (1980, 1, 1, 0, 0, 0)
ZIP_LEVEL = 9
INDENT = "&#160;" * 5

GROUPS = [
    ("Law", "GEN Genesis|EXO Exodus|LEV Leviticus|NUM Numbers|DEU Deuteronomy"),
    (
        "History",
        "JOS Joshua|JDG Judges|RUT Ruth|1SA 1 Samuel|2SA 2 Samuel|1KI 1 Kings|2KI 2 Kings|"
        "1CH 1 Chronicles|2CH 2 Chronicles|EZR Ezra|NEH Nehemiah|EST Esther",
    ),
    ("Poetry & Wisdom", "JOB Job|PSA Psalms|PRO Proverbs|ECC Ecclesiastes|SNG Song of Solomon"),
    ("Major Prophets", "ISA Isaiah|JER Jeremiah|LAM Lamentations|EZK Ezekiel|DAN Daniel"),
    (
        "Minor Prophets",
        "HOS Hosea|JOL Joel|AMO Amos|OBA Obadiah|JON Jonah|MIC Micah|NAM Nahum|HAB Habakkuk|ZEP Zephaniah|"
        "HAG Haggai|ZEC Zechariah|MAL Malachi",
    ),
    ("Gospels & Acts", "MAT Matthew|MRK Mark|LUK Luke|JHN John|ACT Acts"),
    (
        "Paul's Letters",
        "ROM Romans|1CO 1 Corinthians|2CO 2 Corinthians|GAL Galatians|EPH Ephesians|PHP Philippians|"
        "COL Colossians|1TH 1 Thessalonians|2TH 2 Thessalonians|1TI 1 Timothy|2TI 2 Timothy|"
        "TIT Titus|PHM Philemon",
    ),
    (
        "General Letters & Revelation",
        "HEB Hebrews|JAS James|1PE 1 Peter|2PE 2 Peter|1JN 1 John|2JN 2 John|3JN 3 John|JUD Jude|REV Revelation",
    ),
]
# (group, code, list name, name before a chapter number), in canonical order.
BOOKS = [
    (group, code, name, "Psalm" if code == "PSA" else name)
    for group, entries in GROUPS
    for code, name in (entry.split(" ", 1) for entry in entries.split("|"))
]

VERSIONS = {
    "bsb": {
        "id": "BSB",
        "title": "Berean Standard Bible",
        "book_title": "BSB Bible",
        # The device shows the creator, so it names the translation; the credits are in the notice.
        "creator": "Berean Standard Bible",
        # First printed in 2016; the copyright page of bereanbible.com/bsb.pdf lists it.
        "published": "2016",
        "notice": "The Holy Bible, Berean Standard Bible, BSB is produced in cooperation with Bible Hub, "
        "Discovery Bible, OpenBible.com, and the Berean Bible Translation Committee. "
        "This text of God's Word has been dedicated to the public domain.",
        "url": "https://bereanbible.com/bsb_usx.zip",
        "verses": 31086,
    },
    "kjv": {
        "id": "KJV",
        "title": "King James Version",
        "book_title": "KJV Bible",
        "creator": "King James Version",
        "published": "1611",
        "notice": "King James Version, translated in 1611, 1769 text, from eBible.org. Paragraphing from the Cambridge Paragraph "
        "Bible of 1873. Public domain outside the United Kingdom, where rights are vested in the Crown.",
        "url": "https://ebible.org/Scriptures/eng-kjv_usfm.zip",
        "breaks_url": "https://ebible.org/Scriptures/engkjvcpb_usfm.zip",
        "verses": 31102,
    },
    "ehv": {
        "id": "EHV",
        "title": "Evangelical Heritage Version",
        "book_title": "EHV Bible",
        "creator": "Evangelical Heritage Version",
        "published": "2019",
        "notice": "The Holy Bible, Evangelical Heritage Version ®, EHV ®, © 2017 Wartburg Project, Inc. "
        "All rights reserved.",
        "names": {"SNG": "Song of Songs"},
        "verses": 31096,
    },
}

# Sizes and styles follow the BSB's own PDF. The Bible reader always applies this
# stylesheet, so heading tags can say what a heading is instead of how big it is.
STYLESHEET = """\
h1 { font-size: 1.5em; text-align: center; margin: 0 0 0.2em 0; }
p.range { font-size: 1.2em; font-style: italic; text-align: center; margin: 0 0 0.7em 0; }
h2 { font-size: 1.2em; text-align: center; margin: 0.25em 0 0.6em 0; }
h2.psalm { margin: 0.25em 0 0.25em 0; }
h3 { font-size: 1em; text-align: left; margin: 0.5em 0 0.6em 0; }
h3.psalm { font-style: italic; text-align: center; margin: 0 0 0.6em 0; }
h4 { font-size: 1em; font-style: italic; font-weight: normal; text-align: left; margin: 0.25em 0 0.6em 0; }
h4.letter { font-style: normal; font-weight: bold; text-align: center; margin: 0.5em 0 0.6em 0; }
p.psalm-title { font-style: italic; text-align: center; margin: 0; }
p.note { font-style: italic; text-align: center; margin: 0; }
p.center { text-align: center; margin: 0; }
p.inset { margin: 0 0 0 1.5em; }
p.inset2 { margin: 0 0 0 3em; }
p.inset3 { margin: 0 0 0 4.5em; }
span.roman { font-style: normal; }
span.sc { font-variant: small-caps; }
"""

# Mark text missing from some manuscripts, as the omitted footnotes explain. Fonts lack them.
HALF_BRACKETS = re.compile("[˻˼⸤⸥]")
# Characters outside Latin letters and common punctuation, which a font may lack.
UNDRAWABLE = re.compile("[^ -~\u00a0-\u017f\u2010-\u2026]")
HEBREW = re.compile("[\u0590-\u05ff]")


class ConvertError(Exception):
    pass


# --- Output model -----------------------------------------------------------
# A run is a list of items: an int is a verse number, (text, style) is text.
# A style is a string of letters: "i" italic, "c" small caps, "s" superscript,
# "r" roman, "t" a title or foreign word, italic in roman text and roman in italic text.
# A block is (kind, lines), where kind is a key of BLOCK_TAGS and each line is
# (indent level, run).

# kind -> (tag, class). The chapter heading, written by Chapter.html, is the h2.
BLOCK_TAGS = {
    "division": ("h1", None),  # BOOK I of the Psalter
    "range": ("p", "range"),  # the Psalms in that book
    "section": ("h3", None),
    "psalm-section": ("h3", "psalm"),
    "subsection": ("h4", None),
    "letter": ("h4", "letter"),  # Psalm 119
    "p": ("p", None),
    "inset": ("p", "inset"),
    "inset2": ("p", "inset2"),
    "inset3": ("p", "inset3"),
    # The firmware wraps these lines at their own indent, as it does poetry.
    "list": ("p", "list"),
    "inset-list": ("p", "inset list"),
    "center": ("p", "center"),
    "note": ("p", "note"),
    # The firmware finds poetry by this exact markup.
    "poetry": ("p", "poetry"),
    "psalm-title": ("p", "psalm-title"),
}
ITALIC_KINDS = {"range", "note", "psalm-title"}
BEFORE_CHAPTER = {"division", "range"}
PROSE_KINDS = {"p", "inset", "inset2", "inset3", "list", "inset-list"}
# An inline style, because the firmware compares the class with exactly "poetry".
# The same margin as p.inset.
INSET_POETRY = ' style="margin-left: 1.5em"'
STYLE_TAGS = {"i": "i", "r": 'span class="roman"', "c": 'span class="sc"', "s": "sup"}


def plain(run):
    return "".join(item[0] for item in run if not isinstance(item, int))


def normalize(run):
    """Collapse whitespace, trim the ends, and put one space before each inner verse number."""
    out = []
    space = False
    for item in run:
        if isinstance(item, int):
            if out:
                out.append((" ", ""))
            out.append(item)
            space = False
            continue
        text, style = item
        text = re.sub(r"\s+", " ", text)
        if not text:
            continue
        if text.startswith(" "):
            space = True
            text = text[1:]
        if not text:
            continue
        trailing = text.endswith(" ")
        text = text.rstrip(" ")
        previous = out[-1] if out else None
        if space and previous is not None and not isinstance(previous, int):
            if previous[1] == style:
                out[-1] = (previous[0] + " " + text, style)
                space = trailing
                continue
            out.append((" ", ""))
        if out and not isinstance(out[-1], int) and out[-1][1] == style:
            out[-1] = (out[-1][0] + text, style)
        else:
            out.append((text, style))
        space = trailing
    return out


def resolve_style(style, all_italic):
    """Turn "t" into italic or roman, so that it differs from the text around it."""
    italic = "i" in style or all_italic
    slants = ("i", "r") if "t" in style else ("", "i")
    return "".join(c for c in "cs" if c in style) + slants[italic]


def render_run(run, all_italic=False):
    parts = []
    run = [item if isinstance(item, int) else (item[0], resolve_style(item[1], all_italic)) for item in run]
    for item in normalize(run):
        if isinstance(item, int):
            # The firmware finds and hides verse numbers by this exact markup.
            parts.append(f'<span class="v"><sup>{item}</sup>&#160;</span>')
            continue
        text, style = item
        if missing := UNDRAWABLE.search(text):
            raise ConvertError(f"the reader's fonts may lack U+{ord(missing[0]):04X} in {text!r}")
        text = escape(text)
        for key in style if text.strip() else "":
            tag = STYLE_TAGS[key]
            text = f"<{tag}>{text}</{tag.split()[0]}>"
        parts.append(text)
    return "".join(parts)


class Chapter:
    def __init__(self):
        self.blocks = []
        self.open_lines = False

    def add(self, kind, run):
        self.open_lines = False
        if normalize(run):
            self.blocks.append((kind, [(0, list(run))]))

    def add_line(self, run, indent=0, kind="poetry"):
        """Append a poetry, list or centered line to the open run of lines."""
        if not normalize(run):
            return
        open_kind = self.blocks[-1][0] if self.open_lines else None
        if open_kind in ("inset", "inset-list") and indent and kind != "center":
            # A line indented under an inset paragraph, as the answers in Deuteronomy 27.
            self.blocks[-1] = ("inset-list", self.blocks[-1][1])
        elif open_kind in ("poetry", "list") and kind != "center":
            # The BSB mixes a few poetry-styled lines into lists; keep the list whole.
            if kind == "list":
                self.blocks[-1] = ("list", self.blocks[-1][1])
        elif open_kind != kind:
            self.blocks.append((kind, []))
        self.open_lines = True
        self.blocks[-1][1].append((indent, list(run)))

    def end_lines(self):
        self.open_lines = False

    def runs(self):
        return [run for _, lines in self.blocks for _, run in lines]

    def verses(self):
        return [item for run in self.runs() for item in run if isinstance(item, int)]

    def mostly_prose(self):
        """Whether the chapter has more prose than poetry, so that its poetry is set in from the margin."""
        prose = poetry = 0
        for kind, lines in self.blocks:
            length = sum(len(plain(run)) for _, run in lines)
            if kind == "poetry":
                poetry += length
            elif kind in PROSE_KINDS:
                prose += length
        return prose > poetry

    def html(self, heading=None):
        # A Psalm's number and title read as one heading, with little space between them.
        titled = next((kind for kind, _ in self.blocks if kind not in BEFORE_CHAPTER), None) == "psalm-section"
        name = "chapter psalm" if titled else "chapter"
        chapter = f'<h2 class="{name}">{escape(heading)}</h2>' if heading else None
        inset = self.mostly_prose()
        out = []
        for kind, lines in self.blocks:
            tag, name = BLOCK_TAGS[kind]
            if chapter and kind not in BEFORE_CHAPTER:
                out.append(chapter)
                chapter = None
            body = "<br/>\n".join(INDENT * indent + render_run(run, kind in ITALIC_KINDS) for indent, run in lines)
            start = f'{tag} class="{name}"' if name else tag
            if inset and kind == "poetry":
                start += INSET_POETRY
            out.append(f"<{start}>{body}</{tag}>")
        return "\n".join(out)


def number(value, what):
    if value is None or not re.fullmatch(r"[0-9]+", value):
        raise ConvertError(f"unsupported {what} number: {value!r}")
    return int(value)


def strip_hebrew(text):
    return HEBREW.sub("", text)


# --- BSB and EHV (USX) --------------------------------------------------------------

# Includes the book titles (mt1, mt2) and introductions (ip, ie).
USX_SKIPPED = {"h", "toc1", "toc2", "toc3", "ide", "mt1", "mt2", "ip", "ie", "cl", "r"}
USX_BLOCKS = {
    "p": "p",
    "m": "p",
    "nb": "p",
    "lf": "p",
    "pi": "inset",
    "mi": "inset",
    "pi2": "inset2",
    "pi3": "inset3",
    "pc": "center",
    "d": "note",
    "ms": "division",
    "ms1": "division",
    "s1": "section",
    "s2": "subsection",
    "sp": "subsection",
    "qa": "letter",
}
# style -> (indent level, kind)
USX_LINES = {
    "q": (0, "poetry"),
    "q1": (0, "poetry"),
    "q2": (1, "poetry"),
    "q3": (2, "poetry"),
    "qr": (1, "poetry"),
    "qc": (0, "center"),
    "li": (0, "list"),
    "li1": (0, "list"),
    "li2": (1, "list"),
    "li3": (2, "list"),
}
# style -> letters of the output model's style
USX_CHARS = {
    "add": "",  # the BSB does not set off added words
    "wj": "",
    "nd": "c",
    "sc": "c",
    "tl": "t",
    "bk": "t",
    "em": "t",
    "it": "i",
    "qs": "i",
    "ord": "s",
}
NOTE_GAP = "\x00"  # marks where a footnote was dropped


def tidy_bsb(text):
    """Repair spacing the USX source gets wrong, mostly around dropped markup."""
    # A footnote between two words can hold the only space.
    text = re.sub(rf"(?<=\S){NOTE_GAP}+(?=[\w“‘(])", " ", text).replace(NOTE_GAP, "")
    text = re.sub(r"\s+", " ", text)
    text = re.sub(r"(?<=[A-Za-z][,;:])(?=[A-Za-z“‘])", " ", text)
    text = text.replace("evenif", "even if")  # Jeremiah 22:24
    text = re.sub(r" ?— ?", "—", text)  # closed up, as in the published text
    text = re.sub(r"(?<! \.) (?=[,;:!?”)]|\.(?! ?\.))", "", text)
    return re.sub(r"([“‘(]) ", r"\1", text)


def usx_run(element, where, run, style=""):
    if element.text:
        run.append((element.text, style))
    for child in element:
        name = child.get("style")
        if child.tag == "verse":
            if child.get("number") is not None:
                run.append(number(child.get("number"), f"{where} verse"))
        elif child.tag == "note" and name in ("f", "x"):
            run.append((NOTE_GAP, style))
        elif child.tag == "char" and name in USX_CHARS:
            usx_run(child, where, run, style + USX_CHARS[name])
        elif child.tag == "ref":
            usx_run(child, where, run, style)
        else:
            raise ConvertError(f"{where}: unknown USX element <{child.tag} style={name!r}>")
        if child.tail:
            run.append((child.tail, style))
    return run


def tidy_run(run):
    """Apply tidy_bsb to the text between verse numbers. The BSB's text has no styles."""
    out = []
    pending = ""
    for item in [*run, None]:
        if item is None or isinstance(item, int):
            out.append((tidy_bsb(pending), ""))
            pending = ""
            if item is not None:
                out.append(item)
        else:
            pending += item[0]
    return out


def drop_notes(run):
    return [item if isinstance(item, int) else (item[0].replace(NOTE_GAP, ""), item[1]) for item in run]


def drop_half_brackets(run):
    return [item if isinstance(item, int) else (HALF_BRACKETS.sub("", item[0]), item[1]) for item in run]


def split_division(run):
    """Split "BOOK I: PSALMS 1-41" into the two lines the BSB has: "BOOK I" and "Psalms 1–41"."""
    match = re.fullmatch(r"(BOOK [IV]+): PSALMS (\d+)[-–](\d+)", plain(run).strip())
    if not match:
        return run, None
    return [(match[1], "")], [(f"Psalms {match[2]}–{match[3]}", "")]


def parse_usx(data, code, tidy=True):
    try:
        root = ET.fromstring(data)
    except ET.ParseError as error:
        raise ConvertError(f"{code}: invalid XML: {error}") from error
    book = root.find("book")
    if root.tag != "usx" or book is None or book.get("code") != code:
        raise ConvertError(f"{code}: not a USX file for this book")
    chapters = []
    for element in root:
        style = element.get("style")
        where = f"{code} {len(chapters)}"
        if element.tag == "book":
            continue
        if element.tag == "chapter":
            if element.get("number") is not None:
                if number(element.get("number"), f"{code} chapter") != len(chapters) + 1:
                    raise ConvertError(f"{code}: chapters out of order at {element.get('number')}")
                chapters.append(Chapter())
            continue
        if element.tag != "para" or style not in {*USX_SKIPPED, *USX_BLOCKS, *USX_LINES, "b"}:
            raise ConvertError(f"{where}: unknown USX element <{element.tag} style={style!r}>")
        if style in USX_SKIPPED:
            continue
        if not chapters:
            raise ConvertError(f"{code}: <para style={style!r}> in the wrong place")
        chapter = chapters[-1]
        if style == "b":
            chapter.end_lines()
            continue
        run = usx_run(element, where, [])
        run = tidy_run(run) if tidy else drop_half_brackets(drop_notes(run))
        if style == "qa":
            run = [item if isinstance(item, int) else (strip_hebrew(item[0]), item[1]) for item in run]
        if style in USX_LINES:
            chapter.add_line(run, *USX_LINES[style])
        elif style in ("ms", "ms1"):
            title, psalms = split_division(run)
            chapter.add("division", title)
            if psalms:
                chapter.add("range", psalms)
        elif style == "d" and chapter.blocks and chapter.blocks[-1][0] == "division":
            chapter.add("range", run)
        elif style == "d" and code == "PSA":
            chapter.add("psalm-title", run)
        elif style == "d" and any(isinstance(i, int) for i in run):
            # The BSB also styles Zechariah 12:1 as "d", but prints it as an ordinary verse.
            chapter.add("p", run)
        elif style == "s1" and code == "PSA" and not chapter.verses():
            chapter.add("psalm-section", run)
        else:
            chapter.add(USX_BLOCKS[style], run)
            # The EHV indents lines under this one.
            chapter.open_lines = style == "mi"
    return chapters


# --- KJV (USFM) -------------------------------------------------------------

USFM_SKIPPED = {"id", "ide", "h", "toc1", "toc2", "toc3", "mt1", "mt2", "mt3", "rem"}
USFM_PROSE = {"p", "m", "nb"}
USFM_ASIDES = {"d", "s1", "qc", "mi"}
USFM_CHARS = {"w", "add", "nd", "wj", "tl", "sc"}
USFM_MARKER = re.compile(r"\\(\+?)([a-z0-9-]+)(\*?)")


class UsfmBook:
    """Verses of one USFM book, with the breaks and asides around them."""

    def __init__(self):
        self.verses = {}  # (chapter, verse) -> run, in reading order
        self.breaks = {}  # (chapter, verse) -> [(char offset, kind)]
        self.before = {}  # (chapter, verse) -> [(marker, run)]
        self.after = {}  # (chapter, verse) -> [(marker, run)]


def usfm_tokens(text, code):
    """Yield (marker, None) for structure and (None, (text, style)) for text."""
    text = re.sub(r"\\f\s.*?\\f\*", "", text, flags=re.S)
    stack = []
    pos = 0

    def emit(chunk):
        if "w" in stack:
            chunk = chunk.split("|", 1)[0]
        chunk = chunk.replace("¶", " ")
        return (None, (chunk, "i" if "add" in stack else "")) if chunk else None

    for match in USFM_MARKER.finditer(text):
        token = emit(text[pos : match.start()])
        if token:
            yield token
        _, marker, closing = match.groups()
        pos = match.end()
        if marker in USFM_CHARS:
            if closing:
                if not stack or stack.pop() != marker:
                    raise ConvertError(f"{code}: unbalanced \\{marker}*")
                continue
            stack.append(marker)
        elif closing:
            raise ConvertError(f"{code}: unknown USFM marker \\{marker}*")
        else:
            if stack:
                raise ConvertError(f"{code}: \\{stack[-1]} not closed before \\{marker}")
            yield (marker, None)
        # One whitespace character after an opening marker belongs to the marker.
        if text[pos : pos + 1] in (" ", "\t", "\n", "\r"):
            pos += 1
    token = emit(text[pos:])
    if token:
        yield token
    if stack:
        raise ConvertError(f"{code}: \\{stack[-1]} not closed")


def parse_usfm(data, code):
    try:
        text = data.decode("utf-8-sig") if isinstance(data, bytes) else data
    except UnicodeDecodeError as error:
        raise ConvertError(f"{code}: not UTF-8: {error}") from error
    if not re.match(rf"\\id\s+{code}\b", text):
        raise ConvertError(f"{code}: not a USFM file for this book")

    # Group the stream into (marker, run).
    segments = []
    for marker, item in usfm_tokens(text, code):
        if marker:
            segments.append((marker, []))
        else:
            segments[-1][1].append(item)

    def take_number(run, what):
        match = re.match(r"(\S+)\s?", run[0][0]) if run else None
        if not match:
            raise ConvertError(f"{code}: missing {what} number")
        run[0] = (run[0][0][match.end() :], run[0][1])
        return number(match.group(1), f"{code} {what}")

    book = UsfmBook()
    chapter = 0
    current = None
    poetry = False
    pending = None  # break waiting for the next text
    asides = []

    def add_text(run):
        nonlocal pending
        if not plain(run).strip():
            return
        if current is None:
            raise ConvertError(f"{code} {chapter}: text outside a verse: {plain(run).strip()[:40]!r}")
        verse = book.verses[current]
        if verse:
            verse.append((" ", ""))
        if pending:
            book.breaks.setdefault(current, []).append((len(plain(verse)), pending))
            pending = None
        verse.extend(run)

    def flush_asides():
        if asides:
            if not book.verses:
                raise ConvertError(f"{code}: heading or title with no verse after it")
            book.after.setdefault(list(book.verses)[-1], []).extend(asides)
            asides.clear()

    for marker, run in segments:
        if marker in USFM_SKIPPED:
            continue
        if marker == "c":
            if take_number(run, "chapter") != chapter + 1:
                raise ConvertError(f"{code}: chapters out of order after {chapter}")
            flush_asides()
            chapter += 1
            current = None
            pending = "stanza" if poetry else "para"
            add_text(run)
            continue
        if not chapter:
            raise ConvertError(f"{code}: \\{marker} before the first chapter")
        if marker == "v":
            key = (chapter, take_number(run, "verse"))
            if key in book.verses:
                raise ConvertError(f"{code} {chapter}:{key[1]} appears twice")
            current = key
            book.verses[key] = []
            if asides:
                book.before[key] = list(asides)
                asides.clear()
            add_text(run)
        elif marker in USFM_PROSE:
            if marker != "nb" or poetry:
                pending = "para"
            poetry = False
            add_text(run)
        elif marker == "q1":
            if not poetry:
                pending = "stanza"
            elif pending is None:
                pending = "line"
            elif pending == "para":
                pending = "stanza"
            poetry = True
            add_text(run)
        elif marker == "b":
            pending = "stanza" if poetry else "para"
            add_text(run)
        elif marker in USFM_ASIDES:
            asides.append((marker, run))
            pending = "stanza" if poetry else "para"
            current = None
        else:
            raise ConvertError(f"{code} {chapter}: unknown USFM marker \\{marker}")
    flush_asides()
    return book


def words(run):
    """Split a run at whitespace. Returns [(char offset, run of that word)]."""
    out = []
    word = []
    start = offset = 0
    for text, style in run:
        for match in re.finditer(r"\S+|\s+", text):
            piece = match.group(0)
            if piece[0].isspace():
                if word:
                    out.append((start, word))
                    word = []
            else:
                if not word:
                    start = offset + match.start()
                word.append((piece, style))
        offset += len(text)
    if word:
        out.append((start, word))
    return out


def align_key(word):
    return re.sub(r"[\W_]", "", strip_hebrew(plain(word)).lower())


def align_position(source, target, index):
    """Map a word index in `source` to `target`, or None when neither neighbor matches."""
    matcher = difflib.SequenceMatcher(None, source, target, autojunk=False)
    mapping = {}
    for a, b, size in matcher.get_matching_blocks():
        for k in range(size):
            mapping[a + k] = b + k
    if index in mapping:
        return mapping[index]
    if index - 1 in mapping:
        return mapping[index - 1] + 1
    return None


def stronger(old, new):
    return old if old and new == "line" else new


def transfer_breaks(code, text_book, layout_book, warn):
    """Return {(chapter, verse): {word index: kind}} for text_book's verses."""
    keys = list(text_book.verses)
    if keys != list(layout_book.verses):
        diff = sorted(set(keys) ^ set(layout_book.verses))
        detail = ", ".join(f"{c}:{v}" for c, v in diff[:5]) or "different order"
        raise ConvertError(f"{code}: verse lists differ ({detail})")

    result = {}
    carry = None
    for n, key in enumerate(keys):
        placed = {}
        if carry:
            placed[0] = carry
            carry = None
        source = [align_key(w) for _, w in words(layout_book.verses[key])]
        offsets = [o for o, _ in words(layout_book.verses[key])]
        target = [align_key(w) for _, w in words(text_book.verses[key])]
        last = 0
        for offset, kind in layout_book.breaks.get(key, []):
            index = sum(1 for o in offsets if o < offset)
            if index == 0:
                pos = 0
            elif index >= len(source):
                pos = len(target)
            else:
                pos = align_position(source, target, index)
                if pos is None:
                    where = f"{code} {key[0]}:{key[1]}"
                    if kind == "line":
                        warn(f"{where}: could not place a line break; dropped")
                        continue
                    pos = 0 if index * 2 < len(source) else len(target)
                    warn(f"{where}: could not place a paragraph break; moved to the nearer end of the verse")
            # A moved break must not pass an earlier one, or prose and poetry swap.
            pos = last = max(pos, last)
            if pos >= len(target) and pos > 0:
                if n + 1 < len(keys) and keys[n + 1][0] == key[0]:
                    carry = stronger(carry, kind)
                continue
            placed[pos] = stronger(placed.get(pos), kind)
        result[key] = placed
    return result


def join_words(run, pieces):
    for _, word in pieces:
        if run and not isinstance(run[-1], int):
            run.append((" ", ""))
        run.extend(word)


def verse_texts(chapters):
    """Non-whitespace text of each verse in the output model."""
    texts = {}
    for c, chapter in enumerate(chapters, 1):
        key = None
        for kind, lines in chapter.blocks:
            if kind not in ("p", "poetry"):
                continue
            for _, run in lines:
                for item in run:
                    if isinstance(item, int):
                        key = (c, item)
                        texts[key] = ""
                    else:
                        texts[key] += re.sub(r"\s", "", item[0])
    return texts


def convert_kjv_book(code, text_data, layout_data, warn):
    text_book = parse_usfm(text_data, code)
    layout_book = parse_usfm(layout_data, code)
    breaks = transfer_breaks(code, text_book, layout_book, warn)
    chapters = []
    run = []
    poetry = False

    def flush():
        nonlocal run
        if run:
            if poetry:
                chapters[-1].add_line(run)
            else:
                chapters[-1].add("p", run)
        run = []

    for key, verse in text_book.verses.items():
        c, v = key
        if c != len(chapters):
            flush()
            if c != len(chapters) + 1:
                raise ConvertError(f"{code}: chapter {len(chapters) + 1} has no verses")
            chapters.append(Chapter())
            chapters[-1].end_lines()
        chapter = chapters[-1]
        for marker, aside in text_book.before.get(key, []):
            flush()
            if marker == "d" and code == "PSA":
                chapter.add("psalm-title", aside)
            elif marker == "d":
                chapter.add("note", aside)
            elif marker == "s1":
                chapter.add("letter", [(strip_hebrew(t), i) for t, i in aside])
            else:
                raise ConvertError(f"{code} {c}:{v}: unexpected \\{marker}")

        pieces = words(verse)
        placed = breaks[key]
        cuts = sorted({0, *placed, len(pieces)})
        for start, end in zip(cuts, cuts[1:]):
            kind = placed.get(start)
            if kind:
                flush()
                if kind != "line":
                    chapter.end_lines()
                    poetry = kind == "stanza"
            if start == 0:
                run.append(v)
            join_words(run, pieces[start:end])

        for marker, aside in text_book.after.get(key, []):
            flush()
            if marker not in ("s1", "d"):
                raise ConvertError(f"{code} {c}:{v}: unexpected \\{marker}")
            chapter.add("note", aside)
    flush()

    expected = {key: re.sub(r"\s", "", plain(verse)) for key, verse in text_book.verses.items()}
    actual = verse_texts(chapters)
    for key, text in expected.items():
        if actual.get(key) != text:
            raise ConvertError(f"{code} {key[0]}:{key[1]}: output text differs from the source")
    return chapters


# --- EPUB -------------------------------------------------------------------

XML = '<?xml version="1.0" encoding="UTF-8"?>\n'


def xhtml(title, body, extra_ns="", stylesheet=None):
    style = f'<link rel="stylesheet" type="text/css" href="{stylesheet}"/>' if stylesheet else ""
    return (
        f'{XML}<!DOCTYPE html>\n<html xmlns="http://www.w3.org/1999/xhtml"{extra_ns} xml:lang="en" lang="en">\n'
        f"<head><title>{escape(title)}</title>{style}</head>\n<body>\n{body}\n</body>\n</html>\n"
    )


def build_index(version, books):
    def field(value, limit=None):
        if not value or re.search(r"[\t\r\n]", value):
            raise ConvertError(f"invalid index field: {value!r}")
        if limit and len(value.encode()) > limit:
            raise ConvertError(f"index field longer than {limit} bytes: {value!r}")
        return value

    if len(books) > MAX_BOOKS:
        raise ConvertError("too many books for the index")
    rows = [
        ("crosspoint-bible", str(FORMAT_VERSION)),
        ("id", field(version["id"], MAX_ID_BYTES)),
        ("title", field(version["title"], MAX_TITLE_BYTES)),
        ("notice", field(version["notice"])),
    ]
    group = None
    for (book_group, code, name, short), chapters in books:
        if not 1 <= len(chapters) <= MAX_CHAPTERS:
            raise ConvertError(f"{code}: {len(chapters)} chapters")
        if book_group != group:
            group = book_group
            rows.append(("group", field(group)))
        rows.append(("book", code, str(len(chapters)), field(name), field(short)))
    data = "".join("\t".join(row) + "\n" for row in rows).encode()
    if len(data) > MAX_INDEX_BYTES:
        raise ConvertError(f"index is {len(data)} bytes, over the {MAX_INDEX_BYTES} limit")
    return data


def build_epub(version, books, cover=None):
    """books: [((group, code, name, short), [Chapter])]. Returns the EPUB bytes."""
    identifier = f"urn:crosspoint-bible:{version['id']}"
    title = escape(version["book_title"])
    entries = []
    for (_, code, _, short), chapters in books:
        for n, chapter in enumerate(chapters, 1):
            entries.append((f"c{code}{n:03d}", f"c/{code}{n:03d}.xhtml", f"{short} {n}", chapter))

    nav = "\n".join(f'<li><a href="{href}">{escape(label)}</a></li>' for _, href, label, _ in entries)
    nav = xhtml(
        version["book_title"],
        f'<nav epub:type="toc" id="toc">\n<ol>\n{nav}\n</ol>\n</nav>',
        ' xmlns:epub="http://www.idpf.org/2007/ops"',
    )
    points = "\n".join(
        f'<navPoint id="n{i}" playOrder="{i}"><navLabel><text>{escape(label)}</text></navLabel><content src="{href}"/></navPoint>'
        for i, (_, href, label, _) in enumerate(entries, 1)
    )
    ncx = (
        f'{XML}<ncx xmlns="http://www.daisy.org/z3986/2005/ncx/" version="2005-1">\n'
        f'<head><meta name="dtb:uid" content="{identifier}"/></head>\n'
        f"<docTitle><text>{title}</text></docTitle>\n<navMap>\n{points}\n</navMap>\n</ncx>\n"
    )
    manifest = [
        '<item id="nav" href="nav.xhtml" media-type="application/xhtml+xml" properties="nav"/>',
        '<item id="css" href="style.css" media-type="text/css"/>',
        '<item id="ncx" href="toc.ncx" media-type="application/x-dtbncx+xml"/>',
    ]
    cover_meta = ""
    if cover is not None:
        manifest.append('<item id="cover" href="cover.png" media-type="image/png" properties="cover-image"/>')
        cover_meta = '<meta name="cover" content="cover"/>\n'
    manifest += [f'<item id="{i}" href="{href}" media-type="application/xhtml+xml"/>' for i, href, _, _ in entries]
    spine = "\n".join(f'<itemref idref="{i}"/>' for i, _, _, _ in entries)
    opf = (
        f'{XML}<package xmlns="http://www.idpf.org/2007/opf" version="3.0" unique-identifier="bookid">\n'
        '<metadata xmlns:dc="http://purl.org/dc/elements/1.1/">\n'
        f'<dc:identifier id="bookid">{identifier}</dc:identifier>\n'
        f"<dc:title>{title}</dc:title>\n"
        f"<dc:creator>{escape(version['creator'])}</dc:creator>\n"
        f"<dc:date>{version['published']}</dc:date>\n<dc:language>en</dc:language>\n"
        f"<dc:rights>{escape(version['notice'])}</dc:rights>\n"
        # EPUB 3 requires this field; a fixed value keeps the output identical.
        '<meta property="dcterms:modified">2000-01-01T00:00:00Z</meta>\n'
        f"{cover_meta}</metadata>\n<manifest>\n" + "\n".join(manifest) + "\n</manifest>\n"
        f'<spine toc="ncx">\n{spine}\n</spine>\n</package>\n'
    )
    container = (
        f'{XML}<container version="1.0" xmlns="urn:oasis:names:tc:opendocument:xmlns:container">\n'
        '<rootfiles><rootfile full-path="content.opf" media-type="application/oebps-package+xml"/></rootfiles>\n'
        "</container>\n"
    )

    buffer = io.BytesIO()
    with zipfile.ZipFile(buffer, "w") as archive:

        def put(name, data, stored=False):
            info = zipfile.ZipInfo(name, ZIP_TIME)
            info.create_system = 3
            info.external_attr = 0o644 << 16
            info.compress_type = zipfile.ZIP_STORED if stored else zipfile.ZIP_DEFLATED
            if isinstance(data, str):
                data = data.encode()
            archive.writestr(info, data, compresslevel=None if stored else ZIP_LEVEL)

        put("mimetype", "application/epub+zip", stored=True)
        put(INDEX_PATH, build_index(version, books))
        put("META-INF/container.xml", container)
        put("content.opf", opf)
        put("style.css", STYLESHEET)
        put("nav.xhtml", nav)
        put("toc.ncx", ncx)
        for _, href, label, chapter in entries:
            put(href, xhtml(label, chapter.html(label), stylesheet="../style.css"))
        if cover is not None:
            put("cover.png", cover, stored=True)
    return buffer.getvalue()


# --- Command line -----------------------------------------------------------


def warn(message):
    print(f"warning: {message}", file=sys.stderr)


def load_source(path, url):
    if path:
        try:
            if Path(path).is_dir():
                buffer = io.BytesIO()
                with zipfile.ZipFile(buffer, "w") as archive:
                    for file in sorted(Path(path).glob("*.usx")):
                        archive.writestr(file.name, file.read_bytes())
                return buffer.getvalue()
            return Path(path).read_bytes()
        except OSError as error:
            raise ConvertError(f"cannot read {path}: {error}") from error
    print(f"Downloading {url}", file=sys.stderr)
    # Some hosts refuse Python's default user agent.
    request = urllib.request.Request(url, headers={"User-Agent": "Mozilla/5.0 (crosspoint build_bible.py)"})
    try:
        with urllib.request.urlopen(request, timeout=120) as response:
            return response.read()
    except (OSError, http.client.HTTPException) as error:
        raise ConvertError(f"cannot download {url}: {error}") from error


def read_books(data, pattern):
    """Map book codes to file contents for the 66 books; other files are ignored."""
    wanted = {code for _, code, _, _ in BOOKS}
    found = {}
    try:
        with zipfile.ZipFile(io.BytesIO(data)) as archive:
            for name in archive.namelist():
                match = re.fullmatch(pattern, posixpath.basename(name))
                if match and match.group(1) in wanted:
                    if match.group(1) in found:
                        raise ConvertError(f"two files for {match.group(1)} in the source")
                    found[match.group(1)] = archive.read(name)
    except (zipfile.BadZipFile, zlib.error, EOFError) as error:
        raise ConvertError(f"source is not a readable zip file: {error}") from error
    missing = [code for _, code, _, _ in BOOKS if code not in found]
    if missing:
        raise ConvertError(f"source is missing books: {' '.join(missing)}")
    return found


USX_NAME = r"(?:\d{3})?([0-9A-Z]{3})\.usx"
USFM_NAME = r"\d+-([0-9A-Z]{3})[^/]*\.u?sfm"


def convert(name, source, layout=None):
    if name in ("bsb", "ehv"):
        files = read_books(source, USX_NAME)
        books = [(book, parse_usx(files[book[1]], book[1], tidy=name == "bsb")) for book in BOOKS]
    else:
        files = read_books(source, USFM_NAME)
        layouts = read_books(layout, USFM_NAME)
        books = [(book, convert_kjv_book(book[1], files[book[1]], layouts[book[1]], warn)) for book in BOOKS]
    names = VERSIONS[name].get("names", {})
    books = [((g, code, names.get(code, n), names.get(code, short)), c) for (g, code, n, short), c in books]
    chapters = sum(len(c) for _, c in books)
    verses = sum(len(chapter.verses()) for _, c in books for chapter in c)
    expected = VERSIONS[name]["verses"]
    if (chapters, verses) != (CHAPTER_COUNT, expected):
        raise ConvertError(f"found {chapters} chapters and {verses} verses; expected {CHAPTER_COUNT} and {expected}")
    return books


def load_cover(name):
    path = COVER_DIR / f"{name}.png"
    if not path.is_file():
        warn(f"no cover at {path}; building without one")
        return None
    return path.read_bytes()


def write_atomic(path, data):
    path = Path(path).resolve()
    handle, temp = tempfile.mkstemp(dir=str(path.parent), suffix=".tmp")
    try:
        with os.fdopen(handle, "wb") as out:
            out.write(data)
        os.chmod(temp, 0o644)
        os.replace(temp, str(path))
    except BaseException:
        if os.path.exists(temp):
            os.remove(temp)
        raise


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--version", choices=sorted(VERSIONS), default="bsb", help="translation (default: bsb)")
    parser.add_argument("--source", help="local source zip, or a folder of USX files, instead of downloading")
    parser.add_argument("--breaks", help="local engkjvcpb_usfm.zip for KJV paragraph breaks instead of downloading")
    parser.add_argument("-o", "--output", help="output file (default: <version>.epub)")
    args = parser.parse_args(argv)
    version = VERSIONS[args.version]
    if args.breaks and "breaks_url" not in version:
        parser.error("--breaks applies only to --version kjv")
    if not args.source and "url" not in version:
        parser.error(f"--version {args.version} needs --source")
    output = args.output or f"{args.version}.epub"
    try:
        source = load_source(args.source, version.get("url"))
        layout = load_source(args.breaks, version["breaks_url"]) if "breaks_url" in version else None
        books = convert(args.version, source, layout)
        write_atomic(output, build_epub(version, books, load_cover(args.version)))
    except (ConvertError, OSError) as error:
        print(f"error: {error}", file=sys.stderr)
        return 1
    chapters = sum(len(c) for _, c in books)
    verses = sum(len(chapter.verses()) for _, c in books for chapter in c)
    print(f"Wrote {output}: {version['title']}, {len(books)} books, {chapters} chapters, {verses} verses")
    return 0


if __name__ == "__main__":
    sys.exit(main())
