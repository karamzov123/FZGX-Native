/* The files that ask what the player may choose. With "Open everything" on, the answer is yes (game.c). What the save holds, what a
 * race wins and what the shop sells stay as they are: spline_d.c and game.c ask the save itself. */
#pragma once
#include "game/game_progress.h"
#define game_progress_is_car_owned port_is_car_open
#define game_progress_is_part_owned port_is_part_open
#define game_progress_is_course_owned port_is_course_open
#define game_progress_is_chapter_owned port_is_chapter_open
#define game_progress_is_music_owned port_is_music_open
#define game_progress_is_master_class_unlocked port_is_master_class_open
#define game_progress_is_diamond_cup_unlocked port_is_diamond_cup_open
#define game_progress_is_ax_cup_unlocked port_is_ax_cup_open
#define game_progress_is_ending_movie_unlocked port_is_ending_movie_open
#ifdef UNLOCK_CHAPTERS          /* story_mode.c also reads the mask itself */
u16 port_missing_chapters(void);
#define chapters_owned chapters_owned + port_missing_chapters()
#endif
