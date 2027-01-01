#!/usr/bin/env python3
"""Build a Bible EPUB for the CrossPoint Bible reader.

    python3 scripts/build_bible.py                  # bsb.epub
    python3 scripts/build_bible.py --version kjv    # kjv.epub

  bsb  Berean Standard Bible, from the official USX download.
  kjv  King James Version: eBible.org's eng-kjv text (66 books) with the
       paragraph, stanza and poetry line breaks of the 1873 Cambridge
       Paragraph Bible (engkjvcpb).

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

# A later EHV build uses the EPUB title "EHV Bible" and the creator "Evangelical Heritage Version".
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
}

# Sizes and styles follow the BSB's own PDF. The Bible reader always applies this
# stylesheet, so heading tags can say what a heading is instead of how big it is.
STYLESHEET = """\
h1 { font-size: 1.5em; font-weight: normal; text-align: center; margin: 0 0 0.8em 0; }
span.range { font-size: 0.8em; font-style: italic; }
h2 { font-size: 1.2em; text-align: center; margin: 0.25em 0 0.6em 0; }
h2.psalm { margin: 0.25em 0 0 0; }
h3 { font-size: 1em; text-align: left; margin: 0.5em 0 0.6em 0; }
h3.psalm { font-style: italic; text-align: center; margin: 0 0 0.6em 0; }
h4 { font-size: 1em; font-style: italic; font-weight: normal; text-align: left; margin: 0.25em 0 0.6em 0; }
h4.letter { font-style: normal; font-weight: bold; text-align: center; margin: 0.5em 0 0.6em 0; }
p.psalm-title { font-style: italic; text-align: center; margin: 0; }
p.note { font-style: italic; text-align: center; margin: 0; }
p.center { text-align: center; margin: 0; }
"""

HEBREW = re.compile("[\u0590-\u05ff]")


class ConvertError(Exception):
    pass


# --- Output model -----------------------------------------------------------
# A run is a list of items: an int is a verse number, (text, italic) is text.
# A block is (kind, lines), where kind is a key of BLOCK_TAGS and each line is
# (indented, run).

# kind -> (tag, class). The chapter heading, written by Chapter.html, is the h2.
BLOCK_TAGS = {
    "division": ("h1", None),  # BOOK I of the Psalter, then the Psalms in it
    "section": ("h3", None),
    "psalm-section": ("h3", "psalm"),
    "subsection": ("h4", None),
    "letter": ("h4", "letter"),  # Psalm 119
    "p": ("p", None),
    "list": ("p", None),
    "center": ("p", "center"),
    "note": ("p", "note"),
    # The firmware finds poetry by this exact markup.
    "poetry": ("p", "poetry"),
    "psalm-title": ("p", "psalm-title"),
}
ITALIC_KINDS = {"note", "psalm-title"}


def plain(run):
    return "".join(item[0] for item in run if not isinstance(item, int))


def normalize(run):
    """Collapse whitespace, trim the ends, and put one space before each inner verse number."""
    out = []
    space = False
    for item in run:
        if isinstance(item, int):
            if out:
                out.append((" ", False))
            out.append(item)
            space = False
            continue
        text, italic = item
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
            if previous[1] == italic:
                out[-1] = (previous[0] + " " + text, italic)
                space = trailing
                continue
            out.append((" ", False))
        if out and not isinstance(out[-1], int) and out[-1][1] == italic:
            out[-1] = (out[-1][0] + text, italic)
        else:
            out.append((text, italic))
        space = trailing
    return out


def render_run(run, all_italic=False):
    parts = []
    if all_italic:
        run = [item if isinstance(item, int) else (item[0], True) for item in run]
    for item in normalize(run):
        if isinstance(item, int):
            # The firmware finds and hides verse numbers by this exact markup.
            parts.append(f'<span class="v"><sup>{item}</sup>&#160;</span>')
        else:
            text, italic = item
            text = escape(text)
            parts.append(f"<i>{text}</i>" if italic else text)
    return "".join(parts)


class Chapter:
    def __init__(self):
        self.blocks = []
        self.open_lines = False

    def add(self, kind, run):
        self.open_lines = False
        if normalize(run):
            self.blocks.append((kind, [(False, list(run))]))

    def add_line(self, run, indented=False, kind="poetry"):
        """Append a poetry or list line to the open run of lines."""
        if not normalize(run):
            return
        if not self.open_lines:
            self.blocks.append((kind, []))
            self.open_lines = True
        elif kind == "list":
            # The BSB mixes a few poetry-styled lines into lists; keep the list whole.
            self.blocks[-1] = ("list", self.blocks[-1][1])
        self.blocks[-1][1].append((indented, list(run)))

    def add_range(self, run):
        """Add the Psalms of a division as the second line of its heading."""
        if normalize(run):
            self.blocks[-1][1].append((False, list(run)))

    def end_lines(self):
        self.open_lines = False

    def runs(self):
        return [run for _, lines in self.blocks for _, run in lines]

    def verses(self):
        return [item for run in self.runs() for item in run if isinstance(item, int)]

    def html(self, heading=None):
        # A Psalm's number and title read as one heading, with no space between them.
        titled = next((kind for kind, _ in self.blocks if kind != "division"), None) == "psalm-section"
        name = "chapter psalm" if titled else "chapter"
        chapter = f'<h2 class="{name}">{escape(heading)}</h2>' if heading else None
        out = []
        for kind, lines in self.blocks:
            tag, name = BLOCK_TAGS[kind]
            if chapter and kind != "division":
                out.append(chapter)
                chapter = None
            rendered = [(INDENT if indented else "") + render_run(run, kind in ITALIC_KINDS) for indented, run in lines]
            if kind == "division":
                # One heading, so that no paragraph spacing comes between its lines.
                rendered = [f"<b>{rendered[0]}</b>", *(f'<span class="range">{line}</span>' for line in rendered[1:])]
            body = "<br/>\n".join(rendered)
            start = f'{tag} class="{name}"' if name else tag
            out.append(f"<{start}>{body}</{tag}>")
        return "\n".join(out)


def number(value, what):
    if value is None or not re.fullmatch(r"[0-9]+", value):
        raise ConvertError(f"unsupported {what} number: {value!r}")
    return int(value)


def strip_hebrew(text):
    return HEBREW.sub("", text)


# --- BSB (USX) --------------------------------------------------------------

USX_SKIPPED = {"h", "toc1", "toc2", "toc3", "mt1", "r"}
USX_BLOCKS = {
    "p": "p",
    "lf": "p",
    "pc": "center",
    "d": "note",
    "ms": "division",
    "s1": "section",
    "s2": "subsection",
    "qa": "letter",
}
USX_LINES = {"q1": False, "q2": True, "qr": True, "li1": False, "li2": True}
USX_CHARS = {"add", "wj"}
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


def usx_run(element, where, run):
    if element.text:
        run.append((element.text, False))
    for child in element:
        style = child.get("style")
        if child.tag == "verse":
            if child.get("number") is not None:
                run.append(number(child.get("number"), f"{where} verse"))
        elif child.tag == "note" and style == "f":
            run.append((NOTE_GAP, False))
        elif child.tag == "char" and style in USX_CHARS:
            usx_run(child, where, run)
        else:
            raise ConvertError(f"{where}: unknown USX element <{child.tag} style={style!r}>")
        if child.tail:
            run.append((child.tail, False))
    return run


def parse_usx(data, code):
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
            raise ConvertError(f"{code}: <para style={style!r}> before the first chapter")
        chapter = chapters[-1]
        if style == "b":
            chapter.end_lines()
            continue
        run = []
        pending = ""
        for item in [*usx_run(element, where, []), None]:
            if item is None or isinstance(item, int):
                text = tidy_bsb(pending)
                if style == "qa":
                    text = strip_hebrew(text)
                run.append((text, False))
                pending = ""
                if item is not None:
                    run.append(item)
            else:
                pending += item[0]
        if style in USX_LINES:
            chapter.add_line(run, USX_LINES[style], "list" if style.startswith("li") else "poetry")
        elif style == "d" and any(isinstance(i, int) for i in run):
            # The BSB also styles Zechariah 12:1 as "d", but prints it as an ordinary verse.
            chapter.add("psalm-title" if code == "PSA" else "p", run)
        elif style == "d" and chapter.blocks and chapter.blocks[-1][0] == "division":
            chapter.add_range(run)
        elif style == "s1" and code == "PSA":
            chapter.add("psalm-section", run)
        else:
            chapter.add(USX_BLOCKS[style], run)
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
    """Yield (marker, None) for structure and (None, (text, italic)) for text."""
    text = re.sub(r"\\f\s.*?\\f\*", "", text, flags=re.S)
    stack = []
    pos = 0

    def emit(chunk):
        if "w" in stack:
            chunk = chunk.split("|", 1)[0]
        chunk = chunk.replace("¶", " ")
        return (None, (chunk, "add" in stack)) if chunk else None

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
            verse.append((" ", False))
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
    for text, italic in run:
        for match in re.finditer(r"\S+|\s+", text):
            piece = match.group(0)
            if piece[0].isspace():
                if word:
                    out.append((start, word))
                    word = []
            else:
                if not word:
                    start = offset + match.start()
                word.append((piece, italic))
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
            run.append((" ", False))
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


USX_NAME = r"([0-9A-Z]{3})\.usx"
USFM_NAME = r"\d+-([0-9A-Z]{3})[^/]*\.u?sfm"


def convert(name, source, layout=None):
    if name == "bsb":
        files = read_books(source, USX_NAME)
        books = [(book, parse_usx(files[book[1]], book[1])) for book in BOOKS]
    else:
        files = read_books(source, USFM_NAME)
        layouts = read_books(layout, USFM_NAME)
        books = [(book, convert_kjv_book(book[1], files[book[1]], layouts[book[1]], warn)) for book in BOOKS]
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
    parser.add_argument("--source", help="local source zip (bsb_usx.zip or eng-kjv_usfm.zip) instead of downloading")
    parser.add_argument("--breaks", help="local engkjvcpb_usfm.zip for KJV paragraph breaks instead of downloading")
    parser.add_argument("-o", "--output", help="output file (default: <version>.epub)")
    args = parser.parse_args(argv)
    version = VERSIONS[args.version]
    if args.breaks and "breaks_url" not in version:
        parser.error("--breaks applies only to --version kjv")
    output = args.output or f"{args.version}.epub"
    try:
        source = load_source(args.source, version["url"])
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
