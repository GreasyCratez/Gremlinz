"""What makes Gremlinz's panel Gremlinz: pages, captions, names, colours. No Pillow here: Blender reads this file too.

The model is a charcoal six-voice synth: a run of four orange knobs, black knobs with a white line, a white preset knob, a dotted matrix,
two touch strips, blue second lettering, a small white-on-black display. Ours follows that and keeps its own name, lettering, page order and
layout. (docs/DESIGN.md, "The skin") Which controls stand on which page comes from make_ui.py, the parameters from build/params.json.
"""
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import make_ui  # noqa: E402

NAME, STYLE = "Gremlinz", "gremlin"
PARAMS = json.load(open(os.path.join(HERE, "..", "build", "params.json"), encoding="utf-8"))["params"]
ID = {p["name"]: i for i, p in enumerate(PARAMS)}

PANEL, INK, SOFT, RULE = (38, 41, 46), (240, 241, 242), (112, 190, 232), (150, 154, 160)      # SOFT: the blue second lettering
ACCENT = (244, 96, 40)                        # the orange of the oscillator knobs and the line above the keys
LIT = BLUE = (84, 182, 238)                   # a key that is on, the strips' lights, a dot = the synth has this knob too
SEAM = (22, 23, 26)
VALUE = (232, 240, 246)                       # the display's white
FOCUS = (84, 182, 238)
KEY = (168, 172, 178)
EDGE = 12
KNOBS = {"black": (15, 15, 17), "orange": (238, 78, 26), "white": (232, 232, 230)}
DARK_POINTER = ("white",)                     # this cap gets a dark line, the others a white one

# page name: (function key, sub page, what it is)
_AT = {"PLAY": (0, 0, "main panel"), "KEYS": (0, 1, "voices, glide, touch"), "OSC": (1, 0, "oscillators A and B"),
       "FILTER": (2, 0, "analog-style filter and envelope"), "CYCLE": (2, 1, "cycling envelope"), "LFO": (3, 0, "two LFOs and vibrato"),
       "STEPS": (3, 1, "LFO step shapes"), "MATRIX": (4, 0, "tap a crosspoint, set its amount"), "MACROS": (4, 1, "four destinations each"),
       "SYNTH": (5, 1, "moves the hardware only"), "LINK": (5, 0, "connection to the hardware")}
CAPTIONS = {"PLAY": ["OSC A", "OSC B", "FILTER", "LEVELS"], "OSC": ["OSC A", "A TUNING", "OSC B", "B TUNING"],
            "FILTER": ["FILTER", "FILTER MOD", "ENVELOPE", "CURVES"], "CYCLE": ["CYCLING ENV", "SHAPE", "CLOCK", None], "LFO": ["LFO 1", "LFO 2", "VIBRATO", None],
            "STEPS": ["STEP EDIT", "LENGTH", None, None], "MATRIX": [None] * 4,
            "MACROS": ["MACRO 1 TO", "MACRO 1 BY", "MACRO 2 TO", "MACRO 2 BY"], "KEYS": ["VOICES", "NOTES", "GLIDE", "TOUCH"],
            "SYNTH": ["EFFECT 1", "EFFECT 2", "EFFECT 3", "TIMING"], "LINK": ["SYNTH", "CABLE", "SETTINGS", "ACTIONS"]}
NOTES = {("SYNTH", 3): ["Inside Delay", "=Nothing here is heard|inside yet: effects, gate|and spice belong to the|synth for now."],
         ("CYCLE", 2): ["Cycle Sync", None, "=Run and Loop go round|for as long as a key|is down."],
         ("KEYS", 3): ["Press Source", "Key Source", None, None]}
_cols = {}
for _name, _c in make_ui.PAGES:
    _c = [list(x) for x in _c] + [[]] * (4 - len(_c))
    _cols[_name] = [(CAPTIONS[_name][k], NOTES.get((_name, k), _c[k])) for k in range(4)]
KINDS = ["PLAY"] + [n for n in _AT if n != "PLAY"]
COLUMNS = _cols
GRID = {"MATRIX": [[i for i in ids] for _, ids in _cols["MATRIX"]]}      # a page whose controls art.skin() draws; the lists are its Q-Links
COLUMNS["MATRIX"] = [(None, [])] * 4
TABS = [dict(tab=n, key=k, sub=s, kind=n, title=n, line=t, tag=None) for n, (k, s, t) in _AT.items()]
for _t in TABS:
    if _t["tab"] in GRID: _t["items"] = GRID[_t["tab"]]
TABS.sort(key=lambda t: (t["key"], t["sub"]))

SHARED = {"Osc %s %s" % (x, k) for x in "AB" for k in ("Tune", "Wave", "Timbre", "Shape", "Level")} | {"LFO 1 Rate", "LFO 2 Rate"} | set(
    "Cutoff,Resonance,Filter Env,Velo > Filter,Filter FM,Attack,Decay,Sustain Level,Release,Rise,Fall,Hold,Rise Shape,Fall Shape,Glide,Mod Wheel,Macro 1,Macro 2,"
    "Gate,Spice,FX1 Time,FX1 Intensity,FX1 Amount,FX2 Time,FX2 Intensity,FX2 Amount,FX3 Time,FX3 Intensity,FX3 Amount".split(","))
KEYS = {"Send All", "Resend", "Panic", "Send Preset", "Legato", "Osc Free Run", "Cycle Sync", "Notes To Synth", "Follow Knobs", "Recall", "Programs To Synth", "Type By Macro"}
READ = {"Link", "Load"}
MATRIX_SOURCES = [("Cycle", "CYC"), ("Env", "ENV"), ("LFO1", "LF1"), ("LFO2", "LF2"), ("Press", "PRS"), ("Wheel", "WHL"), ("Key", "KEY")]
MATRIX_ROWS = ["Pitch", "Wave", "Timbre", "Cutoff"] + ["S%d" % i for i in range(1, 10)]

# page 1's own panel, screen pixels
MATRIX = dict(frame=(16, 68, 424, 342), x0=84, w=48, top=132, row=23, slot0=224, slot=12)
FACE = (446, 104, 838, 330)
STRIPS = [("Macro 1", "MACRO 1", (886, 104, 986, 308)), ("Macro 2", "MACRO 2", (1016, 104, 1116, 308)), ("Mod Wheel", "WHEEL", (1146, 104, 1246, 308))]
STEP_X, STEP_W, STEP_H = 656, 37, 178
STEP_AT = {1: 106, 2: 424}                    # top of each row of bars
STEP_KEYS = (290, 392)                        # the sixteen step keys between them, two rows of eight


def step_rect(i):
    h = (STEP_KEYS[1] - STEP_KEYS[0]) // 2
    x, y = STEP_X + 2 * STEP_W * (i % 8), STEP_KEYS[0] + h * (i // 8)
    return (x, y, x + 2 * STEP_W, y + h)


WINDOWS = {"PLAY": [FACE], "STEPS": [(650, 102, 1254, 288), (650, 420, 1254, 606)], "MATRIX": [(22, 570, 362, 618), (378, 570, 506, 618)]}

# the MATRIX page: seven sources down the side, thirteen goals along the top, a crosspoint every 88 x 60 pixels
GX, GY, GW, GH = 112, 134, 88, 60
GRID_COLS = ["PITCH", "WAVE A", "TIMB A", "CUTOFF"] + ["SLOT %d" % i for i in range(1, 10)]
GRID_ROWS = ["CYCLE", "ENV", "LFO 1", "LFO 2", "PRESS", "WHEEL", "KEY"]
GRID_BOXES = [(14, 132, 376, 556), (376, 132, 728, 556), (728, 132, 1080, 556), (1080, 132, 1256, 556)]      # what each Q-Link column holds
AMOUNT_BAR, ZERO_KEY = (524, 566, 1128, 622), (1144, 568, 1256, 620)


def grid_cell(r, c): return (GX + GW * c, GY + GH * r, GX + GW * (c + 1), GY + GH * (r + 1))


def grid_head(c): return (GX + GW * c, 70, GX + GW * (c + 1), 132)


def grid_row(r): return (16, GY + GH * r, 110, GY + GH * (r + 1))


# the list of goals a slot can have, by kind; the numbers are those of gm_params.h
PICK = (16, 66, 1264, 624)
PICK_COLS = [("PITCH", ["None", "Glide", "Pitch A", "Pitch B", "Vib Rate", "Vib Amount"]), ("OSC A", ["A Type", "A Wave", "A Timbre", "A Shape", "A Level", "Uni Spread"]),
             ("OSC B", ["B Type", "B Wave", "B Timbre", "B Shape", "B Level"]), ("FILTER", ["Cutoff", "Resonance", "Filter Env", "Loudness"]),
             ("ENVELOPE", ["Attack", "Decay", "Sustain", "Release"]), ("CYCLE", ["Rise", "Fall", "Hold", "Cycle Amt"]),
             ("LFO", ["LFO1 Rate", "LFO1 Wave", "LFO1 Amt", "LFO2 Rate", "LFO2 Wave", "LFO2 Amt"]), ("WHOLE ROW", ["Cycle Row", "Env Row", "LFO1 Row", "LFO2 Row", "Press Row", "Wheel Row"]),
             ("MORE", ["Key Row", "Macro 1", "Macro 2", "FX3 Time", "FX3 Intens", "FX3 Amount"]), ("EFFECTS", ["FX1 Time", "FX1 Intens", "FX1 Amount", "FX2 Time", "FX2 Intens", "FX2 Amount"])]


def pick_cell(c, r):                              # inside the list's own window
    return (8 + 123 * c, 86 + 76 * r, 8 + 123 * (c + 1), 86 + 76 * (r + 1))


def slug(kind): return kind.lower().replace(" ", "")


def info(item):
    p = PARAMS[ID[item]]
    n = len(p["choices"]) if p.get("choices") else 0
    body = "orange" if item[:4] == "Osc " and item[6:] in ("Type", "Wave", "Timbre", "Shape") else "white" if item in ("Preset", "Edit Source") else "black"
    return dict(type="key" if item in KEYS else "read" if item in READ else "knob", choices=n, bipolar=item in make_ui.BIPOLAR, body=body, dot=item in SHARED)


_SHORT = {"Sustain Level": "SUSTAIN", "Velo > Filter": "VELO > FILTER", "Unison Voices": "UNISON", "Unison Spread": "SPREAD", "Unison Keys": "UNISON KEYS", "Notes To Synth": "NOTES OUT",
          "Programs To Synth": "PROGRAMS OUT", "Vibrato Rate": "RATE", "Vibrato Depth": "DEPTH", "Steps 1 Length": "LFO 1 STEPS", "Steps 2 Length": "LFO 2 STEPS", "Osc Free Run": "FREE RUN",
          "Edit Steps Of": "EDIT", "Edit Step": "STEP", "Step Amp": "HEIGHT", "Step Slope": "SLOPE", "Filter Type": "TYPE", "Slot Goes To": "SLOT GOES TO"}


def short(kind, item):
    if kind == "PLAY" and item.endswith(" Level"): return item.upper()
    if item in _SHORT: return _SHORT[item]
    for a in ("Osc A ", "Osc B ", "LFO 1 ", "LFO 2 ", "FX1 ", "FX2 ", "FX3 ", "W "):
        if item.startswith(a): return item[len(a):].upper()
    if kind == "MACROS": return ("DEST " if " To " in item else "AMOUNT ") + item[-1]
    if kind == "CYCLE" and item.startswith("Cycle "): return item[6:].upper()
    return item.upper()


# what the previews show: a note sounding
SHOW = {"Level": 11, "Macro 1": 74, "Macro 2": 38, "Mod Wheel": 20, "Edit Step": 4, "Cutoff": 88, "Edit Source": 2, "Point": 29, "Point Amount": 45, "Slot 1 To": 9, "Slot 2 To": 12, "Slot 3 To": 39, "Slot 5 To": 15, "LFO1>Wave": 60, "LFO1>Cut": 45, "Env>Timb": 80, "Cycle>S1": -70, "Key>Cut": 40,
        "Press>Pitch": -30, "LFO2>S3": 90, "Wheel>S2": 60, "Env>S5": 50}
for _k in range(24): SHOW["Pic M%d" % (_k + 1)] = (_k % 12) * 16 // 11
for _k, _v in enumerate((60, -20, 30, 80, -40, 50, 0, 100)):
    for _j in (0, 8): SHOW["St1 Amp %d" % (_k + 1 + _j)] = _v
    SHOW["St2 Amp %d" % (_k + 1)] = 100 - 25 * _k

NUMBERED = {"Edit Step": [str(i) for i in range(1, 17)], "Open List": [str(i) for i in range(16)],      # without these a group of keys selects nothing
            "Point": ["%s > %s" % (a, b) for a in ("Cycle", "Env", "LFO 1", "LFO 2", "Press", "Wheel", "Key") for b in ["Pitch", "Wave A", "Timbre A", "Cutoff"] + ["Slot %d" % i for i in range(1, 10)]]}
_LIMITS = {"Level": (0, 15), "Preset": (1, 512), "Edit Step": (1, 16), "Edit Source": (0, 6), "Point": (0, 90), "Point Amount": (-100, 100)}


def limits(name):
    """Lowest and highest plain value of what SHOW lists."""
    if name in _LIMITS: return _LIMITS[name]
    if name.startswith("Pic "): return (0, 16)
    if name.startswith("Slot "): return (0, 52)
    if ">" in name or " Amp " in name: return (-100, 100)
    return (0, 127)


_TEXT = {"Macro 1": "58%", "Macro 2": "30%", "Cutoff": "2.4 kHz", "Edit Step": "4", "Edit Source": "LFO1", "Point": "LFO 1 > Cutoff", "Point Amount": "+45%", "Osc A Type": "Morph"}


def shown(name, params):
    if name in SHOW and name.startswith("Slot "): return PARAMS[ID[name]]["choices"][SHOW[name]]
    return _TEXT.get(name) or params[ID[name]]["display"]


def names(column): return [i for i in column if i and i[0] != "#"]
