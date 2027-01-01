# Daily devotional file format

The daily devotional on the X4 Classic is an ordinary EPUB for one calendar
year, with one file inside for each day. The day comes from that file's name. The code is in `lib/Devotional`
and `src/activities/devotional`.

## Location

Name each EPUB for its year, such as `2027.epub`, and put it in the
`/Devotionals` folder on the SD card. Letter case does not matter, and files
with other names are ignored. Next year's file can be there ahead of time.
**Daily Devotion** is on the Home screen while the folder has at least one year.
The folder does not appear in the Library, nor its years in recent books.

## EPUB layout

- Each day is one XHTML file in the spine, named `day-MM-DD` with any
  extension: `day-01-01.xhtml` for January 1, `day-12-31.xhtml` for December 31.
  The name is lower case, and month and day have two digits. The folder does not
  matter.
- The names carry no year. It comes from the EPUB's own name.
- The spine lists the days in calendar order, so that turning past the end of
  one day opens the next.
- Front matter goes before the first day and back matter after the last.
- Each day should have an entry in the table of contents. Its title shows in
  the status bar.
- A cover image is optional. The cover sleep screens use it.

A minimal spine:

```xml
<itemref idref="title"/>         <!-- title.xhtml -->
<itemref idref="jan1"/>          <!-- day-01-01.xhtml -->
<itemref idref="jan2"/>          <!-- day-01-02.xhtml -->
```

### Stylesheet

- The devotional's own CSS always applies, even with **Embedded Style** off.
- Headings are bold and centered unless the CSS says otherwise. `font-weight: normal`
  and `text-align` work on `h1` to `h6`. A heading never has a first-line indent.
- `text-align` on a paragraph wins over the reader's Paragraph Alignment setting, so
  set it only where the text must not follow that setting.
- Paragraph spacing and first-line indent follow the reader's settings. Choose
  **Book's Style** as the indent to use the CSS `text-indent`.
- Fonts inside the EPUB still follow the reader's font settings.

### Psalms and poetry

Poetry uses the same markup as the [Bible](bible-format.md#poetry):

```html
<h3>Psalm title</h3>
<p class="poetry"><span class="v"><sup>1</sup>&#160;</span>First line of the verse;<br/>
&#160;&#160;&#160;&#160;&#160;its second line, indented.</p>
<p class="poetry">The next stanza.</p>
```

- Use one `<p>` for each stanza, with a `class` of exactly `poetry`. Separate lines with
  `<br/>`, and indent a line with no-break spaces (`&#160;`).
- Poetry is never justified and has no first-line indent. A line that wraps continues at
  its own indent, and a gap follows each stanza. These do not depend on the reader's settings.
- `class="list"` works the same way, for lists, litanies, and prayers in lines.
- A verse number is optional. Written as above, it stays close to its text.

### Days without an entry

- **February 29** may be left out. Without it, February 28 opens on that day. If
  it is there in a year that is not a leap year, the calendar does not show it.
- If any other day is missing, the closest earlier day opens, or the first day
  when there is none.
- A file with no day in its name that sits between two days reads as the
  continuation of the day before it.
- An EPUB with no day files opens as an ordinary book, with a message.

## Check a file

```sh
python3 scripts/check_devotional.py 2027.epub
```

The script needs only Python 3.8 or later. It reports missing, repeated,
misnamed, empty, and out-of-order days, XHTML that is not well formed, and copy
protection as errors. It exits with 1 if there are any. Warnings cover the
table of contents, files between days, the cover, and the EPUB's name.

To make a sample with invented text for every day of a year:

```sh
python3 test/simulator/sample_devotional.py 2027.epub
```

## Which day opens

- The first time the devotional opens on a given date, it opens at the start of
  that day's entry. This includes waking the reader the next morning.
- Later that day, opening it from Home goes to today's entry, on the page where
  you left it. Waking and returning from a sync keep the place, even in another
  day's entry.
- If the clock is not set, it opens where you left it and says so.
- If there is no file for the current year, the closest earlier year opens where
  you left it, or the first year when there is none, with a message.
- Turning a page, holding a page button, or moving in the calendar past either
  end of a file goes on in the next or previous year on the card. The calendar
  assumes that a year that is not open has every day.

The date comes from the reader's clock and time zone. A new day starts at 4 AM,
as in Anki: before that, the day before still counts as today.
`/.crosspoint/devotional.json` holds the date of the last automatic jump, and the
year last read:

```json
{"version": 1, "opened": "2027-01-31", "year": 2027}
```

Without the file, the next opening goes to today's entry.

## Sync

Each year syncs as a book of its own. The place read most recently wins, as
in the [Bible](bible-format.md), because January would otherwise count as behind
December. Its record is in `/.crosspoint/bible-sync.json` under a name
like `devotional-2027`. One rule is added: when this device is in today's entry and the
server is at another day, today's place is uploaded.
