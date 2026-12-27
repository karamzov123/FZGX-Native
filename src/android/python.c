/* The program "python": Android starts only programs that came with the app, as libraries. It runs tools/import_disc.py. */
#include <dlfcn.h>
#include <stdio.h>

int main(int argc, char **argv) {
    void *python = dlopen(PYTHON_LIBRARY, RTLD_NOW | RTLD_GLOBAL);
    int (*start)(int, char **) = python ? (int (*)(int, char **))dlsym(python, "Py_BytesMain") : NULL;
    if (start) return start(argc, argv);
    fprintf(stderr, "%s\n", dlerror());
    return 1;
}
