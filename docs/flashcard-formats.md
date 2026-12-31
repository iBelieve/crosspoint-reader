# Flashcard file formats

The flashcard app uses two files on the SD card, both in `/flashcards`:

| File | Written by | Read by |
|---|---|---|
| `cards.bin` | the [homelab service](https://github.com/iBelieve/anki-crosspoint-api) | the reader |
| `answers.log` | the reader | the service |

The service does all Anki work. It chooses the cards, works out what each answer
button does, and later replays the answers in Anki. The reader shows cards and
logs answers. The code is in `lib/Flashcards`; `FlashcardFormat.h` defines the
structs.

Every number is little-endian. Every text is UTF-8. Times are Unix seconds
unless the name ends in `Ms`. Each checksum is the IEEE CRC-32 that zlib uses.
Reserved bytes are written as zero and ignored when read.

`cards.bin` can always be downloaded again, so a file with an unknown version is
rejected. `answers.log` cannot be rebuilt: firmware that changes its format must
still read the old one until those answers are sent.

## `cards.bin`, version 1

A 64-byte header, then the deck records, the card records and the text, with
nothing between them.

### Header, 64 bytes

| Offset | Field | Type | Meaning |
|---|---|---|---|
| 0 | magic | `char[4]` | `CFC1` |
| 4 | version | `u16` | 1 |
| 6 | deckCount | `u16` | at most 64 |
| 8 | cardCount | `u32` | at most 4096 |
| 12 | fileSize | `u32` | size of the whole file |
| 16 | crc32 | `u32` | checksum of the whole file with this field as zero |
| 20 | setId | `u32` | not zero; different for every file the service makes |
| 24 | createdAt | `u32` | when the service made the file |
| 28 | firstDayStart | `u32` | when the first study day began, at Anki's day rollover |
| 32 | learnAheadSecs | `u32` | how early a learning card may be shown when nothing else is left |
| 36 | textBytes | `u32` | size of the text section |
| 40 | dayCount | `u8` | study days the file covers |
| 41 | flags | `u8` | 1: new cards do not count towards the review limit |
| 42 | reserved | `u16` | |
| 44 | repeatsOffset | `u32` | where the repeat records start in the text section, or 0 if there are none |
| 48 | reserved | 16 bytes | |

### Deck record, 68 bytes

| Offset | Field | Type | Meaning |
|---|---|---|---|
| 0 | nameOffset | `u32` | from the start of the text section |
| 4 | nameLen | `u16` | bytes, at most 16384 |
| 6 | parent | `u16` | index of the parent deck, always an earlier one, or `0xFFFF` |
| 8 | newPerDay | `u16` | daily limit for new cards |
| 10 | reviewsPerDay | `u16` | daily limit for reviews |
| 12 | newFirstDay | `u16` | new cards left for the first day, less those already studied that day |
| 14 | reviewsFirstDay | `u16` | the same for reviews |
| 16 | learnStepCount | `u8` | at most 6 |
| 17 | relearnStepCount | `u8` | at most 6 |
| 18 | flags | `u16` | which other cards of a note Anki buries for the day once one is answered. 1: new cards, 2: reviews, 4: cards on a step of a day or more |
| 20 | learnSteps | `u32[6]` | seconds |
| 44 | relearnSteps | `u32[6]` | seconds |

Deck names are the last part of Anki's name: `Verses`, not `Bible::Verses`.
The reader lists only the top two levels of decks; cards of deeper ones are
studied from the second level.

### Card record, 96 bytes

Records are in the order the cards should be studied. They include the cards for
every deck when it is studied on its own, so also cards that a parent deck has no
room for; those come after all of the parent's own cards. `day` does not have to
rise from one record to the next.

| Offset | Field | Type | Meaning |
|---|---|---|---|
| 0 | cardId | `i64` | Anki's card id |
| 8 | textOffset | `u32` | from the start of the text section |
| 12 | questionLen | `u16` | bytes, at most 16384 |
| 14 | answerLen | `u16` | bytes, at most 16384 |
| 16 | hintLen | `u16` | bytes, at most 16384 |
| 18 | hintShown | `u16` | leading bytes of the hint to show with the question |
| 20 | deck | `u16` | index of the deck record |
| 22 | day | `u8` | first study day the card may be shown, from 0 |
| 23 | kind | `u8` | 0 new, 1 learning, 2 review, 3 relearning |
| 24 | dueAt | `u32` | for a learning card due at a time of day, else 0 |
| 28 | stepsLeft | `u8` | for a learning card, the learning steps it has left |
| 29 | flags | `u8` | see below |
| 30 | note | `u16` | the same number for cards of one note, only within this file |
| 32 | next | `i32[4]` | what Again, Hard, Good and Easy do: days if positive, seconds if negative, 0 if unknown |
| 48 | labels | `char[4][12]` | the interval to show for each button, padded with zero bytes |

Flags:

- `1`: the rest of the hint can be asked for. Without it, only the first
  `hintShown` bytes may be shown before the card is answered.
- `2`: the answer replaces the question. Without it, the answer goes below the
  question.
- `4`: the card has a flag, of any color, in Anki.
- `8`: the note has Anki's `marked` tag.
- `16`: Again makes the card a leech, and Anki suspends it.

The question, the answer and the hint follow each other from `textOffset`.

- **Question and answer** are text with only `<b>`, `<i>` and `<sup>` tags,
  closed and correctly nested, and `<br/>`. The reader puts each in a `<p>`, so
  `</p><p>` starts a new paragraph, with half a line of space above it. `&`,
  `<` and `>` in the text are written as `&amp;`, `&lt;` and `&gt;`.
- **The hint** is plain text without tags or escapes. A line break is `\n`.
  `hintShown` never splits a character.

### Repeat record, 16 bytes

At `repeatsOffset` in the text section is one record for each card, in the same
order. It says in how many days the card returns once it leaves its learning
steps by Good or by Easy, which the steps alone do not tell.

| Offset | Field | Type | Meaning |
|---|---|---|---|
| 0 | days | `u16[4][2]` | for 0, 1, 2 and 3 or more times Again on the reader: days after Good, days after Easy; 0 if unknown |

They are worked out as if the misses came first, followed only by Good up to the
last step. After other answers, or if Anki moves the card to a quieter day, its
own result can differ a little. They do not hold for a repeat on a later study day
than the answer before it; the reader then shows no days.

### How the reader uses it

- A card may be shown from its `day` on. Each deck's daily limits then apply, in
  the studied deck and every deck between it and the card, as in Anki. A new card
  counts towards the review limit too, unless the header flag says otherwise;
  due reviews use that limit first.
- After an answer whose `next` is in seconds, the card comes back in the same
  session, or at the start of the day the delay ends on if that is a later one.
  From then on the reader follows the deck's learning steps, and shows the whole
  hint.
- After an answer whose `next` is in days, the card comes back on that day if
  the reader has not synced by then. The same goes for a repeat that leaves the
  steps, by its repeat record.
- With the deck's bury flags, the reader hides the other cards of a note for the
  day, as Anki does. The service already puts them on different days, but they
  can meet if the reader does not sync.
- A card with flag `16` does not come back after Again.
- A buried card comes back on the next study day, and a suspended one not at all.
- These repeats are only an approximation of Anki. The service replays every
  answer in Anki itself.

## `answers.log`, version 1

A 16-byte header, then one 32-byte record for each answer, in the order they
were given. The reader only ever adds to the file. It deletes the file once the
service has confirmed every answer in it **and** a card file with a new `setId`
is in place, because until then the log is what marks cards as answered.

### Header, 16 bytes

| Offset | Field | Type | Meaning |
|---|---|---|---|
| 0 | magic | `char[4]` | `CFA1` |
| 4 | version | `u16` | 1 |
| 6 | recordBytes | `u16` | 32 |
| 8 | reserved | 8 bytes | |

### Record, 32 bytes

| Offset | Field | Type | Meaning |
|---|---|---|---|
| 0 | cardId | `i64` | |
| 8 | answeredAtMs | `i64` | Unix milliseconds |
| 16 | setId | `u32` | the card file the answer was given on |
| 20 | takenMs | `u32` | time from question to answer |
| 24 | kind | `u8` | 1 Again, 2 Hard, 3 Good, 4 Easy, 0 undo, 5 sending, 6 bury card, 7 bury note, 8 suspend card, 9 suspend note, 10 flag card, 11 unflag card, 12 mark note, 13 unmark note |
| 25 | reserved | 3 bytes | |
| 28 | crc32 | `u32` | checksum of the 28 bytes before it |

- **Undo** takes back the earlier answer with the same `cardId`, `setId` and
  `answeredAtMs`.
- **Sending** is written before each upload, with every other field but the
  checksum zero. An upload can arrive although its reply is lost, so an answer
  before this record can no longer be undone. Both sides ignore an undo of it.
- **Bury** hides the card, or every card of its note, until the next study day.
  **Suspend** hides it until it is unsuspended in Anki. **Flag** gives the card
  Anki's red flag, and **mark** adds the `marked` tag to its note. For all of
  these `takenMs` is zero. They are undone
  like an answer. The service applies each once, also if the card or note was
  changed in Anki meanwhile. It drops a bury whose study day is over, or of a card
  that was reviewed in Anki since.
- **Damaged records**, whose checksum does not match, are skipped.
- **A damaged header**, whose magic is wrong, does not make the records useless.
  The reader still reads them, and writes a new header before the next record.
- **A partial record** at the end comes from losing power while it was written.
  Readers ignore it, and the next answer replaces it.
- **Sending twice is safe.** `cardId` and `answeredAtMs` identify an answer, so
  the service ignores one it already has.
