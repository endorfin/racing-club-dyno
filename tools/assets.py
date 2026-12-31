"""Fonts as C headers (VLW with four bits per pixel instead of eight).
Needs Inter in the font folder of this computer and the web repo next to this one, so the result is committed.
Run: uv run --no-project --with pillow --with fonttools --with brotli tools/assets.py"""
import os, struct, tempfile
from fontTools.ttLib import TTFont
from PIL import ImageFont

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
WEB = os.path.join(ROOT, '..', 'web', 'public')
OUT = os.path.join(ROOT, 'firmware', 'dyno', 'src')
LIB = os.path.expanduser('~/Library/Fonts')
if not os.path.exists(os.path.join(LIB, 'Inter-VariableFont_opsz,wght.ttf')):
    LIB = '/Library/Fonts'

# LovyanGFX searches the glyphs, so they must be sorted.
LATIN = [c for c in list(range(0x21, 0x7F)) + list(range(0xA1, 0x180)) if c != 0xAD] + [0x2013]
only = lambda text: sorted({ord(c) for c in text if c != ' '})
DIGITS = only('0123456789,:+-.')
VALUES = only('0123456789,:+-–±/%skmh')
# LovyanGFX unpacks a whole glyph onto the stack, and the main loop of the board has 8 KB for everything.
GLYPH_MAX = 4096
tmp = tempfile.mkdtemp()


def chivo(weight):
    path = os.path.join(tmp, f'chivo-{weight}.ttf')
    font = TTFont(os.path.join(WEB, 'fonts', f'chivo-mono-v9-latin-{weight}.woff2'))
    font.flavor = None
    font.save(path)
    return path, None


def inter(weight, italic=False):
    name = 'Inter-Italic-VariableFont_opsz,wght.ttf' if italic else 'Inter-VariableFont_opsz,wght.ttf'
    return os.path.join(LIB, name), weight


def pack(values):
    levels = [round(v / 17) for v in values] + [0] * (len(values) % 2)
    return bytes(levels[i] << 4 | levels[i + 1] for i in range(0, len(levels), 2))


def vlw(source, size, chars):
    path, weight = source
    cmap = TTFont(path).getBestCmap()
    font = ImageFont.truetype(path, size)
    if weight:
        axes = font.get_variation_axes()
        font.set_variation_by_axes(
            [weight if a['maximum'] >= 900 else max(a['minimum'], min(a['maximum'], size)) for a in axes])
    ascent, descent = font.getmetrics()
    head, bits, count = b'', b'', 0
    for c in chars:
        if c not in cmap:
            continue
        mask, (ox, oy) = font.getmask2(chr(c), mode='L', anchor='ls')
        w, h = mask.size
        if w * h > GLYPH_MAX:
            raise SystemExit(f'{chr(c)!r} at {size} px takes {w * h} bytes of the stack')
        head += struct.pack('>7i', c, h, w, round(font.getlength(chr(c))), -oy, ox, 0)
        bits += bytes(mask)
        count += 1
    return struct.pack('>6i', count, 11, size, 0, ascent, descent) + head + pack(bits)


bold = chivo('700')
sets = {
    'title18': (inter(700, True), 18, only('ABCDEFGHIJKLMNOPQRSTUVWXYZÄÖÜ')),
    'info18': (bold, 18, LATIN),
    'name20': (inter(700), 20, LATIN),
    'label13': (inter(600), 13, LATIN),
    'label15': (inter(600), 15, LATIN),
    'label22': (inter(600), 22, LATIN),
    'value20': (bold, 20, VALUES),
    'time34': (bold, 34, list(range(0x21, 0x7F))),
    'time50': (bold, 50, DIGITS),
    'time60': (bold, 60, DIGITS),
}
total = 0
with open(os.path.join(OUT, 'fonts.h'), 'w') as f:
    f.write('#pragma once\n#include <stdint.h>\n#ifndef PROGMEM\n#define PROGMEM\n#endif\n')
    for name, (source, size, chars) in sets.items():
        data = vlw(source, size, chars)
        f.write(f'alignas(4) static const uint8_t font_{name}[] PROGMEM = {{{",".join(map(str, data))}}};\n')
        total += len(data)
print('fonts', total, 'bytes')
