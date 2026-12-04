# Developer data editors

Open the Developer settings with backtick or Shift+F1 after loading a map. These sections edit
the live game data on the game thread:

| Section | Records | Data |
| --- | --- | --- |
| Level Up Editor | levels 0–99 | Total XP required and the HP, MP, power and magic granted on the next level up. Changes do not undo gains already earned. |
| Weapon Data Editor | weapons 0-69 | Three levels of element damage, six ailment chances, two magic projectile IDs with names and timing, cost item, attack format, two equipment effects, length, three collision floats, hit scan frames, paper doll pose, meter delay, sound, arm position and magic requirements. |
| Armor/Accessories Data Editor | worn items 0-159 | Nine named element stats, six named ailment defences and two named equipment effects. |
| Equipment Status Editor | weapons 0-69; worn items 70-229 | Saved per-item element gains, durability percent, durability unit damage, level index, weapon XP, blacksmith flag and raw eight-byte upgrade clock. These are character progression data and may be saved with the game. |
| Spell Status Editor | 30 player spells | Live spell level (0-3) and XP (level thresholds 50/150), with reset controls. The values are saved with the game. |
| Item Usage Editor | common items 0–149 | Type, item awarded, HP/MP restoration, timed effect flags and menu flags. The advanced byte control allows the use-mode nibble at offset 1 to be changed. Some effects are hardcoded by usage type or item ID. |
| Merchant Editor | tables 1–6, item IDs 0–379 | Buy and sell prices. Tables 1–5 also have mutable stock counts; table 6 has no stock array. |

Each editor has **Reset current record** and **Reset all records** buttons. They restore
records changed through that editor to the values captured before their first edit in this
session. Merchant resets also restore stock changes. Equipment Status and merchant stock
may be changed by gameplay; resetting an edited record restores its earlier snapshot.
Spell Status also restores the values captured before the first editor change to a spell.
Holyland's `LevelRecord` is 0x22 bytes; offset 0x14 is a one-byte level index,
offset 0x16 is two-byte weapon XP (levels rise at 180 and 480 effective uses),
and offset 0x19 contains an eight-byte clock value. The proposed alternate
two-byte level and XP fields at 0x14/0x16 do not match the game's structure.

The **Recalculate current equipment stats** button updates the player's displayed stats
after equipment parameter changes. Changing a weapon's model or action during an active
animation may require re-equipping it. The advanced byte control uses decimal offsets and
does not interpret undocumented fields. Changes to static parameter tables are in memory
only, while the per-item equipment status and merchant stock can be included in saves.

The item labels in these editors use the supplied 380-entry ID catalog. Weapon records
map to item IDs 150–219, and worn equipment records map to 220–379. Merchant rows
and item usage rows show their item ID directly. Empty names display as **Unnamed**;
duplicate names retain distinct numeric IDs. These labels do not change the game's disc data.
Equipment effect types 0-10 show the supplied names; other raw byte values remain editable
and are labeled uncatalogued. Weapon magic IDs use the supplied spell catalog, with `0xFFFF`
shown as no projectile. Empty or unverified record fields remain in the advanced byte view.
