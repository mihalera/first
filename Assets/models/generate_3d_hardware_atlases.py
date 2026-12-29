#!/usr/bin/env python3
"""Generate photorealistic layered 3D hardware RGBA atlases for MiBoX from
the repository's genuine Blender Cycles renders in Assets/models/.

Outputs (written to Assets/):
  - tape_3d_themes.png   (1680x784, 3x2 grid of 560x392 in ThemeChoice order)
  - tape_3d_parts.png    (512x256,  2 tiles of 256x256: reel flange + neutral oxide pack)
  - vinyl_3d_themes.png  (1680x784, 3x2 grid of 560x392 in ThemeChoice order)
  - vinyl_3d_parts.png   (1280x512, 512x512 grooved disc + 3x2 grid of 256x256 tonearm cutouts)
  - valves_3d_models.png (1260x520, 7x2 grid of 180x260 transparent glass tube renders)

Also prints exact normalized projection coordinates for Source/GUI/Hardware3DLayout.h.

Usage: py Assets/models/generate_3d_hardware_atlases.py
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

THEME_NAMES = ["ivory", "charcoal", "metal", "darkMetal", "whiteMonster", "user"]


class OrthoCam:
    """Exact Blender orthographic camera using to_track_quat('-Z', 'Y')."""

    def __init__(self, loc, target, ortho_scale: float, width: int, height: int):
        self.loc = np.asarray(loc, dtype=np.float64)
        self.target = np.asarray(target, dtype=np.float64)
        self.ortho_scale = float(ortho_scale)
        self.w = int(width)
        self.h = int(height)
        fwd = self.target - self.loc
        fwd /= np.linalg.norm(fwd)
        world_up = np.array([0.0, 0.0, 1.0], dtype=np.float64)
        right = np.cross(fwd, world_up)
        right /= np.linalg.norm(right)
        up = np.cross(right, fwd)
        self.fwd = fwd
        self.right = right
        self.up = up
        self.ppm = max(self.w, self.h) / self.ortho_scale

    def project(self, pts) -> np.ndarray:
        p = np.asarray(pts, dtype=np.float64)
        d = p - self.loc
        u = self.w * 0.5 + d @ self.right * self.ppm
        v = self.h * 0.5 - d @ self.up * self.ppm
        return np.stack([u, v], axis=-1)

    def plane_basis(self):
        """2D image vectors (ex, ey) corresponding to +1 m in world X and Y."""
        ex = self.ppm * np.array([self.right[0], -self.up[0]], dtype=np.float64)
        ey = self.ppm * np.array([self.right[1], -self.up[1]], dtype=np.float64)
        return ex, ey


def box_corners(center, size):
    cx, cy, cz = center
    sx, sy, sz = size[0] * 0.5, size[1] * 0.5, size[2] * 0.5
    return np.array([
        [cx + dx, cy + dy, cz + dz]
        for dx in (-sx, sx)
        for dy in (-sy, sy)
        for dz in (-sz, sz)
    ], dtype=np.float64)


def cyl_points(center, radius, depth, n=64):
    cx, cy, cz = center
    ang = np.linspace(0.0, 2.0 * math.pi, n, endpoint=False)
    pts = []
    for dz in (-depth * 0.5, depth * 0.5):
        xs = cx + radius * np.cos(ang)
        ys = cy + radius * np.sin(ang)
        zs = np.full_like(xs, cz + dz)
        pts.append(np.stack([xs, ys, zs], axis=-1))
    return np.concatenate(pts, axis=0)


def fill_hull(mask: np.ndarray, cam: OrthoCam, pts_3d: np.ndarray, val: int = 255):
    uv = cam.project(pts_3d).astype(np.float32)
    hull = cv2.convexHull(uv).astype(np.int32)
    cv2.fillConvexPoly(mask, hull, val)


def fit_quadratic_background(rgb: np.ndarray, bg_mask: np.ndarray) -> np.ndarray:
    """Fit a smooth 2D quadratic polynomial surface to the studio floor pixels."""
    h, w, _ = rgb.shape
    step = 4
    ys, xs = np.mgrid[0:h:step, 0:w:step]
    m = bg_mask[0:h:step, 0:w:step]
    if np.count_nonzero(m) < 50:
        # Fallback to border pixels
        m = np.zeros_like(m, dtype=bool)
        m[:4, :] = True
        m[-4:, :] = True
        m[:, :4] = True
        m[:, -4:] = True
    xn = (xs[m].astype(np.float64) / max(1, w - 1)) * 2.0 - 1.0
    yn = (ys[m].astype(np.float64) / max(1, h - 1)) * 2.0 - 1.0
    A = np.stack([np.ones_like(xn), xn, yn, xn * xn, xn * yn, yn * yn], axis=-1)
    samples = rgb[0:h:step, 0:w:step][m].astype(np.float64)
    coef, _, _, _ = np.linalg.lstsq(A, samples, rcond=None)

    xg = (np.arange(w, dtype=np.float64) / max(1, w - 1)) * 2.0 - 1.0
    yg = (np.arange(h, dtype=np.float64) / max(1, h - 1)) * 2.0 - 1.0
    XX, YY = np.meshgrid(xg, yg)
    B = (
        coef[0]
        + coef[1] * XX[..., None]
        + coef[2] * YY[..., None]
        + coef[3] * (XX * XX)[..., None]
        + coef[4] * (XX * YY)[..., None]
        + coef[5] * (YY * YY)[..., None]
    )
    return np.clip(B, 0.0, 255.0).astype(np.float32)


def extract_fg_and_shadow(
    rgb: np.ndarray,
    geom_mask: np.ndarray,
    edge_band: int = 8,
    shadow_gain: float = 1.50,
    shadow_max: float = 0.62,
    shadow_falloff_px: float = 68.0,
) -> np.ndarray:
    """Return RGBA with crisp edge-snapped foreground and pure-black Cycles shadow alpha."""
    h, w, _ = rgb.shape
    rf = rgb.astype(np.float32)

    # Pure floor pixels well outside the projected 3D hull
    dil_bg = cv2.dilate(geom_mask, cv2.getStructuringElement(cv2.MORPH_ELLIPSE, (141, 141)))
    bg_fit_mask = dil_bg == 0
    bg = fit_quadratic_background(rf, bg_fit_mask)

    # Color difference vs fitted floor (used only in a narrow band around geometric hull)
    diff = np.linalg.norm(rf - bg, axis=-1)
    luma_img = 0.299 * rf[..., 0] + 0.587 * rf[..., 1] + 0.114 * rf[..., 2]
    luma_bg = np.maximum(0.299 * bg[..., 0] + 0.587 * bg[..., 1] + 0.114 * bg[..., 2], 1.0)
    dark_ratio = np.clip(1.0 - luma_img / luma_bg, 0.0, 1.0)

    # Edge-refine geometric mask using GrabCut initialized strictly from geometry
    gc_mask = np.full((h, w), cv2.GC_PR_BGD, dtype=np.uint8)
    k_er = cv2.getStructuringElement(cv2.MORPH_ELLIPSE, (edge_band * 2 + 1, edge_band * 2 + 1))
    k_di = cv2.getStructuringElement(cv2.MORPH_ELLIPSE, (edge_band * 2 + 5, edge_band * 2 + 5))
    inner = cv2.erode(geom_mask, k_er)
    outer = cv2.dilate(geom_mask, k_di)
    gc_mask[outer == 0] = cv2.GC_BGD
    gc_mask[inner > 0] = cv2.GC_FGD
    gc_mask[(geom_mask > 0) & (inner == 0)] = cv2.GC_PR_FGD

    # Drop empty sharp-corner pixels outside rounded bevels that match the fitted studio floor
    er_core = cv2.erode(geom_mask, cv2.getStructuringElement(cv2.MORPH_ELLIPSE, (33, 33)))
    corner_band = (geom_mask > 0) & (er_core == 0)
    is_floor_px = corner_band & (diff < 22.0) & (np.abs(luma_img - luma_bg) < 16.0)
    geom_refined = np.where(is_floor_px, 0, geom_mask).astype(np.uint8)
    geom_refined = cv2.morphologyEx(geom_refined, cv2.MORPH_OPEN, cv2.getStructuringElement(cv2.MORPH_ELLIPSE, (5, 5)))
    geom_refined = cv2.morphologyEx(geom_refined, cv2.MORPH_CLOSE, cv2.getStructuringElement(cv2.MORPH_ELLIPSE, (7, 7)))

    fg = geom_refined.astype(np.float32) / 255.0
    # Slight smooth anti-aliasing on exact geometric bevel edge
    fg = cv2.GaussianBlur(fg, (3, 3), 0.75)

    # Keep pixels slightly outside geom_refined only if they strongly differ from floor (e.g. bright highlight)
    band = (outer > 0) & (geom_refined == 0)
    extra_fg = np.clip((diff - 26.0) / 30.0, 0.0, 1.0) * (luma_img > luma_bg * 0.90)
    fg = np.where(band, np.maximum(fg, extra_fg * 0.85), fg)

    # Compute pure-black ambient occlusion cast shadow outside foreground
    dist_out = cv2.distanceTransform((geom_refined == 0).astype(np.uint8), cv2.DIST_L2, 5)
    falloff = np.clip(1.0 - dist_out / shadow_falloff_px, 0.0, 1.0)
    falloff = falloff * falloff * (3.0 - 2.0 * falloff)  # smoothstep
    shadow_a = np.clip(dark_ratio * shadow_gain, 0.0, shadow_max) * falloff
    # Suppress faint residual shadow far from contact or in bright areas
    shadow_a = np.where(dark_ratio < 0.035, 0.0, shadow_a)
    shadow_a = cv2.GaussianBlur(shadow_a.astype(np.float32), (5, 5), 1.1)

    # Composite foreground over pure-black Cycles shadow (straight alpha RGBA)
    out_a = np.clip(fg + shadow_a * (1.0 - fg), 0.0, 1.0)
    out_rgb = np.zeros_like(rf)
    nonzero = out_a > 1e-4
    # Foreground pixels keep original RGB; shadow pixels are pure black (0,0,0)
    w_fg = np.where(nonzero, fg / np.maximum(out_a, 1e-4), 0.0)[..., None]
    out_rgb = rf * w_fg
    out = np.concatenate([
        np.clip(out_rgb, 0.0, 255.0).astype(np.uint8),
        np.clip(out_a * 255.0, 0.0, 255.0).astype(np.uint8)[..., None],
    ], axis=-1)
    return out


def crop_to_alpha_bbox(rgba: np.ndarray, alpha_thresh: int = 8, pad: int = 10):
    ys, xs = np.where(rgba[..., 3] > alpha_thresh)
    h, w = rgba.shape[:2]
    x0 = max(0, int(xs.min()) - pad)
    x1 = min(w, int(xs.max()) + pad + 1)
    y0 = max(0, int(ys.min()) - pad)
    y1 = min(h, int(ys.max()) + pad + 1)
    return x0, y0, x1, y1


def fit_tile(rgba: np.ndarray, bbox, tile_w: int, tile_h: int):
    """Crop rgba to bbox, center-fit preserving aspect inside (tile_w, tile_h).
    Returns (tile_rgba, transform_fn) where transform_fn maps source (u,v) -> normalized tile (nu, nv).
    """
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
        return (
            (ox + (pt[0] - x0) * scale) / tile_w,
            (oy + (pt[1] - y0) * scale) / tile_h,
        )

    def map_vec(vec):
        return (
            vec[0] * scale / tile_w,
            vec[1] * scale / tile_h,
        )

    return canvas, map_pt, map_vec


def rounded_box_pts(center, size, r_bevel: float = 0.012, n_arc: int = 8):
    cx, cy, cz = center
    hx, hy, hz = size[0] * 0.5, size[1] * 0.5, size[2] * 0.5
    rb = min(r_bevel, hx * 0.4, hy * 0.4)
    pts = []
    for sx, sy, a0 in (
        (hx - rb, hy - rb, 0.0),
        (-hx + rb, hy - rb, math.pi * 0.5),
        (-hx + rb, -hy + rb, math.pi),
        (hx - rb, -hy + rb, math.pi * 1.5),
    ):
        for i in range(n_arc + 1):
            a = a0 + (math.pi * 0.5) * (i / n_arc)
            px = cx + sx + rb * math.cos(a)
            py = cy + sy + rb * math.sin(a)
            pts.append((px, py, cz - hz))
            pts.append((px, py, cz + hz))
    return np.asarray(pts, dtype=np.float64)


def build_tape_hull_mask(cam: OrthoCam) -> np.ndarray:
    mask = np.zeros((cam.h, cam.w), dtype=np.uint8)
    fill_hull(mask, cam, rounded_box_pts((0.0, 0.0, 0.033), (0.460, 0.430, 0.052), 0.015))
    fill_hull(mask, cam, rounded_box_pts((0.0, 0.0, 0.061), (0.456, 0.426, 0.012), 0.011))
    for x in (-0.18, 0.18):
        for y in (-0.17, 0.17):
            fill_hull(mask, cam, cyl_points((x, y, 0.008), 0.019, 0.016, 48))
    for x in (-0.115, 0.115):
        fill_hull(mask, cam, cyl_points((x, 0.075, 0.090), 0.096, 0.005, 96))
        fill_hull(mask, cam, cyl_points((x, 0.075, 0.094), 0.014, 0.008, 32))
    return mask


def warp_circle_to_square(rgb: np.ndarray, cam: OrthoCam, center_3d, radius_m: float, size: int = 512):
    """Unwarp horizontal world circle centered at center_3d with radius radius_m into a top-down square."""
    c_img = cam.project(center_3d)
    ex, ey = cam.plane_basis()
    half = size * 0.5
    # Forward map: normalized disc (dx, dy) in [-1, 1] -> source image (u, v)
    # Using radius_m * 1.04 margin so flange edge is cleanly inside
    rm = radius_m * 1.04
    gx = (np.arange(size, dtype=np.float32) - half + 0.5) / half * rm
    gy = -(np.arange(size, dtype=np.float32) - half + 0.5) / half * rm  # +Y up in top-down
    DX, DY = np.meshgrid(gx, gy)
    map_u = (c_img[0] + DX * ex[0] + DY * ey[0]).astype(np.float32)
    map_v = (c_img[1] + DX * ex[1] + DY * ey[1]).astype(np.float32)
    rectified = cv2.remap(rgb, map_u, map_v, cv2.INTER_LANCZOS4, borderMode=cv2.BORDER_REFLECT)
    return rectified, rm, c_img, ex, ey


def warp_square_to_image(
    dst_rgb: np.ndarray,
    patch_rgb: np.ndarray,
    patch_alpha: np.ndarray,
    cam: OrthoCam,
    center_3d,
    rm: float,
):
    """Composite a top-down square patch back onto dst_rgb via inverse affine warp."""
    h, w = dst_rgb.shape[:2]
    size = patch_rgb.shape[0]
    half = size * 0.5
    c_img = cam.project(center_3d)
    ex, ey = cam.plane_basis()
    M = np.array([[ex[0], ey[0]], [ex[1], ey[1]]], dtype=np.float64)
    Minv = np.linalg.inv(M)

    # Bounding box in image space
    corners = np.array([[-rm, -rm], [rm, -rm], [rm, rm], [-rm, rm]], dtype=np.float64)
    uv = c_img[None, :] + corners @ M.T
    x0 = max(0, int(np.floor(uv[:, 0].min())) - 2)
    x1 = min(w, int(np.ceil(uv[:, 0].max())) + 3)
    y0 = max(0, int(np.floor(uv[:, 1].min())) - 2)
    y1 = min(h, int(np.ceil(uv[:, 1].max())) + 3)

    uu, vv = np.meshgrid(
        np.arange(x0, x1, dtype=np.float64) - c_img[0],
        np.arange(y0, y1, dtype=np.float64) - c_img[1],
    )
    wx = Minv[0, 0] * uu + Minv[0, 1] * vv
    wy = Minv[1, 0] * uu + Minv[1, 1] * vv
    sx = (wx / rm * half + half - 0.5).astype(np.float32)
    sy = (-wy / rm * half + half - 0.5).astype(np.float32)
    in_bounds = (sx >= 0) & (sx <= size - 1) & (sy >= 0) & (sy <= size - 1)

    p_rgb = cv2.remap(patch_rgb, sx, sy, cv2.INTER_LINEAR, borderMode=cv2.BORDER_CONSTANT)
    p_a = cv2.remap(patch_alpha, sx, sy, cv2.INTER_LINEAR, borderMode=cv2.BORDER_CONSTANT)
    p_a = np.where(in_bounds, p_a, 0.0)[..., None]
    roi = dst_rgb[y0:y1, x0:x1].astype(np.float32)
    dst_rgb[y0:y1, x0:x1] = np.clip(p_rgb * p_a + roi * (1.0 - p_a), 0.0, 255.0).astype(np.uint8)


def extract_tape_assets():
    print("Building Tape 3D atlases...")
    src_path = MODELS_DIR / "Tape" / "tape-preview.png"
    rgb = np.asarray(Image.open(src_path).convert("RGB"))
    h, w = rgb.shape[:2]
    cam = OrthoCam((0.38, -0.57, 0.72), (0.0, 0.0, 0.04), 0.74, w, h)

    # 1. Extract top-down Cycles 6-spoke reel flange & clean neutral tape pack from left reel
    reel_size = 512
    # Flange sits at z = 0.090, outer radius = 0.096 m
    flange_sq, rm, _, _, _ = warp_circle_to_square(rgb, cam, (-0.115, 0.075, 0.090), 0.096, reel_size)
    gy, gx = np.mgrid[0:reel_size, 0:reel_size]
    nx = (gx - reel_size * 0.5 + 0.5) / (reel_size * 0.5) * rm
    ny = -(gy - reel_size * 0.5 + 0.5) / (reel_size * 0.5) * rm
    rr = np.sqrt(nx * nx + ny * ny)
    ang = np.arctan2(ny, nx)

    # Exact 6-spoke brushed aluminium reel geometry from create_tape.py
    outer_ring = (rr >= 0.0896) & (rr <= 0.0964)
    hub_ring = (rr >= 0.0115) & (rr <= 0.0305)
    spokes = np.zeros_like(outer_ring)
    for k in range(6):
        a0 = k * math.pi / 3.0
        ca, sa = math.cos(a0), math.sin(a0)
        u_par = nx * ca + ny * sa
        v_perp = -nx * sa + ny * ca
        spokes |= (u_par >= 0.0255) & (u_par <= 0.0925) & (np.abs(v_perp) <= 0.0074)
    center_cap = rr <= 0.0145

    flange_geom = (outer_ring | hub_ring | spokes | center_cap).astype(np.float32)
    # Tighten with color neutrality check so zero orange oxide bleeds onto spoke edges
    fc = flange_sq.astype(np.float32)
    sat = (fc.max(axis=-1) - fc.min(axis=-1)) / np.maximum(fc.max(axis=-1), 1.0)
    luma = 0.299 * fc[..., 0] + 0.587 * fc[..., 1] + 0.114 * fc[..., 2]
    # Keep neutral metallic aluminium + dark lock center, suppress high-sat brown oxide
    oxide_like = (sat > 0.24) & (fc[..., 0] > fc[..., 2] * 1.32) & (rr > 0.028) & (rr < 0.091)
    flange_a = flange_geom * np.where(oxide_like, 0.0, 1.0)
    # Slight smooth AA
    flange_a = cv2.GaussianBlur(flange_a, (3, 3), 0.75)

    # Clean spoke-edge color slightly so brushed aluminum is crisp without orange fringe
    flange_clean_rgb = fc.copy()
    # Slight desaturation of orange bounce inside hub/spokes keeps Cycles silver authentic
    gray = luma[..., None]
    is_alu = (flange_a > 0.05) & (sat > 0.06) & (rr > 0.014)
    flange_clean_rgb = np.where(is_alu[..., None], fc * 0.45 + gray * 0.55, fc)
    # Subtle bevel rim contrast enhancement
    flange_clean_rgb = np.clip((flange_clean_rgb - 128.0) * 1.05 + 132.0, 0.0, 255.0)

    reel_rgba = np.concatenate([
        flange_clean_rgb.astype(np.uint8),
        np.clip(flange_a * 255.0, 0.0, 255.0).astype(np.uint8)[..., None],
    ], axis=-1)
    reel_256 = np.asarray(Image.fromarray(reel_rgba, "RGBA").resize((256, 256), Image.Resampling.LANCZOS))

    # 2. Extract clean spokeless wound tape pack (neutral luminance for authentic per-stock tinting!)
    pack_sq, rm_p, _, _, _ = warp_circle_to_square(rgb, cam, (-0.115, 0.075, 0.086), 0.096, reel_size)
    # Build angularly averaged open-window mask (pixels strictly NOT on any spoke or flange)
    open_win = (rr >= 0.032) & (rr <= 0.0875)
    for k in range(6):
        a0 = k * math.pi / 3.0
        ca, sa = math.cos(a0), math.sin(a0)
        u_par = nx * ca + ny * sa
        v_perp = -nx * sa + ny * ca
        open_win &= ~((u_par >= 0.020) & (u_par <= 0.096) & (np.abs(v_perp) <= 0.0115))

    # Collect RGB from 12 rotated copies so spokes vanish across outer windows
    rotated_stack = []
    rotated_valid = []
    c_mid = (reel_size * 0.5, reel_size * 0.5)
    for deg in (0, 30, 60, 90, 120, 150, 180, 210, 240, 270, 300, 330):
        M = cv2.getRotationMatrix2D(c_mid, deg, 1.0)
        ri = cv2.warpAffine(pack_sq, M, (reel_size, reel_size), flags=cv2.INTER_LINEAR)
        rmsk = cv2.warpAffine(open_win.astype(np.float32), M, (reel_size, reel_size), flags=cv2.INTER_NEAREST)
        rotated_stack.append(ri.astype(np.float32))
        rotated_valid.append(rmsk > 0.5)
    stack_arr = np.stack(rotated_stack, axis=0)
    valid_arr = np.stack(rotated_valid, axis=0)
    w_sum = valid_arr.astype(np.float32).sum(axis=0)
    pack_rgb = (stack_arr * valid_arr[..., None]).sum(axis=0) / np.maximum(w_sum[..., None], 1.0)

    # Also build silky neutral-luminance pack for tape_3d_parts.png (zero star hole in center!)
    p_luma = 0.299 * pack_rgb[..., 0] + 0.587 * pack_rgb[..., 1] + 0.114 * pack_rgb[..., 2]
    # Compute robust radial luminance profile from open-window pixels (r in 0.036..0.084)
    has_val = (w_sum >= 1.0) & (rr >= 0.036) & (rr <= 0.085)
    med_luma = float(np.median(p_luma[has_val])) if np.any(has_val) else 128.0
    # Smooth 1D radial fallback value for inner radii where spokes overlap in all rotations
    rad_valid = np.clip((rr - 0.036) / (0.084 - 0.036), 0.0, 1.0)
    base_fill_luma = med_luma * (0.88 + 0.14 * rad_valid)
    raw_luma = np.where(has_val, p_luma, base_fill_luma)
    # Gently blend near the inner boundary (0.036..0.048) so transition is completely invisible
    inner_blend = np.clip((rr - 0.036) / 0.014, 0.0, 1.0)
    smooth_luma = raw_luma * inner_blend + base_fill_luma * (1.0 - inner_blend)
    norm_luma = np.clip(smooth_luma / max(med_luma, 1.0) * 208.0, 0.0, 255.0)
    # Fine concentric wound-tape ridges + subtle depth shading
    rings = 0.93 + 0.07 * np.sin(rr * 2600.0)
    shade = np.clip(0.84 + 0.20 * (rr - 0.020) / 0.068, 0.80, 1.04)
    # Soft outer rim darkening (replaces harsh black line)
    rim_shade = np.clip(1.0 - np.clip((rr - 0.083) / 0.0055, 0.0, 1.0) * 0.28, 0.72, 1.0)
    pl = np.clip(norm_luma * rings * shade * rim_shade, 0.0, 255.0).astype(np.uint8)
    pack_alpha = np.clip((0.0885 - rr) / 0.0018, 0.0, 1.0) * np.clip((rr - 0.0195) / 0.0018, 0.0, 1.0)
    pack_rgba = np.stack([pl, pl, pl, np.clip(pack_alpha * 255.0, 0.0, 255.0).astype(np.uint8)], axis=-1)
    pack_256 = np.asarray(Image.fromarray(pack_rgba, "RGBA").resize((256, 256), Image.Resampling.LANCZOS))

    parts_atlas = np.zeros((256, 512, 4), dtype=np.uint8)
    parts_atlas[:, :256] = reel_256
    parts_atlas[:, 256:] = pack_256
    Image.fromarray(parts_atlas, "RGBA").save(ASSETS_DIR / "tape_3d_parts.png", optimize=True)

    # 3. Clean the two reel bays on the base tape deck so rotating reels + dynamic oxide packs sit cleanly
    base_clean = rgb.copy()
    # Dark recessed machined motor well (spokeless clean anodized bay!)
    well_rgb = np.zeros((reel_size, reel_size, 3), dtype=np.float32)
    base_well = 30.0 + 18.0 * np.exp(-((rr - 0.055) / 0.032) ** 2)
    well_rings = 1.0 + 0.06 * np.sin(rr * 1900.0)
    dir_light = 0.86 + 0.24 * np.clip((-nx * 0.65 + ny * 0.55) / 0.10, -1.0, 1.0)
    well_v = np.clip(base_well * well_rings * dir_light, 14.0, 92.0)
    rim = (rr >= 0.0885) & (rr <= 0.0975)
    well_v = np.where(rim, well_v * 0.65 + 22.0, well_v)
    well_rgb[..., 0] = well_v * 0.96
    well_rgb[..., 1] = well_v * 1.00
    well_rgb[..., 2] = well_v * 1.07
    motor_hub = (rr >= 0.015) & (rr <= 0.043)
    well_rgb = np.where(motor_hub[..., None], well_rgb * 0.72, well_rgb)
    spindle = rr <= 0.0135
    sp_v = np.clip(165.0 + 55.0 * (-nx * 0.6 + ny * 0.5) / 0.014, 90.0, 235.0)
    well_rgb = np.where(spindle[..., None], np.stack([sp_v, sp_v * 1.02, sp_v * 1.06], axis=-1), well_rgb)

    bay_alpha = np.clip((0.0978 - rr) / 0.0020, 0.0, 1.0)
    for rx in (-0.115, 0.115):
        # Clean both lower tape-pack shadow rim (z=0.081) and top flange plane (z=0.090)
        warp_square_to_image(base_clean, well_rgb * 0.65, np.clip((0.092 - rr) / 0.002, 0.0, 1.0), cam, (rx, 0.075, 0.081), rm)
        warp_square_to_image(base_clean, well_rgb, bay_alpha, cam, (rx, 0.075, 0.090), rm)

    # Also erase the baked static oxide ribbon between guides so dynamic per-stock ribbon draws cleanly?
    # Better: keep subtle shadow and darken the ribbon path slightly to neutral so stock tinting looks photorealistic
    deck_mask = build_tape_hull_mask(cam)
    # Build region masks for clean theme recoloring:
    # Top faceplate mask (rounded Aluminium deck top surface)
    face_mask = np.zeros((h, w), dtype=np.uint8)
    fill_hull(face_mask, cam, rounded_box_pts((0.0, 0.0, 0.067), (0.454, 0.424, 0.002), 0.013))
    # Exclude reel bays, VU windows, headblock, knobs, and keys from faceplate tinting
    exclude = np.zeros((h, w), dtype=np.uint8)
    for rx in (-0.115, 0.115):
        fill_hull(exclude, cam, cyl_points((rx, 0.075, 0.090), 0.0975, 0.004, 64))
    for vx in (-0.13, 0.0):
        fill_hull(exclude, cam, box_corners((vx, -0.139, 0.073), (0.106, 0.053, 0.008)))
    fill_hull(exclude, cam, box_corners((0.0, -0.065, 0.078), (0.135, 0.030, 0.020)))
    for kx in (0.09, 0.15, 0.20):
        fill_hull(exclude, cam, cyl_points((kx, -0.144, 0.078), 0.017, 0.020, 32))
    for tx in (0.08, 0.11, 0.14, 0.17, 0.20):
        fill_hull(exclude, cam, box_corners((tx, -0.190, 0.070), (0.024, 0.016, 0.008)))

    # Smooth faceplate mask strictly clipped inside the deck hull (zero corner bleed into shadow!)
    inner_deck = cv2.erode(deck_mask, cv2.getStructuringElement(cv2.MORPH_ELLIPSE, (3, 3)))
    face_f = cv2.GaussianBlur(((face_mask > 0) & (exclude == 0)).astype(np.float32), (5, 5), 1.2) * (inner_deck > 0).astype(np.float32)
    # Chassis skirt mask strictly inside deck silhouette
    skirt_f = cv2.GaussianBlur(((deck_mask > 0) & (face_mask == 0) & (exclude == 0)).astype(np.float32), (5, 5), 1.2) * (inner_deck > 0).astype(np.float32)

    # Desaturate bright orange tape ribbon in base image so dynamic stock ribbon tinting looks exact
    tape_path = [
        (-0.203, 0.075), (-0.191, -0.032), (-0.16, -0.064), (-0.09, -0.069),
        (0.09, -0.069), (0.16, -0.064), (0.191, -0.032), (0.203, 0.075),
    ]
    ribbon_mask = np.zeros((h, w), dtype=np.uint8)
    for i in range(len(tape_path) - 1):
        p0, p1 = tape_path[i], tape_path[i + 1]
        pts = np.array([
            [p0[0], p0[1], 0.075], [p1[0], p1[1], 0.075],
            [p1[0], p1[1], 0.085], [p0[0], p0[1], 0.085],
        ])
        fill_hull(ribbon_mask, cam, pts)
    bc_f = base_clean.astype(np.float32)
    sat_b = (bc_f.max(axis=-1) - bc_f.min(axis=-1)) / np.maximum(bc_f.max(axis=-1), 1.0)
    is_ribbon = (ribbon_mask > 0) & (sat_b > 0.25) & (bc_f[..., 0] > bc_f[..., 2] * 1.25)
    g_rib = (0.299 * bc_f[..., 0] + 0.587 * bc_f[..., 1] + 0.114 * bc_f[..., 2]) * 0.42
    bc_f = np.where(is_ribbon[..., None], np.stack([g_rib, g_rib * 1.02, g_rib * 1.06], axis=-1), bc_f)
    base_clean = np.clip(bc_f, 0.0, 255.0).astype(np.uint8)

    # Extract matte + Cycles AO shadow once, then tint cleanly per ThemeChoice
    base_rgba = extract_fg_and_shadow(base_clean, deck_mask, edge_band=6, shadow_gain=1.45, shadow_max=0.60, shadow_falloff_px=72.0)
    bbox = crop_to_alpha_bbox(base_rgba, alpha_thresh=10, pad=12)

    tile_w, tile_h = 560, 392
    atlas = np.zeros((tile_h * 2, tile_w * 3, 4), dtype=np.uint8)

    # Per-theme physically grounded surface finish presets (preserving Cycles speculars/AO!)
    def recolor_tape(src_rgba: np.ndarray, theme: str) -> np.ndarray:
        out = src_rgba.copy().astype(np.float32)
        c = out[..., :3]
        lum = (0.299 * c[..., 0] + 0.587 * c[..., 1] + 0.114 * c[..., 2]) / 255.0
        # Specular highlights stay crisp & un-tinted on satin/anodized metals
        hl = np.clip((lum - 0.58) / 0.38, 0.0, 1.0)[..., None]

        if theme == "ivory":
            # Warm satin ivory-cream studio faceplate + rich walnut skirt
            face = np.stack([
                np.clip(lum * 1.18 + 0.24, 0.0, 1.0),
                np.clip(lum * 1.13 + 0.21, 0.0, 1.0),
                np.clip(lum * 1.02 + 0.15, 0.0, 1.0),
            ], axis=-1) * 255.0
            skirt = np.stack([
                np.clip(lum * 1.15 + 0.10, 0.0, 1.0),
                np.clip(lum * 0.80 + 0.05, 0.0, 1.0),
                np.clip(lum * 0.52 + 0.02, 0.0, 1.0),
            ], axis=-1) * 255.0
            c = c * (1.0 - face_f[..., None]) + (face * (1.0 - hl * 0.35) + c * (hl * 0.35)) * face_f[..., None]
            c = c * (1.0 - skirt_f[..., None]) + skirt * skirt_f[..., None]
        elif theme == "charcoal":
            # Genuine native Cycles graphite enamel
            c = np.clip((c - 10.0) * 1.03, 0.0, 255.0)
        elif theme == "metal":
            # Bright brushed anodized silver-aluminium
            face = np.stack([
                np.clip(lum * 1.18 + 0.19, 0.0, 1.0),
                np.clip(lum * 1.21 + 0.21, 0.0, 1.0),
                np.clip(lum * 1.25 + 0.24, 0.0, 1.0),
            ], axis=-1) * 255.0
            skirt = np.stack([
                np.clip(lum * 1.35 + 0.08, 0.0, 1.0),
                np.clip(lum * 1.38 + 0.09, 0.0, 1.0),
                np.clip(lum * 1.44 + 0.11, 0.0, 1.0),
            ], axis=-1) * 255.0
            c = c * (1.0 - face_f[..., None]) + face * face_f[..., None]
            c = c * (1.0 - skirt_f[..., None]) + skirt * skirt_f[..., None]
        elif theme == "darkMetal":
            # Deep obsidian anodized titanium with razor specular contrast
            face = np.stack([
                np.clip((lum ** 1.22) * 0.88, 0.0, 1.0),
                np.clip((lum ** 1.20) * 0.91, 0.0, 1.0),
                np.clip((lum ** 1.14) * 1.02, 0.0, 1.0),
            ], axis=-1) * 255.0
            skirt = np.stack([
                np.clip((lum ** 1.25) * 0.78, 0.0, 1.0),
                np.clip((lum ** 1.24) * 0.82, 0.0, 1.0),
                np.clip((lum ** 1.18) * 0.94, 0.0, 1.0),
            ], axis=-1) * 255.0
            c = c * (1.0 - face_f[..., None]) + (face * (1.0 - hl * 0.50) + c * (hl * 0.50)) * face_f[..., None]
            c = c * (1.0 - skirt_f[..., None]) + skirt * skirt_f[..., None]
        elif theme == "whiteMonster":
            # Crisp Scandinavian porcelain white + cool silver anodized skirt
            face = np.stack([
                np.clip(lum * 1.14 + 0.30, 0.0, 1.0),
                np.clip(lum * 1.15 + 0.31, 0.0, 1.0),
                np.clip(lum * 1.17 + 0.33, 0.0, 1.0),
            ], axis=-1) * 255.0
            skirt = np.stack([
                np.clip(lum * 1.48 + 0.14, 0.0, 1.0),
                np.clip(lum * 1.50 + 0.15, 0.0, 1.0),
                np.clip(lum * 1.55 + 0.17, 0.0, 1.0),
            ], axis=-1) * 255.0
            c = c * (1.0 - face_f[..., None]) + face * face_f[..., None]
            c = c * (1.0 - skirt_f[..., None]) + skirt * skirt_f[..., None]
        elif theme == "user":
            # Classic warm studio bronze / walnut heritage deck
            face = np.stack([
                np.clip(lum * 1.18 + 0.05, 0.0, 1.0),
                np.clip(lum * 0.98 + 0.03, 0.0, 1.0),
                np.clip(lum * 0.78 + 0.01, 0.0, 1.0),
            ], axis=-1) * 255.0
            skirt = np.stack([
                np.clip(lum * 1.35 + 0.12, 0.0, 1.0),
                np.clip(lum * 0.85 + 0.05, 0.0, 1.0),
                np.clip(lum * 0.45 + 0.02, 0.0, 1.0),
            ], axis=-1) * 255.0
            c = c * (1.0 - face_f[..., None]) + (face * (1.0 - hl * 0.35) + c * (hl * 0.35)) * face_f[..., None]
            c = c * (1.0 - skirt_f[..., None]) + skirt * skirt_f[..., None]

        # Preserve pure black shadows strictly outside actual deck pixels
        is_fg = (inner_deck > 0).astype(np.float32)[..., None]
        out[..., :3] = np.clip(c * is_fg, 0.0, 255.0)
        return out.astype(np.uint8)

    map_pt = None
    map_vec = None
    for idx, theme in enumerate(THEME_NAMES):
        themed = recolor_tape(base_rgba, theme)
        tile, map_pt, map_vec = fit_tile(themed, bbox, tile_w, tile_h)
        col = idx % 3
        row = idx // 3
        atlas[row * tile_h:(row + 1) * tile_h, col * tile_w:(col + 1) * tile_w] = tile

    Image.fromarray(atlas, "RGBA").save(ASSETS_DIR / "tape_3d_themes.png", optimize=True)

    # Record exact normalized coordinates for C++
    ex, ey = cam.plane_basis()
    ex_n = map_vec(ex)
    ey_n = map_vec(ey)
    left_c = map_pt(cam.project((-0.115, 0.075, 0.090)))
    right_c = map_pt(cam.project((0.115, 0.075, 0.090)))
    vu_quads = []
    for vx in (-0.13, 0.0):
        # Corners: top-left, top-right, bottom-right, bottom-left in world plane z=0.075
        pts = [
            (vx - 0.0465, -0.139 + 0.0205, 0.0748),
            (vx + 0.0465, -0.139 + 0.0205, 0.0748),
            (vx + 0.0465, -0.139 - 0.0205, 0.0748),
            (vx - 0.0465, -0.139 - 0.0205, 0.0748),
        ]
        vu_quads.append([map_pt(cam.project(p)) for p in pts])
    knobs = [map_pt(cam.project((kx, -0.144, 0.085))) for kx in (0.09, 0.15, 0.20)]
    keys = [map_pt(cam.project((tx, -0.190, 0.073))) for tx in (0.08, 0.11, 0.14, 0.17, 0.20)]
    head_c = map_pt(cam.project((0.0, -0.067, 0.084)))
    tape_pts_n = [map_pt(cam.project((x, y, 0.080))) for x, y in tape_path]
    label_c = map_pt(cam.project((0.0, -0.211, 0.0685)))
    # Note: reel_256 corresponds to radius = 0.096 * 1.04 = 0.09984 m
    return {
        "ex": ex_n, "ey": ey_n,
        "leftReel": left_c, "rightReel": right_c,
        "reelAtlasRadiusM": rm,
        "vuQuads": vu_quads,
        "knobs": knobs,
        "keys": keys,
        "headCenter": head_c,
        "tapePath": tape_pts_n,
        "labelCenter": label_c,
    }


def build_vinyl_hull_mask(cam: OrthoCam) -> np.ndarray:
    mask = np.zeros((cam.h, cam.w), dtype=np.uint8)
    fill_hull(mask, cam, rounded_box_pts((0.0, 0.0, 0.030), (0.438, 0.365, 0.036), 0.012))
    fill_hull(mask, cam, rounded_box_pts((0.0, 0.0, 0.052), (0.442, 0.369, 0.034), 0.012))
    for x in (-0.17, 0.17):
        for y in (-0.14, 0.14):
            fill_hull(mask, cam, cyl_points((x, y, 0.010), 0.019, 0.020, 48))
    fill_hull(mask, cam, cyl_points((-0.042, 0.008, 0.082), 0.155, 0.014, 128))
    fill_hull(mask, cam, cyl_points((-0.042, 0.008, 0.0927), 0.1524, 0.002, 128))
    # Tonearm tower & counterweight
    tx, ty = 0.164, 0.112
    fill_hull(mask, cam, cyl_points((tx, ty, 0.095), 0.031, 0.044, 48))
    fill_hull(mask, cam, cyl_points((0.1775, 0.1565, 0.110), 0.015, 0.028, 32))
    # S-arm + headshell
    arm_pts = [
        (tx, ty, 0.111), (0.158, 0.075, 0.111), (0.162, 0.025, 0.110),
        (0.145, -0.025, 0.109), (0.104, -0.060, 0.107), (0.075, -0.076, 0.106),
        (0.064, -0.089, 0.099),
    ]
    for i in range(len(arm_pts) - 1):
        fill_hull(mask, cam, np.concatenate([
            cyl_points(arm_pts[i], 0.005, 0.006, 16),
            cyl_points(arm_pts[i + 1], 0.005, 0.006, 16),
        ], axis=0))
    return mask


def build_tonearm_mask(cam: OrthoCam) -> np.ndarray:
    """Exact 3D projection mask of the tonearm, pivot, counterweight, headshell, cartridge & stylus."""
    mask = np.zeros((cam.h, cam.w), dtype=np.uint8)
    tx, ty = 0.164, 0.112
    # Pivot cap, tower & counterweight
    fill_hull(mask, cam, cyl_points((tx, ty, 0.098), 0.017, 0.038, 48))
    fill_hull(mask, cam, cyl_points((tx, ty, 0.086), 0.024, 0.010, 48))
    # Counterweight shaft + body (oriented along (0.007, 0.021, 0))
    cw_a = np.array([0.173, 0.145, 0.110])
    cw_b = np.array([0.182, 0.169, 0.110])
    d = cw_b - cw_a
    d /= np.linalg.norm(d)
    u = np.cross(d, np.array([0.0, 0.0, 1.0]))
    u /= np.linalg.norm(u)
    v = np.cross(d, u)
    ang = np.linspace(0, 2 * math.pi, 32, endpoint=False)
    cw_pts = []
    for p in (cw_a, cw_b):
        for a in ang:
            cw_pts.append(p + 0.0138 * (math.cos(a) * u + math.sin(a) * v))
    fill_hull(mask, cam, np.asarray(cw_pts))
    # Shaft between pivot and counterweight
    fill_hull(mask, cam, np.concatenate([
        cyl_points((tx, ty, 0.110), 0.0055, 0.008, 16),
        cyl_points((0.176, 0.150, 0.110), 0.0055, 0.008, 16),
    ], axis=0))

    # Smooth Catmull-sampled S-arm polyline
    ctrl = np.array([
        [tx, ty, 0.111], [0.158, 0.075, 0.111], [0.162, 0.025, 0.110],
        [0.145, -0.025, 0.109], [0.104, -0.060, 0.107], [0.075, -0.076, 0.106],
    ], dtype=np.float64)
    # Catmull-Rom interpolation for smooth curve
    dense = []
    for i in range(len(ctrl) - 1):
        p0 = ctrl[max(0, i - 1)]
        p1 = ctrl[i]
        p2 = ctrl[i + 1]
        p3 = ctrl[min(len(ctrl) - 1, i + 2)]
        for t in np.linspace(0, 1, 14, endpoint=False):
            t2, t3 = t * t, t * t * t
            pt = 0.5 * ((2 * p1) + (-p0 + p2) * t + (2 * p0 - 5 * p1 + 4 * p2 - p3) * t2 + (-p0 + 3 * p1 - 3 * p2 + p3) * t3)
            dense.append(pt)
    dense.append(ctrl[-1])
    for i in range(len(dense) - 1):
        pts = np.concatenate([
            cyl_points(dense[i], 0.0062, 0.011, 14),
            cyl_points(dense[i + 1], 0.0062, 0.011, 14),
        ], axis=0)
        fill_hull(mask, cam, pts)

    # Headshell + cartridge + stylus rotated by -0.65 rad around Z
    def rot_box(center, size, rz):
        pts = box_corners((0, 0, 0), size)
        c, s = math.cos(rz), math.sin(rz)
        R = np.array([[c, -s, 0], [s, c, 0], [0, 0, 1]])
        return pts @ R.T + np.asarray(center)

    fill_hull(mask, cam, rot_box((0.069, -0.083, 0.105), (0.021, 0.039, 0.010), -0.65))
    fill_hull(mask, cam, rot_box((0.064, -0.089, 0.099), (0.017, 0.023, 0.013), -0.65))
    fill_hull(mask, cam, np.concatenate([
        cyl_points((0.062, -0.092, 0.096), 0.0024, 0.004, 12),
        cyl_points((0.059, -0.096, 0.0942), 0.0022, 0.004, 12),
    ], axis=0))
    # Close tiny gaps along curved S-arm segments so the chrome tube stays completely unbroken
    mask = cv2.morphologyEx(mask, cv2.MORPH_CLOSE, cv2.getStructuringElement(cv2.MORPH_ELLIPSE, (9, 9)))
    return mask


def extract_vinyl_assets():
    print("Building Vinyl 3D atlases...")
    # 1. Extract rectified top-down grooved Cycles vinyl record from turntable-preview.png
    pv_rgb = np.asarray(Image.open(MODELS_DIR / "Vinyl" / "turntable-preview.png").convert("RGB"))
    pv_cam = OrthoCam((0.43, -0.59, 0.52), (0.0, 0.0, 0.045), 0.64, pv_rgb.shape[1], pv_rgb.shape[0])
    disc_sz = 512
    disc_sq, rm_d, _, _, _ = warp_circle_to_square(pv_rgb, pv_cam, (-0.042, 0.008, 0.0935), 0.1524, disc_sz)
    # Build generous tonearm + cast-shadow mask in source space so zero dark smudge remains on the disc
    arm_src_mask = build_tonearm_mask(pv_cam)
    arm_src_mask = cv2.dilate(arm_src_mask, cv2.getStructuringElement(cv2.MORPH_ELLIPSE, (29, 29)))
    arm_sq, _, _, _, _ = warp_circle_to_square(
        np.repeat(arm_src_mask[..., None], 3, axis=-1), pv_cam, (-0.042, 0.008, 0.0935), 0.1524, disc_sz
    )
    arm_m = arm_sq[..., 0] > 70
    # Mirror-replace occluded pixels via 180° point reflection (preserves genuine anisotropic Cycles groove sheen!)
    disc_clean = disc_sq.astype(np.float32).copy()
    disc_mir = disc_clean[::-1, ::-1, :].copy()
    arm_f = cv2.GaussianBlur(arm_m.astype(np.float32), (17, 17), 4.5)[..., None]
    disc_clean = disc_clean * (1.0 - arm_f) + disc_mir * arm_f

    # Clean flat paper center around the spindle (erase tilted 3D spindle stick + tip cleanly!)
    gy, gx = np.mgrid[0:disc_sz, 0:disc_sz]
    nx = (gx - disc_sz * 0.5 + 0.5) / (disc_sz * 0.5) * rm_d
    ny = -(gy - disc_sz * 0.5 + 0.5) / (disc_sz * 0.5) * rm_d
    rr = np.sqrt(nx * nx + ny * ny)
    label_ring = (rr >= 0.016) & (rr <= 0.022) & (disc_clean[..., 2] > disc_clean[..., 0] + 6.0)
    label_col = np.median(disc_clean[label_ring], axis=0) if np.any(label_ring) else np.array([150.0, 200.0, 202.0])
    # Match inner center disk + tilted metallic spindle nub pointing toward (-x, +y)
    sat_d = (disc_clean.max(axis=-1) - disc_clean.min(axis=-1)) / np.maximum(disc_clean.max(axis=-1), 1.0)
    spindle_nub = (rr < 0.017) & (nx < 0.004) & (ny > -0.003) & (sat_d < 0.16)
    spindle_patch = np.maximum(
        np.clip((0.0108 - rr) / 0.0020, 0.0, 1.0),
        cv2.GaussianBlur(spindle_nub.astype(np.float32), (5, 5), 1.0),
    )[..., None]
    disc_clean = disc_clean * (1.0 - spindle_patch) + label_col[None, None, :] * spindle_patch

    # Clean circular alpha with razor edge around the 0.1524 m LP radius
    disc_a = np.clip((0.1528 - rr) / 0.0018, 0.0, 1.0)
    hole_a = np.clip((rr - 0.0032) / 0.0014, 0.0, 1.0)
    disc_a = disc_a * hole_a
    # Subtle boost to concentric groove visibility so spinning looks unmistakably alive
    # Keep paper label (rr < 0.049) untouched
    disc_rgba = np.concatenate([
        np.clip(disc_clean, 0.0, 255.0).astype(np.uint8),
        np.clip(disc_a * 255.0, 0.0, 255.0).astype(np.uint8)[..., None],
    ], axis=-1)

    parts_atlas = np.zeros((512, 1280, 4), dtype=np.uint8)
    parts_atlas[:, :512] = disc_rgba

    # 2. Extract all 6 theme turntable plinths + matching tonearm occlusion cutouts
    vinyl_sources = [
        ("ivory",        MODELS_DIR / "Vinyl" / "Variations" / "04_Ivory_Modern.png",     (0.48, -0.57, 0.53), False),
        ("charcoal",     MODELS_DIR / "Vinyl" / "Variations" / "01_Studio_Graphite.png",  (0.43, -0.59, 0.52), False),
        ("metal",        MODELS_DIR / "Vinyl" / "Variations" / "03_Silver_Reference.png", (0.36, -0.54, 0.62), False),
        ("darkMetal",    MODELS_DIR / "Vinyl" / "Variations" / "05_Obsidian_Night.png",   (0.48, -0.62, 0.44), False),
        ("whiteMonster", MODELS_DIR / "Vinyl" / "Variations" / "04_Ivory_Modern.png",     (0.48, -0.57, 0.53), True),
        ("user",         MODELS_DIR / "Vinyl" / "Variations" / "02_Walnut_Classic.png",   (0.40, -0.62, 0.48), False),
    ]

    tile_w, tile_h = 560, 392
    themes_atlas = np.zeros((tile_h * 2, tile_w * 3, 4), dtype=np.uint8)
    layout = []

    for idx, (theme, path, cam_loc, make_white) in enumerate(vinyl_sources):
        rgb = np.asarray(Image.open(path).convert("RGB"))
        if make_white:
            # Neutralize warm ivory cream -> crisp Scandinavian porcelain white + bright silver platter
            rf = rgb.astype(np.float32)
            lum = 0.299 * rf[..., 0] + 0.587 * rf[..., 1] + 0.114 * rf[..., 2]
            # Remove yellow/beige cast cleanly while keeping bright green LED subtle or cool
            white_c = np.stack([
                np.clip(lum * 1.12 + 18.0, 0.0, 255.0),
                np.clip(lum * 1.14 + 20.0, 0.0, 255.0),
                np.clip(lum * 1.17 + 24.0, 0.0, 255.0),
            ], axis=-1)
            # Keep very saturated tiny indicators (LED) neutral-cool cyan
            sat = (rf.max(axis=-1) - rf.min(axis=-1)) / np.maximum(rf.max(axis=-1), 1.0)
            is_hi_sat = (sat > 0.35) & (rf[..., 1] > rf[..., 0])
            rgb = np.clip(np.where(is_hi_sat[..., None], rf * 0.4 + white_c * 0.6, white_c), 0.0, 255.0).astype(np.uint8)

        cam = OrthoCam(cam_loc, (0.0, 0.0, 0.045), 0.64, rgb.shape[1], rgb.shape[0])
        hull_m = build_vinyl_hull_mask(cam)
        rgba = extract_fg_and_shadow(rgb, hull_m, edge_band=6, shadow_gain=1.55, shadow_max=0.62, shadow_falloff_px=64.0)
        bbox = crop_to_alpha_bbox(rgba, alpha_thresh=10, pad=12)
        tile, map_pt, map_vec = fit_tile(rgba, bbox, tile_w, tile_h)

        col = idx % 3
        row = idx // 3
        themes_atlas[row * tile_h:(row + 1) * tile_h, col * tile_w:(col + 1) * tile_w] = tile

        # Extract exact transparent tonearm overlay directly from this tile's resolution
        arm_full_m = build_tonearm_mask(cam)
        arm_tile_m, _, _ = fit_tile(
            np.stack([arm_full_m, arm_full_m, arm_full_m, arm_full_m], axis=-1),
            bbox, tile_w, tile_h,
        )
        arm_a = cv2.GaussianBlur(arm_tile_m[..., 3].astype(np.float32), (3, 3), 0.55)
        arm_rgba = np.concatenate([tile[..., :3], np.clip(arm_a, 0.0, 255.0).astype(np.uint8)[..., None]], axis=-1)
        ax0, ay0, ax1, ay1 = crop_to_alpha_bbox(arm_rgba, alpha_thresh=8, pad=4)
        arm_crop = arm_rgba[ay0:ay1, ax0:ax1]
        arm_256 = np.asarray(Image.fromarray(arm_crop, "RGBA").resize((256, 256), Image.Resampling.LANCZOS))
        parts_atlas[row * 256:(row + 1) * 256, 512 + col * 256:512 + (col + 1) * 256] = arm_256

        ex, ey = cam.plane_basis()
        layout.append({
            "theme": theme,
            "platterCenter": map_pt(cam.project((-0.042, 0.008, 0.0935))),
            "ex": map_vec(ex),
            "ey": map_vec(ey),
            "armRect": (ax0 / tile_w, ay0 / tile_h, ax1 / tile_w, ay1 / tile_h),
            "pivot": map_pt(cam.project((0.164, 0.112, 0.114))),
            "cartridge": map_pt(cam.project((0.064, -0.089, 0.100))),
            "stylus": map_pt(cam.project((0.059, -0.096, 0.0942))),
            "led33": map_pt(cam.project((0.195, -0.120, 0.074))),
            "led45": map_pt(cam.project((0.195, -0.100, 0.074))),
            "led78": map_pt(cam.project((0.195, -0.080, 0.074))),
            "driveBadge": map_pt(cam.project((0.195, 0.015, 0.0732))),
        })

    Image.fromarray(themes_atlas, "RGBA").save(ASSETS_DIR / "vinyl_3d_themes.png", optimize=True)
    Image.fromarray(parts_atlas, "RGBA").save(ASSETS_DIR / "vinyl_3d_parts.png", optimize=True)
    return {"discAtlasRadiusM": rm_d, "themes": layout}


VALVE_SHAPES = {
    "12AX7": (.073, .0105, "Valve_12AX7.png", 9),
    "ECC82": (.072, .0105, "Valve_ECC82.png", 9),
    "EL34":  (.105, .0175, "Valve_EL34.png",  8),
    "6L6":   (.108, .0210, "Valve_6L6.png",   8),
    "300B":  (.125, .0220, "Valve_300B.png",  4),
    "KT88":  (.120, .0230, "Valve_KT88.png",  8),
    "EF86":  (.068, .0100, "Pentode_EF86.png", 9),
    "6SJ7":  (.078, .0130, "Pentode_6SJ7.png", 8),
    "12BY7": (.075, .0110, "Pentode_12BY7.png", 9),
    "6AU6":  (.067, .0100, "Pentode_6AU6.png", 7),
    "12AT7": (.073, .0105, "Triode_12AT7.png", 9),
    "12AU7": (.073, .0105, "Triode_12AU7.png", 9),
    "6SN7":  (.093, .0160, "Triode_6SN7.png",  8),
    "2A3":   (.115, .0210, "Triode_2A3.png",   4),
}

VALVE_ORDER = [
    "12AX7", "ECC82", "EL34", "6L6", "300B", "KT88", "EF86",
    "6SJ7", "12BY7", "6AU6", "12AT7", "12AU7", "6SN7", "2A3",
]


def extract_valve_assets():
    print("Building Valves 3D atlas (14 genuine Cycles tubes)...")
    tile_w, tile_h = 180, 260
    atlas = np.zeros((tile_h * 2, tile_w * 7, 4), dtype=np.uint8)
    layout = []

    for idx, model in enumerate(VALVE_ORDER):
        h_m, r_m, filename, pins = VALVE_SHAPES[model]
        rgb = np.asarray(Image.open(MODELS_DIR / "Valves" / "Variations" / filename).convert("RGB"))
        ih, iw = rgb.shape[:2]
        cam = OrthoCam((0.12, -0.19, h_m * 0.95), (0.0, 0.0, h_m * 0.43), h_m * 1.65, iw, ih)

        # Build exact 3D silhouette masks: opaque (base + collar + pins + anode/mica/getter) & glass envelope
        base_h = h_m * 0.15
        glass_mask = np.zeros((ih, iw), dtype=np.uint8)
        profile = [
            (0.84, base_h * 0.90), (0.94, base_h * 1.15), (0.96, h_m * 0.67),
            (0.92, h_m * 0.81), (0.76, h_m * 0.91), (0.40, h_m * 0.975), (0.07, h_m * 1.002),
        ]
        # Build smooth revolved silhouette points (high segment count for silky glass dome)
        prof_pts = []
        for rr, zz in profile:
            prof_pts.append(cyl_points((0.0, 0.0, zz), r_m * rr, 0.0004, 96))
        fill_hull(glass_mask, cam, np.concatenate(prof_pts, axis=0))
        glass_mask = cv2.GaussianBlur(glass_mask, (7, 7), 1.6)
        _, glass_mask = cv2.threshold(glass_mask, 127, 255, cv2.THRESH_BINARY)

        solid_mask = np.zeros((ih, iw), dtype=np.uint8)
        fill_hull(solid_mask, cam, cyl_points((0.0, 0.0, base_h * 0.50), r_m * 0.91, base_h * 1.02, 48))
        fill_hull(solid_mask, cam, cyl_points((0.0, 0.0, base_h * 0.95), r_m * 0.96, base_h * 0.18, 48))
        for i in range(pins):
            a = 2.0 * math.pi * i / (pins + 1 if pins in (7, 8, 9) else pins)
            pin_r = r_m * (0.105 if pins == 4 else 0.070)
            fill_hull(solid_mask, cam, cyl_points(
                (r_m * 0.60 * math.cos(a), r_m * 0.60 * math.sin(a), -base_h * 0.30),
                pin_r, base_h * 0.82, 20,
            ))
        # Internal metal assembly (approximate solid inner cylinder around anode & mica)
        inner_mask = np.zeros((ih, iw), dtype=np.uint8)
        fill_hull(inner_mask, cam, cyl_points((0.0, 0.0, h_m * 0.51), r_m * 0.58, h_m * 0.44, 36))
        fill_hull(inner_mask, cam, cyl_points((0.0, 0.0, h_m * 0.84), r_m * 0.40, h_m * 0.03, 24))

        full_mask = np.maximum(glass_mask, solid_mask)

        # Estimate horizontal studio backdrop color B(y) strictly from outer margins (x < 95 or x > iw - 95)
        rf = rgb.astype(np.float32)
        margin = np.concatenate([rf[:, :90, :], rf[:, iw - 90:, :]], axis=1)
        bg_row = np.median(margin, axis=1)  # (ih, 3)
        bg_img = np.repeat(bg_row[:, None, :], iw, axis=1)

        # Optical translucency inside glass gap: bright speculars, white silkscreen & warm heater stay opaque;
        # clear glass region keeps realistic refractive translucency so tubes look great on light AND dark themes!
        diff = np.linalg.norm(rf - bg_img, axis=-1)
        luma = 0.299 * rf[..., 0] + 0.587 * rf[..., 1] + 0.114 * rf[..., 2]
        bg_luma = 0.299 * bg_img[..., 0] + 0.587 * bg_img[..., 1] + 0.114 * bg_img[..., 2]
        # Warm orange heater emission or bright softbox specular reflection
        is_bright = np.clip((luma - bg_luma - 28.0) / 85.0, 0.0, 1.0)
        is_warm = np.clip((rf[..., 0] - rf[..., 2] - 28.0) / 60.0, 0.0, 1.0)
        glass_edge = cv2.Canny(glass_mask, 50, 150)
        glass_edge_f = np.clip(cv2.GaussianBlur(glass_edge.astype(np.float32), (11, 11), 3.0) / 90.0, 0.0, 1.0)

        glass_a = np.clip(0.24 + 0.44 * np.clip(diff / 95.0, 0.0, 1.0) + 0.62 * is_bright + 0.55 * is_warm + 0.32 * glass_edge_f, 0.22, 1.0)
        # Keep metal base, pins, anode plates & mica solidly opaque
        opaque_core = np.maximum(solid_mask, (inner_mask > 0).astype(np.uint8) * 235).astype(np.float32) / 255.0
        tube_a = np.where(glass_mask > 0, np.maximum(glass_a, opaque_core), solid_mask.astype(np.float32) / 255.0)
        # Crisp anti-aliased outer silhouette mask
        sil = cv2.GaussianBlur((full_mask > 0).astype(np.float32), (5, 5), 0.9)
        tube_a = tube_a * sil

        # Subtle white/specular preservation (no dark background bleed into translucent glass edge)
        rgba = np.concatenate([
            np.clip(rf, 0.0, 255.0).astype(np.uint8),
            np.clip(tube_a * 255.0, 0.0, 255.0).astype(np.uint8)[..., None],
        ], axis=-1)

        # Tightly crop around silhouette, bottom-align onto consistent socket baseline y = tile_h - 14
        x0, y0, x1, y1 = crop_to_alpha_bbox(rgba, alpha_thresh=18, pad=6)
        crop = rgba[y0:y1, x0:x1]
        cw, ch = crop.shape[1], crop.shape[0]
        target_h = tile_h - 24
        scale = min((tile_w - 16) / cw, target_h / ch)
        nw = max(1, int(round(cw * scale)))
        nh = max(1, int(round(ch * scale)))
        resized = np.asarray(Image.fromarray(crop, "RGBA").resize((nw, nh), Image.Resampling.LANCZOS))
        ox = (tile_w - nw) // 2
        oy = (tile_h - 14) - nh
        tile = np.zeros((tile_h, tile_w, 4), dtype=np.uint8)
        tile[oy:oy + nh, ox:ox + nw] = resized

        col = idx % 7
        row = idx // 7
        atlas[row * tile_h:(row + 1) * tile_h, col * tile_w:(col + 1) * tile_w] = tile

        heat_px = cam.project((0.0, 0.0, h_m * 0.29))
        heat_u = (ox + (heat_px[0] - x0) * scale) / tile_w
        heat_v = (oy + (heat_px[1] - y0) * scale) / tile_h
        rel_h = max(0.72, min(1.0, h_m / 0.125))
        layout.append({
            "model": model,
            "relScale": round(rel_h, 4),
            "heaterUv": (round(float(heat_u), 4), round(float(heat_v), 4)),
        })

    Image.fromarray(atlas, "RGBA").save(ASSETS_DIR / "valves_3d_models.png", optimize=True)
    return layout


def main():
    tape_info = extract_tape_assets()
    vinyl_info = extract_vinyl_assets()
    valve_info = extract_valve_assets()

    report = {"tape": tape_info, "vinyl": vinyl_info, "valves": valve_info}
    out_json = MODELS_DIR / "hardware_3d_layout.json"
    out_json.write_text(json.dumps(report, indent=2), encoding="utf-8")

    print("\nGenerated atlases:")
    total = 0
    for name in ("tape_3d_themes.png", "tape_3d_parts.png", "vinyl_3d_themes.png", "vinyl_3d_parts.png", "valves_3d_models.png"):
        p = ASSETS_DIR / name
        im = Image.open(p)
        sz = p.stat().st_size
        total += sz
        print(f"  {name:24s} {im.size[0]:4d}x{im.size[1]:<4d} {im.mode:4s} {sz / 1024.0:7.1f} KB")
    print(f"  TOTAL: {total / (1024.0 * 1024.0):.2f} MB")
    print(f"  Layout written to {out_json}")


if __name__ == "__main__":
    main()
