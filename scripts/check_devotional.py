#!/usr/bin/env python3
"""Check that an EPUB works as the daily devotional (docs/devotional-format.md).

    python3 scripts/check_devotional.py 2027.epub

Prints every problem it finds. Errors make the exit status 1: an entry would be
missing, empty, or unreadable. Warnings are worth a look but do not.
"""

import argparse
import calendar
import html.entities
import posixpath
import re
import sys
import xml.etree.ElementTree as ET
import zipfile
from pathlib import Path
from urllib.parse import unquote, urlsplit

DAY_FILE = re.compile(r"day-(\d\d)-(\d\d)\.[^/]+")
NEAR_MISS = re.compile(r"day\D?\d", re.IGNORECASE)
LEAP_YEAR = 2028
LEAP_DAY = (2, 29)
ALL_DAYS = [(m, d) for m in range(1, 13) for d in range(1, calendar.monthrange(LEAP_YEAR, m)[1] + 1)]
# Encryption entries with these algorithms only hide fonts from copying.
FONT_ALGORITHMS = {"http://www.idpf.org/2008/embedding", "http://ns.adobe.com/pdf/enc#RC"}
XML_ENTITIES = {"amp", "lt", "gt", "quot", "apos"}
MAX_LISTED = 8


def parse_xml(data):
    """Parses XML or XHTML, with HTML's named entities, as the reader does."""
    text = data.decode("utf-8-sig")

    def replace(match):
        name = match.group(1)
        code = None if name in XML_ENTITIES else html.entities.name2codepoint.get(name)
        return match.group(0) if code is None else f"&#{code};"

    return ET.fromstring(re.sub(r"&(\w+);", replace, text).encode("utf-8"))


def local(element):
    return element.tag.rsplit("}", 1)[-1] if isinstance(element.tag, str) else ""


def find_all(root, name):
    return [element for element in root.iter() if local(element) == name]


def date(day):
    return f"{calendar.month_name[day[0]]} {day[1]}"


def listed(names):
    names = list(names)
    more = f" and {len(names) - MAX_LISTED} more" if len(names) > MAX_LISTED else ""
    return ", ".join(names[:MAX_LISTED]) + more


class Checker:
    def __init__(self, epub):
        self.epub = epub
        self.names = set(epub.namelist())
        self.errors = []
        self.warnings = []
        self.days = {}  # (month, day) -> path in the zip

    def read_xml(self, name, what):
        if name not in self.names:
            self.errors.append(f"{what} is missing: {name}")
            return None
        try:
            return parse_xml(self.epub.read(name))
        except (ET.ParseError, UnicodeDecodeError) as error:
            self.errors.append(f"{name} is not valid XML: {error}")
            return None

    def run(self):
        damaged = self.epub.testzip()
        if damaged:
            self.errors.append(f"{damaged} is damaged in the zip file")
            return
        if "mimetype" not in self.names or self.epub.read("mimetype").strip() != b"application/epub+zip":
            self.warnings.append("the mimetype file is missing or wrong")
        self.check_encryption()
        container = self.read_xml("META-INF/container.xml", "the container file")
        if container is None:
            return
        roots = [r.get("full-path") for r in find_all(container, "rootfile") if r.get("full-path")]
        if not roots:
            self.errors.append("META-INF/container.xml names no package file")
            return
        package = self.read_xml(roots[0], "the package file")
        if package is not None:
            self.check_package(package, posixpath.dirname(roots[0]))

    def check_encryption(self):
        if "META-INF/encryption.xml" not in self.names:
            return
        root = self.read_xml("META-INF/encryption.xml", "the encryption file")
        if root is None:
            return
        for data in find_all(root, "EncryptedData"):
            methods = {m.get("Algorithm") for m in data if local(m) == "EncryptionMethod"}
            if not methods <= FONT_ALGORITHMS:
                self.errors.append("the EPUB is copy protected (META-INF/encryption.xml)")
                return

    def check_package(self, package, folder):
        def resolve(href, base=folder):
            return posixpath.normpath(posixpath.join(base, unquote(urlsplit(href).path)))

        manifest = {i.get("id"): i for i in find_all(package, "item") if i.get("id") and i.get("href")}
        order = []
        between = []
        for ref in find_all(package, "itemref"):
            item = manifest.get(ref.get("idref"))
            if item is None:
                self.errors.append(f"the spine names an item that is not in the manifest: {ref.get('idref')}")
                continue
            path = resolve(item.get("href"))
            match = DAY_FILE.fullmatch(posixpath.basename(path))
            day = (int(match.group(1)), int(match.group(2))) if match else None
            if day in ALL_DAYS:
                if day in self.days:
                    self.errors.append(f"{date(day)} has two entries; the reader uses the first one")
                    continue
                self.days[day] = path
                order.append(day)
            elif NEAR_MISS.match(posixpath.basename(path)):
                self.errors.append(f"{path} is not named like day-01-31.xhtml")
            elif order:
                between.append((len(order), path))

        if not self.days:
            self.errors.append("no entries: name each day's file like day-01-31.xhtml")
            return
        missing = [day for day in ALL_DAYS if day not in self.days and day != LEAP_DAY]
        if missing:
            self.errors.append(f"{len(missing)} days have no entry: {listed(map(date, missing))}")
        for before, after in zip(order, order[1:]):
            if after < before:
                self.errors.append(f"out of order: {date(after)} comes after {date(before)}")
        between = [path for count, path in between if count < len(order)]
        if between:
            self.warnings.append(
                f"files between two days read as part of the day before them, which then opens without them: {listed(between)}"
            )
        for day, path in self.days.items():
            self.check_entry(day, path)
        self.check_contents(manifest, resolve)
        cover = any("cover-image" in (i.get("properties") or "").split() for i in manifest.values())
        if not cover and not any(m.get("name") == "cover" for m in find_all(package, "meta")):
            self.warnings.append("no cover image: the cover sleep screens will have nothing to show")

    def check_entry(self, day, path):
        root = self.read_xml(path, f"the file for {date(day)}")
        if root is None:
            return
        bodies = find_all(root, "body")
        has_image = bodies and any(local(e) in ("img", "image") for e in bodies[0].iter())
        if not bodies or not ("".join(bodies[0].itertext()).strip() or has_image):
            self.errors.append(f"the entry for {date(day)} is empty: {path}")

    def check_contents(self, manifest, resolve):
        """The title in the status bar comes from the table of contents."""
        linked = set()
        for item in manifest.values():
            ncx = item.get("media-type") == "application/x-dtbncx+xml"
            if not ncx and "nav" not in (item.get("properties") or "").split():
                continue
            path = resolve(item.get("href"))
            root = self.read_xml(path, "the table of contents")
            if root is None:
                continue
            tag, attribute = ("content", "src") if ncx else ("a", "href")
            base = posixpath.dirname(path)
            linked |= {resolve(e.get(attribute), base) for e in find_all(root, tag) if e.get(attribute)}
        unlisted = [date(day) for day, path in self.days.items() if path not in linked]
        if unlisted:
            self.warnings.append(f"{len(unlisted)} days are not in the table of contents: {listed(unlisted)}")


def check(path):
    """Returns (days found, errors, warnings)."""
    try:
        with zipfile.ZipFile(path) as epub:
            checker = Checker(epub)
            checker.run()
    except (OSError, zipfile.BadZipFile, RuntimeError) as error:
        return {}, [f"cannot read the file: {error}"], []
    return checker.days, checker.errors, checker.warnings


def check_name(name, days):
    """Warnings about the file name, which gives the year."""
    match = re.fullmatch(r"([1-9]\d{3})\.epub", name, re.IGNORECASE)
    if not match:
        return ["name the file for its year, like 2027.epub, and copy it to /Devotionals on the SD card"]
    year = int(match.group(1))
    if calendar.isleap(year) and days and LEAP_DAY not in days:
        return [f"{year} is a leap year, but February 29 has no entry"]
    if not calendar.isleap(year) and LEAP_DAY in days:
        return [f"{year} has no February 29, so the calendar leaves that entry out"]
    return []


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("epub", type=Path)
    args = parser.parse_args()
    days, errors, warnings = check(args.epub)
    warnings += check_name(args.epub.name, days)
    for message in errors:
        print(f"error: {message}")
    for message in warnings:
        print(f"warning: {message}")
    leap = "has" if LEAP_DAY in days else "does not have"
    print(f"{args.epub}: {len(days)} days, {leap} February 29, {len(errors)} errors, {len(warnings)} warnings")
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())
