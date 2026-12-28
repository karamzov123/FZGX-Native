/* Operating system: threads, time, arena, ARAM. Compiled with the game's headers.
 *
 * The console has one processor and runs the ready thread with the highest priority. The same happens here on one host
 * thread: a thread runs until it waits, and callbacks ("interrupts") only run in port_poll and while everything waits. */
#include "host.h"
#include "port.h"
#include "minmax.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define TICKS_PER_RETRACE (TICKS_PER_SECOND * 1001ll / 60000)
#define THREADS 16
#define STACK_SIZE 0x100000
#define ARENA_SIZE 0x10000000

u32 __OSBusClock = BUS_CLOCK, __OSCoreClock = BUS_CLOCK * 3;
void port_sound_frame(void);     /* sound.c */
int port_sound_commands_full(void);
int port_sound_missing(void);    /* sound_out.cpp: milliseconds to make now, or -1 without a device */

/* ---- threads ---- */
enum { FREE, READY, RETRACE, QUEUE, DONE };
typedef struct {
    OSThread *id;
    void *fiber;
    OSThreadQueue *queue;
    void *(*entry)(void *);
    void *argument;
    int state, suspended, priority;
    unsigned last_run;
} Thread;

static OSThread main_id;
static Thread threads[THREADS] = {{&main_id, .state = READY, .priority = 16}};
static Thread *current = threads;
static int in_callback, scheduler_off, need_switch;
static unsigned runs;

static Thread *find(const OSThread *id) {
    int i;
    for (i = 0; i < THREADS; i++)
        if (threads[i].id == id && threads[i].state != FREE) return &threads[i];
    return NULL;
}

static Thread *best(void) {
    Thread *b = NULL;
    int i;
    for (i = 0; i < THREADS; i++) {
        Thread *t = &threads[i];
        if (t->state == READY && !t->suspended && (!b || t->priority < b->priority || (t->priority == b->priority && t->last_run < b->last_run))) b = t;
    }
    return b;
}

static void run(Thread *next) {
    Thread *from = current;
    if (next == from) return;
    current = next;
    next->last_run = ++runs;
    if (!from->fiber) from->fiber = host_fiber_here();
    host_fiber_switch(from->fiber, next->fiber);
}

/* The current thread has to wait: let the others run, and time pass when all of them wait. */
static void wait_for_turn(void) {
    Thread *next;
    while (!(next = best())) port_next_retrace();
    run(next);
}

static void switch_if_needed(void) {
    Thread *next;
    if (in_callback || scheduler_off) {
        need_switch = 1;
        return;
    }
    need_switch = 0;
    next = best();
    if (next && (next->priority < current->priority || current->state != READY || current->suspended)) run(next);
}

static void thread_main(void) {
    host_flush_tiny_floats();
    current->argument = current->entry(current->argument);
    current->state = DONE;
    wait_for_turn();
}

BOOL OSCreateThread(OSThread *id, OSThreadStartFunction entry, void *argument, void *stack, u32 size, OSPriority priority, u16 attributes) {
    Thread *t = find(id);
    int i;
    for (i = 1; !t && i < THREADS; i++)
        if (threads[i].state == FREE) t = &threads[i];
    if (!t) OSPanic(__FILE__, __LINE__, "too many threads");
    if (!threads[0].fiber) threads[0].fiber = host_fiber_here();     /* Windows: before the first other one */
    if (t->fiber) host_fiber_free(t->fiber);
    t->fiber = host_fiber_new(STACK_SIZE, thread_main);
    if (!t->fiber) OSPanic(__FILE__, __LINE__, "no memory for a thread");
    t->id = id;
    t->entry = entry;
    t->argument = argument;
    t->state = READY;
    t->suspended = 1;
    t->priority = priority;
    memset(id, 0, sizeof *id);
    return TRUE;
}

s32 OSResumeThread(OSThread *id) {
    Thread *t = find(id);
    int before = t ? t->suspended : 0;
    if (before > 0 && --t->suspended == 0) switch_if_needed();
    return before;
}

s32 OSSuspendThread(OSThread *id) {
    Thread *t = find(id);
    int before = t ? t->suspended++ : 0;
    if (t == current) wait_for_turn();
    return before;
}

void OSCancelThread(OSThread *id) {
    Thread *t = find(id);
    if (!t) return;
    t->state = DONE;
    if (t == current) wait_for_turn();
}

BOOL OSIsThreadTerminated(OSThread *id) {
    Thread *t = find(id);
    port_poll();
    return !t || t->state == DONE;
}

OSThread *OSGetCurrentThread(void) { return current->id; }
s32 OSGetThreadPriority(OSThread *id) { Thread *t = find(id); return t ? t->priority : 16; }
BOOL OSSetThreadPriority(OSThread *id, OSPriority priority) {
    Thread *t = find(id);
    if (!t) return FALSE;
    t->priority = priority;
    switch_if_needed();
    return TRUE;
}
void OSYieldThread(void) { Thread *n = best(); if (n && n->priority <= current->priority) run(n); }
void OSInitThreadQueue(OSThreadQueue *queue) { queue->head = queue->tail = NULL; }
void OSSleepThread(OSThreadQueue *queue) {
    current->state = QUEUE;
    current->queue = queue;
    wait_for_turn();
}
void OSWakeupThread(OSThreadQueue *queue) {
    int i;
    for (i = 0; i < THREADS; i++)
        if (threads[i].state == QUEUE && threads[i].queue == queue) threads[i].state = READY;
    switch_if_needed();
}
s32 OSDisableScheduler(void) { return scheduler_off++; }
s32 OSEnableScheduler(void) {
    int before = scheduler_off--;
    if (!scheduler_off && need_switch) switch_if_needed();
    return before;
}
/* Nothing interrupts here, but work that finished in between is reported when they are turned on again: some loops wait
 * for a flag that only a callback clears, and ask nothing. */
static BOOL interrupts = TRUE;
static u64 sound_steps;     /* made so far */
#define SOUND_STEP (TICKS_PER_SECOND / 200)
static s64 sound_allowed;   /* with a sound device: ticks of sound that may be made now */
BOOL OSDisableInterrupts(void) { BOOL before = interrupts; interrupts = FALSE; return before; }
BOOL OSRestoreInterrupts(BOOL level) {
    BOOL before = interrupts;
    interrupts = level;
    /* The sound driver holds 64 commands and forgets what comes on top. On the console a step every 5 ms empties them in the
     * middle of the game's work, which here is done in less time than that. */
    if (level && !in_callback && port_sound_commands_full()) {
        in_callback = 1;
        port_sound_frame();
        sound_steps++;
        sound_allowed -= SOUND_STEP;
        in_callback = 0;
    }
    if (level) port_poll();
    return before;
}
BOOL OSEnableInterrupts(void) { return OSRestoreInterrupts(TRUE); }

/* ---- callbacks of finished work ---- */
static struct { void (*call)(void *, s32); void *argument; s32 result; } finished[256];
static unsigned finished_first, finished_end;

void port_finish(void (*call)(void *, s32), void *argument, s32 result) {
    if (finished_end - finished_first == 256) OSPanic(__FILE__, __LINE__, "too many callbacks");
    finished[finished_end % 256].call = call;
    finished[finished_end % 256].argument = argument;
    finished[finished_end++ % 256].result = result;
}

void port_poll(void) {
    if (in_callback) return;
    in_callback = 1;
    while (finished_first != finished_end) {
        unsigned i = finished_first++ % 256;
        finished[i].call(finished[i].argument, finished[i].result);
    }
    in_callback = 0;
    if (need_switch) switch_if_needed();
}

/* ---- time ---- */
static int fixed_clock;
static int paced;              /* frames come 60 times a second; otherwise as fast as they can */
u32 port_online_seed;          /* online.cpp */
static u32 retraces;
static u64 extra;       /* fixed clock: a little time per question, so that loops that wait for it end */
static VIRetraceCallback before_retrace, after_retrace;

static u64 host_ticks(void) {
    const u64 ns = host_ns();
    return ns / 1000000000 * TICKS_PER_SECOND + ns % 1000000000 * (TICKS_PER_SECOND / 1000) / 1000000;
}
static u64 start_ticks, start_time;

static u64 now(void) { return start_time + (fixed_clock ? retraces * TICKS_PER_RETRACE + extra : host_ticks() - start_ticks); }
OSTime OSGetTime(void) {
    if (fixed_clock) extra += 40;
    return now();
}

/* The sound library works in steps of 5 ms. With a sound device, as many as it is short of; otherwise as many as
 * the clock has passed. */
static void sound_frames(void) {
    static u64 first, last;
    static int trace = -1;
    if (trace < 0) trace = getenv("FZGX_TRACE_SOUND") != NULL;      /* =1: whenever the sound had to wait long for the game */
    if (trace) {
        u64 at = host_ticks(), ms = (at - last) / (TICKS_PER_SECOND / 1000);
        if (last && ms > 25) fprintf(stderr, "sound waited %d ms before frame %u\n", (int)ms, retraces);
        last = at;
    }
    static u64 delivered, asked;
    int missing = port_sound_missing();
    if (missing >= 0) {
        const u64 at = host_ticks();
        /* Music plays from a ring of 128 ms, which the game fills once a frame, half of it at a time. After a pause, or with a device
         * that takes much at once, steps come a quarter faster than normal and at most ten together: enough for 20 pictures a
         * second, and less than half the ring. When that is still too much, the music waits (music.c). */
        sound_allowed = MIN(sound_allowed + (s64)(at - asked) * 5 / 4, 10 * SOUND_STEP);
        asked = at;
        /* The game may be waiting for the interrupt of the next step: a device that takes nothing must not stop it. */
        if (missing == 0 && at - delivered > TICKS_PER_SECOND / 10) missing = 5;
        for (; missing > 0 && sound_allowed >= SOUND_STEP; missing -= 5) {
            port_sound_frame();
            sound_allowed -= SOUND_STEP;
            delivered = at;
        }
    }
    else for (first = first ? first : now(); sound_steps * 5 * (TICKS_PER_SECOND / 1000) < now() - first; sound_steps++) port_sound_frame();
}

/* The game waits for the sound interrupt in a loop that only looks at the clock. */
OSTick OSGetTick(void) {
    OSTick tick = (OSTick)OSGetTime();
    if (interrupts && !in_callback) {
        in_callback = 1;
        sound_frames();
        in_callback = 0;
        if (need_switch) switch_if_needed();
    }
    return tick;
}

/* Online, whoever is ahead waits for the others, and from then on is no longer ahead. */
void port_waited(u64 ns) { start_ticks += ns * (TICKS_PER_SECOND / 1000) / 1000000; }

static int only_loading;        /* the game shows nothing new and waits until files are read */
void port_next_retrace(void) {
    int i, nested = in_callback;
    if (paced) {
        s64 left = start_ticks + (retraces + 1) * TICKS_PER_RETRACE - host_ticks();
        if (left > 0 && only_loading) {
            start_ticks -= left;            /* the next retrace is now; the time of day stays */
            if (!fixed_clock) start_time -= left;
        } else if (left > 0) {
            if (port_online()) port_online_sleep(left * 1000000000ll / TICKS_PER_SECOND);
            else host_sleep(left * 1000000000ll / TICKS_PER_SECOND);
        } else if (left < -10 * TICKS_PER_RETRACE) {
            start_ticks -= left;            /* far behind: do not hurry to catch up */
            if (!fixed_clock) start_time -= left;
        }
    }
    retraces++;
    port_poll();
    in_callback = 1;
    if (before_retrace) before_retrace(retraces);
    if (after_retrace) after_retrace(retraces);
    sound_frames();
    in_callback = nested;
    for (i = 0; i < THREADS; i++)
        if (threads[i].state == RETRACE) threads[i].state = READY;
}

/* When the picture that the game is working on is due, in the time of host_ns. */
u64 port_retrace_ns(void) {
    u64 ticks = start_ticks + retraces * TICKS_PER_RETRACE;
    return ticks / TICKS_PER_SECOND * 1000000000ull + ticks % TICKS_PER_SECOND * 1000000000ull / TICKS_PER_SECOND;
}

/* Time that passed without anybody waiting for it: loops that only ask for the count depend on this. */
u32 VIGetRetraceCount(void) {
    static unsigned asked;
    if (fixed_clock ? ++asked % 1000 == 0 : host_ticks() >= start_ticks + (retraces + 1) * TICKS_PER_RETRACE) port_next_retrace();
    return retraces;
}
void port_test_frame(void);      /* game.c */
/* As load_is_busy and som_is_thread_running say it. Those also look after the disc, with a callback that is not there yet at the start. */
extern s32 load_queue_read_index, load_queue_write_index;
extern struct { OSThread thread; } som_thread;
static int is_loading(void) {
    const Thread *unpacker = find(&som_thread.thread);
    return load_queue_read_index != load_queue_write_index || (unpacker && unpacker->state != DONE);
}
void VIWaitForRetrace(void) {
    if (in_callback) return;
    if (current == threads) {
        port_test_frame();
        /* Its loops for loading read one piece between two retraces. That is as fast as the console's disc, and here seconds of waiting. */
        static unsigned read;           /* the unpacker (som.c) has its piece already when it waits */
        only_loading = !port_show_frame() && (is_loading() || read != finished_end);
        read = finished_end;
    }
    current->state = RETRACE;
    wait_for_turn();
    if (current == threads) only_loading = 0;
}
VIRetraceCallback VISetPreRetraceCallback(VIRetraceCallback c) { VIRetraceCallback old = before_retrace; before_retrace = c; return old; }
VIRetraceCallback VISetPostRetraceCallback(VIRetraceCallback c) { VIRetraceCallback old = after_retrace; after_retrace = c; return old; }

/* ---- memory ---- */
static u8 *arena, *arena_lo, *arena_hi;
void *OSGetArenaLo(void) { return arena_lo; }
void *OSGetArenaHi(void) { return arena_hi; }
void OSSetArenaLo(void *p) { arena_lo = p; }
void OSSetArenaHi(void *p) { arena_hi = p; }
void *OSAllocFromArenaLo(u32 size, u32 align) {
    u8 *p = (u8 *)(((uintptr_t)arena_lo + align - 1) & -(uintptr_t)align);
    arena_lo = (u8 *)(((uintptr_t)p + size + align - 1) & -(uintptr_t)align);
    return p;
}
void *OSAllocFromArenaHi(u32 size, u32 align) {
    arena_hi = (u8 *)(((((uintptr_t)arena_hi & -(uintptr_t)align) - size)) & -(uintptr_t)align);
    return arena_hi;
}
u32 OSGetPhysicalMemSize(void) { return 0x01800000; }
u32 OSGetConsoleSimulatedMemSize(void) { return 0x01800000; }

/* Below 4 GB: a pointer that the game keeps in 32 bits stays whole. */
void *port_map(uintptr_t address, size_t size) {
    void *p = host_map(address, size);
    if (!p) OSPanic(__FILE__, __LINE__, "no %u bytes at %x", (u32)size, (u32)address);
    return p;
}

/* Before the graphics start: a driver can fill the room below 4 GB. */
void port_take_memory(void) {
    if (arena) return;
    arena = arena_lo = port_map(0, ARENA_SIZE);
    arena_hi = arena + ARENA_SIZE;
}

void OSInit(void) {
    static BOOL done;
    if (done) return;
    done = TRUE;
    port_take_memory();
    paced = getenv("FZGX_FIXED_CLOCK") == NULL;
    fixed_clock = !paced || port_online();      /* time that follows the frames is the same on every PC */
    start_ticks = host_ticks();
    start_time = fixed_clock ? 0x100000000ll + port_online_seed % 0x1000000 * 1000ll : (host_local_time() - 946684800ll) * TICKS_PER_SECOND;
}

/* mmu.c is left out: page tables. Only the car table was mapped with it (game.c). */
u32 mmu_initialized;
void mmu_init(void) {}

/* ---- auxiliary memory: the console's 16 MB, and 48 more for the file cache (game.c) ---- */
u8 port_aram[0x4000000] __attribute__((aligned(32)));
const u32 port_aram_size = sizeof port_aram;
static u32 aram_free = 0x4000, aram_blocks[64], aram_count;
static ARCallback aram_callback;
u32 ARInit(u32 *stack, u32 count) { return 0x4000; }
u32 ARAlloc(u32 size) { u32 at = aram_free; aram_blocks[aram_count++] = size; aram_free += size; return at; }
u32 ARFree(u32 *size) { aram_free -= aram_blocks[--aram_count]; if (size) *size = aram_blocks[aram_count]; return aram_free; }
ARCallback ARRegisterDMACallback(ARCallback c) { ARCallback old = aram_callback; aram_callback = c; return old; }
u32 ARGetDMAStatus(void) { port_poll(); return 0; }
static void aram_done(void *unused, s32 result) { if (aram_callback) aram_callback(); }
void ARStartDMA(u32 type, uintptr_t memory, u32 at, u32 size) {
    if (at > sizeof port_aram || size > sizeof port_aram - at) OSPanic(__FILE__, __LINE__, "ARAM %x + %x", at, size);
    if (type == 0) memcpy(port_aram + at, (void *)memory, size);
    else memcpy((void *)memory, port_aram + at, size);
    port_finish(aram_done, NULL, 0);
}


/* ---- messages ---- */
void OSVReport(const char *format, va_list list) { vprintf(format, list); }
void OSReport(const char *format, ...) {
    va_list list;
    va_start(list, format);
    vprintf(format, list);
    va_end(list);
}
void OSPanic(const char *file, int line, const char *format, ...) {
    va_list list;
    fflush(stdout);
    va_start(list, format);
    fprintf(stderr, "PANIC %s:%d: ", file, line);
    vfprintf(stderr, format, list);
    fputc('\n', stderr);
    va_end(list);
    abort();
}

/* ---- caches: the locked cache really copies, and a flush tells the graphics layer that a texture may be new ---- */
void LCEnable(void) {}
void LCQueueWait(u32 length) {}
void LCStoreBlocks(void *to, void *from, u32 blocks) { memcpy(to, from, (blocks ? blocks : 128) * 32); }
void DCFlushRange(void *p, u32 size) { port_flushed(p, size); }
void DCStoreRange(void *p, u32 size) { port_flushed(p, size); }
void DCFlushRangeNoSync(void *p, u32 size) { port_flushed(p, size); }
void DCInvalidateRange(void *p, u32 size) {}
void LCLoadBlocks(void *to, void *from, u32 blocks) { memcpy(to, from, (blocks ? blocks : 128) * 32); }
void mmu_set_write_protect(uintptr_t start, u32 size, u32 protect) {}
void OSRegisterVersion(const char *text) {}

void OSTicksToCalendarTime(OSTime ticks, OSCalendarTime *out) {
    time_t seconds = ticks / TICKS_PER_SECOND + 946684800ll;
    u32 micro = ticks % TICKS_PER_SECOND * 1000000 / TICKS_PER_SECOND;
    const struct tm *p = gmtime(&seconds);
    struct tm t = p ? *p : (struct tm){0};
    *out = (OSCalendarTime){t.tm_sec, t.tm_min, t.tm_hour, t.tm_mday, t.tm_mon, t.tm_year + 1900, t.tm_wday, t.tm_yday, micro / 1000, micro % 1000};
}
