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
    sc.add_cylinder(f"{name_pfx}_Brass", radius + 0.0042, 0.0052, (cx, fy - 0.0002, vz),
                    rot=(math.pi * 0.5, 0.0, 0.0), segments=48, bevel=0.0012, mat=sh["brass"], col=col)
    sc.add_cylinder(f"{name_pfx}_Ring", radius + 0.0018, 0.0064, (cx, fy - 0.0008, vz),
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
    # Pivot cap sits cleanly at amp_vu_dial.png arc center (-0.72*r); JUCE draws live needle!
    piv_z = vz - radius * 0.72
    if draw_needle:
        ang = -0.20
        needle_len = radius * 1.18
        mid_x = cx + math.sin(ang) * needle_len * 0.5
        mid_z = piv_z + math.cos(ang) * needle_len * 0.5
        sc.add_beveled_box(f"{name_pfx}_Needle", (0.0009, 0.0006, needle_len),
                           (mid_x, fy - 0.0049, mid_z),
                           rot=(0.0, ang, 0.0), bevel=0.0, mat=sh["black_metal"], col=col)
    sc.add_cylinder(f"{name_pfx}_PivotOuter", radius * 0.16, 0.0014, (cx, fy - 0.0051, piv_z),
                    rot=(math.pi * 0.5, 0.0, 0.0), segments=24, bevel=0.0003, mat=sh["black_metal"], col=col)
    sc.add_cylinder(f"{name_pfx}_PivotPin", radius * 0.06, 0.0018, (cx, fy - 0.0053, piv_z),
                    rot=(math.pi * 0.5, 0.0, 0.0), segments=16, mat=sh["brass"], col=col)
    sc.add_cylinder(f"{name_pfx}_Glass", radius + 0.0002, 0.0013, (cx, fy - 0.0062, vz),
                    rot=(math.pi * 0.5, 0.0, 0.0), segments=48, bevel=0.00025, mat=vu_glass, col=col)


def _add_preamp_gain_knob(gx, fy, gz, gain_deg: float, marconi_red, white_idx, sh, col):
    sc.add_cylinder("GainSkirt", 0.0205, 0.006, (gx, fy - 0.005, gz), rot=(math.pi * 0.5, 0.0, 0.0), segments=48, bevel=0.001, mat=sh["black_metal"], col=col)
    sc.add_knurled_cylinder("GainRed", 0.0155, 0.019, ribs=16, rib_depth=0.0012,
                            location=(gx, fy - 0.015, gz), rot=(math.pi * 0.5, 0.0, 0.0), bevel=0.0008, mat=marconi_red, col=col)
    ptr_ang = math.radians(gain_deg)
    ptr_off_x = math.sin(ptr_ang) * 0.0108
    ptr_off_z = math.cos(ptr_ang) * 0.0108
    sc.add_beveled_box("GainPtr", (0.0044, 0.0085, 0.0180), (gx + ptr_off_x, fy - 0.021, gz + ptr_off_z),
                       rot=(0.0, ptr_ang, 0.0), bevel=0.001, mat=marconi_red, col=col)
    line_off_x = math.sin(ptr_ang) * 0.0138
    line_off_z = math.cos(ptr_ang) * 0.0138
    sc.add_beveled_box("GainPtrLine", (0.0013, 0.0014, 0.0108), (gx + line_off_x, fy - 0.0252, gz + line_off_z),
                       rot=(0.0, ptr_ang, 0.0), bevel=0.0002, mat=white_idx, col=col)
    sc.add_cylinder("GainTrimCollar", 0.0095, 0.003, (gx, fy - 0.0245, gz), rot=(math.pi * 0.5, 0.0, 0.0), segments=40, bevel=0.0004, mat=sh["chrome"], col=col)
    sc.add_knurled_cylinder("GainTrim", 0.0082, 0.010, ribs=28, rib_depth=0.00028,
                            location=(gx, fy - 0.027, gz), rot=(math.pi * 0.5, 0.0, 0.0), bevel=0.0006, mat=sh["brass"], col=col)
    trim_ang = math.radians(gain_deg * 0.45 - 24.0)
    sc.add_beveled_box("GainTrimIdx", (0.00075, 0.0008, 0.0056),
                       (gx + math.sin(trim_ang) * 0.0042, fy - 0.0320, gz + math.cos(trim_ang) * 0.0042),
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

    # Main shell + thick chamfered side cheeks + framed punched cooling louvers
    pre_core = sc.add_beveled_box("PreCore", (W - 0.036, D - 0.008, BH), (0.0, 0.0, CZ), bevel=0.0008, segments=2, mat=shell_mat, col=col)
    for sx in (-1.0, 1.0):
        sc.add_beveled_box(f"PreCheek_{int(sx)}", (0.020, D, BH + 0.004), (sx * (W * 0.5 - 0.010), 0.0, CZ),
                           bevel=0.0009, segments=2, mat=cheek_mat, col=col)
        sc.add_beveled_box(f"PreSideVentFrame_{int(sx)}", (0.0012, 0.098, 0.056), (sx * (W * 0.5 - 0.0001), 0.012, CZ),
                           bevel=0.00035, segments=2, mat=sh["black_metal"], col=col)
        sc.add_vent_louvers(f"PreLouvers_{int(sx)}", 5, 0.088, 0.0040, 0.010,
                            location=(sx * (W * 0.5 + 0.0003), 0.012, CZ), axis="side", mat=recess_mat, col=col)
    sc.add_beveled_box("PreTopVentFrame", (0.156, 0.104, 0.0010), (0.0, 0.042, FH + BH - 0.0001),
                       bevel=0.0003, segments=2, mat=sh["black_metal"], col=col)
    sc.add_vent_louvers("PreTopLouvers", 8, 0.145, 0.0042, 0.012,
                        location=(0.0, 0.042, FH + BH + 0.0002), axis="top_x", mat=recess_mat, col=col)

    # Brushed faceplate + black trim bezel + corner hex bolts WITH real recessed 3D Allen sockets & flat washers
    pre_bezel = sc.add_beveled_box("PreBezel", (W - 0.038, 0.008, BH - 0.008), (0.0, FY + 0.002, CZ), bevel=0.0008, segments=2, mat=sh["black_metal"], col=col)
    pre_face = sc.add_uv_plane("PreFace", W - 0.046, BH - 0.016, (0.0, FY - 0.0024, CZ),
                               rot=(math.pi * 0.5, 0.0, 0.0), mat=face_mat, col=col)
    for sx in (-1.0, 1.0):
        for sz in (-1.0, 1.0):
            bx, bz = sx * (W * 0.5 - 0.028), CZ + sz * (BH * 0.5 - 0.013)
            sc.add_cylinder(f"FaceWash_{int(sx)}_{int(sz)}", 0.0040, 0.0008, (bx, FY - 0.0028, bz),
                            rot=(math.pi * 0.5, 0.0, 0.0), segments=28, mat=sh["steel"], col=col)
            sc.add_hex_screw(f"FaceBolt_{int(sx)}_{int(sz)}", (bx, FY - 0.0034, bz),
                             radius=0.0025, height=0.0018, rot=(math.pi * 0.5, 0.0, 0.0), mat=sh["chrome"], col=col)
        # Side walnut-cheek mounting bolts + flat washers
        for sy, sz in ((-0.072, CZ + 0.024), (-0.072, CZ - 0.024), (0.072, CZ + 0.024), (0.072, CZ - 0.024)):
            sc.add_cylinder(f"CheekWash_{int(sx)}_{sy:.2f}_{sz:.2f}", 0.0036, 0.0008, (sx * (W * 0.5 + 0.0002), sy, sz),
                            rot=(0.0, sx * math.pi * 0.5, 0.0), segments=24, mat=sh["brass"] if theme in ("ivory", "user") else sh["steel"], col=col)
            sc.add_hex_screw(f"CheekBolt_{int(sx)}_{sy:.2f}_{sz:.2f}", (sx * (W * 0.5 + 0.0007), sy, sz),
                             radius=0.0022, height=0.0016, rot=(0.0, sx * math.pi * 0.5, 0.0), mat=sh["chrome"], col=col)

    # Authentic Neutrik D-series female XLR with REAL hollow bezel cup & 3 deep hollow pin tunnels!
    xz = CZ - 0.002
    sc.add_hollow_xlr_female(
        (-0.102, FY - 0.0024, xz),
        [pre_face, pre_bezel, pre_core],
        sh, recess_mat,
        TEX_DIR / "preamp_xlr_insert.png",
        TEX_DIR / "preamp_xlr_push.png",
        col,
    )

    # Shaft bushing behind knob overlay so empty base looks mechanically finished
    gx, gz = -0.048, CZ - 0.002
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
        sc.add_cylinder(f"TogWash_{i}", 0.0056, 0.0010, (tx, FY - 0.0029, CZ - 0.001), rot=(math.pi * 0.5, 0.0, 0.0), segments=32, mat=sh["steel"], col=col)
        sc.add_cylinder(f"TogNut_{i}", 0.0043, 0.0044, (tx, FY - 0.0048, CZ - 0.001), rot=(math.pi * 0.5, 0.0, 0.0), segments=6, bevel=0.0005, mat=sh["chrome"], col=col)
        bat = sc.add_turned_lathe(f"TogBat_{i}", bat_prof, segments=28,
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
    sc.add_hollow_xlr_female((-0.090, ry + 0.0016, CZ), [pre_rear, pre_core], sh, recess_mat,
                             None, None, col, facing="+Y", name_pfx="PreRearIn", scale=0.90)
    sc.add_hollow_xlr_male("PreRearOut", (-0.046, ry + 0.0016, CZ), "+Y", [pre_rear, pre_core],
                           sh, recess_mat, col, scale=0.90)
    sc.add_hollow_trs_jack("PreRearTRS", (0.004, ry + 0.0016, CZ), "+Y", [pre_rear, pre_core], sh, col, scale=0.64)
    sc.add_fuse_holder("PreFuse", (0.044, ry + 0.0016, CZ), "+Y", sh, col, scale=0.95)
    sc.add_hollow_iec_c14((0.090, ry + 0.0016, CZ), "+Y", [pre_rear, pre_core], sh, col, name_pfx="PreIEC")
    for sx in (-1.0, 1.0):
        for sz in (-1.0, 1.0):
            sc.add_hex_screw(f"PreRearScr_{int(sx)}_{int(sz)}", (sx * 0.118, ry + 0.0016, CZ + sz * 0.029),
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

    # Recessed high-contrast silkscreen top plate + 4 corner fasteners w/ real 3D Allen sockets
    sc.add_uv_plane("DITopPlate", W - 0.036, D - 0.022, (0.0, 0.0, FH + BH + 0.0005), mat=top_mat, col=col)
    for sx in (-1.0, 1.0):
        for sy in (-1.0, 1.0):
            txb, tyb = sx * (W * 0.5 - 0.025), sy * (D * 0.5 - 0.018)
            sc.add_hex_screw(f"DITopBolt_{int(sx)}_{int(sy)}", (txb, tyb, FH + BH + 0.0010),
                             radius=0.0020, height=0.0012, mat=sh["steel"], col=col)

    # Recessed front steel plate with crisp INPUT / THRU / PAD -15dB silkscreen + 4 corner screws
    di_front_recess = sc.add_beveled_box("DIFrontRecess", (W - 0.042, 0.008, BH - 0.016), (0.0, FY + 0.004, FH + BH * 0.50),
                                         bevel=0.0015, mat=recess_mat, col=col)
    di_front_face = sc.add_uv_plane("DIFrontFace", W - 0.048, BH - 0.020, (0.0, FY - 0.0004, FH + BH * 0.50),
                                    rot=(math.pi * 0.5, 0.0, 0.0), mat=front_mat, col=col)
    for sx in (-1.0, 1.0):
        for sz in (-1.0, 1.0):
            fxb, fzb = sx * (W * 0.5 - 0.029), FH + BH * 0.50 + sz * 0.019
            sc.add_hex_screw(f"DIFrontBolt_{int(sx)}_{int(sz)}", (fxb, FY - 0.0008, fzb),
                             radius=0.0018, height=0.0012, rot=(math.pi * 0.5, 0.0, 0.0), mat=sh["chrome"], col=col)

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
    sc.add_cylinder("TopGndWash", 0.0064, 0.0009, (0.047, -0.022, FH + BH + 0.0010), segments=32, mat=sh["steel"], col=col)
    sc.add_cylinder("TopGndNut", 0.0050, 0.0048, (0.047, -0.022, FH + BH + 0.0032), segments=6, bevel=0.0005, mat=sh["chrome"], col=col)
    tbat = sc.add_turned_lathe("TopGndBat", di_bat_prof, segments=28,
                               location=(0.047, -0.022, FH + BH + 0.0030), mat=sh["chrome"], col=ov_col if state_overlay in (4, 5) else col, cap_top=True)
    tbat.rotation_euler = Euler((-0.36 if state_overlay == 5 else 0.28, 0.0, 0.0))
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
    sc.add_hollow_xlr_male("DIXlrOut", (-0.046, ry + 0.0016, rz), "+Y", [di_rear, di_core],
                           sh, recess_mat, col, scale=0.88)
    sc.add_hollow_trs_jack("DILinkOut", (0.026, ry + 0.0016, rz), "+Y", [di_rear, di_core], sh, col, scale=0.64)
    sc.add_gnd_thumbscrew("DIGnd", (0.072, ry + 0.0016, rz), "+Y", sh, col, scale=0.95)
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
                            segments=20, mat=washer_mat, col=col)
            sc.add_hex_screw(f"{name}_FootBolt_{int(sx)}_{int(sy)}", (bx, by, base_top + 0.0009),
                             radius=0.0026, height=0.0020, mat=bolt_mat, col=col)

    # Dense, tightly stacked silicon-steel / permalloy E-I lamination core (16 real plates!)
    lam_z0 = z0 + 0.008
    lam_step = 0.0042
    for i in range(16):
        lz = lam_z0 + i * lam_step
        sc.add_beveled_box(f"{name}_Lam_{i}", (w, d * 0.54, 0.0037), (cx, cy, lz), bevel=0.0004, mat=core_mat, col=col)

    # Solid core coil bobbin protruding cleanly out front & back around the center E-leg
    coil_cy = cy
    coil_z = lam_z0 + 7.5 * lam_step
    coil_h = 0.056
    # Black phenolic bobbin end cheeks
    for bz in (coil_z - coil_h * 0.5 - 0.002, coil_z + coil_h * 0.5 + 0.002):
        sc.add_cylinder(f"{name}_BobCheek_{bz:.3f}", 0.036, 0.004, (cx, coil_cy, bz),
                        segments=48, bevel=0.0008, mat=bell_mat, col=col)
    # Dense varnished enameled copper winding cylinder + kraft-paper edge collars & center band
    sc.add_cylinder(f"{name}_CopperCoil", 0.0335, coil_h, (cx, coil_cy, coil_z),
                    segments=64, bevel=0.0022, mat=copper_mat, col=col)
    for k_tag, kz, kh in (("Mid", coil_z, 0.011), ("Bot", coil_z - coil_h * 0.5 + 0.0045, 0.0085), ("Top", coil_z + coil_h * 0.5 - 0.0045, 0.0065)):
        sc.add_cylinder(f"{name}_Kraft_{k_tag}", 0.0342, kh, (cx, coil_cy, kz),
                        segments=64, bevel=0.0005, mat=kraft_mat, col=col)

    # Top clamping yoke frame + 4 FULL-HEIGHT vertical brass tie-bolts with flat washers & hex nuts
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
                             (tx, ty, top_z + 0.0068), radius=0.0034, height=0.0026, mat=bolt_mat, col=col)

    # Authentic 4-terminal phenolic audio line-transformer board (Primary +/-, Secondary +/-)
    # seated FLUSH onto base flange with steel gussets & curved varnished cambric winding taps!
    strip_y = cy - 0.0385
    lug_y = strip_y - 0.0048
    lug_z = z0 + 0.016
    lug_offsets = (-0.0165, -0.0055, 0.0055, 0.0165)

    sc.add_beveled_box(f"{name}_TermBrkt", (0.048, 0.017, 0.0035), (cx, strip_y + 0.0055, base_top + 0.00175),
                       bevel=0.0005, mat=bell_mat, col=col)
    sc.add_beveled_box(f"{name}_TermStrip", (0.046, 0.0055, 0.0175), (cx, strip_y, base_top + 0.012),
                       bevel=0.0009, mat=bell_mat, col=col)
    for gs in (-1.0, 1.0):
        sc.add_beveled_box(f"{name}_TermGus_{int(gs)}", (0.0024, 0.0115, 0.014),
                           (cx + gs * 0.0215, strip_y + 0.0068, base_top + 0.0095),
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
                        rot=(math.pi * 0.5, 0.0, 0.0), segments=14, bevel=0.0003, mat=bolt_mat, col=col)
        sc.add_cylinder(f"{name}_LugNut_{ti}", 0.0027, 0.0019, (cx + off, strip_y - 0.0033, lug_z),
                        rot=(math.pi * 0.5, 0.0, 0.0), segments=6, mat=bolt_mat, col=col)


def _build_jensen_can_xfmr(name, cx, cy, z0, can_mat, ring_mat, wire_mats, bolt_mat, col):
    """0: Jensen JT-11P — brushed-silver cylindrical Mu-Metal can w/ crimped rim & cloth leads."""
    sc.add_cylinder(f"{name}_BaseRing", 0.036, 0.008, (cx, cy, z0 + 0.004), segments=48, bevel=0.001, mat=ring_mat, col=col)
    for sx in (-1.0, 1.0):
        for sy in (-1.0, 1.0):
            ang = math.atan2(sy, sx)
            sc.add_hex_screw(f"{name}_Clamp_{int(sx)}_{int(sy)}",
                             (cx + math.cos(ang) * 0.031, cy + math.sin(ang) * 0.031, z0 + 0.009),
                             radius=0.0022, height=0.0018, mat=bolt_mat, col=col)
    sc.add_cylinder(f"{name}_Can", 0.030, 0.072, (cx, cy, z0 + 0.044), segments=64, bevel=0.0016, mat=can_mat, col=col)
    sc.add_cylinder(f"{name}_CrimpRim", 0.0318, 0.0055, (cx, cy, z0 + 0.080), segments=64, bevel=0.0012, mat=ring_mat, col=col)
    sc.add_cylinder(f"{name}_TopCap", 0.0278, 0.003, (cx, cy, z0 + 0.0825), segments=48, bevel=0.0008, mat=can_mat, col=col)
    for ti, (ox, wmat) in enumerate(zip((-0.015, -0.005, 0.005, 0.015), wire_mats)):
        gy = -0.044
        gx = cx + (-0.011 if ti < 2 else 0.011)
        sc.add_swept_tube(f"{name}_Lead_{ti}", [
            (cx + ox, cy - 0.028, z0 + 0.016),
            (cx + ox * 0.95, cy - 0.042, z0 + 0.012),
            (gx + (-0.0015 if ti % 2 == 0 else 0.0015), gy, z0 + 0.002),
        ], 0.00135, mat=wmat, col=col)


def _build_cinemag_potted_xfmr(name, cx, cy, z0, body_mat, cap_mat, bolt_mat, wire_mats, col):
    """1: Cinemag CM-7510 — tall matte-black rectangular potted steel can w/ chrome corner bolts."""
    w, d, h = 0.072, 0.062, 0.094
    sc.add_beveled_box(f"{name}_Flange", (w + 0.014, d + 0.014, 0.005), (cx, cy, z0 + 0.0025), bevel=0.001, mat=body_mat, col=col)
    sc.add_beveled_box(f"{name}_Body", (w, d, h - 0.010), (cx, cy, z0 + 0.005 + (h - 0.010) * 0.5), bevel=0.0022, segments=3, mat=body_mat, col=col)
    sc.add_beveled_box(f"{name}_Cap", (w + 0.003, d + 0.003, 0.009), (cx, cy, z0 + h - 0.0045), bevel=0.0014, segments=2, mat=cap_mat, col=col)
    for sx in (-1.0, 1.0):
        for sy in (-1.0, 1.0):
            sc.add_hex_screw(f"{name}_TopScr_{int(sx)}_{int(sy)}",
                             (cx + sx * (w * 0.5 - 0.009), cy + sy * (d * 0.5 - 0.009), z0 + h + 0.0005),
                             radius=0.0022, height=0.0016, mat=bolt_mat, col=col)
            sc.add_hex_screw(f"{name}_FtScr_{int(sx)}_{int(sy)}",
                             (cx + sx * (w * 0.5 + 0.004), cy + sy * (d * 0.5 + 0.004), z0 + 0.0052),
                             radius=0.0020, height=0.0016, mat=bolt_mat, col=col)
    for ti, (ox, wmat) in enumerate(zip((-0.015, -0.005, 0.005, 0.015), wire_mats)):
        gx = cx + (-0.011 if ti < 2 else 0.011)
        sc.add_swept_tube(f"{name}_Lead_{ti}", [
            (cx + ox, cy - d * 0.5 - 0.001, z0 + 0.014),
            (gx + (-0.0015 if ti % 2 == 0 else 0.0015), -0.044, z0 + 0.002),
        ], 0.00135, mat=wmat, col=col)


def _build_oep_pcb_xfmr(name, cx, cy, z0, core_mat, mylar_mat, pcb_mat, pin_mat, wire_mats, col):
    """3: OEP A262 — compact shielded yellow-mylar core on green fiberglass adapter PCB w/ gold pins."""
    sc.add_beveled_box(f"{name}_PCB", (0.088, 0.070, 0.0032), (cx, cy, z0 + 0.005), bevel=0.0005, mat=pcb_mat, col=col)
    for sx in (-1.0, 1.0):
        for sy in (-1.0, 1.0):
            sc.add_cylinder(f"{name}_Standoff_{int(sx)}_{int(sy)}", 0.0032, 0.004,
                            (cx + sx * 0.036, cy + sy * 0.028, z0 + 0.002), segments=6, mat=pin_mat, col=col)
            sc.add_hex_screw(f"{name}_PcbScr_{int(sx)}_{int(sy)}",
                             (cx + sx * 0.036, cy + sy * 0.028, z0 + 0.0072), radius=0.0021, height=0.0014, mat=pin_mat, col=col)
    # Yellow mylar-wrapped compact core + black shield clip
    sc.add_beveled_box(f"{name}_Mylar", (0.056, 0.046, 0.040), (cx, cy, z0 + 0.0265), bevel=0.0018, segments=2, mat=mylar_mat, col=col)
    sc.add_beveled_box(f"{name}_ShieldStrap", (0.060, 0.016, 0.0425), (cx, cy, z0 + 0.027), bevel=0.0008, segments=2, mat=core_mat, col=col)
    for px_i in range(5):
        px = cx - 0.024 + px_i * 0.012
        for py in (cy - 0.028, cy + 0.028):
            sc.add_cylinder(f"{name}_Pin_{px_i}_{py:.3f}", 0.0014, 0.007, (px, py, z0 + 0.009), segments=10, mat=pin_mat, col=col)
    for ti, (ox, wmat) in enumerate(zip((-0.015, -0.005, 0.005, 0.015), wire_mats)):
        gx = cx + (-0.011 if ti < 2 else 0.011)
        sc.add_swept_tube(f"{name}_Lead_{ti}", [
            (cx + ox, cy - 0.028, z0 + 0.010),
            (gx + (-0.0015 if ti % 2 == 0 else 0.0015), -0.044, z0 + 0.002),
        ], 0.00125, mat=wmat, col=col)


def _build_sowter_vintage_xfmr(name, cx, cy, z0, bell_mat, core_mat, bolt_mat, wire_mats, col):
    """4: Sowter 4381 — vintage champagne-brass rounded-bell potted studio transformer."""
    w, d, h = 0.080, 0.070, 0.088
    sc.add_beveled_box(f"{name}_Flange", (w + 0.016, d + 0.016, 0.005), (cx, cy, z0 + 0.0025), bevel=0.0012, mat=bell_mat, col=col)
    sc.add_beveled_box(f"{name}_CoreBand", (w - 0.002, d - 0.002, h * 0.44), (cx, cy, z0 + 0.005 + h * 0.46), bevel=0.003, segments=3, mat=core_mat, col=col)
    sc.add_beveled_box(f"{name}_BellBot", (w, d, h * 0.28), (cx, cy, z0 + 0.005 + h * 0.14), bevel=0.004, segments=4, mat=bell_mat, col=col)
    sc.add_beveled_box(f"{name}_BellTop", (w, d, h * 0.30), (cx, cy, z0 + 0.005 + h * 0.80), bevel=0.005, segments=4, mat=bell_mat, col=col)
    for sx in (-1.0, 1.0):
        for sy in (-1.0, 1.0):
            sc.add_cylinder(f"{name}_TieRod_{int(sx)}_{int(sy)}", 0.0019, h - 0.004,
                            (cx + sx * (w * 0.5 - 0.006), cy + sy * (d * 0.5 - 0.006), z0 + h * 0.5), segments=12, mat=bolt_mat, col=col)
            sc.add_hex_screw(f"{name}_TieNut_{int(sx)}_{int(sy)}",
                             (cx + sx * (w * 0.5 - 0.006), cy + sy * (d * 0.5 - 0.006), z0 + h - 0.004), radius=0.0032, height=0.0026, mat=bolt_mat, col=col)
            sc.add_hex_screw(f"{name}_FtBolt_{int(sx)}_{int(sy)}",
                             (cx + sx * (w * 0.5 + 0.004), cy + sy * (d * 0.5 + 0.004), z0 + 0.0054), radius=0.0024, height=0.0018, mat=bolt_mat, col=col)
    for ti, (ox, wmat) in enumerate(zip((-0.015, -0.005, 0.005, 0.015), wire_mats)):
        gx = cx + (-0.011 if ti < 2 else 0.011)
        sc.add_swept_tube(f"{name}_Lead_{ti}", [
            (cx + ox, cy - d * 0.5 - 0.002, z0 + 0.016),
            (gx + (-0.0015 if ti % 2 == 0 else 0.0015), -0.044, z0 + 0.002),
        ], 0.0014, mat=wmat, col=col)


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
    badge_mat = sc.make_image_mat("Xf_Badge", TEX_DIR / "xfmr_badge.png", metallic=0.82, roughness=0.28)
    face_tex = TEX_DIR / ("xfmr_face_light.png" if is_light else "xfmr_face_dark.png")
    face_mat = sc.make_image_mat(
        "Xf_Face", face_tex,
        metallic=0.32 if not is_light else 0.0,
        roughness=0.34 if not is_light else 0.74,
        specular=0.14 if is_light else None)
    wire_r = sc.make_pbr_mat("Xf_WireR", (0.44, 0.055, 0.038), 0.0, 0.76, bump_scale=980, bump_strength=0.16)
    wire_k = sc.make_pbr_mat("Xf_WireK", (0.028, 0.030, 0.036), 0.0, 0.76, bump_scale=980, bump_strength=0.16)
    wire_b = sc.make_pbr_mat("Xf_WireB", (0.06, 0.12, 0.32), 0.0, 0.76, bump_scale=980, bump_strength=0.16)
    wire_w = sc.make_pbr_mat("Xf_WireW", (0.68, 0.62, 0.48), 0.0, 0.76, bump_scale=980, bump_strength=0.16)
    shrink_mat = sc.make_pbr_mat("Xf_HeatShrink", (0.024, 0.024, 0.028), 0.0, 0.40, specular=0.35)

    for sx in (-1.0, 1.0):
        for sy in (-1.0, 1.0):
            fx, fy = sx * (W * 0.5 - 0.048), sy * (D * 0.5 - 0.034)
            sc.add_knurled_cylinder(f"XfFootR_{int(sx)}_{int(sy)}", 0.018, FH * 0.52, ribs=28, rib_depth=0.00035,
                                    location=(fx, fy, FH * 0.26), bevel=0.0014, mat=sh["rubber"], col=col)
            sc.add_cylinder(f"XfFootB_{int(sx)}_{int(sy)}", 0.020, FH * 0.48, (fx, fy, FH * 0.76), segments=48, bevel=0.0012, mat=sh["brass"], col=col)

    xf_body = sc.add_beveled_box("XfBody", (W - 0.032, D - 0.006, BH), (0.0, 0.0, FH + BH * 0.5), bevel=0.0008, segments=2, mat=sh["black_metal"], col=col)
    xf_top_deck = sc.add_beveled_box("XfTopDeck", (W - 0.040, D - 0.016, 0.006), (0.0, 0.0, TZ - 0.002), bevel=0.0006, segments=2, mat=deck_mat, col=col)
    for sx in (-1.0, 1.0):
        sc.add_beveled_box(f"XfCheek_{int(sx)}", (0.020, D, BH + 0.004), (sx * (W * 0.5 - 0.010), 0.0, FH + BH * 0.5),
                           bevel=0.0009, segments=2, mat=cheek_mat, col=col)
        sc.add_vent_louvers(f"XfLouvers_{int(sx)}", 5, 0.108, 0.004, 0.010,
                            location=(sx * (W * 0.5 + 0.0003), 0.01, FH + BH * 0.5), axis="side", mat=recess_mat, col=col)

    # Center solid-backed brass nameplate pedestal (zero floating plane!) + 4 real 3D corner rivets!
    sc.add_beveled_box("XfPlinth", (0.056, 0.026, 0.020), (0.0, -0.058, TZ + 0.010), bevel=0.0009, segments=2, mat=bell_mat, col=col)
    sc.add_beveled_box("XfBadgePlate", (0.049, 0.0014, 0.0160), (0.0, -0.0713, TZ + 0.010), bevel=0.0004, mat=sh["brass"], col=col)
    sc.add_uv_plane("XfBadge", 0.048, 0.0152, (0.0, -0.07206, TZ + 0.010), rot=(math.pi * 0.5, 0.0, 0.0), mat=badge_mat, col=col)
    for rx_s in (-1.0, 1.0):
        for rz_s in (-1.0, 1.0):
            rx = rx_s * (0.5 - 34.0 / 512.0) * 0.048
            rz = rz_s * (0.5 - 34.0 / 192.0) * 0.0152
            sc.add_cylinder(f"XfBadgeRiv_{int(rx_s)}_{int(rz_s)}", 0.00078, 0.0007,
                            (rx, -0.07225, TZ + 0.010 + rz), rot=(math.pi * 0.5, 0.0, 0.0),
                            segments=16, bevel=0.0002, mat=sh["brass"], col=col)

    # Rubber grommets ALWAYS live on the chassis deck so Off state looks clean & finished
    for sx in (-1.0, 1.0):
        cx = sx * 0.072
        for gs, pair_off in ((-1.0, -0.0110), (1.0, 0.0110)):
            gx, gy = cx + pair_off, -0.044
            bpy.ops.mesh.primitive_torus_add(
                major_radius=0.0050, minor_radius=0.0020, major_segments=32, minor_segments=14,
                location=(gx, gy, TZ + 0.0014))
            grom = bpy.context.active_object
            grom.name = f"Grommet_{int(sx)}_{int(gs)}"
            sc.smooth_shade(grom, angle_deg=None)
            grom.data.materials.append(sh["rubber"])
            sc.link_obj(grom, col)
            sc.cut_cylindrical_hole([xf_top_deck, xf_body], (gx, gy, TZ - 0.0045), 0.0038, 0.014, segments=24)

    # Populate requested transformer loadout into XfModels collection (hidden when model_idx == -1)
    wire_list = (wire_r, wire_k, wire_b, wire_w)
    if model_idx == 0:  # Jensen JT-11P
        mu_mat = sc.make_pbr_mat("Xf_MuSilver", (0.76, 0.78, 0.82), 1.0, 0.18, anisotropic=0.72, brush_axis=(1, 1, 18))
        _build_jensen_can_xfmr("XfL", -0.072, 0.024, TZ, mu_mat, sh["chrome"], wire_list, sh["chrome"], mdl_col)
        _build_jensen_can_xfmr("XfR",  0.072, 0.024, TZ, mu_mat, sh["steel"], wire_list, sh["chrome"], mdl_col)
    elif model_idx == 1:  # Cinemag CM-7510
        _build_cinemag_potted_xfmr("XfL", -0.072, 0.024, TZ, bell_mat, sh["black_metal"], sh["chrome"], wire_list, mdl_col)
        _build_cinemag_potted_xfmr("XfR",  0.072, 0.024, TZ, bell_mat, sh["steel"], sh["chrome"], wire_list, mdl_col)
    elif model_idx == 2:  # Lundahl LL1544 (open-frame Permalloy/Steel E-I + copper coils)
        _build_open_transformer("XfL", -0.072, 0.024, TZ, bell_mat, perm_mat, copper_mat, kraft_mat, cambric_mat, sh["steel"], sh["brass"], mdl_col)
        _build_open_transformer("XfR",  0.072, 0.024, TZ, bell_mat, core_mat, copper_mat, kraft_mat, cambric_mat, sh["steel"], sh["brass"], mdl_col)
        xf_cy = 0.024
        strip_y = xf_cy - 0.0385
        lug_y = strip_y - 0.0048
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
                sc.add_cylinder(f"Shrink_{int(sx)}_{tag}", 0.0023, 0.0062, (lx, lug_y - 0.0024, lug_z),
                                rot=(math.pi * 0.5, 0.0, 0.0), segments=16, bevel=0.0004, mat=shrink_mat, col=mdl_col)
                mid_y = (lug_y - 0.0052 + gy) * 0.5
                sc.add_swept_tube(
                    f"ClothWire_{int(sx)}_{tag}",
                    [
                        (lx, lug_y - 0.0048, lug_z),
                        (gx + side_sign * 0.0019, mid_y + 0.0042, lug_z - 0.0022),
                        (gx - side_sign * 0.0013, mid_y - 0.0038, TZ + 0.0088),
                        (gx + side_sign * 0.0012, gy, TZ - 0.0010),
                    ],
                    0.00135, mat=wmat, col=mdl_col)
    elif model_idx == 3:  # OEP A262
        mylar_mat = sc.make_pbr_mat("Xf_YellowMylar", (0.76, 0.54, 0.06), 0.0, 0.28, coat_weight=0.55, coat_roughness=0.14)
        pcb_mat = sc.make_pbr_mat("Xf_OepPcb", (0.020, 0.088, 0.040), 0.0, 0.36, coat_weight=0.22)
        _build_oep_pcb_xfmr("XfL", -0.072, 0.024, TZ, sh["steel"], mylar_mat, pcb_mat, sh["brass"], wire_list, mdl_col)
        _build_oep_pcb_xfmr("XfR",  0.072, 0.024, TZ, sh["steel"], mylar_mat, pcb_mat, sh["brass"], wire_list, mdl_col)
    elif model_idx == 4:  # Sowter 4381
        bronze_mat = sc.make_pbr_mat("Xf_SowterBronze", (0.58, 0.44, 0.22), 0.92, 0.28, bump_scale=420, bump_strength=0.03)
        _build_sowter_vintage_xfmr("XfL", -0.072, 0.024, TZ, bronze_mat, bell_mat, sh["brass"], wire_list, mdl_col)
        _build_sowter_vintage_xfmr("XfR",  0.072, 0.024, TZ, bronze_mat, sh["steel"], sh["brass"], wire_list, mdl_col)

    # Front brushed silkscreen faceplate (exact 2048x346 aspect match!) + sleeker VU meters + concentric knobs
    fy = FY - 0.002
    cz = FH + BH * 0.5
    sc.add_beveled_box("XfFaceFrame", (W - 0.038, 0.006, BH - 0.010), (0.0, fy + 0.002, cz),
                       bevel=0.0015, segments=4, mat=sh["black_metal"], col=col)
    sc.add_uv_plane("XfFace", W - 0.044, BH - 0.016, (0.0, fy - 0.0012, cz),
                    rot=(math.pi * 0.5, 0.0, 0.0), mat=face_mat, col=col)
    for mx, kx in ((-0.100, -0.034), (0.100, 0.034)):
        _add_round_vu(f"XfVU_{mx:.2f}", mx, fy - 0.0012, cz + 0.003, 0.0128, vu_mat, vu_glass, sh, col)
        sc.add_knurled_cylinder(f"XfKnob_{kx:.2f}", 0.0122, 0.020, ribs=28, rib_depth=0.00042,
                                location=(kx, fy - 0.011, cz - 0.001), rot=(math.pi * 0.5, 0.0, 0.0), bevel=0.0006, mat=sh["brass"], col=col)
        sc.add_cylinder(f"XfKnobCap_{kx:.2f}", 0.0096, 0.003, (kx, fy - 0.0215, cz - 0.001), rot=(math.pi * 0.5, 0.0, 0.0), segments=48, bevel=0.0005, mat=sh["bakelite_black"], col=col)
        sc.add_beveled_box(f"XfKnobIdx_{kx:.2f}", (0.0016, 0.0015, 0.0062), (kx, fy - 0.0232, cz - 0.001 + 0.0034),
                           bevel=0.0002, mat=tm["porcelain"], col=col)

    # Rear passive stereo transformer I/O panel: IN L/R (2x XLR-F) + GND + OUT L/R (2x XLR-M)!
    ry = (D - 0.006) * 0.5 + 0.0008
    xf_rear = sc.add_beveled_box("XfRearPlate", (0.240, 0.0032, 0.044), (0.0, ry, cz),
                                 bevel=0.0008, segments=2, mat=sh["black_metal"], col=col)
    for tag, xx in (("InL", -0.086), ("InR", -0.044)):
        sc.add_hollow_xlr_female((xx, ry + 0.0016, cz), [xf_rear, xf_body], sh, recess_mat,
                                 None, None, col, facing="+Y", name_pfx=f"Xf{tag}", scale=0.82)
    sc.add_gnd_thumbscrew("XfGnd", (0.0, ry + 0.0016, cz), "+Y", sh, col, scale=0.90)
    for tag, xx in (("OutL", 0.044), ("OutR", 0.086)):
        sc.add_hollow_xlr_male(f"Xf{tag}", (xx, ry + 0.0016, cz), "+Y", [xf_rear, xf_body],
                               sh, recess_mat, col, scale=0.82)
    for sx in (-1.0, 1.0):
        for sz in (-1.0, 1.0):
            sc.add_hex_screw(f"XfRearScr_{int(sx)}_{int(sz)}", (sx * 0.112, ry + 0.0016, cz + sz * 0.015),
                             radius=0.0017, height=0.0012, rot=(-math.pi * 0.5, 0.0, 0.0), mat=sh["chrome"], col=col)

    rig, cam = _finish_studio(scene, (0.0, -0.012, FH + BH * 0.92), (0.27, -0.78, 0.345), 54.0, 0.92,
                              _theme_exposure(theme), True, 72)
    return scene, rig, cam, col, mdl_col, {
        "vus": [(-0.100, fy - 0.0012, cz + 0.003, 0.0128), (0.100, fy - 0.0012, cz + 0.003, 0.0128)],
    }


# ===========================================================================
# 4. TRANSISTOR (Discrete Class-A TO-3 & TO-5 heatsink deck)
# ===========================================================================
def _add_to3_diamond(name, cx, cy, z0, flg_mat, can_mat, mica_mat, bolt_mat, col):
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

    sc.add_cylinder(f"{name}_Can", 0.0115, 0.014, (cx, cy, z0 + 0.012), segments=48, bevel=0.0018, mat=can_mat, col=col)
    lbl_png = "to3_2n3055.png" if cx < 0.0 else "to3_mj15003.png"
    bpy.ops.mesh.primitive_cylinder_add(vertices=48, radius=0.0094, depth=0.00025,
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
    tl.data.materials.append(sc.make_image_mat(f"{name}_LblMat", TEX_DIR / lbl_png, roughness=0.35, use_alpha=True))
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

    # Recessed finned aluminum heatsink deck across top
    sc.add_beveled_box("TrSinkBase", (W - 0.036, D - 0.044, 0.006), (0.0, 0.004, TZ + 0.001), bevel=0.0006, segments=2, mat=sink_mat, col=col)
    for i in range(13):
        fx = -0.120 + i * 0.020
        sc.add_beveled_box(f"TrFin_{i}", (0.0045, D - 0.056, 0.020), (fx, 0.004, TZ + 0.012), bevel=0.0005, segments=2, mat=sink_mat, col=col)

    # Solid machined flat mounting terraces rising cleanly ABOVE heatsink fins
    for sx in (-1.0, 1.0):
        tx, ty = sx * 0.072, 0.018
        sc.add_beveled_box(f"TO3Terrace_{int(sx)}", (0.062, 0.048, 0.022), (tx, ty, TZ + 0.012),
                           bevel=0.0007, segments=2, mat=sink_mat, col=col)
        # Subtle brass socket pads stay on empty terrace for Off state
        for bx in (-0.0155, 0.0155):
            sc.add_cylinder(f"TerraceHolePad_{int(sx)}_{bx:.3f}", 0.0034, 0.0008, (tx + bx, ty, TZ + 0.0232), segments=20, mat=sh["brass"], col=col)

    # Front mounting rail topped with olive-green fiberglass PCB card + copper solder pads!
    sc.add_beveled_box("FrontDeckRail", (0.148, 0.036, 0.022), (0.0, -0.056, TZ + 0.012),
                       bevel=0.0007, segments=2, mat=sink_mat, col=col)
    sc.add_beveled_box("FrontDeckPCB", (0.142, 0.031, 0.0020), (0.0, -0.056, TZ + 0.0238),
                       bevel=0.0004, mat=pcb_mat, col=col)
    for i, tx in enumerate((-0.036, 0.0, 0.036)):
        sc.add_cylinder(f"TO5Pad_{i}", 0.0090, 0.0006, (tx, -0.0520, TZ + 0.0249), segments=48, mat=sh["brass"], col=col)

    # Populate requested discrete semiconductor loadout into TrModels (empty for Off)
    if model_idx == 0:  # AC128 — chrome diamond-flange TO-3 + brushed aluminum TO-5 cans
        for sx in (-1.0, 1.0):
            _add_to3_diamond(f"TO3_{int(sx)}", sx * 0.072, 0.018, TZ + 0.023, sh["steel"], sh["chrome"], mica_mat, sh["brass"], mdl_col)
        for i, tx in enumerate((-0.036, 0.0, 0.036)):
            sc.add_cylinder(f"TO5Base_{i}", 0.0080, 0.0030, (tx, -0.0520, TZ + 0.0262), segments=48, mat=sh["brass"], col=mdl_col)
            sc.add_cylinder(f"TO5Can_{i}", 0.0068, 0.014, (tx, -0.0520, TZ + 0.0338), segments=48, bevel=0.0012,
                            mat=sh["chrome"] if i != 1 else sh["brass"], col=mdl_col)
            sc.add_cylinder(f"TO5Clip_{i}", 0.0074, 0.0034, (tx, -0.0520, TZ + 0.0285), segments=32, mat=sh["black_metal"], col=mdl_col)
    elif model_idx == 1:  # OC71 — vintage Mullard black-lacquered glass tubes in clip cradles + red collector dot!
        oc_glass = sc.make_pbr_mat("Tr_OC71Black", (0.012, 0.013, 0.016), 0.0, 0.08, coat_weight=1.0, coat_roughness=0.04)
        red_dot = sc.make_pbr_mat("Tr_RedDot", (0.78, 0.04, 0.03), 0.0, 0.22)
        for sx in (-1.0, 1.0):
            tx, ty = sx * 0.072, 0.018
            sc.add_beveled_box(f"OC71Cradle_{int(sx)}", (0.036, 0.022, 0.011), (tx, ty, TZ + 0.029), bevel=0.0012, mat=sh["chrome"], col=mdl_col)
            sc.add_cylinder(f"OC71Pwr_{int(sx)}", 0.0088, 0.040, (tx, ty, TZ + 0.034),
                            rot=(0.0, math.pi * 0.5, 0.0), segments=40, bevel=0.0020, mat=oc_glass, col=mdl_col)
            sc.add_cylinder(f"OC71Dot_{int(sx)}", 0.0024, 0.0012, (tx - 0.012, ty - 0.0082, TZ + 0.036),
                            rot=(math.pi * 0.5, 0.0, 0.0), segments=20, mat=red_dot, col=mdl_col)
        for i, tx in enumerate((-0.036, 0.0, 0.036)):
            sc.add_cylinder(f"OC71Tube_{i}", 0.0052, 0.019, (tx, -0.0520, TZ + 0.035), segments=32, bevel=0.0014, mat=oc_glass, col=mdl_col)
            sc.add_cylinder(f"OC71DotS_{i}", 0.0016, 0.0008, (tx, -0.0570, TZ + 0.038), rot=(math.pi * 0.5, 0.0, 0.0), segments=16, mat=red_dot, col=mdl_col)
    elif model_idx == 2:  # AF126 — gold-flashed / nickel RF cans w/ copper star-clip heatsinks!
        gold_mat = sc.make_pbr_mat("Tr_GoldFlash", (0.86, 0.66, 0.24), 1.0, 0.16)
        copper_mat = sc.make_pbr_mat("Tr_CopperClip", (0.76, 0.34, 0.16), 1.0, 0.22)
        for sx in (-1.0, 1.0):
            tx, ty = sx * 0.072, 0.018
            _add_to3_diamond(f"AF126_{int(sx)}", tx, ty, TZ + 0.023, gold_mat, gold_mat, mica_mat, sh["brass"], mdl_col)
            sc.add_knurled_cylinder(f"AFStar_{int(sx)}", 0.0155, 0.009, ribs=10, rib_depth=0.0038,
                                    location=(tx, ty, TZ + 0.037), bevel=0.0004, mat=copper_mat, col=mdl_col)
        for i, tx in enumerate((-0.036, 0.0, 0.036)):
            sc.add_cylinder(f"AF126Can_{i}", 0.0056, 0.017, (tx, -0.0520, TZ + 0.0345), segments=36, bevel=0.0010, mat=gold_mat, col=mdl_col)
            sc.add_knurled_cylinder(f"AF126Star_{i}", 0.0086, 0.006, ribs=8, rib_depth=0.0020,
                                    location=(tx, -0.0520, TZ + 0.036), bevel=0.0003, mat=copper_mat, col=mdl_col)
    elif model_idx == 3:  # 2N3906 — modern black epoxy TO-220 bolted tabs + TO-92 silicon packages
        epoxy = sc.make_pbr_mat("Tr_Epoxy", (0.022, 0.024, 0.028), 0.0, 0.42, specular=0.28)
        copper_tab = sc.make_pbr_mat("Tr_CopperTab", (0.74, 0.42, 0.22), 1.0, 0.24)
        for sx in (-1.0, 1.0):
            tx, ty = sx * 0.072, 0.018
            for ox in (-0.014, 0.014):
                sc.add_beveled_box(f"TO220Tab_{int(sx)}_{ox:.3f}", (0.016, 0.018, 0.0025), (tx + ox, ty, TZ + 0.0245), bevel=0.0003, mat=copper_tab, col=mdl_col)
                sc.add_beveled_box(f"TO220Pkg_{int(sx)}_{ox:.3f}", (0.014, 0.012, 0.014), (tx + ox, ty - 0.002, TZ + 0.032), bevel=0.0008, mat=epoxy, col=mdl_col)
                sc.add_hex_screw(f"TO220Scr_{int(sx)}_{ox:.3f}", (tx + ox, ty + 0.006, TZ + 0.0265), radius=0.0020, height=0.0016, mat=sh["chrome"], col=mdl_col)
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
                        rot=(math.pi * 0.5, 0.0, 0.0), segments=32, bevel=0.0008, mat=cap_mustard, col=col)
        for ls in (-1.0, 1.0):
            ly_end = -0.056 + ls * 0.0108
            sc.add_cylinder(f"CapPad_{int(sx)}_{int(ls)}", 0.0022, 0.0006, (cx, ly_end, TZ + 0.0249),
                            segments=24, mat=sh["brass"], col=col)
            sc.add_swept_tube(
                f"CapLead_{int(sx)}_{int(ls)}",
                [
                    (cx, -0.056 + ls * 0.0074, cap_z),
                    (cx, -0.056 + ls * 0.0098, cap_z - 0.0004),
                    (cx, ly_end, cap_z - 0.0024),
                    (cx, ly_end, TZ + 0.0246),
                ],
                0.00075, mat=sh["chrome"], col=col)

        # Horizontal color-banded metal-film resistor cleanly in front lane (y = -0.0658, clear of TO-5 pads & PCB edge!)
        rx, ry = sx * 0.020, -0.0658
        res_z = TZ + 0.0282
        sc.add_cylinder(f"ResBody_{int(sx)}", 0.0025, 0.0110, (rx, ry, res_z),
                        rot=(0.0, math.pi * 0.5, 0.0), segments=24, bevel=0.0006, mat=res_body, col=col)
        for bo, bmat in ((-0.0032, band_brn), (0.0, band_brn), (0.0032, band_gold)):
            sc.add_cylinder(f"ResBand_{int(sx)}_{bo:.3f}", 0.00262, 0.0011, (rx + bo, ry, res_z),
                            rot=(0.0, math.pi * 0.5, 0.0), segments=24, mat=bmat, col=col)
        for ls in (-1.0, 1.0):
            lx_end = rx + ls * 0.0080
            sc.add_cylinder(f"ResPad_{int(sx)}_{int(ls)}", 0.0017, 0.0006, (lx_end, ry, TZ + 0.0249),
                            segments=16, mat=sh["brass"], col=col)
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

    # Front faceplate + 4 corner fasteners (w/ real recessed 3D Allen sockets) + 3 live-posed knobs + tapered Ge/Si toggle + jewel dome!
    fy = FY - 0.002
    sc.add_uv_plane("TrFace", W - 0.026, BH - 0.014, (0.0, fy, FH + BH * 0.5),
                    rot=(math.pi * 0.5, 0.0, 0.0), mat=face_mat, col=col)
    for sx in (-1.0, 1.0):
        for sz in (-1.0, 1.0):
            fbx, fbz = sx * (W * 0.5 - 0.021), FH + BH * 0.5 + sz * 0.021
            sc.add_hex_screw(f"TrFaceBolt_{int(sx)}_{int(sz)}", (fbx, fy - 0.0006, fbz),
                             radius=0.0020, height=0.0014, rot=(math.pi * 0.5, 0.0, 0.0), mat=sh["chrome"], col=col)
    knob_mat = sh["brass"] if theme in ("ivory", "user") else sh["steel"]
    tr_kz = FH + BH * 0.5 + 0.0010
    for kx, k_deg in ((-0.068, -33.0), (0.0, 0.0), (0.068, 33.0)):
        ka = math.radians(k_deg)
        sc.add_cylinder(f"TrSkirt_{kx:.2f}", 0.0145, 0.006, (kx, fy - 0.003, tr_kz), rot=(math.pi * 0.5, 0.0, 0.0), segments=48, bevel=0.001, mat=sh["bakelite_black"], col=col)
        sc.add_knurled_cylinder(f"TrKnob_{kx:.2f}", 0.0112, 0.018, ribs=26, rib_depth=0.00045,
                                location=(kx, fy - 0.013, tr_kz), rot=(math.pi * 0.5, 0.0, 0.0), bevel=0.0006, mat=knob_mat, col=col)
        sc.add_cylinder(f"TrKnobCap_{kx:.2f}", 0.0086, 0.0022, (kx, fy - 0.0222, tr_kz), rot=(math.pi * 0.5, 0.0, 0.0), segments=48, bevel=0.0005, mat=sh["bakelite_black"], col=col)
        sc.add_beveled_box(f"TrIdx_{kx:.2f}", (0.0014, 0.0014, 0.0060),
                           (kx + math.sin(ka) * 0.0038, fy - 0.0234, tr_kz + math.cos(ka) * 0.0038),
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
    ry = D * 0.5 + 0.0008
    rz = FH + BH * 0.50
    tr_rear = sc.add_beveled_box("TrRearPlate", (0.256, 0.0032, 0.052), (0.0, ry, rz),
                                 bevel=0.0008, segments=2, mat=sh["black_metal"], col=col)
    for tag, jx in (("InL", -0.096), ("InR", -0.066), ("OutL", -0.024), ("OutR", 0.006)):
        sc.add_hollow_trs_jack(f"Tr{tag}", (jx, ry + 0.0016, rz), "+Y", [tr_rear, tr_chassis], sh, col, scale=0.62)
    sc.add_fuse_holder("TrFuse", (0.046, ry + 0.0016, rz), "+Y", sh, col, scale=0.95)
    sc.add_hollow_iec_c14((0.092, ry + 0.0016, rz), "+Y", [tr_rear, tr_chassis], sh, col, name_pfx="TrIEC")
    for sx in (-1.0, 1.0):
        for sz in (-1.0, 1.0):
            sc.add_hex_screw(f"TrRearScr_{int(sx)}_{int(sz)}", (sx * 0.120, ry + 0.0016, rz + sz * 0.019),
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
    grille_mat = sc.make_grille_cloth_mat("AC_Grille", warp_c, weft_c, scale=112.0, alpha=0.76)
    valance_mat = sc.make_grille_cloth_mat("AC_HeadGrille", warp_c, weft_c, scale=118.0, alpha=0.34)

    piping_mat = sh["chrome"] if theme in ("metal", "whiteMonster", "charcoal") else sh["brass"]
    face_mat = sc.make_image_mat("AC_Face", TEX_DIR / "ampcab_face.png", metallic=0.72, roughness=0.28)
    badge_mat = sc.make_image_mat("AC_Badge", TEX_DIR / "ampcab_badge.png", metallic=0.86, roughness=0.24)
    ruby_mat = sc.make_pbr_mat("AC_Ruby", (0.38, 0.004, 0.004), 0.0, 0.05, coat_weight=1.0,
                               emission_color=(0.78, 0.004, 0.003), emission_strength=2.8 if glow_only else 0.95)
    tube_glow = sc.make_pbr_mat("AC_TubeGlow", (1.0, 0.22, 0.02), 0.0, 0.25,
                                emission_color=(1.0, 0.26, 0.03), emission_strength=9.0 if glow_only else 1.8)
    recess_mat = sc.make_pbr_mat("AC_Recess", (0.008, 0.009, 0.012), 0.10, 0.92)
    hole_mat = sc.make_pbr_mat("AC_HoleMat", (0.005, 0.005, 0.007), 0.0, 0.96, specular=0.04, ao_strength=0.0)
    cone_mat = sc.make_pbr_mat("AC_Cone", (0.024, 0.024, 0.028), 0.0, 0.84, specular=0.22, bump_scale=380, bump_strength=0.06)
    surr_mat = sc.make_pbr_mat("AC_Surr", (0.012, 0.012, 0.014), 0.0, 0.66, specular=0.28)
    cap_mat = sc.make_pbr_mat("AC_DustCap", (0.018, 0.018, 0.022), 0.0, 0.42, specular=0.38)

    if rig_mode != "head":
        # 4 smooth beveled molded rubber feet grounded flush at z = 0.000
        for sx in (-1.0, 1.0):
            for sy, fy_pos in ((-1.0, -0.034), (1.0, 0.054)):
                sc.add_cylinder(f"ACCaster_{int(sx)}_{int(sy)}", 0.015, FH,
                                (sx * (CW * 0.5 - 0.042), fy_pos, FH * 0.5),
                                segments=48, bevel=0.0018, mat=sh["rubber"], col=col)

        # Speaker Cabinet: 2x12 horizontal (combo) OR 4x12 half-stack (stack)
        cab_recess = 0.024
        cab_shell = sc.add_beveled_box("CabShell", (CW, CD - cab_recess, CH), (0.0, cab_recess * 0.5, FH + CH * 0.5),
                                       bevel=0.0016, segments=2, mat=tolex_mat, col=col)
        wall_y = FY + cab_recess * 0.5
        wall_t = 0.014
        sc.add_beveled_box("CabWallT", (CW, cab_recess, wall_t), (0.0, wall_y, FH + CH - wall_t * 0.5), bevel=0.0016, segments=2, mat=tolex_mat, col=col)
        sc.add_beveled_box("CabWallB", (CW, cab_recess, wall_t), (0.0, wall_y, FH + wall_t * 0.5), bevel=0.0016, segments=2, mat=tolex_mat, col=col)
        sc.add_beveled_box("CabWallL", (wall_t, cab_recess, CH), (-CW * 0.5 + wall_t * 0.5, wall_y, FH + CH * 0.5), bevel=0.0016, segments=2, mat=tolex_mat, col=col)
        sc.add_beveled_box("CabWallR", (wall_t, cab_recess, CH), (CW * 0.5 - wall_t * 0.5, wall_y, FH + CH * 0.5), bevel=0.0016, segments=2, mat=tolex_mat, col=col)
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
        sc.add_beveled_box("CabBadgePlate", (0.073, 0.0028, 0.027), (0.0, FY + 0.0002, bz),
                           bevel=0.0005, segments=2, mat=sh["brass"], col=col)
        sc.add_uv_plane("CabBadge", 0.0715, 0.0258, (0.0, FY - 0.00126, bz),
                        rot=(math.pi * 0.5, 0.0, 0.0), mat=badge_mat, col=col)
        for rx in (-0.0315, 0.0315):
            for rz in (-0.0095, 0.0095):
                bpy.ops.mesh.primitive_uv_sphere_add(segments=16, ring_count=10, radius=0.00125,
                                                     location=(rx, FY - 0.00135, bz + rz))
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
            sc.add_cylinder(f"CabHandleBar_{int(sx)}", 0.0032, 0.042, (hx + sx * 0.0022, 0.012, hz),
                            rot=(math.pi * 0.5, 0.0, 0.0), segments=20, bevel=0.0006, mat=sh["steel"], col=col)

        cab_jack_plate = sc.add_beveled_box("CabJackPlate", (0.068, 0.0035, 0.044), (0.0, CD * 0.5 + 0.0005, FH + CH * 0.42),
                                            bevel=0.0012, mat=sh["black_metal"], col=col)
        for jx in (-0.015, 0.015):
            sc.add_hollow_trs_jack(f"CabJack_{jx:.3f}", (jx, CD * 0.5 + 0.0022, FH + CH * 0.42), "+Y",
                                   [cab_jack_plate, cab_shell], sh, col, scale=0.55)
        for sx in (-1.0, 1.0):
            for sz in (-1.0, 1.0):
                sc.add_hex_screw(f"CabJackScr_{int(sx)}_{int(sz)}", (sx * 0.027, CD * 0.5 + 0.0022, FH + CH * 0.42 + sz * 0.015),
                                 radius=0.0018, height=0.0012, rot=(-math.pi * 0.5, 0.0, 0.0), mat=sh["chrome"], col=col)

        for sx in (-1.0, 1.0):
            for sy in (-1.0, 1.0):
                for sz_sign, sz in ((-1.0, FH + 0.0105), (1.0, FH + CH - 0.0105)):
                    cx, cy = sx * (CW * 0.5 - 0.0105), sy * (CD * 0.5 - 0.0105)
                    sc.add_beveled_box(f"CabCorner_{int(sx)}_{int(sy)}_{sz:.3f}", (0.024, 0.024, 0.024),
                                       (cx, cy, sz), bevel=0.0016, segments=2, mat=sh["black_metal"], col=col)
                    sc.add_cylinder(f"CabRivF_{int(sx)}_{int(sy)}_{sz:.3f}", 0.0018, 0.0016,
                                    (cx + sx * 0.002, cy + sy * 0.0122, sz), rot=(math.pi * 0.5, 0.0, 0.0), segments=24, bevel=0.0005, mat=sh["chrome"], col=col)
                    sc.add_cylinder(f"CabRivS_{int(sx)}_{int(sy)}_{sz:.3f}", 0.0018, 0.0016,
                                    (cx + sx * 0.0122, cy + sy * 0.002, sz), rot=(0.0, math.pi * 0.5, 0.0), segments=24, bevel=0.0005, mat=sh["chrome"], col=col)
                    sc.add_cylinder(f"CabRivT_{int(sx)}_{int(sy)}_{sz:.3f}", 0.0018, 0.0016,
                                    (cx + sx * 0.001, cy + sy * 0.001, sz + sz_sign * 0.0122), segments=24, bevel=0.0005, mat=sh["chrome"], col=col)

    head_base_z = 0.0 if rig_mode == "head" else (FH + CH)
    head_foot_h = 0.014 if rig_mode == "head" else 0.006
    for sx in (-1.0, 1.0):
        for sy, fy_pos in ((-1.0, -0.022), (1.0, 0.048)):
            sc.add_cylinder(f"HeadFoot_{int(sx)}_{int(sy)}", 0.013 if rig_mode == "head" else 0.011, head_foot_h,
                            (sx * (HW * 0.5 - 0.032), fy_pos, head_base_z + head_foot_h * 0.5),
                            segments=48, bevel=0.0012, mat=sh["rubber"], col=col)

    HZ = head_base_z + head_foot_h + HH * 0.5
    hfy = -HD * 0.5
    h_recess = 0.028
    head_shell = sc.add_beveled_box("HeadShell", (HW, HD - h_recess, HH), (0.0, h_recess * 0.5, HZ), bevel=0.0016, segments=2, mat=tolex_mat, col=col)
    hwall_y = hfy + h_recess * 0.5
    sc.add_beveled_box("HeadWallT", (HW, h_recess, 0.010), (0.0, hwall_y, head_base_z + head_foot_h + HH - 0.005), bevel=0.0016, segments=2, mat=tolex_mat, col=col)
    head_wall_b = sc.add_beveled_box("HeadWallB", (HW, h_recess, 0.056), (0.0, hwall_y, head_base_z + head_foot_h + 0.028), bevel=0.0016, segments=2, mat=tolex_mat, col=col)
    sc.add_beveled_box("HeadWallL", (0.014, h_recess, HH), (-HW * 0.5 + 0.007, hwall_y, HZ), bevel=0.0016, segments=2, mat=tolex_mat, col=col)
    sc.add_beveled_box("HeadWallR", (0.014, h_recess, HH), (HW * 0.5 - 0.007, hwall_y, HZ), bevel=0.0016, segments=2, mat=tolex_mat, col=col)
    # Dark interior chamber wall + 4 REAL multi-part domed EL34 power tubes (no empty glass shot-glasses!)
    sc.add_beveled_box("HeadValanceBack", (HW - 0.026, 0.005, 0.048), (0.0, hfy + h_recess - 0.002, HZ + 0.024),
                       bevel=0.001, mat=recess_mat, col=col)
    tube_glass = sc.make_arch_glass("AC_TubeGlass", roughness=0.02, tint=(0.94, 0.90, 0.86), max_refl=0.22)
    getter_mat = sc.make_pbr_mat("AC_Getter", (0.68, 0.70, 0.74), 1.0, 0.18)
    for ti in range(4):
        tx = -0.056 + ti * 0.037
        ty = hfy + 0.015
        tz0 = HZ + 0.004
        # Phenolic brown octal base + chrome collar ring
        sc.add_cylinder(f"HeadTubeBase_{ti}", 0.0086, 0.0075, (tx, ty, tz0 + 0.0038),
                        segments=24, bevel=0.0006, mat=sh["bakelite_brown"], col=col)
        sc.add_cylinder(f"HeadTubeCol_{ti}", 0.0089, 0.0016, (tx, ty, tz0 + 0.0076),
                        segments=24, bevel=0.0003, mat=sh["chrome"], col=col)
        # Internal dark graphite anode box plate + top/bottom mica spacers
        sc.add_beveled_box(f"HeadPlateL_{ti}", (0.0014, 0.0075, 0.019), (tx - 0.0036, ty, tz0 + 0.0185),
                           bevel=0.0003, mat=sh["graphite"], col=col)
        sc.add_beveled_box(f"HeadPlateR_{ti}", (0.0014, 0.0075, 0.019), (tx + 0.0036, ty, tz0 + 0.0185),
                           bevel=0.0003, mat=sh["graphite"], col=col)
        sc.add_beveled_box(f"HeadPlateBack_{ti}", (0.0076, 0.0014, 0.018), (tx, ty + 0.0035, tz0 + 0.0185),
                           bevel=0.0002, mat=sh["graphite"], col=col)
        for mz in (tz0 + 0.0095, tz0 + 0.0278):
            sc.add_cylinder(f"HeadMica_{ti}_{mz:.3f}", 0.0064, 0.0009, (tx, ty, mz), segments=20, mat=sh["mica"], col=col)
        # Twin thin glowing warm-amber heater filaments inside the anode cage!
        for fx_o in (-0.0016, 0.0016):
            sc.add_cylinder(f"HeadGlow_{ti}_{fx_o:.4f}", 0.00075 if not glow_only else 0.0016, 0.016, (tx + fx_o, ty - 0.0005, tz0 + 0.0185),
                            segments=10, mat=tube_glow, col=glow_col)
        # Silver getter flashing disc inside dome top + lathe-turned domed EL34 glass envelope!
        sc.add_cylinder(f"HeadGetter_{ti}", 0.0052, 0.0014, (tx, ty, tz0 + 0.0325), segments=20, mat=getter_mat, col=col)
        if not glow_only:
            g_obj = sc.add_turned_lathe(
                f"HeadTube_{ti}",
                [(0.0080, 0.0075), (0.0082, 0.0295), (0.0074, 0.0342), (0.0040, 0.0372), (0.0008, 0.0384)],
                segments=32, location=(tx, ty, tz0), mat=tube_glass, col=col, cap_top=True)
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

    # Engraved brass control panel w/ 4 corner mounting screws, REAL deep hollow 1/4" INPUT jack & 6 sculpted knobs!
    head_face = sc.add_uv_plane("HeadFace", HW - 0.026, 0.052, (0.0, hfy - 0.0012, HZ - 0.022),
                                rot=(math.pi * 0.5, 0.0, 0.0), mat=face_mat, col=col)
    for sx in (-1.0, 1.0):
        for sz in (-1.0, 1.0):
            fx, fz = sx * 0.136, HZ - 0.022 + sz * 0.020
            sc.add_hex_screw(f"HeadFaceBolt_{int(sx)}_{int(sz)}", (fx, hfy - 0.0016, fz),
                             radius=0.0018, height=0.0012, rot=(math.pi * 0.5, 0.0, 0.0), mat=sh["chrome"], col=col)

    # REAL deep hollow 1/4" guitar INPUT jack cleanly between PILOT jewel (-0.114) and GAIN knob (-0.068)
    in_x, in_z = -0.092, HZ - 0.023
    sc.add_hollow_trs_jack("HeadIn", (in_x, hfy - 0.0012, in_z), "-Y",
                           [head_face, head_wall_b], sh, col, scale=0.56)

    for ki in range(6):
        kx = -0.068 + ki * 0.027
        sc.add_knurled_cylinder(f"AmpKnob_{ki}", 0.0085, 0.012, ribs=24, rib_depth=0.00042,
                                location=(kx, hfy - 0.007, HZ - 0.023), rot=(math.pi * 0.5, 0.0, 0.0),
                                bevel=0.0006, mat=sh["bakelite_black"], col=col)
        sc.add_cylinder(f"AmpKnobCap_{ki}", 0.0068, 0.0022, (kx, hfy - 0.0132, HZ - 0.023),
                        rot=(math.pi * 0.5, 0.0, 0.0), segments=48, bevel=0.0005, mat=sh["brass"], col=col)
        ang = -0.7 + ki * 0.28
        sc.add_beveled_box(f"AmpKnobIdx_{ki}", (0.0015, 0.0013, 0.0050),
                           (kx + math.sin(ang) * 0.0031, hfy - 0.0145, HZ - 0.023 + math.cos(ang) * 0.0031),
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
    # REAL recessed hollow top cooling vent cavity cut into HeadShell + metal bezel & 5 angled steel louvers!
    top_z = head_base_z + head_foot_h + HH
    vent_cut = sc.add_beveled_box("_HeadVentCut", (0.146, 0.042, 0.014), (0.0, 0.036, top_z - 0.0045), bevel=0.0, col=col)
    sc.apply_boolean_cut(head_shell, vent_cut, operation="DIFFERENCE", remove_cutter=True)
    vent_bezel = sc.add_beveled_box("HeadVentBezel", (0.156, 0.052, 0.0022), (0.0, 0.036, top_z + 0.0002),
                                    bevel=0.0006, segments=2, mat=sh["black_metal"], col=col)
    vent_bezel_cut = sc.add_beveled_box("_HeadVentBezCut", (0.146, 0.042, 0.008), (0.0, 0.036, top_z), bevel=0.0, col=col)
    sc.apply_boolean_cut(vent_bezel, vent_bezel_cut, operation="DIFFERENCE", remove_cutter=True)
    sc.add_beveled_box("HeadVentFloor", (0.150, 0.046, 0.0015), (0.0, 0.036, top_z - 0.0112),
                       bevel=0.0, mat=recess_mat, col=col)
    for li in range(5):
        ly = 0.036 - 0.016 + li * 0.008
        sc.add_beveled_box(f"HeadVentSlat_{li}", (0.144, 0.0032, 0.0016), (0.0, ly, top_z + 0.0008),
                           rot=(0.24, 0.0, 0.0), bevel=0.0004, mat=sh["steel"], col=col)
    # 2 chassis-retention bolts w/ cup washers on amp head top deck (authentic Marshall detail!)
    for sx in (-1.0, 1.0):
        sc.add_cylinder(f"HeadChasWash_{int(sx)}", 0.0048, 0.0012, (sx * 0.118, -0.022, top_z + 0.0006),
                        segments=32, mat=sh["steel"], col=col)
        sc.add_hex_screw(f"HeadChasBolt_{int(sx)}", (sx * 0.118, -0.022, top_z + 0.0014),
                         radius=0.0028, height=0.0018, mat=sh["chrome"], col=col)
    # Curved molded leather strap handle entering inner faces of chrome end caps cleanly (+1.4mm clear of vent bezel!)
    strap_pts = [
        (-0.0535, 0.0, top_z + 0.0068),
        (-0.040,  0.0, top_z + 0.0112),
        ( 0.000,  0.0, top_z + 0.0155),
        ( 0.040,  0.0, top_z + 0.0112),
        ( 0.0535, 0.0, top_z + 0.0068),
    ]
    strap = sc.add_swept_tube("HeadHandle", strap_pts, 0.0048, mat=sh["rubber"], col=col)
    strap.scale = (1.0, 1.65, 1.0)
    strap.location = (0.0, 0.0, 0.0)
    for sx in (-1.0, 1.0):
        sc.add_beveled_box(f"HandleCap_{int(sx)}", (0.020, 0.028, 0.013), (sx * 0.062, 0.0, top_z + 0.0062),
                           bevel=0.0014, segments=2, mat=sh["chrome"], col=col)
        sc.add_cylinder(f"HandleScr_{int(sx)}", 0.0024, 0.0014, (sx * 0.064, 0.0, top_z + 0.0130),
                        segments=24, bevel=0.0006, mat=sh["steel"], col=col)

    # Rear amp head anodized service panel: 2x REAL hollow SPEAKER OUT 1/4" jacks + REAL hollow IEC C14 AC mains socket!
    ry = HD * 0.5 + 0.0005
    rz = HZ - 0.022
    head_rear_plate = sc.add_beveled_box("HeadRearPlate", (HW - 0.036, 0.0032, 0.044), (0.0, ry, rz),
                                         bevel=0.0010, mat=sh["black_metal"], col=col)
    for jx in (-0.088, -0.056):
        sc.add_hollow_trs_jack(f"HeadSpk_{jx:.3f}", (jx, ry + 0.0016, rz), "+Y",
                               [head_rear_plate, head_shell], sh, col, scale=0.54)
    # REAL 11mm-deep hollow IEC C14 mains socket w/ 3 solid brass blades + bayonet FUSE holder!
    sc.add_fuse_holder("HeadFuse", (0.052, ry + 0.0016, rz), "+Y", sh, col, scale=0.92)
    sc.add_hollow_iec_c14((0.098, ry + 0.0016, rz), "+Y", [head_rear_plate, head_shell], sh, col, name_pfx="HeadIEC")
    for sx in (-1.0, 1.0):
        for sz in (-1.0, 1.0):
            sc.add_hex_screw(f"HeadRearScr_{int(sx)}_{int(sz)}", (sx * (HW * 0.5 - 0.026), ry + 0.0016, rz + sz * 0.015),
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


if __name__ == "__main__":
    mode = sys.argv[sys.argv.index("--") + 1] if "--" in sys.argv else "preview"
    if mode in ("full", "--batch", "batch"):
        run_full()
    else:
        run_preview()
