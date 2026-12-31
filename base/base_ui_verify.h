#pragma once

/*
 * Reusable Hierarchical Widget-Tree + Per-Pixel G-Buffer UI Verifier (Pure C11, Zero Libc).
 *
 * - Compiles to ZERO overhead unless BASE_UI_VERIFY is defined to 1.
 * - Tracks a true parent-child widget tree + per-pixel G-buffer (widget ID, layer, provenance,
 *   overdraw count) directly from SwCanvas draw calls and widget scopes.
 * - Enforces widget unification: catches handrolled ad-hoc widgets (UNOFFICIAL_WIDGET) and
 *   unregistered widget sites (UNREGISTERED_WIDGET_SITE), plus ILLEGAL_OVERLAP, HIDDEN_WIDGET,
 *   VIEWPORT_OVERFLOW, TEXT_OVERFLOW, CORRUPT_TEXT, EXCESSIVE_OVERDRAW, and STACK_IMBALANCE.
 * - Define BASE_UI_VERIFY_IMPLEMENTATION in exactly one translation unit (e.g. verify_ui.c or test_core.c).
 */

#include "base/base_os.h"

/* ---- Public Types & Constants (always visible so call sites compile uniformly) ---- */

typedef u8 UiVerifyLayer;
enum {
    UI_LAYER_BG      = 0,
    UI_LAYER_CONTENT = 1,
    UI_LAYER_CHROME  = 2,
    UI_LAYER_OVERLAY = 3,
    UI_LAYER_POPOVER = 4,
    UI_LAYER_TOOLTIP = 5,
    UI_LAYER_MAX     = 31,
};

typedef u8 UiWidgetKind;
enum {
    UI_WK_SURFACE     = 0, /* Container/panel/bar/card surface (children do not overlap parent) */
    UI_WK_INTERACTIVE = 1, /* Clickable/focusable widget (siblings on same layer must not overlap) */
    UI_WK_DECORATIVE  = 2, /* Non-interactive label/badge/decoration */
};

typedef u8 UiWidgetFlags;
enum {
    UI_WF_NONE            = 0,
    UI_WF_ALLOW_OVERFLOW  = 1u << 0, /* Allowed to extend outside viewport (scrolled items) */
    UI_WF_ALLOW_TEXT_CLIP = 1u << 1, /* Allowed to clip text horizontally (textboxes, tabs) */
    UI_WF_CLIPPED         = 1u << 2, /* Set automatically when active clip intersected widget */
    UI_WF_ENABLED         = 1u << 3,
    UI_WF_HOVERED         = 1u << 4,
    UI_WF_FOCUSED         = 1u << 5,
    UI_WF_EXACT_HIT_OK    = 1u << 6, /* Internal: allows nested sub-hits */
};

typedef u8 UiPixClass;
enum {
    UI_PCLS_EMPTY      = 0,
    UI_PCLS_WIDGET     = 1, /* Official interactive widget pixel */
    UI_PCLS_SURFACE    = 2, /* Official container/surface pixel */
    UI_PCLS_DECO       = 3, /* Official decorative pixel */
    UI_PCLS_UNOFFICIAL = 4, /* Unowned or handrolled ad-hoc pixel */
};

typedef u8 UiViolCode;
enum {
    UI_VIOL_NONE = 0,
    UI_VIOL_UNOFFICIAL_WIDGET,
    UI_VIOL_UNREGISTERED_SITE,
    UI_VIOL_ILLEGAL_OVERLAP,
    UI_VIOL_HIDDEN_WIDGET,
    UI_VIOL_VIEWPORT_OVERFLOW,
    UI_VIOL_TEXT_OVERFLOW,
    UI_VIOL_CORRUPT_TEXT,
    UI_VIOL_EXCESSIVE_OVERDRAW,
    UI_VIOL_STACK_IMBALANCE,
    UI_VIOL_BOUNDS_EXCEEDED,
};

/* Built-in kit widget type IDs (app-specific widget types start at UI_WT_APP_BASE) */
typedef u16 UiWidgetType;
enum {
    UI_WT_NONE          = 0,
    UI_WT_SURFACE       = 1,
    UI_WT_BUTTON        = 2,
    UI_WT_ICON_BUTTON   = 3,
    UI_WT_TOGGLE_BUTTON = 4,
    UI_WT_SEG_BUTTON    = 5,
    UI_WT_LINK          = 6,
    UI_WT_TEXTBOX       = 7,
    UI_WT_CHECKBOX      = 8,
    UI_WT_SLIDER        = 9,
    UI_WT_SCROLLBAR     = 10,
    UI_WT_MENU_LIST     = 11,
    UI_WT_MENU_ROW      = 12,
    UI_WT_LIST_ROW      = 13,
    UI_WT_APP_BASE      = 32,
};

struct UiVerify;
typedef struct UiVerify UiVerify;

#if defined(BASE_UI_VERIFY) && BASE_UI_VERIFY

#include "base/base_png.h"

enum {
    UIV_MAX_WIDGETS      = 3072,
    UIV_MAX_SCOPE_DEPTH  = 32,
    UIV_MAX_RAW_HITS     = 512,
    UIV_MAX_VIOLATIONS   = 128,
    UIV_MAX_ORIGINS      = 16,
    UIV_MAX_TYPES        = 64,
    UIV_ID_CAP           = 48,
    UIV_DETAIL_CAP       = 160,
    UIV_MAX_DIM          = 4096,
    UIV_OVERLAP_MIN_PX   = 16,
    UIV_HIDDEN_MIN_PX    = 16,
    UIV_OVERFLOW_TOL_PX  = 4,
    UIV_TEXT_TOL_PX      = 2,
    UIV_DEF_MAX_OVERDRAW = 20,
    UIV_PCLS_SHIFT       = 29,
    UIV_LAYER_SHIFT      = 24,
    UIV_SLOT_SHIFT       = 12,
    UIV_PCLS_MASK        = 0x7u,
    UIV_LAYER_MASK       = 0x1Fu,
    UIV_SLOT_MASK        = 0xFFFu,
    UIV_SEQ_MASK         = 0xFFFu,
    UIV_UTF8_MAX_CHECK   = 65536,
    UIV_LABEL_TRUNC      = 32,
    UIV_RAWHIT_DEDUP_WIN = 16,
    UIV_UTF8_ASCII_END   = 0x80u,
    UIV_UTF8_2B_MIN      = 0xC2u,
    UIV_UTF8_2B_MAX      = 0xDFu,
    UIV_UTF8_3B_MIN      = 0xE0u,
    UIV_UTF8_3B_MAX      = 0xEFu,
    UIV_UTF8_3B_E0_MIN   = 0xA0u,
    UIV_UTF8_3B_SURR     = 0xEDu,
    UIV_UTF8_3B_LEN      = 3,
    UIV_UTF8_4B_MIN      = 0xF0u,
    UIV_UTF8_4B_MAX      = 0xF4u,
    UIV_UTF8_4B_F0_MIN   = 0x90u,
    UIV_UTF8_4B_LEN      = 4,
    UIV_UTF8_BYTE3_OFF   = 3,
};

typedef struct {
    i32 x, y, w, h;
} UiVRect;

typedef struct {
    char          id[UIV_ID_CAP];
    u64           id_hash;
    UiWidgetType  type_id;
    UiWidgetKind  kind;
    UiVerifyLayer layer;
    UiWidgetFlags flags;
    i32           parent_idx; /* 0 = root; 1..node_count = parent slot */
    UiVRect       rect;
    UiVRect       clipped_rect;
    const char   *src_file;
    i32           src_line;
    i32           expected_px;
    i32           visible_px;
    i32           self_px;
    i32           overlap_px;
    i32           overlap_other;
    i32           occl_same_px;
    i32           occl_same_by;
    i32           occl_high_px;
    i32           text_overflow_px;
    i32           clip_depth_at_open;
    b32           unregistered_site;
} UiWidgetNode;

typedef struct {
    UiVRect       rect;
    UiVerifyLayer layer;
    const char   *src_file;
    i32           src_line;
    b32           matched_widget;
} UiRawHit;

typedef struct {
    i32           frame;
    UiViolCode    code;
    UiVerifyLayer layer;
    i32           pixels;
    UiVRect       bbox;
    const char   *src_file;
    i32           src_line;
    char          widget_id[UIV_ID_CAP];
    char          other_id[UIV_ID_CAP];
    char          detail[UIV_DETAIL_CAP];
} UiViolation;

typedef struct {
    UiWidgetType type_id;
    const char  *name;
    UiWidgetKind default_kind;
} UiWidgetTypeSpec;

typedef struct {
    i32           slot;
    UiWidgetKind  kind;
    UiVerifyLayer prev_layer;
} UiVerifyScope;

struct UiVerify {
    /* Configuration */
    i32              max_overdraw;
    b32              strict_unofficial;
    b32              strict_text_overflow;
    b32              strict_viewport_overflow;
    const char      *official_origins[UIV_MAX_ORIGINS];
    i32              origin_count;
    UiWidgetTypeSpec types[UIV_MAX_TYPES];
    i32              type_count;

    /* Per-frame geometry & G-buffer */
    i32              w;
    i32              h;
    i32              gbuf_cap_px;
    u32             *id_buf;
    u8              *overdraw_buf;
    i32              mouse_x;
    i32              mouse_y;
    b32              has_mouse;

    /* Live frame stacks & tables */
    UiVerifyLayer    cur_layer;
    UiVerifyScope    scope_stack[UIV_MAX_SCOPE_DEPTH];
    i32              scope_depth;
    i32              cur_interactive_slot;
    i32              cur_surface_slot;
    i32              draw_seq;
    i32              clip_push_count;
    i32              clip_pop_count;

    UiWidgetNode    *nodes;       /* 1-based [1..node_count], slot 0 unused */
    i32              node_count;
    b32              node_overflow;

    UiRawHit        *raw_hits;
    i32              raw_hit_count;
    b32              raw_hit_overflow;

    /* Unofficial pixel tracking per frame */
    i32              unofficial_px;
    UiVRect          unofficial_bbox;
    const char      *unofficial_first_file;
    i32              unofficial_first_line;

    /* Ancestor query 1-entry hot cache */
    i32              anc_cache_a;
    i32              anc_cache_b;
    b32              anc_cache_res;

    /* Frame + cumulative diagnostics */
    UiViolation     *violations;
    i32              violation_count; /* Stored in violations[] for current frame */
    i32              frame_violations;
    i32              frames_checked;
    i32              total_widgets_seen;
    i32              total_violations;
    i32              max_overdraw_seen;
    i32              last_frame_max_overdraw;
    i32              last_max_od_x;
    i32              last_max_od_y;
};

extern UiVerify *g_ui_verify_active;

/* ---- Internal Helpers ---- */

static inline const char *ui_viol_code_name(UiViolCode code) {
    switch (code) {
        case UI_VIOL_UNOFFICIAL_WIDGET:  return "UNOFFICIAL_WIDGET";
        case UI_VIOL_UNREGISTERED_SITE:  return "UNREGISTERED_WIDGET_SITE";
        case UI_VIOL_ILLEGAL_OVERLAP:    return "ILLEGAL_OVERLAP";
        case UI_VIOL_HIDDEN_WIDGET:      return "HIDDEN_WIDGET";
        case UI_VIOL_VIEWPORT_OVERFLOW:  return "VIEWPORT_OVERFLOW";
        case UI_VIOL_TEXT_OVERFLOW:      return "TEXT_OVERFLOW";
        case UI_VIOL_CORRUPT_TEXT:       return "CORRUPT_TEXT";
        case UI_VIOL_EXCESSIVE_OVERDRAW: return "EXCESSIVE_OVERDRAW";
        case UI_VIOL_STACK_IMBALANCE:    return "STACK_IMBALANCE";
        case UI_VIOL_BOUNDS_EXCEEDED:    return "BOUNDS_EXCEEDED";
        default:                         return "NONE";
    }
}

static inline const char *ui_layer_name(UiVerifyLayer ly) {
    switch (ly) {
        case UI_LAYER_BG:      return "BG";
        case UI_LAYER_CONTENT: return "CONTENT";
        case UI_LAYER_CHROME:  return "CHROME";
        case UI_LAYER_OVERLAY: return "OVERLAY";
        case UI_LAYER_POPOVER: return "POPOVER";
        case UI_LAYER_TOOLTIP: return "TOOLTIP";
        default:               return "CUSTOM";
    }
}

static inline const char *ui_kind_name(UiWidgetKind k) {
    switch (k) {
        case UI_WK_SURFACE:     return "SURF";
        case UI_WK_INTERACTIVE: return "CTRL";
        case UI_WK_DECORATIVE:  return "DECO";
        default:                return "?";
    }
}

static inline b32 uiv_path_ends_with(const char *path, const char *suffix) {
    if (!path || !suffix) return 0;
    isize plen = cstr_len(path);
    isize slen = cstr_len(suffix);
    if (slen <= 0 || plen < slen) return 0;
    for (isize i = 0; i < slen; ++i) {
        char a = path[plen - slen + i];
        char b = suffix[i];
        if (a == '\\') a = '/';
        if (b == '\\') b = '/';
        if (a != b) return 0;
    }
    if (plen > slen) {
        char prev = path[plen - slen - 1];
        if (prev != '/' && prev != '\\') return 0;
    }
    return 1;
}

static inline b32 ui_verify_is_official_origin(const UiVerify *v, const char *file) {
    if (!v || !file || !file[0]) return 0;
    for (i32 i = 0; i < v->origin_count; ++i) {
        if (uiv_path_ends_with(file, v->official_origins[i])) return 1;
    }
    return 0;
}

static inline void ui_verify_register_origin(UiVerify *v, const char *file_suffix) {
    if (!v || !file_suffix || !file_suffix[0]) return;
    for (i32 i = 0; i < v->origin_count; ++i) {
        if (cstr_eq(v->official_origins[i], file_suffix)) return;
    }
    if (v->origin_count < UIV_MAX_ORIGINS) {
        v->official_origins[v->origin_count++] = file_suffix;
    }
}

static inline void ui_verify_register_type(UiVerify *v, UiWidgetType type_id,
                                           const char *name, UiWidgetKind default_kind) {
    if (!v || type_id == UI_WT_NONE || !name) return;
    for (i32 i = 0; i < v->type_count; ++i) {
        if (v->types[i].type_id == type_id) {
            v->types[i].name = name;
            v->types[i].default_kind = default_kind;
            return;
        }
    }
    if (v->type_count < UIV_MAX_TYPES) {
        UiWidgetTypeSpec sp = { type_id, name, default_kind };
        v->types[v->type_count++] = sp;
    }
}

static inline const char *ui_verify_type_name(const UiVerify *v, UiWidgetType type_id) {
    if (!v) return "widget";
    for (i32 i = 0; i < v->type_count; ++i) {
        if (v->types[i].type_id == type_id) return v->types[i].name;
    }
    return "widget";
}

static inline void ui_verify_register_kit_defaults(UiVerify *v) {
    ui_verify_register_origin(v, "base/base_ui.h");
    ui_verify_register_origin(v, "base/base_ui_verify.h");
    ui_verify_register_type(v, UI_WT_SURFACE,       "surface",    UI_WK_SURFACE);
    ui_verify_register_type(v, UI_WT_BUTTON,        "btn",        UI_WK_INTERACTIVE);
    ui_verify_register_type(v, UI_WT_ICON_BUTTON,   "icon_btn",   UI_WK_INTERACTIVE);
    ui_verify_register_type(v, UI_WT_TOGGLE_BUTTON, "toggle_btn", UI_WK_INTERACTIVE);
    ui_verify_register_type(v, UI_WT_SEG_BUTTON,    "seg_btn",    UI_WK_INTERACTIVE);
    ui_verify_register_type(v, UI_WT_LINK,          "link",       UI_WK_INTERACTIVE);
    ui_verify_register_type(v, UI_WT_TEXTBOX,       "textbox",    UI_WK_INTERACTIVE);
    ui_verify_register_type(v, UI_WT_CHECKBOX,      "checkbox",   UI_WK_INTERACTIVE);
    ui_verify_register_type(v, UI_WT_SLIDER,        "slider",     UI_WK_INTERACTIVE);
    ui_verify_register_type(v, UI_WT_SCROLLBAR,     "scrollbar",  UI_WK_INTERACTIVE);
    ui_verify_register_type(v, UI_WT_MENU_LIST,     "menu_list",  UI_WK_SURFACE);
    ui_verify_register_type(v, UI_WT_MENU_ROW,      "menu_row",   UI_WK_INTERACTIVE);
    ui_verify_register_type(v, UI_WT_LIST_ROW,      "list_row",   UI_WK_INTERACTIVE);
}

static inline UiVerify *ui_verify_create(void) {
    UiVerify *v = (UiVerify *)os_mem_calloc(1, sizeof(UiVerify));
    if (!v) return 0;
    v->max_overdraw = UIV_DEF_MAX_OVERDRAW;
    v->strict_unofficial = 1;
    v->strict_text_overflow = 1;
    v->strict_viewport_overflow = 1;
    v->nodes = (UiWidgetNode *)os_mem_calloc((usize)(UIV_MAX_WIDGETS + 1), sizeof(UiWidgetNode));
    v->raw_hits = (UiRawHit *)os_mem_calloc((usize)UIV_MAX_RAW_HITS, sizeof(UiRawHit));
    v->violations = (UiViolation *)os_mem_calloc((usize)UIV_MAX_VIOLATIONS, sizeof(UiViolation));
    if (!v->nodes || !v->raw_hits || !v->violations) {
        os_mem_free(v->nodes);
        os_mem_free(v->raw_hits);
        os_mem_free(v->violations);
        os_mem_free(v);
        return 0;
    }
    ui_verify_register_kit_defaults(v);
    return v;
}

static inline void ui_verify_destroy(UiVerify *v) {
    if (!v) return;
    if (g_ui_verify_active == v) g_ui_verify_active = 0;
    os_mem_free(v->id_buf);
    os_mem_free(v->overdraw_buf);
    os_mem_free(v->nodes);
    os_mem_free(v->raw_hits);
    os_mem_free(v->violations);
    os_mem_free(v);
}

static inline void ui_verify_push_viol(UiVerify *v, UiViolCode code, UiVerifyLayer ly,
                                       i32 pixels, UiVRect bbox, const char *file, i32 line,
                                       const char *wid, const char *other, const char *detail) {
    if (!v) return;
    v->frame_violations++;
    if (v->violation_count >= UIV_MAX_VIOLATIONS) return;
    UiViolation *vl = &v->violations[v->violation_count++];
    mem_zero(vl, sizeof(*vl));
    vl->frame = v->frames_checked + 1;
    vl->code = code;
    vl->layer = ly;
    vl->pixels = pixels;
    vl->bbox = bbox;
    vl->src_file = file ? file : "-";
    vl->src_line = line;
    cstr_copy_cstr(vl->widget_id, (isize)sizeof(vl->widget_id), (wid && wid[0]) ? wid : "-");
    cstr_copy_cstr(vl->other_id, (isize)sizeof(vl->other_id), (other && other[0]) ? other : "-");
    cstr_copy_cstr(vl->detail, (isize)sizeof(vl->detail), detail ? detail : "");
}

static inline b32 ui_verify_ensure_gbuf(UiVerify *v, i32 w, i32 h) {
    if (!v || w <= 0 || h <= 0 || w > UIV_MAX_DIM || h > UIV_MAX_DIM) return 0;
    i32 need = w * h;
    if (need > v->gbuf_cap_px) {
        os_mem_free(v->id_buf);
        os_mem_free(v->overdraw_buf);
        v->id_buf = (u32 *)os_mem_alloc((usize)need * sizeof(u32));
        v->overdraw_buf = (u8 *)os_mem_alloc((usize)need);
        if (!v->id_buf || !v->overdraw_buf) {
            os_mem_free(v->id_buf);
            os_mem_free(v->overdraw_buf);
            v->id_buf = 0;
            v->overdraw_buf = 0;
            v->gbuf_cap_px = 0;
            return 0;
        }
        v->gbuf_cap_px = need;
    }
    v->w = w;
    v->h = h;
    mem_zero(v->id_buf, (usize)need * sizeof(u32));
    mem_zero(v->overdraw_buf, (usize)need);
    return 1;
}

static inline b32 ui_verify_begin_frame(UiVerify *v, i32 w, i32 h, i32 mouse_x, i32 mouse_y, b32 has_mouse) {
    if (!v) return 0;
    if (!ui_verify_ensure_gbuf(v, w, h)) return 0;
    v->mouse_x = mouse_x;
    v->mouse_y = mouse_y;
    v->has_mouse = has_mouse;
    v->cur_layer = UI_LAYER_BG;
    v->scope_depth = 0;
    v->cur_interactive_slot = 0;
    v->cur_surface_slot = 0;
    v->draw_seq = 0;
    v->clip_push_count = 0;
    v->clip_pop_count = 0;
    v->node_count = 0;
    v->node_overflow = 0;
    v->raw_hit_count = 0;
    v->raw_hit_overflow = 0;
    v->unofficial_px = 0;
    mem_zero(&v->unofficial_bbox, sizeof(v->unofficial_bbox));
    v->unofficial_first_file = 0;
    v->unofficial_first_line = 0;
    v->anc_cache_a = -1;
    v->anc_cache_b = -1;
    v->anc_cache_res = 0;
    v->violation_count = 0;
    v->frame_violations = 0;
    v->last_frame_max_overdraw = 0;
    v->last_max_od_x = 0;
    v->last_max_od_y = 0;
    g_ui_verify_active = v;
    return 1;
}

static inline void ui_verify_set_layer(UiVerify *v, UiVerifyLayer ly) {
    if (!v) return;
    v->cur_layer = (ly <= UI_LAYER_MAX) ? ly : UI_LAYER_MAX;
}

/* Returns 1 if `anc` is an ancestor of `desc` (or equal) in the widget tree. */
static inline b32 ui_verify_is_ancestor(UiVerify *v, i32 anc, i32 desc) {
    if (anc == desc) return 1;
    if (anc <= 0 || desc <= 0 || anc > v->node_count || desc > v->node_count) return 0;
    if (v->anc_cache_a == anc && v->anc_cache_b == desc) return v->anc_cache_res;
    i32 cur = v->nodes[desc].parent_idx;
    b32 found = 0;
    for (i32 step = 0; step < UIV_MAX_SCOPE_DEPTH && cur > 0 && cur <= v->node_count; ++step) {
        if (cur == anc) {
            found = 1;
            break;
        }
        cur = v->nodes[cur].parent_idx;
    }
    v->anc_cache_a = anc;
    v->anc_cache_b = desc;
    v->anc_cache_res = found;
    return found;
}

static inline b32 ui_verify_related(UiVerify *v, i32 a, i32 b) {
    return ui_verify_is_ancestor(v, a, b) || ui_verify_is_ancestor(v, b, a);
}

static inline UiVRect uiv_rect_clip(UiVRect a, UiVRect b) {
    i32 x0 = i32_max(a.x, b.x);
    i32 y0 = i32_max(a.y, b.y);
    i32 x1 = i32_min(a.x + i32_max(0, a.w), b.x + i32_max(0, b.w));
    i32 y1 = i32_min(a.y + i32_max(0, a.h), b.y + i32_max(0, b.h));
    UiVRect out = { x0, y0, i32_max(0, x1 - x0), i32_max(0, y1 - y0) };
    return out;
}

static inline i32 ui_verify_scope_begin(UiVerify *v, UiWidgetType type_id, UiWidgetKind kind,
                                        Str label, UiVRect rect, UiVRect active_clip, i32 clip_depth,
                                        UiWidgetFlags flags, const char *origin_file,
                                        const char *caller_file, i32 caller_line) {
    if (!v) return 0;
    if (v->scope_depth >= UIV_MAX_SCOPE_DEPTH) {
        ui_verify_push_viol(v, UI_VIOL_BOUNDS_EXCEEDED, v->cur_layer, 0, rect,
                            caller_file, caller_line, "-", "-",
                            "Widget scope nesting depth exceeded UIV_MAX_SCOPE_DEPTH");
        return 0;
    }
    if (v->node_count >= UIV_MAX_WIDGETS) {
        if (!v->node_overflow) {
            v->node_overflow = 1;
            ui_verify_push_viol(v, UI_VIOL_BOUNDS_EXCEEDED, v->cur_layer, 0, rect,
                                caller_file, caller_line, "-", "-",
                                "Widget table capacity exceeded UIV_MAX_WIDGETS");
        }
        return 0;
    }

    i32 parent = (v->scope_depth > 0) ? v->scope_stack[v->scope_depth - 1].slot : 0;
    i32 slot = ++v->node_count;
    UiWidgetNode *nd = &v->nodes[slot];
    mem_zero(nd, sizeof(*nd));

    const char *tname = ui_verify_type_name(v, type_id);
    if (label.len > 0) {
        cstr_fmt(nd->id, (isize)sizeof(nd->id), "%s:%.*s", tname, (i32)isize_min(label.len, UIV_LABEL_TRUNC), label.cdata);
    } else {
        cstr_fmt(nd->id, (isize)sizeof(nd->id), "%s#%d", tname, slot);
    }
    nd->id_hash = hash64_bytes(nd->id, cstr_len(nd->id));
    nd->type_id = type_id;
    nd->kind = kind;
    nd->layer = v->cur_layer;
    nd->flags = flags;
    nd->parent_idx = parent;
    nd->rect = rect;
    nd->clip_depth_at_open = clip_depth;
    UiVRect vp = { 0, 0, v->w, v->h };
    UiVRect eff_clip = uiv_rect_clip(active_clip, vp);
    nd->clipped_rect = uiv_rect_clip(rect, eff_clip);
    if (nd->clipped_rect.x != rect.x || nd->clipped_rect.y != rect.y ||
        nd->clipped_rect.w != rect.w || nd->clipped_rect.h != rect.h) {
        nd->flags |= UI_WF_CLIPPED;
    }
    nd->expected_px = nd->clipped_rect.w * nd->clipped_rect.h;
    nd->src_file = caller_file ? caller_file : origin_file;
    nd->src_line = caller_line;

    if (v->strict_unofficial && !ui_verify_is_official_origin(v, origin_file)) {
        nd->unregistered_site = 1;
        ui_verify_push_viol(v, UI_VIOL_UNREGISTERED_SITE, v->cur_layer, 0, rect,
                            origin_file, caller_line, nd->id, "-",
                            "Widget declared outside official widget modules; use base/base_ui.h or register in app widget module");
    }

    UiVerifyScope sc = { slot, kind, v->cur_layer };
    v->scope_stack[v->scope_depth++] = sc;
    if (kind == UI_WK_INTERACTIVE) v->cur_interactive_slot = slot;
    else if (kind == UI_WK_SURFACE) v->cur_surface_slot = slot;
    return slot;
}

static inline void ui_verify_scope_end(UiVerify *v) {
    if (!v) return;
    if (v->scope_depth <= 0) {
        UiVRect zr = { 0, 0, 0, 0 };
        ui_verify_push_viol(v, UI_VIOL_STACK_IMBALANCE, v->cur_layer, 0, zr,
                            0, 0, "-", "-", "ui_verify_scope_end called with empty scope stack");
        return;
    }
    v->scope_depth--;
    v->cur_interactive_slot = 0;
    v->cur_surface_slot = 0;
    for (i32 i = v->scope_depth - 1; i >= 0; --i) {
        if (v->cur_interactive_slot == 0 && v->scope_stack[i].kind == UI_WK_INTERACTIVE) {
            v->cur_interactive_slot = v->scope_stack[i].slot;
        }
        if (v->cur_surface_slot == 0 && v->scope_stack[i].kind == UI_WK_SURFACE) {
            v->cur_surface_slot = v->scope_stack[i].slot;
        }
    }
}

static inline void ui_verify_note_raw_hit(UiVerify *v, UiVRect r, i32 px, i32 py,
                                          const char *file, i32 line) {
    if (!v || !v->has_mouse) return;
    if (px != v->mouse_x || py != v->mouse_y) return;
    if (r.w <= 0 || r.h <= 0) return;
    /* Inside an active interactive widget or official widget implementation file -> valid! */
    if (v->cur_interactive_slot > 0) return;
    if (ui_verify_is_official_origin(v, file)) return;

    /* Deduplicate identical file:line:rect within the same frame */
    for (i32 i = v->raw_hit_count - 1; i >= 0 && i >= v->raw_hit_count - UIV_RAWHIT_DEDUP_WIN; --i) {
        const UiRawHit *h = &v->raw_hits[i];
        if (h->src_line == line && h->src_file == file &&
            h->rect.x == r.x && h->rect.y == r.y && h->rect.w == r.w && h->rect.h == r.h) {
            return;
        }
    }
    if (v->raw_hit_count >= UIV_MAX_RAW_HITS) {
        if (!v->raw_hit_overflow) {
            v->raw_hit_overflow = 1;
            ui_verify_push_viol(v, UI_VIOL_BOUNDS_EXCEEDED, v->cur_layer, 0, r,
                                file, line, "-", "-", "Raw hit probe table exceeded UIV_MAX_RAW_HITS");
        }
        return;
    }
    UiRawHit *h = &v->raw_hits[v->raw_hit_count++];
    h->rect = r;
    h->layer = v->cur_layer;
    h->src_file = file;
    h->src_line = line;
    h->matched_widget = 0;
}

static inline void ui_verify_stamp_box(UiVerify *v, UiVRect cr, const char *file, i32 line) {
    if (!v || !v->id_buf || !v->overdraw_buf || cr.w <= 0 || cr.h <= 0) return;
    UiVRect vp = { 0, 0, v->w, v->h };
    UiVRect b = uiv_rect_clip(cr, vp);
    if (b.w <= 0 || b.h <= 0) return;

    i32 slot = (v->scope_depth > 0) ? v->scope_stack[v->scope_depth - 1].slot : 0;
    UiPixClass pcls = UI_PCLS_UNOFFICIAL;
    if (slot > 0 && slot <= v->node_count) {
        UiWidgetKind k = v->nodes[slot].kind;
        if (k == UI_WK_INTERACTIVE) pcls = UI_PCLS_WIDGET;
        else if (k == UI_WK_SURFACE) pcls = UI_PCLS_SURFACE;
        else pcls = UI_PCLS_DECO;
    }

    if (pcls == UI_PCLS_UNOFFICIAL && v->cur_layer != UI_LAYER_BG) {
        i32 area = b.w * b.h;
        if (v->unofficial_px == 0) {
            v->unofficial_bbox = b;
            v->unofficial_first_file = file;
            v->unofficial_first_line = line;
        } else {
            i32 x0 = i32_min(v->unofficial_bbox.x, b.x);
            i32 y0 = i32_min(v->unofficial_bbox.y, b.y);
            i32 x1 = i32_max(v->unofficial_bbox.x + v->unofficial_bbox.w, b.x + b.w);
            i32 y1 = i32_max(v->unofficial_bbox.y + v->unofficial_bbox.h, b.y + b.h);
            v->unofficial_bbox = (UiVRect){ x0, y0, x1 - x0, y1 - y0 };
        }
        v->unofficial_px += area;
    } else if (pcls == UI_PCLS_UNOFFICIAL && v->cur_layer == UI_LAYER_BG) {
        pcls = UI_PCLS_SURFACE;
    }

    u32 seq = (u32)(v->draw_seq++ & (i32)UIV_SEQ_MASK);
    u32 ly = (u32)(v->cur_layer & UIV_LAYER_MASK);
    u32 packed = ((u32)pcls << UIV_PCLS_SHIFT) | (ly << UIV_LAYER_SHIFT) |
                 (((u32)slot & UIV_SLOT_MASK) << UIV_SLOT_SHIFT) | seq;

    i32 x0 = b.x;
    i32 x1 = b.x + b.w;
    i32 y0 = b.y;
    i32 y1 = b.y + b.h;
    i32 stride = v->w;

    for (i32 y = y0; y < y1; ++y) {
        usize row_off = (usize)y * (usize)stride;
        u32 *id_row = v->id_buf + row_off;
        u8  *od_row = v->overdraw_buf + row_off;
        for (i32 x = x0; x < x1; ++x) {
            u8 od = od_row[x];
            if (od < RGBA_MAX) od_row[x] = (u8)(od + 1u);

            u32 prev = id_row[x];
            if (prev != 0u) {
                UiPixClass prev_cls = (UiPixClass)((prev >> UIV_PCLS_SHIFT) & UIV_PCLS_MASK);
                u32 prev_ly = (prev >> UIV_LAYER_SHIFT) & UIV_LAYER_MASK;
                i32 prev_slot = (i32)((prev >> UIV_SLOT_SHIFT) & UIV_SLOT_MASK);

                if (prev_slot > 0 && prev_slot <= v->node_count && prev_slot != slot) {
                    if (!ui_verify_related(v, prev_slot, slot)) {
                        if (pcls == UI_PCLS_WIDGET && prev_cls == UI_PCLS_WIDGET && prev_ly == ly && slot > 0) {
                            UiWidgetNode *cn = &v->nodes[slot];
                            cn->overlap_px++;
                            if (cn->overlap_other == 0) cn->overlap_other = prev_slot;
                        }
                        UiWidgetNode *pn = &v->nodes[prev_slot];
                        if (ly > prev_ly) {
                            pn->occl_high_px++;
                        } else if (ly == prev_ly && pcls != UI_PCLS_DECO) {
                            pn->occl_same_px++;
                            if (pn->occl_same_by == 0 && slot > 0) pn->occl_same_by = slot;
                        }
                    }
                }
            }
            id_row[x] = packed;
        }
    }
}

static inline b32 ui_verify_check_utf8(Str text) {
    isize n = isize_min(text.len, (isize)UIV_UTF8_MAX_CHECK);
    isize i = 0;
    while (i < n) {
        u8 b0 = text.data[i];
        if (b0 == 0u) return 0;
        if (b0 < ASCII_SPACE) {
            if (b0 != '\t' && b0 != '\n' && b0 != '\r') return 0;
            i++;
            continue;
        }
        if (b0 == ASCII_DEL) return 0;
        if (b0 < UIV_UTF8_ASCII_END) {
            i++;
            continue;
        }
        if (b0 >= UIV_UTF8_2B_MIN && b0 <= UIV_UTF8_2B_MAX) {
            if (i + 1 >= n) return 0;
            u8 b1 = text.data[i + 1];
            if ((b1 & UTF8_CONT_MASK) != UTF8_CONT_TAG) return 0;
            i += 2;
            continue;
        }
        if (b0 >= UIV_UTF8_3B_MIN && b0 <= UIV_UTF8_3B_MAX) {
            if (i + 2 >= n) return 0;
            u8 b1 = text.data[i + 1];
            u8 b2 = text.data[i + 2];
            if ((b1 & UTF8_CONT_MASK) != UTF8_CONT_TAG || (b2 & UTF8_CONT_MASK) != UTF8_CONT_TAG) return 0;
            if (b0 == UIV_UTF8_3B_MIN && b1 < UIV_UTF8_3B_E0_MIN) return 0;
            if (b0 == UIV_UTF8_3B_SURR && b1 >= UIV_UTF8_3B_E0_MIN) return 0;
            i += UIV_UTF8_3B_LEN;
            continue;
        }
        if (b0 >= UIV_UTF8_4B_MIN && b0 <= UIV_UTF8_4B_MAX) {
            if (i + UIV_UTF8_BYTE3_OFF >= n) return 0;
            u8 b1 = text.data[i + 1];
            u8 b2 = text.data[i + 2];
            u8 b3 = text.data[i + UIV_UTF8_BYTE3_OFF];
            if ((b1 & UTF8_CONT_MASK) != UTF8_CONT_TAG ||
                (b2 & UTF8_CONT_MASK) != UTF8_CONT_TAG ||
                (b3 & UTF8_CONT_MASK) != UTF8_CONT_TAG) {
                return 0;
            }
            if (b0 == UIV_UTF8_4B_MIN && b1 < UIV_UTF8_4B_F0_MIN) return 0;
            if (b0 == UIV_UTF8_4B_MAX && b1 >= UIV_UTF8_4B_F0_MIN) return 0;
            i += UIV_UTF8_4B_LEN;
            continue;
        }
        return 0;
    }
    return 1;
}

static inline void ui_verify_stamp_text(UiVerify *v, UiVRect text_r, UiVRect active_clip, Str text,
                                        const char *file, i32 line) {
    if (!v || text.len <= 0) return;
    if (!ui_verify_check_utf8(text)) {
        const char *wid = (v->scope_depth > 0 && v->scope_stack[v->scope_depth - 1].slot > 0)
            ? v->nodes[v->scope_stack[v->scope_depth - 1].slot].id : "-";
        ui_verify_push_viol(v, UI_VIOL_CORRUPT_TEXT, v->cur_layer, 0, text_r, file, line, wid, "-",
                            "Text contains invalid UTF-8, NUL, or stray control byte");
    }

    if (v->strict_text_overflow && v->cur_interactive_slot > 0 && v->cur_interactive_slot <= v->node_count) {
        UiWidgetNode *nd = &v->nodes[v->cur_interactive_slot];
        if (!(nd->flags & UI_WF_ALLOW_TEXT_CLIP) && nd->rect.w > 0) {
            i32 over_r = (text_r.x + text_r.w) - (nd->rect.x + nd->rect.w);
            i32 over_l = nd->rect.x - text_r.x;
            i32 over = i32_max(over_r, over_l);
            if (over > UIV_TEXT_TOL_PX && over > nd->text_overflow_px) {
                nd->text_overflow_px = over;
            }
        }
    }

    UiVRect cr = uiv_rect_clip(text_r, active_clip);
    ui_verify_stamp_box(v, cr, file, line);
}

static inline i32 ui_verify_end_frame(UiVerify *v) {
    if (!v) return 0;
    g_ui_verify_active = 0;
    v->frames_checked++;
    v->total_widgets_seen += v->node_count;

    if (v->scope_depth != 0) {
        UiVRect zr = { 0, 0, 0, 0 };
        ui_verify_push_viol(v, UI_VIOL_STACK_IMBALANCE, v->cur_layer, v->scope_depth, zr,
                            0, 0, "-", "-", "Unclosed widget scope(s) at end of frame");
    }
    if (v->clip_push_count != v->clip_pop_count) {
        UiVRect zr = { 0, 0, 0, 0 };
        ui_verify_push_viol(v, UI_VIOL_STACK_IMBALANCE, v->cur_layer,
                            i32_abs(v->clip_push_count - v->clip_pop_count), zr,
                            0, 0, "-", "-", "Unbalanced canvas_push_clip / canvas_pop_clip at end of frame");
    }

    /* 1. Scan G-buffer to count surviving visible pixels and peak overdraw */
    i32 max_od = 0;
    i32 max_od_x = 0;
    i32 max_od_y = 0;
    for (i32 y = 0; y < v->h; ++y) {
        usize row_off = (usize)y * (usize)v->w;
        const u32 *id_row = v->id_buf + row_off;
        const u8  *od_row = v->overdraw_buf + row_off;
        for (i32 x = 0; x < v->w; ++x) {
            i32 od = (i32)od_row[x];
            if (od > max_od) {
                max_od = od;
                max_od_x = x;
                max_od_y = y;
            }
            u32 pv = id_row[x];
            i32 slot = (i32)((pv >> UIV_SLOT_SHIFT) & UIV_SLOT_MASK);
            if (slot > 0 && slot <= v->node_count) {
                v->nodes[slot].self_px++;
                v->nodes[slot].visible_px++;
            }
        }
    }

    /* Propagate child visible pixels upward so parent widgets count children's pixels */
    for (i32 i = v->node_count; i >= 1; --i) {
        i32 p = v->nodes[i].parent_idx;
        if (p > 0 && p < i) {
            v->nodes[p].visible_px += v->nodes[i].visible_px;
        }
    }

    v->last_frame_max_overdraw = max_od;
    v->last_max_od_x = max_od_x;
    v->last_max_od_y = max_od_y;
    if (max_od > v->max_overdraw_seen) v->max_overdraw_seen = max_od;

    /* 2. Check unofficial pixels & raw hit probes */
    if (v->strict_unofficial) {
        if (v->unofficial_px > 0) {
            ui_verify_push_viol(v, UI_VIOL_UNOFFICIAL_WIDGET, UI_LAYER_CONTENT, v->unofficial_px,
                                v->unofficial_bbox, v->unofficial_first_file, v->unofficial_first_line,
                                "-", "-",
                                "Pixels painted outside any registered widget or surface; use base/base_ui.h or a registered widget");
        }
        for (i32 i = 0; i < v->raw_hit_count; ++i) {
            const UiRawHit *rh = &v->raw_hits[i];
            i32 area = rh->rect.w * rh->rect.h;
            ui_verify_push_viol(v, UI_VIOL_UNOFFICIAL_WIDGET, rh->layer, area, rh->rect,
                                rh->src_file, rh->src_line, "-", "-",
                                "Raw rect_contains mouse hit outside official widget; use base/base_ui.h, a registered widget, or ui_region_contains");
        }
    }

    /* 3. Per-widget invariants: overflow, overlap, hidden, text overflow */
    for (i32 i = 1; i <= v->node_count; ++i) {
        const UiWidgetNode *nd = &v->nodes[i];
        if (v->strict_viewport_overflow && nd->clip_depth_at_open == 0 &&
            !(nd->flags & UI_WF_ALLOW_OVERFLOW) && nd->rect.w > 0 && nd->rect.h > 0) {
            if (nd->rect.x < -UIV_OVERFLOW_TOL_PX || nd->rect.y < -UIV_OVERFLOW_TOL_PX ||
                nd->rect.x + nd->rect.w > v->w + UIV_OVERFLOW_TOL_PX ||
                nd->rect.y + nd->rect.h > v->h + UIV_OVERFLOW_TOL_PX) {
                ui_verify_push_viol(v, UI_VIOL_VIEWPORT_OVERFLOW, nd->layer, 0, nd->rect,
                                    nd->src_file, nd->src_line, nd->id, "-",
                                    "Unclipped widget extends outside viewport bounds");
            }
        }
        if (nd->kind == UI_WK_INTERACTIVE) {
            if (nd->overlap_px >= UIV_OVERLAP_MIN_PX) {
                const char *other = (nd->overlap_other > 0 && nd->overlap_other <= v->node_count)
                    ? v->nodes[nd->overlap_other].id : "-";
                ui_verify_push_viol(v, UI_VIOL_ILLEGAL_OVERLAP, nd->layer, nd->overlap_px, nd->rect,
                                    nd->src_file, nd->src_line, nd->id, other,
                                    "Interactive widget overlaps another non-ancestor interactive widget on the same layer");
            }
            if (nd->expected_px >= UIV_HIDDEN_MIN_PX && nd->visible_px == 0 &&
                nd->occl_same_px > 0 && nd->occl_high_px == 0) {
                const char *by = (nd->occl_same_by > 0 && nd->occl_same_by <= v->node_count)
                    ? v->nodes[nd->occl_same_by].id : "-";
                ui_verify_push_viol(v, UI_VIOL_HIDDEN_WIDGET, nd->layer, nd->occl_same_px, nd->rect,
                                    nd->src_file, nd->src_line, nd->id, by,
                                    "Interactive widget completely occluded by another widget on the same layer");
            }
            if (v->strict_text_overflow && nd->text_overflow_px > UIV_TEXT_TOL_PX) {
                ui_verify_push_viol(v, UI_VIOL_TEXT_OVERFLOW, nd->layer, nd->text_overflow_px, nd->rect,
                                    nd->src_file, nd->src_line, nd->id, "-",
                                    "Text inside widget overflows widget width");
            }
        }
    }

    /* 4. Overdraw budget */
    if (v->max_overdraw > 0 && max_od > v->max_overdraw) {
        UiVRect od_r = { max_od_x, max_od_y, 1, 1 };
        ui_verify_push_viol(v, UI_VIOL_EXCESSIVE_OVERDRAW, UI_LAYER_CONTENT, max_od, od_r,
                            0, 0, "-", "-", "Pixel overdraw exceeds configured budget");
    }

    v->total_violations += v->frame_violations;
    return v->frame_violations;
}

#include "base/base_ui_verify_out.h"

#ifdef BASE_UI_VERIFY_IMPLEMENTATION
UiVerify *g_ui_verify_active = 0;
#endif

/* ---- Active Macros ---- */
#define UIV_RECT(r)             ((UiVRect){ (r).x, (r).y, (r).w, (r).h })
#define UI_VERIFY_LAYER(c, ly)  do { if ((c)->verify) ui_verify_set_layer((c)->verify, (ly)); } while (0)
#define UI_VERIFY_STAMP_R(c, r) do { if ((c)->verify) ui_verify_stamp_box((c)->verify, UIV_RECT(r), __FILE__, __LINE__); } while (0)
#define UI_VERIFY_STAMP_T(c, tr, txt) \
    do { if ((c)->verify) ui_verify_stamp_text((c)->verify, UIV_RECT(tr), UIV_RECT((c)->clip), (txt), __FILE__, __LINE__); } while (0)
#define UI_VERIFY_CLIP_PUSH(c)  do { if ((c)->verify) (c)->verify->clip_push_count++; } while (0)
#define UI_VERIFY_CLIP_POP(c)   do { if ((c)->verify) (c)->verify->clip_pop_count++; } while (0)
#define UI_VERIFY_SCOPE_BEGIN(c, type_id, kind, lbl, r, flags, orig_file, call_file, call_line) \
    do { if ((c)->verify) ui_verify_scope_begin((c)->verify, (type_id), (kind), (lbl), UIV_RECT(r), \
         UIV_RECT((c)->clip), (c)->clip_depth, (flags), (orig_file), (call_file), (call_line)); } while (0)
#define UI_VERIFY_SCOPE_END(c)  do { if ((c)->verify) ui_verify_scope_end((c)->verify); } while (0)

#else /* !BASE_UI_VERIFY: compiles to zero overhead */

#define UI_VERIFY_LAYER(c, ly)  ((void)0)
#define UI_VERIFY_STAMP_R(c, r) ((void)0)
#define UI_VERIFY_STAMP_T(c, tr, txt) ((void)0)
#define UI_VERIFY_CLIP_PUSH(c)  ((void)0)
#define UI_VERIFY_CLIP_POP(c)   ((void)0)
#define UI_VERIFY_SCOPE_BEGIN(c, type_id, kind, lbl, r, flags, orig_file, call_file, call_line) ((void)0)
#define UI_VERIFY_SCOPE_END(c)  ((void)0)

#endif /* BASE_UI_VERIFY */
