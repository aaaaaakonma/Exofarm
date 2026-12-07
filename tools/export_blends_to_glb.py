"""Export cleaned, centered, and scaled .glb models from 3d/blend assets/*.blend into assets/models/."""

import math
import os
import bpy
import mathutils

ROOT_DIR = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
BLEND_DIR = os.path.join(ROOT_DIR, "3d", "blend assets")
TEX_DIR = os.path.join(BLEND_DIR, "textures")
OUT_DIR = os.path.join(ROOT_DIR, "assets", "models")


def ensure_out_dir():
    os.makedirs(OUT_DIR, exist_ok=True)


def open_blend(filename: str):
    path = os.path.join(BLEND_DIR, filename)
    bpy.ops.wm.open_mainfile(filepath=path)


def world_bounds(objects):
    pts = []
    for o in objects:
        if o.type != "MESH" or not o.bound_box:
            continue
        mw = o.matrix_world
        for c in o.bound_box:
            pts.append(mw @ mathutils.Vector(c))
    if not pts:
        return mathutils.Vector((0, 0, 0)), mathutils.Vector((0, 0, 0))
    mn = mathutils.Vector((min(p.x for p in pts), min(p.y for p in pts), min(p.z for p in pts)))
    mx = mathutils.Vector((max(p.x for p in pts), max(p.y for p in pts), max(p.z for p in pts)))
    return mn, mx


def select_only(objects):
    if bpy.context.active_object and bpy.context.active_object.mode != "OBJECT":
        bpy.ops.object.mode_set(mode="OBJECT")
    for obj in bpy.context.scene.objects:
        obj.select_set(False)
    for o in objects:
        o.hide_set(False)
        o.hide_viewport = False
        o.select_set(True)
    if objects:
        bpy.context.view_layer.objects.active = objects[0]


def reparent_wrap(objects, scale=1.0, rot_z_deg=0.0, center_xy=True, z_floor_override=None):
    """Wrap objects under a clean Empty pivot centered at XY=0 and Z_min=0."""
    mn, mx = world_bounds(objects)
    cx = 0.5 * (mn.x + mx.x) if center_xy else 0.0
    cy = 0.5 * (mn.y + mx.y) if center_xy else 0.0
    fz = mn.z if z_floor_override is None else z_floor_override

    pivot = bpy.data.objects.new("ModelRoot", None)
    bpy.context.scene.collection.objects.link(pivot)

    offset = bpy.data.objects.new("ModelOffset", None)
    bpy.context.scene.collection.objects.link(offset)
    offset.parent = pivot
    offset.location = (-cx, -cy, -fz)

    for o in objects:
        if o.parent is None or o.parent not in objects:
            mw = o.matrix_world.copy()
            o.parent = offset
            o.matrix_parent_inverse = mathutils.Matrix.Identity(4)
            o.matrix_world = mw

    pivot.rotation_euler = (0.0, 0.0, math.radians(rot_z_deg))
    pivot.scale = (scale, scale, scale)
    bpy.context.view_layer.update()
    return [pivot, offset] + list(objects)


def set_bsdf_solid(mat, rgba, metallic=0.0, roughness=0.7):
    if not mat:
        return
    mat.use_nodes = True
    nt = mat.node_tree
    nt.nodes.clear()
    out = nt.nodes.new("ShaderNodeOutputMaterial")
    bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
    bsdf.inputs["Base Color"].default_value = rgba
    bsdf.inputs["Metallic"].default_value = metallic
    bsdf.inputs["Roughness"].default_value = roughness
    nt.links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])


def average_ramp_color(mat):
    """Sample midpoint color from the first ColorRamp found in a material."""
    if not mat or not mat.use_nodes or not mat.node_tree:
        return None
    for n in mat.node_tree.nodes:
        if n.type == "VALTORGB" and len(n.color_ramp.elements) > 0:
            elems = n.color_ramp.elements
            if len(elems) == 1:
                return tuple(elems[0].color)
            c0 = elems[0].color
            c1 = elems[-1].color
            return (
                0.5 * (c0[0] + c1[0]),
                0.5 * (c0[1] + c1[1]),
                0.5 * (c0[2] + c1[2]),
                1.0,
            )
    return None


def bake_procedural_ramps_to_solid(roughness=0.75):
    for m in bpy.data.materials:
        if not m or not m.use_nodes or not m.node_tree:
            continue
        has_bsdf_linked = False
        metallic = 0.0
        for n in m.node_tree.nodes:
            if n.type == "BSDF_PRINCIPLED":
                bc = n.inputs["Base Color"]
                has_bsdf_linked = bc.is_linked and any(
                    lk.from_node.type in ("VALTORGB", "TEX_NOISE", "MIX", "TEX_VORONOI")
                    for lk in bc.links
                )
                if not n.inputs["Metallic"].is_linked:
                    metallic = float(n.inputs["Metallic"].default_value)
        if has_bsdf_linked:
            col = average_ramp_color(m)
            if col:
                set_bsdf_solid(m, col, metallic=metallic, roughness=roughness)


def export_selected_glb(out_name: str, export_animations: bool = False):
    out_path = os.path.join(OUT_DIR, out_name)
    bpy.ops.export_scene.gltf(
        filepath=out_path,
        export_format="GLB",
        use_selection=True,
        export_apply=False if export_animations else True,
        export_yup=True,
        export_animations=export_animations,
        export_lights=False,
        export_cameras=False,
        export_materials="EXPORT",
    )
    print(f"Exported {out_name} -> {os.path.getsize(out_path)} bytes")


def export_char():
    open_blend("Char.blend")
    arm = bpy.data.objects["Armature"]
    mesh = bpy.data.objects["character3"]
    # Unhide any render/viewport visibility just in case and compute bounds
    mn, mx = world_bounds([mesh])
    cx = 0.5 * (mn.x + mx.x)
    cy = 0.5 * (mn.y + mx.y)
    fz = mn.z
    # Shift Armature directly so skinned animation stays 100% intact
    arm.location.x -= cx
    arm.location.y -= cy
    arm.location.z -= fz
    bpy.context.view_layer.update()
    select_only([arm, mesh])
    export_selected_glb("player_char.glb", export_animations=True)


def export_tiang():
    open_blend("Tiang.blend")
    meshes = [o for o in bpy.data.objects if o.type == "MESH"]
    mn, mx = world_bounds(meshes)
    height = max(0.01, mx.z - mn.z)
    scale = 2.6 / height
    wrapped = reparent_wrap(meshes, scale=scale)
    select_only(wrapped)
    export_selected_glb("power_pole.glb")


def export_pompa():
    open_blend("Pompa.blend")
    # Exclude stray Circle ground reference and Spot light
    keep_names = {"Cube", "Cylinder", "Cylinder.001", "Cylinder.002", "Plane"}
    meshes = [bpy.data.objects[n] for n in keep_names if n in bpy.data.objects]

    # Fix procedural/group materials that glTF would otherwise drop
    if "plastic" in bpy.data.materials:
        set_bsdf_solid(bpy.data.materials["plastic"], (0.08, 0.09, 0.11, 1.0), metallic=0.1, roughness=0.45)
    if "Metal" in bpy.data.materials:
        set_bsdf_solid(bpy.data.materials["Metal"], (0.45, 0.48, 0.52, 1.0), metallic=0.85, roughness=0.35)

    cyl_mn, cyl_mx = world_bounds([bpy.data.objects["Cylinder"]])
    height = max(0.01, cyl_mx.z - cyl_mn.z)
    scale = 1.65 / height
    wrapped = reparent_wrap(meshes, scale=scale, z_floor_override=cyl_mn.z)
    select_only(wrapped)
    export_selected_glb("water_pump.glb")


def export_sprinkler():
    open_blend("fire sprinkler.blend")
    # Exclude lights, camera, empties, and stray Icosphere droplet
    meshes = [o for o in bpy.data.objects if o.type == "MESH" and o.name != "Icosphere"]
    for m in bpy.data.materials:
        if m and m.name == "stainless":
            set_bsdf_solid(m, (0.72, 0.74, 0.78, 1.0), metallic=0.88, roughness=0.28)
    mn, mx = world_bounds(meshes)
    height = max(0.01, mx.z - mn.z)
    scale = 0.95 / height
    wrapped = reparent_wrap(meshes, scale=scale)
    select_only(wrapped)
    export_selected_glb("sprinkler.glb")


def export_pagar():
    open_blend("Pagar2 .blend")
    meshes = [o for o in bpy.data.objects if o.type == "MESH"]
    mn, mx = world_bounds(meshes)
    length_y = max(0.01, mx.y - mn.y)
    # Rotate +90 deg so fence runs along X, scaled slightly > 2.0m so posts overlap cleanly
    scale = 2.08 / length_y
    wrapped = reparent_wrap(meshes, scale=scale, rot_z_deg=90.0)
    select_only(wrapped)
    export_selected_glb("fence.glb")


def make_pbr_image_mat(mat, color_path, roughness_path=None, normal_path=None, metalness_path=None, metallic=0.0, roughness=0.6):
    mat.use_nodes = True
    nt = mat.node_tree
    nt.nodes.clear()
    out = nt.nodes.new("ShaderNodeOutputMaterial")
    bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
    bsdf.inputs["Metallic"].default_value = metallic
    bsdf.inputs["Roughness"].default_value = roughness

    if color_path and os.path.exists(color_path):
        tex = nt.nodes.new("ShaderNodeTexImage")
        tex.image = bpy.data.images.load(color_path, check_existing=True)
        nt.links.new(tex.outputs["Color"], bsdf.inputs["Base Color"])

    if roughness_path and os.path.exists(roughness_path):
        tex = nt.nodes.new("ShaderNodeTexImage")
        tex.image = bpy.data.images.load(roughness_path, check_existing=True)
        tex.image.colorspace_settings.name = "Non-Color"
        nt.links.new(tex.outputs["Color"], bsdf.inputs["Roughness"])

    if metalness_path and os.path.exists(metalness_path):
        tex = nt.nodes.new("ShaderNodeTexImage")
        tex.image = bpy.data.images.load(metalness_path, check_existing=True)
        tex.image.colorspace_settings.name = "Non-Color"
        nt.links.new(tex.outputs["Color"], bsdf.inputs["Metallic"])

    if normal_path and os.path.exists(normal_path):
        tex = nt.nodes.new("ShaderNodeTexImage")
        tex.image = bpy.data.images.load(normal_path, check_existing=True)
        tex.image.colorspace_settings.name = "Non-Color"
        nmap = nt.nodes.new("ShaderNodeNormalMap")
        nt.links.new(tex.outputs["Color"], nmap.inputs["Color"])
        nt.links.new(nmap.outputs["Normal"], bsdf.inputs["Normal"])

    nt.links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])


def export_chest():
    open_blend("Chest1.blend")
    # Exclude stray untextured Cube.004 at X=18.5
    meshes = [o for o in bpy.data.objects if o.type == "MESH" and o.name != "Cube.004"]

    # Relink missing external textures using textures available in 3d/blend assets/textures/
    if "Material.001" in bpy.data.materials:
        make_pbr_image_mat(
            bpy.data.materials["Material.001"],
            os.path.join(TEX_DIR, "Wood059_2K-JPG_Color.jpg"),
            os.path.join(TEX_DIR, "Wood059_2K-JPG_Roughness.jpg"),
            os.path.join(TEX_DIR, "Wood059_2K-JPG_NormalGL.jpg"),
            metallic=0.0,
        )
    if "Material.002" in bpy.data.materials:
        make_pbr_image_mat(
            bpy.data.materials["Material.002"],
            os.path.join(TEX_DIR, "Metal061B_2K-JPG_Color.jpg"),
            metalness_path=os.path.join(TEX_DIR, "Metal061B_2K-JPG_Metalness.jpg"),
            metallic=0.85,
            roughness=0.4,
        )
    if "Material.003" in bpy.data.materials:
        set_bsdf_solid(bpy.data.materials["Material.003"], (0.78, 0.58, 0.24, 1.0), metallic=0.85, roughness=0.3)

    mn, mx = world_bounds(meshes)
    width = max(0.01, mx.x - mn.x)
    scale = 1.25 / width
    # Latches are on +Y in Blender; rotate 180 so front faces -Y -> +Z in glTF
    wrapped = reparent_wrap(meshes, scale=scale, rot_z_deg=180.0)
    select_only(wrapped)
    export_selected_glb("chest.glb")


def export_rumah():
    open_blend("Rumah 3.blend")
    # Keep finished textured House B (X ~ 13.7..17.6), drop untextured House A & lights
    house_b_names = {
        "Cube.002", "Cube.003", "Cube.004", "Cube.005", "Cube.006",
        "Cube.007", "Cube.008", "Cube.009", "Cube.010",
        "Cylinder", "Cylinder.001", "Cylinder.002",
    }
    meshes = [bpy.data.objects[n] for n in house_b_names if n in bpy.data.objects]
    mn, mx = world_bounds(meshes)
    width = max(0.01, mx.x - mn.x)
    scale = 3.2 / width
    wrapped = reparent_wrap(meshes, scale=scale)
    select_only(wrapped)
    export_selected_glb("farmhouse.glb")


def export_corn():
    open_blend("corn crops.blend")
    bake_procedural_ramps_to_solid(roughness=0.72)

    # Plant 1 (detailed corn around origin)
    p1_names = {"Cube", "Cylinder", "Cylinder.001", "Cylinder.002", "Cylinder.003", "Cylinder.004", "Plane"}
    p1 = [bpy.data.objects[n] for n in p1_names if n in bpy.data.objects]
    mn, mx = world_bounds(p1)
    scale1 = 1.45 / max(0.01, mx.z - mn.z)
    wrapped1 = reparent_wrap(p1, scale=scale1)
    select_only(wrapped1)
    export_selected_glb("corn_plant.glb")

    # Plant 2 (young/slim corn around Y=-11.29)
    p2_names = {"Cube.001", "Plane.001"}
    p2 = [bpy.data.objects[n] for n in p2_names if n in bpy.data.objects]
    mn2, mx2 = world_bounds(p2)
    scale2 = 1.05 / max(0.01, mx2.z - mn2.z)
    wrapped2 = reparent_wrap(p2, scale=scale2)
    select_only(wrapped2)
    export_selected_glb("corn_stalk_young.glb")


def export_corn_cob():
    open_blend("corn cob.blend")
    meshes = [o for o in bpy.data.objects if o.type == "MESH"]
    mn, mx = world_bounds(meshes)
    scale = 0.36 / max(0.01, mx.z - mn.z)
    wrapped = reparent_wrap(meshes, scale=scale)
    select_only(wrapped)
    export_selected_glb("corn_cob.glb")


def export_carrots():
    # 1. carrot props.blend -> carrot_plant.glb (Carrot 3: Cube.002 + branch.004 leafy bush)
    open_blend("carrot props.blend")
    bake_procedural_ramps_to_solid(roughness=0.75)
    c3 = [bpy.data.objects[n] for n in ("Cube.002", "branch.004") if n in bpy.data.objects]
    # Anchor soil line so leaf crown rises ~0.65m and carrot shoulder peeks at Z=0
    b_mn, b_mx = world_bounds([bpy.data.objects["branch.004"]])
    c_mn, c_mx = world_bounds([bpy.data.objects["Cube.002"]])
    soil_z = c_mx.z - 0.65  # slightly peeking orange carrot crown at Z=0
    scale = 0.65 / max(0.01, b_mx.z - soil_z)
    wrapped = reparent_wrap(c3, scale=scale, z_floor_override=soil_z)
    select_only(wrapped)
    export_selected_glb("carrot_plant.glb")

    # 2. carrote.blend -> carrot_prop.glb (Carrot 2: Cube.001 + Plane..Plane.007 full carrot + leaves)
    open_blend("carrote.blend")
    bake_procedural_ramps_to_solid(roughness=0.72)
    c2_names = ["Cube.001", "Plane", "Plane.001", "Plane.002", "Plane.003", "Plane.004", "Plane.005", "Plane.006", "Plane.007"]
    c2 = [bpy.data.objects[n] for n in c2_names if n in bpy.data.objects]
    mn2, mx2 = world_bounds(c2)
    scale2 = 0.55 / max(0.01, mx2.z - mn2.z)
    wrapped2 = reparent_wrap(c2, scale=scale2)
    select_only(wrapped2)
    export_selected_glb("carrot_prop.glb")


def export_potatoes():
    # 1. kentang props blend.blend -> potato_plant.glb
    open_blend("kentang props blend.blend")
    bake_procedural_ramps_to_solid(roughness=0.78)
    meshes = [o for o in bpy.data.objects if o.type == "MESH"]
    mn, mx = world_bounds(meshes)
    scale = 0.72 / max(0.01, mx.z - mn.z)
    wrapped = reparent_wrap(meshes, scale=scale)
    select_only(wrapped)
    export_selected_glb("potato_plant.glb")

    # 2. potayto.blend -> potato_prop.glb
    open_blend("potayto.blend")
    ico = bpy.data.objects["Icosphere"]
    if "procedure" in bpy.data.materials:
        set_bsdf_solid(bpy.data.materials["procedure"], (0.58, 0.39, 0.18, 1.0), metallic=0.0, roughness=0.85)
    mn2, mx2 = world_bounds([ico])
    max_dim = max(0.01, mx2.x - mn2.x, mx2.y - mn2.y, mx2.z - mn2.z)
    scale2 = 0.28 / max_dim
    wrapped2 = reparent_wrap([ico], scale=scale2)
    select_only(wrapped2)
    export_selected_glb("potato_prop.glb")


def main():
    ensure_out_dir()
    export_char()
    export_tiang()
    export_pompa()
    export_sprinkler()
    export_pagar()
    export_chest()
    export_rumah()
    export_corn()
    export_corn_cob()
    export_carrots()
    export_potatoes()
    print("ALL BLEND ASSETS EXPORTED TO GLB.")


if __name__ == "__main__":
    main()
