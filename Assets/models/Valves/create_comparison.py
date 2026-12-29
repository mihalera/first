from pathlib import Path
from PIL import Image, ImageDraw, ImageFont
import json
root=Path(__file__).resolve().parent/"Variations"
data=json.loads((root/"parameters.json").read_text(encoding="utf-8"))
font=ImageFont.truetype("segoeui.ttf",17)
small=ImageFont.truetype("segoeui.ttf",13)
out=Image.new("RGB",(1400,((len(data)+3)//4)*365),(20,24,30))
draw=ImageDraw.Draw(out)
for i,(name,p) in enumerate(data.items()):
 x,y=(i%4)*350,(i//4)*365
 with Image.open(root/(name+".png")) as src:
  im=src.convert("RGB"); im.thumbnail((340,290))
 out.paste(im,(x+(350-im.width)//2,y))
 draw.text((x+10,y+290),name.replace("_"," "),font=font,fill="white")
 draw.text((x+10,y+315),f'{p["family"]} | Drive {p["drive"]:.0%} | Bias {p["bias"]:.0%}',font=small,fill="#b7d6e7")
 draw.text((x+10,y+333),f'Tone {p["tone"]:.0%}',font=small,fill="#b7d6e7")
out.save(root/"comparison.png")
print("Created sheet for",len(data),"tubes")
