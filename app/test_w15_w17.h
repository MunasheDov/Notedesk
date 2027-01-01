#pragma once

/*
 * app/test_w15_w17.h — High-ROI Unit & Fault/Boundary Tests for Waves 15–17 (Pure C11).
 *
 * Included by app/test_core.c. Zero libc/POSIX headers, kit scalar types only,
 * Win64 -Wstack-usage=4096 safe, fast, 0 ASan/UBSan/LSan leaks.
 *
 * Groups:
 *  1. Large-File Ctrl+F Match Count (3.5 MB), Tab-Switch Cache & Repeat Wrap-Lock
 *  2. Drag-Selection Progressive Auto-Scroll Curve (monotonic, gentle, fast, capped)
 *  3. Close Last Tab Quits App (no phantom scratch tab)
 *  4. Pretty Print Formatters (JSON/XML/CSS/SQL/CSV/Markdown) & Format-on-Save
 *  5. New Syntax Languages & .log Structured CSV Table
 *  6. PE32+ & ELF64 Binary Inspector Parser + Truncated/Adversarial Fuzz
 *  7. New Codecs (PDF Export->Import, Encrypted PDF, MOBI Uncomp/LZ77/DRM, DjVu, EPUB Edit)
 *  8. SQLite Live Expression Evaluator (Safety Gate + Pure-C Fallback Evaluator)
 *  9. Smart Defaults & Settings Cross-Links
 */

#include "app/note_modes.h"
#include "app/note_bin_parse.h"

/* ---- Shared Headless Render & Binary Writer Helpers ---- */

static void w15_wr16_be(u8 *p, u16 v) {
    p[0] = (u8)((v >> 8u) & 0xFFu);
    p[1] = (u8)(v & 0xFFu);
}

static void w15_wr24_be(u8 *p, u32 v) {
    p[0] = (u8)((v >> 16u) & 0xFFu);
    p[1] = (u8)((v >> 8u) & 0xFFu);
    p[2] = (u8)(v & 0xFFu);
}

static void w15_wr32_be(u8 *p, u32 v) {
    p[0] = (u8)((v >> 24u) & 0xFFu);
    p[1] = (u8)((v >> 16u) & 0xFFu);
    p[2] = (u8)((v >> 8u) & 0xFFu);
    p[3] = (u8)(v & 0xFFu);
}

static void w15_wr64_le(u8 *p, u64 v) {
    tc_wr32(p, (u32)(v & 0xFFFFFFFFull));
    tc_wr32(p + 4, (u32)((v >> 32u) & 0xFFFFFFFFull));
}

static NoteApp *w15_app_new(void) {
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    if (!app) return 0;
    note_app_init_opts(app, 0, 1);
    app->first_run_done = 1;
    app->skip_bg_in_render = 1;
    return app;
}

static void w15_app_free(NoteApp *app) {
    if (!app) return;
    note_app_shutdown(app);
    os_mem_free(app);
}

static b32 w15_render_frame(NoteApp *app, u32 *px, i32 w, i32 h, const OS_Input *inp, f64 now_sec) {
    SwCanvas c = {0};
    canvas_init(&c, px, w, h);
    return note_app_update_and_render(app, inp, &c, now_sec);
}

/* ---- 1. Large-File Ctrl+F Match Count, Tab-Switch Cache & Repeat Wrap-Lock ---- */

static void test_w15_find_large_cache_and_wraplock(void) {
    mock_vfs_reset();

    /* 3.5 MiB doc with NEEDLE_AT_END strictly past byte 3 MiB */
    const isize total_sz = 3584 * 1024;
    const isize needle_off = 3 * 1024 * 1024 + 128;
    u8 *big = (u8 *)os_mem_alloc((usize)total_sz);
    CHECK(big != 0);
    if (big) {
        mem_set(big, 'a', (usize)total_sz);
        for (isize i = 63; i < total_sz; i += 64) big[i] = '\n';
        Str needle = STR("NEEDLE_AT_END");
        big[needle_off - 1] = ' ';
        mem_copy(big + needle_off, needle.data, (usize)needle.len);
        big[needle_off + needle.len] = ' ';
        CHECK(mock_vfs_put("/work/big35mb.txt", big, total_sz));
        os_mem_free(big);
    }

    NoteDoc d;
    doc_init(&d);
    char err[ERR_CAP];
    CHECK(doc_open_file(&d, "/work/big35mb.txt", err, ERR_CAP));
    CHECK(d.total_bytes == (i64)total_sz);

    b32 capped = 1;
    i32 cnt = doc_count_matches_ex2(&d, STR("NEEDLE_AT_END"), 1, 0, NOTE_MAX_FIND_COUNT, &capped);
    CHECK(cnt == 1);
    CHECK(capped == 0);

    capped = 1;
    CHECK(doc_count_matches_ex2(&d, STR("needle_at_end"), 0, 1, NOTE_MAX_FIND_COUNT, &capped) == 1);
    CHECK(capped == 0);

    capped = 1;
    CHECK(doc_count_matches_ex2(&d, STR("ABSENT_TOKEN_XYZ"), 1, 0, NOTE_MAX_FIND_COUNT, &capped) == 0);
    CHECK(capped == 0);
    doc_free(&d);
    CHECK(g_mock_open_maps == 0);

    /* Tab-switch find count cache + Repeat wrap-lock (forward & backward) */
    NoteApp *app = w15_app_new();
    CHECK(app != 0);
    if (!app) return;

    NoteTab *t0 = note_app_active_tab(app);
    doc_set_text_mem(&t0->doc, STR("foo one foo"));
    t0->doc.edit_gen = 7;

    i32 idx1 = note_app_new_scratch_tab(app, 0);
    CHECK(idx1 == 1);
    NoteTab *t1 = &app->tabs[1];
    doc_set_text_mem(&t1->doc, STR("foo only"));
    t1->doc.edit_gen = 7;

    app->find_open = 1;
    textbox_set(&app->find_box, STR("foo"));

    const i32 fw = 640;
    const i32 fh = 320;
    u32 *px = (u32 *)os_mem_calloc((usize)fw * (usize)fh, sizeof(u32));
    CHECK(px != 0);
    if (px) {
        OS_Input inp = {0};
        inp.focused = 1;
        inp.refresh_hz = 60.0f;

        app->active_tab = 0;
        (void)w15_render_frame(app, px, fw, fh, &inp, 1.0);
        CHECK(app->find_match_count == 2);
        CHECK(app->find_count_tab_uid == t0->tab_uid);

        /* Switch to tab 1 with identical edit_gen: cache must recompute! */
        app->active_tab = 1;
        (void)w15_render_frame(app, px, fw, fh, &inp, 1.1);
        CHECK(app->find_match_count == 1);
        CHECK(app->find_count_tab_uid == t1->tab_uid);
        os_mem_free(px);
    }

    /* Repeat wrap-lock via CMD_FIND_NEXT / CMD_FIND_PREV */
    app->active_tab = 0;
    t0 = note_app_active_tab(app);
    doc_set_text_mem(&t0->doc, STR("alpha beta alpha gamma alpha"));
    textbox_set(&app->find_box, STR("alpha"));
    doc_move_cursor(&t0->doc, 0, 0);

    CHECK(note_cmd_exec_ex(app, CMD_FIND_NEXT, 2.0, 0));
    CHECK(t0->doc.sel_anchor == 0 && t0->doc.cursor == 5 && app->find_wrap_locked == 0);
    CHECK(note_cmd_exec_ex(app, CMD_FIND_NEXT, 2.1, 0));
    CHECK(t0->doc.sel_anchor == 11 && t0->doc.cursor == 16 && app->find_wrap_locked == 0);
    CHECK(note_cmd_exec_ex(app, CMD_FIND_NEXT, 2.2, 0));
    CHECK(t0->doc.sel_anchor == 23 && t0->doc.cursor == 28 && app->find_wrap_locked == 0);

    /* Key-repeat at last match must lock without wrapping */
    CHECK(note_cmd_exec_ex(app, CMD_FIND_NEXT, 2.3, 1));
    CHECK(t0->doc.sel_anchor == 23 && t0->doc.cursor == 28);
    CHECK(app->find_wrap_locked == 1 && app->find_wrap_lock_dir == 1);

    /* Fresh press wraps cleanly to first match and clears lock */
    CHECK(note_cmd_exec_ex(app, CMD_FIND_NEXT, 2.4, 0));
    CHECK(t0->doc.sel_anchor == 0 && t0->doc.cursor == 5);
    CHECK(app->find_wrap_locked == 0 && app->find_wrap_lock_dir == 0);

    /* Key-repeat backward at first match must lock without wrapping */
    CHECK(note_cmd_exec_ex(app, CMD_FIND_PREV, 2.5, 1));
    CHECK(t0->doc.sel_anchor == 0 && t0->doc.cursor == 5);
    CHECK(app->find_wrap_locked == 1 && app->find_wrap_lock_dir == -1);

    /* Fresh backward press wraps cleanly to last match and clears lock */
    CHECK(note_cmd_exec_ex(app, CMD_FIND_PREV, 2.6, 0));
    CHECK(t0->doc.sel_anchor == 23 && t0->doc.cursor == 28);
    CHECK(app->find_wrap_locked == 0 && app->find_wrap_lock_dir == 0);

    w15_app_free(app);
    mock_vfs_reset();
}

/* ---- 2. Drag-Selection Progressive Auto-Scroll Curve ---- */

static f32 w15_measure_autoscroll(NoteApp *app, u32 *px, i32 w, i32 h, i32 over, f32 dpi) {
    NoteTab *t = note_app_active_tab(app);
    app->dpi_scale = dpi;
    app->focus = FOCUS_EDITOR;
    app->last_render_sec = 0.0;
    t->top_line = 0;
    t->top_subrow = 0;
    t->scroll_px_off = 0.0f;
    t->scroll_rem_px = 0.0f;
    t->scroll_vel_px = 0.0f;
    t->selecting_text = 1;
    t->selecting_dragged = 1;
    t->click_count = 1;

    OS_Input inp = {0};
    inp.focused = 1;
    inp.refresh_hz = 60.0f;
    inp.btn_down[OS_MBTN_LEFT] = 1;
    inp.mouse_x = 40;
    inp.mouse_y = h + over - 1;
    (void)w15_render_frame(app, px, w, h, &inp, 10.0);

    i32 lh = 18 + ui_sc(dpi, 4.0f, 4);
    f32 moved_px = (f32)t->top_line * (f32)lh + t->scroll_px_off;
    return moved_px * 60.0f;
}

static void test_w15_drag_autoscroll_curve(void) {
    mock_vfs_reset();
    NoteApp *app = w15_app_new();
    CHECK(app != 0);
    if (!app) return;

    app->distraction_free = 1;
    app->word_wrap = 0;
    NoteTab *t = note_app_active_tab(app);

    ArenaTemp sc = scratch_begin(0, 0);
    isize nlines = 600;
    u8 *txt = arena_push_raw(sc.arena, u8, nlines * 5 + 1);
    for (isize i = 0; i < nlines; ++i) mem_copy(txt + i * 5, "line\n", 5);
    doc_set_text_mem(&t->doc, str_make(txt, nlines * 5));
    scratch_end(sc);

    const i32 w = 400;
    const i32 h = 240;
    u32 *px = (u32 *)os_mem_calloc((usize)w * (usize)h, sizeof(u32));
    CHECK(px != 0);
    if (px) {
        f32 s4 = w15_measure_autoscroll(app, px, w, h, 4, 1.0f);
        f32 s20 = w15_measure_autoscroll(app, px, w, h, 20, 1.0f);
        f32 s60 = w15_measure_autoscroll(app, px, w, h, 60, 1.0f);
        f32 s120 = w15_measure_autoscroll(app, px, w, h, 120, 1.0f);
        f32 s200 = w15_measure_autoscroll(app, px, w, h, 200, 1.0f);
        f32 s500 = w15_measure_autoscroll(app, px, w, h, 500, 1.0f);
        f32 s_hi_dpi = w15_measure_autoscroll(app, px, w, h, 400, 2.0f);

        /* Monotonically increasing up to cap */
        CHECK(s4 < s20 && s20 < s60 && s60 < s120 && s120 < s200);
        /* Gentle near edge (~299 px/s) */
        CHECK(s4 > 200.0f && s4 < 400.0f);
        /* Fast far off-edge (> 2000 px/s) */
        CHECK(s120 > 2000.0f && s200 > 2000.0f);
        /* Properly capped at 14000 * dpi */
        CHECK(f32_abs(s200 - 14000.0f) < 5.0f);
        CHECK(f32_abs(s500 - 14000.0f) < 5.0f);
        CHECK(f32_abs(s_hi_dpi - 28000.0f) < 10.0f);
        os_mem_free(px);
    }

    w15_app_free(app);
    mock_vfs_reset();
}

/* ---- 3. Close Last Tab Quits App ---- */

static void test_w15_close_last_tab_quits(void) {
    mock_vfs_reset();
    g_mock_quit_requested = 0;

    NoteApp *app = w15_app_new();
    CHECK(app != 0);
    if (!app) return;

    CHECK(app->tab_count == 1);
    CHECK(app->quit_requested == 0);
    note_app_close_tab(app, 0, 1);
    CHECK(app->tab_count == 0);
    CHECK(app->quit_requested == 1);
    w15_app_free(app);

    /* With 2 tabs, closing one keeps app alive; closing the last quits */
    g_mock_quit_requested = 0;
    app = w15_app_new();
    CHECK(app != 0);
    if (app) {
        CHECK(note_app_new_scratch_tab(app, 1) == 1);
        CHECK(app->tab_count == 2);
        note_app_close_tab(app, 1, 1);
        CHECK(app->tab_count == 1 && app->quit_requested == 0);
        note_app_close_tab(app, 0, 1);
        CHECK(app->tab_count == 0 && app->quit_requested == 1);
        w15_app_free(app);
    }
    mock_vfs_reset();
}

/* ---- 4. Pretty Print Formatters & Format-on-Save ---- */

static void test_w16_formatters_and_format_on_save(void) {
    mock_vfs_reset();
    NoteApp *app = w15_app_new();
    CHECK(app != 0);
    if (!app) return;

    app->use_spaces = 1;
    app->tab_width = 2;
    NoteTab *t = note_app_active_tab(app);

    /* JSON: valid pretty-prints + idempotent second call */
    t->lang = SYN_LANG_JSON;
    doc_set_text_mem(&t->doc, STR("{\"a\":1,\"b\":[true,false,null,\"hi\"]}"));
    CHECK(note_format_document(app, t, 1.0, 0));
    CHECK(tc_doc_contains(&t->doc, STR("\n  \"a\": 1,")));
    CHECK(tc_doc_contains(&t->doc, STR("\n  \"b\": [\n")));
    u64 gen_after_json = t->doc.edit_gen;
    CHECK(note_format_document(app, t, 1.1, 0));
    CHECK(t->doc.edit_gen == gen_after_json);

    /* JSON: invalid syntax rejected without mutating doc */
    const char *bad_json = "{\"broken\": [1, 2}";
    doc_set_text_mem(&t->doc, str_from_cstr(bad_json));
    CHECK(!note_format_document(app, t, 1.2, 0));
    CHECK(doc_equals(&t->doc, bad_json));

    /* XML / XAML / CSPROJ */
    t->lang = SYN_LANG_XML;
    doc_set_text_mem(&t->doc, STR("<Project><PropertyGroup><TargetFramework>net8.0</TargetFramework></PropertyGroup></Project>"));
    CHECK(note_format_document(app, t, 1.3, 0));
    CHECK(tc_doc_contains(&t->doc, STR("\n  <PropertyGroup>\n    <TargetFramework>net8.0</TargetFramework>\n  </PropertyGroup>\n")));
    u64 gen_after_xml = t->doc.edit_gen;
    CHECK(note_format_document(app, t, 1.4, 0));
    CHECK(t->doc.edit_gen == gen_after_xml);

    /* CSS */
    t->lang = SYN_LANG_CSS;
    doc_set_text_mem(&t->doc, STR("body{color:red;margin:0;}h1{font-size:20px;}"));
    CHECK(note_format_document(app, t, 1.5, 0));
    CHECK(tc_doc_contains(&t->doc, STR("body {\n  color: red;\n  margin: 0;\n}")));

    /* SQL */
    t->lang = SYN_LANG_SQL;
    doc_set_text_mem(&t->doc, STR("select id, name from users where active = 1 order by id;"));
    CHECK(note_format_document(app, t, 1.6, 0));
    CHECK(tc_doc_contains(&t->doc, STR("SELECT")));
    CHECK(tc_doc_contains(&t->doc, STR("\nFROM users")));
    CHECK(tc_doc_contains(&t->doc, STR("\nWHERE active = 1")));

    /* CSV */
    t->lang = SYN_LANG_CSV;
    doc_set_text_mem(&t->doc, STR("name,age\nAlice,30\nBob,25\n"));
    CHECK(note_format_document(app, t, 1.7, 0));
    CHECK(tc_doc_contains(&t->doc, STR("Alice")));
    CHECK(tc_doc_contains(&t->doc, STR("Bob")));

    /* Markdown: collapses extra blanks outside fence, preserves fenced block verbatim */
    t->lang = SYN_LANG_MARKDOWN;
    Str md_in = STR("# Title\n\n\n\nParagraph   \n\n```c\nint   x  =  1;   \n```\n");
    doc_set_text_mem(&t->doc, md_in);
    CHECK(note_format_document(app, t, 1.8, 0));
    CHECK(!tc_doc_contains(&t->doc, STR("\n\n\n")));
    CHECK(tc_doc_contains(&t->doc, STR("```c\nint   x  =  1;   \n```")));

    /* Format-on-Save on a real file */
    CHECK(mock_vfs_put("/work/fos.json", (const u8 *)"{\"k\":42}", 8));
    i32 fi = note_app_open_path(app, "/work/fos.json", 0);
    CHECK(fi >= 0);
    app->format_on_save = 1;
    CHECK(note_app_save_tab(app, fi, 0));
    MockVfsFile *saved = mock_vfs_find("/work/fos.json");
    CHECK(saved != 0 && saved->len > 8);
    if (saved) {
        CHECK(str_find(str_make(saved->data, saved->len), STR("  \"k\": 42")) >= 0);
    }

    w15_app_free(app);
    mock_vfs_reset();
}

/* ---- 5. New Syntax Languages & .log Structured CSV Table ---- */

static void test_w17_syntax_and_log_csv(void) {
    CHECK(syn_verify_tables_sorted() == 1);

    /* Extension & filename detection */
    CHECK(syn_detect_lang_by_path(STR("player.gd"), STR_EMPTY) == SYN_LANG_GDSCRIPT);
    CHECK(syn_detect_lang_by_path(STR("world.tscn"), STR_EMPTY) == SYN_LANG_TSCN);
    CHECK(syn_detect_lang_by_path(STR("Makefile"), STR_EMPTY) == SYN_LANG_MAKEFILE);
    CHECK(syn_detect_lang_by_path(STR("/repo/Makefile"), STR_EMPTY) == SYN_LANG_MAKEFILE);
    CHECK(syn_detect_lang_by_path(STR("app.csproj"), STR_EMPTY) == SYN_LANG_XML);
    CHECK(syn_detect_lang_by_path(STR("Main.xaml"), STR_EMPTY) == SYN_LANG_XML);
    CHECK(syn_detect_lang_by_path(STR("config.xml"), STR_EMPTY) == SYN_LANG_XML);
    CHECK(syn_detect_lang_by_path(STR("server.log"), STR_EMPTY) == SYN_LANG_LOG);
    CHECK(syn_detect_lang_by_path(STR("graph.dot"), STR_EMPTY) == SYN_LANG_DOT);
    CHECK(syn_detect_lang_by_path(STR("mesh.obj"), STR_EMPTY) == SYN_LANG_OBJ);
    CHECK(syn_detect_lang_by_path(STR("mesh.mtl"), STR_EMPTY) == SYN_LANG_OBJ);

    /* Tokenizer span validity invariants for all Wave 17 languages */
    const Str samples[] = {
        STR("extends Node2D\n@export var speed: float = 120.0\nfunc _ready():\n\tprint(\"ok\")\n"),
        STR("[gd_scene load_steps=2 format=3]\n[node name=\"Root\" type=\"Node2D\"]\nposition = Vector2(10, 20)\n"),
        STR("CC := gcc\nCFLAGS = -O2\nall: main.o\n\t$(CC) $(CFLAGS) -o app main.o\n"),
        STR("<?xml version=\"1.0\"?><!-- note --><Project Sdk=\"Microsoft.NET.Sdk\"><ItemGroup/></Project>\n"),
        STR("2026-12-31T10:15:30Z ERROR auth: failed req_id=42 host=10.0.0.1\ntime=10:15:31 level=WARN msg=\"retry\"\n"),
        STR("digraph G {\n  rankdir=LR;\n  A -> B [label=\"edge\"];\n}\n"),
        STR("# cube\nv 0.0 1.0 2.0\nvn 0.0 0.0 1.0\nf 1//1 2//1 3//1\nnewmtl mat0\nKd 0.8 0.2 0.1\n"),
    };
    const SynLang langs[] = {
        SYN_LANG_GDSCRIPT, SYN_LANG_TSCN, SYN_LANG_MAKEFILE,
        SYN_LANG_XML, SYN_LANG_LOG, SYN_LANG_DOT, SYN_LANG_OBJ,
    };

    SynSpan *spans = (SynSpan *)os_mem_alloc(256 * sizeof(SynSpan));
    CHECK(spans != 0);
    if (spans) {
        for (isize s = 0; s < countof(samples); ++s) {
            i32 cnt = syn_tokenize(samples[s], langs[s], spans, 256);
            CHECK(cnt > 0);
            i32 prev_end = 0;
            for (i32 i = 0; i < cnt; ++i) {
                CHECK(spans[i].start >= prev_end);
                CHECK(spans[i].start < spans[i].end);
                CHECK(spans[i].end <= (i32)samples[s].len);
                CHECK(spans[i].kind < SYN_KIND_COUNT);
                prev_end = spans[i].end;
            }
            if (langs[s] == SYN_LANG_LOG) CHECK(cnt >= 6);
        }
        os_mem_free(spans);
    }

    /* .log structured CSV table across all 5 line formats */
    ArenaTemp sc = scratch_begin(0, 0);
    Str log_in = STR(
        "2026-12-31T10:15:30Z INFO auth: user logged in\n"
        "<134>1 2026-12-31T10:15:31Z web01 nginx 1234 - - GET /index.html 200\n"
        "[2026-12-31 10:15:32] [ERROR] [worker] disk quota exceeded\n"
        "time=2026-12-31T10:15:33Z level=warn service=cache msg=\"evicted stale key\"\n"
        "unstructured trailing diagnostic line\n"
    );
    Str csv = STR_EMPTY;
    CHECK(note_log_to_csv(sc.arena, log_in, &csv));
    CHECK(str_starts_with(csv, STR("Timestamp,Level,Source,Message\n")));
    CHECK(str_find(csv, STR("2026-12-31T10:15:30Z,INFO,auth,user logged in")) >= 0);
    CHECK(str_find(csv, STR("2026-12-31T10:15:31Z,INFO,nginx,GET /index.html 200")) >= 0);
    CHECK(str_find(csv, STR("2026-12-31 10:15:32,ERROR,worker,disk quota exceeded")) >= 0);
    CHECK(str_find(csv, STR("2026-12-31T10:15:33Z,warn,cache,evicted stale key")) >= 0);
    CHECK(str_find(csv, STR(",,,unstructured trailing diagnostic line")) >= 0);
    scratch_end(sc);
}

/* ---- 6. PE32+ & ELF64 Binary Inspector Parser + Truncated/Adversarial Fuzz ---- */

static void w15_pe_sec(u8 *sh, const char *name, u32 vsz, u32 va, u32 rsz, u32 roff, u32 ch) {
    mem_copy(sh, name, (usize)cstr_len(name));
    tc_wr32(sh + 8, vsz);
    tc_wr32(sh + 12, va);
    tc_wr32(sh + 16, rsz);
    tc_wr32(sh + 20, roff);
    tc_wr32(sh + 36, ch);
}

static void w15_elf_ph(u8 *ph, u32 type, u32 flags, u64 off, u64 va, u64 fsz) {
    tc_wr32(ph + 0, type);
    tc_wr32(ph + 4, flags);
    w15_wr64_le(ph + 8, off);
    w15_wr64_le(ph + 16, va);
    w15_wr64_le(ph + 32, fsz);
}

static void w15_elf_dyn(u8 *d, i32 idx, u64 tag, u64 val) {
    w15_wr64_le(d + (isize)idx * 16, tag);
    w15_wr64_le(d + (isize)idx * 16 + 8, val);
}

static void test_w17_bin_inspector_parser(void) {
    ArenaTemp sc = scratch_begin(0, 0);
    NoteBinInfo *info = (NoteBinInfo *)os_mem_calloc(1, sizeof(NoteBinInfo));
    CHECK(info != 0);
    if (!info) {
        scratch_end(sc);
        return;
    }

    /* 6A. Synthetic PE32+ DLL (imports, exports, sections, ASLR/NX/CFG) */
    const u64 pe_sz = 2048;
    u8 *pe = arena_push(sc.arena, u8, (isize)pe_sz);
    pe[0] = 'M';
    pe[1] = 'Z';
    tc_wr32(pe + 0x3C, 0x80u); /* e_lfanew */

    u8 *nh = pe + 0x80;
    nh[0] = 'P';
    nh[1] = 'E';
    u8 *coff = nh + 4;
    tc_wr16(coff + 0, (u16)NBIN_PE_MACH_X64);
    tc_wr16(coff + 2, 2u);    /* 2 sections */
    tc_wr16(coff + 16, 240u); /* PE32+ optional header size */
    tc_wr16(coff + 18, (u16)NBIN_PE_CHAR_DLL);

    u8 *opt = nh + 24;
    tc_wr16(opt + 0, (u16)NBIN_PE_MAGIC_64);
    tc_wr32(opt + 16, 0x1000u);
    w15_wr64_le(opt + 24, 0x180000000ull);
    tc_wr16(opt + 68, (u16)NBIN_PE_SUBSYS_CUI);
    tc_wr16(opt + 70, (u16)(NBIN_PE_DLL_ASLR | NBIN_PE_DLL_HI_ASLR | NBIN_PE_DLL_NX | NBIN_PE_DLL_CFG));
    tc_wr32(opt + 108, 16u);
    /* Export dir (index 0) at RVA 0x2100, Import dir (index 1) at RVA 0x2000 */
    tc_wr32(opt + 112 + 0, 0x2100u);
    tc_wr32(opt + 112 + 4, 0x80u);
    tc_wr32(opt + 112 + 8, 0x2000u);
    tc_wr32(opt + 112 + 12, 0x80u);

    /* Sections at 0x80 + 24 + 240 = 0x188 */
    w15_pe_sec(opt + 240, ".text", 0x100u, 0x1000u, 0x100u, 0x200u, NBIN_PE_SCN_MEM_R | NBIN_PE_SCN_MEM_X);
    w15_pe_sec(opt + 280, ".rdata", 0x400u, 0x2000u, 0x400u, 0x400u, NBIN_PE_SCN_MEM_R);

    /* .rdata raw_off 0x400 == RVA 0x2000 */
    u8 *rd = pe + 0x400;
    /* Import descriptor at RVA 0x2000 -> OFT 0x2040, Name 0x2060 */
    tc_wr32(rd + 0, 0x2040u);
    tc_wr32(rd + 12, 0x2060u);
    tc_wr32(rd + 16, 0x2040u);
    /* Thunks at 0x40: named RVA 0x2070, ordinal 42, null */
    w15_wr64_le(rd + 0x40, 0x2070ull);
    w15_wr64_le(rd + 0x48, NBIN_PE_ORD_FLAG64 | 42ull);
    mem_copy(rd + 0x60, "KERNEL32.dll", 12);
    tc_wr16(rd + 0x70, 7u);
    mem_copy(rd + 0x72, "ExitProcess", 11);

    /* Export directory at RVA 0x2100 (rd + 0x100) */
    u8 *ed = rd + 0x100;
    tc_wr32(ed + 16, 1u);      /* OrdinalBase */
    tc_wr32(ed + 20, 1u);      /* NumberOfFunctions */
    tc_wr32(ed + 24, 1u);      /* NumberOfNames */
    tc_wr32(ed + 28, 0x2140u); /* AddressOfFunctions */
    tc_wr32(ed + 32, 0x2144u); /* AddressOfNames */
    tc_wr32(ed + 36, 0x2148u); /* AddressOfNameOrdinals */
    tc_wr32(rd + 0x140, 0x1020u);
    tc_wr32(rd + 0x144, 0x2150u);
    tc_wr16(rd + 0x148, 0u);
    mem_copy(rd + 0x150, "NotedeskInit", 12);

    note_bin_parse_bytes(pe, pe_sz, sc.arena, info);
    CHECK(info->fmt == NBIN_FMT_PE32P && info->is_64bit == 1);
    CHECK(str_eq(info->arch, STR("x86-64")));
    CHECK(str_eq(info->kind, STR("Dynamic Library (DLL)")));
    CHECK(info->is_dynamic == 1 && str_eq(info->linkage, STR("Dynamic")));
    u32 want_pe_sec = NBIN_SEC_ASLR | NBIN_SEC_HIGH_ASLR | NBIN_SEC_NX | NBIN_SEC_CFG;
    CHECK((info->sec_flags & want_pe_sec) == want_pe_sec);
    CHECK(info->section_count == 2);
    CHECK(info->sections[0].perms == (NBIN_PERM_R | NBIN_PERM_X));
    CHECK(info->lib_count == 1 && str_eq(info->libs[0].name, STR("KERNEL32.dll")));
    CHECK(info->import_count == 2);
    CHECK(str_eq(info->imports[0].name, STR("ExitProcess")) && info->imports[0].by_ordinal == 0);
    CHECK(info->imports[1].by_ordinal == 1 && info->imports[1].ordinal == 42u);
    CHECK(info->export_count == 1 && str_eq(info->exports[0].name, STR("NotedeskInit")));
    CHECK(info->string_count >= 1);

    /* 6B. Synthetic ELF64 PIE Executable (PT_INTERP, PT_DYNAMIC, DT_NEEDED, PIE, NX, FULL RELRO) */
    const u64 elf_sz = 2048;
    u8 *elf = arena_push(sc.arena, u8, (isize)elf_sz);
    elf[0] = 0x7Fu;
    elf[1] = 'E';
    elf[2] = 'L';
    elf[3] = 'F';
    elf[4] = (u8)NBIN_ELF_CLASS_64;
    elf[5] = (u8)NBIN_ELF_DATA_LE;
    elf[6] = 1u;
    tc_wr16(elf + 16, (u16)NBIN_ET_DYN);
    tc_wr16(elf + 18, (u16)NBIN_EM_X86_64);
    w15_wr64_le(elf + 24, 0x1000ull); /* entry */
    w15_wr64_le(elf + 32, 64ull);     /* phoff */
    tc_wr16(elf + 54, (u16)NBIN_ELF_PHDR64_SIZE);
    tc_wr16(elf + 56, 5u);            /* 5 phdrs */

    /* Data layout: 0x200 interp, 0x240 dynstr, 0x280 dynamic */
    const char *interp_s = "/lib64/ld-linux-x86-64.so.2";
    mem_copy(elf + 0x200, interp_s, cstr_len(interp_s));
    mem_copy(elf + 0x241, "libc.so.6", 9);

    u8 *dyn = elf + 0x280;
    w15_elf_dyn(dyn, 0, (u64)NBIN_DT_STRTAB, 0x240ull);
    w15_elf_dyn(dyn, 1, (u64)NBIN_DT_STRSZ, 0x30ull);
    w15_elf_dyn(dyn, 2, (u64)NBIN_DT_NEEDED, 1ull);
    w15_elf_dyn(dyn, 3, (u64)NBIN_DT_BIND_NOW, 0ull);
    w15_elf_dyn(dyn, 4, NBIN_DT_FLAGS_1, NBIN_DF_1_PIE);
    w15_elf_dyn(dyn, 5, (u64)NBIN_DT_NULL, 0ull);

    u8 *ph = elf + 64;
    w15_elf_ph(ph + 0 * NBIN_ELF_PHDR64_SIZE, (u32)NBIN_PT_LOAD, 5u, 0ull, 0ull, 0x800ull);
    w15_elf_ph(ph + 1 * NBIN_ELF_PHDR64_SIZE, (u32)NBIN_PT_INTERP, 4u, 0x200ull, 0x200ull, (u64)cstr_len(interp_s) + 1ull);
    w15_elf_ph(ph + 2 * NBIN_ELF_PHDR64_SIZE, (u32)NBIN_PT_DYNAMIC, 6u, 0x280ull, 0x280ull, 96ull);
    w15_elf_ph(ph + 3 * NBIN_ELF_PHDR64_SIZE, NBIN_PT_GNU_STACK, 6u, 0ull, 0ull, 0ull);
    w15_elf_ph(ph + 4 * NBIN_ELF_PHDR64_SIZE, NBIN_PT_GNU_RELRO, 4u, 0ull, 0ull, 0ull);

    note_bin_parse_bytes(elf, elf_sz, sc.arena, info);
    CHECK(info->fmt == NBIN_FMT_ELF64 && info->is_64bit == 1 && info->is_big_endian == 0);
    CHECK(str_eq(info->arch, STR("x86-64")));
    CHECK(str_eq(info->kind, STR("Executable")));
    CHECK(info->is_dynamic == 1 && str_eq(info->linkage, STR("Dynamic")));
    CHECK(str_eq(info->interp, str_from_cstr(interp_s)));
    CHECK(info->lib_count == 1 && str_eq(info->libs[0].name, STR("libc.so.6")));
    CHECK((info->sec_flags & NBIN_SEC_PIE) != 0u);
    CHECK((info->sec_flags & NBIN_SEC_NX) != 0u && info->has_nx_info == 1);
    CHECK(info->relro == NBIN_RELRO_FULL);

    /* 6C. Truncated & adversarial garbage inputs (zero crash, clean fallback) */
    note_bin_parse_bytes(0, 0, sc.arena, info);
    CHECK(info->fmt == NBIN_FMT_UNKNOWN);

    static const u8 kTinyMz[4] = { 'M', 'Z', 0xFFu, 0xFFu };
    note_bin_parse_bytes(kTinyMz, sizeof(kTinyMz), sc.arena, info);
    CHECK(info->fmt == NBIN_FMT_UNKNOWN);

    static const u8 kTinyElf[8] = { 0x7Fu, 'E', 'L', 'F', 2u, 1u, 1u, 0u };
    note_bin_parse_bytes(kTinyElf, sizeof(kTinyElf), sc.arena, info);
    CHECK(info->fmt == NBIN_FMT_UNKNOWN);

    u8 *bad_pe = arena_push(sc.arena, u8, 128);
    bad_pe[0] = 'M';
    bad_pe[1] = 'Z';
    tc_wr32(bad_pe + 0x3C, 0x7FFFFFF0u);
    note_bin_parse_bytes(bad_pe, 128, sc.arena, info);
    CHECK(info->fmt == NBIN_FMT_UNKNOWN);

    u8 *bad_elf = arena_push(sc.arena, u8, 96);
    mem_copy(bad_elf, elf, 64);
    w15_wr64_le(bad_elf + 32, 0xFFFFFFFFull);
    tc_wr16(bad_elf + 56, 65535u);
    note_bin_parse_bytes(bad_elf, 96, sc.arena, info);
    CHECK(info->fmt == NBIN_FMT_ELF64 && info->lib_count == 0);

    u8 *junk = arena_push(sc.arena, u8, 256);
    u64 rng = 0xCAFEBABE12345678ull;
    for (isize i = 0; i < 256; ++i) junk[i] = (u8)(tc_rng(&rng) & 0xFFu);
    junk[0] = 0x42u;
    note_bin_parse_bytes(junk, 256, sc.arena, info);
    CHECK(info->fmt == NBIN_FMT_UNKNOWN && str_eq(info->short_fmt, STR("Binary")));

    os_mem_free(info);
    scratch_end(sc);
}

/* ---- 7. New Codecs (PDF, MOBI, DjVu, EPUB Edit) ---- */

static isize w15_build_mobi(u8 *buf, isize cap, u16 comp, u16 enc,
                            const u8 *rec1, isize rec1_len, u32 text_len) {
    const isize hdr_len = 78;
    const isize rec_tbl_len = 2 * 8;
    const isize rec0_off = hdr_len + rec_tbl_len; /* 94 */
    const isize rec0_len = 132;
    const isize rec1_off = rec0_off + rec0_len;   /* 226 */
    const isize total = rec1_off + rec1_len;
    if (total > cap) return 0;
    mem_zero(buf, (usize)total);
    mem_copy(buf, "TestBook", 8);
    mem_copy(buf + 60, "BOOKMOBI", 8);
    w15_wr16_be(buf + 76, 2u);
    w15_wr32_be(buf + 78, (u32)rec0_off);
    w15_wr32_be(buf + 86, (u32)rec1_off);

    u8 *r0 = buf + rec0_off;
    w15_wr16_be(r0 + 0, comp);
    w15_wr32_be(r0 + 4, text_len);
    w15_wr16_be(r0 + 8, 1u);
    w15_wr16_be(r0 + 10, 4096u);
    w15_wr16_be(r0 + 12, enc);
    mem_copy(r0 + 16, "MOBI", 4);
    w15_wr32_be(r0 + 20, 116u);
    w15_wr32_be(r0 + 28, 65001u); /* UTF-8 */
    if (rec1 && rec1_len > 0) mem_copy(buf + rec1_off, rec1, (usize)rec1_len);
    return total;
}

static void test_w17_new_codecs(void) {
    mock_vfs_reset();
    NoteApp *app = w15_app_new();
    CHECK(app != 0);
    if (!app) return;

    char err[ERR_CAP];

    /* 7A. Markdown -> PDF export -> CODEC_ID_PDF reader round-trip */
    NoteTab *src = note_app_active_tab(app);
    src->lang = SYN_LANG_MARKDOWN;
    src->is_scratch = 0;
    cstr_copy_cstr(src->path, PATH_CAP, "/docs/report.md");
    doc_set_text_mem(&src->doc, STR("# NoteDesk Report\n\nAlpha bravo charlie 2026.\n"));
    CHECK(note_app_export_doc(app, 0, NOTE_EXPORT_PDF, 1.0));
    MockVfsFile *pdf_f = mock_vfs_find("/docs/report.pdf");
    CHECK(pdf_f != 0 && pdf_f->len > 64 && mem_eq(pdf_f->data, "%PDF-", 5));

    i32 pi = note_app_new_scratch_tab(app, 1);
    NoteTab *pt = &app->tabs[pi];
    CHECK(note_codec_open_into_tab(app, pt, "/docs/report.pdf", err, ERR_CAP));
    CHECK(pt->codec_id == CODEC_ID_PDF);
    CHECK(tc_doc_contains(&pt->doc, STR("NoteDesk Report")));
    CHECK(tc_doc_contains(&pt->doc, STR("Alpha bravo charlie 2026")));

    /* 7B. Encrypted PDF -> clean plain-English error */
    Str enc_pdf = STR(
        "%PDF-1.4\n"
        "1 0 obj << /Type /Catalog /Pages 2 0 R >> endobj\n"
        "2 0 obj << /Type /Pages /Kids [] /Count 0 >> endobj\n"
        "trailer << /Root 1 0 R /Encrypt 9 0 R >>\n"
        "%%EOF\n"
    );
    CHECK(mock_vfs_put("/docs/locked.pdf", enc_pdf.data, enc_pdf.len));
    err[0] = 0;
    CHECK(!note_codec_open_into_tab(app, pt, "/docs/locked.pdf", err, ERR_CAP));
    CHECK(str_find_nocase_from(str_from_cstr(err), STR("password"), 0) >= 0);

    /* 7C. Synthetic MOBI: uncompressed, PalmDOC LZ77, and DRM rejection */
    ArenaTemp sc = scratch_begin(0, 0);
    u8 *mbuf = arena_push_raw(sc.arena, u8, 2048);

    Str m_html = STR("<h1>Chapter One</h1><p>Hello uncompressed MOBI.</p>");
    isize m_len = w15_build_mobi(mbuf, 2048, 1u, 0u, m_html.data, m_html.len, (u32)m_html.len);
    CHECK(m_len > 0 && mock_vfs_put("/docs/uncomp.mobi", mbuf, m_len));
    CHECK(note_codec_open_into_tab(app, pt, "/docs/uncomp.mobi", err, ERR_CAP));
    CHECK(pt->codec_id == CODEC_ID_MOBI);
    CHECK(tc_doc_contains(&pt->doc, STR("Chapter One")));
    CHECK(tc_doc_contains(&pt->doc, STR("Hello uncompressed MOBI.")));

    /* PalmDOC LZ77: "Hello" + space-char('W') + "orld" + back-ref(dist=11, len=10 -> "Hello Worl") + "d" */
    static const u8 kLzPayload[] = {
        'H', 'e', 'l', 'l', 'o',
        (u8)('W' ^ 0x80u), 'o', 'r', 'l', 'd', ' ',
        (u8)(0x80u | ((12u >> 5u) & 0x3Fu)), (u8)(((12u & 0x1Fu) << 3u) | 7u), /* dist=12, len=10 ("Hello Worl") */
        'd',
    };
    m_len = w15_build_mobi(mbuf, 2048, 2u, 0u, kLzPayload, (isize)sizeof(kLzPayload), 23u);
    CHECK(m_len > 0 && mock_vfs_put("/docs/lz77.mobi", mbuf, m_len));
    CHECK(note_codec_open_into_tab(app, pt, "/docs/lz77.mobi", err, ERR_CAP));
    CHECK(pt->codec_id == CODEC_ID_MOBI);
    CHECK(tc_doc_contains(&pt->doc, STR("Hello World Hello World")));

    /* DRM-protected MOBI rejected cleanly */
    m_len = w15_build_mobi(mbuf, 2048, 1u, 2u, m_html.data, m_html.len, (u32)m_html.len);
    CHECK(m_len > 0 && mock_vfs_put("/docs/drm.mobi", mbuf, m_len));
    err[0] = 0;
    CHECK(!note_codec_open_into_tab(app, pt, "/docs/drm.mobi", err, ERR_CAP));
    CHECK(str_find_nocase_from(str_from_cstr(err), STR("DRM"), 0) >= 0);

    /* 7D. Synthetic DjVu (INFO + TXTa) */
    Str dj_txt = STR("Scanned DjVu text layer.");
    isize txta_sz = 3 + dj_txt.len;
    isize txta_pad = (txta_sz & 1) ? 1 : 0;
    isize info_sz = 10;
    isize form_body = 4 + (8 + info_sz) + (8 + txta_sz + txta_pad);
    isize dj_total = 12 + form_body;
    u8 *dj = arena_push(sc.arena, u8, dj_total);
    mem_copy(dj, "AT&TFORM", 8);
    w15_wr32_be(dj + 8, (u32)form_body);
    mem_copy(dj + 12, "DJVU", 4);
    u8 *cp = dj + 16;
    mem_copy(cp, "INFO", 4);
    w15_wr32_be(cp + 4, (u32)info_sz);
    w15_wr16_be(cp + 8, 1200u);
    w15_wr16_be(cp + 10, 1600u);
    cp[12] = 24u;
    cp[13] = 0u;
    tc_wr16(cp + 14, 300u); /* DPI little-endian */
    cp += 8 + info_sz;
    mem_copy(cp, "TXTa", 4);
    w15_wr32_be(cp + 4, (u32)txta_sz);
    w15_wr24_be(cp + 8, (u32)dj_txt.len);
    mem_copy(cp + 11, dj_txt.data, (usize)dj_txt.len);

    CHECK(mock_vfs_put("/docs/scan.djvu", dj, dj_total));
    CHECK(note_codec_open_into_tab(app, pt, "/docs/scan.djvu", err, ERR_CAP));
    CHECK(pt->codec_id == CODEC_ID_DJVU);
    CHECK(tc_doc_contains(&pt->doc, STR("1200 x 1600 px")));
    CHECK(tc_doc_contains(&pt->doc, STR("300 DPI")));
    CHECK(tc_doc_contains(&pt->doc, STR("Scanned DjVu text layer.")));

    /* 7E. EPUB Write -> Re-Read Round-Trip */
    NoteTab *esrc = &app->tabs[0];
    esrc->codec_id = CODEC_ID_EPUB;
    esrc->lang = SYN_LANG_MARKDOWN;
    doc_set_text_mem(&esrc->doc, STR("# Book Title\n\nFirst chapter body.\n\n## Second Chapter\n\nSecond paragraph content.\n"));
    CHECK(note_codec_save_tab(app, esrc, "/docs/edit_rt.epub", err, ERR_CAP));
    CHECK(mock_vfs_exists("/docs/edit_rt.epub"));
    CHECK(note_codec_open_into_tab(app, pt, "/docs/edit_rt.epub", err, ERR_CAP));
    CHECK(pt->codec_id == CODEC_ID_EPUB);
    CHECK(tc_doc_contains(&pt->doc, STR("Book Title")));
    CHECK(tc_doc_contains(&pt->doc, STR("First chapter body.")));
    CHECK(tc_doc_contains(&pt->doc, STR("Second Chapter")));
    CHECK(tc_doc_contains(&pt->doc, STR("Second paragraph content.")));

    scratch_end(sc);
    w15_app_free(app);
    mock_vfs_reset();
}

/* ---- 8. SQLite Live Expression Evaluator (Minimal Harness + Real note_sqlite_eval.h) ---- */

enum {
    NSQL_ERR_CAP = 256, NSQL_INFO_CAP = 128,
    NSQL_META_F_COLS = 1, NSQL_META_F_ROWS = 2, NSQL_META_REQ_N = 5, NSQL_META_FIELDS_N = 6,
    NSQL_FOCUS_GRID = 0, NSQL_FOCUS_SQL = 2,
    NSQL_ERR_BANNER_MIN_H = 20, NSQL_ERR_BG_A = 34,
};
static const f32 NSQL_ERR_BANNER_H_DP = 22.0f;

typedef struct {
    char db_path[PATH_CAP], err_msg[NSQL_ERR_CAP], info_msg[NSQL_INFO_CAP];
    b32 live_plugin, bt_open, show_sql;
    u8 sub_focus;
    SqlBtDb bt_db;
    SqlBtObject objs[SQLBT_MAX_OBJS];
    i32 obj_count;
    SqlObjH sel_obj;
    TextBox sql_box;
    void *eval_state;
} NoteSqliteState;

typedef struct { i32 f11, f12, pad, gap, hdr_h; } NoteSqliteMetrics;
typedef struct { u8 *data; isize len; b32 oom; } NoteExpBuf;

static i32 g_w15_sqle_plugin_calls = 0;

static void note_exp_buf_put(NoteExpBuf *b, const void *src, isize n) {}
static void note_exp_buf_cstr(NoteExpBuf *b, const char *s) {}
static void note_exp_buf_fmt(NoteExpBuf *b, const char *fmt, ...) {}
static void note_exp_buf_free(NoteExpBuf *b) {}
static Str  nsql_strip_cr(Str s) { return s; }
static i32  nsql_split_tabs(Str s, Str *out, i32 cap) { return 0; }
static void nsql_unesc_copy(char *dst, isize cap, Arena *a, Str s) { cstr_copy(dst, cap, s); }
static b32  nsql_plugin_call(NoteApp *app, Str method, Str pay, Arena *a, Str *rep, char *err, isize cap) {
    g_w15_sqle_plugin_calls++;
    return 0;
}
static NoteSqliteMetrics nsql_metrics(const NoteUi *ui) {
    return (NoteSqliteMetrics){ 11, 12, 6, 4, 24 };
}
static Rect nsql_cut_hdr_row(SwCanvas *c, const ThemePalette *th, Rect *rem, i32 h, i32 pad) {
    return rect_cut_top(rem, h);
}
static b32  nsql_bar_btn(NoteUi *ui, Rect *row, i32 gap, i32 fpx, Str lbl, b32 en, b32 act, b32 pri) { return 0; }
static void nsql_run_sql(NoteApp *app, NoteSqliteState *sv) {}
static void nsql_draw_ell_text(SwCanvas *c, Rect r, i32 px, OS_FontStyle st, i32 fpx, Str txt, Color col) {}

#include "app/note_sqlite_eval.h"

static void test_w17_sqlite_live_evaluator(void) {
    NoteSqliteState *sv = (NoteSqliteState *)os_mem_calloc(1, sizeof(NoteSqliteState));
    CHECK(sv != 0);
    if (!sv) return;

    /* 8A. Safety gate strictly blocks mutating & multi-statement SQL */
    static const char *const kMutating[] = {
        "INSERT INTO items VALUES (1, 'x')",
        "DELETE FROM items WHERE id = 1",
        "DROP TABLE items",
        "UPDATE items SET name = 'y'",
        "/* comment */ DELETE FROM items",
        "-- line comment\nDROP TABLE items",
        "PRAGMA journal_mode = WAL",
    };

    g_w15_sqle_plugin_calls = 0;
    sv->live_plugin = 1;
    for (isize i = 0; i < countof(kMutating); ++i) {
        Str q = str_from_cstr(kMutating[i]);
        CHECK(nsqle_classify_input(q, 0) == NSQLE_CLS_MUTATING);
        textbox_set(&sv->sql_box, q);
        nsql_eval_run_live(0, sv);
        NoteSqlEval *ev = (NoteSqlEval *)sv->eval_state;
        CHECK(ev != 0 && ev->prev_kind == NSQLE_KIND_HINT);
        CHECK(ev && str_find_nocase_from(str_from_cstr(ev->msg), STR("Press Run"), 0) >= 0);
    }
    CHECK(nsqle_classify_input(STR("SELECT 1; DROP TABLE items"), 0) == NSQLE_CLS_MULTI);
    textbox_set(&sv->sql_box, STR("SELECT 1; DROP TABLE items"));
    nsql_eval_run_live(0, sv);
    CHECK(((NoteSqlEval *)sv->eval_state)->prev_kind == NSQLE_KIND_HINT);
    CHECK(g_w15_sqle_plugin_calls == 0);

    /* Read-only PRAGMA & SELECT remain allowed */
    CHECK(nsqle_classify_input(STR("PRAGMA table_info(items)"), 0) == NSQLE_CLS_QUERY);
    CHECK(nsqle_classify_input(STR("1 + 2 * 3"), 0) == NSQLE_CLS_EXPR);

    /* 8B. Pure-C fallback expression evaluator */
    sv->live_plugin = 0;
    static const char *const kExprIn[] = {
        "1 + 2 * 3",
        "(1 + 2) * 3",
        "upper('hello')",
        "length('test')",
        "SELECT lower('ABC')",
    };
    static const char *const kExprWant[] = {
        "7", "9", "HELLO", "4", "abc",
    };
    for (isize i = 0; i < countof(kExprIn); ++i) {
        textbox_set(&sv->sql_box, str_from_cstr(kExprIn[i]));
        nsql_eval_run_live(0, sv);
        NoteSqlEval *ev = (NoteSqlEval *)sv->eval_state;
        CHECK(ev != 0 && ev->prev_kind == NSQLE_KIND_SCALAR);
        CHECK(ev && ev->cell_null[0][0] == 0u && cstr_eq(ev->cells[0][0], kExprWant[i]));
    }

    /* Division by zero -> NULL, syntax error -> NSQLE_KIND_ERROR */
    textbox_set(&sv->sql_box, STR("1 / 0"));
    nsql_eval_run_live(0, sv);
    CHECK(((NoteSqlEval *)sv->eval_state)->prev_kind == NSQLE_KIND_SCALAR);
    CHECK(((NoteSqlEval *)sv->eval_state)->cell_null[0][0] == 1u);

    textbox_set(&sv->sql_box, STR("1 + * 2"));
    nsql_eval_run_live(0, sv);
    CHECK(((NoteSqlEval *)sv->eval_state)->prev_kind == NSQLE_KIND_ERROR);

    nsql_eval_free(sv->eval_state);
    os_mem_free(sv);
}

/* ---- 9. Smart Defaults & Settings Cross-Links ---- */

static void test_w17_smart_defaults_and_settings_links(void) {
    mock_vfs_reset();
    CHECK(mock_vfs_put("/smart/doc1.md", (const u8 *)"# Title\n\nBody\n", 14));
    CHECK(mock_vfs_put("/smart/doc2.md", (const u8 *)"# Raw\n\nBody\n", 12));
    CHECK(mock_vfs_put("/smart/main.c", (const u8 *)"int main(void) { return 0; }\n", 29));
    CHECK(mock_vfs_put("/smart/player.gd", (const u8 *)"extends Node2D\nfunc _ready(): pass\n", 35));
    CHECK(mock_vfs_put("/smart/icon.svg", (const u8 *)"<svg width=\"10\" height=\"10\"></svg>", 34));
    CHECK(mock_vfs_put("/smart/graph.dot", (const u8 *)"digraph G { A -> B; }\n", 22));
    CHECK(mock_vfs_put("/smart/cube.obj", (const u8 *)"v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n", 32));

    NoteApp *app = w15_app_new();
    CHECK(app != 0);
    if (!app) return;

    /* .md opens in WYSIWYG when default_wysiwyg=1, raw when default_wysiwyg=0 */
    app->default_wysiwyg = 1;
    i32 m1 = note_app_open_path(app, "/smart/doc1.md", 0);
    CHECK(m1 >= 0 && app->tabs[m1].view_id == VIEW_MD_HYBRID && app->tabs[m1].md_wysiwyg == 1);

    app->default_wysiwyg = 0;
    i32 m2 = note_app_open_path(app, "/smart/doc2.md", 0);
    CHECK(m2 >= 0 && app->tabs[m2].view_id == VIEW_RAW && app->tabs[m2].md_wysiwyg == 0);

    /* .c and .gd open in NOTE_MODE_CODE with note_tab_wants_line_numbers == 1 */
    app->show_line_numbers = 0;
    app->code_line_numbers = 1;
    i32 ci = note_app_open_path(app, "/smart/main.c", 0);
    CHECK(ci >= 0 && app->tabs[ci].doc_mode == NOTE_MODE_CODE && note_tab_wants_line_numbers(app, &app->tabs[ci]) == 1);

    app->show_line_numbers = 0;
    i32 gi = note_app_open_path(app, "/smart/player.gd", 0);
    CHECK(gi >= 0 && app->tabs[gi].lang == SYN_LANG_GDSCRIPT && app->tabs[gi].doc_mode == NOTE_MODE_CODE);
    CHECK(gi >= 0 && note_tab_wants_line_numbers(app, &app->tabs[gi]) == 1);

    /* .svg, .dot, .obj open in VIEW_VISUAL_PREVIEW when default_wysiwyg=1 */
    app->default_wysiwyg = 1;
    i32 si = note_app_open_path(app, "/smart/icon.svg", 0);
    i32 di = note_app_open_path(app, "/smart/graph.dot", 0);
    i32 oi = note_app_open_path(app, "/smart/cube.obj", 0);
    CHECK(si >= 0 && app->tabs[si].view_id == VIEW_VISUAL_PREVIEW);
    CHECK(di >= 0 && app->tabs[di].view_id == VIEW_VISUAL_PREVIEW);
    CHECK(oi >= 0 && app->tabs[oi].view_id == VIEW_VISUAL_PREVIEW);

    /* Settings cross-links */
    CHECK(note_help_open_uri(app, STR("settings:diagnostics"), 0));
    CHECK(app->popover == POP_SETTINGS && app->settings_show_diag == 1 && app->settings_jump_key[0] == 0);

    CHECK(note_help_open_uri(app, STR("settings:Editor#word_wrap"), 0));
    CHECK(app->popover == POP_SETTINGS && app->settings_show_diag == 0 && cstr_eq(app->settings_jump_key, "word_wrap"));

    w15_app_free(app);
    mock_vfs_reset();
}

/* ---- Master Runner ---- */

static void run_w15_w17_tests(void) {
    test_w15_find_large_cache_and_wraplock();
    test_w15_drag_autoscroll_curve();
    test_w15_close_last_tab_quits();
    test_w16_formatters_and_format_on_save();
    test_w17_syntax_and_log_csv();
    test_w17_bin_inspector_parser();
    test_w17_new_codecs();
    test_w17_sqlite_live_evaluator();
    test_w17_smart_defaults_and_settings_links();
}
