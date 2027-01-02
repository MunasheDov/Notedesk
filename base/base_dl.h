#pragma once

/*
 * Declarative dlopen symbol-table loader for POSIX platform backends.
 */

#include "base.h"

#if !defined(__DJGPP__) && !defined(__DOS__)
#include <dlfcn.h>
#if defined(__linux__) && defined(__x86_64__) && defined(__GLIBC__) && \
    !defined(OS_LINUX_NO_GLIBC_COMPAT) && !defined(__SANITIZE_ADDRESS__)
__asm__(".symver dlopen,dlopen@GLIBC_2.2.5");
__asm__(".symver dlsym,dlsym@GLIBC_2.2.5");
#endif
#endif

typedef struct {
    void      **dst;
    const char *name;
    b32         required;
} DlSym;

#if defined(__DJGPP__) || defined(__DOS__)
static inline void *dl_open_any(const char *const *names, isize count) {
    (void)names;
    (void)count;
    return 0;
}

static inline b32 dl_load_syms(void *lib, const DlSym *syms, isize count) {
    (void)lib;
    for (isize i = 0; i < count; ++i) {
        if (syms && syms[i].dst) *syms[i].dst = 0;
    }
    return 0;
}
#else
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
#endif

#define DL_REQ_ENTRY(ptr, sym) ((DlSym){ (void **)(&(ptr)), (sym), 1 })
#define DL_OPT_ENTRY(ptr, sym) ((DlSym){ (void **)(&(ptr)), (sym), 0 })
