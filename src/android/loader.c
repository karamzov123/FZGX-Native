/* Loads the game below 4 GB, because it keeps some pointers in 32 bits. Android puts libraries above that unless told where. */
#include "../platform/host.h"
#include <android/dlext.h>
#include <android/log.h>
#include <dlfcn.h>
#include <jni.h>
#include <link.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

#define ROOM ((size_t)512 << 20)        /* more than the library needs; the rest is given back */
#define FAIL(...) return __android_log_print(ANDROID_LOG_FATAL, "fzgx", __VA_ARGS__), JNI_ERR

static int find_end(struct dl_phdr_info *info, size_t size, void *result) {
    uintptr_t *range = result, end = 0;
    int i;
    for (i = 0; i < info->dlpi_phnum; i++)
        if (info->dlpi_phdr[i].p_type == PT_LOAD) end = info->dlpi_addr + info->dlpi_phdr[i].p_vaddr + info->dlpi_phdr[i].p_memsz;
    if (info->dlpi_addr < range[0] || info->dlpi_addr >= range[1]) return 0;
    range[2] = end;
    return 1;
}

JNIEXPORT jint JNI_OnLoad(JavaVM *vm, void *reserved) {
    uintptr_t range[3], page = sysconf(_SC_PAGESIZE);
    void *place = host_map(0, ROOM), *game;
    const char *program = getenv("FZGX_LIBRARY");       /* of which region: GameActivity.java */
    char library[64];
    snprintf(library, sizeof library, "lib%s.so", program ? program : "fzgx");
    jint (*start)(JavaVM *, void *);
    if (!place) FAIL("no room below 4 GB");
    mprotect(place, ROOM, PROT_NONE);
    android_dlextinfo how = {.flags = ANDROID_DLEXT_RESERVED_ADDRESS, .reserved_addr = place, .reserved_size = ROOM};
    if (!(game = android_dlopen_ext(library, RTLD_NOW, &how))) FAIL("%s", dlerror());
    range[0] = (uintptr_t)place, range[1] = range[0] + ROOM, range[2] = 0;
    if (dl_iterate_phdr(find_end, range)) {
        range[2] = (range[2] + page - 1) & -page;
        munmap((void *)range[2], range[1] - range[2]);
    }
    if (!(start = dlsym(game, "JNI_OnLoad"))) FAIL("%s", dlerror());
    /* Android looks for native functions here, not in the game. SDL registers its own; this is Aurora's only one. */
    JNIEnv *env;
    JNINativeMethod ready = {"nativeSetSurfaceReady", "(Z)V", dlsym(game, "Java_dev_encounter_aurora_AuroraSurface_nativeSetSurfaceReady")};
    if ((*vm)->GetEnv(vm, (void **)&env, JNI_VERSION_1_6) != JNI_OK) return JNI_ERR;
    jclass surface = (*env)->FindClass(env, "dev/encounter/aurora/AuroraSurface");
    if (!surface || !ready.fnPtr || (*env)->RegisterNatives(env, surface, &ready, 1) != JNI_OK) return JNI_ERR;
    return start(vm, reserved);
}
