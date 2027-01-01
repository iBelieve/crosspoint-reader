# Bible covers

`scripts/build_bible.py` embeds `<version>.png` from this folder in the EPUB it
builds. Each cover is a 480x800, 8-bit grayscale, non-interlaced PNG.

To render a cover for another version (needs Chrome or Chromium; set `CHROME`
to choose the binary):

    ./render.sh "Evangelical Heritage Version" ehv.png

`cover.html` is the template. Long names wrap to two lines and then shrink to
fit. The EB Garamond fonts in `fonts/` are under the SIL Open Font License
(`fonts/OFL-EBGaramond.txt`).
