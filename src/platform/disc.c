/* The disc: the folder that tools/import_disc.py wrote. Compiled with the game's headers. */
#define _GNU_SOURCE
#include "port.h"

#include <dirent.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

/* entry numbers count through the folders in order, a folder before what it holds, as on a disc */
typedef struct { char *name; int parent, next, folder; u32 size; char *path; } Entry;
static Entry *entries;
static int entry_count, entry_room, current_folder;

static int by_name(const struct dirent **a, const struct dirent **b) { return strcasecmp((*a)->d_name, (*b)->d_name); }

static void add(const char *path, const char *name, int parent) {
    struct stat info;
    int self = entry_count;
    if (stat(path, &info)) return;
    if (self == entry_room) {
        entries = realloc(entries, (entry_room += 1024) * sizeof *entries);
        if (!entries) OSPanic(__FILE__, __LINE__, "out of memory");
    }
    entry_count++;
    entries[self] = (Entry){strdup(name), parent, self + 1, S_ISDIR(info.st_mode), (u32)info.st_size, strdup(path)};
    if (S_ISDIR(info.st_mode)) {
        struct dirent **list;
        int i, n = scandir(path, &list, NULL, by_name);
        for (i = 0; i < n; i++) {
            if (list[i]->d_name[0] != '.') {
                char child[PATH_MAX];
                if (snprintf(child, sizeof child, "%s/%s", path, list[i]->d_name) < (int)sizeof child) add(child, list[i]->d_name, self);
            }
            free(list[i]);
        }
        free(list);
        entries[self].next = entry_count;
    }
}

void DVDInit(void) {
    const char *folder = getenv("FZGX_DISC");
    if (entries) return;
    add(folder ? folder : "disc", "", 0);
    if (entry_count < 100) OSPanic(__FILE__, __LINE__, "no game files in \"%s\": run tools/import_disc.py", folder ? folder : "disc");
}

s32 DVDConvertPathToEntrynum(const char *path) {
    int at = current_folder;
    if (*path == '/') at = 0;
    while (*path) {
        const char *end = strchrnul(path, '/');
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
    return TRUE;
}
BOOL DVDOpen(const char *path, DVDFileInfo *file) {
    s32 entry = DVDConvertPathToEntrynum(path);
    BOOL found = DVDFastOpen(entry, file);
    if (getenv("FZGX_TRACE_DISC")) printf("disc: %s%s\n", path, found ? "" : " (not found)");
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
    ssize_t n;
    if (offset < 0 || length < 0 || offset > file->length || (s64)offset + length >= (s64)file->length + 32)     /* as the SDK */
        OSPanic(__FILE__, __LINE__, "%s: %d bytes at %d of %u", entries[file->startAddr].path, length, offset, file->length);
    for (i = 0; i < 8; i++)
        if (open_files[i].entry == file->startAddr && open_files[i].handle > 0) break;
    if (i == 8) {
        i = next++ % 8;
        if (open_files[i].handle > 0) close(open_files[i].handle);
        open_files[i].entry = file->startAddr;
        open_files[i].handle = open(entries[file->startAddr].path, O_RDONLY | O_CLOEXEC);
    }
    n = pread(open_files[i].handle, to, length, offset);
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
    static DVDDiskID id = {{'G', 'F', 'Z', 'E'}, {'8', 'P'}};
    return &id;
}
u32 DVDReadDiskID(DVDCommandBlock *block, void *to, void *callback) { memcpy(to, DVDGetCurrentDiskID(), sizeof(DVDDiskID)); return TRUE; }
u32 DVDReadAbsAsyncForBS(DVDCommandBlock *block, void *to, s32 length, s32 offset, void *callback) { return FALSE; }
