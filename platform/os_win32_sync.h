#pragma once

/*
 * Win95+ CRT-Free Synchronization Primitives (CRITICAL_SECTION + Condition Variable).
 * Replaces Vista+ SRWLOCK and CONDITION_VARIABLE static PE imports so binaries load
 * cleanly on Windows 95, 98, ME, 2000, XP, Vista, 7, 10, and 11 (x86-32 & x64).
 *
 * Pure C11, 100% CRT-free, zero app-domain references.
 */

enum {
    WIN32_COND_SEMA_MAX = 0x7FFFFFFF,
};

/* ---- Lazy-Initialized CRITICAL_SECTION Lock (Static-Init Safe on Win95+) ---- */

typedef struct {
    volatile LONG    ready;
    volatile LONG    init_lock;
    CRITICAL_SECTION cs;
} Win32Lock;

#define WIN32_LOCK_INIT { 0, 0, {0} }

static inline void win32_lock_init(Win32Lock *l) {
    if (!l) return;
    InitializeCriticalSection(&l->cs);
    l->init_lock = 0;
    __atomic_store_n(&l->ready, 1, __ATOMIC_RELEASE);
}

static inline void win32_lock_destroy(Win32Lock *l) {
    if (!l) return;
    if (__atomic_load_n(&l->ready, __ATOMIC_ACQUIRE)) {
        DeleteCriticalSection(&l->cs);
        __atomic_store_n(&l->ready, 0, __ATOMIC_RELEASE);
    }
}

static inline void win32_lock_ensure(Win32Lock *l) {
    if (__atomic_load_n(&l->ready, __ATOMIC_ACQUIRE)) return;
    while (InterlockedExchange(&l->init_lock, 1) != 0) {
        Sleep(0);
    }
    if (!l->ready) {
        InitializeCriticalSection(&l->cs);
        __atomic_store_n(&l->ready, 1, __ATOMIC_RELEASE);
    }
    InterlockedExchange(&l->init_lock, 0);
}

static inline void win32_lock_acquire(Win32Lock *l) {
    if (!l) return;
    win32_lock_ensure(l);
    EnterCriticalSection(&l->cs);
}

static inline void win32_lock_release(Win32Lock *l) {
    if (!l) return;
    LeaveCriticalSection(&l->cs);
}

/* ---- Condition Variable (Dynamic Vista+ Native, Win95+ Semaphore+Event Fallback) ---- */

typedef void (WINAPI *Win32InitCvFn)(void *);
typedef BOOL (WINAPI *Win32SleepCvCsFn)(void *, PCRITICAL_SECTION, DWORD);
typedef void (WINAPI *Win32WakeCvFn)(void *);
typedef void (WINAPI *Win32WakeAllCvFn)(void *);

typedef struct {
    volatile LONG  ready;
    volatile LONG  init_lock;
    b32            has_vista_cv;
    Win32InitCvFn    init_cv;
    Win32SleepCvCsFn sleep_cv_cs;
    Win32WakeCvFn    wake_cv;
    Win32WakeAllCvFn wake_all_cv;
} Win32CvApi;

static inline const Win32CvApi *win32_cv_api(void) {
    static Win32CvApi s_api = {0};
    if (__atomic_load_n(&s_api.ready, __ATOMIC_ACQUIRE)) return &s_api;
    while (InterlockedExchange(&s_api.init_lock, 1) != 0) {
        Sleep(0);
    }
    if (!s_api.ready) {
        HMODULE k32 = GetModuleHandleA("kernel32.dll");
        if (k32) {
            s_api.init_cv     = (Win32InitCvFn)(void *)GetProcAddress(k32, "InitializeConditionVariable");
            s_api.sleep_cv_cs = (Win32SleepCvCsFn)(void *)GetProcAddress(k32, "SleepConditionVariableCS");
            s_api.wake_cv     = (Win32WakeCvFn)(void *)GetProcAddress(k32, "WakeConditionVariable");
            s_api.wake_all_cv = (Win32WakeAllCvFn)(void *)GetProcAddress(k32, "WakeAllConditionVariable");
            if (s_api.init_cv && s_api.sleep_cv_cs && s_api.wake_cv && s_api.wake_all_cv) {
                s_api.has_vista_cv = 1;
            }
        }
        __atomic_store_n(&s_api.ready, 1, __ATOMIC_RELEASE);
    }
    InterlockedExchange(&s_api.init_lock, 0);
    return &s_api;
}

typedef struct {
    void            *vista_cv;
    b32              use_vista;
    CRITICAL_SECTION waiters_lock;
    i32              waiters_count;
    HANDLE           sema;
    HANDLE           waiters_done;
    b32              was_broadcast;
} Win32Cond;

static inline void win32_cond_init(Win32Cond *c) {
    if (!c) return;
    mem_zero(c, sizeof(*c));
    const Win32CvApi *api = win32_cv_api();
    if (api->has_vista_cv) {
        c->use_vista = 1;
        api->init_cv(&c->vista_cv);
        return;
    }
    InitializeCriticalSection(&c->waiters_lock);
    c->sema = CreateSemaphoreA(0, 0, (LONG)WIN32_COND_SEMA_MAX, 0);
    c->waiters_done = CreateEventA(0, FALSE, FALSE, 0);
}

static inline void win32_cond_destroy(Win32Cond *c) {
    if (!c) return;
    if (!c->use_vista) {
        if (c->sema) {
            CloseHandle(c->sema);
            c->sema = 0;
        }
        if (c->waiters_done) {
            CloseHandle(c->waiters_done);
            c->waiters_done = 0;
        }
        DeleteCriticalSection(&c->waiters_lock);
    }
    mem_zero(c, sizeof(*c));
}

static inline void win32_cond_wait(Win32Cond *c, CRITICAL_SECTION *external_cs) {
    if (!c || !external_cs) return;
    if (c->use_vista) {
        const Win32CvApi *api = win32_cv_api();
        (void)api->sleep_cv_cs(&c->vista_cv, external_cs, INFINITE);
        return;
    }
    EnterCriticalSection(&c->waiters_lock);
    c->waiters_count++;
    LeaveCriticalSection(&c->waiters_lock);

    LeaveCriticalSection(external_cs);
    if (c->sema) {
        (void)WaitForSingleObject(c->sema, INFINITE);
    }

    EnterCriticalSection(&c->waiters_lock);
    c->waiters_count--;
    b32 last_waiter = (c->was_broadcast && c->waiters_count == 0) ? 1 : 0;
    if (last_waiter) c->was_broadcast = 0;
    LeaveCriticalSection(&c->waiters_lock);

    if (last_waiter && c->waiters_done) {
        SetEvent(c->waiters_done);
    }
    EnterCriticalSection(external_cs);
}

static inline void win32_cond_signal(Win32Cond *c) {
    if (!c) return;
    if (c->use_vista) {
        const Win32CvApi *api = win32_cv_api();
        api->wake_cv(&c->vista_cv);
        return;
    }
    EnterCriticalSection(&c->waiters_lock);
    b32 have_waiters = (c->waiters_count > 0) ? 1 : 0;
    LeaveCriticalSection(&c->waiters_lock);
    if (have_waiters && c->sema) {
        (void)ReleaseSemaphore(c->sema, 1, 0);
    }
}

static inline void win32_cond_broadcast(Win32Cond *c) {
    if (!c) return;
    if (c->use_vista) {
        const Win32CvApi *api = win32_cv_api();
        api->wake_all_cv(&c->vista_cv);
        return;
    }
    EnterCriticalSection(&c->waiters_lock);
    b32 have_waiters = 0;
    if (c->waiters_count > 0 && c->sema) {
        c->was_broadcast = 1;
        have_waiters = 1;
        (void)ReleaseSemaphore(c->sema, (LONG)c->waiters_count, 0);
    }
    LeaveCriticalSection(&c->waiters_lock);
    if (have_waiters && c->waiters_done) {
        (void)WaitForSingleObject(c->waiters_done, INFINITE);
    }
}
