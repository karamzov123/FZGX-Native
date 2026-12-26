/* The game's modules (.rel files) are linked in; loading one gives it fresh data and calls its _prolog, as on the console.
 * Replaces relocation.c. The build puts each module's data into sections of its own (cmake/modules.cmake). */
#include "port.h"
#include "game/rel_module.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MODULES(X) X(car_colchg) X(customize) X(interview) X(movie) X(movie_module) X(option) X(pilotpoint) X(profile) X(replay) \
    X(sel) X(story) X(title) X(winning)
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
