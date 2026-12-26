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
