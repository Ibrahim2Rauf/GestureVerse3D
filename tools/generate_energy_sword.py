"""Generate high-detail hard-surface 3D Energy Sword GLB for Commander Apex.

Matches Phase H visual design & Commander Apex's dark graphite / silver / cyan aesthetic:
  - Origin (0,0,0) positioned cleanly at the Right-Hand hilt grip center
  - Blade extends along -Y in Blender (+Z in exported Y-up glTF / Raylib)
  - Total length: ~1.06m (pommel Y=+0.14m to blade tip Y=-0.92m)
  - Multi-part beveled sci-fi silhouette: weighted pommel cap, ribbed graphite grip,
    angled titanium crossguard & emitter shroud, recessed cyan plasma core vents,
    tapered glowing cyan-blue energy blade with bright white-cyan inner plasma spine.
"""

import math
import os
import bpy
import bmesh
from mathutils import Vector

ROOT_DIR = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
OUT_DIR = os.path.join(ROOT_DIR, "assets", "models", "weapons")
os.makedirs(OUT_DIR, exist_ok=True)
OUT_GLB = os.path.join(OUT_DIR, "energy_sword.glb")


def make_mat(name, base_color, metallic=0.8, roughness=0.35, emission=None, emission_strength=0.0):
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    nt = mat.node_tree
    bsdf = next(n for n in nt.nodes if n.type == 'BSDF_PRINCIPLED')
    bsdf.inputs["Base Color"].default_value = (*base_color, 1.0)
    bsdf.inputs["Metallic"].default_value = metallic
    bsdf.inputs["Roughness"].default_value = roughness
    if emission and "Emission Color" in bsdf.inputs:
        bsdf.inputs["Emission Color"].default_value = (*emission, 1.0)
        bsdf.inputs["Emission Strength"].default_value = emission_strength
    return mat


def make_bevel_box(name, size, center=(0, 0, 0), rot=(0, 0, 0), bevel_w=0.003, mat=None):
    mesh = bpy.data.meshes.new(name + "_mesh")
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.collection.objects.link(obj)
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0)
    bmesh.ops.scale(bm, vec=size, verts=bm.verts)
    if bevel_w > 0.0:
        bmesh.ops.bevel(bm, geom=list(bm.edges), offset=bevel_w, segments=2, affect='EDGES', clamp_overlap=True)
    bm.to_mesh(mesh)
    bm.free()
    obj.location = center
    obj.rotation_euler = rot
    if mat:
        obj.data.materials.append(mat)
    for p in obj.data.polygons:
        p.use_smooth = True
    return obj


def make_blade_prism(name, profile_yz, width_x, mat=None):
    """Build a sharp tapered diamond-profile blade along -Y."""
    mesh = bpy.data.meshes.new(name + "_mesh")
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.collection.objects.link(obj)
    bm = bmesh.new()

    # Cross-section diamond at each Y station: (y, half_z, half_x)
    rings = []
    for (y, hz, hx) in profile_yz:
        if hx <= 1e-4 and hz <= 1e-4:
            vt = bm.verts.new((0.0, y, 0.0))
            rings.append([vt])
        else:
            v_top = bm.verts.new((0.0, y, hz))
            v_right = bm.verts.new((hx * width_x, y, 0.0))
            v_bot = bm.verts.new((0.0, y, -hz))
            v_left = bm.verts.new((-hx * width_x, y, 0.0))
            rings.append([v_top, v_right, v_bot, v_left])

    for i in range(len(rings) - 1):
        r0 = rings[i]
        r1 = rings[i + 1]
        if len(r0) == 4 and len(r1) == 4:
            for k in range(4):
                kn = (k + 1) % 4
                bm.faces.new([r0[k], r0[kn], r1[kn], r1[k]])
        elif len(r0) == 4 and len(r1) == 1:
            for k in range(4):
                kn = (k + 1) % 4
                bm.faces.new([r0[k], r0[kn], r1[0]])

    if len(rings[0]) == 4:
        bm.faces.new(list(reversed(rings[0])))

    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(mesh)
    bm.free()
    if mat:
        obj.data.materials.append(mat)
    return obj


def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)

    mat_graphite = make_mat("SwordGraphite", (0.09, 0.10, 0.13), metallic=0.72, roughness=0.42)
    mat_silver = make_mat("SwordSilver", (0.48, 0.53, 0.60), metallic=0.92, roughness=0.24)
    mat_cyan = make_mat("SwordEnergyCyan", (0.14, 0.88, 1.00), metallic=0.10, roughness=0.15,
                        emission=(0.12, 0.90, 1.00), emission_strength=3.6)
    mat_core = make_mat("SwordEnergyCore", (0.75, 0.98, 1.00), metallic=0.05, roughness=0.10,
                        emission=(0.75, 0.98, 1.00), emission_strength=5.2)

    parts = []

    # 1. Ergonomic ribbed graphite handle (centered around Y=0 grip)
    parts.append(make_bevel_box("GripCore", (0.030, 0.21, 0.036), center=(0.0, 0.01, 0.0), bevel_w=0.004, mat=mat_graphite))
    for i in range(4):
        gy = -0.05 + i * 0.038
        parts.append(make_bevel_box(f"GripRib_{i}", (0.034, 0.012, 0.041), center=(0.0, gy, 0.0), bevel_w=0.002, mat=mat_silver))

    # 2. Weighted pommel + cyan power cell cap
    parts.append(make_bevel_box("PommelBase", (0.040, 0.032, 0.048), center=(0.0, 0.125, 0.0), bevel_w=0.004, mat=mat_silver))
    parts.append(make_bevel_box("PommelCell", (0.032, 0.016, 0.034), center=(0.0, 0.145, 0.0), bevel_w=0.002, mat=mat_cyan))

    # 3. Angled sci-fi crossguard & plasma emitter shroud
    parts.append(make_bevel_box("GuardHub", (0.046, 0.046, 0.062), center=(0.0, -0.105, 0.0), bevel_w=0.004, mat=mat_graphite))
    for sz in (-1.0, 1.0):
        parts.append(make_bevel_box(
            f"GuardWing_{sz}", (0.034, 0.034, 0.082),
            center=(0.0, -0.118, sz * 0.058),
            rot=(sz * 0.42, 0.0, 0.0),
            bevel_w=0.003, mat=mat_silver,
        ))
    parts.append(make_bevel_box("EmitterCore", (0.038, 0.032, 0.044), center=(0.0, -0.135, 0.0), bevel_w=0.003, mat=mat_cyan))

    # 4. Metallic blade spine / fuller ribs near base
    parts.append(make_bevel_box("BladeSpine", (0.018, 0.24, 0.022), center=(0.0, -0.25, 0.0), bevel_w=0.002, mat=mat_silver))

    # 5. Outer glowing cyan-blue energy blade (Y=-0.14 to Y=-0.92)
    outer_profile = [
        (-0.14, 0.032, 1.0),
        (-0.22, 0.038, 1.0),
        (-0.68, 0.030, 0.85),
        (-0.84, 0.018, 0.55),
        (-0.92, 0.000, 0.0),
    ]
    parts.append(make_blade_prism("EnergyBladeOuter", outer_profile, width_x=0.011, mat=mat_cyan))

    # 6. Bright white-cyan inner plasma core edge
    inner_profile = [
        (-0.14, 0.016, 1.0),
        (-0.68, 0.014, 0.80),
        (-0.88, 0.000, 0.0),
    ]
    parts.append(make_blade_prism("EnergyBladeCore", inner_profile, width_x=0.013, mat=mat_core))

    bpy.ops.object.select_all(action='DESELECT')
    for p in parts:
        p.select_set(True)
    bpy.context.view_layer.objects.active = parts[0]

    bpy.ops.export_scene.gltf(
        filepath=OUT_GLB,
        export_format='GLB',
        use_selection=True,
        export_yup=True,
        export_normals=True,
        export_texcoords=True,
    )
    print(f"Saved Energy Sword GLB -> {OUT_GLB} ({os.path.getsize(OUT_GLB)} bytes)")


if __name__ == "__main__":
    main()
