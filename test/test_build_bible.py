"""Tests for scripts/build_bible.py, using small synthetic sources."""

import contextlib
import http.client
import importlib.util
import io
import struct
import tempfile
import unittest
import xml.etree.ElementTree as ET
import zipfile
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
SPEC = importlib.util.spec_from_file_location("build_bible", ROOT / "scripts" / "build_bible.py")
bb = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(bb)

OPF = {"o": "http://www.idpf.org/2007/opf", "dc": "http://purl.org/dc/elements/1.1/"}
XHTML = {"x": "http://www.w3.org/1999/xhtml"}


def v(n):
    return f'<span class="v"><sup>{n}</sup>&#160;</span>'


def usx(code, body):
    return f'<?xml version="1.0"?><usx version="3.0"><book code="{code}" style="id">x</book>{body}</usx>'.encode()


def chapter(n):
    return f'<chapter number="{n}" style="c"/>'


def verse(n):
    return f'<verse number="{n}" style="v"/>'


def para(style, body):
    return f'<para style="{style}">{body}</para>'


DIVISION = '<h1>BOOK I</h1>\n<p class="range"><i>Psalms 1–2</i></p>\n'
INDENT = "&#160;" * 5
POETRY = '<p class="poetry">'
INSET_POETRY = '<p class="poetry" style="margin-left: 1.5em">'
PSALM_TITLE = '<p class="psalm-title">'
LETTER = '<h4 class="letter">'
NOTE = '<note style="f" caller="+"><char style="fr">1:1</char><char style="ft">FOOTNOTE</char></note>'

PSA_USX = usx(
    "PSA",
    para("h", "Psalm")
    + para("mt1", "Psalms")
    + chapter(1)
    + para("ms", "BOOK I")
    + para("d", "Psalms 1–2")
    + para("s1", "A Sample Heading")
    + para("r", '(<ref loc="GEN 1:1">Genesis 1:1</ref>)')
    + para("d", verse(1) + "A song of testing.")
    + para("q1", "First line of the song,")
    + para("q2", "second line &amp; more;")
    + para("q1", verse(2) + "Third line,")
    + para("q2", verse(3) + "indented verse.")
    + '<para style="b"/>'
    + para("q1", verse(4) + "New stanza.")
    + '<chapter eid="PSA 1"/>'
    + chapter(2)
    + para("qa", "א")
    + para("qa", "ALEPH")
    + para("q1", verse(1) + "Another song."),
)
JHN_USX = usx(
    "JHN",
    chapter(1)
    + para("s2", "Opening")
    + para("p", f' {verse(1)}In the <char style="add">very</char> start{NOTE} was text. <verse eid="JHN 1:1"/>')
    + para("p", f'{verse(2)}He said, <char style="wj">“Go <char style="add">now</char>.”</char>{verse(3)}And went')
    + para("p", "onward.")
    + para("li1", verse(4) + "one item")
    + para("li2", "sub item")
    + para("lf", verse(5) + "Total: two ."),
)


def usfm(code, body):
    return f"\\id {code} Sample\n\\h Sample\n\\mt1 SAMPLE\n{body}"


KJV_TEXT = usfm(
    "ACT",
    "\\c 1\n\\p\n"
    '\\v 1 ¶ \\w And|strong="G1161"\\w* the reader was \\add well\\add* pleased. Then came \\nd \\+w LORD|strong="H3068"\\+w*\\nd*.'
    "\\f + \\fr 1.1 \\ft FOOTNOTE\\f*\n"
    '\\v 2 \\wj He said, \\+add  \\+w go|strong="G1"\\+w* now\\+add* home.\\wj*\n',
)
KJV_LAYOUT = usfm(
    "ACT",
    "\\c 1\n\\m\n\\v 1 And the reader was well pleased.\n\\p Then came \\sc Lord\\sc*.\n"
    "\\v 2 He said,\n\\q1 Go now\n\\q1 Home.\n",
)


def zipped(files):
    buffer = io.BytesIO()
    with zipfile.ZipFile(buffer, "w") as archive:
        for name, data in files.items():
            archive.writestr(name, data)
    return buffer.getvalue()


def table(*codes):
    return [book for book in bb.BOOKS if book[1] in codes]


def bsb_fixture():
    """A three-chapter EPUB built by the converter from synthetic text."""
    books = table("PSA", "JHN")
    with mock.patch.multiple(bb, BOOKS=books, CHAPTER_COUNT=3), mock.patch.dict(bb.VERSIONS["bsb"], verses=10):
        converted = bb.convert("bsb", zipped({"JHN.usx": JHN_USX, "PSA.usx": PSA_USX}))
    return bb.build_epub(bb.VERSIONS["bsb"], converted, bb.load_cover("bsb"))


def kjv_fixture():
    with mock.patch.multiple(bb, BOOKS=table("ACT"), CHAPTER_COUNT=1), mock.patch.dict(bb.VERSIONS["kjv"], verses=2):
        converted = bb.convert(
            "kjv",
            zipped({"74-ACTeng-kjv.usfm": KJV_TEXT, "41-TOBeng-kjv.usfm": "\\id TOB\n\\c 1\n\\unknown x"}),
            zipped({"74-ACTengkjvcpb.usfm": KJV_LAYOUT}),
        )
    return bb.build_epub(bb.VERSIONS["kjv"], converted, bb.load_cover("kjv"))


def read(epub, name):
    with zipfile.ZipFile(io.BytesIO(epub)) as archive:
        return archive.read(name).decode()


class BsbTest(unittest.TestCase):
    def setUp(self):
        self.psa = bb.parse_usx(PSA_USX, "PSA")
        self.jhn = bb.parse_usx(JHN_USX, "JHN")[0].html()

    def test_poetry(self):
        self.assertEqual(
            self.psa[0].html(),
            f'{DIVISION}<h3 class="psalm">A Sample Heading</h3>\n'
            f"{PSALM_TITLE}{v(1)}<i>A song of testing.</i></p>\n"
            f"{POETRY}First line of the song,<br/>\n{INDENT}second line &amp; more;<br/>\n"
            f"{v(2)}Third line,<br/>\n{INDENT}{v(3)}indented verse.</p>\n"
            f"{POETRY}{v(4)}New stanza.</p>",
        )

    def test_hebrew_dropped(self):
        self.assertEqual(self.psa[1].html(), f"{LETTER}ALEPH</h4>\n{POETRY}{v(1)}Another song.</p>")

    def test_prose_and_lists(self):
        self.assertEqual(
            self.jhn,
            "<h4>Opening</h4>\n"
            f"<p>{v(1)}In the very start was text.</p>\n"
            f"<p>{v(2)}He said, “Go now.” {v(3)}And went</p>\n"
            "<p>onward.</p>\n"
            f'<p class="list">{v(4)}one item<br/>\n{INDENT}sub item</p>\n'
            f"<p>{v(5)}Total: two.</p>",
        )

    def test_poetry_marked_apart_from_prose(self):
        body = (
            para("p", verse(1) + "He sang:") + para("q1", "One line,") + para("qr", "Selah") + para("p", "Then left.")
        )
        html = bb.parse_usx(usx("GEN", chapter(1) + body), "GEN")[0].html()
        self.assertEqual(
            html, f"<p>{v(1)}He sang:</p>\n{INSET_POETRY}One line,<br/>\n{INDENT}Selah</p>\n<p>Then left.</p>"
        )

    def test_poetry_is_set_in_only_where_most_of_the_chapter_is_prose(self):
        prose = para("p", verse(1) + "x" * 30)
        for lines, set_in in ((2, True), (3, False), (4, False)):
            # A heading counts as neither prose nor poetry.
            body = para("s1", "h" * 50) + prose + para("q1", "y" * 10) * lines
            html = bb.parse_usx(usx("GEN", chapter(1) + body), "GEN")[0].html()
            self.assertEqual(INSET_POETRY in html, set_in, lines)

    def test_list_with_poetry_lines_is_a_list(self):
        for first, second in (("li1", "qr"), ("q1", "li1")):
            body = para(first, verse(1) + "Item.") + para(second, "Amen.") + '<para style="b"/>' + para("q1", "Song.")
            html = bb.parse_usx(usx("GEN", chapter(1) + body), "GEN")[0].html()
            self.assertTrue(html.startswith(f'<p class="list">{v(1)}Item.<br/>\n'), html)
            self.assertTrue(html.endswith(f"Amen.</p>\n{INSET_POETRY}Song.</p>"), html)

    def test_kinds_of_title(self):
        def html(code, body):
            return bb.parse_usx(usx(code, chapter(1) + body), code)[0].html()

        # The BSB marks these "d" too: the one verse is ordinary text, the other a closing note.
        self.assertEqual(html("ZEC", para("d", verse(1) + "The burden.")), f"<p>{v(1)}The burden.</p>")
        self.assertEqual(html("HAB", para("d", "With strings.")), '<p class="note"><i>With strings.</i></p>')
        self.assertEqual(html("JHN", para("s1", "One") + para("s2", "Two")), "<h3>One</h3>\n<h4>Two</h4>")
        self.assertEqual(html("ACT", para("pc", "TO A GOD")), '<p class="center">TO A GOD</p>')

    def test_ellipsis_kept(self):
        self.assertEqual(bb.tidy_bsb("numbered . . . 40"), "numbered . . . 40")
        self.assertEqual(bb.tidy_bsb("said, ‘ I go"), "said, ‘I go")

    def test_spacing_repairs(self):
        body = para("p", f"{verse(1)}web.{NOTE}Then said,{NOTE}“Go{NOTE}.” sons:This — evenif so")
        html = bb.parse_usx(usx("GEN", chapter(1) + body), "GEN")[0].html()
        self.assertEqual(html, f"<p>{v(1)}web. Then said, “Go.” sons: This—even if so</p>")

    def test_unknown_markup_fails(self):
        for body in (para("zz", "x"), para("p", '<char style="zz">x</char>'), "<table/>"):
            with self.assertRaises(bb.ConvertError):
                bb.parse_usx(usx("GEN", chapter(1) + body), "GEN")

    def test_bad_structure_fails(self):
        for data in (usx("GEN", chapter(2)), usx("EXO", chapter(1)), usx("GEN", para("p", "x")), b"<usx"):
            with self.assertRaises(bb.ConvertError):
                bb.parse_usx(data, "GEN")

    def test_counts_checked(self):
        with mock.patch.object(bb, "BOOKS", table("PSA")), self.assertRaisesRegex(bb.ConvertError, "expected"):
            bb.convert("bsb", zipped({"PSA.usx": PSA_USX}))
        with self.assertRaisesRegex(bb.ConvertError, "missing books"):
            bb.convert("bsb", zipped({"PSA.usx": PSA_USX}))


class EhvTest(unittest.TestCase):
    """Markup that only the EHV uses, with made-up text: the EHV is copyrighted and this repository is public."""

    def html(self, body, code="GEN", front=""):
        chapters = bb.parse_usx(usx(code, front + chapter(1) + body), code, tidy=False)
        return chapters[0].html("Heading 1").removeprefix('<h2 class="chapter">Heading 1</h2>\n')

    def test_paragraphs(self):
        body = "".join(para(s, s) for s in ("m", "nb", "pi", "pi2", "pi3", "mi", "sp"))
        self.assertEqual(
            self.html(body),
            '<p>m</p>\n<p>nb</p>\n<p class="inset">pi</p>\n<p class="inset2">pi2</p>\n<p class="inset3">pi3</p>\n'
            '<p class="inset">mi</p>\n<h4>sp</h4>',
        )

    def test_line_levels(self):
        body = "".join(para(s, s) for s in ("q", "q1", "q2", "q3")) + '<para style="b"/>'
        body += "".join(para(s, s) for s in ("li", "li2", "li3"))
        self.assertEqual(
            self.html(body),
            f"{INSET_POETRY}q<br/>\nq1<br/>\n{INDENT}q2<br/>\n{INDENT * 2}q3</p>\n"
            f'<p class="list">li<br/>\n{INDENT}li2<br/>\n{INDENT * 2}li3</p>',
        )

    def test_lines_under_an_inset_paragraph(self):
        body = para("mi", "Call.") + para("li2", "Answer.") + para("mi", "Next.") + para("q", "Song.")
        self.assertEqual(
            self.html(body),
            f'<p class="inset list">Call.<br/>\n{INDENT}Answer.</p>\n<p class="inset">Next.</p>\n{INSET_POETRY}Song.</p>',
        )

    def test_centered_lines_stay_together(self):
        body = para("q1", "Song.") + para("qc", "Amen") + para("qc", "and Amen.") + para("q1", "More.")
        self.assertEqual(
            self.html(body),
            f'{POETRY}Song.</p>\n<p class="center">Amen<br/>\nand Amen.</p>\n{POETRY}More.</p>',
        )

    def test_characters(self):
        def char(style, text):
            return f'<char style="{style}">{text}</char>'

        body = para("p", f"the {char('nd', 'Lord')}’s {char('tl', 'word')} {char('qs', 'Pause')} 2{char('ord', 'nd')}")
        lord = '<span class="sc">Lord</span>'
        self.assertEqual(self.html(body), f"<p>the {lord}’s <i>word Pause</i> 2<sup>nd</sup></p>")
        # A foreign word stands out in roman type where the text around it is italic.
        self.assertEqual(
            self.html(para("d", f"A {char('tl', 'word')} by"), "PSA"),
            f'{PSALM_TITLE}<i>A</i> <span class="roman">word</span> <i>by</i></p>',
        )

    def test_notes_and_parallel_passages_left_out(self):
        cross = '<note style="x" caller="-"><char style="xo">1:1</char><char style="xt">REF</char></note>'
        body = para("s1", f"Title{NOTE}") + para("r", '(<ref loc="GEN 2">Genesis 2</ref>)')
        body += para("p", f"{verse(1)}One{NOTE}, two.{cross}")
        self.assertEqual(self.html(body), f"<h3>Title</h3>\n<p>{v(1)}One, two.</p>")

    def test_characters_the_fonts_lack(self):
        self.assertEqual(self.html(para("p", "˻One.˼ ⸤Two.⸥ ")), "<p>One. Two.</p>")
        with self.assertRaisesRegex(bb.ConvertError, "U\\+2E22"):
            self.html(para("p", "⸢One"))

    def test_book_title_and_introduction_left_out(self):
        front = para("mt2", "The Gospel According to") + para("mt1", "Mark")
        front += para("ip", 'Called <char style="bk">Mark</char>.') + '<para style="ie"/>'
        self.assertEqual(self.html(para("p", "Text."), "MRK", front), "<p>Text.</p>")

    def test_psalm(self):
        body = para("ms1", "BOOK I: PSALMS 1-41") + para("s1", "Title") + para("d", "By David.")
        body += para("s2", "Part") + para("q1", verse(1) + "Line.") + para("s1", "Later")
        self.assertEqual(
            self.html(body, "PSA", para("cl", "Psalm")),
            '<h1>BOOK I</h1>\n<p class="range"><i>Psalms 1–41</i></p>\n<h2 class="chapter psalm">Heading 1</h2>\n'
            f'<h3 class="psalm">Title</h3>\n{PSALM_TITLE}<i>By David.</i></p>\n<h4>Part</h4>\n'
            f"{POETRY}{v(1)}Line.</p>\n<h3>Later</h3>",
        )

    def test_folder_source_and_book_name(self):
        with tempfile.TemporaryDirectory() as temp, contextlib.redirect_stderr(io.StringIO()):
            source = Path(temp) / "usx"
            source.mkdir()
            (source / "022SNG.usx").write_bytes(usx("SNG", chapter(1) + para("p", verse(1) + "Text.")))
            (source / "100FRT_unknown.usx").write_bytes(b"ignored")
            out = Path(temp) / "ehv.epub"
            with self.assertRaises(SystemExit):
                bb.main(["--version", "ehv", "-o", str(out)])
            small = mock.patch.multiple(bb, BOOKS=table("SNG"), CHAPTER_COUNT=1)
            verses = mock.patch.dict(bb.VERSIONS["ehv"], verses=1)
            with small, verses, contextlib.redirect_stdout(io.StringIO()):
                self.assertEqual(bb.main(["--version", "ehv", "--source", str(source), "-o", str(out)]), 0)
            epub = out.read_bytes()
        self.assertIn("book\tSNG\t1\tSong of Songs\tSong of Songs\n", read(epub, "META-INF/crosspoint-bible.txt"))
        self.assertIn('<h2 class="chapter">Song of Songs 1</h2>', read(epub, "c/SNG001.xhtml"))
        self.assertIn("Wartburg Project", read(epub, "content.opf"))


class EpubTest(unittest.TestCase):
    def setUp(self):
        self.epub = bsb_fixture()
        self.archive = zipfile.ZipFile(io.BytesIO(self.epub))
        self.opf = ET.fromstring(self.archive.read("content.opf"))

    def test_index(self):
        rows = read(self.epub, "META-INF/crosspoint-bible.txt").splitlines()
        self.assertEqual(rows[:3], ["crosspoint-bible\t1", "id\tBSB", "title\tBerean Standard Bible"])
        self.assertTrue(rows[3].startswith("notice\t"))
        self.assertEqual(
            rows[4:],
            [
                "group\tPoetry & Wisdom",
                "book\tPSA\t2\tPsalms\tPsalm",
                "group\tGospels & Acts",
                "book\tJHN\t1\tJohn\tJohn",
            ],
        )

    def test_index_limits(self):
        books = [(table("GEN")[0], [bb.Chapter()])]
        for change in ({"id": "X" * 13}, {"title": "x" * 65}, {"notice": "a\tb"}, {"notice": "x" * 9000}):
            with self.assertRaises(bb.ConvertError):
                bb.build_index({**bb.VERSIONS["bsb"], **change}, books)
        with self.assertRaises(bb.ConvertError):
            bb.build_index(bb.VERSIONS["bsb"], [(table("GEN")[0], [bb.Chapter()] * 201)])

    def test_full_table_fits_index(self):
        self.assertEqual(len(bb.BOOKS), 66)
        self.assertEqual(len({book[1] for book in bb.BOOKS}), 66)
        self.assertEqual(bb.BOOKS[29][1], "AMO")
        bb.build_index(bb.VERSIONS["bsb"], [(book, [None] * 150) for book in bb.BOOKS])

    def test_zip_layout(self):
        infos = self.archive.infolist()
        self.assertEqual([i.filename for i in infos[:2]], ["mimetype", "META-INF/crosspoint-bible.txt"])
        self.assertEqual(infos[0].compress_type, zipfile.ZIP_STORED)
        self.assertEqual(infos[-1].filename, "cover.png")
        self.assertEqual(infos[-1].compress_type, zipfile.ZIP_STORED)
        for info in infos:
            self.assertEqual(info.date_time, (1980, 1, 1, 0, 0, 0))
            if info.filename.endswith((".xhtml", ".opf", ".ncx", ".xml")):
                ET.fromstring(self.archive.read(info))

    def test_chapter_headings(self):
        for epub in (self.epub, kjv_fixture()):
            nav = ET.fromstring(zipfile.ZipFile(io.BytesIO(epub)).read("nav.xhtml"))
            for link in nav.iterfind(".//x:a", XHTML):
                body = read(epub, link.get("href")).split("<body>\n", 1)[1]
                # The Psalter's book label comes before its first Psalm.
                start = DIVISION if link.text == "Psalm 1" else ""
                # Its number and title belong together.
                name = "chapter psalm" if '<h3 class="psalm">' in body else "chapter"
                self.assertTrue(body.startswith(f'{start}<h2 class="{name}">{link.text}</h2>\n'), body[:80])

    def test_stylesheet(self):
        self.assertIn('href="style.css" media-type="text/css"', read(self.epub, "content.opf"))
        css = read(self.epub, "style.css")
        for info in self.archive.infolist():
            if info.filename.startswith("c/"):
                html = read(self.epub, info.filename)
                self.assertIn('<link rel="stylesheet" type="text/css" href="../style.css"/>', html)
        # Every heading level and class gets its size or alignment from the stylesheet.
        for kind, (tag, name) in bb.BLOCK_TAGS.items():
            if kind not in ("p", "list", "inset-list", "poetry"):
                self.assertIn(f"\n{tag}.{name} {{" if name else f"\n{tag} {{", f"\n{css}")
        self.assertIn("\np.inset {", css)
        self.assertIn("\nspan.sc {", css)
        self.assertIn("\nspan.roman {", css)
        self.assertIn("\nh2 {", css)
        self.assertIn("\nh2.psalm {", css)

    def test_deterministic(self):
        self.assertEqual(self.epub, bsb_fixture())

    def test_spine_and_toc(self):
        hrefs = {i.get("id"): i.get("href") for i in self.opf.iterfind(".//o:item", OPF)}
        spine = [hrefs[i.get("idref")] for i in self.opf.iterfind(".//o:itemref", OPF)]
        self.assertEqual(spine, ["c/PSA001.xhtml", "c/PSA002.xhtml", "c/JHN001.xhtml"])
        nav = ET.fromstring(self.archive.read("nav.xhtml"))
        links = [(a.get("href"), a.text) for a in nav.iterfind(".//x:a", XHTML)]
        self.assertEqual(links, list(zip(spine, ["Psalm 1", "Psalm 2", "John 1"])))
        self.assertEqual(self.opf.find(".//dc:identifier", OPF).text, "urn:crosspoint-bible:BSB")

    def test_book_metadata(self):
        for epub, title, creator, date in (
            (self.epub, "BSB Bible", "Berean Standard Bible", "2016"),
            (
                kjv_fixture(),
                "KJV Bible",
                "King James Version",
                "1611",
            ),
        ):
            opf = ET.fromstring(zipfile.ZipFile(io.BytesIO(epub)).read("content.opf"))
            found = {tag: opf.find(f".//dc:{tag}", OPF).text for tag in ("title", "creator", "date")}
            self.assertEqual(found, {"title": title, "creator": creator, "date": date})
            self.assertIsNone(opf.find(".//dc:publisher", OPF))
            self.assertIn(
                "Berean Bible Translation Committee" if date == "2016" else "translated in 1611",
                opf.find(".//dc:rights", OPF).text,
            )
            self.assertIn(f"<head><title>{title}</title></head>", read(epub, "nav.xhtml"))
            self.assertIn(f"<docTitle><text>{title}</text></docTitle>", read(epub, "toc.ncx"))
            self.assertEqual(read(epub, "META-INF/crosspoint-bible.txt").splitlines()[2], f"title\t{creator}")
            first = "PSA001" if date == "2016" else "ACT001"
            self.assertIn(f"<title>{'Psalm' if date == '2016' else 'Acts'} 1</title>", read(epub, f"c/{first}.xhtml"))

    def test_cover(self):
        self.assertEqual(self.archive.read("cover.png"), (bb.COVER_DIR / "bsb.png").read_bytes())
        item = self.opf.find(".//o:item[@id='cover']", OPF)
        self.assertEqual(
            item.attrib, {"id": "cover", "href": "cover.png", "media-type": "image/png", "properties": "cover-image"}
        )
        self.assertEqual(self.opf.find(".//o:meta[@name='cover']", OPF).get("content"), "cover")
        self.assertIsNone(self.opf.find("o:guide", OPF))

    def test_missing_cover(self):
        with tempfile.TemporaryDirectory() as empty, mock.patch.object(bb, "COVER_DIR", Path(empty)):
            with contextlib.redirect_stderr(io.StringIO()) as err:
                cover = bb.load_cover("bsb")
            self.assertIsNone(cover)
            self.assertIn("no cover", err.getvalue())
        epub = bb.build_epub(bb.VERSIONS["bsb"], [(table("PSA")[0], bb.parse_usx(PSA_USX, "PSA"))], cover)
        with zipfile.ZipFile(io.BytesIO(epub)) as archive:
            self.assertNotIn("cover.png", archive.namelist())
        self.assertNotIn('"cover', read(epub, "content.opf"))

    def test_committed_covers(self):
        for name in bb.VERSIONS:
            data = (bb.COVER_DIR / f"{name}.png").read_bytes()
            self.assertEqual(data[:8], b"\x89PNG\r\n\x1a\n")
            width, height, depth, color, _, _, interlace = struct.unpack(">IIBBBBB", data[16:29])
            self.assertEqual((width, height, depth, color, interlace), (480, 800, 8, 0, 0))

    def test_input_errors(self):
        dropped = mock.patch("urllib.request.urlopen", side_effect=http.client.IncompleteRead(b""))
        with dropped, self.assertRaises(bb.ConvertError), contextlib.redirect_stderr(io.StringIO()):
            bb.load_source(None, "https://example.invalid/x.zip")
        with self.assertRaises(bb.ConvertError):
            bb.read_books(b"not a zip", bb.USX_NAME)

    def test_command_line(self):
        with tempfile.TemporaryDirectory() as temp:
            source = Path(temp) / "src.zip"
            source.write_bytes(zipped({"PSA.usx": PSA_USX}))
            out = Path(temp) / "out.epub"
            args = ["--source", str(source), "-o", str(out)]
            with mock.patch.multiple(bb, BOOKS=table("PSA"), CHAPTER_COUNT=2):
                with mock.patch.dict(bb.VERSIONS["bsb"], verses=5), contextlib.redirect_stdout(io.StringIO()) as log:
                    self.assertEqual(bb.main(args), 0)
                self.assertIn("2 chapters, 5 verses", log.getvalue())
                self.assertTrue(zipfile.is_zipfile(out))
                with contextlib.redirect_stderr(io.StringIO()):
                    self.assertEqual(bb.main(args), 1)


class KjvTest(unittest.TestCase):
    def setUp(self):
        self.warnings = []

    def convert(self, text, layout, code="GEN"):
        chapters = bb.convert_kjv_book(code, usfm(code, text), usfm(code, layout), self.warnings.append)
        return [c.html() for c in chapters]

    def test_markup_and_fixture(self):
        html = read(kjv_fixture(), "c/ACT001.xhtml")
        self.assertIn(
            f"<p>{v(1)}And the reader was <i>well</i> pleased.</p>\n"
            f"<p>Then came LORD. {v(2)}He said,</p>\n"
            f"{INSET_POETRY}<i>go now</i><br/>\nhome.</p>",
            html,
        )
        self.assertNotIn("FOOTNOTE", html)

    def test_break_at_verse_start_ignores_source_breaks(self):
        text = "\\c 1\n\\p\n\\v 1 One.\n\\p\n\\v 2 Two.\n\\v 3 Three.\n"
        layout = "\\c 1\n\\p\n\\v 1 One.\n\\v 2 Two.\n\\p\n\\v 3 Three.\n"
        self.assertEqual(self.convert(text, layout), [f"<p>{v(1)}One. {v(2)}Two.</p>\n<p>{v(3)}Three.</p>"])

    def test_mid_verse_with_respelled_neighbor(self):
        text = "\\c 1\n\\p\n\\v 1 He went out. Shew me the way.\n"
        layout = "\\c 1\n\\p\n\\v 1 He went out.\n\\p Show me the way.\n"
        self.assertEqual(self.convert(text, layout), [f"<p>{v(1)}He went out.</p>\n<p>Shew me the way.</p>"])

    def test_fallback(self):
        text = "\\c 1\n\\p\n\\v 1 alpha beta gamma delta epsilon.\n\\v 2 Next.\n"
        layout = "\\c 1\n\\p\n\\v 1 alpha beta gamma x\n\\p y\n\\v 2 Next.\n"
        self.assertEqual(
            self.convert(text, layout), [f"<p>{v(1)}alpha beta gamma delta epsilon.</p>\n<p>{v(2)}Next.</p>"]
        )
        self.assertEqual(len(self.warnings), 1)
        self.warnings.clear()
        layout = "\\c 1\n\\q1\n\\v 1 alpha x\n\\q1 y delta epsilon.\n\\v 2 Next.\n"
        self.assertEqual(self.convert(text, layout), [f"{POETRY}{v(1)}alpha beta gamma delta epsilon. {v(2)}Next.</p>"])
        self.assertEqual(len(self.warnings), 1)

    def test_fallback_keeps_break_order(self):
        text = "\\c 1\n\\p\n\\v 1 one two aa bb four five six seven.\n\\v 2 Next.\n"
        layout = "\\c 1\n\\p\n\\v 1 one\n\\q1 two xx\n\\p yy four five six seven.\n\\v 2 Next.\n"
        self.assertEqual(
            self.convert(text, layout),
            [f"<p>{v(1)}one</p>\n<p>two aa bb four five six seven. {v(2)}Next.</p>"],
        )
        self.assertEqual(len(self.warnings), 1)

    def test_break_inside_italics(self):
        text = "\\c 1\n\\p\n\\v 1 He \\add was very glad\\add* then.\n"
        layout = "\\c 1\n\\p\n\\v 1 He was\n\\p very glad then.\n"
        self.assertEqual(self.convert(text, layout), [f"<p>{v(1)}He <i>was</i></p>\n<p><i>very glad</i> then.</p>"])

    def test_poetry(self):
        text = "\\c 1\n\\p\n\\v 1 He sang: one two, three four.\n\\v 2 Five six.\n\\v 3 Seven.\n\\v 4 Done.\n"
        layout = (
            "\\c 1\n\\p\n\\v 1 He sang:\n\\q1 One two,\n\\q1 Three four.\n\\q1\n\\v 2 Five six.\n"
            "\\b\n\\q1\n\\v 3 Seven.\n\\m\n\\v 4 Done.\n"
        )
        self.assertEqual(
            self.convert(text, layout),
            [
                f"<p>{v(1)}He sang:</p>\n{POETRY}one two,<br/>\nthree four.<br/>\n{v(2)}Five six.</p>\n"
                f"{POETRY}{v(3)}Seven.</p>\n<p>{v(4)}Done.</p>"
            ],
        )

    def test_poetry_continues_into_next_chapter(self):
        text = "\\c 1\n\\p\n\\v 1 One.\n\\c 2\n\\p\n\\v 1 Two. He left.\n"
        layout = "\\c 1\n\\q1\n\\v 1 One.\n\\c 2\n\\v 1 Two.\n\\m He left.\n"
        self.assertEqual(
            self.convert(text, layout), [f"{POETRY}{v(1)}One.</p>", f"{INSET_POETRY}{v(1)}Two.</p>\n<p>He left.</p>"]
        )

    def test_new_block_despite_nb(self):
        body = "\\c 1\n\\p\n\\v 1 One\n\\c 2\n\\nb\n\\v 1 two.\n"
        self.assertEqual(self.convert(body, body), [f"<p>{v(1)}One</p>", f"<p>{v(1)}two.</p>"])

    def test_titles_labels_and_endings(self):
        text = (
            "\\c 1\n\\d A Psalm \\add of\\add* David.\n\\q1\n\\v 1 One.\n"
            "\\c 2\n\\s1 \\tl  א ALEPH.\\tl*\n\\q1\n\\v 1 Two.\n\\b\n\\s1 \\tl  ב BETH.\\tl*\n\\q1\n\\v 2 Three.\n"
            "\\s1 Written \\add from\\add* Rome.\n"
        )
        layout = (
            "\\c 1\n\\d A Psalm of David.\n\\q1\n\\v 1 One.\n"
            "\\c 2\n\\qc ALEPH.\n\\q1\n\\v 1 (א) Two.\n\\qc BETH.\n\\q1\n\\v 2 (ב) Three.\n"
            "\\b\n\\mi ¶ Written from Rome.\n\\d The end.\n"
        )
        self.assertEqual(
            self.convert(text, layout, "PSA"),
            [
                f"{PSALM_TITLE}<i>A Psalm of David.</i></p>\n{POETRY}{v(1)}One.</p>",
                f"{LETTER}ALEPH.</h4>\n{POETRY}{v(1)}Two.</p>\n{LETTER}BETH.</h4>\n{POETRY}{v(2)}Three.</p>\n"
                '<p class="note"><i>Written from Rome.</i></p>',
            ],
        )

    def test_errors(self):
        good = "\\c 1\n\\p\n\\v 1 One.\n"
        for bad in (
            "\\c 1\n\\zz\n\\v 1 One.\n",
            "\\c 1\n\\p\n\\v 1 \\bd One.\\bd*\n",
            "\\c 1\n\\p\n\\v 1 \\add One.\n",
        ):
            with self.assertRaises(bb.ConvertError):
                self.convert(bad, good)
            with self.assertRaises(bb.ConvertError):
                self.convert(good, bad)
        with self.assertRaisesRegex(bb.ConvertError, "differ"):
            self.convert(good, good + "\\v 2 Two.\n")


if __name__ == "__main__":
    unittest.main()
