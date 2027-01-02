#pragma once

/*
 * app/note_sqlite_ac.h — Syntactically Intelligent, Current-DB-Aware SQLite Autocomplete (Pure C11).
 * Included by app/note_sqlite_ui.c. Zero libc/POSIX, Win64 -Wstack-usage=4096 safe, verify-ui clean.
 */

enum {
    NSQLAC_MAX_ITEMS     = 64,
    NSQLAC_VIS_ROWS      = 8,
    NSQLAC_LABEL_CAP     = 64,
    NSQLAC_KIND_CAP      = 8,
    NSQLAC_DETAIL_CAP    = 48,
    NSQLAC_MAX_ALIASES   = 16,
    NSQLAC_MAX_REFS      = 16,
    NSQLAC_TOK_HIST      = 3,
    NSQLAC_ROW_MIN_H     = 20,
    NSQLAC_POP_MIN_W     = 200,
    NSQLAC_POP_MAX_W     = 380,
    NSQLAC_PAD_MIN       = 4,
    NSQLAC_GAP_MIN       = 2,
    NSQLAC_SHADOW_LAYERS = 4,
    NSQLAC_SHADOW_ALPHA  = 42,
    NSQLAC_BADGE_PAD_MUL = 8,
    NSQLAC_ELL_PAD_MUL   = 6,
    NSQLAC_SCORE_PREFIX  = 1000,
    NSQLAC_SCORE_EXACT   = 120,
    NSQLAC_SCORE_SUBSTR  = 200,
    NSQLAC_SCORE_PRI_HI  = 60,
    NSQLAC_SCORE_PRI_MID = 30,
    NSQLAC_SCORE_PRI_LO  = 10,
    NSQLAC_CTX_STMT      = 0,
    NSQLAC_CTX_DOT       = 1,
    NSQLAC_CTX_TABLE     = 2,
    NSQLAC_CTX_PRAGMA    = 3,
    NSQLAC_CTX_EXPR      = 4,
    NSQLAC_CTX_CLAUSE    = 5,
    NSQLAC_TK_WORD       = 1,
    NSQLAC_TK_QUOTED     = 2,
    NSQLAC_TK_PUNCT      = 3,
};

static const f32 NSQLAC_ROW_H_DP = 22.0f;
static const f32 NSQLAC_POP_MIN_DP = 220.0f;
static const f32 NSQLAC_POP_MAX_DP = 380.0f;
static const f32 NSQLAC_PAD_DP = 4.0f;

typedef struct {
    char label[NSQLAC_LABEL_CAP];
    char kind[NSQLAC_KIND_CAP];
    char detail[NSQLAC_DETAIL_CAP];
    i32  score;
} NoteSqlAcItem;

typedef struct {
    b32           open;
    b32           manual;
    b32           dismissed;
    isize         tok_start;
    isize         tok_end;
    i32           count;
    i32           sel;
    i32           scroll;
    Rect          last_pop_rect;
    NoteSqlAcItem items[NSQLAC_MAX_ITEMS];
} NoteSqlAc;

typedef struct {
    Str text;
    u8  kind;
} NsqlAcTok;

typedef struct {
    Str alias;
    i32 obj_idx;
} NsqlAcAlias;

typedef struct {
    NsqlAcAlias aliases[NSQLAC_MAX_ALIASES];
    i32         alias_count;
    i32         ref_objs[NSQLAC_MAX_REFS];
    i32         ref_count;
} NsqlAcScope;

static NoteSqlAc *nsql_ac_ensure(NoteSqliteState *sv) {
    NoteSqlEval *ev = nsql_eval_ensure(sv);
    if (!ev) return 0;
    if (!ev->ac_state) ev->ac_state = os_mem_calloc(1u, sizeof(NoteSqlAc));
    return (NoteSqlAc *)ev->ac_state;
}

static const NoteSqlAc *nsql_ac_get(const NoteSqliteState *sv) {
    const NoteSqlEval *ev = sv ? (const NoteSqlEval *)sv->eval_state : 0;
    return ev ? (const NoteSqlAc *)ev->ac_state : 0;
}

static void nsql_ac_close(NoteSqliteState *sv) {
    NoteSqlAc *ac = (sv && sv->eval_state) ? (NoteSqlAc *)((NoteSqlEval *)sv->eval_state)->ac_state : 0;
    if (!ac) return;
    ac->open = 0;
    ac->manual = 0;
    ac->last_pop_rect = rect_make(0, 0, 0, 0);
}

static void nsql_ac_dismiss(NoteSqliteState *sv) {
    NoteSqlAc *ac = nsql_ac_ensure(sv);
    if (!ac) return;
    ac->open = 0;
    ac->manual = 0;
    ac->dismissed = 1;
    ac->last_pop_rect = rect_make(0, 0, 0, 0);
}

static b32 nsql_ac_is_open(const NoteSqliteState *sv) {
    const NoteSqlAc *ac = nsql_ac_get(sv);
    return (sv && sv->show_sql && sv->sub_focus == NSQL_FOCUS_SQL && ac && ac->open && ac->count > 0) ? 1 : 0;
}

static b32 nsql_ac_blocks_mouse(const NoteSqliteState *sv, i32 mx, i32 my) {
    if (!nsql_ac_is_open(sv)) return 0;
    const NoteSqlAc *ac = nsql_ac_get(sv);
    return (ac && ac->last_pop_rect.w > 0 && ac->last_pop_rect.h > 0 &&
            ui_region_contains(ac->last_pop_rect, mx, my)) ? 1 : 0;
}

/* ---- SQL Context Lexer & Alias Extractor ---- */

static inline b32 nsqlac_is_ident_ch(u8 c) {
    return ascii_is_alnum(c) || c == '_';
}

static i32 nsqlac_find_obj(const NoteSqliteState *sv, Str name) {
    if (!sv || name.len <= 0) return IDX_NONE;
    for (i32 i = 0; i < sv->obj_count; ++i) {
        if (!cstr_eq(sv->objs[i].type, "table") && !cstr_eq(sv->objs[i].type, "view")) continue;
        if (str_eq_nocase(str_from_cstr(sv->objs[i].name), name)) return i;
    }
    return IDX_NONE;
}

static b32 nsqlac_next_tok(Str s, isize *io_pos, NsqlAcTok *out) {
    isize p = nsqle_skip_ws_comments(s, *io_pos);
    if (p >= s.len) {
        *io_pos = p;
        return 0;
    }
    u8 ch = s.data[p];
    if (ch == '\'' || ch == '"' || ch == '`' || ch == '[') {
        u8 cl = (ch == '[') ? (u8)']' : ch;
        isize start = p + 1;
        p++;
        while (p < s.len) {
            if (s.data[p] == cl) {
                if (ch != '[' && p + 1 < s.len && s.data[p + 1] == cl) p += 2;
                else break;
            } else p++;
        }
        out->text = str_slice(s, start, p);
        if (p < s.len && s.data[p] == cl) p++;
        out->kind = (ch == '\'') ? NSQLAC_TK_PUNCT : NSQLAC_TK_QUOTED;
        *io_pos = p;
        return 1;
    }
    if (nsqlac_is_ident_ch(ch)) {
        isize start = p;
        while (p < s.len && nsqlac_is_ident_ch(s.data[p])) p++;
        out->text = str_slice(s, start, p);
        out->kind = NSQLAC_TK_WORD;
        *io_pos = p;
        return 1;
    }
    isize start = p++;
    if (p < s.len) {
        u8 c2 = s.data[p];
        if ((ch == '|' && c2 == '|') || (ch == '!' && c2 == '=') ||
            (ch == '<' && (c2 == '=' || c2 == '>')) || (ch == '>' && c2 == '=')) p++;
    }
    out->text = str_slice(s, start, p);
    out->kind = NSQLAC_TK_PUNCT;
    *io_pos = p;
    return 1;
}

static b32 nsqlac_is_clause_kw(Str w) {
    static const char *const kStop[] = {
        "WHERE", "JOIN", "LEFT", "RIGHT", "INNER", "OUTER", "CROSS", "NATURAL",
        "ON", "USING", "SET", "GROUP", "ORDER", "HAVING", "LIMIT", "OFFSET",
        "UNION", "EXCEPT", "INTERSECT", "VALUES", "SELECT", "FROM", "AND", "OR",
        "AS", "BY", "INTO", "WHEN", "THEN", "ELSE", "END", "CASE", "ASC", "DESC",
    };
    for (isize i = 0; i < countof(kStop); ++i) {
        if (str_eq_nocase(w, str_from_cstr(kStop[i]))) return 1;
    }
    return 0;
}

static void nsqlac_scope_add_ref(NsqlAcScope *sc, i32 obj_idx) {
    if (obj_idx < 0 || sc->ref_count >= NSQLAC_MAX_REFS) return;
    for (i32 i = 0; i < sc->ref_count; ++i) {
        if (sc->ref_objs[i] == obj_idx) return;
    }
    sc->ref_objs[sc->ref_count++] = obj_idx;
}

static void nsqlac_scope_add_alias(NsqlAcScope *sc, Str alias, i32 obj_idx) {
    if (obj_idx < 0 || alias.len <= 0 || sc->alias_count >= NSQLAC_MAX_ALIASES) return;
    for (i32 i = 0; i < sc->alias_count; ++i) {
        if (str_eq_nocase(sc->aliases[i].alias, alias)) {
            sc->aliases[i].obj_idx = obj_idx;
            return;
        }
    }
    sc->aliases[sc->alias_count++] = (NsqlAcAlias){ alias, obj_idx };
}

static void nsqlac_parse_scope(const NoteSqliteState *sv, Str stmt, NsqlAcScope *out) {
    mem_zero(out, sizeof(*out));
    isize pos = 0;
    b32 expect_tbl = 0;
    b32 in_from_list = 0;
    i32 paren_depth = 0;
    NsqlAcTok tok = {0};
    while (nsqlac_next_tok(stmt, &pos, &tok)) {
        if (tok.kind == NSQLAC_TK_PUNCT) {
            if (str_eq(tok.text, STR("("))) paren_depth++;
            else if (str_eq(tok.text, STR(")"))) paren_depth = i32_max(0, paren_depth - 1);
            else if (in_from_list && paren_depth == 0 && str_eq(tok.text, STR(","))) expect_tbl = 1;
            else expect_tbl = 0;
            continue;
        }
        if (expect_tbl && (tok.kind == NSQLAC_TK_WORD || tok.kind == NSQLAC_TK_QUOTED)) {
            expect_tbl = 0;
            i32 oi = nsqlac_find_obj(sv, tok.text);
            if (oi >= 0) {
                nsqlac_scope_add_ref(out, oi);
                isize save = pos;
                NsqlAcTok nxt = {0};
                if (nsqlac_next_tok(stmt, &pos, &nxt)) {
                    if (nxt.kind == NSQLAC_TK_WORD && str_eq_nocase(nxt.text, STR("AS"))) {
                        NsqlAcTok al = {0};
                        if (nsqlac_next_tok(stmt, &pos, &al) &&
                            (al.kind == NSQLAC_TK_WORD || al.kind == NSQLAC_TK_QUOTED)) {
                            nsqlac_scope_add_alias(out, al.text, oi);
                        } else pos = save;
                    } else if ((nxt.kind == NSQLAC_TK_WORD || nxt.kind == NSQLAC_TK_QUOTED) &&
                               !(nxt.kind == NSQLAC_TK_WORD && nsqlac_is_clause_kw(nxt.text))) {
                        nsqlac_scope_add_alias(out, nxt.text, oi);
                    } else {
                        pos = save;
                    }
                }
            }
            continue;
        }
        if (tok.kind == NSQLAC_TK_WORD) {
            if (str_eq_nocase(tok.text, STR("FROM"))) {
                expect_tbl = 1;
                in_from_list = 1;
            } else if (str_eq_nocase(tok.text, STR("JOIN")) || str_eq_nocase(tok.text, STR("UPDATE"))) {
                expect_tbl = 1;
                in_from_list = 0;
            } else if (nsqlac_is_clause_kw(tok.text)) {
                in_from_list = 0;
            }
        }
    }
}

static b32 nsqlac_cursor_in_str_or_cmt(Str sql, isize cursor, isize *out_stmt_s, isize *out_stmt_e) {
    isize stmt_s = 0, stmt_e = sql.len;
    b32 in_sq = 0, in_dq = 0, in_lc = 0, in_bc = 0, blocked = 0;
    for (isize i = 0; i < sql.len; ++i) {
        if (i == cursor) blocked = (in_sq || in_lc || in_bc) ? 1 : 0;
        u8 c = sql.data[i];
        u8 nx = (i + 1 < sql.len) ? sql.data[i + 1] : 0;
        if (in_lc) {
            if (c == '\n') in_lc = 0;
        } else if (in_bc) {
            if (c == '*' && nx == '/') {
                in_bc = 0;
                i++;
            }
        } else if (in_sq) {
            if (c == '\'') {
                if (nx == '\'') i++;
                else in_sq = 0;
            }
        } else if (in_dq) {
            if (c == '"') {
                if (nx == '"') i++;
                else in_dq = 0;
            }
        } else {
            if (c == '-' && nx == '-') {
                in_lc = 1;
                i++;
            } else if (c == '/' && nx == '*') {
                in_bc = 1;
                i++;
            } else if (c == '\'') in_sq = 1;
            else if (c == '"') in_dq = 1;
            else if (c == ';') {
                if (i < cursor) stmt_s = i + 1;
                else if (stmt_e == sql.len) stmt_e = i;
            }
        }
    }
    if (cursor >= sql.len) blocked = (in_sq || in_lc || in_bc) ? 1 : 0;
    *out_stmt_s = stmt_s;
    *out_stmt_e = stmt_e;
    return blocked;
}

static u8 nsqlac_classify_ctx(b32 has_dot, Str qual, const NsqlAcTok *prev, i32 pcnt) {
    if (has_dot && qual.len > 0) return NSQLAC_CTX_DOT;
    if (pcnt <= 0) return NSQLAC_CTX_STMT;
    const NsqlAcTok *p0 = &prev[0];
    const NsqlAcTok *p1 = (pcnt >= 2) ? &prev[1] : 0;
    if (p0->kind == NSQLAC_TK_PUNCT && str_eq(p0->text, STR("(")) && p1 && p1->kind == NSQLAC_TK_WORD &&
        (str_eq_nocase(p1->text, STR("table_info")) || str_eq_nocase(p1->text, STR("index_list")) ||
         str_eq_nocase(p1->text, STR("foreign_key_list")))) {
        return NSQLAC_CTX_TABLE;
    }
    if (p0->kind == NSQLAC_TK_WORD && str_eq_nocase(p0->text, STR("PRAGMA"))) return NSQLAC_CTX_PRAGMA;
    if (p0->kind == NSQLAC_TK_WORD) {
        static const char *const kTblKw[] = { "FROM", "JOIN", "INTO", "UPDATE", "TABLE", "EXISTS" };
        for (isize i = 0; i < countof(kTblKw); ++i) {
            if (str_eq_nocase(p0->text, str_from_cstr(kTblKw[i]))) return NSQLAC_CTX_TABLE;
        }
        if (str_eq_nocase(p0->text, STR("BY")) && p1 && p1->kind == NSQLAC_TK_WORD &&
            (str_eq_nocase(p1->text, STR("ORDER")) || str_eq_nocase(p1->text, STR("GROUP")))) {
            return NSQLAC_CTX_EXPR;
        }
        static const char *const kExprKw[] = {
            "SELECT", "DISTINCT", "WHERE", "AND", "OR", "NOT", "ON", "SET", "HAVING",
            "CASE", "WHEN", "THEN", "ELSE", "BETWEEN", "LIKE", "GLOB", "IN",
        };
        for (isize i = 0; i < countof(kExprKw); ++i) {
            if (str_eq_nocase(p0->text, str_from_cstr(kExprKw[i]))) return NSQLAC_CTX_EXPR;
        }
    }
    if (p0->kind == NSQLAC_TK_PUNCT) {
        static const char *const kExprOp[] = {
            ",", "(", "=", "<", ">", "+", "-", "*", "/", "%", "!", "||", "!=", "<>", "<=", ">=",
        };
        for (isize i = 0; i < countof(kExprOp); ++i) {
            if (str_eq(p0->text, str_from_cstr(kExprOp[i]))) return NSQLAC_CTX_EXPR;
        }
    }
    return NSQLAC_CTX_CLAUSE;
}

/* ---- Candidate Scoring & Population ---- */

static i32 nsqlac_match_score(Str label, Str prefix, i32 pri_bonus) {
    if (prefix.len <= 0) return NSQLAC_SCORE_PREFIX + pri_bonus;
    if (str_starts_with_nocase(label, prefix)) {
        i32 exact = (label.len == prefix.len) ? NSQLAC_SCORE_EXACT : 0;
        return NSQLAC_SCORE_PREFIX + exact + pri_bonus - (i32)isize_min(label.len - prefix.len, NSQLAC_LABEL_CAP);
    }
    if (str_contains_nocase(label, prefix)) {
        return NSQLAC_SCORE_SUBSTR + pri_bonus - (i32)isize_min(label.len, NSQLAC_LABEL_CAP);
    }
    return IDX_NONE;
}

static void nsqlac_add_item(NoteSqlAc *ac, Str label, const char *kind, Str detail, Str prefix, i32 pri_bonus) {
    if (!ac || label.len <= 0) return;
    i32 sc = nsqlac_match_score(label, prefix, pri_bonus);
    if (sc < 0) return;
    for (i32 i = 0; i < ac->count; ++i) {
        if (str_eq_nocase(str_from_cstr(ac->items[i].label), label) && cstr_eq(ac->items[i].kind, kind)) {
            if (sc > ac->items[i].score) ac->items[i].score = sc;
            return;
        }
    }
    NoteSqlAcItem it = {0};
    cstr_copy(it.label, NSQLAC_LABEL_CAP, label);
    cstr_copy_cstr(it.kind, NSQLAC_KIND_CAP, kind);
    cstr_copy(it.detail, NSQLAC_DETAIL_CAP, detail);
    it.score = sc;
    if (ac->count < NSQLAC_MAX_ITEMS) {
        i32 pos = ac->count++;
        while (pos > 0 && ac->items[pos - 1].score < it.score) {
            ac->items[pos] = ac->items[pos - 1];
            pos--;
        }
        ac->items[pos] = it;
    } else if (it.score > ac->items[NSQLAC_MAX_ITEMS - 1].score) {
        i32 pos = NSQLAC_MAX_ITEMS - 1;
        while (pos > 0 && ac->items[pos - 1].score < it.score) {
            ac->items[pos] = ac->items[pos - 1];
            pos--;
        }
        ac->items[pos] = it;
    }
}

static void nsqlac_add_list(NoteSqlAc *ac, const char *const *list, isize n, const char *kind, Str prefix, i32 pri) {
    for (isize i = 0; i < n; ++i) nsqlac_add_item(ac, str_from_cstr(list[i]), kind, STR_EMPTY, prefix, pri);
}

static void nsqlac_add_obj_cols(NoteSqlAc *ac, const SqlBtObject *obj, Str prefix, i32 pri) {
    if (!obj) return;
    Str tname = str_from_cstr(obj->name);
    for (i32 c = 0; c < obj->col_count; ++c) {
        if (obj->col_names[c][0]) nsqlac_add_item(ac, str_from_cstr(obj->col_names[c]), "COL", tname, prefix, pri);
    }
}

static void nsql_ac_refresh(NoteSqliteState *sv, b32 manual_trigger) {
    NoteSqlAc *ac = nsql_ac_ensure(sv);
    if (!ac) return;
    if (!sv || !sv->show_sql || sv->sub_focus != NSQL_FOCUS_SQL) {
        nsql_ac_close(sv);
        return;
    }
    if (manual_trigger) ac->dismissed = 0;
    if (ac->dismissed && !manual_trigger) {
        ac->open = 0;
        return;
    }

    Str sql = textbox_str(&sv->sql_box);
    isize cursor = isize_clamp(0, sv->sql_box.cursor, sql.len);
    isize stmt_s = 0, stmt_e = sql.len;
    if (nsqlac_cursor_in_str_or_cmt(sql, cursor, &stmt_s, &stmt_e)) {
        nsql_ac_close(sv);
        return;
    }

    isize tok_s = cursor;
    while (tok_s > stmt_s && nsqlac_is_ident_ch(sql.data[tok_s - 1])) tok_s--;
    Str prefix = str_slice(sql, tok_s, cursor);
    b32 has_dot = 0;
    Str qual = STR_EMPTY;
    isize ctx_end = tok_s;
    if (tok_s > stmt_s && sql.data[tok_s - 1] == '.') {
        has_dot = 1;
        isize q_end = tok_s - 1, q_s = q_end;
        if (q_end > stmt_s && sql.data[q_end - 1] == '"') {
            q_end--;
            q_s = q_end;
            while (q_s > stmt_s && sql.data[q_s - 1] != '"') q_s--;
            qual = str_slice(sql, q_s, q_end);
            ctx_end = (q_s > stmt_s) ? (q_s - 1) : stmt_s;
        } else {
            while (q_s > stmt_s && nsqlac_is_ident_ch(sql.data[q_s - 1])) q_s--;
            qual = str_slice(sql, q_s, q_end);
            ctx_end = q_s;
        }
    }

    if (!manual_trigger && prefix.len <= 0 && !has_dot) {
        nsql_ac_close(sv);
        return;
    }

    NsqlAcTok prev[NSQLAC_TOK_HIST];
    mem_zero(prev, sizeof(prev));
    i32 pcnt = 0;
    Str before = str_slice(sql, stmt_s, ctx_end);
    isize lpos = 0;
    NsqlAcTok t = {0};
    while (nsqlac_next_tok(before, &lpos, &t)) {
        for (i32 k = NSQLAC_TOK_HIST - 1; k > 0; --k) prev[k] = prev[k - 1];
        prev[0] = t;
        if (pcnt < NSQLAC_TOK_HIST) pcnt++;
    }

    ArenaTemp sc = scratch_begin(0, 0);
    NsqlAcScope *scope = arena_push(sc.arena, NsqlAcScope, 1);
    nsqlac_parse_scope(sv, str_slice(sql, stmt_s, stmt_e), scope);

    ac->count = 0;
    ac->tok_start = tok_s;
    ac->tok_end = cursor;
    u8 ctx = nsqlac_classify_ctx(has_dot, qual, prev, pcnt);

    static const char *const kStmts[] = {
        "SELECT", "INSERT INTO", "UPDATE", "DELETE FROM", "WITH", "CREATE TABLE",
        "ALTER TABLE", "DROP TABLE", "CREATE INDEX", "PRAGMA", "EXPLAIN QUERY PLAN",
    };
    static const char *const kPragmas[] = {
        "table_info(", "index_list(", "foreign_key_list(", "integrity_check",
        "journal_mode", "page_size", "user_version", "table_list", "database_list",
    };
    static const char *const kFuncs[] = {
        "COUNT(", "SUM(", "AVG(", "MIN(", "MAX(", "COALESCE(", "IFNULL(", "NULLIF(",
        "LENGTH(", "SUBSTR(", "LOWER(", "UPPER(", "TRIM(", "REPLACE(", "INSTR(",
        "TYPEOF(", "HEX(", "QUOTE(", "PRINTF(", "ABS(", "ROUND(", "RANDOM()",
        "DATETIME(", "DATE(", "TIME(", "STRFTIME(", "JSON_EXTRACT(", "GROUP_CONCAT(", "TOTAL(",
    };
    static const char *const kExprKws[] = {
        "DISTINCT", "AS", "FROM", "WHERE", "ORDER BY", "GROUP BY", "LIMIT", "OFFSET",
        "JOIN", "LEFT JOIN", "INNER JOIN", "ON", "AND", "OR", "NOT", "IN", "IS NULL",
        "IS NOT NULL", "LIKE", "GLOB", "BETWEEN", "CASE", "WHEN", "THEN", "ELSE",
        "END", "ASC", "DESC", "NULL", "CAST(",
    };

    if (ctx == NSQLAC_CTX_DOT) {
        i32 oi = IDX_NONE;
        for (i32 i = 0; i < scope->alias_count; ++i) {
            if (str_eq_nocase(scope->aliases[i].alias, qual)) {
                oi = scope->aliases[i].obj_idx;
                break;
            }
        }
        if (oi < 0) oi = nsqlac_find_obj(sv, qual);
        if (oi >= 0 && oi < sv->obj_count) nsqlac_add_obj_cols(ac, &sv->objs[oi], prefix, NSQLAC_SCORE_PRI_HI);
    } else if (ctx == NSQLAC_CTX_STMT) {
        nsqlac_add_list(ac, kStmts, countof(kStmts), "KW", prefix, NSQLAC_SCORE_PRI_HI);
    } else if (ctx == NSQLAC_CTX_PRAGMA) {
        nsqlac_add_list(ac, kPragmas, countof(kPragmas), "KW", prefix, NSQLAC_SCORE_PRI_HI);
    } else if (ctx == NSQLAC_CTX_TABLE) {
        for (i32 i = 0; i < sv->obj_count; ++i) {
            b32 is_tbl = cstr_eq(sv->objs[i].type, "table");
            b32 is_vw = cstr_eq(sv->objs[i].type, "view");
            if (!is_tbl && !is_vw) continue;
            nsqlac_add_item(ac, str_from_cstr(sv->objs[i].name), is_tbl ? "TBL" : "VIEW",
                            STR_EMPTY, prefix, is_tbl ? NSQLAC_SCORE_PRI_HI : NSQLAC_SCORE_PRI_MID);
        }
        nsqlac_add_item(ac, STR("sqlite_master"), "TBL", STR_EMPTY, prefix, NSQLAC_SCORE_PRI_LO);
    } else {
        i32 col_pri = (ctx == NSQLAC_CTX_EXPR) ? NSQLAC_SCORE_PRI_HI : NSQLAC_SCORE_PRI_MID;
        i32 fn_pri  = (ctx == NSQLAC_CTX_EXPR) ? NSQLAC_SCORE_PRI_MID : NSQLAC_SCORE_PRI_LO;
        i32 kw_pri  = (ctx == NSQLAC_CTX_EXPR) ? NSQLAC_SCORE_PRI_LO : NSQLAC_SCORE_PRI_HI;
        if (scope->ref_count > 0) {
            for (i32 i = 0; i < scope->ref_count; ++i) nsqlac_add_obj_cols(ac, &sv->objs[scope->ref_objs[i]], prefix, col_pri);
        } else if (sql_obj_h_is_valid(sv->sel_obj) && (i32)sv->sel_obj.v - 1 < sv->obj_count &&
                   (cstr_eq(sv->objs[sv->sel_obj.v - 1].type, "table") || cstr_eq(sv->objs[sv->sel_obj.v - 1].type, "view"))) {
            nsqlac_add_obj_cols(ac, &sv->objs[sv->sel_obj.v - 1], prefix, col_pri);
        }
        nsqlac_add_list(ac, kFuncs, countof(kFuncs), "FN", prefix, fn_pri);
        nsqlac_add_list(ac, kExprKws, countof(kExprKws), "KW", prefix, kw_pri);
    }
    scratch_end(sc);

    if (ac->count <= 0 || (!manual_trigger && ac->count == 1 && prefix.len > 0 &&
                           str_eq_nocase(str_from_cstr(ac->items[0].label), prefix))) {
        nsql_ac_close(sv);
        return;
    }
    ac->open = 1;
    ac->manual = manual_trigger ? 1 : 0;
    ac->sel = i32_clamp(0, ac->sel, ac->count - 1);
    if (ac->sel < ac->scroll) ac->scroll = ac->sel;
    if (ac->sel >= ac->scroll + NSQLAC_VIS_ROWS) ac->scroll = ac->sel - NSQLAC_VIS_ROWS + 1;
    ac->scroll = i32_clamp(0, ac->scroll, i32_max(0, ac->count - NSQLAC_VIS_ROWS));
}

static void nsql_ac_move_sel(NoteSqliteState *sv, i32 delta) {
    NoteSqlAc *ac = nsql_ac_ensure(sv);
    if (!ac || !ac->open || ac->count <= 0) return;
    ac->sel = (ac->sel + delta + ac->count) % ac->count;
    if (ac->sel < ac->scroll) ac->scroll = ac->sel;
    if (ac->sel >= ac->scroll + NSQLAC_VIS_ROWS) ac->scroll = ac->sel - NSQLAC_VIS_ROWS + 1;
    ac->scroll = i32_clamp(0, ac->scroll, i32_max(0, ac->count - NSQLAC_VIS_ROWS));
}

static b32 nsql_ac_accept(NoteSqliteState *sv, i32 idx, f64 now_sec) {
    NoteSqlAc *ac = nsql_ac_ensure(sv);
    if (!ac || !ac->open || idx < 0 || idx >= ac->count) return 0;
    Str ins = str_from_cstr(ac->items[idx].label);
    TextBox *tb = &sv->sql_box;
    isize lo = isize_clamp(0, ac->tok_start, tb->len);
    isize hi = isize_clamp(lo, ac->tok_end, tb->len);
    if (hi > lo) (void)textbox_delete_range(tb, lo, hi);
    else {
        tb->cursor = lo;
        textbox_clear_sel(tb);
    }
    (void)textbox_insert(tb, ins.data, ins.len);
    sv->err_msg[0] = 0;
    nsql_ac_close(sv);
    ac->dismissed = 0;
    nsql_eval_mark_dirty(sv, now_sec);
    return 1;
}

/* ---- Keyboard Integration for SQL Console (AC + History + Execution) ---- */

static b32 nsql_ac_handle_sql_input(NoteApp *app, NoteSqliteState *sv, const OS_Input *inp, b32 *out_redraw) {
    if (!app || !sv || !inp) return 0;
    b32 ac_open = nsql_ac_is_open(sv);
    for (isize i = 0; !inp->ime_active && i < inp->key_count; ++i) {
        OS_Key k = inp->keys[i].key;
        u32 mods = inp->keys[i].mods;
        b32 ctrl = (mods & OS_MOD_CTRL) != 0u;
        if (k == OS_KEY_RETURN && ctrl) {
            nsql_ac_close(sv);
            nsql_run_sql(app, sv);
            if (out_redraw) *out_redraw = 1;
            return 1;
        }
        if (k == OS_KEY_SPACE && ctrl) {
            nsql_ac_refresh(sv, 1);
            if (out_redraw) *out_redraw = 1;
            return 1;
        }
        if (ac_open) {
            if (k == OS_KEY_ESCAPE) {
                nsql_ac_dismiss(sv);
                if (out_redraw) *out_redraw = 1;
                return 1;
            }
            if (k == OS_KEY_UP || k == OS_KEY_DOWN) {
                nsql_ac_move_sel(sv, (k == OS_KEY_UP) ? -1 : 1);
                if (out_redraw) *out_redraw = 1;
                return 1;
            }
            if (k == OS_KEY_TAB || k == OS_KEY_RETURN) {
                const NoteSqlAc *ac = nsql_ac_get(sv);
                if (ac && nsql_ac_accept(sv, ac->sel, app->last_time_sec)) {
                    if (out_redraw) *out_redraw = 1;
                    return 1;
                }
            }
        } else {
            if (k == OS_KEY_ESCAPE) {
                sv->sub_focus = NSQL_FOCUS_GRID;
                if (out_redraw) *out_redraw = 1;
                return 1;
            }
            if ((k == OS_KEY_UP || k == OS_KEY_DOWN) &&
                nsql_eval_step_history(sv, (k == OS_KEY_UP) ? -1 : 1, app->last_time_sec)) {
                nsql_ac_close(sv);
                if (out_redraw) *out_redraw = 1;
                return 1;
            }
        }
    }

    isize prev_cur = sv->sql_box.cursor;
    b32 submit = 0;
    b32 ch = textbox_handle_input(&sv->sql_box, inp, &app->frame, &submit);
    if (ch) {
        sv->err_msg[0] = 0;
        nsql_eval_mark_dirty(sv, app->last_time_sec);
        NoteSqlAc *ac = nsql_ac_ensure(sv);
        if (ac) ac->dismissed = 0;
        nsql_ac_refresh(sv, 0);
    } else if (sv->sql_box.cursor != prev_cur && nsql_ac_is_open(sv)) {
        nsql_ac_refresh(sv, 0);
    }
    if (submit) {
        nsql_ac_close(sv);
        nsql_run_sql(app, sv);
    }
    if ((ch || submit || sv->sql_box.cursor != prev_cur) && out_redraw) *out_redraw = 1;
    return 1;
}

/* ---- Anchored Autocomplete Popup Renderer (0 verify-ui violations) ---- */

static void nsql_ac_draw(NoteUi *ui, NoteSqliteState *sv, Rect pane_r) {
    if (!ui || !ui->app || !sv) return;
    if (!nsql_ac_is_open(sv)) {
        NoteSqlAc *ac = (sv->eval_state) ? (NoteSqlAc *)((NoteSqlEval *)sv->eval_state)->ac_state : 0;
        if (ac) ac->last_pop_rect = rect_make(0, 0, 0, 0);
        return;
    }
    NoteSqlEval *ev = (NoteSqlEval *)sv->eval_state;
    NoteSqlAc *ac = (NoteSqlAc *)ev->ac_state;
    Rect tb_r = ev->last_tb_rect;
    if (tb_r.w <= 0 || tb_r.h <= 0) return;

    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;
    NoteSqliteMetrics m = nsql_metrics(ui);
    i32 row_h = ui_sc(z, NSQLAC_ROW_H_DP, NSQLAC_ROW_MIN_H);
    i32 pad = ui_sc(z, NSQLAC_PAD_DP, NSQLAC_PAD_MIN);
    i32 vis = i32_min(ac->count, NSQLAC_VIS_ROWS);
    i32 pop_h = vis * row_h + pad * 2;
    i32 min_w = ui_sc(z, NSQLAC_POP_MIN_DP, NSQLAC_POP_MIN_W);
    i32 max_w = i32_min(ui_sc(z, NSQLAC_POP_MAX_DP, NSQLAC_POP_MAX_W), i32_max(min_w, pane_r.w - pad * 2));
    i32 want_w = min_w;
    for (i32 i = ac->scroll; i < i32_min(ac->count, ac->scroll + vis); ++i) {
        Str lb = str_from_cstr(ac->items[i].label);
        Str rk = ac->items[i].detail[0]
                     ? str_fmt(&ui->app->frame, "%s \xC2\xB7 %s", ac->items[i].detail, ac->items[i].kind)
                     : str_from_cstr(ac->items[i].kind);
        i32 rw = os_text_width(OS_FONT_BOLD, m.f11, lb) + os_text_width(OS_FONT_REGULAR, m.f11, rk) + pad * NSQLAC_BADGE_PAD_MUL;
        if (rw > want_w) want_w = rw;
    }
    i32 pop_w = i32_clamp(i32_min(min_w, max_w), want_w, max_w);

    i32 tb_px = ui_font_px(z, UI_TB_FONT_PX);
    i32 tb_pad_x = ui_sc(z, UI_TB_PAD_X, UI_BTN_PAD_X_MIN);
    Str src = textbox_str(&sv->sql_box);
    isize anc_pos = isize_clamp(0, ac->tok_start, src.len);
    i32 ax = tb_r.x + tb_pad_x - sv->sql_box.scroll_x +
             os_text_width(OS_FONT_REGULAR, tb_px, str_slice(src, 0, anc_pos));
    i32 pop_x = i32_clamp(pane_r.x + pad, ax, i32_max(pane_r.x + pad, pane_r.x + pane_r.w - pop_w - pad));
    i32 above_y = tb_r.y - pop_h - NSQLAC_GAP_MIN;
    i32 below_y = tb_r.y + tb_r.h + NSQLAC_GAP_MIN;
    i32 pop_y = (above_y >= pane_r.y + pad) ? above_y : below_y;
    pop_y = i32_clamp(pane_r.y + pad, pop_y, i32_max(pane_r.y + pad, pane_r.y + pane_r.h - pop_h - pad));
    Rect pop_r = rect_make(pop_x, pop_y, pop_w, i32_min(pop_h, i32_max(row_h + pad * 2, pane_r.h - pad * 2)));
    ac->last_pop_rect = pop_r;

    if (ui->f.allow_input && ui->f.inp) {
        b32 over_pop = ui_region_contains(pop_r, ui->f.inp->mouse_x, ui->f.inp->mouse_y);
        b32 over_tb = ui_region_contains(tb_r, ui->f.inp->mouse_x, ui->f.inp->mouse_y);
        if (ui->f.inp->btn_pressed[OS_MBTN_LEFT] && !over_pop && !over_tb) {
            nsql_ac_dismiss(sv);
            *ui->f.needs_redraw = 1;
            return;
        }
        if (over_pop && ac->count > NSQLAC_VIS_ROWS && ui->f.inp->scroll_y != 0.0f) {
            i32 step = (ui->f.inp->scroll_y > 0.0f) ? 1 : -1;
            ac->scroll = i32_clamp(0, ac->scroll + step, ac->count - NSQLAC_VIS_ROWS);
            *ui->f.needs_redraw = 1;
        }
    }

    UI_VERIFY_LAYER(c, UI_LAYER_OVERLAY);
    note_surface_begin(c, NOTE_WT_POPOVER, STR("sqlite_ac"), pop_r, UI_WF_NONE);
    draw_soft_shadow(c, pop_r, NSQLAC_SHADOW_LAYERS, NSQLAC_SHADOW_ALPHA);
    draw_rect_fill(c, pop_r, th->bar_bg);
    draw_rect_outline(c, pop_r, th->bar_border, 1);

    Rect list_r = rect_pad(pop_r, pad);
    i32 clicked = IDX_NONE;
    canvas_push_clip(c, list_r);
    for (i32 vi = 0; vi < vis && ac->scroll + vi < ac->count; ++vi) {
        i32 idx = ac->scroll + vi;
        Rect rr = rect_make(list_r.x, list_r.y + vi * row_h, list_r.w, row_h);
        if (rr.y + rr.h > list_r.y + list_r.h) break;
        const NoteSqlAcItem *it = &ac->items[idx];
        Str rlbl = it->detail[0]
                       ? str_fmt(&ui->app->frame, "%s \xC2\xB7 %s", it->detail, it->kind)
                       : str_from_cstr(it->kind);
        char eb[NSQLAC_LABEL_CAP];
        i32 rk_w = os_text_width(OS_FONT_REGULAR, m.f11, rlbl);
        Str fit = ui_ellipsize_text(str_from_cstr(it->label), (idx == ac->sel) ? OS_FONT_BOLD : OS_FONT_REGULAR,
                                    m.f11, i32_max(1, rr.w - rk_w - pad * NSQLAC_ELL_PAD_MUL), eb, (isize)sizeof(eb));
        UiBtnResult rres = ui_list_row(&ui->f, rr, fit, rlbl, m.f11, idx == ac->sel, 1);
        if (rres.clicked) clicked = idx;
    }
    canvas_pop_clip(c);
    note_surface_end(c);
    UI_VERIFY_LAYER(c, UI_LAYER_CONTENT);

    if (clicked >= 0 && nsql_ac_accept(sv, clicked, ui->now_sec)) {
        *ui->f.needs_redraw = 1;
    }
}
