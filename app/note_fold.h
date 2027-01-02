#pragma once

/*
 * app/note_fold.h — Bounded Structural Code Folding Engine (Pure C11).
 * Zero libc/POSIX, Win64 -Wstack-usage=4096 safe.
 *
 * Supports brace languages, Markdown headings, indentation / section-header
 * languages, and multi-line XML/HTML tag blocks with O(log N) lookup and
 * preserved collapsed states across edits.
 */

#include "app/note_ui.h"
#include "app/note_v3_ext.h"

enum {
    NFD_MAX_SCAN_LINES = 262144,
    NFD_DEFER_LINES    = 512,
    NFD_INIT_CAP       = 64,
    NFD_GROW           = 2,
    NFD_STACK_CAP      = 128,
    NFD_LINE_SCAN_CAP  = 4096,
    NFD_TAG_NAME_CAP   = 48,
    NFD_MD_MAX_LEVEL   = 6,
    NFD_MD_FENCE_MIN   = 3,
    NFD_MD_MAX_LEAD_SP = 3,
    NFD_TAB_WIDTH      = 4,
    NFD_RUST_CHAR_MAX  = 4,
    NFD_XML_CMT_OPEN   = 4,
    NFD_XML_CMT_CLOSE  = 3,
};

typedef u8 NoteFoldMode;
enum {
    NFD_MODE_NONE    = 0,
    NFD_MODE_BRACE   = 1,
    NFD_MODE_MD      = 2,
    NFD_MODE_INDENT  = 3,
    NFD_MODE_SECTION = 4,
    NFD_MODE_XML     = 5,
};

typedef struct {
    i64 start_line;
    u8  open_ch;
    u8  depth;
} NoteFoldBraceFrame;

typedef struct {
    i64 start_line;
    i32 level;
} NoteFoldIndentFrame;

typedef struct {
    i64 start_line;
    u8  name[NFD_TAG_NAME_CAP];
    i32 name_len;
} NoteFoldTagFrame;

static NoteFoldMode note_fold_lang_mode(SynLang lang) {
    switch (lang) {
        case SYN_LANG_C:
        case SYN_LANG_CPP:
        case SYN_LANG_RUST:
        case SYN_LANG_GO:
        case SYN_LANG_JS:
        case SYN_LANG_JAVA:
        case SYN_LANG_CSHARP:
        case SYN_LANG_ODIN:
        case SYN_LANG_ZIG:
        case SYN_LANG_CSS:
        case SYN_LANG_JSON:
        case SYN_LANG_DOT:
        case SYN_LANG_SHADER:
            return NFD_MODE_BRACE;
        case SYN_LANG_MARKDOWN:
            return NFD_MODE_MD;
        case SYN_LANG_PYTHON:
        case SYN_LANG_GDSCRIPT:
        case SYN_LANG_MAKEFILE:
        case SYN_LANG_YAML:
            return NFD_MODE_INDENT;
        case SYN_LANG_INI:
        case SYN_LANG_TOML:
        case SYN_LANG_TSCN:
        case SYN_LANG_UNITY_YAML:
            return NFD_MODE_SECTION;
        case SYN_LANG_XML:
        case SYN_LANG_HTML:
            return NFD_MODE_XML;
        default:
            return NFD_MODE_NONE;
    }
}

static b32 note_fold_reserve(NoteFoldState *fold, i32 needed) {
    if (needed <= fold->cap) return 1;
    if (needed > NOTE_FOLD_MAX_REGIONS) return 0;
    i32 ncap = (fold->cap > 0) ? (fold->cap * NFD_GROW) : NFD_INIT_CAP;
    if (ncap < needed) ncap = needed;
    if (ncap > NOTE_FOLD_MAX_REGIONS) ncap = NOTE_FOLD_MAX_REGIONS;
    NoteFoldRegion *nr = (NoteFoldRegion *)os_mem_realloc(
        fold->regions, (usize)ncap * sizeof(NoteFoldRegion));
    if (!nr) return 0;
    fold->regions = nr;
    fold->cap = ncap;
    return 1;
}

static void note_fold_emit(NoteFoldState *fold, i64 start_line, i64 end_line, u8 depth) {
    if (end_line <= start_line) return;
    if (fold->count >= NOTE_FOLD_MAX_REGIONS) return;
    if (!note_fold_reserve(fold, fold->count + 1)) return;
    NoteFoldRegion r = {0};
    r.start_line = start_line;
    r.end_line = end_line;
    r.depth = depth;
    r.collapsed = 0;
    fold->regions[fold->count++] = r;
}

static inline b32 note_fold_reg_less(NoteFoldRegion a, NoteFoldRegion b) {
    if (a.start_line != b.start_line) return a.start_line < b.start_line;
    return a.end_line > b.end_line;
}

static void note_fold_sift_down(NoteFoldRegion *arr, i32 root, i32 end) {
    while (root * 2 + 1 <= end) {
        i32 child = root * 2 + 1;
        i32 sw = root;
        if (note_fold_reg_less(arr[sw], arr[child])) sw = child;
        if (child + 1 <= end && note_fold_reg_less(arr[sw], arr[child + 1])) sw = child + 1;
        if (sw == root) return;
        NoteFoldRegion tmp = arr[root];
        arr[root] = arr[sw];
        arr[sw] = tmp;
        root = sw;
    }
}

static void note_fold_sort_and_dedupe(NoteFoldState *fold) {
    i32 n = fold->count;
    if (n <= 1) return;
    for (i32 start = (n - 2) / 2; start >= 0; --start) {
        note_fold_sift_down(fold->regions, start, n - 1);
    }
    for (i32 end = n - 1; end > 0; --end) {
        NoteFoldRegion tmp = fold->regions[end];
        fold->regions[end] = fold->regions[0];
        fold->regions[0] = tmp;
        note_fold_sift_down(fold->regions, 0, end - 1);
    }

    i32 out = 0;
    for (i32 i = 0; i < n; ++i) {
        if (out == 0 || fold->regions[i].start_line != fold->regions[out - 1].start_line) {
            fold->regions[out++] = fold->regions[i];
        }
    }
    fold->count = out;
}

static void note_fold_recompute_any(NoteFoldState *fold) {
    if (!fold) return;
    b32 any = 0;
    for (i32 i = 0; i < fold->count; ++i) {
        if (fold->regions[i].collapsed) {
            any = 1;
            break;
        }
    }
    fold->any_collapsed = any;
}

static void note_fold_scan_brace(const NoteDoc *d, SynLang lang, i64 scan_lines,
                                 u8 *lbuf, NoteFoldBraceFrame *stk, NoteFoldState *fold) {
    b32 in_block_cmt = 0;
    b32 is_json = (lang == SYN_LANG_JSON) ? 1 : 0;
    b32 is_rust = (lang == SYN_LANG_RUST) ? 1 : 0;
    i32 sp = 0;

    i64 prev_lstart = 0;
    for (i64 ln = 0; ln < scan_lines; ++ln) {
        i64 lstart = 0;
        i64 len = doc_read_line(d, ln, lbuf, NFD_LINE_SCAN_CAP, &lstart, 0);
        if (ln > 0 && lstart <= prev_lstart) break;
        prev_lstart = lstart;
        b32 in_dq = 0;
        b32 in_sq = 0;
        for (i64 i = 0; i < len; ++i) {
            u8 c = lbuf[i];
            if (in_block_cmt) {
                if (c == '*' && i + 1 < len && lbuf[i + 1] == '/') {
                    in_block_cmt = 0;
                    i++;
                }
                continue;
            }
            if (in_dq) {
                if (c == '\\' && i + 1 < len) {
                    i++;
                    continue;
                }
                if (c == '"') in_dq = 0;
                continue;
            }
            if (in_sq) {
                if (c == '\\' && i + 1 < len) {
                    i++;
                    continue;
                }
                if (c == '\'') in_sq = 0;
                continue;
            }
            if (c == '/' && i + 1 < len && lbuf[i + 1] == '/') {
                break;
            }
            if (c == '/' && i + 1 < len && lbuf[i + 1] == '*') {
                in_block_cmt = 1;
                i++;
                continue;
            }
            if (c == '"') {
                in_dq = 1;
                continue;
            }
            if (c == '\'' && !is_json) {
                if (is_rust) {
                    b32 has_close = 0;
                    i64 lim = i64_min(len, i + (i64)NFD_RUST_CHAR_MAX);
                    for (i64 k = i + 1; k < lim; ++k) {
                        if (lbuf[k] == '\\') {
                            k++;
                            continue;
                        }
                        if (lbuf[k] == '\'') {
                            has_close = 1;
                            break;
                        }
                    }
                    if (!has_close) continue;
                }
                in_sq = 1;
                continue;
            }
            if (c == '{' || (is_json && c == '[')) {
                if (sp < NFD_STACK_CAP) {
                    stk[sp].start_line = ln;
                    stk[sp].open_ch = c;
                    stk[sp].depth = (u8)sp;
                    sp++;
                }
            } else if (c == '}' || (is_json && c == ']')) {
                u8 want = (c == '}') ? '{' : '[';
                if (sp > 0 && stk[sp - 1].open_ch == want) {
                    sp--;
                    if (ln > stk[sp].start_line) {
                        note_fold_emit(fold, stk[sp].start_line, ln, stk[sp].depth);
                    }
                }
            }
        }
    }
}

static void note_fold_scan_md(const NoteDoc *d, i64 scan_lines,
                              u8 *lbuf, NoteFoldIndentFrame *stk, NoteFoldState *fold) {
    i32 sp = 0;
    u8 fence_ch = 0;
    i32 fence_len = 0;

    i64 prev_lstart = 0;
    for (i64 ln = 0; ln < scan_lines; ++ln) {
        i64 lstart = 0;
        i64 len = doc_read_line(d, ln, lbuf, NFD_LINE_SCAN_CAP, &lstart, 0);
        if (ln > 0 && lstart <= prev_lstart) break;
        prev_lstart = lstart;
        i64 p = 0;
        while (p < len && p < NFD_MD_MAX_LEAD_SP && lbuf[p] == ' ') p++;

        if (p < len && (lbuf[p] == '`' || lbuf[p] == '~')) {
            u8 fc = lbuf[p];
            i32 cnt = 0;
            while (p + cnt < len && lbuf[p + cnt] == fc) cnt++;
            if (cnt >= NFD_MD_FENCE_MIN) {
                if (fence_ch == 0) {
                    fence_ch = fc;
                    fence_len = cnt;
                    continue;
                }
                if (fc == fence_ch && cnt >= fence_len) {
                    fence_ch = 0;
                    fence_len = 0;
                    continue;
                }
            }
        }
        if (fence_ch != 0) continue;

        if (p < len && lbuf[p] == '#') {
            i32 lvl = 0;
            while (p + lvl < len && lvl <= NFD_MD_MAX_LEVEL && lbuf[p + lvl] == '#') lvl++;
            if (lvl >= 1 && lvl <= NFD_MD_MAX_LEVEL &&
                (p + lvl == len || lbuf[p + lvl] == ' ' || lbuf[p + lvl] == '\t')) {
                while (sp > 0 && stk[sp - 1].level >= lvl) {
                    sp--;
                    if (ln - 1 > stk[sp].start_line) {
                        note_fold_emit(fold, stk[sp].start_line, ln - 1, (u8)(stk[sp].level - 1));
                    }
                }
                if (sp < NFD_STACK_CAP) {
                    stk[sp].start_line = ln;
                    stk[sp].level = lvl;
                    sp++;
                }
            }
        }
    }

    i64 last_ln = scan_lines - 1;
    while (sp > 0) {
        sp--;
        if (last_ln > stk[sp].start_line) {
            note_fold_emit(fold, stk[sp].start_line, last_ln, (u8)(stk[sp].level - 1));
        }
    }
}

static void note_fold_scan_indent(const NoteDoc *d, i64 scan_lines,
                                  u8 *lbuf, NoteFoldIndentFrame *stk, NoteFoldState *fold) {
    i32 sp = 0;
    i64 prev_line = IDX_NONE;
    i32 prev_indent = 0;

    i64 prev_lstart = 0;
    for (i64 ln = 0; ln < scan_lines; ++ln) {
        i64 lstart = 0;
        i64 len = doc_read_line(d, ln, lbuf, NFD_LINE_SCAN_CAP, &lstart, 0);
        if (ln > 0 && lstart <= prev_lstart) break;
        prev_lstart = lstart;
        i64 p = 0;
        i32 ind = 0;
        while (p < len && (lbuf[p] == ' ' || lbuf[p] == '\t')) {
            ind += (lbuf[p] == '\t') ? NFD_TAB_WIDTH : 1;
            p++;
        }
        if (p >= len) continue;

        if (prev_line >= 0) {
            if (ind > prev_indent) {
                if (sp < NFD_STACK_CAP) {
                    stk[sp].start_line = prev_line;
                    stk[sp].level = prev_indent;
                    sp++;
                }
            } else if (ind <= prev_indent) {
                while (sp > 0 && stk[sp - 1].level >= ind) {
                    sp--;
                    if (prev_line > stk[sp].start_line) {
                        note_fold_emit(fold, stk[sp].start_line, prev_line, (u8)sp);
                    }
                }
            }
        }
        prev_line = ln;
        prev_indent = ind;
    }

    while (sp > 0 && prev_line >= 0) {
        sp--;
        if (prev_line > stk[sp].start_line) {
            note_fold_emit(fold, stk[sp].start_line, prev_line, (u8)sp);
        }
    }
}

static void note_fold_scan_section(const NoteDoc *d, SynLang lang, i64 scan_lines,
                                   u8 *lbuf, NoteFoldState *fold) {
    i64 sec_start = IDX_NONE;
    i64 last_nonblank = IDX_NONE;
    b32 is_unity = (lang == SYN_LANG_UNITY_YAML) ? 1 : 0;

    i64 prev_lstart = 0;
    for (i64 ln = 0; ln < scan_lines; ++ln) {
        i64 lstart = 0;
        i64 len = doc_read_line(d, ln, lbuf, NFD_LINE_SCAN_CAP, &lstart, 0);
        if (ln > 0 && lstart <= prev_lstart) break;
        prev_lstart = lstart;
        i64 p = 0;
        while (p < len && (lbuf[p] == ' ' || lbuf[p] == '\t')) p++;
        if (p >= len) continue;

        b32 is_sec = 0;
        if (is_unity) {
            if (p == 0 && len >= (i64)NFD_MD_FENCE_MIN &&
                lbuf[0] == '-' && lbuf[1] == '-' && lbuf[2] == '-' &&
                (len == (i64)NFD_MD_FENCE_MIN || lbuf[NFD_MD_FENCE_MIN] == ' ' ||
                 lbuf[NFD_MD_FENCE_MIN] == '\t')) {
                is_sec = 1;
            }
        } else if (lbuf[p] == '[') {
            for (i64 k = p + 1; k < len; ++k) {
                if (lbuf[k] == ']') {
                    is_sec = 1;
                    break;
                }
            }
        }

        if (is_sec) {
            if (sec_start >= 0 && last_nonblank > sec_start) {
                note_fold_emit(fold, sec_start, last_nonblank, 0);
            }
            sec_start = ln;
        }
        last_nonblank = ln;
    }

    if (sec_start >= 0 && last_nonblank > sec_start) {
        note_fold_emit(fold, sec_start, last_nonblank, 0);
    }
}

static b32 note_fold_is_html_void(Str name) {
    static const char *const kVoidTags[] = {
        "area", "base", "br", "col", "embed", "hr", "img",
        "input", "link", "meta", "param", "source", "track", "wbr",
    };
    for (isize i = 0; i < countof(kVoidTags); ++i) {
        if (str_eq_nocase(name, str_from_cstr(kVoidTags[i]))) return 1;
    }
    return 0;
}

static inline b32 note_fold_is_tag_ch(u8 c) {
    return (ascii_is_alnum(c) || c == '-' || c == '_' || c == ':' || c == '.') ? 1 : 0;
}

static void note_fold_scan_xml(const NoteDoc *d, SynLang lang, i64 scan_lines,
                               u8 *lbuf, NoteFoldTagFrame *stk, NoteFoldState *fold) {
    b32 is_html = (lang == SYN_LANG_HTML) ? 1 : 0;
    b32 in_cmt = 0;
    i32 sp = 0;

    i64 prev_lstart = 0;
    for (i64 ln = 0; ln < scan_lines; ++ln) {
        i64 lstart = 0;
        i64 len = doc_read_line(d, ln, lbuf, NFD_LINE_SCAN_CAP, &lstart, 0);
        if (ln > 0 && lstart <= prev_lstart) break;
        prev_lstart = lstart;
        for (i64 i = 0; i < len; ++i) {
            if (in_cmt) {
                if (i + 2 < len && lbuf[i] == '-' && lbuf[i + 1] == '-' && lbuf[i + 2] == '>') {
                    in_cmt = 0;
                    i += 2;
                }
                continue;
            }
            if (lbuf[i] != '<') continue;

            if (i + (i64)NFD_XML_CMT_OPEN - 1 < len &&
                lbuf[i + 1] == '!' && lbuf[i + 2] == '-' && lbuf[i + (i64)NFD_XML_CMT_CLOSE] == '-') {
                in_cmt = 1;
                i += NFD_XML_CMT_CLOSE;
                continue;
            }
            if (i + 1 >= len || lbuf[i + 1] == '!' || lbuf[i + 1] == '?') continue;

            b32 is_close = 0;
            i64 p = i + 1;
            if (lbuf[p] == '/') {
                is_close = 1;
                p++;
            }
            i64 name_start = p;
            while (p < len && note_fold_is_tag_ch(lbuf[p])) p++;
            i64 name_len = p - name_start;
            if (name_len <= 0 || name_len >= NFD_TAG_NAME_CAP) continue;

            b32 self_close = 0;
            u8 quote = 0;
            i64 q = p;
            while (q < len) {
                u8 ch = lbuf[q];
                if (quote) {
                    if (ch == quote) quote = 0;
                } else if (ch == '"' || ch == '\'') {
                    quote = ch;
                } else if (ch == '>') {
                    if (q > p && lbuf[q - 1] == '/') self_close = 1;
                    break;
                }
                q++;
            }

            if (is_close) {
                for (i32 m = sp - 1; m >= 0; --m) {
                    if (stk[m].name_len != (i32)name_len) continue;
                    Str a = str_make(stk[m].name, (isize)stk[m].name_len);
                    Str b = str_make(lbuf + name_start, (isize)name_len);
                    b32 eq = is_html ? str_eq_nocase(a, b) : str_eq(a, b);
                    if (eq) {
                        if (ln > stk[m].start_line) {
                            note_fold_emit(fold, stk[m].start_line, ln, (u8)m);
                        }
                        sp = m;
                        break;
                    }
                }
            } else if (!self_close) {
                Str tname = str_make(lbuf + name_start, (isize)name_len);
                if (!is_html || !note_fold_is_html_void(tname)) {
                    if (sp < NFD_STACK_CAP) {
                        stk[sp].start_line = ln;
                        stk[sp].name_len = (i32)name_len;
                        mem_copy(stk[sp].name, lbuf + name_start, (usize)name_len);
                        sp++;
                    }
                }
            }

            if (q < len) i = q;
        }
    }
}

static const f64 NFD_DEBOUNCE_SEC = 0.25;

static void note_fold_sync(NoteTab *tab) {
    if (!tab || tab->is_diff) return;
    NoteFoldMode mode = note_fold_lang_mode(tab->lang);
    if (mode == NFD_MODE_NONE && !tab->v3_ext) return;

    NoteTabV3Ext *ext = note_tab_v3_ensure(tab);
    if (!ext) return;
    NoteFoldState *fold = &ext->fold;

    if (fold->lang == tab->lang && fold->edit_gen == tab->doc.edit_gen) {
        return;
    }

    PROF_BEGIN("note_fold_sync");
    ArenaTemp scratch = scratch_begin(0, 0);
    i64 *old_col = 0;
    i32 old_col_cnt = 0;
    if (fold->any_collapsed && fold->count > 0 && fold->regions) {
        old_col = arena_push_raw(scratch.arena, i64, fold->count);
        for (i32 i = 0; i < fold->count; ++i) {
            if (fold->regions[i].collapsed) {
                old_col[old_col_cnt++] = fold->regions[i].start_line;
            }
        }
    }

    fold->count = 0;
    fold->any_collapsed = 0;
    fold->edit_gen = tab->doc.edit_gen;
    fold->lang = tab->lang;

    i64 total = doc_total_lines(&tab->doc);
    i64 scan_lines = i64_min(total, (i64)NFD_MAX_SCAN_LINES);
    if (mode != NFD_MODE_NONE && scan_lines > 1) {
        u8 *lbuf = arena_push_raw(scratch.arena, u8, NFD_LINE_SCAN_CAP);
        switch (mode) {
            case NFD_MODE_BRACE: {
                NoteFoldBraceFrame *stk = arena_push_raw(scratch.arena, NoteFoldBraceFrame, NFD_STACK_CAP);
                note_fold_scan_brace(&tab->doc, tab->lang, scan_lines, lbuf, stk, fold);
                break;
            }
            case NFD_MODE_MD: {
                NoteFoldIndentFrame *stk = arena_push_raw(scratch.arena, NoteFoldIndentFrame, NFD_STACK_CAP);
                note_fold_scan_md(&tab->doc, scan_lines, lbuf, stk, fold);
                break;
            }
            case NFD_MODE_INDENT: {
                NoteFoldIndentFrame *stk = arena_push_raw(scratch.arena, NoteFoldIndentFrame, NFD_STACK_CAP);
                note_fold_scan_indent(&tab->doc, scan_lines, lbuf, stk, fold);
                break;
            }
            case NFD_MODE_SECTION:
                note_fold_scan_section(&tab->doc, tab->lang, scan_lines, lbuf, fold);
                break;
            case NFD_MODE_XML: {
                NoteFoldTagFrame *stk = arena_push_raw(scratch.arena, NoteFoldTagFrame, NFD_STACK_CAP);
                note_fold_scan_xml(&tab->doc, tab->lang, scan_lines, lbuf, stk, fold);
                break;
            }
            default:
                break;
        }
        note_fold_sort_and_dedupe(fold);
    }

    if (old_col_cnt > 0 && fold->count > 0) {
        i32 ri = 0;
        i32 ci = 0;
        while (ri < fold->count && ci < old_col_cnt) {
            i64 sl = fold->regions[ri].start_line;
            if (sl == old_col[ci]) {
                fold->regions[ri].collapsed = 1;
                fold->any_collapsed = 1;
                ri++;
                ci++;
            } else if (sl < old_col[ci]) {
                ri++;
            } else {
                ci++;
            }
        }
    }

    scratch_end(scratch);
    PROF_END();
}

static void note_fold_sync_viewport(const NoteApp *app, NoteTab *tab, f64 now_sec) {
    if (!tab || tab->is_diff) return;
    NoteFoldMode mode = note_fold_lang_mode(tab->lang);
    if (mode == NFD_MODE_NONE && !tab->v3_ext) return;
    const NoteTabV3Ext *ext = note_tab_v3_get(tab);
    if (ext && ext->fold.lang == tab->lang && ext->fold.edit_gen == tab->doc.edit_gen) return;
    if (ext && ext->fold.lang == tab->lang && !ext->fold.any_collapsed &&
        doc_total_lines(&tab->doc) > (i64)NFD_DEFER_LINES &&
        app && app->last_user_edit_sec > 0.0 && now_sec >= app->last_user_edit_sec &&
        (now_sec - app->last_user_edit_sec) < NFD_DEBOUNCE_SEC) {
        return;
    }
    note_fold_sync(tab);
}

/* ---- O(log N) Lookup & Navigation Helpers ---- */

static i32 note_fold_lower_bound(const NoteFoldState *fold, i64 line) {
    i32 lo = 0;
    i32 hi = fold->count;
    while (lo < hi) {
        i32 mid = lo + (hi - lo) / 2;
        if (fold->regions[mid].start_line < line) lo = mid + 1;
        else hi = mid;
    }
    return lo;
}

static FoldH note_fold_region_at_line_h(const NoteTab *tab, i64 line) {
    const NoteTabV3Ext *ext = note_tab_v3_get(tab);
    if (!ext || !ext->fold.regions || ext->fold.count <= 0) return fold_h_nil();
    const NoteFoldState *fold = &ext->fold;
    i32 idx = note_fold_lower_bound(fold, line);
    if (idx < fold->count && fold->regions[idx].start_line == line) return fold_h_from_idx0(idx);
    return fold_h_nil();
}

static inline i32 note_fold_region_at_line(const NoteTab *tab, i64 line) {
    return fold_h_to_idx0(note_fold_region_at_line_h(tab, line));
}

static b32 note_fold_is_collapsed(const NoteTab *tab, i64 line) {
    FoldH fh = note_fold_region_at_line_h(tab, line);
    if (fold_h_is_nil(fh)) return 0;
    const NoteTabV3Ext *ext = note_tab_v3_get(tab);
    return ext->fold.regions[fh.v - 1u].collapsed ? 1 : 0;
}

static i64 note_fold_collapsed_end(const NoteTab *tab, i64 line) {
    FoldH fh = note_fold_region_at_line_h(tab, line);
    if (fold_h_is_nil(fh)) return line;
    const NoteTabV3Ext *ext = note_tab_v3_get(tab);
    const NoteFoldRegion *r = &ext->fold.regions[fh.v - 1u];
    return r->collapsed ? r->end_line : line;
}

static FoldH note_fold_find_hiding_region(const NoteFoldState *fold, i64 line) {
    i32 ub = note_fold_lower_bound(fold, line);
    for (i32 i = ub - 1; i >= 0; --i) {
        const NoteFoldRegion *r = &fold->regions[i];
        if (r->collapsed && line > r->start_line && line <= r->end_line) {
            return fold_h_from_idx0(i);
        }
    }
    return fold_h_nil();
}

b32 note_fold_line_is_hidden(const NoteTab *tab, i64 line) {
    const NoteTabV3Ext *ext = note_tab_v3_get(tab);
    if (!ext || !ext->fold.any_collapsed || !ext->fold.regions || ext->fold.count <= 0) {
        return 0;
    }
    return fold_h_is_valid(note_fold_find_hiding_region(&ext->fold, line));
}

static i64 note_fold_next_visible_line(const NoteTab *tab, i64 line, i32 dir) {
    if (!tab) return line;
    i64 total = doc_total_lines(&tab->doc);
    if (total <= 0) return 0;
    i64 max_ln = total - 1;
    line = i64_clamp(0, line, max_ln);

    const NoteTabV3Ext *ext = note_tab_v3_get(tab);
    if (!ext || !ext->fold.any_collapsed || !ext->fold.regions || ext->fold.count <= 0) {
        return line;
    }
    const NoteFoldState *fold = &ext->fold;

    i64 cur = line;
    for (i32 guard = 0; guard <= fold->count; ++guard) {
        FoldH hid = note_fold_find_hiding_region(fold, cur);
        if (fold_h_is_nil(hid)) return cur;
        const NoteFoldRegion *hr = &fold->regions[hid.v - 1u];
        if (dir >= 0) {
            i64 after = hr->end_line + 1;
            if (after > max_ln) {
                cur = hr->start_line;
                dir = -1;
            } else {
                cur = after;
            }
        } else {
            cur = hr->start_line;
        }
    }
    return cur;
}

static b32 note_fold_toggle_at_line(NoteApp *app, NoteTab *tab, i64 line) {
    (void)app;
    if (!tab || tab->is_diff) return 0;
    note_fold_sync(tab);
    FoldH fh = note_fold_region_at_line_h(tab, line);
    if (fold_h_is_nil(fh)) return 0;

    NoteFoldState *fold = &((NoteTabV3Ext *)tab->v3_ext)->fold;
    NoteFoldRegion *r = &fold->regions[fh.v - 1u];
    r->collapsed = r->collapsed ? 0 : 1;
    note_fold_recompute_any(fold);

    if (r->collapsed) {
        i64 cur_ln = doc_line_from_offset(&tab->doc, tab->doc.cursor);
        if (cur_ln > r->start_line && cur_ln <= r->end_line) {
            i64 off = doc_offset_from_line(&tab->doc, r->start_line);
            doc_move_cursor(&tab->doc, off, 0);
        }
    }
    return 1;
}

void note_fold_toggle_cur(NoteApp *app, NoteTab *tab) {
    if (!tab || tab->is_diff) return;
    note_fold_sync(tab);
    const NoteTabV3Ext *ext = note_tab_v3_get(tab);
    if (!ext || !ext->fold.regions || ext->fold.count <= 0) return;

    const NoteFoldState *fold = &ext->fold;
    i64 cur_ln = doc_line_from_offset(&tab->doc, tab->doc.cursor);
    i32 ub = note_fold_lower_bound(fold, cur_ln + 1);
    for (i32 i = ub - 1; i >= 0; --i) {
        if (cur_ln >= fold->regions[i].start_line && cur_ln <= fold->regions[i].end_line) {
            note_fold_toggle_at_line(app, tab, fold->regions[i].start_line);
            return;
        }
    }
}

void note_fold_all(NoteApp *app, NoteTab *tab, b32 collapse) {
    if (!tab || tab->is_diff) return;
    note_fold_sync(tab);
    NoteTabV3Ext *ext = (NoteTabV3Ext *)tab->v3_ext;
    if (!ext || !ext->fold.regions || ext->fold.count <= 0) {
        if (app) note_app_set_status(app, collapse ? "No foldable blocks" : "Unfolded all blocks");
        return;
    }

    NoteFoldState *fold = &ext->fold;
    b32 val = collapse ? 1 : 0;
    for (i32 i = 0; i < fold->count; ++i) {
        fold->regions[i].collapsed = val;
    }
    fold->any_collapsed = val;

    if (val) {
        i64 cur_ln = doc_line_from_offset(&tab->doc, tab->doc.cursor);
        if (note_fold_line_is_hidden(tab, cur_ln)) {
            i64 vis = note_fold_next_visible_line(tab, cur_ln, -1);
            i64 off = doc_offset_from_line(&tab->doc, vis);
            doc_move_cursor(&tab->doc, off, 0);
        }
        if (app) note_app_set_status_fmt(app, "Folded %d blocks", fold->count);
    } else if (app) {
        note_app_set_status(app, "Unfolded all blocks");
    }
}

void note_fold_reveal_line(NoteTab *tab, i64 line) {
    if (!tab || !tab->v3_ext) return;
    NoteFoldState *fold = &((NoteTabV3Ext *)tab->v3_ext)->fold;
    if (!fold->any_collapsed || !fold->regions || fold->count <= 0) return;

    i32 ub = note_fold_lower_bound(fold, line);
    b32 changed = 0;
    for (i32 i = 0; i < ub; ++i) {
        if (fold->regions[i].collapsed &&
            line > fold->regions[i].start_line &&
            line <= fold->regions[i].end_line) {
            fold->regions[i].collapsed = 0;
            changed = 1;
        }
    }
    if (changed) {
        note_fold_recompute_any(fold);
    }
}

static void note_fold_free(NoteTabV3Ext *ext) {
    if (!ext) return;
    if (ext->fold.regions) {
        os_mem_free(ext->fold.regions);
        ext->fold.regions = 0;
    }
    ext->fold.count = 0;
    ext->fold.cap = 0;
    ext->fold.any_collapsed = 0;
}
