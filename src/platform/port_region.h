#ifndef PORT_REGION_H
#define PORT_REGION_H

#include "version.h"

/* The first four letters of the disc, which the game's files on a memory card carry too. */
#if VERSION == VERSION_PAL
#define GAME_CODE "GFZP"
#elif VERSION == VERSION_JPN
#define GAME_CODE "GFZJ"
#else
#define GAME_CODE "GFZE"
#endif

#endif
