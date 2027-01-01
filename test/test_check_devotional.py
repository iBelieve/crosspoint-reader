"""Tests for scripts/check_devotional.py, using the sample devotional."""

import sys
import tempfile
import unittest
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT / "scripts"), str(ROOT / "test" / "simulator")]

from check_devotional import check, check_name  # noqa: E402
from sample_devotional import all_days, make_sample_devotional  # noqa: E402


class CheckDevotional(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.path = Path(temp.name) / "devotional.epub"

    def make(self, days=None, edit=None):
        """Makes the sample, with `edit(name, text)` applied to every file."""
        make_sample_devotional(self.path, days)
        if edit:
            with zipfile.ZipFile(self.path) as epub:
                files = [(name, epub.read(name).decode()) for name in epub.namelist()]
            with zipfile.ZipFile(self.path, "w") as epub:
                for name, text in files:
                    epub.writestr(name, edit(name, text))
        return check(self.path)

    def assert_error(self, result, *parts):
        self.assertTrue(any(all(p in e for p in parts) for e in result[1]), f"{parts} not in {result[1]}")

    def test_accepts_the_sample(self):
        days, errors, warnings = self.make()
        self.assertEqual((len(days), errors), (366, []))
        self.assertEqual(len(warnings), 1)
        self.assertIn("no cover image", warnings[0])

    def test_february_29_is_optional(self):
        days, errors, _ = self.make(all_days(2027))
        self.assertEqual((len(days), errors), (365, []))

    def test_missing_days(self):
        self.assert_error(self.make(all_days()[:-2]), "2 days have no entry", "December 30, December 31")

    def test_days_out_of_order(self):
        days = all_days()
        days[0], days[1] = days[1], days[0]
        self.assert_error(self.make(days), "January 1 comes after January 2")

    def test_misnamed_file(self):
        result = self.make(edit=lambda _, text: text.replace("day-01-05.xhtml", "day-1-5.xhtml"))
        self.assert_error(result, "day-1-5.xhtml is not named like")
        self.assert_error(result, "1 days have no entry: January 5")

    def test_file_missing_from_the_zip(self):
        result = self.make(edit=lambda _, text: text.replace("day-01-05.xhtml", "day-01-06.xhtml"))
        self.assert_error(result, "January 6 has two entries")
        result = self.make(edit=lambda _, text: text.replace('href="day-01-05', 'href="gone/day-01-05'))
        self.assert_error(result, "the file for January 5 is missing")

    def test_bad_and_empty_entries(self):
        def edit(name, text):
            if name.endswith("day-02-01.xhtml"):
                return text.replace("</h1>", "")
            if name.endswith("day-02-02.xhtml"):
                return "<html><body><p> </p></body></html>"
            return text.replace("<h1>", "<h1>&nbsp;&mdash;")

        result = self.make(edit=edit)
        self.assert_error(result, "day-02-01.xhtml is not valid XML")
        self.assert_error(result, "February 2 is empty")
        self.assertEqual(len(result[1]), 2)

    def test_contents_and_files_between_days(self):
        def edit(name, text):
            if name.endswith("toc.ncx"):
                return text.replace('src="day-03-03.xhtml"', 'src="title.xhtml"')
            if name.endswith("content.opf"):
                return text.replace('<itemref idref="f9"/>', '<itemref idref="f9"/><itemref idref="f0"/>')
            return text

        _, errors, warnings = self.make(edit=edit)
        self.assertEqual(errors, [])
        self.assertTrue(any("not in the table of contents: March 3" in w for w in warnings), warnings)
        self.assertTrue(any("title.xhtml" in w for w in warnings), warnings)

    def test_copy_protection(self):
        make_sample_devotional(self.path)
        with zipfile.ZipFile(self.path, "a") as epub:
            epub.writestr(
                "META-INF/encryption.xml",
                '<encryption xmlns:e="http://www.w3.org/2001/04/xmlenc#"><e:EncryptedData>'
                '<e:EncryptionMethod Algorithm="http://www.w3.org/2001/04/xmlenc#aes128-cbc"/>'
                "</e:EncryptedData></encryption>",
            )
        self.assert_error(check(self.path), "copy protected")

    def test_not_an_epub(self):
        self.path.write_bytes(b"not a zip")
        self.assert_error(check(self.path), "cannot read the file")


class CheckName(unittest.TestCase):
    def test_year_and_leap_day(self):
        common, leap = all_days(2027), all_days(2028)
        self.assertEqual(check_name("2027.epub", common), [])
        self.assertEqual(check_name("2028.EPUB", leap), [])
        self.assertIn("no February 29", check_name("2027.epub", leap)[0])
        self.assertIn("leap year", check_name("2028.epub", common)[0])
        self.assertIn("name the file", check_name("devotional.epub", common)[0])


if __name__ == "__main__":
    unittest.main()
