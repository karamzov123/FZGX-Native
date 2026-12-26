/* Hardware the port does not have yet, or never will. Every group says which.
 * No prototypes on purpose: the callers' headers have them, and only the results matter. */
#include "types.h"
#include "port_region.h"

/* What the card library keeps besides its files (card.c). */
static u8 disk_id[0x20] = GAME_CODE "8P";
void *CARDGetDiskID(s32 card) { return disk_id; }
u16 __CARDGetFontEncode(void) { return 0; }
u16 __CARDSetFontEncode(u16 encode) { return 0; }

#define NOTHING(name) s32 name(void) { return 0; }
/* The console's stream from the disc; the game does not use it. */
NOTHING(AIInit) NOTHING(AISetStreamVolLeft) NOTHING(AISetStreamVolRight)

/* Steering wheels: none. */
NOTHING(SIControlSteering) NOTHING(SIReadSteering) NOTHING(SIResetSteeringAsync) NOTHING(SISetSteeringSamplingCallback)

/* The console's settings and its reset button. */
u32 OSGetResetCode(void) { return 0; }
s32 OSGetResetSwitchState(void) { extern void port_poll(void); port_poll(); return 0; }
s32 OSGetProgressiveMode(void) { return 0; }
NOTHING(OSSetProgressiveMode) NOTHING(OSSetSaveRegion) NOTHING(OSSetStringTable)
u32 OSGetSoundMode(void) { return 1; }
#if VERSION == VERSION_PAL
/* A host shows 60 pictures a second, so the European game never runs in its 50 Hz mode. */
u32 OSGetEuRgb60Mode(void) { return 1; }
NOTHING(OSSetEuRgb60Mode)
u8 OSGetLanguage(void) { extern int port_language(void); return port_language(); }
#endif
void OSGetSavedRegion(void **start, void **end) { *start = *end = 0; }
void OSResetSystem(s32 reset, u32 code, s32 menu) { extern void port_quit(void); port_quit(); }

/* The console's own font, for the messages about the disc: blank. */
u16 OSGetFontEncode(void) { return VERSION == VERSION_JPN; }
u32 OSLoadFont(void *data, void *work) { return 0; }
char *OSGetFontTexel(char *text, void *image, s32 at, s32 stride, s32 *width) { *width = 0; return text + 1; }
char *OSGetFontWidth(char *text, s32 *width) { *width = 0; return text + 1; }

/* Performance counters, the debugger, and modules (modules.c has its own loader). */
NOTHING(PPCMfwpar) NOTHING(PPCMfpmc1) NOTHING(PPCMfpmc2) NOTHING(PPCMfpmc3) NOTHING(PPCMfpmc4) NOTHING(PPCMtmmcr0) NOTHING(PPCMtmmcr1)
NOTHING(GXClearGPMetric) NOTHING(GXReadGPMetric) NOTHING(GXResetWriteGatherPipe) NOTHING(MWTRACE)
NOTHING(__begin_critical_region) NOTHING(__end_critical_region) NOTHING(OSLink) NOTHING(OSUnlink) NOTHING(OSLinkFixed) NOTHING(ADXSTM_GetNumSctIbuf)

/* GQR4 ^ GQR5 ^ GQR6 ^ GQR7 on the console: of the passwords that a machine makes for itself. */
u32 password_get_console_hash(void) { return 0; }

#ifdef _WIN32
/* Named by functions that never run here; the linker for Linux drops those. */
char __files[0x200];
NOTHING(mmu_map_range)
#endif
