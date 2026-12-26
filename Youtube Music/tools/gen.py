"""Writes build/gen/web_ui.gen.h and app_icon.gen.h."""
import math
import pathlib
import struct
import zlib

import check_lang

ROOT = pathlib.Path(__file__).resolve().parent.parent
OUT = ROOT / "build" / "gen"


def embed(name, symbol, data):
    rows = [",".join(map(str, data[i:i + 32])) for i in range(0, len(data), 32)]
    body = f"#pragma once\nstatic const unsigned char {symbol}[{len(data)}] = {{\n" + ",\n".join(rows) + "\n};\n"
    path = OUT / name
    if not path.exists() or path.read_text() != body:
        path.write_text(body, newline="\n")



def icon(n=512):  # red circle with a ring and a triangle, like the logo in the web page
    rows = bytearray()
    for y in range(n):
        rows.append(0)
        for x in range(n):
            u, v = (x + .5) / n - .5, (y + .5) / n - .5
            r = math.hypot(u, v)
            tri = max(-.065 - u, (u - .115) * .52 + abs(v) * .855, -9)  # tip on the right
            white = min(abs(r - .215) - .02, tri)
            disc = max(0, min(1, .5 - (r - .39) * n))
            w = max(0, min(1, .5 - white * n))
            rows += bytes(int((bg * (1 - disc) + red * disc) * (1 - w) + 255 * w) for bg, red in ((15, 255), (15, 0), (15, 51)))

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", n, n, 8, 2, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(bytes(rows), 9)) + chunk(b"IEND", b"")


OUT.mkdir(parents=True, exist_ok=True)
png = OUT / "icon0.png"
if not png.exists():
    png.write_bytes(icon())
embed("app_icon.gen.h", "APP_ICON", png.read_bytes())
missing = check_lang.check()
if missing:
    raise SystemExit("ERROR: texts are not complete\n  " + "\n  ".join(missing))
page = (ROOT / "src" / "web_ui.html").read_text(encoding="utf-8")
assert page.count("/*LANGS*/") == 1
embed("web_ui.gen.h", "WEB_UI", page.replace("/*LANGS*/", (ROOT / "src" / "web_lang.js").read_text(encoding="utf-8")).encode())
