# Level editor

Levels are authored in the **drk editor** (Prefabs panel), saved as JSON, and
loaded by a game through `LevelSerializer::load` — try one with
`drksample path\to\level.json` (without an argument, `drksample` runs the
built-in test arena).

## Workflow

1. Run `drk.exe`, open the **Prefabs** window.
2. Adjust the size fields next to a button if needed, then click it: the
   prefab appears 8m in front of the camera, already selected — move/rotate it
   with the gizmo (Left-Alt toggles fly-cam mode).
3. Place at least one **Player spawn** and a few **Enemy spawners**.
4. **Save level...** → a `.json` file. **Load level...** replaces the current
   level; **Clear level** removes every placed prefab.
5. `drksample mylevel.json` shows the level in a game executable. What the
   markers (player spawn, enemy spawners, pickups) *do* is up to the game:
   the loader only reports their positions (`LoadedLevel`).

## Prefab catalogue

| Prefab | Kind | Notes |
|---|---|---|
| **Floor** | solid box | Slab; also serves as ceiling or platform. |
| **Ramp** | preset | *Not a distinct type*: a Floor pre-tilted 25°. Any rotation works — slopes ≤ 50° are walkable (`CharacterVirtual::mMaxSlopeAngle`), steeper slides. The rotation is saved with the transform. |
| **Wall** | solid box | Vertical slab. Centipedes climb them. |
| **Pillar** | solid box | Column; also registered as an avoidance disc for enemy steering. |
| **Stairs** | composite | Solid steps (~0.25 high each) generated from the bounding size, climbing toward local -Z. The player walks them thanks to the character's step-up; simple ground enemies treat them as an obstacle. |
| **Arch** | composite | Two legs + lintel, walkable through. |
| **Corridor** | composite | Two side walls + ceiling slab, open ends. Sits directly on the level's ground (no floor slab of its own, no step at the entrance). |
| **Player spawn** | marker | Green cube in the editor, invisible in game. Player start + respawn point. One expected (last one wins). |
| **Enemy spawner** | marker | Red cube in the editor, invisible in game. Waves round-robin over all spawners. |
| **Health pickup** | pickup | Cyan bobbing sphere, heals 35 on touch, respawns after 20s. |
| **Point light** | light | Small yellow sphere in the editor carrying a **real point light** — lighting previews live. Select it and edit the colors through the `Light` component in the entity inspector (HDR values, ~256 is the nominal intensity). The diffuse color is saved as `"color"` in the JSON. In game the sphere is invisible; a level with at least one light replaces the three built-in fallback lights entirely. |

### Composites are rebuilt, not stored

The JSON stores one entry per prefab: `type`, `position`, `rotation` (quat),
`size`. Composite children (steps, arch legs...) are regenerated from the size
at load — resizing a Stairs changes its step count automatically. Composites
are moved/rotated as one unit through the scene graph (grab the parent with
the gizmo).

### Scaling caveat (editor)

Scaling with the gizmo updates visuals immediately and is captured into `size`
at save time, but the **static colliders in the editor keep their creation
size** until the level is reloaded (colliders are rebuilt from `size` on every
load, so the game is always correct).

## Format

```json
{
	"version": 1,
	"entities": [
		{ "type": "Floor", "position": [0,-0.5,0], "rotation": [0,0,0,1], "size": [40,1,40] },
		{ "type": "PlayerSpawn", "position": [0,1,12], "rotation": [0,0,0,1], "size": [0.5,0.5,0.5] }
	]
}
```

## Scenes (assets/<name>/ models alongside prefabs)

The **Prefabs** panel/`levels/*.json` format only understands placed prefabs
(Floor, Stairs, PointLight...) — it has no way to place an imported model
(e.g. `assets/arachnotron/`, exported via `drk --export-asset`). The
**Scenes** panel is a second, additive format for that: `scenes/<name>/` is a
directory (`<name>.json` manifest, same generic entity+component shape the
asset format itself uses), and a scene can hold both placed prefabs *and*
model references together.

1. Open the **Scenes** window alongside **Prefabs**. It lists every
   `assets/<name>/` directory that has an exported manifest; **Rescan
   assets/** picks up anything exported since the editor started.
2. Click a model's button to place it 8m in front of the camera (adjust the
   scale field first if needed — there's no "natural" scale recorded in the
   asset itself, e.g. the arachnotron needs ~0.004).
3. **Save scene...**/**Load scene...** pick a `scenes/<name>/` *directory*
   (not a file) — this saves/loads every placed prefab *and* every placed
   model together. **Clear scene** removes both.
4. The **Prefabs** panel's own Save/Load/Clear buttons are untouched and
   still only handle prefabs (`levels/*.json`) — use the Scenes panel instead
   whenever a level needs non-prefab content.

## Editor tools (panels)

The editor is organised into dockable panels (ImGui docking - drag tabs to
rearrange; the layout persists in `imgui.ini`).

### Tools

One exclusive viewport tool at a time:

- **Select** - click objects in the viewport to select them (universal gizmo).
- **Move / Rotate / Scale / Universal** - constrained transform gizmos.
- **Texture align** - drag on the selected object to slide its texture,
  **Alt+drag** to rotate it, **scroll** to zoom the tiling. Fly-cam's Alt
  toggle is suspended while this tool is active. On first touch the object's
  material is cloned into an object-local copy, so aligning one wall never
  shifts a shared library material.
- **Place decal** - click any surface to stamp the decal armed in the Decals
  panel.

Snapping (checkbox + per-operation steps) applies to all gizmo tools.

### Assets

A **gallery of model previews** (clay renders, `preview.png` in each asset
directory - generated by the import scripts) with a search box; click a tile
for details (entity/mesh/clip counts, texture strip). Hosts
**Import model...**: pick any Assimp-readable source
(`.fbx/.glb/.gltf/.obj/...`) and it is converted once into the native
`assets/<name>/` directory format (same conversion as `drk --export-asset`),
generating a non-destructive LOD chain along the way (see below). After
import only the native asset is used - place it from the **Scenes** panel.

Imports are **non-destructive**: the source file is never modified, the
native asset keeps the original vertex data untouched, and LOD levels are
just additional index sets appended behind the original one (LOD0 *is* the
original mesh, verbatim). Re-exporting the source regenerates everything.
LOD selection is automatic at draw time by screen coverage; shadows always
use full resolution.

### Material

Shows the selected object's mesh parts and the material of the chosen part:

- Texture slots (albedo/normal/metalness/roughness/occlusion/height) with a
  thumbnail picker over every texture found under `assets/`. A height map
  enables parallax occlusion mapping (adjustable depth); occlusion darkens
  crevices - the two things that make scanned PBR sets read as relief.
- The **library is a gallery of lit-sphere previews** (search box, collection
  headers) - click a sphere to apply that material to the selected part. The
  full ambientCG and Poly Haven texture catalogs are imported (CC0, see
  `assets/ATTRIBUTION.md`).
- Color factors, transparency, UV transform (offset / tiling / rotation /
  wrap: repeat, no-repeat, mirror - CSS-background-like) and the procedural
  checker patterns.
- **Make unique** clones a shared material into an object-local, unsaved one;
  unsaved materials are serialized into the scene directory on save, so
  one-off materials never have to pollute the library.
- **Library**: `assets/materials/<Collection>/<Name>/` in the same generic
  entity+component manifest format as native assets (a `<Name>.json` +
  `textures/*.png`). Click applies to the selected part; **Save to library**
  writes the current material (textures included) as a new library entry.
  The initial library ships 8 CC0 sets from [ambientCG](https://ambientcg.com)
  (see `assets/ATTRIBUTION.md`), tagged by collection subdirectory.

Per-object materials work on shared meshes: the draw carries a per-instance
material reference (a `MaterialReference` on the NodeMesh instance overrides
the mesh's own), so two placed Boxes can use different materials while
sharing one GPU mesh.

### Skybox

Lists `assets/skyboxes/`: equirectangular `.hdr` HDRIs (resampled to a
float16 cubemap - ambientCG/PolyHaven downloads work as-is) and legacy
`*cross*.png` sheets. Click to apply.

### Decals

Lists `assets/decals/` (subdirectory = collection tag) as thumbnails. Click
one to arm the **Place decal** tool, set the stamp size, then click surfaces
in the viewport. Decals are textured, normal-aligned quads rendered through
the regular mesh pipeline (alpha-blended, depth-sorted), offset 4 mm off the
surface. They serialize into scenes and are movable with the gizmo like any
other object.

### Primitives

**Box**, **Plane** and **Sphere** are registered prefab kinds (Prefabs
panel, at the end): neutral-toned building blocks meant to receive a real
material from the Material panel - e.g. place a Box, stretch it into a wall,
apply `Bricks/RedBricks`, then align the texture with the Texture align tool.
They save/load like every other prefab.

### Scenes and materials/decals

Scene saves (`scenes/<name>/`) now also record, per placement, its
per-object material overrides (the material and its textures are embedded in
the scene manifest/directory - "too specific" materials live with the scene)
and every placed decal (by texture path + transform).

## Known limitations

- Enemy navigation is steering-based (terrain-following raycasts, wall
  sliding, anti-stuck detours) — there is no pathfinding, so enemies can
  still take dumb routes in maze-like levels.
- Enemy avoidance discs only come from **Pillar** prefabs.
- Centipedes refuse to crawl on downward-facing surfaces (ramp undersides).
- Corridors have no floor slab of their own: place them on a Floor (or the
  ground) — which is also what makes their entrance flush.
- Point lights are **pooled in the editor**: Clear/Load parks them (invisible,
  zero intensity) and recycles them, because the engine never frees light GPU
  store slots. Each distinct light costs 6 shadow-atlas tiles permanently for
  the session; keep levels to a handful of lights (the sun is free).
