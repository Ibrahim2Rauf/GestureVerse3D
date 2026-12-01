"""Procedural CC0 PBR texture and 3D GLB generator for Phase D (Alien Flora & Energy Crystals).

Run headless via Blender 5.3+:
  blender.exe -b --python tools/generate_phase_d_assets.py

Produces:
  assets/textures/flora/flora_{albedo,normal,roughness}.png
  assets/textures/crystals/crystal_{albedo,normal,roughness}.png
  assets/models/flora/{flora_grass_tuft,flora_ground_fern,flora_shrub_broad,
    flora_shrub_spined,flora_tree_canopy,flora_landmark_blossom}.glb
  assets/models/crystals/{crystal_small_shard,crystal_cluster_medium,
    crystal_outcrop_large,crystal_landmark_spire}.glb
"""

import math
import os
import bmesh
import bpy
import mathutils
from mathutils import Vector, Matrix, Euler, noise
import numpy as np


ROOT_DIR = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
TEX_FLORA_DIR = os.path.join(ROOT_DIR, "assets", "textures", "flora")
TEX_CRYSTAL_DIR = os.path.join(ROOT_DIR, "assets", "textures", "crystals")
MODEL_FLORA_DIR = os.path.join(ROOT_DIR, "assets", "models", "flora")
MODEL_CRYSTAL_DIR = os.path.join(ROOT_DIR, "assets", "models", "crystals")

for d in (TEX_FLORA_DIR, TEX_CRYSTAL_DIR, MODEL_FLORA_DIR, MODEL_CRYSTAL_DIR):
    os.makedirs(d, exist_ok=True)


# ---------------------------------------------------------------------------
# Periodic Seamless Noise & PNG Saving Helpers
# ---------------------------------------------------------------------------

def _periodic_value_noise(size: int, period: int, rng: np.random.Generator) -> np.ndarray:
    grid = rng.random((period, period), dtype=np.float32)
    coords = (np.arange(size, dtype=np.float32) / size) * period
    x0 = np.floor(coords).astype(np.int32) % period
    x1 = (x0 + 1) % period
    tx = coords - np.floor(coords)
    tx = tx * tx * (3.0 - 2.0 * tx)
    c00 = grid[np.ix_(x0, x0)]
    c10 = grid[np.ix_(x0, x1)]
    c01 = grid[np.ix_(x1, x0)]
    c11 = grid[np.ix_(x1, x1)]
    wy = tx[:, None]
    wx = tx[None, :]
    return (c00 * (1.0 - wx) + c10 * wx) * (1.0 - wy) + (c01 * (1.0 - wx) + c11 * wx) * wy


def periodic_fbm(size: int, base_period: int, octaves: int, seed: int = 42) -> np.ndarray:
    rng = np.random.default_rng(seed)
    acc = np.zeros((size, size), dtype=np.float32)
    amp = 1.0
    norm = 0.0
    p = base_period
    for _ in range(octaves):
        if p >= size:
            break
        acc += _periodic_value_noise(size, p, rng) * amp
        norm += amp
        amp *= 0.5
        p *= 2
    return acc / max(norm, 1e-6)


def height_to_normal(height: np.ndarray, strength: float = 5.0) -> np.ndarray:
    xm = np.roll(height, 1, axis=1)
    xp = np.roll(height, -1, axis=1)
    ym = np.roll(height, 1, axis=0)
    yp = np.roll(height, -1, axis=0)
    dx = (xp - xm) * 0.5 * strength
    dy = (yp - ym) * 0.5 * strength
    nx, ny, nz = -dx, -dy, np.ones_like(height)
    inv = 1.0 / np.sqrt(nx * nx + ny * ny + nz * nz + 1e-8)
    rgb = np.stack([nx * inv * 0.5 + 0.5, ny * inv * 0.5 + 0.5, nz * inv * 0.5 + 0.5], axis=-1)
    return np.clip(rgb * 255.0, 0, 255).astype(np.uint8)


def save_png(filepath: str, data: np.ndarray):
    h, w = data.shape[0], data.shape[1]
    if data.ndim == 2:
        g = data.astype(np.float32) / 255.0 if data.dtype == np.uint8 else np.clip(data, 0.0, 1.0).astype(np.float32)
        rgba = np.stack([g, g, g, np.ones_like(g)], axis=-1)
    else:
        rgb = data.astype(np.float32) / 255.0 if data.dtype == np.uint8 else np.clip(data, 0.0, 1.0).astype(np.float32)
        rgba = np.concatenate([rgb, np.ones((h, w, 1), dtype=np.float32)], axis=-1)
    rgba_flip = np.flipud(rgba).ravel()
    img = bpy.data.images.new(name=os.path.basename(filepath), width=w, height=h, alpha=False)
    img.colorspace_settings.name = 'Non-Color' if ('normal' in filepath or 'rough' in filepath) else 'sRGB'
    img.pixels.foreach_set(rgba_flip)
    img.filepath_raw = filepath
    img.file_format = 'PNG'
    img.save()
    bpy.data.images.remove(img)


# ---------------------------------------------------------------------------
# Flora & Crystal PBR Textures (1024x1024)
# ---------------------------------------------------------------------------

def generate_textures():
    N = 1024
    print("Generating Phase D PBR texture sets (flora + crystals)...")
    # Notice: Blender bottom-to-top, here row 0 = top (v=1), row N-1 = bottom (v=0)
    yy_top, xx = np.mgrid[0:N, 0:N].astype(np.float32) / N
    vv = 1.0 - yy_top  # UV.y: 0 at bottom (bark/base), 1 at top (leaf tip / crystal tip)

    # 1. ALIEN FLORA TEXTURE (UV partitioned: v in [0..0.34] = Alien Bark, v in [0.36..1.0] = Violet Fronds)
    f_macro = periodic_fbm(N, 8, 5, seed=201)
    f_fine = periodic_fbm(N, 64, 3, seed=207)

    # Bark zone (vertical fibrous alien bark ridges)
    bark_fibers = 0.5 + 0.5 * np.sin((xx * 22.0 + f_macro * 2.4) * 2.0 * np.pi)
    bark_h = 0.45 * bark_fibers + 0.35 * f_macro + 0.20 * f_fine
    bark_dark = np.array([0.16, 0.11, 0.17], dtype=np.float32)
    bark_light = np.array([0.34, 0.24, 0.35], dtype=np.float32)
    bt = np.clip(bark_h, 0.0, 1.0)[..., None]
    bark_rgb = bark_dark * (1.0 - bt) + bark_light * bt

    # Leaf / Frond zone (v = 0.36..1.0): central midrib around u=0.5, chevron lateral veins!
    v_leaf = np.clip((vv - 0.36) / 0.64, 0.0, 1.0)
    u_dist = np.abs(xx - 0.5) * 2.0  # 0 at center spine, 1 at leaf margin
    midrib = np.exp(-((u_dist * 10.0) ** 2))
    vein_coord = (v_leaf * 14.0 - u_dist * 4.5 + f_macro * 0.45) * 2.0 * np.pi
    lat_vein = np.clip(0.5 + 0.5 * np.cos(vein_coord), 0.0, 1.0) ** 4.0 * (1.0 - u_dist * 0.65)
    leaf_h = 0.35 * midrib + 0.32 * lat_vein + 0.20 * f_macro + 0.13 * f_fine

    deep_plum = np.array([0.22, 0.09, 0.30], dtype=np.float32)
    rich_violet = np.array([0.46, 0.18, 0.56], dtype=np.float32)
    magenta_vein = np.array([0.74, 0.34, 0.82], dtype=np.float32)
    tip_indigo_teal = np.array([0.36, 0.52, 0.78], dtype=np.float32)

    lt = np.clip(v_leaf * 0.55 + f_macro * 0.45, 0.0, 1.0)[..., None]
    leaf_rgb = deep_plum * (1.0 - lt) + rich_violet * lt
    vein_mask = np.clip(midrib * 0.72 + lat_vein * 0.55, 0.0, 1.0)[..., None]
    leaf_rgb = leaf_rgb * (1.0 - vein_mask * 0.65) + magenta_vein * (vein_mask * 0.65)
    tip_tint = (np.clip((v_leaf - 0.65) / 0.35, 0.0, 1.0) ** 1.4)[..., None]
    leaf_rgb = leaf_rgb * (1.0 - tip_tint * 0.42) + tip_indigo_teal * (tip_tint * 0.42)
    leaf_rgb *= (0.90 + 0.20 * f_fine[..., None])

    is_leaf = np.clip((vv - 0.33) / 0.04, 0.0, 1.0)[..., None]
    flora_rgb = bark_rgb * (1.0 - is_leaf) + leaf_rgb * is_leaf
    flora_h = bark_h * (1.0 - is_leaf[..., 0]) + leaf_h * is_leaf[..., 0]
    flora_rough = np.where(
        vv < 0.35,
        np.clip(0.84 - 0.14 * bark_h, 0.62, 0.94),
        np.clip(0.56 - 0.20 * midrib - 0.12 * lat_vein + 0.10 * f_fine, 0.32, 0.72),
    )

    save_png(os.path.join(TEX_FLORA_DIR, "flora_albedo.png"), flora_rgb)
    save_png(os.path.join(TEX_FLORA_DIR, "flora_normal.png"), height_to_normal(flora_h, strength=5.5))
    save_png(os.path.join(TEX_FLORA_DIR, "flora_roughness.png"), flora_rough)

    # 2. ENERGY CRYSTAL TEXTURE (v < 0.22 = mineral host rock collar, v >= 0.24 = striated energy crystal)
    c_macro = periodic_fbm(N, 8, 4, seed=301)
    c_fine = periodic_fbm(N, 64, 3, seed=307)

    # Fine straight crystal growth striations + irregular smoky internal crystalline inclusions (no crosshatch grid)
    striations = 0.5 + 0.5 * np.sin((vv * 64.0 + c_fine * 0.08) * 2.0 * np.pi)
    vein_field = periodic_fbm(N, 6, 4, seed=313)
    inclusions = np.clip(1.0 - np.abs(vein_field - 0.52) * 14.0, 0.0, 1.0) ** 1.6
    shimmer = periodic_fbm(N, 12, 4, seed=319)
    crys_h = 0.28 * striations + 0.44 * inclusions + 0.28 * shimmer

    collar_rgb = np.array([0.26, 0.18, 0.19], dtype=np.float32)[None, None, :] * (0.8 + 0.4 * c_macro[..., None])
    crys_deep = np.array([0.03, 0.26, 0.68], dtype=np.float32)
    crys_cyan = np.array([0.12, 0.78, 0.98], dtype=np.float32)
    crys_core = np.array([0.78, 0.98, 1.00], dtype=np.float32)
    ct = np.clip(vv * 0.68 + shimmer * 0.32, 0.0, 1.0)[..., None]
    crys_rgb = crys_deep * (1.0 - ct) + crys_cyan * ct
    crys_rgb = crys_rgb * (1.0 - (inclusions * 0.48 + striations * 0.10)[..., None]) + crys_core * ((inclusions * 0.48 + striations * 0.10)[..., None])

    is_crys = np.clip((vv - 0.20) / 0.04, 0.0, 1.0)[..., None]
    crystal_rgb = collar_rgb * (1.0 - is_crys) + crys_rgb * is_crys
    crystal_h = c_macro * (1.0 - is_crys[..., 0]) + crys_h * is_crys[..., 0]
    crystal_rough = np.where(
        vv < 0.22,
        np.clip(0.88 - 0.12 * c_macro, 0.72, 0.96),
        np.clip(0.12 + 0.08 * striations - 0.05 * shimmer, 0.06, 0.26),
    )

    save_png(os.path.join(TEX_CRYSTAL_DIR, "crystal_albedo.png"), crystal_rgb)
    save_png(os.path.join(TEX_CRYSTAL_DIR, "crystal_normal.png"), height_to_normal(crystal_h, strength=4.2))
    save_png(os.path.join(TEX_CRYSTAL_DIR, "crystal_roughness.png"), crystal_rough)
    print("  Saved flora & crystal PBR maps.")


# ---------------------------------------------------------------------------
# Blender Export & Geometry Builders
# ---------------------------------------------------------------------------

def clear_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def export_glb(objs: list, out_path: str, name: str, smooth_faces: bool = True,
               base_color=(0.55, 0.30, 0.65, 1.0), roughness=0.5):
    bpy.ops.object.select_all(action='DESELECT')
    for o in objs:
        o.select_set(True)
    bpy.context.view_layer.objects.active = objs[0]
    if len(objs) > 1:
        bpy.ops.object.join()
    joined = bpy.context.active_object
    joined.name = name
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)

    bpy.ops.object.mode_set(mode='EDIT')
    bpy.ops.mesh.select_all(action='SELECT')
    bpy.ops.mesh.normals_make_consistent(inside=False)
    bpy.ops.object.mode_set(mode='OBJECT')

    mesh = joined.data
    for p in mesh.polygons:
        p.use_smooth = smooth_faces

    mat = bpy.data.materials.new(name=f"{name}_Mat")
    bsdf = mat.node_tree.nodes.get("Principled BSDF") if hasattr(mat, "node_tree") and mat.node_tree else None
    if bsdf:
        bsdf.inputs["Base Color"].default_value = base_color
        bsdf.inputs["Roughness"].default_value = roughness
    mesh.materials.clear()
    mesh.materials.append(mat)

    bpy.ops.export_scene.gltf(
        filepath=out_path,
        export_format='GLB',
        use_selection=True,
        export_yup=True,
        export_normals=True,
        export_tangents=True,
        export_texcoords=True,
        export_apply=True,
    )
    tris = sum(len(p.vertices) - 2 for p in mesh.polygons)
    print(f"  Exported {os.path.basename(out_path):28s} | verts={len(mesh.vertices):5d} tris={tris:5d}")


def add_curved_frond(bm, uv_layer, base_pos: Vector, yaw: float, pitch_start: float,
                     length: float, width: float, arch_drop: float, thickness: float = 0.045,
                     segs_l: int = 12, twist: float = 0.0, cup: float = 0.14):
    """Add a thick, sculpted 3D curved alien frond/blade with explicit midrib UV (u in 0..1, v in 0.38..1.0)."""
    rot_z = Matrix.Rotation(yaw, 4, 'Z')
    rows_top = []
    rows_bot = []

    for i in range(segs_l + 1):
        t = i / segs_l  # 0 at base -> 1 at tip
        # Arch curve in local XZ plane then rotated by yaw
        dist = t * length
        # Initial upward pitch curving gracefully outward/downward
        z = dist * math.sin(pitch_start) - arch_drop * (t ** 2.15)
        r = dist * math.cos(pitch_start * 0.72)

        # Leaf width profile: sturdy stem socket -> flared belly -> tapered spear tip (never razor-pinched at base)
        bell = math.sin(math.pi * (t ** 0.72)) * (1.0 - 0.16 * t)
        w = width * max(bell, 0.24 * (1.0 - t))
        w = max(w, 0.03 * width)
        th = thickness * (1.25 - 0.85 * t)

        center_local = rot_z @ Vector((r - 0.05 * length * (1.0 - t), 0.0, z)) + base_pos
        fwd_dir = (rot_z @ Vector((1.0, 0.0, 0.0))).normalized()
        side_dir = (rot_z @ Vector((0.0, 1.0, 0.0))).normalized()
        up_dir = Vector((0.0, 0.0, 1.0))

        # Slight roll/twist along length for natural organic silhouette
        twist_mat = Matrix.Rotation(twist * t, 3, fwd_dir)
        side_dir = twist_mat @ side_dir
        up_dir = twist_mat @ up_dir

        # 5 cross-section points across width: left margin, left rib, center spine, right rib, right margin
        u_vals = [0.0, 0.25, 0.5, 0.75, 1.0]
        v_coord = 0.38 + 0.62 * t

        top_row = []
        bot_row = []
        for ui in u_vals:
            s = (ui - 0.5) * 2.0  # -1..1
            edge_cup = cup * width * (abs(s) ** 1.4)
            spine_keel = th * (1.0 - 0.85 * abs(s))
            pos_top = center_local + side_dir * (s * w * 0.5) + up_dir * (edge_cup + spine_keel * 0.5)
            pos_bot = center_local + side_dir * (s * w * 0.5) + up_dir * (edge_cup - spine_keel * 0.5)
            top_row.append((bm.verts.new(pos_top), ui, v_coord))
            bot_row.append((bm.verts.new(pos_bot), ui, v_coord))
        rows_top.append(top_row)
        rows_bot.append(bot_row)

    def make_uv_face(quad):
        verts = [q[0] for q in quad]
        if len(set(verts)) < 3:
            return
        try:
            f = bm.faces.new(verts)
            for loop, q in zip(f.loops, quad):
                loop[uv_layer].uv = (q[1], q[2])
        except ValueError:
            pass

    for i in range(segs_l):
        for j in range(4):
            # Top surface
            make_uv_face([rows_top[i][j], rows_top[i][j + 1], rows_top[i + 1][j + 1], rows_top[i + 1][j]])
            # Bottom surface
            make_uv_face([rows_bot[i][j + 1], rows_bot[i][j], rows_bot[i + 1][j], rows_bot[i + 1][j + 1]])
        # Left & right side thickness seams
        make_uv_face([rows_bot[i][0], rows_top[i][0], rows_top[i + 1][0], rows_bot[i + 1][0]])
        make_uv_face([rows_top[i][4], rows_bot[i][4], rows_bot[i + 1][4], rows_top[i + 1][4]])


def add_curved_trunk(bm, uv_layer, points: list, radii: list, segs_r: int = 10,
                     uv_v_max: float = 0.32, root_flare: bool = True):
    """Build an organic curved alien stem/trunk along 3D spine points (UV.v in [0..uv_v_max])."""
    rings = []
    n = len(points)
    for i, (pt, rad) in enumerate(zip(points, radii)):
        t = i / max(n - 1, 1)
        if i < n - 1:
            tang = (points[i + 1] - pt).normalized()
        else:
            tang = (pt - points[i - 1]).normalized()
        ref = Vector((0.0, 1.0, 0.0)) if abs(tang.y) < 0.9 else Vector((1.0, 0.0, 0.0))
        binorm = tang.cross(ref).normalized()
        norm = binorm.cross(tang).normalized()

        row = []
        for s in range(segs_r):
            ang = (s / segs_r) * 2.0 * math.pi
            rib = 1.0 + 0.14 * math.sin(ang * 5.0 + t * 3.0)
            if root_flare and t < 0.25:
                rib += 0.38 * ((1.0 - t / 0.25) ** 1.5) * (0.5 + 0.5 * math.cos(ang * 4.0))
            off = (binorm * math.cos(ang) + norm * math.sin(ang)) * (rad * rib)
            row.append((bm.verts.new(pt + off), s / segs_r, t * uv_v_max))
        rings.append(row)

    for i in range(n - 1):
        for s in range(segs_r):
            ns = (s + 1) % segs_r
            v00, u00, w00 = rings[i][s]
            v10, u10, w10 = rings[i][ns]
            v11, u11, w11 = rings[i + 1][ns]
            v01, u01, w01 = rings[i + 1][s]
            f = bm.faces.new((v00, v10, v11, v01))
            for loop, uv in zip(f.loops, ((u00, w00), (1.0 if ns == 0 else u10, w10), (1.0 if ns == 0 else u11, w11), (u01, w01))):
                loop[uv_layer].uv = uv


def build_flora_grass_tuft():
    clear_scene()
    bm = bmesh.new()
    uv = bm.loops.layers.uv.new("UVMap")
    rng = np.random.default_rng(11)
    # 16 curved tapering blades with subtle twist & varied heights
    for k in range(16):
        ring_frac = 0.25 if k < 6 else 0.75
        ang = (k / 16.0) * 2.0 * math.pi + rng.uniform(-0.22, 0.22)
        off = Vector((math.cos(ang), math.sin(ang), 0.0)) * (0.14 * ring_frac) + Vector((0, 0, -0.08))
        pitch = rng.uniform(0.95, 1.38) if k < 6 else rng.uniform(0.60, 1.05)
        length = rng.uniform(0.62, 0.92) if k < 6 else rng.uniform(0.45, 0.72)
        add_curved_frond(
            bm, uv, off, yaw=ang, pitch_start=pitch, length=length,
            width=rng.uniform(0.08, 0.13), arch_drop=rng.uniform(0.18, 0.34),
            thickness=0.018, segs_l=8, twist=rng.uniform(-0.4, 0.4), cup=0.08
        )
    bmesh.ops.triangulate(bm, faces=bm.faces)
    mesh = bpy.data.meshes.new("FloraGrassTuft")
    bm.to_mesh(mesh)
    bm.free()
    obj = bpy.data.objects.new("FloraGrassTuft", mesh)
    bpy.context.collection.objects.link(obj)
    export_glb([obj], os.path.join(MODEL_FLORA_DIR, "flora_grass_tuft.glb"), "FloraGrassTuft", True, (0.36, 0.24, 0.56, 1.0), 0.48)


def build_flora_ground_fern():
    clear_scene()
    bm = bmesh.new()
    uv = bm.loops.layers.uv.new("UVMap")
    rng = np.random.default_rng(22)
    # Central short crown socket
    pts = [Vector((0, 0, -0.15)), Vector((0, 0, 0.02)), Vector((0, 0, 0.14))]
    add_curved_trunk(bm, uv, pts, [0.18, 0.16, 0.11], segs_r=10, root_flare=False)
    # 2 whorls of 9 wide cupped succulent alien petals/fronds
    for k in range(5):
        ang = (k / 5.0) * 2.0 * math.pi + 0.15
        add_curved_frond(bm, uv, Vector((0, 0, 0.10)), yaw=ang, pitch_start=0.82,
                         length=0.58, width=0.34, arch_drop=0.22, thickness=0.04, segs_l=10, cup=0.22)
    for k in range(6):
        ang = (k / 6.0) * 2.0 * math.pi + 0.45
        add_curved_frond(bm, uv, Vector((0, 0, 0.04)), yaw=ang, pitch_start=0.42,
                         length=0.76, width=0.42, arch_drop=0.26, thickness=0.045, segs_l=10, twist=rng.uniform(-0.15, 0.15), cup=0.20)
    bmesh.ops.triangulate(bm, faces=bm.faces)
    mesh = bpy.data.meshes.new("FloraGroundFern")
    bm.to_mesh(mesh)
    bm.free()
    obj = bpy.data.objects.new("FloraGroundFern", mesh)
    bpy.context.collection.objects.link(obj)
    export_glb([obj], os.path.join(MODEL_FLORA_DIR, "flora_ground_fern.glb"), "FloraGroundFern", True, (0.42, 0.18, 0.52, 1.0), 0.45)


def build_flora_shrub_broad():
    clear_scene()
    bm = bmesh.new()
    uv = bm.loops.layers.uv.new("UVMap")
    rng = np.random.default_rng(33)
    # Sturdy short branching woody stem base + 2 tiers of sweeping broad purple alien fronds (matches foreground right of ref)
    add_curved_trunk(bm, uv, [Vector((0, 0, -0.28)), Vector((0.02, 0.0, 0.05)), Vector((0.04, -0.02, 0.36))],
                     [0.24, 0.17, 0.14], segs_r=12)
    for tier, count, z0, pitch, l_rng, w_rng, drop in [
        (0, 6, 0.24, 0.52, (1.15, 1.38), (0.42, 0.52), 0.48),
        (1, 5, 0.34, 0.88, (0.85, 1.05), (0.34, 0.42), 0.38),
    ]:
        for k in range(count):
            ang = (k / count) * 2.0 * math.pi + tier * 0.45 + rng.uniform(-0.14, 0.14)
            add_curved_frond(
                bm, uv, Vector((0.03, -0.01, z0)), yaw=ang,
                pitch_start=pitch + rng.uniform(-0.08, 0.08),
                length=rng.uniform(*l_rng), width=rng.uniform(*w_rng),
                arch_drop=drop, thickness=0.045, segs_l=12,
                twist=rng.uniform(-0.22, 0.22), cup=0.18
            )
    bmesh.ops.triangulate(bm, faces=bm.faces)
    mesh = bpy.data.meshes.new("FloraShrubBroad")
    bm.to_mesh(mesh)
    bm.free()
    obj = bpy.data.objects.new("FloraShrubBroad", mesh)
    bpy.context.collection.objects.link(obj)
    export_glb([obj], os.path.join(MODEL_FLORA_DIR, "flora_shrub_broad.glb"), "FloraShrubBroad", True, (0.50, 0.20, 0.62, 1.0), 0.44)


def build_flora_shrub_spined():
    clear_scene()
    bm = bmesh.new()
    uv = bm.loops.layers.uv.new("UVMap")
    # 5 curving organic alien stalks radiating outward with flared petal-cups at each tip
    stalk_specs = [
        (0.0, 0.0, 1.45, 0.09, 0.0),
        (0.55, 0.35, 1.25, 0.075, 0.2),
        (-0.48, 0.42, 1.15, 0.07, 1.8),
        (-0.35, -0.52, 1.30, 0.075, 3.4),
        (0.46, -0.44, 1.05, 0.068, 5.0),
    ]
    for dx, dy, h, rad, rot in stalk_specs:
        pts = [
            Vector((dx * 0.08, dy * 0.08, -0.25)),
            Vector((dx * 0.25, dy * 0.25, h * 0.30)),
            Vector((dx * 0.68, dy * 0.68, h * 0.68)),
            Vector((dx * 0.95, dy * 0.95, h)),
        ]
        add_curved_trunk(bm, uv, pts, [rad * 1.4, rad, rad * 0.85, rad * 0.7], segs_r=10)
        tip = pts[-1]
        for k in range(5):
            ang = rot + (k / 5.0) * 2.0 * math.pi
            add_curved_frond(bm, uv, tip, yaw=ang, pitch_start=0.65, length=0.46,
                             width=0.22, arch_drop=0.14, thickness=0.032, segs_l=8, cup=0.24)
    bmesh.ops.triangulate(bm, faces=bm.faces)
    mesh = bpy.data.meshes.new("FloraShrubSpined")
    bm.to_mesh(mesh)
    bm.free()
    obj = bpy.data.objects.new("FloraShrubSpined", mesh)
    bpy.context.collection.objects.link(obj)
    export_glb([obj], os.path.join(MODEL_FLORA_DIR, "flora_shrub_spined.glb"), "FloraShrubSpined", True, (0.45, 0.24, 0.58, 1.0), 0.46)


def build_flora_tree_canopy():
    clear_scene()
    bm = bmesh.new()
    uv = bm.loops.layers.uv.new("UVMap")
    rng = np.random.default_rng(44)
    # Sculpted curved palm-like alien canopy tree (matches tall purple trees on canyon ledges in reference)
    trunk_pts = [
        Vector((0.0, 0.0, -0.45)),
        Vector((0.05, 0.02, 0.45)),
        Vector((0.24, 0.08, 1.55)),
        Vector((0.46, 0.14, 2.65)),
        Vector((0.58, 0.16, 3.65)),
        Vector((0.62, 0.15, 4.30)),
    ]
    add_curved_trunk(bm, uv, trunk_pts, [0.40, 0.29, 0.24, 0.21, 0.18, 0.20], segs_r=14)
    crown = trunk_pts[-1]
    for tier, count, z_off, pitch, l_rng, w_rng, drop in [
        (0, 7, -0.05, 0.36, (2.1, 2.45), (0.64, 0.78), 1.05),
        (1, 5, 0.08, 0.78, (1.65, 1.95), (0.50, 0.62), 0.76),
    ]:
        for k in range(count):
            ang = (k / count) * 2.0 * math.pi + tier * 0.48 + rng.uniform(-0.12, 0.12)
            add_curved_frond(
                bm, uv, crown + Vector((0, 0, z_off)), yaw=ang,
                pitch_start=pitch + rng.uniform(-0.07, 0.07),
                length=rng.uniform(*l_rng), width=rng.uniform(*w_rng),
                arch_drop=drop, thickness=0.065, segs_l=14,
                twist=rng.uniform(-0.18, 0.18), cup=0.16
            )
    bmesh.ops.triangulate(bm, faces=bm.faces)
    mesh = bpy.data.meshes.new("FloraTreeCanopy")
    bm.to_mesh(mesh)
    bm.free()
    obj = bpy.data.objects.new("FloraTreeCanopy", mesh)
    bpy.context.collection.objects.link(obj)
    export_glb([obj], os.path.join(MODEL_FLORA_DIR, "flora_tree_canopy.glb"), "FloraTreeCanopy", True, (0.52, 0.20, 0.65, 1.0), 0.44)


def build_flora_landmark_blossom():
    clear_scene()
    bm = bmesh.new()
    uv = bm.loops.layers.uv.new("UVMap")
    rng = np.random.default_rng(55)
    # Rare monumental twin-trunked alien canopy landmark (~6.2m tall)
    main_pts = [
        Vector((0.0, 0.0, -0.55)),
        Vector((-0.12, 0.06, 0.70)),
        Vector((0.18, 0.22, 2.20)),
        Vector((0.48, 0.12, 3.85)),
        Vector((0.62, -0.05, 5.20)),
    ]
    sub_pts = [
        Vector((0.10, -0.08, -0.50)),
        Vector((-0.26, -0.18, 0.85)),
        Vector((-0.62, -0.30, 2.15)),
        Vector((-0.82, -0.25, 3.35)),
    ]
    add_curved_trunk(bm, uv, main_pts, [0.54, 0.36, 0.28, 0.23, 0.22], segs_r=14)
    add_curved_trunk(bm, uv, sub_pts, [0.36, 0.24, 0.18, 0.15], segs_r=12)

    for c_pt, c_scale, count_low, count_hi in [
        (main_pts[-1], 1.18, 8, 6),
        (sub_pts[-1], 0.82, 6, 4),
    ]:
        for k in range(count_low):
            ang = (k / count_low) * 2.0 * math.pi + rng.uniform(-0.12, 0.12)
            add_curved_frond(bm, uv, c_pt, yaw=ang, pitch_start=0.38,
                             length=2.45 * c_scale, width=0.72 * c_scale, arch_drop=1.15 * c_scale,
                             thickness=0.07, segs_l=14, cup=0.18)
        for k in range(count_hi):
            ang = (k / count_hi) * 2.0 * math.pi + 0.35
            add_curved_frond(bm, uv, c_pt + Vector((0, 0, 0.12)), yaw=ang, pitch_start=0.92,
                             length=1.75 * c_scale, width=0.56 * c_scale, arch_drop=0.68 * c_scale,
                             thickness=0.06, segs_l=12, cup=0.22)

    bmesh.ops.triangulate(bm, faces=bm.faces)
    mesh = bpy.data.meshes.new("FloraLandmarkBlossom")
    bm.to_mesh(mesh)
    bm.free()
    obj = bpy.data.objects.new("FloraLandmarkBlossom", mesh)
    bpy.context.collection.objects.link(obj)
    export_glb([obj], os.path.join(MODEL_FLORA_DIR, "flora_landmark_blossom.glb"), "FloraLandmarkBlossom", True, (0.56, 0.22, 0.68, 1.0), 0.42)


# ---------------------------------------------------------------------------
# Energy Crystal Builders (Faceted Hexagonal/Heptagonal Prisms + Rock Collar)
# ---------------------------------------------------------------------------

def add_crystal_prism(bm, uv_layer, base_pos: Vector, tilt_euler: Euler,
                      radius: float, height: float, sides: int = 6,
                      taper: float = 0.74, asym: float = 0.14, seed: float = 1.0):
    """Add an angular faceted hexagonal/heptagonal terminated crystal prism (UV.v in 0.26..1.0)."""
    rot = tilt_euler.to_matrix().to_4x4()
    xform = Matrix.Translation(base_pos) @ rot

    # Subtle asymmetrical radius per facet for authentic natural quartz proportions
    rad_mul = [1.0 + asym * math.sin(s * 2.1 + seed) for s in range(sides)]

    # Bottom embedded ring, upper shaft ring (angled), shoulder bevel, apex tip
    h_mid = height * 0.52
    h_shoulder = height * 0.78
    bot_verts = []
    mid_verts = []
    sh_verts = []
    for s in range(sides):
        ang = (s / sides) * 2.0 * math.pi
        r_b = radius * rad_mul[s]
        r_mid = r_b * (0.94 + 0.06 * taper)
        r_sh = r_b * taper
        p_b = xform @ Vector((math.cos(ang) * r_b, math.sin(ang) * r_b, -0.22 * radius))
        p_mid = xform @ Vector((math.cos(ang) * r_mid, math.sin(ang) * r_mid, h_mid))
        p_sh = xform @ Vector((math.cos(ang) * r_sh, math.sin(ang) * r_sh, h_shoulder + 0.06 * radius * math.sin(ang + seed)))
        bot_verts.append(bm.verts.new(p_b))
        mid_verts.append(bm.verts.new(p_mid))
        sh_verts.append(bm.verts.new(p_sh))

    apex_off = Vector((0.08 * radius * math.cos(seed), 0.08 * radius * math.sin(seed), height))
    v_apex = bm.verts.new(xform @ apex_off)
    v_bot_c = bm.verts.new(xform @ Vector((0.0, 0.0, -0.25 * radius)))

    # Crisp split-normal faces with UVs mapped cleanly to crystal region (v in 0.28..1.0)
    for s in range(sides):
        ns = (s + 1) % sides
        u0 = s / sides
        u1 = (s + 1) / sides

        f_lo = bm.faces.new((bot_verts[s], bot_verts[ns], mid_verts[ns], mid_verts[s]))
        for loop, uv in zip(f_lo.loops, ((u0, 0.28), (u1, 0.28), (u1, 0.56), (u0, 0.56))):
            loop[uv_layer].uv = uv

        f_hi = bm.faces.new((mid_verts[s], mid_verts[ns], sh_verts[ns], sh_verts[s]))
        for loop, uv in zip(f_hi.loops, ((u0, 0.56), (u1, 0.56), (u1, 0.82), (u0, 0.82))):
            loop[uv_layer].uv = uv

        # Terminated pyramid cap facet
        f_cap = bm.faces.new((sh_verts[s], sh_verts[ns], v_apex))
        for loop, uv in zip(f_cap.loops, ((u0, 0.82), (u1, 0.82), ((u0 + u1) * 0.5, 1.0))):
            loop[uv_layer].uv = uv

        # Bottom close
        f_bot = bm.faces.new((bot_verts[ns], bot_verts[s], v_bot_c))
        for loop in f_bot.loops:
            loop[uv_layer].uv = (0.5, 0.28)


def add_mineral_collar(bm, uv_layer, scale_vec: Vector, seed: Vector):
    """Add dark jagged host-rock socket base (UV.v in [0.02..0.18])."""
    bm_tmp = bmesh.new()
    bmesh.ops.create_icosphere(bm_tmp, subdivisions=2, radius=1.0)
    vert_map = {}
    for v in bm_tmp.verts:
        p = Vector((v.co.x * scale_vec.x, v.co.y * scale_vec.y, v.co.z * scale_vec.z))
        n_v = noise.multi_fractal(p * 1.1 + seed, 0.9, 2.0, 3) - 0.5
        p += v.co.normalized() * (n_v * 0.30 * scale_vec.x)
        if p.z < -0.25 * scale_vec.z:
            p.z = -0.25 * scale_vec.z
        vert_map[v] = bm.verts.new(p)
    for f_old in bm_tmp.faces:
        vs = [vert_map[v] for v in f_old.verts]
        f = bm.faces.new(vs)
        for loop, v in zip(f.loops, vs):
            loop[uv_layer].uv = ((v.co.x * 0.5 + 0.5) % 1.0, 0.10)
    bm_tmp.free()


def build_crystal_set():
    specs = [
        (
            "crystal_small_shard.glb", "CrystalSmallShard", Vector((0.36, 0.34, 0.22)), Vector((1.1, 2.2, 3.3)),
            [
                (Vector((0.0, 0.0, 0.02)), Euler((0.08, -0.06, 0.2)), 0.19, 0.95, 6, 0.70, 1.2),
                (Vector((0.17, 0.09, 0.00)), Euler((0.34, 0.28, 1.1)), 0.11, 0.52, 5, 0.72, 2.5),
                (Vector((-0.14, -0.10, 0.00)), Euler((-0.38, 0.22, 2.4)), 0.09, 0.42, 6, 0.75, 3.7),
            ]
        ),
        (
            "crystal_cluster_medium.glb", "CrystalClusterMedium", Vector((0.88, 0.80, 0.42)), Vector((5.1, 7.2, 1.3)),
            [
                (Vector((0.0, 0.0, 0.05)), Euler((0.06, -0.08, 0.4)), 0.34, 2.05, 6, 0.72, 0.8),
                (Vector((0.38, 0.16, 0.02)), Euler((0.28, 0.36, 0.9)), 0.25, 1.50, 6, 0.70, 1.9),
                (Vector((-0.36, 0.22, 0.02)), Euler((0.22, -0.40, 2.1)), 0.23, 1.35, 7, 0.74, 3.1),
                (Vector((0.12, -0.38, 0.00)), Euler((-0.44, 0.16, 4.0)), 0.21, 1.18, 6, 0.72, 4.3),
                (Vector((-0.24, -0.32, 0.00)), Euler((-0.36, -0.30, 5.1)), 0.18, 0.95, 5, 0.76, 5.5),
                (Vector((0.52, -0.18, -0.02)), Euler((-0.20, 0.52, 1.4)), 0.15, 0.82, 6, 0.70, 6.2),
                (Vector((-0.48, -0.08, -0.02)), Euler((0.12, -0.54, 3.6)), 0.14, 0.74, 6, 0.75, 7.4),
            ]
        ),
        (
            "crystal_outcrop_large.glb", "CrystalOutcropLarge", Vector((1.55, 1.42, 0.72)), Vector((11.4, 3.8, 9.2)),
            [
                (Vector((0.0, 0.0, 0.08)), Euler((0.10, -0.12, 0.3)), 0.56, 3.85, 6, 0.70, 0.5),
                (Vector((0.62, 0.24, 0.05)), Euler((0.22, 0.38, 1.1)), 0.42, 2.95, 6, 0.72, 1.4),
                (Vector((-0.58, 0.30, 0.05)), Euler((0.26, -0.34, 2.2)), 0.40, 2.70, 7, 0.74, 2.3),
                (Vector((0.18, -0.64, 0.02)), Euler((-0.42, 0.14, 3.8)), 0.36, 2.35, 6, 0.70, 3.5),
                (Vector((-0.42, -0.52, 0.02)), Euler((-0.34, -0.38, 4.9)), 0.34, 2.10, 6, 0.75, 4.6),
                (Vector((0.92, -0.18, 0.0)), Euler((-0.18, 0.55, 0.8)), 0.28, 1.72, 6, 0.70, 5.8),
                (Vector((-0.88, -0.05, 0.0)), Euler((0.10, -0.58, 2.7)), 0.27, 1.60, 5, 0.74, 6.9),
                (Vector((0.35, 0.74, 0.0)), Euler((0.48, 0.22, 1.7)), 0.25, 1.48, 6, 0.72, 7.8),
                (Vector((-0.18, 0.78, 0.0)), Euler((0.52, -0.18, 3.1)), 0.22, 1.25, 6, 0.76, 8.7),
            ]
        ),
        (
            "crystal_landmark_spire.glb", "CrystalLandmarkSpire", Vector((2.25, 2.05, 1.05)), Vector((24.7, 9.1, 14.5)),
            [
                (Vector((0.0, 0.0, 0.12)), Euler((0.08, -0.06, 0.5)), 0.82, 6.60, 6, 0.68, 1.0),
                (Vector((0.88, 0.38, 0.08)), Euler((0.20, 0.32, 1.2)), 0.60, 5.10, 6, 0.70, 2.1),
                (Vector((-0.84, 0.44, 0.08)), Euler((0.24, -0.30, 2.4)), 0.58, 4.75, 7, 0.72, 3.2),
                (Vector((0.22, -0.95, 0.04)), Euler((-0.36, 0.15, 4.1)), 0.52, 4.10, 6, 0.70, 4.3),
                (Vector((-0.62, -0.78, 0.04)), Euler((-0.30, -0.34, 5.2)), 0.48, 3.70, 6, 0.74, 5.4),
                (Vector((1.36, -0.22, 0.0)), Euler((-0.16, 0.52, 0.9)), 0.40, 2.90, 6, 0.70, 6.5),
                (Vector((-1.32, -0.10, 0.0)), Euler((0.12, -0.54, 2.9)), 0.38, 2.75, 6, 0.72, 7.6),
                (Vector((0.48, 1.15, 0.0)), Euler((0.46, 0.24, 1.8)), 0.36, 2.45, 5, 0.74, 8.7),
                (Vector((-0.36, 1.18, 0.0)), Euler((0.50, -0.18, 3.3)), 0.34, 2.30, 6, 0.72, 9.8),
                (Vector((1.05, 0.92, -0.02)), Euler((0.42, 0.44, 0.6)), 0.28, 1.80, 6, 0.75, 10.9),
                (Vector((-1.08, -0.88, -0.02)), Euler((-0.44, -0.46, 4.7)), 0.28, 1.75, 6, 0.75, 11.4),
            ]
        ),
    ]

    for fname, name, collar_scl, seed, shards in specs:
        clear_scene()
        bm = bmesh.new()
        uv = bm.loops.layers.uv.new("UVMap")
        add_mineral_collar(bm, uv, collar_scl, seed)
        for pos, tilt, rad, h, sides, taper, s_val in shards:
            add_crystal_prism(bm, uv, pos, tilt, rad, h, sides, taper, 0.14, s_val)
        bmesh.ops.triangulate(bm, faces=bm.faces)
        mesh = bpy.data.meshes.new(name)
        bm.to_mesh(mesh)
        bm.free()
        obj = bpy.data.objects.new(name, mesh)
        bpy.context.collection.objects.link(obj)
        # Flat shading preserves sharp angular crystal prism facets!
        export_glb([obj], os.path.join(MODEL_CRYSTAL_DIR, fname), name, smooth_faces=False,
                   base_color=(0.18, 0.85, 0.98, 1.0), roughness=0.14)


def main():
    generate_textures()
    print("Building Phase D alien flora GLB assets...")
    build_flora_grass_tuft()
    build_flora_ground_fern()
    build_flora_shrub_broad()
    build_flora_shrub_spined()
    build_flora_tree_canopy()
    build_flora_landmark_blossom()
    print("Building Phase D energy crystal GLB assets...")
    build_crystal_set()
    print("Done generating all Phase D assets.")


if __name__ == "__main__":
    main()
