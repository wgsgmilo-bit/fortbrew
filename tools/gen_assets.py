#!/usr/bin/env python3
"""Generate Fortbrew icon and banner images (original artwork, drawn in code)."""
import os
from PIL import Image, ImageDraw, ImageFont

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ICON_DIR = os.path.join(ROOT, "assets", "icon")
BANNER_DIR = os.path.join(ROOT, "assets", "banner")
os.makedirs(ICON_DIR, exist_ok=True)
os.makedirs(BANNER_DIR, exist_ok=True)


def font(size):
    try:
        return ImageFont.load_default(size=size)
    except TypeError:
        return ImageFont.load_default()


def lerp(a, b, t):
    return tuple(int(a[i] + (b[i] - a[i]) * t) for i in range(3))


def draw_icon(size):
    img = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    r = max(4, size // 6)
    top = (28, 18, 66)
    bot = (10, 110, 120)
    for y in range(size):
        col = lerp(top, bot, y / max(1, size - 1))
        d.line([(0, y), (size, y)], fill=col + (255,))
    mask = Image.new("L", (size, size), 0)
    ImageDraw.Draw(mask).rounded_rectangle([0, 0, size - 1, size - 1], radius=r, fill=255)
    img.putalpha(mask)
    d = ImageDraw.Draw(img)
    # storm ring
    ring = (255, 208, 64, 255)
    m = max(2, size // 16)
    d.ellipse([m, m, size - 1 - m, size - 1 - m], outline=ring, width=max(2, size // 24))
    # lightning bolt
    s = size
    bolt = [(0.56 * s, 0.14 * s), (0.34 * s, 0.55 * s), (0.49 * s, 0.55 * s),
            (0.42 * s, 0.86 * s), (0.68 * s, 0.44 * s), (0.52 * s, 0.44 * s), (0.62 * s, 0.14 * s)]
    d.polygon(bolt, fill=(255, 220, 96, 255), outline=(60, 30, 10, 255))
    # letters
    f = font(max(10, int(size * 0.34)))
    txt = "FB"
    bb = d.textbbox((0, 0), txt, font=f, stroke_width=max(1, size // 48))
    tw, th = bb[2] - bb[0], bb[3] - bb[1]
    x = (s - tw) // 2 - bb[0]
    y = int(s * 0.60) - th // 2 - bb[1]
    d.text((x, y), txt, font=f, fill=(255, 240, 200, 255), stroke_width=max(1, size // 40), stroke_fill=(20, 12, 30, 255))
    return img.convert("RGB")


def draw_banner(w, h, big=False):
    img = Image.new("RGB", (w, h), (12, 16, 40))
    d = ImageDraw.Draw(img)
    # sky
    sky_top = (22, 14, 58)
    sky_mid = (56, 36, 112)
    sky_bot = (238, 132, 72)
    for y in range(h):
        t = y / max(1, h - 1)
        if t < 0.6:
            col = lerp(sky_top, sky_mid, t / 0.6)
        else:
            col = lerp(sky_mid, sky_bot, (t - 0.6) / 0.4)
        d.line([(0, y), (w, y)], fill=col)
    u = h / 128.0
    # storm cloud band
    for i, (cx, cy, rx, ry) in enumerate([(30, 26, 34, 11), (86, 20, 38, 13), (150, 25, 36, 11), (212, 20, 40, 12), (250, 30, 24, 9)]):
        d.ellipse([(cx - rx) * u * (w / 256.0), (cy - ry) * u, (cx + rx) * u * (w / 256.0), (cy + ry) * u], fill=(42, 30, 74))
    # distant hill
    d.polygon([(0, 98 * u), (60 * u * (w / 256.0), 86 * u), (130 * u * (w / 256.0), 95 * u), (200 * u * (w / 256.0), 84 * u), (w, 96 * u), (w, h), (0, h)], fill=(24, 64, 62))
    # ground
    gy = 100 * u
    d.rectangle([0, gy, w, h], fill=(32, 96, 56))
    d.rectangle([0, gy, w, gy + 2 * u], fill=(70, 150, 84))
    sx = w / 256.0
    # house silhouettes
    for (hx, hw, hh) in [(18, 34, 28), (198, 36, 34)]:
        x0, x1 = hx * sx, (hx + hw) * sx
        base = gy + 6 * u
        d.rectangle([x0, base - hh * u, x1, base], fill=(54, 40, 74))
        d.polygon([(x0 - 4 * sx, base - hh * u), ((x0 + x1) / 2, base - (hh + 16) * u), (x1 + 4 * sx, base - hh * u)], fill=(120, 46, 66))
        for k in range(1, hw // 12):
            wx = x0 + k * 12 * sx
            d.rectangle([wx, base - hh * u + 6 * u, wx + 6 * sx, base - hh * u + 14 * u], fill=(255, 206, 92))
    # hero block figure
    hx = 116 * sx
    hy = 70 * u
    bw, bh = 18 * sx, 16 * u
    d.rectangle([hx - 16 * sx, hy + 50 * u, hx - 6 * sx, hy + 70 * u], fill=(48, 60, 92))  # legs
    d.rectangle([hx + 6 * sx, hy + 50 * u, hx + 16 * sx, hy + 70 * u], fill=(48, 60, 92))
    d.rectangle([hx - 15 * sx, hy + 22 * u, hx + 15 * sx, hy + 52 * u], fill=(214, 176, 86))  # torso
    d.rectangle([hx - 15 * sx, hy + 22 * u, hx - 6 * sx, hy + 42 * u], fill=(120, 150, 66))  # vest
    d.rectangle([hx - 15 * sx, hy, hx + 15 * sx, hy + 22 * u], fill=(240, 196, 150))  # head
    d.rectangle([hx - 17 * sx, hy - 6 * u, hx + 17 * sx, hy + 5 * u], fill=(150, 110, 54))  # hair
    d.rectangle([hx + 15 * sx, hy + 26 * u, hx + 40 * sx, hy + 33 * u], fill=(88, 96, 120))  # rifle
    d.rectangle([hx + 34 * sx, hy + 29 * u, hx + 42 * sx, hy + 38 * u], fill=(70, 76, 96))
    # storm ring outline
    d.ellipse([w * 0.5 - 64 * sx, gy - 34 * u, w * 0.5 + 64 * sx, gy + 14 * u], outline=(168, 96, 255), width=max(1, int(2 * u)))
    # title text
    fs = int(h * (0.33 if not big else 0.30))
    f = font(fs)
    title = "FORTBREW"
    sw = max(2, int(h / 48))
    bb = d.textbbox((0, 0), title, font=f, stroke_width=sw)
    tw = bb[2] - bb[0]
    tx = (w - tw) // 2 - bb[0]
    ty = int(h * 0.055) - bb[1] if not big else int(h * 0.06) - bb[1]
    d.text((tx, ty), title, font=f, fill=(255, 214, 84), stroke_width=sw, stroke_fill=(34, 18, 44))
    sub = "HOMEBREW BATTLE ROYALE"
    fs2 = int(h * 0.105)
    f2 = font(fs2)
    bb2 = d.textbbox((0, 0), sub, font=f2)
    tw2 = bb2[2] - bb2[0]
    d.text(((w - tw2) // 2 - bb2[0], int(h * 0.40) - bb2[1]), sub, font=f2, fill=(240, 244, 255), stroke_width=max(1, sw - 1), stroke_fill=(20, 14, 40))
    tag = "3DS  -  VITA  -  WII U  -  WEB"
    f3 = font(int(h * 0.075))
    bb3 = d.textbbox((0, 0), tag, font=f3)
    tw3 = bb3[2] - bb3[0]
    d.text(((w - tw3) // 2 - bb3[0], int(h * 0.895) - bb3[1]), tag, font=f3, fill=(220, 240, 255), stroke_width=1, stroke_fill=(16, 30, 30))
    return img


if __name__ == "__main__":
    draw_icon(128).save(os.path.join(ICON_DIR, "icon_128.png"))
    draw_icon(48).save(os.path.join(ICON_DIR, "icon_48.png"))
    draw_icon(24).save(os.path.join(ICON_DIR, "icon_24.png"))
    draw_icon(128).save(os.path.join(ICON_DIR, "wiiu_icon.png"))
    draw_banner(256, 128).save(os.path.join(BANNER_DIR, "banner_256x128.png"))
    draw_banner(1280, 720, big=True).save(os.path.join(BANNER_DIR, "wiiu_tv.png"))
    draw_banner(854, 480, big=True).save(os.path.join(BANNER_DIR, "wiiu_drc.png"))
    print("generated icons and banners")
