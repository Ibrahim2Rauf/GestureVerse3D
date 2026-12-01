"""Generate high-detail hard-surface Primary Energy Rifle GLB for Commander Apex.

Matches Phase F1 visual design & reference artwork:
  - Origin (0,0,0) positioned cleanly at the Right-Hand pistol grip center
  - Forward barrel points toward -Y in Blender (+Z in exported Y-up glTF / Raylib)
  - Total length: ~0.80m (buttpad Y=+0.24m to muzzle Y=-0.56m)
  - Foregrip center at Y=-0.32m (0.32m ahead of trigger grip, matching Mixamo two-hand spacing)
  - Multi-part beveled mechanical silhouette: skeletal stock, ergonomic grip + trigger,
    canted energy capacitor magazine, recessed cyan plasma core chamber with silver cage,
    segmented barrel shroud with 5x cyan cooling vents & conduit rails, ribbed foregrip,
    holographic optic shroud, and fluted muzzle emitter.
  - Procedural 1024x1024 PBR Albedo, Tangent Normal, Roughness, and Emissive maps
    tuned for both glTF PBR viewers and GestureVerse3D's scene.fs metallic/cyan-glow shader.
"""

import math
import os
import bpy
import bmesh
import numpy as np
from mathutils import Matrix, Vector

ROOT_DIR = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
OUT_DIR = os.path.join(ROOT_DIR, "assets", "models", "weapons")
os.makedirs(OUT_DIR, exist_ok=True)
OUT_GLB = os.path.join(OUT_DIR, "energy_rifle.glb")
PREVIEW_DIR = r"C:\Users\LENOVO\.gemini\antigravity\brain\90536dac-4706-47c9-98a1-a125b97d7cac\scratch\weapon_cands"
os.makedirs(PREVIEW_DIR, exist_ok=True)


def make_bevel_box(name, size, center=(0, 0, 0), rot=(0, 0, 0), bevel_w=0.004, segs=2, mat=None):
    mesh = bpy.data.meshes.new(name + "_mesh")
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.collection.objects.link(obj)
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0)
    bmesh.ops.scale(bm, vec=size, verts=bm.verts)
    if bevel_w > 0.0:
        bmesh.ops.bevel(bm, geom=list(bm.edges), offset=bevel_w, segments=segs, affect='EDGES', clamp_overlap=True)
    bm.to_mesh(mesh)
    bm.free()
    obj.location = center
    obj.rotation_euler = rot
    if mat:
        obj.data.materials.append(mat)
    for p in obj.data.polygons:
        p.use_smooth = True
    return obj


def make_prism(name, profile_yz, width_x, center=(0, 0, 0), bevel_w=0.003, segs=2, mat=None):
    """Extrude a 2D (Y, Z) silhouette symmetrically along X in [-width_x/2, +width_x/2] and bevel."""
    mesh = bpy.data.meshes.new(name + "_mesh")
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.collection.objects.link(obj)
    bm = bmesh.new()
    hx = width_x * 0.5
    v_front = [bm.verts.new((hx, y, z)) for (y, z) in profile_yz]
    v_back = [bm.verts.new((-hx, y, z)) for (y, z) in profile_yz]
    bm.faces.new(v_front)
    bm.faces.new(list(reversed(v_back)))
    n = len(profile_yz)
    for i in range(n):
        j = (i + 1) % n
        bm.faces.new([v_front[i], v_front[j], v_back[j], v_back[i]])
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    if bevel_w > 0.0:
        bmesh.ops.bevel(bm, geom=list(bm.edges), offset=bevel_w, segments=segs, affect='EDGES', clamp_overlap=True)
    bm.to_mesh(mesh)
    bm.free()
    obj.location = center
    if mat:
        obj.data.materials.append(mat)
    for p in obj.data.polygons:
        p.use_smooth = True
    return obj


def make_cyl(name, r1, r2, depth, verts=24, center=(0, 0, 0), rot=(math.pi * 0.5, 0, 0), bevel_w=0.002, mat=None):
    mesh = bpy.data.meshes.new(name + "_mesh")
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.collection.objects.link(obj)
    bm = bmesh.new()
    bmesh.ops.create_cone(bm, cap_ends=True, cap_tris=False, segments=verts, radius1=r1, radius2=r2, depth=depth)
    if bevel_w > 0.0:
        cap_edges = [e for e in bm.edges if len(e.link_faces) == 2 and abs(e.link_faces[0].normal.dot(e.link_faces[1].normal)) < 0.5]
        if cap_edges:
            bmesh.ops.bevel(bm, geom=cap_edges, offset=bevel_w, segments=2, affect='EDGES', clamp_overlap=True)
    bm.to_mesh(mesh)
    bm.free()
    obj.location = center
    obj.rotation_euler = rot
    if mat:
        obj.data.materials.append(mat)
    for p in obj.data.polygons:
        p.use_smooth = True
    return obj


def make_torus_ring(name, major_r, minor_r, seg_u=24, seg_v=10, center=(0, 0, 0), rot=(math.pi * 0.5, 0, 0), mat=None):
    mesh = bpy.data.meshes.new(name + "_mesh")
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.collection.objects.link(obj)
    bm = bmesh.new()
    rings = []
    for i in range(seg_u):
        theta = (2.0 * math.pi * i) / seg_u
        ct, st = math.cos(theta), math.sin(theta)
        ring = []
        for j in range(seg_v):
            phi = (2.0 * math.pi * j) / seg_v
            r = major_r + minor_r * math.cos(phi)
            ring.append(bm.verts.new((r * ct, r * st, minor_r * math.sin(phi))))
        rings.append(ring)
    for i in range(seg_u):
        ni = (i + 1) % seg_u
        for j in range(seg_v):
            nj = (j + 1) % seg_v
            bm.faces.new([rings[i][j], rings[ni][j], rings[ni][nj], rings[i][nj]])
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(mesh)
    bm.free()
    obj.location = center
    obj.rotation_euler = rot
    if mat:
        obj.data.materials.append(mat)
    for p in obj.data.polygons:
        p.use_smooth = True
    return obj


def build_rifle_textures():
    """Generate 1024x1024 PBR Albedo, Normal, Roughness, and Emissive atlases cleanly partitioned into 4x1 horizontal UV bands:
       Band 0 [U=0.00..0.25]: Dark Graphite Armor Frame (panel seams, rivets, subtle titanium wear)
       Band 1 [U=0.25..0.50]: Brushed Titanium Silver Plates (machined anisotropic streaks, beveled seam lines)
       Band 2 [U=0.50..0.75]: Rubberized Tactical Grip/Stock/Foregrip (diamond knurling normal & dark matte polymer)
       Band 3 [U=0.75..1.00]: Cyan Plasma Core & Energy Conduits (vivid cyan glow + harmonic energy ripples)
    """
    W, H = 1024, 1024
    xs = np.linspace(0.0, 1.0, W, endpoint=False)[None, :]
    ys = np.linspace(0.0, 1.0, H, endpoint=False)[:, None]

    # Deterministic micro-grain noise
    rng = np.random.default_rng(707)
    grain = rng.normal(0.0, 1.0, (H, W)).astype(np.float32)
    brushed = rng.normal(0.0, 1.0, (H, 64)).astype(np.float32)
    brushed = np.repeat(brushed, W // 64, axis=1)

    alb = np.zeros((H, W, 4), dtype=np.float32)
    alb[:, :, 3] = 1.0
    rgh = np.full((H, W, 4), 0.45, dtype=np.float32)
    rgh[:, :, 3] = 1.0
    emi = np.zeros((H, W, 4), dtype=np.float32)
    emi[:, :, 3] = 1.0
    height = np.zeros((H, W), dtype=np.float32)

    # --- Band 0: Dark Graphite Titanium Chassis (U in [0.00, 0.25)) ---
    m0 = (xs >= 0.00) & (xs < 0.25)
    lu0 = (xs - 0.00) / 0.25
    seam0 = ((np.abs(np.mod(ys * 6.0, 1.0) - 0.5) > 0.475) | (np.abs(np.mod(lu0 * 4.0, 1.0) - 0.5) > 0.48))
    base0 = 0.115 + 0.014 * grain + 0.014 * np.sin(ys * 18.0)
    base0 = np.where(seam0, base0 * 0.45, base0)
    alb[:, :, 0] = np.where(m0, base0 * 0.94, alb[:, :, 0])
    alb[:, :, 1] = np.where(m0, base0 * 0.98, alb[:, :, 1])
    alb[:, :, 2] = np.where(m0, base0 * 1.08, alb[:, :, 2])
    rgh[:, :, :3] = np.where(m0[:, :, None], 0.44 + 0.10 * seam0[:, :, None] + 0.04 * grain[:, :, None], rgh[:, :, :3])
    height = np.where(m0, np.where(seam0, -0.45, 0.04 * grain), height)

    # --- Band 1: Brushed Silver-Titanium Structural Plates (U in [0.25, 0.50)) ---
    # Bright neutral brushed alloy (0.48..0.56) so metallicArmor specular and two-tone contrast pop like Commander Apex!
    m1 = (xs >= 0.25) & (xs < 0.50)
    lu1 = (xs - 0.25) / 0.25
    seam1 = ((np.abs(np.mod(ys * 5.0, 1.0) - 0.5) > 0.472) | (np.abs(np.mod(lu1 * 3.0, 1.0) - 0.5) > 0.482))
    rib1 = np.sin(ys * 42.0) * 0.025
    base1 = 0.50 + 0.032 * brushed + rib1 + 0.014 * grain
    base1 = np.where(seam1, base1 * 0.48, base1)
    alb[:, :, 0] = np.where(m1, base1 * 0.95, alb[:, :, 0])
    alb[:, :, 1] = np.where(m1, base1 * 0.99, alb[:, :, 1])
    alb[:, :, 2] = np.where(m1, base1 * 1.05, alb[:, :, 2])
    rgh[:, :, :3] = np.where(m1[:, :, None], 0.28 + 0.14 * seam1[:, :, None] + 0.04 * brushed[:, :, None], rgh[:, :, :3])
    height = np.where(m1, np.where(seam1, -0.50, rib1 * 2.0 + 0.05 * brushed), height)

    # --- Band 2: Knurled Rubberized Grip / Stock Pad (U in [0.50, 0.75)) ---
    m2 = (xs >= 0.50) & (xs < 0.75)
    lu2 = (xs - 0.50) / 0.25
    knurl = np.sin((lu2 + ys) * 140.0) * np.sin((lu2 - ys) * 140.0)
    base2 = 0.042 + 0.010 * knurl + 0.005 * grain
    alb[:, :, 0] = np.where(m2, base2 * 0.94, alb[:, :, 0])
    alb[:, :, 1] = np.where(m2, base2 * 0.96, alb[:, :, 1])
    alb[:, :, 2] = np.where(m2, base2 * 1.04, alb[:, :, 2])
    rgh[:, :, :3] = np.where(m2[:, :, None], 0.74 - 0.08 * knurl[:, :, None], rgh[:, :, :3])
    height = np.where(m2, 0.35 * knurl, height)

    # --- Band 3: Cyan Plasma Core & Energy Conduits (U in [0.75, 1.00]) ---
    # Must satisfy scene.fs isCyanGlow: baseColor.b > 0.85, baseColor.r < 0.14 -> self-illuminated neon cyan!
    m3 = (xs >= 0.75)
    lu3 = (xs - 0.75) / 0.25
    pulse = 0.85 + 0.15 * np.sin(ys * 36.0) * np.cos(lu3 * 16.0)
    alb[:, :, 0] = np.where(m3, 0.05 * pulse, alb[:, :, 0])
    alb[:, :, 1] = np.where(m3, 0.86 * pulse, alb[:, :, 1])
    alb[:, :, 2] = np.where(m3, 1.00 * pulse, alb[:, :, 2])
    rgh[:, :, :3] = np.where(m3[:, :, None], 0.12, rgh[:, :, :3])
    emi[:, :, 0] = np.where(m3, 0.08 * pulse, 0.0)
    emi[:, :, 1] = np.where(m3, 0.90 * pulse, 0.0)
    emi[:, :, 2] = np.where(m3, 1.00 * pulse, 0.0)
    height = np.where(m3, 0.15 * np.sin(ys * 36.0), height)

    # Compute tangent-space normal map from heightfield via finite differences
    dx = np.roll(height, -1, axis=1) - np.roll(height, 1, axis=1)
    dy = np.roll(height, -1, axis=0) - np.roll(height, 1, axis=0)
    strength = 1.8
    nx = -dx * strength
    ny = -dy * strength
    nz = np.ones_like(height)
    nlen = np.sqrt(nx * nx + ny * ny + nz * nz) + 1e-6
    nrm = np.zeros((H, W, 4), dtype=np.float32)
    nrm[:, :, 0] = 0.5 + 0.5 * (nx / nlen)
    nrm[:, :, 1] = 0.5 + 0.5 * (ny / nlen)
    nrm[:, :, 2] = 0.5 + 0.5 * (nz / nlen)
    nrm[:, :, 3] = 1.0

    def to_bpy_img(name, arr, colorspace='sRGB'):
        im = bpy.data.images.new(name, width=W, height=H)
        im.colorspace_settings.name = colorspace
        im.pixels.foreach_set(np.clip(arr, 0.0, 1.0).ravel())
        im.pack()
        return im

    im_alb = to_bpy_img("rifle_albedo", alb, 'sRGB')
    im_nrm = to_bpy_img("rifle_normal", nrm, 'Non-Color')
    im_rgh = to_bpy_img("rifle_roughness", rgh, 'Non-Color')
    im_emi = to_bpy_img("rifle_emissive", emi, 'sRGB')
    return im_alb, im_nrm, im_rgh, im_emi


def make_material(name, im_alb, im_nrm, im_rgh, im_emi, metallic=0.5, use_emi=False):
    mat = bpy.data.materials.new(name=name)
    mat.use_nodes = True
    nt = mat.node_tree
    bsdf = nt.nodes.get("Principled BSDF")
    bsdf.inputs["Metallic"].default_value = metallic

    t_alb = nt.nodes.new("ShaderNodeTexImage"); t_alb.image = im_alb
    nt.links.new(t_alb.outputs["Color"], bsdf.inputs["Base Color"])

    t_rgh = nt.nodes.new("ShaderNodeTexImage"); t_rgh.image = im_rgh
    nt.links.new(t_rgh.outputs["Color"], bsdf.inputs["Roughness"])

    t_nrm = nt.nodes.new("ShaderNodeTexImage"); t_nrm.image = im_nrm
    nrm_map = nt.nodes.new("ShaderNodeNormalMap")
    nrm_map.inputs["Strength"].default_value = 0.65
    nt.links.new(t_nrm.outputs["Color"], nrm_map.inputs["Color"])
    nt.links.new(nrm_map.outputs["Normal"], bsdf.inputs["Normal"])

    if use_emi and "Emission Color" in bsdf.inputs:
        t_emi = nt.nodes.new("ShaderNodeTexImage"); t_emi.image = im_emi
        nt.links.new(t_emi.outputs["Color"], bsdf.inputs["Emission Color"])
        bsdf.inputs["Emission Strength"].default_value = 2.8
    return mat


def assign_band_uvs(obj, u_min, u_max, scale=1.5):
    mesh = obj.data
    if not mesh.uv_layers:
        mesh.uv_layers.new(name="UVMap")
    uv_layer = mesh.uv_layers.active.data
    verts = mesh.vertices
    du = (u_max - u_min) * 0.84
    u_off = u_min + (u_max - u_min) * 0.08
    for poly in mesh.polygons:
        n = poly.normal
        # Tri-planar box projection mapped neatly inside [u_min..u_max]
        for li in poly.loop_indices:
            v = verts[mesh.loops[li].vertex_index].co
            if abs(n.x) >= abs(n.y) and abs(n.x) >= abs(n.z):
                pu, pv = v.y * scale, v.z * scale
            elif abs(n.y) >= abs(n.z):
                pu, pv = v.x * scale, v.z * scale
            else:
                pu, pv = v.x * scale, v.y * scale
            u = u_off + (pu - math.floor(pu)) * du
            vv = (pv - math.floor(pv)) * 0.94 + 0.03
            uv_layer[li].uv = (u, vv)


def build_rifle():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    im_alb, im_nrm, im_rgh, im_emi = build_rifle_textures()

    m_dark = make_material("RifleDarkArmor", im_alb, im_nrm, im_rgh, im_emi, metallic=0.38, use_emi=False)
    m_silver = make_material("RifleSilverTrim", im_alb, im_nrm, im_rgh, im_emi, metallic=0.82, use_emi=False)
    m_grip = make_material("RifleGrip", im_alb, im_nrm, im_rgh, im_emi, metallic=0.08, use_emi=False)
    m_cyan = make_material("RifleCyanCore", im_alb, im_nrm, im_rgh, im_emi, metallic=0.15, use_emi=True)

    band_map = {
        "RifleDarkArmor": (0.00, 0.25),
        "RifleSilverTrim": (0.25, 0.50),
        "RifleGrip": (0.50, 0.75),
        "RifleCyanCore": (0.75, 1.00),
    }

    parts = []

    # Coordinate convention (Grip webbing/center at (0,0,0), barrel points toward -Y, +Z is UP):
    # 1. LOWER RECEIVER & SPINE (Y = +0.09 to -0.34, Z around +0.045..+0.12)
    parts.append(make_prism("LowerReceiver", [
        (0.085, 0.042), (-0.19, 0.042), (-0.23, 0.056), (-0.36, 0.062),
        (-0.36, 0.108), (0.095, 0.112), (0.115, 0.075),
    ], width_x=0.056, bevel_w=0.004, mat=m_dark))

    # Magwell collar housing
    parts.append(make_prism("MagwellCollar", [
        (-0.075, 0.048), (-0.175, 0.048), (-0.195, -0.025), (-0.095, -0.025),
    ], width_x=0.050, bevel_w=0.004, mat=m_dark))

    # Angled Heavy Energy Capacitor Magazine (-0.10 to -0.185, angled forward)
    parts.append(make_prism("EnergyMagazine", [
        (-0.095, 0.015), (-0.178, 0.015), (-0.215, -0.112), (-0.132, -0.122),
    ], width_x=0.040, bevel_w=0.004, mat=m_dark))
    # Magazine silver bottom armor baseplate
    parts.append(make_prism("MagBaseplate", [
        (-0.126, -0.108), (-0.218, -0.098), (-0.226, -0.128), (-0.134, -0.138),
    ], width_x=0.046, bevel_w=0.003, mat=m_silver))
    # Magazine glowing cyan vertical energy bars (both sides)
    for sx in (-1.0, 1.0):
        parts.append(make_prism(f"MagCore_{sx}", [
            (-0.138, -0.025), (-0.168, -0.025), (-0.188, -0.088), (-0.158, -0.088),
        ], width_x=0.008, center=(sx * 0.018, 0.0, 0.0), bevel_w=0.001, mat=m_cyan))

    # 2. UPPER RECEIVER SHROUD & RECESSED PLASMA CHAMBER
    # Rear upper body bridge
    parts.append(make_prism("UpperRearBody", [
        (0.110, 0.105), (-0.015, 0.105), (-0.015, 0.155), (0.095, 0.155), (0.120, 0.130),
    ], width_x=0.062, bevel_w=0.004, mat=m_silver))

    # Central Glowing Cyan Energy Chamber Core (Y = -0.015 .. -0.165, Z = 0.095 .. 0.145)
    parts.append(make_cyl("PlasmaChamberCore", 0.021, 0.021, 0.145, verts=16,
                          center=(0.0, -0.090, 0.122), rot=(math.pi * 0.5, 0, 0), bevel_w=0.002, mat=m_cyan))
    # Inner bright plasma fins / rings around chamber
    for ky in (-0.045, -0.090, -0.135):
        parts.append(make_bevel_box(f"ChamberRib_{ky}", (0.056, 0.012, 0.046),
                                    center=(0.0, ky, 0.122), bevel_w=0.002, mat=m_silver))

    # Top Receiver Spine & Picatinny Rail over core
    parts.append(make_bevel_box("TopBridgeRail", (0.042, 0.34, 0.022), center=(0.0, -0.08, 0.158), bevel_w=0.003, mat=m_dark))
    for i in range(11):
        ry = 0.06 - i * 0.028
        parts.append(make_bevel_box(f"RailTooth_{i}", (0.032, 0.014, 0.010), center=(0.0, ry, 0.170), bevel_w=0.0015, mat=m_silver))

    # Holographic / Iron Reflex Sight Housing (top-rear Y = +0.01 .. -0.08)
    parts.append(make_prism("HoloHood", [
        (0.025, 0.172), (-0.075, 0.172), (-0.088, 0.212), (-0.010, 0.212), (0.032, 0.194),
    ], width_x=0.038, bevel_w=0.003, mat=m_dark))
    for sx in (-1.0, 1.0):
        parts.append(make_bevel_box(f"HoloSideWing_{sx}", (0.008, 0.088, 0.036),
                                    center=(sx * 0.021, -0.030, 0.192), bevel_w=0.002, mat=m_silver))
    parts.append(make_bevel_box("HoloCyanLens", (0.022, 0.006, 0.024), center=(0.0, -0.030, 0.194), bevel_w=0.001, mat=m_cyan))

    # Receiver Silver Side Armor Plates
    for sx in (-1.0, 1.0):
        parts.append(make_prism(f"RecSideArmor_{sx}", [
            (0.065, 0.065), (-0.175, 0.065), (-0.195, 0.105), (-0.015, 0.105), (0.065, 0.135),
        ], width_x=0.012, center=(sx * 0.031, 0.0, 0.0), bevel_w=0.0025, mat=m_silver))

    # 3. SKELETAL TACTICAL STOCK (Y = +0.08 .. +0.24)
    # Upper stock spine (silver + dark)
    parts.append(make_prism("StockTopStrut", [
        (0.235, 0.102), (0.090, 0.108), (0.090, 0.148), (0.235, 0.142),
    ], width_x=0.036, bevel_w=0.0035, mat=m_silver))
    # Lower angled stock truss
    parts.append(make_prism("StockLowerStrut", [
        (0.232, 0.010), (0.165, 0.018), (0.075, 0.075), (0.105, 0.095), (0.228, 0.042),
    ], width_x=0.028, bevel_w=0.003, mat=m_dark))
    # Stock rubberized contoured buttpad
    parts.append(make_prism("StockButtpad", [
        (0.248, 0.002), (0.224, 0.005), (0.224, 0.145), (0.248, 0.142),
    ], width_x=0.042, bevel_w=0.004, mat=m_grip))
    # Cheek weld polymer saddle
    parts.append(make_bevel_box("CheekSaddle", (0.042, 0.105, 0.020), center=(0.0, 0.165, 0.144), bevel_w=0.004, mat=m_dark))
    # Rear stock cyan status slots
    for sx in (-1.0, 1.0):
        parts.append(make_bevel_box(f"StockVent_{sx}", (0.006, 0.055, 0.012), center=(sx * 0.018, 0.165, 0.122), bevel_w=0.001, mat=m_cyan))

    # 4. PISTOL GRIP & TRIGGER (Origin (0,0,0) RIGHT INSIDE PALM/WEB OF PISTOL GRIP!)
    # Tilted back ~18deg cleanly around X so hand bone encloses (0,0,0) naturally
    parts.append(make_prism("PistolGripCore", [
        (0.026, 0.048), (-0.020, 0.048), (0.002, -0.058), (0.046, -0.052),
    ], width_x=0.034, bevel_w=0.005, mat=m_grip))
    parts.append(make_prism("PistolGripSpine", [
        (0.032, 0.046), (0.018, 0.046), (0.036, -0.054), (0.052, -0.048),
    ], width_x=0.036, bevel_w=0.003, mat=m_silver))
    # Trigger guard & curved trigger
    parts.append(make_prism("TriggerGuard", [
        (-0.015, 0.008), (-0.078, 0.014), (-0.075, 0.048), (-0.064, 0.048), (-0.066, 0.024), (-0.012, 0.018),
    ], width_x=0.018, bevel_w=0.002, mat=m_silver))
    parts.append(make_bevel_box("TriggerBlade", (0.007, 0.014, 0.024), center=(0.0, -0.036, 0.034),
                                rot=(0.35, 0.0, 0.0), bevel_w=0.0015, mat=m_silver))

    # 5. FORWARD BARREL SHROUD, CONDUIT SLOTS & RIBBED FOREGRIP (Y = -0.17 .. -0.46)
    # Main upper cowl
    parts.append(make_prism("BarrelUpperCowl", [
        (-0.170, 0.108), (-0.435, 0.104), (-0.455, 0.132), (-0.425, 0.154), (-0.170, 0.155),
    ], width_x=0.056, bevel_w=0.0045, mat=m_dark))
    # Silver forward armor side guards
    for sx in (-1.0, 1.0):
        parts.append(make_prism(f"ForendSidePlate_{sx}", [
            (-0.185, 0.068), (-0.430, 0.072), (-0.452, 0.102), (-0.390, 0.125), (-0.185, 0.122),
        ], width_x=0.012, center=(sx * 0.030, 0.0, 0.0), bevel_w=0.0025, mat=m_silver))
        # Glowing cyan horizontal energy conduit strip + 5 cooling vents
        parts.append(make_bevel_box(f"ConduitBar_{sx}", (0.008, 0.215, 0.010),
                                    center=(sx * 0.031, -0.305, 0.132), bevel_w=0.001, mat=m_cyan))
        for vi in range(5):
            vy = -0.220 - vi * 0.036
            parts.append(make_bevel_box(f"VentSlot_{sx}_{vi}", (0.008, 0.018, 0.018),
                                        center=(sx * 0.034, vy, 0.095), rot=(0.0, 0.0, 0.0), bevel_w=0.001, mat=m_cyan))

    # Ribbed Underbarrel Tactical Handguard / Foregrip at Y = -0.32m (exact left-hand target!)
    parts.append(make_prism("ForegripBase", [
        (-0.225, 0.044), (-0.415, 0.046), (-0.430, 0.068), (-0.215, 0.068),
    ], width_x=0.044, bevel_w=0.004, mat=m_grip))
    for gi in range(6):
        gy = -0.248 - gi * 0.028
        parts.append(make_bevel_box(f"ForegripRib_{gi}", (0.046, 0.015, 0.018),
                                    center=(0.0, gy, 0.046), bevel_w=0.002, mat=m_silver if gi % 2 == 0 else m_grip))
    # Angled palm-stop under foregrip for visual grip anchor
    parts.append(make_prism("ForegripStop", [
        (-0.340, 0.044), (-0.378, 0.044), (-0.392, 0.020), (-0.352, 0.020),
    ], width_x=0.038, bevel_w=0.003, mat=m_grip))

    # 6. HEAVY FLUTED ENERGY BARREL & MUZZLE EMITTER (Y = -0.44 .. -0.56)
    parts.append(make_cyl("InnerBarrelTube", 0.020, 0.020, 0.135, verts=20,
                          center=(0.0, -0.495, 0.106), bevel_w=0.002, mat=m_silver))
    parts.append(make_cyl("MuzzleBrake", 0.028, 0.025, 0.072, verts=16,
                          center=(0.0, -0.525, 0.106), bevel_w=0.0025, mat=m_dark))
    # Muzzle silver collar + glowing cyan energy emitter ring at bore mouth
    parts.append(make_cyl("MuzzleCollar", 0.030, 0.030, 0.018, verts=16,
                          center=(0.0, -0.485, 0.106), bevel_w=0.002, mat=m_silver))
    parts.append(make_torus_ring("MuzzleCyanRing", 0.017, 0.0045, seg_u=20, seg_v=8,
                                 center=(0.0, -0.561, 0.106), rot=(math.pi * 0.5, 0, 0), mat=m_cyan))
    parts.append(make_cyl("MuzzleCoreGlow", 0.011, 0.011, 0.010, verts=16,
                          center=(0.0, -0.557, 0.106), bevel_w=0.001, mat=m_cyan))

    # Lower secondary plasma return rod beneath barrel
    parts.append(make_cyl("UnderBarrelCoil", 0.012, 0.012, 0.095, verts=14,
                          center=(0.0, -0.470, 0.068), bevel_w=0.0015, mat=m_silver))

    # Assign UVs cleanly to every component based on its material band
    for obj in parts:
        mat_name = obj.data.materials[0].name
        umin, umax = band_map[mat_name]
        assign_band_uvs(obj, umin, umax, scale=4.0)

    # Join all parts cleanly into one single multi-material static mesh with origin at Pistol Grip (0,0,0)
    bpy.ops.object.select_all(action='DESELECT')
    for obj in parts:
        obj.select_set(True)
    bpy.context.view_layer.objects.active = parts[0]
    bpy.ops.object.join()
    rifle = bpy.context.view_layer.objects.active
    rifle.name = "PrimaryEnergyRifle"

    # Compute exact polygon & bounding telemetry
    tri_count = sum(len(p.vertices) - 2 for p in rifle.data.polygons)
    bbox = [Vector(b) for b in rifle.bound_box]
    xs = [v.x for v in bbox]; ys = [v.y for v in bbox]; zs = [v.z for v in bbox]
    print(f"Rifle mesh: verts={len(rifle.data.vertices)} polys={len(rifle.data.polygons)} tris={tri_count}")
    print(f"Rifle bounds (Blender local): X=[{min(xs):.3f},{max(xs):.3f}] Y=[{min(ys):.3f},{max(ys):.3f}] Z=[{min(zs):.3f},{max(zs):.3f}]")

    bpy.ops.export_scene.gltf(
        filepath=OUT_GLB,
        export_format='GLB',
        use_selection=True,
        export_yup=True,
        export_normals=True,
        export_tangents=True,
        export_texcoords=True,
    )
    print(f"Exported {OUT_GLB} ({os.path.getsize(OUT_GLB)} bytes)")

    # Render 4 clean Eevee previews (Side, Front, 3/4, Rear-3/4) to visually inspect!
    scene = bpy.context.scene
    scene.render.engine = 'BLENDER_EEVEE'
    scene.render.resolution_x = 640
    scene.render.resolution_y = 420
    if scene.world is None:
        scene.world = bpy.data.worlds.new("World")
    scene.world.use_nodes = True
    bg = scene.world.node_tree.nodes.get("Background")
    if bg:
        bg.inputs["Color"].default_value = (0.04, 0.05, 0.08, 1.0)
        bg.inputs["Strength"].default_value = 1.4

    # Three-point studio key + cool cyan rim light
    for lname, lpos, energy, col in [
        ("KeyLight", (1.2, -1.0, 1.4), 60.0, (1.0, 0.94, 0.88)),
        ("FillLight", (-1.4, -0.6, 0.5), 25.0, (0.55, 0.72, 1.0)),
        ("RimLight", (-0.5, 1.3, 1.0), 40.0, (0.35, 0.85, 1.0)),
    ]:
        ldata = bpy.data.lights.new(lname, type='POINT')
        ldata.energy = energy
        ldata.color = col
        lobj = bpy.data.objects.new(lname, ldata)
        scene.collection.objects.link(lobj)
        lobj.location = lpos

    cam_data = bpy.data.cameras.new("PrevCam")
    cam_obj = bpy.data.objects.new("PrevCam", cam_data)
    scene.collection.objects.link(cam_obj)
    scene.camera = cam_obj

    target = Vector((0.0, -0.16, 0.07))
    views = [
        ("rifle_side.png",         (1.18, -0.16, 0.08)),
        ("rifle_front.png",        (0.22, -0.94, 0.16)),
        ("rifle_threequarter.png", (0.76, -0.74, 0.30)),
        ("rifle_rear_top.png",     (0.55,  0.65, 0.36)),
    ]
    for fn, pos in views:
        cam_obj.location = Vector(pos)
        cam_obj.rotation_euler = (target - cam_obj.location).to_track_quat('-Z', 'Y').to_euler()
        scene.render.filepath = os.path.join(PREVIEW_DIR, fn)
        bpy.ops.render.render(write_still=True)
    print("Rendered 4 weapon previews.")


if __name__ == "__main__":
    build_rifle()
