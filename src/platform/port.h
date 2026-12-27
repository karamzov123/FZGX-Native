/* What the parts of the platform layer give each other. For files that use the game's headers. */
#ifndef PORT_H
#define PORT_H
#include "types.h"
#include "dolphin/ar.h"
#include "dolphin/dvd.h"
#include "dolphin/os.h"
#include "dolphin/vi.h"

#define BUS_CLOCK 162000000
#define TICKS_PER_SECOND (BUS_CLOCK / 4)
int port_online(void);                      /* online.cpp: several PCs play together */
int port_online_view(void);                 /* which player sits here, or -1 */
void port_online_sleep(u64 ns);
void port_poll(void);                       /* runs the callbacks of finished work */
void port_finish(void (*call)(void *, s32), void *argument, s32 result);
void port_next_retrace(void);
int port_show_frame(void);                  /* gx_bridge.cpp; 0: there was no new picture */
void port_flushed(const void *data, u32 size);
void *port_map(uintptr_t address, __SIZE_TYPE__ size);
#endif
