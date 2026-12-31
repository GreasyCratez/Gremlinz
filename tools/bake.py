"""Bakes the plates, one after another:   python tools/bake.py [--draft] [slug ...]     (nothing named: all of them)"""
import glob
import os
import subprocess
import sys

import look
import panel_paint  # noqa: F401  (needs Pillow; fails early when it is missing)

here = os.path.dirname(os.path.abspath(__file__))
blender = os.environ.get("BLENDER") or sorted(glob.glob("C:/Program Files/Blender Foundation/Blender */blender.exe"))[-1]
names = [a for a in sys.argv[1:] if a[0] != "-"] or [look.slug(k) for k in look.KINDS]
for n in names:
    r = subprocess.run([blender, "-b", "-P", os.path.join(here, "render_plates.py"), "--", "--page", n] + [a for a in sys.argv[1:] if a == "--draft"],
                       capture_output=True, text=True, errors="replace")
    out = os.path.join(here, "chassis", ("draft_" if "--draft" in sys.argv else "plate_") + n + ".png")
    if "Traceback" in r.stdout + r.stderr or not os.path.exists(out): sys.exit((r.stdout + r.stderr)[-3000:])
    print("baked", n, flush=True)
