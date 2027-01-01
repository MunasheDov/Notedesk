#pragma once

/*
 * app/note_preview.h — Pure C11 Civil Date & Metric Formatting, Bounded Recent-File
 * Metadata/Preview Cache, Recent Hover Preview Card & Top-Tab Miniature Window Preview.
 * Zero libc/POSIX, Win64 -Wstack-usage=4096 safe. Included by note_popovers.c & note_views.c.
 */

#include "app/note_ui.h"
#include "app/note_preview_wy.h"

enum {
    NPREV_SEC_PER_MIN       = 60,
    NPREV_SEC_PER_HOUR      = 3600,
    NPREV_SEC_PER_DAY       = 86400,
    NPREV_HINNANT_SHIFT     = 719468,
    NPREV_DAYS_PER_ERA      = 146097,
    NPREV_ERA_YEARS         = 400,
    NPREV_DAYS_4YR          = 1460,
    NPREV_DAYS_100YR        = 36524,
    NPREV_DAYS_400YR        = 146096,
    NPREV_DAYS_PER_YR       = 365,
    NPREV_LEAP_4            = 4,
    NPREV_LEAP_100          = 100,
    NPREV_DOY_MUL           = 5,
    NPREV_DOY_BIAS          = 2,
    NPREV_DOY_DIV           = 153,
    NPREV_MONTH_PIVOT       = 10,
    NPREV_MONTH_ADD_LO      = 3,
    NPREV_MONTH_SUB_HI      = 9,
    NPREV_MONTH_JAN_FEB     = 2,
    NPREV_MONTH_COUNT       = 12,
    NPREV_DEC_TENTHS        = 10,
    NPREV_DEC_HUNDRED       = 100,
    NPREV_KILO_DEC          = 1000,
    NPREV_MEGA_DEC          = 1000000,
    NPREV_KILO_BIN          = 1024,
    NPREV_MEGA_BIN          = 1024 * 1024,
    NPREV_GIGA_BIN          = 1024 * 1024 * 1024,
    NPREV_MMAP_SAMPLE_BYTES = 512 * 1024,
    NPREV_EST_SAMPLE_BYTES  = 64 * 1024,
    NPREV_RECENT_MAX_LINES  = 10,
    NPREV_TAB_MAX_LINES     = 9,
    NPREV_TAB_SPACES        = 2,
    NPREV_MAX_LINE_BYTES    = 60,
    NPREV_TAB_LINE_READ_CAP = 512,
    NPREV_TAB_CLEAN_CAP     = 768,
    NPREV_SYN_SPAN_CAP      = 512,
    NPREV_FMT_CAP           = 48,
    NPREV_LNUM_CAP          = 24,
    NPREV_TITLE_CLEAN_CAP   = 112,
    NPREV_SHADOW_LAYERS     = 3,
    NPREV_SHADOW_ALPHA      = 52,
    NPREV_CARD_MARGIN_MIN   = 6,
    NPREV_CARD_PAD_MIN      = 8,
    NPREV_ROW_GAP_MIN       = 3,
    NPREV_BOX_PAD_MIN       = 5,
    NPREV_CARD_MIN_W        = 180,
    NPREV_CARD_MIN_H        = 80,
    NPREV_SIDE_MIN_W        = 200,
    NPREV_REC_MIN_W         = 240,
    NPREV_TAB_MIN_W         = 260,
    NPREV_GUTTER_MIN_DIGS   = 3,
    NPREV_LINE_PAD_Y        = 2,
    NPREV_EMPTY_BOX_LINES   = 2,
    NPREV_TAB_GAPS          = 4,
};

static const f64 NPREV_RECENT_DWELL_SEC = 0.20;
static const f64 NPREV_WARM_SEC         = 0.45;
static const f64 NPREV_TAB_DWELL_SEC    = 0.45;
static const f64 NPREV_STAT_TTL_SEC     = 2.0;
static const f32 NPREV_GAP6_DP          = 6.0f;
static const f32 NPREV_CARD_PAD_DP      = 10.0f;
static const f32 NPREV_ROW_GAP_DP       = 4.0f;
static const f32 NPREV_REC_W_DP         = 340.0f;
static const f32 NPREV_TAB_W_DP         = 372.0f;
static const f32 NPREV_MONO_FONT_DP     = 11.0f;
static const f32 NPREV_MINI_FONT_DP     = 10.5f;

static const char *const kNotePrevMonths[NPREV_MONTH_COUNT] = {
    "Jan", "Feb", "Mar", "Apr", "May", "Jun",
    "Jul", "Aug", "Sep", "Oct", "Nov", "Dec",
};

typedef struct {
    i32 year, month, day, hour, min;
} NoteCivilTime;

typedef struct {
    i32 margin, gap, pad, row_gap, box_pad;
    i32 f13, f11, fmono, lh13, lh11, mono_lh;
} NotePrevMetrics;

/* ---- Pure C11 Civil Date & Compact Metric Formatters ---- */

static inline i64 note_prev_floor_div(i64 a, i64 b) {
    i64 q = a / b;
    i64 r = a % b;
    if (r != 0 && ((r < 0) != (b < 0))) q--;
    return q;
}

static inline NoteCivilTime note_prev_civil_from_unix(i64 unix_sec, i32 utc_off) {
    i64 local = unix_sec + (i64)utc_off;
    i64 days = note_prev_floor_div(local, (i64)NPREV_SEC_PER_DAY);
    i64 sod = local - days * (i64)NPREV_SEC_PER_DAY;
    i64 z = days + (i64)NPREV_HINNANT_SHIFT;
    i64 era = (z >= 0 ? z : z - ((i64)NPREV_DAYS_PER_ERA - 1)) / (i64)NPREV_DAYS_PER_ERA;
    u64 doe = (u64)(z - era * (i64)NPREV_DAYS_PER_ERA);
    u64 yoe = (doe - doe / (u64)NPREV_DAYS_4YR + doe / (u64)NPREV_DAYS_100YR -
               doe / (u64)NPREV_DAYS_400YR) / (u64)NPREV_DAYS_PER_YR;
    i64 y = (i64)yoe + era * (i64)NPREV_ERA_YEARS;
    u64 doy = doe - ((u64)NPREV_DAYS_PER_YR * yoe +
                     yoe / (u64)NPREV_LEAP_4 - yoe / (u64)NPREV_LEAP_100);
    u64 mp = ((u64)NPREV_DOY_MUL * doy + (u64)NPREV_DOY_BIAS) / (u64)NPREV_DOY_DIV;
    u64 d = doy - ((u64)NPREV_DOY_DIV * mp + (u64)NPREV_DOY_BIAS) / (u64)NPREV_DOY_MUL + 1ULL;
    u64 m = (mp < (u64)NPREV_MONTH_PIVOT) ? (mp + (u64)NPREV_MONTH_ADD_LO)
                                          : (mp - (u64)NPREV_MONTH_SUB_HI);
    if (m <= (u64)NPREV_MONTH_JAN_FEB) y++;
    NoteCivilTime ct = { (i32)y, (i32)m, (i32)d,
                         (i32)(sod / (i64)NPREV_SEC_PER_HOUR),
                         (i32)((sod % (i64)NPREV_SEC_PER_HOUR) / (i64)NPREV_SEC_PER_MIN) };
    return ct;
}

static inline void note_format_date_short(i64 unix_sec, i64 now_unix, i32 utc_off, char *dst, isize cap) {
    if (!dst || cap <= 0) return;
    if (unix_sec <= 0) {
        dst[0] = 0;
        return;
    }
    i64 local_day = note_prev_floor_div(unix_sec + (i64)utc_off, (i64)NPREV_SEC_PER_DAY);
    i64 now_day = note_prev_floor_div(now_unix + (i64)utc_off, (i64)NPREV_SEC_PER_DAY);
    NoteCivilTime ct = note_prev_civil_from_unix(unix_sec, utc_off);
    NoteCivilTime nt = note_prev_civil_from_unix(now_unix, utc_off);
    if (now_unix > 0 && local_day == now_day) cstr_fmt(dst, cap, "Today %02d:%02d", ct.hour, ct.min);
    else if (now_unix > 0 && local_day == now_day - 1) cstr_copy_cstr(dst, cap, "Yesterday");
    else if (now_unix > 0 && ct.year == nt.year) {
        cstr_fmt(dst, cap, "%s %02d", kNotePrevMonths[i32_clamp(0, ct.month - 1, NPREV_MONTH_COUNT - 1)], ct.day);
    } else cstr_fmt(dst, cap, "%04d-%02d-%02d", ct.year, ct.month, ct.day);
}

static inline void note_format_date_full(i64 unix_sec, i32 utc_off, char *dst, isize cap) {
    if (!dst || cap <= 0) return;
    if (unix_sec <= 0) {
        dst[0] = 0;
        return;
    }
    NoteCivilTime ct = note_prev_civil_from_unix(unix_sec, utc_off);
    cstr_fmt(dst, cap, "%04d-%02d-%02d %02d:%02d", ct.year, ct.month, ct.day, ct.hour, ct.min);
}

static inline void note_prev_fmt_scaled(i64 val, i64 unit, i64 dec_lim, b32 trim_zero,
                                        const char *pfx, const char *sfx, char *dst, isize cap) {
    i64 tenths = (val * (i64)NPREV_DEC_TENTHS + unit / 2) / unit;
    i64 whole = tenths / (i64)NPREV_DEC_TENTHS;
    i64 frac = tenths % (i64)NPREV_DEC_TENTHS;
    if (whole < dec_lim && (!trim_zero || frac > 0)) cstr_fmt(dst, cap, "%s%lld.%lld%s", pfx, whole, frac, sfx);
    else cstr_fmt(dst, cap, "%s%lld%s", pfx, whole, sfx);
}

static inline void note_format_lines_short(i64 lines, b32 approx, char *dst, isize cap) {
    if (!dst || cap <= 0) return;
    if (lines < 0) lines = 0;
    const char *pfx = approx ? "~" : "";
    if (lines < (i64)NPREV_KILO_DEC) cstr_fmt(dst, cap, "%s%lld ln", pfx, lines);
    else if (lines < (i64)NPREV_MEGA_DEC) note_prev_fmt_scaled(lines, (i64)NPREV_KILO_DEC, (i64)NPREV_DEC_TENTHS, 1, pfx, "K ln", dst, cap);
    else note_prev_fmt_scaled(lines, (i64)NPREV_MEGA_DEC, (i64)NPREV_DEC_TENTHS, 1, pfx, "M ln", dst, cap);
}

static inline void note_format_bytes_short(i64 bytes, char *dst, isize cap) {
    if (!dst || cap <= 0) return;
    if (bytes < 0) bytes = 0;
    if (bytes < (i64)NPREV_KILO_BIN) cstr_fmt(dst, cap, "%lld B", bytes);
    else if (bytes < (i64)NPREV_MEGA_BIN) note_prev_fmt_scaled(bytes, (i64)NPREV_KILO_BIN, (i64)NPREV_DEC_HUNDRED, 0, "", " KB", dst, cap);
    else if (bytes < (i64)NPREV_GIGA_BIN) note_prev_fmt_scaled(bytes, (i64)NPREV_MEGA_BIN, (i64)NPREV_DEC_HUNDRED, 0, "", " MB", dst, cap);
    else note_prev_fmt_scaled(bytes, (i64)NPREV_GIGA_BIN, (i64)NPREV_KILO_DEC, 0, "", " GB", dst, cap);
}

/* ---- UTF-8 Sanitization, Ellipsizing & Shared Card Surface Helpers ---- */

static inline b32 note_prev_cp_valid(u32 cp) {
    if (cp < (u32)ASCII_SPACE || cp == (u32)ASCII_DEL || cp == (u32)UTF8_REPLACEMENT) return 0;
    if (cp >= (u32)UTF8_SURR_LO && cp <= (u32)UTF8_SURR_HI) return 0;
    return cp <= (u32)UTF8_MAX_CP;
}

static inline isize note_prev_sanitize_line(u8 *dst, isize dst_cap, Str src, i32 tab_spaces) {
    if (!dst || dst_cap <= 1) return 0;
    isize out = 0;
    const u8 *p = src.data;
    const u8 *end = src.data + src.len;
    while (p < end && out + 1 < dst_cap) {
        u32 cp = utf8_next(&p, end);
        if (cp == '\r' || cp == '\n') continue;
        if (cp == '\t') {
            for (i32 s = 0; s < tab_spaces && out + 1 < dst_cap; ++s) dst[out++] = ' ';
            continue;
        }
        if (!note_prev_cp_valid(cp)) {
            dst[out++] = ' ';
            continue;
        }
        u8 enc[UTF8_LEN_4];
        isize elen = utf8_encode(cp, enc);
        if (out + elen >= dst_cap) break;
        mem_copy(dst + out, enc, (usize)elen);
        out += elen;
    }
    dst[out] = 0;
    return out;
}

static inline Str note_prev_ellipsize(Arena *a, OS_FontStyle style, i32 px, Str s, i32 max_w) {
    if (s.len <= 0 || max_w <= 0) return STR_EMPTY;
    isize cap = s.len + UTF8_LEN_4 + 1;
    return ui_ellipsize_text(s, style, px, max_w, arena_push_raw(a, char, cap), cap);
}

static inline Str note_prev_path_part(Str path, b32 want_base) {
    isize sep = IDX_NONE;
    for (isize i = 0; i < path.len; ++i) {
        if (path.data[i] == '/' || path.data[i] == '\\') sep = i;
    }
    if (want_base) return (sep >= 0 && sep + 1 < path.len) ? str_slice(path, sep + 1, path.len) : path;
    return (sep > 0) ? str_slice(path, 0, sep) : STR_EMPTY;
}

static inline b32 note_prev_prepare(const NoteUi *ui, f64 since_sec, f64 *last_sec,
                                    f64 dwell, f64 warm, f32 mono_dp, NotePrevMetrics *out) {
    f64 held = ui->now_sec - since_sec;
    f64 wdt = ui->now_sec - *last_sec;
    if (held < dwell && !(*last_sec > 0.0 && wdt >= 0.0 && wdt <= warm)) return 0;
    *last_sec = ui->now_sec;
    f32 z = ui->f.scale;
    const NoteTweaks *tw = &ui->app->tw;
    out->margin  = ui_sc(z, NPREV_GAP6_DP, NPREV_CARD_MARGIN_MIN);
    out->gap     = out->margin;
    out->pad     = ui_sc(z, NPREV_CARD_PAD_DP, NPREV_CARD_PAD_MIN);
    out->row_gap = ui_sc(z, NPREV_ROW_GAP_DP, NPREV_ROW_GAP_MIN);
    out->box_pad = ui_sc(z, NPREV_GAP6_DP, NPREV_BOX_PAD_MIN);
    if (ui->f.c->w < NPREV_CARD_MIN_W + out->margin * 2 ||
        ui->f.c->h < NPREV_CARD_MIN_H + out->margin * 2) return 0;
    out->f13     = ui_font_px(z, tw->font_ui_md);
    out->f11     = ui_font_px(z, tw->font_ui_xs);
    out->fmono   = ui_font_px(z, mono_dp);
    out->lh13    = os_font_metrics(OS_FONT_BOLD, out->f13).line_height;
    out->lh11    = os_font_metrics(OS_FONT_REGULAR, out->f11).line_height;
    out->mono_lh = os_font_metrics(OS_FONT_MONO, out->fmono).line_height + NPREV_LINE_PAD_Y;
    return 1;
}

static inline Rect note_prev_card_begin(SwCanvas *c, const ThemePalette *th, Str name, Rect card_r, i32 pad) {
    UI_VERIFY_LAYER(c, UI_LAYER_POPOVER + 2);
    note_surface_begin(c, NOTE_WT_POPOVER, name, card_r, UI_WF_NONE);
    draw_soft_shadow(c, card_r, NPREV_SHADOW_LAYERS, NPREV_SHADOW_ALPHA);
    draw_rect_fill(c, card_r, th->bar_bg);
    draw_rect_outline(c, card_r, th->bar_border, 1);
    canvas_push_clip(c, rect_pad(card_r, 1));
    return rect_pad(card_r, pad);
}

static inline void note_prev_card_end(SwCanvas *c) {
    canvas_pop_clip(c);
    note_surface_end(c);
    UI_VERIFY_LAYER(c, UI_LAYER_BG);
}

static inline void note_prev_draw_text_row(SwCanvas *c, Arena *a, Rect r, OS_FontStyle style,
                                           i32 fpx, Str raw, isize clean_cap, Color col) {
    if (r.w <= 0 || r.h <= 0 || raw.len <= 0) return;
    u8 *buf = arena_push_raw(a, u8, clean_cap);
    isize n = note_prev_sanitize_line(buf, clean_cap, raw, 1);
    draw_text(c, style, fpx, r.x, r.y, note_prev_ellipsize(a, style, fpx, str_make(buf, n), r.w), col);
}

static inline void note_prev_draw_divider(SwCanvas *c, const ThemePalette *th, Rect *body, i32 gap) {
    (void)rect_cut_top(body, gap);
    draw_rect_fill(c, rect_cut_top(body, 1), th->bar_border);
    (void)rect_cut_top(body, gap);
}

static inline void note_prev_fit_card(const NoteUi *ui, const NotePrevMetrics *m, f32 w_dp,
                                      i32 min_w, i32 want_h, i32 *out_w, i32 *out_h) {
    *out_w = i32_min(ui_sc(ui->f.scale, w_dp, min_w), i32_max(NPREV_CARD_MIN_W, ui->f.c->w - m->margin * 2));
    *out_h = i32_min(want_h, i32_max(NPREV_CARD_MIN_H, ui->f.c->h - m->margin * 2));
}

/* ---- Bounded Fast Recent File Metadata & Content Preview Cache ---- */

static inline i64 note_prev_count_lf(const u8 *data, i64 len) {
    i64 lf = 0;
    for (i64 i = 0; i < len; ++i) {
        if (data[i] == '\n') lf++;
    }
    return lf;
}

static inline void note_prev_extract_preview(const u8 *data, i64 len, char *dst, isize dst_cap) {
    if (!dst || dst_cap <= 1) return;
    dst[0] = 0;
    if (!data || len <= 0) return;
    isize out = 0;
    i64 pos = 0;
    for (i32 lines = 0; pos < len && lines < NPREV_RECENT_MAX_LINES && out + 1 < dst_cap; ++lines) {
        i64 ls = pos;
        while (pos < len && data[pos] != '\n') pos++;
        i64 le = (pos > ls && data[pos - 1] == '\r') ? (pos - 1) : pos;
        if (pos < len && data[pos] == '\n') pos++;
        if (lines > 0) {
            if (out + 2 >= dst_cap) break;
            dst[out++] = '\n';
        }
        isize lcap = isize_min(dst_cap - out, (isize)(NPREV_MAX_LINE_BYTES + 1));
        isize rlen = (isize)i64_min(le - ls, (i64)(NPREV_MAX_LINE_BYTES * UTF8_LEN_4));
        out += note_prev_sanitize_line((u8 *)(dst + out), lcap, str_make(data + ls, rlen), NPREV_TAB_SPACES);
    }
    dst[out] = 0;
}

static inline void note_prev_probe_file_meta(const char *path, i64 live_mtime, NoteRecentMeta *meta) {
    mem_zero(meta, sizeof(*meta));
    cstr_copy_cstr(meta->path, (isize)sizeof(meta->path), path ? path : "");
    meta->mtime_sec = live_mtime;
    meta->loaded = 1;

    OS_FileMap fm = {0};
    u8 *heap_buf = 0;
    const u8 *data = 0;
    i64 total_size = 0;
    i64 sample_len = 0;
    b32 got_file = 0;
    if (path && path[0] && os_fs_mmap_ro(path, &fm)) {
        got_file = 1;
        data = fm.data;
        total_size = fm.size;
        sample_len = i64_min(fm.size, (i64)NPREV_MMAP_SAMPLE_BYTES);
    } else if (path && path[0]) {
        isize rlen = 0;
        if (os_fs_read_file(path, (isize)NPREV_MMAP_SAMPLE_BYTES, &heap_buf, &rlen)) {
            got_file = 1;
            data = heap_buf;
            total_size = (i64)rlen;
            sample_len = (i64)rlen;
        }
    }
    if (!got_file) {
        meta->missing = 1;
        return;
    }
    meta->size_bytes = total_size;
    if (path && path[0] &&
        note_codec_probe_preview(path, &meta->line_count, &meta->line_approx,
                                 &meta->is_binary, meta->preview, (isize)sizeof(meta->preview))) {
        /* Decoded preview supplied by format codec */
    } else if (total_size > 0 && data) {
        i64 bin_scan = i64_min(sample_len, (i64)NPREV_KILO_BIN);
        for (i64 bi = 0; bi < bin_scan && !meta->is_binary; ++bi) {
            if (data[bi] == 0u) meta->is_binary = 1;
        }
        if (total_size <= (i64)NPREV_MMAP_SAMPLE_BYTES) {
            i64 lf = note_prev_count_lf(data, sample_len);
            meta->line_count = lf + ((sample_len > 0 && data[sample_len - 1] != '\n') ? 1 : 0);
        } else {
            i64 head_len = i64_min(sample_len, (i64)NPREV_EST_SAMPLE_BYTES);
            i64 head_lf = note_prev_count_lf(data, head_len);
            meta->line_count = (head_lf > 0) ? i64_max(head_lf, (total_size * head_lf) / head_len) : 1;
            meta->line_approx = 1;
        }
        if (!meta->is_binary) note_prev_extract_preview(data, sample_len, meta->preview, (isize)sizeof(meta->preview));
    }
    if (fm.mapped || fm.data) os_fs_munmap(&fm);
    if (heap_buf) os_mem_free(heap_buf);
}

static inline const NoteRecentMeta *note_recent_ensure_meta(NoteApp *app, i32 idx) {
    static const NoteApp *s_stat_app = 0;
    static f64 s_stat_sec[NOTE_MAX_RECENT];
    if (!app || !app->recent_meta || idx < 0 || idx >= app->recent_count || idx >= NOTE_MAX_RECENT) return 0;
    if (app->recent_meta_dirty || s_stat_app != app) {
        if (app->recent_meta_dirty) {
            for (i32 i = 0; i < NOTE_MAX_RECENT; ++i) app->recent_meta[i].loaded = 0;
            app->recent_meta_dirty = 0;
        }
        mem_zero(s_stat_sec, sizeof(s_stat_sec));
        s_stat_app = app;
    }
    const NoteRecentItem *item = &app->recent[idx];
    NoteRecentMeta *meta = &app->recent_meta[idx];
    f64 now = (app->last_time_sec > 0.0) ? app->last_time_sec : os_now_sec();
    if (meta->loaded && cstr_eq(meta->path, item->path)) {
        f64 age = now - s_stat_sec[idx];
        if (s_stat_sec[idx] > 0.0 && age >= 0.0 && age < NPREV_STAT_TTL_SEC) return meta;
    }
    i64 live_mtime = item->path[0] ? os_fs_mtime_sec(item->path) : 0;
    s_stat_sec[idx] = now;
    if (meta->loaded && cstr_eq(meta->path, item->path) && meta->mtime_sec == live_mtime) return meta;
    note_prev_probe_file_meta(item->path, live_mtime, meta);
    return meta;
}

/* ---- Recent Hover Preview Tooltip Card ---- */

static inline void note_prev_draw_syn_line(SwCanvas *c, const ThemePalette *th, Str line,
                                           SynLang lang, b32 do_syn, i32 x0, i32 y,
                                           i32 max_x, i32 fpx, SynSpan *spans);

static inline void note_draw_recent_preview_card(NoteUi *ui) {
    if (!ui || !ui->app || !ui->f.c || !ui->th) return;
    NoteApp *app = ui->app;
    if (app->popover != POP_RECENT || recent_h_is_nil(app->recent_hover) ||
        recent_h_to_idx0(app->recent_hover) >= app->recent_count) return;
    NotePrevMetrics m = {0};
    if (!note_prev_prepare(ui, app->recent_hover_since_sec, &app->recent_preview_last_sec,
                           NPREV_RECENT_DWELL_SEC, NPREV_WARM_SEC, NPREV_MONO_FONT_DP, &m)) return;

    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;

    const NoteRecentItem *item = &app->recent[recent_h_to_idx0(app->recent_hover)];
    const NoteRecentMeta *meta = note_recent_ensure_meta(app, recent_h_to_idx0(app->recent_hover));
    i32 prev_lines = NPREV_EMPTY_BOX_LINES;
    if (meta && !meta->missing && !meta->is_binary && meta->preview[0]) {
        Str ps = str_from_cstr(meta->preview);
        prev_lines = i32_clamp(1, (i32)note_prev_count_lf(ps.data, (i64)ps.len) + 1, NPREV_RECENT_MAX_LINES);
    }

    Str parent_s = (!item->is_scratch) ? note_prev_path_part(str_from_cstr(item->path), 0) : STR_EMPTY;
    i32 want_h = m.pad * 2 + m.lh13 + m.row_gap + (parent_s.len > 0 ? (m.lh11 + m.row_gap) : 0) +
                 m.lh11 + m.row_gap * 2 + 1 + m.box_pad * 2 + prev_lines * m.mono_lh;
    i32 card_w = 0;
    i32 card_h = 0;
    note_prev_fit_card(ui, &m, NPREV_REC_W_DP, NPREV_REC_MIN_W, want_h, &card_w, &card_h);
    Rect pop = app->recent_pop_rect;
    i32 right_x = pop.x + pop.w + m.gap;
    i32 right_sp = c->w - m.margin - right_x;
    i32 left_sp = pop.x - m.gap - m.margin;
    i32 card_x = m.margin;
    if (right_sp >= card_w) card_x = right_x;
    else if (left_sp >= card_w) card_x = pop.x - m.gap - card_w;
    else if (right_sp >= NPREV_SIDE_MIN_W && right_sp >= left_sp) {
        card_w = right_sp;
        card_x = right_x;
    } else if (left_sp >= NPREV_SIDE_MIN_W) {
        card_w = left_sp;
        card_x = pop.x - m.gap - card_w;
    }
    i32 card_y = (app->recent_hover_rect.h > 0) ? (app->recent_hover_rect.y - m.pad) : pop.y;
    Rect card_r = rect_clamp_in(rect_make(card_x, card_y, card_w, card_h), rect_make(0, 0, c->w, c->h), m.margin);

    Rect body = note_prev_card_begin(c, th, STR("recent_preview"), card_r, m.pad);
    Rect title_r = rect_cut_top(&body, m.lh13);
    if (item->is_scratch) {
        Str pill = STR("Scratch");
        i32 ppx = m.box_pad;
        i32 pw = os_text_width(OS_FONT_BOLD, m.f11, pill) + ppx * 2;
        if (title_r.w > pw + m.row_gap * 2) {
            Rect pr = rect_cut_right(&title_r, pw);
            (void)rect_cut_right(&title_r, m.row_gap);
            Rect pb = rect_center_y(pr, i32_min(pr.h, m.lh11 + 2));
            draw_rect_fill(c, pb, th->active_bg);
            draw_rect_outline(c, pb, th->bar_border, 1);
            draw_text(c, OS_FONT_BOLD, m.f11, pb.x + ppx, pb.y + (pb.h - m.lh11) / 2, pill, th->muted_text);
        }
    }
    Str raw_title = item->label[0] ? str_from_cstr(item->label) : note_prev_path_part(str_from_cstr(item->path), 1);
    note_prev_draw_text_row(c, &app->frame, title_r, OS_FONT_BOLD, m.f13, raw_title, NOTE_TITLE_CAP, th->text);
    if (parent_s.len > 0) {
        (void)rect_cut_top(&body, m.row_gap);
        note_prev_draw_text_row(c, &app->frame, rect_cut_top(&body, m.lh11), OS_FONT_REGULAR, m.f11,
                                parent_s, PATH_CAP, th->muted_text);
    }

    (void)rect_cut_top(&body, m.row_gap);
    Str meta_s = STR("File not found");
    if (meta && !meta->missing) {
        char sz_buf[NPREV_FMT_CAP];
        char dt_buf[NPREV_FMT_CAP];
        note_format_bytes_short(meta->size_bytes, sz_buf, (isize)sizeof(sz_buf));
        note_format_date_full((meta->mtime_sec > 0) ? meta->mtime_sec : item->mtime_sec,
                              os_utc_offset_sec(), dt_buf, (isize)sizeof(dt_buf));
        if (meta->is_binary) {
            meta_s = dt_buf[0] ? str_fmt(&app->frame, "Binary · %s · %s", sz_buf, dt_buf)
                               : str_fmt(&app->frame, "Binary · %s", sz_buf);
        } else {
            const char *apx = meta->line_approx ? "~" : "";
            const char *unit = (meta->line_count == 1) ? "line" : "lines";
            meta_s = dt_buf[0] ? str_fmt(&app->frame, "%s%lld %s · %s · %s", apx, meta->line_count, unit, sz_buf, dt_buf)
                               : str_fmt(&app->frame, "%s%lld %s · %s", apx, meta->line_count, unit, sz_buf);
        }
    }
    Rect meta_r = rect_cut_top(&body, m.lh11);
    draw_text(c, OS_FONT_REGULAR, m.f11, meta_r.x, meta_r.y,
              note_prev_ellipsize(&app->frame, OS_FONT_REGULAR, m.f11, meta_s, meta_r.w), th->muted_text);
    note_prev_draw_divider(c, th, &body, m.row_gap);

    if (body.h >= m.mono_lh + 2 && body.w > m.box_pad * 2) {
        draw_rect_fill(c, body, th->bg);
        draw_rect_outline(c, body, th->bar_border, 1);
        Rect inner_box = rect_pad(body, m.box_pad);
        canvas_push_clip(c, inner_box);
        if (!meta || meta->missing || meta->is_binary || !meta->preview[0]) {
            Str msg = (!meta || meta->missing) ? STR("[File not found]")
                    : (meta->is_binary ? STR("[Binary file]") : STR("(Empty file)"));
            draw_text(c, OS_FONT_MONO, m.fmono, inner_box.x, inner_box.y, msg, th->muted_text);
        } else {
            SynLang flang = SYN_LANG_PLAIN;
            const NoteTab *open_tab = 0;
            NotePrevMode pmode = note_prev_resolve_file_mode(app, item->path, &flang, &open_tab);
            if (open_tab && !open_tab->doc.is_binary && open_tab->doc.total_bytes > 0) {
                i64 st_ln = i64_clamp(0, open_tab->top_line, i64_max(0, doc_total_lines(&open_tab->doc) - 1));
                if (pmode == NPREV_MODE_HTML_WY) {
                    note_prev_draw_html_doc(app, c, th, &open_tab->doc, inner_box, m.fmono, m.mono_lh, NPREV_RECENT_MAX_LINES);
                } else if (pmode == NPREV_MODE_PROSE_WY) {
                    note_prev_draw_prose_doc(app, c, th, &open_tab->doc, st_ln, inner_box, m.fmono, m.mono_lh, NPREV_RECENT_MAX_LINES);
                } else if (pmode == NPREV_MODE_TABLE) {
                    note_prev_draw_table_doc(app, c, th, open_tab, st_ln, inner_box, m.fmono, m.mono_lh, NPREV_RECENT_MAX_LINES);
                } else {
                    b32 do_syn = (app->syntax_highlight && flang != SYN_LANG_PLAIN) ? 1 : 0;
                    SynSpan *spans = do_syn ? arena_push_raw(&app->frame, SynSpan, NPREV_SYN_SPAN_CAP) : 0;
                    u8 *lbuf = arena_push_raw(&app->frame, u8, NPREV_TAB_LINE_READ_CAP);
                    u8 *cbuf = arena_push_raw(&app->frame, u8, NPREV_TAB_CLEAN_CAP);
                    i64 tot = doc_total_lines(&open_tab->doc);
                    for (i32 li = 0, ly = inner_box.y; li < NPREV_RECENT_MAX_LINES && st_ln + li < tot && ly < inner_box.y + inner_box.h; ++li, ly += m.mono_lh) {
                        i64 got = doc_read_line(&open_tab->doc, st_ln + li, lbuf, NPREV_TAB_LINE_READ_CAP, 0, 0);
                        isize clen = note_prev_sanitize_line(cbuf, NPREV_TAB_CLEAN_CAP, str_make(lbuf, (isize)got), NPREV_TAB_SPACES);
                        if (clen > 0) note_prev_draw_syn_line(c, th, str_make(cbuf, clen), flang, do_syn, inner_box.x, ly, inner_box.x + inner_box.w, m.fmono, spans);
                    }
                }
            } else if (pmode == NPREV_MODE_HTML_WY) {
                note_prev_draw_html_file(app, c, th, item->path, str_from_cstr(meta->preview), inner_box, m.fmono, m.mono_lh, NPREV_RECENT_MAX_LINES);
            } else if (pmode == NPREV_MODE_PROSE_WY) {
                note_prev_draw_prose_str(c, th, str_from_cstr(meta->preview), inner_box, m.fmono, m.mono_lh, NPREV_RECENT_MAX_LINES);
            } else if (pmode == NPREV_MODE_TABLE) {
                u8 delim = (flang == SYN_LANG_TSV) ? (u8)'\t' : (u8)',';
                note_prev_draw_table_str(app, c, th, str_from_cstr(meta->preview), delim, inner_box, m.fmono, m.mono_lh, NPREV_RECENT_MAX_LINES);
            } else {
                b32 do_syn = (app->syntax_highlight && flang != SYN_LANG_PLAIN) ? 1 : 0;
                SynSpan *spans = do_syn ? arena_push_raw(&app->frame, SynSpan, NPREV_SYN_SPAN_CAP) : 0;
                Str rem = str_from_cstr(meta->preview);
                i32 ly = inner_box.y;
                for (i32 li = 0; li < NPREV_RECENT_MAX_LINES && ly < inner_box.y + inner_box.h; ++li) {
                    Cut lc = str_cut(rem, '\n');
                    if (lc.head.len > 0) {
                        note_prev_draw_syn_line(c, th, lc.head, flang, do_syn, inner_box.x, ly, inner_box.x + inner_box.w, m.fmono, spans);
                    }
                    ly += m.mono_lh;
                    if (!lc.ok) break;
                    rem = lc.tail;
                }
            }
        }
        canvas_pop_clip(c);
    }
    note_prev_card_end(c);
}

/* ---- Top-Tab Hover Miniature Window Preview Card ---- */

static inline void note_prev_draw_syn_line(SwCanvas *c, const ThemePalette *th, Str line,
                                           SynLang lang, b32 do_syn, i32 x0, i32 y,
                                           i32 max_x, i32 fpx, SynSpan *spans) {
    if (line.len <= 0 || x0 >= max_x) return;
    if (!do_syn || !spans) {
        draw_text(c, OS_FONT_MONO, fpx, x0, y, line, th->text);
        return;
    }
    i32 nsp = syn_tokenize(line, lang, spans, NPREV_SYN_SPAN_CAP);
    i32 cur_x = x0;
    isize pos = 0;
    for (i32 si = 0; si < nsp && cur_x < max_x; ++si) {
        isize s0 = isize_clamp(pos, (isize)spans[si].start, line.len);
        isize s1 = isize_clamp(s0, (isize)spans[si].end, line.len);
        if (s0 > pos) {
            Str gs = str_slice(line, pos, s0);
            draw_text(c, OS_FONT_MONO, fpx, cur_x, y, gs, th->text);
            cur_x += os_text_width(OS_FONT_MONO, fpx, gs);
        }
        if (s1 > s0 && cur_x < max_x) {
            SynTokKind k = (spans[si].kind < SYN_KIND_COUNT) ? spans[si].kind : SYN_PLAIN;
            Str ts = str_slice(line, s0, s1);
            draw_text(c, OS_FONT_MONO, fpx, cur_x, y, ts, th->syn[k]);
            cur_x += os_text_width(OS_FONT_MONO, fpx, ts);
        }
        pos = s1;
    }
    if (pos < line.len && cur_x < max_x) {
        draw_text(c, OS_FONT_MONO, fpx, cur_x, y, str_slice(line, pos, line.len), th->text);
    }
}

static inline void note_draw_tab_preview_card(NoteUi *ui) {
    if (!ui || !ui->app || !ui->f.c || !ui->th) return;
    NoteApp *app = ui->app;
    if (app->popover != POP_NONE || app->tab_drag_state != TAB_DRAG_IDLE ||
        !app->tabs || tab_h_is_nil(app->tab_hover) || tab_h_to_idx0(app->tab_hover) >= app->tab_count) return;
    NotePrevMetrics m = {0};
    if (!note_prev_prepare(ui, app->tab_hover_since_sec, &app->tab_preview_last_sec,
                           NPREV_TAB_DWELL_SEC, NPREV_WARM_SEC, NPREV_MINI_FONT_DP, &m)) return;

    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;

    const NoteTab *tab = &app->tabs[tab_h_to_idx0(app->tab_hover)];
    i32 want_h = m.pad * 2 + m.lh13 + m.lh11 * 2 + m.row_gap * NPREV_TAB_GAPS + 1 +
                 m.box_pad * 2 + NPREV_TAB_MAX_LINES * m.mono_lh;
    i32 card_w = 0;
    i32 card_h = 0;
    note_prev_fit_card(ui, &m, NPREV_TAB_W_DP, NPREV_TAB_MIN_W, want_h, &card_w, &card_h);
    Rect anc = app->tab_hover_rect;
    Rect card_r = rect_clamp_in(rect_make(anc.w > 0 ? anc.x : m.margin,
                                          anc.h > 0 ? (anc.y + anc.h + m.gap) : m.margin, card_w, card_h),
                                rect_make(0, 0, c->w, c->h), m.margin);

    Rect body = note_prev_card_begin(c, th, STR("tab_preview"), card_r, m.pad);
    const char *base_t = tab->display_title[0] ? tab->display_title : "Scratch";
    Str raw_title = (!tab->is_scratch && tab->doc.dirty)
                        ? str_fmt(&app->frame, "* %s", base_t) : str_from_cstr(base_t);
    note_prev_draw_text_row(c, &app->frame, rect_cut_top(&body, m.lh13), OS_FONT_BOLD, m.f13,
                            raw_title, NPREV_TITLE_CLEAN_CAP, th->text);
    (void)rect_cut_top(&body, m.row_gap);
    Str raw_sub = tab->is_scratch ? (tab->scratch_has_file ? STR("Auto-saved scratch") : STR("Unsaved scratch"))
                                  : (tab->is_virtual_doc && tab->virtual_uri[0] ? str_from_cstr(tab->virtual_uri)
                                     : (tab->path[0] ? str_from_cstr(tab->path) : STR("Unsaved file")));
    note_prev_draw_text_row(c, &app->frame, rect_cut_top(&body, m.lh11), OS_FONT_REGULAR, m.f11,
                            raw_sub, PATH_CAP, th->muted_text);

    (void)rect_cut_top(&body, m.row_gap);
    i64 tot_lines = doc_total_lines(&tab->doc);
    Str lang_s = syn_lang_label(tab->lang);
    char sz_buf[NPREV_FMT_CAP];
    char dt_buf[NPREV_FMT_CAP];
    note_format_bytes_short(tab->doc.total_bytes, sz_buf, (isize)sizeof(sz_buf));
    dt_buf[0] = 0;
    if (tab->path[0] && (!tab->is_scratch || tab->scratch_has_file)) {
        static struct {
            const NoteApp *app;
            u64 tab_uid;
            u64 saved_gen;
            f64 hover_since;
            f64 stat_sec;
            i64 mtime_sec;
        } s_tab_mt = {0};
        f64 age = ui->now_sec - s_tab_mt.stat_sec;
        b32 fresh = (s_tab_mt.app == app && s_tab_mt.tab_uid == tab->tab_uid &&
                     s_tab_mt.saved_gen == tab->doc.saved_gen &&
                     s_tab_mt.hover_since == app->tab_hover_since_sec &&
                     s_tab_mt.stat_sec > 0.0 && age >= 0.0 && age < NPREV_STAT_TTL_SEC);
        if (!fresh) {
            s_tab_mt.app = app;
            s_tab_mt.tab_uid = tab->tab_uid;
            s_tab_mt.saved_gen = tab->doc.saved_gen;
            s_tab_mt.hover_since = app->tab_hover_since_sec;
            s_tab_mt.stat_sec = ui->now_sec;
            s_tab_mt.mtime_sec = os_fs_mtime_sec(tab->path);
        }
        if (s_tab_mt.mtime_sec > 0) {
            note_format_date_short(s_tab_mt.mtime_sec, os_unix_time_sec(), os_utc_offset_sec(),
                                   dt_buf, (isize)sizeof(dt_buf));
        }
    }
    NotePrevMode pmode = note_prev_resolve_tab_mode(tab);
    Str mode_b = note_prev_mode_badge(pmode, tab);
    const char *tail_s = dt_buf[0] ? dt_buf : (tab->is_virtual_doc ? "Built-in" : "Unsaved");
    Str meta_s = (mode_b.len > 0)
                     ? str_fmt(&app->frame, "%.*s (%.*s) · %lld %s · %s · %s",
                               (i32)lang_s.len, lang_s.cdata, (i32)mode_b.len, mode_b.cdata,
                               tot_lines, (tot_lines == 1) ? "line" : "lines", sz_buf, tail_s)
                     : str_fmt(&app->frame, "%.*s · %lld %s · %s · %s", (i32)lang_s.len, lang_s.cdata,
                               tot_lines, (tot_lines == 1) ? "line" : "lines", sz_buf, tail_s);
    Rect meta_r = rect_cut_top(&body, m.lh11);
    draw_text(c, OS_FONT_REGULAR, m.f11, meta_r.x, meta_r.y,
              note_prev_ellipsize(&app->frame, OS_FONT_REGULAR, m.f11, meta_s, meta_r.w), th->muted_text);
    note_prev_draw_divider(c, th, &body, m.row_gap);

    if (body.h >= m.mono_lh + 2 && body.w > m.box_pad * 2) {
        draw_rect_fill(c, body, th->bg);
        draw_rect_outline(c, body, th->bar_border, 1);
        Rect frame_in = rect_pad(body, 1);
        i64 start_ln = i64_clamp(0, tab->top_line, i64_max(0, tot_lines - 1));
        b32 want_gutter = (pmode == NPREV_MODE_RAW && app->show_line_numbers) ? 1 : 0;
        i32 gpad = m.box_pad;
        Rect gutter_r = rect_make(0, 0, 0, 0);
        if (want_gutter) {
            i32 digs = 1;
            for (i64 v = start_ln + NPREV_TAB_MAX_LINES; v >= (i64)NPREV_DEC_TENTHS; v /= (i64)NPREV_DEC_TENTHS) digs++;
            i32 gutter_w = i32_max(NPREV_GUTTER_MIN_DIGS, digs) *
                           i32_max(NPREV_BOX_PAD_MIN, os_text_width(OS_FONT_MONO, m.fmono, STR("0"))) + gpad * 2;
            gutter_r = rect_cut_left(&frame_in, (gutter_w <= frame_in.w / 2) ? gutter_w : 0);
            if (gutter_r.w > 0) {
                draw_rect_fill(c, gutter_r, th->gutter_bg);
                draw_rect_fill(c, rect_get_right(gutter_r, 1), th->gutter_border);
            }
        }
        Rect text_r = rect_pad_xy(frame_in, m.box_pad, m.box_pad);
        if (tab->doc.is_binary || tab->doc.total_bytes == 0) {
            canvas_push_clip(c, text_r);
            draw_text(c, OS_FONT_MONO, m.fmono, text_r.x, text_r.y,
                      tab->doc.is_binary ? STR("[Binary file]") : STR("(Empty document)"), th->muted_text);
            canvas_pop_clip(c);
        } else if (pmode == NPREV_MODE_HTML_WY) {
            note_prev_draw_html_doc(app, c, th, &tab->doc, text_r, m.fmono, m.mono_lh, NPREV_TAB_MAX_LINES);
        } else if (pmode == NPREV_MODE_PROSE_WY) {
            note_prev_draw_prose_doc(app, c, th, &tab->doc, start_ln, text_r, m.fmono, m.mono_lh, NPREV_TAB_MAX_LINES);
        } else if (pmode == NPREV_MODE_TABLE) {
            note_prev_draw_table_doc(app, c, th, tab, start_ln, text_r, m.fmono, m.mono_lh, NPREV_TAB_MAX_LINES);
        } else {
            u8 *lbuf = arena_push_raw(&app->frame, u8, NPREV_TAB_LINE_READ_CAP);
            u8 *cbuf = arena_push_raw(&app->frame, u8, NPREV_TAB_CLEAN_CAP);
            b32 do_syn = app->syntax_highlight && tab->lang != SYN_LANG_PLAIN;
            SynSpan *spans = do_syn ? arena_push_raw(&app->frame, SynSpan, NPREV_SYN_SPAN_CAP) : 0;
            for (i32 r = 0, ly = text_r.y; r < NPREV_TAB_MAX_LINES && ly < text_r.y + text_r.h; ++r, ly += m.mono_lh) {
                i64 ln = start_ln + r;
                if (ln >= tot_lines) break;
                if (gutter_r.w > gpad * 2) {
                    char nb[NPREV_LNUM_CAP];
                    cstr_fmt(nb, (isize)sizeof(nb), "%lld", ln + 1);
                    Str ns = str_from_cstr(nb);
                    canvas_push_clip(c, gutter_r);
                    draw_text(c, OS_FONT_MONO, m.fmono,
                              gutter_r.x + gutter_r.w - gpad - os_text_width(OS_FONT_MONO, m.fmono, ns),
                              ly, ns, th->gutter_fg);
                    canvas_pop_clip(c);
                }
                i64 lread = doc_read_line(&tab->doc, ln, lbuf, NPREV_TAB_LINE_READ_CAP, 0, 0);
                isize clen = note_prev_sanitize_line(cbuf, NPREV_TAB_CLEAN_CAP,
                                                     str_make(lbuf, (isize)lread), NPREV_TAB_SPACES);
                if (clen > 0 && text_r.w > 0) {
                    canvas_push_clip(c, text_r);
                    note_prev_draw_syn_line(c, th, str_make(cbuf, clen), tab->lang, do_syn,
                                            text_r.x, ly, text_r.x + text_r.w, m.fmono, spans);
                    canvas_pop_clip(c);
                }
            }
        }
    }
    note_prev_card_end(c);
}
