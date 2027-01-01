/* game.c only. A race has two heaps of its own, for the course with its background and for the cars. On the console they hold just
 * what the disc's courses need; a mod's course may be larger, or stand before a background that is. */
#pragma once
#include "rel/main_rel/heap.h"
#include "dolphin/os/OSInternal.h"
#define MORE_ROOM 0x2000000
#define IS_RACE_HEAP(size) (!__builtin_strcmp(size, "game_first_sub_heap_size") || !__builtin_strcmp(size, "game_race_heap_size"))
#define alloc_from_heap(heap, size, file, line) (alloc_from_heap)(heap, (size) + (IS_RACE_HEAP(#size) ? MORE_ROOM : 0), file, line)
#define alloc_zeroed_from_heap(heap, size, file, line) (alloc_zeroed_from_heap)(heap, (size) + (IS_RACE_HEAP(#size) ? MORE_ROOM : 0), file, line)
#define OSCreateSubHeap(start, end) (OSCreateSubHeap)(start, (u8 *)(end) + MORE_ROOM)
/* VS Battle counts on four cars at most: it has points for four places, and forgets the totals of four cars. With more of them
 * (a mod's rules.txt) the places score as in a Grand Prix, and all are forgotten (game.c). CMakeLists.txt makes room for the totals. */
#include "game/race_state.h"
#include "rel/main_rel/ranking_d_api.h"
const u16 *port_vs_points(void);
#define ranking_vs_points port_vs_points()
#define game_reset_standings game_reset_four_standings
/* `grip = perfect` of a rules.txt changes the machines' values (game.c). */
#define car_get_machine_parameters port_machine_parameters
