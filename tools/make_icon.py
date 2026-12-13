# Draws the SLC Engine icon (the logo from the launcher) into src/slcengine.ico.
# Usage: python3 tools/make_icon.py   (needs Pillow)
from PIL import Image, ImageDraw
import os

BLUE = (52, 120, 230, 255)
DARK = (24, 28, 36, 255)

def logo(size):
    s = size * 4                      # drawn bigger, then scaled down smoothly
    im = Image.new("RGBA", (s, s), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    r = s // 8
    d.rounded_rectangle([0, 0, s - 1, s - 1], radius=r, fill=BLUE)
    m = s * 0.2
    d.rectangle([m, m, s - m, s - m], fill=DARK)
    c = s * 0.36
    d.rectangle([c, c, s - c, s - c], fill=BLUE)
    return im.resize((size, size), Image.LANCZOS)

out = os.path.join(os.path.dirname(__file__), "..", "src", "slcengine.ico")
big = logo(256)
big.save(out, format="ICO", sizes=[(256, 256), (64, 64), (48, 48), (32, 32), (16, 16)])
print("wrote", os.path.normpath(out))
