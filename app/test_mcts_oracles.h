#pragma once

/*
 * app/test_mcts_oracles.h — Expanded MCTS Oracles, Tiered State Hashing,
 *                           Adversarial Seeds, Chords & RAM-Slope Telemetry (Pure C11).
 *
 * Included by app/test_mcts.c after MctsSession and mcts_step_frame* are declared.
 * Zero libc/POSIX, Win64 -Wstack-usage=4096 safe.
 */

enum {
    MCTS_DHASH_W       = 8,
    MCTS_DHASH_H       = 8,
    MCTS_LAT_HIST_CAP  = 4096,
    MCTS_RAM_SAMP_CAP  = 256,
    MCTS_TRACE_CAP     = 24,
    MCTS_OVERFLOW_TABS = 14,
    MCTS_UNDO_STRIDE   = 29,
    MCTS_CHORD_COUNT   = 8,
    MCTS_WARMUP_PCT    = 15,
};

typedef struct {
    u8        kind;
    u8        sub_op;
    i32       x;
    i32       y;
    NoteCmdId cmd_id;
} MctsTraceEntry;

typedef struct {
    f32            frame_ms[MCTS_LAT_HIST_CAP];
    i32            frame_count;
    f64            ram_rss_kb[MCTS_RAM_SAMP_CAP];
    f64            ram_priv_kb[MCTS_RAM_SAMP_CAP];
    i32            ram_count;
    i32            undo_checks;
    i32            undo_fails;
    i32            geom_checks;
    i32            geom_fails;
    i32            rclicks;
    i32            dblclicks;
    i32            chords;
    MctsTraceEntry trace[MCTS_TRACE_CAP];
    i32            trace_len;
} MctsOracleStats;

static void mcts_hash_u64_ext(u64 *h, u64 v) {
    for (i32 i = 0; i < 8; ++i) {
        *h ^= (v >> (u32)(i * 8)) & 0xFFull;
        *h *= FNV1A_64_PRIME;
    }
}

/* Coarse 8x8 luminance perceptual dHash of SwCanvas content region */
static u64 mcts_canvas_dhash(const u32 *fb, i32 w, i32 h) {
    if (!fb || w < MCTS_DHASH_W * 2 || h < MCTS_DHASH_H * 2) return 0;
    u32 lum[MCTS_DHASH_H][MCTS_DHASH_W + 1];
    i32 cw = w / (MCTS_DHASH_W + 1);
    i32 ch = h / MCTS_DHASH_H;
    for (i32 gy = 0; gy < MCTS_DHASH_H; ++gy) {
        i32 sy = gy * ch + ch / 2;
        if (sy >= h) sy = h - 1;
        for (i32 gx = 0; gx < MCTS_DHASH_W + 1; ++gx) {
            i32 sx = gx * cw + cw / 2;
            if (sx >= w) sx = w - 1;
            u32 px = fb[sy * w + sx];
            u32 r = (px >> 16u) & 0xFFu;
            u32 g = (px >> 8u) & 0xFFu;
            u32 b = px & 0xFFu;
            lum[gy][gx] = (r * 3u + g * 6u + b) / 10u;
        }
    }
    u64 bits = 0;
    u32 bit_i = 0;
    for (i32 gy = 0; gy < MCTS_DHASH_H; ++gy) {
        for (i32 gx = 0; gx < MCTS_DHASH_W; ++gx) {
            if (lum[gy][gx] > lum[gy][gx + 1]) bits |= (1ull << bit_i);
            bit_i++;
        }
    }
    return bits;
}

/* Structural widget-tree fingerprint (strips volatile pixel coords & text) */
static u64 mcts_widget_tree_hash(const UiVerify *v) {
    if (!v || v->node_count <= 0) return 0;
    u64 h = FNV1A_64_OFFSET;
    mcts_hash_u64_ext(&h, (u64)v->node_count);
    for (i32 i = 1; i <= v->node_count; ++i) {
        const UiWidgetNode *nd = &v->nodes[i];
        if (nd->kind != UI_WK_INTERACTIVE) continue;
        u64 sig = ((u64)nd->type_id << 24u) | ((u64)nd->layer << 16u) |
                  ((u64)nd->kind << 8u) | (u64)(nd->flags & 0xFFu);
        mcts_hash_u64_ext(&h, sig);
    }
    return h;
}

/* Tiered state abstraction: app/tab state + structural widget tree + canvas dHash */
static u64 mcts_tiered_state_hash(const MctsSession *s) {
    const NoteApp *app = s ? s->app : 0;
    if (!app) return 1ull;
    const NoteTab *tab = (app->tabs && app->active_tab >= 0 && app->active_tab < app->tab_count)
                             ? &app->tabs[app->active_tab]
                             : 0;
    const NoteAppV3State *v3 = note_app_v3_get(app);
    u64 h = FNV1A_64_OFFSET;
    mcts_hash_u64_ext(&h, (u64)app->popover);
    mcts_hash_u64_ext(&h, (u64)app->focus);
    mcts_hash_u64_ext(&h, tab ? (u64)tab->view_id : 0xFFull);
    mcts_hash_u64_ext(&h, tab ? (u64)tab->doc_mode : 0xFFull);
    mcts_hash_u64_ext(&h, (u64)app->tab_count);
    mcts_hash_u64_ext(&h, (u64)(app->split_active ? 1 : 0));
    mcts_hash_u64_ext(&h, (u64)(app->show_minimap ? 1 : 0));
    mcts_hash_u64_ext(&h, (u64)(app->show_dir_browser ? 1 : 0));
    mcts_hash_u64_ext(&h, (u64)(app->show_outline ? 1 : 0));
    mcts_hash_u64_ext(&h, (u64)(app->show_reveal_codes ? 1 : 0));
    mcts_hash_u64_ext(&h, (u64)(app->find_open ? 1 : 0));
    mcts_hash_u64_ext(&h, (u64)(app->replace_open ? 1 : 0));
    mcts_hash_u64_ext(&h, (u64)(app->goto_open ? 1 : 0));
    mcts_hash_u64_ext(&h, (u64)(app->spell_check ? 1 : 0));
    mcts_hash_u64_ext(&h, (u64)((tab && tab->word_mode) ? 1 : 0));
    mcts_hash_u64_ext(&h, (u64)((tab && tab->hex_mode) ? 1 : 0));
    mcts_hash_u64_ext(&h, (u64)((tab && tab->doc.is_binary) ? 1 : 0));
    mcts_hash_u64_ext(&h, (u64)((tab && tab->doc.has_sel) ? 1 : 0));
    mcts_hash_u64_ext(&h, (u64)((tab && tab->doc.dirty) ? 1 : 0));
    mcts_hash_u64_ext(&h, (u64)(note_console_is_open(app) ? 1 : 0));
    mcts_hash_u64_ext(&h, (u64)((v3 && v3->tab_list_open) ? 1 : 0));
    mcts_hash_u64_ext(&h, (u64)((v3 && v3->tab_scroll_x > 0) ? 1 : 0));
    mcts_hash_u64_ext(&h, (u64)(app->settings_show_diag ? 1 : 0));
    if (app->status_msg[0]) {
        mcts_hash_u64_ext(&h, hash64_bytes(app->status_msg, cstr_len(app->status_msg)));
    }
    mcts_hash_u64_ext(&h, mcts_widget_tree_hash(s->verify));
    mcts_hash_u64_ext(&h, mcts_canvas_dhash(s->fb, s->w, s->h));
    return h ? h : 1ull;
}

static u64 mcts_doc_content_hash(const NoteDoc *d) {
    if (!d) return 0;
    u64 h = FNV1A_64_OFFSET;
    mcts_hash_u64_ext(&h, (u64)d->total_bytes);
    if (d->total_bytes <= 0) return h;
    u8 chunk[512];
    i64 off = 0;
    i64 lim = i64_min(d->total_bytes, (i64)KB(32));
    while (off < lim) {
        i64 n = doc_read_bytes(d, off, chunk, i64_min((i64)sizeof(chunk), lim - off));
        if (n <= 0) break;
        h = hash64_bytes_seed(chunk, (isize)n, h);
        off += n;
    }
    return h;
}

/* Oracle 1: Algebraic Undo/Redo round-trip law on live editable text buffers */
static i32 mcts_oracle_undo_roundtrip(MctsSession *s, MctsOracleStats *st) {
    NoteApp *app = s ? s->app : 0;
    if (!app || app->popover != POP_NONE) return 0;
    NoteTab *t = note_app_active_tab(app);
    if (!t || t->is_diff || t->doc.is_binary || t->is_virtual_doc) return 0;
    if (t->view_id != VIEW_RAW && t->view_id != VIEW_MD_HYBRID && t->view_id != VIEW_WORD) return 0;
    if (t->doc.total_bytes > (i64)KB(32)) return 0;

    st->undo_checks++;
    i64 len0 = t->doc.total_bytes;
    u64 h0 = mcts_doc_content_hash(&t->doc);
    i64 cur0 = t->doc.cursor;

    /* Break any pending undo coalesce window by stepping time forward */
    f64 t_edit = s->now_sec + 5.0;
    Str probe = STR("_mcts_");
    i64 ins_off = i64_clamp(0, cur0, len0);
    doc_replace_range(&t->doc, ins_off, ins_off, probe, ins_off + probe.len, ins_off + probe.len, 0, t_edit);
    if (t->doc.total_bytes != len0 + probe.len) {
        mcts_printf("ORACLE_UNDO_FAIL: insert len mismatch got=%lld exp=%lld\n",
                    t->doc.total_bytes, len0 + probe.len);
        st->undo_fails++;
        return 1;
    }
    (void)note_doc_undo(&t->doc);
    if (t->doc.total_bytes != len0 || mcts_doc_content_hash(&t->doc) != h0) {
        mcts_printf("ORACLE_UNDO_FAIL: undo did not restore exact bytes len=%lld exp=%lld\n",
                    t->doc.total_bytes, len0);
        st->undo_fails++;
        return 1;
    }
    (void)note_doc_redo(&t->doc);
    if (t->doc.total_bytes != len0 + probe.len) {
        mcts_printf("ORACLE_UNDO_FAIL: redo len mismatch got=%lld exp=%lld\n",
                    t->doc.total_bytes, len0 + probe.len);
        st->undo_fails++;
        return 1;
    }
    (void)note_doc_undo(&t->doc);
    if (t->doc.total_bytes != len0 || mcts_doc_content_hash(&t->doc) != h0) {
        mcts_printf("ORACLE_UNDO_FAIL: 2nd undo mismatch len=%lld exp=%lld\n",
                    t->doc.total_bytes, len0);
        st->undo_fails++;
        return 1;
    }
    return 0;
}

/* Oracle 2: Tab overflow & pinned-tab geometry invariants */
static i32 mcts_oracle_tab_geom(MctsSession *s, MctsOracleStats *st) {
    const NoteApp *app = s ? s->app : 0;
    if (!app || app->distraction_free) return 0;
    const NoteAppV3State *v3 = note_app_v3_get(app);
    st->geom_checks++;
    i32 errs = 0;
    if (v3 && v3->tab_scroll_x < 0) {
        mcts_printf("ORACLE_GEOM_FAIL: negative tab_scroll_x=%d\n", v3->tab_scroll_x);
        errs++;
    }
    for (i32 i = 0; i < app->tab_count && i < NOTE_MAX_TABS; ++i) {
        const NoteTab *nt = &app->tabs[i];
        const NoteTabV3Ext *te = note_tab_v3_get(nt);
        if (te && te->pinned && app->anchors.tab_rects[i].w > 0 && app->anchors.tab_rects[i].x < 0) {
            mcts_printf("ORACLE_GEOM_FAIL: pinned tab %d scrolled off left x=%d\n",
                        i, app->anchors.tab_rects[i].x);
            errs++;
        }
    }
    st->geom_fails += errs;
    return errs;
}

static i32 mcts_rclick_xy(MctsSession *s, i32 x, i32 y, const char *label) {
    s->inp.mouse_x = x;
    s->inp.mouse_y = y;
    s->inp.btn_down[OS_MBTN_RIGHT] = 1;
    s->inp.btn_pressed[OS_MBTN_RIGHT] = 1;
    i32 v = mcts_step_frame(s, label);
    s->inp.btn_down[OS_MBTN_RIGHT] = 0;
    s->inp.btn_released[OS_MBTN_RIGHT] = 1;
    v += mcts_step_frame(s, label);
    return v;
}

static i32 mcts_dblclick_xy(MctsSession *s, i32 x, i32 y, const char *label) {
    i32 v = mcts_click_xy(s, x, y, label);
    v += mcts_click_xy(s, x, y, label);
    return v;
}

/* Realistic multi-step ComboDroid-style keyboard chords */
static i32 mcts_apply_chord(MctsSession *s, u8 op) {
    i32 v = 0;
    if (op == 0) {
        /* Regex Find & Replace All via Ctrl+Alt+Enter */
        mcts_send_key(s, OS_KEY_H, OS_MOD_CTRL);
        v += mcts_step_frame(s, "chord_fr0");
        mcts_send_key(s, OS_KEY_R, OS_MOD_ALT);
        mcts_send_text(s, STR("a"));
        v += mcts_step_frame(s, "chord_fr1");
        mcts_send_key(s, OS_KEY_TAB, 0);
        mcts_send_text(s, STR("b"));
        v += mcts_step_frame(s, "chord_fr2");
        mcts_send_key(s, OS_KEY_RETURN, OS_MOD_CTRL | OS_MOD_ALT);
        v += mcts_step_frame(s, "chord_fr3");
        mcts_send_key(s, OS_KEY_ESCAPE, 0);
        v += mcts_step_frame(s, "chord_fr4");
    } else if (op == 1) {
        /* Multi-cursor Ctrl+D + type + atomic undo */
        mcts_send_key(s, OS_KEY_D, OS_MOD_CTRL);
        v += mcts_step_frame(s, "chord_mc0");
        mcts_send_key(s, OS_KEY_D, OS_MOD_CTRL);
        v += mcts_step_frame(s, "chord_mc1");
        mcts_send_text(s, STR("z"));
        v += mcts_step_frame(s, "chord_mc2");
        mcts_send_key(s, OS_KEY_Z, OS_MOD_CTRL);
        v += mcts_step_frame(s, "chord_mc3");
    } else if (op == 2) {
        /* Google-Docs Bold toggle with no selection */
        mcts_send_key(s, OS_KEY_B, OS_MOD_CTRL);
        v += mcts_step_frame(s, "chord_bold0");
        mcts_send_text(s, STR("hi"));
        v += mcts_step_frame(s, "chord_bold1");
        mcts_send_key(s, OS_KEY_B, OS_MOD_CTRL);
        mcts_send_text(s, STR(" ok"));
        v += mcts_step_frame(s, "chord_bold2");
    } else if (op == 3) {
        /* Home + Shift+End + Blockquote command */
        mcts_send_key(s, OS_KEY_HOME, 0);
        v += mcts_step_frame(s, "chord_bq0");
        mcts_send_key(s, OS_KEY_END, OS_MOD_SHIFT);
        v += mcts_step_frame(s, "chord_bq1");
        (void)note_cmd_exec(s->app, CMD_WORD_BLOCKQUOTE, s->now_sec);
        v += mcts_step_frame(s, "chord_bq2");
    } else if (op == 4) {
        /* Tab history Back & Forward */
        mcts_send_key(s, OS_KEY_LEFT, OS_MOD_ALT);
        v += mcts_step_frame(s, "chord_nav0");
        mcts_send_key(s, OS_KEY_RIGHT, OS_MOD_ALT);
        v += mcts_step_frame(s, "chord_nav1");
    } else if (op == 5) {
        /* Undo / Redo storm */
        mcts_send_key(s, OS_KEY_Z, OS_MOD_CTRL);
        v += mcts_step_frame(s, "chord_ur0");
        mcts_send_key(s, OS_KEY_Y, OS_MOD_CTRL);
        v += mcts_step_frame(s, "chord_ur1");
    } else if (op == 6) {
        /* Bookmark toggle + next */
        (void)note_cmd_exec(s->app, CMD_TOGGLE_BOOKMARK, s->now_sec);
        v += mcts_step_frame(s, "chord_bm0");
        (void)note_cmd_exec(s->app, CMD_NEXT_BOOKMARK, s->now_sec);
        v += mcts_step_frame(s, "chord_bm1");
    } else {
        /* PageDown + Home + End */
        mcts_send_key(s, OS_KEY_PAGE_DOWN, 0);
        v += mcts_step_frame(s, "chord_pg0");
        mcts_send_key(s, OS_KEY_END, 0);
        v += mcts_step_frame(s, "chord_pg1");
    }
    return v;
}

/* Additional adversarial v0.4.2 seeds (indices 12..15) */
static void mcts_load_seed_ext(MctsSession *s, i32 seed_idx) {
    NoteTab *t = note_app_active_tab(s->app);
    if (seed_idx == 12) {
        /* 14-tab overflow + 2 pinned tabs */
        cstr_copy_cstr(t->path, PATH_CAP, "/tmp/seed_pin0.txt");
        cstr_copy_cstr(t->display_title, NOTE_TITLE_CAP, "pin0.txt");
        doc_set_text_mem(&t->doc, STR("Pinned tab zero\nalpha beta gamma\n"));
        NoteTabV3Ext *te0 = note_tab_v3_ensure(t);
        if (te0) te0->pinned = 1;
        for (i32 i = 1; i < MCTS_OVERFLOW_TABS; ++i) {
            i32 nt = note_app_new_scratch_tab(s->app, 1);
            if (nt < 0) break;
            NoteTab *tt = &s->app->tabs[nt];
            tt->is_scratch = 0;
            cstr_fmt(tt->path, PATH_CAP, "/tmp/seed_ov_%02d.txt", i);
            cstr_fmt(tt->display_title, NOTE_TITLE_CAP, "ov_tab_%02d.txt", i);
            doc_set_text_mem(&tt->doc, STR("Overflow tab content line 1\nline 2\n"));
            tt->doc.dirty = 0;
            if (i == 1) {
                NoteTabV3Ext *te1 = note_tab_v3_ensure(tt);
                if (te1) te1->pinned = 1;
            }
        }
    } else if (seed_idx == 13) {
        /* UTF-16 / Unicode / CJK / Emoji text */
        cstr_copy_cstr(t->path, PATH_CAP, "/tmp/seed_enc.txt");
        cstr_copy_cstr(t->display_title, NOTE_TITLE_CAP, "seed_enc.txt");
        doc_set_text_mem(&t->doc, STR(
            "UTF-8 & Legacy: caf\xC3\xA9 na\xC3\xAFve \xE2\x82\xAC" "100 \xE2\x80\x94 \xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E\r\n"
            "Line 2 with tabs\tand symbols <>&\"'\r\n"));
        t->doc.eol = NOTE_EOL_CRLF;
    } else if (seed_idx == 14) {
        /* Circular + aggregate formula spreadsheet */
        cstr_copy_cstr(t->path, PATH_CAP, "/tmp/seed_circ.csv");
        cstr_copy_cstr(t->display_title, NOTE_TITLE_CAP, "seed_circ.csv");
        doc_set_text_mem(&t->doc, STR(
            "SKU,Units,Price,Rev\n"
            "A1,10,5.5,=B2*C2\n"
            "A2,25,12.0,=B3*C3\n"
            "A3,7,99.5,=B4*C4\n"
            "TOTAL,=SUM(B2:B4),=AVERAGE(C2:C4),=SUM(D2:D4)\n"));
        t->lang = SYN_LANG_CSV;
        (void)note_tab_set_view(s->app, t, VIEW_TABLE);
    } else {
        /* Active side-by-side Diff Compare */
        cstr_copy_cstr(t->path, PATH_CAP, "/tmp/seed_diff_a.ini");
        cstr_copy_cstr(t->display_title, NOTE_TITLE_CAP, "diff_a.ini");
        doc_set_text_mem(&t->doc, STR("[srv]\nenv = staging\ntimeout = 1500\npool = 8\n"));
        t->lang = SYN_LANG_INI;
        i32 t2 = note_app_new_scratch_tab(s->app, 0);
        if (t2 >= 0) {
            NoteTab *rt = &s->app->tabs[t2];
            rt->is_scratch = 0;
            cstr_copy_cstr(rt->path, PATH_CAP, "/tmp/seed_diff_b.ini");
            cstr_copy_cstr(rt->display_title, NOTE_TITLE_CAP, "diff_b.ini");
            doc_set_text_mem(&rt->doc, STR("[srv]\nenv = prod\ntimeout = 5000\npool = 32\n"));
            rt->lang = SYN_LANG_INI;
            rt->doc.dirty = 0;
            (void)note_diff_open_tabs(s->app, 0, t2);
        }
    }
}

static void mcts_load_seed_doc(const char *sqlite_seed_path, MctsSession *s, i32 seed_idx) {
    mcts_reset_app(s, 1280, 720);
    NoteTab *t = note_app_active_tab(s->app);
    t->is_scratch = 0;

    if (seed_idx == 0) {
        cstr_copy_cstr(t->path, PATH_CAP, "/tmp/seed_notes.md");
        cstr_copy_cstr(t->display_title, NOTE_TITLE_CAP, "seed_notes.md");
        doc_set_text_mem(&t->doc, STR(
            "# NoteDesk MCTS\n\n- [ ] Task one\n- [x] Task two\n\n"
            "| Key | Val |\n| --- | --- |\n| A | 1 |\n\n```c\nint x = 1;\n```\n"));
        t->lang = SYN_LANG_MARKDOWN;
        (void)note_tab_set_view(s->app, t, VIEW_MD_HYBRID);
    } else if (seed_idx == 1) {
        cstr_copy_cstr(t->path, PATH_CAP, "/tmp/seed_code.c");
        cstr_copy_cstr(t->display_title, NOTE_TITLE_CAP, "seed_code.c");
        doc_set_text_mem(&t->doc, STR(
            "#include <stdint.h>\nint add(int a, int b) {\n    return a + b;\n}\n"));
        t->lang = SYN_LANG_C;
    } else if (seed_idx == 2) {
        cstr_copy_cstr(t->path, PATH_CAP, "/tmp/seed_data.csv");
        cstr_copy_cstr(t->display_title, NOTE_TITLE_CAP, "seed_data.csv");
        doc_set_text_mem(&t->doc, STR("id,item,price\n1,Alpha,10.5\n2,Beta,22.0\n3,Gamma,7.25\n"));
        t->lang = SYN_LANG_CSV;
        (void)note_tab_set_view(s->app, t, VIEW_TABLE);
    } else if (seed_idx == 3) {
        cstr_copy_cstr(t->path, PATH_CAP, "/tmp/seed_app.log");
        cstr_copy_cstr(t->display_title, NOTE_TITLE_CAP, "seed_app.log");
        doc_set_text_mem(&t->doc, STR(
            "2026-04-01T10:00:00Z INFO boot ready=true\n"
            "2026-04-01T10:00:01Z WARN cache miss key=abc\n"
            "2026-04-01T10:00:02Z ERROR io timeout ms=500\n"));
        t->lang = SYN_LANG_LOG;
    } else if (seed_idx == 4) {
        cstr_copy_cstr(t->path, PATH_CAP, "/tmp/seed_icon.svg");
        cstr_copy_cstr(t->display_title, NOTE_TITLE_CAP, "seed_icon.svg");
        doc_set_text_mem(&t->doc, STR(
            "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 120 120\">"
            "<rect x=\"10\" y=\"10\" width=\"100\" height=\"100\" fill=\"#3366cc\"/>"
            "<circle cx=\"60\" cy=\"60\" r=\"32\" fill=\"#ffcc33\"/></svg>\n"));
        t->lang = SYN_LANG_XML;
        (void)note_tab_set_view(s->app, t, VIEW_VISUAL_PREVIEW);
    } else if (seed_idx == 5) {
        cstr_copy_cstr(t->path, PATH_CAP, "/tmp/seed_flow.dot");
        cstr_copy_cstr(t->display_title, NOTE_TITLE_CAP, "seed_flow.dot");
        doc_set_text_mem(&t->doc, STR("digraph G { A -> B -> C; B -> D; }\n"));
        t->lang = SYN_LANG_DOT;
        (void)note_tab_set_view(s->app, t, VIEW_VISUAL_PREVIEW);
    } else if (seed_idx == 6) {
        cstr_copy_cstr(t->path, PATH_CAP, "/tmp/seed_tri.obj");
        cstr_copy_cstr(t->display_title, NOTE_TITLE_CAP, "seed_tri.obj");
        doc_set_text_mem(&t->doc, STR(
            "v 0 1 0\nv -1 -1 1\nv 1 -1 1\nv 0 -1 -1\n"
            "f 1 2 3\nf 1 3 4\nf 1 4 2\nf 2 4 3\n"));
        t->lang = SYN_LANG_OBJ;
        (void)note_tab_set_view(s->app, t, VIEW_VISUAL_PREVIEW);
    } else if (seed_idx == 7) {
        u8 *pe = (u8 *)os_mem_alloc(1536u);
        isize plen = pe ? mcts_build_pe32p_fixture(pe, 1536) : 0;
        cstr_copy_cstr(t->path, PATH_CAP, "/tmp/seed_app.exe");
        cstr_copy_cstr(t->display_title, NOTE_TITLE_CAP, "seed_app.exe");
        if (pe && plen > 0) doc_set_text_mem(&t->doc, str_make(pe, plen));
        os_mem_free(pe);
        t->doc.is_binary = 1;
        (void)note_tab_set_view(s->app, t, VIEW_BIN_INFO);
    } else if (seed_idx == 8) {
        if (sqlite_seed_path && sqlite_seed_path[0]) (void)note_app_open_path(s->app, sqlite_seed_path, 0);
    } else if (seed_idx == 9) {
        cstr_copy_cstr(t->path, PATH_CAP, "/tmp/seed_scene.unity");
        cstr_copy_cstr(t->display_title, NOTE_TITLE_CAP, "seed_scene.unity");
        doc_set_text_mem(&t->doc, STR(
            "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
            "--- !u!1 &100\nGameObject:\n  m_Name: Player\n  m_IsActive: 1\n"
            "--- !u!4 &101\nTransform:\n  m_GameObject: {fileID: 100}\n  m_Father: {fileID: 0}\n"));
        t->lang = SYN_LANG_UNITY_YAML;
        (void)note_tab_set_view(s->app, t, VIEW_VISUAL_PREVIEW);
    } else if (seed_idx == 10) {
        cstr_copy_cstr(t->path, PATH_CAP, "/tmp/seed_doc.html");
        cstr_copy_cstr(t->display_title, NOTE_TITLE_CAP, "seed_doc.html");
        doc_set_text_mem(&t->doc, STR(
            "<h1>Demo</h1><p>Example <code>scanf()</code>:</p>"
            "<div class=\"sourceCode\"><table class=\"sourceCode c numberLines\"><tbody>"
            "<tr><td class=\"lineNumbers\"><pre>1\n2\n</pre></td>"
            "<td class=\"sourceCode\"><pre><code class=\"sourceCode c\">int a = 1;\nreturn a;</code></pre></td></tr>"
            "</tbody></table></div>\n"));
        t->lang = SYN_LANG_HTML;
        (void)note_tab_set_view(s->app, t, VIEW_HTML_WYSIWYG);
    } else if (seed_idx == 11) {
        cstr_copy_cstr(t->path, PATH_CAP, "/tmp/seed_calc.csv");
        cstr_copy_cstr(t->display_title, NOTE_TITLE_CAP, "seed_calc.csv");
        doc_set_text_mem(&t->doc, STR(
            "Item,Qty,Price,Total\nWidget,4,12.50,=B2*C2\nGadget,2,35.00,=B3*C3\nSum,=SUM(B2:B3),=AVERAGE(C2:C3),=SUM(D2:D3)\n"));
        t->lang = SYN_LANG_CSV;
        (void)note_tab_set_view(s->app, t, VIEW_TABLE);
    } else {
        mcts_load_seed_ext(s, seed_idx);
    }

    i32 comp = note_app_new_scratch_tab(s->app, 0);
    if (comp >= 0) {
        doc_set_text_mem(&s->app->tabs[comp].doc, STR("Companion tab text\nline two\n"));
        s->app->tabs[comp].doc.dirty = 0;
    }
    note_app_record_recent(s->app, "/tmp/seed_notes.md", "seed_notes.md", 0);
    note_app_record_recent(s->app, "/tmp/seed_code.c", "seed_code.c", 0);
}

static void mcts_oracle_record_frame(MctsOracleStats *st, f64 dt_ms) {
    if (!st || st->frame_count >= MCTS_LAT_HIST_CAP) return;
    st->frame_ms[st->frame_count++] = (f32)dt_ms;
}

static void mcts_oracle_sample_ram(MctsOracleStats *st) {
    if (!st || st->ram_count >= MCTS_RAM_SAMP_CAP) return;
    OS_MemInfo mi = {0};
    if (os_mem_info(&mi)) {
        st->ram_rss_kb[st->ram_count] = (f64)mi.rss_bytes / 1024.0;
        st->ram_priv_kb[st->ram_count] = (f64)mi.private_bytes / 1024.0;
        st->ram_count++;
    }
}

/* OLS linear regression slope (kB/rollout) & R^2 after discarding 15% warmup */
static void mcts_oracle_ram_ols(const f64 *ys, i32 n, f64 *out_slope, f64 *out_r2) {
    *out_slope = 0.0;
    *out_r2 = 0.0;
    if (!ys || n < 6) return;
    i32 start = (n * MCTS_WARMUP_PCT) / 100;
    i32 m = n - start;
    if (m < 4) return;
    f64 sx = 0.0;
    f64 sy = 0.0;
    for (i32 i = 0; i < m; ++i) {
        sx += (f64)i;
        sy += ys[start + i];
    }
    f64 mx = sx / (f64)m;
    f64 my = sy / (f64)m;
    f64 sxx = 0.0;
    f64 sxy = 0.0;
    f64 syy = 0.0;
    for (i32 i = 0; i < m; ++i) {
        f64 dx = (f64)i - mx;
        f64 dy = ys[start + i] - my;
        sxx += dx * dx;
        sxy += dx * dy;
        syy += dy * dy;
    }
    if (sxx <= 1e-9) return;
    f64 slope = sxy / sxx;
    *out_slope = slope;
    if (syy > 1e-9) {
        f64 r = sxy / mcts_sqrt(sxx * syy);
        *out_r2 = r * r;
    }
}

static void mcts_oracle_percentiles(MctsOracleStats *st, f64 *p50, f64 *p95, f64 *p99) {
    *p50 = 0.0;
    *p95 = 0.0;
    *p99 = 0.0;
    if (!st || st->frame_count <= 0) return;
    /* Simple insertion/shell sort over <= 4096 floats */
    i32 n = st->frame_count;
    for (i32 gap = n / 2; gap > 0; gap /= 2) {
        for (i32 i = gap; i < n; ++i) {
            f32 v = st->frame_ms[i];
            i32 j = i;
            while (j >= gap && st->frame_ms[j - gap] > v) {
                st->frame_ms[j] = st->frame_ms[j - gap];
                j -= gap;
            }
            st->frame_ms[j] = v;
        }
    }
    *p50 = (f64)st->frame_ms[i32_min(n - 1, (n * 50) / 100)];
    *p95 = (f64)st->frame_ms[i32_min(n - 1, (n * 95) / 100)];
    *p99 = (f64)st->frame_ms[i32_min(n - 1, (n * 99) / 100)];
}

static void mcts_oracle_dump_trace(const MctsOracleStats *st, u64 seed, i32 rollout) {
    if (!st || st->trace_len <= 0) return;
    mcts_printf("MCTS_REPRO_TRACE seed=%llu rollout=%d steps=%d:", seed, rollout, st->trace_len);
    for (i32 i = 0; i < st->trace_len; ++i) {
        const MctsTraceEntry *e = &st->trace[i];
        mcts_printf(" [%u:%u cmd=%u xy=(%d,%d)]", (u32)e->kind, (u32)e->sub_op, (u32)e->cmd_id, e->x, e->y);
    }
    mcts_printf("\n");
}
