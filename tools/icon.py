#!/usr/bin/env python3
"""The app's icon: an open handheld with the companion's page on its lower screen (our own drawing).
   tools/icon.py   writes app/images/icon.png (256x256, the tile) and store/icon.png (32x32, the Store)"""
import os
from PIL import Image, ImageDraw
HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
im = Image.new("RGBA", (32, 32), (0, 0, 0, 0))
d = ImageDraw.Draw(im)
INK, BODY, LIGHT, SCREEN, GRASS, PLATE, EDGE, PAPER, LINE, RED = "#17161c", "#7a56c0", "#a07ae6", "#8ed0f0", "#56bf6b", "#f0b429", "#ffe68a", "#fff6dc", "#8a8374", "#ff3b4a"
d.rounded_rectangle((3, 1, 28, 15), 2, INK); d.rounded_rectangle((4, 2, 27, 14), 1, BODY); d.line((5, 2, 26, 2), LIGHT)
d.rectangle((8, 4, 23, 13), INK); d.rectangle((9, 5, 22, 12), SCREEN); d.rectangle((9, 10, 22, 12), GRASS)
d.rectangle((17, 7, 18, 9), PAPER); d.point((16, 9), PAPER)
d.rounded_rectangle((3, 16, 28, 30), 2, INK); d.rounded_rectangle((4, 17, 27, 29), 1, BODY); d.line((5, 17, 26, 17), LIGHT)
d.rectangle((8, 18, 23, 28), INK); d.rectangle((9, 19, 22, 27), PLATE); d.line((9, 19, 22, 19), EDGE)
d.rectangle((11, 20, 20, 26), PAPER)
for y in (21, 23, 25): d.line((14, y, 19, y), LINE); d.point((12, y), RED)
im.save(os.path.join(HERE, "store", "icon.png"))
im.resize((256, 256), Image.NEAREST).save(os.path.join(HERE, "app", "images", "icon.png"))
