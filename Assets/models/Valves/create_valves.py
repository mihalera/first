"""Generate editable vacuum-tube studies in Blender.
Run with -b -t 8 --python-exit-code 1 -P create_valves.py.
Pass -- --no-render to skip previews.
"""
import bpy
import math
import json
import sys
from pathlib import Path
from mathutils import Vector

ROOT=Path(__file__).resolve().parent
OUT=ROOT/"Variations"
OUT.mkdir(exist_ok=True)
MODELS={
    "valve":["12AX7","ECC82","EL34","6L6","300B","KT88"],
    "pentode":["EF86","6SJ7","12BY7","6AU6"],
    "triode":["12AT7","12AU7","6SN7","2A3"],
}
# Envelope height and radius, electrode construction, glass tint, heater level.
SHAPES={
    "12AX7":(.073,.0105,"dual",(0.95,0.85,0.70),0.8),
    "ECC82":(.072,.0105,"dual",(0.92,0.82,0.65),0.65),
    "EL34":(.105,.0175,"pentode",(0.85,0.91,0.97),0.9),
    "6L6":(.108,.021,"beam",(0.91,0.90,0.80),0.85),
    "300B":(.125,.022,"triode",(0.97,0.84,0.66),1.0),
    "KT88":(.120,.023,"beam",(0.84,0.91,0.97),1.0),
    "EF86":(.068,.010,"pentode",(0.90,0.94,0.97),0.55),
    "6SJ7":(.078,.013,"pentode",(0.87,0.91,0.93),0.65),
    "12BY7":(.075,.011,"pentode",(0.96,0.87,0.75),0.8),
    "6AU6":(.067,.010,"pentode",(0.88,0.94,0.96),0.55),
    "12AT7":(.073,.0105,"dual",(0.91,0.92,0.86),0.75),
    "12AU7":(.073,.0105,"dual",(0.96,0.83,0.67),0.60),
    "6SN7":(.093,.016,"dual",(0.90,0.86,0.76),0.80),
    "2A3":(.115,.021,"triode",(0.96,0.88,0.73),1.0),
}
PINS={"12AX7":9,"ECC82":9,"EL34":8,"6L6":8,"300B":4,"KT88":8,
      "EF86":9,"6SJ7":8,"12BY7":9,"6AU6":7,
      "12AT7":9,"12AU7":9,"6SN7":8,"2A3":4}

def material(name,rgb,metal=0,rough=.4):
    m=bpy.data.materials.new(name); m.diffuse_color=(*rgb,1); m.use_nodes=True
    p=next(n for n in m.node_tree.nodes if n.type=="BSDF_PRINCIPLED")
    p.inputs["Base Color"].default_value=(*rgb,1)
    p.inputs["Metallic"].default_value=metal
    p.inputs["Roughness"].default_value=rough
    return m,p

def finish(obj,name,mat,bevel=0):
    obj.name=name; obj.data.materials.append(mat)
    if bevel:
        b=obj.modifiers.new("Edge radius","BEVEL"); b.width=bevel; b.segments=3
        obj.modifiers.new("Weighted normals","WEIGHTED_NORMAL")
    return obj

def cylinder(name,r,depth,z,mat,xy=(0,0),bevel=0):
    bpy.ops.mesh.primitive_cylinder_add(vertices=64,radius=r,depth=depth,location=(*xy,z))
    o=bpy.context.object
    for p in o.data.polygons: p.use_smooth=len(p.vertices)==4
    return finish(o,name,mat,bevel)

def box(name,loc,size,mat,bevel=0):
    bpy.ops.mesh.primitive_cube_add(size=1,location=loc)
    o=bpy.context.object; o.scale=size
    bpy.ops.object.transform_apply(location=False,rotation=False,scale=True)
    return finish(o,name,mat,bevel)

def tube(name,points,radius,mat,closed=False):
    c=bpy.data.curves.new(name,"CURVE"); c.dimensions="3D"
    c.bevel_depth=radius; c.bevel_resolution=3; c.resolution_u=12
    s=c.splines.new("POLY"); s.points.add(len(points)-1)
    for pt,co in zip(s.points,points): pt.co=(*co,1)
    s.use_cyclic_u=closed
    o=bpy.data.objects.new(name,c); bpy.context.collection.objects.link(o)
    c.materials.append(mat); return o

def circle(r,z):
    return [(r*math.cos(i*math.tau/64),r*math.sin(i*math.tau/64),z) for i in range(64)]

def text(body,loc,size,mat):
    c=bpy.data.curves.new("Printed marking","FONT"); c.body=body
    c.align_x="CENTER"; c.size=size
    o=bpy.data.objects.new(body,c); bpy.context.collection.objects.link(o)
    o.location=loc; o.rotation_euler.x=math.pi/2
    c.materials.append(mat)

def build(family,model,drive,bias,tone,name):
    bpy.ops.object.select_all(action="SELECT"); bpy.ops.object.delete(use_global=False)
    for m in list(bpy.data.materials): bpy.data.materials.remove(m)
    h,r,kind,tint,heat=SHAPES[model]
    glass,p=material("Borosilicate glass",tint,0,.035)
    p.inputs["Transmission Weight"].default_value=1
    p.inputs["IOR"].default_value=1.46
    ceramic,_=material("Black ceramic base",(.014,.012,.017),0,.28)
    nickel,_=material("Nickel electrodes",(.42,.45,.48),.88,.25)
    mica,_=material("Mica spacers",(.38,.34,.25),.4,.53)
    gold,_=material("Brass pins",(.57,.36,.12),.85,.24)
    ink,_=material("Ceramic print",(.74,.65,.46),.1,.55)
    heater,p=material("Heater glow",(1,.17+.22*tone,.015),.25,.3)
    p.inputs["Emission Color"].default_value=(1,.12+.22*tone,.015,1)
    p.inputs["Emission Strength"].default_value=heat*(2+12*drive)
    floor,_=material("Slate studio",(.035,.045,.060),.1,.65)
    base=h*.15
    cylinder("Ceramic socket",r*.88,base,base/2,ceramic,bevel=r*.08)
    cylinder("Base collar",r*.93,base*.16,base*.95,nickel,bevel=r*.03)
    pins=PINS[model]
    for i in range(pins):
        # Octal and miniature bases have a gap; four-pin bases use a wider pitch.
        a=math.tau*i/(pins+1 if pins in (7,8,9) else pins)
        cylinder("Contact pin",r*(.09 if pins==4 else .055),base*.75,-base*.30,gold,
                 (r*.60*math.cos(a),r*.60*math.sin(a)),r*.025)
    # A revolved envelope with an inner surface provides real glass thickness.
    profile=[(.80,base*.90),(.91,base*1.15),(.94,h*.67),(.90,h*.81),
             (.74,h*.91),(.38,h*.975),(.06,h),(.035,h*.991),
             (.35,h*.964),(.70,h*.90),(.86,h*.80),(.90,h*.67),(.86,base*1.17),(.76,base*.90)]
    verts=[]; faces=[]; seg=96
    for rr,z in profile:
        verts.extend((r*rr*math.cos(math.tau*j/seg),r*rr*math.sin(math.tau*j/seg),z)
                     for j in range(seg))
    for i in range(len(profile)-1):
        for j in range(seg):
            k=i*seg+j; q=i*seg+(j+1)%seg
            faces.append((k,q,q+seg,k+seg))
    mesh=bpy.data.meshes.new("Glass envelope"); mesh.from_pydata(verts,[],faces); mesh.update()
    o=bpy.data.objects.new("Glass envelope",mesh); bpy.context.collection.objects.link(o)
    mesh.materials.append(glass)
    for poly in mesh.polygons: poly.use_smooth=True
    for z in (h*.30,h*.72):
        cylinder("Mica support",r*.72,h*.018,z,mica)
    count=2 if kind=="dual" else 1
    for j in range(count):
        x=(j-(count-1)/2)*r*.68
        pr=r*(.28 if count==2 else .53)
        cylinder("Anode plate",pr,h*.31,h*.51,nickel,(x,0),r*.04)
        for z in (h*.34,h*.68):
            tube("Electrode rim",[(x+pr*math.cos(i*math.tau/48),pr*math.sin(i*math.tau/48),z)
                                   for i in range(48)],r*.025,nickel,True)
        # Exposed heater loop below the anode.
        offset=(bias-.5)*pr*.55
        tube("Heater filament",[(x-pr*.5,offset,h*.24),(x-pr*.5,offset,h*.34),
                                (x+pr*.5,offset,h*.34),(x+pr*.5,offset,h*.24)],
             r*.045,heater)
        for dx in (-pr*.72,pr*.72):
            tube("Support rod",[(x+dx,0,base),(x+dx,0,h*.76)],r*.035,nickel)
        if kind in ("pentode","beam"):
            for k in range(9):
                tube("Grid wire",[(x+pr*1.08*math.cos(i*math.tau/48),
                                   pr*1.08*math.sin(i*math.tau/48),h*(.35+k*.037))
                                  for i in range(48)],r*.012,gold,True)
    # A subtle getter flash on the upper glass.
    cylinder("Getter cap",r*.37,h*.012,h*.84,nickel,bevel=r*.02)
    text(model,(0,-r*.91,h*.75),r*.29,ink)
    box("Studio floor",(0,0,-base*.72),(2,2,.003),floor)
    def aim(o,pt):
        o.rotation_euler=(Vector(pt)-o.location).to_track_quat("-Z","Y").to_euler()
    def light(name,loc,power,col,size,sy):
        d=bpy.data.lights.new(name,"AREA"); d.shape="RECTANGLE"
        d.size=size; d.size_y=sy; d.energy=power; d.color=col
        o=bpy.data.objects.new(name,d); bpy.context.collection.objects.link(o)
        o.location=loc; aim(o,(0,0,h*.45))
    light("Cool strip",(-.10,-.06,.14),3,(.66,.80,1),.025,.15)
    light("Warm strip",(.09,.04,.13),2,(1,.64,.34),.025,.13)
    light("Front softbox",(0,-.12,.12),1,(1,.94,.84),.09,.10)
    bpy.ops.object.camera_add(location=(.12,-.19,h*.95))
    cam=bpy.context.object; aim(cam,(0,0,h*.43)); cam.data.type="ORTHO"
    cam.data.ortho_scale=h*1.65
    s=bpy.context.scene; s.camera=cam; s.render.engine="CYCLES"
    s.cycles.samples=40; s.cycles.use_denoising=True
    s.render.resolution_x=850; s.render.resolution_y=1000; s.render.resolution_percentage=100
    s.view_settings.view_transform="AgX"; s.view_settings.exposure=-0.6
    s["mibox_valve_parameters"]=json.dumps(dict(family=family,model=model,drive=drive,bias=bias,tone=tone))
    s["visualization_note"]="Illustrative tube construction and glow; not a circuit simulation."
    s.render.filepath=str(OUT/(name+".png"))
    bpy.context.preferences.filepaths.save_version=0
    bpy.ops.wm.save_as_mainfile(filepath=str(OUT/(name+".blend")))
    if "--no-render" not in sys.argv: bpy.ops.render.render(write_still=True)

manifest={}
for family,models in MODELS.items():
    for model in models:
        name=family.title()+"_"+model
        p=dict(family=family,model=model,drive=.35,bias=.5,tone=.5)
        manifest[name]=p
        build(family,model,.35,.5,.5,name)
for name,drive,bias,tone in [("12AX7_Clean",.05,.5,.5),("12AX7_Hot",.95,.5,.5),
                            ("12AX7_Cold_Bias",.65,.12,.5),("12AX7_Warm_Bias",.65,.85,.5),
                            ("12AX7_Dark",.5,.5,.1),("12AX7_Bright",.5,.5,.9)]:
    manifest[name]=dict(family="valve",model="12AX7",drive=drive,bias=bias,tone=tone)
    build("valve","12AX7",drive,bias,tone,name)
(OUT/"parameters.json").write_text(json.dumps(manifest,indent=2),encoding="utf-8")
