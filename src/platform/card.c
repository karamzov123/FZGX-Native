/* Memory cards. A card is a folder with one .gci file per saved file, as Dolphin keeps them: a directory entry of 0x40
 * bytes and the blocks, all in the console's byte order. In memory the blocks are in the host's order, which is how the
 * game reads and writes them, so a file is turned around when it comes from the disk and when it goes there. The game's
 * checksum covers bytes, and is made again each time; a wrong one stays wrong.
 *
 * Everything here is done at once, so nothing is ever busy, and the game passes no callbacks. */
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "game/car_id.h"
#include "game/replay_state.h"
#include "types.h"
#include "dolphin/card.h"
#include "dolphin/card/CARDPriv.h"
#include "port.h"

#define BLOCK 0x2000
#define BLOCKS 2043             /* of the largest card */
#define FILES 127
#define HEADER 0x2060           /* the game's own header: checksum, type, texts, pictures */

typedef struct File {
    CARDDir entry;
    u8 *data;
    char path[1024];
} File;

static struct Card {
    char folder[768];
    File files[FILES];
    s32 result, moved;
} cards[2];

extern u16 memcard_calc_crc16(u8 *data, s32 length);

/* ---- byte order ---- */
/* Turns numbers around in place: "2h" two of 2 bytes, "w" one of 4, "d" one of 8, "3x" three bytes that stay. */
static u8 *turn(u8 *p, const char *layout) {
    while (*layout) {
        int n = 0, size, i;
        while (*layout >= '0' && *layout <= '9') n = n * 10 + *layout++ - '0';
        if (!n) n = 1;
        size = *layout == 'h' ? 2 : *layout == 'w' ? 4 : *layout == 'd' ? 8 : 1;
        layout++;
        for (; n; n--, p += size)
            for (i = 0; i < size / 2; i++) {
                u8 b = p[i];
                p[i] = p[size - 1 - i];
                p[size - 1 - i] = b;
            }
    }
    return p;
}

static u8 *turn_each(u8 *p, int count, const char *layout) {
    while (count--) p = turn(p, layout);
    return p;
}

static u32 word(const u8 *p, BOOL console) {
    u32 v;
    memcpy(&v, p, 4);
    return console ? __builtin_bswap32(v) : v;
}

/* game_progress_scramble and game_progress_unscramble: the same bytes again undo it. */
static void scramble(u8 *p, u32 key) {
    u32 seed = key ^ 0xcae87fb5, i;
    for (i = 0; i < 0x5360; i++) {
        if (i >= 0x60 && i < 0x64) continue;
        seed = seed * 0x676a4b6b + 0x33cb;
        p[i] ^= (seed >> 16 & 0x7fff) % 255 + 1;
    }
}

/* SaveData (game/save_data.h) with the scrambled GameProgress (game/game_progress.h) in it */
static void turn_save(u8 *save, BOOL console) {
    u8 *progress = save + 0x1C0, *p;
    u32 key = word(progress + 0x60, console);
    int i;
    turn(save, "h4xh");
    turn_each(save + 0x50, 12, "4h5w");
    turn(save + 0x1A0, "h");
    turn(save + 0x5520, "h");
    turn_each(turn(save + 0x55C2, "w10x"), 4, "2h28x");
    scramble(progress, key);
    p = turn(progress, "6d24x3dw");
    for (i = 0; i < 3; i++) p = turn_each(turn(p, "4h"), 10, "2xh");
    p = turn(p, "w");
    for (i = 0; i < 48; i++) p = turn(turn_each(p, 11, "2w16xh6x"), "h30x");
    turn(p, "8w");
    turn(progress + 0x4B66, "41h");
    scramble(progress, key);
}

/* The contents of one of the game's files; `console` says in which order they are now. */
static void turn_contents(u8 *file, u32 size, BOOL console) {
    u8 *data = file + HEADER;
    int i;
    if (file[2] == 1 && size >= HEADER + 0x59E0) turn_save(data, console);
    if (file[2] == 2 && size >= HEADER + 0x3EA8) turn_each(turn(data, "24xh2x2w2xh"), 1000, "4x2h2w");  /* GhostData */
    if (file[2] == 3 && size >= HEADER + 0x20700)
        for (i = 0; i < 4; i++)                                                                         /* MachineRecord */
            data = turn(turn_each(turn(data, "w28x"), 4, "h2xw3h2x2w16x8w8216x"), "8xw4xw4xw4x");
    /* 4, emblems, are pixels; 5, replays, are written byte by byte */
}

/* A file between the disk and memory. `serial`: what the game's own file has to name as its card, when it comes from the disk. */
static void convert(u8 *file, u32 size, BOOL console, const u64 *serial) {
    u16 stored, now = memcard_calc_crc16(file + 2, size - 2);
    BOOL right;
    memcpy(&stored, file, 2);
    if (console) stored = __builtin_bswap16(stored);
    right = stored == now;
    turn_contents(file, size, console);
    if (serial && right && file[2] == 1) {
        static const u16 place[4] = {0x1A0, 0x5520, 0, 6};
        int i;
        for (i = 0; i < 4; i++) {
            u16 part = (u16)(*serial >> 16 * i);
            memcpy(file + HEADER + place[i], &part, 2);
        }
    }
    now = memcard_calc_crc16(file + 2, size - 2);
    if (!right) now = ~now;
    if (!console) now = __builtin_bswap16(now);
    memcpy(file, &now, 2);
}

/* ---- what a file may hold ---- */
/* The game takes a file's kind and size from its name, and trusts what is in it. People share these files, so a file has
 * to be what its name says before the game sees it. */
static BOOL hex_size(const char *digits, int count, u32 *size) {
    int i;
    for (*size = i = 0; i < count; i++) {
        char c = digits[i];
        if (c >= '0' && c <= '9') *size = *size << 4 | (c - '0');
        else if (c >= 'A' && c <= 'F') *size = *size << 4 | (c - 'A' + 10);
        else return FALSE;
    }
    return TRUE;
}

/* As replay_mode_read_replay and replay_mode_read_replay_events read it. The game has room for four players, who are the
 * first racers, four events and REPLAY_INPUT_MAX inputs, and does not look where the file ends. */
static BOOL replay_is_sound(const u8 *data, u32 size) {
    u64 at = 8, end = size * 8ull;
    u32 version, racers, events, inputs, place, taken = 0, humans = 0, i;
#define BITS(count) ({ u32 v = 0; int n; for (n = 0; n < (count); n++, at++) v = v << 1 | (at < end && data[at >> 3] >> (at & 7) & 1); v; })
    if (size > 0x8C000) return FALSE;                   /* the game's buffer */
    version = BITS(7);
    at += 6 + 32 + 32;
    racers = BITS(5);
    at += 3 + 2 + 1 + 7;
    if (version < 3 || racers < 1 || racers > 30) return FALSE;     /* the USA game writes version 5 */
    for (i = 0; i < racers; i++) {
        u32 human = BITS(1);
        if (BITS(6) >= CAR_PLAYER_MADE + 4) return FALSE;
        place = BITS(5);                                /* on the grid: each once */
        if (place >= racers || taken >> place & 1) return FALSE;
        taken |= 1u << place;
        at += 7;
        if (!human) continue;
        if (i >= 4) return FALSE;
        humans++;
        at += 2;
        if (BITS(1)) at += 0x81C0 * 8;                  /* a MachineRecord */
    }
    at += humans * (version >= 4 ? 3 : 2) + (version >= 5 ? 20 : 0);
    events = BITS(8);
    if (events > 4) return FALSE;
    while (events--) {
        at += 14 + 14 + 4;
        if (BITS(5) >= racers || BITS(5) >= racers) return FALSE;
        at += 3 * 5 + (humans + 1) * 6 * 32;
    }
    inputs = BITS(14) + 1;
    if (inputs > REPLAY_INPUT_MAX) return FALSE;
    at += inputs * 54;
#undef BITS
    return at <= end;
}

static BOOL is_sound(const char *name, const u8 *file, u32 size) {
    u32 room = size - HEADER, inside;
    if (name[31]) return FALSE;
    if (strncmp(name, "f_zero.", 7) == 0) return file[2] == 1 && room >= 0x59E0;
    if (strncmp(name, "fzg", 3) == 0) return file[2] == 2 && room >= 0x3EA8 && (file[HEADER + 0x18] | file[HEADER + 0x19] << 8) <= 1000;
    if (strncmp(name, "fzc", 3) == 0) return file[2] == 3 && room >= 0x20700;
    if (strncmp(name, "fze", 3) == 0) return file[2] == 4 && hex_size(name + 3, 5, &inside) && inside == 0x2000 && inside <= room;
    if (strncmp(name, "fzr", 3) == 0) return file[2] == 5 && hex_size(name + 3, 8, &inside) && inside <= room && replay_is_sound(file + HEADER, inside);
    return TRUE;                                        /* the game opens no others */
}

/* ---- the folder ---- */
static u32 size_of(const File *f) { return f->entry.length * BLOCK; }
static u64 serial_of(s32 chan) { return 0x465A47582D504330ull + chan; }

static void make_folders(char *path) {
    char *p;
    for (p = path + 1; *p; p++)
        if (*p == '/') {
            *p = 0;
            mkdir(path, 0777);
            *p = '/';
        }
    mkdir(path, 0777);
}

/* Slot A always has a card; slot B when its folder exists. Tests without a picture have cards only if they name a place. */
static BOOL inserted(s32 chan) {
    struct Card *card;
    struct stat info;
    if (chan < 0 || chan > 1) return FALSE;
    card = &cards[chan];
    if (!card->folder[0]) {
        const char *place = getenv("FZGX_SAVES"), *home = getenv("XDG_DATA_HOME");
        const char *slot = chan ? "card_b" : "card_a";
        if (place) snprintf(card->folder, sizeof card->folder, "%s/%s", place, slot);
        else if (getenv("FZGX_HEADLESS")) return FALSE;
        else if (home && *home) snprintf(card->folder, sizeof card->folder, "%s/fzgx/%s", home, slot);
        else if ((home = getenv("HOME"))) snprintf(card->folder, sizeof card->folder, "%s/.local/share/fzgx/%s", home, slot);
        else return FALSE;
        if (chan == 0) make_folders(card->folder);
    }
    return stat(card->folder, &info) == 0 && S_ISDIR(info.st_mode);
}

static void name_path(struct Card *card, File *f) {
    static const char plain[] = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._- ";
    int n = snprintf(f->path, sizeof f->path, "%s/8P-GFZE-", card->folder), i;
    for (i = 0; i < 32 && f->entry.fileName[i]; i++) {
        u8 c = f->entry.fileName[i];
        n += snprintf(f->path + n, sizeof f->path - n, strchr(plain, c) ? "%c" : "__%02x__", c);
    }
    snprintf(f->path + n, sizeof f->path - n, ".gci");
    for (i = 1; access(f->path, F_OK) == 0; i++)        /* a file that was not taken in stays as it is */
        snprintf(f->path + n, sizeof f->path - n, "-%d.gci", i);
}

/* The old file stays until the new one is complete. */
static s32 store(File *f) {
    char temporary[sizeof f->path + 8];
    CARDDir entry = f->entry;
    u32 size = size_of(f);
    u8 *copy = malloc(size);
    FILE *out;
    BOOL done;
    if (!copy) return CARD_RESULT_IOERROR;
    memcpy(copy, f->data, size);
    convert(copy, size, FALSE, NULL);
    turn((u8 *)&entry, "40x2w2h2x2h2xw");
    snprintf(temporary, sizeof temporary, "%s.new", f->path);
    out = fopen(temporary, "wb");
    done = out && fwrite(&entry, sizeof entry, 1, out) == 1 && fwrite(copy, size, 1, out) == 1 && fflush(out) == 0 && fsync(fileno(out)) == 0;
    if (out && fclose(out) != 0) done = FALSE;
    free(copy);
    if (done && rename(temporary, f->path) == 0) return CARD_RESULT_READY;
    fprintf(stderr, "%s: %s\n", f->path, strerror(errno));
    if (out) unlink(temporary);
    return CARD_RESULT_IOERROR;
}

static File *find(s32 chan, const char *name) {
    int i;
    for (i = 0; i < FILES; i++) {
        File *f = &cards[chan].files[i];
        if (f->data && strncmp((char *)f->entry.fileName, name, 32) == 0) return f;
    }
    return NULL;
}

static void load(struct Card *card, const char *name, const u64 *serial) {
    File *f = card->files;
    CARDDir entry;
    char path[sizeof f->path];
    struct stat info;
    FILE *in;
    const char *end = strrchr(name, '.');
    if (!end || strcmp(end, ".gci") != 0) return;
    if (snprintf(path, sizeof path, "%s/%s", card->folder, name) >= (int)sizeof path) return;
    in = fopen(path, "rb");
    if (!in) return;
    if (fread(&entry, sizeof entry, 1, in) == 1 && memcmp(entry.gameName, "GFZE8P", 6) == 0) {
        turn((u8 *)&entry, "40x2w2h2x2h2xw");
        while (f < card->files + FILES && f->data) f++;
        if (f < card->files + FILES && entry.length >= 2 && entry.length <= BLOCKS && fstat(fileno(in), &info) == 0 &&
            info.st_size == (off_t)sizeof entry + entry.length * BLOCK && (f->data = malloc(entry.length * BLOCK))) {
            f->entry = entry;
            strcpy(f->path, path);
            if (fread(f->data, size_of(f), 1, in) == 1) {
                convert(f->data, size_of(f), TRUE, serial);
                if (!is_sound((char *)entry.fileName, f->data, size_of(f)) || find(card - cards, (char *)entry.fileName) != f) {
                    fprintf(stderr, "%s: left out, its contents do not fit its name\n", path);
                    free(f->data);
                    f->data = NULL;
                }
            } else {
                free(f->data);
                f->data = NULL;
            }
        } else fprintf(stderr, "%s: not a whole .gci file\n", path);
    }
    fclose(in);
}

/* ---- what the game calls ---- */
static s32 end(s32 chan, s32 result) {
    if (chan >= 0 && chan <= 1) cards[chan].result = result;
    return result;
}

static File *numbered(s32 chan, s32 number) {
    return number >= 0 && number < FILES && cards[chan].files[number].data ? &cards[chan].files[number] : NULL;
}

void CARDInit(void) {}
s32 CARDSetDiskID(s32 chan, const DVDDiskID *id) { return CARD_RESULT_READY; }
s32 CARDGetResultCode(s32 chan) { return inserted(chan) ? cards[chan].result : CARD_RESULT_NOCARD; }
s32 CARDGetXferredBytes(s32 chan) { return cards[chan].moved; }
s32 CARDCheck(s32 chan) { return end(chan, inserted(chan) ? CARD_RESULT_READY : CARD_RESULT_NOCARD); }
s32 CARDCheckAsync(s32 chan, CARDCallback callback) { return CARDCheck(chan); }
s32 CARDClose(CARDFileInfo *info) { return end(info->chan, CARD_RESULT_READY); }

s32 CARDProbeEx(s32 chan, s32 *megabits, s32 *sector) {
    if (!inserted(chan)) return CARD_RESULT_NOCARD;
    if (megabits) *megabits = 128;
    if (sector) *sector = BLOCK;
    return CARD_RESULT_READY;
}

s32 CARDGetSerialNo(s32 chan, u64 *serial) {
    if (!inserted(chan)) return CARD_RESULT_NOCARD;
    *serial = serial_of(chan);
    return CARD_RESULT_READY;
}

s32 CARDUnmount(s32 chan) {
    int i;
    if (!inserted(chan)) return CARD_RESULT_NOCARD;
    for (i = 0; i < FILES; i++) {
        free(cards[chan].files[i].data);
        cards[chan].files[i].data = NULL;
    }
    return end(chan, CARD_RESULT_READY);
}

s32 CARDMount(s32 chan, void *work, CARDCallback detached) {
    u64 serial = serial_of(chan);
    struct dirent **names;
    int count, i;
    if (CARDUnmount(chan) < 0) return end(chan, CARD_RESULT_NOCARD);
    count = scandir(cards[chan].folder, &names, NULL, alphasort);
    if (count < 0) return end(chan, CARD_RESULT_IOERROR);
    for (i = 0; i < count; i++) {
        load(&cards[chan], names[i]->d_name, &serial);
        free(names[i]);
    }
    free(names);
    return end(chan, CARD_RESULT_READY);
}
s32 CARDMountAsync(s32 chan, void *work, CARDCallback detached, CARDCallback attached) { return CARDMount(chan, work, detached); }

s32 CARDFreeBlocks(s32 chan, s32 *bytes, s32 *files) {
    int i, used = 0, count = 0;
    if (!inserted(chan)) return end(chan, CARD_RESULT_NOCARD);
    for (i = 0; i < FILES; i++)
        if (cards[chan].files[i].data) {
            used += cards[chan].files[i].entry.length;
            count++;
        }
    if (bytes) *bytes = used < BLOCKS ? (BLOCKS - used) * BLOCK : 0;
    if (files) *files = FILES - count;
    return end(chan, CARD_RESULT_READY);
}

s32 CARDOpen(s32 chan, const char *name, CARDFileInfo *info) {
    File *f;
    if (!inserted(chan)) return end(chan, CARD_RESULT_NOCARD);
    f = find(chan, name);
    if (!f) return end(chan, CARD_RESULT_NOFILE);
    memset(info, 0, sizeof *info);
    info->chan = chan;
    info->fileNo = f - cards[chan].files;
    info->length = size_of(f);
    info->iBlock = f->entry.startBlock;
    return end(chan, CARD_RESULT_READY);
}

s32 CARDCreateAsync(s32 chan, const char *name, u32 size, CARDFileInfo *info, CARDCallback callback) {
    File *f;
    s32 bytes, files, i, result;
    if (CARDFreeBlocks(chan, &bytes, &files) < 0) return CARD_RESULT_NOCARD;
    if (strlen(name) > 32) return end(chan, CARD_RESULT_NAMETOOLONG);
    if (size == 0 || size % BLOCK) return end(chan, CARD_RESULT_FATAL_ERROR);
    if (find(chan, name)) return end(chan, CARD_RESULT_EXIST);
    if (files == 0) return end(chan, CARD_RESULT_NOENT);
    if (size > (u32)bytes) return end(chan, CARD_RESULT_INSSPACE);
    for (i = 0; cards[chan].files[i].data; i++) {}
    f = &cards[chan].files[i];
    f->data = calloc(1, size);
    if (!f->data) return end(chan, CARD_RESULT_IOERROR);
    memset(&f->entry, 0xFF, sizeof f->entry);
    memcpy(f->entry.gameName, "GFZE", 4);
    memcpy(f->entry.company, "8P", 2);
    memset(f->entry.fileName, 0, 32);
    memcpy(f->entry.fileName, name, strlen(name));
    f->entry.bannerFormat = 0;
    f->entry.time = OSGetTime() / TICKS_PER_SECOND;
    f->entry.iconFormat = f->entry.iconSpeed = 0;
    f->entry.permission = 4;
    f->entry.copyTimes = 0;
    f->entry.startBlock = 5;
    f->entry.length = size / BLOCK;
    name_path(&cards[chan], f);
    result = store(f);
    if (result < 0) {
        free(f->data);
        f->data = NULL;
        return end(chan, result);
    }
    return CARDOpen(chan, name, info);
}

static s32 delete(s32 chan, File *f) {
    if (!inserted(chan)) return end(chan, CARD_RESULT_NOCARD);
    if (!f) return end(chan, CARD_RESULT_NOFILE);
    if (unlink(f->path) != 0 && errno != ENOENT) return end(chan, CARD_RESULT_IOERROR);
    free(f->data);
    f->data = NULL;
    return end(chan, CARD_RESULT_READY);
}
s32 CARDDeleteAsync(s32 chan, const char *name, CARDCallback callback) { return delete(chan, inserted(chan) ? find(chan, name) : NULL); }
s32 CARDDelete(u32 chan, void *name) { return CARDDeleteAsync(chan, name, NULL); }
s32 CARDFastDeleteAsync(s32 chan, s32 number, CARDCallback callback) { return delete(chan, inserted(chan) ? numbered(chan, number) : NULL); }

/* The game formats a card that is broken, which a folder never is. */
s32 CARDFormatAsync(s32 chan, CARDCallback callback) { return end(chan, inserted(chan) ? CARD_RESULT_IOERROR : CARD_RESULT_NOCARD); }

s32 CARDRenameAsync(s32 chan, const char *old, const char *name, CARDCallback callback) {
    File *f;
    CARDDir before;
    char path[sizeof f->path];
    s32 result;
    if (!inserted(chan)) return end(chan, CARD_RESULT_NOCARD);
    if (strlen(name) > 32) return end(chan, CARD_RESULT_NAMETOOLONG);
    f = find(chan, old);
    if (!f) return end(chan, CARD_RESULT_NOFILE);
    if (find(chan, name)) return end(chan, CARD_RESULT_EXIST);
    before = f->entry;
    strcpy(path, f->path);
    memset(f->entry.fileName, 0, 32);
    memcpy(f->entry.fileName, name, strlen(name));
    name_path(&cards[chan], f);
    result = store(f);
    if (result < 0) {
        f->entry = before;
        strcpy(f->path, path);
    } else if (strcmp(path, f->path) != 0) unlink(path);
    return end(chan, result);
}
s32 CARDRename(s32 chan, const char *old, const char *name) { return CARDRenameAsync(chan, old, name, NULL); }

s32 CARDGetStatus(s32 chan, s32 number, CARDStat *stat) {
    File *f;
    if (!inserted(chan)) return end(chan, CARD_RESULT_NOCARD);
    if (number < 0 || number >= FILES) return end(chan, CARD_RESULT_FATAL_ERROR);
    f = numbered(chan, number);
    if (!f) return end(chan, CARD_RESULT_NOFILE);
    memset(stat, 0, sizeof *stat);          /* the places of the pictures too: the game does not ask for them */
    memcpy(stat->fileName, f->entry.fileName, 32);
    memcpy(stat->gameName, f->entry.gameName, 4);
    memcpy(stat->company, f->entry.company, 2);
    stat->length = size_of(f);
    stat->time = f->entry.time;
    stat->bannerFormat = f->entry.bannerFormat;
    stat->iconAddr = f->entry.iconAddr;
    stat->iconFormat = f->entry.iconFormat;
    stat->iconSpeed = f->entry.iconSpeed;
    stat->commentAddr = f->entry.commentAddr;
    return end(chan, CARD_RESULT_READY);
}

s32 CARDSetStatusAsync(s32 chan, s32 number, CARDStat *stat, CARDCallback callback) {
    File *f;
    if (!inserted(chan)) return end(chan, CARD_RESULT_NOCARD);
    f = numbered(chan, number);
    if (!f) return end(chan, CARD_RESULT_NOFILE);
    f->entry.bannerFormat = stat->bannerFormat;
    f->entry.iconAddr = stat->iconAddr;
    f->entry.iconFormat = stat->iconFormat;
    f->entry.iconSpeed = stat->iconSpeed;
    f->entry.commentAddr = stat->commentAddr;
    f->entry.time = OSGetTime() / TICKS_PER_SECOND;
    return end(chan, store(f));
}

s32 CARDSetAttributesAsync(s32 chan, s32 number, u8 attributes, CARDCallback callback) {
    File *f;
    if (!inserted(chan)) return end(chan, CARD_RESULT_NOCARD);
    f = numbered(chan, number);
    if (!f) return end(chan, CARD_RESULT_NOFILE);
    f->entry.permission = attributes;
    return end(chan, store(f));
}

static File *part(CARDFileInfo *info, s32 length, s32 offset) {
    File *f = numbered(info->chan, info->fileNo);
    return f && offset >= 0 && length >= 0 && (u64)offset + length <= size_of(f) ? f : NULL;
}

s32 CARDReadAsync(CARDFileInfo *info, void *buffer, s32 length, s32 offset, CARDCallback callback) {
    File *f;
    if (!inserted(info->chan)) return end(info->chan, CARD_RESULT_NOCARD);
    f = part(info, length, offset);
    if (!f) return end(info->chan, CARD_RESULT_FATAL_ERROR);
    memcpy(buffer, f->data + offset, length);
    cards[info->chan].moved += length;
    return end(info->chan, CARD_RESULT_READY);
}

s32 CARDWriteAsync(CARDFileInfo *info, const void *buffer, s32 length, s32 offset, CARDCallback callback) {
    File *f;
    if (!inserted(info->chan)) return end(info->chan, CARD_RESULT_NOCARD);
    f = part(info, length, offset);
    if (!f || length % BLOCK || offset % BLOCK) return end(info->chan, CARD_RESULT_FATAL_ERROR);
    memcpy(f->data + offset, buffer, length);
    f->entry.time = OSGetTime() / TICKS_PER_SECOND;
    cards[info->chan].moved += length;
    return end(info->chan, store(f));
}
