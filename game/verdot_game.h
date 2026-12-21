/* verdot_game.h: PC-only. What happens in the game, told to mods' scripts (game/verdot_game.c, port/verdot.h). Called
   by the game's code (in patches/) on the game's thread; nothing happens when no scripts run. */
#ifndef KF_VERDOT_GAME_H
#define KF_VERDOT_GAME_H

#include "entity/entity.h"
#include "model/model.h"

void Verdot_Poll(void);                          /* each game frame (Quick_PollGame) */
void Verdot_ItemUsed(int item);                  /* Player_UseItem: a carried item used */
/* Attack_HitEntity: an enemy lost HP; by_weapon: to the player's weapon; magic: the row of param/magic.prm of the
   player's magic that hit it, -1: not the player's magic */
void Verdot_EnemyHurt(Entity *enemy, int damage, int by_weapon, int magic);
void Verdot_MagicCast(int magic);
void Verdot_UsePressed(void);                    /* Player_Update: the use button was pressed (GameStatus.bit1) */
void Verdot_ObjectSignalled(MapObject *object, int signal); /* MapObject_Signal */
void Verdot_ObjectStruck(MapObject *object, int magic);     /* Attack_HitMapObject: by the player; magic: the row of
                                                               param/magic.prm that struck, -1: the weapon */                /* Player_CastMagic: the player cast magic (paid for it): its row */
void Verdot_PlayerHit(int damage);               /* Player_TakeDamage */

/* An enemy's handle for the scripts (port/verdot.h), -1: not one of entity_pool's; and its place there, -1 likewise */
int64_t Verdot_EnemyHandle(Entity *entity);
int Verdot_EnemyPlace(const Entity *entity);

#endif
