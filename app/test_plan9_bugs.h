#pragma once

/*
 * app/test_plan9_bugs.h — Regression Tests for Plan 9 Pipes, Address Bar,
 * Toolbar Auto-Fold/Width Alignment, Escape Popover Isolation, Popover Fast-Paint
 * & Paginated Page-Mode Centering (Pure C11, zero libc, Win64 stack safe).
 */

#include "widgets/w_address_bar.h"
#include "app/note_v3_ext.h"
#include "app/note_menu.h"

enum {
    TP9_WIN_W       = 1280,
    TP9_WIN_H       = 720,
    TP9_MIN_ADDR_H  = 18,
    TP9_ERR_CAP     = 128,
    TP9_CUR_MID     = 4,
    TP9_SEL_LO      = 7,
    TP9_SEL_HI      = 13,
    TP9_GEAR_W      = 32,
    TP9_SEP_W       = 7,
    TP9_FONT_SM     = 12,
    TP9_KBD_X       = 100,
    TP9_KBD_Y       = 100,
};

static const f32 TP9_ZOOM_75  = 0.75f;
static const f32 TP9_ZOOM_80  = 0.80f;
static const f32 TP9_ZOOM_100 = 1.0f;
static const f64 TP9_T0       = 0.0;
static const f64 TP9_T1       = 10.0;
static const f64 TP9_T2       = 11.0;
static const f64 TP9_T3       = 12.0;
static const f64 TP9_T4       = 13.0;
static const f64 TP9_T5       = 14.0;
static const f64 TP9_T6       = 15.0;
static const f64 TP9_T7       = 16.0;
static const f64 TP9_T8       = 17.0;

static void tp9_render(NoteApp *app, SwCanvas *cv, const OS_Input *inp, f64 now_sec) {
    (void)note_app_update_and_render(app, inp, cv, now_sec);
}

static void test_tp9_pipe_quote_meta_and_cr(void) {
    u8 *ob = 0;
    isize ol = 0;
    b32 unk = 0;
    char err[TP9_ERR_CAP] = {0};

    /* Quote-aware shell meta: |grep regex anchors & alternation run as built-in */
    Str g_in = STR("foo\nfoobar\nbar\nafoo\n");
    CHECK(note_pipe_run_builtin(STR("|grep \"^foo$\""), g_in, &ob, &ol, &unk, err, TP9_ERR_CAP) && unk == 0);
    CHECK(str_eq(str_make(ob, ol), STR("foo\n")));
    os_mem_free(ob);

    CHECK(note_pipe_run_builtin(STR("|grep \"a|b\""), STR("alpha\nbeta\ngamma\nzzz\n"), &ob, &ol, &unk, err, TP9_ERR_CAP) && unk == 0);
    CHECK(str_eq(str_make(ob, ol), STR("alpha\nbeta\ngamma\n")));
    os_mem_free(ob);

    CHECK(note_pipe_run_builtin(STR("|grep 'foo$'"), g_in, &ob, &ol, &unk, err, TP9_ERR_CAP) && unk == 0);
    CHECK(str_eq(str_make(ob, ol), STR("foo\nafoo\n")));
    os_mem_free(ob);

    CHECK(note_pipe_run_builtin(STR("|grep ^foo$"), g_in, &ob, &ol, &unk, err, TP9_ERR_CAP) && unk == 0);
    CHECK(str_eq(str_make(ob, ol), STR("foo\n")));
    os_mem_free(ob);

    CHECK(note_pipe_run_builtin(STR("|grep \"foo\\\"|bar\""), STR("bar\nbaz\n"), &ob, &ol, &unk, err, TP9_ERR_CAP) && unk == 0);
    CHECK(str_eq(str_make(ob, ol), STR("bar\n")));
    os_mem_free(ob);

    /* Real shell metacharacters / pipelines / subshells still delegate (*out_unknown = 1) */
    CHECK(!note_pipe_run_builtin(STR("|sort | uniq"), g_in, &ob, &ol, &unk, err, TP9_ERR_CAP) && unk == 1 && !ob);
    CHECK(!note_pipe_run_builtin(STR("|wc -l"), g_in, &ob, &ol, &unk, err, TP9_ERR_CAP) && unk == 1 && !ob);
    CHECK(!note_pipe_run_builtin(STR("|sort; echo hi"), g_in, &ob, &ol, &unk, err, TP9_ERR_CAP) && unk == 1 && !ob);
    CHECK(!note_pipe_run_builtin(STR("|echo $(id)"), g_in, &ob, &ol, &unk, err, TP9_ERR_CAP) && unk == 1 && !ob);
    CHECK(!note_pipe_run_builtin(STR("|grep $(id)"), g_in, &ob, &ol, &unk, err, TP9_ERR_CAP) && unk == 1 && !ob);
    CHECK(!note_pipe_run_builtin(STR("|grep \"$HOME\""), g_in, &ob, &ol, &unk, err, TP9_ERR_CAP) && unk == 1 && !ob);
    CHECK(!note_pipe_run_builtin(STR("|grep \"a|b\" | wc -l"), g_in, &ob, &ol, &unk, err, TP9_ERR_CAP) && unk == 1 && !ob);

    /* CR-only (NOTE_EOL_CR) & CRLF line splitting + |wc */
    CHECK(note_pipe_run_builtin(STR("|sort"), STR("c\rb\ra\r"), &ob, &ol, &unk, err, TP9_ERR_CAP) && unk == 0);
    CHECK(str_eq(str_make(ob, ol), STR("a\nb\nc\n")));
    os_mem_free(ob);

    CHECK(note_pipe_run_builtin(STR("|reverse"), STR("one\rtwo\rthree"), &ob, &ol, &unk, err, TP9_ERR_CAP) && unk == 0);
    CHECK(str_eq(str_make(ob, ol), STR("three\ntwo\none")));
    os_mem_free(ob);

    CHECK(note_pipe_run_builtin(STR("|wc"), STR("one\rtwo\rthree\r"), &ob, &ol, &unk, err, TP9_ERR_CAP) && unk == 0);
    CHECK(str_eq(str_make(ob, ol), STR("3 lines, 3 words, 14 bytes\n")));
    os_mem_free(ob);

    CHECK(note_pipe_run_builtin(STR("|wc"), STR("one\r\ntwo\r\n"), &ob, &ol, &unk, err, TP9_ERR_CAP) && unk == 0);
    CHECK(str_eq(str_make(ob, ol), STR("2 lines, 2 words, 10 bytes\n")));
    os_mem_free(ob);

    CHECK(note_pipe_run_builtin(STR("|wc"), STR("one\rtwo"), &ob, &ol, &unk, err, TP9_ERR_CAP) && unk == 0);
    CHECK(str_eq(str_make(ob, ol), STR("2 lines, 2 words, 7 bytes")));
    os_mem_free(ob);
}

static void test_tp9_pipe_undo_and_addr_space(NoteApp *app) {
    NoteTab *tab = note_app_active_tab(app);
    CHECK(tab != 0);
    if (!tab) return;

    /* Whole-document pipe must NOT corrupt before-state selection on Undo */
    doc_set_text_mem(&tab->doc, STR("banana\napple\n"));
    tab->doc.eol = NOTE_EOL_LF;
    doc_move_cursor(&tab->doc, TP9_CUR_MID, 0);
    CHECK(!tab->doc.has_sel && tab->doc.cursor == TP9_CUR_MID);
    CHECK(note_pipe_exec(app, STR("|sort"), TP9_T1));
    CHECK(doc_equals(&tab->doc, "apple\nbanana\n"));
    CHECK(!tab->doc.has_sel);
    CHECK(note_doc_undo(&tab->doc));
    CHECK(doc_equals(&tab->doc, "banana\napple\n"));
    CHECK(!tab->doc.has_sel && tab->doc.cursor == TP9_CUR_MID);

    /* Selection pipe preserves selection on apply, Undo, and Redo */
    doc_move_cursor(&tab->doc, TP9_SEL_LO, 0);
    doc_move_cursor(&tab->doc, TP9_SEL_HI, 1);
    CHECK(tab->doc.has_sel && tab->doc.sel_anchor == TP9_SEL_LO && tab->doc.cursor == TP9_SEL_HI);
    CHECK(note_pipe_exec(app, STR("|upper"), TP9_T2));
    CHECK(doc_equals(&tab->doc, "banana\nAPPLE\n"));
    CHECK(tab->doc.has_sel && tab->doc.sel_anchor == TP9_SEL_LO && tab->doc.cursor == TP9_SEL_HI);
    CHECK(note_doc_undo(&tab->doc));
    CHECK(doc_equals(&tab->doc, "banana\napple\n"));
    CHECK(tab->doc.has_sel && tab->doc.sel_anchor == TP9_SEL_LO && tab->doc.cursor == TP9_SEL_HI);
    CHECK(note_doc_redo(&tab->doc));
    CHECK(doc_equals(&tab->doc, "banana\nAPPLE\n"));
    CHECK(tab->doc.has_sel && tab->doc.sel_anchor == TP9_SEL_LO && tab->doc.cursor == TP9_SEL_HI);

    /* End-to-end CR-only doc preserves NOTE_EOL_CR through |sort */
    doc_set_text_mem(&tab->doc, STR("c\rb\ra\r"));
    tab->doc.eol = NOTE_EOL_CR;
    doc_move_cursor(&tab->doc, 0, 0);
    CHECK(note_pipe_exec(app, STR("|sort"), TP9_T3));
    CHECK(doc_equals(&tab->doc, "a\rb\rc\r"));

    /* Address bar "<current_path> |cmd" with whitespace before '|' */
    doc_set_text_mem(&tab->doc, STR("b\na\n"));
    tab->doc.eol = NOTE_EOL_LF;
    doc_move_cursor(&tab->doc, 0, 0);
    Str disp_cmd = str_fmt(&app->frame, "scratch://%s |sort",
                           tab->display_title[0] ? tab->display_title : "Scratch");
    note_nav_submit_addr(app, disp_cmd, TP9_T4);
    CHECK(doc_equals(&tab->doc, "a\nb\n"));

    Str disp_tab_cmd = str_fmt(&app->frame, "scratch://%s  \t |reverse",
                               tab->display_title[0] ? tab->display_title : "Scratch");
    note_nav_submit_addr(app, disp_tab_cmd, TP9_T5);
    CHECK(doc_equals(&tab->doc, "b\na\n"));
}

static void test_tp9_ui_zoom_df_escape_and_fastpaint(NoteApp *app, SwCanvas *cv, OS_Input *inp) {
    NoteTab *tab = note_app_active_tab(app);
    CHECK(tab != 0);
    if (!tab) return;

    /* 1. Frame ID increments + Address bar visible at zoom <= 80% */
    app->classic_menus = 1;
    app->zoom = TP9_ZOOM_75;
    mem_zero(inp, sizeof(*inp));
    inp->focused = 1;
    tp9_render(app, cv, inp, TP9_T0);
    const NoteAppV3State *v3 = note_app_v3_get(app);
    CHECK(v3 != 0 && v3->frame_id >= 1u);
    u64 fid1 = v3 ? v3->frame_id : 0u;
    CHECK(app->addr_bar_rect.w > 0 && app->addr_bar_rect.h >= TP9_MIN_ADDR_H);

    app->zoom = TP9_ZOOM_80;
    tp9_render(app, cv, inp, TP9_T0);
    CHECK(v3 != 0 && v3->frame_id == fid1 + 1u);
    CHECK(app->addr_bar_rect.w > 0 && app->addr_bar_rect.h >= TP9_MIN_ADDR_H);

    /* 2. skip_frame_id does not swallow next frame's input even when both frames have now_sec == 0.0 */
    app->zoom = TP9_ZOOM_100;
    tp9_render(app, cv, inp, TP9_T0);
    CHECK(note_nav_open_pipe_bar(app, TP9_T0));
    mem_zero(inp, sizeof(*inp));
    inp->focused = 1;
    mem_copy(inp->text_utf8, "sort", 4u);
    inp->text_len = 4;
    tp9_render(app, cv, inp, TP9_T0);
    WAddrBar *bar = (WAddrBar *)app->addr_bar;
    CHECK(bar != 0 && str_eq(textbox_str(&bar->box), STR("|sort")));

    /* 3. Entering Distraction-Free while Address Bar is focused closes dropdown & clears addr_bar_rect */
    CHECK(note_nav_focus_addr_bar(app, TP9_T1));
    CHECK(app->focus == FOCUS_ADDRESS && bar != 0 && bar->focused == 1 && bar->dropdown_open == 1);
    note_app_toggle_distraction_free(app);
    CHECK(app->distraction_free == 1 && app->focus == FOCUS_EDITOR && app->addr_bar_rect.w == 0);
    mem_zero(inp, sizeof(*inp));
    inp->focused = 1;
    tp9_render(app, cv, inp, TP9_T2);
    CHECK(bar->dropdown_open == 0 && bar->focused == 0);
    note_app_toggle_distraction_free(app);
    CHECK(app->distraction_free == 0);

    /* 4. Escape in POP_SESSIONS_QUICK / POP_SESSIONS / POP_THEME_STUDIO leaves Find & Help open */
    note_app_open_find(app, 0);
    note_help_float_set_open(app, 1, 0);
    CHECK(app->find_open == 1 && note_help_float_is_open(app) == 1);

    NotePopoverKind k_pops[] = { POP_SESSIONS_QUICK, POP_SESSIONS, POP_THEME_STUDIO };
    for (isize pi = 0; pi < countof(k_pops); ++pi) {
        note_app_toggle_popover(app, k_pops[pi]);
        CHECK(app->popover == k_pops[pi]);
        mem_zero(inp, sizeof(*inp));
        inp->focused = 1;
        inp->key_count = 1;
        inp->keys[0].key = OS_KEY_ESCAPE;
        tp9_render(app, cv, inp, TP9_T3 + (f64)pi);
        CHECK(app->popover == POP_NONE);
        CHECK(app->find_open == 1);
        CHECK(note_help_float_is_open(app) == 1);
    }
    note_help_float_set_open(app, 0, 0);
    app->find_open = 0;
    app->focus = FOCUS_EDITOR;

    /* 5. Paginated page mode note_app_center_cursor sets word_page_center_req */
    tab->word_mode = 1;
    tab->word_page_layout = 1;
    tab->doc_mode = NOTE_MODE_DOCUMENT;
    tab->doc_mode_manual = 1;
    tab->view_id = VIEW_RAW;
    note_app_center_cursor(app, tab);
    const NoteTabV3Ext *text_ext = note_tab_v3_get(tab);
    CHECK(text_ext != 0 && text_ext->word_page_center_req == 1);
    tab->word_mode = 0;
    tab->word_page_layout = 0;
    tab->doc_mode = NOTE_MODE_PLAIN;
    tab->doc_mode_manual = 0;

    /* 6. Popover fast-paint disabled while note_kbd_assign_is_open(app) */
    note_app_toggle_popover(app, POP_SETTINGS);
    app->status_msg[0] = 0;
    mem_zero(inp, sizeof(*inp));
    inp->focused = 1;
    tp9_render(app, cv, inp, TP9_T6);
    CHECK(app->pop_fast_paint.valid == 1);
    note_kbd_assign_open(app, CMD_SAVE, TP9_KBD_X, TP9_KBD_Y);
    CHECK(note_kbd_assign_is_open(app) == 1);
    tp9_render(app, cv, inp, TP9_T7);
    CHECK(app->pop_fast_paint.valid == 0);
    note_kbd_assign_close(app);
    note_app_close_popover(app, 1);

    /* 7. Toolbar width alignment: binary CSV omits Table button, MD-mode SVG avoids double subtraction */
    i32 bin_i = note_app_new_scratch_tab(app, 1);
    NoteTab *bt = &app->tabs[bin_i];
    bt->lang = SYN_LANG_CSV;
    bt->lang_manual = 1;
    bt->doc.is_binary = 1;
    i32 w_bin_csv = note_menu_expanded_toolbar_min_w(app, TP9_ZOOM_100, TP9_FONT_SM, TP9_GEAR_W, TP9_SEP_W, bt);
    bt->lang = SYN_LANG_PLAIN;
    i32 w_bin_plain = note_menu_expanded_toolbar_min_w(app, TP9_ZOOM_100, TP9_FONT_SM, TP9_GEAR_W, TP9_SEP_W, bt);
    CHECK(w_bin_csv == w_bin_plain);

    i32 md_i = note_app_new_scratch_tab(app, 1);
    NoteTab *mt = &app->tabs[md_i];
    mt->is_scratch = 0;
    cstr_copy_cstr(mt->path, PATH_CAP, "/tmp/plain.md");
    mt->lang = SYN_LANG_MARKDOWN;
    mt->lang_manual = 1;
    mt->doc_mode = NOTE_MODE_MARKDOWN;
    mt->doc_mode_manual = 1;
    app->classic_menus = 1;
    tp9_render(app, cv, inp, TP9_T8);
    i32 md_addr_w = app->addr_bar_rect.w;

    cstr_copy_cstr(mt->path, PATH_CAP, "/tmp/pic.svg");
    mt->lang = SYN_LANG_XML;
    mt->doc_mode = NOTE_MODE_MARKDOWN;
    mt->doc_mode_manual = 1;
    CHECK(note_tab_supports_visual_preview(mt) == 1);
    tp9_render(app, cv, inp, TP9_T8 + 1.0);
    CHECK(app->addr_bar_rect.w == md_addr_w);
}

static void run_plan9_bugs_tests(void) {
    test_tp9_pipe_quote_meta_and_cr();

    NoteApp *app = (NoteApp *)os_mem_calloc(1u, sizeof(NoteApp));
    OS_Input *inp = (OS_Input *)os_mem_calloc(1u, sizeof(OS_Input));
    u32 *fb = (u32 *)os_mem_calloc((usize)TP9_WIN_W * (usize)TP9_WIN_H, sizeof(u32));
    CHECK(app != 0 && inp != 0 && fb != 0);
    if (app && inp && fb) {
        note_app_init_opts(app, 0, 1);
        app->first_run_done = 1;
        SwCanvas cv = {0};
        canvas_init(&cv, fb, TP9_WIN_W, TP9_WIN_H);
        test_tp9_pipe_undo_and_addr_space(app);
        test_tp9_ui_zoom_df_escape_and_fastpaint(app, &cv, inp);
        note_app_shutdown(app);
    }
    os_mem_free(fb);
    os_mem_free(inp);
    os_mem_free(app);
}
