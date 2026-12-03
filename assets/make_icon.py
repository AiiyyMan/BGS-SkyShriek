"""Draws the icons: assets/skyshriek_100.png for the launcher menu and
store/icon.png (256x256) for the app store. The bird, mid-shriek.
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
rows = ART.strip().split("\n")


def draw(size, path):
    cell = size // 20
    img = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    r = size / 2 - 0.5
    for y in range(size):  # a round patch of sky behind the bird
        for x in range(size):
            if (x - r) ** 2 + (y - r) ** 2 <= (r - 0.5) ** 2:
                img.putpixel((x, y), (90, 168, 236, 255))
    ox = (size - len(rows[0]) * cell) // 2
    oy = (size - len(rows) * cell) // 2
    for y, row in enumerate(rows):
        for x, ch in enumerate(row):
            if ch in COLORS:
                for py in range(cell):
                    for px in range(cell):
                        img.putpixel((ox + x * cell + px, oy + y * cell + py),
                                     COLORS[ch] + (255,))
    img.save(path)


draw(100, "assets/skyshriek_100.png")
draw(256, "store/icon.png")
