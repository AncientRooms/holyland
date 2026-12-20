/* verdot_game.h: PC-only. What happens in the game, told to mods' scripts (game/verdot_game.c, port/verdot.h). Called
   by the game's code (in patches/) on the game's thread; nothing happens when no scripts run. */
#ifndef KF_VERDOT_GAME_H
#define KF_VERDOT_GAME_H

#include "entity/entity.h"

void Verdot_Poll(void);                          /* each game frame (Quick_PollGame) */
void Verdot_ItemUsed(int item);                  /* Player_UseItem: a carried item used */
void Verdot_WeaponHit(Entity *enemy, int damage); /* Attack_HitEntity: the player's weapon took HP from an enemy */
void Verdot_PlayerHit(int damage);               /* Player_TakeDamage */

#endif
