#pragma once
/*
 * app/note_sqlite_eval.h — SQL Console Syntax-Highlighted Input, Query History,
 * Live Read-Only Expression/Query Evaluator & Compact Preview Strip (Pure C11).
 * Included by app/note_sqlite_view.h. Zero libc/POSIX, Win64 -Wstack-usage=4096 safe.
 */
enum {
    NSQLE_HIST_CAP = 16,      NSQLE_PREV_MAX_ROWS = 4,   NSQLE_PREV_MAX_COLS = 6,   NSQLE_PREV_QUERY_LIM = 8,
    NSQLE_COL_CAP = 48,       NSQLE_CELL_CAP = 96,       NSQLE_ERR_CAP = 160,       NSQLE_SYN_SPAN_CAP = 256,
    NSQLE_EVAL_MAX_DEPTH = 32, NSQLE_VAL_STR_CAP = 160,  NSQLE_INPUT_MIN_H = 24,    NSQLE_INPUT_TOL = 4,
    NSQLE_PREV_ROW_MIN_H = 16, NSQLE_PREV_COL_MIN_W = 48, NSQLE_PREV_COL_MAX_W = 180, NSQLE_PREV_HDR_BG_A = 24,
    NSQLE_PREV_OK_BG_A = 26,  NSQLE_PREV_DIV_A = 80,     NSQLE_PREV_MAX_DRAW = 3,   NSQLE_ARG_MAX = 8,
    NSQLE_ROUND_MAX_DEC = 9,  NSQLE_KIND_EMPTY = 0,      NSQLE_KIND_SCALAR = 1,     NSQLE_KIND_TABLE = 2,
    NSQLE_KIND_HINT = 3,      NSQLE_KIND_ERROR = 4,      NSQLE_CLS_EMPTY = 0,       NSQLE_CLS_MUTATING = 1,
    NSQLE_CLS_MULTI = 2,      NSQLE_CLS_QUERY = 3,       NSQLE_CLS_EXPR = 4,        NSQLE_VAL_NULL = 0,
    NSQLE_VAL_NUM = 1,        NSQLE_VAL_TEXT = 2,        NSQLE_CMP_NONE = 0,        NSQLE_CMP_EQ = 1,
    NSQLE_CMP_NE = 2,         NSQLE_CMP_LE = 3,          NSQLE_CMP_GE = 4,          NSQLE_CMP_LT = 5,
    NSQLE_CMP_GT = 6,
};
static const f32 NSQLE_INPUT_H_DP = 28.0f, NSQLE_PREV_ROW_H_DP = 18.0f;
static const f64 NSQLE_DEBOUNCE_SEC = 0.12, NSQLE_EPS_INT = 1e-9, NSQLE_INT_BOUND = 9.0e15, NSQLE_HALF = 0.5, NSQLE_TEN = 10.0;
typedef struct {
    u8   prev_kind;
    b32  is_expr, eval_pending;
    u64  input_hash;
    f64  dirty_since_sec;
    i32  col_count, row_count, hist_count, hist_cursor;
    i64  total_rows;
    char col_names[NSQLE_PREV_MAX_COLS][NSQLE_COL_CAP];
    char cells[NSQLE_PREV_MAX_ROWS][NSQLE_PREV_MAX_COLS][NSQLE_CELL_CAP];
    u8   cell_null[NSQLE_PREV_MAX_ROWS][NSQLE_PREV_MAX_COLS];
    char msg[NSQLE_ERR_CAP], hist[NSQLE_HIST_CAP][BASE_TEXTBOX_CAP], draft[BASE_TEXTBOX_CAP];
    void *ac_state;
    Rect last_tb_rect;
    i64  blob_click_row;
    i32  blob_click_col;
    f64  blob_click_t;
} NoteSqlEval;
static NoteSqlEval *nsql_eval_ensure(NoteSqliteState *sv) {
    if (!sv) return 0;
    if (!sv->eval_state) {
        NoteSqlEval *ev = (NoteSqlEval *)os_mem_calloc(1u, sizeof(*ev));
        if (ev) ev->hist_cursor = ev->blob_click_col = IDX_NONE;
        if (ev) ev->blob_click_row = IDX_NONE;
        sv->eval_state = ev;
    }
    return (NoteSqlEval *)sv->eval_state;
}
static void nsql_eval_free(void *ptr) {
    NoteSqlEval *ev = (NoteSqlEval *)ptr;
    if (ev) os_mem_free(ev->ac_state);
    os_mem_free(ev);
}
static void nsql_eval_reset_preview(NoteSqlEval *ev) {
    if (!ev) return;
    ev->prev_kind = NSQLE_KIND_EMPTY;
    ev->is_expr = ev->col_count = ev->row_count = 0;
    ev->total_rows = 0;
    ev->msg[0] = 0;
}
static void nsql_eval_mark_dirty(NoteSqliteState *sv, f64 now_sec) {
    NoteSqlEval *ev = nsql_eval_ensure(sv);
    if (!ev) return;
    Str cur = str_trim(textbox_str(&sv->sql_box));
    u64 h = hash64_str(cur);
    if (cur.len <= 0) {
        ev->input_hash = 0;
        ev->eval_pending = 0;
        ev->dirty_since_sec = 0.0;
        nsql_eval_reset_preview(ev);
        return;
    }
    if (h != ev->input_hash) {
        ev->input_hash = h;
        ev->eval_pending = 1;
        ev->dirty_since_sec = now_sec;
    }
}
static void nsql_eval_push_history(NoteSqliteState *sv, Str sql) {
    NoteSqlEval *ev = nsql_eval_ensure(sv);
    if (!ev || sql.len <= 0) return;
    if (ev->hist_count > 0 && str_eq_cstr(sql, ev->hist[ev->hist_count - 1])) {
        ev->hist_cursor = IDX_NONE;
        return;
    }
    if (ev->hist_count >= NSQLE_HIST_CAP) {
        for (i32 i = 1; i < NSQLE_HIST_CAP; ++i) mem_copy(ev->hist[i - 1], ev->hist[i], BASE_TEXTBOX_CAP);
        ev->hist_count = NSQLE_HIST_CAP - 1;
    }
    cstr_copy(ev->hist[ev->hist_count++], BASE_TEXTBOX_CAP, sql);
    ev->hist_cursor = IDX_NONE;
}
static b32 nsql_eval_step_history(NoteSqliteState *sv, i32 dir, f64 now_sec) {
    NoteSqlEval *ev = nsql_eval_ensure(sv);
    if (!ev || ev->hist_count <= 0) return 0;
    if (dir < 0) {
        if (ev->hist_cursor == IDX_NONE) {
            cstr_copy(ev->draft, BASE_TEXTBOX_CAP, textbox_str(&sv->sql_box));
            ev->hist_cursor = ev->hist_count - 1;
        } else if (ev->hist_cursor > 0) ev->hist_cursor--;
        else return 0;
        textbox_set(&sv->sql_box, str_from_cstr(ev->hist[ev->hist_cursor]));
    } else {
        if (ev->hist_cursor == IDX_NONE) return 0;
        if (ev->hist_cursor + 1 < ev->hist_count) textbox_set(&sv->sql_box, str_from_cstr(ev->hist[++ev->hist_cursor]));
        else {
            ev->hist_cursor = IDX_NONE;
            textbox_set(&sv->sql_box, str_from_cstr(ev->draft));
        }
    }
    sv->err_msg[0] = 0;
    nsql_eval_mark_dirty(sv, now_sec);
    return 1;
}
/* ---- Read-Only SQL Safety Classifier ---- */
static isize nsqle_skip_ws_comments(Str s, isize pos) {
    while (pos < s.len) {
        while (pos < s.len && ascii_is_space(s.data[pos])) pos++;
        if (pos + 1 < s.len && s.data[pos] == '-' && s.data[pos + 1] == '-') {
            pos += 2;
            while (pos < s.len && s.data[pos] != '\n') pos++;
            continue;
        }
        if (pos + 1 < s.len && s.data[pos] == '/' && s.data[pos + 1] == '*') {
            pos += 2;
            while (pos + 1 < s.len && !(s.data[pos] == '*' && s.data[pos + 1] == '/')) pos++;
            if (pos + 1 < s.len) pos += 2;
            continue;
        }
        break;
    }
    return pos;
}
static Str nsqle_strip_trailing_semi(Str s) {
    s = str_trim(s);
    while (s.len > 0 && s.data[s.len - 1] == ';') s = str_trim(str_slice(s, 0, s.len - 1));
    return s;
}
static isize nsqle_skip_quoted_or_comment(Str s, isize i) {
    u8 ch = s.data[i];
    if (ch == '\'' || ch == '"') {
        i++;
        while (i < s.len) {
            if (s.data[i] == ch) {
                if (i + 1 < s.len && s.data[i + 1] == ch) i += 2;
                else return i + 1;
            } else i++;
        }
        return s.len;
    }
    if (ch == '-' && i + 1 < s.len && s.data[i + 1] == '-') {
        while (i < s.len && s.data[i] != '\n') i++;
        return i;
    }
    if (ch == '/' && i + 1 < s.len && s.data[i + 1] == '*') {
        i += 2;
        while (i + 1 < s.len && !(s.data[i] == '*' && s.data[i + 1] == '/')) i++;
        return (i + 1 < s.len) ? (i + 2) : s.len;
    }
    return IDX_NONE;
}
static b32 nsqle_scan_outside_quotes(Str s, Str find_word, u8 find_ch, b32 check_multi) {
    for (isize i = 0; i < s.len;) {
        isize nxt = nsqle_skip_quoted_or_comment(s, i);
        if (nxt != IDX_NONE) {
            i = nxt;
            continue;
        }
        u8 ch = s.data[i];
        if (check_multi && ch == ';') {
            if (nsqle_skip_ws_comments(s, i + 1) < s.len) return 1;
            i++;
        } else if (find_ch && ch == find_ch) {
            return 1;
        } else if (find_word.len > 0 && (ascii_is_alpha(ch) || ch == '_')) {
            isize st = i;
            while (i < s.len && (ascii_is_alnum(s.data[i]) || s.data[i] == '_')) i++;
            if (str_eq_nocase(str_slice(s, st, i), find_word)) return 1;
        } else {
            i++;
        }
    }
    return 0;
}
static u8 nsqle_classify_input(Str raw, Str *out_first_tok) {
    if (out_first_tok) *out_first_tok = STR_EMPTY;
    Str s = str_trim(raw);
    if (s.len <= 0) return NSQLE_CLS_EMPTY;
    if (nsqle_scan_outside_quotes(s, STR_EMPTY, 0, 1)) return NSQLE_CLS_MULTI;
    isize p = nsqle_skip_ws_comments(s, 0);
    if (p >= s.len) return NSQLE_CLS_EMPTY;
    isize t0 = p;
    while (p < s.len && (ascii_is_alnum(s.data[p]) || s.data[p] == '_')) p++;
    Str tok = str_slice(s, t0, p);
    if (out_first_tok) *out_first_tok = tok;
    if (tok.len <= 0) return NSQLE_CLS_EXPR;

    static const char *const kMut[] = {
        "INSERT", "UPDATE", "DELETE", "DROP", "ALTER", "CREATE", "REPLACE", "VACUUM",
        "ATTACH", "DETACH", "BEGIN", "COMMIT", "ROLLBACK", "REINDEX", "SAVEPOINT", "RELEASE", "ANALYZE",
    };
    for (isize i = 0; i < countof(kMut); ++i) {
        if (str_eq_nocase(tok, str_from_cstr(kMut[i]))) return NSQLE_CLS_MUTATING;
    }
    if (str_eq_nocase(tok, STR("PRAGMA"))) {
        if (nsqle_scan_outside_quotes(s, STR_EMPTY, '=', 0)) return NSQLE_CLS_MUTATING;
        Str pr = str_trim(str_slice(s, p, s.len));
        isize pe = 0;
        while (pe < pr.len && (ascii_is_alnum(pr.data[pe]) || pr.data[pe] == '_')) pe++;
        Str pn = str_slice(pr, 0, pe);
        static const char *const kRo[] = { "table_info", "table_xinfo", "index_list", "index_info", "foreign_key_list", "database_list", "compile_options", "journal_mode", "user_version", "schema_version", "page_size", "page_count", "encoding", "foreign_keys", "integrity_check" };
        for (isize i = 0; i < countof(kRo); ++i) if (str_eq_nocase(pn, str_from_cstr(kRo[i]))) return NSQLE_CLS_QUERY;
        return NSQLE_CLS_MUTATING;
    }
    static const char *const kRd[] = { "SELECT", "WITH", "EXPLAIN", "VALUES" };
    for (isize i = 0; i < countof(kRd); ++i) {
        if (str_eq_nocase(tok, str_from_cstr(kRd[i]))) return NSQLE_CLS_QUERY;
    }
    return NSQLE_CLS_EXPR;
}

/* ---- Built-In Pure-C Read-Only Expression & Simple SELECT Evaluator ---- */

typedef struct { u8 kind; f64 num; char text[NSQLE_VAL_STR_CAP]; } NsqleVal;
typedef struct { const NoteSqliteState *sv; Str src; isize pos; i32 depth; b32 err; char err_msg[NSQLE_ERR_CAP]; } NsqleParser;

static NsqleVal nsqle_val_null(void) {
    NsqleVal v;
    mem_zero(&v, sizeof(v));
    return v;
}
static NsqleVal nsqle_val_num(f64 n) {
    NsqleVal v = nsqle_val_null();
    v.kind = NSQLE_VAL_NUM;
    v.num = n;
    return v;
}
static NsqleVal nsqle_val_text(Str s) {
    NsqleVal v = nsqle_val_null();
    v.kind = NSQLE_VAL_TEXT;
    cstr_copy(v.text, NSQLE_VAL_STR_CAP, s);
    return v;
}
static void nsqle_fmt_num(f64 n, char *out, isize cap) {
    if (f64_abs(n) < NSQLE_INT_BOUND) {
        i64 iv = (i64)((n >= 0.0) ? (n + NSQLE_HALF) : (n - NSQLE_HALF));
        if (f64_abs(n - (f64)iv) < NSQLE_EPS_INT) {
            cstr_fmt(out, cap, "%lld", iv);
            return;
        }
    }
    cstr_fmt(out, cap, "%.6f", n);
    isize len = cstr_len(out);
    while (len > 0 && out[len - 1] == '0') out[--len] = 0;
    if (len > 0 && out[len - 1] == '.') out[--len] = 0;
}
static void nsqle_val_to_cstr(const NsqleVal *v, char *out, isize cap) {
    if (!v || v->kind == NSQLE_VAL_NULL) cstr_copy_cstr(out, cap, "NULL");
    else if (v->kind == NSQLE_VAL_NUM) nsqle_fmt_num(v->num, out, cap);
    else cstr_copy_cstr(out, cap, v->text);
}
static f64 nsqle_val_as_num(const NsqleVal *v, b32 *ok) {
    if (v->kind == NSQLE_VAL_NUM) {
        *ok = 1;
        return v->num;
    }
    f64 parsed = 0.0;
    if (v->kind == NSQLE_VAL_TEXT && str_parse_f64(str_trim(str_from_cstr(v->text)), &parsed)) {
        *ok = 1;
        return parsed;
    }
    *ok = 0;
    return 0.0;
}
static void nsqle_p_fail(NsqleParser *p, const char *msg) {
    if (!p->err) {
        p->err = 1;
        cstr_copy_cstr(p->err_msg, NSQLE_ERR_CAP, msg);
    }
}
static void nsqle_p_ws(NsqleParser *p) { p->pos = nsqle_skip_ws_comments(p->src, p->pos); }
static b32 nsqle_p_eat(NsqleParser *p, u8 ch) {
    nsqle_p_ws(p);
    if (p->pos < p->src.len && p->src.data[p->pos] == ch) {
        p->pos++;
        return 1;
    }
    return 0;
}
static NsqleVal nsqle_parse_expr(NsqleParser *p);

static i64 nsqle_table_row_count(const NoteSqliteState *sv, Str tbl_name) {
    if (!sv) return IDX_NONE;
    for (i32 i = 0; i < sv->obj_count; ++i) {
        if (!cstr_eq(sv->objs[i].type, "table")) continue;
        if (tbl_name.len <= 0 || str_eq_nocase(tbl_name, str_from_cstr(sv->objs[i].name))) {
            if (sv->objs[i].est_rows >= 0) return sv->objs[i].est_rows;
            for (i32 b = 0; sv->bt_open && b < sv->bt_db.obj_count; ++b) {
                if (cstr_eq(sv->bt_db.objs[b].name, sv->objs[i].name)) return i64_max(0, sv->bt_db.objs[b].est_rows);
            }
            return 0;
        }
    }
    return IDX_NONE;
}
static NsqleVal nsqle_eval_count_fn(NsqleParser *p) {
    nsqle_p_ws(p);
    Str tname = STR_EMPTY;
    if (nsqle_p_eat(p, '*')) {
        if (p->sv && sql_obj_h_is_valid(p->sv->sel_obj) && (i32)p->sv->sel_obj.v - 1 < p->sv->obj_count) {
            tname = str_from_cstr(p->sv->objs[p->sv->sel_obj.v - 1].name);
        }
    } else if (p->pos < p->src.len && (p->src.data[p->pos] == '\'' || p->src.data[p->pos] == '"')) {
        u8 q = p->src.data[p->pos++];
        isize s0 = p->pos;
        while (p->pos < p->src.len && p->src.data[p->pos] != q) p->pos++;
        tname = str_slice(p->src, s0, p->pos);
        if (p->pos < p->src.len && p->src.data[p->pos] == q) p->pos++;
    } else {
        isize s0 = p->pos;
        while (p->pos < p->src.len && (ascii_is_alnum(p->src.data[p->pos]) || p->src.data[p->pos] == '_')) p->pos++;
        tname = str_slice(p->src, s0, p->pos);
    }
    if (!nsqle_p_eat(p, ')')) {
        nsqle_p_fail(p, "Expected ')' after count(...)");
        return nsqle_val_null();
    }
    i64 cnt = nsqle_table_row_count(p->sv, tname);
    if (cnt < 0) {
        nsqle_p_fail(p, "Table not found");
        return nsqle_val_null();
    }
    return nsqle_val_num((f64)cnt);
}
static NsqleVal nsqle_eval_func_call(NsqleParser *p, Str fn) {
    if (str_eq_nocase(fn, STR("count"))) return nsqle_eval_count_fn(p);
    ArenaTemp sc = scratch_begin(0, 0);
    NsqleVal *args = arena_push(sc.arena, NsqleVal, NSQLE_ARG_MAX);
    i32 argc = 0;
    nsqle_p_ws(p);
    if (!nsqle_p_eat(p, ')')) {
        for (;;) {
            if (argc >= NSQLE_ARG_MAX) {
                nsqle_p_fail(p, "Too many arguments");
                break;
            }
            args[argc++] = nsqle_parse_expr(p);
            if (p->err || nsqle_p_eat(p, ')')) break;
            if (!nsqle_p_eat(p, ',')) {
                nsqle_p_fail(p, "Expected ',' or ')'");
                break;
            }
        }
    }
    NsqleVal out = nsqle_val_null();
    b32 ok = 0;
    if (p->err) {
    } else if (str_eq_nocase(fn, STR("upper")) || str_eq_nocase(fn, STR("lower"))) {
        if (argc != 1) nsqle_p_fail(p, "Expected 1 argument");
        else if (args[0].kind != NSQLE_VAL_NULL) {
            b32 up = str_eq_nocase(fn, STR("upper"));
            nsqle_val_to_cstr(&args[0], out.text, NSQLE_VAL_STR_CAP);
            out.kind = NSQLE_VAL_TEXT;
            for (isize i = 0; out.text[i]; ++i) out.text[i] = (char)(up ? ascii_upper((u8)out.text[i]) : ascii_lower((u8)out.text[i]));
        }
    } else if (str_eq_nocase(fn, STR("length"))) {
        if (argc != 1) nsqle_p_fail(p, "Expected 1 argument");
        else if (args[0].kind != NSQLE_VAL_NULL) {
            char *tmp = arena_push_raw(sc.arena, char, NSQLE_VAL_STR_CAP);
            nsqle_val_to_cstr(&args[0], tmp, NSQLE_VAL_STR_CAP);
            out = nsqle_val_num((f64)cstr_len(tmp));
        }
    } else if (str_eq_nocase(fn, STR("abs"))) {
        if (argc != 1) nsqle_p_fail(p, "Expected 1 argument");
        else if (args[0].kind != NSQLE_VAL_NULL) {
            f64 n = nsqle_val_as_num(&args[0], &ok);
            if (ok) out = nsqle_val_num(f64_abs(n));
            else nsqle_p_fail(p, "Expected number");
        }
    } else if (str_eq_nocase(fn, STR("round"))) {
        if (argc < 1 || argc > 2) nsqle_p_fail(p, "Expected 1 or 2 arguments");
        else if (args[0].kind != NSQLE_VAL_NULL) {
            f64 n = nsqle_val_as_num(&args[0], &ok);
            b32 ok1 = 0;
            i32 dec = (argc == 2) ? i32_clamp(0, (i32)nsqle_val_as_num(&args[1], &ok1), NSQLE_ROUND_MAX_DEC) : 0;
            if (ok) {
                f64 mult = 1.0;
                for (i32 k = 0; k < dec; ++k) mult *= NSQLE_TEN;
                f64 s = n * mult;
                out = nsqle_val_num((f64)(i64)((s >= 0.0) ? (s + NSQLE_HALF) : (s - NSQLE_HALF)) / mult);
            } else nsqle_p_fail(p, "Expected number");
        }
    } else if (str_eq_nocase(fn, STR("min")) || str_eq_nocase(fn, STR("max"))) {
        b32 is_max = str_eq_nocase(fn, STR("max"));
        if (argc < 1) nsqle_p_fail(p, "Expected at least 1 argument");
        else {
            f64 best = nsqle_val_as_num(&args[0], &ok);
            for (i32 i = 1; ok && i < argc; ++i) {
                f64 cur = nsqle_val_as_num(&args[i], &ok);
                if (ok) best = is_max ? f64_max(best, cur) : f64_min(best, cur);
            }
            if (ok) out = nsqle_val_num(best);
            else nsqle_p_fail(p, "Expected numbers");
        }
    } else if (str_eq_nocase(fn, STR("coalesce"))) {
        for (i32 i = 0; i < argc; ++i) {
            if (args[i].kind != NSQLE_VAL_NULL) {
                out = args[i];
                break;
            }
        }
    } else {
        nsqle_p_fail(p, "Function requires the SQLite plugin");
    }
    scratch_end(sc);
    return out;
}
static NsqleVal nsqle_parse_primary(NsqleParser *p) {
    if (p->err || p->depth >= NSQLE_EVAL_MAX_DEPTH) {
        nsqle_p_fail(p, "Expression too complex");
        return nsqle_val_null();
    }
    p->depth++;
    nsqle_p_ws(p);
    NsqleVal res = nsqle_val_null();
    if (p->pos >= p->src.len) {
        nsqle_p_fail(p, "Incomplete expression");
        p->depth--;
        return res;
    }
    u8 ch = p->src.data[p->pos];
    if (ch == '(') {
        p->pos++;
        res = nsqle_parse_expr(p);
        if (!p->err && !nsqle_p_eat(p, ')')) nsqle_p_fail(p, "Unclosed '('");
    } else if (ch == '\'') {
        p->pos++;
        char buf[NSQLE_VAL_STR_CAP];
        isize w = 0;
        b32 closed = 0;
        while (p->pos < p->src.len) {
            u8 c = p->src.data[p->pos++];
            if (c == '\'') {
                if (p->pos < p->src.len && p->src.data[p->pos] == '\'') {
                    if (w + 1 < NSQLE_VAL_STR_CAP) buf[w++] = '\'';
                    p->pos++;
                } else {
                    closed = 1;
                    break;
                }
            } else if (w + 1 < NSQLE_VAL_STR_CAP) buf[w++] = (char)c;
        }
        buf[w] = 0;
        if (!closed) nsqle_p_fail(p, "Unclosed string");
        else res = nsqle_val_text(str_make(buf, w));
    } else if (ascii_is_digit(ch) || (ch == '.' && p->pos + 1 < p->src.len && ascii_is_digit(p->src.data[p->pos + 1]))) {
        isize s0 = p->pos;
        b32 dot = 0;
        while (p->pos < p->src.len && (ascii_is_digit(p->src.data[p->pos]) || (!dot && p->src.data[p->pos] == '.'))) {
            if (p->src.data[p->pos] == '.') dot = 1;
            p->pos++;
        }
        f64 nv = 0.0;
        if (str_parse_f64(str_slice(p->src, s0, p->pos), &nv)) res = nsqle_val_num(nv);
        else nsqle_p_fail(p, "Invalid number");
    } else if (ascii_is_alpha(ch) || ch == '_') {
        isize s0 = p->pos;
        while (p->pos < p->src.len && (ascii_is_alnum(p->src.data[p->pos]) || p->src.data[p->pos] == '_')) p->pos++;
        Str ident = str_slice(p->src, s0, p->pos);
        if (nsqle_p_eat(p, '(')) res = nsqle_eval_func_call(p, ident);
        else if (str_eq_nocase(ident, STR("NULL"))) res = nsqle_val_null();
        else if (str_eq_nocase(ident, STR("TRUE"))) res = nsqle_val_num(1.0);
        else if (str_eq_nocase(ident, STR("FALSE"))) res = nsqle_val_num(0.0);
        else nsqle_p_fail(p, "Unknown identifier");
    } else nsqle_p_fail(p, "Unexpected token");
    p->depth--;
    return res;
}
static NsqleVal nsqle_parse_unary(NsqleParser *p) {
    nsqle_p_ws(p);
    if (nsqle_p_eat(p, '+')) return nsqle_parse_unary(p);
    if (nsqle_p_eat(p, '-')) {
        NsqleVal v = nsqle_parse_unary(p);
        if (p->err || v.kind == NSQLE_VAL_NULL) return v;
        b32 ok = 0;
        f64 n = nsqle_val_as_num(&v, &ok);
        if (!ok) {
            nsqle_p_fail(p, "Expected number after '-'");
            return nsqle_val_null();
        }
        return nsqle_val_num(-n);
    }
    return nsqle_parse_primary(p);
}
static NsqleVal nsqle_parse_mul(NsqleParser *p) {
    NsqleVal left = nsqle_parse_unary(p);
    while (!p->err) {
        nsqle_p_ws(p);
        u8 op = (p->pos < p->src.len) ? p->src.data[p->pos] : 0;
        if (op != '*' && op != '/' && op != '%') break;
        p->pos++;
        NsqleVal right = nsqle_parse_unary(p);
        if (p->err) break;
        if (left.kind == NSQLE_VAL_NULL || right.kind == NSQLE_VAL_NULL) {
            left = nsqle_val_null();
            continue;
        }
        b32 ok_l = 0, ok_r = 0;
        f64 a = nsqle_val_as_num(&left, &ok_l), b = nsqle_val_as_num(&right, &ok_r);
        if (!ok_l || !ok_r) {
            nsqle_p_fail(p, "Arithmetic requires numbers");
            break;
        }
        if ((op == '/' || op == '%') && f64_abs(b) < NSQLE_EPS_INT) left = nsqle_val_null();
        else if (op == '*') left = nsqle_val_num(a * b);
        else if (op == '/') left = nsqle_val_num(a / b);
        else left = ((i64)b != 0) ? nsqle_val_num((f64)((i64)a % (i64)b)) : nsqle_val_null();
    }
    return left;
}
static NsqleVal nsqle_parse_add(NsqleParser *p) {
    NsqleVal left = nsqle_parse_mul(p);
    while (!p->err) {
        nsqle_p_ws(p);
        if (p->pos + 1 < p->src.len && p->src.data[p->pos] == '|' && p->src.data[p->pos + 1] == '|') {
            p->pos += 2;
            NsqleVal right = nsqle_parse_mul(p);
            if (p->err) break;
            if (left.kind == NSQLE_VAL_NULL || right.kind == NSQLE_VAL_NULL) {
                left = nsqle_val_null();
                continue;
            }
            char a_s[NSQLE_VAL_STR_CAP], b_s[NSQLE_VAL_STR_CAP];
            nsqle_val_to_cstr(&left, a_s, NSQLE_VAL_STR_CAP);
            nsqle_val_to_cstr(&right, b_s, NSQLE_VAL_STR_CAP);
            NsqleVal cat = nsqle_val_null();
            cat.kind = NSQLE_VAL_TEXT;
            cstr_fmt(cat.text, NSQLE_VAL_STR_CAP, "%s%s", a_s, b_s);
            left = cat;
            continue;
        }
        u8 op = (p->pos < p->src.len) ? p->src.data[p->pos] : 0;
        if (op != '+' && op != '-') break;
        p->pos++;
        NsqleVal right = nsqle_parse_mul(p);
        if (p->err) break;
        if (left.kind == NSQLE_VAL_NULL || right.kind == NSQLE_VAL_NULL) {
            left = nsqle_val_null();
            continue;
        }
        b32 ok_l = 0, ok_r = 0;
        f64 a = nsqle_val_as_num(&left, &ok_l), b = nsqle_val_as_num(&right, &ok_r);
        if (!ok_l || !ok_r) {
            nsqle_p_fail(p, "Arithmetic requires numbers");
            break;
        }
        left = nsqle_val_num((op == '+') ? (a + b) : (a - b));
    }
    return left;
}
static NsqleVal nsqle_parse_expr(NsqleParser *p) {
    NsqleVal left = nsqle_parse_add(p);
    if (p->err) return left;
    nsqle_p_ws(p);
    if (p->pos >= p->src.len) return left;
    u8 c0 = p->src.data[p->pos], c1 = (p->pos + 1 < p->src.len) ? p->src.data[p->pos + 1] : 0;
    i32 cmp_op = NSQLE_CMP_NONE, adv = 2;
    if ((c0 == '=' && c1 == '=') || c0 == '=') {
        cmp_op = NSQLE_CMP_EQ;
        adv = (c1 == '=') ? 2 : 1;
    } else if ((c0 == '!' && c1 == '=') || (c0 == '<' && c1 == '>')) cmp_op = NSQLE_CMP_NE;
    else if (c0 == '<' && c1 == '=') cmp_op = NSQLE_CMP_LE;
    else if (c0 == '>' && c1 == '=') cmp_op = NSQLE_CMP_GE;
    else if (c0 == '<' || c0 == '>') {
        cmp_op = (c0 == '<') ? NSQLE_CMP_LT : NSQLE_CMP_GT;
        adv = 1;
    }
    if (cmp_op == NSQLE_CMP_NONE) return left;
    p->pos += adv;
    NsqleVal right = nsqle_parse_add(p);
    if (p->err || left.kind == NSQLE_VAL_NULL || right.kind == NSQLE_VAL_NULL) return nsqle_val_null();
    i32 d = 0;
    if (left.kind == NSQLE_VAL_NUM && right.kind == NSQLE_VAL_NUM) {
        d = (left.num < right.num) ? -1 : ((left.num > right.num) ? 1 : 0);
    } else {
        char a_s[NSQLE_VAL_STR_CAP], b_s[NSQLE_VAL_STR_CAP];
        nsqle_val_to_cstr(&left, a_s, NSQLE_VAL_STR_CAP);
        nsqle_val_to_cstr(&right, b_s, NSQLE_VAL_STR_CAP);
        Str sa = str_from_cstr(a_s), sb = str_from_cstr(b_s);
        for (isize i = 0; i < isize_min(sa.len, sb.len) && d == 0; ++i) {
            if (sa.data[i] != sb.data[i]) d = (sa.data[i] < sb.data[i]) ? -1 : 1;
        }
        if (d == 0 && sa.len != sb.len) d = (sa.len < sb.len) ? -1 : 1;
    }
    b32 matched = (cmp_op == NSQLE_CMP_EQ) ? (d == 0) : (cmp_op == NSQLE_CMP_NE) ? (d != 0)
                : (cmp_op == NSQLE_CMP_LE) ? (d <= 0) : (cmp_op == NSQLE_CMP_GE) ? (d >= 0)
                : (cmp_op == NSQLE_CMP_LT) ? (d < 0) : (d > 0);
    return nsqle_val_num(matched ? 1.0 : 0.0);
}
static void nsqle_eval_fallback_select_table(NoteSqliteState *sv, NoteSqlEval *ev, Str tbl_name) {
    if (!sv->bt_open) {
        ev->prev_kind = NSQLE_KIND_ERROR;
        cstr_copy_cstr(ev->msg, NSQLE_ERR_CAP, "Read-only preview could not open database");
        return;
    }
    i32 found = IDX_NONE;
    for (i32 i = 0; i < sv->bt_db.obj_count; ++i) {
        if (cstr_eq(sv->bt_db.objs[i].type, "table") && str_eq_nocase(tbl_name, str_from_cstr(sv->bt_db.objs[i].name))) {
            found = i;
            break;
        }
    }
    if (found < 0) {
        ev->prev_kind = NSQLE_KIND_ERROR;
        cstr_copy_cstr(ev->msg, NSQLE_ERR_CAP, "Table not found");
        return;
    }
    ArenaTemp sc = scratch_begin(0, 0);
    SqlBtResult res = {0};
    if (sqlbt_read_table(&sv->bt_db, found, sc.arena, NSQLE_PREV_QUERY_LIM, STR_EMPTY, IDX_NONE, 0, &res)) {
        ev->col_count = i32_min(res.col_count, NSQLE_PREV_MAX_COLS);
        ev->row_count = (i32)i64_min(res.row_count, (i64)NSQLE_PREV_MAX_ROWS);
        ev->total_rows = i64_max(res.row_count, sv->bt_db.objs[found].est_rows);
        for (i32 c = 0; c < ev->col_count; ++c) cstr_copy(ev->col_names[c], NSQLE_COL_CAP, res.col_names[c]);
        for (i32 r = 0; r < ev->row_count; ++r) {
            for (i32 c = 0; c < ev->col_count; ++c) {
                isize idx = (isize)r * (isize)res.col_count + (isize)c;
                u8 is_n = (res.cell_null && res.cell_null[idx]) ? 1u : 0u;
                ev->cell_null[r][c] = is_n;
                if (is_n) ev->cells[r][c][0] = 0;
                else cstr_copy(ev->cells[r][c], NSQLE_CELL_CAP, res.cells[idx]);
            }
        }
        ev->prev_kind = (ev->col_count == 1 && ev->row_count == 1) ? NSQLE_KIND_SCALAR : NSQLE_KIND_TABLE;
    } else {
        ev->prev_kind = NSQLE_KIND_ERROR;
        cstr_copy_cstr(ev->msg, NSQLE_ERR_CAP, "Could not preview table");
    }
    scratch_end(sc);
}
static void nsqle_eval_fallback(NoteSqliteState *sv, NoteSqlEval *ev, Str expr, u8 cls) {
    Str clean = nsqle_strip_trailing_semi(expr);
    if (cls == NSQLE_CLS_QUERY) {
        isize p = nsqle_skip_ws_comments(clean, 0);
        if (str_starts_with_nocase(str_slice(clean, p, clean.len), STR("SELECT"))) {
            Str rest = str_trim(str_slice(clean, p + (isize)sizeof("SELECT") - 1, clean.len));
            if (str_starts_with(rest, STR("*"))) {
                Str after = str_trim(str_slice(rest, 1, rest.len));
                if (str_starts_with_nocase(after, STR("FROM"))) {
                    Str tbl = str_trim(str_slice(after, (isize)sizeof("FROM") - 1, after.len)), tail = STR_EMPTY;
                    isize te = (tbl.len > 0 && (tbl.data[0] == '"' || tbl.data[0] == '\'')) ? 1 : 0;
                    if (te) {
                        u8 q = tbl.data[0];
                        while (te < tbl.len && tbl.data[te] != q) te++;
                        tail = (te < tbl.len) ? str_trim(str_slice(tbl, te + 1, tbl.len)) : STR_EMPTY;
                        tbl = str_slice(tbl, 1, te);
                    } else {
                        while (te < tbl.len && (ascii_is_alnum(tbl.data[te]) || tbl.data[te] == '_')) te++;
                        tail = str_trim(str_slice(tbl, te, tbl.len));
                        tbl = str_slice(tbl, 0, te);
                    }
                    if (tbl.len > 0 && tail.len == 0) {
                        nsqle_eval_fallback_select_table(sv, ev, tbl);
                        return;
                    }
                }
            }
            if (!nsqle_scan_outside_quotes(rest, STR("FROM"), 0, 0)) {
                clean = rest;
                ev->is_expr = 1;
            } else {
                ev->prev_kind = NSQLE_KIND_HINT;
                cstr_copy_cstr(ev->msg, NSQLE_ERR_CAP, "Complex queries need the SQLite plugin (expressions work here)");
                return;
            }
        } else {
            ev->prev_kind = NSQLE_KIND_HINT;
            cstr_copy_cstr(ev->msg, NSQLE_ERR_CAP, "This query needs the SQLite plugin (expressions work here)");
            return;
        }
    }
    NsqleParser pr = {0};
    pr.sv = sv;
    pr.src = clean;
    NsqleVal val = nsqle_parse_expr(&pr);
    if (!pr.err) {
        nsqle_p_ws(&pr);
        if (pr.pos < pr.src.len) nsqle_p_fail(&pr, "Unexpected trailing input");
    }
    if (pr.err) {
        ev->prev_kind = NSQLE_KIND_ERROR;
        cstr_copy_cstr(ev->msg, NSQLE_ERR_CAP, pr.err_msg[0] ? pr.err_msg : "Incomplete expression");
        return;
    }
    ev->prev_kind = NSQLE_KIND_SCALAR;
    ev->is_expr = ev->col_count = ev->row_count = 1;
    ev->total_rows = 1;
    cstr_copy_cstr(ev->col_names[0], NSQLE_COL_CAP, "result");
    ev->cell_null[0][0] = (val.kind == NSQLE_VAL_NULL) ? 1u : 0u;
    if (val.kind == NSQLE_VAL_NULL) ev->cells[0][0][0] = 0;
    else nsqle_val_to_cstr(&val, ev->cells[0][0], NSQLE_CELL_CAP);
}

/* ---- Live Plugin Evaluation (Isolated Preview Buffer, Never Clobbers sv->res) ---- */

#ifndef NSQL_HAS_TSV_TYPES
typedef b32 (*NsqlTsvMetaFn)(void *ctx, i32 rc, i64 rr, const Str *mf, i32 nf, i32 *out_mc, i64 *out_mr);
typedef void (*NsqlTsvFieldFn)(void *ctx, b32 is_col, i64 row_idx, i32 col_idx, Str val, b32 is_null);
#endif
static b32 nsql_parse_tsv_reply(Str reply, void *ctx, NsqlTsvMetaFn on_meta, NsqlTsvFieldFn on_field, i64 *out_rows) {
    i32 max_c = 0;
    i64 max_r = 0, r_idx = 0;
    b32 got_meta = 0;
    for (Str rem = reply; rem.len > 0;) {
        Cut lc = str_cut(rem, '\n');
        Str ln = nsql_strip_cr(lc.head);
        rem = lc.ok ? lc.tail : STR_EMPTY;
        if (!got_meta && str_starts_with(ln, STR("META\t"))) {
            Str mf[NSQL_META_FIELDS_N];
            i64 cc = 0, rc = 0;
            i32 nf = nsql_split_tabs(ln, mf, NSQL_META_FIELDS_N);
            if (nf >= NSQL_META_REQ_N) {
                (void)str_parse_i64(mf[NSQL_META_F_COLS], &cc);
                (void)str_parse_i64(mf[NSQL_META_F_ROWS], &rc);
            }
            got_meta = on_meta(ctx, (i32)i64_max(0, cc), i64_max(0, rc), mf, nf, &max_c, &max_r);
        } else if (got_meta && (str_starts_with(ln, STR("COLS\t")) || (str_starts_with(ln, STR("ROW\t")) && r_idx < max_r))) {
            b32 is_c = (ln.data[0] == 'C') ? 1 : 0;
            Str body = str_slice(ln, is_c ? ((isize)sizeof("COLS\t") - 1) : ((isize)sizeof("ROW\t") - 1), ln.len);
            for (i32 sc = 0; sc < max_c; ++sc) {
                Cut tc = str_cut(body, '\t');
                body = tc.ok ? tc.tail : STR_EMPTY;
                on_field(ctx, is_c, r_idx, sc, tc.head, (!is_c && tc.head.len == 2 && tc.head.data[0] == '\\' && tc.head.data[1] == 'N') ? 1 : 0);
                if (!tc.ok) break;
            }
            if (!is_c) r_idx++;
        }
    }
    if (out_rows) *out_rows = r_idx;
    return got_meta;
}
typedef struct { NoteSqlEval *ev; Arena *sc; } NsqlePrevSink;
static b32 nsqle_ps_meta(void *ctx, i32 rc, i64 rr, const Str *mf, i32 nf, i32 *out_mc, i64 *out_mr) {
    (void)mf;
    (void)nf;
    NoteSqlEval *ev = ((NsqlePrevSink *)ctx)->ev;
    *out_mc = ev->col_count = i32_clamp(0, rc, NSQLE_PREV_MAX_COLS);
    *out_mr = NSQLE_PREV_MAX_ROWS;
    ev->total_rows = i64_max(0, rr);
    return 1;
}
static void nsqle_ps_field(void *ctx, b32 is_c, i64 r_idx, i32 c, Str val, b32 is_n) {
    NsqlePrevSink *p = (NsqlePrevSink *)ctx;
    if (is_c) nsql_unesc_copy(p->ev->col_names[c], NSQLE_COL_CAP, p->sc, val);
    else {
        p->ev->cell_null[r_idx][c] = is_n ? 1u : 0u;
        if (is_n) p->ev->cells[r_idx][c][0] = 0;
        else nsql_unesc_copy(p->ev->cells[r_idx][c], NSQLE_CELL_CAP, p->sc, val);
    }
}
static b32 nsqle_parse_plugin_preview(NoteSqlEval *ev, Str reply, Arena *avoid) {
    Arena *const conf[1] = { avoid };
    ArenaTemp sc = scratch_begin(avoid ? conf : 0, avoid ? 1 : 0);
    NsqlePrevSink sink = { ev, sc.arena };
    i64 nrows = 0;
    b32 ok = nsql_parse_tsv_reply(reply, &sink, nsqle_ps_meta, nsqle_ps_field, &nrows);
    ev->row_count = (i32)nrows;
    scratch_end(sc);
    if (!ok) return 0;
    ev->prev_kind = (ev->col_count == 1 && ev->row_count == 1 && ev->total_rows == 1) ? NSQLE_KIND_SCALAR : NSQLE_KIND_TABLE;
    return 1;
}
static void nsql_eval_run_live(NoteApp *app, NoteSqliteState *sv) {
    NoteSqlEval *ev = nsql_eval_ensure(sv);
    if (!ev) return;
    ev->eval_pending = 0;
    nsql_eval_reset_preview(ev);
    Str raw = str_trim(textbox_str(&sv->sql_box)), first_tok = STR_EMPTY;
    u8 cls = nsqle_classify_input(raw, &first_tok);
    if (cls == NSQLE_CLS_EMPTY) return;
    if (cls == NSQLE_CLS_MUTATING || cls == NSQLE_CLS_MULTI) {
        ev->prev_kind = NSQLE_KIND_HINT;
        cstr_copy_cstr(ev->msg, NSQLE_ERR_CAP, (cls == NSQLE_CLS_MUTATING) ? "Press Run to modify the database" : "Press Run to execute multiple statements");
        return;
    }
    ev->is_expr = (cls == NSQLE_CLS_EXPR) ? 1 : 0;
    if (!sv->live_plugin || !app) {
        nsqle_eval_fallback(sv, ev, raw, cls);
        return;
    }
    Str clean = nsqle_strip_trailing_semi(raw);
    ArenaTemp sc = scratch_begin(0, 0);
    NoteExpBuf pay = {0};
    note_exp_buf_fmt(&pay, "%s\n%d\n", sv->db_path, NSQLE_PREV_QUERY_LIM);
    if (cls == NSQLE_CLS_EXPR) {
        note_exp_buf_cstr(&pay, "SELECT (");
        note_exp_buf_put(&pay, clean.data, clean.len);
        note_exp_buf_cstr(&pay, ") AS result");
    } else {
        note_exp_buf_put(&pay, clean.data, clean.len);
        if (str_eq_nocase(first_tok, STR("SELECT")) && !nsqle_scan_outside_quotes(clean, STR("LIMIT"), 0, 0)) {
            note_exp_buf_fmt(&pay, " LIMIT %d", NSQLE_PREV_QUERY_LIM);
        }
    }
    Str reply = STR_EMPTY;
    char *err = arena_push(sc.arena, char, NSQLE_ERR_CAP);
    b32 ok = !pay.oom && nsql_plugin_call(app, STR("query"), str_make(pay.data, pay.len), sc.arena, &reply, err, NSQLE_ERR_CAP);
    note_exp_buf_free(&pay);
    if (ok && nsqle_parse_plugin_preview(ev, reply, sc.arena)) ev->msg[0] = 0;
    else {
        ev->prev_kind = NSQLE_KIND_ERROR;
        cstr_copy_cstr(ev->msg, NSQLE_ERR_CAP, err[0] ? err : "Incomplete expression");
    }
    scratch_end(sc);
}
static void nsql_eval_tick(NoteApp *app, NoteSqliteState *sv, f64 now_sec) {
    NoteSqlEval *ev = nsql_eval_ensure(sv);
    if (!ev || !ev->eval_pending) return;
    if (now_sec <= 0.0 || ev->dirty_since_sec <= 0.0 || (now_sec - ev->dirty_since_sec) >= NSQLE_DEBOUNCE_SEC) {
        nsql_eval_run_live(app, sv);
    } else if (app) app->animating = 1;
}

/* ---- Syntax-Highlighted Single-Line SQL TextBox & Preview Strip ---- */

static void nsql_draw_syn_sql_box(NoteUi *ui, NoteSqliteState *sv, Rect tb_r, b32 focused) {
    NoteSqlEval *ev = nsql_eval_ensure(sv);
    if (ev) ev->last_tb_rect = tb_r;
    TextBox *tb = &sv->sql_box;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    const OS_Input *inp = ui->f.inp;
    f32 z = ui->f.scale;
    Str ph = STR("SQL query or expression (e.g. 1 + 2 * 3, SELECT * FROM ...)");
    b32 ime_active = (focused && inp && inp->ime_active && inp->ime_len > 0) ? 1 : 0;
    b32 clicked = 0;
    if (tb->len > 0 && !ime_active) {
        UiStyle trans_st = *ui->f.style;
        trans_st.text = rgba(0, 0, 0, 0);
        UiFrame tb_f = ui->f;
        tb_f.style = &trans_st;
        clicked = ui_textbox(&tb_f, tb_r, tb, ph, focused);
    } else clicked = ui_textbox(&ui->f, tb_r, tb, ph, focused);
    if (clicked) {
        sv->sub_focus = NSQL_FOCUS_SQL;
        ui->app->focus = FOCUS_EDITOR;
        ui->app->anchors.textbox_clicked = 1;
        *ui->f.needs_redraw = 1;
    }
    if (tb->len <= 0 || ime_active) return;

    i32 px = ui_font_px(z, UI_TB_FONT_PX), pad_x = ui_sc(z, UI_TB_PAD_X, UI_BTN_PAD_X_MIN);
    i32 clip_x = ui_sc(z, UI_TB_CLIP_X, UI_CHECK_INS_MIN), caret_pad = ui_sc(z, UI_TB_CARET_PAD, UI_CHECK_INS_MIN);
    i32 caret_w = i32_max(1, (i32)(z + UI_CARET_ROUND));
    i32 ty = tb_r.y + (tb_r.h - os_font_metrics(OS_FONT_REGULAR, px).line_height) / 2, tx = tb_r.x + pad_x - tb->scroll_x;
    Rect inner_clip = rect_make(tb_r.x + clip_x, tb_r.y + 1, i32_max(0, tb_r.w - clip_x * 2), i32_max(0, tb_r.h - 2));
    if (inner_clip.w <= 0 || inner_clip.h <= 0) return;

    Str src = textbox_str(tb);
    SynSpan *spans = arena_push(&ui->app->frame, SynSpan, NSQLE_SYN_SPAN_CAP);
    i32 scnt = syn_tokenize(src, SYN_LANG_SQL, spans, NSQLE_SYN_SPAN_CAP);
    canvas_push_clip(c, inner_clip);
    isize cur = 0;
    for (i32 i = 0; i <= scnt; ++i) {
        isize seg_s = (i < scnt) ? (isize)spans[i].start : src.len;
        if (seg_s > cur) {
            i32 sx = tx + os_text_width(OS_FONT_REGULAR, px, str_slice(src, 0, cur));
            draw_text(c, OS_FONT_REGULAR, px, sx, ty, str_slice(src, cur, seg_s), th->text);
        }
        if (i < scnt) {
            isize se = isize_clamp(seg_s, (isize)spans[i].end, src.len);
            if (se > seg_s) {
                SynTokKind k = spans[i].kind;
                Color col = (k < SYN_KIND_COUNT && th->syn[k].a > 0) ? th->syn[k] : th->text;
                i32 sx = tx + os_text_width(OS_FONT_REGULAR, px, str_slice(src, 0, seg_s));
                draw_text(c, OS_FONT_REGULAR, px, sx, ty, str_slice(src, seg_s, se), col);
            }
            cur = se;
        }
    }
    if (focused) {
        i32 cx = tx + os_text_width(OS_FONT_REGULAR, px, str_make(tb->buf, tb->cursor));
        draw_rect_fill(c, rect_make(cx, tb_r.y + caret_pad, caret_w, i32_max(UI_CARET_MIN_H, tb_r.h - caret_pad * 2)),
                       th->caret.a > 0 ? th->caret : th->text);
    }
    canvas_pop_clip(c);
}
static void nsql_draw_preview_strip(NoteUi *ui, NoteSqliteState *sv, Rect prev_r, NoteSqliteMetrics m) {
    if (prev_r.w <= m.pad * 2 || prev_r.h < NSQLE_PREV_ROW_MIN_H) return;
    NoteSqlEval *ev = nsql_eval_ensure(sv);
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    i32 rh = ui_sc(ui->f.scale, NSQLE_PREV_ROW_H_DP, NSQLE_PREV_ROW_MIN_H);
    draw_rect_fill(c, prev_r, th->bg);
    draw_rect_outline(c, prev_r, th->bar_border, 1);
    Rect inner = rect_pad_xy(rect_pad(prev_r, 1), m.pad, 2);
    if (inner.w <= 0 || inner.h <= 0) return;

    if (!ev || ev->prev_kind != NSQLE_KIND_SCALAR) {
        Str msg = (!ev || ev->prev_kind == NSQLE_KIND_EMPTY)
                      ? STR("Live preview: type an expression (1 + 2 * 3) or SELECT query")
                      : ((ev->prev_kind == NSQLE_KIND_HINT || ev->prev_kind == NSQLE_KIND_ERROR)
                             ? str_from_cstr(ev->msg)
                             : ((ev->col_count <= 0 || ev->row_count <= 0) ? STR("(0 rows)") : STR_EMPTY));
        if (msg.len > 0) {
            nsql_draw_ell_text(c, rect_get_top(inner, i32_min(rh, inner.h)), 0, OS_FONT_REGULAR, m.f11, msg, th->muted_text);
            return;
        }
    } else {
        Str val_s = ev->cell_null[0][0] ? STR("NULL") : str_from_cstr(ev->cells[0][0]);
        Str line = ev->is_expr ? str_fmt(&ui->app->frame, "= %.*s", (i32)val_s.len, val_s.cdata)
                               : str_fmt(&ui->app->frame, "%s = %.*s", ev->col_names[0][0] ? ev->col_names[0] : "result", (i32)val_s.len, val_s.cdata);
        Rect sr = rect_get_top(inner, i32_min(rh + 2, inner.h));
        draw_rect_fill(c, sr, rgba(th->success_fg.r, th->success_fg.g, th->success_fg.b, NSQLE_PREV_OK_BG_A));
        nsql_draw_ell_text(c, sr, m.pad, OS_FONT_BOLD, m.f12, line, th->success_fg);
        return;
    }

    i32 nc = ev->col_count;
    Str sum = (ev->total_rows >= NSQLE_PREV_QUERY_LIM)
                  ? str_fmt(&ui->app->frame, "(%lld+ rows)", ev->total_rows)
                  : str_fmt(&ui->app->frame, "(%lld %s)", ev->total_rows, ev->total_rows == 1 ? "row" : "rows");
    i32 sum_w = os_text_width(OS_FONT_REGULAR, m.f11, sum) + m.pad * 2;
    i32 tbl_w = i32_max(NSQLE_PREV_COL_MIN_W, inner.w - sum_w), col_w = i32_clamp(NSQLE_PREV_COL_MIN_W, tbl_w / nc, NSQLE_PREV_COL_MAX_W);
    Rect rem = inner, hdr_r = rect_cut_top(&rem, i32_min(rh, rem.h));
    draw_rect_fill(c, hdr_r, rgba(th->bar_border.r, th->bar_border.g, th->bar_border.b, NSQLE_PREV_HDR_BG_A));
    if (hdr_r.w > sum_w + NSQLE_PREV_COL_MIN_W) nsql_draw_ell_text(c, rect_get_right(hdr_r, sum_w), m.pad, OS_FONT_REGULAR, m.f11, sum, th->muted_text);
    for (i32 ci = 0; ci < nc; ++ci) {
        Rect cr = rect_make(hdr_r.x + ci * col_w, hdr_r.y, i32_min(col_w, i32_max(0, tbl_w - ci * col_w)), hdr_r.h);
        if (cr.w <= m.pad) break;
        nsql_draw_ell_text(c, cr, 2, OS_FONT_BOLD, m.f11, str_from_cstr(ev->col_names[ci]), th->muted_text);
    }
    i32 max_rows = i32_min(ev->row_count, NSQLE_PREV_MAX_DRAW);
    for (i32 ri = 0; ri < max_rows && rem.h >= NSQLE_PREV_ROW_MIN_H - 2; ++ri) {
        Rect rr = rect_cut_top(&rem, i32_min(rh, rem.h));
        if (ri > 0) draw_rect_fill(c, rect_get_top(rr, 1), rgba(th->bar_border.r, th->bar_border.g, th->bar_border.b, NSQLE_PREV_DIV_A));
        for (i32 ci = 0; ci < nc; ++ci) {
            Rect cr = rect_make(rr.x + ci * col_w, rr.y, i32_min(col_w, i32_max(0, tbl_w - ci * col_w)), rr.h);
            if (cr.w <= m.pad) break;
            b32 is_n = ev->cell_null[ri][ci] ? 1 : 0;
            nsql_draw_ell_text(c, cr, 2, OS_FONT_REGULAR, m.f11, is_n ? STR("NULL") : str_from_cstr(ev->cells[ri][ci]), is_n ? th->muted_text : th->text);
        }
    }
}
#ifndef NSQL_HAS_BAR_BTN_TIP
#define nsql_bar_btn_tip(ui, row, gap, fpx, lbl, en, act, acc, tip) nsql_bar_btn((ui), (row), (gap), (fpx), (lbl), (en), (act), (acc))
#else
#define nsql_bar_btn_tip nsql_bar_btn
#endif
static void nsql_draw_sql_console_polished(NoteUi *ui, NoteSqliteState *sv, Rect sql_r) {
    SwCanvas *c = ui->f.c;
    NoteSqliteMetrics m = nsql_metrics(ui);
    nsql_eval_tick(ui->app, sv, ui->now_sec);
    note_surface_begin(c, NOTE_WT_DOCK_PANEL, STR("sqlite_sql"), sql_r, UI_WF_ALLOW_TEXT_CLIP);
    draw_rect_fill(c, sql_r, ui->th->bar_bg);
    draw_rect_fill(c, rect_get_top(sql_r, 1), ui->th->bar_border);
    Rect rem = rect_make(sql_r.x, sql_r.y + 1, sql_r.w, i32_max(1, sql_r.h - 1));
    Rect hrow = nsql_cut_hdr_row(c, ui->th, &rem, m.hdr_h, m.pad);

    i32 tw = os_text_width(OS_FONT_BOLD, m.f12, STR("SQL")) + m.pad;
    if (hrow.w > tw) nsql_draw_ell_text(c, rect_cut_left(&hrow, tw), 0, OS_FONT_BOLD, m.f12, STR("SQL"), ui->th->text);
    if (nsql_bar_btn_tip(ui, &hrow, m.gap, m.f11, STR("Run"), 1, 1, 1, "Execute SQL statement (Ctrl+Enter)")) nsql_run_sql(ui->app, sv);
    if (nsql_bar_btn_tip(ui, &hrow, m.gap, m.f11, STR("Clear"), sv->sql_box.len > 0, 0, 0, "Clear SQL input")) {
        textbox_clear(&sv->sql_box);
        sv->err_msg[0] = 0;
        nsql_eval_mark_dirty(sv, ui->now_sec);
    }
    if (hrow.w >= hrow.h) {
        Rect cr = rect_cut_right(&hrow, hrow.h);
        UiBtnResult cres = ui_icon_button(&ui->f, cr, DRAW_ICON_CLOSE, 1, 0, 0, 1);
        if (cres.hovered) {
            ui->app->anchors.hit_tooltip = 1;
            note_set_hover_tooltip(ui->app, STR("Close SQL console"), cr.x + cr.w / 2, cr.y + cr.h, 1, ui->now_sec);
        }
        if (cres.clicked) {
            sv->show_sql = 0;
            if (sv->sub_focus == NSQL_FOCUS_SQL) sv->sub_focus = NSQL_FOCUS_GRID;
            *ui->f.needs_redraw = 1;
        }
    }
    if (sv->info_msg[0] && hrow.w > m.pad * 2) nsql_draw_ell_text(c, hrow, m.pad, OS_FONT_REGULAR, m.f11, str_from_cstr(sv->info_msg), ui->th->muted_text);

    Rect body = rect_pad_xy(rem, m.pad, m.gap);
    if (sv->err_msg[0] && body.h > NSQL_ERR_BANNER_MIN_H * 2) {
        Rect er = rect_cut_bottom(&body, i32_min(ui_sc(ui->f.scale, NSQL_ERR_BANNER_H_DP, NSQL_ERR_BANNER_MIN_H), body.h / 2));
        (void)rect_cut_bottom(&body, m.gap);
        draw_rect_fill(c, er, rgba(ui->th->danger_fg.r, ui->th->danger_fg.g, ui->th->danger_fg.b, NSQL_ERR_BG_A));
        nsql_draw_ell_text(c, er, m.pad, OS_FONT_REGULAR, m.f11, str_from_cstr(sv->err_msg), ui->th->danger_fg);
    }
    i32 in_h = i32_min(ui_sc(ui->f.scale, NSQLE_INPUT_H_DP, NSQLE_INPUT_MIN_H), body.h);
    if (body.w > m.pad * 2 && in_h >= NSQLE_INPUT_MIN_H - NSQLE_INPUT_TOL) {
        nsql_draw_syn_sql_box(ui, sv, rect_cut_top(&body, in_h), sv->sub_focus == NSQL_FOCUS_SQL);
    }
    if (body.h > m.gap + NSQLE_PREV_ROW_MIN_H) {
        (void)rect_cut_top(&body, m.gap);
        nsql_draw_preview_strip(ui, sv, body, m);
    }
    note_surface_end(c);
}
