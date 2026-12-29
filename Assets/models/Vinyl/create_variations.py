"""Create turntable finishes from turntable.blend.
Run in Blender with --python-exit-code 1 -b -P create_variations.py.
Use -- --no-render to save scenes without rendering previews.
"""
import bpy
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent
DEST = ROOT / "Variations"
DEST.mkdir(exist_ok=True)

PRESETS = {
    "01_Studio_Graphite": dict(
        body=(0.018,0.022,0.028), deck=(0.045,0.052,0.060),
        metal=(0.48,0.53,0.58), label=(0.012,0.12,0.14),
        ink=(0.8,0.73,0.54), led=(1,0.28,0.035), floor=(0.045,0.055,0.068),
        rough=0.30, metalness=0.65, light=(0.75,0.85,1), exposure=-0.5),
    "02_Walnut_Classic": dict(
        body=(0.12,0.046,0.018), deck=(0.11,0.085,0.052),
        metal=(0.68,0.48,0.22), label=(0.20,0.035,0.025),
        ink=(0.90,0.73,0.40), led=(1,0.38,0.06), floor=(0.08,0.060,0.044),
        rough=0.38, metalness=0.08, light=(1,0.75,0.48), exposure=-0.3, wood=True,
        vinyl=(0.025,0.009,0.005), groove=0.8, camera=(0.40,-0.62,0.48)),
    "03_Silver_Reference": dict(
        body=(0.38,0.42,0.46), deck=(0.22,0.25,0.28),
        metal=(0.70,0.73,0.76), label=(0.025,0.045,0.075),
        ink=(0.85,0.88,0.90), led=(0.10,0.55,1), floor=(0.065,0.075,0.09),
        rough=0.26, metalness=0.82, light=(0.65,0.80,1), exposure=-0.7,
        vinyl=(0.006,0.009,0.014), groove=0.95, camera=(0.36,-0.54,0.62)),
    "04_Ivory_Modern": dict(
        body=(0.72,0.67,0.55), deck=(0.42,0.39,0.32),
        metal=(0.52,0.49,0.41), label=(0.04,0.16,0.12),
        ink=(0.95,0.86,0.64), led=(0.15,0.85,0.48), floor=(0.14,0.13,0.11),
        rough=0.42, metalness=0.15, light=(1,0.91,0.76), exposure=-0.8,
        vinyl=(0.025,0.034,0.028), groove=0.65, camera=(0.48,-0.57,0.53)),
    "05_Obsidian_Night": dict(
        body=(0.012,0.009,0.023), deck=(0.024,0.018,0.038),
        metal=(0.18,0.15,0.24), label=(0.09,0.025,0.18),
        ink=(0.69,0.58,0.90), led=(0.44,0.08,1), floor=(0.025,0.021,0.04),
        rough=0.22, metalness=0.78, light=(0.58,0.50,1), exposure=-0.6, night=True,
        vinyl=(0.012,0.004,0.026), groove=1.1, camera=(0.48,-0.62,0.44)),
}

def shader(material):
    return next(n for n in material.node_tree.nodes if n.type == "BSDF_PRINCIPLED")

def recolor(name, color):
    m = bpy.data.materials[name]
    m.diffuse_color = (*color, 1)
    shader(m).inputs["Base Color"].default_value = (*color, 1)
    return m

for name, p in PRESETS.items():
    bpy.ops.wm.open_mainfile(filepath=str(ROOT / "turntable.blend"))
    scene = bpy.context.scene
    body = recolor("Graphite enamel", p["body"])
    recolor("Machined gunmetal", p["deck"])
    recolor("Brushed aluminium", p["metal"])
    recolor("Petrol paper", p["label"])
    recolor("Ivory print", p["ink"])
    lamp = recolor("Amber indicator", p["led"])
    shader(lamp).inputs["Emission Color"].default_value = (*p["led"],1)
    recolor("Studio slate", p["floor"])
    if "vinyl" in p:
        vinyl = recolor("Grooved PVC", p["vinyl"])
        for node in vinyl.node_tree.nodes:
            if node.type == "BUMP":
                node.inputs["Strength"].default_value = min(1, 0.32 * p["groove"])
    if "camera" in p:
        from mathutils import Vector
        cam = scene.camera
        cam.location = p["camera"]
        cam.rotation_euler = (Vector((0,0,0.045))-cam.location).to_track_quat("-Z","Y").to_euler()
    bs = shader(body)
    bs.inputs["Metallic"].default_value = p["metalness"]
    # Existing microtexture remains available for normal detail.
    for link in list(body.node_tree.links):
        if link.to_socket == bs.inputs["Roughness"]:
            body.node_tree.links.remove(link)
    bs.inputs["Roughness"].default_value = p["rough"]
    if p.get("wood"):
        n, l = body.node_tree.nodes, body.node_tree.links
        coord = n.new("ShaderNodeTexCoord")
        stretch = n.new("ShaderNodeVectorMath")
        stretch.operation = "MULTIPLY"
        stretch.inputs[1].default_value = (1,28,14)
        l.new(coord.outputs["Object"],stretch.inputs[0])
        grain = n.new("ShaderNodeTexNoise")
        grain.inputs["Scale"].default_value = 65
        grain.inputs["Detail"].default_value = 3
        grain.inputs["Distortion"].default_value = 2
        l.new(stretch.outputs[0],grain.inputs["Vector"])
        ramp = n.new("ShaderNodeValToRGB")
        ramp.color_ramp.elements[0].position = 0.22
        ramp.color_ramp.elements[0].color = (0.025,0.008,0.002,1)
        ramp.color_ramp.elements[1].position = 0.78
        ramp.color_ramp.elements[1].color = (0.23,0.095,0.033,1)
        l.new(grain.outputs["Fac"],ramp.inputs[0])
        l.new(ramp.outputs["Color"],bs.inputs["Base Color"])
    bpy.data.objects["Large cool strip"].data.color = p["light"]
    if p.get("night"):
        bpy.data.objects["Warm edge"].data.color = (0.65,0.10,0.48)
    scene.view_settings.exposure = p["exposure"]
    scene.cycles.samples = 40
    scene.render.resolution_x, scene.render.resolution_y = 1200, 880
    scene.render.filepath = str(DEST / (name + ".png"))
    bpy.context.preferences.filepaths.save_version = 0
    bpy.ops.wm.save_as_mainfile(filepath=str(DEST / (name + ".blend")))
    if "--no-render" not in sys.argv:
        bpy.ops.render.render(write_still=True)
