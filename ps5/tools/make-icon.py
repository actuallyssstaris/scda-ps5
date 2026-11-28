#!/usr/bin/env python3
# scda-ps5 icon: three-lens goggles in green with an orange strap behind
# them, the two sides Sam plays. Writes ps5/sce_sys/icon0.png (512x512) and
# docs/logo.png. Needs pillow.
import os
import sys
from PIL import Image, ImageChops, ImageDraw, ImageFilter

S = 512
K = 4  # drawn big, scaled down: cheap anti-aliasing
N = S * K

GREEN_LIGHT = (168, 246, 120)
GREEN_DARK = (46, 170, 96)
ORANGE_LIGHT = (255, 178, 92)
ORANGE_DARK = (242, 104, 52)
GLASS = (12, 22, 22)


def gradient(top, bottom, angle_deg=0):
    g = Image.new("RGBA", (1, 256))
    for y in range(256):
        t = y / 255
        g.putpixel((0, y), tuple(int(a + (b - a) * t) for a, b in zip(top, bottom)) + (255,))
    g = g.resize((N, N), Image.BILINEAR)
    return g.rotate(angle_deg, resample=Image.BICUBIC) if angle_deg else g


def disc(cx, cy, r):
    m = Image.new("L", (N, N), 0)
    ImageDraw.Draw(m).ellipse((cx - r, cy - r, cx + r, cy + r), fill=255)
    return m


def ring(cx, cy, rx, ry, width, angle):
    m = Image.new("L", (N, N), 0)
    ImageDraw.Draw(m).ellipse((cx - rx, cy - ry, cx + rx, cy + ry), outline=255, width=width)
    return m.rotate(angle, center=(cx, cy), resample=Image.BICUBIC)


def shadow(img, mask, blur, strength=0.4):
    sh = mask.filter(ImageFilter.GaussianBlur(N * blur)).point(lambda v: int(v * strength))
    img.paste((0, 0, 0, 255), (int(N * 0.01), int(N * 0.018)), sh)


def draw():
    img = gradient((18, 26, 30), (32, 44, 50))
    cx, cy = N * 0.5, N * 0.53

    strap = ring(cx, cy + N * 0.02, N * 0.47, N * 0.1, int(N * 0.07), -10)
    orange = gradient(ORANGE_LIGHT, ORANGE_DARK)
    img.paste(orange, (0, 0), strap)

    # lenses: one up top, two below, the housing is the three discs grown together
    lenses = [(cx, cy - N * 0.13, N * 0.125), (cx - N * 0.135, cy + N * 0.085, N * 0.125),
              (cx + N * 0.135, cy + N * 0.085, N * 0.125)]
    housing = Image.new("L", (N, N), 0)
    for x, y, r in lenses:
        housing = ImageChops.lighter(housing, disc(x, y, r * 1.38))
    housing = ImageChops.lighter(housing, disc(cx, cy, N * 0.2))
    shadow(img, housing, 0.02)
    img.paste(gradient(GREEN_LIGHT, GREEN_DARK, angle_deg=-25), (0, 0), housing)

    # the strap's near side crosses in front, bottom right
    d = ImageDraw.Draw(img)
    for i, (x, y, r) in enumerate(lenses):
        d.ellipse((x - r, y - r, x + r, y + r), fill=GLASS)
        g = r * 0.62
        # the top lens is switched on
        glass = gradient((150, 255, 150), (40, 200, 110)) if i == 0 else gradient((64, 120, 92), (20, 56, 44))
        img.paste(glass, (0, 0), disc(x, y, g))
        h = r * 0.2
        d.ellipse((x - g * 0.5 - h, y - g * 0.5 - h, x - g * 0.5 + h, y - g * 0.5 + h), fill=(230, 255, 220))
    return img.resize((S, S), Image.LANCZOS)


if __name__ == "__main__":
    root = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..")
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(root, "ps5", "sce_sys", "icon0.png")
    icon = draw()
    icon.convert("RGB").save(out)
    os.makedirs(os.path.join(root, "docs"), exist_ok=True)
    icon.save(os.path.join(root, "docs", "logo.png"))
    print("wrote", out, "and docs/logo.png")
