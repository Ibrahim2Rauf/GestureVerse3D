"""Build & bake Xenora Predator rigged GLB from Mixamo Mutant + native Mixamo creature mocap.

Exports:
  assets/models/enemies/xenora_predator.glb

Phase G Polish Upgrade:
  - Reshapes MutantMesh silhouette: swept alien cranial crest, sharp protruding jaw,
    slimmed/tapered biomechanical legs (eliminating baggy denim jeans look).
  - Welds articulated chitinous dorsal spine fins, cranial crest horns, and forearm scythes
    into the rigged mesh weighted cleanly to Spine1/Spine2/Head/ForeArm bones.
  - Restyles 2048x2048 diffuse & emissive maps with high-contrast dark obsidian biomechanical
    carapace plus glowing cyan cores and subtle electric-violet bioluminescent veins.
  - Applies a low, forward-leaning stalking posture to Idle & Walk clips while preserving
    Roar, Run, Attack, Hit, and Death ground contact and stride accuracy.
"""

import math
import os
import bmesh
import bpy
import numpy as np
from mathutils import Matrix, Quaternion, Vector

ROOT_DIR = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
SCRATCH_DIR = r"C:\Users\LENOVO\.gemini\antigravity\brain\90536dac-4706-47c9-98a1-a125b97d7cac\scratch\predator"
OUT_DIR = os.path.join(ROOT_DIR, "assets", "models", "enemies")
os.makedirs(OUT_DIR, exist_ok=True)
OUT_GLB = os.path.join(OUT_DIR, "xenora_predator.glb")
SRC_FBX = os.path.join(SCRATCH_DIR, "Mutant.fbx")

# (out_name, anim_fbx, step, is_cyclic, ground_calibrate, stalk_crouch)
CLIPS = [
    ("Idle",   os.path.join(SCRATCH_DIR, "Mutant_Breathing_Idle.fbx"), 2, True,  True,  True),
    ("Walk",   os.path.join(SCRATCH_DIR, "Mutant_Walking.fbx"),        1, True,  True,  True),
    ("Run",    os.path.join(SCRATCH_DIR, "Mutant_Run.fbx"),            1, True,  True,  True),
    ("Roar",   os.path.join(SCRATCH_DIR, "Mutant_Roaring.fbx"),        2, False, True,  False),
    ("Attack", os.path.join(SCRATCH_DIR, "Mutant_Swiping.fbx"),        1, False, True,  False),
    ("Hit",    os.path.join(SCRATCH_DIR, "Hit_Reaction.fbx"),          1, False, True,  False),
    ("Death",  os.path.join(SCRATCH_DIR, "Mutant_Dying.fbx"),          2, False, True,  False),
]

# Predatory forward-crouch offsets (world-space X pitch in degrees; +X in Blender leans forward -Y)
STALK_BONE_PITCH_DEG = {
    "mixamorig:Spine":  7.5,
    "mixamorig:Spine1": 9.0,
    "mixamorig:Spine2": 9.0,
    "mixamorig:Neck":  -16.0,
    "mixamorig:Head":  -6.5,
}


def add_chitin_blade(bm, dvert_layer, vg_index, uv_layer, base_c, fwd_dir, up_dir,
                     width, depth, length, uv_base=(0.04, 0.96), uv_tip=(0.96, 0.96)):
    """Create a sharp 4-sided diamond-section chitinous spine/blade weighted 100% to vg_index."""
    f = fwd_dir.normalized()
    u = up_dir.normalized()
    r = f.cross(u).normalized()
    u = r.cross(f).normalized()

    p0 = base_c + f * depth
    p1 = base_c + r * width
    p2 = base_c - f * depth
    p3 = base_c - r * width
    pt = base_c + u * length

    v0 = bm.verts.new(p0)
    v1 = bm.verts.new(p1)
    v2 = bm.verts.new(p2)
    v3 = bm.verts.new(p3)
    vt = bm.verts.new(pt)
    for v in (v0, v1, v2, v3, vt):
        v[dvert_layer][vg_index] = 1.0

    # Side blade faces (dark chitin base -> glowing cyan/violet razor tip)
    for a, b in ((v0, v1), (v1, v2), (v2, v3), (v3, v0)):
        face = bm.faces.new((a, b, vt))
        face.smooth = False
        face.loops[0][uv_layer].uv = uv_base
        face.loops[1][uv_layer].uv = uv_base
        face.loops[2][uv_layer].uv = uv_tip
    # Close base cap
    cap = bm.faces.new((v3, v2, v1, v0))
    for lp in cap.loops:
        lp[uv_layer].uv = uv_base


def reshape_predator_mesh(body_obj):
    """Give MutantMesh an elongated alien skull crest, sharper jaw, lean legs, and chitin fins."""
    mesh = body_obj.data
    for v in mesh.vertices:
        x, y, z = v.co.x, v.co.y, v.co.z
        # 1. Swept alien skull crest & narrower temples
        if z > 1.77:
            t = min(1.0, (z - 1.77) / 0.28)
            v.co.x = x * (1.0 - 0.14 * t)
            if y > -0.18:
                v.co.y = y + 0.14 * t
                v.co.z = z + 0.08 * t
        # 2. Protruding sharp alien jaw / mandible
        if 1.65 <= z <= 1.81 and y < -0.17:
            jt = min(1.0, (-0.17 - y) / 0.10)
            v.co.y -= 0.065 * jt
            v.co.x *= (1.0 - 0.18 * jt)
        # 3. Taper baggy denim pants into lean armored predator limbs
        if 0.22 <= z <= 0.98 and abs(x) > 0.03:
            cx = (0.155 if x > 0 else -0.155)
            cy = -0.048
            # Peak slimming around thigh/hip pocket flare & lower calf cuff
            leg_t = math.sin(min(1.0, max(0.0, (z - 0.22) / 0.76)) * math.pi)
            pull = 0.22 + 0.08 * leg_t
            v.co.x = cx + (x - cx) * (1.0 - pull)
            v.co.y = cy + (y - cy) * (1.0 - pull * 0.78)
            if 0.48 <= z <= 0.62 and y < -0.07:
                v.co.y -= 0.025

    bm = bmesh.new()
    bm.from_mesh(mesh)
    bm.verts.ensure_lookup_table()
    dvert_layer = bm.verts.layers.deform.verify()
    uv_layer = bm.loops.layers.uv.verify()

    def vg(name):
        g = body_obj.vertex_groups.get(name)
        return g.index if g else 0

    # Cranial crest horns (cyan glowing tips)
    for sx in (-1.0, 1.0):
        add_chitin_blade(
            bm, dvert_layer, vg("mixamorig:Head"), uv_layer,
            base_c=Vector((sx * 0.085, -0.09, 1.91)),
            fwd_dir=Vector((sx * 0.25, -0.95, 0.20)),
            up_dir=Vector((sx * 0.22, 0.85, 0.85)),
            width=0.042, depth=0.065, length=0.34,
            uv_base=(0.04, 0.96), uv_tip=(0.96, 0.96),
        )

    # Dorsal spine fins along Spine2 / Spine1 (cyan + violet tips)
    dorsal_specs = [
        ("mixamorig:Spine2", Vector((0.0, 0.09, 1.66)), Vector((0.0, 0.72, 0.82)), 0.042, 0.085, 0.30, (0.96, 0.96)),
        ("mixamorig:Spine2", Vector((0.0, 0.11, 1.50)), Vector((0.0, 0.84, 0.65)), 0.038, 0.078, 0.27, (0.88, 0.96)),
        ("mixamorig:Spine1", Vector((0.0, 0.09, 1.35)), Vector((0.0, 0.90, 0.50)), 0.032, 0.068, 0.22, (0.96, 0.96)),
    ]
    for bname, bc, udir, w, d, ln, uv_t in dorsal_specs:
        add_chitin_blade(
            bm, dvert_layer, vg(bname), uv_layer,
            base_c=bc, fwd_dir=Vector((0.0, -0.35, 0.92)), up_dir=udir,
            width=w, depth=d, length=ln, uv_base=(0.04, 0.96), uv_tip=uv_t,
        )

    # Forearm scythe blades (anchored cleanly on LeftForeArm / RightForeArm)
    for sx, bname in ((1.0, "mixamorig:LeftForeArm"), (-1.0, "mixamorig:RightForeArm")):
        add_chitin_blade(
            bm, dvert_layer, vg(bname), uv_layer,
            base_c=Vector((sx * 0.72, 0.075, 1.62)),
            fwd_dir=Vector((sx * 0.45, -0.85, 0.10)),
            up_dir=Vector((-sx * 0.55, 0.65, 0.55)),
            width=0.035, depth=0.075, length=0.32,
            uv_base=(0.04, 0.96), uv_tip=(0.96, 0.96),
        )

    bm.to_mesh(mesh)
    bm.free()
    mesh.update()


def restyle_predator_textures(body_obj):
    mat = bpy.data.materials.get("mutant_M") or (body_obj.data.materials[0] if body_obj.data.materials else None)
    diff_img = None
    if mat and mat.use_nodes:
        bsdf = next((n for n in mat.node_tree.nodes if n.type == 'BSDF_PRINCIPLED'), None)
        if bsdf and bsdf.inputs["Base Color"].is_linked:
            src_node = bsdf.inputs["Base Color"].links[0].from_node
            if src_node.type == 'TEX_IMAGE':
                diff_img = src_node.image
    if not diff_img:
        diff_img = bpy.data.images.get("file1") or (bpy.data.images[0] if bpy.data.images else None)
    if not diff_img:
        raise RuntimeError("Mutant diffuse texture missing")

    w, h = diff_img.size[0], diff_img.size[1]
    arr = np.array(diff_img.pixels[:], dtype=np.float32).reshape((h, w, 4))
    rgb = arr[:, :, :3]
    r, g, b = rgb[:, :, 0], rgb[:, :, 1], rgb[:, :, 2]
    lum = 0.299 * r + 0.587 * g + 0.114 * b

    # True cyan crystals/claws/eyes (g ~= b, low r) vs denim (b >> g)
    is_cyan_core = (b > 0.36) & (g > 0.34) & (r < 0.24) & ((b + g) > r * 3.0) & (b < g * 1.28)
    is_cyan_rim = (~is_cyan_core) & (b > 0.28) & (g > 0.26) & (r < 0.20) & ((b + g) > r * 2.8) & (b < g * 1.22)
    is_denim = (~is_cyan_core) & (~is_cyan_rim) & (b > r * 1.08) & (lum < 0.48)

    out = rgb.copy()

    # Lift biomechanical carapace contrast so twilight sunlight reveals every muscle/rib/chitin plate
    carapace_t = np.clip(lum / 0.62, 0.0, 1.0)
    out[:, :, 0] = np.clip(0.085 + 0.28 * (carapace_t ** 1.15), 0.06, 0.42)
    out[:, :, 1] = np.clip(0.092 + 0.30 * (carapace_t ** 1.15), 0.065, 0.45)
    out[:, :, 2] = np.clip(0.125 + 0.35 * (carapace_t ** 1.10), 0.085, 0.52)

    # Restyle pants UV region into striated dark obsidian-indigo chitin armor plates
    denim_t = np.clip((lum - 0.04) / 0.32, 0.0, 1.0)
    out[is_denim, 0] = np.clip(0.065 + 0.16 * (denim_t[is_denim] ** 1.2), 0.05, 0.26)
    out[is_denim, 1] = np.clip(0.072 + 0.18 * (denim_t[is_denim] ** 1.2), 0.055, 0.28)
    out[is_denim, 2] = np.clip(0.105 + 0.23 * (denim_t[is_denim] ** 1.15), 0.075, 0.35)

    # Boost glowing cyan crystals & eyes
    out[is_cyan_core, 0] = 0.14
    out[is_cyan_core, 1] = np.clip(g[is_cyan_core] * 1.3 + 0.35, 0.62, 1.0)
    out[is_cyan_core, 2] = 1.0

    # Subtle electric-violet bioluminescent vein rims around crystals & torso fissures
    out[is_cyan_rim, 0] = 0.52
    out[is_cyan_rim, 1] = 0.22
    out[is_cyan_rim, 2] = 0.94

    em_rgb = np.zeros((h, w, 3), dtype=np.float32)
    em_strength = np.clip((b[is_cyan_core] + g[is_cyan_core] - 0.45) * 1.4, 0.35, 1.0)
    em_rgb[is_cyan_core, 0] = 0.10 * em_strength
    em_rgb[is_cyan_core, 1] = 0.88 * em_strength
    em_rgb[is_cyan_core, 2] = 1.00 * em_strength

    em_rgb[is_cyan_rim, 0] = 0.48
    em_rgb[is_cyan_rim, 1] = 0.16
    em_rgb[is_cyan_rim, 2] = 0.88

    # Paint clean corner swatches for sculpted blades/horns (note Blender Y=0 is bottom row)
    s_sz = max(16, h // 32)
    # Dark obsidian chitin swatch at (u in [0, 0.08], v in [0.92, 1.0]) -> top rows, left cols
    out[h - s_sz:, :s_sz, :] = [0.09, 0.10, 0.15]
    em_rgb[h - s_sz:, :s_sz, :] = [0.0, 0.0, 0.0]
    # Bright cyan energy tip swatch at (u in [0.92, 1.0], v in [0.92, 1.0])
    out[h - s_sz:, w - s_sz:, :] = [0.18, 0.94, 1.0]
    em_rgb[h - s_sz:, w - s_sz:, :] = [0.15, 0.94, 1.0]
    # Subtle violet bioluminescent tip swatch at (u in [0.84, 0.92], v in [0.92, 1.0])
    out[h - s_sz:, w - 2 * s_sz:w - s_sz, :] = [0.58, 0.24, 0.98]
    em_rgb[h - s_sz:, w - 2 * s_sz:w - s_sz, :] = [0.58, 0.22, 1.0]

    arr[:, :, :3] = out
    diff_img.pixels[:] = arr.ravel().tolist()
    diff_img.pack()

    em_img = bpy.data.images.new("predator_emissive", width=w, height=h, alpha=False)
    em_rgba = np.ones((h, w, 4), dtype=np.float32)
    em_rgba[:, :, :3] = em_rgb
    em_img.pixels[:] = em_rgba.ravel().tolist()
    em_img.pack()

    mat = bpy.data.materials.get("mutant_M")
    if mat and mat.use_nodes:
        nt = mat.node_tree
        bsdf = next((n for n in nt.nodes if n.type == 'BSDF_PRINCIPLED'), None)
        if bsdf:
            if "Roughness" in bsdf.inputs:
                bsdf.inputs["Roughness"].default_value = 0.48
            if "Metallic" in bsdf.inputs:
                bsdf.inputs["Metallic"].default_value = 0.22
            em_tex = nt.nodes.new("ShaderNodeTexImage")
            em_tex.image = em_img
            if "Emission Color" in bsdf.inputs:
                nt.links.new(em_tex.outputs["Color"], bsdf.inputs["Emission Color"])
            if "Emission Strength" in bsdf.inputs:
                bsdf.inputs["Emission Strength"].default_value = 2.4


def min_mesh_z(mesh_obj):
    depsgraph = bpy.context.evaluated_depsgraph_get()
    eval_obj = mesh_obj.evaluated_get(depsgraph)
    mesh = eval_obj.to_mesh()
    mw = eval_obj.matrix_world
    min_z = 1e9
    for v in mesh.vertices:
        wz = (mw @ v.co).z
        if wz < min_z:
            min_z = wz
    eval_obj.to_mesh_clear()
    return min_z


def build_depth_order(arm_obj):
    by_depth = []
    remaining = set(arm_obj.pose.bones.keys())
    depth = 0
    while remaining:
        layer = []
        for bname in list(remaining):
            pb = arm_obj.pose.bones[bname]
            if pb.parent is None or pb.parent.name not in remaining:
                layer.append(bname)
        by_depth.append(sorted(layer))
        remaining.difference_update(layer)
        depth += 1
        if depth > 64:
            break
    return by_depth


def main():
    base_glb = os.path.join(SCRATCH_DIR, "Mutant_base.glb")
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=SRC_FBX)
    bpy.ops.export_scene.gltf(
        filepath=base_glb,
        export_format='GLB',
        export_yup=True,
        export_animations=False,
    )

    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=base_glb)

    for o in list(bpy.context.scene.objects):
        if o.type == 'MESH' and 'Icosphere' in o.name:
            bpy.data.objects.remove(o, do_unlink=True)

    arm_obj = next(o for o in bpy.data.objects if o.type == 'ARMATURE')
    meshes = [o for o in bpy.data.objects if o.type == 'MESH']

    bpy.context.view_layer.update()
    for obj in meshes:
        mw = obj.matrix_world.copy()
        obj.parent = None
        obj.matrix_world = Matrix.Identity(4)
        obj.data.transform(mw)

    bpy.ops.object.select_all(action='DESELECT')
    arm_obj.select_set(True)
    bpy.context.view_layer.objects.active = arm_obj
    arm_obj.scale = (
        arm_obj.scale[0] * 1.10,
        arm_obj.scale[1] * 1.10,
        arm_obj.scale[2] * 1.10,
    )
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    bpy.context.view_layer.update()
    for obj in meshes:
        obj.parent = arm_obj
        obj.matrix_parent_inverse = Matrix.Identity(4)
        obj.location = (0.0, 0.0, 0.0)
        obj.rotation_euler = (0.0, 0.0, 0.0)
        obj.scale = (1.0, 1.0, 1.0)
    bpy.context.view_layer.update()

    body_obj = next(o for o in meshes if "Mutant" in o.name)
    reshape_predator_mesh(body_obj)
    restyle_predator_textures(body_obj)

    for act in list(bpy.data.actions):
        bpy.data.actions.remove(act)
    if not arm_obj.animation_data:
        arm_obj.animation_data_create()

    tgt_rest_w = {
        pb.name: (arm_obj.matrix_world @ pb.bone.matrix_local).to_3x3().normalized()
        for pb in arm_obj.pose.bones
    }
    hips_rest_w = tgt_rest_w["mixamorig:Hips"]
    hips_rest_inv = hips_rest_w.inverted()
    bones_by_depth = build_depth_order(arm_obj)

    for pb in arm_obj.pose.bones:
        pb.rotation_mode = 'QUATERNION'
        pb.location = (0.0, 0.0, 0.0)
        pb.rotation_quaternion = (1.0, 0.0, 0.0, 0.0)
        pb.scale = (1.0, 1.0, 1.0)
    bpy.context.view_layer.update()
    rest_hips_z = (arm_obj.matrix_world @ arm_obj.pose.bones["mixamorig:Hips"].matrix).translation.z

    stalk_quats = {
        b: Quaternion((1.0, 0.0, 0.0), math.radians(deg))
        for b, deg in STALK_BONE_PITCH_DEG.items()
    }

    baked_names = set()
    for out_name, fbx_path, step, is_cyclic, ground_cal, stalk_crouch in CLIPS:
        before_objs = set(bpy.data.objects)
        before_acts = set(bpy.data.actions)
        bpy.ops.import_scene.fbx(filepath=fbx_path)
        new_objs = [o for o in bpy.data.objects if o not in before_objs]
        new_acts = [a for a in bpy.data.actions if a not in before_acts]

        src_arm = next(o for o in new_objs if o.type == 'ARMATURE')
        src_act = src_arm.animation_data.action if (src_arm.animation_data and src_arm.animation_data.action) else new_acts[0]
        f_start = int(round(src_act.frame_range[0]))
        f_end = int(round(src_act.frame_range[1]))

        sample_frames = list(range(f_start, f_end + 1, step))
        if sample_frames[-1] != f_end:
            sample_frames.append(f_end)

        sampled = []
        raw_xy = []
        for f in sample_frames:
            bpy.context.scene.frame_set(f)
            bpy.context.view_layer.update()
            hips_pb = src_arm.pose.bones.get("mixamorig:Hips")
            hips_pos_w = (src_arm.matrix_world @ hips_pb.matrix).translation
            raw_xy.append((hips_pos_w.x, hips_pos_w.y))
            rots = {}
            for pb in src_arm.pose.bones:
                if pb.name in tgt_rest_w:
                    q = (src_arm.matrix_world @ pb.matrix).to_3x3().normalized().to_quaternion()
                    if stalk_crouch and pb.name in stalk_quats:
                        q = stalk_quats[pb.name] @ q
                    rots[pb.name] = q
            sampled.append({"z": hips_pos_w.z, "rots": rots})

        stride = 0.0
        if len(raw_xy) >= 2:
            dx = raw_xy[-1][0] - raw_xy[0][0]
            dy = raw_xy[-1][1] - raw_xy[0][1]
            stride = math.hypot(dx, dy)

        baked_frames = []
        for s in sampled:
            dz = s["z"] - rest_hips_z
            baked_frames.append({"dw": Vector((0.0, 0.0, dz)), "rots": s["rots"]})

        n_samples = len(baked_frames)
        if is_cyclic and n_samples >= 4:
            dw0 = baked_frames[0]["dw"].copy()
            r0 = baked_frames[0]["rots"]
            blend_len = min(3, n_samples // 4)
            for idx in range(blend_len):
                k = n_samples - blend_len + idx
                alpha = float(idx + 1) / float(blend_len)
                dvk = baked_frames[k]["dw"]
                for axis in range(3):
                    dvk[axis] = dvk[axis] * (1.0 - alpha) + dw0[axis] * alpha
                rk = baked_frames[k]["rots"]
                for bname in rk:
                    if bname in r0:
                        rk[bname] = rk[bname].slerp(r0[bname], alpha)

        out_act = bpy.data.actions.new(name=out_name)
        arm_obj.animation_data.use_nla = False
        arm_obj.animation_data.action = out_act
        if hasattr(out_act, "slots") and len(out_act.slots) == 0:
            slot = out_act.slots.new(id_type='OBJECT', name=arm_obj.name)
            arm_obj.animation_data.action_slot = slot

        for pb in arm_obj.pose.bones:
            pb.rotation_mode = 'QUATERNION'
            pb.location = (0.0, 0.0, 0.0)
            pb.rotation_quaternion = (1.0, 0.0, 0.0, 0.0)
            pb.scale = (1.0, 1.0, 1.0)
        bpy.context.view_layer.update()

        hips_pb = arm_obj.pose.bones["mixamorig:Hips"]
        foot_mins = []
        for out_f, fdata in enumerate(baked_frames):
            dw = fdata["dw"]
            desired_w = fdata["rots"]
            for depth_bones in bones_by_depth:
                for bname in depth_bones:
                    pb = arm_obj.pose.bones[bname]
                    if bname == "mixamorig:Hips":
                        pb.location = hips_rest_inv @ dw
                        pb.keyframe_insert(data_path="location", frame=out_f)
                    if bname in desired_w:
                        if pb.parent:
                            ppw = (arm_obj.matrix_world @ pb.parent.matrix).to_3x3().normalized()
                            prw = tgt_rest_w[pb.parent.name]
                            rel_rest = prw.inverted() @ tgt_rest_w[bname]
                            basis = (ppw @ rel_rest).inverted() @ desired_w[bname].to_matrix()
                        else:
                            basis = tgt_rest_w[bname].inverted() @ desired_w[bname].to_matrix()
                        pb.rotation_quaternion = basis.to_quaternion()
                bpy.context.view_layer.update()
            for pb in arm_obj.pose.bones:
                pb.keyframe_insert(data_path="rotation_quaternion", frame=out_f)
            if ground_cal:
                foot_mins.append(min_mesh_z(body_obj))

        if is_cyclic and n_samples >= 4:
            bpy.context.scene.frame_set(0)
            q_frame0 = {pb.name: pb.rotation_quaternion.copy() for pb in arm_obj.pose.bones}
            for pb in arm_obj.pose.bones:
                pb.rotation_quaternion = q_frame0[pb.name]
                pb.keyframe_insert(data_path="rotation_quaternion", frame=n_samples - 1)

        if ground_cal and foot_mins:
            global_shift = -min(foot_mins)
            for out_f, (fdata, fmz) in enumerate(zip(baked_frames, foot_mins)):
                adj_z = fmz + global_shift
                pull_thresh = 0.04 if out_name != "Death" else 0.0
                stance_pull = -adj_z if adj_z < pull_thresh else 0.0
                dw = fdata["dw"]
                dw_cal = Vector((dw.x, dw.y, dw.z + global_shift + stance_pull))
                hips_pb.location = hips_rest_inv @ dw_cal
                hips_pb.keyframe_insert(data_path="location", frame=out_f)

        track = arm_obj.animation_data.nla_tracks.new()
        track.name = out_name
        strip = track.strips.new(out_name, 0, out_act)
        strip.action_frame_start = 0
        strip.action_frame_end = max(1, n_samples - 1)
        baked_names.add(out_name)
        print(
            f"  Baked '{out_name:6s}': {n_samples:3d} frames (step={step}) | stride={stride:.3f}m "
            f"| minZ={(min(foot_mins) if foot_mins else 0.0):.4f}m"
        )

        for o in new_objs:
            bpy.data.objects.remove(o, do_unlink=True)
        for a in new_acts:
            if a.name in bpy.data.actions:
                bpy.data.actions.remove(a)

    for act in list(bpy.data.actions):
        if act.name not in baked_names:
            bpy.data.actions.remove(act)

    arm_obj.animation_data.action = None
    arm_obj.animation_data.use_nla = True

    bpy.ops.object.select_all(action='DESELECT')
    arm_obj.select_set(True)
    for o in meshes:
        o.select_set(True)
    bpy.context.view_layer.objects.active = arm_obj

    bpy.ops.export_scene.gltf(
        filepath=OUT_GLB,
        export_format='GLB',
        use_selection=True,
        export_yup=True,
        export_normals=True,
        export_tangents=True,
        export_texcoords=True,
        export_animations=True,
        export_nla_strips=True,
        export_anim_single_armature=True,
        export_bake_animation=True,
    )
    print(f"Saved Xenora Predator GLB -> {OUT_GLB} ({os.path.getsize(OUT_GLB)} bytes)")


if __name__ == "__main__":
    main()
