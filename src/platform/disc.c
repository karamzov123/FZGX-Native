/* The disc: the folder that tools/import_disc.py wrote. Compiled with the game's headers. */
#include "host.h"
#include "port.h"
#include "port_region.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include <sys/stat.h>
#ifndef PATH_MAX
#define PATH_MAX 4096
#endif

/* entry numbers count through the folders in order, a folder before what it holds, as on a disc */
typedef struct { char *name; int parent, next, folder; u32 size; char *path; } Entry;
static Entry *entries;
static int entry_count, entry_room, current_folder;
static const char *changed;      /* the folder with the files that mods change, or NULL */
static size_t root_length;

static void add(const char *path, const char *name, int parent) {
    struct stat info;
    int self = entry_count;
    char other[PATH_MAX];
    if (stat(path, &info)) return;
    if (changed && S_ISREG(info.st_mode) && snprintf(other, sizeof other, "%s%s", changed, path + root_length) < (int)sizeof other) {
        struct stat mod;
        if (!stat(other, &mod) && S_ISREG(mod.st_mode)) info = mod, path = other;
    }
    if (self == entry_room) {
        entries = realloc(entries, (entry_room += 1024) * sizeof *entries);
        if (!entries) OSPanic(__FILE__, __LINE__, "out of memory");
    }
    entry_count++;
    entries[self] = (Entry){strdup(name), parent, self + 1, S_ISDIR(info.st_mode), (u32)info.st_size, strdup(path)};
    if (S_ISDIR(info.st_mode)) {
        char **names;
        int i, n = host_list(path, &names);
        for (i = 0; i < n; i++) {
            char child[PATH_MAX];
            if (snprintf(child, sizeof child, "%s/%s", path, names[i]) < (int)sizeof child) add(child, names[i], self);
            free(names[i]);
        }
        if (n >= 0) free(names);
        entries[self].next = entry_count;
    }
}

void DVDInit(void) {
    const char *folder = getenv("FZGX_DISC");
    if (entries) return;
    if (!folder) folder = "disc";
    changed = getenv("FZGX_CHANGED_FILES");
    root_length = strlen(folder);
    add(folder, "", 0);
    if (entry_count < 100) OSPanic(__FILE__, __LINE__, "no game files in \"%s\": run tools/import_disc.py", folder);
}

s32 DVDConvertPathToEntrynum(const char *path) {
    int at = current_folder;
    if (*path == '/') at = 0;
    while (*path) {
        const char *end = path + strcspn(path, "/");
        int length = end - path, i;
        if (length == 2 && !strncmp(path, "..", 2)) at = entries[at].parent;
        else if (length && !(length == 1 && *path == '.')) {
            if (!entries[at].folder) return -1;
            for (i = at + 1; i < entries[at].next; i = entries[i].next)
                if (strlen(entries[i].name) == length && !strncasecmp(entries[i].name, path, length)) break;
            if (i >= entries[at].next) return -1;
            at = i;
        }
        path = *end ? end + 1 : end;
    }
    return at;
}

BOOL DVDFastOpen(s32 entry, DVDFileInfo *file) {
    if (entry < 0 || entry >= entry_count || entries[entry].folder) return FALSE;
    memset(file, 0, sizeof *file);
    file->startAddr = entry;        /* names the file in the functions below */
    file->length = entries[entry].size;
    if (getenv("FZGX_TRACE_DISC")) printf("disc: %s/%s\n", entries[entries[entry].parent].name, entries[entry].name);
    return TRUE;
}
BOOL DVDOpen(const char *path, DVDFileInfo *file) {
    s32 entry = DVDConvertPathToEntrynum(path);
    BOOL found = DVDFastOpen(entry, file);
    if (!found && getenv("FZGX_TRACE_DISC")) printf("disc: %s (not found)\n", path);
    return found;
}
s32 DVDClose(DVDFileInfo *file) { return TRUE; }
BOOL DVDChangeDir(char *path) {
    s32 entry = DVDConvertPathToEntrynum(path);
    if (entry < 0 || !entries[entry].folder) return FALSE;
    current_folder = entry;
    return TRUE;
}
BOOL DVDEntrynumIsDir(s32 entry) { return entries[entry].folder; }

/* The last few files stay open: the game reads music in small pieces. */
static s32 read_file(DVDFileInfo *file, void *to, s32 length, s32 offset) {
    static struct { int entry, handle; } open_files[8];
    static int next;
    int i;
    s64 n;
    if (offset < 0 || length < 0 || offset > file->length || (s64)offset + length >= (s64)file->length + 32)     /* as the SDK */
        OSPanic(__FILE__, __LINE__, "%s: %d bytes at %d of %u", entries[file->startAddr].path, length, offset, file->length);
    for (i = 0; i < 8; i++)
        if (open_files[i].entry == file->startAddr && open_files[i].handle > 0) break;
    if (i == 8) {
        i = next++ % 8;
        if (open_files[i].handle > 0) close(open_files[i].handle);
        open_files[i].entry = file->startAddr;
        open_files[i].handle = host_open(entries[file->startAddr].path);
    }
    n = host_read_at(open_files[i].handle, to, length, offset);
    if (n < 0) OSPanic(__FILE__, __LINE__, "cannot read %s", entries[file->startAddr].path);
    memset((u8 *)to + n, 0, length - n);        /* the game reads whole 32-byte blocks */
    return length;
}
static void read_done(void *argument, s32 result) {
    DVDFileInfo *file = argument;
    file->cb.state = DVD_STATE_END;
    if (file->callback) file->callback(result, file);
}
BOOL DVDReadAsyncPrio(DVDFileInfo *file, void *to, s32 length, s32 offset, DVDCallback callback, s32 priority) {
    s32 n = read_file(file, to, length, offset);
    file->cb.state = DVD_STATE_BUSY;
    file->cb.transferredSize = n;
    file->callback = callback;
    port_finish(read_done, file, n);
    return TRUE;
}
s32 DVDReadPrio(DVDFileInfo *file, void *to, s32 length, s32 offset, s32 priority) { return read_file(file, to, length, offset); }
s32 DVDGetCommandBlockStatus(const DVDCommandBlock *block) { port_poll(); return block->state; }
s32 DVDGetDriveStatus(void) { port_poll(); return DVD_STATE_END; }
u32 DVDGetTransferredSize(DVDCommandBlock *block) { return block->transferredSize; }
s32 DVDCancel(DVDCommandBlock *block) { port_poll(); return 0; }
static void cancel_done(void *argument, s32 result) {
    DVDCommandBlock *block = argument;
    DVDCBCallback callback = (DVDCBCallback)block->userData;
    if (callback) callback(result, block);
}
BOOL DVDCancelAsync(DVDCommandBlock *block, DVDCBCallback callback) {
    port_poll();
    block->userData = (void *)callback;
    port_finish(cancel_done, block, 0);
    return TRUE;
}
void DVDReset(void) {}
DVDDiskID *DVDGetCurrentDiskID(void) {
    /* memcard.c lists only the files on a card whose game code is this one */
    static const char id[sizeof(DVDDiskID)] = GAME_CODE "8P";
    return (DVDDiskID *)id;
}
u32 DVDReadDiskID(DVDCommandBlock *block, void *to, void *callback) { memcpy(to, DVDGetCurrentDiskID(), sizeof(DVDDiskID)); return TRUE; }
u32 DVDReadAbsAsyncForBS(DVDCommandBlock *block, void *to, s32 length, s32 offset, void *callback) { return FALSE; }
