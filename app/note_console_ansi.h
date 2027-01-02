#pragma once

/*
 * app/note_console_ansi.h — Output Console ANSI CSI/SGR/OSC Parser,
 * Theme-Adaptive 16/256/24-bit Palette, Undo-Safe Span Snapshots & Run Recording (Pure C11).
 *
 * Included by app/note_tasks.h and app/note_console.h.
 * Zero libc/POSIX, Win64 -Wstack-usage=4096 safe.
 */

#include "app/note_ui.h"
#include "app/note_handles.h"
#include "app/note_v3_ext.h"

enum {
    NCON_MAX_SPANS       = 65536,
    NCON_SNAP_CAP        = 16,
    NCON_CMD_CAP         = 256,
    NCON_HDR_MIN_H       = 24,
    NCON_PAD_X_MIN       = 6,
    NCON_PAD_Y_MIN       = 4,
    NCON_GAP_S           = 4,
    NCON_GAP_XS          = 2,
    NCON_BTN_PAD_MIN     = 6,
    NCON_SB_MIN_W        = 8,
    NCON_PILL_PAD_X      = 6,
    NCON_PILL_MIN_H      = 16,
    NCON_PILL_BG_A       = 44,
    NCON_ACCENT_H        = 2,
    NCON_WHEEL_ROWS      = 3,
    NCON_PAGE_MIN_ROWS   = 4,
    NCON_MAX_VIS_ROWS    = 160,
    NCON_TAB_W           = 4,
    NCON_MAX_SGR_PARAMS  = 16,
    NCON_LIGHT_BG_SUM    = 384,
    NCON_ANSI_ESC        = 0x1Bu,
    NCON_ANSI_BEL        = 0x07u,
    NCON_CSI_PARAM_LO    = 0x20u,
    NCON_CSI_PARAM_HI    = 0x3Fu,
    NCON_CSI_FINAL_LO    = 0x40u,
    NCON_CSI_FINAL_HI    = 0x7Eu,
    NCON_SGR_RESET       = 0,
    NCON_SGR_BOLD        = 1,
    NCON_SGR_DIM         = 2,
    NCON_SGR_UL          = 4,
    NCON_SGR_NO_BOLD     = 22,
    NCON_SGR_NO_UL       = 24,
    NCON_SGR_FG_LO       = 30,
    NCON_SGR_FG_HI       = 37,
    NCON_SGR_FG_EXT      = 38,
    NCON_SGR_FG_DEF      = 39,
    NCON_SGR_BG_LO       = 40,
    NCON_SGR_BG_HI       = 47,
    NCON_SGR_BG_EXT      = 48,
    NCON_SGR_BG_DEF      = 49,
    NCON_SGR_BFG_LO      = 90,
    NCON_SGR_BFG_HI      = 97,
    NCON_SGR_BBG_LO      = 100,
    NCON_SGR_BBG_HI      = 107,
    NCON_SGR_EXT_256     = 5,
    NCON_SGR_EXT_RGB     = 2,
    NCON_RGB_G_OFF       = 3,
    NCON_RGB_B_OFF       = 4,
    NCON_RGB_SKIP        = 4,
    NCON_CUBE_BASE       = 16,
    NCON_CUBE_END        = 232,
    NCON_CUBE_STEP       = 6,
    NCON_GRAY_BASE       = 8,
    NCON_GRAY_STEP       = 10,
    NCON_RGB_MASK        = 0xFFu,
    NCON_RGB_R_SH        = 16,
    NCON_RGB_G_SH        = 8,
    NCON_CM_NONE         = 0,
    NCON_CM_IDX16        = 1,
    NCON_CM_RGB          = 2,
    NCON_AF_BOLD         = 1u << 0,
    NCON_AF_DIM          = 1u << 1,
    NCON_AF_UL           = 1u << 2,
    NCON_AF_FG_IDX       = 1u << 3,
    NCON_AF_FG_RGB       = 1u << 4,
    NCON_AF_BG_IDX       = 1u << 5,
    NCON_AF_BG_RGB       = 1u << 6,
    NCON_DIM_NUM         = 55,
    NCON_DIM_DEN         = 100,
    NCON_BG_ALPHA        = 92,
    NCON_DBLCLK_DIST     = 6,
    NCON_CLICK_WORD      = 2,
    NCON_CLICK_LINE      = 3,
    NCON_CMD_MIN_W       = 64,
    NCON_HSCROLL_STEP    = 48,
    NCON_MIN_WRAP_W      = 40,
    NCON_ANSI_IDX_COUNT  = 16,
    NCON_ANSI_BRIGHT_OFF = 8,
    NCON_HDR_BTN_H_MIN   = 18,
    NCON_SNAP_INIT_CAP   = 256,
    NCON_STYLE_INIT_CAP  = 32,
    NCON_MAX_STYLES      = 65535,
};

static const f32 NCON_HDR_H_DP      = 26.0f;
static const f32 NCON_PAD_X_DP      = 8.0f;
static const f32 NCON_PAD_Y_DP      = 4.0f;
static const f32 NCON_BTN_PAD_DP    = 8.0f;
static const f32 NCON_HDR_BTN_H_DP  = 20.0f;
static const f64 NCON_DBLCLK_SEC    = 0.45;
static const u32 NCON_SPAN_LEN_MAX  = 0xFFFFFFFFu;

typedef struct {
    u32 fg;
    u32 bg;
    u8  flags;
    u8  pad0;
    u8  pad1;
    u8  pad2;
} NoteAnsiStyle;
BASE_STATIC_ASSERT(sizeof(NoteAnsiStyle) == 12, "NoteAnsiStyle 12B");

typedef struct {
    i64        lo;
    u32        len;
    AnsiStyleH style_h;
    u16        pad;
} NoteAnsiSpan;
BASE_STATIC_ASSERT(sizeof(NoteAnsiSpan) <= 16, "NoteAnsiSpan compact");

typedef struct {
    b32           valid;
    i32           undo_depth;
    i64           total_bytes;
    u64           seq;
    NoteAnsiSpan *spans;
    i32           count;
} NoteConsoleSnap;

typedef struct {
    u8  fg_mode;
    u8  bg_mode;
    u8  attrs;
    u32 fg_val;
    u32 bg_val;
} NoteAnsiCursor;

typedef struct {
    i64 line_idx;
    i64 line_doc_start;
    i32 seg_start;
    i32 seg_end;
    i32 y;
    b32 is_last_subrow;
} NoteConVisRow;

#include "app/note_console_chan.h"

/* ---- ANSI Span Storage, Snapshots & Edit Synchronization ---- */

static const NoteAnsiStyle *ncon_ansi_style_get(const NoteConsoleChan *ch, AnsiStyleH h) {
    static const NoteAnsiStyle kPlain = { 0u, 0u, 0u, 0u, 0u, 0u };
    u16 idx = ansi_style_h_raw(h);
    if (!ch || !ch->styles || idx == 0u || (i32)idx > ch->style_count) return &kPlain;
    return &ch->styles[idx];
}

static AnsiStyleH ncon_ansi_intern_style(NoteConsoleChan *ch, u32 fg, u32 bg, u8 flags) {
    if (!ch || (fg == 0u && bg == 0u && flags == 0u)) return ansi_style_h_nil();
    for (i32 i = 1; i <= ch->style_count; ++i) {
        if (ch->styles[i].fg == fg && ch->styles[i].bg == bg && ch->styles[i].flags == flags) {
            return ansi_style_h_make((u16)i);
        }
    }
    if (ch->style_count >= NCON_MAX_STYLES) return ansi_style_h_nil();
    if (ch->style_count + 1 >= ch->style_cap) {
        i32 ncap = (ch->style_cap > 0) ? (ch->style_cap * 2) : NCON_STYLE_INIT_CAP;
        if (ncap > NCON_MAX_STYLES + 1) ncap = NCON_MAX_STYLES + 1;
        NoteAnsiStyle *nb = (NoteAnsiStyle *)os_mem_calloc((usize)ncap, sizeof(NoteAnsiStyle));
        if (!nb) return ansi_style_h_nil();
        if (ch->styles && ch->style_count > 0) {
            mem_copy(nb, ch->styles, (usize)(ch->style_count + 1) * sizeof(NoteAnsiStyle));
        }
        os_mem_free(ch->styles);
        ch->styles = nb;
        ch->style_cap = ncap;
    }
    i32 idx = ++ch->style_count;
    ch->styles[idx].fg = fg;
    ch->styles[idx].bg = bg;
    ch->styles[idx].flags = flags;
    return ansi_style_h_make((u16)idx);
}

static void ncon_push_span(NoteConsoleChan *ch, i64 lo, i64 hi, const NoteAnsiCursor *ac) {
    if (!ch || !ac || hi <= lo || ch->span_count >= NCON_MAX_SPANS) return;
    u8 flags = ac->attrs;
    if (ac->fg_mode == NCON_CM_IDX16) flags |= (u8)NCON_AF_FG_IDX;
    else if (ac->fg_mode == NCON_CM_RGB) flags |= (u8)NCON_AF_FG_RGB;
    if (ac->bg_mode == NCON_CM_IDX16) flags |= (u8)NCON_AF_BG_IDX;
    else if (ac->bg_mode == NCON_CM_RGB) flags |= (u8)NCON_AF_BG_RGB;
    if (flags == 0u) return;

    AnsiStyleH sh = ncon_ansi_intern_style(ch, ac->fg_val, ac->bg_val, flags);
    if (ansi_style_h_is_nil(sh)) return;

    if (ch->span_count > 0) {
        NoteAnsiSpan *prev = &ch->spans[ch->span_count - 1];
        i64 prev_hi = prev->lo + (i64)prev->len;
        if (prev_hi == lo && ansi_style_h_eq(prev->style_h, sh) && (hi - prev->lo) <= (i64)NCON_SPAN_LEN_MAX) {
            prev->len = (u32)(hi - prev->lo);
            return;
        }
    }
    while (lo < hi && ch->span_count < NCON_MAX_SPANS) {
        if (ch->span_count >= ch->span_cap) {
            i32 ncap = (ch->span_cap > 0) ? (ch->span_cap * 2) : NCON_SNAP_INIT_CAP;
            if (ncap > NCON_MAX_SPANS) ncap = NCON_MAX_SPANS;
            NoteAnsiSpan *nb = (NoteAnsiSpan *)os_mem_alloc((usize)ncap * sizeof(NoteAnsiSpan));
            if (!nb) return;
            if (ch->spans && ch->span_count > 0) {
                mem_copy(nb, ch->spans, (usize)ch->span_count * sizeof(NoteAnsiSpan));
            }
            os_mem_free(ch->spans);
            ch->spans = nb;
            ch->span_cap = ncap;
        }
        u32 clen = (u32)i64_min(hi - lo, (i64)NCON_SPAN_LEN_MAX);
        NoteAnsiSpan *sp = &ch->spans[ch->span_count++];
        sp->lo = lo;
        sp->len = clen;
        sp->style_h = sh;
        sp->pad = 0u;
        lo += (i64)clen;
    }
}

static void ncon_save_snap(NoteConsoleChan *ch) {
    if (!ch) return;
    i32 depth = note_doc_undo_depth(&ch->doc);
    i32 slot = IDX_NONE;
    for (i32 i = 0; i < NCON_SNAP_CAP; ++i) {
        if (ch->snaps[i].valid && ch->snaps[i].undo_depth == depth) {
            slot = i;
            break;
        }
    }
    if (slot < 0) {
        for (i32 i = 0; i < NCON_SNAP_CAP; ++i) {
            if (!ch->snaps[i].valid) {
                slot = i;
                break;
            }
        }
    }
    if (slot < 0) {
        slot = ch->snap_next % NCON_SNAP_CAP;
        ch->snap_next++;
    }
    NoteConsoleSnap *sn = &ch->snaps[slot];
    os_mem_free(sn->spans);
    sn->spans = 0;
    sn->count = 0;
    sn->valid = 1;
    sn->undo_depth = depth;
    sn->total_bytes = ch->doc.total_bytes;
    sn->seq = ++ch->snap_seq;
    if (ch->span_count > 0 && ch->spans) {
        sn->spans = (NoteAnsiSpan *)os_mem_alloc((usize)ch->span_count * sizeof(NoteAnsiSpan));
        if (sn->spans) {
            mem_copy(sn->spans, ch->spans, (usize)ch->span_count * sizeof(NoteAnsiSpan));
            sn->count = ch->span_count;
        }
    }
}

static b32 ncon_restore_snap(NoteConsoleChan *ch) {
    if (!ch) return 0;
    i32 depth = note_doc_undo_depth(&ch->doc);
    for (i32 i = 0; i < NCON_SNAP_CAP; ++i) {
        const NoteConsoleSnap *sn = &ch->snaps[i];
        if (!sn->valid || sn->undo_depth != depth || sn->total_bytes != ch->doc.total_bytes) continue;
        if (sn->count <= 0) {
            ch->span_count = 0;
            return 1;
        }
        if (sn->count > ch->span_cap) {
            NoteAnsiSpan *nb = (NoteAnsiSpan *)os_mem_alloc((usize)sn->count * sizeof(NoteAnsiSpan));
            if (!nb) return 0;
            os_mem_free(ch->spans);
            ch->spans = nb;
            ch->span_cap = sn->count;
        }
        if (sn->spans) mem_copy(ch->spans, sn->spans, (usize)sn->count * sizeof(NoteAnsiSpan));
        ch->span_count = sn->count;
        return 1;
    }
    return 0;
}

static void ncon_adjust_spans(NoteConsoleChan *ch, i64 edit_pos, i64 delta) {
    if (!ch || !ch->spans || ch->span_count <= 0 || delta == 0) return;
    i32 out = 0;
    i64 del_hi = (delta < 0) ? (edit_pos - delta) : edit_pos;
    for (i32 i = 0; i < ch->span_count; ++i) {
        NoteAnsiSpan sp = ch->spans[i];
        i64 sp_lo = sp.lo;
        i64 sp_hi = sp.lo + (i64)sp.len;
        if (delta > 0) {
            if (sp_lo >= edit_pos) sp_lo += delta;
            if (sp_hi > edit_pos) sp_hi += delta;
        } else {
            if (sp_hi <= edit_pos) {
                /* untouched before deletion */
            } else if (sp_lo >= del_hi) {
                sp_lo += delta;
                sp_hi += delta;
            } else {
                if (sp_lo > edit_pos) sp_lo = edit_pos;
                if (sp_hi > del_hi) sp_hi += delta;
                else sp_hi = edit_pos;
            }
        }
        if (sp_hi > sp_lo) {
            sp.lo = sp_lo;
            sp.len = (u32)i64_min(sp_hi - sp_lo, (i64)NCON_SPAN_LEN_MAX);
            ch->spans[out++] = sp;
        }
    }
    ch->span_count = out;
}

/* ---- ANSI CSI / SGR / OSC Parser & Palette ---- */

static u32 ncon_ansi_256_to_rgb(i32 idx) {
    static const u8 kCube[NCON_CUBE_STEP] = { 0u, 95u, 135u, 175u, 215u, 255u };
    if (idx < NCON_CUBE_BASE) return (u32)i32_clamp(0, idx, NCON_ANSI_IDX_COUNT - 1);
    if (idx < NCON_CUBE_END) {
        i32 v = idx - NCON_CUBE_BASE;
        i32 r = v / (NCON_CUBE_STEP * NCON_CUBE_STEP);
        i32 g = (v / NCON_CUBE_STEP) % NCON_CUBE_STEP;
        i32 b = v % NCON_CUBE_STEP;
        return ((u32)kCube[r] << NCON_RGB_R_SH) | ((u32)kCube[g] << NCON_RGB_G_SH) | (u32)kCube[b];
    }
    u32 gy = (u32)i32_clamp(0, NCON_GRAY_BASE + (idx - NCON_CUBE_END) * NCON_GRAY_STEP, (i32)NCON_RGB_MASK);
    return (gy << NCON_RGB_R_SH) | (gy << NCON_RGB_G_SH) | gy;
}

static void ncon_apply_sgr(NoteAnsiCursor *ac, const i32 *params, i32 pcount) {
    if (!ac) return;
    if (pcount <= 0) {
        mem_zero(ac, sizeof(*ac));
        return;
    }
    for (i32 i = 0; i < pcount; ++i) {
        i32 p = params[i];
        if (p == NCON_SGR_RESET) {
            mem_zero(ac, sizeof(*ac));
        } else if (p == NCON_SGR_BOLD) {
            ac->attrs |= (u8)NCON_AF_BOLD;
        } else if (p == NCON_SGR_DIM) {
            ac->attrs |= (u8)NCON_AF_DIM;
        } else if (p == NCON_SGR_UL) {
            ac->attrs |= (u8)NCON_AF_UL;
        } else if (p == NCON_SGR_NO_BOLD) {
            ac->attrs &= (u8)~(NCON_AF_BOLD | NCON_AF_DIM);
        } else if (p == NCON_SGR_NO_UL) {
            ac->attrs &= (u8)~NCON_AF_UL;
        } else if (p >= NCON_SGR_FG_LO && p <= NCON_SGR_FG_HI) {
            ac->fg_mode = NCON_CM_IDX16;
            ac->fg_val = (u32)(p - NCON_SGR_FG_LO);
        } else if (p == NCON_SGR_FG_DEF) {
            ac->fg_mode = NCON_CM_NONE;
            ac->fg_val = 0u;
        } else if (p >= NCON_SGR_BFG_LO && p <= NCON_SGR_BFG_HI) {
            ac->fg_mode = NCON_CM_IDX16;
            ac->fg_val = (u32)(NCON_ANSI_BRIGHT_OFF + (p - NCON_SGR_BFG_LO));
        } else if (p >= NCON_SGR_BG_LO && p <= NCON_SGR_BG_HI) {
            ac->bg_mode = NCON_CM_IDX16;
            ac->bg_val = (u32)(p - NCON_SGR_BG_LO);
        } else if (p == NCON_SGR_BG_DEF) {
            ac->bg_mode = NCON_CM_NONE;
            ac->bg_val = 0u;
        } else if (p >= NCON_SGR_BBG_LO && p <= NCON_SGR_BBG_HI) {
            ac->bg_mode = NCON_CM_IDX16;
            ac->bg_val = (u32)(NCON_ANSI_BRIGHT_OFF + (p - NCON_SGR_BBG_LO));
        } else if ((p == NCON_SGR_FG_EXT || p == NCON_SGR_BG_EXT) && i + 1 < pcount) {
            b32 is_fg = (p == NCON_SGR_FG_EXT) ? 1 : 0;
            i32 mode = params[i + 1];
            if (mode == NCON_SGR_EXT_256 && i + 2 < pcount) {
                i32 idx = i32_clamp(0, params[i + 2], (i32)NCON_RGB_MASK);
                if (is_fg) {
                    ac->fg_mode = (idx < NCON_CUBE_BASE) ? NCON_CM_IDX16 : NCON_CM_RGB;
                    ac->fg_val = ncon_ansi_256_to_rgb(idx);
                } else {
                    ac->bg_mode = (idx < NCON_CUBE_BASE) ? NCON_CM_IDX16 : NCON_CM_RGB;
                    ac->bg_val = ncon_ansi_256_to_rgb(idx);
                }
                i += 2;
            } else if (mode == NCON_SGR_EXT_RGB && i + NCON_RGB_B_OFF < pcount) {
                u32 r = (u32)i32_clamp(0, params[i + 2], (i32)NCON_RGB_MASK);
                u32 g = (u32)i32_clamp(0, params[i + NCON_RGB_G_OFF], (i32)NCON_RGB_MASK);
                u32 b = (u32)i32_clamp(0, params[i + NCON_RGB_B_OFF], (i32)NCON_RGB_MASK);
                u32 rgb = (r << NCON_RGB_R_SH) | (g << NCON_RGB_G_SH) | b;
                if (is_fg) {
                    ac->fg_mode = NCON_CM_RGB;
                    ac->fg_val = rgb;
                } else {
                    ac->bg_mode = NCON_CM_RGB;
                    ac->bg_val = rgb;
                }
                i += NCON_RGB_SKIP;
            }
        }
    }
}

static Str ncon_parse_ansi_stream(Arena *a, Str raw, i64 base_doc_off, NoteConsoleChan *opt_ch) {
    if (!a || raw.len <= 0) return STR_EMPTY;
    u8 *dst = arena_push_raw(a, u8, raw.len + 1);
    isize out_n = 0;
    NoteAnsiCursor ac;
    mem_zero(&ac, sizeof(ac));
    i64 run_start = base_doc_off;

    for (isize i = 0; i < raw.len;) {
        u8 ch = raw.data[i];
        if (ch == (u8)NCON_ANSI_ESC && i + 1 < raw.len) {
            u8 nx = raw.data[i + 1];
            if (nx == '[') {
                isize p = i + 2;
                while (p < raw.len && raw.data[p] >= (u8)NCON_CSI_PARAM_LO &&
                       raw.data[p] <= (u8)NCON_CSI_PARAM_HI) p++;
                if (p < raw.len && raw.data[p] >= (u8)NCON_CSI_FINAL_LO &&
                    raw.data[p] <= (u8)NCON_CSI_FINAL_HI) {
                    if (raw.data[p] == 'm' && opt_ch) {
                        i64 cur_off = base_doc_off + (i64)out_n;
                        ncon_push_span(opt_ch, run_start, cur_off, &ac);
                        i32 params[NCON_MAX_SGR_PARAMS];
                        i32 pc = 0;
                        isize s = i + 2;
                        if (s == p) {
                            params[pc++] = 0;
                        } else {
                            while (s <= p && pc < NCON_MAX_SGR_PARAMS) {
                                i32 val = 0;
                                while (s < p && ascii_is_digit(raw.data[s])) {
                                    val = val * NE_DEC_BASE + (i32)(raw.data[s] - '0');
                                    s++;
                                }
                                params[pc++] = val;
                                if (s < p && raw.data[s] == ';') s++;
                                else break;
                            }
                        }
                        ncon_apply_sgr(&ac, params, pc);
                        run_start = cur_off;
                    }
                    i = p + 1;
                    continue;
                }
            } else if (nx == ']') {
                isize p = i + 2;
                while (p < raw.len) {
                    if (raw.data[p] == (u8)NCON_ANSI_BEL) {
                        p++;
                        break;
                    }
                    if (raw.data[p] == (u8)NCON_ANSI_ESC && p + 1 < raw.len && raw.data[p + 1] == '\\') {
                        p += 2;
                        break;
                    }
                    p++;
                }
                i = p;
                continue;
            } else {
                i += 2;
                continue;
            }
        }
        if (ch == '\r') {
            if (i + 1 < raw.len && raw.data[i + 1] == '\n') {
                i++;
                continue;
            }
            dst[out_n++] = '\n';
            i++;
            continue;
        }
        dst[out_n++] = ch;
        i++;
    }
    if (opt_ch) ncon_push_span(opt_ch, run_start, base_doc_off + (i64)out_n, &ac);
    dst[out_n] = 0;
    return str_make(dst, out_n);
}

/* ---- Task Run Recording & Undoable Clear (Per-Channel) ---- */

b32 note_console_clear(NoteApp *app, f64 now_sec) {
    NoteConsoleMgr *mgr = ncon_mgr_get(app);
    NoteConsoleChan *ch = mgr ? ncon_chan_at(mgr, mgr->active_chan) : 0;
    if (!ch || ch->doc.total_bytes <= 0) return 0;
    ncon_save_snap(ch);
    b32 ok = doc_replace_range(&ch->doc, 0, ch->doc.total_bytes, STR_EMPTY, 0, 0, 0, now_sec);
    if (ok) {
        ch->span_count = 0;
        ncon_save_snap(ch);
        ch->scroll.cur_y = 0.0f;
        ch->scroll.target_y = 0.0f;
        ch->scroll_x = 0;
        ncon_reset_find_matches(mgr);
        app->fast_paint.valid = 0;
        app->immediate_redraw = 1;
    }
    return ok;
}

static void note_console_record_run_for_tab(NoteApp *app, u64 tab_uid, Str tab_label,
                                            Str cmd, Str cwd, Str raw_out,
                                            i32 exit_code, b32 timed_out, i32 elapsed_ms,
                                            i32 diag_count, b32 auto_open, f64 now_sec) {
    if (!app) return;
    NoteConsoleMgr *mgr = ncon_mgr_ensure(app);
    if (!mgr) return;
    ConsoleChanH ch_h = console_chan_h_nil();
    NoteConsoleChan *ch = ncon_ensure_chan_for_tab(app, tab_uid, tab_label, &ch_h);
    if (!ch || console_chan_h_is_nil(ch_h)) return;

    if (!mgr->pinned || console_chan_h_is_nil(mgr->active_chan) ||
        console_chan_h_eq(mgr->active_chan, ch_h)) {
        ncon_select_chan(mgr, ch_h);
    }

    ch->has_run = 1;
    ch->last_exit_code = exit_code;
    ch->last_timed_out = timed_out ? 1 : 0;
    ch->last_elapsed_ms = elapsed_ms;
    ch->last_diag_count = diag_count;
    cstr_copy(ch->last_cmd, NCON_CMD_CAP, cmd);
    cstr_copy(ch->last_cwd, PATH_CAP, cwd);

    ArenaTemp sc = scratch_begin(0, 0);
    b32 do_append = (mgr->append_mode && ch->doc.total_bytes > 0) ? 1 : 0;
    char *hdr_b = arena_push_raw(sc.arena, char, NCON_HDR_CAP);
    char ex_s[NCON_NUM_CAP];
    if (timed_out) cstr_copy_cstr(ex_s, NCON_NUM_CAP, "timeout");
    else cstr_fmt(ex_s, NCON_NUM_CAP, "%d", exit_code);
    isize hlen = 0;
    if (do_append) {
        hlen = cstr_fmt(hdr_b, NCON_HDR_CAP,
                        "\n\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80 $ %.*s [exit: %s, %d ms] \xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\n",
                        (i32)cmd.len, cmd.cdata ? cmd.cdata : "", ex_s, elapsed_ms);
    } else {
        hlen = cstr_fmt(hdr_b, NCON_HDR_CAP,
                        "$ %.*s\n[cwd: %.*s]  [exit: %s]  [elapsed: %d ms]\n",
                        (i32)cmd.len, cmd.cdata ? cmd.cdata : "",
                        (i32)(cwd.len > 0 ? cwd.len : 1), cwd.len > 0 ? cwd.cdata : ".",
                        ex_s, elapsed_ms);
    }

    ncon_save_snap(ch);
    i64 base_off = do_append ? ch->doc.total_bytes : 0;
    if (!do_append) ch->span_count = 0;

    /* Style the command header line subtly as dim ANSI */
    NoteAnsiCursor dim_ac;
    mem_zero(&dim_ac, sizeof(dim_ac));
    dim_ac.attrs = (u8)NCON_AF_DIM;
    ncon_push_span(ch, base_off, base_off + (i64)hlen, &dim_ac);

    Str body_in = (raw_out.len > 0) ? raw_out : STR("(no output)\n");
    Str clean_body = ncon_parse_ansi_stream(sc.arena, body_in, base_off + (i64)hlen, ch);
    isize comb_len = hlen + clean_body.len;
    u8 *comb = arena_push_raw(sc.arena, u8, comb_len + 1);
    mem_copy(comb, hdr_b, (usize)hlen);
    if (clean_body.len > 0) mem_copy(comb + hlen, clean_body.data, (usize)clean_body.len);
    comb[comb_len] = 0;
    Str repl = str_make(comb, comb_len);

    i64 end_pos = base_off + (i64)comb_len;
    if (do_append) {
        (void)doc_replace_range(&ch->doc, ch->doc.total_bytes, ch->doc.total_bytes,
                                repl, end_pos, end_pos, 0, now_sec);
    } else {
        (void)doc_replace_range(&ch->doc, 0, ch->doc.total_bytes,
                                repl, end_pos, end_pos, 0, now_sec);
    }
    ncon_save_snap(ch);
    if (!console_chan_h_eq(mgr->active_chan, ch_h)) {
        ncon_trim_snaps(ch, NCON_INACTIVE_SNAP_CAP);
    }

    if (auto_open) {
        ch->is_open = 1;
        if (!mgr->pinned || console_chan_h_eq(ch_h, mgr->active_chan)) {
            mgr->open = 1;
            mgr->open_tab_uid = tab_uid;
            /* Never steal focus from the editor on auto-open */
            if (app->focus == FOCUS_SEARCH_PANEL) app->focus = FOCUS_EDITOR;
            app->show_search_panel = 0;
        }
    }
    const NoteTab *act = note_app_active_tab(app);
    if (act && act->tab_uid == tab_uid) mgr->last_tab_uid = tab_uid;
    ch->scroll_to_end = 1;
    ch->scroll_x = 0;
    mgr->find_hash = 0u;
    app->fast_paint.valid = 0;
    app->immediate_redraw = 1;
    scratch_end(sc);
}

void note_console_record_run(NoteApp *app, Str cmd, Str cwd, Str raw_out,
                             i32 exit_code, b32 timed_out, i32 elapsed_ms,
                             i32 diag_count, b32 auto_open, f64 now_sec) {
    const NoteTab *tab = app ? note_app_active_tab(app) : 0;
    u64 uid = tab ? tab->tab_uid : 0u;
    Str lbl = ncon_tab_display_label(tab);
    note_console_record_run_for_tab(app, uid, lbl, cmd, cwd, raw_out,
                                    exit_code, timed_out, elapsed_ms,
                                    diag_count, auto_open, now_sec);
}

Str note_console_strip_ansi(Arena *a, Str raw) {
    return ncon_parse_ansi_stream(a, raw, 0, 0);
}

Str note_console_get_text(const NoteApp *app, Arena *a) {
    return ncon_chan_read_text(ncon_active_chan(app), a);
}

i32 note_console_span_count(const NoteApp *app) {
    const NoteConsoleChan *ch = ncon_active_chan(app);
    return ch ? ch->span_count : 0;
}

static Color ncon_rgb_color(u32 rgb) {
    return rgba((u8)((rgb >> NCON_RGB_R_SH) & NCON_RGB_MASK),
                (u8)((rgb >> NCON_RGB_G_SH) & NCON_RGB_MASK),
                (u8)(rgb & NCON_RGB_MASK), RGBA_MAX);
}

static Color ncon_palette_color(const ThemePalette *th, u32 idx) {
    static const u32 kDark16[NCON_ANSI_IDX_COUNT] = {
        0x4B5563u, 0xF87171u, 0x4ADE80u, 0xFACC15u,
        0x60A5FAu, 0xC084FCu, 0x22D3EEu, 0xE5E7EBu,
        0x6B7280u, 0xFCA5A5u, 0x86EFACu, 0xFDE047u,
        0x93C5FDu, 0xD8B4FEu, 0x67E8F9u, 0xFFFFFFu,
    };
    static const u32 kLight16[NCON_ANSI_IDX_COUNT] = {
        0x1F2937u, 0xB91C1Cu, 0x15803Du, 0xA16207u,
        0x1D4ED8u, 0x7E22CEu, 0x0E7490u, 0x4B5563u,
        0x6B7280u, 0xDC2626u, 0x16A34Au, 0xCA8A04u,
        0x2563EBu, 0x9333EAu, 0x0891B2u, 0x111827u,
    };
    b32 is_light = (th && ((i32)th->bg.r + (i32)th->bg.g + (i32)th->bg.b) > NCON_LIGHT_BG_SUM) ? 1 : 0;
    u32 ci = idx & (u32)(NCON_ANSI_IDX_COUNT - 1);
    return ncon_rgb_color(is_light ? kLight16[ci] : kDark16[ci]);
}

static Color ncon_blend_dim(Color fg, Color bg) {
    i32 r = ((i32)fg.r * NCON_DIM_NUM + (i32)bg.r * (NCON_DIM_DEN - NCON_DIM_NUM)) / NCON_DIM_DEN;
    i32 g = ((i32)fg.g * NCON_DIM_NUM + (i32)bg.g * (NCON_DIM_DEN - NCON_DIM_NUM)) / NCON_DIM_DEN;
    i32 b = ((i32)fg.b * NCON_DIM_NUM + (i32)bg.b * (NCON_DIM_DEN - NCON_DIM_NUM)) / NCON_DIM_DEN;
    return rgba((u8)r, (u8)g, (u8)b, RGBA_MAX);
}
