#pragma once

/*
 * tools/nob_plugins.h — Companion tool & native plugin build helpers for nob.c
 *                       (Win64 CLI shims, notedesk-guest, and notedesk-sqlite).
 */

static const f64 NOB_PLUGINS_BYTES_PER_KB = 1024.0;

static b32 build_win_ctl_shims(const char *cc) {
    const char *deps[] = {
        "tools/notedesk_ctl_win.c", "platform/os_win32_pipe_io.h", "base/base_ipc_ctl.h",
        "base/base.h", "base/base_str.h",
    };
    if (nob_needs_rebuild("bin/notedesk.com", deps, countof(deps))) {
        NobCmd cmd = {0};
        nob_cmd_push(&cmd, cc);
        nob_cmd_add(&cmd, "-std=c11", "-Os", "-Wall", "-Wextra", "-Wno-unused-parameter",
                    "-Wno-unused-function", "-DWIN32_LEAN_AND_MEAN", "-D_WIN32_WINNT=0x0601",
                    "-fno-stack-protector", "-Wstack-usage=4096", "-ffunction-sections",
                    "-fdata-sections", "-I.", "-nostdlib", "-mconsole", "-Wl,-e,mainCRTStartup",
                    "-Wl,--gc-sections", "-s", "tools/notedesk_ctl_win.c",
                    "-lkernel32", "-lshell32", "-o", "bin/notedesk.com");
        if (!run_cmd_free(&cmd, "[CC] bin/notedesk.com")) return 0;
        i64 sz = nob_file_size("bin/notedesk.com");
        if (sz > 0) nob_print("[OK] bin/notedesk.com (%.1f KB)\n", (f64)sz / NOB_PLUGINS_BYTES_PER_KB);
    }
    const char *cdeps[] = { "bin/notedesk.com" };
    if (nob_needs_rebuild("bin/notedesk-ctl.exe", cdeps, countof(cdeps))) {
        if (!nob_copy_file("bin/notedesk.com", "bin/notedesk-ctl.exe", 0)) return 0;
    }
    return 1;
}

static b32 nob_build_plugin_artifact(NobCmd *cmd, const char *out_path, const char *lbl) {
    if (!run_cmd_free(cmd, lbl)) return 0;
    i64 sz = nob_file_size(out_path);
    if (sz > 0) nob_print("[OK] %s (%.1f KB)\n", out_path, (f64)sz / NOB_PLUGINS_BYTES_PER_KB);
    return 1;
}

static b32 build_sqlite_plugin(TargetOS os, const char *cc) {
    if (!nob_mkdir_p("bin")) return 0;
    const char *out_lib = (os == TARGET_WIN32) ? "bin/notedesk-sqlite.dll" : "bin/notedesk-sqlite.so";
    const char *deps[] = {
        "plugins/sqlite_plugin.c", "include/notedesk_plugin.h",
        "base/base.h", "base/base_str.h", "base/base_dl.h",
    };
    if (!nob_needs_rebuild(out_lib, deps, countof(deps))) return 1;
    NobCmd cmd = {0};
    nob_cmd_add(&cmd, cc, "-std=c11", "-Os", "-shared", "-Wall", "-Wextra",
                "-Wno-unused-parameter", "-Wno-unused-function", "-I.", "-Iinclude",
                "plugins/sqlite_plugin.c", "-o", out_lib);
    if (os == TARGET_WIN32) {
        nob_cmd_add(&cmd, "-fno-stack-protector", "-Wstack-usage=4096", "-s", "-lkernel32");
    } else {
        nob_cmd_add(&cmd, "-fPIC", "-fvisibility=hidden", "-s", "-ldl");
    }
    const char *lbl = (os == TARGET_WIN32) ? "[CC] bin/notedesk-sqlite.dll"
                                           : "[CC] bin/notedesk-sqlite.so";
    return nob_build_plugin_artifact(&cmd, out_lib, lbl);
}

static inline b32 dist_copy_plugins(void) {
    if (!nob_copy_file("bin/notedesk-sqlite.so", "dist/notedesk-linux/notedesk-sqlite.so", 1)) {
        return 0;
    }
    return nob_copy_file("bin/notedesk-sqlite.dll", "dist/notedesk-win64/notedesk-sqlite.dll", 0);
}

static b32 build_guest_host(TargetOS os, const char *cc) {
    if (!nob_mkdir_p("bin")) return 0;
    const char *out_bin = (os == TARGET_WIN32) ? "bin/notedesk-guest.exe" : "bin/notedesk-guest";
    const char *deps[] = {
        "tools/notedesk_guest.c", "include/notedesk_plugin.h", "base/base.h",
    };
    if (nob_needs_rebuild(out_bin, deps, countof(deps))) {
        NobCmd cmd = {0};
        nob_cmd_add(&cmd, cc, "-std=c11", "-Os", "-Wall", "-Wextra", "-Wno-unused-parameter",
                    "-Wno-unused-function", "-I.", "tools/notedesk_guest.c", "-o", out_bin);
        if (os == TARGET_WIN32) {
            nob_cmd_add(&cmd, "-DWIN32_LEAN_AND_MEAN", "-D_WIN32_WINNT=0x0601",
                        "-mconsole", "-s", "-lkernel32");
        } else {
            nob_cmd_add(&cmd, "-s", "-ldl");
        }
        const char *lbl = (os == TARGET_WIN32) ? "[CC] bin/notedesk-guest.exe"
                                               : "[CC] bin/notedesk-guest";
        if (!nob_build_plugin_artifact(&cmd, out_bin, lbl)) return 0;
    }
    return build_sqlite_plugin(os, cc);
}
