#pragma once

/*
 * app/test_w10_w13.h — Wave 14B Core Unit & Fuzz Tests for Waves 10–13 (Pure C11).
 *
 * Included by app/test_core.c. Zero libc/POSIX headers, kit scalar types only,
 * Win64 -Wstack-usage=4096 safe, fast (< 100ms), 0 ASan/UBSan/LSan leaks.
 *
 * Groups:
 *  1. Okhsl / Okhsv / OKLCH Color Math (widgets/w_color_picker.h)
 *  2. Fuel-Metered WASM MVP VM (base/base_wasm.h) + 60 mutated fuzz cases
 *  3. Data-Driven Themes & Grammars + --defaults isolation
 *  4. Binary Cache (session.ndbin & history.ndbin) + CRC-32 bit-flip + tab Back/Forward
 *  5. Help Docs (help://), HTML WYSIWYG, Plan 9 Plumber & | Pipe, Compiler Error Overlays
 *  6. SQLite B-Tree Fallback (app/note_sqlite_btree.h) + 40 mutated DB fuzz cases
 */

#include "widgets/w_color_picker.h"
#include "base/base_wasm.h"
#include "app/note_sqlite_btree.h"

/* ---- 1. Okhsl / Okhsv / OKLCH Color Math ---- */

static void test_w10_check_col_near(Color got, Color want) {
    CHECK(i32_abs((i32)got.r - (i32)want.r) <= 1);
    CHECK(i32_abs((i32)got.g - (i32)want.g) <= 1);
    CHECK(i32_abs((i32)got.b - (i32)want.b) <= 1);
    CHECK(got.a == want.a);
}

static void test_w10_ok_color_math(void) {
    static const Color kSamples[] = {
        { 255,   0,   0, 255 }, /* red */
        {   0, 255,   0, 255 }, /* green */
        {   0,   0, 255, 255 }, /* blue */
        { 255, 255,   0, 255 }, /* yellow */
        {   0, 255, 255, 255 }, /* cyan */
        { 255,   0, 255, 255 }, /* magenta */
        {   0,   0,   0, 255 }, /* black */
        {  32,  32,  32, 255 }, /* dark gray */
        { 128, 128, 128, 255 }, /* mid gray */
        { 220, 220, 220, 255 }, /* light gray */
        { 255, 255, 255, 255 }, /* white */
        {  15,  23,  42, 255 }, /* deep navy */
        {  20,  48,  30, 255 }, /* dark forest */
        {  44,  18,  28, 255 }, /* charcoal rose */
        { 186, 224, 250, 255 }, /* pastel sky */
        { 190, 245, 210, 255 }, /* pastel mint */
        { 252, 206, 184, 255 }, /* pastel peach */
        { 214, 198, 248, 255 }, /* pastel lavender */
        {  88, 166, 255, 128 }, /* semi-transparent accent */
        { 240, 110,  60,  42 }, /* low-alpha orange */
        {  12,  12,  12,   0 }, /* fully transparent */
    };

    for (isize i = 0; i < countof(kSamples); ++i) {
        Color c = kSamples[i];
        f32 a = 0.0f;
        f32 b = 0.0f;
        f32 d = 0.0f;
        w_srgb_to_oklch(c, &a, &b, &d);
        test_w10_check_col_near(w_oklch_to_srgb(a, b, d, c.a), c);
        w_srgb_to_okhsl(c, &a, &b, &d);
        test_w10_check_col_near(w_okhsl_to_srgb(a, b, d, c.a), c);
        w_srgb_to_okhsv(c, &a, &b, &d);
        test_w10_check_col_near(w_okhsv_to_srgb(a, b, d, c.a), c);
    }

    char hbuf[16];
    Color c0 = rgba(0x58u, 0xA6u, 0xFFu, 0x7Eu);
    Color parsed = {0};
    wcp_fmt_hex(c0, 1, hbuf, (isize)sizeof(hbuf));
    CHECK(cstr_eq(hbuf, "#58A6FF7E"));
    CHECK(wcp_parse_hex(str_from_cstr(hbuf), 255u, &parsed));
    CHECK(wcp_col_eq(parsed, c0));
    wcp_fmt_hex(c0, 0, hbuf, (isize)sizeof(hbuf));
    CHECK(cstr_eq(hbuf, "#58A6FF"));
    CHECK(wcp_parse_hex(str_from_cstr(hbuf), 99u, &parsed));
    CHECK(parsed.r == 0x58u && parsed.g == 0xA6u && parsed.b == 0xFFu && parsed.a == 99u);
}

/* ---- 2. Fuel-Metered WASM MVP VM + 60 Deterministic Fuzz Cases ---- */

static WasmErr test_w10_wasm_host_scale(WasmVm *vm, void *user_ctx,
                                        const WasmVal *args, i32 argc,
                                        WasmVal *rets, i32 retc) {
    (void)vm;
    if (argc != 1 || retc != 1 || !user_ctx) return WASM_ERR_HOST_TRAP;
    i32 factor = *(const i32 *)user_ctx;
    rets[0].i = (i32)((u32)args[0].i * (u32)factor);
    return WASM_OK;
}

static void test_w10_wasm_vm_and_fuzz(void) {
    /* Module 1: export "calc"(a, b) = (a + b) * (a - b) */
    static const u8 kWasmArith[] = {
        0x00, 0x61, 0x73, 0x6D, 0x01, 0x00, 0x00, 0x00,
        0x01, 0x07, 0x01, 0x60, 0x02, 0x7F, 0x7F, 0x01, 0x7F,
        0x03, 0x02, 0x01, 0x00,
        0x07, 0x08, 0x01, 0x04, 'c', 'a', 'l', 'c', 0x00, 0x00,
        0x0A, 0x0F, 0x01, 0x0D, 0x00,
        0x20, 0x00, 0x20, 0x01, 0x6A,
        0x20, 0x00, 0x20, 0x01, 0x6B,
        0x6C, 0x0B,
    };

    /* Module 2: export "sum"(n) = 1 + 2 + ... + n */
    static const u8 kWasmLoopSum[] = {
        0x00, 0x61, 0x73, 0x6D, 0x01, 0x00, 0x00, 0x00,
        0x01, 0x06, 0x01, 0x60, 0x01, 0x7F, 0x01, 0x7F,
        0x03, 0x02, 0x01, 0x00,
        0x07, 0x07, 0x01, 0x03, 's', 'u', 'm', 0x00, 0x00,
        0x0A, 0x23, 0x01, 0x21, 0x01, 0x01, 0x7F,
        0x02, 0x40, 0x03, 0x40,
        0x20, 0x00, 0x45, 0x0D, 0x01,
        0x20, 0x01, 0x20, 0x00, 0x6A, 0x21, 0x01,
        0x20, 0x00, 0x41, 0x01, 0x6B, 0x21, 0x00,
        0x0C, 0x00, 0x0B, 0x0B, 0x20, 0x01, 0x0B,
    };

    /* Module 3: 1-page linear memory + export "rw"(addr, val) -> i32 */
    static const u8 kWasmMemRw[] = {
        0x00, 0x61, 0x73, 0x6D, 0x01, 0x00, 0x00, 0x00,
        0x01, 0x07, 0x01, 0x60, 0x02, 0x7F, 0x7F, 0x01, 0x7F,
        0x03, 0x02, 0x01, 0x00,
        0x05, 0x04, 0x01, 0x01, 0x01, 0x02,
        0x07, 0x06, 0x01, 0x02, 'r', 'w', 0x00, 0x00,
        0x0A, 0x10, 0x01, 0x0E, 0x00,
        0x20, 0x00, 0x20, 0x01, 0x36, 0x02, 0x00,
        0x20, 0x00, 0x28, 0x02, 0x00, 0x0B,
    };

    /* Module 4: exports "spin"(), "div"(a, b)->i32, "boom"() */
    static const u8 kWasmTraps[] = {
        0x00, 0x61, 0x73, 0x6D, 0x01, 0x00, 0x00, 0x00,
        0x01, 0x0A, 0x02, 0x60, 0x00, 0x00, 0x60, 0x02, 0x7F, 0x7F, 0x01, 0x7F,
        0x03, 0x04, 0x03, 0x00, 0x01, 0x00,
        0x07, 0x15, 0x03,
        0x04, 's', 'p', 'i', 'n', 0x00, 0x00,
        0x03, 'd', 'i', 'v', 0x00, 0x01,
        0x04, 'b', 'o', 'o', 'm', 0x00, 0x02,
        0x0A, 0x15, 0x03,
        0x07, 0x00, 0x03, 0x40, 0x0C, 0x00, 0x0B, 0x0B,
        0x07, 0x00, 0x20, 0x00, 0x20, 0x01, 0x6D, 0x0B,
        0x03, 0x00, 0x00, 0x0B,
    };

    /* Module 5: import ("env", "scale")(i32)->i32, export "run"(x) = scale(x) + 1 */
    static const u8 kWasmHostImport[] = {
        0x00, 0x61, 0x73, 0x6D, 0x01, 0x00, 0x00, 0x00,
        0x01, 0x06, 0x01, 0x60, 0x01, 0x7F, 0x01, 0x7F,
        0x02, 0x0D, 0x01, 0x03, 'e', 'n', 'v', 0x05, 's', 'c', 'a', 'l', 'e', 0x00, 0x00,
        0x03, 0x02, 0x01, 0x00,
        0x07, 0x07, 0x01, 0x03, 'r', 'u', 'n', 0x00, 0x01,
        0x0A, 0x0B, 0x01, 0x09, 0x00,
        0x20, 0x00, 0x10, 0x00, 0x41, 0x01, 0x6A, 0x0B,
    };

    i64 live_before = g_mock_alloc_live;
    WasmVm vm;
    WasmVal args[2];
    WasmVal ret;

    /* 1) Arithmetic */
    CHECK(wasm_vm_load(&vm, kWasmArith, (isize)sizeof(kWasmArith), 4u) == WASM_OK);
    i32 fn_calc = wasm_vm_find_export_func(&vm, STR("calc"));
    CHECK(fn_calc >= 0);
    args[0].i = 10;
    args[1].i = 3;
    ret.i = 0;
    CHECK(wasm_vm_call(&vm, fn_calc, 1000u, args, 2, &ret, 1) == WASM_OK);
    CHECK(ret.i == 91);
    CHECK(vm.fuel_used > 0u);
    wasm_vm_free(&vm);

    /* 2) Loop sum */
    CHECK(wasm_vm_load(&vm, kWasmLoopSum, (isize)sizeof(kWasmLoopSum), 4u) == WASM_OK);
    i32 fn_sum = wasm_vm_find_export_func(&vm, STR("sum"));
    CHECK(fn_sum >= 0);
    args[0].i = 100;
    ret.i = 0;
    CHECK(wasm_vm_call(&vm, fn_sum, 50000u, args, 1, &ret, 1) == WASM_OK);
    CHECK(ret.i == 5050);
    wasm_vm_free(&vm);

    /* 3) Linear memory read/write & OOB trap */
    CHECK(wasm_vm_load(&vm, kWasmMemRw, (isize)sizeof(kWasmMemRw), 4u) == WASM_OK);
    CHECK(vm.mem_size == WASM_PAGE_SIZE);
    i32 fn_rw = wasm_vm_find_export_func(&vm, STR("rw"));
    CHECK(fn_rw >= 0);
    args[0].i = 16;
    args[1].i = 0x12345678;
    ret.i = 0;
    CHECK(wasm_vm_call(&vm, fn_rw, 1000u, args, 2, &ret, 1) == WASM_OK);
    CHECK(ret.i == 0x12345678);
    u32 mem_v = 0u;
    CHECK(wasm_vm_mem_read(&vm, 16u, &mem_v, sizeof(mem_v)));
    CHECK(mem_v == 0x12345678u);
    u32 wr_v = 0xCAFEBABEu;
    CHECK(wasm_vm_mem_write(&vm, 32u, &wr_v, sizeof(wr_v)));
    CHECK(wasm_vm_mem_read(&vm, 32u, &mem_v, sizeof(mem_v)) && mem_v == 0xCAFEBABEu);
    CHECK(!wasm_vm_mem_read(&vm, WASM_PAGE_SIZE - 2u, &mem_v, sizeof(mem_v)));
    args[0].i = (i32)(WASM_PAGE_SIZE - 2u);
    args[1].i = 7;
    CHECK(wasm_vm_call(&vm, fn_rw, 1000u, args, 2, &ret, 1) == WASM_ERR_OOB_MEMORY);
    wasm_vm_free(&vm);

    /* 4) Fuel exhaustion, div-by-zero & unreachable trap */
    CHECK(wasm_vm_load(&vm, kWasmTraps, (isize)sizeof(kWasmTraps), 4u) == WASM_OK);
    i32 fn_spin = wasm_vm_find_export_func(&vm, STR("spin"));
    i32 fn_div = wasm_vm_find_export_func(&vm, STR("div"));
    i32 fn_boom = wasm_vm_find_export_func(&vm, STR("boom"));
    CHECK(fn_spin >= 0 && fn_div >= 0 && fn_boom >= 0);
    CHECK(wasm_vm_call(&vm, fn_spin, 500u, 0, 0, 0, 0) == WASM_ERR_OUT_OF_FUEL);
    CHECK(vm.fuel == 0u && vm.fuel_used >= 500u);
    args[0].i = 42;
    args[1].i = 6;
    ret.i = 0;
    CHECK(wasm_vm_call(&vm, fn_div, 1000u, args, 2, &ret, 1) == WASM_OK && ret.i == 7);
    args[1].i = 0;
    CHECK(wasm_vm_call(&vm, fn_div, 1000u, args, 2, &ret, 1) == WASM_ERR_DIV_ZERO);
    CHECK(wasm_vm_call(&vm, fn_boom, 1000u, 0, 0, 0, 0) == WASM_ERR_TRAP);
    wasm_vm_free(&vm);

    /* 5) Host import binding & invocation */
    CHECK(wasm_vm_load(&vm, kWasmHostImport, (isize)sizeof(kWasmHostImport), 4u) == WASM_OK);
    i32 fn_run = wasm_vm_find_export_func(&vm, STR("run"));
    CHECK(fn_run >= 0);
    args[0].i = 6;
    ret.i = 0;
    CHECK(wasm_vm_call(&vm, fn_run, 1000u, args, 1, &ret, 1) == WASM_ERR_MISSING_IMPORT);
    i32 factor = 7;
    CHECK(wasm_vm_bind_host(&vm, STR("env"), STR("scale"), test_w10_wasm_host_scale, &factor) == WASM_OK);
    CHECK(wasm_vm_call(&vm, fn_run, 1000u, args, 1, &ret, 1) == WASM_OK);
    CHECK(ret.i == 43);
    wasm_vm_free(&vm);

    /* 6) 60 deterministic mutated .wasm fuzz cases */
    static const struct { const u8 *bytes; isize len; } kCorpus[] = {
        { kWasmArith,      (isize)sizeof(kWasmArith) },
        { kWasmLoopSum,    (isize)sizeof(kWasmLoopSum) },
        { kWasmMemRw,      (isize)sizeof(kWasmMemRw) },
        { kWasmTraps,      (isize)sizeof(kWasmTraps) },
        { kWasmHostImport, (isize)sizeof(kWasmHostImport) },
    };
    u8 *mut = (u8 *)os_mem_alloc(256u);
    CHECK(mut != 0);
    u64 rng = 0x5741534D14B00001ull;
    for (i32 k = 0; mut && k < 60; ++k) {
        isize ci = (isize)(tc_rng(&rng) % (u64)countof(kCorpus));
        isize mlen = 0;
        tc_mutate_buf(&rng, kCorpus[ci].bytes, kCorpus[ci].len, mut, &mlen);
        WasmVm fvm;
        WasmErr le = wasm_vm_load(&fvm, mut, mlen, 2u);
        if (le == WASM_OK) {
            const WasmState *st = (const WasmState *)fvm.internal;
            if (st && st->export_count > 0u) {
                for (u32 ei = 0u; ei < st->export_count; ++ei) {
                    if (st->exports[ei].kind != WASM_KIND_FUNC) continue;
                    u32 fidx = st->exports[ei].idx;
                    const WasmFuncType *ft = &st->types[st->funcs[fidx].type_idx];
                    if (ft->param_cnt <= 2u && ft->ret_cnt <= 1u) {
                        WasmVal fa[2];
                        WasmVal fr;
                        mem_zero(fa, sizeof(fa));
                        fr.ul = 0u;
                        fa[0].i = 5;
                        fa[1].i = 2;
                        (void)wasm_vm_call(&fvm, (i32)fidx, 200u, fa, (i32)ft->param_cnt,
                                           ft->ret_cnt ? &fr : 0, (i32)ft->ret_cnt);
                    }
                    break;
                }
            }
        }
        wasm_vm_free(&fvm);
    }
    os_mem_free(mut);
    CHECK(g_mock_alloc_live == live_before);
}

/* ---- 3. Data-Driven Themes & Grammars + --defaults Isolation ---- */

static void test_w10_data_themes_and_grammars(void) {
    mock_vfs_reset();
    static const char kThemeIni[] =
        "id = solar_custom\n"
        "label = Solar Custom\n"
        "extends = dark\n"
        "bg = oklch(0.22 0.03 250)\n"
        "accent_bg = oklch(65% 0.18 145)\n"
        "text = #EAEFF5\n";
    static const char kLangIni[] =
        "name = MyLang\n"
        "ext = myl, myx\n"
        "line_comment = //\n"
        "block_comment_start = /*\n"
        "block_comment_end = */\n"
        "preproc_prefix = @\n"
        "heading_prefix = ##\n"
        "keywords = func, let, return\n"
        "types = Int, Str\n"
        "string_quotes = \"'\n";

    CHECK(mock_vfs_put("/mock/config/themes/solar_custom.ini",
                       (const u8 *)kThemeIni, (isize)sizeof(kThemeIni) - 1));
    CHECK(mock_vfs_put("/mock/config/langs/mylang.ini",
                       (const u8 *)kLangIni, (isize)sizeof(kLangIni) - 1));

    NoteApp *app = (NoteApp *)os_mem_calloc(1u, sizeof(NoteApp));
    CHECK(app != 0);
    if (!app) return;
    note_app_init_opts(app, 0, 0);

    CHECK(note_theme_total_count(app) == THEME_COUNT + 1);
    const ThemePalette *cth = note_theme_at(app, THEME_COUNT);
    CHECK(cth != 0 && cstr_eq(cth->id, "solar_custom") && cstr_eq(cth->label, "Solar Custom"));
    CHECK(cth->bg.b > cth->bg.r && cth->bg.r < 60u);
    CHECK(cth->accent_bg.g > cth->accent_bg.r && cth->accent_bg.g > cth->accent_bg.b);
    CHECK(cth->text.r == 0xEAu && cth->text.g == 0xEFu && cth->text.b == 0xF5u);

    note_app_set_theme_idx(app, THEME_COUNT);
    CHECK(note_theme_active_idx(app) == THEME_COUNT);
    CHECK(cstr_eq(app->custom_theme_id, "solar_custom"));

    CHECK(note_data_lang_count(app) == 1);
    i32 cid = note_data_lang_find_by_path(app, "/work/demo.myl");
    CHECK(cid == 1);
    CHECK(note_data_lang_find_by_path(app, "/work/other.MYX") == 1);
    CHECK(str_eq(note_data_lang_label(app, cid), STR("MyLang")));
    CHECK(str_eq(note_data_lang_comment_prefix(app, cid), STR("//")));
    CHECK(str_eq(note_data_lang_heading_prefix(app, cid), STR("##")));

    SynSpan *spans = (SynSpan *)os_mem_alloc(64u * sizeof(SynSpan));
    CHECK(spans != 0);
    Str src = STR("@import\nfunc calc(x: Int) { let s = \"ok\"; return 42; // end\n}");
    i32 nsp = spans ? note_data_lang_tokenize(app, cid, src, spans, 64) : 0;
    CHECK(nsp >= 8);
    CHECK(test_tbl_check_spans_valid(src, spans, nsp));
    u32 kind_mask = 0u;
    for (i32 i = 0; i < nsp; ++i) kind_mask |= (1u << (u32)spans[i].kind);
    CHECK((kind_mask & (1u << SYN_PREPROC)) != 0u);
    CHECK((kind_mask & (1u << SYN_KEYWORD)) != 0u);
    CHECK((kind_mask & (1u << SYN_FUNC)) != 0u);
    CHECK((kind_mask & (1u << SYN_TYPE)) != 0u);
    CHECK((kind_mask & (1u << SYN_STRING)) != 0u);
    CHECK((kind_mask & (1u << SYN_NUMBER)) != 0u);
    CHECK((kind_mask & (1u << SYN_COMMENT)) != 0u);
    os_mem_free(spans);

    note_app_shutdown(app);
    os_mem_free(app);

    /* --defaults (no_config = 1) must ignore custom themes and custom grammars */
    NoteApp *def_app = (NoteApp *)os_mem_calloc(1u, sizeof(NoteApp));
    CHECK(def_app != 0);
    if (!def_app) return;
    note_app_init_opts(def_app, 0, 1);
    note_data_layer_init(def_app);
    note_data_langs_init(def_app);
    CHECK(!note_data_layer_poll_reload(def_app, 10.0));
    CHECK(note_theme_total_count(def_app) == THEME_COUNT);
    CHECK(note_data_lang_count(def_app) == 0);
    note_app_shutdown(def_app);
    os_mem_free(def_app);
}

/* ---- 4. Binary Cache (session.ndbin & history.ndbin) + CRC-32 + Back/Forward ---- */

static void test_w11_bincache_and_history(void) {
    mock_vfs_reset();
    static const char kFileA[] = "line A1\nline A2\nline A3\n";
    static const char kFileB[] = "int b1 = 1;\nint b2 = 2;\nint b3 = 3;\n";
    static const char kFileC[] = "# Temp Note\nwill be deleted\n";
    static const char kFileD[] = "history start file\nline 2\n";
    CHECK(mock_vfs_put("/work/a.txt", (const u8 *)kFileA, (isize)sizeof(kFileA) - 1));
    CHECK(mock_vfs_put("/work/b.c",   (const u8 *)kFileB, (isize)sizeof(kFileB) - 1));
    CHECK(mock_vfs_put("/work/c.md",  (const u8 *)kFileC, (isize)sizeof(kFileC) - 1));
    CHECK(mock_vfs_put("/work/d.txt", (const u8 *)kFileD, (isize)sizeof(kFileD) - 1));

    NoteApp *app1 = (NoteApp *)os_mem_calloc(1u, sizeof(NoteApp));
    CHECK(app1 != 0);
    if (!app1) return;
    note_app_init_opts(app1, 0, 0);

    i32 ta = note_app_open_path_ex(app1, "/work/a.txt", 0, 0);
    i32 tb = note_app_open_path_ex(app1, "/work/b.c", 0, 0);
    CHECK(ta >= 0 && tb >= 0 && ta != tb);
    app1->tabs[ta].doc.cursor = 4;
    app1->tabs[ta].top_line = 1;
    app1->tabs[tb].doc.cursor = 8;
    app1->tabs[tb].top_line = 2;
    app1->active_tab = tb;
    app1->split_active = 1;
    app1->split_tab = tab_h_from_idx0(ta);
    app1->split_ratio = 0.42f;

    note_tab_hist_free(&app1->tabs[tb]);
    note_tab_hist_push(&app1->tabs[tb], "/work/d.txt", 2, 0);
    note_tab_hist_push(&app1->tabs[tb], "/work/c.md", 5, 0);
    note_tab_hist_push(&app1->tabs[tb], "/work/b.c", 8, 2);
    CHECK(note_tab_hist_can_back(&app1->tabs[tb]) == 1);
    CHECK(note_tab_hist_can_forward(&app1->tabs[tb]) == 0);

    CHECK(note_bincache_save_session(app1));
    CHECK(note_bincache_save_history(app1));
    CHECK(mock_vfs_exists("/mock/cache/session.ndbin"));
    CHECK(mock_vfs_exists("/mock/cache/history.ndbin"));
    note_app_shutdown(app1);
    os_mem_free(app1);

    /* Restore into a fresh app via init (which loads session.ndbin + history.ndbin) */
    NoteApp *app2 = (NoteApp *)os_mem_calloc(1u, sizeof(NoteApp));
    CHECK(app2 != 0);
    if (!app2) return;
    note_app_init_opts(app2, 0, 0);
    CHECK(app2->tab_count == 2);
    CHECK(app2->active_tab == 1);
    CHECK(cstr_eq(app2->tabs[0].path, "/work/a.txt"));
    CHECK(cstr_eq(app2->tabs[1].path, "/work/b.c"));
    CHECK(app2->tabs[0].doc.cursor == 4 && app2->tabs[0].top_line == 1);
    CHECK(app2->tabs[1].doc.cursor == 8 && app2->tabs[1].top_line == 2);
    CHECK(app2->split_active == 1 && tab_h_to_idx0(app2->split_tab) == 0);
    CHECK(f32_abs(app2->split_ratio - 0.42f) < 0.01f);

    /* Verify history.ndbin restored + deleted-file skip on Back + Forward return */
    NoteTab *act = note_app_active_tab(app2);
    CHECK(act != 0 && note_tab_hist_can_back(act) == 1 && note_tab_hist_can_forward(act) == 0);
    CHECK(os_fs_remove("/work/c.md"));
    CHECK(note_tab_hist_go(app2, act, -1));
    act = note_app_active_tab(app2);
    CHECK(act != 0 && cstr_eq(act->path, "/work/d.txt"));
    CHECK(str_contains_nocase(str_from_cstr(app2->status_msg), STR("Skipped missing file")));
    CHECK(note_tab_hist_can_forward(act) == 1);
    CHECK(note_tab_hist_go(app2, act, 1));
    act = note_app_active_tab(app2);
    CHECK(act != 0 && cstr_eq(act->path, "/work/b.c"));

    /* CRC-32 bit-flip rejection for both session.ndbin and history.ndbin */
    MockVfsFile *sf = mock_vfs_find("/mock/cache/session.ndbin");
    MockVfsFile *hf = mock_vfs_find("/mock/cache/history.ndbin");
    CHECK(sf != 0 && sf->len > 20 && hf != 0 && hf->len > 20);
    if (sf && sf->len > 20) {
        sf->data[20] ^= 0x01u;
        CHECK(!note_bincache_load_session(app2));
    }
    if (hf && hf->len > 20) {
        hf->data[20] ^= 0x01u;
        CHECK(!note_bincache_load_history(app2));
    }

    note_app_shutdown(app2);
    os_mem_free(app2);
}

/* ---- 5. Help Docs, HTML WYSIWYG, Plumber & | Pipe, Compiler Error Overlays ---- */

static void test_w11_w12_help_html_plan9_and_errors(void) {
    mock_vfs_reset();
    static const char kPlumbIni[] =
        "[rule]\n"
        "match = ISSUE-([0-9]+)\n"
        "action = open_url\n"
        "target = https://tracker.local/issues/$1\n"
        "label = Issue #$1\n";
    CHECK(mock_vfs_put("/mock/config/plumbing.ini",
                       (const u8 *)kPlumbIni, (isize)sizeof(kPlumbIni) - 1));

    NoteApp *app = (NoteApp *)os_mem_calloc(1u, sizeof(NoteApp));
    CHECK(app != 0);
    if (!app) return;
    note_app_init_opts(app, 0, 0);

    /* 1) Help Docs (help://) */
    CHECK(note_help_is_uri(STR("help://index")));
    CHECK(!note_help_is_uri(STR("https://example.com")));
    CHECK(note_help_open_uri(app, STR("help://index"), 0));
    NoteTab *htab = note_app_active_tab(app);
    CHECK(htab != 0 && htab->is_virtual_doc == 1 && htab->md_wysiwyg == 1);
    CHECK(cstr_eq(htab->virtual_uri, "help://index") && htab->doc.total_bytes > 50);
    CHECK(note_help_open_uri(app, STR("help://shortcuts"), 0));
    htab = note_app_active_tab(app);
    CHECK(htab != 0 && cstr_eq(htab->virtual_uri, "help://shortcuts"));
    CHECK(note_tab_hist_can_back(htab) == 1);
    CHECK(note_tab_hist_go(app, htab, -1));
    CHECK(cstr_eq(note_app_active_tab(app)->virtual_uri, "help://index"));
    CHECK(!note_help_open_uri(app, STR("help://no_such_topic_404"), 0));

    /* 2) HTML WYSIWYG converter */
    Arena md_a = arena_create(KB(16));
    Str html = STR(
        "<html><head><title>Ignored</title></head><body>"
        "<h1>Guide</h1><p>Use <b>bold</b>, <em>italic</em> &amp; <code>run()</code>.</p>"
        "<script>alert(1)</script>"
        "<table><tr><th>Key</th><th>Val</th></tr><tr><td>A</td><td>42</td></tr></table>"
        "<a href=\"https://example.com\">Docs</a></body></html>");
    Str md = STR_EMPTY;
    CHECK(note_html_to_markdown(&md_a, html, &md));
    CHECK(str_find(md, STR("# Guide")) >= 0);
    CHECK(str_find(md, STR("**bold**")) >= 0);
    CHECK(str_find(md, STR("*italic*")) >= 0);
    CHECK(str_find(md, STR("& `run()`")) >= 0);
    CHECK(str_find(md, STR("| Key | Val |")) >= 0);
    CHECK(str_find(md, STR("| --- | --- |")) >= 0);
    CHECK(str_find(md, STR("| A | 42 |")) >= 0);
    CHECK(str_find(md, STR("[Docs](https://example.com)")) >= 0);
    CHECK(str_find(md, STR("alert(1)")) < 0);
    arena_destroy(&md_a);

    /* 3) Plan 9 Plumber $1 capture + atomic | pipe filters */
    i32 pi = note_app_new_scratch_tab(app, 1);
    NoteTab *ptab = &app->tabs[pi];
    char tip[256];
    tip[0] = 0;
    g_mock_opened_url[0] = 0;
    CHECK(note_plumber_route(app, ptab, STR("ISSUE-409"), tip, (isize)sizeof(tip), 1));
    CHECK(cstr_eq(g_mock_opened_url, "https://tracker.local/issues/409"));
    CHECK(str_contains_nocase(str_from_cstr(tip), STR("Issue #409")));

    doc_set_text_mem(&ptab->doc, STR("banana\napple\nbanana\ncherry\n"));
    CHECK(note_pipe_exec(app, STR("|sort -u"), 10.0));
    CHECK(doc_equals(&ptab->doc, "apple\nbanana\ncherry\n"));
    CHECK(note_doc_undo(&ptab->doc));
    CHECK(doc_equals(&ptab->doc, "banana\napple\nbanana\ncherry\n"));
    CHECK(note_pipe_exec(app, STR("|grep ^b"), 11.0));
    CHECK(doc_equals(&ptab->doc, "banana\nbanana\n"));
    CHECK(note_pipe_exec(app, STR("|wc"), 12.0));
    CHECK(tc_doc_contains(&ptab->doc, STR("2 lines, 2 words")));

    /* Whole-document |number with no selection: cursor at EOF and mid-file (plain + Markdown WYSIWYG) */
    doc_set_text_mem(&ptab->doc, STR("alpha\nbeta\ngamma\n"));
    doc_move_cursor(&ptab->doc, ptab->doc.total_bytes, 0);
    ptab->scratch_dirty_since = 0.0;
    CHECK(!ptab->doc.has_sel && ptab->doc.cursor == ptab->doc.total_bytes);
    CHECK(note_pipe_exec(app, STR("|number"), 13.0));
    CHECK(doc_equals(&ptab->doc, "1. alpha\n2. beta\n3. gamma\n"));
    CHECK(ptab->scratch_dirty_since > 0.0);
    CHECK(note_doc_undo(&ptab->doc));
    CHECK(doc_equals(&ptab->doc, "alpha\nbeta\ngamma\n"));
    doc_move_cursor(&ptab->doc, 7, 0);
    CHECK(!ptab->doc.has_sel && ptab->doc.cursor == 7);
    CHECK(note_pipe_exec(app, STR("|number"), 14.0));
    CHECK(doc_equals(&ptab->doc, "1. alpha\n2. beta\n3. gamma\n"));
    CHECK(note_doc_undo(&ptab->doc));
    CHECK(doc_equals(&ptab->doc, "alpha\nbeta\ngamma\n"));

    i32 mpi = note_app_new_scratch_tab(app, 1);
    NoteTab *mptab = &app->tabs[mpi];
    mptab->lang = SYN_LANG_MARKDOWN;
    mptab->lang_manual = 1;
    mptab->md_wysiwyg = 1;
    mptab->view_id = VIEW_MD_HYBRID;
    doc_set_text_mem(&mptab->doc, STR("# Title\nfirst line\nsecond line\n"));
    doc_move_cursor(&mptab->doc, mptab->doc.total_bytes, 0);
    CHECK(note_pipe_exec(app, STR("|number"), 15.0));
    CHECK(doc_equals(&mptab->doc, "1. # Title\n2. first line\n3. second line\n"));
    CHECK(note_doc_undo(&mptab->doc));
    CHECK(doc_equals(&mptab->doc, "# Title\nfirst line\nsecond line\n"));
    doc_move_cursor(&mptab->doc, 10, 0);
    CHECK(note_pipe_exec(app, STR("|number"), 16.0));
    CHECK(doc_equals(&mptab->doc, "1. # Title\n2. first line\n3. second line\n"));
    CHECK(note_doc_undo(&mptab->doc));
    CHECK(doc_equals(&mptab->doc, "# Title\nfirst line\nsecond line\n"));
    mptab->is_virtual_doc = 1;
    CHECK(!note_pipe_exec(app, STR("|number"), 16.5));
    mptab->is_virtual_doc = 0;

    /* Built-in pipe delegates shell metacharacters & unsupported flags, keeps valid built-ins */
    {
        Str sample = STR("beta\nalpha\n");
        u8 *ob = 0;
        isize ol = 0;
        b32 unk = 0;
        char perr[128] = {0};
        CHECK(!note_pipe_run_builtin(STR("|wc -l"), sample, &ob, &ol, &unk, perr, (isize)sizeof(perr)) && unk == 1 && !ob);
        CHECK(!note_pipe_run_builtin(STR("|sort -n"), sample, &ob, &ol, &unk, perr, (isize)sizeof(perr)) && unk == 1 && !ob);
        CHECK(!note_pipe_run_builtin(STR("|sort | uniq"), sample, &ob, &ol, &unk, perr, (isize)sizeof(perr)) && unk == 1 && !ob);
        CHECK(!note_pipe_run_builtin(STR("|uniq -c"), sample, &ob, &ol, &unk, perr, (isize)sizeof(perr)) && unk == 1 && !ob);
        CHECK(!note_pipe_run_builtin(STR("|grep -n a"), sample, &ob, &ol, &unk, perr, (isize)sizeof(perr)) && unk == 1 && !ob);
        CHECK(!note_pipe_run_builtin(STR("|fmt -w 72"), sample, &ob, &ol, &unk, perr, (isize)sizeof(perr)) && unk == 1 && !ob);
        CHECK(!note_pipe_run_builtin(STR("|number -b"), sample, &ob, &ol, &unk, perr, (isize)sizeof(perr)) && unk == 1 && !ob);

        CHECK(note_pipe_run_builtin(STR("|wc"), sample, &ob, &ol, &unk, perr, (isize)sizeof(perr)) && unk == 0);
        CHECK(str_eq(str_make(ob, ol), STR("2 lines, 2 words, 11 bytes\n")));
        os_mem_free(ob);
        CHECK(note_pipe_run_builtin(STR("|sort"), sample, &ob, &ol, &unk, perr, (isize)sizeof(perr)) && unk == 0);
        CHECK(str_eq(str_make(ob, ol), STR("alpha\nbeta\n")));
        os_mem_free(ob);
        CHECK(note_pipe_run_builtin(STR("|sort -r"), sample, &ob, &ol, &unk, perr, (isize)sizeof(perr)) && unk == 0);
        CHECK(str_eq(str_make(ob, ol), STR("beta\nalpha\n")));
        os_mem_free(ob);
        CHECK(note_pipe_run_builtin(STR("|number"), sample, &ob, &ol, &unk, perr, (isize)sizeof(perr)) && unk == 0);
        CHECK(str_eq(str_make(ob, ol), STR("1. beta\n2. alpha\n")));
        os_mem_free(ob);
        CHECK(note_pipe_run_builtin(STR("|grep -v beta"), sample, &ob, &ol, &unk, perr, (isize)sizeof(perr)) && unk == 0);
        CHECK(str_eq(str_make(ob, ol), STR("alpha\n")));
        os_mem_free(ob);
        CHECK(note_pipe_run_builtin(STR("|fmt 80"), sample, &ob, &ol, &unk, perr, (isize)sizeof(perr)) && unk == 0);
        CHECK(str_eq(str_make(ob, ol), STR("beta alpha\n")));
        os_mem_free(ob);
    }

    /* 4) Compiler Error Format Parser -> Sticky NoteOverlay Inlays */
    i32 ci = note_app_new_scratch_tab(app, 1);
    NoteTab *ctab = &app->tabs[ci];
    ctab->is_scratch = 0;
    cstr_copy_cstr(ctab->path, PATH_CAP, "/proj/src/main.c");
    doc_set_text_mem(&ctab->doc, STR(
        "int ok = 1;\n"
        "int bad_var = foo();\n"
        "int unused_x = 0;\n"
        "return x;\n"));

    Str gcc_out = STR(
        "/proj/src/main.c:2:15: error: undeclared identifier 'foo'\n"
        "/proj/src/main.c:3:5: warning: unused variable 'unused_x'\n");
    CHECK(note_tasks_parse_errors_to_overlays(app, gcc_out, STR("/proj"), STR_EMPTY) == 2);
    CHECK(app->overlay_count == 2);
    CHECK(tab_h_to_idx0(app->overlays[0].tab) == ci && app->overlays[0].line == 1);
    CHECK(app->overlays[0].col_start == 14 && app->overlays[0].col_end == 17);
    CHECK(app->overlays[0].kind == OVL_ERR && cstr_eq(app->overlays[0].author, "task"));
    CHECK(app->overlays[1].line == 2 && app->overlays[1].col_start == 4 && app->overlays[1].kind == OVL_WARN);

    Str msvc_out = STR("main.c(2,15): error C2065: 'foo' undeclared\n");
    CHECK(note_tasks_parse_errors_to_overlays(app, msvc_out, STR("/proj"), STR_EMPTY) == 1);
    CHECK(app->overlays[0].line == 1 && app->overlays[0].col_start == 14 && app->overlays[0].kind == OVL_ERR);

    Str py_out = STR("  File \"/proj/src/main.c\", line 4\nNameError: name 'x' is not defined\n");
    CHECK(note_tasks_parse_errors_to_overlays(app, py_out, STR("/proj"), STR_EMPTY) == 1);
    CHECK(app->overlays[0].line == 3 && app->overlays[0].kind == OVL_ERR);
    CHECK(str_contains_nocase(str_from_cstr(app->overlays[0].label), STR("NameError")));

    Str cust_out = STR("[ERR] /proj/src/main.c @ line 3 col 5 => custom check failed\n");
    Str cust_tpl = STR("[ERR] $file @ line $line col $col => $msg");
    CHECK(note_tasks_parse_errors_to_overlays(app, cust_out, STR("/proj"), cust_tpl) == 1);
    CHECK(app->overlays[0].line == 2 && app->overlays[0].col_start == 4);
    CHECK(cstr_eq(app->overlays[0].label, "custom check failed"));

    /* 5) Run File Task shortcuts (Ctrl+F5 + Shift+F5 alias), dirty auto-save, feedback & Configure File Tasks */
    CHECK(note_cmd_match_key(OS_KEY_F5, OS_MOD_CTRL, FOCUS_EDITOR) == CMD_RUN_FILE_TASK);
    CHECK(note_cmd_match_key(OS_KEY_F5, OS_MOD_SHIFT, FOCUS_EDITOR) == CMD_RUN_FILE_TASK);
    {
        const char *hello_p = "/mock/hello.c";
        Str old_src = STR("int main(void) { return 0; }\n");
        Str new_src = STR("#include <stdio.h>\nint main(void) { printf(\"Hello!\\n\"); return 0; }\n");
        CHECK(os_fs_write_file_atomic(hello_p, old_src.data, old_src.len));
        i32 hi = note_app_new_scratch_tab(app, 1);
        NoteTab *htab = &app->tabs[hi];
        htab->is_scratch = 0;
        cstr_copy_cstr(htab->path, PATH_CAP, hello_p);
        doc_set_text_mem(&htab->doc, new_src);
        htab->doc.dirty = 1;
        CHECK(note_cmd_exec(app, CMD_RUN_FILE_TASK, 19.0));
        /* Built-in [c] rule matched & auto-saved dirty file before spawn attempt (mock subproc returns 0) */
        u8 *saved_b = 0;
        isize saved_n = 0;
        CHECK(os_fs_read_file(hello_p, KB(16), &saved_b, &saved_n));
        CHECK(str_eq(str_make(saved_b, saved_n), new_src));
        os_mem_free(saved_b);
        CHECK(!htab->doc.dirty);
        CHECK(str_contains_nocase(str_from_cstr(app->status_msg), STR("spawn shell")));
    }
    i32 md_i = note_app_new_scratch_tab(app, 1);
    NoteTab *md_tab = &app->tabs[md_i];
    md_tab->is_scratch = 0;
    cstr_copy_cstr(md_tab->path, PATH_CAP, "/proj/notes.md");
    app->status_msg[0] = 0;
    app->save_toast.active = 0;
    CHECK(note_cmd_exec(app, CMD_RUN_FILE_TASK, 20.0));
    CHECK(str_contains_nocase(str_from_cstr(app->status_msg), STR(".md")));
    CHECK(str_contains_nocase(str_from_cstr(app->status_msg), STR("Configure File Tasks")));
    CHECK(app->save_toast.active == 1 && app->save_toast.kind == NOTE_TOAST_INFO);
    CHECK(str_contains_nocase(str_from_cstr(app->save_toast.text), STR(".md")));

    /* Virtual doc tab cannot run tasks: still returns 1 from CMD_RUN_FILE_TASK & shows feedback */
    CHECK(note_tasks_open_output(app));
    app->status_msg[0] = 0;
    app->save_toast.active = 0;
    CHECK(note_cmd_exec(app, CMD_RUN_FILE_TASK, 21.0));
    CHECK(app->status_msg[0] != 0 && app->save_toast.active == 1 && app->save_toast.kind == NOTE_TOAST_INFO);

    /* Configure File Tasks creates starter tasks.ini if missing and opens it in a tab */
    app->no_config = 0;
    cstr_copy_cstr(app->config_dir, PATH_CAP, "/mock/cfg_tasks");
    app->save_toast.active = 0;
    CHECK(note_cmd_exec(app, CMD_CONFIGURE_TASKS, 22.0));
    NoteTab *cfg_tab = note_app_active_tab(app);
    CHECK(cfg_tab && cstr_eq(cfg_tab->path, "/mock/cfg_tasks/tasks.ini"));
    CHECK(tc_doc_contains(&cfg_tab->doc, STR("$filepath")));
    CHECK(tc_doc_contains(&cfg_tab->doc, STR("[default]")));
    CHECK(app->save_toast.active == 1 && app->save_toast.kind == NOTE_TOAST_OK);

    /* Opening Configure File Tasks when tasks.ini already exists preserves user content */
    Str custom_tasks = STR("[md]\ncmd = echo custom\n");
    CHECK(os_fs_write_file_atomic("/mock/cfg_tasks/tasks.ini", custom_tasks.data, custom_tasks.len));
    app->active_tab = md_i;
    CHECK(note_tasks_open_config(app));
    u8 *disk_ini = 0;
    isize disk_len = 0;
    CHECK(os_fs_read_file("/mock/cfg_tasks/tasks.ini", KB(64), &disk_ini, &disk_len));
    CHECK(str_eq(str_make(disk_ini, disk_len), custom_tasks));
    os_mem_free(disk_ini);

    /* --no-config gives clear feedback on Configure File Tasks */
    app->no_config = 1;
    app->save_toast.active = 0;
    CHECK(!note_tasks_open_config(app));
    CHECK(str_contains_nocase(str_from_cstr(app->status_msg), STR("--no-config")));
    CHECK(app->save_toast.active == 1 && app->save_toast.kind == NOTE_TOAST_INFO);

    /* 6) Bottom Output Console: ANSI parsing, Replace+Undo, Append toggle, Full Editing & 2-step Esc */
    ArenaTemp csc = scratch_begin(0, 0);
    Str ansi_raw = STR("\x1b]0;win-title\x07\x1b[2K\x1b[1;31mERR\x1b[0m \x1b[38;5;208m256\x1b[0m \x1b[38;2;10;20;30;4;44mRGB\x1b[0m\r\n");
    Str stripped = note_console_strip_ansi(csc.arena, ansi_raw);
    CHECK(str_eq(stripped, STR("ERR 256 RGB\n")));

    /* Silent success does not auto-open console */
    app->focus = FOCUS_EDITOR;
    note_console_record_run(app, STR("cc -fsyntax-only a.c"), STR("/proj"), STR_EMPTY, 0, 0, 12, 0, 0, 30.0);
    CHECK(!note_console_is_open(app));
    CHECK(app->focus == FOCUS_EDITOR);

    /* Output auto-opens console without stealing keyboard focus */
    note_console_record_run(app, STR("run1"), STR("/proj"), ansi_raw, 1, 0, 25, 0, 1, 31.0);
    CHECK(note_console_is_open(app));
    CHECK(app->focus == FOCUS_EDITOR);
    CHECK(!note_console_is_append(app));
    Str run1_txt = note_console_get_text(app, csc.arena);
    CHECK(str_contains_nocase(run1_txt, STR("ERR 256 RGB")));
    CHECK(!str_contains_nocase(run1_txt, STR("\x1b")));
    i32 run1_spans = note_console_span_count(app);
    CHECK(run1_spans >= 4); /* dim header + ERR + 256 + RGB */

    /* Second run defaults to Replace mode (undoable) */
    note_console_record_run(app, STR("run2"), STR("/proj"), STR("\x1b[32mPASS\x1b[0m\n"), 0, 0, 8, 0, 1, 32.0);
    Str run2_txt = note_console_get_text(app, csc.arena);
    CHECK(str_contains_nocase(run2_txt, STR("PASS")));
    CHECK(!str_contains_nocase(run2_txt, STR("ERR 256 RGB")));
    i32 run2_spans = note_console_span_count(app);
    CHECK(run2_spans >= 2 && run2_spans < run1_spans);

    /* Render console with ANSI spans in dark & light themes + focus via CMD_TOGGLE_CONSOLE */
    SwCanvas ccanv = {0};
    u32 *cpix = (u32 *)os_mem_calloc((usize)(960 * 640), sizeof(u32));
    canvas_init(&ccanv, cpix, 960, 640);
    OS_Input cinp = {0};
    cinp.focused = 1;
    CHECK(note_cmd_exec(app, CMD_TOGGLE_CONSOLE, 32.5));
    CHECK(app->focus == FOCUS_CONSOLE);
    (void)note_app_update_and_render(app, &cinp, &ccanv, 32.5);
    app->theme_id = THEME_LIGHT;
    (void)note_app_update_and_render(app, &cinp, &ccanv, 32.6);
    app->theme_id = THEME_DARK;

    /* Ctrl+Z inside console restores previous run's text AND ANSI span count */
    mem_zero(&cinp, sizeof(cinp));
    cinp.focused = 1;
    cinp.key_count = 1;
    cinp.keys[0].key = OS_KEY_Z;
    cinp.keys[0].mods = OS_MOD_CTRL;
    (void)note_app_update_and_render(app, &cinp, &ccanv, 33.0);
    Str undo_txt = note_console_get_text(app, csc.arena);
    CHECK(str_contains_nocase(undo_txt, STR("ERR 256 RGB")));
    CHECK(note_console_span_count(app) == run1_spans);

    /* Ctrl+Y inside console redoes run2 */
    cinp.keys[0].key = OS_KEY_Y;
    cinp.keys[0].mods = OS_MOD_CTRL;
    (void)note_app_update_and_render(app, &cinp, &ccanv, 33.1);
    CHECK(str_contains_nocase(note_console_get_text(app, csc.arena), STR("PASS")));
    CHECK(note_console_span_count(app) == run2_spans);

    /* Append mode toggle appends instead of replacing */
    note_console_set_append(app, 1);
    CHECK(note_console_is_append(app));
    note_console_record_run(app, STR("run3"), STR("/proj"), STR("THIRD_LINE\n"), 0, 0, 5, 0, 1, 34.0);
    Str app_txt = note_console_get_text(app, csc.arena);
    CHECK(str_contains_nocase(app_txt, STR("PASS")));
    CHECK(str_contains_nocase(app_txt, STR("THIRD_LINE")));

    /* Full text editing directly inside console buffer without editing main tab */
    u64 tab_gen_before = app->tabs[app->active_tab].doc.edit_gen;
    mem_zero(&cinp, sizeof(cinp));
    cinp.focused = 1;
    cstr_copy_cstr((char *)cinp.text_utf8, (isize)sizeof(cinp.text_utf8), "MY_NOTE");
    cinp.text_len = 7;
    (void)note_app_update_and_render(app, &cinp, &ccanv, 35.0);
    CHECK(str_contains_nocase(note_console_get_text(app, csc.arena), STR("MY_NOTE")));
    CHECK(app->tabs[app->active_tab].doc.edit_gen == tab_gen_before);

    /* Two-stage Escape: 1st Esc returns focus to editor; 2nd Esc hides console */
    mem_zero(&cinp, sizeof(cinp));
    cinp.focused = 1;
    cinp.key_count = 1;
    cinp.keys[0].key = OS_KEY_ESCAPE;
    (void)note_app_update_and_render(app, &cinp, &ccanv, 36.0);
    CHECK(app->focus == FOCUS_EDITOR && note_console_is_open(app));
    (void)note_app_update_and_render(app, &cinp, &ccanv, 36.1);
    CHECK(!note_console_is_open(app));

    os_mem_free(cpix);
    scratch_end(csc);

    note_app_shutdown(app);
    os_mem_free(app);
}

/* ---- 6. SQLite B-Tree Fallback + 40 Deterministic Mutated DB Fuzz Cases ---- */

static void test_w13_wr16_be(u8 *p, u16 v) {
    p[0] = (u8)((v >> 8u) & 0xFFu);
    p[1] = (u8)(v & 0xFFu);
}

static void test_w13_wr32_be(u8 *p, u32 v) {
    p[0] = (u8)((v >> 24u) & 0xFFu);
    p[1] = (u8)((v >> 16u) & 0xFFu);
    p[2] = (u8)((v >> 8u) & 0xFFu);
    p[3] = (u8)(v & 0xFFu);
}

static isize test_w13_build_sqlite_fixture(u8 *db, isize cap) {
    enum { PG = 1024, TOTAL = 2048 };
    if (!db || cap < TOTAL) return 0;
    mem_zero(db, TOTAL);

    /* Page 1: 100-byte SQLite 3 file header */
    mem_copy(db, "SQLite format 3", 16u);
    test_w13_wr16_be(db + 16, (u16)PG);
    db[18] = 1u;
    db[19] = 1u;
    db[21] = 64u;
    db[22] = 32u;
    db[23] = 32u;
    test_w13_wr32_be(db + 24, 1u);
    test_w13_wr32_be(db + 28, 2u);
    test_w13_wr32_be(db + 56, 1u);
    test_w13_wr32_be(db + 96, 3045000u);

    /* Page 1: sqlite_master leaf with 1 table: items(id INTEGER PRIMARY KEY, name TEXT, price REAL) */
    static const char kDdl[] = "CREATE TABLE items(id INTEGER PRIMARY KEY, name TEXT, price REAL)";
    const isize ddl_len = (isize)sizeof(kDdl) - 1;
    const isize m_cell_len = 2 + 7 + 5 + 5 + 5 + 1 + ddl_len;
    const u16 m_off = (u16)(PG - m_cell_len);
    db[100] = 0x0Du;
    test_w13_wr16_be(db + 103, 1u);
    test_w13_wr16_be(db + 105, m_off);
    test_w13_wr16_be(db + 108, m_off);
    u8 *mc = db + m_off;
    mc[0] = (u8)(m_cell_len - 2);
    mc[1] = 1u;
    mc[2] = 7u;
    mc[3] = 23u;
    mc[4] = 23u;
    mc[5] = 23u;
    mc[6] = 1u;
    mc[7] = 0x81u;
    mc[8] = 0x0Fu;
    mem_copy(mc + 9, "table", 5u);
    mem_copy(mc + 14, "items", 5u);
    mem_copy(mc + 19, "items", 5u);
    mc[24] = 2u;
    mem_copy(mc + 25, kDdl, (usize)ddl_len);

    /* Page 2: items leaf with 2 rows: (1, "Widget", 19.5) and (2, "Alpha", 4.25) */
    u8 *p2 = db + PG;
    static const u8 kRow1[] = {
        18u, 1u, 4u, 0u, 25u, 7u,
        'W', 'i', 'd', 'g', 'e', 't',
        0x40u, 0x33u, 0x80u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u,
    };
    static const u8 kRow2[] = {
        17u, 2u, 4u, 0u, 23u, 7u,
        'A', 'l', 'p', 'h', 'a',
        0x40u, 0x11u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u,
    };
    const u16 r1_off = (u16)(PG - (isize)sizeof(kRow1));
    const u16 r2_off = (u16)(r1_off - (isize)sizeof(kRow2));
    p2[0] = 0x0Du;
    test_w13_wr16_be(p2 + 3, 2u);
    test_w13_wr16_be(p2 + 5, r2_off);
    test_w13_wr16_be(p2 + 8, r1_off);
    test_w13_wr16_be(p2 + 10, r2_off);
    mem_copy(p2 + r1_off, kRow1, sizeof(kRow1));
    mem_copy(p2 + r2_off, kRow2, sizeof(kRow2));
    return TOTAL;
}

static void test_w13_sqlite_btree_and_fuzz(void) {
    i64 live_before = g_mock_alloc_live;
    u8 *raw = (u8 *)os_mem_alloc(2048u);
    CHECK(raw != 0);
    if (!raw) return;
    isize raw_len = test_w13_build_sqlite_fixture(raw, 2048);
    CHECK(raw_len == 2048);

    CHECK(sqlbt_probe_magic(str_make(raw, raw_len)));
    CHECK(!sqlbt_probe_magic(STR("not a sqlite file")));

    SqlBtDb db;
    CHECK(sqlbt_open(&db, raw, raw_len));
    CHECK(db.page_size == 1024u && db.page_count == 2u && db.obj_count == 1);
    CHECK(cstr_eq(db.objs[0].type, "table") && cstr_eq(db.objs[0].name, "items"));
    CHECK(db.objs[0].root_page == 2u && db.objs[0].est_rows == 2);
    CHECK(db.objs[0].col_count == 3);
    CHECK(cstr_eq(db.objs[0].col_names[0], "id") && db.objs[0].col_pk[0] == 1u);
    CHECK(cstr_eq(db.objs[0].col_names[1], "name") && cstr_eq(db.objs[0].col_names[2], "price"));

    Arena ra = arena_create(KB(16));
    SqlBtResult res;
    CHECK(sqlbt_read_table(&db, 0, &ra, 100, STR_EMPTY, IDX_NONE, 0, &res));
    CHECK(res.col_count == 3 && res.row_count == 2);
    CHECK(str_eq(res.cells[0], STR("1")) && str_eq(res.cells[1], STR("Widget")) && str_eq(res.cells[2], STR("19.5")));
    CHECK(str_eq(res.cells[3], STR("2")) && str_eq(res.cells[4], STR("Alpha")) && str_eq(res.cells[5], STR("4.25")));

    /* Filter substring */
    CHECK(sqlbt_read_table(&db, 0, &ra, 100, STR("alp"), IDX_NONE, 0, &res));
    CHECK(res.row_count == 1 && str_eq(res.cells[1], STR("Alpha")));

    /* Numeric sort ascending & descending on price (col 2), text sort on name (col 1) */
    CHECK(sqlbt_read_table(&db, 0, &ra, 100, STR_EMPTY, 2, 0, &res));
    CHECK(res.row_count == 2 && str_eq(res.cells[2], STR("4.25")) && str_eq(res.cells[5], STR("19.5")));
    CHECK(sqlbt_read_table(&db, 0, &ra, 100, STR_EMPTY, 2, 1, &res));
    CHECK(res.row_count == 2 && str_eq(res.cells[2], STR("19.5")) && str_eq(res.cells[5], STR("4.25")));
    CHECK(sqlbt_read_table(&db, 0, &ra, 100, STR_EMPTY, 1, 0, &res));
    CHECK(res.row_count == 2 && str_eq(res.cells[1], STR("Alpha")) && str_eq(res.cells[4], STR("Widget")));

    arena_destroy(&ra);
    sqlbt_free(&db);

    /* 40 deterministic mutated DB fuzz cases */
    u8 *mut = (u8 *)os_mem_alloc(2048u);
    CHECK(mut != 0);
    u64 rng = 0x53514C4254313301ull;
    for (i32 k = 0; mut && k < 40; ++k) {
        isize mlen = 0;
        tc_mutate_buf(&rng, raw, raw_len, mut, &mlen);
        SqlBtDb fdb;
        if (sqlbt_open(&fdb, mut, mlen)) {
            Arena fa = arena_create(KB(16));
            for (i32 oi = 0; oi < fdb.obj_count && oi < 4; ++oi) {
                SqlBtResult fr;
                (void)sqlbt_read_table(&fdb, oi, &fa, 64, (k & 1) ? STR("a") : STR_EMPTY,
                                       (k % 3 == 0) ? 0 : IDX_NONE, (k & 2) ? 1 : 0, &fr);
            }
            arena_destroy(&fa);
            sqlbt_free(&fdb);
        }
    }
    os_mem_free(mut);
    os_mem_free(raw);
    CHECK(g_mock_alloc_live == live_before);
}

static void run_w10_w13_tests(void) {
    test_w10_ok_color_math();
    test_w10_wasm_vm_and_fuzz();
    test_w10_data_themes_and_grammars();
    test_w11_bincache_and_history();
    test_w11_w12_help_html_plan9_and_errors();
    test_w13_sqlite_btree_and_fuzz();
}
