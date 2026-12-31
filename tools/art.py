"""Gremlinz's artwork, drawn from code: the panel's print, the display, the strips and dots that move."""
import math

from PIL import Image, ImageDraw, ImageFilter

import ink
import look as L
import panel_geom as G

S = ink.S


def once(out): pass


def backdrop(im, d, kind): pass


# ---- header and blocks ------------------------------------------------------------------------------------------------
def header(im, d):
    x0, y0, x1, y1 = G.STRIP
    d.rectangle([x0 * S, (y1 - 2) * S, x1 * S, (y1 + 0.5) * S], fill=L.ACCENT)
    ink.text(d, 142, (y0 + y1) / 2.0 - 2, "GREMLINZ", 38, L.INK, "lm", "bold", 2.0)


def block(im, d, box, title):
    """A name in white over a thin white line, as wide as its controls. No boxes."""
    x0, y0, x1, y1 = box
    ink.text(d, x0 + 6, y0 + 10, title, 20, L.INK, "lm", "bold", 1.0)
    ink.line(d, [(x0 + 6, y0 + 23), (x1 - 6, y0 + 23)], L.INK, 1.4)


def dot_at(col, row):
    m = L.MATRIX
    x = m["x0"] + m["w"] * (col + 0.5)
    return (x, m["top"] + m["row"] * row + m["row"] / 2.0, 7) if row < 4 else (x, m["slot0"] + m["slot"] * (row - 4) + m["slot"] / 2.0, 4.5)


def zigzag(d, x0, y0, x1, y1):
    """The pressed pattern of a touch strip: nested arrowheads that point away from the middle."""
    c, mid, h = (x0 + x1) / 2.0, (y0 + y1) / 2.0, 9
    for k in range(int((y1 - y0) / 2 // 11)):
        for q in (-1, 1):
            y = mid + q * (8 + 11 * k)
            if y0 + 8 < y + q * h < y1 - 8: ink.line(d, [(x0 + 9, y), ((x0 + c) / 2 + 2, y + q * h), (c, y), ((c + x1) / 2 - 2, y + q * h), (x1 - 9, y)], L.RULE, 1.5)


def paint_front(im, d):
    m = L.MATRIX
    block(im, d, m["frame"], "MATRIX")
    for c, (_, t) in enumerate(L.MATRIX_SOURCES):
        ink.text(d, m["x0"] + m["w"] * (c + 0.5), m["top"] - 16, t, 20, L.INK, "mm")
        x, y0, _ = dot_at(c, 0)
        ink.line(d, [(x, y0), (x, dot_at(c, 12)[1])], L.RULE, 1.2)
    for r, t in enumerate(("PITCH", "WAVE", "TIMBRE", "CUTOFF")):
        y = dot_at(0, r)[1]
        ink.text(d, 24, y, t, 19, L.INK, "lm", fit=58)
        ink.line(d, [(m["x0"] + 6, y), (m["x0"] + m["w"] * 7 - 6, y)], L.RULE, 1.2)
    for r in range(4, 13):
        y = dot_at(0, r)[1]
        ink.line(d, [(m["x0"] + 6, y), (m["x0"] + m["w"] * 7 - 6, y)], (92, 96, 102), 1.0)
    a, b = m["slot0"] + 3, m["slot0"] + m["slot"] * 9 - 3
    ink.line(d, [(82, a), (76, a), (76, b), (82, b)], L.BLUE, 1.3)
    for k, t in enumerate(("SLOTS", "1 - 9")): ink.text(d, 24, (a + b) / 2 - 11 + 22 * k, t, 19, L.BLUE, "lm", fit=48)
    for c in range(7):
        for r in range(13):
            x, y, rad = dot_at(c, r)
            ink.dot(d, x, y, rad, (18, 19, 21), L.RULE, 1.2)
    block(im, d, (432, 68, 852, 342), "DISPLAY")
    block(im, d, (860, 68, 1264, 342), "TOUCH STRIPS")
    for _, t, (x0, y0, x1, y1) in L.STRIPS:
        ink.rr(d, (x0 + 26, y0, x1, y1), 7, (30, 32, 36), L.RULE, 1.4)
        zigzag(d, x0 + 26, y0, x1, y1)
        ink.text(d, (x0 + 26 + x1) / 2, 325, t, 21, L.INK, "mm", "semi", 0.6)


def paint_grid(im, d):
    """MATRIX: lines from every source to every goal, a socket where they cross."""
    x1, y1 = L.GX + L.GW * 13, L.GY + L.GH * 7
    for r, t in enumerate(L.GRID_ROWS):
        x0, y0, _, b = L.grid_row(r)
        y = (y0 + b) / 2
        ink.text(d, x0 + 8, y, t, 24, L.INK, "lm", "semi", 0.6, fit=80)
        ink.line(d, [(L.GX - 4, y), (x1 - 6, y)], (92, 96, 102), 1.2)
    for c, t in enumerate(L.GRID_COLS):
        a, y0, b, y2 = L.grid_head(c)
        x = (a + b) / 2
        ink.line(d, [(x, y2), (x, y1 - 8)], (92, 96, 102), 1.2)
        if c < 4: ink.text(d, x, (y0 + y2) / 2, t, 24, L.INK, "mm", "semi", 0.4, fit=82)
        else:
            ink.rr(d, (a + 3, y0 + 2, b - 3, y2 - 2), 6, (26, 28, 31), L.BLUE, 1.3)
            ink.text(d, x, y0 + 17, t, 21, L.BLUE, "mm", "semi", fit=78)
    for r in range(7):
        for c in range(13):
            a, y0, b, y2 = L.grid_cell(r, c)
            ink.dot(d, (a + b) / 2, (y0 + y2) / 2, 9, (18, 19, 21), L.RULE, 1.4)
    a, y0, b, y2 = L.AMOUNT_BAR
    lo, hi = a + 17, b - 17                                       # where the cap's middle travels
    ink.rr(d, (a, y0 + 18, b, y2 - 18), 9, (18, 19, 21), L.RULE, 1.2)
    for k in range(9):
        x = lo + (hi - lo) * k / 8.0
        ink.line(d, [(x, y0 + 5), (x, y0 + 13)], L.ACCENT if k == 4 else L.INK if k % 4 == 0 else L.RULE, 2.0 if k % 4 == 0 else 1.2)
    a, y0, b, y2 = L.ZERO_KEY
    ink.rr(d, (a + 2, y0 + 2, b - 2, y2 - 2), 7, (26, 28, 31), L.RULE, 1.4)
    ink.text(d, (a + b) / 2, (y0 + y2) / 2, "ZERO", 25, L.INK, "mm", "bold", 0.8)


def extra(im, d, kind):
    if kind == "MATRIX": paint_grid(im, d)
    if kind == "STEPS":
        for t, y in (("LFO 1", 80), ("LFO 2", 398)): ink.text(d, 650, y, t, 20, L.INK, "lm", "bold", 1.0)
        ink.line(d, [(650, 93), (1258, 93)], L.INK, 1.4)
        ink.line(d, [(714, 398), (1258, 398)], L.INK, 1.4)
        for i in range(16):
            x0, y0, x1, y1 = L.step_rect(i)
            ink.rr(d, (x0 + 3, y0 + 4, x1 - 3, y1 - 4), 4, (26, 28, 31), L.RULE, 1.2)
            ink.text(d, (x0 + x1) / 2, (y0 + y1) / 2, str(i + 1), 22, L.INK, "mm")
    if kind == "CYCLE":                                            # what the three times are
        x0, _, x1, _ = G.frame(kind, 3)
        block(im, d, G.frame(kind, 3), "STAGES")
        a, b, c, e = x0 + 24, x0 + 104, x0 + 184, x1 - 24
        ease = lambda p, q, u, v: [(p + (q - p) * t / 20.0, u + (v - u) * (t / 20.0) ** 0.6) for t in range(21)]
        ink.line(d, ease(a, b, 300, 190) + [(c, 190)] + ease(c, e, 190, 300), L.INK, 2.4)
        for x in (b, c): ink.line(d, [(x, 190), (x, 312)], L.RULE, 1.0)
        for x, t in (((a + b) / 2, "RISE"), ((b + c) / 2, "HOLD"), ((c + e) / 2, "FALL")): ink.text(d, x, 330, t, 22, L.BLUE, "mm")
    if kind == "LFO":                                              # the shapes
        x0, _, x1, _ = G.frame(kind, 3)
        block(im, d, G.frame(kind, 3), "SHAPES")
        f = [("SINE", lambda t: math.sin(math.tau * t)), ("TRIANGLE", lambda t: 1 - 4 * abs((t + 0.25) % 1 - 0.5)), ("SAW", lambda t: 1 - 2 * t), ("SQUARE", lambda t: 1 if t < 0.5 else -1)]
        for k, (t, g) in enumerate(f):
            y = 172 + 130 * k
            ink.line(d, [(x0 + 24 + 100 * i / 60.0, y - 24 * g(i / 60.0)) for i in range(60)], L.INK, 2.4)
            ink.text(d, x0 + 150, y, t, 23, L.BLUE, "lm")


# ---- what moves ---------------------------------------------------------------------------------------------------------
def rgba(c, a=255): return tuple(c) + (a,)


def strip(frames):
    w, h = frames[0].size
    im = Image.new("RGBA", (w, h * len(frames)))
    for i, f in enumerate(frames): im.paste(f, (0, i * h))
    return im


def canvas(w, h, s=4):
    im = Image.new("RGBA", (int(w * s), int(h * s)))
    return im, ImageDraw.Draw(im)


def glow(im, r, gain=1.0):
    halo = im.filter(ImageFilter.GaussianBlur(r))
    halo.putalpha(halo.getchannel("A").point(lambda v: min(255, int(v * gain))))
    halo.alpha_composite(im)
    return halo


def dots(big):
    """17 frames of a matrix point: dark in the middle; white adds, blue takes away."""
    w = 23 if big else 15
    rad, out = (7 if big else 4.5), []
    for f in range(17):
        im, d = canvas(w, w, 6)
        v = (f - 8) / 8.0
        if f != 8:
            col = L.INK if v > 0 else L.BLUE
            a = 0.35 + 0.65 * abs(v)
            ink.dot(d, w / 2.0, w / 2.0, rad - 1, tuple(int(24 + (k - 24) * a) for k in col) + (255,), s=6)
            im = glow(im, 9, 0.9 * a)
        out.append(im.resize((w, w), Image.LANCZOS))
    return strip(out)


POINTS, PW, PH = 24, 15, 160
WAVE_AT = (L.FACE[0] + 12, L.FACE[1] + 54)


def point():
    """17 frames of one point of the wave: a white bar from the middle line."""
    out = []
    for f in range(17):
        im = Image.new("RGBA", (PW, PH))
        d = ImageDraw.Draw(im)
        z, y = PH // 2, PH // 2 - int(round((f - 8) / 8.0 * (PH / 2 - 4)))
        d.rectangle([1, min(y, z), PW - 3, max(y, z)], fill=rgba(L.VALUE, 74))
        d.rectangle([1, y - 2, PW - 3, y + 1], fill=rgba(L.VALUE))
        out.append(im)
    return strip(out)


def meter():
    """16 frames of the level: 15 blocks."""
    out = []
    for f in range(16):
        im = Image.new("RGBA", (12, PH))
        d = ImageDraw.Draw(im)
        for k in range(15): d.rectangle([0, PH - 4 - 10 * k - 7, 11, PH - 4 - 10 * k], fill=rgba(L.VALUE) if k < f else (62, 66, 72, 255))
        out.append(im)
    return strip(out)


def ladder(h, n=21):
    """The lights beside a touch strip."""
    w, out, m = 20, [], 12
    for f in range(n):
        im, d = canvas(w, h)
        for k in range(m):
            on = f and k <= (f / (n - 1.0)) * (m - 1) + 0.01
            ink.dot(d, w / 2.0, h - 10 - k * (h - 20) / (m - 1.0), 3.4, rgba(L.BLUE) if on else (64, 68, 74, 255), s=4)
        out.append(glow(im, 7, 0.5).resize((w, h), Image.LANCZOS))
    return strip(out)


def bar(n=21):
    """One step's height, -100 to 100, from the zero line."""
    w, h, out = L.STEP_W, L.STEP_H, []
    for f in range(n):
        im, d = canvas(w, h, 3)
        v, z = f / (n - 1.0) * 2 - 1, h / 2.0
        ink.rr(d, (4, 3, w - 4, h - 3), 4, (30, 32, 36, 255), s=3)
        if abs(v) > 0.01:
            y = z - v * (z - 6)
            ink.rr(d, (5, min(y, z), w - 5, max(y, z)), 3, rgba(L.VALUE if v > 0 else L.BLUE), s=3)
        ink.line(d, [(4, z), (w - 4, z)], rgba(L.VALUE), 1.6, 3)
        out.append(im.resize((w, h), Image.LANCZOS))
    return strip(out)


def lamp():
    """Link: off, searching, connected, blocked, keys twice."""
    out = []
    for c in ((60, 62, 64), (246, 196, 72), (84, 182, 238), (240, 60, 50), (240, 90, 210)):
        im, d = canvas(24, 24)
        ink.dot(d, 12, 12, 7, rgba(c), (20, 20, 20, 255), 1, 4)
        out.append((glow(im, 9, 0.8) if c[0] > 60 else im).resize((24, 24), Image.LANCZOS))
    return strip(out)


# ---- MATRIX, live
def pitch_semis(n):                                                # pitchAmount() of gm_engine.h
    m = abs(n) / 100.0
    return math.copysign(300 * m * m if m < 0.2 else 60 * m, n)


def amounts(pitch):
    """201 frames, one for each amount: nothing at 0, else the number over a bar; white adds, blue takes away."""
    w, h, out = 80, 40, []
    for n in range(-100, 101):
        im, d = canvas(w, h, 3)
        if n:
            col = L.VALUE if n > 0 else L.BLUE
            ink.rr(d, (1, 1, w - 1, h - 1), 6, (18, 19, 21, 255), rgba(col), 1.4, 3)
            t = "%+d" % n
            if pitch:
                s = pitch_semis(n)
                t = "%+.2f" % s if abs(s) < 1 else ("%+.1f" % s).replace(".0", "")
            ink.text(d, w / 2, 16, t, 24, rgba(col), "mm", "bold", fit=w - 8, s=3)
            z = w / 2
            x = z + n / 100.0 * (z - 6)
            d.rectangle([min(z, x) * 3, 31 * 3, max(z, x) * 3, 35 * 3], fill=rgba(col))
        out.append(im.resize((w, h), Image.LANCZOS))
    return strip(out)


def ring(w, h, fill=30, r=8):
    im, d = canvas(w, h)
    ink.rr(d, (2, 2, w - 2, h - 2), r, rgba(L.ACCENT if fill == 30 else L.BLUE, fill), rgba(L.ACCENT if fill == 30 else L.BLUE), 2.6, 4)
    return im.resize((w, h), Image.LANCZOS)


def cap():
    im, d = canvas(34, 50)
    ink.rr(d, (2, 2, 32, 48), 6, (64, 67, 73, 255), (14, 15, 17, 255), 1.6, 4)
    ink.rr(d, (4, 4, 30, 24), 5, (84, 88, 95, 255), s=4)
    d.rectangle([15.5 * 4, 7 * 4, 18.5 * 4, 43 * 4], fill=rgba(L.INK))
    return im.resize((34, 50), Image.LANCZOS)


def pick_panel():
    x0, y0, x1, y1 = L.PICK
    w, h = x1 - x0, y1 - y0
    im, d = canvas(w, h, 2)
    ink.rr(d, (1, 1, w - 1, h - 1), 10, (24, 26, 29, 255), rgba(L.BLUE), 2, 2)
    ink.text(d, 18, 29, "WHAT DOES THIS SLOT MOVE?", 28, rgba(L.INK), "lm", "bold", 1, s=2)
    ink.rr(d, (w - 142, 6, w - 8, 54), 7, (44, 47, 52, 255), rgba(L.RULE), 1.4, 2)
    ink.text(d, w - 75, 30, "CLOSE", 24, rgba(L.INK), "mm", "bold", 1, s=2)
    for c, (title, names) in enumerate(L.PICK_COLS):
        a = L.pick_cell(c, 0)
        ink.text(d, a[0] + 6, 70, title, 22, rgba(L.BLUE), "lm", "semi", s=2, fit=114)
        for r, t in enumerate(names):
            a = L.pick_cell(c, r)
            ink.rr(d, (a[0] + 3, a[1] + 4, a[2] - 3, a[3] - 4), 7, (44, 47, 52, 255), (96, 100, 108, 255), 1.2, 2)
            ink.text(d, (a[0] + a[2]) / 2, (a[1] + a[3]) / 2, t, 24, rgba(L.INK), "mm", "semi", s=2, fit=112)
    return im.resize((w, h), Image.LANCZOS)


def skin_grid(k):
    clear = k.asset("hit_area.png", lambda: Image.new("RGBA", (8, 8)))
    inside = lambda q: (q[2] - q[0], q[3] - q[1])
    row, spot = k.asset("grid_row.png", lambda: ring(*inside(L.grid_row(0)), 60)), k.asset("grid_spot.png", lambda: ring(L.GW, L.GH))
    for r, (src, _) in enumerate(L.MATRIX_SOURCES): k.button("Row " + src, "Edit Source", L.grid_row(r), r, 7, row)
    for c in range(4, 13):
        a, y0, b, y2 = L.grid_head(c)
        k.live("Slot %d goal" % (c - 3), "Slot %d To" % (c - 3), (a + 5, y0 + 27, b - 5, y2 - 4), 22, "horizontallyCentred")
        k.button("Set slot %d" % (c - 3), "Open List", L.grid_head(c), c - 3, 16, clear)
    strips = [k.asset("grid_%s.png" % n, lambda p=p: amounts(p)) for n, p in (("pitch", True), ("amount", False))]
    for r, (src, _) in enumerate(L.MATRIX_SOURCES):
        for c, name in enumerate(L.MATRIX_ROWS):
            q = L.grid_cell(r, c)
            k.picture("%s %s" % (src, name), strips[0 if c == 0 else 1], 201, "%s>%s" % (src, {"Timbre": "Timb", "Cutoff": "Cut"}.get(name, name)), q[0] + 4, q[1] + 10)
            k.button("Point %s %s" % (src, name), "Point", q, r * 13 + c, 91, spot)
    a, b = L.WINDOWS["MATRIX"]
    k.live("Point now", "Point", (a[0] + 12, a[1], a[2] - 6, a[3]), 30)
    k.live("Amount now", "Point Amount", (b[0] + 12, b[1], b[2] - 6, b[3]), 30)
    k.bar("Point Amount", "Point Amount", L.AMOUNT_BAR, "grid_cap.png", cap)
    z = L.ZERO_KEY
    k.button("Zero Point", "Zero Point", z, 1, 1, k.asset("grid_zero.png", lambda: ring(*inside(z), 60)))
    w = L.PICK[2] - L.PICK[0]
    a = L.pick_cell(0, 0)
    lit = k.asset("pick_on.png", lambda: ring(a[2] - a[0], a[3] - a[1], 60))
    goals = L.PARAMS[L.ID["Slot Goes To"]]["choices"]
    names = [(c, r, t) for c, (_, ts) in enumerate(L.PICK_COLS) for r, t in enumerate(ts)]
    assert sorted(t for _, _, t in names) == sorted(goals)
    kids = [("still", "List", (0, 0, w, L.PICK[3] - L.PICK[1]), clear, clear, 15, 16), ("Close", "List", (w - 148, 2, w - 2, 58), clear, clear, 0, 16)]
    kids += [("Goal " + t, "Goal", L.pick_cell(c, r), lit, clear, goals.index(t), len(goals)) for c, r, t in names]
    k.window("Goals", "pick_panel.png", pick_panel, L.PICK, kids, "IndexedEnabling/15/16/Parameter %d" % L.ID["Open List"], {"List": "Open List", "Goal": "Slot Goes To"})


# ---- page 1 and STEPS, live (called by make_skin.py) -----------------------------------------------------------------------
def skin(k, kind):
    k.picture("Link lamp", k.asset("lamp.png", lamp), 5, "Link", G.LAMP[0], G.LAMP[1])
    if kind == "MATRIX": skin_grid(k)
    if kind == "PLAY":
        m = L.MATRIX
        big, small = k.asset("dot_big.png", lambda: dots(True)), k.asset("dot_small.png", lambda: dots(False))
        on = k.asset("column.png", lambda: column_light())
        for c, (src, _) in enumerate(L.MATRIX_SOURCES):
            for r, row in enumerate(L.MATRIX_ROWS):
                x, y, _ = dot_at(c, r)
                w = 23 if r < 4 else 15
                k.picture("%s %s" % (src, row), big if r < 4 else small, 17, "%s>%s" % (src, {"Timbre": "Timb", "Cutoff": "Cut"}.get(row, row)), int(x - w / 2.0 + 0.5), int(y - w / 2.0 + 0.5))
        for c, (src, _) in enumerate(L.MATRIX_SOURCES):                    # above the dots, or they take the taps
            x = m["x0"] + m["w"] * c
            k.button("Source " + src, "Edit Source", (x, 98, x + m["w"], 336), c, 7, on)
        x0, y0, x1, y1 = L.FACE
        k.still("field", field, x0, y0)
        for o, x in (("A", x0 + 36), ("B", x0 + 224)): k.live("Osc %s now" % o, "Osc %s Type" % o, (x, y0 + 8, x + 156, y0 + 42), 26)
        for n in range(POINTS): k.picture("wave %d" % (n + 1), k.asset("point.png", point), 17, "Pic M%d" % (n + 1), WAVE_AT[0] + PW * n - (0 if n < 24 else 0), WAVE_AT[1])
        k.picture("meter", k.asset("meter.png", meter), 16, "Level", x1 - 18, WAVE_AT[1])
        for name, _, (a, b, c, e) in L.STRIPS:
            k.picture(name + " lights", k.asset("ladder.png", lambda: ladder(e - b)), 21, name, a, b)
            k.slider(name, (a, b, c, e))
    if kind == "STEPS":
        for n in (1, 2):
            for i in range(16): k.picture("LFO %d step %d" % (n, i + 1), k.asset("bar.png", bar), 21, "St%d Amp %d" % (n, i + 1), L.STEP_X + L.STEP_W * i, L.STEP_AT[n])
        for i in range(16): k.button("Step %d" % (i + 1), "Edit Step", L.step_rect(i), i, 16, k.asset("step_on.png", step_key))


def field():
    """What stands still in the display: A and B in small boxes, a line under them."""
    x0, y0, x1, y1 = L.FACE
    im, d = canvas(x1 - x0, y1 - y0)
    for t, x in (("A", 12), ("B", 200)):
        ink.rr(d, (x, 14, x + 22, 37), 3, rgba(L.VALUE), s=4)
        ink.text(d, x + 11, 25, t, 20, (14, 15, 17, 255), "mm", "bold", s=4)
    ink.line(d, [(12, 47), (x1 - x0 - 12, 47)], (110, 116, 124, 255), 1.0, 4)
    return im.resize((x1 - x0, y1 - y0), Image.LANCZOS)


def column_light():
    im, d = canvas(L.MATRIX["w"], 238)
    ink.rr(d, (1.5, 1.5, L.MATRIX["w"] - 1.5, 236.5), 8, rgba(L.BLUE, 38), rgba(L.BLUE), 2.2, 4)
    return im.resize((L.MATRIX["w"], 238), Image.LANCZOS)


def step_key():
    x0, y0, x1, y1 = L.step_rect(0)
    w, h = x1 - x0, y1 - y0
    im, d = canvas(w, h)
    ink.rr(d, (3, 4, w - 3, h - 4), 7, rgba(L.BLUE, 60), rgba(L.BLUE), 2.6, 4)
    return im.resize((w, h), Image.LANCZOS)


def tile(page1):
    """The Sounds mode tile's background: the panel's four orange knobs over a white line."""
    im = Image.new("RGB", (810, 330), L.PANEL)
    d = ImageDraw.Draw(im)
    d.rectangle([0, 300, 810, 330], fill=L.ACCENT)
    for k in range(4):
        x, y = 105 + 200 * k, 152
        d.ellipse([x - 92, y - 92, x + 92, y + 92], outline=(150, 154, 160), width=5)
        d.ellipse([x - 76, y - 70, x + 76, y + 82], fill=(20, 21, 24))
        d.ellipse([x - 74, y - 74, x + 74, y + 74], fill=(206, 62, 18))
        d.ellipse([x - 58, y - 60, x + 58, y + 56], fill=(242, 92, 36))
        a = math.radians(-120 + 80 * k)
        d.line([(x + 20 * math.sin(a), y - 20 * math.cos(a)), (x + 66 * math.sin(a), y - 66 * math.cos(a))], fill=(255, 255, 255), width=12)
    return im
