#pragma once

/*
 * app/test_extra.h — Extended Core Unit Tests (Binary Safety, Live Config Reload &
 * Failure Resilience, Smart Indent, Line Cache, Regressions, Markdown & Session).
 * Included by app/test_core.c; zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe.
 */

#include "widgets/w_address_bar.h"

static b32 test_cstr_is_clean_title(const char *s) {
    if (!s || !s[0]) return 0;
    const u8 *p = (const u8 *)s;
    const u8 *end = p + cstr_len(s);
    while (p < end) {
        u8 b = *p;
        if (b < 0x20u || b == 0x7Fu) return 0;
        u32 cp = utf8_next(&p, end);
        if (cp < 0x20u || cp == 0x7Fu || cp == UTF8_REPLACEMENT) return 0;
        if ((cp >= 0xD800u && cp <= 0xDFFFu) || cp > UTF8_MAX_CP) return 0;
    }
    return 1;
}

/* ---- 9. Binary / Non-Text File Safety ---- */

static void test_binary_file_safety(void) {
    mock_vfs_reset();
    g_mock_now_sec = 300.0;
    g_mock_unix_time = 1767002000;

    /* ELF magic + NUL + all C0 controls (0x01..0x1F) + DEL (0x7F) + invalid & valid UTF-8 */
    const u8 bin_payload[] = {
        0x7Fu, 'E', 'L', 'F', 0x02u, 0x01u, 0x01u, 0x00u,
        0x00u, 0x01u, 0x02u, 0x03u, 0x04u, 0x05u, 0x06u, 0x07u,
        0x08u, 0x09u, 0x0Au, 0x0Bu, 0x0Cu, 0x0Du, 0x0Eu, 0x0Fu,
        0x10u, 0x11u, 0x12u, 0x13u, 0x14u, 0x15u, 0x16u, 0x17u,
        0x18u, 0x19u, 0x1Au, 0x1Bu, 0x1Cu, 0x1Du, 0x1Eu, 0x1Fu,
        'B', 'i', 'n', ' ', 0x7Fu,
        0x80u, 0xBFu,
        0xC0u, 0xAFu,
        0xE0u, 0x80u, 0xAFu,
        0xEDu, 0xA0u, 0x80u,
        0xF4u, 0x90u, 0x80u, 0x80u,
        0xFEu, 0xFFu,
        0xC2u, 0xE2u, 0x82u, 0xF0u, 0x9Fu, 0x98u,
        0xC3u, 0xA9u,
        0xE4u, 0xB8u, 0xADu,
        'E', 'N', 'D', 0x00u, 0xFFu,
    };
    const isize bin_len = (isize)sizeof(bin_payload);

    /* Path with .c extension plus control & invalid UTF-8 bytes in filename */
    const char *dirty_bin_path = "/mock/bin/bad\x01\x07\x1F\x7F\x80\xC0\xAF\xFE\xFF" "elf.c";
    CHECK(mock_vfs_put(dirty_bin_path, bin_payload, bin_len));

    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app != 0);
    note_app_init(app);

    i32 tidx = note_app_open_path(app, dirty_bin_path, 0);
    CHECK(tidx >= 0);
    NoteTab *tab = note_app_active_tab(app);
    CHECK(tab != 0);
    CHECK(tab->doc.is_binary == 1);
    CHECK(tab->lang == SYN_LANG_PLAIN);
    CHECK(test_cstr_is_clean_title(tab->display_title));
    CHECK(cstr_eq(tab->display_title, "badelf.c"));

    /* Scratch tab containing binary bytes must also stay plain and clean-titled */
    i32 sidx = note_app_new_scratch_tab(app, 1);
    CHECK(sidx >= 0);
    NoteTab *stab = note_app_active_tab(app);
    CHECK(stab != 0);
    doc_set_text_mem(&stab->doc, str_make(bin_payload, bin_len));
    note_app_refresh_tab_meta(app, stab);
    CHECK(stab->doc.is_binary == 1);
    CHECK(stab->lang == SYN_LANG_PLAIN);
    CHECK(test_cstr_is_clean_title(stab->display_title));

    /* Switch back to binary file tab and step across ENTIRE buffer forward & backward */
    const NoteDoc *bdoc = &tab->doc;
    CHECK(bdoc->total_bytes == (i64)bin_len);

    i64 pos = 0;
    i64 steps_fwd = 0;
    while (pos < bdoc->total_bytes) {
        i64 next = doc_step_right(bdoc, pos);
        CHECK(next > pos && next <= bdoc->total_bytes);
        if (next <= pos) break;
        pos = next;
        steps_fwd++;
        if (steps_fwd > bdoc->total_bytes + 4) break;
    }
    CHECK(pos == bdoc->total_bytes);
    CHECK(steps_fwd > 0 && steps_fwd <= bdoc->total_bytes);
    CHECK(doc_step_right(bdoc, bdoc->total_bytes) == bdoc->total_bytes);

    pos = bdoc->total_bytes;
    i64 steps_bwd = 0;
    while (pos > 0) {
        i64 prev = doc_step_left(bdoc, pos);
        CHECK(prev >= 0 && prev < pos);
        if (prev >= pos) break;
        pos = prev;
        steps_bwd++;
        if (steps_bwd > bdoc->total_bytes + 4) break;
    }
    CHECK(pos == 0);
    CHECK(steps_bwd > 0 && steps_bwd <= bdoc->total_bytes);
    CHECK(doc_step_left(bdoc, 0) == 0);

    /* note_measure_span_px, note_wrap_line & note_byte_from_x_px must never pass bad cps */
    Str bin_str = str_make(bin_payload, bin_len);
    g_mock_glyph_calls = 0;
    g_mock_glyph_bad_cp_cnt = 0;
    i32 span_w = note_measure_span_px(bin_str, 0, bin_str.len, 0, OS_FONT_MONO, 15, 4);
    CHECK(span_w > 0);
    CHECK(g_mock_glyph_calls > 0);
    CHECK(g_mock_glyph_bad_cp_cnt == 0);

    NoteWrapSeg *segs = (NoteWrapSeg *)os_mem_alloc(NOTE_WRAP_MAX_SEGS * sizeof(NoteWrapSeg));
    CHECK(segs != 0);
    g_mock_glyph_calls = 0;
    g_mock_glyph_bad_cp_cnt = 0;
    i32 nseg = note_wrap_line(bin_str, OS_FONT_MONO, 15, 4, 80, segs, NOTE_WRAP_MAX_SEGS);
    CHECK(nseg >= 2 && nseg <= NOTE_WRAP_MAX_SEGS);
    CHECK(segs[0].start == 0);
    CHECK(segs[nseg - 1].end == (i32)bin_len);
    for (i32 i = 0; i < nseg; ++i) {
        CHECK(segs[i].end > segs[i].start);
        if (i > 0) CHECK(segs[i].start == segs[i - 1].end);
    }
    CHECK(g_mock_glyph_calls > 0);
    CHECK(g_mock_glyph_bad_cp_cnt == 0);

    isize hit_b = note_byte_from_x_px(bin_str, 0, bin_str.len, 40, OS_FONT_MONO, 15, 4);
    CHECK(hit_b > 0 && hit_b <= bin_str.len);
    CHECK(g_mock_glyph_bad_cp_cnt == 0);
    os_mem_free(segs);

    note_app_shutdown(app);
    os_mem_free(app);

    /* 5 MiB zero-newline binary buffer in VFS */
    const isize big_bin_size = 5 * 1024 * 1024;
    u8 *big_bin = (u8 *)os_mem_alloc((usize)big_bin_size);
    CHECK(big_bin != 0);
    for (isize i = 0; i < big_bin_size; ++i) {
        u8 v = (u8)(i & 0xFFu);
        if (v == '\n' || v == '\r') v = 0x00u;
        big_bin[i] = v;
    }
    big_bin[0] = 0x7Fu;
    big_bin[1] = 'E';
    big_bin[2] = 'L';
    big_bin[3] = 'F';
    const char *needle = "ND_BIN_MARK";
    const isize nlen = cstr_len(needle);
    mem_copy(big_bin + 1024, needle, (usize)nlen);
    mem_copy(big_bin + 1500000, needle, (usize)nlen);
    CHECK(mock_vfs_put("/big_zero_nl.bin", big_bin, big_bin_size));
    os_mem_free(big_bin);

    NoteDoc *bd = (NoteDoc *)os_mem_calloc(1, sizeof(NoteDoc));
    CHECK(bd != 0);
    doc_init(bd);
    char err[ERR_CAP];
    CHECK(doc_open_file(bd, "/big_zero_nl.bin", err, ERR_CAP));
    CHECK(bd->is_binary == 1);
    CHECK(bd->total_bytes == (i64)big_bin_size);
    CHECK(doc_total_lines(bd) == 1);

    u8 *lbuf = (u8 *)os_mem_alloc(NOTE_LINE_READ_CAP);
    CHECK(lbuf != 0);
    i64 rstart = -1;
    i64 rfull = -1;
    i64 got = doc_read_line(bd, 0, lbuf, NOTE_LINE_READ_CAP, &rstart, &rfull);
    CHECK(rstart == 0);
    CHECK(got == NOTE_LINE_READ_CAP);
    CHECK(rfull >= NOTE_LINE_READ_CAP);
    CHECK(lbuf[0] == 0x7Fu && lbuf[1] == 'E' && lbuf[2] == 'L' && lbuf[3] == 'F');
    os_mem_free(lbuf);

    i64 ls = -1;
    i64 le = -1;
    i64 ln = -1;
    doc_line_bounds(bd, 0, &ls, &le, &ln);
    CHECK(ls == 0);
    CHECK(le >= NOTE_LINE_READ_CAP && le <= (i64)big_bin_size);
    CHECK(ln >= le && ln <= (i64)big_bin_size);

    CHECK(doc_col_from_offset(bd, 0) == 0);
    i64 col_mid = doc_col_from_offset(bd, 1024);
    CHECK(col_mid > 0 && col_mid <= 1024);
    i64 col_end = doc_col_from_offset(bd, (i64)big_bin_size - 1);
    CHECK(col_end > 0 && col_end <= NOTE_LINE_READ_CAP);

    CHECK(doc_count_matches(bd, str_from_cstr(needle), 1, 100) == 2);

    doc_free(bd);
    os_mem_free(bd);
    CHECK(g_mock_open_maps == 0);
    mock_vfs_reset();
}

/* ---- 10. Live config.ini Reload & Failure Resilience ---- */

static void test_config_live_reload_and_resilience(void) {
    mock_vfs_reset();
    g_mock_now_sec = 400.0;
    g_mock_unix_time = 1767003000;

    /* Live external edit reload via note_app_poll_config_reload */
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app != 0);
    note_app_init(app);
    note_app_set_theme(app, THEME_DARK);
    note_app_set_margin(app, NOTE_MARGIN_OFF);
    note_app_set_editor_font_size(app, 15);
    app->word_wrap = 1;
    g_mock_unix_time += 5;
    note_app_save_config(app);
    CHECK(app->config_write_failed == 0);

    const char *ext_cfg =
        "[settings]\n"
        "theme = light\n"
        "wide_margin = wide\n"
        "editor_font_size = 23\n"
        "word_wrap = 0\n";
    i64 ext_mtime = g_mock_unix_time + 25;
    CHECK(mock_vfs_put_ex("/mock/config/config.ini", (const u8 *)ext_cfg,
                          cstr_len(ext_cfg), ext_mtime, 0));
    g_mock_now_sec += app->tw.config_reload_sec + 1.0;
    note_app_poll_config_reload(app, g_mock_now_sec);

    CHECK(app->theme_id == THEME_LIGHT);
    CHECK(app->wide_margin == NOTE_MARGIN_WIDE);
    CHECK(app->editor_font_size == 23);
    CHECK(app->word_wrap == 0);
    CHECK(app->config_mtime_sec == ext_mtime);

    /* Delete config.ini out from under running app: live settings must stay intact */
    CHECK(os_fs_remove("/mock/config/config.ini"));
    CHECK(!mock_vfs_exists("/mock/config/config.ini"));
    g_mock_now_sec += app->tw.config_reload_sec + 1.0;
    note_app_poll_config_reload(app, g_mock_now_sec);
    CHECK(app->config_mtime_sec == 0);
    CHECK(app->theme_id == THEME_LIGHT);
    CHECK(app->wide_margin == NOTE_MARGIN_WIDE);
    CHECK(app->editor_font_size == 23);
    CHECK(app->word_wrap == 0);

    /* Simulate read-only / unwritable config.ini via g_mock_fail_writes */
    g_mock_fail_writes = 1;
    note_app_save_config(app);
    CHECK(app->config_write_failed == 1);
    CHECK(!mock_vfs_exists("/mock/config/config.ini"));
    CHECK(app->theme_id == THEME_LIGHT);
    CHECK(app->wide_margin == NOTE_MARGIN_WIDE);
    CHECK(app->editor_font_size == 23);
    CHECK(app->word_wrap == 0);

    /* Restore writeability and verify subsequent save succeeds */
    g_mock_fail_writes = 0;
    g_mock_unix_time += 10;
    note_app_save_config(app);
    CHECK(app->config_write_failed == 0);
    CHECK(mock_vfs_exists("/mock/config/config.ini"));
    note_app_shutdown(app);
    os_mem_free(app);

    /* Reload saved file to verify persisted contents survived the write-failure recovery */
    NoteApp *verify = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(verify != 0);
    note_app_init(verify);
    CHECK(verify->theme_id == THEME_LIGHT);
    CHECK(verify->wide_margin == NOTE_MARGIN_WIDE);
    CHECK(verify->editor_font_size == 23);
    CHECK(verify->word_wrap == 0);
    note_app_shutdown(verify);
    os_mem_free(verify);

    CHECK(g_mock_open_maps == 0);
    mock_vfs_reset();
}

/* ---- 12. Code-File Indent Detection & Smart Auto-Whitespace ---- */

static void test_code_indent_and_themes(void) {
    mock_vfs_reset();
    g_mock_now_sec = 600.0;
    g_mock_unix_time = 1767005000;

    /* 12a. 2-space JavaScript file detection & smart backspace */
    NoteDoc *d = (NoteDoc *)os_mem_calloc(1, sizeof(NoteDoc));
    CHECK(d != 0);
    doc_init(d);
    doc_set_text_mem(d, STR(
        "function demo() {\n"
        "  if (true) {\n"
        "    return 1;\n"
        "  }\n"
        "}\n"
        "      x"
    ));
    b32 use_sp = 0;
    i32 tw = 0;
    CHECK(doc_detect_indent(d, &use_sp, &tw));
    CHECK(use_sp == 1 && tw == 2);

    /* Smart backspace from 6 leading spaces deletes 2 -> 4 -> 2 -> 0 */
    i64 line5_s = doc_offset_from_line(d, 5);
    doc_move_cursor(d, line5_s + 6, 0);
    CHECK(doc_backspace_smart(d, 0, 0, 1, tw, g_mock_now_sec));
    CHECK(d->cursor == line5_s + 4);
    CHECK(doc_backspace_smart(d, 0, 0, 1, tw, g_mock_now_sec));
    CHECK(d->cursor == line5_s + 2);
    CHECK(doc_backspace_smart(d, 0, 0, 1, tw, g_mock_now_sec));
    CHECK(d->cursor == line5_s);

    /* Smart backspace from odd 5 spaces snaps to tab stop 4 (deletes 1), then 2 */
    doc_set_text_mem(d, STR("     y"));
    doc_move_cursor(d, 5, 0);
    CHECK(doc_backspace_smart(d, 0, 0, 1, 2, g_mock_now_sec));
    CHECK(d->cursor == 4);
    CHECK(doc_backspace_smart(d, 0, 0, 1, 2, g_mock_now_sec));
    CHECK(d->cursor == 2);

    /* 12b. 4-space C file: detection, smart Enter after '{', pair split '{|}', '}' dedent */
    doc_set_text_mem(d, STR(
        "int main(void) {\n"
        "    if (1) {\n"
        "        return 0;\n"
        "    }\n"
        "}\n"
    ));
    CHECK(doc_detect_indent(d, &use_sp, &tw));
    CHECK(use_sp == 1 && tw == 4);

    /* Pair split inside "{|}" */
    doc_set_text_mem(d, STR("    if (ok) {}"));
    doc_move_cursor(d, 13, 0);
    CHECK(doc_insert_newline_code(d, 1, 1, 0, 4, 1, g_mock_now_sec));
    {
        u8 out[128];
        i64 got = doc_read_bytes(d, 0, out, (i64)sizeof(out));
        CHECK(str_eq(str_make(out, (isize)got), STR("    if (ok) {\n        \n    }")));
        CHECK(d->cursor == 22);
    }

    /* Typing '}' on whitespace-only indented line outdents 4 spaces */
    doc_set_text_mem(d, STR("        "));
    doc_move_cursor(d, 8, 0);
    CHECK(doc_insert_text_code(d, STR("}"), 1, 4, g_mock_now_sec));
    {
        u8 out[32];
        i64 got = doc_read_bytes(d, 0, out, (i64)sizeof(out));
        CHECK(str_eq(str_make(out, (isize)got), STR("    }")));
        CHECK(d->cursor == 5);
    }

    /* 12c. Python colon auto-indent */
    doc_set_text_mem(d, STR("def greet():"));
    doc_move_cursor(d, 12, 0);
    CHECK(doc_insert_newline_code(d, 1, 1, 1, 4, 1, g_mock_now_sec));
    {
        u8 out[64];
        i64 got = doc_read_bytes(d, 0, out, (i64)sizeof(out));
        CHECK(str_eq(str_make(out, (isize)got), STR("def greet():\n    ")));
    }

    /* 12d. Tab-indented file detection */
    doc_set_text_mem(d, STR("func a() {\n\tif x {\n\t\treturn\n\t}\n}\n"));
    CHECK(doc_detect_indent(d, &use_sp, &tw));
    CHECK(use_sp == 0);

    /* 12e. Plain text mode (smart_indent=0) deletes 1 space at a time */
    doc_set_text_mem(d, STR("    hello"));
    doc_move_cursor(d, 4, 0);
    CHECK(doc_backspace_smart(d, 0, 0, 0, 4, g_mock_now_sec));
    CHECK(d->cursor == 3);

    doc_free(d);
    os_mem_free(d);

    CHECK(g_mock_open_maps == 0);
    mock_vfs_reset();
}

/* ---- 13. Intra-Piece Line/Offset Cache (Forward, Backward, Mixed EOL & Multi-Piece) ---- */

static void test_line_cache_fwd_bwd(void) {
    NoteDoc *d = (NoteDoc *)os_mem_calloc(1, sizeof(NoteDoc));
    CHECK(d != 0);
    doc_init(d);

    /* Mixed LF, CRLF, CR, and empty lines */
    const char *src = "l0\nl1\r\n\nl3\rl4\r\nl5\n\rl7";
    doc_set_text_mem(d, str_from_cstr(src));
    i64 total = doc_total_lines(d);
    CHECK(total == 8);

    i64 ref[8];
    for (i64 i = 0; i < total; ++i) {
        d->cache_exact = piece_h_nil();
        d->cache_exact_line = IDX_NONE;
        ref[i] = doc_offset_from_line(d, i);
    }
    for (i64 i = 0; i < total; ++i) CHECK(doc_offset_from_line(d, i) == ref[i]);
    for (i64 i = total - 1; i >= 0; --i) CHECK(doc_offset_from_line(d, i) == ref[i]);
    for (i64 i = 0; i < total; i += 2) CHECK(doc_offset_from_line(d, i) == ref[i]);
    for (i64 i = total - 1; i >= 0; i -= 2) CHECK(doc_offset_from_line(d, i) == ref[i]);
    for (i64 i = 0; i < total; ++i) CHECK(doc_line_from_offset(d, ref[i]) == i);

    CHECK(doc_raw_insert(d, ref[3], (const u8 *)"insA\ninsB\n", 10));
    i64 total2 = doc_total_lines(d);
    CHECK(total2 == 10);
    i64 ref2[10];
    for (i64 i = 0; i < total2; ++i) {
        d->cache_exact = piece_h_nil();
        d->cache_exact_line = IDX_NONE;
        ref2[i] = doc_offset_from_line(d, i);
    }
    for (i64 i = 0; i < total2; ++i) CHECK(doc_offset_from_line(d, i) == ref2[i]);
    for (i64 i = total2 - 1; i >= 0; --i) CHECK(doc_offset_from_line(d, i) == ref2[i]);
    for (i64 i = 0; i < total2; ++i) CHECK(doc_line_from_offset(d, ref2[i]) == i);

    doc_free(d);
    os_mem_free(d);
}

/* ---- 14. Adversarial Audit Regression Tests ---- */

static void test_adversarial_regressions(void) {
    mock_vfs_reset();
    g_mock_now_sec = 700.0;
    g_mock_unix_time = 1767007000;

    /* 14a. Binary save preserves raw CR/LF bytes; failed Save-As keeps orig_map intact */
    {
        static const u8 kBinRaw[] = { 0x00, 0x0A, 0x0D, 0x0A, 0x0D, 0x41, 0x42, 0x00 };
        CHECK(mock_vfs_put("/adv/raw.bin", kBinRaw, (isize)sizeof(kBinRaw)));
        NoteDoc *d = (NoteDoc *)os_mem_calloc(1, sizeof(NoteDoc));
        CHECK(d != 0);
        doc_init(d);
        char err[ERR_CAP];
        CHECK(doc_open_file(d, "/adv/raw.bin", err, ERR_CAP));
        CHECK(d->is_binary == 1);
        d->eol = NOTE_EOL_CRLF;
        CHECK(doc_save_file(d, "/adv/raw_out.bin", err, ERR_CAP));
        u8 *saved = 0;
        isize slen = 0;
        CHECK(os_fs_read_file("/adv/raw_out.bin", 64, &saved, &slen));
        CHECK(slen == (isize)sizeof(kBinRaw));
        CHECK(mem_eq(saved, kBinRaw, (usize)sizeof(kBinRaw)));
        os_mem_free(saved);

        /* Failed Save-As to a different path must keep orig_map mapped & readable */
        g_mock_fail_writes = 1;
        CHECK(!doc_save_file(d, "/adv/should_fail.bin", err, ERR_CAP));
        g_mock_fail_writes = 0;
        CHECK(d->orig_map.mapped == 1 && d->orig_map.data != 0);
        u8 verify_buf[16];
        CHECK(doc_read_bytes(d, 0, verify_buf, (i64)sizeof(kBinRaw)) == (i64)sizeof(kBinRaw));
        CHECK(mem_eq(verify_buf, kBinRaw, (usize)sizeof(kBinRaw)));
        doc_free(d);
        os_mem_free(d);
    }

    /* 14b. O(N) streaming doc_replace_all & batch indent/comment/trim + single-step undo */
    {
        NoteDoc *d = (NoteDoc *)os_mem_calloc(1, sizeof(NoteDoc));
        CHECK(d != 0);
        doc_init(d);
        u8 *buf = (u8 *)os_mem_alloc(5000);
        CHECK(buf != 0);
        for (isize i = 0; i < 5000; ++i) buf[i] = 'a';
        doc_set_text_mem(d, str_make(buf, 5000));
        os_mem_free(buf);

        i64 rep_cnt = doc_replace_all(d, STR("a"), STR("aa"), 1, g_mock_now_sec);
        CHECK(rep_cnt == 5000);
        CHECK(d->total_bytes == 10000);
        CHECK(note_doc_undo(d));
        CHECK(d->total_bytes == 5000);
        CHECK(note_doc_redo(d));
        CHECK(d->total_bytes == 10000);

        doc_set_text_mem(d, STR("one  \ntwo\t\nthree   \n"));
        doc_select_all(d);
        CHECK(doc_trim_trailing_whitespace(d, g_mock_now_sec));
        u8 out[64];
        i64 got = doc_read_bytes(d, 0, out, (i64)sizeof(out));
        CHECK(str_eq(str_make(out, (isize)got), STR("one\ntwo\nthree\n")));
        CHECK(note_doc_undo(d));
        got = doc_read_bytes(d, 0, out, (i64)sizeof(out));
        CHECK(str_eq(str_make(out, (isize)got), STR("one  \ntwo\t\nthree   \n")));
        doc_free(d);
        os_mem_free(d);
    }

    /* 14c. Updater manifest [unknown_section] isolation & SHA-256 hex validator */
    {
        Str mtxt = STR(
            "version = 0.2.0\n"
            "linux_url = https://example.com/app\n"
            "[changelog]\n"
            "- Fixed bugs\n"
            "[evil]\n"
            "version = 9.9.9\n"
            "linux_url = http://evil.example/pwn\n"
        );
        UpdateManifest *m = (UpdateManifest *)os_mem_calloc(1, sizeof(UpdateManifest));
        CHECK(m != 0);
        CHECK(upd_manifest_parse(mtxt, m));
        CHECK(cstr_eq(m->version, "0.2.0"));
        CHECK(cstr_eq(m->linux_url, "https://example.com/app"));
        os_mem_free(m);
        CHECK(!upd_sha256_is_valid_hex(""));
        CHECK(!upd_sha256_is_valid_hex("deadbeef"));
        CHECK(!upd_sha256_is_valid_hex(
            "zzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzz"));
        CHECK(upd_sha256_is_valid_hex(
            "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef"));
    }

    /* 14d. Config recent-path escaping (|, %, leading/trailing spaces) + multi-instance scratch_id */
    {
        NoteApp *a = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
        NoteApp *b = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
        CHECK(a != 0 && b != 0);
        note_app_init(a);
        note_app_init(b);
        CHECK(a->tabs[0].scratch_id != b->tabs[0].scratch_id);

        const char *tricky = "/tmp/dir|pipe/%20/ leading & trailing ";
        note_app_record_recent(a, tricky, "a|b %name ", 0);
        CHECK(note_app_save_config(a));

        NoteApp *c = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
        CHECK(c != 0);
        note_app_init(c);
        CHECK(c->recent_count >= 1);
        CHECK(cstr_eq(c->recent[0].path, tricky));
        CHECK(cstr_eq(c->recent[0].label, "a|b %name "));

        note_app_shutdown(a);
        note_app_shutdown(b);
        note_app_shutdown(c);
        os_mem_free(a);
        os_mem_free(b);
        os_mem_free(c);
    }

    /* 14e. UTF-8 surrogate rejection, str_parse_i64 overflow, & Rust #![...] syntax */
    {
        const u8 surr[] = { 0xED, 0xA0, 0x80 };
        const u8 *p = surr;
        CHECK(utf8_next(&p, surr + 3) == UTF8_REPLACEMENT);
        u8 enc[4];
        isize elen = utf8_encode(0xD800u, enc);
        CHECK(elen == 3 && enc[0] == 0xEF && enc[1] == 0xBF && enc[2] == 0xBD);

        i64 parsed = 0;
        CHECK(!str_parse_i64(STR("99999999999999999999999"), &parsed));
        CHECK(!str_parse_i64(STR("-99999999999999999999999"), &parsed));
        CHECK(str_parse_i64(STR("-9223372036854775808"), &parsed));
        CHECK(parsed == I64_MIN);

        SynSpan *spans = (SynSpan *)os_mem_alloc(32 * sizeof(SynSpan));
        CHECK(spans != 0);
        Str rs = STR("#![allow(unused)] let x = 1;");
        i32 sc = syn_tokenize(rs, SYN_LANG_RUST, spans, 32);
        CHECK(sc >= 2);
        CHECK(spans[0].kind == SYN_PREPROC && spans[0].end == 17);
        CHECK(spans[1].kind == SYN_KEYWORD);
        os_mem_free(spans);
    }

    CHECK(g_mock_open_maps == 0);
    mock_vfs_reset();
}

/* ---- 15. Markdown Syntax, Code Blocks & Unified Command Registry ---- */

static void test_markdown_and_unified_commands(void) {
    mock_vfs_reset();

    /* 15a. Markdown extension, label, comment prefix & fence-tag parsing */
    CHECK(syn_detect_lang_by_path(STR("README.md"), STR_EMPTY) == SYN_LANG_MARKDOWN);
    CHECK(syn_detect_lang_by_path(STR("guide.markdown"), STR_EMPTY) == SYN_LANG_MARKDOWN);
    CHECK(syn_detect_lang_by_path(STR("notes.mkd"), STR_EMPTY) == SYN_LANG_MARKDOWN);
    CHECK(str_eq(syn_lang_label(SYN_LANG_MARKDOWN), STR("Markdown")));
    CHECK(str_eq(syn_line_comment_prefix(SYN_LANG_MARKDOWN), STR("> ")));

    CHECK(syn_lang_from_tag(STR("c")) == SYN_LANG_C);
    CHECK(syn_lang_from_tag(STR("C++")) == SYN_LANG_CPP);
    CHECK(syn_lang_from_tag(STR("py")) == SYN_LANG_PYTHON);
    CHECK(syn_lang_from_tag(STR("python")) == SYN_LANG_PYTHON);
    CHECK(syn_lang_from_tag(STR("rs")) == SYN_LANG_RUST);
    CHECK(syn_lang_from_tag(STR("js")) == SYN_LANG_JS);
    CHECK(syn_lang_from_tag(STR("ts")) == SYN_LANG_JS);
    CHECK(syn_lang_from_tag(STR("bash")) == SYN_LANG_SHELL);
    CHECK(syn_lang_from_tag(STR("md")) == SYN_LANG_MARKDOWN);
    CHECK(syn_lang_from_tag(STR("totally_unknown_lang")) == SYN_LANG_PLAIN);

    /* 15b. Rich Markdown + tagged & untagged fenced code blocks span invariants */
    Str md = STR(
        "# Heading One\n"
        "## Heading Two\n"
        "Text with **bold**, *italic*, ~~strike~~, `code()`, and [Link](https://example.com).\n"
        "> Quoted prose\n"
        "---\n"
        "- [ ] Unchecked task\n"
        "- [x] Checked task\n"
        "```c\n"
        "int answer = 42;\n"
        "return answer;\n"
        "```\n"
        "```\n"
        "import os\n"
        "def hi():\n"
        "    return True\n"
        "```\n"
        "~~~rust\n"
        "let mut count: usize = 7;\n"
        "~~~\n"
    );
    SynSpan *spans = (SynSpan *)os_mem_alloc(512 * sizeof(SynSpan));
    CHECK(spans != 0);
    i32 sc = syn_tokenize(md, SYN_LANG_MARKDOWN, spans, 512);
    CHECK(sc >= 20);
    i32 prev_end = 0;
    b32 saw_c_num = 0;
    b32 saw_py_kw = 0;
    b32 saw_rs_kw = 0;
    for (i32 i = 0; i < sc; ++i) {
        CHECK(spans[i].start >= prev_end);
        CHECK(spans[i].start < spans[i].end);
        CHECK(spans[i].end <= (i32)md.len);
        CHECK(spans[i].kind < SYN_KIND_COUNT);
        Str tok = str_slice(md, spans[i].start, spans[i].end);
        if (spans[i].kind == SYN_NUMBER && str_eq(tok, STR("42"))) saw_c_num = 1;
        if (spans[i].kind == SYN_KEYWORD && str_eq(tok, STR("def"))) saw_py_kw = 1;
        if (spans[i].kind == SYN_KEYWORD && str_eq(tok, STR("mut"))) saw_rs_kw = 1;
        prev_end = spans[i].end;
    }
    CHECK(saw_c_num);
    CHECK(saw_py_kw);
    CHECK(saw_rs_kw);

    /* Mid-fence slice tokenization (virtual viewport scrolled inside a C fence) */
    Str mid = STR("static int foo(void) { return 99; }\n```\n# After\n");
    i32 mid_sc = syn_tokenize_markdown(mid, 1, SYN_LANG_C, '`', 3, spans, 512);
    CHECK(mid_sc >= 4);
    b32 saw_mid_kw = 0;
    b32 saw_after_hdr = 0;
    prev_end = 0;
    for (i32 i = 0; i < mid_sc; ++i) {
        CHECK(spans[i].start >= prev_end && spans[i].start < spans[i].end && spans[i].end <= (i32)mid.len);
        Str tok = str_slice(mid, spans[i].start, spans[i].end);
        if (spans[i].kind == SYN_KEYWORD && str_eq(tok, STR("return"))) saw_mid_kw = 1;
        if (spans[i].kind == SYN_FUNC && str_eq(tok, STR("After"))) saw_after_hdr = 1;
        prev_end = spans[i].end;
    }
    CHECK(saw_mid_kw);
    CHECK(saw_after_hdr);
    os_mem_free(spans);

    /* 15c. Unified Command Registry integrity, key matching & execution */
    isize cmd_cnt = 0;
    const NoteCmdDef *cmds = note_commands_table(&cmd_cnt);
    CHECK(cmds != 0 && cmd_cnt >= 40);
    u8 *seen = (u8 *)os_mem_calloc((usize)CMD_COUNT, 1);
    CHECK(seen != 0);
    for (isize i = 0; i < cmd_cnt; ++i) {
        CHECK(cmds[i].id > CMD_NONE && cmds[i].id < CMD_COUNT);
        CHECK(!seen[cmds[i].id]);
        seen[cmds[i].id] = 1;
        CHECK(cmds[i].category && cmds[i].category[0] != 0);
        CHECK(cmds[i].label && cmds[i].label[0] != 0);
        CHECK(cmds[i].shortcut != 0);
    }
    os_mem_free(seen);

    CHECK(note_cmd_nth_flag(CMD_F_PALETTE, 0) != 0);
    CHECK(note_cmd_nth_flag(CMD_F_PALETTE, 9999) == 0);

    CHECK(note_cmd_match_key(OS_KEY_P, OS_MOD_CTRL, FOCUS_EDITOR) == CMD_OPEN_PALETTE);
    CHECK(note_cmd_match_key(OS_KEY_M, OS_MOD_CTRL | OS_MOD_SHIFT, FOCUS_EDITOR) == CMD_TOGGLE_MD_WYSIWYG);
    CHECK(note_cmd_match_key(OS_KEY_F1, 0, FOCUS_EDITOR) == CMD_OPEN_HELP);
    CHECK(note_cmd_match_key(OS_KEY_F11, 0, FOCUS_EDITOR) == CMD_TOGGLE_DISTRACTION_FREE);
    CHECK(note_cmd_match_key(OS_KEY_RETURN, OS_MOD_ALT, FOCUS_EDITOR) == CMD_TOGGLE_DISTRACTION_FREE);
    CHECK(note_cmd_match_key(OS_KEY_T, OS_MOD_CTRL, FOCUS_EDITOR) == CMD_NEW_SCRATCH);
    CHECK(note_cmd_match_key(OS_KEY_Z, OS_MOD_CTRL | OS_MOD_SHIFT, FOCUS_EDITOR) == CMD_REDO);
    CHECK(note_cmd_match_key(OS_KEY_F3, OS_MOD_SHIFT, FOCUS_EDITOR) == CMD_FIND_PREV);
    CHECK(note_cmd_match_key(OS_KEY_Z, OS_MOD_CTRL, FOCUS_FIND) == CMD_NONE);

    /* Execute commands through single-source-of-truth dispatcher */
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app != 0);
    note_app_init(app);
    CHECK(mock_vfs_put("/docs/spec.md", (const u8 *)"# Spec\n- [ ] item\n", 18));
    CHECK(note_app_open_path(app, "/docs/spec.md", 0) >= 0);
    NoteTab *t = note_app_active_tab(app);
    CHECK(t != 0 && t->lang == SYN_LANG_MARKDOWN && t->md_wysiwyg == 1);

    CHECK(note_cmd_exec(app, CMD_TOGGLE_MD_WYSIWYG, 10.0));
    CHECK(t->md_wysiwyg == 0);
    CHECK(note_cmd_exec(app, CMD_TOGGLE_MD_WYSIWYG, 11.0));
    CHECK(t->md_wysiwyg == 1);

    b32 old_wrap = note_tab_effective_word_wrap(app, t);
    CHECK(note_cmd_exec(app, CMD_TOGGLE_WORD_WRAP, 12.0));
    CHECK(note_tab_effective_word_wrap(app, t) == !old_wrap);
    CHECK(note_cmd_exec(app, CMD_THEME_LIGHT, 13.0));
    CHECK(app->theme_id == THEME_LIGHT);
    CHECK(note_cmd_exec(app, CMD_MARGIN_WIDE, 14.0));
    CHECK(app->wide_margin == NOTE_MARGIN_WIDE);
    CHECK(note_cmd_exec(app, CMD_OPEN_PALETTE, 15.0));
    CHECK(app->popover == POP_PALETTE && app->focus == FOCUS_PALETTE);

    note_app_shutdown(app);
    os_mem_free(app);
    CHECK(g_mock_open_maps == 0);
    mock_vfs_reset();
}

/* ---- 16. Session Tab Persistence, Click-to-Open Replace & Date/Line Metadata ---- */

static void test_session_open_and_metadata(void) {
    mock_vfs_reset();
    g_mock_unix_time = 1767110400; /* 2025-12-30 16:00:00 UTC */

    /* 16a. Pure C11 civil date calculation */
    char buf[64];
    note_format_date_full(1767110400, 0, buf, (isize)sizeof(buf));
    CHECK(cstr_eq(buf, "2025-12-30 16:00"));
    note_format_date_short(1767110400 - 86400 * 5, 1767110400, 0, buf, (isize)sizeof(buf));
    CHECK(cstr_eq(buf, "Dec 25"));

    /* 16b. Session tab restore + restore_session=0 toggle */
    CHECK(mock_vfs_put("/work/a.c", (const u8 *)"int a = 1;\nint b = 2;\nint c = 3;\n", 33));
    CHECK(mock_vfs_put("/work/doc.md", (const u8 *)"# Title\nBody line\n", 18));
    CHECK(mock_vfs_put("/work/extra.txt", (const u8 *)"hello extra\n", 12));

    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app != 0);
    note_app_init(app);
    CHECK(app->restore_session == 1);

    /* Edit scratch tab & flush so it is persisted, then open 2 real files */
    NoteTab *sc = note_app_active_tab(app);
    CHECK(sc != 0 && sc->is_scratch == 1);
    CHECK(doc_insert_text(&sc->doc, STR("my quick scratch note\nline 2\n"), 10.0, 0));
    note_app_flush_scratches_and_undo(app, 20.0, 1);
    CHECK(sc->scratch_has_file == 1);
    char scratch_path[PATH_CAP];
    cstr_copy_cstr(scratch_path, PATH_CAP, sc->path);

    CHECK(note_app_open_path_ex(app, "/work/a.c", 0, 0) == 1);
    CHECK(note_app_open_path_ex(app, "/work/doc.md", 0, 0) == 2);
    app->tabs[1].doc.cursor = 11;
    app->tabs[1].top_line = 1;
    app->tabs[2].md_wysiwyg = 1;
    app->active_tab = 2;
    i32 saved_recent_n = app->recent_count;
    CHECK(note_app_save_config(app));
    note_app_shutdown(app);
    os_mem_free(app);

    /* Restart: all 3 tabs + active_tab + cursor + top_line + md_wysiwyg restored! */
    NoteApp *app2 = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app2 != 0);
    note_app_init(app2);
    CHECK(app2->restore_session == 1);
    CHECK(app2->tab_count == 3);
    CHECK(app2->active_tab == 2);
    CHECK(app2->tabs[0].is_scratch == 1 && cstr_eq(app2->tabs[0].path, scratch_path));
    CHECK(cstr_eq(app2->tabs[1].path, "/work/a.c") && app2->tabs[1].doc.cursor == 11 && app2->tabs[1].top_line == 1);
    CHECK(cstr_eq(app2->tabs[2].path, "/work/doc.md") && app2->tabs[2].md_wysiwyg == 1);
    CHECK(app2->recent_count == saved_recent_n);

    /* 16c. Left-click replace vs Middle-click new tab + dirty-file confirmation */
    CHECK(note_app_open_path_ex(app2, "/work/extra.txt", 0, 1) == 2);
    CHECK(app2->tab_count == 3);
    CHECK(cstr_eq(app2->tabs[2].path, "/work/extra.txt"));

    /* Dirty real tab resists silent replace -> opens POP_CONFIRM_CLOSE with confirm_replace_path */
    CHECK(doc_insert_text(&app2->tabs[2].doc, STR("unsaved edit"), 30.0, 0));
    CHECK(note_app_open_path_ex(app2, "/work/doc.md", 0, 1) == IDX_NONE);
    CHECK(app2->popover == POP_CONFIRM_CLOSE && cstr_eq(app2->confirm_replace_path, "/work/doc.md"));
    app2->confirm_replace_path[0] = 0;
    app2->popover = POP_NONE;
    app2->tabs[2].doc.dirty = 0;

    /* Middle-click (replace_current=0) opens in new tab */
    CHECK(note_app_open_path_ex(app2, "/work/doc.md", 0, 0) == 3);
    CHECK(app2->tab_count == 4);

    /* Cached recent metadata reports exact line count & preview */
    note_recent_ensure_meta(app2, 0);
    CHECK(app2->recent_meta != 0 && app2->recent_meta[0].loaded == 1);
    CHECK(app2->recent_meta[0].line_count >= 2 && app2->recent_meta[0].preview[0] != 0);

    /* Disable restore_session via unified command & verify clean scratch launch */
    CHECK(note_cmd_exec(app2, CMD_TOGGLE_RESTORE_SESSION, 40.0));
    CHECK(app2->restore_session == 0);
    CHECK(note_app_save_config(app2));
    note_app_shutdown(app2);
    os_mem_free(app2);

    NoteApp *app3 = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app3 != 0);
    note_app_init(app3);
    CHECK(app3->restore_session == 0);
    CHECK(app3->tab_count == 1 && app3->tabs[0].is_scratch == 1 && app3->tabs[0].doc.total_bytes == 0);
    CHECK(app3->recent_count >= 2);
    note_app_shutdown(app3);
    os_mem_free(app3);

    CHECK(g_mock_open_maps == 0);
    mock_vfs_reset();

    /* 16d. Plan 9 pipe prefill, <tab_addr>|cmd submit/suggestions, & Markdown toolbar auto-fold */
    {
        enum {
            TE_WIN_W_1160 = 1160,
            TE_WIN_W_1240 = 1240,
            TE_WIN_H      = 720,
            TE_NARROW_W   = 320,
            TE_PIPE_CAP   = 256,
        };
        static const f64 TE_T0 = 10.0;
        static const f64 TE_T1 = 10.1;
        static const f64 TE_T2 = 10.2;
        static const f64 TE_T3 = 10.3;
        static const f64 TE_T4 = 10.4;
        static const f64 TE_T5 = 10.5;
        static const f64 TE_T6 = 10.6;
        static const f64 TE_T7 = 10.7;
        static const f64 TE_T8 = 10.8;
        static const f64 TE_T9 = 10.9;
        static const f64 TE_T10 = 11.0;

        NoteApp *pa = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
        u32 *fb = (u32 *)os_mem_calloc((usize)(TE_WIN_W_1240 * TE_WIN_H), sizeof(u32));
        OS_Input *inp = (OS_Input *)os_mem_calloc(1, sizeof(OS_Input));
        CHECK(pa != 0 && fb != 0 && inp != 0);
        if (pa && fb && inp) {
            note_app_init_opts(pa, 0, 1);
            CHECK(mock_vfs_put("/work/pipe_demo.md", (const u8 *)"alpha\nbeta\n", 11));
            CHECK(note_app_open_path_ex(pa, "/work/pipe_demo.md", 0, 1) == 0);
            NoteTab *ptab = note_app_active_tab(pa);
            CHECK(ptab != 0 && ptab->lang == SYN_LANG_MARKDOWN);

            /* Guard cleanly when addr_bar_rect.w <= 0 */
            pa->focus = FOCUS_EDITOR;
            pa->addr_bar_rect = rect_make(0, 0, 0, 0);
            CHECK(note_cmd_exec(pa, CMD_PIPE_COMMAND, TE_T0));
            CHECK(pa->focus == FOCUS_EDITOR);
            CHECK(str_find_nocase_from(str_from_cstr(pa->status_msg), STR("Address bar"), 0) >= 0);

            /* Expanded toolbar (classic_menus = 0) in Markdown raw & WYSIWYG keeps addr_bar_rect.w > 0 */
            pa->classic_menus = 0;
            inp->focused = 1;
            inp->visible = 1;
            inp->mouse_in_window = 1;

            SwCanvas cv = {0};
            canvas_init(&cv, fb, TE_WIN_W_1160, TE_WIN_H);
            inp->win_w = TE_WIN_W_1160;
            inp->win_h = TE_WIN_H;
            (void)note_app_update_and_render(pa, inp, &cv, TE_T1);
            CHECK(pa->addr_bar_rect.w > 0 && pa->addr_bar_rect.h > 0);

            ptab->md_wysiwyg = 1;
            note_tab_sync_view_id(ptab);
            (void)note_app_update_and_render(pa, inp, &cv, TE_T2);
            CHECK(pa->addr_bar_rect.w > 0 && pa->addr_bar_rect.h > 0);

            canvas_init(&cv, fb, TE_WIN_W_1240, TE_WIN_H);
            inp->win_w = TE_WIN_W_1240;
            (void)note_app_update_and_render(pa, inp, &cv, TE_T3);
            CHECK(pa->addr_bar_rect.w > 0 && pa->addr_bar_rect.h > 0);

            ptab->md_wysiwyg = 0;
            note_tab_sync_view_id(ptab);
            (void)note_app_update_and_render(pa, inp, &cv, TE_T4);
            CHECK(pa->addr_bar_rect.w > 0 && pa->addr_bar_rect.h > 0);

            /* CMD_PIPE_COMMAND prefills "|" (cursor=1, no selection) & opens Pipe suggestions */
            CHECK(note_cmd_exec(pa, CMD_PIPE_COMMAND, TE_T5));
            WAddrBar *bar = (WAddrBar *)pa->addr_bar;
            CHECK(pa->focus == FOCUS_ADDRESS && bar != 0);
            if (bar) {
                CHECK(str_eq(textbox_str(&bar->box), STR("|")));
                CHECK(bar->box.cursor == 1 && bar->box.has_sel == 0);
                CHECK(bar->focused == 1 && bar->dropdown_open == 1 && bar->sugg_count > 0);
                CHECK(cstr_eq(bar->suggs[0].badge, "Pipe"));
                (void)note_app_update_and_render(pa, inp, &cv, TE_T6);
                CHECK(pa->focus == FOCUS_ADDRESS && bar->focused == 1);
                CHECK(str_eq(textbox_str(&bar->box), STR("|")));
                CHECK(bar->dropdown_open == 1 && bar->sugg_count > 0);

                /* Typing |number after prefilled <tab_display_addr> produces Pipe suggestion */
                CHECK(note_cmd_exec(pa, CMD_FOCUS_ADDRESS, TE_T7));
                inp->key_count = 1;
                inp->keys[0].key = OS_KEY_RIGHT;
                inp->keys[0].mods = 0;
                (void)note_app_update_and_render(pa, inp, &cv, TE_T8);
                inp->key_count = 0;
                Str pipe_in = STR("|number");
                mem_copy(inp->text_utf8, pipe_in.data, (usize)pipe_in.len);
                inp->text_len = pipe_in.len;
                (void)note_app_update_and_render(pa, inp, &cv, TE_T9);
                inp->text_len = 0;
                CHECK(str_eq(textbox_str(&bar->box), STR("/work/pipe_demo.md|number")));
                CHECK(bar->dropdown_open == 1 && bar->sugg_count == 1);
                CHECK(cstr_eq(bar->suggs[0].badge, "Pipe") && cstr_eq(bar->suggs[0].value, "|number"));
            }

            /* Narrowing window so Address Bar hides releases FOCUS_ADDRESS instead of trapping input */
            canvas_init(&cv, fb, TE_NARROW_W, TE_WIN_H);
            inp->win_w = TE_NARROW_W;
            (void)note_app_update_and_render(pa, inp, &cv, TE_T10);
            CHECK(pa->addr_bar_rect.w == 0);
            CHECK(pa->focus == FOCUS_EDITOR);

            /* naddr_submit accepts both |number and <tab_display_addr>|number (file & scratch) */
            doc_set_text_mem(&ptab->doc, STR("alpha\nbeta\n"));
            note_nav_submit_addr(pa, STR("|number"), TE_T10);
            CHECK(doc_equals(&ptab->doc, "1. alpha\n2. beta\n"));

            doc_set_text_mem(&ptab->doc, STR("first\nsecond\n"));
            note_nav_submit_addr(pa, STR("/work/pipe_demo.md|number"), TE_T10);
            CHECK(doc_equals(&ptab->doc, "1. first\n2. second\n"));

            i32 si = note_app_new_scratch_tab(pa, 1);
            NoteTab *stab = &pa->tabs[si];
            doc_set_text_mem(&stab->doc, STR("one\ntwo\n"));
            char sc_pipe[TE_PIPE_CAP];
            cstr_fmt(sc_pipe, (isize)sizeof(sc_pipe), "scratch://%s|number", stab->display_title);
            note_nav_submit_addr(pa, str_from_cstr(sc_pipe), TE_T10);
            CHECK(doc_equals(&stab->doc, "1. one\n2. two\n"));

            note_app_shutdown(pa);
        }
        os_mem_free(inp);
        os_mem_free(fb);
        os_mem_free(pa);
        CHECK(g_mock_open_maps == 0);
        mock_vfs_reset();
    }
}
