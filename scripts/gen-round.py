"""Draws the Round look's images (circle, pill, pill_s, card_round_*, quote*, corner, with .amd slice files) into
app/assets/images/. Cascades 10.3 has no corner radius and no clipping mask, so every round shape is an image tinted
with ImageView.filterColor: white on transparent, drawn at 4x as a mask and scaled down (only the alpha is scaled).
Run in the image fetch-emoji.sh builds:
    docker run --rm -v "$PWD:/src" hyperberry-font python -I /src/scripts/gen-round.py /src/app/assets/images
"""
import sys

from PIL import Image, ImageChops, ImageDraw

S = 4  # supersampling
# The cards' corner. A one-line card is ~56 px tall on the Classic and a nine-slice can't be shorter than its two
# margins: 28 at most. MessageCard::kRoundCardR is the same number.
CARD_R = 28
# The corners on the tail's side inside a run of one person's cards (MessageCard::kJoinR is the same number).
JOIN_R = 8
QUOTE_R = 4  # the reply box's corners


def save(mask, out, name):
    """The mask (drawn at 4x) as a white image with its alpha."""
    size = (mask.width // S, mask.height // S)
    img = Image.new("RGBA", size, (255, 255, 255, 0))
    img.putalpha(mask.resize(size, Image.LANCZOS))
    img.save(f"{out}/{name}.png")


def amd(out, name, margins):
    with open(f"{out}/{name}.amd", "w") as f:
        f.write(f'#RimCascadesAssetMetaData version=1.0\nsource: "{name}.png"\nsliceMargins: {margins}\n')


def rounded(size, radius, corners=(True, True, True, True)):
    """A mask of a square with the radius on the corners that are True: top left, top right, bottom right, bottom left."""
    mask = Image.new("L", (size * S, size * S), 0)
    ImageDraw.Draw(mask).rounded_rectangle((0, 0, size * S - 1, size * S - 1), radius * S, 255, corners=corners)
    return mask


def box(w, h, radius, corners=(True, True, True, True)):
    """rounded() for a w x h image."""
    mask = Image.new("L", (w * S, h * S), 0)
    if radius:
        ImageDraw.Draw(mask).rounded_rectangle((0, 0, w * S - 1, h * S - 1), radius * S, 255, corners=corners)
    else:
        ImageDraw.Draw(mask).rectangle((0, 0, w * S - 1, h * S - 1), 255)
    return mask


def quote(out):
    for suffix, r in (("", QUOTE_R), ("_sq", 0)):
        save(box(12, 12, r), out, "quote" + suffix)
        amd(out, "quote" + suffix, f"{QUOTE_R} {QUOTE_R} {QUOTE_R} {QUOTE_R}")
        save(box(6, 12, r, (True, False, False, True)), out, "quote_bar" + suffix)
        amd(out, "quote_bar" + suffix, f"{QUOTE_R} 1 {QUOTE_R} {QUOTE_R}")


def corner():
    """The top left corner's mask: everything but the quarter disc whose centre is the image's bottom right."""
    size = 64
    mask = Image.new("L", (size * S, size * S), 255)
    ImageDraw.Draw(mask).ellipse((0, 0, 2 * size * S - 1, 2 * size * S - 1), 0)
    return mask


def main(out):
    mask = Image.new("L", (256 * S, 256 * S), 0)
    ImageDraw.Draw(mask).ellipse((0, 0, 256 * S - 1, 256 * S - 1), 255)
    save(mask, out, "circle")

    # 42 and not 40: the middle slice is 2 px, so the stretch has something to repeat. pill_s is for what is too short
    # for pill's 40 px of ends (the unread count, about 29 px tall).
    save(rounded(42, 20), out, "pill")
    amd(out, "pill", "20 20 20 20")
    save(rounded(30, 14), out, "pill_s")
    amd(out, "pill_s", "14 14 14 14")

    # The card has a square corner at the tail: l bottom left (theirs), r bottom right (ours).
    m = f"{CARD_R} {CARD_R} {CARD_R} {CARD_R}"
    save(rounded(2 * CARD_R + 4, CARD_R, (True, True, True, False)), out, "card_round_l")
    amd(out, "card_round_l", m)
    save(rounded(2 * CARD_R + 4, CARD_R, (True, True, False, True)), out, "card_round_r")
    amd(out, "card_round_r", m)
    # A run's cards: first (the oldest: the tail's bottom corner small), mid (both small), last (the newest: the top one
    # small over the tail's square corner). Each is the overlap of the big corners and the small ones.
    runs = {
        "card_round_r_first": ((True, True, False, True), (False, False, True, False)),
        "card_round_r_mid": ((True, False, False, True), (False, True, True, False)),
        "card_round_r_last": ((True, False, False, True), (False, True, False, False)),
        "card_round_l_first": ((True, True, True, False), (False, False, False, True)),
        "card_round_l_mid": ((False, True, True, False), (True, False, False, True)),
        "card_round_l_last": ((False, True, True, False), (True, False, False, False)),
    }
    for name, (big, small) in runs.items():
        size = 2 * CARD_R + 4
        save(ImageChops.darker(rounded(size, CARD_R, big), rounded(size, JOIN_R, small)), out, name)
        amd(out, name, m)

    save(corner(), out, "corner")
    quote(out)


if __name__ == "__main__":
    main(sys.argv[1])
