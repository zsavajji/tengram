"""Draws the menu icons the system has none for, into app/assets/images/: folder_action.png (Chat folders, a chat's Folders…,
Edit folders: an outlined folder with its tab at the top left), up_action.png and down_action.png (Move up, Move down: an arrow)
and reorder_action.png (Reorder folders, Reorder pinned chats: three bars, the grip a row is dragged by). Each 81 x 81 white on
transparent, as the other action icons. Drawn at 4x and scaled down.

    python3 -I scripts/gen-menu-icons.py app/assets/images
"""
import sys

from PIL import Image, ImageDraw

SIDE = 81
S = 4
U = SIDE * S / 100  # the drawings are in a 100-unit box
W = round(6 * U)  # the stroke


def p(x, y):
    return (x * U, y * U)


def line(d, points):
    """A stroke through the points with round ends and joints."""
    d.line([p(*q) for q in points], fill=255, width=W, joint="curve")
    for x, y in (points[0], points[-1]):
        d.ellipse([p(x, y)[0] - W / 2, p(x, y)[1] - W / 2, p(x, y)[0] + W / 2, p(x, y)[1] + W / 2], fill=255)


def folder(d):
    # The tab first, then the body over it: the body's inside is cleared, so only the tab's top shows above it.
    d.rounded_rectangle([p(16, 24), p(52, 50)], radius=7 * U, outline=255, width=W)
    d.rounded_rectangle([p(16, 34), p(84, 76)], radius=8 * U, fill=0)
    d.rounded_rectangle([p(16, 34), p(84, 76)], radius=8 * U, outline=255, width=W)


def arrow(d, up):
    tip, tail = (24, 76) if up else (76, 24)
    head = tip + (22 if up else -22)
    line(d, [(50, tail), (50, tip)])
    line(d, [(28, head), (50, tip), (72, head)])


def bars(d):
    for y in (30, 50, 70):
        line(d, [(22, y), (78, y)])


def save(out, name, draw):
    mask = Image.new("L", (SIDE * S, SIDE * S), 0)
    draw(ImageDraw.Draw(mask))
    img = Image.new("RGBA", (SIDE, SIDE), (255, 255, 255, 0))
    img.putalpha(mask.resize((SIDE, SIDE), Image.LANCZOS))
    img.save(f"{out}/{name}.png")


def main(out):
    save(out, "folder_action", folder)
    save(out, "up_action", lambda d: arrow(d, True))
    save(out, "down_action", lambda d: arrow(d, False))
    save(out, "reorder_action", bars)


if __name__ == "__main__":
    main(sys.argv[1])
