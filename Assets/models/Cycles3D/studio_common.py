"""Shared Blender 5.3.1 Cycles OptiX studio library for MiBoX 3D hardware.

All shaders are created via explicit node type names (`ShaderNodeBsdfPrincipled`,
etc.) after clearing default localized node trees so Ukrainian/non-English
Blender builds never raise KeyError.
"""
from __future__ import annotations

import math
from pathlib import Path
from typing import Iterable, Sequence

import bpy
import bmesh
from bpy_extras.object_utils import world_to_camera_view
from mathutils import Euler, Matrix, Vector

THEMES = ("ivory", "charcoal", "metal", "darkMetal", "whiteMonster", "user")


# ---------------------------------------------------------------------------
# Cycles / OptiX / Color Management
# ---------------------------------------------------------------------------
def clear_scene() -> None:
    bpy.ops.wm.read_factory_settings(use_empty=True)


def setup_cycles_optix(
    scene: bpy.types.Scene,
    width: int = 768,
    height: int = 432,
    samples: int = 96,
    transparent: bool = True,
    exposure: float = 0.0,
    look: str | None = "AgX - Medium High Contrast",
) -> None:
    scene.render.engine = "CYCLES"
    prefs = bpy.context.preferences.addons["cycles"].preferences
    prefs.compute_device_type = "OPTIX"
    prefs.refresh_devices()
    use_optix = False
    for dev in prefs.devices:
        is_optix = (dev.type == "OPTIX")
        dev.use = is_optix
        if is_optix:
            use_optix = True
    if not use_optix:
        prefs.compute_device_type = "CUDA"
        prefs.refresh_devices()
        for dev in prefs.devices:
            dev.use = (dev.type == "CUDA")
    scene.cycles.device = "GPU"

    scene.cycles.samples = int(samples)
    scene.cycles.use_adaptive_sampling = True
    scene.cycles.adaptive_threshold = 0.015
    scene.cycles.use_denoising = True
    try:
        scene.cycles.denoiser = "OPTIX" if use_optix else "OPENIMAGEDENOISE"
    except Exception:
        pass
    try:
        scene.cycles.denoising_input_passes = "RGB_ALBEDO_NORMAL"
    except Exception:
        pass

    scene.cycles.max_bounces = 10
    scene.cycles.diffuse_bounces = 4
    scene.cycles.glossy_bounces = 6
    scene.cycles.transmission_bounces = 10
    scene.cycles.transparent_max_bounces = 12
    scene.cycles.sample_clamp_indirect = 10.0

    scene.render.resolution_x = int(width)
    scene.render.resolution_y = int(height)
    scene.render.resolution_percentage = 100
    scene.render.film_transparent = transparent
    scene.render.image_settings.file_format = "PNG"
    scene.render.image_settings.color_mode = "RGBA" if transparent else "RGB"
    scene.render.image_settings.color_depth = "8"
    scene.render.image_settings.compression = 15

    scene.view_settings.view_transform = "AgX"
    if look:
        try:
            scene.view_settings.look = look
        except Exception:
            scene.view_settings.look = "None"
    else:
        scene.view_settings.look = "None"
    scene.view_settings.exposure = float(exposure)
    scene.view_settings.gamma = 1.0


def set_world_studio_gradient(
    scene: bpy.types.Scene,
    low_col=(0.06, 0.065, 0.08, 1.0),
    high_col=(0.24, 0.26, 0.30, 1.0),
    strength: float = 0.9,
) -> bpy.types.World:
    world = bpy.data.worlds.get("StudioWorld") or bpy.data.worlds.new("StudioWorld")
    scene.world = world
    if world.node_tree is None:
        world.use_nodes = True
    nt = world.node_tree
    nt.nodes.clear()
    out = nt.nodes.new("ShaderNodeOutputWorld")
    bg = nt.nodes.new("ShaderNodeBackground")
    bg.inputs["Strength"].default_value = float(strength)
    ramp = nt.nodes.new("ShaderNodeValToRGB")
    ramp.color_ramp.elements[0].position = 0.0
    ramp.color_ramp.elements[0].color = low_col
    ramp.color_ramp.elements[1].position = 0.72
    ramp.color_ramp.elements[1].color = high_col
    tex = nt.nodes.new("ShaderNodeTexCoord")
    sep = nt.nodes.new("ShaderNodeSeparateXYZ")
    mapr = nt.nodes.new("ShaderNodeMapRange")
    mapr.inputs["From Min"].default_value = -0.25
    mapr.inputs["From Max"].default_value = 0.95
    nt.links.new(tex.outputs["Generated"], sep.inputs["Vector"])
    nt.links.new(sep.outputs["Z"], mapr.inputs["Value"])
    nt.links.new(mapr.outputs["Result"], ramp.inputs["Fac"])
    nt.links.new(ramp.outputs["Color"], bg.inputs["Color"])
    nt.links.new(bg.outputs["Background"], out.inputs["Surface"])
    return world


def point_at(obj: bpy.types.Object, target: Sequence[float]) -> None:
    direction = Vector(target) - obj.location
    obj.rotation_euler = direction.to_track_quat("-Z", "Y").to_euler()


def create_collection(name: str) -> bpy.types.Collection:
    col = bpy.data.collections.get(name)
    if col is None:
        col = bpy.data.collections.new(name)
        bpy.context.scene.collection.children.link(col)
    return col


def link_obj(obj: bpy.types.Object, col: bpy.types.Collection | None = None) -> bpy.types.Object:
    target = col or bpy.context.scene.collection
    if obj.name not in target.objects:
        target.objects.link(obj)
    for c in list(obj.users_collection):
        if c != target:
            c.objects.unlink(obj)
    return obj


# ---------------------------------------------------------------------------
# Studio Lighting Rig & Ground Shadow Catcher
# ---------------------------------------------------------------------------
def add_area_light(
    name: str,
    location: Sequence[float],
    target: Sequence[float],
    energy: float,
    size_x: float,
    size_y: float,
    color=(1.0, 0.985, 0.96),
    spread_deg: float = 95.0,
    col: bpy.types.Collection | None = None,
    glossy: bool = True,
    cast_shadow: bool = True,
) -> bpy.types.Object:
    ldata = bpy.data.lights.new(name, type="AREA")
    ldata.shape = "RECTANGLE"
    ldata.size = float(size_x)
    ldata.size_y = float(size_y)
    ldata.energy = float(energy)
    ldata.color = color
    if hasattr(ldata, "spread"):
        ldata.spread = math.radians(spread_deg)
    if hasattr(ldata, "use_shadow"):
        ldata.use_shadow = bool(cast_shadow)
    lobj = bpy.data.objects.new(name, ldata)
    lobj.location = Vector(location)
    point_at(lobj, target)
    lobj.visible_glossy = glossy
    lobj.visible_shadow = bool(cast_shadow)
    return link_obj(lobj, col)


def add_reflection_card(
    name: str,
    location: Sequence[float],
    target: Sequence[float],
    width: float,
    height: float,
    strength: float = 3.0,
    color=(1.0, 1.0, 1.0),
    col: bpy.types.Collection | None = None,
) -> bpy.types.Object:
    mesh = bpy.data.meshes.new(name)
    bm = bmesh.new()
    bmesh.ops.create_grid(bm, x_segments=1, y_segments=1, size=0.5)
    for v in bm.verts:
        v.co.x *= width
        v.co.y *= height
    bm.to_mesh(mesh)
    bm.free()
    obj = bpy.data.objects.new(name, mesh)
    obj.location = Vector(location)
    point_at(obj, target)
    obj.visible_camera = False
    obj.visible_diffuse = False
    obj.visible_shadow = False
    obj.visible_glossy = True
    obj.visible_transmission = True

    mat = bpy.data.materials.new(f"Mat_{name}")
    nt = _ensure_nodes(mat)
    out = nt.nodes.new("ShaderNodeOutputMaterial")
    em = nt.nodes.new("ShaderNodeEmission")
    em.inputs["Color"].default_value = (*color, 1.0)
    em.inputs["Strength"].default_value = float(strength)
    nt.links.new(em.outputs["Emission"], out.inputs["Surface"])
    obj.data.materials.append(mat)
    return link_obj(obj, col)


def setup_studio_rig(
    target=(0.0, 0.0, 0.04),
    scale: float = 1.0,
    key_mult: float = 1.0,
    col: bpy.types.Collection | None = None,
) -> dict[str, bpy.types.Object]:
    sc = float(scale)
    t = Vector(target)
    rig_col = col or create_collection("StudioRig")
    rig = {}

    # SINGLE shadow-casting upper-front-left studio key softbox -> crisp, physically
    # believable directional shadow falling cleanly back-right!
    rig["key"] = add_area_light(
        "KeySoftbox",
        t + Vector((-0.62 * sc, -0.46 * sc, 0.92 * sc)),
        t,
        energy=7.2 * sc * sc * key_mult,
        size_x=0.44 * sc,
        size_y=0.34 * sc,
        color=(1.0, 0.980, 0.945),
        spread_deg=68.0,
        col=rig_col,
        cast_shadow=True,
    )
    # Cool rear-right rim strip separates silhouettes (cast_shadow=False -> zero double shadows!)
    rig["rim"] = add_area_light(
        "RimStrip",
        t + Vector((0.68 * sc, 0.52 * sc, 0.44 * sc)),
        t,
        energy=4.6 * sc * sc * key_mult,
        size_x=0.78 * sc,
        size_y=0.14 * sc,
        color=(0.82, 0.91, 1.0),
        spread_deg=60.0,
        col=rig_col,
        cast_shadow=False,
    )
    # Gentle broad front-right fill bounce (zero competing floor shadow!)
    rig["fill"] = add_area_light(
        "FillBounce",
        t + Vector((0.62 * sc, -0.68 * sc, 0.36 * sc)),
        t,
        energy=1.35 * sc * sc * key_mult,
        size_x=0.85 * sc,
        size_y=0.52 * sc,
        color=(0.91, 0.95, 1.0),
        spread_deg=105.0,
        col=rig_col,
        cast_shadow=False,
    )
    # Low warm bounce strip to kick metallic bottom bevels & feet (zero competing shadow!)
    rig["kick"] = add_area_light(
        "FrontKick",
        t + Vector((-0.25 * sc, -0.82 * sc, 0.16 * sc)),
        t,
        energy=0.85 * sc * sc * key_mult,
        size_x=0.80 * sc,
        size_y=0.12 * sc,
        color=(1.0, 0.96, 0.90),
        spread_deg=85.0,
        col=rig_col,
        cast_shadow=False,
    )

    # Invisible glossy studio softbox reflection strips for chrome, glass & vinyl bow-tie
    rig["card_left"] = add_reflection_card(
        "CardLeft", t + Vector((-0.55 * sc, -0.18 * sc, 0.48 * sc)), t,
        0.10 * sc, 0.72 * sc, strength=2.6, color=(1.0, 0.97, 0.93), col=rig_col,
    )
    rig["card_right"] = add_reflection_card(
        "CardRight", t + Vector((0.52 * sc, 0.25 * sc, 0.42 * sc)), t,
        0.09 * sc, 0.72 * sc, strength=2.2, color=(0.88, 0.94, 1.0), col=rig_col,
    )
    rig["card_top"] = add_reflection_card(
        "CardTop", t + Vector((0.02 * sc, 0.08 * sc, 0.72 * sc)), t,
        0.65 * sc, 0.18 * sc, strength=1.4, color=(1.0, 1.0, 1.0), col=rig_col,
    )

    # Ground shadow-catcher plane at Z = 0.0
    bpy.ops.mesh.primitive_plane_add(size=4.0 * sc, location=(0.0, 0.0, 0.0))
    ground = bpy.context.active_object
    ground.name = "StudioGround"
    ground.is_shadow_catcher = True
    gmat = bpy.data.materials.new("Mat_ShadowCatcher")
    gnt = _ensure_nodes(gmat)
    gout = gnt.nodes.new("ShaderNodeOutputMaterial")
    gbsdf = gnt.nodes.new("ShaderNodeBsdfPrincipled")
    gbsdf.inputs["Base Color"].default_value = (0.85, 0.85, 0.86, 1.0)
    gbsdf.inputs["Roughness"].default_value = 0.85
    gnt.links.new(gbsdf.outputs["BSDF"], gout.inputs["Surface"])
    ground.data.materials.append(gmat)
    rig["ground"] = link_obj(ground, rig_col)
    return rig


def setup_camera(
    name: str,
    location: Sequence[float],
    target: Sequence[float],
    lens_mm: float = 80.0,
    col: bpy.types.Collection | None = None,
) -> bpy.types.Object:
    cdata = bpy.data.cameras.new(name)
    cdata.lens = float(lens_mm)
    cdata.sensor_width = 36.0
    cdata.clip_start = 0.005
    cdata.clip_end = 50.0
    cobj = bpy.data.objects.new(name, cdata)
    cobj.location = Vector(location)
    point_at(cobj, target)
    link_obj(cobj, col or create_collection("StudioRig"))
    bpy.context.scene.camera = cobj
    bpy.context.view_layer.update()
    return cobj


def world_to_uv(scene: bpy.types.Scene, cam: bpy.types.Object, pt: Sequence[float]) -> tuple[float, float]:
    co = world_to_camera_view(scene, cam, Vector(pt))
    return (float(co.x), float(1.0 - co.y))


# ---------------------------------------------------------------------------
# Shader Helpers (Localization-Safe)
# ---------------------------------------------------------------------------
def _ensure_nodes(mat: bpy.types.Material) -> bpy.types.NodeTree:
    if mat.node_tree is None:
        mat.use_nodes = True
    nt = mat.node_tree
    nt.nodes.clear()
    return nt


def set_bsdf_input(bsdf: bpy.types.Node, name: str, val) -> None:
    inp = bsdf.inputs.get(name)
    if inp is not None:
        inp.default_value = val


def make_pbr_mat(
    name: str,
    base_color=(0.5, 0.5, 0.5, 1.0),
    metallic: float = 0.0,
    roughness: float = 0.4,
    coat_weight: float = 0.0,
    coat_roughness: float = 0.08,
    anisotropic: float = 0.0,
    aniso_rot: float = 0.0,
    bump_scale: float = 0.0,
    bump_strength: float = 0.0,
    noise_rough_var: float = 0.0,
    brush_axis: tuple[float, float, float] | None = None,
    emission_color=None,
    emission_strength: float = 0.0,
    transmission: float = 0.0,
    ior: float = 1.45,
    thin_wall: bool = False,
    specular: float = 0.5,
    ao_strength: float = 0.38,
    ao_dist: float = 0.025,
) -> bpy.types.Material:
    mat = bpy.data.materials.new(name)
    nt = _ensure_nodes(mat)
    out = nt.nodes.new("ShaderNodeOutputMaterial")
    bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
    nt.links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])

    if ao_strength > 0.001 and transmission < 0.1 and emission_strength <= 0.0:
        ao = nt.nodes.new("ShaderNodeAmbientOcclusion")
        ao.samples = 4
        ao.inputs["Distance"].default_value = float(ao_dist)
        ao.inputs["Color"].default_value = (*base_color[:3], 1.0)
        mix_ao = nt.nodes.new("ShaderNodeMix")
        mix_ao.data_type = "RGBA"
        mix_ao.blend_type = "MULTIPLY"
        mix_ao.inputs["Factor"].default_value = float(ao_strength)
        mix_ao.inputs["A"].default_value = (*base_color[:3], 1.0)
        nt.links.new(ao.outputs["AO"], mix_ao.inputs["B"])
        nt.links.new(mix_ao.outputs["Result"], bsdf.inputs["Base Color"])
    else:
        set_bsdf_input(bsdf, "Base Color", (*base_color[:3], 1.0))
    set_bsdf_input(bsdf, "Metallic", float(metallic))
    set_bsdf_input(bsdf, "Roughness", float(roughness))
    set_bsdf_input(bsdf, "IOR", float(ior))
    set_bsdf_input(bsdf, "Specular IOR Level", float(specular))
    set_bsdf_input(bsdf, "Coat Weight", float(coat_weight))
    set_bsdf_input(bsdf, "Coat Roughness", float(coat_roughness))
    set_bsdf_input(bsdf, "Anisotropic", float(anisotropic))
    set_bsdf_input(bsdf, "Anisotropic Rotation", float(aniso_rot))
    set_bsdf_input(bsdf, "Transmission Weight", float(transmission))
    set_bsdf_input(bsdf, "Thin Wall", bool(thin_wall))
    if emission_color is not None and emission_strength > 0.0:
        set_bsdf_input(bsdf, "Emission Color", (*emission_color[:3], 1.0))
        set_bsdf_input(bsdf, "Emission Strength", float(emission_strength))

    if bump_scale > 0.0 and (bump_strength > 0.0 or noise_rough_var > 0.0):
        tc = nt.nodes.new("ShaderNodeTexCoord")
        mp = nt.nodes.new("ShaderNodeMapping")
        if brush_axis is not None:
            mp.inputs["Scale"].default_value = brush_axis
        nt.links.new(tc.outputs["Object"], mp.inputs["Vector"])

        noise = nt.nodes.new("ShaderNodeTexNoise")
        noise.inputs["Scale"].default_value = float(bump_scale)
        noise.inputs["Detail"].default_value = 6.0
        noise.inputs["Roughness"].default_value = 0.58
        nt.links.new(mp.outputs["Vector"], noise.inputs["Vector"])

        if bump_strength > 0.0:
            bump = nt.nodes.new("ShaderNodeBump")
            bump.inputs["Strength"].default_value = float(bump_strength)
            bump.inputs["Distance"].default_value = 0.0004
            nt.links.new(noise.outputs["Fac"], bump.inputs["Height"])
            nt.links.new(bump.outputs["Normal"], bsdf.inputs["Normal"])

        if noise_rough_var > 0.0:
            mr = nt.nodes.new("ShaderNodeMapRange")
            mr.inputs["From Min"].default_value = 0.25
            mr.inputs["From Max"].default_value = 0.75
            mr.inputs["To Min"].default_value = max(0.02, roughness - noise_rough_var)
            mr.inputs["To Max"].default_value = min(0.98, roughness + noise_rough_var)
            nt.links.new(noise.outputs["Fac"], mr.inputs["Value"])
            nt.links.new(mr.outputs["Result"], bsdf.inputs["Roughness"])

    return mat


def make_walnut_mat(name: str, tone: float = 1.0) -> bpy.types.Material:
    mat = bpy.data.materials.new(name)
    nt = _ensure_nodes(mat)
    out = nt.nodes.new("ShaderNodeOutputMaterial")
    bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
    nt.links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])

    tc = nt.nodes.new("ShaderNodeTexCoord")
    mp = nt.nodes.new("ShaderNodeMapping")
    mp.inputs["Scale"].default_value = (1.6, 2.4, 18.0)
    nt.links.new(tc.outputs["Object"], mp.inputs["Vector"])

    wave = nt.nodes.new("ShaderNodeTexWave")
    wave.wave_type = "BANDS"
    wave.bands_direction = "Z"
    wave.inputs["Scale"].default_value = 2.0
    wave.inputs["Distortion"].default_value = 2.6
    wave.inputs["Detail"].default_value = 3.0
    wave.inputs["Detail Scale"].default_value = 1.4
    nt.links.new(mp.outputs["Vector"], wave.inputs["Vector"])

    ramp = nt.nodes.new("ShaderNodeValToRGB")
    ramp.color_ramp.elements[0].position = 0.15
    ramp.color_ramp.elements[0].color = (0.048 * tone, 0.024 * tone, 0.012 * tone, 1.0)
    ramp.color_ramp.elements[1].position = 0.88
    ramp.color_ramp.elements[1].color = (0.105 * tone, 0.052 * tone, 0.024 * tone, 1.0)
    nt.links.new(wave.outputs["Fac"], ramp.inputs["Fac"])

    ao = nt.nodes.new("ShaderNodeAmbientOcclusion")
    ao.samples = 4
    ao.inputs["Distance"].default_value = 0.032
    mix_ao = nt.nodes.new("ShaderNodeMix")
    mix_ao.data_type = "RGBA"
    mix_ao.blend_type = "MULTIPLY"
    mix_ao.inputs["Factor"].default_value = 0.44
    nt.links.new(ramp.outputs["Color"], mix_ao.inputs["A"])
    nt.links.new(ao.outputs["AO"], mix_ao.inputs["B"])
    nt.links.new(mix_ao.outputs["Result"], bsdf.inputs["Base Color"])

    mr = nt.nodes.new("ShaderNodeMapRange")
    mr.inputs["To Min"].default_value = 0.24
    mr.inputs["To Max"].default_value = 0.44
    nt.links.new(wave.outputs["Fac"], mr.inputs["Value"])
    nt.links.new(mr.outputs["Result"], bsdf.inputs["Roughness"])

    bump = nt.nodes.new("ShaderNodeBump")
    bump.inputs["Strength"].default_value = 0.055
    bump.inputs["Distance"].default_value = 0.0005
    nt.links.new(wave.outputs["Fac"], bump.inputs["Height"])
    nt.links.new(bump.outputs["Normal"], bsdf.inputs["Normal"])

    set_bsdf_input(bsdf, "Coat Weight", 0.35)
    set_bsdf_input(bsdf, "Coat Roughness", 0.18)
    return mat


def make_coiled_tape_mat(name: str, base_rgb=(0.14, 0.055, 0.026)) -> bpy.types.Material:
    """Multi-layer coiled magnetic oxide tape pancake with 160 fine radial
    micro-grooves and authentic anisotropic sheen."""
    mat = bpy.data.materials.new(name)
    nt = _ensure_nodes(mat)
    out = nt.nodes.new("ShaderNodeOutputMaterial")
    bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
    nt.links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])

    set_bsdf_input(bsdf, "Metallic", 0.22)
    set_bsdf_input(bsdf, "Coat Weight", 0.30)
    set_bsdf_input(bsdf, "Coat Roughness", 0.16)
    set_bsdf_input(bsdf, "Anisotropic", 0.82)
    set_bsdf_input(bsdf, "Anisotropic Rotation", 0.25)

    tang = nt.nodes.new("ShaderNodeTangent")
    tang.direction_type = "RADIAL"
    tang.axis = "Z"
    nt.links.new(tang.outputs["Tangent"], bsdf.inputs["Tangent"])

    tc = nt.nodes.new("ShaderNodeTexCoord")
    rings = nt.nodes.new("ShaderNodeTexWave")
    rings.wave_type = "RINGS"
    rings.rings_direction = "Z"
    rings.inputs["Scale"].default_value = 160.0
    rings.inputs["Distortion"].default_value = 0.08
    rings.inputs["Detail"].default_value = 2.0
    nt.links.new(tc.outputs["Object"], rings.inputs["Vector"])

    # Slight oxide color band variation across the coiled pancake
    col_ramp = nt.nodes.new("ShaderNodeValToRGB")
    col_ramp.color_ramp.elements[0].position = 0.2
    col_ramp.color_ramp.elements[0].color = (base_rgb[0] * 0.68, base_rgb[1] * 0.68, base_rgb[2] * 0.68, 1.0)
    col_ramp.color_ramp.elements[1].position = 0.85
    col_ramp.color_ramp.elements[1].color = (base_rgb[0] * 1.18, base_rgb[1] * 1.18, base_rgb[2] * 1.18, 1.0)
    nt.links.new(rings.outputs["Fac"], col_ramp.inputs["Fac"])

    ao = nt.nodes.new("ShaderNodeAmbientOcclusion")
    ao.samples = 4
    ao.inputs["Distance"].default_value = 0.018
    mix_ao = nt.nodes.new("ShaderNodeMix")
    mix_ao.data_type = "RGBA"
    mix_ao.blend_type = "MULTIPLY"
    mix_ao.inputs["Factor"].default_value = 0.55
    nt.links.new(col_ramp.outputs["Color"], mix_ao.inputs["A"])
    nt.links.new(ao.outputs["AO"], mix_ao.inputs["B"])
    nt.links.new(mix_ao.outputs["Result"], bsdf.inputs["Base Color"])

    mr = nt.nodes.new("ShaderNodeMapRange")
    mr.inputs["To Min"].default_value = 0.30
    mr.inputs["To Max"].default_value = 0.46
    nt.links.new(rings.outputs["Fac"], mr.inputs["Value"])
    nt.links.new(mr.outputs["Result"], bsdf.inputs["Roughness"])

    bump = nt.nodes.new("ShaderNodeBump")
    bump.inputs["Strength"].default_value = 0.09
    bump.inputs["Distance"].default_value = 0.00018
    nt.links.new(rings.outputs["Fac"], bump.inputs["Height"])
    nt.links.new(bump.outputs["Normal"], bsdf.inputs["Normal"])
    return mat


def make_lathe_metal_mat(
    name: str,
    base_rgb=(0.80, 0.82, 0.85),
    roughness: float = 0.22,
    ring_scale: float = 220.0,
    bump_strength: float = 0.032,
    ao_strength: float = 0.40,
) -> bpy.types.Material:
    """Radial lathe-turned anisotropic brushed aluminum/steel shader for NAB reels,
    platters, and machined hubs."""
    mat = bpy.data.materials.new(name)
    nt = _ensure_nodes(mat)
    out = nt.nodes.new("ShaderNodeOutputMaterial")
    bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
    nt.links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])

    set_bsdf_input(bsdf, "Metallic", 1.0)
    set_bsdf_input(bsdf, "Anisotropic", 0.82)
    set_bsdf_input(bsdf, "Anisotropic Rotation", 0.25)

    tang = nt.nodes.new("ShaderNodeTangent")
    tang.direction_type = "RADIAL"
    tang.axis = "Z"
    nt.links.new(tang.outputs["Tangent"], bsdf.inputs["Tangent"])

    ao = nt.nodes.new("ShaderNodeAmbientOcclusion")
    ao.samples = 4
    ao.inputs["Distance"].default_value = 0.022
    mix_ao = nt.nodes.new("ShaderNodeMix")
    mix_ao.data_type = "RGBA"
    mix_ao.blend_type = "MULTIPLY"
    mix_ao.inputs["Factor"].default_value = float(ao_strength)
    mix_ao.inputs["A"].default_value = (*base_rgb[:3], 1.0)
    nt.links.new(ao.outputs["AO"], mix_ao.inputs["B"])
    nt.links.new(mix_ao.outputs["Result"], bsdf.inputs["Base Color"])

    tc = nt.nodes.new("ShaderNodeTexCoord")
    rings = nt.nodes.new("ShaderNodeTexWave")
    rings.wave_type = "RINGS"
    rings.rings_direction = "Z"
    rings.inputs["Scale"].default_value = float(ring_scale)
    rings.inputs["Distortion"].default_value = 0.04
    rings.inputs["Detail"].default_value = 3.0
    nt.links.new(tc.outputs["Object"], rings.inputs["Vector"])

    mr = nt.nodes.new("ShaderNodeMapRange")
    mr.inputs["To Min"].default_value = max(0.06, roughness - 0.045)
    mr.inputs["To Max"].default_value = min(0.75, roughness + 0.055)
    nt.links.new(rings.outputs["Fac"], mr.inputs["Value"])
    nt.links.new(mr.outputs["Result"], bsdf.inputs["Roughness"])

    bump = nt.nodes.new("ShaderNodeBump")
    bump.inputs["Strength"].default_value = float(bump_strength)
    bump.inputs["Distance"].default_value = 0.00014
    nt.links.new(rings.outputs["Fac"], bump.inputs["Height"])
    nt.links.new(bump.outputs["Normal"], bsdf.inputs["Normal"])
    return mat


def make_radial_groove_mat(
    name: str,
    base_color=(0.015, 0.015, 0.018, 1.0),
    roughness: float = 0.24,
    metallic: float = 0.0,
    groove_scale: float = 420.0,
    groove_strength: float = 0.14,
    coat_weight: float = 0.55,
    coat_roughness: float = 0.08,
    anisotropic: float = 0.72,
    wear: float = 0.0,
) -> bpy.types.Material:
    mat = bpy.data.materials.new(name)
    nt = _ensure_nodes(mat)
    out = nt.nodes.new("ShaderNodeOutputMaterial")
    bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
    nt.links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])

    set_bsdf_input(bsdf, "Base Color", (*base_color[:3], 1.0))
    set_bsdf_input(bsdf, "Metallic", float(metallic))
    set_bsdf_input(bsdf, "Coat Weight", float(coat_weight))
    set_bsdf_input(bsdf, "Coat Roughness", float(coat_roughness))
    set_bsdf_input(bsdf, "Anisotropic", float(anisotropic))
    set_bsdf_input(bsdf, "Anisotropic Rotation", 0.25)

    # Radial Z tangent for authentic bow-tie turntable specular highlights!
    tang = nt.nodes.new("ShaderNodeTangent")
    tang.direction_type = "RADIAL"
    tang.axis = "Z"
    nt.links.new(tang.outputs["Tangent"], bsdf.inputs["Tangent"])

    tc = nt.nodes.new("ShaderNodeTexCoord")
    wave = nt.nodes.new("ShaderNodeTexWave")
    wave.wave_type = "RINGS"
    wave.rings_direction = "Z"
    wave.inputs["Scale"].default_value = float(groove_scale)
    wave.inputs["Distortion"].default_value = 0.15
    wave.inputs["Detail"].default_value = 2.0
    nt.links.new(tc.outputs["Object"], wave.inputs["Vector"])

    # Subtle razor-fine micro-grooves + gentle track-band sheen (zero ocean ripples!)
    band = nt.nodes.new("ShaderNodeTexWave")
    band.wave_type = "RINGS"
    band.rings_direction = "Z"
    band.inputs["Scale"].default_value = 42.0
    band.inputs["Distortion"].default_value = 0.0
    nt.links.new(tc.outputs["Object"], band.inputs["Vector"])

    mr = nt.nodes.new("ShaderNodeMapRange")
    mr.inputs["To Min"].default_value = max(0.05, roughness - 0.018)
    mr.inputs["To Max"].default_value = min(0.82, roughness + 0.022 + wear * 0.16)
    nt.links.new(band.outputs["Fac"], mr.inputs["Value"])

    if wear > 0.01:
        nwear = nt.nodes.new("ShaderNodeTexNoise")
        nwear.inputs["Scale"].default_value = 55.0
        nwear.inputs["Detail"].default_value = 6.0
        nt.links.new(tc.outputs["Object"], nwear.inputs["Vector"])
        mix_r = nt.nodes.new("ShaderNodeMix")
        mix_r.data_type = "FLOAT"
        mix_r.inputs["Factor"].default_value = min(0.50, wear * 0.65)
        nt.links.new(mr.outputs["Result"], mix_r.inputs["A"])
        nt.links.new(nwear.outputs["Fac"], mix_r.inputs["B"])
        nt.links.new(mix_r.outputs["Result"], bsdf.inputs["Roughness"])
    else:
        nt.links.new(mr.outputs["Result"], bsdf.inputs["Roughness"])

    bump = nt.nodes.new("ShaderNodeBump")
    bump.inputs["Strength"].default_value = float(min(groove_strength, 0.045))
    bump.inputs["Distance"].default_value = 0.00012
    nt.links.new(wave.outputs["Fac"], bump.inputs["Height"])
    nt.links.new(bump.outputs["Normal"], bsdf.inputs["Normal"])
    return mat


def make_tube_glass_mat(name: str, tint=(0.94, 0.96, 1.0), smoked: bool = False) -> bpy.types.Material:
    mat = bpy.data.materials.new(name)
    nt = _ensure_nodes(mat)
    out = nt.nodes.new("ShaderNodeOutputMaterial")
    bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
    set_bsdf_input(bsdf, "Base Color", (*tint, 1.0))
    set_bsdf_input(bsdf, "Roughness", 0.025)
    set_bsdf_input(bsdf, "IOR", 1.47)
    set_bsdf_input(bsdf, "Transmission Weight", 0.96)
    set_bsdf_input(bsdf, "Thin Wall", True)
    set_bsdf_input(bsdf, "Specular IOR Level", 0.65)
    set_bsdf_input(bsdf, "Coat Weight", 0.25)
    set_bsdf_input(bsdf, "Coat Roughness", 0.015)

    if smoked:
        # Subtle chrome getter flashing near the dome top (+Z)
        tc = nt.nodes.new("ShaderNodeTexCoord")
        sep = nt.nodes.new("ShaderNodeSeparateXYZ")
        ramp = nt.nodes.new("ShaderNodeValToRGB")
        ramp.color_ramp.elements[0].position = 0.72
        ramp.color_ramp.elements[0].color = (0.0, 0.0, 0.0, 1.0)
        ramp.color_ramp.elements[1].position = 0.94
        ramp.color_ramp.elements[1].color = (0.82, 0.82, 0.82, 1.0)
        nt.links.new(tc.outputs["Generated"], sep.inputs["Vector"])
        nt.links.new(sep.outputs["Z"], ramp.inputs["Fac"])
        nt.links.new(ramp.outputs["Color"], bsdf.inputs["Metallic"])

    nt.links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])
    return mat


def make_theme_materials(theme: str) -> dict[str, bpy.types.Material]:
    """Return harmonized physically calibrated materials for each MiBoX theme."""
    if theme == "ivory":
        return {
            "body": make_pbr_mat(f"{theme}_body", (0.76, 0.69, 0.56), 0.0, 0.28, coat_weight=0.32, coat_roughness=0.14, bump_scale=280, bump_strength=0.025, noise_rough_var=0.03),
            "sub": make_pbr_mat(f"{theme}_sub", (0.58, 0.51, 0.39), 0.0, 0.36, bump_scale=240, bump_strength=0.03),
            "trim": make_walnut_mat(f"{theme}_walnut", 1.10),
            "accent": make_pbr_mat(f"{theme}_brass", (0.78, 0.61, 0.32), 1.0, 0.22, anisotropic=0.65, bump_scale=320, bump_strength=0.03, brush_axis=(12, 1, 1)),
            "collar": make_pbr_mat(f"{theme}_collar", (0.74, 0.60, 0.36), 1.0, 0.20, anisotropic=0.72),
            "dark_hw": make_pbr_mat(f"{theme}_dark_hw", (0.09, 0.08, 0.07), 0.82, 0.34, bump_scale=260, bump_strength=0.03),
            "porcelain": make_pbr_mat(f"{theme}_porcelain", (0.86, 0.82, 0.74), 0.0, 0.20, coat_weight=0.45, coat_roughness=0.08),
        }
    if theme == "charcoal":
        return {
            "body": make_pbr_mat(f"{theme}_body", (0.11, 0.12, 0.14), 0.35, 0.38, bump_scale=340, bump_strength=0.04, noise_rough_var=0.04),
            "sub": make_pbr_mat(f"{theme}_sub", (0.055, 0.06, 0.072), 0.55, 0.44, bump_scale=280, bump_strength=0.04),
            "trim": make_pbr_mat(f"{theme}_trim", (0.18, 0.19, 0.22), 0.88, 0.30, anisotropic=0.65, brush_axis=(1, 14, 1)),
            "accent": make_pbr_mat(f"{theme}_steel", (0.58, 0.60, 0.64), 1.0, 0.26, anisotropic=0.72),
            "collar": make_pbr_mat(f"{theme}_collar", (0.48, 0.50, 0.54), 1.0, 0.24, anisotropic=0.72),
            "dark_hw": make_pbr_mat(f"{theme}_dark_hw", (0.04, 0.044, 0.052), 0.86, 0.30),
            "porcelain": make_pbr_mat(f"{theme}_porcelain", (0.14, 0.145, 0.16), 0.0, 0.24, coat_weight=0.35),
        }
    if theme == "metal":
        return {
            "body": make_pbr_mat(f"{theme}_body", (0.68, 0.70, 0.73), 0.96, 0.24, anisotropic=0.78, bump_scale=420, bump_strength=0.032, brush_axis=(1, 18, 1), noise_rough_var=0.03),
            "sub": make_pbr_mat(f"{theme}_sub", (0.38, 0.40, 0.44), 0.92, 0.30, anisotropic=0.70, brush_axis=(14, 1, 1)),
            "trim": make_pbr_mat(f"{theme}_trim", (0.52, 0.54, 0.58), 0.96, 0.26, anisotropic=0.72),
            "accent": make_pbr_mat(f"{theme}_chrome", (0.90, 0.91, 0.93), 1.0, 0.09),
            "collar": make_pbr_mat(f"{theme}_collar", (0.82, 0.84, 0.87), 1.0, 0.14, anisotropic=0.65),
            "dark_hw": make_pbr_mat(f"{theme}_dark_hw", (0.08, 0.085, 0.095), 0.85, 0.28),
            "porcelain": make_pbr_mat(f"{theme}_porcelain", (0.84, 0.85, 0.88), 0.0, 0.18, coat_weight=0.45),
        }
    if theme == "darkMetal":
        return {
            "body": make_pbr_mat(f"{theme}_body", (0.055, 0.058, 0.070), 0.88, 0.27, anisotropic=0.76, bump_scale=420, bump_strength=0.032, brush_axis=(1, 18, 1), noise_rough_var=0.03),
            "sub": make_pbr_mat(f"{theme}_sub", (0.028, 0.030, 0.038), 0.86, 0.34),
            "trim": make_pbr_mat(f"{theme}_trim", (0.14, 0.15, 0.18), 0.95, 0.20, anisotropic=0.72),
            "accent": make_pbr_mat(f"{theme}_bchrome", (0.48, 0.50, 0.56), 1.0, 0.16),
            "collar": make_pbr_mat(f"{theme}_collar", (0.42, 0.45, 0.52), 1.0, 0.18, anisotropic=0.68),
            "dark_hw": make_pbr_mat(f"{theme}_dark_hw", (0.025, 0.027, 0.034), 0.92, 0.22),
            "porcelain": make_pbr_mat(f"{theme}_porcelain", (0.11, 0.12, 0.145), 0.0, 0.22, coat_weight=0.40),
        }
    if theme == "whiteMonster":
        return {
            "body": make_pbr_mat(f"{theme}_body", (0.84, 0.86, 0.89), 0.0, 0.22, coat_weight=0.42, coat_roughness=0.09, bump_scale=300, bump_strength=0.015),
            "sub": make_pbr_mat(f"{theme}_sub", (0.64, 0.67, 0.72), 0.18, 0.30),
            "trim": make_pbr_mat(f"{theme}_trim", (0.76, 0.79, 0.83), 0.92, 0.18, anisotropic=0.68),
            "accent": make_pbr_mat(f"{theme}_chrome", (0.92, 0.93, 0.95), 1.0, 0.08),
            "collar": make_pbr_mat(f"{theme}_collar", (0.86, 0.88, 0.91), 1.0, 0.12),
            "dark_hw": make_pbr_mat(f"{theme}_dark_hw", (0.12, 0.13, 0.155), 0.82, 0.28),
            "porcelain": make_pbr_mat(f"{theme}_porcelain", (0.92, 0.93, 0.95), 0.0, 0.16, coat_weight=0.50),
        }
    # user: oiled American walnut + antique bronze + vintage brass
    return {
        "body": make_pbr_mat(f"{theme}_body", (0.28, 0.20, 0.125), 0.88, 0.28, anisotropic=0.72, bump_scale=360, bump_strength=0.032, brush_axis=(1, 14, 1)),
        "sub": make_pbr_mat(f"{theme}_sub", (0.14, 0.095, 0.058), 0.82, 0.36),
        "trim": make_walnut_mat(f"{theme}_walnut", 0.95),
        "accent": make_pbr_mat(f"{theme}_brass", (0.76, 0.56, 0.26), 1.0, 0.22, anisotropic=0.72),
        "collar": make_pbr_mat(f"{theme}_collar", (0.68, 0.49, 0.24), 1.0, 0.24, anisotropic=0.70),
        "dark_hw": make_pbr_mat(f"{theme}_dark_hw", (0.06, 0.045, 0.034), 0.82, 0.32),
        "porcelain": make_pbr_mat(f"{theme}_porcelain", (0.80, 0.72, 0.58), 0.0, 0.22, coat_weight=0.38),
    }


def make_shared_mats() -> dict[str, bpy.types.Material]:
    return {
        "chrome": make_pbr_mat("Shared_Chrome", (0.93, 0.94, 0.96), 1.0, 0.075),
        "steel": make_pbr_mat("Shared_Steel", (0.72, 0.74, 0.78), 1.0, 0.21, anisotropic=0.72, bump_scale=420, bump_strength=0.025, brush_axis=(1, 16, 1)),
        "black_metal": make_pbr_mat("Shared_BlackMetal", (0.042, 0.044, 0.050), 0.92, 0.26, anisotropic=0.68, bump_scale=360, bump_strength=0.025),
        "rubber": make_pbr_mat("Shared_Rubber", (0.030, 0.032, 0.036), 0.0, 0.76, bump_scale=520, bump_strength=0.045),
        "bakelite_black": make_pbr_mat("Shared_BakeliteBlk", (0.015, 0.014, 0.013), 0.0, 0.24, coat_weight=0.45, coat_roughness=0.12),
        "bakelite_brown": make_pbr_mat("Shared_BakeliteBrn", (0.10, 0.036, 0.012), 0.0, 0.26, coat_weight=0.42, coat_roughness=0.12),
        "brass": make_pbr_mat("Shared_Brass", (0.80, 0.58, 0.22), 1.0, 0.19, anisotropic=0.62),
        "copper": make_pbr_mat("Shared_Copper", (0.88, 0.40, 0.18), 1.0, 0.16),
        "graphite": make_pbr_mat("Shared_Graphite", (0.022, 0.023, 0.028), 0.72, 0.46, bump_scale=380, bump_strength=0.055),
        "mica": make_pbr_mat("Shared_Mica", (0.36, 0.32, 0.26), 0.18, 0.44, specular=0.6),
        "spider_yellow": make_pbr_mat("Shared_SpiderYellow", (0.94, 0.68, 0.04), 0.0, 0.26, coat_weight=0.35, coat_roughness=0.12),
        "glass_clear": make_tube_glass_mat("Shared_GlassClear", (0.94, 0.96, 1.0), smoked=False),
        "glass_smoked": make_tube_glass_mat("Shared_GlassSmoked", (0.90, 0.92, 0.96), smoked=True),
        "getter_silver": make_pbr_mat("Shared_Getter", (0.76, 0.78, 0.82), 1.0, 0.12),
        "metal_tube": make_pbr_mat("Shared_MetalTube", (0.09, 0.098, 0.115), 0.94, 0.32, bump_scale=320, bump_strength=0.04),
        "filament": make_pbr_mat("Shared_Filament", (1.0, 0.20, 0.01), 0.0, 0.4, emission_color=(1.0, 0.20, 0.01), emission_strength=6.2),
        "filament_hot": make_pbr_mat("Shared_FilamentHot", (1.0, 0.30, 0.02), 0.0, 0.4, emission_color=(1.0, 0.30, 0.02), emission_strength=8.0),
        "oxide_rust": make_pbr_mat("Shared_OxideRust", (0.16, 0.065, 0.030), 0.18, 0.44, anisotropic=0.75, coat_weight=0.22, coat_roughness=0.20),
        "oxide_chrome": make_pbr_mat("Shared_OxideChrome", (0.048, 0.044, 0.062), 0.25, 0.36, anisotropic=0.80, coat_weight=0.28, coat_roughness=0.16),
    }


# ---------------------------------------------------------------------------
# High-Detail Hard-Surface Mesh Builders
# ---------------------------------------------------------------------------
def smooth_shade(obj: bpy.types.Object, angle_deg: float | None = 36.0) -> None:
    mesh = obj.data
    for poly in mesh.polygons:
        poly.use_smooth = True
    if angle_deg is not None:
        wn = obj.modifiers.new("WN", "WEIGHTED_NORMAL")
        wn.keep_sharp = True


def add_bevel(obj: bpy.types.Object, width: float, segments: int = 3, angle_deg: float = 30.0) -> None:
    bev = obj.modifiers.new("Bevel", "BEVEL")
    bev.width = float(width)
    bev.segments = int(segments)
    bev.limit_method = "ANGLE"
    bev.angle_limit = math.radians(angle_deg)
    bev.use_clamp_overlap = True
    bev.harden_normals = False


def add_beveled_box(
    name: str,
    size: Sequence[float],
    location: Sequence[float] = (0.0, 0.0, 0.0),
    bevel: float = 0.002,
    segments: int = 3,
    mat: bpy.types.Material | None = None,
    col: bpy.types.Collection | None = None,
    rot=(0.0, 0.0, 0.0),
) -> bpy.types.Object:
    mesh = bpy.data.meshes.new(name)
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0)
    bmesh.ops.scale(bm, vec=Vector(size), verts=bm.verts)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(mesh)
    bm.free()
    obj = bpy.data.objects.new(name, mesh)
    obj.location = Vector(location)
    obj.rotation_euler = Euler(rot)
    if bevel > 0.0:
        add_bevel(obj, bevel, segments=segments)
    smooth_shade(obj)
    if mat is not None:
        obj.data.materials.append(mat)
    return link_obj(obj, col)


def add_turned_lathe(
    name: str,
    profile_rz: Sequence[tuple[float, float]],
    segments: int = 64,
    location: Sequence[float] = (0.0, 0.0, 0.0),
    rot=(0.0, 0.0, 0.0),
    mat: bpy.types.Material | None = None,
    col: bpy.types.Collection | None = None,
    cap_bottom: bool = False,
    cap_top: bool = False,
    smooth: bool = True,
) -> bpy.types.Object:
    """Revolve a list of (radius, z) points cleanly around local Z axis."""
    mesh = bpy.data.meshes.new(name)
    bm = bmesh.new()
    rings = []
    for r, z in profile_rz:
        ring = []
        rr = max(0.00005, float(r))
        for i in range(segments):
            ang = 2.0 * math.pi * i / segments
            ring.append(bm.verts.new((rr * math.cos(ang), rr * math.sin(ang), float(z))))
        rings.append(ring)

    for ri in range(len(rings) - 1):
        a, b = rings[ri], rings[ri + 1]
        for i in range(segments):
            j = (i + 1) % segments
            bm.faces.new((a[i], a[j], b[j], b[i]))

    if cap_bottom and len(rings) > 0:
        bm.faces.new(list(reversed(rings[0])))
    if cap_top and len(rings) > 0:
        bm.faces.new(rings[-1])

    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(mesh)
    bm.free()

    obj = bpy.data.objects.new(name, mesh)
    obj.location = Vector(location)
    obj.rotation_euler = Euler(rot)
    if smooth:
        for poly in obj.data.polygons:
            poly.use_smooth = True
    if mat is not None:
        obj.data.materials.append(mat)
    return link_obj(obj, col)


def add_cylinder(
    name: str,
    radius: float,
    depth: float,
    location=(0.0, 0.0, 0.0),
    rot=(0.0, 0.0, 0.0),
    segments: int = 48,
    bevel: float = 0.0,
    mat: bpy.types.Material | None = None,
    col: bpy.types.Collection | None = None,
) -> bpy.types.Object:
    bpy.ops.mesh.primitive_cylinder_add(
        vertices=segments, radius=radius, depth=depth, location=location, rotation=rot
    )
    obj = bpy.context.active_object
    obj.name = name
    if bevel > 0.0:
        add_bevel(obj, bevel, segments=2)
    smooth_shade(obj)
    if mat is not None:
        obj.data.materials.append(mat)
    return link_obj(obj, col)


def add_knurled_cylinder(
    name: str,
    radius: float,
    depth: float,
    ribs: int = 28,
    rib_depth: float = 0.0005,
    location=(0.0, 0.0, 0.0),
    rot=(0.0, 0.0, 0.0),
    bevel: float = 0.0004,
    mat: bpy.types.Material | None = None,
    col: bpy.types.Collection | None = None,
) -> bpy.types.Object:
    """Machined cylinder with real crisp axial diamond/straight knurling ribs."""
    mesh = bpy.data.meshes.new(name)
    bm = bmesh.new()
    segs = max(12, int(ribs) * 2)
    hz = float(depth) * 0.5
    bot, top = [], []
    for i in range(segs):
        ang = 2.0 * math.pi * i / segs
        r = float(radius) + (float(rib_depth) if (i % 2 == 0) else 0.0)
        bot.append(bm.verts.new((r * math.cos(ang), r * math.sin(ang), -hz)))
        top.append(bm.verts.new((r * math.cos(ang), r * math.sin(ang), hz)))
    for i in range(segs):
        j = (i + 1) % segs
        bm.faces.new((bot[i], bot[j], top[j], top[i]))
    bm.faces.new(list(reversed(bot)))
    bm.faces.new(top)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(mesh)
    bm.free()

    obj = bpy.data.objects.new(name, mesh)
    obj.location = Vector(location)
    obj.rotation_euler = Euler(rot)
    if bevel > 0.0:
        add_bevel(obj, bevel, segments=2, angle_deg=40.0)
    smooth_shade(obj)
    if mat is not None:
        obj.data.materials.append(mat)
    return link_obj(obj, col)


def add_vent_louvers(
    name: str,
    count: int,
    slot_len: float,
    slot_w: float,
    spacing: float,
    location=(0.0, 0.0, 0.0),
    rot=(0.0, 0.0, 0.0),
    axis: str = "top_x",
    mat: bpy.types.Material | None = None,
    col: bpy.types.Collection | None = None,
    thickness: float = 0.0018,
) -> bpy.types.Object:
    """Array of flush recessed dark cooling louver slots merged into one clean mesh.

    axis modes (guaranteed flush with the named surface, zero confusing Euler math!):
      - "side"  : slots sit flush in the YZ plane (normal along ±X), stacked vertically in Z
      - "rear"  : slots sit flush in the XZ plane (normal along ±Y), stacked horizontally or vertically
      - "top_x" / "X": slots sit flush in the XY plane (normal along +Z), length along X, stacked in Y
      - "top_y" / "Y": slots sit flush in the XY plane (normal along +Z), length along Y, stacked in X
    """
    mesh = bpy.data.meshes.new(name)
    bm = bmesh.new()
    start = -0.5 * (count - 1) * spacing
    for i in range(count):
        off = start + i * spacing
        if axis == "side":
            vec = Vector((thickness, slot_len, slot_w))
            pos = Vector((0.0, 0.0, off))
        elif axis == "rear":
            vec = Vector((slot_len, thickness, slot_w))
            pos = Vector((0.0, 0.0, off))
        elif axis in ("top_y", "Y"):
            vec = Vector((slot_w, slot_len, thickness))
            pos = Vector((off, 0.0, 0.0))
        else:
            vec = Vector((slot_len, slot_w, thickness))
            pos = Vector((0.0, off, 0.0))
        res = bmesh.ops.create_cube(bm, size=1.0)
        bmesh.ops.scale(bm, vec=vec, verts=res["verts"])
        bmesh.ops.translate(bm, vec=pos, verts=res["verts"])
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(mesh)
    bm.free()

    obj = bpy.data.objects.new(name, mesh)
    obj.location = Vector(location)
    obj.rotation_euler = Euler(rot)
    if mat is not None:
        obj.data.materials.append(mat)
    return link_obj(obj, col)


def add_hex_screw(
    name: str,
    location: Sequence[float],
    radius: float = 0.0022,
    height: float = 0.0014,
    mat: bpy.types.Material | None = None,
    col: bpy.types.Collection | None = None,
    rot=(0.0, 0.0, 0.0),
) -> bpy.types.Object:
    mesh = bpy.data.meshes.new(name)
    bm = bmesh.new()
    bmesh.ops.create_cone(
        bm, cap_ends=True, cap_tris=False, segments=24,
        radius1=radius, radius2=radius * 0.90, depth=height,
    )
    bmesh.ops.translate(bm, vec=Vector((0.0, 0.0, height * 0.5)), verts=bm.verts)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(mesh)
    bm.free()
    obj = bpy.data.objects.new(name, mesh)
    obj.location = Vector(location)
    obj.rotation_euler = Euler(rot)
    add_bevel(obj, radius * 0.16, segments=2)
    smooth_shade(obj)
    if mat is not None:
        obj.data.materials.append(mat)
    return link_obj(obj, col)


def add_swept_tube(
    name: str,
    points_xyz: Sequence[Sequence[float]],
    radius: float,
    bevel_res: int = 8,
    resolution_u: int = 18,
    mat: bpy.types.Material | None = None,
    col: bpy.types.Collection | None = None,
) -> bpy.types.Object:
    cdata = bpy.data.curves.new(name, type="CURVE")
    cdata.dimensions = "3D"
    cdata.resolution_u = resolution_u
    cdata.bevel_depth = float(radius)
    cdata.bevel_resolution = bevel_res
    cdata.use_fill_caps = True
    sp = cdata.splines.new("NURBS")
    sp.points.add(len(points_xyz) - 1)
    for i, pt in enumerate(points_xyz):
        sp.points[i].co = (float(pt[0]), float(pt[1]), float(pt[2]), 1.0)
    sp.use_endpoint_u = True
    sp.order_u = min(4, len(points_xyz))
    obj = bpy.data.objects.new(name, cdata)
    if mat is not None:
        obj.data.materials.append(mat)
    return link_obj(obj, col)


def apply_boolean_cut(
    target: bpy.types.Object,
    cutter: bpy.types.Object,
    operation: str = "DIFFERENCE",
) -> None:
    mod = target.modifiers.new(f"Bool_{cutter.name}", "BOOLEAN")
    mod.operation = operation
    mod.object = cutter
    mod.solver = "EXACT"
    bpy.context.view_layer.objects.active = target
    bpy.ops.object.modifier_apply(modifier=mod.name)
    bpy.data.objects.remove(cutter, do_unlink=True)


def set_collection_holdout(col: bpy.types.Collection, enabled: bool) -> None:
    for obj in col.objects:
        if obj.type in ("MESH", "CURVE"):
            obj.is_holdout = enabled


def set_collection_visibility(col: bpy.types.Collection, visible: bool) -> None:
    col.hide_render = not visible
    col.hide_viewport = not visible


def render_to(scene: bpy.types.Scene, out_path: Path) -> Path:
    out_path.parent.mkdir(parents=True, exist_ok=True)
    scene.render.filepath = str(out_path)
    bpy.ops.render.render(write_still=True)
    return out_path


# ---------------------------------------------------------------------------
# Zero-Noise Optical Glass, Image Decals & Precision Spoked NAB Reels
# ---------------------------------------------------------------------------
def make_arch_glass(
    name: str,
    roughness: float = 0.02,
    tint: tuple[float, float, float] = (0.98, 0.99, 1.0),
    max_refl: float = 0.28,
) -> bpy.types.Material:
    """Crystal-clear zero-noise optical Fresnel glass (Transparent + Glossy)."""
    mat = bpy.data.materials.get(name) or bpy.data.materials.new(name)
    nt = _ensure_nodes(mat)
    out = nt.nodes.new("ShaderNodeOutputMaterial")
    trans = nt.nodes.new("ShaderNodeBsdfTransparent")
    trans.inputs["Color"].default_value = (*tint, 1.0)
    glossy = nt.nodes.new("ShaderNodeBsdfGlossy")
    glossy.inputs["Color"].default_value = (1.0, 1.0, 1.0, 1.0)
    glossy.inputs["Roughness"].default_value = float(roughness)
    lw = nt.nodes.new("ShaderNodeLayerWeight")
    lw.inputs["Blend"].default_value = 0.14
    mr = nt.nodes.new("ShaderNodeMapRange")
    mr.inputs["From Min"].default_value = 0.0
    mr.inputs["From Max"].default_value = 1.0
    mr.inputs["To Min"].default_value = 0.02
    mr.inputs["To Max"].default_value = float(max_refl)
    mix = nt.nodes.new("ShaderNodeMixShader")
    nt.links.new(lw.outputs["Facing"], mr.inputs["Value"])
    nt.links.new(mr.outputs["Result"], mix.inputs["Fac"])
    nt.links.new(trans.outputs["BSDF"], mix.inputs[1])
    nt.links.new(glossy.outputs["BSDF"], mix.inputs[2])
    nt.links.new(mix.outputs["Shader"], out.inputs["Surface"])
    return mat


def make_image_mat(
    name: str,
    img_path: Path,
    metallic: float = 0.0,
    roughness: float = 0.36,
    emission_strength: float = 0.0,
    use_alpha: bool = False,
    coat_weight: float = 0.0,
) -> bpy.types.Material:
    mat = bpy.data.materials.new(name)
    nt = _ensure_nodes(mat)
    out = nt.nodes.new("ShaderNodeOutputMaterial")
    bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
    tex = nt.nodes.new("ShaderNodeTexImage")
    img = bpy.data.images.load(str(img_path), check_existing=True)
    tex.image = img
    tex.extension = "CLIP"
    set_bsdf_input(bsdf, "Metallic", float(metallic))
    set_bsdf_input(bsdf, "Roughness", float(roughness))
    set_bsdf_input(bsdf, "Coat Weight", float(coat_weight))
    nt.links.new(tex.outputs["Color"], bsdf.inputs["Base Color"])
    if use_alpha:
        nt.links.new(tex.outputs["Alpha"], bsdf.inputs["Alpha"])
    if emission_strength > 0.0:
        nt.links.new(tex.outputs["Color"], bsdf.inputs["Emission Color"])
        set_bsdf_input(bsdf, "Emission Strength", float(emission_strength))
    nt.links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])
    return mat


def add_uv_plane(
    name: str,
    width: float,
    height: float,
    location: Sequence[float] = (0.0, 0.0, 0.0),
    rot: Sequence[float] = (0.0, 0.0, 0.0),
    mat: bpy.types.Material | None = None,
    col: bpy.types.Collection | None = None,
) -> bpy.types.Object:
    mesh = bpy.data.meshes.new(name)
    bm = bmesh.new()
    hw, hh = width * 0.5, height * 0.5
    v0 = bm.verts.new((-hw, -hh, 0.0))
    v1 = bm.verts.new((hw, -hh, 0.0))
    v2 = bm.verts.new((hw, hh, 0.0))
    v3 = bm.verts.new((-hw, hh, 0.0))
    f = bm.faces.new((v0, v1, v2, v3))
    uv = bm.loops.layers.uv.verify()
    uvs = ((0.0, 0.0), (1.0, 0.0), (1.0, 1.0), (0.0, 1.0))
    for loop, coord in zip(f.loops, uvs):
        loop[uv].uv = coord
    bm.to_mesh(mesh)
    bm.free()
    obj = bpy.data.objects.new(name, mesh)
    obj.location = Vector(location)
    obj.rotation_euler = Euler(rot)
    if mat is not None:
        obj.data.materials.append(mat)
    return link_obj(obj, col)


def add_label_band_cylinder(
    name: str,
    radius: float,
    height: float,
    location: Sequence[float],
    mat: bpy.types.Material,
    col: bpy.types.Collection | None = None,
    segments: int = 64,
    uv_y_flip: bool = False,
) -> bpy.types.Object:
    """Open cylindrical wrap with clean seamless UVs (faces camera cleanly at -Y)."""
    mesh = bpy.data.meshes.new(name)
    bm = bmesh.new()
    uv = bm.loops.layers.uv.verify()
    r0, r1 = [], []
    hz = height * 0.5
    for i in range(segments + 1):
        ang = -math.pi * 0.5 - 2.0 * math.pi * (i / segments)
        r0.append(bm.verts.new((radius * math.cos(ang), radius * math.sin(ang), -hz)))
        r1.append(bm.verts.new((radius * math.cos(ang), radius * math.sin(ang), hz)))
    for i in range(segments):
        u0 = i / segments
        u1 = (i + 1) / segments
        v_bot, v_top = (1.0, 0.0) if uv_y_flip else (0.0, 1.0)
        f = bm.faces.new((r0[i], r0[i + 1], r1[i + 1], r1[i]))
        for loop, uv_c in zip(f.loops, ((u0, v_bot), (u1, v_bot), (u1, v_top), (u0, v_top))):
            loop[uv].uv = uv_c
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(mesh)
    bm.free()
    obj = bpy.data.objects.new(name, mesh)
    obj.location = Vector(location)
    smooth_shade(obj, angle_deg=None)
    obj.data.materials.append(mat)
    return link_obj(obj, col)


def disable_caustics(scene: bpy.types.Scene, clamp_indirect: float = 3.0) -> None:
    scene.cycles.caustics_reflective = False
    scene.cycles.caustics_refractive = False
    scene.cycles.sample_clamp_indirect = float(clamp_indirect)


def _add_convex_filleted_window_cutter(
    bm: bmesh.types.BMesh,
    r_in: float,
    r_out: float,
    half_ang: float,
    corner_r: float,
    angle_center: float,
    z0: float,
    z1: float,
    corner_steps: int = 8,
) -> None:
    """Add one 100% GUARANTEED manifold convex filleted-trapezoid prism cutter
    using `bmesh.ops.convex_hull` over 4 rounded corner cylinders. Never
    self-intersects, so Blender EXACT boolean always cuts crisp CNC windows."""
    cr = min(corner_r, (r_out - r_in) * 0.42, r_in * math.sin(half_ang) * 0.72)
    ri = r_in + cr
    ro = r_out - cr
    da_in = math.asin(min(0.92, cr / max(ri, 1e-5)))
    da_out = math.asin(min(0.92, cr / max(ro, 1e-5)))
    corners = [
        (ri * math.cos(-half_ang + da_in), ri * math.sin(-half_ang + da_in)),
        (ri * math.cos(half_ang - da_in), ri * math.sin(half_ang - da_in)),
        (ro * math.cos(half_ang - da_out), ro * math.sin(half_ang - da_out)),
        (ro * math.cos(-half_ang + da_out), ro * math.sin(-half_ang + da_out)),
    ]
    ca, sa = math.cos(angle_center), math.sin(angle_center)
    hull_verts = []
    for lx, ly in corners:
        for k in range(corner_steps):
            a = 2.0 * math.pi * k / corner_steps
            px = lx + cr * math.cos(a)
            py = ly + cr * math.sin(a)
            wx = px * ca - py * sa
            wy = px * sa + py * ca
            hull_verts.append(bm.verts.new((wx, wy, z0)))
            hull_verts.append(bm.verts.new((wx, wy, z1)))
    bmesh.ops.convex_hull(bm, input=hull_verts)


def build_spoked_nab_reel(
    name: str,
    radius: float,
    thickness: float,
    hub_radius: float,
    tape_radius: float,
    num_windows: int,
    flange_mat: bpy.types.Material,
    tape_mat: bpy.types.Material,
    hub_mat: bpy.types.Material,
    center: tuple[float, float, float],
    rot_axis: str = "Y",
    tilt_x_rad: float = 0.0,
    col: bpy.types.Collection | None = None,
) -> list[bpy.types.Object]:
    """Museum-grade CNC-machined NAB aluminum reel (Studer 6-window or Ampex
    3-window) with 128-segment circular flange, raised outer rim bead, stepped
    inner hub ring, smoothly filleted cutout windows, coiled 160-ring oxide tape
    pack, authentic 3-lobe NAB trident hub, 3 countersunk hex bolts, and 24-rib
    knurled locking cap.

    Returns [pivot, rotor, ...parts]. Rotate `rotor.rotation_euler.z` for pure
    wobble-free spinning on any deck tilt angle!
    """
    target_col = col or bpy.context.scene.collection
    objs: list[bpy.types.Object] = []

    r_out = float(radius)
    r_hub = float(hub_radius)
    flange_t = max(0.0014, thickness * 0.16)
    z_front = thickness * 0.42
    z_back = -thickness * 0.42

    # 1. Main circular flange disc (128 segs) with smooth filleted boolean windows
    bpy.ops.mesh.primitive_cylinder_add(
        vertices=128, radius=r_out, depth=flange_t, location=(0.0, 0.0, z_front)
    )
    flange = bpy.context.active_object
    flange.name = name + "_Flange"
    link_obj(flange, target_col)

    r_win_in = r_hub * 1.48
    r_win_out = r_out * 0.855
    sector_step = 2.0 * math.pi / float(num_windows)
    half_win = sector_step * (0.31 if num_windows == 6 else 0.34)
    corner_r = r_out * (0.072 if num_windows == 6 else 0.095)

    for w in range(num_windows):
        ang = w * sector_step + math.pi / float(num_windows)
        cut_mesh = bpy.data.meshes.new(f"{name}_WinCut_{w}")
        cbm = bmesh.new()
        _add_convex_filleted_window_cutter(
            cbm, r_win_in, r_win_out, half_win, corner_r, ang,
            z_front - flange_t * 2.0, z_front + flange_t * 2.0, corner_steps=8,
        )
        bmesh.ops.recalc_face_normals(cbm, faces=cbm.faces)
        cbm.to_mesh(cut_mesh)
        cbm.free()
        cutter = bpy.data.objects.new(f"{name}_WinCut_{w}", cut_mesh)
        link_obj(cutter, target_col)
        apply_boolean_cut(flange, cutter, "DIFFERENCE")

    assert len(flange.data.polygons) > 100, f"Reel flange boolean collapsed: {len(flange.data.polygons)} polys"
    flange.data.materials.append(flange_mat)
    add_bevel(flange, r_out * 0.0085, segments=3, angle_deg=28.0)
    smooth_shade(flange, angle_deg=35.0)
    objs.append(flange)

    # 2. Raised stepped outer rim bead + stepped inner hub boss ring on front flange
    rim_prof = [
        (r_out * 0.905, z_front + flange_t * 0.45),
        (r_out * 0.915, z_front + flange_t * 0.92),
        (r_out * 0.992, z_front + flange_t * 0.92),
        (r_out * 1.004, z_front + flange_t * 0.35),
        (r_out * 1.004, z_front - flange_t * 0.55),
        (r_out * 0.915, z_front - flange_t * 0.55),
    ]
    objs.append(add_turned_lathe(name + "_OuterRim", rim_prof, segments=128, mat=flange_mat, col=target_col))

    hub_step_prof = [
        (r_hub * 0.88, z_front + flange_t * 0.45),
        (r_hub * 1.36, z_front + flange_t * 0.45),
        (r_hub * 1.32, z_front + flange_t * 1.05),
        (r_hub * 0.96, z_front + flange_t * 1.05),
        (r_hub * 0.88, z_front + flange_t * 0.45),
    ]
    objs.append(add_turned_lathe(name + "_HubStep", hub_step_prof, segments=72, mat=flange_mat, col=target_col))

    # 3. Matching solid rear flange with raised outer lip
    back_prof = [
        (r_hub * 0.65, z_back - flange_t * 0.55),
        (r_out * 1.00, z_back - flange_t * 0.55),
        (r_out * 1.00, z_back + flange_t * 0.55),
        (r_out * 0.92, z_back + flange_t * 0.55),
        (r_out * 0.91, z_back + flange_t * 0.25),
        (r_hub * 0.65, z_back + flange_t * 0.25),
    ]
    objs.append(add_turned_lathe(name + "_BackFlange", back_prof, segments=128, mat=flange_mat, col=target_col))

    # 4. Coiled 160-ring oxide magnetic tape pancake (slightly recessed inside outer rim)
    bpy.ops.mesh.primitive_cylinder_add(
        vertices=128, radius=float(tape_radius), depth=thickness * 0.66, location=(0.0, 0.0, 0.0)
    )
    pack = bpy.context.active_object
    pack.name = name + "_TapePack"
    pack.data.materials.append(tape_mat)
    add_bevel(pack, r_out * 0.005, segments=2, angle_deg=35.0)
    smooth_shade(pack, angle_deg=36.0)
    objs.append(link_obj(pack, target_col))

    # 5. Authentic 3-lobe NAB Trident Center Hub + Dark Collar + 3 Countersunk Hex Bolts
    dark_hub_mat = bpy.data.materials.get("Shared_BlackMetal") or hub_mat
    objs.append(add_cylinder(name + "_NabCollar", r_hub * 1.06, thickness * 0.24,
                             (0.0, 0.0, z_front + flange_t * 1.05), segments=48, bevel=0.0005, mat=dark_hub_mat, col=target_col))
    objs.append(add_cylinder(name + "_NabFace", r_hub * 0.92, thickness * 0.26,
                             (0.0, 0.0, z_front + flange_t * 1.18), segments=48, bevel=0.0005, mat=hub_mat, col=target_col))

    for lobe_i in range(3):
        la = lobe_i * (2.0 * math.pi / 3.0) + math.pi / 6.0
        lx = r_hub * 1.12 * math.cos(la)
        ly = r_hub * 1.12 * math.sin(la)
        # Trident locking tooth lug
        objs.append(add_beveled_box(
            f"{name}_TridentLobe_{lobe_i}",
            (r_hub * 0.34, r_hub * 0.20, thickness * 0.28),
            (lx, ly, z_front + flange_t * 1.12),
            rot=(0.0, 0.0, la), bevel=0.0004, segments=2, mat=dark_hub_mat, col=target_col,
        ))
        # Countersunk stainless hex bolt spaced between lobes
        ba = la + math.pi / 3.0
        bx = r_hub * 0.68 * math.cos(ba)
        by = r_hub * 0.68 * math.sin(ba)
        objs.append(add_hex_screw(
            f"{name}_HubBolt_{lobe_i}",
            (bx, by, z_front + flange_t * 1.72),
            radius=r_hub * 0.14, height=thickness * 0.12, mat=hub_mat, col=target_col,
        ))

    # 6. 24-rib knurled locking cap + turned chrome center spindle tip
    objs.append(add_knurled_cylinder(
        name + "_LockCap", r_hub * 0.44, thickness * 0.36, ribs=24, rib_depth=r_hub * 0.032,
        location=(0.0, 0.0, z_front + flange_t * 1.85), bevel=0.0004, mat=dark_hub_mat, col=target_col,
    ))
    sp_prof = [(r_hub * 0.18, 0.0), (r_hub * 0.18, thickness * 0.28), (r_hub * 0.14, thickness * 0.38), (r_hub * 0.03, thickness * 0.44)]
    objs.append(add_turned_lathe(
        name + "_SpindleTip", sp_prof, segments=32,
        location=(0.0, 0.0, z_front + flange_t * 2.15), mat=hub_mat, col=target_col, cap_top=True,
    ))

    # Pivot aligns reel normal with deck surface; Rotor spins cleanly around local Z!
    pivot = bpy.data.objects.new(name + "_Pivot", None)
    pivot.location = Vector(center)
    if rot_axis == "Y":
        pivot.rotation_euler = Euler((math.pi * 0.5 - float(tilt_x_rad), 0.0, 0.0))
    else:
        pivot.rotation_euler = Euler((float(tilt_x_rad), 0.0, 0.0))
    rotor = bpy.data.objects.new(name + "_Rotor", None)
    link_obj(pivot, target_col)
    link_obj(rotor, target_col)
    rotor.parent = pivot
    for o in objs:
        o.parent = rotor
        link_obj(o, target_col)
    return [pivot, rotor] + objs
