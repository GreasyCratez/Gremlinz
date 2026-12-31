#!/usr/bin/env python3
"""Every check of this plugin with one command:   python tests/run_all.py [--quick]     (--quick builds only for this computer)

Builds native + arm32 + arm64, then at the same time: the SDK's host simulator, the preset report check, the interface preview, and in
WSL (Ubuntu-24.04) the link and sound tests with the address and undefined-behaviour checkers. Then the comparison of the code with
docs/midi-map.json and docs/DESIGN.md, and last, alone, the CPU bench. Nothing is installed; nothing outside build/ is written."""
import concurrent.futures
import glob
import os
import re
import subprocess
import sys

P = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SDK = os.path.dirname(os.path.dirname(P))
OUT = os.path.join(P, "build", "tests")
DLL = os.path.join(P, "build", "native", "gremlinz.dll")
ENV = dict(os.environ, PYTHONUTF8="1", PYTHONIOENCODING="utf-8", MSYS_NO_PATHCONV="1")
FLAGS = "-std=c++17 -Wall -Wextra -Wshadow"
results = []


def run(name, argv, want, keep=None, env=ENV):
    """want: a pattern that must be in the output. keep: pattern of the lines worth showing."""
    r = subprocess.run(argv, capture_output=True, text=True, encoding="utf-8", errors="replace", cwd=SDK, env=env)
    text = r.stdout + r.stderr
    with open(os.path.join(OUT, name + ".log"), "w", encoding="utf-8") as f:
        f.write(text)
    good = r.returncode == 0 and re.search(want, text) is not None
    show = [x for x in text.splitlines() if re.search(r"^FAIL|^WARN|runtime error|ERROR: Addr" + ("|" + keep if keep else ""), x)]
    results.append((good, name, show))
    print("%s %s" % ("PASS" if good else "FAIL", name))
    for x in show:
        print("     " + x.strip()[:200])
    sys.stdout.flush()
    return good


def linux(name):
    src = "/mnt/" + P[0].lower() + P[2:].replace("\\", "/")
    # the framework's own warnings are not ours to fix; ours fail the build
    cmd = ("set -o pipefail; cd '%s' && mkdir -p /tmp/gm && g++ %s -O2 -g -fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer "
           "-isystem ../../framework tests/%s.cpp -o /tmp/gm/%s -ldl -lpthread 2>&1 | tee /tmp/gm/%s.txt >&2; "
           "if grep -E '^(tests|src)/.*(warning|error)' /tmp/gm/%s.txt; then exit 1; fi; /tmp/gm/%s 2>&1") % (src, FLAGS, name, name, name, name, name)
    return ["wsl", "-d", "Ubuntu-24.04", "--", "bash", "-c", cmd]


def main():
    os.makedirs(OUT, exist_ok=True)
    quick = "--quick" in sys.argv
    py = sys.executable
    run("ui.json", [py, os.path.join(P, "tools", "make_ui.py")], "pages")
    if not run("build", [py, "tools/build.py", P] + (["--target", "native"] if quick else []), r"Native build only" if quick else r"0 errors, 0 warnings", r"\d+ errors, \d+ warnings|-arm(32|64)\.so  |warning:"):
        return 1
    sim = os.path.join(SDK, ".sdk-tools", "host_sim.exe")
    jobs = [("host_sim", [sim, DLL, "test", "--wav", os.path.join(OUT, "test.wav")], r"Result: PASS", r"^Result|Check 6|processReplacing took"),
            ("preview_ui", [py, "tools/preview_ui.py", P], r"^0 problems|\n0 problems", r"problems"),
            ("test_link", linux("test_link"), r"test_link: \d+ checks, 0 failed", r"^test_link"),
            ("test_dsp", linux("test_dsp"), r"test_dsp: \d+ checks, 0 failed", r"^test_dsp"),
            ("describe", [sim, DLL, "describe"], r"sdkTools")]
    report = os.path.join(SDK, ".sdk-tools", "preset_report_check.exe")
    if os.path.isfile(report):
        jobs.append(("preset_report", [report, DLL], r"PASS", r"^PASS"))
    else:
        print("SKIP preset_report: no " + report)
    with concurrent.futures.ThreadPoolExecutor(8) as pool:
        list(pool.map(lambda j: run(*j), jobs))
    mapped = subprocess.run(["wsl", "-d", "Ubuntu-24.04", "--", "bash", "-c", "PRINT_MAP=1 /tmp/gm/test_link 2>/dev/null"], capture_output=True, text=True, env=ENV).stdout
    with open(os.path.join(OUT, "map.txt"), "w", encoding="utf-8") as f:
        f.write(mapped)
    run("check_map", [py, os.path.join(P, "tests", "check_map.py"), os.path.join(OUT, "map.txt"), os.path.join(OUT, "describe.log")], r", 0 failed", r"^check_map")
    zig = (glob.glob(os.path.join(SDK, ".sdk-tools", "zigenv", "Scripts", "python.exe")) + [py])[0]
    exe = os.path.join(OUT, "bench_cpu.exe")
    env = dict(ENV, ZIG_GLOBAL_CACHE_DIR=os.path.join(SDK, ".sdk-tools", "zig-cache"), ZIG_LOCAL_CACHE_DIR=os.path.join(OUT, "zig"))
    if run("bench_build", [zig, "-m", "ziglang", "c++", "-std=c++17", "-O2", "-I" + os.path.join(SDK, "framework"), os.path.join(P, "tests", "bench_cpu.cpp"), "-o", exe], "", "error:", env):
        run("bench_cpu", [exe], r"under the budget", r"%")
    lost = [n for g, n, _ in results if not g]
    print("\nrun_all: %d checks run, %d failed%s" % (len(results), len(lost), ": " + ", ".join(lost) if lost else ""))
    return 1 if lost else 0


if __name__ == "__main__":
    sys.exit(main())
