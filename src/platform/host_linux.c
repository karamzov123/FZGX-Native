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
#ifndef __ANDROID__
#include <ucontext.h>
#endif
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

long long host_local_time(void) {
    const time_t now = time(NULL);
    struct tm t;
    return localtime_r(&now, &t) ? now + t.tm_gmtoff : now;
}

#ifdef __ANDROID__
void host_become(const char *const *arguments, char **environment) { (void)arguments, (void)environment; }     /* src/android/android.cpp */

void *host_map(uintptr_t address, size_t size) {
    uintptr_t at;
    void *p;
    for (at = address ? address : 0x10000000; at + size < 0xFFFF0000; at += 0x1000000) {
        p = mmap((void *)at, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
        if (p == (void *)at) return p;
        if (p != MAP_FAILED) munmap(p, size);           /* kernels before 4.17 do not know the flag */
        if (address) break;
    }
    return NULL;
}

/* What a function has to keep for its caller: x19 to x30, d8 to d15 and the stack, which holds the rest. */
typedef struct { void *sp, *stack; size_t size; } Fiber;
void host_switch_stacks(void **from, void *to);
__asm__(".text\n.balign 4\n.hidden host_switch_stacks\n.globl host_switch_stacks\n.type host_switch_stacks, %function\nhost_switch_stacks:\n"
        "sub sp, sp, #176\n"
        "stp x19, x20, [sp]\nstp x21, x22, [sp, #16]\nstp x23, x24, [sp, #32]\nstp x25, x26, [sp, #48]\nstp x27, x28, [sp, #64]\n"
        "stp x29, x30, [sp, #80]\nstp d8, d9, [sp, #96]\nstp d10, d11, [sp, #112]\nstp d12, d13, [sp, #128]\nstp d14, d15, [sp, #144]\n"
        "mrs x9, fpcr\nstr x9, [sp, #160]\n"
        "mov x9, sp\nstr x9, [x0]\nmov sp, x1\n"
        "ldr x9, [sp, #160]\nmsr fpcr, x9\n"
        "ldp x19, x20, [sp]\nldp x21, x22, [sp, #16]\nldp x23, x24, [sp, #32]\nldp x25, x26, [sp, #48]\nldp x27, x28, [sp, #64]\n"
        "ldp x29, x30, [sp, #80]\nldp d8, d9, [sp, #96]\nldp d10, d11, [sp, #112]\nldp d12, d13, [sp, #128]\nldp d14, d15, [sp, #144]\n"
        "add sp, sp, #176\nret\n.size host_switch_stacks, . - host_switch_stacks\n");
void *host_fiber_here(void) { return calloc(1, sizeof(Fiber)); }
void *host_fiber_new(size_t size, void (*start)(void)) {
    Fiber *f = calloc(1, sizeof *f);
    uintptr_t *top;
    if (!f || !(f->stack = host_map(0, size))) return NULL;
    f->size = size;
    top = (uintptr_t *)((char *)f->stack + size - 176);         /* zero, as a new mapping is */
    top[11] = (uintptr_t)start;         /* x30, where the first switch returns to */
    f->sp = top;
    return f;
}
void host_fiber_switch(void *from, void *to) { host_switch_stacks(&((Fiber *)from)->sp, ((Fiber *)to)->sp); }
#else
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
void host_fiber_switch(void *from, void *to) { swapcontext(&((Fiber *)from)->context, &((Fiber *)to)->context); }
#endif
void host_fiber_free(void *fiber) {
    Fiber *f = fiber;
    if (f->stack) munmap(f->stack, f->size);
    free(f);
}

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
