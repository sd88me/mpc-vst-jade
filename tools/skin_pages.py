#!/usr/bin/env python3
"""Jade's skin pages. Each page's coordinates are defined once, here: a Page draws its static art into a background PNG and
records the live widgets at the same positions. Structure from the JV-880 port (and Dexed 2.0 before it).

Keys: PLAY, BANKS, COMMON (+ ZONES), FX (GROUP A, GROUP B, EQ), then TONE, LFO, CTRL and WAVES, each with sub-tabs A..D
(a key holds 8 sub-tabs at most, so the 16 tone pages cannot share one).
Controls are upstream Jade's knobs in blocks of up to four = one Q-Link group each, four groups a page at most.
Content area: 1280 x 628 (the MPC's tab area starts 110 px down the screen).
"""
import os, re
from PIL import Image, ImageDraw

import jade_art as art
import make_tui as tui

SKINS = tui.OUT
_made = set()
PICKS = []   # the parameters with a pop-up list, in order: list k is open while ui_open = k + 1
RX, RW = 1030, 232         # the right column
KNOB = 74
NUMBER = re.compile(r"^[-+]?[\d.]+ ?(K?HZ|%|S|MS|DB)?$")
BH = 132                   # a knob block: title 18, name 18, knob 74, value 22


def asset(name, make):
    if name not in _made:
        make().save(os.path.join(SKINS, name))
        _made.add(name)
    return name


def spec(key):
    """(min, max, options) of a parameter, from the generated table."""
    src = open(os.path.join(tui.ROOT, "src", "params_gen.h")).read()
    m = re.search(r'\{"%s", "[^"]*", (-?[\d.]+)f, (-?[\d.]+)f, (-?[\d.]+)f, (\d+), (s_\d+|nullptr),[^}]*, (s_\d+|nullptr)\}' % re.escape(key), src)
    lo, hi = float(m.group(1)), float(m.group(2))
    lists = []
    for g in (m.group(5), m.group(6)):
        lists.append(None if g == "nullptr" else re.findall(r'"([^"]*)"', re.search(r"%s\[\] = \{(.*?)\};" % g, src).group(1)))
    return lo, hi, lists[0], lists[1]


def key_img(w, h, lit, caption, led=True, size=None, accent=None):
    slug = "dash" if caption == "-" else re.sub(r"[^A-Za-z0-9]", "_", (caption or "blank").replace("+", "p").replace("-", "m").replace("#", "n").replace(">", "gt").replace("<", "lt"))
    return asset("key_%dx%d_%s_%s%s%s.png" % (w, h, "on" if lit else "off", slug, "" if led else "_nl", "_o" if accent else ""),
                 lambda: art.key(w, h, lit, caption, led=led, size=size, accent=accent))


def bipolar(key):
    lo, hi, opts, disp = spec(key)
    if lo < 0 < hi:
        return True
    return bool(disp) and (disp[0].startswith(("-", "L5")) and not disp[-1].startswith("-"))


class Page:
    def __init__(self, name, key_name, fn, sub=0, seed=7):
        self.name, self.key_name, self.fn, self.sub = name, key_name, fn, sub
        self.bg = art.panel(1280, 628, seed=seed)
        self.d = ImageDraw.Draw(self.bg)
        self.kids, self.groups, self.qlink_rows, self.choices = [], [], [], {}
        self.popups = []
        self.sample, self.env_samples = {}, {}

    # ---- static art ----
    def header(self, x0, x1, y, text, q=False, col=art.BLUE):
        art.group_header(self.d, x0, x1, y, text, col=col, indent=28 if q else 0)

    def legend(self, x, y, text, size=15, col=art.INK, wght=600, anchor="la"):
        art.legend(self.d, x, y, text, size, col, wght, anchor)

    # ---- widgets ----
    def knob(self, key, x, y, w, name, sample=None, colour="green", size=KNOB):
        """A knob in a w-wide column, y = the top of its name. The value (the JD's own wording) sits under it."""
        lo, hi, opts, disp = spec(key)
        if opts and sum(not NUMBER.match(v) for v in opts) * 2 > len(opts):   # names, not a scale of numbers or Hz
            return self.picker(key, x, y, w, name, opts, sample, size)
        size = 62 if size <= 66 else 74 if size <= 80 else 92   # three sizes: every size is six 128-frame strips
        bip = bipolar(key)
        if sample is None:
            sample = 0.5 if bip else 0.7
        k = int(round(sample * (hi - lo)))
        text = opts[k] if opts else disp[k] if disp else str(int(lo) + k)
        self.sample[key] = sample
        self.sample[key + "$"] = text
        self.legend(x + w // 2, y, name, 15, anchor="ma")
        comp = "knob%d%s%s" % (size, colour[0], "b" if bip else "")
        tui.need_slider(comp, asset("knob_%d_%s%s.png" % (size, colour, "_bi" if bip else ""), lambda: art.knob_strip(size, colour, bip)),
                        size, size, "Vertical")
        self.kids.append(tui.entry(key, comp, {"version": 1, "handleName": "Data"}, "%d %d %d %d" % (x + (w - size) // 2, y + 17, size, size),
                                   remap=tui.P(key), focus="Yes"))
        self.kids.append(tui.label("Value", "%d %d %d 19" % (x, y + 17 + size, w), remap=tui.P(key),
                                   just="horizontallyCentred verticallyCentred", colour="ffa8d4ff", style="Medium",
                                   case="Original", h=18.0))
        if opts:
            self.choices[key] = opts

    def picker(self, key, x, y, w, name, opts, sample, size):
        """A pop-up list in a knob's column: the choice in a window, one tap opens the drawn list of all of them. (The MPC's
        own menu does not work for these.)"""
        k = int(round((0.5 if sample is None else sample) * (len(opts) - 1)))
        self.sample[key] = sample
        self.sample[key + "$"] = opts[k]
        self.choices[key] = opts
        self.legend(x + w // 2, y, name, 15, anchor="ma")
        bw, bh = w - 8, 46
        bx, by = x + 4, y + 17 + max(0, (size - bh) // 2)
        art.menu_box(self.bg, bx, by, bx + bw, by + bh)
        self.kids.append(tui.label("Value", "%d %d %d %d" % (bx + 4, by, bw - 20, bh), remap=tui.P(key),
                                   just="horizontallyCentred verticallyCentred", colour=tui.LCD_INK, style="Medium",
                                   case="Original", h=18.0))
        if key not in PICKS:
            PICKS.append(key)
        n, states = PICKS.index(key) + 1, int(spec("ui_open")[1]) + 1
        assert n < states, "more pop-up lists than ui_open has states"
        self.open_button(n, states, asset("hit_off_%dx%d.png" % (bw, bh), lambda: Image.new("RGBA", (bw, bh), (0, 0, 0, 3))),
                         asset("hit_on_%dx%d.png" % (bw, bh), lambda: Image.new("RGBA", (bw, bh), (0, 0, 0, 70))),
                         (bx, by, bw, bh))
        self.pick_list(key, opts, name, n, states)

    def open_button(self, n, states, off, on, box, ind=None, to=None):
        """A button that puts ui_open to state n."""
        e = tui.button("list %d" % n, "ui_open", on, off, "%d %d %d %d" % box, button_id=n, group=states, focus="No")
        (self.kids if to is None else to).append(e if ind is None else
            tui.entry("list close", "Button", e["componentData"]["data"], "%d %d %d %d" % box, remap=tui.P("ui_open"), ind=ind))

    def pick_list(self, key, opts, title, n, states):
        """The list itself, over the page while ui_open = n: a key per choice, X, and a dimmed rest of the page that closes it."""
        ind = ["IndexedEnabling/%d/%d/Parameter %d" % (n, states, tui.KEYS.index("ui_open"))]
        count = len(opts)
        cols = 1 if count <= 8 else 2 if count <= 16 else 3
        rows = (count + cols - 1) // cols
        cw, ch, gap, head = 240, 50 if rows <= 8 else 44, 8, 52
        pw, ph = cols * cw + (cols + 1) * gap + 8, head + rows * (ch + gap) + 10
        px, py = (1280 - pw) // 2, max(2, (628 - ph) // 2)
        out = self.popups
        shade = asset("list_shade.png", lambda: Image.new("RGBA", (1280, 628), (0, 0, 0, 150)))
        self.open_button(0, states, shade, shade, (0, 0, 1280, 628), ind=ind, to=out)

        def panel():
            im = Image.new("RGBA", (pw, ph), (0, 0, 0, 0))
            d = ImageDraw.Draw(im)
            d.rounded_rectangle([0, 0, pw - 1, ph - 1], 8, fill=(18, 18, 20), outline=(96, 150, 232), width=2)
            d.text((18, head // 2 + 1), title, font=art.font(22, 650), fill=art.BLUE, anchor="lm")
            return im
        slug = re.sub(r"[^a-z0-9]+", "_", title.lower()).strip("_")
        out.append(tui.entry("list panel", "Image", {"version": 2, "imageType": "Regular", "colour": "0",
                                                     "image": asset("list_%dx%d_%s.png" % (pw, ph, slug), panel)},
                             "%d %d %d %d" % (px, py, pw, ph), ind=ind))
        for i, o in enumerate(opts):
            c, r = divmod(i, rows)                       # down the columns
            box = "%d %d %d %d" % (px + 4 + gap + c * (cw + gap), py + head + r * (ch + gap), cw, ch)
            data = {"version": 2, "onImage": key_img(cw, ch, True, o, False, 22), "offImage": key_img(cw, ch, False, o, False, 22),
                    "buttonId": i, "numButtonsInGroup": count, "handleName": "Data", "gestureBehaviour": "Instant"}
            out.append(tui.entry("%s %d" % (key, i), "Button", data, box, remap=tui.P(key), ind=ind))
        self.open_button(0, states, key_img(56, 36, False, "X", False, 20), key_img(56, 36, True, "X", False, 20),
                         (px + pw - 66, py + 8, 56, 36), ind=ind, to=out)

    def block(self, x0, y0, x1, title, controls, colour="green", q=True, h=BH, size=KNOB):
        """A printed section with its knobs side by side: [(key, name[, sample])]. Up to four make a Q-Link group."""
        self.header(x0 + 8, x1 - 8, y0 + 14, title, q=q)
        w = (x1 - x0 - 12) // max(len(controls), 1)
        for i, c in enumerate(controls):
            self.knob(c[0], x0 + 6 + i * w, y0 + 20, w, c[1], c[2] if len(c) > 2 else None, colour, size)
        if q:
            self.qlink_group((x0, y0, x1, y0 + h), [c[0] for c in controls[:4]])

    def qlink_group(self, rect, keys):
        x0, y0, x1, y1 = rect
        self.d.rounded_rectangle([x0, y0, x1, y1], 6, outline=(48, 48, 52), width=1)
        self.groups.append("%d %d %d %d" % (x0, y0, x1 - x0, y1 - y0))
        self.qlink_rows.append(keys)

    def toggle(self, key, x, y, w, h, caption, lit=False, accent=None):
        on, off = key_img(w, h, True, caption, accent=accent), key_img(w, h, False, caption, accent=accent)
        self.kids.append(tui.button(key, key, on, off, "%d %d %d %d" % (x - 6, y - 6, w + 12, h + 12)))
        opts = spec(key)[2]
        if opts:
            self.choices[key] = opts
        self.sample[key + "#"] = 1 if lit else 0

    def momentary(self, key, x, y, w, h, caption, led=False, size=None):
        on, off = key_img(w, h, True, caption, led, size), key_img(w, h, False, caption, led, size)
        self.kids.append(tui.button(key, key, on, off, "%d %d %d %d" % (x - 6, y - 6, w + 12, h + 12)))

    def segments(self, key, x, y, w, h, labels=None, cols=None, gap=6, sel=0, row_gap=8, size=None):
        """A radio group of keys, one per option (captions baked), in `cols` columns."""
        labels = labels or spec(key)[2]
        cols = cols or len(labels)
        rows = (len(labels) + cols - 1) // cols
        bw = (w - (cols - 1) * gap) // cols
        for i, lb in enumerate(labels):
            r, c = divmod(i, cols)
            bx, by = x + c * (bw + gap), y + r * (h + row_gap)
            on, off = key_img(bw, h, True, lb, size=size), key_img(bw, h, False, lb, size=size)
            self.kids.append(tui.button("%s %d" % (key, i), key, on, off, "%d %d %d %d" % (bx - 6, by - 6, bw + 12, h + 12),
                                        button_id=i, group=len(labels)))
        self.choices[key] = spec(key)[2] or labels
        self.sample[key + "#"] = sel
        return y + rows * h + (rows - 1) * row_gap

    def picture(self, key, strip, x, y, w, h, frames, sample=0):
        """A film-strip picture that follows a parameter."""
        self.kids.append(tui.entry(key + " picture", "Image", {"version": 2, "imageType": "FilmStrip", "numFrames": frames,
                                                               "handleName": "Data", "colour": "0", "image": strip},
                                   "%d %d %d %d" % (x, y, w, h), remap=tui.P(key)))
        self.sample[key + "@"] = (sample, frames)

    def lcd_text(self, key, x, y, w, h, sample, size=22.0, just="left verticallyCentred"):
        self.kids.append(tui.label("Value", "%d %d %d %d" % (x, y, w, h), remap=tui.P(key), just=just,
                                   colour=tui.LCD_INK, style="Medium", case="Original", h=size))
        self.sample[key + "$"] = sample

    def lcd_field(self, key, x, y, w, h):
        self.kids.append(tui.entry(key + " field", "lcdfield%dx%d" % (w, h), {"version": 1, "handleName": "Data"},
                                   "%d %d %d %d" % (x, y, w, h), remap=tui.P(key), focus="Yes"))
        tui.need_field(w, h)

    def hit(self, key, x, y, w, h):
        off = asset("hit_off_%dx%d.png" % (w, h), lambda: Image.new("RGBA", (w, h), (0, 0, 0, 0)))
        on = asset("hit_on_%dx%d.png" % (w, h), lambda: Image.new("RGBA", (w, h), (0, 0, 0, 70)))
        self.kids.append(tui.button(key, key, on, off, "%d %d %d %d" % (x, y, w, h), focus="No"))

    def envelope_window(self, x0, y0, x1, y1, title, data, name, mid=False, sample=None):
        if title:
            self.header(x0 - 8, x1 + 8, y0 - 14, title)
        art.window(self.bg, x0, y0, x1, y1, grid=(8, 4), mid=mid)
        self.kids.append(tui.entry(name, "Envelope", data, "%d %d %d %d" % (x0, y0, x1 - x0, y1 - y0), focus="Yes"))
        if sample:
            self.env_samples[name] = sample

    def tile(self, key, x, y, w, h, sample, lit=False, size=22.0):
        self.lcd_text(key, x + 18, y, w - 22, h, sample, size)
        self.kids.append(tui.button(key, key, asset("lcdtile_%dx%d_on.png" % (w, h), lambda: art.lcd_tile(w, h, True)),
                                    asset("lcdtile_%dx%d_off.png" % (w, h), lambda: art.lcd_tile(w, h, False)),
                                    "%d %d %d %d" % (x, y, w, h)))
        self.sample[key + "#"] = 1 if lit else 0

    def keyboard(self):
        """The naming keyboard for +FAV: a full-page panel with the name being typed and 42 keys, shown over the page while
        kb_open = 1 (the last entries of the tab, so they take the touches)."""
        ind = ["IndexedEnabling/1/2/Parameter %d" % tui.KEYS.index("kb_open")]
        panel = art.panel(1280, 628, seed=77)
        d = ImageDraw.Draw(panel)
        d.text((52, 54), "FAVOURITE NAME", font=art.font(24, 650), fill=art.BLUE, anchor="lm")
        lcd = art.lcd(940, 64, cols=30)
        panel.paste(lcd, (290, 24), lcd)
        d.text((1216, 100), "MAX 20 CHARACTERS", font=art.font(14, 600), fill=art.INK_DIM, anchor="rm")
        name = asset("kb_panel.png", lambda: panel)
        out = [tui.entry("kb panel", "Image", {"version": 2, "imageType": "Regular", "colour": "0", "image": name}, "0 0 1280 628", ind=ind),
               tui.entry("kb name", "Label", {"version": 1, "textStyle": tui.text_style(h=36.0, colour=tui.LCD_INK, style="Medium", case="Original"),
                                              "type": "Value", "handleName": "Data"}, "316 28 880 56", tui.P("fav_name"), ind=ind)]
        kw, kh, gap, x0, y0 = 98, 84, 8, 64, 112

        def kbkey(k, cap, x, y, w):
            on, off = key_img(w, kh, True, cap, False, 26), key_img(w, kh, False, cap, False, 26)
            out.append(tui.entry(k, "Button", {"version": 2, "onImage": on, "offImage": off, "buttonId": 1, "numButtonsInGroup": 1,
                                               "handleName": "Data", "gestureBehaviour": "Instant"},
                                 "%d %d %d %d" % (x - 6, y - 6, w + 12, kh + 12), remap=tui.P(k), ind=ind))
        for r, (chars, extra) in enumerate((("1234567890", ["kb_bksp"]), ("QWERTYUIOP", []), ("ASDFGHJKL-", []), ("ZXCVBNM", ["kb_space"]))):
            y, x = y0 + r * (kh + gap), x0 + r * 30
            for c in chars:
                kbkey("kb_" + ("dash" if c == "-" else c.lower()), c, x, y, kw)
                x += kw + gap
            for k in extra:
                kbkey(k, {"kb_bksp": "DELETE", "kb_space": "SPACE"}[k], x, y, 1216 - x)
        y = y0 + 4 * (kh + gap)
        kbkey("kb_shift", "SHIFT", x0, y, 220)
        kbkey("kb_cancel", "CANCEL", 640 - 130, y, 260)
        kbkey("kb_save", "SAVE", 1216 - 260, y, 260)
        return out

    def maker(self, size=36, gap=10, right=1260, bottom=620):
        """Jade's sigil and the SD88ME mark in the bottom right corner, on the pages that have nothing there."""
        x0, y0 = right - 2 * size - gap, bottom - size
        for k in self.kids:
            x, y, w, h = (int(float(v)) for v in k["bounds"]["bounds"].split())
            if x < right and x + w > x0 and y < bottom and y + h > y0:
                return
        if self.bg.crop((x0 - 6, y0 - 4, right, bottom)).convert("L").getextrema()[1] > 40:   # printed art (the panel is darker)
            return
        for i, name in enumerate(("jade-cream-128.png", "mark-cream-48.png")):
            im = art.sd88me(name, size)
            self.bg.paste(im, (x0 + i * (size + gap), y0), im)

    def tab(self):
        self.maker()
        self.bgname = "bg_%s.png" % re.sub(r"[^a-z0-9]+", "_", self.name.lower()).strip("_")
        self.bg.save(os.path.join(SKINS, self.bgname))
        kids = [tui.entry("bg", "Image", {"version": 2, "imageType": "Regular", "colour": "0", "image": self.bgname}, "0 0 1280 628")] + self.kids + self.popups + self.keyboard()
        return {"version": 1, "tabName": self.key_name, "fnKeyIndex": self.fn, "fnKeySubIndex": self.sub,
                "componentDefinition": tui.component(kids, background=tui.bg("ff111112")), "qlinkBoundsData": self.groups}


# ---- the header every page shares: wordmark, the LCD (bank | patch, with step arrows), RANDOM and favourites ----------------
LX, LW, SPLIT = 196, 760, 300


def header(p):
    b = art.wordmark(32)
    p.bg.paste(b, (22, 24), b)
    lcd = art.lcd(LW, 60, cols=40, dividers=(SPLIT,), arrows=((22, -1), (SPLIT - 22, 1), (SPLIT + 22, -1), (LW - 22, 1)))
    p.bg.paste(lcd, (LX, 10), lcd)
    p.lcd_text("bank_name", LX + 44, 14, SPLIT - 88, 52, "Preset A", 30.0)
    p.lcd_text("patch_name", LX + SPLIT + 44, 14, LW - SPLIT - 88, 52, "Killer Pad", 34.0)
    p.lcd_field("preset", LX + SPLIT + 44, 10, LW - SPLIT - 88, 60)   # data wheel / Q-Link / drag steps the patch
    p.lcd_field("bank_select", LX + 44, 10, SPLIT - 88, 60)            # ... and the same on the bank name steps the bank
    for k, x in (("prev_bank", 0), ("next_bank", SPLIT - 44), ("preset_prev", SPLIT), ("preset_next", LW - 44)):
        p.hit(k, LX + x, 10, 44, 60)
    p.legend(1024, 12, "PATCH", 12, art.BLUE, 650, anchor="ma")
    p.momentary("patch_random", 976, 30, 96, 42, "RANDOM", size=15)
    p.kids.append(tui.label("Value", "1084 4 178 22", remap=tui.P("fav_text"), just="horizontallyCentred verticallyCentred",
                            colour="ff22b0d6", style="SemiBold", case="Upper Case", h=15.0))
    p.sample["fav_text$"] = "3 / 64 SAVED"
    p.momentary("fav_save", 1084, 30, 82, 42, "+FAV", size=16)
    p.momentary("fav_delete", 1180, 30, 82, 42, "-FAV", size=16)
    p.d.line([16, 84, 1262, 84], fill=art.BLUE_DIM, width=2)


def tone_switches(p, y):
    """The JD's TONE SWITCH row: A B C D in orange."""
    p.header(RX, 1262, y, "TONE SWITCH", col=art.ORANGE)
    for t in range(4):
        p.toggle("tone_sw_%d" % t, RX + t * 60, y + 14, 52, 46, "ABCD"[t], lit=t < 2, accent=art.ORANGE)
    return y + 60


# ---------------------------------------------------------------------------------------------------------------------------
def play_page():
    p = Page("PLAY", "PLAY", 0, seed=9)
    header(p)
    p.block(16, 96, 508, "FILTER MACRO", [("macro_cutoff", "CUTOFF", .8), ("macro_resonance", "RESONANCE", .25),
                                          ("macro_tvf_env_depth", "ENV DEPTH", .66), ("macro_lfo_depth", "LFO DEPTH", .5)], "blue", h=152, size=92)
    p.block(520, 96, 1012, "OUTPUT", [("PatchLevel", "LEVEL", 1.0), ("PatchPan", "PAN", .5), ("octave_transpose", "OCTAVE", .5),
                                      ("PatchAnalogFeel", "ANALOG FEEL", .1)], "green", h=152, size=92)
    p.block(16, 258, 508, "AMP ENVELOPE MACRO", [("macro_attack", "ATTACK", .1), ("macro_decay", "DECAY", .45),
                                             ("macro_sustain", "SUSTAIN", .7), ("macro_release", "RELEASE", .35)], "orange", h=152, size=92)
    p.block(520, 258, 1012, "EFFECTS", [("PatchReverbLevel", "REVERB", .6), ("PatchReverbTime", "REV TIME", .4),
                                        ("PatchChorusLevel", "CHORUS", .5), ("PatchDelayFeedback", "DLY FBACK", .6)], "blue", h=152, size=92)
    for x0, x1, title, pre, name, pts in ((28, 496, "AMP ENVELOPE", "macro_", "amp macro env", [(0, 0), (.1, 1), (.35, .7), (.7, .7), (.92, 0)]),
                                          (532, 1000, "FILTER ENVELOPE", "macro_f_", "filter macro env", [(0, 0), (.18, 1), (.45, .5), (.72, .5), (.96, 0)])):
        p.envelope_window(x0, 440, x1, 608, title, tui.macro_env(*[pre + s for s in ("attack", "decay", "sustain", "release")], name=name),
                          name, sample=pts)
    y = tone_switches(p, 106)
    p.header(RX, 1262, y + 40, "EFFECT GROUPS")
    for i, (k, n) in enumerate((("PatchGroupABlock1Sw", "DIST"), ("PatchGroupABlock2Sw", "PHASER"), ("PatchGroupABlock3Sw", "SPECTRUM"),
                                ("PatchGroupABlock4Sw", "ENHANCER"), ("PatchGroupBBlock1Sw", "CHORUS"), ("PatchGroupBBlock2Sw", "DELAY"),
                                ("PatchGroupBBlock3Sw", "REVERB"))):
        r, c = divmod(i, 2)
        p.toggle(k, RX + c * 122, y + 54 + r * 50, 110, 38, n, lit=i > 3)
    p.header(RX, 1262, 452, "KEY MODE")
    p.toggle("PatchSoloSw", RX, 466, 110, 42, "SOLO")
    p.toggle("PatchSoloLegato", RX + 122, 466, 110, 42, "LEGATO")
    p.toggle("PatchPortamentoSw", RX, 520, 232, 42, "PORTAMENTO")
    return p


def banks_page():
    p = Page("BANKS", "BANKS", 1, seed=11)
    header(p)
    p.header(24, 560, 104, "BANKS", q=True)
    art.lcd_screen(p.bg, 18, 120, 566, 566)
    art.lcd_screen(p.bg, 584, 120, 1262, 566)
    names = ["Internal", "Preset A", "Preset B", "Pop", "Orchestral", "Vintage Synth", "World", "Dance"]
    for i in range(22):
        c, r = divmod(i, 11)
        p.tile("bank_slot_%d" % (i + 1), 24 + c * 270, 124 + r * 40, 264, 38, names[i] if i < len(names) else "", i == 1)
    p.header(590, 1262, 104, "PATCHES")
    pn = ["Killer Pad", "Pulse Pad", "Tria Bells", "DistSynChorus", "Velo Harmnix", "Syn Brass", "Fantasia", "Glass Voices",
          "Big Strings", "Analog Poly", "Soft Rhodes", "Slap Bass", "Sweep Pad", "JD Piano"]
    for i in range(28):
        c, r = divmod(i, 14)
        p.tile("patch_slot_%d" % (i + 1), 590 + c * 336, 124 + r * 31, 330, 29, pn[i % len(pn)], i == 0, 21.0)
    y = 580
    for x, key_, cap in ((24, "bank_page_prev", "< BANKS"), (456, "bank_page_next", "BANKS >")):
        p.momentary(key_, x, y, 110, 40, cap, size=15)
    p.kids.append(tui.label("Value", "150 580 290 40", remap=tui.P("bank_page_text"), just="horizontallyCentred verticallyCentred",
                            colour="ffe8eaec", style="Medium", case="Original", h=19.0))
    p.sample["bank_page_text$"] = "1 / 2"
    p.momentary("patch_page_prev", 590, y, 110, 40, "< PAGE", size=15)
    p.kids.append(tui.label("Value", "716 580 420 40", remap=tui.P("patch_page_text"), just="horizontallyCentred verticallyCentred",
                            colour="ffe8eaec", style="Medium", case="Original", h=19.0))
    p.sample["patch_page_text$"] = "Preset A   1 / 3"
    p.momentary("patch_page_next", 1152, y, 110, 40, "PAGE >", size=15)
    p.qlink_group((16, 92, 1268, 570), ["browse_bank_index", "preset", "patch_page_index"])
    return p


def common_page():
    p = Page("COMMON", "COMMON", 2, 0, seed=13)
    header(p)
    p.block(16, 96, 508, "PATCH", [("PatchLevel", "LEVEL", 1.0), ("PatchPan", "PAN", .5), ("PatchAnalogFeel", "ANALOG FEEL", .1),
                                   ("PatchVoicePriority", "PRIORITY", 0)])
    p.block(520, 96, 1012, "BEND / PORTAMENTO", [("PatchBendRangeUp", "BEND UP", .17), ("PatchBendRangeDown", "BEND DOWN", .05),
                                                 ("PatchPortamentoTime", "PORTA TIME", .3), ("PatchSoloSyncMaster", "SYNC MASTER", 0)])
    # structures: upstream's routing pictures follow the two type knobs
    for i, (pair, key_) in enumerate((("ab", "PatchStructureAB"), ("cd", "PatchStructureCD"))):
        y = 240 + i * 130
        p.header(24, 1004, y + 14, "STRUCTURE %s" % ("A - B" if pair == "ab" else "C - D"))
        p.knob(key_, 30, y + 20, 120, "TYPE", 0.2 if i == 0 else 0, "orange", 64)
        p.segments(key_, 170, y + 52, 330, 40, labels=["1", "2", "3", "4", "5", "6"], gap=8, sel=1 if i == 0 else 0)
        art.lcd_cell(p.bg, 560, y + 24, 996, y + 122)
        strip = asset("struct_%s.png" % pair, lambda: art.structure_strip(pair, 400))
        p.picture(key_, strip, 578, y + 26, 400, 94, 6, 1 if i == 0 else 0)
    p.qlink_group((16, 242, 508, 500), ["PatchStructureAB", "PatchStructureCD"])
    p.block(16, 500, 508, "TONE CONTROL SOURCE", [("PatchToneCtrlSrc1", "SOURCE 1", 0), ("PatchToneCtrlSrc2", "SOURCE 2", .2),
                                                  ("PatchOctaveSwitch", "OCTAVE SW", .5)], q=True, h=124, size=64)
    y = tone_switches(p, 106)
    p.header(RX, 1262, y + 40, "SOLO")
    p.toggle("PatchSoloSw", RX, y + 54, 110, 42, "SOLO")
    p.toggle("PatchSoloLegato", RX + 122, y + 54, 110, 42, "LEGATO")
    p.header(RX, 1262, 300, "PORTAMENTO")
    p.toggle("PatchPortamentoSw", RX, 314, 232, 42, "PORTAMENTO")
    p.segments("PatchPortamentoMode", RX, 368, RW, 42, gap=12)
    p.segments("PatchPortamentoType", RX, 422, RW, 42, gap=12)
    return p


def zones_page():
    p = Page("COMMON ZONES", "COMMON", 2, 1, seed=14)
    header(p)
    for t in range(4):
        L = "ABCD"[t]
        r, c = divmod(t, 2)
        x, y = 16 + c * 632, 108 + r * 250
        p.block(x, y, x + 616, "TONE %s KEY / VELOCITY" % L,
                [("PatchKeyRangeLow" + L, "KEY LOW", 0), ("PatchKeyRangeHigh" + L, "KEY HIGH", 1.0),
                 ("PatchVeloRange" + L, "VELO RANGE", 0), ("PatchVeloPoint" + L, "VELO POINT", .5),
                 ("PatchVeloFade" + L, "VELO FADE", 0)], "orange", h=170, size=98)
    return p


def fx_a_page():
    p = Page("FX GROUP A", "FX", 3, 0, seed=15)
    header(p)
    p.block(16, 96, 508, "DISTORTION", [("PatchDistortionType", "TYPE", 0), ("PatchDistortionDrive", "DRIVE", .5),
                                        ("PatchDistortionLevel", "LEVEL", .5)], "orange", h=148, size=88)
    p.block(520, 96, 1264, "PHASER", [("PatchPhaserManual", "MANUAL", .42), ("PatchPhaserRate", "RATE", .1),
                                      ("PatchPhaserDepth", "DEPTH", .5), ("PatchPhaserResonance", "RESONANCE", .5),
                                      ("PatchPhaserMix", "MIX", .5)], "blue", h=148, size=88)
    p.block(16, 260, 886, "SPECTRUM", [("PatchSpectrumBand%d" % i, "BAND %d" % i, .5) for i in range(1, 7)] +
            [("PatchSpectrumWidth", "WIDTH", .3)], "green", h=148, size=88)
    p.block(898, 260, 1264, "ENHANCER", [("PatchEnhancerSens", "SENS", .5), ("PatchEnhancerMix", "MIX", .5)], "orange", h=148, size=88)
    p.header(24, 1262, 432, "SWITCH")
    for i, n in enumerate(("DISTORTION", "PHASER", "SPECTRUM", "ENHANCER")):
        p.toggle("PatchGroupABlock%dSw" % (i + 1), 40 + i * 304, 446, 270, 46, n, lit=i == 0)
    p.block(16, 504, 508, "ORDER / BALANCE", [("PatchGroupASequence", "GROUP A ORDER", 0), ("PatchFxBalanceGroupB", "B BALANCE", .5)],
            "green", q=False, h=104, size=56)
    return p


def fx_b_page():
    p = Page("FX GROUP B", "FX", 3, 1, seed=16)
    header(p)
    p.block(16, 96, 640, "CHORUS", [("PatchChorusRate", "RATE", .05), ("PatchChorusDepth", "DEPTH", .5),
                                    ("PatchChorusDelayTime", "DELAY", .6), ("PatchChorusFeedback", "FEEDBACK", .5),
                                    ("PatchChorusLevel", "LEVEL", .5)], "blue", h=148, size=88)
    p.block(652, 96, 1264, "DELAY", [("PatchDelayCTap", "CENTRE", .43), ("PatchDelayLTap", "LEFT", .43), ("PatchDelayRTap", "RIGHT", .43),
                                     ("PatchDelayFeedback", "FEEDBACK", .55)], "green", h=148, size=88)
    p.block(652, 260, 1264, "DELAY LEVEL", [("PatchDelayCLevel", "CENTRE", .5), ("PatchDelayLLevel", "LEFT", .5),
                                            ("PatchDelayRLevel", "RIGHT", .5)], "green", h=148, size=88)
    p.block(16, 260, 640, "REVERB", [("PatchReverbType", "TYPE", .22), ("PatchReverbTime", "TIME", .2),
                                     ("PatchReverbLevel", "LEVEL", .5), ("PatchReverbHFDamp", "HF DAMP", .8)], "orange", h=148, size=88)
    p.block(16, 424, 640, "REVERB / ORDER", [("PatchReverbPreDelay", "PRE DELAY", .17), ("PatchReverbEarlyRef", "EARLY REF", 0),
                                             ("PatchGroupBSequence", "GROUP B ORDER", 0)], "green", q=False, h=130, size=66)
    p.header(660, 1256, 438, "DELAY MODE")
    p.segments("PatchDelayMode", 660, 460, 590, 48, gap=10)
    p.header(24, 1256, 564, "SWITCH")
    for i, n in enumerate(("CHORUS", "DELAY", "REVERB")):
        p.toggle("PatchGroupBBlock%dSw" % (i + 1), 120 + i * 360, 576, 300, 40, n, lit=True)
    return p


def eq_page():
    p = Page("FX EQ", "FX", 3, 2, seed=17)
    header(p)
    p.block(16, 108, 332, "EQ LOW", [("PatchEqLowFreq", "FREQ", 0), ("PatchEqLowGain", "GAIN", .5)], "blue", h=170, size=104)
    p.block(344, 108, 936, "EQ MID", [("PatchEqMidFreq", "FREQ", .5), ("PatchEqMidQ", "Q", 0), ("PatchEqMidGain", "GAIN", .5)], "green", h=170, size=104)
    p.block(948, 108, 1264, "EQ HIGH", [("PatchEqHighFreq", "FREQ", 1.0), ("PatchEqHighGain", "GAIN", .5)], "orange", h=170, size=104)
    for i in range(2):
        x = 16 + i * 632
        p.block(x, 320, x + 616, "EFFECT CONTROL %d" % (i + 1), [("PatchFxCtrlSrc%d" % (i + 1), "SOURCE", .2 * i),
                ("PatchFxCtrlDest%d" % (i + 1), "DESTINATION", 0), ("PatchFxCtrlDepth%d" % (i + 1), "DEPTH", .5)], "blue", h=170, size=104)
    return p


def tone_side(p, t):
    """The right column of every TONE page: the tone's own switch, wave source, filter type."""
    L = "ABCD"[t]
    p.header(RX, 1262, 106, "TONE %s" % L, col=art.ORANGE)
    p.toggle("tone_sw_%d" % t, RX, 120, RW, 42, "TONE %s ON" % L, lit=True, accent=art.ORANGE)
    p.header(RX, 1262, 196, "WAVE SOURCE")
    p.segments("Tone%sWaveSource" % L, RX, 210, RW, 40, gap=8)
    p.header(RX, 1262, 282, "TVF")
    p.segments("Tone%sTvfFilterMode" % L, RX, 296, RW, 40, gap=8, sel=2)


def tone_envelopes(p, t):
    L = "ABCD"[t]
    p.envelope_window(28, 408, 408, 612, "PITCH ENVELOPE", tui.jade_env("pitch", t), "pitch env %s" % L, mid=True,
                      sample=[(0, .5), (.12, .75), (.3, .55), (.5, .55), (.75, .5), (.9, .5)])
    p.envelope_window(450, 408, 830, 612, "FILTER ENVELOPE", tui.jade_env("filter", t), "filter env %s" % L,
                      sample=[(0, 0), (.08, 1), (.3, .8), (.55, .5), (.8, .5), (1, 0)])
    p.envelope_window(872, 408, 1252, 612, "AMP ENVELOPE", tui.jade_env("amp", t), "amp env %s" % L,
                      sample=[(0, 0), (.05, 1), (.25, .85), (.5, .7), (.8, .7), (1, 0)])


def tone_main_page(t):
    L = "ABCD"[t]
    k = lambda s: "Tone%s%s" % (L, s)
    p = Page("TONE %s" % L, "TONE %s" % L, 4, t, seed=20 + t)
    header(p)
    p.block(16, 92, 508, "WAVE", [(k("Wave"), "WAVE", .03), (k("PitchCoarse"), "COARSE", .5), (k("PitchFine"), "FINE", .5),
                                  (k("PitchEnvDepth"), "P.ENV DEPTH", .5)], "green")
    p.block(520, 92, 1012, "TVF", [(k("TvfCutoff"), "CUTOFF", .8), (k("TvfResonance"), "RESONANCE", .1), (k("TvfEnvDepth"), "ENV DEPTH", .6),
                                   (k("TvfKeyFollow"), "KEY FOLLOW", .25)], "blue")
    p.block(16, 228, 508, "TVA", [(k("TvaLevel"), "LEVEL", 1.0), (k("TvaPan"), "PAN", .49), (k("TvaEnvVelo"), "VELO SENS", .7),
                                  (k("VelocityCurve"), "VELO CURVE", .33)], "orange")
    p.block(520, 228, 1012, "FXM / PITCH", [(k("FxmDepth"), "FXM DEPTH", 0), (k("FxmColor"), "FXM COLOR", 0),
                                            (k("PitchRandom"), "RANDOM", 0), (k("PitchKeyFollow"), "KEY FOLLOW", .75)], "green")
    tone_side(p, t)
    # the wave's name on its own little LCD strip
    art.lcd_cell(p.bg, RX + 4, 352, 1258, 384)
    p.lcd_text("wavename_%d" % t, RX + 10, 352, RW - 20, 32, "1  Syn Saw 1", 22.0, "horizontallyCentred verticallyCentred")
    tone_envelopes(p, t)
    return p


def tone_lfo_page(t):
    L = "ABCD"[t]
    p = Page("TONE %s LFO" % L, "LFO %s" % L, 5, t, seed=30 + t)
    header(p)
    for n in (1, 2):
        k = lambda s: "Tone%sLfo%d%s" % (L, n, s)
        y = 92 + (n - 1) * 136
        p.block(16, y, 508, "LFO %d" % n, [(k("Waveform"), "WAVEFORM", 0), (k("Rate"), "RATE", .55), (k("Delay"), "DELAY", 0),
                                          (k("Fade"), "FADE", .5)], "green" if n == 1 else "blue")
        p.block(520, y, 1012, "LFO %d DEPTH" % n, [(k("DepthPitch"), "PITCH", .5), (k("DepthTvf"), "TVF", .5), (k("DepthTva"), "TVA", .5),
                                                   (k("Offset"), "OFFSET", .5)], "orange")
    tone_side(p, t)
    p.header(RX, 1262, 368, "LFO KEY TRIGGER")
    p.toggle("Tone%sLfo1KeyTrigger" % L, RX, 382, 110, 40, "LFO 1")
    p.toggle("Tone%sLfo2KeyTrigger" % L, RX + 122, 382, 110, 40, "LFO 2")
    tone_envelopes_low = [(28, 408, "filter", "FILTER ENVELOPE"), (524, 408, "amp", "AMP ENVELOPE")]
    for x, y, kind, title in tone_envelopes_low:
        p.envelope_window(x, 460, x + 468, 612, title, tui.jade_env(kind, t), "%s env %s lfo" % (kind, L),
                          sample=[(0, 0), (.08, 1), (.3, .8), (.55, .5), (.8, .5), (1, 0)])
    return p


def tone_ctrl_page(t):
    L = "ABCD"[t]
    p = Page("TONE %s CTRL" % L, "CTRL %s" % L, 6, t, seed=50 + t)
    header(p)
    for s in (1, 2):
        y = 92 + (s - 1) * 136
        for half, x in ((0, 16), (1, 520)):
            ctl = []
            for i in (1 + 2 * half, 2 + 2 * half):
                ctl += [("Tone%sCs%dDest%d" % (L, s, i), "DEST %d" % i, .36 if i % 2 else .55), ("Tone%sCs%dDepth%d" % (L, s, i), "DEPTH %d" % i, .5)]
            p.block(x, y, x + 492, "CONTROL SOURCE %d" % s, ctl, "green" if s == 1 else "blue")
    p.block(16, 372, 508, "TONE DELAY / BIAS", [("Tone%sToneDelayMode" % L, "DELAY MODE", 0), ("Tone%sToneDelayTime" % L, "DELAY TIME", 0),
                                               ("Tone%sTvaBiasPoint" % L, "BIAS POINT", .47), ("Tone%sTvaBiasLevel" % L, "BIAS LEVEL", .5)], "orange", q=False, h=122, size=60)
    p.block(520, 372, 1012, "ENVELOPE VELOCITY", [("Tone%sPEnvVelo" % L, "PITCH", .5), ("Tone%sTvfEnvVelo" % L, "TVF", .6),
                                                  ("Tone%sTvfEnvTimeVelo" % L, "TVF TIME", .5), ("Tone%sTvaEnvTimeVelo" % L, "TVA TIME", .5)], "orange", q=False, h=122, size=60)
    p.block(16, 500, 508, "TIME KEY FOLLOW", [("Tone%sPEnvTimeKF" % L, "PITCH", .5), ("Tone%sTvfEnvTimeKF" % L, "TVF", .5),
                                             ("Tone%sTvaEnvTimeKF" % L, "TVA", .5), ("Tone%sPEnvTimeVelo" % L, "PITCH VELO", .5)], "green", q=False, h=124, size=60)
    p.block(520, 500, 1012, "PAN / BIAS", [("Tone%sTvaPanKeyFollow" % L, "PAN KF", .5), ("Tone%sTvaBiasDir" % L, "BIAS DIR", 0)], "blue", q=False, h=124, size=60)
    tone_side(p, t)
    p.header(RX, 1262, 368, "SWITCHES")
    for i, (s, n) in enumerate((("BenderSw", "BENDER"), ("HoldControlSw", "HOLD"), ("SyncSlaveSw", "SYNC"))):
        p.toggle("Tone%s%s" % (L, s), RX, 382 + i * 52, RW, 40, n, lit=i < 2)
    return p


def tone_waves_page(t):
    L = "ABCD"[t]
    p = Page("TONE %s WAVES" % L, "WAVES %s" % L, 7, t, seed=40 + t)
    header(p)
    p.header(24, 1000, 104, "WAVES", q=True)
    art.lcd_screen(p.bg, 18, 120, 1008, 530)
    names = ["Syn Saw 1", "Syn Saw 2", "FM Pulse", "Solid Bass", "Pulse Wave", "Soft Pad A", "JD Piano", "Voice Aah"]
    for i in range(24):
        c, r = divmod(i, 8)
        p.tile("wavetile_%d_%d" % (t, i + 1), 24 + c * 328, 124 + r * 50, 322, 44, "%d  %s" % (i + 1, names[i % 8]), i == 3)
    p.momentary("wavepage_prev_%d" % t, 24, 560, 110, 40, "< PAGE", size=15)
    p.kids.append(tui.label("Value", "150 560 460 40", remap=tui.P("wavepage_%d" % t), just="horizontallyCentred verticallyCentred",
                            colour="ffe8eaec", style="Medium", case="Original", h=19.0))
    p.sample["wavepage_%d$" % t] = "1 / 17"
    p.momentary("wavepage_next_%d" % t, 626, 560, 110, 40, "PAGE >", size=15)
    tone_side(p, t)
    art.lcd_cell(p.bg, RX + 4, 352, 1258, 384)
    p.lcd_text("wavename_%d" % t, RX + 10, 352, RW - 20, 32, "4  Solid Bass", 22.0, "horizontallyCentred verticallyCentred")
    p.knob("Tone%sWave" % L, RX, 410, RW, "WAVE", .03, "green", 100)
    p.qlink_group((16, 92, 1012, 540), ["Tone%sWave" % L])
    return p


def all_pages():
    pages = [play_page(), banks_page(), common_page(), zones_page(), fx_a_page(), fx_b_page(), eq_page()]
    for page in (tone_main_page, tone_lfo_page, tone_ctrl_page, tone_waves_page):
        pages += [page(t) for t in range(4)]
    return pages
