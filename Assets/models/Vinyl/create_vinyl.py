"""Build a standalone 12-inch vinyl record scene in Blender.
Run with blender -b -P create_vinyl.py. Outputs are next to this script.
"""
import bpy
import math
from mathutils import Vector
from pathlib import Path

OUT = Path(__file__).resolve().parent
bpy.ops.object.select_all(action="SELECT")
bpy.ops.object.delete(use_global=False)

def material(name, color, roughness, metallic=0):
    mat = bpy.data.materials.new(name)
    mat.diffuse_color = (*color, 1)
    mat.use_nodes = True
    bsdf = next(n for n in mat.node_tree.nodes if n.type == "BSDF_PRINCIPLED")
    bsdf.inputs["Base Color"].default_value = (*color, 1)
    bsdf.inputs["Roughness"].default_value = roughness
    bsdf.inputs["Metallic"].default_value = metallic
    return mat

vinyl = material("Black PVC · satin grooves", (0.003, 0.004, 0.006), 0.29, 0.0)
nodes = vinyl.node_tree.nodes
links = vinyl.node_tree.links
bsdf = next(n for n in nodes if n.type == "BSDF_PRINCIPLED")
anisotropy = bsdf.inputs.get("Anisotropic IOR Level") or bsdf.inputs.get("Anisotropic")
if anisotropy is not None:
    anisotropy.default_value = 0.55
tex = nodes.new("ShaderNodeTexCoord")
sep = nodes.new("ShaderNodeVectorMath")
sep.operation = "MULTIPLY"
sep.inputs[1].default_value = (1, 1, 0)
links.new(tex.outputs["Object"], sep.inputs[0])
length = nodes.new("ShaderNodeVectorMath")
length.operation = "LENGTH"
links.new(sep.outputs["Vector"], length.inputs[0])
freq = nodes.new("ShaderNodeMath")
freq.operation = "MULTIPLY"
freq.inputs[1].default_value = 5200
links.new(length.outputs["Value"], freq.inputs[0])
wave = nodes.new("ShaderNodeMath")
wave.operation = "SINE"
links.new(freq.outputs[0], wave.inputs[0])
bump = nodes.new("ShaderNodeBump")
bump.inputs["Strength"].default_value = 0.2
bump.inputs["Distance"].default_value = 0.000025
links.new(wave.outputs[0], bump.inputs["Height"])
links.new(bump.outputs["Normal"], bsdf.inputs["Normal"])

# Closed annular body with rounded rim and a real spindle hole.
def lathe(name, profile, mat, segments=256):
    verts = [(r * math.cos(2*math.pi*j/segments),
              r * math.sin(2*math.pi*j/segments), z)
             for r, z in profile for j in range(segments)]
    faces = []
    for i in range(len(profile)):
        k = (i+1) % len(profile)
        for j in range(segments):
            n = (j+1) % segments
            faces.append((i*segments+j, i*segments+n, k*segments+n, k*segments+j))
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata(verts, [], faces)
    mesh.update()
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.collection.objects.link(obj)
    obj.data.materials.append(mat)
    for poly in mesh.polygons:
        poly.use_smooth = True
    return obj

lathe("Vinyl record · 12 inch", [(0.0036,-0.0009),(0.1500,-0.0009),
      (0.1522,-0.00055),(0.1524,0.0001),(0.1520,0.00065),
      (0.1505,0.0009),(0.147,0.00075),(0.050,0.00075),
      (0.049,0.00105),(0.0036,0.00105)], vinyl)
label = material("Label · midnight teal", (0.012,0.13,0.15), 0.57)
gold = material("Warm ivory ink", (0.85,0.68,0.36), 0.38, 0.25)
lathe("Printed center label", [(0.0037,0.00108),(0.049,0.00108),
      (0.049,0.00118),(0.0037,0.00118)], label)
for r in (0.045, 0.042, 0.012):
    lathe("Printed ring", [(r,0.0012),(r+0.00032,0.0012),
          (r+0.00032,0.00123),(r,0.00123)], gold)

def lettering(body, y, size):
    curve = bpy.data.curves.new("Label lettering", "FONT")
    curve.body = body
    curve.align_x = "CENTER"
    curve.size = size
    curve.extrude = 0.000005
    obj = bpy.data.objects.new(body, curve)
    bpy.context.collection.objects.link(obj)
    obj.location = (0,y,0.00125)
    obj.data.materials.append(gold)

lettering("MiBoX", 0.020, 0.014)
lettering("STUDIO   /   33 RPM", -0.023, 0.0048)
lettering("SIDE A", -0.033, 0.0042)

floor = material("Backdrop", (0.032,0.043,0.056), 0.72)
bpy.ops.mesh.primitive_plane_add(size=200, location=(0,0,-0.0011))
bpy.context.object.data.materials.append(floor)

def aim(obj, point):
    obj.rotation_euler = (Vector(point)-obj.location).to_track_quat("-Z","Y").to_euler()

def area(name, pos, power, color, shape, size, size_y):
    data = bpy.data.lights.new(name, "AREA")
    data.energy = power
    data.color = color
    data.shape = shape
    data.size = size
    data.size_y = size_y
    obj = bpy.data.objects.new(name, data)
    bpy.context.collection.objects.link(obj)
    obj.location = pos
    aim(obj, (0,0,0))

area("Long softbox", (-0.25,0.10,0.38), 22, (0.72,0.85,1), "RECTANGLE", 0.08, 0.50)
area("Warm rim", (0.20,0.18,0.24), 15, (1,0.68,0.37), "RECTANGLE", 0.06, 0.36)
area("Fill", (0,-0.22,0.42), 8, (1,1,1), "RECTANGLE", 0.32, 0.22)
bpy.ops.object.camera_add(location=(0.24,-0.31,0.43))
cam = bpy.context.object
aim(cam, (0,0,0))
cam.data.type = "ORTHO"
cam.data.ortho_scale = 0.39
scene = bpy.context.scene
scene.camera = cam
scene.render.engine = "CYCLES"
scene.cycles.samples = 32
scene.cycles.use_denoising = True
scene.render.resolution_x = 1200
scene.render.resolution_y = 1000
scene.render.resolution_percentage = 100
scene.world.color = (0.15,0.15,0.15)
scene.view_settings.exposure = -0.8
scene.view_settings.view_transform = "AgX"
scene.render.image_settings.file_format = "PNG"
scene.render.filepath = str(OUT / "vinyl-preview.png")
bpy.context.preferences.filepaths.save_version = 0
bpy.ops.wm.save_as_mainfile(filepath=str(OUT / "vinyl.blend"))
bpy.ops.render.render(write_still=True)
