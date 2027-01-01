"""Fonts (VLW with four bits per pixel instead of eight) and logos as C headers.
Needs Inter and Rubik in the font folder of this computer, the web repo next to this one and rsvg-convert, so the result
is committed.
Run: uv run --no-project --with pillow --with fonttools --with brotli tools/assets.py"""
import io, os, re, struct, subprocess, tempfile
from fontTools.pens.svgPathPen import SVGPathPen
from fontTools.ttLib import TTFont
from PIL import Image, ImageFont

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
HEAD = '#pragma once\n#include <stdint.h>\n#ifndef PROGMEM\n#define PROGMEM\n#endif\n'
total = 0
with open(os.path.join(OUT, 'fonts.h'), 'w') as f:
    f.write(HEAD)
    for name, (source, size, chars) in sets.items():
        data = vlw(source, size, chars)
        f.write(f'alignas(4) static const uint8_t font_{name}[] PROGMEM = {{{",".join(map(str, data))}}};\n')
        total += len(data)
print('fonts', total, 'bytes')

LOGO = open(os.path.join(WEB, 'logo.svg')).read()
NAME, MARK = re.findall(r'<path[^>]*? d="([^"]+)"', LOGO)
LOGO_WIDE = 107


def rubik(text, x, base, cap, gap):
    """The font of the logo, as outlines."""
    font = TTFont(os.path.join(LIB, 'Rubik-VariableFont_wght.ttf'))
    glyphs, cmap, scale = font.getGlyphSet(location={'wght': 700}), font.getBestCmap(), cap / font['OS/2'].sCapHeight
    shapes = ''
    for c in text:
        pen = SVGPathPen(glyphs)
        glyphs[cmap[ord(c)]].draw(pen)
        shapes += f'<path transform="translate({x} {base}) scale({scale} {-scale})" d="{pen.getCommands()}"/>'
        x += glyphs[cmap[ord(c)]].width * scale + gap
    return shapes


def drawn(svg, wide):
    png = subprocess.run(['rsvg-convert', '-w', str(wide * 4)], input=svg.encode(), stdout=subprocess.PIPE, check=True)
    alpha = Image.open(io.BytesIO(png.stdout)).convert('RGBA').getchannel('A')
    return alpha.resize((wide, round(wide * alpha.height / alpha.width)), Image.Resampling.LANCZOS)


def cropped(shapes, wide, high):
    alpha = drawn(f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {wide} {high}">{shapes}</svg>', wide)
    left, top, right, bottom = alpha.point(lambda v: round(v / 17)).getbbox()
    # Two pixels share a byte, and every row starts a new one.
    return alpha.crop((left, top, right + (right - left) % 2, bottom))


logos = {
    'landscape': drawn(LOGO, 272),
    'dyno': cropped(f'<path transform="translate(23 2) scale({250 / LOGO_WIDE})" d="{MARK}"/>'
                    + rubik('DYNO', 8, 75, 18, 3.5), 100, 80),
    'name': cropped(f'<path transform="scale({300 / LOGO_WIDE})" d="{NAME}"/>', 300, 62),
}
with open(os.path.join(OUT, 'logo.h'), 'w') as f:
    f.write(HEAD)
    for name, alpha in logos.items():
        f.write(f'#define LOGO_{name.upper()}_W {alpha.width}\n#define LOGO_{name.upper()}_H {alpha.height}\n')
        bits = ','.join(map(str, pack(alpha.tobytes())))
        f.write(f'alignas(4) static const uint8_t logo_{name}[] PROGMEM = {{{bits}}};\n')
        print('logo', name, alpha.size)
