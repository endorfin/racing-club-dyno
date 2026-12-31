"""Puts a few of the drawn screens onto the picture for the README: readme.py <folder> <out>"""
import os, sys
from PIL import Image, ImageDraw

folder, out = sys.argv[1:3]
GAP, EDGE = 24, 2
ROWS = [
    ['2-ready-curve', '4-run-curve', '6-result-b'],
    ['4-run-dial', '7-table-b', '8-middle'],
]
sheet = Image.new('RGBA', (3 * 320 + 2 * GAP + 2 * EDGE, 2 * 240 + GAP + 2 * EDGE))
draw = ImageDraw.Draw(sheet)
for line, row in enumerate(ROWS):
    for column, name in enumerate(row):
        x, y = EDGE + column * (320 + GAP), EDGE + line * (240 + GAP)
        draw.rectangle((x - EDGE, y - EDGE, x + 320 + EDGE - 1, y + 240 + EDGE - 1), fill=(110, 118, 129))
        sheet.paste(Image.open(os.path.join(folder, name + '.ppm')), (x, y))
sheet.save(out, optimize=True)
