# Magic Editor

The Developer overlay's **Magic Editor** edits Holyland's in-memory `fx_table`, loaded from
`param/magic.prm`. That file has exactly 256 records of 0x110 bytes in the supported disc.
Select an effect ID from 0 through 255. The primary ID label uses the supplied
256-entry spell catalog, including the player,
weapon, enemy and trap effects. Unused IDs are labeled unused; the editable name from
the disc remains visible beneath the catalog label. Loaded record names can be edited
using up to 23 printable ASCII characters. The game text encoding is
written into the 24-word name area, and the rest is terminated with `0xFFFF`.

The casting controls cover MP cost, gauge timing, effect ID, player healing and enchantments.
Each of three damage variants has nine damage strengths, six ailment chances, and hit
geometry and behavior. The labels follow Holyland's `FxTableEntry` and `FxTableHitCheck`
definitions in `decomp/src/game/effect/effect.h`. In particular, byte `0x23` within a hit
variant is a **target mask**, not a generic property; bytes `0x24` through `0x27` are
one-byte hit timing, stun, knockback, and instant-kill values.

An advanced byte editor permits offsets 0 through 271 within the selected record. Edits
take effect in memory while playing, not on `KF4.DAT`. **Save magic preset** writes only
changed bytes to `editor_presets/magic_editor/magic-preset.txt` under Holyland's data directory
(normally `%APPDATA%/holyland`); the folder is created on save. **Load magic preset**
applies those bytes after a game is loaded. Presets are explicit and are not automatically
loaded on startup. The effect that is already active may retain values copied when it was
created; cast or spawn it again to test a changed definition.
**Reset current magic** restores tracked edits to the selected effect; **Reset all magic**
restores all tracked effect edits. Resets do not rewrite a previously saved preset file.
