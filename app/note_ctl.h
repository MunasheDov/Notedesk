#pragma once

/*
 * app/note_ctl.h — Built-In `notedesk --ctl` CLI Client Helpers (Pure C11).
 * Included exclusively by app/note_main.c.
 */

static b32 note_ctl_append(u8 **buf, isize *len, isize *cap, const u8 *src, isize n) {
    if (n <= 0) return 1;
    if (*len > (isize)OS_IPC_LIT_MAX - n) return 0;
    isize need = *len + n;
    if (need > *cap) {
        isize ncap = (*cap > 0) ? *cap : NOTE_CTL_INIT_CAP;
        while (ncap < need) {
            ncap = (ncap > (isize)OS_IPC_LIT_MAX / NOTE_CTL_GROW)
                       ? (isize)OS_IPC_LIT_MAX : (ncap * NOTE_CTL_GROW);
        }
        u8 *nb = (u8 *)os_mem_realloc(*buf, (usize)ncap + 1);
        if (!nb) return 0;
        *buf = nb;
        *cap = ncap;
    }
    mem_copy(*buf + *len, src, (usize)n);
    *len += n;
    (*buf)[*len] = 0;
    return 1;
}

static b32 note_ctl_read_stdin(u8 **out_buf, isize *out_len) {
    *out_buf = 0;
    *out_len = 0;
    isize cap = NOTE_CTL_INIT_CAP;
    isize len = 0;
    u8 *buf = (u8 *)os_mem_alloc((usize)cap + 1);
    if (!buf) return 0;
    for (;;) {
        if (cap - len < NOTE_CTL_CHUNK && cap < (isize)OS_IPC_LIT_MAX) {
            isize ncap = isize_min(cap * NOTE_CTL_GROW, (isize)OS_IPC_LIT_MAX);
            u8 *nb = (u8 *)os_mem_realloc(buf, (usize)ncap + 1);
            if (!nb) {
                os_mem_free(buf);
                return 0;
            }
            buf = nb;
            cap = ncap;
        }
        isize avail = cap - len;
        if (avail <= 0) {
            os_mem_free(buf);
            return 0;
        }
        isize got = os_stdio_read(buf + len, isize_min((isize)NOTE_CTL_CHUNK, avail));
        if (got <= 0) break;
        len += got;
    }
    buf[len] = 0;
    *out_buf = buf;
    *out_len = len;
    return 1;
}

static b32 note_ctl_resp_has_err(const u8 *resp, isize resp_len) {
    if (!resp || resp_len <= 0) return 1;
    isize p = 0;
    while (p < resp_len) {
        isize eol = p;
        while (eol < resp_len && resp[eol] != '\n') eol++;
        isize lend = eol;
        if (lend > p && resp[lend - 1] == '\r') lend--;
        Str line = str_make(resp + p, lend - p);
        p = (eol < resp_len) ? (eol + 1) : resp_len;
        if (str_starts_with(line, STR("DATA_BEGIN "))) {
            i64 dlen = 0;
            if (str_parse_i64(str_slice(line, STR("DATA_BEGIN ").len, line.len), &dlen) && dlen >= 0) {
                p = isize_min(resp_len, p + (isize)dlen);
                if (p < resp_len && resp[p] == '\r') p++;
                if (p < resp_len && resp[p] == '\n') p++;
                while (p < resp_len && resp[p] != '\n') p++;
                if (p < resp_len) p++;
            }
            continue;
        }
        if (str_starts_with(line, STR("ERR "))) return 1;
    }
    return 0;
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
    isize req_cap = 0;
    b32 build_ok = 1;
    if (!opts || opts->ctl_argc <= 0) {
        build_ok = note_ctl_read_stdin(&req, &req_len);
        req_cap = req_len;
    } else {
        u8 *joined = 0;
        isize jlen = 0;
        isize jcap = 0;
        for (isize i = 0; i < opts->ctl_argc && build_ok; ++i) {
            if (i > 0) build_ok = note_ctl_append(&joined, &jlen, &jcap, (const u8 *)" ", 1);
            if (build_ok) {
                Str a = str_from_cstr(opts->ctl_args[i]);
                build_ok = note_ctl_append(&joined, &jlen, &jcap, a.data, a.len);
            }
        }
        u8 *stdin_buf = 0;
        isize stdin_len = 0;
        b32 stdin_read = 0;
        u8 qm = NOTE_Q_NONE;
        isize seg = 0;
        for (isize i = 0; i < jlen && build_ok; ++i) {
            u8 ch = joined[i];
            if (qm == NOTE_Q_DBL) {
                if (ch == '\\' && i + 1 < jlen) {
                    i++;
                    continue;
                }
                if (ch == '"') qm = NOTE_Q_NONE;
                continue;
            }
            if (qm == NOTE_Q_SGL || qm == NOTE_Q_RAW) {
                if ((qm == NOTE_Q_SGL && ch == '\'') || (qm == NOTE_Q_RAW && ch == '"')) qm = NOTE_Q_NONE;
                continue;
            }
            if ((ch == 'r' || ch == 'R') && i + 1 < jlen && joined[i + 1] == '"' &&
                (i == 0 || ascii_is_space(joined[i - 1]) || joined[i - 1] == ';')) {
                qm = NOTE_Q_RAW;
                i++;
                continue;
            }
            if (ch == '"' || ch == '\'') {
                qm = (ch == '"') ? NOTE_Q_DBL : NOTE_Q_SGL;
                continue;
            }
            if (ch == '@' && i + 1 < jlen && joined[i + 1] == '-') {
                b32 lb = (i == 0 || ascii_is_space(joined[i - 1]) || joined[i - 1] == ';');
                b32 rb = (i + 2 == jlen || ascii_is_space(joined[i + 2]) || joined[i + 2] == ';');
                if (lb && rb) {
                    if (!stdin_read) {
                        build_ok = note_ctl_read_stdin(&stdin_buf, &stdin_len);
                        stdin_read = 1;
                    }
                    if (build_ok) build_ok = note_ctl_append(&req, &req_len, &req_cap, joined + seg, i - seg);
                    if (build_ok) {
                        char hdr[NOTE_CTL_HDR_CAP];
                        isize hlen = cstr_fmt(hdr, (isize)sizeof(hdr), "@%lld\n", (i64)stdin_len);
                        build_ok = note_ctl_append(&req, &req_len, &req_cap, (const u8 *)hdr, hlen);
                    }
                    if (build_ok && stdin_len > 0) build_ok = note_ctl_append(&req, &req_len, &req_cap, stdin_buf, stdin_len);
                    seg = i + 2;
                    i++;
                }
            }
        }
        if (build_ok && seg < jlen) build_ok = note_ctl_append(&req, &req_len, &req_cap, joined + seg, jlen - seg);
        os_mem_free(stdin_buf);
        os_mem_free(joined);
    }

    i32 rc = 1;
    u8 *resp = 0;
    isize resp_len = 0;
    if (!build_ok || !req || req_len <= 0) {
        Str err = STR("ERR CTL empty or oversized command\n");
        (void)os_stdio_write(err.data, err.len);
        goto ctl_done;
    }
    if (!os_ipc_batch_complete(req, req_len)) {
        Str end_s = STR("; END\n");
        if (!note_ctl_append(&req, &req_len, &req_cap, end_s.data, end_s.len)) {
            Str err = STR("ERR CTL request too large\n");
            (void)os_stdio_write(err.data, err.len);
            goto ctl_done;
        }
    }
    b32 ok = os_ipc_connect_send(ep, req, req_len, &resp, &resp_len);
    if (!ok) {
        char *ebuf = arena_push(scr.arena, char, NOTE_CTL_ERR_CAP);
        isize elen = cstr_fmt(ebuf, NOTE_CTL_ERR_CAP, "ERR cannot connect to NoteDesk agent IPC at %s\n", ep);
        if (elen > 0) (void)os_stdio_write((const u8 *)ebuf, elen);
        goto ctl_done;
    }
    if (resp && resp_len > 0) (void)os_stdio_write(resp, resp_len);
    rc = note_ctl_resp_has_err(resp, resp_len) ? 1 : 0;

ctl_done:
    os_mem_free(req);
    os_mem_free(resp);
    scratch_end(scr);
    os_scratch_release();
    return rc;
}
