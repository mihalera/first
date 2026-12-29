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

PW, PD, FOOT_H, BODY_H = 0.356, 0.276, 0.018, 0.040
TOP_Z = FOOT_H + BODY_H  # 0.058 m
PLATTER_CX, PLATTER_CY = -0.038, 0.002
PLATTER_R = 0.129
MAT_TOP_Z = TOP_Z + 0.0128

# Bold hero camera framing with clean >= 22 px unclipped margins on all 4 sides
CAM_POS = (0.108, -0.625, 0.470)
CAM_TARGET = (-0.006, -0.006, 0.024)
CAM_LENS = 52.0


def build_turntable(theme: str):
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
    plinth_rough = 0.22 if theme in ("metal", "whiteMonster") else (0.28 if theme in ("ivory", "user") else 0.28)
    plinth_mat = sc.make_pbr_mat(
        "TT_Plinth", plinth_rgb, plinth_met, plinth_rough,
        coat_weight=0.38 if is_light or theme == "user" else 0.16,
        anisotropic=0.65 if plinth_met > 0.5 else 0.0,
        bump_scale=380, bump_strength=0.024, ao_strength=0.45,
    )
    lower_mat = sc.make_pbr_mat("TT_LowerPlinth", (0.036, 0.038, 0.046), 0.72, 0.36, bump_scale=360, bump_strength=0.032, ao_strength=0.50)
    arm_dark = sc.make_pbr_mat("TT_ArmDark", (0.062, 0.066, 0.078), 0.88, 0.26, anisotropic=0.68, ao_strength=0.42)
    arm_hw_mat = arm_dark if is_light else (sh["steel"] if theme == "metal" else arm_dark)
    accent_ring = sh["brass"] if theme in ("ivory", "user") else (sh["chrome"] if theme in ("metal", "whiteMonster") else sh["steel"])
    slipmat_mat = sc.make_pbr_mat("TT_Slipmat", (0.014, 0.015, 0.018), 0.0, 0.88, specular=0.22, bump_scale=620, bump_strength=0.055, ao_strength=0.55)
    strobe_band_mat = sc.make_pbr_mat("TT_StrobeBand", (0.026, 0.028, 0.034), 0.85, 0.32)
    red_led = sc.make_pbr_mat("TT_RedLed", (1.0, 0.12, 0.06), emission_color=(1.0, 0.14, 0.06), emission_strength=4.6)
    blue_led = sc.make_pbr_mat("TT_BlueLed", (0.12, 0.52, 1.0), emission_color=(0.12, 0.55, 1.0), emission_strength=4.2)
    warm_lamp = sc.make_pbr_mat("TT_WarmLamp", (1.0, 0.84, 0.55), emission_color=(1.0, 0.82, 0.50), emission_strength=3.6)

    # 1. Two-tier stepped cast plinth w/ dark rubber isolation waist band + 4 ribbed feet at z = 0.000
    sc.add_beveled_box("PlinthLower", (PW - 0.008, PD - 0.008, 0.014), (0.0, 0.0, FOOT_H + 0.007),
                       bevel=0.0025, segments=2, mat=lower_mat, col=plinth_col)
    sc.add_beveled_box("PlinthWaist", (PW - 0.020, PD - 0.020, 0.006), (0.0, 0.0, FOOT_H + 0.0165),
                       bevel=0.001, segments=2, mat=sh["rubber"], col=plinth_col)
    sc.add_beveled_box("PlinthUpper", (PW, PD, 0.021), (0.0, 0.0, FOOT_H + 0.0295),
                       bevel=0.0040, segments=3, mat=plinth_mat, col=plinth_col)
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
            # Corner top deck hex screws
            sc.add_hex_screw(
                f"CornerBolt_{int(sx)}_{int(sy)}",
                (sx * (PW * 0.5 - 0.014), sy * (PD * 0.5 - 0.014), TOP_Z - 0.0005),
                radius=0.0022, height=0.0014, mat=sh["chrome"], col=plinth_col,
            )

    # Rear 45-adapter pocket well w/ stepped machined collar
    sc.add_cylinder("AdapterRim", 0.021, 0.0028, (-PW * 0.5 + 0.028, PD * 0.5 - 0.028, TOP_Z + 0.0014),
                    segments=36, bevel=0.0008, mat=accent_ring, col=plinth_col)
    sc.add_cylinder("AdapterWell", 0.017, 0.0036, (-PW * 0.5 + 0.028, PD * 0.5 - 0.028, TOP_Z + 0.0015),
                    segments=32, mat=sh["rubber"], col=plinth_col)

    # 2. Machined recessed platter cavity bezel + die-cast platter w/ 3D chrome strobe dots
    bezel_prof = [
        (PLATTER_R + 0.002, TOP_Z),
        (PLATTER_R + 0.010, TOP_Z),
        (PLATTER_R + 0.008, TOP_Z + 0.0032),
        (PLATTER_R + 0.002, TOP_Z + 0.0032),
    ]
    sc.add_turned_lathe("PlatterCavityBezel", bezel_prof, segments=96, location=(PLATTER_CX, PLATTER_CY, 0.0),
                        mat=accent_ring, col=plinth_col)
    sc.add_cylinder("PlatterSub", PLATTER_R, 0.0112, (PLATTER_CX, PLATTER_CY, TOP_Z + 0.0056),
                    segments=96, bevel=0.0012, mat=strobe_band_mat, col=plinth_col)
    lathe_rim_mat = sc.make_lathe_metal_mat("TT_PlatterRim", (0.84, 0.86, 0.90), roughness=0.18, ring_scale=240.0, bump_strength=0.024)
    sc.add_cylinder("PlatterTopRim", PLATTER_R - 0.0045, 0.0042, (PLATTER_CX, PLATTER_CY, TOP_Z + 0.0104),
                    segments=96, bevel=0.001, mat=lathe_rim_mat, col=plinth_col)

    # 3 staggered rows of crisp 3D machined chrome strobe dots
    smesh = bpy.data.meshes.new("StrobeDots3D")
    sbm = bmesh.new()
    for row_i, (z_off, n_dots, rad_dot, rr) in enumerate((
        (0.0034, 84, 0.0014, PLATTER_R + 0.0002),
        (0.0064, 68, 0.0019, PLATTER_R - 0.0008),
        (0.0094, 84, 0.0013, PLATTER_R - 0.0020),
    )):
        for di in range(n_dots):
            ang = 2.0 * math.pi * (di + 0.5 * (row_i % 2)) / n_dots
            x = PLATTER_CX + rr * math.cos(ang)
            y = PLATTER_CY + rr * math.sin(ang)
            m = Euler((0.0, 0.0, ang)).to_matrix().to_4x4()
            m.translation = Vector((x, y, TOP_Z + z_off))
            bmesh.ops.create_icosphere(sbm, subdivisions=1, radius=rad_dot, matrix=m)
    sbm.to_mesh(smesh)
    sbm.free()
    sdots = bpy.data.objects.new("StrobeDots3D", smesh)
    sdots.data.materials.append(sh["chrome"])
    sc.link_obj(sdots, plinth_col)

    # Fine-pebble charcoal felt/rubber slipmat
    sc.add_cylinder("Slipmat", PLATTER_R - 0.010, 0.0026, (PLATTER_CX, PLATTER_CY, MAT_TOP_Z - 0.0013),
                    segments=96, bevel=0.0006, mat=slipmat_mat, col=plinth_col)

    # 3. Turned stainless center spindle (in arm_col for pure holdout OVER every disc!)
    sp_prof = [(0.0038, 0.0), (0.0038, 0.016), (0.0032, 0.0195), (0.0008, 0.023)]
    sc.add_turned_lathe("CenterSpindle", sp_prof, segments=32,
                        location=(PLATTER_CX, PLATTER_CY, MAT_TOP_Z - 0.004),
                        mat=sh["chrome"], col=arm_col, cap_top=True)

    # 4. Left-front Controls: 24-rib knurled power dial w/ strobe hood, recessed switch bezels, target lamp
    sc.add_cylinder("PowerBezel", 0.0175, 0.004, (-0.151, -0.068, TOP_Z + 0.002),
                    segments=36, bevel=0.0008, mat=lower_mat, col=plinth_col)
    sc.add_knurled_cylinder("PowerKnob", 0.0138, 0.021, ribs=24, rib_depth=0.0005,
                            location=(-0.151, -0.068, TOP_Z + 0.012), bevel=0.0005, mat=arm_hw_mat, col=plinth_col)
    sc.add_uv_plane("PowerDialTop", 0.022, 0.022, (-0.151, -0.068, TOP_Z + 0.0230),
                    mat=sc.make_image_mat("TT_PowerTop", TEX_DIR / "vinyl_power_dial.png", roughness=0.34), col=plinth_col)
    sc.add_beveled_box("StrobeHood", (0.010, 0.014, 0.015), (-0.134, -0.060, TOP_Z + 0.0075),
                       bevel=0.002, mat=lower_mat, col=plinth_col)
    sc.add_beveled_box("StrobeGlow", (0.005, 0.008, 0.009), (-0.131, -0.060, TOP_Z + 0.008),
                       bevel=0.0012, mat=red_led, col=plinth_col)

    # Recessed START/STOP switch bezel + button
    sc.add_beveled_box("StartBezel", (0.036, 0.026, 0.003), (-0.150, -0.104, TOP_Z + 0.0015),
                       bevel=0.0008, mat=lower_mat, col=plinth_col)
    sc.add_beveled_box("StartStopBtn", (0.030, 0.020, 0.006), (-0.150, -0.104, TOP_Z + 0.004),
                       bevel=0.0012, mat=arm_hw_mat, col=plinth_col)
    sc.add_uv_plane("StartStopLbl", 0.026, 0.016, (-0.150, -0.104, TOP_Z + 0.0073),
                    mat=sc.make_image_mat("TT_StartLbl", TEX_DIR / "vinyl_start_btn.png", roughness=0.34), col=plinth_col)

    # Recessed 33/45/78 speed strip bezel
    sc.add_beveled_box("SpeedBezel", (0.052, 0.021, 0.003), (-0.106, -0.118, TOP_Z + 0.0015),
                       bevel=0.0008, mat=lower_mat, col=plinth_col)
    sc.add_beveled_box("SpeedStrip", (0.046, 0.016, 0.0055), (-0.106, -0.118, TOP_Z + 0.0038),
                       bevel=0.0008, mat=arm_hw_mat, col=plinth_col)
    sc.add_uv_plane("SpeedLbl", 0.044, 0.014, (-0.106, -0.118, TOP_Z + 0.0068),
                    mat=sc.make_image_mat("TT_SpeedLbl", TEX_DIR / "vinyl_speed_lbl.png", roughness=0.34), col=plinth_col)

    # Two-tier pop-up stylus target illuminator tower
    sc.add_cylinder("TargetLampBase", 0.012, 0.004, (0.016, -0.118, TOP_Z + 0.002),
                    segments=28, bevel=0.0008, mat=accent_ring, col=plinth_col)
    sc.add_cylinder("TargetLampMid", 0.0085, 0.012, (0.016, -0.118, TOP_Z + 0.008),
                    segments=28, bevel=0.0008, mat=arm_hw_mat, col=plinth_col)
    sc.add_cylinder("TargetLampTop", 0.0068, 0.014, (0.016, -0.118, TOP_Z + 0.020),
                    segments=24, bevel=0.0012, mat=sh["steel"], col=plinth_col)
    sc.add_beveled_box("TargetLens", (0.005, 0.002, 0.003), (0.012, -0.114, TOP_Z + 0.024),
                       rot=(0.0, 0.0, 0.72), bevel=0.0004, mat=warm_lamp, col=plinth_col)

    # 5. Recessed pitch-fader tray, theme-aware calibrated scale & concave T-bar slider
    sc.add_beveled_box("PitchTray", (0.048, 0.096, 0.0025), (0.145, -0.072, TOP_Z + 0.0012),
                       bevel=0.0008, mat=lower_mat if not is_light else plinth_mat, col=plinth_col)
    pitch_tex = "vinyl_pitch_scale_dark.png" if is_light else "vinyl_pitch_scale.png"
    sc.add_uv_plane("PitchScale", 0.042, 0.088, (0.145, -0.072, TOP_Z + 0.0028),
                    mat=sc.make_image_mat("TT_PitchScale", TEX_DIR / pitch_tex, roughness=0.35, use_alpha=True), col=plinth_col)
    sc.add_beveled_box("PitchSlot", (0.0055, 0.074, 0.002), (0.145, -0.072, TOP_Z + 0.0026),
                       bevel=0.0, mat=sh["rubber"], col=plinth_col)
    # Concave T-bar slider cap with metallic center line
    sc.add_beveled_box("PitchCapBase", (0.019, 0.013, 0.007), (0.145, -0.072, TOP_Z + 0.006),
                       bevel=0.0014, mat=arm_hw_mat, col=plinth_col)
    sc.add_beveled_box("PitchCapLip", (0.021, 0.003, 0.004), (0.145, -0.072, TOP_Z + 0.0105),
                       bevel=0.0008, mat=accent_ring, col=plinth_col)
    sc.add_cylinder("QuartzBtn", 0.0058, 0.0045, (0.130, -0.012, TOP_Z + 0.0022),
                    segments=20, bevel=0.0006, mat=arm_hw_mat, col=plinth_col)
    sc.add_beveled_box("DirLedR", (0.005, 0.0025, 0.002), (0.130, 0.0, TOP_Z + 0.0015), bevel=0.0004, mat=red_led, col=plinth_col)
    sc.add_beveled_box("DirLedB", (0.005, 0.0025, 0.002), (0.130, -0.0045, TOP_Z + 0.0015), bevel=0.0004, mat=blue_led, col=plinth_col)

    # 6. Open-Gimbal S-Shaped Tonearm Assembly (in arm_col for pure holdout!)
    ax, ay = 0.124, 0.068
    sc.add_cylinder("ArmBaseOuter", 0.038, 0.009, (ax, ay, TOP_Z + 0.0045), segments=48, bevel=0.001, mat=arm_hw_mat, col=arm_col)
    # 32-rib knurled VTA height adjustment collar
    sc.add_knurled_cylinder("ArmHeightRing", 0.0315, 0.0085, ribs=32, rib_depth=0.0006,
                            location=(ax, ay, TOP_Z + 0.012), bevel=0.0005, mat=sh["steel"], col=arm_col)
    sc.add_cylinder("ArmPedestal", 0.020, 0.015, (ax, ay, TOP_Z + 0.020), segments=32, bevel=0.001, mat=arm_hw_mat, col=arm_col)
    # Graduated anti-skate dial + damped cueing lever + arm rest post
    sc.add_knurled_cylinder("AntiSkateDial", 0.0088, 0.008, ribs=20, rib_depth=0.00035,
                            location=(ax + 0.029, ay - 0.016, TOP_Z + 0.012), mat=arm_hw_mat, col=arm_col)
    sc.add_cylinder("AntiSkateCap", 0.0068, 0.002, (ax + 0.029, ay - 0.016, TOP_Z + 0.0165), segments=24, mat=accent_ring, col=arm_col)
    sc.add_swept_tube("CueLever", [(ax - 0.020, ay - 0.024, TOP_Z + 0.012), (ax - 0.032, ay - 0.034, TOP_Z + 0.019), (ax - 0.038, ay - 0.044, TOP_Z + 0.020)],
                      0.0018, mat=sh["chrome"], col=arm_col)
    sc.add_beveled_box("ArmRestPost", (0.0065, 0.0065, 0.022), (ax + 0.031, ay - 0.042, TOP_Z + 0.011), bevel=0.001, mat=arm_hw_mat, col=arm_col)

    # Open CNC rectangular gimbal yoke
    gy_z = TOP_Z + 0.035
    sc.add_beveled_box("GimbalL", (0.0052, 0.018, 0.024), (ax - 0.0135, ay, gy_z), bevel=0.001, mat=arm_hw_mat, col=arm_col)
    sc.add_beveled_box("GimbalR", (0.0052, 0.018, 0.024), (ax + 0.0135, ay, gy_z), bevel=0.001, mat=arm_hw_mat, col=arm_col)
    sc.add_beveled_box("GimbalTop", (0.032, 0.018, 0.0052), (ax, ay, gy_z + 0.011), bevel=0.001, mat=arm_hw_mat, col=arm_col)
    sc.add_cylinder("GimbalPivotTop", 0.0044, 0.005, (ax, ay, gy_z + 0.0142), segments=24, mat=sh["chrome"], col=arm_col)

    # Calibrated counterweight w/ knurled dial band & rubber decoupler ring
    sc.add_cylinder("Counterweight", 0.0132, 0.024, (ax, ay + 0.028, gy_z),
                    rot=(math.pi * 0.5, 0.0, 0.0), segments=40, bevel=0.0016, mat=sh["steel"], col=arm_col)
    sc.add_cylinder("WeightBand", 0.0140, 0.0045, (ax, ay + 0.017, gy_z),
                    rot=(math.pi * 0.5, 0.0, 0.0), segments=40, mat=sh["black_metal"], col=arm_col)
    sc.add_cylinder("WeightDecoupler", 0.0136, 0.003, (ax, ay + 0.031, gy_z),
                    rot=(math.pi * 0.5, 0.0, 0.0), segments=40, mat=sh["rubber"], col=arm_col)

    # Smooth swept S-shaped tubular tonearm reaching over the front-right edge of the platter
    arm_pts = [
        (ax, ay + 0.018, gy_z),
        (ax - 0.002, ay - 0.028, gy_z - 0.001),
        (ax + 0.006, ay - 0.072, gy_z - 0.004),
        (ax - 0.006, ay - 0.118, gy_z - 0.009),
        (ax - 0.022, ay - 0.146, gy_z - 0.012),
    ]
    sc.add_swept_tube("TonearmTube", arm_pts, 0.0032, mat=sh["steel"], col=arm_col)

    # Ribbed SME collar + perforated slotted magnesium headshell + finger lift + 4 colored lead wires
    hx, hy, hz = ax - 0.028, ay - 0.156, gy_z - 0.0125
    shell_rot = Euler((0.0, 0.0, -0.44))
    shell_mat = shell_rot.to_matrix()
    shell_org = Vector((hx - 0.006, hy - 0.012, hz))

    def sh_pt(lx: float, ly: float, lz: float) -> Vector:
        return shell_org + (shell_mat @ Vector((lx, ly, lz)))

    sc.add_knurled_cylinder("SMECollar", 0.0054, 0.009, ribs=18, rib_depth=0.00035,
                            location=(ax - 0.021, ay - 0.144, gy_z - 0.0115),
                            rot=(math.pi * 0.5, 0.0, 0.42), mat=sh["black_metal"], col=arm_col)
    # Build slotted magnesium headshell using two longitudinal rails + front/rear bridges
    sc.add_beveled_box("HeadshellRailL", (0.004, 0.036, 0.0042), sh_pt(-0.005, 0.0, 0.0), rot=shell_rot, bevel=0.0008, mat=arm_hw_mat, col=arm_col)
    sc.add_beveled_box("HeadshellRailR", (0.004, 0.036, 0.0042), sh_pt(0.005, 0.0, 0.0), rot=shell_rot, bevel=0.0008, mat=arm_hw_mat, col=arm_col)
    sc.add_beveled_box("HeadshellFront", (0.014, 0.007, 0.0042), sh_pt(0.0, -0.0145, 0.0), rot=shell_rot, bevel=0.0008, mat=arm_hw_mat, col=arm_col)
    sc.add_beveled_box("HeadshellRear", (0.014, 0.008, 0.0042), sh_pt(0.0, 0.014, 0.0), rot=shell_rot, bevel=0.0008, mat=arm_hw_mat, col=arm_col)
    sc.add_beveled_box("HeadshellMid", (0.013, 0.004, 0.0040), sh_pt(0.0, 0.0, 0.0), rot=shell_rot, bevel=0.0006, mat=arm_hw_mat, col=arm_col)
    # Curved finger lift tab on outer edge
    sc.add_swept_tube("FingerLift", [sh_pt(0.006, -0.010, 0.0), sh_pt(0.016, -0.012, 0.001), sh_pt(0.022, -0.015, 0.005)],
                      0.0011, mat=sh["chrome"], col=arm_col)
    # Cartridge body + emerald stylus + dual stainless bolts
    sc.add_beveled_box("CartBody", (0.012, 0.022, 0.009), sh_pt(0.0, -0.004, -0.0055), rot=shell_rot, bevel=0.001, mat=sh["black_metal"], col=arm_col)
    green_mat = sc.make_pbr_mat("TT_StylusGreen", (0.08, 0.68, 0.28), 0.0, 0.26, coat_weight=0.35)
    sc.add_beveled_box("StylusCap", (0.011, 0.012, 0.0055), sh_pt(0.0, -0.012, -0.0085), rot=shell_rot, bevel=0.001, mat=green_mat, col=arm_col)
    for bx_o in (-0.0038, 0.0038):
        sc.add_hex_screw(f"ShellBolt_{bx_o}", sh_pt(bx_o, -0.004, 0.0022),
                         radius=0.0014, height=0.0012, mat=sh["chrome"], col=arm_col)

    # 4 tiny colored cartridge lead wires (Red, Green, White, Blue)
    lead_specs = (
        ("LeadR", -0.0045, (0.85, 0.12, 0.10)),
        ("LeadG", -0.0015, (0.12, 0.72, 0.22)),
        ("LeadW",  0.0015, (0.90, 0.90, 0.88)),
        ("LeadB",  0.0045, (0.12, 0.36, 0.92)),
    )
    for lname, lx, rgb in lead_specs:
        lmat = sc.make_pbr_mat(f"TT_{lname}", rgb, 0.0, 0.38)
        sc.add_swept_tube(
            lname,
            [sh_pt(lx, 0.006, -0.005), sh_pt(lx * 1.15, 0.012, -0.002), sh_pt(lx * 0.7, 0.018, 0.0)],
            0.00055, mat=lmat, col=arm_col,
        )

    return scene, plinth_col, arm_col, disc_col


def build_disc(kind: str, col: bpy.types.Collection):
    if kind == "Off":
        return []
    label_dir = TMP_DIR / "labels"
    specs = {
        "LP":        (0.119, 0.041, 0.0020, (0.014, 0.014, 0.017), 0.22, 0.00, 0.00, "lp.png",   False, False),
        "Single45":  (0.075, 0.036, 0.0018, (0.015, 0.015, 0.018), 0.24, 0.00, 0.00, "s45.png",  True,  False),
        "Shellac78": (0.113, 0.042, 0.0032, (0.034, 0.025, 0.019), 0.36, 0.00, 0.35, "s78.png",  False, False),
        "Worn":      (0.119, 0.041, 0.0020, (0.024, 0.022, 0.021), 0.34, 0.00, 0.65, "worn.png", False, False),
        "Dubplate":  (0.119, 0.041, 0.0024, (0.52,  0.54,  0.58),  0.19, 0.96, 0.00, "dub.png",  False, False),
        "HalfSpeed": (0.119, 0.041, 0.0028, (0.011, 0.011, 0.014), 0.17, 0.00, 0.00, "hs.png",   False, True),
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
    bpy.ops.mesh.primitive_cylinder_add(vertices=128, radius=rad, depth=thick,
                                        location=(PLATTER_CX, PLATTER_CY, MAT_TOP_Z + thick * 0.5))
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
                                            location=(PLATTER_CX, PLATTER_CY, MAT_TOP_Z + thick + 0.0002))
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
        bpy.ops.mesh.primitive_cylinder_add(vertices=48, radius=0.017, depth=0.0030,
                                            location=(PLATTER_CX, PLATTER_CY, MAT_TOP_Z + thick + 0.0014))
        sp = bpy.context.active_object
        sp.name = "Spider45"
        sp.data.materials.append(sh["spider_yellow"])
        sc.link_obj(sp, col)
        objs.append(sp)
    if has_puck:
        prof = [(0.025, 0.0), (0.025, 0.009), (0.022, 0.016), (0.014, 0.018), (0.004, 0.018)]
        objs.append(sc.add_turned_lathe("HalfSpeedPuck", prof, segments=64,
                                        location=(PLATTER_CX, PLATTER_CY, MAT_TOP_Z + thick),
                                        mat=sh["brass"], col=col, cap_top=True))
    return objs


def setup_studio(scene, exp: float, transparent: bool, samples: int):
    sc.setup_cycles_optix(scene, width=FULL_W, height=FULL_H, samples=samples, transparent=transparent, exposure=exp)
    sc.disable_caustics(scene, 3.0)
    sc.set_world_studio_gradient(scene, (0.055, 0.06, 0.075, 1.0), (0.29, 0.31, 0.37, 1.0), strength=1.08)
    rig = sc.setup_studio_rig(target=CAM_TARGET, scale=0.86, key_mult=1.35)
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

    speed_world = [(-0.120, -0.118, TOP_Z + 0.007), (-0.106, -0.118, TOP_Z + 0.007), (-0.092, -0.118, TOP_Z + 0.007)]
    strobe_world = (-0.131, -0.060, TOP_Z + 0.008)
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
        exp = 0.18 if theme in ("darkMetal", "charcoal") else (-0.06 if theme == "whiteMonster" else (-0.04 if theme == "ivory" else 0.10))
        rig, cam = setup_studio(scene, exp, True, 88)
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
        scene, plinth_col, arm_col, disc_col = build_turntable(theme)
        sc.set_collection_holdout(plinth_col, True)
        exp = 0.18 if theme in ("darkMetal", "charcoal") else (-0.06 if theme == "whiteMonster" else (-0.04 if theme == "ivory" else 0.10))
        rig, _ = setup_studio(scene, exp, True, 76)
        rig["ground"].hide_render = True
        sc.render_to(scene, TMP_DIR / f"arm_raw_{i}_{theme}.png")
        print(f"  [vinyl] arm_raw_{i}_{theme}.png")


if __name__ == "__main__":
    mode = sys.argv[sys.argv.index("--") + 1] if "--" in sys.argv else "preview"
    if mode in ("full", "--batch", "batch"):
        run_full()
    else:
        run_preview()
