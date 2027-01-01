"""100% Original CC0-1.0 Blender 5.3.1 builder & Cycles OptiX renderer for
MiBoX Class-A 18W 5-tube stereo amplifier (`valves_master.blend`).

Key upgrades:
  - 4 stepped brass/rubber feet at exact z = 0.000, thick beveled cabinet
    cheeks w/ chamfered brass corner inlays, recessed satin top deck w/ machined
    cooling louver grilles & 18 button-head stainless hex bolts
  - 3 laminated/finned potted transformers (bolted bottom flange + 4 brass
    bolts + grooved silicon-steel core stack + crinkle-black chamfered end-bells
    + side cooling fins + engraved brass serial nameplate on center transformer)
  - 2 clamped crimped HV capacitor cans (bolt-clamped base strap bands, rolled
    top rims, stamped pressure-relief cross vents, recessed royal-blue collars)
  - 2 stepped choke cans + 2 brass bias test jacks, stepped brass VU bezels,
    24-flute brass/black volume knobs & upgraded multi-part vacuum tubes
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
TMP_DIR = SCRIPT_DIR / "_tmp_valves"
PREVIEW_DIR = Path(r"C:\Users\miska\.gemini\antigravity\brain\c697266f-fdb6-41f2-8ba9-33dec8a484f4\scratch\cycles_previews")
MASTER_BLEND = SCRIPT_DIR / "valves_master.blend"

TILE_W, TILE_H = 560, 320
GLOW_W, GLOW_H = 280, 160

VALVE_NAMES = (
    "12AX7", "ECC82", "EL34", "6L6", "300B", "KT88",
    "EF86", "6SJ7", "12BY7", "6AU6",
    "12AT7", "12AU7", "6SN7", "2A3",
)

CW, CD, FOOT_H, BODY_H = 0.382, 0.348, 0.018, 0.072
TOP_Z = FOOT_H + BODY_H  # 0.090 m
FRONT_Y = -CD * 0.5  # -0.174

# 5 authentic sockets matching boutique Class-A stereo topology
SOCKETS = {
    "L":  (-0.112, -0.098),
    "R":  (0.112,  -0.098),
    "M":  (0.0,    -0.068),
    "PL": (-0.050, -0.104),
    "PR": (0.050,  -0.104),
}

# Bold hero camera framing with clean >= 22 px unclipped margins on all 4 sides
CAM_POS = (0.31, -0.94, 0.425)
CAM_TARGET = (0.0, -0.016, 0.088)
CAM_LENS = 52.0


def build_potted_transformer(
    name: str,
    width: float,
    depth: float,
    height: float,
    cx: float,
    cy: float,
    base_z: float,
    bell_mat: bpy.types.Material,
    core_mat: bpy.types.Material,
    bolt_mat: bpy.types.Material,
    col: bpy.types.Collection,
    badge_mat: bpy.types.Material | None = None,
) -> None:
    """Multi-part audiophile transformer: bolted bottom mounting flange, 4 brass
    bolts, grooved silicon-steel lamination core stack, chamfered top & bottom
    end-bells, side cooling fins, and optional front engraved brass nameplate."""
    # Bottom mounting flange + 4 corner brass hex bolts (sleek +8mm lip so zero overlap!)
    sc.add_beveled_box(f"{name}_Flange", (width + 0.008, depth + 0.008, 0.0045),
                       (cx, cy, base_z + 0.0022), bevel=0.001, mat=bell_mat, col=col)
    for sx in (-1.0, 1.0):
        for sy in (-1.0, 1.0):
            sc.add_hex_screw(
                f"{name}_Bolt_{int(sx)}_{int(sy)}",
                (cx + sx * (width * 0.5 + 0.0018), cy + sy * (depth * 0.5 + 0.0018), base_z + 0.0045),
                radius=0.0022, height=0.0018, mat=bolt_mat, col=col,
            )

    # Lower bell cap
    bell_h = height * 0.22
    sc.add_beveled_box(f"{name}_BellBot", (width, depth, bell_h),
                       (cx, cy, base_z + 0.004 + bell_h * 0.5), bevel=0.0014, segments=2, mat=bell_mat, col=col)

    # Grooved silicon-steel lamination core stack (5 subtle horizontal ribs!)
    core_h = height * 0.44
    core_z0 = base_z + 0.004 + bell_h
    sc.add_beveled_box(f"{name}_Core", (width - 0.006, depth - 0.006, core_h),
                       (cx, cy, core_z0 + core_h * 0.5), bevel=0.0008, segments=2, mat=core_mat, col=col)
    n_fins = 5
    for fi in range(n_fins):
        fz = core_z0 + (fi + 0.5) * core_h / n_fins
        sc.add_beveled_box(f"{name}_Fin_{fi}", (width - 0.001, depth - 0.001, core_h * 0.09),
                           (cx, cy, fz), bevel=0.0008, mat=core_mat, col=col)

    # Upper chamfered crinkle-black / brushed top end-bell
    top_h = height * 0.34
    top_z0 = core_z0 + core_h
    sc.add_beveled_box(f"{name}_BellTop", (width, depth, top_h),
                       (cx, cy, top_z0 + top_h * 0.5), bevel=0.0016, segments=2, mat=bell_mat, col=col)
    # Recessed top cover plate with 4 corner screws
    sc.add_beveled_box(f"{name}_TopCap", (width - 0.012, depth - 0.012, 0.003),
                       (cx, cy, top_z0 + top_h + 0.001), bevel=0.001, mat=core_mat, col=col)
    for sx in (-1.0, 1.0):
        for sy in (-1.0, 1.0):
            sc.add_hex_screw(
                f"{name}_TopBolt_{int(sx)}_{int(sy)}",
                (cx + sx * (width * 0.36), cy + sy * (depth * 0.36), top_z0 + top_h + 0.0024),
                radius=0.0018, height=0.0014, mat=bolt_mat, col=col,
            )

    # Optional engraved brass serial nameplate seated flush on front face of top end-bell
    if badge_mat is not None:
        sc.add_uv_plane(
            f"{name}_Badge", width * 0.72, width * 0.27,
            (cx, cy - depth * 0.5 - 0.00018, top_z0 + top_h * 0.48),
            rot=(math.pi * 0.5, 0.0, 0.0), mat=badge_mat, col=col,
        )


def build_clamped_cap_can(
    name: str,
    radius: float,
    height: float,
    cx: float,
    cy: float,
    base_z: float,
    can_mat: bpy.types.Material,
    clamp_mat: bpy.types.Material,
    halo_mat: bpy.types.Material,
    bolt_mat: bpy.types.Material,
    col: bpy.types.Collection,
) -> None:
    """Crimped electrolytic HV capacitor can w/ royal-blue under-glow collar,
    bolt-clamped mounting strap band, rolled top rim & pressure-relief cross."""
    sc.add_cylinder(f"{name}_Halo", radius + 0.003, 0.0025, (cx, cy, base_z + 0.0005), segments=48, mat=halo_mat, col=col)
    # Clamp strap band + ear tab w/ hex bolt
    sc.add_cylinder(f"{name}_Clamp", radius + 0.0022, 0.012, (cx, cy, base_z + 0.014), segments=48, bevel=0.0008, mat=clamp_mat, col=col)
    sc.add_beveled_box(f"{name}_ClampEar", (0.012, 0.012, 0.012), (cx, cy - radius - 0.004, base_z + 0.014),
                       bevel=0.001, mat=clamp_mat, col=col)
    sc.add_hex_screw(f"{name}_ClampBolt", (cx, cy - radius - 0.009, base_z + 0.014),
                     radius=0.002, height=0.002, rot=(math.pi * 0.5, 0.0, 0.0), mat=bolt_mat, col=col)

    # Main can + stepped rolled top rim bead
    sc.add_cylinder(f"{name}_Body", radius, height - 0.006, (cx, cy, base_z + (height - 0.006) * 0.5),
                    segments=56, bevel=0.0015, mat=can_mat, col=col)
    sc.add_cylinder(f"{name}_Rim", radius + 0.0012, 0.006, (cx, cy, base_z + height - 0.003),
                    segments=56, bevel=0.0016, mat=can_mat, col=col)
    # Recessed top disc + stamped pressure-relief cross vents
    sc.add_cylinder(f"{name}_Top", radius - 0.003, 0.002, (cx, cy, base_z + height - 0.0015),
                    segments=48, mat=clamp_mat, col=col)
    for ang in (0.0, math.pi * 0.5):
        sc.add_beveled_box(f"{name}_Vent_{ang:.1f}", (radius * 1.15, 0.0015, 0.0015),
                           (cx, cy, base_z + height - 0.0005), rot=(0.0, 0.0, ang), bevel=0.0, mat=can_mat, col=col)


def build_chassis(theme: str):
    sc.clear_scene()
    scene = bpy.context.scene
    tm = sc.make_theme_materials(theme)
    sh = sc.make_shared_mats()
    is_light = theme in ("ivory", "whiteMonster")

    chassis_col = sc.create_collection("AmpChassis")
    tubes_col = sc.create_collection("AmpTubes")

    if theme == "user":
        cheek_mat = sc.make_walnut_mat("Amp_Walnut", 1.05)
    elif theme == "darkMetal":
        cheek_mat = tm["trim"]
    elif theme == "ivory":
        cheek_mat = sc.make_pbr_mat("Amp_Ivory", (0.80, 0.72, 0.58), 0.0, 0.28, coat_weight=0.35, ao_strength=0.42)
    elif theme == "whiteMonster":
        cheek_mat = sc.make_pbr_mat("Amp_White", (0.87, 0.89, 0.92), 0.0, 0.22, coat_weight=0.45, ao_strength=0.38)
    elif theme == "metal":
        cheek_mat = sc.make_pbr_mat("Amp_Metal", (0.68, 0.70, 0.74), 0.94, 0.26, anisotropic=0.72, brush_axis=(1, 14, 1), ao_strength=0.42)
    else:
        cheek_mat = sc.make_pbr_mat("Amp_Charcoal", (0.14, 0.145, 0.165), 0.52, 0.32, ao_strength=0.46)

    deck_mat = sc.make_pbr_mat(
        "Amp_MirrorDeck",
        (0.82, 0.84, 0.88) if theme not in ("darkMetal", "charcoal") else (0.50, 0.52, 0.58),
        1.0, 0.12, anisotropic=0.32, bump_scale=460, bump_strength=0.015, ao_strength=0.48,
    )
    bell_mat = sc.make_pbr_mat(
        "Amp_CrinkleBell",
        (0.055, 0.058, 0.068) if theme in ("darkMetal", "charcoal", "user") else (0.14, 0.145, 0.165),
        0.76, 0.44, bump_scale=680, bump_strength=0.075, ao_strength=0.52,
    )
    core_mat = sc.make_pbr_mat(
        "Amp_CoreSteel",
        (0.32, 0.34, 0.38) if theme in ("darkMetal", "charcoal") else (0.56, 0.58, 0.63),
        0.96, 0.28, anisotropic=0.68, bump_scale=420, bump_strength=0.032, ao_strength=0.55,
    )
    can_mat = sc.make_lathe_metal_mat(
        "Amp_CapCan",
        (0.76, 0.78, 0.82) if theme not in ("darkMetal", "charcoal") else (0.36, 0.38, 0.44),
        roughness=0.22, ring_scale=240.0, bump_strength=0.026, ao_strength=0.46,
    )
    recess_mat = sc.make_pbr_mat("Amp_Recess", (0.022, 0.024, 0.030), 0.75, 0.46, ao_strength=0.60)
    if theme in ("ivory", "user"):
        blue_halo = sc.make_pbr_mat("Amp_BlueHalo", (0.88, 0.36, 0.05), emission_color=(1.0, 0.42, 0.06), emission_strength=1.05)
    else:
        blue_halo = sc.make_pbr_mat("Amp_BlueHalo", (0.05, 0.22, 1.0), emission_color=(0.06, 0.26, 1.0), emission_strength=1.25)
    ruby_mat = sc.make_pbr_mat("Amp_Ruby", (0.38, 0.004, 0.004), 0.0, 0.06, coat_weight=1.0,
                               emission_color=(0.78, 0.004, 0.003), emission_strength=0.95)
    face_tex = TEX_DIR / ("amp_front_light.png" if is_light else "amp_front_dark.png")
    face_mat = sc.make_image_mat("Amp_Faceplate", face_tex,
                                 metallic=0.38 if not is_light else 0.0,
                                 roughness=0.36 if not is_light else 0.72,
                                 specular=0.14 if is_light else None)
    vu_mat = sc.make_image_mat("Amp_VUDial", TEX_DIR / "amp_vu_dial.png", roughness=0.36, emission_strength=0.32)
    badge_mat = sc.make_image_mat("Amp_Badge", TEX_DIR / "amp_badge.png", metallic=0.88, roughness=0.26, engraved_bump=0.18)
    vu_glass = sc.make_arch_glass("Amp_VUGlass", roughness=0.02, max_refl=0.16)
    red_ins = sc.make_pbr_mat("Amp_RedIns", (0.76, 0.10, 0.08), 0.0, 0.28, coat_weight=0.3)

    # 1. Thick beveled cabinet cheeks w/ chamfered brass corner inlays + 4 stepped feet at z = 0.000
    th = 0.020
    cheek_l = sc.add_beveled_box("CheekL", (th, CD, BODY_H), (-CW * 0.5 + th * 0.5, 0.0, FOOT_H + BODY_H * 0.5), bevel=0.0009, segments=2, mat=cheek_mat, col=chassis_col)
    cheek_r = sc.add_beveled_box("CheekR", (th, CD, BODY_H), (CW * 0.5 - th * 0.5, 0.0, FOOT_H + BODY_H * 0.5), bevel=0.0009, segments=2, mat=cheek_mat, col=chassis_col)
    cheek_b = sc.add_beveled_box("CheekB", (CW, th, BODY_H), (0.0, CD * 0.5 - th * 0.5, FOOT_H + BODY_H * 0.5), bevel=0.0009, segments=2, mat=cheek_mat, col=chassis_col)
    sc.add_beveled_box("CheekF", (CW, th, BODY_H), (0.0, FRONT_Y + th * 0.5, FOOT_H + BODY_H * 0.5), bevel=0.0009, segments=2, mat=cheek_mat, col=chassis_col)
    top_deck = sc.add_beveled_box("TopDeck", (CW - th * 1.85, CD - th * 1.85, 0.008), (0.0, 0.0, TOP_Z - 0.005), bevel=0.0006, segments=2, mat=deck_mat, col=chassis_col)
    under_box = sc.add_beveled_box("UnderBox", (CW - th * 1.85, CD - th * 1.85, BODY_H - 0.010), (0.0, 0.0, FOOT_H + (BODY_H - 0.010) * 0.5), bevel=0.0009, segments=2, mat=sh["black_metal"], col=chassis_col)

    # Exterior chamfered brass corner inlay strips cleanly seated outside front corners (zero cheek clipping!)
    for sx in (-1.0, 1.0):
        sc.add_beveled_box(f"BrassCorner_{int(sx)}", (0.0024, 0.0024, BODY_H - 0.008),
                           (sx * (CW * 0.5 + 0.0007), FRONT_Y - 0.0007, FOOT_H + BODY_H * 0.5),
                           bevel=0.0004, segments=2, mat=sh["brass"], col=chassis_col)
        # REAL milled recessed cooling vent channels in both side cheeks
        sc.cut_recessed_side_vents(
            cheek_l if sx < 0 else cheek_r, sx, CW * 0.5, 0.02, FOOT_H + BODY_H * 0.5,
            count=4, slot_len=0.118, slot_h=0.0044, spacing=0.0102, depth=0.0038, col=chassis_col,
        )

    # 4 stepped brass + rubber isolation feet grounded cleanly at z = 0.000!
    for sx in (-1.0, 1.0):
        for sy in (-1.0, 1.0):
            fx, fy = sx * (CW * 0.5 - 0.044), sy * (CD * 0.5 - 0.044)
            sc.add_knurled_cylinder(f"FootRub_{int(sx)}_{int(sy)}", 0.019, FOOT_H * 0.45, ribs=28, rib_depth=0.00045,
                                    location=(fx, fy, FOOT_H * 0.225), bevel=0.0004, mat=sh["rubber"], col=chassis_col)
            sc.add_cylinder(f"BrassFoot_{int(sx)}_{int(sy)}", 0.021, FOOT_H * 0.58,
                            (fx, fy, FOOT_H * 0.71), segments=64, bevel=0.0016, mat=sh["brass"], col=chassis_col)

    # REAL cut-through top deck cooling louver bays cleanly BETWEEN Choke, Center Xfmr & Sockets!
    for sx in (-1.0, 1.0):
        vx, vy = sx * 0.048, -0.064
        vcut = sc.add_beveled_box(f"_DeckVentCut_{int(sx)}", (0.030, 0.034, 0.012), (vx, vy, TOP_Z - 0.004), bevel=0.0, col=chassis_col)
        sc.apply_boolean_cut(top_deck, vcut, operation="DIFFERENCE", remove_cutter=False)
        sc.apply_boolean_cut(under_box, vcut, operation="DIFFERENCE", remove_cutter=True)
        sc.add_beveled_box(f"DeckVentFloor_{int(sx)}", (0.034, 0.038, 0.002), (vx, vy, TOP_Z - 0.011), bevel=0.0, mat=recess_mat, col=chassis_col)
        for li in range(5):
            ly = vy - 0.013 + li * 0.0065
            sc.add_beveled_box(f"DeckSlat_{int(sx)}_{li}", (0.030, 0.0026, 0.0014), (vx, ly, TOP_Z - 0.0014),
                               rot=(0.28, 0.0, 0.0), bevel=0.00025, mat=sh["steel"], col=chassis_col)

    # 18 perimeter button-head stainless deck bolts WITH flat washers
    for xi in range(7):
        bx = -0.156 + xi * 0.052
        sc.add_cylinder(f"DeckWashF_{xi}", 0.0038, 0.0007, (bx, FRONT_Y + 0.028, TOP_Z - 0.0012), segments=16, mat=sh["steel"], col=chassis_col)
        sc.add_hex_screw(f"DeckBoltF_{xi}", (bx, FRONT_Y + 0.028, TOP_Z - 0.0007), 0.0024, 0.0018, sh["chrome"], chassis_col)
    for yi in range(5):
        by = -0.112 + yi * 0.056
        sc.add_cylinder(f"DeckWashL_{yi}", 0.0038, 0.0007, (-CW * 0.5 + 0.028, by, TOP_Z - 0.0012), segments=16, mat=sh["steel"], col=chassis_col)
        sc.add_hex_screw(f"DeckBoltL_{yi}", (-CW * 0.5 + 0.028, by, TOP_Z - 0.0007), 0.0024, 0.0018, sh["chrome"], chassis_col)
        sc.add_cylinder(f"DeckWashR_{yi}", 0.0038, 0.0007, (CW * 0.5 - 0.028, by, TOP_Z - 0.0012), segments=16, mat=sh["steel"], col=chassis_col)
        sc.add_hex_screw(f"DeckBoltR_{yi}", (CW * 0.5 - 0.028, by, TOP_Z - 0.0007), 0.0024, 0.0018, sh["chrome"], chassis_col)
    sc.add_cylinder("DeckWashC_L", 0.0038, 0.0007, (-0.068, -0.132, TOP_Z - 0.0012), segments=16, mat=sh["steel"], col=chassis_col)
    sc.add_hex_screw("DeckBoltC_L", (-0.068, -0.132, TOP_Z - 0.0007), 0.0024, 0.0018, sh["chrome"], chassis_col)

    # 2. 3 laminated/finned potted transformers (strictly inside TopDeck & separated!) + 2 HV cans + 2 chokes
    build_potted_transformer("TransCenter", 0.104, 0.094, 0.114, 0.0, 0.010, TOP_Z, bell_mat, core_mat, sh["brass"], chassis_col, badge_mat=badge_mat)
    build_potted_transformer("TransRear", 0.092, 0.074, 0.132, 0.0, 0.108, TOP_Z, bell_mat, core_mat, sh["brass"], chassis_col)
    for sx in (-1.0, 1.0):
        build_potted_transformer(f"TransSide_{int(sx)}", 0.084, 0.082, 0.108, sx * 0.108, 0.104, TOP_Z, bell_mat, core_mat, sh["brass"], chassis_col)
        build_clamped_cap_can(f"CapCan_{int(sx)}", 0.030, 0.098, sx * 0.121, 0.006, TOP_Z, can_mat, bell_mat, blue_halo, sh["chrome"], chassis_col)
        # Stepped choke can (strictly clear of TransCenter bolts, CapCan clamp tab & DeckLouvers!)
        sc.add_cylinder(f"ChokeBase_{int(sx)}", 0.020, 0.006, (sx * 0.088, -0.048, TOP_Z + 0.003), segments=64, bevel=0.0008, mat=bell_mat, col=chassis_col)
        sc.add_cylinder(f"ChokeCan_{int(sx)}", 0.0175, 0.028, (sx * 0.088, -0.048, TOP_Z + 0.018), segments=64, bevel=0.0016, mat=can_mat, col=chassis_col)
        # Brass bias test jack w/ beveled hex nut & colored insulator ring
        sc.add_cylinder(f"BiasNut_{int(sx)}", 0.0055, 0.005, (sx * 0.146, -0.062, TOP_Z + 0.0025), segments=6, bevel=0.00045, mat=sh["brass"], col=chassis_col)
        sc.add_cylinder(f"BiasIns_{int(sx)}", 0.0040, 0.006, (sx * 0.146, -0.062, TOP_Z + 0.005), segments=48, mat=red_ins if sx < 0 else sh["rubber"], col=chassis_col)
        sc.add_cylinder(f"BiasHole_{int(sx)}", 0.0018, 0.0006, (sx * 0.146, -0.062, TOP_Z + 0.0081), segments=32, mat=recess_mat, col=chassis_col)

    # 3. Front brushed-aluminum faceplate w/ 4 vintage slotted brass bolts, stepped VU bezels & 24-flute knobs
    fy = FRONT_Y - 0.002
    sc.add_uv_plane("FrontFaceplate", CW - 0.044, 0.052, (0.0, fy, FOOT_H + BODY_H * 0.5),
                    rot=(math.pi * 0.5, 0.0, 0.0), mat=face_mat, col=chassis_col)
    for si_f, (sx, sz) in enumerate(((-1.0, -1.0), (-1.0, 1.0), (1.0, -1.0), (1.0, 1.0))):
        sc.add_slotted_screw(f"AmpFaceBolt_{int(sx)}_{int(sz)}", (sx * (CW * 0.5 - 0.028), fy - 0.00005, FOOT_H + BODY_H * 0.5 + sz * 0.019),
                             radius=0.0022, height=0.0014, rot=(math.pi * 0.5, 0.0, 0.0),
                             slot_angle=0.32 + si_f * 0.44, mat=sh["brass"], col=chassis_col)
    sc.add_knurled_cylinder("PowerBezel", 0.0118, 0.008, ribs=22, rib_depth=0.00035,
                            location=(-0.146, fy - 0.002, FOOT_H + BODY_H * 0.5),
                            rot=(math.pi * 0.5, 0.0, 0.0), mat=sh["brass"], col=chassis_col)
    bpy.ops.mesh.primitive_uv_sphere_add(segments=32, ring_count=18, radius=0.0076,
                                         location=(-0.146, fy - 0.0048, FOOT_H + BODY_H * 0.5))
    pjw = bpy.context.active_object
    pjw.name = "PowerJewel"
    pjw.scale = (1.0, 0.72, 1.0)
    for p in pjw.data.polygons:
        p.use_smooth = True
    pjw.data.materials.append(ruby_mat)
    sc.link_obj(pjw, chassis_col)
    sc.add_cylinder("ToggleWash", 0.0076, 0.0010, (-0.116, fy - 0.0006, FOOT_H + BODY_H * 0.5),
                    rot=(math.pi * 0.5, 0.0, 0.0), segments=22, mat=sh["steel"], col=chassis_col)
    sc.add_cylinder("ToggleNut", 0.0062, 0.0056, (-0.116, fy - 0.0024, FOOT_H + BODY_H * 0.5),
                    rot=(math.pi * 0.5, 0.0, 0.0), segments=6, bevel=0.0005, mat=sh["brass"], col=chassis_col)
    amp_bat_prof = [
        (0.0016, 0.000), (0.0018, 0.005), (0.0024, 0.012),
        (0.0027, 0.0165), (0.0022, 0.0185), (0.0010, 0.0195),
    ]
    amp_bat = sc.add_turned_lathe("ToggleBat", amp_bat_prof, segments=28,
                                  location=(-0.116, fy - 0.0022, FOOT_H + BODY_H * 0.5), mat=sh["brass"], col=chassis_col, cap_top=True)
    amp_bat.rotation_euler = Euler((math.pi * 0.5 - 0.36, 0.0, 0.0))

    for mx, kx in ((-0.022, 0.036), (0.078, 0.132)):
        vz = FOOT_H + BODY_H * 0.5 - 0.002
        r_vu = 0.0156
        # True HOLLOW lathe optical bezel well (3/4-camera-clear optical depth under domed glass!)
        sc.add_turned_lathe(f"VUBrassOuter_{mx:.2f}", [
            (r_vu + 0.0014, 0.0), (r_vu + 0.0042, 0.0), (r_vu + 0.0042, 0.0046), (r_vu + 0.0035, 0.0052), (r_vu + 0.0014, 0.0052),
        ], segments=64, location=(mx, fy, vz), rot=(math.pi * 0.5, 0.0, 0.0), mat=sh["brass"], col=chassis_col)
        sc.add_turned_lathe(f"VURing_{mx:.2f}", [
            (r_vu + 0.00025, 0.0), (r_vu + 0.0016, 0.0), (r_vu + 0.0016, 0.0054), (r_vu + 0.0011, 0.0058), (r_vu + 0.00025, 0.0058),
        ], segments=64, location=(mx, fy, vz), rot=(math.pi * 0.5, 0.0, 0.0), mat=sh["black_metal"], col=chassis_col)
        bpy.ops.mesh.primitive_cylinder_add(vertices=64, radius=r_vu, depth=0.0005,
                                            location=(mx, fy - 0.0049, vz), rotation=(math.pi * 0.5, 0.0, 0.0))
        vud = bpy.context.active_object
        vud.name = f"VUDialP_{mx:.2f}"
        bm = bmesh.new()
        bm.from_mesh(vud.data)
        uv = bm.loops.layers.uv.verify()
        for f in bm.faces:
            for loop in f.loops:
                loop[uv].uv = (0.5 + loop.vert.co.x / (r_vu * 2.0), 0.5 + loop.vert.co.y / (r_vu * 2.0))
        bm.to_mesh(vud.data)
        bm.free()
        vud.data.materials.append(vu_mat)
        sc.link_obj(vud, chassis_col)
        # Pivot cap sits cleanly at amp_vu_dial.png's arc center (-0.68 * r); JUCE draws live needle!
        piv_z = vz - r_vu * 0.68
        sc.add_cylinder(f"VUPivotOuter_{mx:.2f}", r_vu * 0.16, 0.0009, (mx, fy - 0.00525, piv_z),
                        rot=(math.pi * 0.5, 0.0, 0.0), segments=48, bevel=0.00025, mat=sh["black_metal"], col=chassis_col)
        sc.add_cylinder(f"VUPivotPin_{mx:.2f}", r_vu * 0.06, 0.0011, (mx, fy - 0.00535, piv_z),
                        rot=(math.pi * 0.5, 0.0, 0.0), segments=32, mat=sh["brass"], col=chassis_col)
        sc.add_domed_vu_lens(f"VULens_{mx:.2f}", r_vu + 0.0002, (mx, fy - 0.00585, vz),
                             rot=(math.pi * 0.5, 0.0, 0.0), mat=vu_glass, col=chassis_col)

        # Dual-tone 24-flute brass/black knurled volume knob
        sc.add_cylinder(f"VolSkirt_{kx:.2f}", 0.0150, 0.007, (kx, fy - 0.0025, vz),
                        rot=(math.pi * 0.5, 0.0, 0.0), segments=64, bevel=0.0012, mat=sh["brass"], col=chassis_col)
        sc.add_knurled_cylinder(f"VolBody_{kx:.2f}", 0.0124, 0.022, ribs=24, rib_depth=0.0006,
                                location=(kx, fy - 0.012, vz), rot=(math.pi * 0.5, 0.0, 0.0),
                                bevel=0.0005, mat=sh["brass"], col=chassis_col)
        sc.add_cylinder(f"VolCap_{kx:.2f}", 0.0102, 0.003, (kx, fy - 0.023, vz),
                        rot=(math.pi * 0.5, 0.0, 0.0), segments=64, mat=sh["bakelite_black"], col=chassis_col)
        # Radial brass indicator bar aligned strictly along knob center-to-rim vector (-0.45 rad ≈ 11 o'clock!)
        v_ang = -0.45
        sc.add_beveled_box(f"VolDot_{kx:.2f}", (0.0018, 0.0018, 0.0062),
                           (kx + math.sin(v_ang) * 0.0046, fy - 0.0245, vz + math.cos(v_ang) * 0.0046),
                           rot=(0.0, v_ang, 0.0), bevel=0.0004, mat=sh["brass"], col=chassis_col)

    # 4. Five recessed ceramic/chrome sockets w/ REAL sunken pin holes, hollow brass ferrules & octal keyway bores!
    for tag, (sx, sy) in SOCKETS.items():
        rad = 0.021 if tag in ("L", "R", "M") else 0.0145
        # Hollow glowing blue outer halo ring (never spans across center octal bore!)
        halo_prof = [
            (rad - 0.0010, -0.0008), (rad + 0.0028, -0.0008),
            (rad + 0.0028,  0.0010), (rad - 0.0010,  0.0010), (rad - 0.0010, -0.0008),
        ]
        sc.add_turned_lathe(f"SocketHalo_{tag}", halo_prof, segments=40,
                            location=(sx, sy, TOP_Z), mat=blue_halo, col=chassis_col)
        # Real HOLLOW turned-lathe chrome collar ring (never blocks ceramic socket or pin holes!)
        ring_prof = [
            (rad - 0.0030, -0.0010), (rad + 0.0015, -0.0010),
            (rad + 0.0015,  0.0046), (rad + 0.0009,  0.0052),
            (rad - 0.0024,  0.0052), (rad - 0.0030,  0.0046),
            (rad - 0.0030, -0.0010),
        ]
        sc.add_turned_lathe(f"SocketRing_{tag}", ring_prof, segments=48,
                            location=(sx, sy, TOP_Z), mat=sh["chrome"], col=chassis_col)
        for es in (-1.0, 1.0):
            sc.add_hex_screw(f"SocketBolt_{tag}_{int(es)}", (sx + es * (rad + 0.0042), sy, TOP_Z + 0.0008),
                             radius=0.0016, height=0.0011, mat=sh["chrome"], col=chassis_col)
        sock_core = sc.add_cylinder(f"SocketCore_{tag}", rad - 0.0028, 0.0062, (sx, sy, TOP_Z + 0.0014), segments=40, mat=tm["porcelain"], col=chassis_col)
        n_pins = 8 if tag in ("L", "R", "M") else 9
        # Cut real hollow center octal guide bore on power tube sockets (deep into dark shadowed interior!)
        if tag in ("L", "R", "M"):
            sc.cut_cylindrical_hole([sock_core, top_deck], (sx, sy, TOP_Z - 0.0015), 0.0040, 0.014, segments=28)
            oct_prof = [
                (0.0040, -0.0085), (0.0040, -0.0001), (0.0036, -0.0001), (0.0036, -0.0082), (0.0040, -0.0085),
            ]
            sc.add_turned_lathe(f"OctalBore_{tag}", oct_prof, segments=28,
                                location=(sx, sy, TOP_Z + 0.0045), mat=recess_mat, col=chassis_col)
            sc.add_cylinder(f"OctalBack_{tag}", 0.0044, 0.0012, (sx, sy, TOP_Z - 0.0045),
                            segments=24, mat=recess_mat, col=chassis_col)
        for pi in range(n_pins):
            pa = 2.0 * math.pi * pi / n_pins
            pr = rad * 0.48
            px, py = sx + pr * math.cos(pa), sy + pr * math.sin(pa)
            # REAL 6mm deep pin receptacle bore cut into porcelain & deck, lined with hollow brass ferrule!
            sc.cut_cylindrical_hole([sock_core, top_deck], (px, py, TOP_Z - 0.0005), 0.00135, 0.012, segments=18)
            f_prof = [
                (0.00132, -0.0024), (0.00132, 0.0001), (0.00162, 0.0001), (0.00162, 0.00048),
                (0.00102, 0.00048), (0.00090, 0.00015), (0.00090, -0.0022), (0.00132, -0.0024),
            ]
            sc.add_turned_lathe(f"PinFerrule_{tag}_{pi}", f_prof, segments=20,
                                location=(px, py, TOP_Z + 0.0045), mat=sh["brass"], col=chassis_col)
            # Deep dark cavity backing 6mm below ferrule
            sc.add_cylinder(f"PinBack_{tag}_{pi}", 0.0014, 0.0010, (px, py, TOP_Z - 0.0035),
                            segments=16, mat=recess_mat, col=chassis_col)

    # 5. Rear hi-fi tube amplifier I/O panel: RCA IN L/R + GND + 4x 5-way Speaker Binding Posts + FUSE + IEC C14!
    ry = CD * 0.5 + 0.0006
    rz = FOOT_H + BODY_H * 0.50
    amp_rear = sc.add_beveled_box("AmpRearPlate", (0.278, 0.0035, 0.050), (0.0, ry, rz),
                                  bevel=0.0008, segments=2, mat=sh["black_metal"], col=chassis_col)
    amp_rear_lbl = sc.add_rear_silkscreen("AmpRearSilk", 0.274, 0.047, (0.0, ry + 0.00182, rz), TEX_DIR / "rear_valves.png", chassis_col)
    rear_tgts = [o for o in (amp_rear_lbl, amp_rear, cheek_b, under_box) if o is not None]
    sc.add_hollow_rca_jack("AmpRcaL", (-0.108, ry + 0.0019, rz), "+Y", False, rear_tgts, sh, chassis_col)
    sc.add_hollow_rca_jack("AmpRcaR", (-0.088, ry + 0.0019, rz), "+Y", True,  rear_tgts, sh, chassis_col)
    sc.add_gnd_thumbscrew("AmpGnd", (-0.064, ry + 0.0019, rz), "+Y", sh, chassis_col, scale=0.95)
    for tag, px, is_r in (("SpkLN", -0.032, False), ("SpkLP", -0.010, True), ("SpkRN", 0.016, False), ("SpkRP", 0.038, True)):
        sc.add_binding_post(f"Amp{tag}", (px, ry + 0.0019, rz), "+Y", is_r, sh, chassis_col, scale=0.95)
    sc.add_fuse_holder("AmpFuse", (0.068, ry + 0.0019, rz), "+Y", sh, chassis_col, scale=0.95)
    sc.add_hollow_iec_c14((0.106, ry + 0.0019, rz), "+Y", rear_tgts, sh, chassis_col, name_pfx="AmpIEC")
    for sx in (-1.0, 1.0):
        for sz in (-1.0, 1.0):
            sc.add_hex_screw(f"AmpRearScr_{int(sx)}_{int(sz)}", (sx * 0.131, ry + 0.0019, rz + sz * 0.018),
                             radius=0.0018, height=0.0013, rot=(-math.pi * 0.5, 0.0, 0.0), mat=sh["chrome"], col=chassis_col)

    return scene, chassis_col, tubes_col


def _make_tube_glass_with_getter(
    name: str,
    z_flash_start: float,
    z_flash_full: float,
    roughness: float = 0.014,
    max_refl: float = 0.84,
    heat_tint: bool = False,
) -> bpy.types.Material:
    """Physically refractive thick borosilicate vacuum-tube glass (Principled BSDF,
    Transmission=1.0, IOR=1.51) with subtle studio smudge/heat patina roughness
    breakup, hand-blown micro-waviness bump, barium getter mirror flashing on the
    upper dome, and LightPath shadow bypass."""
    mat = bpy.data.materials.get(name) or bpy.data.materials.new(name)
    mat.use_nodes = True
    nt = mat.node_tree
    nt.nodes.clear()
    out = nt.nodes.new("ShaderNodeOutputMaterial")

    # 1. Physically refractive borosilicate glass wall (Transmission=1.0, IOR=1.51!)
    glass_bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
    lw = nt.nodes.new("ShaderNodeLayerWeight")
    lw.inputs["Blend"].default_value = 0.25
    tint_mix = nt.nodes.new("ShaderNodeMix")
    tint_mix.data_type = "RGBA"
    # Power tubes get subtle vintage straw-amber thermal tinting from years of anode heat!
    tint_mix.inputs["A"].default_value = (0.985, 0.962, 0.920, 1.0) if heat_tint else (0.965, 0.990, 0.996, 1.0)
    tint_mix.inputs["B"].default_value = (0.86, 0.84, 0.78, 1.0) if heat_tint else (0.82, 0.91, 0.93, 1.0)
    nt.links.new(lw.outputs["Facing"], tint_mix.inputs["Factor"])
    nt.links.new(tint_mix.outputs["Result"], glass_bsdf.inputs["Base Color"])
    sc.set_bsdf_input(glass_bsdf, "Metallic", 0.0)
    sc.set_bsdf_input(glass_bsdf, "IOR", 1.51)
    sc.set_bsdf_input(glass_bsdf, "Transmission Weight", 1.0)
    sc.set_bsdf_input(glass_bsdf, "Coat Weight", 0.14)
    sc.set_bsdf_input(glass_bsdf, "Coat Roughness", 0.015)

    tc = nt.nodes.new("ShaderNodeTexCoord")
    imp_noise = nt.nodes.new("ShaderNodeTexNoise")
    imp_noise.inputs["Scale"].default_value = 28.0
    imp_noise.inputs["Detail"].default_value = 8.0
    imp_noise.inputs["Roughness"].default_value = 0.58
    nt.links.new(tc.outputs["Object"], imp_noise.inputs["Vector"])

    r_src = imp_noise.outputs["Fac"]
    m_rgh = sc._load_pbr_img("metal_rough.jpg", "Non-Color")
    if m_rgh is not None:
        mp_g = nt.nodes.new("ShaderNodeMapping")
        mp_g.inputs["Scale"].default_value = (5.5, 5.5, 5.5)
        nt.links.new(tc.outputs["Object"], mp_g.inputs["Vector"])
        t_gr = nt.nodes.new("ShaderNodeTexImage")
        t_gr.image = m_rgh
        t_gr.projection = "BOX"
        t_gr.projection_blend = 0.25
        nt.links.new(mp_g.outputs["Vector"], t_gr.inputs["Vector"])
        norm_gr = nt.nodes.new("ShaderNodeMapRange")
        norm_gr.inputs["From Min"].default_value = 0.56
        norm_gr.inputs["From Max"].default_value = 0.90
        norm_gr.inputs["To Min"].default_value = 0.0
        norm_gr.inputs["To Max"].default_value = 1.0
        nt.links.new(t_gr.outputs["Color"], norm_gr.inputs["Value"])
        mix_gr = nt.nodes.new("ShaderNodeMix")
        mix_gr.data_type = "FLOAT"
        mix_gr.inputs["Factor"].default_value = 0.45
        nt.links.new(imp_noise.outputs["Fac"], mix_gr.inputs["A"])
        nt.links.new(norm_gr.outputs["Result"], mix_gr.inputs["B"])
        r_src = mix_gr.outputs["Result"]

    r_ramp = nt.nodes.new("ShaderNodeValToRGB")
    r_ramp.color_ramp.elements[0].position = 0.48
    r_ramp.color_ramp.elements[0].color = (max(0.010, float(roughness)),) * 3 + (1.0,)
    r_ramp.color_ramp.elements[1].position = 0.82
    r_ramp.color_ramp.elements[1].color = (0.085, 0.085, 0.085, 1.0)
    nt.links.new(r_src, r_ramp.inputs["Fac"])
    nt.links.new(r_ramp.outputs["Color"], glass_bsdf.inputs["Roughness"])

    g_bmp = nt.nodes.new("ShaderNodeBump")
    g_bmp.inputs["Strength"].default_value = 0.016
    g_bmp.inputs["Distance"].default_value = 0.0005
    nt.links.new(imp_noise.outputs["Fac"], g_bmp.inputs["Height"])
    nt.links.new(g_bmp.outputs["Normal"], glass_bsdf.inputs["Normal"])

    # 2. Vaporized barium getter silver mirror flashing on the upper dome
    sep = nt.nodes.new("ShaderNodeSeparateXYZ")
    nt.links.new(tc.outputs["Object"], sep.inputs["Vector"])

    noise = nt.nodes.new("ShaderNodeTexNoise")
    noise.inputs["Scale"].default_value = 42.0
    noise.inputs["Detail"].default_value = 4.0
    nt.links.new(tc.outputs["Object"], noise.inputs["Vector"])

    n_map = nt.nodes.new("ShaderNodeMapRange")
    n_map.inputs["From Min"].default_value = 0.0
    n_map.inputs["From Max"].default_value = 1.0
    n_map.inputs["To Min"].default_value = -0.0045
    n_map.inputs["To Max"].default_value = 0.0045
    nt.links.new(noise.outputs["Fac"], n_map.inputs["Value"])

    z_add = nt.nodes.new("ShaderNodeMath")
    z_add.operation = "ADD"
    nt.links.new(sep.outputs["Z"], z_add.inputs[0])
    nt.links.new(n_map.outputs["Result"], z_add.inputs[1])

    g_fac = nt.nodes.new("ShaderNodeMapRange")
    g_fac.clamp = True
    g_fac.inputs["From Min"].default_value = float(z_flash_start)
    g_fac.inputs["From Max"].default_value = float(z_flash_full)
    g_fac.inputs["To Min"].default_value = 0.0
    g_fac.inputs["To Max"].default_value = 0.97
    nt.links.new(z_add.outputs["Value"], g_fac.inputs["Value"])

    # Authentic smoky-brown lower barium halo transitioning into liquid-mercury mirror chrome at dome crown!
    g_col = nt.nodes.new("ShaderNodeMix")
    g_col.data_type = "RGBA"
    g_col.inputs["A"].default_value = (0.12, 0.09, 0.07, 1.0)
    g_col.inputs["B"].default_value = (0.88, 0.90, 0.92, 1.0)
    nt.links.new(g_fac.outputs["Result"], g_col.inputs["Factor"])

    getter_bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
    getter_bsdf.inputs["Metallic"].default_value = 1.0
    getter_bsdf.inputs["Roughness"].default_value = 0.045
    nt.links.new(g_col.outputs["Result"], getter_bsdf.inputs["Base Color"])

    mix_vis = nt.nodes.new("ShaderNodeMixShader")
    nt.links.new(g_fac.outputs["Result"], mix_vis.inputs["Fac"])
    nt.links.new(glass_bsdf.outputs["BSDF"], mix_vis.inputs[1])
    nt.links.new(getter_bsdf.outputs["BSDF"], mix_vis.inputs[2])

    # 3. Clean transparent shadow rays (zero dark caustic blackouts on anodes & glowing filaments!)
    lp = nt.nodes.new("ShaderNodeLightPath")
    trans_clear = nt.nodes.new("ShaderNodeBsdfTransparent")
    trans_clear.inputs["Color"].default_value = (0.97, 0.985, 0.995, 1.0)
    mix_sh = nt.nodes.new("ShaderNodeMixShader")
    nt.links.new(lp.outputs["Is Shadow Ray"], mix_sh.inputs["Fac"])
    nt.links.new(mix_vis.outputs["Shader"], mix_sh.inputs[1])
    nt.links.new(trans_clear.outputs["BSDF"], mix_sh.inputs[2])
    nt.links.new(mix_sh.outputs["Shader"], out.inputs["Surface"])

    if hasattr(mat, "surface_render_method"):
        mat.surface_render_method = "BLENDED"
    if hasattr(mat, "use_backface_culling"):
        mat.use_backface_culling = False
    return mat


def _add_serrated_mica(
    name: str,
    radius: float,
    thickness: float,
    loc: tuple[float, float, float],
    mat: bpy.types.Material,
    col: bpy.types.Collection,
    teeth: int = 16,
) -> bpy.types.Object:
    """Authentic anti-microphonic star-serrated mica spacer disc."""
    mesh = bpy.data.meshes.new(name)
    bm = bmesh.new()
    n = teeth * 2
    hz = thickness * 0.5
    bot_v, top_v = [], []
    for i in range(n):
        ang = 2.0 * math.pi * i / n
        r = radius * (1.03 if i % 2 == 0 else 0.89)
        bot_v.append(bm.verts.new((r * math.cos(ang), r * math.sin(ang), -hz)))
        top_v.append(bm.verts.new((r * math.cos(ang), r * math.sin(ang), hz)))
    bm.faces.new(list(reversed(bot_v)))
    bm.faces.new(top_v)
    for i in range(n):
        j = (i + 1) % n
        bm.faces.new((bot_v[i], bot_v[j], top_v[j], top_v[i]))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(mesh)
    bm.free()
    obj = bpy.data.objects.new(name, mesh)
    obj.location = Vector(loc)
    obj.data.materials.append(mat)
    sc.link_obj(obj, col)
    return obj


def _add_pinch_stem(
    name: str,
    x: float,
    y: float,
    z_bot: float,
    z_top: float,
    base_r: float,
    mat: bpy.types.Material,
    col: bpy.types.Collection,
) -> bpy.types.Object:
    """Flared translucent glass stem press tapering into a pinched oval blade."""
    mesh = bpy.data.meshes.new(name)
    bm = bmesh.new()
    segs = 32
    rings = [
        (0.00, base_r * 0.62, base_r * 0.62),
        (0.28, base_r * 0.44, base_r * 0.36),
        (0.65, base_r * 0.40, base_r * 0.16),
        (1.00, base_r * 0.38, base_r * 0.11),
    ]
    ring_vs = []
    for t, rx, ry in rings:
        zv = z_bot + (z_top - z_bot) * t
        ring_vs.append([
            bm.verts.new((rx * math.cos(2.0 * math.pi * i / segs),
                          ry * math.sin(2.0 * math.pi * i / segs), zv))
            for i in range(segs)
        ])
    for k in range(len(ring_vs) - 1):
        for i in range(segs):
            j = (i + 1) % segs
            bm.faces.new((ring_vs[k][i], ring_vs[k][j], ring_vs[k + 1][j], ring_vs[k + 1][i]))
    bm.faces.new(list(reversed(ring_vs[0])))
    bm.faces.new(ring_vs[-1])
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(mesh)
    bm.free()
    for p in mesh.polygons:
        p.use_smooth = True
    obj = bpy.data.objects.new(name, mesh)
    obj.location = Vector((x, y, 0.0))
    obj.data.materials.append(mat)
    sc.link_obj(obj, col)
    return obj


def _add_grid_helix(
    name: str,
    x: float,
    y: float,
    z_bot: float,
    z_top: float,
    rx: float,
    ry: float,
    turns: int,
    wire_r: float,
    mat: bpy.types.Material,
    col: bpy.types.Collection,
) -> bpy.types.Object:
    """Continuous wound control-grid spiral coil wrapped around grid side-rods."""
    curve = bpy.data.curves.new(name, "CURVE")
    curve.dimensions = "3D"
    curve.bevel_depth = wire_r
    curve.bevel_resolution = 2
    spline = curve.splines.new("POLY")
    pts_per_turn = 18
    total = turns * pts_per_turn + 1
    spline.points.add(total - 1)
    for idx in range(total):
        t = idx / (total - 1)
        ang = 2.0 * math.pi * turns * t
        spline.points[idx].co = (rx * math.cos(ang), ry * math.sin(ang), z_bot + (z_top - z_bot) * t, 1.0)
    obj = bpy.data.objects.new(name, curve)
    obj.location = Vector((x, y, 0.0))
    obj.data.materials.append(mat)
    sc.link_obj(obj, col)
    return obj


def _add_wire_curve(
    name: str,
    pts: list[tuple[float, float, float]],
    radius: float,
    mat: bpy.types.Material,
    col: bpy.types.Collection,
) -> bpy.types.Object:
    curve = bpy.data.curves.new(name, "CURVE")
    curve.dimensions = "3D"
    curve.bevel_depth = radius
    curve.bevel_resolution = 2
    spline = curve.splines.new("POLY")
    spline.points.add(len(pts) - 1)
    for i, (px, py, pz) in enumerate(pts):
        spline.points[i].co = (px, py, pz, 1.0)
    obj = bpy.data.objects.new(name, curve)
    obj.data.materials.append(mat)
    sc.link_obj(obj, col)
    return obj


def build_single_tube(kind: str, loc: tuple[float, float], col: bpy.types.Collection, tag: str, glow_only: bool = False):
    x, y = loc
    z0 = TOP_Z + 0.002
    sh = sc.make_shared_mats()
    stem_glass_mat = sc.make_arch_glass(f"TubeStemGlass_{kind}", roughness=0.014, tint=(0.86, 0.93, 0.94), max_refl=0.72)
    fil_mat = sc.make_pbr_mat(f"Fil_{kind}", (1.0, 0.28, 0.03), emission_color=(1.0, 0.32, 0.04),
                              emission_strength=9.5 if glow_only else 7.2)
    cath_mat = sc.make_pbr_mat(f"Cath_{kind}", (0.76, 0.72, 0.68), 0.15, 0.52)

    profiles = {
        "12AX7": (0.0110, 0.000, [(0.0115, 0.0), (0.0120, 0.036), (0.0110, 0.046), (0.0052, 0.054), (0.0018, 0.059)], 0.0062, 0.022, 0.0032, 0.016, None, "tube_band_12ax7.png", False),
        "ECC82": (0.0110, 0.000, [(0.0115, 0.0), (0.0120, 0.042), (0.0110, 0.052), (0.0052, 0.060), (0.0018, 0.065)], 0.0064, 0.026, 0.0034, 0.018, None, "tube_band_12ax7.png", False),
        "6SN7":  (0.0168, 0.020, [(0.0156, 0.020), (0.0162, 0.066), (0.0148, 0.075), (0.0070, 0.082), (0.0020, 0.085)], 0.0088, 0.036, 0.0046, 0.026, (0.14, 0.055, 0.025), "tube_band_6sn7.png", False),
        "6L6":   (0.0182, 0.022, [(0.0172, 0.022), (0.0180, 0.082), (0.0162, 0.092), (0.0078, 0.100), (0.0022, 0.103)], 0.0102, 0.048, 0.0055, 0.036, (0.16, 0.065, 0.028), "tube_band_6l6.png", False),
        "EL34":  (0.0170, 0.022, [(0.0162, 0.022), (0.0168, 0.096), (0.0150, 0.106), (0.0068, 0.114), (0.0020, 0.117)], 0.0094, 0.056, 0.0050, 0.044, (0.045, 0.040, 0.036), "tube_band_6l6.png", False),
        "300B":  (0.0195, 0.024, [(0.0190, 0.024), (0.0245, 0.048), (0.0305, 0.082), (0.0295, 0.106), (0.0165, 0.124), (0.0128, 0.136), (0.0070, 0.142), (0.0018, 0.144)], 0.0145, 0.064, 0.0095, 0.054, (0.020, 0.018, 0.016), "tube_band_300b.png", False),
        "KT88":  (0.0215, 0.024, [(0.0205, 0.024), (0.0260, 0.048), (0.0272, 0.094), (0.0225, 0.114), (0.0132, 0.126), (0.0060, 0.131)], 0.0150, 0.060, 0.0085, 0.048, (0.032, 0.030, 0.034), "tube_band_6l6.png", False),
        "2A3":   (0.0188, 0.022, [(0.0185, 0.022), (0.0240, 0.048), (0.0272, 0.078), (0.0262, 0.098), (0.0150, 0.112), (0.0108, 0.120)], 0.0132, 0.054, 0.0080, 0.044, (0.14, 0.055, 0.024), "tube_band_2a3.png", False),
        "EF86":  (0.0155, 0.000, [(0.0155, 0.000), (0.0158, 0.072), (0.0142, 0.078), (0.0060, 0.080)], 0.0, 0.0, 0.0, 0.0, (0.64, 0.66, 0.70), None, True),
        "6SJ7":  (0.0175, 0.000, [(0.0185, 0.000), (0.0185, 0.014), (0.0160, 0.016), (0.0160, 0.070), (0.0140, 0.074), (0.0050, 0.076)], 0.0, 0.0, 0.0, 0.0, (0.045, 0.048, 0.056), None, True),
        "12BY7": (0.0124, 0.000, [(0.0122, 0.0), (0.0128, 0.060), (0.0114, 0.070), (0.0056, 0.076), (0.0018, 0.080)], 0.0074, 0.040, 0.0038, 0.030, None, "tube_band_12ax7.png", False),
        "6AU6":  (0.0098, 0.000, [(0.0098, 0.0), (0.0102, 0.034), (0.0092, 0.042), (0.0044, 0.048), (0.0015, 0.051)], 0.0054, 0.020, 0.0028, 0.014, None, "tube_band_12ax7.png", False),
        "12AT7": (0.0114, 0.000, [(0.0116, 0.0), (0.0122, 0.039), (0.0112, 0.049), (0.0054, 0.056), (0.0018, 0.061)], 0.0066, 0.024, 0.0034, 0.017, None, "tube_band_12ax7.png", False),
        "12AU7": (0.0112, 0.000, [(0.0114, 0.0), (0.0119, 0.044), (0.0108, 0.053), (0.0050, 0.060), (0.0018, 0.064)], 0.0062, 0.025, 0.0033, 0.018, None, "tube_band_12ax7.png", False),
    }
    rbase, hbase, prof, pr, ph, fr, fh, base_rgb, lbl_tex, is_metal = profiles[kind]

    if is_metal:
        if glow_only:
            return
        m_mat = sc.make_lathe_metal_mat(f"Shield_{kind}", base_rgb, roughness=0.24 if kind == "EF86" else 0.30, ring_scale=260.0, bump_strength=0.024, ao_strength=0.45)
        sc.add_turned_lathe(f"MetalEnv_{tag}", prof, segments=64, location=(x, y, z0), mat=m_mat, col=col, cap_top=True)
        sc.add_knurled_cylinder(f"MetalCollar_{tag}", rbase * 1.06, 0.008, ribs=28, rib_depth=0.0004,
                                location=(x, y, z0 + 0.004), mat=sh["chrome"], col=col)
        g_stamp = TEX_DIR / f"tube_glass_{kind.lower()}.png"
        if g_stamp.exists():
            r_sh = 0.01595 if kind == "EF86" else 0.01618
            sc.add_label_band_cylinder(f"ShieldStamp_{tag}", r_sh, 0.024, (x, y, z0 + 0.042),
                                       sc.make_image_mat(f"ShieldStampM_{kind}", g_stamp, roughness=0.38, use_alpha=True), col=col)
        return

    z_int = z0 + hbase + 0.012
    z_bot_mica = z_int + 0.003
    z_top_mica = z_int + ph * 0.96
    cage_h = max(0.006, z_top_mica - z_bot_mica)
    cage_cz = 0.5 * (z_bot_mica + z_top_mica)
    is_dht = kind in ("300B", "KT88", "2A3")

    if is_dht:
        # Authentic thin V/W-shaped directly-heated tungsten filament harp strictly INSIDE the grid helix!
        fil_r = 0.00044 if kind in ("300B", "KT88") else 0.00038
        n_legs = 5
        fil_span = min(fr * 0.56, pr * 0.34)
        xs_f = [x + (fi - (n_legs - 1) * 0.5) * (fil_span / ((n_legs - 1) * 0.5)) for fi in range(n_legs)]
        pts = []
        for fi, fx in enumerate(xs_f):
            z_lo = z_bot_mica + 0.0008
            z_hi = z_top_mica - 0.0008
            pts.append((fx, y - 0.0008, z_lo if fi % 2 == 0 else z_hi))
            pts.append((fx, y - 0.0008, z_hi if fi % 2 == 0 else z_lo))
        _add_wire_curve(f"Filament_{tag}_Harp", pts, fil_r, fil_mat, col)
        # Subtle glow also peeking right above top mica (spring hooks hold real glowing ends)
        for fi in (1, 3):
            if not glow_only:
                _add_wire_curve(f"Hook_{tag}_{fi}", [
                    (xs_f[fi], y - 0.0008, z_top_mica - 0.0005),
                    (xs_f[fi], y - 0.0008, z_top_mica + 0.0032),
                    (xs_f[fi] + 0.0012, y - 0.0002, z_top_mica + 0.0040),
                    (xs_f[fi] + 0.0018, y + 0.0006, z_top_mica + 0.0005),
                ], 0.00026, sh["steel"], col)
    else:
        # Indirectly-heated cathode tubes: glowing folded tungsten heater loops peeking
        # from BOTH top & bottom ends of the ceramic oxide cathode sleeve!
        cath_r = max(0.0014, fr * 0.42)
        if not glow_only:
            sc.add_cylinder(f"Cathode_{tag}", cath_r, cage_h - 0.002, (x, y - 0.0006, cage_cz),
                            segments=16, mat=cath_mat, col=col)
        # Warm glowing heater hairpins visible at bottom & top of cathode sleeve
        for side_z, sign in ((z_bot_mica + 0.0010, -1.0), (z_top_mica - 0.0010, 1.0)):
            h_pts = [
                (x - cath_r * 0.55, y - 0.0006, side_z),
                (x - cath_r * 0.42, y - 0.0006, side_z + sign * 0.0024),
                (x,                 y - 0.0006, side_z + sign * 0.0030),
                (x + cath_r * 0.42, y - 0.0006, side_z + sign * 0.0024),
                (x + cath_r * 0.55, y - 0.0006, side_z),
            ]
            _add_wire_curve(f"HeaterLoop_{tag}_{int(sign)}", h_pts, 0.00042, fil_mat, col)
        # Faint glowing tungsten core strands slightly peeking along the open cathode gap
        for ox in (-cath_r * 0.65, cath_r * 0.65):
            sc.add_cylinder(f"Filament_{tag}_{ox:.4f}", 0.00032, cage_h * 0.88,
                            (x + ox, y - 0.0008, cage_cz), segments=8, mat=fil_mat, col=col)

    if glow_only:
        return

    # Base + translucent pinched borosilicate glass stem press + nickel lead wires
    if hbase > 0.001:
        bmat = sc.make_pbr_mat(f"Base_{kind}", base_rgb, 0.0, 0.26, coat_weight=0.45, ao_strength=0.42)
        sc.add_cylinder(f"TubeBase_{tag}", rbase, hbase, (x, y, z0 + hbase * 0.5), segments=64, bevel=0.0012, mat=bmat, col=col)
        sc.add_cylinder(f"BaseCollar_{tag}", rbase * 1.03, 0.0032, (x, y, z0 + hbase), segments=64, bevel=0.0006, mat=sh["chrome"], col=col)
        _add_pinch_stem(f"StemPress_{tag}", x, y, z0 + hbase - 0.0008, z_bot_mica - 0.0026, rbase * 0.72, stem_glass_mat, col)
        lead_h = z_bot_mica - (z0 + hbase)
        for lx_o in (-rbase * 0.28, -rbase * 0.10, rbase * 0.10, rbase * 0.28):
            sc.add_cylinder(f"Lead_{tag}_{lx_o:.3f}", 0.00058, lead_h, (x + lx_o, y, z0 + hbase + lead_h * 0.5), segments=12, mat=sh["chrome"], col=col)
        if lbl_tex and (TEX_DIR / lbl_tex).exists():
            sc.add_label_band_cylinder(f"TubeLbl_{tag}", rbase + 0.0003, hbase * 0.72, (x, y, z0 + hbase * 0.52),
                                       sc.make_image_mat(f"TubeLblM_{kind}", TEX_DIR / lbl_tex, roughness=0.40, use_alpha=True), col=col)
    else:
        _add_pinch_stem(f"StemPress_{tag}", x, y, z0 - 0.0004, z_bot_mica - 0.0022, 0.0095, stem_glass_mat, col)
        lead_h = z_bot_mica - z0
        for lx_o in (-0.0032, -0.0011, 0.0011, 0.0032):
            sc.add_cylinder(f"Lead_{tag}_{lx_o:.3f}", 0.00042, lead_h, (x + lx_o, y, z0 + lead_h * 0.5), segments=12, mat=sh["chrome"], col=col)

    # True wound control-grid helix wrapped around twin grid side-rods!
    grid_rx = pr * 0.44
    grid_ry = max(0.0024, pr * 0.24)
    grid_turns = 16 if is_dht else (13 if ph > 0.030 else 9)
    for gx in (-grid_rx, grid_rx):
        sc.add_cylinder(f"GridRod_{tag}_{gx:.4f}", 0.00038, cage_h + 0.001, (x + gx, y - 0.0006, cage_cz),
                        segments=8, mat=sh["chrome"], col=col)
    _add_grid_helix(f"GridHelix_{tag}", x, y - 0.0006, z_bot_mica + 0.0020, z_top_mica - 0.0020,
                    grid_rx, grid_ry, grid_turns, 0.00017 if is_dht else 0.00014, sh["steel"], col)

    # Crimped graphite anode box plates w/ outer cooling fins + star-serrated anti-microphonic mica spacers!
    sc.add_beveled_box(f"PlateL_{tag}", (0.0020, pr * 1.4, cage_h), (x - pr * 0.62, y, cage_cz), bevel=0.0005, mat=sh["graphite"], col=col)
    sc.add_beveled_box(f"PlateR_{tag}", (0.0020, pr * 1.4, cage_h), (x + pr * 0.62, y, cage_cz), bevel=0.0005, mat=sh["graphite"], col=col)
    sc.add_beveled_box(f"PlateFinL_{tag}", (0.0042, 0.0018, cage_h * 0.90), (x - pr * 0.80, y, cage_cz), bevel=0.0003, mat=sh["graphite"], col=col)
    sc.add_beveled_box(f"PlateFinR_{tag}", (0.0042, 0.0018, cage_h * 0.90), (x + pr * 0.80, y, cage_cz), bevel=0.0003, mat=sh["graphite"], col=col)
    sc.add_beveled_box(f"PlateBack_{tag}", (pr * 1.3, 0.0018, cage_h * 0.96), (x, y + pr * 0.62, cage_cz), bevel=0.0004, mat=sh["graphite"], col=col)
    for mi, mz in enumerate((z_bot_mica, z_top_mica)):
        _add_serrated_mica(f"Mica_{tag}_{mi}", pr * 1.25, 0.0014, (x, y, mz), sh["mica"], col, teeth=16)

    # Structural support rods anchored firmly from base up past top mica to getter ring
    rod_z0 = (z0 + hbase) if hbase > 0.001 else z0
    rod_z1 = z_int + ph * 1.15
    rod_h = rod_z1 - rod_z0
    for rx in (-pr * 0.85, pr * 0.85):
        sc.add_cylinder(f"Rod_{tag}_{rx:.3f}", 0.00078, rod_h, (x + rx, y + pr * 0.25, rod_z0 + rod_h * 0.5), segments=8, mat=sh["steel"], col=col)

    # Authentic angled hollow barium getter pan ring + welded support wire from top mica (NO floating flat disc!)
    gz = z_int + ph * 1.16
    bpy.ops.mesh.primitive_torus_add(
        major_segments=40, minor_segments=18,
        major_radius=pr * 0.42, minor_radius=0.0011 if is_dht else 0.0008,
        location=(x, y, gz), rotation=(0.38, 0.0, 0.0),
    )
    gring = bpy.context.active_object
    gring.name = f"GetterRing_{tag}"
    for p in gring.data.polygons:
        p.use_smooth = True
    gring.data.materials.append(sh["steel"])
    sc.link_obj(gring, col)
    _add_wire_curve(f"GetterPost_{tag}", [
        (x, y + pr * 0.40, z_top_mica),
        (x, y + pr * 0.40, gz - 0.002),
        (x, y + pr * 0.36, gz + 0.001),
    ], 0.00038, sh["steel"], col)

    if kind == "12BY7":
        # Distinctive tall video-pentode chrome base shield collar band
        sc.add_knurled_cylinder(f"ShieldBand_{tag}", 0.0132, 0.010, ribs=22, rib_depth=0.0003,
                                location=(x, y, z0 + 0.005), mat=sh["chrome"], col=col)
    elif kind == "12AT7":
        # Signature brass/gold collar band for ribbed grey-plate twin triode
        sc.add_cylinder(f"GoldCollar_{tag}", 0.0124, 0.005, (x, y, z0 + 0.0025),
                        segments=36, mat=sh["brass"], col=col)
    elif kind == "12AU7":
        # Prominent angled side chrome getter halo visible through clear top
        sc.add_cylinder(f"ClearTopRing_{tag}", 0.0086, 0.0014, (x, y, z0 + 0.048),
                        rot=(0.48, 0.16, 0.0), segments=32, mat=sh["chrome"], col=col)

    def _smooth_prof(pts, steps=4):
        if len(pts) < 3:
            return pts
        out = []
        n = len(pts)
        for i in range(n - 1):
            p0 = pts[max(0, i - 1)]
            p1 = pts[i]
            p2 = pts[i + 1]
            p3 = pts[min(n - 1, i + 2)]
            for s in range(steps):
                t = s / steps
                t2, t3 = t * t, t * t * t
                r = 0.5 * ((2 * p1[0]) + (-p0[0] + p2[0]) * t + (2 * p0[0] - 5 * p1[0] + 4 * p2[0] - p3[0]) * t2 + (-p0[0] + 3 * p1[0] - 3 * p2[0] + p3[0]) * t3)
                z = 0.5 * ((2 * p1[1]) + (-p0[1] + p2[1]) * t + (2 * p0[1] - 5 * p1[1] + 4 * p2[1] - p3[1]) * t2 + (-p0[1] + 3 * p1[1] - 3 * p2[1] + p3[1]) * t3)
                out.append((max(0.0012, r), max(0.0, z)))
        out.append(pts[-1])
        return out

    # Glass shader with real vaporized silver getter mirror flashing fused onto upper dome!
    top_z_local = prof[-1][1]
    flash_start = top_z_local * (0.74 if is_dht else 0.71)
    flash_full = top_z_local * (0.86 if is_dht else 0.84)
    glass_mat = _make_tube_glass_with_getter(
        f"TubeGlass_{kind}", flash_start, flash_full,
        roughness=0.010, max_refl=0.84,
        heat_tint=(kind in ("300B", "KT88", "EL34", "6L6", "2A3")),
    )

    glass_prof = _smooth_prof(prof, 4)
    glass_obj = sc.add_turned_lathe(f"Glass_{tag}", glass_prof, segments=64, location=(x, y, z0), mat=glass_mat, col=col, cap_top=True)
    # Give every glass vacuum tube REAL physical borosilicate wall thickness (~1.1-1.6mm)!
    sol = glass_obj.modifiers.new("GlassWall", "SOLIDIFY")
    sol.thickness = 0.0016 if kind in ("300B", "KT88", "2A3") else (0.0013 if kind in ("EL34", "6L6", "6SN7") else 0.00095)
    sol.offset = -1.0

    # Individual vintage silkscreen tube designation directly on the outer glass bulb!
    g_stamp = TEX_DIR / f"tube_glass_{kind.lower()}.png"
    if g_stamp.exists():
        # Sample exact straight-belly radius & height from the glass profile (zero floating/clipping!)
        if kind in ("300B", "2A3"):
            z_st = 0.088 if kind == "300B" else 0.082
            h_st = 0.026
        elif kind == "KT88":
            z_st = 0.072
            h_st = 0.028
        elif hbase > 0.001:
            z_st = hbase + (top_z_local - hbase) * 0.42
            h_st = 0.022
        else:
            z_st = top_z_local * 0.38
            h_st = 0.018
        # Conformal curved silkscreen sleeve hugging exact glass_prof contour (+0.18 mm clearance — zero floating!)
        def _interp_glass_r(z_q: float) -> float:
            pts_sorted = sorted(glass_prof, key=lambda p: p[1])
            if z_q <= pts_sorted[0][1]:
                return pts_sorted[0][0]
            if z_q >= pts_sorted[-1][1]:
                return pts_sorted[-1][0]
            for k in range(len(pts_sorted) - 1):
                r0, z0p = pts_sorted[k]
                r1, z1p = pts_sorted[k + 1]
                if z0p <= z_q <= z1p and (z1p - z0p) > 1e-7:
                    t = (z_q - z0p) / (z1p - z0p)
                    return r0 * (1.0 - t) + r1 * t
            return pts_sorted[0][0]

        n_rings, n_segs = 10, 64
        z_lo, z_hi = z_st - h_st * 0.5, z_st + h_st * 0.5
        sbm = bmesh.new()
        s_rings = []
        for ri in range(n_rings + 1):
            tv = ri / float(n_rings)
            zq = z_lo + tv * h_st
            rq = _interp_glass_r(zq) + 0.00018
            s_rings.append([
                sbm.verts.new((rq * math.cos(2.0 * math.pi * si / n_segs),
                               rq * math.sin(2.0 * math.pi * si / n_segs), zq))
                for si in range(n_segs)
            ])
        suv = sbm.loops.layers.uv.verify()
        for ri in range(n_rings):
            v0 = ri / float(n_rings)
            v1 = (ri + 1) / float(n_rings)
            for si in range(n_segs):
                sj = (si + 1) % n_segs
                u0 = si / float(n_segs)
                u1 = (si + 1) / float(n_segs)
                f = sbm.faces.new((s_rings[ri][si], s_rings[ri][sj], s_rings[ri + 1][sj], s_rings[ri + 1][si]))
                f.loops[0][suv].uv = (u0, v0)
                f.loops[1][suv].uv = (u1, v0)
                f.loops[2][suv].uv = (u1, v1)
                f.loops[3][suv].uv = (u0, v1)
        bmesh.ops.recalc_face_normals(sbm, faces=sbm.faces)
        sme = bpy.data.meshes.new(f"GlassStamp_{tag}")
        sbm.to_mesh(sme)
        sbm.free()
        sobj = bpy.data.objects.new(f"GlassStamp_{tag}", sme)
        sobj.location = Vector((x, y, z0))
        sobj.data.materials.append(sc.make_image_mat(f"GlassStampM_{kind}", g_stamp, roughness=0.34, use_alpha=True))
        sc.smooth_shade(sobj)
        sc.link_obj(sobj, col)
    sol.use_even_offset = True
    sol.use_rim = True


def populate_tubes(model_name: str, col: bpy.types.Collection, glow_only: bool = False):
    if model_name == "Off":
        return
    loadouts = {
        "12AX7": ("12AX7", "12AX7", "12AX7"),
        "ECC82": ("ECC82", "6SN7",  "12AX7"),
        "EL34":  ("EL34",  "EL34",  "12AX7"),
        "6L6":   ("6L6",   "6L6",   "12AX7"),
        "300B":  ("300B",  "6L6",   "12AX7"),
        "KT88":  ("KT88",  "EL34",  "6SN7"),
        "EF86":  ("EF86",  "6L6",   "12AX7"),
        "6SJ7":  ("6SJ7",  "6SJ7",  "12AX7"),
        "12BY7": ("12BY7", "12BY7", "6AU6"),
        "6AU6":  ("6AU6",  "6AU6",  "6AU6"),
        "12AT7": ("12AT7", "12AT7", "12AX7"),
        "12AU7": ("12AU7", "12AU7", "ECC82"),
        "6SN7":  ("6SN7",  "6SN7",  "12AX7"),
        "2A3":   ("2A3",   "2A3",   "12AX7"),
    }
    lr, mid, pre = loadouts[model_name]
    for tag, kind in (("L", lr), ("R", lr), ("M", mid), ("PL", pre), ("PR", pre)):
        build_single_tube(kind, SOCKETS[tag], col, tag, glow_only=glow_only)


def setup_studio(scene, width=TILE_W, height=TILE_H, exp=0.02, transparent=True, samples=80):
    sc.setup_cycles_optix(scene, width=width, height=height, samples=samples, transparent=transparent, exposure=exp)
    sc.disable_caustics(scene, 2.5)
    sc.set_world_studio_gradient(scene, (0.035, 0.038, 0.048, 1.0), (0.19, 0.21, 0.25, 1.0), strength=0.64)
    rig = sc.setup_studio_rig(target=CAM_TARGET, scale=0.98, key_mult=1.08)
    rig["ground"].location.z = 0.0
    cam = sc.setup_camera("ValveCam", CAM_POS, CAM_TARGET, lens_mm=CAM_LENS)
    return rig, cam


def save_layout(scene, cam):
    sockets = [(SOCKETS["L"][0], SOCKETS["L"][1], TOP_Z + 0.004),
               (SOCKETS["M"][0], SOCKETS["M"][1], TOP_Z + 0.004),
               (SOCKETS["R"][0], SOCKETS["R"][1], TOP_Z + 0.004)]
    pilot = (-0.146, FRONT_Y - 0.0045, FOOT_H + BODY_H * 0.5)
    fy_v = FRONT_Y - 0.0046
    vz = FOOT_H + BODY_H * 0.5 - 0.002
    r_vu = 0.0156
    vus = []
    for mx in (-0.022, 0.078):
        cu, cv = sc.world_to_uv(scene, cam, (mx, fy_v, vz))
        pu, pv = sc.world_to_uv(scene, cam, (mx + r_vu, fy_v, vz))
        qu, qv = sc.world_to_uv(scene, cam, (mx, fy_v, vz + r_vu))
        vus.append({"cx": round(cu, 6), "cy": round(cv, 6), "r": round(max(abs(pu - cu), abs(qv - cv)), 6)})
    layout = {
        "tileW": TILE_W, "tileH": TILE_H,
        "glowW": GLOW_W, "glowH": GLOW_H,
        "cols": 7, "count": len(VALVE_NAMES),
        "sockets": [[round(v, 6) for v in sc.world_to_uv(scene, cam, p)] for p in sockets],
        "pilot": [round(v, 6) for v in sc.world_to_uv(scene, cam, pilot)],
        "vus": vus,
    }
    (SCRIPT_DIR / "valves_layout.json").write_text(json.dumps(layout, indent=2), encoding="utf-8")
    print("  [valves] layout:", layout)


def run_preview():
    PREVIEW_DIR.mkdir(parents=True, exist_ok=True)
    for theme, mname, fname in (
        ("darkMetal", "300B", "cc0_valve_300B_darkMetal.png"),
        ("ivory", "12AX7", "cc0_valve_12AX7_ivory.png"),
        ("whiteMonster", "6L6", "cc0_valve_6L6_whiteMonster.png"),
        ("charcoal", "Off", "cc0_valve_Off_charcoal.png"),
    ):
        scene, _, tubes_col = build_chassis(theme)
        populate_tubes(mname, tubes_col)
        exp = 0.24 if theme in ("darkMetal", "charcoal") else (0.00 if theme == "whiteMonster" else 0.08)
        rig, _ = setup_studio(scene, exp=exp, transparent=False, samples=72)
        rig["ground"].is_shadow_catcher = False
        bgc = (0.05, 0.055, 0.068, 1.0) if theme in ("darkMetal", "charcoal") else (0.86, 0.84, 0.79, 1.0)
        for n in rig["ground"].data.materials[0].node_tree.nodes:
            if n.type == "BSDF_PRINCIPLED":
                n.inputs["Base Color"].default_value = bgc
        if mname == "300B":
            bpy.ops.file.pack_all()
            bpy.ops.wm.save_as_mainfile(filepath=str(MASTER_BLEND))
        sc.render_to(scene, PREVIEW_DIR / fname)
        print(f"Saved {fname}")


def run_full():
    TMP_DIR.mkdir(parents=True, exist_ok=True)
    for i, theme in enumerate(sc.THEMES):
        scene, chassis_col, tubes_col = build_chassis(theme)
        exp = {"darkMetal": 0.04, "charcoal": 0.02, "metal": -0.18, "user": -0.12, "ivory": -0.28, "whiteMonster": -0.38}[theme]
        rig, cam = setup_studio(scene, exp=exp, transparent=True, samples=84)
        if i == 0:
            save_layout(scene, cam)
        if theme == "darkMetal":
            populate_tubes("300B", tubes_col)
            bpy.ops.file.pack_all()
            bpy.ops.wm.save_as_mainfile(filepath=str(MASTER_BLEND))
            sc.set_collection_visibility(tubes_col, False)
        sc.render_to(scene, TMP_DIR / f"chassis_{i}_{theme}.png")
        print(f"  [valves] chassis_{i}_{theme}.png")

    for i, mname in enumerate(VALVE_NAMES):
        scene, chassis_col, tubes_col = build_chassis("darkMetal")
        sc.set_collection_holdout(chassis_col, True)
        populate_tubes(mname, tubes_col)
        rig, _ = setup_studio(scene, exp=0.24, transparent=True, samples=80)
        rig["ground"].hide_render = True
        sc.render_to(scene, TMP_DIR / f"model_{i}_{mname}.png")
        print(f"  [valves] model_{i}_{mname}.png")

        scene, chassis_col, tubes_col = build_chassis("darkMetal")
        sc.set_collection_holdout(chassis_col, True)
        populate_tubes(mname, tubes_col, glow_only=True)
        rig, _ = setup_studio(scene, width=GLOW_W, height=GLOW_H, exp=0.0, transparent=False, samples=32)
        rig["ground"].hide_render = True
        for o in bpy.data.objects:
            if o.type == "LIGHT":
                o.hide_render = True
        for n in scene.world.node_tree.nodes:
            if n.type == "BACKGROUND":
                n.inputs["Strength"].default_value = 0.0
        sc.render_to(scene, TMP_DIR / f"glow_{i}_{mname}.png")
        print(f"  [valves] glow_{i}_{mname}.png")


def build_variant_overlay(var_idx: int, col: bpy.types.Collection) -> None:
    """Holdout 3D family chassis trim & front-panel toggle switch overlays."""
    sh = sc.make_shared_mats()
    if var_idx == 0:
        # satValve Power Amp: twin low-profile brushed-brass/chrome side guard rails + gold front trim bar
        for sx in (-1.0, 1.0):
            rx = sx * 0.152
            for ry in (-0.132, -0.056):
                sc.add_cylinder(f"V0_Post_{sx:.0f}_{ry:.3f}", 0.0042, 0.036, (rx, ry, TOP_Z + 0.018),
                                segments=28, bevel=0.0006, mat=sh["chrome"], col=col)
            sc.add_cylinder(f"V0_Rail_{sx:.0f}", 0.0032, 0.080, (rx, -0.094, TOP_Z + 0.036),
                            rot=(math.pi * 0.5, 0.0, 0.0), segments=28, bevel=0.0005, mat=sh["brass"], col=col)
        sc.add_beveled_box("V0_FrontTrim", (0.284, 0.0036, 0.0040), (0.0, FRONT_Y - 0.0036, FOOT_H + BODY_H - 0.008),
                           bevel=0.0006, mat=sh["brass"], col=col)
    elif var_idx == 1:
        # satPentode Studio Pentode: machined gunmetal RF shield collars around PL/PR + red bias test collars
        gunmetal = sc.make_pbr_mat("V1_RFGunmetal", (0.24, 0.27, 0.32), 0.96, 0.24, anisotropic=0.72)
        red_anod = sc.make_pbr_mat("V1_BiasRed", (0.62, 0.045, 0.040), 0.80, 0.26)
        for tag in ("PL", "PR"):
            sx, sy = SOCKETS[tag]
            sc.add_turned_lathe(f"V1_RFCollar_{tag}", [
                (0.0156, TOP_Z + 0.0005), (0.0186, TOP_Z + 0.0005),
                (0.0186, TOP_Z + 0.0185), (0.0168, TOP_Z + 0.0205),
                (0.0156, TOP_Z + 0.0205),
            ], segments=48, location=(sx, sy, 0.0), mat=gunmetal, col=col)
        for sx in (-1.0, 1.0):
            sc.add_turned_lathe(f"V1_TestCol_{sx:.0f}", [
                (0.0062, TOP_Z + 0.0004), (0.0094, TOP_Z + 0.0004),
                (0.0094, TOP_Z + 0.0052), (0.0062, TOP_Z + 0.0052),
            ], segments=32, location=(sx * 0.146, -0.062, 0.0), mat=red_anod, col=col)
    elif var_idx == 2:
        # satTriode Audiophile DHT: champagne-brass anti-microphonic damping rings on all 5 sockets + copper VU rings
        copper = sc.make_pbr_mat("V2_CopperVU", (0.80, 0.44, 0.26), 0.98, 0.18, anisotropic=0.68)
        for tag, (sx, sy) in SOCKETS.items():
            rad = 0.021 if tag in ("L", "R", "M") else 0.0145
            sc.add_turned_lathe(f"V2_DampRing_{tag}", [
                (rad + 0.0018, TOP_Z + 0.0004), (rad + 0.0056, TOP_Z + 0.0004),
                (rad + 0.0052, TOP_Z + 0.0072), (rad + 0.0018, TOP_Z + 0.0072),
            ], segments=48, location=(sx, sy, 0.0), mat=sh["brass"], col=col)
        fy = FRONT_Y - 0.002
        vz = FOOT_H + BODY_H * 0.5 - 0.002
        for mx in (-0.022, 0.078):
            sc.add_turned_lathe(f"V2_VuTrim_{mx:.2f}", [
                (0.0196, 0.0), (0.0218, 0.0), (0.0218, 0.0054), (0.0196, 0.0054),
            ], segments=64, location=(mx, fy - 0.0004, vz), rot=(math.pi * 0.5, 0.0, 0.0), mat=copper, col=col)
    elif var_idx == 3:
        # Hot Class-A Bias (bias > 0.20): left-front chrome toggle flipped UP + warm amber Class-A jewel collar
        fy = FRONT_Y - 0.002
        fz = FOOT_H + BODY_H * 0.5
        amber_em = sc.make_pbr_mat("V3_AmberBias", (1.0, 0.48, 0.08), 0.0, 0.08,
                                   emission_color=(1.0, 0.50, 0.08), emission_strength=4.2)
        sc.add_turned_lathe("V3_BiasCollar", [
            (0.0078, 0.0), (0.0124, 0.0), (0.0124, 0.0046), (0.0078, 0.0046),
        ], segments=40, location=(-0.146, fy - 0.0018, fz), rot=(math.pi * 0.5, 0.0, 0.0), mat=amber_em, col=col)
        sc.add_cylinder("V3_BiasWash", 0.0068, 0.0012, (-0.082, fy - 0.0008, fz),
                        rot=(math.pi * 0.5, 0.0, 0.0), segments=32, mat=sh["brass"], col=col)
        bat = sc.add_cylinder("V3_BiasBat", 0.0022, 0.018, (-0.082, fy - 0.0085, fz + 0.006),
                              segments=20, bevel=0.0007, mat=sh["chrome"], col=col)
        bat.rotation_euler = Euler((math.pi * 0.5 + 0.46, 0.0, 0.0))
    elif var_idx == 4:
        # Bright Presence Tone (tone > 0.62): right-front chrome toggle flipped UP + ice-blue jewel ring
        fy = FRONT_Y - 0.002
        fz = FOOT_H + BODY_H * 0.5
        ice_em = sc.make_pbr_mat("V4_IceBright", (0.20, 0.78, 1.0), 0.0, 0.08,
                                 emission_color=(0.24, 0.84, 1.0), emission_strength=4.2)
        sc.add_cylinder("V4_BrightWash", 0.0068, 0.0012, (0.162, fy - 0.0008, fz),
                        rot=(math.pi * 0.5, 0.0, 0.0), segments=32, mat=sh["chrome"], col=col)
        sc.add_turned_lathe("V4_BrightRing", [
            (0.0052, 0.0), (0.0084, 0.0), (0.0084, 0.0026), (0.0052, 0.0026),
        ], segments=32, location=(0.162, fy - 0.0012, fz), rot=(math.pi * 0.5, 0.0, 0.0), mat=ice_em, col=col)
        bat = sc.add_cylinder("V4_BrightBat", 0.0022, 0.018, (0.162, fy - 0.0085, fz + 0.006),
                              segments=20, bevel=0.0007, mat=sh["chrome"], col=col)
        bat.rotation_euler = Euler((math.pi * 0.5 + 0.46, 0.0, 0.0))


def run_variants():
    TMP_DIR.mkdir(parents=True, exist_ok=True)
    for vi in range(5):
        scene, chassis_col, tubes_col = build_chassis("darkMetal")
        sc.set_collection_holdout(chassis_col, True)
        build_variant_overlay(vi, tubes_col)
        rig, _ = setup_studio(scene, exp=0.16, transparent=True, samples=68)
        rig["ground"].hide_render = True
        sc.render_to(scene, TMP_DIR / f"variant_{vi}.png")
        print(f"  [valves] variant_{vi}.png")


if __name__ == "__main__":
    mode = sys.argv[sys.argv.index("--") + 1] if "--" in sys.argv else "preview"
    if mode in ("full", "--batch", "batch"):
        run_full()
        run_variants()
    elif mode == "variants":
        run_variants()
    else:
        run_preview()
