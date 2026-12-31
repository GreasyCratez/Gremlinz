#!/usr/bin/env python3
"""Writes ui.json: the plain pages used until the skin of phase 5. Pages are listed here column by column (one Q-Link column =
one related set); ui.json wants them row by row. Only controls that do something are on a page."""
import json
import os

S, F = "switch", "fader"            # everything else is a knob
SWITCH = {"Sound", "Filter Type", "Attack Curve", "Decay Curve", "Release Curve", "Env Retrig", "Cycle Mode", "Stage Order", "Cycle Sync", "Voice Mode",
          "Unison Voices", "Unison Keys", "Legato", "Voice Order", "Voice Steal", "Osc Free Run", "Press Source", "Key Source", "Keys", "Notes To Synth",
          "Follow Knobs", "Recall", "Clock Out", "Programs To Synth", "Type By Macro", "Send All", "Resend", "Panic", "Send Preset", "Edit Steps Of"}
FADER = {"Volume", "Osc A Level", "Osc B Level", "Attack", "Decay", "Sustain Level", "Release"}
BIPOLAR = {"Osc A Tune", "Osc B Tune", "Osc A Fine", "Osc B Fine", "Filter Env", "Filter FM", "Step Amp", "Point Amount"} | {"M%d Amt %d" % (m, i) for m in (1, 2) for i in range(1, 5)} \
    | {"W " + n for n in ["Pitch", "Wave", "Timbre", "Cutoff"] + ["Slot %d" % i for i in range(1, 10)]}


def osc(x):
    return [[x + " Type", x + " Wave", x + " Timbre", x + " Shape"], [x + " Tune", x + " Fine", x + " Steps", x + " Level"]]


ENV = ["Attack", "Decay", "Sustain Level", "Release"]
PAGES = [
    ("PLAY", [osc("Osc A")[0], osc("Osc B")[0], ["Cutoff", "Resonance", "Filter Env", "Volume"], ["Osc A Level", "Osc B Level", "Macro 1", "Macro 2"]]),
    ("OSC", osc("Osc A") + osc("Osc B")),
    ("FILTER", [["Filter Type", "Cutoff", "Resonance", "Filter FM"], ["Filter Env", "Velo > Filter", "Velo > Loud", "Velo > Time"], ENV,
                ["Attack Curve", "Decay Curve", "Release Curve", "Env Retrig"]]),
    ("CYCLE", [["Rise", "Fall", "Hold", "Cycle Mode"], ["Rise Shape", "Fall Shape", "Stage Order", "Cycle Retrig"], ["Cycle Sync"]]),
    ("LFO", [["LFO %d %s" % (n, k) for k in ("Wave", "Rate", "Sync", "Retrig")] for n in (1, 2)] + [["Vibrato Rate", "Vibrato Depth", "Mod Wheel"]]),
    ("STEPS", [["Edit Steps Of", "Edit Step", "Step Amp", "Step Slope"], ["Steps 1 Length", "Steps 2 Length"]]),
    ("MATRIX", [["Edit Source", "W Pitch", "W Wave", "W Timbre"], ["W Cutoff", "W Slot 1", "W Slot 2", "W Slot 3"], ["W Slot %d" % i for i in range(4, 8)],
                ["W Slot 8", "W Slot 9", "Point", "Point Amount"]]),
    ("MACROS", [["M%d %s %d" % (m, k, i) for i in range(1, 5)] for m in (1, 2) for k in ("To", "Amt")]),
    ("KEYS", [["Voice Mode", "Unison Voices", "Unison Spread", "Unison Keys"], ["Legato", "Voice Order", "Voice Steal", "Osc Free Run"],
              ["Glide", "Glide Mode", "Bend Range", "Stereo Spread"], ["Press Source", "Key Source"]]),
    ("SYNTH", [["FX1 Time", "FX1 Intensity", "FX1 Amount", "Gate"], ["FX2 Time", "FX2 Intensity", "FX2 Amount", "Spice"],
               ["FX3 Time", "FX3 Intensity", "FX3 Amount", "Type By Macro"], ["#To the synth only:", "#effects and arp are", "#not built inside yet", "Inside Delay"]]),
    ("LINK", [["Sound", "Link", "Preset", "Send Preset"], ["Output", "Channel", "Keys", "Notes To Synth"], ["Follow Knobs", "Recall", "Clock Out", "Programs To Synth"],
              ["Send All", "Resend", "Panic", "Load"]]),
]


def cell(name):
    if name is None:
        return {"widget": "empty"}
    if name.startswith("#"):
        return {"widget": "text", "text": name[1:]}
    c = {"param": name, "widget": S if name in SWITCH else F if name in FADER else "knob", "overlay": "knob"}   # the MPC's own list overlay stays blank
    if name in BIPOLAR:
        c["polarity"] = "bipolar"
    return c


if __name__ == "__main__":
    pages = []
    for title, cols in PAGES:
        cols = [list(c) + [None] * (4 - len(c)) for c in cols] + [[None] * 4] * (4 - len(cols))
        pages.append({"name": title, "controls": [cell(cols[c][r]) for r in range(4) for c in range(4)]})
    out = {"kit": "lime", "qlinkGroups": "columns", "pages": pages}
    path = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "ui.json")
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write("{\n \"kit\": \"lime\",\n \"qlinkGroups\": \"columns\",\n \"pages\": [\n")
        f.write(",\n".join("  {\"name\": %s, \"controls\": [\n%s\n  ]}" % (json.dumps(p["name"]), ",\n".join("   " + json.dumps(c) for c in p["controls"])) for p in out["pages"]))
        f.write("\n ]\n}\n")
    json.load(open(path, encoding="utf-8"))
    print("ui.json: %d pages" % len(pages))
