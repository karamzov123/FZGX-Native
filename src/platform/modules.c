/* The game's modules (.rel files) are linked in; loading one gives it fresh data and calls its _prolog, as on the console.
 * Replaces relocation.c. The build puts each module's data into sections of its own (cmake/modules.cmake). */
#include "port.h"
#include "game/rel_module.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MODULES(X) X(car_colchg) X(customize) X(interview) X(movie) X(movie_module) X(option) X(pilotpoint) X(profile) X(replay) \
    X(sel) X(story) X(title) X(winning)
#ifdef _WIN32
/* cmake/split_module.cmake; the numbers are those of CMakeLists.txt */
#define ENDS(m, n) \
    __attribute__((section(".m" #n "$a"), used, aligned(64))) char __start_##m##_data[64] = {1}; \
    __attribute__((section(".m" #n "$z"), used)) char __stop_##m##_data[1] = {1}; \
    __asm__(".section .b" #n "$a,\"bw\"\n.balign 64\n.globl __start_" #m "_bss\n__start_" #m "_bss: .zero 64\n" \
            ".section .b" #n "$z,\"bw\"\n.globl __stop_" #m "_bss\n__stop_" #m "_bss: .zero 1\n.text\n");
ENDS(car_colchg, 11) ENDS(customize, 12) ENDS(interview, 13) ENDS(movie, 14) ENDS(movie_module, 15) ENDS(option, 16) ENDS(pilotpoint, 17)
ENDS(profile, 18) ENDS(replay, 19) ENDS(sel, 20) ENDS(story, 21) ENDS(title, 22) ENDS(winning, 23)
#endif
#define DECLARE(m) extern char __start_##m##_data[], __stop_##m##_data[], __start_##m##_bss[], __stop_##m##_bss[]; \
    void m##_prolog(void); void m##_epilog(void);
MODULES(DECLARE)

typedef struct {
    const char *name;
    char *data, *data_end, *bss, *bss_end;
    void (*prolog)(void), (*epilog)(void);
    char *fresh;            /* the data as linked */
} Module;
#define ENTRY(m) {#m, __start_##m##_data, __stop_##m##_data, __start_##m##_bss, __stop_##m##_bss, m##_prolog, m##_epilog},
static Module modules[] = {MODULES(ENTRY)};

void rel_load_module(const char *path, RelModule *rel) {
    unsigned i;
    size_t size;
    const char *name = strchr(path, '.');
    for (i = 0; name && i < sizeof modules / sizeof *modules; i++) {
        Module *m = &modules[i];
        size = strlen(m->name);
        if (strncmp(name + 1, m->name, size) || name[1 + size] != '.') continue;
        size = m->data_end - m->data;
        if (!m->fresh) m->fresh = memcpy(malloc(size), m->data, size);
        memcpy(m->data, m->fresh, size);
        memset(m->bss, 0, m->bss_end - m->bss);
        rel->module = (OSModuleHeader *)m;
        rel->bss = NULL;
        OSReport("module %s\n", m->name);
        m->prolog();
        return;
    }
    OSPanic(__FILE__, __LINE__, "no module %s", path);
}

void RelDest(RelModule *rel) {
    if (rel->module) ((Module *)rel->module)->epilog();
    rel->module = NULL;
}
