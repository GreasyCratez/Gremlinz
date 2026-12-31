#!/usr/bin/env python3
"""Compares the plugin with its two documents: every CC number in the code with docs/midi-map.json, and every parameter the built
plugin reports with the table in docs/DESIGN.md (b).    check_map.py <file with the PRINT_MAP lines> <host_sim describe JSON>"""
import json
import os
import re
import sys

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
bad = []
checks = 0


def ok(cond, text):
    global checks
    checks += 1
    if not cond:
        bad.append(text)


mapped = {p["key"]: p for p in json.load(open(HERE + "/docs/midi-map.json", encoding="utf-8"))["parameters"] if p["encoding"] == "cc"}
code = {}
for line in open(sys.argv[1], encoding="utf-8"):
    f = line.split()
    if len(f) == 3 and f[1].isdigit():
        code[f[0]] = (int(f[1]), int(f[2]))
ok(len(code) > 30, "no map lines read from the code")
params = json.load(open(sys.argv[2], encoding="utf-8"))["params"]
for key, (cc, index) in code.items():
    ok(key in mapped, "%s is not in midi-map.json" % key)
    if key in mapped:
        ok(mapped[key]["number"] == [cc], "%s: CC %d in the code, %s in midi-map.json" % (key, cc, mapped[key]["number"]))
        p = params[index]
        ok((p["min"], p["max"]) == (mapped[key]["min"], mapped[key]["max"]), "%s: range %s..%s" % (key, p["min"], p["max"]))
for key in mapped:
    ok(key in code or key in ("bank_select", "bank"), "%s is in midi-map.json, not in the code" % key)
ok(len(set(c for c, _ in code.values())) == len(code), "one CC used twice")
ccs = {index: cc for cc, index in code.values()}


def same(a, b):
    return re.sub(r"[\s_]", "", str(a)).lower() == re.sub(r"[\s_]", "", str(b)).lower()


rows = 0
at = 0
table = open(HERE + "/docs/DESIGN.md", encoding="utf-8").read().split("## (b) Parameters")[1].split("## (c)")[0]
for line in table.splitlines():
    m = re.match(r"\| (\d+)(?:-(\d+))? \| `([^`]+)` \| (.*?) \| (\w+) \| (.*?) \| (.*?) \| (.*?) \|$", line)
    if not m:
        continue
    a, b = int(m[1]), int(m[2] or m[1])
    ids, names = m[3].split(" .. "), m[4].split(" .. ")
    ok(a == at, "the table jumps from %d to %d" % (at, a))
    at = b + 1
    rows += 1
    if b >= len(params):
        ok(False, "%s is not in the plugin" % m[3])
        continue
    for index, i, n in ((a, ids[0], names[0]), (b, ids[-1], names[-1])):
        ok(params[index]["id"] == i, "%d: id %s, table %s" % (index, params[index]["id"], i))
        ok(params[index]["name"] == n, "%d: name %s, table %s" % (index, params[index]["name"], n))
    p = params[a]
    cc = re.match(r"CC (\d+)", m[8])
    ok(ccs.get(a) == (int(cc[1]) if cc and m[5] == "both" else None), "%d %s: CC %s, table %s" % (a, p["id"], ccs.get(a), m[8]))
    r = re.match(r"^([-+]?[\d.]+)(?:-|\.\.)([-+]?[\d.]+)(?: ?(%|st|ct|Hz|ms|kHz))?$", m[6])
    if r and p["kind"] != "choice":
        ok(abs(p["min"] - float(r[1])) < 1e-3 and abs(p["max"] - float(r[2])) < 1e-3, "%d %s: %s..%s, table %s" % (a, p["id"], p["min"], p["max"], m[6]))
    count = re.match(r"^(\d+) (types|scales|waves|modes|divisions|sources|slopes|states)$", m[6])
    if count and p["kind"] == "choice":
        ok(len(p["choices"]) == int(count[1]), "%d %s: %d choices, table %s" % (a, p["id"], len(p["choices"]), m[6]))
    if " / " in m[6] and p["kind"] in ("choice", "bool") and "each" not in m[6]:
        want = m[6].split(" / ")
        ok(len(p["choices"]) == len(want) and all(same(x, y) for x, y in zip(p["choices"], want)) or p["kind"] == "bool", "%d %s: %s, table %s" % (a, p["id"], p["choices"], m[6]))
    d = re.match(r"^([-+]?[\d.]+)(?: ?(%|st|ct|Hz|ms))?$", m[7])
    if d and p["kind"] != "choice":
        ok(abs(p["default"] - float(d[1])) < 1e-3, "%d %s: default %s, table %s" % (a, p["id"], p["default"], m[7]))
    elif p["kind"] == "choice" and m[7] != "-":
        ok(same(p["choices"][int(p["default"])], m[7]) or not re.search("[a-z]", m[7], re.I) and p["default"] == p["min"], "%d %s: default %s, table %s" % (a, p["id"], p["choices"][int(p["default"])], m[7]))
ok(at == len(params), "the table ends at %d, the plugin has %d" % (at, len(params)))
for b in bad:
    print("FAIL", b)
print("check_map: %d CCs, %d table rows, %d parameters, %d checks, %d failed" % (len(code), rows, len(params), checks, len(bad)))
sys.exit(1 if bad else 0)
