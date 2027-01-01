#pragma once

/*
 * app/test_mcts_stress.h — Multi-Format Real-World Stress Suite (Pure C11, Zero Libc/X11).
 *
 * Included by app/test_mcts.c after MctsSession & headless helpers are declared.
 * Benchmarks & verifies zero UiVerify violations across:
 *   1. 9 MB sqlite3.c-scale C file (doc_count_matches_ex2 near line 215k, EOF jump, minimap)
 *   2. 50,000-row CSV in VIEW_TABLE (scroll + sort)
 *   3. 3,200+ shape complex SVG (complexity cap + fast render)
 *   4. 10,368-triangle high-poly OBJ + MTL (3D rasterizer + orbit + wireframe + 0 leaks)
 *   5. 120-node, 240-edge DOT graph (Sugiyama layout + render)
 *   6. 15,000-line mixed ISO/syslog/Logfmt .log file (syntax + note_log_to_csv + VIEW_TABLE)
 *   7. Real ELF binary + synthetic PE32+ (VIEW_BIN_INFO across all 6 tabs)
 *   8. PDF + EPUB round-trip & SQLite live expression/query eval
 */

typedef struct {
    f64 sqlite3_ms;
    f64 csv50k_ms;
    f64 svg3k_ms;
    f64 obj10k_ms;
    f64 dot120_ms;
    f64 log15k_ms;
    f64 bin_ms;
    f64 doc_rt_ms;
    f64 sqlite_eval_ms;
    i32 failures;
} MctsStressStats;

/* ---- Binary & SQLite Fixture Builders (Shared with MCTS Seeds) ---- */

static void mcts_wr16_le(u8 *p, u16 v) {
    p[0] = (u8)(v & 0xFFu);
    p[1] = (u8)((v >> 8u) & 0xFFu);
}

static void mcts_wr32_le(u8 *p, u32 v) {
    p[0] = (u8)(v & 0xFFu);
    p[1] = (u8)((v >> 8u) & 0xFFu);
    p[2] = (u8)((v >> 16u) & 0xFFu);
    p[3] = (u8)((v >> 24u) & 0xFFu);
}

static void mcts_wr64_le(u8 *p, u64 v) {
    mcts_wr32_le(p, (u32)(v & 0xFFFFFFFFull));
    mcts_wr32_le(p + 4, (u32)((v >> 32u) & 0xFFFFFFFFull));
}

static void mcts_wr16_be(u8 *p, u16 v) {
    p[0] = (u8)((v >> 8u) & 0xFFu);
    p[1] = (u8)(v & 0xFFu);
}

static void mcts_wr32_be(u8 *p, u32 v) {
    p[0] = (u8)((v >> 24u) & 0xFFu);
    p[1] = (u8)((v >> 16u) & 0xFFu);
    p[2] = (u8)((v >> 8u) & 0xFFu);
    p[3] = (u8)(v & 0xFFu);
}

static isize mcts_build_pe32p_fixture(u8 *buf, isize cap) {
    enum {
        PE_TOTAL = 1536,
        PE_OFF   = 0x80,
        OPT_SZ   = 240,
        SEC_OFF  = PE_OFF + 24 + OPT_SZ,
        RAW_TXT  = 0x200,
        RAW_RDAT = 0x400,
    };
    if (!buf || cap < PE_TOTAL) return 0;
    mem_zero(buf, (usize)PE_TOTAL);

    buf[0] = 'M';
    buf[1] = 'Z';
    mcts_wr32_le(buf + NBIN_PE_LFANEW_OFF, (u32)PE_OFF);

    u8 *pe = buf + PE_OFF;
    pe[0] = 'P';
    pe[1] = 'E';
    u8 *coff = pe + NBIN_PE_SIG_SIZE;
    mcts_wr16_le(coff, (u16)NBIN_PE_MACH_X64);
    mcts_wr16_le(coff + NBIN_PE_COFF_NSEC_OFF, 2u);
    mcts_wr16_le(coff + NBIN_PE_COFF_OPTSZ_OFF, (u16)OPT_SZ);
    mcts_wr16_le(coff + NBIN_PE_COFF_CHAR_OFF, 0x0022u);

    u8 *opt = pe + NBIN_PE_HDR_MIN;
    mcts_wr16_le(opt, (u16)NBIN_PE_MAGIC_64);
    mcts_wr32_le(opt + NBIN_PE_OPT_ENTRY_OFF, 0x1000u);
    mcts_wr64_le(opt + NBIN_PE_OPT64_BASE_OFF, 0x0000000140000000ull);
    mcts_wr16_le(opt + NBIN_PE_OPT_SUBSYS_OFF, (u16)NBIN_PE_SUBSYS_CUI);
    mcts_wr16_le(opt + NBIN_PE_OPT_DLLCH_OFF,
                 (u16)(NBIN_PE_DLL_ASLR | NBIN_PE_DLL_HI_ASLR | NBIN_PE_DLL_NX | NBIN_PE_DLL_CFG));
    mcts_wr32_le(opt + NBIN_PE_OPT64_NRVA_OFF, 16u);

    u8 *s0 = buf + SEC_OFF;
    mem_copy(s0, ".text", 5u);
    mcts_wr32_le(s0 + NBIN_PE_SEC_VSIZE_OFF, 0x200u);
    mcts_wr32_le(s0 + NBIN_PE_SEC_VADDR_OFF, 0x1000u);
    mcts_wr32_le(s0 + NBIN_PE_SEC_RAWSZ_OFF, 0x200u);
    mcts_wr32_le(s0 + NBIN_PE_SEC_RAWOF_OFF, (u32)RAW_TXT);
    mcts_wr32_le(s0 + NBIN_PE_SEC_CHAR_OFF, NBIN_PE_SCN_MEM_R | NBIN_PE_SCN_MEM_X);

    u8 *s1 = s0 + NBIN_PE_SEC_HDR_SIZE;
    mem_copy(s1, ".rdata", 6u);
    mcts_wr32_le(s1 + NBIN_PE_SEC_VSIZE_OFF, 0x200u);
    mcts_wr32_le(s1 + NBIN_PE_SEC_VADDR_OFF, 0x2000u);
    mcts_wr32_le(s1 + NBIN_PE_SEC_RAWSZ_OFF, 0x200u);
    mcts_wr32_le(s1 + NBIN_PE_SEC_RAWOF_OFF, (u32)RAW_RDAT);
    mcts_wr32_le(s1 + NBIN_PE_SEC_CHAR_OFF, NBIN_PE_SCN_MEM_R);

    for (i32 i = 0; i < 128; ++i) buf[RAW_TXT + i] = (u8)((i * 37 + 0x90) & 0xFF);
    static const char kPeStrs[] =
        "NoteDeskSyntheticPE32Plus\0kernel32.dll\0GetProcessHeap\0mcts_binary_probe_ok\0";
    mem_copy(buf + RAW_RDAT, kPeStrs, sizeof(kPeStrs));
    return PE_TOTAL;
}

static isize mcts_build_sqlite_db(u8 *db, isize cap) {
    enum { PG = 1024, TOTAL = 2048 };
    if (!db || cap < TOTAL) return 0;
    mem_zero(db, (usize)TOTAL);

    mem_copy(db, "SQLite format 3", 16u);
    mcts_wr16_be(db + 16, (u16)PG);
    db[18] = 1u;
    db[19] = 1u;
    db[21] = 64u;
    db[22] = 32u;
    db[23] = 32u;
    mcts_wr32_be(db + 24, 1u);
    mcts_wr32_be(db + 28, 2u);
    mcts_wr32_be(db + 56, 1u);
    mcts_wr32_be(db + 96, 3045000u);

    static const char kDdl[] = "CREATE TABLE items(id INTEGER PRIMARY KEY, name TEXT, price REAL)";
    const isize dlen = (isize)sizeof(kDdl) - 1;
    const isize clen = 27 + dlen - 2;
    const u16 m_off = (u16)(PG - (clen + 2));
    db[100] = 0x0Du;
    mcts_wr16_be(db + 103, 1u);
    mcts_wr16_be(db + 105, m_off);
    mcts_wr16_be(db + 108, m_off);
    u8 *mc = db + m_off;
    mc[0] = (u8)clen;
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
    mem_copy(mc + 25, kDdl, (usize)dlen);

    u8 *p2 = db + PG;
    static const u8 kR1[] = {
        18u, 1u, 4u, 0u, 25u, 7u, 'W', 'i', 'd', 'g', 'e', 't',
        0x40u, 0x33u, 0x80u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u,
    };
    static const u8 kR2[] = {
        17u, 2u, 4u, 0u, 23u, 7u, 'A', 'l', 'p', 'h', 'a',
        0x40u, 0x11u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u,
    };
    const u16 o1 = (u16)(PG - (isize)sizeof(kR1));
    const u16 o2 = (u16)(o1 - (isize)sizeof(kR2));
    p2[0] = 0x0Du;
    mcts_wr16_be(p2 + 3, 2u);
    mcts_wr16_be(p2 + 5, o2);
    mcts_wr16_be(p2 + 8, o1);
    mcts_wr16_be(p2 + 10, o2);
    mem_copy(p2 + o1, kR1, sizeof(kR1));
    mem_copy(p2 + o2, kR2, sizeof(kR2));
    return TOTAL;
}

static void mcts_tmp_path(char *out, isize cap, const char *suffix) {
    cstr_fmt(out, cap, "/tmp/notedesk_mcts_%u_%s", os_get_pid(), suffix);
}

/* ---- 1. 9 MB sqlite3.c-Scale C File Stress Test ---- */

static i32 mcts_stress_sqlite3_c(MctsSession *s, f64 *out_ms) {
    i32 fails = 0;
    char path[PATH_CAP];
    mcts_tmp_path(path, PATH_CAP, "sqlite3_scale.c");

    OS_FileWriter w = {0};
    if (!os_fs_writer_open(&w, path)) {
        mcts_printf("STRESS_FAIL sqlite3_c: cannot open temp file %s\n", path);
        return 1;
    }
    char *chunk = (char *)os_mem_alloc(65536u);
    if (!chunk) {
        os_fs_writer_abort(&w);
        return 1;
    }
    isize cpos = 0;
    enum { TOTAL_LINES = 220000, NEEDLE_LINE = 215000 };
    for (i32 ln = 0; ln < TOTAL_LINES; ++ln) {
        isize n = 0;
        if (ln == NEEDLE_LINE) {
            n = cstr_fmt(chunk + cpos, 65536 - cpos,
                         "static int sqlite3_mcts_unique_needle_215000(int v) { return v + 42; }\n");
        } else if ((ln & 15) == 0) {
            n = cstr_fmt(chunk + cpos, 65536 - cpos,
                         "/* SQLite amalgamated block %06d: btree page cursor walk */\n", ln);
        } else {
            n = cstr_fmt(chunk + cpos, 65536 - cpos,
                         "  rc += sqlite3BtreeStep(pCur, %d, 0x%04X);\n", ln, (u32)(ln & 0xFFFF));
        }
        cpos += n;
        if (cpos >= 60000) {
            if (!os_fs_writer_write(&w, (const u8 *)chunk, cpos)) fails++;
            cpos = 0;
        }
    }
    if (cpos > 0 && !os_fs_writer_write(&w, (const u8 *)chunk, cpos)) fails++;
    os_mem_free(chunk);
    if (!os_fs_writer_commit(&w)) fails++;

    f64 t0 = os_now_sec();
    mcts_reset_app(s, 1280, 720);
    i32 tidx = note_app_open_path(s->app, path, 0);
    if (tidx < 0 || tidx >= s->app->tab_count) {
        mcts_printf("STRESS_FAIL sqlite3_c: open failed\n");
        os_fs_remove(path);
        return 1;
    }
    NoteTab *tab = &s->app->tabs[tidx];
    if (tab->doc.total_bytes < 8 * 1024 * 1024) {
        mcts_printf("STRESS_FAIL sqlite3_c: expected >=8MB got %lld\n", tab->doc.total_bytes);
        fails++;
    }
    b32 capped = 0;
    Str needle = STR("sqlite3_mcts_unique_needle_215000");
    i32 matches = doc_count_matches_ex2(&tab->doc, needle, 1, 0, NOTE_MAX_FIND_COUNT, &capped);
    if (matches < 1) {
        mcts_printf("STRESS_FAIL sqlite3_c: doc_count_matches_ex2 returned %d (expected >=1)\n", matches);
        fails++;
    }
    i64 mlo = 0;
    i64 mhi = 0;
    if (!doc_find_next_ex(&tab->doc, needle, 0, 1, 0, 0, &mlo, &mhi) || mlo <= 0) {
        mcts_printf("STRESS_FAIL sqlite3_c: doc_find_next_ex missed needle\n");
        fails++;
    }

    s->app->show_minimap = 1;
    s->app->syntax_highlight = 1;
    s->app->word_wrap = 0;
    doc_move_cursor(&tab->doc, tab->doc.total_bytes, 0);
    note_app_ensure_cursor_visible(s->app, tab);
    fails += mcts_step_frame(s, "stress_sqlite3_eof");
    doc_move_cursor(&tab->doc, mlo, 0);
    note_app_ensure_cursor_visible(s->app, tab);
    fails += mcts_step_frame(s, "stress_sqlite3_needle");
    fails += mcts_verify_invariants(s, "stress_sqlite3");
    *out_ms = (os_now_sec() - t0) * 1000.0;

    mcts_shutdown_app(s);
    os_fs_remove(path);
    return fails;
}

/* ---- 2. 50,000-Row CSV Stress Test ---- */

static i32 mcts_stress_csv50k(MctsSession *s, f64 *out_ms) {
    i32 fails = 0;
    NoteTblBuf b = note_tbl_buf_init(2 * 1024 * 1024);
    note_tbl_buf_push_str(&b, STR("id,name,region,amount,score\n"));
    static const char *const kReg[4] = { "North", "South", "East", "West" };
    char row[96];
    for (i32 i = 0; i < 50000; ++i) {
        i32 val = (i * 7919) % 100000;
        isize n = cstr_fmt(row, (isize)sizeof(row), "%d,item_%05d,%s,%d.%02d,%d\n",
                           i, i, kReg[i & 3], val / 100, val % 100, (i * 31) % 997);
        note_tbl_buf_push(&b, (const u8 *)row, (i64)n);
    }

    f64 t0 = os_now_sec();
    mcts_reset_app(s, 1280, 720);
    NoteTab *tab = note_app_active_tab(s->app);
    tab->is_scratch = 0;
    cstr_copy_cstr(tab->path, PATH_CAP, "/tmp/mcts_50k.csv");
    cstr_copy_cstr(tab->display_title, NOTE_TITLE_CAP, "mcts_50k.csv");
    doc_set_text_mem(&tab->doc, str_make(b.data, (isize)b.len));
    note_tbl_buf_free(&b);
    tab->lang = SYN_LANG_CSV;
    (void)note_tab_set_view(s->app, tab, VIEW_TABLE);
    NoteTableState *ts = note_tab_ensure_table_state(tab);
    if (!ts) return 1;
    ts->has_header = 1;
    ts->cur_col = 3;

    fails += mcts_step_frame(s, "stress_csv_top");
    ts->scroll_row = 25000;
    s->inp.mouse_x = 640;
    s->inp.mouse_y = 360;
    s->inp.scroll_y = 6.0f;
    fails += mcts_step_frame(s, "stress_csv_scroll");
    if (!note_table_exec_cmd(s->app, CMD_TABLE_SORT_ASC, s->now_sec)) {
        mcts_printf("STRESS_FAIL csv50k: sort command failed\n");
        fails++;
    }
    fails += mcts_step_frame(s, "stress_csv_sorted");
    fails += mcts_verify_invariants(s, "stress_csv50k");
    *out_ms = (os_now_sec() - t0) * 1000.0;
    return fails;
}

/* ---- 3. Complex SVG Stress Test (3,200+ Shapes) ---- */

static i32 mcts_stress_svg3k(MctsSession *s, f64 *out_ms) {
    i32 fails = 0;
    NoteTblBuf b = note_tbl_buf_init(256 * 1024);
    note_tbl_buf_push_str(&b, STR("<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 800 600\">\n"));
    char line[128];
    for (i32 i = 0; i < 3200; ++i) {
        i32 x = (i * 19) % 760;
        i32 y = (i * 23) % 560;
        isize n = 0;
        if ((i & 1) == 0) {
            n = cstr_fmt(line, (isize)sizeof(line),
                         "<rect x=\"%d\" y=\"%d\" width=\"24\" height=\"18\" fill=\"#%02x%02x88\"/>\n",
                         x, y, (i * 7) & 0xFF, (i * 13) & 0xFF);
        } else {
            n = cstr_fmt(line, (isize)sizeof(line),
                         "<circle cx=\"%d\" cy=\"%d\" r=\"9\" stroke=\"#33aaff\" fill=\"none\"/>\n",
                         x + 10, y + 10);
        }
        note_tbl_buf_push(&b, (const u8 *)line, (i64)n);
    }
    note_tbl_buf_push_str(&b, STR("</svg>\n"));

    f64 t0 = os_now_sec();
    mcts_reset_app(s, 1280, 720);
    NoteTab *tab = note_app_active_tab(s->app);
    tab->is_scratch = 0;
    cstr_copy_cstr(tab->path, PATH_CAP, "/tmp/mcts_complex.svg");
    cstr_copy_cstr(tab->display_title, NOTE_TITLE_CAP, "mcts_complex.svg");
    doc_set_text_mem(&tab->doc, str_make(b.data, (isize)b.len));
    note_tbl_buf_free(&b);
    tab->lang = SYN_LANG_XML;
    (void)note_tab_set_view(s->app, tab, VIEW_VISUAL_PREVIEW);

    fails += mcts_step_frame(s, "stress_svg3k");
    if (!tab->vis_preview) {
        mcts_printf("STRESS_FAIL svg3k: vis_preview not created\n");
        fails++;
    }
    fails += mcts_verify_invariants(s, "stress_svg3k");
    *out_ms = (os_now_sec() - t0) * 1000.0;
    return fails;
}

/* ---- 4. High-Poly OBJ + MTL Stress Test (10,368 Triangles) ---- */

static i32 mcts_stress_obj10k(MctsSession *s, f64 *out_ms) {
    i32 fails = 0;
    char mtl_path[PATH_CAP];
    char obj_path[PATH_CAP];
    mcts_tmp_path(mtl_path, PATH_CAP, "mesh.mtl");
    mcts_tmp_path(obj_path, PATH_CAP, "mesh.obj");
    const char *mtl_base = cstr_find_last_char(mtl_path, '/');
    mtl_base = mtl_base ? (mtl_base + 1) : mtl_path;

    static const char kMtl[] =
        "newmtl mat0\nKd 0.85 0.35 0.25\nKs 0.5 0.5 0.5\nNs 48\n"
        "newmtl mat1\nKd 0.25 0.65 0.85\nKs 0.4 0.4 0.4\nNs 32\n"
        "newmtl mat2\nKd 0.35 0.80 0.40\nKs 0.3 0.3 0.3\nNs 24\n";
    if (!os_fs_write_file_atomic(mtl_path, (const u8 *)kMtl, (isize)sizeof(kMtl) - 1)) fails++;

    NoteTblBuf b = note_tbl_buf_init(512 * 1024);
    char line[128];
    isize hn = cstr_fmt(line, (isize)sizeof(line), "mtllib %s\n", mtl_base);
    note_tbl_buf_push(&b, (const u8 *)line, (i64)hn);

    enum { GRID = 72 };
    for (i32 iy = 0; iy <= GRID; ++iy) {
        f32 fy = ((f32)iy / (f32)GRID) * 2.0f - 1.0f;
        for (i32 ix = 0; ix <= GRID; ++ix) {
            f32 fx = ((f32)ix / (f32)GRID) * 2.0f - 1.0f;
            f32 fz = 0.25f * (1.0f - (fx * fx + fy * fy) * 0.5f);
            isize n = cstr_fmt(line, (isize)sizeof(line), "v %.3f %.3f %.3f\n",
                               (f64)fx, (f64)fy, (f64)fz);
            note_tbl_buf_push(&b, (const u8 *)line, (i64)n);
        }
    }
    i32 stride = GRID + 1;
    for (i32 iy = 0; iy < GRID; ++iy) {
        if (iy == 0) note_tbl_buf_push_str(&b, STR("usemtl mat0\n"));
        else if (iy == GRID / 3) note_tbl_buf_push_str(&b, STR("usemtl mat1\n"));
        else if (iy == (GRID * 2) / 3) note_tbl_buf_push_str(&b, STR("usemtl mat2\n"));
        for (i32 ix = 0; ix < GRID; ++ix) {
            i32 v0 = iy * stride + ix + 1;
            i32 v1 = v0 + 1;
            i32 v2 = v0 + stride;
            i32 v3 = v2 + 1;
            isize n = cstr_fmt(line, (isize)sizeof(line), "f %d %d %d\nf %d %d %d\n",
                               v0, v1, v3, v0, v3, v2);
            note_tbl_buf_push(&b, (const u8 *)line, (i64)n);
        }
    }
    if (!os_fs_write_file_atomic(obj_path, b.data, (isize)b.len)) fails++;
    note_tbl_buf_free(&b);

    f64 t0 = os_now_sec();
    mcts_reset_app(s, 1280, 720);
    i32 tidx = note_app_open_path(s->app, obj_path, 0);
    if (tidx < 0) {
        mcts_printf("STRESS_FAIL obj10k: open failed\n");
        os_fs_remove(obj_path);
        os_fs_remove(mtl_path);
        return 1;
    }
    NoteTab *tab = &s->app->tabs[tidx];
    (void)note_tab_set_view(s->app, tab, VIEW_VISUAL_PREVIEW);
    fails += mcts_step_frame(s, "stress_obj_init");

    /* Simulate interactive 3D orbit drag inside preview pane */
    s->inp.mouse_x = 960;
    s->inp.mouse_y = 360;
    s->inp.btn_down[OS_MBTN_LEFT] = 1;
    s->inp.btn_pressed[OS_MBTN_LEFT] = 1;
    fails += mcts_step_frame(s, "stress_obj_drag0");
    s->inp.mouse_x = 1040;
    s->inp.mouse_y = 310;
    fails += mcts_step_frame(s, "stress_obj_drag1");
    s->inp.btn_down[OS_MBTN_LEFT] = 0;
    s->inp.btn_released[OS_MBTN_LEFT] = 1;
    fails += mcts_step_frame(s, "stress_obj_drag2");

    (void)mcts_click_widget_sub(s, STR("Wireframe"), "stress_obj_wire");
    fails += mcts_verify_invariants(s, "stress_obj10k");
    *out_ms = (os_now_sec() - t0) * 1000.0;

    mcts_shutdown_app(s);
    os_fs_remove(obj_path);
    os_fs_remove(mtl_path);
    return fails;
}

/* ---- 5. Large DOT Graph Stress Test (120 Nodes, 240 Edges) ---- */

static i32 mcts_stress_dot120(MctsSession *s, f64 *out_ms) {
    i32 fails = 0;
    NoteTblBuf b = note_tbl_buf_init(32 * 1024);
    note_tbl_buf_push_str(&b, STR("digraph StressGraph {\n  rankdir=LR;\n"));
    char line[96];
    for (i32 i = 0; i < 120; ++i) {
        static const char *const kSh[4] = { "box", "ellipse", "diamond", "circle" };
        isize n = cstr_fmt(line, (isize)sizeof(line),
                           "  n%d [label=\"Node %d\", shape=%s];\n", i, i, kSh[i & 3]);
        note_tbl_buf_push(&b, (const u8 *)line, (i64)n);
    }
    for (i32 i = 0; i < 120; ++i) {
        i32 dst1 = (i + 1) % 120;
        i32 dst2 = (i * 7 + 13) % 120;
        isize n = cstr_fmt(line, (isize)sizeof(line), "  n%d -> n%d;\n  n%d -> n%d;\n",
                           i, dst1, i, dst2);
        note_tbl_buf_push(&b, (const u8 *)line, (i64)n);
    }
    note_tbl_buf_push_str(&b, STR("}\n"));

    f64 t0 = os_now_sec();
    mcts_reset_app(s, 1280, 720);
    NoteTab *tab = note_app_active_tab(s->app);
    tab->is_scratch = 0;
    cstr_copy_cstr(tab->path, PATH_CAP, "/tmp/mcts_graph120.dot");
    cstr_copy_cstr(tab->display_title, NOTE_TITLE_CAP, "mcts_graph120.dot");
    doc_set_text_mem(&tab->doc, str_make(b.data, (isize)b.len));
    note_tbl_buf_free(&b);
    tab->lang = SYN_LANG_DOT;
    (void)note_tab_set_view(s->app, tab, VIEW_VISUAL_PREVIEW);

    fails += mcts_step_frame(s, "stress_dot120");
    fails += mcts_verify_invariants(s, "stress_dot120");
    *out_ms = (os_now_sec() - t0) * 1000.0;
    return fails;
}

/* ---- 6. Large .log File Stress Test (15,000 Mixed ISO/Syslog/Logfmt Lines) ---- */

static i32 mcts_stress_log15k(MctsSession *s, f64 *out_ms) {
    i32 fails = 0;
    NoteTblBuf b = note_tbl_buf_init(1024 * 1024);
    char line[160];
    static const char *const kLvl[4] = { "INFO", "WARN", "ERROR", "DEBUG" };
    for (i32 i = 0; i < 15000; ++i) {
        isize n = 0;
        i32 sec = i % 60;
        i32 min = (i / 60) % 60;
        if ((i % 3) == 0) {
            n = cstr_fmt(line, (isize)sizeof(line),
                         "2026-04-01T12:%02d:%02dZ %s auth req=%d user=u%d latency=%dms\n",
                         min, sec, kLvl[i & 3], i, i % 97, (i * 11) % 250);
        } else if ((i % 3) == 1) {
            n = cstr_fmt(line, (isize)sizeof(line),
                         "Apr 01 12:%02d:%02d srv01 worker[%d]: processed job #%d status=ok\n",
                         min, sec, 100 + (i % 8), i);
        } else {
            n = cstr_fmt(line, (isize)sizeof(line),
                         "ts=2026-04-01T12:%02d:%02dZ level=%s svc=db msg=\"query_%d\" rows=%d\n",
                         min, sec, kLvl[(i >> 1) & 3], i, (i * 3) % 500);
        }
        note_tbl_buf_push(&b, (const u8 *)line, (i64)n);
    }

    f64 t0 = os_now_sec();
    mcts_reset_app(s, 1280, 720);
    NoteTab *tab = note_app_active_tab(s->app);
    tab->is_scratch = 0;
    cstr_copy_cstr(tab->path, PATH_CAP, "/tmp/mcts_server.log");
    cstr_copy_cstr(tab->display_title, NOTE_TITLE_CAP, "mcts_server.log");
    Str log_str = str_make(b.data, (isize)b.len);
    doc_set_text_mem(&tab->doc, log_str);
    tab->lang = SYN_LANG_LOG;
    fails += mcts_step_frame(s, "stress_log_raw");

    Arena csv_a = arena_create(MB(2));
    Str csv_out = STR_EMPTY;
    if (!note_log_to_csv(&csv_a, log_str, &csv_out) || csv_out.len < 1024) {
        mcts_printf("STRESS_FAIL log15k: note_log_to_csv failed (len=%lld)\n", (i64)csv_out.len);
        fails++;
    } else {
        i32 ti = note_app_new_scratch_tab(s->app, 1);
        NoteTab *tt = &s->app->tabs[ti];
        doc_set_text_mem(&tt->doc, csv_out);
        tt->lang = SYN_LANG_CSV;
        (void)note_tab_set_view(s->app, tt, VIEW_TABLE);
        fails += mcts_step_frame(s, "stress_log_table");
    }
    arena_destroy(&csv_a);
    note_tbl_buf_free(&b);
    fails += mcts_verify_invariants(s, "stress_log15k");
    *out_ms = (os_now_sec() - t0) * 1000.0;
    return fails;
}

/* ---- 7. Real ELF Binary + Synthetic PE32+ Stress Test ---- */

static i32 mcts_exercise_bin_tabs(MctsSession *s, const char *tag) {
    i32 fails = mcts_step_frame(s, tag);
    static const char *const kTabPrefixes[6] = {
        "Libraries (", "Sections (", "Exports (", "Imports (", "Strings (", "Overview",
    };
    for (i32 i = 0; i < 6; ++i) {
        if (!mcts_click_widget_sub(s, str_from_cstr(kTabPrefixes[i]), tag)) {
            mcts_printf("STRESS_FAIL %s: missing bin tab '%s'\n", tag, kTabPrefixes[i]);
            fails++;
        }
        s->inp.mouse_x = 640;
        s->inp.mouse_y = 400;
        s->inp.scroll_y = 3.0f;
        fails += mcts_step_frame(s, tag);
    }
    return fails;
}

static i32 mcts_stress_binaries(MctsSession *s, f64 *out_ms) {
    i32 fails = 0;
    f64 t0 = os_now_sec();

    /* Part A: Real ELF binary (./build/tools/clint or /bin/sh) */
    const char *elf_path = 0;
    static const char *const kElfCands[3] = { "./build/tools/clint", "/bin/sh", "/usr/bin/env" };
    for (i32 i = 0; i < 3; ++i) {
        i64 sz = 0;
        b32 is_d = 0;
        if (os_fs_stat(kElfCands[i], &sz, 0, &is_d) && !is_d && sz > 64) {
            elf_path = kElfCands[i];
            break;
        }
    }
    if (elf_path) {
        mcts_reset_app(s, 1280, 720);
        i32 tidx = note_app_open_path(s->app, elf_path, 0);
        if (tidx < 0) {
            mcts_printf("STRESS_FAIL bin_elf: failed to open %s\n", elf_path);
            fails++;
        } else {
            NoteTab *tab = &s->app->tabs[tidx];
            Arena pa = arena_create(KB(256));
            NoteBinInfo info = {0};
            note_bin_parse_doc(&tab->doc, &pa, &info);
            if (info.fmt != NBIN_FMT_ELF64 && info.fmt != NBIN_FMT_ELF32) {
                mcts_printf("STRESS_FAIL bin_elf: unexpected fmt=%u\n", (u32)info.fmt);
                fails++;
            }
            arena_destroy(&pa);
            (void)note_tab_set_view(s->app, tab, VIEW_BIN_INFO);
            fails += mcts_exercise_bin_tabs(s, "stress_bin_elf");
            fails += mcts_verify_invariants(s, "stress_bin_elf");
        }
    }

    /* Part B: Synthetic PE32+ binary */
    u8 *pe = (u8 *)os_mem_alloc(1536u);
    if (!pe) return fails + 1;
    isize pe_len = mcts_build_pe32p_fixture(pe, 1536);
    mcts_reset_app(s, 1280, 720);
    NoteTab *ptab = note_app_active_tab(s->app);
    ptab->is_scratch = 0;
    cstr_copy_cstr(ptab->path, PATH_CAP, "/tmp/mcts_synth.exe");
    cstr_copy_cstr(ptab->display_title, NOTE_TITLE_CAP, "mcts_synth.exe");
    doc_set_text_mem(&ptab->doc, str_make(pe, pe_len));
    ptab->doc.is_binary = 1;
    os_mem_free(pe);

    Arena pa = arena_create(KB(64));
    NoteBinInfo pinfo = {0};
    note_bin_parse_doc(&ptab->doc, &pa, &pinfo);
    if (pinfo.fmt != NBIN_FMT_PE32P || pinfo.section_count != 2) {
        mcts_printf("STRESS_FAIL bin_pe32p: fmt=%u secs=%d\n", (u32)pinfo.fmt, pinfo.section_count);
        fails++;
    }
    arena_destroy(&pa);

    (void)note_tab_set_view(s->app, ptab, VIEW_BIN_INFO);
    fails += mcts_exercise_bin_tabs(s, "stress_bin_pe32p");
    fails += mcts_verify_invariants(s, "stress_bin_pe32p");
    *out_ms = (os_now_sec() - t0) * 1000.0;
    return fails;
}

/* ---- 8. PDF + EPUB Round-Trip & SQLite Live Eval Stress ---- */

static i32 mcts_stress_pdf_epub_sqlite(MctsSession *s, f64 *out_doc_ms, f64 *out_sql_ms) {
    i32 fails = 0;
    char md_path[PATH_CAP];
    char pdf_path[PATH_CAP];
    char epub_path[PATH_CAP];
    char db_path[PATH_CAP];
    mcts_tmp_path(md_path, PATH_CAP, "rt_doc.md");
    mcts_tmp_path(pdf_path, PATH_CAP, "rt_doc.pdf");
    mcts_tmp_path(epub_path, PATH_CAP, "rt_book.epub");
    mcts_tmp_path(db_path, PATH_CAP, "live_eval.db");

    /* Part A: PDF export -> re-open round-trip + EPUB open */
    f64 t0 = os_now_sec();
    mcts_reset_app(s, 1280, 720);
    NoteTab *t0_tab = note_app_active_tab(s->app);
    t0_tab->is_scratch = 0;
    cstr_copy_cstr(t0_tab->path, PATH_CAP, md_path);
    cstr_copy_cstr(t0_tab->display_title, NOTE_TITLE_CAP, "rt_doc.md");
    doc_set_text_mem(&t0_tab->doc, STR(
        "# Quarterly Stress Report\n\n"
        "Summary with **bold metrics** and *italic notes*.\n\n"
        "- Alpha latency 12ms\n- Beta throughput 9900\n\n"
        "| Service | Status |\n| --- | --- |\n| Core | OK |\n"));
    t0_tab->lang = SYN_LANG_MARKDOWN;

    if (!note_app_export_doc(s->app, s->app->active_tab, NOTE_EXPORT_PDF, s->now_sec)) {
        mcts_printf("STRESS_FAIL pdf_rt: export failed\n");
        fails++;
    } else {
        i32 pi = note_app_new_scratch_tab(s->app, 1);
        char err[ERR_CAP];
        err[0] = 0;
        if (!note_codec_open_into_tab(s->app, &s->app->tabs[pi], pdf_path, err, ERR_CAP) ||
            s->app->tabs[pi].codec_id != CODEC_ID_PDF) {
            mcts_printf("STRESS_FAIL pdf_rt: reopen failed (%s)\n", err);
            fails++;
        } else {
            i64 lo = 0;
            i64 hi = 0;
            if (!doc_find_next(&s->app->tabs[pi].doc, STR("Quarterly"), 0, 0, 0, &lo, &hi)) {
                mcts_printf("STRESS_FAIL pdf_rt: round-trip text missing\n");
                fails++;
            }
            fails += mcts_step_frame(s, "stress_pdf_rt");
        }
    }

    ZipWriter zw;
    zip_writer_init(&zw);
    (void)zip_writer_add(&zw, STR("mimetype"), STR("application/epub+zip"), 0);
    (void)zip_writer_add(&zw, STR("META-INF/container.xml"), STR(
        "<?xml version=\"1.0\"?><container version=\"1.0\"><rootfiles>"
        "<rootfile full-path=\"OEBPS/pkg.opf\" media-type=\"application/oebps-package+xml\"/>"
        "</rootfiles></container>"), 1);
    (void)zip_writer_add(&zw, STR("OEBPS/pkg.opf"), STR(
        "<?xml version=\"1.0\"?><package><metadata><dc:title>MCTS Book</dc:title></metadata>"
        "<manifest><item id=\"c1\" href=\"c1.xhtml\" media-type=\"application/xhtml+xml\"/></manifest>"
        "<spine><itemref idref=\"c1\"/></spine></package>"), 1);
    (void)zip_writer_add(&zw, STR("OEBPS/c1.xhtml"), STR(
        "<html><body><h1>Epub Chapter</h1><p>Verified <b>roundtrip</b> content.</p></body></html>"), 1);
    u8 *ebuf = 0;
    isize elen = 0;
    if (zip_writer_finish(&zw, &ebuf, &elen) && ebuf && elen > 0) {
        (void)os_fs_write_file_atomic(epub_path, ebuf, elen);
        os_mem_free(ebuf);
        i32 ei = note_app_new_scratch_tab(s->app, 1);
        char err[ERR_CAP];
        err[0] = 0;
        if (!note_codec_open_into_tab(s->app, &s->app->tabs[ei], epub_path, err, ERR_CAP) ||
            s->app->tabs[ei].codec_id != CODEC_ID_EPUB) {
            mcts_printf("STRESS_FAIL epub_rt: open failed (%s)\n", err);
            fails++;
        } else {
            fails += mcts_step_frame(s, "stress_epub_rt");
        }
    } else {
        os_mem_free(ebuf);
        fails++;
    }
    zip_writer_free(&zw);
    *out_doc_ms = (os_now_sec() - t0) * 1000.0;

    /* Part B: SQLite live expression & query eval */
    f64 t1 = os_now_sec();
    u8 *db = (u8 *)os_mem_alloc(2048u);
    if (db) {
        isize dlen = mcts_build_sqlite_db(db, 2048);
        (void)os_fs_write_file_atomic(db_path, db, dlen);
        os_mem_free(db);
        mcts_reset_app(s, 1280, 720);
        i32 si = note_app_open_path(s->app, db_path, 0);
        if (si < 0 || s->app->tabs[si].view_id != VIEW_SQLITE) {
            mcts_printf("STRESS_FAIL sqlite_eval: failed to open DB into VIEW_SQLITE\n");
            fails++;
        } else {
            fails += mcts_step_frame(s, "stress_sql_init");
            (void)mcts_click_widget_exact(s, STR("SQL"), "stress_sql_open");
            mcts_send_text(s, STR("SELECT 2 + 3 * 4, name FROM items WHERE price > 5"));
            fails += mcts_step_frame_dt(s, "stress_sql_type", 0.02);
            fails += mcts_step_frame_dt(s, "stress_sql_live", 0.25);
            mcts_send_key(s, OS_KEY_RETURN, OS_MOD_CTRL);
            fails += mcts_step_frame(s, "stress_sql_exec");
            fails += mcts_verify_invariants(s, "stress_sqlite_eval");
        }
    } else {
        fails++;
    }
    *out_sql_ms = (os_now_sec() - t1) * 1000.0;

    mcts_shutdown_app(s);
    os_fs_remove(pdf_path);
    os_fs_remove(epub_path);
    os_fs_remove(db_path);
    return fails;
}

static i32 mcts_run_stress_suite(MctsSession *s, MctsStressStats *out) {
    mem_zero(out, sizeof(*out));
    out->failures += mcts_stress_sqlite3_c(s, &out->sqlite3_ms);
    out->failures += mcts_stress_csv50k(s, &out->csv50k_ms);
    out->failures += mcts_stress_svg3k(s, &out->svg3k_ms);
    out->failures += mcts_stress_obj10k(s, &out->obj10k_ms);
    out->failures += mcts_stress_dot120(s, &out->dot120_ms);
    out->failures += mcts_stress_log15k(s, &out->log15k_ms);
    out->failures += mcts_stress_binaries(s, &out->bin_ms);
    out->failures += mcts_stress_pdf_epub_sqlite(s, &out->doc_rt_ms, &out->sqlite_eval_ms);

    mcts_printf("MCTS_STRESS_EXTRA: pdf_epub=%.1fms sqlite_eval=%.1fms\n",
                out->doc_rt_ms, out->sqlite_eval_ms);
    mcts_printf("MCTS_STRESS: sqlite3_c=%.1fms csv50k=%.1fms svg3k=%.1fms obj10k=%.1fms "
                "dot120=%.1fms log15k=%.1fms bin=%.1fms status=%s\n",
                out->sqlite3_ms, out->csv50k_ms, out->svg3k_ms, out->obj10k_ms,
                out->dot120_ms, out->log15k_ms, out->bin_ms,
                (out->failures == 0) ? "PASS" : "FAIL");
    return out->failures;
}
