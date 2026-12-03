"""Draws the launcher icon (assets/skyshriek_100.png): the bird, mid-shriek.
Run from the repository root: python3 assets/make_icon.py"""
from PIL import Image

ART = """
....KKKKKK.........
..KKYYYYYYKK.......
.KYYYYYYWWWWK......
.KYYYYYYWWKWK......
KYYYYYYYWWKWOOOOO.W
KYYOOOOYYWWWOOOOO.W
KYYOOOOYYYYYRRR..W.
KYYOOOOYYYYKRRR..W.
.KYKKKKYYYK.OOOO..W
..KKYYYYKK..OOOO..W
....KKKK...........
"""
COLORS = {
    "K": (24, 26, 44), "Y": (255, 214, 64), "W": (255, 255, 255),
    "O": (245, 140, 40), "R": (230, 70, 60),
}
CELL = 5
rows = ART.strip().split("\n")
img = Image.new("RGBA", (100, 100), (0, 0, 0, 0))
for y in range(100):  # a round patch of sky behind the bird
    for x in range(100):
        if (x - 49.5) ** 2 + (y - 49.5) ** 2 <= 49 ** 2:
            img.putpixel((x, y), (90, 168, 236, 255))
ox = (100 - len(rows[0]) * CELL) // 2
oy = (100 - len(rows) * CELL) // 2
for y, row in enumerate(rows):
    for x, ch in enumerate(row):
        if ch in COLORS:
            for py in range(CELL):
                for px in range(CELL):
                    img.putpixel((ox + x * CELL + px, oy + y * CELL + py),
                                 COLORS[ch] + (255,))
img.save("assets/skyshriek_100.png")
