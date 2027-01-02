#pragma once

/*
 * app/note_types.h — Core NoteDesk Application Types, Themes, Tabs & State (Pure C11).
 * Zero libc headers, zero OS headers.
 */

#define BASE_TEXT_BLEND_EXTERN
#include "base/base_ui.h"
#include "base/base_updater.h"
#include "app/note_doc.h"
#include "app/note_undo.h"
#include "app/note_wrap.h"
#include "app/note_syntax.h"
#include "app/note_version.h"
#include "gen/tweaks.h"

enum {
    NOTE_MAX_TABS          = 16,
    NOTE_MAX_CLOSED_TABS   = 8,
    NOTE_MAX_RECENT        = 24,
    NOTE_MAX_FILE_PREFS    = 64,
    NOTE_MAX_OVERLAYS      = 256,
    NOTE_OVL_LABEL_CAP     = 256,
    NOTE_OVL_AUTHOR_CAP    = 48,
    NOTE_MAX_KEYBINDS      = 96,
    NOTE_TBL_MAX_COLS      = 128,
    NOTE_TBL_SORT_MAX_BYTES = 16 * 1024 * 1024,
    NOTE_MAX_FONT_FAMILIES = 512,
    NOTE_TITLE_CAP         = 96,
    NOTE_STATUS_CAP        = 192,
    NOTE_TIP_CAP           = 256,
    NOTE_PREVIEW_BUF_CAP   = 640,
    NOTE_UPD_PUBKEY_CAP    = 72,
    NOTE_UPD_NOTICE_CAP    = 192,
    NOTE_FONT_SIZE_MIN     = 9,
    NOTE_FONT_SIZE_DEF     = 15,
    NOTE_FONT_SIZE_MAX     = 40,
    NOTE_TAB_WIDTH_DEF     = 4,
    NOTE_FRAME_ARENA_MB    = 4,
    NOTE_PERM_ARENA_MB     = 1,
};

#define NOTE_DEFAULT_EDITOR_FONT "JetBrains Mono"

typedef u32 ThemeId;
enum {
    THEME_DARK          = 0,
    THEME_LIGHT         = 1,
    THEME_MIDNIGHT      = 2,
    THEME_HIGH_CONTRAST = 3,
    THEME_COUNT         = 4,
};

typedef u32 NoteMarginMode;
enum {
    NOTE_MARGIN_OFF      = 0,
    NOTE_MARGIN_AUTO     = 1,
    NOTE_MARGIN_COMPACT  = 2,
    NOTE_MARGIN_BALANCED = 3,
    NOTE_MARGIN_WIDE     = 4,
    NOTE_MARGIN_CUSTOM   = 5,
    NOTE_MARGIN_COUNT    = 6,
};

typedef struct {
    const char *id;
    const char *label;
    Color bg;
    Color gutter_bg;
    Color gutter_border;
    Color gutter_fg;
    Color gutter_cur_fg;
    Color cur_line_bg;
    Color tab_bg;
    Color bar_bg;
    Color bar_border;
    Color hover_bg;
    Color active_bg;
    Color input_bg;
    Color input_border;
    Color accent_bg;
    Color accent_fg;
    Color text;
    Color muted_text;
    Color caret;
    Color sel_bg;
    Color find_match_bg;
    Color find_cur_bg;
    Color ws_glyph;
    Color danger_fg;
    Color success_fg;
    Color scroll_track;
    Color scroll_thumb;
    Color scroll_thumb_hot;
    Color syn[SYN_KIND_COUNT];
} ThemePalette;

typedef u32 NoteFocusKind;
enum {
    FOCUS_EDITOR      = 0,
    FOCUS_FIND        = 1,
    FOCUS_REPLACE     = 2,
    FOCUS_GOTO        = 3,
    FOCUS_FONT_SEARCH = 4,
    FOCUS_UPDATER_URL    = 5,
    FOCUS_PALETTE        = 6,
    FOCUS_KEYBIND_SEARCH = 7,
    FOCUS_UPDATER_FALLBACK = 8,
    FOCUS_SEARCH_PANEL   = 9,
    FOCUS_LINK_LABEL     = 10,
    FOCUS_LINK_URL       = 11,
    FOCUS_COMMENT        = 12,
    FOCUS_ADDRESS        = 13,
    FOCUS_LANG_SEARCH    = 14,
    FOCUS_SESSION_NAME   = 15,
    FOCUS_CONSOLE        = 16,
};

typedef u32 NotePopoverKind;
enum {
    POP_NONE          = 0,
    POP_SETTINGS      = 1,
    POP_TOOLS         = 2,
    POP_RECENT        = 3,
    POP_LANG          = 4,
    POP_EOL           = 5,
    POP_UPDATER       = 6,
    POP_CONFIRM_CLOSE = 7,
    POP_CONTEXT       = 8,
    POP_INDENT        = 9,
    POP_HELP          = 10,
    POP_PALETTE       = 11,
    POP_KEYBINDS      = 12,
    POP_MENU_FILE     = 13,
    POP_MENU_EDIT     = 14,
    POP_MENU_VIEW     = 15,
    POP_MENU_HELP     = 16,
    POP_CHANGELOG     = 17,
    POP_COMPARE       = 18,
    POP_LINK          = 19,
    POP_COMMENT       = 20,
    POP_HISTORY       = 21,
    POP_PLUGINS       = 22,
    POP_THEME_STUDIO  = 23,
    POP_MODE          = 24,
    POP_ABOUT         = 25,
    POP_EXPORT        = 26,
    POP_FIRST_RUN     = 27,
    POP_SESSIONS      = 28,
    POP_MARGIN        = 29,
    POP_NAV_HIST      = 30, POP_ENCODING = 31, POP_SESSIONS_QUICK = 32,
};
typedef u32 NoteContextKind;
enum {
    CTX_NONE      = 0,
    CTX_EDITOR    = 1,
    CTX_TAB       = 2,
    CTX_TABLE     = 3,
    CTX_OVERLAY   = 4,
    CTX_TABLE_COL = 5,
    CTX_IMAGE     = 6,
};

typedef u16 NoteCodecId;
enum {
    CODEC_ID_RAW_TEXT = 0,
    CODEC_ID_RTF      = 1,
    CODEC_ID_DOCX     = 2,
    CODEC_ID_ODT      = 3,
    CODEC_ID_DOC      = 4,
    CODEC_ID_XLSX     = 5,
    CODEC_ID_ODS      = 6,
    CODEC_ID_EPUB     = 7,
    CODEC_ID_HTML     = 8,
    CODEC_ID_PDF      = 9,
    CODEC_ID_SQLITE   = 10,
    CODEC_ID_MOBI     = 11,
    CODEC_ID_DJVU     = 12,
    CODEC_ID_BIN      = 13,
    CODEC_ID_MAX      = 16,
};

typedef u8 NoteViewId;
enum {
    VIEW_RAW            = 0,
    VIEW_MD_HYBRID      = 1,
    VIEW_WORD           = 2,
    VIEW_TABLE          = 3,
    VIEW_HEX            = 4,
    VIEW_DIFF           = 5,
    VIEW_JSON_TREE      = 6,
    VIEW_HTML_WYSIWYG   = 7,
    VIEW_SQLITE         = 8,
    VIEW_BIN_INFO       = 9,
    VIEW_VISUAL_PREVIEW = 10,
    VIEW_COUNT          = 11,
};

typedef u8 NoteDocMode;
enum {
    NOTE_MODE_PLAIN       = 0,
    NOTE_MODE_CODE        = 1,
    NOTE_MODE_DOCUMENT    = 2,
    NOTE_MODE_MARKDOWN    = 3,
    NOTE_MODE_HTML        = 4,
    NOTE_MODE_SPREADSHEET = 5,
    NOTE_MODE_DATABASE    = 6,
    NOTE_MODE_BINARY      = 7,
    NOTE_MODE_COUNT       = 8,
};

typedef u8 NoteColFmt;
enum {
    COL_FMT_AUTO     = 0,
    COL_FMT_TEXT     = 1,
    COL_FMT_NUMBER   = 2,
    COL_FMT_CURRENCY = 3,
    COL_FMT_PERCENT  = 4,
    COL_FMT_DATE     = 5,
};

typedef u8 NoteColAlign;
enum {
    COL_ALIGN_AUTO   = 0,
    COL_ALIGN_LEFT   = 1,
    COL_ALIGN_CENTER = 2,
    COL_ALIGN_RIGHT  = 3,
};

enum {
    NOTE_ASSET_NAME_CAP  = 128,
    NOTE_ASSET_MIME_CAP  = 48,
    NOTE_SHEET_NAME_CAP  = 64,
    NOTE_SHEET_MAX_COUNT = 64,
};

typedef struct {
    char  name[NOTE_ASSET_NAME_CAP];
    char  mime[NOTE_ASSET_MIME_CAP];
    u8   *bytes;
    isize len;
    u64   content_hash;
} NoteAsset;

typedef struct {
    NoteAsset *items;
    i32        count;
    i32        cap;
    usize      total_bytes;
    void      *orig_pkg_meta;
    void     (*free_pkg_meta)(void *);
} NoteAssetStore;

typedef struct {
    char   name[NOTE_SHEET_NAME_CAP];
    u8    *csv_bytes;
    isize  csv_len;
    i64    cursor;
    i64    scroll_row;
    i32    scroll_x;
    void  *styles;
    void (*free_styles)(void *);
} NoteSheetEntry;
typedef struct {
    NoteSheetEntry *sheets;
    i32             count;
    SheetH          active_sheet;
} NoteSheetBook;
typedef u32 SettingsSubKind;
enum {
    SETTINGS_SUB_NONE        = 0,
    SETTINGS_SUB_THEME       = 1,
    SETTINGS_SUB_FONT        = 2,
    SETTINGS_SUB_FONT_RENDER = 3,
    SETTINGS_SUB_MARGIN      = 4,
    SETTINGS_SUB_CODE_FONT   = 5,
    SETTINGS_SUB_LANG        = 6,
};
typedef u32 PreviewKind;
enum {
    PREVIEW_NONE        = 0,
    PREVIEW_THEME       = 1,
    PREVIEW_FONT        = 2,
    PREVIEW_FONT_RENDER = 3,
    PREVIEW_MARGIN      = 4,
    PREVIEW_CODE_FONT   = 5,
    PREVIEW_LANG        = 6,
};
typedef u32 DragTextState;
enum {
    DRAG_TEXT_IDLE    = 0,
    DRAG_TEXT_PRESSED = 1,
    DRAG_TEXT_ACTIVE  = 2,
};

typedef u32 TabDragState;
enum {
    TAB_DRAG_IDLE    = 0,
    TAB_DRAG_PRESSED = 1,
    TAB_DRAG_ACTIVE  = 2,
};

typedef u32 ConfigSaveState;
enum {
    CFG_SAVE_CLEAN     = 0,
    CFG_SAVE_DEBOUNCED = 1,
    CFG_SAVE_IMMEDIATE = 2,
};

typedef struct {
    char path[PATH_CAP];
    b32  is_scratch;
    i64  cursor;
    i64  top_line;
    b32  md_wysiwyg;
    u8   lang, lang_manual;
} NoteClosedTab;

typedef struct {
    char path[PATH_CAP];
    char label[NOTE_TITLE_CAP];
    b32  is_scratch;
    b32  pinned;
    i64  mtime_sec;
} NoteRecentItem;

typedef struct {
    char path[PATH_CAP];
    i64  mtime_sec;
    i64  size_bytes;
    i64  line_count;
    b32  line_approx;
    b32  is_binary;
    b32  missing;
    b32  loaded;
    char preview[NOTE_PREVIEW_BUF_CAP];
} NoteRecentMeta;

enum {
    FPREF_LANG       = 1u << 0,
    FPREF_WYSIWYG    = 1u << 1,
    FPREF_INDENT     = 1u << 2,
    FPREF_WRAP       = 1u << 3,
    FPREF_WHITESPACE = 1u << 4,
    FPREF_LINE_NUMS  = 1u << 5,
    FPREF_MARGIN     = 1u << 6,
};

typedef struct {
    char           path[PATH_CAP];
    u32            mask;
    SynLang        lang;
    b32            md_wysiwyg;
    b32            use_spaces;
    i32            tab_width;
    b32            word_wrap;
    b32            show_whitespace;
    b32            show_line_numbers;
    NoteMarginMode wide_margin;
} NoteFilePref;

typedef u8 NoteOverlayKind;
enum {
    OVL_INFO = 0,
    OVL_WARN = 1,
    OVL_ERR  = 2,
    OVL_HINT = 3,
};

typedef struct {
    i64             line;
    i64             start_off;
    i64             end_off;
    i32             col_start;
    i32             col_end;
    TabH            tab;
    NoteOverlayKind kind;
    u8              anchored;
    char            label[NOTE_OVL_LABEL_CAP];
    char            author[NOTE_OVL_AUTHOR_CAP];
} NoteOverlay;

typedef struct {
    u32    cmd_id;
    OS_Key key;
    u32    mods;
    b32    unbound;
} NoteKeybindOverride;

typedef struct {
    b32     has_header, selecting, selecting_rows, selecting_cols, editing, editing_in_fx;
    b32     fill_dragging, tab_run_active, sort_desc, dragging_vbar, dragging_hbar;
    i64     cur_row, sel_anchor_row, edit_row, scroll_row, last_click_row, ctx_row, fill_end_row;
    i32     cur_col, sel_anchor_col, edit_col, col_count, layout_fpx, resize_start_x, resize_start_w;
    i32     scroll_x, vbar_grab_y, hbar_grab_x, last_click_col, fill_end_col, tab_start_col;
    TableColH sort_col, ctx_col, resize_col, col_selected;
    b32     hover_add_row, hover_add_col, hover_fill_handle;
    f32     scroll_rem_px;
    f64     last_click_t, fill_click_t;
    u64     layout_gen;
    TextBox edit_box;
    i32     col_widths[NOTE_TBL_MAX_COLS];
    u8      col_manual[NOTE_TBL_MAX_COLS];
    u8      col_fmt[NOTE_TBL_MAX_COLS];
    u8      col_align[NOTE_TBL_MAX_COLS];
    char    formula_hint[NOTE_STATUS_CAP];
    void   *local_styles;
    void  (*free_local_styles)(void *);
} NoteTableState;

typedef struct {
    NoteDoc doc;
    u64     tab_uid;
    b32     is_diff;
    void   *diff_view;
    char    path[PATH_CAP];
    char    display_title[NOTE_TITLE_CAP];
    char    undo_cache_path[PATH_CAP];
    b32     is_scratch;
    b32     scratch_has_file;
    u64     scratch_id;
    f64     scratch_dirty_since;
    i64     disk_mtime_sec;
    b32     disk_changed_warned;
    b32     missing_file;

    SynLang lang;
    b32     lang_manual;
    b32     md_wysiwyg;
    b32     word_mode;
    b32     word_page_layout;
    b32     word_paper_a4;
    f32     word_margin_l_in;
    f32     word_margin_r_in;
    f32     word_first_indent_in;
    b32     hex_mode;
    i64     hex_scroll_row;
    i64     hex_sel_off;
    b32     hex_dragging_vbar;
    i32     hex_vbar_grab_y;
    void   *bookmarks;
    NoteCodecId     codec_id;
    b32             codec_lossy_confirmed;
    NoteAssetStore *assets;
    NoteSheetBook  *sheets;
    NoteViewId      view_id;
    NoteViewId      prev_view_id;
    void           *view_state;

    /* Detected / manual per-file indentation for explicit code files */
    b32     indent_detected;
    b32     indent_manual;
    b32     tab_use_spaces;
    i32     tab_indent_width;

    /* Virtual smooth scrolling state (handles arbitrary multi-million-line files) */
    i64     top_line;
    i32     top_subrow;
    f32     scroll_px_off;
    f32     scroll_rem_px;
    f32     scroll_vel_px;
    i32     scroll_x;
    b32     dragging_vbar;
    i32     vbar_grab_y;
    b32     dragging_hbar;
    i32     hbar_grab_x;
    i32     max_vis_line_px;
    b32     max_scroll_valid;
    u64     max_scroll_gen;
    i64     max_scroll_cur_ln;
    i32     max_scroll_wrap_w;
    i32     max_scroll_view_h;
    i32     max_scroll_fpx;
    i32     max_scroll_tw;
    f32     max_scroll_dpi;
    b32     max_scroll_wrap;
    b32     max_scroll_wy;
    i64     max_scroll_total_lines;
    i64     cached_max_line;
    i32     cached_max_sub;

    /* Mouse text selection, drag-to-move, image drag & visual-line goal state */
    i32           preferred_x_px;
    b32           selecting_text;
    b32           selecting_dragged;
    i32           sel_press_x;
    i32           sel_press_y;
    DragTextState drag_text_state;
    i32           drag_text_start_x;
    i32           drag_text_start_y;
    i64           drag_text_lo;
    i64           drag_text_hi;
    i64           drag_text_drop_off;
    b32           drag_img_pending;
    i32           drag_img_start_x;
    i32           drag_img_start_y;
    char          drag_img_path[PATH_CAP];
    i32     click_count;
    i32     last_click_x;
    i32     last_click_y;
    f64     last_click_t;
    i64             click_anchor_lo;
    i64             click_anchor_hi;
    void           *diff_snaps;
    NoteTableState *table;
    void           *md_tbl_edit;
    void           *md_tbl_cache;
    void           *md_fence_cache;
    void           *syn_cache;
    void           *json_tree;
    void           *sqlite_view;
    void           *bin_view;
    void           *vis_preview;
    void           *v3_ext;
    i32             custom_lang_id;
    NoteDocMode     doc_mode;
    b32             doc_mode_manual;
    void           *nav_hist;
    b32             is_virtual_doc;
    char            virtual_uri[PATH_CAP];
    i64             last_scroll_top_line;
    i32             last_scroll_top_sub;
    i32             last_scroll_px_int;
    u64             sel_stat_gen;
    i64             sel_stat_lo;
    i64             sel_stat_hi;
    char            sel_stat_buf[NOTE_STATUS_CAP];
    u64             brk_cache_gen;
    i64             brk_cache_cur;
    i64             brk_cache_a;
    i64             brk_cache_b;
    b32             brk_cache_has;
} NoteTab;

enum { NOTE_TOAST_OK = 0, NOTE_TOAST_INFO = 1, NOTE_TOAST_ERR = 2 };
typedef struct {
    b32  active;
    u8   kind;
    TabH tab;
    i32  anchor_x;
    i32  anchor_y;
    i32  anchor_h;
    f64  start_sec;
    f64  fade_sec;
    f64  until_sec;
    u64  edit_gen;
    char text[NOTE_TITLE_CAP];
} NoteSaveToast;

typedef u8 NoteAutoScrollMode;
enum {
    NOTE_AUTOSCROLL_IDLE    = 0,
    NOTE_AUTOSCROLL_PRESSED = 1,
    NOTE_AUTOSCROLL_LOCKED  = 2,
};

typedef struct {
    NoteAutoScrollMode mode;
    i32                anchor_x;
    i32                anchor_y;
    b32                dragged;
    TabH               tab;
} NoteAutoScrollState;

typedef struct {
    b32  active;
    i32  anchor_x;
    i32  anchor_y;
    b32  place_below;
    u64  hover_hash;
    f64  hover_since_sec;
    f64  last_shown_sec;
    b32  visible_now;
    char text[NOTE_TIP_CAP];
} HoverTooltip;

typedef struct {
    Rect settings_btn;
    Rect margin_btn;
    Rect tools_btn;
    Rect recent_btn;
    Rect menu_file_btn;
    Rect menu_edit_btn;
    Rect menu_view_btn;
    Rect menu_help_btn;
    Rect lang_btn;
    Rect eol_btn, enc_btn;
    Rect indent_btn;
    Rect updater_btn;
    Rect overlay_prev_btn;
    Rect overlay_next_btn;
    Rect overlay_clear_btn;
    Rect tab_rects[NOTE_MAX_TABS];
    Rect tabs_rect;
    Rect toolbar_rect;
    Rect status_rect;
    Rect editor_rect;
    i32  tabs_h;
    i32  tool_h;
    i32  find_h;
    i32  status_h;
    b32  clicked_chrome_toggle;
    b32  textbox_clicked;
    b32  hit_tooltip;
    b32  autoscroll_swallow;
} ChromeAnchors;

typedef struct {
    b32               valid;
    NotePopoverKind   popover;
    i32               win_w;
    i32               win_h;
    ThemeId           theme_id;
    f32               dpi_scale;
    f32               zoom;
    OS_FontRenderMode font_render_mode;
    b32               focused;
    b32               had_status_msg;
    UpdaterStage      updater_stage;
    b32               had_save_toast;
    Rect              pop_rect;
} NotePopFastPaint;

typedef struct {
    b32             valid;
    i32             win_w;
    i32             win_h;
    i32             active_tab;
    i32             tab_count;
    ThemeId         theme_id;
    f32             dpi_scale;
    f32             zoom;
    i32             editor_font_size;
    NoteMarginMode  wide_margin;
    b32             show_line_numbers;
    b32             code_line_numbers;
    b32             default_wysiwyg;
    b32             show_minimap;
    b32             show_dir_browser;
    b32             format_on_save;
    b32             spell_check;
    b32             first_run_done;
    b32             word_wrap;
    b32             show_whitespace;
    b32             syntax_highlight;
    b32             distraction_free;
    b32             focused;
    b32             mouse_in_window;
    i32             mouse_x;
    i32             mouse_y;
    b32             had_status_msg;
    b32             had_save_toast;
    b32             had_sel;
    b32             doc_dirty;
    b32             scratch_has_file;
    b32             is_binary;
    SynLang         lang;
    NoteEol         eol;
    UpdaterStage    updater_stage;
    i64             total_lines;
    i64             top_line;
    i32             top_subrow;
    i32             scroll_x;
    i64             cur_line;
    i64             cursor;
    u64             edit_gen;
    i32             cur_line_y;
    i32             cur_line_nseg;
    b32             cur_line_has_ml_delim;
    b32             cur_line_syn_clean;
    Rect            text_r;
    i32             base_x;
    i32             wrap_w;
    i32             lh;
    i32             fpx;
    i32             text_dy;
    i32             eff_tab_w;
    b32             eff_use_spaces;
    b32             has_bom;
    OS_FontRenderMode font_render_mode;
    OS_Cursor       last_cursor;
    char            editor_font[OS_FONT_NAME_CAP];
    char            updater_avail_ver[UPD_VER_CAP];
    char            display_title[NOTE_TITLE_CAP];
} NoteFastPaint;

enum { NOTE_MAX_PRESENT_RECTS = 4 };

typedef struct {
    Arena           perm;
    Arena           frame;
    NoteTweaks      tw;

    /* Directories */
    char            config_dir[PATH_CAP];
    char            cache_dir[PATH_CAP];
    char            scratch_dir[PATH_CAP];
    char            last_open_dir[PATH_CAP];

    /* Persistent settings */
    ThemeId         theme_id;
    NoteMarginMode  wide_margin;
    f32             margin_custom_in;
    char            editor_font[OS_FONT_NAME_CAP];
    char            code_font[OS_FONT_NAME_CAP];
    i32             editor_font_size;
    OS_FontRenderMode font_render_mode;
    f32             zoom;
    f32             dpi_scale;
    b32             show_line_numbers;
    b32             code_line_numbers;
    b32             default_wysiwyg;
    b32             show_minimap;
    b32             show_dir_browser;
    b32             format_on_save;
    b32             spell_check;
    b32             first_run_done;
    b32             word_wrap;
    b32             show_whitespace;
    b32             syntax_highlight;
    b32             auto_indent;
    b32             smart_wrap_selection;
    b32             use_spaces;
    i32             tab_width;
    b32             scroll_smooth;
    f32             scroll_speed;
    b32             scroll_override;
    f32             os_scroll_mult;
    b32             classic_menus;
    b32             toolbar_auto_folded;
    i32             menu_sel_idx;
    b32             menu_kb_active;
    i32             menu_prev_mx;
    i32             menu_prev_my;
    b32             menu_prev_valid;
    i32             menu_bar_prev_mx;
    i32             menu_bar_prev_my;
    b32             menu_bar_prev_valid;
    b32             restore_session;
    b32             no_config;
    b32             agent_ipc_enabled;
    OS_WindowPlacement saved_win;
    OS_WindowPlacement loaded_win;
    char            update_url[URL_CAP];
    char            update_fallback_url[URL_CAP];
    char            update_pubkey[NOTE_UPD_PUBKEY_CAP];
    b32             update_auto_check;
    b32             update_auto_checked;
    f64             update_auto_check_at;
    char            update_rollback_notice[NOTE_UPD_NOTICE_CAP];

    /* Live config, preview & UI pinning state */
    ConfigSaveState config_save_state;
    f64             config_save_at;
    i64             config_mtime_sec;
    i64             last_saved_cfg_mtime;
    u64             last_saved_cfg_hash;
    f64             next_config_poll_t;
    b32             config_write_failed;

    PreviewKind     preview_kind;
    ThemeId         preview_orig_theme;
    NoteMarginMode  preview_orig_margin;
    char            preview_orig_font[OS_FONT_NAME_CAP];
    char            preview_orig_code_font[OS_FONT_NAME_CAP];
    OS_FontRenderMode preview_orig_font_render;
    char            font_preview_pending[OS_FONT_NAME_CAP];
    f64             font_preview_due_sec;
    b32             dragging_scroll_slider;

    b32             pop_pinned;
    Rect            pop_pin_rect;
    Rect            pop_sub_pin_rect;
    f32             pop_pin_scale;

    /* Font family list */
    OS_FontFamily  *font_families;
    isize           font_family_count;
    b32             font_families_loaded;
    b32             font_families_loading;
    TextBox         font_search_box;
    ScrollState     font_pop_scroll;

    /* Tabs */
    NoteTab        *tabs;
    i32             tab_count;
    i32             active_tab;
    NoteClosedTab  *closed_tabs;
    i32             closed_tab_count;
    u64             next_scratch_seq;
    u64             next_tab_uid;
    TabDragState    tab_drag_state;
    TabH            dragging_tab;
    i32             drag_tab_start_x;
    TabH            drag_tab_target;

    /* Unsaved close/replace confirmation & async open target */
    TabH            confirm_close_tab;
    b32             confirm_quit_after;
    char            confirm_replace_path[PATH_CAP];
    b32             confirm_replace_scratch;
    b32             pending_open_replace;

    /* Recent files (real + scratch) & cached metadata/hover preview */
    NoteRecentItem  recent[NOTE_MAX_RECENT];
    i32             recent_count;
    ScrollState     recent_pop_scroll;
    NoteRecentMeta *recent_meta;
    b32             recent_meta_dirty;
    RecentH         recent_hover;
    f64             recent_hover_since_sec;
    f64             recent_preview_last_sec;
    Rect            recent_hover_rect;
    Rect            recent_pop_rect;

    /* Top tab hover window preview */
    TabH            tab_hover;
    f64             tab_hover_since_sec;
    f64             tab_preview_last_sec;
    Rect            tab_hover_rect;
    b32             tab_hover_hit_frame;
    b32             prev_focused_state;

    /* Find / Replace / Go To Line */
    b32             find_open;
    b32             replace_open;
    b32             goto_open;
    b32             find_case_sensitive;
    b32             find_whole_word;
    b32             find_regex;
    b32             find_regex_err;
    b32             show_outline;
    ScrollState     outline_scroll;
    b32             show_reveal_codes;
    b32             show_search_panel;
    TextBox         search_panel_box;
    ScrollState     search_panel_scroll;
    void           *macro_state;
    b32             macro_recording;
    b32             show_word_count;
    b32             paint_fmt_active;
    b32             paint_fmt_locked;
    u32             paint_fmt_flags;
    TextBox         link_label_box;
    TextBox         link_url_box;
    TextBox         comment_box;
    ScrollState     history_scroll;
    b32             split_active;
    TabH            split_tab;
    b32             split_focus_right;
    f32             split_ratio;
    b32             split_dragging;
    i64             split_top_line;
    i32             split_top_sub;
    f32             split_scroll_px;
    i32             split_scroll_x;
    i64             split_cursor;
    i64             split_sel_anchor;
    b32             split_has_sel;
    TextBox         find_box;
    TextBox         replace_box;
    TextBox         goto_box;
    i32             find_match_count;
    u64             find_count_gen;
    u64             find_count_tab_uid;
    u64             find_query_hash;
    b32             find_count_capped;
    b32             find_wrap_locked;
    i32             find_wrap_lock_dir;

    /* Popover & Focus */
    NoteFocusKind   focus;
    NotePopoverKind popover;
    SettingsSubKind settings_sub_open;
    ScrollState     lang_pop_scroll;
    TextBox         palette_box;
    ScrollState     palette_scroll;
    i32             pop_kbd_idx;
    NoteContextKind ctx_kind;
    i32             ctx_x;
    i32             ctx_y;
    TabH            ctx_tab;
    OverlayH        ctx_ovl_idx;

    /* Updater */
    UpdaterInfo     updater;
    TextBox         updater_url_box;
    TextBox         updater_fallback_box;
    ScrollState     updater_pop_scroll;
    ScrollState     changelog_scroll;
    ScrollState     sheet_help_scroll;
    b32             help_sheet_tab;
    b32             updater_source_open;

    /* Markdown image cache, Link meta cache, Per-file overrides, Keybindings, Agent overlays & IPC */
    ImgScaleCache       *img_scale_cache;
    void                *md_img_cache;
    void                *link_meta_cache;
    void                *data_layer;
    void                *data_langs;
    void                *plugin_mgr;
    ScrollState          plugins_scroll;
    void                *theme_studio;
    void                *kbd_assign;
    void                *addr_bar;
    void                *plumber;
    void                *task_mgr;
    void                *dir_browser;
    void                *ext_ui;
    void                *a11y;
    void                *v3_app;
    void                *viewstate_cache;
    i32                  ui_lang_idx;
    i32                  preview_orig_lang;
    char                 ui_lang_pref[NOTE_OVL_AUTHOR_CAP];
    b32                  settings_show_diag;
    char                 settings_jump_key[NOTE_TITLE_CAP];
    Rect                 mode_pill_btn;
    Rect                 nav_back_btn;
    Rect                 nav_fwd_btn;
    Rect                 addr_bar_rect;
    char                 custom_theme_id[NOTE_TITLE_CAP];
    NoteFilePref        *file_prefs;
    i32                  file_pref_count;
    NoteKeybindOverride *keybinds;
    i32                  keybind_count;
    u32                  keybind_rec_cmd;
    TextBox              keybind_search_box;
    ScrollState          keybind_scroll;
    NoteOverlay         *overlays;
    i32                  overlay_count;
    OverlayH             overlay_cur;
    void                *agent_ckpts;
    b32                  pending_diff_open;
    i32                  diff_pick_side;
    u64                  diff_pick_tab_uid;
    OS_IpcServer         agent_ipc;
    b32                  agent_ipc_active;
    OS_Input             synth_inp;
    b32                  has_synth_inp;
    b32                  synth_click_release_pending;
    i32                  synth_click_btn;
    i32                  synth_click_x;
    i32                  synth_click_y;
    b32                  has_synth_mouse;
    i32                  synth_mouse_x;
    i32                  synth_mouse_y;
    i32             last_mouse_x;
    i32             last_mouse_y;
    b32             last_mouse_in;
    i32             last_win_w;
    i32             last_win_h;
    i64             last_vis_start_line;
    i64             last_vis_end_line;
    i64             bracket_a_off;
    i64             bracket_b_off;
    b32             has_bracket_match;

    /* Status, Caret Blink, Fullscreen & Deferred Init */
    char            status_msg[NOTE_STATUS_CAP];
    f64             status_until_sec;
    f64             last_time_sec;
    f64             last_render_sec;
    f64             app_start_sec;
    f64             last_user_input_sec;
    f64             last_user_edit_sec;
    f64             caret_blink_epoch;
    b32             caret_visible;
    b32             frame_theme_synced;
    ThemeId         last_frame_theme_id;
    b32             distraction_free;
    b32             deferred_init_done;
    b32             deferred_probe_done;
    f64             deferred_probe_at_sec;
    f64             undo_prune_at_sec;
    HoverTooltip        hover_tooltip;
    NoteSaveToast       save_toast;
    Rect                caret_anchor_rect;
    TabH                caret_anchor_tab;
    b32                 caret_anchor_valid;
    NoteAutoScrollState autoscroll;
    ChromeAnchors       anchors;
    b32             undo_pruned;
    b32             is_secondary_instance;
    OS_InstanceLock instance_lock;
    b32             quit_requested;
    b32             animating;
    b32             immediate_redraw;
    b32             skip_bg_in_render;
    OS_Rect          present_rects[NOTE_MAX_PRESENT_RECTS];
    i32              present_rect_count;
    NoteFastPaint    fast_paint;
    NotePopFastPaint pop_fast_paint;
    void            *sessions_ui;
    char             active_session_name[NOTE_TITLE_CAP];
    f32              tab_wheel_accum;
} NoteApp;
b32 note_tab_reopen_with_encoding(NoteApp *app, NoteTab *tab, NoteEncoding enc);
