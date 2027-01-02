# Bible file format

The Bible reader on the X4 Classic shows ordinary EPUB files that carry a small
index. Each file is one translation. The firmware knows no fixed translation or
canon: names, order, groups, and chapter counts all come from the file. The
parser is in `lib/Bible/BibleIndex.cpp`, and `test/bible/fixtures/` holds
examples.

## Location

Put each translation directly in the `/Bibles` folder at the root of the SD card,
for example `/Bibles/bsb.epub`. The older `/Bible` folder is still read, so a
card that already has that folder keeps working. Either folder name matches in
any letter case.

- The reader lists up to 8 translations from both folders, sorted by `id`. Files
  in subfolders and files whose names start with a dot are not listed. If two
  files share an `id`, the first path is used. `/Bible` sorts before `/Bibles`,
  so a copy in the older folder wins.
- Nothing under `/Bibles` or `/Bible` appears in the Library or in recent books.
- An EPUB under either folder without a valid index opens as an ordinary book
  from Browse Files.

## EPUB layout

- The spine holds exactly one XHTML file per chapter, in the order of the index.
  Spine item 0 is chapter 1 of the first book. There is no front matter. If the
  number of spine items differs from the total in the index, the file opens as
  an ordinary book.
- The table of contents should have one entry per chapter, titled like
  `John 3`. The status bar and the sync screen show that title.
- A cover is optional. Declare it in the manifest with
  `properties="cover-image"` and with `<meta name="cover" content="..."/>`. Do
  not add a cover page to the spine. A 480×800 non-interlaced grayscale PNG fits
  the sleep screen without scaling.
- File names inside the EPUB are free. The converter uses `c/JHN003.xhtml`.

## Index

`META-INF/crosspoint-bible.txt` is UTF-8 text of at most 8192 bytes. Store it
right after `mimetype` so that it is found quickly. Each line is a record whose
fields are separated by one tab:

```
crosspoint-bible	1
id	BSB
title	Berean Standard Bible
notice	This text is in the public domain.
group	Law
book	GEN	50	Genesis	Genesis
book	EXO	40	Exodus	Exodus
group	Poetry & Wisdom
book	PSA	150	Psalms	Psalm
```

| Record | Fields | Meaning |
|---|---|---|
| `crosspoint-bible` | `1` | Format version. Must be the first line. |
| `id` | id | Short name shown in the menu, at most 12 bytes. Required once. |
| `title` | title | Full name, at most 64 bytes. Required once. |
| `notice` | text | Attribution. Optional, and not shown by the firmware. |
| `group` | name | Starts a heading in the book list for the books that follow. |
| `book` | code, chapters, name, chapter name | One book, in reading order. |

- `code` is three characters from `A-Z` and `0-9`, unique in the file. Use the
  standard USFM codes, because switching translations matches books by code.
- `chapters` is 1 to 200. Chapters always run from 1 without gaps.
- `name` appears in the book list. `chapter name` goes before a chapter number,
  as in `Psalm 23`.
- A file has 1 to 100 books. Books before the first `group` have no heading.

Lines end with LF or CRLF, and empty lines are skipped. The firmware rejects the
whole index for an unknown version, an unknown record, a wrong number of fields,
an empty value (except in `notice`), a control character, a repeated `id`,
`title`, or code, or any exceeded limit. Any change to these rules needs a new
format version.

## Headings and stylesheet

Heading tags say what a heading is, not how big it is. Sizes, alignment, and
italics come from `style.css`, which follows the look of the BSB's own PDF:

| Markup | Meaning | Look |
| --- | --- | --- |
| `<h1>` | Division of the Psalter, such as `BOOK I` | 1.5 times the text size, bold, centered |
| `<p class="range">` | Psalms in that division | 1.2 times, italic, centered |
| `<h2 class="chapter">` | Chapter, such as `Psalm 119` | 1.2 times, bold, centered |
| `<h3>` | Section, such as `The Creation` | Text size, bold, left |
| `<h3 class="psalm">` | Heading of a Psalm | Text size, bold italic, centered |
| `<h4>` | Subsection, such as `The First Day`, or a speaker in the Song of Songs | Text size, italic, left |
| `<h4 class="letter">` | Psalm 119 letter, such as `ALEPH` | Text size, bold, centered |
| `<p class="note">` | Closing note, such as the one after Habakkuk 3 | Text size, italic, centered |
| `<p class="center">` | Inscription, such as `TO AN UNKNOWN GOD.` | Text size, centered |

- Every chapter has one `h2.chapter`, whose text matches its table of contents
  entry. Only a Psalter division comes before it. A Psalm whose heading follows has
  `class="chapter psalm"`, which leaves little space between the two.
- The firmware applies a Bible's stylesheet even with Embedded Style off, because
  the tags alone would give the wrong sizes.
- In a Bible, `text-align` on a paragraph wins over the Paragraph Alignment
  setting, so set it only where the text must not follow that setting. A heading
  with `font-weight: normal` is not bold.
- In a Bible, a gap of half a line follows every paragraph, and nothing has a
  first-line indent, whatever the Extra Paragraph Spacing and Paragraph
  Indentation settings and a positive `text-indent` in the stylesheet. The firmware adds no
  gap below a heading, so the stylesheet sets that space.
- Verse lookup reads only the verse wrapper, so digits in a heading are not verse
  numbers. Switching versions from the first page of a chapter opens the first
  page in the other version, so the heading stays in view.

Footnotes, cross references, parallel passages, book titles, and introductions are
left out of every version. So are the EHV's half brackets, around text that
some manuscripts lack: its footnotes explain them, and the reader's fonts cannot
draw them. The converter stops at any other character that a font may lack.

## Verse numbers

Each verse number is written like this:

```html
<p><span class="v"><sup>16</sup>&#160;</span>For God so loved the world.</p>
```

- The wrapper is a `<span>` whose `class` is exactly `v`. It holds the number
  and the no-break space after it. Hiding verse numbers hides everything inside.
- In a Bible, that space is half as wide as an ordinary one, and justified lines
  do not stretch it.
- The digits inside are the verse number, in ascending order within a chapter.
  Switching translations uses them to find the same verse. A verse missing in
  the other translation resolves to the nearest earlier one.
- An ordinary space, a line break, or the start of a block comes before the
  wrapper, so verses stay apart when numbers are hidden.
- Indentation, such as leading `&#160;`, goes before the wrapper.
- A verse that continues in a later block does not repeat its number.

## Poetry

Each paragraph of poetry is written like this:

```html
<p class="poetry"><span class="v"><sup>1</sup>&#160;</span>The LORD is my shepherd;<br/>
&#160;&#160;&#160;&#160;&#160;I shall not want.</p>
```

- The paragraph is a `<p>` whose `class` is exactly `poetry`.
- In a Bible, such a paragraph is left-aligned (right-aligned in a right-to-left
  script) wherever it would otherwise be justified. This holds for every
  alignment setting, with embedded styles on or off. Centered and right-aligned
  text keeps its alignment.
- A line that wraps continues at the same indent as the line it continues: at the
  margin for a line that starts there, and after the leading no-break spaces for
  a line that starts with them. The converter indents the second line of a couplet
  by five no-break spaces.
- Poetry in a chapter that is mostly prose, such as a prophecy quoted in Matthew,
  also has `style="margin-left: 1.5em"`, the margin of an inset paragraph. In a
  chapter that is mostly poetry, such as a Psalm or Exodus 15, it starts at the
  margin, so that fewer lines wrap. The converter compares the length of the text
  in each. The style is inline because the firmware compares the class exactly.
- Prose paragraphs stay plain `<p>` and follow the usual alignment rules. An
  ordinary EPUB ignores the class.

## Lists and inset paragraphs

A list is written like poetry, with `class="list"`. The firmware lays it out the
same way: left-aligned, with each wrapped line at the indent of its own start.

```html
<p class="list"><span class="v"><sup>2</sup>&#160;</span>The sons of Japheth:<br/>
&#160;&#160;&#160;&#160;&#160;Gomer, Magog, and Madai.</p>
```

`<p class="inset">`, `inset2`, and `inset3` are ordinary paragraphs with a left
margin, for speeches and letters. `<p class="inset list">` is an inset paragraph
with indented lines under it, such as an answer. The firmware compares the
`class` with exactly `poetry`, `list`, or `inset list`.

## The divine name

Where the source marks it, the converter writes `<span class="sc">Lord</span>`,
which the stylesheet shows in small capitals. The BSB and KJV sources have `LORD`
in capitals, and it stays that way.

## Psalm titles

A Psalm title is written like this:

```html
<p class="psalm-title"><span class="v"><sup>1</sup>&#160;</span><i>A Psalm of David.</i></p>
```

The stylesheet centers it. The firmware does not look at the class.

All other markup is ordinary XHTML.

## Saved state

The exact page is kept in the book's usual `progress.bin`. Two more files are in
`/.crosspoint`.

`placeBible` is there only when a plan reading changed the translation after the
place was saved in another one. `bible.json` holds the last translation, the last chapter, and the verse number
choice:

```json
{"version":1,"bible":"BSB","book":"JHN","chapter":3,"verseNumbers":true}
```

The chapter is used only when a translation has no `progress.bin`. A missing or
invalid `verseNumbers` means on. Later firmware must keep reading version 1.

`bible-sync.json` holds one record per translation, at most 8:

```json
{"version":1,"records":[{"bible":"BSB","account":"user@https://example.com",
  "document":"<document id>","xpath":"/body/DocFragment[1000]/body/p[1]/text()[1].0",
  "moved":true,"movedAt":1800000000}]}
```

`xpath` is the server's position at the last sync, or empty before the first.
`moved` says whether the reader has moved since, and `movedAt` is the time of
the last move in Unix seconds, or 0 when unknown. The first move after opening
a Bible is saved as soon as its page shows, and the last one when the Bible
closes. A record for another account or document counts as absent.

## Sync rule

In a Bible the most recent reading wins, in either direction. "Moved" covers
page turns, chapter skips, jumps, and arriving through a version switch. While
sync is not set up, a move is recorded only in a record that already exists. The
end-of-book screen syncs as the end of the last chapter.

| Situation | Smart sync | Sync On Sleep |
|---|---|---|
| Server has nothing | Upload | Upload |
| Same place | Nothing | Nothing |
| Only this device moved | Upload | Upload |
| Only the server changed | Apply remote | Leave for a manual sync |
| Neither changed | Nothing | Nothing |
| Both changed, or no earlier sync and this device moved | The later of `movedAt` and the server timestamp wins; ask if either is missing or they are equal | Upload if `movedAt` is later, else leave for a manual sync |
| No earlier sync and no recorded move | Ask | Leave for a manual sync |

## Layout cache

A chapter laid out as a Bible has bit `0x40` of the `imageRendering` byte set in
its cache header (see [file-formats.md](file-formats.md)), and bit `0x80` as well
when verse numbers are hidden. Text offsets count hidden numbers too, so
positions, bookmarks, and clippings mean the same text in both layouts.
