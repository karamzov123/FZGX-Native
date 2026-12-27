/* What Linux and Windows do differently: host_linux.c and host_windows.c. For C and C++; includes neither the game's headers nor the
 * system's. */
#ifndef PORT_HOST_H
#define PORT_HOST_H
#ifdef __cplusplus
extern "C" {
#endif
unsigned long long host_ns(void);               /* a clock that only goes forward */
void host_sleep(unsigned long long ns);
long long host_local_time(void);                /* seconds since 1970 as the clock on the wall counts them, like the console's */
/* Memory below 4 GB, at `address` unless that is 0. NULL: not possible. */
void *host_map(__UINTPTR_TYPE__ address, __SIZE_TYPE__ size);

/* Several stacks on one thread of the system. */
void *host_fiber_here(void);                    /* for the code that runs already */
void *host_fiber_new(__SIZE_TYPE__ stack, void (*start)(void));
void host_fiber_free(void *fiber);
void host_fiber_switch(void *from, void *to);

/* Results too small for a normal float become zero, as OSInit sets it on the console. Without it the fading echo of the reverb
 * takes twenty times as long. Every new fiber needs it: Windows starts them with the usual settings. */
static inline void host_flush_tiny_floats(void) {
#if defined(__x86_64__) || defined(__i386__)
    __builtin_ia32_ldmxcsr(__builtin_ia32_stmxcsr() | 0x8000);
#elif defined(__aarch64__)
    unsigned long long control;
    __asm__("mrs %0, fpcr" : "=r"(control));
    __asm__("msr fpcr, %0" : : "r"(control | 1ull << 24));
#endif
}

/* This process becomes another program, with nothing left open of the old one. It returns where that is not possible: on Windows, or
 * when the program is not there. */
void host_become(const char *const *arguments, char **environment);
/* Files. Paths are UTF-8. */
long long host_read_at(int file, void *to, __SIZE_TYPE__ size, long long offset);
int host_open(const char *path);                /* for host_read_at; -1: not possible */
void host_make_folder(const char *path);
int host_replace(const char *from, const char *to);     /* 0: done */
int host_flush(int file);                       /* 0: it is on the disk */
/* The names in a folder without those that begin with a dot, in the order of strcasecmp. Free each and the list. */
int host_list(const char *path, char ***names);
#ifdef __cplusplus
}
#endif
#endif
