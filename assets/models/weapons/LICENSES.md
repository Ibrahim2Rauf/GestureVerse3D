# Primary Weapon Model & Asset Provenance

## Primary Energy Rifle (`energy_rifle.glb`)
- **Asset Author & License:** Original GestureVerse 3D asset sculpted and textured procedurally in Blender 5.3 via [`tools/generate_energy_rifle.py`](../../../tools/generate_energy_rifle.py) (**Project-Original / MIT**).
- **Format & Budget:** Binary glTF 2.0 (`.glb`, `~3.35 MB` with packed `1024x1024` PBR Albedo, Tangent Normal, Roughness, and Emissive atlases), `2,870` vertices / `5,472` triangles.
- **Design & Shader Integration:**
  - Authored in dark graphite titanium (`0.115`) and brushed titanium silver (`0.50`) armor plates with knurled grip/foregrip polymer (`0.042`) and luminous cyan plasma core/conduit vents (`0.05, 0.86, 1.00`), matching Commander Apex's `vanguard_Mesh` armor and `scene.fs` `metallicArmor` + `isCyanGlow` shader paths.
  - Rig attachment origin `(0, 0, 0)` placed cleanly inside the pistol grip palm wrap for zero-drift `mixamorig:RightHand` bone socket mounting, with forward ribbed underbarrel foregrip at `(0, +0.022, +0.32)` aligned for two-hand `mixamorig:LeftHand` support.

## Weapon-Ready Animation Source Clips
- Upper-body weapon-ready poses layered cleanly onto Commander Apex's approved Phase E2 grounded lower-body clips via [`tools/prepare_commander_apex.py`](../../../tools/prepare_commander_apex.py):
  - `Rifle_Idle_5.fbx` (*Two Hand Rifle Idle*) for `Idle`, `Fall`, `Land`.
  - `Walk_With_Rifle_3.fbx` (*Walking With Rifle At Waist Level*) for `Walk`.
  - `Rifle_Run.fbx` (*Running With Rifle Down*) for `Run`, `Jump`.
- **License:** **Adobe Mixamo Royalty-Free Terms** (archived under `Linzhan/Mixamo-Animations-Characters`).

## External Candidates Inspected & Rejected
- `OpenGameArt /content/sci-fi-rifle` (CC0): stylized yellow-green camo aesthetic, mismatched scope proportions, external 4K `.7z` archives.
- `OpenGameArt /content/akira-laser-rifle-st-001` (CC0): untextured cylindrical tube (`18.5k` tris) with yellow stripe decals.
- `OpenGameArt /content/low-poly-sci-fi-rifle` (CC0): flat-shaded low-poly orange stylized guns.
- `OpenGameArt /content/a-104-cold-fusion-assault-rifle` (CC-BY 3.0): khaki bulky box silhouette lacking cyan energy core integration.
- `Sketchfab` CC-BY sci-fi rifles: gated behind account authentication for archive downloads.
