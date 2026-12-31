"""Puts the drawn screens onto one picture: sheet.py <folder> <out>"""
import glob, os, sys
from PIL import Image

folder, out = sys.argv[1:3]
paths = sorted(glob.glob(os.path.join(folder, '*.ppm')))
columns = 4
lines = -(-len(paths) // columns)
sheet = Image.new('RGB', (columns * 328 + 8, lines * 248 + 8), (110, 110, 110))
for i, path in enumerate(paths):
    sheet.paste(Image.open(path), (i % columns * 328 + 8, i // columns * 248 + 8))
sheet.save(out)
