"""Compare the actual linked ZDL with the PC DSP on stereo signals."""
import hashlib
import json
import math
from pathlib import Path
import struct
import subprocess
import tempfile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
EMU = ROOT / "emulator" / "build" / "c6xzdl.exe"
ZDL = Path(r"C:\zoom\zdlnew\ZMIY.ZDL")


def run(args):
    result = subprocess.run([str(x) for x in args], capture_output=True, text=True)
    if result.returncode:
        raise RuntimeError(result.stdout + result.stderr)
    return result.stdout + result.stderr


def main():
    header = ZDL.read_bytes()
    assert header[68:72] == b"0.04"
    assert struct.unpack_from("<H", header, 64)[0] == 515
    assert len(header) <= 32126
    frames = 4096
    raw = bytearray()
    for i in range(frames):
        t = i / 44100.0
        left = 0.27 * math.sin(math.tau * 73 * t) + 0.19 * math.sin(math.tau * 3700 * t)
        right = 0.23 * math.sin(math.tau * 129 * t) - 0.13 * math.cos(math.tau * 6100 * t)
        raw.extend(struct.pack("<ff", left, right))
    wave_header = (b"RIFF" + struct.pack("<I", 36 + len(raw)) + b"WAVEfmt "
                   + struct.pack("<IHHIIHH", 16, 3, 2, 44100, 352800, 8, 32)
                   + b"data" + struct.pack("<I", len(raw)))
    cases = [(f"juice{j}", [62, 48, 100, 15, 35, 55, 50, 50, j]) for j in (0, 33, 66, 100)]
    cases.extend((f"mode{d}", [62, 48, 100, d, d, d, 50, 50, 66]) for d in (15, 35, 55, 75, 95))
    cases.extend([
        ("mixed_limit", [62, 48, 37, 15, 35, 55, 70, 82, 49.5]),
        ("boost", [62, 48, 100, 10, 10, 10, 50, 0, 100]),
        ("dry_high", [62, 48, 0, 15, 35, 55, 50, 50, 33]),
    ])
    results = []
    with tempfile.TemporaryDirectory(prefix="zdl_verify_", dir=HERE) as tmp:
        tmp = Path(tmp)
        wav, inp = tmp / "input.wav", tmp / "input.f32"
        wav.write_bytes(wave_header + raw)
        inp.write_bytes(raw)
        for name, knobs in cases:
            pc, ti = tmp / "pc.f32", tmp / "ti.f32"
            run([HERE / "smoke.exe", "--render", inp, pc, *knobs])
            log = run([EMU, ZDL, wav, ti, *knobs])
            assert "0 unsupported" in log and "undefined symbol" not in log, log
            a = struct.unpack("<" + "f" * (len(pc.read_bytes()) // 4), pc.read_bytes())
            b = struct.unpack("<" + "f" * (len(ti.read_bytes()) // 4), ti.read_bytes())
            assert len(a) == len(b) == frames * 2
            assert all(math.isfinite(x) for x in a + b)
            maximum = max(abs(x - y) for x, y in zip(a, b))
            rms = math.sqrt(sum((x - y) ** 2 for x, y in zip(a, b)) / len(a))
            assert maximum < 0.002 and rms < 0.0002, (name, maximum, rms)
            load = next(line for line in log.splitlines() if line.startswith("blocks="))
            print(f"{name}: max error {maximum:.8g}, RMS error {rms:.8g}; {load}", flush=True)
            results.append(dict(name=name, knobs=knobs, maximum_error=maximum, rms_error=rms, timing=load))
    report = dict(version="0.04", fxid=515, zdl_bytes=len(header),
                  sha256=hashlib.sha256(header).hexdigest(), cases=results)
    (HERE / "zdl_verification.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(f"ALL PASS: {len(cases)} linked ZDL comparisons; version 0.04, fxid 515, {len(header)} bytes")


if __name__ == "__main__":
    main()
