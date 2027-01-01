#!/bin/bash
# Usage: ./render.sh "<version name>" out.png
# Needs Chrome or Chromium. Set CHROME to override the binary.
set -e
if [ $# -ne 2 ]; then echo 'Usage: render.sh "<version name>" out.png' >&2; exit 2; fi
dir=$(cd "$(dirname "$0")" && pwd)
chrome=${CHROME:-$(command -v google-chrome-stable || command -v google-chrome || command -v chromium || command -v chromium-browser || echo "/Applications/Google Chrome.app/Contents/MacOS/Google Chrome")}
url=$(python3 -c 'import pathlib,sys,urllib.parse;print(pathlib.Path(sys.argv[1],"cover.html").as_uri()+"#title="+urllib.parse.quote(sys.argv[2]))' "$dir" "$1")
out=$(cd "$(dirname "$2")" && pwd)/$(basename "$2")
prof=$(mktemp -d)
trap 'rm -rf "$prof"' EXIT
"$chrome" --headless=new --no-sandbox --disable-gpu --hide-scrollbars --force-device-scale-factor=1 \
  --user-data-dir="$prof" --window-size=480,800 --virtual-time-budget=3000 \
  --screenshot="$out" "$url" >/dev/null 2>&1
# Rewrite the screenshot as an 8-bit grayscale PNG (standard library only).
python3 - "$out" <<'PY'
import struct, sys, zlib
path = sys.argv[1]
data = open(path, 'rb').read()
pos, idat = 8, b''
while pos < len(data):
    n, kind = struct.unpack('>I4s', data[pos:pos + 8])
    body = data[pos + 8:pos + 8 + n]
    if kind == b'IHDR':
        w, h, depth, ctype = struct.unpack('>IIBB', body[:10])
    elif kind == b'IDAT':
        idat += body
    pos += 12 + n
if depth != 8 or ctype not in (2, 6):
    sys.exit('unexpected PNG format from Chrome')
bpp = 3 if ctype == 2 else 4
raw, stride = zlib.decompress(idat), w * bpp
prev, rows = bytearray(stride), bytearray()
for y in range(h):
    i = y * (stride + 1)
    f, row = raw[i], bytearray(raw[i + 1:i + 1 + stride])
    for x in range(stride):
        a = row[x - bpp] if x >= bpp else 0
        b = prev[x]
        if f == 1: row[x] = (row[x] + a) & 255
        elif f == 2: row[x] = (row[x] + b) & 255
        elif f == 3: row[x] = (row[x] + (a + b) // 2) & 255
        elif f == 4:
            c = prev[x - bpp] if x >= bpp else 0
            p = a + b - c
            pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
            row[x] = (row[x] + (a if pa <= pb and pa <= pc else b if pb <= pc else c)) & 255
    rows += b'\0' + bytes((row[x] * 299 + row[x + 1] * 587 + row[x + 2] * 114 + 500) // 1000 for x in range(0, stride, bpp))
    prev = row
def chunk(k, d):
    return struct.pack('>I', len(d)) + k + d + struct.pack('>I', zlib.crc32(k + d))
open(path, 'wb').write(data[:8] + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 0, 0, 0, 0))
                       + chunk(b'IDAT', zlib.compress(bytes(rows), 9)) + chunk(b'IEND', b''))
PY
