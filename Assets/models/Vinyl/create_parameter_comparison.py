"""Build a labeled contact sheet from the parameter-study renders."""
from pathlib import Path
import json
from PIL import Image, ImageDraw, ImageFont

root = Path(__file__).resolve().parent / "ParameterVariations"
data = json.loads((root / "parameters.json").read_text(encoding="utf-8"))
font = ImageFont.truetype("segoeui.ttf", 18)
small = ImageFont.truetype("segoeui.ttf", 14)
types = ["Standard LP", "Single", "Shellac 78", "Worn Classic", "Dubplate", "Half-Speed Master", "Off"]
speeds = ["33 RPM", "45 RPM", "78 RPM", "Off"]
generations = ["Lacquer", "Direct", "Printed", "Off"]
drives = ["Belt", "Direct", "Idler", "Off"]
cartridges = ["MM", "MC", "DJ", "Off"]
out = Image.new("RGB", (1500, ((len(data)+2)//3)*455), (20,24,30))
draw = ImageDraw.Draw(out)
for i, (name, p) in enumerate(data.items()):
    x, y = (i%3)*500, (i//3)*455
    with Image.open(root/(name+".png")) as source:
        im = source.convert("RGB")
        im.thumbnail((490,340))
    out.paste(im, (x+(500-im.width)//2,y))
    draw.text((x+12,y+340), name.replace("_"," "), font=font, fill="white")
    lines = [
        f'{types[p["vinyl_type"]]} | {speeds[p["vinyl_speed"]]} | {generations[p["vinyl_generation"]]}',
        f'{drives[p["vinyl_turntable"]]} | {cartridges[p["vinyl_cartridge"]]} | Vinyl {p["vinyl"]:.0%}',
        f'Crackle {p["vinyl_crackle"]:.0%}  Rumble {p["vinyl_rumble"]:.0%}',
        "  ".join(f'{k[:3].title()} {p["vinyl_"+k]:.0%}' for k in
                   ["dust","scratch","warp","electrical","clicks"] if p["vinyl_"+k]),
    ]
    for j, line in enumerate(lines):
        draw.text((x+12,y+367+j*18), line, font=small, fill="#b7d6e7")
out.save(root/"comparison.png")
