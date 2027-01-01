#pragma once

/* app/note_json_view.h — Virtualized JSON / JSONL Tree View (Pure C11). */
#include "app/note_ui.h"
#include "app/note_handles.h"
enum {
    NJT_MAX_NODES = 65535, NJT_MAX_DOC_BYTES = 4 * 1024 * 1024, NJT_MAX_DEPTH = 128, NJT_INIT_NODE_CAP = 256,
    NJT_NODE_PAD = 1, NJT_ERR_CAP = 160, NJT_BADGE_CAP = 48, NJT_VAL_PREVIEW_CAP = 256, NJT_KEY_PREVIEW_CAP = 128,
    NJT_PATH_CAP = 1024, NJT_BAR_MIN_H = 22, NJT_BAR_PAD_MIN = 6, NJT_BAR_GAP_MIN = 3, NJT_BTN_PAD_MIN = 10,
    NJT_FONT_PX_MIN = 8, NJT_FONT_PX_MAX = 72, NJT_LINE_PAD_Y = 4, NJT_PAD_X = 10, NJT_PAD_X_MIN = 6,
    NJT_INDENT_MIN = 14, NJT_TRI_BOX_MIN = 12, NJT_TRI_RAD_MIN = 3, NJT_VBAR_MIN_W = 8, NJT_VBAR_MIN_H = 4,
    NJT_VBAR_THUMB_MIN = 24, NJT_VBAR_INSET = 2, NJT_WHEEL_ROWS = 3, NJT_PAGE_MIN_ROWS = 4, NJT_ZEBRA_ALPHA = 10,
    NJT_SEL_ALPHA = 44, NJT_SEL_BAR_W = 2, NJT_AUTO_COLLAPSE_N = 128, NJT_AUTO_COLLAPSE_D = 2, NJT_CTRL_CHAR_LIM = 0x20,
    NJT_UNICODE_ESC_LEN = 4, NJT_TRUE_LEN = 4, NJT_FALSE_LEN = 5, NJT_NULL_LEN = 4, NJT_MAX_ITER_MULT = 2,
    NJT_MAX_ITER_EXTRA = 32, NJT_FIND_MIN_W = 100, NJT_FIND_MAX_W = 210, NJT_CTX_ITEM_COUNT = 3, NJT_CTX_MIN_W = 152,
    NJT_CTX_PAD_MIN = 4, NJT_CTX_ROW_MIN_H = 22, NJT_ERR_BTN_GAP = 10, NJT_ERR_BTN_MIN_H = 26,
};
static const f32 NJT_BAR_H_DP = 26.0f, NJT_BAR_PAD_DP = 8.0f, NJT_BAR_GAP_DP = 4.0f, NJT_FIND_W_DP = 160.0f;
static const f32 NJT_BTN_PAD_DP = 16.0f, NJT_INDENT_DP = 18.0f, NJT_TRI_BOX_DP = 16.0f, NJT_CTX_W_DP = 168.0f;
static const f32 NJT_TRI_RAD_DP = 4.0f, NJT_HALF_ROUND = 0.5f, NJT_CTX_ROW_DP = 24.0f, NJT_ERR_BTN_H_DP = 28.0f;
static const f64 NJT_DBLCLK_SEC = 0.42;
typedef u8 NoteJsonKind;
enum { NJT_KIND_NONE = 0, NJT_KIND_OBJECT = 1, NJT_KIND_ARRAY = 2, NJT_KIND_STRING = 3, NJT_KIND_NUMBER = 4, NJT_KIND_BOOL = 5, NJT_KIND_NULL = 6 };
enum { NJT_ST_ARR_FIRST = 0, NJT_ST_ARR_NEXT = 1, NJT_ST_OBJ_FIRST = 2, NJT_ST_OBJ_NEXT = 3 };
typedef struct {
    NoteJsonKind kind;
    u8           depth, collapsed, _pad;
    JsonNodeH    parent, next_sibling, first_child, last_child;
    u16          child_count, array_idx;
    i32          line, key_off, key_len, val_off, val_len;
} NoteJsonNode;
BASE_STATIC_ASSERT(sizeof(NoteJsonNode) <= 36, "NoteJsonNode compact");
typedef struct { JsonNodeH node_h; u8 state; } NoteJsonFrame;
typedef struct {
    u64           edit_gen, find_hash;
    i64           doc_bytes;
    const u8     *doc_orig_ptr;
    u8           *src;
    i32           src_len, node_count, node_cap, vis_count, vis_cap, err_line;
    JsonNodeH     root_h, sel_h, ctx_h;
    NoteJsonNode *nodes;
    JsonNodeH    *vis_rows;
    b32           vis_dirty, is_jsonl, has_err, dragging_vbar, state_restored, find_open, find_focused, ctx_open;
    char          err_msg[NJT_ERR_CAP];
    i32           scroll_row, vbar_grab_y, last_click_row, last_vis_rows, match_count, cur_match_idx, ctx_x, ctx_y;
    f64           last_click_t;
    TextBox       find_box;
} NoteJsonTree;
typedef struct {
    Rect bar_r, body_r, vbar_r;
    i32  fpx, lh, text_dy, pad_x, indent_w, tri_w, tri_r, vis_rows, max_scroll_row;
} NoteJsonGeom;

static inline b32 njt_is_container(NoteJsonKind k) { return (k == NJT_KIND_OBJECT || k == NJT_KIND_ARRAY) ? 1 : 0; }
static inline b32 njt_h_valid(const NoteJsonTree *jt, JsonNodeH h) { return (jt && json_node_h_is_valid(h) && (i32)json_node_h_raw(h) <= jt->node_count) ? 1 : 0; }
static inline f32 njt_dpi(const NoteApp *app) { return (app && app->dpi_scale > 0.0f) ? app->dpi_scale : 1.0f; }
static inline i32 njt_font_px(const NoteApp *app) {
    i32 base = app ? i32_clamp(NOTE_FONT_SIZE_MIN, app->editor_font_size, NOTE_FONT_SIZE_MAX) : NOTE_FONT_SIZE_DEF;
    return i32_clamp(NJT_FONT_PX_MIN, (i32)((f32)base * njt_dpi(app) + NJT_HALF_ROUND), NJT_FONT_PX_MAX);
}
void note_tab_free_json_tree(NoteTab *tab) {
    if (!tab || !tab->json_tree) return;
    NoteJsonTree *jt = (NoteJsonTree *)tab->json_tree;
    os_mem_free(jt->src);
    os_mem_free(jt->nodes);
    os_mem_free(jt->vis_rows);
    os_mem_free(jt);
    tab->json_tree = 0;
}
static b32 njt_fail(NoteJsonTree *jt, i32 line, const char *msg) {
    if (jt && !jt->has_err) {
        jt->has_err = 1;
        jt->err_line = line;
        if (line >= 0) cstr_fmt(jt->err_msg, (isize)sizeof(jt->err_msg), "Line %d: %s", line + 1, msg);
        else cstr_copy_cstr(jt->err_msg, (isize)sizeof(jt->err_msg), msg);
    }
    return 0;
}
static JsonNodeH njt_add_node(NoteJsonTree *jt, NoteJsonKind kind, JsonNodeH parent, u8 depth,
                              i32 line, i32 key_off, i32 key_len, i32 val_off, i32 val_len) {
    if (jt->node_count >= NJT_MAX_NODES) {
        (void)njt_fail(jt, line, "JSON exceeds maximum node limit (65535)");
        return json_node_h_nil();
    }
    i32 need = jt->node_count + 2;
    if (need > jt->node_cap) {
        i32 ncap = i32_max(need, i32_min(NJT_MAX_NODES + 1, (jt->node_cap > 0) ? (jt->node_cap * 2) : NJT_INIT_NODE_CAP));
        NoteJsonNode *nn = (NoteJsonNode *)os_mem_realloc(jt->nodes, (usize)ncap * sizeof(NoteJsonNode));
        if (!nn) {
            (void)njt_fail(jt, line, "Out of memory parsing JSON");
            return json_node_h_nil();
        }
        if (jt->node_cap == 0) mem_zero(&nn[0], sizeof(NoteJsonNode));
        jt->nodes = nn;
        jt->node_cap = ncap;
    }
    i32 idx = ++jt->node_count;
    JsonNodeH h = json_node_h_make((u16)idx);
    NoteJsonNode *nd = &jt->nodes[idx];
    *nd = (NoteJsonNode){ .kind = kind, .depth = depth, .parent = parent, .line = line, .key_off = key_off, .key_len = key_len, .val_off = val_off, .val_len = val_len };
    if (json_node_h_is_valid(parent) && (i32)json_node_h_raw(parent) < idx) {
        NoteJsonNode *p = &jt->nodes[json_node_h_raw(parent)];
        nd->array_idx = p->child_count;
        if (json_node_h_is_nil(p->first_child)) p->first_child = h;
        else jt->nodes[json_node_h_raw(p->last_child)].next_sibling = h;
        p->last_child = h;
        if (p->child_count < (u16)NJT_MAX_NODES) p->child_count++;
    }
    return h;
}
static void njt_skip_ws(const u8 *d, i32 len, i32 *io_pos, i32 *io_line) {
    i32 p = *io_pos, ln = *io_line;
    while (p < len && (d[p] == ' ' || d[p] == '\t' || d[p] == '\r' || d[p] == '\n')) {
        if (d[p] == '\n') ln++;
        p++;
    }
    *io_pos = p;
    *io_line = ln;
}
static b32 njt_scan_string(const u8 *d, i32 len, i32 *io_pos, i32 line, i32 *out_off, i32 *out_len, NoteJsonTree *jt) {
    i32 p = *io_pos;
    if (p >= len || d[p] != '"') return njt_fail(jt, line, "Expected string");
    i32 inner0 = ++p;
    while (p < len) {
        u8 c = d[p];
        if (c == '"') {
            if (out_off) *out_off = inner0;
            if (out_len) *out_len = p - inner0;
            *io_pos = p + 1;
            return 1;
        }
        if (c == '\\') {
            if (p + 1 >= len) return njt_fail(jt, line, "Unterminated string escape");
            u8 esc = d[p + 1];
            if (esc == 'u') {
                if (p + 2 + NJT_UNICODE_ESC_LEN > len) return njt_fail(jt, line, "Incomplete \\uXXXX escape");
                for (i32 k = 0; k < NJT_UNICODE_ESC_LEN; ++k) if (!ascii_is_xdigit(d[p + 2 + k])) return njt_fail(jt, line, "Invalid \\uXXXX hex digit");
                p += 2 + NJT_UNICODE_ESC_LEN;
                continue;
            }
            if (esc != '"' && esc != '\\' && esc != '/' && esc != 'b' && esc != 'f' && esc != 'n' && esc != 'r' && esc != 't') return njt_fail(jt, line, "Invalid escape sequence");
            p += 2;
            continue;
        }
        if (c < (u8)NJT_CTRL_CHAR_LIM) return njt_fail(jt, line, "Unescaped control char in string");
        p++;
    }
    return njt_fail(jt, line, "Unterminated string literal");
}
static b32 njt_scan_number(const u8 *d, i32 len, i32 *io_pos, i32 line, NoteJsonTree *jt) {
    i32 p = *io_pos;
    if (p < len && d[p] == '-') p++;
    if (p >= len || !ascii_is_digit(d[p])) return njt_fail(jt, line, "Invalid number");
    if (d[p] == '0') p++;
    else while (p < len && ascii_is_digit(d[p])) p++;
    if (p < len && d[p] == '.') {
        p++;
        if (p >= len || !ascii_is_digit(d[p])) return njt_fail(jt, line, "Invalid fractional number");
        while (p < len && ascii_is_digit(d[p])) p++;
    }
    if (p < len && (d[p] == 'e' || d[p] == 'E')) {
        p++;
        if (p < len && (d[p] == '+' || d[p] == '-')) p++;
        if (p >= len || !ascii_is_digit(d[p])) return njt_fail(jt, line, "Invalid exponent in number");
        while (p < len && ascii_is_digit(d[p])) p++;
    }
    *io_pos = p;
    return 1;
}
static b32 njt_match_lit(const u8 *d, i32 len, i32 pos, const char *lit, i32 lit_len) {
    if (pos + lit_len > len) return 0;
    for (i32 i = 0; i < lit_len; ++i) if (d[pos + i] != (u8)lit[i]) return 0;
    return (pos + lit_len < len && (ascii_is_alnum(d[pos + lit_len]) || d[pos + lit_len] == '_')) ? 0 : 1;
}
static b32 njt_parse_value(NoteJsonTree *jt, const u8 *d, i32 len, i32 *io_pos, i32 line,
                           JsonNodeH parent, u8 depth, i32 key_off, i32 key_len, NoteJsonFrame *stack, i32 *io_sp) {
    i32 p = *io_pos;
    if (p >= len) return njt_fail(jt, line, "Unexpected end of JSON input");
    u8 c = d[p];
    if (c == '{' || c == '[') {
        if (*io_sp >= NJT_MAX_DEPTH) return njt_fail(jt, line, "JSON nesting exceeds maximum depth (128)");
        JsonNodeH nh = njt_add_node(jt, (c == '{') ? NJT_KIND_OBJECT : NJT_KIND_ARRAY, parent, depth, line, key_off, key_len, p, 1);
        if (json_node_h_is_nil(nh)) return 0;
        stack[(*io_sp)++] = (NoteJsonFrame){ nh, (c == '{') ? (u8)NJT_ST_OBJ_FIRST : (u8)NJT_ST_ARR_FIRST };
        *io_pos = p + 1;
        return 1;
    }
    i32 v0 = p;
    NoteJsonKind k = NJT_KIND_NULL;
    if (c == '"') {
        if (!njt_scan_string(d, len, &p, line, 0, 0, jt)) return 0;
        k = NJT_KIND_STRING;
    } else if (c == '-' || ascii_is_digit(c)) {
        if (!njt_scan_number(d, len, &p, line, jt)) return 0;
        k = NJT_KIND_NUMBER;
    } else if (c == 't' && njt_match_lit(d, len, p, "true", NJT_TRUE_LEN)) {
        p += NJT_TRUE_LEN;
        k = NJT_KIND_BOOL;
    } else if (c == 'f' && njt_match_lit(d, len, p, "false", NJT_FALSE_LEN)) {
        p += NJT_FALSE_LEN;
        k = NJT_KIND_BOOL;
    } else if (c == 'n' && njt_match_lit(d, len, p, "null", NJT_NULL_LEN)) {
        p += NJT_NULL_LEN;
        k = NJT_KIND_NULL;
    } else return njt_fail(jt, line, "Unexpected token in JSON");
    if (json_node_h_is_nil(njt_add_node(jt, k, parent, depth, line, key_off, key_len, v0, p - v0))) return 0;
    *io_pos = p;
    return 1;
}
static void njt_parse_doc(NoteJsonTree *jt, const NoteDoc *doc) {
    b32 keep_restored = jt->state_restored ? 1 : 0;
    i32 want_scroll = jt->scroll_row;
    JsonNodeH want_sel = jt->sel_h;
    jt->state_restored = 0;
    os_mem_free(jt->src);
    jt->src = 0;
    jt->src_len = jt->node_count = jt->vis_count = jt->err_line = jt->scroll_row = 0;
    jt->edit_gen = doc->edit_gen;
    jt->doc_bytes = doc->total_bytes;
    jt->doc_orig_ptr = doc->orig_map.data;
    jt->vis_dirty = 1;
    jt->root_h = jt->sel_h = json_node_h_nil();
    jt->last_click_row = IDX_NONE;
    jt->is_jsonl = jt->has_err = jt->dragging_vbar = jt->ctx_open = 0;
    jt->err_msg[0] = 0;
    if (doc->total_bytes <= 0) {
        (void)njt_fail(jt, IDX_NONE, "Empty JSON document");
        return;
    }
    if (doc->total_bytes > (i64)NJT_MAX_DOC_BYTES) {
        (void)njt_fail(jt, IDX_NONE, "JSON exceeds 4 MiB Tree View limit \xE2\x80\x94 switch to Raw Text");
        return;
    }
    i32 len = (i32)doc->total_bytes;
    u8 *buf = (u8 *)os_mem_alloc((usize)len + 1);
    if (!buf) {
        (void)njt_fail(jt, IDX_NONE, "Out of memory loading JSON document");
        return;
    }
    len = (i32)i64_clamp(0, doc_read_bytes(doc, 0, buf, (i64)len), (i64)len);
    buf[len] = 0;
    jt->src = buf;
    jt->src_len = len;
    JsonNodeH wrap_h = njt_add_node(jt, NJT_KIND_ARRAY, json_node_h_nil(), 0u, 0, 0, 0, 0, len);
    if (json_node_h_is_nil(wrap_h)) return;
    ArenaTemp scratch = scratch_begin(0, 0);
    NoteJsonFrame *stack = arena_push_raw(scratch.arena, NoteJsonFrame, NJT_MAX_DEPTH);
    i32 sp = 0, pos = 0, line = 0, max_iters = len * NJT_MAX_ITER_MULT + NJT_MAX_ITER_EXTRA;
    for (i32 iter = 0; iter < max_iters && !jt->has_err; ++iter) {
        njt_skip_ws(buf, len, &pos, &line);
        if (sp == 0) {
            if (pos >= len || !njt_parse_value(jt, buf, len, &pos, line, wrap_h, 1u, 0, 0, stack, &sp)) break;
            continue;
        }
        if (pos >= len) {
            (void)njt_fail(jt, line, "Unexpected end of JSON input");
            break;
        }
        NoteJsonFrame *top = &stack[sp - 1];
        JsonNodeH pnode_h = top->node_h;
        NoteJsonNode *pnd = &jt->nodes[json_node_h_raw(pnode_h)];
        u8 cdepth = (u8)(pnd->depth + 1u);
        b32 is_arr = (top->state == NJT_ST_ARR_FIRST || top->state == NJT_ST_ARR_NEXT) ? 1 : 0;
        if (buf[pos] == (u8)(is_arr ? ']' : '}')) {
            pnd->val_len = (pos + 1) - pnd->val_off;
            pos++;
            sp--;
            continue;
        }
        if (top->state == NJT_ST_ARR_NEXT || top->state == NJT_ST_OBJ_NEXT) {
            if (buf[pos] != ',') {
                (void)njt_fail(jt, line, is_arr ? "Expected ',' or ']' in array" : "Expected ',' or '}' in object");
                break;
            }
            pos++;
            njt_skip_ws(buf, len, &pos, &line);
        } else top->state = is_arr ? (u8)NJT_ST_ARR_NEXT : (u8)NJT_ST_OBJ_NEXT;
        if (is_arr) {
            if (!njt_parse_value(jt, buf, len, &pos, line, pnode_h, cdepth, 0, 0, stack, &sp)) break;
        } else {
            i32 k_off = 0, k_len = 0, key_line = line;
            if (!njt_scan_string(buf, len, &pos, line, &k_off, &k_len, jt)) break;
            njt_skip_ws(buf, len, &pos, &line);
            if (pos >= len || buf[pos] != ':') {
                (void)njt_fail(jt, line, "Expected ':' after object key");
                break;
            }
            pos++;
            njt_skip_ws(buf, len, &pos, &line);
            if (!njt_parse_value(jt, buf, len, &pos, key_line, pnode_h, cdepth, k_off, k_len, stack, &sp)) break;
        }
    }
    scratch_end(scratch);
    if (jt->has_err) return;
    if (sp > 0) {
        (void)njt_fail(jt, line, "Unclosed JSON container");
        return;
    }
    NoteJsonNode *wrap = &jt->nodes[json_node_h_raw(wrap_h)];
    if (wrap->child_count == 0u) {
        (void)njt_fail(jt, IDX_NONE, "Empty JSON document");
        return;
    }
    if (wrap->child_count == 1u) {
        jt->root_h = wrap->first_child;
        jt->nodes[json_node_h_raw(jt->root_h)].parent = json_node_h_nil();
        for (i32 i = 2; i <= jt->node_count; ++i) if (jt->nodes[i].depth > 0u) jt->nodes[i].depth--;
    } else {
        jt->is_jsonl = 1;
        jt->root_h = wrap_h;
    }
    b32 collapse_deep = (jt->node_count > NJT_AUTO_COLLAPSE_N) ? 1 : 0;
    for (i32 i = 1; i <= jt->node_count; ++i) {
        NoteJsonNode *nd = &jt->nodes[i];
        nd->collapsed = (u8)((collapse_deep && njt_is_container(nd->kind) && nd->child_count > 0u && nd->depth >= (u8)NJT_AUTO_COLLAPSE_D) ? 1 : 0);
    }
    if (keep_restored) {
        jt->scroll_row = i32_max(0, want_scroll);
        jt->sel_h = (!json_node_h_is_nil(want_sel) && jt->node_count > 0) ? json_node_h_make((u16)i32_clamp(1, (i32)json_node_h_raw(want_sel), jt->node_count)) : json_node_h_nil();
    } else jt->sel_h = jt->root_h;
    jt->vis_dirty = 1;
}
static NoteJsonTree *njt_sync_tree(NoteTab *tab) {
    if (!tab) return 0;
    NoteJsonTree *jt = (NoteJsonTree *)tab->json_tree;
    if (!jt) {
        jt = (NoteJsonTree *)os_mem_calloc(1, sizeof(NoteJsonTree));
        if (!jt) return 0;
        jt->root_h = jt->sel_h = json_node_h_nil();
        jt->last_click_row = jt->cur_match_idx = IDX_NONE;
        tab->json_tree = jt;
        njt_parse_doc(jt, &tab->doc);
        return jt;
    }
    if (jt->edit_gen != tab->doc.edit_gen || jt->doc_bytes != tab->doc.total_bytes || jt->doc_orig_ptr != tab->doc.orig_map.data) njt_parse_doc(jt, &tab->doc);
    return jt;
}
static void njt_ensure_visible_list(NoteJsonTree *jt) {
    if (!jt || !jt->vis_dirty) return;
    jt->vis_dirty = 0;
    jt->vis_count = 0;
    if (jt->has_err || !njt_h_valid(jt, jt->root_h)) return;
    if (jt->vis_cap < jt->node_count) {
        JsonNodeH *nv = (JsonNodeH *)os_mem_realloc(jt->vis_rows, (usize)jt->node_count * sizeof(JsonNodeH));
        if (!nv) return;
        jt->vis_rows = nv;
        jt->vis_cap = jt->node_count;
    }
    JsonNodeH cur = jt->root_h;
    while (njt_h_valid(jt, cur) && jt->vis_count < jt->node_count) {
        jt->vis_rows[jt->vis_count++] = cur;
        const NoteJsonNode *nd = &jt->nodes[json_node_h_raw(cur)];
        if (!nd->collapsed && !json_node_h_is_nil(nd->first_child)) {
            cur = nd->first_child;
            continue;
        }
        while (!json_node_h_is_nil(cur)) {
            const NoteJsonNode *an = &jt->nodes[json_node_h_raw(cur)];
            if (!json_node_h_is_nil(an->next_sibling)) {
                cur = an->next_sibling;
                break;
            }
            cur = an->parent;
        }
    }
}
static i32 njt_find_vis_row(const NoteJsonTree *jt, JsonNodeH h) {
    if (!jt || json_node_h_is_nil(h)) return IDX_NONE;
    for (i32 i = 0; i < jt->vis_count; ++i) if (json_node_h_eq(jt->vis_rows[i], h)) return i;
    return IDX_NONE;
}
static void njt_select_node(NoteTab *tab, NoteJsonTree *jt, JsonNodeH h, i32 vis_rows) {
    if (!njt_h_valid(jt, h)) return;
    jt->sel_h = h;
    if (tab) {
        i64 ln = i64_clamp(0, (i64)jt->nodes[json_node_h_raw(h)].line, i64_max(0, doc_total_lines(&tab->doc) - 1));
        doc_move_cursor(&tab->doc, doc_offset_from_line(&tab->doc, ln), 0);
        tab->preferred_x_px = IDX_NONE;
    }
    i32 vr = njt_find_vis_row(jt, h);
    if (vr >= 0 && vis_rows > 0) {
        if (vr < jt->scroll_row) jt->scroll_row = vr;
        else if (vr >= jt->scroll_row + vis_rows) jt->scroll_row = vr - vis_rows + 1;
        jt->scroll_row = i32_clamp(0, jt->scroll_row, i32_max(0, jt->vis_count - vis_rows));
    }
}
static b32 njt_toggle_node(NoteJsonTree *jt, JsonNodeH h) {
    if (!njt_h_valid(jt, h)) return 0;
    NoteJsonNode *nd = &jt->nodes[json_node_h_raw(h)];
    if (!njt_is_container(nd->kind) || nd->child_count == 0u) return 0;
    nd->collapsed = (u8)(!nd->collapsed ? 1 : 0);
    jt->vis_dirty = 1;
    njt_ensure_visible_list(jt);
    return 1;
}
static b32 njt_is_simple_ident(Str s) {
    if (s.len <= 0 || !(ascii_is_alpha(s.data[0]) || s.data[0] == '_')) return 0;
    for (isize i = 1; i < s.len; ++i) if (!(ascii_is_alnum(s.data[i]) || s.data[i] == '_')) return 0;
    return 1;
}
static i32 njt_child_index(const NoteJsonTree *jt, JsonNodeH parent_h, JsonNodeH child_h) {
    (void)parent_h;
    return njt_h_valid(jt, child_h) ? (i32)jt->nodes[json_node_h_raw(child_h)].array_idx : 0;
}

static b32 njt_contains_ci(Str hay, Str needle) {
    if (needle.len <= 0 || hay.len < needle.len) return 0;
    isize lim = hay.len - needle.len;
    u8 n0 = ascii_lower(needle.data[0]);
    for (isize i = 0; i <= lim; ++i) {
        if (ascii_lower(hay.data[i]) != n0) continue;
        b32 eq = 1;
        for (isize j = 1; j < needle.len && eq; ++j) {
            if (ascii_lower(hay.data[i + j]) != ascii_lower(needle.data[j])) eq = 0;
        }
        if (eq) return 1;
    }
    return 0;
}
static b32 njt_node_matches(const NoteJsonTree *jt, i32 idx, Str q) {
    if (!jt || !jt->src || q.len <= 0 || idx < 1 || idx > jt->node_count) return 0;
    const NoteJsonNode *nd = &jt->nodes[idx];
    if (nd->key_len > 0 && njt_contains_ci(str_make(jt->src + nd->key_off, nd->key_len), q)) return 1;
    if (!njt_is_container(nd->kind) && nd->val_len > 0 &&
        njt_contains_ci(str_make(jt->src + nd->val_off, nd->val_len), q)) return 1;
    return 0;
}
static void njt_expand_ancestors(NoteJsonTree *jt, JsonNodeH h) {
    if (!njt_h_valid(jt, h)) return;
    b32 expanded = 0;
    for (JsonNodeH p = jt->nodes[json_node_h_raw(h)].parent; njt_h_valid(jt, p);
         p = jt->nodes[json_node_h_raw(p)].parent) {
        NoteJsonNode *pn = &jt->nodes[json_node_h_raw(p)];
        if (pn->collapsed) {
            pn->collapsed = 0;
            expanded = 1;
        }
        if (json_node_h_eq(p, jt->root_h)) break;
    }
    if (expanded) {
        jt->vis_dirty = 1;
        njt_ensure_visible_list(jt);
    }
}
static b32 njt_find_step(NoteTab *tab, NoteJsonTree *jt, i32 dir, i32 vis_rows) {
    if (!jt || jt->has_err || jt->node_count <= 0) return 0;
    Str q = str_trim(textbox_str(&jt->find_box));
    jt->find_hash = hash64_str(q) ^ jt->edit_gen ^ (u64)(u32)jt->node_count;
    jt->match_count = 0;
    if (q.len <= 0) {
        jt->cur_match_idx = IDX_NONE;
        return 0;
    }
    i32 start_i = jt->is_jsonl ? 1 : (i32)json_node_h_raw(jt->root_h);
    i32 cur_raw = njt_h_valid(jt, jt->sel_h) ? (i32)json_node_h_raw(jt->sel_h) : 0;
    i32 first_i = 0, last_i = 0, pick_i = 0, pick_mi = IDX_NONE;
    for (i32 i = start_i; i <= jt->node_count; ++i) {
        if (!njt_node_matches(jt, i, q)) continue;
        i32 mi = jt->match_count++;
        if (first_i == 0) first_i = i;
        last_i = i;
        b32 take = ((dir == 0 && pick_i == 0 && i >= cur_raw) || (dir > 0 && pick_i == 0 && i > cur_raw) || (dir < 0 && i < cur_raw)) ? 1 : 0;
        if (take) {
            pick_i = i;
            pick_mi = mi;
        }
    }
    if (jt->match_count <= 0) {
        jt->cur_match_idx = IDX_NONE;
        return 0;
    }
    if (pick_i == 0) {
        pick_i = (dir < 0) ? last_i : first_i;
        pick_mi = (dir < 0) ? (jt->match_count - 1) : 0;
    }
    jt->cur_match_idx = pick_mi;
    JsonNodeH found = json_node_h_make((u16)pick_i);
    njt_expand_ancestors(jt, found);
    njt_select_node(tab, jt, found, vis_rows);
    return 1;
}
static b32 njt_jump_to_raw_line(NoteApp *app, NoteTab *tab, i32 line_idx, b32 is_err) {
    if (!app || !tab || line_idx < 0) return 0;
    i64 ln = i64_clamp(0, (i64)line_idx, i64_max(0, doc_total_lines(&tab->doc) - 1));
    doc_move_cursor(&tab->doc, doc_offset_from_line(&tab->doc, ln), 0);
    tab->preferred_x_px = IDX_NONE;
    (void)note_tab_set_view(app, tab, VIEW_RAW);
    note_app_center_cursor(app, tab);
    if (is_err) note_app_set_status_fmt(app, "Jumped to JSON error at line %d", line_idx + 1);
    else note_app_set_status_fmt(app, "Jumped to raw line %d", line_idx + 1);
    app->fast_paint.valid = 0;
    app->immediate_redraw = 1;
    return 1;
}
static Str njt_format_path(const NoteJsonTree *jt, JsonNodeH target, char *out_buf, isize cap) {
    if (!jt || jt->has_err || !njt_h_valid(jt, target) || !out_buf || cap <= 1) return STR_EMPTY;
    ArenaTemp scratch = scratch_begin(0, 0);
    JsonNodeH *chain = arena_push_raw(scratch.arena, JsonNodeH, NJT_MAX_DEPTH);
    i32 n = 0;
    for (JsonNodeH c = target; njt_h_valid(jt, c) && n < NJT_MAX_DEPTH;
         c = jt->nodes[json_node_h_raw(c)].parent) {
        chain[n++] = c;
        if (json_node_h_eq(c, jt->root_h)) break;
    }
    StrBuf sb = sb_from_buf(out_buf, cap);
    sb_char(&sb, '$');
    for (i32 i = n - 2; i >= 0; --i) {
        JsonNodeH nh = chain[i], ph = chain[i + 1];
        const NoteJsonNode *nd = &jt->nodes[json_node_h_raw(nh)];
        if (jt->nodes[json_node_h_raw(ph)].kind == NJT_KIND_ARRAY) {
            sb_fmt(&sb, "[%d]", njt_child_index(jt, ph, nh));
        } else if (nd->key_len > 0 && jt->src) {
            Str ks = str_make(jt->src + nd->key_off, nd->key_len);
            if (njt_is_simple_ident(ks)) sb_fmt(&sb, ".%.*s", (i32)ks.len, ks.cdata);
            else sb_fmt(&sb, "[\"%.*s\"]", (i32)ks.len, ks.cdata);
        }
    }
    scratch_end(scratch);
    return str_make(sb.buf, sb.len);
}
static void njt_copy_selected_path(NoteApp *app, const NoteJsonTree *jt) {
    if (!app || !jt || jt->has_err || !njt_h_valid(jt, jt->sel_h)) return;
    ArenaTemp scratch = scratch_begin(0, 0);
    char *pbuf = arena_push_raw(scratch.arena, char, NJT_PATH_CAP);
    Str path = njt_format_path(jt, jt->sel_h, pbuf, NJT_PATH_CAP);
    if (path.len > 0) {
        os_clipboard_set(path);
        note_app_set_status_fmt(app, "Copied path: %.*s", (i32)path.len, path.cdata);
    }
    scratch_end(scratch);
}

static void njt_copy_selected_value(NoteApp *app, const NoteJsonTree *jt) {
    if (!app || !jt || jt->has_err || !jt->src || !njt_h_valid(jt, jt->sel_h)) return;
    const NoteJsonNode *nd = &jt->nodes[json_node_h_raw(jt->sel_h)];
    i32 off = nd->val_off, len = nd->val_len;
    if (nd->kind == NJT_KIND_STRING && len >= 2 && jt->src[off] == '"' && jt->src[off + len - 1] == '"') {
        off++;
        len -= 2;
    }
    if (off < 0 || len < 0 || off + len > jt->src_len) return;
    os_clipboard_set(str_make(jt->src + off, len));
    note_app_set_status(app, "Copied JSON value");
}
static void njt_set_all_collapsed(NoteTab *tab, NoteJsonTree *jt, b32 collapsed) {
    if (!jt || jt->has_err) return;
    for (i32 i = 1; i <= jt->node_count; ++i) {
        NoteJsonNode *nd = &jt->nodes[i];
        b32 is_root = json_node_h_eq(json_node_h_make((u16)i), jt->root_h);
        if (njt_is_container(nd->kind) && nd->child_count > 0u) nd->collapsed = (u8)((collapsed && !is_root) ? 1 : 0);
    }
    jt->vis_dirty = 1;
    njt_ensure_visible_list(jt);
    if (njt_find_vis_row(jt, jt->sel_h) < 0 && !json_node_h_is_nil(jt->root_h)) njt_select_node(tab, jt, jt->root_h, i32_max(1, jt->last_vis_rows));
}
static NoteJsonGeom njt_calc_geom(const NoteApp *app, const NoteJsonTree *jt, Rect ed_r) {
    NoteJsonGeom g;
    mem_zero(&g, sizeof(g));
    f32 dpi = njt_dpi(app), z = note_app_effective_scale(app);
    g.fpx = njt_font_px(app);
    OS_FontMetrics fm = os_font_metrics(OS_FONT_MONO, g.fpx);
    g.lh = i32_max(1, fm.line_height + ui_sc(dpi, (f32)NJT_LINE_PAD_Y, NJT_LINE_PAD_Y));
    g.text_dy = (g.lh - fm.line_height) / 2;
    g.pad_x = ui_sc(dpi, (f32)NJT_PAD_X, NJT_PAD_X_MIN);
    g.indent_w = ui_sc(dpi, NJT_INDENT_DP, NJT_INDENT_MIN);
    g.tri_w = ui_sc(dpi, NJT_TRI_BOX_DP, NJT_TRI_BOX_MIN);
    g.tri_r = ui_sc(dpi, NJT_TRI_RAD_DP, NJT_TRI_RAD_MIN);
    Rect rem = ed_r;
    i32 bar_h = ui_sc(z, NJT_BAR_H_DP, NJT_BAR_MIN_H);
    if (rem.h > bar_h + g.lh) g.bar_r = rect_cut_top(&rem, bar_h);
    g.vbar_r = rect_cut_right(&rem, ui_sc(z, app->tw.sbar_w, NJT_VBAR_MIN_W));
    g.body_r = rem;
    g.vis_rows = i32_max(1, g.body_r.h / g.lh);
    g.max_scroll_row = i32_max(0, (jt ? jt->vis_count : 0) - g.vis_rows);
    return g;
}
static void njt_draw_disclosure(SwCanvas *c, i32 cx, i32 cy, i32 r, b32 expanded, Color col) {
    if (r < 2) r = 2;
    for (i32 d = 0; d <= r; ++d) {
        i32 span = r - d;
        draw_rect_fill(c, expanded ? rect_make(cx - span, cy - r / 2 + d, span * 2 + 1, 1) : rect_make(cx - r / 2 + d, cy - span, 1, span * 2 + 1), col);
    }
}
static Str njt_sanitized_slice(Arena *a, const u8 *src, i32 off, i32 len, i32 max_bytes) {
    if (!a || !src || off < 0 || len <= 0) return STR_EMPTY;
    i32 take = i32_min(len, max_bytes), n = 0;
    char *out = arena_push_raw(a, char, take + 1);
    for (i32 i = 0; i < take; ++i) {
        u8 b = src[off + i];
        if (b == '\n' || b == '\r' || b == '\t') out[n++] = ' ';
        else if (b >= (u8)NJT_CTRL_CHAR_LIM) out[n++] = (char)b;
    }
    while (n > 0 && ((u8)out[n - 1] & (u8)UTF8_CONT_MASK) == (u8)UTF8_CONT_TAG) n--;
    if (n > 0 && (u8)out[n - 1] >= (u8)UTF8_ASCII_LIMIT) n--;
    out[n] = 0;
    return str_make(out, (isize)n);
}
static i32 njt_draw_seg_fit(NoteUi *ui, i32 fpx, i32 x, i32 ty, i32 max_x, Str text, Color col) {
    if (text.len <= 0 || x >= max_x) return x;
    isize cap = (isize)text.len + NJT_BADGE_CAP;
    Str fit = ui_ellipsize_text(text, OS_FONT_MONO, fpx, max_x - x, arena_push_raw(&ui->app->frame, char, cap), cap);
    return (fit.len > 0) ? (x + draw_text(ui->f.c, OS_FONT_MONO, fpx, x, ty, fit, col)) : x;
}
static void njt_draw_action_bar(NoteUi *ui, NoteTab *tab, NoteJsonTree *jt, const NoteJsonGeom *g) {
    if (g->bar_r.w <= 0 || g->bar_r.h <= 0) return;
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;
    note_surface_begin(c, NOTE_WT_FORMAT_BAR, STR("json_bar"), g->bar_r, UI_WF_NONE);
    draw_rect_fill(c, g->bar_r, th->bar_bg);
    draw_rect_fill(c, rect_get_bottom(g->bar_r, 1), th->bar_border);
    i32 f11 = ui_font_px(z, app->tw.font_ui_xs), bpad = ui_sc(z, NJT_BTN_PAD_DP, NJT_BTN_PAD_MIN);
    i32 gap = ui_sc(z, NJT_BAR_GAP_DP, NJT_BAR_GAP_MIN), pad_x = ui_sc(z, NJT_BAR_PAD_DP, NJT_BAR_PAD_MIN);
    Rect rem = rect_make(g->bar_r.x + pad_x, g->bar_r.y + 2, i32_max(0, g->bar_r.w - pad_x * 2), i32_max(1, g->bar_r.h - NJT_LINE_PAD_Y));
    static const char *const kBtnLbls[] = { "Expand All", "Collapse All", "Copy Path", "Raw Text" };
    b32 has_tree = (jt && !jt->has_err && !json_node_h_is_nil(jt->root_h)) ? 1 : 0;
    for (i32 bi = 0; bi < (i32)countof(kBtnLbls); ++bi) {
        Str lbl = str_from_cstr(kBtnLbls[bi]);
        i32 bw = os_text_width(OS_FONT_REGULAR, f11, lbl) + bpad;
        if (rem.w < bw) break;
        Rect br = rect_cut_left(&rem, bw);
        (void)rect_cut_left(&rem, gap);
        b32 is_raw = (bi == (i32)countof(kBtnLbls) - 1) ? 1 : 0;
        if (ui_button(&ui->f, br, lbl, f11, is_raw ? 1 : has_tree, 0, is_raw, 0).clicked) {
            if (bi == 0) njt_set_all_collapsed(tab, jt, 0);
            else if (bi == 1) njt_set_all_collapsed(tab, jt, 1);
            else if (bi == 2) njt_copy_selected_path(app, jt);
            else note_json_tree_toggle(app);
            if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
        }
    }
    if (has_tree) {
        i32 fw = i32_clamp(NJT_FIND_MIN_W, ui_sc(z, NJT_FIND_W_DP, NJT_FIND_MIN_W), NJT_FIND_MAX_W);
        if (rem.w >= fw + gap) {
            Rect fr = rect_cut_left(&rem, fw);
            (void)rect_cut_left(&rem, gap);
            if (ui_textbox(&ui->f, fr, &jt->find_box, STR("Find key/value\xE2\x80\xA6"), jt->find_focused)) {
                jt->find_open = jt->find_focused = 1;
                jt->ctx_open = 0;
                app->focus = FOCUS_EDITOR;
                app->anchors.textbox_clicked = 1;
                if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
            }
            if (jt->find_box.len > 0) {
                char mb[NJT_BADGE_CAP];
                if (jt->match_count > 0) cstr_fmt(mb, (isize)sizeof(mb), "%d/%d", i32_max(1, jt->cur_match_idx + 1), jt->match_count);
                else cstr_copy_cstr(mb, (isize)sizeof(mb), "0");
                Str ms = str_from_cstr(mb);
                i32 mw = os_text_width(OS_FONT_REGULAR, f11, ms) + gap;
                if (rem.w >= mw) {
                    Rect mr = rect_cut_left(&rem, mw);
                    draw_text(c, OS_FONT_REGULAR, f11, mr.x, g->bar_r.y + (g->bar_r.h - os_font_metrics(OS_FONT_REGULAR, f11).line_height) / 2,
                              ms, jt->match_count > 0 ? th->muted_text : th->danger_fg);
                }
            }
        }
    }
    if (rem.w > bpad * 2 && jt) {
        char info[NJT_BADGE_CAP], ell[NJT_BADGE_CAP];
        if (jt->has_err) cstr_copy_cstr(info, (isize)sizeof(info), "Parse Error");
        else cstr_fmt(info, (isize)sizeof(info), "%s \xC2\xB7 %d nodes", jt->is_jsonl ? "JSONL" : "JSON", jt->is_jsonl ? jt->node_count : i32_max(0, jt->node_count - 1));
        Str fit = ui_ellipsize_text(str_from_cstr(info), OS_FONT_REGULAR, f11, i32_max(1, rem.w - gap), ell, (isize)sizeof(ell));
        if (fit.len > 0) {
            canvas_push_clip(c, rem);
            draw_text(c, OS_FONT_REGULAR, f11, rem.x + rem.w - os_text_width(OS_FONT_REGULAR, f11, fit),
                      g->bar_r.y + (g->bar_r.h - os_font_metrics(OS_FONT_REGULAR, f11).line_height) / 2, fit, jt->has_err ? th->danger_fg : th->muted_text);
            canvas_pop_clip(c);
        }
    }
    note_surface_end(c);
}
static void njt_vbar_step(NoteUi *ui, NoteJsonTree *jt, const NoteJsonGeom *g, b32 draw_pass) {
    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    Rect sr = g->vbar_r;
    b32 hot = draw_pass ? note_vscrollbar_begin(c, inp, ui->f.allow_input, sr) : (ui->f.allow_input && ui_region_contains(sr, inp->mouse_x, inp->mouse_y));
    if (draw_pass) draw_rect_fill(c, sr, ui->th->scroll_track);
    if (!jt || g->max_scroll_row <= 0 || sr.h <= NJT_VBAR_MIN_H) {
        if (jt) jt->dragging_vbar = 0;
        if (draw_pass) note_vscrollbar_end(c);
        return;
    }
    i32 tmin = i32_min(sr.h, ui_sc(ui->f.scale, (f32)NJT_VBAR_THUMB_MIN, UI_SCROLL_THUMB_MIN)), ins = ui_sc(ui->f.scale, (f32)NJT_VBAR_INSET, 1);
    i32 tw = i32_max(2, sr.w - ins * 2), tx = sr.x + (sr.w - tw) / 2;
    i32 th = i32_clamp(tmin, (i32)((f64)sr.h * ((f64)g->vis_rows / (f64)i32_max(1, jt->vis_count)) + (f64)NJT_HALF_ROUND), sr.h);
    i32 trv = i32_max(1, sr.h - th), ty = sr.y + (i32)(f64_clamp(0.0, (f64)jt->scroll_row / (f64)g->max_scroll_row, 1.0) * (f64)trv + (f64)NJT_HALF_ROUND);
    if (!draw_pass) {
        if (hot && inp->btn_pressed[OS_MBTN_LEFT]) {
            jt->dragging_vbar = 1;
            jt->vbar_grab_y = (inp->mouse_y >= ty && inp->mouse_y < ty + th) ? (inp->mouse_y - ty) : (th / 2);
        }
        if (!inp->btn_down[OS_MBTN_LEFT]) jt->dragging_vbar = 0;
        else if (jt->dragging_vbar) {
            i32 np = i32_clamp(0, inp->mouse_y - sr.y - jt->vbar_grab_y, trv);
            jt->scroll_row = i32_clamp(0, (i32)(((f64)np / (f64)trv) * (f64)g->max_scroll_row + (f64)NJT_HALF_ROUND), g->max_scroll_row);
            if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
        }
        return;
    }
    if ((hot || jt->dragging_vbar) && ui->f.cursor) *ui->f.cursor = OS_CURSOR_HAND;
    draw_rect_fill(c, rect_make(tx, ty, tw, th), jt->dragging_vbar ? ui->th->accent_bg : (hot ? ui->th->scroll_thumb_hot : ui->th->scroll_thumb));
    note_vscrollbar_end(c);
}
static void njt_draw_row(NoteUi *ui, const NoteJsonTree *jt, const NoteJsonGeom *g, i32 vrow, i32 ry) {
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    JsonNodeH nh = jt->vis_rows[vrow];
    const NoteJsonNode *nd = &jt->nodes[json_node_h_raw(nh)];
    b32 is_sel = json_node_h_eq(nh, jt->sel_h) ? 1 : 0;
    b32 is_match = (jt->find_box.len > 0 && njt_node_matches(jt, json_node_h_raw(nh), str_trim(textbox_str(&jt->find_box)))) ? 1 : 0;
    Rect row_r = rect_make(g->body_r.x, ry, g->body_r.w, g->lh);
    if (is_sel) {
        draw_rect_fill(c, row_r, is_match ? th->find_cur_bg : rgba(th->accent_bg.r, th->accent_bg.g, th->accent_bg.b, NJT_SEL_ALPHA));
        draw_rect_fill(c, rect_make(row_r.x, row_r.y, NJT_SEL_BAR_W, row_r.h), th->accent_bg);
    } else if (is_match) draw_rect_fill(c, row_r, th->find_match_bg);
    else if ((vrow & 1) != 0) draw_rect_fill(c, row_r, rgba(th->text.r, th->text.g, th->text.b, NJT_ZEBRA_ALPHA));
    for (i32 d = 0; d < (i32)nd->depth; ++d) {
        i32 gx = g->body_r.x + g->pad_x + d * g->indent_w + g->tri_w / 2;
        if (gx < g->body_r.x + g->body_r.w) draw_rect_fill(c, rect_make(gx, ry, 1, g->lh), th->gutter_border);
    }
    i32 x = g->body_r.x + g->pad_x + (i32)nd->depth * g->indent_w, max_x = g->body_r.x + g->body_r.w - g->pad_x, ty = ry + g->text_dy;
    if (njt_is_container(nd->kind) && nd->child_count > 0) njt_draw_disclosure(c, x + g->tri_w / 2, ry + g->lh / 2, g->tri_r, !nd->collapsed, is_sel ? th->accent_bg : th->muted_text);
    x += g->tri_w;
    if (nd->key_len > 0 && jt->src) {
        Str key_s = njt_sanitized_slice(&ui->app->frame, jt->src, nd->key_off, nd->key_len, NJT_KEY_PREVIEW_CAP);
        x = njt_draw_seg_fit(ui, g->fpx, x, ty, max_x, str_fmt(&ui->app->frame, "\"%.*s\"", (i32)key_s.len, key_s.cdata), th->syn[SYN_FUNC]);
        x = njt_draw_seg_fit(ui, g->fpx, x, ty, max_x, STR(": "), th->muted_text);
    } else if (!json_node_h_is_nil(nd->parent) && jt->nodes[json_node_h_raw(nd->parent)].kind == NJT_KIND_ARRAY) {
        x = njt_draw_seg_fit(ui, g->fpx, x, ty, max_x, str_fmt(&ui->app->frame, "[%d] ", njt_child_index(jt, nd->parent, nh)), th->muted_text);
    }
    if (njt_is_container(nd->kind)) {
        char bbuf[NJT_BADGE_CAP];
        cstr_fmt(bbuf, (isize)sizeof(bbuf), (nd->kind == NJT_KIND_OBJECT) ? "{%d}" : "[%d]", nd->child_count);
        (void)njt_draw_seg_fit(ui, g->fpx, x, ty, max_x, str_from_cstr(bbuf), th->muted_text);
    } else if (jt->src) {
        Str val_s = njt_sanitized_slice(&ui->app->frame, jt->src, nd->val_off, nd->val_len, NJT_VAL_PREVIEW_CAP);
        Color vc = (nd->kind == NJT_KIND_STRING) ? th->syn[SYN_STRING] : ((nd->kind == NJT_KIND_NUMBER) ? th->syn[SYN_NUMBER] : th->syn[SYN_PREPROC]);
        (void)njt_draw_seg_fit(ui, g->fpx, x, ty, max_x, val_s, vc);
    }
}

void note_json_tree_handle_input(NoteApp *app, NoteTab *tab, const OS_Input *inp, b32 *out_redraw) {
    if (!app || !tab || !inp || app->focus != FOCUS_EDITOR || inp->ime_active) return;
    NoteJsonTree *jt = njt_sync_tree(tab);
    if (!jt || jt->has_err) return;
    njt_ensure_visible_list(jt);
    if (jt->vis_count <= 0) return;
    i32 vis_rows = i32_max(1, jt->last_vis_rows), page_rows = i32_max(NJT_PAGE_MIN_ROWS, vis_rows - 1);
    b32 changed = 0;
    for (isize i = 0; i < inp->key_count; ++i) {
        OS_Key k = inp->keys[i].key;
        u32 m = inp->keys[i].mods;
        b32 ctrl = (m & OS_MOD_CTRL) != 0u, shift = (m & OS_MOD_SHIFT) != 0u, alt = (m & OS_MOD_ALT) != 0u;
        if (ctrl && !shift && !alt && k == OS_KEY_F) {
            jt->find_open = jt->find_focused = 1;
            jt->ctx_open = 0;
            textbox_select_all(&jt->find_box);
            if (out_redraw) *out_redraw = 1;
            return;
        }
        if (k == OS_KEY_ESCAPE && !ctrl && !alt) {
            if (jt->ctx_open) jt->ctx_open = 0;
            else if (jt->find_focused) jt->find_focused = 0;
            else if (jt->find_open || jt->find_box.len > 0) {
                jt->find_open = 0;
                textbox_clear(&jt->find_box);
                jt->match_count = 0;
                jt->cur_match_idx = IDX_NONE;
            }
            if (out_redraw) *out_redraw = 1;
            return;
        }
        if (k == OS_KEY_F3 && !ctrl && !alt && jt->find_box.len > 0) {
            (void)njt_find_step(tab, jt, shift ? -1 : 1, vis_rows);
            if (out_redraw) *out_redraw = 1;
            return;
        }
    }
    if (jt->find_focused) {
        b32 submit = 0, ch = textbox_handle_input(&jt->find_box, inp, &app->frame, &submit);
        if (ch) (void)njt_find_step(tab, jt, 0, vis_rows);
        if (submit) {
            b32 back = 0;
            for (isize i = 0; i < inp->key_count; ++i) if (inp->keys[i].key == OS_KEY_RETURN && (inp->keys[i].mods & OS_MOD_SHIFT) != 0u) back = 1;
            (void)njt_find_step(tab, jt, back ? -1 : 1, vis_rows);
        }
        if ((ch || submit) && out_redraw) *out_redraw = 1;
        return;
    }
    if (inp->text_len == 1 && inp->text_utf8[0] == ' ' && njt_toggle_node(jt, jt->sel_h)) changed = 1;
    for (isize i = 0; i < inp->key_count; ++i) {
        OS_Key k = inp->keys[i].key;
        u32 m = inp->keys[i].mods;
        if ((m & OS_MOD_ALT) != 0u) continue;
        if ((m & OS_MOD_CTRL) != 0u && k == OS_KEY_C) {
            if ((m & OS_MOD_SHIFT) != 0u) njt_copy_selected_path(app, jt);
            else njt_copy_selected_value(app, jt);
            changed = 1;
            continue;
        }
        i32 vr = i32_max(0, njt_find_vis_row(jt, jt->sel_h));
        if (k == OS_KEY_UP || k == OS_KEY_DOWN || k == OS_KEY_PAGE_UP || k == OS_KEY_PAGE_DOWN || k == OS_KEY_HOME || k == OS_KEY_END) {
            i32 dst = (k == OS_KEY_UP) ? (vr - 1) : (k == OS_KEY_DOWN) ? (vr + 1) : (k == OS_KEY_PAGE_UP) ? (vr - page_rows) : (k == OS_KEY_PAGE_DOWN) ? (vr + page_rows) : (k == OS_KEY_HOME) ? 0 : (jt->vis_count - 1);
            njt_select_node(tab, jt, jt->vis_rows[i32_clamp(0, dst, jt->vis_count - 1)], vis_rows);
            changed = 1;
        } else if (k == OS_KEY_RIGHT && njt_h_valid(jt, jt->sel_h)) {
            NoteJsonNode *nd = &jt->nodes[json_node_h_raw(jt->sel_h)];
            if (njt_is_container(nd->kind) && nd->child_count > 0u) {
                if (nd->collapsed) (void)njt_toggle_node(jt, jt->sel_h);
                else if (!json_node_h_is_nil(nd->first_child)) njt_select_node(tab, jt, nd->first_child, vis_rows);
                changed = 1;
            }
        } else if (k == OS_KEY_LEFT && njt_h_valid(jt, jt->sel_h)) {
            NoteJsonNode *nd = &jt->nodes[json_node_h_raw(jt->sel_h)];
            if (njt_is_container(nd->kind) && !nd->collapsed && nd->child_count > 0u) {
                (void)njt_toggle_node(jt, jt->sel_h);
                changed = 1;
            } else if (!json_node_h_is_nil(nd->parent) && (jt->is_jsonl || json_node_h_raw(nd->parent) != 1u)) {
                njt_select_node(tab, jt, nd->parent, vis_rows);
                changed = 1;
            }
        } else if (k == OS_KEY_RETURN && njt_toggle_node(jt, jt->sel_h)) changed = 1;
    }
    if (changed && out_redraw) *out_redraw = 1;
}

void note_json_tree_toggle(NoteApp *app) {
    if (!app) return;
    NoteTab *tab = note_app_active_tab(app);
    if (!tab || tab->is_diff) return;
    note_tab_sync_view_id(tab);
    if (tab->view_id == VIEW_JSON_TREE && note_tab_set_view(app, tab, VIEW_RAW)) {
        note_app_center_cursor(app, tab);
        note_app_set_status(app, "Raw Text view");
    } else if (tab->view_id != VIEW_JSON_TREE && note_tab_set_view(app, tab, VIEW_JSON_TREE)) {
        note_app_set_status(app, "JSON Tree view");
    }
    app->fast_paint.valid = 0;
    app->immediate_redraw = 1;
}
void note_json_tree_draw_viewport(NoteUi *ui, NoteTab *tab, Rect ed_r) {
    if (!ui || !ui->app || !ui->f.c || ed_r.w <= 0 || ed_r.h <= 0) return;
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    NoteJsonTree *jt = njt_sync_tree(tab);
    if (jt) njt_ensure_visible_list(jt);
    NoteJsonGeom g = njt_calc_geom(app, jt, ed_r);
    if (jt) {
        jt->last_vis_rows = g.vis_rows;
        jt->scroll_row = i32_clamp(0, jt->scroll_row, g.max_scroll_row);
    }
    njt_draw_action_bar(ui, tab, jt, &g);
    if (jt) njt_vbar_step(ui, jt, &g, 0);
    b32 hot = note_json_tree_canvas_begin(c, inp, ui->f.allow_input && !(jt && jt->ctx_open), g.body_r);
    if (jt && hot) {
        if (ui_wheel_scroll_i32(&jt->scroll_row, g.max_scroll_row, inp->scroll_y, (f32)NJT_WHEEL_ROWS, note_effective_scroll_speed(app))) {
            if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
        }
        if (!jt->has_err && jt->vis_count > 0) {
            i32 vrow = jt->scroll_row + (inp->mouse_y - g.body_r.y) / g.lh;
            if (vrow >= 0 && vrow < jt->vis_count) {
                if (ui->f.cursor) *ui->f.cursor = OS_CURSOR_HAND;
                if (inp->btn_pressed[OS_MBTN_LEFT] || inp->btn_pressed[OS_MBTN_RIGHT]) {
                    app->focus = FOCUS_EDITOR;
                    jt->find_focused = 0;
                    JsonNodeH nh = jt->vis_rows[vrow];
                    njt_select_node(tab, jt, nh, g.vis_rows);
                    if (inp->btn_pressed[OS_MBTN_LEFT]) {
                        const NoteJsonNode *nd = &jt->nodes[json_node_h_raw(nh)];
                        b32 dbl = (vrow == jt->last_click_row && (ui->now_sec - jt->last_click_t) <= NJT_DBLCLK_SEC) ? 1 : 0;
                        i32 tri_x = g.body_r.x + g.pad_x + (i32)nd->depth * g.indent_w;
                        b32 on_tri = (inp->mouse_x >= tri_x - NJT_BAR_GAP_MIN && inp->mouse_x < tri_x + g.tri_w + NJT_BAR_GAP_MIN) ? 1 : 0;
                        if ((on_tri || dbl) && njt_toggle_node(jt, nh)) {
                            g.max_scroll_row = i32_max(0, jt->vis_count - g.vis_rows);
                            jt->scroll_row = i32_clamp(0, jt->scroll_row, g.max_scroll_row);
                        }
                        jt->last_click_row = vrow;
                        jt->last_click_t = ui->now_sec;
                    } else {
                        jt->ctx_open = 1;
                        jt->ctx_x = inp->mouse_x;
                        jt->ctx_y = inp->mouse_y;
                        jt->ctx_h = nh;
                    }
                    if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
                }
            }
        }
    }
    draw_rect_fill(c, g.body_r, ui->th->bg);
    canvas_push_clip(c, g.body_r);
    Rect err_btn_r = rect_make(0, 0, 0, 0);
    if (!jt || jt->has_err || jt->vis_count <= 0) {
        Str msg = (jt && jt->err_msg[0]) ? str_from_cstr(jt->err_msg) : STR("Invalid or empty JSON");
        Str fit = ui_ellipsize_text(msg, OS_FONT_MONO, g.fpx, i32_max(1, g.body_r.w - g.pad_x * 2), arena_push_raw(&app->frame, char, NJT_ERR_CAP), NJT_ERR_CAP);
        OS_FontMetrics fm = os_font_metrics(OS_FONT_MONO, g.fpx);
        i32 msg_y = g.body_r.y + (g.body_r.h - fm.line_height) / 2 - ((jt && jt->has_err && jt->err_line >= 0) ? NJT_ERR_BTN_GAP : 0);
        draw_text(c, OS_FONT_MONO, g.fpx, g.body_r.x + i32_max(g.pad_x, (g.body_r.w - os_text_width(OS_FONT_MONO, g.fpx, fit)) / 2), msg_y, fit, (jt && jt->has_err) ? ui->th->danger_fg : ui->th->muted_text);
        if (jt && jt->has_err && jt->err_line >= 0) {
            i32 f12 = ui_font_px(ui->f.scale, app->tw.font_ui_sm);
            i32 bw = os_text_width(OS_FONT_REGULAR, f12, STR("Jump to Error Line")) + ui_sc(ui->f.scale, NJT_BTN_PAD_DP, NJT_BTN_PAD_MIN) * 2;
            i32 bh = ui_sc(ui->f.scale, NJT_ERR_BTN_H_DP, NJT_ERR_BTN_MIN_H);
            err_btn_r = rect_make(g.body_r.x + (g.body_r.w - bw) / 2, msg_y + fm.line_height + NJT_ERR_BTN_GAP, bw, bh);
        }
    } else {
        for (i32 r = 0; r < g.vis_rows + 1; ++r) {
            i32 vrow = jt->scroll_row + r, ry = g.body_r.y + r * g.lh;
            if (vrow >= jt->vis_count || ry >= g.body_r.y + g.body_r.h) break;
            njt_draw_row(ui, jt, &g, vrow, ry);
        }
    }
    canvas_pop_clip(c);
    note_json_tree_canvas_end(c);
    if (err_btn_r.w > 0 && err_btn_r.h > 0 && jt && jt->has_err && jt->err_line >= 0 &&
        ui_button(&ui->f, err_btn_r, STR("Jump to Error Line"), ui_font_px(ui->f.scale, app->tw.font_ui_sm), 1, 0, 1, 0).clicked) {
        (void)njt_jump_to_raw_line(app, tab, jt->err_line, 1);
        if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
    }
    njt_vbar_step(ui, jt, &g, 1);
    if (jt && jt->ctx_open) {
        static const char *const kCtxLbls[NJT_CTX_ITEM_COUNT] = { "Copy Value", "Copy Path", "Jump to Raw Line" };
        i32 f12 = ui_font_px(ui->f.scale, app->tw.font_ui_sm), pad = NJT_CTX_PAD_MIN;
        i32 rh = ui_sc(ui->f.scale, NJT_CTX_ROW_DP, NJT_CTX_ROW_MIN_H), pw = ui_sc(ui->f.scale, NJT_CTX_W_DP, NJT_CTX_MIN_W);
        i32 ph = rh * NJT_CTX_ITEM_COUNT + pad * 2;
        Rect pop_r = rect_make(i32_clamp(ed_r.x, jt->ctx_x, i32_max(ed_r.x, ed_r.x + ed_r.w - pw)),
                               i32_clamp(ed_r.y, jt->ctx_y, i32_max(ed_r.y, ed_r.y + ed_r.h - ph)), pw, ph);
        note_surface_begin(c, NOTE_WT_POPOVER, STR("json_ctx"), pop_r, UI_WF_NONE);
        draw_rect_fill(c, pop_r, ui->th->bar_bg);
        draw_rect_outline(c, pop_r, ui->th->bar_border, 1);
        UiMenuResult mr = ui_menu_list(&ui->f, pop_r, pad, rh, f12, kCtxLbls, NJT_CTX_ITEM_COUNT, IDX_NONE, 1);
        note_surface_end(c);
        if (mr.clicked_idx >= 0) {
            jt->ctx_open = 0;
            if (mr.clicked_idx == 0) njt_copy_selected_value(app, jt);
            else if (mr.clicked_idx == 1) njt_copy_selected_path(app, jt);
            else if (mr.clicked_idx == 2 && njt_h_valid(jt, jt->ctx_h)) (void)njt_jump_to_raw_line(app, tab, jt->nodes[json_node_h_raw(jt->ctx_h)].line, 0);
            if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
        } else if (ui->f.allow_input && (inp->btn_pressed[OS_MBTN_LEFT] || inp->btn_pressed[OS_MBTN_RIGHT]) && !ui_region_contains(pop_r, inp->mouse_x, inp->mouse_y)) {
            jt->ctx_open = 0;
            if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
        }
    }
}
Str note_json_format_path_pub(NoteTab *tab, char *out_buf, isize cap) {
    NoteJsonTree *jt = njt_sync_tree(tab);
    return jt ? njt_format_path(jt, jt->sel_h, out_buf, cap) : STR_EMPTY;
}
b32 note_json_find_pub(NoteTab *tab, Str query, i32 dir, i32 *out_matches, i32 *out_sel_line) {
    NoteJsonTree *jt = njt_sync_tree(tab);
    if (!jt || jt->has_err) return 0;
    njt_ensure_visible_list(jt);
    jt->find_open = 1;
    textbox_set(&jt->find_box, query);
    b32 ok = njt_find_step(tab, jt, dir, i32_max(1, jt->last_vis_rows > 0 ? jt->last_vis_rows : NJT_PAGE_MIN_ROWS));
    if (out_matches) *out_matches = jt->match_count;
    if (out_sel_line) *out_sel_line = njt_h_valid(jt, jt->sel_h) ? jt->nodes[json_node_h_raw(jt->sel_h)].line : IDX_NONE;
    return ok;
}
b32 note_json_jump_err_pub(NoteApp *app, NoteTab *tab) {
    NoteJsonTree *jt = njt_sync_tree(tab);
    return (jt && jt->has_err && jt->err_line >= 0) ? njt_jump_to_raw_line(app, tab, jt->err_line, 1) : 0;
}
static b32 note_json_tree_get_snap(const NoteTab *tab, i32 *out_scroll, i32 *out_sel) {
    if (!tab || !tab->json_tree) return 0;
    const NoteJsonTree *jt = (const NoteJsonTree *)tab->json_tree;
    if (out_scroll) *out_scroll = i32_max(0, jt->scroll_row);
    if (out_sel) *out_sel = json_node_h_to_idx0(jt->sel_h);
    return 1;
}
static void note_json_tree_set_snap(NoteTab *tab, i32 scroll_row, i32 sel_node) {
    if (!tab) return;
    NoteJsonTree *jt = (NoteJsonTree *)tab->json_tree;
    if (!jt) {
        jt = (NoteJsonTree *)os_mem_calloc(1u, sizeof(NoteJsonTree));
        if (!jt) return;
        jt->doc_bytes = -1;
        jt->root_h = jt->sel_h = json_node_h_nil();
        jt->last_click_row = jt->cur_match_idx = IDX_NONE;
        tab->json_tree = jt;
    }
    jt->scroll_row = i32_max(0, scroll_row);
    JsonNodeH sel_h = json_node_h_from_idx0(sel_node);
    if (jt->src && jt->node_count > 0) {
        jt->sel_h = (!json_node_h_is_nil(sel_h)) ? json_node_h_make((u16)i32_clamp(1, (i32)json_node_h_raw(sel_h), jt->node_count)) : json_node_h_nil();
        jt->state_restored = 0;
    } else {
        jt->sel_h = sel_h;
        jt->state_restored = 1;
    }
}
