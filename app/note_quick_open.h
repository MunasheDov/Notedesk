#pragma once

/*
 * app/note_quick_open.h — Unified Quick Open (Files), Go to Symbol (@) & Go to Line (:)
 * for the NoteDesk Command Palette (Pure C11).
 *
 * Included by app/note_palette.h (within app/note_popovers.c) after note_palette_fuzzy_score.
 * Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe, 0 verify-ui violations.
 */

#include "app/note_sym_scan.h"
#include "app/note_path_util.h"

typedef u8 NotePalMode;
enum {
    PAL_MODE_COMMANDS = 0,
    PAL_MODE_FILES    = 1,
    PAL_MODE_SYMBOLS  = 2,
    PAL_MODE_LINE     = 3,
};

typedef u8 QoFileSrc;
enum {
    QO_SRC_OPEN      = 0,
    QO_SRC_RECENT    = 1,
    QO_SRC_WORKSPACE = 2,
};

enum {
    QO_MAX_SYMS       = 512,
    QO_SYM_LABEL_CAP  = 96,
    QO_SYM_KIND_CAP   = 8,
    QO_SYM_SCAN_LINES = 4000,
    QO_SYM_SCAN_BYTES = 512 * 1024,
    QO_MAX_WS_FILES   = 2048,
    QO_MAX_WS_DEPTH   = 12,
    QO_DIR_STACK_CAP  = 512,
    QO_MAX_FILE_HITS  = 256,
    QO_BONUS_BASENAME = 60,
    QO_BONUS_OPEN     = 24,
    QO_BONUS_RECENT   = 12,
    QO_LINE_BUF_CAP   = 32,
    QO_LINE_ROW_MAX   = 3,
};

typedef struct {
    i64  line;
    u8   level;
    char kind[QO_SYM_KIND_CAP];
    char label[QO_SYM_LABEL_CAP];
} QoSymItem;

typedef struct {
    u64       tab_uid;
    u64       edit_gen;
    SynLang   lang;
    b32       word_mode;
    i32       count;
    QoSymItem items[QO_MAX_SYMS];
} QoSymCache;

typedef struct {
    i32 sym_idx;
    i32 score;
} QoSymMatch;

typedef struct {
    char full_path[PATH_CAP];
    char rel_path[PATH_CAP];
} QoWsFile;

typedef struct {
    char      root_dir[PATH_CAP];
    b32       valid;
    i32       count;
    QoWsFile *files;
} QoWsCache;

typedef struct {
    QoFileSrc src;
    i32       score;
    i32       tab_idx;
    u64       tab_uid;
    b32       is_scratch;
    char      path[PATH_CAP];
    char      display[PATH_CAP];
    char      badge[QO_LINE_BUF_CAP];
} QoFileMatch;

typedef struct {
    i64  line;
    i64  col;
    b32  can_jump;
    char left[QO_SYM_LABEL_CAP];
    char right[QO_LINE_BUF_CAP];
} QoLineRow;

static b32             g_qo_file_mode      = 0;
static const NoteApp  *g_qo_file_mode_app  = 0;
static b32             g_qo_ws_cache_dirty = 1;
static QoSymCache     *g_qo_sym_cache      = 0;
static QoSymMatch     *g_qo_sym_matches    = 0;
static QoWsCache      *g_qo_ws_cache       = 0;
static QoFileMatch    *g_qo_file_matches   = 0;

/* Public entrypoints for Gather 2 command & hotkey wiring */
void note_app_open_quick_open(NoteApp *app);
void note_app_open_goto_symbol(NoteApp *app);

void note_app_open_quick_open(NoteApp *app) {
    if (!app) return;
    note_app_open_palette(app);
    g_qo_file_mode = 1;
    g_qo_file_mode_app = app;
    g_qo_ws_cache_dirty = 1;
}

void note_app_open_goto_symbol(NoteApp *app) {
    if (!app) return;
    note_app_open_palette(app);
    g_qo_file_mode = 0;
    g_qo_file_mode_app = 0;
    textbox_set(&app->palette_box, STR("@"));
}

static void qo_reset_file_mode(void) {
    g_qo_file_mode = 0;
    g_qo_file_mode_app = 0;
}

static NotePalMode qo_detect_mode(const NoteApp *app, Str *out_query) {
    Str raw = app ? str_trim(textbox_str(&app->palette_box)) : STR_EMPTY;
    NotePalMode mode = PAL_MODE_COMMANDS;
    Str q = raw;

    if (raw.len > 0 && raw.data[0] == '>') {
        mode = PAL_MODE_COMMANDS;
        q = str_trim(str_slice(raw, 1, raw.len));
    } else if (raw.len > 0 && raw.data[0] == '@') {
        mode = PAL_MODE_SYMBOLS;
        q = str_trim(str_slice(raw, 1, raw.len));
    } else if (raw.len > 0 && raw.data[0] == ':') {
        mode = PAL_MODE_LINE;
        q = str_trim(str_slice(raw, 1, raw.len));
    } else if (raw.len > 0 && raw.data[0] == '?') {
        mode = PAL_MODE_FILES;
        q = str_trim(str_slice(raw, 1, raw.len));
    } else if (g_qo_file_mode && g_qo_file_mode_app == app) {
        mode = PAL_MODE_FILES;
        q = raw;
    }

    if (out_query) *out_query = q;
    return mode;
}

/* ---- Go to Symbol (@) Scanner ---- */

static void qo_sym_push(QoSymCache *sc, i64 line, u8 level, const char *kind, Str label) {
    if (!sc || sc->count >= QO_MAX_SYMS) return;
    Str t = str_trim(label);
    if (t.len <= 0) return;
    QoSymItem *it = &sc->items[sc->count++];
    it->line = line;
    it->level = level;
    cstr_copy_cstr(it->kind, QO_SYM_KIND_CAP, kind ? kind : "sym");
    isize n = isize_min(t.len, (isize)QO_SYM_LABEL_CAP - 1);
    mem_copy(it->label, t.data, (usize)n);
    it->label[n] = 0;
}

static QoSymCache *qo_sym_sync(const NoteTab *tab) {
    if (!tab || tab->is_diff || tab->doc.is_binary) return 0;
    if (!g_qo_sym_cache) {
        g_qo_sym_cache = (QoSymCache *)os_mem_calloc(1, sizeof(QoSymCache));
        if (!g_qo_sym_cache) return 0;
    }
    QoSymCache *sc = g_qo_sym_cache;
    if (sc->tab_uid == tab->tab_uid && sc->edit_gen == tab->doc.edit_gen &&
        sc->lang == tab->lang && sc->word_mode == tab->word_mode) {
        return sc;
    }
    sc->tab_uid = tab->tab_uid;
    sc->edit_gen = tab->doc.edit_gen;
    sc->lang = tab->lang;
    sc->word_mode = tab->word_mode;
    sc->count = 0;

    b32 is_md = (tab->lang == SYN_LANG_MARKDOWN || tab->word_mode) ? 1 : 0;
    i64 total = i64_min(doc_total_lines(&tab->doc), (i64)QO_SYM_SCAN_LINES);
    i64 bytes_seen = 0;

    ArenaTemp scr = scratch_begin(0, 0);
    u8 *lbuf = arena_push_raw(scr.arena, u8, NOTE_LINE_READ_CAP);
    b32 in_fence = 0;
    u8 fence_ch = 0u;
    i32 fence_len = 0;

    for (i64 li = 0; lbuf && li < total && sc->count < QO_MAX_SYMS && bytes_seen < (i64)QO_SYM_SCAN_BYTES; ++li) {
        i64 lread = doc_read_line(&tab->doc, li, lbuf, NOTE_LINE_READ_CAP, 0, 0);
        bytes_seen += lread + 1;
        Str line = str_make(lbuf, (isize)lread);

        if (is_md) {
            if (note_sym_md_fence_toggle(line, &in_fence, &fence_ch, &fence_len) || in_fence) continue;
            Str title = STR_EMPTY;
            u8 lvl = 1u;
            if (note_sym_match_atx_heading(line, &title, &lvl)) {
                char kbuf[QO_SYM_KIND_CAP];
                cstr_fmt(kbuf, QO_SYM_KIND_CAP, "H%d", (i32)lvl);
                qo_sym_push(sc, li, lvl, kbuf, title);
            }
        } else if (tab->lang == SYN_LANG_LATEX) {
            Str title = STR_EMPTY;
            const char *kind = "sec";
            u8 lvl = 1u;
            if (note_sym_match_latex_line(line, &title, &kind, &lvl)) {
                qo_sym_push(sc, li, lvl, kind, title);
            }
        } else if (tab->lang == SYN_LANG_ORG || tab->lang == SYN_LANG_ASCIIDOC) {
            Str title = STR_EMPTY;
            u8 lvl = 1u;
            u8 marker = (tab->lang == SYN_LANG_ORG) ? (u8)'*' : (u8)'=';
            if (note_sym_match_prefix_heading(line, marker, &title, &lvl)) {
                char kbuf[QO_SYM_KIND_CAP];
                cstr_fmt(kbuf, QO_SYM_KIND_CAP, "H%d", (i32)lvl);
                qo_sym_push(sc, li, lvl, kbuf, title);
            }
        } else {
            Str sym = STR_EMPTY;
            const char *kind = "fn";
            u8 lvl = 1u;
            if (note_sym_match_code_line(line, 1, &sym, &kind, &lvl)) {
                qo_sym_push(sc, li, lvl, kind, sym);
            }
        }
    }

    scratch_end(scr);
    return sc;
}

static i32 qo_collect_symbols(NoteApp *app, Str q, QoSymMatch **out_matches, const QoSymCache **out_cache) {
    NoteTab *tab = note_app_active_tab(app);
    QoSymCache *sc = qo_sym_sync(tab);
    if (out_cache) *out_cache = sc;
    if (!sc || sc->count <= 0) return 0;
    if (!g_qo_sym_matches) {
        g_qo_sym_matches = (QoSymMatch *)os_mem_calloc((usize)QO_MAX_SYMS, sizeof(QoSymMatch));
        if (!g_qo_sym_matches) return 0;
    }

    i32 count = 0;
    for (i32 i = 0; i < sc->count && count < QO_MAX_SYMS; ++i) {
        i32 score = 0;
        if (q.len > 0) {
            score = note_palette_fuzzy_score(q, str_from_cstr(sc->items[i].label));
            if (score < 0) continue;
        }
        g_qo_sym_matches[count].sym_idx = i;
        g_qo_sym_matches[count].score = score;
        count++;
    }

    if (q.len > 0) {
        for (i32 i = 1; i < count; ++i) {
            QoSymMatch cur = g_qo_sym_matches[i];
            i32 j = i - 1;
            while (j >= 0 && g_qo_sym_matches[j].score < cur.score) {
                g_qo_sym_matches[j + 1] = g_qo_sym_matches[j];
                j--;
            }
            g_qo_sym_matches[j + 1] = cur;
        }
    }
    if (out_matches) *out_matches = g_qo_sym_matches;
    return count;
}

/* ---- Go to Line (:) & Jump Helper ---- */

static b32 qo_jump_line_col(NoteApp *app, i64 line_1based, i64 col_1based) {
    NoteTab *tab = note_app_active_tab(app);
    if (!tab || tab->is_diff) return 0;
    i64 tot = doc_total_lines(&tab->doc);
    i64 clamped_ln = i64_clamp(1, line_1based, i64_max(1, tot));
    i64 ls = 0;
    i64 le = 0;
    doc_line_bounds(&tab->doc, clamped_ln - 1, &ls, &le, 0);
    i64 off = ls;
    for (i64 ci = 1; ci < col_1based && off < le; ++ci) {
        off = doc_step_right(&tab->doc, off);
    }
    i64 prev_cur = tab->doc.cursor;
    i64 prev_top = tab->top_line;
    doc_move_cursor(&tab->doc, off, 0);
    note_fold_reveal_line(tab, clamped_ln - 1);
    tab->preferred_x_px = IDX_NONE;
    note_app_center_cursor(app, tab);
    note_tab_hist_record_jump(tab, prev_cur, prev_top, tab->doc.cursor, tab->top_line);
    app->focus = FOCUS_EDITOR;
    app->fast_paint.valid = 0;
    app->immediate_redraw = 1;
    return 1;
}

static i32 qo_collect_line_rows(NoteApp *app, Str q, QoLineRow out_rows[QO_LINE_ROW_MAX]) {
    NoteTab *tab = note_app_active_tab(app);
    if (!tab || tab->is_diff) return 0;
    i64 tot = i64_max(1, doc_total_lines(&tab->doc));
    i64 cur_ln = doc_line_from_offset(&tab->doc, tab->doc.cursor) + 1;

    Cut parts = str_cut(q, ':');
    i64 ln = 0;
    i64 col = 1;
    if (q.len > 0 && str_parse_i64(str_trim(parts.head), &ln)) {
        b32 has_col = (parts.ok && str_parse_i64(str_trim(parts.tail), &col)) ? 1 : 0;
        if (col < 1) col = 1;
        i64 cln = i64_clamp(1, ln, tot);
        out_rows[0].line = cln;
        out_rows[0].col = col;
        out_rows[0].can_jump = 1;
        if (has_col) {
            cstr_fmt(out_rows[0].left, QO_SYM_LABEL_CAP,
                     "Go to Line %lld, Column %lld (of %lld)", (i64)cln, (i64)col, (i64)tot);
            cstr_fmt(out_rows[0].right, QO_LINE_BUF_CAP, ":%lld:%lld", (i64)cln, (i64)col);
        } else {
            cstr_fmt(out_rows[0].left, QO_SYM_LABEL_CAP,
                     "Go to Line %lld (of %lld)", (i64)cln, (i64)tot);
            cstr_fmt(out_rows[0].right, QO_LINE_BUF_CAP, ":%lld", (i64)cln);
        }
        return 1;
    }

    i32 n = 0;
    out_rows[n].line = cur_ln;
    out_rows[n].col = 1;
    out_rows[n].can_jump = 0;
    cstr_fmt(out_rows[n].left, QO_SYM_LABEL_CAP,
             "Type :line or :line:col (current: %lld of %lld)", (i64)cur_ln, (i64)tot);
    cstr_copy_cstr(out_rows[n].right, QO_LINE_BUF_CAP, ":line");
    n++;

    if (tot > 1 && n < QO_LINE_ROW_MAX) {
        out_rows[n].line = 1;
        out_rows[n].col = 1;
        out_rows[n].can_jump = 1;
        cstr_copy_cstr(out_rows[n].left, QO_SYM_LABEL_CAP, "Go to First Line");
        cstr_copy_cstr(out_rows[n].right, QO_LINE_BUF_CAP, ":1");
        n++;
    }
    if (tot > 1 && n < QO_LINE_ROW_MAX) {
        out_rows[n].line = tot;
        out_rows[n].col = 1;
        out_rows[n].can_jump = 1;
        cstr_fmt(out_rows[n].left, QO_SYM_LABEL_CAP, "Go to Last Line (%lld)", (i64)tot);
        cstr_fmt(out_rows[n].right, QO_LINE_BUF_CAP, ":%lld", (i64)tot);
        n++;
    }
    return n;
}

/* ---- Quick Open Files (Open Tabs + Recent + Workspace Scan) ---- */

static b32 qo_resolve_ws_root(const NoteApp *app, char *out, isize cap) {
    out[0] = 0;
    if (app && app->dir_browser) {
        const char *db_root = (const char *)app->dir_browser;
        if (db_root[0]) {
            cstr_copy_cstr(out, cap, db_root);
            out[note_path_trimmed_len(out)] = 0;
            if (out[0]) return 1;
        }
    }
    if (app && app->tabs && app->active_tab >= 0 && app->active_tab < app->tab_count) {
        const NoteTab *t = &app->tabs[app->active_tab];
        if (!t->is_scratch && !t->is_diff && !t->is_virtual_doc && t->path[0]) {
            if (note_path_parent_dir(t->path, out, cap) && out[0]) return 1;
        }
    }
    for (i32 i = 0; app && app->tabs && i < app->tab_count; ++i) {
        const NoteTab *t = &app->tabs[i];
        if (!t->is_scratch && !t->is_diff && !t->is_virtual_doc && t->path[0]) {
            if (note_path_parent_dir(t->path, out, cap) && out[0]) return 1;
        }
    }
    if (app && app->last_open_dir[0]) {
        cstr_copy_cstr(out, cap, app->last_open_dir);
        out[note_path_trimmed_len(out)] = 0;
        if (out[0]) return 1;
    }
    return 0;
}

static b32 qo_ws_walk_on_file(const char *full_path, const char *rel_path,
                              const OS_DirEntry *entry, void *ctx) {
    (void)entry;
    QoWsCache *ws = (QoWsCache *)ctx;
    if (!ws || ws->count >= QO_MAX_WS_FILES) return 0;
    QoWsFile *wf = &ws->files[ws->count++];
    cstr_copy_cstr(wf->full_path, PATH_CAP, full_path);
    cstr_copy_cstr(wf->rel_path, PATH_CAP, rel_path);
    return (ws->count < QO_MAX_WS_FILES) ? 1 : 0;
}

static void qo_ws_scan_sync(const NoteApp *app) {
    if (!g_qo_ws_cache) {
        g_qo_ws_cache = (QoWsCache *)os_mem_calloc(1, sizeof(QoWsCache));
        if (!g_qo_ws_cache) return;
    }
    char root[PATH_CAP];
    if (!qo_resolve_ws_root(app, root, PATH_CAP)) {
        g_qo_ws_cache->root_dir[0] = 0;
        g_qo_ws_cache->count = 0;
        g_qo_ws_cache->valid = 1;
        g_qo_ws_cache_dirty = 0;
        return;
    }
    if (!g_qo_ws_cache_dirty && g_qo_ws_cache->valid && note_path_eq(g_qo_ws_cache->root_dir, root)) {
        return;
    }
    if (!g_qo_ws_cache->files) {
        g_qo_ws_cache->files = (QoWsFile *)os_mem_calloc((usize)QO_MAX_WS_FILES, sizeof(QoWsFile));
        if (!g_qo_ws_cache->files) return;
    }
    cstr_copy_cstr(g_qo_ws_cache->root_dir, PATH_CAP, root);
    g_qo_ws_cache->count = 0;
    g_qo_ws_cache->valid = 1;
    g_qo_ws_cache_dirty = 0;

    NoteFsWalkOpts wopts = {
        .max_depth      = QO_MAX_WS_DEPTH,
        .stack_cap      = QO_DIR_STACK_CAP,
        .skip_bin       = 0,
        .skip_dot_cache = 1,
        .is_cancelled   = 0,
    };
    note_fs_walk_dir(root, &wopts, qo_ws_walk_on_file, g_qo_ws_cache);
}

static i32 qo_score_file(Str q, Str name, Str rel, QoFileSrc src) {
    i32 bonus = (src == QO_SRC_OPEN) ? QO_BONUS_OPEN
                                     : ((src == QO_SRC_RECENT) ? QO_BONUS_RECENT : 0);
    if (q.len <= 0) return bonus;
    i32 sn = note_palette_fuzzy_score(q, name);
    i32 sp = note_palette_fuzzy_score(q, rel);
    i32 best = PAL_SCORE_NO_MATCH;
    if (sn >= 0) best = sn + QO_BONUS_BASENAME;
    if (sp >= 0 && sp > best) best = sp;
    if (best < 0) return PAL_SCORE_NO_MATCH;
    return best + bonus;
}

static b32 qo_path_already_in(const QoFileMatch *arr, i32 count, const char *path) {
    if (!path || !path[0]) return 0;
    for (i32 i = 0; i < count; ++i) {
        if (arr[i].path[0] && note_path_eq(arr[i].path, path)) return 1;
    }
    return 0;
}

static void qo_insert_file_match(QoFileMatch *arr, i32 *io_count, const QoFileMatch *cand) {
    i32 n = *io_count;
    if (n < QO_MAX_FILE_HITS) {
        arr[n] = *cand;
        *io_count = n + 1;
        return;
    }
    /* Replace lowest-scoring entry if cand scores strictly higher */
    i32 min_i = 0;
    for (i32 i = 1; i < n; ++i) {
        if (arr[i].score < arr[min_i].score) min_i = i;
    }
    if (cand->score > arr[min_i].score) {
        arr[min_i] = *cand;
    }
}

static void qo_rel_to_root(const char *root, const char *full, char *out, isize cap) {
    if (!full || !full[0]) {
        out[0] = 0;
        return;
    }
    if (root && root[0]) {
        isize rlen = note_path_trimmed_len(root);
        isize flen = cstr_len(full);
        if (flen > rlen + 1 && note_path_is_sep(full[rlen])) {
            b32 match = 1;
            for (isize i = 0; i < rlen; ++i) {
                char a = note_path_is_sep(root[i]) ? '/' : root[i];
                char b = note_path_is_sep(full[i]) ? '/' : full[i];
#ifdef _WIN32
                a = (char)ascii_lower((u8)a);
                b = (char)ascii_lower((u8)b);
#endif
                if (a != b) {
                    match = 0;
                    break;
                }
            }
            if (match) {
                cstr_copy_cstr(out, cap, full + rlen + 1);
                return;
            }
        }
    }
    cstr_copy_cstr(out, cap, full);
}

static i32 qo_collect_files(NoteApp *app, Str q, QoFileMatch **out_matches) {
    if (!app) return 0;
    if (!g_qo_file_matches) {
        g_qo_file_matches = (QoFileMatch *)os_mem_calloc((usize)QO_MAX_FILE_HITS, sizeof(QoFileMatch));
        if (!g_qo_file_matches) return 0;
    }
    qo_ws_scan_sync(app);
    const char *root = (g_qo_ws_cache && g_qo_ws_cache->root_dir[0]) ? g_qo_ws_cache->root_dir : "";

    ArenaTemp scr = scratch_begin(0, 0);
    QoFileMatch *cand = arena_new(scr.arena, QoFileMatch);
    char *rel_buf = arena_push_raw(scr.arena, char, PATH_CAP);
    i32 count = 0;

    /* 1. Open Tabs */
    for (i32 i = 0; cand && rel_buf && app->tabs && i < app->tab_count; ++i) {
        const NoteTab *t = &app->tabs[i];
        if (t->is_diff) continue;
        Str name = t->display_title[0] ? str_from_cstr(t->display_title)
                                       : note_path_basename_str(str_from_cstr(t->path));
        if (t->is_scratch) {
            cstr_copy(rel_buf, PATH_CAP, name);
        } else {
            qo_rel_to_root(root, t->path, rel_buf, PATH_CAP);
        }
        i32 sc = qo_score_file(q, name, str_from_cstr(rel_buf), QO_SRC_OPEN);
        if (sc < 0) continue;

        mem_zero(cand, sizeof(*cand));
        cand->src = QO_SRC_OPEN;
        cand->score = sc;
        cand->tab_idx = i;
        cand->tab_uid = t->tab_uid;
        cand->is_scratch = t->is_scratch;
        cstr_copy_cstr(cand->path, PATH_CAP, t->path);
        cstr_copy_cstr(cand->display, PATH_CAP, rel_buf[0] ? rel_buf : t->display_title);
        cstr_copy_cstr(cand->badge, QO_LINE_BUF_CAP, "[Open]");
        qo_insert_file_match(g_qo_file_matches, &count, cand);
    }

    /* 2. Recent Files (deduplicated against Open Tabs) */
    for (i32 i = 0; cand && rel_buf && i < app->recent_count; ++i) {
        const NoteRecentItem *ri = &app->recent[i];
        if (!ri->path[0] || qo_path_already_in(g_qo_file_matches, count, ri->path)) continue;
        Str name = ri->label[0] ? str_from_cstr(ri->label) : note_path_basename_str(str_from_cstr(ri->path));
        qo_rel_to_root(root, ri->path, rel_buf, PATH_CAP);
        i32 sc = qo_score_file(q, name, str_from_cstr(rel_buf), QO_SRC_RECENT);
        if (sc < 0) continue;

        mem_zero(cand, sizeof(*cand));
        cand->src = QO_SRC_RECENT;
        cand->score = sc;
        cand->tab_idx = IDX_NONE;
        cand->is_scratch = ri->is_scratch;
        cstr_copy_cstr(cand->path, PATH_CAP, ri->path);
        cstr_copy_cstr(cand->display, PATH_CAP, rel_buf[0] ? rel_buf : ri->path);
        cstr_copy_cstr(cand->badge, QO_LINE_BUF_CAP, "[Recent]");
        qo_insert_file_match(g_qo_file_matches, &count, cand);
    }

    /* 3. Workspace Folder Files (deduplicated against Open + Recent) */
    if (cand && g_qo_ws_cache && g_qo_ws_cache->files) {
        for (i32 i = 0; i < g_qo_ws_cache->count; ++i) {
            const QoWsFile *wf = &g_qo_ws_cache->files[i];
            if (qo_path_already_in(g_qo_file_matches, count, wf->full_path)) continue;
            Str rel = str_from_cstr(wf->rel_path);
            Str name = note_path_basename_str(rel);
            i32 sc = qo_score_file(q, name, rel, QO_SRC_WORKSPACE);
            if (sc < 0) continue;

            mem_zero(cand, sizeof(*cand));
            cand->src = QO_SRC_WORKSPACE;
            cand->score = sc;
            cand->tab_idx = IDX_NONE;
            cstr_copy_cstr(cand->path, PATH_CAP, wf->full_path);
            cstr_copy_cstr(cand->display, PATH_CAP, wf->rel_path);
            cand->badge[0] = 0;
            qo_insert_file_match(g_qo_file_matches, &count, cand);
        }
    }

    if (q.len > 0) {
        for (i32 i = 1; i < count; ++i) {
            QoFileMatch tmp = g_qo_file_matches[i];
            i32 j = i - 1;
            while (j >= 0 && g_qo_file_matches[j].score < tmp.score) {
                g_qo_file_matches[j + 1] = g_qo_file_matches[j];
                j--;
            }
            g_qo_file_matches[j + 1] = tmp;
        }
    }

    scratch_end(scr);
    if (out_matches) *out_matches = g_qo_file_matches;
    return count;
}

static void qo_commit_file(NoteApp *app, const QoFileMatch *m, f64 now_sec) {
    if (!app || !m) return;
    ArenaTemp scr = scratch_begin(0, 0);
    char *path_copy = arena_push_raw(scr.arena, char, PATH_CAP);
    b32 is_open = (m->src == QO_SRC_OPEN) ? 1 : 0;
    u64 uid = m->tab_uid;
    b32 is_scr = m->is_scratch;
    if (path_copy) cstr_copy_cstr(path_copy, PATH_CAP, m->path);

    qo_reset_file_mode();
    note_app_close_popover(app, 0);

    if (is_open) {
        i32 tidx = note_app_find_tab_by_uid(app, uid);
        if (tidx >= 0 && tidx < app->tab_count) {
            (void)note_app_switch_tab(app, tidx, now_sec);
        }
    } else if (path_copy && path_copy[0]) {
        (void)note_app_open_path(app, path_copy, is_scr);
    }
    app->focus = FOCUS_EDITOR;
    app->fast_paint.valid = 0;
    app->immediate_redraw = 1;
    scratch_end(scr);
}
