"""The print on the panel, one picture for each kind of page:   python tools/panel_paint.py  -> tools/chassis/print_<kind>.png

Colours, lettering and the front panel's own print are in look.py. All artwork is original; the only mark is our own.
"""
import os

from PIL import Image, ImageDraw

import art
import gc_mark
import ink
import look
import panel_geom as G

S = ink.S
OUT = os.path.join(ink.HERE, "chassis")


def note(d, kind, c, ids):
    x0, y0, x1, _ = G.frame(kind, c)
    first = next(r for r, i in enumerate(ids) if i and i[0] == "=")
    y = G.cell(kind, c, first)[1] + 22
    for i in ids[first:]:
        for t in i[1:].split("|"):
            ink.text(d, x0 + 18, y, t, 23, look.SOFT, "lm", "medium", fit=x1 - x0 - 30)
            y += 31


def paint(kind):
    im = Image.new("RGB", (G.W * S, G.H * S), look.PANEL)
    d = ImageDraw.Draw(im)
    art.backdrop(im, d, kind)
    x0, y0, x1, y1 = G.STRIP
    art.header(im, d)
    gc_mark.stamp(im, (x0 + 8) * S, int(((y0 + y1) / 2 - 50 / gc_mark.ASPECT) * S), 100 * S, look.INK)
    if G.front(kind):
        art.paint_front(im, d)
    for c, (caption, ids) in enumerate(G.columns(kind)):
        if caption is None: continue
        art.block(im, d, G.frame(kind, c), caption)
        if any(i and i[0] == "=" for i in ids): note(d, kind, c, ids)
    art.extra(im, d, kind)
    for item, q, c, r in G.cells(kind):
        p, info = G.parts(kind, q), look.info(item)
        if info["type"] == "knob":
            ink.marks(d, *p["knob"], G.knob_r(kind), info["choices"], info["bipolar"], look.INK, look.RULE, look.ACCENT)
        x, y = p["name"]
        room = q[2] - 6 - x - (18 if info["dot"] else 0)
        name = look.short(kind, item)
        if info["type"] == "read": x = q[0] + 14; room = q[2] - 10 - x
        w = ink.text(d, x, y, name, 21 if G.front(kind) else 24, look.INK, "lm", "semi", 1.0, fit=room)
        if info["dot"]: ink.dot(d, x + w + 11, y, 4.5, look.LIT)
    im.save(os.path.join(OUT, "print_%s.png" % look.slug(kind)))


if __name__ == "__main__":
    os.makedirs(OUT, exist_ok=True)
    art.once(OUT)
    for k in look.KINDS: paint(k)
    print("print: %d plates for %d pages" % (len(look.KINDS), len(look.TABS)))
