"""Render visual studies of the vinyl controls from Source/ParameterTable.cpp.

Run in Blender with -b -t 8 --python-exit-code 1 -P this_file.
Use -- --no-render to save only the scenes. Requires turntable.blend beside this file.
Values are plain parameter values in the 0..1 range, not host-normalized knob positions.
"""
import bpy
import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent
OUT = ROOT / "ParameterVariations"
OUT.mkdir(exist_ok=True)

TYPES = ["Standard LP", "Single", "Shellac 78", "Worn Classic",
         "Dubplate", "Half-Speed Master", "Off"]
SPEEDS = ["33 RPM", "45 RPM", "78 RPM", "Off"]
GENERATIONS = ["Lacquer", "Direct", "Printed", "Off"]
TURNTABLES = ["Belt", "Direct", "Idler", "Off"]
CARTRIDGES = ["MM", "MC", "DJ", "Off"]
FAULTS = ["dust", "scratch", "warp", "electrical", "clicks"]

def settings(**overrides):
    p = dict(vinyl=0.7, vinyl_crackle=0.5, vinyl_rumble=0.35,
             vinyl_type=0, vinyl_speed=0, vinyl_generation=0,
             vinyl_turntable=0, vinyl_cartridge=0)
    p.update({"vinyl_"+key: 0.0 for key in FAULTS})
    p.update(overrides)
    return p

STUDIES = [
    ("01_Standard_LP", settings()),
    ("02_Single_45", settings(vinyl_type=1, vinyl_speed=1, vinyl_generation=1,
                              vinyl_turntable=1, vinyl_cartridge=1)),
    ("03_Shellac_78", settings(vinyl_type=2, vinyl_speed=2, vinyl_generation=2,
                               vinyl_turntable=2, vinyl_cartridge=2, vinyl_crackle=0.8)),
    ("04_Worn_Classic", settings(vinyl_type=3, vinyl_generation=2, vinyl_dust=0.5,
                                 vinyl_scratch=0.45, vinyl_clicks=0.4)),
    ("05_Dubplate", settings(vinyl_type=4, vinyl_turntable=1, vinyl_cartridge=2,
                              vinyl_crackle=0.2, vinyl_rumble=0.4)),
    ("06_Half_Speed_Master", settings(vinyl_type=5, vinyl_generation=1,
                                       vinyl_turntable=1, vinyl_cartridge=1,
                                       vinyl_crackle=0.1, vinyl_rumble=0.1)),
    ("07_Dust", settings(vinyl_dust=0.95, vinyl_crackle=0.15)),
    ("08_Scratch", settings(vinyl_scratch=0.95, vinyl_clicks=0.15)),
    ("09_Warp", settings(vinyl_warp=0.95, vinyl_turntable=2)),
    ("10_Electrical", settings(vinyl_electrical=0.95, vinyl_cartridge=1)),
    ("11_Clicks", settings(vinyl_clicks=0.95, vinyl_crackle=0.2)),
    ("12_Off", settings(vinyl=0.0, vinyl_type=6, vinyl_speed=3,
                        vinyl_generation=3, vinyl_turntable=3, vinyl_cartridge=3)),
]

def shader(mat):
    return next(n for n in mat.node_tree.nodes if n.type == "BSDF_PRINCIPLED")

def text_object(body, location, size, material):
    curve = bpy.data.curves.new("Study annotation", "FONT")
    curve.body, curve.size, curve.align_x = body, size, "CENTER"
    obj = bpy.data.objects.new("Study annotation", curve)
    bpy.context.collection.objects.link(obj)
    obj.location = location
    curve.materials.append(material)
    return obj

def add_surface_study(p):
    """Illustrative marks for faults. Audio parameters do not change geometry."""
    import math
    cx, cy = -0.042, 0.008
    mat = bpy.data.materials.new("Study marks")
    mat.diffuse_color = (0.19,0.16,0.12,1)
    mat.use_nodes = True
    shader(mat).inputs["Base Color"].default_value = (0.19,0.16,0.12,1)
    shader(mat).inputs["Roughness"].default_value = 0.7
    verts, faces = [], []
    def mark(x, y, sx, sy, angle):
        k = len(verts)
        c, s = math.cos(angle), math.sin(angle)
        for u, v in ((-sx,-sy),(sx,-sy),(sx,sy),(-sx,sy)):
            verts.append((cx+x+c*u-s*v, cy+y+s*u+c*v, 0.09355))
        faces.append((k,k+1,k+2,k+3))
    seed = __import__("random").Random(27)
    for i in range(int(650*p["vinyl_dust"] + 100*p["vinyl_clicks"])):
        r = seed.uniform(0.052,0.149)
        a = seed.uniform(0,2*math.pi)
        size = seed.uniform(0.00006,0.00022)
        mark(r*math.cos(a),r*math.sin(a),size,size*0.55,a)
    for i in range(int(p["vinyl_scratch"]*7)):
        a = 0.8 + i*0.10
        r = 0.102
        mark(r*math.cos(a),r*math.sin(a),0.027,0.00009,a)
    if verts:
        mesh = bpy.data.meshes.new("Illustrative surface marks")
        mesh.from_pydata(verts,[],faces)
        mesh.update()
        obj = bpy.data.objects.new("Surface fault illustration",mesh)
        bpy.context.collection.objects.link(obj)
        mesh.materials.append(mat)

def apply_visual_controls(p):
    """Art-directed cues, not a physical simulation of the DSP."""
    vinyl = bpy.data.materials["Grooved PVC"]
    bs = shader(vinyl)
    # Surface brightness and roughness communicate the selected pressing.
    colors = [(0.008,0.009,0.012), (0.012,0.012,0.015), (0.026,0.012,0.005),
              (0.018,0.016,0.013), (0.020,0.008,0.013), (0.005,0.008,0.012),
              (0.008,0.009,0.012)]
    bs.inputs["Base Color"].default_value = (*colors[p["vinyl_type"]],1)
    for node in vinyl.node_tree.nodes:
        if node.type == "BUMP":
            node.inputs["Strength"].default_value = 0.32 * p["vinyl"]
    lamp = bpy.data.materials["Amber indicator"]
    lamp_color = [(1,0.28,0.035),(0.12,0.55,1),(1,0.08,0.025),(0.1,0.1,0.1)][p["vinyl_speed"]]
    shader(lamp).inputs["Emission Color"].default_value = (*lamp_color,1)
    shader(lamp).inputs["Emission Strength"].default_value = 0 if p["vinyl_speed"] == 3 else 2
    cart = bpy.data.objects.get("Cartridge")
    if cart:
        cart.scale.x *= [1,0.85,1.25,1][p["vinyl_cartridge"]]
    # Turntable and generation are identified on the deck annotation.
    # A visible drive marker distinguishes the three drive selections.
    if p["vinyl_turntable"] != 3:
        mat = bpy.data.materials["Brushed aluminium"]
        curve = bpy.data.curves.new("Drive identification", "FONT")
        curve.body = ["B", "D", "I"][p["vinyl_turntable"]]
        curve.size = 0.006
        curve.align_x = "CENTER"
        obj = bpy.data.objects.new("Drive identification",curve)
        bpy.context.collection.objects.link(obj)
        obj.location = (0.195,0.015,0.0732)
        curve.materials.append(mat)

manifest = {}
for name, p in STUDIES:
    bpy.ops.wm.open_mainfile(filepath=str(ROOT / "turntable.blend"))
    scene = bpy.context.scene
    scene["mibox_vinyl_parameters"] = json.dumps(p, sort_keys=True)
    scene["visualization_note"] = "Illustrative mapping of audio controls; not a DSP render."
    manifest[name] = p
    label = bpy.data.materials["Ivory print"]
    # Replace the original small subtitle with the selected record type.
    for obj in scene.objects:
        if obj.type == "FONT" and obj.data.body == "STUDIO  /  33 RPM":
            obj.data.body = TYPES[p["vinyl_type"]]
            obj.data.size = 0.0038
    apply_visual_controls(p)
    add_surface_study(p)
    # Warp is represented by a subtle one-cycle height variation on the surface.
    surface = bpy.data.objects.get("Pressed groove surface")
    if surface and p["vinyl_warp"]:
        import math
        for vertex in surface.data.vertices:
            angle = math.atan2(vertex.co.y,vertex.co.x)
            vertex.co.z += 0.00022*p["vinyl_warp"]*math.sin(angle)
        surface.data.update()
    rpm = SPEEDS[p["vinyl_speed"]]
    subtitle = f'{rpm} / {GENERATIONS[p["vinyl_generation"]]} / {TURNTABLES[p["vinyl_turntable"]]} / {CARTRIDGES[p["vinyl_cartridge"]]}'
    text_object(subtitle, (-0.042,-0.151,0.0732), 0.003, label)
    scene.render.resolution_x, scene.render.resolution_y = 1000, 740
    scene.cycles.samples = 24
    scene.render.filepath = str(OUT / (name+".png"))
    bpy.context.preferences.filepaths.save_version = 0
    bpy.ops.wm.save_as_mainfile(filepath=str(OUT / (name+".blend")))
    if "--no-render" not in sys.argv:
        bpy.ops.render.render(write_still=True)

(OUT / "parameters.json").write_text(json.dumps(manifest,indent=2),encoding="utf-8")
