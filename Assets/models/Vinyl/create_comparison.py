"""Create a contact sheet from the rendered turntable variations."""
from pathlib import Path
from PIL import Image, ImageDraw

root = Path(__file__).resolve().parent / "Variations"
files = sorted(p for p in root.glob("*.png") if p.name != "comparison.png")
if not files:
    raise SystemExit("No variation previews found")
sheet = Image.new("RGB", (1200, ((len(files)+1)//2)*460), (26,29,34))
draw = ImageDraw.Draw(sheet)
for i, path in enumerate(files):
    with Image.open(path) as source:
        image = source.convert("RGB")
        image.thumbnail((590,425))
    x, y = (i%2)*600, (i//2)*460
    sheet.paste(image, (x,y))
    draw.text((x+8,y+426), path.stem, fill="white")
sheet.save(root / "comparison.png")
