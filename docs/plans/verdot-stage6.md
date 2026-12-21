# Verdot stage 6: creatures' own bodies, motions and skeletons

Stage 6 of the Verdot plan ("new motions and skeletons; enemies from nothing; research first"). This is the research and
the order of work that follows from it. Written 2026-12-20.

## What the disc has

A creature kind (`param/chr.prm`, 0x450 bytes) names its file, `chr/cNNNN.chr` (146 on the disc). The file:

| offset | |
| --- | --- |
| 0x04 | the model (`ModelFile`, read by `Model_SetUpSkinned`) |
| 0x08 | the motions (`MotionFile`, read by `ModelMotion_LoadFile`) |
| 0x0C | the textures (a chunk table, as a map model's) |
| 0x10 | a posed model the kind's pool block keeps (`EntityPool_BuildBlockModel`), 0: none |
| 0x14, 0x18 | the sound bank, handed to the IOP; not kept in the pool block |

What is copied into the pool block (0x80000 bytes, 0x100000 for a kind with `CONTROLLER_FLAG_TWO_BLOCKS`) ends with the
posed model, or with the textures when there is none. Five kinds are loaded at a time.

**The skeleton** is a tree of rigid parts, 1 to 49 on the disc. A part has blocks of vertices in its own space, in the
same block format as a weapon in the hand (`item_model.cpp`'s `put_wide_block`). Each vertex is drawn by the part's
matrix or by its parent's (the vertex's set, VU1 0x280 and `vu1_280_maths.h`'s `vertex_set`), so a joint's seam can be
closed: a vertex has one bone, which is the part's or its parent's, never a mix. The tree (first child, next sibling)
is in each motion, not the model. An entity's work area (0x2200 bytes) holds 0x80 a part, 32 points and the channel:
62 parts at most.

**32 points** (`BoneAnchor`): a part and an offset in it. They are what the kind's code and `chr.prm` name for hits,
shots, effects and sounds (`Model_GetSkinnedBonePoint`): a melee attack's bone, a ranged attack's bone, the respawn
effect's bone.

**Motions**: up to 32 a kind (`ModelChannel.tables`). Each part has keys: frame, length, and a position, a rotation
(three angles, applied x then z then y) and a scale, with Hermite tangents in and out for position and rotation. Played
at 0x100 a game frame times `chr.prm`'s speed.

**The kind's code plays actions, not motions.** `Motion_Start(entity, action, ...)` looks the action up in
`chr.prm`: `motion_ids[32]` (the motion), `motion_speeds`, and per action its effects and sounds with their frames
(0xF0-0x230). Attacks name their point and frames in `chr.prm` too (0x240 melee, 0x3D8 ranged). So the 78 kinds of
code in `enemy/` drive any body whose actions, points and frames are given in `chr.prm`; little of a kind's code
names a part by number (to check per kind: `Model_GetSkinnedBonePoint` with a constant, `parts[n]`).

## What this makes possible, in order

1. **A creature's model from glTF, on its own skeleton.** A skinned glTF: each joint is a part (62 at most), each
   vertex goes to its joint of most weight, or to that joint's parent when the parent has more of it. Points are nodes
   named `Point 00` to `Point 31` under a joint. The file's animations are its motions. Textures as items' are made.
   The sound bank and the posed model are the like's. Without animations, the like's motions are used, which only
   works when the skeleton is the like's (same parts in the same order), which is what an exported creature gives.
2. **The disc's creature as glTF** (`--export-creature N`, and Verdot's "Copy a Game's Creature"): its skin, points and
   motions, named `Motion 00`... This is how a modder starts, and the test of 1: disc → glTF → chr gives the same
   poses at every frame of every motion, within a float's rounding.
3. **Actions**: content.json's creature says which animation plays for which of the like's actions
   (`"actions": {"walk": "Walk"}` by name where the kind's action is known, else by number). Unnamed actions keep the
   like's motion number. Speeds, frames of effects and sounds and attacks stay `chr.prm` fields, already set by name.
4. **Enemies from nothing**: a kind whose code is the script's. One new entity type, whose think calls the creature's
   behaviour; the API gains what the game's kinds do: play an action, walk and turn to a place, face the player, a
   melee hit from a point over frames, a shot from a point, guard. Collision, damage, death, drops and saving are the
   game's as for any kind.

Done (2026-12-20, feat/verdot-bodies): 1 and 2 (`port/map_file/creature_gltf.hpp`), 3 (`port/content/creatures.hpp`)
and 4 (`game/verdot_creature.h`: content.json's `"thinks": true` sets the kind's entity type to 95, a free row; its
behaviour's `on_think` gives `HolylandEnemy` orders). Its attacks are the kind's three melee and three ranged records
(`chr.prm` 0x240 and 0x3D8), which content.json's "melee" and "ranged" set: a melee hit's strengths, ailments, reach, arc
and frames; a shot's effect, point and frame.

Not planned: vertices blended between two bones (the game has none), more than 32 motions, motions for the player's
hands (`.arm` files have their own motions: a later step).

## How each is checked

- Unit tests (no disc): a made-up skinned glTF to chr and back; the motion maths (angles, tangents) against the
  game's `Vector_Hermite`.
- With the disc: `tools/creature_round_trip.py`: every `chr/` file exported and made again, every motion's pose at every
  frame compared with the disc's.
- In a window: a mod's creature with its own skeleton and motions in a custom map, played by hand; Verdot opens the
  exported creature with its animations.
