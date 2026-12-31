#pragma once

/*
 * app/note_ctl.h — Built-In `notedesk --ctl` CLI Client Helpers (Pure C11).
 * Included exclusively by app/note_main.c.
 */

#include "base/base_ipc_ctl.h"

static isize note_ctl_stdin_read(u8 *dst, isize max_len, void *ctx) {
    (void)ctx;
    return os_stdio_read(dst, max_len);
}

static i32 note_run_ctl(const NoteCliOpts *opts) {
    ArenaTemp scr = scratch_begin(0, 0);
    char *ep = arena_push(scr.arena, char, PATH_CAP);
    if (opts && opts->ctl_ep && opts->ctl_ep[0]) {
        cstr_copy_cstr(ep, PATH_CAP, opts->ctl_ep);
    } else {
        char *cdir = arena_push(scr.arena, char, PATH_CAP);
        os_get_app_dir(OS_DIR_CACHE, "notedesk", cdir, PATH_CAP);
        note_default_ipc_endpoint(cdir, 0, ep, PATH_CAP);
    }

    u8 *req = 0;
    isize req_len = 0;
    const char *const *args = opts ? opts->ctl_args : 0;
    isize argc = opts ? opts->ctl_argc : 0;
    b32 build_ok = ipc_ctl_build_from_argv(args, argc, note_ctl_stdin_read, 0, &req, &req_len);

    i32 rc = 1;
    u8 *resp = 0;
    isize resp_len = 0;
    if (!build_ok || !req || req_len <= 0) {
        Str err = STR("ERR CTL empty or oversized command\n");
        (void)os_stdio_write(err.data, err.len);
        goto ctl_done;
    }
    b32 ok = os_ipc_connect_send(ep, req, req_len, &resp, &resp_len);
    if (!ok) {
        char *ebuf = arena_push(scr.arena, char, NOTE_CTL_ERR_CAP);
        isize elen = cstr_fmt(ebuf, NOTE_CTL_ERR_CAP, "ERR cannot connect to NoteDesk agent IPC at %s\n", ep);
        if (elen > 0) (void)os_stdio_write((const u8 *)ebuf, elen);
        goto ctl_done;
    }
    if (resp && resp_len > 0) (void)os_stdio_write(resp, resp_len);
    rc = ipc_ctl_resp_has_err(resp, resp_len) ? 1 : 0;

ctl_done:
    os_mem_free(req);
    os_mem_free(resp);
    scratch_end(scr);
    os_scratch_release();
    return rc;
}
