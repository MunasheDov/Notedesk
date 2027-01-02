#pragma once

/*
 * app/note_bin_view.h — Progressive-Disclosure PE / ELF Binary Inspector View (Pure C11).
 *
 * Implements VIEW_BIN_INFO with high-level metadata & security overview first,
 * progressive drill-down tabs (Libraries, Sections, Exports, Imports, Strings),
 * filter textbox, virtualized smooth-scrolled lists, and 100% base/base_ui.h widgets.
 * Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe, 0 verify-ui violations.
 */

#include "app/note_ui.h"
#include "app/note_bin_parse.h"

typedef u8 NoteBinTab;
enum {
    NBIN_TAB_OVERVIEW = 0, NBIN_TAB_LIBS    = 1, NBIN_TAB_SECTIONS = 2,
    NBIN_TAB_EXPORTS  = 3, NBIN_TAB_IMPORTS = 4, NBIN_TAB_STRINGS  = 5,
    NBIN_TAB_COUNT    = 6,
};

enum {
    NBV_ARENA_INIT_KB   = 256,   NBV_SUMMARY_CAP    = 16384, NBV_TOP_MIN_H       = 32,
    NBV_TABS_MIN_H      = 26,    NBV_FBAR_MIN_H     = 28,    NBV_COLH_MIN_H      = 22,
    NBV_ROW_MIN_H       = 22,    NBV_META_ROW_MIN_H = 22,    NBV_BADGE_MIN_H     = 20,
    NBV_PAD_MIN         = 6,     NBV_GAP_MIN        = 4,     NBV_BTN_PAD_MIN     = 12,
    NBV_SB_MIN_W        = 8,     NBV_WHEEL_ROWS     = 3,     NBV_PREVIEW_MAX     = 8,
    NBV_TEXT_BUF_CAP    = 256,   NBV_RIGHT_BUF_CAP  = 128,   NBV_SIZE_BUF_CAP    = 64,
    NBV_KB_UNIT         = 1024,  NBV_PILL_BG_ALPHA  = 28,    NBV_PILL_BD_ALPHA   = 115,
    NBV_ENT_BAR_MIN_W   = 44,    NBV_ENT_BAR_H      = 6,     NBV_TAB_IND_H       = 2,
    NBV_MAX_CONTENT_W   = 880,   NBV_META_LBL_MIN_W = 110,   NBV_FILTER_MIN_W    = 140,
    NBV_FILTER_MAX_W    = 320,   NBV_SEC_HDR_GAP_MN = 12,    NBV_PERMS_CAP       = 8,
    NBV_PERMS_LEN       = 3,     NBV_META_LBL_DIV   = 3,     NBV_ENT_BAR_PAD_MUL = 4,
    NBV_COPY_PREVIEW_N  = 16,    NBV_MAX_META_ROWS  = 12,    NBV_MAX_BADGES      = 8,
    NBV_BADGE_OFF       = 0,     NBV_BADGE_PARTIAL  = 1,     NBV_BADGE_ON        = 2,
};

static const f32 NBV_TOP_H_DP      = 38.0f, NBV_TABS_H_DP     = 30.0f, NBV_FBAR_H_DP    = 34.0f;
static const f32 NBV_COLH_H_DP     = 24.0f, NBV_ROW_H_DP      = 26.0f, NBV_META_ROW_H_DP = 24.0f;
static const f32 NBV_BADGE_H_DP    = 24.0f, NBV_PAD_DP        = 12.0f, NBV_GAP_DP       = 6.0f;
static const f32 NBV_BTN_PAD_DP    = 18.0f, NBV_META_LBL_DP   = 140.0f, NBV_FILTER_W_DP = 240.0f;
static const f32 NBV_SEC_GAP_DP    = 16.0f, NBV_ENT_BAR_W_DP  = 56.0f, NBV_HALF_ROUND   = 0.5f;
static const f32 NBV_MAX_ENTROPY   = 8.0f;

typedef struct {
    u64         edit_gen;
    i64         doc_bytes;
    const u8   *doc_orig_ptr;
    b32         parsed;
    b32         state_restored;
    Arena       arena;
    NoteBinInfo info;
    NoteBinTab  active_tab;
    TextBox     filter_box;
    b32         filter_focused;
    u64         filter_hash;
    ScrollState scroll[NBIN_TAB_COUNT];
    i32         sel_row[NBIN_TAB_COUNT];
} NoteBinViewState;

typedef struct { i32 f_xs, f_sm, f_md, pad, gap, row_h, meta_h, badge_h, sec_gap, btn_pad; } NoteBinMetrics;
typedef struct { Str label, value; b32 mono; } NoteBinMetaRow;
typedef struct { Str label; u8 state; } NoteBinBadge;

/* ---- Lifecycle & Cached Parsing ---- */

static void nbv_scroll_reset(ScrollState *sc) {
    sc->cur_y = 0.0f;
    sc->target_y = 0.0f;
    sc->vel_y = 0.0f;
    sc->dragging_bar = 0;
}

void note_tab_free_bin_view(NoteTab *tab) {
    if (!tab || !tab->bin_view) return;
    NoteBinViewState *bv = (NoteBinViewState *)tab->bin_view;
    arena_destroy(&bv->arena);
    os_mem_free(bv);
    tab->bin_view = 0;
}

static NoteBinViewState *nbv_ensure_state(NoteTab *tab) {
    if (!tab) return 0;
    NoteBinViewState *bv = (NoteBinViewState *)tab->bin_view;
    if (!bv) {
        bv = (NoteBinViewState *)os_mem_calloc(1u, sizeof(*bv));
        if (!bv) return 0;
        bv->arena = arena_create(KB(NBV_ARENA_INIT_KB));
        for (i32 i = 0; i < NBIN_TAB_COUNT; ++i) bv->sel_row[i] = IDX_NONE;
        tab->bin_view = bv;
    }
    if (!bv->parsed || bv->edit_gen != tab->doc.edit_gen ||
        bv->doc_bytes != tab->doc.total_bytes || bv->doc_orig_ptr != tab->doc.orig_map.data) {
        arena_reset(&bv->arena);
        note_bin_parse_doc(&tab->doc, &bv->arena, &bv->info);
        bv->edit_gen = tab->doc.edit_gen;
        bv->doc_bytes = tab->doc.total_bytes;
        bv->doc_orig_ptr = tab->doc.orig_map.data;
        bv->parsed = 1;
        b32 keep = bv->state_restored ? 1 : 0;
        bv->state_restored = 0;
        for (i32 i = 0; i < NBIN_TAB_COUNT; ++i) {
            if (keep && (NoteBinTab)i == bv->active_tab) continue;
            bv->sel_row[i] = IDX_NONE;
            nbv_scroll_reset(&bv->scroll[i]);
        }
    }
    return bv;
}

/* ---- Formatting Helpers ---- */

static Str nbv_fmt_size(u64 bytes, char *buf, isize cap) {
    if (bytes < (u64)NBV_KB_UNIT) {
        cstr_fmt(buf, cap, "%llu B", bytes);
        return str_from_cstr(buf);
    }
    f64 kb = (f64)bytes / (f64)NBV_KB_UNIT;
    if (kb < (f64)NBV_KB_UNIT) {
        cstr_fmt(buf, cap, "%.1f KiB", kb);
        return str_from_cstr(buf);
    }
    f64 mb = kb / (f64)NBV_KB_UNIT;
    if (mb < (f64)NBV_KB_UNIT) {
        cstr_fmt(buf, cap, "%.1f MiB", mb);
        return str_from_cstr(buf);
    }
    cstr_fmt(buf, cap, "%.2f GiB", mb / (f64)NBV_KB_UNIT);
    return str_from_cstr(buf);
}

static Str nbv_fmt_perms(u8 perms, char buf[NBV_PERMS_CAP]) {
    buf[0] = ((perms & NBIN_PERM_R) != 0u) ? 'R' : '-';
    buf[1] = ((perms & NBIN_PERM_W) != 0u) ? 'W' : '-';
    buf[2] = ((perms & NBIN_PERM_X) != 0u) ? 'X' : '-';
    buf[NBV_PERMS_LEN] = 0;
    return str_make(buf, NBV_PERMS_LEN);
}

static Str nbv_short_kind(const NoteBinInfo *info) {
    if (info->fmt == NBIN_FMT_PE32 || info->fmt == NBIN_FMT_PE32P) {
        if (str_starts_with(info->kind, STR("Dynamic Library"))) return STR("Dynamic Library");
        if (str_starts_with(info->kind, STR("Application"))) return STR("Application");
    }
    return info->kind;
}

static Str nbv_title_str(Arena *a, const NoteBinInfo *info) {
    if (info->fmt == NBIN_FMT_UNKNOWN) return STR("Binary File");
    Str sk = nbv_short_kind(info);
    return str_fmt(a, "%.*s %.*s (%.*s)", (i32)info->arch.len, info->arch.cdata,
                   (i32)sk.len, sk.cdata, (i32)info->short_fmt.len, info->short_fmt.cdata);
}

static Str nbv_linkage_badge_str(Arena *a, const NoteBinInfo *info) {
    if (info->is_dynamic && info->lib_count > 0) {
        return str_fmt(a, "Dynamic \xE2\x80\x94 %d %s", info->lib_count, (info->lib_count == 1) ? "library" : "libraries");
    }
    return (info->linkage.len > 0) ? info->linkage : STR("Unknown");
}

static void nbv_copy_summary(NoteApp *app, const NoteBinInfo *info) {
    char *buf = arena_push_raw(&app->frame, char, NBV_SUMMARY_CAP);
    StrBuf sb = sb_from_buf(buf, NBV_SUMMARY_CAP);
    Str title = nbv_title_str(&app->frame, info);
    char sz_buf[NBV_SIZE_BUF_CAP];
    Str sz_s = nbv_fmt_size(info->file_size, sz_buf, (isize)sizeof(sz_buf));

    sb_fmt(&sb, "%.*s\nFormat: %.*s\n", (i32)title.len, title.cdata, (i32)info->format_label.len, info->format_label.cdata);
    if (info->fmt != NBIN_FMT_UNKNOWN) {
        Str lb = nbv_linkage_badge_str(&app->frame, info);
        sb_fmt(&sb, "Architecture: %.*s\nFile Type: %.*s\nLinkage: %.*s\n",
               (i32)info->arch.len, info->arch.cdata, (i32)info->kind.len, info->kind.cdata, (i32)lb.len, lb.cdata);
        if (info->subsystem.len > 0) sb_fmt(&sb, "Subsystem: %.*s\n", (i32)info->subsystem.len, info->subsystem.cdata);
        if (info->interp.len > 0) sb_fmt(&sb, "Interpreter: %.*s\n", (i32)info->interp.len, info->interp.cdata);
        if (info->entry_point != 0ull) sb_fmt(&sb, "Entry Point: 0x%llX\n", info->entry_point);
        if (info->image_base != 0ull) sb_fmt(&sb, "Image Base: 0x%llX\n", info->image_base);
        if (info->soname.len > 0) sb_fmt(&sb, "SONAME: %.*s\n", (i32)info->soname.len, info->soname.cdata);
        if (info->rpath.len > 0) sb_fmt(&sb, "RPATH: %.*s\n", (i32)info->rpath.len, info->rpath.cdata);
        if (info->runpath.len > 0) sb_fmt(&sb, "RUNPATH: %.*s\n", (i32)info->runpath.len, info->runpath.cdata);
    }
    sb_fmt(&sb, "File Size: %.*s (%llu bytes)\n", (i32)sz_s.len, sz_s.cdata, info->file_size);
    sb_fmt(&sb, "Counts: %d libraries, %d sections, %d exports, %d imports, %d strings\n",
           info->lib_count, info->section_count, info->export_count, info->import_count, info->string_count);

    if (info->lib_count > 0) {
        sb_cstr(&sb, "\nLibraries:\n");
        i32 lim = i32_min(info->lib_count, NBV_COPY_PREVIEW_N);
        for (i32 i = 0; i < lim; ++i) {
            if (info->libs[i].import_count >= 0) {
                sb_fmt(&sb, "  %.*s (%d imports)\n", (i32)info->libs[i].name.len, info->libs[i].name.cdata, info->libs[i].import_count);
            } else {
                sb_fmt(&sb, "  %.*s\n", (i32)info->libs[i].name.len, info->libs[i].name.cdata);
            }
        }
        if (info->lib_count > lim) sb_fmt(&sb, "  ... +%d more\n", info->lib_count - lim);
    }

    if (info->section_count > 0) {
        sb_cstr(&sb, "\nSections:\n");
        i32 lim = i32_min(info->section_count, NBV_COPY_PREVIEW_N);
        for (i32 i = 0; i < lim; ++i) {
            const NoteBinSection *s = &info->sections[i];
            char pb[NBV_PERMS_CAP];
            Str ps = nbv_fmt_perms(s->perms, pb);
            sb_fmt(&sb, "  %-12.*s %.*s  VA 0x%08llX  Size %llu  Entropy %.2f\n",
                   (i32)s->name.len, s->name.cdata, (i32)ps.len, ps.cdata,
                   s->vaddr, s->raw_size > 0 ? s->raw_size : s->vsize, (f64)s->entropy);
        }
    }

    os_clipboard_set(str_make(sb.buf, sb.len));
    note_app_set_status(app, "Copied binary summary");
}

/* ---- Shared UI Helpers (100% base/base_ui.h widgets) ---- */

static NoteBinMetrics nbv_calc_metrics(const NoteUi *ui) {
    f32 z = ui->f.scale;
    return (NoteBinMetrics){
        .f_xs = ui_font_px(z, ui->app->tw.font_ui_xs), .f_sm = ui_font_px(z, ui->app->tw.font_ui_sm),
        .f_md = ui_font_px(z, ui->app->tw.font_ui_md), .pad = ui_sc(z, NBV_PAD_DP, NBV_PAD_MIN),
        .gap = ui_sc(z, NBV_GAP_DP, NBV_GAP_MIN), .row_h = ui_sc(z, NBV_ROW_H_DP, NBV_ROW_MIN_H),
        .meta_h = ui_sc(z, NBV_META_ROW_H_DP, NBV_META_ROW_MIN_H), .badge_h = ui_sc(z, NBV_BADGE_H_DP, NBV_BADGE_MIN_H),
        .sec_gap = ui_sc(z, NBV_SEC_GAP_DP, NBV_SEC_HDR_GAP_MN), .btn_pad = ui_sc(z, NBV_BTN_PAD_DP, NBV_BTN_PAD_MIN),
    };
}

static void nbv_draw_ell_text(SwCanvas *c, Rect r, OS_FontStyle st, i32 fpx, Str txt, Color col) {
    if (r.w <= 0 || r.h <= 0 || txt.len <= 0) return;
    char eb[NBV_TEXT_BUF_CAP];
    Str fit = ui_ellipsize_text(txt, st, fpx, r.w, eb, (isize)sizeof(eb));
    if (fit.len <= 0) return;
    i32 ty = r.y + (r.h - os_font_metrics(st, fpx).line_height) / 2;
    canvas_push_clip(c, r);
    draw_text(c, st, fpx, r.x, ty, fit, col);
    canvas_pop_clip(c);
}

static void nbv_draw_pill(SwCanvas *c, Rect r, i32 fpx, Str txt, Color fg, Color bg, Color border) {
    if (r.w <= 2 || r.h <= 2 || txt.len <= 0) return;
    draw_rect_fill(c, r, bg);
    draw_rect_outline(c, r, border, 1);
    nbv_draw_ell_text(c, rect_pad_xy(r, NBV_GAP_MIN, 0), OS_FONT_BOLD, fpx, txt, fg);
}

static Rect nbv_begin_bar_strip(SwCanvas *c, const ThemePalette *th, Rect r, Color bg, i32 pad_x, i32 pad_y) {
    draw_rect_fill(c, r, bg);
    draw_rect_fill(c, rect_get_bottom(r, 1), th->bar_border);
    return rect_pad_xy(rect_make(r.x, r.y, r.w, i32_max(1, r.h - 1)), pad_x, pad_y);
}

static b32 nbv_cut_btn(NoteUi *ui, Rect *row, const NoteBinMetrics *m, Str lbl,
                       b32 from_right, b32 active, b32 flat, Rect *out_r) {
    i32 w = os_text_width(OS_FONT_BOLD, m->f_xs, lbl) + m->btn_pad;
    if (row->w < w) return 0;
    Rect br = from_right ? rect_cut_right(row, w) : rect_cut_left(row, w);
    if (row->w >= m->gap) (void)(from_right ? rect_cut_right(row, m->gap) : rect_cut_left(row, m->gap));
    if (out_r) *out_r = br;
    b32 clk = ui_button(&ui->f, br, lbl, m->f_xs, 1, active, 0, flat).clicked;
    if (clk) *ui->f.needs_redraw = 1;
    return clk;
}

static Rect nbv_step_scroll_pane(NoteUi *ui, ScrollState *sc, Rect box, f32 content_h, i32 row_h) {
    f32 max_s = f32_max(0.0f, content_h - (f32)box.h);
    (void)ui_scroll_wheel_step(sc, ui->f.inp, box, max_s, (f32)(row_h * NBV_WHEEL_ROWS),
                               note_effective_scroll_speed(ui->app), ui->f.dt, ui->app->scroll_smooth,
                               ui->f.allow_input, &ui->app->animating, ui->f.needs_redraw);
    Rect view_r = box;
    i32 sb_w = ui_sc(ui->f.scale, ui->app->tw.sbar_w, NBV_SB_MIN_W);
    if (max_s > 1.0f) ui_scrollbar(&ui->f, rect_cut_right(&view_r, sb_w), content_h, (f32)view_r.h, sc);
    else sc->dragging_bar = 0;
    return view_r;
}

static void nbv_switch_tab(NoteBinViewState *bv, NoteBinTab next_tab, Str filter_prefill) {
    bv->active_tab = next_tab;
    bv->filter_focused = 0;
    if (filter_prefill.len > 0) textbox_set(&bv->filter_box, filter_prefill);
    else textbox_clear(&bv->filter_box);
    bv->filter_hash = hash64_str(textbox_str(&bv->filter_box));
    nbv_scroll_reset(&bv->scroll[next_tab]);
    bv->sel_row[next_tab] = IDX_NONE;
}

static void nbv_draw_top_bar(NoteUi *ui, NoteTab *tab, NoteBinViewState *bv, const NoteBinMetrics *m, Rect bar_r) {
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    const NoteBinInfo *info = &bv->info;
    Rect row = nbv_begin_bar_strip(c, th, bar_r, th->bar_bg, m->pad, m->gap);

    if (nbv_cut_btn(ui, &row, m, STR("Hex View"), 1, 0, 0, 0)) {
        bv->filter_focused = 0;
        (void)note_tab_set_view(ui->app, tab, VIEW_HEX);
        note_app_set_status(ui->app, "Hex View");
    }
    if (nbv_cut_btn(ui, &row, m, STR("Copy Summary"), 1, 0, 0, 0)) {
        bv->filter_focused = 0;
        nbv_copy_summary(ui->app, info);
    }

    Str title = nbv_title_str(&ui->app->frame, info);
    Str lbadge = nbv_linkage_badge_str(&ui->app->frame, info);
    i32 title_w = os_text_width(OS_FONT_BOLD, m->f_md, title);
    i32 lbadge_w = os_text_width(OS_FONT_BOLD, m->f_xs, lbadge) + m->pad;
    if (info->fmt != NBIN_FMT_UNKNOWN && row.w > title_w + m->gap + lbadge_w) {
        nbv_draw_ell_text(c, rect_cut_left(&row, title_w), OS_FONT_BOLD, m->f_md, title, th->text);
        (void)rect_cut_left(&row, m->gap);
        Rect br = rect_center_y(rect_cut_left(&row, lbadge_w), i32_min(row.h, m->badge_h));
        Color p_bg = info->is_dynamic ? rgba(th->accent_bg.r, th->accent_bg.g, th->accent_bg.b, NBV_PILL_BG_ALPHA) : th->hover_bg;
        Color p_bd = info->is_dynamic ? rgba(th->accent_bg.r, th->accent_bg.g, th->accent_bg.b, NBV_PILL_BD_ALPHA) : th->bar_border;
        nbv_draw_pill(c, br, m->f_xs, lbadge, info->is_dynamic ? th->text : th->muted_text, p_bg, p_bd);
    } else {
        nbv_draw_ell_text(c, row, OS_FONT_BOLD, m->f_md, title, th->text);
    }
}

static void nbv_draw_tabs_bar(NoteUi *ui, NoteBinViewState *bv, const NoteBinMetrics *m, Rect tabs_r) {
    SwCanvas *c = ui->f.c;
    const NoteBinInfo *info = &bv->info;
    Rect row = nbv_begin_bar_strip(c, ui->th, tabs_r, ui->th->bar_bg, m->pad, 2);

    Str labels[NBIN_TAB_COUNT] = {
        STR("Overview"),
        str_fmt(&ui->app->frame, "Libraries (%d)", info->lib_count),
        str_fmt(&ui->app->frame, "Sections (%d)", info->section_count),
        str_fmt(&ui->app->frame, "Exports (%d)", info->export_count),
        str_fmt(&ui->app->frame, "Imports (%d)", info->import_count),
        str_fmt(&ui->app->frame, "Strings (%d)", info->string_count),
    };
    for (i32 i = 0; i < NBIN_TAB_COUNT; ++i) {
        b32 act = (bv->active_tab == (NoteBinTab)i) ? 1 : 0;
        Rect tr = {0};
        if (nbv_cut_btn(ui, &row, m, labels[i], 0, act, 1, &tr) && !act) nbv_switch_tab(bv, (NoteBinTab)i, STR_EMPTY);
        if (act && tr.w > 0) {
            draw_rect_fill(c, rect_make(tr.x, tabs_r.y + tabs_r.h - NBV_TAB_IND_H, tr.w, NBV_TAB_IND_H), ui->th->accent_bg);
        }
    }
}

/* ---- Overview Tab (Progressive Disclosure) ---- */

static i32 nbv_build_meta_rows(Arena *a, const NoteBinInfo *info, NoteBinMetaRow out[NBV_MAX_META_ROWS]) {
    i32 n = 0;
    out[n++] = (NoteBinMetaRow){ STR("Format"), info->format_label, 0 };
    if (info->fmt != NBIN_FMT_UNKNOWN) {
        out[n++] = (NoteBinMetaRow){ STR("Architecture"), info->arch, 0 };
        out[n++] = (NoteBinMetaRow){ STR("File Type"), info->kind, 0 };
        out[n++] = (NoteBinMetaRow){ STR("Linkage"), nbv_linkage_badge_str(a, info), 0 };
        if (info->subsystem.len > 0) out[n++] = (NoteBinMetaRow){ STR("Subsystem"), info->subsystem, 0 };
        if (info->interp.len > 0) out[n++] = (NoteBinMetaRow){ STR("Interpreter"), info->interp, 1 };
        Str ep = (info->entry_point != 0ull)
                     ? str_fmt(a, info->is_64bit ? "0x%016llX" : "0x%08llX", info->entry_point) : STR("None");
        out[n++] = (NoteBinMetaRow){ STR("Entry Point"), ep, 1 };
        if (info->fmt == NBIN_FMT_PE32 || info->fmt == NBIN_FMT_PE32P) {
            out[n++] = (NoteBinMetaRow){ STR("Image Base"), str_fmt(a, info->is_64bit ? "0x%016llX" : "0x%08llX", info->image_base), 1 };
        }
    }
    char sz_buf[NBV_SIZE_BUF_CAP];
    Str sz_s = nbv_fmt_size(info->file_size, sz_buf, (isize)sizeof(sz_buf));
    out[n++] = (NoteBinMetaRow){ STR("File Size"), str_fmt(a, "%.*s (%llu bytes)", (i32)sz_s.len, sz_s.cdata, info->file_size), 0 };
    if (info->soname.len > 0 && n < NBV_MAX_META_ROWS) out[n++] = (NoteBinMetaRow){ STR("SONAME"), info->soname, 1 };
    if (info->rpath.len > 0 && n < NBV_MAX_META_ROWS) out[n++] = (NoteBinMetaRow){ STR("RPATH"), info->rpath, 1 };
    if (info->runpath.len > 0 && n < NBV_MAX_META_ROWS) out[n++] = (NoteBinMetaRow){ STR("RUNPATH"), info->runpath, 1 };
    return n;
}

static i32 nbv_build_sec_badges(const NoteBinInfo *info, NoteBinBadge out[NBV_MAX_BADGES]) {
    i32 n = 0;
    if (info->fmt == NBIN_FMT_PE32 || info->fmt == NBIN_FMT_PE32P) {
        out[n++] = (NoteBinBadge){ STR("ASLR"), (info->sec_flags & NBIN_SEC_ASLR) ? NBV_BADGE_ON : NBV_BADGE_OFF };
        if (info->is_64bit) out[n++] = (NoteBinBadge){ STR("High-Entropy ASLR"), (info->sec_flags & NBIN_SEC_HIGH_ASLR) ? NBV_BADGE_ON : NBV_BADGE_OFF };
        out[n++] = (NoteBinBadge){ STR("DEP / NX"), (info->sec_flags & NBIN_SEC_NX) ? NBV_BADGE_ON : NBV_BADGE_OFF };
        out[n++] = (NoteBinBadge){ STR("CFG"), (info->sec_flags & NBIN_SEC_CFG) ? NBV_BADGE_ON : NBV_BADGE_OFF };
        out[n++] = (NoteBinBadge){ STR("No SEH"), (info->sec_flags & NBIN_SEC_NO_SEH) ? NBV_BADGE_ON : NBV_BADGE_OFF };
        out[n++] = (NoteBinBadge){ STR("Signed"), (info->sec_flags & NBIN_SEC_SIGNED) ? NBV_BADGE_ON : NBV_BADGE_OFF };
    } else if (info->fmt == NBIN_FMT_ELF32 || info->fmt == NBIN_FMT_ELF64) {
        out[n++] = (NoteBinBadge){ STR("PIE"), (info->sec_flags & NBIN_SEC_PIE) ? NBV_BADGE_ON : NBV_BADGE_OFF };
        out[n++] = (NoteBinBadge){ STR("NX"), (info->sec_flags & NBIN_SEC_NX) ? NBV_BADGE_ON : NBV_BADGE_OFF };
        if (info->relro == NBIN_RELRO_FULL) out[n++] = (NoteBinBadge){ STR("RELRO: Full"), NBV_BADGE_ON };
        else if (info->relro == NBIN_RELRO_PARTIAL) out[n++] = (NoteBinBadge){ STR("RELRO: Partial"), NBV_BADGE_PARTIAL };
        else out[n++] = (NoteBinBadge){ STR("RELRO: None"), NBV_BADGE_OFF };
        out[n++] = (NoteBinBadge){ STR("Stack Canary"), (info->sec_flags & NBIN_SEC_CANARY) ? NBV_BADGE_ON : NBV_BADGE_OFF };
    }
    return n;
}

static i32 nbv_badge_rows_needed(const NoteBinBadge *badges, i32 count, i32 fpx, i32 pad, i32 gap, i32 max_w) {
    if (count <= 0) return 0;
    i32 rows = 1;
    i32 x = 0;
    for (i32 i = 0; i < count; ++i) {
        i32 bw = os_text_width(OS_FONT_BOLD, fpx, badges[i].label) + pad;
        if (x > 0 && x + bw > max_w) {
            rows++;
            x = 0;
        }
        x += bw + gap;
    }
    return rows;
}

static inline b32 nbv_row_vis(Rect r, Rect clip_r) {
    return (r.y + r.h > clip_r.y && r.y < clip_r.y + clip_r.h) ? 1 : 0;
}

static void nbv_draw_section_hdr(NoteUi *ui, NoteBinViewState *bv, const NoteBinMetrics *m,
                                 Rect row_r, Rect clip_r, Str title, Str link_lbl, NoteBinTab dst_tab) {
    if (!nbv_row_vis(row_r, clip_r)) return;
    const ThemePalette *th = ui->th;
    i32 link_w = (link_lbl.len > 0) ? os_text_width(OS_FONT_REGULAR, m->f_xs, link_lbl) : 0;
    Rect tr = row_r;
    if (link_w > 0 && row_r.w > link_w + m->pad * 2) {
        Rect lr = rect_cut_right(&tr, link_w);
        i32 ly = lr.y + (lr.h - os_font_metrics(OS_FONT_REGULAR, m->f_xs).line_height) / 2;
        if (ui_link_text(&ui->f, lr.x, ly, m->f_xs, link_lbl, th->accent_bg, th->text, 0, 0)) {
            nbv_switch_tab(bv, dst_tab, STR_EMPTY);
            *ui->f.needs_redraw = 1;
        }
    }
    nbv_draw_ell_text(ui->f.c, tr, OS_FONT_BOLD, m->f_sm, title, th->text);
}

static void nbv_format_list_row(const NoteBinInfo *info, NoteBinTab t, i32 idx, b32 compact,
                                char *rbuf, isize rcap, Str *out_left, Str *out_right);

static b32 nbv_draw_overview_row(NoteUi *ui, const NoteBinInfo *info, NoteBinTab t,
                                 i32 idx, Rect rr, i32 fpx) {
    char rbuf[NBV_RIGHT_BUF_CAP];
    Str ltxt = STR_EMPTY;
    Str rtxt = STR_EMPTY;
    nbv_format_list_row(info, t, idx, 1, rbuf, (isize)sizeof(rbuf), &ltxt, &rtxt);
    return ui_list_row(&ui->f, rr, ltxt, rtxt, fpx, 0, 1).clicked;
}

static void nbv_draw_overview_sections(NoteUi *ui, NoteBinViewState *bv, const NoteBinMetrics *m,
                                       i32 cx, i32 cw, i32 *io_y, Rect view_r, i32 sec_prev) {
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    const NoteBinInfo *info = &bv->info;

    Str hdr = (info->high_entropy_count > 0)
                  ? str_fmt(&app->frame, "Sections (%d) \xE2\x80\x94 %d high-entropy (> 7.2)", info->section_count, info->high_entropy_count)
                  : str_fmt(&app->frame, "Sections (%d)", info->section_count);
    Str lnk = str_fmt(&app->frame, "View all %d sections \xE2\x86\x92", info->section_count);
    nbv_draw_section_hdr(ui, bv, m, rect_make(cx, *io_y, cw, m->row_h), view_r, hdr, lnk, NBIN_TAB_SECTIONS);
    *io_y += m->row_h;
    i32 ebar_w = ui_sc(ui->f.scale, NBV_ENT_BAR_W_DP, NBV_ENT_BAR_MIN_W);

    for (i32 i = 0; i < sec_prev; ++i) {
        Rect rr = rect_make(cx, *io_y, cw, m->row_h);
        if (nbv_row_vis(rr, view_r)) {
            const NoteBinSection *s = &info->sections[i];
            b32 hi = (s->entropy > NBIN_HIGH_ENTROPY_LIM) ? 1 : 0;
            Rect row_part = rr;
            Rect bar_slot = (rr.w > ebar_w + m->pad * NBV_ENT_BAR_PAD_MUL) ? rect_cut_right(&row_part, ebar_w + m->gap) : rect_make(0, 0, 0, 0);
            if (nbv_draw_overview_row(ui, info, NBIN_TAB_SECTIONS, i, row_part, m->f_sm)) {
                nbv_switch_tab(bv, NBIN_TAB_SECTIONS, STR_EMPTY);
                bv->sel_row[NBIN_TAB_SECTIONS] = i;
                *ui->f.needs_redraw = 1;
            }
            if (bar_slot.w > m->gap) {
                Rect trk = rect_make(bar_slot.x + m->gap, bar_slot.y + (bar_slot.h - NBV_ENT_BAR_H) / 2,
                                     i32_max(1, bar_slot.w - m->gap), NBV_ENT_BAR_H);
                draw_rect_fill(c, trk, th->bar_border);
                i32 fw = (i32)((f32)trk.w * f32_clamp(0.0f, s->entropy / NBV_MAX_ENTROPY, 1.0f) + NBV_HALF_ROUND);
                if (fw > 0) draw_rect_fill(c, rect_make(trk.x, trk.y, fw, trk.h), hi ? th->danger_fg : th->accent_bg);
            }
        }
        *io_y += m->row_h;
    }
    *io_y += m->sec_gap;
}

static void nbv_draw_overview(NoteUi *ui, NoteBinViewState *bv, const NoteBinMetrics *m, Rect body_r) {
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    const NoteBinInfo *info = &bv->info;

    NoteBinMetaRow meta[NBV_MAX_META_ROWS];
    i32 meta_n = nbv_build_meta_rows(&app->frame, info, meta);
    NoteBinBadge badges[NBV_MAX_BADGES];
    i32 badge_n = nbv_build_sec_badges(info, badges);

    i32 sb_w = ui_sc(ui->f.scale, app->tw.sbar_w, NBV_SB_MIN_W);
    i32 col_w = i32_max(1, body_r.w - sb_w - m->pad * 2);
    i32 badge_rows = nbv_badge_rows_needed(badges, badge_n, m->f_xs, m->pad, m->gap, col_w);
    i32 lib_prev = i32_min(info->lib_count, NBV_PREVIEW_MAX);
    i32 sec_prev = i32_min(info->section_count, NBV_PREVIEW_MAX);
    i32 str_prev = (info->fmt == NBIN_FMT_UNKNOWN) ? i32_min(info->string_count, NBV_PREVIEW_MAX) : 0;

    i32 total_h = m->pad * 2 + m->row_h + meta_n * m->meta_h + m->sec_gap;
    if (badge_n > 0) total_h += m->row_h + badge_rows * (m->badge_h + m->gap) + m->sec_gap;
    if (lib_prev > 0) total_h += m->row_h + lib_prev * m->row_h + m->sec_gap;
    if (sec_prev > 0) total_h += m->row_h + sec_prev * m->row_h + m->sec_gap;
    if (str_prev > 0) total_h += m->row_h + str_prev * m->row_h + m->sec_gap;

    ScrollState *sc = &bv->scroll[NBIN_TAB_OVERVIEW];
    Rect view_r = nbv_step_scroll_pane(ui, sc, body_r, (f32)total_h, m->row_h);
    i32 cx = view_r.x + m->pad;
    i32 cw = i32_max(1, view_r.w - m->pad * 2);
    i32 y = view_r.y + m->pad - (i32)(sc->cur_y + NBV_HALF_ROUND);

    canvas_push_clip(c, view_r);

    nbv_draw_section_hdr(ui, bv, m, rect_make(cx, y, cw, m->row_h), view_r, STR("Metadata"), STR_EMPTY, NBIN_TAB_OVERVIEW);
    y += m->row_h;
    i32 lbl_w = i32_min(ui_sc(ui->f.scale, NBV_META_LBL_DP, NBV_META_LBL_MIN_W), cw / NBV_META_LBL_DIV);
    for (i32 i = 0; i < meta_n; ++i) {
        Rect rr = rect_make(cx, y, cw, m->meta_h);
        if (nbv_row_vis(rr, view_r)) {
            draw_rect_fill(c, rect_get_bottom(rr, 1), th->bar_border);
            nbv_draw_ell_text(c, rect_make(rr.x, rr.y, lbl_w, rr.h - 1), OS_FONT_REGULAR, m->f_xs, meta[i].label, th->muted_text);
            nbv_draw_ell_text(c, rect_make(rr.x + lbl_w + m->gap, rr.y, i32_max(1, rr.w - lbl_w - m->gap), rr.h - 1),
                              meta[i].mono ? OS_FONT_MONO : OS_FONT_REGULAR, m->f_sm, meta[i].value, th->text);
        }
        y += m->meta_h;
    }
    y += m->sec_gap;

    if (badge_n > 0) {
        nbv_draw_section_hdr(ui, bv, m, rect_make(cx, y, cw, m->row_h), view_r, STR("Security"), STR_EMPTY, NBIN_TAB_OVERVIEW);
        y += m->row_h;
        i32 bx = cx;
        for (i32 i = 0; i < badge_n; ++i) {
            i32 bw = os_text_width(OS_FONT_BOLD, m->f_xs, badges[i].label) + m->pad;
            if (bx > cx && bx + bw > cx + cw) {
                bx = cx;
                y += m->badge_h + m->gap;
            }
            Rect br = rect_make(bx, y, i32_min(bw, cw), m->badge_h);
            if (nbv_row_vis(br, view_r)) {
                Color fg = th->muted_text;
                Color bg = th->bar_bg;
                Color bd = th->bar_border;
                if (badges[i].state == NBV_BADGE_ON) {
                    fg = th->success_fg;
                    bg = rgba(th->success_fg.r, th->success_fg.g, th->success_fg.b, NBV_PILL_BG_ALPHA);
                    bd = rgba(th->success_fg.r, th->success_fg.g, th->success_fg.b, NBV_PILL_BD_ALPHA);
                } else if (badges[i].state == NBV_BADGE_PARTIAL) {
                    fg = th->text;
                    bg = th->hover_bg;
                }
                nbv_draw_pill(c, br, m->f_xs, badges[i].label, fg, bg, bd);
            }
            bx += bw + m->gap;
        }
        y += m->badge_h + m->gap + m->sec_gap;
    }

    if (lib_prev > 0) {
        nbv_draw_section_hdr(ui, bv, m, rect_make(cx, y, cw, m->row_h), view_r,
                             str_fmt(&app->frame, "Linked Libraries (%d)", info->lib_count),
                             str_fmt(&app->frame, "View all %d libraries \xE2\x86\x92", info->lib_count), NBIN_TAB_LIBS);
        y += m->row_h;
        for (i32 i = 0; i < lib_prev; ++i) {
            Rect rr = rect_make(cx, y, cw, m->row_h);
            if (nbv_row_vis(rr, view_r) && nbv_draw_overview_row(ui, info, NBIN_TAB_LIBS, i, rr, m->f_sm)) {
                const NoteBinLib *lib = &info->libs[i];
                if (lib->import_count >= 0 && info->import_count > 0) nbv_switch_tab(bv, NBIN_TAB_IMPORTS, lib->name);
                else nbv_switch_tab(bv, NBIN_TAB_LIBS, STR_EMPTY);
                *ui->f.needs_redraw = 1;
            }
            y += m->row_h;
        }
        y += m->sec_gap;
    }

    if (sec_prev > 0) nbv_draw_overview_sections(ui, bv, m, cx, cw, &y, view_r, sec_prev);

    if (str_prev > 0) {
        nbv_draw_section_hdr(ui, bv, m, rect_make(cx, y, cw, m->row_h), view_r,
                             str_fmt(&app->frame, "Printable Strings (%d)", info->string_count),
                             str_fmt(&app->frame, "View all %d strings \xE2\x86\x92", info->string_count), NBIN_TAB_STRINGS);
        y += m->row_h;
        for (i32 i = 0; i < str_prev; ++i) {
            Rect rr = rect_make(cx, y, cw, m->row_h);
            if (nbv_row_vis(rr, view_r) && nbv_draw_overview_row(ui, info, NBIN_TAB_STRINGS, i, rr, m->f_sm)) {
                nbv_switch_tab(bv, NBIN_TAB_STRINGS, STR_EMPTY);
                bv->sel_row[NBIN_TAB_STRINGS] = i;
                *ui->f.needs_redraw = 1;
            }
            y += m->row_h;
        }
    }

    canvas_pop_clip(c);
}

/* ---- Detail List Tabs (Libraries, Sections, Exports, Imports, Strings) ---- */

static i32 nbv_tab_total_count(const NoteBinInfo *info, NoteBinTab t, b32 *out_trunc) {
    if (out_trunc) *out_trunc = 0;
    if (t == NBIN_TAB_LIBS) return info->lib_count;
    if (t == NBIN_TAB_SECTIONS) return info->section_count;
    if (t == NBIN_TAB_EXPORTS) {
        if (out_trunc) *out_trunc = info->exports_truncated;
        return info->export_count;
    }
    if (t == NBIN_TAB_IMPORTS) {
        if (out_trunc) *out_trunc = info->imports_truncated;
        return info->import_count;
    }
    if (t == NBIN_TAB_STRINGS) {
        if (out_trunc) *out_trunc = info->strings_truncated;
        return info->string_count;
    }
    return 0;
}

static b32 nbv_row_matches_filter(const NoteBinInfo *info, NoteBinTab t, i32 idx, Str filt) {
    if (filt.len <= 0) return 1;
    if (t == NBIN_TAB_LIBS) return str_contains_nocase(info->libs[idx].name, filt);
    if (t == NBIN_TAB_SECTIONS) {
        char pb[NBV_PERMS_CAP];
        return (str_contains_nocase(info->sections[idx].name, filt) ||
                str_contains_nocase(nbv_fmt_perms(info->sections[idx].perms, pb), filt)) ? 1 : 0;
    }
    if (t == NBIN_TAB_EXPORTS) return str_contains_nocase(info->exports[idx].name, filt);
    if (t == NBIN_TAB_IMPORTS) {
        return (str_contains_nocase(info->imports[idx].name, filt) ||
                str_contains_nocase(info->imports[idx].lib, filt)) ? 1 : 0;
    }
    if (t == NBIN_TAB_STRINGS) return str_contains_nocase(info->strings[idx].text, filt);
    return 0;
}

static void nbv_format_list_row(const NoteBinInfo *info, NoteBinTab t, i32 idx, b32 compact,
                                char *rbuf, isize rcap, Str *out_left, Str *out_right) {
    *out_left = STR_EMPTY;
    *out_right = STR_EMPTY;
    if (t == NBIN_TAB_LIBS) {
        const NoteBinLib *lib = &info->libs[idx];
        *out_left = lib->name;
        if (lib->import_count >= 0) {
            cstr_fmt(rbuf, rcap, "%d %s", lib->import_count, lib->import_count == 1 ? "import" : "imports");
            *out_right = str_from_cstr(rbuf);
        } else {
            *out_right = STR("Shared library");
        }
    } else if (t == NBIN_TAB_SECTIONS) {
        const NoteBinSection *s = &info->sections[idx];
        char pb[NBV_PERMS_CAP];
        char szb[NBV_SIZE_BUF_CAP];
        Str ps = nbv_fmt_perms(s->perms, pb);
        Str szs = nbv_fmt_size(s->raw_size > 0 ? s->raw_size : s->vsize, szb, (isize)sizeof(szb));
        const char *hi_s = (s->entropy > NBIN_HIGH_ENTROPY_LIM) ? " (!)" : "";
        *out_left = s->name;
        if (compact) {
            cstr_fmt(rbuf, rcap, "%.*s  |  %.*s  |  %.2f%s",
                     (i32)ps.len, ps.cdata, (i32)szs.len, szs.cdata, (f64)s->entropy, hi_s);
        } else {
            cstr_fmt(rbuf, rcap, "%.*s  |  VA 0x%08llX  |  %.*s  |  Ent %.2f%s",
                     (i32)ps.len, ps.cdata, s->vaddr, (i32)szs.len, szs.cdata, (f64)s->entropy, hi_s);
        }
        *out_right = str_from_cstr(rbuf);
    } else if (t == NBIN_TAB_EXPORTS) {
        const NoteBinExport *ex = &info->exports[idx];
        *out_left = ex->name;
        if (ex->ordinal > 0u) cstr_fmt(rbuf, rcap, "#%u  |  0x%08llX", ex->ordinal, ex->addr);
        else cstr_fmt(rbuf, rcap, "0x%08llX", ex->addr);
        *out_right = str_from_cstr(rbuf);
    } else if (t == NBIN_TAB_IMPORTS) {
        const NoteBinImport *im = &info->imports[idx];
        *out_left = im->name;
        if (im->lib.len > 0) {
            if (im->by_ordinal) cstr_fmt(rbuf, rcap, "%.*s (ord #%u)", (i32)im->lib.len, im->lib.cdata, im->ordinal);
            else cstr_fmt(rbuf, rcap, "%.*s", (i32)im->lib.len, im->lib.cdata);
            *out_right = str_from_cstr(rbuf);
        } else {
            *out_right = STR("Dynamic symbol");
        }
    } else if (t == NBIN_TAB_STRINGS) {
        *out_left = info->strings[idx].text;
        cstr_fmt(rbuf, rcap, "0x%06llX", info->strings[idx].offset);
        *out_right = str_from_cstr(rbuf);
    }
}

static void nbv_handle_filter_keys(NoteUi *ui, NoteBinViewState *bv) {
    if (!ui->f.allow_input || !bv->filter_focused || bv->active_tab == NBIN_TAB_OVERVIEW) return;
    const OS_Input *inp = ui->f.inp;
    for (isize i = 0; !inp->ime_active && i < inp->key_count; ++i) {
        if (inp->keys[i].key == OS_KEY_ESCAPE) {
            if (bv->filter_box.len > 0) textbox_clear(&bv->filter_box);
            else bv->filter_focused = 0;
            *ui->f.needs_redraw = 1;
            return;
        }
    }
    b32 submit = 0;
    if (textbox_handle_input(&bv->filter_box, inp, &ui->app->frame, &submit) || submit) {
        u64 nh = hash64_str(textbox_str(&bv->filter_box));
        if (nh != bv->filter_hash) {
            bv->filter_hash = nh;
            nbv_scroll_reset(&bv->scroll[bv->active_tab]);
            bv->sel_row[bv->active_tab] = IDX_NONE;
        }
        *ui->f.needs_redraw = 1;
    }
}

static void nbv_draw_list_tab(NoteUi *ui, NoteBinViewState *bv, const NoteBinMetrics *m, Rect body_r) {
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    const NoteBinInfo *info = &bv->info;
    NoteBinTab t = bv->active_tab;

    nbv_handle_filter_keys(ui, bv);

    b32 truncated = 0;
    i32 total_n = nbv_tab_total_count(info, t, &truncated);
    Str filt = str_trim(textbox_str(&bv->filter_box));
    i32 *matched = (total_n > 0) ? arena_push_raw(&app->frame, i32, total_n) : 0;
    i32 match_n = 0;
    for (i32 i = 0; i < total_n; ++i) {
        if (nbv_row_matches_filter(info, t, i, filt)) matched[match_n++] = i;
    }

    Rect rem = body_r;
    i32 fbar_h = ui_sc(ui->f.scale, NBV_FBAR_H_DP, NBV_FBAR_MIN_H);
    if (rem.h > fbar_h + m->row_h) {
        Rect frow = nbv_begin_bar_strip(c, th, rect_cut_top(&rem, fbar_h), th->bar_bg, m->pad, m->gap);
        i32 fw = i32_clamp(NBV_FILTER_MIN_W, ui_sc(ui->f.scale, NBV_FILTER_W_DP, NBV_FILTER_MIN_W), NBV_FILTER_MAX_W);
        if (frow.w >= NBV_FILTER_MIN_W) {
            Rect tbr = rect_cut_left(&frow, i32_min(fw, frow.w));
            if (ui_textbox(&ui->f, tbr, &bv->filter_box, STR("Filter\xE2\x80\xA6"), bv->filter_focused)) {
                bv->filter_focused = 1;
                app->anchors.textbox_clicked = 1;
                *ui->f.needs_redraw = 1;
            }
            if (frow.w >= m->gap) (void)rect_cut_left(&frow, m->gap);
        }
        if (bv->filter_box.len > 0 && nbv_cut_btn(ui, &frow, m, STR("Clear"), 0, 0, 0, 0)) {
            textbox_clear(&bv->filter_box);
            bv->filter_hash = 0;
            nbv_scroll_reset(&bv->scroll[t]);
        }
        if (bv->sel_row[t] >= 0 && bv->sel_row[t] < total_n && nbv_cut_btn(ui, &frow, m, STR("Copy Row"), 0, 0, 0, 0)) {
            char rb[NBV_RIGHT_BUF_CAP];
            Str ls = STR_EMPTY;
            Str rs = STR_EMPTY;
            nbv_format_list_row(info, t, bv->sel_row[t], 0, rb, (isize)sizeof(rb), &ls, &rs);
            os_clipboard_set((rs.len > 0) ? str_fmt(&app->frame, "%.*s  %.*s", (i32)ls.len, ls.cdata, (i32)rs.len, rs.cdata) : ls);
            note_app_set_status(app, "Copied row");
        }
        Str cnt_s = (filt.len > 0)
                        ? str_fmt(&app->frame, "%d of %d%s", match_n, total_n, truncated ? " (capped)" : "")
                        : str_fmt(&app->frame, "%d %s%s", total_n, total_n == 1 ? "item" : "items", truncated ? " (capped)" : "");
        i32 cnt_w = os_text_width(OS_FONT_REGULAR, m->f_xs, cnt_s);
        if (frow.w >= cnt_w) nbv_draw_ell_text(c, rect_cut_right(&frow, cnt_w), OS_FONT_REGULAR, m->f_xs, cnt_s, th->muted_text);
    }

    i32 colh_h = ui_sc(ui->f.scale, NBV_COLH_H_DP, NBV_COLH_MIN_H);
    if (rem.h > colh_h + m->row_h) {
        static const char *const kColL[NBIN_TAB_COUNT] = { "", "Library", "Section", "Exported Symbol", "Imported Symbol", "String" };
        static const char *const kColR[NBIN_TAB_COUNT] = { "", "Kind", "Perms  |  Virt Addr  |  Size  |  Entropy", "Address", "Library", "File Offset" };
        Rect hrow = nbv_begin_bar_strip(c, th, rect_cut_top(&rem, colh_h), th->gutter_bg, m->pad, 0);
        Str hl = str_from_cstr(kColL[t]);
        Str hr = (t == NBIN_TAB_LIBS && (info->fmt == NBIN_FMT_PE32 || info->fmt == NBIN_FMT_PE32P))
                     ? STR("Imports") : str_from_cstr(kColR[t]);
        i32 hr_w = (hr.len > 0) ? os_text_width(OS_FONT_BOLD, m->f_xs, hr) : 0;
        if (hr_w > 0 && hrow.w > hr_w + m->pad) nbv_draw_ell_text(c, rect_cut_right(&hrow, hr_w), OS_FONT_BOLD, m->f_xs, hr, th->muted_text);
        nbv_draw_ell_text(c, hrow, OS_FONT_BOLD, m->f_xs, hl, th->muted_text);
    }
    if (rem.w <= 0 || rem.h <= 0) return;

    ScrollState *sc = &bv->scroll[t];
    Rect list_r = nbv_step_scroll_pane(ui, sc, rem, (f32)(match_n * m->row_h), m->row_h);
    if (match_n <= 0) {
        nbv_draw_ell_text(c, rect_pad(list_r, m->pad), OS_FONT_REGULAR, m->f_sm,
                          (filt.len > 0) ? STR("No matching entries") : STR("None found in this binary"), th->muted_text);
        return;
    }

    i32 spx = (i32)(sc->cur_y + NBV_HALF_ROUND);
    i32 first = i32_max(0, spx / i32_max(1, m->row_h));
    i32 last = i32_min(match_n, (spx + list_r.h) / i32_max(1, m->row_h) + 2);
    i32 row_pad = ui_sc(ui->f.scale, UI_MENU_TEXT_PAD, UI_MENU_TEXT_PAD_MIN);

    canvas_push_clip(c, list_r);
    for (i32 vi = first; vi < last; ++vi) {
        Rect rr = rect_make(list_r.x, list_r.y + vi * m->row_h - spx, list_r.w, m->row_h);
        if (!nbv_row_vis(rr, list_r)) continue;
        i32 raw_idx = matched[vi];
        b32 is_sel = (bv->sel_row[t] == raw_idx) ? 1 : 0;

        char rbuf[NBV_RIGHT_BUF_CAP];
        char ebuf[NBV_TEXT_BUF_CAP];
        Str lstr = STR_EMPTY;
        Str rstr = STR_EMPTY;
        nbv_format_list_row(info, t, raw_idx, 0, rbuf, (isize)sizeof(rbuf), &lstr, &rstr);

        i32 rw = (rstr.len > 0) ? (os_text_width(OS_FONT_REGULAR, m->f_sm, rstr) + m->pad) : 0;
        Str lfit = ui_ellipsize_text(lstr, is_sel ? OS_FONT_BOLD : OS_FONT_REGULAR, m->f_sm,
                                     i32_max(1, rr.w - row_pad * 2 - rw), ebuf, (isize)sizeof(ebuf));
        if (ui_list_row(&ui->f, rr, lfit, rstr, m->f_sm, is_sel, 1).clicked) {
            bv->sel_row[t] = raw_idx;
            bv->filter_focused = 0;
            if (t == NBIN_TAB_LIBS && info->libs[raw_idx].import_count >= 0 && info->import_count > 0) {
                Str dll = info->libs[raw_idx].name;
                nbv_switch_tab(bv, NBIN_TAB_IMPORTS, dll);
                note_app_set_status_fmt(app, "Showing imports from %.*s", (i32)dll.len, dll.cdata);
            }
            *ui->f.needs_redraw = 1;
        }
    }
    canvas_pop_clip(c);
}

/* ---- Main Viewport Entrypoint (VIEW_BIN_INFO) ---- */

void note_bin_draw_viewport(NoteUi *ui, NoteTab *tab, Rect pane_r) {
    if (!ui || !ui->app || !ui->f.c || pane_r.w <= 0 || pane_r.h <= 0) return;
    SwCanvas *c = ui->f.c;

    note_surface_begin(c, NOTE_WT_DOCK_PANEL, STR("bin_inspector"), pane_r, UI_WF_ALLOW_TEXT_CLIP);
    draw_rect_fill(c, pane_r, ui->th->bg);

    NoteBinViewState *bv = nbv_ensure_state(tab);
    if (!bv) {
        note_surface_end(c);
        return;
    }

    NoteBinMetrics m = nbv_calc_metrics(ui);
    Rect rem = pane_r;
    i32 top_h = ui_sc(ui->f.scale, NBV_TOP_H_DP, NBV_TOP_MIN_H);
    if (rem.h > top_h + m.row_h) nbv_draw_top_bar(ui, tab, bv, &m, rect_cut_top(&rem, top_h));
    i32 tabs_h = ui_sc(ui->f.scale, NBV_TABS_H_DP, NBV_TABS_MIN_H);
    if (rem.h > tabs_h + m.row_h) nbv_draw_tabs_bar(ui, bv, &m, rect_cut_top(&rem, tabs_h));

    if (rem.w > 0 && rem.h > 0) {
        Rect content_r = rem;
        i32 margin_x = note_app_wide_margin_px(ui->app, rem.w, 0, m.pad);
        if (margin_x > 0 && rem.w > margin_x * 2 + NBV_FILTER_MIN_W) {
            Rect left_m = rect_make(rem.x, rem.y, margin_x, rem.h);
            Rect right_m = rect_make(rem.x + rem.w - margin_x, rem.y, margin_x, rem.h);
            draw_rect_fill(c, left_m, ui->th->gutter_bg);
            draw_rect_fill(c, right_m, ui->th->gutter_bg);
            draw_rect_fill(c, rect_get_right(left_m, 1), ui->th->gutter_border);
            draw_rect_fill(c, rect_get_left(right_m, 1), ui->th->gutter_border);
            content_r = rect_make(rem.x + margin_x, rem.y, i32_max(1, rem.w - margin_x * 2), rem.h);
        }
        if (bv->active_tab == NBIN_TAB_OVERVIEW) nbv_draw_overview(ui, bv, &m, content_r);
        else nbv_draw_list_tab(ui, bv, &m, content_r);
    }

    ui->app->fast_paint.valid = 0;
    note_surface_end(c);
}

b32 note_bin_view_get_snap(const NoteTab *tab, NoteBinViewSnap *out) {
    if (!tab || !out || !tab->bin_view) return 0;
    const NoteBinViewState *bv = (const NoteBinViewState *)tab->bin_view;
    NoteBinTab at = (bv->active_tab < NBIN_TAB_COUNT) ? bv->active_tab : NBIN_TAB_OVERVIEW;
    out->active_tab = (u8)at;
    out->scroll_y = f32_max(0.0f, bv->scroll[at].target_y);
    out->sel_row = bv->sel_row[at];
    return 1;
}

void note_bin_view_set_snap(NoteTab *tab, const NoteBinViewSnap *in) {
    if (!tab || !in) return;
    NoteBinViewState *bv = (NoteBinViewState *)tab->bin_view;
    if (!bv) {
        bv = (NoteBinViewState *)os_mem_calloc(1u, sizeof(*bv));
        if (!bv) return;
        bv->arena = arena_create(KB(NBV_ARENA_INIT_KB));
        for (i32 i = 0; i < NBIN_TAB_COUNT; ++i) bv->sel_row[i] = IDX_NONE;
        tab->bin_view = bv;
    }
    NoteBinTab at = (in->active_tab < (u8)NBIN_TAB_COUNT) ? (NoteBinTab)in->active_tab : NBIN_TAB_OVERVIEW;
    f32 sy = (in->scroll_y == in->scroll_y && in->scroll_y > 0.0f) ? in->scroll_y : 0.0f;
    bv->active_tab = at;
    bv->scroll[at].cur_y = sy;
    bv->scroll[at].target_y = sy;
    bv->scroll[at].vel_y = 0.0f;
    bv->scroll[at].dragging_bar = 0;
    bv->sel_row[at] = (in->sel_row >= 0) ? in->sel_row : IDX_NONE;
    bv->state_restored = 1;
}
