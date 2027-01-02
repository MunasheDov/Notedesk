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
    cstr_fmt(sig, (isize)sizeof(sig), "cc=%s os=%s cfg=%s tag=%s c11=v7",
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

static b32 build_host_tool(const char *cc, const char *src, const char *out_bin,
                           const char *const *deps, isize n_deps, const char *extra_flag) {
    if (!nob_needs_rebuild(out_bin, deps, n_deps)) return 1;
    NobCmd cmd = {0};
    nob_cmd_push(&cmd, cc);
    nob_cmd_add(&cmd, "-std=c11", "-O2", "-Wall", "-Wextra", "-I.", src);
    if (extra_flag && extra_flag[0]) nob_cmd_push(&cmd, extra_flag);
    nob_cmd_add(&cmd, "-o", out_bin);
    char label[128];
    cstr_fmt(label, (isize)sizeof(label), "[CC] %s", out_bin);
    return run_cmd_free(&cmd, label);
}

typedef struct {
    const char *src;
    const char *bin;
    const char *flag;
    const char *in_file;
    const char *out_file;
    const char *out_file2;
} GenTool;

static b32 run_codegen(i32 jobs) {
    if (!nob_mkdir_p("build/tools") || !nob_mkdir_p("gen")) return 0;
    const char *cc = pick_cc(HOST_OS);
    static const GenTool kGens[] = {
        { "tools/gen_containers.c", "build/tools/gen_containers" HOST_EXE, 0,       "app/containers.def",           "gen/containers.h",     0 },
        { "tools/gen_tweaks.c",     "build/tools/gen_tweaks" HOST_EXE,     0,       "app/tweaks.def",               "gen/tweaks.h",         0 },
        { "tools/gen_settings.c",   "build/tools/gen_settings" HOST_EXE,   0,       "app/settings.def",             "gen/settings_meta.h",  0 },
        { "tools/gen_changelog.c",  "build/tools/gen_changelog" HOST_EXE,  0,       "CHANGELOG.md",                 "gen/changelog_data.h", 0 },
        { "tools/gen_help.c",       "build/tools/gen_help" HOST_EXE,       0,       "docs/help/index.md",           "gen/help_docs.h",      0 },
        { "tools/gen_i18n.c",       "build/tools/gen_i18n" HOST_EXE,       0,       "assets/i18n/translations.csv", "gen/i18n_ids.h",       "gen/i18n_blob.h" },
        { "tools/gen_dict.c",       "build/tools/gen_dict" HOST_EXE,       0,       "assets/dict/en_core.txt",      "gen/spell_dict_blob.h", 0 },
        { "tools/gen_icon.c",       "build/tools/gen_icon" HOST_EXE,       ICON_LM, 0,                              0,                      0 },
    };
    b32 dirty_mask[countof(kGens)] = {0};
    NobPool pool;
    nob_pool_init(&pool, jobs);
    for (isize i = 0; i < countof(kGens); ++i) {
        if (kGens[i].in_file && kGens[i].out_file) {
            const char *sdeps[] = { kGens[i].in_file, kGens[i].src };
            static const char *const kHDeps[] = { "docs/help/modes.md", "docs/help/formats.md", "docs/help/plugins.md", "docs/help/plan9.md", "app/settings.def", "app/note_commands.h", "app/note_sheet_eval.h" };
            dirty_mask[i] = nob_needs_rebuild(kGens[i].out_file, sdeps, countof(sdeps)) ||
                            (kGens[i].out_file2 && nob_needs_rebuild(kGens[i].out_file2, sdeps, countof(sdeps))) ||
                            (cstr_eq(kGens[i].out_file, "gen/help_docs.h") && nob_needs_rebuild(kGens[i].out_file, kHDeps, countof(kHDeps)));
        } else {
            const char *ic_sdeps[] = { kGens[i].src };
            static const char *const kIcOut[] = { "assets/notedesk.ico", "assets/notedesk.png", "gen/icon_data.h" };
            for (isize k = 0; k < countof(kIcOut); ++k) dirty_mask[i] |= nob_needs_rebuild(kIcOut[k], ic_sdeps, countof(ic_sdeps));
        }
        if (!dirty_mask[i]) continue;
        const char *bdeps[] = { kGens[i].src, "base/nob.h", "base/base.h", "base/base_str.h", "base/base_i18n.h", "base/base_inflate.h" };
        if (!nob_needs_rebuild(kGens[i].bin, bdeps, countof(bdeps))) continue;
        NobCmd cmd = {0};
        nob_cmd_add(&cmd, cc, "-std=c11", "-O2", "-Wall", "-Wextra", "-I.", kGens[i].src);
        if (kGens[i].flag && kGens[i].flag[0]) nob_cmd_push(&cmd, kGens[i].flag);
        nob_cmd_add(&cmd, "-o", kGens[i].bin);
        char lbl[128];
        cstr_fmt(lbl, (isize)sizeof(lbl), "[CC] %s", kGens[i].bin);
        nob_pool_submit(&pool, &cmd, lbl);
        nob_cmd_free(&cmd);
    }
    if (!nob_pool_finish(&pool)) return 0;
    for (isize i = 0; i < countof(kGens); ++i) {
        if (!dirty_mask[i]) continue;
        if (kGens[i].in_file && kGens[i].out_file) {
            char *args[3] = { (char *)kGens[i].in_file, (char *)kGens[i].out_file, (char *)kGens[i].out_file2 };
            if (!run_bin_args(kGens[i].bin, args, kGens[i].out_file2 ? 3 : 2, 0)) return 0;
        } else if (!run_bin_args(kGens[i].bin, 0, 0, 0)) return 0;
    }
    return 1;
}

static b32 build_named_tool(const char *src, const char *hdr_dep, const char *out_bin, const char *flag) {
    const char *deps[] = { src, "base/nob.h", hdr_dep, "base/base.h", "base/base_str.h" };
    if (!nob_mkdir_p("build/tools")) return 0;
    return build_host_tool(pick_cc(HOST_OS), src, out_bin, deps, countof(deps), flag);
}

static b32 build_prof_dump(void) {
    return build_named_tool("tools/prof_dump.c", "base/base_prof.h", "build/tools/prof_dump" HOST_EXE, 0);
}

static b32 build_ndpatch(void) {
    return build_named_tool("tools/ndpatch.c", "base/base_updater.h", "build/tools/ndpatch" HOST_EXE, "-lz");
}

static b32 tool_in_path(const char *name) {
    const char *path = pick_env_or("PATH", "");
    if (!path[0]) return 0;
    char sep =
#ifdef _WIN32
        ';';
#else
        ':';
#endif
    const char *p = path;
    while (*p) {
        const char *q = p;
        while (*q && *q != sep) q++;
        isize dlen = (isize)(q - p);
        if (dlen > 0 && dlen < 384) {
            char cand[512];
            cstr_fmt(cand, (isize)sizeof(cand), "%.*s/%s", (i32)dlen, p, name);
            if (nob_mtime_ns(cand) >= 0) return 1;
        }
        p = (*q == sep) ? (q + 1) : q;
    }
    return 0;
}

static const char *pick_retro_tool(const char *env_key, const char *def_name,
                                   const char *home_rel, char *buf, isize cap) {
    const char *ev = pick_env_or(env_key, "");
    if (ev[0]) return ev;
    if (tool_in_path(def_name)) return def_name;
    const char *home = pick_env_or("HOME", "");
    if (home[0] && home_rel && home_rel[0]) {
        cstr_fmt(buf, cap, "%s/%s", home, home_rel);
        if (nob_mtime_ns(buf) >= 0) return buf;
    }
    return def_name;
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
    char cc_buf[512];
    char rc_buf[512];
    const char *cc = pick_retro_tool("WIN32_CC", "i686-w64-mingw32-gcc",
        ".local/opt/notedesk-retro/llvm-mingw/bin/i686-w64-mingw32-gcc", cc_buf, (isize)sizeof(cc_buf));
    const char *rc = pick_retro_tool("WIN32_RC", "i686-w64-mingw32-windres",
        ".local/opt/notedesk-retro/llvm-mingw/bin/i686-w64-mingw32-windres", rc_buf, (isize)sizeof(rc_buf));
    b32 is_clang = str_contains_nocase(str_from_cstr(cc), STR("llvm-mingw")) ||
                   str_contains_nocase(str_from_cstr(cc), STR("clang"));
    const char *obj_dir = "build/obj/win32-release";
    if (!nob_mkdir_p(obj_dir) || !nob_mkdir_p("bin")) return 0;

    char stamp[300];
    cstr_fmt(stamp, (isize)sizeof(stamp), "%s/.flags", obj_dir);
    char sig[256];
    cstr_fmt(sig, (isize)sizeof(sig), "cc=%s os=win32-x86 cfg=release c11=v7", cc);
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
                        "-Os", "-DNDEBUG", is_clang ? "-flto=thin" : "-flto=auto", "-fno-stack-protector",
                        "-fno-omit-frame-pointer", is_clang ? "-Wframe-larger-than=4096" : "-Wstack-usage=4096",
                        "-ffunction-sections", "-fdata-sections", "-fmerge-all-constants", "-fno-ident");
            if (is_clang) nob_cmd_add(&cmd, "-fno-builtin", "-Wno-sign-compare", "-Wno-unterminated-string-initialization");
            nob_cmd_add(&cmd, "-MMD", "-MF", dep, "-c", src, "-o", objs[k]);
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
    nob_cmd_add(&ld, "-o", out_bin, "-Os", is_clang ? "-flto=thin" : "-flto=auto",
                "-Wl,--gc-sections", "-s", "-nostdlib", "-mwindows",
                "-Wl,-e,_WinMainCRTStartup", "-Wl,--subsystem,windows:4.0",
                "-lkernel32", "-luser32", "-lgdi32", "-lshell32", "-lole32");
    if (!run_cmd_free(&ld, "[LD] bin/notedesk32.exe")) return 0;
    i64 sz = nob_file_size(out_bin);
    if (sz > 0) nob_print("[OK] %s (%.1f KB)\n", out_bin, (f64)sz / 1024.0);
    return 1;
}

static b32 build_dos_common(b32 host_mock, i32 jobs) {
    char dos_cc_buf[512];
    const char *cc = host_mock ? pick_cc(HOST_OS)
                               : pick_retro_tool("DOS_CC", "i586-pc-msdosdjgpp-gcc",
                                     ".local/opt/notedesk-retro/djgpp/bin/i586-pc-msdosdjgpp-gcc",
                                     dos_cc_buf, (isize)sizeof(dos_cc_buf));
    const char *obj_dir = host_mock ? "build/obj/dos-mock" : "build/obj/dos-release";
    const char *out_dir = host_mock ? "build/tests/release" : "bin";
    const char *out_bin = host_mock ? "build/tests/release/notedesk_dos_mock" : "bin/notedesk-dos.exe";
    const char *tag = host_mock ? "dos-mock" : "dos-dpmi";
    if (!nob_mkdir_p(obj_dir) || !nob_mkdir_p(out_dir)) return 0;

    char stamp[300];
    cstr_fmt(stamp, (isize)sizeof(stamp), "%s/.flags", obj_dir);
    char sig[256];
    cstr_fmt(sig, (isize)sizeof(sig), "cc=%s tag=%s c11=v7", cc, tag);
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
            nob_cmd_add(&cmd, cc, host_mock ? "-std=c11" : "-std=gnu11", "-Wall", "-Wextra",
                        "-Wno-unused-parameter", "-Wno-unused-function", "-Wno-missing-field-initializers", "-I.",
                        "-Os", "-DNDEBUG", "-ffunction-sections", "-fdata-sections");
            if (host_mock) {
                nob_cmd_add(&cmd, "-DOS_DOS_HOST_MOCK=1");
            } else {
                nob_cmd_add(&cmd, "-march=i586", "-mno-sse", "-mno-sse2", "-fno-exceptions", "-Duseconds_t=unsigned");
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
