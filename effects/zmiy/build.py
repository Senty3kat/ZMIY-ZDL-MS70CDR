#!/usr/bin/env python3
"""Build ZMIY.ZDL from zmiy.c + manifest_pedal.json (9-knob 3-band overdrive).
Run:  python effects/zmiy/build.py          -> C:\\zoom\\zdlnew\\ZMIY.ZDL (+ .png)
      python effects/zmiy/build.py --preview -> zmiy_preview.png only (no cl6x)
"""
from __future__ import annotations
import json
import subprocess
import sys
from pathlib import Path
HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]                     # effects/<name>/build.py -> repo root
sys.path[:0] = [str(ROOT), str(ROOT / "toolchain" / "zdl")]
from paths import TI_ROOT, ZDL_OUT  # noqa: E402
from linker import LinkerConfig, link, params_from_manifest  # noqa: E402
from manifest_params import write_param_header  # noqa: E402
from screen_image import Canvas, encode_zoom_rle  # noqa: E402
CL6X = TI_ROOT / "bin" / "cl6x"
CFLAGS = [
    "--c99",
    "--opt_level=2",
    "--opt_for_space=1",
    "--fp_mode=strict",
    "-mv6740",
    "--abi=eabi",
    "--mem_model:data=far",
    f"--include_path={TI_ROOT}/include",
]
KNOBS = []                    # no knob value boxes on the screen art
BOX = (2, 48, 24, 64)          # keep the value box area clear (x0, y0, x1, y1)
def draw_zmiy() -> Canvas:
    """Load the hand-composed 128x64 ZMIY screen artwork."""
    art = json.loads((HERE / "zmiy_art.json").read_text(encoding="utf-8"))
    rows = art.get("screen")
    if not isinstance(rows, list) or len(rows) != 64:
        raise ValueError("zmiy_art.json must contain 64 screen rows")
    if any(not isinstance(row, str) or len(row) != 128 for row in rows):
        raise ValueError("each ZMIY screen row must contain 128 pixels")
    c = Canvas()
    for y, row in enumerate(rows):
        for x, pixel in enumerate(row):
            if pixel == "1":
                c.px(x, y)
    return c
def write_png(c: Canvas, path: Path, scale: int = 4) -> None:
    import struct
    import zlib
    w, h = 128 * scale, 64 * scale
    rows = []
    for y in range(h):
        row = bytearray(b"\x00")
        for x in range(w):
            row.append(0 if c.pixels[y // scale][x // scale] else 255)
        rows.append(bytes(row))
    def chunk(tag: bytes, data: bytes) -> bytes:
        return (struct.pack(">I", len(data)) + tag + data
                + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF))
    path.write_bytes(b"\x89PNG\r\n\x1a\n"
                     + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 0, 0, 0, 0))
                     + chunk(b"IDAT", zlib.compress(b"".join(rows), 9))
                     + chunk(b"IEND", b""))


def write_em_png(path: Path, version: str) -> None:
    """Effect Manager sidecar: 128x96 RGBA, black opaque ink on transparent
    (the format of ZEM's bundled icons, see build/make_em_thumbnails.py).
    The screen art sits at the top, the version underneath. Plain zlib PNG
    writer, so no Pillow is needed."""
    import struct
    import zlib

    w, h = 128, 96
    ink = [[0] * w for _ in range(h)]
    art = draw_zmiy()
    for y in range(64):
        for x in range(128):
            if art.pixels[y][x]:
                ink[10 + y][x] = 1
    text = version.upper()
    x0 = w - 1 - (len(text) * 4 - 1)
    for i, ch in enumerate(text):
        for ry, bits in enumerate(Canvas._FONT.get(ch, Canvas._FONT[" "])):
            for rx, b in enumerate(bits):
                if b == "1":
                    ink[90 + ry][x0 + i * 4 + rx] = 1
    raw = b"".join(
        b"\x00" + b"".join(b"\x00\x00\x00\xff" if v else b"\xff\xff\xff\x00" for v in row)
        for row in ink)

    def chunk(tag: bytes, data: bytes) -> bytes:
        return (struct.pack(">I", len(data)) + tag + data
                + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF))

    png = (b"\x89PNG\r\n\x1a\n"
           + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0))
           + chunk(b"IDAT", zlib.compress(raw, 9))
           + chunk(b"IEND", b""))
    path.write_bytes(png)


def main() -> None:
    if "--preview" in sys.argv:
        write_png(draw_zmiy(), HERE / "zmiy_preview.png")
        print(f"[zmiy] preview -> {HERE / 'zmiy_preview.png'}")
        return
    manifest = json.loads((HERE / "manifest_pedal.json").read_text(encoding="utf-8"))
    write_param_header(manifest, HERE / "zmiy_params.h", "ZMIY")
    src_c = HERE / "zmiy.c"
    out_dir = ZDL_OUT
    out_dir.mkdir(exist_ok=True)
    effect_name = manifest["effect_name"]
    audio_func = manifest["audio_func_name"]
    obj = HERE / f"{effect_name.lower()}.obj"
    out_zdl = out_dir / f"{effect_name}.ZDL"
    print(f"[zmiy] compiling {src_c.name} -> {obj.name}")
    subprocess.run(
        [
            str(CL6X),
            *CFLAGS,
            f"--define=ZMIY_AUDIO_FUNC={audio_func}",
            "-c",
            str(src_c),
            f"--output_file={obj}",
        ],
        check=True,
        cwd=HERE,
    )
    for junk in ("compiler.opt", "linker.cmd"):
        p = HERE / junk
        if p.exists():
            p.unlink()
    cfg = LinkerConfig(
        materialize_init=True,
        effect_name=effect_name,
        screen_image=encode_zoom_rle(draw_zmiy()),
        audio_func_name=audio_func,
        gid=manifest["gid"],
        fxid=manifest["fxid"],
        params=params_from_manifest(manifest["params"]),
        obj_path=obj,
        output_path=out_zdl,
        fxid_version=manifest.get("fxid_version", "1.00").encode("ascii"),
        flags_byte=manifest.get("flags_byte", 0x01),
        audio_nop=manifest.get("audio_nop", False),
        dsp_cost=manifest.get("dsp_cost", 20.0),
        knob_positions=KNOBS,
        allow_fewer_knob_boxes=True,
        use_object_edit_handlers=False,
        synthesize_linesel_edit_handlers=True,
        synth_edit_start_index=2,
        knob3_blob_path="/tmp/__nonexistent__",
    )
    link(cfg)
    if out_zdl.stat().st_size > 32126:
        raise RuntimeError("ZMIY.ZDL exceeds the safe 32126-byte limit")
    write_em_png(out_zdl.with_suffix(".png"), f"V{manifest['fxid_version']}")

    print(f"\n[zmiy] done -> {out_zdl}")


if __name__ == "__main__":
    main()
