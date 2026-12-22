"""Finish the World Reborn Online art: python compose.py <dir with final_*.png> <font dir> <out dir>"""
import sys
from pathlib import Path
from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont

src, fonts, out = map(Path, sys.argv[1:4])
out.mkdir(parents=True, exist_ok=True)
INK = (14, 20, 18)


def edged(im, grow, blur, strength=0.7):
    """A thin dark edge and a soft shadow behind the picture, so pale letters read on a bright sky."""
    a = im.getchannel("A")
    edge = a.filter(ImageFilter.GaussianBlur(grow)).point(lambda v: min(255, int(v * 3.2)))
    soft = a.filter(ImageFilter.GaussianBlur(blur)).point(lambda v: int(v * strength))
    base = Image.new("RGBA", im.size, INK + (0,)); base.putalpha(ImageChops.lighter(edge, soft))
    base.alpha_composite(im)
    return base


def fit(im, w, h):
    k = min(w / im.width, h / im.height)
    s = im.resize((round(im.width * k), round(im.height * k)), Image.LANCZOS)
    c = Image.new("RGBA", (w, h), INK + (0,)); c.alpha_composite(s, ((w - s.width) // 2, (h - s.height) // 2))
    return c


def font(name, size): return ImageFont.truetype(str(fonts / name), size)


logo = edged(Image.open(src / "final_logo.png").convert("RGBA"), 4, 14)
assert logo.size == (2048, 1444), logo.size
logo.save(out / "logo_woo_g.png")
fit(logo, 2048, 1285).save(out / "logo_woo_a.png")

# one-line wordmark, used only when the old wordmark is chosen
W, H = 2064, 517
m = Image.new("L", (W, H), 0); d = ImageDraw.Draw(m)
d.text((W / 2, 205), "WORLD REBORN", font=font("Cinzel-Black.ttf", 212), fill=255, anchor="mm")
f = font("Cinzel-Bold.ttf", 92); word = "ONLINE"; gap = 40
x = (W - sum(f.getlength(c) for c in word) - gap * (len(word) - 1)) / 2
for c in word: d.text((x, 405), c, font=f, fill=255, anchor="lm"); x += f.getlength(c) + gap
g = Image.new("RGBA", (1, H))
for y in range(H):
    t = y / H; g.putpixel((0, y), tuple(int(a + (b - a) * t) for a, b in zip((250, 226, 160), (190, 122, 40))) + (255,))
g = g.resize((W, H)); g.putalpha(m)
assert m.getbbox()[0] > 20, m.getbbox()
edged(g, 3, 10).save(out / "logo_title.png")

# the menu's mark: white, because the game tints it
for name, w, h in (("mark_woo_g", 512, 185), ("mark_woo_a", 512, 189)):
    m = Image.new("L", (w * 4, h * 4), 0); d = ImageDraw.Draw(m); cx, cy = w * 2, h * 2
    d.text((cx, cy), "WR", font=font("Cinzel-Black.ttf", 560), fill=255, anchor="mm")
    l, _, r, _ = m.getbbox()
    for s, e in ((-1, l), (1, r)):
        x0 = e + s * 90; x1 = cx + s * (w * 2 - 40)
        d.polygon([(x0, cy - 10), (x1, cy - 2), (x1, cy + 2), (x0, cy + 10)], fill=255)
        d.polygon([(x0 - s * 30, cy), (x0, cy - 30), (x0 + s * 30, cy), (x0, cy + 30)], fill=255)
    m = m.resize((w, h), Image.LANCZOS)
    im = Image.new("RGBA", (w, h), (255, 255, 255, 0)); im.putalpha(m); im.save(out / f"{name}.png")

icon = Image.open(src / "final_icon.png").convert("RGBA")
icon = icon.crop(icon.getbbox()); n = max(icon.size)
icon = edged(fit(icon, n + 20, n + 20), 3, 6, 0.4)
icon.save(out / "icon.png")
sizes = [16, 24, 32, 40, 48, 64, 128, 256]
icon.save(out / "Application.ico", sizes=[(s, s) for s in sizes])

sheet = Image.new("RGBA", (1500, 900), (176, 200, 222, 255))
sheet.paste((24, 32, 44, 255), (0, 450, 1500, 900))
for y in (0, 450):
    sheet.alpha_composite(fit(logo, 600, 430), (10, y + 10)); sheet.alpha_composite(fit(icon, 250, 250), (620, y + 20))
    sheet.alpha_composite(fit(Image.open(out / "logo_title.png"), 580, 150), (900, y + 30))
    sheet.alpha_composite(fit(Image.open(out / "mark_woo_g.png"), 264, 100), (1050, y + 230))
    x = 620
    for s in (64, 48, 32, 24, 16): sheet.alpha_composite(icon.resize((s, s), Image.LANCZOS), (x, y + 330)); x += s + 14
sheet.convert("RGB").save(src / "final_sheet.png")
print("done", [p.name for p in sorted(out.iterdir())])
