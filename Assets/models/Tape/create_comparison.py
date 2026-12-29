from pathlib import Path
from PIL import Image, ImageDraw, ImageFont
import json
root=Path(__file__).resolve().parent/"Variations"
data=json.loads((root/"parameters.json").read_text(encoding="utf-8"))
font=ImageFont.truetype("segoeui.ttf",17)
small=ImageFont.truetype("segoeui.ttf",13)
speeds=["7.5 ips","15 ips","30 ips","Off"]
tracks=["2","2+3","3","Off"]
out=Image.new("RGB",(1500,((len(data)+2)//3)*450),(20,24,30))
draw=ImageDraw.Draw(out)
for i,(name,p) in enumerate(data.items()):
    x,y=(i%3)*500,(i//3)*450
    with Image.open(root/(name+".png")) as src:
        im=src.convert("RGB"); im.thumbnail((490,350))
    out.paste(im,(x+(500-im.width)//2,y))
    draw.text((x+12,y+350),name.replace("_"," "),font=font,fill="white")
    lines=[f'{speeds[p["speed"]]} | Tracks {tracks[p["tracks"]]} | Mix {p["mix"]:.0f}%',
           f'Drive {p["drive"]:.0%}  Bias {p["bias"]:.0%}  Flux {p["flux"]:.0%}',
           f'Wow {p["wow"]:.0%}  Flutter {p["flutter"]:.0%}  Wear {p["wear"]:.0%}  Mech {p["mechanics"]:.0%}',
           f'Brightness {p["tone"]:.0%}  Tone {p["character"]:.0%}  OS {["Off","2x","4x","8x"][p["oversampling"]]}']
    for j,line in enumerate(lines):
        draw.text((x+12,y+374+17*j),line,font=small,fill="#b7d6e7")
out.save(root/"comparison.png")
print("Comparison created for",len(data),"studies")
