"""Turns pictures into what NetCE can show: 16 colors each, two pixels per byte, compressed.

An image is 16 colors of 2 bytes, then packets until width / 2 * height bytes are complete. A first byte n
below 128 is followed by n + 1 bytes to copy. Otherwise n - 125 bytes repeat earlier ones of the same image, and
2 bytes say how far back.

A large image is the same with 208 colors and one byte per pixel. It fills the whole page area, so NetCE can write it
straight to the screen. The bytes are palette entries, of which 0 is the page color.
"""
import io
import struct

try:
    from PIL import Image
except ImportError:
    Image = None  # Pages then have no images.

MIN_MATCH, MAX_MATCH = 3, 130
TRIES = 16
LARGE_W, LARGE_H = 320, 196  # The page area, VIEWPORT_H in config.h.
LARGE_COLORS, FIRST_COLOR = 208, 48  # As in images.h.


def color(r, g, b):
    """The display's 5-6-5 bits, in the calculator's order: the lowest green bit comes first."""
    green = (g * 63 + 127) // 255
    return (green & 1) << 15 | (r * 31 + 127) // 255 << 10 | green >> 1 << 5 | (b * 31 + 127) // 255


def read_screen(file):
    """Returns NetCE's screen as a PNG. file gives its palette, then the pixels as web.c packs them."""
    colors, pixels = [], bytearray()
    for value, in struct.iter_unpack("<H", file.read(512)):
        colors += ((value >> 10 & 31) * 255 // 31, ((value >> 5 & 31) << 1 | value >> 15) * 255 // 63, (value & 31) * 255 // 31)
    while len(pixels) < 320 * 240:
        color, count = file.read(1), 1
        if color >= b"\xc0":
            color, count = file.read(1), color[0] - 0xC0
        if not color or not count:
            raise ValueError("incomplete screen")
        pixels += color * count
    image = Image.frombytes("P", (320, 240), bytes(pixels[:320 * 240]))
    image.putpalette(colors)
    out = io.BytesIO()
    image.convert("RGB").save(out, "PNG")
    return out.getvalue()


def compress(data, reach=65535):
    """reach is how far back the repeated bytes may be."""
    out, literals = bytearray(), bytearray()
    seen = {}

    def flush():
        for i in range(0, len(literals), 128):
            part = literals[i:i + 128]
            out.append(len(part) - 1)
            out.extend(part)
        literals.clear()

    i = 0
    while i < len(data):
        best, distance = 0, 0
        for start in reversed(seen.get(data[i:i + 3], [])[-TRIES:]):
            if i - start > reach:
                break
            n = MIN_MATCH
            while n < MAX_MATCH and i + n < len(data) and data[start + n] == data[i + n]:
                n += 1
            if n > best:
                best, distance = n, i - start
        # A short match in the middle of other bytes saves nothing.
        step = best if best > MIN_MATCH or (best and not literals) else 1
        if step > 1:
            flush()
            out.append(best + 125)
            out.extend(distance.to_bytes(2, "little"))
        else:
            literals.append(data[i])
        for j in range(i, min(i + step, len(data) - 2)):
            seen.setdefault(data[j:j + 3], []).append(j)
        i += step
    flush()
    return bytes(out)


def palette(picture, count):
    values = (picture.getpalette() or [])[:count * 3]
    values += [0] * (count * 3 - len(values))
    return b"".join(color(*values[i:i + 3]).to_bytes(2, "little") for i in range(0, count * 3, 3))


def encode_large(png):
    picture = Image.open(io.BytesIO(png)).convert("RGB")
    picture = picture.quantize(LARGE_COLORS, method=Image.Quantize.MEDIANCUT, kmeans=2)  # Dithering would double the size.
    area = Image.new("L", (LARGE_W, LARGE_H), 0)
    pixels = Image.frombytes("L", picture.size, bytes(n + FIRST_COLOR for n in picture.tobytes()))
    area.paste(pixels, ((LARGE_W - picture.width) // 2, (LARGE_H - picture.height) // 2))
    return palette(picture, LARGE_COLORS) + compress(area.tobytes())


def encode_view(png, before):
    """Returns the data and its colors. Each picture uses the half of the palette that the one before didn't.

    NetCE draws it over that one while it arrives, and both must have the right colors then.
    """
    half = LARGE_COLORS // 2
    picture = Image.open(io.BytesIO(png)).convert("RGB").resize((LARGE_W, LARGE_H))  # Chrome may round differently.
    picture = picture.quantize(half, method=Image.Quantize.MEDIANCUT, kmeans=2)
    old = before or bytes(half * 4)
    first = half if before and before[-1:] == b"\0" else 0  # The mark says which half was used.
    new = palette(picture, half)
    colors = old[:half * 2] + new if first else new + old[half * 2:half * 4]
    return colors + compress(bytes(n + FIRST_COLOR + first for n in picture.tobytes())), colors + (b"\1" if first else b"\0")


def encode(picture):
    few = picture.quantize(16, method=Image.Quantize.MEDIANCUT, kmeans=2)
    pixels = picture.quantize(palette=few, dither=Image.Dither.FLOYDSTEINBERG).tobytes()
    return palette(few, 16) + compress(bytes((pixels[i] & 15) << 4 | pixels[i + 1] & 15 for i in range(0, len(pixels), 2)))


def encode_sheets(sheets, boxes):
    """Returns the data of one image after the other. boxes are their places in the pictures. Their widths are even."""
    sheets = [Image.open(io.BytesIO(png)).convert("RGB") for png in sheets]
    for b in boxes:
        yield encode(sheets[b["page"]].crop((b["x"], b["y"], b["x"] + b["w"], b["y"] + b["h"])))
