#!/usr/bin/env -S uv run --script
#
# Copyright (c) 2026 luke8086
# Distributed under the terms of MIT License
#
# File: mkfonts.py - Convert BDF fonts to C
#
# /// script
# requires-python = ">=3.10"
# dependencies = ["bdfparser==2.2.0"]
# ///
#

from bdfparser import Font

from mkwcwidth import get_utf8_libc


CELL_WIDTH = 8
CELL_HEIGHT = 14

# https://www.unicode.org/Public/UCD/latest/ucd/Blocks.txt
RANGES = [
    (0x0020, 0x007E), # Basic Latin (printable)
    (0x0080, 0x00FF), # Latin-1 Supplement
    (0x0100, 0x017F), # Latin Extended-A
    (0x0180, 0x024F), # Latin Extended-B
    (0x0250, 0x02AF), # IPA Extensions
    (0x02B0, 0x02FF), # Spacing Modifier Letters
    (0x0370, 0x03FF), # Greek and Coptic
    (0x0400, 0x04FF), # Cyrillic
    (0x0500, 0x052F), # Cyrillic Supplement
    (0x0590, 0x05FF), # Hebrew
    (0x1C80, 0x1C8F), # Cyrillic Extended-C
    (0x1D00, 0x1D7F), # Phonetic Extensions
    (0x1D80, 0x1DBF), # Phonetic Extensions Supplement
    (0x1E00, 0x1EFF), # Latin Extended Additional
    (0x1F00, 0x1FFF), # Greek Extended
    (0x2000, 0x206F), # General Punctuation
    (0x2070, 0x209F), # Superscripts and Subscripts
    (0x20A0, 0x20CF), # Currency Symbols
    (0x2100, 0x214F), # Letterlike Symbols
    (0x2150, 0x218F), # Number Forms
    (0x2190, 0x21FF), # Arrows
    (0x2200, 0x22FF), # Mathematical Operators
    (0x2300, 0x23FF), # Miscellaneous Technical
    (0x2400, 0x243F), # Control Pictures
    (0x2440, 0x245F), # Optical Character Recognition
    (0x2460, 0x24FF), # Enclosed Alphanumerics
    (0x2500, 0x257F), # Box Drawing
    (0x2580, 0x259F), # Block Elements
    (0x25A0, 0x25FF), # Geometric Shapes
    (0x2600, 0x26FF), # Miscellaneous Symbols
    (0x2700, 0x27BF), # Dingbats
    (0x27C0, 0x27EF), # Miscellaneous Mathematical Symbols-A
    (0x27F0, 0x27FF), # Supplemental Arrows-A
    (0x2800, 0x28FF), # Braille Patterns
    (0x2900, 0x297F), # Supplemental Arrows-B
    (0x2980, 0x29FF), # Miscellaneous Mathematical Symbols-B
    (0x2A00, 0x2AFF), # Supplemental Mathematical Operators
    (0x2B00, 0x2BFF), # Miscellaneous Symbols and Arrows
    (0x2C60, 0x2C7F), # Latin Extended-C
    (0x2E00, 0x2E7F), # Supplemental Punctuation
    (0xA640, 0xA69F), # Cyrillic Extended-B
    (0xA720, 0xA7FF), # Latin Extended-D
    (0xAB30, 0xAB6F), # Latin Extended-E
    (0xE0A0, 0xE0A2), # Private Use Area: Powerline
    (0xE0B0, 0xE0B3), # Private Use Area: Powerline
    (0xFFF0, 0xFFFF), # Specials
    (0x1F000, 0x1F02F), # Mahjong Tiles
    (0x1F0A0, 0x1F0FF), # Playing Cards
    (0x1F100, 0x1F1FF), # Enclosed Alphanumeric Supplement
    (0x1F300, 0x1F5FF), # Miscellaneous Symbols and Pictographs
    (0x1F600, 0x1F64F), # Emoticons
    (0x1F680, 0x1F6FF), # Transport and Map Symbols
    (0x1F780, 0x1F7FF), # Geometric Shapes Extended
    (0x1F900, 0x1F9FF), # Supplemental Symbols and Pictographs
    (0x1FA70, 0x1FAFF), # Symbols and Pictographs Extended-A
    (0x1FBC5, 0x1FBCA), # Legacy Computing: stick figures, up arrowhead
    (0x1FBF0, 0x1FBF9), # Legacy Computing: segmented digits
]

FONTS = [
    {
        "name": "terminus",
        "bdf_path": "vendor/terminus/ter-u14n.bdf",
        "target_path": "vendor/terminus/ter-u14n.h",
        "glyph_width": CELL_WIDTH,
        "bounding_box": (CELL_WIDTH, CELL_HEIGHT, 0, -2),
    },
    {
        "name": "terminus_bold",
        "bdf_path": "vendor/terminus/ter-u14b.bdf",
        "target_path": "vendor/terminus/ter-u14b.h",
        "glyph_width": CELL_WIDTH,
        "bounding_box": (CELL_WIDTH, CELL_HEIGHT, 0, -2),
    },
    {
        "name": "mona",
        "bdf_path": "vendor/mona/Mona12Emoji.bdf",
        "target_path": "vendor/mona/mona12em.h",
        "glyph_width": 12,
        "bounding_box": (2 * CELL_WIDTH, CELL_HEIGHT, -2, -3),
    },
    {
        "name": "fixed_8x13",
        "bdf_path": "vendor/fixed/8x13.bdf",
        "target_path": "vendor/fixed/8x13.h",
        "glyph_width": CELL_WIDTH,
        "bounding_box": (CELL_WIDTH, CELL_HEIGHT, 0, -2),
        "aux_for": ["terminus"],
    },
    {
        "name": "unifont",
        "bdf_path": "vendor/unifont/unifont-15.1.05.bdf",
        "target_path": "vendor/unifont/unifont.h",
        "glyph_width": CELL_WIDTH,
        "bounding_box": (CELL_WIDTH, CELL_HEIGHT, 0, -2),
        "aux_for": ["terminus", "fixed_8x13"],
    },
    {
        "name": "fixed_6x13",
        "bdf_path": "vendor/fixed/6x13.bdf",
        "target_path": "vendor/fixed/6x13.h",
        "glyph_width": 6,
        "bounding_box": (CELL_WIDTH, CELL_HEIGHT, -1, -2),
        "aux_for": ["terminus", "fixed_8x13", "unifont"],
    },
    {
        "name": "fixed_6x12",
        "bdf_path": "vendor/fixed/6x12.bdf",
        "target_path": "vendor/fixed/6x12.h",
        "glyph_width": 6,
        "bounding_box": (CELL_WIDTH, CELL_HEIGHT, -1, -3),
        "aux_for": ["terminus", "fixed_8x13", "unifont", "fixed_6x13"],
    },
    {
        "name": "cozette",
        "bdf_path": "vendor/cozette/cozette.bdf",
        "target_path": "vendor/cozette/cozette.h",
        "glyph_width": 6,
        "bounding_box": (CELL_WIDTH, CELL_HEIGHT, -1, -3),
        "aux_for": ["terminus", "fixed_8x13", "unifont", "fixed_6x13", "fixed_6x12"],
    },
]


def load_bdf(path, glyph_width, bounding_box):
    glyphs = {}

    for glyph in Font(path).iterglyphs():
        code = glyph.cp()

        if code < 0 or glyph.meta["dwx0"] != glyph_width:
            continue

        bitmap = glyph.draw(-1, bounding_box)

        if glyph.draw(1).todata(0).count("1") != bitmap.todata(0).count("1"):
            continue

        rows = bitmap.bytepad().todata(1)
        data = [int(row[i:i + 8], 2) for row in rows for i in range(0, len(row), 8)]

        glyphs[code] = data

    return glyphs


def format_table(ctype, name, values, per_line, fmt):
    lines = ["static const %s far %s[%d] = {" % (ctype, name, len(values))]

    for i in range(0, len(values), per_line):
        lines.append("    " + ", ".join(fmt % v for v in values[i:i + per_line]) + ",")

    return "\n".join(lines) + "\n};\n"


def write_font(path, name, glyphs):
    codes = sorted(glyphs)
    data = [b for c in codes for b in glyphs[c]]

    with open(path, "w") as f:
        f.write("/* Generated by tools/mkfonts.py */\n\n")
        f.write(format_table("uint32_t", "font_%s_codes" % name, codes, 8, "0x%05x"))
        f.write("\n")
        f.write(format_table("uint8_t", "font_%s_glyphs" % name, data, 12, "0x%02x"))


def in_ranges(code, ranges):
    return any(lo <= code <= hi for lo, hi in ranges)


def main():
    libc = get_utf8_libc()
    loaded = {}

    for font in FONTS:
        glyphs = load_bdf(font["bdf_path"], font["glyph_width"], font["bounding_box"])

        if "aux_for" in font:
            glyphs = {code: data for code, data in glyphs.items()
                      if not any(code in loaded[name] for name in font["aux_for"])}

        glyphs = {code: data for code, data in glyphs.items()
                  if in_ranges(code, RANGES)
                  and libc.wcwidth(chr(code)) != 0}

        loaded[font["name"]] = glyphs
        write_font(font["target_path"], font["name"], glyphs)


if __name__ == "__main__":
    main()
