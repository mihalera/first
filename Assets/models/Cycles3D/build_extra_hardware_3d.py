"""100% Original CC0-1.0 Blender 5.3.1 builder & Cycles OptiX renderer for
5 additional MiBoX studio hardware modules:
  1. Preamp      -> preamp_master.blend      (Neve 1073-style desktop mic preamp)
  2. DI Box      -> dibox_master.blend       (RNDI / Radial active direct box)
  3. Transformer -> xfmr_master.blend        (Twin exposed Permalloy/Steel open-frame transformers)
  4. Transistor  -> transistor_master.blend  (Class-A discrete TO-3 & TO-5 heatsink deck)
  5. Amp & Cab   -> ampcab_master.blend      (50W boutique head + angled 4x12 half-stack)

Modes:
  preview -> saves all 5 .blend masters + renders darkMetal & ivory hero previews
  full    -> saves all 5 .blend masters + renders all 6 themes (560x320) per model
             into Assets/models/Cycles3D/_tmp_extra/
"""
from __future__ import annotations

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
TMP_DIR = SCRIPT_DIR / "_tmp_extra"
PREVIEW_DIR = Path(r"C:\Users\miska\.gemini\antigravity\brain\c697266f-fdb6-41f2-8ba9-33dec8a484f4\scratch\cycles_previews")

TILE_W, TILE_H = 560, 320


def _finish_studio(scene, target, cam_pos, lens_mm, scale, exp, transparent, samples):
    sc.setup_cycles_optix(scene, width=TILE_W, height=TILE_H, samples=samples,
                          transparent=transparent, exposure=exp)
    sc.disable_caustics(scene, 2.5)
    sc.set_world_studio_gradient(scene, (0.05, 0.055, 0.068, 1.0),
                                 (0.28, 0.30, 0.36, 1.0), strength=1.05)
    rig = sc.setup_studio_rig(target=target, scale=scale, key_mult=1.35)
    rig["ground"].location.z = 0.0
    sc.setup_camera("HwCam", cam_pos, target, lens_mm=lens_mm)
    return rig


def _add_round_vu(name_pfx, cx, fy, vz, radius, vu_mat, vu_glass, sh, col):
    sc.add_cylinder(f"{name_pfx}_Brass", radius + 0.004, 0.005, (cx, fy - 0.0002, vz),
                    rot=(math.pi * 0.5, 0.0, 0.0), segments=48, bevel=0.0012, mat=sh["brass"], col=col)
    sc.add_cylinder(f"{name_pfx}_Ring", radius + 0.0018, 0.0062, (cx, fy - 0.0008, vz),
                    rot=(math.pi * 0.5, 0.0, 0.0), segments=48, bevel=0.0008, mat=sh["black_metal"], col=col)
    bpy.ops.mesh.primitive_cylinder_add(vertices=48, radius=radius, depth=0.0005,
                                        location=(cx, fy - 0.0042, vz),
                                        rotation=(math.pi * 0.5, 0.0, 0.0))
    vud = bpy.context.active_object
    vud.name = f"{name_pfx}_Dial"
    bm = bmesh.new()
    bm.from_mesh(vud.data)
    uv = bm.loops.layers.uv.verify()
    d = radius * 2.0
    for f in bm.faces:
        for loop in f.loops:
            loop[uv].uv = (0.5 + loop.vert.co.x / d, 0.5 + loop.vert.co.y / d)
    bm.to_mesh(vud.data)
    bm.free()
    vud.data.materials.append(vu_mat)
    sc.link_obj(vud, col)
    sc.add_beveled_box(f"{name_pfx}_Needle", (0.0009, 0.0008, radius * 0.92),
                       (cx + radius * 0.14, fy - 0.0049, vz - radius * 0.10),
                       rot=(0.0, -0.24, 0.0), bevel=0.0, mat=sh["black_metal"], col=col)
    sc.add_cylinder(f"{name_pfx}_Glass", radius + 0.0002, 0.0004, (cx, fy - 0.0056, vz),
                    rot=(math.pi * 0.5, 0.0, 0.0), segments=48, mat=vu_glass, col=col)


# ===========================================================================
# 1. PREAMP (Neve 1073-style desktop studio mic preamp)
# ===========================================================================
def build_preamp(theme: str):
    sc.clear_scene()
    scene = bpy.context.scene
    tm = sc.make_theme_materials(theme)
    sh = sc.make_shared_mats()
    col = sc.create_collection("Preamp")
    is_light = theme in ("ivory", "whiteMonster")

    W, D, FH, BH = 0.312, 0.214, 0.016, 0.088
    FY = -D * 0.5
    CZ = FH + BH * 0.5

    cheek_mat = sc.make_walnut_mat("Pre_Walnut", 0.98) if theme in ("user", "darkMetal", "ivory") else tm["trim"]
    shell_mat = tm["body"] if theme != "darkMetal" else sc.make_pbr_mat("Pre_BlueGrey", (0.14, 0.18, 0.22), 0.78, 0.34, bump_scale=380, bump_strength=0.032)
    face_tex = TEX_DIR / ("preamp_face_light.png" if is_light else "preamp_face_dark.png")
    face_mat = sc.make_image_mat("Pre_Face", face_tex, metallic=0.45 if not is_light else 0.18, roughness=0.30)
    vu_mat = sc.make_image_mat("Pre_VU", TEX_DIR / "amp_vu_dial.png", roughness=0.34, emission_strength=0.90)
    vu_glass = sc.make_arch_glass("Pre_VUGlass", roughness=0.02, max_refl=0.16)
    marconi_red = sc.make_pbr_mat("Pre_MarconiRed", (0.68, 0.10, 0.08), 0.0, 0.24, coat_weight=0.55)
    led_red = sc.make_pbr_mat("Pre_LedR", (1.0, 0.12, 0.06), emission_color=(1.0, 0.14, 0.06), emission_strength=4.2)
    led_amb = sc.make_pbr_mat("Pre_LedA", (1.0, 0.65, 0.08), emission_color=(1.0, 0.65, 0.08), emission_strength=3.8)
    recess_mat = sc.make_pbr_mat("Pre_Recess", (0.022, 0.024, 0.030), 0.75, 0.45, ao_strength=0.55)

    # 4 heavy rubber + metal feet at exact z = 0.000
    for sx in (-1.0, 1.0):
        for sy in (-1.0, 1.0):
            fx, fy = sx * (W * 0.5 - 0.036), sy * (D * 0.5 - 0.034)
            sc.add_knurled_cylinder(f"FootR_{int(sx)}_{int(sy)}", 0.018, FH * 0.58, ribs=20, rib_depth=0.0005,
                                    location=(fx, fy, FH * 0.29), mat=sh["rubber"], col=col)
            sc.add_cylinder(f"FootC_{int(sx)}_{int(sy)}", 0.020, FH * 0.44, (fx, fy, FH * 0.78),
                            segments=32, bevel=0.0012, mat=sh["brass"] if theme in ("ivory", "user") else sh["steel"], col=col)

    # Main shell + thick chamfered side cheeks + flush cooling louvers
    sc.add_beveled_box("PreCore", (W - 0.036, D - 0.008, BH), (0.0, 0.0, CZ), bevel=0.003, segments=3, mat=shell_mat, col=col)
    for sx in (-1.0, 1.0):
        sc.add_beveled_box(f"PreCheek_{int(sx)}", (0.020, D, BH + 0.004), (sx * (W * 0.5 - 0.010), 0.0, CZ),
                           bevel=0.0035, segments=3, mat=cheek_mat, col=col)
        sc.add_vent_louvers(f"PreLouvers_{int(sx)}", 5, 0.088, 0.0040, 0.010,
                            location=(sx * (W * 0.5 + 0.0003), 0.012, CZ), axis="side", mat=recess_mat, col=col)
    sc.add_vent_louvers("PreTopLouvers", 8, 0.145, 0.0042, 0.012,
                        location=(0.0, 0.042, FH + BH + 0.0002), axis="top_x", mat=recess_mat, col=col)
    # Brushed faceplate
    sc.add_beveled_box("PreBezel", (W - 0.038, 0.008, BH - 0.008), (0.0, FY + 0.002, CZ), bevel=0.002, mat=sh["black_metal"], col=col)
    sc.add_uv_plane("PreFace", W - 0.046, BH - 0.016, (0.0, FY - 0.0024, CZ),
                    rot=(math.pi * 0.5, 0.0, 0.0), mat=face_mat, col=col)
    for sx in (-1.0, 1.0):
        for sz in (-1.0, 1.0):
            sc.add_hex_screw(f"FaceBolt_{int(sx)}_{int(sz)}", (sx * (W * 0.5 - 0.028), FY - 0.0032, CZ + sz * (BH * 0.5 - 0.013)),
                             radius=0.0026, height=0.0018, rot=(math.pi * 0.5, 0.0, 0.0), mat=sh["chrome"], col=col)

    # Front Neutrik XLR combo jack (left)
    sc.add_cylinder("XLRBezel", 0.018, 0.008, (-0.102, FY - 0.004, CZ - 0.008), rot=(math.pi * 0.5, 0.0, 0.0), segments=32, bevel=0.0012, mat=sh["black_metal"], col=col)
    sc.add_cylinder("XLRCore", 0.013, 0.010, (-0.102, FY - 0.005, CZ - 0.008), rot=(math.pi * 0.5, 0.0, 0.0), segments=28, mat=recess_mat, col=col)
    for px, pz in ((-0.004, 0.003), (0.004, 0.003), (0.0, -0.004)):
        sc.add_cylinder(f"XLRPin_{px}", 0.0016, 0.009, (-0.102 + px, FY - 0.007, CZ - 0.008 + pz),
                        rot=(math.pi * 0.5, 0.0, 0.0), segments=10, mat=sh["brass"], col=col)

    # Iconic stepped red Marconi-style gain knob + concentric brass trim knob
    gx, gz = -0.048, CZ - 0.008
    sc.add_cylinder("GainSkirt", 0.020, 0.006, (gx, FY - 0.005, gz), rot=(math.pi * 0.5, 0.0, 0.0), segments=36, bevel=0.001, mat=sh["black_metal"], col=col)
    sc.add_knurled_cylinder("GainRed", 0.0155, 0.019, ribs=16, rib_depth=0.0012,
                            location=(gx, FY - 0.015, gz), rot=(math.pi * 0.5, 0.0, 0.0), mat=marconi_red, col=col)
    sc.add_beveled_box("GainPtr", (0.004, 0.008, 0.028), (gx - 0.003, FY - 0.021, gz + 0.004),
                       rot=(0.0, 0.42, 0.0), bevel=0.001, mat=marconi_red, col=col)
    sc.add_cylinder("GainTrim", 0.0085, 0.010, (gx, FY - 0.026, gz), rot=(math.pi * 0.5, 0.0, 0.0), segments=28, bevel=0.001, mat=sh["brass"], col=col)

    # 3 chrome bat toggle switches (48V / Ø / PAD) + jewel LEDs
    for i, tx in enumerate((0.002, 0.024, 0.046)):
        sc.add_cylinder(f"TogNut_{i}", 0.0045, 0.005, (tx, FY - 0.004, CZ - 0.006), rot=(math.pi * 0.5, 0.0, 0.0), segments=6, mat=sh["chrome"], col=col)
        sc.add_cylinder(f"TogBat_{i}", 0.0020, 0.016, (tx, FY - 0.011, CZ - 0.003), rot=(math.pi * 0.5 - (0.34 if i != 1 else -0.34), 0.0, 0.0), segments=14, mat=sh["chrome"], col=col)
        lmat = led_red if i == 0 else led_amb
        sc.add_cylinder(f"TogLed_{i}", 0.0030, 0.004, (tx, FY - 0.004, CZ - 0.022), rot=(math.pi * 0.5, 0.0, 0.0), segments=16, mat=lmat, col=col)

    # Warm-amber circular VU meter (right)
    _add_round_vu("PreVU", 0.092, FY - 0.0025, CZ - 0.006, 0.0195, vu_mat, vu_glass, sh, col)

    rig = _finish_studio(scene, (0.0, -0.012, CZ * 0.92), (0.24, -0.68, 0.245), 54.0, 0.85,
                         0.22 if theme in ("darkMetal", "charcoal") else (0.00 if theme == "whiteMonster" else 0.08),
                         True, 72)
    return scene, rig


# ===========================================================================
# 2. DI BOX (RNDI / Radial active transformer direct box)
# ===========================================================================
def build_dibox(theme: str):
    sc.clear_scene()
    scene = bpy.context.scene
    tm = sc.make_theme_materials(theme)
    sh = sc.make_shared_mats()
    col = sc.create_collection("DiBox")
    is_light = theme in ("ivory", "whiteMonster")

    W, D, FH, BH = 0.248, 0.172, 0.012, 0.068
    FY = -D * 0.5

    bumper_mat = sc.make_pbr_mat("DI_Bumper", (0.14, 0.16, 0.22) if is_light else (0.045, 0.048, 0.058), 0.78, 0.34, bump_scale=420, bump_strength=0.036)
    shell_mat = tm["body"] if theme != "darkMetal" else sc.make_pbr_mat("DI_Shell", (0.068, 0.075, 0.095), 0.88, 0.28, anisotropic=0.65)
    top_tex = TEX_DIR / ("dibox_top_light.png" if is_light else "dibox_top_dark.png")
    top_mat = sc.make_image_mat("DI_Top", top_tex, metallic=0.35 if not is_light else 0.15, roughness=0.34)
    recess_mat = sc.make_pbr_mat("DI_Recess", (0.022, 0.024, 0.030), 0.72, 0.44, ao_strength=0.55)
    led_green = sc.make_pbr_mat("DI_LedG", (0.10, 0.96, 0.34), emission_color=(0.10, 0.96, 0.34), emission_strength=4.5)
    led_amb = sc.make_pbr_mat("DI_LedA", (1.0, 0.65, 0.08), emission_color=(1.0, 0.65, 0.08), emission_strength=4.0)

    # 4 heavy rubber isolation feet at z = 0.000
    for sx in (-1.0, 1.0):
        for sy in (-1.0, 1.0):
            sc.add_knurled_cylinder(f"DIFoot_{int(sx)}_{int(sy)}", 0.016, FH, ribs=18, rib_depth=0.0004,
                                    location=(sx * (W * 0.5 - 0.032), sy * (D * 0.5 - 0.028), FH * 0.5), mat=sh["rubber"], col=col)

    # Rugged wrap-around steel chassis + protective side bumper cheeks
    sc.add_beveled_box("DICore", (W - 0.020, D - 0.010, BH), (0.0, 0.0, FH + BH * 0.5), bevel=0.004, segments=3, mat=shell_mat, col=col)
    for sx in (-1.0, 1.0):
        sc.add_beveled_box(f"DIBumper_{int(sx)}", (0.014, D, BH + 0.008), (sx * (W * 0.5 - 0.007), 0.0, FH + BH * 0.5 + 0.001),
                           bevel=0.004, segments=3, mat=bumper_mat, col=col)
        for sy in (-1.0, 1.0):
            sc.add_hex_screw(f"DIBolt_{int(sx)}_{int(sy)}", (sx * (W * 0.5 + 0.0006), sy * (D * 0.5 - 0.024), FH + BH * 0.5),
                             radius=0.0028, height=0.0018, rot=(0.0, sx * math.pi * 0.5, 0.0), mat=sh["chrome"], col=col)

    # Recessed silkscreen top plate
    sc.add_uv_plane("DITopPlate", W - 0.036, D - 0.022, (0.0, 0.0, FH + BH + 0.0005), mat=top_mat, col=col)
    # Recessed front 1/4" IN & THRU hex-nut jacks + PAD toggle
    sc.add_beveled_box("DIFrontRecess", (W - 0.044, 0.008, BH - 0.020), (0.0, FY + 0.004, FH + BH * 0.48),
                       bevel=0.0015, mat=recess_mat, col=col)
    for tag, jx in (("IN", -0.068), ("THRU", 0.0)):
        sc.add_cylinder(f"JackNut_{tag}", 0.0115, 0.007, (jx, FY - 0.002, FH + BH * 0.46), rot=(math.pi * 0.5, 0.0, 0.0), segments=6, mat=sh["chrome"], col=col)
        sc.add_cylinder(f"JackRim_{tag}", 0.0085, 0.0085, (jx, FY - 0.003, FH + BH * 0.46), rot=(math.pi * 0.5, 0.0, 0.0), segments=28, mat=sh["steel"], col=col)
        sc.add_cylinder(f"JackHole_{tag}", 0.0045, 0.010, (jx, FY - 0.0038, FH + BH * 0.46), rot=(math.pi * 0.5, 0.0, 0.0), segments=20, mat=recess_mat, col=col)

    # PAD & GND LIFT toggles + LEDs
    sc.add_cylinder("PadNut", 0.0045, 0.006, (0.066, FY - 0.002, FH + BH * 0.46), rot=(math.pi * 0.5, 0.0, 0.0), segments=6, mat=sh["chrome"], col=col)
    sc.add_cylinder("PadBat", 0.0022, 0.015, (0.066, FY - 0.009, FH + BH * 0.50), rot=(math.pi * 0.5 - 0.35, 0.0, 0.0), segments=14, mat=sh["chrome"], col=col)
    # Top status LEDs & rear GND toggle hint
    sc.add_cylinder("TopLedPwr", 0.0042, 0.005, (-0.060, 0.014, FH + BH + 0.0025), segments=20, mat=led_green, col=col)
    sc.add_cylinder("TopLedPad", 0.0042, 0.005, (0.060, 0.014, FH + BH + 0.0025), segments=20, mat=led_amb, col=col)
    sc.add_cylinder("TopGndNut", 0.0050, 0.005, (0.060, -0.022, FH + BH + 0.0025), segments=6, mat=sh["chrome"], col=col)
    sc.add_cylinder("TopGndBat", 0.0022, 0.013, (0.060, -0.022, FH + BH + 0.0085), segments=14, mat=sh["chrome"], col=col)

    rig = _finish_studio(scene, (0.0, -0.005, FH + BH * 0.45), (0.20, -0.52, 0.255), 52.0, 0.72,
                         0.22 if theme in ("darkMetal", "charcoal") else (0.00 if theme == "whiteMonster" else 0.08),
                         True, 72)
    return scene, rig


# ===========================================================================
# 3. TRANSFORMER (Twin exposed Permalloy & Silicon-Steel open-frame cores)
# ===========================================================================
def _build_open_transformer(name, cx, cy, z0, bell_mat, core_mat, copper_mat, bolt_mat, col):
    w, d, h = 0.088, 0.072, 0.084
    sc.add_beveled_box(f"{name}_Base", (w + 0.016, d + 0.014, 0.005), (cx, cy, z0 + 0.0025), bevel=0.001, mat=bell_mat, col=col)
    for sx in (-1.0, 1.0):
        for sy in (-1.0, 1.0):
            sc.add_hex_screw(f"{name}_Bolt_{int(sx)}_{int(sy)}", (cx + sx * (w * 0.5 + 0.003), cy + sy * (d * 0.5 + 0.002), z0 + 0.005),
                             radius=0.0024, height=0.002, mat=bolt_mat, col=col)
    # Grooved E-I lamination steel frame
    for i in range(6):
        lz = z0 + 0.010 + i * 0.0115
        sc.add_beveled_box(f"{name}_Lam_{i}", (w, d * 0.62, 0.0075), (cx, cy, lz), bevel=0.0008, mat=core_mat, col=col)
    # Gleaming ribbed copper-wound bobbin visible horizontally around the core!
    for wi in range(5):
        wz = z0 + 0.018 + wi * 0.0112
        sc.add_cylinder(f"{name}_CopperRib_{wi}", 0.032, 0.0092, (cx, cy, wz),
                        segments=48, bevel=0.0018, mat=copper_mat, col=col)
    # Black phenolic bobbin end-cheeks
    for bz in (z0 + 0.012, z0 + 0.068):
        sc.add_cylinder(f"{name}_Cheek_{bz:.3f}", 0.0345, 0.004, (cx, cy, bz), segments=48, bevel=0.0008, mat=bell_mat, col=col)
    # Top clamping yoke strap + brass rivets
    sc.add_beveled_box(f"{name}_TopClamp", (w + 0.004, d * 0.68, 0.012), (cx, cy, z0 + h - 0.006),
                       bevel=0.002, mat=bell_mat, col=col)


def build_transformer(theme: str):
    sc.clear_scene()
    scene = bpy.context.scene
    tm = sc.make_theme_materials(theme)
    sh = sc.make_shared_mats()
    col = sc.create_collection("Transformer")
    is_light = theme in ("ivory", "whiteMonster")

    W, D, FH, BH = 0.340, 0.256, 0.016, 0.066
    FY = -D * 0.5
    TZ = FH + BH

    cheek_mat = sc.make_walnut_mat("Xf_Walnut", 0.96) if theme in ("user", "darkMetal", "ivory") else tm["trim"]
    deck_mat = sc.make_pbr_mat("Xf_Deck", (0.76, 0.78, 0.82) if theme not in ("darkMetal", "charcoal") else (0.28, 0.30, 0.35),
                               0.96, 0.22, anisotropic=0.65, ao_strength=0.45)
    core_mat = sc.make_pbr_mat("Xf_Steel", (0.48, 0.50, 0.56), 0.96, 0.28, anisotropic=0.68, ao_strength=0.55)
    perm_mat = sc.make_pbr_mat("Xf_Permalloy", (0.72, 0.74, 0.78), 1.0, 0.20, anisotropic=0.72, ao_strength=0.50)
    copper_mat = sc.make_pbr_mat("Xf_Copper", (0.86, 0.42, 0.16), 1.0, 0.18, anisotropic=0.75, bump_scale=680, bump_strength=0.045)
    bell_mat = sc.make_pbr_mat("Xf_Bell", (0.048, 0.052, 0.062), 0.78, 0.42, bump_scale=620, bump_strength=0.06, ao_strength=0.55)
    recess_mat = sc.make_pbr_mat("Xf_Recess", (0.022, 0.024, 0.030), 0.75, 0.45)
    vu_mat = sc.make_image_mat("Xf_VU", TEX_DIR / "amp_vu_dial.png", roughness=0.34, emission_strength=0.90)
    vu_glass = sc.make_arch_glass("Xf_VUGlass", roughness=0.02, max_refl=0.16)
    badge_mat = sc.make_image_mat("Xf_Badge", TEX_DIR / "xfmr_badge.png", metallic=0.88, roughness=0.26)

    for sx in (-1.0, 1.0):
        for sy in (-1.0, 1.0):
            fx, fy = sx * (W * 0.5 - 0.038), sy * (D * 0.5 - 0.034)
            sc.add_knurled_cylinder(f"XfFootR_{int(sx)}_{int(sy)}", 0.018, FH * 0.52, ribs=20, rib_depth=0.0005,
                                    location=(fx, fy, FH * 0.26), mat=sh["rubber"], col=col)
            sc.add_cylinder(f"XfFootB_{int(sx)}_{int(sy)}", 0.020, FH * 0.48, (fx, fy, FH * 0.76), segments=32, bevel=0.0012, mat=sh["brass"], col=col)

    sc.add_beveled_box("XfBody", (W - 0.032, D - 0.006, BH), (0.0, 0.0, FH + BH * 0.5), bevel=0.003, mat=sh["black_metal"], col=col)
    sc.add_beveled_box("XfTopDeck", (W - 0.040, D - 0.016, 0.006), (0.0, 0.0, TZ - 0.002), bevel=0.001, mat=deck_mat, col=col)
    for sx in (-1.0, 1.0):
        sc.add_beveled_box(f"XfCheek_{int(sx)}", (0.020, D, BH + 0.004), (sx * (W * 0.5 - 0.010), 0.0, FH + BH * 0.5),
                           bevel=0.0035, segments=3, mat=cheek_mat, col=col)
        sc.add_vent_louvers(f"XfLouvers_{int(sx)}", 5, 0.108, 0.004, 0.010,
                            location=(sx * (W * 0.5 + 0.0003), 0.01, FH + BH * 0.5), axis="side", mat=recess_mat, col=col)

    # Twin exposed open-frame audio transformers (Permalloy L + Silicon Steel R)
    _build_open_transformer("XfL", -0.072, 0.024, TZ, bell_mat, perm_mat, copper_mat, sh["brass"], col)
    _build_open_transformer("XfR",  0.072, 0.024, TZ, bell_mat, core_mat, copper_mat, sh["brass"], col)
    # Center brass nameplate pedestal & braided cloth leads
    sc.add_beveled_box("XfPlinth", (0.056, 0.026, 0.020), (0.0, -0.044, TZ + 0.010), bevel=0.002, mat=bell_mat, col=col)
    sc.add_uv_plane("XfBadge", 0.050, 0.0185, (0.0, -0.0575, TZ + 0.010), rot=(math.pi * 0.5, 0.0, 0.0), mat=badge_mat, col=col)
    for sx in (-1.0, 1.0):
        sc.add_swept_tube(f"ClothWire_{int(sx)}",
                          [(sx * 0.048, -0.008, TZ + 0.032), (sx * 0.034, -0.038, TZ + 0.018), (sx * 0.024, -0.068, TZ + 0.004)],
                          0.0024, mat=sc.make_pbr_mat(f"XfWire_{int(sx)}", (0.72, 0.18, 0.12) if sx < 0 else (0.18, 0.24, 0.52), 0.0, 0.72), col=col)

    # Front brushed faceplate + 2 brass-bezel VU meters + 2 24-flute brass knobs
    fy = FY - 0.002
    sc.add_beveled_box("XfFace", (W - 0.040, 0.006, BH - 0.012), (0.0, fy + 0.002, FH + BH * 0.5),
                       bevel=0.0015, mat=sc.make_pbr_mat("XfFaceM", (0.82, 0.80, 0.76) if is_light else (0.16, 0.17, 0.20), 0.65 if not is_light else 0.18, 0.28), col=col)
    for mx, kx in ((-0.088, -0.030), (0.088, 0.030)):
        _add_round_vu(f"XfVU_{mx:.2f}", mx, fy - 0.001, FH + BH * 0.5, 0.0165, vu_mat, vu_glass, sh, col)
        sc.add_knurled_cylinder(f"XfKnob_{kx:.2f}", 0.0125, 0.020, ribs=24, rib_depth=0.0005,
                                location=(kx, fy - 0.011, FH + BH * 0.5), rot=(math.pi * 0.5, 0.0, 0.0), mat=sh["brass"], col=col)
        sc.add_cylinder(f"XfKnobCap_{kx:.2f}", 0.0098, 0.003, (kx, fy - 0.0215, FH + BH * 0.5), rot=(math.pi * 0.5, 0.0, 0.0), segments=32, mat=sh["bakelite_black"], col=col)

    rig = _finish_studio(scene, (0.0, -0.012, FH + BH * 0.92), (0.27, -0.78, 0.345), 54.0, 0.92,
                         0.22 if theme in ("darkMetal", "charcoal") else (0.00 if theme == "whiteMonster" else 0.08),
                         True, 72)
    return scene, rig


# ===========================================================================
# 4. TRANSISTOR (Discrete Class-A TO-3 & TO-5 heatsink deck)
# ===========================================================================
def build_transistor(theme: str):
    sc.clear_scene()
    scene = bpy.context.scene
    tm = sc.make_theme_materials(theme)
    sh = sc.make_shared_mats()
    col = sc.create_collection("Transistor")
    is_light = theme in ("ivory", "whiteMonster")

    W, D, FH, BH = 0.320, 0.236, 0.014, 0.068
    FY = -D * 0.5
    TZ = FH + BH

    body_mat = tm["body"] if theme != "darkMetal" else sc.make_pbr_mat("Tr_Body", (0.055, 0.058, 0.068), 0.90, 0.28, anisotropic=0.68)
    sink_mat = sc.make_pbr_mat("Tr_Sink", (0.12, 0.13, 0.15) if theme in ("darkMetal", "charcoal") else (0.58, 0.60, 0.64),
                               0.96, 0.30, anisotropic=0.72, ao_strength=0.55)
    face_tex = TEX_DIR / ("transistor_face_light.png" if is_light else "transistor_face_dark.png")
    face_mat = sc.make_image_mat("Tr_Face", face_tex, metallic=0.45 if not is_light else 0.16, roughness=0.30)
    ruby_mat = sc.make_pbr_mat("Tr_Ruby", (1.0, 0.36, 0.06), 0.0, 0.14, coat_weight=0.8,
                               emission_color=(1.0, 0.40, 0.08), emission_strength=3.0)
    mica_mat = sc.make_pbr_mat("Tr_Mica", (0.72, 0.58, 0.36), 0.0, 0.45)

    for sx in (-1.0, 1.0):
        for sy in (-1.0, 1.0):
            sc.add_knurled_cylinder(f"TrFoot_{int(sx)}_{int(sy)}", 0.017, FH, ribs=20, rib_depth=0.0005,
                                    location=(sx * (W * 0.5 - 0.036), sy * (D * 0.5 - 0.032), FH * 0.5), mat=sh["rubber"], col=col)

    sc.add_beveled_box("TrChassis", (W, D, BH), (0.0, 0.0, FH + BH * 0.5), bevel=0.004, segments=3, mat=body_mat, col=col)
    # Recessed finned aluminum heatsink deck across top
    sc.add_beveled_box("TrSinkBase", (W - 0.036, D - 0.044, 0.006), (0.0, 0.004, TZ + 0.001), bevel=0.001, mat=sink_mat, col=col)
    for i in range(13):
        fx = -0.120 + i * 0.020
        sc.add_beveled_box(f"TrFin_{i}", (0.0045, D - 0.056, 0.020), (fx, 0.004, TZ + 0.012), bevel=0.0008, mat=sink_mat, col=col)

    # 2 iconic diamond-flange TO-3 power transistors seated on mica insulators!
    for sx in (-1.0, 1.0):
        tx, ty = sx * 0.072, 0.018
        sc.add_beveled_box(f"TO3Mica_{int(sx)}", (0.044, 0.030, 0.002), (tx, ty, TZ + 0.023), bevel=0.0004, mat=mica_mat, col=col)
        sc.add_beveled_box(f"TO3Flange_{int(sx)}", (0.042, 0.028, 0.0035), (tx, ty, TZ + 0.0255), bevel=0.0018, mat=sh["steel"], col=col)
        sc.add_cylinder(f"TO3Can_{int(sx)}", 0.0125, 0.015, (tx, ty, TZ + 0.034), segments=36, bevel=0.0016, mat=sh["chrome"], col=col)
        for bx in (-0.016, 0.016):
            sc.add_hex_screw(f"TO3Bolt_{int(sx)}_{bx:.3f}", (tx + bx, ty, TZ + 0.027), radius=0.0024, height=0.002, mat=sh["brass"], col=col)

    # 3 vintage TO-5 metal-can germanium/silicon transistors on front deck rail
    for i, tx in enumerate((-0.036, 0.0, 0.036)):
        sc.add_cylinder(f"TO5Base_{i}", 0.0085, 0.004, (tx, -0.056, TZ + 0.022), segments=28, mat=sh["black_metal"], col=col)
        sc.add_cylinder(f"TO5Can_{i}", 0.0072, 0.014, (tx, -0.056, TZ + 0.030), segments=28, bevel=0.0012, mat=sh["chrome"] if i != 1 else sh["brass"], col=col)

    # Front faceplate + 3 skirted Bakelite/brass knobs + Ge/Si toggle + amber jewel lamp
    fy = FY - 0.002
    sc.add_uv_plane("TrFace", W - 0.026, BH - 0.014, (0.0, fy, FH + BH * 0.5),
                    rot=(math.pi * 0.5, 0.0, 0.0), mat=face_mat, col=col)
    for kx in (-0.068, 0.0, 0.068):
        sc.add_cylinder(f"TrSkirt_{kx:.2f}", 0.0145, 0.006, (kx, fy - 0.003, FH + BH * 0.46), rot=(math.pi * 0.5, 0.0, 0.0), segments=32, bevel=0.001, mat=sh["bakelite_black"], col=col)
        sc.add_knurled_cylinder(f"TrKnob_{kx:.2f}", 0.0112, 0.018, ribs=22, rib_depth=0.0005,
                                location=(kx, fy - 0.013, FH + BH * 0.46), rot=(math.pi * 0.5, 0.0, 0.0), mat=sh["brass"] if theme in ("ivory", "user") else sh["steel"], col=col)
        sc.add_beveled_box(f"TrIdx_{kx:.2f}", (0.0018, 0.002, 0.006), (kx, fy - 0.0225, FH + BH * 0.46 + 0.004), mat=tm["porcelain"], col=col)
    sc.add_cylinder("TrTogNut", 0.0042, 0.005, (-0.118, fy - 0.002, FH + BH * 0.46), rot=(math.pi * 0.5, 0.0, 0.0), segments=6, mat=sh["chrome"], col=col)
    sc.add_cylinder("TrTogBat", 0.0020, 0.014, (-0.118, fy - 0.009, FH + BH * 0.49), rot=(math.pi * 0.5 - 0.34, 0.0, 0.0), segments=12, mat=sh["chrome"], col=col)
    sc.add_cylinder("TrJewelBezel", 0.009, 0.006, (0.118, fy - 0.002, FH + BH * 0.46), rot=(math.pi * 0.5, 0.0, 0.0), segments=24, mat=sh["chrome"], col=col)
    sc.add_cylinder("TrJewel", 0.006, 0.008, (0.118, fy - 0.004, FH + BH * 0.46), rot=(math.pi * 0.5, 0.0, 0.0), segments=12, bevel=0.002, mat=ruby_mat, col=col)

    rig = _finish_studio(scene, (0.0, -0.008, FH + BH * 0.65), (0.25, -0.70, 0.300), 54.0, 0.86,
                         0.22 if theme in ("darkMetal", "charcoal") else (0.00 if theme == "whiteMonster" else 0.08),
                         True, 72)
    return scene, rig


# ===========================================================================
# 5. AMP & CAB (Boutique 50W Tube Head + 4x12 Half-Stack!)
# ===========================================================================
def build_ampcab(theme: str):
    sc.clear_scene()
    scene = bpy.context.scene
    tm = sc.make_theme_materials(theme)
    sh = sc.make_shared_mats()
    col = sc.create_collection("AmpCab")
    is_light = theme in ("ivory", "whiteMonster")

    CW, CD, FH, CH = 0.330, 0.168, 0.016, 0.236
    HW, HD, HH = 0.312, 0.140, 0.112
    FY = -CD * 0.5

    tolex_rgb = {
        "darkMetal": (0.018, 0.020, 0.025),
        "charcoal": (0.048, 0.052, 0.062),
        "metal": (0.30, 0.32, 0.36),
        "ivory": (0.76, 0.69, 0.56),
        "whiteMonster": (0.86, 0.88, 0.90),
        "user": (0.18, 0.105, 0.055),
    }[theme]
    tolex_mat = sc.make_pbr_mat("AC_Tolex", tolex_rgb, 0.12 if theme == "metal" else 0.0, 0.62,
                                specular=0.26, bump_scale=640, bump_strength=0.075, ao_strength=0.55)
    grille_mat = sc.make_pbr_mat("AC_Grille",
                                 (0.028, 0.025, 0.022) if not is_light else (0.16, 0.13, 0.095),
                                 0.0, 0.92, specular=0.14, bump_scale=1100, bump_strength=0.11, ao_strength=0.60)
    piping_mat = sh["chrome"] if theme in ("metal", "whiteMonster", "charcoal") else sh["brass"]
    face_mat = sc.make_image_mat("AC_Face", TEX_DIR / "ampcab_face.png", metallic=0.85, roughness=0.26)
    badge_mat = sc.make_image_mat("AC_Badge", TEX_DIR / "amp_badge.png", metallic=0.88, roughness=0.24)
    ruby_mat = sc.make_pbr_mat("AC_Ruby", (0.98, 0.08, 0.04), 0.0, 0.12, coat_weight=0.85,
                               emission_color=(1.0, 0.12, 0.04), emission_strength=3.0)
    recess_mat = sc.make_pbr_mat("AC_Recess", (0.015, 0.016, 0.020), 0.72, 0.48)

    # 4 heavy rubber casters/feet grounded flush at z = 0.000
    for sx in (-1.0, 1.0):
        for sy in (-1.0, 1.0):
            sc.add_knurled_cylinder(f"ACCaster_{int(sx)}_{int(sy)}", 0.017, FH, ribs=18, rib_depth=0.0004,
                                    location=(sx * (CW * 0.5 - 0.036), sy * (CD * 0.5 - 0.032), FH * 0.5), mat=sh["rubber"], col=col)

    # 4x12 Speaker Cabinet shell + gold/chrome perimeter piping + metal corner guards
    sc.add_beveled_box("CabShell", (CW, CD, CH), (0.0, 0.0, FH + CH * 0.5), bevel=0.006, segments=3, mat=tolex_mat, col=col)
    sc.add_beveled_box("CabGrille", (CW - 0.028, 0.008, CH - 0.028), (0.0, FY + 0.002, FH + CH * 0.5),
                       bevel=0.002, mat=grille_mat, col=col)
    # Subtle horizontal slat grille detail across cabinet + 4 recessed speaker baffles with dust caps!
    for gz in range(9):
        sz = FH + 0.026 + gz * 0.023
        sc.add_beveled_box(f"CabGrilleRib_{gz}", (CW - 0.030, 0.0018, 0.0028), (0.0, FY - 0.0012, sz), bevel=0.0, mat=recess_mat, col=col)
    cone_mat = sc.make_pbr_mat("AC_Cone", (0.022, 0.022, 0.025), 0.0, 0.88, specular=0.14)
    surr_mat = sc.make_pbr_mat("AC_Surr", (0.012, 0.012, 0.015), 0.0, 0.72, specular=0.22)
    cap_mat = sc.make_pbr_mat("AC_DustCap", (0.016, 0.016, 0.020), 0.0, 0.56, specular=0.28)
    for sx in (-1.0, 1.0):
        for sz in (-1.0, 1.0):
            cx, cz = sx * 0.072, FH + CH * 0.5 + sz * 0.052
            sc.add_cylinder(f"SpkRing_{int(sx)}_{int(sz)}", 0.048, 0.003, (cx, FY - 0.0002, cz),
                            rot=(math.pi * 0.5, 0.0, 0.0), segments=40, bevel=0.001, mat=surr_mat, col=col)
            sc.add_cylinder(f"SpkCone_{int(sx)}_{int(sz)}", 0.040, 0.002, (cx, FY - 0.0006, cz),
                            rot=(math.pi * 0.5, 0.0, 0.0), segments=36, mat=cone_mat, col=col)
            sc.add_cylinder(f"SpkCap_{int(sx)}_{int(sz)}", 0.015, 0.004, (cx, FY - 0.0014, cz),
                            rot=(math.pi * 0.5, 0.0, 0.0), segments=28, bevel=0.0015, mat=cap_mat, col=col)
    # Piping trim around grille perimeter
    for sy_off, sx_off, sz_w, sz_h in (
        (FY - 0.002, 0.0, CW - 0.022, 0.0045),
        (FY - 0.002, 0.0, CW - 0.022, 0.0045),
    ):
        pass
    sc.add_beveled_box("PipingT", (CW - 0.022, 0.004, 0.004), (0.0, FY - 0.001, FH + CH - 0.014), bevel=0.0008, mat=piping_mat, col=col)
    sc.add_beveled_box("PipingB", (CW - 0.022, 0.004, 0.004), (0.0, FY - 0.001, FH + 0.014), bevel=0.0008, mat=piping_mat, col=col)
    sc.add_beveled_box("PipingL", (0.004, 0.004, CH - 0.024), (-CW * 0.5 + 0.012, FY - 0.001, FH + CH * 0.5), bevel=0.0008, mat=piping_mat, col=col)
    sc.add_beveled_box("PipingR", (0.004, 0.004, CH - 0.024), (CW * 0.5 - 0.012, FY - 0.001, FH + CH * 0.5), bevel=0.0008, mat=piping_mat, col=col)
    # Brass cabinet emblem centered
    sc.add_uv_plane("CabBadge", 0.072, 0.026, (0.0, FY - 0.0032, FH + CH * 0.5 + 0.012),
                    rot=(math.pi * 0.5, 0.0, 0.0), mat=badge_mat, col=col)
    # 8 protective metal corner caps on cabinet
    for sx in (-1.0, 1.0):
        for sy in (-1.0, 1.0):
            for sz in (FH + 0.012, FH + CH - 0.012):
                sc.add_beveled_box(f"CabCorner_{int(sx)}_{int(sy)}_{sz:.2f}", (0.024, 0.024, 0.024),
                                   (sx * (CW * 0.5 - 0.008), sy * (CD * 0.5 - 0.008), sz), bevel=0.004, mat=sh["black_metal"], col=col)

    # 50W Tube Amp Head sitting cleanly atop cabinet
    HZ = FH + CH + HH * 0.5
    sc.add_beveled_box("HeadShell", (HW, HD, HH), (0.0, 0.0, HZ), bevel=0.005, segments=3, mat=tolex_mat, col=col)
    hfy = -HD * 0.5
    sc.add_beveled_box("HeadValance", (HW - 0.026, 0.008, 0.044), (0.0, hfy + 0.002, HZ + 0.026),
                       bevel=0.0015, mat=grille_mat, col=col)
    sc.add_beveled_box("HeadPiping", (HW - 0.024, 0.004, 0.0035), (0.0, hfy - 0.0015, HZ + 0.004), bevel=0.0008, mat=piping_mat, col=col)
    # Engraved brass control panel w/ 6 sculpted chicken-head knobs, toggles & ruby jewel
    sc.add_uv_plane("HeadFace", HW - 0.026, 0.052, (0.0, hfy - 0.0012, HZ - 0.022),
                    rot=(math.pi * 0.5, 0.0, 0.0), mat=face_mat, col=col)
    for ki in range(6):
        kx = -0.068 + ki * 0.027
        sc.add_cylinder(f"ChkBase_{ki}", 0.0085, 0.006, (kx, hfy - 0.0035, HZ - 0.023), rot=(math.pi * 0.5, 0.0, 0.0), segments=24, mat=sh["bakelite_black"], col=col)
        sc.add_beveled_box(f"ChkPtr_{ki}", (0.0055, 0.011, 0.018), (kx, hfy - 0.008, HZ - 0.022),
                           rot=(0.0, -0.5 + ki * 0.22, 0.0), bevel=0.0015, mat=sh["bakelite_black"], col=col)
    sc.add_cylinder("HeadJewel", 0.0055, 0.008, (-0.114, hfy - 0.004, HZ - 0.023), rot=(math.pi * 0.5, 0.0, 0.0), segments=10, bevel=0.002, mat=ruby_mat, col=col)
    for ti, tx in enumerate((0.104, 0.122)):
        sc.add_cylinder(f"HeadTog_{ti}", 0.0018, 0.014, (tx, hfy - 0.008, HZ - 0.020), rot=(math.pi * 0.5 - 0.3, 0.0, 0.0), segments=12, mat=sh["chrome"], col=col)
    sc.add_vent_louvers("HeadVent", 7, 0.140, 0.004, 0.010,
                        location=(0.0, 0.004, FH + CH + HH + 0.0002), axis="top_x", mat=recess_mat, col=col)
    # Top leather/rubber strap handle
    sc.add_beveled_box("HeadHandle", (0.110, 0.020, 0.010), (0.0, 0.0, FH + CH + HH + 0.012), bevel=0.003, mat=sh["rubber"], col=col)
    for sx in (-1.0, 1.0):
        sc.add_beveled_box(f"HandleCap_{int(sx)}", (0.020, 0.026, 0.014), (sx * 0.062, 0.0, FH + CH + HH + 0.007), bevel=0.002, mat=sh["chrome"], col=col)

    rig = _finish_studio(scene, (0.0, 0.0, 0.175), (0.44, -1.24, 0.425), 50.0, 1.10,
                         0.24 if theme in ("darkMetal", "charcoal") else (0.00 if theme == "whiteMonster" else 0.08),
                         True, 72)
    return scene, rig


BUILDERS = [
    ("preamp", "preamp_master.blend", build_preamp),
    ("dibox", "dibox_master.blend", build_dibox),
    ("xfmr", "xfmr_master.blend", build_transformer),
    ("transistor", "transistor_master.blend", build_transistor),
    ("ampcab", "ampcab_master.blend", build_ampcab),
]


def run_preview():
    PREVIEW_DIR.mkdir(parents=True, exist_ok=True)
    for name, blend_fn, builder in BUILDERS:
        for theme in ("darkMetal", "ivory"):
            scene, rig = builder(theme)
            scene.render.film_transparent = False
            scene.render.image_settings.color_mode = "RGB"
            rig["ground"].is_shadow_catcher = False
            bgc = (0.05, 0.055, 0.068, 1.0) if theme == "darkMetal" else (0.86, 0.84, 0.79, 1.0)
            for n in rig["ground"].data.materials[0].node_tree.nodes:
                if n.type == "BSDF_PRINCIPLED":
                    n.inputs["Base Color"].default_value = bgc
            if theme == "darkMetal":
                bpy.ops.file.pack_all()
                bpy.ops.wm.save_as_mainfile(filepath=str(SCRIPT_DIR / blend_fn))
            out_p = PREVIEW_DIR / f"extra_{name}_{theme}.png"
            sc.render_to(scene, out_p)
            print(f"Saved {out_p.name}")


def run_full():
    TMP_DIR.mkdir(parents=True, exist_ok=True)
    for name, blend_fn, builder in BUILDERS:
        for i, theme in enumerate(sc.THEMES):
            scene, _ = builder(theme)
            if theme == "darkMetal":
                bpy.ops.file.pack_all()
                bpy.ops.wm.save_as_mainfile(filepath=str(SCRIPT_DIR / blend_fn))
            out_p = TMP_DIR / f"{name}_{i}_{theme}.png"
            sc.render_to(scene, out_p)
            print(f"  [{name}] {out_p.name}")


if __name__ == "__main__":
    mode = sys.argv[sys.argv.index("--") + 1] if "--" in sys.argv else "preview"
    if mode in ("full", "--batch", "batch"):
        run_full()
    else:
        run_preview()
