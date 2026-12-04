# Character Editor

The Developer page also has a **Character Data Transfer** section. Select source and destination
character IDs by name, then use **Copy source to destination** to overwrite the complete
destination record, or **Swap both characters** to exchange their complete records.
Each record contains 0x450 bytes; the transfer includes unknown fields and is tracked by
the existing character preset controls. Changes affect loaded parameters in memory, not
the disc. Reload the map to let newly spawned characters use the changed parameters.

Open the Developer overlay (backtick or Shift+F1), then expand **Character Editor** while a map is loaded.
Choose a `chr.prm` record number from 0 to 255. The named fields edit the loaded character
parameters in memory. The advanced byte editor accepts a decimal offset from 0 to 1103
(`0x44F`) and a byte value from 0 to 255. Use the raw editor only when the offset's meaning
is known: it can change model, AI, collision and attack data.

The current-map list shows spawned characters with a model. Its HP control changes that
instance; the base HP field changes the type parameter used by the game. The explicit
**Apply base HP** button gives the selected type's current instances the new base HP.
The position control changes the model's live position; game logic may move it again.

**Save preset** writes only edited bytes to `editor_presets/character_editor/character-preset.txt`
under Holyland's data directory (normally `%APPDATA%/holyland`). The folder is created on save.
**Load preset** applies that file to the currently loaded character parameters. It does not
change `KF4.DAT`, and it is not automatically applied on startup. Presets are specific to
the disc version and should be loaded after starting a game. Save states can contain their
own snapshot of the game's character parameter memory.
**Reset current character** restores tracked edits to the selected record;
**Reset all characters** restores all tracked character edits. Character Data Transfer copies and
swaps are included. Resets do not rewrite a previously saved preset file.

The names come from the supplied 256-record creature catalog, including `Unknown(48)`
and `WiddaArcherExtra` at 171. Records above 171 are shown as `Unknown(ID)`.
Mapped fields have named controls for identity, collision and alert ranges, animation
indices and speeds, sound indices and audio settings, defenses, drops, three melee attacks
with three damage variants each, and three projectile attacks. Projectile IDs show the
supplied spell names where known. Firing modes are listed under projectile attacks.
Drop item IDs show their names from the supplied item catalog where available.
Alert direction and both attack start directions show raw 16-bit values with a degree
translation (`value / 65535 * 360`). The speculative behavior-word section is omitted;
the raw editor still allows inspection of all 0x450 bytes, including fields with no
verified meaning.
