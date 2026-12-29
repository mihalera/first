"""Generate 100% original CC0-1.0 high-resolution silkscreens, VU meter dials,
LCD screen, pitch fader scale, control button markings, and vintage tube labels
for MiBoX's original Blender 5.3.1 hardware masters.

Outputs into Assets/models/Cycles3D/_cc0_tex/ (later packed into .blend masters).
"""
from __future__ import annotations

import math
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

SCRIPT_DIR = Path(__file__).resolve().parent
OUT_DIR = SCRIPT_DIR / "_cc0_tex"


def font(size: int, bold: bool = False):
    candidates = (
        ["C:/Windows/Fonts/segoeuib.ttf", "C:/Windows/Fonts/arialbd.ttf"]
        if bold
        else ["C:/Windows/Fonts/segoeui.ttf", "C:/Windows/Fonts/arial.ttf"]
    )
    for p in candidates:
        if Path(p).exists():
            return ImageFont.truetype(p, size)
    return ImageFont.load_default()


def mono(size: int, bold: bool = True):
    candidates = (
        ["C:/Windows/Fonts/consolab.ttf", "C:/Windows/Fonts/courbd.ttf"]
        if bold
        else ["C:/Windows/Fonts/consola.ttf", "C:/Windows/Fonts/cour.ttf"]
    )
    for p in candidates:
        if Path(p).exists():
            return ImageFont.truetype(p, size)
    return ImageFont.load_default()


def make_tape_vu_dial() -> None:
    w, h = 512, 320
    im = Image.new("RGBA", (w, h), (222, 204, 166, 255))
    d = ImageDraw.Draw(im)

    # Subtle warm parchment gradient + edge vignette
    for y in range(h):
        t = y / max(1, h - 1)
        shade = int(228 - 28 * (t ** 1.6))
        d.line((0, y, w, y), fill=(shade, int(shade * 0.91), int(shade * 0.72), 255))
    d.rectangle((0, 0, w - 1, h - 1), outline=(92, 74, 48, 255), width=8)
    d.rectangle((10, 10, w - 11, h - 11), outline=(148, 126, 92, 255), width=2)

    cx, cy = w // 2, int(h * 1.12)
    r_arc = int(h * 0.84)
    # Black main scale arc (-52 deg to +18 deg) & red overload arc (+18 to +52 deg)
    bbox = (cx - r_arc, cy - r_arc, cx + r_arc, cy + r_arc)
    d.arc(bbox, start=230, end=290, fill=(28, 26, 24, 255), width=5)
    d.arc(bbox, start=290, end=316, fill=(186, 36, 30, 255), width=11)
    d.arc((cx - r_arc + 22, cy - r_arc + 22, cx + r_arc - 22, cy + r_arc - 22),
          start=232, end=314, fill=(64, 58, 48, 255), width=2)

    ticks = [
        (-44, "20", False), (-34, "10", False), (-24, "7", False),
        (-14, "5", False), (-4, "3", False), (8, "1", False),
        (20, "0", True), (32, "1", True), (44, "3", True),
    ]
    f_num = font(26, bold=True)
    for deg, lbl, is_red in ticks:
        rad = math.radians(deg - 90.0)
        x0 = cx + (r_arc - 4) * math.cos(rad)
        y0 = cy + (r_arc - 4) * math.sin(rad)
        x1 = cx + (r_arc + 22) * math.cos(rad)
        y1 = cy + (r_arc + 22) * math.sin(rad)
        col = (182, 32, 26, 255) if is_red else (26, 24, 22, 255)
        d.line((x0, y0, x1, y1), fill=col, width=4 if lbl in ("20", "0", "3") else 3)
        tx = cx + (r_arc + 48) * math.cos(rad)
        ty = cy + (r_arc + 48) * math.sin(rad)
        d.text((tx, ty), lbl, fill=col, font=f_num, anchor="mm")

    # Fine intermediate ticks
    for deg in range(-44, 45, 4):
        rad = math.radians(deg - 90.0)
        x0 = cx + (r_arc - 2) * math.cos(rad)
        y0 = cy + (r_arc - 2) * math.sin(rad)
        x1 = cx + (r_arc + 10) * math.cos(rad)
        y1 = cy + (r_arc + 10) * math.sin(rad)
        col = (176, 36, 30, 255) if deg > 20 else (48, 42, 36, 255)
        d.line((x0, y0, x1, y1), fill=col, width=2)

    d.text((cx, int(h * 0.56)), "VU", fill=(32, 28, 22, 255), font=font(56, bold=True), anchor="mm")
    d.text((cx, int(h * 0.78)), "MIBOX  dB", fill=(92, 74, 52, 255), font=font(20, bold=True), anchor="mm")
    im.save(OUT_DIR / "tape_vu_dial.png")


def make_tape_lcd() -> None:
    w, h = 512, 192
    im = Image.new("RGBA", (w, h), (38, 86, 34, 255))
    d = ImageDraw.Draw(im)
    # Soft backlit center gradient + crisp recessed border
    for y in range(h):
        for_t = abs((y / h) - 0.5) * 2.0
        g = int(148 - 32 * for_t)
        r = int(68 - 16 * for_t)
        b = int(42 - 12 * for_t)
        d.line((0, y, w, y), fill=(r, g, b, 255))
    # Subtle dot-matrix grid
    for x in range(0, w, 6):
        d.line((x, 0, x, h), fill=(26, 62, 22, 42), width=1)
    for y in range(0, h, 6):
        d.line((0, y, w, y), fill=(26, 62, 22, 42), width=1)
    d.rectangle((0, 0, w - 1, h - 1), outline=(22, 36, 18, 255), width=10)
    d.text((28, 54), "MIBOX  15 IPS", fill=(18, 36, 14, 255), font=mono(38, bold=True), anchor="lm")
    d.text((28, 128), "01:24:08  2-TRK  NAB", fill=(20, 42, 16, 255), font=mono(30, bold=True), anchor="lm")
    im.save(OUT_DIR / "tape_lcd.png")


def make_tape_counter() -> None:
    """Classic red 7-segment LED tape index counter readout (`0142`)."""
    w, h = 512, 160
    im = Image.new("RGBA", (w, h), (16, 8, 8, 255))
    d = ImageDraw.Draw(im)
    d.rectangle((0, 0, w - 1, h - 1), outline=(42, 24, 24, 255), width=8)
    # Subtle ghosted dim background segments + glowing red `0142`
    f_seg = mono(108, bold=True)
    d.text((w // 2, h // 2 + 4), "8888", fill=(48, 12, 12, 255), font=f_seg, anchor="mm")
    d.text((w // 2, h // 2 + 4), "0142", fill=(255, 58, 34, 255), font=f_seg, anchor="mm")
    im.save(OUT_DIR / "tape_counter.png")


def make_amp_badge() -> None:
    """Engraved antique-brass transformer serial nameplate."""
    w, h = 512, 192
    im = Image.new("RGBA", (w, h), (186, 144, 62, 255))
    d = ImageDraw.Draw(im)
    for y in range(0, h, 2):
        dl = (y * 11) % 7 - 3
        d.line((0, y, w, y), fill=(max(0, min(255, 186 + dl)), max(0, min(255, 144 + dl)), max(0, min(255, 62 + dl)), 255))
    d.rectangle((12, 12, w - 13, h - 13), outline=(38, 28, 14, 255), width=6)
    d.rectangle((22, 22, w - 23, h - 23), outline=(72, 54, 26, 255), width=2)
    # Corner rivet dots
    for rx, ry in ((34, 34), (w - 34, 34), (34, h - 34), (w - 34, h - 34)):
        d.ellipse((rx - 8, ry - 8, rx + 8, ry + 8), fill=(52, 38, 18, 255))
    d.text((w // 2, 68), "MIBOX  AUDIO  OPT-18", fill=(28, 20, 10, 255), font=font(30, bold=True), anchor="mm")
    d.line((76, 102, w - 76, 102), fill=(38, 28, 14, 255), width=3)
    d.text((w // 2, 134), "CLASS-A  •  S/N 0428", fill=(42, 30, 14, 255), font=mono(26, bold=True), anchor="mm")
    im.save(OUT_DIR / "amp_badge.png")


def make_tape_badge() -> None:
    """Engraved brass headblock bridge nameplate for Tape MD-4."""
    w, h = 512, 192
    im = Image.new("RGBA", (w, h), (192, 152, 68, 255))
    d = ImageDraw.Draw(im)
    for y in range(0, h, 2):
        dl = (y * 11) % 7 - 3
        d.line((0, y, w, y), fill=(max(0, min(255, 192 + dl)), max(0, min(255, 152 + dl)), max(0, min(255, 68 + dl)), 255))
    d.rectangle((12, 12, w - 13, h - 13), outline=(38, 28, 14, 255), width=6)
    d.rectangle((22, 22, w - 23, h - 23), outline=(72, 54, 26, 255), width=2)
    for rx, ry in ((34, 34), (w - 34, 34), (34, h - 34), (w - 34, h - 34)):
        d.ellipse((rx - 8, ry - 8, rx + 8, ry + 8), fill=(52, 38, 18, 255))
    d.text((w // 2, 68), "MIBOX  STUDIO  MD-4", fill=(28, 20, 10, 255), font=font(30, bold=True), anchor="mm")
    d.line((76, 102, w - 76, 102), fill=(38, 28, 14, 255), width=3)
    d.text((w // 2, 134), "15 / 30 IPS  •  MASTER", fill=(42, 30, 14, 255), font=mono(24, bold=True), anchor="mm")
    im.save(OUT_DIR / "tape_badge.png")


def make_tape_front_panels() -> None:
    w, h = 2048, 768
    for variant, bg, ink, acc, sub in (
        ("tape_front_dark.png",  (28, 30, 35, 255),   (222, 226, 232, 255), (218, 86, 56, 255), (138, 144, 156, 255)),
        ("tape_front_light.png", (196, 192, 182, 255), (34, 34, 38, 255),   (174, 48, 34, 255), (84, 80, 72, 255)),
    ):
        im = Image.new("RGBA", (w, h), bg)
        d = ImageDraw.Draw(im)
        # Subtle brushed horizontal hairlines
        for y in range(0, h, 2):
            delta = (y * 17) % 7 - 3
            c = tuple(max(0, min(255, bg[k] + delta)) for k in range(3)) + (255,)
            d.line((0, y, w, y), fill=c, width=1)

        # Top legend strip divider & model badge
        d.line((52, 108, w - 52, 108), fill=sub, width=3)
        d.rectangle((w // 2 - 220, 30, w // 2 + 220, 82), outline=ink, width=3)
        d.text((w // 2, 56), "MIBOX  STUDIO  MD-4", fill=ink, font=font(30, bold=True), anchor="mm")
        d.text((130, 56), "LOCK  •  CAL", fill=sub, font=font(20, bold=True), anchor="lm")
        d.text((w - 130, 56), "4-CH  ANALOG", fill=sub, font=font(20, bold=True), anchor="rm")

        # Channel meter legends under the 4 VU windows (right 2/3 area)
        for i in range(4):
            cx = int(w * (0.43 + i * 0.145))
            d.text((cx, 378), f"CH {i + 1}  LEVEL", fill=ink, font=font(20, bold=True), anchor="mm")
            # Fine radial dial ticks around the 4 rotary gain knobs at bottom row
            ky = 584
            for t in range(-135, 136, 27):
                rad = math.radians(t - 90.0)
                x0 = cx + 82 * math.cos(rad)
                y0 = ky + 82 * math.sin(rad)
                x1 = cx + 100 * math.cos(rad)
                y1 = ky + 100 * math.sin(rad)
                d.line((x0, y0, x1, y1), fill=acc if t > 80 else ink, width=3 if t % 54 == 0 else 2)
            d.text((cx, 708), f"INPUT {i + 1}", fill=sub, font=font(20, bold=True), anchor="mm")

        # Transport legends on bottom-left cluster
        labels = ["REW", "FF", "PLAY", "STOP", "REC"]
        for i, lbl in enumerate(labels):
            bx = int(w * (0.088 + i * 0.056))
            d.text((bx, 682), lbl, fill=acc if lbl == "STOP" else ink, font=font(19, bold=True), anchor="mm")
        d.text((int(w * 0.20), 378), "TRANSPORT / TIMECODE", fill=sub, font=font(20, bold=True), anchor="mm")
        d.text((int(w * 0.20), 488), "MENU    SET    EXIT", fill=sub, font=font(18, bold=True), anchor="mm")
        im.save(OUT_DIR / variant)


def make_vinyl_textures() -> None:
    # 1. Pitch scale graphic (light ink for dark decks, dark ink for light decks)
    for fname, ink in (("vinyl_pitch_scale.png", (238, 240, 244, 255)),
                       ("vinyl_pitch_scale_dark.png", (32, 34, 40, 255))):
        w, h = 512, 1024
        im = Image.new("RGBA", (w, h), (0, 0, 0, 0))
        d = ImageDraw.Draw(im)
        f_lg = font(42, bold=True)
        f_sm = font(32, bold=True)
        cx = w // 2
        d.text((cx, 56), "PITCH", fill=ink, font=f_lg, anchor="mm")
        d.text((cx, 962), "QUARTZ LOCK", fill=ink, font=f_sm, anchor="mm")
        for i in range(-8, 9):
            y = int(150 + (i + 8) * 44.0)
            ln = 92 if i in (-8, 0, 8) else (64 if i % 2 == 0 else 40)
            wth = 8 if i == 0 else (5 if i % 2 == 0 else 3)
            d.line((cx - 72 - ln, y, cx - 72, y), fill=ink, width=wth)
            d.line((cx + 72, y, cx + 72 + ln, y), fill=ink, width=wth)
            if i in (-8, -4, 0, 4, 8):
                txt = f"{i:+d}" if i != 0 else "0"
                d.text((cx + 196, y), txt, fill=ink, font=f_sm, anchor="lm")
        im.save(OUT_DIR / fname)

    # 2. Start/Stop button cap
    im2 = Image.new("RGBA", (256, 256), (22, 24, 28, 255))
    d2 = ImageDraw.Draw(im2)
    d2.rectangle((10, 10, 246, 246), outline=(88, 92, 100, 255), width=4)
    d2.text((128, 128), "START\nSTOP", fill=(236, 238, 242, 255), font=font(44, bold=True), anchor="mm", align="center")
    im2.save(OUT_DIR / "vinyl_start_btn.png")

    # 3. 33 / 45 / 78 speed strip
    im3 = Image.new("RGBA", (512, 128), (22, 24, 28, 255))
    d3 = ImageDraw.Draw(im3)
    d3.line((20, 64, 492, 64), fill=(96, 100, 110, 255), width=3)
    for x, lbl in ((96, "33"), (256, "45"), (416, "78")):
        d3.rectangle((x - 62, 16, x + 62, 112), outline=(140, 144, 154, 255), width=3)
        d3.text((x, 64), lbl, fill=(242, 244, 248, 255), font=font(46, bold=True), anchor="mm")
    im3.save(OUT_DIR / "vinyl_speed_lbl.png")

    # 4. Power rotary top cap
    im4 = Image.new("RGBA", (256, 256), (22, 24, 28, 255))
    d4 = ImageDraw.Draw(im4)
    d4.ellipse((16, 16, 240, 240), outline=(218, 222, 228, 255), width=4)
    for deg in range(0, 360, 45):
        r = math.radians(deg)
        d4.line((128 + 86 * math.cos(r), 128 + 86 * math.sin(r), 128 + 108 * math.cos(r), 128 + 108 * math.sin(r)),
                fill=(235, 238, 242, 255), width=4)
    d4.text((128, 128), "OFF·ON", fill=(235, 238, 242, 255), font=font(30, bold=True), anchor="mm")
    im4.save(OUT_DIR / "vinyl_power_dial.png")


def make_valve_textures() -> None:
    # 1. Warm amber round analog VU meter dial
    sz = 512
    im = Image.new("RGBA", (sz, sz), (242, 194, 132, 255))
    d = ImageDraw.Draw(im)
    c = sz // 2
    # Radial amber glow gradient
    for r in range(c, 0, -2):
        t = r / c
        rr = int(252 - 58 * (t ** 1.8))
        gg = int(214 - 84 * (t ** 1.8))
        bb = int(162 - 96 * (t ** 1.8))
        d.ellipse((c - r, c - r, c + r, c + r), fill=(rr, gg, bb, 255))

    cy = int(sz * 0.86)
    ra = int(sz * 0.54)
    d.arc((c - ra, cy - ra, c + ra, cy + ra), start=224, end=288, fill=(28, 22, 18, 255), width=7)
    d.arc((c - ra, cy - ra, c + ra, cy + ra), start=288, end=316, fill=(182, 28, 24, 255), width=13)
    for deg, lbl, is_red in ((-42, "-20", False), (-28, "-10", False), (-14, "-5", False), (0, "0", True), (18, "+3", True)):
        rad = math.radians(deg - 90.0)
        d.line((c + (ra - 6) * math.cos(rad), cy + (ra - 6) * math.sin(rad),
                c + (ra + 26) * math.cos(rad), cy + (ra + 26) * math.sin(rad)),
               fill=(182, 28, 24, 255) if is_red else (24, 20, 16, 255), width=5)
        d.text((c + (ra + 58) * math.cos(rad), cy + (ra + 58) * math.sin(rad)),
               lbl, fill=(182, 28, 24, 255) if is_red else (24, 20, 16, 255), font=font(28, bold=True), anchor="mm")
    d.text((c, int(sz * 0.62)), "VU", fill=(38, 28, 18, 255), font=font(60, bold=True), anchor="mm")
    im.save(OUT_DIR / "amp_vu_dial.png")

    # 2. Front faceplate engraved legends
    for variant, bg, ink, acc in (
        ("amp_front_dark.png",  (148, 152, 160, 255), (26, 28, 34, 255), (156, 114, 44, 255)),
        ("amp_front_light.png", (218, 214, 206, 255), (34, 30, 24, 255), (144, 102, 38, 255)),
    ):
        w, h = 2048, 384
        im = Image.new("RGBA", (w, h), bg)
        d = ImageDraw.Draw(im)
        for y in range(0, h, 2):
            dl = (y * 13) % 7 - 3
            d.line((0, y, w, y), fill=tuple(max(0, min(255, bg[k] + dl)) for k in range(3)) + (255,), width=1)
        d.text((int(w * 0.08), 72), "POWER", fill=ink, font=font(38, bold=True), anchor="mm")
        d.text((int(w * 0.16), 72), "ON", fill=ink, font=font(34, bold=True), anchor="mm")
        d.text((int(w * 0.16), 312), "OFF", fill=ink, font=font(34, bold=True), anchor="mm")
        d.text((int(w * 0.30), 192), "MIBOX\nCLASS-A", fill=acc, font=font(34, bold=True), anchor="mm", align="center")
        d.text((int(w * 0.61), 62), "VOLUME LEFT", fill=ink, font=font(32, bold=True), anchor="mm")
        d.text((int(w * 0.87), 62), "VOLUME RIGHT", fill=ink, font=font(32, bold=True), anchor="mm")
        im.save(OUT_DIR / variant)

    # 3. Vintage tube silkscreen label bands
    specs = [
        ("tube_band_300b.png",  (18, 16, 14, 255),  (228, 186, 84, 255),  "MIBOX AUDIO", "300B  TRIODE"),
        ("tube_band_6l6.png",   (86, 42, 22, 255),  (238, 222, 182, 255), "MIBOX POWER", "6L6-GC"),
        ("tube_band_6sn7.png",  (78, 38, 20, 255),  (242, 232, 212, 255), "MIBOX GT",    "6SN7-GTA"),
        ("tube_band_12ax7.png", (0, 0, 0, 0),       (218, 46, 36, 255),   "MIBOX",       "12AX7 / ECC83"),
        ("tube_band_2a3.png",   (72, 34, 18, 255),  (224, 188, 96, 255),  "MIBOX",       "2A3  DIRECT"),
    ]
    for fn, bg, fg, top, bot in specs:
        w, h = 1024, 256
        im = Image.new("RGBA", (w, h), bg)
        d = ImageDraw.Draw(im)
        for ox in (256, 768):
            d.text((ox, 88), top, fill=fg, font=font(36, bold=True), anchor="mm")
            d.line((ox - 130, 128, ox + 130, 128), fill=fg, width=4)
            d.text((ox, 174), bot, fill=fg, font=font(46, bold=True), anchor="mm")
        im.save(OUT_DIR / fn)


def make_extra_hardware_textures() -> None:
    """Original CC0-1.0 silkscreens & brass badges for Preamp, DI Box,
    Transformer, Transistor, and Amp & Cab."""
    # 1. Preamp 1073-style faceplate (dark & light)
    for fn, bg, ink, acc in (
        ("preamp_face_dark.png",  (44, 54, 64, 255),    (232, 236, 240, 255), (212, 62, 52, 255)),
        ("preamp_face_light.png", (212, 208, 198, 255), (32, 34, 38, 255),    (176, 48, 40, 255)),
    ):
        w, h = 1024, 384
        im = Image.new("RGBA", (w, h), bg)
        d = ImageDraw.Draw(im)
        for y in range(0, h, 2):
            dl = (y * 13) % 7 - 3
            d.line((0, y, w, y), fill=tuple(max(0, min(255, bg[k] + dl)) for k in range(3)) + (255,), width=1)
        d.rectangle((26, 26, w - 26, h - 26), outline=ink, width=3)
        d.text((w // 2, 64), "MIBOX  1073  CLASS-A  PREAMP", fill=ink, font=font(30, bold=True), anchor="mm")
        # Stepped gain ticks around left knob (x=290, y=224)
        gx, gy = 290, 224
        for i in range(11):
            deg = -135 + i * 27
            rad = math.radians(deg - 90.0)
            x0, y0 = gx + 76 * math.cos(rad), gy + 76 * math.sin(rad)
            x1, y1 = gx + 96 * math.cos(rad), gy + 96 * math.sin(rad)
            d.line((x0, y0, x1, y1), fill=acc if i >= 8 else ink, width=4 if i % 2 == 0 else 2)
        d.text((gx, 340), "GAIN dB", fill=ink, font=font(22, bold=True), anchor="mm")
        # Toggle legends center-right
        for sx, lbl in ((510, "48V"), (590, "Ø"), (670, "PAD")):
            d.text((sx, 146), lbl, fill=ink, font=font(24, bold=True), anchor="mm")
        d.text((590, 340), "MIC / LINE", fill=ink, font=font(20, bold=True), anchor="mm")
        d.text((835, 340), "VU OUTPUT", fill=ink, font=font(20, bold=True), anchor="mm")
        im.save(OUT_DIR / fn)

    # 2. DI Box angled top silkscreen (dark & light)
    for fn, bg, ink, acc in (
        ("dibox_top_dark.png",  (30, 34, 42, 255),    (234, 238, 244, 255), (218, 162, 58, 255)),
        ("dibox_top_light.png", (214, 212, 206, 255), (28, 30, 36, 255),    (168, 114, 34, 255)),
    ):
        w, h = 1024, 768
        im = Image.new("RGBA", (w, h), bg)
        d = ImageDraw.Draw(im)
        for y in range(0, h, 3):
            dl = (y * 11) % 5 - 2
            d.line((0, y, w, y), fill=tuple(max(0, min(255, bg[k] + dl)) for k in range(3)) + (255,), width=1)
        d.rectangle((36, 36, w - 36, h - 36), outline=acc, width=5)
        d.text((w // 2, 130), "MIBOX  RN-DI", fill=ink, font=font(72, bold=True), anchor="mm")
        d.text((w // 2, 210), "ACTIVE TRANSFORMER DIRECT BOX", fill=acc, font=font(28, bold=True), anchor="mm")
        d.line((120, 260, w - 120, 260), fill=ink, width=3)
        d.text((240, 620), "IN  1/4\"", fill=ink, font=font(34, bold=True), anchor="mm")
        d.text((512, 620), "THRU", fill=ink, font=font(34, bold=True), anchor="mm")
        d.text((790, 620), "PAD -15dB", fill=acc, font=font(30, bold=True), anchor="mm")
        d.text((280, 350), "48V PHANTOM", fill=ink, font=font(26, bold=True), anchor="mm")
        d.text((740, 350), "GND LIFT", fill=ink, font=font(26, bold=True), anchor="mm")
        d.text((w // 2, 490), "XLR  BALANCED  OUT  →", fill=ink, font=font(26, bold=True), anchor="mm")
        im.save(OUT_DIR / fn)

    # 3. Transformer brass nameplate
    w, h = 512, 192
    im = Image.new("RGBA", (w, h), (186, 146, 62, 255))
    d = ImageDraw.Draw(im)
    for y in range(0, h, 2):
        dl = (y * 17) % 7 - 3
        d.line((0, y, w, y), fill=(max(0, min(255, 186 + dl)), max(0, min(255, 146 + dl)), max(0, min(255, 62 + dl)), 255))
    d.rectangle((12, 12, w - 13, h - 13), outline=(36, 26, 12, 255), width=6)
    for rx, ry in ((34, 34), (w - 34, 34), (34, h - 34), (w - 34, h - 34)):
        d.ellipse((rx - 8, ry - 8, rx + 8, ry + 8), fill=(50, 36, 16, 255))
    d.text((w // 2, 68), "MIBOX  IRON  CORE", fill=(28, 18, 8, 255), font=font(32, bold=True), anchor="mm")
    d.line((72, 102, w - 72, 102), fill=(36, 26, 12, 255), width=3)
    d.text((w // 2, 136), "PERMALLOY  /  STEEL", fill=(42, 28, 12, 255), font=mono(24, bold=True), anchor="mm")
    im.save(OUT_DIR / "xfmr_badge.png")

    # 4. Transistor Class-A discrete faceplate (dark & light)
    for fn, bg, ink, acc in (
        ("transistor_face_dark.png",  (34, 36, 42, 255),    (228, 232, 238, 255), (235, 138, 52, 255)),
        ("transistor_face_light.png", (206, 206, 202, 255), (30, 32, 36, 255),    (184, 92, 26, 255)),
    ):
        w, h = 1024, 320
        im = Image.new("RGBA", (w, h), bg)
        d = ImageDraw.Draw(im)
        for y in range(0, h, 2):
            dl = (y * 9) % 5 - 2
            d.line((0, y, w, y), fill=tuple(max(0, min(255, bg[k] + dl)) for k in range(3)) + (255,), width=1)
        d.rectangle((22, 22, w - 22, h - 22), outline=ink, width=3)
        d.text((w // 2, 58), "MIBOX  CLASS-A  DISCRETE  STAGE", fill=ink, font=font(28, bold=True), anchor="mm")
        for kx, lbl in ((290, "DRIVE"), (512, "BIAS"), (734, "TONE")):
            for i in range(9):
                rad = math.radians(-120 + i * 30 - 90.0)
                d.line((kx + 56 * math.cos(rad), 178 + 56 * math.sin(rad),
                        kx + 72 * math.cos(rad), 178 + 72 * math.sin(rad)),
                       fill=acc if i >= 6 else ink, width=3)
            d.text((kx, 274), lbl, fill=ink, font=font(22, bold=True), anchor="mm")
        d.text((130, 274), "Ge / Si", fill=acc, font=font(22, bold=True), anchor="mm")
        d.text((896, 274), "POWER", fill=ink, font=font(22, bold=True), anchor="mm")
        im.save(OUT_DIR / fn)

    # 5. Amp & Cab Custom 50W brass/gold head faceplate
    w, h = 1024, 224
    im = Image.new("RGBA", (w, h), (194, 158, 86, 255))
    d = ImageDraw.Draw(im)
    for y in range(0, h, 2):
        dl = (y * 13) % 7 - 3
        d.line((0, y, w, y), fill=(max(0, min(255, 194 + dl)), max(0, min(255, 158 + dl)), max(0, min(255, 86 + dl)), 255))
    d.rectangle((14, 14, w - 14, h - 14), outline=(36, 26, 12, 255), width=5)
    d.text((146, 56), "CUSTOM 50W", fill=(28, 18, 8, 255), font=font(28, bold=True), anchor="mm")
    for kx, lbl in ((300, "GAIN"), (404, "BASS"), (508, "MID"), (612, "TREBLE"), (716, "PRES"), (820, "MASTER")):
        for i in range(9):
            rad = math.radians(-120 + i * 30 - 90.0)
            d.line((kx + 32 * math.cos(rad), 124 + 32 * math.sin(rad),
                    kx + 42 * math.cos(rad), 124 + 42 * math.sin(rad)),
                   fill=(28, 18, 8, 255), width=2)
        d.text((kx, 184), lbl, fill=(28, 18, 8, 255), font=font(18, bold=True), anchor="mm")
    d.text((926, 184), "PWR / STBY", fill=(28, 18, 8, 255), font=font(16, bold=True), anchor="mm")
    im.save(OUT_DIR / "ampcab_face.png")


def main() -> None:
    OUT_DIR.mkdir(parents=True, exist_ok=True)
    make_tape_vu_dial()
    make_tape_lcd()
    make_tape_counter()
    make_tape_badge()
    make_tape_front_panels()
    make_vinyl_textures()
    make_valve_textures()
    make_amp_badge()
    make_extra_hardware_textures()
    files = sorted(OUT_DIR.glob("*.png"))
    print(f"Generated {len(files)} original CC0-1.0 textures in {OUT_DIR}")


if __name__ == "__main__":
    main()
