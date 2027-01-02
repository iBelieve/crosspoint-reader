# Content sync

**Settings > Sync Content** on the X4 Classic copies Bibles, reading plans and
devotionals from the owner's own service
([crosspoint-content-api](https://github.com/iBelieve/crosspoint-content-api)) to
the SD card. The logic is in `lib/ContentSync/`, and the SD card side in
`src/activities/contentsync/`.

Set the address and token on the reader's web settings page, under Sync Content.
The row appears in Settings once both are saved. They are kept in
`/.crosspoint/content-sync.json`.

## Rules

- The service wins: a listed file that differs from the card's copy is replaced.
- A file that is not listed is never changed or deleted.
- A download is checked before it replaces anything. A plan, lectionary or Bible
  that this firmware cannot read is left out and counted on the screen.
- A replaced book opens where it was left. The position is a chapter and a text
  offset, so it moves a little if the text before it in the chapter changed.

## Calls

The service is a Cloudflare Worker. Both calls need `Authorization: Bearer <token>`
and HTTPS. The reader trusts only the roots in `lib/ServiceAccess/ServiceRoots.h`,
which are the ones Cloudflare uses. If Cloudflare takes up another, syncing fails
until that root is added.

`GET /api/v1/files` returns the list, at most 65,536 bytes and 256 files:

```json
{"version":1,"files":[{"path":"/Bibles/bsb.epub","size":2353944,"sha256":"<64 lowercase hex digits>"}]}
```

`GET /api/v1/files/<sha256>` returns one file.

The reader refuses the whole list if one entry is wrong. A `path` is at most 200
bytes and inside a folder. No name in it starts with a dot or a space, ends with
either, or contains `\ : * ? " < > | ~` or a control character. A change to these
rules needs a new `version`.
