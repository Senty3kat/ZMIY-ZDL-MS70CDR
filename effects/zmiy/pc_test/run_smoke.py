#!/usr/bin/env python3
"""PC smoke test for zmiy.c before a build (ZDL-RULES 7).
Generates ../zmiy_params.h from the manifest, builds zmiy.c + smoke.c for
x86-windows-gnu (32-bit, like the pedal pointers) with zig cc and runs the
checks.  Run:  python effects/zmiy/pc_test/run_smoke.py
"""
import json
import subprocess
import sys
from pathlib import Path
HERE = Path(__file__).resolve().parent
FX = HERE.parent
ROOT = FX.parents[1]
sys.path[:0] = [str(ROOT), str(ROOT / "toolchain" / "zdl")]
from paths import ZIG  # noqa: E402
from manifest_params import write_param_header  # noqa: E402
def main() -> None:
    manifest = json.loads((FX / "manifest_pedal.json").read_text(encoding="utf-8"))
    write_param_header(manifest, FX / "zmiy_params.h", "ZMIY")
    exe = HERE / "smoke.exe"
    r = subprocess.run(
        [str(ZIG), "cc", "-target", "x86-windows-gnu", "-O1", "-std=gnu99",
         "-fno-fast-math", "-ffp-contract=off", "-Wno-unknown-pragmas", f"-I{FX}", "-o", str(exe),
         str(HERE / "smoke.c"), str(FX / "zmiy.c")],
        capture_output=True, text=True)
    if r.returncode:
        raise SystemExit("smoke build failed:\n" + r.stdout + r.stderr)
    r = subprocess.run([str(exe)], capture_output=True, text=True)
    sys.stdout.write(r.stdout)
    sys.stderr.write(r.stderr)
    sys.exit(r.returncode)
if __name__ == "__main__":
    main()
