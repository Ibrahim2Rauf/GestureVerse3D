"""Build & bake Commander Apex rigged GLB from Mixamo Vanguard + tactical Mixamo mocap.

Phase E2 + Phase F1 Locomotion & Weapon-Ready Upgrade:
  - Lower Body (Hips, Legs, Spine) preserved 100% from approved Phase E2 grounded locomotion:
      Idle: Breathing_Idle.fbx
      Walk: Walking_16.fbx (1.788m raw / 1.842m scaled heavy armored stride)
      Run:  Sprint.fbx (3.356m raw / 3.457m scaled forward-leaning sprint)
      Jump: Jump.fbx (f=20..35)
      Fall: Falling_Idle.fbx
      Land: Fall_A_Land_To_Standing_Idle_01.fbx (f=4..22)
  - Upper Body (Spine1, Spine2, Neck, Head, Left/Right Shoulders, Arms, Hands, Fingers)
    layered smoothly from straight-ahead two-hand Mixamo Rifle carry clips:
      Idle / Fall / Land -> Rifle_Idle_4.fbx / Rifle_Idle_5.fbx (low-ready tactical carry)
      Walk -> Walk_With_Rifle_3.fbx (waist/chest two-hand patrol carry)
      Run / Jump -> Rifle_Run.fbx (athletic diagonal chest sprint carry)
  - Exact Analytic 2-Bone Left-Arm IK locks LeftHand palm directly onto the rifle foregrip
    (+0.31m ahead of RightHand pistol-grip socket) across 100% of frames, with natural finger wrap.
"""

import math
import os
import bpy
import numpy as np
from mathutils import Matrix, Quaternion, Vector

ROOT_DIR = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
CAND_BASE = r"C:\Users\LENOVO\.gemini\antigravity\brain\90536dac-4706-47c9-98a1-a125b97d7cac\scratch\candidates"
CAND_LOCO = r"C:\Users\LENOVO\.gemini\antigravity\brain\90536dac-4706-47c9-98a1-a125b97d7cac\scratch\loco_cands"
CAND_RIFLE = r"C:\Users\LENOVO\.gemini\antigravity\brain\90536dac-4706-47c9-98a1-a125b97d7cac\scratch\rifle_anims"
CAND_SWORD = r"C:\Users\LENOVO\.gemini\antigravity\brain\90536dac-4706-47c9-98a1-a125b97d7cac\scratch\sword_anims"
OUT_DIR = os.path.join(ROOT_DIR, "assets", "models", "character")
os.makedirs(OUT_DIR, exist_ok=True)
OUT_GLB = os.path.join(OUT_DIR, "commander_apex.glb")
SRC_MESH_GLB = os.path.join(CAND_BASE, "Vanguard.glb")

# Rifle socket in RightHand bone-local space (Blender Z-up bone-local meters):
#   Pistol grip palm sits at (0.0, +0.088, +0.018) along RightHand wrist->fingers (+Y_bone).
#   Barrel points along +Y_bone (+0.31m forward -> Foregrip center at (0, +0.398, +0.018)).
#   Rifle UP (+Z_bl / +Y_gltf) aligns closely with thumb/radial side (+X_bone with slight +Z palm roll).
GRIP_IN_RHAND = Vector((0.004, 0.092, 0.028))
BARREL_FWD_IN_RHAND = Vector((-0.08, 0.990, -0.11)).normalized()
RIFLE_UP_IN_RHAND = Vector((0.94, 0.04, 0.34)).normalized()
FOREGRIP_OFFSET_FROM_GRIP = 0.305  # matches energy_rifle.glb Y=-0.32m foregrip center

# Build exact RightHand-local socket basis (rifle X=right, rifle Y_bl=-fwd, rifle Z_bl=up)
def get_rifle_socket_matrix_blender():
    fwd = BARREL_FWD_IN_RHAND
    right = fwd.cross(RIFLE_UP_IN_RHAND).normalized()
    up = right.cross(fwd).normalized()
    # generate_energy_rifle.py has rifle right=+X, rifle fwd=-Y, rifle up=+Z
    rot_m = Matrix((
        (right.x, -fwd.x, up.x, GRIP_IN_RHAND.x),
        (right.y, -fwd.y, up.y, GRIP_IN_RHAND.y),
        (right.z, -fwd.z, up.z, GRIP_IN_RHAND.z),
        (0.0,     0.0,    0.0,  1.0),
    ))
    return rot_m

RIFLE_SOCKET_BL = get_rifle_socket_matrix_blender()

# Upper body bone masks for smooth locomotion + rifle layering
UPPER_FULL = {
    "mixamorig:Spine2", "mixamorig:Neck", "mixamorig:Head",
    "mixamorig:LeftShoulder", "mixamorig:LeftArm", "mixamorig:LeftForeArm", "mixamorig:LeftHand",
    "mixamorig:RightShoulder", "mixamorig:RightArm", "mixamorig:RightForeArm", "mixamorig:RightHand",
}
UPPER_HALF = {"mixamorig:Spine1"}

# Finger curl weights (positive local Z/X wrap around grip & foregrip)
FINGER_BASES = ["Index", "Middle", "Ring", "Pinky"]

# (out_name, lower_path, upper_path, step, frame_win, is_cyclic, ground_calibrate, upper_pitch_deg)
CLIPS = [
    ("Idle",    os.path.join(CAND_BASE, "Breathing_Idle.fbx"),               os.path.join(CAND_RIFLE, "Rifle_Idle_5.fbx"),      2, None,     True,  True,   0.0),
    ("Walk",    os.path.join(CAND_LOCO, "Walking_16.fbx"),                   os.path.join(CAND_RIFLE, "Walk_With_Rifle_3.fbx"), 1, None,     True,  True,   0.0),
    ("Run",     os.path.join(CAND_LOCO, "Sprint.fbx"),                       os.path.join(CAND_RIFLE, "Rifle_Run.fbx"),         1, None,     True,  True,   4.0),
    ("Jump",    os.path.join(CAND_BASE, "Jump.fbx"),                         os.path.join(CAND_RIFLE, "Rifle_Run.fbx"),         1, (20, 35), False, False,  0.0),
    ("Fall",    os.path.join(CAND_BASE, "Falling_Idle.fbx"),                 os.path.join(CAND_RIFLE, "Rifle_Idle_5.fbx"),      1, None,     True,  False,  6.0),
    ("Land",    os.path.join(CAND_LOCO, "Fall_A_Land_To_Standing_Idle_01.fbx"), os.path.join(CAND_RIFLE, "Rifle_Idle_5.fbx"),   1, (4, 22),  False, True,  10.0),
    ("Slide",   os.path.join(CAND_RIFLE, "Running_Slide.fbx"),               os.path.join(CAND_RIFLE, "Rifle_Idle_5.fbx"),      1, (8, 32),  False, True,  -8.0),
    ("AimIdle",   os.path.join(CAND_BASE, "Breathing_Idle.fbx"),               os.path.join(CAND_RIFLE, "Rifle_Aiming_Idle.fbx"), 4, (1, 73),  True,  True,   0.0),
    ("AimWalk",   os.path.join(CAND_LOCO, "Walking_16.fbx"),                   os.path.join(CAND_RIFLE, "Rifle_Aiming_Idle.fbx"), 1, None,     True,  True,   0.0),
    ("Recoil",     os.path.join(CAND_BASE, "Breathing_Idle.fbx"),               os.path.join(CAND_RIFLE, "Rifle_Aiming_Idle.fbx"), 4, (1, 17),  False, True,  -7.5),
    ("HipRecoil",  os.path.join(CAND_BASE, "Breathing_Idle.fbx"),               os.path.join(CAND_RIFLE, "Rifle_Aiming_Idle.fbx"), 4, (1, 17),  False, True, -15.0),
    ("SwordIdle",  os.path.join(CAND_BASE, "Breathing_Idle.fbx"),               os.path.join(CAND_SWORD, "Sword_And_Shield_Idle.fbx"), 2, None, True, True, 0.0),
    ("SwordWalk",  os.path.join(CAND_LOCO, "Walking_16.fbx"),                   os.path.join(CAND_SWORD, "Sword_And_Shield_Walk.fbx"), 1, None, True, True, 0.0),
    ("SwordRun",   os.path.join(CAND_LOCO, "Sprint.fbx"),                       os.path.join(CAND_SWORD, "Run_With_Sword.fbx"),        1, None, True, True, 4.0),
    ("SwordLight",    os.path.join(CAND_BASE, "Breathing_Idle.fbx"),               os.path.join(CAND_SWORD, "Sword_And_Shield_Slash_3.fbx"), 1, (4, 34), False, True, 0.0),
    ("SwordLight2",   os.path.join(CAND_BASE, "Breathing_Idle.fbx"),               os.path.join(CAND_SWORD, "Stable_Sword_Outward_Slash.fbx"), 2, (8, 86), False, True, 0.0),
    ("SwordHeavy",    os.path.join(CAND_BASE, "Breathing_Idle.fbx"),               os.path.join(CAND_SWORD, "Sword_And_Shield_Attack_2.fbx"), 1, (6, 52), False, True, 0.0),
    ("SwordUltimate", os.path.join(CAND_SWORD, "Great_Sword_High_Spin_Attack.fbx"), os.path.join(CAND_SWORD, "Great_Sword_High_Spin_Attack.fbx"), 3, (1, 130), False, True, 0.0),
]

SWORD_UPPER_RIGHT = {
    "mixamorig:Spine2", "mixamorig:Neck", "mixamorig:Head",
    "mixamorig:RightShoulder", "mixamorig:RightArm", "mixamorig:RightForeArm", "mixamorig:RightHand",
}


def restyle_vanguard_texture(body_obj):
    img = bpy.data.images.get("vanguard_diffuse1")
    if not img:
        raise RuntimeError("vanguard_diffuse1 texture missing from Vanguard.glb")
    w, h = img.size[0], img.size[1]
    arr = np.array(img.pixels[:], dtype=np.float32).reshape((h, w, 4))
    rgb = arr[:, :, :3]
    r, g, b = rgb[:, :, 0], rgb[:, :, 1], rgb[:, :, 2]
    lum = 0.299 * r + 0.587 * g + 0.114 * b

    is_red_accent = (r > 0.25) & (r > g * 2.0) & (r > b * 2.0)
    is_tan_armor = (~is_red_accent) & (lum > 0.36) & ((r - b) > 0.02)
    is_dark = (~is_red_accent) & (~is_tan_armor)

    out = rgb.copy()
    armor_t = np.clip((lum - 0.36) / 0.48, 0.0, 1.0)
    gunmetal = 0.14 + 0.30 * (armor_t ** 1.1)
    out[is_tan_armor, 0] = gunmetal[is_tan_armor] * 0.94
    out[is_tan_armor, 1] = gunmetal[is_tan_armor] * 0.98
    out[is_tan_armor, 2] = gunmetal[is_tan_armor] * 1.06

    out[is_dark, 0] = np.clip(r[is_dark] * 0.65, 0.02, 0.18)
    out[is_dark, 1] = np.clip(g[is_dark] * 0.68, 0.024, 0.20)
    out[is_dark, 2] = np.clip(b[is_dark] * 0.78, 0.032, 0.24)

    em_mask = np.zeros((h, w), dtype=np.float32)
    mesh = body_obj.data
    mesh.calc_loop_triangles()
    uv_layer = mesh.uv_layers.active.data
    verts = mesh.vertices
    for tri in mesh.loop_triangles:
        tc = tri.center
        if tc.z < 1.24:
            continue
        uvs = [uv_layer[li].uv for li in tri.loops]
        p0, p1, p2 = [verts[vi].co for vi in tri.vertices]
        u0_px = max(0, int(min(u.x for u in uvs) * w))
        u1_px = min(w, int(max(u.x for u in uvs) * w) + 2)
        v0_px = max(0, int(min(u.y for u in uvs) * h))
        v1_px = min(h, int(max(u.y for u in uvs) * h) + 2)
        if u1_px <= u0_px or v1_px <= v0_px:
            continue
        if tc.z > 1.54:
            sub_red = is_red_accent[v0_px:v1_px, u0_px:u1_px]
            em_mask[v0_px:v1_px, u0_px:u1_px] = np.maximum(
                em_mask[v0_px:v1_px, u0_px:u1_px], sub_red.astype(np.float32) * 0.90)
        if (tc.y < -0.09 and abs(tc.x) < 0.08 and 1.28 < tc.z < 1.44) or (
            tc.y > 0.06 and abs(tc.x) < 0.16 and 1.24 < tc.z < 1.56
        ):
            ua, ub, uc = uvs[0].x * w, uvs[1].x * w, uvs[2].x * w
            va, vb, vc = uvs[0].y * h, uvs[1].y * h, uvs[2].y * h
            det = (vb - vc) * (ua - uc) + (uc - ub) * (va - vc)
            if abs(det) < 1e-6:
                continue
            ys, xs = np.mgrid[v0_px:v1_px, u0_px:u1_px]
            l1 = ((vb - vc) * (xs + 0.5 - uc) + (uc - ub) * (ys + 0.5 - vc)) / det
            l2 = ((vc - va) * (xs + 0.5 - uc) + (ua - uc) * (ys + 0.5 - vc)) / det
            l3 = 1.0 - l1 - l2
            inside = (l1 >= -0.05) & (l2 >= -0.05) & (l3 >= -0.05)
            wx = l1 * p0.x + l2 * p1.x + l3 * p2.x
            wy = l1 * p0.y + l2 * p1.y + l3 * p2.y
            wz = l1 * p0.z + l2 * p1.z + l3 * p2.z

            d_chest = np.sqrt(wx * wx + (wz - 1.355) ** 2)
            chest_core = inside & (wy < -0.09) & (d_chest < 0.024)
            back_spine = inside & (wy > 0.08) & (np.abs(wx) < 0.011) & (wz > 1.28) & (wz < 1.47)
            back_rails = inside & (wy > 0.08) & (np.abs(np.abs(wx) - 0.112) < 0.008) & (wz > 1.41) & (wz < 1.53)
            g_mask = np.where(chest_core, np.clip(1.0 - d_chest / 0.024, 0.35, 1.0), 0.0)
            g_mask = np.maximum(g_mask, np.where(back_spine | back_rails, 0.95, 0.0))
            em_mask[v0_px:v1_px, u0_px:u1_px] = np.maximum(em_mask[v0_px:v1_px, u0_px:u1_px], g_mask.astype(np.float32))

    waist_red = is_red_accent & (em_mask < 0.1)
    out[waist_red, 0] = 0.06
    out[waist_red, 1] = 0.14
    out[waist_red, 2] = 0.20

    glow_px = em_mask > 0.2
    out[glow_px, 0] = 0.08
    out[glow_px, 1] = 0.86
    out[glow_px, 2] = 1.00

    arr[:, :, :3] = np.clip(out, 0.0, 1.0)
    img.pixels.foreach_set(arr.ravel())
    img.pack()

    body_mat = bpy.data.materials.get("VanguardBodyMat")
    if body_mat and body_mat.use_nodes:
        bsdf = body_mat.node_tree.nodes.get("Principled BSDF")
        if bsdf:
            bsdf.inputs["Metallic"].default_value = 0.58
            bsdf.inputs["Roughness"].default_value = 0.35

    visor_mat = bpy.data.materials.get("Vanguard_VisorMat")
    if visor_mat and visor_mat.use_nodes:
        nt = visor_mat.node_tree
        bsdf = nt.nodes.get("Principled BSDF")
        for node in list(nt.nodes):
            if node.type == 'TEX_IMAGE' or node.type == 'NORMAL_MAP':
                nt.nodes.remove(node)
        if bsdf:
            bsdf.inputs["Base Color"].default_value = (0.06, 0.86, 1.0, 1.0)
            bsdf.inputs["Metallic"].default_value = 0.12
            bsdf.inputs["Roughness"].default_value = 0.08
            if "Emission Color" in bsdf.inputs:
                bsdf.inputs["Emission Color"].default_value = (0.06, 0.86, 1.0, 1.0)
            if "Emission Strength" in bsdf.inputs:
                bsdf.inputs["Emission Strength"].default_value = 2.0

    em_img = bpy.data.images.new("vanguard_emissive", width=w, height=h)
    em_arr = np.zeros((h, w, 4), dtype=np.float32)
    em_arr[:, :, 0] = 0.06 * em_mask
    em_arr[:, :, 1] = 0.84 * em_mask
    em_arr[:, :, 2] = 1.00 * em_mask
    em_arr[:, :, 3] = 1.0
    em_img.pixels.foreach_set(em_arr.ravel())
    em_img.pack()
    if body_mat and body_mat.use_nodes and "Emission Color" in body_mat.node_tree.nodes["Principled BSDF"].inputs:
        tex_node = body_mat.node_tree.nodes.new("ShaderNodeTexImage")
        tex_node.image = em_img
        bsdf = body_mat.node_tree.nodes["Principled BSDF"]
        body_mat.node_tree.links.new(tex_node.outputs["Color"], bsdf.inputs["Emission Color"])
        bsdf.inputs["Emission Strength"].default_value = 2.6


def min_mesh_z(mesh_obj):
    deps = bpy.context.evaluated_depsgraph_get()
    eo = mesh_obj.evaluated_get(deps)
    em = eo.to_mesh()
    mz = min((eo.matrix_world @ v.co).z for v in em.vertices)
    eo.to_mesh_clear()
    return mz


def sample_armature_rots(src_arm, src_rest_w, tgt_rest_w, frame_float):
    f_lo = int(math.floor(frame_float))
    f_hi = int(math.ceil(frame_float))
    alpha = frame_float - f_lo

    def get_frame_rots(fi):
        bpy.context.scene.frame_set(fi)
        bpy.context.view_layer.update()
        out = {}
        for bname in tgt_rest_w:
            spb = src_arm.pose.bones.get(bname)
            if not spb or bname not in src_rest_w:
                continue
            spw = (src_arm.matrix_world @ spb.matrix).to_3x3().normalized()
            qd = (spw @ src_rest_w[bname].inverted()).to_quaternion()
            out[bname] = (qd.to_matrix() @ tgt_rest_w[bname]).to_quaternion()
        return out

    r0 = get_frame_rots(f_lo)
    if f_hi == f_lo or alpha < 1e-4:
        return r0
    r1 = get_frame_rots(f_hi)
    return {k: r0[k].slerp(r1[k], alpha) for k in r0 if k in r1}


def set_bone_world_rot(tgt_arm, tgt_rest_w, bname, desired_rot_quat):
    pb = tgt_arm.pose.bones[bname]
    if pb.parent:
        ppw = (tgt_arm.matrix_world @ pb.parent.matrix).to_3x3().normalized()
        prw = tgt_rest_w[pb.parent.name]
        rel_rest = prw.inverted() @ tgt_rest_w[bname]
        basis = (ppw @ rel_rest).inverted() @ desired_rot_quat.to_matrix()
    else:
        basis = tgt_rest_w[bname].inverted() @ desired_rot_quat.to_matrix()
    pb.rotation_quaternion = basis.to_quaternion()
    bpy.context.view_layer.update()


def apply_left_arm_foregrip_ik(tgt_arm, tgt_rest_w):
    """Analytic 2-bone IK solving LeftArm + LeftForeArm + LeftHand onto the rifle foregrip
    in RightHand socket space so commander's left palm supports the barrel cleanly every frame."""
    rh_pb = tgt_arm.pose.bones["mixamorig:RightHand"]
    rh_m = tgt_arm.matrix_world @ rh_pb.matrix
    rifle_w = rh_m @ RIFLE_SOCKET_BL
    # Compute desired LeftHand orientation FIRST so wrist target places LeftHand palm dead-on foregrip!
    rifle_x = rifle_w.to_3x3().col[0].normalized()       # rifle right
    rifle_fwd = (-rifle_w.to_3x3().col[1]).normalized()  # rifle barrel forward
    rifle_up = rifle_w.to_3x3().col[2].normalized()      # rifle top
    # Cradle foregrip cleanly from UNDERNEATH (-Z slightly, away from upper shroud) so fingers wrap the ribbed guard
    des_y = (rifle_x * 0.84 + rifle_up * 0.54).normalized()
    des_x = (-rifle_fwd).normalized()
    des_z = des_x.cross(des_y).normalized()
    des_y = des_z.cross(des_x).normalized()
    des_hand_mat = Matrix((des_x, des_y, des_z)).transposed()

    target_palm_w = rifle_w @ Vector((-0.008, -0.32, 0.022))
    target_wrist_w = target_palm_w - des_y * 0.072

    arm_pb = tgt_arm.pose.bones["mixamorig:LeftArm"]
    fore_pb = tgt_arm.pose.bones["mixamorig:LeftForeArm"]
    hand_pb = tgt_arm.pose.bones["mixamorig:LeftHand"]

    sh_pos = (tgt_arm.matrix_world @ arm_pb.matrix).translation.copy()
    el_pos = (tgt_arm.matrix_world @ fore_pb.matrix).translation.copy()
    wr_pos = (tgt_arm.matrix_world @ hand_pb.matrix).translation.copy()

    l1 = (el_pos - sh_pos).length
    l2 = (wr_pos - el_pos).length
    to_t = target_wrist_w - sh_pos
    # If foregrip slightly exceeds reach in relaxed frames, rotate LeftShoulder gently forward so arm never locks straight
    max_reach = (l1 + l2) * 0.96
    if to_t.length > max_reach:
        lsh_pb = tgt_arm.pose.bones["mixamorig:LeftShoulder"]
        lsh_pos = (tgt_arm.matrix_world @ lsh_pb.matrix).translation
        cur_s = (sh_pos - lsh_pos).normalized()
        des_s = (target_wrist_w - lsh_pos).normalized()
        q_sh = cur_s.rotation_difference(des_s)
        q_sh_part = Quaternion().slerp(q_sh, 0.35)
        lsh_w = (tgt_arm.matrix_world @ lsh_pb.matrix).to_3x3().normalized().to_quaternion()
        set_bone_world_rot(tgt_arm, tgt_rest_w, "mixamorig:LeftShoulder", q_sh_part @ lsh_w)
        sh_pos = (tgt_arm.matrix_world @ arm_pb.matrix).translation.copy()
        el_pos = (tgt_arm.matrix_world @ fore_pb.matrix).translation.copy()
        wr_pos = (tgt_arm.matrix_world @ hand_pb.matrix).translation.copy()
        to_t = target_wrist_w - sh_pos
    dist = min(to_t.length, (l1 + l2) * 0.996)
    dist = max(dist, abs(l1 - l2) + 0.02)

    cos_a = max(-1.0, min(1.0, (l1 * l1 + dist * dist - l2 * l2) / (2.0 * l1 * dist)))
    ang_a = math.acos(cos_a)

    fwd_dir = to_t.normalized()
    bend_plane_n = (el_pos - sh_pos - fwd_dir * (el_pos - sh_pos).dot(fwd_dir))
    if bend_plane_n.length < 1e-4:
        bend_plane_n = Vector((0.2, 0.0, -1.0))
    bend_dir = bend_plane_n.normalized()

    new_el_pos = sh_pos + (fwd_dir * math.cos(ang_a) + bend_dir * math.sin(ang_a)) * l1

    cur_arm_dir = (el_pos - sh_pos).normalized()
    des_arm_dir = (new_el_pos - sh_pos).normalized()
    q_arm_delta = cur_arm_dir.rotation_difference(des_arm_dir)
    arm_w_rot = (tgt_arm.matrix_world @ arm_pb.matrix).to_3x3().normalized().to_quaternion()
    set_bone_world_rot(tgt_arm, tgt_rest_w, "mixamorig:LeftArm", q_arm_delta @ arm_w_rot)

    el_pos2 = (tgt_arm.matrix_world @ fore_pb.matrix).translation.copy()
    wr_pos2 = (tgt_arm.matrix_world @ hand_pb.matrix).translation.copy()
    cur_fore_dir = (wr_pos2 - el_pos2).normalized()
    des_fore_dir = (target_wrist_w - el_pos2).normalized()
    q_fore_delta = cur_fore_dir.rotation_difference(des_fore_dir)
    fore_w_rot = (tgt_arm.matrix_world @ fore_pb.matrix).to_3x3().normalized().to_quaternion()
    set_bone_world_rot(tgt_arm, tgt_rest_w, "mixamorig:LeftForeArm", q_fore_delta @ fore_w_rot)

    set_bone_world_rot(tgt_arm, tgt_rest_w, "mixamorig:LeftHand", des_hand_mat.to_quaternion())

    # Apply subtle protective finger wrap on RightHand (pistol grip) and LeftHand (foregrip)
    for seg, ang_r, ang_l in [(1, 0.78, 0.48), (2, 0.92, 0.56), (3, 0.65, 0.42)]:
        for fb in FINGER_BASES:
            r_pb = tgt_arm.pose.bones.get(f"mixamorig:RightHand{fb}{seg}")
            if r_pb:
                r_pb.rotation_quaternion = Quaternion((1.0, 0.0, 0.0), ang_r)
            l_pb = tgt_arm.pose.bones.get(f"mixamorig:LeftHand{fb}{seg}")
            if l_pb:
                l_pb.rotation_quaternion = Quaternion((1.0, 0.0, 0.0), ang_l)
    r_th1 = tgt_arm.pose.bones.get("mixamorig:RightHandThumb1")
    if r_th1:
        r_th1.rotation_quaternion = Quaternion((0.0, 0.0, 1.0), -0.45) @ Quaternion((1.0, 0.0, 0.0), 0.35)
    r_th2 = tgt_arm.pose.bones.get("mixamorig:RightHandThumb2")
    if r_th2:
        r_th2.rotation_quaternion = Quaternion((1.0, 0.0, 0.0), 0.55)
    # Tuck LeftHand thumb gently along left forend rail rather than sticking out
    l_th1 = tgt_arm.pose.bones.get("mixamorig:LeftHandThumb1")
    if l_th1:
        l_th1.rotation_quaternion = Quaternion((0.0, 0.0, 1.0), 0.42) @ Quaternion((1.0, 0.0, 0.0), 0.32)
    l_th2 = tgt_arm.pose.bones.get("mixamorig:LeftHandThumb2")
    if l_th2:
        l_th2.rotation_quaternion = Quaternion((1.0, 0.0, 0.0), 0.38)
    bpy.context.view_layer.update()

    # Check final palm error
    final_palm = (tgt_arm.matrix_world @ hand_pb.matrix) @ Vector((0.0, 0.078, 0.01))
    return (final_palm - target_palm_w).length


def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.context.scene.render.fps = 30
    bpy.ops.import_scene.gltf(filepath=SRC_MESH_GLB)

    for o in list(bpy.context.scene.objects):
        if o.type == 'MESH' and 'Icosphere' in o.name:
            bpy.data.objects.remove(o, do_unlink=True)

    tgt_arm = next(o for o in bpy.context.scene.objects if o.type == 'ARMATURE')
    meshes = [o for o in bpy.context.scene.objects if o.type == 'MESH']

    bpy.context.view_layer.update()
    for obj in meshes:
        mw = obj.matrix_world.copy()
        obj.parent = None
        obj.matrix_world = Matrix.Identity(4)
        obj.data.transform(mw)

    bpy.ops.object.select_all(action='DESELECT')
    tgt_arm.select_set(True)
    bpy.context.view_layer.objects.active = tgt_arm
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    bpy.context.view_layer.update()
    for obj in meshes:
        obj.parent = tgt_arm
        obj.matrix_parent_inverse = Matrix.Identity(4)
        obj.location = (0.0, 0.0, 0.0)
        obj.rotation_euler = (0.0, 0.0, 0.0)
        obj.scale = (1.0, 1.0, 1.0)
    bpy.context.view_layer.update()

    body_obj = next(o for o in meshes if "vanguard_Mesh" in o.name)
    restyle_vanguard_texture(body_obj)

    for act in list(bpy.data.actions):
        bpy.data.actions.remove(act)

    tgt_rest_w = {b.name: (tgt_arm.matrix_world @ b.matrix_local).to_3x3().normalized() for b in tgt_arm.data.bones}
    bones_by_depth = []
    def collect_depth(b, d):
        while len(bones_by_depth) <= d:
            bones_by_depth.append([])
        bones_by_depth[d].append(b.name)
        for ch in b.children:
            collect_depth(ch, d + 1)
    for b in tgt_arm.data.bones:
        if b.parent is None:
            collect_depth(b, 0)

    tgt_arm.animation_data_create()
    baked_names = set()

    for out_name, low_fbx, up_fbx, step, frame_win, is_cyclic, ground_cal, up_pitch_deg in CLIPS:
        before_low = set(bpy.context.scene.objects)
        bpy.ops.import_scene.fbx(filepath=low_fbx)
        low_objs = [o for o in bpy.context.scene.objects if o not in before_low]
        low_arm = next(o for o in low_objs if o.type == 'ARMATURE')
        low_act = low_arm.animation_data.action
        low_rest_w = {b.name: (low_arm.matrix_world @ b.matrix_local).to_3x3().normalized() for b in low_arm.data.bones}
        src_hips_z = (low_arm.matrix_world @ low_arm.data.bones["mixamorig:Hips"].matrix_local).translation.z
        tgt_hips_z = (tgt_arm.matrix_world @ tgt_arm.data.bones["mixamorig:Hips"].matrix_local).translation.z
        hips_scale = tgt_hips_z / max(src_hips_z, 0.01)

        before_up = set(bpy.context.scene.objects)
        bpy.ops.import_scene.fbx(filepath=up_fbx)
        up_objs = [o for o in bpy.context.scene.objects if o not in before_up]
        up_arm = next(o for o in up_objs if o.type == 'ARMATURE')
        up_act = up_arm.animation_data.action
        up_rest_w = {b.name: (up_arm.matrix_world @ b.matrix_local).to_3x3().normalized() for b in up_arm.data.bones}

        f0 = int(round(low_act.frame_range[0]))
        f1 = int(round(low_act.frame_range[1]))
        if frame_win:
            f0 = max(f0, frame_win[0])
            f1 = min(f1, frame_win[1])
        sample_frames = list(range(f0, f1 + 1, step))

        uf0 = float(up_act.frame_range[0])
        uf1 = float(up_act.frame_range[1])

        bpy.context.scene.frame_set(sample_frames[0])
        bpy.context.view_layer.update()
        p_start = (low_arm.matrix_world @ low_arm.pose.bones["mixamorig:Hips"].matrix).translation.copy()
        bpy.context.scene.frame_set(sample_frames[-1])
        bpy.context.view_layer.update()
        p_end = (low_arm.matrix_world @ low_arm.pose.bones["mixamorig:Hips"].matrix).translation.copy()
        scaled_stride = ((p_end - p_start) * hips_scale).length

        baked_frames = []
        n_samples = len(sample_frames)
        pitch_q = Quaternion((1.0, 0.0, 0.0), math.radians(up_pitch_deg))

        for idx, sf in enumerate(sample_frames):
            t_norm = idx / max(1, n_samples - 1)
            # Sample lower body strictly on sf
            bpy.context.scene.frame_set(sf)
            bpy.context.view_layer.update()

            sh = low_arm.pose.bones["mixamorig:Hips"]
            sp = (low_arm.matrix_world @ sh.matrix).translation
            sr = (low_arm.matrix_world @ low_arm.data.bones["mixamorig:Hips"].matrix_local).translation
            lin_xy = p_start + (p_end - p_start) * t_norm
            dw_x = (sp.x - lin_xy.x) * hips_scale
            dw_y = (sp.y - lin_xy.y) * hips_scale
            dw_z = (sp.z - sr.z) * hips_scale
            if out_name in ("Jump", "Fall"):
                dw_z = min(max(dw_z * 0.25, -0.06), 0.08)

            low_rots = {}
            for bname in tgt_rest_w:
                spb = low_arm.pose.bones.get(bname)
                if not spb or bname not in low_rest_w:
                    continue
                spw = (low_arm.matrix_world @ spb.matrix).to_3x3().normalized()
                qd = (spw @ low_rest_w[bname].inverted()).to_quaternion()
                low_rots[bname] = (qd.to_matrix() @ tgt_rest_w[bname]).to_quaternion()

            # Sample upper body cleanly interpolated over normalized [0..1] phase
            uf = uf0 + (uf1 - uf0) * t_norm
            up_rots = sample_armature_rots(up_arm, up_rest_w, tgt_rest_w, uf)

            # Compose lower + upper pose with smooth Spine1 waist transition
            rots = dict(low_rots)
            is_sword_clip = out_name.startswith("Sword")
            upper_set = SWORD_UPPER_RIGHT if is_sword_clip else UPPER_FULL
            for bname in UPPER_HALF:
                if bname in rots and bname in up_rots:
                    # Preserve lower-body Spine yaw/lean + blend half toward ready upper pose
                    rots[bname] = rots[bname].slerp(pitch_q @ up_rots[bname], 0.55)
            for bname in upper_set:
                if bname in up_rots:
                    rots[bname] = (pitch_q @ up_rots[bname]) if abs(up_pitch_deg) > 0.1 else up_rots[bname]

            baked_frames.append({"dw": [dw_x, dw_y, dw_z], "rots": rots})

        if is_cyclic and n_samples >= 4:
            dw0 = baked_frames[0]["dw"]
            r0 = baked_frames[0]["rots"]
            for k, alpha in [(n_samples - 1, 1.0), (n_samples - 2, 0.45)]:
                dvk = baked_frames[k]["dw"]
                for axis in range(3):
                    dvk[axis] = dvk[axis] * (1.0 - alpha) + dw0[axis] * alpha
                rk = baked_frames[k]["rots"]
                for bname in rk:
                    if bname in r0:
                        rk[bname] = rk[bname].slerp(r0[bname], alpha)

        out_act = bpy.data.actions.new(name=out_name)
        tgt_arm.animation_data.use_nla = False
        tgt_arm.animation_data.action = out_act
        if hasattr(out_act, "slots") and len(out_act.slots) == 0:
            slot = out_act.slots.new(id_type='OBJECT', name=tgt_arm.name)
            tgt_arm.animation_data.action_slot = slot

        for pb in tgt_arm.pose.bones:
            pb.rotation_mode = 'QUATERNION'
            pb.location = (0.0, 0.0, 0.0)
            pb.rotation_quaternion = (1.0, 0.0, 0.0, 0.0)
            pb.scale = (1.0, 1.0, 1.0)
        bpy.context.view_layer.update()

        hips_pb = tgt_arm.pose.bones["mixamorig:Hips"]
        hips_rest_w = (tgt_arm.matrix_world @ hips_pb.bone.matrix_local).to_3x3()
        hips_rest_inv = hips_rest_w.inverted()

        boot_mins = []
        ik_errs = []
        for out_f, fdata in enumerate(baked_frames):
            dw = fdata["dw"]
            desired_w = fdata["rots"]
            for depth_bones in bones_by_depth:
                for bname in depth_bones:
                    pb = tgt_arm.pose.bones[bname]
                    if bname == "mixamorig:Hips":
                        pb.location = hips_rest_inv @ Vector(dw)
                        pb.keyframe_insert(data_path="location", frame=out_f)
                    if bname in desired_w:
                        if pb.parent:
                            ppw = (tgt_arm.matrix_world @ pb.parent.matrix).to_3x3().normalized()
                            prw = tgt_rest_w[pb.parent.name]
                            rel_rest = prw.inverted() @ tgt_rest_w[bname]
                            basis = (ppw @ rel_rest).inverted() @ desired_w[bname].to_matrix()
                        else:
                            basis = tgt_rest_w[bname].inverted() @ desired_w[bname].to_matrix()
                        pb.rotation_quaternion = basis.to_quaternion()
                bpy.context.view_layer.update()

            # Solve exact two-hand foregrip IK for rifle clips, or clean right-hand hilt grip for sword clips
            if out_name.startswith("Sword"):
                for seg, ang_r in [(1, 0.85), (2, 0.98), (3, 0.72)]:
                    for fb in FINGER_BASES:
                        r_pb = tgt_arm.pose.bones.get(f"mixamorig:RightHand{fb}{seg}")
                        if r_pb:
                            r_pb.rotation_quaternion = Quaternion((1.0, 0.0, 0.0), ang_r)
                r_th1 = tgt_arm.pose.bones.get("mixamorig:RightHandThumb1")
                if r_th1:
                    r_th1.rotation_quaternion = Quaternion((0.0, 0.0, 1.0), -0.45) @ Quaternion((1.0, 0.0, 0.0), 0.38)
                bpy.context.view_layer.update()
                ik_errs.append(0.0)
            else:
                ik_errs.append(apply_left_arm_foregrip_ik(tgt_arm, tgt_rest_w))
            for pb in tgt_arm.pose.bones:
                pb.keyframe_insert(data_path="rotation_quaternion", frame=out_f)

            if ground_cal:
                boot_mins.append(min_mesh_z(body_obj))

        # Re-close seam after IK & fingers on cyclic clips (so frame[N-1] mirrors frame[0])
        if is_cyclic and n_samples >= 4:
            # Copy exact frame 0 quaternions onto frame n_samples - 1 for seamless loop
            bpy.context.scene.frame_set(0)
            q_frame0 = {pb.name: pb.rotation_quaternion.copy() for pb in tgt_arm.pose.bones}
            for pb in tgt_arm.pose.bones:
                pb.rotation_quaternion = q_frame0[pb.name]
                pb.keyframe_insert(data_path="rotation_quaternion", frame=n_samples - 1)

        if ground_cal and boot_mins:
            global_shift = -min(boot_mins)
            for out_f, (fdata, bmz) in enumerate(zip(baked_frames, boot_mins)):
                adj_bmz = bmz + global_shift
                # For Slide, keep lowest body/boot geometry skimming cleanly at Z=0.0 across slide duration
                pull_thresh = 0.25 if out_name == "Slide" else 0.035
                stance_pull = -adj_bmz if adj_bmz < pull_thresh else 0.0
                dw = fdata["dw"]
                dw_cal = Vector((dw[0], dw[1], dw[2] + global_shift + stance_pull))
                hips_pb.location = hips_rest_inv @ dw_cal
                hips_pb.keyframe_insert(data_path="location", frame=out_f)

        track = tgt_arm.animation_data.nla_tracks.new()
        track.name = out_name
        strip = track.strips.new(out_name, 0, out_act)
        strip.action_frame_start = 0
        strip.action_frame_end = max(1, n_samples - 1)
        baked_names.add(out_name)
        print(
            f"  Baked '{out_name:4s}': {n_samples:3d} frames (step={step}) | scaled_stride={scaled_stride:.3f}m "
            f"| bootZ_min={(min(boot_mins) if boot_mins else 0.0):.4f}m | maxForegripErr={(max(ik_errs)*1000):.1f}mm"
        )

        for o in low_objs + up_objs:
            bpy.data.objects.remove(o, do_unlink=True)
        bpy.data.actions.remove(low_act)
        bpy.data.actions.remove(up_act)

    for act in list(bpy.data.actions):
        if act.name not in baked_names:
            bpy.data.actions.remove(act)

    tgt_arm.animation_data.action = None
    tgt_arm.animation_data.use_nla = True

    bpy.ops.object.select_all(action='DESELECT')
    tgt_arm.select_set(True)
    for o in meshes:
        o.select_set(True)
    bpy.context.view_layer.objects.active = tgt_arm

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
    print(f"Saved Commander Apex GLB -> {OUT_GLB} ({os.path.getsize(OUT_GLB)} bytes)")


if __name__ == "__main__":
    main()
