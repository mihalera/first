"""100% Original CC0-1.0 Blender 5.3.1 builder & Cycles OptiX renderer for
MiBoX's 3 remaining saturation hardware units (`satFold`, `satGlass`, `satDigital`):
  1. Wavefolder -> fold_master.blend    (MiBoX WF-259 West-Coast folder + 4 cable/toggle overlays)
  2. Glass      -> glass_master.blend   (MiBoX CR-1 Optical crystal prism saturator + 3 glow passes)
  3. Digital    -> digital_master.blend (MiBoX AD-12 Vintage studio PCM converter + 5 DAC/IC loadouts)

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
                            segments=40, bevel=0.0011, mat=trim, col=col)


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
    FY, CZ = -D * 0.5, FH + BH * 0.5

    cheek_mat = sc.make_walnut_mat("WF_Walnut", 0.96) if theme in ("ivory", "user") else tm["trim"]
    shell_mat = tm["body"] if theme != "darkMetal" else sc.make_pbr_mat(
        "WF_Shell", (0.068, 0.072, 0.088), 0.84, 0.30, anisotropic=0.62)
    face_mat = sc.make_image_mat("WF_Face", TEX_DIR / ("fold_face_light.png" if is_light else "fold_face_dark.png"),
                                 metallic=0.25 if not is_light else 0.0, roughness=0.38 if not is_light else 0.72)
    recess_mat = sc.make_pbr_mat("WF_Recess", (0.015, 0.017, 0.022), 0.72, 0.48)
    _add_feet(W, D, FH, theme, sh, col)

    sc.add_beveled_box("WFCore", (W - 0.034, D - 0.010, BH), (0.0, 0.0, CZ), bevel=0.0010, segments=2, mat=shell_mat, col=col)
    for sx in (-1.0, 1.0):
        sc.add_beveled_box(f"WFCheek_{sx:.0f}", (0.019, D, BH + 0.004), (sx * (W * 0.5 - 0.0095), 0.0, CZ),
                           bevel=0.0010, segments=2, mat=cheek_mat, col=col)
        sc.add_vent_louvers(f"WFLouv_{sx:.0f}", 4, 0.078, 0.004, 0.010,
                            location=(sx * (W * 0.5 + 0.0003), 0.018, CZ), axis="side", mat=recess_mat, col=col)

    # Top brushed aluminum heat-fin plate + twin analog folder module cans
    top_z = FH + BH
    sc.add_beveled_box("WFTopDeck", (W - 0.044, D - 0.024, 0.004), (0.0, 0.004, top_z + 0.002),
                       bevel=0.0008, mat=sh["black_metal"] if is_light else sh["steel"], col=col)
    for mi, mx in enumerate((-0.076, 0.0, 0.076)):
        sc.add_beveled_box(f"WFCan_{mi}", (0.056, 0.072, 0.016), (mx, 0.024, top_z + 0.012),
                           bevel=0.0016, segments=2, mat=sh["black_metal"] if mi == 1 else cheek_mat, col=col)
        for sx in (-0.020, 0.020):
            sc.add_hex_screw(f"WFCanScr_{mi}_{sx:.3f}", (mx + sx, 0.050, top_z + 0.021),
                             radius=0.0018, height=0.0012, mat=sh["chrome"], col=col)
    # Recessed heat-sink fins along back
    for fi in range(11):
        fx = -0.105 + fi * 0.021
        sc.add_beveled_box(f"WFFin_{fi}", (0.004, 0.036, 0.014), (fx, 0.078, top_z + 0.011),
                           bevel=0.0005, mat=sh["black_metal"], col=col)

    # Front brushed faceplate + 3 fluted West-Coast colored knobs (crimson, cobalt, amber)
    sc.add_beveled_box("WFBezel", (W - 0.038, 0.008, BH - 0.008), (0.0, FY + 0.002, CZ), bevel=0.0009, mat=sh["black_metal"], col=col)
    sc.add_uv_plane("WFFace", 0.266, 0.072, (0.0, FY - 0.0024, CZ), rot=(math.pi * 0.5, 0.0, 0.0), mat=face_mat, col=col)

    knob_specs = (
        (-0.094, (0.68, 0.08, 0.06), -0.55),  # FOLD (crimson)
        (-0.044, (0.08, 0.36, 0.68),  0.15),  # SYM (cobalt)
        ( 0.006, (0.76, 0.44, 0.06),  0.48),  # SHAPE (amber)
    )
    for ki, (kx, rgb, ang) in enumerate(knob_specs):
        kmat = sc.make_pbr_mat(f"WFKnobMat_{ki}", rgb, 0.0, 0.24, coat_weight=0.55)
        sc.add_cylinder(f"WFSkirt_{ki}", 0.0165, 0.004, (kx, FY - 0.0042, CZ - 0.004),
                        rot=(math.pi * 0.5, 0.0, 0.0), segments=40, bevel=0.0008, mat=sh["black_metal"], col=col)
        sc.add_knurled_cylinder(f"WFKnob_{ki}", 0.0128, 0.016, ribs=18, rib_depth=0.00075,
                                location=(kx, FY - 0.012, CZ - 0.004), rot=(math.pi * 0.5, 0.0, 0.0),
                                bevel=0.0008, mat=kmat, col=col)
        sc.add_beveled_box(f"WFIdx_{ki}", (0.0018, 0.0016, 0.0095),
                           (kx + math.sin(ang) * 0.0055, FY - 0.0202, CZ - 0.004 + math.cos(ang) * 0.0055),
                           rot=(0.0, ang, 0.0), bevel=0.00025, mat=tm["porcelain"], col=col)

    # Mini green phosphor CRT oscilloscope display bezel showing folded sine trace!
    sc.add_beveled_box("WFScopeBez", (0.044, 0.005, 0.030), (0.056, FY - 0.0036, CZ - 0.004),
                       bevel=0.0012, mat=sh["black_metal"], col=col)
    crt_mat = sc.make_pbr_mat("WF_CrtScreen", (0.02, 0.09, 0.06), 0.0, 0.12, coat_weight=1.0,
                              emission_color=(0.06, 0.28, 0.18), emission_strength=0.45)
    sc.add_beveled_box("WFScopeScr", (0.036, 0.0015, 0.022), (0.056, FY - 0.0058, CZ - 0.004),
                       bevel=0.0005, mat=crt_mat, col=col)
    trace_mat = sc.make_pbr_mat("WF_CrtTrace", (0.35, 1.0, 0.62), 0.0, 0.05,
                                emission_color=(0.30, 1.0, 0.58), emission_strength=3.4)
    tpts = []
    for i in range(25):
        t = i / 24.0
        x = 0.056 - 0.015 + t * 0.030
        z = CZ - 0.004 + math.sin(t * math.pi * 2.0 * 2.0) * 0.0075 * math.cos(t * math.pi * 1.0)
        tpts.append((x, FY - 0.0068, z))
    sc.add_swept_tube("WFScopeTrace", tpts, 0.00065, mat=trace_mat, col=col)

    # 6-jack West-Coast 3.5mm/banana patch bay (3 rows x 2 cols)
    jacks = []
    for ri in range(3):
        for ci in range(2):
            jx = 0.094 + ci * 0.020
            jz = CZ + 0.012 - ri * 0.016
            ring_mat = (sh["brass"], sh["chrome"], sh["steel"])[ri]
            sc.add_cylinder(f"WFJackNut_{ri}_{ci}", 0.0048, 0.0036, (jx, FY - 0.0042, jz),
                            rot=(math.pi * 0.5, 0.0, 0.0), segments=6, bevel=0.0004, mat=ring_mat, col=col)
            sc.add_cylinder(f"WFJackHole_{ri}_{ci}", 0.0024, 0.0042, (jx, FY - 0.0044, jz),
                            rot=(math.pi * 0.5, 0.0, 0.0), segments=20, mat=recess_mat, col=col)
            jacks.append((jx, FY - 0.0056, jz))

    # 3 subtle stage indicator jewel LEDs on top front edge of bezel
    leds = []
    for li, lx in enumerate((-0.094, -0.044, 0.006)):
        lz = CZ + 0.021
        sc.add_cylinder(f"WFLedBez_{li}", 0.0032, 0.0024, (lx, FY - 0.0034, lz),
                        rot=(math.pi * 0.5, 0.0, 0.0), segments=24, mat=sh["chrome"], col=col)
        leds.append((lx, FY - 0.0048, lz))

    rig, cam = _finish_studio(scene, (0.0, -0.008, CZ * 0.94), (0.25, -0.71, 0.255), 54.0, 0.86,
                              _theme_exposure(theme), True, 68)
    return scene, rig, cam, col, ov_col, {"jacks": jacks, "leds": leds, "FY": FY, "CZ": CZ}


def add_fold_overlay(state_idx: int, meta: dict, ov_col: bpy.types.Collection) -> None:
    sh = sc.make_shared_mats()
    jacks = meta["jacks"]
    fy = meta["FY"]

    def _patch(name, a, b, rgb, sag=0.026, push=0.036):
        cmat = sc.make_pbr_mat(f"WF_{name}_Mat", rgb, 0.0, 0.52)
        for end_t, p in (("A", a), ("B", b)):
            sc.add_cylinder(f"WF_{name}_{end_t}", 0.0036, 0.015, (p[0], p[1] - 0.006, p[2]),
                            rot=(math.pi * 0.5, 0.0, 0.0), segments=20, bevel=0.0005, mat=cmat, col=ov_col)
        mid_x = 0.5 * (a[0] + b[0])
        mid_z = min(a[2], b[2]) - sag
        sc.add_swept_tube(f"WF_{name}_Cable", [
            (a[0], a[1] - 0.012, a[2]),
            (a[0] + 0.004, fy - push, a[2] - sag * 0.45),
            (mid_x + 0.008, fy - push - 0.010, max(0.008, mid_z)),
            (b[0] + 0.004, fy - push, b[2] - sag * 0.45),
            (b[0], b[1] - 0.012, b[2]),
        ], 0.0022, mat=cmat, col=ov_col)

    if state_idx == 0:
        _patch("C0", jacks[0], jacks[2], (0.72, 0.09, 0.06), sag=0.024, push=0.034)
    elif state_idx == 1:
        _patch("C1a", jacks[0], jacks[2], (0.72, 0.09, 0.06), sag=0.024, push=0.034)
        _patch("C1b", jacks[1], jacks[4], (0.86, 0.50, 0.08), sag=0.030, push=0.046)
    elif state_idx == 2:
        _patch("C2a", jacks[0], jacks[2], (0.72, 0.09, 0.06), sag=0.022, push=0.034)
        _patch("C2b", jacks[1], jacks[4], (0.86, 0.50, 0.08), sag=0.028, push=0.046)
        _patch("C2c", jacks[3], jacks[5], (0.10, 0.46, 0.86), sag=0.026, push=0.056)
    elif state_idx == 3:
        # Gold banana bias-offset jumper + glowing amber symmetry ring
        _patch("C3g", jacks[2], jacks[3], (0.84, 0.66, 0.24), sag=0.016, push=0.028)
        amb = sc.make_pbr_mat("WF_BiasEm", (1.0, 0.55, 0.08), 0.0, 0.08,
                              emission_color=(1.0, 0.55, 0.08), emission_strength=4.2)
        sc.add_turned_lathe("WF_BiasRing", [(0.014, 0.0), (0.0175, 0.0), (0.0175, 0.0022), (0.014, 0.0022)],
                            segments=40, location=(-0.044, fy - 0.0038, meta["CZ"] - 0.004),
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

    W, D, FH, BH = 0.312, 0.220, 0.016, 0.072
    FY, CZ = -D * 0.5, FH + BH * 0.5
    top_z = FH + BH

    cheek_mat = sc.make_walnut_mat("CR_Walnut", 0.94) if theme in ("ivory", "user") else tm["trim"]
    shell_mat = tm["body"] if theme != "darkMetal" else sc.make_pbr_mat(
        "CR_Shell", (0.056, 0.068, 0.092), 0.88, 0.24, anisotropic=0.68)
    face_mat = sc.make_image_mat("CR_Face", TEX_DIR / ("glass_face_light.png" if is_light else "glass_face_dark.png"),
                                 metallic=0.30 if not is_light else 0.0, roughness=0.34 if not is_light else 0.72)
    mirror_mat = sc.make_pbr_mat("CR_MirrorDeck", (0.76, 0.80, 0.86) if not is_light else (0.86, 0.88, 0.92),
                                 1.0, 0.09)
    _add_feet(W, D, FH, theme, sh, col)

    sc.add_beveled_box("CRCore", (W - 0.036, D - 0.010, BH), (0.0, 0.0, CZ), bevel=0.0010, segments=2, mat=shell_mat, col=col)
    for sx in (-1.0, 1.0):
        sc.add_beveled_box(f"CRCheek_{sx:.0f}", (0.020, D, BH + 0.004), (sx * (W * 0.5 - 0.010), 0.0, CZ),
                           bevel=0.0010, segments=2, mat=cheek_mat, col=col)

    # Recessed mirrored optical bench bay on top deck
    sc.add_beveled_box("CROpticalBench", (W - 0.056, 0.128, 0.005), (0.0, 0.006, top_z + 0.0022),
                       bevel=0.0010, mat=mirror_mat, col=col)
    for sx in (-1.0, 1.0):
        # Turned-brass horizontal optical collimator barrels framing the prisms!
        sc.add_cylinder(f"CRBarrel_{sx:.0f}", 0.020, 0.036, (sx * 0.112, 0.006, top_z + 0.032),
                        rot=(0.0, math.pi * 0.5, 0.0), segments=48, bevel=0.0016, mat=sh["brass"], col=col)
        sc.add_cylinder(f"CRColMount_{sx:.0f}", 0.009, 0.028, (sx * 0.112, 0.006, top_z + 0.016),
                        segments=32, mat=sh["black_metal"], col=col)
        sc.add_cylinder(f"CRLensRim_{sx:.0f}", 0.017, 0.006, (sx * 0.094, 0.006, top_z + 0.032),
                        rot=(0.0, math.pi * 0.5, 0.0), segments=48, bevel=0.0008, mat=sh["chrome"], col=col)

    # 3 faceted solid optical crystal prisms / lenses mounted in precision brass gimbal bases!
    crystal_mat = sc.make_arch_glass("CR_Crystal", roughness=0.012, tint=(0.90, 0.96, 1.0), max_refl=0.22)
    glow_colors = (
        (0.18, 0.78, 1.0),   # 0: sapphire/cyan (high tone)
        (1.0,  0.90, 0.72),  # 1: warm champagne pearl (mid tone)
        (0.95, 0.42, 0.92),  # 2: amber-violet dispersion (low tone / drive)
    )
    gcol = glow_colors[max(0, min(2, glow_mode))] if glow_mode >= 0 else glow_colors[0]
    beam_mat = sc.make_pbr_mat("CR_BeamEm", gcol, 0.0, 0.08,
                               emission_color=gcol, emission_strength=9.5 if glow_only else 1.2)

    for pi, px in enumerate((-0.052, 0.0, 0.052)):
        # Brass pedestal mount + gimbal ring
        sc.add_cylinder(f"CRPedBase_{pi}", 0.017, 0.010, (px, 0.006, top_z + 0.009),
                        segments=40, bevel=0.0010, mat=sh["brass"], col=col)
        sc.add_turned_lathe(f"CRGimbal_{pi}", [
            (0.022, -0.004), (0.025, -0.004), (0.025, 0.004), (0.022, 0.004),
        ], segments=48, location=(px, 0.006, top_z + 0.036), rot=(0.0, math.pi * 0.5, 0.0),
           mat=sh["brass"], col=col)
        # Inner optical emissive core beam inside each prism (rendered into glow_col for live modulation!)
        sc.add_cylinder(f"CRCoreGlow_{pi}", 0.0085 if not glow_only else 0.0135, 0.030,
                        (px, 0.006, top_z + 0.036), rot=(0.0, math.pi * 0.5, 0.0),
                        segments=24, mat=beam_mat, col=glow_col)
        if not glow_only:
            # Faceted triangular/hexagonal crystal prism!
            if pi == 1:
                bpy.ops.mesh.primitive_ico_sphere_add(subdivisions=2, radius=0.026,
                                                      location=(px, 0.006, top_z + 0.038))
            else:
                bpy.ops.mesh.primitive_cylinder_add(vertices=6, radius=0.023, depth=0.026,
                                                    location=(px, 0.006, top_z + 0.036),
                                                    rotation=(0.0, math.pi * 0.5, 0.35 if pi == 0 else -0.35))
            pr = bpy.context.active_object
            pr.name = f"CRPrism_{pi}"
            pr.data.materials.append(crystal_mat)
            sc.link_obj(pr, col)

    # Horizontal laser/optical filament bar uniting all 3 prisms inside glow_col
    sc.add_cylinder("CROpticalBeam", 0.0032 if not glow_only else 0.0060, 0.184,
                    (0.0, 0.006, top_z + 0.036), rot=(0.0, math.pi * 0.5, 0.0),
                    segments=18, mat=beam_mat, col=glow_col)

    # Front brushed faceplate + 3 turned-chrome optical knobs + sapphire pilot jewel
    sc.add_beveled_box("CRBezel", (W - 0.038, 0.008, BH - 0.008), (0.0, FY + 0.002, CZ), bevel=0.0009, mat=sh["black_metal"], col=col)
    sc.add_uv_plane("CRFace", 0.266, 0.072, (0.0, FY - 0.0024, CZ), rot=(math.pi * 0.5, 0.0, 0.0), mat=face_mat, col=col)
    for ki, (kx, ang) in enumerate(((-0.088, -0.35), (-0.022, 0.20), (0.044, 0.55))):
        sc.add_cylinder(f"CRSkirt_{ki}", 0.016, 0.004, (kx, FY - 0.0042, CZ - 0.004),
                        rot=(math.pi * 0.5, 0.0, 0.0), segments=48, bevel=0.0008, mat=sh["black_metal"], col=col)
        sc.add_knurled_cylinder(f"CRKnob_{ki}", 0.0128, 0.016, ribs=32, rib_depth=0.00032,
                                location=(kx, FY - 0.012, CZ - 0.004), rot=(math.pi * 0.5, 0.0, 0.0),
                                bevel=0.0008, mat=sh["chrome"], col=col)
        sc.add_beveled_box(f"CRIdx_{ki}", (0.0016, 0.0014, 0.008),
                           (kx + math.sin(ang) * 0.005, FY - 0.0202, CZ - 0.004 + math.cos(ang) * 0.005),
                           rot=(0.0, ang, 0.0), bevel=0.0002, mat=sh["black_metal"], col=col)

    pilot_pt = (0.098, FY - 0.0048, CZ - 0.002)
    sc.add_cylinder("CRPilotBez", 0.0072, 0.004, (0.098, FY - 0.0034, CZ - 0.002),
                    rot=(math.pi * 0.5, 0.0, 0.0), segments=32, mat=sh["brass"], col=col)
    bpy.ops.mesh.primitive_uv_sphere_add(segments=24, ring_count=14, radius=0.0048, location=pilot_pt)
    pj = bpy.context.active_object
    pj.name = "CRPilotJewel"
    pj.scale = (1.0, 0.72, 1.0)
    pj.data.materials.append(sc.make_pbr_mat("CR_PilotMat", (0.12, 0.68, 1.0), 0.0, 0.06,
                                             emission_color=(0.14, 0.76, 1.0), emission_strength=2.2))
    sc.link_obj(pj, glow_col if glow_only else col)

    w = GLOW_W if glow_only else TILE_W
    h = GLOW_H if glow_only else TILE_H
    rig, cam = _finish_studio(scene, (0.0, -0.006, CZ * 1.12), (0.25, -0.71, 0.278), 54.0, 0.86,
                              0.0 if glow_only else _theme_exposure(theme), not glow_only,
                              28 if glow_only else 72, w=w, h=h)
    return scene, rig, cam, col, glow_col, {"pilot": pilot_pt}


# ===========================================================================
# 3. DIGITAL (MiBoX AD-12 Vintage Studio PCM Quantizer)
# ===========================================================================
def build_digital_unit(theme: str, model_idx: int = -1):
    sc.clear_scene()
    scene = bpy.context.scene
    tm = sc.make_theme_materials(theme)
    sh = sc.make_shared_mats()
    col = sc.create_collection("DigChassis")
    mdl_col = sc.create_collection("DigModelOverlay")
    is_light = theme in ("ivory", "whiteMonster")

    W, D, FH, BH = 0.312, 0.218, 0.016, 0.080
    FY, CZ = -D * 0.5, FH + BH * 0.5
    top_z = FH + BH

    cheek_mat = sc.make_walnut_mat("AD_Walnut", 0.90) if theme in ("ivory", "user") else tm["trim"]
    shell_mat = tm["body"] if theme != "darkMetal" else sc.make_pbr_mat(
        "AD_Shell", (0.055, 0.058, 0.068), 0.80, 0.34, bump_scale=420, bump_strength=0.032)
    face_mat = sc.make_image_mat("AD_Face", TEX_DIR / ("digital_face_light.png" if is_light else "digital_face_dark.png"),
                                 metallic=0.22 if not is_light else 0.0, roughness=0.40 if not is_light else 0.72)
    recess_mat = sc.make_pbr_mat("AD_Recess", (0.012, 0.014, 0.018), 0.70, 0.50)
    _add_feet(W, D, FH, theme, sh, col)

    core = sc.add_beveled_box("ADCore", (W - 0.036, D - 0.010, BH), (0.0, 0.0, CZ), bevel=0.0010, segments=2, mat=shell_mat, col=col)
    for sx in (-1.0, 1.0):
        sc.add_beveled_box(f"ADCheek_{sx:.0f}", (0.020, D, BH + 0.004), (sx * (W * 0.5 - 0.010), 0.0, CZ),
                           bevel=0.0010, segments=2, mat=cheek_mat, col=col)
        # Rack-style anodized front grab handles
        sc.add_cylinder(f"ADEar_{sx:.0f}", 0.0042, BH - 0.022, (sx * (W * 0.5 - 0.010), FY - 0.014, CZ),
                        segments=24, bevel=0.0008, mat=sh["chrome"], col=col)
        for sz in (-1.0, 1.0):
            sc.add_cylinder(f"ADEarArm_{sx:.0f}_{sz:.0f}", 0.0040, 0.016,
                            (sx * (W * 0.5 - 0.010), FY - 0.006, CZ + sz * (BH * 0.5 - 0.014)),
                            rot=(math.pi * 0.5, 0.0, 0.0), segments=20, mat=sh["chrome"], col=col)

    # Open recessed top DAC/ROM cartridge bay with gold-plated edge connectors
    bay_cut = sc.add_beveled_box("_ADBayCut", (0.214, 0.122, 0.016), (0.0, 0.008, top_z - 0.006), bevel=0.0, col=col)
    sc.apply_boolean_cut(core, bay_cut, operation="DIFFERENCE", remove_cutter=True)
    sc.add_beveled_box("ADBayFloor", (0.216, 0.124, 0.002), (0.0, 0.008, top_z - 0.013), bevel=0.0, mat=recess_mat, col=col)
    for gi in range(16):
        gx = -0.090 + gi * 0.012
        sc.add_beveled_box(f"ADEdgePin_{gi}", (0.005, 0.014, 0.0022), (gx, -0.042, top_z - 0.0112),
                           bevel=0.0002, mat=sh["brass"], col=col)

    # Front brushed faceplate + dark quantize LED window + 4 mechanical keys + BNC clock jacks
    sc.add_beveled_box("ADBezel", (W - 0.038, 0.008, BH - 0.008), (0.0, FY + 0.002, CZ), bevel=0.0009, mat=sh["black_metal"], col=col)
    sc.add_uv_plane("ADFace", 0.266, 0.072, (0.0, FY - 0.0024, CZ), rot=(math.pi * 0.5, 0.0, 0.0), mat=face_mat, col=col)
    sc.add_beveled_box("ADMeterWin", (0.116, 0.004, 0.028), (-0.056, FY - 0.0038, CZ - 0.002),
                       bevel=0.0010, mat=recess_mat, col=col)
    leds = []
    for li in range(8):
        lx = -0.102 + li * 0.0132
        leds.append((lx, FY - 0.0062, CZ - 0.002))
        sc.add_beveled_box(f"ADLedOff_{li}", (0.008, 0.0014, 0.012), (lx, FY - 0.0054, CZ - 0.002),
                           bevel=0.0002, mat=sh["black_metal"], col=col)
    # 4 mechanical square mode keys
    for ki in range(4):
        kx = 0.018 + ki * 0.0175
        sc.add_beveled_box(f"ADKey_{ki}", (0.0135, 0.009, 0.014), (kx, FY - 0.0058, CZ - 0.002),
                           bevel=0.0010, mat=sh["steel"] if ki != 0 else sh["brass"], col=col)
    # Twin BNC Word-Clock connectors on right
    for bz in (CZ + 0.009, CZ - 0.011):
        sc.add_cylinder(f"ADBnc_{bz:.3f}", 0.0058, 0.010, (0.104, FY - 0.0068, bz),
                        rot=(math.pi * 0.5, 0.0, 0.0), segments=28, bevel=0.0006, mat=sh["chrome"], col=col)

    # Holdout 3D DAC / IC loadout seated inside top bay (1:1 with digitalTypeNames!)
    if model_idx == 0:
        # 16-bit: gold-lidded ceramic Burr-Brown R-2R Precision DAC + twin brass shield cans + emerald glow
        pcb = sc.make_pbr_mat("AD_PcbNavy", (0.02, 0.06, 0.14), 0.15, 0.36)
        sc.add_beveled_box("M0_Pcb", (0.200, 0.108, 0.004), (0.0, 0.008, top_z - 0.009), bevel=0.0004, mat=pcb, col=mdl_col)
        sc.add_beveled_box("M0_Dac", (0.088, 0.056, 0.016), (-0.036, 0.010, top_z + 0.001), bevel=0.0012, mat=sh["black_metal"], col=mdl_col)
        sc.add_beveled_box("M0_GoldLid", (0.072, 0.042, 0.003), (-0.036, 0.010, top_z + 0.010), bevel=0.0006, mat=sh["brass"], col=mdl_col)
        for ci, cy in enumerate((-0.018, 0.034)):
            sc.add_cylinder(f"M0_Can_{ci}", 0.022, 0.026, (0.056, cy, top_z + 0.006),
                            segments=40, bevel=0.0015, mat=sh["brass"], col=mdl_col)
    elif model_idx == 1:
        # 12-bit: forest-green vintage PCB + UV-windowed ceramic EPROM + HC-49 crystal can
        pcb = sc.make_pbr_mat("AD_PcbGreen", (0.025, 0.14, 0.055), 0.12, 0.38)
        cer = sc.make_pbr_mat("AD_Ceramic", (0.28, 0.18, 0.12), 0.0, 0.32)
        sc.add_beveled_box("M1_Pcb", (0.200, 0.108, 0.004), (0.0, 0.008, top_z - 0.009), bevel=0.0004, mat=pcb, col=mdl_col)
        sc.add_beveled_box("M1_Eprom", (0.082, 0.032, 0.012), (-0.038, 0.018, top_z - 0.001), bevel=0.0008, mat=cer, col=mdl_col)
        sc.add_beveled_box("M1_Window", (0.022, 0.016, 0.002), (-0.038, 0.018, top_z + 0.0056), bevel=0.0003, mat=sh["chrome"], col=mdl_col)
        sc.add_beveled_box("M1_Xtal", (0.024, 0.012, 0.022), (0.052, 0.020, top_z + 0.004), bevel=0.003, mat=sh["chrome"], col=mdl_col)
        for ri in range(6):
            sc.add_cylinder(f"M1_Cap_{ri}", 0.006, 0.016, (-0.072 + ri * 0.028, -0.024, top_z + 0.001),
                            segments=20, bevel=0.0006, mat=sh["steel"], col=mdl_col)
    elif model_idx == 2:
        # 8-bit: matte-black DIP-40 IC array + chunky red 8-bit binary LED ladder
        pcb = sc.make_pbr_mat("AD_PcbSlate", (0.06, 0.06, 0.07), 0.25, 0.42)
        red_em = sc.make_pbr_mat("AD_RedEm", (1.0, 0.14, 0.08), 0.0, 0.08,
                                 emission_color=(1.0, 0.16, 0.08), emission_strength=3.6)
        sc.add_beveled_box("M2_Pcb", (0.200, 0.108, 0.004), (0.0, 0.008, top_z - 0.009), bevel=0.0004, mat=pcb, col=mdl_col)
        for row_y in (-0.014, 0.028):
            sc.add_beveled_box(f"M2_Dip_{row_y:.3f}", (0.128, 0.028, 0.012), (-0.018, row_y, top_z - 0.001),
                               bevel=0.0008, mat=sh["bakelite_black"], col=mdl_col)
        for bi in range(8):
            sc.add_beveled_box(f"M2_Led_{bi}", (0.010, 0.010, 0.010), (0.074, -0.030 + bi * 0.011, top_z + 0.002),
                               bevel=0.0012, mat=red_em if bi % 2 == 0 else sh["black_metal"], col=mdl_col)
    elif model_idx == 3:
        # Bit Crush: exposed circuit-bent gold pin-header matrix + colorful jumper wires + crimson bar
        pcb = sc.make_pbr_mat("AD_PcbAmber", (0.24, 0.14, 0.04), 0.10, 0.40)
        sc.add_beveled_box("M3_Pcb", (0.200, 0.108, 0.004), (0.0, 0.008, top_z - 0.009), bevel=0.0004, mat=pcb, col=mdl_col)
        for px in (-0.068, -0.022, 0.024, 0.068):
            for py in (-0.020, 0.030):
                sc.add_cylinder(f"M3_Pin_{px:.3f}_{py:.3f}", 0.0032, 0.018, (px, py, top_z + 0.001),
                                segments=12, mat=sh["brass"], col=mdl_col)
        jcols = ((0.92, 0.14, 0.12), (0.96, 0.72, 0.08), (0.12, 0.72, 0.96))
        for ji, (x0, y0, x1, y1, rgb) in enumerate((
            (-0.068, -0.020, -0.022, 0.030, jcols[0]),
            (-0.022, -0.020,  0.068, 0.030, jcols[1]),
            ( 0.024, -0.020,  0.068, -0.020, jcols[2]),
        )):
            jm = sc.make_pbr_mat(f"M3_Jmp_{ji}", rgb, 0.0, 0.42)
            sc.add_swept_tube(f"M3_Wire_{ji}", [
                (x0, y0, top_z + 0.008),
                (0.5 * (x0 + x1), 0.5 * (y0 + y1), top_z + 0.032 + ji * 0.006),
                (x1, y1, top_z + 0.008),
            ], 0.0024, mat=jm, col=mdl_col)
    elif model_idx == 4:
        # Sample Hold: machined chrome/brass BNC clock-divider turret + cyan strobe ring
        pcb = sc.make_pbr_mat("AD_PcbTeal", (0.02, 0.11, 0.13), 0.15, 0.34)
        cyan_em = sc.make_pbr_mat("AD_CyanEm", (0.14, 0.88, 1.0), 0.0, 0.06,
                                  emission_color=(0.14, 0.90, 1.0), emission_strength=3.8)
        sc.add_beveled_box("M4_Pcb", (0.200, 0.108, 0.004), (0.0, 0.008, top_z - 0.009), bevel=0.0004, mat=pcb, col=mdl_col)
        sc.add_cylinder("M4_Turret", 0.036, 0.024, (0.0, 0.008, top_z + 0.005),
                        segments=48, bevel=0.0016, mat=sh["chrome"], col=mdl_col)
        sc.add_turned_lathe("M4_StrobeRing", [(0.024, top_z + 0.016), (0.031, top_z + 0.016),
                                              (0.031, top_z + 0.019), (0.024, top_z + 0.019)],
                            segments=48, location=(0.0, 0.008, 0.0), mat=cyan_em, col=mdl_col)
        sc.add_knurled_cylinder("M4_ClockKnob", 0.018, 0.014, ribs=28, rib_depth=0.0005,
                                location=(0.0, 0.008, top_z + 0.024), bevel=0.0008, mat=sh["brass"], col=mdl_col)
        for sx in (-0.072, 0.072):
            sc.add_cylinder(f"M4_BncT_{sx:.3f}", 0.008, 0.022, (sx, 0.008, top_z + 0.004),
                            segments=28, bevel=0.0008, mat=sh["chrome"], col=mdl_col)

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
        print(f"  [fold] fold_{i}_{theme}.png")

    for si in range(4):
        scene, rig, cam, col, ov_col, meta = build_wavefolder("darkMetal")
        sc.set_collection_holdout(col, True)
        rig["ground"].hide_render = True
        add_fold_overlay(si, meta, ov_col)
        sc.render_to(scene, TMP_DIR / f"fold_state_{si}.png")
        print(f"  [fold] fold_state_{si}.png")

    # 2. Glass: 6 themes + 3 pure emissive glow passes
    for i, theme in enumerate(sc.THEMES):
        scene, rig, cam, col, glow_col, meta = build_glass_unit(theme, glow_mode=0, glow_only=False)
        if i == 0:
            layout["glassPilot"] = [round(v, 6) for v in sc.world_to_uv(scene, cam, meta["pilot"])]
        if theme == "darkMetal":
            bpy.ops.file.pack_all()
            bpy.ops.wm.save_as_mainfile(filepath=str(SCRIPT_DIR / "glass_master.blend"))
        sc.render_to(scene, TMP_DIR / f"glass_{i}_{theme}.png")
        print(f"  [glass] glass_{i}_{theme}.png")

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
        print(f"  [glass] glass_glow_{gi}.png")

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
        print(f"  [digital] digital_{i}_{theme}.png")

    for mi in range(5):
        scene, rig, cam, col, mdl_col, _ = build_digital_unit("darkMetal", model_idx=mi)
        sc.set_collection_holdout(col, True)
        rig["ground"].hide_render = True
        sc.render_to(scene, TMP_DIR / f"digital_model_{mi}.png")
        print(f"  [digital] digital_model_{mi}.png")

    (SCRIPT_DIR / "sat_trio_layout.json").write_text(json.dumps(layout, indent=2), encoding="utf-8")
    print("Wrote sat_trio_layout.json")


if __name__ == "__main__":
    run_full()
