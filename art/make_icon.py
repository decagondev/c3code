"""Generates c3code's icon (art/icon_*.png and src/app.ico) procedurally.

Mark: a dark rounded tile with a thick orange "C" and three bars leaving its
opening - parallel threads. Small sizes are drawn separately with heavier
strokes and fewer details instead of being shrunk from the large master.
"""
import math
from PIL import Image, ImageDraw, ImageFilter

ACCENT_A = (240, 152, 112)   # top of the C gradient
ACCENT_B = (201, 100, 70)    # bottom
TILE_TOP = (48, 50, 57)
TILE_BOT = (22, 23, 27)
BAR = (236, 237, 240)

def vgradient(w, h, top, bot):
    g = Image.new("RGBA", (w, h))
    px = g.load()
    for y in range(h):
        t = y / max(1, h - 1)
        c = tuple(int(top[i] + (bot[i] - top[i]) * t) for i in range(3)) + (255,)
        for x in range(w):
            px[x, y] = c
    return g

def render(size):
    ss = 8 if size <= 64 else 4                     # supersampling factor
    W = size * ss
    small = size <= 24
    img = Image.new("RGBA", (W, W), (0, 0, 0, 0))

    # tile
    inset = 0 if small else W * 0.035
    radius = W * (0.20 if small else 0.225)
    tile_mask = Image.new("L", (W, W), 0)
    ImageDraw.Draw(tile_mask).rounded_rectangle([inset, inset, W - inset - 1, W - inset - 1], radius, fill=255)
    img.paste(vgradient(W, W, TILE_TOP, TILE_BOT), (0, 0), tile_mask)

    if not small:
        # inner edge highlight that fades out towards the middle
        import numpy as np
        hl = Image.new("L", (W, W), 0)
        ImageDraw.Draw(hl).rounded_rectangle([inset, inset, W - inset - 1, W - inset - 1], radius,
                                             outline=255, width=max(1, int(W * 0.006)))
        a = np.asarray(hl, dtype=np.float32)
        fade = np.clip(1.0 - (np.arange(W, dtype=np.float32) - inset) / (W * 0.55), 0, 1)[:, None]
        a = (a * fade * 0.35).astype(np.uint8)
        img.paste((255, 255, 255, 255), (0, 0), Image.fromarray(a, "L"))

    # the C: an open arc with round caps, mouth to the right
    if small:
        cx, r, stroke, a0, a1 = W * 0.40, W * 0.30, W * 0.20, 50, 310
    else:
        cx, r, stroke, a0, a1 = W * 0.41, W * 0.265, W * 0.125, 52, 308
    cy = W * 0.5
    cmask = Image.new("L", (W, W), 0)
    d = ImageDraw.Draw(cmask)
    d.arc([cx - r, cy - r, cx + r, cy + r], a0, a1, fill=255, width=int(stroke))   # clockwise a0 -> a1
    rr = r - stroke / 2                                                             # stroke centre line
    for ang in (a0, a1):
        x = cx + rr * math.cos(math.radians(ang))
        y = cy + rr * math.sin(math.radians(ang))
        d.ellipse([x - stroke / 2, y - stroke / 2, x + stroke / 2, y + stroke / 2], fill=255)
    img.paste(vgradient(W, W, ACCENT_A, ACCENT_B), (0, 0), cmask)

    # thread bars: the outer two sit beside the C, the middle one comes out of its mouth
    if small:
        bh = W * 0.15
        bars = [(-0.17, W * 0.66, W * 0.90, BAR), (0.17, W * 0.66, W * 0.90, BAR)]
    else:
        bh = W * 0.072
        bars = [(-0.15, W * 0.65,  W * 0.85,  BAR),
                (0.0,   W * 0.515, W * 0.815, BAR),
                (0.15,  W * 0.65,  W * 0.85,  BAR)]
    for dy, x0, x1, col in bars:
        y = cy + dy * W
        m = Image.new("L", (W, W), 0)
        ImageDraw.Draw(m).rounded_rectangle([x0, y - bh / 2, x1, y + bh / 2], bh / 2, fill=255)
        img.paste(col + (255,), (0, 0), m)

    img = Image.composite(img, Image.new("RGBA", (W, W), (0, 0, 0, 0)), tile_mask)
    return img.resize((size, size), Image.LANCZOS)

if __name__ == "__main__":
    import os
    here = os.path.dirname(os.path.abspath(__file__))
    sizes = [16, 20, 24, 32, 40, 48, 64, 96, 128, 256]
    frames = {s: render(s) for s in sizes}
    for s in (16, 32, 48, 256):
        frames[s].save(os.path.join(here, f"icon_{s}.png"))
    render(1024).save(os.path.join(here, "icon_1024.png"))
    big = frames[256]
    big.save(os.path.join(here, "..", "src", "app.ico"), format="ICO",
             sizes=[(s, s) for s in sizes], append_images=[frames[s] for s in sizes if s != 256])
    # preview sheet on light and dark backgrounds
    sheet = Image.new("RGBA", (40 + sum(s + 24 for s in sizes), 2 * 300), (245, 245, 247, 255))
    ImageDraw.Draw(sheet).rectangle([0, 300, sheet.width, 600], fill=(32, 33, 36, 255))
    x = 20
    for s in sizes:
        for row in (0, 300):
            sheet.paste(frames[s], (x, row + 150 - s // 2), frames[s])
        x += s + 24
    sheet.save(os.path.join(here, "preview.png"))
    print("ok")
