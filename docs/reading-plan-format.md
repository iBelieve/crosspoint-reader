# Reading plan format

The daily Bible reading on the X4 Classic follows a plan stored in a text file.
The file names only passages; the text comes from a Bible in `/Bibles` (see
[bible-format.md](bible-format.md)). The parser is in
`lib/ReadingPlan/ReadingPlan.cpp`.

The SD card holds the plan as `/Bibles/reading-plan.txt` and the optional Sunday
readings as `/Bibles/lectionary.txt`.

## Plan file

The file is UTF-8 text of at most 65,536 bytes. Each line has at most 256 bytes
and is a record whose fields are separated by one tab:

```
crosspoint-plan	1
id	sample
title	Sample Plan
part	The Beginning
reading	1	1	12	GEN 1:1-2:3	LUK 1:1-38
reading	1	2	14	GEN 2:4-3:24	PSA 8	LUK 1:39-80
date	GEN 1-3	before 2000 BC
date	LUK 1	c. 5 BC
```

| Record | Fields | Meaning |
|---|---|---|
| `crosspoint-plan` | `1` | Format version. Must be the first line. |
| `id` | id | Names the progress file. 1 to 12 characters from `a-z`, `0-9`, and `-`. Required once. |
| `title` | title | Name of the plan, at most 64 bytes. Required once. |
| `part` | name | Optional. Names the stretch of history that starts with the next reading, at most 64 bytes. At most 64 per plan. |
| `reading` | week, day, minutes, passages | One reading, with one to four passages in reading order. |
| `date` | chapters, text | Optional. When the events of some chapters happened, at most 40 bytes. `chapters` is a passage of whole chapters. No chapter may have two dates. At most 1,024 per plan. The reader shows the text under the chapter's title, except in Sunday readings. |

- Weeks run from 1 to 104, and days from 1 to 5. Readings are in ascending order,
  and no two share a week and day. A week may have fewer than five.
- The week and day are the permanent name of a reading in the saved progress.
  The passages of a reading may change later. Giving a week and day to a
  different reading needs a new `id`.
- `minutes` is the estimated reading time, a whole number from 1 to 240.

Lines end with LF or CRLF, and empty lines after the first line are skipped. Any other line
makes the firmware reject the file. A change to these rules needs a new format
version.

## Passages

A passage is one unbroken range in one book, named by its USFM code:

| Form | Meaning |
|---|---|
| `GEN 1` | A chapter |
| `GEN 1-3` | Several chapters |
| `JHN 3:16` | One verse |
| `PSA 119:1-88` | Verses in one chapter |
| `GEN 1:1-2:3` | Verses across chapters |

Write two separate ranges as two passages. Verses go up to 200 and cannot be split, as in `4a`.

## Lectionary file

A separate file lists the readings for Sundays and festivals, with their dates
already worked out:

```
crosspoint-lectionary	1
2027-01-10	First Sunday after Epiphany	ISA 42:1-7	ACT 10:34-38	MAT 3:13-17
```

After the first line, each line holds a date from 2000 to 2099, a name of at most
64 bytes, and one to eight passages. Lines are sorted by date, which may be a
weekday, and several lines may share one. The reader shows Sundays only, and the
last line for a date.

## Calendar

A plan week runs from Monday to Sunday, so the weekend is there for catching up.
Week 1 begins on the Monday of the week in which the plan is first opened, or on
the next one from Thursday on. A reading is
overdue once its week has ended. The plan opens on the first unread reading. On
a Sunday it opens that day's lectionary readings instead, if they are unread and
every reading up to that week is done. On a Saturday it opens the next day's in
the same way. Lectionary readings are never overdue. Those dated before
week 1 are left out.

## Layout

A reading's chapters are laid out apart from the Bible's own, because they leave
out the verses outside the passage and carry the date. The title of a chapter that
is read in part names the verses, such as `Matthew 2:1–12`. Their cache files are
named `<chapter>-<hash>.bin` in the Bible's `sections` cache folder, where the
hash covers the range, the title and the date. Text offsets are the same in both.

## Home icon

The calendar on Home has a check mark when no reading from a past week is unread
and one of these is true:

- a reading was finished today;
- all of this week's readings are done, and on a Sunday the lectionary readings too;
- the whole plan is done.

Otherwise it is blank. A day starts at 4 AM. Without a clock only a finished plan
has the check mark.

## Saved progress

Each plan has its own file, `/.crosspoint/plan-<id>.json`:

```json
{"version":1,"start":"2027-01-04","done":[[1,1,"2027-01-04"],[1,2]],"started":[[1,3,1]],
 "lessons":["2027-01-10"]}
```

`start` is the Monday that week 1 begins on. Plans started by the first firmware
have the Sunday before it, which is read as that Monday. `lessons` holds the dates of finished
lectionary readings. `done` lists the week and day of each finished reading,
and the date it was finished when the clock was set. `started` lists readings
with some passages read, and a number whose bits say which: 1 for the first
passage, 2 for the second, 4 for the third, 8 for the fourth. Readings that the plan no longer has
are kept. Later firmware must keep reading version 1.

`/.crosspoint/reading-plan.json` holds the page last read in a reading. It can be
deleted safely.
