#!/usr/bin/env python3
"""Cyrillic capitals for the on-screen bitmap fonts: writes firmware/src/boards/touch349/gadget/CyrFont.h.

    python3 tools/cyrillic_font.py

Three sets: the 5x7 VFD dot matrix and the 8x8 C64 and Amiga fonts. Letters that look like Latin ones (А В Е К М Н О Р С
Т Х, and З = 3) are copied from the font itself, so they match it exactly; the rest are drawn below. Lower case is shown
as upper case (Vfd.cpp, ThemeFonts.cpp). In the VFD font Ё and Й are Е and И with an accent row above the glyph, the way
the Turkish letters were; the 8x8 fonts have them as glyphs of their own.
"""
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
GADGET = ROOT / "firmware/src/boards/touch349/gadget"

LATIN_TWINS = {"А": "A", "В": "B", "Е": "E", "К": "K", "М": "M", "Н": "H", "О": "O", "Р": "P", "С": "C", "Т": "T",
               "Х": "X", "З": "3"}

# 5 columns x 7 rows, '#' = lit.
VFD = {
    "Б": "##### #.... #.... ####. #...# #...# ####.",
    "Г": "##### #.... #.... #.... #.... #.... #....",
    "Д": ".#### .#..# .#..# .#..# .#..# ##### #...#",
    "Ж": "#.#.# #.#.# #.#.# .###. #.#.# #.#.# #.#.#",
    "З": ".###. #...# ....# ..##. ....# #...# .###.",
    "И": "#...# #...# #..## #.#.# ##..# #...# #...#",
    "Л": ".#### .#..# .#..# .#..# .#..# .#..# #...#",
    "П": "##### #...# #...# #...# #...# #...# #...#",
    "У": "#...# #...# #...# .#### ....# #...# .###.",
    "Ф": "..#.. .###. #.#.# #.#.# #.#.# .###. ..#..",
    "Ц": "#..#. #..#. #..#. #..#. #..#. ##### ....#",
    "Ч": "#...# #...# #...# .#### ....# ....# ....#",
    "Ш": "#.#.# #.#.# #.#.# #.#.# #.#.# #.#.# #####",
    "Щ": "#.#.# #.#.# #.#.# #.#.# #.#.# ##### ....#",
    "Ъ": "##... .#... .#... .###. .#..# .#..# .###.",
    "Ы": "#...# #...# #...# ###.# #.#.# #.#.# ###.#",
    "Ь": "#.... #.... #.... ####. #...# #...# ####.",
    "Э": ".###. #...# ....# ..### ....# #...# .###.",
    "Ю": "#..#. #.#.# #.#.# ###.# #.#.# #.#.# #..#.",
    "Я": ".#### #...# #...# .#### ..#.# .#..# #...#",
}

# 8 columns x 8 rows (the last column and row stay dark, as in the fonts). C64 is round, Amiga square: AMIGA only lists
# the letters that differ.
C64 = {
    "Б": "#######. ##...... ##...... ######.. ##...##. ##...##. ######.. ........",
    "Г": "#######. ##...... ##...... ##...... ##...... ##...... ##...... ........",
    "Д": "..####.. .##.##.. .##.##.. .##.##.. .##.##.. #######. ##...##. ........",
    "Ё": ".##.##.. ........ #######. ##...... #####... ##...... #######. ........",
    "Ж": "#..#..#. ##.#.##. .#####.. ..###... .#####.. ##.#.##. #..#..#. ........",
    "И": "##...##. ##...##. ##..###. ##.####. ####.##. ###..##. ##...##. ........",
    "Й": ".#...#.. ..###... ##...##. ##..###. ##.####. ####.##. ###..##. ........",
    "Л": "..#####. .##..##. .##..##. .##..##. .##..##. .##..##. ##...##. ........",
    "П": "#######. ##...##. ##...##. ##...##. ##...##. ##...##. ##...##. ........",
    "У": "##...##. ##...##. ##...##. .######. .....##. ##...##. .#####.. ........",
    "Ф": "...#.... .#####.. ##.#.##. ##.#.##. ##.#.##. .#####.. ...#.... ........",
    "Ц": "##..##.. ##..##.. ##..##.. ##..##.. ##..##.. #######. .....##. ........",
    "Ч": "##...##. ##...##. ##...##. .######. .....##. .....##. .....##. ........",
    "Ш": "##.#.##. ##.#.##. ##.#.##. ##.#.##. ##.#.##. ##.#.##. #######. ........",
    "Щ": "##.#.##. ##.#.##. ##.#.##. ##.#.##. ##.#.##. #######. .....##. ........",
    "Ъ": "###..... .##..... .##..... .#####.. .##..##. .##..##. .#####.. ........",
    "Ы": "##...##. ##...##. ##...##. ####.##. ##.#.##. ##.#.##. ####.##. ........",
    "Ь": "##...... ##...... ##...... ######.. ##...##. ##...##. ######.. ........",
    "Э": ".#####.. ##...##. .....##. ..#####. .....##. ##...##. .#####.. ........",
    "Ю": "##..##.. ##.#..#. ##.#..#. ####..#. ##.#..#. ##.#..#. ##..##.. ........",
    "Я": ".######. ##...##. ##...##. .######. ..##.##. .##..##. ##...##. ........",
}
AMIGA = dict(C64)
AMIGA.update({
    "Б": "#######. ##...... ##...... #######. ##...##. ##...##. #######. ........",
    "У": "##...##. ##...##. ##...##. #######. .....##. .....##. #######. ........",
    "Ъ": "###..... .##..... .##..... .######. .##..##. .##..##. .######. ........",
    "Ь": "##...... ##...... ##...... #######. ##...##. ##...##. #######. ........",
    "Э": "#######. .....##. .....##. ..#####. .....##. .....##. #######. ........",
    "Ю": "##.####. ##.#..#. ##.#..#. ####..#. ##.#..#. ##.#..#. ##.####. ........",
    "Я": "#######. ##...##. ##...##. #######. ..##.##. .##..##. ##...##. ........",
})

ALPHABET = "АБВГДЕЁЖЗИЙКЛМНОПРСТУФХЦЧШЩЪЫЬЭЮЯ"


def parse_table(text, start, row_count):
    sec = text[text.index(start):]
    sec = sec[:sec.index("};")]
    return {int(m.group(1), 16): [int(x, 16) for x in m.group(2).split(",")][:row_count]
            for m in re.finditer(r"\{ 0x([0-9A-Fa-f]+), \{ ([^}]*) \}", sec)}


def bits(art, width):
    rows = art.split()
    out = []
    for r in rows:
        assert len(r) == width, (art, r)
        v = 0
        for c in r:
            v = v * 2 + (c == "#")
        out.append(v)
    return out


def build(drawn, latin, width, rows, skip=""):
    glyphs = []
    for ch in ALPHABET:
        if ch in skip:
            continue
        if ch in drawn:
            g = bits(drawn[ch], width)
        else:
            g = latin[ord(LATIN_TWINS[ch])]
        assert len(g) == rows, ch
        glyphs.append((ord(ch), g, ch))
    return glyphs


def emit(name, glyphs, rows):
    lines = [f"static const CyrGlyph{rows} {name}[] = {{"]
    for cp, g, ch in glyphs:
        lines.append(f"  {{ 0x{cp:04X}, {{ {', '.join(f'0x{v:02X}' for v in g)} }} }},  // {ch}")
    lines.append("};")
    return "\n".join(lines)


def main():
    vfd_latin = parse_table((GADGET / "VfdFont.h").read_text(), "VFD_GLYPHS[]", 7)
    theme = (GADGET / "ThemeFonts.h").read_text()
    c64_latin = parse_table(theme, "c64_glyphs[]", 8)
    amiga_latin = parse_table(theme, "amiga_glyphs[]", 8)

    vfd = build(VFD, vfd_latin, 5, 7, skip="ЁЙ")  # accents in Vfd.cpp
    c64 = build(C64, c64_latin, 8, 8)
    amiga = build(AMIGA, amiga_latin, 8, 8)

    out = [
        "// Generated by tools/cyrillic_font.py. Do not edit.",
        "// Cyrillic capitals for the bitmap fonts: VFD 5x7 (bit 4 = leftmost column) and C64 / Amiga 8x8 (bit 7 = left).",
        "#pragma once",
        "#include <stdint.h>",
        "struct CyrGlyph7 { uint16_t cp; uint8_t rows[7]; };",
        "struct CyrGlyph8 { uint16_t cp; uint8_t rows[8]; };",
        emit("CYR_VFD", vfd, 7),
        emit("CYR_C64", c64, 8),
        emit("CYR_AMIGA", amiga, 8),
        "",
    ]
    (GADGET / "CyrFont.h").write_text("\n".join(out))
    print(f"CyrFont.h: {len(vfd)} VFD, {len(c64)} C64, {len(amiga)} Amiga glyphs")


if __name__ == "__main__":
    main()
