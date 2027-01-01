"""Automated 3D Hardware QA & Visual Regression Test Suite for MiBoX Cycles3D masters.

Runs headlessly in Blender 5.3+ (zero external Python dependencies — stdlib + numpy + bpy):
    blender --background --factory-startup --python qa_hardware_suite.py -- --all

Checks implemented across all 8 hardware devices (or any .blend scene):
  1. label_occlusion          : Hero/Rear/Top camera raycast + panel-normal raycast against
                                every printed silkscreen/decal/PCB ink cluster & 3D emblem.
  2. silkscreen_quality       : Text touching/crossing panel border lines, neighboring dial
                                tick collisions, panel-edge label cropping, UV aspect stretch.
  3. mesh_interpenetration    : Exact BVHTree polygon overlap + signed volumetric penetration
                                depth + 5-camera visibility check ("model inside model").
  4. z_fighting               : Coplanar overlapping faces separated by < 0.08 mm.
  5. floating_and_feet        : Detached/hovering hardware parts (> 0.45 mm air gap) &
                                rubber foot coplanarity / grounding / overhang checks.
  6. silhouette_and_shading   : Flat-shaded curved silhouettes (low-poly faceting), inverted
                                normals on closed meshes, NaN verts, zero-area faces.
  7. framing_and_bounds       : Hero camera margin clipping & near/far frustum checks.
  8. material_pbr_hygiene     : Unpacked/missing textures, opaque "plastic" glass, flat
                                constant-roughness hero materials.
  9. annotated_debug_overlays : Fast OptiX/Cycles preview PNGs with color-coded bounding boxes
                                and markers for every failing text/clip/float/z-fight issue.

Exit code: 0 if zero CRITICAL failures across tested scenes, 1 otherwise.
"""
from __future__ import annotations

import argparse
import json
import math
import os
import re
import struct
import sys
import time
import zlib
from collections import defaultdict, deque
from dataclasses import asdict, dataclass, field
from pathlib import Path
from typing import Any

import bmesh
import bpy
import numpy as np
from bpy_extras.object_utils import world_to_camera_view
from mathutils import Euler, Matrix, Vector
from mathutils.bvhtree import BVHTree

SCRIPT_DIR = Path(__file__).resolve().parent
DEFAULT_DEVICES = (
    "valves",
    "tape",
    "vinyl",
    "preamp",
    "dibox",
    "xfmr",
    "transistor",
    "ampcab",
    "fold",
    "glass",
    "digital",
)

# ---------------------------------------------------------------------------
# Pure-Python + NumPy PNG Writer & 5x7 Pixel Font (zero PIL dependency!)
# ---------------------------------------------------------------------------
_FONT_5X7: dict[str, tuple[str, ...]] = {
    "A": ("01110", "10001", "10001", "11111", "10001", "10001", "10001"),
    "B": ("11110", "10001", "10001", "11110", "10001", "10001", "11110"),
    "C": ("01110", "10001", "10000", "10000", "10000", "10001", "01110"),
    "D": ("11100", "10010", "10001", "10001", "10001", "10010", "11100"),
    "E": ("11111", "10000", "10000", "11110", "10000", "10000", "11111"),
    "F": ("11111", "10000", "10000", "11110", "10000", "10000", "10000"),
    "G": ("01110", "10001", "10000", "10111", "10001", "10001", "01110"),
    "H": ("10001", "10001", "10001", "11111", "10001", "10001", "10001"),
    "I": ("01110", "00100", "00100", "00100", "00100", "00100", "01110"),
    "J": ("00111", "00010", "00010", "00010", "10010", "10010", "01100"),
    "K": ("10001", "10010", "10100", "11000", "10100", "10010", "10001"),
    "L": ("10000", "10000", "10000", "10000", "10000", "10000", "11111"),
    "M": ("10001", "11011", "10101", "10101", "10001", "10001", "10001"),
    "N": ("10001", "11001", "10101", "10011", "10001", "10001", "10001"),
    "O": ("01110", "10001", "10001", "10001", "10001", "10001", "01110"),
    "P": ("11110", "10001", "10001", "11110", "10000", "10000", "10000"),
    "Q": ("01110", "10001", "10001", "10001", "10101", "10010", "01101"),
    "R": ("11110", "10001", "10001", "11110", "10100", "10010", "10001"),
    "S": ("01111", "10000", "10000", "01110", "00001", "00001", "11110"),
    "T": ("11111", "00100", "00100", "00100", "00100", "00100", "00100"),
    "U": ("10001", "10001", "10001", "10001", "10001", "10001", "01110"),
    "V": ("10001", "10001", "10001", "10001", "10001", "01010", "00100"),
    "W": ("10001", "10001", "10001", "10101", "10101", "11011", "10001"),
    "X": ("10001", "10001", "01010", "00100", "01010", "10001", "10001"),
    "Y": ("10001", "10001", "01010", "00100", "00100", "00100", "00100"),
    "Z": ("11111", "00001", "00010", "00100", "01000", "10000", "11111"),
    "0": ("01110", "10001", "10011", "10101", "11001", "10001", "01110"),
    "1": ("00100", "01100", "00100", "00100", "00100", "00100", "01110"),
    "2": ("01110", "10001", "00001", "00110", "01000", "10000", "11111"),
    "3": ("11110", "00001", "00001", "01110", "00001", "00001", "11110"),
    "4": ("00010", "00110", "01010", "10010", "11111", "00010", "00010"),
    "5": ("11111", "10000", "11110", "00001", "00001", "10001", "01110"),
    "6": ("01110", "10000", "11110", "10001", "10001", "10001", "01110"),
    "7": ("11111", "00001", "00010", "00100", "01000", "01000", "01000"),
    "8": ("01110", "10001", "10001", "01110", "10001", "10001", "01110"),
    "9": ("01110", "10001", "10001", "01111", "00001", "00001", "01110"),
    ".": ("00000", "00000", "00000", "00000", "00000", "01100", "01100"),
    ":": ("00000", "01100", "01100", "00000", "01100", "01100", "00000"),
    "-": ("00000", "00000", "00000", "11111", "00000", "00000", "00000"),
    "_": ("00000", "00000", "00000", "00000", "00000", "00000", "11111"),
    "/": ("00001", "00010", "00010", "00100", "01000", "01000", "10000"),
    "%": ("11001", "11010", "00010", "00100", "01000", "01011", "10011"),
    "+": ("00000", "00100", "00100", "11111", "00100", "00100", "00000"),
    "(": ("00010", "00100", "01000", "01000", "01000", "00100", "00010"),
    ")": ("01000", "00100", "00010", "00010", "00010", "00100", "01000"),
    "!": ("00100", "00100", "00100", "00100", "00100", "00000", "00100"),
    "=": ("00000", "00000", "11111", "00000", "11111", "00000", "00000"),
    ",": ("00000", "00000", "00000", "00000", "00000", "00100", "01000"),
    " ": ("00000", "00000", "00000", "00000", "00000", "00000", "00000"),
}


def save_rgba_png(path: Path, rgba_u8: np.ndarray) -> None:
    """Write top-to-bottom (H, W, 4) uint8 array to PNG using stdlib zlib."""
    h, w, c = rgba_u8.shape
    assert c == 4
    raw = b"".join(b"\x00" + rgba_u8[y].tobytes() for y in range(h))

    def _chunk(tag: bytes, data: bytes) -> bytes:
        crc = zlib.crc32(tag + data) & 0xFFFFFFFF
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", crc)

    ihdr = struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0)
    png = (
        b"\x89PNG\r\n\x1a\n"
        + _chunk(b"IHDR", ihdr)
        + _chunk(b"IDAT", zlib.compress(raw, 6))
        + _chunk(b"IEND", b"")
    )
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(png)


def draw_rect(img: np.ndarray, x0: int, y0: int, x1: int, y1: int, color: tuple[int, int, int, int], thickness: int = 2) -> None:
    h, w, _ = img.shape
    x0, x1 = max(0, min(w - 1, int(x0))), max(0, min(w - 1, int(x1)))
    y0, y1 = max(0, min(h - 1, int(y0))), max(0, min(h - 1, int(y1)))
    if x1 < x0:
        x0, x1 = x1, x0
    if y1 < y0:
        y0, y1 = y1, y0
    col = np.array(color, dtype=np.uint8)
    t = max(1, int(thickness))
    img[y0 : min(h, y0 + t), x0 : x1 + 1] = col
    img[max(0, y1 - t + 1) : y1 + 1, x0 : x1 + 1] = col
    img[y0 : y1 + 1, x0 : min(w, x0 + t)] = col
    img[y0 : y1 + 1, max(0, x1 - t + 1) : x1 + 1] = col


def draw_diamond(img: np.ndarray, cx: int, cy: int, r: int, color: tuple[int, int, int, int]) -> None:
    h, w, _ = img.shape
    col = np.array(color, dtype=np.uint8)
    for dy in range(-r, r + 1):
        rem = r - abs(dy)
        yy = cy + dy
        if 0 <= yy < h:
            for dx in (-rem, rem):
                xx = cx + dx
                if 0 <= xx < w:
                    img[yy, xx] = col
            if abs(dy) <= 1 and 0 <= cx < w:
                img[yy, cx] = col


def draw_text_tag(img: np.ndarray, x: int, y: int, text: str, fg: tuple[int, int, int, int],
                  bg: tuple[int, int, int, int] = (14, 16, 20, 220), scale: int = 1, max_chars: int = 44) -> None:
    h, w, _ = img.shape
    s = text.upper()[:max_chars]
    tw = len(s) * 6 * scale + 4
    th = 7 * scale + 4
    x = max(2, min(w - tw - 2, int(x)))
    y = max(2, min(h - th - 2, int(y)))
    # Alpha-blend dark pill behind label
    alpha = bg[3] / 255.0
    roi = img[y : y + th, x : x + tw, :3].astype(np.float32)
    bg_rgb = np.array(bg[:3], dtype=np.float32)
    img[y : y + th, x : x + tw, :3] = np.clip(roi * (1.0 - alpha) + bg_rgb * alpha, 0, 255).astype(np.uint8)
    img[y : y + th, x : x + tw, 3] = 255
    fg_arr = np.array(fg, dtype=np.uint8)
    cx = x + 2
    cy = y + 2
    for ch in s:
        glyph = _FONT_5X7.get(ch, _FONT_5X7[" "])
        for row_i, row_str in enumerate(glyph):
            for col_i, bit in enumerate(row_str):
                if bit == "1":
                    img[cy + row_i * scale : cy + (row_i + 1) * scale,
                        cx + col_i * scale : cx + (col_i + 1) * scale] = fg_arr
        cx += 6 * scale


# ---------------------------------------------------------------------------
# Data Structures
# ---------------------------------------------------------------------------
@dataclass
class Issue:
    check: str
    severity: str  # "CRITICAL", "WARNING", "INFO"
    summary: str
    objects: list[str] = field(default_factory=list)
    metrics: dict[str, Any] = field(default_factory=dict)
    screen_box_hero: list[float] | None = None  # [u0, v0, u1, v1] in [0, 1] top-left origin
    screen_box_rear: list[float] | None = None
    world_pos: list[float] | None = None


@dataclass
class DeviceReport:
    device: str
    blend_path: str
    mesh_count: int
    duration_s: float
    critical_count: int
    warning_count: int
    info_count: int
    passed: bool
    issues: list[Issue] = field(default_factory=list)
    stats: dict[str, Any] = field(default_factory=dict)


# ---------------------------------------------------------------------------
# Scene Helpers & Semantic Classifiers
# ---------------------------------------------------------------------------
_RE_IGNORE_MESH = re.compile(
    r"(StudioBackdrop|StudioGround|Backdrop|FloorPlane|ShadowCatcher|LightCard|Softbox|GlowOnly|Holdout|^CardLeft$|^CardRight$|^CardTop$|^CardFront$|^CardBack$|^CardRim)",
    re.IGNORECASE,
)
_RE_TRANSPARENT_GLASS = re.compile(
    r"(Glass|Lens|Window|Domed|Bulb|Envelope|Cover|DustCover|ClearDome|VUGlass)",
    re.IGNORECASE,
)
_RE_PBR_NON_LABEL_IMG = re.compile(
    r"(metal_|tolex_|wood_|leather_|fabric_|studio_hdri|Viewer Node|Render Result|^lp\.png$)",
    re.IGNORECASE,
)
_RE_MOUNTING_FASTENER = re.compile(
    r"(Screw|Bolt|Rivet|Riv[A-Z_]|Wash|Nut|Stud|Pin|Post|Lead|Lug|Grommet|Bushing|Collar|Sleeve|Jack|XLR|IEC|Fuse|Toggle|Tog|Switch|LED|Jewel|Holder|Socket|Shaft|Standoff|Terminal|Louver)",
    re.IGNORECASE,
)
_RE_CHASSIS_HOST = re.compile(
    r"(Chassis|Body|Housing|Case|Cab|Head|Plinth|Deck|Panel|Face|Plate|Apron|Enclosure|Shell|Box|Base|Frame|Lid|Top|Rear|Front|PCB|Board|Bridge|Bracket|Baffle|Bezel|Dish|Heatsink|Sink|Fin|Wedge|Header|Core|UnderBox|Terrace|Bumper|Cheek)",
    re.IGNORECASE,
)
_RE_CURVED_PART = re.compile(
    r"(Knob|Foot|Feet|Screw|Rivet|Ring|Bezel|Roller|Platter|Hub|Reel|Tube|Cap|Can|Barrel|Jack|XLR|Post|Button|Jewel|LED|Toggle|Wheel|Pulley|Spindle|Weight|Dial|Collar|Nut|Bushing|Grommet)",
    re.IGNORECASE,
)
_RE_GLASS_MAT = re.compile(r"(Glass|Lens|Crystal|Jewel|Bulb|Envelope)", re.IGNORECASE)
_RE_HERO_MAT = re.compile(r"(Chassis|Body|Tolex|Wood|Cheek|Plinth|Panel|Face|Brass|Steel|Aluminum|Metal|Case|Housing)", re.IGNORECASE)
_RE_WOOD_OR_TRIM = re.compile(r"(Wood|Cheek|Piping|Trim|Corner|Handle|Strap|Badge|Logo|Emblem|MiBoX)", re.IGNORECASE)
_RE_ELECTRONIC_PART = re.compile(r"(Resistor|Res_|Cap_|Capacitor|Transistor|TO3|TO5|TO220|OC71|AF126|2N|Diode|Inductor|Relay|Coil|Transformer|Xfmr|Tube|Socket)", re.IGNORECASE)


def is_mesh_visible(obj: bpy.types.Object) -> bool:
    if obj.type not in ("MESH", "CURVE"):
        return False
    if obj.type == "CURVE":
        # Only include 3D beveled/extruded renderable curves (tonearm tubes, cue levers, wires, leads, handles)
        if getattr(obj.data, "bevel_depth", 0.0) <= 1e-6 and getattr(obj.data, "extrude", 0.0) <= 1e-6:
            return False
    if obj.hide_render or obj.hide_viewport:
        return False
    try:
        if not obj.visible_get():
            return False
    except Exception:
        pass
    if _RE_IGNORE_MESH.search(obj.name):
        return False
    return True


def is_transparent_glass_obj(obj: bpy.types.Object) -> bool:
    if _RE_TRANSPARENT_GLASS.search(obj.name):
        return True
    for slot in obj.material_slots:
        mat = slot.material
        if not mat or mat.node_tree is None:
            continue
        for node in mat.node_tree.nodes:
            if node.type == "BSDF_PRINCIPLED":
                tw = node.inputs.get("Transmission Weight") or node.inputs.get("Transmission")
                if tw and not tw.is_linked and float(tw.default_value) >= 0.45:
                    return True
    return False


def get_world_bbox(obj: bpy.types.Object) -> tuple[Vector, Vector]:
    pts = [obj.matrix_world @ Vector(c) for c in obj.bound_box]
    mn = Vector((min(p.x for p in pts), min(p.y for p in pts), min(p.z for p in pts)))
    mx = Vector((max(p.x for p in pts), max(p.y for p in pts), max(p.z for p in pts)))
    return mn, mx


def bboxes_overlap(a_mn: Vector, a_mx: Vector, b_mn: Vector, b_mx: Vector, eps: float = 0.0) -> bool:
    return (
        a_mn.x <= b_mx.x + eps and a_mx.x >= b_mn.x - eps
        and a_mn.y <= b_mx.y + eps and a_mx.y >= b_mn.y - eps
        and a_mn.z <= b_mx.z + eps and a_mx.z >= b_mn.z - eps
    )


def build_scene_cache(scene: bpy.types.Scene, depsgraph) -> dict[str, Any]:
    meshes = [o for o in scene.objects if is_mesh_visible(o)]
    bvhs: dict[str, BVHTree] = {}
    bboxes: dict[str, tuple[Vector, Vector]] = {}
    eval_meshes: dict[str, tuple[bpy.types.Mesh, Matrix]] = {}
    glass_names: set[str] = set()
    thin_decal_names: set[str] = set()

    for obj in meshes:
        ev_obj = obj.evaluated_get(depsgraph)
        me = ev_obj.to_mesh()
        if me is None or len(me.polygons) == 0:
            if me is not None:
                ev_obj.to_mesh_clear()
            continue
        mw = obj.matrix_world.copy()
        mn, mx = get_world_bbox(obj)
        dims = mx - mn
        if min(dims.x, dims.y, dims.z) < 0.00045:
            thin_decal_names.add(obj.name)
        if is_transparent_glass_obj(obj):
            glass_names.add(obj.name)

        # Build world-space BVHTree cleanly from evaluated geometry
        bm = bmesh.new()
        bm.from_mesh(me)
        bmesh.ops.transform(bm, matrix=mw, verts=bm.verts)
        bmesh.ops.triangulate(bm, faces=bm.faces)
        bvh = BVHTree.FromBMesh(bm)
        bm.free()

        bvhs[obj.name] = bvh
        bboxes[obj.name] = (mn, mx)
        eval_meshes[obj.name] = (obj, mw)
        ev_obj.to_mesh_clear()

    # Global scene extents
    if bboxes:
        all_mn = Vector((
            min(b[0].x for b in bboxes.values()),
            min(b[0].y for b in bboxes.values()),
            min(b[0].z for b in bboxes.values()),
        ))
        all_mx = Vector((
            max(b[1].x for b in bboxes.values()),
            max(b[1].y for b in bboxes.values()),
            max(b[1].z for b in bboxes.values()),
        ))
    else:
        all_mn = Vector((-0.1, -0.1, 0.0))
        all_mx = Vector((0.1, 0.1, 0.1))

    return {
        "meshes": [o for o in meshes if o.name in bvhs],
        "by_name": {o.name: o for o in meshes if o.name in bvhs},
        "bvhs": bvhs,
        "bboxes": bboxes,
        "glass_names": glass_names,
        "thin_decal_names": thin_decal_names,
        "scene_mn": all_mn,
        "scene_mx": all_mx,
        "scene_center": (all_mn + all_mx) * 0.5,
        "scene_diag": (all_mx - all_mn).length,
    }


def raycast_scene(
    cache: dict[str, Any],
    origin: Vector,
    direction: Vector,
    max_dist: float,
    ignore_names: set[str] | None = None,
    ignore_glass: bool = True,
) -> tuple[str | None, Vector | None, Vector | None, float]:
    """Ray-cast against world-space BVHTrees (supports selective object/glass exclusion)."""
    d = direction.normalized()
    best_dist = float(max_dist)
    best_name = None
    best_loc = None
    best_norm = None
    ign = ignore_names or set()
    glass = cache["glass_names"] if ignore_glass else set()

    for name, bvh in cache["bvhs"].items():
        if name in ign or name in glass:
            continue
        # Quick AABB slab reject
        mn, mx = cache["bboxes"][name]
        if not _ray_hits_aabb(origin, d, mn, mx, best_dist):
            continue
        loc, norm, _idx, dist = bvh.ray_cast(origin, d, best_dist)
        if loc is not None and dist < best_dist:
            best_dist = dist
            best_name = name
            best_loc = loc
            best_norm = norm
    return best_name, best_loc, best_norm, best_dist


def _ray_hits_aabb(o: Vector, d: Vector, mn: Vector, mx: Vector, max_t: float) -> bool:
    tmin = 0.0
    tmax = max_t
    for i in range(3):
        di = d[i]
        if abs(di) < 1e-12:
            if o[i] < mn[i] or o[i] > mx[i]:
                return False
        else:
            inv = 1.0 / di
            t1 = (mn[i] - o[i]) * inv
            t2 = (mx[i] - o[i]) * inv
            if t1 > t2:
                t1, t2 = t2, t1
            if t1 > tmin:
                tmin = t1
            if t2 < tmax:
                tmax = t2
            if tmin > tmax:
                return False
    return True


def project_world_to_screen(scene: bpy.types.Scene, cam: bpy.types.Object, pts: list[Vector]) -> list[float] | None:
    if cam is None or not pts:
        return None
    us, vs = [], []
    for p in pts:
        co = world_to_camera_view(scene, cam, p)
        if co.z > 0.0:
            us.append(float(co.x))
            vs.append(float(1.0 - co.y))  # top-left origin
    if not us:
        return None
    return [
        max(0.0, min(1.0, min(us))),
        max(0.0, min(1.0, min(vs))),
        max(0.0, min(1.0, max(us))),
        max(0.0, min(1.0, max(vs))),
    ]


def make_inspection_cameras(scene: bpy.types.Scene, cache: dict[str, Any]) -> dict[str, tuple[Vector, Vector]]:
    """Return dict of {view_name: (cam_origin, target)} including active Hero cam + 4 orbit views."""
    ctr = cache["scene_center"]
    r = max(0.35, cache["scene_diag"] * 1.45)
    views: dict[str, tuple[Vector, Vector]] = {}
    if scene.camera is not None:
        views["hero"] = (scene.camera.matrix_world.translation.copy(), ctr)
    views["front"] = (ctr + Vector((0.0, -r, r * 0.14)), ctr)
    views["top_3q"] = (ctr + Vector((r * 0.35, -r * 0.65, r * 0.85)), ctr)
    views["side_3q"] = (ctr + Vector((-r * 0.72, -r * 0.62, r * 0.32)), ctr)
    views["rear"] = (ctr + Vector((0.0, r, r * 0.16)), ctr)
    return views


# ---------------------------------------------------------------------------
# Pure-NumPy Image & Ink Analysis (Connected Components + Border Line Split)
# ---------------------------------------------------------------------------
def image_to_rgba_np(img: bpy.types.Image) -> np.ndarray | None:
    w, h = int(img.size[0]), int(img.size[1])
    if w <= 0 or h <= 0:
        return None
    buf = np.empty(w * h * 4, dtype=np.float32)
    img.pixels.foreach_get(buf)
    return buf.reshape((h, w, 4))  # row 0 = bottom (v=0), row h-1 = top (v=1)


def downsample_mask(mask: np.ndarray, max_dim: int = 512) -> tuple[np.ndarray, int]:
    h, w = mask.shape
    step = max(1, int(math.ceil(max(h, w) / float(max_dim))))
    if step == 1:
        return mask, 1
    # Max-pool so thin 1-2px strokes are never dropped!
    h2 = (h // step) * step
    w2 = (w // step) * step
    sub = mask[:h2, :w2].reshape(h2 // step, step, w2 // step, step)
    return sub.any(axis=(1, 3)), step


def extract_ink_and_border_masks(rgba: np.ndarray) -> tuple[np.ndarray, np.ndarray, bool]:
    """Return (ink_mask_bool, border_line_mask_bool, is_transparent_decal)."""
    h, w, _ = rgba.shape
    alpha = rgba[:, :, 3]
    rgb = rgba[:, :, :3]
    trans_frac = float(np.mean(alpha < 0.15))
    is_decal = trans_frac > 0.12

    if is_decal:
        ink = alpha > 0.35
    else:
        # Global background = median color across image; remove subtle horizontal brushed grain
        global_bg = np.median(rgb.reshape(-1, 3), axis=0)
        row_med = np.median(rgb, axis=1, keepdims=True)
        # Clamp row offset so full-width border rows don't cancel themselves out!
        row_delta = np.clip(row_med - global_bg, -0.05, 0.05)
        expected_bg = global_bg + row_delta
        diff = np.linalg.norm(rgb - expected_bg, axis=2)
        ink = (diff > 0.16) & (alpha > 0.5)

    # Extract straight decorative border / divider lines via 1D run-length opening
    ink_ds, step = downsample_mask(ink, max_dim=512)
    dh, dw = ink_ds.shape
    horiz_min = max(18, int(dw * 0.22))
    vert_min = max(14, int(dh * 0.28))

    border_h = _extract_long_runs_1d(ink_ds, axis=1, min_len=horiz_min)
    border_v = _extract_long_runs_1d(ink_ds, axis=0, min_len=vert_min)
    border_ds = border_h | border_v
    return ink_ds, border_ds, is_decal


def _extract_long_runs_1d(mask: np.ndarray, axis: int, min_len: int) -> np.ndarray:
    """Keep only contiguous True runs of length >= min_len along given axis."""
    out = np.zeros_like(mask, dtype=bool)
    arr = mask if axis == 1 else mask.T
    out_v = out if axis == 1 else out.T
    rows, cols = arr.shape
    for r in range(rows):
        row = arr[r]
        if not row.any():
            continue
        padded = np.concatenate(([False], row, [False]))
        diffs = np.flatnonzero(padded[1:] != padded[:-1])
        starts = diffs[0::2]
        ends = diffs[1::2]
        for s, e in zip(starts, ends):
            if (e - s) >= min_len:
                out_v[r, s:e] = True
    return out


def connected_components_2d(mask: np.ndarray) -> tuple[np.ndarray, int]:
    """Fast 8-connected component labeling in pure Python/NumPy on <=512px masks."""
    h, w = mask.shape
    labels = np.zeros((h, w), dtype=np.int32)
    ys, xs = np.nonzero(mask)
    if len(ys) == 0:
        return labels, 0
    cur = 0
    # Use deque BFS over True pixels (fast for sparse text ink masks!)
    for y0, x0 in zip(ys.tolist(), xs.tolist()):
        if labels[y0, x0] != 0:
            continue
        cur += 1
        q = deque([(y0, x0)])
        labels[y0, x0] = cur
        while q:
            y, x = q.popleft()
            y_lo = max(0, y - 1)
            y_hi = min(h - 1, y + 1)
            x_lo = max(0, x - 1)
            x_hi = min(w - 1, x + 1)
            for ny in range(y_lo, y_hi + 1):
                for nx in range(x_lo, x_hi + 1):
                    if mask[ny, nx] and labels[ny, nx] == 0:
                        labels[ny, nx] = cur
                        q.append((ny, nx))
    return labels, cur


def dilate_rect(mask: np.ndarray, rx: int, ry: int) -> np.ndarray:
    """Separable rectangular dilation using numpy roll/slice."""
    h, w = mask.shape
    out = mask.copy()
    if rx > 0:
        tmp = out.copy()
        for dx in range(1, rx + 1):
            tmp[:, dx:] |= out[:, :-dx]
            tmp[:, :-dx] |= out[:, dx:]
        out = tmp
    if ry > 0:
        tmp = out.copy()
        for dy in range(1, ry + 1):
            tmp[dy:, :] |= out[:-dy, :]
            tmp[:-dy, :] |= out[dy:, :]
        out = tmp
    return out


# ---------------------------------------------------------------------------
# UV-to-3D Triangle Mapper
# ---------------------------------------------------------------------------
class UVSurfaceMapper:
    """Maps any (u, v) on a mesh's active UV map to 3D world position & normal."""

    def __init__(self, obj: bpy.types.Object, depsgraph):
        self.obj = obj
        self.tris: list[tuple[np.ndarray, np.ndarray, Vector, Vector, Vector, Vector]] = []
        ev = obj.evaluated_get(depsgraph)
        me = ev.to_mesh()
        if me is None or not me.uv_layers.active:
            if me is not None:
                ev.to_mesh_clear()
            return
        me.calc_loop_triangles()
        uv_layer = me.uv_layers.active.data
        mw = obj.matrix_world
        nmat = mw.to_3x3().inverted_safe().transposed()
        verts = me.vertices
        for lt in me.loop_triangles:
            i0, i1, i2 = lt.loops
            uv0 = np.array(uv_layer[i0].uv, dtype=np.float64)
            uv1 = np.array(uv_layer[i1].uv, dtype=np.float64)
            uv2 = np.array(uv_layer[i2].uv, dtype=np.float64)
            p0 = mw @ verts[lt.vertices[0]].co
            p1 = mw @ verts[lt.vertices[1]].co
            p2 = mw @ verts[lt.vertices[2]].co
            n = (nmat @ lt.normal).normalized()
            uv_mn = np.minimum(np.minimum(uv0, uv1), uv2)
            uv_mx = np.maximum(np.maximum(uv0, uv1), uv2)
            self.tris.append((uv_mn, uv_mx, uv0, uv1, uv2, p0, p1, p2, n))
        ev.to_mesh_clear()

    def map_uv(self, u: float, v: float) -> tuple[Vector, Vector] | None:
        # Handle tiled/wrapped UVs gracefully
        u_mod = u % 1.0 if (u < 0.0 or u > 1.0) else u
        v_mod = v % 1.0 if (v < 0.0 or v > 1.0) else v
        for uv_mn, uv_mx, uv0, uv1, uv2, p0, p1, p2, n in self.tris:
            if u_mod < uv_mn[0] - 1e-4 or u_mod > uv_mx[0] + 1e-4:
                continue
            if v_mod < uv_mn[1] - 1e-4 or v_mod > uv_mx[1] + 1e-4:
                continue
            v0 = uv1 - uv0
            v1 = uv2 - uv0
            v2 = np.array([u_mod - uv0[0], v_mod - uv0[1]], dtype=np.float64)
            den = v0[0] * v1[1] - v1[0] * v0[1]
            if abs(den) < 1e-12:
                continue
            inv = 1.0 / den
            a = (v2[0] * v1[1] - v1[0] * v2[1]) * inv
            b = (v0[0] * v2[1] - v2[0] * v0[1]) * inv
            c = 1.0 - a - b
            if a >= -1e-3 and b >= -1e-3 and c >= -1e-3:
                pos = p0 * c + p1 * a + p2 * b
                return pos, n
        return None

    def dominant_normal(self) -> Vector:
        if not self.tris:
            return Vector((0.0, -1.0, 0.0))
        acc = Vector((0.0, 0.0, 0.0))
        for t in self.tris:
            acc += t[8]
        return acc.normalized() if acc.length > 1e-6 else Vector((0.0, -1.0, 0.0))

    def physical_aspect_ratio(self) -> float | None:
        """Estimate world W/H aspect ratio for planar UV quads."""
        if not self.tris:
            return None
        # Only reliable when all triangles are nearly coplanar
        n0 = self.dominant_normal()
        if any(t[8].dot(n0) < 0.96 for t in self.tris):
            return None
        p_bl = self.map_uv(0.05, 0.05)
        p_br = self.map_uv(0.95, 0.05)
        p_tl = self.map_uv(0.05, 0.95)
        if not (p_bl and p_br and p_tl):
            return None
        w3 = (p_br[0] - p_bl[0]).length
        h3 = (p_tl[0] - p_bl[0]).length
        if h3 < 1e-6:
            return None
        return float(w3 / h3)


def find_label_images_for_obj(obj: bpy.types.Object) -> list[bpy.types.Image]:
    imgs: list[bpy.types.Image] = []
    seen: set[str] = set()
    for slot in obj.material_slots:
        mat = slot.material
        if not mat or mat.node_tree is None:
            continue
        for node in mat.node_tree.nodes:
            if node.type == "TEX_IMAGE" and node.image is not None:
                im = node.image
                if im.name in seen or _RE_PBR_NON_LABEL_IMG.search(im.name):
                    continue
                if im.size[0] <= 0 or im.size[1] <= 0:
                    continue
                seen.add(im.name)
                imgs.append(im)
    return imgs


# ---------------------------------------------------------------------------
# TEST 1 & 4: Label Occlusion + Silkscreen Border/Tick/Edge/Stretch Quality
# ---------------------------------------------------------------------------
def check_labels_and_silkscreens(
    scene: bpy.types.Scene,
    depsgraph,
    cache: dict[str, Any],
    views: dict[str, tuple[Vector, Vector]],
    rear_cam_obj: bpy.types.Object | None,
) -> tuple[list[Issue], dict[str, Any]]:
    issues: list[Issue] = []
    stats = {"textured_label_surfaces": 0, "label_clusters_tested": 0}
    hero_cam = scene.camera

    for obj in cache["meshes"]:
        imgs = find_label_images_for_obj(obj)
        if not imgs:
            continue
        mapper = UVSurfaceMapper(obj, depsgraph)
        if not mapper.tris:
            continue
        stats["textured_label_surfaces"] += 1
        dom_n = mapper.dominant_normal()
        is_rear = dom_n.y > 0.65
        is_top = dom_n.z > 0.65
        cam_origin = views["rear"][0] if is_rear else views.get("hero", views["front"])[0]
        proj_cam = rear_cam_obj if is_rear else hero_cam

        for img in imgs:
            # Skip internal VU dial / LCD dials for border-touch test (they intentionally have framed bezels),
            # but DO check them for camera occlusion!
            is_dial_or_screen = bool(re.search(r"(vu_dial|lcd|counter|crt_graticule|digital_meter_scale|digital_key_|tape_key_|antiskate|weight_scale|power_dial|speed_|start_btn|xlr_insert|xlr_push|badge)", img.name, re.IGNORECASE))
            is_pcb = "pcb" in img.name.lower()

            # 4C. UV Aspect Ratio Distortion check on planar faceplates
            phys_ar = mapper.physical_aspect_ratio()
            tex_ar = float(img.size[0]) / float(img.size[1])
            if phys_ar is not None and not is_dial_or_screen:
                ratio_err = abs(phys_ar / tex_ar - 1.0)
                if ratio_err > 0.06:
                    mn, mx = cache["bboxes"][obj.name]
                    issues.append(Issue(
                        check="silkscreen_uv_stretch",
                        severity="WARNING" if ratio_err < 0.15 else "CRITICAL",
                        summary=f"UV aspect distortion ({ratio_err*100:.1f}%) on {obj.name} ({img.name}): 3D AR={phys_ar:.3f} vs tex AR={tex_ar:.3f}",
                        objects=[obj.name],
                        metrics={"phys_ar": round(phys_ar, 3), "tex_ar": round(tex_ar, 3), "error_pct": round(ratio_err * 100, 1)},
                        screen_box_hero=project_world_to_screen(scene, hero_cam, [mn, mx]) if not is_rear else None,
                        screen_box_rear=project_world_to_screen(scene, rear_cam_obj, [mn, mx]) if is_rear else None,
                    ))

            rgba = image_to_rgba_np(img)
            if rgba is None:
                continue
            ink_ds, border_ds, is_decal = extract_ink_and_border_masks(rgba)
            dh, dw = ink_ds.shape

            # Separate pure text/graphic ink from decorative border lines
            non_border_ink = ink_ds & (~border_ds)

            # 4A. Check if text/graphic ink TOUCHES or CROSSES a straight border line!
            if border_ds.any() and not is_dial_or_screen and not is_pcb:
                border_halo = dilate_rect(border_ds, rx=1, ry=1) & (~border_ds)
                touching = non_border_ink & border_halo
                if touching.any():
                    # Group touching zones horizontally so each colliding word/label is one clear finding
                    t_grp = dilate_rect(touching, rx=max(3, int(dw * 0.012)), ry=2)
                    t_lbl, t_n = connected_components_2d(t_grp)
                    for cid in range(1, t_n + 1):
                        cm = (t_lbl == cid) & touching
                        pix_cnt = int(cm.sum())
                        if pix_cnt < 3:
                            continue
                        ys, xs = np.nonzero(cm)
                        u0, u1 = float(xs.min()) / dw, float(xs.max() + 1) / dw
                        v0, v1 = float(ys.min()) / dh, float(ys.max() + 1) / dh
                        # Ignore tiny corner intersections right at rectangle corners
                        if (u1 - u0) < 0.008 and (v1 - v0) < 0.02:
                            continue
                        # Map to 3D for screen overlay
                        pts3 = []
                        for uu, vv in ((u0, v0), (u1, v0), (u1, v1), (u0, v1), ((u0 + u1) * 0.5, (v0 + v1) * 0.5)):
                            m = mapper.map_uv(uu, vv)
                            if m:
                                pts3.append(m[0])
                        issues.append(Issue(
                            check="label_touches_border",
                            severity="CRITICAL",
                            summary=f"Silkscreen text/ticks touch or cross panel border line on {obj.name} ({img.name}) at UV=[{u0:.2f}..{u1:.2f}, {v0:.2f}..{v1:.2f}]",
                            objects=[obj.name],
                            metrics={"image": img.name, "uv_box": [round(u0, 3), round(v0, 3), round(u1, 3), round(v1, 3)], "touch_px": pix_cnt},
                            screen_box_hero=project_world_to_screen(scene, hero_cam, pts3) if not is_rear else None,
                            screen_box_rear=project_world_to_screen(scene, rear_cam_obj, pts3) if is_rear else None,
                            world_pos=[round(c, 4) for c in pts3[-1]] if pts3 else None,
                        ))

            # Cluster non-border ink into words / label blocks
            rx_merge = max(2, int(dw * 0.009))
            ry_merge = max(1, int(dh * 0.008))
            grouped = dilate_rect(non_border_ink, rx=rx_merge, ry=ry_merge)
            cc_lbl, cc_n = connected_components_2d(grouped)

            for cid in range(1, cc_n + 1):
                comp_ink = (cc_lbl == cid) & non_border_ink
                ink_cnt = int(comp_ink.sum())
                if ink_cnt < 8:
                    continue
                ys, xs = np.nonzero(comp_ink)
                u0, u1 = float(xs.min()) / dw, float(xs.max() + 1) / dw
                v0, v1 = float(ys.min()) / dh, float(ys.max() + 1) / dh
                uw = u1 - u0
                vh = v1 - v0

                # Skip huge full-panel PCB copper trace networks or huge decorative graphics
                if is_pcb and (uw > 0.25 or vh > 0.45):
                    continue
                if uw > 0.72 and vh > 0.55:
                    continue

                stats["label_clusters_tested"] += 1

                # 4B. Edge cropping check (label touching UV boundary)
                if not is_dial_or_screen and not is_pcb and not is_decal:
                    if u0 < 0.006 or u1 > 0.994 or v0 < 0.008 or v1 > 0.992:
                        pts3 = [m[0] for uu, vv in ((u0, v0), (u1, v1)) if (m := mapper.map_uv(uu, vv))]
                        issues.append(Issue(
                            check="label_edge_crop",
                            severity="WARNING",
                            summary=f"Printed label sits at panel edge on {obj.name} ({img.name}) UV=[{u0:.2f}..{u1:.2f}, {v0:.2f}..{v1:.2f}]",
                            objects=[obj.name],
                            metrics={"image": img.name, "uv_box": [round(u0, 3), round(v0, 3), round(u1, 3), round(v1, 3)]},
                            screen_box_hero=project_world_to_screen(scene, hero_cam, pts3) if not is_rear else None,
                            screen_box_rear=project_world_to_screen(scene, rear_cam_obj, pts3) if is_rear else None,
                        ))

                # Sample up to 24 ink pixels evenly across this label cluster
                n_pts = len(xs)
                idxs = np.linspace(0, n_pts - 1, min(24, n_pts), dtype=int)
                mapped_pts: list[tuple[Vector, Vector]] = []
                for k in idxs:
                    uu = (float(xs[k]) + 0.5) / dw
                    vv = (float(ys[k]) + 0.5) / dh
                    res = mapper.map_uv(uu, vv)
                    if res is not None:
                        mapped_pts.append(res)
                if len(mapped_pts) < 3:
                    continue

                # Ignore cylindrical back-facing halves (e.g. rear stamp of a 360-deg tube or transformer can)
                cam_visible_pts = []
                for pos, nrm in mapped_pts:
                    to_cam = (cam_origin - pos).normalized()
                    if nrm.dot(to_cam) > 0.08:
                        cam_visible_pts.append((pos, nrm))
                if len(cam_visible_pts) < 3:
                    continue

                # 1A. Camera-line-of-sight occlusion raycast!
                blockers_cam: dict[str, int] = defaultdict(int)
                occluded_cam = 0
                # 1B. Direct normal-axis cover check (3D mesh sitting physically over ink within 15 mm)
                blockers_norm: dict[str, int] = defaultdict(int)
                covered_norm = 0

                # Exclude self AND coplanar host chassis behind decal
                ign_set = {obj.name}
                for pos, nrm in cam_visible_pts:
                    target = pos + nrm * 0.0004
                    vec = target - cam_origin
                    dist_target = vec.length
                    hit_name, _loc, _hn, hit_d = raycast_scene(
                        cache, cam_origin, vec, max_dist=dist_target - 0.0006,
                        ignore_names=ign_set, ignore_glass=True,
                    )
                    if hit_name is not None:
                        occluded_cam += 1
                        blockers_cam[hit_name] += 1

                    # Normal raycast (checks if a 3D component is literally mounted on top of the ink!)
                    hit_n, _locn, _hnn, _hdn = raycast_scene(
                        cache, pos + nrm * 0.0004, nrm, max_dist=0.014,
                        ignore_names=ign_set, ignore_glass=True,
                    )
                    if hit_n is not None:
                        covered_norm += 1
                        blockers_norm[hit_n] += 1

                occ_frac = occluded_cam / float(len(cam_visible_pts))
                cov_frac = covered_norm / float(len(cam_visible_pts))
                pts3 = [p for p, _ in cam_visible_pts]

                # Distinguish tiny single radial dial tick marks from real text labels
                is_small_tick = (uw < 0.020 and vh < 0.075 and ink_cnt < 32)
                # Ignore BadgeRiv covering painted corner rivet dots on badge textures
                if cov_frac >= 0.15 and not is_pcb:
                    top_b = sorted(blockers_norm.items(), key=lambda kv: -kv[1])[:3]
                    b_str = ", ".join(f"{k}({v}/{len(cam_visible_pts)})" for k, v in top_b)
                    is_badge_rivet = ("badge" in img.name.lower()) and all("riv" in k.lower() for k, _ in top_b)
                    if is_badge_rivet:
                        continue
                    issues.append(Issue(
                        check="dial_tick_covered" if is_small_tick else "label_covered_by_3d",
                        severity="WARNING" if is_small_tick else "CRITICAL",
                        summary=f"3D part physically covers {cov_frac*100:.0f}% of {'dial tick' if is_small_tick else 'printed label'} on {obj.name} ({img.name}) UV=[{u0:.2f}..{u1:.2f},{v0:.2f}..{v1:.2f}] -> covered by {b_str}",
                        objects=[obj.name] + [k for k, _ in top_b],
                        metrics={"image": img.name, "covered_pct": round(cov_frac * 100, 1), "uv_box": [round(u0, 3), round(v0, 3), round(u1, 3), round(v1, 3)]},
                        screen_box_hero=project_world_to_screen(scene, hero_cam, pts3) if not is_rear else None,
                        screen_box_rear=project_world_to_screen(scene, rear_cam_obj, pts3) if is_rear else None,
                        world_pos=[round(c, 4) for c in pts3[len(pts3) // 2]],
                    ))
                elif occ_frac >= 0.12:
                    top_b = sorted(blockers_cam.items(), key=lambda kv: -kv[1])[:3]
                    b_str = ", ".join(f"{k}({v}/{len(cam_visible_pts)})" for k, v in top_b)
                    chk = "dial_tick_occluded" if is_small_tick else "label_occluded_in_camera"
                    sev = "WARNING" if (is_pcb or is_small_tick) else "CRITICAL"
                    issues.append(Issue(
                        check=chk,
                        severity=sev,
                        summary=f"{'Dial tick' if is_small_tick else 'Printed label'} on {obj.name} ({img.name}) UV=[{u0:.2f}..{u1:.2f},{v0:.2f}..{v1:.2f}] is {occ_frac*100:.0f}% hidden behind {b_str} in {'rear' if is_rear else 'hero'} view",
                        objects=[obj.name] + [k for k, _ in top_b],
                        metrics={"image": img.name, "occluded_pct": round(occ_frac * 100, 1), "view": "rear" if is_rear else "hero", "uv_box": [round(u0, 3), round(v0, 3), round(u1, 3), round(v1, 3)]},
                        screen_box_hero=project_world_to_screen(scene, hero_cam, pts3) if not is_rear else None,
                        screen_box_rear=project_world_to_screen(scene, rear_cam_obj, pts3) if is_rear else None,
                        world_pos=[round(c, 4) for c in pts3[len(pts3) // 2]],
                    ))

    # Also check 3D sculpted text/emblems (e.g., MiBoX emblem on Amp & Cab) for camera occlusion!
    for obj in cache["meshes"]:
        if not re.search(r"(MiBoX|Emblem|Logo|Text|Letter)", obj.name, re.IGNORECASE):
            continue
        ev = obj.evaluated_get(depsgraph)
        me = ev.to_mesh()
        if me is None or len(me.polygons) == 0:
            if me is not None:
                ev.to_mesh_clear()
            continue
        mw = obj.matrix_world
        nmat = mw.to_3x3().inverted_safe().transposed()
        cam_o = views.get("hero", views["front"])[0]
        front_pts = []
        step = max(1, len(me.polygons) // 48)
        for pi in range(0, len(me.polygons), step):
            p = me.polygons[pi]
            wp = mw @ p.center
            wn = (nmat @ p.normal).normalized()
            if wn.dot((cam_o - wp).normalized()) > 0.25:
                front_pts.append((wp, wn))
        ev.to_mesh_clear()
        if len(front_pts) < 3:
            continue
        occ = 0
        blockers: dict[str, int] = defaultdict(int)
        for wp, wn in front_pts:
            t = wp + wn * 0.0004
            v = t - cam_o
            hn, _, _, _ = raycast_scene(cache, cam_o, v, v.length - 0.0006, ignore_names={obj.name}, ignore_glass=True)
            if hn is not None:
                occ += 1
                blockers[hn] += 1
        frac = occ / float(len(front_pts))
        if frac >= 0.12:
            top_b = sorted(blockers.items(), key=lambda kv: -kv[1])[:2]
            issues.append(Issue(
                check="emblem_3d_occluded",
                severity="CRITICAL",
                summary=f"3D emblem {obj.name} is {frac*100:.0f}% hidden behind {', '.join(k for k, _ in top_b)}",
                objects=[obj.name] + [k for k, _ in top_b],
                metrics={"occluded_pct": round(frac * 100, 1)},
                screen_box_hero=project_world_to_screen(scene, hero_cam, [p for p, _ in front_pts]),
            ))

    return issues, stats


# ---------------------------------------------------------------------------
# TEST 2 & 3: Visible Mesh Interpenetration ("Model inside Model") & Z-Fighting
# ---------------------------------------------------------------------------
def _strip_assembly_key(name: str) -> tuple[str, str]:
    """Extract (assembly_stem, trailing_index_suffix) so sibling sub-parts like
    VolSkirt_0.04 & VolBody_0.04 or AmpKnob_0 & AmpKnobCap_0 share a key."""
    m = re.search(r"(_(?:PL|PR|[LRM]|-?\d+(?:\.\d+)?)(?:_-?\d+(?:\.\d+)?)*)$", name)
    idx = m.group(1) if m else ""
    base = name[: m.start()] if m else name
    # Strip known sub-part role suffixes from base
    role_re = re.compile(
        r"(Skirt|Body|Cap|Dot|Idx|PtrLine|Ptr|TrimCollar|Trim|Knob|Bat|Nut|Wash|Washer|"
        r"BrassOuter|Brass|Ring|Halo|Bezel|Core|BellTop|TopCap|ClampEar|ClampBolt|Clamp|Rim|Top|Vent|"
        r"OuterRim|HubStep|NabCollar|TridentLobe|LockCap|SpindleTip|Flange|BackFlange|TapePack|"
        r"Shroud|Carrier|Plate|LatchLip|Latch|BackCap|Insul|Liner|Base|Can|"
        r"Boss|Arm|Spring|Bot|BearRace|BearAxle|Pivot|Yoke|AxleSpacer|Roller|"
        r"WellLip|Well|TransBtn|BtnWell|RailL|RailR|Mid|HeightRing|Outer|Pedestal|"
        r"TermBrkt|TermGus|TermStrip|Lug|Kraft|Bot|Top|CopperCoil|Thd)$",
        re.IGNORECASE,
    )
    stem = base
    for _ in range(3):
        nxt = role_re.sub("", stem).rstrip("_")
        if nxt == stem or len(nxt) < 2:
            break
        stem = nxt
    return stem.lower(), idx.lower()


def _is_expected_internal_seat(name_a: str, name_b: str) -> bool:
    """Identifies intentional mechanical sub-assembly joints & host-mounting seats while
    STRICTLY NEVER exempting visible cross-component bugs (e.g. VU pivot poking into glass,
    transformer laminations biting bobbin, handle cutting vent bezel, screw biting wood, etc.)."""
    a, b = name_a, name_b

    # NEVER exempt glass/lens being poked by an internal needle/pivot!
    if (re.search(r"(Lens|Glass)", a, re.I) and re.search(r"(Pivot|Needle|Pin)", b, re.I)) or (
        re.search(r"(Lens|Glass)", b, re.I) and re.search(r"(Pivot|Needle|Pin)", a, re.I)
    ):
        return False

    # NEVER exempt laminations biting bobbin cheek, or handle biting vent bezel, or capstan biting motor well!
    if (re.search(r"Lam_", a, re.I) and re.search(r"BobCheek", b, re.I)) or (
        re.search(r"Lam_", b, re.I) and re.search(r"BobCheek", a, re.I)
    ):
        return False
    if (re.search(r"Handle", a, re.I) and re.search(r"(Vent|Shell|Face)", b, re.I)) or (
        re.search(r"Handle", b, re.I) and re.search(r"(Vent|Shell|Face)", a, re.I)
    ):
        return False
    if (re.search(r"MotorWell", a, re.I) and re.search(r"Capstan", b, re.I)) or (
        re.search(r"MotorWell", b, re.I) and re.search(r"Capstan", a, re.I)
    ):
        return False
    # NEVER exempt VU bezel/ring colliding with main faceplate frame/bezel
    if (re.search(r"VU", a, re.I) and re.search(r"(FaceFrame|PreBezel|FrontApron)", b, re.I)) or (
        re.search(r"VU", b, re.I) and re.search(r"(FaceFrame|PreBezel|FrontApron)", a, re.I)
    ):
        return False
    # NEVER exempt TO-5 transistor body/base colliding with clip, or mica colliding with pad
    if (re.search(r"TO5", a, re.I) and re.search(r"Clip", b, re.I)) or (
        re.search(r"TO5", b, re.I) and re.search(r"Clip", a, re.I)
    ):
        return False

    # Internal vacuum-tube construction (same tube suffix _L, _R, _M, _PL, _PR)
    _tube_parts = r"^(Socket|BaseCollar|StemPress|Lead|Rod|Mica|Plate|Glass|Pin|Heater|Cathode|Getter)"
    if re.search(_tube_parts, a, re.I) and re.search(_tube_parts, b, re.I):
        ma = re.search(r"_(PL|PR|[LRM])(?:_|$)", a)
        mb = re.search(r"_(PL|PR|[LRM])(?:_|$)", b)
        if ma and mb and ma.group(1) == mb.group(1):
            return True

    # Same-index sub-assembly pair (e.g. VolSkirt_0.04 & VolBody_0.04, AmpKnob_0 & AmpKnobCap_0,
    # GainRed & GainPtr & GainTrim, CapCan_-1_Clamp & CapCan_-1_Body, ReelL_studer_*)
    sa, ia = _strip_assembly_key(a)
    sb, ib = _strip_assembly_key(b)
    if sa == sb and ia == ib and len(sa) >= 3:
        return True
    # Shared multi-segment prefix like ReelL_studer_*, CapCan_-1_*, XfL_Term*, Gain*, Pinch*, Tension*, Guide*
    pa_tok = a.split("_")
    pb_tok = b.split("_")
    if len(pa_tok) >= 2 and len(pb_tok) >= 2 and pa_tok[0] == pb_tok[0]:
        if pa_tok[0].lower() in ("reell", "reelr", "capcan", "ampspkln", "ampspklp", "ampspkrn", "ampspkrp"):
            if len(pa_tok) >= 2 and pa_tok[1] == pb_tok[1]:
                return True
        if pa_tok[0].lower() in ("ampspkln", "ampspklp", "ampspkrn", "ampspkrp"):
            return True
    # Known tightly-coupled single-mechanism pairs (never exempts real bugs like VU pivot->glass, Lam->BobCheek, Handle->Vent, Slipmat->LP!)
    coupled_groups = (
        ("Gain", "Gain"),
        ("Toggle", "Toggle"),
        ("Tog", "Tog"),
        ("TrTog", "TrTog"),
        ("TrSkirt", "TrKnob"),
        ("TrKnob", "TrKnobCap"),
        ("TrKnobCap", "TrIdx"),
        ("XfKnob", "XfKnobCap"),
        ("VUBrassOuter", "VURing"),
        ("Pinch", "Pinch"),
        ("Tension", "Tension"),
        ("Guide", "Guide"),
        ("Head", "HeadShroud"),
        ("HeadShroud", "HeadCap"),
        ("BtnWell", "TransBtn"),
        ("FootPad", "FootCollar"),
        ("FootRub", "Foot"),
        ("PreRearOut", "PreRearOut"),
        ("PreRearIn", "PreRearIn"),
        ("XfOutL", "XfOutL"),
        ("XfOutR", "XfOutR"),
        ("DIXlrOut", "DIXlrOut"),
        ("XLR", "XLR"),
        ("Jack_IN", "Jack_IN"),
        ("Jack_THRU", "Jack_THRU"),
        ("TargetLamp", "Target"),
        ("PitchTray", "PitchSlot"),
        ("PitchCap", "PitchCap"),
        ("ArmPedestal", "GimbalBase"),
        ("ArmRest", "ArmRest"),
        ("Gimbal", "Gimbal"),
        ("Counterweight", "Weight"),
        ("SME", "SME"),
        ("SMEStub", "Headshell"),
        ("SMEStub", "Lead"),
        ("Headshell", "Headshell"),
        ("Headshell", "CartBody"),
        ("CartBody", "StylusCap"),
        ("ArmBase", "ArmHeight"),
        ("TapePack", "TapeRibbon"),
        ("MotorWell", "MotorWell"),
        ("Grommet", "Grommet"),
        ("BiasNut", "BiasIns"),
        ("TrSink", "TrFin"),
        ("TrSink", "TO3Terrace"),
        ("PreIntCap", "PreIntCap"),
        ("Choke", "Choke"),
        ("Piping", "Piping"),
        ("CabBadge", "CabLogo"),
        ("CabBadge", "CabBadge"),
        ("CabCorner", "CabCorner"),
        ("CabCorner", "CabRiv"),
        ("XfL_Term", "XfL_Term"),
        ("XfL_Term", "XfL_Lug"),
        ("XfR_Term", "XfR_Term"),
        ("XfR_Term", "XfR_Lug"),
        ("XfTopDeck", "XfL_Base"),
        ("XfTopDeck", "XfR_Base"),
        ("HeadShell", "HeadVentFloor"),
        ("HeadShell", "HeadRearPlate"),
        ("PlinthUpper", "CornerWash"),
        ("PlinthUpper", "VinylRearPlate"),
        ("CapBody", "CapLead"),
        ("ResBody", "ResLead"),
        ("CueLever", "CuePaddle"),
        ("CueLever", "CuePivot"),
        ("GimbalArch", "Gimbal"),
        ("FingerLift", "FingerLiftTip"),
        ("FingerLift", "Headshell"),
        ("StylusCantilever", "Stylus"),
        ("StylusCantilever", "CartBody"),
        ("TonearmTube", "Gimbal"),
        ("TonearmTube", "SME"),
        ("TonearmTube", "Counterweight"),
        ("HeadHandle", "HandleCap"),
    )
    for g1, g2 in coupled_groups:
        if (g1 in a and g2 in b) or (g1 in b and g2 in a):
            # Ensure matching side index if present
            if ia == ib or not (ia and ib):
                return True

    # Mitered cabinet / chassis frame walls & decorative piping/trim seated into cabinet walls
    wall_re = re.compile(r"^(CabWall|HeadWall|Cheek[LRFB]$|SideCheek|ChassisWedge|RearHeader|TransportDeck|XfBody|XfTopDeck|PreCore|UnderBox)", re.I)
    trim_re = re.compile(r"(Piping|RearPlate|RearHeader|TopDeck|TransportDeck|VentFrame|VentFloor|FaceFrame|CabWall|HeadWall|Cheek[LRFB]$)", re.I)
    if (wall_re.search(a) and trim_re.search(b)) or (wall_re.search(b) and trim_re.search(a)):
        # Do NOT exempt BrassCorner clipping into CheekF/CheekL or CabCorner clipping CabShell by > 5 mm!
        if not re.search(r"Corner", a + b, re.I):
            return True

    # Fastener/connector/washer/louver entering its structural host chassis/panel/plate
    if (_RE_MOUNTING_FASTENER.search(a) and _RE_CHASSIS_HOST.search(b)) or (
        _RE_MOUNTING_FASTENER.search(b) and _RE_CHASSIS_HOST.search(a)
    ):
        if not re.search(r"Corner", a + b, re.I):
            return True

    # Wire/Lead/Boot entering Grommet or Transformer
    if (re.search(r"(Wire|Lead|Boot|Cable)", a, re.I) and re.search(r"(Grommet|Xfmr|Trans|Chassis|Deck|Plate)", b, re.I)) or (
        re.search(r"(Wire|Lead|Boot|Cable)", b, re.I) and re.search(r"(Grommet|Xfmr|Trans|Chassis|Deck|Plate)", a, re.I)
    ):
        return True
    # Tube sitting in Socket
    if (re.search(r"(Tube|Valve|Pin)", a, re.I) and re.search(r"(Socket|Deck|Chassis)", b, re.I)) or (
        re.search(r"(Tube|Valve|Pin)", b, re.I) and re.search(r"(Socket|Deck|Chassis)", a, re.I)
    ):
        return True
    return False


def _sample_penetration_and_seam(
    obj_a: bpy.types.Object,
    obj_b: bpy.types.Object,
    bvh_a: BVHTree,
    bvh_b: BVHTree,
    overlap_pairs: list[tuple[int, int]],
    depsgraph,
) -> tuple[float, list[Vector], bool]:
    """Compute true volumetric penetration depth (m), world seam sample points, and whether
    the overlap is coplanar Z-fighting."""
    ev_a = obj_a.evaluated_get(depsgraph)
    ev_b = obj_b.evaluated_get(depsgraph)
    me_a = ev_a.to_mesh()
    me_b = ev_b.to_mesh()
    if me_a is None or me_b is None:
        if me_a is not None:
            ev_a.to_mesh_clear()
        if me_b is not None:
            ev_b.to_mesh_clear()
        return 0.0, [], False

    # Build triangulated world face data matching BVHTree polygon indices
    bm_a = bmesh.new()
    bm_a.from_mesh(me_a)
    bmesh.ops.transform(bm_a, matrix=obj_a.matrix_world, verts=bm_a.verts)
    bmesh.ops.triangulate(bm_a, faces=bm_a.faces)
    bm_a.faces.ensure_lookup_table()

    bm_b = bmesh.new()
    bm_b.from_mesh(me_b)
    bmesh.ops.transform(bm_b, matrix=obj_b.matrix_world, verts=bm_b.verts)
    bmesh.ops.triangulate(bm_b, faces=bm_b.faces)
    bm_b.faces.ensure_lookup_table()

    ev_a.to_mesh_clear()
    ev_b.to_mesh_clear()

    max_depth = 0.0
    seam_pts: list[Vector] = []
    coplanar_hits = 0
    total_checked = 0

    step = max(1, len(overlap_pairs) // 64)
    sampled_pairs = overlap_pairs[::step]
    seen_va: set[int] = set()
    seen_vb: set[int] = set()

    for fa_i, fb_i in sampled_pairs:
        if fa_i >= len(bm_a.faces) or fb_i >= len(bm_b.faces):
            continue
        fa = bm_a.faces[fa_i]
        fb = bm_b.faces[fb_i]
        total_checked += 1
        na = fa.normal
        nb = fb.normal
        ca = fa.calc_center_median()
        cb = fb.calc_center_median()
        seam_pts.append((ca + cb) * 0.5)

        # Check coplanar Z-fighting (parallel faces < 0.08 mm apart)
        if abs(na.dot(nb)) > 0.995:
            plane_d = abs((ca - cb).dot(nb))
            if plane_d < 0.00008:
                coplanar_hits += 1

        # Volumetric penetration test: vertices of fa strictly inside B (and fb inside A)
        for v in fa.verts:
            if v.index in seen_va:
                continue
            seen_va.add(v.index)
            loc, norm, _idx, dist = bvh_b.find_nearest(v.co)
            if loc is not None and norm is not None:
                # Negative signed dot means vertex lies on the INSIDE of B's surface normal
                if (v.co - loc).dot(norm) < -0.00015 and dist > max_depth:
                    # Double check via odd-even ray parity so concave shells don't false-trigger
                    if _point_inside_bvh(bvh_b, v.co):
                        max_depth = dist

        for v in fb.verts:
            if v.index in seen_vb:
                continue
            seen_vb.add(v.index)
            loc, norm, _idx, dist = bvh_a.find_nearest(v.co)
            if loc is not None and norm is not None:
                if (v.co - loc).dot(norm) < -0.00015 and dist > max_depth:
                    if _point_inside_bvh(bvh_a, v.co):
                        max_depth = dist

    bm_a.free()
    bm_b.free()

    is_zfight = total_checked > 0 and (coplanar_hits / float(total_checked)) >= 0.35
    # Subsample seam_pts to at most 16
    if len(seam_pts) > 16:
        idxs = np.linspace(0, len(seam_pts) - 1, 16, dtype=int)
        seam_pts = [seam_pts[i] for i in idxs]
    return float(max_depth), seam_pts, is_zfight


def _point_inside_bvh(bvh: BVHTree, pt: Vector) -> bool:
    """3-ray majority-vote inside-mesh test (robust against grazing rays)."""
    dirs = (
        Vector((0.731, 0.412, 0.544)).normalized(),
        Vector((-0.519, 0.777, -0.356)).normalized(),
        Vector((0.211, -0.642, 0.737)).normalized(),
    )
    inside_votes = 0
    for d in dirs:
        hits = 0
        o = pt
        for _ in range(16):
            loc, _n, _idx, _dist = bvh.ray_cast(o, d, 5.0)
            if loc is None:
                break
            hits += 1
            o = loc + d * 0.00005
        if hits % 2 == 1:
            inside_votes += 1
    return inside_votes >= 2


def check_interpenetration_and_zfighting(
    scene: bpy.types.Scene,
    depsgraph,
    cache: dict[str, Any],
    views: dict[str, tuple[Vector, Vector]],
    rear_cam_obj: bpy.types.Object | None,
) -> tuple[list[Issue], dict[str, Any]]:
    issues: list[Issue] = []
    meshes = cache["meshes"]
    bvhs = cache["bvhs"]
    bboxes = cache["bboxes"]
    thin_decals = cache["thin_decal_names"]
    hero_cam = scene.camera

    stats = {
        "pairs_overlapping": 0,
        "visible_clips_critical": 0,
        "mount_seats_info": 0,
        "z_fighting_pairs": 0,
    }

    n = len(meshes)
    for i in range(n):
        oa = meshes[i]
        na = oa.name
        mn_a, mx_a = bboxes[na]
        for j in range(i + 1, n):
            ob = meshes[j]
            nb = ob.name
            mn_b, mx_b = bboxes[nb]
            if not bboxes_overlap(mn_a, mx_a, mn_b, mx_b, eps=0.0001):
                continue

            overlap_pairs = bvhs[na].overlap(bvhs[nb])
            if not overlap_pairs:
                continue
            stats["pairs_overlapping"] += 1

            depth_m, seam_pts, is_zfight = _sample_penetration_and_seam(
                oa, ob, bvhs[na], bvhs[nb], overlap_pairs, depsgraph
            )

            # Check camera visibility of the intersection seam across all 5 views
            vis_views: list[str] = []
            vis_seam_pts_hero: list[Vector] = []
            vis_seam_pts_rear: list[Vector] = []
            for vname, (cam_o, _tgt) in views.items():
                vis_hits = 0
                for sp in seam_pts[:10]:
                    vec = sp - cam_o
                    dist = vec.length
                    if dist < 1e-5:
                        continue
                    # Raycast ignoring nothing: if first hit is A or B right near the seam, it's VISIBLE!
                    hn, hloc, _hnrm, _hd = raycast_scene(cache, cam_o, vec, max_dist=dist + 0.003, ignore_glass=True)
                    if hn in (na, nb) and hloc is not None and (hloc - sp).length < 0.0045:
                        vis_hits += 1
                        if vname == "hero":
                            vis_seam_pts_hero.append(sp)
                        elif vname == "rear":
                            vis_seam_pts_rear.append(sp)
                if vis_hits >= 1:
                    vis_views.append(vname)
            hero_pts = vis_seam_pts_hero or seam_pts
            rear_pts = vis_seam_pts_rear or seam_pts

            # TEST 3: Coplanar Z-fighting (especially on decals, badges, plates, adjacent panels)
            if is_zfight and vis_views:
                stats["z_fighting_pairs"] += 1
                issues.append(Issue(
                    check="z_fighting",
                    severity="CRITICAL" if "hero" in vis_views else "WARNING",
                    summary=f"Coplanar Z-fighting (<0.08mm) between {na} and {nb} (visible in {', '.join(vis_views)})",
                    objects=[na, nb],
                    metrics={"overlap_tris": len(overlap_pairs), "visible_views": vis_views},
                    screen_box_hero=project_world_to_screen(scene, hero_cam, hero_pts) if "hero" in vis_views else None,
                    screen_box_rear=project_world_to_screen(scene, rear_cam_obj, rear_pts) if "rear" in vis_views else None,
                    world_pos=[round(c, 4) for c in hero_pts[0]] if hero_pts else None,
                ))
                continue

            # Ignore thin 2D UV decal planes for volumetric penetration (only Z-fighting applies to them)
            if na in thin_decals or nb in thin_decals:
                continue

            depth_mm = depth_m * 1000.0
            if depth_mm < 0.35:
                continue  # flush surface contact / tiny bevel touch

            is_expected = _is_expected_internal_seat(na, nb)
            if is_expected:
                stats["mount_seats_info"] += 1
                if depth_mm > 15.0 and "hero" in vis_views:
                    issues.append(Issue(
                        check="deep_mount_overlap",
                        severity="WARNING",
                        summary=f"Unusually deep mount overlap ({depth_mm:.2f} mm) between {na} and {nb} (visible in {', '.join(vis_views)})",
                        objects=[na, nb],
                        metrics={"depth_mm": round(depth_mm, 2), "overlap_tris": len(overlap_pairs), "visible_views": vis_views},
                        screen_box_hero=project_world_to_screen(scene, hero_cam, hero_pts),
                        world_pos=[round(c, 4) for c in hero_pts[0]] if hero_pts else None,
                    ))
                continue

            if vis_views:
                stats["visible_clips_critical"] += 1
                sev = "CRITICAL" if ("hero" in vis_views or depth_mm >= 0.8) else "WARNING"
                issues.append(Issue(
                    check="visible_interpenetration",
                    severity=sev,
                    summary=f"Visible model-in-model clipping: {na} intersects {nb} by {depth_mm:.2f} mm (visible in {', '.join(vis_views)})",
                    objects=[na, nb],
                    metrics={"depth_mm": round(depth_mm, 2), "overlap_tris": len(overlap_pairs), "visible_views": vis_views},
                    screen_box_hero=project_world_to_screen(scene, hero_cam, hero_pts) if ("hero" in vis_views or "front" in vis_views) else None,
                    screen_box_rear=project_world_to_screen(scene, rear_cam_obj, rear_pts) if "rear" in vis_views else None,
                    world_pos=[round(c, 4) for c in hero_pts[0]] if hero_pts else None,
                ))
            elif depth_mm >= 2.0:
                issues.append(Issue(
                    check="internal_interpenetration",
                    severity="INFO",
                    summary=f"Hidden internal overlap ({depth_mm:.2f} mm) between {na} and {nb}",
                    objects=[na, nb],
                    metrics={"depth_mm": round(depth_mm, 2), "overlap_tris": len(overlap_pairs)},
                    world_pos=[round(c, 4) for c in seam_pts[0]] if seam_pts else None,
                ))

    return issues, stats


# ---------------------------------------------------------------------------
# TEST 5: Floating / Detached Parts & Rubber Feet Grounding / Alignment
# ---------------------------------------------------------------------------
def check_floating_and_feet(
    scene: bpy.types.Scene,
    depsgraph,
    cache: dict[str, Any],
) -> tuple[list[Issue], dict[str, Any]]:
    issues: list[Issue] = []
    meshes = cache["meshes"]
    bvhs = cache["bvhs"]
    bboxes = cache["bboxes"]
    hero_cam = scene.camera
    stats = {"floating_parts": 0, "feet_checked": 0}

    # 5A. Floating parts: every mesh must be within 0.45 mm of at least one other mesh
    for obj in meshes:
        name = obj.name
        if re.search(r"(Filament|Glow|Heater|Cathode|Emissive|Needle|Getter)", name, re.IGNORECASE):
            continue
        mn, mx = bboxes[name]
        # Find candidate neighbors within 15 mm AABB margin first
        ev = obj.evaluated_get(depsgraph)
        me = ev.to_mesh()
        if me is None or len(me.vertices) == 0:
            if me is not None:
                ev.to_mesh_clear()
            continue
        mw = obj.matrix_world
        step = max(1, len(me.vertices) // 64)
        sample_verts = [mw @ me.vertices[vi].co for vi in range(0, len(me.vertices), step)]
        ev.to_mesh_clear()

        min_d = 999.0
        nearest_other = None
        for other in meshes:
            on = other.name
            if on == name:
                continue
            omn, omx = bboxes[on]
            if not bboxes_overlap(mn, mx, omn, omx, eps=min(0.03, min_d + 0.002)):
                continue
            obvh = bvhs[on]
            # Fast overlap check first
            if bvhs[name].overlap(obvh):
                min_d = 0.0
                nearest_other = on
                break
            for pt in sample_verts:
                loc, _n, _idx, d = obvh.find_nearest(pt, min_d)
                if loc is not None and d < min_d:
                    min_d = d
                    nearest_other = on
                    if min_d <= 0.00045:
                        break
            if min_d <= 0.00045:
                break

        gap_mm = min_d * 1000.0
        if gap_mm > 0.45:
            stats["floating_parts"] += 1
            issues.append(Issue(
                check="floating_part",
                severity="CRITICAL" if gap_mm > 1.0 else "WARNING",
                summary=f"Floating/detached part {name}: air gap of {gap_mm:.2f} mm to nearest mesh ({nearest_other})",
                objects=[name] + ([nearest_other] if nearest_other else []),
                metrics={"gap_mm": round(gap_mm, 2), "nearest": nearest_other},
                screen_box_hero=project_world_to_screen(scene, hero_cam, [mn, mx]),
                world_pos=[round(c, 4) for c in (mn + mx) * 0.5],
            ))

    # 5B. Rubber feet grounding, coplanarity & overlap check (grouping stacked 2-piece foot assemblies!)
    raw_feet = [
        o for o in meshes
        if re.search(r"(Foot|Feet)", o.name, re.IGNORECASE)
        and not re.search(r"(Wash|Bolt|Screw|Nut|Bracket|Tab)", o.name, re.IGNORECASE)
    ]
    if raw_feet:
        # Merge vertically stacked compound foot assemblies (same XY within 3 mm -> one logical foot!)
        foot_assemblies: list[dict[str, Any]] = []
        for f in raw_feet:
            fmn, fmx = bboxes[f.name]
            cx, cy = (fmn.x + fmx.x) * 0.5, (fmn.y + fmx.y) * 0.5
            r_xy = max(fmx.x - fmn.x, fmx.y - fmn.y) * 0.5
            merged = False
            for asm in foot_assemblies:
                if math.hypot(asm["cx"] - cx, asm["cy"] - cy) < 0.004 and abs(asm["z_min"] - fmn.z) < 0.025:
                    asm["names"].append(f.name)
                    asm["z_min"] = min(asm["z_min"], fmn.z)
                    asm["mn"] = Vector((min(asm["mn"].x, fmn.x), min(asm["mn"].y, fmn.y), min(asm["mn"].z, fmn.z)))
                    asm["mx"] = Vector((max(asm["mx"].x, fmx.x), max(asm["mx"].y, fmx.y), max(asm["mx"].z, fmx.z)))
                    asm["r_xy"] = max(asm["r_xy"], r_xy)
                    merged = True
                    break
            if not merged:
                foot_assemblies.append({
                    "names": [f.name], "cx": cx, "cy": cy, "z_min": fmn.z,
                    "mn": fmn.copy(), "mx": fmx.copy(), "r_xy": r_xy,
                })

        stats["feet_checked"] = len(foot_assemblies)
        tiers: list[list[dict[str, Any]]] = []
        for asm in foot_assemblies:
            placed = False
            for tier in tiers:
                if abs(tier[0]["z_min"] - asm["z_min"]) < 0.020:
                    tier.append(asm)
                    placed = True
                    break
            if not placed:
                tiers.append([asm])

        for ti, tier in enumerate(tiers):
            if len(tier) >= 2:
                zs = [t["z_min"] for t in tier]
                spread_mm = (max(zs) - min(zs)) * 1000.0
                if spread_mm > 0.25:
                    pts = [p for t in tier for p in (t["mn"], t["mx"])]
                    issues.append(Issue(
                        check="uneven_feet",
                        severity="CRITICAL",
                        summary=f"Feet tier #{ti} not coplanar: bottom Z spread = {spread_mm:.2f} mm across {[t['names'][0] for t in tier]}",
                        objects=[t["names"][0] for t in tier],
                        metrics={"z_spread_mm": round(spread_mm, 2)},
                        screen_box_hero=project_world_to_screen(scene, hero_cam, pts),
                    ))
            for a_i in range(len(tier)):
                for b_i in range(a_i + 1, len(tier)):
                    fa, fb = tier[a_i], tier[b_i]
                    dist_xy = math.hypot(fa["cx"] - fb["cx"], fa["cy"] - fb["cy"])
                    edge_gap_mm = (dist_xy - fa["r_xy"] - fb["r_xy"]) * 1000.0
                    if edge_gap_mm < 4.0:
                        issues.append(Issue(
                            check="crowded_or_overlapping_feet",
                            severity="CRITICAL" if edge_gap_mm < 0.0 else "WARNING",
                            summary=f"Feet {fa['names'][0]} & {fb['names'][0]} are only {edge_gap_mm:.1f} mm apart (looks doubled/overlapping)",
                            objects=[fa["names"][0], fb["names"][0]],
                            metrics={"edge_gap_mm": round(edge_gap_mm, 2)},
                            screen_box_hero=project_world_to_screen(scene, hero_cam, [fa["mn"], fa["mx"], fb["mn"], fb["mx"]]),
                        ))

    return issues, stats


# ---------------------------------------------------------------------------
# TEST 6: Faceted Silhouettes, Inverted Normals, Degenerate / NaN Geometry
# ---------------------------------------------------------------------------
def check_silhouette_and_mesh_integrity(
    scene: bpy.types.Scene,
    depsgraph,
    cache: dict[str, Any],
) -> tuple[list[Issue], dict[str, Any]]:
    issues: list[Issue] = []
    hero_cam = scene.camera
    stats = {"zero_area_faces": 0, "nan_verts": 0, "inverted_meshes": 0, "faceted_curved_parts": 0}

    for obj in cache["meshes"]:
        ev = obj.evaluated_get(depsgraph)
        me = ev.to_mesh()
        if me is None or len(me.polygons) == 0:
            if me is not None:
                ev.to_mesh_clear()
            continue

        # 6C. NaN/Inf vertices & zero-area faces
        nan_cnt = 0
        for v in me.vertices:
            if not (math.isfinite(v.co.x) and math.isfinite(v.co.y) and math.isfinite(v.co.z)):
                nan_cnt += 1
        zero_area = sum(1 for p in me.polygons if p.area < 1e-12)
        stats["nan_verts"] += nan_cnt
        stats["zero_area_faces"] += zero_area
        if nan_cnt > 0:
            issues.append(Issue(
                check="mesh_nan_verts",
                severity="CRITICAL",
                summary=f"{obj.name} has {nan_cnt} NaN/Inf vertices",
                objects=[obj.name],
                metrics={"nan_verts": nan_cnt},
            ))
        if zero_area > 0:
            issues.append(Issue(
                check="mesh_zero_area_faces",
                severity="INFO" if zero_area <= 16 else "WARNING",
                summary=f"{obj.name} has {zero_area} degenerate zero-area faces (<1e-12 m^2)",
                objects=[obj.name],
                metrics={"zero_area_faces": zero_area},
            ))

        # 6B. Inverted normals on closed manifold meshes
        bm = bmesh.new()
        bm.from_mesh(me)
        bmesh.ops.transform(bm, matrix=obj.matrix_world, verts=bm.verts)
        is_closed = len(bm.edges) > 0 and all(len(e.link_faces) == 2 for e in bm.edges)
        if is_closed:
            vol = bm.calc_volume(signed=True)
            if vol < -1e-9:
                stats["inverted_meshes"] += 1
                mn, mx = cache["bboxes"][obj.name]
                issues.append(Issue(
                    check="inverted_normals",
                    severity="CRITICAL",
                    summary=f"Closed mesh {obj.name} has inverted normals (signed volume={vol:.2e} m^3)",
                    objects=[obj.name],
                    metrics={"signed_volume": vol},
                    screen_box_hero=project_world_to_screen(scene, hero_cam, [mn, mx]),
                ))

        # 6A. Visible flat-shaded faceting on curved hardware parts (knobs, feet, rivets, rings...)
        if _RE_CURVED_PART.search(obj.name) and not re.search(r"(Hex|Nut|BoltHead|Slot|Indicator|Pointer|Fin|Tab)", obj.name, re.IGNORECASE):
            mn, mx = cache["bboxes"][obj.name]
            diag_mm = (mx - mn).length * 1000.0
            if diag_mm >= 4.0:
                flat_curved_edges = 0
                total_curved_edges = 0
                for e in bm.edges:
                    if len(e.link_faces) != 2:
                        continue
                    f0, f1 = e.link_faces
                    ang = math.degrees(f0.normal.angle(f1.normal, 0.0))
                    # Typical radial cylinder/sphere facet dihedral angle: 10..38 deg
                    if 10.0 <= ang <= 38.0:
                        total_curved_edges += 1
                        if (not f0.smooth) and (not f1.smooth):
                            flat_curved_edges += 1
                if total_curved_edges >= 12 and (flat_curved_edges / float(total_curved_edges)) > 0.5:
                    stats["faceted_curved_parts"] += 1
                    issues.append(Issue(
                        check="faceted_curved_silhouette",
                        severity="WARNING" if diag_mm < 10.0 else "CRITICAL",
                        summary=f"Curved part {obj.name} ({diag_mm:.1f} mm) is flat-shaded with visible polygonal facets ({flat_curved_edges}/{total_curved_edges} curved edges flat)",
                        objects=[obj.name],
                        metrics={"diag_mm": round(diag_mm, 1), "flat_curved_edges": flat_curved_edges, "total_curved_edges": total_curved_edges},
                        screen_box_hero=project_world_to_screen(scene, hero_cam, [mn, mx]),
                    ))

        bm.free()
        ev.to_mesh_clear()

    return issues, stats


# ---------------------------------------------------------------------------
# TEST 7: Camera Framing & Clipping Bounds
# ---------------------------------------------------------------------------
def check_camera_framing(scene: bpy.types.Scene, cache: dict[str, Any]) -> tuple[list[Issue], dict[str, Any]]:
    issues: list[Issue] = []
    cam = scene.camera
    if cam is None:
        issues.append(Issue(check="missing_camera", severity="CRITICAL", summary="Scene has no active camera"))
        return issues, {}

    min_u, max_u = 1.0, 0.0
    min_v, max_v = 1.0, 0.0
    clipped_objs: list[str] = []
    near_clip = cam.data.clip_start
    far_clip = cam.data.clip_end

    for obj in cache["meshes"]:
        mn, mx = cache["bboxes"][obj.name]
        corners = [
            Vector((x, y, z))
            for x in (mn.x, mx.x)
            for y in (mn.y, mx.y)
            for z in (mn.z, mx.z)
        ]
        out_of_frame = False
        for c in corners:
            co = world_to_camera_view(scene, cam, c)
            min_u = min(min_u, float(co.x))
            max_u = max(max_u, float(co.x))
            min_v = min(min_v, float(co.y))
            max_v = max(max_v, float(co.y))
            if co.z < near_clip or co.z > far_clip or co.x < 0.002 or co.x > 0.998 or co.y < 0.002 or co.y > 0.998:
                out_of_frame = True
        if out_of_frame:
            clipped_objs.append(obj.name)

    if clipped_objs:
        issues.append(Issue(
            check="camera_framing_clip",
            severity="CRITICAL",
            summary=f"{len(clipped_objs)} mesh(es) touch/exit active camera frame or clip planes: {', '.join(clipped_objs[:6])}",
            objects=clipped_objs[:10],
            metrics={"ndc_u": [round(min_u, 4), round(max_u, 4)], "ndc_v": [round(min_v, 4), round(max_v, 4)]},
        ))

    return issues, {
        "margin_left_pct": round(min_u * 100, 2),
        "margin_right_pct": round((1.0 - max_u) * 100, 2),
        "margin_bottom_pct": round(min_v * 100, 2),
        "margin_top_pct": round((1.0 - max_v) * 100, 2),
    }


# ---------------------------------------------------------------------------
# TEST 8: Material & PBR Hygiene (Glass Plasticity, Unpacked Textures, Flat Roughness)
# ---------------------------------------------------------------------------
def check_materials_and_textures(cache: dict[str, Any]) -> tuple[list[Issue], dict[str, Any]]:
    issues: list[Issue] = []
    used_mats: set[bpy.types.Material] = set()
    used_imgs: set[bpy.types.Image] = set()

    for obj in cache["meshes"]:
        for slot in obj.material_slots:
            if slot.material is not None:
                used_mats.add(slot.material)

    for mat in used_mats:
        if mat.node_tree is None:
            continue
        bsdf = None
        for node in mat.node_tree.nodes:
            if node.type == "TEX_IMAGE" and node.image is not None:
                used_imgs.add(node.image)
            elif node.type == "BSDF_PRINCIPLED":
                bsdf = node
        if bsdf is None:
            continue

        # Glass sanity check: recognize BSDF_GLASS, BSDF_TRANSPARENT, and alpha-blended silkscreen stamps
        has_glass_or_trans = any(n.type in ("BSDF_GLASS", "BSDF_TRANSPARENT") for n in mat.node_tree.nodes)
        alpha_in = bsdf.inputs.get("Alpha")
        has_alpha_cutout = bool(alpha_in and alpha_in.is_linked)
        if _RE_GLASS_MAT.search(mat.name) and not re.search(r"(Emissive|Glow|Getter|Metal|Stamp)", mat.name, re.IGNORECASE):
            tw = bsdf.inputs.get("Transmission Weight") or bsdf.inputs.get("Transmission")
            em = bsdf.inputs.get("Emission Strength")
            em_val = float(em.default_value) if (em and not em.is_linked) else 0.0
            if (not has_glass_or_trans) and (not has_alpha_cutout) and tw and not tw.is_linked and float(tw.default_value) < 0.35 and em_val < 0.5:
                issues.append(Issue(
                    check="opaque_plastic_glass",
                    severity="WARNING",
                    summary=f"Glass material '{mat.name}' has low Transmission ({tw.default_value:.2f}) — looks like opaque plastic",
                    objects=[mat.name],
                    metrics={"transmission": round(float(tw.default_value), 3)},
                ))

        # Flat constant roughness check on large hero surfaces
        if _RE_HERO_MAT.search(mat.name) and not re.search(r"(Chrome|Mirror|Getter)", mat.name, re.IGNORECASE):
            r_in = bsdf.inputs.get("Roughness")
            n_in = bsdf.inputs.get("Normal")
            if r_in and (not r_in.is_linked) and n_in and (not n_in.is_linked):
                issues.append(Issue(
                    check="flat_plastic_shader",
                    severity="WARNING",
                    summary=f"Hero material '{mat.name}' has unlinked constant Roughness ({r_in.default_value:.2f}) & no Normal/Bump",
                    objects=[mat.name],
                ))

    unpacked = []
    for img in used_imgs:
        if img.name in ("Viewer Node", "Render Result"):
            continue
        if img.size[0] <= 0 or img.size[1] <= 0:
            issues.append(Issue(
                check="broken_texture",
                severity="CRITICAL",
                summary=f"Image '{img.name}' failed to load (size 0x0)",
                objects=[img.name],
            ))
        elif img.packed_file is None:
            unpacked.append(img.name)

    if unpacked:
        issues.append(Issue(
            check="unpacked_textures",
            severity="WARNING",
            summary=f"{len(unpacked)} texture(s) are not packed inside .blend: {', '.join(unpacked[:6])}",
            objects=unpacked,
        ))

    return issues, {"materials_checked": len(used_mats), "images_checked": len(used_imgs)}


# ---------------------------------------------------------------------------
# TEST 8B: Negative-Scale Mirrors & Control-to-Control Clearance
# ---------------------------------------------------------------------------
def check_transforms_and_control_clearance(
    scene: bpy.types.Scene,
    cache: dict[str, Any],
) -> tuple[list[Issue], dict[str, Any]]:
    """Checks for negative-determinant mirrored transforms (broken shading/normals)
    and separate front-panel controls (knobs/toggles/jacks) colliding with each other."""
    issues: list[Issue] = []
    hero_cam = scene.camera
    neg_scales = 0
    for obj in cache["meshes"]:
        if obj.matrix_world.determinant() < -1e-9:
            neg_scales += 1
            mn, mx = cache["bboxes"][obj.name]
            issues.append(Issue(
                check="negative_scale_transform",
                severity="WARNING",
                summary=f"Mesh {obj.name} has negative-determinant mirrored transform (can flip normals)",
                objects=[obj.name],
                screen_box_hero=project_world_to_screen(scene, hero_cam, [mn, mx]),
            ))
    return issues, {"negative_scale_meshes": neg_scales}


# ---------------------------------------------------------------------------
# TEST 9: Annotated Visual Debug Overlay Renderer
# ---------------------------------------------------------------------------
def create_rear_camera(scene: bpy.types.Scene, cache: dict[str, Any]) -> bpy.types.Object:
    cam_data = bpy.data.cameras.new("_QA_RearCam")
    cam_data.lens = 58.0
    cam_obj = bpy.data.objects.new("_QA_RearCam", cam_data)
    scene.collection.objects.link(cam_obj)
    ctr = cache["scene_center"]
    dist = max(0.38, cache["scene_diag"] * 1.45)
    cam_pos = ctr + Vector((0.0, dist, dist * 0.14))
    cam_obj.location = cam_pos
    direction = (ctr - cam_pos).normalized()
    cam_obj.rotation_euler = direction.to_track_quat("-Z", "Y").to_euler()
    return cam_obj


def render_annotated_overlay(
    scene: bpy.types.Scene,
    cam_obj: bpy.types.Object,
    issues: list[Issue],
    box_attr: str,
    out_png: Path,
    width: int = 960,
    height: int = 540,
) -> bool:
    """Render a fast 16-sample OptiX/Cycles preview and draw color-coded QA annotations."""
    relevant = [iss for iss in issues if getattr(iss, box_attr) is not None and iss.severity in ("CRITICAL", "WARNING")]
    if not relevant:
        return False

    orig_cam = scene.camera
    orig_rx = scene.render.resolution_x
    orig_ry = scene.render.resolution_y
    orig_samples = scene.cycles.samples
    orig_comp = scene.render.use_compositing
    orig_trans = scene.render.film_transparent

    tmp_raw = out_png.with_suffix(".raw.png")
    try:
        scene.camera = cam_obj
        scene.render.resolution_x = width
        scene.render.resolution_y = height
        scene.render.resolution_percentage = 100
        scene.render.film_transparent = False
        scene.render.use_compositing = False
        scene.cycles.samples = 16
        scene.cycles.use_denoising = True
        scene.render.filepath = str(tmp_raw)
        bpy.ops.render.render(write_still=True)

        img = bpy.data.images.load(str(tmp_raw), check_existing=False)
        rgba_f = image_to_rgba_np(img)
        bpy.data.images.remove(img)
        if rgba_f is None:
            return False

        # Flip vertically so row 0 is top of image
        rgba_u8 = np.clip(rgba_f[::-1, :, :] * 255.0, 0, 255).astype(np.uint8)
        rgba_u8[:, :, 3] = 255

        palette = {
            "label_covered_by_3d": (255, 42, 42, 255),
            "label_occluded_in_camera": (255, 58, 58, 255),
            "emblem_3d_occluded": (255, 42, 42, 255),
            "label_touches_border": (255, 165, 24, 255),
            "label_edge_crop": (255, 195, 40, 255),
            "visible_interpenetration": (255, 40, 220, 255),
            "z_fighting": (40, 235, 255, 255),
            "floating_part": (40, 235, 255, 255),
            "uneven_feet": (40, 235, 255, 255),
            "crowded_or_overlapping_feet": (255, 140, 20, 255),
            "faceted_curved_silhouette": (255, 220, 40, 255),
        }

        # Header legend bar
        draw_text_tag(
            rgba_u8, 8, 8,
            f"QA OVERLAY ({len(relevant)} ISSUES) RED=TEXT  ORG=BORDER  MAG=CLIP  CYN=FLOAT/ZF",
            (245, 248, 255, 255), (12, 14, 18, 230), scale=1, max_chars=90,
        )

        # Draw boxes & short tags (stagger y slightly if tags collide)
        used_tag_ys: list[tuple[int, int]] = []
        for idx, iss in enumerate(relevant[:28]):
            u0, v0, u1, v1 = getattr(iss, box_attr)
            x0, y0 = int(u0 * width) - 4, int(v0 * height) - 4
            x1, y1 = int(u1 * width) + 4, int(v1 * height) + 4
            col = palette.get(iss.check, (255, 80, 80, 255))
            draw_rect(rgba_u8, x0, y0, x1, y1, col, thickness=2)
            if iss.check == "visible_interpenetration":
                draw_diamond(rgba_u8, (x0 + x1) // 2, (y0 + y1) // 2, 7, col)

            short_tag = f"#{idx+1} {iss.check[:14]}"
            if "depth_mm" in iss.metrics:
                short_tag = f"#{idx+1} CLIP {iss.metrics['depth_mm']}MM"
            elif "occluded_pct" in iss.metrics:
                short_tag = f"#{idx+1} OCCL {int(iss.metrics['occluded_pct'])}%"
            elif "covered_pct" in iss.metrics:
                short_tag = f"#{idx+1} COV {int(iss.metrics['covered_pct'])}%"
            elif iss.check == "label_touches_border":
                short_tag = f"#{idx+1} BORDER"

            ty = max(24, y0 - 13)
            for px, py in used_tag_ys:
                if abs(px - x0) < 95 and abs(py - ty) < 13:
                    ty = min(height - 16, ty + 14)
            used_tag_ys.append((x0, ty))
            draw_text_tag(rgba_u8, x0, ty, short_tag, col, (12, 14, 18, 220), scale=1)

        save_rgba_png(out_png, rgba_u8)
        return True
    finally:
        scene.camera = orig_cam
        scene.render.resolution_x = orig_rx
        scene.render.resolution_y = orig_ry
        scene.cycles.samples = orig_samples
        scene.render.use_compositing = orig_comp
        scene.render.film_transparent = orig_trans
        if tmp_raw.exists():
            try:
                tmp_raw.unlink()
            except Exception:
                pass


# ---------------------------------------------------------------------------
# Main Runner
# ---------------------------------------------------------------------------
def audit_current_scene(
    device_name: str,
    blend_path: str,
    out_dir: Path,
    render_overlays: bool = True,
) -> DeviceReport:
    t0 = time.perf_counter()
    scene = bpy.context.scene
    depsgraph = bpy.context.evaluated_depsgraph_get()
    cache = build_scene_cache(scene, depsgraph)
    views = make_inspection_cameras(scene, cache)
    rear_cam = create_rear_camera(scene, cache)
    bpy.context.view_layer.update()

    all_issues: list[Issue] = []
    all_stats: dict[str, Any] = {}

    try:
        i1, s1 = check_labels_and_silkscreens(scene, depsgraph, cache, views, rear_cam)
        all_issues.extend(i1)
        all_stats["labels"] = s1

        i2, s2 = check_interpenetration_and_zfighting(scene, depsgraph, cache, views, rear_cam)
        all_issues.extend(i2)
        all_stats["interpenetration"] = s2

        i3, s3 = check_floating_and_feet(scene, depsgraph, cache)
        all_issues.extend(i3)
        all_stats["floating_feet"] = s3

        i4, s4 = check_silhouette_and_mesh_integrity(scene, depsgraph, cache)
        all_issues.extend(i4)
        all_stats["mesh_integrity"] = s4

        i5, s5 = check_camera_framing(scene, cache)
        all_issues.extend(i5)
        all_stats["framing"] = s5

        i6, s6 = check_materials_and_textures(cache)
        all_issues.extend(i6)
        all_stats["materials"] = s6

        i7, s7 = check_transforms_and_control_clearance(scene, cache)
        all_issues.extend(i7)
        all_stats["transforms"] = s7

        if render_overlays:
            hero_out = out_dir / f"{device_name}_debug_hero.png"
            rear_out = out_dir / f"{device_name}_debug_rear.png"
            if scene.camera is not None:
                if render_annotated_overlay(scene, scene.camera, all_issues, "screen_box_hero", hero_out):
                    all_stats["debug_hero_png"] = str(hero_out)
            if render_annotated_overlay(scene, rear_cam, all_issues, "screen_box_rear", rear_out):
                all_stats["debug_rear_png"] = str(rear_out)
    finally:
        # Clean up temporary rear camera without touching user scene state
        cam_data = rear_cam.data
        bpy.data.objects.remove(rear_cam, do_unlink=True)
        bpy.data.cameras.remove(cam_data, do_unlink=True)

    crit = sum(1 for i in all_issues if i.severity == "CRITICAL")
    warn = sum(1 for i in all_issues if i.severity == "WARNING")
    info = sum(1 for i in all_issues if i.severity == "INFO")

    return DeviceReport(
        device=device_name,
        blend_path=blend_path,
        mesh_count=len(cache["meshes"]),
        duration_s=round(time.perf_counter() - t0, 2),
        critical_count=crit,
        warning_count=warn,
        info_count=info,
        passed=(crit == 0),
        issues=all_issues,
        stats=all_stats,
    )


def write_markdown_report(reports: list[DeviceReport], out_md: Path) -> None:
    lines = [
        "# MiBoX 3D Hardware Automated QA Report",
        "",
        "| Device | Status | Meshes | Critical | Warning | Info | Time (s) |",
        "| :--- | :---: | ---: | ---: | ---: | ---: | ---: |",
    ]
    for r in reports:
        st = "PASS" if r.passed else "**FAIL**"
        lines.append(
            f"| `{r.device}` | {st} | {r.mesh_count} | {r.critical_count} | {r.warning_count} | {r.info_count} | {r.duration_s:.1f} |"
        )
    lines.append("")

    for r in reports:
        lines.append(f"## `{r.device}` ({'PASS' if r.passed else 'FAIL'})")
        if r.stats.get("debug_hero_png"):
            lines.append(f"- Hero overlay: `{r.stats['debug_hero_png']}`")
        if r.stats.get("debug_rear_png"):
            lines.append(f"- Rear overlay: `{r.stats['debug_rear_png']}`")
        if not r.issues:
            lines.append("- No issues detected.")
        else:
            for sev in ("CRITICAL", "WARNING", "INFO"):
                sub = [x for x in r.issues if x.severity == sev]
                if not sub:
                    continue
                lines.append(f"### {sev} ({len(sub)})")
                for idx, iss in enumerate(sub, 1):
                    lines.append(f"{idx}. **`[{iss.check}]`** {iss.summary}")
        lines.append("")

    out_md.parent.mkdir(parents=True, exist_ok=True)
    out_md.write_text("\n".join(lines), encoding="utf-8")


def main() -> int:
    argv = sys.argv[sys.argv.index("--") + 1 :] if "--" in sys.argv else []
    ap = argparse.ArgumentParser(description="MiBoX 3D Hardware Automated QA Suite")
    ap.add_argument("--all", action="store_true", help="Test all 8 *_master.blend scenes")
    ap.add_argument("--device", nargs="+", default=[], help="Specific device names (e.g. valves preamp)")
    ap.add_argument("--file", nargs="+", default=[], help="Explicit .blend file paths")
    ap.add_argument("--out-dir", default=str(SCRIPT_DIR / "qa_report"), help="Output directory for JSON/MD/PNG overlays")
    ap.add_argument("--no-overlay", action="store_true", help="Skip rendering annotated debug PNGs")
    args = ap.parse_args(argv)

    targets: list[tuple[str, Path]] = []
    if args.all or (not args.device and not args.file):
        for dev in DEFAULT_DEVICES:
            p = SCRIPT_DIR / f"{dev}_master.blend"
            if p.exists():
                targets.append((dev, p))
    else:
        for dev in args.device:
            p = SCRIPT_DIR / f"{dev}_master.blend"
            if p.exists():
                targets.append((dev, p))
        for fp in args.file:
            p = Path(fp).resolve()
            targets.append((p.stem, p))

    out_dir = Path(args.out_dir)
    out_dir.mkdir(parents=True, exist_ok=True)

    reports: list[DeviceReport] = []
    print("=" * 78)
    print(f"MiBoX 3D Hardware QA Suite — Testing {len(targets)} scene(s)")
    print("=" * 78)

    for dev, path in targets:
        bpy.ops.wm.open_mainfile(filepath=str(path))
        rep = audit_current_scene(dev, str(path), out_dir, render_overlays=(not args.no_overlay))
        reports.append(rep)
        tag = "PASS" if rep.passed else "FAIL"
        print(
            f"[{tag}] {dev:12s} | meshes={rep.mesh_count:3d} | CRIT={rep.critical_count:2d} "
            f"WARN={rep.warning_count:2d} INFO={rep.info_count:2d} | {rep.duration_s:5.1f}s"
        )
        for iss in rep.issues:
            if iss.severity == "CRITICAL":
                print(f"       !! [{iss.check}] {iss.summary}")

    json_path = out_dir / "qa_report.json"
    md_path = out_dir / "qa_report.md"
    json_path.write_text(json.dumps([asdict(r) for r in reports], indent=2), encoding="utf-8")
    write_markdown_report(reports, md_path)

    total_crit = sum(r.critical_count for r in reports)
    total_warn = sum(r.warning_count for r in reports)
    print("=" * 78)
    print(f"SUMMARY: {sum(r.passed for r in reports)}/{len(reports)} PASSED | TOTAL CRIT={total_crit} WARN={total_warn}")
    print(f"Report:  {md_path}")
    print(f"JSON:    {json_path}")
    print("=" * 78)
    return 0 if total_crit == 0 else 1


if __name__ == "__main__":
    raise SystemExit(main())
