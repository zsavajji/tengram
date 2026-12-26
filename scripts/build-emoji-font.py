"""Derives HyperBerry's emoji font and the picker's one-PNG-per-code-point folder from Noto Color Emoji.

    build-emoji-font.py <NotoColorEmoji.ttf> <HyperBerryEmoji.ttf> <png folder>
"""
import io
import os
import sys

from fontTools import subset
from fontTools.ttLib import TTFont
from PIL import Image

CELL = 81  # the picker's cell image, px

# A country's flag is two code points that only GSUB makes one glyph: each gets a private code point, which app/src/core/drawable.h
# puts in the text drawn. FLAGS + 26 * first letter + second; England, Scotland and Wales (tag sequences) after them.
FLAGS = 0xF0000
NATIONS = ["gbeng", "gbsct", "gbwls"]

PPEM = 32  # the size Cascades draws emoji in body text


def flag_glyphs(font):
    cmap = font.getBestCmap()
    letters = {cmap[0x1F1E6 + i]: i for i in range(26)}
    tags = {cmap[0xE0000 + ord(c)]: c for c in "abcdefghijklmnopqrstuvwxyz"}
    flags = {}
    for lookup in font["GSUB"].table.LookupList.Lookup:
        for table in lookup.SubTable:
            table = getattr(table, "ExtSubTable", table)
            for first, ligatures in getattr(table, "ligatures", {}).items():
                for lig in ligatures:
                    if first in letters and len(lig.Component) == 1 and lig.Component[0] in letters:
                        flags[FLAGS + 26 * letters[first] + letters[lig.Component[0]]] = lig.LigGlyph
                    elif first == cmap[0x1F3F4]:
                        nation = "".join(tags.get(c, "") for c in lig.Component)
                        if nation in NATIONS:
                            flags[FLAGS + 676 + NATIONS.index(nation)] = lig.LigGlyph
    assert len(flags) >= 259 + 3, len(flags)
    return flags


def main(src, dst, pngs):
    # Cascades applies none of the font's GSUB (the original is slow and large to draw): only the glyphs the cmap
    # reaches stay, and the cmap below U+0100 (digits, #, *, space, (c), (R)) goes so text takes them from Slate Pro.
    font = TTFont(src)
    flags = flag_glyphs(font)
    for table in font["cmap"].tables:
        if table.format == 12:
            table.cmap.update(flags)
    options = subset.Options()
    options.layout_features = []
    options.drop_tables += ["GSUB", "GPOS", "GDEF"]
    options.name_IDs = ["*"]
    sub = subset.Subsetter(options)
    sub.populate(unicodes=[u for u in font.getBestCmap() if u >= 0x100])
    sub.subset(font)
    # U+20E3, the keycap's frame, is a combining mark: with no GSUB it draws over the text before it, and the system
    # has no glyph for it. It takes ZWJ's glyph, empty and zero-wide.
    for table in font["cmap"].tables:
        table.cmap[0x20E3] = table.cmap[0x200D]

    os.makedirs(pngs, exist_ok=True)
    glyphs = font["CBDT"].strikeData[0]
    for cp, name in font.getBestCmap().items():
        if name not in glyphs:
            continue
        img = Image.open(io.BytesIO(glyphs[name].imageData)).convert("RGBA")
        k = min(CELL / img.width, CELL / img.height)
        img = img.resize((max(1, round(img.width * k)), max(1, round(img.height * k))), Image.LANCZOS)
        cell = Image.new("RGBA", (CELL, CELL), (0, 0, 0, 0))
        cell.paste(img, ((CELL - img.width) // 2, (CELL - img.height) // 2))
        cell.save(os.path.join(pngs, "%x.png" % cp), optimize=True)

    (strike,) = font["CBLC"].strikes
    size = strike.bitmapSizeTable
    scale = PPEM / size.ppemX
    for bitmap in font["CBDT"].strikeData[0].values():  # format 17: small metrics + PNG
        m = bitmap.metrics
        w, h = max(1, round(m.width * scale)), max(1, round(m.height * scale))
        out = io.BytesIO()
        Image.open(io.BytesIO(bitmap.imageData)).resize((w, h), Image.LANCZOS).save(
            out, "PNG", optimize=True)
        bitmap.imageData = out.getvalue()
        m.width, m.height = w, h
        m.BearingX, m.BearingY = round(m.BearingX * scale), round(m.BearingY * scale)
        m.Advance = round(m.Advance * scale)
    size.ppemX = size.ppemY = PPEM
    for lines in (size.hori, size.vert):
        for name in ("ascender", "descender", "widthMax", "minOriginSB", "minAdvanceSB",
                     "maxBeforeBL", "minAfterBL"):
            setattr(lines, name, round(getattr(lines, name) * scale))
    font.save(dst)
    print("%s: %d glyphs, %d code points, %d ppem" % (
        dst, len(font.getGlyphOrder()), len(font.getBestCmap()), PPEM))


if __name__ == "__main__":
    main(*sys.argv[1:])
