#pragma once

/*
 * app/bench_gate_ext.h — Extended Layer B Benchmarks (Spreadsheet Formulas, ANSI Console,
 * Split Diff, Wrapped Spell-Check Prose). Pure kit C11 (zero libc/POSIX).
 * Included by app/bench_gate.c right before bg_run_layer_b().
 */

static char *bg_build_sheet_formulas(isize *out_len) {
    usize cap = 131072u;
    char *buf = (char *)os_mem_alloc(cap);
    if (!buf) return 0;
    StrBuf sb = sb_from_buf(buf, (isize)cap);
    sb_cstr(&sb, "Item,Qty,Price,Total,Running,Status\n");
    for (i32 r = 2; r <= 401; ++r) {
        i32 qty = (r % 19) + 1;
        i32 price = ((r * 7) % 90) + 10;
        if (r == 2) {
            sb_fmt(&sb, "Item_%03d,%d,%d,=B2*C2,=D2,=IF(D2>400,\"High\",\"Ok\")\n", r - 1, qty, price);
        } else {
            sb_fmt(&sb, "Item_%03d,%d,%d,=B%d*C%d,=E%d+D%d,=IF(D%d>400,\"High\",\"Ok\")\n",
                   r - 1, qty, price, r, r, r - 1, r, r);
        }
    }
    sb_cstr(&sb, "TOTAL,=SUM(B2:B401),=AVERAGE(C2:C401),=SUM(D2:D401),=MAX(E2:E401),=COUNTIF(D2:D401,\">400\")\n");
    *out_len = sb.len;
    return buf;
}

static char *bg_build_ansi_console(isize *out_len) {
    usize cap = 524288u;
    char *buf = (char *)os_mem_alloc(cap);
    if (!buf) return 0;
    StrBuf sb = sb_from_buf(buf, (isize)cap);
    for (i32 i = 1; i <= 4000; ++i) {
        if ((i % 25) == 0) {
            sb_fmt(&sb, "\x1b[1;31merror:\x1b[0m app/module_%d.c:%d:12: sample diagnostic message #%d\n",
                   i % 16, i, i);
        } else if ((i % 10) == 0) {
            sb_fmt(&sb, "\x1b[33mwarning:\x1b[0m unused variable tmp_%d at src/worker_%d.c:%d\n",
                   i, i % 8, i);
        } else {
            sb_fmt(&sb, "\x1b[32m[PASS]\x1b[0m step %04d completed in \x1b[36m%d.%dms\x1b[0m\n",
                   i, i % 9, i % 10);
        }
    }
    *out_len = sb.len;
    return buf;
}

static char *bg_build_diff_side(b32 modified, isize *out_len) {
    usize cap = 393216u;
    char *buf = (char *)os_mem_alloc(cap);
    if (!buf) return 0;
    StrBuf sb = sb_from_buf(buf, (isize)cap);
    for (i32 i = 0; i < 4000; ++i) {
        if (modified && (i % 10) == 5) {
            sb_fmt(&sb, "    i32 val_%04d = compute_updated_hash(seed + %d, mask ^ 0xFF);\n", i, i * 3);
        } else {
            sb_fmt(&sb, "    i32 val_%04d = compute_baseline_hash(seed + %d, mask);\n", i, i);
        }
    }
    *out_len = sb.len;
    return buf;
}

static char *bg_build_spell_prose(isize *out_len) {
    usize cap = 131072u;
    char *buf = (char *)os_mem_alloc(cap);
    if (!buf) return 0;
    StrBuf sb = sb_from_buf(buf, (isize)cap);
    for (i32 i = 0; i < 180; ++i) {
        sb_fmt(&sb,
               "Paragraph %d describes a long wrapped prose sentence with several normal English words "
               "and an occasional mispelled tokken plus https://example.com/docs/path/%d to exercise "
               "both word-wrap layout and inline spell-check wave caching across frames.\n\n",
               i + 1, i + 1);
    }
    *out_len = sb.len;
    return buf;
}

static void bg_run_layer_b_ext(f64 t_sol, BenchResult *results, i32 *io_bi) {
    f64 samples[BG_TIMED_RUNS];
    OS_Input k_sc = bg_base_input(BG_WIN_W, BG_WIN_H);
    k_sc.mouse_in_window = 1;
    k_sc.mouse_x = BG_WIN_W / 2;
    k_sc.mouse_y = BG_WIN_H / 2;
    k_sc.scroll_y = 3.0f;
    k_sc.scroll_is_smooth = 1;

    /* 13. sheet_formulas_400 */
    {
        isize slen = 0;
        char *sbuf = bg_build_sheet_formulas(&slen);
        SwCanvas cv = {0};
        NoteApp *app = bg_new_app(&cv, BG_WIN_W, BG_WIN_H);
        f64 now = 1000.0;
        bg_setup_tab(app, 0, "sheet.csv", SYN_LANG_CSV, 1, str_make(sbuf, slen), 0);
        app->tabs[0].view_id = VIEW_TABLE;
        OS_Input idle = bg_base_input(BG_WIN_W, BG_WIN_H);
        bg_render_present(app, &idle, &cv, now);
        now += 0.016;
        (void)bg_time_loop(app, &cv, &k_sc, &now, 0, samples);
        bg_record(&results[(*io_bi)++], "sheet_formulas_400", samples, t_sol, 25.0, 20.0, 1);
        bg_free_app(app);
        os_mem_free(sbuf);
    }

    /* 14. console_4k_ansi_scroll */
    {
        isize clen = 0;
        char *cbuf = bg_build_ansi_console(&clen);
        SwCanvas cv = {0};
        NoteApp *app = bg_new_app(&cv, BG_WIN_W, BG_WIN_H);
        f64 now = 1100.0;
        bg_setup_tab(app, 0, "main.c", SYN_LANG_C, 0, STR("int main(void) { return 0; }\n"), 0);
        note_console_record_run(app, STR("build"), STR("/tmp"), str_make(cbuf, clen),
                                0, 0, 12, 0, 1, now);
        OS_Input csc = bg_base_input(BG_WIN_W, BG_WIN_H);
        csc.mouse_in_window = 1;
        csc.mouse_x = BG_WIN_W / 2;
        csc.mouse_y = BG_WIN_H - 120;
        csc.scroll_y = -3.0f;
        csc.scroll_is_smooth = 1;
        OS_Input idle = bg_base_input(BG_WIN_W, BG_WIN_H);
        bg_render_present(app, &idle, &cv, now);
        now += 0.016;
        (void)bg_time_loop(app, &cv, &csc, &now, 0, samples);
        bg_record(&results[(*io_bi)++], "console_4k_ansi_scroll", samples, t_sol, 20.0, 18.0, 1);
        bg_free_app(app);
        os_mem_free(cbuf);
    }

    /* 15. diff_4k_scroll */
    {
        isize alen = 0;
        isize blen = 0;
        char *abuf = bg_build_diff_side(0, &alen);
        char *bbuf = bg_build_diff_side(1, &blen);
        SwCanvas cv = {0};
        NoteApp *app = bg_new_app(&cv, BG_WIN_W, BG_WIN_H);
        f64 now = 1200.0;
        bg_setup_tab(app, 0, "left.c", SYN_LANG_C, 0, str_make(abuf, alen), 0);
        i32 t2 = note_app_new_scratch_tab(app, 1);
        bg_setup_tab(app, t2, "right.c", SYN_LANG_C, 0, str_make(bbuf, blen), 0);
        b32 opened = note_diff_open_tabs(app, 0, t2);
        OS_Input idle = bg_base_input(BG_WIN_W, BG_WIN_H);
        bg_render_present(app, &idle, &cv, now);
        now += 0.016;
        (void)bg_time_loop(app, &cv, &k_sc, &now, 0, samples);
        bg_record(&results[(*io_bi)++], "diff_4k_scroll", samples, t_sol, 25.0, 20.0, opened);
        bg_free_app(app);
        os_mem_free(abuf);
        os_mem_free(bbuf);
    }

    /* 16. spell_wrapped_prose */
    {
        isize plen = 0;
        char *pbuf = bg_build_spell_prose(&plen);
        SwCanvas cv = {0};
        NoteApp *app = bg_new_app(&cv, BG_WIN_W, BG_WIN_H);
        app->spell_check = 1;
        app->word_wrap = 1;
        f64 now = 1300.0;
        bg_setup_tab(app, 0, "prose.md", SYN_LANG_MARKDOWN, 0, str_make(pbuf, plen), 0);
        OS_Input idle = bg_base_input(BG_WIN_W, BG_WIN_H);
        bg_render_present(app, &idle, &cv, now);
        now += 0.016;
        (void)bg_time_loop(app, &cv, &k_sc, &now, 0, samples);
        bg_record(&results[(*io_bi)++], "spell_wrapped_prose", samples, t_sol, 25.0, 20.0, 1);
        bg_free_app(app);
        os_mem_free(pbuf);
    }
}
