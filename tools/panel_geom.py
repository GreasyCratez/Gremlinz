"""Where everything sits (screen pixels, 1280 x 628). panel_paint.py, render_plates.py and make_skin.py all read this file, so
the print, the hardware and the touch areas cannot drift apart. The same file serves Gremlinz and Serpentz; what differs is in look.py.

Page 1 ("front"): the instrument's own panel on top (look.py), four compact Q-Link columns below.
Every other page: four Q-Link columns of four.
"""
import look

W, H = 1280, 628
PPU = 100.0
TILT = 15.0
STRIP = (16, 6, 1264, 62)                     # the header
TITLE = (392, 8, 850, 60)                     # page name and one line about it, drawn by the skin
SOUND = [(880 + 128 * k, 8, 1004 + 128 * k, 60) for k in range(3)]
LAMP = (852, 22, 876, 46)
FRONT = (16, 68, 1264, 342)                   # page 1's own panel
COL_X, COL_W, COL_GAP = 16, 306, 8


def front(kind):
    return kind == look.KINDS[0]


def knob_r(kind):
    return 22 if front(kind) else 28


def knob_box(kind):
    return 52 if front(kind) else 72                # what turns the knob; inside its cell, or the next cell takes the finger


def columns(kind):
    return look.COLUMNS[kind]


def frame(kind, c):
    x = COL_X + c * (COL_W + COL_GAP)
    return (x, 350, x + COL_W, 624) if front(kind) else (x, 70, x + COL_W, 622)


def cell(kind, c, r):
    x = COL_X + c * (COL_W + COL_GAP)
    if front(kind):
        return (x + 4, 377 + 61 * r, x + COL_W - 4, 377 + 61 * r + 60)
    return (x + 4, 100 + 130 * r, x + COL_W - 4, 100 + 130 * r + 126)


def parts(kind, q):
    """knob centre, name's left-middle point, value window."""
    x0, y0, x1, y1 = q
    if front(kind):
        return dict(knob=(x0 + 38, y0 + 34), name=(x0 + 80, y0 + 13), window=(x0 + 78, y0 + 27, x1 - 8, y0 + 57))
    return dict(knob=(x0 + 52, y0 + 72), name=(x0 + 102, y0 + 40), window=(x0 + 100, y0 + 60, x1 - 8, y0 + 104))


def cells(kind):
    """[(item, rect, column, row)]; an item is a parameter's name. None = empty, "=text" = a line of a note."""
    return [(i, cell(kind, c, r), c, r) for c, (_, ids) in enumerate(columns(kind)) for r, i in enumerate(ids) if i and i[0] != "="]
