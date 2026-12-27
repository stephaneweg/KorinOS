#!/usr/bin/env python3
"""font.py -- data/font.bin : deux polices (Fredoka 600, Nunito 800 ; licence OFL) en champs de distance, lues par ui.cpp.

    python3 tools/korinville/font.py fredoka.woff nunito.woff [sortie]
"""
import io, os, struct, sys
import numpy as np
from fontTools.ttLib import TTFont
from PIL import Image, ImageDraw, ImageFont
from scipy.ndimage import distance_transform_edt as edt

SIZE, UP, SPREAD, AW = 40, 8, 5, 1024
CH = [c for c in range(32, 127)] + [c for c in range(0xA0, 0x100)] + [0x152, 0x153, 0x178, 0x2013, 0x2014, 0x2018, 0x2019, 0x201C, 0x201D, 0x2026, 0x2022, 0x20AC]
glyphs, tiles, metrics = [], [], []
for fi, path in enumerate(sys.argv[1:3]):
    f = TTFont(path); f.flavor = None; b = io.BytesIO(); f.save(b); b.seek(0); cm = f.getBestCmap()
    big = ImageFont.truetype(b, SIZE * UP); asc, desc = big.getmetrics(); metrics.append((asc / UP / SIZE, desc / UP / SIZE))
    for c in CH:
        if c not in cm: continue
        adv = big.getlength(chr(c)) / UP; x0, y0, x1, y1 = big.getbbox(chr(c), anchor='ls')
        if x1 <= x0 or c in (32, 0xA0): glyphs.append((fi, c, 0, 0, 0, 0, 0, 0, adv)); tiles.append(None); continue
        P = SPREAD * UP; X0 = (x0 // UP) * UP - P; Y0 = (y0 // UP) * UP - P; W = -(-(x1 - X0 + P) // UP); H = -(-(y1 - Y0 + P) // UP)
        im = Image.new('L', (W * UP, H * UP)); ImageDraw.Draw(im).text((-X0, -Y0), chr(c), 255, big, anchor='ls'); a = np.array(im) > 127
        d = (edt(a) - edt(~a)) / UP; d = d.reshape(H, UP, W, UP).mean((1, 3)); t = np.clip(128 + d / SPREAD * 127, 0, 255).astype(np.uint8)
        glyphs.append((fi, c, 0, 0, W, H, X0 / UP, Y0 / UP, adv)); tiles.append(t)
order = sorted([i for i in range(len(tiles)) if tiles[i] is not None], key=lambda i: -tiles[i].shape[0]); x = y = rh = 0; pos = {}
for i in order:
    h, w = tiles[i].shape
    if x + w > AW: x = 0; y += rh; rh = 0
    pos[i] = (x, y); x += w; rh = max(rh, h)
AH = 256
while AH < y + rh: AH *= 2
A = np.zeros((AH, AW), np.uint8)
for i, (px, py) in pos.items(): h, w = tiles[i].shape; A[py:py + h, px:px + w] = tiles[i]
out = sys.argv[3] if len(sys.argv) > 3 else os.path.join(os.path.dirname(os.path.abspath(__file__)), '../../src/apps/korinville/data/font.bin')
with open(out, 'wb') as f:
    f.write(b'KVF1' + struct.pack('<5I', AW, AH, len(glyphs), SIZE, SPREAD) + struct.pack('<4f', *metrics[0], *metrics[1]))
    for i, g in enumerate(glyphs): px, py = pos.get(i, (0, 0)); f.write(struct.pack('<IIHHHHfff', g[0], g[1], px, py, g[4], g[5], g[6], g[7], g[8]))
    f.write(A.tobytes())
print(out, len(glyphs), 'glyphes', AW, AH)
