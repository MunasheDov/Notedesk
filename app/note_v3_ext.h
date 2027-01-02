#pragma once

/*
 * app/note_v3_ext.h — Compact Heap-Allocated v0.3 Extension State for NoteTab & NoteApp (Pure C11).
 * Keeps app/note_types.h compact and zero-overhead until features are used.
 */

#include "app/note_types.h"

enum {
    NOTE_MC_MAX_CURSORS    = 64,
    NOTE_SYNTH_Q_CAP       = 16,
    NOTE_FOLD_MAX_REGIONS  = 32768,
    NOTE_SPELL_MAX_SUGS    = 5,
    NOTE_SPELL_WORD_CAP    = 64,
    NOTE_SIDEBAR_DIV_MIN   = 4,
    NOTE_SIDEBAR_W_MIN     = 120,
    NOTE_SIDEBAR_W_MAX     = 560,
    NOTE_TAB_DRAG_MAX_SIBS  = 16,
    NOTE_TAB_DRAG_TITLE_CAP = 64,
    NSQL_BLOB_NAME_CAP      = 128,
    NSQL_BLOB_PK_CAP        = 256,
};

typedef struct {
    b32  active;
    b32  is_readonly;
    b32  is_hex_bin;
    b32  has_rowid;
    i64  rowid;
    char db_path[PATH_CAP];
    char table[NSQL_BLOB_NAME_CAP];
    char column[NSQL_BLOB_NAME_CAP];
    char pk_col[NSQL_BLOB_NAME_CAP];
    char pk_val[NSQL_BLOB_PK_CAP];
} NoteSqliteBlobLink;

typedef struct {
    b32  open;
    b32  has_rect;
    Rect rect;
    b32  dragging;
    i32  drag_dx;
    i32  drag_dy;
    u8   resize_edges; /* 1=L, 2=R, 4=T, 8=B */
    i32  res_start_x;
    i32  res_start_y;
    Rect res_start_rect;
} NoteHelpFloatWin;

typedef struct {
    u32  pid;
    i32  wx;
    i32  wy;
    i32  ww;
    i32  wh;
    i32  tabs_h;
    char ipc_ep[PATH_CAP];
} NoteTabDragSib;

typedef struct {
    f32 width_dp;
    b32 dragging;
    i32 grab_dx;
    f64 last_click_t;
} NoteSidebarResize;

typedef struct {
    f32 ratio;
    b32 dragging;
    f64 last_click_t;
} NoteRatioSplit;

typedef struct {
    i64 cur;
    i64 anc;
    b32 has_sel;
} NoteSubCursor;

typedef struct {
    NoteSubCursor curs[NOTE_MC_MAX_CURSORS];
    i32           count; /* Number of secondary cursors (0 = normal single-cursor mode) */
    u64           mc_edit_gen;
    b32           box_dragging;
    i64           box_start_line;
    i32           box_start_col;
} NoteMultiCursor;

typedef struct {
    i64 start_line;
    i64 end_line;
    u8  depth;
    b32 collapsed;
} NoteFoldRegion;

typedef struct {
    NoteFoldRegion *regions;
    i32             count;
    i32             cap;
    u64             edit_gen;
    SynLang         lang;
    b32             any_collapsed;
} NoteFoldState;

typedef struct {
    NoteMultiCursor mc;
    NoteFoldState   fold;
    b32             recovery_active;
    b32             disk_deleted;
    f64             last_rec_write_sec;
    u64             last_rec_gen;
    i64                recovery_base_mtime;
    char               recovery_path[PATH_CAP];
    NoteSqliteBlobLink blob_link;
    b32                ln_manual;
    b32                ln_override;
    b32                pending_fmt_active;
    u32                pending_fmt_flags;
    i64                pending_fmt_cursor;
    u64                pending_fmt_gen;
    b32                disk_stat_init;
    i64                disk_size;
    i32                disk_mtime_nsec;
    u64                disk_dev_id;
    u64                disk_file_id;
    b32                disk_readonly;
    b32                disk_readonly_dismissed;
    b32                disk_renamed;
    char               disk_renamed_path[PATH_CAP];
    b32                heal_perm_denied;
    /* Wave 1-2 per-tab view overrides & state (0 = inherit global / false) */
    u8                 wrap_ovr;      /* 0=inherit, 1=off, 2=on */
    u8                 ws_ovr;        /* 0=inherit, 1=off, 2=on */
    u8                 margin_ovr;    /* 0=inherit, 1..NOTE_MARGIN_COUNT */
    u8                 pinned;        /* 1 = pinned tab */
    u8                 encoding;      /* 0=UTF-8, 1=UTF-8 BOM, 2=UTF-16 LE, 3=UTF-16 BE, 4=Win1252 */
    u8                 log_sev_mask;  /* 0=all, else bitmask of visible log severity buckets */
    void              *unity_view;    /* Lazy Unity Hierarchy / Material visual preview state */
    void              *word_pages;    /* Lazy paginated Document Mode layout cache */
    f32                word_page_scroll_y;
    f32                word_page_scroll_rem;
    f32                word_page_scroll_vel;
    i32                word_cur_page;
    i32                word_page_count;
    b32                word_page_center_req;
} NoteTabV3Ext;

typedef struct {
    void           *spell;
    void           *async_find;
    void           *proj_search;
    void           *console;
    void           *unity_meta;
    f64             next_ext_check_sec;
    b32             ctx_has_spell;
    i64             ctx_spell_lo;
    i64             ctx_spell_hi;
    char            ctx_spell_word[NOTE_SPELL_WORD_CAP];
    char              ctx_spell_sugs[NOTE_SPELL_MAX_SUGS][NOTE_SPELL_WORD_CAP];
    i32               ctx_spell_sug_count;
    NoteSidebarResize dir_browser_resize;
    NoteSidebarResize outline_resize;
    NoteSidebarResize search_dock_resize;
    NoteSidebarResize codes_dock_resize;
    NoteSidebarResize console_dock_resize;
    NoteRatioSplit    vis_preview_split;
    i32               tab_drag_start_y;
    TabH              tab_drag_orig;
    i32               tab_drag_grab_x;
    i32               tab_drag_grab_y;
    i32               tab_drag_win_grab_x;
    i32               tab_drag_win_grab_y;
    b32               tab_drag_detached;
    b32               tab_drag_win_move;
    b32               tab_drag_over_window;
    b32               tab_drag_preview_shown;
    b32               tab_drag_preview_over;
    DragSibH          tab_drag_hover_sib;
    i32               tab_drag_hover_rel_x;
    f64               tab_drag_hover_sent_sec;
    f64               tab_drag_sibs_sec;
    i32               tab_drag_sib_count;
    NoteTabDragSib   *tab_drag_sibs;
    f32               tab_anim_off_x[NOTE_MAX_TABS];
    b32               incoming_tab_active;
    i32               incoming_tab_rel_x;
    f64               incoming_tab_until_sec;
    char              incoming_tab_title[NOTE_TAB_DRAG_TITLE_CAP];
    NoteHelpFloatWin  help_win;
    NoteMarginMode    last_active_margin;
    b32               margin_dragging;
    i32               margin_drag_side;
    f64               margin_last_click_t;
    b32               margin_pop_preview_active;
    NoteMarginMode    margin_pop_saved_mode;
    u8                pop_sel_target;
    u64               pop_sel_hash;
    isize             pop_sel_anchor;
    isize             pop_sel_cursor;
    b32               pop_sel_dragging;
    i32               pop_sel_clicks;
    f64               pop_sel_click_t;
    i32               pop_sel_click_x;
    i32               pop_sel_click_y;
    isize             pop_sel_anchor_lo;
    isize             pop_sel_anchor_hi;
    i32               pop_sel_status_scroll_x;
    b32               hist_suppress_view;
    void             *nav_hist_pop;
    i32               nav_hold_dir;
    f64               nav_hold_since_sec;
    u64               nav_hold_tab_uid;
    b32               nav_hold_opened;
    /* Wave 1-3 UI polish & Find/Confirm/Menu/Tab overflow state */
    i32               menu_scroll_y;
    NotePopoverKind   menu_scroll_pop;
    i32               tab_scroll_x;
    i32               tab_scroll_last_active;
    i32               tab_scroll_last_count;
    b32               tab_list_open;
    b32               tab_list_has_overflow;
    Rect              tab_list_btn_rect;
    Rect              tab_scroll_l_rect;
    Rect              tab_scroll_r_rect;
    Rect              encoding_btn_rect;
    Rect              session_btn_rect;
    void             *sess_trash;
    b32               sessions_ui_dirty;
    u64               frame_id;
    Rect              preview_btn_rect;
    b32               word_ruler_dragging;
    i32               word_ruler_guide_x;
    Rect              console_rect;
    Rect              outline_rect;
    b32               confirm_reload_mode;
    b32               confirm_close_others_mode;
    i32               confirm_close_others_keep_uid;
    i32               confirm_focus_btn;
    b32               find_in_sel;
    b32               find_preserve_case;
    i64               find_sel_lo;
    i64               find_sel_hi;
    u64               find_sel_tab_uid;
    char              find_regex_err_msg[ERR_CAP];
    TextBox           lang_filter_box;
    b32               auto_close_pairs;
    b32               trim_ws_on_save;
    b32               insert_final_newline;
    b32               split_sync_scroll;
    /* Wave 38 Gauntlet #3 shared widget rects, modal frame guard & IPC input queue */
    Rect              last_pop_rect;
    Rect              last_sidebar_rect;
    Rect              last_dock_rect;
    Rect              last_editor_rect;
    b32               had_modal_popover_frame;
    OS_Input          synth_q[NOTE_SYNTH_Q_CAP];
    i32               synth_q_head;
    i32               synth_q_count;
    u64               fp_code_font_hash;
    u8                fp_font_style;
} NoteAppV3State;

static inline OS_FontStyle editor_tab_font_style(const NoteTab *tab) {
    if (tab && !tab->is_diff && !tab->word_mode && !tab->md_wysiwyg &&
        (tab->doc_mode == NOTE_MODE_CODE || (!tab->doc_mode_manual && syn_lang_is_code(tab->lang)))) {
        return OS_FONT_CODE;
    }
    return OS_FONT_MONO;
}

static inline b32 note_path_is_app_scratch(const NoteApp *app, const char *path) {
    if (!app || !app->scratch_dir[0] || !path || !path[0]) return 0;
    Str dir = str_from_cstr(app->scratch_dir);
    while (dir.len > 1 && (dir.data[dir.len - 1] == '/' || dir.data[dir.len - 1] == '\\')) dir.len--;
    Str p = str_from_cstr(path);
    if (p.len <= dir.len + 1) return 0;
    if (!str_starts_with_nocase(p, dir)) return 0;
    u8 sep = p.data[dir.len];
    if (sep != '/' && sep != '\\') return 0;
    Str tail = str_slice(p, dir.len + 1, p.len);
    for (isize i = 0; i < tail.len; ++i) {
        if (tail.data[i] == '/' || tail.data[i] == '\\') return 0;
    }
    return str_starts_with_nocase(tail, STR("scratch_")) ? 1 : 0;
}

static inline NoteTabV3Ext *note_tab_v3_ensure(NoteTab *tab) {
    if (!tab) return 0;
    if (!tab->v3_ext) tab->v3_ext = os_mem_calloc(1, sizeof(NoteTabV3Ext));
    return (NoteTabV3Ext *)tab->v3_ext;
}

static inline const NoteTabV3Ext *note_tab_v3_get(const NoteTab *tab) {
    return tab ? (const NoteTabV3Ext *)tab->v3_ext : 0;
}

static inline NoteAppV3State *note_app_v3_ensure(NoteApp *app) {
    if (!app) return 0;
    if (!app->v3_app) {
        app->v3_app = os_mem_calloc(1, sizeof(NoteAppV3State));
        if (app->v3_app) ((NoteAppV3State *)app->v3_app)->auto_close_pairs = 1;
    }
    return (NoteAppV3State *)app->v3_app;
}

static inline const NoteAppV3State *note_app_v3_get(const NoteApp *app) {
    return app ? (const NoteAppV3State *)app->v3_app : 0;
}

static const f32 NOTE_VIS_SPLIT_MIN_R   = 0.20f;
static const f32 NOTE_VIS_SPLIT_MAX_R   = 0.80f;
static const f32 NOTE_MARGIN_CUST_MIN_IN = 4.5f;
static const f32 NOTE_MARGIN_CUST_DEF_IN = 10.0f;
static const f32 NOTE_MARGIN_CUST_MAX_IN = 24.0f;

static inline void note_v3_init_defaults(NoteApp *app) {
    if (!app) return;
    app->margin_custom_in = NOTE_MARGIN_CUST_DEF_IN;
    NoteAppV3State *v3 = (NoteAppV3State *)app->v3_app;
    if (v3) v3->auto_close_pairs = 1;
}

static inline b32 note_v3_parse_bool(Str val, b32 *out) {
    if (str_eq_nocase(val, STR("1")) || str_eq_nocase(val, STR("true")) || str_eq_nocase(val, STR("on"))) {
        *out = 1;
        return 1;
    }
    if (str_eq_nocase(val, STR("0")) || str_eq_nocase(val, STR("false")) || str_eq_nocase(val, STR("off"))) {
        *out = 0;
        return 1;
    }
    return 0;
}

static inline b32 note_v3_ini_apply_kv(NoteApp *app, Str key, Str val) {
    f32 fv = 0.0f;
    b32 bv = 0;
    if (str_eq_nocase(key, STR("auto_close_pairs")) && note_v3_parse_bool(val, &bv)) {
        NoteAppV3State *v3 = note_app_v3_ensure(app);
        if (v3) v3->auto_close_pairs = bv;
        return 1;
    }
    if (str_eq_nocase(key, STR("trim_trailing_whitespace_on_save")) && note_v3_parse_bool(val, &bv)) {
        NoteAppV3State *v3 = note_app_v3_ensure(app);
        if (v3) v3->trim_ws_on_save = bv;
        return 1;
    }
    if (str_eq_nocase(key, STR("insert_final_newline")) && note_v3_parse_bool(val, &bv)) {
        NoteAppV3State *v3 = note_app_v3_ensure(app);
        if (v3) v3->insert_final_newline = bv;
        return 1;
    }
    if (str_eq_nocase(key, STR("margin_custom_in")) && str_parse_f32(val, &fv)) {
        app->margin_custom_in = f32_clamp(NOTE_MARGIN_CUST_MIN_IN, fv, NOTE_MARGIN_CUST_MAX_IN);
        return 1;
    }
    if (str_eq_nocase(key, STR("dir_browser_width")) && str_parse_f32(val, &fv)) {
        NoteAppV3State *v3 = note_app_v3_ensure(app);
        if (v3) v3->dir_browser_resize.width_dp = f32_clamp((f32)NOTE_SIDEBAR_W_MIN, fv, (f32)NOTE_SIDEBAR_W_MAX);
        return 1;
    }
    if (str_eq_nocase(key, STR("outline_width")) && str_parse_f32(val, &fv)) {
        NoteAppV3State *v3 = note_app_v3_ensure(app);
        if (v3) v3->outline_resize.width_dp = f32_clamp((f32)NOTE_SIDEBAR_W_MIN, fv, (f32)NOTE_SIDEBAR_W_MAX);
        return 1;
    }
    if (str_eq_nocase(key, STR("vis_split_ratio")) && str_parse_f32(val, &fv)) {
        NoteAppV3State *v3 = note_app_v3_ensure(app);
        if (v3) v3->vis_preview_split.ratio = f32_clamp(NOTE_VIS_SPLIT_MIN_R, fv, NOTE_VIS_SPLIT_MAX_R);
        return 1;
    }
    if (str_eq_nocase(key, STR("console_height")) && str_parse_f32(val, &fv)) {
        NoteAppV3State *v3 = note_app_v3_ensure(app);
        if (v3) v3->console_dock_resize.width_dp = f32_clamp((f32)NOTE_SIDEBAR_W_MIN, fv, (f32)NOTE_SIDEBAR_W_MAX);
        return 1;
    }
    return 0;
}

static inline void note_v3_ini_write(const NoteApp *app, StrBuf *sb) {
    if (!app || !sb) return;
    if (app->margin_custom_in >= NOTE_MARGIN_CUST_MIN_IN && app->margin_custom_in <= NOTE_MARGIN_CUST_MAX_IN) {
        sb_fmt(sb, "margin_custom_in = %.2f\n", (f64)app->margin_custom_in);
    }
    const NoteAppV3State *v3 = note_app_v3_get(app);
    if (!v3) return;
    if (v3->dir_browser_resize.width_dp > 0.0f) {
        sb_fmt(sb, "dir_browser_width = %.1f\n", (f64)v3->dir_browser_resize.width_dp);
    }
    if (v3->outline_resize.width_dp > 0.0f) {
        sb_fmt(sb, "outline_width = %.1f\n", (f64)v3->outline_resize.width_dp);
    }
    if (v3->vis_preview_split.ratio > 0.0f) {
        sb_fmt(sb, "vis_split_ratio = %.3f\n", (f64)v3->vis_preview_split.ratio);
    }
    if (v3->console_dock_resize.width_dp > 0.0f) {
        sb_fmt(sb, "console_height = %.1f\n", (f64)v3->console_dock_resize.width_dp);
    }
    sb_fmt(sb, "auto_close_pairs = %d\n", v3->auto_close_pairs ? 1 : 0);
    sb_fmt(sb, "trim_trailing_whitespace_on_save = %d\n", v3->trim_ws_on_save ? 1 : 0);
    sb_fmt(sb, "insert_final_newline = %d\n", v3->insert_final_newline ? 1 : 0);
}

b32 doc_ensure_final_newline(NoteDoc *d, f64 now_sec);

static inline void note_doc_apply_save_hygiene(NoteApp *app, NoteTab *tab, f64 now_sec) {
    if (!app || !tab || tab->is_scratch || tab->is_diff || tab->doc.is_binary) return;
    const NoteAppV3State *v3 = note_app_v3_get(app);
    if (!v3) return;
    if (v3->trim_ws_on_save) (void)doc_trim_trailing_whitespace(&tab->doc, now_sec);
    if (v3->insert_final_newline) (void)doc_ensure_final_newline(&tab->doc, now_sec);
}
