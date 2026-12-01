"""Procedural CC0 PBR texture and sculpted GLB generator for GestureVerse 3D.

Run headless via Blender 5.3+:
  blender.exe -b --python tools/generate_valley_assets.py

Produces:
  assets/textures/terrain/{sand,soil,cliff}_{albedo,normal,roughness}.png
  assets/textures/rocks/boulder_{albedo,normal,roughness}.png
  assets/models/environment/{boulder_angular,boulder_rounded,boulder_tall,
    rock_cluster,mesa_butte,cliff_wall_mass,cliff_overhang,
    landmark_arch,landmark_spire}.glb
"""

import math
import os
import bmesh
import bpy
import mathutils
from mathutils import Vector, Matrix, noise
import numpy as np


ROOT_DIR = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
TEX_TERRAIN_DIR = os.path.join(ROOT_DIR, "assets", "textures", "terrain")
TEX_ROCKS_DIR = os.path.join(ROOT_DIR, "assets", "textures", "rocks")
MODEL_ENV_DIR = os.path.join(ROOT_DIR, "assets", "models", "environment")

os.makedirs(TEX_TERRAIN_DIR, exist_ok=True)
os.makedirs(TEX_ROCKS_DIR, exist_ok=True)
os.makedirs(MODEL_ENV_DIR, exist_ok=True)


# ---------------------------------------------------------------------------
# Seamless 2D Periodic Noise Utilities (NumPy FFT-free periodic value/FBM)
# ---------------------------------------------------------------------------

def _periodic_value_noise(size: int, period: int, rng: np.random.Generator) -> np.ndarray:
    """Bilinear-cubic tileable 2D value noise grid of shape (size, size)."""
    grid = rng.random((period, period), dtype=np.float32)
    coords = (np.arange(size, dtype=np.float32) / size) * period
    x0 = np.floor(coords).astype(np.int32) % period
    x1 = (x0 + 1) % period
    tx = coords - np.floor(coords)
    tx = tx * tx * (3.0 - 2.0 * tx)

    # Separable cubic-smoothstep interpolation in Y then X
    c00 = grid[np.ix_(x0, x0)]
    c10 = grid[np.ix_(x0, x1)]
    c01 = grid[np.ix_(x1, x0)]
    c11 = grid[np.ix_(x1, x1)]

    wy = tx[:, None]
    wx = tx[None, :]
    top = c00 * (1.0 - wx) + c10 * wx
    bot = c01 * (1.0 - wx) + c11 * wx
    return top * (1.0 - wy) + bot * wy


def periodic_fbm(size: int, base_period: int, octaves: int, lacunarity: int = 2,
                 gain: float = 0.5, seed: int = 42) -> np.ndarray:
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
        amp *= gain
        p *= lacunarity
    return acc / max(norm, 1e-6)


def periodic_ridge_fbm(size: int, base_period: int, octaves: int,
                       seed: int = 101) -> np.ndarray:
    rng = np.random.default_rng(seed)
    acc = np.zeros((size, size), dtype=np.float32)
    amp = 1.0
    norm = 0.0
    p = base_period
    for _ in range(octaves):
        if p >= size:
            break
        n = _periodic_value_noise(size, p, rng)
        r = 1.0 - np.abs(n * 2.0 - 1.0)
        acc += (r * r) * amp
        norm += amp
        amp *= 0.52
        p *= 2
    return acc / max(norm, 1e-6)


def warp_periodic(arr: np.ndarray, disp_y: np.ndarray, disp_x: np.ndarray,
                  strength: float) -> np.ndarray:
    """Periodic pixel-shift domain warp with bilinear sampling."""
    h, w = arr.shape
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
    sy = np.mod(yy + disp_y * strength, h)
    sx = np.mod(xx + disp_x * strength, w)

    y0 = np.floor(sy).astype(np.int32) % h
    x0 = np.floor(sx).astype(np.int32) % w
    y1 = (y0 + 1) % h
    x1 = (x0 + 1) % w
    fy = sy - np.floor(sy)
    fx = sx - np.floor(sx)

    v00 = arr[y0, x0]
    v10 = arr[y0, x1]
    v01 = arr[y1, x0]
    v11 = arr[y1, x1]
    return (v00 * (1 - fx) + v10 * fx) * (1 - fy) + (v01 * (1 - fx) + v11 * fx) * fy


def height_to_normal(height: np.ndarray, strength: float = 3.2) -> np.ndarray:
    """Convert seamless scalar height [0..1] to seamless RGB uint8 tangent normal map."""
    xm = np.roll(height, 1, axis=1)
    xp = np.roll(height, -1, axis=1)
    ym = np.roll(height, 1, axis=0)
    yp = np.roll(height, -1, axis=0)

    dx = (xp - xm) * 0.5 * strength
    dy = (yp - ym) * 0.5 * strength

    nx = -dx
    ny = -dy
    nz = np.ones_like(height)
    inv_len = 1.0 / np.sqrt(nx * nx + ny * ny + nz * nz + 1e-8)
    nx *= inv_len
    ny *= inv_len
    nz *= inv_len

    rgb = np.stack([nx * 0.5 + 0.5, ny * 0.5 + 0.5, nz * 0.5 + 0.5], axis=-1)
    return np.clip(rgb * 255.0, 0, 255).astype(np.uint8)


def save_png_rgb_or_gray(filepath: str, data: np.ndarray):
    """Save 2D float/uint8 gray or (H, W, 3) uint8 RGB image cleanly via Blender."""
    h, w = data.shape[0], data.shape[1]
    if data.ndim == 2:
        if data.dtype == np.uint8:
            g = data.astype(np.float32) / 255.0
        else:
            g = np.clip(data, 0.0, 1.0).astype(np.float32)
        rgba = np.stack([g, g, g, np.ones_like(g)], axis=-1)
    else:
        if data.dtype == np.uint8:
            rgb = data.astype(np.float32) / 255.0
        else:
            rgb = np.clip(data, 0.0, 1.0).astype(np.float32)
        rgba = np.concatenate([rgb, np.ones((h, w, 1), dtype=np.float32)], axis=-1)

    # Blender Image pixels are bottom-to-top
    rgba_flip = np.flipud(rgba).ravel()

    img = bpy.data.images.new(name=os.path.basename(filepath), width=w, height=h, alpha=False)
    img.colorspace_settings.name = 'Non-Color' if ('normal' in filepath or 'rough' in filepath) else 'sRGB'
    img.pixels.foreach_set(rgba_flip)
    img.filepath_raw = filepath
    img.file_format = 'PNG'
    img.save()
    bpy.data.images.remove(img)


# ---------------------------------------------------------------------------
# PBR Texture Generation (1024x1024, Zero Voronoi Honeycomb!)
# ---------------------------------------------------------------------------

def generate_all_pbr_textures():
    N = 1024
    print("Generating 1024x1024 seamless PBR texture sets...")

    # Shared coordinate grids [0, 1)
    yy, xx = np.mgrid[0:N, 0:N].astype(np.float32) / N

    # 1. SANDSTONE CLIFF (Stratified Sedimentary Rock - matches Reference 1 & 2)
    warp_y = periodic_fbm(N, 4, 4, seed=11) - 0.5
    warp_x = periodic_fbm(N, 6, 4, seed=17) - 0.5
    detail = periodic_fbm(N, 16, 5, seed=23)
    fine_grain = periodic_fbm(N, 128, 3, seed=29)
    cracks = periodic_ridge_fbm(N, 8, 4, seed=31)
    cracks_w = warp_periodic(cracks, warp_y, warp_x, 22.0)

    # Sedimentary strata coordinate (primarily horizontal bands, organic warp)
    strata_coord = (yy * 14.0 + warp_y * 2.2 + warp_x * 0.65) * (2.0 * np.pi)
    band_low = 0.5 + 0.5 * np.sin(strata_coord * 0.5 + detail * 1.4)
    band_mid = 0.5 + 0.5 * np.sin(strata_coord * 1.5 + 1.1 + detail * 2.2)
    band_fine = 0.5 + 0.5 * np.sin(strata_coord * 4.0 - 0.6 + fine_grain * 1.6)
    ledge_step = np.tanh((band_mid - 0.5) * 3.0) * 0.5 + 0.5

    # Natural weathered fracture lines (only occasional subtle fissures, NO cell grid)
    fissure = np.clip((cracks_w - 0.66) / 0.34, 0.0, 1.0) ** 1.7
    erosion_pits = np.clip(0.55 - detail, 0.0, 0.55) / 0.55

    cliff_h = (
        0.42 * ledge_step
        + 0.24 * band_low
        + 0.14 * band_fine
        + 0.16 * detail
        + 0.08 * fine_grain
        - 0.26 * fissure
        - 0.10 * (erosion_pits ** 2)
    )
    cliff_h = (cliff_h - cliff_h.min()) / max(cliff_h.max() - cliff_h.min(), 1e-6)

    # Color ramp: warm Utah sandstone ochre -> terracotta -> pale buff veins -> crevice iron shadow
    base_terracotta = np.array([0.56, 0.31, 0.20], dtype=np.float32)
    warm_ochre = np.array([0.74, 0.48, 0.31], dtype=np.float32)
    pale_sandstone = np.array([0.82, 0.61, 0.44], dtype=np.float32)
    deep_iron = np.array([0.33, 0.17, 0.12], dtype=np.float32)

    t1 = np.clip(band_low * 0.65 + ledge_step * 0.35, 0.0, 1.0)[..., None]
    t2 = np.clip((band_fine - 0.58) / 0.42, 0.0, 1.0)[..., None]
    cliff_rgb = base_terracotta * (1.0 - t1) + warm_ochre * t1
    cliff_rgb = cliff_rgb * (1.0 - t2 * 0.55) + pale_sandstone * (t2 * 0.55)
    cliff_rgb *= (0.88 + 0.24 * fine_grain[..., None])
    crevice_mask = np.clip(fissure * 0.72 + erosion_pits * 0.28, 0.0, 0.85)[..., None]
    cliff_rgb = cliff_rgb * (1.0 - crevice_mask * 0.62) + deep_iron * (crevice_mask * 0.62)

    cliff_rough = np.clip(0.84 - 0.16 * ledge_step + 0.12 * fissure + 0.08 * (1.0 - fine_grain), 0.52, 0.96)
    save_png_rgb_or_gray(os.path.join(TEX_TERRAIN_DIR, "cliff_albedo.png"), cliff_rgb)
    save_png_rgb_or_gray(os.path.join(TEX_TERRAIN_DIR, "cliff_normal.png"), height_to_normal(cliff_h, strength=8.5))
    save_png_rgb_or_gray(os.path.join(TEX_TERRAIN_DIR, "cliff_roughness.png"), cliff_rough)

    # 2. DESERT BOULDER (Weathered Mineral Rock w/ Subtle Strata + Varnish + Pitting)
    bw_y = periodic_fbm(N, 5, 4, seed=41) - 0.5
    bw_x = periodic_fbm(N, 5, 4, seed=43) - 0.5
    b_macro = warp_periodic(periodic_fbm(N, 6, 5, seed=47), bw_y, bw_x, 20.0)
    b_med = warp_periodic(periodic_fbm(N, 20, 4, seed=53), bw_x, bw_y, 14.0)
    b_grain = periodic_fbm(N, 128, 3, seed=59)
    b_ridge = warp_periodic(periodic_ridge_fbm(N, 8, 4, seed=61), bw_y, bw_x, 26.0)

    b_strata = 0.5 + 0.5 * np.sin((yy * 8.0 + bw_y * 2.8 + b_macro * 1.1) * 2.0 * np.pi)
    b_crack = np.clip((b_ridge - 0.68) / 0.32, 0.0, 1.0) ** 1.65
    b_pits = np.clip(0.45 - b_med, 0.0, 0.45) / 0.45

    boulder_h = (
        0.34 * b_macro
        + 0.24 * b_med
        + 0.24 * b_strata
        + 0.14 * b_grain
        - 0.26 * b_crack
        - 0.16 * (b_pits ** 1.5)
    )
    boulder_h = (boulder_h - boulder_h.min()) / max(boulder_h.max() - boulder_h.min(), 1e-6)

    b_dark = np.array([0.34, 0.19, 0.13], dtype=np.float32)
    b_mid = np.array([0.62, 0.38, 0.25], dtype=np.float32)
    b_light = np.array([0.80, 0.58, 0.40], dtype=np.float32)

    bt = np.clip(b_macro * 0.55 + b_strata * 0.45, 0.0, 1.0)[..., None]
    boulder_rgb = b_mid * (1.0 - bt * 0.72) + b_light * (bt * 0.72)
    boulder_rgb *= (0.84 + 0.32 * b_grain[..., None])
    b_dark_mask = np.clip(b_crack * 0.78 + b_pits * 0.38, 0.0, 0.88)[..., None]
    boulder_rgb = boulder_rgb * (1.0 - b_dark_mask * 0.65) + b_dark * (b_dark_mask * 0.65)

    boulder_rough = np.clip(0.76 - 0.16 * b_macro + 0.14 * b_pits + 0.10 * b_crack, 0.46, 0.96)
    save_png_rgb_or_gray(os.path.join(TEX_ROCKS_DIR, "boulder_albedo.png"), boulder_rgb)
    save_png_rgb_or_gray(os.path.join(TEX_ROCKS_DIR, "boulder_normal.png"), height_to_normal(boulder_h, strength=8.5))
    save_png_rgb_or_gray(os.path.join(TEX_ROCKS_DIR, "boulder_roughness.png"), boulder_rough)

    # 3. DESERT FLOOR SILT / WIND-PACKED SAND (Natural mottled desert dirt, scattered pebbles, zero cartoon stripes)
    sw_y = periodic_fbm(N, 5, 4, seed=71) - 0.5
    sw_x = periodic_fbm(N, 5, 4, seed=73) - 0.5
    s_macro = warp_periodic(periodic_fbm(N, 4, 5, seed=79), sw_y, sw_x, 28.0)
    s_med = warp_periodic(periodic_fbm(N, 16, 4, seed=81), sw_x, sw_y, 16.0)
    s_grain = periodic_fbm(N, 128, 3, seed=83)
    s_spark = periodic_fbm(N, 256, 2, seed=89)

    # Discontinuous subtle wind drift + small scattered grit pebbles (integer periods for 100% seamless tiling)
    phase = (yy * 10.0 + xx * 2.0 + sw_y * 4.0 + s_macro * 3.0) * (2.0 * np.pi)
    ripple_raw = 0.5 + 0.5 * np.sin(phase)
    ripple_mask = np.clip((s_macro - 0.36) / 0.34, 0.0, 1.0)
    micro_pebble = np.clip(periodic_fbm(N, 64, 2, seed=87) - 0.68, 0.0, 0.32) / 0.32

    sand_h = 0.38 * s_macro + 0.24 * s_med + 0.14 * ripple_raw * ripple_mask + 0.14 * micro_pebble + 0.10 * s_grain
    sand_h = (sand_h - sand_h.min()) / max(sand_h.max() - sand_h.min(), 1e-6)

    sand_dark_grit = np.array([0.44, 0.31, 0.24], dtype=np.float32)
    sand_mid = np.array([0.62, 0.46, 0.36], dtype=np.float32)
    sand_pale_dust = np.array([0.76, 0.60, 0.47], dtype=np.float32)
    st = np.clip(s_macro * 0.65 + s_med * 0.35, 0.0, 1.0)[..., None]
    sand_rgb = sand_dark_grit * (1.0 - st) + sand_mid * st
    crest_t = np.clip(ripple_raw * ripple_mask * 0.45 + (s_macro - 0.55), 0.0, 1.0)[..., None]
    sand_rgb = sand_rgb * (1.0 - crest_t * 0.55) + sand_pale_dust * (crest_t * 0.55)
    sand_rgb = sand_rgb * (1.0 - micro_pebble[..., None] * 0.35) + sand_dark_grit * (micro_pebble[..., None] * 0.35)
    sand_rgb *= (0.90 + 0.20 * s_grain[..., None])

    sand_rough = np.clip(0.88 - 0.12 * s_spark - 0.08 * micro_pebble + 0.06 * (1.0 - s_macro), 0.62, 0.97)
    save_png_rgb_or_gray(os.path.join(TEX_TERRAIN_DIR, "sand_albedo.png"), sand_rgb)
    save_png_rgb_or_gray(os.path.join(TEX_TERRAIN_DIR, "sand_normal.png"), height_to_normal(sand_h, strength=6.8))
    save_png_rgb_or_gray(os.path.join(TEX_TERRAIN_DIR, "sand_roughness.png"), sand_rough)

    # 4. EXPOSED BEDROCK & GRAVELLY SCREE SOIL (Darker weathered slate-sandstone cobbles & dry cracks)
    gw_y = periodic_fbm(N, 6, 4, seed=91) - 0.5
    gw_x = periodic_fbm(N, 6, 4, seed=93) - 0.5
    g_macro = warp_periodic(periodic_fbm(N, 6, 5, seed=97), gw_y, gw_x, 24.0)
    g_pebble1 = warp_periodic(np.clip(periodic_fbm(N, 24, 3, seed=103) - 0.50, 0.0, 0.50) / 0.50, gw_y, gw_x, 14.0)
    g_pebble2 = warp_periodic(np.clip(periodic_fbm(N, 48, 2, seed=107) - 0.54, 0.0, 0.46) / 0.46, gw_x, gw_y, 10.0)
    g_cracks = warp_periodic(periodic_ridge_fbm(N, 10, 4, seed=111), gw_y, gw_x, 22.0)
    fissure_s = np.clip((g_cracks - 0.68) / 0.32, 0.0, 1.0) ** 1.6
    g_grit = periodic_fbm(N, 128, 3, seed=109)

    pebbles = np.maximum(g_pebble1 ** 0.78, g_pebble2 ** 0.85)
    soil_h = 0.34 * g_macro + 0.44 * pebbles + 0.16 * g_grit - 0.24 * fissure_s
    soil_h = (soil_h - soil_h.min()) / max(soil_h.max() - soil_h.min(), 1e-6)

    soil_base = np.array([0.36, 0.27, 0.25], dtype=np.float32)
    soil_dust = np.array([0.56, 0.43, 0.36], dtype=np.float32)
    soil_stone = np.array([0.28, 0.22, 0.23], dtype=np.float32)

    dt = g_macro[..., None]
    soil_rgb = soil_base * (1.0 - dt) + soil_dust * dt
    pm = (pebbles * 0.72)[..., None]
    soil_rgb = soil_rgb * (1.0 - pm) + soil_stone * pm
    soil_rgb *= (1.0 - fissure_s[..., None] * 0.42)
    soil_rgb *= (0.88 + 0.24 * g_grit[..., None])

    soil_rough = np.clip(0.86 - 0.20 * pebbles + 0.10 * fissure_s, 0.56, 0.97)
    save_png_rgb_or_gray(os.path.join(TEX_TERRAIN_DIR, "soil_albedo.png"), soil_rgb)
    save_png_rgb_or_gray(os.path.join(TEX_TERRAIN_DIR, "soil_normal.png"), height_to_normal(soil_h, strength=8.2))
    save_png_rgb_or_gray(os.path.join(TEX_TERRAIN_DIR, "soil_roughness.png"), soil_rough)

    print("  Saved all 12 PBR PNG maps.")


# ---------------------------------------------------------------------------
# Blender Sculpted Geological GLB Builders
# ---------------------------------------------------------------------------

def clear_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def finalize_and_export_glb(obj, out_path: str, smooth_angle_deg: float = 42.0, keep_uvs: bool = False):
    bpy.context.view_layer.objects.active = obj
    obj.select_set(True)

    # Smart box/triplanar-compatible UVs + clean normals
    bpy.ops.object.mode_set(mode='EDIT')
    bpy.ops.mesh.select_all(action='SELECT')
    bpy.ops.mesh.normals_make_consistent(inside=False)
    if not keep_uvs:
        bpy.ops.uv.smart_project(angle_limit=math.radians(66.0), island_margin=0.01)
    bpy.ops.object.mode_set(mode='OBJECT')

    # Smooth shading for polygons (glTF exporter writes clean vertex normals)
    mesh = obj.data
    for poly in mesh.polygons:
        poly.use_smooth = True

    # Attach clean neutral PBR material (Game applies shader + triplanar PBR maps)
    mat = bpy.data.materials.new(name="SandstoneRock")
    mat.use_nodes = True
    bsdf = mat.node_tree.nodes.get("Principled BSDF")
    if bsdf:
        bsdf.inputs["Base Color"].default_value = (0.62, 0.40, 0.28, 1.0)
        bsdf.inputs["Roughness"].default_value = 0.85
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
    print(f"  Exported {os.path.basename(out_path)} | verts={len(mesh.vertices)} tris={sum(len(p.vertices)-2 for p in mesh.polygons)}")


def make_ico_rock(name: str, subdivisions: int, scale_vec: Vector, seed_offset: Vector,
                  strata_amp: float = 0.14, ridge_amp: float = 0.22, flatten_bottom_z: float = -0.55,
                  shear_planes: list = None):
    """Create a sculpted rock mesh from a subdivided icosphere with 3D strata & fracture."""
    bm = bmesh.new()
    bmesh.ops.create_icosphere(bm, subdivisions=subdivisions, radius=1.0)

    for v in bm.verts:
        p = Vector((v.co.x * scale_vec.x, v.co.y * scale_vec.y, v.co.z * scale_vec.z))
        # Taper slightly inward near top for stable geological silhouette
        if p.z > 0.0:
            t = min(p.z / max(scale_vec.z, 0.1), 1.0)
            p.x *= (1.0 - 0.18 * (t ** 1.6))
            p.y *= (1.0 - 0.18 * (t ** 1.6))

        n_macro = noise.multi_fractal(p * 0.55 + seed_offset, 0.9, 2.0, 3) - 0.5
        n_ridge = 1.0 - abs(noise.noise(p * 1.15 + seed_offset * 1.7))
        # Horizontal sedimentary strata ribs (along Blender Z)
        strata = math.sin(p.z * 3.8 + n_macro * 2.2) * strata_amp

        dir_n = v.co.normalized()
        disp = n_macro * (ridge_amp * 1.5) + (n_ridge - 0.5) * ridge_amp + strata
        p += dir_n * disp

        # Optional angular rock fracture cleavage planes
        if shear_planes:
            for plane_n, plane_d, softness in shear_planes:
                dist = p.dot(plane_n) - plane_d
                if dist > 0.0:
                    p -= plane_n * (dist * softness)

        # Grounded skirt: push bottom vertices flat/flared below flatten_bottom_z
        if p.z < flatten_bottom_z:
            flare = 1.0 + 0.15 * min(abs(p.z - flatten_bottom_z), 0.6)
            p.x *= flare
            p.y *= flare
            p.z = flatten_bottom_z - (flatten_bottom_z - p.z) * 0.25

        v.co = p

    bmesh.ops.triangulate(bm, faces=bm.faces)
    mesh = bpy.data.meshes.new(name)
    bm.to_mesh(mesh)
    bm.free()
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.collection.objects.link(obj)
    return obj


def build_boulder_angular():
    clear_scene()
    planes = [
        (Vector((0.76, 0.36, 0.54)).normalized(), 0.64, 0.92),
        (Vector((-0.68, 0.50, 0.54)).normalized(), 0.66, 0.90),
        (Vector((0.22, -0.78, 0.58)).normalized(), 0.62, 0.90),
        (Vector((-0.45, -0.58, 0.68)).normalized(), 0.70, 0.85),
        (Vector((0.08, 0.04, 1.0)).normalized(), 0.66, 0.78),
    ]
    obj = make_ico_rock("BoulderAngular", 5, Vector((1.34, 1.10, 0.96)),
                        Vector((3.1, 7.4, 1.9)), strata_amp=0.05, ridge_amp=0.28,
                        flatten_bottom_z=-0.45, shear_planes=planes)
    finalize_and_export_glb(obj, os.path.join(MODEL_ENV_DIR, "boulder_angular.glb"))


def build_boulder_rounded():
    clear_scene()
    obj = make_ico_rock("BoulderRounded", 5, Vector((1.42, 1.18, 0.96)),
                        Vector((14.2, 2.7, 9.5)), strata_amp=0.10, ridge_amp=0.18,
                        flatten_bottom_z=-0.42)
    # Subtle wind undercut around lower waist + flat weathered shoulder
    for v in obj.data.vertices:
        if -0.20 < v.co.z < 0.22:
            undercut = 0.91 + 0.09 * abs(v.co.z) / 0.22
            v.co.x *= undercut
            v.co.y *= undercut
        if v.co.z > 0.72:
            v.co.z = 0.72 + (v.co.z - 0.72) * 0.45
    finalize_and_export_glb(obj, os.path.join(MODEL_ENV_DIR, "boulder_rounded.glb"))


def build_boulder_tall():
    clear_scene()
    # Asymmetric weathered desert sandstone pinnacle / monolith boulder (non-symmetrical!)
    bm = bmesh.new()
    bmesh.ops.create_icosphere(bm, subdivisions=5, radius=1.0)
    seed = Vector((22.4, 11.8, 5.3))
    shear_planes = [
        (Vector((0.68, 0.35, 0.64)).normalized(), 1.25, 0.72),
        (Vector((-0.55, -0.45, 0.70)).normalized(), 1.38, 0.70),
        (Vector((0.15, -0.10, 1.0)).normalized(), 2.85, 0.78),
    ]
    for v in bm.verts:
        u = v.co.normalized()
        z_norm = (u.z + 1.0) * 0.5  # 0..1
        z = -0.65 + z_norm * 4.15
        # Broad base tapering organically into a slanted stepped crag (no symmetric mushroom bulb)
        taper = 1.25 * math.exp(-z_norm * 3.8) + 0.88 * (1.0 - 0.48 * (z_norm ** 1.15))
        lean_x = 0.28 * z_norm
        lean_y = -0.18 * (z_norm ** 1.3)

        ang = math.atan2(u.y, u.x)
        flute = 0.14 * math.sin(ang * 4.0 + z * 0.5) + 0.08 * math.cos(ang * 7.0 - 0.8)
        p = Vector((lean_x + u.x * 1.32 * taper, lean_y + u.y * 1.08 * taper, z))
        n_m = noise.multi_fractal(p * 0.55 + seed, 0.9, 2.0, 3) - 0.5
        # Tilted sedimentary shelves (dipping naturally rather than flat horizontal rings)
        strata = 0.08 * math.sin((z + p.x * 0.25) * 4.5 + n_m * 2.0)
        horiz_scale = 1.0 + flute + strata * 0.70 + n_m * 0.34
        p.x = lean_x + (p.x - lean_x) * horiz_scale
        p.y = lean_y + (p.y - lean_y) * horiz_scale
        p.z += n_m * 0.26

        for pn, pd, soft in shear_planes:
            d = p.dot(pn) - pd
            if d > 0.0:
                p -= pn * (d * soft)

        if p.z < -0.65:
            p.z = -0.65
        v.co = p

    bmesh.ops.triangulate(bm, faces=bm.faces)
    mesh = bpy.data.meshes.new("BoulderTall")
    bm.to_mesh(mesh)
    bm.free()
    obj = bpy.data.objects.new("BoulderTall", mesh)
    bpy.context.collection.objects.link(obj)
    finalize_and_export_glb(obj, os.path.join(MODEL_ENV_DIR, "boulder_tall.glb"))


def build_rock_cluster():
    clear_scene()
    # Multi-rock outcrop: 1 dominant tilted stratified boulder + 3 companion rocks + talus base
    configs = [
        (Vector((0.0, 0.0, 0.15)), Vector((0.08, -0.14, 0.3)), Vector((1.55, 1.25, 1.35)), Vector((4.1, 8.2, 2.5))),
        (Vector((1.45, 0.55, -0.10)), Vector((0.15, 0.22, 1.2)), Vector((1.05, 0.88, 0.78)), Vector((9.5, 3.1, 7.4))),
        (Vector((-1.35, -0.45, -0.15)), Vector((-0.12, 0.10, -0.8)), Vector((1.12, 0.95, 0.82)), Vector((17.3, 6.4, 1.8))),
        (Vector((0.25, -1.30, -0.25)), Vector((0.05, -0.18, 2.1)), Vector((0.88, 0.76, 0.62)), Vector((25.0, 12.1, 4.2))),
    ]
    objs = []
    planes = [
        (Vector((0.7, 0.4, 0.58)).normalized(), 0.95, 0.65),
        (Vector((-0.6, -0.5, 0.62)).normalized(), 0.90, 0.65),
    ]
    for i, (pos, rot, scl, seed) in enumerate(configs):
        o = make_ico_rock(f"ClusterPart_{i}", 4, scl, seed, strata_amp=0.09,
                          ridge_amp=0.18, flatten_bottom_z=-0.50,
                          shear_planes=planes if i == 0 else None)
        o.location = pos
        o.rotation_euler = rot
        objs.append(o)

    bpy.context.view_layer.update()
    bpy.ops.object.select_all(action='DESELECT')
    for o in objs:
        o.select_set(True)
    bpy.context.view_layer.objects.active = objs[0]
    bpy.ops.object.join()
    joined = bpy.context.active_object
    joined.name = "RockCluster"
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    finalize_and_export_glb(joined, os.path.join(MODEL_ENV_DIR, "rock_cluster.glb"))


def build_layered_column_or_mesa(name: str, out_file: str, base_rx: float, base_ry: float,
                                 height: float, profile_fn, strata_freq: float,
                                 flute_count: int, seed: Vector,
                                 rings: int = 44, segs: int = 48):
    """Build a sculpted stratified sandstone cliff/mesa/buttress cylinder with solid cap & base."""
    bm = bmesh.new()
    ring_verts = []

    for ri in range(rings):
        t = ri / (rings - 1)  # 0 at bottom (-0.85), 1 at crown
        z = -0.85 + t * (height + 0.85)
        r_scale, cx_off, cy_off = profile_fn(t)
        row = []
        for si in range(segs):
            ang = (si / segs) * 2.0 * math.pi
            ca, sa = math.cos(ang), math.sin(ang)
            flute = 0.11 * math.sin(ang * flute_count + t * 2.2) + 0.06 * math.cos(ang * (flute_count * 2 + 1))
            p = Vector((cx_off + ca * base_rx * r_scale,
                        cy_off + sa * base_ry * r_scale,
                        z))
            n_val = noise.multi_fractal(p * 0.36 + seed, 0.9, 2.0, 3) - 0.5
            strata = 0.095 * math.sin(z * strata_freq + n_val * 2.0) + 0.045 * math.sin(z * strata_freq * 2.4)
            # Reduce strata rib on flat bottom anchor
            strata *= min(t * 4.0, 1.0)
            radial_mul = 1.0 + flute + strata + n_val * 0.24
            p.x = cx_off + (p.x - cx_off) * radial_mul
            p.y = cy_off + (p.y - cy_off) * radial_mul
            p.z += n_val * 0.14 * min(t * 3.0, 1.0)
            row.append(bm.verts.new(p))
        ring_verts.append(row)

    for ri in range(rings - 1):
        for si in range(segs):
            ns = (si + 1) % segs
            v00 = ring_verts[ri][si]
            v10 = ring_verts[ri][ns]
            v01 = ring_verts[ri + 1][si]
            v11 = ring_verts[ri + 1][ns]
            bm.faces.new((v00, v10, v11, v01))

    # Top cap with slight sculpted dome/crag
    top_center = Vector((0.0, 0.0, 0.0))
    for v in ring_verts[-1]:
        top_center += v.co
    top_center /= len(ring_verts[-1])
    top_center.z += 0.22 * (noise.noise(top_center * 0.5 + seed))
    vc_top = bm.verts.new(top_center)
    for si in range(segs):
        ns = (si + 1) % segs
        bm.faces.new((ring_verts[-1][si], ring_verts[-1][ns], vc_top))

    # Bottom cap
    vc_bot = bm.verts.new(Vector((0.0, 0.0, -0.85)))
    for si in range(segs):
        ns = (si + 1) % segs
        bm.faces.new((ring_verts[0][ns], ring_verts[0][si], vc_bot))

    bmesh.ops.triangulate(bm, faces=bm.faces)
    mesh = bpy.data.meshes.new(name)
    bm.to_mesh(mesh)
    bm.free()
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.collection.objects.link(obj)
    finalize_and_export_glb(obj, out_file)


def build_mesa_butte():
    clear_scene()
    # Flat-topped stepped sandstone mesa island (wide talus base, undercut middle, caprock crown)
    def profile(t):
        talus = 1.32 * math.exp(-t * 4.5)
        mid_body = 0.86 - 0.14 * math.exp(-((t - 0.45) ** 2) / 0.03)
        caprock = 0.14 * math.exp(-((t - 0.80) ** 2) / 0.015)
        crown = 1.0 - 0.26 * max((t - 0.90) / 0.10, 0.0)
        return (talus * 0.45 + mid_body + caprock) * crown, 0.18 * math.sin(t * 2.5), -0.10 * math.cos(t * 3.0)

    build_layered_column_or_mesa(
        "MesaButte", os.path.join(MODEL_ENV_DIR, "mesa_butte.glb"),
        base_rx=3.2, base_ry=2.7, height=4.4, profile_fn=profile,
        strata_freq=3.8, flute_count=6, seed=Vector((31.2, 14.5, 8.7)),
        rings=44, segs=52
    )


def build_cliff_wall_mass():
    clear_scene()
    # Towering canyon buttress with stepped benches and strong vertical ribs
    def profile(t):
        r = 1.25 * (1.0 - 0.42 * (t ** 1.15)) + 0.10 * math.sin(t * 14.0)
        return r, 0.25 * math.sin(t * 2.0), -0.15 * t

    build_layered_column_or_mesa(
        "CliffWallMass", os.path.join(MODEL_ENV_DIR, "cliff_wall_mass.glb"),
        base_rx=2.5, base_ry=2.2, height=7.6, profile_fn=profile,
        strata_freq=3.2, flute_count=7, seed=Vector((44.7, 19.3, 3.1)),
        rings=48, segs=48
    )


def build_cliff_overhang():
    clear_scene()
    # Anchored sandstone overhang buttress: heavy rear spine extending to z=-1.2 AND forward caprock shelf!
    def profile(t):
        # Broad base, deeply notched waist around t=0.45, jutting caprock around t=0.72..0.90
        r = 1.15 - 0.25 * math.exp(-((t - 0.42) ** 2) / 0.03) + 0.22 * math.exp(-((t - 0.78) ** 2) / 0.025)
        r *= (1.0 - 0.22 * max((t - 0.90) / 0.10, 0.0))
        # Forward cantilever lean along +Y in Blender while base stays at Y<=0
        cy = 0.95 * max(t - 0.38, 0.0)
        return r, 0.0, cy

    build_layered_column_or_mesa(
        "CliffOverhang", os.path.join(MODEL_ENV_DIR, "cliff_overhang.glb"),
        base_rx=2.2, base_ry=2.3, height=5.8, profile_fn=profile,
        strata_freq=3.6, flute_count=5, seed=Vector((58.1, 6.9, 12.4)),
        rings=44, segs=44
    )


def build_landmark_arch():
    clear_scene()
    # Sculpted Natural Sandstone Arch (inspired by Reference 2 'Natural arches'):
    # Thick asymmetric sandstone bridge spanning X from -6.2 to +6.2, arch crown at Z=7.6,
    # massive sculpted flanking hoodoo shoulder on +X side, broad grounded piers at Z=-1.4!
    bm = bmesh.new()
    segs_along = 72   # parameter u in [0..1] from left pier base over top to right pier base
    segs_tube = 36    # cross-section around arch spine
    seed = Vector((71.3, 27.8, 13.5))

    rings = []
    for i in range(segs_along):
        u = i / (segs_along - 1)
        ang = math.pi * (1.0 - u)  # pi (left base) -> pi/2 (crown) -> 0 (right base)

        # Asymmetric arch spine curve
        cx = -6.2 * math.cos(ang) + 0.45 * math.sin(2.0 * ang)
        cz = -1.35 + 8.95 * (math.sin(ang) ** 0.78)
        cy = 0.35 * math.sin(ang * 2.0)

        # Radius thick at flared bases, thinner weathered bridge near u=0.45, beefy sculpted right shoulder
        base_flare = 1.65 * math.exp(-u * 6.5) + 1.85 * math.exp(-(1.0 - u) * 5.8)
        bridge_thick = 0.92 + 0.22 * math.cos((u - 0.52) * math.pi)
        right_lobe = 0.55 * math.exp(-((u - 0.76) ** 2) / 0.012)
        rx = 1.15 * bridge_thick + base_flare * 0.72 + right_lobe
        ry = 1.38 * bridge_thick + base_flare * 0.85 + right_lobe * 1.1

        # Tangent along curve for Frenet frame
        eps = 0.005
        u2 = min(1.0, u + eps)
        a2 = math.pi * (1.0 - u2)
        p1 = Vector((cx, cy, cz))
        p2 = Vector((-6.2 * math.cos(a2) + 0.45 * math.sin(2.0 * a2),
                     0.35 * math.sin(a2 * 2.0),
                     -1.35 + 8.95 * (math.sin(a2) ** 0.78)))
        if u > 0.99:
            u0 = u - eps
            a0 = math.pi * (1.0 - u0)
            p0 = Vector((-6.2 * math.cos(a0) + 0.45 * math.sin(2.0 * a0),
                         0.35 * math.sin(a0 * 2.0),
                         -1.35 + 8.95 * (math.sin(a0) ** 0.78)))
            tang = (p1 - p0).normalized()
        else:
            tang = (p2 - p1).normalized()

        fwd = Vector((0.0, 1.0, 0.0))
        binorm = tang.cross(fwd).normalized()
        norm = binorm.cross(tang).normalized()

        row = []
        for j in range(segs_tube):
            phi = (j / segs_tube) * 2.0 * math.pi
            local_off = binorm * (math.cos(phi) * rx) + norm * (math.sin(phi) * ry)
            p = p1 + local_off
            n_val = noise.multi_fractal(p * 0.34 + seed, 0.9, 2.0, 3) - 0.5
            strata = 0.22 * math.sin(p.z * 2.8 + n_val * 2.2) + 0.10 * math.sin(p.z * 6.5)
            disp_dir = local_off.normalized()
            p += disp_dir * (n_val * 0.72 + strata * 0.65)
            # Keep bottom anchors flat below -1.35
            if i == 0 or i == segs_along - 1:
                p.z = min(p.z, -1.25)
            row.append(bm.verts.new(p))
        rings.append(row)

    for i in range(segs_along - 1):
        for j in range(segs_tube):
            nj = (j + 1) % segs_tube
            bm.faces.new((rings[i][j], rings[i + 1][j], rings[i + 1][nj], rings[i][nj]))

    # Cap ends at bottom of piers
    for end_row, flip in ((rings[0], True), (rings[-1], False)):
        center = sum((v.co for v in end_row), Vector()) / len(end_row)
        vc = bm.verts.new(center)
        for j in range(segs_tube):
            nj = (j + 1) % segs_tube
            if flip:
                bm.faces.new((end_row[nj], end_row[j], vc))
            else:
                bm.faces.new((end_row[j], end_row[nj], vc))

    bmesh.ops.triangulate(bm, faces=bm.faces)
    mesh = bpy.data.meshes.new("LandmarkArch")
    bm.to_mesh(mesh)
    bm.free()
    obj = bpy.data.objects.new("LandmarkArch", mesh)
    bpy.context.collection.objects.link(obj)
    finalize_and_export_glb(obj, os.path.join(MODEL_ENV_DIR, "landmark_arch.glb"))


def build_landmark_spire():
    clear_scene()
    # Compound Towering Alien Spire Cluster (inspired by Reference 2 'Rock formations'):
    # Hero central needle + flanking tiered hoodoo pillar + stepped talus base + leaning sandstone buttress!
    objs = []

    def make_spire_part(name, rx, ry, h, offset, rot, seed, flutes=6):
        bm = bmesh.new()
        rings_n = 42
        segs_n = 36
        ring_v = []
        for ri in range(rings_n):
            t = ri / (rings_n - 1)
            z = -1.0 + t * (h + 1.0)
            # Monument-Valley-style sharp stepped sandstone needle: broad talus skirt, crisp vertical ribs, tapered crag
            step_ledges = 0.07 * math.sin(t * 16.0) + 0.04 * math.cos(t * 28.0)
            r = 1.40 * math.exp(-t * 4.5) + 0.68 * (1.0 - 0.76 * (t ** 0.78)) + step_ledges * (1.0 - t * 0.4)
            row = []
            for si in range(segs_n):
                ang = (si / segs_n) * 2.0 * math.pi
                flute = 0.20 * math.sin(ang * flutes + t * 0.9) + 0.10 * math.cos(ang * (flutes * 2 + 1) - 0.4)
                p = Vector((math.cos(ang) * rx * r, math.sin(ang) * ry * r, z))
                n_v = noise.multi_fractal(p * 0.45 + seed, 0.9, 2.0, 3) - 0.5
                strata = 0.09 * math.sin(z * 3.6 + n_v * 1.9)
                mul = 1.0 + flute + strata * 0.40 + n_v * 0.28
                p.x *= mul
                p.y *= mul
                row.append(bm.verts.new(p))
            ring_v.append(row)

        for ri in range(rings_n - 1):
            for si in range(segs_n):
                ns = (si + 1) % segs_n
                bm.faces.new((ring_v[ri][si], ring_v[ri][ns], ring_v[ri + 1][ns], ring_v[ri + 1][si]))

        # Angled craggy spire summit instead of rounded thumb cap
        top_c = sum((v.co for v in ring_v[-1]), Vector()) / len(ring_v[-1])
        top_c.z += 0.45
        top_c.x += 0.14 * rx
        vt = bm.verts.new(top_c)
        for si in range(segs_n):
            ns = (si + 1) % segs_n
            bm.faces.new((ring_v[-1][si], ring_v[-1][ns], vt))

        vb = bm.verts.new(Vector((0.0, 0.0, -1.0)))
        for si in range(segs_n):
            ns = (si + 1) % segs_n
            bm.faces.new((ring_v[0][ns], ring_v[0][si], vb))

        bmesh.ops.triangulate(bm, faces=bm.faces)
        m = bpy.data.meshes.new(name)
        bm.to_mesh(m)
        bm.free()
        o = bpy.data.objects.new(name, m)
        o.location = offset
        o.rotation_euler = rot
        bpy.context.collection.objects.link(o)
        return o

    # Main central towering spire (13.5m high local)
    objs.append(make_spire_part("SpireMain", 2.0, 1.85, 13.5, Vector((0.0, 0.0, 0.0)), Vector((0.0, 0.0, 0.0)), Vector((88.1, 4.2, 9.7)), 6))
    # Secondary flanking hoodoo tower
    objs.append(make_spire_part("SpireLeft", 1.55, 1.45, 9.2, Vector((-2.1, 0.7, -0.2)), Vector((0.03, -0.04, 0.7)), Vector((94.3, 18.6, 2.1)), 5))
    # Tertiary stepped shoulder pillar
    objs.append(make_spire_part("SpireRight", 1.65, 1.50, 6.8, Vector((2.0, -0.8, -0.2)), Vector((-0.03, 0.05, 1.5)), Vector((103.5, 7.9, 14.4)), 5))
    # Leaning eroded talus slab buttress (echoes leaning pillars in Reference 2)
    objs.append(make_spire_part("SpireSlab", 0.95, 0.85, 5.4, Vector((-1.1, -1.6, -0.5)), Vector((0.28, 0.34, 0.4)), Vector((111.8, 22.1, 5.9)), 4))

    bpy.ops.object.select_all(action='DESELECT')
    for o in objs:
        o.select_set(True)
    bpy.context.view_layer.objects.active = objs[0]
    bpy.ops.object.join()
    joined = bpy.context.active_object
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    finalize_and_export_glb(joined, os.path.join(MODEL_ENV_DIR, "landmark_spire.glb"))


def build_stone_debris():
    clear_scene()
    # Natural scatter patch of 9 low cobbles, flat bedrock slabs, and angular scree stones (~4.0m x 3.4m)
    rng = np.random.default_rng(404)
    objs = []
    planes = [(Vector((0.3, 0.2, 0.93)).normalized(), 0.32, 0.78)]
    for i in range(9):
        ang = (i / 9.0) * 2.0 * math.pi + rng.uniform(-0.25, 0.25)
        rad = rng.uniform(0.35, 1.85)
        sx = rng.uniform(0.32, 0.68)
        sy = rng.uniform(0.28, 0.58)
        sz = rng.uniform(0.14, 0.34)
        o = make_ico_rock(f"Debris_{i}", 3, Vector((sx, sy, sz)),
                          Vector((i * 5.3 + 2.1, rng.uniform(1, 20), 4.2)),
                          strata_amp=0.03, ridge_amp=0.14, flatten_bottom_z=-0.16,
                          shear_planes=planes if (i % 2 == 0) else None)
        o.location = Vector((math.cos(ang) * rad, math.sin(ang) * rad, -0.04))
        o.rotation_euler = Vector((rng.uniform(-0.18, 0.18), rng.uniform(-0.18, 0.18), rng.uniform(0, 6.28)))
        objs.append(o)

    bpy.context.view_layer.update()
    bpy.ops.object.select_all(action='DESELECT')
    for o in objs:
        o.select_set(True)
    bpy.context.view_layer.objects.active = objs[0]
    bpy.ops.object.join()
    joined = bpy.context.active_object
    joined.name = "StoneDebris"
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    finalize_and_export_glb(joined, os.path.join(MODEL_ENV_DIR, "stone_debris.glb"))


def build_abandoned_beacon():
    clear_scene()
    # Derelict half-buried Xenora-7 survey pylon / expedition relay (environmental storytelling landmark)
    bm = bmesh.new()
    uv = bm.loops.layers.uv.new("UVMap")

    # Tapered octagonal battered metal/ceramic pylon column tilted subtly (78 degrees)
    def add_oct_ring(z, r_x, r_y, tilt_x=0.0):
        ring = []
        for s in range(8):
            a = (s / 8.0) * 2.0 * math.pi + math.pi / 8.0
            ring.append(bm.verts.new(Vector((tilt_x + math.cos(a) * r_x, math.sin(a) * r_y, z))))
        return ring

    specs = [
        (-0.45, 0.68, 0.68, 0.00, 0.10),  # UV.v <= 0.6 -> weathered dark chassis/stone
        ( 0.00, 0.56, 0.56, 0.06, 0.25),
        ( 1.25, 0.42, 0.42, 0.22, 0.55),
        ( 1.75, 0.36, 0.36, 0.28, 0.65),
        ( 1.88, 0.39, 0.39, 0.30, 0.88),  # UV.v > 0.80 -> dormant cyan energy relay band
        ( 2.20, 0.39, 0.39, 0.35, 0.95),
        ( 2.34, 0.30, 0.30, 0.37, 0.60),  # Top battered cap + broken antenna ribs
        ( 2.85, 0.14, 0.14, 0.44, 0.40),
    ]
    rings = [(add_oct_ring(z, rx, ry, tx), v_c) for z, rx, ry, tx, v_c in specs]
    for i in range(len(rings) - 1):
        r0, v0 = rings[i]
        r1, v1 = rings[i + 1]
        for s in range(8):
            ns = (s + 1) % 8
            f = bm.faces.new((r0[s], r0[ns], r1[ns], r1[s]))
            for loop, uv_p in zip(f.loops, ((s/8, v0), ((s+1)/8, v0), ((s+1)/8, v1), (s/8, v1))):
                loop[uv].uv = uv_p

    # Top cap + 3 broken stabilizing armor fins around base
    top_r, top_v = rings[-1]
    vc = bm.verts.new(Vector((0.46, 0.0, 2.94)))
    for s in range(8):
        ns = (s + 1) % 8
        f = bm.faces.new((top_r[s], top_r[ns], vc))
        for loop in f.loops:
            loop[uv].uv = (0.5, 0.4)

    for k in range(3):
        ang = k * (2.0 * math.pi / 3.0) + 0.4
        rot = Matrix.Rotation(ang, 4, 'Z')
        fin_verts = [
            Vector((0.35, -0.07, -0.35)), Vector((0.88, -0.05, -0.35)),
            Vector((0.88,  0.05, -0.35)), Vector((0.35,  0.07, -0.35)),
            Vector((0.28, -0.05,  1.15)), Vector((0.55, -0.04,  0.92)),
            Vector((0.55,  0.04,  0.92)), Vector((0.28,  0.05,  1.15)),
        ]
        bvs = [bm.verts.new(rot @ p) for p in fin_verts]
        for quad in ((0,1,5,4), (1,2,6,5), (2,3,7,6), (3,0,4,7), (4,5,6,7)):
            f = bm.faces.new([bvs[q] for q in quad])
            for loop in f.loops:
                loop[uv].uv = (0.25, 0.25)

    bmesh.ops.triangulate(bm, faces=bm.faces)
    mesh = bpy.data.meshes.new("AbandonedBeacon")
    bm.to_mesh(mesh)
    bm.free()
    obj = bpy.data.objects.new("AbandonedBeacon", mesh)
    bpy.context.collection.objects.link(obj)
    finalize_and_export_glb(obj, os.path.join(MODEL_ENV_DIR, "abandoned_beacon.glb"), keep_uvs=True)


def main():
    generate_all_pbr_textures()
    print("Building sculpted GLB geological assets...")
    build_boulder_angular()
    build_boulder_rounded()
    build_boulder_tall()
    build_rock_cluster()
    build_mesa_butte()
    build_cliff_wall_mass()
    build_cliff_overhang()
    build_landmark_arch()
    build_landmark_spire()
    build_stone_debris()
    build_abandoned_beacon()
    print("Done generating all valley textures and GLB models.")


if __name__ == "__main__":
    main()
