"""100% Original CC0-1.0 Blender 5.3.1 builder & Cycles OptiX renderer for
MiBoX's 3 remaining saturation hardware units (`satFold`, `satGlass`, `satDigital`):
  1. Wavefolder -> fold_master.blend    (MiBoX WF-259 West-Coast folder + 4 cable/toggle overlays)
  2. Glass      -> glass_master.blend   (MiBoX CR-1 Optical crystal prism saturator + 3 glow passes)
  3. Digital    -> digital_master.blend (MiBoX AD-12 Vintage studio PCM converter + 5 DAC/IC loadouts)

Macro-hardware edition: real boolean-cut hollow 3.5mm patch jacks, hollow 75-ohm
BNC connectors, full 360-deg anodized rear service panels (XLR/TRS/BNC/Fuse/IEC),
dispersive beveled BK7 optical prisms with brass gimbal clamps, CRT phosphor
graticule behind curved borosilicate glass, multi-part reflector jewel LEDs,
and routed copper-trace DAC/IC cartridges with DIP legs & SMD components.

Usage:
  & "C:\\Program Files\\Blender Foundation\\Blender 5.3\\blender.exe" -b -P Assets\\models\\Cycles3D\\build_sat_trio_3d.py -- full
"""
from __future__ import annotations

import json
import math
import sys
from pathlib import Path

import bpy
import bmesh
from mathutils import Euler, Vector

SCRIPT_DIR = Path(__file__).resolve().parent
if str(SCRIPT_DIR) not in sys.path:
    sys.path.insert(0, str(SCRIPT_DIR))

import studio_common as sc

TEX_DIR = SCRIPT_DIR / "_cc0_tex"
TMP_DIR = SCRIPT_DIR / "_tmp_sat_trio"
TILE_W, TILE_H = 560, 320
GLOW_W, GLOW_H = 280, 160


def _theme_exposure(theme: str) -> float:
    return {
        "darkMetal": 0.04,
        "charcoal": 0.02,
        "metal": -0.20,
        "user": -0.10,
        "ivory": -0.26,
        "whiteMonster": -0.36,
    }.get(theme, -0.10)


def _finish_studio(scene, target, cam_pos, lens_mm, scale, exp, transparent, samples, w=TILE_W, h=TILE_H):
    sc.setup_cycles_optix(scene, width=w, height=h, samples=samples,
                          transparent=transparent, exposure=exp)
    sc.disable_caustics(scene, 2.5)
    sc.set_world_studio_gradient(scene, (0.032, 0.036, 0.046, 1.0),
                                 (0.18, 0.20, 0.24, 1.0), strength=0.62)
    rig = sc.setup_studio_rig(target=target, scale=scale, key_mult=1.08)
    rig["ground"].location.z = 0.0
    cam = sc.setup_camera("SatCam", cam_pos, target, lens_mm=lens_mm)
    return rig, cam


def _add_feet(w: float, d: float, fh: float, theme: str, sh, col) -> None:
    trim = sh["brass"] if theme in ("ivory", "user") else sh["steel"]
    for sx in (-1.0, 1.0):
        for sy in (-1.0, 1.0):
            fx, fy = sx * (w * 0.5 - 0.044), sy * (d * 0.5 - 0.032)
            sc.add_knurled_cylinder(f"FootR_{sx:.0f}_{sy:.0f}", 0.017, fh * 0.58, ribs=24, rib_depth=0.00035,
                                    location=(fx, fy, fh * 0.29), bevel=0.0012, mat=sh["rubber"], col=col)
            sc.add_cylinder(f"FootC_{sx:.0f}_{sy:.0f}", 0.019, fh * 0.44, (fx, fy, fh * 0.78),
                            segments=48, bevel=0.0011, mat=trim, col=col)


def _add_face_corner_screws(pfx: str, fy: float, cz: float, sh, col) -> None:
    """4 recessed front faceplate corner hex screws strictly outside the 74px border pinstripe."""
    for sx in (-1.0, 1.0):
        for sz in (-1.0, 1.0):
            sc.add_hex_screw(
                f"{pfx}FaceScr_{int(sx)}_{int(sz)}",
                (sx * 0.1282, fy - 0.0026, cz + sz * 0.0305),
                radius=0.0021, height=0.0014,
                rot=(math.pi * 0.5, 0.0, 0.0), mat=sh["chrome"], col=col,
            )


def _cut_recessed_side_vents(cheek_obj, sx: float, w_total: float, y_center: float, z_center: float,
                             count: int, slot_len: float, slot_h: float, spacing: float, col) -> None:
    """Boolean-mill REAL 3.6mm-deep recessed cooling vent channels cleanly into a side cheek."""
    x_cut = sx * (w_total * 0.5 - 0.0014)
    start = -0.5 * (count - 1) * spacing
    for i in range(count):
        z_s = z_center + start + i * spacing
        cutter = sc.add_beveled_box(
            f"_{cheek_obj.name}_VentCut_{i}",
            (0.0044, slot_len, slot_h),
            (x_cut, y_center, z_s),
            bevel=0.0, col=col,
        )
        sc.apply_boolean_cut(cheek_obj, cutter, operation="DIFFERENCE", remove_cutter=True)


def _add_sculpted_keycap(name: str, center: tuple[float, float, float], w: float, h: float, d: float,
                         mat, lbl_tex: Path | None, col) -> bpy.types.Object:
    """Tactile tapered studio push-button keycap with a subtle concave front finger dish & engraved face."""
    cx, cy, cz = center
    mesh = bpy.data.meshes.new(name)
    bm = bmesh.new()
    hw0, hh0 = w * 0.5, h * 0.5
    hw1, hh1 = w * 0.43, h * 0.43
    y_back, y_front, y_dish = d * 0.5, -d * 0.5, -d * 0.5 + 0.00055
    b_ring = [bm.verts.new((-hw0, y_back, -hh0)), bm.verts.new((hw0, y_back, -hh0)),
              bm.verts.new((hw0, y_back, hh0)), bm.verts.new((-hw0, y_back, hh0))]
    f_ring = [bm.verts.new((-hw1, y_front, -hh1)), bm.verts.new((hw1, y_front, -hh1)),
              bm.verts.new((hw1, y_front, hh1)), bm.verts.new((-hw1, y_front, hh1))]
    hw2, hh2 = w * 0.30, h * 0.30
    d_ring = [bm.verts.new((-hw2, y_dish, -hh2)), bm.verts.new((hw2, y_dish, -hh2)),
              bm.verts.new((hw2, y_dish, hh2)), bm.verts.new((-hw2, y_dish, hh2))]
    bm.faces.new(list(reversed(b_ring)))
    for i in range(4):
        j = (i + 1) % 4
        bm.faces.new((b_ring[i], b_ring[j], f_ring[j], f_ring[i]))
        bm.faces.new((f_ring[i], f_ring[j], d_ring[j], d_ring[i]))
    bm.faces.new(d_ring)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(mesh)
    bm.free()
    obj = bpy.data.objects.new(name, mesh)
    obj.location = Vector(center)
    sc.add_bevel(obj, 0.00065, segments=2, angle_deg=32.0)
    sc.smooth_shade(obj)
    obj.data.materials.append(mat)
    sc.link_obj(obj, col)
    if lbl_tex is not None and lbl_tex.exists():
        kmat = sc.make_image_mat(f"{name}_LblM", lbl_tex, metallic=0.65, roughness=0.30, engraved_bump=0.06)
        sc.add_uv_plane(f"{name}_Lbl", w * 0.54, w * 0.54, (cx, cy + y_dish - 0.00012, cz),
                        rot=(math.pi * 0.5, 0.0, 0.0), mat=kmat, col=col)
    return obj


def _add_rear_corner_screws(pfx: str, pw: float, ph: float, ry: float, cz: float, sh, col) -> None:
    for sx in (-1.0, 1.0):
        for sz in (-1.0, 1.0):
            sc.add_hex_screw(
                f"{pfx}RearScr_{int(sx)}_{int(sz)}",
                (sx * (pw * 0.5 - 0.006), ry + 0.0018, cz + sz * (ph * 0.5 - 0.006)),
                radius=0.0017, height=0.0012,
                rot=(-math.pi * 0.5, 0.0, 0.0), mat=sh["chrome"], col=col,
            )


# ===========================================================================
# 1. WAVEFOLDER (MiBoX WF-259 West-Coast Analog Wavefolder)
# ===========================================================================
def build_wavefolder(theme: str):
    sc.clear_scene()
    scene = bpy.context.scene
    tm = sc.make_theme_materials(theme)
    sh = sc.make_shared_mats()
    col = sc.create_collection("FoldChassis")
    ov_col = sc.create_collection("FoldOverlay")
    is_light = theme in ("ivory", "whiteMonster")

    W, D, FH, BH = 0.304, 0.210, 0.016, 0.088
    FY, RY, CZ = -D * 0.5, D * 0.5, FH + BH * 0.5

    cheek_mat = sc.make_walnut_mat("WF_Walnut", 0.96) if theme in ("ivory", "user") else tm["trim"]
    shell_mat = tm["body"] if theme != "darkMetal" else sc.make_pbr_mat(
        "WF_Shell", (0.068, 0.072, 0.088), 0.84, 0.30, anisotropic=0.62)
    face_mat = sc.make_image_mat("WF_Face", TEX_DIR / ("fold_face_light.png" if is_light else "fold_face_dark.png"),
                                 metallic=0.25 if not is_light else 0.0, roughness=0.38 if not is_light else 0.72)
    recess_mat = sc.make_pbr_mat("WF_Recess", (0.015, 0.017, 0.022), 0.72, 0.48)
    _add_feet(W, D, FH, theme, sh, col)

    # Clean 0.25mm dado press-fit of Core into side cheeks (0.00mm air gap AND <0.5mm overlap -> zero float, zero clip!)
    core = sc.add_beveled_box("WFCore", (W - 0.0375, D - 0.010, BH), (0.0, 0.0, CZ), bevel=0.0010, segments=2, mat=shell_mat, col=col)
    for sx in (-1.0, 1.0):
        cheek = sc.add_beveled_box(f"WFCheek_{sx:.0f}", (0.019, D, BH + 0.004), (sx * (W * 0.5 - 0.0095), 0.0, CZ),
                                   bevel=0.0010, segments=2, mat=cheek_mat, col=col)
        _cut_recessed_side_vents(cheek, sx, W, 0.018, CZ, 4, 0.078, 0.0040, 0.010, col)

    # Top brushed aluminum deck + 3 metallic shielded West-Coast folder cans (always metal, never wood!) + heatsink fins
    top_z = FH + BH
    sc.add_beveled_box("WFTopDeck", (W - 0.044, D - 0.024, 0.004), (0.0, 0.004, top_z + 0.002),
                       bevel=0.0008, mat=sh["black_metal"] if is_light else sh["steel"], col=col)
    can_side_mat = sh["brass"] if theme in ("ivory", "user") else tm["trim"]
    for mi, mx in enumerate((-0.076, 0.0, 0.076)):
        sc.add_beveled_box(f"WFCan_{mi}", (0.056, 0.072, 0.016), (mx, 0.024, top_z + 0.012),
                           bevel=0.0016, segments=2, mat=sh["black_metal"] if mi == 1 else can_side_mat, col=col)
        for sx in (-0.020, 0.020):
            for sy in (-0.026, 0.026):
                sc.add_hex_screw(f"WFCanScr_{mi}_{sx:.3f}_{sy:.3f}", (mx + sx, 0.024 + sy, top_z + 0.0202),
                                 radius=0.0017, height=0.0012, mat=sh["chrome"], col=col)
    for fi in range(11):
        fx = -0.105 + fi * 0.021
        sc.add_beveled_box(f"WFFin_{fi}", (0.004, 0.036, 0.014), (fx, 0.078, top_z + 0.011),
                           bevel=0.0005, mat=sh["black_metal"], col=col)

    # Front brushed faceplate + corner hex screws + 3 fluted West-Coast knobs (zero Core/Bezel or Skirt/Knob overlap!)
    bezel = sc.add_beveled_box("WFBezel", (W - 0.0384, 0.0070, BH - 0.008), (0.0, FY + 0.0014, CZ), bevel=0.0009, mat=sh["black_metal"], col=col)
    face = sc.add_uv_plane("WFFace", 0.266, 0.072, (0.0, FY - 0.0024, CZ), rot=(math.pi * 0.5, 0.0, 0.0), mat=face_mat, col=col)
    _add_face_corner_screws("WF", FY, CZ, sh, col)

    knob_specs = (
        (-0.094, (0.34, 0.015, 0.012), -0.55),  # FOLD (deep Buchla crimson)
        (-0.044, (0.015, 0.11, 0.36),   0.15),  # SYM (deep cobalt)
        ( 0.006, (0.42, 0.16, 0.010),   0.48),  # SHAPE (rich amber)
    )
    for ki, (kx, rgb, ang) in enumerate(knob_specs):
        kmat = sc.make_pbr_mat(f"WFKnobMat_{ki}", rgb, 0.0, 0.26, coat_weight=0.10)
        sc.add_cylinder(f"WFSkirt_{ki}", 0.0162, 0.0038, (kx, FY - 0.0044, CZ - 0.004),
                        rot=(math.pi * 0.5, 0.0, 0.0), segments=48, bevel=0.0008, mat=sh["black_metal"], col=col)
        sc.add_knurled_cylinder(f"WFKnob_{ki}", 0.0126, 0.0152, ribs=18, rib_depth=0.00072,
                                location=(kx, FY - 0.0140, CZ - 0.004), rot=(math.pi * 0.5, 0.0, 0.0),
                                bevel=0.0008, mat=kmat, col=col)
        sc.add_beveled_box(f"WFIdx_{ki}", (0.0018, 0.0016, 0.0092),
                           (kx + math.sin(ang) * 0.0054, FY - 0.0221, CZ - 0.004 + math.cos(ang) * 0.0054),
                           rot=(0.0, ang, 0.0), bevel=0.00025, mat=tm["porcelain"], col=col)

    # Recessed mini green phosphor CRT oscilloscope hood + emissive graticule/waveform + borosilicate glass lens!
    crt_cut = sc.add_beveled_box("_WFCrtCut", (0.036, 0.008, 0.022), (0.056, FY - 0.0020, CZ - 0.004), bevel=0.0, col=col)
    for tgt in (face, bezel):
        sc.apply_boolean_cut(tgt, crt_cut, operation="DIFFERENCE", remove_cutter=False)
    bpy.data.objects.remove(crt_cut, do_unlink=True)
    crt_bez = sc.add_beveled_box("WFScopeBez", (0.044, 0.0050, 0.030), (0.056, FY - 0.0051, CZ - 0.004),
                                 bevel=0.0010, mat=sh["black_metal"], col=col)
    crt_bez_cut = sc.add_beveled_box("_WFCrtBezCut", (0.036, 0.012, 0.022), (0.056, FY - 0.0055, CZ - 0.004), bevel=0.0, col=col)
    sc.apply_boolean_cut(crt_bez, crt_bez_cut, operation="DIFFERENCE", remove_cutter=True)

    crt_tex = TEX_DIR / "fold_crt_graticule.png"
    crt_mat = sc.make_image_mat("WF_CrtGrat", crt_tex, roughness=0.20, emission_strength=1.45)
    sc.add_uv_plane("WFScopeScr", 0.036, 0.022, (0.056, FY - 0.0014, CZ - 0.004),
                    rot=(math.pi * 0.5, 0.0, 0.0), mat=crt_mat, col=col)
    crt_glass = sc.make_arch_glass("WF_CrtGlass", roughness=0.012, tint=(0.94, 0.99, 0.96))
    sc.add_beveled_box("WFScopeGlass", (0.0358, 0.0014, 0.0218), (0.056, FY - 0.0054, CZ - 0.004),
                       bevel=0.0003, segments=2, mat=crt_glass, col=col)

    # 6 REAL boolean-cut hollow 3.5mm West-Coast patch bay jacks (3 rows x 2 cols)
    jacks = []
    front_tgts = [face, bezel, core]
    for ri in range(3):
        for ci in range(2):
            jx = 0.094 + ci * 0.020
            jz = CZ + 0.012 - ri * 0.016
            ring_mat = (sh["brass"], sh["chrome"], sh["steel"])[ri]
            sc.add_hollow_minijack(f"WFJack_{ri}_{ci}", (jx, FY - 0.0025, jz), "-Y",
                                   front_tgts, sh, col, nut_mat=ring_mat, scale=1.0)
            jacks.append((jx, FY - 0.0062, jz))

    # 3 real multi-part jewel LED indicators (bezel + reflector + die + clear glass dome!)
    leds = []
    led_cols = ((0.95, 0.24, 0.14), (0.18, 0.72, 1.0), (1.0, 0.68, 0.14))
    for li, lx in enumerate((-0.094, -0.044, 0.006)):
        lz = CZ + 0.021
        sc.add_jewel_led(f"WFLed_{li}", (lx, FY - 0.0025, lz), "-Y",
                         led_cols[li], 0.0023, sh, col, emission_strength=1.8)
        leds.append((lx, FY - 0.0048, lz))

    # Full 360-deg rear anodized service panel (flush at RY-0.0033 -> 0.1mm clear of WFCore back RY-0.005!)
    rear_plate = sc.add_beveled_box("WFRearPlate", (0.252, 0.0032, 0.060), (0.0, RY - 0.0033, CZ),
                                    bevel=0.0009, mat=sh["black_metal"], col=col)
    rear_lbl = sc.add_rear_silkscreen("WFRearSilk", 0.244, 0.056, (0.0, RY - 0.00162, CZ), TEX_DIR / "rear_fold.png", col)
    r_tgts = [o for o in (rear_lbl, rear_plate, core) if o is not None]
    sc.add_hollow_xlr_female((-0.088, RY - 0.0015, CZ), r_tgts, sh, recess_mat, None, None, col, facing="+Y", name_pfx="WFRearIn", scale=0.72)
    sc.add_hollow_xlr_male("WFRearOut", (-0.042, RY - 0.0015, CZ), "+Y", r_tgts, sh, recess_mat, col, scale=0.72)
    sc.add_hollow_trs_jack("WFRearCV", (0.006, RY - 0.0015, CZ), "+Y", r_tgts, sh, col, scale=0.58)
    sc.add_fuse_holder("WFFuse", (0.046, RY - 0.0015, CZ), "+Y", sh, col, scale=0.86)
    sc.add_hollow_iec_c14((0.090, RY - 0.0015, CZ), "+Y", r_tgts, sh, col, name_pfx="WFIEC", scale=0.92)
    _add_rear_corner_screws("WF", 0.244, 0.056, RY - 0.0033, CZ, sh, col)

    rig, cam = _finish_studio(scene, (0.0, -0.008, CZ * 0.94), (0.25, -0.71, 0.255), 54.0, 0.86,
                              _theme_exposure(theme), True, 68)
    return scene, rig, cam, col, ov_col, {"jacks": jacks, "leds": leds, "FY": FY, "CZ": CZ}


def add_fold_overlay(state_idx: int, meta: dict, ov_col: bpy.types.Collection) -> None:
    sh = sc.make_shared_mats()
    jacks = meta["jacks"]
    fy = meta["FY"]

    def _patch(name, a, b, rgb, sag=0.026, push=0.036):
        cmat = sc.make_pbr_mat(f"WF_{name}_Mat", rgb, 0.0, 0.56)
        for end_t, p in (("A", a), ("B", b)):
            # Machined chrome shoulder + knurled colored barrel grip + tapered black rubber strain-relief boot!
            sc.add_cylinder(f"WF_{name}_{end_t}_Shld", 0.0033, 0.0040, (p[0], p[1] - 0.0020, p[2]),
                            rot=(math.pi * 0.5, 0.0, 0.0), segments=28, bevel=0.0003, mat=sh["chrome"], col=ov_col)
            sc.add_knurled_cylinder(f"WF_{name}_{end_t}_Grip", 0.0038, 0.0115, ribs=16, rib_depth=0.00025,
                                    location=(p[0], p[1] - 0.0095, p[2]), rot=(math.pi * 0.5, 0.0, 0.0),
                                    bevel=0.0004, mat=cmat, col=ov_col)
            boot_prof = [(0.0035, 0.0), (0.0033, 0.0030), (0.0026, 0.0075), (0.0024, 0.0090)]
            sc.add_turned_lathe(f"WF_{name}_{end_t}_Boot", boot_prof, segments=24,
                                location=(p[0], p[1] - 0.0152, p[2]), rot=(math.pi * 0.5, 0.0, 0.0),
                                mat=sh["rubber"], col=ov_col, cap_bottom=True, cap_top=True)
        mid_x = 0.5 * (a[0] + b[0])
        mid_z = min(a[2], b[2]) - sag
        sc.add_swept_tube(f"WF_{name}_Cable", [
            (a[0], a[1] - 0.0235, a[2]),
            (a[0] + 0.004, fy - push, a[2] - sag * 0.45),
            (mid_x + 0.008, fy - push - 0.012, max(0.010, mid_z)),
            (b[0] + 0.004, fy - push, b[2] - sag * 0.45),
            (b[0], b[1] - 0.0235, b[2]),
        ], 0.0021, mat=cmat, col=ov_col)

    if state_idx == 0:
        _patch("C0", jacks[0], jacks[2], (0.34, 0.018, 0.014), sag=0.024, push=0.042)
    elif state_idx == 1:
        _patch("C1a", jacks[0], jacks[2], (0.34, 0.018, 0.014), sag=0.024, push=0.042)
        _patch("C1b", jacks[1], jacks[4], (0.46, 0.18, 0.014), sag=0.030, push=0.054)
    elif state_idx == 2:
        _patch("C2a", jacks[0], jacks[2], (0.34, 0.018, 0.014), sag=0.022, push=0.042)
        _patch("C2b", jacks[1], jacks[4], (0.46, 0.18, 0.014), sag=0.028, push=0.054)
        _patch("C2c", jacks[3], jacks[5], (0.018, 0.14, 0.44), sag=0.026, push=0.064)
    elif state_idx == 3:
        _patch("C3g", jacks[2], jacks[3], (0.48, 0.32, 0.06), sag=0.016, push=0.038)
        amb = sc.make_pbr_mat("WF_BiasEm", (1.0, 0.55, 0.08), 0.0, 0.08,
                              emission_color=(1.0, 0.55, 0.08), emission_strength=4.2)
        sc.add_turned_lathe("WF_BiasRing", [(0.014, 0.0), (0.0175, 0.0), (0.0175, 0.0022), (0.014, 0.0022)],
                            segments=48, location=(-0.044, fy - 0.0038, meta["CZ"] - 0.004),
                            rot=(math.pi * 0.5, 0.0, 0.0), mat=amb, col=ov_col)


# ===========================================================================
# 2. GLASS (MiBoX CR-1 Optical Crystal Prism Saturator)
# ===========================================================================
def build_glass_unit(theme: str, glow_mode: int = -1, glow_only: bool = False):
    sc.clear_scene()
    scene = bpy.context.scene
    tm = sc.make_theme_materials(theme)
    sh = sc.make_shared_mats()
    col = sc.create_collection("GlassChassis")
    glow_col = sc.create_collection("GlassGlow")
    is_light = theme in ("ivory", "whiteMonster")

    W, D, FH, BH = 0.312, 0.220, 0.016, 0.076
    FY, RY, CZ = -D * 0.5, D * 0.5, FH + BH * 0.5
    top_z = FH + BH

    cheek_mat = sc.make_walnut_mat("CR_Walnut", 0.94) if theme in ("ivory", "user") else tm["trim"]
    shell_mat = tm["body"] if theme != "darkMetal" else sc.make_pbr_mat(
        "CR_Shell", (0.056, 0.068, 0.092), 0.88, 0.24, anisotropic=0.68)
    face_mat = sc.make_image_mat("CR_Face", TEX_DIR / ("glass_face_light.png" if is_light else "glass_face_dark.png"),
                                 metallic=0.30 if not is_light else 0.0, roughness=0.34 if not is_light else 0.72)
    mirror_mat = sc.make_pbr_mat("CR_MirrorDeck", (0.76, 0.80, 0.86) if not is_light else (0.86, 0.88, 0.92),
                                 1.0, 0.10)
    recess_mat = sc.make_pbr_mat("CR_Recess", (0.014, 0.016, 0.022), 0.70, 0.50)
    _add_feet(W, D, FH, theme, sh, col)

    core = sc.add_beveled_box("CRCore", (W - 0.0395, D - 0.010, BH), (0.0, 0.0, CZ), bevel=0.0010, segments=2, mat=shell_mat, col=col)
    for sx in (-1.0, 1.0):
        cheek = sc.add_beveled_box(f"CRCheek_{sx:.0f}", (0.020, D, BH + 0.004), (sx * (W * 0.5 - 0.010), 0.0, CZ),
                                   bevel=0.0010, segments=2, mat=cheek_mat, col=col)
        _cut_recessed_side_vents(cheek, sx, W, 0.016, CZ, 4, 0.080, 0.0038, 0.009, col)

    # Recessed precision optical bench bay: dark anodized graphite on light themes so prisms & scale POP!
    sc.add_beveled_box("CROpticalBench", (W - 0.056, 0.132, 0.005), (0.0, 0.006, top_z + 0.0026),
                       bevel=0.0010, mat=sh["black_metal"] if is_light else mirror_mat, col=col)
    bench_tex = TEX_DIR / ("glass_bench_dark.png" if is_light else "glass_bench.png")
    if bench_tex.exists():
        bench_mat = sc.make_image_mat("CR_BenchScale", bench_tex, metallic=0.65 if is_light else 0.82,
                                      roughness=0.28 if is_light else 0.22, engraved_bump=0.05)
        sc.add_uv_plane("CRBenchPlate", 0.244, 0.118, (0.0, 0.006, top_z + 0.00525),
                        rot=(0.0, 0.0, 0.0), mat=bench_mat, col=col)
    # Rear optical guide rail cleanly behind bench plate (front bench strip stays 100% unobstructed for hero camera!)
    sc.add_cylinder("CRRail_Rear", 0.0024, 0.224, (0.0, 0.068, top_z + 0.0098),
                    rot=(0.0, math.pi * 0.5, 0.0), segments=24, bevel=0.0004, mat=sh["chrome"], col=col)
    for sx in (-0.112, 0.112):
        sc.add_cylinder(f"CRRailPost_{sx:.3f}", 0.0036, 0.0022, (sx, 0.068, top_z + 0.0063),
                        segments=24, bevel=0.0003, mat=sh["brass"], col=col)
    for sx in (-0.116, 0.116):
        for sy in (-0.048, 0.060):
            sc.add_hex_screw(f"CRBenchBolt_{sx:.3f}_{sy:.3f}", (sx, sy, top_z + 0.0053),
                             radius=0.0022, height=0.0015, mat=sh["chrome"], col=col)

    for sx in (-1.0, 1.0):
        # Precision stacked brass optical collimator barrels + non-overlapping focus collar + lens bezel!
        sc.add_cylinder(f"CRColMount_{sx:.0f}", 0.0078, 0.0074, (sx * 0.117, 0.006, top_z + 0.0087),
                        segments=32, bevel=0.0005, mat=sh["black_metal"], col=col)
        sc.add_cylinder(f"CRBarrel_{sx:.0f}", 0.020, 0.030, (sx * 0.113, 0.006, top_z + 0.032),
                        rot=(0.0, math.pi * 0.5, 0.0), segments=48, bevel=0.0014, mat=sh["brass"], col=col)
        sc.add_turned_lathe(f"CRFocusRing_{sx:.0f}", [
            (0.0201, -0.0036), (0.0218, -0.0036), (0.0218, 0.0036), (0.0201, 0.0036), (0.0201, -0.0036),
        ], segments=48, location=(sx * 0.1025, 0.006, top_z + 0.032), rot=(0.0, math.pi * 0.5, 0.0),
           mat=sh["black_metal"], col=col)
        sc.add_turned_lathe(f"CRLensRim_{sx:.0f}", [
            (0.0060, -0.0020), (0.0172, -0.0020), (0.0172, 0.0020), (0.0060, 0.0020), (0.0060, -0.0020),
        ], segments=48, location=(sx * 0.0961, 0.006, top_z + 0.032), rot=(0.0, math.pi * 0.5, 0.0),
           mat=sh["chrome"], col=col)

    # 3 beveled solid dispersive BK7 optical crystal prisms mounted in precision brass gimbals + clamp pins!
    crystal_mat = sc.make_prism_glass("CR_CrystalDisp", tint=(0.94, 0.98, 1.0), dispersion=0.024, roughness=0.010)
    glow_colors = (
        (0.18, 0.78, 1.0),   # 0: sapphire/cyan (high tone)
        (1.0,  0.90, 0.72),  # 1: warm champagne pearl (mid tone)
        (0.95, 0.42, 0.92),  # 2: amber-violet dispersion (low tone / drive)
    )
    gcol = glow_colors[max(0, min(2, glow_mode))] if glow_mode >= 0 else glow_colors[0]
    beam_mat = sc.make_pbr_mat("CR_BeamEm", gcol, 0.0, 0.08,
                               emission_color=gcol, emission_strength=9.5 if glow_only else 1.2)

    for pi, px in enumerate((-0.052, 0.0, 0.052)):
        # Precision non-overlapping brass pedestal base -> stem -> gimbal ring -> micrometer clamp screw + pin!
        sc.add_cylinder(f"CRPedBase_{pi}", 0.0165, 0.0032, (px, 0.006, top_z + 0.0069),
                        segments=48, bevel=0.0006, mat=sh["brass"], col=col)
        sc.add_cylinder(f"CRPedStem_{pi}", 0.0044, 0.0020, (px, 0.006, top_z + 0.0095),
                        segments=28, mat=sh["steel"], col=col)
        sc.add_turned_lathe(f"CRGimbal_{pi}", [
            (0.0220, -0.0045), (0.0255, -0.0045), (0.0255, 0.0045), (0.0220, 0.0045), (0.0220, -0.0045),
        ], segments=56, location=(px, 0.006, top_z + 0.036), rot=(0.0, math.pi * 0.5, 0.0),
           mat=sh["brass"], col=col)
        sc.add_knurled_cylinder(f"CRClampScr_{pi}", 0.0038, 0.0052, ribs=18, rib_depth=0.00025,
                                location=(px, 0.006, top_z + 0.0642), bevel=0.0003, mat=sh["chrome"], col=col)
        # Mechanical brass retaining spindle from gimbal inner crown down to crystal apex (physically grounds prism!)
        pin_h = 0.0030 if pi == 1 else 0.0057
        pin_z = top_z + 0.0580 - pin_h * 0.5
        sc.add_cylinder(f"CRClampPin_{pi}", 0.0014, pin_h, (px, 0.006, pin_z),
                        segments=20, mat=sh["brass"], col=col)
        sc.add_cylinder(f"CRCoreGlow_{pi}", 0.0052 if not glow_only else 0.0125, 0.013,
                        (px, 0.006, top_z + 0.036), rot=(0.0, math.pi * 0.5, 0.0),
                        segments=24, mat=beam_mat, col=glow_col)
        if not glow_only:
            if pi == 1:
                bpy.ops.mesh.primitive_ico_sphere_add(subdivisions=2, radius=0.0194,
                                                      location=(px, 0.006, top_z + 0.036))
                pr = bpy.context.active_object
                pr.name = f"CRPrism_{pi}"
                sc.add_bevel(pr, 0.0009, segments=2, angle_deg=18.0)
            else:
                bpy.ops.mesh.primitive_cylinder_add(vertices=6, radius=0.0190, depth=0.020,
                                                    location=(px, 0.006, top_z + 0.036),
                                                    rotation=(0.0, math.pi * 0.5, 0.32 if pi == 0 else -0.32))
                pr = bpy.context.active_object
                pr.name = f"CRPrism_{pi}"
                sc.add_bevel(pr, 0.0014, segments=2, angle_deg=25.0)
            pr.data.materials.append(crystal_mat)
            sc.link_obj(pr, col)

    # 4 clean optical beam segments meeting collimators and crystal facets flush (zero air gap, zero deep clipping!)
    for bi, (x0, x1) in enumerate(((-0.0940, -0.0680), (-0.0365, -0.0184), (0.0184, 0.0365), (0.0680, 0.0940))):
        sc.add_cylinder(f"CROpticalBeam_{bi}", 0.0028 if not glow_only else 0.0056, x1 - x0,
                        (0.5 * (x0 + x1), 0.006, top_z + 0.036), rot=(0.0, math.pi * 0.5, 0.0),
                        segments=20, mat=beam_mat, col=glow_col)

    # Front brushed faceplate (matching 0.072m bezel height -> zero overhang!) + corner screws + 3 chrome knobs + sapphire jewel
    sc.add_beveled_box("CRBezel", (W - 0.0404, 0.0070, 0.0724), (0.0, FY + 0.0014, CZ), bevel=0.0009, mat=sh["black_metal"], col=col)
    sc.add_uv_plane("CRFace", 0.266, 0.072, (0.0, FY - 0.00222, CZ), rot=(math.pi * 0.5, 0.0, 0.0), mat=face_mat, col=col)
    _add_face_corner_screws("CR", FY, CZ, sh, col)
    for ki, (kx, ang) in enumerate(((-0.088, -0.35), (-0.022, 0.20), (0.044, 0.55))):
        sc.add_cylinder(f"CRSkirt_{ki}", 0.016, 0.0038, (kx, FY - 0.0044, CZ - 0.004),
                        rot=(math.pi * 0.5, 0.0, 0.0), segments=48, bevel=0.0008, mat=sh["black_metal"], col=col)
        sc.add_knurled_cylinder(f"CRKnob_{ki}", 0.0126, 0.0152, ribs=32, rib_depth=0.00032,
                                location=(kx, FY - 0.0140, CZ - 0.004), rot=(math.pi * 0.5, 0.0, 0.0),
                                bevel=0.0008, mat=sh["chrome"], col=col)
        sc.add_beveled_box(f"CRIdx_{ki}", (0.0016, 0.0014, 0.008),
                           (kx + math.sin(ang) * 0.005, FY - 0.0221, CZ - 0.004 + math.cos(ang) * 0.005),
                           rot=(0.0, ang, 0.0), bevel=0.0002, mat=sh["black_metal"], col=col)

    pilot_pt = (0.098, FY - 0.0048, CZ - 0.002)
    sc.add_jewel_led("CRPilot", (0.098, FY - 0.0025, CZ - 0.002), "-Y",
                     (0.14, 0.76, 1.0), 0.0050, sh, col, bezel_mat=sh["brass"],
                     emission_strength=2.6, glow_col=glow_col if glow_only else col)

    # Full 360-deg rear anodized service panel (flush at RY-0.0033 -> 0.1mm clear of CRCore back!)
    rear_plate = sc.add_beveled_box("CRRearPlate", (0.256, 0.0032, 0.052), (0.0, RY - 0.0033, CZ),
                                    bevel=0.0009, mat=sh["black_metal"], col=col)
    rear_lbl = sc.add_rear_silkscreen("CRRearSilk", 0.248, 0.048, (0.0, RY - 0.00162, CZ), TEX_DIR / "rear_glass.png", col)
    r_tgts = [o for o in (rear_lbl, rear_plate, core) if o is not None]
    for jn, jx in (("CRInL", -0.096), ("CRInR", -0.066), ("CROutL", -0.024), ("CROutR", 0.006)):
        sc.add_hollow_trs_jack(jn, (jx, RY - 0.0015, CZ), "+Y", r_tgts, sh, col, scale=0.58)
    sc.add_fuse_holder("CRFuse", (0.048, RY - 0.0015, CZ), "+Y", sh, col, scale=0.86)
    sc.add_hollow_iec_c14((0.092, RY - 0.0015, CZ), "+Y", r_tgts, sh, col, name_pfx="CRIEC", scale=0.90)
    _add_rear_corner_screws("CR", 0.248, 0.048, RY - 0.0033, CZ, sh, col)

    w = GLOW_W if glow_only else TILE_W
    h = GLOW_H if glow_only else TILE_H
    rig, cam = _finish_studio(scene, (0.0, -0.006, CZ * 1.12), (0.25, -0.71, 0.278), 54.0, 0.86,
                              0.0 if glow_only else _theme_exposure(theme), not glow_only,
                              28 if glow_only else 72, w=w, h=h)
    return scene, rig, cam, col, glow_col, {"pilot": pilot_pt}


# ===========================================================================
# 3. DIGITAL (MiBoX AD-12 Vintage Studio PCM Quantizer)
# ===========================================================================
def _add_dip_ic(name: str, center: tuple[float, float, float], size: tuple[float, float, float],
                pins_per_side: int, body_mat, sh, col, pcb_top_z: float) -> None:
    """Authentic DIP integrated circuit with beveled ceramic/epoxy body, Pin-1 notch & gull-wing metal legs."""
    cx, cy, cz = center
    sx, sy, sz = size
    sc.add_beveled_box(name, size, center, bevel=0.0008, segments=2, mat=body_mat, col=col)
    sc.add_cylinder(f"{name}_Dot", 0.0014, 0.0004, (cx - sx * 0.42, cy - sy * 0.30, cz + sz * 0.5 + 0.0001),
                    segments=16, mat=sh["steel"], col=col)
    # Stamped tin-plated DIP legs cleanly seated ON TOP of pcb_top_z (zero PCB interpenetration!)
    leg_top = cz + sz * 0.14
    leg_bot = pcb_top_z + 0.00012
    leg_h = max(0.0024, leg_top - leg_bot)
    leg_cz = 0.5 * (leg_top + leg_bot)
    for side in (-1.0, 1.0):
        for pi in range(pins_per_side):
            t = (pi / max(1, pins_per_side - 1)) - 0.5
            px = cx + t * (sx * 0.86)
            py = cy + side * (sy * 0.5 + 0.0012)
            sc.add_beveled_box(f"{name}_Leg_{int(side)}_{pi}", (0.0014, 0.0022, leg_h),
                               (px, py, leg_cz), bevel=0.00015, segments=1, mat=sh["steel"], col=col)


def _add_pcb_carrier(model_idx: int, top_z: float, sh, mdl_col) -> float:
    """Detailed FR-4 cartridge PCB with routed copper traces, 4 gold corner standoffs & SMD decoupling caps."""
    pcb_colors = (
        (0.02, 0.06, 0.14), (0.025, 0.14, 0.055), (0.06, 0.06, 0.07),
        (0.24, 0.14, 0.04), (0.02, 0.11, 0.13),
    )
    pcb_side = sc.make_pbr_mat(f"AD_PcbSide_{model_idx}", pcb_colors[model_idx], 0.12, 0.38)
    sc.add_beveled_box(f"M{model_idx}_Pcb", (0.200, 0.108, 0.004), (0.0, 0.008, top_z - 0.009),
                       bevel=0.0004, mat=pcb_side, col=mdl_col)
    pcb_top_z = top_z - 0.00688
    pcb_tex = TEX_DIR / f"digital_pcb_{model_idx}.png"
    if pcb_tex.exists():
        pcb_top_mat = sc.make_image_mat(f"AD_PcbTop_{model_idx}", pcb_tex, metallic=0.14, roughness=0.34, engraved_bump=0.04)
        sc.add_uv_plane(f"M{model_idx}_PcbTop", 0.199, 0.107, (0.0, 0.008, pcb_top_z),
                        rot=(0.0, 0.0, 0.0), mat=pcb_top_mat, col=mdl_col)
    # 4 corner brass mounting screws anchoring PCB cleanly into top bay
    for sx in (-0.091, 0.091):
        for sy in (-0.036, 0.052):
            sc.add_hex_screw(f"M{model_idx}_Scr_{sx:.3f}_{sy:.3f}", (sx, sy, pcb_top_z + 0.0001),
                             radius=0.0020, height=0.0014, mat=sh["brass"], col=mdl_col)
    # Row of yellow tantalum SMD decoupling capacitors cleanly along open left-front power bus (zero Can_1 overlap!)
    tant_mat = sc.make_pbr_mat(f"AD_Tant_{model_idx}", (0.76, 0.56, 0.10), 0.0, 0.32)
    for si in range(5):
        tx = -0.078 + si * 0.017
        sc.add_beveled_box(f"M{model_idx}_Smd_{si}", (0.0065, 0.0036, 0.0026), (tx, -0.034, pcb_top_z + 0.0014),
                           bevel=0.0003, segments=1, mat=tant_mat, col=mdl_col)
    return pcb_top_z


def build_digital_unit(theme: str, model_idx: int = -1):
    sc.clear_scene()
    scene = bpy.context.scene
    tm = sc.make_theme_materials(theme)
    sh = sc.make_shared_mats()
    col = sc.create_collection("DigChassis")
    mdl_col = sc.create_collection("DigModelOverlay")
    is_light = theme in ("ivory", "whiteMonster")

    W, D, FH, BH = 0.312, 0.218, 0.016, 0.080
    FY, RY, CZ = -D * 0.5, D * 0.5, FH + BH * 0.5
    top_z = FH + BH

    cheek_mat = sc.make_walnut_mat("AD_Walnut", 0.90) if theme in ("ivory", "user") else tm["trim"]
    shell_mat = tm["body"] if theme != "darkMetal" else sc.make_pbr_mat(
        "AD_Shell", (0.055, 0.058, 0.068), 0.80, 0.34, bump_scale=420, bump_strength=0.032)
    face_mat = sc.make_image_mat("AD_Face", TEX_DIR / ("digital_face_light.png" if is_light else "digital_face_dark.png"),
                                 metallic=0.22 if not is_light else 0.0, roughness=0.40 if not is_light else 0.72)
    recess_mat = sc.make_pbr_mat("AD_Recess", (0.012, 0.014, 0.018), 0.70, 0.50)
    _add_feet(W, D, FH, theme, sh, col)

    core = sc.add_beveled_box("ADCore", (W - 0.0395, D - 0.010, BH), (0.0, 0.0, CZ), bevel=0.0010, segments=2, mat=shell_mat, col=col)
    for sx in (-1.0, 1.0):
        cheek = sc.add_beveled_box(f"ADCheek_{sx:.0f}", (0.020, D, BH + 0.004), (sx * (W * 0.5 - 0.010), 0.0, CZ),
                                   bevel=0.0010, segments=2, mat=cheek_mat, col=col)
        _cut_recessed_side_vents(cheek, sx, W, 0.016, CZ, 4, 0.080, 0.0038, 0.009, col)
        # Single continuous bent-chrome 19" studio rack handle + flush mounting collars (zero T-junction Z-fighting!)
        hx = sx * (W * 0.5 - 0.010)
        hz_span = BH * 0.5 - 0.014
        sc.add_swept_tube(f"ADEar_{sx:.0f}", [
            (hx, FY - 0.0001, CZ + hz_span),
            (hx, FY - 0.0125, CZ + hz_span),
            (hx, FY - 0.0148, CZ + hz_span - 0.004),
            (hx, FY - 0.0148, CZ - hz_span + 0.004),
            (hx, FY - 0.0125, CZ - hz_span),
            (hx, FY - 0.0001, CZ - hz_span),
        ], 0.0038, bevel_res=10, resolution_u=20, mat=sh["chrome"], col=col)

    # Open recessed top DAC/ROM cartridge bay with gold-plated edge connectors
    bay_cut = sc.add_beveled_box("_ADBayCut", (0.214, 0.122, 0.016), (0.0, 0.008, top_z - 0.006), bevel=0.0, col=col)
    sc.apply_boolean_cut(core, bay_cut, operation="DIFFERENCE", remove_cutter=True)
    sc.add_beveled_box("ADBayFloor", (0.216, 0.124, 0.002), (0.0, 0.008, top_z - 0.013), bevel=0.0, mat=recess_mat, col=col)
    for gi in range(16):
        gx = -0.090 + gi * 0.012
        sc.add_beveled_box(f"ADEdgePin_{gi}", (0.005, 0.014, 0.0022), (gx, -0.042, top_z - 0.0112),
                           bevel=0.0002, mat=sh["brass"], col=col)

    # Front brushed faceplate + corner hex screws + recessed smoked-glass LED meter + 4 keys + REAL hollow BNCs!
    bezel = sc.add_beveled_box("ADBezel", (W - 0.0404, 0.0070, BH - 0.008), (0.0, FY + 0.0014, CZ), bevel=0.0009, mat=sh["black_metal"], col=col)
    face = sc.add_uv_plane("ADFace", 0.266, 0.072, (0.0, FY - 0.0024, CZ), rot=(math.pi * 0.5, 0.0, 0.0), mat=face_mat, col=col)
    _add_face_corner_screws("AD", FY, CZ, sh, col)

    sc.add_beveled_box("ADMeterWin", (0.116, 0.0036, 0.028), (-0.056, FY - 0.0043, CZ - 0.002),
                       bevel=0.0009, mat=recess_mat, col=col)
    m_scale_tex = TEX_DIR / "digital_meter_scale.png"
    if m_scale_tex.exists():
        ms_mat = sc.make_image_mat("AD_MeterScaleM", m_scale_tex, roughness=0.45, emission_strength=0.35)
        sc.add_uv_plane("ADMeterScale", 0.110, 0.024, (-0.056, FY - 0.00615, CZ - 0.002),
                        rot=(math.pi * 0.5, 0.0, 0.0), mat=ms_mat, col=col)
    leds = []
    for li in range(8):
        lx = -0.102 + li * 0.0132
        leds.append((lx, FY - 0.0070, CZ - 0.0005))
        sc.add_beveled_box(f"ADLedOff_{li}", (0.008, 0.0010, 0.0105), (lx, FY - 0.0067, CZ - 0.0005),
                           bevel=0.0002, mat=sh["black_metal"], col=col)
    # Slim hollow dark anodized meter frame physically seating crystal-clear AR borosilicate glass (zero speckle!)
    m_frame = sc.add_beveled_box("ADMeterFrame", (0.118, 0.0026, 0.030), (-0.056, FY - 0.0074, CZ - 0.002),
                                 bevel=0.0005, segments=2, mat=sh["black_metal"], col=col)
    m_cut = sc.add_beveled_box("_ADMeterCut", (0.110, 0.006, 0.022), (-0.056, FY - 0.0074, CZ - 0.002), bevel=0.0, col=col)
    sc.apply_boolean_cut(m_frame, m_cut, operation="DIFFERENCE", remove_cutter=True)
    meter_glass = sc.make_arch_glass("AD_MeterGlass", roughness=0.006, tint=(0.94, 0.96, 0.98), smudge_max=0.018)
    sc.add_beveled_box("ADMeterGlass", (0.1104, 0.0008, 0.0224), (-0.056, FY - 0.0080, CZ - 0.002),
                       bevel=0.0002, segments=1, mat=meter_glass, col=col)

    # 4 tactile sculpted dish mechanical mode keys with engraved 16 / 12 / 8 / S&H caps!
    for ki in range(4):
        kx = 0.018 + ki * 0.0175
        sc.add_beveled_box(f"ADKeyCol_{ki}", (0.0155, 0.0022, 0.0160), (kx, FY - 0.0036, CZ - 0.002),
                           bevel=0.0004, mat=sh["black_metal"], col=col)
        _add_sculpted_keycap(f"ADKey_{ki}", (kx, FY - 0.0090, CZ - 0.002), 0.0132, 0.0136, 0.0084,
                             sh["steel"] if ki != 0 else sh["brass"], TEX_DIR / f"digital_key_{ki}.png", col)

    # Twin REAL hollow 75-ohm BNC Word-Clock connectors (bayonet studs + white PTFE + gold socket!)
    front_tgts = [face, bezel, core]
    for bi, bz in enumerate((CZ + 0.0095, CZ - 0.0115)):
        sc.add_hollow_bnc(f"ADBnc_{bi}", (0.104, FY - 0.0025, bz), "-Y", front_tgts, sh, col, scale=0.86)

    # Full 360-deg rear anodized service panel (flush at RY-0.0033 -> 0.1mm clear of ADCore back!)
    rear_plate = sc.add_beveled_box("ADRearPlate", (0.256, 0.0032, 0.054), (0.0, RY - 0.0033, CZ),
                                    bevel=0.0009, mat=sh["black_metal"], col=col)
    rear_lbl = sc.add_rear_silkscreen("ADRearSilk", 0.248, 0.050, (0.0, RY - 0.00162, CZ), TEX_DIR / "rear_digital.png", col)
    r_tgts = [o for o in (rear_lbl, rear_plate, core) if o is not None]
    sc.add_hollow_xlr_male("ADRearAes", (-0.092, RY - 0.0015, CZ), "+Y", r_tgts, sh, recess_mat, col, scale=0.68)
    sc.add_hollow_trs_jack("ADRearIn", (-0.046, RY - 0.0015, CZ), "+Y", r_tgts, sh, col, scale=0.58)
    sc.add_hollow_trs_jack("ADRearOut", (-0.014, RY - 0.0015, CZ), "+Y", r_tgts, sh, col, scale=0.58)
    sc.add_hollow_bnc("ADRearWC", (0.018, RY - 0.0015, CZ), "+Y", r_tgts, sh, col, scale=0.82)
    sc.add_fuse_holder("ADFuse", (0.052, RY - 0.0015, CZ), "+Y", sh, col, scale=0.86)
    sc.add_hollow_iec_c14((0.094, RY - 0.0015, CZ), "+Y", r_tgts, sh, col, name_pfx="ADIEC", scale=0.90)
    _add_rear_corner_screws("AD", 0.248, 0.050, RY - 0.0033, CZ, sh, col)

    # Holdout 3D DAC / IC loadout seated inside top bay (1:1 with digitalTypeNames!)
    if model_idx == 0:
        ptz = _add_pcb_carrier(0, top_z, sh, mdl_col)
        _add_dip_ic("M0_Dac", (-0.036, 0.014, ptz + 0.0078), (0.086, 0.048, 0.014), 10, sh["black_metal"], sh, mdl_col, ptz)
        sc.add_beveled_box("M0_GoldLid", (0.070, 0.036, 0.0028), (-0.036, 0.014, ptz + 0.0163), bevel=0.0006, mat=sh["brass"], col=mdl_col)
        for ci, cy in enumerate((-0.012, 0.036)):
            sc.add_cylinder(f"M0_Can_{ci}", 0.019, 0.022, (0.058, cy, ptz + 0.0112),
                            segments=48, bevel=0.0014, mat=sh["brass"], col=mdl_col)
            sc.add_hex_screw(f"M0_CanTop_{ci}", (0.058, cy, ptz + 0.0224), radius=0.0024, height=0.0012, mat=sh["chrome"], col=mdl_col)
    elif model_idx == 1:
        ptz = _add_pcb_carrier(1, top_z, sh, mdl_col)
        cer = sc.make_pbr_mat("AD_Ceramic", (0.28, 0.18, 0.12), 0.0, 0.34)
        _add_dip_ic("M1_Eprom", (-0.038, 0.018, ptz + 0.0062), (0.082, 0.030, 0.012), 14, cer, sh, mdl_col, ptz)
        sc.add_beveled_box("M1_WinFrame", (0.024, 0.017, 0.0018), (-0.038, 0.018, ptz + 0.0132), bevel=0.0003, mat=sh["brass"], col=mdl_col)
        die_sil = sc.make_pbr_mat("AD_SiDie", (0.14, 0.22, 0.34), 0.92, 0.12)
        sc.add_beveled_box("M1_Die", (0.014, 0.009, 0.0006), (-0.038, 0.018, ptz + 0.0145), bevel=0.0001, mat=die_sil, col=mdl_col)
        q_glass = sc.make_arch_glass("AD_QuartzWin", roughness=0.010, tint=(0.94, 0.97, 1.0))
        sc.add_beveled_box("M1_Window", (0.020, 0.013, 0.0010), (-0.038, 0.018, ptz + 0.0154), bevel=0.0002, mat=q_glass, col=mdl_col)
        sc.add_beveled_box("M1_Xtal", (0.024, 0.012, 0.022), (0.052, 0.018, ptz + 0.0112), bevel=0.003, mat=sh["chrome"], col=mdl_col)
        for ri in range(6):
            sc.add_cylinder(f"M1_Cap_{ri}", 0.0056, 0.015, (-0.072 + ri * 0.028, -0.012, ptz + 0.0076),
                            segments=28, bevel=0.0006, mat=sh["steel"], col=mdl_col)
    elif model_idx == 2:
        ptz = _add_pcb_carrier(2, top_z, sh, mdl_col)
        red_em = sc.make_pbr_mat("AD_RedEm", (1.0, 0.14, 0.08), 0.0, 0.08,
                                 emission_color=(1.0, 0.16, 0.08), emission_strength=3.6)
        for row_y in (-0.006, 0.030):
            _add_dip_ic(f"M2_Dip_{row_y:.3f}", (-0.018, row_y, ptz + 0.0062), (0.124, 0.024, 0.012), 18, sh["bakelite_black"], sh, mdl_col, ptz)
        for bi in range(8):
            sc.add_beveled_box(f"M2_Led_{bi}", (0.010, 0.009, 0.010), (0.074, -0.026 + bi * 0.0105, ptz + 0.0052),
                               bevel=0.0012, mat=red_em if bi % 2 == 0 else sh["black_metal"], col=mdl_col)
    elif model_idx == 3:
        ptz = _add_pcb_carrier(3, top_z, sh, mdl_col)
        for px in (-0.068, -0.022, 0.024, 0.068):
            for py in (-0.012, 0.030):
                sc.add_cylinder(f"M3_PinBase_{px:.3f}_{py:.3f}", 0.0046, 0.0036, (px, py, ptz + 0.0019),
                                segments=18, mat=sh["bakelite_black"], col=mdl_col)
                sc.add_cylinder(f"M3_Pin_{px:.3f}_{py:.3f}", 0.0026, 0.014, (px, py, ptz + 0.0108),
                                segments=18, mat=sh["brass"], col=mdl_col)
        jcols = ((0.92, 0.14, 0.12), (0.96, 0.72, 0.08), (0.12, 0.72, 0.96))
        for ji, (x0, y0, x1, y1, rgb) in enumerate((
            (-0.068, -0.012, -0.022, 0.030, jcols[0]),
            (-0.022, -0.012,  0.068, 0.030, jcols[1]),
            ( 0.024, -0.012,  0.068, -0.012, jcols[2]),
        )):
            jm = sc.make_pbr_mat(f"M3_Jmp_{ji}", rgb, 0.0, 0.44)
            for end_t, (ex, ey) in (("A", (x0, y0)), ("B", (x1, y1))):
                sc.add_cylinder(f"M3_Boot_{ji}_{end_t}", 0.0036, 0.006, (ex, ey, ptz + 0.015),
                                segments=16, bevel=0.0004, mat=sh["rubber"], col=mdl_col)
            sc.add_swept_tube(f"M3_Wire_{ji}", [
                (x0, y0, ptz + 0.018),
                (0.5 * (x0 + x1), 0.5 * (y0 + y1), ptz + 0.040 + ji * 0.006),
                (x1, y1, ptz + 0.018),
            ], 0.0022, mat=jm, col=mdl_col)
    elif model_idx == 4:
        ptz = _add_pcb_carrier(4, top_z, sh, mdl_col)
        cyan_em = sc.make_pbr_mat("AD_CyanEm", (0.14, 0.88, 1.0), 0.0, 0.06,
                                  emission_color=(0.14, 0.90, 1.0), emission_strength=3.8)
        sc.add_cylinder("M4_Turret", 0.036, 0.022, (0.0, 0.010, ptz + 0.0112),
                        segments=48, bevel=0.0016, mat=sh["chrome"], col=mdl_col)
        sc.add_turned_lathe("M4_StrobeRing", [(0.024, ptz + 0.0224), (0.031, ptz + 0.0224),
                                              (0.031, ptz + 0.0254), (0.024, ptz + 0.0254)],
                            segments=48, location=(0.0, 0.010, 0.0), mat=cyan_em, col=mdl_col)
        sc.add_knurled_cylinder("M4_ClockKnob", 0.018, 0.014, ribs=28, rib_depth=0.0005,
                                location=(0.0, 0.010, ptz + 0.0296), bevel=0.0008, mat=sh["brass"], col=mdl_col)
        for sx in (-0.072, 0.072):
            sc.add_cylinder(f"M4_BncT_{sx:.3f}", 0.008, 0.020, (sx, 0.010, ptz + 0.0102),
                            segments=32, bevel=0.0008, mat=sh["chrome"], col=mdl_col)

    rig, cam = _finish_studio(scene, (0.0, -0.006, CZ * 0.98), (0.25, -0.71, 0.278), 54.0, 0.86,
                              _theme_exposure(theme), True, 70)
    return scene, rig, cam, col, mdl_col, {"leds": leds}


def run_full():
    TMP_DIR.mkdir(parents=True, exist_ok=True)
    layout: dict = {"tileW": TILE_W, "tileH": TILE_H, "glowW": GLOW_W, "glowH": GLOW_H}

    # 1. Wavefolder: 6 themes + 4 state overlays
    for i, theme in enumerate(sc.THEMES):
        scene, rig, cam, col, ov_col, meta = build_wavefolder(theme)
        if i == 0:
            layout["foldLeds"] = [[round(v, 6) for v in sc.world_to_uv(scene, cam, p)] for p in meta["leds"]]
        if theme == "darkMetal":
            bpy.ops.file.pack_all()
            bpy.ops.wm.save_as_mainfile(filepath=str(SCRIPT_DIR / "fold_master.blend"))
        sc.render_to(scene, TMP_DIR / f"fold_{i}_{theme}.png")
        print(f"  [fold] fold_{i}_{theme}.png", flush=True)

    for si in range(4):
        scene, rig, cam, col, ov_col, meta = build_wavefolder("darkMetal")
        sc.set_collection_holdout(col, True)
        rig["ground"].hide_render = True
        add_fold_overlay(si, meta, ov_col)
        sc.render_to(scene, TMP_DIR / f"fold_state_{si}.png")
        print(f"  [fold] fold_state_{si}.png", flush=True)

    # 2. Glass: 6 themes + 3 pure emissive glow passes
    for i, theme in enumerate(sc.THEMES):
        scene, rig, cam, col, glow_col, meta = build_glass_unit(theme, glow_mode=0, glow_only=False)
        if i == 0:
            layout["glassPilot"] = [round(v, 6) for v in sc.world_to_uv(scene, cam, meta["pilot"])]
        if theme == "darkMetal":
            bpy.ops.file.pack_all()
            bpy.ops.wm.save_as_mainfile(filepath=str(SCRIPT_DIR / "glass_master.blend"))
        sc.render_to(scene, TMP_DIR / f"glass_{i}_{theme}.png")
        print(f"  [glass] glass_{i}_{theme}.png", flush=True)

    for gi in range(3):
        scene, rig, cam, col, glow_col, _ = build_glass_unit("darkMetal", glow_mode=gi, glow_only=True)
        sc.set_collection_holdout(col, True)
        rig["ground"].hide_render = True
        for o in bpy.data.objects:
            if o.type == "LIGHT":
                o.hide_render = True
        for n in scene.world.node_tree.nodes:
            if n.type == "BACKGROUND":
                n.inputs["Strength"].default_value = 0.0
        sc.render_to(scene, TMP_DIR / f"glass_glow_{gi}.png")
        print(f"  [glass] glass_glow_{gi}.png", flush=True)

    # 3. Digital: 6 themes (empty bay) + 5 holdout DAC/IC loadouts
    for i, theme in enumerate(sc.THEMES):
        scene, rig, cam, col, mdl_col, meta = build_digital_unit(theme, model_idx=0 if theme == "darkMetal" else -1)
        if i == 0:
            layout["digitalLeds"] = [[round(v, 6) for v in sc.world_to_uv(scene, cam, p)] for p in meta["leds"]]
        if theme == "darkMetal":
            bpy.ops.file.pack_all()
            bpy.ops.wm.save_as_mainfile(filepath=str(SCRIPT_DIR / "digital_master.blend"))
            sc.set_collection_visibility(mdl_col, False)
        sc.render_to(scene, TMP_DIR / f"digital_{i}_{theme}.png")
        print(f"  [digital] digital_{i}_{theme}.png", flush=True)

    for mi in range(5):
        scene, rig, cam, col, mdl_col, _ = build_digital_unit("darkMetal", model_idx=mi)
        sc.set_collection_holdout(col, True)
        rig["ground"].hide_render = True
        sc.render_to(scene, TMP_DIR / f"digital_model_{mi}.png")
        print(f"  [digital] digital_model_{mi}.png", flush=True)

    (SCRIPT_DIR / "sat_trio_layout.json").write_text(json.dumps(layout, indent=2), encoding="utf-8")
    print("Wrote sat_trio_layout.json", flush=True)


if __name__ == "__main__":
    run_full()
