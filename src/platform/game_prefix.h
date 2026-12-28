/* Forced into every file of the game, before anything else: names whose meaning or types differ between the game and the
 * libraries here. The port's own versions carry the prefix port_. */
/* 32-byte texture objects stay the game's; gx_bridge.cpp turns them into Aurora's */
#define GXInitTexObj port_GXInitTexObj
#define GXInitTexObjLOD port_GXInitTexObjLOD
#define GXInitTexObjData port_GXInitTexObjData
#define GXLoadTexObj port_GXLoadTexObj
#define GXGetTexObjWidth port_GXGetTexObjWidth
#define GXGetTexObjHeight port_GXGetTexObjHeight
#define GXGetTexObjFmt port_GXGetTexObjFmt
#define GXGetTexObjData port_GXGetTexObjData
#define GXGetTexObjAll port_GXGetTexObjAll
#define GXGetTexObjMipMap port_GXGetTexObjMipMap
/* the game's two command buffers: commands go straight to Aurora here (video.c) */
#define GXInitFifoBase port_GXInitFifoBase
#define GXInitFifoPtrs port_GXInitFifoPtrs
#define GXSetCPUFifo port_GXSetCPUFifo
#define GXSetGPFifo port_GXSetGPFifo
#define GXSaveCPUFifo port_GXSaveCPUFifo
#define GXGetFifoPtrs port_GXGetFifoPtrs
#define GXGetCPUFifo port_GXGetCPUFifo
#define GXGetGPFifo port_GXGetGPFifo
#define GXGetGPStatus port_GXGetGPStatus
/* pictures between the game's own (smooth.cpp) */
#define GXLoadPosMtxImm port_GXLoadPosMtxImm
/* 12-byte controller states */
#define PADRead port_PADRead
#define PADClamp port_PADClamp
#define PADControlMotor port_PADControlMotor
/* the console's generator: races depend on its sequence */
#define rand game_rand
#define srand game_srand
/* The picture can have any shape here (settings.cpp). */
#define screen_is_wide port_screen_is_wide
#define get_aspect_ratio port_get_aspect_ratio
extern float port_sprite_wide_scale(void);
#define SPRITE_WIDE_SCALE port_sprite_wide_scale()
#ifndef PORT_PLATFORM
/* the console's formatting: it prints nothing for a NULL string, and the game counts on that */
#define sprintf game_sprintf
#define vsprintf game_vsprintf
#define snprintf game_snprintf
#define vsnprintf game_vsnprintf
#define printf game_printf
#define vprintf game_vprintf
/* the game brings these along; the system's stay for the libraries */
#define toupper game_toupper
#define tolower game_tolower
#define setlocale game_setlocale
#endif
/* The table of machines, at a fixed address on the console (game.c). */
extern unsigned char port_car_table[0x8000];
#define CAR_DATA ((struct CarData *)port_car_table)
