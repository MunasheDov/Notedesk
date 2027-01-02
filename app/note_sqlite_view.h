#pragma once
/* app/note_sqlite_view.h — Daily-Driver SQLite Workbench View & Codec (Pure C11).
 * Guest plugin + B-tree fallback, zero libc/POSIX, Win64 stack safe, 0 verify-ui violations. */
enum {
    NSQL_MAX_IMPORT_BYTES = 256 * 1024 * 1024, NSQL_PROBE_META_READ = 128 * 1024, NSQL_MAX_ROWS = 10000, NSQL_ROW_ARENA_MB = 4,
    NSQL_ERR_CAP = 256, NSQL_INFO_CAP = 128, NSQL_PENDING_INIT_CAP = 16, NSQL_PREVIEW_TBL_MAX = 6, NSQL_SUMMARY_CAP = 65536,
    NSQL_SCHEMA_F_TYPE = 1, NSQL_SCHEMA_F_NAME = 2, NSQL_SCHEMA_F_TBL = 3, NSQL_SCHEMA_F_ROWS = 4, NSQL_SCHEMA_F_RO = 5,
    NSQL_SCHEMA_F_COLS = 7, NSQL_SCHEMA_F_DDL = 8, NSQL_SCHEMA_FIELDS_N = 9, NSQL_META_F_COLS = 1, NSQL_META_F_ROWS = 2,
    NSQL_META_F_CHANGES = 3, NSQL_META_F_ELAPSED = 4, NSQL_META_REQ_N = 5, NSQL_META_FIELDS_N = 6, NSQL_BAR_MIN_H = 24,
    NSQL_SIDE_MIN_W = 140, NSQL_SIDE_AUTO_MIN_W = 520, NSQL_SIDE_REM_MIN_W = 240, NSQL_TBL_MAX_DIV = 4, NSQL_SQL_MIN_H = 112,
    NSQL_SQL_MIN_PANE_H = 220, NSQL_ROW_MIN_H = 20, NSQL_HDR_MIN_H = 24, NSQL_FILTER_MIN_W = 90, NSQL_FILTER_MAX_W = 200,
    NSQL_PAD_MIN = 4, NSQL_GAP_MIN = 3, NSQL_BTN_PAD_MIN = 10, NSQL_SB_MIN_W = 8, NSQL_WHEEL_ROWS = 3,
    NSQL_ERR_BANNER_MIN_H = 20, NSQL_ERR_BG_A = 34, NSQL_PENDING_BG_A = 40, NSQL_MS_DIV = 100, NSQL_CAND_PATH_COUNT = 5,
    NSQL_CAND_BIN = 2, NSQL_OBJ_GRP_COUNT = 4, NSQL_DDL_LINE_MIN_H = 16, NSQL_DDL_PAD_MIN = 8,
    NSQL_FOCUS_GRID = 0, NSQL_FOCUS_FILTER = 1, NSQL_FOCUS_SQL = 2,
    NSQL_OP_UPDATE = 0, NSQL_OP_INSERT = 1, NSQL_OP_DELETE = 2, NSQL_HDR_EXTRA_PAD = 4, NSQL_BTN_PAD_TIGHT = 6,
};
static const f32 NSQL_BAR_H_DP = 28.0f, NSQL_SIDE_W_DP = 200.0f, NSQL_SIDE_MIN_DP = 140.0f, NSQL_SIDE_MAX_DP = 480.0f;
static const f32 NSQL_SIDE_AUTO_W_DP = 560.0f, NSQL_SQL_H_DP = 148.0f, NSQL_SQL_MIN_DP = 100.0f, NSQL_SQL_MAX_DP = 440.0f;
static const f32 NSQL_ROW_H_DP = 24.0f, NSQL_HDR_H_DP = 26.0f, NSQL_PAD_DP = 6.0f, NSQL_GAP_DP = 4.0f;
static const f32 NSQL_BTN_PAD_DP = 14.0f, NSQL_FILTER_W_DP = 148.0f, NSQL_ERR_BANNER_H_DP = 22.0f, NSQL_SCALE_EPS = 0.01f;
typedef struct { u8 op; i64 row_idx, rowid; i32 col_idx; b32 is_null; char *sql, *new_val; } NoteSqlitePending;
typedef struct {
    char db_path[PATH_CAP], err_msg[NSQL_ERR_CAP], info_msg[NSQL_INFO_CAP];
    b32 live_plugin, plugin_checked, is_readonly, bt_open, row_arena_init, show_sidebar, show_ddl, show_sql, is_custom_query, has_hidden_rowid, state_restored, cols_user_resized;
    u8 *bt_bytes;
    isize bt_len;
    SqlBtDb bt_db;
    SqlBtObject *objs;
    i32 obj_count, pending_count, pending_cap, last_grid_w;
    f32 last_scale;
    SqlObjH sel_obj;
    ScrollState sidebar_scroll;
    NoteSidebarResize side_resize, sql_resize;
    Arena row_arena;
    SqlBtResult res;
    i64 last_changes, elapsed_ms_x100;
    NoteSqlitePending *pending;
    WGridState grid;
    TextBox filter_box, sql_box;
    u64 filter_hash;
    u8 sub_focus;
    void *eval_state;
} NoteSqliteState;
static void nsql_eval_free(void *ptr);
static void nsql_eval_push_history(NoteSqliteState *sv, Str sql);
static b32  nsql_ac_blocks_mouse(const NoteSqliteState *sv, i32 mx, i32 my);
static b32  nsql_ac_handle_sql_input(NoteApp *app, NoteSqliteState *sv, const OS_Input *inp, b32 *out_redraw);
static void nsql_ac_draw(NoteUi *ui, NoteSqliteState *sv, Rect pane_r);
static b32  nsql_cell_is_blob(const NoteSqliteState *sv, i64 row, i32 col);
static b32  nsql_open_active_blob(NoteApp *app, NoteSqliteState *sv, i64 row, i32 col);
static b32  nsql_blob_on_grid_click(NoteApp *app, NoteSqliteState *sv, i64 row, i32 col, b32 rc);
typedef struct { NoteApp *app; NoteSqliteState *sv; } NoteSqliteGridCtx;
typedef struct { b32 is_hdr; i32 obj_idx; const char *hdr_label; } NoteSqliteSideRow;
typedef struct { i32 f11, f12, pad, gap, hdr_h; } NoteSqliteMetrics;
/* ---- Heap Lifecycle, Escaping & Plugin Transport ---- */
static void nsql_clear_pending(NoteSqliteState *sv) {
    for (i32 i = 0; sv && i < sv->pending_count; ++i) {
        os_mem_free(sv->pending[i].sql);
        os_mem_free(sv->pending[i].new_val);
    }
    if (sv) sv->pending_count = 0;
}
static void nsql_state_free(NoteSqliteState *sv) {
    if (!sv) return;
    nsql_clear_pending(sv);
    nsql_eval_free(sv->eval_state);
    os_mem_free(sv->pending);
    os_mem_free(sv->objs);
    if (sv->row_arena_init) arena_destroy(&sv->row_arena);
    if (sv->bt_open) sqlbt_free(&sv->bt_db);
    os_mem_free(sv->bt_bytes);
    os_mem_free(sv);
}
static void nsql_free_opaque(void *ptr) { nsql_state_free((NoteSqliteState *)ptr); }
void note_sqlite_adopt_tab(NoteTab *tab) {
    if (tab && !tab->sqlite_view && tab->assets && tab->assets->orig_pkg_meta && tab->assets->free_pkg_meta == nsql_free_opaque) {
        tab->sqlite_view = tab->assets->orig_pkg_meta;
        tab->assets->orig_pkg_meta = 0;
        tab->assets->free_pkg_meta = 0;
    }
}
void note_tab_free_sqlite(NoteTab *tab) {
    if (!tab || !tab->sqlite_view) return;
    nsql_state_free((NoteSqliteState *)tab->sqlite_view);
    tab->sqlite_view = 0;
}
static char *nsql_strdup_heap(Str s) {
    char *p = (char *)os_mem_alloc((usize)(s.len + 1));
    if (p && s.len > 0) mem_copy(p, s.data, (usize)s.len);
    if (p) p[s.len] = 0;
    return p;
}
static NoteSqliteState *nsql_state_new(const char *path) {
    NoteSqliteState *sv = (NoteSqliteState *)os_mem_calloc(1u, sizeof(*sv));
    if (sv) sv->objs = (SqlBtObject *)os_mem_calloc((usize)SQLBT_MAX_OBJS, sizeof(SqlBtObject));
    if (!sv || !sv->objs) {
        os_mem_free(sv);
        return 0;
    }
    sv->show_sidebar = sv->is_readonly = sv->row_arena_init = 1;
    sv->row_arena = arena_create(MB(NSQL_ROW_ARENA_MB));
    w_grid_state_init(&sv->grid);
    if (path && path[0]) cstr_copy_cstr(sv->db_path, PATH_CAP, path);
    return sv;
}
static inline Str nsql_strip_cr(Str s) { return (s.len > 0 && s.data[s.len - 1] == '\r') ? str_slice(s, 0, s.len - 1) : s; }
static Str nsql_unescape(Arena *a, Str s) {
    if (!a || s.len <= 0) return STR_EMPTY;
    u8 *out = arena_push_raw(a, u8, s.len + 1);
    isize w = 0;
    for (isize i = 0; i < s.len; ++i) {
        if (s.data[i] == '\\' && i + 1 < s.len) {
            u8 nx = s.data[++i];
            out[w++] = (nx == 'n') ? '\n' : ((nx == 'r') ? '\r' : ((nx == 't') ? '\t' : nx));
        } else out[w++] = s.data[i];
    }
    out[w] = 0;
    return str_make(out, w);
}
static void nsql_escape_line(NoteExpBuf *b, Str s) {
    for (isize i = 0; i < s.len; ++i) {
        u8 ch = s.data[i];
        if (ch == '\\' || ch == '\n' || ch == '\r' || ch == '\t') {
            note_exp_buf_char(b, '\\');
            note_exp_buf_char(b, (ch == '\n') ? 'n' : ((ch == '\r') ? 'r' : ((ch == '\t') ? 't' : '\\')));
        } else note_exp_buf_char(b, ch);
    }
}
static void nsql_sql_quoted(NoteExpBuf *b, Str s, u8 qch) {
    note_exp_buf_char(b, qch);
    for (isize i = 0; i < s.len; ++i) {
        if (s.data[i] == qch) note_exp_buf_char(b, qch);
        note_exp_buf_char(b, s.data[i]);
    }
    note_exp_buf_char(b, qch);
}
static void nsql_unesc_copy(char *dst, isize cap, Arena *a, Str s) {
    ArenaTemp t = arena_temp_begin(a);
    cstr_copy(dst, cap, nsql_unescape(a, s));
    arena_temp_end(t);
}
static b32 nsql_plugin_call(NoteApp *app, Str op, Str payload, Arena *out_a, Str *out_reply, char *err, isize err_cap) {
    if (out_reply) *out_reply = STR_EMPTY;
    if (err && err_cap > 0) err[0] = 0;
    NotePluginMgr *m = app ? nplg_ensure_mgr(app) : 0;
    if (!m) return 0;
    if (!nplg_find_slot(m, STR("sqlite"))) {
        ArenaTemp sc = nplg_scratch(out_a);
        char *ed = arena_push(sc.arena, char, PATH_CAP), *cand = arena_push(sc.arena, char, PATH_CAP);
        nplg_get_exe_dir(ed, PATH_CAP);
        static const char *const kRel[NSQL_CAND_PATH_COUNT] = { "notedesk-sqlite" NPLG_LIB_EXT, "plugins" NPLG_PATH_SEP "notedesk-sqlite" NPLG_LIB_EXT, "bin" NPLG_PATH_SEP "notedesk-sqlite" NPLG_LIB_EXT, "build" NPLG_PATH_SEP "notedesk-sqlite" NPLG_LIB_EXT, "build" NPLG_PATH_SEP "plugins" NPLG_PATH_SEP "notedesk-sqlite" NPLG_LIB_EXT };
        for (i32 ci = 0; ci < NSQL_CAND_PATH_COUNT; ++ci) {
            if (ci < NSQL_CAND_BIN && !ed[0]) continue;
            if (ci < NSQL_CAND_BIN) cstr_fmt(cand, PATH_CAP, "%s" NPLG_PATH_SEP "%s", ed, kRel[ci]);
            else cstr_copy_cstr(cand, PATH_CAP, kRel[ci]);
            i64 sz = 0;
            b32 is_dir = 0;
            if (os_fs_stat(cand, &sz, 0, &is_dir) && !is_dir && sz > 0) {
                (void)nplg_upsert_slot(m, STR("sqlite"), cand, NPLG_RT_NATIVE, 1, NPLG_DEF_FUEL_LIMIT, 1, 0, out_a);
                break;
            }
        }
        scratch_end(sc);
    }
    return note_plugins_call(app, STR("sqlite"), op, payload, out_a, out_reply, err, err_cap);
}
/* ---- Schema & Query Result Parsers ---- */
static i32 nsql_split_tabs(Str line, Str *out, i32 max_n) {
    i32 n = 0;
    for (Str rem = line; n < max_n;) {
        Cut c = str_cut(rem, '\t');
        out[n++] = c.head;
        if (!c.ok) break;
        rem = c.tail;
    }
    return n;
}
static void nsql_parse_cols_spec(SqlBtObject *obj, Str spec) {
    obj->col_count = 0;
    for (Str rem = spec; rem.len > 0 && obj->col_count < SQLBT_MAX_COLS;) {
        Cut cc = str_cut(rem, ',');
        rem = cc.ok ? cc.tail : STR_EMPTY;
        if (cc.head.len <= 0) continue;
        isize colon = IDX_NONE;
        for (isize i = cc.head.len - 1; i >= 0 && colon < 0; --i) if (cc.head.data[i] == ':') colon = i;
        i32 ci = obj->col_count++;
        cstr_copy(obj->col_names[ci], SQLBT_COL_NAME_CAP, (colon > 0) ? str_slice(cc.head, 0, colon) : cc.head);
        obj->col_pk[ci] = (colon > 0 && colon + 1 < cc.head.len && cc.head.data[colon + 1] == '1') ? 1u : 0u;
    }
}
static void nsql_pick_default_obj(NoteSqliteState *sv, const char *prev) {
    if (sv->state_restored && sql_obj_h_is_valid(sv->sel_obj) && sv->obj_count > 0) {
        sv->sel_obj = sql_obj_h_from_idx0(i32_clamp(0, sql_obj_h_to_idx0(sv->sel_obj), sv->obj_count - 1));
        return;
    }
    sv->sel_obj = (sv->obj_count > 0) ? sql_obj_h_from_idx0(0) : sql_obj_h_nil();
    for (i32 pass = 0; pass <= 2; ++pass) {
        for (i32 i = 0; i < sv->obj_count; ++i) {
            b32 m = (pass == 0) ? (prev && prev[0] && cstr_eq(sv->objs[i].name, prev)) : cstr_eq(sv->objs[i].type, (pass == 1) ? "table" : "view");
            if (m) {
                sv->sel_obj = sql_obj_h_from_idx0(i);
                return;
            }
        }
    }
}
static b32 nsql_load_schema(NoteApp *app, NoteSqliteState *sv) {
    if (!sv) return 0;
    char prev[SQLBT_NAME_CAP] = {0};
    if (sql_obj_h_is_valid(sv->sel_obj) && (i32)sv->sel_obj.v - 1 < sv->obj_count) cstr_copy_cstr(prev, SQLBT_NAME_CAP, sv->objs[sv->sel_obj.v - 1].name);
    if (app && sv->db_path[0]) {
        ArenaTemp sc = scratch_begin(0, 0);
        Str reply = STR_EMPTY;
        b32 ok = nsql_plugin_call(app, STR("schema"), str_from_cstr(sv->db_path), sc.arena, &reply, arena_push(sc.arena, char, NSQL_ERR_CAP), NSQL_ERR_CAP);
        if (ok) {
            sv->obj_count = sv->is_readonly = 0;
            sv->live_plugin = sv->plugin_checked = 1;
            for (Str rem = reply; rem.len > 0 && sv->obj_count < SQLBT_MAX_OBJS;) {
                Cut lc = str_cut(rem, '\n');
                Str ln = nsql_strip_cr(lc.head), f[NSQL_SCHEMA_FIELDS_N];
                rem = lc.ok ? lc.tail : STR_EMPTY;
                i32 nf = (ln.len > 0) ? nsql_split_tabs(ln, f, NSQL_SCHEMA_FIELDS_N) : 0;
                if (nf < NSQL_SCHEMA_F_DDL || !str_eq(f[0], STR("OBJ"))) continue;
                SqlBtObject *d = &sv->objs[sv->obj_count++];
                mem_zero(d, sizeof(*d));
                nsql_unesc_copy(d->type, SQLBT_TYPE_CAP, sc.arena, f[NSQL_SCHEMA_F_TYPE]);
                nsql_unesc_copy(d->name, SQLBT_NAME_CAP, sc.arena, f[NSQL_SCHEMA_F_NAME]);
                nsql_unesc_copy(d->tbl_name, SQLBT_NAME_CAP, sc.arena, f[NSQL_SCHEMA_F_TBL]);
                i64 ro = 0;
                (void)str_parse_i64(f[NSQL_SCHEMA_F_ROWS], &d->est_rows);
                if (str_parse_i64(f[NSQL_SCHEMA_F_RO], &ro) && ro != 0) sv->is_readonly = 1;
                nsql_parse_cols_spec(d, f[NSQL_SCHEMA_F_COLS]);
                if (nf >= NSQL_SCHEMA_FIELDS_N) nsql_unesc_copy(d->ddl, SQLBT_DDL_CAP, sc.arena, f[NSQL_SCHEMA_F_DDL]);
            }
            nsql_pick_default_obj(sv, prev);
        }
        scratch_end(sc);
        if (ok) return 1;
    }
    sv->plugin_checked = (app != 0) ? 1 : sv->plugin_checked;
    u8 *buf = 0;
    isize len = 0;
    if (!sv->bt_open && sv->db_path[0] && os_fs_read_file(sv->db_path, NSQL_MAX_IMPORT_BYTES, &buf, &len) && buf && len > 0 && sqlbt_open(&sv->bt_db, buf, len)) {
        sv->bt_bytes = buf;
        sv->bt_len = len;
        sv->bt_open = 1;
    } else os_mem_free(buf);
    if (!sv->bt_open) return 0;
    sv->obj_count = i32_min(sv->bt_db.obj_count, SQLBT_MAX_OBJS);
    if (sv->obj_count > 0) mem_copy(sv->objs, sv->bt_db.objs, (usize)sv->obj_count * sizeof(SqlBtObject));
    sv->live_plugin = 0;
    sv->is_readonly = 1;
    nsql_pick_default_obj(sv, prev);
    return 1;
}
static void nsql_reset_grid_pos(NoteSqliteState *sv) {
    sv->grid.scroll_row = sv->grid.cur_row = sv->grid.sel_row = 0;
    sv->grid.editing = sv->grid.col_width_count = sv->cols_user_resized = sv->last_grid_w = 0;
    sv->last_scale = 0.0f;
}
static void nsql_restore_grid_pos(NoteSqliteState *sv, i64 sr, i64 cr, i32 sx, i32 cc) {
    i64 max_r = i64_max(0, sv->res.row_count - 1);
    i32 max_c = i32_max(0, sv->res.col_count - 1);
    sv->grid.scroll_row = i64_clamp(0, sr, max_r);
    sv->grid.cur_row = sv->grid.sel_row = i64_clamp(0, cr, max_r);
    sv->grid.scroll_x = i32_max(0, sx);
    sv->grid.cur_col = sv->grid.sel_col = i32_clamp(0, cc, max_c);
}
#define NSQL_HAS_TSV_TYPES 1
typedef b32 (*NsqlTsvMetaFn)(void *ctx, i32 rc, i64 rr, const Str *mf, i32 nf, i32 *out_mc, i64 *out_mr);
typedef void (*NsqlTsvFieldFn)(void *ctx, b32 is_col, i64 row_idx, i32 col_idx, Str val, b32 is_null);
static b32 nsql_parse_tsv_reply(Str reply, void *ctx, NsqlTsvMetaFn on_meta, NsqlTsvFieldFn on_field, i64 *out_rows);
typedef struct { NoteSqliteState *sv; const SqlBtObject *obj; b32 strip_rid; } NsqlQuerySink;
static b32 nsql_qs_meta(void *ctx, i32 rc, i64 rr, const Str *mf, i32 nf, i32 *out_mc, i64 *out_mr) {
    NsqlQuerySink *q = (NsqlQuerySink *)ctx;
    NoteSqliteState *sv = q->sv;
    Arena *ra = &sv->row_arena;
    if (nf >= NSQL_META_REQ_N) {
        (void)str_parse_i64(mf[NSQL_META_F_CHANGES], &sv->last_changes);
        (void)str_parse_i64(mf[NSQL_META_F_ELAPSED], &sv->elapsed_ms_x100);
    }
    *out_mc = i32_clamp(0, rc, WGRID_MAX_COLS + 1);
    *out_mr = i64_clamp(0, rr, (i64)NSQL_MAX_ROWS);
    sv->has_hidden_rowid = (q->strip_rid && *out_mc > 1) ? 1 : 0;
    i32 nc = sv->res.col_count = i32_clamp(0, *out_mc - (sv->has_hidden_rowid ? 1 : 0), WGRID_MAX_COLS);
    isize tot = (*out_mr > 0 && nc > 0) ? ((isize)(*out_mr) * (isize)nc) : 0;
    sv->res.col_names = (nc > 0) ? arena_push(ra, Str, nc) : 0;
    sv->res.col_pk = (nc > 0) ? arena_push(ra, u8, nc) : 0;
    sv->res.rowids = (*out_mr > 0 && sv->has_hidden_rowid) ? arena_push(ra, i64, *out_mr) : 0;
    sv->res.cells = (tot > 0) ? arena_push(ra, Str, tot) : 0;
    sv->res.cell_null = (tot > 0) ? arena_push(ra, u8, tot) : 0;
    return 1;
}
static void nsql_qs_field(void *ctx, b32 is_c, i64 r_idx, i32 sc, Str val, b32 is_n) {
    NsqlQuerySink *q = (NsqlQuerySink *)ctx;
    NoteSqliteState *sv = q->sv;
    Arena *ra = &sv->row_arena;
    i32 dc = sc - (sv->has_hidden_rowid ? 1 : 0);
    if (is_c && dc >= 0 && dc < sv->res.col_count) {
        sv->res.col_names[dc] = nsql_unescape(ra, val);
        for (i32 k = 0; q->obj && k < q->obj->col_count; ++k) if (str_eq_cstr(sv->res.col_names[dc], q->obj->col_names[k])) sv->res.col_pk[dc] = q->obj->col_pk[k];
    } else if (!is_c && sv->has_hidden_rowid && sc == 0 && sv->res.rowids) (void)str_parse_i64(val, &sv->res.rowids[r_idx]);
    else if (!is_c && dc >= 0 && dc < sv->res.col_count && sv->res.cells) {
        isize idx = (isize)r_idx * (isize)sv->res.col_count + (isize)dc;
        sv->res.cell_null[idx] = is_n ? 1u : 0u;
        sv->res.cells[idx] = is_n ? STR_EMPTY : nsql_unescape(ra, val);
    }
}
static b32 nsql_parse_query_reply(NoteSqliteState *sv, Str reply, b32 strip_rid, const SqlBtObject *obj) {
    if (sv->row_arena_init) arena_reset(&sv->row_arena);
    mem_zero(&sv->res, sizeof(sv->res));
    sv->last_changes = sv->elapsed_ms_x100 = 0;
    sv->has_hidden_rowid = 0;
    NsqlQuerySink sink = { sv, obj, strip_rid };
    return nsql_parse_tsv_reply(reply, &sink, nsql_qs_meta, nsql_qs_field, &sv->res.row_count);
}
static b32 nsql_exec_query_plugin(NoteApp *app, NoteSqliteState *sv, Str sql, b32 strip_rid, const SqlBtObject *obj, char *err, isize err_cap) {
    ArenaTemp sc = scratch_begin(0, 0);
    NoteExpBuf pay = {0};
    note_exp_buf_fmt(&pay, "%s\n%d\n", sv->db_path, NSQL_MAX_ROWS);
    note_exp_buf_put(&pay, sql.data, sql.len);
    Str reply = STR_EMPTY;
    b32 ok = !pay.oom && nsql_plugin_call(app, STR("query"), str_make(pay.data, pay.len), sc.arena, &reply, err, err_cap);
    note_exp_buf_free(&pay);
    if (ok) ok = nsql_parse_query_reply(sv, reply, strip_rid, obj);
    scratch_end(sc);
    return ok;
}
static void nsql_fmt_timing(NoteSqliteState *sv, b32 show_changes) {
    i64 n = show_changes ? sv->last_changes : sv->res.row_count;
    const char *unit = show_changes ? ((n == 1) ? "change" : "changes") : ((n == 1) ? "row" : "rows");
    cstr_fmt(sv->info_msg, NSQL_INFO_CAP, "%lld.%02lld ms \xC2\xB7 %lld %s",
             sv->elapsed_ms_x100 / NSQL_MS_DIV, sv->elapsed_ms_x100 % NSQL_MS_DIV, n, unit);
}
static b32 nsql_load_table(NoteApp *app, NoteSqliteState *sv) {
    if (!sv) return 0;
    b32 keep_pos = sv->state_restored ? 1 : 0;
    i64 keep_sr = sv->grid.scroll_row, keep_cr = sv->grid.cur_row;
    i32 keep_sx = sv->grid.scroll_x, keep_cc = sv->grid.cur_col;
    sv->state_restored = 0;
    nsql_clear_pending(sv);
    if (sv->row_arena_init) arena_reset(&sv->row_arena);
    mem_zero(&sv->res, sizeof(sv->res));
    nsql_reset_grid_pos(sv);
    sv->err_msg[0] = sv->info_msg[0] = 0;
    sv->is_custom_query = sv->has_hidden_rowid = 0;
    if (!sql_obj_h_is_valid(sv->sel_obj) || (i32)sv->sel_obj.v - 1 >= sv->obj_count) return 0;
    const SqlBtObject *obj = &sv->objs[sv->sel_obj.v - 1];
    b32 is_tbl = cstr_eq(obj->type, "table");
    if (!is_tbl && !cstr_eq(obj->type, "view")) {
        sv->show_ddl = 1;
        return 1;
    }
    Str filt = str_trim(textbox_str(&sv->filter_box));
    sv->filter_hash = hash64_str(filt);
    if (sv->live_plugin && app) {
        b32 has_pk = 0;
        for (i32 c = 0; c < obj->col_count; ++c) has_pk |= obj->col_pk[c] ? 1 : 0;
        for (i32 att = 0; att < 2; ++att) {
            b32 wr = (att == 0 && is_tbl && !has_pk) ? 1 : 0;
            NoteExpBuf q = {0};
            note_exp_buf_cstr(&q, wr ? "SELECT rowid AS _nd_rowid_, * FROM " : "SELECT * FROM ");
            nsql_sql_quoted(&q, str_from_cstr(obj->name), '"');
            if (filt.len > 0 && obj->col_count > 0) {
                note_exp_buf_cstr(&q, " WHERE (");
                for (i32 c = 0; c < obj->col_count; ++c) {
                    note_exp_buf_cstr(&q, (c > 0) ? " OR CAST(" : "CAST(");
                    nsql_sql_quoted(&q, str_from_cstr(obj->col_names[c]), '"');
                    note_exp_buf_cstr(&q, " AS TEXT) LIKE '%' || ");
                    nsql_sql_quoted(&q, filt, '\'');
                    note_exp_buf_cstr(&q, " || '%'");
                }
                note_exp_buf_char(&q, ')');
            }
            if (sv->grid.sort_col >= 0 && sv->grid.sort_col < obj->col_count) {
                note_exp_buf_cstr(&q, " ORDER BY ");
                nsql_sql_quoted(&q, str_from_cstr(obj->col_names[sv->grid.sort_col]), '"');
                note_exp_buf_cstr(&q, sv->grid.sort_desc ? " DESC" : " ASC");
            }
            b32 ok = !q.oom && nsql_exec_query_plugin(app, sv, str_make(q.data, q.len), wr, obj, sv->err_msg, NSQL_ERR_CAP);
            note_exp_buf_free(&q);
            if (ok) {
                sv->err_msg[0] = 0;
                nsql_fmt_timing(sv, 0);
                if (keep_pos) nsql_restore_grid_pos(sv, keep_sr, keep_cr, keep_sx, keep_cc);
                return 1;
            }
            if (!wr) break;
        }
    }
    for (i32 b = 0; sv->bt_open && b < sv->bt_db.obj_count; ++b) {
        if (!cstr_eq(obj->name, sv->bt_db.objs[b].name) || !cstr_eq(obj->type, sv->bt_db.objs[b].type)) continue;
        if (sqlbt_read_table(&sv->bt_db, b, &sv->row_arena, NSQL_MAX_ROWS, filt, sv->grid.sort_col, sv->grid.sort_desc, &sv->res)) {
            sv->res.col_count = i32_clamp(0, sv->res.col_count, WGRID_MAX_COLS);
            sv->has_hidden_rowid = (sv->res.rowids != 0) ? 1 : 0;
            sv->err_msg[0] = 0;
            cstr_fmt(sv->info_msg, NSQL_INFO_CAP, "%lld %s (Read-Only)", sv->res.row_count, (sv->res.row_count == 1) ? "row" : "rows");
            if (keep_pos) nsql_restore_grid_pos(sv, keep_sr, keep_cr, keep_sx, keep_cc);
            return 1;
        }
        break;
    }
    return 0;
}
static void nsql_run_sql(NoteApp *app, NoteSqliteState *sv) {
    Str sql = (app && sv) ? str_trim(textbox_str(&sv->sql_box)) : STR_EMPTY;
    if (sql.len <= 0) return;
    nsql_eval_push_history(sv, sql);
    sv->err_msg[0] = 0;
    if (!sv->live_plugin || !nsql_exec_query_plugin(app, sv, sql, 0, 0, sv->err_msg, NSQL_ERR_CAP)) {
        if (!sv->err_msg[0]) cstr_copy_cstr(sv->err_msg, NSQL_ERR_CAP, sv->live_plugin ? "SQL query failed" : "Full SQL queries require the SQLite plugin (Read-Only)");
        return;
    }
    sv->show_ddl = 0;
    sv->is_custom_query = 1;
    nsql_reset_grid_pos(sv);
    nsql_fmt_timing(sv, sv->res.col_count <= 0);
    if (sv->res.col_count <= 0) (void)nsql_load_schema(app, sv);
}
/* ---- TablePlus Safe Mode: Staging, Commit, Rollback & CSV Export ---- */
static b32 nsql_can_edit_table(const NoteSqliteState *sv) {
    return (sv && sv->live_plugin && !sv->is_readonly && !sv->is_custom_query &&
            sql_obj_h_is_valid(sv->sel_obj) && (i32)sv->sel_obj.v - 1 < sv->obj_count && cstr_eq(sv->objs[sv->sel_obj.v - 1].type, "table")) ? 1 : 0;
}
static void nsql_append_row_where(const NoteSqliteState *sv, i64 row, NoteExpBuf *out) {
    if (sv->has_hidden_rowid && sv->res.rowids && row >= 0 && row < sv->res.row_count) {
        note_exp_buf_fmt(out, " WHERE rowid = %lld", sv->res.rowids[row]);
        return;
    }
    b32 has_pk = 0, first = 1;
    for (i32 c = 0; c < sv->res.col_count; ++c) has_pk |= (sv->res.col_pk && sv->res.col_pk[c]) ? 1 : 0;
    note_exp_buf_cstr(out, " WHERE ");
    for (i32 c = 0; c < sv->res.col_count; ++c) {
        if (has_pk && (!sv->res.col_pk || !sv->res.col_pk[c])) continue;
        if (!first) note_exp_buf_cstr(out, " AND ");
        first = 0;
        nsql_sql_quoted(out, sv->res.col_names[c], '"');
        isize idx = (isize)row * (isize)sv->res.col_count + (isize)c;
        b32 is_n = (sv->res.cell_null && sv->res.cell_null[idx]) ? 1 : 0;
        Str val = (!is_n && sv->res.cells) ? sv->res.cells[idx] : STR_EMPTY;
        for (i32 i = 0; i < sv->pending_count; ++i) {
            if (sv->pending[i].op == NSQL_OP_UPDATE && sv->pending[i].row_idx == row && sv->pending[i].col_idx == c) {
                is_n = sv->pending[i].is_null;
                val = is_n ? STR_EMPTY : str_from_cstr(sv->pending[i].new_val);
            }
        }
        note_exp_buf_cstr(out, is_n ? " IS NULL" : " = ");
        if (!is_n) nsql_sql_quoted(out, val, '\'');
    }
}
static b32 nsql_stage_stmt(NoteSqliteState *sv, u8 op, i64 row, i32 col, b32 is_null, Str new_val, NoteExpBuf *q) {
    char *sql_s = !q->oom ? nsql_strdup_heap(str_make(q->data, q->len)) : 0;
    char *val_s = (op == NSQL_OP_UPDATE && sql_s) ? nsql_strdup_heap(is_null ? STR_EMPTY : new_val) : 0;
    note_exp_buf_free(q);
    b32 ok_a = (sql_s && (op != NSQL_OP_UPDATE || val_s)) ? 1 : 0;
    for (i32 i = 0; ok_a && op == NSQL_OP_UPDATE && i < sv->pending_count; ++i) {
        if (sv->pending[i].op == NSQL_OP_UPDATE && sv->pending[i].row_idx == row && sv->pending[i].col_idx == col) {
            os_mem_free(sv->pending[i].sql);
            os_mem_free(sv->pending[i].new_val);
            sv->pending[i] = (NoteSqlitePending){ op, row, sv->pending[i].rowid, col, is_null, sql_s, val_s };
            return 1;
        }
    }
    if (ok_a && sv->pending_count >= sv->pending_cap) {
        i32 ncap = (sv->pending_cap > 0) ? (sv->pending_cap * 2) : NSQL_PENDING_INIT_CAP;
        NoteSqlitePending *np = (NoteSqlitePending *)os_mem_realloc(sv->pending, (usize)ncap * sizeof(*np));
        if (np) sv->pending = np;
        if (np) sv->pending_cap = ncap;
    }
    if (!ok_a || sv->pending_count >= sv->pending_cap) {
        os_mem_free(sql_s);
        os_mem_free(val_s);
        return 0;
    }
    i64 rid = (sv->res.rowids && row >= 0 && row < sv->res.row_count) ? sv->res.rowids[row] : 0;
    sv->pending[sv->pending_count++] = (NoteSqlitePending){ op, row, rid, col, is_null, sql_s, val_s };
    return 1;
}
static b32 nsql_stage_update(NoteSqliteState *sv, i64 row, i32 col, Str new_val) {
    if (!nsql_can_edit_table(sv) || row < 0 || row >= sv->res.row_count || col < 0 || col >= sv->res.col_count) return 0;
    b32 is_null = str_eq(new_val, STR("\\N")) ? 1 : 0;
    NoteExpBuf q = {0};
    note_exp_buf_cstr(&q, "UPDATE ");
    nsql_sql_quoted(&q, str_from_cstr(sv->objs[sv->sel_obj.v - 1].name), '"');
    note_exp_buf_cstr(&q, " SET ");
    nsql_sql_quoted(&q, sv->res.col_names[col], '"');
    note_exp_buf_cstr(&q, is_null ? " = NULL" : " = ");
    if (!is_null) nsql_sql_quoted(&q, new_val, '\'');
    nsql_append_row_where(sv, row, &q);
    return nsql_stage_stmt(sv, NSQL_OP_UPDATE, row, col, is_null, new_val, &q);
}
static void nsql_stage_row_op(NoteApp *app, NoteSqliteState *sv, b32 is_del) {
    if (!nsql_can_edit_table(sv) || (is_del && sv->res.row_count <= 0)) return;
    i64 row = is_del ? i64_clamp(0, sv->grid.cur_row, sv->res.row_count - 1) : IDX_NONE;
    for (i32 i = 0; is_del && i < sv->pending_count; ++i) if (sv->pending[i].op == NSQL_OP_DELETE && sv->pending[i].row_idx == row) return;
    const SqlBtObject *obj = &sv->objs[sv->sel_obj.v - 1];
    NoteExpBuf q = {0};
    note_exp_buf_cstr(&q, is_del ? "DELETE FROM " : "INSERT INTO ");
    nsql_sql_quoted(&q, str_from_cstr(obj->name), '"');
    if (is_del) nsql_append_row_where(sv, row, &q);
    else note_exp_buf_cstr(&q, " DEFAULT VALUES");
    if (nsql_stage_stmt(sv, is_del ? NSQL_OP_DELETE : NSQL_OP_INSERT, row, IDX_NONE, 0, STR_EMPTY, &q) && app) {
        if (is_del) note_app_set_status_fmt(app, "Staged DELETE row %lld (click Commit)", row + 1);
        else note_app_set_status_fmt(app, "Staged INSERT into %s (click Commit)", obj->name);
    }
}
static b32 nsql_commit_payload(NoteApp *app, NoteExpBuf *pay, Arena *a, Str *out_reply, char **out_err) {
    char *err = arena_push(a, char, NSQL_ERR_CAP);
    if (out_err) *out_err = err;
    b32 ok = !pay->oom && nsql_plugin_call(app, STR("commit"), str_make(pay->data, pay->len), a, out_reply, err, NSQL_ERR_CAP);
    return (note_exp_buf_free(pay), ok);
}
static b32 nsql_commit_pending(NoteApp *app, NoteSqliteState *sv, f64 now_sec) {
    if (!app || !sv || sv->pending_count <= 0 || !sv->live_plugin) return 0;
    ArenaTemp sc = scratch_begin(0, 0);
    NoteExpBuf pay = {0};
    note_exp_buf_cstr(&pay, sv->db_path);
    for (i32 i = 0; i < sv->pending_count; ++i) {
        note_exp_buf_char(&pay, '\n');
        nsql_escape_line(&pay, str_from_cstr(sv->pending[i].sql));
    }
    Str reply = STR_EMPTY;
    char *err = 0;
    b32 ok = nsql_commit_payload(app, &pay, sc.arena, &reply, &err);
    if (ok) {
        i64 changes = (i64)sv->pending_count, parsed = 0;
        if (str_starts_with(reply, STR("OK\t")) && str_parse_i64(str_trim(str_cut(str_slice(reply, (isize)sizeof("OK\t") - 1, reply.len), '\n').head), &parsed)) changes = parsed;
        nsql_clear_pending(sv);
        sv->err_msg[0] = 0;
        (void)nsql_load_schema(app, sv);
        sv->state_restored = 1;
        (void)nsql_load_table(app, sv);
        Str ts = str_fmt(sc.arena, "Committed %lld change%s", changes, changes == 1 ? "" : "s");
        note_app_set_status(app, (const char *)ts.data);
        note_app_show_save_toast(app, app->active_tab, (const char *)ts.data, now_sec);
    } else {
        cstr_copy_cstr(sv->err_msg, NSQL_ERR_CAP, err[0] ? err : "Commit failed");
        note_app_set_status_fmt(app, "SQLite commit failed: %s", sv->err_msg);
    }
    scratch_end(sc);
    return ok;
}
static Str nsql_effective_cell(const NoteSqliteState *sv, i64 row, i32 col, b32 *is_null, b32 *is_dirty) {
    *is_null = *is_dirty = 0;
    if (!sv || row < 0 || row >= sv->res.row_count || col < 0 || col >= sv->res.col_count) return STR_EMPTY;
    b32 row_del = 0;
    for (i32 i = 0; !sv->is_custom_query && i < sv->pending_count; ++i) {
        if (sv->pending[i].op == NSQL_OP_DELETE && sv->pending[i].row_idx == row) row_del = 1;
        if (sv->pending[i].op == NSQL_OP_UPDATE && sv->pending[i].row_idx == row && sv->pending[i].col_idx == col) {
            *is_null = sv->pending[i].is_null;
            *is_dirty = 1;
            return sv->pending[i].is_null ? STR_EMPTY : str_from_cstr(sv->pending[i].new_val);
        }
    }
    isize idx = (isize)row * (isize)sv->res.col_count + (isize)col;
    *is_null = (sv->res.cell_null && sv->res.cell_null[idx]) ? 1 : 0;
    *is_dirty = row_del;
    return (!*is_null && sv->res.cells) ? sv->res.cells[idx] : STR_EMPTY;
}
static void nsql_export_csv(NoteApp *app, NoteTab *tab, NoteSqliteState *sv, f64 now_sec) {
    if (!app || !tab || !sv || sv->res.col_count <= 0) return;
    ArenaTemp sc = scratch_begin(0, 0);
    char *tc = arena_push(sc.arena, char, NOTE_TITLE_CAP), *ex = arena_push(sc.arena, char, NOTE_TITLE_CAP), *out_p = arena_push(sc.arena, char, PATH_CAP);
    note_export_sanitize_stem((!sv->is_custom_query && sql_obj_h_is_valid(sv->sel_obj) && (i32)sv->sel_obj.v - 1 < sv->obj_count) ? sv->objs[sv->sel_obj.v - 1].name : "query", tc, NOTE_TITLE_CAP);
    cstr_fmt(ex, NOTE_TITLE_CAP, "_%s.csv", tc);
    b32 ok_p = note_export_build_path(app, tab, ex, out_p, PATH_CAP);
    NoteExpBuf csv = {0};
    for (i64 r = -1; ok_p && r < sv->res.row_count && !csv.oom; ++r) {
        for (i32 c = 0; c < sv->res.col_count && !csv.oom; ++c) {
            if (c > 0) note_exp_buf_char(&csv, ',');
            b32 is_n = 0, is_d = 0, q = 0;
            Str v = (r < 0) ? sv->res.col_names[c] : nsql_effective_cell(sv, r, c, &is_n, &is_d);
            for (isize k = 0; !is_n && k < v.len && !q; ++k) q = (v.data[k] == ',' || v.data[k] == '"' || v.data[k] == '\r' || v.data[k] == '\n');
            if (!is_n && v.len > 0 && q) nsql_sql_quoted(&csv, v, '"');
            else if (!is_n && v.len > 0) note_exp_buf_put(&csv, v.data, v.len);
        }
        note_exp_buf_cstr(&csv, "\r\n");
    }
    b32 wrote = (ok_p && !csv.oom && csv.data) ? os_fs_write_file_atomic(out_p, csv.data, csv.len) : 0;
    note_exp_buf_free(&csv);
    if (wrote) {
        note_app_set_status_fmt(app, "Exported %s", out_p);
        Str ts = str_fmt(sc.arena, "Exported %s", note_export_basename(out_p));
        note_app_show_save_toast(app, app->active_tab, (const char *)ts.data, now_sec);
    } else note_app_set_status_fmt(app, "Export CSV failed: %s", ok_p ? out_p : "invalid path");
    scratch_end(sc);
}
/* ---- WGridModel Bridge, Lazy Init & Codec Registration ---- */
static i64 nsql_gm_rows(void *ctx) { return ((const NoteSqliteGridCtx *)ctx)->sv->res.row_count; }
static i32 nsql_gm_cols(void *ctx) { return ((const NoteSqliteGridCtx *)ctx)->sv->res.col_count; }
static Str nsql_gm_cname(void *ctx, i32 col, Arena *a) {
    (void)a;
    return (((const NoteSqliteGridCtx *)ctx)->sv->res.col_names && col >= 0 && col < ((const NoteSqliteGridCtx *)ctx)->sv->res.col_count) ? ((const NoteSqliteGridCtx *)ctx)->sv->res.col_names[col] : STR_EMPTY;
}
static b32 nsql_gm_pk(void *ctx, i32 col) { return (((const NoteSqliteGridCtx *)ctx)->sv->res.col_pk && col >= 0 && col < ((const NoteSqliteGridCtx *)ctx)->sv->res.col_count && ((const NoteSqliteGridCtx *)ctx)->sv->res.col_pk[col]) ? 1 : 0; }
static Str nsql_gm_cell(void *ctx, i64 row, i32 col, Arena *a, b32 *is_n, b32 *is_d) {
    (void)a;
    return nsql_effective_cell(((const NoteSqliteGridCtx *)ctx)->sv, row, col, is_n, is_d);
}
static b32 nsql_gm_edit_ok(void *ctx, i64 row, i32 col) { return (nsql_can_edit_table(((const NoteSqliteGridCtx *)ctx)->sv) && !nsql_cell_is_blob(((const NoteSqliteGridCtx *)ctx)->sv, row, col)) ? 1 : 0; }
static b32 nsql_gm_commit(void *ctx, i64 row, i32 col, Str val) {
    NoteSqliteGridCtx *gc = (NoteSqliteGridCtx *)ctx;
    b32 ok = nsql_stage_update(gc->sv, row, col, val);
    if (ok && gc->app) note_app_set_status_fmt(gc->app, "Staged %d pending edit%s (click Commit)", gc->sv->pending_count, gc->sv->pending_count == 1 ? "" : "s");
    return ok;
}
static void nsql_gm_sort(void *ctx, i32 col, b32 desc) {
    NoteSqliteGridCtx *gc = (NoteSqliteGridCtx *)ctx;
    if (!gc->sv || gc->sv->is_custom_query) return;
    gc->sv->grid.sort_col = col;
    gc->sv->grid.sort_desc = desc ? 1 : 0;
    (void)nsql_load_table(gc->app, gc->sv);
}
static void nsql_gm_click(void *ctx, i64 row, i32 col, b32 rc) {
    NoteSqliteGridCtx *gc = (NoteSqliteGridCtx *)ctx;
    gc->sv->sub_focus = NSQL_FOCUS_GRID;
    if (gc->app) gc->app->focus = FOCUS_EDITOR;
    (void)nsql_blob_on_grid_click(gc->app, gc->sv, row, col, rc);
}
static WGridModel nsql_make_grid_model(NoteSqliteGridCtx *gc) {
    return (WGridModel){ gc, nsql_gm_rows, nsql_gm_cols, nsql_gm_cname, 0, nsql_gm_pk, nsql_gm_cell, nsql_gm_edit_ok, nsql_gm_commit, nsql_gm_sort, nsql_gm_click };
}
static NoteSqliteState *nsql_ensure_state(NoteApp *app, NoteTab *tab) {
    if (!tab) return 0;
    note_sqlite_adopt_tab(tab);
    NoteSqliteState *sv = (NoteSqliteState *)tab->sqlite_view;
    if (!sv) {
        sv = nsql_state_new(tab->path);
        tab->sqlite_view = sv;
        if (sv) (void)nsql_load_schema(app, sv);
        if (sv) (void)nsql_load_table(app, sv);
    } else if (!sv->plugin_checked && app && sv->db_path[0]) {
        if (nsql_load_schema(app, sv) && (sv->live_plugin || sv->state_restored)) (void)nsql_load_table(app, sv);
        else sv->state_restored = 0;
    } else if (sv->state_restored) {
        if (sql_obj_h_is_valid(sv->sel_obj) && sv->obj_count > 0) sv->sel_obj = sql_obj_h_from_idx0(i32_clamp(0, sql_obj_h_to_idx0(sv->sel_obj), sv->obj_count - 1));
        (void)nsql_load_table(app, sv);
    }
    return sv;
}
static b32 codec_sqlite_probe(const char *path, Str head_bytes) {
    (void)path;
    return sqlbt_probe_magic(head_bytes);
}
static b32 codec_sqlite_probe_meta(const char *path, Str head_bytes, NoteCodecMeta *out_meta) {
    (void)head_bytes;
    NoteCodecFileView fv;
    if (!path || !out_meta || !note_codec_read_bounded_preview_file(path, NSQL_MAX_IMPORT_BYTES, NSQL_PROBE_META_READ, &fv)) return 0;
    mem_zero(out_meta, sizeof(*out_meta));
    cstr_copy_cstr(out_meta->badge, CODEC_BADGE_CAP, "SQLITE");
    SqlBtDb db = {0};
    b32 ok = sqlbt_open(&db, fv.bytes.data, fv.bytes.len);
    if (ok) {
        i32 ntbl = 0, listed = 0;
        StrBuf sb = sb_from_buf(out_meta->preview, NOTE_PREVIEW_BUF_CAP);
        for (i32 i = 0; i < db.obj_count; ++i) ntbl += cstr_eq(db.objs[i].type, "table") ? 1 : 0;
        sb_fmt(&sb, "[SQLITE] %d table%s", ntbl, ntbl == 1 ? "" : "s");
        for (i32 i = 0; i < db.obj_count && listed < NSQL_PREVIEW_TBL_MAX; ++i) if (cstr_eq(db.objs[i].type, "table")) sb_fmt(&sb, "%s%s", (listed++ == 0) ? ": " : ", ", db.objs[i].name);
        if (ntbl > listed) sb_cstr(&sb, ", ...");
        out_meta->line_count = i64_max(1, (i64)db.obj_count);
        out_meta->line_approx = 1;
        sqlbt_free(&db);
    }
    note_codec_close_preview_file(&fv);
    return ok;
}
static b32 codec_sqlite_import(NoteCodecImportCtx *ctx) {
    if (!ctx || !ctx->scratch || !ctx->doc || !sqlbt_probe_magic(ctx->raw_bytes)) {
        if (ctx && ctx->err && ctx->err_cap > 0) cstr_copy_cstr(ctx->err, ctx->err_cap, "Invalid SQLite 3 database header");
        return 0;
    }
    NoteSqliteState *sv = nsql_state_new(ctx->path);
    u8 *copy = sv ? (u8 *)os_mem_alloc((usize)ctx->raw_bytes.len) : 0;
    if (!sv || !copy || !sqlbt_open(&sv->bt_db, (mem_copy(copy, ctx->raw_bytes.data, (usize)ctx->raw_bytes.len), copy), ctx->raw_bytes.len)) {
        os_mem_free(copy);
        nsql_state_free(sv);
        if (ctx->err && ctx->err_cap > 0) cstr_copy_cstr(ctx->err, ctx->err_cap, "Corrupt or unsupported SQLite 3 database");
        return 0;
    }
    sv->bt_bytes = copy;
    sv->bt_len = ctx->raw_bytes.len;
    sv->bt_open = 1;
    StrBuf sb = sb_from_buf(arena_push_raw(ctx->scratch, char, NSQL_SUMMARY_CAP), NSQL_SUMMARY_CAP);
    sb_fmt(&sb, "-- SQLite 3 Database: %s\n-- Pages: %u x %u bytes | Objects: %d\n\n",
           (ctx->path && ctx->path[0]) ? note_export_basename(ctx->path) : "database", sv->bt_db.page_count, sv->bt_db.page_size, sv->bt_db.obj_count);
    for (i32 i = 0; i < sv->bt_db.obj_count && sb.len + SQLBT_NAME_CAP < sb.cap; ++i) {
        const SqlBtObject *o = &sv->bt_db.objs[i];
        sb_fmt(&sb, "-- [%s] %s", o->type, o->name);
        if (cstr_eq(o->type, "table") && o->est_rows >= 0) sb_fmt(&sb, " (~%lld %s)", o->est_rows, (o->est_rows == 1) ? "row" : "rows");
        sb_fmt(&sb, "\n%s%s", o->ddl, o->ddl[0] ? ";\n\n" : "\n");
    }
    doc_set_text_mem(ctx->doc, str_make(sb.buf, sb.len));
    (void)nsql_load_schema(0, sv);
    (void)nsql_load_table(0, sv);
    if (ctx->assets && !*ctx->assets) *ctx->assets = (NoteAssetStore *)os_mem_calloc(1u, sizeof(NoteAssetStore));
    if (ctx->assets && *ctx->assets) {
        (*ctx->assets)->orig_pkg_meta = sv;
        (*ctx->assets)->free_pkg_meta = nsql_free_opaque;
    } else nsql_state_free(sv);
    ctx->out_lang = SYN_LANG_SQL;
    ctx->out_view = VIEW_SQLITE;
    return 1;
}
void note_codec_sqlite_register(void) {
    NoteFormatCodec c = { .id = CODEC_ID_SQLITE, .name = "SQLite Database", .short_name = "SQLITE", .default_ext = ".sqlite", .exts = ".sqlite|.sqlite3|.db",
                          .flags = CODEC_F_READ | CODEC_F_CONTAINER | CODEC_F_OPEN_WITH, .default_view = VIEW_SQLITE, .max_import_bytes = NSQL_MAX_IMPORT_BYTES,
                          .probe = codec_sqlite_probe, .probe_meta = codec_sqlite_probe_meta, .import_doc = codec_sqlite_import };
    (void)note_codec_register(&c);
}
/* ---- Workbench UI Components (0 verify-ui violations) ---- */
static NoteSqliteMetrics nsql_metrics(const NoteUi *ui) { return (NoteSqliteMetrics){ ui_font_px(ui->f.scale, ui->app->tw.font_ui_xs), ui_font_px(ui->f.scale, ui->app->tw.font_ui_sm), ui_sc(ui->f.scale, NSQL_PAD_DP, NSQL_PAD_MIN), ui_sc(ui->f.scale, NSQL_GAP_DP, NSQL_GAP_MIN), ui_sc(ui->f.scale, NSQL_HDR_H_DP, NSQL_HDR_MIN_H) }; }
static void nsql_draw_ell_text(SwCanvas *c, Rect r, i32 x_off, OS_FontStyle st, i32 fpx, Str txt, Color col) {
    if (r.w <= x_off || txt.len <= 0) return;
    char eb[NSQL_ERR_CAP];
    Str fit = ui_ellipsize_text(txt, st, fpx, i32_max(1, r.w - x_off), eb, (isize)sizeof(eb));
    canvas_push_clip(c, r);
    draw_text(c, st, fpx, r.x + x_off, r.y + (r.h - os_font_metrics(st, fpx).line_height) / 2, fit, col);
    canvas_pop_clip(c);
}
static Rect nsql_cut_hdr_row(SwCanvas *c, const ThemePalette *th, Rect *rem, i32 hdr_h, i32 pad) {
    Rect hdr = rect_cut_top(rem, i32_min(hdr_h, rem->h));
    draw_rect_fill(c, hdr, th->bar_bg);
    draw_rect_fill(c, rect_get_bottom(hdr, 1), th->bar_border);
    return rect_pad_xy(rect_make(hdr.x, hdr.y, hdr.w, i32_max(1, hdr.h - 1)), pad, 2);
}
static b32 g_nsql_tip_muted = 0;
static i32 g_nsql_tip_mx = 0, g_nsql_tip_my = 0;
static void nsql_set_tip(NoteApp *app, Str tip, Rect r, f64 now_sec) {
    if (g_nsql_tip_muted) return;
    app->anchors.hit_tooltip = 1;
    note_set_hover_tooltip(app, tip, r.x + r.w / 2, r.y + r.h, 1, now_sec);
}
static void nsql_tip_rect(NoteUi *ui, Rect r, Str tip) { if (ui->f.allow_input && ui->f.inp && tip.len > 0 && ui_region_contains(r, ui->f.inp->mouse_x, ui->f.inp->mouse_y)) nsql_set_tip(ui->app, tip, r, ui->now_sec); }
#define NSQL_HAS_BAR_BTN_TIP 1
static b32 nsql_bar_btn_ex(NoteUi *ui, Rect *row, i32 gap, i32 fpx, i32 bpad, Str lbl, b32 en, b32 act, b32 acc, const char *tip, b32 from_right) {
    i32 w = os_text_width(OS_FONT_BOLD, fpx, lbl) + (bpad > 0 ? bpad : ui_sc(ui->f.scale, NSQL_BTN_PAD_DP, NSQL_BTN_PAD_MIN));
    if (row->w < w) return 0;
    Rect r = from_right ? rect_cut_right(row, w) : rect_cut_left(row, w);
    if (row->w >= gap) (void)(from_right ? rect_cut_right(row, gap) : rect_cut_left(row, gap));
    UiBtnResult res = ui_button(&ui->f, r, lbl, fpx, en, act, acc, 0);
    if (res.hovered && tip && tip[0]) nsql_set_tip(ui->app, str_from_cstr(tip), r, ui->now_sec);
    if (res.clicked) *ui->f.needs_redraw = 1;
    return res.clicked;
}
static b32 nsql_bar_btn(NoteUi *ui, Rect *row, i32 gap, i32 fpx, Str lbl, b32 en, b32 act, b32 acc, const char *tip) { return nsql_bar_btn_ex(ui, row, gap, fpx, 0, lbl, en, act, acc, tip, 0); }
static void nsql_draw_focus_tb(NoteUi *ui, NoteSqliteState *sv, Rect r, TextBox *tb, Str ph, u8 fk, Str tip) {
    nsql_tip_rect(ui, r, tip);
    if (ui_textbox(&ui->f, r, tb, ph, sv->sub_focus == fk)) {
        sv->sub_focus = fk;
        ui->app->focus = FOCUS_EDITOR;
        ui->app->anchors.textbox_clicked = *ui->f.needs_redraw = 1;
    }
}
static void nsql_ext_draw_pending_controls(NoteUi *ui, NoteSqliteState *sv, Rect *row, const NoteSqliteMetrics *m);
static b32  nsql_ext_draw_trunc_pill(NoteUi *ui, const NoteSqliteState *sv, Rect *row, const NoteSqliteMetrics *m);
static b32 nsql_draw_top_bar(NoteUi *ui, NoteTab *tab, NoteSqliteState *sv, Rect bar_r, b32 wide, b32 can_side) {
    SwCanvas *c = ui->f.c;
    NoteSqliteMetrics m = nsql_metrics(ui);
    note_surface_begin(c, NOTE_WT_FORMAT_BAR, STR("sqlite_bar"), bar_r, UI_WF_NONE);
    Rect rem = bar_r, row = nsql_cut_hdr_row(c, ui->th, &rem, bar_r.h, m.pad);
    /* Right-anchored tools stay at fixed x across table/query/pending state transitions */
    if (nsql_bar_btn_ex(ui, &row, m.gap, m.f11, 0, wide ? STR("Export CSV") : STR("CSV"), sv->res.col_count > 0, 0, 0, "Export current table or query result to CSV", 1)) nsql_export_csv(ui->app, tab, sv, ui->now_sec);
    if (nsql_bar_btn_ex(ui, &row, m.gap, m.f11, 0, STR("SQL"), 1, sv->show_sql, 0, "Toggle SQL query & live expression console", 1)) {
        sv->show_sql = !sv->show_sql;
        sv->sub_focus = sv->show_sql ? NSQL_FOCUS_SQL : ((sv->sub_focus == NSQL_FOCUS_SQL) ? NSQL_FOCUS_GRID : sv->sub_focus);
    }
    if (nsql_bar_btn_ex(ui, &row, m.gap, m.f11, 0, STR("DDL"), sql_obj_h_is_valid(sv->sel_obj), sv->show_ddl, 0, "Toggle CREATE SQL schema definition view", 1)) sv->show_ddl = !sv->show_ddl;
    if (can_side) {
        b32 fit_full = (!sv->show_sidebar || row.w >= os_text_width(OS_FONT_BOLD, m.f11, STR("Schema")) + ui_sc(ui->f.scale, NSQL_BTN_PAD_DP, NSQL_BTN_PAD_MIN) + NSQL_FILTER_MIN_W + m.gap) ? 1 : 0;
        if (nsql_bar_btn_ex(ui, &row, m.gap, m.f11, fit_full ? 0 : NSQL_BTN_PAD_TIGHT, sv->show_sidebar ? (fit_full ? STR("Schema") : STR("Sch")) : STR(">>"), 1, sv->show_sidebar, 0, "Toggle schema sidebar", 0)) sv->show_sidebar = !sv->show_sidebar;
    }
    b32 live_rw = (sv->live_plugin && !sv->is_readonly) ? 1 : 0;
    Str mode_s = live_rw ? STR("[Safe Mode]") : STR("[Read-Only]");
    i32 mode_w = os_text_width(OS_FONT_BOLD, m.f11, mode_s) + m.pad, want_fw = i32_clamp(NSQL_FILTER_MIN_W, ui_sc(ui->f.scale, NSQL_FILTER_W_DP, NSQL_FILTER_MIN_W), NSQL_FILTER_MAX_W);
    if (row.w > mode_w + want_fw + m.gap * 2 + m.pad * NSQL_TBL_MAX_DIV) {
        Rect mr = rect_cut_left(&row, mode_w);
        nsql_draw_ell_text(c, mr, 0, OS_FONT_BOLD, m.f11, mode_s, live_rw ? ui->th->success_fg : ui->th->muted_text);
        nsql_tip_rect(ui, mr, live_rw ? STR("Safe Mode: edits are staged until Commit") : STR("Read-Only mode (B-tree fallback or read-only database)"));
    }
    Str tbl_s = str_from_cstr(sv->is_custom_query ? "Query" : ((sql_obj_h_is_valid(sv->sel_obj) && (i32)sv->sel_obj.v - 1 < sv->obj_count) ? sv->objs[sv->sel_obj.v - 1].name : "No table"));
    i32 tbl_w = i32_min(os_text_width(OS_FONT_BOLD, m.f12, tbl_s) + m.pad, row.w / NSQL_TBL_MAX_DIV), fw = i32_min(want_fw, row.w - m.gap);
    if (tbl_w > m.pad * 2) nsql_draw_ell_text(c, rect_cut_left(&row, tbl_w), 0, OS_FONT_BOLD, m.f12, tbl_s, ui->th->text);
    fw = i32_min(want_fw, row.w - m.gap);
    if (fw >= NSQL_FILTER_MIN_W) {
        nsql_draw_focus_tb(ui, sv, rect_cut_left(&row, fw), &sv->filter_box, STR("Filter rows\xE2\x80\xA6"), NSQL_FOCUS_FILTER, STR("Filter rows across all columns"));
        (void)rect_cut_left(&row, m.gap);
    }
    if (nsql_bar_btn(ui, &row, m.gap, m.f11, STR("Refresh"), 1, 0, 0, "Reload schema and table rows from disk") && (nsql_load_schema(ui->app, sv) || 1)) (void)nsql_load_table(ui->app, sv);
    if (nsql_can_edit_table(sv) && nsql_bar_btn(ui, &row, m.gap, m.f11, STR("+ Row"), 1, 0, 0, "Stage inserting a new row (click Commit to save)")) nsql_stage_row_op(ui->app, sv, 0);
    if (nsql_can_edit_table(sv) && nsql_bar_btn(ui, &row, m.gap, m.f11, STR("Del Row"), sv->res.row_count > 0, 0, 0, "Stage deleting the selected row")) nsql_stage_row_op(ui->app, sv, 1);
    nsql_ext_draw_pending_controls(ui, sv, &row, &m);
    if (nsql_cell_is_blob(sv, sv->grid.cur_row, sv->grid.cur_col) && nsql_bar_btn(ui, &row, m.gap, m.f11, STR("Open BLOB"), 1, 0, 1, "Inspect or edit active BLOB cell in a new tab")) (void)nsql_open_active_blob(ui->app, sv, sv->grid.cur_row, sv->grid.cur_col);
    b32 trunc_shown = nsql_ext_draw_trunc_pill(ui, sv, &row, &m);
    note_surface_end(c);
    return trunc_shown;
}
static void nsql_draw_sidebar(NoteUi *ui, NoteSqliteState *sv, Rect side_r) {
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    NoteSqliteMetrics m = nsql_metrics(ui);
    i32 row_h = ui_sc(ui->f.scale, NSQL_ROW_H_DP, NSQL_ROW_MIN_H), rcount = 0;
    note_surface_begin(c, NOTE_WT_OUTLINE, STR("sqlite_schema"), side_r, UI_WF_NONE);
    draw_rect_fill(c, side_r, ui->th->bar_bg);
    Rect body = side_r;
    nsql_draw_ell_text(c, nsql_cut_hdr_row(c, ui->th, &body, m.hdr_h, m.pad), 0, OS_FONT_BOLD, m.f12, str_fmt(&app->frame, "Schema (%d)", sv->obj_count), ui->th->text);
    static const struct { const char *t, *l, *g; } kG[NSQL_OBJ_GRP_COUNT] = { { "table", "Tables", "" }, { "view", "Views", "view" }, { "index", "Indexes", "idx" }, { "trigger", "Triggers", "trg" } };
    NoteSqliteSideRow *rows = arena_push(&app->frame, NoteSqliteSideRow, SQLBT_MAX_OBJS + NSQL_OBJ_GRP_COUNT);
    for (i32 g = 0; g < NSQL_OBJ_GRP_COUNT; ++g) {
        i32 hdr_i = rcount;
        for (i32 i = 0; i < sv->obj_count; ++i) {
            if (!cstr_eq(sv->objs[i].type, kG[g].t)) continue;
            if (rcount == hdr_i) rows[rcount++] = (NoteSqliteSideRow){ 1, IDX_NONE, kG[g].l };
            rows[rcount++] = (NoteSqliteSideRow){ 0, i, kG[g].g };
        }
    }
    f32 ch = (f32)(rcount * row_h), max_s = f32_max(0.0f, ch - (f32)body.h);
    (void)ui_scroll_wheel_step(&sv->sidebar_scroll, ui->f.inp, body, max_s, (f32)(row_h * NSQL_WHEEL_ROWS), note_effective_scroll_speed(app), ui->f.dt, app->scroll_smooth, ui->f.allow_input, &app->animating, ui->f.needs_redraw);
    Rect list_r = body;
    if (max_s > 1.0f) ui_scrollbar(&ui->f, rect_cut_right(&list_r, ui_sc(ui->f.scale, app->tw.sbar_w, NSQL_SB_MIN_W)), ch, (f32)list_r.h, &sv->sidebar_scroll);
    else sv->sidebar_scroll.dragging_bar = 0;
    if (rcount <= 0) nsql_draw_ell_text(c, list_r, m.pad, OS_FONT_REGULAR, m.f11, STR("No schema objects"), ui->th->muted_text);
    i32 spx = (i32)(sv->sidebar_scroll.cur_y + 0.5f), clicked = IDX_NONE;
    canvas_push_clip(c, list_r);
    for (i32 i = i32_max(0, spx / i32_max(1, row_h)); i < i32_min(rcount, (spx + list_r.h) / i32_max(1, row_h) + 2); ++i) {
        Rect rr = rect_make(list_r.x, list_r.y + i * row_h - spx, list_r.w, row_h);
        if (rr.y + rr.h <= list_r.y || rr.y >= list_r.y + list_r.h) continue;
        if (rows[i].is_hdr) nsql_draw_ell_text(c, rr, m.pad, OS_FONT_BOLD, m.f11, str_from_cstr(rows[i].hdr_label), ui->th->muted_text);
        else {
            const SqlBtObject *o = &sv->objs[rows[i].obj_idx];
            b32 is_sel = (rows[i].obj_idx == sql_obj_h_to_idx0(sv->sel_obj) && !sv->is_custom_query) ? 1 : 0;
            Str bdg = (cstr_eq(o->type, "table") && o->est_rows >= 0) ? str_fmt(&app->frame, "%lld", o->est_rows) : str_from_cstr(rows[i].hdr_label);
            char eb[SQLBT_NAME_CAP];
            Str fit = ui_ellipsize_text(str_from_cstr(o->name), is_sel ? OS_FONT_BOLD : OS_FONT_REGULAR, m.f11, i32_max(1, rr.w - m.pad * 2 - (bdg.len > 0 ? os_text_width(OS_FONT_REGULAR, m.f11, bdg) + m.pad : 0)), eb, (isize)sizeof(eb));
            UiBtnResult rres = ui_list_row(&ui->f, rr, fit, bdg, m.f11, is_sel, 1);
            if (rres.hovered) {
                Str tip = (cstr_eq(o->type, "table") && o->est_rows >= 0) ? str_fmt(&app->frame, "%s: %s (%lld %s)", o->type, o->name, o->est_rows, (o->est_rows == 1) ? "row" : "rows") : str_fmt(&app->frame, "%s: %s", o->type, o->name);
                nsql_set_tip(app, tip, rr, ui->now_sec);
            }
            if (rres.clicked) clicked = rows[i].obj_idx;
        }
    }
    canvas_pop_clip(c);
    if (clicked >= 0 && clicked < sv->obj_count) {
        sv->sel_obj = sql_obj_h_from_idx0(clicked);
        sv->grid.sort_col = IDX_NONE;
        sv->grid.sort_desc = 0;
        sv->show_ddl = !(cstr_eq(sv->objs[clicked].type, "table") || cstr_eq(sv->objs[clicked].type, "view"));
        (void)nsql_load_table(app, sv);
        sv->sub_focus = NSQL_FOCUS_GRID;
        app->focus = FOCUS_EDITOR;
        *ui->f.needs_redraw = 1;
    }
    note_surface_end(c);
}
#include "app/note_sqlite_ui_ext.h"
#include "app/note_sqlite_eval.h"
static void nsql_fit_cols(NoteSqliteState *sv, const WGridModel *model, Arena *a, Rect grid_r, f32 z) {
    i32 ncols = sv->res.col_count;
    if (ncols <= 0 || grid_r.w <= 0) return;
    if (sv->grid.resize_col >= 0) sv->cols_user_resized = 1;
    b32 scale_chg = (sv->grid.col_width_count != ncols || f32_abs(z - sv->last_scale) > NSQL_SCALE_EPS) ? 1 : 0;
    if (!scale_chg && (sv->cols_user_resized || sv->last_grid_w == grid_r.w)) return;
    i32 fpx = ui_font_px(z, (sv->grid.font_px > 0.0f) ? sv->grid.font_px : WGRID_FONT_DP);
    w_grid_auto_fit(&sv->grid, model, a, fpx, z);
    sv->last_scale = z;
    sv->last_grid_w = grid_r.w;
    i32 pad_x = ui_sc(z, WGRID_PAD_DP, WGRID_PAD_MIN), sort_w = ui_sc(z, WGRID_SORT_DP, WGRID_SORT_MIN), pkw = os_text_width(OS_FONT_BOLD, fpx, STR("* ")), max_c = ui_sc(z, (f32)WGRID_MAX_COL, WGRID_MAX_COL);
    i32 total_w = 0, flex_n = 0, digs = 1;
    for (i32 c = 0; c < ncols; ++c) {
        b32 is_pk = nsql_gm_pk(model->ctx, c);
        i32 hw = os_text_width(OS_FONT_BOLD, fpx, sv->res.col_names[c]) + pad_x * 2 + sort_w + (is_pk ? pkw : 0) + NSQL_HDR_EXTRA_PAD;
        if (sv->grid.col_widths[c] < hw) sv->grid.col_widths[c] = i32_min(hw, max_c);
        total_w += sv->grid.col_widths[c];
        if (!is_pk) flex_n++;
    }
    for (i64 v = i64_max(1, sv->res.row_count); v >= WGRID_DEC; v /= WGRID_DEC) digs++;
    i32 gut_w = i32_max(ui_sc(z, (f32)WGRID_GUT_DP, WGRID_GUT_MIN), i32_max(digs, WGRID_GUT_DIG) * i32_max(WGRID_PAD_MIN, os_text_width(OS_FONT_MONO, fpx, STR("0"))) + pad_x * 2);
    i32 avail_w = i32_max(0, grid_r.w - gut_w - ui_sc(z, WGRID_SB_DP, WGRID_SB_MIN));
    if (avail_w <= total_w) return;
    b32 use_non_pk = (flex_n > 0) ? 1 : 0;
    i32 rem_n = use_non_pk ? flex_n : ncols, extra = avail_w - total_w;
    for (i32 c = 0; c < ncols && extra > 0 && rem_n > 0; ++c) {
        if (use_non_pk && nsql_gm_pk(model->ctx, c)) continue;
        i32 add = i32_min(extra / rem_n + ((extra % rem_n) > 0 ? 1 : 0), i32_max(0, max_c - sv->grid.col_widths[c]));
        sv->grid.col_widths[c] += add;
        extra -= add;
        rem_n--;
    }
}
void note_sqlite_draw_viewport(NoteUi *ui, NoteTab *tab, Rect pane_r) {
    NoteSqliteState *sv = (ui && ui->app && tab && pane_r.w > 0 && pane_r.h > 0) ? nsql_ensure_state(ui->app, tab) : 0;
    if (!sv) return;
    if (g_nsql_tip_muted && ui->f.inp && (ui->f.inp->mouse_x != g_nsql_tip_mx || ui->f.inp->mouse_y != g_nsql_tip_my)) g_nsql_tip_muted = 0;
    f32 z = ui->f.scale;
    i32 bar_h = ui_sc(z, NSQL_BAR_H_DP, NSQL_BAR_MIN_H), side_div = ui_sc(z, NOTE_SIDEBAR_DIV_DP, NOTE_SIDEBAR_DIV_MIN);
    Rect rem = pane_r, side_r = {0}, sql_r = {0};
    b32 wide = (pane_r.w >= ui_sc(z, NSQL_SIDE_AUTO_W_DP, NSQL_SIDE_AUTO_MIN_W)) ? 1 : 0, can_side = (pane_r.w >= NSQL_SIDE_MIN_W + NSQL_SIDE_REM_MIN_W + side_div) ? 1 : 0;
    b32 trunc_shown = (rem.h > bar_h + NSQL_ROW_MIN_H) ? nsql_draw_top_bar(ui, tab, sv, rect_cut_top(&rem, bar_h), wide, can_side) : 0, side_commit = 0, sql_commit = 0;
    if (can_side && sv->show_sidebar && note_sidebar_cut_with_resize(ui, &rem, &sv->side_resize, STR("sqlite_schema_resize"), wide ? NSQL_SIDE_W_DP : NSQL_SIDE_MIN_DP, NSQL_SIDE_MIN_DP, NSQL_SIDE_MAX_DP, NSQL_SIDE_MIN_W, NSQL_SIDE_REM_MIN_W, &side_r, &side_commit)) {
        NoteUi side_ui = *ui;
        if (sv->side_resize.dragging || side_commit) side_ui.f.allow_input = 0;
        nsql_draw_sidebar(&side_ui, sv, side_r);
    }
    NoteUi main_ui = *ui;
    if (sv->side_resize.dragging || side_commit) main_ui.f.allow_input = 0;
    if (sv->show_sql && rem.h >= NSQL_SQL_MIN_PANE_H && note_bottom_dock_cut_with_resize(&main_ui, &rem, &sv->sql_resize, STR("sqlite_sql_resize"), NSQL_SQL_H_DP, NSQL_SQL_MIN_DP, NSQL_SQL_MAX_DP, NSQL_SQL_MIN_H, NSQL_SQL_MIN_H, &sql_r, &sql_commit)) {
        NoteUi sql_ui = main_ui;
        if (sv->sql_resize.dragging || sql_commit) sql_ui.f.allow_input = 0;
        nsql_draw_sql_console_polished(&sql_ui, sv, sql_r);
    }
    if (sv->sql_resize.dragging || sql_commit || (main_ui.f.inp && nsql_ac_blocks_mouse(sv, main_ui.f.inp->mouse_x, main_ui.f.inp->mouse_y))) main_ui.f.allow_input = 0;
    if (rem.w > 0 && rem.h > 0) {
        if (sv->show_ddl) nsql_draw_ddl_view(&main_ui, sv, rem);
        else {
            nsql_ext_maybe_draw_trunc_banner(&main_ui, sv, &rem, trunc_shown);
            if (main_ui.f.allow_input && main_ui.f.inp->btn_pressed[OS_MBTN_LEFT] && ui_region_contains(rem, main_ui.f.inp->mouse_x, main_ui.f.inp->mouse_y)) {
                sv->sub_focus = NSQL_FOCUS_GRID;
                ui->app->focus = FOCUS_EDITOR;
            }
            NoteSqliteGridCtx gc = { ui->app, sv };
            WGridModel model = nsql_make_grid_model(&gc);
            UiStyle st = note_make_ui_style(ui->th);
            nsql_fit_cols(sv, &model, &ui->app->frame, rem, z);
            w_grid_draw(&main_ui.f, &st, &model, &sv->grid, rem, &ui->app->frame);
        }
    }
    nsql_ac_draw(ui, sv, pane_r);
    ui->app->fast_paint.valid = 0;
}
b32 note_sqlite_handle_input(NoteApp *app, NoteTab *tab, const OS_Input *inp, b32 *out_redraw) {
    if (!app || !tab || !inp || tab->view_id != VIEW_SQLITE || tab->is_diff) return 0;
    if (inp->key_count > 0 || inp->text_len > 0) {
        g_nsql_tip_muted = 1;
        g_nsql_tip_mx = inp->mouse_x;
        g_nsql_tip_my = inp->mouse_y;
        app->hover_tooltip.active = app->hover_tooltip.visible_now = app->anchors.hit_tooltip = 0;
        app->hover_tooltip.hover_hash = 0;
        app->hover_tooltip.hover_since_sec = 0.0;
    }
    NoteSqliteState *sv = nsql_ensure_state(app, tab);
    if (!sv || nsql_ext_handle_shortcut(app, sv, inp, out_redraw)) return 1;
    if (sv->sub_focus == NSQL_FOCUS_SQL) return nsql_ac_handle_sql_input(app, sv, inp, out_redraw);
    for (isize i = 0; !inp->ime_active && i < inp->key_count; ++i) {
        OS_Key k = inp->keys[i].key;
        if ((sv->sub_focus == NSQL_FOCUS_FILTER && k == OS_KEY_ESCAPE) || (k == OS_KEY_RETURN && (inp->keys[i].mods & OS_MOD_CTRL) != 0u && sv->show_sql)) {
            if (k == OS_KEY_ESCAPE) sv->sub_focus = NSQL_FOCUS_GRID;
            else nsql_run_sql(app, sv);
            if (out_redraw) *out_redraw = 1;
            return 1;
        }
        if (sv->sub_focus == NSQL_FOCUS_GRID && !sv->grid.editing && k == OS_KEY_RETURN && nsql_cell_is_blob(sv, sv->grid.cur_row, sv->grid.cur_col)) {
            if (nsql_open_active_blob(app, sv, sv->grid.cur_row, sv->grid.cur_col) && out_redraw) *out_redraw = 1;
            return 1;
        }
    }
    if (sv->sub_focus == NSQL_FOCUS_FILTER) {
        b32 submit = 0, ch = textbox_handle_input(&sv->filter_box, inp, &app->frame, &submit);
        if ((ch || submit) && (submit || hash64_str(str_trim(textbox_str(&sv->filter_box))) != sv->filter_hash)) (void)nsql_load_table(app, sv);
        if ((ch || submit) && out_redraw) *out_redraw = 1;
        return 1;
    }
    NoteSqliteGridCtx gc = { app, sv };
    WGridModel model = nsql_make_grid_model(&gc);
    (void)w_grid_handle_keys(&model, &sv->grid, inp, &app->frame, out_redraw);
    return 1;
}
i32 note_sqlite_pending_count(const NoteTab *tab) { return (tab && tab->sqlite_view) ? ((const NoteSqliteState *)tab->sqlite_view)->pending_count : 0; }
i32 note_sqlite_col_width_pub(const NoteTab *tab, i32 col) { return (tab && tab->sqlite_view && col >= 0 && col < ((const NoteSqliteState *)tab->sqlite_view)->grid.col_width_count) ? ((const NoteSqliteState *)tab->sqlite_view)->grid.col_widths[col] : 0; }
b32 note_sqlite_view_get_snap(const NoteTab *tab, NoteSqlViewSnap *out) {
    if (!tab || !out) return 0;
    const NoteSqliteState *sv = (const NoteSqliteState *)tab->sqlite_view;
    if (!sv && tab->assets && tab->assets->orig_pkg_meta && tab->assets->free_pkg_meta == nsql_free_opaque) sv = (const NoteSqliteState *)tab->assets->orig_pkg_meta;
    if (!sv) return 0;
    *out = (NoteSqlViewSnap){ .sel_obj = sql_obj_h_to_idx0(sv->sel_obj), .show_sidebar = sv->show_sidebar ? 1 : 0, .show_ddl = sv->show_ddl ? 1 : 0, .show_sql = sv->show_sql ? 1 : 0,
                              .sidebar_scroll_y = f32_max(0.0f, sv->sidebar_scroll.target_y), .grid_scroll_row = i64_max(0, sv->grid.scroll_row),
                              .grid_cur_row = i64_max(0, sv->grid.cur_row), .grid_scroll_x = i32_max(0, sv->grid.scroll_x), .grid_cur_col = i32_max(0, sv->grid.cur_col) };
    return 1;
}
void note_sqlite_view_set_snap(NoteTab *tab, const NoteSqlViewSnap *in) {
    if (!tab || !in) return;
    note_sqlite_adopt_tab(tab);
    NoteSqliteState *sv = (NoteSqliteState *)tab->sqlite_view;
    if (!sv) sv = (NoteSqliteState *)(tab->sqlite_view = nsql_state_new(tab->path));
    if (!sv) return;
    sv->sel_obj = sql_obj_h_from_idx0(in->sel_obj);
    sv->show_sidebar = in->show_sidebar ? 1 : 0;
    sv->show_ddl = in->show_ddl ? 1 : 0;
    sv->show_sql = in->show_sql ? 1 : 0;
    f32 sy = (in->sidebar_scroll_y == in->sidebar_scroll_y && in->sidebar_scroll_y > 0.0f) ? in->sidebar_scroll_y : 0.0f;
    sv->sidebar_scroll.cur_y = sv->sidebar_scroll.target_y = sy;
    sv->sidebar_scroll.vel_y = 0.0f;
    sv->sidebar_scroll.dragging_bar = 0;
    sv->grid.scroll_row = i64_max(0, in->grid_scroll_row);
    sv->grid.cur_row = sv->grid.sel_row = i64_max(0, in->grid_cur_row);
    sv->grid.scroll_x = i32_max(0, in->grid_scroll_x);
    sv->grid.cur_col = sv->grid.sel_col = i32_max(0, in->grid_cur_col);
    sv->state_restored = 1;
}
