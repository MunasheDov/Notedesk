/*
 * plugins/sqlite_plugin.c — Native SQLite 3 Workbench Plugin for NoteDesk.
 *
 * Hosted inside isolated bin/notedesk-guest via C-FFI ABI (include/notedesk_plugin.h).
 * Dynamically loads libsqlite3.so.0 / libsqlite3.so (Linux) or sqlite3.dll / winsqlite3.dll
 * (Win64) at runtime — zero build-time sqlite3.h dependency, zero libc/POSIX headers.
 */

#include "base/base.h"
#include "base/base_str.h"
#include "include/notedesk_plugin.h"

#ifdef _WIN32
__declspec(dllimport) void *__stdcall LoadLibraryW(const u16 *name);
__declspec(dllimport) void *__stdcall GetProcAddress(void *mod, const char *name);
__declspec(dllimport) i32   __stdcall FreeLibrary(void *mod);
__declspec(dllimport) i32   __stdcall QueryPerformanceCounter(i64 *out_cnt);
__declspec(dllimport) i32   __stdcall QueryPerformanceFrequency(i64 *out_freq);
#else
#include "base/base_dl.h"
#endif

/* ---- SQLite 3 ABI Constants & Opaque Handles ---- */

typedef struct sqlite3      sqlite3;
typedef struct sqlite3_stmt sqlite3_stmt;
typedef i32 (*SqExecCb)(void *, i32, char **, char **);

enum {
    SQ_OK               = 0,
    SQ_ROW              = 100,
    SQ_DONE             = 101,
    SQ_OPEN_READONLY    = 0x00000001,
    SQ_OPEN_READWRITE   = 0x00000002,
    SQ_BLOB             = 4,
    SQ_NULL             = 5,
    SQ_BUSY_TIMEOUT_MS  = 3000,
    SQ_DEFAULT_MAX_ROWS = 1000,
    SQ_MAX_ROWS_CAP     = 100000,
    SQ_META_RESERVE     = 128,
    SQ_STACK_BUF_CAP    = 1024,
    SQ_PRAGMA_PK_COL    = 5,
    SQ_MASTER_COL_SQL   = 3,
    SQ_CLOCK_MONOTONIC  = 1,
    SQ_HEX_DIGIT_OFFSET = 10,
    SQ_HEX_NIBBLE_SHIFT = 4,
    SQ_HEX_ESCAPE_LEN   = 3,
    SQ_NS_PER_HUNDREDTH = 10000,
    SQ_NS_PER_SEC       = 1000000000,
};

#ifndef _WIN32
typedef struct {
    isize tv_sec;
    isize tv_nsec;
} SqTimespec;
#endif

typedef struct {
    void *lib;
    void *libc_lib;
    b32   loaded;
    i32         (*fn_open_v2)(const char *filename, sqlite3 **pp_db, i32 flags, const char *vfs);
    i32         (*fn_close_v2)(sqlite3 *db);
    i32         (*fn_busy_timeout)(sqlite3 *db, i32 ms);
    const char *(*fn_errmsg)(sqlite3 *db);
    i32         (*fn_exec)(sqlite3 *db, const char *sql, SqExecCb cb, void *arg, char **errmsg);
    i32         (*fn_prepare_v2)(sqlite3 *db, const char *sql, i32 n_byte,
                                 sqlite3_stmt **pp_stmt, const char **pz_tail);
    i32         (*fn_step)(sqlite3_stmt *stmt);
    i32         (*fn_finalize)(sqlite3_stmt *stmt);
    i32         (*fn_column_count)(sqlite3_stmt *stmt);
    const char *(*fn_column_name)(sqlite3_stmt *stmt, i32 col);
    i32         (*fn_column_type)(sqlite3_stmt *stmt, i32 col);
    const u8   *(*fn_column_text)(sqlite3_stmt *stmt, i32 col);
    i32         (*fn_column_bytes)(sqlite3_stmt *stmt, i32 col);
    i64         (*fn_column_int64)(sqlite3_stmt *stmt, i32 col);
    i32         (*fn_changes)(sqlite3 *db);
    i32         (*fn_total_changes)(sqlite3 *db);
    i32         (*fn_db_readonly)(sqlite3 *db, const char *db_name);
    void       *(*fn_malloc)(i32 n);
    void        (*fn_free)(void *p);
#ifndef _WIN32
    i32         (*fn_clock_gettime)(i32 clk_id, SqTimespec *ts);
    i32         (*fn_dlclose)(void *handle);
#endif
} SqApi;

static SqApi g_sq;
/* ---- Runtime Dynamic Library Loader (Zero Build-Time sqlite3.h) ---- */
static void sq_set_err(char *err_buf, u32 err_cap, const char *msg) {
    if (!err_buf || err_cap == 0u) return;
    cstr_copy_cstr(err_buf, (isize)err_cap, msg ? msg : "sqlite plugin error");
}

static i32 sq_ret_err(i32 code, char *err_buf, u32 err_cap, const char *msg) {
    sq_set_err(err_buf, err_cap, msg);
    return code;
}

static void sq_unload_libs(void) {
#ifdef _WIN32
    if (g_sq.lib) (void)FreeLibrary(g_sq.lib);
#else
    if (g_sq.fn_dlclose) {
        if (g_sq.lib) (void)g_sq.fn_dlclose(g_sq.lib);
        if (g_sq.libc_lib) (void)g_sq.fn_dlclose(g_sq.libc_lib);
    }
#endif
    mem_zero(&g_sq, sizeof(g_sq));
}

typedef struct { void **dst; const char *name; b32 req; } SqSym;

static b32 sq_resolve_sym(void *lib, const char *name, void **dst) {
#ifdef _WIN32
    *dst = GetProcAddress(lib, name);
#else
    DlSym entry = { dst, name, 1 };
    (void)dl_load_syms(lib, &entry, 1);
#endif
    return *dst != 0;
}

static b32 sq_ensure_loaded(char *err_buf, u32 err_cap) {
    if (g_sq.loaded) return 1;
    mem_zero(&g_sq, sizeof(g_sq));

#ifdef _WIN32
    static const u16 kDllPrimary[]  = { 's', 'q', 'l', 'i', 't', 'e', '3', '.', 'd', 'l', 'l', 0 };
    static const u16 kDllFallback[] = { 'w', 'i', 'n', 's', 'q', 'l', 'i', 't', 'e', '3', '.', 'd', 'l', 'l', 0 };
    g_sq.lib = LoadLibraryW(kDllPrimary);
    if (!g_sq.lib) g_sq.lib = LoadLibraryW(kDllFallback);
    if (!g_sq.lib) return (b32)(sq_ret_err(0, err_buf, err_cap, "failed to load sqlite3.dll (or winsqlite3.dll)"));
#else
    static const char *const kSqLibs[] = { "libsqlite3.so.0", "libsqlite3.so" };
    g_sq.lib = dl_open_any(kSqLibs, countof(kSqLibs));
    if (!g_sq.lib) return (b32)(sq_ret_err(0, err_buf, err_cap, "failed to dlopen libsqlite3.so.0 or libsqlite3.so"));
    static const char *const kLibcLibs[] = { "libc.so.6", "libc.so" };
    g_sq.libc_lib = dl_open_any(kLibcLibs, countof(kLibcLibs));
    if (g_sq.libc_lib) {
        (void)sq_resolve_sym(g_sq.libc_lib, "clock_gettime", (void **)&g_sq.fn_clock_gettime);
        (void)sq_resolve_sym(g_sq.libc_lib, "dlclose", (void **)&g_sq.fn_dlclose);
    }
#endif

    const SqSym syms[] = {
        { (void **)&g_sq.fn_open_v2,       "sqlite3_open_v2",       1 },
        { (void **)&g_sq.fn_close_v2,      "sqlite3_close_v2",      0 },
        { (void **)&g_sq.fn_busy_timeout,  "sqlite3_busy_timeout",  1 },
        { (void **)&g_sq.fn_errmsg,        "sqlite3_errmsg",        1 },
        { (void **)&g_sq.fn_exec,          "sqlite3_exec",          1 },
        { (void **)&g_sq.fn_prepare_v2,    "sqlite3_prepare_v2",    1 },
        { (void **)&g_sq.fn_step,          "sqlite3_step",          1 },
        { (void **)&g_sq.fn_finalize,      "sqlite3_finalize",      1 },
        { (void **)&g_sq.fn_column_count,  "sqlite3_column_count",  1 },
        { (void **)&g_sq.fn_column_name,   "sqlite3_column_name",   1 },
        { (void **)&g_sq.fn_column_type,   "sqlite3_column_type",   1 },
        { (void **)&g_sq.fn_column_text,   "sqlite3_column_text",   1 },
        { (void **)&g_sq.fn_column_bytes,  "sqlite3_column_bytes",  1 },
        { (void **)&g_sq.fn_column_int64,  "sqlite3_column_int64",  1 },
        { (void **)&g_sq.fn_changes,       "sqlite3_changes",       1 },
        { (void **)&g_sq.fn_total_changes, "sqlite3_total_changes", 1 },
        { (void **)&g_sq.fn_db_readonly,   "sqlite3_db_readonly",   0 },
        { (void **)&g_sq.fn_malloc,        "sqlite3_malloc",        1 },
        { (void **)&g_sq.fn_free,          "sqlite3_free",          1 },
    };
    b32 ok = 1;
    for (isize i = 0; i < countof(syms); ++i) {
        if (!sq_resolve_sym(g_sq.lib, syms[i].name, syms[i].dst) && syms[i].req) ok = 0;
    }
    if (!g_sq.fn_close_v2 && !sq_resolve_sym(g_sq.lib, "sqlite3_close", (void **)&g_sq.fn_close_v2)) {
        ok = 0;
    }
    if (!ok) {
        sq_unload_libs();
        return (b32)(sq_ret_err(0, err_buf, err_cap, "sqlite3 library missing required sqlite3_* symbols"));
    }
    g_sq.loaded = 1;
    return 1;
}

static u64 sq_now_ns(void) {
#ifdef _WIN32
    i64 cnt = 0;
    i64 freq = 0;
    if (!QueryPerformanceCounter(&cnt) || !QueryPerformanceFrequency(&freq) || freq <= 0) return 0u;
    u64 sec = (u64)cnt / (u64)freq;
    u64 rem = (u64)cnt % (u64)freq;
    return sec * (u64)SQ_NS_PER_SEC + (rem * (u64)SQ_NS_PER_SEC) / (u64)freq;
#else
    if (g_sq.fn_clock_gettime) {
        SqTimespec ts = {0};
        if (g_sq.fn_clock_gettime(SQ_CLOCK_MONOTONIC, &ts) == 0) {
            return (u64)ts.tv_sec * (u64)SQ_NS_PER_SEC + (u64)ts.tv_nsec;
        }
    }
    return 0u;
#endif
}

/* ---- Output Buffer & Escape / Unescape Framing Helpers ---- */

typedef struct {
    u8 *buf;
    u32 cap;
    u32 len;
    b32 overflow;
} OutBuf;

static void out_char(OutBuf *o, u8 c) {
    if (!o || o->overflow) return;
    if (o->len >= o->cap) o->overflow = 1;
    else o->buf[o->len++] = c;
}

static void out_bytes(OutBuf *o, const void *src, isize n) {
    if (!o || o->overflow || n <= 0) return;
    if (!src || (u32)n > o->cap - o->len) {
        o->overflow = 1;
        return;
    }
    mem_copy(o->buf + o->len, src, (usize)n);
    o->len += (u32)n;
}

static void out_cstr(OutBuf *o, const char *s) {
    if (s) out_bytes(o, s, cstr_len(s));
}

static void out_i64(OutBuf *o, i64 v) {
    char tmp[STR_DIGITS_BUF_CAP];
    out_bytes(o, tmp, cstr_fmt(tmp, (isize)sizeof(tmp), "%lld", v));
}

static void out_escaped(OutBuf *o, const u8 *s, isize n) {
    if (!s || n <= 0) return;
    for (isize i = 0; i < n; ++i) {
        u8 c = s[i];
        if (c == '\\') out_bytes(o, "\\\\", 2);
        else if (c == '\n') out_bytes(o, "\\n", 2);
        else if (c == '\r') out_bytes(o, "\\r", 2);
        else if (c == '\t') out_bytes(o, "\\t", 2);
        else if (c == 0u) out_bytes(o, "\\x00", SQ_HEX_ESCAPE_LEN + 1);
        else out_char(o, c);
    }
}

static void out_escaped_cstr(OutBuf *o, const char *s) {
    if (s) out_escaped(o, (const u8 *)s, cstr_len(s));
}

static void out_tab_esc(OutBuf *o, const char *s) {
    out_char(o, '\t');
    out_escaped_cstr(o, s);
}

static void out_tab_i64(OutBuf *o, i64 v) {
    out_char(o, '\t');
    out_i64(o, v);
}

static i32 sq_hex_val(u8 c) {
    if (c >= '0' && c <= '9') return (i32)(c - '0');
    if (c >= 'a' && c <= 'f') return (i32)(c - 'a') + SQ_HEX_DIGIT_OFFSET;
    if (c >= 'A' && c <= 'F') return (i32)(c - 'A') + SQ_HEX_DIGIT_OFFSET;
    return IDX_NONE;
}

static isize sq_unescape_into(char *dst, isize cap, Str src) {
    isize out = 0;
    for (isize i = 0; i < src.len && out + 1 < cap; ++i) {
        u8 c = src.data[i];
        if (c != '\\' || i + 1 >= src.len) {
            dst[out++] = (char)c;
            continue;
        }
        u8 nx = src.data[++i];
        if (nx == '\\') dst[out++] = '\\';
        else if (nx == 'n') dst[out++] = '\n';
        else if (nx == 'r') dst[out++] = '\r';
        else if (nx == 't') dst[out++] = '\t';
        else if (nx == '0') dst[out++] = '\0';
        else if (nx == 'x' && i + 2 < src.len) {
            i32 hi = sq_hex_val(src.data[i + 1]);
            i32 lo = sq_hex_val(src.data[i + 2]);
            if (hi >= 0 && lo >= 0) {
                dst[out++] = (char)((hi << SQ_HEX_NIBBLE_SHIFT) | lo);
                i += 2;
            } else {
                dst[out++] = (char)nx;
            }
        } else {
            dst[out++] = (char)nx;
        }
    }
    if (cap > 0) dst[out] = 0;
    return out;
}

static Str sq_strip_cr(Str s) {
    if (s.len > 0 && s.data[s.len - 1] == '\r') s.len--;
    return s;
}

/* ---- Database Open / Error / Identifier Helpers ---- */

static i32 sq_fail_db(sqlite3 *db, sqlite3_stmt *stmt, b32 rollback,
                      char *err_buf, u32 err_cap) {
    sq_set_err(err_buf, err_cap, db ? g_sq.fn_errmsg(db) : "sqlite error");
    if (stmt) g_sq.fn_finalize(stmt);
    if (rollback && db) (void)g_sq.fn_exec(db, "ROLLBACK;", 0, 0, 0);
    if (db) g_sq.fn_close_v2(db);
    return ND_ERR_GENERIC;
}

static i32 sq_open_path_db(Str path_str, b32 allow_ro, sqlite3 **out_db, b32 *out_ro,
                           char *err_buf, u32 err_cap) {
    *out_db = 0;
    if (out_ro) *out_ro = 0;
    if (path_str.len <= 0) return sq_ret_err(ND_ERR_INVALID_ARG, err_buf, err_cap, "invalid db_path");
    char stack_path[SQ_STACK_BUF_CAP];
    char *path_cstr = stack_path;
    b32 heap = 0;
    if (path_str.len >= SQ_STACK_BUF_CAP) {
        path_cstr = (char *)g_sq.fn_malloc((i32)(path_str.len + 1));
        if (!path_cstr) return sq_ret_err(ND_ERR_OVERFLOW, err_buf, err_cap, "out of memory copying db_path");
        heap = 1;
    }
    mem_copy(path_cstr, path_str.data, (usize)path_str.len);
    path_cstr[path_str.len] = 0;

    sqlite3 *db = 0;
    i32 rc = g_sq.fn_open_v2(path_cstr, &db, SQ_OPEN_READWRITE, 0);
    if (rc != SQ_OK && allow_ro) {
        if (db) g_sq.fn_close_v2(db);
        db = 0;
        rc = g_sq.fn_open_v2(path_cstr, &db, SQ_OPEN_READONLY, 0);
        if (rc == SQ_OK && out_ro) *out_ro = 1;
    }
    if (heap) g_sq.fn_free(path_cstr);
    if (rc != SQ_OK) return sq_fail_db(db, 0, 0, err_buf, err_cap);
    if (out_ro && !(*out_ro) && g_sq.fn_db_readonly && g_sq.fn_db_readonly(db, "main") == 1) {
        *out_ro = 1;
    }
    (void)g_sq.fn_busy_timeout(db, SQ_BUSY_TIMEOUT_MS);
    *out_db = db;
    return ND_OK;
}

static sqlite3_stmt *sq_prepare_ident_query(sqlite3 *db, const char *prefix,
                                            const char *ident, const char *suffix) {
    char qbuf[SQ_STACK_BUF_CAP];
    StrBuf sb = sb_from_buf(qbuf, (isize)sizeof(qbuf));
    sb_cstr(&sb, prefix);
    sb_char(&sb, '"');
    if (ident) {
        for (const char *p = ident; *p; ++p) {
            if (*p == '"') sb_char(&sb, '"');
            sb_char(&sb, *p);
        }
    }
    sb_char(&sb, '"');
    if (suffix) sb_cstr(&sb, suffix);
    sqlite3_stmt *stmt = 0;
    if (g_sq.fn_prepare_v2(db, qbuf, (i32)sb.len, &stmt, 0) != SQ_OK) {
        if (stmt) g_sq.fn_finalize(stmt);
        return 0;
    }
    return stmt;
}

static b32 sq_is_rowid_col(const char *name) {
    Str s = str_from_cstr(name);
    return str_eq_nocase(s, STR("rowid")) || str_eq_nocase(s, STR("_rowid_")) ||
           str_eq_nocase(s, STR("_nd_rowid_")) || str_eq_nocase(s, STR("oid"));
}

/* ---- Operation 1: "schema" ---- */

static void sq_emit_table_cols(sqlite3 *db, const char *name, OutBuf *out, i32 *out_col_count) {
    *out_col_count = 0;
    sqlite3_stmt *stmt = sq_prepare_ident_query(db, "PRAGMA table_info(", name, ")");
    if (!stmt) return;
    i32 count = 0;
    while (g_sq.fn_step(stmt) == SQ_ROW) {
        const char *cname = (const char *)g_sq.fn_column_text(stmt, 1);
        i64 pk = g_sq.fn_column_int64(stmt, SQ_PRAGMA_PK_COL);
        if (count > 0) out_char(out, ',');
        out_escaped_cstr(out, cname ? cname : "");
        out_bytes(out, pk != 0 ? ":1" : ":0", 2);
        count++;
    }
    g_sq.fn_finalize(stmt);
    *out_col_count = count;
}

static i64 sq_query_row_count(sqlite3 *db, const char *name) {
    sqlite3_stmt *stmt = sq_prepare_ident_query(db, "SELECT COUNT(*) FROM ", name, 0);
    if (!stmt) return IDX_NONE;
    i64 rows = (g_sq.fn_step(stmt) == SQ_ROW) ? g_sq.fn_column_int64(stmt, 0) : IDX_NONE;
    g_sq.fn_finalize(stmt);
    return rows;
}

static i32 sq_op_schema(Str in, u8 *out_data, u32 out_cap, u32 *out_len,
                        char *err_buf, u32 err_cap) {
    Cut first = str_cut(in, '\n');
    sqlite3 *db = 0;
    b32 readonly = 0;
    i32 orc = sq_open_path_db(sq_strip_cr(first.head), 1, &db, &readonly, err_buf, err_cap);
    if (orc != ND_OK) return orc;

    static const char kMasterSql[] =
        "SELECT type, name, tbl_name, COALESCE(sql, '') FROM sqlite_master "
        "WHERE name NOT LIKE 'sqlite_%' "
        "ORDER BY CASE type WHEN 'table' THEN 0 WHEN 'view' THEN 1 "
        "WHEN 'index' THEN 2 ELSE 3 END, name";

    sqlite3_stmt *stmt = 0;
    if (g_sq.fn_prepare_v2(db, kMasterSql, (i32)cstr_len(kMasterSql), &stmt, 0) != SQ_OK) {
        return sq_fail_db(db, stmt, 0, err_buf, err_cap);
    }

    OutBuf out = { out_data, out_cap, 0u, 0 };
    i32 rc = SQ_OK;
    while ((rc = g_sq.fn_step(stmt)) == SQ_ROW) {
        const char *otype = (const char *)g_sq.fn_column_text(stmt, 0);
        const char *oname = (const char *)g_sq.fn_column_text(stmt, 1);
        const char *otbl  = (const char *)g_sq.fn_column_text(stmt, 2);
        const u8   *osql  = g_sq.fn_column_text(stmt, SQ_MASTER_COL_SQL);
        i32 osql_len      = g_sq.fn_column_bytes(stmt, SQ_MASTER_COL_SQL);
        if (!otype) otype = "";
        if (!oname) oname = "";
        if (!otbl)  otbl  = "";

        b32 is_tabular = cstr_eq(otype, "table") || cstr_eq(otype, "view");
        i64 row_count = is_tabular ? sq_query_row_count(db, oname) : 0;

        char cols_stack[SQ_STACK_BUF_CAP];
        OutBuf cols_buf = { (u8 *)cols_stack, (u32)sizeof(cols_stack), 0u, 0 };
        i32 col_count = 0;
        if (is_tabular) sq_emit_table_cols(db, oname, &cols_buf, &col_count);

        out_cstr(&out, "OBJ");
        out_tab_esc(&out, otype);
        out_tab_esc(&out, oname);
        out_tab_esc(&out, otbl);
        out_tab_i64(&out, row_count);
        out_tab_i64(&out, readonly ? 1 : 0);
        out_tab_i64(&out, (i64)col_count);
        out_char(&out, '\t');
        if (is_tabular && !cols_buf.overflow) out_bytes(&out, cols_buf.buf, (isize)cols_buf.len);
        else if (is_tabular) sq_emit_table_cols(db, oname, &out, &col_count);
        out_char(&out, '\t');
        if (osql && osql_len > 0) out_escaped(&out, osql, (isize)osql_len);
        out_char(&out, '\n');
        if (out.overflow) break;
    }

    if (rc != SQ_DONE && !out.overflow) return sq_fail_db(db, stmt, 0, err_buf, err_cap);
    g_sq.fn_finalize(stmt);
    g_sq.fn_close_v2(db);
    if (out.overflow) return sq_ret_err(ND_ERR_OVERFLOW, err_buf, err_cap, "schema output exceeds buffer capacity");
    *out_len = out.len;
    return ND_OK;
}

/* ---- Operation 2: "query" ---- */

static void sq_emit_cell(OutBuf *body, sqlite3_stmt *stmt, i32 col) {
    i32 ctype = g_sq.fn_column_type(stmt, col);
    if (ctype == SQ_NULL) {
        out_bytes(body, "\\N", 2);
    } else if (ctype == SQ_BLOB) {
        i32 nb = g_sq.fn_column_bytes(stmt, col);
        char btxt[SQ_META_RESERVE];
        out_bytes(body, btxt, cstr_fmt(btxt, (isize)sizeof(btxt), "<BLOB %d bytes>", nb));
    } else {
        const u8 *txt = g_sq.fn_column_text(stmt, col);
        i32 nb = g_sq.fn_column_bytes(stmt, col);
        if (txt && nb > 0) out_escaped(body, txt, (isize)nb);
    }
}

static i32 sq_op_query(Str in, u8 *out_data, u32 out_cap, u32 *out_len,
                       char *err_buf, u32 err_cap) {
    if (out_cap <= (u32)SQ_META_RESERVE) {
        return sq_ret_err(ND_ERR_OVERFLOW, err_buf, err_cap, "query output buffer too small");
    }
    Cut c1 = str_cut(in, '\n');
    Cut c2 = c1.ok ? str_cut(c1.tail, '\n') : (Cut){0};
    if (!c1.ok || !c2.ok) {
        return sq_ret_err(ND_ERR_INVALID_ARG, err_buf, err_cap, "query requires db_path\\nmax_rows\\nsql_query");
    }
    i64 max_rows = SQ_DEFAULT_MAX_ROWS;
    if (str_parse_i64(sq_strip_cr(c2.head), &max_rows)) {
        if (max_rows <= 0) max_rows = SQ_DEFAULT_MAX_ROWS;
        if (max_rows > SQ_MAX_ROWS_CAP) max_rows = SQ_MAX_ROWS_CAP;
    }
    sqlite3 *db = 0;
    i32 orc = sq_open_path_db(sq_strip_cr(c1.head), 1, &db, 0, err_buf, err_cap);
    if (orc != ND_OK) return orc;

    u64 t0 = sq_now_ns();
    i32 changes_before = g_sq.fn_total_changes(db);
    OutBuf body = { out_data + SQ_META_RESERVE, out_cap - (u32)SQ_META_RESERVE, 0u, 0 };
    i32 col_count = 0;
    i64 row_count = 0;
    b32 has_rowid = 0;
    b32 wrote_cols = 0;
    const char *cur = c2.tail.cdata;
    isize rem = c2.tail.len;
    while (rem > 0) {
        while (rem > 0 && ascii_is_space((u8)*cur)) {
            cur++;
            rem--;
        }
        if (rem <= 0) break;
        sqlite3_stmt *stmt = 0;
        const char *tail = 0;
        if (g_sq.fn_prepare_v2(db, cur, (i32)rem, &stmt, &tail) != SQ_OK) {
            return sq_fail_db(db, stmt, 0, err_buf, err_cap);
        }
        if (stmt) {
            i32 ncols = g_sq.fn_column_count(stmt);
            if (ncols > 0) {
                body.len = 0u;
                body.overflow = 0;
                col_count = ncols;
                row_count = 0;
                has_rowid = 0;
                wrote_cols = 1;
                out_cstr(&body, "COLS");
                for (i32 c = 0; c < ncols; ++c) {
                    const char *cname = g_sq.fn_column_name(stmt, c);
                    if (cname && sq_is_rowid_col(cname)) has_rowid = 1;
                    out_tab_esc(&body, cname ? cname : "");
                }
                out_char(&body, '\n');
                if (body.overflow) {
                    g_sq.fn_finalize(stmt);
                    g_sq.fn_close_v2(db);
                    return sq_ret_err(ND_ERR_OVERFLOW, err_buf, err_cap, "query columns exceed output buffer");
                }
                while (row_count < max_rows) {
                    i32 src = g_sq.fn_step(stmt);
                    if (src == SQ_ROW) {
                        u32 mark = body.len;
                        out_cstr(&body, "ROW");
                        for (i32 c = 0; c < ncols; ++c) {
                            out_char(&body, '\t');
                            sq_emit_cell(&body, stmt, c);
                        }
                        out_char(&body, '\n');
                        if (body.overflow) {
                            body.len = mark;
                            body.overflow = 0;
                            break;
                        }
                        row_count++;
                    } else if (src == SQ_DONE) {
                        break;
                    } else {
                        return sq_fail_db(db, stmt, 0, err_buf, err_cap);
                    }
                }
            } else {
                i32 src = SQ_OK;
                while ((src = g_sq.fn_step(stmt)) == SQ_ROW) {
                }
                if (src != SQ_DONE) return sq_fail_db(db, stmt, 0, err_buf, err_cap);
            }
            g_sq.fn_finalize(stmt);
        }
        if (!tail || tail <= cur) break;
        rem -= (isize)(tail - cur);
        cur = tail;
    }

    if (!wrote_cols) out_cstr(&body, "COLS\n");
    i32 changes = g_sq.fn_total_changes(db) - changes_before;
    if (changes < 0) changes = g_sq.fn_changes(db);
    u64 t1 = sq_now_ns();
    i64 elapsed_x100 = (t1 >= t0) ? (i64)((t1 - t0) / (u64)SQ_NS_PER_HUNDREDTH) : 0;
    g_sq.fn_close_v2(db);

    char hdr[SQ_META_RESERVE];
    isize hdr_len = cstr_fmt(hdr, (isize)sizeof(hdr), "META\t%d\t%lld\t%d\t%lld\t%d\n",
                             col_count, row_count, changes, elapsed_x100, has_rowid ? 1 : 0);
    if (hdr_len <= 0 || (u32)hdr_len > (u32)SQ_META_RESERVE) {
        return sq_ret_err(ND_ERR_OVERFLOW, err_buf, err_cap, "failed to format query META header");
    }
    mem_copy(out_data, hdr, (usize)hdr_len);
    mem_move(out_data + hdr_len, out_data + SQ_META_RESERVE, (usize)body.len);
    *out_len = (u32)hdr_len + body.len;
    return ND_OK;
}

/* ---- Operation 3: "commit" ---- */

static i32 sq_op_commit(Str in, u8 *out_data, u32 out_cap, u32 *out_len,
                        char *err_buf, u32 err_cap) {
    Cut first = str_cut(in, '\n');
    if (!first.ok) {
        return sq_ret_err(ND_ERR_INVALID_ARG, err_buf, err_cap, "commit requires db_path\\nstmt1\\n...");
    }
    sqlite3 *db = 0;
    i32 orc = sq_open_path_db(sq_strip_cr(first.head), 0, &db, 0, err_buf, err_cap);
    if (orc != ND_OK) return orc;

    i32 changes_before = g_sq.fn_total_changes(db);
    if (g_sq.fn_exec(db, "BEGIN IMMEDIATE;", 0, 0, 0) != SQ_OK) {
        return sq_fail_db(db, 0, 0, err_buf, err_cap);
    }

    Str rem = first.tail;
    while (rem.len > 0) {
        Cut ln = str_cut(rem, '\n');
        rem = ln.ok ? ln.tail : STR_EMPTY;
        Str line = str_trim(sq_strip_cr(ln.head));
        if (line.len == 0) continue;

        char sql_stack[SQ_STACK_BUF_CAP];
        char *sql_buf = sql_stack;
        isize sql_cap = (isize)sizeof(sql_stack);
        b32 sql_heap = 0;
        if (line.len + 1 > sql_cap) {
            sql_cap = line.len + 1;
            sql_buf = (char *)g_sq.fn_malloc((i32)sql_cap);
            if (!sql_buf) {
                (void)g_sq.fn_exec(db, "ROLLBACK;", 0, 0, 0);
                g_sq.fn_close_v2(db);
                return sq_ret_err(ND_ERR_OVERFLOW, err_buf, err_cap, "out of memory unescaping SQL statement");
            }
            sql_heap = 1;
        }
        (void)sq_unescape_into(sql_buf, sql_cap, line);
        i32 erc = g_sq.fn_exec(db, sql_buf, 0, 0, 0);
        if (sql_heap) g_sq.fn_free(sql_buf);
        if (erc != SQ_OK) return sq_fail_db(db, 0, 1, err_buf, err_cap);
    }

    if (g_sq.fn_exec(db, "COMMIT;", 0, 0, 0) != SQ_OK) {
        return sq_fail_db(db, 0, 1, err_buf, err_cap);
    }
    i32 total_changes = g_sq.fn_total_changes(db) - changes_before;
    g_sq.fn_close_v2(db);

    OutBuf out = { out_data, out_cap, 0u, 0 };
    out_cstr(&out, "OK");
    out_tab_i64(&out, (i64)total_changes);
    out_char(&out, '\n');
    if (out.overflow) return sq_ret_err(ND_ERR_OVERFLOW, err_buf, err_cap, "commit output buffer too small");
    *out_len = out.len;
    return ND_OK;
}

/* ---- Exported NoteDesk C-FFI Plugin Entry Points ---- */

ND_EXPORT u32 nd_plugin_api_version(void) {
    return ND_PLUGIN_API_VERSION;
}

ND_EXPORT i32 nd_plugin_info(char *out_ini, u32 out_cap) {
    static const char kInfo[] =
        "name=sqlite\n"
        "version=1.0.0\n"
        "description=SQLite 3 Workbench (Schema, Data Grid, Safe Mode Commit & SQL Console)\n"
        "exts=.sqlite|.sqlite3|.db\n";
    if (!out_ini || out_cap == 0u) return ND_ERR_INVALID_ARG;
    return (i32)cstr_copy_cstr(out_ini, (isize)out_cap, kInfo);
}

ND_EXPORT i32 nd_plugin_call(const char *op,
                             const u8 *in_data, u32 in_len,
                             u8 *out_data, u32 out_cap, u32 *out_len,
                             char *err_buf, u32 err_cap) {
    if (out_len) *out_len = 0u;
    if (!op || !out_len || !out_data) {
        return sq_ret_err(ND_ERR_INVALID_ARG, err_buf, err_cap, "invalid arguments");
    }
    if (!sq_ensure_loaded(err_buf, err_cap)) return ND_ERR_LOAD_FAIL;

    Str in = str_make(in_data, (isize)in_len);
    if (cstr_eq(op, "schema")) return sq_op_schema(in, out_data, out_cap, out_len, err_buf, err_cap);
    if (cstr_eq(op, "query"))  return sq_op_query(in, out_data, out_cap, out_len, err_buf, err_cap);
    if (cstr_eq(op, "commit")) return sq_op_commit(in, out_data, out_cap, out_len, err_buf, err_cap);
    return sq_ret_err(ND_ERR_UNKNOWN_OP, err_buf, err_cap, "unknown sqlite plugin op");
}

ND_EXPORT void nd_plugin_shutdown(void) {
    if (!g_sq.loaded) return;
    sq_unload_libs();
}
