#pragma once

/*
 * Reusable IPC Control Batch & Response Helpers (Freestanding Pure C11).
 * Shared between in-app `--ctl` client and standalone CRT-free Win64 console wrapper.
 * Zero libc/POSIX headers, zero app-domain dependencies.
 */

#include "base_os.h"

enum {
    IPC_CTL_INIT_CAP = 4096,
    IPC_CTL_CHUNK    = 16384,
    IPC_CTL_GROW     = 2,
    IPC_CTL_HDR_CAP  = 32,
};

typedef isize (*IpcCtlReadFn)(u8 *dst, isize max_len, void *ctx);

static inline b32 ipc_ctl_append(u8 **buf, isize *len, isize *cap, const u8 *src, isize n) {
    if (n <= 0) return 1;
    if (*len > (isize)OS_IPC_LIT_MAX - n) return 0;
    isize need = *len + n;
    if (need > *cap) {
        isize ncap = (*cap > 0) ? *cap : (isize)IPC_CTL_INIT_CAP;
        while (ncap < need) {
            ncap = (ncap > (isize)OS_IPC_LIT_MAX / IPC_CTL_GROW)
                       ? (isize)OS_IPC_LIT_MAX : (ncap * IPC_CTL_GROW);
        }
        u8 *nb = (u8 *)os_mem_realloc(*buf, (usize)ncap + 1u);
        if (!nb) return 0;
        *buf = nb;
        *cap = ncap;
    }
    mem_copy(*buf + *len, src, (usize)n);
    *len += n;
    (*buf)[*len] = 0;
    return 1;
}

static inline b32 ipc_ctl_read_all(IpcCtlReadFn read_fn, void *ctx, u8 **out_buf, isize *out_len) {
    *out_buf = 0;
    *out_len = 0;
    isize cap = IPC_CTL_INIT_CAP;
    isize len = 0;
    u8 *buf = (u8 *)os_mem_alloc((usize)cap + 1u);
    if (!buf) return 0;
    if (read_fn) {
        for (;;) {
            if (cap - len < (isize)IPC_CTL_CHUNK && cap < (isize)OS_IPC_LIT_MAX) {
                isize ncap = isize_min(cap * (isize)IPC_CTL_GROW, (isize)OS_IPC_LIT_MAX);
                u8 *nb = (u8 *)os_mem_realloc(buf, (usize)ncap + 1u);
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
            isize got = read_fn(buf + len, isize_min((isize)IPC_CTL_CHUNK, avail), ctx);
            if (got <= 0) break;
            len += got;
        }
    }
    buf[len] = 0;
    *out_buf = buf;
    *out_len = len;
    return 1;
}

static inline b32 ipc_ctl_join_args(const char *const *args, isize argc, u8 **out_buf, isize *out_len) {
    *out_buf = 0;
    *out_len = 0;
    u8 *joined = 0;
    isize jlen = 0;
    isize jcap = 0;
    b32 ok = 1;
    for (isize i = 0; i < argc && ok; ++i) {
        if (i > 0) ok = ipc_ctl_append(&joined, &jlen, &jcap, (const u8 *)" ", 1);
        if (ok) {
            Str a = str_from_cstr(args[i]);
            ok = ipc_ctl_append(&joined, &jlen, &jcap, a.data, a.len);
        }
    }
    if (!ok) {
        os_mem_free(joined);
        return 0;
    }
    *out_buf = joined;
    *out_len = jlen;
    return 1;
}

static inline b32 ipc_ctl_resp_has_err(const u8 *resp, isize len) {
    if (!resp || len <= 0) return 1;
    isize p = 0;
    while (p < len) {
        isize eol = p;
        while (eol < len && resp[eol] != '\n') eol++;
        isize lend = eol;
        if (lend > p && resp[lend - 1] == '\r') lend--;
        Str line = str_make(resp + p, lend - p);
        p = (eol < len) ? (eol + 1) : len;
        if (str_starts_with(line, STR("DATA_BEGIN "))) {
            i64 dlen = 0;
            if (str_parse_i64(str_slice(line, STR("DATA_BEGIN ").len, line.len), &dlen) && dlen >= 0) {
                p = isize_min(len, p + (isize)dlen);
                if (p < len && resp[p] == '\r') p++;
                if (p < len && resp[p] == '\n') p++;
                while (p < len && resp[p] != '\n') p++;
                if (p < len) p++;
            }
            continue;
        }
        if (str_starts_with(line, STR("ERR "))) return 1;
    }
    return 0;
}

static inline isize ipc_ctl_next_stdin_tok(const u8 *buf, isize len, isize *io_pos, u8 *io_qm) {
    isize i = *io_pos;
    u8 qm = *io_qm;
    for (; i < len; ++i) {
        u8 ch = buf[i];
        if (qm == OS_IPC_Q_DBL) {
            if (ch == '\\' && i + 1 < len) {
                i++;
                continue;
            }
            if (ch == '"') qm = OS_IPC_Q_NONE;
            continue;
        }
        if (qm == OS_IPC_Q_SINGLE || qm == OS_IPC_Q_RAW) {
            if ((qm == OS_IPC_Q_SINGLE && ch == '\'') || (qm == OS_IPC_Q_RAW && ch == '"')) {
                qm = OS_IPC_Q_NONE;
            }
            continue;
        }
        if ((ch == 'r' || ch == 'R') && i + 1 < len && buf[i + 1] == '"' &&
            (i == 0 || ascii_is_space(buf[i - 1]) || buf[i - 1] == ';')) {
            qm = OS_IPC_Q_RAW;
            i++;
            continue;
        }
        if (ch == '"' || ch == '\'') {
            qm = (ch == '"') ? OS_IPC_Q_DBL : OS_IPC_Q_SINGLE;
            continue;
        }
        if (ch == '@' && i + 1 < len && buf[i + 1] == '-') {
            b32 lb = (i == 0 || ascii_is_space(buf[i - 1]) || buf[i - 1] == ';');
            b32 rb = (i + 2 == len || ascii_is_space(buf[i + 2]) || buf[i + 2] == ';');
            if (lb && rb) {
                *io_pos = i + 2;
                *io_qm = qm;
                return i;
            }
        }
    }
    *io_pos = len;
    *io_qm = qm;
    return IDX_NONE;
}

static inline b32 ipc_ctl_needs_stdin(const char *cmd_in, isize cmd_len) {
    if (!cmd_in || cmd_len <= 0) return 0;
    isize pos = 0;
    u8 qm = OS_IPC_Q_NONE;
    return ipc_ctl_next_stdin_tok((const u8 *)cmd_in, cmd_len, &pos, &qm) >= 0;
}

static inline b32 ipc_ctl_build_batch(const char *cmd_in, isize cmd_len,
                                      const u8 *stdin_data, isize stdin_len, b32 has_stdin,
                                      u8 **out_buf, isize *out_len) {
    if (!out_buf || !out_len) return 0;
    *out_buf = 0;
    *out_len = 0;
    u8 *req = 0;
    isize req_len = 0;
    isize req_cap = 0;
    b32 ok = 1;

    if (!cmd_in || cmd_len <= 0) {
        if (!has_stdin || !stdin_data || stdin_len <= 0) return 0;
        ok = ipc_ctl_append(&req, &req_len, &req_cap, stdin_data, stdin_len);
    } else if (!has_stdin) {
        ok = ipc_ctl_append(&req, &req_len, &req_cap, (const u8 *)cmd_in, cmd_len);
    } else {
        const u8 *src = (const u8 *)cmd_in;
        isize slen = (stdin_len > 0) ? stdin_len : 0;
        isize pos = 0;
        isize seg = 0;
        u8 qm = OS_IPC_Q_NONE;
        while (ok) {
            isize tok = ipc_ctl_next_stdin_tok(src, cmd_len, &pos, &qm);
            if (tok < 0) break;
            ok = ipc_ctl_append(&req, &req_len, &req_cap, src + seg, tok - seg);
            if (ok) {
                char hdr[IPC_CTL_HDR_CAP];
                isize hlen = cstr_fmt(hdr, (isize)sizeof(hdr), "@%lld\n", (i64)slen);
                ok = ipc_ctl_append(&req, &req_len, &req_cap, (const u8 *)hdr, hlen);
            }
            if (ok && stdin_data && slen > 0) {
                ok = ipc_ctl_append(&req, &req_len, &req_cap, stdin_data, slen);
            }
            seg = pos;
        }
        if (ok && seg < cmd_len) {
            ok = ipc_ctl_append(&req, &req_len, &req_cap, src + seg, cmd_len - seg);
        }
    }

    if (!ok || !req || req_len <= 0) {
        os_mem_free(req);
        return 0;
    }
    if (!os_ipc_batch_complete(req, req_len)) {
        Str end_s = STR("; END\n");
        if (!ipc_ctl_append(&req, &req_len, &req_cap, end_s.data, end_s.len)) {
            os_mem_free(req);
            return 0;
        }
    }
    *out_buf = req;
    *out_len = req_len;
    return 1;
}

static inline b32 ipc_ctl_build_from_argv(const char *const *args, isize argc,
                                          IpcCtlReadFn stdin_fn, void *stdin_ctx,
                                          u8 **out_buf, isize *out_len) {
    if (!out_buf || !out_len) return 0;
    *out_buf = 0;
    *out_len = 0;
    u8 *stdin_buf = 0;
    isize stdin_len = 0;
    if (argc <= 0) {
        if (!ipc_ctl_read_all(stdin_fn, stdin_ctx, &stdin_buf, &stdin_len)) return 0;
        b32 ok = ipc_ctl_build_batch(0, 0, stdin_buf, stdin_len, 1, out_buf, out_len);
        os_mem_free(stdin_buf);
        return ok;
    }
    u8 *joined = 0;
    isize jlen = 0;
    if (!ipc_ctl_join_args(args, argc, &joined, &jlen)) return 0;
    b32 need_in = ipc_ctl_needs_stdin((const char *)joined, jlen);
    b32 ok = 1;
    if (need_in) ok = ipc_ctl_read_all(stdin_fn, stdin_ctx, &stdin_buf, &stdin_len);
    if (ok) ok = ipc_ctl_build_batch((const char *)joined, jlen, stdin_buf, stdin_len, need_in, out_buf, out_len);
    os_mem_free(stdin_buf);
    os_mem_free(joined);
    return ok;
}
