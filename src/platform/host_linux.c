#define _GNU_SOURCE
#include "host.h"
#include <dirent.h>
#include <stdint.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <signal.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <time.h>
#include <ucontext.h>
#include <unistd.h>

unsigned long long host_ns(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000000000ull + t.tv_nsec;
}
void host_sleep(unsigned long long ns) {
    struct timespec t = {ns / 1000000000, ns % 1000000000};
    nanosleep(&t, NULL);
}

void host_become(const char *const *arguments, char **environment) {
    sigset_t none;
    sigemptyset(&none);
    sigprocmask(SIG_SETMASK, &none, NULL);
    close_range(3, ~0u, CLOSE_RANGE_CLOEXEC);
    execvpe(arguments[0], (char *const *)arguments, environment);
}

void *host_map(uintptr_t address, size_t size) {
    void *p = mmap((void *)address, size, PROT_READ | PROT_WRITE,
                   MAP_PRIVATE | MAP_ANONYMOUS | (address ? MAP_FIXED_NOREPLACE : MAP_32BIT), -1, 0);
    return p == MAP_FAILED || (address && p != (void *)address) ? NULL : p;
}

typedef struct { ucontext_t context; void *stack; size_t size; } Fiber;
void *host_fiber_here(void) { return calloc(1, sizeof(Fiber)); }
void *host_fiber_new(size_t size, void (*start)(void)) {
    Fiber *f = calloc(1, sizeof *f);
    if (!f || !(f->stack = host_map(0, size))) return NULL;
    f->size = size;
    getcontext(&f->context);
    f->context.uc_stack.ss_sp = f->stack;
    f->context.uc_stack.ss_size = size;
    makecontext(&f->context, start, 0);
    return f;
}
void host_fiber_free(void *fiber) {
    Fiber *f = fiber;
    if (f->stack) munmap(f->stack, f->size);
    free(f);
}
void host_fiber_switch(void *from, void *to) { swapcontext(&((Fiber *)from)->context, &((Fiber *)to)->context); }

long long host_read_at(int file, void *to, size_t size, long long offset) { return pread(file, to, size, offset); }
int host_open(const char *path) { return open(path, O_RDONLY | O_CLOEXEC); }
void host_make_folder(const char *path) { mkdir(path, 0777); }
int host_replace(const char *from, const char *to) { return rename(from, to); }
int host_flush(int file) { return fsync(file); }

static int by_name(const struct dirent **a, const struct dirent **b) { return strcasecmp((*a)->d_name, (*b)->d_name); }
static int shown(const struct dirent *e) { return e->d_name[0] != '.'; }
int host_list(const char *path, char ***names) {
    struct dirent **list;
    int i, n = scandir(path, &list, shown, by_name);
    if (n < 0) return -1;
    *names = malloc((n + 1) * sizeof **names);
    for (i = 0; i < n; i++) (*names)[i] = strdup(list[i]->d_name), free(list[i]);
    free(list);
    return n;
}
