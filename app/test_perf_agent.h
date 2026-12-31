#pragma once

/*
 * app/test_perf_agent.h — Unit Tests for SSE2 Doc Scanning, Chunked Piece/Undo Snapshot,
 * Multi-Line Syntax State, Agent Checkpoints, WITH_TAB, SELECT_LINES/POS & Raw Strings.
 *
 * Included by app/test_core.c. Pure C11, zero libc/POSIX, Win64 -Wstack-usage=4096 safe.
 */

static inline b32 doc_is_break_at(const u8 *buf, i64 len, i64 i, b32 next_is_lf) {
    u8 c = buf[i];
    if (c == '\n') return 1;
    if (c == '\r') {
        b32 lf = (i + 1 < len) ? (buf[i + 1] == '\n') : next_is_lf;
        return !lf;
    }
    return 0;
}

#include "app/note_doc_simd.h"

static i64 test_scalar_count_breaks(const u8 *buf, i64 len, b32 next_is_lf) {
    i64 cnt = 0;
    for (i64 i = 0; i < len; ++i) {
        if (doc_is_break_at(buf, len, i, next_is_lf)) cnt++;
    }
    return cnt;
}

static i64 test_scalar_scan_fwd(const u8 *buf, i64 len, b32 next_is_lf, i64 target) {
    i64 seen = 0;
    for (i64 i = 0; i < len; ++i) {
        if (doc_is_break_at(buf, len, i, next_is_lf)) {
            seen++;
            if (seen == target) return i;
        }
    }
    return IDX_NONE;
}

static i64 test_scalar_scan_bwd(const u8 *buf, i64 len, b32 next_is_lf, i64 start_k, i64 need) {
    i64 rem = need;
    for (i64 i = start_k; i >= 0; --i) {
        if (doc_is_break_at(buf, len, i, next_is_lf)) {
            rem--;
            if (rem == 0) return i;
        }
    }
    return IDX_NONE;
}

static void test_simd_doc_and_chunked_undo(void) {
    /* 1. Exhaustive SSE2 vs scalar oracle across mixed LF/CRLF/CR & 16-byte chunk boundaries */
    u8 *buf = (u8 *)os_mem_alloc(256);
    CHECK(buf != 0);
    if (buf) {
        for (i32 pat = 0; pat < 4; ++pat) {
            for (i64 len = 0; len <= 140; ++len) {
                for (i64 i = 0; i < len; ++i) {
                    if (pat == 0) buf[i] = (i % 7 == 0) ? '\n' : (u8)('a' + (i % 26));
                    else if (pat == 1) buf[i] = (i % 6 == 4) ? '\r' : ((i % 6 == 5) ? '\n' : 'x');
                    else if (pat == 2) buf[i] = (i % 5 == 0) ? '\r' : 'y';
                    else buf[i] = (i == 15 || i == 31 || i == 63) ? '\r'
                                : ((i == 16 || i == 32 || i == 64) ? '\n' : ((i % 9 == 0) ? '\r' : 'z'));
                }
                for (b32 nlf = 0; nlf <= 1; ++nlf) {
                    i64 sc = test_scalar_count_breaks(buf, len, nlf);
                    i64 si = doc_count_breaks_simd(buf, len, nlf);
                    CHECK(si == sc);
                    if (sc > 0) {
                        i64 mid_t = (sc + 1) / 2;
                        i64 seen = 0;
                        i64 rem = 0;
                        CHECK(doc_scan_fwd_lines_simd(buf, len, 0, 1, nlf, &seen) == test_scalar_scan_fwd(buf, len, nlf, 1));
                        CHECK(doc_scan_fwd_lines_simd(buf, len, 0, mid_t, nlf, &seen) == test_scalar_scan_fwd(buf, len, nlf, mid_t));
                        CHECK(doc_scan_fwd_lines_simd(buf, len, 0, sc, nlf, &seen) == test_scalar_scan_fwd(buf, len, nlf, sc));
                        CHECK(doc_scan_bwd_lines_simd(buf, len, len - 1, 1, nlf, &rem) == test_scalar_scan_bwd(buf, len, nlf, len - 1, 1));
                        CHECK(doc_scan_bwd_lines_simd(buf, len, len - 1, mid_t, nlf, &rem) == test_scalar_scan_bwd(buf, len, nlf, len - 1, mid_t));
                    }
                }
            }
        }
        os_mem_free(buf);
    }

    /* 2. Chunked large insert (> NOTE_PIECE_CHUNK_BYTES) + staged large delete undo + snapshot round-trip */
    NoteDoc d;
    doc_init(&d);
    isize big_len = (isize)NOTE_PIECE_CHUNK_BYTES * 2 + 50000;
    u8 *big = (u8 *)os_mem_alloc((usize)big_len);
    CHECK(big != 0);
    if (big) {
        for (isize i = 0; i < big_len; ++i) {
            big[i] = ((i % 40) == 39) ? (u8)'\n' : (u8)('a' + (i % 26));
        }
        CHECK(doc_insert_text(&d, str_make(big, big_len), 1.0, 0));
        CHECK(d.total_bytes == (i64)big_len);
        CHECK(d.piece_count >= 3);
        i64 lines_before = doc_total_lines(&d);
        CHECK(lines_before == (i64)(big_len / 40) + 1);

        /* Delete entire 2+ MiB buffer (exercises staged direct-read into undo->blob) */
        doc_select_all(&d);
        CHECK(doc_delete(&d, 0, 2.0));
        CHECK(d.total_bytes == 0);
        CHECK(d.piece_count == 0);

        /* Pack + write snapshot round-trip */
        NoteUndoSnapshot snap;
        mem_zero(&snap, sizeof(snap));
        CHECK(note_undo_pack_snapshot(&d, &snap));
        CHECK(snap.raw_len > (i64)NOTE_PIECE_CHUNK_BYTES);
        CHECK(note_undo_write_snapshot(&snap, "/mock_perf/big.ndundo"));

        /* Undo restores full bytes into chunked pieces */
        CHECK(note_doc_undo(&d));
        CHECK(d.total_bytes == (i64)big_len);
        CHECK(d.piece_count >= 3);
        CHECK(doc_total_lines(&d) == lines_before);

        u8 chk[64];
        CHECK(doc_read_bytes(&d, 0, chk, 40) == 40);
        CHECK(mem_eq(chk, big, 40));
        CHECK(doc_read_bytes(&d, (i64)big_len - 40, chk, 40) == 40);
        CHECK(mem_eq(chk, big + big_len - 40, 40));

        /* Redo deletes again */
        CHECK(note_doc_redo(&d));
        CHECK(d.total_bytes == 0);

        os_mem_free(big);
    }
    doc_free(&d);
}

static void test_multiline_syn_state_ex(void) {
    SynSpan sp[64];

    /* C block comment continuation */
    NoteSynState c_st = { SYN_ST_BLOCK_CMT, 1 };
    Str c_line = STR("   still inside comment */ int x = 42;");
    i32 n = syn_tokenize_ex(c_line, SYN_LANG_C, c_st, sp, 64);
    CHECK(n >= 3);
    CHECK(sp[0].start == 0 && sp[0].end == 26 && sp[0].kind == SYN_COMMENT);
    b32 found_int = 0;
    b32 found_num = 0;
    for (i32 i = 1; i < n; ++i) {
        if (sp[i].kind == SYN_TYPE || sp[i].kind == SYN_KEYWORD) found_int = 1;
        if (sp[i].kind == SYN_NUMBER) found_num = 1;
    }
    CHECK(found_int);
    CHECK(found_num);

    /* Rust nested block comment depth 2: first close drops to 1, second close exits */
    NoteSynState rs_st = { SYN_ST_BLOCK_CMT, 2 };
    Str rs_line = STR("inner */ outer */ fn foo() {}");
    n = syn_tokenize_ex(rs_line, SYN_LANG_RUST, rs_st, sp, 64);
    CHECK(n >= 2);
    CHECK(sp[0].start == 0 && sp[0].end == 17 && sp[0].kind == SYN_COMMENT);
    CHECK(sp[1].kind == SYN_KEYWORD);

    /* Python triple-quoted string continuation */
    NoteSynState py_st = { SYN_ST_TRIPLE_DQ, 1 };
    Str py_line = STR("continued docstring\"\"\" + 123");
    n = syn_tokenize_ex(py_line, SYN_LANG_PYTHON, py_st, sp, 64);
    CHECK(n >= 2);
    CHECK(sp[0].start == 0 && sp[0].end == 22 && sp[0].kind == SYN_STRING);
}

static void test_agent_ckpts_with_tab_and_ergonomics(void) {
    mock_vfs_reset();
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app != 0);
    if (!app) return;
    note_app_init(app);

    char *rbuf = (char *)os_mem_alloc(65536);
    CHECK(rbuf != 0);
    if (!rbuf) {
        note_app_shutdown(app);
        os_mem_free(app);
        return;
    }

    b32 quit = 0;
    StrBuf out = sb_from_buf(rbuf, 65536);

    /* 1. Multi-tab setup + WITH_TAB background read/edit/overlay/CMD without stealing active_tab */
    Str b1 = STR(
        "SET_TEXT \"zebra\\napple\\nmango\\nbanana\\n\";"
        "NEW;"
        "SET_TEXT \"active tab one\\n\";"
        "WITH_TAB 0 READ 1 2;"
        "WITH_TAB 0 SELECT_LINES 1 4;"
        "WITH_TAB 0 CMD 29;"
        "WITH_TAB 0 OVERLAY_ADD 2 0 5 warn \"bg warn\";"
        "WITH_TAB 0 GET_STATE;"
        "GET_STATE;"
        "GET_TABS;"
        "END"
    );
    CHECK(note_agent_exec_batch(app, b1, &out, &quit, 10.0));
    Str r1 = str_make(out.buf, out.len);
    CHECK(app->active_tab == 1);
    CHECK(str_find_nocase_from(r1, STR("zebra\napple\n"), 0) >= 0);
    CHECK(str_find_nocase_from(r1, STR("OK SELECT_LINES start=1 end=4"), 0) >= 0);
    CHECK(str_find_nocase_from(r1, STR("tab=0\n"), 0) >= 0);
    CHECK(str_find_nocase_from(r1, STR("active_tab=1\n"), 0) >= 0);
    CHECK(str_find_nocase_from(r1, STR("gen="), 0) >= 0);

    /* Verify Tab 0 was actually sorted in background while active_tab stayed 1! */
    out = sb_from_buf(rbuf, 65536);
    CHECK(note_agent_exec_batch(app, STR("READ tab=0; GET_OVERLAYS tab=0; END"), &out, &quit, 11.0));
    Str r_bg = str_make(out.buf, out.len);
    CHECK(app->active_tab == 1);
    CHECK(str_find_nocase_from(r_bg, STR("apple\nbanana\nmango\nzebra\n"), 0) >= 0);
    CHECK(str_find_nocase_from(r_bg, STR("bg warn"), 0) >= 0);

    /* 2. SELECT_POS + GET_DIFF <since_gen> zero-change fast path */
    u64 cur_gen = app->tabs[1].doc.edit_gen;
    char diff_cmd[128];
    cstr_fmt(diff_cmd, (isize)sizeof(diff_cmd),
             "SELECT_POS 1 8 1 11; GET_SELECTION; GET_DIFF %llu; END", (u64)cur_gen);
    out = sb_from_buf(rbuf, 65536);
    CHECK(note_agent_exec_batch(app, str_from_cstr(diff_cmd), &out, &quit, 12.0));
    Str r_sel = str_make(out.buf, out.len);
    CHECK(str_find_nocase_from(r_sel, STR("OK SELECT_POS lo=7 hi=10"), 0) >= 0);
    CHECK(str_find_nocase_from(r_sel, STR("DATA_BEGIN 3\ntab\nDATA_END"), 0) >= 0);
    CHECK(str_find_nocase_from(r_sel, STR("OK DIFF"), 0) >= 0);
    CHECK(str_find_nocase_from(r_sel, STR("changes=0"), 0) >= 0);

    /* 3. Tab-level & App-level CHECKPOINT / RESTORE / CHECKPOINTS / CHECKPOINT_DROP */
    out = sb_from_buf(rbuf, 65536);
    Str b_ck = STR(
        "CHECKPOINT \"tab_v1\";"
        "SET_TEXT \"mutated tab one\\n\";"
        "CHECKPOINT_APP \"app_v1\";"
        "NEW;"
        "SET_TEXT \"extra tab two\\n\";"
        "SET theme light;"
        "CHECKPOINTS;"
        "RESTORE \"tab_v1\";"
        "END"
    );
    CHECK(note_agent_exec_batch(app, b_ck, &out, &quit, 13.0));
    Str r_ck = str_make(out.buf, out.len);
    CHECK(str_find_nocase_from(r_ck, STR("OK CHECKPOINT "), 0) >= 0);
    CHECK(str_find_nocase_from(r_ck, STR("OK CHECKPOINT_APP "), 0) >= 0);
    CHECK(str_find_nocase_from(r_ck, STR("OK CHECKPOINTS count=2"), 0) >= 0);
    CHECK(str_find_nocase_from(r_ck, STR("OK RESTORE "), 0) >= 0);
    CHECK(app->tab_count == 3);
    CHECK(app->theme_id == THEME_LIGHT);

    /* Restore app_v1: should drop tab 2, restore theme_id != THEME_LIGHT, and restore tab 1 = mutated tab one */
    out = sb_from_buf(rbuf, 65536);
    CHECK(note_agent_exec_batch(app, STR("RESTORE_APP \"app_v1\"; READ; CHECKPOINT_DROP all; CHECKPOINTS; END"), &out, &quit, 14.0));
    Str r_ra = str_make(out.buf, out.len);
    CHECK(str_find_nocase_from(r_ra, STR("OK RESTORE_APP "), 0) >= 0);
    CHECK(app->tab_count == 2);
    CHECK(app->active_tab == 1);
    CHECK(app->theme_id != THEME_LIGHT);
    CHECK(str_find_nocase_from(r_ra, STR("mutated tab one\n"), 0) >= 0);
    CHECK(str_find_nocase_from(r_ra, STR("OK CHECKPOINTS count=0"), 0) >= 0);

    /* 4. Raw strings ('...' and r"...") for Windows paths containing \n / \t */
    out = sb_from_buf(rbuf, 65536);
    Str b_raw = STR(
        "SET_TEXT 'C:\\Users\\test\\notedesk.png'; READ;"
        "SET_TEXT r\"D:\\temp\\notes\\tab_file.txt\"; READ;"
        "HELP checkpoint; END"
    );
    CHECK(note_agent_exec_batch(app, b_raw, &out, &quit, 15.0));
    Str r_raw = str_make(out.buf, out.len);
    CHECK(str_find_nocase_from(r_raw, STR("C:\\Users\\test\\notedesk.png"), 0) >= 0);
    CHECK(str_find_nocase_from(r_raw, STR("D:\\temp\\notes\\tab_file.txt"), 0) >= 0);
    CHECK(str_find_nocase_from(r_raw, STR("CHECKPOINT_APP"), 0) >= 0);

    os_mem_free(rbuf);
    note_app_shutdown(app);
    os_mem_free(app);
}

static void test_diff_engine_and_agent(void) {
    mock_vfs_reset();
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app != 0);
    if (!app) return;
    note_app_init(app);

    char *rbuf = (char *)os_mem_alloc(65536);
    CHECK(rbuf != 0);
    if (!rbuf) {
        note_app_shutdown(app);
        os_mem_free(app);
        return;
    }

    /* 1. Similarity-guided hunk pairing, intra-line diff, ignore_ws & folds */
    b32 quit = 0;
    StrBuf out = sb_from_buf(rbuf, 65536);
    Str setup = STR(
        "SET_TEXT \"line1\\nint xs[3] = {1,2,3};\\nreturn sum(xs, 3);\\n"
        "u1\\nu2\\nu3\\nu4\\nu5\\nu6\\nu7\\nu8\\nu9\\nu10\\nend_a\\n\";"
        "NEW;"
        "SET_TEXT \"line1\\nint xs[4] = {1,2,3,4};\\nlog_banner();\\nreturn (int)sum(xs, 4);\\n"
        "u1\\nu2\\nu3\\nu4\\nu5\\nu6\\nu7\\nu8\\nu9\\nu10\\nend_b\\n\";"
        "DIFF_TABS 0 1;"
        "GET_DIFF_VIEW;"
        "DIFF_NEXT;"
        "DIFF_PREV;"
        "DIFF_SET unified=1 changes_only=1;"
        "GET_DIFF_VIEW;"
        "END"
    );
    CHECK(note_agent_exec_batch(app, setup, &out, &quit, 20.0));
    Str r1 = str_make(out.buf, out.len);
    CHECK(str_find_nocase_from(r1, STR("OK DIFF_TABS hunks=2"), 0) >= 0);
    CHECK(str_find_nocase_from(r1, STR("active=1"), 0) >= 0);
    CHECK(str_find_nocase_from(r1, STR("OK DIFF_SET unified=1 ignore_ws=0 changes_only=1 hunks=2"), 0) >= 0);

    NoteDiffView *dv = note_diff_get(app);
    CHECK(dv != 0 && dv->active && dv->hunk_count == 2);
    if (dv && dv->row_count >= 4) {
        /* Hunk 0 must pair xs[3]<->xs[4] (MOD), log_banner (INS), return sum<->return (int)sum (MOD) */
        CHECK(dv->rows[1].kind == DIFF_ROW_MOD);
        CHECK(dv->rows[2].kind == DIFF_ROW_INS);
        CHECK(dv->rows[3].kind == DIFF_ROW_MOD);
    }
    if (dv) {
        /* Verify fold exists in changes_only mode and toggles cleanly */
        b32 saw_fold = 0;
        for (i32 i = 0; i < dv->vis_count; ++i) {
            if (dv->vis[i].kind == DIFF_ROW_FOLD) {
                saw_fold = 1;
                i32 prev_cnt = dv->vis_count;
                note_diff_toggle_fold(dv, dv->vis[i].fold_idx);
                CHECK(dv->vis_count > prev_cnt);
                break;
            }
        }
        CHECK(saw_fold);
    }

    /* 2. Intra-line UTF-8 safe word diff */
    NoteDiffIntraSpan ls[NOTE_DIFF_MAX_INTRA_SPANS];
    NoteDiffIntraSpan rs[NOTE_DIFF_MAX_INTRA_SPANS];
    i32 nl = 0;
    i32 nr = 0;
    note_diff_compute_intraline(STR("return compute_sum(xs, 3);"),
                                STR("return (int)compute_sum(xs, 4);"), 0,
                                ls, NOTE_DIFF_MAX_INTRA_SPANS, &nl,
                                rs, NOTE_DIFF_MAX_INTRA_SPANS, &nr);
    CHECK(nl >= 1 && nr >= 2);

    /* 3. Hunk apply Left -> Right (undoable!) + ignore_ws + DIFF_CLOSE */
    out = sb_from_buf(rbuf, 65536);
    CHECK(note_agent_exec_batch(app, STR("DIFF_APPLY 1 ltr; GET_DIFF_VIEW; DIFF_CLOSE; GET_DIFF_VIEW; END"), &out, &quit, 21.0));
    Str r2 = str_make(out.buf, out.len);
    CHECK(str_find_nocase_from(r2, STR("OK DIFF_APPLY hunk=1 dir=ltr hunks=1"), 0) >= 0);
    CHECK(str_find_nocase_from(r2, STR("OK DIFF_CLOSE"), 0) >= 0);
    CHECK(str_find_nocase_from(r2, STR("active=0"), 0) >= 0);
    CHECK(note_doc_undo(&app->tabs[1].doc));

    /* 4. Ignore whitespace check */
    out = sb_from_buf(rbuf, 65536);
    CHECK(note_agent_exec_batch(app, STR(
        "WITH_TAB 0 SET_TEXT \"  int   x = 1;\\n\";"
        "WITH_TAB 1 SET_TEXT \"int x = 1;\\n\";"
        "DIFF_TABS 0 1;"
        "DIFF_SET ignore_ws=1;"
        "HELP DIFF_TABS;"
        "END"
    ), &out, &quit, 22.0));
    Str r3 = str_make(out.buf, out.len);
    CHECK(str_find_nocase_from(r3, STR("OK DIFF_TABS hunks=1"), 0) >= 0);
    CHECK(str_find_nocase_from(r3, STR("OK DIFF_SET unified=0 ignore_ws=1 changes_only=0 hunks=0"), 0) >= 0);
    CHECK(str_find_nocase_from(r3, STR("Command: DIFF_TABS"), 0) >= 0);

    /* 5. Diff Tab independence: switching away & back, tab_uid resilience across reorder/close */
    CHECK(app->tab_count == 3);
    CHECK(app->active_tab == 2);
    CHECK(app->tabs[2].is_diff == 1);
    app->active_tab = 0;
    CHECK(!note_diff_is_active(app));
    app->active_tab = 2;
    CHECK(note_diff_is_active(app));
    note_app_reorder_tab(app, 0, 1);
    note_diff_sync_live(app);
    CHECK(note_diff_is_active(app));
    note_app_close_tab(app, app->active_tab, 0);
    CHECK(app->popover == POP_NONE);
    CHECK(app->tab_count == 2);

    os_mem_free(rbuf);
    note_app_shutdown(app);
    os_mem_free(app);
}

static void test_dirty_tracking_idle_and_overlay_author(void) {
    /* 1. Accurate dirty tracking: undo to clean, redo to dirty, type+backspace hash clean, branch invalidation */
    NoteDoc d;
    doc_init(&d);
    doc_set_text_mem(&d, STR("hello world\n"));
    CHECK(!d.dirty);

    CHECK(doc_insert_text(&d, STR("!"), 1.0, 0));
    CHECK(d.dirty);
    CHECK(note_doc_undo(&d));
    CHECK(!d.dirty);
    CHECK(note_doc_redo(&d));
    CHECK(d.dirty);
    CHECK(note_doc_undo(&d));
    CHECK(!d.dirty);

    /* Type + Backspace without undo -> clean content hash clears dirty */
    CHECK(doc_insert_text(&d, STR("Z"), 5.0, 0));
    CHECK(d.dirty);
    CHECK(doc_backspace(&d, 0, 0, 6.0));
    CHECK(!d.dirty);

    /* Branching past saved_cursor invalidates undo saved_cursor */
    doc_mark_clean(&d);
    CHECK(doc_insert_text(&d, STR("A"), 10.0, 0));
    doc_mark_clean(&d);
    CHECK(!d.dirty);
    CHECK(note_doc_undo(&d));
    CHECK(d.dirty);
    CHECK(doc_insert_text(&d, STR("B"), 12.0, 0));
    CHECK(d.dirty);
    CHECK(note_doc_undo(&d));
    CHECK(d.dirty);
    doc_free(&d);

    /* 2. GET_IDLE + idle_ms in GET_STATE + Annotation author & OVERLAY_REMOVE */
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app != 0);
    note_app_init(app);
    app->app_start_sec = 100.0;
    app->last_user_input_sec = 102.5;
    app->last_user_edit_sec = 103.0;
    app->prev_focused_state = 1;

    char *rbuf = (char *)os_mem_alloc(65536);
    CHECK(rbuf != 0);
    b32 quit = 0;

    StrBuf out = sb_from_buf(rbuf, 65536);
    CHECK(note_agent_exec_batch(app, STR(
        "SET_TEXT \"alpha\\nbeta\\ngamma\\n\";"
        "GET_IDLE;"
        "GET_STATE;"
        "OVERLAY_ADD 1 0 5 warn \"Watch out\" author=\"Helium\";"
        "OVERLAY_ADD 2 info \"Note\" by=\"Claude\";"
        "OVERLAY_ADD 3 hint \"Plain\";"
        "GET_OVERLAYS;"
        "OVERLAY_REMOVE 2;"
        "GET_OVERLAYS;"
        "OVERLAY_REMOVE author=\"Helium\";"
        "GET_OVERLAYS;"
        "END"
    ), &out, &quit, 104.0));
    Str r = str_make(out.buf, out.len);
    CHECK(str_find_nocase_from(r, STR("idle_ms=1500"), 0) >= 0);
    CHECK(str_find_nocase_from(r, STR("edit_idle_ms=1000"), 0) >= 0);
    CHECK(str_find_nocase_from(r, STR("typing=1"), 0) >= 0);
    CHECK(str_find_nocase_from(r, STR("OK GET_IDLE"), 0) >= 0);
    CHECK(str_find_nocase_from(r, STR("author=\"Helium\""), 0) >= 0);
    CHECK(str_find_nocase_from(r, STR("author=\"Claude\""), 0) >= 0);
    CHECK(str_find_nocase_from(r, STR("OK OVERLAY_REMOVE count=2"), 0) >= 0);
    CHECK(str_find_nocase_from(r, STR("OK OVERLAY_REMOVE removed=1 count=1"), 0) >= 0);
    CHECK(app->overlay_count == 1);
    CHECK(cstr_eq(app->overlays[0].author, "Claude"));

    os_mem_free(rbuf);
    note_app_shutdown(app);
    os_mem_free(app);
}

static void test_secondary_instance_scratch_and_session_preserve(void) {
    mock_vfs_reset();
    Str fa = STR("alpha file\n");
    Str fb = STR("beta file\n");
    mock_vfs_put("/tmp/nd_inst_a.txt", fa.data, fa.len);
    mock_vfs_put("/tmp/nd_inst_b.txt", fb.data, fb.len);

    /* Instance lock presence lifecycle: 1st=primary, 2nd=secondary, release 1st -> 3rd=secondary, release all -> 4th=primary */
    OS_InstanceLock l1 = {0};
    OS_InstanceLock l2 = {0};
    OS_InstanceLock l3 = {0};
    OS_InstanceLock l4 = {0};
    CHECK(os_instance_acquire("/mock/cache/instance.lock", &l1) == 1);
    CHECK(os_instance_acquire("/mock/cache/instance.lock", &l2) == 0);
    os_instance_release(&l1);
    CHECK(os_instance_acquire("/mock/cache/instance.lock", &l3) == 0);
    os_instance_release(&l2);
    os_instance_release(&l3);
    CHECK(os_instance_acquire("/mock/cache/instance.lock", &l4) == 1);
    os_instance_release(&l4);

    /* 1. Primary instance opens 2 real files, changes theme, saves session */
    NoteApp *p1 = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(p1 != 0);
    note_app_init_ex(p1, 0);
    CHECK(p1->is_secondary_instance == 0);
    note_app_set_theme(p1, THEME_LIGHT);
    CHECK(note_app_open_path(p1, "/tmp/nd_inst_a.txt", 0) >= 0);
    CHECK(note_app_open_path(p1, "/tmp/nd_inst_b.txt", 0) >= 0);
    CHECK(p1->tab_count == 2);
    CHECK(note_app_save_config(p1));
    note_app_shutdown(p1);
    os_mem_free(p1);

    /* 2. Secondary instance opens to a fresh scratch tab while inheriting settings */
    NoteApp *s1 = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(s1 != 0);
    note_app_init_ex(s1, 1);
    CHECK(s1->is_secondary_instance == 1);
    CHECK(s1->theme_id == THEME_LIGHT);
    CHECK(s1->tab_count == 1);
    CHECK(s1->tabs[0].is_scratch == 1);
    CHECK(s1->tabs[0].doc.total_bytes == 0);

    /* Writing & auto-saving secondary scratch adds to Recent WITHOUT clobbering primary [session] */
    CHECK(doc_insert_text(&s1->tabs[0].doc, STR("quick note from second instance\n"), 1.0, 0));
    s1->tabs[0].scratch_dirty_since = 1.0;
    note_app_flush_scratches_and_undo(s1, 10.0, 1);
    CHECK(s1->tabs[0].scratch_has_file == 1);
    char sec_scratch_path[PATH_CAP];
    cstr_copy_cstr(sec_scratch_path, PATH_CAP, s1->tabs[0].path);
    CHECK(sec_scratch_path[0] != 0);
    CHECK(note_app_save_config(s1));
    note_app_shutdown(s1);
    os_mem_free(s1);

    /* 3. Subsequent primary instance restores original 2 files AND sees secondary scratch in Recent */
    NoteApp *p2 = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(p2 != 0);
    note_app_init_ex(p2, 0);
    CHECK(p2->is_secondary_instance == 0);
    CHECK(p2->tab_count == 2);
    CHECK(cstr_eq(p2->tabs[0].path, "/tmp/nd_inst_a.txt"));
    CHECK(cstr_eq(p2->tabs[1].path, "/tmp/nd_inst_b.txt"));
    CHECK(p2->recent_count > 0);
    CHECK(cstr_eq(p2->recent[0].path, sec_scratch_path));
    note_app_shutdown(p2);
    os_mem_free(p2);
    /* 4. Update restart primary-handoff & rollback backup lifecycle */
    CHECK(note_upd_pending_wants_primary("/mock/cache") == 0);
    note_upd_arm_backup_ex("/mock/cache", "0.1.5", "0.1.4", 1);
    CHECK(note_upd_pending_wants_primary("/mock/cache") == 1);
    note_upd_mark_healthy("/mock/cache", 1005);
    CHECK(note_upd_pending_wants_primary("/mock/cache") == 0);
    CHECK(!note_upd_file_exists("/mock/cache/notedesk-rollback.bak"));
}

static void run_perf_and_agent_tests(void) {
    test_simd_doc_and_chunked_undo();
    test_multiline_syn_state_ex();
    test_agent_ckpts_with_tab_and_ergonomics();
    test_diff_engine_and_agent();
    test_dirty_tracking_idle_and_overlay_author();
    test_secondary_instance_scratch_and_session_preserve();
}
