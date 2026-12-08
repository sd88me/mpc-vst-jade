#!/usr/bin/env python3
"""Jade's skin art. The JV-880 port's LCD / key / window drawing, restyled after the JD-990's own panel (black 2U rack, blue-cyan
print, white names, orange tone switches, a wide graphic LCD) and upstream Jade's skin: its knobs, wordmark and routing pictures
(skin/upstream/jadeBeely, GPL-3.0) with a blue LCD. Pillow only. Used by tools/skin_pages.py.
"""
import math, os, random
from PIL import Image, ImageDraw, ImageFilter, ImageFont, ImageChops

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
FONT = os.path.join(HERE, "fonts", "RobotoCondensed.ttf")
UP = os.path.join(ROOT, "skin", "upstream", "jadeBeely")
SS = 3  # supersampling for small parts

PANEL_TOP = (24, 24, 25)
PANEL_BOT = (13, 13, 14)
INK = (232, 234, 236)         # white print
INK_DIM = (160, 166, 172)
BLUE = (34, 176, 214)         # the cyan-blue print (section titles)
BLUE_DIM = (20, 96, 118)
ORANGE = (240, 160, 62)       # tone switches / tone letters
GREEN = (108, 214, 72)
AMBER = ORANGE
KEY = (46, 46, 49)
LED_ON = GREEN
LED_OFF = (30, 52, 22)
LCD_BG = (30, 78, 186)        # a blue backlight with pale characters (the JV-880's skin is the blue one)
LCD_HI = (42, 98, 212)
LCD_LO = (20, 56, 148)
LCD_INK = (232, 244, 255)     # the lit characters
LCD_INV = (16, 46, 128)       # dark text on a lit bar
LCD_RULE = (104, 146, 226)
LCD_CELL = (50, 106, 218)     # the unlit character cells
QLINK = (232, 31, 64)         # MPC focus colour (previews only)


def font(px, wght=500):
    f = ImageFont.truetype(FONT, max(1, int(px)))
    try:
        f.set_variation_by_axes([wght])
    except Exception:
        pass
    return f


def lerp(a, b, t):
    return tuple(int(round(a[i] + (b[i] - a[i]) * t)) for i in range(len(a)))


# ---- panel ------------------------------------------------------------------------------------------------------------
def panel(w, h, seed=7):
    """Matte black rack panel: an even powder-coat stipple (no brushing), a soft top light, a rolled top and bottom edge."""
    base = Image.new("RGB", (w, h))
    d = ImageDraw.Draw(base)
    for y in range(h):
        d.line([0, y, w, y], fill=lerp(PANEL_TOP, PANEL_BOT, y / max(1, h - 1)))
    random.seed(seed)
    fine = Image.effect_noise((w, h), 26).convert("L")
    up = fine.point(lambda v: max(0, v - 128) // 14)
    dn = fine.point(lambda v: max(0, 128 - v) // 14)
    base = ImageChops.subtract(ImageChops.add(base, Image.merge("RGB", (up, up, up))), Image.merge("RGB", (dn, dn, dn)))
    d = ImageDraw.Draw(base)
    d.line([0, 0, w, 0], fill=(70, 72, 78), width=1)
    d.line([0, h - 1, w, h - 1], fill=(6, 6, 7), width=1)
    return base


def window(img, x0, y0, x1, y1, grid=(8, 4), mid=False):
    """A small backlit LCD (the rack's display, for the live envelopes): blue glass in a black bezel, a dot grid,
    a dark mid line for a bipolar envelope. The envelope draws in pale ink on top."""
    d = ImageDraw.Draw(img)
    d.rectangle([x0 - 8, y0 - 8, x1 + 8, y1 + 8], fill=(8, 8, 9))
    d.line([x0 - 8, y1 + 8, x1 + 8, y1 + 8], fill=(60, 62, 68), width=1)
    for y in range(y0, y1 + 1):
        t = abs((y - y0) / max(1, y1 - y0) - 0.45)
        d.line([x0, y, x1, y], fill=lerp(LCD_HI, LCD_LO, t * 1.6))
    gx, gy = grid
    for i in range(1, gx):
        xx = x0 + i * (x1 - x0) / gx
        for yy in range(y0 + 4, y1 - 2, 6):
            d.point((xx, yy), fill=LCD_RULE)
    for i in range(1, gy):
        yy = y0 + i * (y1 - y0) / gy
        for xx in range(x0 + 4, x1 - 2, 6):
            d.point((xx, yy), fill=LCD_RULE)
    if mid:
        d.line([x0 + 2, (y0 + y1) // 2, x1 - 2, (y0 + y1) // 2], fill=LCD_RULE, width=2)
    sh = Image.new("L", img.size, 0)
    ImageDraw.Draw(sh).rectangle([x0, y0, x1, y0 + 6], fill=120)
    sh = sh.filter(ImageFilter.GaussianBlur(4))
    clip = Image.new("L", img.size, 0)
    ImageDraw.Draw(clip).rectangle([x0, y0, x1, y1], fill=255)
    img.paste((0, 0, 0), (0, 0), ImageChops.multiply(sh, clip))


def legend(d, x, y, text, size=15, col=INK, wght=500, anchor="la"):
    d.text((x, y), text, font=font(size, wght), fill=col, anchor=anchor)


def group_header(d, x0, x1, y, text, col=BLUE, indent=0, rule=None):
    """The rack's bracket print: a thin line across the section whose ends turn down, the title on it in blue
    (left, after `indent`, clear of the MPC's Q tag)."""
    f = font(15, 650)
    tx = x0 + 10 + indent
    tw = d.textlength(text, font=f)
    ly = y - 5
    lc = rule or BLUE_DIM
    d.line([x0, ly, tx - 6, ly], fill=lc, width=1)
    d.line([tx + tw + 6, ly, x1, ly], fill=lc, width=1)
    d.line([x0, ly, x0, ly + 7], fill=lc, width=1)
    d.line([x1, ly, x1, ly + 7], fill=lc, width=1)
    if rule:   # inside an LCD: the title in inverse video (light text on an ink bar), like a menu heading on the JV's display
        d.rectangle([tx - 6, y - 13, tx + tw + 6, y + 3], fill=LCD_INK)
        d.text((tx, y), text, font=f, fill=LCD_INV, anchor="ls")
    else:
        d.text((tx, y), text, font=f, fill=col, anchor="ls")


# ---- rubber key with LED ----------------------------------------------------------------------------------------------
def key(w, h, lit=False, caption=None, led=True, colour=KEY, ink=INK, size=None, accent=None):
    """A rack button: a flat, nearly square-cornered dark-grey cap with a soft shadow and a hairline top light, and a red
    LED slot at the top centre (lit: bright, with a glow). Keys without an LED show `lit` the same way (the LED appears)."""
    on_col = accent or LED_ON
    off_col = tuple(int(v * 0.26) for v in on_col)
    if accent:
        ink = accent
    pad = 6
    W, H = (w + pad * 2) * SS, (h + pad * 2) * SS
    img = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    sh = Image.new("L", (W, H), 0)
    ImageDraw.Draw(sh).rounded_rectangle([pad * SS, pad * SS + 2 * SS, (pad + w) * SS, (pad + h) * SS + 3 * SS], 2 * SS, fill=210)
    img.paste((0, 0, 0, 255), (0, 0), sh.filter(ImageFilter.GaussianBlur(2 * SS)))
    out = Image.new("RGBA", (w * SS, h * SS), (0, 0, 0, 0))
    od = ImageDraw.Draw(out)
    base = colour
    od.rounded_rectangle([0, 0, w * SS - 1, h * SS - 1], 2 * SS, fill=(12, 12, 13, 255))
    for yy in range(SS, h * SS - SS):
        od.line([SS, yy, w * SS - SS - 1, yy], fill=lerp(tuple(min(255, v + 10) for v in base), tuple(int(v * 0.86) for v in base), yy / (h * SS)) + (255,))
    od.line([2 * SS, SS, w * SS - 3 * SS, SS], fill=tuple(min(255, v + 46) for v in base) + (255,), width=SS)
    show_led = led or lit
    small = h < 36                       # a short key: the LED is a slot at the left, the caption stays centred
    lw, lh = (4 * SS, h * SS - 14 * SS) if small else (min(26, w // 3) * SS, 4 * SS)
    lx, ly = (7 * SS, 7 * SS) if small else ((w * SS - lw) // 2, 6 * SS)
    if show_led:
        if lit:
            glow = Image.new("RGBA", out.size, (0, 0, 0, 0))
            ImageDraw.Draw(glow).rectangle([lx - 4 * SS, ly - 3 * SS, lx + lw + 4 * SS, ly + lh + 3 * SS], fill=on_col + (170,))
            out.alpha_composite(glow.filter(ImageFilter.GaussianBlur(3 * SS)))
            od = ImageDraw.Draw(out)
        od.rectangle([lx, ly, lx + lw, ly + lh], fill=(on_col if lit else off_col) + (255,), outline=(6, 8, 4, 255))
        if lit:
            od.line([lx + SS, ly + SS, lx + lw - SS, ly + SS], fill=lerp(on_col, (255, 255, 255), 0.6) + (255,), width=SS)
    if caption:
        s = size or min(15, h * 0.40)
        cy = (h * SS) // 2 + (4 * SS if show_led and not small else 0)
        od.text(((w * SS) // 2 + (4 * SS if show_led and small else 0), cy), caption, font=font(s * SS, 650), fill=ink + (255,), anchor="mm")
    if lit:   # upstream's lit button: the cap keeps a coloured rim
        od.rounded_rectangle([0, 0, w * SS - 1, h * SS - 1], 2 * SS, outline=on_col + (255,), width=SS)
    img.alpha_composite(out, (pad * SS, pad * SS))
    return img.resize((w + pad * 2, h + pad * 2), Image.LANCZOS)


def film_strip(frames):
    w, h = frames[0].size
    strip = Image.new("RGBA", (w, h * len(frames)), (0, 0, 0, 0))
    for i, f in enumerate(frames):
        strip.paste(f, (0, i * h))
    return strip


# ---- LCD --------------------------------------------------------------------------------------------------------------
def lcd(w, h, cols=24, rows=1, dividers=(), arrows=()):
    """The rack's backlit blue LCD in a black bezel with a rolled frame: a dot-cell grid (art), bright in the middle;
    live text goes on top as Labels. dividers: printed rules between fields; arrows: (x, -1|1) step arrows (touch zones on top)."""
    img = Image.new("RGBA", (w, h), (6, 6, 7, 255))
    d = ImageDraw.Draw(img)
    d.rectangle([0, 0, w - 1, h - 1], outline=(52, 54, 60))
    gx0, gy0, gx1, gy1 = 10, 8, w - 10, h - 8
    for y in range(gy0, gy1 + 1):
        t = abs((y - gy0) / max(1, gy1 - gy0) - 0.45)
        d.line([gx0, y, gx1, y], fill=lerp(LCD_HI, LCD_LO, t * 1.6))
    cw = (gx1 - gx0 - 8) / cols
    chh = (gy1 - gy0 - 6) / rows
    for r in range(rows):
        for c in range(cols):
            x, y = gx0 + 4 + c * cw, gy0 + 3 + r * chh
            d.rectangle([x + 1, y + 1, x + cw - 2, y + chh - 2], outline=LCD_CELL)
    for cx, direction in arrows:
        cy, hw, hh = h // 2, 6, 10
        pts = [(cx + hw, cy - hh), (cx + hw, cy + hh), (cx - hw, cy)] if direction < 0 else [(cx - hw, cy - hh), (cx - hw, cy + hh), (cx + hw, cy)]
        d.polygon(pts, fill=LCD_INK)
    for x in dividers:
        d.line([x, gy0 + 4, x, gy1 - 4], fill=LCD_RULE, width=2)
    sh = Image.new("L", (w, h), 0)
    ImageDraw.Draw(sh).rectangle([gx0, gy0, gx1, gy0 + 5], fill=110)
    img.paste((0, 0, 0, 255), (0, 0), sh.filter(ImageFilter.GaussianBlur(3)))
    return img




def lcd_screen(img, x0, y0, x1, y1):
    """A large backlit LCD in a black bezel with a rolled frame and a top shadow (static art; the controls draw on it)."""
    d = ImageDraw.Draw(img)
    d.rectangle([x0 - 9, y0 - 9, x1 + 9, y1 + 9], fill=(6, 6, 7))
    d.rectangle([x0 - 9, y0 - 9, x1 + 9, y1 + 9], outline=(54, 56, 62))
    for y in range(y0, y1 + 1):
        t = abs((y - y0) / max(1, y1 - y0) - 0.42)
        d.line([x0, y, x1, y], fill=lerp(LCD_HI, LCD_LO, t * 1.4))
    sh = Image.new("L", img.size, 0)
    ImageDraw.Draw(sh).rectangle([x0, y0, x1, y0 + 7], fill=120)
    sh = sh.filter(ImageFilter.GaussianBlur(4))
    clip = Image.new("L", img.size, 0)
    ImageDraw.Draw(clip).rectangle([x0, y0, x1, y1], fill=255)
    img.paste((0, 0, 0), (0, 0), ImageChops.multiply(sh, clip))


def lcd_key(w, h, lit, caption, size=None):
    """An on-screen LCD choice (not a physical key): ink outline and text; selected = inverse video. Same padding as key()."""
    pad = 6
    W, H = (w + pad * 2) * SS, (h + pad * 2) * SS
    img = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    x0, y0, x1, y1 = pad * SS, pad * SS, (pad + w) * SS - 1, (pad + h) * SS - 1
    if lit:
        d.rectangle([x0, y0, x1, y1], fill=LCD_INK + (255,))
    else:
        d.rectangle([x0, y0, x1, y1], outline=LCD_INK + (255,), width=2 * SS)
    if caption:
        s = size or min(15, h * 0.42)
        d.text(((x0 + x1) // 2, (y0 + y1) // 2), caption, font=font(s * SS, 700),
               fill=(LCD_INV if lit else LCD_INK) + (255,), anchor="mm")
    return img.resize((w + pad * 2, h + pad * 2), Image.LANCZOS)


def lcd_tile(w, h, lit):
    """A list row on an LCD (bank / patch): transparent, so the dark name Label under it shows; lit = an ink frame with a
    solid marker at the left (the selected line), unlit = a faint dotted rule under the row."""
    img = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    if lit:
        d.rectangle([0, 0, w - 1, h - 1], fill=LCD_INK + (40,), outline=LCD_INK + (255,), width=2)
        d.polygon([(5, 6), (5, h - 7), (12, h // 2)], fill=LCD_INK + (255,))
    else:
        for x in range(4, w - 4, 4):
            d.point((x, h - 2), fill=LCD_INK + (70,))
    return img


# ---- upstream's parts -------------------------------------------------------------------------------------------------------
def knob_strip(size, colour, bipolar):
    """128 frames of upstream's knob (172 px cells, 16 a row), its empty margin cropped, as one vertical strip."""
    atlas = Image.open(os.path.join(UP, "beely_knob_%s_%s_atlas.png" % ("bipolar" if bipolar else "unipolar", colour))).convert("RGBA")
    frames = []
    for i in range(128):
        r, c = divmod(i, 16)
        f = atlas.crop((c * 172 + 12, r * 172 + 12, c * 172 + 160, r * 172 + 160))
        frames.append(f.resize((size, size), Image.LANCZOS))
    return film_strip(frames)


def wordmark(h):
    """The JADE wordmark cut out of upstream's main background (its light and cyan pixels)."""
    bg = Image.open(os.path.join(UP, "beely_background_main.png")).convert("RGB")
    crop = bg.crop((150, 280, 570, 390))
    alpha = crop.convert("L").point(lambda v: 0 if v < 52 else min(255, (v - 52) * 3))
    r, g, b = crop.split()
    cyan = ImageChops.subtract(b, r).point(lambda v: min(255, v * 3))
    alpha = ImageChops.lighter(alpha, cyan)
    out = crop.convert("RGBA")
    out.putalpha(alpha)
    out = out.crop(alpha.point(lambda v: 255 if v > 60 else 0).getbbox())
    return out.resize((int(out.width * h / out.height), h), Image.LANCZOS)


def sd88me(name, h=None):
    """SD88ME brand art (skin/sd88me), at height h."""
    im = Image.open(os.path.join(ROOT, "skin", "sd88me", name)).convert("RGBA")
    return im if h is None else im.resize((int(im.width * h / im.height), h), Image.LANCZOS)


def menu_box(img, x0, y0, x1, y1):
    """The window of a pop-up list: LCD blue with a down mark at the right."""
    d = ImageDraw.Draw(img)
    d.rounded_rectangle([x0, y0, x1, y1], 4, fill=(30, 78, 186), outline=(96, 150, 232), width=1)
    cx, cy = x1 - 11, (y0 + y1) // 2
    d.polygon([(cx - 5, cy - 3), (cx + 5, cy - 3), (cx, cy + 4)], fill=(232, 244, 255))


def structure_strip(group, w):
    """The six tone routings of a pair, upstream's pictures, as a film strip."""
    frames = []
    for i in range(6):
        p = Image.open(os.path.join(UP, "beely_struct_%s%d.png" % (group, i + 1))).convert("RGBA")
        frames.append(p.resize((w, int(p.height * w / p.width)), Image.LANCZOS))
    return film_strip(frames)


def velcurve_strip(w):
    frames = []
    for i in range(7):
        p = Image.open(os.path.join(UP, "beely_velcurve_%d.png" % (i + 1))).convert("RGBA")
        frames.append(p.resize((w, int(p.height * w / p.width)), Image.LANCZOS))
    return film_strip(frames)


def lcd_cell(img, x0, y0, x1, y1):
    """A small LCD pane in a black bezel."""
    d = ImageDraw.Draw(img)
    d.rectangle([x0 - 4, y0 - 4, x1 + 4, y1 + 4], fill=(4, 4, 5))
    d.line([x0 - 4, y1 + 4, x1 + 4, y1 + 4], fill=(56, 58, 62))
    for y in range(y0, y1 + 1):
        t = abs((y - y0) / max(1, y1 - y0) - 0.45)
        d.line([x0, y, x1, y], fill=lerp(LCD_HI, LCD_LO, t * 1.6))
