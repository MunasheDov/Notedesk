#pragma once

/*
 * app/note_proj_search.h — Background Worker Project-Wide Find in Folder (Pure C11).
 *
 * Lazily allocated on v3->proj_search. Background worker via os_thread_spawn with
 * generation-based instant cancellation on keystrokes + bounded sync fallback when
 * mocked. Iterative heap-stack directory walk (depth cap 12, skips VCS/build/binary/>4MB).
 * Uses ONLY base/base_ui.h widgets (0 verify-ui violations), zero libc/POSIX, Win64 safe.
 */

#include "app/note_handles.h"
#include "app/note_ui.h"
#include "app/note_v3_ext.h"
#include "base/base_regex.h"

enum {
    NPS_MAX_HITS = 2000,         NPS_PREVIEW_CAP = 160,      NPS_MAX_DEPTH = 12,        NPS_MAX_FILE_BYTES = 4 * 1024 * 1024,
    NPS_FILE_INIT_CAP = 64,      NPS_FILE_MAX_CAP = NPS_MAX_HITS + 1,
    NPS_BIN_PROBE_BYTES = 512,   NPS_DIR_LIST_CAP = 512,     NPS_DIR_STACK_CAP = 2048,  NPS_SYNC_MAX_FILES = 256,
    NPS_SEL_PREFILL_MAX = 128,   NPS_WAKE_BATCH = 16,        NPS_SNIP_LEAD_CTX = 24,    NPS_SNIP_WIN_TRIG = 48,
    NPS_ELL_BYTES = 3,           NPS_MIN_HDR_H = 26,         NPS_ROW_H_DP = 24,         NPS_ROW_H_MIN = 18,
    NPS_QUERY_W_DP = 196,        NPS_QUERY_MIN_W = 96,       NPS_QUERY_W_DIV = 4,       NPS_GLOB_W_DP = 112,
    NPS_GLOB_MIN_W = 68,         NPS_GLOB_SHOW_MIN = 580,    NPS_BTN_PAD_DP = 10,       NPS_BTN_PAD_MIN = 6,
    NPS_GAP_XS = 2,              NPS_GAP_S = 4,              NPS_GAP_M = 8,             NPS_PAD_Y = 4,
    NPS_VBAR_MIN_W = 8,          NPS_WHEEL_ROWS = 3,         NPS_BADGE_MIN_W = 60,      NPS_LOC_MAX_DIV = 3,
    NPS_LOC_MIN_W = 80,          NPS_SNIP_GAP_X = 10,        NPS_SNIP_GAP_MIN = 6,      NPS_HL_PAD_Y = 2,
    NPS_LOC_BUF_CAP = 256,       NPS_WIN_DRIVE_LEN = 3,      NPS_VIS_ROWS_CAP = 128,    NPS_CANCEL_STEP = 64,
};

typedef struct {
    char file_path[PATH_CAP];
    char rel_path[PATH_CAP];
} NoteProjFile;

typedef struct {
    i64      line, byte_off;
    i32      col, match_len;
    NpsFileH file_h;
    u8       prev_lo, prev_hi;
    char     preview[NPS_PREVIEW_CAP];
} NoteProjHit;

BASE_STATIC_ASSERT(sizeof(NoteProjHit) <= 208, "NoteProjHit compact");

typedef struct {
    TextBox       query_box, glob_box;
    b32           case_sens, whole_word, regex, active, panel_open, searching;
    b32           folder_mode, focus_glob, worker_running, worker_has_handle, shutdown;
    b32           truncated, bad_regex, dirty_ui, req_pending;
    b32           req_case_sens, req_whole_word, req_regex;
    char          root_dir[PATH_CAP];
    ScrollState   scroll;
    OS_Mutex      lock;
    OS_Thread     worker;
    u64           gen, req_gen;
    NoteProjHit  *hits;
    NoteProjFile *files;
    i32           hit_cap, file_cap, file_count, files_scanned, hit_count, sel_idx;
    char          req_query[BASE_TEXTBOX_CAP];
    char          req_glob[BASE_TEXTBOX_CAP];
    char          req_root[PATH_CAP];
} NoteProjSearch;

static const NoteProjFile *nps_file_get(const NoteProjSearch *ps, NpsFileH h) {
    static const NoteProjFile kEmpty;
    if (!ps || !ps->files) return &kEmpty;
    return BASE_HANDLE_PTR(ps->files, h, ps->file_count);
}

typedef struct {
    char path[PATH_CAP];
    char rel[PATH_CAP];
    i32  depth;
} NpsDirFrame;

/* ---- Path, Glob & Preview Helpers ---- */

static inline b32 nps_is_sep(char ch) { return (ch == '/' || ch == '\\') ? 1 : 0; }
static inline char nps_dir_sep(const char *p) { return (p && cstr_find_char(p, '\\') && !cstr_find_char(p, '/')) ? '\\' : '/'; }
static inline b32 nps_is_word_byte(u8 ch) { return (ascii_is_alnum(ch) || ch == '_' || ch > (u8)ASCII_DEL) ? 1 : 0; }

static isize nps_trimmed_len(const char *path) {
    isize n = cstr_len(path);
    while (n > 1 && nps_is_sep(path[n - 1])) {
        if (n == NPS_WIN_DRIVE_LEN && ascii_is_alpha((u8)path[0]) && path[1] == ':') break;
        n--;
    }
    return n;
}

static b32 nps_parent_dir(const char *path, char *out, isize cap) {
    if (!path || !path[0] || !out || cap <= 1) return 0;
    isize n = nps_trimmed_len(path);
    isize last = n - 1;
    while (last >= 0 && !nps_is_sep(path[last])) last--;
    if (last < 0) return 0;
    if (last == 0) {
        if (n <= 1) return 0;
        cstr_copy(out, cap, str_make(path, 1));
        return 1;
    }
    if (last == 2 && ascii_is_alpha((u8)path[0]) && path[1] == ':') {
        if (n <= NPS_WIN_DRIVE_LEN) return 0;
        cstr_copy(out, cap, str_make(path, NPS_WIN_DRIVE_LEN));
        return 1;
    }
    cstr_copy(out, cap, str_make(path, last));
    return 1;
}
static Str nps_dir_leaf(const char *dir) {
    if (!dir || !dir[0]) return STR("Folder");
    isize n = nps_trimmed_len(dir);
    for (isize i = n - 1; i >= 0; --i) {
        if (nps_is_sep(dir[i]) && i + 1 < n) return str_make(dir + i + 1, n - i - 1);
    }
    return str_make(dir, n);
}
static b32 nps_is_skip_dir(Str name) {
    static const char *const kSkip[] = { ".git", ".hg", ".svn", "node_modules", "build", "bin", "dist", "target", "__pycache__", ".venv" };
    for (isize i = 0; i < countof(kSkip); ++i) {
        if (str_eq_cstr(name, kSkip[i])) return 1;
    }
    return 0;
}

static b32 nps_glob_match_one(Str pat, Str text) {
    isize pi = 0;
    isize ti = 0;
    isize star_p = IDX_NONE;
    isize star_t = 0;
    while (ti < text.len) {
        if (pi < pat.len && (pat.data[pi] == '?' ||
            ascii_lower(pat.data[pi]) == ascii_lower(text.data[ti]))) {
            pi++;
            ti++;
        } else if (pi < pat.len && pat.data[pi] == '*') {
            star_p = pi++;
            star_t = ti;
        } else if (star_p >= 0) {
            pi = star_p + 1;
            ti = ++star_t;
        } else {
            return 0;
        }
    }
    while (pi < pat.len && pat.data[pi] == '*') pi++;
    return (pi == pat.len) ? 1 : 0;
}

static b32 nps_glob_match_list(Str globs, Str name, Str rel) {
    globs = str_trim(globs);
    if (globs.len <= 0) return 1;
    isize p = 0;
    b32 any_pat = 0;
    while (p < globs.len) {
        while (p < globs.len && (globs.data[p] == ',' || globs.data[p] == ';' || ascii_is_space(globs.data[p]))) p++;
        if (p >= globs.len) break;
        isize start = p;
        while (p < globs.len && globs.data[p] != ',' && globs.data[p] != ';' && !ascii_is_space(globs.data[p])) p++;
        Str pat = str_slice(globs, start, p);
        if (pat.len <= 0) continue;
        any_pat = 1;
        b32 has_slash = 0;
        for (isize k = 0; k < pat.len; ++k) {
            if (pat.data[k] == '/' || pat.data[k] == '\\') has_slash = 1;
        }
        if (nps_glob_match_one(pat, has_slash ? rel : name)) return 1;
    }
    return any_pat ? 0 : 1;
}

static void nps_build_preview(Str line, isize rel_lo, isize rel_hi, NoteProjHit *hit) {
    isize lead = 0;
    while (lead < line.len && (line.data[lead] == ' ' || line.data[lead] == '\t')) lead++;
    Str tr = str_slice(line, lead, line.len);
    isize m_lo = isize_clamp(0, rel_lo - lead, tr.len);
    isize m_hi = isize_clamp(m_lo, rel_hi - lead, tr.len);

    isize ws = 0;
    b32 pfx_ell = 0;
    if (m_lo > NPS_SNIP_WIN_TRIG) {
        ws = isize_max(0, m_lo - NPS_SNIP_LEAD_CTX);
        while (ws < m_lo && (tr.data[ws] & UTF8_CONT_MASK) == UTF8_CONT_TAG) ws++;
        pfx_ell = (ws > 0) ? 1 : 0;
    }
    i32 out_n = 0;
    if (pfx_ell && out_n + NPS_ELL_BYTES < NPS_PREVIEW_CAP) {
        Str ell = STR("\xE2\x80\xA6");
        mem_copy(hit->preview, ell.data, (usize)ell.len);
        out_n = (i32)ell.len;
    }
    i32 plo = IDX_NONE;
    i32 phi = IDX_NONE;
    for (isize p = ws; p < tr.len && out_n < NPS_PREVIEW_CAP - 1;) {
        if (plo < 0 && p >= m_lo) plo = out_n;
        if (phi < 0 && p >= m_hi) phi = out_n;
        u8 b = tr.data[p];
        if (b < UTF8_ASCII_LIMIT) {
            hit->preview[out_n++] = (b < (u8)ASCII_SPACE || b == (u8)ASCII_DEL) ? ' ' : (char)b;
            p++;
            continue;
        }
        const u8 *up = tr.data + p;
        (void)utf8_next(&up, tr.data + tr.len);
        isize clen = (isize)(up - (tr.data + p));
        if (clen <= 0 || out_n + (i32)clen >= NPS_PREVIEW_CAP) break;
        mem_copy(hit->preview + out_n, tr.data + p, (usize)clen);
        out_n += (i32)clen;
        p += clen;
    }
    if (plo < 0) plo = out_n;
    if (phi < 0) phi = out_n;
    hit->preview[out_n] = 0;
    hit->prev_lo = (u8)i32_clamp(0, plo, out_n);
    hit->prev_hi = (u8)i32_clamp((i32)hit->prev_lo, phi, out_n);
}

/* ---- Background Worker Scan Engine ---- */

static b32 nps_is_cancelled(NoteProjSearch *ps, u64 my_gen) {
    os_mutex_lock(ps->lock);
    b32 cancel = (ps->shutdown || ps->gen != my_gen) ? 1 : 0;
    os_mutex_unlock(ps->lock);
    return cancel;
}

static NpsFileH nps_intern_file_locked(NoteProjSearch *ps, const char *full_path, const char *rel_path) {
    if (!ps->files || ps->file_count + 1 >= ps->file_cap) {
        if (ps->file_cap >= NPS_FILE_MAX_CAP) return nps_file_h_nil();
        i32 ncap = ps->file_cap > 0 ? i32_min(ps->file_cap * 2, NPS_FILE_MAX_CAP) : NPS_FILE_INIT_CAP;
        NoteProjFile *nf = (NoteProjFile *)os_mem_calloc((usize)ncap, sizeof(NoteProjFile));
        if (!nf) return nps_file_h_nil();
        if (ps->files && ps->file_count > 0) mem_copy(nf, ps->files, (usize)(ps->file_count + 1) * sizeof(NoteProjFile));
        os_mem_free(ps->files);
        ps->files = nf;
        ps->file_cap = ncap;
    }
    i32 slot = ++ps->file_count;
    cstr_copy_cstr(ps->files[slot].file_path, PATH_CAP, full_path);
    cstr_copy_cstr(ps->files[slot].rel_path, PATH_CAP, rel_path);
    return nps_file_h_make((u16)slot);
}

static b32 nps_emit_hit(NoteProjSearch *ps, u64 my_gen, const char *full_path, const char *rel_path,
                        NpsFileH *io_fh, i64 line_no, isize line_off, Str line, isize m0, isize m1,
                        NoteProjHit *tmp, i32 *io_since_wake) {
    tmp->line = line_no;
    tmp->col = (i32)m0;
    tmp->byte_off = (i64)(line_off + m0);
    tmp->match_len = (i32)(m1 - m0);
    nps_build_preview(line, m0, m1, tmp);

    b32 stored = 0;
    b32 wake = 0;
    os_mutex_lock(ps->lock);
    if (!ps->shutdown && ps->gen == my_gen) {
        if (ps->hit_count < ps->hit_cap && ps->hits) {
            if (nps_file_h_is_nil(*io_fh)) *io_fh = nps_intern_file_locked(ps, full_path, rel_path);
            if (nps_file_h_is_valid(*io_fh)) {
                tmp->file_h = *io_fh;
                ps->hits[ps->hit_count++] = *tmp;
                ps->dirty_ui = 1;
                stored = 1;
                if (++(*io_since_wake) >= NPS_WAKE_BATCH) {
                    *io_since_wake = 0;
                    wake = 1;
                }
            }
        } else {
            ps->truncated = 1;
            ps->dirty_ui = 1;
        }
    }
    os_mutex_unlock(ps->lock);
    if (wake) os_wake_event_loop();
    return stored;
}
static b32 nps_lit_eq(const u8 *a, const u8 *b, isize len, b32 cs) {
    if (cs) return mem_eq(a, b, (usize)len);
    for (isize i = 0; i < len; ++i) {
        if (ascii_lower(a[i]) != ascii_lower(b[i])) return 0;
    }
    return 1;
}
static b32 nps_word_ok(Str line, isize lo, isize hi) {
    if (hi <= lo) return 1;
    if (nps_is_word_byte(line.data[lo]) && lo > 0 && nps_is_word_byte(line.data[lo - 1])) return 0;
    if (nps_is_word_byte(line.data[hi - 1]) && hi < line.len && nps_is_word_byte(line.data[hi])) return 0;
    return 1;
}

static void nps_scan_file_buf(NoteProjSearch *ps, u64 my_gen, const char *full_path,
                              const char *rel_path, const u8 *data, isize len,
                              Str query, b32 cs, b32 ww, const BaseRegex *re,
                              NoteProjHit *tmp, i32 *io_since_wake) {
    isize probe = isize_min(len, (isize)NPS_BIN_PROBE_BYTES);
    for (isize i = 0; i < probe; ++i) {
        if (data[i] == 0u) return;
    }
    u8 first = (!re && query.len > 0) ? (cs ? query.data[0] : ascii_lower(query.data[0])) : 0u;
    BaseRegexSpan caps[BASE_REGEX_MAX_CAPS];
    NpsFileH fh = nps_file_h_nil();
    isize off = 0;
    i64 line_no = 0;

    while (off < len) {
        if ((line_no & (NPS_CANCEL_STEP - 1)) == 0 && nps_is_cancelled(ps, my_gen)) return;
        isize ls = off;
        while (off < len && data[off] != '\n') off++;
        isize le = off;
        if (off < len && data[off] == '\n') off++;
        if (le > ls && data[le - 1] == '\r') le--;
        Str line = str_make(data + ls, le - ls);

        if (re) {
            for (isize lp = 0; lp <= line.len;) {
                i32 ncaps = 0;
                if (!base_regex_find(re, line, lp, 1, 1, caps, &ncaps)) break;
                isize m0 = caps[0].start;
                isize m1 = caps[0].end;
                if (m0 < 0 || m1 < m0 || m1 > line.len) break;
                if (!ww || nps_word_ok(line, m0, m1)) {
                    if (!nps_emit_hit(ps, my_gen, full_path, rel_path, &fh, line_no, ls,
                                      line, m0, m1, tmp, io_since_wake)) return;
                }
                if (m1 > m0) lp = m1;
                else if (m0 >= line.len) break;
                else lp = m0 + 1;
            }
        } else if (query.len > 0 && line.len >= query.len) {
            isize lim = line.len - query.len;
            for (isize i = 0; i <= lim;) {
                u8 c0 = cs ? line.data[i] : ascii_lower(line.data[i]);
                if (c0 == first && nps_lit_eq(line.data + i, query.data, query.len, cs) &&
                    (!ww || nps_word_ok(line, i, i + query.len))) {
                    if (!nps_emit_hit(ps, my_gen, full_path, rel_path, &fh, line_no, ls,
                                      line, i, i + query.len, tmp, io_since_wake)) return;
                    i += query.len;
                    continue;
                }
                i++;
            }
        }
        line_no++;
    }
}

static void nps_scan_once(NoteProjSearch *ps, u64 my_gen, const char *root_dir,
                          Str query, Str globs, b32 cs, b32 ww, b32 use_regex, i32 max_files) {
    if (query.len <= 0 || !root_dir || !root_dir[0]) return;
    BaseRegex re;
    mem_zero(&re, sizeof(re));
    if (use_regex) {
        char err[ERR_CAP];
        if (!base_regex_compile(&re, query, !cs, err, (isize)sizeof(err))) {
            os_mutex_lock(ps->lock);
            if (ps->gen == my_gen) {
                ps->bad_regex = 1;
                ps->dirty_ui = 1;
            }
            os_mutex_unlock(ps->lock);
            return;
        }
    }

    NpsDirFrame *stack = (NpsDirFrame *)os_mem_alloc((usize)NPS_DIR_STACK_CAP * sizeof(NpsDirFrame));
    NpsDirFrame *cur = (NpsDirFrame *)os_mem_alloc(sizeof(NpsDirFrame));
    OS_DirEntry *ents = (OS_DirEntry *)os_mem_alloc((usize)NPS_DIR_LIST_CAP * sizeof(OS_DirEntry));
    NoteProjHit *tmp_hit = (NoteProjHit *)os_mem_calloc(1, sizeof(NoteProjHit));
    char *child_path = (char *)os_mem_alloc(PATH_CAP);
    char *child_rel = (char *)os_mem_alloc(PATH_CAP);
    if (!stack || !cur || !ents || !tmp_hit || !child_path || !child_rel) goto cleanup;

    i32 sp = 0;
    cstr_copy_cstr(stack[sp].path, PATH_CAP, root_dir);
    stack[sp].rel[0] = 0;
    stack[sp++].depth = 0;
    char sep = nps_dir_sep(root_dir);
    i32 files_done = 0;
    i32 since_wake = 0;

    while (sp > 0 && !nps_is_cancelled(ps, my_gen)) {
        if (max_files > 0 && files_done >= max_files) break;
        *cur = stack[--sp];
        isize n = os_fs_list_dir(cur->path, ents, NPS_DIR_LIST_CAP);
        for (isize i = 0; i < n && !nps_is_cancelled(ps, my_gen); ++i) {
            Str nm = str_from_cstr(ents[i].name);
            if (nm.len <= 0 || str_eq(nm, STR(".")) || str_eq(nm, STR(".."))) continue;

            isize plen = cstr_len(cur->path);
            if (plen > 0 && nps_is_sep(cur->path[plen - 1])) {
                cstr_fmt(child_path, PATH_CAP, "%s%s", cur->path, ents[i].name);
            } else {
                cstr_fmt(child_path, PATH_CAP, "%s%c%s", cur->path, sep, ents[i].name);
            }
            if (cur->rel[0]) cstr_fmt(child_rel, PATH_CAP, "%s/%s", cur->rel, ents[i].name);
            else cstr_copy_cstr(child_rel, PATH_CAP, ents[i].name);

            if (ents[i].is_dir) {
                if (!ents[i].is_symlink && cur->depth + 1 < NPS_MAX_DEPTH &&
                    sp < NPS_DIR_STACK_CAP && !nps_is_skip_dir(nm)) {
                    cstr_copy_cstr(stack[sp].path, PATH_CAP, child_path);
                    cstr_copy_cstr(stack[sp].rel, PATH_CAP, child_rel);
                    stack[sp++].depth = cur->depth + 1;
                }
                continue;
            }
            if (ents[i].size <= 0 || ents[i].size > NPS_MAX_FILE_BYTES) continue;
            if (!nps_glob_match_list(globs, nm, str_from_cstr(child_rel))) continue;

            u8 *fdata = 0;
            isize flen = 0;
            if (os_fs_read_file(child_path, NPS_MAX_FILE_BYTES, &fdata, &flen) && fdata && flen > 0) {
                nps_scan_file_buf(ps, my_gen, child_path, child_rel, fdata, flen, query,
                                  cs, ww, use_regex ? &re : 0, tmp_hit, &since_wake);
                os_mem_free(fdata);
            }
            files_done++;
            os_mutex_lock(ps->lock);
            b32 stop = (ps->gen != my_gen || ps->shutdown || ps->truncated) ? 1 : 0;
            if (ps->gen == my_gen) {
                ps->files_scanned = files_done;
                ps->dirty_ui = 1;
            }
            os_mutex_unlock(ps->lock);
            if (stop || (max_files > 0 && files_done >= max_files)) break;
        }
    }

cleanup:
    if (use_regex) base_regex_free(&re);
    os_mem_free(stack);
    os_mem_free(cur);
    os_mem_free(ents);
    os_mem_free(tmp_hit);
    os_mem_free(child_path);
    os_mem_free(child_rel);
}

static void nps_worker_main(void *arg) {
    NoteProjSearch *ps = (NoteProjSearch *)arg;
    char *qbuf = (char *)os_mem_alloc(BASE_TEXTBOX_CAP);
    char *gbuf = (char *)os_mem_alloc(BASE_TEXTBOX_CAP);
    char *rbuf = (char *)os_mem_alloc(PATH_CAP);
    if (!ps || !qbuf || !gbuf || !rbuf) goto done;
    for (;;) {
        os_mutex_lock(ps->lock);
        if (ps->shutdown || !ps->req_pending) {
            ps->searching = 0;
            ps->worker_running = 0;
            ps->dirty_ui = 1;
            os_mutex_unlock(ps->lock);
            os_wake_event_loop();
            break;
        }
        ps->req_pending = 0;
        u64 my_gen = ps->req_gen;
        b32 cs = ps->req_case_sens;
        b32 ww = ps->req_whole_word;
        b32 rx = ps->req_regex;
        cstr_copy_cstr(qbuf, BASE_TEXTBOX_CAP, ps->req_query);
        cstr_copy_cstr(gbuf, BASE_TEXTBOX_CAP, ps->req_glob);
        cstr_copy_cstr(rbuf, PATH_CAP, ps->req_root);
        os_mutex_unlock(ps->lock);
        nps_scan_once(ps, my_gen, rbuf, str_from_cstr(qbuf), str_from_cstr(gbuf), cs, ww, rx, 0);
    }
done:
    os_mem_free(qbuf);
    os_mem_free(gbuf);
    os_mem_free(rbuf);
}

/* ---- State Lifecycle & Request Dispatch ---- */

static NoteProjSearch *nps_ensure_state(NoteApp *app) {
    NoteAppV3State *v3 = note_app_v3_ensure(app);
    if (!v3) return 0;
    NoteProjSearch *ps = (NoteProjSearch *)v3->proj_search;
    if (!ps) {
        ps = (NoteProjSearch *)os_mem_calloc(1, sizeof(NoteProjSearch));
        if (!ps) return 0;
        ps->lock = os_mutex_create();
        ps->folder_mode = 1;
        v3->proj_search = ps;
    }
    return ps;
}

static void note_proj_search_free(NoteAppV3State *v3) {
    if (!v3 || !v3->proj_search) return;
    NoteProjSearch *ps = (NoteProjSearch *)v3->proj_search;
    os_mutex_lock(ps->lock);
    ps->shutdown = 1;
    ps->gen++;
    ps->req_pending = 0;
    os_mutex_unlock(ps->lock);
    if (ps->worker_has_handle) {
        os_thread_join(ps->worker);
        ps->worker_has_handle = 0;
    }
    os_mutex_destroy(ps->lock);
    os_mem_free(ps->hits);
    os_mem_free(ps->files);
    os_mem_free(ps);
    v3->proj_search = 0;
}

static void nps_resolve_root(const NoteApp *app, char *out, isize cap) {
    out[0] = 0;
    if (app && app->dir_browser) {
        const char *db_root = (const char *)app->dir_browser;
        if (db_root[0]) {
            cstr_copy_cstr(out, cap, db_root);
            out[nps_trimmed_len(out)] = 0;
            if (out[0]) return;
        }
    }
    if (app && app->tabs && app->active_tab >= 0 && app->active_tab < app->tab_count) {
        const NoteTab *tab = &app->tabs[app->active_tab];
        if (!tab->is_scratch && !tab->is_diff && !tab->is_virtual_doc && tab->path[0]) {
            if (nps_parent_dir(tab->path, out, cap) && out[0]) return;
        }
    }
    if (app && app->last_open_dir[0]) {
        cstr_copy_cstr(out, cap, app->last_open_dir);
        out[nps_trimmed_len(out)] = 0;
        if (out[0]) return;
    }
    if (os_get_home_dir(out, cap) && out[0]) {
        out[nps_trimmed_len(out)] = 0;
        return;
    }
    cstr_copy_cstr(out, cap, ".");
}

static void nps_start_scan(NoteApp *app, NoteProjSearch *ps) {
    if (!ps) return;
    ps->scroll.cur_y = 0.0f;
    ps->scroll.target_y = 0.0f;
    ps->scroll.vel_y = 0.0f;
    ps->sel_idx = 0;
    Str q = textbox_str(&ps->query_box);
    Str g = textbox_str(&ps->glob_box);

    b32 need_join = 0;
    b32 need_spawn = 0;
    os_mutex_lock(ps->lock);
    u64 new_gen = ++ps->gen;
    if (q.len > 0 && ps->root_dir[0] && !ps->hits) {
        ps->hits = (NoteProjHit *)os_mem_calloc((usize)NPS_MAX_HITS, sizeof(NoteProjHit));
        ps->hit_cap = ps->hits ? NPS_MAX_HITS : 0;
    }
    if (q.len > 0 && ps->root_dir[0] && !ps->files) {
        ps->files = (NoteProjFile *)os_mem_calloc((usize)NPS_FILE_INIT_CAP, sizeof(NoteProjFile));
        ps->file_cap = ps->files ? NPS_FILE_INIT_CAP : 0;
    }
    ps->hit_count = 0;
    ps->file_count = 0;
    ps->files_scanned = 0;
    ps->truncated = 0;
    ps->bad_regex = 0;
    ps->dirty_ui = 1;
    if (q.len <= 0 || !ps->root_dir[0]) {
        ps->req_pending = 0;
        ps->searching = 0;
        os_mutex_unlock(ps->lock);
        return;
    }
    ps->req_pending = 1;
    ps->req_gen = new_gen;
    ps->req_case_sens = ps->case_sens;
    ps->req_whole_word = ps->whole_word;
    ps->req_regex = ps->regex;
    cstr_copy(ps->req_query, BASE_TEXTBOX_CAP, q);
    cstr_copy(ps->req_glob, BASE_TEXTBOX_CAP, g);
    cstr_copy_cstr(ps->req_root, PATH_CAP, ps->root_dir);
    ps->searching = 1;
    if (!ps->worker_running) {
        need_join = ps->worker_has_handle ? 1 : 0;
        need_spawn = 1;
        ps->worker_running = 1;
    }
    os_mutex_unlock(ps->lock);

    if (need_join) {
        os_thread_join(ps->worker);
        ps->worker_has_handle = 0;
    }
    if (need_spawn) {
        OS_Thread th = os_thread_spawn(nps_worker_main, ps);
        if (th.h) {
            ps->worker = th;
            ps->worker_has_handle = 1;
        } else {
            os_mutex_lock(ps->lock);
            ps->req_pending = 0;
            ps->worker_running = 0;
            os_mutex_unlock(ps->lock);
            nps_scan_once(ps, new_gen, ps->root_dir, q, g, ps->case_sens,
                          ps->whole_word, ps->regex, NPS_SYNC_MAX_FILES);
            os_mutex_lock(ps->lock);
            ps->searching = 0;
            ps->dirty_ui = 1;
            os_mutex_unlock(ps->lock);
        }
    }
    if (app) app->immediate_redraw = 1;
}

void note_proj_search_open(NoteApp *app) {
    NoteProjSearch *ps = nps_ensure_state(app);
    if (!ps) return;
    note_app_close_popover(app, 1);
    nps_resolve_root(app, ps->root_dir, PATH_CAP);
    ps->case_sens = app->find_case_sensitive;
    ps->whole_word = app->find_whole_word;
    ps->regex = app->find_regex;
    ps->panel_open = 1;
    ps->active = 1;
    ps->folder_mode = 1;
    ps->focus_glob = 0;
    app->show_search_panel = 1;
    app->show_reveal_codes = 0;

    NoteTab *tab = note_app_active_tab(app);
    if (tab && !tab->is_diff && !tab->doc.is_binary) {
        i64 lo = 0;
        i64 hi = 0;
        if (doc_sel_range(&tab->doc, &lo, &hi) && hi - lo > 0 && hi - lo <= NPS_SEL_PREFILL_MAX) {
            u8 buf[NPS_SEL_PREFILL_MAX + 1];
            i64 n = doc_read_bytes(&tab->doc, lo, buf, hi - lo);
            b32 single = 1;
            for (i64 i = 0; i < n; ++i) {
                if (buf[i] == '\n' || buf[i] == '\r') single = 0;
            }
            if (single && n > 0) textbox_set(&ps->query_box, str_make(buf, (isize)n));
        }
    }
    textbox_select_all(&ps->query_box);
    app->focus = FOCUS_SEARCH_PANEL;
    app->fast_paint.valid = 0;
    app->immediate_redraw = 1;
    if (ps->query_box.len > 0) nps_start_scan(app, ps);
}

b32 note_proj_search_poll(NoteApp *app) {
    if (!app || !app->v3_app) return 0;
    NoteProjSearch *ps = (NoteProjSearch *)((NoteAppV3State *)app->v3_app)->proj_search;
    if (!ps) return 0;
    b32 changed = 0;
    b32 join_done = 0;
    os_mutex_lock(ps->lock);
    if (ps->dirty_ui) {
        ps->dirty_ui = 0;
        changed = 1;
    }
    if (!ps->worker_running && ps->worker_has_handle) join_done = 1;
    os_mutex_unlock(ps->lock);
    if (join_done) {
        os_thread_join(ps->worker);
        ps->worker_has_handle = 0;
    }
    return changed;
}

static b32 note_proj_search_is_folder_mode(const NoteApp *app) {
    if (!app || !app->v3_app) return 0;
    const NoteProjSearch *ps = (const NoteProjSearch *)((const NoteAppV3State *)app->v3_app)->proj_search;
    return (ps && ps->panel_open && ps->folder_mode) ? 1 : 0;
}

/* ---- Hit Navigation & Keyboard Input ---- */

static b32 nps_jump_to_hit(NoteApp *app, const char *file_path, i64 byte_off, i32 match_len) {
    if (!app || !file_path || !file_path[0]) return 0;
    i32 tidx = note_app_open_path(app, file_path, 0);
    if (tidx < 0 || !app->tabs || tidx >= app->tab_count) return 0;
    NoteTab *tab = &app->tabs[tidx];
    if (tab->is_diff) return 0;
    i64 lo = i64_clamp(0, byte_off, tab->doc.total_bytes);
    i64 hi = i64_clamp(lo, lo + (i64)match_len, tab->doc.total_bytes);
    doc_move_cursor(&tab->doc, lo, 0);
    if (hi > lo) doc_move_cursor(&tab->doc, hi, 1);
    tab->preferred_x_px = IDX_NONE;
    note_app_center_cursor(app, tab);
    app->focus = FOCUS_EDITOR;
    note_app_sync_window_title(app);
    app->fast_paint.valid = 0;
    app->immediate_redraw = 1;
    return 1;
}

static void nps_close_panel(NoteApp *app, NoteProjSearch *ps, b32 *out_redraw) {
    ps->panel_open = 0;
    ps->active = 0;
    app->show_search_panel = 0;
    if (app->focus == FOCUS_SEARCH_PANEL) app->focus = FOCUS_EDITOR;
    app->fast_paint.valid = 0;
    if (out_redraw) *out_redraw = 1;
}
static void nps_focus_box(NoteApp *app, NoteProjSearch *ps, b32 glob, b32 *out_redraw) {
    app->focus = FOCUS_SEARCH_PANEL;
    ps->focus_glob = glob;
    app->anchors.textbox_clicked = 1;
    if (out_redraw) *out_redraw = 1;
}

static b32 note_proj_search_handle_input(NoteApp *app, const OS_Input *inp, b32 *out_redraw) {
    if (!app || !inp || !app->show_search_panel || app->focus != FOCUS_SEARCH_PANEL) return 0;
    if (!note_proj_search_is_folder_mode(app)) return 0;
    NoteProjSearch *ps = nps_ensure_state(app);
    if (!ps) return 0;

    os_mutex_lock(ps->lock);
    i32 hcnt = ps->hit_count;
    os_mutex_unlock(ps->lock);

    if (!inp->ime_active) {
        for (isize i = 0; i < inp->key_count; ++i) {
            OS_Key k = inp->keys[i].key;
            if (k == OS_KEY_ESCAPE) {
                nps_close_panel(app, ps, out_redraw);
                return 1;
            }
            if (k == OS_KEY_TAB) {
                ps->focus_glob = !ps->focus_glob;
                textbox_select_all(ps->focus_glob ? &ps->glob_box : &ps->query_box);
                if (out_redraw) *out_redraw = 1;
                return 1;
            }
            if (k == OS_KEY_DOWN && hcnt > 0) {
                ps->sel_idx = i32_min(hcnt - 1, ps->sel_idx + 1);
                if (out_redraw) *out_redraw = 1;
            } else if (k == OS_KEY_UP && hcnt > 0) {
                ps->sel_idx = i32_max(0, ps->sel_idx - 1);
                if (out_redraw) *out_redraw = 1;
            }
        }
    }

    TextBox *tb = ps->focus_glob ? &ps->glob_box : &ps->query_box;
    b32 submit = 0;
    if (textbox_handle_input(tb, inp, &app->frame, &submit)) {
        nps_start_scan(app, ps);
        if (out_redraw) *out_redraw = 1;
    }
    if (submit && hcnt > 0) {
        char *fpath = arena_push_raw(&app->frame, char, PATH_CAP);
        i64 boff = 0;
        i32 mlen = 0;
        b32 ok = 0;
        os_mutex_lock(ps->lock);
        if (fpath && ps->hit_count > 0 && ps->hits) {
            const NoteProjHit *p = &ps->hits[i32_clamp(0, ps->sel_idx, ps->hit_count - 1)];
            cstr_copy_cstr(fpath, PATH_CAP, nps_file_get(ps, p->file_h)->file_path);
            boff = p->byte_off;
            mlen = p->match_len;
            ok = 1;
        }
        os_mutex_unlock(ps->lock);
        if (ok && nps_jump_to_hit(app, fpath, boff, mlen) && out_redraw) *out_redraw = 1;
    }
    return 1;
}

/* ---- Bottom Docked Panel Renderer (100% base_ui.h Widgets) ---- */

static inline i32 nps_btn_w(f32 z, i32 fpx, Str lbl) { return os_text_width(OS_FONT_BOLD, fpx, lbl) + ui_sc(z, (f32)NPS_BTN_PAD_DP, NPS_BTN_PAD_MIN); }
static void nps_flag_toggle(NoteUi *ui, NoteProjSearch *ps, Rect *io_row, i32 f12, i32 gap_s, Str lbl, Str tip, b32 *ps_flag, b32 *app_flag) {
    Rect br = rect_cut_left(io_row, nps_btn_w(ui->f.scale, f12, lbl));
    UiBtnResult res = ui_button(&ui->f, br, lbl, f12, 1, *ps_flag, 1, 0);
    if (res.hovered && tip.len > 0) {
        ui->app->anchors.hit_tooltip = 1;
        note_set_hover_tooltip(ui->app, tip, br.x + br.w / 2, br.y + br.h, 1, ui->now_sec);
    }
    if (res.clicked) {
        *ps_flag = !(*ps_flag);
        *app_flag = *ps_flag;
        nps_start_scan(ui->app, ps);
        if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
    }
    (void)rect_cut_left(io_row, gap_s);
}

static void nps_draw_header(NoteUi *ui, NoteProjSearch *ps, Rect hdr_r, i32 f12,
                            i32 hit_cnt, i32 files_sc, b32 searching, b32 trunc, b32 bad_re) {
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;
    OS_FontMetrics fm12 = os_font_metrics(OS_FONT_REGULAR, f12);
    i32 gap_s = ui_sc(z, (f32)NPS_GAP_S, NPS_GAP_XS);
    i32 gap_m = ui_sc(z, (f32)NPS_GAP_M, NPS_GAP_S);
    draw_rect_fill(c, hdr_r, th->bar_bg);
    draw_rect_fill(c, rect_get_bottom(hdr_r, 1), th->bar_border);
    Rect row = rect_pad_xy(hdr_r, gap_m, ui_sc(z, (f32)NPS_PAD_Y, NPS_GAP_XS));

    Rect tab_pill = rect_cut_left(&row, nps_btn_w(z, f12, STR("Open Tabs")));
    if (ui_button(&ui->f, tab_pill, STR("Open Tabs"), f12, 1, !ps->folder_mode, !ps->folder_mode, 0).clicked) {
        ps->folder_mode = 0;
        if (ps->query_box.len > 0 && app->search_panel_box.len == 0) textbox_set(&app->search_panel_box, textbox_str(&ps->query_box));
        app->focus = FOCUS_SEARCH_PANEL;
        app->fast_paint.valid = 0;
        if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
    }
    (void)rect_cut_left(&row, NPS_GAP_XS);
    Rect fld_pill = rect_cut_left(&row, nps_btn_w(z, f12, STR("Folder")));
    if (ui_button(&ui->f, fld_pill, STR("Folder"), f12, 1, ps->folder_mode, ps->folder_mode, 0).clicked) {
        ps->folder_mode = 1;
        if (!ps->root_dir[0]) nps_resolve_root(app, ps->root_dir, PATH_CAP);
        app->focus = FOCUS_SEARCH_PANEL;
        nps_start_scan(app, ps);
        if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
    }
    (void)rect_cut_left(&row, gap_s);
    i32 qw = i32_min(ui_sc(z, (f32)NPS_QUERY_W_DP, NPS_QUERY_MIN_W), i32_max(NPS_QUERY_MIN_W, row.w / NPS_QUERY_W_DIV));
    Rect q_r = rect_cut_left(&row, qw);
    Rect q_clr = (ps->query_box.len > 0 && q_r.w > q_r.h * 2) ? rect_cut_right(&q_r, q_r.h) : rect_make(0, 0, 0, 0);
    if (ui_textbox(&ui->f, q_r, &ps->query_box, STR("Find in folder\xE2\x80\xA6"), app->focus == FOCUS_SEARCH_PANEL && !ps->focus_glob)) {
        nps_focus_box(app, ps, 0, ui->f.needs_redraw);
    }
    if (q_clr.w > 0 && ui_icon_button(&ui->f, q_clr, DRAW_ICON_CLOSE, 1, 0, 0, 1).clicked) {
        textbox_clear(&ps->query_box);
        nps_start_scan(app, ps);
        nps_focus_box(app, ps, 0, ui->f.needs_redraw);
    }
    (void)rect_cut_left(&row, gap_s);
    if (hdr_r.w >= NPS_GLOB_SHOW_MIN) {
        Rect g_r = rect_cut_left(&row, ui_sc(z, (f32)NPS_GLOB_W_DP, NPS_GLOB_MIN_W));
        if (ui_textbox(&ui->f, g_r, &ps->glob_box, STR("Files (*.c)"), app->focus == FOCUS_SEARCH_PANEL && ps->focus_glob)) {
            nps_focus_box(app, ps, 1, ui->f.needs_redraw);
        }
        (void)rect_cut_left(&row, gap_s);
    }
    nps_flag_toggle(ui, ps, &row, f12, gap_s, STR("Aa"), STR("Match Case"), &ps->case_sens, &app->find_case_sensitive);
    nps_flag_toggle(ui, ps, &row, f12, gap_s, STR("W"), STR("Match Whole Word"), &ps->whole_word, &app->find_whole_word);
    nps_flag_toggle(ui, ps, &row, f12, 0, STR(".*"), STR("Regular Expression"), &ps->regex, &app->find_regex);
    Rect cls_r = rect_cut_right(&row, row.h);
    if (ui_icon_button(&ui->f, cls_r, DRAW_ICON_CLOSE, 1, 0, 0, 1).clicked) nps_close_panel(app, ps, ui->f.needs_redraw);

    if (row.w > NPS_BADGE_MIN_W) {
        (void)rect_cut_left(&row, gap_m);
        Str leaf = nps_dir_leaf(ps->root_dir);
        Color bcol = bad_re || (ps->query_box.len > 0 && !searching && hit_cnt == 0) ? th->danger_fg : th->muted_text;
        Str badge = bad_re ? STR("Invalid regex") : (ps->query_box.len <= 0 ? str_fmt(&app->frame, "in %.*s/", (i32)leaf.len, leaf.cdata) : (searching ? str_fmt(&app->frame, "Searching %.*s/\xE2\x80\xA6 (%d in %d files)", (i32)leaf.len, leaf.cdata, hit_cnt, files_sc) : str_fmt(&app->frame, "%d%s match%s in %d file%s (%.*s/)", hit_cnt, trunc ? "+" : "", hit_cnt == 1 ? "" : "es", files_sc, files_sc == 1 ? "" : "s", (i32)leaf.len, leaf.cdata)));
        char *ell_b = arena_push_raw(&app->frame, char, NOTE_STATUS_CAP);
        Str show = ui_ellipsize_text(badge, OS_FONT_REGULAR, f12, row.w, ell_b, NOTE_STATUS_CAP);
        if (show.len > 0) {
            canvas_push_clip(c, row);
            draw_text(c, OS_FONT_REGULAR, f12, row.x, row.y + (row.h - fm12.line_height) / 2, show, bcol);
            canvas_pop_clip(c);
        }
    }
}

static void note_proj_search_draw(NoteUi *ui, Rect panel_r) {
    if (!ui || !ui->app || !ui->f.c || panel_r.w <= 0 || panel_r.h <= 0) return;
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;

    NoteProjSearch *ps = nps_ensure_state(app);
    if (!ps) return;
    if (!ps->root_dir[0]) nps_resolve_root(app, ps->root_dir, PATH_CAP);

    os_mutex_lock(ps->lock);
    i32 hit_cnt = ps->hit_count;
    i32 files_sc = ps->files_scanned;
    b32 searching = ps->searching;
    b32 trunc = ps->truncated;
    b32 bad_re = ps->bad_regex;
    os_mutex_unlock(ps->lock);

    i32 f12 = ui_font_px(z, app->tw.font_ui_sm);
    i32 hdr_h = ui_sc(z, app->tw.find_bar_h, NPS_MIN_HDR_H);
    i32 row_h = ui_sc(z, (f32)NPS_ROW_H_DP, NPS_ROW_H_MIN);
    i32 sb_w = ui_sc(z, app->tw.sbar_w, NPS_VBAR_MIN_W);

    note_surface_begin(c, NOTE_WT_DOCK_PANEL, STR("proj_search_panel"), panel_r, UI_WF_NONE);
    draw_rect_fill(c, panel_r, th->bg);
    draw_rect_fill(c, rect_get_top(panel_r, 1), th->bar_border);

    Rect rem = rect_make(panel_r.x, panel_r.y + 1, panel_r.w, i32_max(0, panel_r.h - 1));
    Rect hdr_r = rect_cut_top(&rem, i32_min(hdr_h, rem.h));
    nps_draw_header(ui, ps, hdr_r, f12, hit_cnt, files_sc, searching, trunc, bad_re);

    Rect body_r = rem;
    if (body_r.h <= 0 || body_r.w <= 0) {
        note_surface_end(c);
        return;
    }

    f32 content_h = (f32)hit_cnt * (f32)row_h;
    f32 view_h = (f32)body_r.h;
    f32 max_y = f32_max(0.0f, content_h - view_h);
    (void)ui_scroll_wheel_step(&ps->scroll, inp, body_r, max_y, (f32)(row_h * NPS_WHEEL_ROWS), note_effective_scroll_speed(app), ui->f.dt, app->scroll_smooth, ui->f.allow_input, &app->animating, ui->f.needs_redraw);
    Rect sbar_r = rect_make(0, 0, 0, 0);
    Rect list_r = body_r;
    if (max_y > 1.0f && list_r.w > sb_w * 2) sbar_r = rect_cut_right(&list_r, sb_w);

    if (hit_cnt <= 0) {
        Str empty = bad_re ? STR("Invalid regular expression") : (searching ? STR("Searching folder\xE2\x80\xA6") : (ps->query_box.len > 0 ? STR("No matches found in folder") : STR("Enter a query to search files in folder")));
        OS_FontMetrics fm12 = os_font_metrics(OS_FONT_REGULAR, f12);
        i32 ew = os_text_width(OS_FONT_REGULAR, f12, empty);
        i32 ex = list_r.x + i32_max(NPS_GAP_M, (list_r.w - ew) / 2);
        i32 ey = list_r.y + (list_r.h - fm12.line_height) / 2;
        canvas_push_clip(c, list_r);
        draw_text(c, OS_FONT_REGULAR, f12, ex, ey, empty, bad_re ? th->danger_fg : th->muted_text);
        canvas_pop_clip(c);
        note_surface_end(c);
        return;
    }

    i32 pad_x = ui_sc(z, (f32)NPS_GAP_M, NPS_GAP_S);
    i32 snip_gap = ui_sc(z, (f32)NPS_SNIP_GAP_X, NPS_SNIP_GAP_MIN);
    i32 scroll_px = (i32)ps->scroll.cur_y;
    i32 first_i = i32_max(0, scroll_px / row_h);
    i32 last_i = i32_min(hit_cnt, (scroll_px + list_r.h + row_h - 1) / row_h + 1);
    i32 vis_n = i32_clamp(0, last_i - first_i, NPS_VIS_ROWS_CAP);

    NoteProjHit *vis_copy = (vis_n > 0) ? arena_push_raw(&app->frame, NoteProjHit, vis_n) : 0;
    char *vis_rel = (vis_n > 0) ? arena_push_raw(&app->frame, char, vis_n * PATH_CAP) : 0;
    if (vis_copy && vis_rel) {
        os_mutex_lock(ps->lock);
        i32 actual_n = 0;
        for (i32 k = 0; k < vis_n && first_i + k < ps->hit_count && ps->hits; ++k) {
            vis_copy[actual_n] = ps->hits[first_i + k];
            cstr_copy_cstr(vis_rel + actual_n * PATH_CAP, PATH_CAP, nps_file_get(ps, vis_copy[actual_n].file_h)->rel_path);
            actual_n++;
        }
        vis_n = actual_n;
        os_mutex_unlock(ps->lock);
    } else {
        vis_n = 0;
    }

    OS_FontMetrics fm_reg = os_font_metrics(OS_FONT_REGULAR, f12);
    OS_FontMetrics fm_mono = os_font_metrics(OS_FONT_MONO, f12);
    char *loc_raw = arena_push_raw(&app->frame, char, NPS_LOC_BUF_CAP);
    char *loc_ell = arena_push_raw(&app->frame, char, NPS_LOC_BUF_CAP);
    i32 clicked_k = IDX_NONE;

    canvas_push_clip(c, list_r);
    for (i32 k = 0; k < vis_n; ++k) {
        i32 idx = first_i + k;
        const NoteProjHit *h = &vis_copy[k];
        Rect rr = rect_make(list_r.x, list_r.y + idx * row_h - scroll_px, list_r.w, row_h);
        b32 is_sel = (idx == ps->sel_idx) ? 1 : 0;
        UiBtnResult rres = ui_list_row(&ui->f, rr, STR_EMPTY, STR_EMPTY, f12, is_sel, 1);
        if (rres.clicked) clicked_k = k;

        b32 sel_fg = (is_sel && !rres.hovered) ? 1 : 0;
        cstr_fmt(loc_raw, NPS_LOC_BUF_CAP, "%s:%lld", vis_rel + k * PATH_CAP, (i64)(h->line + 1));
        Str loc_s = ui_ellipsize_text(str_from_cstr(loc_raw), OS_FONT_BOLD, f12,
                                      i32_max(NPS_LOC_MIN_W, rr.w / NPS_LOC_MAX_DIV), loc_ell, NPS_LOC_BUF_CAP);
        i32 loc_w = os_text_width(OS_FONT_BOLD, f12, loc_s);
        i32 loc_x = rr.x + pad_x;
        i32 loc_y = rr.y + (rr.h - fm_reg.line_height) / 2;

        canvas_push_clip(c, rr);
        draw_text(c, OS_FONT_BOLD, f12, loc_x, loc_y, loc_s, sel_fg ? th->accent_fg : th->gutter_cur_fg);
        i32 sn_x = loc_x + loc_w + snip_gap;
        i32 sn_avail = (rr.x + rr.w - pad_x) - sn_x;
        Str snip = str_from_cstr(h->preview);
        if (sn_avail > pad_x && snip.len > 0) {
            Rect sn_clip = rect_make(sn_x, rr.y, sn_avail, rr.h);
            canvas_push_clip(c, sn_clip);
            if (h->prev_hi > h->prev_lo) {
                i32 hx0 = sn_x + os_text_width(OS_FONT_MONO, f12, str_slice(snip, 0, h->prev_lo));
                i32 hx1 = sn_x + os_text_width(OS_FONT_MONO, f12, str_slice(snip, 0, h->prev_hi));
                draw_rect_fill(c, rect_make(hx0, rr.y + NPS_HL_PAD_Y, i32_max(2, hx1 - hx0),
                                            i32_max(2, rr.h - NPS_HL_PAD_Y * 2)), th->find_cur_bg);
            }
            draw_text(c, OS_FONT_MONO, f12, sn_x, rr.y + (rr.h - fm_mono.line_height) / 2,
                      snip, sel_fg ? th->accent_fg : th->text);
            canvas_pop_clip(c);
        }
        canvas_pop_clip(c);
    }
    canvas_pop_clip(c);

    if (sbar_r.w > 0) ui_scrollbar(&ui->f, sbar_r, content_h, view_h, &ps->scroll);
    if (clicked_k >= 0 && clicked_k < vis_n && vis_copy) {
        ps->sel_idx = first_i + clicked_k;
        char *fpath = arena_push_raw(&app->frame, char, PATH_CAP);
        os_mutex_lock(ps->lock);
        if (fpath) cstr_copy_cstr(fpath, PATH_CAP, nps_file_get(ps, vis_copy[clicked_k].file_h)->file_path);
        os_mutex_unlock(ps->lock);
        (void)nps_jump_to_hit(app, fpath, vis_copy[clicked_k].byte_off, vis_copy[clicked_k].match_len);
        if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
    }
    note_surface_end(c);
}
