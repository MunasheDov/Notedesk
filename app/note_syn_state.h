#pragma once

/*
 * app/note_syn_state.h — Multi-Line Syntax Init Helpers & SIMD Checkpoint Cache (Pure C11).
 *
 * When NOTE_SYN_TOKENIZE_HELPERS is defined (included by app/note_syntax.c), exposes only
 * pure NoteSynState continuation scanners with zero NoteApp/NoteTab/NoteDoc dependencies.
 * Otherwise (included by app/note_editor_view.h), exposes the SSE2-accelerated incremental
 * line-state checkpoint cache with early-exit convergence and 4-slot query ring cache.
 */

#include "app/note_syntax.h"

enum {
    SYN_ST_TRIPLE_LEN      = 3,
    SYN_ST_HTML_OPEN_LEN   = 4,
    SYN_ST_LUA_OPEN_LEN    = 4,
    SYN_ST_TOML_EXTRA_Q    = 2,
    SYN_ST_MAX_DEPTH       = 255,
    SYN_ST_RUST_CHAR_MAX   = 12,
    SYN_ST_HTML_STYLE_LEN  = 5,
    SYN_ST_HTML_SCRIPT_LEN = 6,
    SYN_ST_HTML_CLOSE_ST   = 7,
    SYN_ST_HTML_CLOSE_SC   = 8,
    SYN_ST_HTML_TYPE_LEN   = 4,
    SYN_ST_HTML_JSON_DEPTH = 2,
};

static inline i32 syn_scan_rust_char_lit(const u8 *d, i32 len, i32 start) {
    if (start + 2 >= len) return 0;
    if (d[start + 1] == '\\') {
        i32 lim = i32_min(len, start + SYN_ST_RUST_CHAR_MAX);
        for (i32 k = start + 2; k < lim; ++k) {
            if (d[k] == '\n' || d[k] == '\r') return 0;
            if (d[k] == '\'') return k + 1;
        }
        return 0;
    }
    if (d[start + 1] != '\'' && d[start + 1] != '\n' && d[start + 1] != '\r' &&
        d[start + 2] == '\'') return start + SYN_ST_TRIPLE_LEN;
    return 0;
}

#ifdef NOTE_SYN_TOKENIZE_HELPERS

static i32 syn_scan_delim2(const u8 *d, i32 len, i32 start, u8 e0, u8 e1) {
    for (i32 i = start; i < len; ++i) {
        if (d[i] == e0 && i + 1 < len && d[i + 1] == e1) return i + 2;
    }
    return len;
}

static i32 syn_scan_delim3(const u8 *d, i32 len, i32 start, u8 e0, u8 e1, u8 e2) {
    for (i32 i = start; i < len; ++i) {
        if (i + SYN_ST_TRIPLE_LEN <= len && d[i] == e0 && d[i + 1] == e1 && d[i + 2] == e2) {
            return i + SYN_ST_TRIPLE_LEN;
        }
    }
    return len;
}

static i32 syn_scan_nested_block(const u8 *d, i32 len, i32 start,
                                 u8 o0, u8 o1, u8 c0, u8 c1, i32 init_depth) {
    i32 p = start;
    i32 depth = (init_depth > 0) ? init_depth : 1;
    for (i32 s = 0; s < len && p < len && depth > 0; ++s) {
        if (d[p] == o0 && p + 1 < len && d[p + 1] == o1) {
            if (depth < SYN_ST_MAX_DEPTH) depth++;
            p += 2;
        } else if (d[p] == c0 && p + 1 < len && d[p + 1] == c1) {
            depth--;
            p += 2;
        } else p++;
    }
    return p;
}

static i32 syn_scan_triple_end(const u8 *d, i32 len, i32 start, u8 q, b32 allow_esc, b32 toml_extra) {
    for (i32 i = start; i < len; ) {
        if (allow_esc && d[i] == '\\' && i + 1 < len) {
            i += 2;
            continue;
        }
        if (d[i] == q && i + 2 < len && d[i + 1] == q && d[i + 2] == q) {
            i += SYN_ST_TRIPLE_LEN;
            if (toml_extra) {
                for (i32 ex = 0; ex < SYN_ST_TOML_EXTRA_Q && i < len && d[i] == q; ++ex) i++;
            }
            return i;
        }
        i++;
    }
    return len;
}

static i32 syn_scan_init_state(const u8 *d, i32 len, SynLang lang, NoteSynState st, SynTokKind *out_kind) {
    if (st.mode == SYN_ST_NONE || len <= 0) return 0;
    if (st.mode == SYN_ST_BLOCK_CMT) {
        if (out_kind) *out_kind = SYN_COMMENT;
        if (lang == SYN_LANG_RUST || lang == SYN_LANG_ODIN) {
            return syn_scan_nested_block(d, len, 0, '/', '*', '*', '/', (i32)st.depth);
        }
        if (lang == SYN_LANG_HASKELL) return syn_scan_nested_block(d, len, 0, '{', '-', '-', '}', (i32)st.depth);
        if (lang == SYN_LANG_HTML || lang == SYN_LANG_XML) return syn_scan_delim3(d, len, 0, '-', '-', '>');
        return syn_scan_delim2(d, len, 0, (lang == SYN_LANG_LUA) ? ']' : '*', (lang == SYN_LANG_LUA) ? ']' : '/');
    }
    if (st.mode == SYN_ST_TRIPLE_DQ || st.mode == SYN_ST_TRIPLE_SQ) {
        if (out_kind) *out_kind = SYN_STRING;
        b32 is_dq = (st.mode == SYN_ST_TRIPLE_DQ);
        b32 is_toml = (lang == SYN_LANG_TOML);
        b32 allow_esc = (lang == SYN_LANG_CSHARP) ? 0 : (is_dq || !is_toml);
        return syn_scan_triple_end(d, len, 0, is_dq ? '"' : '\'', allow_esc, is_toml);
    }
    if (st.mode == SYN_ST_BACKTICK) {
        if (out_kind) *out_kind = SYN_STRING;
        b32 allow_esc = (lang == SYN_LANG_JS || lang == SYN_LANG_SHELL);
        for (i32 i = 0; i < len; ) {
            if (allow_esc && d[i] == '\\' && i + 1 < len) i += 2;
            else if (d[i] == '`') return i + 1;
            else i++;
        }
        return len;
    }
    if (st.mode == SYN_ST_HTML_STYLE_CMT || st.mode == SYN_ST_HTML_SCRIPT_CMT) {
        if (out_kind) *out_kind = SYN_COMMENT;
        return syn_scan_delim2(d, len, 0, '*', '/');
    }
    if (st.mode == SYN_ST_HTML_SCRIPT_BT) {
        if (out_kind) *out_kind = SYN_STRING;
        for (i32 i = 0; i < len; ) {
            if (d[i] == '\\' && i + 1 < len) i += 2;
            else if (d[i] == '`') return i + 1;
            else i++;
        }
        return len;
    }
    return 0;
}

static void syn_shift_spans(SynSpan *spans, i32 count, i32 delta) {
    if (!spans || delta == 0) return;
    for (i32 i = 0; i < count; ++i) {
        spans[i].start += delta;
        spans[i].end += delta;
    }
}

#else /* !NOTE_SYN_TOKENIZE_HELPERS */

#if defined(__SSE2__)
#include <emmintrin.h>
#endif

enum {
    SYN_CP_STRIDE        = 128,
    SYN_CP_INIT_CAP      = 256,
    SYN_SCAN_CHUNK       = 65536,
    SYN_SCAN_LOOKAHEAD   = 16,
    SYN_BUDGET_BYTES     = 1024 * 1024,
    SYN_SSE2_WIDTH       = 16,
    SYN_Q_SLOTS          = 4,
    SYN_CONV_MAX_CPS     = 16,
    SYN_CONV_MAX_LINES   = 4096,
    SYN_CONV_BUDGET      = 262144,
    SYN_JS_KW_LOOKBACK   = 16,
};

typedef u8 SynSubState;
enum {
    SYN_SUB_NONE     = 0,
    SYN_SUB_LINE_CMT = 1,
    SYN_SUB_DQ       = 2,
    SYN_SUB_SQ       = 3,
    SYN_SUB_PREPROC  = 4,
    SYN_SUB_PP_DQ    = 5,
    SYN_SUB_PP_SQ    = 6,
};

enum {
    SYN_CF_MULTILINE    = 1u << 0,
    SYN_CF_NEST_CMT     = 1u << 1,
    SYN_CF_SLASH_CMT    = 1u << 2,
    SYN_CF_DASH_CMT     = 1u << 3,
    SYN_CF_BACKTICK     = 1u << 4,
    SYN_CF_BACKTICK_ESC = 1u << 5,
    SYN_CF_RUST_SQ      = 1u << 6,
    SYN_CF_NO_BLK_CMT   = 1u << 7,
};

typedef struct {
    i64          line;
    i64          byte_off;
    NoteSynState state;
} NoteSynCp;

typedef struct {
    i64          line;
    i64          off;
    NoteSynState state;
} NoteSynQSlot;

typedef struct {
    SynLang      lang;
    u64          edit_gen;
    i64          doc_total_bytes;
    i64          doc_total_lines;
    i64          synced_lines;
    i64          synced_off;
    const u8    *doc_orig_ptr;
    NoteSynState synced_state;
    SynSubState  synced_sub;
    u8           synced_esc;
    u8           q_next;
    u32          conv_count;
    NoteSynQSlot q_slots[SYN_Q_SLOTS];
    NoteSynCp   *cps;
    i32          cp_count;
    i32          cp_cap;
} NoteSynCache;

typedef struct {
    NoteSynState  st;
    SynSubState   sub;
    u8            esc;
    i64           cur_line;
    i64           target_line;
    i64           chunk_base;
    NoteSynCache *record_cache;
} SynScanCursor;

static u32 syn_lang_state_flags(SynLang lang) {
    static const u8 kFlags[SYN_LANG_COUNT] = {
        [SYN_LANG_C]          = SYN_CF_MULTILINE | SYN_CF_SLASH_CMT,
        [SYN_LANG_CPP]        = SYN_CF_MULTILINE | SYN_CF_SLASH_CMT,
        [SYN_LANG_PYTHON]     = SYN_CF_MULTILINE,
        [SYN_LANG_RUST]       = SYN_CF_MULTILINE | SYN_CF_SLASH_CMT | SYN_CF_NEST_CMT | SYN_CF_RUST_SQ,
        [SYN_LANG_JS]         = SYN_CF_MULTILINE | SYN_CF_SLASH_CMT | SYN_CF_BACKTICK | SYN_CF_BACKTICK_ESC,
        [SYN_LANG_SHELL]      = SYN_CF_MULTILINE,
        [SYN_LANG_GO]         = SYN_CF_MULTILINE | SYN_CF_SLASH_CMT | SYN_CF_BACKTICK,
        [SYN_LANG_JAVA]       = SYN_CF_MULTILINE | SYN_CF_SLASH_CMT,
        [SYN_LANG_CSHARP]     = SYN_CF_MULTILINE | SYN_CF_SLASH_CMT,
        [SYN_LANG_SQL]        = SYN_CF_MULTILINE | SYN_CF_DASH_CMT,
        [SYN_LANG_HTML]       = SYN_CF_MULTILINE,
        [SYN_LANG_CSS]        = SYN_CF_MULTILINE,
        [SYN_LANG_ASM]        = SYN_CF_MULTILINE | SYN_CF_SLASH_CMT,
        [SYN_LANG_LUA]        = SYN_CF_MULTILINE,
        [SYN_LANG_ZIG]        = SYN_CF_MULTILINE | SYN_CF_SLASH_CMT | SYN_CF_NO_BLK_CMT,
        [SYN_LANG_HASKELL]    = SYN_CF_MULTILINE,
        [SYN_LANG_ODIN]       = SYN_CF_MULTILINE | SYN_CF_SLASH_CMT | SYN_CF_NEST_CMT | SYN_CF_BACKTICK,
        [SYN_LANG_TOML]       = SYN_CF_MULTILINE,
        [SYN_LANG_XML]        = SYN_CF_MULTILINE,
        [SYN_LANG_GDSCRIPT]   = SYN_CF_MULTILINE,
        [SYN_LANG_DOT]        = SYN_CF_MULTILINE | SYN_CF_SLASH_CMT,
        [SYN_LANG_YAML]       = SYN_CF_MULTILINE,
        [SYN_LANG_SHADER]     = SYN_CF_MULTILINE | SYN_CF_SLASH_CMT,
        [SYN_LANG_UNITY_YAML] = SYN_CF_MULTILINE,
    };
    return (lang < SYN_LANG_COUNT) ? (u32)kFlags[lang] : 0u;
}

static b32 syn_cache_reserve_cps(NoteSynCache *c, i32 need) {
    if (need <= c->cp_cap) return 1;
    i32 ncap = (c->cp_cap > 0) ? (c->cp_cap * 2) : SYN_CP_INIT_CAP;
    while (ncap < need) ncap *= 2;
    NoteSynCp *ncps = (NoteSynCp *)os_mem_realloc(c->cps, (usize)ncap * sizeof(NoteSynCp));
    if (!ncps) return 0;
    c->cps = ncps;
    c->cp_cap = ncap;
    return 1;
}

static void syn_cache_push_cp(NoteSynCache *c, i64 line, i64 byte_off, NoteSynState st) {
    if (!c) return;
    if (line != 0 && (line % SYN_CP_STRIDE) != 0) return;
    if (c->cp_count > 0) {
        i64 last_ln = c->cps[c->cp_count - 1].line;
        if (line < last_ln) return;
        if (line == last_ln) {
            c->cps[c->cp_count - 1].byte_off = byte_off;
            c->cps[c->cp_count - 1].state = st;
            return;
        }
    }
    if (!syn_cache_reserve_cps(c, c->cp_count + 1)) return;
    c->cps[c->cp_count].line = line;
    c->cps[c->cp_count].byte_off = byte_off;
    c->cps[c->cp_count].state = st;
    c->cp_count++;
}

static void syn_cache_clear_q(NoteSynCache *c) {
    for (i32 s = 0; s < SYN_Q_SLOTS; ++s) {
        c->q_slots[s].line = IDX_NONE;
        c->q_slots[s].off = 0;
        c->q_slots[s].state = syn_state_none();
    }
    c->q_next = 0u;
}

static void syn_cache_put_q(NoteSynCache *c, i64 line, i64 off, NoteSynState st) {
    for (i32 s = 0; s < SYN_Q_SLOTS; ++s) {
        if (c->q_slots[s].line == line) {
            c->q_slots[s].off = off;
            c->q_slots[s].state = st;
            return;
        }
    }
    i32 slot = (i32)(c->q_next % SYN_Q_SLOTS);
    c->q_slots[slot].line = line;
    c->q_slots[slot].off = off;
    c->q_slots[slot].state = st;
    c->q_next = (u8)((c->q_next + 1u) % SYN_Q_SLOTS);
}

static inline i32 syn_ctz16(u32 mask) {
#if defined(__GNUC__) || defined(__clang__)
    return (i32)__builtin_ctz(mask);
#else
    i32 n = 0;
    while (n < SYN_SSE2_WIDTH && ((mask >> (u32)n) & 1u) == 0u) n++;
    return n;
#endif
}

static inline i32 syn_sse2_scan_eol5(const u8 *d, i32 i, i32 lim, u8 c0, u8 c1, u8 c2, u8 c3, u8 c4) {
#if defined(__SSE2__)
    __m128i v_lf = _mm_set1_epi8('\n');
    __m128i v_cr = _mm_set1_epi8('\r');
    __m128i v0 = _mm_set1_epi8((char)c0);
    __m128i v1 = _mm_set1_epi8((char)c1);
    __m128i v2 = _mm_set1_epi8((char)c2);
    __m128i v3 = _mm_set1_epi8((char)c3);
    __m128i v4 = _mm_set1_epi8((char)c4);
    while (i + SYN_SSE2_WIDTH <= lim) {
        __m128i v = _mm_loadu_si128((const __m128i *)(d + i));
        __m128i m = _mm_or_si128(_mm_or_si128(_mm_cmpeq_epi8(v, v_lf), _mm_cmpeq_epi8(v, v_cr)),
                    _mm_or_si128(_mm_or_si128(_mm_cmpeq_epi8(v, v0), _mm_cmpeq_epi8(v, v1)),
                    _mm_or_si128(_mm_or_si128(_mm_cmpeq_epi8(v, v2), _mm_cmpeq_epi8(v, v3)),
                                 _mm_cmpeq_epi8(v, v4))));
        u32 mask = (u32)_mm_movemask_epi8(m);
        if (mask != 0u) return i + syn_ctz16(mask);
        i += SYN_SSE2_WIDTH;
    }
#endif
    while (i < lim) {
        u8 ch = d[i];
        if (ch == '\n' || ch == '\r' || ch == c0 || ch == c1 || ch == c2 || ch == c3 || ch == c4) break;
        i++;
    }
    return i;
}

static inline i32 syn_sse2_scan_4(const u8 *d, i32 i, i32 lim, u8 c0, u8 c1) {
    return syn_sse2_scan_eol5(d, i, lim, c0, c1, c0, c0, c0);
}

static inline b32 syn_step_eol(const u8 *d, i32 buf_len, i32 *io_i, SynScanCursor *sc) {
    i32 i = *io_i;
    *io_i = (d[i] == '\r' && i + 1 < buf_len && d[i + 1] == '\n') ? (i + 2) : (i + 1);
    sc->sub = SYN_SUB_NONE;
    sc->esc = 0u;
    sc->cur_line++;
    if (sc->record_cache && (sc->cur_line % SYN_CP_STRIDE) == 0) {
        syn_cache_push_cp(sc->record_cache, sc->cur_line, sc->chunk_base + (i64)*io_i, sc->st);
    }
    return (sc->cur_line >= sc->target_line) ? 1 : 0;
}

static inline void syn_enter_sub_quote(SynScanCursor *sc, u8 q) {
    sc->sub = (q == '"') ? SYN_SUB_DQ : SYN_SUB_SQ;
    sc->esc = 0u;
}

static inline b32 syn_st_step_esc(const u8 *d, i32 buf_len, i32 *io_i, SynScanCursor *sc) {
    sc->esc = 0u;
    if (d[*io_i] == '\n' || d[*io_i] == '\r') return syn_step_eol(d, buf_len, io_i, sc);
    (*io_i)++;
    return 0;
}

static inline i32 syn_st_scan_to_ch_or_eol(const u8 *d, i32 lim, i32 buf_len,
                                           u8 c0, u8 c1, i32 *io_i, SynScanCursor *sc) {
    i32 i = syn_sse2_scan_4(d, *io_i, lim, c0, c1);
    *io_i = i;
    if (i >= lim) return 1;
    if (d[i] == '\n' || d[i] == '\r') return syn_step_eol(d, buf_len, io_i, sc) ? 1 : 0;
    return -1;
}

static b32 syn_step_quoted_any(const u8 *d, i32 lim, i32 buf_len, u8 q, b32 allow_esc,
                               b32 is_triple, b32 is_toml, b32 is_sub, i32 *io_i, SynScanCursor *sc) {
    if (sc->esc) return syn_st_step_esc(d, buf_len, io_i, sc);
    i32 r = syn_st_scan_to_ch_or_eol(d, lim, buf_len, q, allow_esc ? '\\' : q, io_i, sc);
    if (r >= 0) return (b32)r;
    i32 i = *io_i;
    u8 c = d[i];
    if (allow_esc && c == '\\') {
        sc->esc = 1u;
        *io_i = i + 1;
    } else if (!is_triple && c == q) {
        if (is_sub) sc->sub = (sc->sub >= SYN_SUB_PP_DQ) ? SYN_SUB_PREPROC : SYN_SUB_NONE;
        else sc->st = syn_state_none();
        *io_i = i + 1;
    } else if (is_triple && c == q && i + 2 < buf_len && d[i + 1] == q && d[i + 2] == q) {
        i += SYN_ST_TRIPLE_LEN;
        if (is_toml) {
            for (i32 ex = 0; ex < SYN_ST_TOML_EXTRA_Q && i < buf_len && d[i] == q; ++ex) i++;
        }
        sc->st = syn_state_none();
        *io_i = i;
    } else {
        *io_i = i + 1;
    }
    return 0;
}

static b32 syn_step_sub_state(const u8 *d, i32 lim, i32 buf_len, b32 sq_esc,
                              i32 *io_i, SynScanCursor *sc) {
    if (sc->sub == SYN_SUB_LINE_CMT) {
        i32 i = syn_sse2_scan_4(d, *io_i, lim, '\n', '\r');
        *io_i = i;
        return (i < lim) ? syn_step_eol(d, buf_len, io_i, sc) : 1;
    }
    u8 q = (sc->sub == SYN_SUB_DQ || sc->sub == SYN_SUB_PP_DQ) ? '"' : '\'';
    return syn_step_quoted_any(d, lim, buf_len, q, (q == '"') ? 1 : sq_esc, 0, 0, 1, io_i, sc);
}

static b32 syn_step_block_cmt(const u8 *d, i32 lim, i32 buf_len, u8 o0, u8 o1,
                              u8 c0, u8 c1, u8 c2, b32 nested, i32 *io_i, SynScanCursor *sc) {
    i32 r = syn_st_scan_to_ch_or_eol(d, lim, buf_len, c0, nested ? o0 : c0, io_i, sc);
    if (r >= 0) return (b32)r;
    i32 i = *io_i;
    u8 c = d[i];
    if (c == c0 && i + 1 < buf_len && d[i + 1] == c1 &&
        (c2 == 0u || (i + 2 < buf_len && d[i + 2] == c2))) {
        *io_i = i + ((c2 != 0u) ? SYN_ST_TRIPLE_LEN : 2);
        if (nested && sc->st.depth > 1u) sc->st.depth--;
        else sc->st = syn_state_none();
    } else if (nested && c == o0 && i + 1 < buf_len && d[i + 1] == o1) {
        *io_i = i + 2;
        if (sc->st.depth < SYN_ST_MAX_DEPTH) sc->st.depth++;
    } else {
        *io_i = i + 1;
    }
    return 0;
}

#define NOTE_SYN_ADV_STATE
#include "app/note_syn_adv.h"
#undef NOTE_SYN_ADV_STATE

#define NOTE_SYN_XML_STATE
#define NOTE_SYN_EXTRA_STATE
#include "app/note_syn_xml.h"
#undef NOTE_SYN_EXTRA_STATE
#undef NOTE_SYN_XML_STATE

static b32 syn_st_js_prev_allows_regex(const u8 *d, i32 pos) {
    i32 p = pos - 1;
    while (p >= 0 && (d[p] == ' ' || d[p] == '\t')) p--;
    if (p < 0 || d[p] == '\n' || d[p] == '\r') return 1;
    if (syn_js_punct_allows_regex(d[p])) return 1;
    if (ascii_is_alpha(d[p]) || d[p] == '_') {
        i32 e = p + 1;
        while (p >= 0 && e - p < SYN_JS_KW_LOOKBACK && (ascii_is_alnum(d[p]) || d[p] == '_')) p--;
        i32 w0 = p + 1;
        i32 wl = e - w0;
        Str w = str_make(d + w0, wl);
        if (str_eq(w, STR("return")) || str_eq(w, STR("case")) || str_eq(w, STR("throw")) ||
            str_eq(w, STR("typeof")) || str_eq(w, STR("in")) || str_eq(w, STR("of")) ||
            str_eq(w, STR("new")) || str_eq(w, STR("else")) || str_eq(w, STR("do")) ||
            str_eq(w, STR("void")) || str_eq(w, STR("delete")) || str_eq(w, STR("yield")) ||
            str_eq(w, STR("await")) || str_eq(w, STR("instanceof"))) {
            return 1;
        }
    }
    return 0;
}

static b32 syn_st_step_c_sub(const u8 *d, i32 lim, i32 buf_len, b32 is_c_cpp, i32 *io_i, SynScanCursor *sc) {
    i32 i = *io_i;
    if (sc->sub == SYN_SUB_LINE_CMT || sc->sub == SYN_SUB_PREPROC) {
        if (!is_c_cpp) return syn_step_sub_state(d, lim, buf_len, 1, io_i, sc);
        if (sc->sub == SYN_SUB_PREPROC) {
            i = syn_sse2_scan_eol5(d, i, lim, '\\', '/', '"', '\'', '\\');
            *io_i = i;
            if (i >= lim) return 1;
            u8 c = d[i];
            if (c == '\n' || c == '\r') {
                if (sc->esc) sc->st = (NoteSynState){ SYN_ST_LINE_CONT, 1u, (u8)SYN_LC_PREPROC, 0u };
                return syn_step_eol(d, buf_len, io_i, sc);
            }
            if (c == '\\') {
                sc->esc = (i + 1 < buf_len && (d[i + 1] == '\n' || d[i + 1] == '\r')) ? 1u : 0u;
                *io_i = i + 1;
            } else if (c == '/' && i + 1 < buf_len && d[i + 1] == '*') {
                sc->esc = 0u;
                sc->sub = SYN_SUB_NONE;
                sc->st = (NoteSynState){ SYN_ST_BLOCK_CMT, 1u, 0u, 0u };
                *io_i = i + 2;
            } else if (c == '/' && i + 1 < buf_len && d[i + 1] == '/') {
                sc->esc = 0u;
                sc->sub = SYN_SUB_LINE_CMT;
                *io_i = i + 2;
            } else if (c == '"' || c == '\'') {
                sc->sub = (c == '"') ? SYN_SUB_PP_DQ : SYN_SUB_PP_SQ;
                *io_i = i + 1;
            } else {
                sc->esc = 0u;
                *io_i = i + 1;
            }
            return 0;
        }
        i = syn_sse2_scan_4(d, i, lim, '\\', '\\');
        *io_i = i;
        if (i >= lim) return 1;
        if (d[i] == '\\') {
            sc->esc = (i + 1 < buf_len && (d[i + 1] == '\n' || d[i + 1] == '\r')) ? 1u : 0u;
            *io_i = i + 1;
            return 0;
        }
        if (sc->esc) sc->st = (NoteSynState){ SYN_ST_LINE_CONT, 1u, (u8)SYN_LC_CMT, 0u };
        return syn_step_eol(d, buf_len, io_i, sc);
    }
    if (is_c_cpp && sc->esc && (d[i] == '\n' || d[i] == '\r')) {
        u8 lc = (sc->sub == SYN_SUB_DQ || sc->sub == SYN_SUB_PP_DQ) ? (u8)SYN_LC_DQ : (u8)SYN_LC_SQ;
        sc->st = (NoteSynState){ SYN_ST_LINE_CONT, 1u, lc, 0u };
        return syn_step_eol(d, buf_len, io_i, sc);
    }
    return syn_step_sub_state(d, lim, buf_len, 1, io_i, sc);
}

static i32 syn_scan_buf_c_simd(const u8 *d, i32 lim, i32 buf_len, SynLang lang, u32 cf, SynScanCursor *sc) {
    i32 i = 0;
    b32 is_c_cpp = (lang == SYN_LANG_C || lang == SYN_LANG_CPP) ? 1 : 0;
    u8 e3 = (cf & SYN_CF_BACKTICK) ? '`'
          : (lang == SYN_LANG_C || lang == SYN_LANG_CPP) ? '#'
          : (lang == SYN_LANG_RUST) ? 'r'
          : (lang == SYN_LANG_CSHARP) ? '@'
          : (lang == SYN_LANG_ASM) ? ';'
          : (lang == SYN_LANG_ZIG) ? '\\' : '/';
    u8 e4 = (cf & SYN_CF_DASH_CMT) ? '-'
          : (lang == SYN_LANG_CPP) ? 'R'
          : (lang == SYN_LANG_ASM) ? '#' : '/';

    while (i < lim && sc->cur_line < sc->target_line) {
        if (sc->sub != SYN_SUB_NONE) {
            if (syn_st_step_c_sub(d, lim, buf_len, is_c_cpp, &i, sc)) break;
            continue;
        }
        if (sc->st.mode == SYN_ST_BLOCK_CMT) {
            if (syn_step_block_cmt(d, lim, buf_len, '/', '*', '*', '/', 0u, (cf & SYN_CF_NEST_CMT) != 0u, &i, sc)) break;
            continue;
        }
        if (sc->st.mode == SYN_ST_TRIPLE_DQ) {
            if (syn_step_quoted_any(d, lim, buf_len, '"', lang != SYN_LANG_CSHARP, 1, 0, 0, &i, sc)) break;
            continue;
        }
        if (sc->st.mode == SYN_ST_BACKTICK) {
            if (lang == SYN_LANG_JS) {
                if (syn_st_step_js_bt(d, lim, buf_len, &i, sc)) break;
            } else {
                if (syn_step_quoted_any(d, lim, buf_len, '`', (cf & SYN_CF_BACKTICK_ESC) != 0u, 0, 0, 0, &i, sc)) break;
            }
            continue;
        }
        if (sc->st.mode == SYN_ST_RAW_STR) {
            if (syn_st_step_raw_str(d, lim, buf_len, &i, sc)) break;
            continue;
        }
        if (sc->st.mode == SYN_ST_LINE_CONT) {
            if (syn_st_step_line_cont(d, lim, buf_len, &i, sc)) break;
            continue;
        }
        i = syn_sse2_scan_eol5(d, i, lim, '/', '"', '\'', e3, e4);
        if (i >= lim) break;
        u8 c = d[i];
        if (c == '\n' || c == '\r') {
            if (syn_step_eol(d, buf_len, &i, sc)) break;
        } else if (!(cf & SYN_CF_NO_BLK_CMT) && c == '/' && i + 1 < buf_len && d[i + 1] == '*') {
            sc->st = (NoteSynState){ SYN_ST_BLOCK_CMT, 1u, 0u, 0u };
            i += 2;
        } else if (((cf & SYN_CF_SLASH_CMT) && c == '/' && i + 1 < buf_len && d[i + 1] == '/') ||
                   ((cf & SYN_CF_DASH_CMT) && c == '-' && i + 1 < buf_len && d[i + 1] == '-')) {
            sc->sub = SYN_SUB_LINE_CMT;
            sc->esc = 0u;
            i += 2;
        } else if (lang == SYN_LANG_ASM && (c == ';' || c == '#')) {
            sc->sub = SYN_SUB_LINE_CMT;
            i++;
        } else if (lang == SYN_LANG_ZIG && c == '\\' && i + 1 < buf_len && d[i + 1] == '\\') {
            sc->sub = SYN_SUB_LINE_CMT;
            i += 2;
        } else if (is_c_cpp && c == '#') {
            i32 p = i - 1;
            while (p >= 0 && (d[p] == ' ' || d[p] == '\t')) p--;
            if (p < 0 || d[p] == '\n' || d[p] == '\r') {
                sc->sub = SYN_SUB_PREPROC;
                sc->esc = 0u;
            }
            i++;
        } else if (lang == SYN_LANG_CPP && c == 'R' && i + 2 < buf_len && d[i + 1] == '"') {
            i32 body = 0;
            i32 d0 = 0;
            i32 dlen = 0;
            b32 ok_prev = (i == 0 || !ascii_is_alnum(d[i - 1]) || d[i - 1] == 'L' ||
                           d[i - 1] == 'u' || d[i - 1] == 'U' || d[i - 1] == '8') ? 1 : 0;
            if (ok_prev && syn_match_cpp_raw_open(d, buf_len, i, &body, &d0, &dlen)) {
                sc->st = (NoteSynState){ SYN_ST_RAW_STR, (u8)dlen, (u8)SYN_RAW_CPP,
                                         syn_cpp_delim_hash(d + d0, dlen) };
                i = body;
            } else i++;
        } else if (lang == SYN_LANG_RUST && c == 'r') {
            i32 body = 0;
            i32 hashes = 0;
            b32 ok_prev = (i == 0 || (!ascii_is_alnum(d[i - 1]) && d[i - 1] != '_') ||
                           ((d[i - 1] == 'b' || d[i - 1] == 'c') &&
                            (i == 1 || (!ascii_is_alnum(d[i - 2]) && d[i - 2] != '_')))) ? 1 : 0;
            if (ok_prev && syn_match_rust_raw_open(d, buf_len, i, &body, &hashes)) {
                sc->st = (NoteSynState){ SYN_ST_RAW_STR, (u8)hashes, (u8)SYN_RAW_RUST, 0u };
                i = body;
            } else i++;
        } else if (lang == SYN_LANG_CSHARP && c == '@') {
            if (i + 1 < buf_len && d[i + 1] == '"') {
                sc->st = (NoteSynState){ SYN_ST_RAW_STR, 1u, (u8)SYN_RAW_CS_VERBATIM, 0u };
                i += 2;
            } else if (i + 2 < buf_len && d[i + 1] == '$' && d[i + 2] == '"') {
                sc->st = (NoteSynState){ SYN_ST_RAW_STR, 1u, (u8)SYN_RAW_CS_VERBATIM, 0u };
                i += SYN_ST_TRIPLE_LEN;
            } else i++;
        } else if (lang == SYN_LANG_JS && c == '/' && syn_st_js_prev_allows_regex(d, i)) {
            i32 re = syn_scan_js_regex_lit(d, buf_len, i);
            i = (re > i) ? re : (i + 1);
        } else if ((lang == SYN_LANG_JAVA || lang == SYN_LANG_CSHARP) && c == '"' &&
                   i + 2 < buf_len && d[i + 1] == '"' && d[i + 2] == '"') {
            sc->st = (NoteSynState){ SYN_ST_TRIPLE_DQ, 1u, 0u, 0u };
            sc->esc = 0u;
            i += SYN_ST_TRIPLE_LEN;
        } else if (lang == SYN_LANG_RUST && c == '"') {
            sc->st = (NoteSynState){ SYN_ST_RAW_STR, 1u, (u8)SYN_RAW_RUST_DQ, 0u };
            sc->esc = 0u;
            i++;
        } else if (lang == SYN_LANG_SQL && c == '\'') {
            sc->st = (NoteSynState){ SYN_ST_RAW_STR, 1u, (u8)SYN_RAW_SQL_SQ, 0u };
            sc->esc = 0u;
            i++;
        } else if (c == '"' || (c == '\'' && !(cf & SYN_CF_RUST_SQ))) {
            syn_enter_sub_quote(sc, c);
            i++;
        } else if (c == '\'') {
            i32 ce = syn_scan_rust_char_lit(d, buf_len, i);
            i = (ce > i) ? ce : (i + 1);
        } else if ((cf & SYN_CF_BACKTICK) && c == '`') {
            sc->st = (NoteSynState){ SYN_ST_BACKTICK, 1u, 0u, 0u };
            sc->esc = 0u;
            i++;
        } else i++;
    }
    return i;
}

static i32 syn_scan_buf_triple_simd(const u8 *d, i32 lim, i32 buf_len, b32 is_toml, SynScanCursor *sc) {
    i32 i = 0;
    while (i < lim && sc->cur_line < sc->target_line) {
        if (sc->sub != SYN_SUB_NONE) {
            if (syn_step_sub_state(d, lim, buf_len, !is_toml, &i, sc)) break;
            continue;
        }
        if (sc->st.mode == SYN_ST_TRIPLE_DQ || sc->st.mode == SYN_ST_TRIPLE_SQ) {
            b32 is_dq = (sc->st.mode == SYN_ST_TRIPLE_DQ);
            if (syn_step_quoted_any(d, lim, buf_len, is_dq ? '"' : '\'', is_dq || !is_toml, 1, is_toml, 0, &i, sc)) break;
            continue;
        }
        i = syn_sse2_scan_eol5(d, i, lim, '#', '"', '\'', '#', '#');
        if (i >= lim) break;
        u8 c = d[i];
        if (c == '\n' || c == '\r') {
            if (syn_step_eol(d, buf_len, &i, sc)) break;
        } else if (c == '#') {
            sc->sub = SYN_SUB_LINE_CMT;
            i++;
        } else if (c == '"' || c == '\'') {
            if (i + 2 < buf_len && d[i + 1] == c && d[i + 2] == c) {
                sc->st = (NoteSynState){ (c == '"') ? SYN_ST_TRIPLE_DQ : SYN_ST_TRIPLE_SQ, 1u, 0u, 0u };
                sc->esc = 0u;
                i += SYN_ST_TRIPLE_LEN;
            } else {
                sc->sub = (c == '"') ? SYN_SUB_PP_DQ : SYN_SUB_PP_SQ;
                i++;
            }
        } else i++;
    }
    return i;
}

static b32 syn_scan_doc_range(const NoteDoc *doc, SynLang lang, i64 *io_off,
                              SynScanCursor *sc, i64 budget_bytes) {
    ArenaTemp scratch = scratch_begin(0, 0);
    u8 *buf = arena_push_raw(scratch.arena, u8, SYN_SCAN_CHUNK + SYN_SCAN_LOOKAHEAD);
    i64 scanned = 0;
    b32 hit_budget = 0;
    u32 cflags = syn_lang_state_flags(lang);

    while (*io_off < doc->total_bytes && sc->cur_line < sc->target_line) {
        if (budget_bytes > 0 && scanned >= budget_bytes) {
            hit_budget = 1;
            break;
        }
        i64 got = doc_read_bytes(doc, *io_off, buf, (i64)(SYN_SCAN_CHUNK + SYN_SCAN_LOOKAHEAD));
        if (got <= 0) break;
        i32 lim = (*io_off + got >= doc->total_bytes) ? (i32)got : (i32)i64_max(1, got - SYN_SCAN_LOOKAHEAD);
        sc->chunk_base = *io_off;
        i32 adv = (lang == SYN_LANG_PYTHON || lang == SYN_LANG_TOML || lang == SYN_LANG_GDSCRIPT)
                      ? syn_scan_buf_triple_simd(buf, lim, (i32)got, lang == SYN_LANG_TOML, sc)
                  : (lang == SYN_LANG_HTML || lang == SYN_LANG_XML)
                      ? syn_scan_buf_xml_html_simd(buf, lim, (i32)got, sc)
                  : (lang == SYN_LANG_LUA || lang == SYN_LANG_HASKELL)
                      ? syn_scan_buf_lua_hs_v2_simd(buf, lim, (i32)got, lang == SYN_LANG_HASKELL, sc)
                  : (lang == SYN_LANG_DOT)
                      ? syn_scan_buf_dot_simd(buf, lim, (i32)got, sc)
                  : (lang == SYN_LANG_SHELL)
                      ? syn_scan_buf_shell_simd(buf, lim, (i32)got, sc)
                  : (lang == SYN_LANG_YAML || lang == SYN_LANG_UNITY_YAML)
                      ? syn_scan_buf_yaml_simd(buf, lim, (i32)got, sc)
                  : (lang == SYN_LANG_SHADER)
                      ? syn_scan_buf_shader_simd(buf, lim, (i32)got, sc)
                      : syn_scan_buf_c_simd(buf, lim, (i32)got, lang, cflags, sc);
        if (adv <= 0) break;
        *io_off += (i64)adv;
        scanned += (i64)adv;
    }
    scratch_end(scratch);
    return hit_budget;
}

static void syn_cache_reset(NoteSynCache *c, const NoteDoc *doc, SynLang lang) {
    c->lang = lang;
    c->edit_gen = doc->edit_gen;
    c->doc_total_bytes = doc->total_bytes;
    c->doc_total_lines = doc_total_lines(doc);
    c->doc_orig_ptr = doc->orig_map.data;
    c->synced_lines = 0;
    c->synced_off = 0;
    c->synced_state = syn_state_none();
    c->synced_sub = SYN_SUB_NONE;
    c->synced_esc = 0u;
    c->cp_count = 0;
    syn_cache_clear_q(c);
    syn_cache_push_cp(c, 0, 0, c->synced_state);
}

static b32 syn_cache_try_converge(NoteSynCache *c, const NoteDoc *doc, SynLang lang,
                                  i32 lo, i64 dirty, i64 byte_delta, i64 line_delta) {
    i32 old_count = c->cp_count;
    if (old_count <= lo + 1) return 0;
    if (line_delta < -SYN_CONV_MAX_LINES || line_delta > SYN_CONV_MAX_LINES) return 0;

    NoteSynCp fresh[SYN_CONV_MAX_CPS];
    i32 fresh_n = 0;
    i64 off = c->cps[lo].byte_off;
    i64 budget_left = SYN_CONV_BUDGET;
    SynScanCursor sc = {
        c->cps[lo].state, SYN_SUB_NONE, 0u,
        c->cps[lo].line, c->cps[lo].line, off, 0,
    };
    i32 k_lim = i32_min(old_count, lo + 1 + SYN_CONV_MAX_CPS);

    for (i32 k = lo + 1; k < k_lim; ++k) {
        i64 cand_line = c->cps[k].line + line_delta;
        i64 cand_off = c->cps[k].byte_off + byte_delta;
        if (cand_line <= sc.cur_line || cand_off <= off || cand_off > doc->total_bytes) continue;
        sc.target_line = cand_line;
        i64 before_off = off;
        b32 hit = syn_scan_doc_range(doc, lang, &off, &sc, budget_left);
        budget_left -= (off - before_off);
        if (hit || budget_left <= 0) return 0;
        if (sc.cur_line == cand_line && off == cand_off && sc.sub == SYN_SUB_NONE &&
            syn_state_eq(sc.st, c->cps[k].state)) {
            for (i32 j = k; j < old_count; ++j) {
                c->cps[j].line += line_delta;
                c->cps[j].byte_off += byte_delta;
            }
            i32 tail_n = old_count - k;
            i32 dst = lo + 1 + fresh_n;
            if (!syn_cache_reserve_cps(c, dst + tail_n)) return 0;
            if (dst != k) {
                mem_move(&c->cps[dst], &c->cps[k], (usize)tail_n * sizeof(NoteSynCp));
            }
            for (i32 f = 0; f < fresh_n; ++f) c->cps[lo + 1 + f] = fresh[f];
            c->cp_count = dst + tail_n;
            if (c->synced_off >= dirty) {
                if (c->synced_lines + line_delta >= cand_line && c->synced_off + byte_delta >= cand_off) {
                    c->synced_lines += line_delta;
                    c->synced_off += byte_delta;
                } else {
                    c->synced_lines = cand_line;
                    c->synced_off = cand_off;
                    c->synced_state = sc.st;
                    c->synced_sub = SYN_SUB_NONE;
                    c->synced_esc = 0u;
                }
            }
            for (i32 s = 0; s < SYN_Q_SLOTS; ++s) {
                if (c->q_slots[s].line >= 0 && c->q_slots[s].off >= dirty) {
                    if (c->q_slots[s].off + byte_delta >= cand_off &&
                        c->q_slots[s].line + line_delta >= cand_line) {
                        c->q_slots[s].line += line_delta;
                        c->q_slots[s].off += byte_delta;
                    } else {
                        c->q_slots[s].line = IDX_NONE;
                    }
                }
            }
            c->conv_count++;
            return 1;
        }
        if (sc.cur_line == cand_line && sc.sub == SYN_SUB_NONE && fresh_n < SYN_CONV_MAX_CPS) {
            fresh[fresh_n++] = (NoteSynCp){ sc.cur_line, off, sc.st };
        }
    }
    return 0;
}

static void syn_cache_sync_invalidation(NoteSynCache *c, const NoteDoc *doc, SynLang lang) {
    if (c->lang != lang || c->cp_count <= 0 || doc->edit_gen < c->edit_gen ||
        c->doc_orig_ptr != doc->orig_map.data) {
        syn_cache_reset(c, doc, lang);
        return;
    }
    if (c->edit_gen == doc->edit_gen) {
        if (c->doc_total_bytes != doc->total_bytes) syn_cache_reset(c, doc, lang);
        return;
    }
    u64 prev_gen = c->edit_gen;
    i64 byte_delta = doc->total_bytes - c->doc_total_bytes;
    i64 cur_lines = doc_total_lines(doc);
    i64 line_delta = cur_lines - c->doc_total_lines;
    c->edit_gen = doc->edit_gen;
    c->doc_total_bytes = doc->total_bytes;
    c->doc_total_lines = cur_lines;

    i64 dirty = doc->min_dirty_off;
    if (dirty < 0 || dirty == I64_MAX) {
        syn_cache_reset(c, doc, lang);
        return;
    }

    i32 lo = 0;
    if (dirty > 0) {
        i32 hi = c->cp_count;
        while (lo + 1 < hi) {
            i32 mid = lo + (hi - lo) / 2;
            if (c->cps[mid].byte_off < dirty) lo = mid;
            else hi = mid;
        }
    }

    if (doc->edit_gen == prev_gen + 1u &&
        syn_cache_try_converge(c, doc, lang, lo, dirty, byte_delta, line_delta)) {
        return;
    }

    c->cp_count = lo + 1;
    i32 best_q = IDX_NONE;
    for (i32 s = 0; s < SYN_Q_SLOTS; ++s) {
        if (c->q_slots[s].line >= 0 && c->q_slots[s].off >= dirty) {
            c->q_slots[s].line = IDX_NONE;
        } else if (c->q_slots[s].line >= c->cps[lo].line) {
            if (best_q < 0 || c->q_slots[s].line > c->q_slots[best_q].line) best_q = s;
        }
    }
    if (c->synced_off >= dirty) {
        if (best_q >= 0) {
            c->synced_lines = c->q_slots[best_q].line;
            c->synced_off = c->q_slots[best_q].off;
            c->synced_state = c->q_slots[best_q].state;
        } else {
            c->synced_lines = c->cps[lo].line;
            c->synced_off = c->cps[lo].byte_off;
            c->synced_state = c->cps[lo].state;
        }
        c->synced_sub = SYN_SUB_NONE;
        c->synced_esc = 0u;
    }
}

#ifndef NOTE_SYN_STATE_NO_IMPL
void note_tab_free_syn_cache(NoteTab *tab) {
    if (!tab || !tab->syn_cache) return;
    NoteSynCache *c = (NoteSynCache *)tab->syn_cache;
    os_mem_free(c->cps);
    os_mem_free(c);
    tab->syn_cache = 0;
}
#endif

static NoteSynState note_syn_state_at_line(NoteApp *app, NoteTab *tab, i64 target_line) {
    NoteSynState none = syn_state_none();
    if (!tab || !(syn_lang_state_flags(tab->lang) & SYN_CF_MULTILINE)) return none;
    if (target_line <= 0) {
        if (tab->syn_cache) syn_cache_sync_invalidation((NoteSynCache *)tab->syn_cache, &tab->doc, tab->lang);
        return none;
    }
    NoteSynCache *c = (NoteSynCache *)tab->syn_cache;
    if (!c) {
        c = (NoteSynCache *)os_mem_calloc(1, sizeof(NoteSynCache));
        if (!c) return none;
        syn_cache_clear_q(c);
        tab->syn_cache = c;
    }
    syn_cache_sync_invalidation(c, &tab->doc, tab->lang);
    for (i32 s = 0; s < SYN_Q_SLOTS; ++s) {
        if (c->q_slots[s].line == target_line) return c->q_slots[s].state;
    }

    if (target_line > c->synced_lines && c->synced_off < tab->doc.total_bytes) {
        SynScanCursor sc = {
            c->synced_state, c->synced_sub, c->synced_esc,
            c->synced_lines, target_line, c->synced_off, c,
        };
        i64 off = c->synced_off;
        b32 hit_budget = syn_scan_doc_range(&tab->doc, tab->lang, &off, &sc, SYN_BUDGET_BYTES);
        c->synced_lines = sc.cur_line;
        c->synced_off = off;
        c->synced_state = sc.st;
        c->synced_sub = sc.sub;
        c->synced_esc = sc.esc;
        if (sc.cur_line == target_line && sc.sub == SYN_SUB_NONE) {
            syn_cache_put_q(c, target_line, off, sc.st);
            return sc.st;
        }
        if (hit_budget) {
            if (app) app->animating = 1;
            return none;
        }
        return sc.st;
    }
    if (target_line == c->synced_lines && c->synced_sub == SYN_SUB_NONE) {
        syn_cache_put_q(c, target_line, c->synced_off, c->synced_state);
        return c->synced_state;
    }

    i32 lo = 0;
    i32 hi = c->cp_count;
    while (lo + 1 < hi) {
        i32 mid = lo + (hi - lo) / 2;
        if (c->cps[mid].line <= target_line) lo = mid;
        else hi = mid;
    }
    if (lo < 0 || lo >= c->cp_count) return none;
    i64 start_line = c->cps[lo].line;
    i64 start_off = c->cps[lo].byte_off;
    NoteSynState start_st = c->cps[lo].state;
    for (i32 s = 0; s < SYN_Q_SLOTS; ++s) {
        if (c->q_slots[s].line >= start_line && c->q_slots[s].line < target_line) {
            start_line = c->q_slots[s].line;
            start_off = c->q_slots[s].off;
            start_st = c->q_slots[s].state;
        }
    }
    if (start_line < target_line) {
        SynScanCursor sc = { start_st, SYN_SUB_NONE, 0u, start_line, target_line, start_off, 0 };
        (void)syn_scan_doc_range(&tab->doc, tab->lang, &start_off, &sc, 0);
        start_line = sc.cur_line;
        start_st = sc.st;
    }
    syn_cache_put_q(c, start_line, start_off, start_st);
    return start_st;
}

static i32 note_syn_tokenize_run(NoteApp *app, NoteTab *tab, const u8 *buf, i32 run_s, i32 run_e,
                                 i64 run_ln, SynSpan *out, i32 max_spans) {
    NoteSynState init_st = note_syn_state_at_line(app, tab, run_ln);
    i32 n = syn_tokenize_ex(str_make(buf + run_s, run_e - run_s), tab->lang, init_st, out, max_spans);
    for (i32 k = 0; k < n; ++k) {
        out[k].start += run_s;
        out[k].end += run_s;
    }
    return n;
}

#endif /* NOTE_SYN_TOKENIZE_HELPERS */
