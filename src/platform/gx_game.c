/* Graphics data that the game names and Aurora does not have. Compiled with the game's headers. */
#include "types.h"
#include "version.h"
#include "dolphin/gx/GXFunc.h"
#include "dolphin/gx/GXPriv.h"
#include "dolphin/gx/GXRenderMode.h"

static GXData shadow;           /* gxutil.c notes a flag in it; Aurora keeps the registers */
GXData *const gx = &shadow;
GXRenderModeObj GXNtsc480Prog = {
    VI_TVMODE_NTSC_PROG,
    640, 480, 480,
    40, 0,
    640, 480,
    VI_XFBMODE_SF,
    FALSE,
    FALSE,
    {{6, 6}, {6, 6}, {6, 6}, {6, 6}, {6, 6}, {6, 6}, {6, 6}, {6, 6}, {6, 6}, {6, 6}, {6, 6}, {6, 6}},
    {0, 0, 21, 22, 21, 0, 0}
};
#if VERSION == VERSION_PAL
GXRenderModeObj GXEurgb60Hz480IntDf = {
    VI_TVMODE_EURGB60_INT,
    640, 480, 480,
    40, 0,
    640, 480,
    VI_XFBMODE_DF,
    FALSE,
    FALSE,
    {{6, 6}, {6, 6}, {6, 6}, {6, 6}, {6, 6}, {6, 6}, {6, 6}, {6, 6}, {6, 6}, {6, 6}, {6, 6}, {6, 6}},
    {8, 8, 10, 12, 10, 8, 8}
};
#endif
