#pragma once

/*
 * app/test_w39_rich.h — Regression Tests for Rich Modes (W39).
 *
 * Covers public APIs callable from test_core:
 *   - SQLite PRAGMA read-only allowlist & fallback SELECT trailing clause rejection
 *   - SQLite B-Tree 0-col -> N-col grow_rows zero-initialization
 *   - Word Mode toggle Plain Text round-trip restoration
 */

static void test_w39_sqlite_eval_guards(void) {
    CHECK(nsqle_classify_input(STR("PRAGMA wal_checkpoint(FULL)"), 0) == NSQLE_CLS_MUTATING);
    CHECK(nsqle_classify_input(STR("PRAGMA incremental_vacuum(10)"), 0) == NSQLE_CLS_MUTATING);
    CHECK(nsqle_classify_input(STR("PRAGMA optimize"), 0) == NSQLE_CLS_MUTATING);
    CHECK(nsqle_classify_input(STR("PRAGMA shrink_memory"), 0) == NSQLE_CLS_MUTATING);
    CHECK(nsqle_classify_input(STR("PRAGMA table_info(users)"), 0) == NSQLE_CLS_QUERY);
    CHECK(nsqle_classify_input(STR("PRAGMA user_version"), 0) == NSQLE_CLS_QUERY);
    CHECK(nsqle_classify_input(STR("PRAGMA user_version = 2"), 0) == NSQLE_CLS_MUTATING);

    NoteSqliteState *sv = (NoteSqliteState *)os_mem_alloc(sizeof(*sv));
    mem_zero(sv, sizeof(*sv));
    NoteSqlEval ev;
    mem_zero(&ev, sizeof(ev));
    nsqle_eval_fallback(sv, &ev, STR("SELECT * FROM users WHERE id = 1"), NSQLE_CLS_QUERY);
    CHECK(ev.prev_kind == NSQLE_KIND_HINT);
    os_mem_free(sv);
}

static void test_w39_sqlite_btree_grow(void) {
    SqlBtScanCtx ctx;
    mem_zero(&ctx, sizeof(ctx));
    ctx.max_rows = 16;
    ctx.col_count = 0;
    CHECK(sqlbt_grow_rows(&ctx));
    ctx.row_count = 1;
    ctx.rowids[0] = 42;
    ctx.col_count = 2;
    CHECK(sqlbt_grow_rows(&ctx));
    CHECK(ctx.cells != 0 && ctx.cell_null != 0);
    CHECK(ctx.cells[0].len == 0 && ctx.cell_null[0] == 0);
    CHECK(ctx.cells[1].len == 0 && ctx.cell_null[1] == 0);
    os_mem_free(ctx.rowids);
    os_mem_free(ctx.cells);
    os_mem_free(ctx.cell_null);
}

static void test_w39_word_mode_plain_roundtrip(void) {
    NoteApp *app = (NoteApp *)os_mem_alloc(sizeof(*app));
    mem_zero(app, sizeof(*app));
    note_app_init(app);
    note_app_new_scratch_tab(app, 1);
    NoteTab *tab = note_app_active_tab(app);
    CHECK(tab != 0);
    tab->lang = SYN_LANG_PLAIN;
    tab->lang_manual = 0;
    note_word_toggle_mode(app);
    CHECK(tab->word_mode == 1);
    CHECK(tab->lang == SYN_LANG_MARKDOWN);
    note_word_toggle_mode(app);
    CHECK(tab->word_mode == 0);
    CHECK(tab->lang == SYN_LANG_PLAIN);
    CHECK(tab->lang_manual == 0);
    note_app_shutdown(app);
    os_mem_free(app);
}

static void run_w39_rich_tests(void) {
    test_w39_sqlite_eval_guards();
    test_w39_sqlite_btree_grow();
    test_w39_word_mode_plain_roundtrip();
}
