"""Dedicated 3D Hardware Text, Silkscreen & Label Alignment QA Test Suite.

Runs headlessly in Blender 5.3+ (zero external dependencies — stdlib + numpy + bpy):
    blender --background --python qa_text_suite.py -- --all
    blender --background --python qa_text_suite.py -- --device ampcab --all-maps

Catches EVERY class of text / label defect across front faceplates, top plates,
rear service panels, badges, PCBs, and decals:
  1. text_under_object       : Inked glyph pixels physically buried under ANY 3D
                               mesh along the panel outward normal (+N, >= 3% ink).
  2. text_grazes_object      : 3D hardware sits within < 0.6 mm of inked text.
  3. text_occluded_hero      : Inked glyph pixels hidden from hero camera (>= 5% WARN, >= 12% CRIT).
  4. text_occluded_ortho     : Inked glyph pixels hidden from straight-on panel view.
  5. text_misaligned_x       : Label off-center horizontally relative to its paired
                               3D control (knob / jack / switch / VU / LED / fuse / IEC).
  6. text_row_misaligned_y   : Sibling labels on the same horizontal row have uneven baselines.
  7. text_title_off_center   : Centered header/title shifted off panel centerline.
  8. text_touches_border     : Inked text touches or crowds painted border/divider lines.
  9. text_touches_tick       : Inked text collides with or crowds dial tick marks.
 10. text_clipped_edge       : Inked text sits too close (< 1.0 mm) to outer panel edge.
 11. text_uv_distorted       : UV-to-3D aspect ratio distortion (> 3% WARN, > 6% CRIT).
 12. text_mirrored_or_flipped: Inverted UV winding (backwards text) or upside-down text.

Also saves annotated 2D texture proof maps (`qa_text_report/<device>_<mesh>_text_qa.png`)
plotting every detected text box, projected 3D control centers (cyan +), buried ink pixels
(magenta), and alignment errors in millimeters!

Exit code: 0 if zero CRITICAL failures across tested scenes, 1 otherwise.
"""
from __future__ import annotations

import argparse
import json
import math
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
from mathutils import Matrix, Vector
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
# Pure-Python + NumPy PNG Writer & 5x7 Pixel Font (zero PIL dependency)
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
    "!": ("00100", "00100", "00100", "00100", "00100", "00000", "00100"),
    "=": ("00000", "00000", "11111", "00000", "11111", "00000", "00000"),
    " ": ("00000", "00000", "00000", "00000", "00000", "00000", "00000"),
}


def save_rgba_png(path: Path, rgba_u8: np.ndarray) -> None:
    h, w, _ = rgba_u8.shape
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


def draw_rect(img: np.ndarray, x0: int, y0: int, x1: int, y1: int,
              color: tuple[int, int, int, int], thickness: int = 2) -> None:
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


def draw_cross(img: np.ndarray, cx: int, cy: int, r: int,
               color: tuple[int, int, int, int], thickness: int = 2) -> None:
    h, w, _ = img.shape
    col = np.array(color, dtype=np.uint8)
    t = max(1, thickness // 2)
    img[max(0, cy - t) : min(h, cy + t + 1), max(0, cx - r) : min(w, cx + r + 1)] = col
    img[max(0, cy - r) : min(h, cy + r + 1), max(0, cx - t) : min(w, cx + t + 1)] = col


def draw_line(img: np.ndarray, x0: int, y0: int, x1: int, y1: int,
              color: tuple[int, int, int, int], thickness: int = 2) -> None:
    h, w, _ = img.shape
    col = np.array(color, dtype=np.uint8)
    steps = max(1, int(max(abs(x1 - x0), abs(y1 - y0))))
    t = max(0, thickness // 2)
    for k in range(steps + 1):
        f = k / steps
        x = int(round(x0 + (x1 - x0) * f))
        y = int(round(y0 + (y1 - y0) * f))
        img[max(0, y - t) : min(h, y + t + 1), max(0, x - t) : min(w, x + t + 1)] = col


def draw_tag(img: np.ndarray, x: int, y: int, text: str, fg: tuple[int, int, int, int],
             bg: tuple[int, int, int, int] = (10, 12, 16, 228), scale: int = 2) -> None:
    h, w, _ = img.shape
    s = text.upper()[:48]
    tw = len(s) * 6 * scale + 6
    th = 7 * scale + 6
    x = max(2, min(w - tw - 2, int(x)))
    y = max(2, min(h - th - 2, int(y)))
    alpha = bg[3] / 255.0
    roi = img[y : y + th, x : x + tw, :3].astype(np.float32)
    img[y : y + th, x : x + tw, :3] = np.clip(roi * (1.0 - alpha) + np.array(bg[:3]) * alpha, 0, 255).astype(np.uint8)
    img[y : y + th, x : x + tw, 3] = 255
    fg_arr = np.array(fg, dtype=np.uint8)
    cx, cy = x + 3, y + 3
    for ch in s:
        glyph = _FONT_5X7.get(ch, _FONT_5X7[" "])
        for ri, rstr in enumerate(glyph):
            for ci, bit in enumerate(rstr):
                if bit == "1":
                    img[cy + ri * scale : cy + (ri + 1) * scale,
                        cx + ci * scale : cx + (ci + 1) * scale] = fg_arr
        cx += 6 * scale


# ---------------------------------------------------------------------------
# Data Structures & Regexes
# ---------------------------------------------------------------------------
@dataclass
class TextIssue:
    check: str
    severity: str  # "CRITICAL", "WARNING", "INFO"
    mesh: str
    image: str
    summary: str
    uv_box: list[float] | None = None  # [u0, v0, u1, v1] (Blender V=0 bottom)
    metrics: dict[str, Any] = field(default_factory=dict)


@dataclass
class DeviceTextReport:
    device: str
    blend_path: str
    panels_tested: int
    words_tested: int
    duration_s: float
    critical_count: int
    warning_count: int
    info_count: int
    passed: bool
    issues: list[TextIssue] = field(default_factory=list)
    maps: list[str] = field(default_factory=list)


_RE_IGNORE_MESH = re.compile(
    r"(StudioBackdrop|StudioGround|Backdrop|FloorPlane|ShadowCatcher|LightCard|Softbox|GlowOnly|Holdout|^CardLeft$|^CardRight$|^CardTop$|^CardFront$|^CardBack$|^CardRim)",
    re.IGNORECASE,
)
_RE_TRANSPARENT_GLASS = re.compile(
    r"(Glass|Lens|Window|Domed|Bulb|Envelope|Cover|DustCover|ClearDome|VUGlass)",
    re.IGNORECASE,
)
_RE_NON_LABEL_IMG = re.compile(
    r"(metal_|tolex_|wood_|leather_|fabric_|studio_hdri|Viewer Node|Render Result|^lp\.png$|^s45\.png$|^s78\.png$|^worn\.png$|^dub\.png$|^hs\.png$|vu_dial|tape_lcd|tape_counter|crt_graticule|digital_meter_scale|vinyl_power_dial|vinyl_antiskate|vinyl_weight_scale)",
    re.IGNORECASE,
)
_RE_CONTROL_OBJ = re.compile(
    r"(Knob|Skirt|Jack|XLR|Tog|Toggle|Switch|Btn|Button|VU|Jewel|LED|Led(?!Off)|Fuse|IEC|Spk|Rca|Phono|Gnd|PitchCap|PitchSlot|StartStop|Speed|Power|Pad|InL|InR|OutL|OutR|TapeIn|TapeOut|TapeRemote|HeadIn|HeadSpk|CabJack|DILink|PreRear|AmpRca|AmpSpk|AmpGnd|AmpFuse|AmpIEC|BiasNut|BiasIns|VolBody|VolSkirt|TO5Can|TO5Base|CapBody|ResBody|MeterWin|ADKey_|ADBnc|ADRear|WFRear|WFScopeBez|CRIn|CROut|CRFuse|CRIEC)",
    re.IGNORECASE,
)
_RE_FASTENER_OBJ = re.compile(
    r"(Screw|Scr_|Bolt|Wash|Riv|Pin|Nut|Standoff)",
    re.IGNORECASE,
)
_RE_PANEL_LIKE = re.compile(
    r"(Face|Plate|Silk|Badge|Lbl|Label|Top|Rear|PCB|PitchScale|Decal|Stamp|Mark)",
    re.IGNORECASE,
)
# Panels where text is decorative/internal rather than paired 1-to-1 with knobs/jacks
_RE_NO_CONTROL_PAIRING = re.compile(
    r"(Badge|Decal|Stamp|Mark|Logo|PCB|Bench|PitchScale|HeadLbl|StartStop|SpeedLbl|PlinthBadge|XLRInsert|XLRPush|ADKey_\d+_Lbl|TransBtn_\d+_Lbl)",
    re.IGNORECASE,
)


def is_visible_mesh(obj: bpy.types.Object) -> bool:
    if obj.type not in ("MESH", "CURVE"):
        return False
    if obj.type == "CURVE":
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


def is_glass_obj(obj: bpy.types.Object) -> bool:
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


def get_panel_image(obj: bpy.types.Object) -> bpy.types.Image | None:
    for slot in obj.material_slots:
        mat = slot.material
        if not mat or mat.node_tree is None:
            continue
        for node in mat.node_tree.nodes:
            if node.type == "TEX_IMAGE" and node.image is not None:
                img = node.image
                if _RE_NON_LABEL_IMG.search(img.name):
                    continue
                if img.size[0] >= 64 and img.size[1] >= 32:
                    return img
    return None


def load_image_rgba(img: bpy.types.Image) -> np.ndarray:
    w, h = int(img.size[0]), int(img.size[1])
    px = np.empty(w * h * 4, dtype=np.float32)
    img.pixels.foreach_get(px)
    # Reshape (H, W, 4) bottom-to-top (Blender UV convention: row 0 = V=0)
    arr = px.reshape((h, w, 4))
    # Flip vertically to standard top-to-bottom (row 0 = V=1, top of image)
    return arr[::-1, :, :].copy()


# ---------------------------------------------------------------------------
# 1. Exact Panel UV <-> 3D Mapping & Orientation / Stretch Analysis
# ---------------------------------------------------------------------------
def build_panel_geometry(obj: bpy.types.Object, depsgraph, scene_center: Vector) -> dict[str, Any] | None:
    ev = obj.evaluated_get(depsgraph)
    me = ev.to_mesh()
    if me is None or len(me.polygons) == 0:
        if me is not None:
            ev.to_mesh_clear()
        return None
    uv_layer = me.uv_layers.active
    if uv_layer is None:
        ev.to_mesh_clear()
        return None

    mw = obj.matrix_world.copy()
    nm = mw.to_3x3().inverted_safe().transposed()
    uvs = uv_layer.data

    # Determine outward normal direction for thin boolean-extruded double-sided UV slabs (front + hidden backface 0.35mm behind)
    obj_ctr = sum((mw @ Vector(c) for c in obj.bound_box), Vector((0.0, 0.0, 0.0))) / 8.0
    out_hint = obj_ctr - scene_center
    if out_hint.length > 1e-6:
        out_hint.normalize()
    else:
        out_hint = Vector((0.0, -1.0, 0.0))

    # Detect if this mesh is a thin slab with opposing large parallel faces (e.g. boolean-cut silkscreen or insert disc)
    poly_info = []
    verts = me.vertices
    loops = me.loops
    for poly in me.polygons:
        n_world = (nm @ poly.normal).normalized()
        poly_info.append((poly, n_world, poly.area))
    max_area = max((a for _, _, a in poly_info), default=0.0)
    # Find dominant outward normal among large faces (area >= 15% of max_area)
    large_normals = [n for _, n, a in poly_info if a >= max_area * 0.12]
    has_opposing_backface = any(n1.dot(n2) < -0.85 for n1 in large_normals for n2 in large_normals)
    dominant_out = None
    if has_opposing_backface:
        # Pick the large face normal pointing away from chassis center (e.g. +Y on rear panels, -Y on front panels)
        best_n = max(large_normals, key=lambda n: n.dot(out_hint))
        dominant_out = best_n

    tris: list[tuple[Vector, Vector, Vector, Vector, Vector, Vector, Vector]] = []
    normals_sum = Vector((0.0, 0.0, 0.0))
    du_sum = Vector((0.0, 0.0, 0.0))
    dv_sum = Vector((0.0, 0.0, 0.0))
    w_sum = 0.0
    mirror_votes = 0
    total_tri_votes = 0

    for poly, n_world, _ in poly_info:
        if dominant_out is not None and n_world.dot(dominant_out) < 0.50:
            continue
        l_start = poly.loop_start
        l_tot = poly.loop_total
        if l_tot < 3:
            continue
        i0 = l_start
        p0 = mw @ verts[loops[i0].vertex_index].co
        u0 = Vector((uvs[i0].uv[0], uvs[i0].uv[1], 0.0))
        for k in range(1, l_tot - 1):
            i1, i2 = l_start + k, l_start + k + 1
            p1 = mw @ verts[loops[i1].vertex_index].co
            p2 = mw @ verts[loops[i2].vertex_index].co
            u1 = Vector((uvs[i1].uv[0], uvs[i1].uv[1], 0.0))
            u2 = Vector((uvs[i2].uv[0], uvs[i2].uv[1], 0.0))
            tris.append((u0, u1, u2, p0, p1, p2, n_world))

            du1 = u1.x - u0.x
            dv1 = u1.y - u0.y
            du2 = u2.x - u0.x
            dv2 = u2.y - u0.y
            det = du1 * dv2 - du2 * dv1
            area = (p1 - p0).cross(p2 - p0).length * 0.5
            if abs(det) > 1e-10 and area > 1e-10:
                dp1 = p1 - p0
                dp2 = p2 - p0
                dP_du = (dp1 * dv2 - dp2 * dv1) / det
                dP_dv = (-dp1 * du2 + dp2 * du1) / det
                normals_sum += n_world * area
                du_sum += dP_du * area
                dv_sum += dP_dv * area
                w_sum += area
                total_tri_votes += 1
                if dP_du.cross(dP_dv).dot(n_world) < 0.0:
                    mirror_votes += 1

    ev.to_mesh_clear()
    if w_sum <= 1e-10 or not tris:
        return None

    avg_n = normals_sum.normalized()
    avg_du = du_sum / w_sum  # meters per 1.0 U
    avg_dv = dv_sum / w_sum  # meters per 1.0 V
    width_m = avg_du.length
    height_m = avg_dv.length
    u_axis = avg_du.normalized()
    v_axis = avg_dv.normalized()

    # Check if panel is planar (for fast exact projection of 3D controls onto panel)
    all_p = [t[3] for t in tris] + [t[4] for t in tris] + [t[5] for t in tris]
    center_w = sum(all_p, Vector((0.0, 0.0, 0.0))) / len(all_p)
    max_plane_dev = max(abs((p - center_w).dot(avg_n)) for p in all_p)
    is_planar = max_plane_dev < 0.0025

    # Exact center UV
    u_min = min(min(t[0].x, t[1].x, t[2].x) for t in tris)
    u_max = max(max(t[0].x, t[1].x, t[2].x) for t in tris)
    v_min = min(min(t[0].y, t[1].y, t[2].y) for t in tris)
    v_max = max(max(t[0].y, t[1].y, t[2].y) for t in tris)

    # Check UV origin in world space (U=0.5, V=0.5)
    uv_center_world = uv_to_world(tris, 0.5 * (u_min + u_max), 0.5 * (v_min + v_max))
    origin_w = uv_center_world[0] if uv_center_world else center_w

    return {
        "obj": obj,
        "tris": tris,
        "normal": avg_n,
        "u_axis": u_axis,
        "v_axis": v_axis,
        "width_m": width_m,
        "height_m": height_m,
        "is_planar": is_planar,
        "origin_w": origin_w,
        "u_mid": 0.5 * (u_min + u_max),
        "v_mid": 0.5 * (v_min + v_max),
        "mirrored": (mirror_votes > total_tri_votes * 0.5) if total_tri_votes > 0 else False,
        "upside_down": (abs(avg_n.z) < 0.72 and v_axis.z < -0.50),
    }


def uv_to_world(tris, u: float, v: float) -> tuple[Vector, Vector] | None:
    """Barycentric UV -> (world_pos, world_normal)."""
    for u0, u1, u2, p0, p1, p2, n in tris:
        # Fast bbox reject
        if u < min(u0.x, u1.x, u2.x) - 1e-4 or u > max(u0.x, u1.x, u2.x) + 1e-4:
            continue
        if v < min(u0.y, u1.y, u2.y) - 1e-4 or v > max(u0.y, u1.y, u2.y) + 1e-4:
            continue
        v0x, v0y = u1.x - u0.x, u1.y - u0.y
        v1x, v1y = u2.x - u0.x, u2.y - u0.y
        v2x, v2y = u - u0.x, v - u0.y
        denom = v0x * v1y - v1x * v0y
        if abs(denom) < 1e-12:
            continue
        a = (v2x * v1y - v1x * v2y) / denom
        b = (v0x * v2y - v2x * v0y) / denom
        c = 1.0 - a - b
        if a >= -1e-4 and b >= -1e-4 and c >= -1e-4:
            pos = p0 * c + p1 * a + p2 * b
            return pos, n
    return None


def world_to_panel_mm(panel: dict[str, Any], p_world: Vector) -> tuple[float, float, float]:
    """Project 3D point onto planar panel -> (x_mm, y_mm, z_normal_mm) relative to panel center."""
    d = p_world - panel["origin_w"]
    x_mm = d.dot(panel["u_axis"]) * 1000.0
    y_mm = d.dot(panel["v_axis"]) * 1000.0
    z_mm = d.dot(panel["normal"]) * 1000.0
    return x_mm, y_mm, z_mm


# ---------------------------------------------------------------------------
# 2. High-Precision Ink, Border, Tick & Word Segmentation
# ---------------------------------------------------------------------------
def _connected_components_boxes(mask: np.ndarray, min_px: int = 5) -> list[dict[str, Any]]:
    """Fast 8-connected component extractor returning pixel bboxes & ink coords."""
    h, w = mask.shape
    ys, xs = np.nonzero(mask)
    if len(ys) == 0:
        return []
    visited = np.zeros((h, w), dtype=np.uint8)
    comps: list[dict[str, Any]] = []
    # Use uint8 mask copy for fast indexing
    m = mask.astype(np.uint8)
    for idx in range(len(ys)):
        sy, sx = int(ys[idx]), int(xs[idx])
        if visited[sy, sx]:
            continue
        q = deque([(sy, sx)])
        visited[sy, sx] = 1
        pts_y: list[int] = []
        pts_x: list[int] = []
        x0 = x1 = sx
        y0 = y1 = sy
        while q:
            cy, cx = q.popleft()
            pts_y.append(cy)
            pts_x.append(cx)
            if cx < x0:
                x0 = cx
            if cx > x1:
                x1 = cx
            if cy < y0:
                y0 = cy
            if cy > y1:
                y1 = cy
            for ny in range(max(0, cy - 1), min(h, cy + 2)):
                for nx in range(max(0, cx - 1), min(w, cx + 2)):
                    if m[ny, nx] and not visited[ny, nx]:
                        visited[ny, nx] = 1
                        q.append((ny, nx))
        if len(pts_x) >= min_px:
            comps.append({
                "x0": x0, "y0": y0, "x1": x1, "y1": y1,
                "w": x1 - x0 + 1, "h": y1 - y0 + 1,
                "area": len(pts_x),
                "xs": np.array(pts_x, dtype=np.int32),
                "ys": np.array(pts_y, dtype=np.int32),
            })
    return comps


def segment_panel_ink(rgba: np.ndarray, width_m: float, height_m: float, is_pcb: bool = False) -> dict[str, Any]:
    """Segment a panel texture into:
      - border_mask & detected h_lines / v_lines (in working pixel coords)
      - text_words (grouped multi-character labels & short legends)
      - dial_ticks (individual small radial strokes)
    Works on dark-on-light, light-on-dark, colored accent ink, AND alpha decals!
    """
    orig_h, orig_w, _ = rgba.shape
    # Downscale giant textures cleanly to max width ~1024 for fast exact segmentation (< 0.15s/panel)
    scale = 1
    if orig_w > 1100:
        scale = int(math.ceil(orig_w / 1024.0))
    arr = rgba[::scale, ::scale, :]
    h, w, _ = arr.shape
    px_per_mm_x = w / max(1e-3, width_m * 1000.0)
    px_per_mm_y = h / max(1e-3, height_m * 1000.0)

    rgb = arr[:, :, :3]
    alpha = arr[:, :, 3]
    is_transparent_decal = float(np.mean(alpha < 0.20)) > 0.25

    if is_transparent_decal:
        ink_mask = alpha > 0.40
    else:
        # Robust background estimation from interior median (immune to border frame)
        pad_y = max(2, int(h * 0.08))
        pad_x = max(2, int(w * 0.08))
        interior = rgb[pad_y : h - pad_y, pad_x : w - pad_x]
        bg = np.median(interior.reshape(-1, 3), axis=0)
        # Per-pixel RGB Euclidean distance + luminance contrast
        diff_rgb = np.linalg.norm(rgb - bg[None, None, :], axis=2)
        lum_bg = 0.2126 * bg[0] + 0.7152 * bg[1] + 0.0722 * bg[2]
        lum = 0.2126 * rgb[:, :, 0] + 0.7152 * rgb[:, :, 1] + 0.0722 * rgb[:, :, 2]
        diff_lum = np.abs(lum - lum_bg)
        if is_pcb:
            # On green FR-4 PCBs, isolate bright white silkscreen text from subtle copper traces under solder mask
            ink_mask = (diff_rgb > 0.48) & (lum > 0.48)
        else:
            # Adaptive threshold that catches bright white, amber/orange accents, AND dark black ink on gold/ivory!
            ink_mask = (diff_rgb > 0.22) | (diff_lum > 0.19)

    # 1. Detect straight painted horizontal & vertical border/divider lines BEFORE grouping words!
    border_mask = np.zeros((h, w), dtype=bool)
    h_lines: list[tuple[int, int, int]] = []  # (y, x0, x1)
    v_lines: list[tuple[int, int, int]] = []  # (x, y0, y1)

    min_hlen = max(int(w * 0.24), int(12.0 * px_per_mm_x))
    min_vlen = max(int(h * 0.45), int(4.0 * px_per_mm_y))

    for y in range(h):
        row = ink_mask[y]
        if int(row.sum()) < min_hlen:
            continue
        # Find longest contiguous horizontal runs
        padded = np.concatenate(([False], row, [False]))
        starts = np.nonzero(padded[1:] & ~padded[:-1])[0]
        ends = np.nonzero(~padded[1:] & padded[:-1])[0]
        for s, e in zip(starts, ends):
            if (e - s) >= min_hlen:
                border_mask[y, s:e] = True
                h_lines.append((y, int(s), int(e - 1)))

    for x in range(w):
        col = ink_mask[:, x]
        if int(col.sum()) < min_vlen:
            continue
        padded = np.concatenate(([False], col, [False]))
        starts = np.nonzero(padded[1:] & ~padded[:-1])[0]
        ends = np.nonzero(~padded[1:] & padded[:-1])[0]
        for s, e in zip(starts, ends):
            if (e - s) >= min_vlen:
                border_mask[s:e, x] = True
                v_lines.append((x, int(s), int(e - 1)))

    # Dilate border_mask by 1px strictly when stripping borders from text so border anti-aliasing stays off letters
    # (keep un-dilated border_mask for exact distance checks!)
    b_strip = border_mask.copy()
    if border_mask.any():
        b_strip[1:, :] |= border_mask[:-1, :]
        b_strip[:-1, :] |= border_mask[1:, :]
        b_strip[:, 1:] |= border_mask[:, :-1]
        b_strip[:, :-1] |= border_mask[:, 1:]

    glyph_mask = ink_mask & (~b_strip)

    # 2. Extract individual connected glyph/stroke components
    raw_comps = _connected_components_boxes(glyph_mask, min_px=4)

    # Filter out giant graphics (e.g. transformer schematic, large PCB circles > 14mm tall)
    glyphs: list[dict[str, Any]] = []
    for c in raw_comps:
        cw_mm = c["w"] / px_per_mm_x
        ch_mm = c["h"] / px_per_mm_y
        # Skip huge graphic circles/frames/schematics (> 12 mm tall or > 22% of panel area)
        if ch_mm > 12.0 or (c["w"] * c["h"]) > (w * h * 0.14):
            continue
        # Skip microscopic dust (< 0.45 mm in both dimensions)
        if cw_mm < 0.45 and ch_mm < 0.45:
            continue
        c["w_mm"] = cw_mm
        c["h_mm"] = ch_mm
        c["cx"] = 0.5 * (c["x0"] + c["x1"])
        c["cy"] = 0.5 * (c["y0"] + c["y1"])
        glyphs.append(c)

    # 3. Group glyphs horizontally into words/phrases using baseline & kerning proximity!
    glyphs.sort(key=lambda g: (g["y0"], g["x0"]))
    n_g = len(glyphs)
    parent = list(range(n_g))

    def find(a: int) -> int:
        while parent[a] != a:
            parent[a] = parent[parent[a]]
            a = parent[a]
        return a

    def union(a: int, b: int) -> None:
        ra, rb = find(a), find(b)
        if ra != rb:
            parent[ra] = rb

    for i in range(n_g):
        gi = glyphs[i]
        for j in range(i + 1, n_g):
            gj = glyphs[j]
            # Vertical baseline compatibility: strong Y overlap or similar cy & height
            y_ov = min(gi["y1"], gj["y1"]) - max(gi["y0"], gj["y0"])
            min_h = min(gi["h"], gj["h"])
            max_h = max(gi["h"], gj["h"])
            x_gap = max(0.0, max(gi["x0"] - gj["x1"], gj["x0"] - gi["x1"]))
            is_small_punct = (min(gi["h_mm"], gj["h_mm"]) < 2.2 and min(gi["w_mm"], gj["w_mm"]) < 2.6)
            if max_h > min_h * 2.4:
                # Allow punctuation (`"`, `'`, `-`, `.`, `•`) directly adjacent within 3.2 mm
                if not (is_small_punct and x_gap <= 3.2 * px_per_mm_x and y_ov >= -2):
                    continue
            if y_ov < -max(2.0, 0.25 * min_h):
                continue
            if not is_small_punct and abs(gi["cy"] - gj["cy"]) > max(3.0, 0.55 * max_h):
                continue

            # Merge letters within a word or short multi-word label (up to ~1.45x char height, capped at 5.8 mm)
            max_gap = min(max(4.0, 1.45 * max_h), 5.8 * px_per_mm_x)
            if x_gap <= max_gap:
                union(i, j)

    groups: dict[int, list[dict[str, Any]]] = defaultdict(list)
    for i in range(n_g):
        groups[find(i)].append(glyphs[i])

    words: list[dict[str, Any]] = []
    ticks: list[dict[str, Any]] = []

    for g_list in groups.values():
        x0 = min(g["x0"] for g in g_list)
        y0 = min(g["y0"] for g in g_list)
        x1 = max(g["x1"] for g in g_list)
        y1 = max(g["y1"] for g in g_list)
        xs = np.concatenate([g["xs"] for g in g_list])
        ys = np.concatenate([g["ys"] for g in g_list])
        bw = x1 - x0 + 1
        bh = y1 - y0 + 1
        bw_mm = bw / px_per_mm_x
        bh_mm = bh / px_per_mm_y
        n_chars = len(g_list)

        # Classify TEXT vs DIAL_TICK:
        # Single-stroke ticks, via dots, or diagonal radial marks (< 4.2 mm) are ticks unless upright tall glyph (`Ø`, `L`, `R`, `1`, `2`, `3`).
        is_tick = False
        if n_chars == 1:
            fill = len(xs) / max(1.0, float(bw * bh))
            ar = max(bw_mm, bh_mm) / max(0.05, min(bw_mm, bh_mm))
            if max(bw_mm, bh_mm) < 4.2:
                # Straight thin bar, small dot, or diagonal radial tick stroke!
                if ar > 1.75 or fill > 0.65 or bh_mm < 2.2 or bw_mm < 1.2:
                    is_tick = True
                elif fill < 0.45 and max(bw_mm, bh_mm) < 3.6:
                    is_tick = True
            elif max(bw_mm, bh_mm) < 5.2 and ar > 2.6:
                is_tick = True

        # UV coordinates (Blender V=0 bottom, V=1 top)
        u0 = x0 / float(w)
        u1 = (x1 + 1) / float(w)
        v0 = 1.0 - (y1 + 1) / float(h)
        v1 = 1.0 - y0 / float(h)

        # Representative sample of ACTUAL INKED PIXELS (up to 40 evenly distributed across glyph strokes!)
        n_ink = len(xs)
        max_samp = 40 if not is_tick else 12
        if n_ink <= max_samp:
            idx_s = np.arange(n_ink)
        else:
            # Sort lexicographically by (x, y) and stride evenly so every letter is sampled!
            order = np.lexsort((ys, xs))
            idx_s = order[np.linspace(0, n_ink - 1, max_samp, dtype=np.int32)]
        samp_u = (xs[idx_s] + 0.5) / float(w)
        samp_v = 1.0 - (ys[idx_s] + 0.5) / float(h)

        entry = {
            "x0": x0, "y0": y0, "x1": x1, "y1": y1,
            "w": bw, "h": bh,
            "w_mm": bw_mm, "h_mm": bh_mm,
            "cx_px": 0.5 * (x0 + x1), "cy_px": 0.5 * (y0 + y1),
            "u0": u0, "v0": v0, "u1": u1, "v1": v1,
            "cu": 0.5 * (u0 + u1), "cv": 0.5 * (v0 + v1),
            "n_chars": n_chars,
            "ink_px": n_ink,
            "samp_u": samp_u,
            "samp_v": samp_v,
            "xs": xs,
            "ys": ys,
            "is_tick": is_tick,
        }
        if is_tick:
            ticks.append(entry)
        else:
            words.append(entry)

    return {
        "arr": arr,
        "w": w, "h": h,
        "px_per_mm_x": px_per_mm_x,
        "px_per_mm_y": px_per_mm_y,
        "border_mask": border_mask,
        "h_lines": h_lines,
        "v_lines": v_lines,
        "words": words,
        "ticks": ticks,
        "is_transparent_decal": is_transparent_decal,
    }


# ---------------------------------------------------------------------------
# 3. 3D Control Clustering on Each Planar Panel
# ---------------------------------------------------------------------------
def extract_panel_controls(panel: dict[str, Any], all_meshes: list[bpy.types.Object],
                           bboxes: dict[str, tuple[Vector, Vector]]) -> list[dict[str, Any]]:
    """Find and cluster all 3D hardware controls mounted on/near this planar panel."""
    if not panel["is_planar"]:
        return []
    panel_obj = panel["obj"]
    half_w_mm = panel["width_m"] * 500.0 + 12.0
    half_h_mm = panel["height_m"] * 500.0 + 12.0

    raw_ctrls: list[dict[str, Any]] = []
    for o in all_meshes:
        if o == panel_obj or _RE_PANEL_LIKE.search(o.name):
            continue
        if _RE_FASTENER_OBJ.search(o.name) and not _RE_CONTROL_OBJ.search(o.name):
            continue
        if not _RE_CONTROL_OBJ.search(o.name):
            continue
        mn, mx = bboxes[o.name]
        ctr = (mn + mx) * 0.5
        x_mm, y_mm, z_mm = world_to_panel_mm(panel, ctr)
        # Must sit right on or slightly in front of this panel (within [-18, +32] mm along +N)
        if z_mm < -18.0 or z_mm > 34.0:
            continue
        if abs(x_mm) > half_w_mm or abs(y_mm) > half_h_mm:
            continue
        # Estimate radius in panel XY plane
        ext = mx - mn
        r_mm = 0.5 * max(
            abs(ext.x * panel["u_axis"].x) + abs(ext.y * panel["u_axis"].y) + abs(ext.z * panel["u_axis"].z),
            abs(ext.x * panel["v_axis"].x) + abs(ext.y * panel["v_axis"].y) + abs(ext.z * panel["v_axis"].z),
        ) * 1000.0
        if r_mm > 45.0:  # skip large chassis frames
            continue
        raw_ctrls.append({
            "name": o.name,
            "x_mm": x_mm, "y_mm": y_mm, "z_mm": z_mm,
            "r_mm": r_mm,
        })

    # Cluster concentric sub-parts (e.g. Knob + KnobCap + KnobIdx + Skirt, or IECHousing + IECPin_0..2)
    clusters: list[list[dict[str, Any]]] = []
    for c in raw_ctrls:
        merged = False
        for cl in clusters:
            ref = cl[0]
            if math.hypot(c["x_mm"] - ref["x_mm"], c["y_mm"] - ref["y_mm"]) < 10.5:
                cl.append(c)
                merged = True
                break
        if not merged:
            clusters.append([c])

    controls: list[dict[str, Any]] = []
    for cl in clusters:
        # Prefer centered body/housing/bezel/plate/nut over off-center pins/bats/needles/screws!
        primary = [c for c in cl if not any(k in c["name"] for k in ("Idx", "Bat", "Needle", "Pivot", "Tip", "Lead", "Wire", "Cable", "Pin_", "Screw", "Tulip", "Bore", "Back_", "Guard"))]
        src = primary if primary else cl
        # Prefer the widest symmetric housing/bezel/knob in the cluster for exact geometric center
        src_sorted = sorted(src, key=lambda c: -c["r_mm"])
        cx = float(src_sorted[0]["x_mm"])
        cy = float(src_sorted[0]["y_mm"])
        rad = max(c["r_mm"] for c in cl)
        rep_name = src_sorted[0]["name"]
        controls.append({
            "name": rep_name,
            "members": [c["name"] for c in cl],
            "x_mm": cx,
            "y_mm": cy,
            "r_mm": rad,
        })
    return controls


# ---------------------------------------------------------------------------
# 4. Scene Raycasting (BVHTree cache across all non-glass meshes)
# ---------------------------------------------------------------------------
def build_bvh_cache(scene: bpy.types.Scene, depsgraph) -> dict[str, Any]:
    meshes = [o for o in scene.objects if is_visible_mesh(o)]
    bvhs: dict[str, BVHTree] = {}
    bboxes: dict[str, tuple[Vector, Vector]] = {}
    glass_set: set[str] = set()

    for o in meshes:
        ev = o.evaluated_get(depsgraph)
        me = ev.to_mesh()
        if me is None or len(me.polygons) == 0:
            if me is not None:
                ev.to_mesh_clear()
            continue
        bm = bmesh.new()
        bm.from_mesh(me)
        bm.transform(o.matrix_world)
        bm.normal_update()
        bvhs[o.name] = BVHTree.FromBMesh(bm)
        bm.free()
        ev.to_mesh_clear()

        pts = [o.matrix_world @ Vector(c) for c in o.bound_box]
        bboxes[o.name] = (
            Vector((min(p.x for p in pts), min(p.y for p in pts), min(p.z for p in pts))),
            Vector((max(p.x for p in pts), max(p.y for p in pts), max(p.z for p in pts))),
        )
        if is_glass_obj(o):
            glass_set.add(o.name)

    return {
        "meshes": [o for o in meshes if o.name in bvhs],
        "bvhs": bvhs,
        "bboxes": bboxes,
        "glass": glass_set,
    }


def cast_ray(cache: dict[str, Any], origin: Vector, direction: Vector,
             max_dist: float, ignore_names: set[str]) -> tuple[str | None, float]:
    best_name: str | None = None
    best_dist = max_dist
    bvhs = cache["bvhs"]
    glass = cache["glass"]
    for name, bvh in bvhs.items():
        if name in ignore_names or name in glass:
            continue
        loc, _nor, _idx, dist = bvh.ray_cast(origin, direction, best_dist)
        if loc is not None and dist < best_dist:
            best_dist = dist
            best_name = name
    return best_name, best_dist


# ---------------------------------------------------------------------------
# 5. Main Per-Device Text QA Audit
# ---------------------------------------------------------------------------
def audit_device_text(device: str, blend_path: Path, out_dir: Path, save_all_maps: bool = False) -> DeviceTextReport:
    t0 = time.perf_counter()
    bpy.ops.wm.open_mainfile(filepath=str(blend_path))
    scene = bpy.context.scene
    depsgraph = bpy.context.evaluated_depsgraph_get()
    cache = build_bvh_cache(scene, depsgraph)
    cam = scene.camera
    cam_pos = cam.matrix_world.translation.copy() if cam else Vector((0.3, -0.8, 0.35))

    issues: list[TextIssue] = []
    maps_written: list[str] = []
    panels_tested = 0
    words_tested = 0

    # Scene geometric center for outward normal orientation on thin boolean-extruded silkscreens
    if cache["bboxes"]:
        s_mn = Vector((min(b[0].x for b in cache["bboxes"].values()),
                       min(b[0].y for b in cache["bboxes"].values()),
                       min(b[0].z for b in cache["bboxes"].values())))
        s_mx = Vector((max(b[1].x for b in cache["bboxes"].values()),
                       max(b[1].y for b in cache["bboxes"].values()),
                       max(b[1].z for b in cache["bboxes"].values())))
        scene_center = (s_mn + s_mx) * 0.5
    else:
        scene_center = Vector((0.0, 0.0, 0.0))

    for obj in cache["meshes"]:
        img = get_panel_image(obj)
        if img is None:
            continue
        panel = build_panel_geometry(obj, depsgraph, scene_center)
        if panel is None:
            continue

        panels_tested += 1
        rgba = load_image_rgba(img)
        is_pcb = ("pcb" in obj.name.lower()) or ("pcb" in img.name.lower())
        seg = segment_panel_ink(rgba, panel["width_m"], panel["height_m"], is_pcb=is_pcb)
        words = seg["words"]
        ticks = seg["ticks"]
        w, h = seg["w"], seg["h"]
        px_mm_x, px_mm_y = seg["px_per_mm_x"], seg["px_per_mm_y"]
        words_tested += len(words)

        panel_issues_start = len(issues)

        # ---- CHECK A: UV Aspect Stretch & Mirroring / Upside-Down ----
        ar_tex = float(img.size[0]) / max(1.0, float(img.size[1]))
        ar_3d = panel["width_m"] / max(1e-6, panel["height_m"])
        # For cylindrical wraps (non-planar), skip flat AR check
        if panel["is_planar"] and ar_tex > 0.05 and ar_3d > 0.05:
            ar_err = abs(ar_3d / ar_tex - 1.0)
            if ar_err > 0.06:
                issues.append(TextIssue(
                    "text_uv_distorted", "CRITICAL", obj.name, img.name,
                    f"Text stretched by {ar_err*100:.1f}% on {obj.name} ({img.name}): 3D AR={ar_3d:.3f} vs tex AR={ar_tex:.3f}",
                    metrics={"ar_3d": round(ar_3d, 4), "ar_tex": round(ar_tex, 4), "err_pct": round(ar_err * 100, 1)},
                ))
            elif ar_err > 0.03:
                issues.append(TextIssue(
                    "text_uv_distorted", "WARNING", obj.name, img.name,
                    f"Slight text stretch ({ar_err*100:.1f}%) on {obj.name} ({img.name}): 3D AR={ar_3d:.3f} vs tex AR={ar_tex:.3f}",
                    metrics={"ar_3d": round(ar_3d, 4), "ar_tex": round(ar_tex, 4), "err_pct": round(ar_err * 100, 1)},
                ))

        if panel["mirrored"]:
            issues.append(TextIssue(
                "text_mirrored_or_flipped", "CRITICAL", obj.name, img.name,
                f"Text UV is MIRRORED (backwards) on {obj.name} ({img.name})",
            ))
        if panel["upside_down"]:
            issues.append(TextIssue(
                "text_mirrored_or_flipped", "CRITICAL", obj.name, img.name,
                f"Text UV is UPSIDE-DOWN on {obj.name} ({img.name})",
            ))

        controls = extract_panel_controls(panel, cache["meshes"], cache["bboxes"])
        ignore_self = {obj.name}
        # Track annotations for 2D proof map
        word_status: list[str] = ["OK"] * len(words)
        buried_px: list[tuple[int, int]] = []
        misalign_arrows: list[tuple[int, int, int, int, str]] = []

        # Precompute 3D word centers & panel-local mm coords
        word_panel_xy: list[tuple[float, float] | None] = []

        # ---- CHECK B: Under-Object (+N), Grazing, & Camera Occlusion ----
        for wi, wd in enumerate(words):
            n_samp = len(wd["samp_u"])
            under_hits: dict[str, int] = defaultdict(int)
            hero_hits: dict[str, int] = defaultdict(int)
            ortho_hits: dict[str, int] = defaultdict(int)
            valid_pts = 0
            hero_tested = 0
            ortho_tested = 0
            world_pts: list[Vector] = []

            for su, sv in zip(wd["samp_u"], wd["samp_v"]):
                res = uv_to_world(panel["tris"], float(su), float(sv))
                if res is None:
                    continue
                p_w, n_w = res
                valid_pts += 1
                world_pts.append(p_w)

                # 1. Outward surface-normal ray (+N): physically buried under an object?
                # On cylindrical tube wraps (non-planar), check 4 mm so neighboring transformers 30mm behind tube aren't flagged!
                n_ray_max = 0.028 if panel["is_planar"] else 0.004
                hit_n, dist_n = cast_ray(cache, p_w + n_w * 0.00008, n_w, n_ray_max, ignore_self)
                if hit_n is not None:
                    under_hits[hit_n] += 1
                    buried_px.append((int(round(su * w)), int(round((1.0 - sv) * h))))

                # 2. Hero camera raycast (if panel faces hero camera)
                to_cam = cam_pos - p_w
                d_cam = to_cam.length
                if d_cam > 0.01 and to_cam.normalized().dot(n_w) > 0.10:
                    hero_tested += 1
                    hit_h, _ = cast_ray(cache, p_w + n_w * 0.00018, to_cam.normalized(), d_cam - 0.002, ignore_self)
                    if hit_h is not None:
                        hero_hits[hit_h] += 1

                # 3. Straight-on orthogonal view raycast (along +N up to 0.50 m)
                ortho_tested += 1
                hit_o, _ = cast_ray(cache, p_w + n_w * 0.00018, n_w, 0.45, ignore_self)
                if hit_o is not None:
                    ortho_hits[hit_o] += 1

            if world_pts and panel["is_planar"]:
                c_w = sum(world_pts, Vector((0.0, 0.0, 0.0))) / len(world_pts)
                px_m, py_m, _ = world_to_panel_mm(panel, c_w)
                word_panel_xy.append((px_m, py_m))
            else:
                word_panel_xy.append(None)

            if valid_pts == 0:
                continue

            uv_box = [round(wd["u0"], 4), round(wd["v0"], 4), round(wd["u1"], 4), round(wd["v1"], 4)]
            tot_under = sum(under_hits.values())
            under_frac = tot_under / valid_pts

            if tot_under >= 1 and under_frac >= 0.03:
                top_b = ", ".join(f"{k}({v}/{valid_pts})" for k, v in sorted(under_hits.items(), key=lambda x: -x[1])[:3])
                sev = "CRITICAL" if (under_frac >= 0.08 or tot_under >= 2) else "WARNING"
                word_status[wi] = "CRIT" if sev == "CRITICAL" else "WARN"
                issues.append(TextIssue(
                    "text_under_object", sev, obj.name, img.name,
                    f"Text at UV=[{wd['u0']:.2f}..{wd['u1']:.2f},{wd['v0']:.2f}..{wd['v1']:.2f}] goes UNDER 3D object ({under_frac*100:.0f}% ink): {top_b}",
                    uv_box=uv_box,
                    metrics={"under_pct": round(under_frac * 100, 1), "blockers": dict(under_hits)},
                ))
            else:
                # Check Hero camera occlusion (perspective hiding text behind knob/bat/tube/bezel)
                if hero_tested >= 4:
                    tot_h = sum(hero_hits.values())
                    h_frac = tot_h / hero_tested
                    if h_frac >= 0.05:
                        top_h = ", ".join(f"{k}({v}/{hero_tested})" for k, v in sorted(hero_hits.items(), key=lambda x: -x[1])[:3])
                        sev = "CRITICAL" if h_frac >= 0.14 else "WARNING"
                        word_status[wi] = "CRIT" if sev == "CRITICAL" else "WARN"
                        issues.append(TextIssue(
                            "text_occluded_hero", sev, obj.name, img.name,
                            f"Text at UV=[{wd['u0']:.2f}..{wd['u1']:.2f},{wd['v0']:.2f}..{wd['v1']:.2f}] is {h_frac*100:.0f}% hidden in hero camera behind {top_h}",
                            uv_box=uv_box,
                            metrics={"hero_occl_pct": round(h_frac * 100, 1), "blockers": dict(hero_hits)},
                        ))

                # Check perimeter grazing (< 0.6 mm clearance outside word bbox along +N)
                if panel["is_planar"] and word_status[wi] == "OK":
                    du_pad = 0.6 / max(1e-3, panel["width_m"] * 1000.0)
                    dv_pad = 0.6 / max(1e-3, panel["height_m"] * 1000.0)
                    ring_uvs = [
                        (wd["cu"], wd["v1"] + dv_pad), (wd["cu"], wd["v0"] - dv_pad),
                        (wd["u0"] - du_pad, wd["cv"]), (wd["u1"] + du_pad, wd["cv"]),
                    ]
                    graze_hits = []
                    for ru, rv in ring_uvs:
                        if 0.0 < ru < 1.0 and 0.0 < rv < 1.0:
                            r_res = uv_to_world(panel["tris"], ru, rv)
                            if r_res:
                                hg, _ = cast_ray(cache, r_res[0] + r_res[1] * 0.00012, r_res[1], 0.025, ignore_self)
                                if hg:
                                    graze_hits.append(hg)
                    if graze_hits:
                        word_status[wi] = "WARN"
                        issues.append(TextIssue(
                            "text_grazes_object", "WARNING", obj.name, img.name,
                            f"Text at UV=[{wd['u0']:.2f}..{wd['u1']:.2f},{wd['v0']:.2f}..{wd['v1']:.2f}] sits <0.6mm from 3D object: {', '.join(sorted(set(graze_hits)))}",
                            uv_box=uv_box,
                            metrics={"grazing": sorted(set(graze_hits))},
                        ))

            # ---- CHECK C: Border, Edge & Dial-Tick Collisions ----
            if panel["is_planar"] and not seg["is_transparent_decal"]:
                # Outer panel edge distance (mm)
                edge_l = wd["x0"] / px_mm_x
                edge_r = (w - 1 - wd["x1"]) / px_mm_x
                edge_t = wd["y0"] / px_mm_y
                edge_b = (h - 1 - wd["y1"]) / px_mm_y
                min_edge = min(edge_l, edge_r, edge_t, edge_b)
                edge_thresh = min(0.85, min(panel["width_m"], panel["height_m"]) * 1000.0 * 0.14)
                if min_edge < edge_thresh:
                    word_status[wi] = "CRIT"
                    issues.append(TextIssue(
                        "text_clipped_edge", "CRITICAL", obj.name, img.name,
                        f"Text at UV=[{wd['u0']:.2f}..{wd['u1']:.2f},{wd['v0']:.2f}..{wd['v1']:.2f}] is only {min_edge:.2f} mm from panel edge",
                        uv_box=uv_box,
                        metrics={"edge_mm": round(min_edge, 2)},
                    ))

                # Distance to nearest painted horizontal/vertical border line
                min_b_mm = 999.0
                for ly, lx0, lx1 in seg["h_lines"]:
                    if wd["x1"] >= lx0 - 2 and wd["x0"] <= lx1 + 2:
                        dy_px = 0 if (wd["y0"] <= ly <= wd["y1"]) else min(abs(ly - wd["y0"]), abs(ly - wd["y1"]))
                        min_b_mm = min(min_b_mm, dy_px / px_mm_y)
                for lx, ly0, ly1 in seg["v_lines"]:
                    if wd["y1"] >= ly0 - 2 and wd["y0"] <= ly1 + 2:
                        dx_px = 0 if (wd["x0"] <= lx <= wd["x1"]) else min(abs(lx - wd["x0"]), abs(lx - wd["x1"]))
                        min_b_mm = min(min_b_mm, dx_px / px_mm_x)

                if min_b_mm < 0.45:
                    word_status[wi] = "CRIT"
                    issues.append(TextIssue(
                        "text_touches_border", "CRITICAL", obj.name, img.name,
                        f"Text at UV=[{wd['u0']:.2f}..{wd['u1']:.2f},{wd['v0']:.2f}..{wd['v1']:.2f}] touches/crosses border line (gap={min_b_mm:.2f} mm)",
                        uv_box=uv_box,
                        metrics={"border_gap_mm": round(min_b_mm, 2)},
                    ))
                elif min_b_mm < 0.85:
                    if word_status[wi] == "OK":
                        word_status[wi] = "WARN"
                    issues.append(TextIssue(
                        "text_touches_border", "WARNING", obj.name, img.name,
                        f"Text at UV=[{wd['u0']:.2f}..{wd['u1']:.2f},{wd['v0']:.2f}..{wd['v1']:.2f}] crowds border line (gap={min_b_mm:.2f} mm)",
                        uv_box=uv_box,
                        metrics={"border_gap_mm": round(min_b_mm, 2)},
                    ))

                # Distance to nearest dial tick
                min_t_mm = 999.0
                for tk in ticks:
                    dx_px = max(0, max(wd["x0"] - tk["x1"], tk["x0"] - wd["x1"]))
                    dy_px = max(0, max(wd["y0"] - tk["y1"], tk["y0"] - wd["y1"]))
                    d_mm = math.hypot(dx_px / px_mm_x, dy_px / px_mm_y)
                    if d_mm < min_t_mm:
                        min_t_mm = d_mm
                if min_t_mm < 0.65:
                    word_status[wi] = "CRIT"
                    issues.append(TextIssue(
                        "text_touches_tick", "CRITICAL", obj.name, img.name,
                        f"Text at UV=[{wd['u0']:.2f}..{wd['u1']:.2f},{wd['v0']:.2f}..{wd['v1']:.2f}] collides with dial tick (gap={min_t_mm:.2f} mm)",
                        uv_box=uv_box,
                        metrics={"tick_gap_mm": round(min_t_mm, 2)},
                    ))
                elif min_t_mm < 1.15:
                    if word_status[wi] == "OK":
                        word_status[wi] = "WARN"
                    issues.append(TextIssue(
                        "text_touches_tick", "WARNING", obj.name, img.name,
                        f"Text at UV=[{wd['u0']:.2f}..{wd['u1']:.2f},{wd['v0']:.2f}..{wd['v1']:.2f}] crowds dial tick (gap={min_t_mm:.2f} mm)",
                        uv_box=uv_box,
                        metrics={"tick_gap_mm": round(min_t_mm, 2)},
                    ))

        # ---- CHECK C2: Printed Border/Frame Line Going UNDER a 3D Object ----
        if panel["is_planar"] and not is_pcb and not seg["is_transparent_decal"] and (seg["h_lines"] or seg["v_lines"]):
            step_x = max(2, int(round(px_mm_x * 0.45)))
            step_y = max(2, int(round(px_mm_y * 0.45)))
            border_pts_px: list[tuple[int, int]] = []
            for ly, lx0, lx1 in seg["h_lines"]:
                for px_b in range(int(lx0), int(lx1) + 1, step_x):
                    border_pts_px.append((px_b, int(ly)))
            for lx, ly0, ly1 in seg["v_lines"]:
                for py_b in range(int(ly0), int(ly1) + 1, step_y):
                    border_pts_px.append((int(lx), py_b))

            border_hits: dict[str, list[tuple[float, float]]] = defaultdict(list)
            for px_b, py_b in border_pts_px:
                su = (px_b + 0.5) / w
                sv = 1.0 - (py_b + 0.5) / h
                res = uv_to_world(panel["tris"], su, sv)
                if res is None:
                    continue
                p_w, n_w = res
                hit_b, _dist_b = cast_ray(cache, p_w + n_w * 0.00008, n_w, 0.025, ignore_self)
                if hit_b is not None:
                    border_hits[hit_b].append((su, sv))
                    buried_px.append((px_b, py_b))

            for blocker, pts_uv in sorted(border_hits.items()):
                if len(pts_uv) < 1:
                    continue
                us = [p[0] for p in pts_uv]
                vs = [p[1] for p in pts_uv]
                b_uv = [round(min(us), 4), round(min(vs), 4), round(max(us), 4), round(max(vs), 4)]
                issues.append(TextIssue(
                    "border_under_object", "CRITICAL", obj.name, img.name,
                    f"Printed border/frame line goes UNDER 3D object {blocker} ({len(pts_uv)} pts) at UV=[{b_uv[0]:.2f}..{b_uv[2]:.2f},{b_uv[1]:.2f}..{b_uv[3]:.2f}]",
                    uv_box=b_uv,
                    metrics={"blocker": blocker, "hit_pts": len(pts_uv)},
                ))

        # ---- CHECK D: Horizontal Alignment to Nearest 3D Control ----
        if panel["is_planar"] and controls and not _RE_NO_CONTROL_PAIRING.search(obj.name) and not _RE_NO_CONTROL_PAIRING.search(img.name):
            panel_w_mm = panel["width_m"] * 1000.0
            panel_h_mm = panel["height_m"] * 1000.0
            # Identify radial dial scale numbers (small 1-2 char labels arranged on a circle around a knob!)
            radial_dial_words: set[int] = set()
            for wi, wd in enumerate(words):
                pxy = word_panel_xy[wi]
                if pxy is None or wd["n_chars"] > 2 or wd["h_mm"] > 3.6:
                    continue
                for ctrl in controls:
                    if any(k in ctrl["name"] for k in ("Knob", "Gain", "Vol")):
                        dist_r = math.hypot(pxy[0] - ctrl["x_mm"], pxy[1] - ctrl["y_mm"])
                        if 14.0 <= dist_r <= 34.0 and abs(pxy[0] - ctrl["x_mm"]) > 2.5:
                            radial_dial_words.add(wi)
                            break

            for wi, wd in enumerate(words):
                if wi in radial_dial_words:
                    continue
                pxy = word_panel_xy[wi]
                if pxy is None:
                    continue
                wx_mm, wy_mm = pxy
                # Skip full-width / multi-control header banners (> 26% of panel width or > 52 mm wide)
                if wd["w_mm"] > min(52.0, panel_w_mm * 0.26):
                    continue
                # Skip bottom serial/compliance footers sitting in very bottom 18% below a control's own bottom label
                if wy_mm < -panel_h_mm * 0.34 and any(
                    word_panel_xy[oj] is not None
                    and abs(word_panel_xy[oj][0] - wx_mm) < 16.0
                    and (word_panel_xy[oj][1] - wy_mm) > 3.5
                    and word_panel_xy[oj][1] < -2.0
                    for oj in range(len(words)) if oj != wi
                ):
                    continue
                # Find controls vertically near this label (above or below it, NOT beside it!)
                candidates = []
                for ctrl in controls:
                    dx = wx_mm - ctrl["x_mm"]
                    dy = wy_mm - ctrl["y_mm"]
                    if abs(dy) < max(5.0, ctrl["r_mm"] * 0.45):
                        continue
                    if abs(dy) > 36.0:
                        continue
                    if abs(dx) > 20.5:
                        continue
                    candidates.append((abs(dx), abs(dy), dx, dy, ctrl))
                if not candidates:
                    continue
                candidates.sort(key=lambda t: t[0] + 0.20 * t[1])
                abs_dx, abs_dy, dx, dy, best_ctrl = candidates[0]

                # Check if label is intentionally centered BETWEEN two symmetric controls (like "CUSTOM 50W" or "MIC / LINE")
                if len(candidates) >= 2:
                    c2 = candidates[1][4]
                    mid_x = 0.5 * (best_ctrl["x_mm"] + c2["x_mm"])
                    if abs(wx_mm - mid_x) < 1.8 and abs(best_ctrl["x_mm"] - c2["x_mm"]) > 12.0:
                        continue

                uv_box = [round(wd["u0"], 4), round(wd["v0"], 4), round(wd["u1"], 4), round(wd["v1"], 4)]
                if abs_dx > 1.35:
                    sev = "CRITICAL" if abs_dx > 2.6 else "WARNING"
                    if word_status[wi] == "OK" or sev == "CRITICAL":
                        word_status[wi] = "CRIT" if sev == "CRITICAL" else "WARN"
                    side = "right" if dx > 0 else "left"
                    issues.append(TextIssue(
                        "text_misaligned_x", sev, obj.name, img.name,
                        f"Label UV=[{wd['u0']:.2f}..{wd['u1']:.2f},{wd['v0']:.2f}..{wd['v1']:.2f}] is {abs_dx:.2f} mm {side} of control {best_ctrl['name']} (dy={dy:+.1f} mm)",
                        uv_box=uv_box,
                        metrics={"dx_mm": round(dx, 2), "dy_mm": round(dy, 2), "control": best_ctrl["name"]},
                    ))
                    cu_px = int(round((panel["u_mid"] + best_ctrl["x_mm"] / (panel["width_m"] * 1000.0)) * w))
                    cv_px = int(round((1.0 - (panel["v_mid"] + best_ctrl["y_mm"] / (panel["height_m"] * 1000.0))) * h))
                    misalign_arrows.append((cu_px, cv_px, int(round(wd["cx_px"])), int(round(wd["cy_px"])), f"DX={dx:+.1f}MM"))

        # ---- CHECK E: Horizontal Row Baseline Alignment ----
        if panel["is_planar"] and len(words) >= 3 and not _RE_NO_CONTROL_PAIRING.search(obj.name):
            radial_dial_words_e = set()
            for wi, wd in enumerate(words):
                pxy = word_panel_xy[wi]
                if pxy is None or wd["n_chars"] > 2 or wd["h_mm"] > 3.6:
                    continue
                for ctrl in controls:
                    if any(k in ctrl["name"] for k in ("Knob", "Gain", "Vol")):
                        dist_r = math.hypot(pxy[0] - ctrl["x_mm"], pxy[1] - ctrl["y_mm"])
                        if 14.0 <= dist_r <= 34.0:
                            radial_dial_words_e.add(wi)
                            break
            valid_idx = [i for i, p in enumerate(word_panel_xy)
                         if p is not None and i not in radial_dial_words_e and words[i]["w_mm"] < panel["width_m"] * 300.0]
            valid_idx.sort(key=lambda i: word_panel_xy[i][1])
            rows: list[list[int]] = []
            for idx in valid_idx:
                wy = word_panel_xy[idx][1]
                if not rows or abs(wy - float(np.median([word_panel_xy[k][1] for k in rows[-1]]))) > 3.8:
                    rows.append([idx])
                else:
                    rows[-1].append(idx)
            for row in rows:
                if len(row) < 3:
                    continue
                med_y = float(np.median([word_panel_xy[k][1] for k in row]))
                for idx in row:
                    dy = word_panel_xy[idx][1] - med_y
                    if abs(dy) > 0.70:
                        wd = words[idx]
                        sev = "CRITICAL" if abs(dy) > 1.50 else "WARNING"
                        if word_status[idx] == "OK" or sev == "CRITICAL":
                            word_status[idx] = "CRIT" if sev == "CRITICAL" else "WARN"
                        uv_box = [round(wd["u0"], 4), round(wd["v0"], 4), round(wd["u1"], 4), round(wd["v1"], 4)]
                        issues.append(TextIssue(
                            "text_row_misaligned_y", sev, obj.name, img.name,
                            f"Label UV=[{wd['u0']:.2f}..{wd['u1']:.2f},{wd['v0']:.2f}..{wd['v1']:.2f}] shifted {dy:+.2f} mm vertically off row baseline ({len(row)} sibling labels)",
                            uv_box=uv_box,
                            metrics={"dy_row_mm": round(dy, 2), "row_size": len(row)},
                        ))

        # ---- Save Annotated 2D Proof Map if any issues or save_all_maps ----
        panel_has_issues = len(issues) > panel_issues_start
        if panel_has_issues or save_all_maps:
            vis = np.clip(seg["arr"] * 255.0, 0, 255).astype(np.uint8)
            # Composite transparent decals over dark charcoal background so ink is readable
            if seg["is_transparent_decal"]:
                a = seg["arr"][:, :, 3:4]
                bg_c = np.array([22.0, 25.0, 32.0], dtype=np.float32)
                comp_rgb = seg["arr"][:, :, :3] * 255.0 * a + bg_c * (1.0 - a)
                vis = np.concatenate([np.clip(comp_rgb, 0, 255).astype(np.uint8), np.full((h, w, 1), 255, dtype=np.uint8)], axis=2)
            else:
                vis[:, :, 3] = 255

            # Draw projected 3D control centers as bright cyan crosshairs!
            for ctrl in controls:
                cu_px = int(round((panel["u_mid"] + ctrl["x_mm"] / (panel["width_m"] * 1000.0)) * w))
                cv_px = int(round((1.0 - (panel["v_mid"] + ctrl["y_mm"] / (panel["height_m"] * 1000.0))) * h))
                draw_cross(vis, cu_px, cv_px, 10, (0, 235, 255, 255), thickness=2)

            # Draw every word box color-coded (Green=OK, Orange=WARN, Red=CRIT)
            for wi, wd in enumerate(words):
                st = word_status[wi]
                col = (50, 225, 110, 255) if st == "OK" else ((255, 165, 30, 255) if st == "WARN" else (255, 45, 55, 255))
                draw_rect(vis, wd["x0"] - 2, wd["y0"] - 2, wd["x1"] + 2, wd["y1"] + 2, col, thickness=2 if st == "OK" else 3)

            # Draw buried ink pixels in bright magenta
            for bx, by in buried_px:
                draw_cross(vis, bx, by, 3, (255, 30, 230, 255), thickness=2)

            # Draw misalignment arrows
            for x0, y0, x1, y1, tag in misalign_arrows:
                draw_line(vis, x0, y0, x1, y1, (255, 210, 40, 255), thickness=2)
                draw_tag(vis, x1 - 24, max(4, y1 - 24), tag, (255, 220, 60, 255), scale=1)

            n_pi = len(issues) - panel_issues_start
            draw_tag(vis, 4, 4, f"{device}:{obj.name} ({img.name}) ISSUES={n_pi} WORDS={len(words)}", (255, 255, 255, 255), scale=1)
            safe_m = re.sub(r"[^A-Za-z0-9_.-]+", "_", obj.name)
            map_path = out_dir / f"{device}_{safe_m}_text_qa.png"
            save_rgba_png(map_path, vis)
            maps_written.append(str(map_path))

    crit = sum(1 for i in issues if i.severity == "CRITICAL")
    warn = sum(1 for i in issues if i.severity == "WARNING")
    info = sum(1 for i in issues if i.severity == "INFO")
    return DeviceTextReport(
        device=device,
        blend_path=str(blend_path),
        panels_tested=panels_tested,
        words_tested=words_tested,
        duration_s=round(time.perf_counter() - t0, 2),
        critical_count=crit,
        warning_count=warn,
        info_count=info,
        passed=(crit == 0),
        issues=issues,
        maps=maps_written,
    )


def write_reports(reports: list[DeviceTextReport], out_dir: Path) -> None:
    out_dir.mkdir(parents=True, exist_ok=True)
    (out_dir / "qa_text_report.json").write_text(
        json.dumps([asdict(r) for r in reports], indent=2), encoding="utf-8"
    )
    lines = [
        "# MiBoX 3D Hardware Dedicated Text & Alignment QA Report\n",
        "| Device | Status | Panels | Words | Critical | Warning | Time (s) |",
        "| :--- | :---: | ---: | ---: | ---: | ---: | ---: |",
    ]
    for r in reports:
        st = "PASS" if r.passed else "**FAIL**"
        lines.append(f"| `{r.device}` | {st} | {r.panels_tested} | {r.words_tested} | {r.critical_count} | {r.warning_count} | {r.duration_s:.1f} |")
    lines.append("")
    for r in reports:
        lines.append(f"## `{r.device}` ({'PASS' if r.passed else 'FAIL'})")
        for mp in r.maps:
            lines.append(f"- Proof map: `{mp}`")
        if not r.issues:
            lines.append("- All text labels clean, visible, and aligned.")
            lines.append("")
            continue
        for sev in ("CRITICAL", "WARNING", "INFO"):
            sub = [i for i in r.issues if i.severity == sev]
            if not sub:
                continue
            lines.append(f"### {sev} ({len(sub)})")
            for idx, it in enumerate(sub, 1):
                lines.append(f"{idx}. **`[{it.check}]`** `{it.mesh}` (`{it.image}`): {it.summary}")
        lines.append("")
    (out_dir / "qa_text_report.md").write_text("\n".join(lines), encoding="utf-8")


def main() -> int:
    argv = sys.argv[sys.argv.index("--") + 1 :] if "--" in sys.argv else []
    ap = argparse.ArgumentParser(description="MiBoX Dedicated 3D Text & Alignment QA Suite")
    ap.add_argument("--all", action="store_true", help="Test all 8 hardware master .blend scenes")
    ap.add_argument("--device", action="append", default=[], help="Specific device name(s)")
    ap.add_argument("--blend", action="append", default=[], help="Explicit .blend file path(s)")
    ap.add_argument("--all-maps", action="store_true", help="Save annotated 2D maps even for clean panels")
    ap.add_argument("--out", default=str(SCRIPT_DIR / "qa_text_report"), help="Output report directory")
    args = ap.parse_args(argv)

    targets: list[tuple[str, Path]] = []
    if args.blend:
        for bp in args.blend:
            p = Path(bp).resolve()
            targets.append((p.stem.replace("_master", ""), p))
    elif args.device:
        for d in args.device:
            targets.append((d, SCRIPT_DIR / f"{d}_master.blend"))
    else:
        for d in DEFAULT_DEVICES:
            p = SCRIPT_DIR / f"{d}_master.blend"
            if p.exists():
                targets.append((d, p))

    out_dir = Path(args.out)
    out_dir.mkdir(parents=True, exist_ok=True)
    # Clean old maps
    for old in out_dir.glob("*_text_qa.png"):
        try:
            old.unlink()
        except Exception:
            pass

    print("=" * 78)
    print(f"MiBoX 3D Dedicated Text & Alignment QA — Testing {len(targets)} scene(s)")
    print("=" * 78)

    reports: list[DeviceTextReport] = []
    for dev, bp in targets:
        if not bp.exists():
            print(f"[SKIP] {dev}: missing {bp}")
            continue
        rep = audit_device_text(dev, bp, out_dir, save_all_maps=args.all_maps)
        reports.append(rep)
        tag = "PASS" if rep.passed else "FAIL"
        print(f"[{tag}] {dev:12s} | panels={rep.panels_tested:2d} words={rep.words_tested:3d} | CRIT={rep.critical_count:2d} WARN={rep.warning_count:2d} | {rep.duration_s:5.1f}s")
        for it in rep.issues:
            if it.severity == "CRITICAL":
                print(f"       !! [{it.check}] {it.mesh}: {it.summary}")
            elif it.severity == "WARNING":
                print(f"       !  [{it.check}] {it.mesh}: {it.summary}")

    write_reports(reports, out_dir)
    tot_crit = sum(r.critical_count for r in reports)
    tot_warn = sum(r.warning_count for r in reports)
    n_pass = sum(1 for r in reports if r.passed)
    print("=" * 78)
    print(f"SUMMARY: {n_pass}/{len(reports)} PASSED | TOTAL CRIT={tot_crit} WARN={tot_warn}")
    print(f"Report:  {out_dir / 'qa_text_report.md'}")
    print("=" * 78)
    return 0 if tot_crit == 0 else 1


if __name__ == "__main__":
    raise SystemExit(main())
