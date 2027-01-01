# Daily devotional file format

The daily devotional on the X4 Classic is an ordinary EPUB with one file for
each day. The day comes from the file's name. The code is in `lib/Devotional`
and `src/activities/devotional`.

## Location

Name the file `devotional.epub` and put it in the root of the SD card. Letter
case does not matter. **Daily Devotion** is on the Home screen while the file
is there. The file does not appear in the Library or in recent books.

## EPUB layout

- Each day is one XHTML file in the spine, named `day-MM-DD` with any
  extension: `day-01-01.xhtml` for January 1, `day-12-31.xhtml` for December 31.
  The name is lower case, and month and day have two digits. The folder does not
  matter.
- The names carry no year. The reader takes the year from its clock.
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
  and `text-align` work on `h1` to `h6`.
- Paragraph spacing, first-line indent and alignment follow the reader's settings,
  as in other books. To use the CSS for a paragraph's `text-align` or `text-indent`,
  choose **Book's Style** for that setting.
- Fonts inside the EPUB still follow the reader's font settings.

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
python3 scripts/check_devotional.py devotional.epub
```

The script needs only Python 3.8 or later. It reports missing, repeated,
misnamed, empty, and out-of-order days, XHTML that is not well formed, and copy
protection as errors. It exits with 1 if there are any. Warnings cover the
table of contents, files between days, and the cover.

To make a sample with invented text for all 366 days:

```sh
python3 test/simulator/sample_devotional.py devotional.epub
```

## Which day opens

- The first time the devotional opens on a given date, it opens at the start of
  that day's entry. This includes waking the reader the next morning.
- Later that day, opening it from Home goes to today's entry, on the page where
  you left it. Waking and returning from a sync keep the place, even in another
  day's entry.
- If the clock is not set, it opens where you left it and says so.

The date comes from the reader's clock and time zone. A new day starts at 4 AM,
as in Anki: before that, the day before still counts as today.
`/.crosspoint/devotional.json` holds the date of the last automatic jump:

```json
{"version": 1, "opened": "2027-01-31"}
```

Without the file, the next opening goes to today's entry.

## Sync

The devotional syncs as a book of its own. The place read most recently wins, as
in the [Bible](bible-format.md), because January would otherwise count as behind
December. Its record is in `/.crosspoint/bible-sync.json` under the name
`devotional`. One rule is added: when this device is in today's entry and the
server is at another day, today's place is uploaded.
