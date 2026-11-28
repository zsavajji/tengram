"""Draws the Round look's images into app/assets/images/ (Settings > Appearance > Shape, the user's ask, 2026-11-19):
Cascades 10.3 has no corner radius and no clipping mask, so every round shape is an image tinted with
ImageView.filterColor, as the cards' and the call screen's are.

  circle.png    a 256 x 256 white disc: the tiles' colour, the buttons, the carousel's pencil and cross.
  pill.png      a 42 x 42 white rounded square, radius 20, with pill.amd (sliceMargins 20): the toggles and chips,
                nine-sliced so the ends stay round at any width. 42 and not 40: the middle slice is 2 px, not none,
                so the stretch has something to repeat.
  pill_s.png    a 30 x 30 white rounded square, radius 14, with pill_s.amd (sliceMargins 14): pill.png for what is too short
                for its 40 px of ends, the chat list's unread count (about 29 px tall).
  card_round_l.png, card_round_r.png, and their .amd   a 60 x 60 white card with a CARD_R px radius on three corners and
                none on the fourth, the one at the tail (l: bottom left, theirs; r: bottom right, ours), sliceMargins CARD_R.
                MessageCard puts them in place of card.png in Round mode.
  card_round_{l,r}_{first,mid,last}.png, and their .amd   the same card for a run of one person's cards, JOIN_R px on the
                tail's side where a neighbour of the run is: first (the run's oldest: the tail's bottom corner), mid (both) and
                last (the newest: the top one, over the tail's square corner). MessageCard::fillFoot picks them.
  quote.png, quote_bar.png, and their .amd   the reply box in a card (MessageCard::makeQuote; the user, 2026-11-20: 4 px
                round edges): a 12 x 12 white rounded square, radius QUOTE_R, sliceMargins QUOTE_R, tinted with the list's quoteTint;
                and its accent bar, 6 x 12 white with the left corners rounded the same, sliceMargins QUOTE_R 1 QUOTE_R QUOTE_R (left
                right top bottom), drawn 5 px wide so the slices meet. quote_sq.png and quote_bar_sq.png are the square twins, for
                the Square shape.
  corner.png    a 64 x 64 mask for a picture's corner (the user, 2026-11-19: the photo and video bubbles had square corners):
                white outside a quarter circle of radius 64 centred at the bottom right, transparent inside, so it is the
                top left corner. MediaBubble scales it to the radius, turns it by 90, 180 and 270 degrees for the others and
                tints it with what is behind the corner (the card's colour, or the page's): Cascades can't clip a picture.

They're white on transparent. Each is drawn at 4x as a mask and scaled down, so the edge is anti-aliased, and only the
alpha is scaled: the colour is white everywhere, so nothing bleeds into the edge. Run by hand when the look changes,
in the image fetch-emoji.sh builds:
    docker run --rm -v "$PWD:/src" hyperberry-font python -I /src/scripts/gen-round.py /src/app/assets/images
"""
import sys

from PIL import Image, ImageChops, ImageDraw

S = 4  # supersampling
# The cards' corner (20 until the user asked for rounder, 2026-11-19). A one-line card is ~56 px tall on the Classic and a
# nine-slice can't be shorter than its two margins: 28 at most. MessageCard::kRoundCardR is the same number.
CARD_R = 28
# The corners on the tail's side inside a run of one person's cards, which share a tail (MessageCard::kJoinR is the same number).
JOIN_R = 8
QUOTE_R = 4  # the reply box's corners (MessageCard::makeQuote)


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

    save(rounded(42, 20), out, "pill")
    amd(out, "pill", "20 20 20 20")
    save(rounded(30, 14), out, "pill_s")
    amd(out, "pill_s", "14 14 14 14")

    m = f"{CARD_R} {CARD_R} {CARD_R} {CARD_R}"
    save(rounded(2 * CARD_R + 4, CARD_R, (True, True, True, False)), out, "card_round_l")
    amd(out, "card_round_l", m)
    save(rounded(2 * CARD_R + 4, CARD_R, (True, True, False, True)), out, "card_round_r")
    amd(out, "card_round_r", m)
    # A run's cards: first (the oldest: the tail's bottom corner small), mid (both small), last (the newest: the top one
    # small over the tail's square corner). Each is two masks' overlap: the big corners and the small ones.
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
