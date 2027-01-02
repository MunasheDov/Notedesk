#pragma once

/*
 * app/note_ui.h — Public NoteDesk App Lifecycle, Config, Tabs & Rendering Contract (Pure C11).
 */

#include "app/note_types.h"
#include "app/note_v3_ext.h"
#include "app/note_widget_reg.h"

/* ---- Theme & Config (app/note_config.c) ---- */

const ThemePalette *note_theme_get(ThemeId id);
const ThemePalette *note_app_theme(const NoteApp *app);
UiStyle             note_make_ui_style(const ThemePalette *th);

void  note_app_init(NoteApp *app);
void  note_app_init_ex(NoteApp *app, b32 secondary_instance);
void  note_app_init_opts(NoteApp *app, b32 secondary_instance, b32 no_config);
void  note_app_shutdown(NoteApp *app);
void  note_app_load_config(NoteApp *app);
b32   note_app_save_config(NoteApp *app);
void  note_app_poll_config_reload(NoteApp *app, f64 now_sec);
void  note_app_mark_config_dirty(NoteApp *app, b32 immediate, f64 now_sec);
void  note_app_set_status(NoteApp *app, const char *msg);
void  note_app_set_status_fmt(NoteApp *app, const char *fmt, ...) BASE_PRINTF(2, 3);
f32   note_app_effective_scale(const NoteApp *app);

void  note_app_set_theme(NoteApp *app, ThemeId id);
void  note_app_toggle_theme(NoteApp *app);
void  note_app_apply_margin_live(NoteApp *app, NoteMarginMode mode);
void  note_app_set_margin(NoteApp *app, NoteMarginMode mode);
Str   note_margin_mode_label(NoteMarginMode mode);

enum {
    NOTE_MARGIN_PPI_MIN = 48,
    NOTE_MARGIN_PPI_MAX = 600,
};

static inline i32 note_app_wide_margin_px(const NoteApp *app, i32 avail_w, i32 gutter_w, i32 pad_x) {
    static const f32 kDefPpi = 96.0f;
    static const f32 kHalf = 0.5f;
    static const f32 kInAuto = 10.0f;
    static const f32 kInCompact = 7.5f;
    static const f32 kInBalanced = 9.5f;
    static const f32 kInWide = 12.0f;
    static const f32 kInCustMin = 4.5f;
    static const f32 kInCustMax = 24.0f;
    static const f32 kAutoSlackIn = 1.25f;

    if (!app || app->wide_margin == NOTE_MARGIN_OFF) return 0;
    f32 target_in = kInAuto;
    if (app->wide_margin == NOTE_MARGIN_COMPACT) target_in = kInCompact;
    else if (app->wide_margin == NOTE_MARGIN_BALANCED) target_in = kInBalanced;
    else if (app->wide_margin == NOTE_MARGIN_WIDE) target_in = kInWide;
    else if (app->wide_margin == NOTE_MARGIN_CUSTOM) {
        f32 cin = (app->margin_custom_in >= kInCustMin) ? app->margin_custom_in : kInAuto;
        target_in = f32_clamp(kInCustMin, cin, kInCustMax);
    }

    OS_ScreenFontInfo si = os_font_screen_info();
    f32 dpi = (app->dpi_scale > 0.0f) ? app->dpi_scale : 1.0f;
    f32 ppi = (si.ppi >= NOTE_MARGIN_PPI_MIN && si.ppi <= NOTE_MARGIN_PPI_MAX) ? (f32)si.ppi : (kDefPpi * dpi);
    i32 target_w = (i32)(target_in * ppi + kHalf) + gutter_w + pad_x * 2;

    if (app->wide_margin == NOTE_MARGIN_AUTO) {
        i32 slack = (i32)(kAutoSlackIn * ppi + kHalf);
        if (avail_w <= target_w + slack) return 0;
        return (avail_w - target_w) / 2;
    }
    if (avail_w <= target_w) return 0;
    return (avail_w - target_w) / 2;
}
void  note_app_toggle_distraction_free(NoteApp *app);
void  note_app_apply_editor_font_live(NoteApp *app, const char *family);
void  note_app_set_editor_font(NoteApp *app, const char *family);
void  note_app_apply_code_font_live(NoteApp *app, const char *family);
void  note_app_set_code_font(NoteApp *app, const char *family);
void  note_app_set_editor_font_size(NoteApp *app, i32 px);
void  note_app_apply_font_render_live(NoteApp *app, OS_FontRenderMode mode);
void  note_app_set_font_render(NoteApp *app, OS_FontRenderMode mode);
void  note_app_set_restore_session(NoteApp *app, b32 enabled);
void  note_app_set_agent_ipc(NoteApp *app, b32 enabled);
void  note_app_ensure_font_families(NoteApp *app);

/* ---- Tabs, Scratch Files & Recent Files (app/note_config.c) ---- */

NoteTab *note_app_active_tab(NoteApp *app);
i32      note_app_find_tab_by_uid(const NoteApp *app, u64 uid);
i32      note_app_new_scratch_tab(NoteApp *app, b32 switch_to);
i32      note_app_open_path(NoteApp *app, const char *path, b32 is_scratch);
i32      note_app_open_path_ex(NoteApp *app, const char *path, b32 is_scratch, b32 replace_current);
b32      note_app_open_dialog(NoteApp *app);
b32      note_app_open_dialog_ex(NoteApp *app, b32 replace_current);
void     note_app_invalidate_recent_meta(NoteApp *app);
void     note_app_prune_missing_recent(NoteApp *app);
void     note_app_open_scratch_folder(NoteApp *app);
b32      note_app_save_tab(NoteApp *app, i32 idx, b32 force_save_as);
b32      note_app_finish_save_as(NoteApp *app, i32 idx, const char *out_path);
void     note_app_close_tab(NoteApp *app, i32 idx, b32 force_discard);
b32      note_app_switch_tab(NoteApp *app, i32 idx, f64 now_sec);
void     note_app_reorder_tab(NoteApp *app, i32 from_idx, i32 to_idx);
void     note_app_refresh_tab_meta(NoteApp *app, NoteTab *t);
void     note_app_record_recent(NoteApp *app, const char *path, const char *label, b32 is_scratch);
void     note_app_toggle_recent_pin(NoteApp *app, i32 idx);
void     note_app_flush_scratches_and_undo(NoteApp *app, f64 now_sec, b32 force_all);
void     note_app_prune_orphan_scratches(NoteApp *app);
void     note_app_request_quit(NoteApp *app);
void     note_app_sync_window_title(NoteApp *app);
void     note_app_check_external_changes(NoteApp *app, f64 now_sec);
b32      note_app_reload_active_tab(NoteApp *app);
void     note_app_record_closed_tab(NoteApp *app, const NoteTab *t);
b32      note_app_reopen_closed_tab(NoteApp *app);
b32      note_find_matching_bracket(const NoteDoc *doc, i64 cursor, i64 *out_a, i64 *out_b);
b32      note_os_reg_prepare(NoteApp *app, Arena *a, char **out_exe, u8 **out_png, isize *out_png_len);
b32      note_app_register_open_with(NoteApp *app, b32 unregister);

/* ---- Popovers & Views (app/note_views.c + app/note_popovers.c) ---- */

typedef struct {
    NoteApp            *app;
    UiFrame             f;
    const ThemePalette *th;
    f64                 now_sec;
} NoteUi;

void note_app_toggle_popover(NoteApp *app, NotePopoverKind kind);
void note_app_close_popover(NoteApp *app, b32 revert_preview);
void note_app_open_context_menu(NoteApp *app, NoteContextKind kind, i32 x, i32 y, i32 tab_idx);
void note_app_open_overlay_menu(NoteApp *app, i32 ovl_idx, i32 x, i32 y);
void note_app_open_palette(NoteApp *app);
void note_app_open_quick_open(NoteApp *app);
void note_app_open_goto_symbol(NoteApp *app);
void note_app_toggle_md_wysiwyg(NoteApp *app);
void note_app_tick_font_preview(NoteApp *app, f64 now_sec);
void note_app_open_find(NoteApp *app, b32 with_replace);
void note_app_open_goto(NoteApp *app);
b32  note_app_jump_line_col(NoteApp *app, i64 line_1based, i64 col_1based);
void note_app_ensure_cursor_visible(NoteApp *app, NoteTab *tab);
void note_app_center_cursor(NoteApp *app, NoteTab *tab);
void note_tab_detect_indent(const NoteApp *app, NoteTab *tab);
i32  note_tab_effective_tab_width(const NoteApp *app, const NoteTab *tab);
b32  note_tab_effective_use_spaces(const NoteApp *app, const NoteTab *tab);

void note_draw_popovers(NoteUi *ui, ChromeAnchors *ca);
b32  note_try_popover_fast_paint(NoteUi *ui, ChromeAnchors *ca);
void note_handle_popover_text_input(NoteApp *app, const OS_Input *inp, b32 *out_needs_redraw);
void note_md_img_cache_free(NoteApp *app);
void note_md_img_poll_async(NoteApp *app);
void note_link_meta_cache_free(NoteApp *app);
void note_tab_free_md_tbl_edit(NoteTab *tab);
void note_tab_free_md_caches(NoteTab *tab);
void note_app_show_save_toast(NoteApp *app, i32 tab_idx, const char *text, f64 now_sec);
void note_app_show_toast_ex(NoteApp *app, i32 tab_idx, const char *text, u8 kind, f64 hold_sec, f64 now_sec);
void note_set_hover_tooltip(NoteApp *app, Str text, i32 ax, i32 ay, b32 below, f64 now_sec);
b32  note_app_embed_md_image(NoteApp *app, NoteTab *tab, const char *img_path, f64 now_sec);
b32  note_path_is_image(const char *path);
void note_app_save_file_pref(NoteApp *app, const NoteTab *tab, u32 field_mask);
void note_app_clear_file_pref_field(NoteApp *app, const NoteTab *tab, u32 field_mask);
void note_app_apply_file_prefs(NoteApp *app, NoteTab *tab);
void note_overlays_clear(NoteApp *app);
b32  note_overlays_remove(NoteApp *app, i32 idx);
i32  note_overlays_remove_by_author(NoteApp *app, Str author);
b32  note_overlays_step(NoteApp *app, i32 delta);
b32  note_overlays_goto(NoteApp *app, i32 idx);
void note_overlays_doc_edit_cb(void *ctx, const NoteDoc *doc, i64 off, i64 del_len, i64 ins_len);
void note_overlays_doc_swap_cb(void *ctx, const NoteDoc *doc, i64 a_s, i64 a_e, i64 b_s, i64 b_e);
void note_overlays_sync_offsets(const NoteApp *app, NoteOverlay *ov);
void note_overlays_sync_line_cols(const NoteApp *app, NoteOverlay *ov);
b32  note_app_save_frame_png(NoteApp *app, const u32 *live_px, i32 live_w, i32 live_h,
                             const char *png_path, i32 *out_w, i32 *out_h, isize *out_bytes);
b32  note_app_save_frame_png_rect(NoteApp *app, const u32 *live_px, i32 live_w, i32 live_h,
                                  const Rect *crop_rect, const char *png_path,
                                  i32 *out_w, i32 *out_h, isize *out_bytes);
void note_tab_free_diff_snaps(NoteTab *tab);
void note_tab_free_diff_view(NoteTab *tab);
void note_tab_free_table_state(NoteTab *tab);
void note_tab_free_syn_cache(NoteTab *tab);
typedef struct { void (*destroy)(void *self); } NoteOpaqueObj;
static inline void note_app_free_agent_ckpts(NoteApp *app) {
    if (!app || !app->agent_ckpts) return;
    NoteOpaqueObj *op = (NoteOpaqueObj *)app->agent_ckpts;
    app->agent_ckpts = 0;
    if (op->destroy) op->destroy(op);
    else os_mem_free(op);
}
NoteTableState *note_tab_ensure_table_state(NoteTab *tab);
b32  note_table_exec_cmd(NoteApp *app, u32 cmd_id, f64 now_sec);
b32  note_table_insert_datetime(NoteApp *app, NoteTab *tab, f64 now_sec);
typedef struct {
    u8          id;
    const char *name;
    const char *alias;
    const char *category;
    const char *syntax;
    const char *example;
    const char *desc;
} NoteSheetFnSpec;

const NoteSheetFnSpec *note_sheet_fn_specs(isize *out_count);
const NoteSheetFnSpec *note_sheet_fn_find(Str name);
Str  note_sheet_eval_cell_pub(const NoteDoc *doc, u8 delim, Str raw_text, char *out_buf, isize out_cap);
Str  note_sheet_eval_cell_at_pub(const NoteDoc *doc, u8 delim, Str raw_text, i64 cur_row, i32 cur_col,
                                 b32 has_header, char *out_buf, isize out_cap);
Str  note_sheet_format_eval_pub(Str raw_val, u8 col_fmt, char *out_buf, isize out_cap);
i32  note_sheet_rename_header_refs_pub(NoteDoc *doc, u8 delim, i32 col, Str old_hdr, Str new_hdr, f64 now_sec);
b32  note_sqlite_open_blob_tab(NoteApp *app, const char *db_path, Str table, Str col, i64 rowid,
                               b32 has_rowid, Str pk_col, Str pk_val, const u8 *bytes, isize len, b32 is_readonly);
b32  note_sqlite_save_blob_tab(NoteApp *app, NoteTab *tab);
b32  note_help_float_is_open(const NoteApp *app);
b32  note_help_float_blocks_point(const NoteApp *app, i32 win_w, i32 win_h, f32 z, i32 mx, i32 my);
void note_help_float_set_open(NoteApp *app, b32 open, b32 sheet_tab);
void note_help_float_draw(NoteUi *ui, ChromeAnchors *ca);
b32  note_try_help_float_fast_paint(NoteUi *ui, ChromeAnchors *ca);
void note_diff_free(NoteApp *app);
b32  note_diff_is_active(const NoteApp *app);
b32  note_diff_open_tabs(NoteApp *app, i32 left_tab, i32 right_tab);
b32  note_diff_open_saved(NoteApp *app, i32 tab_idx);
b32  note_diff_open_file(NoteApp *app, i32 tab_idx, const char *path, i32 side);
b32  note_diff_open_files(NoteApp *app, const char *left_path, const char *right_path);
b32  note_diff_open_clipboard(NoteApp *app, i32 tab_idx);
void note_diff_close(NoteApp *app);
b32  note_diff_step_hunk(NoteApp *app, i32 delta);
b32  note_diff_apply_hunk(NoteApp *app, i32 hunk_idx, b32 left_to_right, f64 now_sec);
void note_diff_swap_sides(NoteApp *app);
void note_diff_set_opts(NoteApp *app, i32 unified, i32 ignore_ws, i32 changes_only);
b32  note_diff_exec_cmd(NoteApp *app, u32 cmd_id, f64 now_sec);
void note_keybinds_set(NoteApp *app, u32 cmd_id, OS_Key key, u32 mods, b32 unbound);
void note_keybinds_reset(NoteApp *app, u32 cmd_id);
void note_keybinds_reset_all(NoteApp *app);
b32  note_keybinds_get(const NoteApp *app, u32 cmd_id, OS_Key *out_key, u32 *out_mods, b32 *out_unbound);
Str  note_keybinds_format(OS_Key key, u32 mods, b32 unbound, char *buf, isize cap);
b32  note_keybinds_parse(Str s, OS_Key *out_key, u32 *out_mods, b32 *out_unbound);
const char *note_cmd_id_name(u32 cmd_id);
u32  note_cmd_id_from_name(Str name);
i32  note_keybinds_conflict_count(const NoteApp *app, u32 cmd_id, u32 *out_other_cmd);
b32  note_handle_popover_keys(NoteApp *app, const OS_Input *inp, f64 now_sec, b32 *out_redraw);

static inline f32 note_effective_scroll_speed(const NoteApp *app) {
    if (!app) return 1.0f;
    f32 mult = app->scroll_override ? app->scroll_speed
                                    : (app->os_scroll_mult > 0.0f ? app->os_scroll_mult : 1.0f);
    return f32_clamp(app->tw.scroll_speed_min, mult, app->tw.scroll_speed_max);
}

static inline b32 note_is_menu_popover(NotePopoverKind p) {
    return (p == POP_MENU_FILE || p == POP_MENU_EDIT || p == POP_MENU_VIEW ||
            p == POP_TOOLS || p == POP_MENU_HELP) ? 1 : 0;
}

b32  note_app_update_and_render(NoteApp *app, const OS_Input *inp, SwCanvas *canvas, f64 now_sec);

/* ---- Wave 4: Word Processing Mode, Exporters, Bookmarks, Hex View, Search Panel & Macros ---- */

typedef u32 NoteExportFmt;
enum {
    NOTE_EXPORT_PDF  = 0,
    NOTE_EXPORT_RTF  = 1,
    NOTE_EXPORT_HTML = 2,
    NOTE_EXPORT_DOCX = 3,
    NOTE_EXPORT_ODT  = 4,
};

typedef u32 NoteWordFmtCmd;
enum {
    NOTE_WFMT_BOLD         = 0,
    NOTE_WFMT_ITALIC       = 1,
    NOTE_WFMT_UNDERLINE    = 2,
    NOTE_WFMT_STRIKE       = 3,
    NOTE_WFMT_HIGHLIGHT    = 4,
    NOTE_WFMT_CODE         = 5,
    NOTE_WFMT_H1           = 6,
    NOTE_WFMT_H2           = 7,
    NOTE_WFMT_H3           = 8,
    NOTE_WFMT_NORMAL       = 9,
    NOTE_WFMT_ALIGN_LEFT   = 10,
    NOTE_WFMT_ALIGN_CENTER = 11,
    NOTE_WFMT_ALIGN_RIGHT  = 12,
    NOTE_WFMT_ALIGN_JUST   = 13,
    NOTE_WFMT_BULLET       = 14,
    NOTE_WFMT_NUMBERED     = 15,
    NOTE_WFMT_CHECKBOX     = 16,
    NOTE_WFMT_QUOTE        = 17,
    NOTE_WFMT_PAGE_BREAK   = 18,
};

void note_word_toggle_mode(NoteApp *app);
void note_word_toggle_page_layout(NoteApp *app);
void note_word_toggle_reveal_codes(NoteApp *app);
void note_word_toggle_outline(NoteApp *app);
b32  note_word_exec_fmt(NoteApp *app, NoteWordFmtCmd cmd, f64 now_sec);
b32  note_app_export_doc(NoteApp *app, i32 tab_idx, NoteExportFmt fmt, f64 now_sec);
b32  note_rtf_to_markdown(Arena *a, Str rtf_bytes, Str *out_md);
void note_bookmarks_free(NoteTab *tab);
b32  note_bookmarks_toggle(NoteTab *tab, i64 line);
b32  note_bookmarks_has(const NoteTab *tab, i64 line);
b32  note_bookmarks_step(NoteApp *app, NoteTab *tab, i32 dir);
void note_bookmarks_clear(NoteTab *tab);
void note_bookmarks_on_edit(NoteTab *tab, i64 off, i64 del_len, i64 ins_len);
void note_hex_toggle(NoteApp *app);
void note_search_panel_open(NoteApp *app);
void note_macro_free(NoteApp *app);
void note_macro_toggle_record(NoteApp *app);
b32  note_macro_play(NoteApp *app, f64 now_sec);
void note_macro_capture_input(NoteApp *app, const OS_Input *inp);

/* ---- Wave 5: Format Codec Registry, View Drivers, Split View, Column Tools & Google Docs UX ---- */

void note_asset_store_free(NoteAssetStore **io_store);
b32  note_asset_store_add(NoteAssetStore **io_store, Str name, Str mime, const u8 *bytes, isize len);
const NoteAsset *note_asset_store_find(const NoteAssetStore *store, Str name);
void note_sheet_book_free(NoteSheetBook **io_book);
b32  note_sheet_book_switch(NoteApp *app, NoteTab *tab, i32 next_idx);

b32  note_codec_open_into_tab(NoteApp *app, NoteTab *tab, const char *path,
                              char *err, isize err_cap);
b32  note_codec_save_tab(NoteApp *app, NoteTab *tab, const char *path,
                         char *err, isize err_cap);
b32  note_codec_probe_preview(const char *path, i64 *out_lines, b32 *out_approx,
                              b32 *out_binary, char *out_preview, isize prev_cap);
const char *note_codec_short_name(NoteCodecId id);
NoteCodecId note_codec_import_id_for_ext(const char *path);
b32         note_codec_has_readable_ext(const char *path);

void note_tab_sync_view_id(NoteTab *tab);
b32  note_tab_set_view(NoteApp *app, NoteTab *tab, NoteViewId next_id);
const char *note_view_slug(NoteViewId id);
void note_json_tree_toggle(NoteApp *app);
void note_tab_free_json_tree(NoteTab *tab);

void note_split_toggle(NoteApp *app, b32 same_file);
void note_split_set_secondary_tab(NoteApp *app, i32 tab_idx);
void note_split_apply_sync_scroll(NoteApp *app);
void note_split_switch_focus(NoteApp *app);
void note_split_close(NoteApp *app);

b32  note_gdocs_clear_formatting(NoteApp *app, f64 now_sec);
void note_gdocs_paint_format_copy(NoteApp *app, b32 lock_mode);
b32  note_gdocs_paint_format_apply(NoteApp *app, f64 now_sec);
b32  note_gdocs_paste_plain(NoteApp *app, f64 now_sec);
void note_gdocs_open_link_popover(NoteApp *app);
void note_gdocs_open_comment_popover(NoteApp *app);
void note_gdocs_open_history_popover(NoteApp *app);
void note_gdocs_toggle_word_count(NoteApp *app);

b32  note_tbl_apply_col_fmt(NoteApp *app, NoteTab *tab, i32 col, NoteColFmt fmt, f64 now_sec);
b32  note_tbl_apply_col_align(NoteTab *tab, i32 col, NoteColAlign align);
b32  note_tab_can_undo(const NoteTab *tab);
b32  note_tab_can_redo(const NoteTab *tab);
b32  note_tab_undo(NoteTab *tab);
b32  note_tab_redo(NoteTab *tab);
b32  note_tbl_apply_col_rule(NoteApp *app, NoteTab *tab, i32 col, u32 rule_kind, f64 now_sec);

enum {
    TBL_COL_RULE_TRIM       = 0,
    TBL_COL_RULE_UPPER      = 1,
    TBL_COL_RULE_LOWER      = 2,
    TBL_COL_RULE_TITLE      = 3,
    TBL_COL_RULE_FILL_DOWN  = 4,
    TBL_COL_RULE_DEDUPE_ROW = 5,
    TBL_COL_RULE_DROP_EMPTY = 6,
};

/* ---- Wave 9: Live-Reloading Data-Driven Themes, Tweaks, Grammars & Menus ---- */

void note_data_layer_init(NoteApp *app);
void note_data_layer_free(NoteApp *app);
b32  note_data_layer_poll_reload(NoteApp *app, f64 now_sec);
i32  note_theme_total_count(const NoteApp *app);
const ThemePalette *note_theme_at(const NoteApp *app, i32 idx);
i32  note_theme_active_idx(const NoteApp *app);
void note_app_apply_theme_idx_live(NoteApp *app, i32 idx);
void note_app_set_theme_idx(NoteApp *app, i32 idx);

b32  note_data_menu_is_hidden(const NoteApp *app, NotePopoverKind menu_kind, u32 cmd_id);
i32  note_data_menu_custom_count(const NoteApp *app, NotePopoverKind menu_kind);
b32  note_data_menu_custom_get(const NoteApp *app, NotePopoverKind menu_kind, i32 idx,
                               Str *out_label, u32 *out_cmd_id, b32 *out_is_sep, Str *out_plugin_op);

void note_data_langs_init(NoteApp *app);
void note_data_langs_free(NoteApp *app);
b32  note_data_langs_poll_reload(NoteApp *app, f64 now_sec);
i32  note_data_lang_count(const NoteApp *app);
i32  note_data_lang_find_by_path(const NoteApp *app, const char *path);
Str  note_data_lang_label(const NoteApp *app, i32 custom_id);
Str  note_data_lang_comment_prefix(const NoteApp *app, i32 custom_id);
Str  note_data_lang_heading_prefix(const NoteApp *app, i32 custom_id);
i32  note_data_lang_tokenize(const NoteApp *app, i32 custom_id, Str line,
                             SynSpan *out_spans, i32 max_spans);

/* ---- Wave 10: Hybrid Plugin System (Fuel-Metered WASM + Isolated Guest C-FFI) ---- */

void note_plugins_init(NoteApp *app);
void note_plugins_free(NoteApp *app);
b32  note_plugins_poll_reload(NoteApp *app, f64 now_sec);
b32  note_plugins_call(NoteApp *app, Str plugin_name, Str op, Str payload,
                       Arena *out_arena, Str *out_reply, char *err, isize err_cap);
b32  note_plugins_exec_menu_op(NoteApp *app, Str plugin_op, f64 now_sec);
i32  note_plugins_count(const NoteApp *app);
i32  note_plugins_error_count(const NoteApp *app);
void note_plugins_clear_errors(NoteApp *app);
b32  note_plugins_reload_one(NoteApp *app, Str plugin_name);
b32  note_plugins_set_enabled(NoteApp *app, Str plugin_name, b32 enabled);
b32  note_plugins_unquarantine(NoteApp *app, Str plugin_name);
void note_plugins_format_list(const NoteApp *app, StrBuf *out);
void note_plugins_format_errors(const NoteApp *app, StrBuf *out);
void note_plugins_record_error(NoteApp *app, Str plugin_name, Str runtime,
                               Str phase, i32 code, Str msg);

/* ---- Wave 10: Blender Right-Click Hotkey Assigner, Theme Studio & Binary Cache ---- */

void note_kbd_assign_open(NoteApp *app, u32 cmd_id, i32 x, i32 y);
void note_kbd_assign_close(NoteApp *app);
b32  note_kbd_assign_is_open(const NoteApp *app);
b32  note_kbd_assign_handle_key(NoteApp *app, const OS_Input *inp, b32 *out_redraw);
void note_kbd_assign_draw(NoteUi *ui);
void note_kbd_assign_free(NoteApp *app);
void note_theme_studio_free(NoteApp *app);
void note_ts_sanitize_slug(Str in, char *out, isize cap);
b32  note_bincache_save_session(const NoteApp *app);
b32  note_bincache_load_session(NoteApp *app);

/* ---- Per-File Scroll & Viewer State Persistence (<cache_dir>/viewstate.ndbin) ---- */

typedef struct {
    f32 yaw, pitch, dist, pan_x, pan_y;
    f32 target_x, target_y, target_z;
    i32 selected_obj;
    u8  shade_mode, prev_solid_mode, cam_preset, ctrl_preset;
    b32 show_grid, spin_active, preview_focused;
    f32 svg_zoom, svg_pan_x, svg_pan_y;
    u8  svg_bg_mode;
    u32 svg_custom_bg_rgb;
    i32 mtl_scroll_y;
} NoteVisViewSnap;

typedef struct {
    u8  active_tab;
    f32 scroll_y;
    i32 sel_row;
} NoteBinViewSnap;

typedef struct {
    i32 sel_obj;
    b32 show_sidebar, show_ddl, show_sql;
    f32 sidebar_scroll_y;
    i64 grid_scroll_row, grid_cur_row;
    i32 grid_scroll_x, grid_cur_col;
} NoteSqlViewSnap;

b32  note_vis_preview_get_snap(const NoteTab *tab, NoteVisViewSnap *out);
void note_vis_preview_set_snap(NoteTab *tab, const NoteVisViewSnap *in);
b32  note_bin_view_get_snap(const NoteTab *tab, NoteBinViewSnap *out);
void note_bin_view_set_snap(NoteTab *tab, const NoteBinViewSnap *in);
b32  note_sqlite_view_get_snap(const NoteTab *tab, NoteSqlViewSnap *out);
void note_sqlite_view_set_snap(NoteTab *tab, const NoteSqlViewSnap *in);

void note_viewstate_free(NoteApp *app);
b32  note_viewstate_load_disk(NoteApp *app);
b32  note_viewstate_save_disk(NoteApp *app);
void note_viewstate_capture_tab(NoteApp *app, const NoteTab *tab);
void note_viewstate_capture_all(NoteApp *app);
b32  note_viewstate_apply_tab(NoteApp *app, NoteTab *tab);
void note_viewstate_transfer(NoteApp *app, const char *old_path, const char *new_path);
b32  note_viewstate_lookup_view(const NoteApp *app, const char *path,
                                NoteViewId *out_view, b32 *out_wysiwyg, b32 *out_word);
b32  note_prev_draw_tab_drag_wy_body(NoteApp *app, SwCanvas *c, const ThemePalette *th,
                                     const NoteTab *tab, Rect body, i32 pad, i32 fpx, i32 lh);

enum {
    NOTE_NAMED_SESS_NAME_CAP    = 64,
    NOTE_NAMED_SESS_PREVIEW_CAP = 256,
    NOTE_NAMED_SESS_MAX_LIST    = 64,
};

typedef struct {
    char name[NOTE_NAMED_SESS_NAME_CAP];
    char preview[NOTE_NAMED_SESS_PREVIEW_CAP];
    i64  saved_unix;
    i32  tab_count;
    i32  missing_count;
    i32  scratch_count;
    i32  dirty_count;
    u32  theme_id;
    u32  view_flags;
    f32  zoom;
    i32  editor_font_size;
    b32  pinned;
} NoteNamedSessInfo;

typedef struct {
    char path[PATH_CAP];
    char title[NOTE_TITLE_CAP];
    u32  flags;
    u32  view_id;
    u32  lang;
    b32  is_scratch;
    b32  is_dirty;
    b32  is_missing;
    b32  is_active;
    b32  has_content;
} NoteNamedSessTabSummary;

typedef struct {
    NoteNamedSessInfo       info;
    NoteNamedSessTabSummary tabs[NOTE_MAX_TABS];
    i32                     count;
    b32                     valid;
} NoteNamedSessDetail;

i32  note_named_sess_list(const NoteApp *app, NoteNamedSessInfo *out, i32 cap);
b32  note_named_sess_inspect(const NoteApp *app, Str name, NoteNamedSessDetail *out);
b32  note_named_sess_save(NoteApp *app, Str name);
b32  note_named_sess_load(NoteApp *app, Str name);
b32  note_named_sess_delete(NoteApp *app, Str name);
b32  note_named_sess_can_undo_delete(const NoteApp *app, char *out_name, isize cap);
b32  note_named_sess_undo_delete(NoteApp *app);
void note_named_sess_trash_clear(NoteApp *app);
void note_named_sess_trash_free(NoteApp *app);
b32  note_named_sess_toggle_pin(NoteApp *app, Str name);
void note_named_sess_sync_taskbar(const NoteApp *app);
i32  note_app_open_missing_tab(NoteApp *app, const char *path, const char *title,
                               const char *reason, const char *sess_name);
b32  note_tab_heal_missing_file(NoteApp *app, i32 idx);
void note_app_locate_missing_tab(NoteApp *app, i32 idx);

/* ---- Wave 11: Tab History, Hybrid Address Bar, Document Modes, Help, HTML WYSIWYG & Plan 9 ---- */

void        note_tab_hist_push(NoteTab *tab, const char *uri_or_path, i64 cursor, i64 top_line);
void        note_tab_hist_push_ex(NoteTab *tab, const char *uri_or_path, i64 cursor, i64 top_line,
                                  u32 view_id, b32 has_view_id, b32 is_scratch);
void        note_tab_hist_record_view(NoteTab *tab, u32 prev_view, u32 next_view);
void        note_tab_hist_record_jump(NoteTab *tab, i64 prev_cur, i64 prev_top, i64 next_cur, i64 next_top);
b32         note_tab_hist_can_back(const NoteTab *tab);
b32         note_tab_hist_can_forward(const NoteTab *tab);
b32         note_tab_hist_go(NoteApp *app, NoteTab *tab, i32 dir);
void        note_tab_hist_free(NoteTab *tab);
void        note_addr_bar_free(NoteApp *app);
b32         note_nav_focus_addr_bar(NoteApp *app, f64 now_sec);
b32         note_nav_open_pipe_bar(NoteApp *app, f64 now_sec);
void        note_nav_submit_addr(NoteApp *app, Str raw, f64 now_sec);
b32         note_bincache_save_history(const NoteApp *app);
b32         note_bincache_load_history(NoteApp *app);

NoteDocMode note_doc_mode_derive(const NoteTab *tab);
const char *note_doc_mode_label(NoteDocMode mode);
void        note_doc_mode_sync(NoteTab *tab);
void        note_doc_mode_set(NoteApp *app, NoteTab *tab, NoteDocMode mode, b32 manual);

b32         note_help_is_uri(Str s);
b32         note_help_open_uri(NoteApp *app, Str uri, b32 new_tab);

void        note_html_wysiwyg_toggle(NoteApp *app);
b32         note_html_to_markdown(Arena *a, Str html, Str *out_md);

void        note_plumber_free(NoteApp *app);
b32         note_plumber_route(NoteApp *app, NoteTab *tab, Str clicked_text,
                               char *out_tip, isize tip_cap, b32 execute);
b32         note_pipe_exec(NoteApp *app, Str shell_cmd, f64 now_sec);
b32         note_pipe_run_builtin(Str raw_cmd, Str input, u8 **out_buf, isize *out_len,
                                  b32 *out_unknown, char *err, isize err_cap);
void        note_cmd_mark_tab_edited(NoteApp *app, NoteTab *tab, f64 now_sec);

/* ---- Wave 12: Per-Filetype Run Commands, Compiler Error Inlays & External Pipe ---- */

void        note_tasks_free(NoteApp *app);
b32         note_tasks_run_active(NoteApp *app, f64 now_sec);
b32         note_tasks_run_cmd(NoteApp *app, Str cmd_tpl, Str err_fmt, f64 now_sec);
b32         note_tasks_open_output(NoteApp *app);
b32         note_tasks_open_config(NoteApp *app);
void        note_console_free(NoteApp *app);
void        note_console_on_tab_closed(NoteApp *app, u64 tab_uid);
void        note_console_on_tab_switched(NoteApp *app, u64 tab_uid);
b32         note_console_is_open(const NoteApp *app);
void        note_console_set_open(NoteApp *app, b32 open, b32 focus_console);
void        note_console_toggle(NoteApp *app);
void        note_console_set_append(NoteApp *app, b32 append_mode);
b32         note_console_is_append(const NoteApp *app);
b32         note_console_clear(NoteApp *app, f64 now_sec);
void        note_console_record_run(NoteApp *app, Str cmd, Str cwd, Str raw_out,
                                    i32 exit_code, b32 timed_out, i32 elapsed_ms,
                                    i32 diag_count, b32 auto_open, f64 now_sec);
Str         note_console_strip_ansi(Arena *a, Str raw);
Str         note_console_get_text(const NoteApp *app, Arena *a);
i32         note_console_span_count(const NoteApp *app);
i32         note_tasks_parse_errors_to_overlays(NoteApp *app, Str output, Str base_dir, Str fmt_tpl);
b32         note_tasks_external_pipe(NoteApp *app, Str shell_cmd, Str in_data,
                                     Arena *out_arena, Str *out_data, char *err, isize err_cap);

/* ---- Wave 13: SQLite Workbench View & Codec ---- */

void        note_tab_free_sqlite(NoteTab *tab);
void        note_codec_sqlite_register(void);
void        note_sqlite_adopt_tab(NoteTab *tab);
void        note_sqlite_draw_viewport(NoteUi *ui, NoteTab *tab, Rect pane_r);
b32         note_sqlite_handle_input(NoteApp *app, NoteTab *tab, const OS_Input *inp, b32 *out_redraw);

/* ---- Wave 16: Formatting, Print, Default Apps, Dir Browser, Minimap & Smart Defaults ---- */

b32         note_format_document(NoteApp *app, NoteTab *tab, f64 now_sec, b32 quiet);
void        note_dir_browser_free(NoteApp *app);
void        note_dir_browser_sync_root(NoteApp *app);
void        note_print_active_tab(NoteApp *app, f64 now_sec);
b32         note_default_apps_register(NoteApp *app, b32 add_context_menu);
void        note_tab_apply_smart_defaults(NoteApp *app, NoteTab *tab);

/* ---- Wave 17: Formats, Visual Previews, Log Table & Binary Inspector ---- */

void        note_tab_free_bin_view(NoteTab *tab);
void        note_tab_free_vis_preview(NoteTab *tab);
void        note_tab_trim_vis_preview(NoteTab *tab);
void        note_bin_draw_viewport(NoteUi *ui, NoteTab *tab, Rect pane_r);
void        note_vis_preview_draw_pane(NoteUi *ui, NoteTab *tab, Rect preview_r);
b32         note_vis_preview_wants_keys(const NoteTab *tab, const OS_Input *inp);
void        note_vis_preview_clear_focus(NoteTab *tab);
f32         note_dot_clamp_zoom(f32 z);
Str         note_vis_export_png_bytes(Arena *a, const u32 *fb, i32 stride, Rect r);
b32         note_log_to_csv(Arena *a, Str log_text, Str *out_csv);
void        note_codecs_v3_register(void);

/* ---- Wave 24+: Recovery, Async Jobs, Multi-Cursor, Folding, Project Search & Spell Check ---- */

void        note_tab_free_v3_ext(NoteTab *tab);
void        note_app_free_v3_app(NoteApp *app);
void        note_unity_meta_free(NoteApp *app);
void        note_unity_view_free(NoteTab *tab);
void        note_unity_view_draw_pane(NoteUi *ui, NoteTab *tab, Rect preview_r);
u64         note_unity_ram_bytes(const NoteApp *app);
void        note_recovery_poll(NoteApp *app, f64 now_sec);
void        note_recovery_clear_tab(NoteApp *app, NoteTab *tab);
b32         note_recovery_try_restore(NoteApp *app, NoteTab *tab);
void        note_recovery_discard_tab(NoteApp *app, NoteTab *tab);
void        note_async_find_request(NoteApp *app, NoteTab *tab, Str query,
                                    b32 case_sens, b32 whole_word, b32 regex);
b32         note_async_find_poll(NoteApp *app);
b32         note_async_find_is_busy(const NoteApp *app);
void        note_mc_clear(NoteTab *tab);
i32         note_mc_count(const NoteTab *tab);
b32         note_mc_add_next_occurrence(NoteApp *app, NoteTab *tab);
b32         note_mc_select_all_occurrences(NoteApp *app, NoteTab *tab);
b32         note_mc_add_line_ends(NoteApp *app, NoteTab *tab);
b32         note_mc_skip_last_occurrence(NoteApp *app, NoteTab *tab);
b32         note_mc_undo_last_cursor(NoteApp *app, NoteTab *tab);
b32         note_mc_add_vertical(NoteApp *app, NoteTab *tab, i32 dir);
void        note_mc_set_box_sel(NoteApp *app, NoteTab *tab, i64 ln0, i32 col0, i64 ln1, i32 col1);
void        note_fold_toggle_cur(NoteApp *app, NoteTab *tab);
void        note_fold_all(NoteApp *app, NoteTab *tab, b32 collapse);
b32         note_fold_line_is_hidden(const NoteTab *tab, i64 line);
void        note_fold_reveal_line(NoteTab *tab, i64 line);
void        note_proj_search_open(NoteApp *app);
b32         note_proj_search_poll(NoteApp *app);
void        note_spell_toggle(NoteApp *app);
void        note_spell_add_personal(NoteApp *app, Str word);
void        note_spell_ignore_session(NoteApp *app, Str word);
const u8   *note_spell_dict_zlib(isize *out_zlen, isize *out_raw_len);
const OS_IconImage *note_window_icons(isize *out_count);
Str         note_bundled_changelog(void);
b32         note_links_format_tooltip(NoteApp *app, const NoteTab *tab, Str raw_target, char *out, isize cap);
b32         note_links_open_target(NoteApp *app, NoteTab *tab, Str raw_target);

enum {
    NOTE_SPLIT_ACT_NONE       = 0,
    NOTE_SPLIT_ACT_RESET      = 1,
    NOTE_SPLIT_ACT_DRAG       = 2,
    NOTE_SPLIT_STYLE_SIDE_R   = 0,
    NOTE_SPLIT_STYLE_DOCK_TOP = 1,
    NOTE_SPLIT_STYLE_CENTER_V = 2,
};

static const f32 NOTE_SIDEBAR_DIV_DP     = 5.0f;
static const f32 NOTE_SPLIT_ROUND_HALF   = 0.5f;
static const f64 NOTE_SIDEBAR_DBLCLK_SEC = 0.42;

static inline void note_split_invalidate_view(NoteApp *app, b32 include_split) {
    if (!app) return;
    app->fast_paint.valid = 0;
    NoteTab *at = note_app_active_tab(app);
    if (at) at->max_scroll_valid = 0;
    if (include_split && app->split_active && app->tabs &&
        tab_h_is_valid(app->split_tab) && tab_h_to_idx0(app->split_tab) < app->tab_count) {
        app->tabs[tab_h_to_idx0(app->split_tab)].max_scroll_valid = 0;
    }
}

static inline i32 note_split_bar_step(NoteUi *ui, Rect div_r, i32 mouse_axis, i32 edge_axis,
                                      b32 *io_dragging, i32 *io_grab, f64 *io_last_click_t,
                                      b32 *out_over, b32 *out_committed) {
    const OS_Input *inp = ui->f.inp;
    b32 over = ui->f.allow_input && ui_region_contains(div_r, inp->mouse_x, inp->mouse_y);
    if (out_over) *out_over = over;
    b32 committed = 0;
    b32 reset = 0;
    if (over && inp->btn_pressed[OS_MBTN_LEFT]) {
        if (*io_last_click_t > 0.0 && (ui->now_sec - *io_last_click_t) <= NOTE_SIDEBAR_DBLCLK_SEC) {
            *io_dragging = 0;
            *io_last_click_t = 0.0;
            reset = 1;
            committed = 1;
        } else {
            *io_dragging = 1;
            if (io_grab) *io_grab = mouse_axis - edge_axis;
            *io_last_click_t = ui->now_sec;
        }
        if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
    }
    if (*io_dragging && !inp->btn_down[OS_MBTN_LEFT]) {
        *io_dragging = 0;
        committed = 1;
        if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
    }
    if (out_committed) *out_committed = committed;
    if (reset) return NOTE_SPLIT_ACT_RESET;
    return *io_dragging ? NOTE_SPLIT_ACT_DRAG : NOTE_SPLIT_ACT_NONE;
}

static inline void note_split_bar_draw(NoteUi *ui, Rect div_r, Str bar_label,
                                       b32 hot_div, i32 style) {
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    note_surface_begin(c, NOTE_WT_SPLIT_BAR, bar_label, div_r, UI_WF_ENABLED);
    if (hot_div && ui->f.cursor) {
        *ui->f.cursor = (style == NOTE_SPLIT_STYLE_DOCK_TOP) ? OS_CURSOR_NS : OS_CURSOR_EW;
    }
    Color idle_bg = (style == NOTE_SPLIT_STYLE_CENTER_V) ? th->tab_bg : th->bar_bg;
    draw_rect_fill(c, div_r, hot_div ? th->accent_bg : idle_bg);
    if (!hot_div) {
        if (style == NOTE_SPLIT_STYLE_SIDE_R) {
            draw_rect_fill(c, rect_get_right(div_r, 1), th->bar_border);
        } else if (style == NOTE_SPLIT_STYLE_DOCK_TOP) {
            draw_rect_fill(c, rect_get_top(div_r, 1), th->bar_border);
        } else if (div_r.w >= 2) {
            draw_rect_fill(c, rect_make(div_r.x + div_r.w / 2, div_r.y, 1, div_r.h), th->bar_border);
        }
    }
    note_surface_end(c);
}

static inline b32 note_dock_cut_with_resize_ex(NoteUi *ui, Rect *io_rem, NoteSidebarResize *rs,
                                               Str bar_label, f32 def_dp, f32 min_dp, f32 max_dp,
                                               i32 min_px, i32 min_remain_px, b32 is_bottom,
                                               Rect *out_pane_r, b32 *out_committed) {
    if (out_committed) *out_committed = 0;
    if (!ui || !ui->app || !ui->f.c || !io_rem || !rs || !out_pane_r) return 0;
    NoteApp *app = ui->app;
    const OS_Input *inp = ui->f.inp;
    f32 z = (ui->f.scale > 0.0f) ? ui->f.scale : 1.0f;

    i32 div_sz = ui_sc(z, NOTE_SIDEBAR_DIV_DP, NOTE_SIDEBAR_DIV_MIN);
    i32 span = is_bottom ? io_rem->h : io_rem->w;
    i32 cross = is_bottom ? io_rem->w : io_rem->h;
    i32 max_px = i32_min(ui_sc(z, max_dp, min_px), span - min_remain_px - div_sz);
    if (max_px < min_px || cross <= 0) {
        rs->dragging = 0;
        return 0;
    }

    f32 cur_dp = (rs->width_dp > 0.0f) ? f32_clamp(min_dp, rs->width_dp, max_dp) : def_dp;
    i32 pane_sz = i32_clamp(min_px, ui_sc(z, cur_dp, min_px), max_px);
    i32 bot_y = io_rem->y + io_rem->h;
    Rect div_r = is_bottom
                     ? rect_make(io_rem->x, bot_y - pane_sz - div_sz, io_rem->w, div_sz)
                     : rect_make(io_rem->x + pane_sz, io_rem->y, div_sz, io_rem->h);
    i32 mouse_axis = is_bottom ? inp->mouse_y : inp->mouse_x;
    i32 edge_axis = is_bottom ? (bot_y - pane_sz) : (io_rem->x + pane_sz);

    b32 over_div = 0;
    i32 act = note_split_bar_step(ui, div_r, mouse_axis, edge_axis,
                                  &rs->dragging, &rs->grab_dx, &rs->last_click_t,
                                  &over_div, out_committed);
    if (act == NOTE_SPLIT_ACT_RESET) {
        rs->width_dp = def_dp;
        pane_sz = i32_clamp(min_px, ui_sc(z, def_dp, min_px), max_px);
        note_split_invalidate_view(app, !is_bottom);
    } else if (act == NOTE_SPLIT_ACT_DRAG) {
        i32 raw_sz = is_bottom ? (bot_y - (mouse_axis - rs->grab_dx))
                               : ((mouse_axis - rs->grab_dx) - io_rem->x);
        pane_sz = i32_clamp(min_px, raw_sz, max_px);
        rs->width_dp = f32_clamp(min_dp, (f32)pane_sz / z, max_dp);
        note_split_invalidate_view(app, !is_bottom);
        if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
    }

    *out_pane_r = is_bottom ? rect_cut_bottom(io_rem, pane_sz) : rect_cut_left(io_rem, pane_sz);
    div_r = is_bottom ? rect_cut_bottom(io_rem, div_sz) : rect_cut_left(io_rem, div_sz);
    note_split_bar_draw(ui, div_r, bar_label, (over_div || rs->dragging) ? 1 : 0,
                        is_bottom ? NOTE_SPLIT_STYLE_DOCK_TOP : NOTE_SPLIT_STYLE_SIDE_R);
    return 1;
}

static inline b32 note_sidebar_cut_with_resize(NoteUi *ui, Rect *io_rem, NoteSidebarResize *rs,
                                               Str bar_label, f32 def_dp, f32 min_dp, f32 max_dp,
                                               i32 min_px, i32 min_remain_px,
                                               Rect *out_side_r, b32 *out_committed) {
    return note_dock_cut_with_resize_ex(ui, io_rem, rs, bar_label, def_dp, min_dp, max_dp,
                                        min_px, min_remain_px, 0, out_side_r, out_committed);
}

static inline b32 note_bottom_dock_cut_with_resize(NoteUi *ui, Rect *io_rem, NoteSidebarResize *rs,
                                                   Str bar_label, f32 def_dp, f32 min_dp, f32 max_dp,
                                                   i32 min_px, i32 min_remain_px,
                                                   Rect *out_dock_r, b32 *out_committed) {
    return note_dock_cut_with_resize_ex(ui, io_rem, rs, bar_label, def_dp, min_dp, max_dp,
                                        min_px, min_remain_px, 1, out_dock_r, out_committed);
}

static inline b32 note_ratio_split_h(NoteUi *ui, Rect pane_r, NoteRatioSplit *rs,
                                     Str bar_label, f32 def_ratio, f32 min_ratio, f32 max_ratio,
                                     i32 min_pane_px, Rect *out_left, Rect *out_right,
                                     b32 *out_committed) {
    if (out_committed) *out_committed = 0;
    if (!ui || !ui->app || !ui->f.c || !rs || !out_left || !out_right) return 0;
    NoteApp *app = ui->app;
    const OS_Input *inp = ui->f.inp;
    f32 z = (ui->f.scale > 0.0f) ? ui->f.scale : 1.0f;

    i32 div_w = ui_sc(z, NOTE_SIDEBAR_DIV_DP, NOTE_SIDEBAR_DIV_MIN);
    i32 avail_w = i32_max(2, pane_r.w - div_w);
    i32 min_p = i32_min(min_pane_px, avail_w / 2);
    f32 cur_r = (rs->ratio > 0.0f) ? f32_clamp(min_ratio, rs->ratio, max_ratio) : def_ratio;
    i32 left_w = i32_clamp(min_p, (i32)((f32)avail_w * cur_r + NOTE_SPLIT_ROUND_HALF), i32_max(min_p, avail_w - min_p));
    Rect div_r = rect_make(pane_r.x + left_w, pane_r.y, div_w, pane_r.h);

    b32 did_commit = 0;
    b32 over_div = 0;
    i32 act = note_split_bar_step(ui, div_r, inp->mouse_x, pane_r.x + left_w,
                                  &rs->dragging, 0, &rs->last_click_t,
                                  &over_div, &did_commit);
    if (out_committed) *out_committed = did_commit;
    if (act == NOTE_SPLIT_ACT_RESET) {
        rs->ratio = def_ratio;
        left_w = i32_clamp(min_p, (i32)((f32)avail_w * def_ratio + NOTE_SPLIT_ROUND_HALF), i32_max(min_p, avail_w - min_p));
        note_split_invalidate_view(app, 0);
    } else if (act == NOTE_SPLIT_ACT_DRAG) {
        f32 nr = (f32)(inp->mouse_x - pane_r.x - div_w / 2) / (f32)avail_w;
        rs->ratio = f32_clamp(min_ratio, nr, max_ratio);
        left_w = i32_clamp(min_p, (i32)((f32)avail_w * rs->ratio + NOTE_SPLIT_ROUND_HALF), i32_max(min_p, avail_w - min_p));
        note_split_invalidate_view(app, 0);
        if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
    }

    Rect rem = pane_r;
    *out_left = rect_cut_left(&rem, left_w);
    div_r = rect_cut_left(&rem, div_w);
    *out_right = rem;
    note_split_bar_draw(ui, div_r, bar_label, (over_div || rs->dragging) ? 1 : 0, NOTE_SPLIT_STYLE_CENTER_V);
    return (rs->dragging || did_commit) ? 1 : 0;
}

static inline b32 note_path_has_ext_any(const char *path, const char *const *exts, isize n) {
    if (!path || !path[0] || !exts || n <= 0) return 0;
    Str p = str_from_cstr(path);
    for (isize i = 0; i < n; ++i) {
        if (str_ends_with_nocase(p, str_from_cstr(exts[i]))) return 1;
    }
    return 0;
}

static inline b32 note_path_is_3d_model(const char *path) {
    static const char *const kExts[] = { ".obj", ".glb", ".gltf", ".stl", ".ply" };
    return note_path_has_ext_any(path, kExts, countof(kExts));
}

static inline b32 note_path_is_auto_3d_preview(const char *path) {
    static const char *const kExts[] = { ".glb", ".gltf", ".stl", ".ply" };
    return note_path_has_ext_any(path, kExts, countof(kExts));
}

static inline b32 note_path_is_unity_previewable(const char *path) {
    static const char *const kExts[] = { ".unity", ".prefab", ".mat", ".asset", ".anim", ".controller" };
    return note_path_has_ext_any(path, kExts, countof(kExts));
}

static inline b32 note_tab_supports_visual_preview(const NoteTab *tab) {
    static const char *const kExts[] = { ".svg", ".dot", ".gv", ".mtl" };
    if (!tab || tab->is_diff) return 0;
    if (note_path_is_3d_model(tab->path)) return 1;
    if (tab->doc.is_binary) return 0;
    if (tab->view_id == VIEW_VISUAL_PREVIEW) return 1;
    if (tab->lang == SYN_LANG_DOT || tab->lang == SYN_LANG_OBJ || tab->lang == SYN_LANG_UNITY_YAML) return 1;
    return (note_path_has_ext_any(tab->path, kExts, countof(kExts)) ||
            note_path_is_unity_previewable(tab->path)) ? 1 : 0;
}

static inline Str note_tab_vis_toggle_label(const NoteTab *tab) {
    if (!tab) return STR("Preview");
    if (note_path_is_3d_model(tab->path)) return STR("3D Preview");
    if (tab->lang == SYN_LANG_UNITY_YAML || note_path_is_unity_previewable(tab->path)) {
        if (tab->path[0] && str_ends_with_nocase(str_from_cstr(tab->path), STR(".mat"))) return STR("Material");
        return STR("Inspector");
    }
    return STR("Preview");
}

typedef struct {
    char uri[PATH_CAP];
    i64  cursor;
    i64  top_line;
    u32  view_id;
    b32  has_view_id;
    b32  is_virtual;
    b32  is_scratch;
} NoteTabHistItem;

i32  note_tab_hist_count(const NoteTab *tab, i32 *out_cur_idx);
b32  note_tab_hist_get(const NoteTab *tab, i32 idx, NoteTabHistItem *out);
b32  note_tab_hist_go_idx(NoteApp *app, NoteTab *tab, i32 target_idx);
void note_nav_hist_pop_open(NoteApp *app, i32 dir, b32 from_hold);
void note_nav_hist_pop_free(NoteApp *app);
f64  note_nav_hist_next_due_sec(const NoteApp *app);
b32  note_help_lookup_uri(Str uri, Str *out_title, Str *out_body);
Str  note_view_label_pub(u32 view_id);
b32  note_tab_follow_rename(NoteApp *app, NoteTab *tab);

typedef struct {
    u64 os_rss_bytes;
    u64 os_private_bytes;
    u64 os_shared_bytes;
    u64 os_peak_rss_bytes;
    b32 os_has_split;
    u64 fb_bytes;
    u64 font_atlas_bytes;
    u64 font_atlas_used_bytes;
    i32 font_atlas_buckets;
    u64 core_bytes;
    u64 doc_orig_heap_bytes;
    u64 doc_orig_mmap_bytes;
    u64 doc_edit_bytes;
    u64 undo_bytes;
    u64 table_bytes;
    u64 views_bytes;
    u64 accounted_bytes;
    u64 unaccounted_bytes;
    i32 tab_count;
    i64 total_doc_bytes;
} NoteMemSnapshot;

void note_mem_snapshot(const NoteApp *app, NoteMemSnapshot *out);
void note_mem_format_kv(const NoteMemSnapshot *s, StrBuf *out);
u64  note_vis_and_bin_ram_bytes(const NoteTab *tab);
const NoteDoc *note_html_wy_active_doc(const NoteTab *tab);
i32  note_sqlite_pending_count(const NoteTab *tab);
