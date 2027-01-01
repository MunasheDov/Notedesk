/*
 * NoteDesk Build Script (Pure C11, zero CMake, zero scripting dependencies).
 * Bootstrap: cc -std=c11 -O2 -I. -o nob nob.c  (Windows: gcc -std=c11 -O2 -I. -o nob.exe nob.c)
 * Targets: release/build (default), dev, debug, prof, test, test-core, verify-ui, bench-check,
 *          gen, lint, lint-strict, win, win-test, dist, ndpatch, install, kit-check, all, clean
 */

#include "base/nob.h"
#include "base/base_updater.h"
#include "app/note_version.h"
#include <time.h>

#ifndef _WIN32
#include <sys/stat.h>
#define HOST_OS   TARGET_LINUX
#define HOST_EXE  ""
#define ICON_LM   "-lm"
#else
#define HOST_OS   TARGET_WIN32
#define HOST_EXE  ".exe"
#define ICON_LM   0
#endif

static const char *const kAppCoreLogicSrcs[] = {
    "app/note_syntax.c", "app/note_doc.c", "app/note_undo.c", "app/note_wrap.c",
    "app/note_diff.c", "app/note_config.c", "app/note_spell_blob.c", "app/note_codecs.c",
};
static const char *const kAppUiSrcs[] = { "app/note_views.c", "app/note_popovers.c", "app/note_vis_3d.c", "app/note_sqlite_ui.c" };
static const char *const kAppRuntimeSrcs[] = { "app/note_jobs.c", "app/note_main.c" };
static const char *const kLinuxOsSrcs[] = {
    "platform/os_linux_font.c", "platform/os_linux_x11.c", "platform/os_linux_net.c",
    "platform/os_linux_sys.c", "platform/os_linux_img.c", "platform/os_linux_crash.c",
};
static const char *const kWinOsSrcs[] = {
    "platform/os_win32_window.c", "platform/os_win32_font.c",
    "platform/os_win32_net.c", "platform/os_win32_img.c", "platform/os_win32_crash.c",
};
#ifndef _WIN32
static const char *const kLinuxHeadlessOsSrcs[] = {
    "platform/os_linux_font.c", "platform/os_linux_sys.c", "platform/os_linux_crash.c",
};
#endif

typedef u32 TargetOS;
enum {
    TARGET_LINUX = 0,
    TARGET_WIN32 = 1,
};

typedef u32 BuildCfg;
enum {
    CFG_RELEASE = 0,
    CFG_TEST    = 1,
    CFG_DEBUG   = 2,
    CFG_PROFILE = 3,
};

static const char *os_dir_name(TargetOS os) {
    return (os == TARGET_WIN32) ? "win" : "linux";
}

static const char *cfg_dir_name(BuildCfg cfg) {
    if (cfg == CFG_DEBUG) return "debug";
    if (cfg == CFG_TEST) return "test";
    if (cfg == CFG_PROFILE) return "prof";
    return "release";
}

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

static const char *pick_env_or(const char *key, const char *def) {
    const char *env = getenv(key);
    return (env && env[0]) ? env : def;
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
    cstr_fmt(sig, (isize)sizeof(sig), "cc=%s os=%s cfg=%s tag=%s c11=v4",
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

static void append_common_cc_flags(NobCmd *cmd, TargetOS os, BuildCfg cfg, b32 is_linux_os) {
    nob_cmd_add(cmd, "-std=c11", "-Wall", "-Wextra", "-Wno-unused-parameter",
                "-Wno-unused-function", "-Wno-missing-field-initializers", "-I.");
    if (os == TARGET_LINUX && is_linux_os) nob_cmd_add(cmd, "-I/usr/include/freetype2");
    if (os == TARGET_WIN32) {
        nob_cmd_add(cmd, "-DWIN32_LEAN_AND_MEAN", "-D_WIN32_WINNT=0x0601", "-DCOBJMACROS",
                    "-fno-stack-protector", "-Wstack-usage=4096");
    }
    if (cfg == CFG_PROFILE) nob_cmd_add(cmd, "-DBASE_PROFILE=1");
    if (cfg == CFG_DEBUG) {
        nob_cmd_add(cmd, "-O0", "-g1");
        if (os == TARGET_LINUX) nob_cmd_add(cmd, "-fsanitize=address,undefined", "-fno-omit-frame-pointer");
    } else if (cfg == CFG_TEST) {
        nob_cmd_add(cmd, "-O1", "-DNDEBUG");
    } else {
        nob_cmd_add(cmd, "-Os", "-DNDEBUG", "-flto=auto",
                    "-fno-stack-protector", "-ffunction-sections", "-fdata-sections",
                    "-fmerge-all-constants", "-fno-ident");
        if (os == TARGET_LINUX) nob_cmd_add(cmd, "-fvisibility=hidden");
        if (os == TARGET_WIN32) nob_cmd_add(cmd, "-fno-omit-frame-pointer");
    }
}

static void submit_cc_batch(NobPool *pool, const char *cc, TargetOS os, BuildCfg cfg,
                            b32 is_linux_os, const char *extra_def, const char *obj_dir,
                            const char *stamp, const char *tag,
                            const char *const *srcs, isize n_srcs,
                            char objs[][512], const char **link_objs, isize *io_n) {
    for (isize i = 0; i < n_srcs; ++i) {
        isize k = (*io_n)++;
        char dep[512];
        obj_paths(obj_dir, srcs[i], objs[k], 512, dep, (isize)sizeof(dep));
        link_objs[k] = objs[k];
        if (!nob_needs_rebuild_dep(objs[k], srcs[i], dep, stamp)) continue;
        NobCmd cmd = {0};
        nob_cmd_push(&cmd, cc);
        append_common_cc_flags(&cmd, os, cfg, is_linux_os);
        if (extra_def && extra_def[0]) nob_cmd_push(&cmd, extra_def);
        nob_cmd_add(&cmd, "-MMD", "-MF", dep, "-c", srcs[i], "-o", objs[k]);
        char lbl[256];
        cstr_fmt(lbl, (isize)sizeof(lbl), "[CC %s] %s", tag, srcs[i]);
        nob_pool_submit(pool, &cmd, lbl);
        nob_cmd_free(&cmd);
    }
}

static void submit_os_srcs(NobPool *pool, const char *cc, TargetOS os, BuildCfg cfg,
                           const char *obj_dir, const char *stamp, const char *tag,
                           char objs[][512], const char **link_objs, isize *io_n) {
    const char *const *os_list = (os == TARGET_WIN32) ? kWinOsSrcs : kLinuxOsSrcs;
    isize os_cnt = (os == TARGET_WIN32) ? countof(kWinOsSrcs) : countof(kLinuxOsSrcs);
    submit_cc_batch(pool, cc, os, cfg, (os == TARGET_LINUX), 0, obj_dir, stamp, tag,
                    os_list, os_cnt, objs, link_objs, io_n);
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

static b32 run_clint_common(const char *src, const char *out_dir, const char *out_bin,
                            BuildCfg cfg, b32 is_test, b32 include_rep, b32 strict_rep) {
    if (!nob_mkdir_p(out_dir)) return 0;
    const char *cc = pick_cc(HOST_OS);
    const char *deps[] = {
        src, "tools/clint/clint.h", "tools/clint/clint_tables.h",
        "tools/clint/clint_scan.h", "tools/clint/clint_rep.h",
        "base/base.h", "base/base_str.h", "base/nob.h",
    };
    if (nob_needs_rebuild(out_bin, deps, countof(deps))) {
        NobCmd cmd = {0};
        nob_cmd_push(&cmd, cc);
        nob_cmd_add(&cmd, "-std=c11", "-Wall", "-Wextra", "-Wno-unused-function", "-I.");
        if (is_test && cfg == CFG_DEBUG) {
#ifndef _WIN32
            nob_cmd_add(&cmd, "-O1", "-g", "-fsanitize=address,undefined");
#else
            nob_cmd_add(&cmd, "-O1", "-g");
#endif
        } else if (is_test) {
            nob_cmd_add(&cmd, "-O2");
        } else {
            nob_cmd_add(&cmd, "-O2", "-s");
        }
        nob_cmd_add(&cmd, src, "-o", out_bin);
        char lbl[128];
        cstr_fmt(lbl, (isize)sizeof(lbl), "[CC] %s", out_bin);
        if (!run_cmd_free(&cmd, lbl)) return 0;
    }
    char *args[4];
    i32 argc_extra = 0;
    const char *rlbl = is_test
        ? ((cfg == CFG_DEBUG) ? "[TEST] test_clint (asan)" : "[TEST] test_clint")
        : "[LINT] build/tools/clint";
    if (!is_test && strict_rep) {
        args[argc_extra++] = "--strict-rep";
        args[argc_extra++] = "--rep-min";
        args[argc_extra++] = "100";
        rlbl = "[LINT] build/tools/clint --strict-rep --rep-min 100";
    } else if (!is_test && !include_rep) {
        args[argc_extra++] = "--no-rep";
        rlbl = "[LINT] build/tools/clint --no-rep";
    }
    return run_bin_args(out_bin, args, argc_extra, rlbl);
}

static b32 run_clint(b32 include_rep, b32 strict_rep) {
    return run_clint_common("tools/clint_cli.c", "build/tools", "build/tools/clint" HOST_EXE,
                            CFG_RELEASE, 0, include_rep, strict_rep);
}

static b32 run_clint_tests(BuildCfg cfg) {
#ifdef _WIN32
    return run_clint_common("tools/test_clint.c", "build/tests/win", "build/tests/win/test_clint.exe",
                            cfg, 1, 0, 0);
#else
    const char *dir = (cfg == CFG_DEBUG) ? "build/tests/debug" : "build/tests/release";
    const char *bin = (cfg == CFG_DEBUG) ? "build/tests/debug/test_clint" : "build/tests/release/test_clint";
    return run_clint_common("tools/test_clint.c", dir, bin, cfg, 1, 0, 0);
#endif
}

static b32 link_binary(const char *cc, TargetOS os, BuildCfg cfg, const char *out_bin,
                       const char *const *objs, isize n_objs, const char *stamp1,
                       const char *stamp2, b32 is_app) {
    const char *deps[48];
    isize n_deps = 0;
    for (isize i = 0; i < n_objs && n_deps < 46; ++i) deps[n_deps++] = objs[i];
    if (stamp1 && stamp1[0]) deps[n_deps++] = stamp1;
    if (stamp2 && stamp2[0]) deps[n_deps++] = stamp2;
    if (!nob_needs_rebuild(out_bin, deps, n_deps)) {
        if (is_app) nob_print("[UP-TO-DATE] %s\n", out_bin);
        return 1;
    }
    NobCmd cmd = {0};
    nob_cmd_push(&cmd, cc);
    for (isize i = 0; i < n_objs; ++i) nob_cmd_push(&cmd, objs[i]);
    nob_cmd_add(&cmd, "-o", out_bin);
    if (cfg == CFG_DEBUG) {
        if (os == TARGET_LINUX) nob_cmd_add(&cmd, "-fsanitize=address,undefined");
    } else if (cfg == CFG_RELEASE || cfg == CFG_PROFILE) {
        nob_cmd_add(&cmd, "-Os", "-flto=auto", "-flto-partition=one", "-Wl,--gc-sections", "-s");
        if (os == TARGET_LINUX) nob_cmd_add(&cmd, "-Wl,--build-id=none");
    }
    if (os == TARGET_WIN32) {
        if (is_app) {
            nob_cmd_add(&cmd,
                "-nostdlib", "-mwindows", "-Wl,-e,WinMainCRTStartup",
                "-Wl,--subsystem,windows:6.1",
                "-lkernel32", "-luser32", "-lgdi32", "-lshell32",
                "-lole32", "-lwinhttp", "-lwinmm", "-lpsapi"
            );
        } else {
            nob_cmd_add(&cmd, "-nostdlib", "-mconsole", "-Wl,-e,mainCRTStartup", "-lkernel32");
        }
    } else if (is_app) {
        nob_cmd_add(&cmd, "-ldl", "-lpthread");
    }
    char label[256];
    cstr_fmt(label, (isize)sizeof(label), "[LD] %s", out_bin);
    if (!run_cmd_free(&cmd, label)) return 0;
    if (is_app) {
        i64 sz = nob_file_size(out_bin);
        if (sz > 0) nob_print("[OK] %s (%.1f KB)\n", out_bin, (f64)sz / 1024.0);
    }
    return 1;
}

#ifndef _WIN32
static b32 run_linux_headless_bin(BuildCfg cfg, const char *shared_dir, const char *extra_dir,
                                  const char *extra_tag, const char *extra_def, b32 include_ui,
                                  const char *const *extra_srcs, isize n_extra,
                                  const char *out_dir, const char *out_bin, const char *run_lbl,
                                  i32 jobs, char **extra_argv, i32 extra_argc) {
    const char *cc = pick_cc(TARGET_LINUX);
    if (!nob_mkdir_p(shared_dir) || !nob_mkdir_p(extra_dir) || !nob_mkdir_p(out_dir)) return 0;
    char shared_stamp[256];
    char extra_stamp[256];
    char stag[32];
    sync_obj_stamp(shared_dir, cc, TARGET_LINUX, cfg, 0, shared_stamp, (isize)sizeof(shared_stamp));
    cstr_fmt(stag, (isize)sizeof(stag), "linux-%s", cfg_dir_name(cfg));
    const char *stamp2 = 0;
    const char *edir = shared_dir;
    const char *estamp = shared_stamp;
    const char *etag = stag;
    if (extra_tag) {
        sync_obj_stamp(extra_dir, cc, TARGET_LINUX, cfg, extra_tag, extra_stamp, (isize)sizeof(extra_stamp));
        stamp2 = extra_stamp;
        edir = extra_dir;
        estamp = extra_stamp;
        etag = extra_tag;
    }
    char objs[32][512];
    const char *link_objs[32];
    isize n = 0;
    NobPool pool;
    nob_pool_init(&pool, jobs);
    submit_cc_batch(&pool, cc, TARGET_LINUX, cfg, 0, 0, shared_dir, shared_stamp, stag,
                    kAppCoreLogicSrcs, countof(kAppCoreLogicSrcs), objs, link_objs, &n);
    if (include_ui) {
        submit_cc_batch(&pool, cc, TARGET_LINUX, cfg, 0, 0, shared_dir, shared_stamp, stag,
                        kAppUiSrcs, countof(kAppUiSrcs), objs, link_objs, &n);
    }
    submit_cc_batch(&pool, cc, TARGET_LINUX, cfg, 1, extra_tag ? "-DOS_HEADLESS_NO_DESKTOP=1" : 0,
                    edir, estamp, etag,
                    kLinuxHeadlessOsSrcs, countof(kLinuxHeadlessOsSrcs), objs, link_objs, &n);
    submit_cc_batch(&pool, cc, TARGET_LINUX, cfg, 0, extra_def, edir, estamp, etag,
                    extra_srcs, n_extra, objs, link_objs, &n);
    if (!nob_pool_finish(&pool)) return 0;
    if (!link_binary(cc, TARGET_LINUX, cfg, out_bin, link_objs, n, shared_stamp, stamp2, 1)) return 0;
    return run_bin_args(out_bin, extra_argv, extra_argc, run_lbl);
}
#endif

static b32 run_verify_ui_ex(BuildCfg cfg, b32 is_mcts, i32 jobs, char **extra_argv, i32 extra_argc) {
#ifdef _WIN32
    (void)cfg;
    (void)is_mcts;
    (void)jobs;
    (void)extra_argv;
    (void)extra_argc;
    return 1;
#else
    BuildCfg use_cfg = (cfg == CFG_DEBUG) ? CFG_DEBUG : CFG_TEST;
    static const char *const kVerifyOnly[] = { "app/note_views.c", "app/note_popovers.c", "app/note_vis_3d.c", "app/note_sqlite_ui.c", "app/verify_ui.c" };
    static const char *const kMctsOnly[] = { "app/note_views.c", "app/note_popovers.c", "app/note_vis_3d.c", "app/note_sqlite_ui.c", "app/test_mcts.c" };
    b32 dbg = (use_cfg == CFG_DEBUG);
    const char *out_bin = is_mcts ? (dbg ? "build/tests/debug/test_mcts" : "build/tests/release/test_mcts")
                                  : (dbg ? "build/tests/debug/ui_verify" : "build/tests/release/ui_verify");
    const char *lbl = is_mcts ? (dbg ? "[FUZZ-MCTS] build/tests/debug/test_mcts" : "[FUZZ-MCTS] build/tests/release/test_mcts")
                              : (dbg ? "[VERIFY-UI] build/tests/debug/ui_verify" : "[VERIFY-UI] build/tests/release/ui_verify");
    return run_linux_headless_bin(use_cfg,
        dbg ? "build/obj/linux-debug" : "build/obj/linux-test",
        dbg ? "build/obj/linux-verify-debug" : "build/obj/linux-verify",
        "verify", "-DBASE_UI_VERIFY=1", 0, is_mcts ? kMctsOnly : kVerifyOnly, countof(kVerifyOnly),
        dbg ? "build/tests/debug" : "build/tests/release", out_bin, lbl, jobs, extra_argv, extra_argc);
#endif
}

static b32 run_bench_check(i32 jobs, char **extra_argv, i32 extra_argc) {
#ifdef _WIN32
    (void)jobs;
    (void)extra_argv;
    (void)extra_argc;
    nob_print("[BENCH] bench-check is Linux-only; skipping\n");
    return 1;
#else
    if (nob_mtime_ns("app/bench_gate.c") < 0) {
        nob_print("[BENCH] app/bench_gate.c not found; skipping bench-check\n");
        return 1;
    }
    static const char *const kBenchMain[] = { "app/bench_gate.c" };
    return run_linux_headless_bin(CFG_RELEASE, "build/obj/linux-release", "build/obj/linux-release",
        0, 0, 1, kBenchMain, countof(kBenchMain), "build/tests/release",
        "build/tests/release/bench_gate", "[BENCH] build/tests/release/bench_gate",
        jobs, extra_argv, extra_argc);
#endif
}

static b32 build_target(TargetOS os, BuildCfg cfg, b32 build_app, b32 build_test, i32 jobs) {
    const char *os_name = os_dir_name(os);
    const char *cfg_name = cfg_dir_name(cfg);
    const char *cc = pick_cc(os);

    char obj_dir[256];
    char tag[64];
    cstr_fmt(obj_dir, (isize)sizeof(obj_dir), "build/obj/%s-%s", os_name, cfg_name);
    cstr_fmt(tag, (isize)sizeof(tag), "%s-%s", os_name, cfg_name);
    if (!nob_mkdir_p(obj_dir)) nob_die("failed to create %s", obj_dir);

    char stamp_path[300];
    sync_obj_stamp(obj_dir, cc, os, cfg, 0, stamp_path, (isize)sizeof(stamp_path));

    char obj_bufs[40][512];
    const char *all_objs[40];
    isize n_objs = 0;

    NobPool pool;
    nob_pool_init(&pool, jobs);
    submit_cc_batch(&pool, cc, os, cfg, 0, 0, obj_dir, stamp_path, tag,
                    kAppCoreLogicSrcs, countof(kAppCoreLogicSrcs), obj_bufs, all_objs, &n_objs);
    submit_cc_batch(&pool, cc, os, cfg, 0, 0, obj_dir, stamp_path, tag,
                    kAppUiSrcs, countof(kAppUiSrcs), obj_bufs, all_objs, &n_objs);
    isize n_core = n_objs;

    isize app_start = n_objs;
    if (build_app) {
        submit_cc_batch(&pool, cc, os, cfg, 0, 0, obj_dir, stamp_path, tag,
                        kAppRuntimeSrcs, countof(kAppRuntimeSrcs), obj_bufs, all_objs, &n_objs);
        submit_os_srcs(&pool, cc, os, cfg, obj_dir, stamp_path, tag, obj_bufs, all_objs, &n_objs);
    }
    isize app_end = n_objs;

    isize test_idx = -1;
    if (build_test) {
        static const char *const kTestMain[] = { "app/test_core.c" };
        test_idx = n_objs;
        submit_cc_batch(&pool, cc, os, cfg, 0, 0, obj_dir, stamp_path, tag,
                        kTestMain, countof(kTestMain), obj_bufs, all_objs, &n_objs);
    }
    if (!nob_pool_finish(&pool)) return 0;

    if (build_app) {
        char res_obj[512];
        res_obj[0] = 0;
        if (os == TARGET_WIN32) {
            cstr_fmt(res_obj, (isize)sizeof(res_obj), "%s/notedesk_res.o", obj_dir);
            const char *rc_deps[] = { "assets/notedesk.rc", "assets/notedesk.ico", "app/note_version.h" };
            if (nob_needs_rebuild(res_obj, rc_deps, countof(rc_deps))) {
                NobCmd rcmd = {0};
                nob_cmd_add(&rcmd, pick_windres(), "-I.", "-Iassets", "-O", "coff",
                            "-i", "assets/notedesk.rc", "-o", res_obj);
                if (!run_cmd_free(&rcmd, "[RC] assets/notedesk.rc")) return 0;
            }
        }
        const char *out_dir = "bin";
        const char *out_bin = "bin/notedesk";
        if (os == TARGET_WIN32) {
            out_bin = "bin/notedesk.exe";
        } else if (cfg == CFG_DEBUG) {
            out_dir = "build/debug";
            out_bin = "build/debug/notedesk";
        } else if (cfg == CFG_TEST) {
            out_dir = "build/dev";
            out_bin = "build/dev/notedesk";
        } else if (cfg == CFG_PROFILE) {
            out_dir = "build/prof";
            out_bin = "build/prof/notedesk_prof";
        }
        if (!nob_mkdir_p(out_dir)) return 0;

        const char *app_link[40];
        isize n_app = 0;
        for (isize i = 0; i < n_core; ++i) app_link[n_app++] = all_objs[i];
        for (isize i = app_start; i < app_end; ++i) app_link[n_app++] = all_objs[i];
        if (res_obj[0]) app_link[n_app++] = res_obj;
        if (!link_binary(cc, os, cfg, out_bin, app_link, n_app, stamp_path, 0, 1)) return 0;
    }

    if (build_test) {
        const char *t_dir = (os == TARGET_WIN32)
                                ? "build/tests/win"
                                : ((cfg == CFG_DEBUG) ? "build/tests/debug" : "build/tests/release");
        const char *t_bin = (os == TARGET_WIN32)
                                ? "build/tests/win/test_core.exe"
                                : ((cfg == CFG_DEBUG) ? "build/tests/debug/test_core"
                                                      : "build/tests/release/test_core");
        if (!nob_mkdir_p(t_dir)) return 0;
        all_objs[n_core] = all_objs[test_idx];
        if (!link_binary(cc, os, cfg, t_bin, all_objs, n_core + 1, stamp_path, 0, 0)) return 0;
    }

    return 1;
}

static b32 nob_copy_file(const char *src, const char *dst, b32 exec_perm) {
    isize len = 0;
    char *data = nob_read_file(src, &len);
    if (!data) {
        nob_print("[ERR] failed to read %s\n", src);
        return 0;
    }
    b32 ok = nob_write_file(dst, data, len);
    free(data);
    if (!ok) {
        nob_print("[ERR] failed to write %s\n", dst);
        return 0;
    }
#ifndef _WIN32
    if (exec_perm) chmod(dst, 0755);
#else
    (void)exec_perm;
#endif
    return 1;
}

static u64 compute_release_seq(void) {
    const char *env = getenv("NOTEDESK_RELEASE_SEQ");
    i64 ev = 0;
    if (env && env[0] && str_parse_i64(str_from_cstr(env), &ev) && ev > 0) {
        return (u64)ev;
    }
    static const u64 kVer[4] = { NOTE_VERSION_CSV };
    return kVer[0] * 1000000ULL + kVer[1] * 1000ULL + kVer[2];
}

static b32 hash_optional_delta(const char *env_key, const char *dist_dst,
                               char out_sha[UPD_SHA256_HEX_CAP], i64 *out_size) {
    const char *path = getenv(env_key);
    if (!path || !path[0]) return 0;
    isize len = 0;
    char *data = nob_read_file(path, &len);
    if (!data || len <= 0) {
        free(data);
        return 0;
    }
    upd_sha256_hex((const u8 *)data, (usize)len, out_sha);
    b32 copy_ok = cstr_eq(path, dist_dst) || nob_write_file(dist_dst, data, len);
    free(data);
    if (!copy_ok) return 0;
    *out_size = (i64)len;
    return 1;
}

static b32 hash_file_sha(const char *path, char out_sha[UPD_SHA256_HEX_CAP], isize *out_len) {
    char *data = nob_read_file(path, out_len);
    if (!data) return 0;
    upd_sha256_hex((const u8 *)data, (usize)(*out_len), out_sha);
    free(data);
    return 1;
}

static b32 run_dist(i32 jobs) {
    if (!build_target(TARGET_LINUX, CFG_RELEASE, 1, 0, jobs)) return 0;
    if (!build_target(TARGET_WIN32, CFG_RELEASE, 1, 0, jobs)) return 0;

    if (!nob_mkdir_p("dist/notedesk-linux/assets/fonts") ||
        !nob_mkdir_p("dist/notedesk-win64/assets/fonts")) {
        nob_print("[ERR] failed to create dist/ directories\n");
        return 0;
    }

    static const char *const kStaleDist[] = {
        "dist/notedesk-linux/notedesk-guest", "dist/notedesk-linux/notedesk-sqlite.so",
        "dist/notedesk-win64/notedesk-guest.exe", "dist/notedesk-win64/notedesk-sqlite.dll",
        "dist/notedesk-win64/notedesk.com", "dist/notedesk.com",
        "dist/notedesk-win64/notedesk-ctl.exe", "dist/notedesk-ctl.exe",
    };
    for (isize i = 0; i < countof(kStaleDist); ++i) nob_rm_rf(kStaleDist[i]);

    static const struct { const char *src; const char *dst; b32 exec; } kDistCopies[] = {
        { "bin/notedesk",           "dist/notedesk-linux/notedesk",           1 },
        { "bin/notedesk",           "dist/notedesk",                          1 },
        { "bin/notedesk.exe",       "dist/notedesk-win64/notedesk.exe",       0 },
        { "bin/notedesk.exe",       "dist/notedesk.exe",                      0 },
        { "assets/notedesk.png",    "dist/notedesk-linux/notedesk.png",       0 },
    };
    for (isize i = 0; i < countof(kDistCopies); ++i) {
        if (!nob_copy_file(kDistCopies[i].src, kDistCopies[i].dst, kDistCopies[i].exec)) return 0;
    }

    static const char *const kFonts[] = {
        "Arimo-Bold.ttf", "Arimo-Regular.ttf", "DroidSansFallbackFull.ttf.z",
        "JetBrainsMono-Regular.ttf", "Roboto-Bold.ttf", "Roboto-Regular.ttf",
    };
    for (isize i = 0; i < countof(kFonts); ++i) {
        char src[256];
        char dst_lin[256];
        char dst_win[256];
        cstr_fmt(src, (isize)sizeof(src), "assets/fonts/%s", kFonts[i]);
        cstr_fmt(dst_lin, (isize)sizeof(dst_lin), "dist/notedesk-linux/assets/fonts/%s", kFonts[i]);
        cstr_fmt(dst_win, (isize)sizeof(dst_win), "dist/notedesk-win64/assets/fonts/%s", kFonts[i]);
        if (!nob_copy_file(src, dst_lin, 0) || !nob_copy_file(src, dst_win, 0)) return 0;
    }

    static const char kDesktop[] =
        "[Desktop Entry]\nType=Application\nName=NoteDesk\n"
        "Comment=Native C11 Fast Notepad & Text Editor\nExec=./notedesk %F\n"
        "Icon=notedesk.png\nTerminal=false\nCategories=Utility;TextEditor;\nMimeType=text/plain;\n";
    if (!nob_write_file("dist/notedesk-linux/notedesk.desktop", kDesktop, (isize)sizeof(kDesktop) - 1)) return 0;

    isize lin_len = 0;
    isize win_len = 0;
    char lin_sha[UPD_SHA256_HEX_CAP];
    char win_sha[UPD_SHA256_HEX_CAP];
    if (!hash_file_sha("bin/notedesk", lin_sha, &lin_len) ||
        !hash_file_sha("bin/notedesk.exe", win_sha, &win_len)) return 0;

    isize cl_raw_len = 0;
    char *cl_raw = nob_read_file("CHANGELOG.md", &cl_raw_len);
    usize mcap = 2048u + (usize)UPD_CHANGELOG_CAP;
    char *manifest = (char *)calloc(1, mcap);
    if (!manifest) {
        free(cl_raw);
        return 0;
    }
    u64 seq = compute_release_seq();
    i64 expires_unix = (i64)time(0) + (i64)180 * 86400;
    isize mlen = cstr_fmt(manifest, (isize)mcap,
        "version = %s\nseq = %llu\nexpires_unix = %lld\nnotes = NoteDesk v%s\n"
        "linux_url = notedesk\nlinux_sha256 = %s\nlinux_size = %lld\n"
        "win_url = notedesk.exe\nwin_sha256 = %s\nwin_size = %lld\n",
        NOTE_VERSION_STR, seq, expires_unix, NOTE_VERSION_STR,
        lin_sha, (i64)lin_len, win_sha, (i64)win_len);

    const char *delta_from = getenv("NOTEDESK_DELTA_FROM");
    char lin_dsha[UPD_SHA256_HEX_CAP];
    char win_dsha[UPD_SHA256_HEX_CAP];
    i64 lin_dsize = 0;
    i64 win_dsize = 0;
    b32 has_lin_delta = 0;
    b32 has_win_delta = 0;
    if (delta_from && delta_from[0]) {
        has_lin_delta = hash_optional_delta("NOTEDESK_LINUX_DELTA", "dist/notedesk-linux.ndpatch",
                                            lin_dsha, &lin_dsize);
        has_win_delta = hash_optional_delta("NOTEDESK_WIN_DELTA", "dist/notedesk-win.ndpatch",
                                            win_dsha, &win_dsize);
        if (has_lin_delta || has_win_delta) {
            mlen += cstr_fmt(manifest + mlen, (isize)mcap - mlen, "delta_from = %s\n", delta_from);
            if (has_lin_delta) {
                mlen += cstr_fmt(manifest + mlen, (isize)mcap - mlen,
                    "linux_delta_url = notedesk-linux.ndpatch\n"
                    "linux_delta_sha256 = %s\nlinux_delta_size = %lld\n", lin_dsha, lin_dsize);
            }
            if (has_win_delta) {
                mlen += cstr_fmt(manifest + mlen, (isize)mcap - mlen,
                    "win_delta_url = notedesk-win.ndpatch\n"
                    "win_delta_sha256 = %s\nwin_delta_size = %lld\n", win_dsha, win_dsize);
            }
        }
    }
    if (cl_raw && cl_raw_len > 0) {
        Str rem = str_make(cl_raw, cl_raw_len);
        isize sec_start = -1;
        char *cl_out = (char *)calloc(1, (usize)UPD_CHANGELOG_CAP);
        isize cl_out_len = 0;
        isize pos = 0;
        while (pos <= rem.len) {
            isize eol = pos;
            while (eol < rem.len && rem.data[eol] != '\n') eol++;
            Str line = str_trim(str_slice(rem, pos, eol));
            b32 is_hdr = (pos < rem.len) && upd_changelog_parse_header(line, 0, 0);
            if ((is_hdr || pos == rem.len) && sec_start >= 0) {
                Str sec = str_trim(str_slice(rem, sec_start, pos));
                isize need = sec.len + (cl_out_len > 0 ? 2 : 0);
                if (sec.len > 0 && cl_out && cl_out_len + need < UPD_CHANGELOG_CAP) {
                    if (cl_out_len > 0) {
                        cl_out[cl_out_len++] = '\n';
                        cl_out[cl_out_len++] = '\n';
                    }
                    mem_copy(cl_out + cl_out_len, sec.data, (usize)sec.len);
                    cl_out_len += sec.len;
                } else if (sec.len > 0) {
                    break;
                }
            }
            if (is_hdr) sec_start = pos;
            if (pos == rem.len) break;
            pos = (eol < rem.len) ? (eol + 1) : rem.len;
        }
        if (cl_out && cl_out_len > 0 && mlen + cl_out_len + 16 < (isize)mcap) {
            cl_out[cl_out_len] = 0;
            mlen += cstr_fmt(manifest + mlen, (isize)mcap - mlen, "\n[changelog]\n%s\n", cl_out);
        }
        free(cl_out);
    }
    free(cl_raw);
    b32 wrote_ok = nob_write_file("dist/notedesk-manifest.ini", manifest, mlen);
    free(manifest);
    if (!wrote_ok) return 0;

    nob_print("[DIST] v%s (seq=%llu)\n  Linux: dist/notedesk (%lld bytes)\n  Win64: dist/notedesk.exe (%lld bytes)\n",
              NOTE_VERSION_STR, seq, (i64)lin_len, (i64)win_len);
    if (has_lin_delta) nob_print("  Linux delta (from %s): dist/notedesk-linux.ndpatch (%lld bytes)\n", delta_from, lin_dsize);
    if (has_win_delta) nob_print("  Win64 delta (from %s): dist/notedesk-win.ndpatch (%lld bytes)\n", delta_from, win_dsize);
    nob_print("  Manifest: dist/notedesk-manifest.ini\n");
    return 1;
}

static b32 run_install(i32 jobs) {
#ifdef _WIN32
    (void)jobs;
    nob_err("install target is Linux-only; on Windows run bin\\notedesk.exe --register\n");
    return 0;
#else
    if (!build_target(TARGET_LINUX, CFG_RELEASE, 1, 0, jobs)) return 0;
    const char *home = getenv("HOME");
    if (!home || !home[0]) {
        nob_err("HOME environment variable is not set\n");
        return 0;
    }
    char bin_dir[PATH_CAP];
    char dst_bin[PATH_CAP];
    cstr_fmt(bin_dir, (isize)sizeof(bin_dir), "%s/.local/bin", home);
    cstr_fmt(dst_bin, (isize)sizeof(dst_bin), "%s/notedesk", bin_dir);
    if (!nob_mkdir_p(bin_dir)) {
        nob_err("failed to create %s\n", bin_dir);
        return 0;
    }
    if (!nob_copy_file("bin/notedesk", dst_bin, 1)) return 0;
    char *reg_args[1] = { "--register" };
    if (!run_bin_args(dst_bin, reg_args, 1, "[INSTALL] register Open With")) return 0;
    nob_print("[INSTALL] installed %s\n", dst_bin);
    return 1;
#endif
}

static b32 build_kit_one(TargetOS os, BuildCfg cfg, const char *kit_dir, const char *os_dir,
                         const char *out_dir, const char *out_bin, i32 jobs) {
    if (!nob_mkdir_p(kit_dir) || !nob_mkdir_p(os_dir) || !nob_mkdir_p(out_dir)) return 0;
    const char *cc = pick_cc(os);
    char kit_stamp[256];
    char os_stamp[256];
    sync_obj_stamp(kit_dir, cc, os, cfg, "kit", kit_stamp, (isize)sizeof(kit_stamp));
    sync_obj_stamp(os_dir, cc, os, cfg, 0, os_stamp, (isize)sizeof(os_stamp));

    static const char *const kKitMain[] = { "examples/hello_kit.c" };
    const char *ktag = (os == TARGET_WIN32) ? "kit-win" : "kit-linux";
    const char *otag = (os == TARGET_WIN32) ? "win-release" : "linux-test";

    char objs[12][512];
    const char *link_objs[12];
    isize n = 0;

    NobPool pool;
    nob_pool_init(&pool, jobs);
    submit_cc_batch(&pool, cc, os, cfg, 0, 0, kit_dir, kit_stamp, ktag,
                    kKitMain, countof(kKitMain), objs, link_objs, &n);
    submit_os_srcs(&pool, cc, os, cfg, os_dir, os_stamp, otag, objs, link_objs, &n);
    if (!nob_pool_finish(&pool)) return 0;
    return link_binary(cc, os, cfg, out_bin, link_objs, n, kit_stamp, os_stamp, 1);
}

static b32 run_kit_check(b32 check_linux, b32 check_win, i32 jobs) {
    if (check_linux && !build_kit_one(TARGET_LINUX, CFG_TEST, "build/obj/kit-linux", "build/obj/linux-test",
                                      "build/tests/release", "build/tests/release/hello_kit", jobs)) {
        return 0;
    }
    if (check_win && !build_kit_one(TARGET_WIN32, CFG_RELEASE, "build/obj/kit-win", "build/obj/win-release",
                                    "build/tests/win", "build/tests/win/hello_kit.exe", jobs)) {
        return 0;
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

static b32 run_test_core_only(BuildCfg cfg) {
    b32 dbg = (cfg == CFG_DEBUG);
    return run_bin_args(dbg ? "./build/tests/debug/test_core" : "./build/tests/release/test_core", 0, 0,
                        dbg ? "[TEST] ./build/tests/debug/test_core (asan)" : "[TEST] ./build/tests/release/test_core");
}
static b32 run_test_suite(BuildCfg cfg, i32 jobs, char **extra_argv, i32 extra_argc) {
    return run_test_core_only(cfg) && run_clint_tests(cfg) && run_verify_ui_ex(cfg, 0, jobs, extra_argv, extra_argc);
}
static b32 run_post_build_checks(BuildCfg cfg, b32 do_test, b32 do_test_core, b32 do_verify_ui,
                                 i32 jobs, char **extra_argv, i32 extra_argc) {
    if (do_test) return run_test_suite(cfg, jobs, extra_argv, extra_argc);
    if (do_test_core && !run_test_core_only(cfg)) return 0;
    return do_verify_ui ? run_verify_ui_ex(cfg, 0, jobs, extra_argv, extra_argc) : 1;
}

static b32 run_qa_agent(i32 jobs, char **extra_argv, i32 extra_argc) {
    if (!build_target(HOST_OS, CFG_RELEASE, 1, 0, jobs)) return 0;
    NobCmd cmd = {0};
    nob_cmd_add(&cmd, "python3", "tools/qa_agent_runner.py");
    if (extra_argc <= 0) nob_cmd_push(&cmd, "--dry-run");
    for (i32 i = 0; i < extra_argc; ++i) nob_cmd_push(&cmd, extra_argv[i]);
    return run_cmd_free(&cmd, "[QA-AGENT] tools/qa_agent_runner.py");
}

static b32 run_ram_sweep(i32 jobs, char **extra_argv, i32 extra_argc) {
#ifdef _WIN32
    (void)jobs;
    (void)extra_argv;
    (void)extra_argc;
    nob_print("[RAM] ram-sweep is Linux-only; skipping\n");
    return 1;
#else
    if (!build_target(TARGET_LINUX, CFG_RELEASE, 1, 0, jobs)) return 0;
    char *args[32] = { "--ram-only", "--live" };
    i32 n = 2;
    for (i32 i = 0; i < extra_argc && n < 32; ++i) args[n++] = extra_argv[i];
    return run_bench_check(jobs, args, n);
#endif
}

enum {
    OPT_CLEAN = 0, OPT_GEN, OPT_LINT, OPT_LINT_STRICT, OPT_NO_LINT,
    OPT_DEV, OPT_DEBUG, OPT_PROF, OPT_RELEASE, OPT_TEST, OPT_TEST_CORE, OPT_VERIFY_UI, OPT_FUZZ_MCTS,
    OPT_BENCH_CHECK, OPT_RAM_SWEEP, OPT_QA_AGENT, OPT_WIN, OPT_WIN_TEST, OPT_DIST, OPT_NDPATCH,
    OPT_INSTALL, OPT_KIT_CHECK, OPT_ALL, OPT_COUNT
};

int main(int argc, char **argv) {
    NOB_SELF_REBUILD(argc, argv, "base/nob.h", "base/base.h", "base/base_str.h",
                     "base/base_updater.h", "app/note_version.h");

    b32 opt[OPT_COUNT] = {0};
    i32 jobs = 0;
    i32 extra_argc = 0;
    char **extra_argv = 0;

    static const struct { const char *name; i32 id; } kFlags[] = {
        { "clean", OPT_CLEAN }, { "gen", OPT_GEN }, { "lint", OPT_LINT },
        { "lint-strict", OPT_LINT_STRICT }, { "--no-lint", OPT_NO_LINT },
        { "dev", OPT_DEV }, { "debug", OPT_DEBUG }, { "prof", OPT_PROF },
        { "release", OPT_RELEASE }, { "build", OPT_RELEASE }, { "test", OPT_TEST },
        { "test-core", OPT_TEST_CORE }, { "verify-ui", OPT_VERIFY_UI }, { "fuzz-mcts", OPT_FUZZ_MCTS },
        { "bench-check", OPT_BENCH_CHECK }, { "ram-sweep", OPT_RAM_SWEEP }, { "qa-agent", OPT_QA_AGENT }, { "win", OPT_WIN }, { "windows", OPT_WIN },
        { "win-test", OPT_WIN_TEST }, { "dist", OPT_DIST }, { "ndpatch", OPT_NDPATCH },
        { "install", OPT_INSTALL }, { "kit-check", OPT_KIT_CHECK }, { "all", OPT_ALL },
    };

    for (i32 i = 1; i < argc; ++i) {
        const char *a = argv[i];
        if (cstr_eq(a, "--")) {
            extra_argv = argv + i + 1;
            extra_argc = argc - (i + 1);
            break;
        }
        if (cstr_eq(a, "-v") || cstr_eq(a, "--verbose")) {
            g_nob_verbose = 1;
            continue;
        }
        if (cstr_starts_with(a, "-j") && a[2]) {
            i64 jv = 0;
            if (str_parse_i64(str_from_cstr(a + 2), &jv)) jobs = (i32)jv;
            continue;
        }
        if (cstr_eq(a, "-h") || cstr_eq(a, "--help")) {
            nob_print("Usage: %s [release|build|dev|debug|prof|test|test-core|verify-ui|fuzz-mcts|bench-check|ram-sweep|qa-agent|gen|lint|lint-strict|win|win-test|dist|ndpatch|install|kit-check|all|clean] [-v] [-jN] [--no-lint] [-- <tool-args>]\n", argv[0]);
            return 0;
        }
        b32 matched = 0;
        for (isize k = 0; k < countof(kFlags); ++k) {
            if (cstr_eq(a, kFlags[k].name)) {
                opt[kFlags[k].id] = 1;
                matched = 1;
                break;
            }
        }
        if (!matched) nob_die("unknown argument '%s' (try --help)", a);
    }

    b32 has_build_cmd = 0;
    for (i32 k = OPT_DEV; k < OPT_COUNT; ++k) has_build_cmd |= opt[k];

    if (opt[OPT_CLEAN]) {
        nob_print("[CLEAN] build/ bin/\n");
        nob_rm_rf("build");
        nob_rm_rf("bin");
        if (!opt[OPT_GEN] && !opt[OPT_LINT] && !opt[OPT_LINT_STRICT] && !has_build_cmd) return 0;
    }
    if (!run_codegen(jobs)) return 1;
    if (opt[OPT_GEN] && !opt[OPT_LINT] && !opt[OPT_LINT_STRICT] && !has_build_cmd) return 0;
    if (!opt[OPT_NO_LINT] && !run_clint(opt[OPT_LINT] || opt[OPT_LINT_STRICT], opt[OPT_LINT_STRICT])) return 1;
    if ((opt[OPT_LINT] || opt[OPT_LINT_STRICT]) && !has_build_cmd) return 0;
    if (opt[OPT_NDPATCH] && !build_ndpatch()) return 1;
    if (opt[OPT_DIST]) return run_dist(jobs) ? 0 : 1;
    if (opt[OPT_INSTALL]) return run_install(jobs) ? 0 : 1;
    if (opt[OPT_KIT_CHECK]) return run_kit_check(!opt[OPT_WIN] || opt[OPT_RELEASE], opt[OPT_WIN], jobs) ? 0 : 1;
    if (opt[OPT_QA_AGENT]) return run_qa_agent(jobs, extra_argv, extra_argc) ? 0 : 1;

    if (opt[OPT_ALL]) {
        if (!build_target(TARGET_LINUX, CFG_RELEASE, 1, 0, jobs)) return 1;
        if (!build_target(TARGET_LINUX, CFG_TEST, 0, 1, jobs)) return 1;
        if (!run_test_suite(CFG_TEST, jobs, 0, 0)) return 1;
        if (!build_target(TARGET_WIN32, CFG_RELEASE, 1, 1, jobs)) return 1;
        return 0;
    }

    if (opt[OPT_FUZZ_MCTS]) return run_verify_ui_ex(opt[OPT_DEBUG] ? CFG_DEBUG : CFG_TEST, 1, jobs, extra_argv, extra_argc) ? 0 : 1;
    if (opt[OPT_VERIFY_UI] && !opt[OPT_RELEASE] && !opt[OPT_DEV] && !opt[OPT_TEST] && !opt[OPT_TEST_CORE] &&
        !opt[OPT_BENCH_CHECK] && !opt[OPT_WIN] && !opt[OPT_WIN_TEST]) {
        return run_verify_ui_ex(opt[OPT_DEBUG] ? CFG_DEBUG : CFG_TEST, 0, jobs, extra_argv, extra_argc) ? 0 : 1;
    }

    if (!has_build_cmd) {
#ifdef _WIN32
        opt[OPT_WIN] = 1;
#else
        opt[OPT_RELEASE] = 1;
#endif
    }

    if (opt[OPT_PROF]) {
        if (!build_target(TARGET_LINUX, CFG_PROFILE, 1, 0, jobs)) return 1;
        if (!build_prof_dump()) return 1;
    }

    b32 want_tc = opt[OPT_TEST] || opt[OPT_TEST_CORE];
    if (opt[OPT_DEBUG]) {
        b32 want_app = !want_tc || opt[OPT_RELEASE];
        if (!build_target(TARGET_LINUX, CFG_DEBUG, want_app, want_tc, jobs)) return 1;
        if (!run_post_build_checks(CFG_DEBUG, opt[OPT_TEST], opt[OPT_TEST_CORE], opt[OPT_VERIFY_UI], jobs, extra_argv, extra_argc)) return 1;
    } else {
        if (opt[OPT_RELEASE] && !build_target(TARGET_LINUX, CFG_RELEASE, 1, 0, jobs)) return 1;
        if ((opt[OPT_DEV] || want_tc) && !build_target(TARGET_LINUX, CFG_TEST, opt[OPT_DEV], want_tc, jobs)) return 1;
        if (!run_post_build_checks(CFG_TEST, opt[OPT_TEST], opt[OPT_TEST_CORE], opt[OPT_VERIFY_UI], jobs, extra_argv, extra_argc)) return 1;
    }

    if (opt[OPT_BENCH_CHECK] && !run_bench_check(jobs, extra_argv, extra_argc)) return 1;
    if (opt[OPT_RAM_SWEEP] && !run_ram_sweep(jobs, extra_argv, extra_argc)) return 1;

    if (opt[OPT_WIN] || opt[OPT_WIN_TEST]) {
        if (!build_target(TARGET_WIN32, CFG_RELEASE, opt[OPT_WIN], opt[OPT_WIN_TEST], jobs)) return 1;
    }

    return 0;
}
