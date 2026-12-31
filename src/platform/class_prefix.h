/* enemy_ctrl.c only. The rivals have a fifth row of numbers, Gachinko, that no menu offers; the game takes any class above Master for
 * Standard. A mod's rules.txt can ask for it (game.c). */
#pragma once
#include "game/cup.h"
int port_highest_class(void);
#define CLASS_MASTER port_highest_class()
