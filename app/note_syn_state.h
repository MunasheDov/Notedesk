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
};

#ifdef NOTE_SYN_TOKENIZE_HELPERS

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
        } else {
            p++;
        }
    }
    return p;
}

static i32 syn_scan_triple_end(const u8 *d, i32 len, u8 q, b32 allow_esc, b32 toml_extra) {
    i32 i = 0;
    for (i32 s = 0; s < len && i < len; ++s) {
        u8 c = d[i];
        if (allow_esc && c == '\\' && i + 1 < len) {
            i += 2;
            continue;
        }
        if (c == q && i + 2 < len && d[i + 1] == q && d[i + 2] == q) {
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

static i32 syn_scan_init_state(const u8 *d, i32 len, SynLang lang,
                               NoteSynState st, SynTokKind *out_kind) {
    if (st.mode == SYN_ST_NONE || len <= 0) return 0;
    if (st.mode == SYN_ST_BLOCK_CMT) {
        if (out_kind) *out_kind = SYN_COMMENT;
        if (lang == SYN_LANG_RUST || lang == SYN_LANG_ODIN) {
            return syn_scan_nested_block(d, len, 0, '/', '*', '*', '/', (i32)st.depth);
        }
        if (lang == SYN_LANG_HASKELL) {
            return syn_scan_nested_block(d, len, 0, '{', '-', '-', '}', (i32)st.depth);
        }
        if (lang == SYN_LANG_HTML) {
            i32 i = 0;
            for (i32 s = 0; s < len && i < len; ++s) {
                if (i + SYN_ST_TRIPLE_LEN <= len && d[i] == '-' && d[i + 1] == '-' && d[i + 2] == '>') {
                    return i + SYN_ST_TRIPLE_LEN;
                }
                i++;
            }
            return len;
        }
        u8 e0 = (lang == SYN_LANG_LUA) ? ']' : '*';
        u8 e1 = (lang == SYN_LANG_LUA) ? ']' : '/';
        i32 i = 0;
        for (i32 s = 0; s < len && i < len; ++s) {
            if (d[i] == e0 && i + 1 < len && d[i + 1] == e1) return i + 2;
            i++;
        }
        return len;
    }
    if (st.mode == SYN_ST_TRIPLE_DQ) {
        if (out_kind) *out_kind = SYN_STRING;
        return syn_scan_triple_end(d, len, '"', 1, lang == SYN_LANG_TOML);
    }
    if (st.mode == SYN_ST_TRIPLE_SQ) {
        if (out_kind) *out_kind = SYN_STRING;
        b32 is_toml = (lang == SYN_LANG_TOML);
        return syn_scan_triple_end(d, len, '\'', !is_toml, is_toml);
    }
    if (st.mode == SYN_ST_BACKTICK) {
        if (out_kind) *out_kind = SYN_STRING;
        b32 allow_esc = (lang == SYN_LANG_JS);
        i32 i = 0;
        for (i32 s = 0; s < len && i < len; ++s) {
            if (allow_esc && d[i] == '\\' && i + 1 < len) {
                i += 2;
                continue;
            }
            if (d[i] == '`') return i + 1;
            i++;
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
    SYN_BUDGET_BYTES   = 16 * 1024 * 1024,
    SYN_SSE2_WIDTH     = 16,
    SYN_RUST_CHAR_SCAN = 12,
};

typedef u8 SynSubState;
enum {
    SYN_SUB_NONE     = 0,
    SYN_SUB_LINE_CMT = 1,
    SYN_SUB_DQ       = 2,
    SYN_SUB_SQ       = 3,
};

enum {
    SYN_CF_NEST_CMT     = 1u << 0,
    SYN_CF_SLASH_CMT    = 1u << 1,
    SYN_CF_DASH_CMT     = 1u << 2,
    SYN_CF_BACKTICK     = 1u << 3,
    SYN_CF_BACKTICK_ESC = 1u << 4,
    SYN_CF_RUST_SQ      = 1u << 5,
};

typedef struct {
    i64          byte_off;
    NoteSynState state;
} NoteSynCp;

typedef struct {
    SynLang      lang;
    u64          edit_gen;
    i64          doc_total_bytes;
    const u8    *doc_orig_ptr;
    i64          synced_lines;
    i64          synced_off;
    NoteSynState synced_state;
    SynSubState  synced_sub;
    u8           synced_esc;
    i64          last_q_line;
    i64          last_q_off;
    NoteSynState last_q_state;
    NoteSynCp   *cps;
    i32          cp_count;
    i32          cp_cap;
} NoteSynCache;

typedef struct {
    NoteSynState st;
    SynSubState  sub;
    u8           esc;
    i64          cur_line;
    i64          target_line;
    i64          chunk_base;
    NoteSynCache *record_cache;
} SynScanCursor;

static b32 syn_lang_has_multiline(SynLang lang) {
    switch (lang) {
    case SYN_LANG_C:
    case SYN_LANG_CPP:
    case SYN_LANG_PYTHON:
    case SYN_LANG_RUST:
    case SYN_LANG_JS:
    case SYN_LANG_GO:
    case SYN_LANG_JAVA:
    case SYN_LANG_CSHARP:
    case SYN_LANG_SQL:
    case SYN_LANG_HTML:
    case SYN_LANG_CSS:
    case SYN_LANG_LUA:
    case SYN_LANG_HASKELL:
    case SYN_LANG_ODIN:
    case SYN_LANG_TOML:
        return 1;
    default:
        return 0;
    }
}

static u32 syn_c_family_flags(SynLang lang) {
    switch (lang) {
    case SYN_LANG_C:
    case SYN_LANG_CPP:
    case SYN_LANG_JAVA:
    case SYN_LANG_CSHARP:
        return SYN_CF_SLASH_CMT;
    case SYN_LANG_RUST:
        return SYN_CF_SLASH_CMT | SYN_CF_NEST_CMT | SYN_CF_RUST_SQ;
    case SYN_LANG_JS:
        return SYN_CF_SLASH_CMT | SYN_CF_BACKTICK | SYN_CF_BACKTICK_ESC;
    case SYN_LANG_GO:
        return SYN_CF_SLASH_CMT | SYN_CF_BACKTICK;
    case SYN_LANG_ODIN:
        return SYN_CF_SLASH_CMT | SYN_CF_NEST_CMT | SYN_CF_BACKTICK;
    case SYN_LANG_SQL:
        return SYN_CF_DASH_CMT;
    case SYN_LANG_CSS:
        return 0u;
    default:
        return 0u;
    }
}

static void syn_cache_push_cp(NoteSynCache *c, i64 line, i64 byte_off, NoteSynState st) {
    if (!c || (line % SYN_CP_STRIDE) != 0) return;
    i32 idx = (i32)(line / SYN_CP_STRIDE);
    if (idx < c->cp_count) {
        c->cps[idx].byte_off = byte_off;
        c->cps[idx].state = st;
        return;
    }
    if (idx >= c->cp_cap) {
        i32 ncap = (c->cp_cap > 0) ? (c->cp_cap * 2) : SYN_CP_INIT_CAP;
        while (ncap <= idx) ncap *= 2;
        NoteSynCp *ncps = (NoteSynCp *)os_mem_alloc((usize)ncap * sizeof(NoteSynCp));
        if (!ncps) return;
        if (c->cps && c->cp_count > 0) {
            mem_copy(ncps, c->cps, (usize)c->cp_count * sizeof(NoteSynCp));
        }
        os_mem_free(c->cps);
        c->cps = ncps;
        c->cp_cap = ncap;
    }
    c->cps[idx].byte_off = byte_off;
    c->cps[idx].state = st;
    c->cp_count = idx + 1;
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

static inline b32 syn_step_eol(const u8 *d, i32 buf_len, i32 *io_i, SynScanCursor *sc) {
    i32 i = *io_i;
    if (d[i] == '\r' && i + 1 < buf_len && d[i + 1] == '\n') i += 2;
    else i++;
    *io_i = i;
    sc->sub = SYN_SUB_NONE;
    sc->esc = 0u;
    sc->cur_line++;
    if (sc->record_cache && (sc->cur_line % SYN_CP_STRIDE) == 0) {
        syn_cache_push_cp(sc->record_cache, sc->cur_line, sc->chunk_base + (i64)i, sc->st);
    }
    return (sc->cur_line >= sc->target_line) ? 1 : 0;
}

static inline i32 syn_sse2_find_eol(const u8 *d, i32 i, i32 lim) {
#if defined(__SSE2__)
    __m128i v_lf = _mm_set1_epi8('\n');
    __m128i v_cr = _mm_set1_epi8('\r');
    while (i + SYN_SSE2_WIDTH <= lim) {
        __m128i v = _mm_loadu_si128((const __m128i *)(d + i));
        __m128i m = _mm_or_si128(_mm_cmpeq_epi8(v, v_lf), _mm_cmpeq_epi8(v, v_cr));
        u32 mask = (u32)_mm_movemask_epi8(m);
        if (mask != 0u) return i + syn_ctz16(mask);
        i += SYN_SSE2_WIDTH;
    }
#endif
    while (i < lim && d[i] != '\n' && d[i] != '\r') i++;
    return i;
}

static inline i32 syn_sse2_find_quoted(const u8 *d, i32 i, i32 lim, u8 q, b32 allow_esc) {
#if defined(__SSE2__)
    __m128i v_q = _mm_set1_epi8((char)q);
    __m128i v_lf = _mm_set1_epi8('\n');
    __m128i v_cr = _mm_set1_epi8('\r');
    __m128i v_bs = _mm_set1_epi8('\\');
    while (i + SYN_SSE2_WIDTH <= lim) {
        __m128i v = _mm_loadu_si128((const __m128i *)(d + i));
        __m128i m = _mm_or_si128(_mm_cmpeq_epi8(v, v_q),
                    _mm_or_si128(_mm_cmpeq_epi8(v, v_lf), _mm_cmpeq_epi8(v, v_cr)));
        if (allow_esc) m = _mm_or_si128(m, _mm_cmpeq_epi8(v, v_bs));
        u32 mask = (u32)_mm_movemask_epi8(m);
        if (mask != 0u) return i + syn_ctz16(mask);
        i += SYN_SSE2_WIDTH;
    }
#endif
    while (i < lim) {
        u8 c = d[i];
        if (c == q || c == '\n' || c == '\r' || (allow_esc && c == '\\')) break;
        i++;
    }
    return i;
}

static b32 syn_step_sub_state(const u8 *d, i32 lim, i32 buf_len, b32 sq_esc,
                              i32 *io_i, SynScanCursor *sc) {
    i32 i = *io_i;
    if (sc->sub == SYN_SUB_LINE_CMT) {
        i = syn_sse2_find_eol(d, i, lim);
        *io_i = i;
        if (i < lim) return syn_step_eol(d, buf_len, io_i, sc);
        return 0;
    }
    u8 q = (sc->sub == SYN_SUB_DQ) ? '"' : '\'';
    b32 allow_esc = (sc->sub == SYN_SUB_DQ) ? 1 : sq_esc;
    if (sc->esc) {
        sc->esc = 0u;
        if (d[i] == '\n' || d[i] == '\r') return syn_step_eol(d, buf_len, io_i, sc);
        *io_i = i + 1;
        return 0;
    }
    i = syn_sse2_find_quoted(d, i, lim, q, allow_esc);
    *io_i = i;
    if (i >= lim) return 0;
    u8 c = d[i];
    if (c == '\n' || c == '\r') return syn_step_eol(d, buf_len, io_i, sc);
    if (allow_esc && c == '\\') {
        sc->esc = 1u;
        *io_i = i + 1;
    } else if (c == q) {
        sc->sub = SYN_SUB_NONE;
        *io_i = i + 1;
    } else {
        *io_i = i + 1;
    }
    return 0;
}

static i32 syn_scan_rust_char(const u8 *d, i32 buf_len, i32 start) {
    if (start + 2 >= buf_len) return 0;
    if (d[start + 1] == '\\') {
        i32 lim = i32_min(buf_len, start + SYN_RUST_CHAR_SCAN);
        for (i32 k = start + 2; k < lim; ++k) {
            if (d[k] == '\n' || d[k] == '\r') return 0;
            if (d[k] == '\'') return k + 1;
        }
        return 0;
    }
    if (d[start + 1] != '\'' && d[start + 1] != '\n' && d[start + 1] != '\r' &&
        d[start + 2] == '\'') {
        return start + SYN_ST_TRIPLE_LEN;
    }
    return 0;
}

static i32 syn_scan_buf_c_simd(const u8 *d, i32 lim, i32 buf_len, u32 cf, SynScanCursor *sc) {
    i32 i = 0;
#if defined(__SSE2__)
    __m128i v_lf = _mm_set1_epi8('\n');
    __m128i v_cr = _mm_set1_epi8('\r');
    __m128i v_sl = _mm_set1_epi8('/');
    __m128i v_st = _mm_set1_epi8('*');
    __m128i v_dq = _mm_set1_epi8('"');
    __m128i v_sq = _mm_set1_epi8('\'');
    __m128i v_bt = _mm_set1_epi8('`');
    __m128i v_da = _mm_set1_epi8('-');
#endif
    while (i < lim && sc->cur_line < sc->target_line) {
        if (sc->sub != SYN_SUB_NONE) {
            if (syn_step_sub_state(d, lim, buf_len, 1, &i, sc)) break;
            continue;
        }
        if (sc->st.mode == SYN_ST_BLOCK_CMT) {
#if defined(__SSE2__)
            while (i + SYN_SSE2_WIDTH <= lim) {
                __m128i v = _mm_loadu_si128((const __m128i *)(d + i));
                __m128i m = _mm_or_si128(_mm_cmpeq_epi8(v, v_st),
                            _mm_or_si128(_mm_cmpeq_epi8(v, v_lf), _mm_cmpeq_epi8(v, v_cr)));
                if (cf & SYN_CF_NEST_CMT) m = _mm_or_si128(m, _mm_cmpeq_epi8(v, v_sl));
                u32 mask = (u32)_mm_movemask_epi8(m);
                if (mask != 0u) {
                    i += syn_ctz16(mask);
                    break;
                }
                i += SYN_SSE2_WIDTH;
            }
#endif
            if (i >= lim) break;
            u8 c = d[i];
            if (c == '\n' || c == '\r') {
                if (syn_step_eol(d, buf_len, &i, sc)) break;
            } else if (c == '*' && i + 1 < buf_len && d[i + 1] == '/') {
                i += 2;
                if ((cf & SYN_CF_NEST_CMT) && sc->st.depth > 1u) {
                    sc->st.depth--;
                } else {
                    sc->st.mode = SYN_ST_NONE;
                    sc->st.depth = 0u;
                }
            } else if ((cf & SYN_CF_NEST_CMT) && c == '/' && i + 1 < buf_len && d[i + 1] == '*') {
                i += 2;
                if (sc->st.depth < SYN_ST_MAX_DEPTH) sc->st.depth++;
            } else {
                i++;
            }
            continue;
        }
        if (sc->st.mode == SYN_ST_BACKTICK) {
            b32 allow_esc = (cf & SYN_CF_BACKTICK_ESC) != 0u;
            if (sc->esc) {
                sc->esc = 0u;
                if (d[i] == '\n' || d[i] == '\r') {
                    if (syn_step_eol(d, buf_len, &i, sc)) break;
                } else {
                    i++;
                }
                continue;
            }
            i = syn_sse2_find_quoted(d, i, lim, '`', allow_esc);
            if (i >= lim) break;
            u8 c = d[i];
            if (c == '\n' || c == '\r') {
                if (syn_step_eol(d, buf_len, &i, sc)) break;
            } else if (allow_esc && c == '\\') {
                sc->esc = 1u;
                i++;
            } else if (c == '`') {
                sc->st.mode = SYN_ST_NONE;
                sc->st.depth = 0u;
                i++;
            } else {
                i++;
            }
            continue;
        }
#if defined(__SSE2__)
        while (i + SYN_SSE2_WIDTH <= lim) {
            __m128i v = _mm_loadu_si128((const __m128i *)(d + i));
            __m128i m = _mm_or_si128(_mm_cmpeq_epi8(v, v_sl),
                        _mm_or_si128(_mm_cmpeq_epi8(v, v_dq),
                        _mm_or_si128(_mm_cmpeq_epi8(v, v_sq),
                        _mm_or_si128(_mm_cmpeq_epi8(v, v_lf), _mm_cmpeq_epi8(v, v_cr)))));
            if (cf & SYN_CF_BACKTICK) m = _mm_or_si128(m, _mm_cmpeq_epi8(v, v_bt));
            if (cf & SYN_CF_DASH_CMT) m = _mm_or_si128(m, _mm_cmpeq_epi8(v, v_da));
            u32 mask = (u32)_mm_movemask_epi8(m);
            if (mask != 0u) {
                i += syn_ctz16(mask);
                break;
            }
            i += SYN_SSE2_WIDTH;
        }
#endif
        if (i >= lim) break;
        u8 c = d[i];
        if (c == '\n' || c == '\r') {
            if (syn_step_eol(d, buf_len, &i, sc)) break;
        } else if (c == '/') {
            if (i + 1 < buf_len && d[i + 1] == '*') {
                sc->st.mode = SYN_ST_BLOCK_CMT;
                sc->st.depth = 1u;
                i += 2;
            } else if ((cf & SYN_CF_SLASH_CMT) && i + 1 < buf_len && d[i + 1] == '/') {
                sc->sub = SYN_SUB_LINE_CMT;
                i += 2;
            } else {
                i++;
            }
        } else if ((cf & SYN_CF_DASH_CMT) && c == '-' && i + 1 < buf_len && d[i + 1] == '-') {
            sc->sub = SYN_SUB_LINE_CMT;
            i += 2;
        } else if (c == '"') {
            sc->sub = SYN_SUB_DQ;
            sc->esc = 0u;
            i++;
        } else if (c == '\'') {
            if (cf & SYN_CF_RUST_SQ) {
                i32 ce = syn_scan_rust_char(d, buf_len, i);
                i = (ce > i) ? ce : (i + 1);
            } else {
                sc->sub = SYN_SUB_SQ;
                sc->esc = 0u;
                i++;
            }
        } else if ((cf & SYN_CF_BACKTICK) && c == '`') {
            sc->st.mode = SYN_ST_BACKTICK;
            sc->st.depth = 1u;
            sc->esc = 0u;
            i++;
        } else {
            i++;
        }
    }
    return i;
}

static i32 syn_scan_buf_triple_simd(const u8 *d, i32 lim, i32 buf_len, b32 is_toml, SynScanCursor *sc) {
    i32 i = 0;
#if defined(__SSE2__)
    __m128i v_lf = _mm_set1_epi8('\n');
    __m128i v_cr = _mm_set1_epi8('\r');
    __m128i v_hs = _mm_set1_epi8('#');
    __m128i v_dq = _mm_set1_epi8('"');
    __m128i v_sq = _mm_set1_epi8('\'');
#endif
    while (i < lim && sc->cur_line < sc->target_line) {
        if (sc->sub != SYN_SUB_NONE) {
            if (syn_step_sub_state(d, lim, buf_len, !is_toml, &i, sc)) break;
            continue;
        }
        if (sc->st.mode == SYN_ST_TRIPLE_DQ || sc->st.mode == SYN_ST_TRIPLE_SQ) {
            u8 q = (sc->st.mode == SYN_ST_TRIPLE_DQ) ? '"' : '\'';
            b32 allow_esc = (sc->st.mode == SYN_ST_TRIPLE_DQ) || !is_toml;
            if (sc->esc) {
                sc->esc = 0u;
                if (d[i] == '\n' || d[i] == '\r') {
                    if (syn_step_eol(d, buf_len, &i, sc)) break;
                } else {
                    i++;
                }
                continue;
            }
            i = syn_sse2_find_quoted(d, i, lim, q, allow_esc);
            if (i >= lim) break;
            u8 c = d[i];
            if (c == '\n' || c == '\r') {
                if (syn_step_eol(d, buf_len, &i, sc)) break;
            } else if (allow_esc && c == '\\') {
                sc->esc = 1u;
                i++;
            } else if (c == q && i + 2 < buf_len && d[i + 1] == q && d[i + 2] == q) {
                i += SYN_ST_TRIPLE_LEN;
                if (is_toml) {
                    for (i32 ex = 0; ex < SYN_ST_TOML_EXTRA_Q && i < buf_len && d[i] == q; ++ex) i++;
                }
                sc->st.mode = SYN_ST_NONE;
                sc->st.depth = 0u;
            } else {
                i++;
            }
            continue;
        }
#if defined(__SSE2__)
        while (i + SYN_SSE2_WIDTH <= lim) {
            __m128i v = _mm_loadu_si128((const __m128i *)(d + i));
            __m128i m = _mm_or_si128(_mm_cmpeq_epi8(v, v_hs),
                        _mm_or_si128(_mm_cmpeq_epi8(v, v_dq),
                        _mm_or_si128(_mm_cmpeq_epi8(v, v_sq),
                        _mm_or_si128(_mm_cmpeq_epi8(v, v_lf), _mm_cmpeq_epi8(v, v_cr)))));
            u32 mask = (u32)_mm_movemask_epi8(m);
            if (mask != 0u) {
                i += syn_ctz16(mask);
                break;
            }
            i += SYN_SSE2_WIDTH;
        }
#endif
        if (i >= lim) break;
        u8 c = d[i];
        if (c == '\n' || c == '\r') {
            if (syn_step_eol(d, buf_len, &i, sc)) break;
        } else if (c == '#') {
            sc->sub = SYN_SUB_LINE_CMT;
            i++;
        } else if (c == '"' || c == '\'') {
            if (i + 2 < buf_len && d[i + 1] == c && d[i + 2] == c) {
                sc->st.mode = (c == '"') ? SYN_ST_TRIPLE_DQ : SYN_ST_TRIPLE_SQ;
                sc->st.depth = 1u;
                sc->esc = 0u;
                i += SYN_ST_TRIPLE_LEN;
            } else {
                sc->sub = (c == '"') ? SYN_SUB_DQ : SYN_SUB_SQ;
                sc->esc = 0u;
                i++;
            }
        } else {
            i++;
        }
    }
    return i;
}

static i32 syn_scan_buf_html_simd(const u8 *d, i32 lim, i32 buf_len, SynScanCursor *sc) {
    i32 i = 0;
    while (i < lim && sc->cur_line < sc->target_line) {
        if (sc->st.mode == SYN_ST_BLOCK_CMT) {
            i = syn_sse2_find_quoted(d, i, lim, '-', 0);
            if (i >= lim) break;
            if (d[i] == '\n' || d[i] == '\r') {
                if (syn_step_eol(d, buf_len, &i, sc)) break;
            } else if (d[i] == '-' && i + 2 < buf_len && d[i + 1] == '-' && d[i + 2] == '>') {
                sc->st.mode = SYN_ST_NONE;
                sc->st.depth = 0u;
                i += SYN_ST_TRIPLE_LEN;
            } else {
                i++;
            }
        } else {
            i = syn_sse2_find_quoted(d, i, lim, '<', 0);
            if (i >= lim) break;
            if (d[i] == '\n' || d[i] == '\r') {
                if (syn_step_eol(d, buf_len, &i, sc)) break;
            } else if (d[i] == '<' && i + SYN_ST_HTML_OPEN_LEN <= buf_len &&
                       d[i + 1] == '!' && d[i + 2] == '-' && d[i + SYN_ST_TRIPLE_LEN] == '-') {
                sc->st.mode = SYN_ST_BLOCK_CMT;
                sc->st.depth = 1u;
                i += SYN_ST_HTML_OPEN_LEN;
            } else {
                i++;
            }
        }
    }
    return i;
}

static i32 syn_scan_buf_lua_hs_simd(const u8 *d, i32 lim, i32 buf_len, b32 is_hs, SynScanCursor *sc) {
    i32 i = 0;
#if defined(__SSE2__)
    __m128i v_lf = _mm_set1_epi8('\n');
    __m128i v_cr = _mm_set1_epi8('\r');
    __m128i v_da = _mm_set1_epi8('-');
    __m128i v_lb = _mm_set1_epi8('{');
    __m128i v_dq = _mm_set1_epi8('"');
    __m128i v_sq = _mm_set1_epi8('\'');
#endif
    while (i < lim && sc->cur_line < sc->target_line) {
        if (sc->sub != SYN_SUB_NONE) {
            if (syn_step_sub_state(d, lim, buf_len, 1, &i, sc)) break;
            continue;
        }
        if (sc->st.mode == SYN_ST_BLOCK_CMT) {
            if (!is_hs) {
                i = syn_sse2_find_quoted(d, i, lim, ']', 0);
                if (i >= lim) break;
                if (d[i] == '\n' || d[i] == '\r') {
                    if (syn_step_eol(d, buf_len, &i, sc)) break;
                } else if (d[i] == ']' && i + 1 < buf_len && d[i + 1] == ']') {
                    sc->st.mode = SYN_ST_NONE;
                    sc->st.depth = 0u;
                    i += 2;
                } else {
                    i++;
                }
            } else {
#if defined(__SSE2__)
                while (i + SYN_SSE2_WIDTH <= lim) {
                    __m128i v = _mm_loadu_si128((const __m128i *)(d + i));
                    __m128i m = _mm_or_si128(_mm_cmpeq_epi8(v, v_da),
                                _mm_or_si128(_mm_cmpeq_epi8(v, v_lb),
                                _mm_or_si128(_mm_cmpeq_epi8(v, v_lf), _mm_cmpeq_epi8(v, v_cr))));
                    u32 mask = (u32)_mm_movemask_epi8(m);
                    if (mask != 0u) {
                        i += syn_ctz16(mask);
                        break;
                    }
                    i += SYN_SSE2_WIDTH;
                }
#endif
                if (i >= lim) break;
                u8 c = d[i];
                if (c == '\n' || c == '\r') {
                    if (syn_step_eol(d, buf_len, &i, sc)) break;
                } else if (c == '-' && i + 1 < buf_len && d[i + 1] == '}') {
                    i += 2;
                    if (sc->st.depth > 1u) {
                        sc->st.depth--;
                    } else {
                        sc->st.mode = SYN_ST_NONE;
                        sc->st.depth = 0u;
                    }
                } else if (c == '{' && i + 1 < buf_len && d[i + 1] == '-') {
                    i += 2;
                    if (sc->st.depth < SYN_ST_MAX_DEPTH) sc->st.depth++;
                } else {
                    i++;
                }
            }
            continue;
        }
#if defined(__SSE2__)
        while (i + SYN_SSE2_WIDTH <= lim) {
            __m128i v = _mm_loadu_si128((const __m128i *)(d + i));
            __m128i m = _mm_or_si128(_mm_cmpeq_epi8(v, v_da),
                        _mm_or_si128(_mm_cmpeq_epi8(v, v_dq),
                        _mm_or_si128(_mm_cmpeq_epi8(v, v_sq),
                        _mm_or_si128(_mm_cmpeq_epi8(v, v_lf), _mm_cmpeq_epi8(v, v_cr)))));
            if (is_hs) m = _mm_or_si128(m, _mm_cmpeq_epi8(v, v_lb));
            u32 mask = (u32)_mm_movemask_epi8(m);
            if (mask != 0u) {
                i += syn_ctz16(mask);
                break;
            }
            i += SYN_SSE2_WIDTH;
        }
#endif
        if (i >= lim) break;
        u8 c = d[i];
        if (c == '\n' || c == '\r') {
            if (syn_step_eol(d, buf_len, &i, sc)) break;
        } else if (is_hs && c == '{' && i + 1 < buf_len && d[i + 1] == '-') {
            sc->st.mode = SYN_ST_BLOCK_CMT;
            sc->st.depth = 1u;
            i += 2;
        } else if (!is_hs && c == '-' && i + SYN_ST_LUA_OPEN_LEN <= buf_len &&
                   d[i + 1] == '-' && d[i + 2] == '[' && d[i + SYN_ST_TRIPLE_LEN] == '[') {
            sc->st.mode = SYN_ST_BLOCK_CMT;
            sc->st.depth = 1u;
            i += SYN_ST_LUA_OPEN_LEN;
        } else if (c == '-' && i + 1 < buf_len && d[i + 1] == '-') {
            sc->sub = SYN_SUB_LINE_CMT;
            i += 2;
        } else if (c == '"' || c == '\'') {
            sc->sub = (c == '"') ? SYN_SUB_DQ : SYN_SUB_SQ;
            sc->esc = 0u;
            i++;
        } else {
            i++;
        }
    }
    return i;
}

static b32 syn_scan_doc_range(const NoteDoc *doc, SynLang lang, i64 *io_off,
                              SynScanCursor *sc, i64 budget_bytes) {
    ArenaTemp scratch = scratch_begin(0, 0);
    u8 *buf = arena_push_raw(scratch.arena, u8, SYN_SCAN_CHUNK + SYN_SCAN_LOOKAHEAD);
    i64 scanned = 0;
    b32 hit_budget = 0;
    u32 cflags = syn_c_family_flags(lang);

    while (*io_off < doc->total_bytes && sc->cur_line < sc->target_line) {
        if (budget_bytes > 0 && scanned >= budget_bytes) {
            hit_budget = 1;
            break;
        }
        i64 want = (i64)(SYN_SCAN_CHUNK + SYN_SCAN_LOOKAHEAD);
        i64 got = doc_read_bytes(doc, *io_off, buf, want);
        if (got <= 0) break;
        b32 at_eof = (*io_off + got >= doc->total_bytes);
        i32 lim = at_eof ? (i32)got : (i32)i64_max(1, got - SYN_SCAN_LOOKAHEAD);
        sc->chunk_base = *io_off;

        i32 adv = 0;
        if (lang == SYN_LANG_PYTHON || lang == SYN_LANG_TOML) {
            adv = syn_scan_buf_triple_simd(buf, lim, (i32)got, lang == SYN_LANG_TOML, sc);
        } else if (lang == SYN_LANG_HTML) {
            adv = syn_scan_buf_html_simd(buf, lim, (i32)got, sc);
        } else if (lang == SYN_LANG_LUA || lang == SYN_LANG_HASKELL) {
            adv = syn_scan_buf_lua_hs_simd(buf, lim, (i32)got, lang == SYN_LANG_HASKELL, sc);
        } else {
            adv = syn_scan_buf_c_simd(buf, lim, (i32)got, cflags, sc);
        }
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
    c->synced_lines = 0;
    c->synced_off = 0;
    c->synced_state = (NoteSynState){ SYN_ST_NONE, 0u };
    c->synced_sub = SYN_SUB_NONE;
    c->synced_esc = 0u;
    c->last_q_line = IDX_NONE;
    c->last_q_off = 0;
    c->last_q_state = (NoteSynState){ SYN_ST_NONE, 0u };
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
    i32 lo = 0;
    i32 hi = c->cp_count;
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
    if (!tab || !syn_lang_has_multiline(tab->lang)) return none;
    if (target_line <= 0) {
        if (tab->syn_cache) {
            syn_cache_sync_invalidation((NoteSynCache *)tab->syn_cache, &tab->doc, tab->lang);
        }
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
            .st = c->synced_state,
            .sub = c->synced_sub,
            .esc = c->synced_esc,
            .cur_line = c->synced_lines,
            .target_line = target_line,
            .chunk_base = c->synced_off,
            .record_cache = c,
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

    i32 cp_idx = (i32)(target_line / SYN_CP_STRIDE);
    if (cp_idx >= c->cp_count) cp_idx = c->cp_count - 1;
    if (cp_idx < 0) return none;

    i64 start_line = (i64)cp_idx * SYN_CP_STRIDE;
    i64 start_off = c->cps[cp_idx].byte_off;
    NoteSynState start_st = c->cps[cp_idx].state;
    if (c->last_q_line >= start_line && c->last_q_line < target_line) {
        start_line = c->last_q_line;
        start_off = c->last_q_off;
        start_st = c->last_q_state;
    }
    if (start_line == target_line) {
        c->last_q_line = target_line;
        c->last_q_off = start_off;
        c->last_q_state = start_st;
        return start_st;
    }

    SynScanCursor sc = {
        .st = start_st,
        .sub = SYN_SUB_NONE,
        .esc = 0u,
        .cur_line = start_line,
        .target_line = target_line,
        .chunk_base = start_off,
        .record_cache = 0,
    };
    i64 off = start_off;
    (void)syn_scan_doc_range(&tab->doc, tab->lang, &off, &sc, 0);
    c->last_q_line = sc.cur_line;
    c->last_q_off = off;
    c->last_q_state = sc.st;
    return sc.st;
}

#endif /* NOTE_SYN_TOKENIZE_HELPERS */
