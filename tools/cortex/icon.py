"""icon.py -- l'icône de Cortex pour Korin (/apps/cortex.app/icon.rgba) : un carré arrondi bleu nuit et un petit
graphe de notes liées (des nœuds et leurs liens, celui du centre plus gros), la mémoire partagée des humains et des
agents. Dessinée ici (PIL), puis mise au format de Korin par tools/craft/icon_rgba.py.
    python3 -E -P tools/cortex/icon.py <icone.png> [<icone.ico>]
Avec <icone.ico> : aussi l'icône de Cortex.exe sous Windows (16 à 256 pixels ; tools/cortex/build.sh, WIN=1).
"""
import sys

from PIL import Image, ImageDraw

S = 512
K = 4  # (suréchantillonnage : des bords lisses)
im = Image.new("RGBA", (S * K, S * K), (0, 0, 0, 0))
d = ImageDraw.Draw(im)


def z(*v):
    return tuple(x * K for x in v)


d.rounded_rectangle(z(16, 16, S - 16, S - 16), radius=110 * K, fill=(0x1d, 0x2a, 0x4a, 255), outline=(0x2e, 0x3f, 0x6b, 255), width=6 * K)
nodes = [(256, 250, 46), (140, 150, 28), (378, 138, 30), (122, 352, 30), (392, 340, 26), (262, 410, 24), (250, 112, 20)]
links = [(0, 1), (0, 2), (0, 3), (0, 4), (0, 5), (1, 6), (6, 2), (3, 5), (4, 5), (1, 3)]
for a, b in links:
    (x1, y1, _), (x2, y2, _) = nodes[a], nodes[b]
    d.line(z(x1, y1, x2, y2), fill=(0x7f, 0xa6, 0xf0, 255), width=14 * K)
for i, (x, y, r) in enumerate(nodes):
    fill = (0xf2, 0xb8, 0x4b, 255) if i == 0 else (0xe8, 0xef, 0xfc, 255)
    d.ellipse(z(x - r, y - r, x + r, y + r), fill=fill, outline=(0x1d, 0x2a, 0x4a, 255), width=6 * K)
icon = im.resize((S, S), Image.LANCZOS)
icon.save(sys.argv[1])
if len(sys.argv) > 2:
    icon.save(sys.argv[2], sizes=[(16, 16), (20, 20), (24, 24), (32, 32), (40, 40), (48, 48), (64, 64), (128, 128), (256, 256)])
