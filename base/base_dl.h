#pragma once

/*
 * Declarative dlopen symbol-table loader for POSIX platform backends.
 */

#include "base.h"
#include <dlfcn.h>

typedef struct {
    void      **dst;
    const char *name;
    b32         required;
} DlSym;

static inline void *dl_open_any(const char *const *names, isize count) {
    for (isize i = 0; i < count; ++i) {
        if (names[i]) {
            void *h = dlopen(names[i], RTLD_LAZY);
            if (h) return h;
        }
    }
    return 0;
}

static inline b32 dl_load_syms(void *lib, const DlSym *syms, isize count) {
    if (!lib) return 0;
    b32 ok = 1;
    for (isize i = 0; i < count; ++i) {
        *syms[i].dst = dlsym(lib, syms[i].name);
        if (syms[i].required && !(*syms[i].dst)) ok = 0;
    }
    return ok;
}

#define DL_REQ_ENTRY(ptr, sym) ((DlSym){ (void **)(&(ptr)), (sym), 1 })
#define DL_OPT_ENTRY(ptr, sym) ((DlSym){ (void **)(&(ptr)), (sym), 0 })
