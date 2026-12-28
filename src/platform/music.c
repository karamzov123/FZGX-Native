/* The game's renderer of streamed music (ax_rna.c), and what the mixer has to know of it.
 *
 * Music plays from a ring of 4096 samples, 128 ms. The game's music thread fills it, half a ring at a time, from positions it only knows
 * within one lap. When the program stands still for longer than what is left in the ring, on the console a matter of a broken disc
 * drive, the voice would play old music and the two would be a lap apart: from then on the thread writes where the voice plays, and
 * the music stays garbled until it ends. So here a voice waits for the thread. */
#include "../../extern/fzgx/src/dol/adx/ax_rna.c"
#include "minmax.h"

int port_music_waited;      /* steps that music was held back, for FZGX_TRACE_SOUND */

int port_is_music_voice(u32 index) {
    int i, k;
    for (i = 0; i < 16; i++) {
        const AXRNAHandle *h = &axrna_obj[i];
        if (h->used != 1) continue;
        for (k = 0; k < h->num_channels; k++)
            if (h->voices[k] && h->voices[k]->index == index) return TRUE;
    }
    return FALSE;
}

/* Whether the music that this voice belongs to has less in the ring than one step of the mixer takes. `voices` are the mixer's. */
int port_music_waits(const AXPB *voices, u32 index) {
    int i, k;
    for (i = 0; i < 16; i++) {
        const AXRNAHandle *h = &axrna_obj[i];
        BOOL mine = FALSE, dry = FALSE;
        if (h->used != 1 || !(h->switches & 2)) continue;
        /* behind the end of the music the thread fills the ring with silence once, and waits until all of it was played */
        if (!(h->switches & 1) && h->flash_position >= h->buffer_size) continue;
        for (k = 0; k < h->num_channels; k++) {
            const AXPB *p;
            s32 step, played, ready;
            if (h->voices[k] == NULL) continue;
            p = &voices[h->voices[k]->index];
            if (h->voices[k]->index == index) mine = TRUE;
            step = (s32)((((u32)p->src.ratioHi << 16 | p->src.ratioLo) * 160ull) >> 16) + 2;
            played = (s32)(((u32)p->addr.currentAddressHi << 16 | p->addr.currentAddressLo) - h->aram_addresses[k]) - MAX(h->play_position, 0);
            if (played < 0) played += h->buffer_size;
            ready = (s32)(h->buffers[k]->interface->get_num_data(h->buffers[k], 1) >> 1) - played;
            if (ready <= step) dry = TRUE;
        }
        if (mine) return port_music_waited += dry, dry;
    }
    return FALSE;
}
