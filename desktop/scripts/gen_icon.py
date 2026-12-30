"""Draws the GL-browser mark (a globe that reads as a G) into icon.ico. Needs Pillow; run it only if the mark changes."""
import math
import pathlib

from PIL import Image, ImageChops, ImageDraw

TOP, BOTTOM = (28, 26, 43), (12, 11, 20)
WHITE, LILAC = (255, 255, 255), (181, 160, 254)


def ramp(size, a, b, diagonal):
    k = 64
    img = Image.new("RGB", (k, k))
    img.putdata([tuple(round(p + (q - p) * t) for p, q in zip(a, b))
                 for y in range(k) for x in range(k)
                 for t in [(x + y) / (2 * k - 2) if diagonal else y / (k - 1)]])
    return img.resize((size, size), Image.BICUBIC)


def icon(size):
    n = size * 8
    s = n / 100
    # Small sizes get a thicker, larger mark so it stays legible.
    stroke, r = (11, 33) if size <= 24 else (9, 31) if size <= 48 else (8, 29)
    mark, tile = Image.new("L", (n, n)), Image.new("L", (n, n))
    pen = ImageDraw.Draw(mark)

    def trace(points):
        for x, y in points:
            w = stroke / 2
            pen.ellipse([(x - w) * s, (y - w) * s, (x + w) * s, (y + w) * s], fill=255)

    steps = [i / 600 for i in range(601)]
    trace((50 + r * math.cos(a), 50 + r * math.sin(a)) for a in (-math.pi / 4 - t * 1.75 * math.pi for t in steps))
    trace((50 + (r - t * r), 50) for t in steps)
    if size > 16:  # the meridian would only blur the smallest one
        trace((50 - r * .42 * math.sin(math.pi * t), 50 - r * math.cos(math.pi * t)) for t in steps)
    ImageDraw.Draw(tile).rounded_rectangle([0, 0, n - 1, n - 1], 24 * s, fill=255)
    out = ramp(n, TOP, BOTTOM, False)
    out.paste(ramp(n, WHITE, LILAC, True), mask=ImageChops.multiply(mark, tile))
    out.putalpha(tile)
    return out.resize((size, size), Image.LANCZOS)


if __name__ == "__main__":
    sizes = [16, 20, 24, 32, 40, 48, 64, 256]
    images = [icon(s) for s in sizes]
    images[-1].save(pathlib.Path(__file__).parent.parent / "icon.ico", sizes=[(s, s) for s in sizes],
                    append_images=images[:-1])
