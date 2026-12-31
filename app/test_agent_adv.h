#pragma once

/*
 * app/test_agent_adv.h — Unit Tests for Prose-vs-Code Detection, Sticky Overlays,
 * Editable Keybindings, Cropped GET_FRAME, Progressive HELP, Diff/Lines/Patch &
 * Synthetic Input (Pure C11). Included by app/test_core.c.
 */

static void test_adv_step_frame(NoteApp *app, u32 *px, i32 w, i32 h, f64 now_sec) {
    SwCanvas cv;
    canvas_init(&cv, px, w, h);
    OS_Input *inp = (OS_Input *)os_mem_calloc(1, sizeof(OS_Input));
    CHECK(inp != 0);
    if (!inp) return;
    inp->win_w = w;
    inp->win_h = h;
    inp->visible = 1;
    inp->focused = 1;
    inp->mouse_x = IDX_NONE;
    inp->mouse_y = IDX_NONE;
    inp->exposed = 1;
    inp->refresh_hz = OS_HZ_DEFAULT;
    (void)note_app_update_and_render(app, inp, &cv, now_sec);
    os_mem_free(inp);
}

/* ---- 18a. Prose-vs-Code Language Detection ---- */

static void test_adv_lang_detect(void) {
    mock_vfs_reset();

    /* Plain English prose loaded with SQL/JS/Python keywords stays Plaintext */
    Str prose1 = STR(
        "We should select the right option from the list where the user "
        "can function normally and let them return to their work."
    );
    Str prose2 = STR(
        "I want to create a new function where we can select from recent "
        "files and let it update live."
    );
    CHECK(syn_detect_lang(prose1) == SYN_LANG_PLAIN);
    CHECK(syn_detect_lang(prose2) == SYN_LANG_PLAIN);

    /* Markdown bullets with English keywords detect as Markdown */
    Str md_bullets = STR(
        "* Make sure we select the best approach from the options\n"
        "* Let the user update their settings where needed\n"
    );
    CHECK(syn_detect_lang(md_bullets) == SYN_LANG_MARKDOWN);

    /* Real code snippets without a file extension */
    Str c_code = STR("#include <stdio.h>\nint main(void) { return 0; }\n");
    Str py_code = STR("def solve(xs):\n    for x in xs:\n        return x\n");
    Str js_code = STR("const fn = (a, b) => {\n  return a + b;\n};\n");
    Str sql_code = STR("SELECT id, name FROM users WHERE active = 1 ORDER BY id;\n");
    Str rs_code = STR("fn main() {\n    let mut x = 5;\n    println!(\"{}\", x);\n}\n");
    Str go_code = STR("package main\nimport \"fmt\"\nfunc main() { fmt.Println(\"hi\") }\n");
    Str json_code = STR("{\"key\": \"value\", \"num\": 42}");
    Str html_code = STR("<!DOCTYPE html><html><body>hi</body></html>");
    Str sh_code = STR("#!/bin/bash\nif [ -f \"$x\" ]; then echo hi; fi\n");

    CHECK(syn_detect_lang(c_code) == SYN_LANG_C);
    CHECK(syn_detect_lang(py_code) == SYN_LANG_PYTHON);
    CHECK(syn_detect_lang(js_code) == SYN_LANG_JS);
    CHECK(syn_detect_lang(sql_code) == SYN_LANG_SQL);
    CHECK(syn_detect_lang(rs_code) == SYN_LANG_RUST);
    CHECK(syn_detect_lang(go_code) == SYN_LANG_GO);
    CHECK(syn_detect_lang(json_code) == SYN_LANG_JSON);
    CHECK(syn_detect_lang(html_code) == SYN_LANG_HTML);
    CHECK(syn_detect_lang(sh_code) == SYN_LANG_SHELL);

    /* Scratch tab auto-detects C/Markdown when !lang_manual, stays Plain for prose, preserves manual */
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app != 0);
    note_app_init(app);
    NoteTab *t = note_app_active_tab(app);
    CHECK(t != 0 && t->is_scratch == 1 && t->lang == SYN_LANG_PLAIN && t->lang_manual == 0);

    doc_set_text_mem(&t->doc, prose1);
    note_app_refresh_tab_meta(app, t);
    CHECK(t->lang == SYN_LANG_PLAIN && t->lang_manual == 0);

    doc_set_text_mem(&t->doc, c_code);
    note_app_refresh_tab_meta(app, t);
    CHECK(t->lang == SYN_LANG_C && t->lang_manual == 0);

    doc_set_text_mem(&t->doc, md_bullets);
    note_app_refresh_tab_meta(app, t);
    CHECK(t->lang == SYN_LANG_MARKDOWN && t->lang_manual == 0);

    t->lang = SYN_LANG_RUST;
    t->lang_manual = 1;
    doc_set_text_mem(&t->doc, c_code);
    note_app_refresh_tab_meta(app, t);
    CHECK(t->lang == SYN_LANG_RUST && t->lang_manual == 1);

    note_app_shutdown(app);
    os_mem_free(app);
}

/* ---- 18b. Sticky Offset-Tracked Overlays ---- */

static void test_adv_sticky_overlays(void) {
    mock_vfs_reset();
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    char *resp_buf = (char *)os_mem_alloc(65536);
    CHECK(app != 0 && resp_buf != 0);
    note_app_init(app);

    NoteTab *t = note_app_active_tab(app);
    CHECK(t != 0 && t->doc.on_edit != 0);
    /* Line 1: "line one\n" (9 bytes), Line 2: "alpha target beta\n" (offsets 9..26) */
    doc_set_text_mem(&t->doc, STR("line one\nalpha target beta\nline three\n"));

    StrBuf out = sb_from_buf(resp_buf, 65536);
    b32 quit = 0;
    CHECK(note_agent_exec_batch(app, STR("OVERLAY_ADD 2 6 12 warn \"Target\"; END"), &out, &quit, 10.0));
    CHECK(app->overlay_count == 1);
    CHECK(app->overlays[0].anchored == 1);
    CHECK(app->overlays[0].line == 1);
    CHECK(app->overlays[0].start_off == 15);
    CHECK(app->overlays[0].end_off == 21);
    CHECK(app->overlays[0].col_start == 6 && app->overlays[0].col_end == 12);

    /* Insert 2 lines above line 2 -> overlay shifts from line 2 (idx 1) to line 4 (idx 3) via on_edit */
    doc_move_cursor(&t->doc, 0, 0);
    CHECK(doc_insert_text(&t->doc, STR("pre1\npre2\n"), 11.0, 0));
    CHECK(app->overlay_count == 1);
    CHECK(app->overlays[0].line == 3);
    CHECK(app->overlays[0].start_off == 25);
    CHECK(app->overlays[0].end_off == 31);
    CHECK(app->overlays[0].col_start == 6 && app->overlays[0].col_end == 12);

    /* Delete text swallowing the overlay span -> overlay cleanly removed */
    doc_move_cursor(&t->doc, 24, 0);
    doc_move_cursor(&t->doc, 32, 1);
    CHECK(doc_delete(&t->doc, 0, 12.0));
    CHECK(app->overlay_count == 0);
    CHECK(app->overlay_cur == IDX_NONE);

    /* Two overlays: swallow the first -> second survives and overlay_cur stays valid */
    out = sb_from_buf(resp_buf, 65536);
    Str add_two = STR(
        "OVERLAY_ADD 1 0 4 info \"First\";"
        "OVERLAY_ADD 5 0 4 err \"Second\";"
        "END"
    );
    CHECK(note_agent_exec_batch(app, add_two, &out, &quit, 13.0));
    CHECK(app->overlay_count == 2);
    CHECK(app->overlays[0].line == 0 && app->overlays[1].line == 4);
    CHECK(app->overlay_cur == 0);

    /* Delete line 1 completely (swallows first overlay "pre1\n") */
    doc_move_cursor(&t->doc, 0, 0);
    doc_move_cursor(&t->doc, 5, 1);
    CHECK(doc_delete(&t->doc, 0, 14.0));
    CHECK(app->overlay_count == 1);
    CHECK(cstr_eq(app->overlays[0].label, "Second"));
    CHECK(app->overlays[0].line == 3);
    CHECK(app->overlay_cur >= 0 && app->overlay_cur < app->overlay_count);

    /* Move/swap lines (Alt+Up / Alt+Down) carries inlays with their lines */
    doc_set_text_mem(&t->doc, STR("first\nsecond\nthird\n"));
    note_overlays_clear(app);
    out = sb_from_buf(resp_buf, 65536);
    CHECK(note_agent_exec_batch(app, STR("GET_TEXT; END"), &out, &quit, 14.5));
    Str gt_r = str_make(out.buf, out.len);
    CHECK(str_find_nocase_from(gt_r, STR("OK GET_TEXT bytes=19"), 0) >= 0);
    CHECK(str_find_nocase_from(gt_r, STR("first\nsecond\nthird\n"), 0) >= 0);

    out = sb_from_buf(resp_buf, 65536);
    Str add_swap = STR(
        "OVERLAY_ADD 1 0 0 info \"L1\";"
        "OVERLAY_ADD 2 0 6 warn \"L2\";"
        "OVERLAY_ADD 3 0 0 hint \"L3\";"
        "END"
    );
    CHECK(note_agent_exec_batch(app, add_swap, &out, &quit, 15.0));
    CHECK(app->overlay_count == 3);
    CHECK(app->overlays[0].line == 0 && app->overlays[1].line == 1 && app->overlays[2].line == 2);

    /* Move line 2 up -> swaps lines 1 and 2, carrying both inlays */
    doc_move_cursor(&t->doc, doc_offset_from_line(&t->doc, 1), 0);
    CHECK(doc_move_lines(&t->doc, -1, 15.5));
    CHECK(app->overlay_count == 3);
    CHECK(cstr_eq(app->overlays[0].label, "L1") && app->overlays[0].line == 1);
    CHECK(cstr_eq(app->overlays[1].label, "L2") && app->overlays[1].line == 0);
    CHECK(cstr_eq(app->overlays[2].label, "L3") && app->overlays[2].line == 2);

    /* Move line 1 (now "second", L2) down twice -> moves to line 3 (idx 2) */
    CHECK(doc_move_lines(&t->doc, 1, 16.0));
    CHECK(doc_move_lines(&t->doc, 1, 16.5));
    CHECK(app->overlay_count == 3);
    CHECK(cstr_eq(app->overlays[0].label, "L1") && app->overlays[0].line == 0);
    CHECK(cstr_eq(app->overlays[1].label, "L2") && app->overlays[1].line == 2);
    CHECK(cstr_eq(app->overlays[2].label, "L3") && app->overlays[2].line == 1);

    /* Drag-move range carries overlay with moved span */
    doc_set_text_mem(&t->doc, STR("alpha bravo charlie\n"));
    note_overlays_clear(app);
    out = sb_from_buf(resp_buf, 65536);
    CHECK(note_agent_exec_batch(app, STR("OVERLAY_ADD 1 6 11 warn \"Bravo\"; END"), &out, &quit, 17.0));
    CHECK(app->overlay_count == 1 && app->overlays[0].col_start == 6 && app->overlays[0].col_end == 11);
    CHECK(doc_move_range(&t->doc, 6, 11, 19, 0, 17.5));
    CHECK(app->overlay_count == 1);
    CHECK(app->overlays[0].start_off == 14 && app->overlays[0].end_off == 19);
    CHECK(app->overlays[0].col_start == 14 && app->overlays[0].col_end == 19);

    note_app_shutdown(app);
    os_mem_free(app);
    os_mem_free(resp_buf);
}

/* ---- 18c. Editable Keybindings, Conflict Detection & INI Persistence ---- */

static void test_adv_keybinds(void) {
    mock_vfs_reset();

    /* Format / parse round-trip */
    struct {
        OS_Key      key;
        u32         mods;
        b32         unbound;
        const char *expect;
    } cases[] = {
        { OS_KEY_S,      OS_MOD_CTRL | OS_MOD_SHIFT, 0, "Ctrl+Shift+S" },
        { OS_KEY_F11,    0,                          0, "F11" },
        { OS_KEY_RETURN, OS_MOD_ALT,                 0, "Alt+Enter" },
        { OS_KEY_PLUS,   OS_MOD_CTRL,                0, "Ctrl++" },
        { OS_KEY_NONE,   0,                          1, "None" },
    };
    char kbuf[64];
    for (isize i = 0; i < countof(cases); ++i) {
        Str formatted = note_keybinds_format(cases[i].key, cases[i].mods, cases[i].unbound,
                                             kbuf, (isize)sizeof(kbuf));
        CHECK(str_eq(formatted, str_from_cstr(cases[i].expect)));
        OS_Key pk = OS_KEY_NONE;
        u32 pm = 0;
        b32 punb = 0;
        CHECK(note_keybinds_parse(formatted, &pk, &pm, &punb));
        CHECK(pk == cases[i].key && pm == cases[i].mods && punb == cases[i].unbound);
    }
    CHECK(!note_keybinds_parse(STR("Ctrl+NotAKey"), 0, 0, 0));

    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app != 0);
    note_app_init(app);

    /* Override CMD_SAVE to Ctrl+Shift+K -> new chord fires CMD_SAVE, old Ctrl+S does not */
    note_keybinds_set(app, CMD_SAVE, OS_KEY_K, OS_MOD_CTRL | OS_MOD_SHIFT, 0);
    CHECK(note_cmd_match_key_app(app, OS_KEY_K, OS_MOD_CTRL | OS_MOD_SHIFT, FOCUS_EDITOR) == CMD_SAVE);
    CHECK(note_cmd_match_key_app(app, OS_KEY_S, OS_MOD_CTRL, FOCUS_EDITOR) == CMD_NONE);

    /* Unbinding CMD_SAVE -> neither chord matches */
    note_keybinds_set(app, CMD_SAVE, OS_KEY_NONE, 0, 1);
    CHECK(note_cmd_match_key_app(app, OS_KEY_K, OS_MOD_CTRL | OS_MOD_SHIFT, FOCUS_EDITOR) == CMD_NONE);
    CHECK(note_cmd_match_key_app(app, OS_KEY_S, OS_MOD_CTRL, FOCUS_EDITOR) == CMD_NONE);

    /* Conflict detection: bind CMD_OPEN_FILE to default Ctrl+S after resetting CMD_SAVE */
    note_keybinds_reset(app, CMD_SAVE);
    u32 other = CMD_NONE;
    CHECK(note_keybinds_conflict_count(app, CMD_SAVE, &other) == 0);
    note_keybinds_set(app, CMD_OPEN_FILE, OS_KEY_S, OS_MOD_CTRL, 0);
    CHECK(note_keybinds_conflict_count(app, CMD_OPEN_FILE, &other) >= 1 && other == CMD_SAVE);
    CHECK(note_keybinds_conflict_count(app, CMD_SAVE, &other) >= 1 && other == CMD_OPEN_FILE);

    /* Two custom overrides colliding on an unused chord Ctrl+Shift+J */
    note_keybinds_reset_all(app);
    note_keybinds_set(app, CMD_SAVE, OS_KEY_J, OS_MOD_CTRL | OS_MOD_SHIFT, 0);
    note_keybinds_set(app, CMD_FIND, OS_KEY_J, OS_MOD_CTRL | OS_MOD_SHIFT, 0);
    CHECK(note_keybinds_conflict_count(app, CMD_SAVE, &other) == 1 && other == CMD_FIND);
    CHECK(note_keybinds_conflict_count(app, CMD_FIND, &other) == 1 && other == CMD_SAVE);

    /* INI persistence across NoteApp reload */
    note_keybinds_reset(app, CMD_FIND);
    note_keybinds_set(app, CMD_SAVE, OS_KEY_K, OS_MOD_CTRL | OS_MOD_SHIFT, 0);
    note_keybinds_set(app, CMD_OPEN_FILE, OS_KEY_NONE, 0, 1);
    CHECK(note_app_save_config(app));
    note_app_shutdown(app);
    os_mem_free(app);

    NoteApp *app2 = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app2 != 0);
    note_app_init(app2);
    OS_Key gk = OS_KEY_NONE;
    u32 gm = 0;
    b32 gunb = 0;
    CHECK(note_keybinds_get(app2, CMD_SAVE, &gk, &gm, &gunb));
    CHECK(gk == OS_KEY_K && gm == (OS_MOD_CTRL | OS_MOD_SHIFT) && gunb == 0);
    CHECK(note_keybinds_get(app2, CMD_OPEN_FILE, &gk, &gm, &gunb) && gunb == 1);
    CHECK(note_cmd_match_key_app(app2, OS_KEY_K, OS_MOD_CTRL | OS_MOD_SHIFT, FOCUS_EDITOR) == CMD_SAVE);
    CHECK(note_cmd_match_key_app(app2, OS_KEY_O, OS_MOD_CTRL, FOCUS_EDITOR) == CMD_NONE);

    /* Resetting & saving clears overrides on reload */
    note_keybinds_reset_all(app2);
    CHECK(note_app_save_config(app2));
    note_app_shutdown(app2);
    os_mem_free(app2);

    NoteApp *app3 = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app3 != 0);
    note_app_init(app3);
    CHECK(app3->keybind_count == 0);
    CHECK(note_cmd_match_key_app(app3, OS_KEY_S, OS_MOD_CTRL, FOCUS_EDITOR) == CMD_SAVE);
    CHECK(note_cmd_match_key_app(app3, OS_KEY_O, OS_MOD_CTRL, FOCUS_EDITOR) == CMD_OPEN_FILE);
    note_app_shutdown(app3);
    os_mem_free(app3);
}

/* ---- 18d. Cropped GET_FRAME + Progressive HELP ---- */

static void test_adv_frame_and_help(void) {
    mock_vfs_reset();
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    char *resp_buf = (char *)os_mem_alloc(65536);
    const i32 fb_w = 640;
    const i32 fb_h = 480;
    u32 *fb_px = (u32 *)os_mem_calloc((usize)fb_w * (usize)fb_h, sizeof(u32));
    CHECK(app != 0 && resp_buf != 0 && fb_px != 0);
    note_app_init(app);

    /* Progressive HELP categories, commands & error case */
    StrBuf out = sb_from_buf(resp_buf, 65536);
    b32 quit = 0;
    Str help_ok_batch = STR(
        "HELP;"
        "HELP edit;"
        "HELP PATCH_BEGIN;"
        "HELP overlays;"
        "HELP input;"
        "HELP diff;"
        "END"
    );
    CHECK(note_agent_exec_batch(app, help_ok_batch, &out, &quit, 20.0));
    Str hr = str_make(out.buf, out.len);
    CHECK(str_find_nocase_from(hr, STR("OK HELP\n"), 0) >= 0);
    CHECK(str_find_nocase_from(hr, STR("PATCH_BEGIN"), 0) >= 0);
    CHECK(str_find_nocase_from(hr, STR("OK HELP topic=edit"), 0) >= 0);
    CHECK(str_find_nocase_from(hr, STR("OK HELP topic=PATCH_BEGIN"), 0) >= 0);
    CHECK(str_find_nocase_from(hr, STR("OVERLAY_ADD"), 0) >= 0);
    CHECK(str_find_nocase_from(hr, STR("OK HELP topic=overlays"), 0) >= 0);
    CHECK(str_find_nocase_from(hr, STR("INPUT_CLICK"), 0) >= 0);
    CHECK(str_find_nocase_from(hr, STR("OK HELP topic=input"), 0) >= 0);
    CHECK(str_find_nocase_from(hr, STR("GET_DIFF"), 0) >= 0);
    CHECK(str_find_nocase_from(hr, STR("OK HELP topic=diff"), 0) >= 0);

    out = sb_from_buf(resp_buf, 65536);
    CHECK(!note_agent_exec_batch(app, STR("HELP nonexistent; END"), &out, &quit, 21.0));
    CHECK(str_find_nocase_from(str_make(out.buf, out.len), STR("ERR HELP"), 0) >= 0);

    /* Render a real offscreen frame so anchors.editor_rect is valid, then test cropped GET_FRAME */
    test_adv_step_frame(app, fb_px, fb_w, fb_h, 22.0);
    CHECK(app->anchors.editor_rect.w > 0 && app->anchors.editor_rect.h > 0);
    i32 ed_w = app->anchors.editor_rect.w;
    i32 ed_h = app->anchors.editor_rect.h;

    out = sb_from_buf(resp_buf, 65536);
    Str frame_batch = STR(
        "GET_FRAME /work/crop.png 10 10 100 80;"
        "GET_FRAME /work/ed.png editor;"
        "END"
    );
    CHECK(note_agent_exec_batch_ex(app, frame_batch, &out, &quit, 23.0, fb_px, fb_w, fb_h));
    Str fr = str_make(out.buf, out.len);
    CHECK(str_find_nocase_from(fr, STR("OK GET_FRAME path=/work/crop.png w=100 h=80 bytes=8"), 0) >= 0);
    char ed_expect[128];
    cstr_fmt(ed_expect, (isize)sizeof(ed_expect),
             "OK GET_FRAME path=/work/ed.png w=%d h=%d bytes=8", ed_w, ed_h);
    CHECK(str_find_nocase_from(fr, str_from_cstr(ed_expect), 0) >= 0);
    MockVfsFile *f_crop = mock_vfs_find("/work/crop.png");
    MockVfsFile *f_ed = mock_vfs_find("/work/ed.png");
    CHECK(f_crop != 0 && f_crop->len > 0);
    CHECK(f_ed != 0 && f_ed->len > 0);

    /* Invalid crop / unknown region return ERR */
    out = sb_from_buf(resp_buf, 65536);
    CHECK(!note_agent_exec_batch_ex(app, STR("GET_FRAME /work/bad.png bogus; END"),
                                    &out, &quit, 24.0, fb_px, fb_w, fb_h));
    CHECK(str_find_nocase_from(str_make(out.buf, out.len), STR("ERR GET_FRAME"), 0) >= 0);

    note_app_shutdown(app);
    os_mem_free(fb_px);
    os_mem_free(app);
    os_mem_free(resp_buf);
}

/* ---- 18e. MARK, GET_DIFF, GET_LINES numbered=1 & Atomic Multi-Span PATCH ---- */

static void test_adv_diff_lines_patch(void) {
    mock_vfs_reset();
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    char *resp_buf = (char *)os_mem_alloc(65536);
    CHECK(app != 0 && resp_buf != 0);
    note_app_init(app);

    NoteTab *t = note_app_active_tab(app);
    CHECK(t != 0);
    doc_set_text_mem(&t->doc, STR("one\ntwo\nthree\nfour\nfive\n"));

    /* MARK, edit line 2, add line 6, GET_DIFF & GET_LINES numbered=1 */
    StrBuf out = sb_from_buf(resp_buf, 65536);
    b32 quit = 0;
    Str diff_batch = STR(
        "MARK;"
        "PUT_LINE 2 \"TWO_EDITED\";"
        "APPEND \"six\\n\";"
        "GET_DIFF;"
        "GET_LINES 1 3 numbered=1;"
        "END"
    );
    CHECK(note_agent_exec_batch(app, diff_batch, &out, &quit, 30.0));
    Str dr = str_make(out.buf, out.len);
    CHECK(str_find_nocase_from(dr, STR("OK MARK"), 0) >= 0);
    CHECK(str_find_nocase_from(dr, STR("OK DIFF"), 0) >= 0);
    CHECK(str_find(dr, STR("-2: two\n")) >= 0);
    CHECK(str_find(dr, STR("+2: TWO_EDITED\n")) >= 0);
    CHECK(str_find(dr, STR("+6: six\n")) >= 0);
    CHECK(str_find(dr, STR("1: one\n2: TWO_EDITED\n3: three\n")) >= 0);
    CHECK(str_find_nocase_from(dr, STR("OK GET_LINES start=1 end=3 count=3"), 0) >= 0);

    /* Atomic multi-span PATCH: both spans applied & reverted by a single UNDO */
    doc_set_text_mem(&t->doc, STR("aaa 111\nbbb 222\nccc 333\n"));
    out = sb_from_buf(resp_buf, 65536);
    Str patch_batch = STR(
        "PATCH_BEGIN;"
        "SPAN 1 0 3 @3\nFOO;"
        "SPAN 3 0 3 @3\nBAR;"
        "PATCH_END;"
        "END"
    );
    CHECK(note_agent_exec_batch(app, patch_batch, &out, &quit, 31.0));
    CHECK(str_find_nocase_from(str_make(out.buf, out.len), STR("OK PATCH spans=2"), 0) >= 0);
    CHECK(doc_equals(&t->doc, "FOO 111\nbbb 222\nBAR 333\n"));

    /* Single undo reverts BOTH spans atomically */
    CHECK(note_doc_undo(&t->doc));
    CHECK(doc_equals(&t->doc, "aaa 111\nbbb 222\nccc 333\n"));
    CHECK(note_doc_redo(&t->doc));
    CHECK(doc_equals(&t->doc, "FOO 111\nbbb 222\nBAR 333\n"));

    /* Overlapping spans -> ERR returned and document bytes remain completely unchanged */
    out = sb_from_buf(resp_buf, 65536);
    Str bad_patch = STR(
        "PATCH_BEGIN;"
        "SPAN 1 0 4 @2\nXX;"
        "SPAN 1 2 6 @2\nYY;"
        "PATCH_END;"
        "END"
    );
    CHECK(!note_agent_exec_batch(app, bad_patch, &out, &quit, 32.0));
    CHECK(str_find_nocase_from(str_make(out.buf, out.len), STR("ERR PATCH_END overlapping spans"), 0) >= 0);
    CHECK(doc_equals(&t->doc, "FOO 111\nbbb 222\nBAR 333\n"));

    note_app_shutdown(app);
    os_mem_free(app);
    os_mem_free(resp_buf);
}

/* ---- 18f. Synthetic Input Injection (INPUT_*) ---- */

static void test_adv_synth_input(void) {
    mock_vfs_reset();
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    char *resp_buf = (char *)os_mem_alloc(65536);
    const i32 fb_w = 640;
    const i32 fb_h = 480;
    u32 *fb_px = (u32 *)os_mem_calloc((usize)fb_w * (usize)fb_h, sizeof(u32));
    CHECK(app != 0 && resp_buf != 0 && fb_px != 0);
    note_app_init(app);

    /* Prime layout rects */
    test_adv_step_frame(app, fb_px, fb_w, fb_h, 40.0);

    /* INPUT_TEXT @5\nhello -> has_synth_inp == 1, stepping 1 frame inserts "hello" */
    StrBuf out = sb_from_buf(resp_buf, 65536);
    b32 quit = 0;
    CHECK(note_agent_exec_batch(app, STR("INPUT_TEXT @5\nhello; END"), &out, &quit, 41.0));
    CHECK(str_find_nocase_from(str_make(out.buf, out.len), STR("OK INPUT_TEXT bytes=5"), 0) >= 0);
    CHECK(app->has_synth_inp == 1);

    test_adv_step_frame(app, fb_px, fb_w, fb_h, 41.1);
    NoteTab *t = note_app_active_tab(app);
    CHECK(t != 0 && doc_equals(&t->doc, "hello"));
    CHECK(app->has_synth_inp == 0);

    /* INPUT_KEY enter + INPUT_MOVE + INPUT_SCROLL */
    out = sb_from_buf(resp_buf, 65536);
    CHECK(note_agent_exec_batch(app, STR("INPUT_KEY enter; INPUT_MOVE 180 140; INPUT_SCROLL 0 -2; END"),
                                &out, &quit, 42.0));
    CHECK(app->has_synth_inp == 1 && app->has_synth_mouse == 1);
    test_adv_step_frame(app, fb_px, fb_w, fb_h, 42.1);
    CHECK(doc_equals(&t->doc, "hello\n"));
    CHECK(app->last_mouse_x == 180 && app->last_mouse_y == 140 && app->last_mouse_in == 1);
    CHECK(app->has_synth_inp == 0);

    /* INPUT_CLICK 200 200 left -> press on frame 1, release on frame 2, both cleared cleanly */
    out = sb_from_buf(resp_buf, 65536);
    CHECK(note_agent_exec_batch(app, STR("INPUT_CLICK 200 200 left; END"), &out, &quit, 43.0));
    CHECK(str_find_nocase_from(str_make(out.buf, out.len), STR("OK INPUT_CLICK x=200 y=200 btn=left"), 0) >= 0);
    CHECK(app->has_synth_inp == 1);
    CHECK(app->synth_click_release_pending == 1);

    test_adv_step_frame(app, fb_px, fb_w, fb_h, 43.1);
    CHECK(app->has_synth_inp == 0);
    CHECK(app->synth_click_release_pending == 1);
    CHECK(app->last_mouse_x == 200 && app->last_mouse_y == 200);

    test_adv_step_frame(app, fb_px, fb_w, fb_h, 43.2);
    CHECK(app->has_synth_inp == 0);
    CHECK(app->synth_click_release_pending == 0);

    note_app_shutdown(app);
    os_mem_free(fb_px);
    os_mem_free(app);
    os_mem_free(resp_buf);
}

static void run_agent_adv_tests(void) {
    test_adv_lang_detect();
    test_adv_sticky_overlays();
    test_adv_keybinds();
    test_adv_frame_and_help();
    test_adv_diff_lines_patch();
    test_adv_synth_input();
    CHECK(g_mock_open_maps == 0);
    mock_vfs_reset();
}
