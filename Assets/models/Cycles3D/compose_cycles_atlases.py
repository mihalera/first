"""Generate crisp vinyl record labels and compose all Blender 5.3.1 Cycles OptiX
render frames into final production RGBA atlases in Assets/ + Hardware3DLayout.h.

Usage:
  py Assets/models/Cycles3D/compose_cycles_atlases.py labels
  py Assets/models/Cycles3D/compose_cycles_atlases.py compose
"""
from __future__ import annotations

import json
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

SCRIPT_DIR = Path(__file__).resolve().parent
ASSETS_DIR = SCRIPT_DIR.parent.parent
REPO_ROOT = ASSETS_DIR.parent
THEMES = ("ivory", "charcoal", "metal", "darkMetal", "whiteMonster", "user")
VALVE_NAMES = ("12AX7", "ECC82", "EL34", "6L6", "300B", "KT88", "EF86", "6SJ7", "6SN7", "2A3")
DISC_NAMES = ("LP", "Single45", "Shellac78", "Worn", "Dubplate", "HalfSpeed", "Off")


def make_labels() -> None:
    out_dir = SCRIPT_DIR / "_tmp_vinyl" / "labels"
    out_dir.mkdir(parents=True, exist_ok=True)
    specs = [
        ("lp.png",   (20, 48, 56),    (235, 224, 198), (196, 138, 62),  "MIBOX MASTER", "33 RPM  ·  SIDE A"),
        ("s45.png",  (212, 138, 36),  (34, 24, 14),    (244, 226, 190), "SINGLE 45",    "STEREO  ·  7 IN"),
        ("s78.png",  (228, 206, 162), (62, 36, 18),    (168, 56, 36),   "SHELLAC 78",   "ARCHIVE PRESS"),
        ("worn.png", (182, 164, 134), (48, 38, 28),    (140, 82, 52),   "CLASSIC LP",   "33 RPM  ·  MONO"),
        ("dub.png",  (238, 236, 228), (32, 32, 38),    (186, 44, 48),   "DUBPLATE",     "ACETATE CUT"),
        ("hs.png",   (18, 18, 22),    (218, 178, 92),  (180, 142, 66),  "HALF-SPEED",   "180G MASTER"),
    ]
    try:
        font_lg = ImageFont.truetype("C:/Windows/Fonts/arialbd.ttf", 34)
        font_sm = ImageFont.truetype("C:/Windows/Fonts/arial.ttf", 22)
    except Exception:
        font_lg = ImageFont.load_default()
        font_sm = font_lg
    sz = 512
    c = sz // 2
    for fname, bg, ring, acc, top, bot in specs:
        im = Image.new("RGB", (sz, sz), bg)
        d = ImageDraw.Draw(im)
        d.ellipse((14, 14, sz - 14, sz - 14), outline=ring, width=5)
        d.ellipse((32, 32, sz - 32, sz - 32), outline=acc, width=2)
        d.rectangle((48, c - 46, sz - 48, c - 36), fill=acc)
        d.rectangle((48, c + 36, sz - 48, c + 46), fill=ring)
        d.text((c, 118), top, fill=ring, font=font_lg, anchor="mm")
        d.text((c, sz - 118), bot, fill=ring, font=font_sm, anchor="mm")
        d.ellipse((c - 24, c - 24, c + 24, c + 24), fill=(18, 18, 22))
        im.save(out_dir / fname)
    print(f"Generated {len(specs)} vinyl labels in {out_dir}")


def fade_shadow_edges(im: Image.Image, margin_x: float = 0.08, margin_y: float = 0.10) -> Image.Image:
    """Smoothly fade soft shadow-catcher alpha (never solid hardware pixels!) to 0
    before reaching the tile border so zero rectangular shadow seam ever shows."""
    import numpy as np
    arr = np.asarray(im, dtype=np.float32).copy()
    h, w, _ = arr.shape
    xs = np.linspace(0.0, 1.0, w, dtype=np.float32)
    ys = np.linspace(0.0, 1.0, h, dtype=np.float32)
    fx = np.clip(np.minimum(xs, 1.0 - xs) / max(margin_x, 1e-4), 0.0, 1.0)
    fy = np.clip(np.minimum(ys, 1.0 - ys) / max(margin_y, 1e-4), 0.0, 1.0)
    fx = fx * fx * (3.0 - 2.0 * fx)
    fy = fy * fy * (3.0 - 2.0 * fy)
    edge = (fy[:, None] * fx[None, :])
    a = arr[..., 3]
    # Fade only semi-transparent ground shadow pixels (solid hardware stays 100% intact!)
    is_shadow = a < 240.0
    # Also softly cap far-reaching shadow alpha in the bottom/side outer fringe
    arr[..., 3] = np.where(is_shadow, a * edge, a)
    return Image.fromarray(np.clip(arr, 0.0, 255.0).astype(np.uint8), "RGBA")


def pack_sheet(paths: list[Path], cols: int, rows: int, tw: int, th: int, out_path: Path, mode: str = "RGBA", crop=None, shadow_fade=None) -> None:
    sheet = Image.new(mode, (cols * tw, rows * th), (0, 0, 0, 0) if mode == "RGBA" else (0, 0, 0))
    for i, p in enumerate(paths):
        im = Image.open(p).convert(mode)
        if crop is not None:
            w, h = im.size
            u0, v0, u1, v1 = crop
            im = im.crop((int(round(u0 * w)), int(round(v0 * h)), int(round(u1 * w)), int(round(v1 * h))))
        if im.size != (tw, th):
            im = im.resize((tw, th), Image.Resampling.LANCZOS)
        if shadow_fade is not None and mode == "RGBA":
            im = fade_shadow_edges(im, shadow_fade[0], shadow_fade[1])
        sheet.paste(im, ((i % cols) * tw, (i // cols) * th))
    out_path.parent.mkdir(parents=True, exist_ok=True)
    sheet.save(out_path, optimize=True)
    print(f"  {out_path.name:<28} {sheet.width:4d}x{sheet.height:<4d} {mode:<4} {out_path.stat().st_size/1024:7.1f} KB")


def write_layout_header() -> None:
    vl = json.loads((SCRIPT_DIR / "valves_layout.json").read_text(encoding="utf-8"))
    yn = json.loads((SCRIPT_DIR / "vinyl_layout.json").read_text(encoding="utf-8"))
    tp = json.loads((SCRIPT_DIR / "tape_layout.json").read_text(encoding="utf-8"))

    def pt_lit(p):
        return f"{{ {p[0]:.6f}f, {p[1]:.6f}f }}"

    def rect_lit(r):
        return f"{{ {r[0]:.6f}f, {r[1]:.6f}f, {r[2]:.6f}f, {r[3]:.6f}f }}"

    lines = [
        "// Generated by Assets/models/Cycles3D/compose_cycles_atlases.py. Do not edit by hand.",
        "#pragma once",
        "",
        "#include <array>",
        "",
        "namespace j37::hw3d",
        "{",
        "struct Pt2 { float x; float y; };",
        "struct RectNorm { float u0; float v0; float u1; float v1; };",
        "",
        f"inline constexpr int kTapeTileW = {tp['tileW']};",
        f"inline constexpr int kTapeTileH = {tp['tileH']};",
        f"inline constexpr int kTapeReelTileW = {tp['reelTileW']};",
        f"inline constexpr int kTapeReelTileH = {tp['reelTileH']};",
        f"inline constexpr int kTapeReelFrames = {tp['reelFrames']};",
        f"inline constexpr int kTapeReelCols = {tp['reelCols']};",
        f"inline constexpr RectNorm kTapeReelCrop = {rect_lit(tp['reelCrop'])};",
        "inline constexpr std::array<Pt2, 5> kTapeKeyLeds = {{ "
        + ", ".join(pt_lit(p) for p in tp["keyLeds"]) + " }};",
        "",
        f"inline constexpr int kVinylTileW = {yn['tileW']};",
        f"inline constexpr int kVinylTileH = {yn['tileH']};",
        f"inline constexpr int kVinylDiscW = {yn['discW']};",
        f"inline constexpr int kVinylDiscH = {yn['discH']};",
        f"inline constexpr int kVinylDiscCount = {yn['discCount']};",
        f"inline constexpr RectNorm kVinylDiscRect = {rect_lit(yn['discRect'])};",
        f"inline constexpr int kVinylArmW = {yn['armW']};",
        f"inline constexpr int kVinylArmH = {yn['armH']};",
        f"inline constexpr RectNorm kVinylArmRect = {rect_lit(yn['armRect'])};",
        f"inline constexpr Pt2 kVinylPlatterCenter = {pt_lit(yn['platterCenter'])};",
        "inline constexpr std::array<Pt2, 3> kVinylSpeedLeds = {{ "
        + ", ".join(pt_lit(p) for p in yn["speedLeds"]) + " }};",
        f"inline constexpr Pt2 kVinylStrobePt = {pt_lit(yn['strobePt'])};",
        "",
        f"inline constexpr int kValveTileW = {vl['tileW']};",
        f"inline constexpr int kValveTileH = {vl['tileH']};",
        f"inline constexpr int kValveGlowW = {vl['glowW']};",
        f"inline constexpr int kValveGlowH = {vl['glowH']};",
        f"inline constexpr int kValveCols = {vl['cols']};",
        f"inline constexpr int kValveCount = {vl['count']};",
        "inline constexpr std::array<Pt2, 3> kValveSockets = {{ "
        + ", ".join(pt_lit(p) for p in vl["sockets"]) + " }};",
        f"inline constexpr Pt2 kValvePilot = {pt_lit(vl['pilot'])};",
        "",
        "} // namespace j37::hw3d",
        "",
    ]
    out_h = REPO_ROOT / "Source" / "GUI" / "Hardware3DLayout.h"
    out_h.write_text("\n".join(lines), encoding="utf-8")
    print(f"Wrote {out_h}")


def compose_all() -> None:
    print("Composing production Cycles 3D atlases:")
    tv = SCRIPT_DIR / "_tmp_valves"
    ty = SCRIPT_DIR / "_tmp_vinyl"
    tt = SCRIPT_DIR / "_tmp_tape"

    if tv.exists() and (SCRIPT_DIR / "valves_layout.json").exists():
        pack_sheet([tv / f"chassis_{i}_{t}.png" for i, t in enumerate(THEMES)], 3, 2, 560, 320, ASSETS_DIR / "valves_3d_chassis.png", shadow_fade=(0.14, 0.14))
        pack_sheet([tv / f"model_{i}_{n}.png" for i, n in enumerate(VALVE_NAMES)], 5, 2, 560, 320, ASSETS_DIR / "valves_3d_models.png")
        pack_sheet([tv / f"glow_{i}_{n}.png" for i, n in enumerate(VALVE_NAMES)], 5, 2, 280, 160, ASSETS_DIR / "valves_3d_glow.png", mode="RGBA")

    if ty.exists() and (SCRIPT_DIR / "vinyl_layout.json").exists():
        yn = json.loads((SCRIPT_DIR / "vinyl_layout.json").read_text(encoding="utf-8"))
        pack_sheet([ty / f"plinth_{i}_{t}.png" for i, t in enumerate(THEMES)], 3, 2, yn["tileW"], yn["tileH"], ASSETS_DIR / "vinyl_3d_themes.png", shadow_fade=(0.14, 0.12))
        pack_sheet([ty / f"disc_raw_{i}_{n}.png" for i, n in enumerate(DISC_NAMES)], 7, 1, yn["discW"], yn["discH"], ASSETS_DIR / "vinyl_3d_discs.png", crop=yn["discRect"])
        pack_sheet([ty / f"arm_raw_{i}_{t}.png" for i, t in enumerate(THEMES)], 3, 2, yn["armW"], yn["armH"], ASSETS_DIR / "vinyl_3d_parts.png", crop=yn["armRect"])

    if tt.exists() and (SCRIPT_DIR / "tape_layout.json").exists():
        tp = json.loads((SCRIPT_DIR / "tape_layout.json").read_text(encoding="utf-8"))
        pack_sheet([tt / f"deck_{i}_{t}.png" for i, t in enumerate(THEMES)], 3, 2, tp["tileW"], tp["tileH"], ASSETS_DIR / "tape_3d_themes.png", shadow_fade=(0.10, 0.10))
        pack_sheet([tt / "ribbon_rust.png", tt / "ribbon_chrome.png"], 2, 1, tp["tileW"], tp["tileH"], ASSETS_DIR / "tape_3d_ribbon.png")
        pack_sheet([tt / f"reel_studer_{i}_raw.png" for i in range(8)], 4, 2, tp["reelTileW"], tp["reelTileH"], ASSETS_DIR / "tape_3d_reels_studer.png", crop=tp["reelCrop"])
        pack_sheet([tt / f"reel_ampex_{i}_raw.png" for i in range(8)], 4, 2, tp["reelTileW"], tp["reelTileH"], ASSETS_DIR / "tape_3d_reels_ampex.png", crop=tp["reelCrop"])

    if all((SCRIPT_DIR / f).exists() for f in ("valves_layout.json", "vinyl_layout.json", "tape_layout.json")):
        write_layout_header()

    # Print total size of all Cycles 3D atlases
    names = [
        "tape_3d_themes.png", "tape_3d_ribbon.png", "tape_3d_reels_studer.png", "tape_3d_reels_ampex.png",
        "vinyl_3d_themes.png", "vinyl_3d_discs.png", "vinyl_3d_parts.png",
        "valves_3d_chassis.png", "valves_3d_models.png", "valves_3d_glow.png",
    ]
    total = sum((ASSETS_DIR / n).stat().st_size for n in names if (ASSETS_DIR / n).exists())
    print(f"TOTAL Cycles 3D Atlases: {total / (1024 * 1024):.2f} MB")


if __name__ == "__main__":
    cmd = sys.argv[1] if len(sys.argv) > 1 else "compose"
    if cmd == "labels":
        make_labels()
    else:
        compose_all()
