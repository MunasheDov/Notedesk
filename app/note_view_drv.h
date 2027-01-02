#pragma once

/*
 * app/note_view_drv.h — Unified Static View Driver Registry (Pure C11).
 *
 * Single source of truth for NoteViewId capabilities, transition guards, and
 * legacy boolean synchronization across Raw, Markdown WYSIWYG, Word Processing,
 * Spreadsheet Table, Hex Viewer, Diff Compare, and JSON Tree views.
 *
 * Included with #define NOTE_VIEW_DRV_IMPL in app/note_chrome.h (via app/note_views.c)
 * to emit the non-static entrypoints declared in app/note_ui.h.
 * Zero libc headers, zero OS headers, Win64 -Wstack-usage=4096 safe.
 */

#include "app/note_ui.h"

static inline b32 note_tab_supports_visual_preview(const NoteTab *tab);

enum {
    VIEW_F_NONE                = 0u,
    VIEW_F_SUPPORTS_FAST_PAINT = 1u << 0,
    VIEW_F_READ_ONLY           = 1u << 1,
    VIEW_F_IS_DOCUMENT         = 1u << 2,
    VIEW_F_HAS_FORMAT_BAR      = 1u << 3,
    VIEW_F_HAS_RULER           = 1u << 4,
    VIEW_F_ALLOWS_FIND         = 1u << 5,
    VIEW_F_ALLOWS_OUTLINE      = 1u << 6,
    VIEW_F_PERSIST_PREF        = 1u << 7,
    VIEW_F_USE_MD_LAYOUT       = 1u << 8,
    VIEW_F_HIDE_SYNTAX_PILLS   = 1u << 9,
    VIEW_F_HIST_VIEW           = 1u << 10,
};

static const f32 NVD_DEF_WORD_MARGIN_IN = 1.0f;

typedef struct {
    NoteViewId  id;
    const char *slug;
    const char *label;
    u32         flags;
    b32       (*can_display)(const NoteTab *tab);
    void      (*on_enter)(NoteApp *app, NoteTab *tab);
    void      (*on_leave)(NoteApp *app, NoteTab *tab);
} NoteViewDriver;

/* ---- Per-View Capability Predicates & Lifecycle Callbacks ---- */

static b32 nvd_raw_can_display(const NoteTab *tab) {
    return (tab && !tab->is_diff) ? 1 : 0;
}

static void nvd_raw_on_enter(NoteApp *app, NoteTab *tab) {
    (void)app;
    if (!tab) return;
    tab->hex_mode = 0;
    tab->word_mode = 0;
    tab->md_wysiwyg = 0;
}

static b32 nvd_md_can_display(const NoteTab *tab) {
    return (tab && !tab->is_diff && !tab->doc.is_binary &&
            tab->lang == SYN_LANG_MARKDOWN) ? 1 : 0;
}

static void nvd_md_on_enter(NoteApp *app, NoteTab *tab) {
    (void)app;
    if (!tab) return;
    tab->hex_mode = 0;
    tab->word_mode = 0;
    tab->md_wysiwyg = 1;
}

static void nvd_md_on_leave(NoteApp *app, NoteTab *tab) {
    (void)app;
    if (!tab) return;
    note_tab_free_md_tbl_edit(tab);
}

static b32 nvd_word_can_display(const NoteTab *tab) {
    return (tab && !tab->is_diff && !tab->doc.is_binary) ? 1 : 0;
}

static void nvd_word_on_enter(NoteApp *app, NoteTab *tab) {
    (void)app;
    if (!tab) return;
    tab->hex_mode = 0;
    tab->word_mode = 1;
    tab->md_wysiwyg = 1;
    if (tab->lang == SYN_LANG_PLAIN) {
        tab->lang = SYN_LANG_MARKDOWN;
        tab->lang_manual = 1;
        tab->custom_lang_id = 0;
        note_tab_free_syn_cache(tab);
    }
    if (tab->word_margin_l_in <= 0.0f) tab->word_margin_l_in = NVD_DEF_WORD_MARGIN_IN;
    if (tab->word_margin_r_in <= 0.0f) tab->word_margin_r_in = NVD_DEF_WORD_MARGIN_IN;
    tab->word_page_layout = 1;
}

static void nvd_word_on_leave(NoteApp *app, NoteTab *tab) {
    (void)app;
    if (!tab) return;
    tab->word_mode = 0;
    note_tab_free_md_tbl_edit(tab);
}

static b32 nvd_table_can_display(const NoteTab *tab) {
    if (!tab || tab->is_diff || tab->doc.is_binary) return 0;
    return (syn_lang_is_table(tab->lang) || tab->sheets != 0) ? 1 : 0;
}

static void nvd_table_on_enter(NoteApp *app, NoteTab *tab) {
    (void)app;
    if (!tab) return;
    tab->hex_mode = 0;
    tab->word_mode = 0;
    tab->md_wysiwyg = 1;
    (void)note_tab_ensure_table_state(tab);
}

static void nvd_table_on_leave(NoteApp *app, NoteTab *tab) {
    (void)app;
    if (!tab || !tab->table) return;
    if (tab->table->editing) {
        tab->table->editing = 0;
        textbox_clear(&tab->table->edit_box);
    }
    tab->table->col_selected = table_col_h_nil();
}

static b32 nvd_hex_can_display(const NoteTab *tab) {
    return (tab && !tab->is_diff) ? 1 : 0;
}

static void nvd_hex_on_enter(NoteApp *app, NoteTab *tab) {
    (void)app;
    if (!tab) return;
    tab->hex_mode = 1;
    tab->word_mode = 0;
}

static void nvd_hex_on_leave(NoteApp *app, NoteTab *tab) {
    (void)app;
    if (!tab) return;
    tab->hex_mode = 0;
}

static b32 nvd_diff_can_display(const NoteTab *tab) {
    return (tab && tab->is_diff) ? 1 : 0;
}

static void nvd_diff_on_enter(NoteApp *app, NoteTab *tab) {
    (void)app;
    if (!tab) return;
    tab->hex_mode = 0;
    tab->word_mode = 0;
    tab->md_wysiwyg = 0;
}

static b32 nvd_json_tree_can_display(const NoteTab *tab) {
    return (tab && !tab->is_diff && !tab->doc.is_binary &&
            tab->lang == SYN_LANG_JSON) ? 1 : 0;
}

static void nvd_json_tree_on_enter(NoteApp *app, NoteTab *tab) {
    (void)app;
    if (!tab) return;
    tab->hex_mode = 0;
    tab->word_mode = 0;
    tab->md_wysiwyg = 0;
}

static b32 nvd_html_wy_can_display(const NoteTab *tab) {
    return (tab && !tab->is_diff && !tab->doc.is_binary &&
            (tab->lang == SYN_LANG_HTML || tab->codec_id == CODEC_ID_HTML)) ? 1 : 0;
}

static void nvd_html_wy_on_enter(NoteApp *app, NoteTab *tab) {
    (void)app;
    if (!tab) return;
    tab->hex_mode = 0;
    tab->word_mode = 0;
    tab->md_wysiwyg = 1;
}

static b32 nvd_sqlite_can_display(const NoteTab *tab) {
    return (tab && !tab->is_diff) ? 1 : 0;
}

static void nvd_sqlite_on_enter(NoteApp *app, NoteTab *tab) {
    (void)app;
    if (!tab) return;
    tab->hex_mode = 0;
    tab->word_mode = 0;
    tab->md_wysiwyg = 0;
}

static b32 nvd_bin_info_can_display(const NoteTab *tab) {
    return (tab && !tab->is_diff &&
            (tab->doc.is_binary || tab->codec_id == CODEC_ID_BIN)) ? 1 : 0;
}

static void nvd_bin_info_on_enter(NoteApp *app, NoteTab *tab) {
    (void)app;
    if (!tab) return;
    tab->hex_mode = 0;
    tab->word_mode = 0;
    tab->md_wysiwyg = 0;
}

static b32 nvd_vis_preview_can_display(const NoteTab *tab) {
    return note_tab_supports_visual_preview(tab);
}

static void nvd_vis_preview_on_enter(NoteApp *app, NoteTab *tab) {
    (void)app;
    if (!tab) return;
    tab->hex_mode = 0;
    tab->word_mode = 0;
    tab->md_wysiwyg = 0;
}

/* ---- Static View Driver Table ---- */

static void nvd_vis_preview_on_leave(NoteApp *app, NoteTab *tab) {
    (void)app;
    note_tab_trim_vis_preview(tab);
}

static const NoteViewDriver kNoteViewDrivers[VIEW_COUNT] = {
    [VIEW_RAW] = {
        .id          = VIEW_RAW,
        .slug        = "raw",
        .label       = "Raw Text",
        .flags       = VIEW_F_SUPPORTS_FAST_PAINT | VIEW_F_ALLOWS_FIND | VIEW_F_ALLOWS_OUTLINE,
        .can_display = nvd_raw_can_display,
        .on_enter    = nvd_raw_on_enter,
        .on_leave    = 0,
    },
    [VIEW_MD_HYBRID] = {
        .id          = VIEW_MD_HYBRID,
        .slug        = "md_hybrid",
        .label       = "Markdown WYSIWYG",
        .flags       = VIEW_F_IS_DOCUMENT | VIEW_F_ALLOWS_FIND | VIEW_F_ALLOWS_OUTLINE |
                       VIEW_F_PERSIST_PREF | VIEW_F_USE_MD_LAYOUT,
        .can_display = nvd_md_can_display,
        .on_enter    = nvd_md_on_enter,
        .on_leave    = nvd_md_on_leave,
    },
    [VIEW_WORD] = {
        .id          = VIEW_WORD,
        .slug        = "word",
        .label       = "Word Processing",
        .flags       = VIEW_F_IS_DOCUMENT | VIEW_F_HAS_FORMAT_BAR | VIEW_F_HAS_RULER |
                       VIEW_F_ALLOWS_FIND | VIEW_F_ALLOWS_OUTLINE | VIEW_F_USE_MD_LAYOUT |
                       VIEW_F_HIDE_SYNTAX_PILLS,
        .can_display = nvd_word_can_display,
        .on_enter    = nvd_word_on_enter,
        .on_leave    = nvd_word_on_leave,
    },
    [VIEW_TABLE] = {
        .id          = VIEW_TABLE,
        .slug        = "table",
        .label       = "Spreadsheet Table",
        .flags       = VIEW_F_ALLOWS_FIND | VIEW_F_PERSIST_PREF | VIEW_F_HIDE_SYNTAX_PILLS,
        .can_display = nvd_table_can_display,
        .on_enter    = nvd_table_on_enter,
        .on_leave    = nvd_table_on_leave,
    },
    [VIEW_HEX] = {
        .id          = VIEW_HEX,
        .slug        = "hex",
        .label       = "Hex Viewer",
        .flags       = VIEW_F_READ_ONLY | VIEW_F_HIDE_SYNTAX_PILLS | VIEW_F_HIST_VIEW,
        .can_display = nvd_hex_can_display,
        .on_enter    = nvd_hex_on_enter,
        .on_leave    = nvd_hex_on_leave,
    },
    [VIEW_DIFF] = {
        .id          = VIEW_DIFF,
        .slug        = "diff",
        .label       = "Diff Compare",
        .flags       = VIEW_F_READ_ONLY | VIEW_F_HIDE_SYNTAX_PILLS,
        .can_display = nvd_diff_can_display,
        .on_enter    = nvd_diff_on_enter,
        .on_leave    = 0,
    },
    [VIEW_JSON_TREE] = {
        .id          = VIEW_JSON_TREE,
        .slug        = "json_tree",
        .label       = "JSON Tree",
        .flags       = VIEW_F_ALLOWS_FIND | VIEW_F_ALLOWS_OUTLINE,
        .can_display = nvd_json_tree_can_display,
        .on_enter    = nvd_json_tree_on_enter,
        .on_leave    = 0,
    },
    [VIEW_HTML_WYSIWYG] = {
        .id          = VIEW_HTML_WYSIWYG,
        .slug        = "html_wysiwyg",
        .label       = "HTML WYSIWYG",
        .flags       = VIEW_F_READ_ONLY | VIEW_F_IS_DOCUMENT | VIEW_F_ALLOWS_FIND | VIEW_F_ALLOWS_OUTLINE |
                       VIEW_F_PERSIST_PREF,
        .can_display = nvd_html_wy_can_display,
        .on_enter    = nvd_html_wy_on_enter,
        .on_leave    = 0,
    },
    [VIEW_SQLITE] = {
        .id          = VIEW_SQLITE,
        .slug        = "sqlite",
        .label       = "SQLite Database",
        .flags       = VIEW_F_READ_ONLY | VIEW_F_HIDE_SYNTAX_PILLS | VIEW_F_HIST_VIEW,
        .can_display = nvd_sqlite_can_display,
        .on_enter    = nvd_sqlite_on_enter,
        .on_leave    = 0,
    },
    [VIEW_BIN_INFO] = {
        .id          = VIEW_BIN_INFO,
        .slug        = "binary",
        .label       = "Binary Inspector",
        .flags       = VIEW_F_READ_ONLY | VIEW_F_HIDE_SYNTAX_PILLS | VIEW_F_HIST_VIEW,
        .can_display = nvd_bin_info_can_display,
        .on_enter    = nvd_bin_info_on_enter,
        .on_leave    = 0,
    },
    [VIEW_VISUAL_PREVIEW] = {
        .id          = VIEW_VISUAL_PREVIEW,
        .slug        = "preview",
        .label       = "Visual Preview",
        .flags       = VIEW_F_ALLOWS_FIND | VIEW_F_ALLOWS_OUTLINE | VIEW_F_PERSIST_PREF | VIEW_F_HIST_VIEW,
        .can_display = nvd_vis_preview_can_display,
        .on_enter    = nvd_vis_preview_on_enter,
        .on_leave    = nvd_vis_preview_on_leave,
    },
};

/* ---- Inline Registry Query Helpers ---- */

static inline const NoteViewDriver *note_view_driver(NoteViewId id) {
    return (id < VIEW_COUNT) ? &kNoteViewDrivers[id] : &kNoteViewDrivers[VIEW_RAW];
}

static inline u32 note_view_flags(NoteViewId id) {
    return note_view_driver(id)->flags;
}

static inline b32 note_view_has_flag(NoteViewId id, u32 flag) {
    return ((note_view_flags(id) & flag) != 0u) ? 1 : 0;
}

static inline b32 note_view_transition_is_hist(NoteViewId a, NoteViewId b) {
    return (a != b && (note_view_has_flag(a, VIEW_F_HIST_VIEW) ||
                       note_view_has_flag(b, VIEW_F_HIST_VIEW))) ? 1 : 0;
}

static inline const char *note_view_label(NoteViewId id) {
    return note_view_driver(id)->label;
}

static inline b32 note_tab_can_view(const NoteTab *tab, NoteViewId id) {
    if (!tab || id >= VIEW_COUNT) return 0;
    const NoteViewDriver *drv = &kNoteViewDrivers[id];
    return (drv->can_display && drv->can_display(tab)) ? 1 : 0;
}

static inline NoteViewId note_tab_derive_view_id(const NoteTab *tab) {
    if (!tab) return VIEW_RAW;
    if (tab->is_diff) return VIEW_DIFF;
    if (tab->hex_mode) return VIEW_HEX;
    if (tab->word_mode && !tab->doc.is_binary) return VIEW_WORD;
    if (!tab->doc.is_binary && tab->md_wysiwyg &&
        (syn_lang_is_table(tab->lang) || tab->sheets != 0)) {
        return VIEW_TABLE;
    }
    if (!tab->doc.is_binary && tab->md_wysiwyg && tab->lang == SYN_LANG_MARKDOWN) {
        return VIEW_MD_HYBRID;
    }
    if (tab->view_id == VIEW_JSON_TREE && !tab->doc.is_binary &&
        tab->lang == SYN_LANG_JSON) {
        return VIEW_JSON_TREE;
    }
    if (!tab->doc.is_binary && tab->md_wysiwyg && nvd_html_wy_can_display(tab)) {
        return VIEW_HTML_WYSIWYG;
    }
    if (tab->view_id == VIEW_SQLITE && !tab->is_diff) {
        return VIEW_SQLITE;
    }
    if (tab->view_id == VIEW_BIN_INFO && nvd_bin_info_can_display(tab)) {
        return VIEW_BIN_INFO;
    }
    if (tab->view_id == VIEW_VISUAL_PREVIEW && nvd_vis_preview_can_display(tab)) {
        return VIEW_VISUAL_PREVIEW;
    }
    return VIEW_RAW;
}

/* ---- Exported Implementation (compiled once via app/note_chrome.h) ---- */

#ifdef NOTE_VIEW_DRV_IMPL

const char *note_view_slug(NoteViewId id) {
    return note_view_driver(id)->slug;
}

void note_tab_sync_view_id(NoteTab *tab) {
    if (!tab) return;
    NoteViewId derived = note_tab_derive_view_id(tab);
    if (tab->doc.is_binary && tab->md_wysiwyg &&
        (syn_lang_is_table(tab->lang) || tab->lang == SYN_LANG_MARKDOWN || tab->lang == SYN_LANG_HTML)) {
        tab->md_wysiwyg = 0;
    }
    tab->view_id = derived;
}

static const char *nvd_reject_reason(const NoteTab *tab, NoteViewId next_id) {
    if (next_id == VIEW_TABLE) {
        return (tab && tab->doc.is_binary)
                   ? "Table view unavailable for binary file"
                   : "Table view requires a CSV, TSV, log, or spreadsheet file";
    }
    if (next_id == VIEW_MD_HYBRID) {
        return (tab && tab->doc.is_binary)
                   ? "Markdown WYSIWYG unavailable for binary file"
                   : "Markdown WYSIWYG requires a Markdown file";
    }
    if (next_id == VIEW_WORD) return "Word Processing mode unavailable for binary or diff tab";
    if (next_id == VIEW_JSON_TREE) return "JSON Tree view requires a non-binary JSON file";
    if (next_id == VIEW_HTML_WYSIWYG) return "HTML WYSIWYG requires an HTML file";
    if (next_id == VIEW_SQLITE) return "SQLite view requires a non-diff tab";
    if (next_id == VIEW_BIN_INFO) return "Binary Inspector requires a binary file";
    if (next_id == VIEW_VISUAL_PREVIEW) {
        return "Visual Preview requires an SVG, DOT, OBJ, MTL, GLB, GLTF, STL, or PLY file";
    }
    if (next_id == VIEW_DIFF) return "Diff view requires an active comparison tab";
    return "View mode unavailable for current tab";
}

b32 note_tab_set_view(NoteApp *app, NoteTab *tab, NoteViewId next_id) {
    if (!tab || next_id >= VIEW_COUNT) return 0;
    note_tab_sync_view_id(tab);

    const NoteViewDriver *next_drv = &kNoteViewDrivers[next_id];
    if (!next_drv->can_display || !next_drv->can_display(tab)) {
        if (app) note_app_set_status(app, nvd_reject_reason(tab, next_id));
        return 0;
    }

    NoteViewId cur_id = tab->view_id;
    if (cur_id != next_id) {
        const NoteAppV3State *v3 = note_app_v3_get(app);
        if (app && (!v3 || !v3->hist_suppress_view)) {
            note_tab_hist_record_view(tab, (u32)cur_id, (u32)next_id);
        }
        const NoteViewDriver *prev_drv = note_view_driver(cur_id);
        if (prev_drv->on_leave) prev_drv->on_leave(app, tab);
        tab->prev_view_id = cur_id;
        tab->view_id = next_id;
    }
    if (next_drv->on_enter) next_drv->on_enter(app, tab);

    tab->max_scroll_valid = 0;
    if (app) {
        app->fast_paint.valid = 0;
        app->pop_fast_paint.valid = 0;
    }
    return 1;
}

#endif
