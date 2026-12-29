"""Build the MiBoX turntable in Blender. Run with -b --python-exit-code 1 -P this_file."""
import bpy
import math
from pathlib import Path
from mathutils import Vector

OUT = Path(__file__).resolve().parent
bpy.ops.object.select_all(action="SELECT")
bpy.ops.object.delete(use_global=False)
for mat in list(bpy.data.materials):
    bpy.data.materials.remove(mat)

def mat(name, rgb, rough, metal=0, emission=0):
    m = bpy.data.materials.new(name)
    m.diffuse_color = (*rgb, 1)
    m.use_nodes = True
    p = next(n for n in m.node_tree.nodes if n.type == "BSDF_PRINCIPLED")
    p.inputs["Base Color"].default_value = (*rgb, 1)
    p.inputs["Roughness"].default_value = rough
    p.inputs["Metallic"].default_value = metal
    if emission:
        p.inputs["Emission Color"].default_value = (*rgb, 1)
        p.inputs["Emission Strength"].default_value = emission
    return m

body = mat("Graphite enamel", (0.022,0.028,0.034), 0.29, 0.65)
black = mat("Rubber and polymer", (0.009,0.011,0.014), 0.57)
vinyl = mat("Grooved PVC", (0.008,0.009,0.012), 0.23, 0.12)
silver = mat("Brushed aluminium", (0.52,0.57,0.61), 0.27, 0.88)
darkmetal = mat("Machined gunmetal", (0.065,0.076,0.087), 0.32, 0.8)
label = mat("Petrol paper", (0.015,0.15,0.17), 0.7)
ink = mat("Ivory print", (0.8,0.73,0.54), 0.48, 0.15)
led = mat("Amber indicator", (1,0.28,0.035), 0.28, 0.1, 2)
floor = mat("Studio slate", (0.052,0.065,0.082), 0.66)

def surface_grain(material, scale, strength, distance, rough_min, rough_max, stretch=None):
    nodes, links = material.node_tree.nodes, material.node_tree.links
    shader = next(n for n in nodes if n.type == "BSDF_PRINCIPLED")
    coord = nodes.new("ShaderNodeTexCoord")
    source = coord.outputs["Object"]
    if stretch:
        mapping = nodes.new("ShaderNodeVectorMath")
        mapping.operation = "MULTIPLY"
        mapping.inputs[1].default_value = stretch
        links.new(source, mapping.inputs[0])
        source = mapping.outputs[0]
    noise = nodes.new("ShaderNodeTexNoise")
    noise.inputs["Scale"].default_value = scale
    noise.inputs["Detail"].default_value = 2
    links.new(source, noise.inputs["Vector"])
    remap = nodes.new("ShaderNodeMapRange")
    remap.inputs["To Min"].default_value = rough_min
    remap.inputs["To Max"].default_value = rough_max
    links.new(noise.outputs["Fac"], remap.inputs["Value"])
    links.new(remap.outputs["Result"], shader.inputs["Roughness"])
    grain = nodes.new("ShaderNodeBump")
    grain.inputs["Strength"].default_value = strength
    grain.inputs["Distance"].default_value = distance
    links.new(noise.outputs["Fac"], grain.inputs["Height"])
    links.new(grain.outputs["Normal"], shader.inputs["Normal"])

surface_grain(body, 1600, 0.16, 0.000035, 0.24, 0.36)
surface_grain(darkmetal, 700, 0.12, 0.00002, 0.25, 0.39, (1,18,8))
surface_grain(silver, 900, 0.18, 0.000018, 0.19, 0.34, (1,24,10))
surface_grain(label, 3500, 0.18, 0.000025, 0.60, 0.82)

def finish(obj, name, material, bevel=0):
    obj.name = name
    obj.data.materials.append(material)
    if bevel:
        mod = obj.modifiers.new("Machined edge radius", "BEVEL")
        mod.width = bevel
        mod.segments = 4
        mod = obj.modifiers.new("Corner normals", "WEIGHTED_NORMAL")
    return obj

def box(name, loc, size, material, bevel=0):
    bpy.ops.mesh.primitive_cube_add(size=1, location=loc)
    obj = bpy.context.object
    obj.scale = size
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    return finish(obj, name, material, bevel)

def cyl(name, loc, radius, depth, material, bevel=0, vertices=128):
    bpy.ops.mesh.primitive_cylinder_add(vertices=vertices, radius=radius, depth=depth, location=loc)
    obj = bpy.context.object
    for p in obj.data.polygons:
        p.use_smooth = len(p.vertices) == 4
    return finish(obj, name, material, bevel)

def ring(name, x, y, z, inner, outer, material, count=256):
    verts = [(x+r*math.cos(2*math.pi*j/count), y+r*math.sin(2*math.pi*j/count), z)
             for r in (inner, outer) for j in range(count)]
    faces = [(j, count+j, count+(j+1)%count, (j+1)%count) for j in range(count)]
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata(verts, [], faces)
    mesh.update()
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.collection.objects.link(obj)
    obj.data.materials.append(material)
    return obj

def rod(name, a, b, radius, material):
    a, b = Vector(a), Vector(b)
    obj = cyl(name, (a+b)/2, radius, (b-a).length, material, radius*0.22, 64)
    obj.rotation_euler = (b-a).to_track_quat("Z","Y").to_euler()
    return obj

def radial_details(name, center, radius, levels, count, width, height, material):
    # One mesh for all machined marks, keeping the scene lightweight.
    verts, faces = [], []
    cx, cy = center
    for z, phase in levels:
        for i in range(count):
            a = 2*math.pi*(i+phase)/count
            ux, uy = math.cos(a), math.sin(a)
            tx, ty = -uy, ux
            k = len(verts)
            for side, up in ((-1,-1),(1,-1),(1,1),(-1,1)):
                verts.append((cx+radius*ux+side*width*tx/2,
                              cy+radius*uy+side*width*ty/2,z+up*height/2))
            faces.append((k,k+1,k+2,k+3))
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata(verts, [], faces)
    mesh.update()
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.collection.objects.link(obj)
    obj.data.materials.append(material)
    return obj

def text(bodytext, loc, size, material=ink, align="CENTER"):
    curve = bpy.data.curves.new("Engraving", "FONT")
    curve.body = bodytext
    curve.align_x = align
    curve.size = size
    obj = bpy.data.objects.new(bodytext, curve)
    bpy.context.collection.objects.link(obj)
    obj.location = loc
    obj.data.materials.append(material)

# Dimensions in metres. The platter is 305 mm in diameter.
box("Lower chassis seam", (0,0,0.030), (0.438,0.365,0.036), black, 0.009)
box("Cast aluminium plinth", (0,0,0.052), (0.442,0.369,0.034), body, 0.009)
box("Top deck inset", (0,0,0.070), (0.426,0.350,0.005), darkmetal, 0.006)
for x in (-0.17,0.17):
    for y in (-0.14,0.14):
        cyl("Isolation foot", (x,y,0.010), 0.019, 0.020, black, 0.003)
        cyl("Foot adjustment collar", (x,y,0.018), 0.015, 0.005, silver, 0.0007)

cx, cy = -0.042, 0.008
cyl("Platter bearing", (cx,cy,0.074), 0.129, 0.010, black, 0.001)
cyl("Aluminium platter", (cx,cy,0.082), 0.155, 0.014, silver, 0.0012, 256)
radial_details("Stroboscope dots", (cx,cy), 0.15505,
               [(0.0775,0),(0.0805,0.5),(0.0835,0),(0.0865,0.5)],
               180, 0.0011, 0.0010, darkmetal)
for i in range(4):
    ring("Platter rim machining", cx,cy,0.0891+i*0.00004,0.1534+i*0.0003,0.1535+i*0.0003,darkmetal)
cyl("Slip mat", (cx,cy,0.090), 0.151, 0.003, black, 0.0005, 256)
cyl("Vinyl pressing", (cx,cy,0.0927), 0.1524, 0.0014, vinyl, 0.0004, 256)

def grooved_surface():
    # A shallow, continuous radial profile makes the larger groove groups
    # visible in reflections. The shader supplies the finer groove texture.
    vertices, faces = [], []
    sectors, rows = 256, 1100
    for i in range(rows+1):
        r = 0.0495 + (0.1518-0.0495)*i/rows
        z = 0.09348 + 0.000003*math.sin(i*math.pi*0.72)
        for j in range(sectors):
            a = 2*math.pi*j/sectors
            vertices.append((r*math.cos(a),r*math.sin(a),z-0.09348))
    for i in range(rows):
        for j in range(sectors):
            k, n = i*sectors+j, i*sectors+(j+1)%sectors
            faces.append((k,k+sectors,n+sectors,n))
    mesh = bpy.data.meshes.new("Pressed groove profile")
    mesh.from_pydata(vertices, [], faces)
    mesh.update()
    obj = bpy.data.objects.new("Pressed groove surface", mesh)
    bpy.context.collection.objects.link(obj)
    obj.location = (cx,cy,0.09348)
    obj.data.materials.append(vinyl)
    for poly in mesh.polygons:
        poly.use_smooth = True

grooved_surface()
# A radial shader gives fine grooves without a heavy mesh.
n = vinyl.node_tree.nodes
l = vinyl.node_tree.links
p = next(x for x in n if x.type == "BSDF_PRINCIPLED")
tex = n.new("ShaderNodeTexCoord")
xy = n.new("ShaderNodeVectorMath")
xy.operation = "MULTIPLY"
xy.inputs[1].default_value = (1,1,0)
l.new(tex.outputs["Object"],xy.inputs[0])
rad = n.new("ShaderNodeVectorMath")
rad.operation = "LENGTH"
l.new(xy.outputs[0],rad.inputs[0])
mul = n.new("ShaderNodeMath")
mul.operation = "MULTIPLY"
mul.inputs[1].default_value = 78000
l.new(rad.outputs["Value"],mul.inputs[0])
sin = n.new("ShaderNodeMath")
sin.operation = "SINE"
l.new(mul.outputs[0],sin.inputs[0])
bump = n.new("ShaderNodeBump")
bump.inputs["Strength"].default_value = 0.32
bump.inputs["Distance"].default_value = 0.000006
l.new(sin.outputs[0],bump.inputs["Height"])
l.new(bump.outputs["Normal"],p.inputs["Normal"])
# Tangent follows the circumference for directional vinyl reflections.
tangent = n.new("ShaderNodeVectorMath")
tangent.operation = "CROSS_PRODUCT"
tangent.inputs[1].default_value = (0,0,1)
l.new(xy.outputs[0], tangent.inputs[0])
l.new(tangent.outputs[0], p.inputs["Tangent"])
anisotropy = p.inputs.get("Anisotropic IOR Level") or p.inputs.get("Anisotropic")
if anisotropy is not None:
    anisotropy.default_value = 0.72
grain = n.new("ShaderNodeTexNoise")
grain.inputs["Scale"].default_value = 3200
l.new(tex.outputs["Object"], grain.inputs["Vector"])
rough = n.new("ShaderNodeMapRange")
rough.inputs["To Min"].default_value = 0.19
rough.inputs["To Max"].default_value = 0.31
l.new(grain.outputs["Fac"], rough.inputs["Value"])
l.new(rough.outputs["Result"], p.inputs["Roughness"])
# Slowly varying groove density produces distinct zones in grazing light.
zones = n.new("ShaderNodeTexNoise")
zones.noise_dimensions = "1D"
zones.inputs["Scale"].default_value = 1150
zones.inputs["Detail"].default_value = 1
l.new(rad.outputs["Value"], zones.inputs["W"])
zone_rough = n.new("ShaderNodeMapRange")
zone_rough.inputs["To Min"].default_value = 0.15
zone_rough.inputs["To Max"].default_value = 0.36
l.new(zones.outputs["Fac"], zone_rough.inputs["Value"])
l.new(zone_rough.outputs["Result"], p.inputs["Roughness"])
# Fine track boundaries and printed label.
for radius in (0.055,0.075,0.104,0.130,0.147):
    ring("Track boundary",cx,cy,0.0941,radius,radius+0.00012,black)
ring("Paper label",cx,cy,0.0943,0.0038,0.049,label)
for radius in (0.043,0.040,0.010):
    ring("Label foil rule",cx,cy,0.0944,radius,radius+0.00032,ink)
cyl("Spindle", (cx,cy,0.098), 0.0035, 0.009, silver, 0.0007, 64)
text("MiBoX", (cx,cy+0.018,0.0945), 0.012)
text("STUDIO  /  33 RPM", (cx,cy-0.024,0.0945), 0.0044)
text("SIDE A", (cx,cy-0.034,0.0945), 0.0032)
text("MBX  -  001", (cx,cy+0.031,0.0945), 0.0030)
for x in (-0.025,0.025):
    cyl("Label registration dot",(cx+x,cy-0.009,0.0945),0.001,0.00015,ink,0,32)

# Tonearm tower, pivot, S-shaped arm and cartridge.
tx, ty = 0.164, 0.112
cyl("Tonearm base", (tx,ty,0.078),0.031,0.012,black,0.002)
cyl("Vernier collar", (tx,ty,0.086),0.024,0.009,silver,0.001)
cyl("Pivot tower", (tx,ty,0.100),0.014,0.025,darkmetal,0.0015)
cyl("Pivot cap", (tx,ty,0.114),0.016,0.006,silver,0.0015)
ring("Pivot engraved rim",tx,ty,0.1171,0.012,0.0125,darkmetal)
box("Pivot screw slot",(tx,ty,0.1172),(0.009,0.0012,0.0003),darkmetal,0.0003)
cyl("Anti-skate dial",(0.194,0.047,0.078),0.012,0.012,black,0.0015,64)
box("Anti-skate marker",(0.194,0.052,0.0842),(0.001,0.006,0.0005),ink,0.0002)
text("ANTI SKATE",(0.194,0.029,0.073),0.0027)
rod("Counterweight shaft",(tx,ty,0.110),(0.178,0.159,0.110),0.004,silver)
rod("Counterweight",(0.174,0.146,0.110),(0.181,0.167,0.110),0.013,darkmetal)
points = [(tx,ty,0.111),(0.158,0.075,0.111),(0.162,0.025,0.110),
          (0.145,-0.025,0.109),(0.104,-0.060,0.107),(0.075,-0.076,0.106)]
curve = bpy.data.curves.new("Bent tubular arm", "CURVE")
curve.dimensions = "3D"
curve.bevel_depth = 0.0032
curve.bevel_resolution = 5
curve.resolution_u = 24
s = curve.splines.new("BEZIER")
s.bezier_points.add(len(points)-1)
for bp, co in zip(s.bezier_points,points):
    bp.co = co
    bp.handle_left_type = bp.handle_right_type = "AUTO"
arm = bpy.data.objects.new("S-shaped aluminium tonearm",curve)
bpy.context.collection.objects.link(arm)
arm.data.materials.append(silver)
head = box("Headshell", (0.069,-0.083,0.105),(0.016,0.032,0.006),darkmetal,0.002)
head.rotation_euler.z = -0.65
cart = box("Cartridge", (0.064,-0.089,0.099),(0.012,0.018,0.009),black,0.0015)
cart.rotation_euler.z = -0.65
for dx in (-0.0045,0.0045):
    cyl("Headshell mounting screw",(0.069+dx,-0.080,0.1083),
        0.0016,0.0012,silver,0.0003,32)
rod("Stylus cantilever",(0.062,-0.092,0.096),(0.059,-0.096,0.0942),0.0007,ink)
for i in range(5):
    # Narrow knurled bands on the counterweight.
    t = i / 4
    a = Vector((0.174,0.146,0.110)).lerp(Vector((0.181,0.167,0.110)), t)
    direction = Vector((0.007,0.021,0)).normalized()
    rod("Counterweight knurl ring", a-direction*0.0003, a+direction*0.0003, 0.0132, silver)

# Front controls and markings.
for x, title in ((-0.184,"START"),(-0.148,"STOP")):
    cyl(title+" bezel",(x,-0.145,0.076),0.012,0.005,silver,0.0008,64)
    cyl(title+" button",(x,-0.145,0.079),0.0095,0.005,black,0.001,64)
    text(title,(x,-0.164,0.073),0.003)
for y in (-0.120,-0.100,-0.080):
    cyl("Speed indicator",(0.195,y,0.074),0.0025,0.002,led if y == -0.100 else black,0.0004,32)
text("33", (0.186,-0.122,0.073),0.003)
text("45", (0.186,-0.102,0.073),0.003)
box("Pitch slot",(0.170,-0.060,0.073),(0.004,0.055,0.001),black,0.001)
box("Pitch fader cap",(0.170,-0.057,0.079),(0.017,0.009,0.009),silver,0.002)
for i in range(11):
    y = -0.085+i*0.005
    box("Pitch scale tick",(0.162,y,0.0728),(0.004 if i%5 == 0 else 0.002,0.0005,0.00025),ink)
for i in range(3):
    box("Fader grip",(0.165+i*0.004,-0.057,0.0836),(0.0007,0.006,0.0004),darkmetal,0.00015)
text("MiBoX  /  DIRECT DRIVE",(0.095,-0.161,0.073),0.0042)
for x in (-0.205,0.205):
    for y in (-0.166,0.166):
        cyl("Recessed deck screw",(x,y,0.073),0.0025,0.001,darkmetal,0.0003,32)
        box("Screw drive slot",(x,y,0.0736),(0.003,0.0006,0.0002),black)

# Recessed front fascia and its fine machined ribs.
for bank in (-0.12,0.12):
    box("Front fascia insert",(bank,-0.1844,0.043),(0.105,0.002,0.012),black,0.002)
    for i in range(18):
        box("Fascia rib",(bank-0.046+i*0.0054,-0.1856,0.043),
            (0.0012,0.0008,0.007),darkmetal,0.0003)
front_label = bpy.data.curves.new("Front badge lettering", "FONT")
front_label.body = "MiBoX  /  01"
front_label.size = 0.006
front_label.align_x = "CENTER"
badge = bpy.data.objects.new("Front badge",front_label)
bpy.context.collection.objects.link(badge)
badge.location = (0,-0.1852,0.040)
badge.rotation_euler.x = math.pi/2
badge.data.materials.append(ink)
for x in (-0.20,0.20):
    rod("Front fastener",(x,-0.184,0.044),(x,-0.186,0.044),0.0025,silver)

box("Studio surface",(0,0,-0.012),(200,200,0.004),floor)
def aim(obj, pt):
    obj.rotation_euler = (Vector(pt)-obj.location).to_track_quat("-Z","Y").to_euler()
def light(name, loc, power, color, sx, sy):
    data = bpy.data.lights.new(name,"AREA")
    data.shape = "RECTANGLE"
    data.size, data.size_y = sx, sy
    data.energy, data.color = power, color
    obj = bpy.data.objects.new(name,data)
    bpy.context.collection.objects.link(obj)
    obj.location = loc
    aim(obj,(0,0,0.04))
light("Large cool strip",(-0.35,0.12,0.55),32,(0.70,0.83,1),0.13,0.65)
light("Warm edge",(0.26,0.28,0.40),20,(1,0.66,0.39),0.10,0.42)
light("Front softbox",(0,-0.38,0.50),12,(1,0.93,0.84),0.42,0.25)
bpy.ops.object.camera_add(location=(0.43,-0.59,0.52))
cam = bpy.context.object
aim(cam,(0,0,0.045))
cam.data.type = "ORTHO"
cam.data.ortho_scale = 0.64
scene = bpy.context.scene
scene.camera = cam
scene.render.engine = "CYCLES"
scene.cycles.samples = 48
scene.cycles.use_denoising = True
scene.render.resolution_x, scene.render.resolution_y = 1500, 1100
scene.render.resolution_percentage = 100
scene.world.color = (0.12,0.12,0.12)
scene.view_settings.view_transform = "AgX"
scene.view_settings.exposure = -0.5
scene.render.image_settings.file_format = "PNG"
scene.render.filepath = str(OUT / "turntable-preview.png")
bpy.context.preferences.filepaths.save_version = 0
bpy.ops.wm.save_as_mainfile(filepath=str(OUT / "turntable.blend"))
bpy.ops.render.render(write_still=True)
