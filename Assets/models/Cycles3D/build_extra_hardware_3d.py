"""100% Original CC0-1.0 Blender 5.3.1 builder & Cycles OptiX renderer for
5 additional MiBoX studio hardware modules with full parameter-driven 3D variants:
  1. Preamp      -> preamp_master.blend      (Neve 1073-style desktop mic preamp + 6 gain knob angles)
  2. DI Box      -> dibox_master.blend       (RNDI / Radial active direct box + 4 plug/toggle states)
  3. Transformer -> xfmr_master.blend        (5 distinct transformer loadouts: Jensen/Cinemag/Lundahl/OEP/Sowter)
  4. Transistor  -> transistor_master.blend  (4 distinct package loadouts: AC128/OC71/AF126/2N3906)
  5. Amp & Cab   -> ampcab_master.blend      (Head-only / 2x12 combo / 4x12 half-stack + 3 live glow passes)

Modes:
  preview -> saves all 5 .blend masters + renders darkMetal & ivory hero previews
  full    -> saves all 5 .blend masters + renders all themes, model loadouts,
             state overlays, glow passes & extra_layout.json into _tmp_extra/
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
TMP_DIR = SCRIPT_DIR / "_tmp_extra"
PREVIEW_DIR = Path(r"C:\Users\miska\.gemini\antigravity\brain\60ada655-ce61-4af8-b0ce-a40a6d115a70\scratch\cycles_previews")

TILE_W, TILE_H = 560, 320


def _theme_exposure(theme: str) -> float:
    return {
        "darkMetal": 0.02,
        "charcoal": 0.00,
        "metal": -0.22,
        "user": -0.12,
        "ivory": -0.28,
        "whiteMonster": -0.38,
    }.get(theme, -0.12)


def _finish_studio(scene, target, cam_pos, lens_mm, scale, exp, transparent, samples):
    sc.setup_cycles_optix(scene, width=TILE_W, height=TILE_H, samples=samples,
                          transparent=transparent, exposure=exp)
    sc.disable_caustics(scene, 2.5)
    sc.set_world_studio_gradient(scene, (0.032, 0.036, 0.046, 1.0),
                                 (0.18, 0.20, 0.24, 1.0), strength=0.62)
    rig = sc.setup_studio_rig(target=target, scale=scale, key_mult=1.08)
    rig["ground"].location.z = 0.0
    cam = sc.setup_camera("HwCam", cam_pos, target, lens_mm=lens_mm)
    return rig, cam


def _project_vu_dict(scene, cam, cx, fy, vz, radius):
    cu, cv = sc.world_to_uv(scene, cam, (cx, fy - 0.0046, vz))
    pu, pv = sc.world_to_uv(scene, cam, (cx + radius, fy - 0.0046, vz))
    qu, qv = sc.world_to_uv(scene, cam, (cx, fy - 0.0046, vz + radius))
    rx = abs(pu - cu)
    ry = abs(qv - cv)
    return {
        "cx": round(cu, 6),
        "cy": round(cv, 6),
        "r": round(max(rx, ry), 6),
    }


def _add_round_vu(name_pfx, cx, fy, vz, radius, vu_mat, vu_glass, sh, col, draw_needle: bool = False):
    # True HOLLOW lathe optical bezel well (3/4-camera-clear optical dome depth, zero numeral occlusion!)
    r = float(radius)
    # Outer brass bezel ring: z in [0, 0.0052] outward (-Y), r in [r+0.0014, r+0.0042]
    sc.add_turned_lathe(f"{name_pfx}_Brass", [
        (r + 0.0014, 0.0), (r + 0.0042, 0.0), (r + 0.0042, 0.0046), (r + 0.0036, 0.0052), (r + 0.0014, 0.0052),
    ], segments=64, location=(cx, fy, vz), rot=(math.pi * 0.5, 0.0, 0.0), mat=sh["brass"], col=col)
    # Inner dark optical barrel: r_in = r+0.00025, extends cleanly to z=0.0058 right behind domed Glass!
    sc.add_turned_lathe(f"{name_pfx}_Ring", [
        (r + 0.00025, 0.0), (r + 0.0016, 0.0), (r + 0.0016, 0.0054), (r + 0.0011, 0.0058), (r + 0.00025, 0.0058),
    ], segments=64, location=(cx, fy, vz), rot=(math.pi * 0.5, 0.0, 0.0), mat=sh["black_metal"], col=col)
    # Warm amber dial seated cleanly 0.9mm behind rim inside dark barrel (3.1mm total depth under domed lens!)
    bpy.ops.mesh.primitive_cylinder_add(vertices=64, radius=radius, depth=0.0005,
                                        location=(cx, fy - 0.0049, vz),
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
    # Pivot cap sits cleanly at amp_vu_dial.png arc center (-0.68*r); JUCE draws live needle!
    piv_z = vz - radius * 0.68
    if draw_needle:
        ang = -0.20
        needle_len = radius * 1.15
        mid_x = cx + math.sin(ang) * needle_len * 0.5
        mid_z = piv_z + math.cos(ang) * needle_len * 0.5
        sc.add_beveled_box(f"{name_pfx}_Needle", (0.0009, 0.0006, needle_len),
                           (mid_x, fy - 0.0051, mid_z),
                           rot=(0.0, ang, 0.0), bevel=0.0, mat=sh["black_metal"], col=col)
    sc.add_cylinder(f"{name_pfx}_PivotOuter", radius * 0.16, 0.0008, (cx, fy - 0.00525, piv_z),
                    rot=(math.pi * 0.5, 0.0, 0.0), segments=48, bevel=0.00025, mat=sh["black_metal"], col=col)
    sc.add_cylinder(f"{name_pfx}_PivotPin", radius * 0.06, 0.0009, (cx, fy - 0.00535, piv_z),
                    rot=(math.pi * 0.5, 0.0, 0.0), segments=32, mat=sh["brass"], col=col)
    sc.add_domed_vu_lens(f"{name_pfx}_Glass", radius + 0.0002, (cx, fy - 0.00585, vz),
                         rot=(math.pi * 0.5, 0.0, 0.0), mat=vu_glass, col=col)


def _add_preamp_gain_knob(gx, fy, gz, gain_deg: float, marconi_red, white_idx, sh, col):
    sc.add_cylinder("GainSkirt", 0.0178, 0.0046, (gx, fy - 0.0046, gz), rot=(math.pi * 0.5, 0.0, 0.0), segments=48, bevel=0.0009, mat=sh["black_metal"], col=col)
    sc.add_knurled_cylinder("GainRed", 0.0138, 0.0132, ribs=16, rib_depth=0.0010,
                            location=(gx, fy - 0.0120, gz), rot=(math.pi * 0.5, 0.0, 0.0), bevel=0.0007, mat=marconi_red, col=col)
    ptr_ang = math.radians(gain_deg)
    ptr_off_x = math.sin(ptr_ang) * 0.0094
    ptr_off_z = math.cos(ptr_ang) * 0.0094
    sc.add_beveled_box("GainPtr", (0.0040, 0.0070, 0.0155), (gx + ptr_off_x, fy - 0.0165, gz + ptr_off_z),
                       rot=(0.0, ptr_ang, 0.0), bevel=0.0009, mat=marconi_red, col=col)
    line_off_x = math.sin(ptr_ang) * 0.0120
    line_off_z = math.cos(ptr_ang) * 0.0120
    sc.add_beveled_box("GainPtrLine", (0.0012, 0.0013, 0.0092), (gx + line_off_x, fy - 0.0200, gz + line_off_z),
                       rot=(0.0, ptr_ang, 0.0), bevel=0.0002, mat=white_idx, col=col)
    sc.add_cylinder("GainTrimCollar", 0.0086, 0.0024, (gx, fy - 0.0196, gz), rot=(math.pi * 0.5, 0.0, 0.0), segments=40, bevel=0.0004, mat=sh["chrome"], col=col)
    sc.add_knurled_cylinder("GainTrim", 0.0074, 0.0072, ribs=28, rib_depth=0.00026,
                            location=(gx, fy - 0.0220, gz), rot=(math.pi * 0.5, 0.0, 0.0), bevel=0.0005, mat=sh["brass"], col=col)
    trim_ang = math.radians(gain_deg * 0.45 - 24.0)
    sc.add_beveled_box("GainTrimIdx", (0.00075, 0.0008, 0.0048),
                       (gx + math.sin(trim_ang) * 0.0036, fy - 0.0258, gz + math.cos(trim_ang) * 0.0036),
                       rot=(0.0, trim_ang, 0.0), bevel=0.00012, mat=sh["black_metal"], col=col)


# ===========================================================================
# 1. PREAMP (Neve 1073-style desktop studio mic preamp)
# ===========================================================================
def build_preamp(theme: str, gain_deg: float = 27.0):
    sc.clear_scene()
    scene = bpy.context.scene
    tm = sc.make_theme_materials(theme)
    sh = sc.make_shared_mats()
    col = sc.create_collection("PreChassis")
    knob_col = sc.create_collection("PreKnobOverlay")
    is_light = theme in ("ivory", "whiteMonster")

    W, D, FH, BH = 0.312, 0.214, 0.016, 0.088
    FY = -D * 0.5
    CZ = FH + BH * 0.5

    cheek_mat = sc.make_walnut_mat("Pre_Walnut", 0.98) if theme in ("user", "ivory") else tm["trim"]
    shell_mat = tm["body"] if theme != "darkMetal" else sc.make_pbr_mat(
        "Pre_BlueGrey", (0.11, 0.145, 0.18), 0.78, 0.34, bump_scale=380, bump_strength=0.032)
    face_tex = TEX_DIR / ("preamp_face_light.png" if is_light else "preamp_face_dark.png")
    face_mat = sc.make_image_mat(
        "Pre_Face", face_tex,
        metallic=0.32 if not is_light else 0.0,
        roughness=0.34 if not is_light else 0.74,
        specular=0.14 if is_light else None)
    vu_mat = sc.make_image_mat("Pre_VU", TEX_DIR / "amp_vu_dial.png", roughness=0.36, emission_strength=0.32)
    vu_glass = sc.make_arch_glass("Pre_VUGlass", roughness=0.035, max_refl=0.09)
    # Deep authentic Neve/Marconi burgundy-maroon (rich wine red under AgX, zero salmon shift!)
    marconi_red = sc.make_pbr_mat(
        "Pre_MarconiRed", (0.135, 0.008, 0.010), 0.0, 0.20, coat_weight=0.72, coat_roughness=0.06)
    white_idx = sc.make_pbr_mat("Pre_IdxWhite", (0.86, 0.85, 0.82), 0.0, 0.28)
    led_red = sc.make_pbr_mat("Pre_LedR", (0.36, 0.004, 0.003), 0.0, 0.06, coat_weight=1.0, coat_roughness=0.03,
                              emission_color=(0.82, 0.008, 0.005), emission_strength=1.05)
    led_amb = sc.make_pbr_mat("Pre_LedA", (0.42, 0.14, 0.003), 0.0, 0.06, coat_weight=1.0, coat_roughness=0.03,
                              emission_color=(0.94, 0.34, 0.008), emission_strength=1.15)
    recess_mat = sc.make_pbr_mat("Pre_Recess", (0.018, 0.020, 0.026), 0.72, 0.48, ao_strength=0.60)

    # 4 heavy beveled rubber + brass/steel feet strictly inside PreCore floor (+8mm from cheek seam!)
    for sx in (-1.0, 1.0):
        for sy in (-1.0, 1.0):
            fx, fy = sx * (W * 0.5 - 0.046), sy * (D * 0.5 - 0.034)
            sc.add_knurled_cylinder(f"FootR_{int(sx)}_{int(sy)}", 0.018, FH * 0.58, ribs=28, rib_depth=0.00035,
                                    location=(fx, fy, FH * 0.29), bevel=0.0014, mat=sh["rubber"], col=col)
            sc.add_cylinder(f"FootC_{int(sx)}_{int(sy)}", 0.020, FH * 0.44, (fx, fy, FH * 0.78),
                            segments=48, bevel=0.0012, mat=sh["brass"] if theme in ("ivory", "user") else sh["steel"], col=col)

    # Main shell + thick chamfered side cheeks w/ REAL milled recessed cooling channels
    pre_core = sc.add_beveled_box("PreCore", (W - 0.036, D - 0.008, BH), (0.0, 0.0, CZ), bevel=0.0008, segments=2, mat=shell_mat, col=col)
    for sx in (-1.0, 1.0):
        pre_cheek = sc.add_beveled_box(f"PreCheek_{int(sx)}", (0.020, D, BH + 0.004), (sx * (W * 0.5 - 0.010), 0.0, CZ),
                                       bevel=0.0009, segments=2, mat=cheek_mat, col=col)
        sc.cut_recessed_side_vents(
            pre_cheek, sx, W * 0.5, 0.012, CZ,
            count=4, slot_len=0.088, slot_h=0.0044, spacing=0.0102, depth=0.0038, col=col,
        )
    # REAL cut-through top ventilation cavity in PreCore w/ dark interior shadow chamber, potted Marinair xfmr & gunmetal slats!
    tv_cut = sc.add_beveled_box("_PreTopVentCut", (0.146, 0.094, 0.020), (0.0, 0.042, FH + BH - 0.008), bevel=0.0, col=col)
    sc.apply_boolean_cut(pre_core, tv_cut, operation="DIFFERENCE", remove_cutter=True)
    tv_frame = sc.add_beveled_box("PreTopVentFrame", (0.156, 0.104, 0.0018), (0.0, 0.042, FH + BH + 0.0001),
                                  bevel=0.0003, segments=2, mat=sh["black_metal"], col=col)
    tv_fcut = sc.add_beveled_box("_PreTopVentFrameCut", (0.146, 0.094, 0.008), (0.0, 0.042, FH + BH), bevel=0.0, col=col)
    sc.apply_boolean_cut(tv_frame, tv_fcut, operation="DIFFERENCE", remove_cutter=True)
    dark_cav_mat = sc.make_pbr_mat("Pre_DarkCavity", (0.005, 0.006, 0.009), 0.0, 0.95, specular=0.05, ao_strength=0.0)
    int_iron_mat = sc.make_pbr_mat("Pre_IntIron", (0.026, 0.028, 0.036), 0.80, 0.48, ao_strength=0.65)
    sc.add_beveled_box("PreTopVentFloor", (0.150, 0.098, 0.002), (0.0, 0.042, FH + BH - 0.017), bevel=0.0, mat=dark_cav_mat, col=col)
    # Internal Marinair-style potted input transformer & twin navy electrolytic caps nestled deep in dark chamber!
    sc.add_beveled_box("PreIntXfmr", (0.044, 0.040, 0.011), (-0.038, 0.042, FH + BH - 0.011), bevel=0.0010, mat=int_iron_mat, col=col)
    cap_blue = sc.make_pbr_mat("Pre_IntCap", (0.012, 0.036, 0.11), 0.10, 0.38)
    for ci, cx_i in enumerate((0.022, 0.048)):
        sc.add_cylinder(f"PreIntCap_{ci}", 0.0105, 0.011, (cx_i, 0.042, FH + BH - 0.011), segments=48, bevel=0.0008, mat=cap_blue, col=col)
        sc.add_cylinder(f"PreIntCapTop_{ci}", 0.0086, 0.0012, (cx_i, 0.042, FH + BH - 0.0054), segments=48, mat=sh["steel"], col=col)
    for li in range(8):
        ly = 0.042 - 0.042 + li * 0.012
        sc.add_beveled_box(f"PreTopSlat_{li}", (0.1462, 0.0034, 0.0015), (0.0, ly, FH + BH - 0.0006),
                           rot=(0.36, 0.0, 0.0), bevel=0.0003, mat=sh["black_metal"], col=col)

    # Brushed faceplate + black trim bezel + corner hex bolts WITH real recessed 3D Allen sockets & flat washers
    pre_bezel = sc.add_beveled_box("PreBezel", (W - 0.038, 0.008, BH - 0.008), (0.0, FY + 0.002, CZ), bevel=0.0008, segments=2, mat=sh["black_metal"], col=col)
    pre_face = sc.add_uv_plane("PreFace", W - 0.046, BH - 0.016, (0.0, FY - 0.0024, CZ),
                               rot=(math.pi * 0.5, 0.0, 0.0), mat=face_mat, col=col)
    for si_p, (sx, sz) in enumerate(((-1.0, -1.0), (-1.0, 1.0), (1.0, -1.0), (1.0, 1.0))):
        bx, bz = sx * (W * 0.5 - 0.028), CZ + sz * (BH * 0.5 - 0.013)
        sc.add_cylinder(f"FaceWash_{int(sx)}_{int(sz)}", 0.0040, 0.0008, (bx, FY - 0.0028, bz),
                        rot=(math.pi * 0.5, 0.0, 0.0), segments=48, mat=sh["steel"], col=col)
        sc.add_slotted_screw(f"FaceBolt_{int(sx)}_{int(sz)}", (bx, FY - 0.0032, bz),
                             radius=0.0025, height=0.0017, rot=(math.pi * 0.5, 0.0, 0.0),
                             slot_angle=0.25 + si_p * 0.48, mat=sh["chrome"], col=col)
    for sx in (-1.0, 1.0):
        # Side walnut-cheek mounting bolts + flat washers
        for sy, sz in ((-0.072, CZ + 0.024), (-0.072, CZ - 0.024), (0.072, CZ + 0.024), (0.072, CZ - 0.024)):
            sc.add_cylinder(f"CheekWash_{int(sx)}_{sy:.2f}_{sz:.2f}", 0.0036, 0.0008, (sx * (W * 0.5 + 0.0002), sy, sz),
                            rot=(0.0, sx * math.pi * 0.5, 0.0), segments=48, mat=sh["brass"] if theme in ("ivory", "user") else sh["steel"], col=col)
            sc.add_hex_screw(f"CheekBolt_{int(sx)}_{sy:.2f}_{sz:.2f}", (sx * (W * 0.5 + 0.0007), sy, sz),
                             radius=0.0022, height=0.0016, rot=(0.0, sx * math.pi * 0.5, 0.0), mat=sh["chrome"], col=col)

    # Authentic Neutrik D-series female XLR cleanly inside border & left of Gain scale (zero overlap!)
    xz = CZ - 0.002
    sc.add_hollow_xlr_female(
        (-0.105, FY - 0.0024, xz),
        [pre_face, pre_bezel, pre_core],
        sh, recess_mat,
        TEX_DIR / "preamp_xlr_insert.png",
        TEX_DIR / "preamp_xlr_push.png",
        col,
        scale=0.90,
    )

    # Shaft bushing behind knob overlay so empty base looks mechanically finished
    gx, gz = -0.045, CZ - 0.002
    sc.add_cylinder("GainShaftCollar", 0.0075, 0.005, (gx, FY - 0.0040, gz), rot=(math.pi * 0.5, 0.0, 0.0), segments=32, mat=sh["brass"], col=col)
    sc.add_cylinder("GainShaftPin", 0.0032, 0.011, (gx, FY - 0.0072, gz), rot=(math.pi * 0.5, 0.0, 0.0), segments=24, mat=sh["chrome"], col=col)
    _add_preamp_gain_knob(gx, FY, gz, gain_deg, marconi_red, white_idx, sh, knob_col)

    # 3 tapered rounded-tip chrome bat toggle switches (48V / Ø / PAD) + glossy jewel dome LEDs!
    bat_prof = [
        (0.0014, 0.000), (0.0015, 0.004), (0.0020, 0.011),
        (0.0022, 0.0145), (0.0018, 0.0160), (0.0009, 0.0170),
    ]
    for i, tx in enumerate((0.002, 0.024, 0.046)):
        ang_x = math.pi * 0.5 - (0.34 if i != 1 else -0.34)
        sc.add_cylinder(f"TogWash_{i}", 0.0056, 0.0010, (tx, FY - 0.0029, CZ - 0.001), rot=(math.pi * 0.5, 0.0, 0.0), segments=64, mat=sh["steel"], col=col)
        sc.add_cylinder(f"TogNut_{i}", 0.0043, 0.0044, (tx, FY - 0.0048, CZ - 0.001), rot=(math.pi * 0.5, 0.0, 0.0), segments=6, bevel=0.0005, mat=sh["chrome"], col=col)
        bat = sc.add_turned_lathe(f"TogBat_{i}", bat_prof, segments=48,
                                  location=(tx, FY - 0.0042, CZ - 0.001), mat=sh["chrome"], col=col, cap_top=True)
        bat.rotation_euler = Euler((ang_x, 0.0, 0.0))
        sc.add_knurled_cylinder(f"TogLedBezel_{i}", 0.0044, 0.0034, ribs=22, rib_depth=0.00022,
                                location=(tx, FY - 0.0033, CZ - 0.017), rot=(math.pi * 0.5, 0.0, 0.0), bevel=0.0004, mat=sh["chrome"], col=col)
        lmat = led_red if i == 0 else led_amb
        bpy.ops.mesh.primitive_uv_sphere_add(segments=24, ring_count=14, radius=0.0027,
                                             location=(tx, FY - 0.0046, CZ - 0.017))
        ld = bpy.context.active_object
        ld.name = f"TogLed_{i}"
        ld.scale = (1.0, 0.72, 1.0)
        for p in ld.data.polygons:
            p.use_smooth = True
        ld.data.materials.append(lmat)
        sc.link_obj(ld, col)

    # Warm-amber circular VU meter (right, raised cleanly above VU OUT label!)
    _add_round_vu("PreVU", 0.092, FY - 0.0025, CZ - 0.001, 0.0195, vu_mat, vu_glass, sh, col)

    # Rear anodized I/O panel: LINE IN (XLR-F) + LINE OUT (XLR-M) + TRS OUT + FUSE + IEC C14!
    ry = (D - 0.008) * 0.5 + 0.0008
    pre_rear = sc.add_beveled_box("PreRearPlate", (0.252, 0.0032, 0.072), (0.0, ry, CZ),
                                  bevel=0.0008, segments=2, mat=sh["black_metal"], col=col)
    pre_rear_lbl = sc.add_rear_silkscreen("PreRearSilk", 0.248, 0.068, (0.0, ry + 0.00168, CZ), TEX_DIR / "rear_preamp.png", col)
    p_tgts = [o for o in (pre_rear_lbl, pre_rear, pre_core) if o is not None]
    sc.add_hollow_xlr_female((-0.090, ry + 0.0018, CZ), p_tgts, sh, recess_mat,
                             None, None, col, facing="+Y", name_pfx="PreRearIn", scale=0.78)
    sc.add_hollow_xlr_male("PreRearOut", (-0.046, ry + 0.0018, CZ), "+Y", p_tgts,
                           sh, recess_mat, col, scale=0.78)
    sc.add_hollow_trs_jack("PreRearTRS", (0.004, ry + 0.0018, CZ), "+Y", p_tgts, sh, col, scale=0.64)
    sc.add_fuse_holder("PreFuse", (0.044, ry + 0.0018, CZ), "+Y", sh, col, scale=0.95)
    sc.add_hollow_iec_c14((0.090, ry + 0.0018, CZ), "+Y", p_tgts, sh, col, name_pfx="PreIEC")
    for sx in (-1.0, 1.0):
        for sz in (-1.0, 1.0):
            sc.add_hex_screw(f"PreRearScr_{int(sx)}_{int(sz)}", (sx * 0.118, ry + 0.0018, CZ + sz * 0.029),
                             radius=0.0018, height=0.0013, rot=(-math.pi * 0.5, 0.0, 0.0), mat=sh["chrome"], col=col)

    rig, cam = _finish_studio(scene, (0.0, -0.012, CZ * 0.92), (0.24, -0.68, 0.245), 54.0, 0.85,
                              _theme_exposure(theme), True, 72)
    return scene, rig, cam, col, knob_col, {
        "vu": (0.092, FY - 0.0025, CZ - 0.001, 0.0195),
        "leds": [(tx, FY - 0.0050, CZ - 0.017) for tx in (0.002, 0.024, 0.046)],
        "knobCenter": (gx, FY - 0.016, gz),
    }


# ===========================================================================
# 2. DI BOX (RNDI / Radial active transformer direct box)
# ===========================================================================
def _add_trs_plug_and_cable(name_pfx: str, jx: float, fy: float, jz: float, sh, col, curve_side: float = -1.0):
    """Authentic Neutrik black/chrome 1/4" TRS instrument plug + braided cable."""
    # Plug sleeve seated deep into hollow jack
    sc.add_cylinder(f"{name_pfx}_Ring", 0.0058, 0.004, (jx, fy - 0.002, jz),
                    rot=(math.pi * 0.5, 0.0, 0.0), segments=32, mat=sh["chrome"], col=col)
    sc.add_knurled_cylinder(f"{name_pfx}_Body", 0.0074, 0.030, ribs=22, rib_depth=0.00035,
                            location=(jx, fy - 0.019, jz), rot=(math.pi * 0.5, 0.0, 0.0),
                            bevel=0.0008, mat=sh["black_metal"], col=col)
    sc.add_cylinder(f"{name_pfx}_GoldBand", 0.0076, 0.0032, (jx, fy - 0.0085, jz),
                    rot=(math.pi * 0.5, 0.0, 0.0), segments=32, mat=sh["brass"], col=col)
    # Tapered rubber strain relief boot
    boot_prof = [(0.0056, 0.0), (0.0052, 0.007), (0.0040, 0.016), (0.0034, 0.022)]
    boot = sc.add_turned_lathe(f"{name_pfx}_Boot", boot_prof, segments=24,
                               location=(jx, fy - 0.034, jz), mat=sh["rubber"], col=col, cap_top=True)
    boot.rotation_euler = Euler((math.pi * 0.5, 0.0, 0.0))
    # Braided black/charcoal instrument cable gently curving down onto floor plane
    braid_mat = sc.make_pbr_mat(f"{name_pfx}_CableMat", (0.022, 0.024, 0.030), 0.0, 0.72,
                                bump_scale=680, bump_strength=0.14)
    sc.add_swept_tube(
        f"{name_pfx}_Cable",
        [
            (jx, fy - 0.055, jz),
            (jx + curve_side * 0.004, fy - 0.072, jz - 0.004),
            (jx + curve_side * 0.016, fy - 0.092, max(0.006, jz - 0.022)),
            (jx + curve_side * 0.036, fy - 0.112, 0.0045),
            (jx + curve_side * 0.068, fy - 0.124, 0.0045),
        ],
        0.0032, mat=braid_mat, col=col)


def build_dibox(theme: str, state_overlay: int = -1):
    sc.clear_scene()
    scene = bpy.context.scene
    tm = sc.make_theme_materials(theme)
    sh = sc.make_shared_mats()
    col = sc.create_collection("DiChassis")
    ov_col = sc.create_collection("DiStateOverlay")
    is_light = theme in ("ivory", "whiteMonster")

    W, D, FH, BH = 0.248, 0.172, 0.012, 0.068
    FY = -D * 0.5

    bumper_mat = sc.make_pbr_mat(
        "DI_Bumper", (0.030, 0.033, 0.038) if is_light else (0.016, 0.018, 0.022),
        0.0, 0.84, specular=0.18, bump_scale=720, bump_strength=0.095)
    shell_mat = tm["body"] if theme != "darkMetal" else sc.make_pbr_mat(
        "DI_Shell", (0.055, 0.062, 0.080), 0.86, 0.28, anisotropic=0.65, brush_axis=(1, 14, 1))
    top_tex = TEX_DIR / ("dibox_top_light.png" if is_light else "dibox_top_dark.png")
    top_mat = sc.make_image_mat(
        "DI_Top", top_tex,
        metallic=0.12 if not is_light else 0.0,
        roughness=0.56 if not is_light else 0.78,
        specular=0.18 if not is_light else 0.12)
    front_mat = sc.make_image_mat("DI_FrontPlate", TEX_DIR / "dibox_front.png", metallic=0.25, roughness=0.40)
    recess_mat = sc.make_pbr_mat("DI_Recess", (0.016, 0.018, 0.022), 0.72, 0.46, ao_strength=0.60)
    hole_mat = sc.make_pbr_mat("DI_JackHole", (0.005, 0.005, 0.007), 0.0, 0.96, specular=0.04, ao_strength=0.0)
    led_green = sc.make_pbr_mat("DI_LedG", (0.02, 0.34, 0.08), 0.0, 0.06, coat_weight=1.0, coat_roughness=0.03,
                                emission_color=(0.04, 0.84, 0.20), emission_strength=1.25)
    led_amb = sc.make_pbr_mat("DI_LedA", (0.42, 0.14, 0.003), 0.0, 0.06, coat_weight=1.0, coat_roughness=0.03,
                              emission_color=(0.94, 0.36, 0.008), emission_strength=1.20)

    # 4 heavy beveled rubber isolation feet at z = 0.000
    for sx in (-1.0, 1.0):
        for sy in (-1.0, 1.0):
            sc.add_knurled_cylinder(f"DIFoot_{int(sx)}_{int(sy)}", 0.016, FH, ribs=24, rib_depth=0.00035,
                                    location=(sx * (W * 0.5 - 0.032), sy * (D * 0.5 - 0.028), FH * 0.5),
                                    bevel=0.0014, mat=sh["rubber"], col=col)

    # Rugged wrap-around steel chassis + ribbed protective bookend bumper cheeks
    di_core = sc.add_beveled_box("DICore", (W - 0.020, D - 0.010, BH), (0.0, 0.0, FH + BH * 0.5), bevel=0.0008, segments=2, mat=shell_mat, col=col)
    for sx in (-1.0, 1.0):
        bx = sx * (W * 0.5 - 0.007)
        sc.add_beveled_box(f"DIBumper_{int(sx)}", (0.016, D + 0.004, BH + 0.010), (bx, 0.0, FH + BH * 0.5 + 0.001),
                           bevel=0.0015, segments=2, mat=bumper_mat, col=col)
        for ri in range(4):
            ry = -0.042 + ri * 0.028
            sc.add_beveled_box(f"DIBumpRib_{int(sx)}_{ri}", (0.0025, 0.006, BH - 0.008),
                               (bx + sx * 0.0082, ry, FH + BH * 0.5 + 0.001), bevel=0.0008, mat=sh["rubber"], col=col)
        for sy in (-1.0, 1.0):
            sby = sy * (D * 0.5 - 0.018)
            sc.add_cylinder(f"DIBoltWash_{int(sx)}_{int(sy)}", 0.0042, 0.0008, (sx * (W * 0.5 + 0.0008), sby, FH + BH * 0.5),
                            rot=(0.0, sx * math.pi * 0.5, 0.0), segments=28, mat=sh["steel"], col=col)
            sc.add_hex_screw(f"DIBolt_{int(sx)}_{int(sy)}", (sx * (W * 0.5 + 0.0014), sby, FH + BH * 0.5),
                             radius=0.0028, height=0.0018, rot=(0.0, sx * math.pi * 0.5, 0.0), mat=sh["chrome"], col=col)

    # Recessed high-contrast silkscreen top plate + 4 corner Phillips screws
    sc.add_uv_plane("DITopPlate", W - 0.036, D - 0.022, (0.0, 0.0, FH + BH + 0.0005), mat=top_mat, col=col)
    for di_t, (sx, sy) in enumerate(((-1.0, -1.0), (-1.0, 1.0), (1.0, -1.0), (1.0, 1.0))):
        txb, tyb = sx * (W * 0.5 - 0.025), sy * (D * 0.5 - 0.018)
        sc.add_phillips_screw(f"DITopBolt_{int(sx)}_{int(sy)}", (txb, tyb, FH + BH + 0.0006),
                              radius=0.0021, height=0.0012, slot_angle=0.22 + di_t * 0.37, mat=sh["steel"], col=col)

    # Recessed front steel plate with crisp INPUT / THRU / PAD -15dB silkscreen + 4 corner Phillips screws
    di_front_recess = sc.add_beveled_box("DIFrontRecess", (W - 0.042, 0.008, BH - 0.016), (0.0, FY + 0.004, FH + BH * 0.50),
                                         bevel=0.0015, mat=recess_mat, col=col)
    di_front_face = sc.add_uv_plane("DIFrontFace", W - 0.048, BH - 0.020, (0.0, FY - 0.0004, FH + BH * 0.50),
                                    rot=(math.pi * 0.5, 0.0, 0.0), mat=front_mat, col=col)
    for di_f, (sx, sz) in enumerate(((-1.0, -1.0), (-1.0, 1.0), (1.0, -1.0), (1.0, 1.0))):
        fxb, fzb = sx * (W * 0.5 - 0.029), FH + BH * 0.50 + sz * 0.019
        sc.add_phillips_screw(f"DIFrontBolt_{int(sx)}_{int(sz)}", (fxb, FY - 0.0006, fzb),
                              radius=0.0019, height=0.0012, rot=(math.pi * 0.5, 0.0, 0.0),
                              slot_angle=0.30 + di_f * 0.41, mat=sh["chrome"], col=col)

    # REAL 15mm-deep hollow 1/4" TRS jacks cut right into the DI chassis with visible spring contact leaves!
    for tag, jx in (("IN", -0.068), ("THRU", 0.0)):
        jz = FH + BH * 0.56
        sc.add_hollow_trs_jack(f"Jack_{tag}", (jx, FY - 0.0004, jz), "-Y",
                               [di_front_face, di_front_recess, di_core], sh, col, scale=1.0)

    # PAD front toggle w/ tapered rounded-tip chrome bat, dress washer & guard shoulders
    di_bat_prof = [
        (0.0014, 0.000), (0.0015, 0.004), (0.0020, 0.010),
        (0.0022, 0.0135), (0.0018, 0.0150), (0.0009, 0.0158),
    ]
    sc.add_cylinder("PadWash", 0.0062, 0.0010, (0.066, FY - 0.0008, FH + BH * 0.56), rot=(math.pi * 0.5, 0.0, 0.0), segments=32, mat=sh["steel"], col=col)
    sc.add_cylinder("PadNut", 0.0048, 0.0052, (0.066, FY - 0.0032, FH + BH * 0.56), rot=(math.pi * 0.5, 0.0, 0.0), segments=6, bevel=0.0005, mat=sh["chrome"], col=col)
    pbat = sc.add_turned_lathe("PadBat", di_bat_prof, segments=28,
                               location=(0.066, FY - 0.0030, FH + BH * 0.56), mat=sh["chrome"], col=ov_col if state_overlay in (2, 3) else col, cap_top=True)
    pbat.rotation_euler = Euler((math.pi * 0.5 + (0.38 if state_overlay == 3 else -0.35), 0.0, 0.0))
    if state_overlay >= 0 and state_overlay not in (2, 3):
        pbat.hide_render = True
    for gs in (-0.010, 0.010):
        sc.add_beveled_box(f"PadGuard_{gs:.3f}", (0.0022, 0.009, 0.018), (0.066 + gs, FY - 0.0045, FH + BH * 0.56),
                           bevel=0.0006, mat=sh["black_metal"], col=col)

    # Top jewel dome LEDs cleanly centered ABOVE 48V PHANTOM & GND LIFT (+8.5mm clear!) + rounded GND toggle
    for tag, lx, lmat in (("Pwr", -0.048, led_green), ("Pad", 0.047, led_amb)):
        sc.add_knurled_cylinder(f"TopLedCollar_{tag}", 0.0060, 0.0034, ribs=24, rib_depth=0.00022,
                                location=(lx, 0.0135, FH + BH + 0.0019), bevel=0.0004, mat=sh["chrome"], col=col)
        bpy.ops.mesh.primitive_uv_sphere_add(segments=28, ring_count=16, radius=0.0038,
                                             location=(lx, 0.0135, FH + BH + 0.0032))
        ld = bpy.context.active_object
        ld.name = f"TopLed_{tag}"
        ld.scale = (1.0, 1.0, 0.72)
        for p in ld.data.polygons:
            p.use_smooth = True
        ld.data.materials.append(lmat)
        sc.link_obj(ld, col)
    # Top GND LIFT toggle shifted forward to y=-0.032 so GND LIFT text above it is 100% unobstructed in hero view!
    sc.add_cylinder("TopGndWash", 0.0064, 0.0009, (0.047, -0.032, FH + BH + 0.0010), segments=32, mat=sh["steel"], col=col)
    sc.add_cylinder("TopGndNut", 0.0050, 0.0048, (0.047, -0.032, FH + BH + 0.0032), segments=6, bevel=0.0005, mat=sh["chrome"], col=col)
    tbat = sc.add_turned_lathe("TopGndBat", di_bat_prof, segments=28,
                               location=(0.047, -0.032, FH + BH + 0.0030), mat=sh["chrome"], col=ov_col if state_overlay in (4, 5) else col, cap_top=True)
    # Positive X rotation tilts local +Z cleanly FORWARD (-Y, toward GND) — zero occlusion of GND LIFT label!
    tbat.rotation_euler = Euler((-0.28 if state_overlay == 5 else 0.30, 0.0, 0.0))
    if state_overlay >= 0 and state_overlay not in (4, 5):
        tbat.hide_render = True
    if state_overlay == -2:  # clean base render with BOTH moving toggle bats hidden
        pbat.hide_render = True
        tbat.hide_render = True

    if state_overlay == 0:
        _add_trs_plug_and_cable("DiInPlug", -0.068, FY - 0.0004, FH + BH * 0.56, sh, ov_col, curve_side=-1.0)
    elif state_overlay == 1:
        _add_trs_plug_and_cable("DiThruPlug", 0.0, FY - 0.0004, FH + BH * 0.56, sh, ov_col, curve_side=1.0)

    # Rear anodized DI output panel: BALANCED XLR OUT (male 3-pin) + LINK 1/4" TRS + GND lug!
    ry = (D - 0.010) * 0.5 + 0.0008
    rz = FH + BH * 0.50
    di_rear = sc.add_beveled_box("DIRearPlate", (0.204, 0.0032, 0.052), (0.0, ry, rz),
                                 bevel=0.0008, segments=2, mat=sh["black_metal"], col=col)
    di_rear_lbl = sc.add_rear_silkscreen("DIRearSilk", 0.200, 0.048, (0.0, ry + 0.00168, rz), TEX_DIR / "rear_dibox.png", col)
    d_tgts = [o for o in (di_rear_lbl, di_rear, di_core) if o is not None]
    sc.add_hollow_xlr_male("DIXlrOut", (-0.046, ry + 0.0018, rz), "+Y", d_tgts,
                           sh, recess_mat, col, scale=0.68)
    sc.add_hollow_trs_jack("DILinkOut", (0.026, ry + 0.0018, rz), "+Y", d_tgts, sh, col, scale=0.64)
    sc.add_gnd_thumbscrew("DIGnd", (0.072, ry + 0.0018, rz), "+Y", sh, col, scale=0.95)
    for sx in (-1.0, 1.0):
        for sz in (-1.0, 1.0):
            sc.add_hex_screw(f"DIRearScr_{int(sx)}_{int(sz)}", (sx * 0.094, ry + 0.0016, rz + sz * 0.019),
                             radius=0.0018, height=0.0012, rot=(-math.pi * 0.5, 0.0, 0.0), mat=sh["chrome"], col=col)

    rig, cam = _finish_studio(scene, (0.0, -0.005, FH + BH * 0.45), (0.20, -0.52, 0.255), 52.0, 0.72,
                              _theme_exposure(theme), True, 72)
    return scene, rig, cam, col, ov_col, {
        "leds": [(-0.048, 0.0135, FH + BH + 0.0036), (0.047, 0.0135, FH + BH + 0.0036)],
    }


# ===========================================================================
# 3. TRANSFORMER (Twin exposed Permalloy & Silicon-Steel open-frame cores)
# ===========================================================================
def _build_open_transformer(name, cx, cy, z0, bell_mat, core_mat, copper_mat, kraft_mat, cambric_mat, washer_mat, bolt_mat, col):
    w, d, h = 0.088, 0.072, 0.086
    base_top = z0 + 0.0055
    # Heavy stamped mounting flange + 4 stainless flat washers + brass anchor bolts
    sc.add_beveled_box(f"{name}_Base", (w + 0.018, d + 0.016, 0.0055), (cx, cy, z0 + 0.00275), bevel=0.0012, mat=bell_mat, col=col)
    for sx in (-1.0, 1.0):
        for sy in (-1.0, 1.0):
            bx, by = cx + sx * (w * 0.5 + 0.004), cy + sy * (d * 0.5 + 0.003)
            sc.add_cylinder(f"{name}_FootWash_{int(sx)}_{int(sy)}", 0.0040, 0.0008, (bx, by, base_top + 0.0004),
                            segments=48, mat=washer_mat, col=col)
            sc.add_hex_screw(f"{name}_FootBolt_{int(sx)}_{int(sy)}", (bx, by, base_top + 0.0009),
                             radius=0.0026, height=0.0020, mat=bolt_mat, col=col)

    # Real open-window E-I lamination core (full-width bottom/top yokes + open left/right side legs framing the coil!)
    lam_z0 = z0 + 0.008
    lam_step = 0.0042
    leg_w = 0.0112  # leaves inner open window [-0.0328 .. +0.0328] cleanly around bobbin (r=0.0322 -> zero clipping!)
    for i in range(16):
        lz = lam_z0 + i * lam_step
        if i <= 1 or i >= 14:
            sc.add_beveled_box(f"{name}_Lam_{i}", (w, d * 0.54, 0.0037), (cx, cy, lz), bevel=0.0004, mat=core_mat, col=col)
        else:
            for lsx in (-1.0, 1.0):
                sc.add_beveled_box(
                    f"{name}_Lam_{i}_{int(lsx)}",
                    (leg_w, d * 0.54, 0.0037),
                    (cx + lsx * (w * 0.5 - leg_w * 0.5), cy, lz),
                    bevel=0.0004, mat=core_mat, col=col,
                )

    # Solid core coil bobbin fitted strictly INSIDE real open E-I lamination window (flush contact on Lam_1/Lam_14!)
    coil_cy = cy
    coil_z = lam_z0 + 7.5 * lam_step
    coil_h = 0.0434
    # Black phenolic bobbin end cheeks (r=0.0322 < 0.0328 window half-width -> clean 0.6mm clearance, seated flush!)
    for bz in (coil_z - coil_h * 0.5 - 0.0019, coil_z + coil_h * 0.5 + 0.0019):
        sc.add_cylinder(f"{name}_BobCheek_{bz:.3f}", 0.0322, 0.0038, (cx, coil_cy, bz),
                        segments=64, bevel=0.0007, mat=bell_mat, col=col)
    # Dense varnished enameled copper winding cylinder + kraft-paper edge collars & center band
    sc.add_cylinder(f"{name}_CopperCoil", 0.0306, coil_h, (cx, coil_cy, coil_z),
                    segments=64, bevel=0.0020, mat=copper_mat, col=col)
    for k_tag, kz, kh in (("Mid", coil_z, 0.009), ("Bot", coil_z - coil_h * 0.5 + 0.0038, 0.0070), ("Top", coil_z + coil_h * 0.5 - 0.0038, 0.0055)):
        sc.add_cylinder(f"{name}_Kraft_{k_tag}", 0.0312, kh, (cx, coil_cy, kz),
                        segments=64, bevel=0.0005, mat=kraft_mat, col=col)

    # Top clamping yoke frame + 4 FULL-HEIGHT vertical brass tie-bolts with flat washers & flush hex nuts
    top_z = z0 + h - 0.006
    sc.add_beveled_box(f"{name}_TopClamp", (w + 0.006, d * 0.62, 0.011), (cx, cy, top_z),
                       bevel=0.0018, mat=bell_mat, col=col)
    for sx in (-1.0, 1.0):
        for sy in (-1.0, 1.0):
            tx = cx + sx * (w * 0.5 - 0.005)
            ty = cy + sy * (d * 0.24)
            sc.add_cylinder(f"{name}_TieRod_{int(sx)}_{int(sy)}", 0.0018, h - 0.008,
                            (tx, ty, z0 + h * 0.5 - 0.001), segments=12, mat=bolt_mat, col=col)
            sc.add_cylinder(f"{name}_TieWash_{int(sx)}_{int(sy)}", 0.0048, 0.0009,
                            (tx, ty, top_z + 0.0058), segments=20, mat=washer_mat, col=col)
            sc.add_hex_screw(f"{name}_TieNut_{int(sx)}_{int(sy)}",
                             (tx, ty, top_z + 0.0062), radius=0.0034, height=0.0026, mat=bolt_mat, col=col)

    # Authentic 4-terminal phenolic audio line-transformer board cleanly forward of bobbin cheek (zero clipping!)
    strip_y = cy - 0.0422
    lug_y = strip_y - 0.0048
    lug_z = z0 + 0.016
    lug_offsets = (-0.0165, -0.0055, 0.0055, 0.0165)

    sc.add_beveled_box(f"{name}_TermBrkt", (0.048, 0.010, 0.0035), (cx, strip_y + 0.0022, base_top + 0.00175),
                       bevel=0.0005, mat=bell_mat, col=col)
    sc.add_beveled_box(f"{name}_TermStrip", (0.046, 0.0052, 0.0175), (cx, strip_y, base_top + 0.012),
                       bevel=0.0009, mat=bell_mat, col=col)
    for gs in (-1.0, 1.0):
        sc.add_beveled_box(f"{name}_TermGus_{int(gs)}", (0.0024, 0.0062, 0.0135),
                           (cx + gs * 0.0215, strip_y + 0.0042, base_top + 0.0095),
                           bevel=0.0004, mat=bell_mat, col=col)
    for ti, off in enumerate(lug_offsets):
        # Softly curved varnished fiberglass/cambric insulating sleeving exiting the lower taped coil collar!
        x_exit = cx + off * 0.88
        sc.add_swept_tube(
            f"{name}_CambricTap_{ti}",
            [
                (x_exit, cy - 0.0310, lug_z - 0.0025),
                (cx + off * 0.96, cy - 0.0338, lug_z - 0.0008),
                (cx + off, strip_y + 0.0020, lug_z),
            ],
            0.00105, mat=cambric_mat, col=col)
        sc.add_cylinder(f"{name}_Lug_{ti}", 0.0018, 0.0072, (cx + off, lug_y + 0.0010, lug_z),
                        rot=(math.pi * 0.5, 0.0, 0.0), segments=28, bevel=0.0003, mat=bolt_mat, col=col)
        sc.add_cylinder(f"{name}_LugNut_{ti}", 0.0027, 0.0019, (cx + off, strip_y - 0.0033, lug_z),
                        rot=(math.pi * 0.5, 0.0, 0.0), segments=6, bevel=0.00022, mat=bolt_mat, col=col)


def _make_braided_cloth_wire_mat(name: str, base_rgb: tuple[float, float, float]) -> bpy.types.Material:
    """Authentic vintage woven cloth-braided audio hookup wire shader using ±45° UV basketweave
    bump + thread-valley shading + cotton fabric grazing sheen (zero silicone/plastic gloss)."""
    mat = bpy.data.materials.new(name=name)
    mat.use_nodes = True
    nt = mat.node_tree
    nt.nodes.clear()

    out = nt.nodes.new("ShaderNodeOutputMaterial")
    bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
    nt.links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])

    tc = nt.nodes.new("ShaderNodeTexCoord")

    # Normalize curve UV aspect ratio (wire length ~38mm vs circumference ~6.6mm -> ~5.6:1)
    map_base = nt.nodes.new("ShaderNodeMapping")
    map_base.inputs["Scale"].default_value = (5.6, 1.0, 1.0)
    nt.links.new(tc.outputs["UV"], map_base.inputs["Vector"])

    # +45° and -45° diagonal woven cotton braid strands
    map_a = nt.nodes.new("ShaderNodeMapping")
    map_a.inputs["Rotation"].default_value = (0.0, 0.0, math.radians(45.0))
    nt.links.new(map_base.outputs["Vector"], map_a.inputs["Vector"])

    wave_a = nt.nodes.new("ShaderNodeTexWave")
    wave_a.wave_type = "BANDS"
    wave_a.bands_direction = "X"
    wave_a.wave_profile = "SIN"
    wave_a.inputs["Scale"].default_value = 7.6
    wave_a.inputs["Distortion"].default_value = 0.16
    wave_a.inputs["Detail"].default_value = 2.0
    nt.links.new(map_a.outputs["Vector"], wave_a.inputs["Vector"])

    map_b = nt.nodes.new("ShaderNodeMapping")
    map_b.inputs["Rotation"].default_value = (0.0, 0.0, math.radians(-45.0))
    nt.links.new(map_base.outputs["Vector"], map_b.inputs["Vector"])

    wave_b = nt.nodes.new("ShaderNodeTexWave")
    wave_b.wave_type = "BANDS"
    wave_b.bands_direction = "X"
    wave_b.wave_profile = "SIN"
    wave_b.inputs["Scale"].default_value = 7.6
    wave_b.inputs["Distortion"].default_value = 0.16
    wave_b.inputs["Detail"].default_value = 2.0
    nt.links.new(map_b.outputs["Vector"], wave_b.inputs["Vector"])

    # Combine orthogonal weaves into raised diamond braid height (over-under fabric pattern)
    w_max = nt.nodes.new("ShaderNodeMath")
    w_max.operation = "MAXIMUM"
    nt.links.new(wave_a.outputs["Fac"], w_max.inputs[0])
    nt.links.new(wave_b.outputs["Fac"], w_max.inputs[1])

    w_mul = nt.nodes.new("ShaderNodeMath")
    w_mul.operation = "MULTIPLY"
    nt.links.new(wave_a.outputs["Fac"], w_mul.inputs[0])
    nt.links.new(wave_b.outputs["Fac"], w_mul.inputs[1])

    weave_mix = nt.nodes.new("ShaderNodeMix")
    weave_mix.data_type = "FLOAT"
    weave_mix.inputs["Factor"].default_value = 0.35
    nt.links.new(w_max.outputs["Value"], weave_mix.inputs["A"])
    nt.links.new(w_mul.outputs["Value"], weave_mix.inputs["B"])

    # Fine cotton fuzz fiber micro-noise layered into weave height
    fuzz = nt.nodes.new("ShaderNodeTexNoise")
    fuzz.inputs["Scale"].default_value = 165.0
    fuzz.inputs["Detail"].default_value = 8.0
    fuzz.inputs["Roughness"].default_value = 0.65
    nt.links.new(map_base.outputs["Vector"], fuzz.inputs["Vector"])

    height_mix = nt.nodes.new("ShaderNodeMix")
    height_mix.data_type = "FLOAT"
    height_mix.inputs["Factor"].default_value = 0.18
    nt.links.new(weave_mix.outputs["Result"], height_mix.inputs["A"])
    nt.links.new(fuzz.outputs["Fac"], height_mix.inputs["B"])

    # Color variation: darker weave valleys, warm lit thread crowns
    r, g, b = base_rgb
    col_mix = nt.nodes.new("ShaderNodeMix")
    col_mix.data_type = "RGBA"
    col_mix.inputs["A"].default_value = (r * 0.66, g * 0.66, b * 0.66, 1.0)
    col_mix.inputs["B"].default_value = (min(1.0, r * 1.12), min(1.0, g * 1.12), min(1.0, b * 1.12), 1.0)
    nt.links.new(height_mix.outputs["Result"], col_mix.inputs["Factor"])
    nt.links.new(col_mix.outputs["Result"], bsdf.inputs["Base Color"])

    # Matte cotton roughness + zero silicone specular + authentic textile sheen
    rough_map = nt.nodes.new("ShaderNodeMapRange")
    rough_map.inputs["From Min"].default_value = 0.0
    rough_map.inputs["From Max"].default_value = 1.0
    rough_map.inputs["To Min"].default_value = 0.92
    rough_map.inputs["To Max"].default_value = 0.78
    nt.links.new(height_mix.outputs["Result"], rough_map.inputs["Value"])
    nt.links.new(rough_map.outputs["Result"], bsdf.inputs["Roughness"])

    sc.set_bsdf_input(bsdf, "Metallic", 0.0)
    sc.set_bsdf_input(bsdf, "Specular IOR Level", 0.12)
    sc.set_bsdf_input(bsdf, "Sheen Weight", 0.24)
    sc.set_bsdf_input(bsdf, "Sheen Roughness", 0.62)
    sc.set_bsdf_input(bsdf, "Sheen Tint", (min(1.0, r * 0.78 + 0.14), min(1.0, g * 0.78 + 0.14), min(1.0, b * 0.78 + 0.14), 1.0))

    bump = nt.nodes.new("ShaderNodeBump")
    bump.inputs["Strength"].default_value = 0.26
    bump.inputs["Distance"].default_value = 0.00014
    nt.links.new(height_mix.outputs["Result"], bump.inputs["Height"])
    nt.links.new(bump.outputs["Normal"], bsdf.inputs["Normal"])
    return mat


def _add_tapered_shrink_and_wire(
    name: str,
    lx: float,
    gx: float,
    gy: float,
    z0: float,
    shrink_back_y: float,
    z_start: float,
    r_back: float,
    wire_r: float,
    side_sign: float,
    shrink_mat,
    wire_mat,
    col,
):
    """Builds a single-piece seamless 64-segment S-curved lathe heat-shrink boot hugging
    from the lug smoothly onto the braided cloth wire, plus a high-resolution 6-point
    tangent-locked cloth wire diving dead-center 18 mm deep into the rubber grommet bore."""
    boot_len = 0.0062
    r_front = wire_r + 0.00016

    # Smooth cosine S-curve heat-shrink profile (y_offset along -Y, radius) — zero creases/facets!
    profile = [
        (0.0000, r_back * 0.72),
        (0.0001, r_back - 0.00014),
        (0.0004, r_back),
        (0.0026, r_back),
    ]
    n_trans = 12
    for k in range(1, n_trans + 1):
        t = k / float(n_trans)
        s = 0.5 - 0.5 * math.cos(math.pi * t)  # C1-smooth heat-shrink S-curve
        y_off = 0.0026 + t * 0.0026
        rad = r_back * (1.0 - s) + r_front * s
        profile.append((y_off, rad))
    profile.extend([
        (0.00595, r_front),
        (0.00615, r_front - 0.00010),
        (boot_len, wire_r - 0.00004),
    ])

    segs = 64
    bm = bmesh.new()
    rings = []
    for y_off, rad in profile:
        ring = []
        for si in range(segs):
            ang = 2.0 * math.pi * si / segs
            v = bm.verts.new((math.cos(ang) * rad, -y_off, math.sin(ang) * rad))
            ring.append(v)
        rings.append(ring)
    for ri in range(len(rings) - 1):
        r0, r1 = rings[ri], rings[ri + 1]
        for si in range(segs):
            sn = (si + 1) % segs
            bm.faces.new((r0[si], r0[sn], r1[sn], r1[si]))
    bm.faces.new(rings[0][::-1])
    bm.faces.new(rings[-1])
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)

    mdata = bpy.data.meshes.new(f"{name}_ShrinkBoot")
    bm.to_mesh(mdata)
    bm.free()
    boot_obj = bpy.data.objects.new(f"{name}_ShrinkBoot", mdata)
    boot_obj.location = (lx, shrink_back_y, z_start)
    sc.smooth_shade(boot_obj, angle_deg=None)
    boot_obj.data.materials.append(shrink_mat)
    sc.link_obj(boot_obj, col)

    y_exit = shrink_back_y - boot_len + 0.0003
    gx_wire = gx + side_sign * (wire_r + 0.00016)
    dy = y_exit - gy

    # 6-point cubic NURBS: horizontal exit out of seamless shrink boot -> smooth arch ->
    # 3 collinear vertical points (p3, p4, p5) locking wire DEAD-CENTER through grommet bore & 18 mm deep!
    pts = [
        (lx, y_exit + 0.0020, z_start),
        (lx, y_exit - dy * 0.25, z_start),
        (gx_wire, gy + dy * 0.20, z_start - (z_start - z0) * 0.10),
        (gx_wire, gy, z0 + 0.0085),
        (gx_wire, gy, z0 + 0.0018),
        (gx_wire, gy, z0 - 0.0180),
    ]
    wire_obj = sc.add_swept_tube(f"{name}_Wire", pts, wire_r, bevel_res=20, resolution_u=40, mat=wire_mat, col=col)
    return wire_obj


def _add_xfmr_wired_terminals(
    name: str,
    cx: float,
    strip_y: float,
    z0: float,
    lug_z: float,
    bell_mat,
    bolt_mat,
    shrink_mat,
    wire_mats,
    col,
    include_board: bool = True,
    board_back_y: float | None = None,
    wire_r: float = 0.00105,
):
    """Authentic 4-lug audio transformer terminal board + tapered heat-shrink boots
    + braided cloth leads diving straight dead-center into both chassis rubber grommet bores."""
    lug_offsets = (-0.0165, -0.0055, 0.0055, 0.0165)
    grom_offsets = (-0.0110, -0.0110, 0.0110, 0.0110)
    lug_y = strip_y - 0.0044

    if include_board:
        base_top = z0 + 0.0055
        back_y = board_back_y if board_back_y is not None else (strip_y + 0.010)
        brkt_d = max(0.008, back_y - strip_y + 0.004)
        sc.add_beveled_box(f"{name}_TermBrkt", (0.046, brkt_d, 0.0032),
                           (cx, strip_y + brkt_d * 0.5 - 0.002, base_top + 0.0016),
                           bevel=0.0005, mat=bell_mat, col=col)
        sc.add_beveled_box(f"{name}_TermStrip", (0.046, 0.0052, 0.0165),
                           (cx, strip_y, lug_z),
                           bevel=0.0008, mat=bell_mat, col=col)
        for gs in (-1.0, 1.0):
            sc.add_beveled_box(f"{name}_TermGus_{int(gs)}", (0.0022, brkt_d * 0.72, 0.013),
                               (cx + gs * 0.0215, strip_y + brkt_d * 0.36, lug_z - 0.0015),
                               bevel=0.0004, mat=bell_mat, col=col)

    gy = -0.044
    for ti, (off_x, g_off, wmat) in enumerate(zip(lug_offsets, grom_offsets, wire_mats)):
        lx = cx + off_x
        gx = cx + g_off
        side_sign = -1.0 if (ti % 2 == 0) else 1.0
        if include_board:
            sc.add_cylinder(f"{name}_Lug_{ti}", 0.00165, 0.0066, (lx, lug_y + 0.0012, lug_z),
                            rot=(math.pi * 0.5, 0.0, 0.0), segments=28, bevel=0.0003, mat=bolt_mat, col=col)
            sc.add_cylinder(f"{name}_LugNut_{ti}", 0.0025, 0.0018, (lx, strip_y - 0.0031, lug_z),
                            rot=(math.pi * 0.5, 0.0, 0.0), segments=6, bevel=0.00022, mat=bolt_mat, col=col)
            shrink_back_y = strip_y - 0.0039
            r_back = 0.00195
        else:
            shrink_back_y = strip_y - 0.0014
            r_back = 0.00172

        _add_tapered_shrink_and_wire(
            f"{name}_L{ti}", lx, gx, gy, z0, shrink_back_y, lug_z,
            r_back, wire_r, side_sign, shrink_mat, wmat, col)


def _build_jensen_can_xfmr(name, cx, cy, z0, can_mat, ring_mat, bell_mat, shrink_mat, wire_mats, bolt_mat, col):
    """0: Jensen JT-11P — spun Mu-Metal cylindrical shield can w/ bolted flange, stepped crimp
    bezel, top identification boss, phenolic 4-lug terminal block & cleanly dressed cloth leads."""
    sc.add_cylinder(f"{name}_BaseRing", 0.038, 0.0055, (cx, cy, z0 + 0.00275), segments=64, bevel=0.0009, mat=ring_mat, col=col)
    for bi, ang_deg in enumerate((-26.0, 26.0, 154.0, -154.0)):
        ang = math.radians(ang_deg)
        bx = cx + math.cos(ang) * 0.0338
        by = cy + math.sin(ang) * 0.0338
        sc.add_cylinder(f"{name}_Wash_{bi}", 0.0034, 0.0007, (bx, by, z0 + 0.0058), segments=20, mat=ring_mat, col=col)
        sc.add_hex_screw(f"{name}_Clamp_{bi}", (bx, by, z0 + 0.0063), radius=0.0021, height=0.0018, mat=bolt_mat, col=col)
    # Main lathe-turned Mu-Metal shield can + lower clamp collar + top double-rolled crimp lip
    sc.add_cylinder(f"{name}_ClampBand", 0.0314, 0.011, (cx, cy, z0 + 0.012), segments=64, bevel=0.0007, mat=bell_mat, col=col)
    sc.add_cylinder(f"{name}_Can", 0.030, 0.072, (cx, cy, z0 + 0.044), segments=64, bevel=0.0014, mat=can_mat, col=col)
    sc.add_cylinder(f"{name}_CrimpRim", 0.0318, 0.0055, (cx, cy, z0 + 0.080), segments=64, bevel=0.0011, mat=ring_mat, col=col)
    sc.add_cylinder(f"{name}_TopCap", 0.0278, 0.0032, (cx, cy, z0 + 0.0824), segments=64, bevel=0.0008, mat=can_mat, col=col)
    sc.add_cylinder(f"{name}_TopBoss", 0.0120, 0.0016, (cx, cy, z0 + 0.0842), segments=48, bevel=0.0004, mat=ring_mat, col=col)
    j_dec = TEX_DIR / "xfmr_jensen_decal.png"
    if j_dec.exists():
        sc.add_label_band_cylinder(f"{name}_Decal", 0.03018, 0.044, (cx, cy, z0 + 0.052),
                                   sc.make_image_mat(f"{name}_DecalM", j_dec, roughness=0.32, use_alpha=True), col=col)
    # Proper front phenolic 4-lug solder terminal strip mounted cleanly in front of can -> grommets
    _add_xfmr_wired_terminals(
        name, cx, cy - 0.0340, z0, z0 + 0.0155,
        bell_mat, bolt_mat, shrink_mat, wire_mats, col,
        include_board=True, board_back_y=cy - 0.0260,
    )


def _build_cinemag_potted_xfmr(name, cx, cy, z0, body_mat, cap_mat, bolt_mat, shrink_mat, wire_mats, col):
    """1: Cinemag CM-7510 — tall matte-black rectangular potted steel can w/ chamfered mounting
    flange, stepped lid, corner hex bolts, front 4-lug phenolic terminal block & clean leads."""
    w, d, h = 0.074, 0.064, 0.092
    sc.add_beveled_box(f"{name}_Flange", (w + 0.018, d + 0.018, 0.0052), (cx, cy, z0 + 0.0026), bevel=0.0009, segments=2, mat=body_mat, col=col)
    sc.add_beveled_box(f"{name}_Body", (w, d, h - 0.012), (cx, cy, z0 + 0.0052 + (h - 0.012) * 0.5), bevel=0.0014, segments=2, mat=body_mat, col=col)
    # Subtle stepped waist groove + brushed steel top potting lid w/ 4 corner bolts
    sc.add_beveled_box(f"{name}_LidGasket", (w + 0.0015, d + 0.0015, 0.0022), (cx, cy, z0 + h - 0.0082), bevel=0.0004, mat=bolt_mat, col=col)
    sc.add_beveled_box(f"{name}_Cap", (w + 0.003, d + 0.003, 0.0072), (cx, cy, z0 + h - 0.0036), bevel=0.0010, segments=2, mat=cap_mat, col=col)
    for sx in (-1.0, 1.0):
        for sy in (-1.0, 1.0):
            sc.add_hex_screw(f"{name}_TopScr_{int(sx)}_{int(sy)}",
                             (cx + sx * (w * 0.5 - 0.008), cy + sy * (d * 0.5 - 0.008), z0 + h + 0.0003),
                             radius=0.0022, height=0.0016, mat=bolt_mat, col=col)
            sc.add_cylinder(f"{name}_FtWash_{int(sx)}_{int(sy)}", 0.0036, 0.0007,
                            (cx + sx * (w * 0.5 + 0.0045), cy + sy * (d * 0.5 + 0.0045), z0 + 0.0054), segments=20, mat=cap_mat, col=col)
            sc.add_hex_screw(f"{name}_FtScr_{int(sx)}_{int(sy)}",
                             (cx + sx * (w * 0.5 + 0.0045), cy + sy * (d * 0.5 + 0.0045), z0 + 0.0059),
                             radius=0.0021, height=0.0016, mat=bolt_mat, col=col)
    c_dec = TEX_DIR / "xfmr_cinemag_decal.png"
    if c_dec.exists():
        sc.add_uv_plane(f"{name}_Decal", 0.054, 0.054, (cx, cy - d * 0.5 - 0.00022, z0 + 0.055),
                        rot=(math.pi * 0.5, 0.0, 0.0),
                        mat=sc.make_image_mat(f"{name}_DecalM", c_dec, roughness=0.38, use_alpha=True), col=col)
    _add_xfmr_wired_terminals(
        name, cx, cy - d * 0.5 - 0.0045, z0, z0 + 0.0155,
        body_mat, bolt_mat, shrink_mat, wire_mats, col,
        include_board=True, board_back_y=cy - d * 0.5 + 0.002,
    )


def _build_oep_pcb_xfmr(name, cx, cy, z0, core_mat, mylar_mat, pcb_mat, pin_mat, bell_mat, shrink_mat, wire_mats, col):
    """3: OEP A262 — compact Mu-Metal & yellow-Mylar shielded audio transformer on dark FR-4
    adapter PCB w/ brass hex standoffs, solder cones, 4 aligned turret posts & curved cloth leads."""
    sc.add_beveled_box(f"{name}_PCB", (0.092, 0.072, 0.0030), (cx, cy, z0 + 0.0060), bevel=0.0005, mat=pcb_mat, col=col)
    solder_mat = sc.make_pbr_mat(f"{name}_Solder", (0.86, 0.87, 0.89), 1.0, 0.14)
    for sx in (-1.0, 1.0):
        for sy in (-1.0, 1.0):
            sc.add_cylinder(f"{name}_Standoff_{int(sx)}_{int(sy)}", 0.0034, 0.0046,
                            (cx + sx * 0.038, cy + sy * 0.028, z0 + 0.0023), segments=6, mat=pin_mat, col=col)
            sc.add_hex_screw(f"{name}_PcbScr_{int(sx)}_{int(sy)}",
                             (cx + sx * 0.038, cy + sy * 0.028, z0 + 0.0078), radius=0.0021, height=0.0014, mat=pin_mat, col=col)
    # Dark bobbin seating base + stacked ferrite E-core legs visible on left/right of layered yellow-Mylar coil bobbin!
    sc.add_beveled_box(f"{name}_BobbinFoot", (0.064, 0.044, 0.0030), (cx, cy + 0.002, z0 + 0.0088), bevel=0.0004, mat=bell_mat, col=col)
    for i in range(9):
        sc.add_beveled_box(f"{name}_CoreLam_{i}", (0.068, 0.032, 0.0038), (cx, cy + 0.002, z0 + 0.011 + i * 0.0044),
                           bevel=0.00035, mat=core_mat, col=col)
    # Dark phenolic bobbin cheek flanges + glossy amber-gold Kapton/Mylar coil winding + black steel retaining saddle strap
    sc.add_beveled_box(f"{name}_BobbinBot", (0.056, 0.051, 0.0028), (cx, cy + 0.002, z0 + 0.0094), bevel=0.0004, mat=bell_mat, col=col)
    sc.add_beveled_box(f"{name}_BobbinTop", (0.056, 0.051, 0.0026), (cx, cy + 0.002, z0 + 0.0496), bevel=0.0004, mat=bell_mat, col=col)
    sc.add_beveled_box(f"{name}_Mylar", (0.052, 0.048, 0.038), (cx, cy + 0.002, z0 + 0.0295), bevel=0.0014, segments=2, mat=mylar_mat, col=col)
    for bz in (z0 + 0.017, z0 + 0.0295, z0 + 0.042):
        sc.add_beveled_box(f"{name}_MylarBand_{bz:.3f}", (0.0530, 0.0490, 0.0020), (cx, cy + 0.002, bz), bevel=0.0003, mat=mylar_mat, col=col)
    sc.add_beveled_box(f"{name}_ShieldStrap", (0.072, 0.014, 0.046), (cx, cy + 0.002, z0 + 0.0305), bevel=0.0007, segments=2, mat=bell_mat, col=col)
    # 4 front brass turret terminals EXACTLY aligned to wire offsets (-0.0165, -0.0055, +0.0055, +0.0165) w/ solder cones!
    turret_y = cy - 0.0290
    for ti, ox in enumerate((-0.0165, -0.0055, 0.0055, 0.0165)):
        px = cx + ox
        sc.add_cylinder(f"{name}_TurretPad_{ti}", 0.0026, 0.0006, (px, turret_y, z0 + 0.0077), segments=20, mat=pin_mat, col=col)
        sc.add_solder_cone(f"{name}_TurretSol_{ti}", (px, turret_y, z0 + 0.0079), 0.0022, 0.0012, 0.0018, solder_mat, col)
        sc.add_cylinder(f"{name}_TurretPost_{ti}", 0.0014, 0.0078, (px, turret_y, z0 + 0.0114), segments=16, bevel=0.00025, mat=pin_mat, col=col)
        sc.add_cylinder(f"{name}_TurretCap_{ti}", 0.0019, 0.0014, (px, turret_y, z0 + 0.0148), segments=16, bevel=0.00025, mat=pin_mat, col=col)
        sc.add_cylinder(f"{name}_TurretJoint_{ti}", 0.00155, 0.0024, (px, turret_y - 0.0010, z0 + 0.0138),
                        rot=(math.pi * 0.5, 0.0, 0.0), segments=14, bevel=0.0003, mat=solder_mat, col=col)
    # Rear PCB pins + solder cones
    for ti, ox in enumerate((-0.0165, -0.0055, 0.0055, 0.0165)):
        sc.add_solder_cone(f"{name}_RearSol_{ti}", (cx + ox, cy + 0.0295, z0 + 0.0077), 0.0020, 0.0010, 0.0015, solder_mat, col)
        sc.add_cylinder(f"{name}_RearPin_{ti}", 0.0012, 0.0055, (cx + ox, cy + 0.0295, z0 + 0.0102), segments=12, mat=pin_mat, col=col)
    _add_xfmr_wired_terminals(
        name, cx, turret_y, z0, z0 + 0.0138,
        bell_mat, pin_mat, shrink_mat, wire_mats, col,
        include_board=False, wire_r=0.00100,
    )


def _build_sowter_vintage_xfmr(name, cx, cy, z0, bell_mat, core_mat, bolt_mat, term_mat, shrink_mat, wire_mats, col):
    """4: Sowter 4381 — vintage champagne-brass cast end-bells clamping a real stacked
    lamination core w/ full-height brass tie-rods, front 4-lug terminal board & clean cloth leads."""
    w, d, h = 0.082, 0.068, 0.086
    sc.add_beveled_box(f"{name}_Flange", (w + 0.016, d + 0.016, 0.0052), (cx, cy, z0 + 0.0026), bevel=0.0009, segments=2, mat=bell_mat, col=col)
    # Real 10-plate stacked lamination core clamping solidly into BOTH BellBot and BellTop (zero air gap!)
    for i in range(10):
        lz = z0 + 0.0265 + i * 0.0043
        sc.add_beveled_box(f"{name}_CoreLam_{i}", (w - 0.003, d - 0.004, 0.0038), (cx, cy, lz), bevel=0.0004, mat=core_mat, col=col)
    sc.add_beveled_box(f"{name}_BellBot", (w, d, 0.021), (cx, cy, z0 + 0.0052 + 0.0105), bevel=0.0018, segments=2, mat=bell_mat, col=col)
    sc.add_beveled_box(f"{name}_BellTop", (w, d, 0.022), (cx, cy, z0 + h - 0.011), bevel=0.0022, segments=2, mat=bell_mat, col=col)
    for sx in (-1.0, 1.0):
        for sy in (-1.0, 1.0):
            sc.add_cylinder(f"{name}_TieRod_{int(sx)}_{int(sy)}", 0.0019, h - 0.004,
                            (cx + sx * (w * 0.5 - 0.006), cy + sy * (d * 0.5 - 0.006), z0 + h * 0.5), segments=12, mat=bolt_mat, col=col)
            sc.add_cylinder(f"{name}_TieWash_{int(sx)}_{int(sy)}", 0.0046, 0.0009,
                            (cx + sx * (w * 0.5 - 0.006), cy + sy * (d * 0.5 - 0.006), z0 + h + 0.0002), segments=20, mat=core_mat, col=col)
            sc.add_hex_screw(f"{name}_TieNut_{int(sx)}_{int(sy)}",
                             (cx + sx * (w * 0.5 - 0.006), cy + sy * (d * 0.5 - 0.006), z0 + h + 0.0010), radius=0.0032, height=0.0026, mat=bolt_mat, col=col)
            sc.add_hex_screw(f"{name}_FtBolt_{int(sx)}_{int(sy)}",
                             (cx + sx * (w * 0.5 + 0.004), cy + sy * (d * 0.5 + 0.004), z0 + 0.0055), radius=0.0024, height=0.0018, mat=bolt_mat, col=col)
    s_dec = TEX_DIR / "xfmr_sowter_decal.png"
    if s_dec.exists():
        sc.add_uv_plane(f"{name}_Decal", 0.056, 0.048, (cx, cy, z0 + h + 0.00022),
                        mat=sc.make_image_mat(f"{name}_DecalM", s_dec, roughness=0.34, use_alpha=True), col=col)
    _add_xfmr_wired_terminals(
        name, cx, cy - d * 0.5 - 0.0045, z0, z0 + 0.0155,
        term_mat, bolt_mat, shrink_mat, wire_mats, col,
        include_board=True, board_back_y=cy - d * 0.5 + 0.002,
    )


def build_transformer(theme: str, model_idx: int = 2):
    sc.clear_scene()
    scene = bpy.context.scene
    tm = sc.make_theme_materials(theme)
    sh = sc.make_shared_mats()
    col = sc.create_collection("XfChassis")
    mdl_col = sc.create_collection("XfModels")
    is_light = theme in ("ivory", "whiteMonster")

    W, D, FH, BH = 0.340, 0.256, 0.016, 0.066
    FY = -D * 0.5
    TZ = FH + BH

    cheek_mat = sc.make_walnut_mat("Xf_Walnut", 0.96) if theme in ("user", "ivory") else tm["trim"]
    deck_mat = sc.make_pbr_mat(
        "Xf_Deck", (0.68, 0.70, 0.74) if theme not in ("darkMetal", "charcoal") else (0.20, 0.22, 0.26),
        0.92, 0.24, anisotropic=0.62, brush_axis=(1, 14, 1), ao_strength=0.48)
    core_mat = sc.make_pbr_mat(
        "Xf_Steel", (0.24, 0.26, 0.30), 0.94, 0.30, anisotropic=0.58, brush_axis=(14, 1, 1), ao_strength=0.62)
    perm_mat = sc.make_pbr_mat(
        "Xf_Permalloy", (0.62, 0.60, 0.56), 1.0, 0.22, anisotropic=0.65, brush_axis=(14, 1, 1), ao_strength=0.55)
    copper_mat = sc.make_copper_winding_mat("Xf_CopperCoil", (0.76, 0.24, 0.06))
    kraft_mat = sc.make_pbr_mat("Xf_Kraft", (0.56, 0.36, 0.12), 0.0, 0.54, coat_weight=0.22, coat_roughness=0.28, bump_scale=380, bump_strength=0.045)
    cambric_mat = sc.make_pbr_mat("Xf_Cambric", (0.64, 0.46, 0.22), 0.0, 0.58, coat_weight=0.18, bump_scale=780, bump_strength=0.10)
    bell_mat = sc.make_pbr_mat("Xf_Bell", (0.042, 0.044, 0.052), 0.76, 0.42, bump_scale=620, bump_strength=0.06, ao_strength=0.58)
    recess_mat = sc.make_pbr_mat("Xf_Recess", (0.018, 0.020, 0.026), 0.75, 0.46)
    vu_mat = sc.make_image_mat("Xf_VU", TEX_DIR / "amp_vu_dial.png", roughness=0.36, emission_strength=0.32)
    vu_glass = sc.make_arch_glass("Xf_VUGlass", roughness=0.035, max_refl=0.09)
    badge_mat = sc.make_image_mat("Xf_Badge", TEX_DIR / "xfmr_badge.png", metallic=0.82, roughness=0.28, engraved_bump=0.18)
    face_tex = TEX_DIR / ("xfmr_face_light.png" if is_light else "xfmr_face_dark.png")
    face_mat = sc.make_image_mat(
        "Xf_Face", face_tex,
        metallic=0.32 if not is_light else 0.0,
        roughness=0.34 if not is_light else 0.74,
        specular=0.14 if is_light else None)
    wire_r = _make_braided_cloth_wire_mat("Xf_WireR", (0.30, 0.024, 0.018))
    wire_k = _make_braided_cloth_wire_mat("Xf_WireK", (0.018, 0.020, 0.025))
    wire_b = _make_braided_cloth_wire_mat("Xf_WireB", (0.026, 0.068, 0.23))
    wire_w = _make_braided_cloth_wire_mat("Xf_WireW", (0.58, 0.50, 0.36))
    shrink_mat = sc.make_pbr_mat("Xf_HeatShrink", (0.014, 0.014, 0.017), 0.0, 0.36, specular=0.35)

    for sx in (-1.0, 1.0):
        for sy in (-1.0, 1.0):
            fx, fy = sx * (W * 0.5 - 0.048), sy * (D * 0.5 - 0.034)
            sc.add_knurled_cylinder(f"XfFootR_{int(sx)}_{int(sy)}", 0.018, FH * 0.52, ribs=28, rib_depth=0.00035,
                                    location=(fx, fy, FH * 0.26), bevel=0.0014, mat=sh["rubber"], col=col)
            sc.add_cylinder(f"XfFootB_{int(sx)}_{int(sy)}", 0.020, FH * 0.48, (fx, fy, FH * 0.76), segments=48, bevel=0.0012, mat=sh["brass"], col=col)

    xf_body = sc.add_beveled_box("XfBody", (W - 0.032, D - 0.006, BH), (0.0, 0.0, FH + BH * 0.5), bevel=0.0008, segments=2, mat=sh["black_metal"], col=col)
    xf_top_deck = sc.add_beveled_box("XfTopDeck", (W - 0.040, D - 0.016, 0.006), (0.0, 0.0, TZ - 0.002), bevel=0.0006, segments=2, mat=deck_mat, col=col)
    for sx in (-1.0, 1.0):
        xf_cheek = sc.add_beveled_box(f"XfCheek_{int(sx)}", (0.020, D, BH + 0.004), (sx * (W * 0.5 - 0.010), 0.0, FH + BH * 0.5),
                                      bevel=0.0009, segments=2, mat=cheek_mat, col=col)
        sc.cut_recessed_side_vents(
            xf_cheek, sx, W * 0.5, 0.01, FH + BH * 0.5,
            count=4, slot_len=0.104, slot_h=0.0042, spacing=0.0098, depth=0.0038, col=col,
        )

    # Center solid-backed brass nameplate pedestal (zero floating plane!) + 4 real 3D corner rivets!
    sc.add_beveled_box("XfPlinth", (0.056, 0.026, 0.020), (0.0, -0.058, TZ + 0.010), bevel=0.0009, segments=2, mat=bell_mat, col=col)
    sc.add_beveled_box("XfBadgePlate", (0.049, 0.0014, 0.0160), (0.0, -0.0713, TZ + 0.010), bevel=0.0004, mat=sh["brass"], col=col)
    sc.add_uv_plane("XfBadge", 0.048, 0.0152, (0.0, -0.07206, TZ + 0.010), rot=(math.pi * 0.5, 0.0, 0.0), mat=badge_mat, col=col)
    for rx_s in (-1.0, 1.0):
        for rz_s in (-1.0, 1.0):
            rx = rx_s * (0.5 - 38.0 / 632.0) * 0.048
            rz = rz_s * (0.5 - 36.0 / 200.0) * 0.0152
            sc.add_cylinder(f"XfBadgeRiv_{int(rx_s)}_{int(rz_s)}", 0.00078, 0.0007,
                            (rx, -0.07225, TZ + 0.010 + rz), rot=(math.pi * 0.5, 0.0, 0.0),
                            segments=16, bevel=0.0002, mat=sh["brass"], col=col)

    # Rubber grommets ALWAYS live on the chassis deck so Off state looks clean & finished
    # Includes full-depth rubber inner liner sleeve + dark interior trap so no bright aluminum wall shows!
    dark_trap_mat = sc.make_pbr_mat("Xf_GrommetTrap", (0.004, 0.004, 0.005), 0.0, 0.96, specular=0.05)
    for sx in (-1.0, 1.0):
        cx = sx * 0.072
        for gs, pair_off in ((-1.0, -0.0110), (1.0, 0.0110)):
            gx, gy = cx + pair_off, -0.044
            bpy.ops.mesh.primitive_torus_add(
                major_radius=0.0050, minor_radius=0.0020, major_segments=72, minor_segments=32,
                location=(gx, gy, TZ + 0.0014))
            grom = bpy.context.active_object
            grom.name = f"Grommet_{int(sx)}_{int(gs)}"
            sc.smooth_shade(grom, angle_deg=None)
            grom.data.materials.append(sh["rubber"])
            sc.link_obj(grom, col)
            sc.cut_cylindrical_hole([xf_top_deck, xf_body], (gx, gy, TZ - 0.010), 0.0038, 0.024, segments=48)
            # Dark rubber inner sleeve lining the aluminum deck cut bore (no bright metal ring inside hole!)
            bpy.ops.mesh.primitive_cylinder_add(
                vertices=64, radius=0.00375, depth=0.012, end_fill_type="NOTHING",
                location=(gx, gy, TZ - 0.0046))
            liner = bpy.context.active_object
            liner.name = f"GrommetLiner_{int(sx)}_{int(gs)}"
            sol = liner.modifiers.new("Wall", "SOLIDIFY")
            sol.thickness = 0.00065
            sol.offset = -1.0
            sc.smooth_shade(liner, angle_deg=45.0)
            liner.data.materials.append(sh["rubber"])
            sc.link_obj(liner, col)
            sc.add_cylinder(f"GrommetTrap_{int(sx)}_{int(gs)}", 0.0039, 0.0012, (gx, gy, TZ - 0.020),
                            segments=24, mat=dark_trap_mat, col=col)

    # Populate requested transformer loadout into XfModels collection (hidden when model_idx == -1)
    wire_list = (wire_r, wire_k, wire_b, wire_w)
    if model_idx == 0:  # Jensen JT-11P
        mu_mat = sc.make_pbr_mat("Xf_MuSilver", (0.76, 0.78, 0.82), 1.0, 0.19, anisotropic=0.72, brush_axis=(1, 1, 18), ao_strength=0.45)
        _build_jensen_can_xfmr("XfL", -0.072, 0.024, TZ, mu_mat, sh["chrome"], bell_mat, shrink_mat, wire_list, sh["chrome"], mdl_col)
        _build_jensen_can_xfmr("XfR",  0.072, 0.024, TZ, mu_mat, sh["steel"], bell_mat, shrink_mat, wire_list, sh["chrome"], mdl_col)
    elif model_idx == 1:  # Cinemag CM-7510
        _build_cinemag_potted_xfmr("XfL", -0.072, 0.024, TZ, bell_mat, sh["black_metal"], sh["chrome"], shrink_mat, wire_list, mdl_col)
        _build_cinemag_potted_xfmr("XfR",  0.072, 0.024, TZ, bell_mat, sh["steel"], sh["chrome"], shrink_mat, wire_list, mdl_col)
    elif model_idx == 2:  # Lundahl LL1544 (open-frame Permalloy/Steel E-I + copper coils)
        _build_open_transformer("XfL", -0.072, 0.024, TZ, bell_mat, perm_mat, copper_mat, kraft_mat, cambric_mat, sh["steel"], sh["brass"], mdl_col)
        _build_open_transformer("XfR",  0.072, 0.024, TZ, bell_mat, core_mat, copper_mat, kraft_mat, cambric_mat, sh["steel"], sh["brass"], mdl_col)
        xf_cy = 0.024
        strip_y = xf_cy - 0.0422
        lug_z = TZ + 0.016
        wire_specs = (
            (-0.0165, -0.0110, wire_r, "PriP"),
            (-0.0055, -0.0110, wire_k, "PriN"),
            ( 0.0055,  0.0110, wire_b, "SecP"),
            ( 0.0165,  0.0110, wire_w, "SecN"),
        )
        for sx in (-1.0, 1.0):
            cx = sx * 0.072
            for ti, (off_x, g_off, wmat, tag) in enumerate(wire_specs):
                lx = cx + off_x
                gx, gy = cx + g_off, -0.044
                side_sign = -1.0 if (ti % 2 == 0) else 1.0
                _add_tapered_shrink_and_wire(
                    f"Lund_{int(sx)}_{tag}", lx, gx, gy, TZ, strip_y - 0.0046, lug_z,
                    0.00205, 0.00105, side_sign, shrink_mat, wmat, mdl_col)
    elif model_idx == 3:  # OEP A262
        mylar_mat = sc.make_pbr_mat("Xf_YellowMylar", (0.54, 0.28, 0.015), 0.0, 0.22, coat_weight=0.38, coat_roughness=0.12, brush_axis=(1, 1, 20), bump_scale=520, bump_strength=0.035)
        pcb_mat = sc.make_pbr_mat("Xf_OepPcb", (0.015, 0.058, 0.028), 0.0, 0.34, coat_weight=0.18, coat_roughness=0.20, ao_strength=0.45)
        _build_oep_pcb_xfmr("XfL", -0.072, 0.024, TZ, core_mat, mylar_mat, pcb_mat, sh["brass"], bell_mat, shrink_mat, wire_list, mdl_col)
        _build_oep_pcb_xfmr("XfR",  0.072, 0.024, TZ, core_mat, mylar_mat, pcb_mat, sh["brass"], bell_mat, shrink_mat, wire_list, mdl_col)
    elif model_idx == 4:  # Sowter 4381
        bronze_mat = sc.make_pbr_mat("Xf_SowterBronze", (0.58, 0.44, 0.22), 0.92, 0.28, bump_scale=420, bump_strength=0.03, ao_strength=0.55)
        _build_sowter_vintage_xfmr("XfL", -0.072, 0.024, TZ, bronze_mat, core_mat, sh["brass"], bell_mat, shrink_mat, wire_list, mdl_col)
        _build_sowter_vintage_xfmr("XfR",  0.072, 0.024, TZ, bronze_mat, perm_mat, sh["brass"], bell_mat, shrink_mat, wire_list, mdl_col)

    # Front brushed silkscreen faceplate (exact 2048x346 aspect match!) + sleeker VU meters + raised knobs
    fy = FY - 0.002
    cz = FH + BH * 0.5
    sc.add_beveled_box("XfFaceFrame", (W - 0.0406, 0.006, BH - 0.010), (0.0, fy + 0.002, cz),
                       bevel=0.0015, segments=4, mat=sh["black_metal"], col=col)
    sc.add_uv_plane("XfFace", W - 0.044, BH - 0.016, (0.0, fy - 0.0012, cz),
                    rot=(math.pi * 0.5, 0.0, 0.0), mat=face_mat, col=col)
    for mx, kx in ((-0.100, -0.034), (0.100, 0.034)):
        _add_round_vu(f"XfVU_{mx:.2f}", mx, fy - 0.0012, cz + 0.003, 0.0128, vu_mat, vu_glass, sh, col)
        # Raised to cz+0.0035 & sleeker depth so PERM / STEEL labels & all dial ticks are 100% unobstructed in hero view!
        sc.add_knurled_cylinder(f"XfKnob_{kx:.2f}", 0.0102, 0.0132, ribs=28, rib_depth=0.00038,
                                location=(kx, fy - 0.0078, cz + 0.0035), rot=(math.pi * 0.5, 0.0, 0.0), bevel=0.0006, mat=sh["brass"], col=col)
        sc.add_cylinder(f"XfKnobCap_{kx:.2f}", 0.0082, 0.0024, (kx, fy - 0.0148, cz + 0.0035), rot=(math.pi * 0.5, 0.0, 0.0), segments=64, bevel=0.0005, mat=sh["bakelite_black"], col=col)
        sc.add_beveled_box(f"XfKnobIdx_{kx:.2f}", (0.0015, 0.0014, 0.0054), (kx, fy - 0.0163, cz + 0.0035 + 0.0028),
                           bevel=0.0002, mat=tm["porcelain"], col=col)

    # Rear passive stereo transformer I/O panel: IN L/R (2x XLR-F) + GND + OUT L/R (2x XLR-M)!
    ry = (D - 0.006) * 0.5 + 0.0008
    xf_rear = sc.add_beveled_box("XfRearPlate", (0.240, 0.0032, 0.048), (0.0, ry, cz),
                                 bevel=0.0008, segments=2, mat=sh["black_metal"], col=col)
    xf_rear_lbl = sc.add_rear_silkscreen("XfRearSilk", 0.236, 0.045, (0.0, ry + 0.00168, cz), TEX_DIR / "rear_xfmr.png", col)
    x_tgts = [o for o in (xf_rear_lbl, xf_rear, xf_body) if o is not None]
    for tag, xx in (("InL", -0.086), ("InR", -0.044)):
        sc.add_hollow_xlr_female((xx, ry + 0.0018, cz), x_tgts, sh, recess_mat,
                                 None, None, col, facing="+Y", name_pfx=f"Xf{tag}", scale=0.64)
    sc.add_gnd_thumbscrew("XfGnd", (0.0, ry + 0.0018, cz), "+Y", sh, col, scale=0.90)
    for tag, xx in (("OutL", 0.044), ("OutR", 0.086)):
        sc.add_hollow_xlr_male(f"Xf{tag}", (xx, ry + 0.0018, cz), "+Y", x_tgts,
                               sh, recess_mat, col, scale=0.64)
    for sx in (-1.0, 1.0):
        for sz in (-1.0, 1.0):
            sc.add_hex_screw(f"XfRearScr_{int(sx)}_{int(sz)}", (sx * 0.112, ry + 0.0018, cz + sz * 0.015),
                             radius=0.0017, height=0.0012, rot=(-math.pi * 0.5, 0.0, 0.0), mat=sh["chrome"], col=col)

    rig, cam = _finish_studio(scene, (0.0, -0.012, FH + BH * 0.92), (0.27, -0.78, 0.345), 54.0, 0.92,
                              _theme_exposure(theme), True, 72)
    return scene, rig, cam, col, mdl_col, {
        "vus": [(-0.100, fy - 0.0012, cz + 0.003, 0.0128), (0.100, fy - 0.0012, cz + 0.003, 0.0128)],
    }


# ===========================================================================
# 4. TRANSISTOR (Discrete Class-A TO-3 & TO-5 heatsink deck)
# ===========================================================================
def _add_to3_diamond(name, cx, cy, z0, flg_mat, can_mat, mica_mat, bolt_mat, col, lbl_png: str | None = None):
    """Authentic diamond-flange TO-3 power transistor seated on a mica pad."""
    for tag, sx, sy, h, z_off, mat in (
        ("Mica", 0.046, 0.032, 0.0018, 0.0009, mica_mat),
        ("Flange", 0.042, 0.028, 0.0032, 0.0034, flg_mat),
    ):
        mesh = bpy.data.meshes.new(f"{name}_{tag}")
        bm = bmesh.new()
        hx, hy = sx * 0.5, sy * 0.5
        # True rounded diamond-oval TO-3 footprint
        pts = [
            (-hx, 0.0), (-hx * 0.65, hy * 0.62), (0.0, hy),
            (hx * 0.65, hy * 0.62), (hx, 0.0),
            (hx * 0.65, -hy * 0.62), (0.0, -hy), (-hx * 0.65, -hy * 0.62),
        ]
        bot = [bm.verts.new((px, py, -h * 0.5)) for px, py in pts]
        top = [bm.verts.new((px, py, h * 0.5)) for px, py in pts]
        bm.faces.new(bot[::-1])
        bm.faces.new(top)
        for i in range(len(pts)):
            j = (i + 1) % len(pts)
            bm.faces.new((bot[i], bot[j], top[j], top[i]))
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
        bm.to_mesh(mesh)
        bm.free()
        obj = bpy.data.objects.new(f"{name}_{tag}", mesh)
        obj.location = Vector((cx, cy, z0 + z_off))
        sc.add_bevel(obj, 0.0008, segments=2)
        sc.smooth_shade(obj)
        obj.data.materials.append(mat)
        sc.link_obj(obj, col)

    sc.add_cylinder(f"{name}_Can", 0.0115, 0.014, (cx, cy, z0 + 0.012), segments=64, bevel=0.0018, mat=can_mat, col=col)
    use_lbl = lbl_png or ("to3_2n3055.png" if cx < 0.0 else "to3_mj15003.png")
    bpy.ops.mesh.primitive_cylinder_add(vertices=64, radius=0.0094, depth=0.00025,
                                        location=(cx, cy, z0 + 0.01912))
    tl = bpy.context.active_object
    tl.name = f"{name}_Lbl"
    tbm = bmesh.new()
    tbm.from_mesh(tl.data)
    tuv = tbm.loops.layers.uv.verify()
    for f in tbm.faces:
        for loop in f.loops:
            loop[tuv].uv = (0.5 + loop.vert.co.x / 0.0188, 0.5 + loop.vert.co.y / 0.0188)
    tbm.to_mesh(tl.data)
    tbm.free()
    tl.data.materials.append(sc.make_image_mat(f"{name}_LblMat", TEX_DIR / use_lbl, roughness=0.35, use_alpha=True))
    sc.link_obj(tl, col)
    hole_m = sc.make_pbr_mat(f"{name}_SockMat", (0.006, 0.006, 0.008), 0.0, 0.95, specular=0.04, ao_strength=0.0)
    for bx in (-0.0155, 0.0155):
        sc.add_cylinder(f"{name}_Wash_{bx:.3f}", 0.0038, 0.0012, (cx + bx, cy, z0 + 0.0056), segments=24, mat=mica_mat, col=col)
        sc.add_hex_screw(f"{name}_Bolt_{bx:.3f}", (cx + bx, cy, z0 + 0.0068), radius=0.0024, height=0.0022, mat=bolt_mat, col=col)
        sc.add_cylinder(f"{name}_Sock_{bx:.3f}", 0.0011, 0.0006, (cx + bx, cy, z0 + 0.0089), segments=6, mat=hole_m, col=col)


def build_transistor(theme: str, model_idx: int = 0):
    sc.clear_scene()
    scene = bpy.context.scene
    tm = sc.make_theme_materials(theme)
    sh = sc.make_shared_mats()
    col = sc.create_collection("TrChassis")
    mdl_col = sc.create_collection("TrModels")
    is_light = theme in ("ivory", "whiteMonster")

    W, D, FH, BH = 0.320, 0.236, 0.014, 0.068
    FY = -D * 0.5
    TZ = FH + BH

    body_mat = tm["body"] if theme != "darkMetal" else sc.make_pbr_mat(
        "Tr_Body", (0.052, 0.055, 0.066), 0.90, 0.28, anisotropic=0.68, brush_axis=(1, 14, 1))
    sink_mat = sc.make_pbr_mat(
        "Tr_Sink", (0.10, 0.11, 0.13) if theme in ("darkMetal", "charcoal") else (0.50, 0.52, 0.56),
        0.96, 0.30, anisotropic=0.62, brush_axis=(1, 14, 1), ao_strength=0.60)
    face_tex = TEX_DIR / ("transistor_face_light.png" if is_light else "transistor_face_dark.png")
    face_mat = sc.make_image_mat(
        "Tr_Face", face_tex,
        metallic=0.30 if not is_light else 0.0,
        roughness=0.34 if not is_light else 0.74,
        specular=0.14 if is_light else None)
    ruby_mat = sc.make_pbr_mat("Tr_Ruby", (0.42, 0.020, 0.003), 0.0, 0.06, coat_weight=1.0,
                               emission_color=(0.92, 0.050, 0.004), emission_strength=1.05)
    mica_mat = sc.make_pbr_mat("Tr_Mica", (0.36, 0.22, 0.10), 0.0, 0.44)
    pcb_mat = sc.make_pbr_mat("Tr_PCB", (0.015, 0.056, 0.026), 0.0, 0.38, coat_weight=0.12, coat_roughness=0.22, bump_scale=520, bump_strength=0.048, noise_rough_var=0.14)
    cap_mustard = sc.make_pbr_mat("Tr_CapMustard", (0.46, 0.28, 0.045), 0.0, 0.34, coat_weight=0.12, coat_roughness=0.24, bump_scale=380, bump_strength=0.038, noise_rough_var=0.12)
    hole_mat = sc.make_pbr_mat("Tr_HoleMat", (0.006, 0.006, 0.008), 0.0, 0.96, specular=0.04, ao_strength=0.0)

    for sx in (-1.0, 1.0):
        for sy in (-1.0, 1.0):
            fx, fy = sx * (W * 0.5 - 0.040), sy * (D * 0.5 - 0.032)
            sc.add_knurled_cylinder(f"TrFoot_{int(sx)}_{int(sy)}", 0.017, FH * 0.56, ribs=28, rib_depth=0.00035,
                                    location=(fx, fy, FH * 0.28), bevel=0.0014, mat=sh["rubber"], col=col)
            sc.add_cylinder(f"TrFootC_{int(sx)}_{int(sy)}", 0.019, FH * 0.46, (fx, fy, FH * 0.77),
                            segments=48, bevel=0.0011, mat=sh["brass"] if theme in ("ivory", "user") else sh["steel"], col=col)

    tr_chassis = sc.add_beveled_box("TrChassis", (W, D, BH), (0.0, 0.0, FH + BH * 0.5), bevel=0.0008, segments=2, mat=body_mat, col=col)
    # REAL milled recessed cooling vent channels + 4 side stainless hex bolts on both ±X chassis walls!
    for sx in (-1.0, 1.0):
        sc.cut_recessed_side_vents(
            tr_chassis, sx, W * 0.5, 0.006, FH + BH * 0.5,
            count=4, slot_len=0.112, slot_h=0.0042, spacing=0.0096, depth=0.0038, col=col,
        )
        for sy_b, sz_b in ((-0.088, FH + BH * 0.5 + 0.018), (-0.088, FH + BH * 0.5 - 0.018),
                           (0.094, FH + BH * 0.5 + 0.018), (0.094, FH + BH * 0.5 - 0.018)):
            sc.add_hex_screw(
                f"TrSideBolt_{int(sx)}_{sy_b:.2f}_{sz_b:.2f}",
                (sx * (W * 0.5 + 0.0002), sy_b, sz_b),
                radius=0.0021, height=0.0014,
                rot=(0.0, sx * math.pi * 0.5, 0.0), mat=sh["chrome"], col=col,
            )

    # Recessed finned aluminum heatsink deck seated cleanly flush on TrChassis top (zero clipping!)
    sc.add_beveled_box("TrSinkBase", (W - 0.036, D - 0.044, 0.0040), (0.0, 0.004, TZ + 0.0021), bevel=0.0006, segments=2, mat=sink_mat, col=col)
    for i in range(13):
        fx = -0.120 + i * 0.020
        sc.add_beveled_box(f"TrFin_{i}", (0.0045, D - 0.056, 0.020), (fx, 0.004, TZ + 0.012), bevel=0.0005, segments=2, mat=sink_mat, col=col)

    # Solid machined flat mounting terraces rising cleanly ABOVE heatsink fins
    for sx in (-1.0, 1.0):
        tx, ty = sx * 0.072, 0.018
        sc.add_beveled_box(f"TO3Terrace_{int(sx)}", (0.062, 0.048, 0.022), (tx, ty, TZ + 0.012),
                           bevel=0.0007, segments=2, mat=sink_mat, col=col)
        # Subtle brass socket pads seated strictly FLUSH with terrace top (zero TO3_Mica clipping!)
        for bx in (-0.0155, 0.0155):
            sc.add_cylinder(f"TerraceHolePad_{int(sx)}_{bx:.3f}", 0.0034, 0.0006, (tx + bx, ty, TZ + 0.0227), segments=48, mat=sh["brass"], col=col)

    # Front mounting rail topped with generous olive-green fiberglass PCB card w/ 4 brass corner mounts & screws!
    sc.add_beveled_box("FrontDeckRail", (0.148, 0.039, 0.022), (0.0, -0.056, TZ + 0.012),
                       bevel=0.0007, segments=2, mat=sink_mat, col=col)
    sc.add_beveled_box("FrontDeckPCB", (0.142, 0.035, 0.0020), (0.0, -0.056, TZ + 0.0238),
                       bevel=0.0004, mat=pcb_mat, col=col)
    pcb_top_tex = TEX_DIR / "transistor_pcb.png"
    if pcb_top_tex.exists():
        pcb_top_mat = sc.make_image_mat("Tr_PCBTop", pcb_top_tex, metallic=0.18, roughness=0.28,
                                        coat_weight=0.18, specular=0.28, engraved_bump=0.18)
        sc.add_uv_plane("FrontDeckPCBTop", 0.141, 0.034, (0.0, -0.056, TZ + 0.02486), mat=pcb_top_mat, col=col)
    # 4 turned brass corner mounting bosses + stainless corner pan screws (strictly clear of silkscreen border & traces!)
    for pi_c, (csx, csy) in enumerate(((-1.0, -1.0), (-1.0, 1.0), (1.0, -1.0), (1.0, 1.0))):
        px_c, py_c = csx * 0.0648, -0.056 + csy * 0.0118
        sc.add_cylinder(f"PCBStandoff_{pi_c}", 0.0024, 0.0008, (px_c, py_c, TZ + 0.02525), segments=6, mat=sh["brass"], col=col)
        sc.add_phillips_screw(f"PCBCornerScr_{pi_c}", (px_c, py_c, TZ + 0.02570), radius=0.0015, height=0.0010,
                              slot_angle=0.25 + pi_c * 0.42, mat=sh["chrome"], col=col)
    solder_mat = sc.make_pbr_mat("Tr_Solder", (0.86, 0.87, 0.89), 1.0, 0.14, bump_scale=280, bump_strength=0.018, noise_rough_var=0.04)
    for i, tx in enumerate((-0.036, 0.0, 0.036)):
        sc.add_cylinder(f"TO5Pad_{i}", 0.0084, 0.0006, (tx, -0.0525, TZ + 0.0251), segments=64, mat=sh["brass"], col=col)

    # Populate requested discrete semiconductor loadout into TrModels (empty for Off)
    if model_idx == 0:  # AC128 — chrome diamond-flange TO-3 + brushed aluminum TO-5 cans
        for sx in (-1.0, 1.0):
            _add_to3_diamond(f"TO3_{int(sx)}", sx * 0.072, 0.018, TZ + 0.023, sh["steel"], sh["chrome"], mica_mat, sh["brass"], mdl_col)
        for i, tx in enumerate((-0.036, 0.0, 0.036)):
            sc.add_cylinder(f"TO5Base_{i}", 0.0076, 0.0024, (tx, -0.0525, TZ + 0.0262), segments=64, mat=sh["brass"], col=mdl_col)
            sc.add_cylinder(f"TO5Can_{i}", 0.0066, 0.0135, (tx, -0.0525, TZ + 0.0341), segments=64, bevel=0.0012,
                            mat=sh["chrome"] if i != 1 else sh["brass"], col=mdl_col)
            # True hollow retaining clip ring hugging cleanly OUTSIDE TO5Can (r_in=0.00675 > 0.0066 -> zero clipping!)
            sc.add_turned_lathe(f"TO5Clip_{i}", [
                (0.00675, TZ + 0.0276), (0.00755, TZ + 0.0276),
                (0.00755, TZ + 0.0308), (0.00675, TZ + 0.0308),
            ], segments=64, location=(tx, -0.0525, 0.0), mat=sh["black_metal"], col=mdl_col)
    elif model_idx == 1:  # OC71 — vintage Mullard black-lacquered glass tubes in clip cradles + red collector dot + paint stamp!
        oc_glass = sc.make_pbr_mat("Tr_OC71Black", (0.012, 0.013, 0.016), 0.0, 0.08, coat_weight=1.0, coat_roughness=0.04)
        red_dot = sc.make_pbr_mat("Tr_RedDot", (0.78, 0.04, 0.03), 0.0, 0.22)
        oc_lbl_p = TEX_DIR / "tr_oc71_mark.png"
        oc_lbl_m = sc.make_image_mat("Tr_OC71LblM", oc_lbl_p, roughness=0.32, use_alpha=True) if oc_lbl_p.exists() else None
        for sx in (-1.0, 1.0):
            tx, ty = sx * 0.072, 0.018
            sc.add_beveled_box(f"OC71Cradle_{int(sx)}", (0.036, 0.022, 0.011), (tx, ty, TZ + 0.029), bevel=0.0012, mat=sh["chrome"], col=mdl_col)
            sc.add_cylinder(f"OC71Pwr_{int(sx)}", 0.0088, 0.040, (tx, ty, TZ + 0.034),
                            rot=(0.0, math.pi * 0.5, 0.0), segments=64, bevel=0.0020, mat=oc_glass, col=mdl_col)
            if oc_lbl_m is not None:
                lbl_cyl = sc.add_label_band_cylinder(f"OC71Mark_{int(sx)}", 0.00898, 0.022, (tx + 0.003, ty, TZ + 0.034),
                                                     oc_lbl_m, col=mdl_col)
                lbl_cyl.rotation_euler = Euler((0.0, math.pi * 0.5, 0.0))
            sc.add_cylinder(f"OC71Dot_{int(sx)}", 0.0024, 0.0012, (tx - 0.012, ty - 0.0082, TZ + 0.036),
                            rot=(math.pi * 0.5, 0.0, 0.0), segments=32, mat=red_dot, col=mdl_col)
        for i, tx in enumerate((-0.036, 0.0, 0.036)):
            sc.add_cylinder(f"OC71Tube_{i}", 0.0052, 0.019, (tx, -0.0520, TZ + 0.035), segments=64, bevel=0.0014, mat=oc_glass, col=mdl_col)
            sc.add_cylinder(f"OC71DotS_{i}", 0.0016, 0.0008, (tx, -0.0570, TZ + 0.038), rot=(math.pi * 0.5, 0.0, 0.0), segments=32, mat=red_dot, col=mdl_col)
    elif model_idx == 2:  # AF126 — gold-flashed / nickel RF cans w/ copper star-clip heatsinks & etched AF126 stamp!
        gold_mat = sc.make_pbr_mat("Tr_GoldFlash", (0.86, 0.66, 0.24), 1.0, 0.16)
        copper_mat = sc.make_pbr_mat("Tr_CopperClip", (0.76, 0.34, 0.16), 1.0, 0.22)
        for sx in (-1.0, 1.0):
            tx, ty = sx * 0.072, 0.018
            _add_to3_diamond(f"AF126_{int(sx)}", tx, ty, TZ + 0.023, gold_mat, gold_mat, mica_mat, sh["brass"], mdl_col, lbl_png="tr_af126_mark.png")
            sc.add_knurled_cylinder(f"AFStar_{int(sx)}", 0.0155, 0.009, ribs=10, rib_depth=0.0038,
                                    location=(tx, ty, TZ + 0.037), bevel=0.0004, mat=copper_mat, col=mdl_col)
        for i, tx in enumerate((-0.036, 0.0, 0.036)):
            sc.add_cylinder(f"AF126Can_{i}", 0.0056, 0.017, (tx, -0.0520, TZ + 0.0345), segments=64, bevel=0.0010, mat=gold_mat, col=mdl_col)
            sc.add_knurled_cylinder(f"AF126Star_{i}", 0.0086, 0.006, ribs=8, rib_depth=0.0020,
                                    location=(tx, -0.0520, TZ + 0.036), bevel=0.0003, mat=copper_mat, col=mdl_col)
    elif model_idx == 3:  # 2N3906 — modern black epoxy TO-220 bolted tabs w/ laser-etched markings + TO-92 silicon packages
        epoxy = sc.make_pbr_mat("Tr_Epoxy", (0.022, 0.024, 0.028), 0.0, 0.42, specular=0.28)
        copper_tab = sc.make_pbr_mat("Tr_CopperTab", (0.74, 0.42, 0.22), 1.0, 0.24)
        n39_p = TEX_DIR / "tr_2n3906_mark.png"
        n39_m = sc.make_image_mat("Tr_2N3906LblM", n39_p, roughness=0.40, use_alpha=True) if n39_p.exists() else None
        for sx in (-1.0, 1.0):
            tx, ty = sx * 0.072, 0.018
            for ox in (-0.014, 0.014):
                sc.add_beveled_box(f"TO220Tab_{int(sx)}_{ox:.3f}", (0.016, 0.018, 0.0025), (tx + ox, ty, TZ + 0.0245), bevel=0.0003, mat=copper_tab, col=mdl_col)
                sc.add_beveled_box(f"TO220Pkg_{int(sx)}_{ox:.3f}", (0.014, 0.012, 0.014), (tx + ox, ty - 0.002, TZ + 0.032), bevel=0.0008, mat=epoxy, col=mdl_col)
                if n39_m is not None:
                    sc.add_uv_plane(f"TO220LblF_{int(sx)}_{ox:.3f}", 0.0115, 0.0115, (tx + ox, ty - 0.00815, TZ + 0.032),
                                    rot=(math.pi * 0.5, 0.0, 0.0), mat=n39_m, col=mdl_col)
                    sc.add_uv_plane(f"TO220LblT_{int(sx)}_{ox:.3f}", 0.0110, 0.0096, (tx + ox, ty - 0.002, TZ + 0.03915),
                                    mat=n39_m, col=mdl_col)
                sc.add_phillips_screw(f"TO220Scr_{int(sx)}_{ox:.3f}", (tx + ox, ty + 0.006, TZ + 0.0258), radius=0.0021, height=0.0014, mat=sh["chrome"], col=mdl_col)
        for i, tx in enumerate((-0.036, 0.0, 0.036)):
            sc.add_beveled_box(f"TO92_{i}", (0.0076, 0.0056, 0.0086), (tx, -0.0520, TZ + 0.031), bevel=0.0014, mat=epoxy, col=mdl_col)
            for lx_o in (-0.0022, 0.0, 0.0022):
                sc.add_cylinder(f"TO92Leg_{i}_{lx_o:.4f}", 0.00045, 0.005, (tx + lx_o, -0.0520, TZ + 0.026), segments=8, mat=sh["chrome"], col=mdl_col)
    # 2 mustard axial film caps (far ends) + 2 horizontal blue resistors (front lane) w/ bent axial wire leads!
    res_body = sc.make_pbr_mat("Tr_ResBlue", (0.048, 0.145, 0.235), 0.0, 0.32, coat_weight=0.12, coat_roughness=0.24, bump_scale=420, bump_strength=0.035, noise_rough_var=0.12)
    band_gold = sh["brass"]
    band_brn = sc.make_pbr_mat("Tr_BandBrn", (0.18, 0.06, 0.02), 0.0, 0.38)
    for sx in (-1.0, 1.0):
        # Mustard axial film cap (along Y at x = ±0.058, zero contact with TO-5 row!)
        cx = sx * 0.058
        cap_z = TZ + 0.0304
        sc.add_cylinder(f"CapBody_{int(sx)}", 0.0052, 0.0155, (cx, -0.056, cap_z),
                        rot=(math.pi * 0.5, 0.0, 0.0), segments=64, bevel=0.0008, mat=cap_mustard, col=col)
        for ls in (-1.0, 1.0):
            ly_end = -0.056 + ls * 0.0108
            sc.add_cylinder(f"CapPad_{int(sx)}_{int(ls)}", 0.0022, 0.0006, (cx, ly_end, TZ + 0.0251),
                            segments=48, mat=sh["brass"], col=col)
            sc.add_solder_cone(f"CapSolder_{int(sx)}_{int(ls)}", (cx, ly_end, TZ + 0.0253), 0.0019, 0.00085, 0.0014, solder_mat, col)
            sc.add_swept_tube(
                f"CapLead_{int(sx)}_{int(ls)}",
                [
                    (cx, -0.056 + ls * 0.0074, cap_z),
                    (cx, -0.056 + ls * 0.0098, cap_z - 0.0004),
                    (cx, ly_end, cap_z - 0.0024),
                    (cx, ly_end, TZ + 0.0246),
                ],
                0.00075, mat=sh["chrome"], col=col)

        # Horizontal color-banded metal-film resistor cleanly in front lane (y = -0.0666, clear of TO-5 pads & PCB edge!)
        rx, ry = sx * 0.020, -0.0666
        res_z = TZ + 0.0282
        sc.add_cylinder(f"ResBody_{int(sx)}", 0.0025, 0.0110, (rx, ry, res_z),
                        rot=(0.0, math.pi * 0.5, 0.0), segments=48, bevel=0.0006, mat=res_body, col=col)
        for bo, bmat in ((-0.0032, band_brn), (0.0, band_brn), (0.0032, band_gold)):
            sc.add_cylinder(f"ResBand_{int(sx)}_{bo:.3f}", 0.00262, 0.0011, (rx + bo, ry, res_z),
                            rot=(0.0, math.pi * 0.5, 0.0), segments=48, mat=bmat, col=col)
        for ls in (-1.0, 1.0):
            lx_end = rx + ls * 0.0080
            sc.add_cylinder(f"ResPad_{int(sx)}_{int(ls)}", 0.0017, 0.0006, (lx_end, ry, TZ + 0.0251),
                            segments=48, mat=sh["brass"], col=col)
            sc.add_solder_cone(f"ResSolder_{int(sx)}_{int(ls)}", (lx_end, ry, TZ + 0.0253), 0.0015, 0.00062, 0.0011, solder_mat, col)
            sc.add_swept_tube(
                f"ResLead_{int(sx)}_{int(ls)}",
                [
                    (rx + ls * 0.0052, ry, res_z),
                    (rx + ls * 0.0072, ry, res_z - 0.0003),
                    (lx_end, ry, res_z - 0.0018),
                    (lx_end, ry, TZ + 0.0246),
                ],
                0.00052, mat=sh["chrome"], col=col)

    # 4 stainless heatsink deck mounting bolts + flat washers + Allen sockets
    for sx in (-1.0, 1.0):
        for sy in (-1.0, 1.0):
            hx, hy = sx * (W * 0.5 - 0.026), sy * (D * 0.5 - 0.028) + 0.004
            sc.add_cylinder(f"SinkWash_{int(sx)}_{int(sy)}", 0.0040, 0.0008, (hx, hy, TZ + 0.0044), segments=24, mat=sh["steel"], col=col)
            sc.add_hex_screw(f"SinkBolt_{int(sx)}_{int(sy)}", (hx, hy, TZ + 0.0050), radius=0.0024, height=0.0016, mat=sh["chrome"], col=col)

    # Front faceplate + 4 flush corner fasteners + 3 raised sleek knobs (zero tick/label overlap!)
    fy = FY - 0.002
    sc.add_uv_plane("TrFace", W - 0.026, BH - 0.014, (0.0, fy, FH + BH * 0.5),
                    rot=(math.pi * 0.5, 0.0, 0.0), mat=face_mat, col=col)
    for ti_f, (sx, sz) in enumerate(((-1.0, -1.0), (-1.0, 1.0), (1.0, -1.0), (1.0, 1.0))):
        fbx, fbz = sx * (W * 0.5 - 0.021), FH + BH * 0.5 + sz * 0.021
        sc.add_slotted_screw(f"TrFaceBolt_{int(sx)}_{int(sz)}", (fbx, fy - 0.00005, fbz),
                             radius=0.0021, height=0.0013, rot=(math.pi * 0.5, 0.0, 0.0),
                             slot_angle=0.28 + ti_f * 0.44, mat=sh["chrome"], col=col)
    knob_mat = sh["brass"] if theme in ("ivory", "user") else sh["steel"]
    tr_kz = FH + BH * 0.5 + 0.0010
    for kx, k_deg in ((-0.068, -33.0), (0.0, 0.0), (0.068, 33.0)):
        ka = math.radians(k_deg)
        sc.add_cylinder(f"TrSkirt_{kx:.2f}", 0.0136, 0.0046, (kx, fy - 0.0024, tr_kz), rot=(math.pi * 0.5, 0.0, 0.0), segments=64, bevel=0.0009, mat=sh["bakelite_black"], col=col)
        sc.add_knurled_cylinder(f"TrKnob_{kx:.2f}", 0.0104, 0.0128, ribs=26, rib_depth=0.00040,
                                location=(kx, fy - 0.0098, tr_kz), rot=(math.pi * 0.5, 0.0, 0.0), bevel=0.0006, mat=knob_mat, col=col)
        sc.add_cylinder(f"TrKnobCap_{kx:.2f}", 0.0082, 0.0020, (kx, fy - 0.0166, tr_kz), rot=(math.pi * 0.5, 0.0, 0.0), segments=64, bevel=0.0005, mat=sh["bakelite_black"], col=col)
        sc.add_beveled_box(f"TrIdx_{kx:.2f}", (0.0014, 0.0013, 0.0054),
                           (kx + math.sin(ka) * 0.0035, fy - 0.0177, tr_kz + math.cos(ka) * 0.0035),
                           rot=(0.0, ka, 0.0), bevel=0.0002, mat=tm["porcelain"], col=col)
    tr_bat_prof = [
        (0.0014, 0.000), (0.0015, 0.004), (0.0020, 0.010),
        (0.0022, 0.0135), (0.0018, 0.0150), (0.0009, 0.0158),
    ]
    sc.add_cylinder("TrTogWash", 0.0056, 0.0009, (-0.118, fy - 0.0005, FH + BH * 0.46), rot=(math.pi * 0.5, 0.0, 0.0), segments=32, mat=sh["steel"], col=col)
    sc.add_cylinder("TrTogNut", 0.0044, 0.0048, (-0.118, fy - 0.0024, FH + BH * 0.46), rot=(math.pi * 0.5, 0.0, 0.0), segments=6, bevel=0.0005, mat=sh["chrome"], col=col)
    tr_bat = sc.add_turned_lathe("TrTogBat", tr_bat_prof, segments=28,
                                 location=(-0.118, fy - 0.0022, FH + BH * 0.46), mat=sh["chrome"], col=col, cap_top=True)
    tr_bat.rotation_euler = Euler((math.pi * 0.5 - 0.34, 0.0, 0.0))
    sc.add_cylinder("TrJewelBezel", 0.0086, 0.0052, (0.118, fy - 0.002, FH + BH * 0.46), rot=(math.pi * 0.5, 0.0, 0.0), segments=40, bevel=0.0009, mat=sh["chrome"], col=col)
    bpy.ops.mesh.primitive_uv_sphere_add(segments=32, ring_count=18, radius=0.0062,
                                         location=(0.118, fy - 0.0042, FH + BH * 0.46))
    jw = bpy.context.active_object
    jw.name = "TrJewel"
    jw.scale = (1.0, 0.72, 1.0)
    for p in jw.data.polygons:
        p.use_smooth = True
    jw.data.materials.append(ruby_mat)
    sc.link_obj(jw, col)

    # Rear Class-A I/O panel: IN L/R (2x TRS) + OUT L/R (2x TRS) + FUSE + IEC C14!
    ry = D * 0.5 + 0.00165
    rz = FH + BH * 0.50
    tr_rear = sc.add_beveled_box("TrRearPlate", (0.256, 0.0032, 0.052), (0.0, ry, rz),
                                 bevel=0.0008, segments=2, mat=sh["black_metal"], col=col)
    tr_rear_lbl = sc.add_rear_silkscreen("TrRearSilk", 0.252, 0.048, (0.0, ry + 0.00168, rz), TEX_DIR / "rear_transistor.png", col)
    tr_tgts = [o for o in (tr_rear_lbl, tr_rear, tr_chassis) if o is not None]
    for tag, jx in (("InL", -0.096), ("InR", -0.066), ("OutL", -0.024), ("OutR", 0.006)):
        sc.add_hollow_trs_jack(f"Tr{tag}", (jx, ry + 0.0018, rz), "+Y", tr_tgts, sh, col, scale=0.62)
    sc.add_fuse_holder("TrFuse", (0.046, ry + 0.0018, rz), "+Y", sh, col, scale=0.95)
    sc.add_hollow_iec_c14((0.092, ry + 0.0018, rz), "+Y", tr_tgts, sh, col, name_pfx="TrIEC")
    for sx in (-1.0, 1.0):
        for sz in (-1.0, 1.0):
            sc.add_hex_screw(f"TrRearScr_{int(sx)}_{int(sz)}", (sx * 0.120, ry + 0.0018, rz + sz * 0.019),
                             radius=0.0018, height=0.0012, rot=(-math.pi * 0.5, 0.0, 0.0), mat=sh["chrome"], col=col)

    rig, cam = _finish_studio(scene, (0.0, -0.008, FH + BH * 0.65), (0.25, -0.70, 0.300), 54.0, 0.86,
                              _theme_exposure(theme), True, 72)
    return scene, rig, cam, col, mdl_col, {
        "jewel": (0.118, fy - 0.0046, FH + BH * 0.46),
    }


# ===========================================================================
# 5. AMP & CAB (Boutique 50W Tube Head + True 4x12 Half-Stack!)
# ===========================================================================
def _add_speaker_12(name, cx, cy, cz, frame_mat, cone_mat, surr_mat, cap_mat, bolt_mat, col):
    """Authentic sculpted 12-inch Celestion-style guitar speaker recessed cleanly behind grille."""
    # Outer circular frame ring resting flush on baffle plane cy
    sc.add_cylinder(f"{name}_Rim", 0.051, 0.003, (cx, cy, cz),
                    rot=(math.pi * 0.5, 0.0, 0.0), segments=48, bevel=0.0008, mat=frame_mat, col=col)
    # Deep sculpted dark paper cone curving slightly inward behind frame
    sc.add_turned_lathe(
        f"{name}_Cone",
        [
            (0.015, 0.009), (0.023, 0.0065), (0.032, 0.0035),
            (0.041, 0.0008), (0.046, -0.0006), (0.049, 0.0005),
        ],
        segments=48, location=(cx, cy + 0.002, cz), rot=(math.pi * 0.5, 0.0, 0.0),
        mat=cone_mat, col=col, cap_bottom=False, cap_top=False,
    )
    # Recessed cloth surround torus ring (NOT a solid disc!)
    bpy.ops.mesh.primitive_torus_add(
        major_radius=0.045, minor_radius=0.0024, major_segments=48, minor_segments=12,
        location=(cx, cy - 0.0008, cz), rotation=(math.pi * 0.5, 0.0, 0.0))
    surr = bpy.context.active_object
    surr.name = f"{name}_Surr"
    sc.smooth_shade(surr, angle_deg=None)
    surr.data.materials.append(surr_mat)
    sc.link_obj(surr, col)
    # Recessed domed dust cap seated strictly INSIDE cone (never pokes through grille!)
    sc.add_turned_lathe(
        f"{name}_Cap",
        [(0.0005, -0.0048), (0.006, -0.0042), (0.011, -0.0025), (0.0155, 0.0005), (0.016, 0.002)],
        segments=36, location=(cx, cy + 0.0072, cz), rot=(math.pi * 0.5, 0.0, 0.0),
        mat=cap_mat, col=col,
    )
    for sx in (-1.0, 1.0):
        for sz in (-1.0, 1.0):
            sc.add_hex_screw(f"{name}_Bolt_{int(sx)}_{int(sz)}",
                             (cx + sx * 0.035, cy - 0.0018, cz + sz * 0.035),
                             radius=0.0018, height=0.0012, rot=(math.pi * 0.5, 0.0, 0.0), mat=bolt_mat, col=col)


def build_ampcab(theme: str, rig_mode: str = "stack", glow_only: bool = False):
    sc.clear_scene()
    scene = bpy.context.scene
    tm = sc.make_theme_materials(theme)
    sh = sc.make_shared_mats()
    col = sc.create_collection("AmpCab")
    glow_col = sc.create_collection("AmpGlow")
    is_light = theme in ("ivory", "whiteMonster")

    CW, CD, FH = 0.330, 0.168, 0.016
    CH = 0.0 if rig_mode == "head" else (0.132 if rig_mode == "combo" else 0.236)
    HW, HD, HH = 0.312, 0.140, 0.112
    FY = -CD * 0.5

    tolex_rgb = {
        "darkMetal": (0.016, 0.018, 0.022),
        "charcoal": (0.042, 0.046, 0.055),
        "metal": (0.28, 0.30, 0.34),
        "ivory": (0.72, 0.64, 0.50),
        "whiteMonster": (0.80, 0.82, 0.86),
        "user": (0.115, 0.056, 0.026),
    }[theme]
    tolex_mat = sc.make_tolex_mat("AC_Tolex", tolex_rgb, metallic=0.10 if theme == "metal" else 0.0, roughness=0.46)
    # Moire-free woven basketweave grille cloth (open weave pores let recessed 4x12 cones read subtly!)
    warp_c = (0.16, 0.125, 0.085) if is_light else ((0.12, 0.115, 0.11) if theme == "charcoal" else (0.115, 0.085, 0.052))
    weft_c = (0.020, 0.015, 0.012) if is_light else (0.008, 0.008, 0.010)
    grille_mat = sc.make_grille_cloth_mat("AC_Grille", warp_c, weft_c, scale=112.0, alpha=0.70)
    valance_mat = sc.make_grille_cloth_mat("AC_HeadGrille", warp_c, weft_c, scale=118.0, alpha=0.34)

    piping_mat = sh["chrome"] if theme in ("metal", "whiteMonster", "charcoal") else sh["brass"]
    face_mat = sc.make_image_mat("AC_Face", TEX_DIR / "ampcab_face.png", metallic=0.72, roughness=0.28)
    badge_mat = sc.make_image_mat("AC_Badge", TEX_DIR / "ampcab_badge.png", metallic=0.86, roughness=0.24, engraved_bump=0.18)
    ruby_mat = sc.make_pbr_mat("AC_Ruby", (0.38, 0.004, 0.004), 0.0, 0.05, coat_weight=1.0,
                               emission_color=(0.78, 0.004, 0.003), emission_strength=2.8 if glow_only else 0.95)
    tube_glow = sc.make_pbr_mat("AC_TubeGlow", (1.0, 0.22, 0.02), 0.0, 0.25,
                                emission_color=(1.0, 0.26, 0.03), emission_strength=9.0 if glow_only else 1.8)
    recess_mat = sc.make_pbr_mat("AC_Recess", (0.008, 0.009, 0.012), 0.10, 0.92)
    hole_mat = sc.make_pbr_mat("AC_HoleMat", (0.005, 0.005, 0.007), 0.0, 0.96, specular=0.04, ao_strength=0.0)
    cone_mat = sc.make_pbr_mat("AC_Cone", (0.038, 0.038, 0.044), 0.0, 0.78, specular=0.30, bump_scale=380, bump_strength=0.06)
    surr_mat = sc.make_pbr_mat("AC_Surr", (0.014, 0.014, 0.017), 0.0, 0.62, specular=0.32)
    cap_mat = sc.make_pbr_mat("AC_DustCap", (0.054, 0.054, 0.062), 0.0, 0.32, specular=0.48)

    if rig_mode != "head":
        # 4 smooth 64-seg beveled molded rubber feet grounded at z = 0.000 & seated firmly into seamless CabShell bottom!
        for sx in (-1.0, 1.0):
            for sy, fy_pos in ((-1.0, -0.036), (1.0, 0.052)):
                sc.add_cylinder(f"ACCaster_{int(sx)}_{int(sy)}", 0.015, FH + 0.0022,
                                (sx * (CW * 0.5 - 0.042), fy_pos, (FH + 0.0022) * 0.5),
                                segments=64, bevel=0.0014, mat=sh["rubber"], col=col)

        # ONE continuous seamless Tolex Speaker Cabinet (ZERO exterior bevel clefts/seams!)
        cab_recess = 0.024
        wall_t = 0.014
        cab_shell = sc.add_beveled_box("CabShell", (CW, CD, CH), (0.0, 0.0, FH + CH * 0.5),
                                       bevel=0.0016, segments=2, mat=tolex_mat, col=col)
        cab_cav = sc.add_beveled_box("_CabCavCut", (CW - wall_t * 2.0, cab_recess + 0.006, CH - wall_t * 2.0),
                                     (0.0, FY + cab_recess * 0.5 - 0.003, FH + CH * 0.5), bevel=0.0, col=col)
        sc.apply_boolean_cut(cab_shell, cab_cav, operation="DIFFERENCE", remove_cutter=True)
        baffle_y = FY + cab_recess - 0.002
        sc.add_beveled_box("CabBaffle", (CW - 0.024, 0.006, CH - 0.024), (0.0, baffle_y, FH + CH * 0.5),
                           bevel=0.001, mat=recess_mat, col=col)
        sz_list = (0.0,) if rig_mode == "combo" else (-0.052, 0.052)
        for sx in (-1.0, 1.0):
            for sz in sz_list:
                cx, cz = sx * 0.072, FH + CH * 0.5 + sz
                _add_speaker_12(f"Spk_{int(sx)}_{int(sz*1000)}", cx, baffle_y - 0.004, cz,
                                sh["black_metal"], cone_mat, surr_mat, cap_mat, sh["black_metal"], col)

        sc.add_uv_plane("CabGrille", CW - 0.024, CH - 0.024, (0.0, FY + 0.0015, FH + CH * 0.5),
                        rot=(math.pi * 0.5, 0.0, 0.0), mat=grille_mat, col=col)
        sc.add_beveled_box("PipingT", (CW - 0.022, 0.0032, 0.004), (0.0, FY + 0.0014, FH + CH - 0.014), bevel=0.0006, segments=2, mat=piping_mat, col=col)
        sc.add_beveled_box("PipingB", (CW - 0.022, 0.0032, 0.004), (0.0, FY + 0.0014, FH + 0.014), bevel=0.0006, segments=2, mat=piping_mat, col=col)
        sc.add_beveled_box("PipingL", (0.004, 0.0032, CH - 0.024), (-CW * 0.5 + 0.012, FY + 0.0014, FH + CH * 0.5), bevel=0.0006, segments=2, mat=piping_mat, col=col)
        sc.add_beveled_box("PipingR", (0.004, 0.0032, CH - 0.024), (CW * 0.5 - 0.012, FY + 0.0014, FH + CH * 0.5), bevel=0.0006, segments=2, mat=piping_mat, col=col)

        bz = FH + CH * 0.5 + (0.0 if rig_mode == "combo" else 0.010)
        sc.add_beveled_box("CabBadgePlate", (0.078, 0.0028, 0.028), (0.0, FY + 0.0002, bz),
                           bevel=0.0005, segments=2, mat=sh["brass"], col=col)
        sc.add_beveled_box("CabBadgeEnamel", (0.072, 0.0012, 0.0225), (0.0, FY - 0.0012, bz),
                           bevel=0.0003, segments=2, mat=sh["black_metal"], col=col)
        # Sculpted 3D beveled gold-brass MIBOX emblem standing proud on dark enamel nameplate!
        fdata = bpy.data.curves.new("CabLogo3D_Curve", type="FONT")
        fdata.body = "MiBoX"
        fdata.size = 0.0155
        fdata.space_character = 1.10
        fdata.align_x = "CENTER"
        fdata.align_y = "CENTER"
        fdata.extrude = 0.0011
        fdata.bevel_depth = 0.00024
        fdata.bevel_resolution = 3
        fdata.resolution_u = 10
        for fp in ("C:/Windows/Fonts/segoeuib.ttf", "C:/Windows/Fonts/arialbd.ttf"):
            if Path(fp).exists():
                fdata.font = bpy.data.fonts.load(fp, check_existing=True)
                break
        logo_obj = bpy.data.objects.new("CabLogo3D", fdata)
        logo_obj.location = Vector((0.0, FY - 0.0018, bz + 0.0018))
        logo_obj.rotation_euler = Euler((math.pi * 0.5, 0.0, 0.0))
        logo_obj.data.materials.append(sh["brass"])
        sc.link_obj(logo_obj, col)
        bpy.ops.object.select_all(action="DESELECT")
        logo_obj.select_set(True)
        bpy.context.view_layer.objects.active = logo_obj
        bpy.ops.object.convert(target="MESH")
        sc.smooth_shade(logo_obj, angle_deg=38.0)
        sc._clean_degenerate_mesh(logo_obj)
        # Crisp brass underline bar below 3D emblem
        sc.add_beveled_box("CabLogoBar", (0.052, 0.0014, 0.0012), (0.0, FY - 0.0021, bz - 0.0068),
                           bevel=0.00025, mat=sh["brass"], col=col)
        for rx in (-0.0335, 0.0335):
            for rz in (-0.0096, 0.0096):
                bpy.ops.mesh.primitive_uv_sphere_add(segments=24, ring_count=14, radius=0.00125,
                                                     location=(rx, FY - 0.00155, bz + rz))
                rv = bpy.context.active_object
                rv.name = f"CabBadgeRiv_{int(rx * 1000)}_{int(rz * 1000)}"
                rv.scale = (1.0, 0.65, 1.0)
                for p in rv.data.polygons:
                    p.use_smooth = True
                rv.data.materials.append(sh["brass"])
                sc.link_obj(rv, col)

        for sx in (-1.0, 1.0):
            hx = sx * (CW * 0.5 + 0.0004)
            hz = FH + CH * 0.54
            sc.add_beveled_box(f"CabHandleDish_{int(sx)}", (0.004, 0.056, 0.036), (hx, 0.012, hz),
                               bevel=0.0015, mat=sh["black_metal"], col=col)
            sc.add_cylinder(f"CabHandleBar_{int(sx)}", 0.0030, 0.042, (hx + sx * 0.0036, 0.012, hz),
                            rot=(math.pi * 0.5, 0.0, 0.0), segments=28, bevel=0.0006, mat=sh["steel"], col=col)

        cab_jack_plate = sc.add_beveled_box("CabJackPlate", (0.068, 0.0035, 0.044), (0.0, CD * 0.5 + 0.0005, FH + CH * 0.42),
                                            bevel=0.0012, mat=sh["black_metal"], col=col)
        cab_jack_lbl = sc.add_rear_silkscreen("CabJackSilk", 0.064, 0.040, (0.0, CD * 0.5 + 0.00232, FH + CH * 0.42), TEX_DIR / "rear_ampcab_cab.png", col)
        cj_tgts = [o for o in (cab_jack_lbl, cab_jack_plate, cab_shell) if o is not None]
        for jx in (-0.015, 0.015):
            sc.add_hollow_trs_jack(f"CabJack_{jx:.3f}", (jx, CD * 0.5 + 0.0024, FH + CH * 0.42), "+Y",
                                   cj_tgts, sh, col, scale=0.55)
        for sx in (-1.0, 1.0):
            for sz in (-1.0, 1.0):
                sc.add_hex_screw(f"CabJackScr_{int(sx)}_{int(sz)}", (sx * 0.027, CD * 0.5 + 0.0024, FH + CH * 0.42 + sz * 0.015),
                                 radius=0.0018, height=0.0012, rot=(-math.pi * 0.5, 0.0, 0.0), mat=sh["chrome"], col=col)

        # Single-piece seamless 3-sided hollow stamped-steel Marshall corner protectors (zero CabShell clipping, zero plate seams!)
        ct = 0.0022
        cs = 0.022
        for sx in (-1.0, 1.0):
            for sy in (-1.0, 1.0):
                for sz_sign, sz_edge in ((-1.0, FH), (1.0, FH + CH)):
                    # Outer block hugs outside CabShell corner; interior cut clears CabShell by +0.15 mm; front-face inner trim clears Piping!
                    cc_x = sx * (CW * 0.5 - cs * 0.5 + ct)
                    cc_y = sy * (CD * 0.5 - cs * 0.5 + ct)
                    cc_z = sz_edge - sz_sign * (cs * 0.5 - ct)
                    corner_obj = sc.add_beveled_box(
                        f"CabCorner_{int(sx)}_{int(sy)}_{sz_edge:.3f}", (cs, cs, cs),
                        (cc_x, cc_y, cc_z), bevel=0.0018, segments=3, mat=sh["black_metal"], col=col)
                    # Cut interior void matching exact CabShell corner envelope (+0.15mm clearance)
                    in_cut = sc.add_beveled_box(
                        "_CCInCut", (cs, cs, cs),
                        (sx * (CW * 0.5 - cs * 0.5 + 0.00015),
                         sy * (CD * 0.5 - cs * 0.5 + 0.00015),
                         sz_edge - sz_sign * (cs * 0.5 - 0.00015)),
                        bevel=0.0, col=col)
                    sc.apply_boolean_cut(corner_obj, in_cut, operation="DIFFERENCE", remove_cutter=True)
                    # On front face (sy < 0), notch inner front corner cleanly outside Piping (leave 10mm front flange!)
                    if sy < 0:
                        pip_cut = sc.add_beveled_box(
                            "_CCPipCut", (cs - 0.0095, ct + 0.004, cs - 0.0095),
                            (sx * (CW * 0.5 - 0.0095 - (cs - 0.0095) * 0.5),
                             -CD * 0.5 - ct * 0.5,
                             sz_edge - sz_sign * (0.0095 + (cs - 0.0095) * 0.5)),
                            bevel=0.0, col=col)
                        sc.apply_boolean_cut(corner_obj, pip_cut, operation="DIFFERENCE", remove_cutter=True)
                    ex = sx * (CW * 0.5 + ct)
                    ey = sy * (CD * 0.5 + ct)
                    ez = sz_edge + sz_sign * ct
                    sc.add_cylinder(f"CabRivF_{int(sx)}_{int(sy)}_{sz_edge:.3f}", 0.0016, 0.0012,
                                    (sx * (CW * 0.5 - 0.0045), ey + sy * 0.0004, sz_edge - sz_sign * 0.0082),
                                    rot=(math.pi * 0.5, 0.0, 0.0), segments=48, bevel=0.0004, mat=sh["chrome"], col=col)
                    sc.add_cylinder(f"CabRivS_{int(sx)}_{int(sy)}_{sz_edge:.3f}", 0.0016, 0.0012,
                                    (ex + sx * 0.0004, sy * (CD * 0.5 - 0.0095), sz_edge - sz_sign * 0.0082),
                                    rot=(0.0, math.pi * 0.5, 0.0), segments=48, bevel=0.0004, mat=sh["chrome"], col=col)
                    sc.add_cylinder(f"CabRivT_{int(sx)}_{int(sy)}_{sz_edge:.3f}", 0.0016, 0.0012,
                                    (sx * (CW * 0.5 - 0.0095), sy * (CD * 0.5 - 0.0095), ez + sz_sign * 0.0004),
                                    segments=48, bevel=0.0004, mat=sh["chrome"], col=col)
        # Authentic Marshall-style Tolex vinyl wrap seam lines along cabinet top center joint
        sc.add_beveled_box("CabTolexSeamTop", (0.0012, CD - 0.032, 0.0006), (0.0, 0.010, FH + CH + 0.00015),
                           bevel=0.0002, mat=recess_mat, col=col)

    head_base_z = 0.0 if rig_mode == "head" else (FH + CH)
    head_foot_h = 0.014 if rig_mode == "head" else 0.0055
    # 4 smooth 64-seg molded rubber feet seated +1.4mm into HeadShell bottom (zero bevel gap, clean symmetric spacing!)
    for sx in (-1.0, 1.0):
        for sy, fy_pos in ((-1.0, -0.034), (1.0, 0.034)):
            f_tot_h = head_foot_h + 0.0014
            sc.add_cylinder(f"HeadFoot_{int(sx)}_{int(sy)}", 0.013 if rig_mode == "head" else 0.0115, f_tot_h,
                            (sx * (HW * 0.5 - 0.036), fy_pos, head_base_z + f_tot_h * 0.5),
                            segments=64, bevel=0.0012, mat=sh["rubber"], col=col)

    HZ = head_base_z + head_foot_h + HH * 0.5
    hfy = -HD * 0.5
    h_recess = 0.028
    # ONE continuous seamless Tolex Amp Head cabinet (ZERO exterior vertical bevel cleft!)
    head_shell = sc.add_beveled_box("HeadShell", (HW, HD, HH), (0.0, 0.0, HZ), bevel=0.0016, segments=2, mat=tolex_mat, col=col)
    h_cav_z0 = head_base_z + head_foot_h + 0.056
    h_cav_z1 = head_base_z + head_foot_h + HH - 0.010
    head_cav = sc.add_beveled_box("_HeadCavCut", (HW - 0.028, h_recess + 0.006, h_cav_z1 - h_cav_z0),
                                  (0.0, hfy + h_recess * 0.5 - 0.003, 0.5 * (h_cav_z0 + h_cav_z1)), bevel=0.0, col=col)
    sc.apply_boolean_cut(head_shell, head_cav, operation="DIFFERENCE", remove_cutter=True)
    head_wall_b = head_shell
    # Subtle authentic Tolex side wrap seam lines on amp head
    for sx in (-1.0, 1.0):
        sc.add_beveled_box(f"HeadTolexSeam_{int(sx)}", (0.0006, 0.0012, HH - 0.036),
                           (sx * (HW * 0.5 + 0.0001), 0.014, HZ), bevel=0.0002, mat=recess_mat, col=col)
    # Dark interior chamber wall + 4 REAL multi-part domed EL34 power tubes w/ liquid-mirror getters!
    sc.add_beveled_box("HeadValanceBack", (HW - 0.026, 0.005, 0.048), (0.0, hfy + h_recess - 0.002, HZ + 0.024),
                       bevel=0.001, mat=recess_mat, col=col)
    tube_glass = sc.make_arch_glass("AC_TubeGlass", roughness=0.014, tint=(0.94, 0.90, 0.86), max_refl=0.26)
    getter_mat = sc.make_pbr_mat("AC_Getter", (0.88, 0.90, 0.92), 1.0, 0.05)
    for ti in range(4):
        tx = -0.056 + ti * 0.037
        ty = hfy + 0.015
        tz0 = HZ + 0.004
        # Phenolic brown octal base + chrome collar ring
        sc.add_cylinder(f"HeadTubeBase_{ti}", 0.0086, 0.0075, (tx, ty, tz0 + 0.0038),
                        segments=48, bevel=0.0006, mat=sh["bakelite_brown"], col=col)
        sc.add_cylinder(f"HeadTubeCol_{ti}", 0.0089, 0.0016, (tx, ty, tz0 + 0.0076),
                        segments=48, bevel=0.0003, mat=sh["chrome"], col=col)
        # Internal dark graphite anode box plate + top/bottom mica spacers
        sc.add_beveled_box(f"HeadPlateL_{ti}", (0.0014, 0.0075, 0.019), (tx - 0.0036, ty, tz0 + 0.0185),
                           bevel=0.0003, mat=sh["graphite"], col=col)
        sc.add_beveled_box(f"HeadPlateR_{ti}", (0.0014, 0.0075, 0.019), (tx + 0.0036, ty, tz0 + 0.0185),
                           bevel=0.0003, mat=sh["graphite"], col=col)
        sc.add_beveled_box(f"HeadPlateBack_{ti}", (0.0076, 0.0014, 0.018), (tx, ty + 0.0035, tz0 + 0.0185),
                           bevel=0.0002, mat=sh["graphite"], col=col)
        for mz in (tz0 + 0.0095, tz0 + 0.0278):
            sc.add_cylinder(f"HeadMica_{ti}_{mz:.3f}", 0.0064, 0.0009, (tx, ty, mz), segments=32, mat=sh["mica"], col=col)
        # Twin thin glowing warm-amber heater filaments inside the anode cage!
        for fx_o in (-0.0016, 0.0016):
            sc.add_cylinder(f"HeadGlow_{ti}_{fx_o:.4f}", 0.00075 if not glow_only else 0.0016, 0.016, (tx + fx_o, ty - 0.0005, tz0 + 0.0185),
                            segments=14, mat=tube_glow, col=glow_col)
        # Liquid-mirror silver getter dome inside top + 64-seg lathe-turned domed EL34 glass envelope!
        sc.add_cylinder(f"HeadGetter_{ti}", 0.0056, 0.0022, (tx, ty, tz0 + 0.0328), segments=48, bevel=0.0006, mat=getter_mat, col=col)
        if not glow_only:
            g_obj = sc.add_turned_lathe(
                f"HeadTube_{ti}",
                [(0.0080, 0.0075), (0.0082, 0.0295), (0.0074, 0.0342), (0.0040, 0.0372), (0.0008, 0.0384)],
                segments=64, location=(tx, ty, tz0), mat=tube_glass, col=col, cap_top=True)
            sol = g_obj.modifiers.new("GlassWall", "SOLIDIFY")
            sol.thickness = 0.0008
            sol.offset = -1.0
            sol.use_even_offset = True
    if not glow_only:
        for li in range(3):
            lz = HZ + 0.014 + li * 0.012
            sc.add_beveled_box(f"HeadSlats_{li}", (HW - 0.024, 0.0022, 0.0022), (0.0, hfy + 0.0025, lz),
                               bevel=0.0, mat=sh["black_metal"], col=col)
        sc.add_uv_plane("HeadValance", HW - 0.024, 0.046, (0.0, hfy + 0.0012, HZ + 0.026),
                        rot=(math.pi * 0.5, 0.0, 0.0), mat=valance_mat, col=col)
    sc.add_beveled_box("HeadPiping", (HW - 0.024, 0.004, 0.0035), (0.0, hfy - 0.0005, HZ + 0.004), bevel=0.0008, mat=piping_mat, col=col)
    sc.add_beveled_box("HeadPipingT", (HW - 0.024, 0.004, 0.0035), (0.0, hfy - 0.0005, HZ + 0.048), bevel=0.0008, mat=piping_mat, col=col)

    # Engraved brass control panel w/ 4 Phillips corner screws, REAL deep hollow 1/4" INPUT jack & 6 sculpted knobs!
    head_face = sc.add_uv_plane("HeadFace", HW - 0.026, 0.052, (0.0, hfy - 0.0012, HZ - 0.022),
                                rot=(math.pi * 0.5, 0.0, 0.0), mat=face_mat, col=col)
    for hi_f, (sx, sz) in enumerate(((-1.0, -1.0), (-1.0, 1.0), (1.0, -1.0), (1.0, 1.0))):
        fx, fz = sx * 0.136, HZ - 0.022 + sz * 0.020
        sc.add_phillips_screw(f"HeadFaceBolt_{int(sx)}_{int(sz)}", (fx, hfy - 0.0014, fz),
                              radius=0.0019, height=0.0012, rot=(math.pi * 0.5, 0.0, 0.0),
                              slot_angle=0.20 + hi_f * 0.39, mat=sh["chrome"], col=col)

    # REAL deep hollow 1/4" guitar INPUT jack cleanly between PILOT jewel (-0.114) and GAIN knob (-0.068)
    in_x, in_z = -0.092, HZ - 0.023
    sc.add_hollow_trs_jack("HeadIn", (in_x, hfy - 0.0012, in_z), "-Y",
                           [head_face, head_wall_b], sh, col, scale=0.56)

    for ki in range(6):
        kx = -0.068 + ki * 0.027
        # Sleeker authentic Marshall knob profile (r=0.0074, depth=0.0082) cleanly exposing all dial ticks!
        sc.add_knurled_cylinder(f"AmpKnob_{ki}", 0.0074, 0.0082, ribs=24, rib_depth=0.00036,
                                location=(kx, hfy - 0.0052, HZ - 0.0215), rot=(math.pi * 0.5, 0.0, 0.0),
                                bevel=0.0005, mat=sh["bakelite_black"], col=col)
        sc.add_cylinder(f"AmpKnobCap_{ki}", 0.0059, 0.0018, (kx, hfy - 0.0096, HZ - 0.0215),
                        rot=(math.pi * 0.5, 0.0, 0.0), segments=48, bevel=0.0005, mat=sh["brass"], col=col)
        ang = -0.7 + ki * 0.28
        sc.add_beveled_box(f"AmpKnobIdx_{ki}", (0.0014, 0.0012, 0.0044),
                           (kx + math.sin(ang) * 0.0027, hfy - 0.0108, HZ - 0.0215 + math.cos(ang) * 0.0027),
                           rot=(0.0, ang, 0.0), bevel=0.00025, mat=sh["bakelite_black"], col=col)

    sc.add_cylinder("HeadJewelBezel", 0.0074, 0.0044, (-0.114, hfy - 0.002, HZ - 0.023), rot=(math.pi * 0.5, 0.0, 0.0), segments=40, bevel=0.0008, mat=sh["chrome"], col=col)
    bpy.ops.mesh.primitive_uv_sphere_add(segments=32, ring_count=18, radius=0.0054,
                                         location=(-0.114, hfy - 0.0040, HZ - 0.023))
    hjw = bpy.context.active_object
    hjw.name = "HeadJewel"
    hjw.scale = (1.0, 0.72, 1.0)
    for p in hjw.data.polygons:
        p.use_smooth = True
    hjw.data.materials.append(ruby_mat)
    sc.link_obj(hjw, glow_col if glow_only else col)
    ac_bat_prof = [
        (0.0013, 0.000), (0.0014, 0.004), (0.0019, 0.0095),
        (0.0021, 0.0125), (0.0017, 0.0140), (0.0009, 0.0148),
    ]
    for ti, tx in enumerate((0.104, 0.124)):
        sc.add_cylinder(f"HeadTogWash_{ti}", 0.0052, 0.0009, (tx, hfy - 0.0016, HZ - 0.022), rot=(math.pi * 0.5, 0.0, 0.0), segments=32, mat=sh["steel"], col=col)
        sc.add_cylinder(f"HeadTogNut_{ti}", 0.0040, 0.0038, (tx, hfy - 0.0032, HZ - 0.022), rot=(math.pi * 0.5, 0.0, 0.0), segments=6, bevel=0.0004, mat=sh["chrome"], col=col)
        hbat = sc.add_turned_lathe(f"HeadTog_{ti}", ac_bat_prof, segments=28,
                                   location=(tx, hfy - 0.0024, HZ - 0.022), mat=sh["chrome"], col=col, cap_top=True)
        hbat.rotation_euler = Euler((math.pi * 0.5 - 0.32, 0.0, 0.0))
    # REAL recessed hollow top cooling vent cavity cleanly behind handle (+8 mm Tolex clearance!) + anchored steel louvers!
    top_z = head_base_z + head_foot_h + HH
    vent_y = 0.042
    vent_cut = sc.add_beveled_box("_HeadVentCut", (0.146, 0.036, 0.014), (0.0, vent_y, top_z - 0.0045), bevel=0.0, col=col)
    sc.apply_boolean_cut(head_shell, vent_cut, operation="DIFFERENCE", remove_cutter=True)
    vent_bezel = sc.add_beveled_box("HeadVentBezel", (0.156, 0.046, 0.0022), (0.0, vent_y, top_z + 0.0002),
                                    bevel=0.0006, segments=2, mat=sh["black_metal"], col=col)
    vent_bezel_cut = sc.add_beveled_box("_HeadVentBezCut", (0.146, 0.036, 0.008), (0.0, vent_y, top_z), bevel=0.0, col=col)
    sc.apply_boolean_cut(vent_bezel, vent_bezel_cut, operation="DIFFERENCE", remove_cutter=True)
    sc.add_beveled_box("HeadVentFloor", (0.150, 0.040, 0.0015), (0.0, vent_y, top_z - 0.0112),
                       bevel=0.0, mat=recess_mat, col=col)
    # Internal tube-amp power/output transformer bells & twin HV electrolytic caps visible through top vent!
    sc.add_beveled_box("HeadIntPwrXfmr", (0.042, 0.030, 0.0086), (-0.044, vent_y, top_z - 0.0066),
                       bevel=0.0008, mat=sh["black_metal"], col=col)
    sc.add_beveled_box("HeadIntOutXfmr", (0.036, 0.028, 0.0082), (0.046, vent_y, top_z - 0.0068),
                       bevel=0.0008, mat=sh["steel"], col=col)
    head_cap_m = sc.make_pbr_mat("AC_IntCap", (0.018, 0.048, 0.145), 0.12, 0.32)
    for ci, cx_i in enumerate((-0.008, 0.014)):
        sc.add_cylinder(f"HeadIntCap_{ci}", 0.0084, 0.0082, (cx_i, vent_y, top_z - 0.0068), segments=48, bevel=0.0007, mat=head_cap_m, col=col)
        sc.add_cylinder(f"HeadIntCapTop_{ci}", 0.0068, 0.0010, (cx_i, vent_y, top_z - 0.0024), segments=48, mat=sh["steel"], col=col)
    for li in range(5):
        ly = vent_y - 0.014 + li * 0.007
        # Flush 0.1mm press-fit into 0.146 opening (0.00mm air gap AND <0.15mm press-fit — zero float, zero clip!)
        sc.add_beveled_box(f"HeadVentSlat_{li}", (0.1462, 0.0032, 0.0016), (0.0, ly, top_z + 0.0004),
                           rot=(0.24, 0.0, 0.0), bevel=0.0004, mat=sh["steel"], col=col)
    # 2 chassis-retention bolts w/ cup washers on amp head top deck (authentic Marshall detail!)
    for sx in (-1.0, 1.0):
        sc.add_cylinder(f"HeadChasWash_{int(sx)}", 0.0048, 0.0012, (sx * 0.118, -0.022, top_z + 0.0006),
                        segments=32, mat=sh["steel"], col=col)
        sc.add_hex_screw(f"HeadChasBolt_{int(sx)}", (sx * 0.118, -0.022, top_z + 0.0014),
                         radius=0.0028, height=0.0018, mat=sh["chrome"], col=col)
    # Curved molded leather strap handle cleanly forward of HeadVentBezel (+8 mm clear!)
    hy = -0.003
    strap_pts = [
        (-0.0535, hy, top_z + 0.0068),
        (-0.040,  hy, top_z + 0.0112),
        ( 0.000,  hy, top_z + 0.0155),
        ( 0.040,  hy, top_z + 0.0112),
        ( 0.0535, hy, top_z + 0.0068),
    ]
    strap = sc.add_swept_tube("HeadHandle", strap_pts, 0.0048, mat=sh["rubber"], col=col)
    strap.scale = (1.0, 1.65, 1.0)
    strap.location = (0.0, 0.0, 0.0)
    for sx in (-1.0, 1.0):
        sc.add_beveled_box(f"HandleCap_{int(sx)}", (0.020, 0.026, 0.013), (sx * 0.062, hy, top_z + 0.0062),
                           bevel=0.0014, segments=2, mat=sh["chrome"], col=col)
        sc.add_cylinder(f"HandleScr_{int(sx)}", 0.0024, 0.0014, (sx * 0.064, hy, top_z + 0.0130),
                        segments=24, bevel=0.0006, mat=sh["steel"], col=col)

    # Rear amp head anodized service panel: 2x REAL hollow SPEAKER OUT 1/4" jacks + REAL hollow IEC C14 AC mains socket!
    ry = HD * 0.5 + 0.0005
    rz = HZ - 0.022
    head_rear_plate = sc.add_beveled_box("HeadRearPlate", (HW - 0.036, 0.0032, 0.044), (0.0, ry, rz),
                                         bevel=0.0010, mat=sh["black_metal"], col=col)
    head_rear_lbl = sc.add_rear_silkscreen("HeadRearSilk", HW - 0.040, 0.041, (0.0, ry + 0.00168, rz), TEX_DIR / "rear_ampcab_head.png", col)
    hr_tgts = [o for o in (head_rear_lbl, head_rear_plate, head_shell) if o is not None]
    for jx in (-0.088, -0.056):
        sc.add_hollow_trs_jack(f"HeadSpk_{jx:.3f}", (jx, ry + 0.0018, rz), "+Y",
                               hr_tgts, sh, col, scale=0.54)
    # REAL 11mm-deep hollow IEC C14 mains socket w/ 3 solid brass blades + bayonet FUSE holder!
    sc.add_fuse_holder("HeadFuse", (0.052, ry + 0.0018, rz), "+Y", sh, col, scale=0.92)
    sc.add_hollow_iec_c14((0.098, ry + 0.0018, rz), "+Y", hr_tgts, sh, col, name_pfx="HeadIEC")
    for sx in (-1.0, 1.0):
        for sz in (-1.0, 1.0):
            sc.add_hex_screw(f"HeadRearScr_{int(sx)}_{int(sz)}", (sx * (HW * 0.5 - 0.026), ry + 0.0018, rz + sz * 0.015),
                             radius=0.0018, height=0.0012, rot=(-math.pi * 0.5, 0.0, 0.0), mat=sh["chrome"], col=col)

    if rig_mode == "head":
        cam_tgt, cam_pos, lens, rig_scale = (0.0, -0.006, top_z * 0.48), (0.24, -0.74, 0.255), 52.0, 0.85
    elif rig_mode == "combo":
        cam_tgt, cam_pos, lens, rig_scale = (0.0, -0.004, (FH + CH + head_foot_h + HH) * 0.48), (0.36, -1.04, 0.360), 50.0, 0.98
    else:
        cam_tgt, cam_pos, lens, rig_scale = (0.0, 0.0, 0.175), (0.44, -1.24, 0.425), 50.0, 1.10

    rig, cam = _finish_studio(scene, cam_tgt, cam_pos, lens, rig_scale,
                              _theme_exposure(theme), True, 72)
    return scene, rig, cam, col, glow_col, {
        "jewel": (-0.114, hfy - 0.0044, HZ - 0.023),
    }


def _save_extra_layout(layout: dict):
    (SCRIPT_DIR / "extra_layout.json").write_text(json.dumps(layout, indent=2), encoding="utf-8")
    print("  [extra] wrote extra_layout.json")


def _crop_save(src: Path, dst: Path, rect_norm, out_w: int, out_h: int):
    from PIL import Image
    im = Image.open(src).convert("RGBA")
    w, h = im.size
    u0, v0, u1, v1 = rect_norm
    c = im.crop((int(round(u0 * w)), int(round(v0 * h)), int(round(u1 * w)), int(round(v1 * h))))
    if c.size != (out_w, out_h):
        c = c.resize((out_w, out_h), Image.Resampling.LANCZOS)
    c.save(dst, optimize=True)


def run_preview():
    PREVIEW_DIR.mkdir(parents=True, exist_ok=True)
    for name, blend_fn, fn in (
        ("preamp", "preamp_master.blend", lambda t: build_preamp(t, 27.0)),
        ("dibox", "dibox_master.blend", lambda t: build_dibox(t, 0)),
        ("xfmr", "xfmr_master.blend", lambda t: build_transformer(t, 2)),
        ("transistor", "transistor_master.blend", lambda t: build_transistor(t, 0)),
        ("ampcab", "ampcab_master.blend", lambda t: build_ampcab(t, "stack")),
    ):
        for theme in ("darkMetal", "ivory"):
            res = fn(theme)
            scene, rig = res[0], res[1]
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
    layout: dict = {"tileW": TILE_W, "tileH": TILE_H, "glowW": 280, "glowH": 160}

    # 1. Preamp: 6 theme bases (knob hidden) + 6 holdout gain knob rotation frames
    pre_knob_rect = None
    for i, theme in enumerate(sc.THEMES):
        scene, rig, cam, col, knob_col, meta = build_preamp(theme, 27.0)
        if i == 0:
            vu_x, vu_y, vu_z, vu_r = meta["vu"]
            layout["preampVu"] = _project_vu_dict(scene, cam, vu_x, vu_y, vu_z, vu_r)
            layout["preampLeds"] = [[round(v, 6) for v in sc.world_to_uv(scene, cam, p)] for p in meta["leds"]]
            kx, ky, kz = meta["knobCenter"]
            kpts = [(kx + dx, ky + dy, kz + dz)
                    for dx in (-0.025, 0.025) for dy in (-0.020, 0.012) for dz in (-0.025, 0.025)]
            uvs = [sc.world_to_uv(scene, cam, p) for p in kpts]
            pad = 0.018
            pre_knob_rect = [
                round(max(0.0, min(u for u, _ in uvs) - pad), 6),
                round(max(0.0, min(v for _, v in uvs) - pad), 6),
                round(min(1.0, max(u for u, _ in uvs) + pad), 6),
                round(min(1.0, max(v for _, v in uvs) + pad), 6),
            ]
            layout["preampKnobRect"] = pre_knob_rect
        if theme == "darkMetal":
            bpy.ops.file.pack_all()
            bpy.ops.wm.save_as_mainfile(filepath=str(SCRIPT_DIR / "preamp_master.blend"))
        sc.set_collection_visibility(knob_col, False)
        out_p = TMP_DIR / f"preamp_{i}_{theme}.png"
        sc.render_to(scene, out_p)
        print(f"  [preamp] {out_p.name}")

    for ki, deg in enumerate((-135.0, -81.0, -27.0, 27.0, 81.0, 135.0)):
        scene, rig, cam, col, knob_col, _ = build_preamp("darkMetal", deg)
        sc.set_collection_holdout(col, True)
        rig["ground"].hide_render = True
        raw_p = TMP_DIR / f"preamp_knob_{ki}_raw.png"
        sc.render_to(scene, raw_p)
        print(f"  [preamp] {raw_p.name}")

    # 2. DI Box: 6 clean theme bases (both toggle bats hidden) + 6 holdout plug/toggle overlays
    for i, theme in enumerate(sc.THEMES):
        scene, rig, cam, col, ov_col, meta = build_dibox(theme, -2)
        if i == 0:
            layout["diboxLeds"] = [[round(v, 6) for v in sc.world_to_uv(scene, cam, p)] for p in meta["leds"]]
        if theme == "darkMetal":
            bpy.ops.file.pack_all()
            bpy.ops.wm.save_as_mainfile(filepath=str(SCRIPT_DIR / "dibox_master.blend"))
        out_p = TMP_DIR / f"dibox_{i}_{theme}.png"
        sc.render_to(scene, out_p)
        print(f"  [dibox] {out_p.name}")

    for si in range(6):
        scene, rig, cam, col, ov_col, _ = build_dibox("darkMetal", si)
        sc.set_collection_holdout(col, True)
        rig["ground"].hide_render = True
        out_p = TMP_DIR / f"dibox_state_{si}.png"
        sc.render_to(scene, out_p)
        print(f"  [dibox] {out_p.name}")

    # 3. Transformer: 6 theme bases (empty deck for Off) + 5 holdout transformer loadouts
    for i, theme in enumerate(sc.THEMES):
        scene, rig, cam, col, mdl_col, meta = build_transformer(theme, 2 if theme == "darkMetal" else -1)
        if i == 0:
            layout["xfmrVus"] = [_project_vu_dict(scene, cam, *v) for v in meta["vus"]]
        if theme == "darkMetal":
            bpy.ops.file.pack_all()
            bpy.ops.wm.save_as_mainfile(filepath=str(SCRIPT_DIR / "xfmr_master.blend"))
            sc.set_collection_visibility(mdl_col, False)
        out_p = TMP_DIR / f"xfmr_{i}_{theme}.png"
        sc.render_to(scene, out_p)
        print(f"  [xfmr] {out_p.name}")

    for mi in range(5):
        scene, rig, cam, col, mdl_col, _ = build_transformer("darkMetal", mi)
        sc.set_collection_holdout(col, True)
        rig["ground"].hide_render = True
        out_p = TMP_DIR / f"xfmr_model_{mi}.png"
        sc.render_to(scene, out_p)
        print(f"  [xfmr] {out_p.name}")

    # 4. Transistor: 6 theme bases (empty terraces/pads for Off) + 4 holdout semiconductor loadouts
    for i, theme in enumerate(sc.THEMES):
        scene, rig, cam, col, mdl_col, meta = build_transistor(theme, 0 if theme == "darkMetal" else -1)
        if i == 0:
            layout["transistorJewel"] = [round(v, 6) for v in sc.world_to_uv(scene, cam, meta["jewel"])]
        if theme == "darkMetal":
            bpy.ops.file.pack_all()
            bpy.ops.wm.save_as_mainfile(filepath=str(SCRIPT_DIR / "transistor_master.blend"))
            sc.set_collection_visibility(mdl_col, False)
        out_p = TMP_DIR / f"transistor_{i}_{theme}.png"
        sc.render_to(scene, out_p)
        print(f"  [transistor] {out_p.name}")

    for mi in range(4):
        scene, rig, cam, col, mdl_col, _ = build_transistor("darkMetal", mi)
        sc.set_collection_holdout(col, True)
        rig["ground"].hide_render = True
        out_p = TMP_DIR / f"transistor_model_{mi}.png"
        sc.render_to(scene, out_p)
        print(f"  [transistor] {out_p.name}")

    # 5. Amp & Cab: 3 rig modes (head / combo 2x12 / stack 4x12) x 6 themes + 3 emissive glow passes
    amp_jewels = []
    for r_idx, rig_mode in enumerate(("head", "combo", "stack")):
        pfx = "ampcab" if rig_mode == "stack" else f"ampcab_{rig_mode}"
        for i, theme in enumerate(sc.THEMES):
            scene, rig, cam, col, glow_col, meta = build_ampcab(theme, rig_mode, glow_only=False)
            if i == 0:
                amp_jewels.append([round(v, 6) for v in sc.world_to_uv(scene, cam, meta["jewel"])])
            if rig_mode == "stack" and theme == "darkMetal":
                bpy.ops.file.pack_all()
                bpy.ops.wm.save_as_mainfile(filepath=str(SCRIPT_DIR / "ampcab_master.blend"))
            out_p = TMP_DIR / f"{pfx}_{i}_{theme}.png"
            sc.render_to(scene, out_p)
            print(f"  [ampcab:{rig_mode}] {out_p.name}")

        # Pure emissive glow pass (280x160 RGB on black, later converted to straight-alpha RGBA)
        scene, rig, cam, col, glow_col, _ = build_ampcab("darkMetal", rig_mode, glow_only=True)
        sc.set_collection_holdout(col, True)
        sc.setup_cycles_optix(scene, width=280, height=160, samples=28, transparent=False, exposure=0.0)
        rig["ground"].hide_render = True
        for o in bpy.data.objects:
            if o.type == "LIGHT":
                o.hide_render = True
        for n in scene.world.node_tree.nodes:
            if n.type == "BACKGROUND":
                n.inputs["Strength"].default_value = 0.0
        out_g = TMP_DIR / f"ampcab_glow_{r_idx}.png"
        sc.render_to(scene, out_g)
        print(f"  [ampcab:{rig_mode}] {out_g.name}")

    layout["ampcabJewels"] = amp_jewels
    _save_extra_layout(layout)


def _add_sm57_mic(name_pfx: str, mx: float, my: float, mz: float, yaw_rad: float, sh, col) -> None:
    """Compact Shure SM57-style dynamic mic + weighted studio tripod stand + XLR cable."""
    # Tripod base resting cleanly at z = 0.000
    sc.add_cylinder(f"{name_pfx}_Base", 0.015, 0.010, (mx, my, 0.005), segments=32, bevel=0.0012, mat=sh["black_metal"], col=col)
    for li in range(3):
        la = yaw_rad + li * (2.0 * math.pi / 3.0) + 0.52
        sc.add_beveled_box(f"{name_pfx}_Leg_{li}", (0.044, 0.006, 0.005),
                           (mx + math.cos(la) * 0.022, my + math.sin(la) * 0.022, 0.0025),
                           rot=(0.0, 0.0, la), bevel=0.0008, mat=sh["black_metal"], col=col)
    sc.add_cylinder(f"{name_pfx}_Pole", 0.0036, max(0.02, mz - 0.008), (mx, my, (mz + 0.008) * 0.5),
                    segments=24, mat=sh["chrome"], col=col)
    sc.add_beveled_box(f"{name_pfx}_Clip", (0.013, 0.016, 0.016), (mx, my, mz),
                       rot=(0.0, 0.0, yaw_rad), bevel=0.0015, mat=sh["black_metal"], col=col)
    # Tapered black body angled toward speaker grille (+Y)
    body = sc.add_turned_lathe(
        f"{name_pfx}_Body",
        [(0.0068, -0.042), (0.0076, -0.016), (0.0086, 0.016), (0.0096, 0.028), (0.0096, 0.042)],
        segments=32, location=(mx, my, mz + 0.006), mat=sh["black_metal"], col=col, cap_top=True,
    )
    body.rotation_euler = Euler((-math.pi * 0.5, 0.0, yaw_rad))
    grille = sc.add_cylinder(f"{name_pfx}_Grille", 0.0098, 0.016,
                             (mx - math.sin(yaw_rad) * 0.048, my + math.cos(yaw_rad) * 0.048, mz + 0.006),
                             rot=(math.pi * 0.5, 0.0, yaw_rad), segments=32, bevel=0.0010, mat=sh["steel"], col=col)
    grille.name = f"{name_pfx}_Grille"
    # Trailing black XLR mic cable to studio floor
    sc.add_swept_tube(
        f"{name_pfx}_Cable",
        [
            (mx + math.sin(yaw_rad) * 0.042, my - math.cos(yaw_rad) * 0.042, mz + 0.004),
            (mx + math.sin(yaw_rad) * 0.058, my - math.cos(yaw_rad) * 0.062, max(0.012, mz * 0.45)),
            (mx - 0.032, my - 0.072, 0.004),
            (mx - 0.088, my - 0.068, 0.004),
        ],
        0.0028, mat=sh["rubber"], col=col,
    )


def _add_ribbon_mic(name_pfx: str, mx: float, my: float, mz: float, yaw_rad: float, sh, col) -> None:
    """Royer R-121-style vertical brushed-silver ribbon mic on compact stand."""
    sc.add_cylinder(f"{name_pfx}_Base", 0.017, 0.011, (mx, my, 0.0055), segments=32, bevel=0.0014, mat=sh["black_metal"], col=col)
    for li in range(3):
        la = yaw_rad + li * (2.0 * math.pi / 3.0) + 0.35
        sc.add_beveled_box(f"{name_pfx}_Leg_{li}", (0.048, 0.006, 0.005),
                           (mx + math.cos(la) * 0.024, my + math.sin(la) * 0.024, 0.0025),
                           rot=(0.0, 0.0, la), bevel=0.0008, mat=sh["black_metal"], col=col)
    sc.add_cylinder(f"{name_pfx}_Pole", 0.0038, max(0.02, mz - 0.026), (mx, my, (mz - 0.010) * 0.5),
                    segments=24, mat=sh["black_metal"], col=col)
    sc.add_beveled_box(f"{name_pfx}_Mount", (0.028, 0.012, 0.016), (mx, my, mz - 0.026),
                       rot=(0.0, 0.0, yaw_rad), bevel=0.0015, mat=sh["black_metal"], col=col)
    sc.add_cylinder(f"{name_pfx}_Body", 0.0105, 0.086, (mx, my, mz + 0.018),
                    segments=36, bevel=0.0016, mat=sh["chrome"], col=col)
    for si in range(6):
        sc.add_beveled_box(f"{name_pfx}_Slot_{si}", (0.013, 0.022, 0.0028),
                           (mx, my, mz + 0.006 + si * 0.0075),
                           rot=(0.0, 0.0, yaw_rad), bevel=0.0003, mat=sh["black_metal"], col=col)
    sc.add_cylinder(f"{name_pfx}_TopCap", 0.0106, 0.005, (mx, my, mz + 0.062),
                    segments=36, bevel=0.0012, mat=sh["steel"], col=col)


def _add_condenser_mic(name_pfx: str, mx: float, my: float, mz: float, yaw_rad: float, sh, col) -> None:
    """U47/C414-style large-diaphragm brushed-nickel/brass studio condenser mic."""
    sc.add_cylinder(f"{name_pfx}_Base", 0.016, 0.010, (mx, my, 0.005), segments=32, bevel=0.0012, mat=sh["black_metal"], col=col)
    for li in range(3):
        la = yaw_rad + li * (2.0 * math.pi / 3.0)
        sc.add_beveled_box(f"{name_pfx}_Leg_{li}", (0.044, 0.006, 0.005),
                           (mx + math.cos(la) * 0.022, my + math.sin(la) * 0.022, 0.0025),
                           rot=(0.0, 0.0, la), bevel=0.0008, mat=sh["black_metal"], col=col)
    sc.add_cylinder(f"{name_pfx}_Pole", 0.0038, max(0.02, mz - 0.032), (mx, my, (mz - 0.016) * 0.5),
                    segments=24, mat=sh["chrome"], col=col)
    # Shock mount basket
    sc.add_turned_lathe(f"{name_pfx}_Shock", [
        (0.024, -0.006), (0.028, -0.006), (0.028, 0.006), (0.024, 0.006),
    ], segments=36, location=(mx, my, mz - 0.008), mat=sh["black_metal"], col=col)
    sc.add_cylinder(f"{name_pfx}_Body", 0.0165, 0.068, (mx, my, mz + 0.002),
                    segments=40, bevel=0.0014, mat=sh["steel"], col=col)
    sc.add_cylinder(f"{name_pfx}_Head", 0.0175, 0.038, (mx, my, mz + 0.054),
                    segments=40, bevel=0.0032, mat=sh["brass"], col=col)
    sc.add_cylinder(f"{name_pfx}_HeadBand", 0.0182, 0.004, (mx, my, mz + 0.036),
                    segments=40, mat=sh["chrome"], col=col)


def run_variants():
    TMP_DIR.mkdir(parents=True, exist_ok=True)
    sh = sc.make_shared_mats()

    # 1. Preamp 3 holdout toggle / XLR cable overlays
    for pi in range(3):
        scene, rig, cam, col, knob_col, meta = build_preamp("darkMetal", 27.0)
        sc.set_collection_holdout(col, True)
        sc.set_collection_visibility(knob_col, False)
        rig["ground"].hide_render = True
        ov_col = sc.create_collection("PreToggleOverlay")
        sh = sc.make_shared_mats()
        W, D, FH, BH = 0.312, 0.214, 0.016, 0.088
        FY, CZ = -D * 0.5, FH + BH * 0.5
        if pi == 0:
            # Neutrik male XLR mic plug + braided studio cable curving out of (-0.105, FY-0.0024, CZ-0.002)
            jx, jz = -0.105, CZ - 0.002
            sc.add_cylinder("PreXlrSleeve", 0.0086, 0.032, (jx, FY - 0.018, jz),
                            rot=(math.pi * 0.5, 0.0, 0.0), segments=32, bevel=0.0010, mat=sh["black_metal"], col=ov_col)
            sc.add_cylinder("PreXlrRing", 0.0092, 0.0045, (jx, FY - 0.004, jz),
                            rot=(math.pi * 0.5, 0.0, 0.0), segments=32, mat=sh["chrome"], col=ov_col)
            sc.add_cylinder("PreXlrBoot", 0.0068, 0.018, (jx, FY - 0.042, jz),
                            rot=(math.pi * 0.5, 0.0, 0.0), segments=24, bevel=0.0012, mat=sh["rubber"], col=ov_col)
            sc.add_swept_tube("PreXlrCable", [
                (jx, FY - 0.050, jz),
                (jx - 0.006, FY - 0.072, jz - 0.008),
                (jx - 0.024, FY - 0.098, 0.014),
                (jx - 0.056, FY - 0.118, 0.0045),
                (jx - 0.094, FY - 0.126, 0.0045),
            ], 0.0034, mat=sh["rubber"], col=ov_col)
        elif pi == 1:
            # Distortion / Drive engaged: center toggle UP + glowing warm amber bezel ring
            tx = 0.024
            amb_em = sc.make_pbr_mat("Pre_DriveEm", (1.0, 0.44, 0.06), 0.0, 0.08,
                                     emission_color=(1.0, 0.48, 0.08), emission_strength=4.5)
            sc.add_turned_lathe("PreDrvRing", [(0.0048, 0.0), (0.0076, 0.0), (0.0076, 0.0022), (0.0048, 0.0022)],
                                segments=32, location=(tx, FY - 0.0030, CZ - 0.017), rot=(math.pi * 0.5, 0.0, 0.0), mat=amb_em, col=ov_col)
            bat = sc.add_cylinder("PreDrvBat", 0.0022, 0.018, (tx, FY - 0.010, CZ + 0.006),
                                  segments=20, bevel=0.0007, mat=sh["chrome"], col=ov_col)
            bat.rotation_euler = Euler((math.pi * 0.5 + 0.48, 0.0, 0.0))
        else:
            # Heavy crunch / pad engaged: right toggle UP + crimson overdrive bezel ring
            tx = 0.046
            red_em = sc.make_pbr_mat("Pre_CrunchEm", (1.0, 0.14, 0.08), 0.0, 0.08,
                                     emission_color=(1.0, 0.16, 0.08), emission_strength=4.8)
            sc.add_turned_lathe("PreCrRing", [(0.0048, 0.0), (0.0076, 0.0), (0.0076, 0.0022), (0.0048, 0.0022)],
                                segments=32, location=(tx, FY - 0.0030, CZ - 0.017), rot=(math.pi * 0.5, 0.0, 0.0), mat=red_em, col=ov_col)
            bat = sc.add_cylinder("PreCrBat", 0.0022, 0.018, (tx, FY - 0.010, CZ + 0.006),
                                  segments=20, bevel=0.0007, mat=sh["chrome"], col=ov_col)
            bat.rotation_euler = Euler((math.pi * 0.5 + 0.48, 0.0, 0.0))
        out_p = TMP_DIR / f"preamp_toggle_{pi}.png"
        sc.render_to(scene, out_p)
        print(f"  [preamp] {out_p.name}")

    # 2. Amp & Cab 4 holdout microphone overlays (0..2 = stack cam, 3 = combo cam)
    for mi, (rig_mode, kind) in enumerate((("stack", "sm57"), ("stack", "ribbon"), ("stack", "dual"), ("combo", "sm57"))):
        scene, rig, cam, col, glow_col, _ = build_ampcab("darkMetal", rig_mode, glow_only=False)
        sc.set_collection_holdout(col, True)
        sc.set_collection_visibility(glow_col, False)
        rig["ground"].hide_render = True
        mic_col = sc.create_collection("AmpMicOverlay")
        sh = sc.make_shared_mats()
        if kind == "sm57":
            mz = 0.095 if rig_mode == "stack" else 0.072
            _add_sm57_mic(f"Mic_{mi}", -0.078, -0.172, mz, -0.14, sh, mic_col)
        elif kind == "ribbon":
            _add_ribbon_mic(f"Mic_{mi}", 0.068, -0.176, 0.092, 0.16, sh, mic_col)
        else:
            _add_sm57_mic(f"Mic_{mi}_A", -0.088, -0.172, 0.094, -0.16, sh, mic_col)
            _add_condenser_mic(f"Mic_{mi}_B", 0.096, -0.186, 0.096, 0.22, sh, mic_col)
        out_m = TMP_DIR / f"ampcab_mic_{mi}.png"
        sc.render_to(scene, out_m)
        print(f"  [ampcab] {out_m.name}")


if __name__ == "__main__":
    mode = sys.argv[sys.argv.index("--") + 1] if "--" in sys.argv else "preview"
    if mode in ("full", "--batch", "batch"):
        run_full()
        run_variants()
    elif mode == "variants":
        run_variants()
    else:
        run_preview()
