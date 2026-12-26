/* Hardware the port does not have yet, or never will. Every group says which.
 * No prototypes on purpose: the callers' headers have them, and only the results matter. */
#include "types.h"

/* Memory cards: none inserted (CARD_RESULT_NOCARD) until milestone 5. */
#define NO_CARD(name) s32 name(void) { return -3; }
NO_CARD(CARDCheck) NO_CARD(CARDCheckAsync) NO_CARD(CARDClose) NO_CARD(CARDCreateAsync) NO_CARD(CARDDelete) NO_CARD(CARDDeleteAsync)
NO_CARD(CARDFastDeleteAsync) NO_CARD(CARDFormatAsync) NO_CARD(CARDFreeBlocks) NO_CARD(CARDGetResultCode) NO_CARD(CARDGetSerialNo)
NO_CARD(CARDGetStatus) NO_CARD(CARDMount) NO_CARD(CARDMountAsync) NO_CARD(CARDOpen) NO_CARD(CARDProbeEx) NO_CARD(CARDReadAsync)
NO_CARD(CARDRename) NO_CARD(CARDRenameAsync) NO_CARD(CARDSetAttributesAsync) NO_CARD(CARDSetStatusAsync) NO_CARD(CARDUnmount)
NO_CARD(CARDWriteAsync) NO_CARD(CARDSetDiskID)
s32 CARDGetXferredBytes(void) { return 0; }
void CARDInit(void) {}
static u8 disk_id[0x20] = "GFZE8P";
void *CARDGetDiskID(s32 card) { return disk_id; }
u16 __CARDGetFontEncode(void) { return 0; }
u16 __CARDSetFontEncode(u16 encode) { return 0; }

/* Sound output: silent until milestone 5. The callback runs, because the game waits for it. */
#define NOTHING(name) s32 name(void) { return 0; }
static void (*ax_callback)(void);
void AXRegisterCallback(void (*callback)(void)) { ax_callback = callback; }
void port_sound_frame(void) { if (ax_callback) ax_callback(); }
void *AXAcquireVoice(void) { return 0; }
NOTHING(AXClearUnreadBytes) NOTHING(AXFreeVoice) NOTHING(AXGetMode) NOTHING(AXGetProfile) NOTHING(AXInit) NOTHING(AXInitProfile)
NOTHING(AXQuit) NOTHING(AXRegisterAuxACallback) NOTHING(AXRegisterAuxBCallback) NOTHING(AXSetMode) NOTHING(AXSetVoiceAddr)
NOTHING(AXSetVoiceAdpcm) NOTHING(AXSetVoiceAdpcmLoop) NOTHING(AXSetVoiceItdOn) NOTHING(AXSetVoiceItdTarget) NOTHING(AXSetVoicePriority)
NOTHING(AXSetVoiceSrc) NOTHING(AXSetVoiceSrcRatio) NOTHING(AXSetVoiceSrcType) NOTHING(AXSetVoiceState)
NOTHING(AIInit) NOTHING(AISetStreamVolLeft) NOTHING(AISetStreamVolRight)

/* Steering wheels: none. */
s32 SIProbe(s32 port) { return 8; }        /* SI_ERROR_NO_RESPONSE */
NOTHING(SIControlSteering) NOTHING(SIReadSteering) NOTHING(SIResetSteeringAsync) NOTHING(SISetSteeringSamplingCallback)

/* The console's settings and its reset button. */
u32 OSGetResetCode(void) { return 0; }
s32 OSGetResetSwitchState(void) { extern void port_poll(void); port_poll(); return 0; }
s32 OSGetProgressiveMode(void) { return 0; }
NOTHING(OSSetProgressiveMode) NOTHING(OSSetSaveRegion) NOTHING(OSSetStringTable)
u32 OSGetSoundMode(void) { return 1; }
void OSGetSavedRegion(void **start, void **end) { *start = *end = 0; }
void OSResetSystem(s32 reset, u32 code, s32 menu) { extern void exit(int); exit(0); }

/* The console's own font, for the messages about the disc: blank. */
u16 OSGetFontEncode(void) { return 0; }
u32 OSLoadFont(void *data, void *work) { return 0; }
char *OSGetFontTexel(char *text, void *image, s32 at, s32 stride, s32 *width) { *width = 0; return text + 1; }
char *OSGetFontWidth(char *text, s32 *width) { *width = 0; return text + 1; }

/* Performance counters, the debugger, and modules (modules.c has its own loader). */
NOTHING(PPCMfpmc1) NOTHING(PPCMfpmc2) NOTHING(PPCMfpmc3) NOTHING(PPCMfpmc4) NOTHING(PPCMtmmcr0) NOTHING(PPCMtmmcr1)
NOTHING(GXClearGPMetric) NOTHING(GXReadGPMetric) NOTHING(GXResetWriteGatherPipe) NOTHING(MWTRACE)
NOTHING(__begin_critical_region) NOTHING(__end_critical_region) NOTHING(OSLink) NOTHING(OSUnlink) NOTHING(OSLinkFixed) NOTHING(ADXSTM_GetNumSctIbuf)

/* GQR4 ^ GQR5 ^ GQR6 ^ GQR7 on the console: of the passwords that a machine makes for itself. */
u32 password_get_console_hash(void) { return 0; }
