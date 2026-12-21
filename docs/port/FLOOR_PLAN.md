# Native floor-plan generator

`port/platform/floor_plan.c` ports the original HTML generator's foundation,
234 named configurations, Finisher/Finisher2, flood, region connection, and Aftermath.
`port/platform/floor_configs.inc` is generated once from
`tools/ancient_rooms_floor_plan.html` with
`node tools/export_floor_config.js`; JavaScript is **not** required when playing.

Include `port/floor_plan.h` and call `floor_plan_generate` with a
`FloorPlanOptions` value. `floor_plan_village_ruins_options(seed)` supplies the
64 by 32 Xerus preset: 150R, density 50, Finisher and Aftermath, fill regions
smaller than 64 cells, then connect. A caller may select any name returned by
`floor_plan_configuration_name(index)`. Dimensions clamp to 16..512 and round
down to a multiple of four; a final plan with fewer than four open cells is
replaced by a centered 2 x 2 floor surrounded by walls. The caller owns the
returned `cells` and must call
`floor_plan_free` when done.

The Finisher configuration selector chooses the original Finisher (default) or
Finisher2, which adds `undiagonal` immediately after `indiagonal`. `undiagonal`
opens all four cells of each checkerboard 2 x 2 block. The native option is
`finisher_type` (0 or 1); `finisher` still independently enables the pass.
After all passes, the Terminus toggle (on by default, `terminus = 1`) removes
checkerboard corner contacts, including when Finisher is disabled. Turning it off
skips this cleanup. It opens interior walls until stable,
preserves boundary walls, and closes isolated floor corners at the map boundary.

The returned row-major cell is `cells[y * width + x]`: 1 is open floor; 0 is
solid wall. A room unit is 256 King's Field world units once converted to 3D.
`port/platform/generated_geometry.c` merges adjacent floor cells into larger
rectangles and consecutive exposed wall edges into long wall faces. Quads are in
world coordinates, with 256 units per cell; the same coordinates can supply
visual meshes and collision triangles. `generated_collision_build` divides
each render quad into two collision triangles using exactly the same corners;
floor normals face upward and wall normals face the open room. It does not yet
feed Holyland's world collision queries, map loader, or renderer, so there is
no playable generated map or working teleport.
The 4x4 exhaustive test checks all 65,536 possible floor plans: the merged
quads must cover every open cell exactly once and every exposed wall edge
exactly once, with no faces on shared open-to-open edges.
`generated_geometry_build_room` fixes the floor at Y=0 and raises walls to
Y=-1024 by default. The Map Generator lets each generated map choose a height
from 256 to 8192 world units; rendering and collision share that height.
In Holyland, Y is vertical and decreases upward; Z is a horizontal
map axis. The spawn stands above the floor at Y=-50. Nothing requires a
positive floor offset. Keep a generated map separate from neighbouring disc
maps to avoid overlapping their geometry at the same world coordinates.

The Developer window's Map Generator section selects any configuration,
generates and previews floor plans, assigns independent generated-map IDs,
and selects a deterministic open spawn cell. Its teleport control remains
disabled until map loading, rendering, disc textures, and collision consume
the generated geometry. Generated plans currently live in memory for this
session; restarting the program discards them.

`port_generated_environment_read` loads the selected disc map's original
0x80-byte header, all 32 fog blocks and all 32 light blocks into the generated
map entry. The Map Generator lets the user select that source (default map
000, Village Ruins). `port_generated_environment_copy_header` copies only fog
color and screen tint into a synthetic header, leaving the generated map's
counts, offsets and spawn intact. The environment is retained for the
generated map slot when runtime map registration is implemented; the 2D
preview does not consume it. Texture selection remains separate.

`port_generated_header_build` takes the merged geometry, selected open spawn
cell, donor environmental data and actual offsets supplied by a synthetic map
section writer. It sets record/model/object/spawn/item counts, start X/Y/Z,
source fog/tint and section offsets, and rejects missing or invalid required
offsets. It does not manufacture PS2 model packets, collision-mesh strips,
scripts or sound packets: those sections must be written before the header can
be installed in a live map slot. The current runtime has no such writer yet.

`floor_plan_wall_regions` lists connected wall areas in scan order, including
cell count, bounding box, and whether an area reaches the map edge. This lets
later placement choose enclosed wall areas for lava or decorations. To find
the area of a specific wall cell, call `floor_plan_wall_region_area`.

To check parity with the source HTML, build the development helper and run:

```
clang -std=c99 -O2 -Iport/include tools/floor_plan_dump.c port/platform/floor_plan.c -o floor_plan_dump
node tools/check_floor_plan.js ./floor_plan_dump 4 all
node tools/check_floor_plan.js ./floor_plan_dump 4 all symmetry
```

Each comparison tests the final 2D cells against the HTML itself, including
the same configuration data and processing order.
# Generated map section status

**Current runtime status (supersedes earlier implementation notes below):**
The generated image now includes a visibility flag block and its floor and
wall models draw with the selected donor's texture uploads. A Village Ruins
test teleport captured textured floors and walls with both the ordinary draw
path and `--native-draw map,sky`; both runs completed normally. The VIF block
length includes the entire generated strip, its donor GS setup no longer
references missing donor geometry, and its V4_32 command matches the 32-bit
vertex components (including alpha 255). The in-memory generated map still
aliases the donor disc map tag. The donor's fixed copy and draw scroll tables
are now copied as well: an isolated Village Ruins sky render after the teleport
fade shows its clouds, and sampled sky pixels change across 60 vblanks. The
previous 4096-unit walls hid the sky from its enclosed spawn point. The default
wall height is now 1024 units. Face texture UVs repeat every 256 world units;
their A+D packet sets the GS sampler to repeat in both directions. Other
donor maps and larger generated layouts need
separate visual and performance checks.
The Developer Map Generator teleport builds and installs an in-memory map
image through the normal map parser. The image includes records, generated
drawable models and collision, donor packet uploads, sky model when present,
fog and lighting, sound, and a map-entry script. A headless Village Ruins
64x32 test confirms entry onto a generated floor and movement stopping against
a generated wall. The map temporarily aliases its donor disc map tag; it does
not yet have a persistent separate ID for saved games. Disc teleport clears
the registered generated image. Floor and wall donor model indices 0 and 10
are provisional; rendering and audio have not yet been fully verified.

`generated_map_sections.c` serializes one unrelocated collision mesh for each
merged floor or wall face. Each mesh has four local points, one strip, and a
surface-specific floor or wall list. It also emits a six-group empty packet
table and a terminating empty script. For sound, use
`port_generated_sound_from_disc(donor_map, sound_section_offset, ...)`: it reads
the donor map sound descriptor and both embedded buffers from the user's disc,
then rewrites both pointers as offsets into the generated image. The generated
header already carries the donor's music bank index from byte `0x70`. The old
zero-size sound descriptor remains available for isolated serialization tests;
it has not been exercised through the sound driver and should not be installed
into an active map slot.

`generated_model.c` writes one `PosedModelFile` per merged face. Its VIF strip
uses positions relative to the face anchor, while the map record carries the
anchor and bounds. The donor's first GS setup UNPACK retains TEX0; subsequent
donor geometry commands are replaced with the generated strip and its render
instruction. The image copies the donor texture upload packet section. The
Village Ruins floor and wall selections (models 0 and 10) render in a runtime
capture; model indices for other donors require inspection.

The generated entry script has the game's automatic map-entry label `0x7FFF`
and terminates cleanly. `port_generated_spawn_script_section` optionally puts
a `PlaySoundAtPoint` command at the chosen walkable spawn cell. Pass a verified
donor sound ID, or `-1` if there is no known ambient cue. The stock map-entry
path already installs the map's first fog/light blocks and starts loading the
music indicated by header byte `0x70`; those come from the donor map and are
used on arrival at the generated spawn. This is a single entry event, not a
radius trigger or a replay of the donor's original story-dependent script.

The generated-map teleport stays disabled. A playable image still needs
record bounds and model indices, all fixed map tables, donor texture upload
packets, and an installer that
allocates the complete image and switches the map slot without asking KF4.DAT
for a generated map ID. Verify rendering, player floor/wall collision, sound
loading, return teleport, and transitions before enabling that entry point.

## Ceiling Design

Complete Ceiling now lives in Ceiling Design. Chamber and Corridor Ceilings each
have a Ceiling Type selector (Standard, Dome, Cave; Standard by default) and Ceiling Height (default 200,
0..8192 world units). Height is the maximum upward visual recess relative to the
zone's normal ceiling plane; flat ceilings stay at that reference plane. The
Dome type produces smooth noise-free recesses. Cave uses domain-warped Perlin
rock masses, ridges and smaller formations to vary the broad silhouette rather
than overlaying bumps on a dome. Both pin zone and wall rims to that plane,
and uses shared world-space samples and smooth normals across model records.
Collision geometry stays at the original zone heights. Complete Ceiling off
omits the higher zone's ceiling based on those original heights, regardless of
the cave recess settings. For a Dome or Cave style on that omitted higher zone,
only the visible upper wall edges curl back into wall space. The curve rises by
up to that zone's Ceiling Height; Dome is smooth and seed independent, while
Cave varies the crest with Perlin noise. The lower-zone ceiling remains in place.
There are no hidden ceiling caps over wall regions, no extra surface records,
and no added collision. Narrow walls limit the inward curl to avoid crossing the
opposite wall. Entrance headers curl away from the higher zone over the lower zone, with their
lower edge anchored to the lower ceiling and their upper corners shared with
adjoining wall curves. Portal regeneration retains both
zones' controls.
Cave ceilings use 128-unit mesh samples to shape formations within a floor cell.

## Door Placement

Prefab Spawn / Door Placement places native doors at straight Chamber/Corridor
interfaces framed by vertical beams. Place Doors is enabled by default. Small
Door maximum width defaults to 1 room unit, inclusive; wider openings use Big
Door. The defaults resolve object 055 for Small Door and object 026 for Big Door.
Both selectors expose searchable native door prefabs from the catalogue. Each
selector has Door Width in world units, from 200 to 1000: Small defaults to 200,
Big to 300. The existing beams extend equally inward to leave that clear gap.
If the requested width exceeds the existing opening, the original gap is kept;
beams never shrink or move outward. Only successfully placed doors extend posts,
and the added floor-space beam sections have solid collision.

The opening's full floor-plan width determines its category. Each selected door
is fitted from its closed animated model bounds to the final clear gap and the
lower ceiling height, accounting for enabled Sill/Transom heights. Placement
follows the beam orientation and depth. Closed, unlocked native interaction and
animations are retained; donor event links are cleared. Doorway cells on both
sides are reserved before ordinary prefab, trader, enemy and item placement.
Entrances, exits and the priority Story NPC remain protected. Duplicate prefabs
share model, collision and animation assets. Settings are retained for portal
regeneration. With beams disabled, zero beam depth, or equal zone heights (no
transition beam frames), doors are not placed.

## Generated NPC conversation presentation

Generated conversations enter the native NPC reaction state (4), which advances
to watching the player (5) and uses the character's normal head joint, yaw/pitch
limits and turn rates. Closing a conversation requests the native turn-back
state (6), guarded against a changed map, replaced pooled actor, or dying NPC.
The opening Talk/Shortcut press is consumed after opening each generated dialogue
line, so the same frame's Message_Update cannot skip the native letter reveal
and glyph alpha fades. Later action presses still fast-forward/dismiss normally.
Disc-map conversation paths are unchanged.

Generated dialogue rotates the view toward the speaker without moving the camera
from the player's current viewpoint. Camera movement is disabled for the duration
of the conversation, including any pre-existing move target, and the previous
camera control settings are restored on dismissal. No dialogue FOV zoom is added.

## Spline Cave Walls

Spline Cave Walls now rebuilds the actual wall-region boundary, rather than
applying a height-tapered surface displacement. Enclosed regions shrink inward;
border contours carve outward into their existing wall space. The controls remain
Minimum Pull 25%, Maximum Pull 50%, and Resolution 1 (1..12 facets per spline span).
The former 120-unit Cave Formation depth cap does not control the region outline.

The final contours replace the walls at floor level and through the wall height.
New floor and ceiling caps fill the carved footprint. Native wall and floor
collision geometry follows those surfaces, so carved space is walkable. The map
preview draws the same final floor polygons. The original cell grid remains the
seed/placement topology, not the final rendered wall outline.

Whole-facet containment, nonintersecting contours and minimum wall-neck separation
protect existing floor space and keep wall regions connected. Door/beam transition
anchors retain their original positions. Curve resolution samples each guide span
as in the reference, avoiding unnecessary cell-by-cell subdivisions and excess
model memory. Controls are retained across portal regeneration.

## Upstream integration

Ancient Rooms retains the Developer tools on Shift+F1 or backtick alongside
upstream's F1 player menu. Generator notices use the player menu's notice API.
Native game patches are merged as C sources, then regenerated against the pinned
decompilation; generated maps keep their separate loading and gameplay modifiers.
The fork has its own mod game-interface ID in `modding/game_interface.txt` because
its native declarations differ from upstream. Mods built for upstream may require
rebuilding against the fork's interface.
