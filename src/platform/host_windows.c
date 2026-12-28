/* The manifest (fzgx.manifest) makes UTF-8 the code page, so the functions for narrow text take any path. */
#include "host.h"
#include <windows.h>
#include <dirent.h>
#include <stdint.h>
#include <fcntl.h>
#include <io.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

unsigned long long host_ns(void) {
    static LARGE_INTEGER rate;
    LARGE_INTEGER t;
    if (!rate.QuadPart) QueryPerformanceFrequency(&rate);
    QueryPerformanceCounter(&t);
    return t.QuadPart / rate.QuadPart * 1000000000ull + t.QuadPart % rate.QuadPart * 1000000000ull / rate.QuadPart;
}
void host_sleep(unsigned long long ns) {
    static __thread HANDLE timer;
    LARGE_INTEGER due;
    if (!timer) timer = CreateWaitableTimerExW(NULL, NULL, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    if (!timer) timer = CreateWaitableTimerExW(NULL, NULL, 0, TIMER_ALL_ACCESS);
    due.QuadPart = -(LONGLONG)(ns / 100);       /* negative: from now on, in 100 ns */
    if (due.QuadPart && SetWaitableTimer(timer, &due, 0, NULL, NULL, FALSE)) WaitForSingleObject(timer, INFINITE);
}
long long host_local_time(void) {
    const time_t now = time(NULL);
    struct tm t;
    return localtime_s(&t, &now) == 0 ? _mkgmtime(&t) : now;
}

void *host_map(uintptr_t address, size_t size) {
    uintptr_t at;
    if (address) return VirtualAlloc((void *)address, size, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    for (at = 0x20000000; at + size < 0xFFFF0000; at += 0x1000000) {
        void *p = VirtualAlloc((void *)at, size, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
        if (p) return p;
    }
    return NULL;
}

void *host_fiber_here(void) { return IsThreadAFiber() ? GetCurrentFiber() : ConvertThreadToFiberEx(NULL, FIBER_FLAG_FLOAT_SWITCH); }
static VOID CALLBACK begin(void *start) { ((void (*)(void))start)(); }
void *host_fiber_new(size_t size, void (*start)(void)) { return CreateFiberEx(size, size, FIBER_FLAG_FLOAT_SWITCH, begin, (void *)start); }
void host_fiber_free(void *fiber) { DeleteFiber(fiber); }
void host_fiber_switch(void *from, void *to) { SwitchToFiber(to); }

long long host_read_at(int file, void *to, size_t size, long long offset) {
    OVERLAPPED where = {0};
    DWORD n = 0;
    where.Offset = (DWORD)offset, where.OffsetHigh = (DWORD)(offset >> 32);
    if (!ReadFile((HANDLE)_get_osfhandle(file), to, (DWORD)size, &n, &where) && GetLastError() != ERROR_HANDLE_EOF) return -1;
    return n;
}
int host_open(const char *path) { return _open(path, _O_RDONLY | _O_BINARY | _O_NOINHERIT); }
void host_make_folder(const char *path) { CreateDirectoryA(path, NULL); }
int host_replace(const char *from, const char *to) { return MoveFileExA(from, to, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) ? 0 : -1; }
int host_flush(int file) { return _commit(file); }

static int by_name(const void *a, const void *b) { return _stricmp(*(char *const *)a, *(char *const *)b); }
int host_list(const char *path, char ***names) {
    DIR *folder = opendir(path);
    struct dirent *e;
    int n = 0, room = 0;
    if (!folder) return -1;
    *names = NULL;
    while ((e = readdir(folder))) {
        if (e->d_name[0] == '.') continue;
        if (n == room && !(*names = realloc(*names, (room = room * 2 + 16) * sizeof **names))) abort();
        (*names)[n++] = _strdup(e->d_name);
    }
    closedir(folder);
    if (n) qsort(*names, n, sizeof **names, by_name);
    return n;
}

void host_become(const char *const *arguments, char **environment) { (void)arguments, (void)environment; }
