"""Draws the composer's selection popup icons. The dialog service scales the 72 px icons
down and does no tinting, so use the same grey as the native selection actions.

    python3 -I scripts/gen-format-icons.py app/assets/images
"""
import sys

from PIL import Image, ImageDraw

SIDE = 72
S = 8
U = SIDE * S / 60  # the drawing is in a 60-unit box, a glyph 38 tall as the stock ones
GREY = (71, 71, 71)
W = 5.5  # stroke


class Pen:
    def __init__(self):
        self.mask = Image.new("L", (SIDE * S, SIDE * S), 0)
        self.d = ImageDraw.Draw(self.mask)

    def line(self, *points, width=W):
        p = [(x * U, y * U) for x, y in points]
        self.d.line(p, fill=255, width=round(width * U), joint="curve")
        r = width * U / 2
        for x, y in (p[0], p[-1]):
            self.d.ellipse([x - r, y - r, x + r, y + r], fill=255)

    def arc(self, x, y, r, start, end, width=W):
        o = r + width / 2
        self.d.arc([(x - o) * U, (y - o) * U, (x + o) * U, (y + o) * U], start, end, fill=255, width=round(width * U))

    def bowl(self, x0, y0, x1, y1, r, fill):
        self.d.rounded_rectangle([x0 * U, y0 * U, x1 * U, y1 * U], r * U, fill=fill, corners=(False, True, True, False))

    def save(self, path):
        img = Image.new("RGBA", (SIDE, SIDE), GREY + (0,))
        img.putalpha(self.mask.resize((SIDE, SIDE), Image.LANCZOS))
        img.save(path)


def main(out):
    p = Pen()
    p.bowl(17, 11, 41, 31, 9.5, 255)
    p.bowl(17, 28, 44, 49, 10, 255)
    p.bowl(24.5, 17, 33.5, 25.5, 4, 0)
    p.bowl(24.5, 33.5, 36, 43, 4.5, 0)
    p.save(out + "/format_bold.png")
    p = Pen()
    p.line((24, 13.5), (42, 13.5), width=5)
    p.line((18, 46.5), (36, 46.5), width=5)
    p.line((34, 13.5), (26, 46.5))
    p.save(out + "/format_italic.png")
    p = Pen()
    p.line((16, 39), (30, 10), (44, 39), width=5)
    p.line((21.5, 29.5), (38.5, 29.5), width=4.5)
    p.line((13, 49), (47, 49), width=5)
    p.save(out + "/format_menu.png")
    p = Pen()
    p.arc(30, 21.2, 8.8, 90, 335)
    p.arc(30, 38.8, 8.8, 270, 155)
    p.d.rectangle([9 * U, 24.9 * U, 51 * U, 35.1 * U], fill=0)
    p.line((12, 30), (48, 30), width=4.5)
    p.save(out + "/format_strike.png")
    p = Pen()
    p.line((18, 19), (7, 30), (18, 41), width=5)
    p.line((42, 19), (53, 30), (42, 41), width=5)
    p.line((34.5, 13), (25.5, 47), width=4.5)
    p.save(out + "/format_mono.png")
    p = Pen()
    p.line((30, 13), (13, 30), (30, 47))
    p.line((13, 30), (47, 30))
    p.save(out + "/format_back.png")
    # Spoiler, an eye with a slash through it.
    p = Pen()
    p.arc(30, 43, 26, 209, 331, width=4)
    p.arc(30, 17, 26, 29, 151, width=4)
    p.d.ellipse([23 * U, 23 * U, 37 * U, 37 * U], fill=255)
    p.d.line([16 * U, 10 * U, 49 * U, 49 * U], fill=0, width=round(9 * U))
    p.line((15, 13), (44, 48), width=4.5)
    p.save(out + "/format_spoiler.png")
    # Link, two rounded links sharing a centre stroke.
    p = Pen()
    p.arc(18, 30, 8, 90, 270, width=4.5)
    p.arc(42, 30, 8, 270, 90, width=4.5)
    for y in (22, 38):
        p.line((18, y), (26, y), width=4.5)
        p.line((34, y), (42, y), width=4.5)
    p.line((21, 30), (39, 30), width=4.5)
    p.mask = p.mask.rotate(45, resample=Image.BICUBIC)
    p.save(out + "/format_link.png")


if __name__ == "__main__":
    main(sys.argv[1])
