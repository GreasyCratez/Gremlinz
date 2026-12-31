"""The live parts on top of the baked panel:   python tools/make_skin.py build/params.json skins --preview docs/skin-preview

The plates (tools/chassis/, from panel_paint.py and Blender, checked in) hold everything that stands still. This script needs only Pillow
and NumPy and writes skins/ (TUI.json, Q-Links.json, PNGs): engraved pointers for the knobs, live values, lit keys, page titles, the
Sound keys of the header, and whatever art.skin() adds to a page. The same file serves Gremlinz and Serpentz.
"""
import argparse
import json
import os
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter

here = Path(__file__).resolve().parent
sdk = Path(os.getenv("MPC_SDK", here.parents[2]))
sys.path[:0] = [str(here), str(sdk / "tools")]
import art  # noqa: E402
import ink  # noqa: E402
import look as L  # noqa: E402
import panel_geom as G  # noqa: E402
from gen_ui import Obj, action, button_data, component_definition as comp, dump_json, entry, knob_filmstrip_data, knob_overlay_data, obj, overlay_component  # noqa: E402
from knob_indent_line import indent_line_strip  # noqa: E402

ap = argparse.ArgumentParser()
ap.add_argument("params", type=Path); ap.add_argument("out", type=Path); ap.add_argument("--preview", type=Path, required=True)
args = ap.parse_args()
for path in (args.out, args.preview): path.mkdir(parents=True, exist_ok=True)
P = json.loads(args.params.read_text(encoding="utf8"))["params"]
assert [p["name"] for p in P] == [p["name"] for p in L.PARAMS]
CHASSIS = here / "chassis"
FRAMES = 101
argb = lambda c, a=255: "%02x%02x%02x%02x" % ((a,) + tuple(c[:3]))
rect = lambda *v: " ".join(str(int(round(x))) for x in v)
handle = lambda name: "Parameter %d" % L.ID[name]
DATA = obj(("version", 1), ("handleName", "Data"))


def norm(name):
    """0..1 as a preview shows it. L.SHOW holds plain values; the host's default is already 0..1."""
    if name not in L.SHOW: return P[L.ID[name]]["default"]
    lo, hi = L.limits(name)
    return (L.SHOW[name] - lo) / float(hi - lo)


assets, tabs, links, touch = {}, [], [], []
panel = argb(L.PANEL)
defs = {"knob overlay": overlay_component("KnobOverlay", knob_overlay_data(False), panel), "bipolar overlay": overlay_component("KnobOverlay", knob_overlay_data(True), panel)}


def acts(over):
    return [action("Mouse Down", "Q-Link", "Data", ""), action("Double Click", "Show Overlay", "Data", over), action("Enter Pressed", "Show Overlay", "Data", over)]


def label(size, just="left", col=L.VALUE):
    return obj(("version", 1), ("textStyle", obj(("version", 1), ("font", obj(("version", 1), ("name", "Titillium Web"), ("style", "SemiBold"), ("height", float(size)))),
               ("colour", argb(col)), ("justification", just + " verticallyCentred"), ("case", "Original"))), ("type", "Value"), ("handleName", "Data"))


def focus(w, h):
    return entry("focus", "Focus", obj(("version", 1), ("backgroundColour", "10ffffff"), ("outlineColour", argb(L.FOCUS)), ("backgroundInset", 1.), ("outlineThickness", 2.)),
                 rect(0, 0, w, h), "No", "Show", "WhenFocussed")


class Skin:
    """One page being put together; art.skin() uses these too."""

    def __init__(self, tab):
        self.tab = tab
        self.bg = Image.open(CHASSIS / ("plate_%s.png" % L.slug(tab["kind"]))).convert("RGBA")
        assert self.bg.size == (G.W, G.H)
        self.fg, self.kids = Image.new("RGBA", self.bg.size), []

    def asset(self, name, make):
        if name not in assets: assets[name] = make()
        return name

    def _frame(self, file, frames, v):
        im = assets[file]
        h, f = im.height // frames, min(frames - 1, max(0, int(round(v * (frames - 1)))))
        return im.crop((0, f * h, im.width, (f + 1) * h))

    def add(self, *a, **k): self.kids.append(entry(*a, **k))

    def touches(self, name, q): touch.append((len(tabs), name, q[0], q[1], q[2] - q[0], q[3] - q[1]))

    def still(self, file, make, x, y):
        """A picture that never changes: painted into this page's background."""
        self.bg.alpha_composite(make(), (int(x), int(y)))

    def sprite(self, file, make, x, y):
        self.asset(file, make)
        im = assets[file]
        self.add(file, "Image", obj(("version", 2), ("imageType", "Stretched"), ("colour", "0"), ("image", file), ("handleName", "Data")), rect(x, y, *im.size), "No", "Show", "Always")
        self.fg.alpha_composite(im, (int(x), int(y)))

    def picture(self, name, file, frames, param, x, y):
        im = assets[file]
        self.add(name, "Image", Obj([("version", 2), ("imageType", "FilmStrip"), ("colour", "0"), ("image", file), ("numFrames", frames), ("handleName", "Data")]),
                 rect(x, y, im.width, im.height // frames), "No", "Show", "Always", remap=[("Data", handle(param))])
        self.fg.alpha_composite(self._frame(file, frames, norm(param)), (int(x), int(y)))

    def write(self, x, y, w, h, t, size, just="left", col=L.VALUE):
        """Preview only: roughly what the MPC's label will show."""
        f = ink.font(size * 0.72, "bold", 1)
        while f.getlength(t) > w and size > 12: size -= 1; f = ink.font(size * 0.72, "bold", 1)
        ax = x if just == "left" else x + w / 2.0
        ImageDraw.Draw(self.fg).text((ax, y + h / 2.0), t, font=f, fill=tuple(col), anchor=("l" if just == "left" else "m") + "m")

    def live(self, name, param, q, size, just="left", col=L.VALUE):
        x, y, w, h = q[0], q[1], q[2] - q[0], q[3] - q[1]
        key = "live %d %d %d %s %s" % (w, h, size, just[:1], argb(col))
        if key not in defs:
            defs[key] = comp([], [entry("value", "Label", label(size, just, col), rect(0, 0, w, h), "No", "Show", "Always")], "00000000", ignore_mouse=True)
        self.add(name, key, DATA, rect(x, y, w, h), "No", "Show", "Always", remap=[("Data", handle(param))])
        self.write(x, y, w, h, L.shown(param, P), size, just, col)

    def button(self, name, param, q, bid, group, on, off=None):
        off = off or self.asset("hit_area.png", lambda: Image.new("RGBA", (8, 8)))
        self.add(name, "Button", button_data(on, off, bid, group), rect(q[0], q[1], q[2] - q[0], q[3] - q[1]), "No", "Show", "Always", remap=[("Data", handle(param))])
        self.touches(name, q)
        v = norm(param)
        if (int(round(v * (group - 1))) == bid) if group > 1 else v >= 0.5: self.fg.alpha_composite(assets[on], (int(q[0]), int(q[1])))

    def slider(self, param, q):
        w, h = q[2] - q[0], q[3] - q[1]
        thumb, key = self.asset("finger.png", lambda: Image.new("RGBA", (w, 12))), "strip %d %d" % (w, h)
        if key not in defs:
            data = obj(("version", 4), ("sliderType", "TrackAndThumb"), ("direction", "Vertical"), ("thumbImage", thumb), ("thumbTrackVisible", False), ("revealedImage", ""),
                       ("revealType", "Normal"), ("handleName", "Data"))
            defs[key] = comp(acts("knob overlay"), [focus(w, h), entry("slider", "Slider", data, rect(0, 0, w, h), "No", "Show", "Always")], "00000000")
        self.add(param + " strip", key, DATA, rect(q[0], q[1], w, h), "Yes", "Hide", "Always", remap=[("Data", handle(param))])
        self.touches(param + " strip", q)

    def bar(self, name, param, q, thumb, make):
        """A level strip that a finger sets from left to right; the wheel turns it once it has been touched."""
        w, h = q[2] - q[0], q[3] - q[1]
        self.asset(thumb, make)
        key = "bar %d %d" % (w, h)
        if key not in defs:
            data = obj(("version", 4), ("sliderType", "TrackAndThumb"), ("direction", "Horizontal"), ("thumbImage", thumb), ("thumbTrackVisible", False), ("revealedImage", ""),
                       ("revealType", "Normal"), ("handleName", "Data"))
            defs[key] = comp(acts("bipolar overlay"), [focus(w, h), entry("slider", "Slider", data, rect(0, 0, w, h), "No", "Show", "Always")], "00000000")
        self.add(name, key, DATA, rect(q[0], q[1], w, h), "Yes", "Hide", "Always", remap=[("Data", handle(param))])
        self.touches(name, q)
        im = assets[thumb]
        self.fg.alpha_composite(im, (int(q[0] + norm(param) * (w - im.width)), int(q[1] + (h - im.height) / 2)))

    def window(self, name, picture, make, q, kids, when, roles):
        """A list that covers the page while `when` holds. kids: (name, role, rect inside, on, off, id, group); roles: role -> parameter."""
        self.asset(picture, make)
        w, h = q[2] - q[0], q[3] - q[1]
        inner = [entry(n, "Button", button_data(on, off, bid, group), rect(a[0], a[1], a[2] - a[0], a[3] - a[1]), "No", "Show", "Always", [("Data", role)]) for n, role, a, on, off, bid, group in kids]
        defs[name] = comp([], inner, "00000000", bg_image=picture)
        self.add(name, name, DATA, rect(q[0], q[1], w, h), "No", "Show", "Always", remap=[("Data", handle(next(iter(roles.values()))))] + [(r, handle(p)) for r, p in roles.items()], invalidating=[when])

    def cell(self, item, q):
        """A control with its live value. The whole cell picks the Q-Link column; the knob's own box turns it, the key's presses it."""
        kind, i = self.tab["kind"], L.info(item)
        x0, y0, x1, y1 = q
        w, h, front = x1 - x0, y1 - y0, G.front(kind)
        p = G.parts(kind, q)
        kx, ky = p["knob"]
        a, b, c, d = p["window"]
        if i["type"] == "read": a = x0 + 12
        over, size = "bipolar overlay" if i["bipolar"] else "knob overlay", 27 if front else 30
        BOX = G.knob_box(kind)
        rel = lambda x, y, ww, hh: rect(x - x0, y - y0, ww, hh)
        inner = [focus(w, h)]
        if i["type"] == "knob":
            dark = i["body"] in L.DARK_POINTER
            file = self.asset("line_%s%s.png" % ("dark" if dark else "white", "_front" if front else ""), lambda: pointer(front, dark))
            inner.append(entry("knob", "Knob", knob_filmstrip_data(file, FRAMES), rel(kx - BOX / 2, ky - BOX / 2, BOX, BOX), "No", "Show", "Always"))
            key = "knob %s" % file
            self.fg.alpha_composite(self._frame(file, FRAMES, norm(item)), (int(kx - BOX / 2), int(ky - BOX / 2)))
        elif i["type"] == "key":
            on, off = self.asset("key_on.png", art_key), self.asset("hit_area.png", lambda: Image.new("RGBA", (8, 8)))
            bw, bh = assets[on].size
            inner.append(entry("key", "Button", button_data(on, off, 1, 1), rel(kx - bw / 2, ky - bh / 2, bw, bh), "No", "Show", "Always"))
            key = "key"
            if norm(item) >= 0.5: self.fg.alpha_composite(assets[on], (int(kx - bw / 2), int(ky - bh / 2)))
        else: key = "read"
        inner.append(entry("value", "Label", label(size), rel(a + 10, b, c - a - 14, d - b), "No", "Show", "Always"))
        key = "%s %d %s" % (key, h, over[:2])
        if key not in defs: defs[key] = comp(acts(over) if i["type"] == "knob" else acts(over)[:1], inner, "00000000")
        self.add(item, key, DATA, rect(x0, y0, w, h), "Yes", "Hide", "Always", remap=[("Data", handle(item))])
        self.touches(item, q)
        self.write(a + 10, b, c - a - 14, d - b, L.shown(item, P), size)

    def title(self):
        t = self.tab
        x0, y0, x1, y1 = G.TITLE

        def make():
            s = 4
            im = Image.new("RGBA", ((x1 - x0) * s, (y1 - y0) * s))
            d = ImageDraw.Draw(im)
            w = ink.text(d, 0, 16, t["title"], 27, L.INK + (255,), "lm", "bold", 2.0, s=s)
            if t["tag"]:
                f = ink.font(20, "bold", s)
                tw = f.getlength(t["tag"]) / s + 18
                ink.rr(d, (w + 16, 4, w + 16 + tw, 28), 5, None, L.ACCENT + (255,), 1.6, s)
                ink.text(d, w + 25, 16, t["tag"], 20, L.ACCENT + (255,), "lm", "bold", s=s)
            ink.text(d, 0, 40, t["line"], 22, L.SOFT + (255,), "lm", "medium", fit=x1 - x0 - 4, s=s)
            return im.resize((x1 - x0, y1 - y0), Image.LANCZOS)
        name = "title_%s.png" % L.slug(t["tab"])
        self.sprite(name, make, x0, y0)

    def sound(self):
        for k, t in enumerate(("INSIDE", "HARDWARE", "BOTH")):
            q = G.SOUND[k]
            on, off = (self.asset("sound_%d_%s.png" % (k, n), lambda lit=lit: sound_key(q[2] - q[0], q[3] - q[1], t, lit)) for n, lit in (("on", True), ("off", False)))
            self.button("Sound " + t, "Sound", q, k, 3, on, off)
            if int(round(norm("Sound") * 2)) != k: self.fg.alpha_composite(assets[off], q[:2])


def pointer(front, dark):
    j = json.loads((CHASSIS / ("pointer_front.json" if front else "pointer.json")).read_text())
    BOX = G.knob_box(L.KINDS[0] if front else None)
    c = BOX / 2.0
    return indent_line_strip(BOX, FRAMES, (c, c + j["dy"]), (j["rx"], 0), (0, -j["ry"]), sweep=270, rho=(0.18, 0.98), width=0.26, depth=0.8,
                             paint=(24, 24, 26) if dark else (250, 250, 246))


def art_key():
    """The lit look over a baked key: a warm lamp inside the cap and its spill."""
    w, h, s = 84, 60, 4
    im = Image.new("RGBA", (w * s, h * s))
    d = ImageDraw.Draw(im)
    q = (w / 2 - 20, h / 2 - 22.5, w / 2 + 20, h / 2 + 17) if L.STYLE == "gremlin" else (w / 2 - 28, h / 2 - 16.5, w / 2 + 28, h / 2 + 11)
    r = 20 if L.STYLE == "gremlin" else 4
    ink.rr(d, q, r, L.LIT + (170,), L.LIT + (255,), 2.4, s)
    im = art.glow(im, 5 * s, 0.9)
    return im.resize((w, h), Image.LANCZOS)


def sound_key(w, h, t, lit):
    s = 4
    im = Image.new("RGBA", (w * s, h * s))
    d = ImageDraw.Draw(im)
    if lit:
        ink.rr(d, (6, 5, w - 6, h - 7), 6, L.LIT + (255,), s=s)
        im = art.glow(im, 3 * s, 0.6)
        d = ImageDraw.Draw(im)
    ink.text(d, w / 2.0, h / 2.0 - 1, t, 22, (22, 16, 14, 255) if lit else L.INK + (255,), "mm", "bold", 1.0, fit=w - 16, s=s)
    return im.resize((w, h), Image.LANCZOS)


def qmap(groups):
    q = {13 + c - 4 * r: v for c, col in enumerate(groups) for r, v in enumerate(col)}
    return Obj(("Q-Link %d" % n, q.get(n, -1)) for n in range(1, 17))


first, backs = None, {}
for old in args.preview.glob("*.png"): old.unlink()
for n, tab in enumerate(L.TABS):
    k, kind = Skin(tab), tab["kind"]
    k.title(); k.sound()
    art.skin(k, kind)
    groups, boxes = [[], [], [], []], []
    grid = tab["tab"] in getattr(L, "GRID", {})
    items = tab.get("items") or [ids for _, ids in G.columns(kind)]       # pages that share a plate differ in their parameters
    for c, ids in enumerate(items):
        col = [(r, i) for r, i in enumerate(ids) if i and i[0] != "="]
        for r, i in enumerate(ids): groups[c].append(L.ID[i] if i and i[0] != "=" else -1)
        if grid:
            a = L.GRID_BOXES[c]
            boxes.append(rect(a[0], a[1], a[2] - a[0], a[3] - a[1]))
            continue
        for r, i in col: k.cell(i, G.cell(kind, c, r))
        if col:
            a, b = G.cell(kind, c, col[0][0]), G.cell(kind, c, col[-1][0])
            boxes.append(rect(a[0] - 1, a[1], a[2] - a[0] + 2, b[3] - a[1]))
    raw = k.bg.convert("RGB")
    back = backs.setdefault(raw.tobytes(), "page_%s.png" % L.slug(kind))
    assets[back] = raw
    tabs.append(obj(("version", 1), ("tabName", tab["tab"]), ("fnKeyIndex", tab["key"]), ("fnKeySubIndex", tab["sub"]),
                    ("componentDefinition", comp([], k.kids, panel, bg_image=back)), ("qlinkBoundsData", boxes)))
    links.append(obj(("Tab", tab["key"] + 1), ("SubTab", tab["sub"] + 1), ("Bank Direction", "Column"), ("Q-Links", qmap(groups))))
    first = first or groups
    k.bg.alpha_composite(k.fg)
    k.bg.convert("RGB").save(args.preview / ("%02d-%s.png" % (n + 1, tab["tab"].replace("/", "-"))))
    if n == 0: page1 = k.bg.convert("RGB")
art.tile(page1).save(args.params.parent / "tile_art.png")

# ---- checks
for a in range(len(touch)):
    for b in range(a + 1, len(touch)):
        ta, na, ax, ay, aw, ah = touch[a]; tb, nb, bx, by, bw, bh = touch[b]
        if ta == tb and ax < bx + bw and bx < ax + aw and ay < by + bh and by < ay + ah: sys.exit("touch areas overlap on %s: %s / %s" % (L.TABS[ta]["tab"], na, nb))
want = {i for _, cols in L.make_ui.PAGES for c in cols for i in L.names(c)}
have = {t[1] for t in touch} | {i for cols in getattr(L, "GRID", {}).values() for c in cols for i in c}
assert want <= have, "lost from the pages: %s" % sorted(want - have)

pages = sum(im.width * im.height * 4 for n, im in assets.items() if n.startswith("page_"))
rest = sum(im.width * im.height * 4 for n, im in assets.items() if not n.startswith("page_"))
for name, im in assets.items(): assert name.startswith("page_") or im.height <= 8192, (name, im.size)
for name, im in assets.items(): im.save(args.out / name, optimize=True)
print("skin: %d pages on %d plates (%.1f MB unpacked), %d other pictures (%.1f MB)" % (len(tabs), len(backs), pages / 1e6, len(assets) - len(backs), rest / 1e6))
strings = [obj(("key", handle(p["name"])), ("value", p["choices"])) for p in P if p.get("choices")]
strings += [obj(("key", handle(n)), ("value", v)) for n, v in getattr(L, "NUMBERED", {}).items()]     # whole numbers that a row of keys picks from
about = obj(("version", 1), ("type", "CompleteDescription"))
tui = obj(("version", 1), ("componentDefinitions", obj(("version", 2), ("importFiles", []), ("localComponentDefinitions", [obj(("key", a), ("value", b)) for a, b in defs.items()]))),
          ("replacementStrings", strings), ("info", about), ("tabs", tabs))
q = obj(("version", 4), ("info", about), ("Screen Mode Q-Links", obj(("version", 4), ("map", links))), ("Program Mode Q-Links", qmap(first)))
for fn, data in (("TUI", obj(("pageData", tui))), ("Q-Links", q)): (args.out / (fn + ".json")).write_text(dump_json(data) + "\n", encoding="utf8")
