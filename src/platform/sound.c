/* The sound processor. The game's own AX library (src/dol/ax) runs as on the console: every 5 ms it leaves a list of commands and
 * 64 voice blocks in memory. This file does what the program on the console's DSP did with them: decode, resample and mix 160
 * stereo samples at 32 kHz. It replaces AXOut.c, which talked to that DSP.
 * Addresses in the list are 32 bits wide, which is enough here: the executable and the arena lie below 4 GB. */
#include "port.h"
#include "version.h"
#include "minmax.h"
#include <string.h>
#include "dolphin/ax.h"
#include "dol/sound_mode.h"
#include "sasnd/sasnd.h"

enum { SAMPLES = 160, MS = 32 };
typedef struct Bus { s32 l[SAMPLES], r[SAMPLES], s[SAMPLES]; } Bus;     /* the layout of the library's effect buffers */

extern u8 port_aram[];
extern const u32 port_aram_size;
void port_sound_out(const s16 *samples, int count);      /* gx_bridge.cpp */

static Bus bus[3];      /* dry, effect A, effect B */
static s32 surround[SAMPLES];
static s16 output[2][SAMPLES * 2];
static int frame, started;
static void (*frame_callback)(void);

static inline s32 clamp16(s32 v) { return v < -32768 ? -32768 : v > 32767 ? 32767 : v; }
static inline u32 pair(u16 hi, u16 lo) { return (u32)hi << 16 | lo; }
static inline void *address_at(const u16 *p) { return (void *)(uintptr_t)pair(p[0], p[1]); }
static inline u8 aram_byte(u32 at) { return at < port_aram_size ? port_aram[at] : 0; }

/* ---- one voice ---- */
enum { ADPCM = 0, PCM16 = 10, PCM8 = 25 };

/* The next sample at the source's own rate; stops or loops the voice behind its last one. */
static s32 next_sample(AXPB *p) {
    u32 at = pair(p->addr.currentAddressHi, p->addr.currentAddressLo), end = pair(p->addr.endAddressHi, p->addr.endAddressLo);
    s32 value = 0;
    if (!p->state) return 0;
    switch (p->addr.format) {
    case ADPCM: {       /* addresses count half bytes; each 8 bytes start with one that holds predictor and scale */
        s32 nibble;
        s64 sum;
        const u16 *a;
        if ((at & 15) == 0) p->adpcm.pred_scale = aram_byte(at >> 1), at += 2;
        nibble = at & 1 ? aram_byte(at >> 1) & 15 : aram_byte(at >> 1) >> 4;
        nibble = (nibble ^ 8) - 8;
        a = p->adpcm.a[p->adpcm.pred_scale >> 4 & 7];
        sum = (s64)(nibble * (1 << (p->adpcm.pred_scale & 15))) * 2048 + (s64)(s16)a[0] * (s16)p->adpcm.yn1 + (s64)(s16)a[1] * (s16)p->adpcm.yn2 + 1024;
        value = clamp16((s32)(sum >> 11));
        break;
    }
    case PCM16:         /* addresses count samples */
        value = at < port_aram_size / 2 ? ((s16 *)port_aram)[at] * (s16)p->adpcm.gain >> 11 : 0;
        break;
    case PCM8:
        value = (s8)aram_byte(at) * (s16)p->adpcm.gain;
        break;
    }
    value = clamp16(value);
    p->adpcm.yn2 = p->adpcm.yn1;
    p->adpcm.yn1 = value;
    if (at++ == end) {
        if (p->addr.loopFlag) {
            at = pair(p->addr.loopAddressHi, p->addr.loopAddressLo);
            if (p->addr.format == ADPCM) {
                p->adpcm.pred_scale = p->adpcmLoop.loop_pred_scale;
                if (p->type == 0) p->adpcm.yn1 = p->adpcmLoop.loop_yn1, p->adpcm.yn2 = p->adpcmLoop.loop_yn2;
            }
        } else p->state = 0;
    }
    p->addr.currentAddressHi = at >> 16;
    p->addr.currentAddressLo = at;
    return value;
}

/* The next sample at 32 kHz. The console's four-tap filters are tables in its DSP's ROM; a cubic curve stands in for them. */
static s32 resampled(AXPB *p) {
    s16 *h = (s16 *)p->src.last_samples;
    s32 position, t;
    if (p->srcSelect == 2) return next_sample(p);
    position = p->src.currentAddressFrac + pair(p->src.ratioHi, p->src.ratioLo);
    for (; position >= 0x10000; position -= 0x10000) h[0] = h[1], h[1] = h[2], h[2] = h[3], h[3] = next_sample(p);
    p->src.currentAddressFrac = position;
    t = position >> 1;
    if (p->srcSelect == 1) return h[2] + ((h[3] - h[2]) * t >> 15);
    {
        f32 x = t / 32768.0f, a = h[0], b = h[1], c = h[2], d = h[3];
        return clamp16((s32)(b + 0.5f * x * (c - a + x * (2 * a - 5 * b + 4 * c - d + x * (3 * (b - c) + d - a)))));
    }
}

/* Adds a voice's samples to one side of a bus. The result of the last sample goes to `last`: when a voice is cut off, the library
 * lets that value fade out (the dpop fields) so that nothing clicks. */
static void add(s32 *to, const s16 *from, int count, u16 *volume, u16 step, int ramp, s16 *last) {
    int i;
    u16 v = *volume;
    for (i = 0; i < count; i++) {
        to[i] += from[i] * v >> 15;
        if (ramp) v += step;
    }
    *last = clamp16(from[count - 1] * v >> 15);
    *volume = v;
}

/* Moves a side of the voice back in time by up to 32 samples: the distance between two ears. */
static void delayed(s16 *to, const s16 *from, const s16 *before, int count, int shift) {
    int i;
    for (i = 0; i < count; i++) to[i] = i >= shift ? from[i - shift] : before[32 + i - shift];
}

int port_music_waits(const AXPB *voices, u32 index);     /* music.c */
int port_is_music_voice(u32 index);                      /* music.c */
static s32 s_music_gain = 32768, s_sfx_gain = 32768;
void port_sound_mix_volume(float music, float sfx) {
    s_music_gain = (s32)(music * 32768.0f + 0.5f);
    s_sfx_gain = (s32)(sfx * 32768.0f + 0.5f);
}

static void mix_voice(AXPB *p, u32 index) {
    const s32 gain = port_is_music_voice(index) ? s_music_gain : s_sfx_gain;
    const u16 *update = address_at(&p->update.dataHi);
    const u16 *n = p->update.updNum;
    int ms, i;
    if (p->state != 1 && !(n[0] | n[1] | n[2] | n[3] | n[4])) return;
    for (ms = 0; ms < SAMPLES / MS; ms++) {
        s16 mono[MS], left[MS], right[MS];
        const s16 *l = mono, *r = mono;
        const int at = ms * MS;
        const u16 c = p->mixerCtrl;
        AXPBMIX *m = &p->mix;
        for (i = 0; i < p->update.updNum[ms]; i++, update += 2)
            if (update[0] < sizeof *p / 2) ((u16 *)p)[update[0]] = update[1];
        if (p->state != 1) continue;
        for (i = 0; i < MS; i++) {
            s32 sample = resampled(p) * p->ve.currentVolume >> 15;
            mono[i] = clamp16(sample * gain >> 15);
            p->ve.currentVolume += p->ve.currentDelta;
        }
#if VERSION == VERSION_PAL
        if (p->lpf.on) {        /* low-pass filter */
            s16 y = p->lpf.yn1;
            for (i = 0; i < MS; i++) mono[i] = y = clamp16((mono[i] * p->lpf.a0 + y * p->lpf.b0) >> 15);
            p->lpf.yn1 = y;
        }
#endif
        if (p->itd.flag) {
            s16 *before = address_at(&p->itd.bufferHi);
            delayed(left, mono, before, MS, MIN(p->itd.shiftL, 32));
            delayed(right, mono, before, MS, MIN(p->itd.shiftR, 32));
            memcpy(before, mono, sizeof mono);
            p->itd.shiftL += (p->itd.shiftL < p->itd.targetShiftL) - (p->itd.shiftL > p->itd.targetShiftL);
            p->itd.shiftR += (p->itd.shiftR < p->itd.targetShiftR) - (p->itd.shiftR > p->itd.targetShiftR);
            l = left, r = right;
        }
        /* the bits of mixerCtrl are those of mix.c */
        if (c & 0x0001) add(bus[0].l + at, l, MS, &m->vL, m->vDeltaL, c & 0x0008, &p->dpop.aL);
        if (c & 0x0002) add(bus[0].r + at, r, MS, &m->vR, m->vDeltaR, c & 0x0008, &p->dpop.aR);
        if (c & 0x0004) add(bus[0].s + at, mono, MS, &m->vS, m->vDeltaS, c & 0x0008, &p->dpop.aS);
        if (c & 0x0010) add(bus[1].l + at, l, MS, &m->vAuxAL, m->vDeltaAuxAL, c & 0x0040, &p->dpop.aAuxAL);
        if (c & 0x0020) add(bus[1].r + at, r, MS, &m->vAuxAR, m->vDeltaAuxAR, c & 0x0040, &p->dpop.aAuxAR);
        if (c & 0x0080) add(bus[1].s + at, mono, MS, &m->vAuxAS, m->vDeltaAuxAS, c & 0x0100, &p->dpop.aAuxAS);
        if (c & 0x0200) add(bus[2].l + at, l, MS, &m->vAuxBL, m->vDeltaAuxBL, c & 0x0800, &p->dpop.aAuxBL);
        if (c & 0x0400) add(bus[2].r + at, r, MS, &m->vAuxBR, m->vDeltaAuxBR, c & 0x0800, &p->dpop.aAuxBR);
        if (c & 0x1000) add(bus[2].s + at, mono, MS, &m->vAuxBS, m->vDeltaAuxBS, c & 0x2000, &p->dpop.aAuxBS);
    }
}

/* ---- the command list ---- */
static void start_buses(const AXSPB *studio) {
    const u16 *p = (const u16 *)studio;
    int b, side, i;
    for (b = 0; b < 3; b++) {
        s32 *sides[3] = {bus[b].l, bus[b].r, bus[b].s};
        for (side = 0; side < 3; side++, p += 3) {
            s32 value;
            memcpy(&value, p, sizeof value);        /* AXSPB.c stores one word over the two halves */
            for (i = 0; i < SAMPLES; i++, value += (s16)p[2]) sides[side][i] = value;
        }
    }
}

/* Hands a bus to the effect and mixes in what the effect made of an earlier one. */
static void effect(const Bus *in, Bus *to, const Bus *from) {
    int i;
    *to = *in;
    for (i = 0; i < SAMPLES; i++) bus[0].l[i] += from->l[i], bus[0].r[i] += from->r[i], bus[0].s[i] += from->s[i];
}

int port_music_waits(const AXPB *voices, u32 index);     /* music.c */

static void run_list(const u16 *c) {
    int i;
    for (;;) {
        switch (*c++) {
        case 0x00: start_buses(address_at(c)); c += 2; break;
        case 0x02: {
            AXPB *voices = address_at(c);
            u8 waits[AX_MAX_VOICES];        /* before any voice moves: the two sides of the music stay together */
            for (i = 0; i < AX_MAX_VOICES; i++) waits[i] = voices[i].state == 1 && port_music_waits(voices, i);
            for (i = 0; i < AX_MAX_VOICES; i++) if (!waits[i]) mix_voice(&voices[i], i);
            c += 2;
            break;
        }
        case 0x03: break;
        case 0x04: effect(&bus[1], address_at(c), address_at(c + 2)); c += 4; break;
        case 0x05: effect(&bus[2], address_at(c), address_at(c + 2)); c += 4; break;
        case 0x07:      /* the surround channel of the frame before: to both sides, */
        case 0x11: {    /* or with opposite signs, which a surround decoder takes apart again */
            const s32 *s = address_at(c);
            const int sign = c[-1] == 0x11 ? -1 : 1;
            for (i = 0; i < SAMPLES; i++) bus[0].l[i] += s[i] * sign, bus[0].r[i] += s[i];
            c += 2;
            break;
        }
        case 0x10: c += 4; break;       /* Dolby Pro Logic II: its rear channels are missing here */
        case 0x13: c += 12; break;
        case 0x12: c += 4; break;       /* the compressor for loud frames; the samples are clamped instead */
        case 0x0E: {
            s16 *out = address_at(c + 2);
            memcpy(address_at(c), bus[0].s, sizeof bus[0].s);
            for (i = 0; i < SAMPLES; i++) out[2 * i] = clamp16(bus[0].l[i]), out[2 * i + 1] = clamp16(bus[0].r[i]);
            port_sound_out(out, SAMPLES);
            c += 4;
            break;
        }
        case 0x0F: return;
        default: OSPanic(__FILE__, __LINE__, "sound command %x", c[-1]);
        }
    }
}

/* ---- AXOut.c ---- */
#if VERSION == VERSION_PAL
void __AXOutInit(u32 buffers) {
#else
void __AXOutInit(void) {
#endif
    frame_callback = NULL;
    frame = 0;
    __AXNextFrame(surround, output[1]);
    started = 1;
}
void __AXOutQuit(void) { started = 0; frame_callback = NULL; }
#if VERSION == VERSION_PAL
void (*AXRegisterCallback(void (*callback)(void)))(void) { void (*before)(void) = frame_callback; frame_callback = callback; return before; }
#else
void AXRegisterCallback(void (*callback)(void)) { frame_callback = callback; }
#endif

/* Whether the driver's queue of 64 commands is nearly full and a step would empty it. */
extern s8 sound_ax_update_is_enabled;
int port_sound_commands_full(void) {
    return started && frame_callback && sound_ax_update_is_enabled && sndState && sndState->ready == 1 && sndState->inCount >= 48;
}

/* The menu can open before the game has started its sound. */
void sound_se_play_always(u32 se_id);
void port_menu_sound(u32 command) {
    if (sndState && sndState->ready == 1 && sndState->inCount < 48) sound_se_play_always(command);
}

/* Every 5 ms: __AXOutNewFrame. */
void port_sound_frame(void) {
    if (!started) return;
    __AXSyncPBs(0);
    __AXPrintStudio();
    run_list((const u16 *)__AXGetCommandListAddress());
    __AXServiceCallbackStack();
    __AXProcessAux();
    if (frame_callback) frame_callback();
    __AXNextFrame(surround, output[frame]);
    frame ^= 1;
}
