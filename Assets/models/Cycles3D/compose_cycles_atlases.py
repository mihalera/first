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
VALVE_NAMES = (
    "12AX7", "ECC82", "EL34", "6L6", "300B", "KT88",
    "EF86", "6SJ7", "12BY7", "6AU6",
    "12AT7", "12AU7", "6SN7", "2A3",
)
DISC_NAMES = ("LP", "Single45", "Shellac78", "Worn", "Dubplate", "HalfSpeed")
CART_NAMES = ("mm", "mc", "dj")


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
        font_lg = ImageFont.truetype("C:/Windows/Fonts/arialbd.ttf", 68)
        font_sm = ImageFont.truetype("C:/Windows/Fonts/arialbd.ttf", 44)
    except Exception:
        font_lg = ImageFont.load_default()
        font_sm = font_lg
    sz = 1024
    c = sz // 2
    for fname, bg, ring, acc, top, bot in specs:
        im = Image.new("RGB", (sz, sz), bg)
        d = ImageDraw.Draw(im)
        d.ellipse((24, 24, sz - 24, sz - 24), outline=ring, width=10)
        d.ellipse((56, 56, sz - 56, sz - 56), outline=acc, width=4)
        d.rectangle((96, c - 92, sz - 96, c - 72), fill=acc)
        d.rectangle((96, c + 72, sz - 96, c + 92), fill=ring)
        d.text((c, 236), top, fill=ring, font=font_lg, anchor="mm")
        d.text((c, sz - 236), bot, fill=ring, font=font_sm, anchor="mm")
        d.ellipse((c - 48, c - 48, c + 48, c + 48), fill=(18, 18, 22))
        im.resize((512, 512), Image.Resampling.LANCZOS).save(out_dir / fname)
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


def rgb_glow_to_straight_rgba(im: Image.Image) -> Image.Image:
    """Convert an RGB pure-emissive glow pass on black into straight-alpha RGBA
    so black becomes transparent (passes check_assets.py alpha check AND draws
    directly with g.setOpacity() without a runtime pixel loop)."""
    import numpy as np
    arr = np.asarray(im.convert("RGB"), dtype=np.float32) / 255.0
    lum = np.max(arr, axis=2)
    alpha = np.where(lum < 0.025, 0.0, np.clip(lum, 0.0, 1.0))
    safe_a = np.maximum(alpha[..., None], 1e-4)
    rgb = np.where(alpha[..., None] > 0.0, np.clip(arr / safe_a, 0.0, 1.0), 0.0)
    out = np.concatenate([rgb, alpha[..., None]], axis=2)
    return Image.fromarray(np.round(out * 255.0).astype(np.uint8), "RGBA")


def pack_sheet(paths: list[Path], cols: int, rows: int, tw: int, th: int, out_path: Path, mode: str = "RGBA", crop=None, shadow_fade=None, glow_to_rgba: bool = False) -> None:
    sheet = Image.new(mode, (cols * tw, rows * th), (0, 0, 0, 0) if mode == "RGBA" else (0, 0, 0))
    for i, p in enumerate(paths):
        im = Image.open(p)
        if glow_to_rgba:
            im = rgb_glow_to_straight_rgba(im)
        else:
            im = im.convert(mode)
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
    ex_p = SCRIPT_DIR / "extra_layout.json"
    ex = json.loads(ex_p.read_text(encoding="utf-8")) if ex_p.exists() else {}
    st_p = SCRIPT_DIR / "sat_trio_layout.json"
    st = json.loads(st_p.read_text(encoding="utf-8")) if st_p.exists() else {}

    def pt_lit(p):
        return f"{{ {p[0]:.6f}f, {p[1]:.6f}f }}"

    def rect_lit(r):
        return f"{{ {r[0]:.6f}f, {r[1]:.6f}f, {r[2]:.6f}f, {r[3]:.6f}f }}"

    def vu_lit(v):
        return f"{{ {v['cx']:.6f}f, {v['cy']:.6f}f, {v['r']:.6f}f }}"

    tape_vus = tp.get("vus", [])
    valve_vus = vl.get("vus", [])
    pre_vu = ex.get("preampVu", {"cx": 0.0, "cy": 0.0, "r": 0.0})
    pre_leds = ex.get("preampLeds", [[0.0, 0.0]] * 3)
    pre_knob = ex.get("preampKnobRect", [0.0, 0.0, 1.0, 1.0])
    di_leds = ex.get("diboxLeds", [[0.0, 0.0]] * 2)
    xf_vus = ex.get("xfmrVus", [{"cx": 0.0, "cy": 0.0, "r": 0.0}] * 2)
    tr_jewel = ex.get("transistorJewel", [0.0, 0.0])
    amp_jewels = ex.get("ampcabJewels", [[0.0, 0.0]] * 3)
    fold_leds = st.get("foldLeds", [[0.0, 0.0]] * 3)
    glass_pilot = st.get("glassPilot", [0.0, 0.0])
    digital_leds = st.get("digitalLeds", [[0.0, 0.0]] * 8)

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
        "struct VuNorm { float cx; float cy; float r; };",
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
        "inline constexpr std::array<VuNorm, 4> kTapeVus = {{ "
        + ", ".join(vu_lit(v) for v in (tape_vus if len(tape_vus) == 4 else [{"cx": 0.0, "cy": 0.0, "r": 0.0}] * 4)) + " }};",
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
        "inline constexpr std::array<VuNorm, 2> kValveVus = {{ "
        + ", ".join(vu_lit(v) for v in (valve_vus if len(valve_vus) == 2 else [{"cx": 0.0, "cy": 0.0, "r": 0.0}] * 2)) + " }};",
        "",
        "inline constexpr int kExtraHwTileW = 560;",
        "inline constexpr int kExtraHwTileH = 320;",
        "inline constexpr int kExtraHwGlowW = 280;",
        "inline constexpr int kExtraHwGlowH = 160;",
        "inline constexpr int kPreampKnobSize = 256;",
        f"inline constexpr RectNorm kPreampKnobRect = {rect_lit(pre_knob)};",
        f"inline constexpr VuNorm kPreampVu = {vu_lit(pre_vu)};",
        "inline constexpr std::array<Pt2, 3> kPreampLeds = {{ "
        + ", ".join(pt_lit(p) for p in pre_leds) + " }};",
        "inline constexpr std::array<Pt2, 2> kDiBoxLeds = {{ "
        + ", ".join(pt_lit(p) for p in di_leds) + " }};",
        "inline constexpr std::array<VuNorm, 2> kXfmrVus = {{ "
        + ", ".join(vu_lit(v) for v in xf_vus) + " }};",
        f"inline constexpr Pt2 kTransistorJewel = {pt_lit(tr_jewel)};",
        "inline constexpr std::array<Pt2, 3> kAmpCabJewels = {{ "
        + ", ".join(pt_lit(p) for p in amp_jewels) + " }};",
        "inline constexpr std::array<Pt2, 3> kFoldLeds = {{ "
        + ", ".join(pt_lit(p) for p in (fold_leds if len(fold_leds) == 3 else [[0.0, 0.0]] * 3)) + " }};",
        f"inline constexpr Pt2 kGlassPilot = {pt_lit(glass_pilot)};",
        "inline constexpr std::array<Pt2, 8> kDigitalLeds = {{ "
        + ", ".join(pt_lit(p) for p in (digital_leds if len(digital_leds) == 8 else [[0.0, 0.0]] * 8)) + " }};",
        "",
        "} // namespace j37::hw3d",
        "",
    ]
    out_h = REPO_ROOT / "Source" / "GUI" / "Hardware3DLayout.h"
    out_h.write_text("\n".join(lines), encoding="utf-8")
    print(f"Wrote {out_h}")


def verify_unclipped_margins(atlas_path: Path, cols: int, rows: int, min_solid_px: int = 28) -> None:
    """Fail immediately if any non-empty tile touches or crowds its border."""
    import numpy as np
    im = Image.open(atlas_path).convert("RGBA")
    arr = np.asarray(im)
    tw, th = im.width // cols, im.height // rows
    print(f"Margin check: {atlas_path.name} ({cols}x{rows}, tile {tw}x{th}, min_solid={min_solid_px}px)")
    for r in range(rows):
        for c in range(cols):
            tile = arr[r * th:(r + 1) * th, c * tw:(c + 1) * tw]
            a = tile[..., 3]
            solid = a > 200
            if not solid.any():
                print(f"  tile({c},{r}): EMPTY")
                continue
            ys, xs = np.where(solid)
            l, t, ri, b = int(xs.min()), int(ys.min()), int(tw - 1 - xs.max()), int(th - 1 - ys.max())
            sy, sx = np.where(a > 10)
            sl, st, sr, sb = int(sx.min()), int(sy.min()), int(tw - 1 - sx.max()), int(th - 1 - sy.max())
            print(f"  tile({c},{r}) solid L={l:3d} T={t:3d} R={ri:3d} B={b:3d} | shadow L={sl:3d} T={st:3d} R={sr:3d} B={sb:3d}")
            assert min(l, t, ri, b) >= min_solid_px, (
                f"{atlas_path.name} tile({c},{r}) clipped/tight: "
                f"L={l} T={t} R={ri} B={b} (< {min_solid_px}px)"
            )


def compose_all() -> None:
    print("Composing production Cycles 3D atlases:")
    tv = SCRIPT_DIR / "_tmp_valves"
    ty = SCRIPT_DIR / "_tmp_vinyl"
    tt = SCRIPT_DIR / "_tmp_tape"

    if tv.exists() and (SCRIPT_DIR / "valves_layout.json").exists():
        pack_sheet([tv / f"chassis_{i}_{t}.png" for i, t in enumerate(THEMES)], 3, 2, 560, 320, ASSETS_DIR / "valves_3d_chassis.png", shadow_fade=(0.14, 0.14))
        pack_sheet([tv / f"model_{i}_{n}.png" for i, n in enumerate(VALVE_NAMES)], 7, 2, 560, 320, ASSETS_DIR / "valves_3d_models.png")
        pack_sheet([tv / f"glow_{i}_{n}.png" for i, n in enumerate(VALVE_NAMES)], 7, 2, 280, 160, ASSETS_DIR / "valves_3d_glow.png", mode="RGBA", glow_to_rgba=True)
        vv_frames = [tv / f"variant_{i}.png" for i in range(5)]
        if all(p.exists() for p in vv_frames):
            pack_sheet(vv_frames, 5, 1, 560, 320, ASSETS_DIR / "valves_3d_variants.png")

    if ty.exists() and (SCRIPT_DIR / "vinyl_layout.json").exists():
        yn = json.loads((SCRIPT_DIR / "vinyl_layout.json").read_text(encoding="utf-8"))
        pack_sheet([ty / f"plinth_{i}_{t}.png" for i, t in enumerate(THEMES)], 3, 2, yn["tileW"], yn["tileH"], ASSETS_DIR / "vinyl_3d_themes.png", shadow_fade=(0.14, 0.12))
        pack_sheet([ty / f"disc_raw_{i}_{n}.png" for i, n in enumerate(DISC_NAMES)], 6, 1, yn["discW"], yn["discH"], ASSETS_DIR / "vinyl_3d_discs.png", crop=yn["discRect"])
        pack_sheet([ty / f"arm_raw_{i}_{t}.png" for i, t in enumerate(THEMES)], 3, 2, yn["armW"], yn["armH"], ASSETS_DIR / "vinyl_3d_parts.png", crop=yn["armRect"])
        cart_frames = [ty / f"cart_{i}_{n}_raw.png" for i, n in enumerate(CART_NAMES)]
        if all(p.exists() for p in cart_frames):
            pack_sheet(cart_frames, 3, 1, yn["armW"], yn["armH"], ASSETS_DIR / "vinyl_3d_cartridges.png", crop=yn["armRect"])
        drv_frames = [ty / f"drive_{i}_{n}.png" for i, n in enumerate(("belt", "direct", "idler"))]
        if all(p.exists() for p in drv_frames):
            pack_sheet(drv_frames, 3, 1, yn["tileW"], yn["tileH"], ASSETS_DIR / "vinyl_3d_drives.png")
        cl_frames = [ty / f"clamp_{i}_{n}_raw.png" for i, n in enumerate(("lacquer", "direct", "printed"))]
        if all(p.exists() for p in cl_frames):
            pack_sheet(cl_frames, 3, 1, yn["discW"], yn["discH"], ASSETS_DIR / "vinyl_3d_clamps.png", crop=yn["discRect"])

    if tt.exists() and (SCRIPT_DIR / "tape_layout.json").exists():
        tp = json.loads((SCRIPT_DIR / "tape_layout.json").read_text(encoding="utf-8"))
        pack_sheet([tt / f"deck_{i}_{t}.png" for i, t in enumerate(THEMES)], 3, 2, tp["tileW"], tp["tileH"], ASSETS_DIR / "tape_3d_themes.png", shadow_fade=(0.10, 0.10))
        rib_frames = [tt / "ribbon_rust.png", tt / "ribbon_dark.png", tt / "ribbon_chrome.png"]
        if all(p.exists() for p in rib_frames):
            pack_sheet(rib_frames, 3, 1, tp["tileW"], tp["tileH"], ASSETS_DIR / "tape_3d_ribbon.png")
        pack_sheet([tt / f"reel_studer_{i}_raw.png" for i in range(8)], 4, 2, tp["reelTileW"], tp["reelTileH"], ASSETS_DIR / "tape_3d_reels_studer.png", crop=tp["reelCrop"])
        pack_sheet([tt / f"reel_ampex_{i}_raw.png" for i in range(8)], 4, 2, tp["reelTileW"], tp["reelTileH"], ASSETS_DIR / "tape_3d_reels_ampex.png", crop=tp["reelCrop"])
        vint_frames = [tt / f"reel_vintage_{i}_raw.png" for i in range(8)]
        if all(p.exists() for p in vint_frames):
            pack_sheet(vint_frames, 4, 2, tp["reelTileW"], tp["reelTileH"], ASSETS_DIR / "tape_3d_reels_vintage.png", crop=tp["reelCrop"])
        for rstyle in ("revox", "basf", "master"):
            rf = [tt / f"reel_{rstyle}_{i}_raw.png" for i in range(8)]
            if all(p.exists() for p in rf):
                pack_sheet(rf, 4, 2, tp["reelTileW"], tp["reelTileH"], ASSETS_DIR / f"tape_3d_reels_{rstyle}.png", crop=tp["reelCrop"])
        ts_frames = [tt / f"tape_state_{i}.png" for i in range(4)]
        if all(p.exists() for p in ts_frames):
            pack_sheet(ts_frames, 4, 1, tp["tileW"], tp["tileH"], ASSETS_DIR / "tape_3d_states.png")

    te = SCRIPT_DIR / "_tmp_extra"
    if te.exists():
        for prefix, out_name in (
            ("preamp", "preamp_3d_themes.png"),
            ("dibox", "dibox_3d_themes.png"),
            ("xfmr", "xfmr_3d_themes.png"),
            ("transistor", "transistor_3d_themes.png"),
            ("ampcab", "ampcab_3d_themes.png"),
            ("ampcab_head", "ampcab_3d_head.png"),
            ("ampcab_combo", "ampcab_3d_combo.png"),
        ):
            frames = [te / f"{prefix}_{i}_{t}.png" for i, t in enumerate(THEMES)]
            if all(p.exists() for p in frames):
                pack_sheet(frames, 3, 2, 560, 320, ASSETS_DIR / out_name, shadow_fade=(0.10, 0.10))

        ex_p = SCRIPT_DIR / "extra_layout.json"
        if ex_p.exists():
            ex = json.loads(ex_p.read_text(encoding="utf-8"))
            pk_frames = [te / f"preamp_knob_{i}_raw.png" for i in range(6)]
            if all(p.exists() for p in pk_frames):
                pack_sheet(pk_frames, 6, 1, 256, 256, ASSETS_DIR / "preamp_3d_controls.png", crop=ex["preampKnobRect"])
        di_frames = [te / f"dibox_state_{i}.png" for i in range(6)]
        if all(p.exists() for p in di_frames):
            pack_sheet(di_frames, 6, 1, 560, 320, ASSETS_DIR / "dibox_3d_states.png")
        xf_frames = [te / f"xfmr_model_{i}.png" for i in range(5)]
        if all(p.exists() for p in xf_frames):
            pack_sheet(xf_frames, 5, 1, 560, 320, ASSETS_DIR / "xfmr_3d_models.png")
        tr_frames = [te / f"transistor_model_{i}.png" for i in range(4)]
        if all(p.exists() for p in tr_frames):
            pack_sheet(tr_frames, 4, 1, 560, 320, ASSETS_DIR / "transistor_3d_models.png")
        ag_frames = [te / f"ampcab_glow_{i}.png" for i in range(3)]
        if all(p.exists() for p in ag_frames):
            pack_sheet(ag_frames, 3, 1, 280, 160, ASSETS_DIR / "ampcab_3d_glow.png", mode="RGBA", glow_to_rgba=True)
        pt_frames = [te / f"preamp_toggle_{i}.png" for i in range(3)]
        if all(p.exists() for p in pt_frames):
            pack_sheet(pt_frames, 3, 1, 560, 320, ASSETS_DIR / "preamp_3d_toggles.png")
        am_frames = [te / f"ampcab_mic_{i}.png" for i in range(4)]
        if all(p.exists() for p in am_frames):
            pack_sheet(am_frames, 4, 1, 560, 320, ASSETS_DIR / "ampcab_3d_mics.png")

    ts = SCRIPT_DIR / "_tmp_sat_trio"
    if ts.exists():
        for prefix, out_name in (
            ("fold", "fold_3d_themes.png"),
            ("glass", "glass_3d_themes.png"),
            ("digital", "digital_3d_themes.png"),
        ):
            frames = [ts / f"{prefix}_{i}_{t}.png" for i, t in enumerate(THEMES)]
            if all(p.exists() for p in frames):
                pack_sheet(frames, 3, 2, 560, 320, ASSETS_DIR / out_name, shadow_fade=(0.10, 0.10))
        fs_frames = [ts / f"fold_state_{i}.png" for i in range(4)]
        if all(p.exists() for p in fs_frames):
            pack_sheet(fs_frames, 4, 1, 560, 320, ASSETS_DIR / "fold_3d_states.png")
        gg_frames = [ts / f"glass_glow_{i}.png" for i in range(3)]
        if all(p.exists() for p in gg_frames):
            pack_sheet(gg_frames, 3, 1, 280, 160, ASSETS_DIR / "glass_3d_glow.png", mode="RGBA", glow_to_rgba=True)
        dm_frames = [ts / f"digital_model_{i}.png" for i in range(5)]
        if all(p.exists() for p in dm_frames):
            pack_sheet(dm_frames, 5, 1, 560, 320, ASSETS_DIR / "digital_3d_models.png")

    if all((SCRIPT_DIR / f).exists() for f in ("valves_layout.json", "vinyl_layout.json", "tape_layout.json")):
        write_layout_header()

    # Enforce unclipped solid pixel margins on all main 3D chassis atlases
    for fname, cols, rows in (
        ("tape_3d_themes.png", 3, 2),
        ("vinyl_3d_themes.png", 3, 2),
        ("valves_3d_chassis.png", 3, 2),
        ("valves_3d_models.png", 7, 2),
        ("preamp_3d_themes.png", 3, 2),
        ("dibox_3d_themes.png", 3, 2),
        ("xfmr_3d_themes.png", 3, 2),
        ("transistor_3d_themes.png", 3, 2),
        ("ampcab_3d_themes.png", 3, 2),
        ("ampcab_3d_head.png", 3, 2),
        ("ampcab_3d_combo.png", 3, 2),
        ("fold_3d_themes.png", 3, 2),
        ("glass_3d_themes.png", 3, 2),
        ("digital_3d_themes.png", 3, 2),
    ):
        p = ASSETS_DIR / fname
        if p.exists():
            verify_unclipped_margins(p, cols, rows, min_solid_px=22)

    names = [
        "tape_3d_themes.png", "tape_3d_ribbon.png", "tape_3d_reels_studer.png",
        "tape_3d_reels_ampex.png", "tape_3d_reels_vintage.png",
        "tape_3d_reels_revox.png", "tape_3d_reels_basf.png", "tape_3d_reels_master.png",
        "tape_3d_states.png",
        "vinyl_3d_themes.png", "vinyl_3d_discs.png", "vinyl_3d_parts.png", "vinyl_3d_cartridges.png",
        "vinyl_3d_drives.png", "vinyl_3d_clamps.png",
        "valves_3d_chassis.png", "valves_3d_models.png", "valves_3d_glow.png", "valves_3d_variants.png",
        "preamp_3d_themes.png", "preamp_3d_controls.png", "preamp_3d_toggles.png",
        "dibox_3d_themes.png", "dibox_3d_states.png",
        "xfmr_3d_themes.png", "xfmr_3d_models.png",
        "transistor_3d_themes.png", "transistor_3d_models.png",
        "ampcab_3d_themes.png", "ampcab_3d_head.png", "ampcab_3d_combo.png", "ampcab_3d_glow.png",
        "ampcab_3d_mics.png",
        "fold_3d_themes.png", "fold_3d_states.png",
        "glass_3d_themes.png", "glass_3d_glow.png",
        "digital_3d_themes.png", "digital_3d_models.png",
    ]
    total = sum((ASSETS_DIR / n).stat().st_size for n in names if (ASSETS_DIR / n).exists())
    print(f"TOTAL Cycles 3D Atlases: {total / (1024 * 1024):.2f} MB")


if __name__ == "__main__":
    cmd = sys.argv[1] if len(sys.argv) > 1 else "compose"
    if cmd == "labels":
        make_labels()
    else:
        compose_all()
