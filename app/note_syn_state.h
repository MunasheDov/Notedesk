#pragma once

/*
 * app/note_syn_state.h — Multi-Line Syntax Init Helpers & SIMD Checkpoint Cache (Pure C11).
 *
 * When NOTE_SYN_TOKENIZE_HELPERS is defined (included by app/note_syntax.c), exposes only
 * pure NoteSynState continuation scanners with zero NoteApp/NoteTab/NoteDoc dependencies.
 * Otherwise (included by app/note_editor_view.h), exposes the SSE2-accelerated incremental
 * line-state checkpoint cache for O(1)/microsecond multi-line syntax highlighting on large files.
 */

#include "app/note_syntax.h"

enum {
    SYN_ST_TRIPLE_LEN    = 3,
    SYN_ST_HTML_OPEN_LEN = 4,
    SYN_ST_LUA_OPEN_LEN  = 4,
    SYN_ST_TOML_EXTRA_Q  = 2,
    SYN_ST_MAX_DEPTH     = 255,
    SYN_ST_RUST_CHAR_MAX = 12,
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
    i32 p = start, depth = (init_depth > 0) ? init_depth : 1;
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
        if (lang == SYN_LANG_HTML) return syn_scan_delim3(d, len, 0, '-', '-', '>');
        return syn_scan_delim2(d, len, 0, (lang == SYN_LANG_LUA) ? ']' : '*', (lang == SYN_LANG_LUA) ? ']' : '/');
    }
    if (st.mode == SYN_ST_TRIPLE_DQ || st.mode == SYN_ST_TRIPLE_SQ) {
        if (out_kind) *out_kind = SYN_STRING;
        b32 is_dq = (st.mode == SYN_ST_TRIPLE_DQ), is_toml = (lang == SYN_LANG_TOML);
        return syn_scan_triple_end(d, len, 0, is_dq ? '"' : '\'', is_dq || !is_toml, is_toml);
    }
    if (st.mode == SYN_ST_BACKTICK) {
        if (out_kind) *out_kind = SYN_STRING;
        b32 allow_esc = (lang == SYN_LANG_JS);
        for (i32 i = 0; i < len; ) {
            if (allow_esc && d[i] == '\\' && i + 1 < len) i += 2;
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
    SYN_CP_STRIDE      = 128,
    SYN_CP_INIT_CAP    = 256,
    SYN_SCAN_CHUNK     = 65536,
    SYN_SCAN_LOOKAHEAD = 16,
    SYN_BUDGET_BYTES   = 1024 * 1024,
    SYN_SSE2_WIDTH     = 16,
};

typedef u8 SynSubState;
enum { SYN_SUB_NONE = 0, SYN_SUB_LINE_CMT = 1, SYN_SUB_DQ = 2, SYN_SUB_SQ = 3 };

enum {
    SYN_CF_MULTILINE    = 1u << 0,
    SYN_CF_NEST_CMT     = 1u << 1,
    SYN_CF_SLASH_CMT    = 1u << 2,
    SYN_CF_DASH_CMT     = 1u << 3,
    SYN_CF_BACKTICK     = 1u << 4,
    SYN_CF_BACKTICK_ESC = 1u << 5,
    SYN_CF_RUST_SQ      = 1u << 6,
};

typedef struct {
    i64          byte_off;
    NoteSynState state;
} NoteSynCp;

typedef struct {
    SynLang      lang;
    u64          edit_gen;
    i64          doc_total_bytes, synced_lines, synced_off, last_q_line, last_q_off;
    const u8    *doc_orig_ptr;
    NoteSynState synced_state, last_q_state;
    SynSubState  synced_sub;
    u8           synced_esc;
    NoteSynCp   *cps;
    i32          cp_count, cp_cap;
} NoteSynCache;

typedef struct {
    NoteSynState  st;
    SynSubState   sub;
    u8            esc;
    i64           cur_line, target_line, chunk_base;
    NoteSynCache *record_cache;
} SynScanCursor;

static u32 syn_lang_state_flags(SynLang lang) {
    static const u8 kFlags[SYN_LANG_COUNT] = {
        [SYN_LANG_C]       = SYN_CF_MULTILINE | SYN_CF_SLASH_CMT,
        [SYN_LANG_CPP]     = SYN_CF_MULTILINE | SYN_CF_SLASH_CMT,
        [SYN_LANG_PYTHON]  = SYN_CF_MULTILINE,
        [SYN_LANG_RUST]    = SYN_CF_MULTILINE | SYN_CF_SLASH_CMT | SYN_CF_NEST_CMT | SYN_CF_RUST_SQ,
        [SYN_LANG_JS]      = SYN_CF_MULTILINE | SYN_CF_SLASH_CMT | SYN_CF_BACKTICK | SYN_CF_BACKTICK_ESC,
        [SYN_LANG_GO]      = SYN_CF_MULTILINE | SYN_CF_SLASH_CMT | SYN_CF_BACKTICK,
        [SYN_LANG_JAVA]    = SYN_CF_MULTILINE | SYN_CF_SLASH_CMT,
        [SYN_LANG_CSHARP]  = SYN_CF_MULTILINE | SYN_CF_SLASH_CMT,
        [SYN_LANG_SQL]     = SYN_CF_MULTILINE | SYN_CF_DASH_CMT,
        [SYN_LANG_HTML]    = SYN_CF_MULTILINE,
        [SYN_LANG_CSS]     = SYN_CF_MULTILINE,
        [SYN_LANG_LUA]     = SYN_CF_MULTILINE,
        [SYN_LANG_HASKELL] = SYN_CF_MULTILINE,
        [SYN_LANG_ODIN]    = SYN_CF_MULTILINE | SYN_CF_SLASH_CMT | SYN_CF_NEST_CMT | SYN_CF_BACKTICK,
        [SYN_LANG_TOML]    = SYN_CF_MULTILINE,
    };
    return (lang < SYN_LANG_COUNT) ? (u32)kFlags[lang] : 0u;
}

static void syn_cache_push_cp(NoteSynCache *c, i64 line, i64 byte_off, NoteSynState st) {
    if (!c || (line % SYN_CP_STRIDE) != 0) return;
    i32 idx = (i32)(line / SYN_CP_STRIDE);
    if (idx >= c->cp_cap) {
        i32 ncap = (c->cp_cap > 0) ? (c->cp_cap * 2) : SYN_CP_INIT_CAP;
        while (ncap <= idx) ncap *= 2;
        NoteSynCp *ncps = (NoteSynCp *)os_mem_realloc(c->cps, (usize)ncap * sizeof(NoteSynCp));
        if (!ncps) return;
        c->cps = ncps;
        c->cp_cap = ncap;
    }
    c->cps[idx].byte_off = byte_off;
    c->cps[idx].state = st;
    if (idx >= c->cp_count) c->cp_count = idx + 1;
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
    __m128i v_lf = _mm_set1_epi8('\n'), v_cr = _mm_set1_epi8('\r');
    __m128i v0 = _mm_set1_epi8((char)c0), v1 = _mm_set1_epi8((char)c1);
    __m128i v2 = _mm_set1_epi8((char)c2), v3 = _mm_set1_epi8((char)c3), v4 = _mm_set1_epi8((char)c4);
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

static b32 syn_step_quoted_any(const u8 *d, i32 lim, i32 buf_len, u8 q, b32 allow_esc,
                               b32 is_triple, b32 is_toml, b32 is_sub, i32 *io_i, SynScanCursor *sc) {
    i32 i = *io_i;
    if (sc->esc) {
        sc->esc = 0u;
        if (d[i] == '\n' || d[i] == '\r') return syn_step_eol(d, buf_len, io_i, sc);
        *io_i = i + 1;
        return 0;
    }
    i = syn_sse2_scan_4(d, i, lim, q, allow_esc ? '\\' : q);
    *io_i = i;
    if (i >= lim) return 1;
    u8 c = d[i];
    if (c == '\n' || c == '\r') return syn_step_eol(d, buf_len, io_i, sc);
    if (allow_esc && c == '\\') {
        sc->esc = 1u;
        *io_i = i + 1;
    } else if (!is_triple && c == q) {
        if (is_sub) sc->sub = SYN_SUB_NONE;
        else sc->st = (NoteSynState){ SYN_ST_NONE, 0u };
        *io_i = i + 1;
    } else if (is_triple && c == q && i + 2 < buf_len && d[i + 1] == q && d[i + 2] == q) {
        i += SYN_ST_TRIPLE_LEN;
        if (is_toml) {
            for (i32 ex = 0; ex < SYN_ST_TOML_EXTRA_Q && i < buf_len && d[i] == q; ++ex) i++;
        }
        sc->st = (NoteSynState){ SYN_ST_NONE, 0u };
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
    u8 q = (sc->sub == SYN_SUB_DQ) ? '"' : '\'';
    return syn_step_quoted_any(d, lim, buf_len, q, (sc->sub == SYN_SUB_DQ) ? 1 : sq_esc, 0, 0, 1, io_i, sc);
}

static b32 syn_step_block_cmt(const u8 *d, i32 lim, i32 buf_len, u8 o0, u8 o1,
                              u8 c0, u8 c1, u8 c2, b32 nested, i32 *io_i, SynScanCursor *sc) {
    i32 i = syn_sse2_scan_4(d, *io_i, lim, c0, nested ? o0 : c0);
    *io_i = i;
    if (i >= lim) return 1;
    u8 c = d[i];
    if (c == '\n' || c == '\r') return syn_step_eol(d, buf_len, io_i, sc);
    if (c == c0 && i + 1 < buf_len && d[i + 1] == c1 &&
        (c2 == 0u || (i + 2 < buf_len && d[i + 2] == c2))) {
        *io_i = i + ((c2 != 0u) ? SYN_ST_TRIPLE_LEN : 2);
        if (nested && sc->st.depth > 1u) sc->st.depth--;
        else sc->st = (NoteSynState){ SYN_ST_NONE, 0u };
    } else if (nested && c == o0 && i + 1 < buf_len && d[i + 1] == o1) {
        *io_i = i + 2;
        if (sc->st.depth < SYN_ST_MAX_DEPTH) sc->st.depth++;
    } else {
        *io_i = i + 1;
    }
    return 0;
}

static i32 syn_scan_buf_c_simd(const u8 *d, i32 lim, i32 buf_len, u32 cf, SynScanCursor *sc) {
    i32 i = 0;
    u8 bt = (cf & SYN_CF_BACKTICK) ? '`' : '/', da = (cf & SYN_CF_DASH_CMT) ? '-' : '/';
    while (i < lim && sc->cur_line < sc->target_line) {
        if (sc->sub != SYN_SUB_NONE) {
            if (syn_step_sub_state(d, lim, buf_len, 1, &i, sc)) break;
            continue;
        }
        if (sc->st.mode == SYN_ST_BLOCK_CMT) {
            if (syn_step_block_cmt(d, lim, buf_len, '/', '*', '*', '/', 0u, (cf & SYN_CF_NEST_CMT) != 0u, &i, sc)) break;
            continue;
        }
        if (sc->st.mode == SYN_ST_BACKTICK) {
            if (syn_step_quoted_any(d, lim, buf_len, '`', (cf & SYN_CF_BACKTICK_ESC) != 0u, 0, 0, 0, &i, sc)) break;
            continue;
        }
        i = syn_sse2_scan_eol5(d, i, lim, '/', '"', '\'', bt, da);
        if (i >= lim) break;
        u8 c = d[i];
        if (c == '\n' || c == '\r') {
            if (syn_step_eol(d, buf_len, &i, sc)) break;
        } else if (c == '/' && i + 1 < buf_len && d[i + 1] == '*') {
            sc->st = (NoteSynState){ SYN_ST_BLOCK_CMT, 1u };
            i += 2;
        } else if (((cf & SYN_CF_SLASH_CMT) && c == '/' && i + 1 < buf_len && d[i + 1] == '/') ||
                   ((cf & SYN_CF_DASH_CMT) && c == '-' && i + 1 < buf_len && d[i + 1] == '-')) {
            sc->sub = SYN_SUB_LINE_CMT;
            i += 2;
        } else if (c == '"' || (c == '\'' && !(cf & SYN_CF_RUST_SQ))) {
            syn_enter_sub_quote(sc, c);
            i++;
        } else if (c == '\'') {
            i32 ce = syn_scan_rust_char_lit(d, buf_len, i);
            i = (ce > i) ? ce : (i + 1);
        } else if ((cf & SYN_CF_BACKTICK) && c == '`') {
            sc->st = (NoteSynState){ SYN_ST_BACKTICK, 1u };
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
                sc->st = (NoteSynState){ (c == '"') ? SYN_ST_TRIPLE_DQ : SYN_ST_TRIPLE_SQ, 1u };
                sc->esc = 0u;
                i += SYN_ST_TRIPLE_LEN;
            } else {
                syn_enter_sub_quote(sc, c);
                i++;
            }
        } else i++;
    }
    return i;
}

static i32 syn_scan_buf_html_simd(const u8 *d, i32 lim, i32 buf_len, SynScanCursor *sc) {
    i32 i = 0;
    while (i < lim && sc->cur_line < sc->target_line) {
        if (sc->st.mode == SYN_ST_BLOCK_CMT) {
            if (syn_step_block_cmt(d, lim, buf_len, 0u, 0u, '-', '-', '>', 0, &i, sc)) break;
            continue;
        }
        i = syn_sse2_scan_4(d, i, lim, '<', '<');
        if (i >= lim) break;
        if (d[i] == '\n' || d[i] == '\r') {
            if (syn_step_eol(d, buf_len, &i, sc)) break;
        } else if (d[i] == '<' && i + SYN_ST_HTML_OPEN_LEN <= buf_len &&
                   d[i + 1] == '!' && d[i + 2] == '-' && d[i + SYN_ST_TRIPLE_LEN] == '-') {
            sc->st = (NoteSynState){ SYN_ST_BLOCK_CMT, 1u };
            i += SYN_ST_HTML_OPEN_LEN;
        } else i++;
    }
    return i;
}

static i32 syn_scan_buf_lua_hs_simd(const u8 *d, i32 lim, i32 buf_len, b32 is_hs, SynScanCursor *sc) {
    i32 i = 0;
    while (i < lim && sc->cur_line < sc->target_line) {
        if (sc->sub != SYN_SUB_NONE) {
            if (syn_step_sub_state(d, lim, buf_len, 1, &i, sc)) break;
            continue;
        }
        if (sc->st.mode == SYN_ST_BLOCK_CMT) {
            b32 done = is_hs ? syn_step_block_cmt(d, lim, buf_len, '{', '-', '-', '}', 0u, 1, &i, sc)
                             : syn_step_block_cmt(d, lim, buf_len, 0u, 0u, ']', ']', 0u, 0, &i, sc);
            if (done) break;
            continue;
        }
        i = syn_sse2_scan_eol5(d, i, lim, '-', '"', '\'', is_hs ? '{' : '-', '-');
        if (i >= lim) break;
        u8 c = d[i];
        if (c == '\n' || c == '\r') {
            if (syn_step_eol(d, buf_len, &i, sc)) break;
        } else if (is_hs && c == '{' && i + 1 < buf_len && d[i + 1] == '-') {
            sc->st = (NoteSynState){ SYN_ST_BLOCK_CMT, 1u };
            i += 2;
        } else if (!is_hs && c == '-' && i + SYN_ST_LUA_OPEN_LEN <= buf_len &&
                   d[i + 1] == '-' && d[i + 2] == '[' && d[i + SYN_ST_TRIPLE_LEN] == '[') {
            sc->st = (NoteSynState){ SYN_ST_BLOCK_CMT, 1u };
            i += SYN_ST_LUA_OPEN_LEN;
        } else if (c == '-' && i + 1 < buf_len && d[i + 1] == '-') {
            sc->sub = SYN_SUB_LINE_CMT;
            i += 2;
        } else if (c == '"' || c == '\'') {
            syn_enter_sub_quote(sc, c);
            i++;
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
        i32 adv = (lang == SYN_LANG_PYTHON || lang == SYN_LANG_TOML)
                      ? syn_scan_buf_triple_simd(buf, lim, (i32)got, lang == SYN_LANG_TOML, sc)
                  : (lang == SYN_LANG_HTML)
                      ? syn_scan_buf_html_simd(buf, lim, (i32)got, sc)
                  : (lang == SYN_LANG_LUA || lang == SYN_LANG_HASKELL)
                      ? syn_scan_buf_lua_hs_simd(buf, lim, (i32)got, lang == SYN_LANG_HASKELL, sc)
                      : syn_scan_buf_c_simd(buf, lim, (i32)got, cflags, sc);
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
    c->doc_orig_ptr = doc->orig_map.data;
    c->synced_lines = c->synced_off = c->last_q_off = 0;
    c->last_q_line = IDX_NONE;
    c->synced_state = c->last_q_state = (NoteSynState){ SYN_ST_NONE, 0u };
    c->synced_sub = SYN_SUB_NONE;
    c->synced_esc = 0u;
    c->cp_count = 0;
    syn_cache_push_cp(c, 0, 0, c->synced_state);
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
    c->edit_gen = doc->edit_gen;
    c->doc_total_bytes = doc->total_bytes;
    i64 dirty = doc->min_dirty_off;
    if (dirty <= 0 || dirty == I64_MAX) {
        syn_cache_reset(c, doc, lang);
        return;
    }
    i32 lo = 0, hi = c->cp_count;
    while (lo + 1 < hi) {
        i32 mid = lo + (hi - lo) / 2;
        if (c->cps[mid].byte_off < dirty) lo = mid;
        else hi = mid;
    }
    c->cp_count = lo + 1;
    b32 keep_last_q = (c->last_q_line >= 0 && c->last_q_off < dirty);
    if (!keep_last_q) {
        c->last_q_line = IDX_NONE;
        c->last_q_off = 0;
        c->last_q_state = (NoteSynState){ SYN_ST_NONE, 0u };
    }
    if (c->synced_off >= dirty) {
        if (keep_last_q && c->last_q_line >= (i64)lo * SYN_CP_STRIDE) {
            c->synced_lines = c->last_q_line;
            c->synced_off = c->last_q_off;
            c->synced_state = c->last_q_state;
        } else {
            c->synced_lines = (i64)lo * SYN_CP_STRIDE;
            c->synced_off = c->cps[lo].byte_off;
            c->synced_state = c->cps[lo].state;
        }
        c->synced_sub = SYN_SUB_NONE;
        c->synced_esc = 0u;
    }
}

void note_tab_free_syn_cache(NoteTab *tab) {
    if (!tab || !tab->syn_cache) return;
    NoteSynCache *c = (NoteSynCache *)tab->syn_cache;
    os_mem_free(c->cps);
    os_mem_free(c);
    tab->syn_cache = 0;
}

static NoteSynState note_syn_state_at_line(NoteApp *app, NoteTab *tab, i64 target_line) {
    NoteSynState none = { SYN_ST_NONE, 0u };
    if (!tab || !(syn_lang_state_flags(tab->lang) & SYN_CF_MULTILINE)) return none;
    if (target_line <= 0) {
        if (tab->syn_cache) syn_cache_sync_invalidation((NoteSynCache *)tab->syn_cache, &tab->doc, tab->lang);
        return none;
    }
    NoteSynCache *c = (NoteSynCache *)tab->syn_cache;
    if (!c) {
        c = (NoteSynCache *)os_mem_calloc(1, sizeof(NoteSynCache));
        if (!c) return none;
        c->last_q_line = IDX_NONE;
        tab->syn_cache = c;
    }
    syn_cache_sync_invalidation(c, &tab->doc, tab->lang);
    if (c->last_q_line == target_line) return c->last_q_state;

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
            c->last_q_line = target_line;
            c->last_q_off = off;
            c->last_q_state = sc.st;
            return sc.st;
        }
        if (hit_budget) {
            if (app) app->animating = 1;
            return none;
        }
        return sc.st;
    }
    if (target_line == c->synced_lines && c->synced_sub == SYN_SUB_NONE) {
        c->last_q_line = target_line;
        c->last_q_off = c->synced_off;
        c->last_q_state = c->synced_state;
        return c->synced_state;
    }

    i32 cp_idx = i32_min((i32)(target_line / SYN_CP_STRIDE), c->cp_count - 1);
    if (cp_idx < 0) return none;
    i64 start_line = (i64)cp_idx * SYN_CP_STRIDE, start_off = c->cps[cp_idx].byte_off;
    NoteSynState start_st = c->cps[cp_idx].state;
    if (c->last_q_line >= start_line && c->last_q_line < target_line) {
        start_line = c->last_q_line;
        start_off = c->last_q_off;
        start_st = c->last_q_state;
    }
    if (start_line < target_line) {
        SynScanCursor sc = { start_st, SYN_SUB_NONE, 0u, start_line, target_line, start_off, 0 };
        (void)syn_scan_doc_range(&tab->doc, tab->lang, &start_off, &sc, 0);
        start_line = sc.cur_line;
        start_st = sc.st;
    }
    c->last_q_line = start_line;
    c->last_q_off = start_off;
    c->last_q_state = start_st;
    return start_st;
}

#endif /* NOTE_SYN_TOKENIZE_HELPERS */
