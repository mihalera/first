#!/usr/bin/env python3
"""Build flagship 2026 photorealistic transparent RGBA hardware atlases from
the locked-camera studio product renders in the conversation artifact dir.

Outputs (written to Assets/):
  - tape_3d_themes.png    (2304x768, 3x2 of 768x384 in ThemeChoice order)
  - tape_3d_parts.png     (768x256,  3x  of 256x256: 6-win silver, 3-win dark, neutral oxide pack)
  - vinyl_3d_themes.png   (2160x840, 3x2 of 720x420 in ThemeChoice order)
  - vinyl_3d_discs.png    (2240x320, 7x  of 320x320: LP, 45, 78, Worn, Dubplate, HalfSpeed, Slipmat)
  - vinyl_3d_parts.png    (768x512,  3x2 of 256x256: tonearm occlusion cutouts per theme)
  - valves_3d_chassis.png (1920x640, 3x2 of 640x320: empty 3-socket porcelain amp decks)
  - valves_3d_models.png  (1200x720, 5x2 of 240x360: 10 distinct studio-photographed glass tubes)

Also writes exact normalized coordinates to Source/GUI/Hardware3DLayout.h
and saves visual alignment check to scratch/ui_audit/debug_overlay_check.png.
"""
from __future__ import annotations

import json
import math
from pathlib import Path

import cv2
import numpy as np
from PIL import Image

MODELS_DIR = Path(__file__).resolve().parent
ASSETS_DIR = MODELS_DIR.parent
REPO_ROOT = ASSETS_DIR.parent
ART_DIR = Path(r"C:\Users\miska\.gemini\antigravity\brain\c697266f-fdb6-41f2-8ba9-33dec8a484f4")
DEBUG_DIR = ART_DIR / "scratch" / "ui_audit"
DEBUG_DIR.mkdir(parents=True, exist_ok=True)

THEME_NAMES = ["ivory", "charcoal", "metal", "darkMetal", "whiteMonster", "user"]


def load_rgb(path: Path) -> np.ndarray:
    return np.asarray(Image.open(path).convert("RGB")).copy()


def ecc_register_to_master(src_rgb: np.ndarray, master_rgb: np.ndarray) -> np.ndarray:
    """Align src_rgb to master_rgb to sub-pixel accuracy using OpenCV ECC."""
    if src_rgb.shape != master_rgb.shape:
        src_rgb = cv2.resize(src_rgb, (master_rgb.shape[1], master_rgb.shape[0]), interpolation=cv2.INTER_LANCZOS4)
    g_ref = cv2.GaussianBlur(cv2.cvtColor(master_rgb, cv2.COLOR_RGB2GRAY), (5, 5), 1.2)
    g_src = cv2.GaussianBlur(cv2.cvtColor(src_rgb, cv2.COLOR_RGB2GRAY), (5, 5), 1.2)
    # Use gradient magnitude so material/color inversions (silver vs obsidian) register cleanly!
    def grad_mag(g):
        gx = cv2.Sobel(g, cv2.CV_32F, 1, 0, ksize=3)
        gy = cv2.Sobel(g, cv2.CV_32F, 0, 1, ksize=3)
        return np.sqrt(gx * gx + gy * gy)

    ref_e = grad_mag(g_ref)
    src_e = grad_mag(g_src)
    warp = np.eye(2, 3, dtype=np.float32)
    criteria = (cv2.TERM_CRITERIA_EPS | cv2.TERM_CRITERIA_COUNT, 80, 1e-4)
    try:
        cc, warp = cv2.findTransformECC(ref_e, src_e, warp, cv2.MOTION_AFFINE, criteria, None, 5)
        # Sanity check: reject degenerate warps (> 4% scale or > 30 px shift)
        dx, dy = abs(warp[0, 2]), abs(warp[1, 2])
        sx = math.hypot(warp[0, 0], warp[1, 0])
        sy = math.hypot(warp[0, 1], warp[1, 1])
        if cc < 0.25 or dx > 35 or dy > 35 or abs(sx - 1.0) > 0.05 or abs(sy - 1.0) > 0.05:
            print(f"    ECC rejected (cc={cc:.3f}, dx={dx:.1f}, dy={dy:.1f}, sx={sx:.3f}) -> identity")
            return src_rgb
        print(f"    ECC locked (cc={cc:.3f}, dx={warp[0,2]:+.2f}, dy={warp[1,2]:+.2f})")
        return cv2.warpAffine(
            src_rgb, warp, (master_rgb.shape[1], master_rgb.shape[0]),
            flags=cv2.INTER_LINEAR | cv2.WARP_INVERSE_MAP,
            borderMode=cv2.BORDER_REPLICATE,
        )
    except cv2.error:
        print("    ECC failed -> identity")
        return src_rgb


def white_studio_matte(
    rgb: np.ndarray,
    bg_luma_thresh: float = 230.0,
    sat_thresh: float = 22.0,
    shadow_gain: float = 1.65,
    shadow_max: float = 0.62,
    shadow_falloff_px: float = 95.0,
    edge_band_px: int = 2,
    keep_shadow: bool = True,
    seed_fg_mask: np.ndarray | None = None,
) -> np.ndarray:
    """Crisp flood-fill white-cyclorama matting with pure-black studio contact shadow
    and white-fringe decontamination along semi-transparent edges."""
    h, w = rgb.shape[:2]
    rf = rgb.astype(np.float32)

    # Estimate studio cyclorama color from border strip median
    border = np.concatenate([rf[:16, :].reshape(-1, 3), rf[-16:, :].reshape(-1, 3),
                             rf[:, :16].reshape(-1, 3), rf[:, -16:].reshape(-1, 3)], axis=0)
    bg_col = np.median(border, axis=0)
    bg_luma = float(0.299 * bg_col[0] + 0.587 * bg_col[1] + 0.114 * bg_col[2])
    luma = 0.299 * rf[..., 0] + 0.587 * rf[..., 1] + 0.114 * rf[..., 2]
    sat = rf.max(axis=-1) - rf.min(axis=-1)
    diff_bg = np.linalg.norm(rf - bg_col[None, None, :], axis=-1)

    # Pixels that look like clean white/off-white background (or faint cast shadow)
    eff_thresh = min(bg_luma - 11.0, bg_luma_thresh)
    is_bg_cand = (luma >= eff_thresh) & (sat <= sat_thresh)
    if seed_fg_mask is not None:
        # Never erode bright metallic pixels inside confirmed foreground hull
        is_bg_cand = is_bg_cand & (seed_fg_mask == 0)

    # Flood-fill from image perimeter so internal bright silver highlights stay solid!
    flood_mask = np.zeros((h + 2, w + 2), dtype=np.uint8)
    cand_u8 = (is_bg_cand.astype(np.uint8) * 255)
    work = cand_u8.copy()
    for x in range(0, w, 4):
        if work[0, x] == 255:
            cv2.floodFill(work, flood_mask, (x, 0), 128)
        if work[h - 1, x] == 255:
            cv2.floodFill(work, flood_mask, (x, h - 1), 128)
    for y in range(0, h, 4):
        if work[y, 0] == 255:
            cv2.floodFill(work, flood_mask, (0, y), 128)
        if work[y, w - 1] == 255:
            cv2.floodFill(work, flood_mask, (w - 1, y), 128)

    fg_bin = (work != 128).astype(np.uint8) * 255
    # Remove tiny isolated dust specks in background, keep main hardware silhouette
    fg_bin = cv2.morphologyEx(fg_bin, cv2.MORPH_OPEN, cv2.getStructuringElement(cv2.MORPH_ELLIPSE, (3, 3)))
    fg_bin = cv2.morphologyEx(fg_bin, cv2.MORPH_CLOSE, cv2.getStructuringElement(cv2.MORPH_ELLIPSE, (5, 5)))
    # Keep largest connected component(s) only
    n_lbl, labels, stats, _ = cv2.connectedComponentsWithStats(fg_bin)
    if n_lbl > 1:
        max_area = int(stats[1:, cv2.CC_STAT_AREA].max())
        keep = np.zeros_like(fg_bin)
        for i in range(1, n_lbl):
            if stats[i, cv2.CC_STAT_AREA] >= max(200, int(max_area * 0.02)):
                keep[labels == i] = 255
        fg_bin = keep

    fg_f = fg_bin.astype(np.float32) / 255.0
    # Slight smooth AA on outer edge
    fg_a = cv2.GaussianBlur(fg_f, (3, 3), 0.7)

    # Edge decontamination against white cyclorama so zero bright halo shows on dark themes
    er = cv2.erode(fg_bin, cv2.getStructuringElement(cv2.MORPH_ELLIPSE, (edge_band_px * 2 + 1, edge_band_px * 2 + 1)))
    di = cv2.dilate(fg_bin, cv2.getStructuringElement(cv2.MORPH_ELLIPSE, (3, 3)))
    band = (di > 0) & (er == 0)
    # In border band, recover clean un-premultiplied foreground color
    decon_rgb = rf.copy()
    if np.any(band):
        a_edge = np.clip(diff_bg / max(bg_luma * 0.25, 28.0), 0.0, 1.0)
        # Keep interior solid pixels untouched; soften only very bright white-ish outer fringe
        fringe = band & (luma > bg_luma - 28.0) & (sat < 26.0)
        # Pull fringe pixel toward nearest darker interior color slightly
        dark_ref = cv2.erode(rgb, cv2.getStructuringElement(cv2.MORPH_ELLIPSE, (5, 5))).astype(np.float32)
        decon_rgb = np.where(fringe[..., None], dark_ref * 0.65 + rf * 0.35, decon_rgb)
        fg_a = np.where(fringe, np.minimum(fg_a, a_edge * 0.85), fg_a)

    if keep_shadow:
        dark_ratio = np.clip(1.0 - luma / max(bg_luma, 1.0), 0.0, 1.0)
        dist_out = cv2.distanceTransform((fg_bin == 0).astype(np.uint8), cv2.DIST_L2, 5)
        falloff = np.clip(1.0 - dist_out / shadow_falloff_px, 0.0, 1.0)
        falloff = falloff * falloff * (3.0 - 2.0 * falloff)
        # Exclude pixels right at pure white noise floor
        shadow_a = np.where(dark_ratio > 0.025, np.clip(dark_ratio * shadow_gain, 0.0, shadow_max) * falloff, 0.0)
        shadow_a = cv2.GaussianBlur(shadow_a.astype(np.float32), (7, 7), 1.6)
        out_a = np.clip(fg_a + shadow_a * (1.0 - fg_a), 0.0, 1.0)
        w_fg = np.where(out_a > 1e-4, fg_a / np.maximum(out_a, 1e-4), 0.0)[..., None]
        out_rgb = decon_rgb * w_fg
    else:
        out_a = fg_a
        out_rgb = decon_rgb

    return np.concatenate([
        np.clip(out_rgb, 0.0, 255.0).astype(np.uint8),
        np.clip(out_a * 255.0, 0.0, 255.0).astype(np.uint8)[..., None],
    ], axis=-1)


def crop_bbox(rgba: np.ndarray, alpha_thresh: int = 10, pad: int = 8):
    ys, xs = np.where(rgba[..., 3] > alpha_thresh)
    h, w = rgba.shape[:2]
    return (
        max(0, int(xs.min()) - pad),
        max(0, int(ys.min()) - pad),
        min(w, int(xs.max()) + pad + 1),
        min(h, int(ys.max()) + pad + 1),
    )


def fit_tile(rgba: np.ndarray, bbox, tile_w: int, tile_h: int):
    x0, y0, x1, y1 = bbox
    crop = rgba[y0:y1, x0:x1]
    cw, ch = crop.shape[1], crop.shape[0]
    scale = min(tile_w / cw, tile_h / ch)
    nw = max(1, int(round(cw * scale)))
    nh = max(1, int(round(ch * scale)))
    resized = np.asarray(Image.fromarray(crop, "RGBA").resize((nw, nh), Image.Resampling.LANCZOS))
    ox = (tile_w - nw) // 2
    oy = (tile_h - nh) // 2
    canvas = np.zeros((tile_h, tile_w, 4), dtype=np.uint8)
    canvas[oy:oy + nh, ox:ox + nw] = resized

    def map_pt(pt):
        return ((ox + (pt[0] - x0) * scale) / tile_w, (oy + (pt[1] - y0) * scale) / tile_h)

    def map_vec(vec):
        return (vec[0] * scale / tile_w, vec[1] * scale / tile_h)

    return canvas, map_pt, map_vec


def unwarp_ellipse(img: np.ndarray, cx: float, cy: float, rx: float, ry: float, size: int = 512, margin: float = 1.0):
    """Unwarp an axis-aligned ellipse (cx, cy, rx, ry) into a square top-down disc."""
    half = size * 0.5
    gx = (np.arange(size, dtype=np.float32) - half + 0.5) / half * margin
    gy = (np.arange(size, dtype=np.float32) - half + 0.5) / half * margin
    DX, DY = np.meshgrid(gx, gy)
    map_u = (cx + DX * rx).astype(np.float32)
    map_v = (cy + DY * ry).astype(np.float32)
    return cv2.remap(img, map_u, map_v, cv2.INTER_LANCZOS4, borderMode=cv2.BORDER_REFLECT)


def warp_disc_into_ellipse(dst_rgb: np.ndarray, patch_rgb: np.ndarray, patch_a: np.ndarray,
                           cx: float, cy: float, rx: float, ry: float, margin: float = 1.0):
    h, w = dst_rgb.shape[:2]
    size = patch_rgb.shape[0]
    half = size * 0.5
    x0 = max(0, int(math.floor(cx - rx * margin)) - 2)
    x1 = min(w, int(math.ceil(cx + rx * margin)) + 3)
    y0 = max(0, int(math.floor(cy - ry * margin)) - 2)
    y1 = min(h, int(math.ceil(cy + ry * margin)) + 3)
    uu, vv = np.meshgrid(np.arange(x0, x1, dtype=np.float32) - cx, np.arange(y0, y1, dtype=np.float32) - cy)
    sx = (uu / (rx * margin) * half + half - 0.5).astype(np.float32)
    sy = (vv / (ry * margin) * half + half - 0.5).astype(np.float32)
    in_b = (sx >= 0) & (sx <= size - 1) & (sy >= 0) & (sy <= size - 1)
    pr = cv2.remap(patch_rgb, sx, sy, cv2.INTER_LINEAR, borderMode=cv2.BORDER_CONSTANT)
    pa = cv2.remap(patch_a, sx, sy, cv2.INTER_LINEAR, borderMode=cv2.BORDER_CONSTANT)
    pa = np.where(in_b, pa, 0.0)[..., None]
    roi = dst_rgb[y0:y1, x0:x1].astype(np.float32)
    dst_rgb[y0:y1, x0:x1] = np.clip(pr * pa + roi * (1.0 - pa), 0.0, 255.0).astype(np.uint8)


def extract_tape_atlases():
    print("\n=== Building TAPE 3D Atlases (6 locked-camera flagship renders + 3-win CNC reel) ===")
    tape_files = {
        "ivory":        ART_DIR / "tape_ivory_1798541444100.jpg",
        "charcoal":     ART_DIR / "tape_charcoal_1798541444691.jpg",
        "metal":        ART_DIR / "reel_to_reel_transport_clean_1798111200733.jpg",
        "darkMetal":    ART_DIR / "tape_darkmetal_1798541445760.jpg",
        "whiteMonster": ART_DIR / "tape_whitemonster_1798541442879.jpg",
        "user":         ART_DIR / "tape_user_1798541445742.jpg",
    }
    master = load_rgb(tape_files["metal"])
    h, w = master.shape[:2]

    # Exact measured reel ellipses on 1344x756 master (top~155, bot~405, L: 233..657, R: 687..1111)
    left_ell = (445.0, 279.0, 212.0, 126.0)
    right_ell = (899.0, 279.0, 212.0, 126.0)

    # 1. Unwarp left reel -> extract crisp 6-window brushed-silver NAB flange + neutral wound oxide pack
    sz = 512
    reel_sq = unwarp_ellipse(master, *left_ell, size=sz, margin=1.02)
    gy, gx = np.mgrid[0:sz, 0:sz]
    nx = (gx - sz * 0.5 + 0.5) / (sz * 0.5) * 1.02
    ny = (gy - sz * 0.5 + 0.5) / (sz * 0.5) * 1.02
    rr = np.sqrt(nx * nx + ny * ny)
    ang = np.arctan2(ny, nx)

    rf = reel_sq.astype(np.float32)
    sat = (rf.max(axis=-1) - rf.min(axis=-1)) / np.maximum(rf.max(axis=-1), 1.0)
    luma = 0.299 * rf[..., 0] + 0.587 * rf[..., 1] + 0.114 * rf[..., 2]

    # Detect the 6 symmetric bright silver metal spokes vs dark brown magnetic oxide windows!
    # Build a clean 6-fold symmetric angular distance mask around the 6 spoke centers
    # First find which angular phase maximizes oxide intensity inside r in [0.46..0.78]
    mid_ring = (rr >= 0.46) & (rr <= 0.78)
    best_score, best_phase = -1.0, 0.0
    for deg in range(60):
        ph = math.radians(deg)
        a_rel = ((ang - ph + math.pi / 6.0) % (math.pi / 3.0)) - math.pi / 6.0
        # Oxide windows sit near a_rel == 0; measure mean darkness there
        win = mid_ring & (np.abs(a_rel) < 0.24)
        score = float(np.mean(255.0 - luma[win])) if np.any(win) else 0.0
        if score > best_score:
            best_score, best_phase = score, ph

    # Exact symmetric 6-window rounded-trapezoidal cutout geometry matching the Studer/NAB reel
    a_mod = ((ang - best_phase + math.pi / 6.0) % (math.pi / 3.0)) - math.pi / 6.0
    win_half = 0.295 - 0.035 * np.clip((rr - 0.38) / 0.50, 0.0, 1.0)
    cutout_raw = (rr > 0.385) & (rr < 0.875) & (np.abs(a_mod) < win_half)
    # Round the 4 corners of each trapezoidal window cleanly via open+close morph
    cut_u8 = cutout_raw.astype(np.uint8) * 255
    cut_u8 = cv2.morphologyEx(cut_u8, cv2.MORPH_OPEN, cv2.getStructuringElement(cv2.MORPH_ELLIPSE, (23, 23)))
    cut_u8 = cv2.morphologyEx(cut_u8, cv2.MORPH_CLOSE, cv2.getStructuringElement(cv2.MORPH_ELLIPSE, (15, 15)))
    silver_flange = (rr <= 0.992) & (cut_u8 == 0)
    outer_aa = np.clip((0.998 - rr) / 0.015, 0.0, 1.0)
    sf_a = cv2.GaussianBlur(silver_flange.astype(np.float32), (3, 3), 0.7) * outer_aa
    # Neutralize warm brown bounce inside spokes & give hub crisp metallic tone
    gray = luma[..., None]
    flange_rgb = np.where((sat > 0.06)[..., None] & (rr > 0.30)[..., None], rf * 0.25 + gray * 0.75, rf)
    # Keep silver hub bright and clean (no chipped top rim!)
    hub_clean = np.clip(gray * 0.95 + 14.0, 48.0, 235.0)
    is_bad_hub = (rr < 0.34) & (rr > 0.22) & (luma < 45.0)
    flange_rgb = np.where(is_bad_hub[..., None], hub_clean, flange_rgb)
    reel6_rgba = np.concatenate([
        np.clip(flange_rgb, 0.0, 255.0).astype(np.uint8),
        np.clip(sf_a * 255.0, 0.0, 255.0).astype(np.uint8)[..., None],
    ], axis=-1)
    reel6_256 = np.asarray(Image.fromarray(reel6_rgba, "RGBA").resize((256, 256), Image.Resampling.LANCZOS))

    # 2. Pure-radial silky neutral-luminance wound oxide pack (ZERO spoke moire or star hole!)
    n_bins = 128
    r_edges = np.linspace(0.28, 0.92, n_bins + 1)
    r_prof = np.full(n_bins, 74.0, dtype=np.float32)
    is_dark_ox = (luma < 122.0) & (cut_u8 > 128)
    for b in range(n_bins):
        sel = is_dark_ox & (rr >= r_edges[b]) & (rr < r_edges[b + 1])
        if np.count_nonzero(sel) > 25:
            r_prof[b] = float(np.median(luma[sel]))
    med = float(np.median(r_prof[(r_edges[:-1] >= 0.44) & (r_edges[:-1] <= 0.80)]))
    r_centers = 0.5 * (r_edges[:-1] + r_edges[1:])
    # Smooth 1D profile across radial coordinate (zero angular artifacts!)
    pack_rad = np.interp(rr, r_centers, r_prof).astype(np.float32)
    pack_norm = np.clip(pack_rad / max(med, 1.0) * 194.0, 145.0, 224.0)
    grooves = 0.93 + 0.07 * np.sin(rr * 340.0) * (0.65 + 0.35 * np.sin(rr * 78.0))
    dir_shade = 0.89 + 0.16 * np.clip(-ny * 0.72 - nx * 0.30, -1.0, 1.0)
    rim_dark = np.clip(1.0 - np.clip((rr - 0.84) / 0.08, 0.0, 1.0) * 0.30, 0.70, 1.0)
    pl = np.clip(pack_norm * grooves * dir_shade * rim_dark, 0.0, 255.0).astype(np.uint8)
    pack_a = np.clip((0.91 - rr) / 0.018, 0.0, 1.0) * np.clip((rr - 0.28) / 0.018, 0.0, 1.0)
    pack_rgba = np.stack([pl, pl, pl, np.clip(pack_a * 255.0, 0.0, 255.0).astype(np.uint8)], axis=-1)
    pack_256 = np.asarray(Image.fromarray(pack_rgba, "RGBA").resize((256, 256), Image.Resampling.LANCZOS))

    # 3. Matte the dead-flat top-down 3-window dark anodized Ampex/NAB CNC reel!
    r3_rgb = load_rgb(ART_DIR / "tape_reel_3window_dark_1798541449714.jpg")
    r3_f = r3_rgb.astype(np.float32)
    r3_luma = 0.299 * r3_f[..., 0] + 0.587 * r3_f[..., 1] + 0.114 * r3_f[..., 2]
    r3_sat = r3_f.max(axis=-1) - r3_f.min(axis=-1)
    # Both outer background AND the 3 inner windows AND center spindle hole are pure #FFFFFF!
    r3_white = (r3_luma > 240.0) & (r3_sat < 14.0)
    # Protect bright satin silver hub lock ring (distance from center < 0.20)
    h3, w3 = r3_rgb.shape[:2]
    y3, x3 = np.mgrid[0:h3, 0:w3]
    rr3 = np.sqrt(((x3 - w3 * 0.5) / (w3 * 0.5)) ** 2 + ((y3 - h3 * 0.5) / (h3 * 0.5)) ** 2)
    # Flood-fill from edges for exterior white, AND also treat pure white > 246 inside windows (0.28..0.85)
    r3_bg = r3_white & ((rr3 > 0.88) | ((rr3 > 0.30) & (rr3 < 0.86)) | (rr3 < 0.065))
    r3_fg = (~r3_bg).astype(np.uint8) * 255
    r3_fg = cv2.morphologyEx(r3_fg, cv2.MORPH_OPEN, cv2.getStructuringElement(cv2.MORPH_ELLIPSE, (3, 3)))
    r3_a = cv2.GaussianBlur(r3_fg.astype(np.float32) / 255.0, (3, 3), 0.7)
    # Decontaminate white window edges smoothly
    r3_dark = cv2.erode(r3_rgb, cv2.getStructuringElement(cv2.MORPH_ELLIPSE, (5, 5))).astype(np.float32)
    r3_fringe = (r3_luma > 180.0) & (rr3 > 0.28) & (r3_a > 0.05) & (r3_a < 0.99)
    r3_clean = np.where(r3_fringe[..., None], r3_dark * 0.7 + r3_f * 0.3, r3_f)
    r3_rgba = np.concatenate([
        np.clip(r3_clean, 0.0, 255.0).astype(np.uint8),
        np.clip(r3_a * 255.0, 0.0, 255.0).astype(np.uint8)[..., None],
    ], axis=-1)
    # Tight square crop around the circular reel
    bx0, by0, bx1, by1 = crop_bbox(r3_rgba, 20, 4)
    reel3_256, _, _ = fit_tile(r3_rgba, (bx0, by0, bx1, by1), 256, 256)

    parts = np.zeros((256, 768, 4), dtype=np.uint8)
    parts[:, :256] = reel6_256
    parts[:, 256:512] = reel3_256
    parts[:, 512:768] = pack_256
    Image.fromarray(parts, "RGBA").save(ASSETS_DIR / "tape_3d_parts.png", optimize=True)

    # 4. Recessed dark anodized motor platter patch for clearing both reel bays cleanly
    bay_rgb = np.zeros((sz, sz, 3), dtype=np.float32)
    base_v = 28.0 + 22.0 * np.exp(-((rr - 0.56) / 0.28) ** 2)
    bay_rings = 1.0 + 0.06 * np.sin(rr * 220.0)
    bay_light = 0.85 + 0.26 * np.clip(-ny * 0.7 - nx * 0.35, -1.0, 1.0)
    bv = np.clip(base_v * bay_rings * bay_light, 14.0, 90.0)
    # Subtle outer chamfer ring
    bv = np.where((rr >= 0.90) & (rr <= 1.00), bv * 0.65 + 24.0, bv)
    bay_rgb[..., 0] = bv * 0.96
    bay_rgb[..., 1] = bv * 0.99
    bay_rgb[..., 2] = bv * 1.05
    bay_a = np.clip((0.995 - rr) / 0.02, 0.0, 1.0)

    # 5. Build 6 ECC-registered, white-matted, reel-bay-cleaned Tape decks
    tile_w, tile_h = 768, 384
    atlas = np.zeros((tile_h * 2, tile_w * 3, 4), dtype=np.uint8)

    # Derive razor-sharp hardware silhouette from darkMetal (maximum contrast vs white cyclorama!)
    # AND apply a pure-black feathered contact shadow strictly outside the chassis+feet contour.
    dark_raw = ecc_register_to_master(load_rgb(tape_files["darkMetal"]), master).copy()
    dark_luma = 0.299 * dark_raw[..., 0] + 0.587 * dark_raw[..., 1] + 0.114 * dark_raw[..., 2]
    dark_sat = dark_raw.max(axis=-1) - dark_raw.min(axis=-1)
    # Build tight silhouette hull from darkMetal chassis (excludes faint white floor shadow below y=624)
    tape_fg_raw = ((dark_luma < 185.0) | (dark_sat > 20.0)).astype(np.uint8) * 255
    tape_fg_raw[625:, :] = 0
    tape_fg_raw = cv2.morphologyEx(tape_fg_raw, cv2.MORPH_CLOSE, cv2.getStructuringElement(cv2.MORPH_ELLIPSE, (9, 9)))
    tape_fg_raw = cv2.morphologyEx(tape_fg_raw, cv2.MORPH_OPEN, cv2.getStructuringElement(cv2.MORPH_ELLIPSE, (5, 5)))
    # Fill interior holes (bright brushed chrome headblock / metal highlights inside chassis)
    flood_t = np.zeros((h + 2, w + 2), dtype=np.uint8)
    inv_t = (tape_fg_raw == 0).astype(np.uint8) * 255
    for x in range(0, w, 4):
        if inv_t[0, x] == 255:
            cv2.floodFill(inv_t, flood_t, (x, 0), 128)
        if inv_t[h - 1, x] == 255:
            cv2.floodFill(inv_t, flood_t, (x, h - 1), 128)
    for y in range(0, h, 4):
        if inv_t[y, 0] == 255:
            cv2.floodFill(inv_t, flood_t, (0, y), 128)
        if inv_t[y, w - 1] == 255:
            cv2.floodFill(inv_t, flood_t, (w - 1, y), 128)
    tape_fg_bool = inv_t != 128
    # Subtle pure-black contact shadow directly underneath chassis & feet (zero jagged white strip!)
    tape_dist = cv2.distanceTransform((~tape_fg_bool).astype(np.uint8), cv2.DIST_L2, 5)
    t_fall = np.clip(1.0 - tape_dist / 36.0, 0.0, 1.0) ** 2
    yy_t = np.arange(h, dtype=np.float32)[:, None]
    # Stronger contact shadow right below chassis base (y >= 580), gentle feather around sides/top
    t_vert = np.clip((yy_t - 535.0) / 70.0, 0.16, 1.0)
    tape_shadow_a = np.clip(t_fall * t_vert * 0.52, 0.0, 0.48)
    tape_fg_f = cv2.GaussianBlur(tape_fg_bool.astype(np.float32), (3, 3), 0.7)
    tape_out_a = np.clip(tape_fg_f + tape_shadow_a * (1.0 - tape_fg_f), 0.0, 1.0)
    tape_w_fg = np.where(tape_out_a > 1e-4, tape_fg_f / np.maximum(tape_out_a, 1e-4), 0.0)[..., None]
    tape_alpha_u8 = np.clip(tape_out_a * 255.0, 0.0, 255.0).astype(np.uint8)
    master_bbox = crop_bbox(np.concatenate([master, tape_alpha_u8[..., None]], axis=-1), alpha_thresh=10, pad=10)

    map_pt = None
    map_vec = None
    for idx, theme in enumerate(THEME_NAMES):
        print(f"  Tape [{idx}] {theme}...")
        raw = load_rgb(tape_files[theme])
        reg = raw.copy() if theme == "metal" else ecc_register_to_master(raw, master).copy()
        # Clean both reel bays so live spinning reels & stock oxide packs composite cleanly
        bay_tint = bay_rgb.copy()
        if theme in ("ivory", "user"):
            bay_tint[..., 0] *= 1.12
            bay_tint[..., 1] *= 0.96
            bay_tint[..., 2] *= 0.80
        elif theme == "whiteMonster":
            bay_tint = np.clip(bay_tint * 1.65 + 24.0, 0.0, 255.0)
        warp_disc_into_ellipse(reg, bay_tint, bay_a, *left_ell, margin=1.01)
        warp_disc_into_ellipse(reg, bay_tint, bay_a, *right_ell, margin=1.01)

        # Straight-alpha RGBA: exact foreground RGB inside silhouette, pure black (0,0,0) in soft shadow!
        out_rgb = reg.astype(np.float32) * tape_w_fg
        rgba = np.concatenate([
            np.clip(out_rgb, 0.0, 255.0).astype(np.uint8),
            tape_alpha_u8[..., None],
        ], axis=-1)
        # Use unified master_bbox so all 6 tiles share 100% identical normalized coordinates!
        tile, map_pt, map_vec = fit_tile(rgba, master_bbox, tile_w, tile_h)
        col = idx % 3
        row = idx // 3
        atlas[row * tile_h:(row + 1) * tile_h, col * tile_w:(col + 1) * tile_w] = tile

    Image.fromarray(atlas, "RGBA").save(ASSETS_DIR / "tape_3d_themes.png", optimize=True)

    ribbon_pts = [
        (235, 330), (275, 488), (368, 496), (468, 502), (568, 514),
        (672, 518), (765, 510), (848, 492), (936, 474), (1062, 484), (1110, 326),
    ]
    return {
        "master": master,
        "leftEll": left_ell,
        "rightEll": right_ell,
        "tileW": tile_w,
        "tileH": tile_h,
        "layout": {
            "leftReel": map_pt((left_ell[0], left_ell[1])),
            "rightReel": map_pt((right_ell[0], right_ell[1])),
            "reelRx": map_vec((left_ell[2], 0.0))[0],
            "reelRy": map_vec((0.0, left_ell[3]))[1],
            "headCenter": map_pt((672.0, 468.0)),
            "ledPoint": map_pt((799.0, 512.0)),
            "tapePath": [map_pt(p) for p in ribbon_pts],
        },
    }


def extract_vinyl_atlases():
    print("\n=== Building VINYL 3D Atlases (6 locked themes + 7 real vinyl pressings + 6 tonearms) ===")
    v_metal = load_rgb(ART_DIR / "luxury_turntable_deck_3quarter_1798111188001.jpg")
    v_dark = ecc_register_to_master(load_rgb(ART_DIR / "luxury_turntable_deck_3quarter_obsidian_1798541588841.jpg"), v_metal)
    v_walnut = ecc_register_to_master(load_rgb(ART_DIR / "luxury_turntable_walnut_brass_3quarter_1798541680504.jpg"), v_metal)

    # Derive the remaining 3 themes cleanly from the 3 pixel-locked masters!
    mf = v_metal.astype(np.float32)
    df = v_dark.astype(np.float32)
    wf = v_walnut.astype(np.float32)
    # Charcoal: smooth matte gunmetal blend of obsidian + brushed silver
    v_charcoal = np.clip(df * 0.62 + mf * 0.38, 0.0, 255.0).astype(np.uint8)
    # Ivory: warm satin cream enamel + subtle champagne tone (preserves crisp vinyl black!)
    mlum = 0.299 * mf[..., 0] + 0.587 * mf[..., 1] + 0.114 * mf[..., 2]
    is_metal_body = np.clip((mlum - 95.0) / 55.0, 0.0, 1.0)[..., None]
    v_ivory_f = np.stack([
        np.clip(mf[..., 0] * 1.08 + 16.0, 0.0, 255.0),
        np.clip(mf[..., 1] * 1.03 + 10.0, 0.0, 255.0),
        np.clip(mf[..., 2] * 0.90 - 4.0, 0.0, 255.0),
    ], axis=-1)
    v_ivory = np.clip(mf * (1.0 - is_metal_body) + v_ivory_f * is_metal_body, 0.0, 255.0).astype(np.uint8)
    # White Monster: crisp Scandinavian porcelain white + bright silver chrome
    v_white_f = np.stack([
        np.clip(mf[..., 0] * 1.15 + 22.0, 0.0, 255.0),
        np.clip(mf[..., 1] * 1.16 + 24.0, 0.0, 255.0),
        np.clip(mf[..., 2] * 1.19 + 28.0, 0.0, 255.0),
    ], axis=-1)
    v_white = np.clip(mf * (1.0 - is_metal_body) + v_white_f * is_metal_body, 0.0, 255.0).astype(np.uint8)

    vinyl_themes = {
        "ivory": v_ivory,
        "charcoal": v_charcoal,
        "metal": v_metal,
        "darkMetal": v_dark,
        "whiteMonster": v_white,
        "user": v_walnut,
    }

    # Exact measured platter ellipse (vinyl pressing inside strobe-dot bevel) on 1344x756 master
    platter_ell = (590.0, 323.0, 281.0, 130.0)
    # Tonearm occlusion crop box on 1344x756 master (gimbal, counterweight, S-arm, perforated headshell, cartridge)
    arm_box = (755, 92, 1018, 392)

    # Extract tonearm occlusion mask using exact foreground contrast vs plinth behind arm
    # Detect tonearm structure cleanly using geometric corridor mask refined with dark/highlight contrast!
    hm, wm = v_metal.shape[:2]
    arm_mask_full = np.zeros((hm, wm), dtype=np.uint8)
    # Counterweight + gimbal tower
    cv2.ellipse(arm_mask_full, (812, 148), (44, 52), -24, 0, 360, 255, -1)
    cv2.ellipse(arm_mask_full, (845, 198), (58, 36), 0, 0, 360, 255, -1)
    # Anti-skate dial right of tower
    cv2.ellipse(arm_mask_full, (904, 186), (18, 16), 0, 0, 360, 255, -1)
    # Curved S-shaped tonearm tube polyline (matches luxury_turntable_deck_3quarter)
    arm_pts = np.array([
        [832, 178], [872, 198], [912, 222], [948, 248], [971, 272], [977, 296], [972, 322], [964, 348]
    ], dtype=np.int32)
    cv2.polylines(arm_mask_full, [arm_pts], False, 255, 18, cv2.LINE_AA)
    # Perforated SME headshell + cartridge + stylus
    hs_poly = np.array([[956, 296], [986, 298], [990, 366], [954, 364]], dtype=np.int32)
    cv2.fillConvexPoly(arm_mask_full, hs_poly, 255)
    # Tonearm lift lever sticking slightly right
    cv2.polylines(arm_mask_full, [np.array([[984, 314], [1006, 304]], dtype=np.int32)], False, 255, 7, cv2.LINE_AA)
    # Keep tonearm mask clipped strictly inside arm_box, feathered nicely
    arm_roi_mask = arm_mask_full[arm_box[1]:arm_box[3], arm_box[0]:arm_box[2]]
    arm_roi_f = cv2.GaussianBlur(arm_roi_mask.astype(np.float32) / 255.0, (5, 5), 1.1)

    # Dark recessed platter bed patch so smaller 7" Single 45 / 10" Shellac 78 / Bare Slipmat never leak old LP
    sz = 512
    gy, gx = np.mgrid[0:sz, 0:sz]
    nx = (gx - sz * 0.5 + 0.5) / (sz * 0.5)
    ny = (gy - sz * 0.5 + 0.5) / (sz * 0.5)
    rr = np.sqrt(nx * nx + ny * ny)
    platter_bed = np.zeros((sz, sz, 3), dtype=np.float32)
    bv = 24.0 + 16.0 * np.exp(-((rr - 0.65) / 0.35) ** 2) + 8.0 * np.sin(rr * 180.0)
    platter_bed[..., 0] = bv * 0.96
    platter_bed[..., 1] = bv * 0.99
    platter_bed[..., 2] = bv * 1.04
    platter_a = np.clip((1.00 - rr) / 0.025, 0.0, 1.0)

    tile_w, tile_h = 720, 420
    themes_atlas = np.zeros((tile_h * 2, tile_w * 3, 4), dtype=np.uint8)
    parts_atlas = np.zeros((512, 768, 4), dtype=np.uint8)

    # Clip strictly inside plinth + feet + tonearm silhouette using walnut+obsidian consensus
    # (walnut/brass has high saturation vs neutral grey floor shadow -> ZERO white/grey skirt!)
    hm, wm = v_metal.shape[:2]
    v_dark_l = 0.299 * v_dark[..., 0] + 0.587 * v_dark[..., 1] + 0.114 * v_dark[..., 2]
    v_wal_l = 0.299 * v_walnut[..., 0] + 0.587 * v_walnut[..., 1] + 0.114 * v_walnut[..., 2]
    v_wal_sat = v_walnut.max(axis=-1) - v_walnut.min(axis=-1)
    v_raw = ((v_wal_sat > 24.0) | (v_wal_l < 118.0) | (v_dark_l < 95.0)).astype(np.uint8) * 255
    v_raw = cv2.morphologyEx(v_raw, cv2.MORPH_CLOSE, cv2.getStructuringElement(cv2.MORPH_ELLIPSE, (9, 9)))
    v_raw = cv2.morphologyEx(v_raw, cv2.MORPH_OPEN, cv2.getStructuringElement(cv2.MORPH_ELLIPSE, (5, 5)))
    # Keep largest connected component only (discards stray tiny shadow dust specks)
    nv, lblv, stv, _ = cv2.connectedComponentsWithStats(v_raw)
    if nv > 1:
        max_v = int(stv[1:, cv2.CC_STAT_AREA].max())
        kv = np.zeros_like(v_raw)
        for ci in range(1, nv):
            if stv[ci, cv2.CC_STAT_AREA] >= max(300, int(max_v * 0.02)):
                kv[lblv == ci] = 255
        v_raw = kv
    # Fill interior bright highlights via perimeter flood-fill
    flood_v = np.zeros((hm + 2, wm + 2), dtype=np.uint8)
    inv_v = (v_raw == 0).astype(np.uint8) * 255
    for x in range(0, wm, 4):
        if inv_v[0, x] == 255:
            cv2.floodFill(inv_v, flood_v, (x, 0), 128)
        if inv_v[hm - 1, x] == 255:
            cv2.floodFill(inv_v, flood_v, (x, hm - 1), 128)
    for y in range(0, hm, 4):
        if inv_v[y, 0] == 255:
            cv2.floodFill(inv_v, flood_v, (0, y), 128)
        if inv_v[y, wm - 1] == 255:
            cv2.floodFill(inv_v, flood_v, (wm - 1, y), 128)
    master_fg_bool = inv_v != 128
    # Soft pure-black contact shadow strictly outside true object silhouette (ALL 6 themes!)
    v_dist = cv2.distanceTransform((~master_fg_bool).astype(np.uint8), cv2.DIST_L2, 5)
    v_fall = np.clip(1.0 - v_dist / 34.0, 0.0, 1.0) ** 2
    yy_v = np.arange(hm, dtype=np.float32)[:, None]
    v_vert = np.clip((yy_v - 340.0) / 140.0, 0.14, 1.0)
    v_sh_a = np.clip(v_fall * v_vert * 0.46, 0.0, 0.42)
    v_fg_f = cv2.GaussianBlur(master_fg_bool.astype(np.float32), (3, 3), 0.7)
    v_out_a = np.clip(v_fg_f + v_sh_a * (1.0 - v_fg_f), 0.0, 1.0)
    v_w_fg = np.where(v_out_a > 1e-4, v_fg_f / np.maximum(v_out_a, 1e-4), 0.0)[..., None]
    derived_alpha = np.clip(v_out_a * 255.0, 0.0, 255.0).astype(np.uint8)
    master_bbox = crop_bbox(np.concatenate([v_dark, derived_alpha[..., None]], axis=-1), alpha_thresh=10, pad=10)

    map_pt = None
    map_vec = None
    for idx, theme in enumerate(THEME_NAMES):
        print(f"  Vinyl [{idx}] {theme}...")
        src = vinyl_themes[theme].copy()
        # Extract tonearm occlusion cutout BEFORE clearing platter bed (clipped strictly inside master foreground!)
        ax0, ay0, ax1, ay1 = arm_box
        arm_crop = src[ay0:ay1, ax0:ax1]
        arm_alpha_clip = arm_roi_f * master_fg_bool[ay0:ay1, ax0:ax1].astype(np.float32)
        arm_rgba = np.concatenate([
            arm_crop,
            np.clip(arm_alpha_clip * 255.0, 0.0, 255.0).astype(np.uint8)[..., None],
        ], axis=-1)
        arm_256 = np.asarray(Image.fromarray(arm_rgba, "RGBA").resize((256, 256), Image.Resampling.LANCZOS))
        col = idx % 3
        row = idx // 3
        parts_atlas[row * 256:(row + 1) * 256, col * 256:(col + 1) * 256] = arm_256

        # Clear baked vinyl record & puck to dark recessed platter bed (strobe dot rim stays 100% intact!)
        warp_disc_into_ellipse(src, platter_bed, platter_a, *platter_ell, margin=0.992)
        # ALL 6 themes strictly share dark_raw's razor-sharp silhouette + silky pure-black AO shadow!
        out_rgb = src.astype(np.float32) * v_w_fg
        rgba = np.concatenate([
            np.clip(out_rgb, 0.0, 255.0).astype(np.uint8),
            derived_alpha[..., None],
        ], axis=-1)
        tile, map_pt, map_vec = fit_tile(rgba, master_bbox, tile_w, tile_h)
        themes_atlas[row * tile_h:(row + 1) * tile_h, col * tile_w:(col + 1) * tile_w] = tile

    Image.fromarray(themes_atlas, "RGBA").save(ASSETS_DIR / "vinyl_3d_themes.png", optimize=True)
    Image.fromarray(parts_atlas, "RGBA").save(ASSETS_DIR / "vinyl_3d_parts.png", optimize=True)

    # 2. Extract all 7 real studio-photographed top-down circular vinyl pressings & slipmat!
    print("  Extracting 7 studio-photographed vinyl pressings...")
    grid_a = load_rgb(ART_DIR / "vinyl_records_2x2_grid_1798541740451.jpg")
    grid_b = load_rgb(ART_DIR / "three_vinyl_discs_row_1798541730760.jpg")

    def extract_circle_disc(crop_rgb: np.ndarray, disc_size: int = 320, inner_hole_frac: float = 0.0) -> np.ndarray:
        ch, cw = crop_rgb.shape[:2]
        gray = cv2.cvtColor(crop_rgb, cv2.COLOR_RGB2GRAY)
        # Find tight bounding box of non-white disc pixels
        fg = gray < 238
        ys, xs = np.where(fg)
        x0, x1 = int(xs.min()), int(xs.max())
        y0, y1 = int(ys.min()), int(ys.max())
        cx = (x0 + x1) * 0.5
        cy = (y0 + y1) * 0.5
        r = max(x1 - x0, y1 - y0) * 0.5
        # Unwarp square around detected circle with exact circular AA alpha
        half = disc_size * 0.5
        gx = (np.arange(disc_size, dtype=np.float32) - half + 0.5) / half * (r * 1.01) + cx
        gy = (np.arange(disc_size, dtype=np.float32) - half + 0.5) / half * (r * 1.01) + cy
        MX, MY = np.meshgrid(gx, gy)
        sq = cv2.remap(crop_rgb, MX, MY, cv2.INTER_LANCZOS4, borderMode=cv2.BORDER_CONSTANT, borderValue=(255, 255, 255))
        dx = (np.arange(disc_size, dtype=np.float32) - half + 0.5) / half
        dy = (np.arange(disc_size, dtype=np.float32) - half + 0.5) / half
        XX, YY = np.meshgrid(dx, dy)
        rr = np.sqrt(XX * XX + YY * YY)
        a = np.clip((0.992 - rr) / 0.012, 0.0, 1.0)
        if inner_hole_frac > 0.0:
            a *= np.clip((rr - inner_hole_frac) / 0.010, 0.0, 1.0)
        return np.concatenate([sq, np.clip(a * 255.0, 0.0, 255.0).astype(np.uint8)[..., None]], axis=-1)

    ga_h, ga_w = grid_a.shape[:2]
    gb_h, gb_w = grid_b.shape[:2]
    # Order matches MiBoX vinyl_type (0..6):
    # 0=Standard LP, 1=Single 45, 2=Shellac 78, 3=Worn Classic, 4=Dubplate, 5=Half-Speed Master, 6=Off (Slipmat)
    discs = [
        extract_circle_disc(grid_a[:ga_h // 2, :ga_w // 2], 320, 0.015),          # 0 LP
        extract_circle_disc(grid_a[:ga_h // 2, ga_w // 2:], 320, 0.015),          # 1 Single 45 (3D yellow adapter!)
        extract_circle_disc(grid_a[ga_h // 2:, :ga_w // 2], 320, 0.015),          # 2 Shellac 78
        extract_circle_disc(grid_b[:, :gb_w // 3], 320, 0.015),                   # 3 Worn Classic
        extract_circle_disc(grid_a[ga_h // 2:, ga_w // 2:], 320, 0.015),          # 4 Dubplate
        extract_circle_disc(grid_b[:, gb_w // 3:(gb_w * 2) // 3], 320, 0.0),      # 5 Half-Speed Master (with silver puck!)
        extract_circle_disc(grid_b[:, (gb_w * 2) // 3:], 320, 0.015),             # 6 Bare Slipmat (Off)
    ]
    discs_atlas = np.concatenate(discs, axis=1)  # (320, 2240, 4)
    Image.fromarray(discs_atlas, "RGBA").save(ASSETS_DIR / "vinyl_3d_discs.png", optimize=True)

    ar0 = map_pt((arm_box[0], arm_box[1]))
    ar1 = map_pt((arm_box[2], arm_box[3]))
    return {
        "master": v_metal,
        "platterEll": platter_ell,
        "armBox": arm_box,
        "layout": {
            "platterCenter": map_pt((platter_ell[0], platter_ell[1])),
            "platterRx": map_vec((platter_ell[2], 0.0))[0],
            "platterRy": map_vec((0.0, platter_ell[3]))[1],
            "armRect": (ar0[0], ar0[1], ar1[0], ar1[1]),
            "cartridge": map_pt((972.0, 344.0)),
            "stylus": map_pt((972.0, 366.0)),
            "startBtn": map_pt((462.0, 520.0)),
            "pitchLed": map_pt((1065.0, 346.0)),
            "driveBadge": map_pt((410.0, 558.0)),
        },
    }


def extract_valve_atlases():
    print("\n=== Building VALVES 3D Atlases (6 empty porcelain chassis + 10 flagship glass tubes) ===")
    chassis_metal = load_rgb(ART_DIR / "audiophile_empty_tube_sockets_deck_1798541681934.jpg")
    tubes_300b_src = load_rgb(ART_DIR / "audiophile_vacuum_tubes_studio_1798111171128.jpg")
    tubes_v2_src = load_rgb(ART_DIR / "saturation_vacuum_tubes_v2_1797603511837.jpg")
    walnut_ref = load_rgb(ART_DIR / "luxury_turntable_walnut_brass_3quarter_1798541680504.jpg")

    # 1. Build 6-theme empty 3-socket porcelain amp chassis decks (silky soft contact shadow, zero black puddle!)
    hc, wc = chassis_metal.shape[:2]
    ch_poly_mask = np.zeros((hc, wc), dtype=np.uint8)
    # Exact rounded trapezoid silhouette of the horizontal amp chassis slab
    ch_poly = np.array([
        [274, 482], [1070, 482], [1142, 628], [1138, 668],
        [206, 668], [202, 628],
    ], dtype=np.int32)
    cv2.fillConvexPoly(ch_poly_mask, ch_poly, 255)
    # Softly include the 3 raised porcelain socket collars on top edge
    for scx in (404, 672, 940):
        cv2.ellipse(ch_poly_mask, (scx, 514), (102, 42), 0, 0, 360, 255, -1)
    ch_master_rgba = white_studio_matte(chassis_metal, bg_luma_thresh=228.0, sat_thresh=20.0,
                                        shadow_gain=1.30, shadow_max=0.45, shadow_falloff_px=42.0,
                                        keep_shadow=True, seed_fg_mask=ch_poly_mask)
    ch_bbox = crop_bbox(ch_master_rgba, alpha_thresh=12, pad=8)
    ch_fg = (ch_poly_mask > 0)
    # Smooth pure-black contact shadow outside the exact slab silhouette (capped at 42% alpha!)
    ch_dist = cv2.distanceTransform((ch_poly_mask == 0).astype(np.uint8), cv2.DIST_L2, 5)
    ch_fall = np.clip(1.0 - ch_dist / 30.0, 0.0, 1.0) ** 2
    ch_luma_raw = 0.299 * chassis_metal[..., 0] + 0.587 * chassis_metal[..., 1] + 0.114 * chassis_metal[..., 2]
    ch_sh_a = np.clip((1.0 - ch_luma_raw / 244.0) * 1.65, 0.0, 0.42) * ch_fall
    ch_alpha = np.where(ch_fg, 1.0, ch_sh_a)
    ch_alpha = cv2.GaussianBlur(ch_alpha.astype(np.float32), (3, 3), 0.7)
    ch_alpha_u8 = np.clip(ch_alpha * 255.0, 0.0, 255.0).astype(np.uint8)[..., None]

    cf = chassis_metal.astype(np.float32)
    clum = 0.299 * cf[..., 0] + 0.587 * cf[..., 1] + 0.114 * cf[..., 2]
    csat = cf.max(axis=-1) - cf.min(axis=-1)
    # Detect champagne-brass collar rings vs brushed silver top vs white glazed porcelain sockets
    is_porcelain = ch_fg & (clum > 218.0) & (csat < 18.0)
    is_brass = ch_fg & (cf[..., 0] > cf[..., 2] + 9.0) & (clum < 224.0)

    def make_chassis_theme(theme: str) -> np.ndarray:
        if theme == "metal":
            return chassis_metal.copy()
        out = cf.copy()
        if theme == "ivory":
            out = np.stack([
                np.clip(cf[..., 0] * 1.05 + 10.0, 0.0, 255.0),
                np.clip(cf[..., 1] * 1.00 + 6.0, 0.0, 255.0),
                np.clip(cf[..., 2] * 0.87 - 2.0, 0.0, 255.0),
            ], axis=-1)
        elif theme == "charcoal":
            # Keep sockets, holes & gunmetal collars clearly readable!
            dark = np.stack([clum * 0.36 + 10.0, clum * 0.38 + 11.0, clum * 0.42 + 13.0], axis=-1)
            brass = np.stack([clum * 0.56 + 10.0, clum * 0.58 + 11.0, clum * 0.62 + 13.0], axis=-1)
            porc = np.stack([clum * 0.68, clum * 0.70, clum * 0.74], axis=-1)
            out = np.where(is_brass[..., None], brass, np.where(is_porcelain[..., None], porc, dark))
        elif theme == "darkMetal":
            dark = np.stack([clum * 0.21 + 6.0, clum * 0.22 + 7.0, clum * 0.27 + 9.0], axis=-1)
            brass = np.stack([clum * 0.46 + 6.0, clum * 0.49 + 8.0, clum * 0.57 + 12.0], axis=-1)
            porc = np.stack([clum * 0.48, clum * 0.50, clum * 0.56], axis=-1)
            out = np.where(is_brass[..., None], brass, np.where(is_porcelain[..., None], porc, dark))
        elif theme == "whiteMonster":
            bright = np.stack([
                np.clip(cf[..., 0] * 1.10 + 18.0, 0.0, 255.0),
                np.clip(cf[..., 1] * 1.11 + 20.0, 0.0, 255.0),
                np.clip(cf[..., 2] * 1.14 + 24.0, 0.0, 255.0),
            ], axis=-1)
            out = np.where(is_brass[..., None], np.stack([clum * 1.04, clum * 1.06, clum * 1.10], axis=-1), bright)
        elif theme == "user":
            # Smooth rich dark American walnut finish with subtle horizontal wood grain noise (zero seam artifacts!)
            rng = np.random.default_rng(42)
            noise = rng.normal(0.0, 1.0, (cf.shape[0] // 2, 24)).astype(np.float32)
            grain = cv2.resize(noise, (cf.shape[1], cf.shape[0]), interpolation=cv2.INTER_CUBIC)
            grain = cv2.GaussianBlur(grain, (61, 3), 0.0)
            g_mod = np.clip(1.0 + grain * 0.11, 0.80, 1.18)[..., None]
            walnut = np.stack([clum * 0.56, clum * 0.36, clum * 0.21], axis=-1) * g_mod
            bronze = np.stack([clum * 1.04, clum * 0.78, clum * 0.50], axis=-1)
            ivory_p = np.stack([clum * 1.01, clum * 0.96, clum * 0.88], axis=-1)
            out = np.where(is_brass[..., None], bronze, np.where(is_porcelain[..., None], ivory_p, walnut))
        return np.clip(out, 0.0, 255.0).astype(np.uint8)

    cw_t, ch_t = 640, 220
    chassis_atlas = np.zeros((ch_t * 2, cw_t * 3, 4), dtype=np.uint8)
    map_pt = None
    for idx, theme in enumerate(THEME_NAMES):
        print(f"  Chassis [{idx}] {theme}...")
        th_rgb = make_chassis_theme(theme).astype(np.float32)
        final_rgb = np.where(ch_fg[..., None], th_rgb, 0.0)
        th_rgba = np.concatenate([
            np.clip(final_rgb, 0.0, 255.0).astype(np.uint8),
            ch_alpha_u8,
        ], axis=-1)
        tile, map_pt, _ = fit_tile(th_rgba, ch_bbox, cw_t, ch_t)
        col = idx % 3
        row = idx // 3
        chassis_atlas[row * ch_t:(row + 1) * ch_t, col * cw_t:(col + 1) * cw_t] = tile

    # Save exact 640x320? Wait plan says 1920x640 (3x2 of 640x320) -> center chassis vertically inside 640x320
    # Actually 640x220 padded to 640x320 gives zero vertical clipping, OR keep exact 640x320 by centering inside ch_t=320!
    chassis_1920 = np.zeros((640, 1920, 4), dtype=np.uint8)
    pad_y = (320 - ch_t) // 2
    for row in range(2):
        for col in range(3):
            chassis_1920[row * 320 + pad_y:row * 320 + pad_y + ch_t, col * 640:(col + 1) * 640] = \
                chassis_atlas[row * ch_t:(row + 1) * ch_t, col * cw_t:(col + 1) * cw_t]
    Image.fromarray(chassis_1920, "RGBA").save(ASSETS_DIR / "valves_3d_chassis.png", optimize=True)

    # Recompute normalized socket coordinates in the 640x320 tile!
    def map_sock(pt):
        u, v = map_pt(pt)
        return (u, (pad_y + v * ch_t) / 320.0)

    sockets_uv = [map_sock((404.0, 525.0)), map_sock((672.0, 525.0)), map_sock((940.0, 525.0))]

    # 2. Extract the TWO breathtaking studio-photographed hero vacuum tubes!
    # Hero A: ST-bottle 300B center tube from audiophile_vacuum_tubes_studio_1798111171128.jpg
    # Build exact clean ST-bottle + ceramic base polygon silhouette (ZERO background metal slab!)
    crop_300b = tubes_300b_src[88:554, 540:804]  # (466, 264, 3)
    h3b, w3b = crop_300b.shape[:2]
    m3b = np.zeros((h3b, w3b), dtype=np.uint8)
    # Upper dome + ST shoulders + tapered lower neck + white ceramic base cylinder (sits cleanly inside socket!)
    st_poly = np.array([
        [132, 8], [166, 12], [194, 28], [208, 60], [216, 108], [238, 156],
        [244, 205], [235, 272], [216, 338], [206, 386], [202, 444],
        [188, 460], [132, 463], [76, 460], [62, 444], [58, 386],
        [48, 338], [29, 272], [20, 205], [26, 156], [48, 108],
        [56, 60], [70, 28], [98, 12],
    ], dtype=np.int32)
    cv2.fillConvexPoly(m3b, st_poly, 255)
    m3b_f = cv2.GaussianBlur(m3b.astype(np.float32) / 255.0, (5, 5), 1.0)
    b3 = crop_300b.astype(np.float32)
    bl3 = 0.299 * b3[..., 0] + 0.587 * b3[..., 1] + 0.114 * b3[..., 2]
    bs3 = b3.max(axis=-1) - b3.min(axis=-1)
    y3_g = np.linspace(0.0, 1.0, h3b, dtype=np.float32)[:, None]
    is_clear_glass = (y3_g < 0.80) & (bl3 > 195.0) & (bs3 < 20.0)
    alpha_mod = np.where(is_clear_glass, np.clip(0.55 + (255.0 - bl3) * 0.008, 0.48, 0.90), 1.0)
    rgba_300b = np.concatenate([
        crop_300b,
        np.clip(m3b_f * alpha_mod * 255.0, 0.0, 255.0).astype(np.uint8)[..., None],
    ], axis=-1)

    # Hero B: Straight-sided cylindrical glass tube from saturation_vacuum_tubes_v2_1797603511837.jpg
    crop_v2 = tubes_v2_src[150:540, 566:778]  # (390, 212, 3) on pure BLACK background!
    v2_f = crop_v2.astype(np.float32)
    v2_l = 0.299 * v2_f[..., 0] + 0.587 * v2_f[..., 1] + 0.114 * v2_f[..., 2]
    # Build crisp capsule silhouette around the cylindrical tube (excluding dark black backdrop)
    hv2, wv2 = crop_v2.shape[:2]
    v2_fg = (v2_l > 20.0).astype(np.uint8) * 255
    # Fill interior dark plate cavities cleanly with convex/capsule mask
    pts_v2 = []
    # Top semicircular dome centered at (wv2*0.5, 102), radius 88; straight cylinder down to y=384
    v2_mask = np.zeros((hv2, wv2), dtype=np.uint8)
    cv2.ellipse(v2_mask, (wv2 // 2, 95), (90, 88), 0, 180, 360, 255, -1)
    cv2.rectangle(v2_mask, (wv2 // 2 - 90, 95), (wv2 // 2 + 90, hv2 - 12), 255, -1)
    cv2.ellipse(v2_mask, (wv2 // 2, hv2 - 18), (94, 18), 0, 0, 360, 255, -1)
    v2_a = cv2.GaussianBlur(v2_mask.astype(np.float32) / 255.0, (5, 5), 1.0)
    rgba_v2 = np.concatenate([crop_v2, np.clip(v2_a * 255.0, 0.0, 255.0).astype(np.uint8)[..., None]], axis=-1)

    # Helper to sculpt 10 unmistakably distinct photorealistic tube architectures into 240x360 tiles
    tw, th = 240, 360
    def place_tube(rgba_src: np.ndarray, w_scale: float, h_scale: float,
                   tint=(1.0, 1.0, 1.0), base_dark: float = 0.0, base_band_rgb=None,
                   mesh_cage: bool = False, smoked_shield: bool = False, warm_boost: float = 1.0):
        bx0, by0, bx1, by1 = crop_bbox(rgba_src, 24, 2)
        crop = rgba_src[by0:by1, bx0:bx1].astype(np.float32)
        ch, cw = crop.shape[:2]
        # Scale proportionally keeping bottom socket seat flush at y = th - 14
        max_h = (th - 28) * h_scale
        max_w = (tw - 20) * w_scale
        nh = int(round(max_h))
        nw = max(40, int(round(cw * (nh / ch) * (w_scale / max(h_scale, 0.5)))))
        if nw > tw - 14:
            nw = tw - 14
        resized = np.asarray(Image.fromarray(np.clip(crop, 0, 255).astype(np.uint8), "RGBA")
                             .resize((nw, nh), Image.Resampling.LANCZOS)).astype(np.float32)
        c = resized[..., :3]
        a = resized[..., 3]
        lum = 0.299 * c[..., 0] + 0.587 * c[..., 1] + 0.114 * c[..., 2]
        yy = np.linspace(0.0, 1.0, nh, dtype=np.float32)[:, None]
        xx = np.linspace(-1.0, 1.0, nw, dtype=np.float32)[None, :]

        # Tint glass & warm heater
        c[..., 0] *= tint[0]
        c[..., 1] *= tint[1]
        c[..., 2] *= tint[2]
        is_warm = (c[..., 0] > c[..., 2] + 22.0) & (lum > 70.0)
        if warm_boost != 1.0:
            c = np.where(is_warm[..., None], np.clip(c * warm_boost, 0.0, 255.0), c)

        # Optional finely perforated silver metallic mesh screen cage (EF86 audio pentode!)
        if mesh_cage:
            grid_y = np.abs(np.sin(yy * nh * 1.45)) > 0.72
            grid_x = np.abs(np.sin(xx * nw * 0.95)) > 0.72
            cage_zone = (yy > 0.30) & (yy < 0.72) & (np.abs(xx) < 0.70) & (a > 120.0)
            mesh_mask = (cage_zone & (grid_y | grid_x)).astype(np.float32)
            mesh_f = cv2.GaussianBlur(mesh_mask, (3, 3), 0.5)[..., None] * 0.34
            c = c * (1.0 - mesh_f) + np.array([172.0, 180.0, 192.0])[None, None, :] * mesh_f

        # Optional vintage matte dark-gunmetal metal shield (6SJ7 octal pentode!)
        if smoked_shield:
            shield_zone = (yy > 0.14) & (yy < 0.84) & (a > 120.0)
            spec = 24.0 + 54.0 * np.exp(-((xx + 0.28) / 0.28) ** 2) + 20.0 * np.exp(-((xx - 0.52) / 0.24) ** 2)
            metal_c = np.stack([spec * 0.94, spec * 0.99, spec * 1.08], axis=-1)
            band = (yy > 0.78) & (yy < 0.84)
            metal_c = np.where(band[..., None], metal_c * 1.65 + 26.0, metal_c)
            # Soft circular warm aperture glow near top (no square box!)
            ap_dist = np.sqrt(((xx) / 0.16) ** 2 + ((yy - 0.20) / 0.05) ** 2)
            ap_glow = np.clip(1.0 - ap_dist, 0.0, 1.0)
            sm_f = (shield_zone.astype(np.float32) * (1.0 - ap_glow * 0.88))[..., None]
            c = metal_c * sm_f * 0.92 + c * (1.0 - sm_f * 0.92)

        # Optional dark bakelite octal base collar (strictly masked to tube alpha — zero overflow!)
        if base_dark > 0.0:
            base_zone = (yy > 0.84) & (a > 120.0)
            bakelite = np.stack([lum * (1.0 - base_dark), lum * (1.0 - base_dark) * 0.97, lum * (1.0 - base_dark) * 0.95], axis=-1)
            c = np.where(base_zone[..., None], bakelite * 0.75 + 16.0, c)
            if base_band_rgb is not None:
                bz = (yy > 0.84) & (yy < 0.875) & (a > 120.0)
                sheen = 0.65 + 0.55 * np.exp(-((xx + 0.25) / 0.42) ** 2)
                bc = np.array(base_band_rgb, dtype=np.float32)[None, None, :] * sheen[..., None]
                c = np.where(bz[..., None], bc, c)

        out_tile = np.zeros((th, tw, 4), dtype=np.uint8)
        ox = (tw - nw) // 2
        oy = (th - 14) - nh
        out_tile[oy:oy + nh, ox:ox + nw, :3] = np.clip(c, 0.0, 255.0).astype(np.uint8)
        out_tile[oy:oy + nh, ox:ox + nw, 3] = np.clip(a, 0.0, 255.0).astype(np.uint8)
        heat_uv = ((ox + nw * 0.5) / tw, (oy + nh * 0.56) / th)
        return out_tile, heat_uv

    specs = [
        ("12AX7", rgba_v2,   0.72, 0.68, (1.00, 0.98, 0.95), 0.0,  None,            False, False, 1.05),
        ("ECC82", rgba_v2,   0.70, 0.65, (0.94, 0.97, 1.03), 0.0,  None,            False, False, 0.88),
        ("EL34",  rgba_v2,   0.82, 0.96, (1.04, 0.96, 0.90), 0.75, (205, 210, 218), False, False, 1.18),
        ("6L6",   rgba_v2,   0.92, 0.92, (1.02, 0.94, 0.88), 0.80, (190, 194, 200), False, False, 1.10),
        ("300B",  rgba_300b, 1.00, 1.00, (1.00, 1.00, 1.00), 0.0,  None,            False, False, 1.00),
        ("KT88",  rgba_300b, 1.06, 0.98, (0.94, 0.95, 1.02), 0.82, (218, 182, 112), False, False, 1.25),
        ("EF86",  rgba_v2,   0.68, 0.62, (0.94, 0.98, 1.04), 0.0,  None,            True,  False, 0.82),
        ("6SJ7",  rgba_v2,   0.78, 0.72, (0.95, 0.97, 1.00), 0.82, (195, 200, 208), False, True,  1.00),
        ("6SN7",  rgba_v2,   0.88, 0.82, (1.00, 0.97, 0.92), 0.78, (185, 188, 194), False, False, 1.04),
        ("2A3",   rgba_300b, 1.04, 0.90, (1.06, 0.98, 0.88), 0.68, (198, 165, 108), False, False, 1.28),
    ]

    valves_atlas = np.zeros((th * 2, tw * 5, 4), dtype=np.uint8)
    valve_meta = []
    for idx, (name, src, ws, hs, tint, bd, bband, mc, ss, wb) in enumerate(specs):
        tile, huv = place_tube(src, ws, hs, tint, bd, bband, mc, ss, wb)
        col = idx % 5
        row = idx // 5
        valves_atlas[row * th:(row + 1) * th, col * tw:(col + 1) * tw] = tile
        valve_meta.append({"name": name, "relScale": round(hs, 4), "heaterUv": [round(huv[0], 4), round(huv[1], 4)]})

    Image.fromarray(valves_atlas, "RGBA").save(ASSETS_DIR / "valves_3d_models.png", optimize=True)
    return {"chassis": chassis_metal, "sockets": sockets_uv, "valves": valve_meta}


def write_header(tape_lay, vinyl_lay, valve_info):
    def pt(p):
        return f"{{ {p[0]:.6f}f, {p[1]:.6f}f }}"

    lines = [
        "// Generated by Assets/models/build_photoreal_3d_atlases.py. Do not edit by hand.",
        "#pragma once",
        "",
        "#include <array>",
        "",
        "namespace j37::hw3d",
        "{",
        "struct Pt2 { float x; float y; };",
        "struct RectNorm { float u0; float v0; float u1; float v1; };",
        "",
        "inline constexpr int kTapeTileW = 768;",
        "inline constexpr int kTapeTileH = 384;",
        f"inline constexpr Pt2 kTapeLeftReel = {pt(tape_lay['leftReel'])};",
        f"inline constexpr Pt2 kTapeRightReel = {pt(tape_lay['rightReel'])};",
        f"inline constexpr float kTapeReelRx = {tape_lay['reelRx']:.6f}f;",
        f"inline constexpr float kTapeReelRy = {tape_lay['reelRy']:.6f}f;",
        f"inline constexpr Pt2 kTapeHeadCenter = {pt(tape_lay['headCenter'])};",
        f"inline constexpr Pt2 kTapeLedPoint = {pt(tape_lay['ledPoint'])};",
        "inline constexpr std::array<Pt2, 11> kTapePath = {{",
        "    " + ", ".join(pt(p) for p in tape_lay["tapePath"][:4]) + ",",
        "    " + ", ".join(pt(p) for p in tape_lay["tapePath"][4:8]) + ",",
        "    " + ", ".join(pt(p) for p in tape_lay["tapePath"][8:]) + ",",
        "}};",
        "",
        "inline constexpr int kVinylTileW = 720;",
        "inline constexpr int kVinylTileH = 420;",
        "inline constexpr int kVinylDiscSize = 320;",
        "inline constexpr int kVinylDiscCount = 7;",
        f"inline constexpr Pt2 kVinylPlatterCenter = {pt(vinyl_lay['platterCenter'])};",
        f"inline constexpr float kVinylPlatterRx = {vinyl_lay['platterRx']:.6f}f;",
        f"inline constexpr float kVinylPlatterRy = {vinyl_lay['platterRy']:.6f}f;",
        f"inline constexpr RectNorm kVinylArmRect = {{ {vinyl_lay['armRect'][0]:.6f}f, {vinyl_lay['armRect'][1]:.6f}f, {vinyl_lay['armRect'][2]:.6f}f, {vinyl_lay['armRect'][3]:.6f}f }};",
        f"inline constexpr Pt2 kVinylCartridge = {pt(vinyl_lay['cartridge'])};",
        f"inline constexpr Pt2 kVinylStylus = {pt(vinyl_lay['stylus'])};",
        f"inline constexpr Pt2 kVinylStartBtn = {pt(vinyl_lay['startBtn'])};",
        f"inline constexpr Pt2 kVinylPitchLed = {pt(vinyl_lay['pitchLed'])};",
        f"inline constexpr Pt2 kVinylDriveBadge = {pt(vinyl_lay['driveBadge'])};",
        "",
        "inline constexpr int kValveChassisTileW = 640;",
        "inline constexpr int kValveChassisTileH = 320;",
        "inline constexpr std::array<Pt2, 3> kValveSockets = {{ "
        + ", ".join(pt(p) for p in valve_info["sockets"]) + " }};",
        "",
        "struct ValveModelLayout",
        "{",
        "    const char* name;",
        "    float relScale;",
        "    Pt2 heaterUv;",
        "};",
        "",
        "inline constexpr int kValveTileW = 240;",
        "inline constexpr int kValveTileH = 360;",
        "inline constexpr int kValveCols = 5;",
        "inline constexpr int kValveCount = 10;",
        "inline constexpr std::array<ValveModelLayout, 10> kValveModels = {{",
    ]
    for vm in valve_info["valves"]:
        lines.append(f'    {{ "{vm["name"]}", {vm["relScale"]:.4f}f, {pt(vm["heaterUv"])} }},')
    lines += [
        "}};",
        "",
        "} // namespace j37::hw3d",
        "",
    ]
    (REPO_ROOT / "Source" / "GUI" / "Hardware3DLayout.h").write_text("\n".join(lines), encoding="utf-8")
    print("Wrote Source/GUI/Hardware3DLayout.h")


def save_debug_overlay(tape_res, vinyl_res, valve_res):
    # Visualize detected ellipses, arm box, and sockets side by side
    def draw_t(img, ell_l, ell_r):
        o = img.copy()
        cv2.ellipse(o, (int(ell_l[0]), int(ell_l[1])), (int(ell_l[2]), int(ell_l[3])), 0, 0, 360, (0, 255, 0), 3)
        cv2.ellipse(o, (int(ell_r[0]), int(ell_r[1])), (int(ell_r[2]), int(ell_r[3])), 0, 0, 360, (0, 255, 0), 3)
        return cv2.resize(o, (640, 360))

    def draw_v(img, ell, ab):
        o = img.copy()
        cv2.ellipse(o, (int(ell[0]), int(ell[1])), (int(ell[2]), int(ell[3])), 0, 0, 360, (0, 255, 0), 3)
        cv2.rectangle(o, (ab[0], ab[1]), (ab[2], ab[3]), (255, 0, 120), 3)
        return cv2.resize(o, (640, 360))

    t_dbg = draw_t(tape_res["master"], tape_res["leftEll"], tape_res["rightEll"])
    v_dbg = draw_v(vinyl_res["master"], vinyl_res["platterEll"], vinyl_res["armBox"])
    sheet = np.concatenate([t_dbg, v_dbg], axis=1)
    Image.fromarray(sheet).save(DEBUG_DIR / "debug_overlay_check.png")


def main():
    tape_res = extract_tape_atlases()
    vinyl_res = extract_vinyl_atlases()
    valve_res = extract_valve_atlases()
    write_header(tape_res["layout"], vinyl_res["layout"], valve_res)
    save_debug_overlay(tape_res, vinyl_res, valve_res)

    print("\nGenerated flagship photorealistic atlases:")
    total = 0
    for name in ("tape_3d_themes.png", "tape_3d_parts.png", "vinyl_3d_themes.png",
                 "vinyl_3d_discs.png", "vinyl_3d_parts.png", "valves_3d_chassis.png", "valves_3d_models.png"):
        p = ASSETS_DIR / name
        im = Image.open(p)
        sz = p.stat().st_size
        total += sz
        print(f"  {name:26s} {im.size[0]:4d}x{im.size[1]:<4d} {im.mode:4s} {sz / 1024.0:7.1f} KB")
    print(f"  TOTAL: {total / (1024.0 * 1024.0):.2f} MB")


if __name__ == "__main__":
    main()
