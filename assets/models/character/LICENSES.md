# Commander Apex Character Model & Animation Licenses

## Commander Apex (`commander_apex.glb`)
- **Base Character Model & Rig:** `Vanguard_By_T._Choonyung` (`vanguard_Mesh`, `vanguard_visor`, `11,376` triangles, `1024x1024` normal + diffuse armor textures, `65`-bone Mixamo skeleton) from **Adobe Mixamo** (also distributed in the Three.js official example assets as `Soldier.glb`).
- **Source Locomotion Motion-Capture Clips:** `Breathing_Idle.fbx`, `Walking_16.fbx` (*Brutal Walk*), `Sprint.fbx`, `Jump.fbx`, `Falling_Idle.fbx`, `Fall_A_Land_To_Standing_Idle_01.fbx`, `Running_Slide.fbx`, `Rifle_Idle_5.fbx`, `Walk_With_Rifle_3.fbx`, `Rifle_Run.fbx` from **Adobe Mixamo** (archived under `Linzhan/Mixamo-Animations-Characters`).
- **License:** **Adobe Mixamo Royalty-Free Terms** (`https://www.mixamo.com/#/faq`) — free for personal, educational, and commercial video game use when integrated into a game project (standalone raw asset pack redistribution prohibited).
- **Customization & Pipeline (`tools/prepare_commander_apex.py`):**
  - Normalized skeletal transform scale to `1.0` unit meters for Raylib CPU/GPU skinning.
  - Restyled the `1024x1024` weathered armor diffuse texture into dark gunmetal titanium, metallic silver edge highlights, deep graphite tactical undersuit, muted tactical belt trim, glowing cyan helmet visor (`Vanguard_VisorMat`), circular cyan chest reactor core, and rear spinal power conduits (`vanguard_emissive`).
  - Sampled and exported 6 clean locomotion clips (`Idle`, `Walk`, `Run`, `Jump`, `Fall`, `Land`).

## Rejected / Alternative Candidates Evaluated
- `Quaternius Spacesuit.glb` (CC0 1.0): rejected after visual review (low-poly faceted appearance, spread arms).
- `Mixamo Alien_Soldier.glb` (`46,108` polys, `4K` maps): bio-muscle stealth suit without heavy tactical plates/pauldrons/boots.
- `OpenGameArt Sci-fi Soldiers.zip` (CC0): smooth plastic-looking armor proportions.
- `Sketchfab Sci-Fi Soldier / Futuristic Combat Trooper` (`de876bfdce1c47a4aa67670faee7208e`, CC-BY by `evgenytvidov`, `30,757` tris): un-animated and gated behind Sketchfab account download auth.
