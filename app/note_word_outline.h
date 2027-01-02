#pragma once

/*
 * app/note_word_outline.h — Collapsible Document Map / Outline Sidebar (Pure C11).
 *
 * Included by app/note_views.c (via app/note_views_dock.h).
 * Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe, zero verify-ui violations.
 */

#include "app/note_word_shared.h"
#include "app/note_i18n.h"

static NoteTab *note_html_wy_preview_tab_for(NoteTab *tab, b32 sync_now);

enum {
    WOUT_MAX_ITEMS     = 512,
    WOUT_LABEL_CAP     = 80,
    WOUT_SCAN_LINES    = 4000,
    WOUT_SCAN_BYTES    = 512 * 1024,
    WOUT_HDR_H_MIN     = 22,
    WOUT_ROW_H_MIN     = 20,
    WOUT_CLOSE_W_MIN   = 22,
    WOUT_PAD_X_MIN     = 6,
    WOUT_IND_STEP_MIN  = 8,
    WOUT_MAX_HEAD_LVL  = 6,
    WOUT_MAX_HEAD_IND  = 3,
    WOUT_SB_MIN_W      = 8,
    WOUT_WHEEL_LINES   = 3,
    WOUT_LN_BUF_CAP    = 16,
    WOUT_RST_ADORN_MIN = 3,
    WOUT_TEX_LVL_CHAP  = 1,
    WOUT_TEX_LVL_SEC   = 2,
    WOUT_TEX_LVL_SUB   = 3,
    WOUT_TEX_LVL_SSUB  = 4,
    WOUT_RST_LVL_EQ    = 1,
    WOUT_RST_LVL_DASH  = 2,
    WOUT_RST_LVL_TILDE = 3,
    WOUT_RST_LVL_CARET = 4,
    WOUT_RST_LVL_OTHER = 5,
    WOUT_DEC_BASE      = 10,
    WOUT_STRIP_DEPTH   = 4,
    WOUT_U_OPEN_LEN    = 3,
    WOUT_U_CLOSE_LEN   = 4,
    WOUT_DELIM_TRIPLE  = 3,
};

static const f32 WOUT_HDR_H_DP    = 26.0f;
static const f32 WOUT_ROW_H_DP    = 24.0f;
static const f32 WOUT_CLOSE_W_DP  = 26.0f;
static const f32 WOUT_PAD_X_DP    = 8.0f;
static const f32 WOUT_IND_STEP_DP = 10.0f;

typedef struct {
    i64  line;
    u8   level;
    char label[WOUT_LABEL_CAP];
} WordOutlineItem;

typedef struct {
    u64             tab_uid;
    u64             edit_gen;
    i64             doc_total_bytes;
    SynLang         lang;
    i32             custom_lang_id;
    u64             data_lang_gen;
    b32             word_mode;
    b32             has_toc_asset;
    u64             toc_asset_hash;
    i32             count;
    i32             last_active_idx;
    u64             last_active_tab_uid;
    WordOutlineItem items[WOUT_MAX_ITEMS];
} WordOutlineCache;

static WordOutlineCache *g_word_outline_cache = 0;

static inline b32 word_outline_is_word_ch(u8 ch) {
    return (ascii_is_alnum(ch) || ch >= UTF8_ASCII_LIMIT) ? 1 : 0;
}

static isize word_outline_find_close_delim(Str s, isize from, u8 ch, i32 run_len) {
    for (isize i = from; i + (isize)run_len <= s.len; ++i) {
        if (s.data[i] == '\\' && i + 1 < s.len) {
            i++;
            continue;
        }
        b32 match = 1;
        for (i32 k = 0; k < run_len; ++k) {
            if (s.data[i + k] != ch) {
                match = 0;
                break;
            }
        }
        if (!match) continue;
        if (run_len == 1 && i > from && s.data[i - 1] == ' ') continue;
        if (ch == '_' && run_len == 1 && i + 1 < s.len && word_outline_is_word_ch(s.data[i + 1])) continue;
        return i;
    }
    return IDX_NONE;
}

static void word_outline_strip_md_rec(Str raw, char *out, isize cap, isize *io_len, i32 depth) {
    if (!raw.data || raw.len <= 0 || !out || !io_len || cap <= 1) return;
    isize p = 0;
    while (p < raw.len && *io_len < cap - 1) {
        u8 ch = raw.data[p];
        if (ch == '\\' && p + 1 < raw.len) {
            out[(*io_len)++] = (char)raw.data[p + 1];
            p += 2;
            continue;
        }
        if (ch == '`') {
            isize ticks = 0;
            while (p + ticks < raw.len && raw.data[p + ticks] == '`') ticks++;
            isize cl = IDX_NONE;
            for (isize j = p + ticks; j + ticks <= raw.len; ++j) {
                b32 ok = 1;
                for (isize k = 0; k < ticks; ++k) {
                    if (raw.data[j + k] != '`') {
                        ok = 0;
                        break;
                    }
                }
                if (ok && (j + ticks == raw.len || raw.data[j + ticks] != '`')) {
                    cl = j;
                    break;
                }
            }
            if (cl != IDX_NONE) {
                isize cs = p + ticks;
                isize ce = cl;
                if (ce - cs >= 2 && raw.data[cs] == ' ' && raw.data[ce - 1] == ' ') {
                    cs++;
                    ce--;
                }
                for (isize j = cs; j < ce && *io_len < cap - 1; ++j) out[(*io_len)++] = (char)raw.data[j];
                p = cl + ticks;
                continue;
            }
        }
        if ((ch == '[' || (ch == '!' && p + 1 < raw.len && raw.data[p + 1] == '[')) && depth < WOUT_STRIP_DEPTH) {
            isize lb = (ch == '!') ? (p + 2) : (p + 1);
            isize rb = lb;
            i32 bdepth = 1;
            while (rb < raw.len && bdepth > 0) {
                if (raw.data[rb] == '\\' && rb + 1 < raw.len) {
                    rb += 2;
                    continue;
                }
                if (raw.data[rb] == '[') bdepth++;
                else if (raw.data[rb] == ']') {
                    bdepth--;
                    if (bdepth == 0) break;
                }
                rb++;
            }
            if (rb < raw.len && raw.data[rb] == ']' && rb + 1 < raw.len && raw.data[rb + 1] == '(') {
                isize rp = rb + 2;
                i32 pdepth = 1;
                while (rp < raw.len && pdepth > 0) {
                    if (raw.data[rp] == '\\' && rp + 1 < raw.len) {
                        rp += 2;
                        continue;
                    }
                    if (raw.data[rp] == '(') pdepth++;
                    else if (raw.data[rp] == ')') {
                        pdepth--;
                        if (pdepth == 0) break;
                    }
                    rp++;
                }
                if (rp < raw.len && raw.data[rp] == ')') {
                    word_outline_strip_md_rec(str_slice(raw, lb, rb), out, cap, io_len, depth + 1);
                    p = rp + 1;
                    continue;
                }
            }
        }
        if ((ch == '*' || ch == '_' || ch == '~' || ch == '=') && depth < WOUT_STRIP_DEPTH) {
            i32 rlen = 1;
            if (p + 2 < raw.len && raw.data[p + 1] == ch && raw.data[p + 2] == ch && (ch == '*' || ch == '_')) {
                rlen = WOUT_DELIM_TRIPLE;
            } else if (p + 1 < raw.len && raw.data[p + 1] == ch) {
                rlen = 2;
            }
            b32 allow = 1;
            if ((ch == '~' || ch == '=') && rlen < 2) allow = 0;
            if (rlen == 1 && p + 1 < raw.len && raw.data[p + 1] == ' ') allow = 0;
            if (ch == '_' && rlen == 1 && p > 0 && word_outline_is_word_ch(raw.data[p - 1])) allow = 0;
            if (allow) {
                isize cl = word_outline_find_close_delim(raw, p + (isize)rlen, ch, rlen);
                if (cl > p + (isize)rlen) {
                    word_outline_strip_md_rec(str_slice(raw, p + (isize)rlen, cl), out, cap, io_len, depth + 1);
                    p = cl + (isize)rlen;
                    continue;
                }
            }
        }
        if (ch == '<' && p + (isize)WOUT_U_OPEN_LEN <= raw.len &&
            str_eq_nocase(str_slice(raw, p, p + (isize)WOUT_U_OPEN_LEN), STR("<u>"))) {
            p += (isize)WOUT_U_OPEN_LEN;
            continue;
        }
        if (ch == '<' && p + (isize)WOUT_U_CLOSE_LEN <= raw.len &&
            str_eq_nocase(str_slice(raw, p, p + (isize)WOUT_U_CLOSE_LEN), STR("</u>"))) {
            p += (isize)WOUT_U_CLOSE_LEN;
            continue;
        }
        out[(*io_len)++] = (char)ch;
        p++;
    }
    out[*io_len] = 0;
}

static Str word_outline_strip_md_inline(Str raw, char *out, isize out_cap) {
    if (!out || out_cap <= 1) return STR_EMPTY;
    isize len = 0;
    out[0] = 0;
    word_outline_strip_md_rec(str_trim(raw), out, out_cap, &len, 0);
    return str_trim(str_make(out, len));
}

static void word_outline_push(WordOutlineCache *oc, i64 line, u8 level, Str label) {
    if (!oc || oc->count >= WOUT_MAX_ITEMS) return;
    Str t = str_trim(label);
    if (t.len <= 0) return;
    WordOutlineItem *it = &oc->items[oc->count++];
    it->line = line;
    it->level = level;
    isize n = isize_min(t.len, (isize)WOUT_LABEL_CAP - 1);
    mem_copy(it->label, t.data, (usize)n);
    it->label[n] = 0;
}

static b32 word_outline_match_code_sym(Str line, Str *out_label, u8 *out_lvl) {
    isize ind = 0;
    while (ind < line.len && (line.data[ind] == ' ' || line.data[ind] == '\t')) ind++;
    if (ind >= line.len) return 0;
    Str t = str_trim(str_slice(line, ind, line.len));
    if (t.len <= 0) return 0;
    if (str_starts_with(t, STR("//")) || str_starts_with(t, STR("/*")) ||
        t.data[0] == '*' || t.data[0] == '#') {
        return 0;
    }

    static const char *const kTypeKw[] = {
        "struct ", "class ", "interface ", "trait ", "enum ", "impl ", "typedef struct",
    };
    for (usize i = 0; i < countof(kTypeKw); ++i) {
        if (str_starts_with(t, str_from_cstr(kTypeKw[i]))) {
            *out_label = t;
            *out_lvl = (ind > 0) ? 2u : 1u;
            return 1;
        }
    }

    static const char *const kFnKw[] = {
        "def ", "async def ", "fn ", "pub fn ", "pub(crate) fn ", "async fn ",
        "func ", "function ", "export function ", "async function ", "proc ",
    };
    for (usize i = 0; i < countof(kFnKw); ++i) {
        if (str_starts_with(t, str_from_cstr(kFnKw[i]))) {
            *out_label = t;
            *out_lvl = (ind > 0) ? 2u : 1u;
            return 1;
        }
    }

    /* Odin declarations: `name :: proc` / `name :: struct` */
    isize odin_sep = str_find(t, STR("::"));
    if (odin_sep > 0 && ind == 0) {
        Str rhs = str_trim(str_slice(t, odin_sep + 2, t.len));
        if (str_starts_with(rhs, STR("proc")) || str_starts_with(rhs, STR("struct")) ||
            str_starts_with(rhs, STR("enum")) || str_starts_with(rhs, STR("union"))) {
            *out_label = str_trim(str_slice(t, 0, odin_sep));
            *out_lvl = str_starts_with(rhs, STR("proc")) ? 2u : 1u;
            return 1;
        }
    }

    /* C/C++ top-level static or typed function signatures ending in `{` or `)` */
    if (ind == 0 && (str_starts_with(t, STR("static ")) || str_find(t, STR("(")) > 0)) {
        isize lp = str_find(t, STR("("));
        if (lp > 0 && !str_starts_with(t, STR("if ")) && !str_starts_with(t, STR("if(")) &&
            !str_starts_with(t, STR("for ")) && !str_starts_with(t, STR("for(")) &&
            !str_starts_with(t, STR("while ")) && !str_starts_with(t, STR("while(")) &&
            !str_starts_with(t, STR("switch ")) && !str_starts_with(t, STR("return ")) &&
            !str_starts_with(t, STR("else")) &&
            (t.data[t.len - 1] == '{' || t.data[t.len - 1] == ')')) {
            Str sig = str_trim(str_slice(t, 0, lp));
            isize sp = sig.len;
            while (sp > 0 && sig.data[sp - 1] != ' ' && sig.data[sp - 1] != '\t' && sig.data[sp - 1] != '*') {
                sp--;
            }
            Str name = str_slice(sig, sp, sig.len);
            if (name.len > 0 && (ascii_is_alpha(name.data[0]) || name.data[0] == '_')) {
                *out_label = name;
                *out_lvl = 1u;
                return 1;
            }
        }
    }
    return 0;
}

static b32 word_outline_match_prefix_head(Str line, u8 marker, Str *out_title, u8 *out_lvl) {
    if (line.len < 2 || line.data[0] != marker) return 0;
    isize hp = 0;
    while (hp < line.len && line.data[hp] == marker && hp < WOUT_MAX_HEAD_LVL) hp++;
    if (hp <= 0 || hp >= line.len || (line.data[hp] != ' ' && line.data[hp] != '\t')) return 0;
    Str title = str_trim(str_slice(line, hp, line.len));
    if (title.len <= 0) return 0;
    *out_title = title;
    *out_lvl = (u8)hp;
    return 1;
}

static b32 word_outline_match_custom_head(Str line, Str prefix, Str *out_title, u8 *out_lvl) {
    if (prefix.len <= 0 || line.len <= prefix.len) return 0;
    isize p = 0;
    while (p < line.len && p < WOUT_MAX_HEAD_IND && line.data[p] == ' ') p++;
    if (p + prefix.len >= line.len) return 0;
    if (!mem_eq(line.data + p, prefix.data, (usize)prefix.len)) return 0;

    u8 ch = prefix.data[0];
    b32 uniform = 1;
    for (isize i = 1; i < prefix.len; ++i) {
        if (prefix.data[i] != ch) {
            uniform = 0;
            break;
        }
    }

    isize hp = p;
    i32 lvl = 1;
    if (uniform) {
        isize max_run = prefix.len + (isize)(WOUT_MAX_HEAD_LVL - 1);
        while (hp < line.len && line.data[hp] == ch && hp - p < max_run) hp++;
        lvl = i32_clamp(1, (i32)((hp - p) - prefix.len) + 1, WOUT_MAX_HEAD_LVL);
    } else {
        i32 reps = 0;
        while (reps < WOUT_MAX_HEAD_LVL && hp + prefix.len <= line.len &&
               mem_eq(line.data + hp, prefix.data, (usize)prefix.len)) {
            hp += prefix.len;
            reps++;
        }
        lvl = i32_clamp(1, reps, WOUT_MAX_HEAD_LVL);
    }

    if (hp >= line.len || (line.data[hp] != ' ' && line.data[hp] != '\t')) return 0;
    Str title = str_trim(str_slice(line, hp, line.len));
    if (uniform) {
        while (title.len > 0 && title.data[title.len - 1] == ch) title.len--;
        title = str_trim(title);
    }
    if (title.len <= 0) return 0;
    *out_title = title;
    *out_lvl = (u8)lvl;
    return 1;
}

static b32 word_outline_is_rst_adorn(Str line, u8 *out_ch) {
    Str t = str_trim(line);
    if (t.len < WOUT_RST_ADORN_MIN) return 0;
    u8 ch = t.data[0];
    if (ch != '=' && ch != '-' && ch != '~' && ch != '^' &&
        ch != '"' && ch != '#' && ch != '*' && ch != '+') {
        return 0;
    }
    for (isize i = 1; i < t.len; ++i) {
        if (t.data[i] != ch) return 0;
    }
    if (out_ch) *out_ch = ch;
    return 1;
}

static u8 word_outline_rst_level(u8 ch) {
    if (ch == '=') return (u8)WOUT_RST_LVL_EQ;
    if (ch == '-') return (u8)WOUT_RST_LVL_DASH;
    if (ch == '~') return (u8)WOUT_RST_LVL_TILDE;
    if (ch == '^') return (u8)WOUT_RST_LVL_CARET;
    return (u8)WOUT_RST_LVL_OTHER;
}

static b32 word_outline_match_latex_head(Str line, Str *out_title, u8 *out_lvl) {
    static const struct { const char *cmd; u8 lvl; } kTexHeads[] = {
        { "\\chapter",       (u8)WOUT_TEX_LVL_CHAP },
        { "\\subsubsection", (u8)WOUT_TEX_LVL_SSUB },
        { "\\subsection",    (u8)WOUT_TEX_LVL_SUB  },
        { "\\section",       (u8)WOUT_TEX_LVL_SEC  },
    };
    Str t = str_trim(line);
    if (t.len <= 0 || t.data[0] == '%') return 0;
    for (usize i = 0; i < countof(kTexHeads); ++i) {
        Str cmd = str_from_cstr(kTexHeads[i].cmd);
        if (!str_starts_with(t, cmd)) continue;
        isize p = cmd.len;
        if (p < t.len && t.data[p] == '*') p++;
        while (p < t.len && (t.data[p] == ' ' || t.data[p] == '\t')) p++;
        if (p < t.len && t.data[p] == '[') {
            while (p < t.len && t.data[p] != ']') p++;
            if (p < t.len) p++;
            while (p < t.len && (t.data[p] == ' ' || t.data[p] == '\t')) p++;
        }
        if (p >= t.len || t.data[p] != '{') continue;
        isize s = p + 1;
        isize e = s;
        i32 depth = 1;
        while (e < t.len && depth > 0) {
            if (t.data[e] == '{') depth++;
            else if (t.data[e] == '}') {
                depth--;
                if (depth == 0) break;
            }
            e++;
        }
        if (e > s) {
            *out_title = str_trim(str_slice(t, s, e));
            *out_lvl = kTexHeads[i].lvl;
            return (out_title->len > 0) ? 1 : 0;
        }
    }
    return 0;
}

static b32 word_outline_is_book_tab(const NoteTab *tab) {
    if (!tab) return 0;
    if (tab->codec_id == CODEC_ID_EPUB || tab->codec_id == CODEC_ID_MOBI ||
        tab->codec_id == CODEC_ID_DOCX || tab->codec_id == CODEC_ID_ODT ||
        tab->codec_id == CODEC_ID_PDF || tab->codec_id == CODEC_ID_DJVU) {
        return 1;
    }
    return (tab->assets && note_asset_store_find(tab->assets, STR("__notedesk_toc__.tsv")) != 0) ? 1 : 0;
}

static b32 word_outline_parse_u64_dec(Str s, i64 *out_val) {
    Str t = str_trim(s);
    if (t.len <= 0) return 0;
    i64 v = 0;
    for (isize i = 0; i < t.len; ++i) {
        if (!ascii_is_digit(t.data[i])) return 0;
        if (v > (I64_MAX - (i64)(t.data[i] - '0')) / (i64)WOUT_DEC_BASE) return 0;
        v = v * (i64)WOUT_DEC_BASE + (i64)(t.data[i] - '0');
    }
    if (out_val) *out_val = v;
    return 1;
}

static b32 word_outline_load_toc_asset(WordOutlineCache *oc, const NoteAsset *a, i64 total_lines) {
    if (!oc || !a || !a->bytes || a->len <= 0) return 0;
    Str raw = str_make(a->bytes, a->len);
    i64 max_ln = i64_max(0, total_lines - 1);
    isize pos = 0;
    while (pos < raw.len && oc->count < WOUT_MAX_ITEMS) {
        isize ls = pos;
        while (pos < raw.len && raw.data[pos] != '\n') pos++;
        isize le = (pos > ls && raw.data[pos - 1] == '\r') ? (pos - 1) : pos;
        if (pos < raw.len && raw.data[pos] == '\n') pos++;
        if (le <= ls) continue;

        Str row = str_slice(raw, ls, le);
        Cut c1 = str_cut(row, '\t');
        if (!c1.ok) continue;
        Cut c2 = str_cut(c1.tail, '\t');
        if (!c2.ok) continue;
        i64 lvl = 1;
        i64 ln = 0;
        if (!word_outline_parse_u64_dec(c1.head, &lvl)) continue;
        if (!word_outline_parse_u64_dec(c2.head, &ln)) continue;
        u8 clvl = (u8)i32_clamp(1, (i32)lvl, WOUT_MAX_HEAD_LVL);
        i64 cln = i64_clamp(0, ln, max_ln);
        word_outline_push(oc, cln, clvl, c2.tail);
    }
    return (oc->count > 0) ? 1 : 0;
}

static WordOutlineCache *word_outline_sync(const NoteApp *app, const NoteTab *tab) {
    if (!tab || tab->is_diff || tab->doc.is_binary) return 0;
    if (tab->view_id == VIEW_HTML_WYSIWYG) {
        NoteTab *pt = note_html_wy_preview_tab_for((NoteTab *)tab, 1);
        if (pt) tab = pt;
    }
    if (!g_word_outline_cache) {
        g_word_outline_cache = (WordOutlineCache *)os_mem_calloc(1, sizeof(WordOutlineCache));
        if (!g_word_outline_cache) return 0;
        g_word_outline_cache->last_active_idx = IDX_NONE;
    }
    i32 custom_id = tab->custom_lang_id;
    if (custom_id <= 0 && !tab->lang_manual && tab->path[0] && note_data_lang_count(app) > 0) {
        custom_id = note_data_lang_find_by_path(app, tab->path);
    }
    u64 lang_gen = note_data_langs_gen(app);
    const NoteAsset *toc_asset = tab->assets ? note_asset_store_find(tab->assets, STR("__notedesk_toc__.tsv")) : 0;
    b32 has_toc = (toc_asset != 0) ? 1 : 0;
    u64 toc_hash = toc_asset ? toc_asset->content_hash : 0u;

    WordOutlineCache *oc = g_word_outline_cache;
    b32 same_meta = (oc->tab_uid == tab->tab_uid && oc->lang == tab->lang &&
                     oc->custom_lang_id == custom_id && oc->data_lang_gen == lang_gen &&
                     oc->word_mode == tab->word_mode && oc->has_toc_asset == has_toc &&
                     oc->toc_asset_hash == toc_hash) ? 1 : 0;
    if (same_meta && oc->edit_gen == tab->doc.edit_gen && oc->doc_total_bytes == tab->doc.total_bytes) return oc;
    static const f64 WOUT_DEBOUNCE_SEC = 0.25;
    enum { WOUT_DEFER_LINES = 256 };
    if (same_meta && doc_total_lines(&tab->doc) > (i64)WOUT_DEFER_LINES &&
        app && app->last_user_edit_sec > 0.0 && app->last_time_sec >= app->last_user_edit_sec &&
        (app->last_time_sec - app->last_user_edit_sec) < WOUT_DEBOUNCE_SEC) {
        return oc;
    }

    oc->tab_uid = tab->tab_uid;
    oc->edit_gen = tab->doc.edit_gen;
    oc->doc_total_bytes = tab->doc.total_bytes;
    oc->lang = tab->lang;
    oc->custom_lang_id = custom_id;
    oc->data_lang_gen = lang_gen;
    oc->word_mode = tab->word_mode;
    oc->has_toc_asset = has_toc;
    oc->toc_asset_hash = toc_hash;
    oc->count = 0;

    if (toc_asset && word_outline_load_toc_asset(oc, toc_asset, doc_total_lines(&tab->doc))) {
        return oc;
    }

    Str custom_hp = (custom_id > 0) ? note_data_lang_heading_prefix(app, custom_id) : STR_EMPTY;
    b32 is_md = (custom_hp.len <= 0 && (tab->lang == SYN_LANG_MARKDOWN || tab->word_mode)) ? 1 : 0;
    i64 total = i64_min(doc_total_lines(&tab->doc), (i64)WOUT_SCAN_LINES);
    i64 bytes_seen = 0;

    ArenaTemp scratch = scratch_begin(0, 0);
    u8 *lbuf = arena_push_raw(scratch.arena, u8, NOTE_LINE_READ_CAP);
    u8 *prev_buf = (tab->lang == SYN_LANG_RST) ? arena_push_raw(scratch.arena, u8, WOUT_LABEL_CAP) : 0;
    isize prev_len = 0;
    i64 prev_line_idx = IDX_NONE;

    MdFenceState fs;
    md_fence_state_reset(&fs);

    for (i64 li = 0; li < total && oc->count < WOUT_MAX_ITEMS && bytes_seen < (i64)WOUT_SCAN_BYTES; ++li) {
        i64 lread = doc_read_line(&tab->doc, li, lbuf, NOTE_LINE_READ_CAP, 0, 0);
        bytes_seen += lread + 1;
        Str line = str_make(lbuf, (isize)lread);

        if (custom_hp.len > 0) {
            Str title = STR_EMPTY;
            u8 lvl = 1u;
            if (word_outline_match_custom_head(line, custom_hp, &title, &lvl)) {
                word_outline_push(oc, li, lvl, title);
            }
        } else if (is_md) {
            i32 fstep = md_fence_step(&fs, line, li);
            if (fstep != 0 || fs.in_fence) continue;
            isize p = 0;
            while (p < line.len && p < WOUT_MAX_HEAD_IND && line.data[p] == ' ') p++;
            if (p < line.len && line.data[p] == '#') {
                isize hp = p;
                while (hp < line.len && line.data[hp] == '#' && hp - p < WOUT_MAX_HEAD_LVL) hp++;
                i32 lvl = (i32)(hp - p);
                if (lvl > 0 && hp < line.len && (line.data[hp] == ' ' || line.data[hp] == '\t')) {
                    Str title = str_trim(str_slice(line, hp, line.len));
                    while (title.len > 0 && title.data[title.len - 1] == '#') title.len--;
                    char clean_buf[WOUT_LABEL_CAP];
                    Str clean = word_outline_strip_md_inline(title, clean_buf, (isize)sizeof(clean_buf));
                    word_outline_push(oc, li, (u8)lvl, (clean.len > 0) ? clean : title);
                }
            }
        } else if (tab->lang == SYN_LANG_ORG || tab->lang == SYN_LANG_ASCIIDOC) {
            Str title = STR_EMPTY;
            u8 lvl = 1u;
            u8 marker = (tab->lang == SYN_LANG_ORG) ? (u8)'*' : (u8)'=';
            if (word_outline_match_prefix_head(line, marker, &title, &lvl)) {
                word_outline_push(oc, li, lvl, title);
            }
        } else if (tab->lang == SYN_LANG_RST) {
            u8 ach = 0u;
            if (word_outline_is_rst_adorn(line, &ach)) {
                if (prev_buf && prev_len > 0 && prev_line_idx == li - 1) {
                    word_outline_push(oc, prev_line_idx, word_outline_rst_level(ach),
                                      str_make(prev_buf, prev_len));
                }
                prev_len = 0;
                prev_line_idx = IDX_NONE;
            } else {
                Str tr = str_trim(line);
                if (prev_buf && tr.len > 0 && !str_starts_with(tr, STR(".. "))) {
                    prev_len = isize_min(tr.len, (isize)WOUT_LABEL_CAP - 1);
                    mem_copy(prev_buf, tr.data, (usize)prev_len);
                    prev_line_idx = li;
                } else {
                    prev_len = 0;
                    prev_line_idx = IDX_NONE;
                }
            }
        } else if (tab->lang == SYN_LANG_LATEX) {
            Str title = STR_EMPTY;
            u8 lvl = 1u;
            if (word_outline_match_latex_head(line, &title, &lvl)) {
                word_outline_push(oc, li, lvl, title);
            }
        } else {
            Str sym = STR_EMPTY;
            u8 lvl = 1u;
            if (word_outline_match_code_sym(line, &sym, &lvl)) {
                word_outline_push(oc, li, lvl, sym);
            }
        }
    }

    scratch_end(scratch);
    return oc;
}

void note_word_draw_outline(NoteUi *ui, Rect side_r) {
    if (!ui || !ui->app || side_r.w <= 0 || side_r.h <= 0) {
        if (ui && ui->app) {
            NoteAppV3State *v3z = note_app_v3_ensure(ui->app);
            if (v3z) v3z->outline_rect = rect_make(0, 0, 0, 0);
        }
        return;
    }
    NoteApp *app = ui->app;
    NoteAppV3State *v3 = note_app_v3_ensure(app);
    if (v3) v3->outline_rect = side_r;
    NoteTab *tab = note_app_active_tab(app);
    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;

    note_surface_begin(c, NOTE_WT_OUTLINE, STR("outline"), side_r, UI_WF_NONE);
    draw_rect_fill(c, side_r, th->bar_bg);

    Rect body = side_r;
    Rect hdr = {0};
    if (note_word_draw_dock_hdr(ui, &body, WOUT_HDR_H_DP, WOUT_HDR_H_MIN,
                                WOUT_CLOSE_W_DP, WOUT_CLOSE_W_MIN,
                                note_tr(app, STR("Close Document Outline (Ctrl+Shift+O)")), 1, &hdr)) {
        app->show_outline = 0;
        if (v3) v3->outline_rect = rect_make(0, 0, 0, 0);
    }

    i32 f11 = ui_font_px(z, app->tw.font_ui_xs);
    i32 f12 = ui_font_px(z, app->tw.font_ui_sm);
    i32 pad_x = ui_sc(z, WOUT_PAD_X_DP, WOUT_PAD_X_MIN);
    OS_FontMetrics fm12 = os_font_metrics(OS_FONT_BOLD, f12);
    b32 is_book = word_outline_is_book_tab(tab);
    Str hdr_title = is_book ? note_tr(app, STR("Table of Contents")) : note_tr(app, STR("Outline"));
    if (hdr.w > pad_x * 2) {
        canvas_push_clip(c, rect_pad_xy(hdr, pad_x, 0));
        draw_text(c, OS_FONT_BOLD, f12, hdr.x + pad_x, hdr.y + (hdr.h - fm12.line_height) / 2,
                  hdr_title, th->text);
        canvas_pop_clip(c);
    }

    WordOutlineCache *oc = word_outline_sync(app, tab);
    if (!oc || oc->count <= 0) {
        Str empty = note_tr(app, STR("No headings or symbols"));
        i32 ew = os_text_width(OS_FONT_REGULAR, f11, empty);
        canvas_push_clip(c, body);
        draw_text(c, OS_FONT_REGULAR, f11, body.x + i32_max(pad_x, (body.w - ew) / 2),
                  body.y + pad_x * 2, empty, th->muted_text);
        canvas_pop_clip(c);
        note_surface_end(c);
        return;
    }

    NoteTab *nav_tab = (tab && tab->view_id == VIEW_HTML_WYSIWYG) ? note_html_wy_preview_tab_for(tab, 1) : 0;
    if (!nav_tab) nav_tab = tab;
    i64 cur_ln = doc_line_from_offset(&nav_tab->doc, nav_tab->doc.cursor);
    i32 active_idx = IDX_NONE;
    for (i32 i = 0; i < oc->count; ++i) {
        if (oc->items[i].line <= cur_ln) active_idx = i;
        else break;
    }

    i32 row_h = ui_sc(z, WOUT_ROW_H_DP, WOUT_ROW_H_MIN);
    f32 content_h = (f32)(oc->count * row_h);
    f32 max_scroll = f32_max(0.0f, content_h - (f32)body.h);

    if (active_idx != oc->last_active_idx || tab->tab_uid != oc->last_active_tab_uid) {
        oc->last_active_idx = active_idx;
        oc->last_active_tab_uid = tab->tab_uid;
        if (active_idx != IDX_NONE && !app->outline_scroll.dragging_bar && body.h > 0) {
            f32 item_top = (f32)(active_idx * row_h);
            f32 item_bot = item_top + (f32)row_h;
            f32 view_top = app->outline_scroll.cur_y;
            f32 view_bot = view_top + (f32)body.h;
            if (item_top < view_top) {
                f32 want = f32_clamp(0.0f, item_top, max_scroll);
                app->outline_scroll.cur_y = want;
                app->outline_scroll.target_y = want;
                app->outline_scroll.vel_y = 0.0f;
            } else if (item_bot > view_bot) {
                f32 want = f32_clamp(0.0f, item_bot - (f32)body.h, max_scroll);
                app->outline_scroll.cur_y = want;
                app->outline_scroll.target_y = want;
                app->outline_scroll.vel_y = 0.0f;
            }
        }
    }

    (void)ui_scroll_wheel_step(&app->outline_scroll, inp, body, max_scroll,
                               (f32)(row_h * WOUT_WHEEL_LINES), note_effective_scroll_speed(app),
                               ui->f.dt, app->scroll_smooth, ui->f.allow_input,
                               &app->animating, ui->f.needs_redraw);

    Rect list_r = body;
    if (max_scroll > 1.0f) {
        i32 sb_w = ui_sc(z, app->tw.sbar_w, WOUT_SB_MIN_W);
        Rect sb_r = rect_cut_right(&list_r, sb_w);
        ui_scrollbar(&ui->f, sb_r, content_h, (f32)list_r.h, &app->outline_scroll);
    } else {
        app->outline_scroll.dragging_bar = 0;
    }

    i32 scroll_px = (i32)(app->outline_scroll.cur_y + 0.5f);
    i32 ind_step = ui_sc(z, WOUT_IND_STEP_DP, WOUT_IND_STEP_MIN);
    i32 first_i = i32_max(0, scroll_px / i32_max(1, row_h));
    i32 last_i = i32_min(oc->count, (scroll_px + list_r.h) / i32_max(1, row_h) + 2);

    canvas_push_clip(c, list_r);
    for (i32 i = first_i; i < last_i; ++i) {
        const WordOutlineItem *it = &oc->items[i];
        i32 ry = list_r.y + i * row_h - scroll_px;
        if (ry + row_h <= list_r.y || ry >= list_r.y + list_r.h) continue;

        Rect rr = rect_make(list_r.x, ry, list_r.w, row_h);
        i32 lv_ind = i32_clamp(0, (i32)it->level - 1, WOUT_MAX_HEAD_LVL - 1) * ind_step;
        Rect row_r = rect_make(rr.x + lv_ind, rr.y, i32_max(1, rr.w - lv_ind), rr.h);
        b32 is_act = (i == active_idx) ? 1 : 0;

        char lnbuf[WOUT_LN_BUF_CAP];
        cstr_fmt(lnbuf, (isize)sizeof(lnbuf), "%lld", it->line + 1);
        Str ln_s = str_from_cstr(lnbuf);
        Str lbl = str_from_cstr(it->label);
        i32 ln_w = os_text_width(OS_FONT_REGULAR, f11, ln_s);
        i32 max_lbl_w = i32_max(1, row_r.w - pad_x * 2 - ln_w - pad_x);
        char *ebuf = arena_push_raw(&app->frame, char, WOUT_LABEL_CAP);
        Str fit = ui_ellipsize_text(lbl, is_act ? OS_FONT_BOLD : OS_FONT_REGULAR, f11, max_lbl_w,
                                    ebuf, WOUT_LABEL_CAP);

        UiBtnResult res = ui_list_row(&ui->f, row_r, fit, ln_s, f11, is_act, 1);
        if (is_act && lv_ind > 0) {
            draw_rect_fill(c, rect_make(rr.x, rr.y, lv_ind, rr.h), th->accent_bg);
        }
        if (res.clicked) {
            i64 prev_cur = nav_tab->doc.cursor;
            i64 prev_top = nav_tab->top_line;
            i64 total_ln = doc_total_lines(&nav_tab->doc);
            i64 target = i64_clamp(0, it->line, i64_max(0, total_ln - 1));
            i64 off = doc_offset_from_line(&nav_tab->doc, target);
            doc_move_cursor(&nav_tab->doc, off, 0);
            note_fold_reveal_line(nav_tab, target);
            nav_tab->top_line = target;
            nav_tab->top_subrow = 0;
            nav_tab->scroll_px_off = 0.0f;
            nav_tab->scroll_rem_px = 0.0f;
            nav_tab->scroll_vel_px = 0.0f;
            nav_tab->preferred_x_px = IDX_NONE;
            note_tab_hist_record_jump(tab, prev_cur, prev_top, off, target);
            app->focus = FOCUS_EDITOR;
            app->fast_paint.valid = 0;
            *ui->f.needs_redraw = 1;
        }
    }
    canvas_pop_clip(c);
    note_surface_end(c);
}

Str word_outline_strip_md_pub(Str raw, char *out, isize out_cap) {
    return word_outline_strip_md_inline(raw, out, out_cap);
}

i32 word_outline_sync_query_pub(const NoteApp *app, const NoteTab *tab, i32 idx,
                                char *out_label, isize cap, i64 *out_line) {
    WordOutlineCache *oc = word_outline_sync(app, tab);
    if (!oc) return 0;
    if (idx >= 0 && idx < oc->count) {
        if (out_label && cap > 0) cstr_copy_cstr(out_label, cap, oc->items[idx].label);
        if (out_line) *out_line = oc->items[idx].line;
    }
    return oc->count;
}
