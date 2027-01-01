"""100% Original CC0-1.0 Blender 5.3.1 builder & Cycles OptiX renderer for
MiBoX TT-120 two-tier high-mass direct-drive mastering turntable
(`vinyl_master.blend`).

Key upgrades:
  - Two-tier stepped plinth w/ dark rubber isolation waist band & 4 heavy ribbed
    isolation feet at exact z = 0.000
  - Machined recessed platter cavity bezel, 3 rows of crisp 3D chrome strobe
    dots, lathe-turned platter rim & fine-pebble charcoal slipmat
  - 24-rib knurled power dial w/ strobe hood, recessed switch bezels, two-tier
    pop-up target lamp, recessed pitch-fader tray, 32-rib knurled VTA ring,
    graduated anti-skate dial, damped cueing lever, open CNC gimbal, calibrated
    counterweight, ribbed SME collar & perforated slotted magnesium headshell
    with finger lift + dual bolts + 4 colored cartridge lead wires!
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
TMP_DIR = SCRIPT_DIR / "_tmp_vinyl"
PREVIEW_DIR = Path(r"C:\Users\miska\.gemini\antigravity\brain\c697266f-fdb6-41f2-8ba9-33dec8a484f4\scratch\cycles_previews")
MASTER_BLEND = SCRIPT_DIR / "vinyl_master.blend"

FULL_W, FULL_H = 768, 432
DISC_W, DISC_H = 512, 320
ARM_W, ARM_H = 384, 384

PW, PD, FOOT_H, BODY_H = 0.400, 0.320, 0.018, 0.040
TOP_Z = FOOT_H + BODY_H  # 0.058 m
PLATTER_CX, PLATTER_CY = -0.036, 0.012
PLATTER_R = 0.124
MAT_TOP_Z = TOP_Z + 0.0128

# Bold hero camera framing with clean >= 22 px unclipped margins on all 4 sides
CAM_POS = (0.118, -0.715, 0.535)
CAM_TARGET = (-0.004, 0.000, 0.024)
CAM_LENS = 52.0


def build_turntable(theme: str, cart_mode: str = "mm"):
    sc.clear_scene()
    scene = bpy.context.scene
    tm = sc.make_theme_materials(theme)
    sh = sc.make_shared_mats()
    is_light = theme in ("ivory", "whiteMonster")

    plinth_col = sc.create_collection("Plinth")
    arm_col = sc.create_collection("TonearmAndSpindle")
    disc_col = sc.create_collection("Disc")

    plinth_rgb = {
        "ivory": (0.74, 0.66, 0.53),
        "charcoal": (0.115, 0.125, 0.148),
        "metal": (0.70, 0.72, 0.76),
        "darkMetal": (0.052, 0.056, 0.070),
        "whiteMonster": (0.85, 0.87, 0.90),
        "user": (0.25, 0.155, 0.090),
    }[theme]
    plinth_met = 0.94 if theme == "metal" else (0.86 if theme == "darkMetal" else (0.35 if theme == "charcoal" else 0.0))
    plinth_rough = 0.28 if theme == "metal" else (0.22 if theme == "whiteMonster" else 0.28)
    if theme == "user":
        plinth_mat = sc.make_walnut_mat("TT_WalnutPlinth", 0.94)
    else:
        plinth_mat = sc.make_pbr_mat(
            "TT_Plinth", plinth_rgb, plinth_met, plinth_rough,
            coat_weight=0.12 if is_light else 0.10,
            anisotropic=0.62 if plinth_met > 0.5 else 0.0,
            brush_axis=(1, 14, 1) if plinth_met > 0.5 else None,
            bump_scale=380, bump_strength=0.024, ao_strength=0.45,
        )
    lower_mat = sc.make_pbr_mat("TT_LowerPlinth", (0.036, 0.038, 0.046), 0.72, 0.36, bump_scale=360, bump_strength=0.032, ao_strength=0.50)
    arm_dark = sc.make_pbr_mat("TT_ArmDark", (0.062, 0.066, 0.078), 0.88, 0.26, anisotropic=0.68, ao_strength=0.42)
    arm_hw_mat = arm_dark if is_light else (sh["steel"] if theme == "metal" else arm_dark)
    accent_ring = sh["brass"] if theme in ("ivory", "user") else (sh["chrome"] if theme in ("metal", "whiteMonster") else sh["steel"])
    slipmat_mat = sc.make_radial_groove_mat(
        "TT_Slipmat", (0.008, 0.009, 0.011), roughness=0.90, metallic=0.0,
        groove_scale=340.0, groove_strength=0.032, coat_weight=0.0, anisotropic=0.12, wear=0.14,
    )
    strobe_band_mat = sc.make_pbr_mat("TT_StrobeBand", (0.026, 0.028, 0.034), 0.85, 0.32)
    red_led = sc.make_pbr_mat("TT_RedLed", (1.0, 0.12, 0.06), emission_color=(1.0, 0.14, 0.06), emission_strength=4.6)
    blue_led = sc.make_pbr_mat("TT_BlueLed", (0.12, 0.52, 1.0), emission_color=(0.12, 0.55, 1.0), emission_strength=4.2)
    warm_lamp = sc.make_pbr_mat("TT_WarmLamp", (1.0, 0.84, 0.55), emission_color=(1.0, 0.82, 0.50), emission_strength=3.6)

    # 1. Two-tier stepped cast plinth w/ dark rubber isolation waist band + 4 ribbed feet at z = 0.000
    plinth_lower = sc.add_beveled_box("PlinthLower", (PW - 0.008, PD - 0.008, 0.014), (0.0, 0.0, FOOT_H + 0.007),
                                      bevel=0.0009, segments=2, mat=lower_mat, col=plinth_col)
    sc.add_beveled_box("PlinthWaist", (PW - 0.020, PD - 0.020, 0.006), (0.0, 0.0, FOOT_H + 0.0165),
                       bevel=0.0006, segments=2, mat=sh["rubber"], col=plinth_col)
    plinth_upper = sc.add_beveled_box("PlinthUpper", (PW, PD, 0.021), (0.0, 0.0, FOOT_H + 0.0295),
                                      bevel=0.0009, segments=2, mat=plinth_mat, col=plinth_col)
    for sx in (-1.0, 1.0):
        for sy in (-1.0, 1.0):
            fx, fy = sx * (PW * 0.5 - 0.038), sy * (PD * 0.5 - 0.034)
            sc.add_knurled_cylinder(
                f"FootRub_{int(sx)}_{int(sy)}", 0.024, FOOT_H * 0.62, ribs=24, rib_depth=0.0007,
                location=(fx, fy, FOOT_H * 0.31), bevel=0.0006, mat=sh["rubber"], col=plinth_col,
            )
            sc.add_cylinder(
                f"FootRing_{int(sx)}_{int(sy)}", 0.0265, FOOT_H * 0.40, (fx, fy, FOOT_H * 0.80),
                segments=40, bevel=0.0012, mat=accent_ring, col=plinth_col,
            )
            # Corner top deck hex screws WITH flat stainless washers
            bx, by = sx * (PW * 0.5 - 0.011), sy * (PD * 0.5 - 0.011)
            sc.add_cylinder(f"CornerWash_{int(sx)}_{int(sy)}", 0.0034, 0.0006, (bx, by, TOP_Z - 0.0001),
                            segments=16, mat=sh["steel"], col=plinth_col)
            sc.add_hex_screw(
                f"CornerBolt_{int(sx)}_{int(sy)}", (bx, by, TOP_Z + 0.0002),
                radius=0.0020, height=0.0014, mat=sh["chrome"], col=plinth_col,
            )

    # Rear 45-adapter pocket well w/ stepped hollow collar + seated aluminum 45 RPM adapter puck (zero clipping!)
    sc.add_turned_lathe("AdapterRim", [
        (0.0152, TOP_Z), (0.0192, TOP_Z), (0.0190, TOP_Z + 0.0028), (0.0152, TOP_Z + 0.0028),
    ], segments=48, location=(-0.166, 0.126, 0.0), mat=accent_ring, col=plinth_col)
    sc.add_cylinder("AdapterWell", 0.0150, 0.0014, (-0.166, 0.126, TOP_Z + 0.0007),
                    segments=48, mat=sh["rubber"], col=plinth_col)
    ap_prof = [
        (0.0052, 0.0), (0.0142, 0.0), (0.0142, 0.0036),
        (0.0132, 0.0044), (0.0062, 0.0044), (0.0052, 0.0036),
    ]
    sc.add_turned_lathe("AdapterPuck45", ap_prof, segments=48,
                        location=(-0.166, 0.126, TOP_Z + 0.0015),
                        mat=sh["steel"] if not is_light else accent_ring, col=plinth_col)

    # 2. Machined recessed platter cavity bezel (outer r = 0.132) + sloped cast platter w/ flat oval strobe bosses
    bezel_prof = [
        (PLATTER_R + 0.0020, TOP_Z),
        (PLATTER_R + 0.0082, TOP_Z),
        (PLATTER_R + 0.0068, TOP_Z + 0.0032),
        (PLATTER_R + 0.0020, TOP_Z + 0.0032),
    ]
    sc.add_turned_lathe("PlatterCavityBezel", bezel_prof, segments=96, location=(PLATTER_CX, PLATTER_CY, 0.0),
                        mat=accent_ring, col=plinth_col)
    # Conical SL-1200 sloped strobe rim flaring outward toward base (r_bot=PLATTER_R+0.0016 -> r_top=PLATTER_R-0.0030)
    slope_prof = [
        (0.010, TOP_Z),
        (PLATTER_R + 0.0016, TOP_Z),
        (PLATTER_R + 0.0016, TOP_Z + 0.0012),
        (PLATTER_R - 0.0030, TOP_Z + 0.0110),
        (0.010, TOP_Z + 0.0110),
    ]
    sc.add_turned_lathe("PlatterSub", slope_prof, segments=96, location=(PLATTER_CX, PLATTER_CY, 0.0),
                        mat=strobe_band_mat, col=plinth_col)
    lathe_rim_mat = sc.make_lathe_metal_mat("TT_PlatterRim", (0.84, 0.86, 0.90), roughness=0.20, ring_scale=240.0, bump_strength=0.024)
    sc.add_cylinder("PlatterTopRim", PLATTER_R - 0.0044, 0.0042, (PLATTER_CX, PLATTER_CY, TOP_Z + 0.0104),
                    segments=96, bevel=0.001, mat=lathe_rim_mat, col=plinth_col)

    # 3 staggered rows of flat cast machined oval strobe pads flush along the exact sloped skirt!
    slope_ang = math.atan2(0.0046, 0.0098)
    smesh = bpy.data.meshes.new("StrobeDots3D")
    sbm = bmesh.new()
    for row_i, (z_off, n_dots, pad_r, pad_h) in enumerate((
        (0.0032, 84, 0.00125, 0.00055),
        (0.0059, 68, 0.00175, 0.00062),
        (0.0087, 84, 0.00118, 0.00050),
    )):
        t_h = (z_off - 0.0012) / 0.0098
        rr = (PLATTER_R + 0.0016) * (1.0 - t_h) + (PLATTER_R - 0.0030) * t_h
        for di in range(n_dots):
            ang = 2.0 * math.pi * (di + 0.5 * (row_i % 2)) / n_dots
            x = PLATTER_CX + (rr + 0.00012) * math.cos(ang)
            y = PLATTER_CY + (rr + 0.00012) * math.sin(ang)
            # Align cylinder Z outward along skirt normal, flat-topped cast chrome strobe pad
            m_rot = Euler((0.0, 0.0, ang)).to_matrix().to_4x4() @ Euler((0.0, math.pi * 0.5 - slope_ang, 0.0)).to_matrix().to_4x4()
            m_rot.translation = Vector((x, y, TOP_Z + z_off))
            bmesh.ops.create_cone(
                sbm, cap_ends=True, cap_tris=False, segments=20,
                radius1=pad_r, radius2=pad_r * 0.88, depth=pad_h, matrix=m_rot,
            )
    sbm.to_mesh(smesh)
    sbm.free()
    sdots = bpy.data.objects.new("StrobeDots3D", smesh)
    for p in sdots.data.polygons:
        p.use_smooth = True
    sdots.data.materials.append(sh["chrome"])
    sc.link_obj(sdots, plinth_col)

    # Technics SL-1200 molded rubber slipmat seated cleanly on PlatterSub top (TOP_Z+0.0110, zero clipping!)
    sc.add_cylinder("Slipmat", PLATTER_R - 0.010, 0.0017, (PLATTER_CX, PLATTER_CY, MAT_TOP_Z - 0.00085),
                    segments=96, bevel=0.0005, mat=slipmat_mat, col=plinth_col)
    for ri, (r0, r1, h_rib) in enumerate((
        (0.044, 0.0465, 0.00038),
        (0.078, 0.0805, 0.00042),
        (PLATTER_R - 0.0128, PLATTER_R - 0.0100, 0.00050),
    )):
        sc.add_turned_lathe(f"SlipmatRib_{ri}", [
            (r0, MAT_TOP_Z - 0.0002),
            (r1, MAT_TOP_Z - 0.0002),
            (r1 - 0.0003, MAT_TOP_Z + h_rib),
            (r0 + 0.0003, MAT_TOP_Z + h_rib),
        ], segments=96, location=(PLATTER_CX, PLATTER_CY, 0.0), mat=slipmat_mat, col=plinth_col)

    # 3. Turned stainless center spindle (in arm_col for pure holdout OVER every disc!)
    sp_prof = [(0.0038, 0.0), (0.0038, 0.016), (0.0032, 0.0195), (0.0008, 0.023)]
    sc.add_turned_lathe("CenterSpindle", sp_prof, segments=64,
                        location=(PLATTER_CX, PLATTER_CY, MAT_TOP_Z - 0.004),
                        mat=sh["chrome"], col=arm_col, cap_top=True)

    # 4. Left-front Controls — MATHEMATICALLY CLEAR of platter bezel (r_outer = 0.132 around (-0.036, +0.012))!
    sc.add_cylinder("PowerBezel", 0.0165, 0.004, (-0.168, -0.092, TOP_Z + 0.002),
                    segments=64, bevel=0.0008, mat=lower_mat, col=plinth_col)
    sc.add_knurled_cylinder("PowerKnob", 0.0132, 0.021, ribs=24, rib_depth=0.0005,
                            location=(-0.168, -0.092, TOP_Z + 0.012), bevel=0.0005, mat=arm_hw_mat, col=plinth_col)
    # Round UV-mapped cap sitting strictly FLUSH inside the circular knurled PowerKnob (no square overhang!)
    bpy.ops.mesh.primitive_cylinder_add(vertices=48, radius=0.0118, depth=0.0006,
                                        location=(-0.168, -0.092, TOP_Z + 0.0228))
    ptop = bpy.context.active_object
    ptop.name = "PowerDialTop"
    pbm = bmesh.new()
    pbm.from_mesh(ptop.data)
    puv = pbm.loops.layers.uv.verify()
    for f in pbm.faces:
        for loop in f.loops:
            loop[puv].uv = (0.5 + loop.vert.co.x / 0.0236, 0.5 + loop.vert.co.y / 0.0236)
    pbm.to_mesh(ptop.data)
    pbm.free()
    ptop.data.materials.append(sc.make_image_mat("TT_PowerTop", TEX_DIR / "vinyl_power_dial.png", roughness=0.34))
    sc.link_obj(ptop, plinth_col)
    # Turned cylindrical Technics-style ruby strobe illuminator w/ REAL boolean optical lens pocket!
    strobe_hood = sc.add_cylinder("StrobeHood", 0.0072, 0.0145, (-0.1510, -0.0748, TOP_Z + 0.0072),
                                  segments=48, bevel=0.0010, mat=lower_mat, col=plinth_col)
    strobe_cut = sc.add_beveled_box("_StrobeWinCut", (0.0056, 0.0078, 0.0090), (-0.1462, -0.0718, TOP_Z + 0.0078),
                                    rot=(0.0, 0.0, -0.68), bevel=0.0, col=plinth_col)
    sc.apply_boolean_cut(strobe_hood, strobe_cut, operation="DIFFERENCE", remove_cutter=True)
    sc.add_cylinder("StrobeRing", 0.0076, 0.0022, (-0.1510, -0.0748, TOP_Z + 0.0142),
                    segments=48, bevel=0.0005, mat=sh["chrome"], col=plinth_col)
    ruby_strobe_glass = sc.make_pbr_mat(
        "TT_StrobeRubyLens", (0.72, 0.02, 0.01), 0.0, 0.06, coat_weight=1.0, coat_roughness=0.03,
        transmission=0.65, ior=1.52, emission_color=(1.0, 0.08, 0.02), emission_strength=3.6,
    )
    sc.add_beveled_box("StrobeGlow", (0.0052, 0.0074, 0.0086), (-0.1462, -0.0718, TOP_Z + 0.0078),
                       rot=(0.0, 0.0, -0.68), bevel=0.0014, mat=ruby_strobe_glass, col=plinth_col)

    # Satin matte-charcoal push-button material (eliminates harsh bright white edge glare on buttons!)
    btn_satin = sc.make_pbr_mat("TT_BtnSatin", (0.032, 0.034, 0.040), 0.14, 0.44, specular=0.18, bump_scale=480, bump_strength=0.020)
    led_unlit = sc.make_pbr_mat("TT_SpeedLedOff", (0.06, 0.02, 0.02), 0.0, 0.14, coat_weight=0.8, specular=0.25)

    # Recessed START/STOP switch bezel + satin button seated cleanly above bezel (zero overlap!)
    sc.add_beveled_box("StartBezel", (0.036, 0.026, 0.0022), (-0.168, -0.134, TOP_Z + 0.0011),
                       bevel=0.0006, mat=lower_mat, col=plinth_col)
    sc.add_beveled_box("StartStopBtn", (0.030, 0.020, 0.0050), (-0.168, -0.134, TOP_Z + 0.0048),
                       bevel=0.0008, mat=btn_satin, col=plinth_col)
    sc.add_uv_plane("StartStopLbl", 0.026, 0.016, (-0.168, -0.134, TOP_Z + 0.00745),
                    mat=sc.make_image_mat("TT_StartLbl", TEX_DIR / "vinyl_start_btn.png", roughness=0.42), col=plinth_col)

    # 3 separate recessed 33 / 45 / 78 speed buttons + active micro speed-indicator jewel LEDs!
    sc.add_beveled_box("SpeedBezel", (0.052, 0.025, 0.0022), (-0.112, -0.1355, TOP_Z + 0.0011),
                       bevel=0.0006, mat=lower_mat, col=plinth_col)
    for si_spd, (bx_s, spd_lbl) in enumerate(((-0.128, "33"), (-0.112, "45"), (-0.096, "78"))):
        sc.add_beveled_box(f"SpeedBtn_{spd_lbl}", (0.0132, 0.0145, 0.0046), (bx_s, -0.138, TOP_Z + 0.0046),
                           bevel=0.0007, mat=btn_satin, col=plinth_col)
        sc.add_uv_plane(f"SpeedLbl_{spd_lbl}", 0.0114, 0.0124, (bx_s, -0.138, TOP_Z + 0.00705),
                        mat=sc.make_image_mat(f"TT_SpeedLbl_{spd_lbl}", TEX_DIR / f"vinyl_speed_{spd_lbl}.png", roughness=0.42),
                        col=plinth_col)
        sc.add_cylinder(f"SpeedLedRing_{spd_lbl}", 0.0018, 0.0008, (bx_s, -0.1266, TOP_Z + 0.0025),
                        segments=20, mat=sh["chrome"], col=plinth_col)
        sc.add_cylinder(f"SpeedLed_{spd_lbl}", 0.0012, 0.0010, (bx_s, -0.1266, TOP_Z + 0.0029),
                        segments=20, bevel=0.0003, mat=red_led if si_spd == 0 else led_unlit, col=plinth_col)

    # Silkscreen brushed nameplate badge (`MiBoX TT-120 / QUARTZ DIRECT DRIVE`) + twin micro rivets!
    sc.add_beveled_box("PlinthBadgePlate", (0.058, 0.0130, 0.0014), (-0.036, -0.138, TOP_Z + 0.0007),
                       bevel=0.0004, mat=lower_mat, col=plinth_col)
    sc.add_uv_plane("PlinthBadge", 0.056, 0.0122, (-0.036, -0.138, TOP_Z + 0.0016),
                    mat=sc.make_image_mat("TT_PlinthBadge", TEX_DIR / "vinyl_plinth_badge.png", roughness=0.32, metallic=0.25, engraved_bump=0.14),
                    col=plinth_col)
    for rvx in (-0.062, -0.010):
        sc.add_cylinder(f"BadgeRiv_{int(rvx*1000)}", 0.0009, 0.0008, (rvx, -0.138, TOP_Z + 0.0016),
                        segments=14, mat=sh["chrome"], col=plinth_col)

    # Two-tier pop-up stylus target illuminator tower (strictly outside platter bezel!)
    sc.add_cylinder("TargetLampBase", 0.011, 0.004, (0.036, -0.132, TOP_Z + 0.002),
                    segments=64, bevel=0.0008, mat=accent_ring, col=plinth_col)
    sc.add_cylinder("TargetLampMid", 0.0080, 0.012, (0.036, -0.132, TOP_Z + 0.008),
                    segments=64, bevel=0.0008, mat=arm_hw_mat, col=plinth_col)
    sc.add_cylinder("TargetLampTop", 0.0064, 0.014, (0.036, -0.132, TOP_Z + 0.020),
                    segments=64, bevel=0.0012, mat=sh["steel"], col=plinth_col)
    sc.add_knurled_cylinder("TargetLampGrip", 0.0085, 0.0045, ribs=26, rib_depth=0.00035,
                            location=(0.036, -0.132, TOP_Z + 0.0135), mat=sh["rubber"], col=plinth_col)
    sc.add_beveled_box("TargetLens", (0.005, 0.002, 0.003), (0.032, -0.128, TOP_Z + 0.024),
                       rot=(0.0, 0.0, 0.72), bevel=0.0004, mat=warm_lamp, col=plinth_col)

    # 5. Recessed pitch-fader tray, theme-aware high-contrast scale, 4 Phillips mounting screws & concave ribbed slider
    pitch_tray_mat = sc.make_pbr_mat("TT_PitchTrayLight", (0.76, 0.77, 0.79), 0.78, 0.34, bump_scale=420, bump_strength=0.022) if is_light else lower_mat
    sc.add_beveled_box("PitchTray", (0.048, 0.098, 0.0025), (0.162, -0.078, TOP_Z + 0.0012),
                       bevel=0.0008, mat=pitch_tray_mat, col=plinth_col)
    for pi_s, (sx, sy) in enumerate(((-1.0, -1.0), (-1.0, 1.0), (1.0, -1.0), (1.0, 1.0))):
        sc.add_phillips_screw(f"PitchBolt_{int(sx)}_{int(sy)}", (0.162 + sx * 0.019, -0.078 + sy * 0.044, TOP_Z + 0.0025),
                              radius=0.0015, height=0.0009, slot_angle=0.18 + pi_s * 0.33, mat=sh["chrome"], col=plinth_col)
    pitch_tex = "vinyl_pitch_scale_dark.png" if is_light else "vinyl_pitch_scale.png"
    # Exact 0.500 AR (0.045 x 0.090) matching 512x1024 -> 0% UV stretch!
    sc.add_uv_plane("PitchScale", 0.045, 0.090, (0.162, -0.078, TOP_Z + 0.00265),
                    mat=sc.make_image_mat("TT_PitchScale", TEX_DIR / pitch_tex, roughness=0.35, use_alpha=True), col=plinth_col)
    pitch_slot_mat = sc.make_pbr_mat("TT_PitchSlotMat", (0.007, 0.008, 0.010), 0.0, 0.90, specular=0.12)
    sc.add_beveled_box("PitchSlot", (0.0056, 0.074, 0.0012), (0.162, -0.078, TOP_Z + 0.0032),
                       bevel=0.0, mat=pitch_slot_mat, col=plinth_col)
    # Sleek ergonomic fader knob strictly inside clear channel between pitch scale ticks (zero tick coverage!)
    sc.add_beveled_box("PitchCapBase", (0.0165, 0.013, 0.0056), (0.162, -0.078, TOP_Z + 0.0056),
                       bevel=0.0011, mat=arm_hw_mat, col=plinth_col)
    for sy_w in (-0.0046, 0.0046):
        sc.add_beveled_box(f"PitchCapWing_{int(sy_w*10000)}", (0.0170, 0.0034, 0.0028), (0.162, -0.078 + sy_w, TOP_Z + 0.0092),
                           bevel=0.0007, mat=arm_hw_mat, col=plinth_col)
    sc.add_beveled_box("PitchCapLip", (0.0174, 0.0024, 0.0030), (0.162, -0.078, TOP_Z + 0.0090),
                       bevel=0.0005, mat=accent_ring, col=plinth_col)
    sc.add_cylinder("QuartzBtn", 0.0058, 0.0045, (0.146, -0.016, TOP_Z + 0.0022),
                    segments=48, bevel=0.0006, mat=arm_hw_mat, col=plinth_col)
    sc.add_beveled_box("DirLedR", (0.005, 0.0025, 0.002), (0.146, -0.004, TOP_Z + 0.0009), bevel=0.0004, mat=red_led, col=plinth_col)
    sc.add_beveled_box("DirLedB", (0.005, 0.0025, 0.002), (0.146, -0.0085, TOP_Z + 0.0009), bevel=0.0004, mat=blue_led, col=plinth_col)

    # 6. Open-Gimbal S-Shaped Tonearm Assembly (in arm_col for pure holdout!)
    ax, ay = 0.140, 0.078
    sc.add_cylinder("ArmBaseOuter", 0.047, 0.009, (ax, ay, TOP_Z + 0.0045), segments=72, bevel=0.0012, mat=arm_hw_mat, col=arm_col)
    # 32-rib knurled VTA height adjustment collar (outer peak 29.1mm leaving 17.9mm flat shelf!)
    sc.add_knurled_cylinder("ArmHeightRing", 0.0285, 0.0085, ribs=32, rib_depth=0.0006,
                            location=(ax, ay, TOP_Z + 0.012), bevel=0.0005, mat=sh["steel"], col=arm_col)
    sc.add_cylinder("ArmPedestal", 0.0152, 0.013, (ax, ay, TOP_Z + 0.0190), segments=64, bevel=0.001, mat=arm_hw_mat, col=arm_col)
    # Graduated anti-skate dial seated 100% ON TOP of ArmBaseOuter (1.9mm from VTA, 2.0mm inside rim!)
    as_x, as_y = ax + 0.0340, ay - 0.0170
    sc.add_cylinder("AntiSkateBoss", 0.0070, 0.0032, (as_x, as_y, TOP_Z + 0.0102), segments=64, bevel=0.0006, mat=arm_hw_mat, col=arm_col)
    sc.add_cylinder("AntiSkateCollar", 0.0064, 0.0018, (as_x, as_y, TOP_Z + 0.0125), segments=64, bevel=0.0004, mat=sh["steel"], col=arm_col)
    sc.add_knurled_cylinder("AntiSkateDial", 0.0054, 0.0062, ribs=24, rib_depth=0.00024,
                            location=(as_x, as_y, TOP_Z + 0.0164), bevel=0.0004, mat=arm_hw_mat, col=arm_col)
    sc.add_cylinder("AntiSkateCap", 0.0043, 0.0016, (as_x, as_y, TOP_Z + 0.0199), segments=64, bevel=0.0004, mat=accent_ring, col=arm_col)
    sc.add_uv_plane("AntiSkateScale", 0.0080, 0.0080, (as_x, as_y, TOP_Z + 0.02076),
                    mat=sc.make_image_mat("TT_AntiSkateScale", TEX_DIR / "vinyl_antiskate_dial.png", roughness=0.30, use_alpha=True), col=arm_col)
    sc.add_beveled_box("AntiSkateDot", (0.0005, 0.0016, 0.00035), (as_x, as_y - 0.0008, TOP_Z + 0.0209), bevel=0.00008, mat=sh["black_metal"], col=arm_col)
    # Damped cueing lift lever seated 100% ON TOP of ArmBaseOuter (3.7mm from VTA, 4.6mm inside rim!)
    cue_x, cue_y = ax - 0.0245, ay - 0.0285
    sc.add_cylinder("CuePivot", 0.0048, 0.0068, (cue_x, cue_y, TOP_Z + 0.0120), segments=64, bevel=0.0008, mat=arm_hw_mat, col=arm_col)
    sc.add_cylinder("CuePivotCap", 0.0020, 0.0014, (cue_x, cue_y, TOP_Z + 0.0156), segments=48, bevel=0.0003, mat=sh["chrome"], col=arm_col)
    sc.add_swept_tube("CueLever", [
        (cue_x, cue_y, TOP_Z + 0.0120),
        (cue_x - 0.0060, cue_y - 0.0065, TOP_Z + 0.0122),
        (cue_x - 0.0130, cue_y - 0.0150, TOP_Z + 0.0176),
        (cue_x - 0.0180, cue_y - 0.0215, TOP_Z + 0.0205),
    ], 0.0016, bevel_res=16, resolution_u=28, mat=sh["chrome"], col=arm_col)
    sc.add_beveled_box("CuePaddle", (0.0068, 0.0096, 0.0028), (cue_x - 0.0190, cue_y - 0.0230, TOP_Z + 0.0208),
                       rot=(0.0, 0.0, 0.72), bevel=0.0011, mat=sh["rubber"], col=arm_col)
    # Sculpted SL-1200 arm rest w/ stepped base collar, sleek post, shoulder cap & flush U-cradle clip
    ar_x, ar_y = ax + 0.031, ay - 0.048
    sc.add_cylinder("ArmRestCollar", 0.0072, 0.0032, (ar_x, ar_y, TOP_Z + 0.0016), segments=64, bevel=0.0006, mat=sh["steel"], col=arm_col)
    sc.add_cylinder("ArmRestPost", 0.0032, 0.021, (ar_x, ar_y, TOP_Z + 0.0125), segments=48, bevel=0.0005, mat=arm_hw_mat, col=arm_col)
    sc.add_beveled_box("ArmRestBase", (0.0110, 0.0076, 0.0034), (ar_x, ar_y, TOP_Z + 0.0238), bevel=0.0008, mat=arm_hw_mat, col=arm_col)
    for rsx in (-0.0042, 0.0042):
        sc.add_beveled_box(f"ArmRestJaw_{int(rsx*1000)}", (0.0026, 0.0076, 0.0082), (ar_x + rsx, ar_y, TOP_Z + 0.0282), bevel=0.0008, mat=arm_hw_mat, col=arm_col)

    # Sculpted rounded CNC horseshoe gimbal arch seated 100% INSIDE circular beveled GimbalBase!
    gy_z = TOP_Z + 0.035
    arch_pts = [
        (-0.0124, 0.0, -0.0094),
        (-0.0130, 0.0, -0.0015),
        (-0.0114, 0.0,  0.0070),
        (-0.0062, 0.0,  0.0110),
        ( 0.0000, 0.0,  0.0118),
        ( 0.0062, 0.0,  0.0110),
        ( 0.0114, 0.0,  0.0070),
        ( 0.0130, 0.0, -0.0015),
        ( 0.0124, 0.0, -0.0094),
    ]
    g_arch = sc.add_swept_tube("GimbalArch", arch_pts, 0.0034, mat=arm_hw_mat, col=arm_col)
    g_arch.location = Vector((ax, ay, gy_z))
    g_arch.scale = (1.0, 1.45, 1.0)
    # Pivot boss housings where side screws enter the rounded arch
    for gs in (-1.0, 1.0):
        sc.add_cylinder(f"GimbalBoss_{int(gs)}", 0.0042, 0.0044, (ax + gs * 0.0136, ay, gy_z),
                        rot=(0.0, math.pi * 0.5, 0.0), segments=32, bevel=0.0006, mat=arm_hw_mat, col=arm_col)
        sc.add_cylinder(f"GimbalScrew_{int(gs)}", 0.0031, 0.0028, (ax + gs * 0.0158, ay, gy_z),
                        rot=(0.0, math.pi * 0.5, 0.0), segments=28, bevel=0.0005, mat=sh["chrome"], col=arm_col)
    sc.add_cylinder("GimbalBase", 0.0162, 0.0048, (ax, ay, gy_z - 0.0108), segments=48, bevel=0.0008, mat=arm_hw_mat, col=arm_col)
    sc.add_cylinder("GimbalPivotTop", 0.0042, 0.0046, (ax, ay, gy_z + 0.0150), segments=32, bevel=0.0005, mat=sh["chrome"], col=arm_col)

    # Machined flat-faced inner gimbal bearing block + cross-axle trunnions (ZERO curved cylinder saddle clipping!)
    sc.add_beveled_box("GimbalHub", (0.015, 0.011, 0.012), (ax, ay, gy_z), bevel=0.0011, mat=arm_hw_mat, col=arm_col)
    sc.add_cylinder("GimbalAxle", 0.0028, 0.025, (ax, ay, gy_z),
                    rot=(0.0, math.pi * 0.5, 0.0), segments=24, mat=sh["steel"], col=arm_col)
    sc.add_cylinder("GimbalCollar", 0.0048, 0.0148, (ax, ay, gy_z),
                    rot=(math.pi * 0.5, 0.0, 0.0), segments=48, bevel=0.0007, mat=sh["chrome"], col=arm_col)

    # Calibrated counterweight cleanly aft of ArmPedestal (+3.5mm axial gap!) w/ printed tracking-force scale band!
    sc.add_cylinder("Counterweight", 0.0132, 0.024, (ax, ay + 0.0315, gy_z),
                    rot=(math.pi * 0.5, 0.0, 0.0), segments=48, bevel=0.0016, mat=sh["steel"], col=arm_col)
    # True hollow tracking-force dial collar clearing TonearmTube (r_in=0.0038 > 0.0032 -> zero clipping!)
    wb_prof = [(0.0038, -0.0024), (0.0138, -0.0024), (0.0138, 0.0024), (0.0038, 0.0024)]
    sc.add_turned_lathe("WeightBand", wb_prof, segments=48,
                        location=(ax, ay + 0.0220, gy_z), rot=(math.pi * 0.5, 0.0, 0.0),
                        mat=sh["black_metal"], col=arm_col)
    w_scale = sc.add_label_band_cylinder(
        "WeightBandScale", 0.01392, 0.0038, (ax, ay + 0.0220, gy_z),
        sc.make_image_mat("TT_WeightScale", TEX_DIR / "vinyl_weight_scale.png", roughness=0.34),
        col=arm_col, segments=48,
    )
    w_scale.rotation_euler = Euler((math.pi * 0.5, 0.0, 0.0))
    sc.add_cylinder("WeightDecoupler", 0.0136, 0.003, (ax, ay + 0.0345, gy_z),
                    rot=(math.pi * 0.5, 0.0, 0.0), segments=48, bevel=0.0008, mat=sh["rubber"], col=arm_col)

    # Smooth swept S-shaped tubular tonearm reaching over the front-right edge of the platter
    arm_end = Vector((ax - 0.022, ay - 0.146, gy_z - 0.012))
    # S-shaped arm tube: playing over record (mm/mc/dj) OR parked on armrest clamp (off)
    if cart_mode == "off":
        arm_end = Vector((ax - 0.006, ay - 0.142, gy_z + 0.006))
        arm_pts = [
            (ax, ay + 0.028, gy_z),
            (ax, ay - 0.024, gy_z + 0.002),
            (ax + 0.004, ay - 0.072, gy_z + 0.004),
            (ax - 0.004, ay - 0.114, gy_z + 0.005),
            tuple(arm_end),
        ]
        shell_rot = Euler((0.0, 0.0, 0.06))
    else:
        arm_pts = [
            (ax, ay + 0.028, gy_z),
            (ax - 0.002, ay - 0.028, gy_z - 0.001),
            (ax + 0.006, ay - 0.072, gy_z - 0.004),
            (ax - 0.006, ay - 0.118, gy_z - 0.009),
            tuple(arm_end),
        ]
        shell_rot = Euler((0.0, 0.0, -0.44))
    sc.add_swept_tube("TonearmTube", arm_pts, 0.0032, mat=sh["steel"], col=arm_col)

    # Coaxial SME locking collar mated directly into headshell or Concorde DJ body
    shell_mat = shell_rot.to_matrix()
    shell_org = arm_end - (shell_mat @ Vector((0.0, 0.0215, 0.0)))

    def sh_pt(lx: float, ly: float, lz: float) -> Vector:
        return shell_org + (shell_mat @ Vector((lx, ly, lz)))

    collar_rot = (shell_mat.to_4x4() @ Euler((math.pi * 0.5, 0.0, 0.0)).to_matrix().to_4x4()).to_euler()
    sc.add_knurled_cylinder("SMECollar", 0.0052, 0.0095, ribs=18, rib_depth=0.00035,
                            location=sh_pt(0.0, 0.0205, 0.0),
                            rot=collar_rot, mat=sh["black_metal"], col=arm_col)
    sc.add_cylinder("SMEStub", 0.0036, 0.010, sh_pt(0.0, 0.0165, 0.0),
                    rot=collar_rot, segments=24, mat=sh["chrome"], col=arm_col)

    if cart_mode == "dj":
        # Sleek one-piece electric-blue & chrome Ortofon Concorde-style DJ cartridge!
        dj_blue = sc.make_pbr_mat("TT_DjBlue", (0.04, 0.28, 0.88), 0.25, 0.18, coat_weight=0.85, coat_roughness=0.05)
        dj_body = sc.add_beveled_box("ConcordeBody", (0.0105, 0.036, 0.0082), sh_pt(0.0, 0.000, -0.0018),
                                     rot=shell_rot, bevel=0.0028, segments=3, mat=dj_blue, col=arm_col)
        sc.add_beveled_box("ConcordeNose", (0.0082, 0.018, 0.0072), sh_pt(0.0, -0.022, -0.0040),
                           rot=(0.18, 0.0, shell_rot.z), bevel=0.0020, segments=2, mat=sh["chrome"], col=arm_col)
        sc.add_beveled_box("ConcordeStylus", (0.0090, 0.010, 0.0045), sh_pt(0.0, -0.019, -0.0082),
                           rot=shell_rot, bevel=0.0010, mat=dj_blue, col=arm_col)
        fl_tip = sh_pt(0.018, -0.006, 0.004)
        sc.add_swept_tube("FingerLift", [sh_pt(0.005, -0.002, 0.0), sh_pt(0.014, -0.004, 0.001), fl_tip],
                          0.0010, mat=sh["chrome"], col=arm_col)
        _ = dj_body
    else:
        shell_m = sh["brass"] if cart_mode == "mc" else arm_hw_mat
        sc.add_beveled_box("HeadshellRailL", (0.004, 0.036, 0.0042), sh_pt(-0.005, 0.0, 0.0), rot=shell_rot, bevel=0.0008, mat=shell_m, col=arm_col)
        sc.add_beveled_box("HeadshellRailR", (0.004, 0.036, 0.0042), sh_pt(0.005, 0.0, 0.0), rot=shell_rot, bevel=0.0008, mat=shell_m, col=arm_col)
        sc.add_beveled_box("HeadshellFront", (0.014, 0.007, 0.0042), sh_pt(0.0, -0.0145, 0.0), rot=shell_rot, bevel=0.0008, mat=shell_m, col=arm_col)
        sc.add_beveled_box("HeadshellRear", (0.014, 0.008, 0.0042), sh_pt(0.0, 0.014, 0.0), rot=shell_rot, bevel=0.0008, mat=shell_m, col=arm_col)
        sc.add_beveled_box("HeadshellMid", (0.013, 0.004, 0.0040), sh_pt(0.0, 0.0, 0.0), rot=shell_rot, bevel=0.0006, mat=shell_m, col=arm_col)
        fl_tip = sh_pt(0.022, -0.015, 0.005)
        sc.add_swept_tube("FingerLift", [sh_pt(0.006, -0.010, 0.0), sh_pt(0.016, -0.012, 0.001), fl_tip],
                          0.0011, mat=sh["chrome"], col=arm_col)
        bpy.ops.mesh.primitive_uv_sphere_add(segments=16, ring_count=10, radius=0.00145, location=fl_tip)
        fl_b = bpy.context.active_object
        fl_b.name = "FingerLiftTip"
        for p in fl_b.data.polygons:
            p.use_smooth = True
        fl_b.data.materials.append(sh["chrome"])
        sc.link_obj(fl_b, arm_col)

        if cart_mode == "mc":
            mc_red = sc.make_pbr_mat("TT_McRed", (0.62, 0.045, 0.055), 0.72, 0.22, coat_weight=0.55)
            sc.add_beveled_box("CartBody", (0.0124, 0.021, 0.0092), sh_pt(0.0, -0.0035, -0.0055), rot=shell_rot, bevel=0.0014, mat=mc_red, col=arm_col)
            for csx in (-0.0062, 0.0062):
                sc.add_beveled_box(f"CartShield_{int(csx*10000)}", (0.0009, 0.014, 0.0062), sh_pt(csx, -0.0015, -0.0046), rot=shell_rot, bevel=0.00025, mat=sh["brass"], col=arm_col)
            sc.add_beveled_box("StylusCap", (0.0108, 0.0110, 0.0046), sh_pt(0.0, -0.0115, -0.0080), rot=shell_rot, bevel=0.0012, mat=sh["brass"], col=arm_col)
        else:
            sc.add_beveled_box("CartBody", (0.0118, 0.021, 0.0085), sh_pt(0.0, -0.0035, -0.0052), rot=shell_rot, bevel=0.0011, mat=sh["black_metal"], col=arm_col)
            for csx in (-0.0059, 0.0059):
                sc.add_beveled_box(f"CartShield_{int(csx*10000)}", (0.0008, 0.013, 0.0052), sh_pt(csx, -0.0015, -0.0050), rot=shell_rot, bevel=0.00025, mat=sh["steel"], col=arm_col)
            green_mat = sc.make_pbr_mat("TT_StylusGreen", (0.032, 0.24, 0.10), 0.0, 0.34, coat_weight=0.10, coat_roughness=0.24, bump_scale=420, bump_strength=0.032, noise_rough_var=0.12)
            sc.add_beveled_box("StylusCap", (0.0108, 0.0115, 0.0052), sh_pt(0.0, -0.0115, -0.0080), rot=shell_rot, bevel=0.0012, mat=green_mat, col=arm_col)

        cant_end = sh_pt(0.0, -0.0145, -0.0136)
        sc.add_swept_tube("StylusCantilever", [sh_pt(0.0, -0.0082, -0.0096), cant_end], 0.00032, mat=sh["chrome"], col=arm_col)
        bpy.ops.mesh.primitive_cone_add(vertices=8, radius1=0.00035, radius2=0.00005, depth=0.0011,
                                        location=cant_end - Vector((0.0, 0.0, 0.00045)))
        tip = bpy.context.active_object
        tip.name = "StylusTip"
        tip.data.materials.append(sh["chrome"])
        sc.link_obj(tip, arm_col)
        for bx_o in (-0.0050, 0.0050):
            sc.add_cylinder(f"ShellWash_{bx_o}", 0.0019, 0.0005, sh_pt(bx_o, -0.005, 0.0022), segments=18, mat=sh["steel"], col=arm_col)
            sc.add_hex_screw(f"ShellBolt_{bx_o}", sh_pt(bx_o, -0.005, 0.0026),
                             radius=0.0013, height=0.0012, mat=sh["chrome"], col=arm_col)

        lead_specs = (
            ("LeadR", -0.0045, (0.85, 0.12, 0.10)),
            ("LeadG", -0.0015, (0.12, 0.72, 0.22)),
            ("LeadW",  0.0015, (0.90, 0.90, 0.88)),
            ("LeadB",  0.0045, (0.12, 0.36, 0.92)),
        )
        for lname, lx, rgb in lead_specs:
            lmat = sc.make_pbr_mat(f"TT_{lname}", rgb, 0.0, 0.38)
            p_start = sh_pt(lx, 0.0066, -0.0050)
            p_end = sh_pt(lx * 0.65, 0.0155, -0.0006)
            sc.add_swept_tube(
                lname,
                [p_start, sh_pt(lx * 1.10, 0.0112, -0.0026), p_end],
                0.00050, mat=lmat, col=arm_col,
            )
            # Hollow gold-plated cartridge pin clip sleeves at both wire terminations (clear of SMECollar & wire!)
            for ctag, cpt in (("A", sh_pt(lx, 0.0056, -0.0050)), ("B", sh_pt(lx * 0.65, 0.0165, -0.0006))):
                sc.add_turned_lathe(f"{lname}_Clip{ctag}", [
                    (0.00056, -0.0010), (0.00082, -0.0010), (0.00082, 0.0010), (0.00056, 0.0010),
                ], segments=20, location=cpt, rot=collar_rot, mat=sh["brass"], col=arm_col)

    # 7. Rear SL-1200 phono terminal bay: PHONO OUT L/R (gold RCA) + knurled GND thumbscrew + IEC C14!
    ry = PD * 0.5 + 0.0006
    rz = FOOT_H + 0.0275
    vinyl_rear = sc.add_beveled_box("VinylRearPlate", (0.172, 0.0032, 0.024), (-0.020, ry, rz),
                                    bevel=0.0006, segments=2, mat=sh["black_metal"], col=plinth_col)
    vinyl_rear_lbl = sc.add_rear_silkscreen("VinylRearSilk", 0.168, 0.022, (-0.020, ry + 0.00170, rz), TEX_DIR / "rear_vinyl.png", plinth_col)
    v_tgts = [o for o in (vinyl_rear_lbl, vinyl_rear, plinth_upper) if o is not None]
    sc.add_hollow_rca_jack("PhonoL", (-0.076, ry + 0.0018, rz), "+Y", False, v_tgts, sh, plinth_col, scale=0.80)
    sc.add_hollow_rca_jack("PhonoR", (-0.056, ry + 0.0018, rz), "+Y", True,  v_tgts, sh, plinth_col, scale=0.80)
    sc.add_gnd_thumbscrew("PhonoGnd", (-0.030, ry + 0.0018, rz), "+Y", sh, plinth_col, scale=0.74)
    sc.add_hollow_iec_c14((0.028, ry + 0.0018, rz), "+Y", v_tgts, sh, plinth_col, name_pfx="VinylIEC", scale=0.56)
    for sx in (-1.0, 1.0):
        sc.add_hex_screw(f"VinylRearScr_{int(sx)}", (-0.020 + sx * 0.079, ry + 0.0018, rz),
                         radius=0.0016, height=0.0012, rot=(-math.pi * 0.5, 0.0, 0.0), mat=sh["chrome"], col=plinth_col)

    return scene, plinth_col, arm_col, disc_col


def build_disc(kind: str, col: bpy.types.Collection):
    if kind == "Off":
        return []
    label_dir = TMP_DIR / "labels"
    specs = {
        "LP":        (0.115, 0.040, 0.0020, (0.014, 0.014, 0.017), 0.22, 0.00, 0.00, "lp.png",   False, False),
        "Single45":  (0.073, 0.035, 0.0018, (0.015, 0.015, 0.018), 0.24, 0.00, 0.00, "s45.png",  True,  False),
        "Shellac78": (0.110, 0.041, 0.0032, (0.034, 0.025, 0.019), 0.36, 0.00, 0.35, "s78.png",  False, False),
        "Worn":      (0.115, 0.040, 0.0020, (0.024, 0.022, 0.021), 0.34, 0.00, 0.65, "worn.png", False, False),
        "Dubplate":  (0.115, 0.040, 0.0024, (0.52,  0.54,  0.58),  0.19, 0.96, 0.00, "dub.png",  False, False),
        "HalfSpeed": (0.115, 0.040, 0.0028, (0.011, 0.011, 0.014), 0.17, 0.00, 0.00, "hs.png",   False, True),
    }
    rad, lrad, thick, base_col, rough, met, wear, lbl_png, has_spider, has_puck = specs[kind]
    objs = []
    mat_disc = sc.make_radial_groove_mat(
        f"Disc_{kind}", base_col, roughness=rough, metallic=met,
        groove_scale=920.0 if kind != "Shellac78" else 440.0,
        groove_strength=0.042 if kind != "Dubplate" else 0.028,
        coat_weight=0.58 if kind != "Worn" else 0.24,
        anisotropic=0.82, wear=wear,
    )
    # Seat vinyl LP cleanly ON TOP of SlipmatRib_0..2 (+0.55 mm above MAT_TOP_Z -> zero rib poke-through!)
    disc_z0 = MAT_TOP_Z + 0.00055
    bpy.ops.mesh.primitive_cylinder_add(vertices=128, radius=rad, depth=thick,
                                        location=(PLATTER_CX, PLATTER_CY, disc_z0 + thick * 0.5))
    disc = bpy.context.active_object
    disc.name = f"Record_{kind}"
    disc.data.materials.append(mat_disc)
    for p in disc.data.polygons:
        p.use_smooth = True
    es = disc.modifiers.new("EdgeSplit", "EDGE_SPLIT")
    es.split_angle = math.radians(38.0)
    sc.link_obj(disc, col)
    objs.append(disc)

    lbl_path = label_dir / lbl_png
    if lbl_path.exists():
        bpy.ops.mesh.primitive_cylinder_add(vertices=64, radius=lrad, depth=0.00035,
                                            location=(PLATTER_CX, PLATTER_CY, disc_z0 + thick + 0.0002))
        lbl = bpy.context.active_object
        lbl.name = f"Label_{kind}"
        bm = bmesh.new()
        bm.from_mesh(lbl.data)
        uv = bm.loops.layers.uv.verify()
        for f in bm.faces:
            for loop in f.loops:
                loop[uv].uv = (0.5 + loop.vert.co.x / (2.0 * lrad), 0.5 + loop.vert.co.y / (2.0 * lrad))
        bm.to_mesh(lbl.data)
        bm.free()
        lbl.data.materials.append(sc.make_image_mat(f"LabelMat_{kind}", lbl_path, roughness=0.52))
        sc.link_obj(lbl, col)
        objs.append(lbl)

    sh = sc.make_shared_mats()
    if has_spider:
        sp = sc.add_cylinder(
            "Spider45", 0.017, 0.0032,
            (PLATTER_CX, PLATTER_CY, disc_z0 + thick + 0.0017),
            segments=64, bevel=0.0005, mat=sh["spider_yellow"], col=col,
        )
        objs.append(sp)
    if has_puck:
        prof = [(0.025, 0.0), (0.025, 0.009), (0.022, 0.016), (0.014, 0.018), (0.004, 0.018)]
        objs.append(sc.add_turned_lathe("HalfSpeedPuck", prof, segments=64,
                                        location=(PLATTER_CX, PLATTER_CY, disc_z0 + thick),
                                        mat=sh["brass"], col=col, cap_top=True))
    return objs


def setup_studio(scene, exp: float, transparent: bool, samples: int):
    sc.setup_cycles_optix(scene, width=FULL_W, height=FULL_H, samples=samples, transparent=transparent, exposure=exp)
    sc.disable_caustics(scene, 3.0)
    sc.set_world_studio_gradient(scene, (0.035, 0.038, 0.048, 1.0), (0.19, 0.21, 0.25, 1.0), strength=0.64)
    rig = sc.setup_studio_rig(target=CAM_TARGET, scale=0.86, key_mult=1.08)
    rig["ground"].location.z = 0.0
    cam = sc.setup_camera("VinylCam", CAM_POS, CAM_TARGET, lens_mm=CAM_LENS)
    return rig, cam


def _projected_bbox_uv(scene, cam, objs, pad=0.022):
    bpy.context.view_layer.update()
    us, vs = [], []
    for o in objs:
        if o.type not in ("MESH", "CURVE"):
            continue
        for corner in o.bound_box:
            wc = o.matrix_world @ Vector(corner)
            u, v = sc.world_to_uv(scene, cam, wc)
            us.append(u)
            vs.append(v)
    return [
        round(max(0.0, min(us) - pad), 6),
        round(max(0.0, min(vs) - pad), 6),
        round(min(1.0, max(us) + pad), 6),
        round(min(1.0, max(vs) + pad), 6),
    ]


def save_layout(scene, cam, arm_col):
    # Compute exact projected disc crop (full 11.9cm LP + tall HalfSpeed puck)
    dpts = []
    for k in range(32):
        a = 2.0 * math.pi * k / 32.0
        dpts.append((PLATTER_CX + 0.121 * math.cos(a), PLATTER_CY + 0.121 * math.sin(a), MAT_TOP_Z))
        dpts.append((PLATTER_CX + 0.121 * math.cos(a), PLATTER_CY + 0.121 * math.sin(a), MAT_TOP_Z + 0.004))
    dpts.append((PLATTER_CX, PLATTER_CY, MAT_TOP_Z + 0.022))
    duvs = [sc.world_to_uv(scene, cam, p) for p in dpts]
    dpad = 0.022
    disc_rect = [
        round(max(0.0, min(u for u, _ in duvs) - dpad), 6),
        round(max(0.0, min(v for _, v in duvs) - dpad), 6),
        round(min(1.0, max(u for u, _ in duvs) + dpad), 6),
        round(min(1.0, max(v for _, v in duvs) + dpad), 6),
    ]
    arm_rect = _projected_bbox_uv(scene, cam, list(arm_col.objects), pad=0.024)

    speed_world = [(-0.128, -0.138, TOP_Z + 0.007), (-0.112, -0.138, TOP_Z + 0.007), (-0.096, -0.138, TOP_Z + 0.007)]
    strobe_world = (-0.150, -0.075, TOP_Z + 0.008)
    layout = {
        "tileW": FULL_W, "tileH": FULL_H,
        "discW": DISC_W, "discH": DISC_H, "discCount": 7,
        "discRect": disc_rect,
        "armW": ARM_W, "armH": ARM_H,
        "armRect": arm_rect,
        "platterCenter": [round(v, 6) for v in sc.world_to_uv(scene, cam, (PLATTER_CX, PLATTER_CY, MAT_TOP_Z))],
        "speedLeds": [[round(v, 6) for v in sc.world_to_uv(scene, cam, p)] for p in speed_world],
        "strobePt": [round(v, 6) for v in sc.world_to_uv(scene, cam, strobe_world)],
    }
    (SCRIPT_DIR / "vinyl_layout.json").write_text(json.dumps(layout, indent=2), encoding="utf-8")
    print("  [vinyl] layout:", layout)


def run_preview():
    PREVIEW_DIR.mkdir(parents=True, exist_ok=True)
    for theme, dkind, fname in (
        ("darkMetal", "LP", "cc0_vinyl_darkMetal_LP.png"),
        ("ivory", "Single45", "cc0_vinyl_ivory_45.png"),
        ("whiteMonster", "Dubplate", "cc0_vinyl_whiteMonster_Dub.png"),
        ("metal", "Off", "cc0_vinyl_metal_Off.png"),
    ):
        scene, _, _, disc_col = build_turntable(theme)
        build_disc(dkind, disc_col)
        exp = 0.18 if theme == "darkMetal" else (-0.06 if theme == "whiteMonster" else (-0.04 if theme == "ivory" else 0.10))
        rig, _ = setup_studio(scene, exp, False, 72)
        rig["ground"].is_shadow_catcher = False
        bgc = (0.05, 0.055, 0.068, 1.0) if theme == "darkMetal" else (0.86, 0.84, 0.79, 1.0)
        for n in rig["ground"].data.materials[0].node_tree.nodes:
            if n.type == "BSDF_PRINCIPLED":
                n.inputs["Base Color"].default_value = bgc
        if theme == "darkMetal":
            bpy.ops.file.pack_all()
            bpy.ops.wm.save_as_mainfile(filepath=str(MASTER_BLEND))
        sc.render_to(scene, PREVIEW_DIR / fname)
        print(f"Saved {fname}")


def run_full():
    TMP_DIR.mkdir(parents=True, exist_ok=True)
    disc_names = ("LP", "Single45", "Shellac78", "Worn", "Dubplate", "HalfSpeed", "Off")
    for i, theme in enumerate(sc.THEMES):
        scene, plinth_col, arm_col, disc_col = build_turntable(theme)
        exp = {"darkMetal": 0.04, "charcoal": 0.02, "metal": -0.24, "user": -0.12, "ivory": -0.28, "whiteMonster": -0.38}[theme]
        rig, cam = setup_studio(scene, exp, True, 80)
        if i == 0:
            save_layout(scene, cam, arm_col)
        if theme == "darkMetal":
            build_disc("LP", disc_col)
            bpy.ops.file.pack_all()
            bpy.ops.wm.save_as_mainfile(filepath=str(MASTER_BLEND))
            sc.set_collection_visibility(disc_col, False)
        sc.render_to(scene, TMP_DIR / f"plinth_{i}_{theme}.png")
        print(f"  [vinyl] plinth_{i}_{theme}.png")

    for i, kind in enumerate(disc_names):
        scene, plinth_col, arm_col, disc_col = build_turntable("darkMetal")
        sc.set_collection_holdout(plinth_col, True)
        sc.set_collection_holdout(arm_col, True)
        build_disc(kind, disc_col)
        rig, _ = setup_studio(scene, 0.18, True, 76)
        rig["ground"].hide_render = True
        sc.render_to(scene, TMP_DIR / f"disc_raw_{i}_{kind}.png")
        print(f"  [vinyl] disc_raw_{i}_{kind}.png")

    for i, theme in enumerate(sc.THEMES):
        scene, plinth_col, arm_col, disc_col = build_turntable(theme, "mm")
        sc.set_collection_holdout(plinth_col, True)
        exp = {"darkMetal": 0.04, "charcoal": 0.02, "metal": -0.24, "user": -0.12, "ivory": -0.28, "whiteMonster": -0.38}[theme]
        rig, _ = setup_studio(scene, exp, True, 72)
        rig["ground"].hide_render = True
        sc.render_to(scene, TMP_DIR / f"arm_raw_{i}_{theme}.png")
        print(f"  [vinyl] arm_raw_{i}_{theme}.png")

    for ci, cmode in enumerate(("mm", "mc", "dj", "off")):
        scene, plinth_col, arm_col, disc_col = build_turntable("darkMetal", cmode)
        sc.set_collection_holdout(plinth_col, True)
        rig, _ = setup_studio(scene, 0.04, True, 76)
        rig["ground"].hide_render = True
        sc.render_to(scene, TMP_DIR / f"cart_{ci}_{cmode}_raw.png")
        print(f"  [vinyl] cart_{ci}_{cmode}_raw.png")


def build_drive_overlay(drive_mode: int, col: bpy.types.Collection) -> None:
    """Holdout 3D turntable drive hardware overlays composited between plinth & disc."""
    sh = sc.make_shared_mats()
    if drive_mode == 0:
        # Belt-Drive: exposed turned-brass outboard motor pulley at rear-left + taut rubber belt + bronze lip
        mx, my = -0.170, 0.088
        sc.add_cylinder("BeltMotorHousing", 0.017, 0.008, (mx, my, TOP_Z + 0.004),
                        segments=48, bevel=0.0010, mat=sh["black_metal"], col=col)
        sc.add_cylinder("BeltMotorRing", 0.014, 0.004, (mx, my, TOP_Z + 0.0095),
                        segments=48, bevel=0.0006, mat=sh["brass"], col=col)
        pulley_prof = [(0.004, 0.0), (0.0092, 0.0), (0.0092, 0.003), (0.0076, 0.0045),
                       (0.0076, 0.0095), (0.0092, 0.0110), (0.0092, 0.0140), (0.004, 0.0140)]
        sc.add_turned_lathe("BeltPulley", pulley_prof, segments=48,
                            location=(mx, my, TOP_Z + 0.0115), mat=sh["brass"], col=col, cap_top=True)
        # Matte-black taut drive belt wrapping around outboard pulley and platter sub-rim
        belt_mat = sc.make_pbr_mat("TT_DriveBelt", (0.014, 0.015, 0.018), 0.0, 0.72)
        dx, dy = PLATTER_CX - mx, PLATTER_CY - my
        dist = math.hypot(dx, dy)
        ang_c = math.atan2(dy, dx)
        # Tangent belt loop (flat vertical ribbon)
        rp = 0.0079
        r_pl = PLATTER_R + 0.0008
        z_belt = TOP_Z + 0.0155
        pts = []
        for k in range(10):
            a = ang_c + math.pi * 0.55 + math.pi * 0.90 * k / 9.0
            pts.append((mx + rp * math.cos(a), my + rp * math.sin(a), z_belt))
        for k in range(18):
            a = ang_c - math.pi * 0.45 + math.pi * 0.90 * k / 17.0
            pts.append((PLATTER_CX + r_pl * math.cos(a), PLATTER_CY + r_pl * math.sin(a), z_belt))
        pts.append(pts[0])
        sc.add_swept_tube("DriveBeltLoop", pts, 0.0018, mat=belt_mat, col=col)
        # Warm brushed bronze platter accent ring
        sc.add_turned_lathe("BeltPlatterLip", [
            (PLATTER_R - 0.0020, TOP_Z + 0.0096), (PLATTER_R + 0.0022, TOP_Z + 0.0096),
            (PLATTER_R + 0.0018, TOP_Z + 0.0124), (PLATTER_R - 0.0020, TOP_Z + 0.0124),
        ], segments=96, location=(PLATTER_CX, PLATTER_CY, 0.0), mat=sh["brass"], col=col)
    elif drive_mode == 1:
        # Direct-Drive: precision chrome/black Quartz-Lock strobe turret hood + glowing amber-cyan optical window
        sc.add_beveled_box("DD_StrobeTurret", (0.016, 0.020, 0.018), (-0.1505, -0.0745, TOP_Z + 0.010),
                           rot=(0.0, 0.0, -0.68), bevel=0.0012, segments=2, mat=sh["black_metal"], col=col)
        sc.add_beveled_box("DD_StrobeCap", (0.014, 0.018, 0.003), (-0.1505, -0.0745, TOP_Z + 0.020),
                           rot=(0.0, 0.0, -0.68), bevel=0.0008, mat=sh["chrome"], col=col)
        amber_em = sc.make_pbr_mat("DD_StrobePrism", (1.0, 0.45, 0.08), 0.0, 0.08,
                                   emission_color=(1.0, 0.48, 0.10), emission_strength=3.8)
        sc.add_beveled_box("DD_StrobeWindow", (0.0055, 0.0095, 0.0085), (-0.1455, -0.0705, TOP_Z + 0.0095),
                           rot=(0.0, 0.0, -0.68), bevel=0.0008, mat=amber_em, col=col)
        sc.add_turned_lathe("DD_QuartzBezel", [
            (0.0062, TOP_Z + 0.0002), (0.0096, TOP_Z + 0.0002),
            (0.0092, TOP_Z + 0.0038), (0.0062, TOP_Z + 0.0038),
        ], segments=48, location=(0.146, -0.016, 0.0), mat=sh["chrome"], col=col)
        cyan_em = sc.make_pbr_mat("DD_QuartzGlow", (0.10, 0.72, 1.0), 0.0, 0.10,
                                  emission_color=(0.14, 0.78, 1.0), emission_strength=2.8)
        sc.add_cylinder("DD_QuartzRing", 0.0068, 0.0012, (0.146, -0.016, TOP_Z + 0.0040),
                        segments=48, mat=cyan_em, col=col)
    elif drive_mode == 2:
        # Idler-Drive: vintage stepped champagne-brass heavy cast platter skirt + chrome speed-gate lever
        sc.add_turned_lathe("IdlerBrassSkirt", [
            (PLATTER_R - 0.003, TOP_Z + 0.0006), (PLATTER_R + 0.0060, TOP_Z + 0.0006),
            (PLATTER_R + 0.0052, TOP_Z + 0.0058), (PLATTER_R + 0.0022, TOP_Z + 0.0066),
            (PLATTER_R + 0.0018, TOP_Z + 0.0112), (PLATTER_R - 0.003, TOP_Z + 0.0112),
        ], segments=96, location=(PLATTER_CX, PLATTER_CY, 0.0), mat=sh["brass"], col=col)
        # Slotted vintage speed-gate plate & chrome lever on left deck (clear of power dial & platter!)
        gx, gy = -0.168, -0.022
        sc.add_beveled_box("IdlerGatePlate", (0.024, 0.044, 0.0030), (gx, gy, TOP_Z + 0.0015),
                           bevel=0.0006, segments=2, mat=sh["brass"], col=col)
        sc.add_beveled_box("IdlerGateSlot", (0.0042, 0.030, 0.0016), (gx, gy, TOP_Z + 0.0031),
                           bevel=0.0, mat=sh["black_metal"], col=col)
        lever = sc.add_cylinder("IdlerLeverShaft", 0.0022, 0.022, (gx, gy - 0.004, TOP_Z + 0.012),
                                segments=24, bevel=0.0004, mat=sh["chrome"], col=col)
        lever.rotation_euler = Euler((0.28, 0.0, 0.0))
        sc.add_beveled_box("IdlerLeverKnob", (0.010, 0.014, 0.007), (gx, gy - 0.009, TOP_Z + 0.022),
                           bevel=0.0018, segments=2, mat=sh["bakelite_black"], col=col)


def build_clamp_overlay(gen_mode: int, col: bpy.types.Collection) -> None:
    """Holdout 3D record stabilizer clamps resting cleanly atop a 12\" disc."""
    sh = sc.make_shared_mats()
    z0 = MAT_TOP_Z + 0.00265
    if gen_mode == 0:
        # Lacquer: low-profile brushed-silver CNC clamp ring + emerald bubble spirit-level cap
        prof = [(0.0042, 0.0), (0.022, 0.0), (0.022, 0.006), (0.019, 0.011), (0.0042, 0.011)]
        sc.add_turned_lathe("ClampLacquer", prof, segments=64,
                            location=(PLATTER_CX, PLATTER_CY, z0), mat=sh["chrome"], col=col)
        em_glass = sc.make_pbr_mat("ClampLevelGlass", (0.06, 0.85, 0.45), 0.0, 0.08,
                                   coat_weight=1.0, emission_color=(0.08, 0.72, 0.40), emission_strength=0.45)
        sc.add_cylinder("ClampBubble", 0.0075, 0.0022, (PLATTER_CX + 0.0095, PLATTER_CY, z0 + 0.0114),
                        segments=32, bevel=0.0005, mat=em_glass, col=col)
    elif gen_mode == 1:
        # Direct-Metal: heavy knurled champagne-brass mastering weight puck + matte-black rubber damping band
        prof = [(0.0042, 0.0), (0.024, 0.0), (0.024, 0.008), (0.021, 0.016), (0.016, 0.0185), (0.0042, 0.0185)]
        sc.add_turned_lathe("ClampBrassWeight", prof, segments=64,
                            location=(PLATTER_CX, PLATTER_CY, z0), mat=sh["brass"], col=col)
        sc.add_knurled_cylinder("ClampBrassKnurl", 0.0242, 0.0072, ribs=36, rib_depth=0.00045,
                                location=(PLATTER_CX, PLATTER_CY, z0 + 0.0045), bevel=0.0004,
                                mat=sh["brass"], col=col)
        sc.add_cylinder("ClampRubberBand", 0.0226, 0.0032, (PLATTER_CX, PLATTER_CY, z0 + 0.0110),
                        segments=64, bevel=0.0004, mat=sh["rubber"], col=col)
    elif gen_mode == 2:
        # Printed: sleek matte-black anodized carbon-steel clamp + silver strobe top ring
        prof = [(0.0042, 0.0), (0.0225, 0.0), (0.0225, 0.0075), (0.0185, 0.0125), (0.0042, 0.0125)]
        sc.add_turned_lathe("ClampCarbon", prof, segments=64,
                            location=(PLATTER_CX, PLATTER_CY, z0), mat=sh["black_metal"], col=col)
        sc.add_turned_lathe("ClampSilverRing", [
            (0.012, z0 + 0.0122), (0.0172, z0 + 0.0122), (0.0172, z0 + 0.0132), (0.012, z0 + 0.0132),
        ], segments=64, location=(PLATTER_CX, PLATTER_CY, 0.0), mat=sh["chrome"], col=col)


def run_variants():
    TMP_DIR.mkdir(parents=True, exist_ok=True)
    for di, dname in enumerate(("belt", "direct", "idler")):
        scene, plinth_col, arm_col, disc_col = build_turntable("darkMetal")
        sc.set_collection_holdout(plinth_col, True)
        sc.set_collection_holdout(arm_col, True)
        build_drive_overlay(di, disc_col)
        rig, _ = setup_studio(scene, 0.14, True, 68)
        rig["ground"].hide_render = True
        sc.render_to(scene, TMP_DIR / f"drive_{di}_{dname}.png")
        print(f"  [vinyl] drive_{di}_{dname}.png")

    for gi, gname in enumerate(("lacquer", "direct", "printed")):
        scene, plinth_col, arm_col, disc_col = build_turntable("darkMetal")
        sc.set_collection_holdout(plinth_col, True)
        sc.set_collection_holdout(arm_col, True)
        build_clamp_overlay(gi, disc_col)
        rig, _ = setup_studio(scene, 0.14, True, 68)
        rig["ground"].hide_render = True
        sc.render_to(scene, TMP_DIR / f"clamp_{gi}_{gname}_raw.png")
        print(f"  [vinyl] clamp_{gi}_{gname}_raw.png")


if __name__ == "__main__":
    mode = sys.argv[sys.argv.index("--") + 1] if "--" in sys.argv else "preview"
    if mode in ("full", "--batch", "batch"):
        run_full()
        run_variants()
    elif mode == "variants":
        run_variants()
    else:
        run_preview()
