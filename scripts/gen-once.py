"""Draws app/assets/images/once.png, what a view-once photo or video shows in its bubble, as Telegram for Android: grey with white
specks, a flame in a disc, and a "1" with its ring in a chip at the top left. Nothing of the picture is in it. 2:1, as MediaBubble
sets the bubble's height. Drawn at 2x and scaled down.

    python3 -I scripts/gen-once.py app/assets/images
"""
import math
import random
import sys

from PIL import Image, ImageDraw, ImageFont

W, H = 900, 450
S = 2


def curve(points, steps=40):
    """Cubic Bezier segments through points: start, then (control, control, end) each."""
    out = []
    at = points[0]
    for i in range(1, len(points), 3):
        a, b, c = points[i:i + 3]
        for k in range(steps):
            t = k / steps
            u = 1 - t
            out.append(tuple(u**3 * at[j] + 3 * u * u * t * a[j] + 3 * u * t * t * b[j] + t**3 * c[j] for j in (0, 1)))
        at = c
    return out


def main(out):
    w, h = W * S, H * S
    img = Image.new("RGB", (w, h))
    d = ImageDraw.Draw(img)
    for y in range(h):  # lighter towards the top
        g = round(0xCC - 0x12 * y / h)
        d.line([(0, y), (w, y)], fill=(g, g, g))
    rnd = random.Random(1)
    for _ in range(350):
        x, y, r = rnd.uniform(0, w), rnd.uniform(0, h), rnd.uniform(1.2, 3.2) * S
        g = rnd.randint(0xE4, 0xFF)
        d.ellipse([x - r, y - r, x + r, y + r], fill=(g, g, g))

    disc, chip = (0x9A,) * 3, (0x9E,) * 3
    cx, cy, r = w / 2, h / 2, 76 * S
    d.ellipse([cx - r, cy - r, cx + r, cy + r], fill=disc)
    # The flame, in a box 100 wide and 130 high around the disc's centre.
    flame = [(46, 0), (54, 26), (100, 44), (100, 84), (100, 112), (78, 130), (50, 130), (22, 130), (0, 112), (0, 82),
             (0, 62), (8, 46), (18, 34), (20, 46), (26, 52), (34, 52), (46, 48), (38, 22), (46, 0)]
    k = 0.62 * S
    d.polygon([(cx + (x - 50) * k, cy + (y - 68) * k) for x, y in curve(flame)], fill="white")

    x0, y0, x1, y1 = 18 * S, 18 * S, 128 * S, 74 * S
    d.rounded_rectangle([x0, y0, x1, y1], radius=(y1 - y0) / 2, fill=chip)
    # The ring, open at the top right with an arrow head.
    rx, ry, rr, t = x0 + 34 * S, (y0 + y1) / 2 + S, 14 * S, 4 * S
    d.arc([rx - rr, ry - rr, rx + rr, ry + rr], start=-15, end=-80 + 360, fill="white", width=t)
    a = math.radians(-80)
    tx, ty = rx + (rr - t / 2) * math.cos(a), ry + (rr - t / 2) * math.sin(a)
    d.polygon([(tx - 1 * S, ty - 9 * S), (tx - 1 * S, ty + 9 * S), (tx + 11 * S, ty)], fill="white")
    font = ImageFont.truetype("/System/Library/Fonts/Supplemental/Arial Bold.ttf", 38 * S)
    d.text((x0 + 76 * S, (y0 + y1) / 2), "1", font=font, fill="white", anchor="mm")

    img.resize((W, H), Image.LANCZOS).save(f"{out}/once.png", optimize=True)


if __name__ == "__main__":
    main(sys.argv[1])
