#pragma once

/*
 * Double-Buffered Zero-Overhead Accessibility Tree (Pure C11, zero libc/POSIX, zero app refs).
 *
 * When no assistive technology is listening, `BaseAxTree` holds only two NULL buffer pointers
 * (0 bytes of heap memory, 0% CPU overhead). When active, each frame builds into the back buffer
 * and `base_ax_publish` diffs focus/value/name/state/document changes into bounded `BaseAxEvent`
 * records before swapping the published snapshot.
 */

#include "base_draw.h"

typedef u32 BaseAxRole;
enum {
    AX_ROLE_NONE = 0,
    AX_ROLE_WINDOW,
    AX_ROLE_MENUBAR,
    AX_ROLE_MENU,
    AX_ROLE_MENUITEM,
    AX_ROLE_TABLIST,
    AX_ROLE_TAB,
    AX_ROLE_BUTTON,
    AX_ROLE_CHECKBOX,
    AX_ROLE_SLIDER,
    AX_ROLE_COMBO,
    AX_ROLE_TEXTFIELD,
    AX_ROLE_DOCUMENT,
    AX_ROLE_LISTITEM,
    AX_ROLE_TREEITEM,
    AX_ROLE_DIALOG,
    AX_ROLE_STATUSBAR,
    AX_ROLE_TEXT,
    AX_ROLE_IMAGE,
    AX_ROLE_COUNT,
};

typedef u32 BaseAxState;
enum {
    AX_ST_FOCUSED  = 1u << 0,
    AX_ST_DISABLED = 1u << 1,
    AX_ST_CHECKED  = 1u << 2,
    AX_ST_EXPANDED = 1u << 3,
    AX_ST_SELECTED = 1u << 4,
    AX_ST_READONLY = 1u << 5,
    AX_ST_MODAL    = 1u << 6,
};

typedef u32 BaseAxEventKind;
enum {
    AX_EV_NONE = 0,
    AX_EV_FOCUS,
    AX_EV_VALUE,
    AX_EV_NAME,
    AX_EV_STATE,
    AX_EV_CHILDREN,
    AX_EV_DOC_CARET,
    AX_EV_DOC_SEL,
};

enum {
    BASE_AX_MAX_NODES    = 512,
    BASE_AX_MAX_EVENTS   = 128,
    BASE_AX_STR_ARENA_KB = 32,
    BASE_AX_DOC_STR_MAX  = 2048,
    BASE_AX_ROOT_ID      = 1u,
    BASE_AX_DOC_ID       = 2u,
    BASE_AX_AUTO_ID_BASE = 0x40000000u,
};

typedef struct {
    u32        id;
    i32        parent;
    i32        first_child;
    i32        next_sibling;
    BaseAxRole role;
    u32        state;
    Rect       rect;
    Str        name;
    Str        value;
    Str        help;
} BaseAxNode;

typedef struct {
    Str title;
    Str cur_line;
    i64 line_num;
    i64 col_num;
    i64 total_lines;
    Str sel_text;
    b32 has_sel;
    b32 is_readonly;
} BaseAxDocInfo;

typedef struct {
    BaseAxEventKind kind;
    u32             node_id;
    i32             node_idx;
    u32             old_state;
    u32             new_state;
} BaseAxEvent;

typedef struct {
    BaseAxNode    nodes[BASE_AX_MAX_NODES];
    i32           last_child[BASE_AX_MAX_NODES];
    i32           count;
    i32           focus_idx;
    BaseAxDocInfo doc;
    b32           has_doc;
    BaseAxEvent   events[BASE_AX_MAX_EVENTS];
    i32           event_count;
    Arena         str_arena;
} BaseAxBuf;

typedef struct {
    BaseAxBuf *bufs[2];
    i32        active_idx;
    b32        building;
    u64        revision;
} BaseAxTree;

static inline Str base_ax_role_name(BaseAxRole role) {
    static const char *const kNames[AX_ROLE_COUNT] = {
        "none",
        "window",
        "menubar",
        "menu",
        "menuitem",
        "tablist",
        "tab",
        "button",
        "checkbox",
        "slider",
        "combobox",
        "textfield",
        "document",
        "listitem",
        "treeitem",
        "dialog",
        "statusbar",
        "text",
        "image",
    };
    u32 idx = (role < AX_ROLE_COUNT) ? role : (u32)AX_ROLE_NONE;
    return str_from_cstr(kNames[idx]);
}

static inline Str base_ax_clone_capped(Arena *a, Str s, isize max_len) {
    if (!a || s.len <= 0) return STR_EMPTY;
    if (max_len > 0 && s.len > max_len) {
        s = str_slice(s, 0, max_len);
    }
    return str_clone(a, s);
}

static inline const BaseAxBuf *base_ax_active(const BaseAxTree *tree) {
    if (!tree) return 0;
    i32 idx = (tree->active_idx == 1) ? 1 : 0;
    return tree->bufs[idx];
}

static inline i32 base_ax_node_count(const BaseAxTree *tree) {
    const BaseAxBuf *b = base_ax_active(tree);
    return b ? b->count : 0;
}

static inline const BaseAxEvent *base_ax_events(const BaseAxTree *tree, i32 *out_count) {
    const BaseAxBuf *b = base_ax_active(tree);
    if (!b) {
        if (out_count) *out_count = 0;
        return 0;
    }
    if (out_count) *out_count = b->event_count;
    return b->events;
}

static inline void base_ax_destroy(BaseAxTree *tree) {
    if (!tree) return;
    for (i32 i = 0; i < 2; ++i) {
        if (tree->bufs[i]) {
            arena_destroy(&tree->bufs[i]->str_arena);
            os_mem_free(tree->bufs[i]);
            tree->bufs[i] = 0;
        }
    }
    mem_zero(tree, sizeof(*tree));
}

static inline b32 base_ax_ensure_bufs(BaseAxTree *tree) {
    if (!tree) return 0;
    for (i32 i = 0; i < 2; ++i) {
        if (!tree->bufs[i]) {
            BaseAxBuf *b = (BaseAxBuf *)os_mem_calloc(1u, sizeof(BaseAxBuf));
            if (!b) {
                base_ax_destroy(tree);
                return 0;
            }
            b->focus_idx = IDX_NONE;
            b->str_arena = arena_create(KB(BASE_AX_STR_ARENA_KB));
            tree->bufs[i] = b;
        }
    }
    return 1;
}

static inline b32 base_ax_begin(BaseAxTree *tree, Str window_title, Rect window_rect) {
    if (!base_ax_ensure_bufs(tree)) return 0;
    i32 back_idx = (tree->active_idx == 1) ? 0 : 1;
    BaseAxBuf *b = tree->bufs[back_idx];
    b->count = 0;
    b->focus_idx = IDX_NONE;
    b->has_doc = 0;
    mem_zero(&b->doc, sizeof(b->doc));
    b->event_count = 0;
    arena_reset(&b->str_arena);

    BaseAxNode *root = &b->nodes[0];
    mem_zero(root, sizeof(*root));
    root->id = BASE_AX_ROOT_ID;
    root->parent = IDX_NONE;
    root->first_child = IDX_NONE;
    root->next_sibling = IDX_NONE;
    root->role = AX_ROLE_WINDOW;
    root->state = 0u;
    root->rect = window_rect;
    root->name = base_ax_clone_capped(&b->str_arena, window_title, BASE_AX_DOC_STR_MAX);
    root->value = STR_EMPTY;
    root->help = STR_EMPTY;
    b->last_child[0] = IDX_NONE;
    b->count = 1;
    tree->building = 1;
    return 1;
}

static inline b32 base_ax_begin_if_active(BaseAxTree *tree, Str window_title, Rect window_rect) {
    if (!os_a11y_is_active()) return 0;
    return base_ax_begin(tree, window_title, window_rect);
}

static inline i32 base_ax_push(BaseAxTree *tree, i32 parent, u32 id, BaseAxRole role,
                               u32 state, Rect rect, Str name, Str value, Str help) {
    if (!tree || !tree->building) return IDX_NONE;
    i32 back_idx = (tree->active_idx == 1) ? 0 : 1;
    BaseAxBuf *b = tree->bufs[back_idx];
    if (!b || b->count <= 0 || b->count >= BASE_AX_MAX_NODES) return IDX_NONE;

    if (parent < 0 || parent >= b->count) parent = 0;
    i32 idx = b->count++;
    BaseAxNode *n = &b->nodes[idx];
    n->id = (id != 0u) ? id : (BASE_AX_AUTO_ID_BASE + (u32)idx);
    n->parent = parent;
    n->first_child = IDX_NONE;
    n->next_sibling = IDX_NONE;
    n->role = (role < AX_ROLE_COUNT) ? role : (BaseAxRole)AX_ROLE_NONE;
    n->state = state;
    n->rect = rect;
    n->name = base_ax_clone_capped(&b->str_arena, name, BASE_AX_DOC_STR_MAX);
    n->value = base_ax_clone_capped(&b->str_arena, value, BASE_AX_DOC_STR_MAX);
    n->help = base_ax_clone_capped(&b->str_arena, help, BASE_AX_DOC_STR_MAX);
    b->last_child[idx] = IDX_NONE;

    i32 prev_last = b->last_child[parent];
    if (prev_last < 0) {
        b->nodes[parent].first_child = idx;
    } else {
        b->nodes[prev_last].next_sibling = idx;
    }
    b->last_child[parent] = idx;

    if ((state & AX_ST_FOCUSED) != 0u) {
        b->focus_idx = idx;
    }
    return idx;
}

static inline void base_ax_set_doc(BaseAxTree *tree, const BaseAxDocInfo *doc) {
    if (!tree || !tree->building || !doc) return;
    i32 back_idx = (tree->active_idx == 1) ? 0 : 1;
    BaseAxBuf *b = tree->bufs[back_idx];
    if (!b) return;
    b->doc.title = base_ax_clone_capped(&b->str_arena, doc->title, BASE_AX_DOC_STR_MAX);
    b->doc.cur_line = base_ax_clone_capped(&b->str_arena, doc->cur_line, BASE_AX_DOC_STR_MAX);
    b->doc.line_num = doc->line_num;
    b->doc.col_num = doc->col_num;
    b->doc.total_lines = doc->total_lines;
    b->doc.sel_text = base_ax_clone_capped(&b->str_arena, doc->sel_text, BASE_AX_DOC_STR_MAX);
    b->doc.has_sel = doc->has_sel ? 1 : 0;
    b->doc.is_readonly = doc->is_readonly ? 1 : 0;
    b->has_doc = 1;
}

static inline i32 base_ax_buf_find_by_id(const BaseAxBuf *b, u32 id) {
    if (!b || id == 0u) return IDX_NONE;
    for (i32 i = 0; i < b->count; ++i) {
        if (b->nodes[i].id == id) return i;
    }
    return IDX_NONE;
}

static inline i32 base_ax_find_by_id(const BaseAxTree *tree, u32 id) {
    return base_ax_buf_find_by_id(base_ax_active(tree), id);
}

static inline i32 base_ax_hit_test(const BaseAxTree *tree, i32 x, i32 y) {
    const BaseAxBuf *b = base_ax_active(tree);
    if (!b || b->count <= 0) return IDX_NONE;
    for (i32 i = b->count - 1; i >= 0; --i) {
        const BaseAxNode *n = &b->nodes[i];
        if (n->role == AX_ROLE_NONE || n->rect.w <= 0 || n->rect.h <= 0) continue;
        if (ui_region_contains(n->rect, x, y)) return i;
    }
    return IDX_NONE;
}

static inline void base_ax_push_event(BaseAxBuf *b, BaseAxEventKind kind, u32 node_id,
                                      i32 node_idx, u32 old_state, u32 new_state) {
    if (!b || b->event_count >= BASE_AX_MAX_EVENTS) return;
    BaseAxEvent *ev = &b->events[b->event_count++];
    ev->kind = kind;
    ev->node_id = node_id;
    ev->node_idx = node_idx;
    ev->old_state = old_state;
    ev->new_state = new_state;
}

static inline i32 base_ax_buf_find_doc_idx(const BaseAxBuf *b) {
    if (!b) return IDX_NONE;
    for (i32 i = 0; i < b->count; ++i) {
        if (b->nodes[i].role == AX_ROLE_DOCUMENT) return i;
    }
    return IDX_NONE;
}

static inline i32 base_ax_publish(BaseAxTree *tree) {
    if (!tree || !tree->building) return 0;
    tree->building = 0;

    i32 old_idx = (tree->active_idx == 1) ? 1 : 0;
    i32 new_idx = 1 - old_idx;
    const BaseAxBuf *old_b = tree->bufs[old_idx];
    BaseAxBuf *new_b = tree->bufs[new_idx];
    new_b->event_count = 0;

    u32 old_focus_id = (old_b && old_b->focus_idx >= 0 && old_b->focus_idx < old_b->count)
                           ? old_b->nodes[old_b->focus_idx].id
                           : 0u;
    u32 new_focus_id = (new_b->focus_idx >= 0 && new_b->focus_idx < new_b->count)
                           ? new_b->nodes[new_b->focus_idx].id
                           : 0u;
    if (new_focus_id != 0u && new_focus_id != old_focus_id) {
        u32 st = new_b->nodes[new_b->focus_idx].state;
        base_ax_push_event(new_b, AX_EV_FOCUS, new_focus_id, new_b->focus_idx, 0u, st);
    }

    if (old_b && old_b->count > 0) {
        for (i32 i = 0; i < new_b->count; ++i) {
            const BaseAxNode *n = &new_b->nodes[i];
            i32 oi = base_ax_buf_find_by_id(old_b, n->id);
            if (oi < 0) continue;
            const BaseAxNode *o = &old_b->nodes[oi];
            if (!str_eq(o->name, n->name)) {
                base_ax_push_event(new_b, AX_EV_NAME, n->id, i, o->state, n->state);
            }
            if (!str_eq(o->value, n->value)) {
                base_ax_push_event(new_b, AX_EV_VALUE, n->id, i, o->state, n->state);
            }
            u32 diff = (o->state ^ n->state) & ~AX_ST_FOCUSED;
            if (diff != 0u) {
                base_ax_push_event(new_b, AX_EV_STATE, n->id, i, o->state, n->state);
            }
        }
    }

    if (new_b->has_doc) {
        i32 doc_idx = base_ax_buf_find_doc_idx(new_b);
        u32 doc_id = (doc_idx >= 0) ? new_b->nodes[doc_idx].id : BASE_AX_DOC_ID;
        b32 caret_chg = (!old_b || !old_b->has_doc ||
                         old_b->doc.line_num != new_b->doc.line_num ||
                         old_b->doc.col_num != new_b->doc.col_num ||
                         !str_eq(old_b->doc.cur_line, new_b->doc.cur_line))
                            ? 1
                            : 0;
        b32 sel_chg = (!old_b || !old_b->has_doc ||
                       old_b->doc.has_sel != new_b->doc.has_sel ||
                       !str_eq(old_b->doc.sel_text, new_b->doc.sel_text))
                          ? 1
                          : 0;
        if (caret_chg) {
            base_ax_push_event(new_b, AX_EV_DOC_CARET, doc_id, doc_idx, 0u, 0u);
        }
        if (sel_chg && (new_b->doc.has_sel || (old_b && old_b->doc.has_sel))) {
            base_ax_push_event(new_b, AX_EV_DOC_SEL, doc_id, doc_idx, 0u, 0u);
        }
    }

    tree->active_idx = new_idx;
    tree->revision++;
    return new_b->event_count;
}
