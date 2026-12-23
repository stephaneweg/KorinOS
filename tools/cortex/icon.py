"""icon.py -- l'icône de Cortex (/apps/cortex.app/icon.rgba) : le dessin « cortex » de tools/icons/art.py, celui de la
famille bureautique, rendu en PNG puis mis au format de Korin par tools/craft/icon_rgba.py.
    python3 -E -P tools/cortex/icon.py <icone.png> [<icone.ico>]
Avec <icone.ico> : aussi l'icône de Cortex.exe sous Windows (16 à 256 pixels ; tools/cortex/build.sh, WIN=1).
"""
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "icons"))

import numpy as np
from PIL import Image

from build import master
from iconlib import reduce_to

a = np.asarray(reduce_to(master("cortex", False), 512)).astype(float)
if a.max() <= 1.01:
    a = a * 255
alpha = a[..., 3:]
rgb = np.where(alpha > 0, a[..., :3] * 255 / np.maximum(alpha, 1), 0)  # (le rendu est en alpha prémultiplié)
icon = Image.fromarray(np.clip(np.concatenate([rgb, alpha], 2), 0, 255).astype(np.uint8), "RGBA")
icon.save(sys.argv[1])
if len(sys.argv) > 2:
    icon.save(sys.argv[2], sizes=[(16, 16), (20, 20), (24, 24), (32, 32), (40, 40), (48, 48), (64, 64), (128, 128), (256, 256)])
