#pragma once

/*
 * app/note_widget_reg.h — Official NoteDesk Domain Widget Registry (Pure C11).
 *
 * Enforced by base/base_ui_verify.h + ./nob verify-ui:
 *   - Generic controls MUST use base/base_ui.h.
 *   - Domain-specific interactive widgets & surfaces MUST be registered here.
 */

#include "base/base_ui.h"

enum {
    NOTE_WT_CHROME_BAR    = UI_WT_APP_BASE + 0,
    NOTE_WT_EDITOR_CANVAS = UI_WT_APP_BASE + 1,
    NOTE_WT_POPOVER       = UI_WT_APP_BASE + 2,
    NOTE_WT_TAB           = UI_WT_APP_BASE + 3,
    NOTE_WT_TAB_CLOSE     = UI_WT_APP_BASE + 4,
    NOTE_WT_WIN_BTN       = UI_WT_APP_BASE + 5,
    NOTE_WT_STATUS_BAR    = UI_WT_APP_BASE + 6,
    NOTE_WT_VSCROLLBAR    = UI_WT_APP_BASE + 7,
    NOTE_WT_FORMAT_BAR    = UI_WT_APP_BASE + 8,
    NOTE_WT_RULER         = UI_WT_APP_BASE + 9,
    NOTE_WT_OUTLINE       = UI_WT_APP_BASE + 10,
    NOTE_WT_DOCK_PANEL    = UI_WT_APP_BASE + 11,
    NOTE_WT_HEX_VIEW      = UI_WT_APP_BASE + 12,
    NOTE_WT_SPLIT_BAR     = UI_WT_APP_BASE + 13,
    NOTE_WT_SHEET_BAR     = UI_WT_APP_BASE + 14,
    NOTE_WT_JSON_TREE     = UI_WT_APP_BASE + 15,
    NOTE_WT_MINIMAP       = UI_WT_APP_BASE + 16,
    NOTE_WT_VIS_PREVIEW   = UI_WT_APP_BASE + 17,
    NOTE_WT_RECENT_PIN    = UI_WT_APP_BASE + 18,
};

#if defined(BASE_UI_VERIFY) && BASE_UI_VERIFY

static inline void note_ui_verify_register_app(UiVerify *v) {
    if (!v) return;
    ui_verify_register_origin(v, "app/note_widget_reg.h");
    ui_verify_register_type(v, NOTE_WT_CHROME_BAR,    "chrome_bar",    UI_WK_SURFACE);
    ui_verify_register_type(v, NOTE_WT_EDITOR_CANVAS, "editor_canvas", UI_WK_INTERACTIVE);
    ui_verify_register_type(v, NOTE_WT_POPOVER,       "popover",       UI_WK_SURFACE);
    ui_verify_register_type(v, NOTE_WT_TAB,           "tab",           UI_WK_INTERACTIVE);
    ui_verify_register_type(v, NOTE_WT_TAB_CLOSE,     "tab_close",     UI_WK_INTERACTIVE);
    ui_verify_register_type(v, NOTE_WT_WIN_BTN,       "win_btn",       UI_WK_INTERACTIVE);
    ui_verify_register_type(v, NOTE_WT_STATUS_BAR,    "status_bar",    UI_WK_SURFACE);
    ui_verify_register_type(v, NOTE_WT_VSCROLLBAR,    "vscrollbar",    UI_WK_INTERACTIVE);
    ui_verify_register_type(v, NOTE_WT_FORMAT_BAR,    "format_bar",    UI_WK_SURFACE);
    ui_verify_register_type(v, NOTE_WT_RULER,         "ruler",         UI_WK_INTERACTIVE);
    ui_verify_register_type(v, NOTE_WT_OUTLINE,       "outline",       UI_WK_SURFACE);
    ui_verify_register_type(v, NOTE_WT_DOCK_PANEL,    "dock_panel",    UI_WK_SURFACE);
    ui_verify_register_type(v, NOTE_WT_HEX_VIEW,      "hex_view",      UI_WK_INTERACTIVE);
    ui_verify_register_type(v, NOTE_WT_SPLIT_BAR,     "split_bar",     UI_WK_INTERACTIVE);
    ui_verify_register_type(v, NOTE_WT_SHEET_BAR,     "sheet_bar",     UI_WK_SURFACE);
    ui_verify_register_type(v, NOTE_WT_JSON_TREE,     "json_tree",     UI_WK_INTERACTIVE);
    ui_verify_register_type(v, NOTE_WT_MINIMAP,       "minimap",       UI_WK_INTERACTIVE);
    ui_verify_register_type(v, NOTE_WT_VIS_PREVIEW,   "vis_preview",   UI_WK_INTERACTIVE);
    ui_verify_register_type(v, NOTE_WT_RECENT_PIN,    "recent_pin",    UI_WK_INTERACTIVE);
}

#define NOTE_REG_BEGIN(c, wt, kind, lbl, r, fl, cf, cl) \
    UI_VERIFY_SCOPE_BEGIN((c), (wt), (kind), (lbl), (r), (fl), __FILE__, (cf), (cl))
#define NOTE_REG_END(c) UI_VERIFY_SCOPE_END(c)

#else

static inline void note_ui_verify_register_app(UiVerify *v) { (void)v; }
#define NOTE_REG_BEGIN(c, wt, kind, lbl, r, fl, cf, cl) ((void)0)
#define NOTE_REG_END(c) ((void)0)

#endif

static inline void note_surface_begin_impl(SwCanvas *c, UiWidgetType wt, Str name, Rect r,
                                           UiWidgetFlags fl UI_SRC_PARAMS) {
    (void)c;
    (void)wt;
    (void)name;
    (void)r;
    (void)fl;
    NOTE_REG_BEGIN(c, wt, UI_WK_SURFACE, name, r, fl, ui_f_, ui_l_);
}

static inline void note_surface_end(SwCanvas *c) {
    (void)c;
    NOTE_REG_END(c);
}

static inline b32 note_win_btn_begin_impl(SwCanvas *c, const OS_Input *inp, b32 allow,
                                          Str name, Rect hit_r UI_SRC_PARAMS) {
    NOTE_REG_BEGIN(c, NOTE_WT_WIN_BTN, UI_WK_INTERACTIVE, name, hit_r, UI_WF_ENABLED, ui_f_, ui_l_);
    (void)c;
    (void)name;
    return allow && rect_contains_raw(hit_r, inp->mouse_x, inp->mouse_y);
}

static inline void note_win_btn_end(SwCanvas *c) {
    (void)c;
    NOTE_REG_END(c);
}

static inline b32 note_tab_begin_impl(SwCanvas *c, const OS_Input *inp, b32 allow,
                                      Str label, Rect tr UI_SRC_PARAMS) {
    NOTE_REG_BEGIN(c, NOTE_WT_TAB, UI_WK_INTERACTIVE, label, tr,
                   UI_WF_ENABLED | UI_WF_ALLOW_TEXT_CLIP, ui_f_, ui_l_);
    (void)c;
    (void)label;
    return allow && rect_contains_raw(tr, inp->mouse_x, inp->mouse_y);
}

static inline b32 note_tab_close_hit_impl(SwCanvas *c, const OS_Input *inp, b32 allow,
                                          Rect xr UI_SRC_PARAMS) {
    NOTE_REG_BEGIN(c, NOTE_WT_TAB_CLOSE, UI_WK_INTERACTIVE, STR("x"), xr, UI_WF_ENABLED, ui_f_, ui_l_);
    (void)c;
    return allow && rect_contains_raw(xr, inp->mouse_x, inp->mouse_y);
}

static inline void note_tab_close_end(SwCanvas *c) {
    (void)c;
    NOTE_REG_END(c);
}

static inline void note_tab_end(SwCanvas *c) {
    (void)c;
    NOTE_REG_END(c);
}

static inline b32 note_editor_canvas_begin_impl(SwCanvas *c, const OS_Input *inp, b32 allow,
                                                Rect er UI_SRC_PARAMS) {
    NOTE_REG_BEGIN(c, NOTE_WT_EDITOR_CANVAS, UI_WK_INTERACTIVE, STR("editor"), er,
                   UI_WF_ENABLED | UI_WF_ALLOW_TEXT_CLIP | UI_WF_ALLOW_OVERFLOW, ui_f_, ui_l_);
    (void)c;
    return allow && rect_contains_raw(er, inp->mouse_x, inp->mouse_y);
}

static inline void note_editor_canvas_end(SwCanvas *c) {
    (void)c;
    NOTE_REG_END(c);
}

static inline b32 note_vscrollbar_begin_impl(SwCanvas *c, const OS_Input *inp, b32 allow,
                                             Rect sr UI_SRC_PARAMS) {
    NOTE_REG_BEGIN(c, NOTE_WT_VSCROLLBAR, UI_WK_INTERACTIVE, STR("vbar"), sr, UI_WF_ENABLED, ui_f_, ui_l_);
    (void)c;
    return allow && rect_contains_raw(sr, inp->mouse_x, inp->mouse_y);
}

static inline void note_vscrollbar_end(SwCanvas *c) {
    (void)c;
    NOTE_REG_END(c);
}

static inline b32 note_json_tree_canvas_begin_impl(SwCanvas *c, const OS_Input *inp, b32 allow,
                                                   Rect jr UI_SRC_PARAMS) {
    NOTE_REG_BEGIN(c, NOTE_WT_JSON_TREE, UI_WK_INTERACTIVE, STR("json_tree"), jr,
                   UI_WF_ENABLED | UI_WF_ALLOW_TEXT_CLIP | UI_WF_ALLOW_OVERFLOW, ui_f_, ui_l_);
    (void)c;
    return allow && rect_contains_raw(jr, inp->mouse_x, inp->mouse_y);
}

static inline void note_json_tree_canvas_end(SwCanvas *c) {
    (void)c;
    NOTE_REG_END(c);
}

static inline b32 note_recent_pin_begin_impl(SwCanvas *c, const OS_Input *inp, b32 allow,
                                             Rect pr UI_SRC_PARAMS) {
    NOTE_REG_BEGIN(c, NOTE_WT_RECENT_PIN, UI_WK_INTERACTIVE, STR("pin"), pr, UI_WF_ENABLED, ui_f_, ui_l_);
    (void)c;
    return allow && rect_contains_raw(pr, inp->mouse_x, inp->mouse_y);
}

static inline void note_recent_pin_end(SwCanvas *c) {
    (void)c;
    NOTE_REG_END(c);
}

#if defined(BASE_UI_VERIFY) && BASE_UI_VERIFY
#define note_surface_begin(c, wt, nm, r, fl) \
    note_surface_begin_impl((c), (wt), (nm), (r), (fl), __FILE__, __LINE__)
#define note_win_btn_begin(c, inp, al, nm, r) \
    note_win_btn_begin_impl((c), (inp), (al), (nm), (r), __FILE__, __LINE__)
#define note_tab_begin(c, inp, al, lb, r) \
    note_tab_begin_impl((c), (inp), (al), (lb), (r), __FILE__, __LINE__)
#define note_tab_close_hit(c, inp, al, r) \
    note_tab_close_hit_impl((c), (inp), (al), (r), __FILE__, __LINE__)
#define note_editor_canvas_begin(c, inp, al, r) \
    note_editor_canvas_begin_impl((c), (inp), (al), (r), __FILE__, __LINE__)
#define note_vscrollbar_begin(c, inp, al, r) \
    note_vscrollbar_begin_impl((c), (inp), (al), (r), __FILE__, __LINE__)
#define note_json_tree_canvas_begin(c, inp, al, r) \
    note_json_tree_canvas_begin_impl((c), (inp), (al), (r), __FILE__, __LINE__)
#define note_recent_pin_begin(c, inp, al, r) \
    note_recent_pin_begin_impl((c), (inp), (al), (r), __FILE__, __LINE__)
#else
#define note_surface_begin          note_surface_begin_impl
#define note_win_btn_begin          note_win_btn_begin_impl
#define note_tab_begin              note_tab_begin_impl
#define note_tab_close_hit          note_tab_close_hit_impl
#define note_editor_canvas_begin    note_editor_canvas_begin_impl
#define note_vscrollbar_begin       note_vscrollbar_begin_impl
#define note_json_tree_canvas_begin note_json_tree_canvas_begin_impl
#define note_recent_pin_begin       note_recent_pin_begin_impl
#endif
