"""Makes a font with the widths of NetCE's letters and no shapes, so that Chrome breaks lines where NetCE would.

The letters are only measured, never seen. A pixel of NetCE is two of Chrome's at the size of 16 pixels.
"""
import base64
import math
import struct
import unicodedata

# From the space on, as font_spacing in font.c. tests/test_page.py compares them.
WIDTHS = "3246666233663526" "6466666666235556" "6666666664665666" "6666666666636366" "3665665662453666" "665656666664246"
BOLD = dict.fromkeys("mwMW", 9)  # These have forms of their own. The others are a pixel wider.
RANGES = (0x20, 0x17F), (0x2010, 0x203A)
OTHERS = {0x2026: "...", 0xA9: "(c)", 0xAE: "(R)", 0xB0: "deg", 0xC6: "AE", 0xE6: "ae", 0xDF: "ss", 0x2018: "'", 0x2019: "'", 0x201C: '"',
          0x201D: '"', 0xAB: '"', 0xBB: '"', 0x2039: "<", 0x203A: ">", 0xB7: "-", **dict.fromkeys(range(0x2010, 0x2016), "-"), 0x2022: "-"}
UNIT = 128  # Per pixel of NetCE. 1024 are 16 pixels of Chrome.


def width(code, bold):
    text = OTHERS.get(code) or unicodedata.normalize("NFKD", chr(code)).encode("ascii", "ignore").decode() or "?"
    return sum(BOLD[c] if bold and c in BOLD else int(WIDTHS[ord(c) - 32]) + bold if " " <= c <= "~" else 6 for c in text)


def make(bold):
    """Returns a TrueType font in base64."""
    pack = struct.pack
    widths = [6] + [width(code, bold) for first, last in RANGES for code in range(first, last + 1)]
    count, most = len(widths), max(widths) * UNIT
    segments, glyph = [], 1
    for first, last in RANGES:
        segments.append((first, last, (glyph - first) & 0xFFFF))
        glyph += last - first + 1
    segments.append((0xFFFF, 0xFFFF, 1))
    n = len(segments)
    power = int(math.log2(n))
    firsts, lasts, deltas = (b"".join(pack(">H", s[i]) for s in segments) for i in range(3))
    codes = pack(">HHHH", n * 2, 2 * 2 ** power, power, 2 * (n - 2 ** power)) + lasts + b"\0\0" + firsts + deltas + b"\0\0" * n
    codes = pack(">HHI", 0, 1, 0x30001) + pack(">I", 12) + pack(">HHH", 4, len(codes) + 6, 0) + codes
    names, letters = b"", b""
    for number, text in ((1, "NetCE"), (2, "Bold" if bold else "Regular"), (4, "NetCE"), (6, "NetCE")):
        names += pack(">HHHHHH", 3, 1, 0x409, number, len(text) * 2, len(letters))
        letters += text.encode("utf-16-be")
    tables = {
        b"OS/2": pack(">HhHHHhhhhhhhhhhh10sIIII4sHHHhhhHHIIhhHHH", 4, 600, 700 if bold else 400, 5, 0, 500, 500, 0, 0, 500, 500, 0, 0, 50,
                      300, 0, bytes(10), 1, 0, 0, 0, b"NETC", 32 if bold else 64, 32, 0xFFFF, 896, -128, 0, 896, 128, 1, 0, 500, 700, 0, 32, 1),
        b"cmap": codes, b"glyf": bytes(4),
        b"head": pack(">IIIIHHQQhhhhHHhhh", 0x10000, 0x10000, 0, 0x5F0F3CF5, 3, 1024, 0, 0, 0, 0, most, 896, bold, 8, 2, 0, 0),
        b"hhea": pack(">IhhhHhhhhhhhhhhhH", 0x10000, 896, -128, 0, most, 0, 0, most, 1, 0, 0, 0, 0, 0, 0, 0, count),
        b"hmtx": b"".join(pack(">Hh", w * UNIT, 0) for w in widths), b"loca": bytes(2 * count + 2),
        b"maxp": pack(">IHHHHHHHHHHHHHH", 0x10000, count, 0, 0, 0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0),
        b"name": pack(">HHH", 0, 4, 6 + len(names)) + names + letters,
        b"post": pack(">IIhhIIIII", 0x30000, 0, 0, 0, 0, 0, 0, 0, 0)}
    head, body, start = b"", b"", 12 + 16 * len(tables)
    for tag, data in tables.items():
        padded = data + bytes(-len(data) % 4)
        check = sum(struct.unpack(f">{len(padded) // 4}I", padded)) & 0xFFFFFFFF
        head += pack(">4sIII", tag, check, start + len(body), len(data))
        body += padded
    power = int(math.log2(len(tables)))
    return base64.b64encode(pack(">IHHHH", 0x10000, len(tables), 16 * 2 ** power, power, 16 * (len(tables) - 2 ** power)) + head + body).decode()
