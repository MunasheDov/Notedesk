/*
 * app/test_mcts.c — High-Performance In-Process MCTS + Coverage-Guided Stateful UI Fuzzer
 *                   & Multi-Format Stress Suite (Pure C11, Zero Libc, Zero X11).
 */
#define BASE_UI_VERIFY 1
#define BASE_UI_VERIFY_IMPLEMENTATION

#include "base/base.h"
#include "base/base_zip.h"
#include "app/note_ui.h"
#include "app/note_commands.h"
#include "app/note_jobs.h"
#include "app/verify_ui_mocks.h"
#include "app/note_table.h"
#include "app/note_bin_parse.h"
#include "app/note_sqlite_btree.h"

/* ---- Zero-Libc Output & Freestanding Math ---- */

static void mcts_printf(const char *fmt, ...) BASE_PRINTF(1, 2);
static void mcts_printf(const char *fmt, ...) {
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    isize n = cstr_vfmt(buf, (isize)sizeof(buf), fmt, ap);
    va_end(ap);
    if (n > 0) (void)os_stdio_write((const u8 *)buf, isize_min(n, (isize)sizeof(buf) - 1));
}

static f64 mcts_sqrt(f64 x) {
    if (x <= 0.0) return 0.0;
    f64 g = x;
    while (g > 1e6) g *= 1e-3;
    if (g < 1.0) g = 1.0;
    for (i32 i = 0; i < 36; ++i) g = 0.5 * (g + x / g);
    return g;
}

static u64 mcts_rng_next(u64 *state) {
    u64 x = *state;
    x ^= x << 13u;
    x ^= x >> 7u;
    x ^= x << 17u;
    *state = x;
    return x;
}

/* ---- Headless SwCanvas + UiVerify Session ---- */

typedef struct {
    NoteApp  *app;
    UiVerify *verify;
    u32      *fb;
    i32       fb_cap;
    i32       w;
    i32       h;
    OS_Input  inp;
    f64       now_sec;
    f64       max_step_ms;
    f64       sum_step_ms;
    i32       step_frames;
    char      slowest_label[48];
    f32      *frame_ms_buf;
    i32      *frame_ms_cnt;
    i32       frame_ms_cap;
    i32       total_violations;
} MctsSession;

static void mcts_ensure_fb(MctsSession *s, i32 w, i32 h) {
    w = i32_clamp(320, w, 3840);
    h = i32_clamp(240, h, 2160);
    i32 need = w * h;
    if (need > s->fb_cap) {
        os_mem_free(s->fb);
        s->fb = (u32 *)os_mem_calloc((usize)need, sizeof(u32));
        s->fb_cap = s->fb ? need : 0;
    }
    s->w = w;
    s->h = h;
    s->inp.win_w = w;
    s->inp.win_h = h;
}

static void mcts_shutdown_app(MctsSession *s) {
    if (s->app) {
        note_app_shutdown(s->app);
        os_mem_free(s->app);
        s->app = 0;
    }
}

static void mcts_reset_app(MctsSession *s, i32 w, i32 h) {
    mcts_shutdown_app(s);
    g_vui_should_close = 0;
    g_vui_maximized = 0;
    g_vui_fullscreen = 0;
    g_vui_dpi_scale = 1.0f;
    s->app = (NoteApp *)os_mem_calloc(1u, sizeof(NoteApp));
    note_app_init_opts(s->app, 0, 1);
    s->app->theme_id = THEME_DARK;
    s->app->zoom = 1.0f;
    s->app->dpi_scale = 1.0f;
    s->app->editor_font_size = NOTE_FONT_SIZE_DEF;
    s->app->scroll_smooth = 0;
    s->app->classic_menus = 1;
    s->app->first_run_done = 1;
    mem_zero(&s->inp, sizeof(s->inp));
    s->inp.mouse_x = -1;
    s->inp.mouse_y = -1;
    s->now_sec = 1.0;
    mcts_ensure_fb(s, w, h);
}

static void mcts_send_key(MctsSession *s, OS_Key key, u32 mods) {
    if (s->inp.key_count < OS_INPUT_KEY_CAP) {
        s->inp.keys[s->inp.key_count++] = (OS_KeyEvent){ .key = key, .mods = mods, .is_repeat = 0 };
    }
}

static void mcts_send_text(MctsSession *s, Str txt) {
    isize avail = (isize)OS_INPUT_TEXT_CAP - s->inp.text_len;
    isize n = isize_min(txt.len, avail);
    if (n > 0) {
        mem_copy(s->inp.text_utf8 + s->inp.text_len, txt.data, (usize)n);
        s->inp.text_len += n;
    }
}

static i32 mcts_step_frame_dt(MctsSession *s, const char *label, f64 dt_sec) {
    mcts_ensure_fb(s, s->w, s->h);
    s->now_sec += dt_sec;
    s->inp.focused = 1;
    s->inp.visible = 1;
    s->inp.mouse_in_window = 1;

    SwCanvas cv = {0};
    canvas_init(&cv, s->fb, s->w, s->h);
    cv.verify = s->verify;

    f64 t0 = os_now_sec();
    if (!ui_verify_begin_frame(s->verify, s->w, s->h, s->inp.mouse_x, s->inp.mouse_y, 1)) {
        mcts_printf("ERR ui_verify_begin_frame failed (%s)\n", label ? label : "mcts");
        s->total_violations++;
        return 1;
    }
    (void)note_app_update_and_render(s->app, &s->inp, &cv, s->now_sec);
    i32 viols = ui_verify_end_frame(s->verify);
    f64 dt_ms = (os_now_sec() - t0) * 1000.0;
    s->sum_step_ms += dt_ms;
    s->step_frames++;
    if (s->frame_ms_buf && s->frame_ms_cnt && *s->frame_ms_cnt < s->frame_ms_cap) {
        s->frame_ms_buf[(*s->frame_ms_cnt)++] = (f32)dt_ms;
    }
    if (dt_ms > s->max_step_ms) {
        s->max_step_ms = dt_ms;
        cstr_copy_cstr(s->slowest_label, (isize)sizeof(s->slowest_label), label ? label : "mcts");
    }

    for (i32 i = 0; i < (i32)OS_MBTN_COUNT; ++i) {
        s->inp.btn_pressed[i] = 0;
        s->inp.btn_released[i] = 0;
    }
    s->inp.scroll_y = 0.0f;
    s->inp.scroll_x = 0.0f;
    s->inp.key_count = 0;
    s->inp.text_len = 0;
    g_vui_should_close = 0;

    if (viols > 0) {
        s->total_violations += viols;
        for (i32 i = 0; i < s->verify->violation_count; ++i) {
            char line[512];
            isize n = ui_verify_format_violation(&s->verify->violations[i], line, (isize)sizeof(line));
            if (n > 0) (void)os_stdio_write((const u8 *)line, n);
        }
        mcts_printf("UI_VIOLATION label=%s count=%d\n", label ? label : "mcts", viols);
    }
    return viols;
}

static i32 mcts_step_frame(MctsSession *s, const char *label) {
    return mcts_step_frame_dt(s, label, 0.016);
}

static i32 mcts_click_xy(MctsSession *s, i32 x, i32 y, const char *label) {
    s->inp.mouse_x = x;
    s->inp.mouse_y = y;
    s->inp.btn_down[OS_MBTN_LEFT] = 1;
    s->inp.btn_pressed[OS_MBTN_LEFT] = 1;
    i32 v = mcts_step_frame(s, label);
    s->inp.btn_down[OS_MBTN_LEFT] = 0;
    s->inp.btn_released[OS_MBTN_LEFT] = 1;
    v += mcts_step_frame(s, label);
    return v;
}

static b32 mcts_click_widget_sub(MctsSession *s, Str substr, const char *label) {
    const UiVerify *v = s->verify;
    for (i32 i = v->node_count; i >= 1; --i) {
        const UiWidgetNode *nd = &v->nodes[i];
        if (nd->kind != UI_WK_INTERACTIVE || nd->clipped_rect.w <= 2 || nd->clipped_rect.h <= 2) continue;
        if (str_contains_nocase(str_from_cstr(nd->id), substr)) {
            i32 cx = nd->clipped_rect.x + nd->clipped_rect.w / 2;
            i32 cy = nd->clipped_rect.y + nd->clipped_rect.h / 2;
            (void)mcts_click_xy(s, cx, cy, label);
            return 1;
        }
    }
    return 0;
}

static b32 mcts_click_widget_exact(MctsSession *s, Str exact, const char *label) {
    const UiVerify *v = s->verify;
    for (i32 i = v->node_count; i >= 1; --i) {
        const UiWidgetNode *nd = &v->nodes[i];
        if (nd->kind != UI_WK_INTERACTIVE || nd->clipped_rect.w <= 2 || nd->clipped_rect.h <= 2) continue;
        Str id = str_from_cstr(nd->id);
        Cut c = str_cut(id, ':');
        if (str_eq_nocase(id, exact) || (c.ok && str_eq_nocase(c.tail, exact))) {
            i32 cx = nd->clipped_rect.x + nd->clipped_rect.w / 2;
            i32 cy = nd->clipped_rect.y + nd->clipped_rect.h / 2;
            (void)mcts_click_xy(s, cx, cy, label);
            return 1;
        }
    }
    return 0;
}

static i32 mcts_verify_invariants(MctsSession *s, const char *ctx) {
    const NoteApp *app = s->app;
    if (!app) return 0;
    i32 errs = 0;
    if (app->tab_count < 0 || app->tab_count > NOTE_MAX_TABS) {
        mcts_printf("INV_FAIL %s: tab_count=%d\n", ctx, app->tab_count);
        errs++;
    }
    b32 active_ok = (app->tab_count == 0) ? (app->active_tab == IDX_NONE)
                                          : (app->active_tab >= 0 && app->active_tab < app->tab_count);
    if (!active_ok) {
        mcts_printf("INV_FAIL %s: active_tab=%d tab_count=%d\n", ctx, app->active_tab, app->tab_count);
        errs++;
    }
    for (i32 i = 0; i < app->tab_count && i < NOTE_MAX_TABS; ++i) {
        const NoteTab *t = &app->tabs[i];
        const NoteDoc *d = &t->doc;
        i64 tlines = doc_total_lines(d);
        if (d->cursor < 0 || d->cursor > d->total_bytes) {
            mcts_printf("INV_FAIL %s tab=%d: cursor=%lld total=%lld\n", ctx, i, d->cursor, d->total_bytes);
            errs++;
        }
        if (d->sel_anchor < 0 || d->sel_anchor > d->total_bytes) {
            mcts_printf("INV_FAIL %s tab=%d: sel_anchor=%lld total=%lld\n", ctx, i, d->sel_anchor, d->total_bytes);
            errs++;
        }
        if (t->top_line < 0 || t->top_line > tlines) {
            mcts_printf("INV_FAIL %s tab=%d: top_line=%lld total_lines=%lld\n", ctx, i, t->top_line, tlines);
            errs++;
        }
    }
    s->total_violations += errs;
    return errs;
}

#include "app/test_mcts_stress.h"
#include "app/test_mcts_oracles.h"

/* ---- MCTS Coverage-Guided Stateful UI Fuzzer ---- */

enum {
    MCTS_MAX_STATES     = 8192,
    MCTS_MAX_EDGES      = 32768,
    MCTS_MAX_NODES      = 2048,
    MCTS_MAX_TREE_EDGES = 32768,
    MCTS_MAX_DEPTH      = 20,
    MCTS_MAX_ACTIONS    = 112,
    MCTS_MAX_WIDGET_IDS = 4096,
    MCTS_SEED_COUNT     = 16,
};

typedef u8 MctsActKind;
enum {
    MACT_WIDGET_CLICK    = 0,
    MACT_COMMAND         = 1,
    MACT_EDITOR_INPUT    = 2,
    MACT_SCROLL          = 3,
    MACT_VIEWPORT        = 4,
    MACT_WIDGET_RCLICK   = 5,
    MACT_WIDGET_DBLCLICK = 6,
    MACT_CHORD           = 7,
};

typedef struct {
    MctsActKind  kind;
    u8           sub_op;
    UiWidgetType wtype;
    u64          action_key;
    f32          prior;
    i32          x;
    i32          y;
    NoteCmdId    cmd_id;
} MctsAction;

typedef struct {
    u64 action_key;
    f32 prior;
    i32 visits;
    f32 value_sum;
    i32 child_node;
} MctsTreeEdge;

typedef struct {
    u64 state_hash;
    i32 depth;
    i32 visits;
    i32 edge_start;
    i32 edge_count;
} MctsNode;

typedef struct {
    u64 key;
    u8  used;
} MctsHashSlot;

typedef struct {
    u64 state_hash;
    u64 action_key;
    u8  used;
} MctsEdgeSlot;

typedef struct {
    MctsHashSlot states[MCTS_MAX_STATES];
    i32          unique_states;
    MctsEdgeSlot edges[MCTS_MAX_EDGES];
    i32          unique_edges;
    MctsHashSlot widget_ids[MCTS_MAX_WIDGET_IDS];
    i32          unique_widgets;
    u64          widget_type_mask;
    MctsNode     nodes[MCTS_MAX_NODES];
    i32          node_count;
    MctsTreeEdge tree_edges[MCTS_MAX_TREE_EDGES];
    i32          tree_edge_count;
    i32          max_depth_seen;
    u64          rng;
    char         sqlite_seed_path[PATH_CAP];
    MctsOracleStats oracles;
} MctsEngine;

static b32 mcts_set_insert(MctsHashSlot *tbl, i32 cap, i32 *cnt, u64 key) {
    u32 mask = (u32)(cap - 1);
    u32 idx = (u32)hash64_u64(key) & mask;
    for (i32 p = 0; p < cap; ++p) {
        u32 slot = (idx + (u32)p) & mask;
        if (!tbl[slot].used) {
            tbl[slot].used = 1;
            tbl[slot].key = key;
            (*cnt)++;
            return 1;
        }
        if (tbl[slot].key == key) return 0;
    }
    return 0;
}

static b32 mcts_edge_insert(MctsEngine *e, u64 sh, u64 ak) {
    u32 mask = (u32)(MCTS_MAX_EDGES - 1);
    u32 idx = (u32)hash64_u64(sh ^ (ak * 0x9E3779B97F4A7C15ull)) & mask;
    for (i32 p = 0; p < MCTS_MAX_EDGES; ++p) {
        u32 slot = (idx + (u32)p) & mask;
        if (!e->edges[slot].used) {
            e->edges[slot].used = 1;
            e->edges[slot].state_hash = sh;
            e->edges[slot].action_key = ak;
            e->unique_edges++;
            return 1;
        }
        if (e->edges[slot].state_hash == sh && e->edges[slot].action_key == ak) return 0;
    }
    return 0;
}

static b32 mcts_skip_widget_id(Str id) {
    return str_contains_nocase(id, STR("win_btn:close")) || str_contains_nocase(id, STR("Open")) ||
           str_contains_nocase(id, STR("Save")) || str_contains_nocase(id, STR("Restart")) ||
           str_contains_nocase(id, STR("Print")) || str_contains_nocase(id, STR("Register")) ||
           str_contains_nocase(id, STR("Default Apps")) || str_contains_nocase(id, STR("Download")) ||
           str_contains_nocase(id, STR("Check for")) || str_contains_nocase(id, STR("Run File")) ||
           str_contains_nocase(id, STR("Export")) || str_contains_nocase(id, STR("Import")) ||
           str_contains_nocase(id, STR("Reveal")) || str_contains_nocase(id, STR("Folder")) ||
           str_contains_nocase(id, STR("Browse"));
}

static f32 mcts_command_prior(NoteCmdId id) {
    switch (id) {
        case CMD_OPEN_FILE:
        case CMD_SAVE:
        case CMD_SAVE_AS:
        case CMD_OPEN_SCRATCH_FOLDER:
        case CMD_REGISTER_OPEN_WITH:
        case CMD_DEFAULT_APPS_SETUP:
        case CMD_PRINT:
        case CMD_RUN_FILE_TASK:
        case CMD_OPEN_TASK_OUTPUT:
        case CMD_CONFIGURE_TASKS:
        case CMD_PIPE_COMMAND:
        case CMD_FIND_IN_FOLDER:
        case CMD_EXPORT_PDF:
        case CMD_EXPORT_RTF:
        case CMD_EXPORT_HTML:
        case CMD_EXPORT_DOCX:
        case CMD_EXPORT_ODT:
        case CMD_CLOSE_OTHER_TABS:
        case CMD_CLOSE_TAB:
        case CMD_DIFF_COMPARE:
        case CMD_DIFF_WITH_SAVED:
        case CMD_OPEN_HELP_DOCS:
        case CMD_RELOAD_FILE:
        case CMD_OPEN_UPDATER:
            return 0.0f;
        case CMD_OPEN_SETTINGS:
        case CMD_OPEN_TOOLS:
        case CMD_OPEN_PALETTE:
        case CMD_OPEN_MODE_PICKER:
        case CMD_OPEN_RECENT:
        case CMD_FIND:
        case CMD_FIND_REPLACE:
        case CMD_GOTO_LINE:
        case CMD_FORMAT_DOC:
        case CMD_TOGGLE_MINIMAP:
        case CMD_TOGGLE_DIR_BROWSER:
        case CMD_WORD_OUTLINE:
        case CMD_SPLIT_TOGGLE:
        case CMD_THEME_CYCLE:
        case CMD_ABOUT:
        case CMD_EXPORT_MENU:
        case CMD_NEXT_TAB:
        case CMD_UNDO:
        case CMD_REDO:
        case CMD_TOGGLE_MD_WYSIWYG:
        case CMD_TOGGLE_VISUAL_PREVIEW:
        case CMD_TOGGLE_BIN_VIEW:
        case CMD_TOGGLE_CONSOLE:
        case CMD_QUICK_OPEN:
        case CMD_GOTO_SYMBOL:
        case CMD_OPEN_ENCODING:
        case CMD_NAV_BACK:
        case CMD_NAV_FORWARD:
            return 1.6f;
        case CMD_TOGGLE_WORD_MODE:
        case CMD_TOGGLE_HEX_VIEW:
        case CMD_TOGGLE_JSON_TREE:
        case CMD_TOGGLE_HTML_WYSIWYG:
        case CMD_ADD_NEXT_OCCURRENCE:
        case CMD_MC_SELECT_ALL_OCC:
        case CMD_MC_ADD_LINE_ENDS:
        case CMD_FOLD_TOGGLE:
        case CMD_FOLD_ALL:
        case CMD_UNFOLD_ALL:
        case CMD_TOGGLE_SPELL_CHECK:
        case CMD_SPREADSHEET_HELP:
        case CMD_WORD_BLOCKQUOTE:
        case CMD_SPREADSHEET_COND:
        case CMD_TABLE_SORT_DESC:
        case CMD_TABLE_SORT_ASC:
        case CMD_TOGGLE_BOOKMARK:
        case CMD_NEXT_BOOKMARK:
        case CMD_SPLIT_SAME_FILE:
        case CMD_REFLOW_PARAGRAPH:
        case CMD_DEDUPE_LINES:
        case CMD_CASE_CAMEL:
        case CMD_CASE_SNAKE:
        case CMD_TOGGLE_WORD_WRAP:
        case CMD_TOGGLE_LINE_NUMBERS:
        case CMD_TOGGLE_WHITESPACE:
        case CMD_TOGGLE_DISTRACTION_FREE:
        case CMD_SPLIT_SWITCH_PANE:
        case CMD_SPLIT_CLOSE:
        case CMD_OPEN_HELP:
        case CMD_OPEN_KEYBINDS:
        case CMD_OPEN_LANG:
        case CMD_OPEN_INDENT:
        case CMD_OPEN_CHANGELOG:
        case CMD_PREV_TAB:
        case CMD_DIFF_WITH_CLIPBOARD:
        case CMD_DIFF_TOGGLE_UNIFIED:
        case CMD_DIFF_CLOSE:
        case CMD_FIND_IN_TABS:
            return 1.1f;
        default:
            return 0.35f;
    }
}

static i32 mcts_enumerate_actions(MctsEngine *e, const MctsSession *s, MctsAction *out, i32 cap) {
    i32 n = 0;
    const UiVerify *v = s->verify;

    /* 1. Live UiVerify interactive widgets rendered on the current frame */
    i32 w_start = 1;
    i32 w_total = v ? v->node_count : 0;
    for (i32 i = w_start; i <= w_total && n < cap - 36; ++i) {
        const UiWidgetNode *nd = &v->nodes[i];
        if (nd->kind != UI_WK_INTERACTIVE || nd->clipped_rect.w <= 2 || nd->clipped_rect.h <= 2) continue;
        Str id = str_from_cstr(nd->id);
        if (mcts_skip_widget_id(id)) continue;
        u64 ak = hash64_bytes_seed(id.data, id.len, 0xA1000000ull ^ (u64)nd->type_id);
        b32 dup = 0;
        for (i32 k = 0; k < n; ++k) {
            if (out[k].action_key == ak) {
                dup = 1;
                break;
            }
        }
        if (dup) continue;
        f32 pri = 0.85f;
        if (nd->layer == UI_LAYER_POPOVER) pri = 1.9f;
        else if (nd->type_id == UI_WT_MENU_ROW || nd->type_id == UI_WT_CHECKBOX) pri = 1.5f;
        else if (nd->type_id == NOTE_WT_TAB || nd->type_id == UI_WT_SEG_BUTTON) pri = 1.3f;
        else if (nd->type_id == NOTE_WT_MINIMAP) pri = 1.2f;
        if ((e->widget_type_mask & (1ull << (nd->type_id & 63u))) == 0ull) pri += 0.6f;

        out[n++] = (MctsAction){
            .kind = MACT_WIDGET_CLICK,
            .wtype = nd->type_id,
            .action_key = ak,
            .prior = pri,
            .x = nd->clipped_rect.x + nd->clipped_rect.w / 2,
            .y = nd->clipped_rect.y + nd->clipped_rect.h / 2,
        };
        if (n < cap - 32 && (nd->type_id == NOTE_WT_TAB || nd->type_id == UI_WT_BUTTON) &&
            (mcts_rng_next(&e->rng) & 3u) == 0u) {
            out[n++] = (MctsAction){
                .kind = MACT_WIDGET_RCLICK,
                .wtype = nd->type_id,
                .action_key = ak ^ 0x52434C4Bull,
                .prior = 2.15f,
                .x = nd->clipped_rect.x + nd->clipped_rect.w / 2,
                .y = nd->clipped_rect.y + nd->clipped_rect.h / 2,
            };
        }
    }

    /* 2. Top-level commands from kNoteCommands[] with realistic user priors */
    isize cmd_cnt = 0;
    const NoteCmdDef *cmds = note_commands_table(&cmd_cnt);
    i32 cmd_stride = (cmd_cnt > 24) ? 1 : 1;
    i32 cmd_off = (i32)(mcts_rng_next(&e->rng) % (u64)(cmd_cnt > 0 ? cmd_cnt : 1));
    i32 cmds_added = 0;
    for (isize k = 0; k < cmd_cnt && n < cap - 12 && cmds_added < 28; k += cmd_stride) {
        const NoteCmdDef *c = &cmds[(cmd_off + (i32)k) % (i32)cmd_cnt];
        f32 pri = mcts_command_prior(c->id);
        if (pri <= 0.0f) continue;
        if (pri < 0.8f && (mcts_rng_next(&e->rng) & 3u) != 0u) continue;
        out[n++] = (MctsAction){
            .kind = MACT_COMMAND,
            .action_key = hash64_u64(0xC0000000ull | (u64)c->id),
            .prior = pri,
            .cmd_id = c->id,
        };
        cmds_added++;
    }

    /* 3. Direct editor & navigation inputs */
    static const struct { u8 kind; u8 op; f32 pri; } kInputs[] = {
        { MACT_EDITOR_INPUT, 0, 1.0f }, /* Type text */
        { MACT_EDITOR_INPUT, 1, 0.8f }, /* Return */
        { MACT_EDITOR_INPUT, 2, 0.7f }, /* Backspace */
        { MACT_EDITOR_INPUT, 3, 0.7f }, /* Arrow Down/Right */
        { MACT_EDITOR_INPUT, 4, 1.3f }, /* Escape */
        { MACT_EDITOR_INPUT, 5, 1.2f }, /* Ctrl+F + query + Enter */
        { MACT_SCROLL,       0, 0.9f }, /* Wheel down */
        { MACT_SCROLL,       1, 0.7f }, /* Wheel up */
        { MACT_VIEWPORT,     0, 0.6f }, /* Resize viewport */
    };
    for (isize i = 0; i < countof(kInputs) && n < cap; ++i) {
        out[n++] = (MctsAction){
            .kind = kInputs[i].kind,
            .sub_op = kInputs[i].op,
            .action_key = hash64_u64(0xE0000000ull | ((u64)kInputs[i].kind << 8u) | (u64)kInputs[i].op),
            .prior = kInputs[i].pri,
        };
    }
    /* 4. Multi-step ComboDroid chords & editor double-click */
    for (u8 co = 0; co < (u8)MCTS_CHORD_COUNT && n < cap - 1; ++co) {
        if ((mcts_rng_next(&e->rng) & 1u) != 0u) continue;
        out[n++] = (MctsAction){
            .kind = MACT_CHORD,
            .sub_op = co,
            .action_key = hash64_u64(0xF0000000ull | (u64)co),
            .prior = 2.25f,
        };
    }
    if (n < cap) {
        out[n++] = (MctsAction){
            .kind = MACT_WIDGET_DBLCLICK,
            .action_key = hash64_u64(0xF1000001ull),
            .prior = 1.95f,
            .x = s->w / 2,
            .y = s->h / 2,
        };
    }

    f32 sum_p = 0.0f;
    for (i32 i = 0; i < n; ++i) sum_p += out[i].prior;
    if (sum_p > 0.0f) {
        for (i32 i = 0; i < n; ++i) out[i].prior /= sum_p;
    }
    return n;
}

static i32 mcts_find_or_create_node(MctsEngine *e, u64 state_hash, i32 depth,
                                    const MctsAction *acts, i32 n_acts) {
    for (i32 i = 0; i < e->node_count; ++i) {
        if (e->nodes[i].state_hash == state_hash && e->nodes[i].depth == depth) return i;
    }
    if (e->node_count >= MCTS_MAX_NODES) return IDX_NONE;
    i32 nid = e->node_count++;
    MctsNode *nd = &e->nodes[nid];
    nd->state_hash = state_hash;
    nd->depth = depth;
    nd->visits = 0;
    nd->edge_start = e->tree_edge_count;
    i32 add = i32_min(n_acts, MCTS_MAX_TREE_EDGES - e->tree_edge_count);
    nd->edge_count = add;
    for (i32 i = 0; i < add; ++i) {
        e->tree_edges[e->tree_edge_count++] = (MctsTreeEdge){
            .action_key = acts[i].action_key,
            .prior = acts[i].prior,
            .visits = 0,
            .value_sum = 0.0f,
            .child_node = IDX_NONE,
        };
    }
    return nid;
}

static i32 mcts_select_action_puct(MctsEngine *e, i32 node_idx, const MctsAction *acts, i32 n_acts,
                                   i32 *out_edge_idx) {
    *out_edge_idx = IDX_NONE;
    if (n_acts <= 0) return IDX_NONE;
    if (node_idx < 0 || node_idx >= e->node_count) {
        return (i32)(mcts_rng_next(&e->rng) % (u64)n_acts);
    }
    const MctsNode *nd = &e->nodes[node_idx];
    const f64 c_puct = 1.45;
    f64 sqrt_n = mcts_sqrt(1.0 + (f64)nd->visits);
    f64 best_score = -1e9;
    i32 best_ai = 0;
    i32 best_ei = IDX_NONE;

    for (i32 ai = 0; ai < n_acts; ++ai) {
        i32 ei = IDX_NONE;
        i32 n_sa = 0;
        f64 q_sa = 0.0;
        for (i32 k = 0; k < nd->edge_count; ++k) {
            const MctsTreeEdge *te = &e->tree_edges[nd->edge_start + k];
            if (te->action_key == acts[ai].action_key) {
                ei = nd->edge_start + k;
                n_sa = te->visits;
                q_sa = (f64)te->value_sum;
                break;
            }
        }
        f64 denom = 1.0 + (f64)n_sa;
        f64 jitter = (f64)(mcts_rng_next(&e->rng) & 0x3FFu) * 0.00025;
        f64 score = (q_sa / denom) + c_puct * (f64)acts[ai].prior * (sqrt_n / denom) + jitter;
        if (score > best_score) {
            best_score = score;
            best_ai = ai;
            best_ei = ei;
        }
    }
    *out_edge_idx = best_ei;
    return best_ai;
}

static i32 mcts_apply_action(MctsEngine *e, MctsSession *s, const MctsAction *act, b32 *out_new_wtype) {
    *out_new_wtype = 0;
    i32 viols = 0;
    if (act->kind == MACT_WIDGET_CLICK) {
        u64 bit = 1ull << (act->wtype & 63u);
        if ((e->widget_type_mask & bit) == 0ull) {
            e->widget_type_mask |= bit;
            *out_new_wtype = 1;
        }
        (void)mcts_set_insert(e->widget_ids, MCTS_MAX_WIDGET_IDS, &e->unique_widgets, act->action_key);
        viols += mcts_click_xy(s, act->x, act->y, "mcts_click");
    } else if (act->kind == MACT_COMMAND) {
        (void)note_cmd_exec(s->app, act->cmd_id, s->now_sec);
        if (s->app->popover == POP_SETTINGS && (mcts_rng_next(&e->rng) & 3u) == 0u) {
            s->app->settings_show_diag = !s->app->settings_show_diag;
        }
        viols += mcts_step_frame(s, "mcts_cmd");
    } else if (act->kind == MACT_EDITOR_INPUT) {
        if (act->sub_op == 0) mcts_send_text(s, STR("alpha "));
        else if (act->sub_op == 1) mcts_send_key(s, OS_KEY_RETURN, 0);
        else if (act->sub_op == 2) mcts_send_key(s, OS_KEY_BACKSPACE, 0);
        else if (act->sub_op == 3) {
            OS_Key ak = ((mcts_rng_next(&e->rng) & 1u) == 0u) ? OS_KEY_DOWN : OS_KEY_RIGHT;
            mcts_send_key(s, ak, 0);
        } else if (act->sub_op == 4) {
            mcts_send_key(s, OS_KEY_ESCAPE, 0);
        } else {
            mcts_send_key(s, OS_KEY_F, OS_MOD_CTRL);
            viols += mcts_step_frame(s, "mcts_find0");
            mcts_send_text(s, STR("a"));
            mcts_send_key(s, OS_KEY_RETURN, 0);
        }
        viols += mcts_step_frame(s, "mcts_input");
    } else if (act->kind == MACT_SCROLL) {
        s->inp.mouse_x = s->w / 2;
        s->inp.mouse_y = s->h / 2;
        s->inp.scroll_y = (act->sub_op == 0) ? 4.0f : -4.0f;
        viols += mcts_step_frame(s, "mcts_scroll");
    } else if (act->kind == MACT_WIDGET_RCLICK) {
        e->oracles.rclicks++;
        viols += mcts_rclick_xy(s, act->x, act->y, "mcts_rclick");
    } else if (act->kind == MACT_WIDGET_DBLCLICK) {
        e->oracles.dblclicks++;
        viols += mcts_dblclick_xy(s, act->x, act->y, "mcts_dblclick");
    } else if (act->kind == MACT_CHORD) {
        e->oracles.chords++;
        viols += mcts_apply_chord(s, act->sub_op);
    } else if (act->kind == MACT_VIEWPORT) {
        static const i32 kW[3] = { 960, 1280, 1600 };
        static const i32 kH[3] = { 640, 720, 900 };
        i32 ri = (i32)(mcts_rng_next(&e->rng) % 3u);
        mcts_ensure_fb(s, kW[ri], kH[ri]);
        viols += mcts_step_frame(s, "mcts_resize");
    }
    return viols;
}

#include "app/test_mcts_multiverse.h"

static i32 mcts_run_fuzzer(MctsSession *s, u64 seed, i32 total_steps, MctsEngine *e, MctsGauntletExt *gx) {
    mem_zero(e, sizeof(*e));
    e->rng = seed ? seed : 0x4D4354530001ull;
    if (gx && gx->corpus_path) mcts_corpus_load(&gx->corpus, gx->corpus_path);
    mcts_tmp_path(e->sqlite_seed_path, PATH_CAP, "seed.db");
    u8 *db = (u8 *)os_mem_alloc(2048u);
    if (db) {
        isize dlen = mcts_build_sqlite_db(db, 2048);
        (void)os_fs_write_file_atomic(e->sqlite_seed_path, db, dlen);
        os_mem_free(db);
    }

    MctsAction *acts = (MctsAction *)os_mem_alloc((usize)MCTS_MAX_ACTIONS * sizeof(MctsAction));
    if (!acts) return 1;

    s->frame_ms_buf = e->oracles.frame_ms;
    s->frame_ms_cnt = &e->oracles.frame_count;
    s->frame_ms_cap = MCTS_LAT_HIST_CAP;
    i32 step = 0;
    i32 rollout = 0;
    i32 viols = 0;
    while (step < total_steps && viols == 0) {
        i32 seed_idx = rollout % MCTS_SEED_COUNT;
        b32 use_corpus = (gx && gx->corpus.count > 0 && (rollout % 3) == 1) ? 1 : 0;
        const MctsCorpusItem *cit = use_corpus ? &gx->corpus.items[(rollout / 3) % gx->corpus.count] : 0;
        if (cit) seed_idx = cit->seed_idx;
        mcts_load_seed_doc(e->sqlite_seed_path, s, seed_idx);
        rollout++;
        e->oracles.trace_len = 0;
        viols += mcts_step_frame(s, "mcts_seed");
        viols += mcts_verify_invariants(s, "mcts_seed");
        if (cit && viols == 0) viols += mcts_corpus_replay_prefix(e, s, cit);
        if (viols > 0) break;

        i32 path_nodes[MCTS_MAX_DEPTH];
        i32 path_edges[MCTS_MAX_DEPTH];
        f32 path_rewards[MCTS_MAX_DEPTH];
        i32 plen = 0;
        i32 rollout_new_states = 0;
        b32 mv_failed = 0;

        for (i32 depth = 0; depth < MCTS_MAX_DEPTH && step < total_steps && viols == 0; ++depth) {
            u64 sh = mcts_tiered_state_hash(s);
            (void)mcts_set_insert(e->states, MCTS_MAX_STATES, &e->unique_states, sh);
            i32 n_acts = mcts_enumerate_actions(e, s, acts, MCTS_MAX_ACTIONS);
            if (n_acts <= 0) break;

            i32 nid = mcts_find_or_create_node(e, sh, depth, acts, n_acts);
            i32 edge_idx = IDX_NONE;
            i32 ai = mcts_select_action_puct(e, nid, acts, n_acts, &edge_idx);
            if (ai < 0) break;

            if (e->oracles.trace_len < MCTS_TRACE_CAP) {
                e->oracles.trace[e->oracles.trace_len++] = (MctsTraceEntry){
                    .kind = acts[ai].kind, .sub_op = acts[ai].sub_op,
                    .x = acts[ai].x, .y = acts[ai].y, .cmd_id = acts[ai].cmd_id,
                };
            }
            b32 new_wtype = 0;
            viols += mcts_apply_action(e, s, &acts[ai], &new_wtype);
            viols += mcts_verify_invariants(s, "mcts_step");
            viols += mcts_oracle_tab_geom(s, &e->oracles);
            if ((step % MCTS_UNDO_STRIDE) == 0 && viols == 0) {
                viols += mcts_oracle_undo_roundtrip(s, &e->oracles);
            }
            if (gx && (step % MCTS_FP_ORACLE_STRIDE) == 0 && viols == 0) {
                viols += mcts_oracle_fast_paint(s, gx);
            }
            step++;

            u64 next_sh = mcts_tiered_state_hash(s);
            b32 new_state = mcts_set_insert(e->states, MCTS_MAX_STATES, &e->unique_states, next_sh);
            b32 new_edge = mcts_edge_insert(e, sh, acts[ai].action_key);
            if (new_state) rollout_new_states++;
            if (gx) {
                if (new_state || new_edge) gx->stall_steps = 0;
                else if (++gx->stall_steps == MCTS_STALL_LIMIT) {
                    gx->stall_dumps++;
                    mcts_dump_stall_json(s, e, gx->stall_path);
                }
                if (viols == 0 && gx->enable_multiverse && depth >= 4 &&
                    (new_state || s->app->popover != POP_NONE || s->app->split_active)) {
                    i32 mv_v = mcts_run_multiverse_frontier(e, s, gx, seed_idx);
                    if (mv_v > 0) {
                        viols += mv_v;
                        mv_failed = 1;
                    }
                }
            }
            f32 rew = 0.0f;
            if (new_state) rew += 1.0f;
            if (new_edge) rew += 0.35f;
            if (new_wtype) rew += 0.5f;
            if (depth >= 2 && (new_state || new_edge)) rew += 0.15f;

            path_nodes[plen] = nid;
            path_edges[plen] = edge_idx;
            path_rewards[plen] = rew;
            plen++;
            if (depth + 1 > e->max_depth_seen) e->max_depth_seen = depth + 1;
            if (s->max_step_ms > 2000.0) {
                mcts_printf("HANG_FAIL step=%d max_step_ms=%.1f\n", step, s->max_step_ms);
                viols++;
                break;
            }
        }
        if (viols > 0 && !mv_failed) {
            mcts_oracle_dump_trace(&e->oracles, seed, rollout);
            MctsTraceEntry shrunk[MCTS_DDMIN_MAX_TRACE];
            (void)mcts_ddmin_shrink(e, s, seed_idx, e->oracles.trace, e->oracles.trace_len, shrunk, MCTS_DDMIN_MAX_TRACE);
        } else if (viols == 0 && gx && rollout_new_states >= 4) {
            mcts_corpus_record(&gx->corpus, seed_idx, e->oracles.trace, e->oracles.trace_len);
        }
        mcts_oracle_sample_ram(&e->oracles);

        /* Backpropagate discounted cumulative return along the explored MCTS path */
        f32 ret = 0.0f;
        for (i32 k = plen - 1; k >= 0; --k) {
            ret = path_rewards[k] + 0.85f * ret;
            if (path_nodes[k] >= 0 && path_nodes[k] < e->node_count) {
                e->nodes[path_nodes[k]].visits++;
            }
            if (path_edges[k] >= 0 && path_edges[k] < e->tree_edge_count) {
                e->tree_edges[path_edges[k]].visits++;
                e->tree_edges[path_edges[k]].value_sum += ret;
            }
        }
    }

    if (gx && gx->corpus_path) mcts_corpus_save(&gx->corpus, gx->corpus_path);
    os_mem_free(acts);
    mcts_shutdown_app(s);
    os_fs_remove(e->sqlite_seed_path);
    return viols;
}

/* ---- Entry Point ---- */

#if defined(__SANITIZE_ADDRESS__)
const char *__lsan_default_suppressions(void) { return "leak:libfontconfig\n"; }
#endif

int main(int argc, char **argv) {
    MctsCliOpts opts;
    mcts_parse_cli_opts(argc, argv, &opts);

    char exe_dir[PATH_CAP];
    exe_dir[0] = 0;
    os_get_app_dir(OS_DIR_EXE, "notedesk", exe_dir, (isize)sizeof(exe_dir));
    os_font_init(exe_dir);

    MctsSession sess = {0};
    sess.verify = ui_verify_create();
    if (!sess.verify) {
        os_font_shutdown();
        os_scratch_release();
        return 1;
    }
    note_ui_verify_register_app(sess.verify);

    if (opts.eval_csv_path || opts.soak_cycles > 0) {
        i32 rc = opts.eval_csv_path ? mcts_eval_csv_file(&sess, opts.eval_csv_path)
                                    : mcts_run_soak(&sess, opts.soak_cycles);
        mcts_shutdown_app(&sess);
        os_mem_free(sess.fb);
        ui_verify_destroy(sess.verify);
        os_font_shutdown();
        os_scratch_release();
        return rc ? 1 : 0;
    }

    i32 stress_fails = 0;
    if (opts.run_stress) {
        MctsStressStats st = {0};
        stress_fails = mcts_run_stress_suite(&sess, &st);
    }

    i32 mcts_viols = 0;
    if (opts.run_mcts) {
        MctsEngine *eng = (MctsEngine *)os_mem_calloc(1u, sizeof(MctsEngine));
        MctsGauntletExt *gx = (MctsGauntletExt *)os_mem_calloc(1u, sizeof(MctsGauntletExt));
        if (!eng || !gx) {
            os_mem_free(eng);
            os_mem_free(gx);
            ui_verify_destroy(sess.verify);
            return 1;
        }
        gx->enable_multiverse = opts.enable_multiverse;
        gx->mv_workers = opts.mv_workers;
        gx->corpus_path = opts.corpus_path;
        gx->stall_path = opts.stall_path;
        OS_MemInfo m0 = {0};
        OS_MemInfo m1 = {0};
        (void)os_mem_info(&m0);
        f64 t0 = os_now_sec();
        sess.max_step_ms = 0.0;
        sess.sum_step_ms = 0.0;
        sess.step_frames = 0;
        sess.slowest_label[0] = 0;
        mcts_viols = mcts_run_fuzzer(&sess, opts.seed, opts.steps, eng, gx);
        f64 elapsed_ms = (os_now_sec() - t0) * 1000.0;
        (void)os_mem_info(&m1);
        f64 avg_ms = (sess.step_frames > 0) ? (sess.sum_step_ms / (f64)sess.step_frames) : 0.0;
        const f64 mib = 1048576.0;
        f64 p50 = 0.0, p95 = 0.0, p99 = 0.0;
        f64 rss_slope = 0.0, rss_r2 = 0.0, priv_slope = 0.0, priv_r2 = 0.0;
        mcts_oracle_percentiles(&eng->oracles, &p50, &p95, &p99);
        mcts_oracle_ram_ols(eng->oracles.ram_rss_kb, eng->oracles.ram_count, &rss_slope, &rss_r2);
        mcts_oracle_ram_ols(eng->oracles.ram_priv_kb, eng->oracles.ram_count, &priv_slope, &priv_r2);
        mcts_printf("MCTS_SUMMARY: seed=%llu steps=%d unique_states=%d unique_edges=%d "
                    "widgets_hit=%d max_depth=%d elapsed_ms=%.1f frame_ms(avg=%.2f p50=%.2f p95=%.2f p99=%.2f max=%.2f[%s]) "
                    "rss_mb=%.2f->%.2f peak=%.2f priv=%.2f->%.2f ram_slope(rss=%.1fKB/r R2=%.2f priv=%.1fKB/r R2=%.2f) "
                    "oracles(undo=%d/%d geom=%d/%d fp=%d/%d rclk=%d dbl=%d chords=%d) "
                    "mv(forks=%d br=%d st=%d v=%d) corpus=%d stalls=%d violations=%d status=%s\n",
                    opts.seed, opts.steps, eng->unique_states, eng->unique_edges,
                    eng->unique_widgets, eng->max_depth_seen, elapsed_ms, avg_ms, p50, p95, p99,
                    sess.max_step_ms, sess.slowest_label[0] ? sess.slowest_label : "none",
                    (f64)m0.rss_bytes / mib, (f64)m1.rss_bytes / mib, (f64)m1.peak_rss_bytes / mib,
                    (f64)m0.private_bytes / mib, (f64)m1.private_bytes / mib,
                    rss_slope, rss_r2, priv_slope, priv_r2,
                    eng->oracles.undo_checks, eng->oracles.undo_fails,
                    eng->oracles.geom_checks, eng->oracles.geom_fails,
                    gx->fp_checks, gx->fp_fails,
                    eng->oracles.rclicks, eng->oracles.dblclicks, eng->oracles.chords,
                    gx->mv_forks, gx->mv_branches, gx->mv_new_states, gx->mv_viols,
                    gx->corpus.count, gx->stall_dumps,
                    mcts_viols, (mcts_viols == 0) ? "PASS" : "FAIL");
        sess.frame_ms_buf = 0;
        sess.frame_ms_cnt = 0;
        sess.frame_ms_cap = 0;
        os_mem_free(gx);
        os_mem_free(eng);
    }

    mcts_shutdown_app(&sess);
    os_mem_free(sess.fb);
    ui_verify_destroy(sess.verify);
    os_font_shutdown();
    os_scratch_release();
    return (stress_fails == 0 && mcts_viols == 0) ? 0 : 1;
}
