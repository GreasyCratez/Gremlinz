"""The skin, the tile and the plugin with one command:   python tools/build_all.py

Order: native build (its parameter list) -> skin -> logo check -> Sounds tile and track icon -> native + arm32 + arm64 -> previews.
The tests are in tests/. The panel plates in tools/chassis/ are baked art (tools/panel_paint.py, then tools/bake.py with Blender);
this script never runs Blender. The same file serves Gremlinz and Serpentz.
"""
import os
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SDK = Path(os.environ.get("MPC_SDK", ROOT.parents[1])).resolve()
HAND = Path(os.environ.get("GC_HANDBOOK", SDK / "plugins/GreasyCratez-Handbook"))
os.chdir(ROOT)
sys.path.insert(0, str(ROOT / "tools"))
os.environ["PYTHONUTF8"] = "1"


def run(*args):
    print(">", *args[1:], flush=True)
    subprocess.run([str(a) for a in args], check=True)


py, builder = sys.executable, SDK / "tools/build.py"
run(py, builder, ROOT, "--target", "native")
run(py, "tools/make_skin.py", "build/params.json", "skins", "--preview", "docs/skin-preview")
run(py, HAND / "tools/logo_check.py", ROOT)
import look  # noqa: E402  (needs build/params.json)
run(py, SDK / "tools/make_tile.py", ROOT, "--background", "build/tile_art.png", "--dim", "0.10", "--blur", "0", "--accent", "#%02x%02x%02x" % look.ACCENT, "--preview", "build/grid.png")
run(py, builder, ROOT)
run(py, SDK / "tools/preview_ui.py", ROOT)
print("%s built. Now the tests in tests/." % look.NAME)
