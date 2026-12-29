"""Create visual studies of MiBoX tape parameters from tape.blend.
Run with Blender -b -t 8 --python-exit-code 1 -P create_tape_variations.py.
Add -- --no-render to write only the scenes.
"""
import bpy
import json
import math
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent
OUT = ROOT / "Variations"
OUT.mkdir(exist_ok=True)
STOCKS = ["J37","Ampex 456","Studer A800","Chrome","Type 111","GP9",
          "Quantegy 499","RTM SM911","SM 468","888","815","811","Off"]
SPEEDS = ["7.5 ips","15 ips","30 ips","Off"]
TRACKS = ["2","2+3","3","Off"]

def settings(**changes):
    p = dict(tape_type=0, speed=1, drive=0.0, bias=0.42, tone=0.5,
             wow=0.0, flutter=0.0, flux=0.5, wear=0.0, mechanics=0.0,
             character=0.5, tracks=0, mix=100.0, oversampling=0)
    p.update(changes)
    return p

studies = [(f"{i+1:02d}_Stock_{s.replace(' ','_')}",settings(tape_type=i))
           for i,s in enumerate(STOCKS)]
studies += [
    ("14_Slow_Transport",settings(speed=0,wow=0.40,flutter=0.12,character=0.15)),
    ("15_Fast_Transport",settings(speed=2,drive=0.35,character=0.9,tone=0.7)),
    ("16_Hot_Recording",settings(drive=0.85,bias=0.62,flux=0.8)),
    ("17_Bias_Shift",settings(drive=0.45,bias=0.15,tone=0.65)),
    ("18_Worn_Heads",settings(wear=0.9,flux=0.55,tone=0.35)),
    ("19_Unstable_Mechanics",settings(mechanics=0.95,wow=0.8,flutter=0.65)),
    ("20_Three_Track",settings(tracks=2,drive=0.3)),
    ("21_Parallel_Saturation",settings(drive=0.7,mix=35.0,oversampling=2)),
]

def shader(m):
    return next(n for n in m.node_tree.nodes if n.type == "BSDF_PRINCIPLED")

def color(name, rgb):
    m=bpy.data.materials[name]
    m.diffuse_color=(*rgb,1)
    shader(m).inputs["Base Color"].default_value=(*rgb,1)
    return m

def label(body,loc,size,mat):
    c=bpy.data.curves.new("Parameter legend","FONT")
    c.body=body; c.size=size; c.align_x="CENTER"
    o=bpy.data.objects.new("Parameter legend",c)
    bpy.context.collection.objects.link(o); o.location=loc; c.materials.append(mat)

manifest={}
for name,p in studies:
    bpy.ops.wm.open_mainfile(filepath=str(ROOT/"tape.blend"))
    scene=bpy.context.scene
    scene["mibox_tape_parameters"]=json.dumps(p,sort_keys=True)
    scene["visualization_note"]="Art-directed control study; does not render audio DSP."
    manifest[name]=p
    # Restrained oxide and reel finishes distinguish the stocks visually.
    palette=[(0.12,0.038,0.014),(0.15,0.045,0.015),(0.10,0.031,0.012),
             (0.08,0.045,0.022),(0.10,0.032,0.010),(0.16,0.050,0.018)]
    color("Magnetic oxide",palette[p["tape_type"]%len(palette)])
    panel=color("Deck enamel",(0.035,0.042,0.050))
    if p["wear"] > 0:
        color("Deck enamel",(0.055,0.046,0.038))
    if p["tape_type"] == 12:
        color("Magnetic oxide",(0.055,0.055,0.055))
    # Drive and flux are audio controls, shown as positions of the deck knobs.
    knobs=sorted((o for o in scene.objects if o.name.startswith("Knurled control")),
                 key=lambda o:o.location.x)
    for knob,value in zip(knobs,(p["drive"],p["bias"],p["flux"])):
        knob.rotation_euler.z=(value-0.5)*math.radians(270)
    for x,title in zip((0.09,0.15,0.20),("DRIVE","BIAS","FLUX")):
        label(title,(x,-0.163,0.0682),0.0034,bpy.data.materials["Ivory legends"])
    label(STOCKS[p["tape_type"]],(-0.115,0.075,0.101),0.006,
          bpy.data.materials["Ivory legends"])
    label(f'{SPEEDS[p["speed"]]} / {TRACKS[p["tracks"]]} TRK',
          (0,-0.200,0.0683),0.004,bpy.data.materials["Ivory legends"])
    scene.render.resolution_x=960; scene.render.resolution_y=760
    scene.cycles.samples=24
    scene.render.filepath=str(OUT/(name+".png"))
    bpy.context.preferences.filepaths.save_version=0
    bpy.ops.wm.save_as_mainfile(filepath=str(OUT/(name+".blend")))
    if "--no-render" not in sys.argv:
        bpy.ops.render.render(write_still=True)
(OUT/"parameters.json").write_text(json.dumps(manifest,indent=2),encoding="utf-8")
