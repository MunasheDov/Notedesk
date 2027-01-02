#pragma once

/*
 * tools/tool_nob_legacy.h — Portable Linux (GLIBC_2.3.2), Win32 x86 (Win95/98/XP) & DOS 32-bit DPMI Targets.
 * Included by nob.c so nob.c stays strictly < 1000 LOC.
 */

static const char *const kDosOsSrcs[] = {
    "platform/os_dos_video.c", "platform/os_dos_font.c", "platform/os_dos_sys.c",
};

static void obj_paths(const char *obj_dir, const char *src, char *obj_out, isize obj_cap,
                      char *dep_out, isize dep_cap) {
    const char *base = cstr_find_last_char(src, '/');
    base = base ? base + 1 : src;
    char stem[128];
    cstr_copy_cstr(stem, (isize)sizeof(stem), base);
    char *dot = (char *)cstr_find_last_char(stem, '.');
    if (dot) *dot = 0;
    cstr_fmt(obj_out, obj_cap, "%s/%s.o", obj_dir, stem);
    cstr_fmt(dep_out, dep_cap, "%s/%s.d", obj_dir, stem);
}

static const char *pick_cc(TargetOS os) {
#ifdef _WIN32
    (void)os;
    return pick_env_or("CC", "gcc");
#else
    return (os == TARGET_WIN32) ? pick_env_or("WIN_CC", "x86_64-w64-mingw32-gcc")
                                : pick_env_or("CC", "gcc");
#endif
}

static const char *pick_windres(void) {
#ifdef _WIN32
    return pick_env_or("WINDRES", "windres");
#else
    return pick_env_or("WIN_RC", "x86_64-w64-mingw32-windres");
#endif
}

static void sync_obj_stamp(const char *obj_dir, const char *cc, TargetOS os, BuildCfg cfg,
                           const char *tag, char *stamp_out, isize cap) {
    char sig[256];
    cstr_fmt(stamp_out, cap, "%s/.flags", obj_dir);
    cstr_fmt(sig, (isize)sizeof(sig), "cc=%s os=%s cfg=%s tag=%s c11=v5",
             cc, os_dir_name(os), cfg_dir_name(cfg), tag ? tag : "std");
    nob_sync_flags_stamp(stamp_out, sig);
}

static b32 run_bin_args(const char *bin, char **extra_argv, i32 extra_argc, const char *label) {
    NobCmd run = {0};
    nob_cmd_push(&run, bin);
    for (i32 i = 0; i < extra_argc; ++i) nob_cmd_push(&run, extra_argv[i]);
    b32 ok = nob_run_sync(&run, label);
    nob_cmd_free(&run);
    return ok;
}

static b32 run_cmd_free(NobCmd *cmd, const char *label) {
    b32 ok = nob_run_sync(cmd, label);
    nob_cmd_free(cmd);
    return ok;
}

static b32 nob_linux_use_glibc_start(TargetOS os, BuildCfg cfg, b32 is_app) {
#if defined(__x86_64__) && defined(__GLIBC__)
    return (os == TARGET_LINUX && is_app && (cfg == CFG_RELEASE || cfg == CFG_PROFILE)) ? 1 : 0;
#else
    (void)os;
    (void)cfg;
    (void)is_app;
    return 0;
#endif
}

static void nob_linux_append_cc_compat(NobCmd *cmd, TargetOS os, BuildCfg cfg) {
    if (os == TARGET_LINUX && cfg != CFG_DEBUG) {
        nob_cmd_add(cmd, "-U_FORTIFY_SOURCE", "-D_FORTIFY_SOURCE=0");
    }
}

static b32 nob_linux_build_start_obj(const char *cc, TargetOS os, BuildCfg cfg, const char *obj_dir,
                                     const char *stamp, char *out_obj, isize out_cap) {
    out_obj[0] = 0;
    if (!nob_linux_use_glibc_start(os, cfg, 1)) return 1;
    cstr_fmt(out_obj, out_cap, "%s/os_linux_start.o", obj_dir);
    const char *deps[] = { "platform/os_linux_start.S", stamp };
    if (!nob_needs_rebuild(out_obj, deps, countof(deps))) return 1;
    NobCmd cmd = {0};
    nob_cmd_add(&cmd, cc, "-c", "platform/os_linux_start.S", "-o", out_obj);
    return run_cmd_free(&cmd, "[AS] platform/os_linux_start.S");
}

static void nob_linux_append_link_libs(NobCmd *cmd, TargetOS os, BuildCfg cfg, b32 is_app, b32 has_start_obj) {
    if (has_start_obj && nob_linux_use_glibc_start(os, cfg, is_app)) {
        nob_cmd_add(cmd, "-nostartfiles", "-Wl,--no-as-needed",
                    "-l:libdl.so.2", "-l:libpthread.so.0", "-l:librt.so.1", "-Wl,--as-needed");
    } else if (is_app) {
        nob_cmd_add(cmd, "-ldl", "-lpthread");
    }
}

static b32 build_win32_x86(i32 jobs) {
    const char *cc = pick_env_or("WIN32_CC", "i686-w64-mingw32-gcc");
    const char *rc = pick_env_or("WIN32_RC", "i686-w64-mingw32-windres");
    const char *obj_dir = "build/obj/win32-release";
    if (!nob_mkdir_p(obj_dir) || !nob_mkdir_p("bin")) return 0;

    char stamp[300];
    cstr_fmt(stamp, (isize)sizeof(stamp), "%s/.flags", obj_dir);
    char sig[256];
    cstr_fmt(sig, (isize)sizeof(sig), "cc=%s os=win32-x86 cfg=release c11=v5", cc);
    nob_sync_flags_stamp(stamp, sig);

    char objs[40][512];
    const char *link_objs[44];
    isize n = 0;

    static const char *const *kBatches[] = { kAppCoreLogicSrcs, kAppUiSrcs, kAppRuntimeSrcs, kWinOsSrcs };
    static const isize kCounts[] = {
        countof(kAppCoreLogicSrcs), countof(kAppUiSrcs), countof(kAppRuntimeSrcs), countof(kWinOsSrcs)
    };

    NobPool pool;
    nob_pool_init(&pool, jobs);
    for (isize b = 0; b < countof(kBatches); ++b) {
        for (isize i = 0; i < kCounts[b]; ++i) {
            const char *src = kBatches[b][i];
            isize k = n++;
            char dep[512];
            obj_paths(obj_dir, src, objs[k], 512, dep, (isize)sizeof(dep));
            link_objs[k] = objs[k];
            if (!nob_needs_rebuild_dep(objs[k], src, dep, stamp)) continue;
            NobCmd cmd = {0};
            nob_cmd_add(&cmd, cc, "-std=c11", "-march=i486", "-mno-sse", "-mno-sse2",
                        "-Wall", "-Wextra", "-Wno-unused-parameter", "-Wno-unused-function",
                        "-Wno-missing-field-initializers", "-I.",
                        "-DWIN32_LEAN_AND_MEAN", "-D_WIN32_WINNT=0x0601", "-DCOBJMACROS",
                        "-Os", "-DNDEBUG", "-flto=auto", "-fno-stack-protector",
                        "-fno-omit-frame-pointer", "-Wstack-usage=4096",
                        "-ffunction-sections", "-fdata-sections", "-fmerge-all-constants", "-fno-ident",
                        "-MMD", "-MF", dep, "-c", src, "-o", objs[k]);
            char lbl[256];
            cstr_fmt(lbl, (isize)sizeof(lbl), "[CC win32-x86] %s", src);
            nob_pool_submit(&pool, &cmd, lbl);
            nob_cmd_free(&cmd);
        }
    }
    if (!nob_pool_finish(&pool)) return 0;

    char res_obj[512];
    cstr_fmt(res_obj, (isize)sizeof(res_obj), "%s/notedesk_res.o", obj_dir);
    const char *rc_deps[] = { "assets/notedesk.rc", "assets/notedesk.ico", "app/note_version.h" };
    if (nob_needs_rebuild(res_obj, rc_deps, countof(rc_deps))) {
        NobCmd rcmd = {0};
        nob_cmd_add(&rcmd, rc, "-I.", "-Iassets", "-O", "coff", "-i", "assets/notedesk.rc", "-o", res_obj);
        if (!run_cmd_free(&rcmd, "[RC win32-x86] assets/notedesk.rc")) return 0;
    }
    link_objs[n++] = res_obj;

    const char *out_bin = "bin/notedesk32.exe";
    const char *deps[48];
    isize nd = 0;
    for (isize i = 0; i < n && nd < 46; ++i) deps[nd++] = link_objs[i];
    deps[nd++] = stamp;
    if (!nob_needs_rebuild(out_bin, deps, nd)) {
        nob_print("[UP-TO-DATE] %s\n", out_bin);
        return 1;
    }
    NobCmd ld = {0};
    nob_cmd_push(&ld, cc);
    for (isize i = 0; i < n; ++i) nob_cmd_push(&ld, link_objs[i]);
    nob_cmd_add(&ld, "-o", out_bin, "-Os", "-flto=auto", "-flto-partition=one",
                "-Wl,--gc-sections", "-s", "-nostdlib", "-mwindows",
                "-Wl,-e,_WinMainCRTStartup", "-Wl,--subsystem,windows:4.0",
                "-lkernel32", "-luser32", "-lgdi32", "-lshell32", "-lole32");
    if (!run_cmd_free(&ld, "[LD] bin/notedesk32.exe")) return 0;
    i64 sz = nob_file_size(out_bin);
    if (sz > 0) nob_print("[OK] %s (%.1f KB)\n", out_bin, (f64)sz / 1024.0);
    return 1;
}

static b32 build_dos_common(b32 host_mock, i32 jobs) {
    const char *cc = host_mock ? pick_cc(HOST_OS) : pick_env_or("DOS_CC", "i586-pc-msdosdjgpp-gcc");
    const char *obj_dir = host_mock ? "build/obj/dos-mock" : "build/obj/dos-release";
    const char *out_dir = host_mock ? "build/tests/release" : "bin";
    const char *out_bin = host_mock ? "build/tests/release/notedesk_dos_mock" : "bin/notedesk-dos.exe";
    const char *tag = host_mock ? "dos-mock" : "dos-dpmi";
    if (!nob_mkdir_p(obj_dir) || !nob_mkdir_p(out_dir)) return 0;

    char stamp[300];
    cstr_fmt(stamp, (isize)sizeof(stamp), "%s/.flags", obj_dir);
    char sig[256];
    cstr_fmt(sig, (isize)sizeof(sig), "cc=%s tag=%s c11=v5", cc, tag);
    nob_sync_flags_stamp(stamp, sig);

    char objs[40][512];
    const char *link_objs[40];
    isize n = 0;

    static const char *const *kBatches[] = { kAppCoreLogicSrcs, kAppUiSrcs, kAppRuntimeSrcs, kDosOsSrcs };
    static const isize kCounts[] = {
        countof(kAppCoreLogicSrcs), countof(kAppUiSrcs), countof(kAppRuntimeSrcs), countof(kDosOsSrcs)
    };

    NobPool pool;
    nob_pool_init(&pool, jobs);
    for (isize b = 0; b < countof(kBatches); ++b) {
        for (isize i = 0; i < kCounts[b]; ++i) {
            const char *src = kBatches[b][i];
            isize k = n++;
            char dep[512];
            obj_paths(obj_dir, src, objs[k], 512, dep, (isize)sizeof(dep));
            link_objs[k] = objs[k];
            if (!nob_needs_rebuild_dep(objs[k], src, dep, stamp)) continue;
            NobCmd cmd = {0};
            nob_cmd_add(&cmd, cc, "-std=c11", "-Wall", "-Wextra", "-Wno-unused-parameter",
                        "-Wno-unused-function", "-Wno-missing-field-initializers", "-I.",
                        "-Os", "-DNDEBUG", "-ffunction-sections", "-fdata-sections");
            if (host_mock) {
                nob_cmd_add(&cmd, "-DOS_DOS_HOST_MOCK=1");
            } else {
                nob_cmd_add(&cmd, "-march=i586", "-mno-sse", "-mno-sse2", "-fno-exceptions");
            }
            nob_cmd_add(&cmd, "-MMD", "-MF", dep, "-c", src, "-o", objs[k]);
            char lbl[256];
            cstr_fmt(lbl, (isize)sizeof(lbl), "[CC %s] %s", tag, src);
            nob_pool_submit(&pool, &cmd, lbl);
            nob_cmd_free(&cmd);
        }
    }
    if (!nob_pool_finish(&pool)) return 0;

    const char *deps[44];
    isize nd = 0;
    for (isize i = 0; i < n && nd < 42; ++i) deps[nd++] = link_objs[i];
    deps[nd++] = stamp;
    if (!nob_needs_rebuild(out_bin, deps, nd)) {
        nob_print("[UP-TO-DATE] %s\n", out_bin);
        return 1;
    }
    NobCmd ld = {0};
    nob_cmd_push(&ld, cc);
    for (isize i = 0; i < n; ++i) nob_cmd_push(&ld, link_objs[i]);
    nob_cmd_add(&ld, "-o", out_bin, "-Wl,--gc-sections", "-s", "-lm");
    if (host_mock) nob_cmd_push(&ld, "-ldl");
    char ld_lbl[128];
    cstr_fmt(ld_lbl, (isize)sizeof(ld_lbl), "[LD] %s", out_bin);
    if (!run_cmd_free(&ld, ld_lbl)) return 0;
    i64 sz = nob_file_size(out_bin);
    if (sz > 0) nob_print("[OK] %s (%.1f KB)\n", out_bin, (f64)sz / 1024.0);
    return 1;
}
