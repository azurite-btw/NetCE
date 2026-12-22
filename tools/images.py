"""Turns pictures into what NetCE can show: 16 colors each, two pixels per byte, compressed.

An image is 16 colors of 2 bytes, then packets until width / 2 * height bytes are complete. A first byte n
below 128 is followed by n + 1 bytes to copy. Otherwise n - 125 bytes repeat earlier ones of the same image, and
2 bytes say how far back.
"""
import io

try:
    from PIL import Image
except ImportError:
    Image = None  # Pages then have no images.

MIN_MATCH, MAX_MATCH = 3, 130
TRIES = 16


def color(r, g, b):
    """The display's 5-6-5 bits, in the calculator's order: the lowest green bit comes first."""
    green = (g * 63 + 127) // 255
    return (green & 1) << 15 | (r * 31 + 127) // 255 << 10 | green >> 1 << 5 | (b * 31 + 127) // 255


def compress(data):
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


def encode(picture):
    few = picture.quantize(16, method=Image.Quantize.MEDIANCUT, kmeans=2)
    pixels = picture.quantize(palette=few, dither=Image.Dither.FLOYDSTEINBERG).tobytes()
    values = (few.getpalette() or [])[:48]
    values += [0] * (48 - len(values))
    colors = b"".join(color(*values[i:i + 3]).to_bytes(2, "little") for i in range(0, 48, 3))
    return colors + compress(bytes((pixels[i] & 15) << 4 | pixels[i + 1] & 15 for i in range(0, len(pixels), 2)))


def encode_sheets(sheets, boxes):
    """Returns the data of one image after the other. boxes are their places in the pictures. Their widths are even."""
    sheets = [Image.open(io.BytesIO(png)).convert("RGB") for png in sheets]
    for b in boxes:
        yield encode(sheets[b["page"]].crop((b["x"], b["y"], b["x"] + b["w"], b["y"] + b["h"])))
