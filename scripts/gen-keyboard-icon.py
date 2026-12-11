"""Draws app/assets/images/keyboard.png, the composer's toggle of a bot's reply keyboard: an outlined keyboard with three rows
of keys and a space bar. 81 x 81 white on transparent, tinted in QML with ImageView.filterColor. Drawn at 4x and scaled down.

    python3 -I scripts/gen-keyboard-icon.py app/assets/images
"""
import sys

from PIL import Image, ImageDraw

SIDE = 81
S = 4
U = SIDE * S / 100  # the drawing is in a 100-unit box
W = round(6 * U)  # the outline's stroke


def p(x, y):
    return (x * U, y * U)


def main(out):
    mask = Image.new("L", (SIDE * S, SIDE * S), 0)
    d = ImageDraw.Draw(mask)
    d.rounded_rectangle([p(6, 22), p(94, 78)], radius=10 * U, outline=255, width=W)
    # Two rows of five keys, then the space bar between two keys.
    for row, top in enumerate((32, 46)):
        for k in range(5):
            x = 17 + k * 14.5
            d.rounded_rectangle([p(x, top), p(x + 8, top + 7)], radius=2 * U, fill=255)
    d.rounded_rectangle([p(17, 60), p(25, 67)], radius=2 * U, fill=255)
    d.rounded_rectangle([p(31.5, 60), p(68.5, 67)], radius=2 * U, fill=255)
    d.rounded_rectangle([p(75, 60), p(83, 67)], radius=2 * U, fill=255)
    alpha = mask.resize((SIDE, SIDE), Image.LANCZOS)
    img = Image.new("RGBA", (SIDE, SIDE), (255, 255, 255, 0))
    img.putalpha(alpha)
    img.save(f"{out}/keyboard.png")


if __name__ == "__main__":
    main(sys.argv[1])
