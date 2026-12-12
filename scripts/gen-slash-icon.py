"""Draws app/assets/images/slash.png, the composer's key for a bot's commands: a slash inside a square with rounded corners. 81 x 81
white on transparent, tinted in QML with ImageView.filterColor. Drawn at 4x and scaled down.

    python3 -I scripts/gen-slash-icon.py app/assets/images
"""
import sys

from PIL import Image, ImageDraw

SIDE = 81
S = 4
U = SIDE * S / 100  # the drawing is in a 100-unit box
W = round(6 * U)  # the square's stroke
SLASH = round(7 * U)  # the slash's stroke


def p(x, y):
    return (x * U, y * U)


def main(out):
    mask = Image.new("L", (SIDE * S, SIDE * S), 0)
    d = ImageDraw.Draw(mask)
    d.rounded_rectangle([p(20, 20), p(80, 80)], radius=14 * U, outline=255, width=W)
    # The slash leans right; its ends are round.
    a, b = p(57, 34), p(43, 66)
    d.line([a, b], fill=255, width=SLASH)
    r = SLASH / 2
    for x, y in (a, b):
        d.ellipse([x - r, y - r, x + r, y + r], fill=255)
    alpha = mask.resize((SIDE, SIDE), Image.LANCZOS)
    img = Image.new("RGBA", (SIDE, SIDE), (255, 255, 255, 0))
    img.putalpha(alpha)
    img.save(f"{out}/slash.png")


if __name__ == "__main__":
    main(sys.argv[1])
