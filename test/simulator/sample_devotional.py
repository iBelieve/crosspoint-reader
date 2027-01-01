#!/usr/bin/env python3
"""Make a devotional EPUB with invented text, for tests and for trying the reader.

    python3 test/simulator/sample_devotional.py 2027.epub

It has an entry for every day of the year that names the file. Each entry shows its date
as a single four-digit word, such as 0131, which the simulator checks look for.
"""

import calendar
import sys
import zipfile
from pathlib import Path

LEAP_YEAR = 2028
STYLE = """h1 { font-size: 1.4em; text-align: center; }
h2 { font-size: 1.1em; font-weight: normal; font-style: italic; text-align: center; margin-bottom: 0.5em; }
h3 { font-size: 1em; text-align: left; margin: 0.5em 0 0 0; }
h4 { font-size: 1em; font-weight: normal; font-style: italic; text-align: center; margin: 0; }
p.source { text-align: right; font-style: italic; }
"""
# Invented, in the markup for a psalm.
PSALM = """<h3>A Song for the Day</h3>
<h4>For the evening. A sample song.</h4>
<p class="poetry"><span class="v"><sup>1</sup>&#160;</span>The lamp is lit beside the open door;<br/>
&#160;&#160;&#160;&#160;&#160;the road is long, and someone may be walking still.<br/>
The fields are quiet, and the work is done;<br/>
&#160;&#160;&#160;&#160;&#160;the house is warm.</p>
<p class="poetry"><span class="v"><sup>2</sup>&#160;</span>Sing, all you hills, and every stream reply;<br/>
&#160;&#160;&#160;&#160;&#160;the morning comes to those who wait for it.</p>
<p class="source">Sample Songbook</p>
"""
THEMES = ["A Lamp by the Door", "The Patient Gardener", "Bread for the Road", "Still Water", "The Open Gate"]
PARAGRAPHS = [
    "This is invented text that stands in for a devotional. The writer set a lamp by the door each evening, so "
    "that anyone who came late would find the path. Nobody asked for the lamp, and few people mentioned it.",
    "A gardener does not pull at the shoots to make them grow. The work is to water, to weed, and to wait. Most "
    "of what matters happens out of sight, and on its own time.",
    "Consider what you carried into this morning. Some of it is yours to carry, and some of it you can set down. "
    "Take a moment to tell the two apart before the day begins.",
    "The road looked longer from the gate than it did from the hill. What seemed like the whole journey turned "
    "out to be the first mile of it, and the company was good.",
    "Give thanks for the ordinary things near you: a cup, a window, a voice in the next room. Ask for what you "
    "need today, and for someone else's need as well.",
]


def all_days(year=LEAP_YEAR):
    return [(month, day) for month in range(1, 13) for day in range(1, calendar.monthrange(year, month)[1] + 1)]


def page(title, body):
    return (
        '<?xml version="1.0" encoding="UTF-8"?>\n<!DOCTYPE html>\n'
        f'<html xmlns="http://www.w3.org/1999/xhtml"><head><title>{title}</title>'
        f'<link rel="stylesheet" type="text/css" href="style.css"/></head>\n<body>\n{body}\n</body></html>\n'
    )


def entry(month, day, label):
    title = f"{calendar.month_name[month]} {day}"
    number = month * 31 + day
    texts = "".join(f"<p>{PARAGRAPHS[(number + i) % len(PARAGRAPHS)]}</p>\n" for i in range(len(PARAGRAPHS)))
    theme = THEMES[number % len(THEMES)]
    return title, page(
        title, f"<h1>{title}</h1>\n<h2>{theme}</h2>\n<h3>Sample entry {month:02d}{day:02d}{label}</h3>\n{PSALM}{texts}"
    )


def make_sample_devotional(path, days=None):
    """A title page, then one entry for each (month, day). Files named for a year show it in every entry."""
    stem = Path(path).stem
    year = int(stem) if stem.isdigit() else LEAP_YEAR
    label = f" of {stem}" if stem.isdigit() else ""
    files = [("title.xhtml", "Sample Devotional", page("Sample Devotional", "<h1>Sample Devotional</h1>"))]
    for month, day in all_days(year) if days is None else days:
        files.append((f"day-{month:02d}-{day:02d}.xhtml", *entry(month, day, label)))
    manifest = '<item id="ncx" href="toc.ncx" media-type="application/x-dtbncx+xml"/>'
    manifest += '<item id="css" href="style.css" media-type="text/css"/>'
    spine = points = ""
    with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED) as epub:
        epub.writestr("mimetype", "application/epub+zip", compress_type=zipfile.ZIP_STORED)
        epub.writestr(
            "META-INF/container.xml",
            '<?xml version="1.0"?><container version="1.0" xmlns="urn:oasis:names:tc:opendocument:xmlns:container">'
            '<rootfiles><rootfile full-path="OEBPS/content.opf" media-type="application/oebps-package+xml"/></rootfiles>'
            "</container>",
        )
        epub.writestr("OEBPS/style.css", STYLE)
        for i, (name, title, text) in enumerate(files):
            epub.writestr(f"OEBPS/{name}", text)
            manifest += f'<item id="f{i}" href="{name}" media-type="application/xhtml+xml"/>'
            spine += f'<itemref idref="f{i}"/>'
            points += (
                f'<navPoint id="n{i}" playOrder="{i + 1}"><navLabel><text>{title}</text></navLabel>'
                f'<content src="{name}"/></navPoint>'
            )
        epub.writestr(
            "OEBPS/toc.ncx",
            '<?xml version="1.0"?><ncx xmlns="http://www.daisy.org/z3986/2005/ncx/" version="2005-1">'
            '<head><meta name="dtb:uid" content="crosspoint-sample-devotional"/></head>'
            f"<docTitle><text>Sample Devotional</text></docTitle><navMap>{points}</navMap></ncx>",
        )
        epub.writestr(
            "OEBPS/content.opf",
            '<?xml version="1.0"?><package version="2.0" xmlns="http://www.idpf.org/2007/opf" unique-identifier="id">'
            '<metadata xmlns:dc="http://purl.org/dc/elements/1.1/"><dc:title>Sample Devotional</dc:title>'
            '<dc:language>en</dc:language><dc:identifier id="id">crosspoint-sample-devotional</dc:identifier></metadata>'
            f'<manifest>{manifest}</manifest><spine toc="ncx">{spine}</spine></package>',
        )


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    make_sample_devotional(sys.argv[1])
