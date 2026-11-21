#!/usr/bin/env python3
"""Build packages/Calculator.GDLAPZ from src/calculator/Calculator.gdl.

A .GDLAPZ is a plain ZIP containing:
  - <Object name>.gdl   (the GDL source script)
  - Preview.bmp         (object preview image, 24-bit BMP)
ArchiCAD compiles the source on load/import (there is no standalone compiler).
"""
import struct
import shutil
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent
SRC = ROOT / "src" / "calculator" / "Calculator.gdl"
PKG = ROOT / "packages"
OBJ = "Calculator"


def draw_bmp(path: Path, w: int = 128, h: int = 128) -> None:
    """Draw a simple calculator icon into a 24-bit BMP (pure stdlib)."""
    px = [[(255, 255, 255)] * w for _ in range(h)]

    def fill(x0, y0, x1, y1, color):
        for y in range(max(0, y0), min(h, y1)):
            for x in range(max(0, x0), min(w, x1)):
                px[y][x] = color

    def frame(x0, y0, x1, y1, color, t=2):
        fill(x0, y0, x1, y0 + t, color)
        fill(x0, y1 - t, x1, y1, color)
        fill(x0, y0, x0 + t, y1, color)
        fill(x1 - t, y0, x1, y1, color)

    frame(4, 4, w - 4, h - 4, (40, 40, 40), 3)          # body outline
    fill(16, 16, w - 16, 48, (215, 225, 215))            # display
    frame(16, 16, w - 16, 48, (40, 40, 40), 2)
    fill(22, 30, w - 30, 40, (60, 80, 60))               # fake digits
    keys = [(24, 60), (52, 60), (80, 60), (24, 84), (52, 84), (80, 84), (24, 108), (52, 108), (80, 108)]
    for x, y in keys:
        fill(x, y, x + 18, y + 16, (235, 235, 235))
        frame(x, y, x + 18, y + 16, (120, 120, 120), 1)
    fill(80, 108, 98, 124, (200, 60, 60))                # '=' key
    frame(80, 108, 98, 124, (120, 60, 60), 1)

    row_bytes = w * 3
    pad = (-row_bytes) % 4
    data = bytearray()
    for y in range(h - 1, -1, -1):  # bottom-up
        for x in range(w):
            r, g, b = px[y][x]
            data += bytes((b, g, r))
        data += b"\x00" * pad

    file_size = 14 + 40 + len(data)
    header = struct.pack("<2sIHHI", b"BM", file_size, 0, 0, 54)
    dib = struct.pack("<IiiHHIIiiII", 40, w, h, 1, 24, 0, len(data), 2835, 2835, 0, 0)
    path.write_bytes(header + dib + bytes(data))


def main() -> None:
    PKG.mkdir(exist_ok=True)
    if not SRC.exists():
        raise SystemExit(f"missing source: {SRC}")
    preview = PKG / "Preview.bmp"
    draw_bmp(preview)
    out = PKG / f"{OBJ}.GDLAPZ"
    with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as z:
        z.write(SRC, arcname=f"{OBJ}.gdl")
        z.write(preview, arcname="Preview.bmp")
    # keep a loose copy of the source next to the package (handy for
    # File > Libraries and Objects > Open Object)
    loose = PKG / f"{OBJ}.gdl"
    shutil.copy2(SRC, loose)
    print(f"wrote {out} ({out.stat().st_size} bytes)")
    with zipfile.ZipFile(out) as z:
        for i in z.infolist():
            print(f"  {i.filename}  {i.file_size} bytes")


if __name__ == "__main__":
    main()
