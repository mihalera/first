"""Build a reel-to-reel MiBoX deck. Run in Blender background mode."""
import bpy
import math
from pathlib import Path
from mathutils import Vector

ROOT = Path(__file__).resolve().parent
bpy.ops.object.select_all(action="SELECT")
bpy.ops.object.delete(use_global=False)

def material(name, color, metal=0, rough=0.4):
    m = bpy.data.materials.new(name)
    m.diffuse_color = (*color,1)
    m.use_nodes = True
    n,l = m.node_tree.nodes,m.node_tree.links
    p = next(x for x in n if x.type == "BSDF_PRINCIPLED")
    p.inputs["Base Color"].default_value = (*color,1)
    p.inputs["Metallic"].default_value = metal
    p.inputs["Roughness"].default_value = rough
    return m

panel = material("Deck enamel", (0.035,0.042,0.050),0.55,0.3)
al = material("Machined aluminium",(0.50,0.55,0.60),0.85,0.24)
dark = material("Dark anodized metal",(0.055,0.065,0.075),0.75,0.3)
rubber = material("Rubber",(0.012,0.014,0.017),0,0.58)
tape = material("Magnetic oxide",(0.12,0.038,0.014),0.18,0.31)
ink = material("Ivory legends",(0.85,0.77,0.59),0.1,0.46)
meter = material("Meter amber",(0.85,0.40,0.09),0.1,0.35)
p = next(n for n in meter.node_tree.nodes if n.type == "BSDF_PRINCIPLED")
p.inputs["Emission Color"].default_value = (1,0.36,0.06,1)
p.inputs["Emission Strength"].default_value = 0.6
floor = material("Studio floor",(0.045,0.055,0.068),0,0.65)

def grain(m, scale, stretch, lo, hi, depth):
    n,l=m.node_tree.nodes,m.node_tree.links
    p=next(x for x in n if x.type=="BSDF_PRINCIPLED")
    tex=n.new("ShaderNodeTexCoord")
    vec=n.new("ShaderNodeVectorMath"); vec.operation="MULTIPLY"
    vec.inputs[1].default_value=stretch
    l.new(tex.outputs["Object"],vec.inputs[0])
    noise=n.new("ShaderNodeTexNoise"); noise.inputs["Scale"].default_value=scale
    l.new(vec.outputs[0],noise.inputs["Vector"])
    rem=n.new("ShaderNodeMapRange")
    rem.inputs["To Min"].default_value=lo
    rem.inputs["To Max"].default_value=hi
    l.new(noise.outputs["Fac"],rem.inputs["Value"])
    l.new(rem.outputs["Result"],p.inputs["Roughness"])
    bump=n.new("ShaderNodeBump")
    bump.inputs["Strength"].default_value=0.16
    bump.inputs["Distance"].default_value=depth
    l.new(noise.outputs["Fac"],bump.inputs["Height"])
    l.new(bump.outputs["Normal"],p.inputs["Normal"])
grain(al,900,(1,20,6),0.18,0.34,0.000015)
grain(panel,1800,(1,1,1),0.25,0.39,0.000025)
grain(tape,2000,(1,12,1),0.24,0.40,0.000008)

def finish(obj,name,mat,bevel=0):
    obj.name=name
    obj.data.materials.append(mat)
    if bevel:
        b=obj.modifiers.new("Edge radius","BEVEL"); b.width=bevel; b.segments=3
        obj.modifiers.new("Weighted normals","WEIGHTED_NORMAL")
    return obj
def box(name,loc,size,mat,bevel=0):
    bpy.ops.mesh.primitive_cube_add(size=1,location=loc)
    obj=bpy.context.object; obj.scale=size
    bpy.ops.object.transform_apply(location=False,rotation=False,scale=True)
    return finish(obj,name,mat,bevel)
def cyl(name,loc,r,h,mat,bevel=0,vertices=96):
    bpy.ops.mesh.primitive_cylinder_add(vertices=vertices,radius=r,depth=h,location=loc)
    obj=bpy.context.object
    for p in obj.data.polygons: p.use_smooth=len(p.vertices)==4
    return finish(obj,name,mat,bevel)
def ring(name,x,y,z,ri,ro,h,mat,segments=160):
    verts=[]
    for zz,r in ((z-h/2,ri),(z-h/2,ro),(z+h/2,ro),(z+h/2,ri)):
        verts.extend((x+r*math.cos(2*math.pi*i/segments),
                      y+r*math.sin(2*math.pi*i/segments),zz) for i in range(segments))
    faces=[]
    for row in range(4):
        for i in range(segments):
            j=(i+1)%segments; nxt=(row+1)%4
            faces.append((row*segments+i,row*segments+j,nxt*segments+j,nxt*segments+i))
    mesh=bpy.data.meshes.new(name); mesh.from_pydata(verts,[],faces); mesh.update()
    obj=bpy.data.objects.new(name,mesh); bpy.context.collection.objects.link(obj)
    return finish(obj,name,mat)
def text(body,loc,size,mat=ink):
    c=bpy.data.curves.new("Legend","FONT"); c.body=body; c.size=size; c.align_x="CENTER"
    o=bpy.data.objects.new(body,c); bpy.context.collection.objects.link(o)
    o.location=loc; c.materials.append(mat)
    return o

# Horizontal tabletop deck, 46 cm wide.
box("Chassis",(0,0,0.033),(0.46,0.43,0.052),rubber,0.012)
box("Aluminium deck",(0,0,0.061),(0.456,0.426,0.012),panel,0.008)
for x in (-0.18,0.18):
    for y in (-0.17,0.17):
        cyl("Isolation foot",(x,y,0.008),0.019,0.016,rubber,0.003)
for x in (-0.215,0.215):
    for y in (-0.20,0.20):
        cyl("Panel screw",(x,y,0.068),0.003,0.0015,al,0.0003,32)
        box("Screw slot",(x,y,0.0688),(0.004,0.00065,0.0003),dark)

for x in (-0.115,0.115):
    y=0.075
    cyl("Reel motor",(x,y,0.070),0.043,0.012,rubber,0.002)
    cyl("Reel spindle",(x,y,0.086),0.012,0.032,al,0.001)
    ring("Tape pack",x,y,0.081,0.022,0.088 if x<0 else 0.056,0.010,tape)
    for r in range(24):
        rad=0.025+r*0.0025
        if rad < (0.087 if x<0 else 0.055):
            ring("Wound tape edge",x,y,0.0862,rad,rad+0.00016,0.00015,dark,96)
    # Open-spoke metal reel flange.
    ring("Reel outer flange",x,y,0.090,0.090,0.096,0.0025,al)
    ring("Reel hub flange",x,y,0.090,0.012,0.030,0.003,al)
    for i in range(6):
        a=2*math.pi*i/6
        obj=box("Reel spoke",(x+0.059*math.cos(a),y+0.059*math.sin(a),0.090),
                (0.067,0.014,0.0026),al,0.004)
        obj.rotation_euler.z=a
    cyl("Reel lock",(x,y,0.094),0.013,0.006,dark,0.001)
    box("Lock grip",(x,y,0.098),(0.023,0.006,0.004),al,0.002)

# Tape path along guides and the head block.
path=[(-0.203,0.075),(-0.191,-0.032),(-0.16,-0.064),(-0.09,-0.069),
      (0.09,-0.069),(0.16,-0.064),(0.191,-0.032),(0.203,0.075)]
verts=[(x,y,z) for x,y in path for z in (0.076,0.084)]
faces=[(i*2,i*2+2,i*2+3,i*2+1) for i in range(len(path)-1)]
mesh=bpy.data.meshes.new("Tape ribbon"); mesh.from_pydata(verts,[],faces); mesh.update()
obj=bpy.data.objects.new("Threaded magnetic tape",mesh); bpy.context.collection.objects.link(obj)
mesh.materials.append(tape)
box("Head block",(0,-0.065,0.074),(0.13,0.026,0.015),dark,0.004)
for x in (-0.049,0,0.049):
    box("Head shield",(x,-0.067,0.083),(0.025,0.020,0.008),al,0.002)
for x,y in [path[1],path[2],path[-3],path[-2]]:
    cyl("Tape guide",(x,y,0.082),0.005,0.020,al,0.001,48)
    cyl("Guide cap",(x,y,0.093),0.007,0.002,dark,0.0006,48)

for x in (-0.13,0.0):
    box("VU meter bezel",(x,-0.139,0.069),(0.105,0.052,0.008),rubber,0.004)
    box("VU meter face",(x,-0.139,0.0735),(0.093,0.041,0.002),meter,0.003)
    for i in range(11):
        xx=x-0.037+i*0.0074
        box("Meter graduation",(xx,-0.129,0.075),(0.0008,0.005,0.0005),dark)
    needle=box("Meter needle",(x-0.005,-0.143,0.0753),(0.001,0.025,0.0006),rubber)
    needle.rotation_euler.z=-0.3
    text("VU",(x,-0.155,0.075),0.004,dark)
for x in (0.09,0.15,0.20):
    cyl("Control bezel",(x,-0.144,0.070),0.015,0.004,al,0.001)
    cyl("Knurled control",(x,-0.144,0.078),0.012,0.014,rubber,0.002)
    box("Pointer",(x,-0.137,0.085),(0.0015,0.006,0.0006),ink)
for x in (0.08,0.11,0.14,0.17,0.20):
    box("Transport key",(x,-0.190,0.070),(0.022,0.014,0.006),al,0.002)
text("MiBoX  /  REEL STUDIO",(0,-0.211,0.068),0.006)
box("Backdrop",(0,0,-0.012),(100,100,0.004),floor)
def aim(obj,point):
    obj.rotation_euler=(Vector(point)-obj.location).to_track_quat("-Z","Y").to_euler()
def light(name,loc,power,color,size):
    d=bpy.data.lights.new(name,"AREA"); d.shape="DISK"; d.size=size
    d.energy=power; d.color=color
    o=bpy.data.objects.new(name,d); bpy.context.collection.objects.link(o)
    o.location=loc; aim(o,(0,0,0.04))
light("Cool key",(-0.4,0.15,0.65),38,(0.72,0.84,1),0.42)
light("Warm rim",(0.3,0.3,0.5),26,(1,0.67,0.38),0.30)
light("Front fill",(0,-0.4,0.5),15,(1,0.93,0.82),0.42)
bpy.ops.object.camera_add(location=(0.38,-0.57,0.72))
cam=bpy.context.object; aim(cam,(0,0,0.04))
cam.data.type="ORTHO"; cam.data.ortho_scale=0.74
scene=bpy.context.scene; scene.camera=cam
scene.render.engine="CYCLES"; scene.cycles.samples=48; scene.cycles.use_denoising=True
scene.render.resolution_x=1400; scene.render.resolution_y=1100
scene.render.resolution_percentage=100
scene.view_settings.view_transform="AgX"; scene.view_settings.exposure=-0.6
scene.render.filepath=str(ROOT/"tape-preview.png")
bpy.context.preferences.filepaths.save_version=0
bpy.ops.wm.save_as_mainfile(filepath=str(ROOT/"tape.blend"))
bpy.ops.render.render(write_still=True)
