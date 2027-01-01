#pragma once

/*
 * app/note_guest_embed.h — Embedded Isolated Native Plugin Guest & Built-In SQLite Engine.
 *
 * Invoked by `notedesk --guest-mode` (self-re-execed child process) BEFORE any window/font init.
 * Speaks the exact framed NdgReqHdr / NdgRespHdr binary RPC protocol over raw stdin/stdout,
 * loads external C-FFI (.so / .dll) plugins via base/base_dl.h / LoadLibraryW, and serves the
 * built-in "builtin:sqlite" module via runtime-loaded libsqlite3.so.0 / sqlite3.dll.
 * Zero libc/POSIX headers, kit scalar types only, Win64 -Wstack-usage=4096 safe.
 */

#include "base/base_os.h"
#include "include/notedesk_plugin.h"

#ifdef _WIN32
__declspec(dllimport) void *__stdcall LoadLibraryW(const u16 *name);
__declspec(dllimport) void *__stdcall GetProcAddress(void *mod, const char *name);
__declspec(dllimport) i32   __stdcall FreeLibrary(void *mod);
__declspec(dllimport) u32   __stdcall GetLastError(void);
__declspec(dllimport) i32   __stdcall MultiByteToWideChar(u32 cp, u32 flags, const char *src,
                                                          i32 src_len, u16 *dst, i32 dst_cap);
#else
#include "base/base_dl.h"
#endif

typedef struct sqlite3      NdgSqliteDb;
typedef struct sqlite3_stmt NdgSqliteStmt;
typedef i32 (*NdgSqExecCb)(void *, i32, char **, char **);

enum {
    NDGE_MAX_PLUGINS     = 32,
    NDGE_NAME_CAP        = 128,
    NDGE_OP_CAP          = 128,
    NDGE_PATH_CAP        = 1024,
    NDGE_ERR_CAP         = 512,
    NDGE_INFO_CAP        = 16384,
    NDGE_OUT_BUF_CAP     = 4 * 1024 * 1024,
    NDGE_IO_CHUNK        = 65536,
    NDGE_PONG_LEN        = 4,
    NDGE_CP_UTF8         = 65001,

    NDGE_SQ_OK           = 0,
    NDGE_SQ_ROW          = 100,
    NDGE_SQ_DONE         = 101,
    NDGE_SQ_OPEN_RO      = 0x00000001,
    NDGE_SQ_OPEN_RW      = 0x00000002,
    NDGE_SQ_BLOB         = 4,
    NDGE_SQ_NULL         = 5,
    NDGE_SQ_BUSY_MS      = 3000,
    NDGE_SQ_DEF_ROWS     = 1000,
    NDGE_SQ_MAX_ROWS     = 100000,
    NDGE_SQ_META_RES     = 128,
    NDGE_SQ_PRAGMA_PK    = 5,
    NDGE_SQ_MASTER_SQL   = 3,
    NDGE_SQ_HEX_OFF      = 10,
    NDGE_SQ_HEX_SHIFT    = 4,
    NDGE_SQ_HEX_ESC_LEN  = 4,
    NDGE_SQ_NS_HUNDREDTH = 10000,
    NDGE_SQ_QBUF_CAP     = 1024,
    NDGE_SQ_COLS_CAP     = 2048,
};

typedef struct {
    void *lib;
    b32   loaded;
    i32         (*fn_open_v2)(const char *filename, NdgSqliteDb **pp_db, i32 flags, const char *vfs);
    i32         (*fn_close_v2)(NdgSqliteDb *db);
    i32         (*fn_busy_timeout)(NdgSqliteDb *db, i32 ms);
    const char *(*fn_errmsg)(NdgSqliteDb *db);
    i32         (*fn_exec)(NdgSqliteDb *db, const char *sql, NdgSqExecCb cb, void *arg, char **errmsg);
    i32         (*fn_prepare_v2)(NdgSqliteDb *db, const char *sql, i32 n_byte,
                                 NdgSqliteStmt **pp_stmt, const char **pz_tail);
    i32         (*fn_step)(NdgSqliteStmt *stmt);
    i32         (*fn_finalize)(NdgSqliteStmt *stmt);
    i32         (*fn_column_count)(NdgSqliteStmt *stmt);
    const char *(*fn_column_name)(NdgSqliteStmt *stmt, i32 col);
    i32         (*fn_column_type)(NdgSqliteStmt *stmt, i32 col);
    const u8   *(*fn_column_text)(NdgSqliteStmt *stmt, i32 col);
    i32         (*fn_column_bytes)(NdgSqliteStmt *stmt, i32 col);
    i64         (*fn_column_int64)(NdgSqliteStmt *stmt, i32 col);
    i32         (*fn_changes)(NdgSqliteDb *db);
    i32         (*fn_total_changes)(NdgSqliteDb *db);
    i32         (*fn_db_readonly)(NdgSqliteDb *db, const char *db_name);
} NdgeSqApi;

typedef struct {
    b32                  used;
    b32                  is_builtin;
    char                 name[NDGE_NAME_CAP];
    char                 path[NDGE_PATH_CAP];
    void                *lib;
    NdPluginApiVersionFn fn_version;
    NdPluginInfoFn       fn_info;
    NdPluginCallFn       fn_call;
    NdPluginShutdownFn   fn_shutdown;
} NdgeSlot;

typedef struct {
    NdgeSlot  slots[NDGE_MAX_PLUGINS];
    u8       *out_buf;
#ifndef _WIN32
    void     *dl_helper_lib;
    i32       (*fn_dlclose)(void *handle);
    const char *(*fn_dlerror)(void);
#endif
} NdgeHost;

typedef struct {
    u8 *buf;
    u32 cap;
    u32 len;
    b32 overflow;
} NdgeOut;

static NdgeSqApi g_ndge_sq;

/* ---- Runtime Dynamic Library Helpers (Zero Direct POSIX dlopen/dlclose) ---- */

static void ndge_host_init_dl(NdgeHost *h) {
#ifdef _WIN32
    (void)h;
#else
    if (!h || h->dl_helper_lib) return;
    static const char *const kDlLibs[] = { "libc.so.6", "libdl.so.2", "libc.so" };
    h->dl_helper_lib = dl_open_any(kDlLibs, countof(kDlLibs));
    if (h->dl_helper_lib) {
        const DlSym syms[] = {
            DL_OPT_ENTRY(h->fn_dlclose, "dlclose"),
            DL_OPT_ENTRY(h->fn_dlerror, "dlerror"),
        };
        (void)dl_load_syms(h->dl_helper_lib, syms, countof(syms));
    }
#endif
}

static void *ndge_dl_open(NdgeHost *h, const char *path, char *err_buf, isize err_cap) {
    if (!path || !path[0]) return 0;
#ifdef _WIN32
    (void)h;
    ArenaTemp sc = scratch_begin(0, 0);
    u16 *wpath = arena_push(sc.arena, u16, NDGE_PATH_CAP);
    i32 wn = MultiByteToWideChar((u32)NDGE_CP_UTF8, 0u, path, IDX_NONE, wpath, (i32)NDGE_PATH_CAP);
    if (wn <= 0) {
        scratch_end(sc);
        if (err_buf && err_cap > 0) cstr_copy_cstr(err_buf, err_cap, "invalid utf-8 plugin path");
        return 0;
    }
    void *mod = LoadLibraryW(wpath);
    scratch_end(sc);
    if (!mod && err_buf && err_cap > 0) {
        cstr_fmt(err_buf, err_cap, "LoadLibraryW failed err=0x%X", GetLastError());
    }
    return mod;
#else
    const char *names[1] = { path };
    void *lib = dl_open_any(names, 1);
    if (!lib && err_buf && err_cap > 0) {
        ndge_host_init_dl(h);
        const char *msg = (h && h->fn_dlerror) ? h->fn_dlerror() : 0;
        cstr_copy_cstr(err_buf, err_cap, (msg && msg[0]) ? msg : "failed to load shared library");
    }
    return lib;
#endif
}

static b32 ndge_dl_sym(void *lib, const char *name, void **dst) {
    if (!lib || !name || !dst) return 0;
#ifdef _WIN32
    *dst = GetProcAddress(lib, name);
#else
    DlSym entry = { dst, name, 1 };
    (void)dl_load_syms(lib, &entry, 1);
#endif
    return *dst != 0;
}

static void ndge_dl_close(NdgeHost *h, void *lib) {
    if (!lib) return;
#ifdef _WIN32
    (void)h;
    (void)FreeLibrary(lib);
#else
    ndge_host_init_dl(h);
    if (h && h->fn_dlclose) (void)h->fn_dlclose(lib);
#endif
}

/* ---- Built-In SQLite 3 Workbench Module ("builtin:sqlite") ---- */

static i32 ndge_sq_err(i32 code, char *err_buf, u32 err_cap, const char *msg) {
    if (err_buf && err_cap > 0u) {
        cstr_copy_cstr(err_buf, (isize)err_cap, (msg && msg[0]) ? msg : "sqlite error");
    }
    return code;
}

static void ndge_sq_out_ch(NdgeOut *o, u8 c) {
    if (!o || o->overflow) return;
    if (o->len >= o->cap) o->overflow = 1;
    else o->buf[o->len++] = c;
}

static void ndge_sq_out_mem(NdgeOut *o, const void *src, isize n) {
    if (!o || o->overflow || n <= 0) return;
    if (!src || (u32)n > o->cap - o->len) {
        o->overflow = 1;
        return;
    }
    mem_copy(o->buf + o->len, src, (usize)n);
    o->len += (u32)n;
}

static void ndge_sq_out_cstr(NdgeOut *o, const char *s) {
    if (s) ndge_sq_out_mem(o, s, cstr_len(s));
}

static void ndge_sq_out_i64(NdgeOut *o, i64 v) {
    char tmp[STR_DIGITS_BUF_CAP];
    isize n = cstr_fmt(tmp, (isize)sizeof(tmp), "%lld", v);
    ndge_sq_out_mem(o, tmp, n);
}

static void ndge_sq_out_esc(NdgeOut *o, const u8 *s, isize n) {
    if (!s || n <= 0) return;
    for (isize i = 0; i < n; ++i) {
        u8 c = s[i];
        if (c == '\\') ndge_sq_out_mem(o, "\\\\", 2);
        else if (c == '\n') ndge_sq_out_mem(o, "\\n", 2);
        else if (c == '\r') ndge_sq_out_mem(o, "\\r", 2);
        else if (c == '\t') ndge_sq_out_mem(o, "\\t", 2);
        else if (c == 0u) ndge_sq_out_mem(o, "\\x00", NDGE_SQ_HEX_ESC_LEN);
        else ndge_sq_out_ch(o, c);
    }
}

static void ndge_sq_out_tab_esc(NdgeOut *o, const char *s) {
    ndge_sq_out_ch(o, '\t');
    if (s) ndge_sq_out_esc(o, (const u8 *)s, cstr_len(s));
}

static void ndge_sq_out_tab_i64(NdgeOut *o, i64 v) {
    ndge_sq_out_ch(o, '\t');
    ndge_sq_out_i64(o, v);
}

static Str ndge_sq_chomp_cr(Str s) {
    if (s.len > 0 && s.data[s.len - 1] == '\r') s.len--;
    return s;
}

static i32 ndge_sq_hex_nibble(u8 c) {
    if (c >= '0' && c <= '9') return (i32)(c - '0');
    if (c >= 'a' && c <= 'f') return (i32)(c - 'a') + NDGE_SQ_HEX_OFF;
    if (c >= 'A' && c <= 'F') return (i32)(c - 'A') + NDGE_SQ_HEX_OFF;
    return IDX_NONE;
}

static isize ndge_sq_unescape(char *dst, isize cap, Str src) {
    isize w = 0;
    for (isize i = 0; i < src.len && w + 1 < cap; ++i) {
        u8 c = src.data[i];
        if (c != '\\' || i + 1 >= src.len) {
            dst[w++] = (char)c;
            continue;
        }
        u8 nx = src.data[++i];
        if (nx == '\\') dst[w++] = '\\';
        else if (nx == 'n') dst[w++] = '\n';
        else if (nx == 'r') dst[w++] = '\r';
        else if (nx == 't') dst[w++] = '\t';
        else if (nx == '0') dst[w++] = '\0';
        else if (nx == 'x' && i + 2 < src.len) {
            i32 hi = ndge_sq_hex_nibble(src.data[i + 1]);
            i32 lo = ndge_sq_hex_nibble(src.data[i + 2]);
            if (hi >= 0 && lo >= 0) {
                dst[w++] = (char)((hi << NDGE_SQ_HEX_SHIFT) | lo);
                i += 2;
            } else {
                dst[w++] = (char)nx;
            }
        } else {
            dst[w++] = (char)nx;
        }
    }
    if (cap > 0) dst[w] = 0;
    return w;
}

static b32 ndge_sq_ensure_lib(char *err_buf, u32 err_cap) {
    if (g_ndge_sq.loaded) return 1;
    mem_zero(&g_ndge_sq, sizeof(g_ndge_sq));
#ifdef _WIN32
    static const u16 kDll1[] = { 's', 'q', 'l', 'i', 't', 'e', '3', '.', 'd', 'l', 'l', 0 };
    static const u16 kDll2[] = { 'w', 'i', 'n', 's', 'q', 'l', 'i', 't', 'e', '3', '.', 'd', 'l', 'l', 0 };
    g_ndge_sq.lib = LoadLibraryW(kDll1);
    if (!g_ndge_sq.lib) g_ndge_sq.lib = LoadLibraryW(kDll2);
    if (!g_ndge_sq.lib) {
        (void)ndge_sq_err(ND_ERR_LOAD_FAIL, err_buf, err_cap, "failed to load sqlite3.dll or winsqlite3.dll");
        return 0;
    }
#else
    static const char *const kSqLibs[] = { "libsqlite3.so.0", "libsqlite3.so" };
    g_ndge_sq.lib = dl_open_any(kSqLibs, countof(kSqLibs));
    if (!g_ndge_sq.lib) {
        (void)ndge_sq_err(ND_ERR_LOAD_FAIL, err_buf, err_cap, "failed to load libsqlite3.so.0 or libsqlite3.so");
        return 0;
    }
#endif
    typedef struct { void **dst; const char *name; b32 req; } NdgeSqSym;
    const NdgeSqSym syms[] = {
        { (void **)&g_ndge_sq.fn_open_v2,       "sqlite3_open_v2",       1 },
        { (void **)&g_ndge_sq.fn_close_v2,      "sqlite3_close_v2",      0 },
        { (void **)&g_ndge_sq.fn_busy_timeout,  "sqlite3_busy_timeout",  1 },
        { (void **)&g_ndge_sq.fn_errmsg,        "sqlite3_errmsg",        1 },
        { (void **)&g_ndge_sq.fn_exec,          "sqlite3_exec",          1 },
        { (void **)&g_ndge_sq.fn_prepare_v2,    "sqlite3_prepare_v2",    1 },
        { (void **)&g_ndge_sq.fn_step,          "sqlite3_step",          1 },
        { (void **)&g_ndge_sq.fn_finalize,      "sqlite3_finalize",      1 },
        { (void **)&g_ndge_sq.fn_column_count,  "sqlite3_column_count",  1 },
        { (void **)&g_ndge_sq.fn_column_name,   "sqlite3_column_name",   1 },
        { (void **)&g_ndge_sq.fn_column_type,   "sqlite3_column_type",   1 },
        { (void **)&g_ndge_sq.fn_column_text,   "sqlite3_column_text",   1 },
        { (void **)&g_ndge_sq.fn_column_bytes,  "sqlite3_column_bytes",  1 },
        { (void **)&g_ndge_sq.fn_column_int64,  "sqlite3_column_int64",  1 },
        { (void **)&g_ndge_sq.fn_changes,       "sqlite3_changes",       1 },
        { (void **)&g_ndge_sq.fn_total_changes, "sqlite3_total_changes", 1 },
        { (void **)&g_ndge_sq.fn_db_readonly,   "sqlite3_db_readonly",   0 },
    };
    b32 ok = 1;
    for (isize i = 0; i < countof(syms); ++i) {
        if (!ndge_dl_sym(g_ndge_sq.lib, syms[i].name, syms[i].dst) && syms[i].req) ok = 0;
    }
    if (!g_ndge_sq.fn_close_v2 && !ndge_dl_sym(g_ndge_sq.lib, "sqlite3_close", (void **)&g_ndge_sq.fn_close_v2)) {
        ok = 0;
    }
    if (!ok) {
        mem_zero(&g_ndge_sq, sizeof(g_ndge_sq));
        (void)ndge_sq_err(ND_ERR_LOAD_FAIL, err_buf, err_cap, "sqlite3 library missing required symbols");
        return 0;
    }
    g_ndge_sq.loaded = 1;
    return 1;
}

static i32 ndge_sq_fail_db(NdgSqliteDb *db, NdgSqliteStmt *stmt, b32 rollback,
                           char *err_buf, u32 err_cap) {
    const char *msg = db ? g_ndge_sq.fn_errmsg(db) : "sqlite error";
    (void)ndge_sq_err(ND_ERR_GENERIC, err_buf, err_cap, msg);
    if (stmt) g_ndge_sq.fn_finalize(stmt);
    if (rollback && db) (void)g_ndge_sq.fn_exec(db, "ROLLBACK;", 0, 0, 0);
    if (db) g_ndge_sq.fn_close_v2(db);
    return ND_ERR_GENERIC;
}

static i32 ndge_sq_open_db(Str path_s, b32 allow_ro, NdgSqliteDb **out_db, b32 *out_ro,
                           char *err_buf, u32 err_cap) {
    *out_db = 0;
    if (out_ro) *out_ro = 0;
    if (path_s.len <= 0) return ndge_sq_err(ND_ERR_INVALID_ARG, err_buf, err_cap, "invalid db_path");
    char *path_cstr = (char *)os_mem_alloc((usize)path_s.len + 1u);
    if (!path_cstr) return ndge_sq_err(ND_ERR_OVERFLOW, err_buf, err_cap, "out of memory");
    mem_copy(path_cstr, path_s.data, (usize)path_s.len);
    path_cstr[path_s.len] = 0;

    NdgSqliteDb *db = 0;
    i32 rc = g_ndge_sq.fn_open_v2(path_cstr, &db, NDGE_SQ_OPEN_RW, 0);
    if (rc != NDGE_SQ_OK && allow_ro) {
        if (db) g_ndge_sq.fn_close_v2(db);
        db = 0;
        rc = g_ndge_sq.fn_open_v2(path_cstr, &db, NDGE_SQ_OPEN_RO, 0);
        if (rc == NDGE_SQ_OK && out_ro) *out_ro = 1;
    }
    os_mem_free(path_cstr);
    if (rc != NDGE_SQ_OK) return ndge_sq_fail_db(db, 0, 0, err_buf, err_cap);
    if (out_ro && !(*out_ro) && g_ndge_sq.fn_db_readonly && g_ndge_sq.fn_db_readonly(db, "main") == 1) {
        *out_ro = 1;
    }
    (void)g_ndge_sq.fn_busy_timeout(db, NDGE_SQ_BUSY_MS);
    *out_db = db;
    return ND_OK;
}

static NdgSqliteStmt *ndge_sq_prep_ident(NdgSqliteDb *db, const char *prefix,
                                         const char *ident, const char *suffix) {
    ArenaTemp sc = scratch_begin(0, 0);
    char *qbuf = arena_push(sc.arena, char, NDGE_SQ_QBUF_CAP);
    StrBuf sb = sb_from_buf(qbuf, NDGE_SQ_QBUF_CAP);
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
    NdgSqliteStmt *stmt = 0;
    if (g_ndge_sq.fn_prepare_v2(db, qbuf, (i32)sb.len, &stmt, 0) != NDGE_SQ_OK) {
        if (stmt) g_ndge_sq.fn_finalize(stmt);
        stmt = 0;
    }
    scratch_end(sc);
    return stmt;
}

static b32 ndge_sq_is_rowid(const char *name) {
    Str s = str_from_cstr(name);
    return str_eq_nocase(s, STR("rowid")) || str_eq_nocase(s, STR("_rowid_")) ||
           str_eq_nocase(s, STR("_nd_rowid_")) || str_eq_nocase(s, STR("oid"));
}

static void ndge_sq_emit_cols(NdgSqliteDb *db, const char *name, NdgeOut *out, i32 *out_cnt) {
    *out_cnt = 0;
    NdgSqliteStmt *stmt = ndge_sq_prep_ident(db, "PRAGMA table_info(", name, ")");
    if (!stmt) return;
    i32 cnt = 0;
    while (g_ndge_sq.fn_step(stmt) == NDGE_SQ_ROW) {
        const char *cname = (const char *)g_ndge_sq.fn_column_text(stmt, 1);
        i64 pk = g_ndge_sq.fn_column_int64(stmt, NDGE_SQ_PRAGMA_PK);
        if (cnt > 0) ndge_sq_out_ch(out, ',');
        if (cname) ndge_sq_out_esc(out, (const u8 *)cname, cstr_len(cname));
        ndge_sq_out_mem(out, pk != 0 ? ":1" : ":0", 2);
        cnt++;
    }
    g_ndge_sq.fn_finalize(stmt);
    *out_cnt = cnt;
}

static i64 ndge_sq_row_count(NdgSqliteDb *db, const char *name) {
    NdgSqliteStmt *stmt = ndge_sq_prep_ident(db, "SELECT COUNT(*) FROM ", name, 0);
    if (!stmt) return IDX_NONE;
    i64 rows = (g_ndge_sq.fn_step(stmt) == NDGE_SQ_ROW) ? g_ndge_sq.fn_column_int64(stmt, 0) : IDX_NONE;
    g_ndge_sq.fn_finalize(stmt);
    return rows;
}

static i32 ndge_sq_op_schema(Str in, u8 *out_data, u32 out_cap, u32 *out_len,
                             char *err_buf, u32 err_cap) {
    Cut first = str_cut(in, '\n');
    NdgSqliteDb *db = 0;
    b32 ro = 0;
    i32 orc = ndge_sq_open_db(ndge_sq_chomp_cr(first.head), 1, &db, &ro, err_buf, err_cap);
    if (orc != ND_OK) return orc;

    static const char kMasterSql[] =
        "SELECT type, name, tbl_name, COALESCE(sql, '') FROM sqlite_master "
        "WHERE name NOT LIKE 'sqlite_%' "
        "ORDER BY CASE type WHEN 'table' THEN 0 WHEN 'view' THEN 1 "
        "WHEN 'index' THEN 2 ELSE 3 END, name";
    NdgSqliteStmt *stmt = 0;
    if (g_ndge_sq.fn_prepare_v2(db, kMasterSql, (i32)cstr_len(kMasterSql), &stmt, 0) != NDGE_SQ_OK) {
        return ndge_sq_fail_db(db, stmt, 0, err_buf, err_cap);
    }

    ArenaTemp sc = scratch_begin(0, 0);
    u8 *cols_mem = arena_push(sc.arena, u8, NDGE_SQ_COLS_CAP);
    NdgeOut out = { out_data, out_cap, 0u, 0 };
    i32 rc = NDGE_SQ_OK;
    while ((rc = g_ndge_sq.fn_step(stmt)) == NDGE_SQ_ROW) {
        const char *otype = (const char *)g_ndge_sq.fn_column_text(stmt, 0);
        const char *oname = (const char *)g_ndge_sq.fn_column_text(stmt, 1);
        const char *otbl  = (const char *)g_ndge_sq.fn_column_text(stmt, 2);
        const u8   *osql  = g_ndge_sq.fn_column_text(stmt, NDGE_SQ_MASTER_SQL);
        i32 osql_len = g_ndge_sq.fn_column_bytes(stmt, NDGE_SQ_MASTER_SQL);
        if (!otype) otype = "";
        if (!oname) oname = "";
        if (!otbl) otbl = "";

        b32 tabular = cstr_eq(otype, "table") || cstr_eq(otype, "view");
        i64 rows = tabular ? ndge_sq_row_count(db, oname) : 0;
        NdgeOut cbuf = { cols_mem, (u32)NDGE_SQ_COLS_CAP, 0u, 0 };
        i32 ccnt = 0;
        if (tabular) ndge_sq_emit_cols(db, oname, &cbuf, &ccnt);

        ndge_sq_out_cstr(&out, "OBJ");
        ndge_sq_out_tab_esc(&out, otype);
        ndge_sq_out_tab_esc(&out, oname);
        ndge_sq_out_tab_esc(&out, otbl);
        ndge_sq_out_tab_i64(&out, rows);
        ndge_sq_out_tab_i64(&out, ro ? 1 : 0);
        ndge_sq_out_tab_i64(&out, (i64)ccnt);
        ndge_sq_out_ch(&out, '\t');
        if (tabular && !cbuf.overflow) ndge_sq_out_mem(&out, cbuf.buf, (isize)cbuf.len);
        else if (tabular) ndge_sq_emit_cols(db, oname, &out, &ccnt);
        ndge_sq_out_ch(&out, '\t');
        if (osql && osql_len > 0) ndge_sq_out_esc(&out, osql, (isize)osql_len);
        ndge_sq_out_ch(&out, '\n');
        if (out.overflow) break;
    }
    scratch_end(sc);

    if (rc != NDGE_SQ_DONE && !out.overflow) return ndge_sq_fail_db(db, stmt, 0, err_buf, err_cap);
    g_ndge_sq.fn_finalize(stmt);
    g_ndge_sq.fn_close_v2(db);
    if (out.overflow) return ndge_sq_err(ND_ERR_OVERFLOW, err_buf, err_cap, "schema output exceeds buffer");
    *out_len = out.len;
    return ND_OK;
}

static void ndge_sq_emit_cell(NdgeOut *body, NdgSqliteStmt *stmt, i32 col) {
    i32 ctype = g_ndge_sq.fn_column_type(stmt, col);
    if (ctype == NDGE_SQ_NULL) {
        ndge_sq_out_mem(body, "\\N", 2);
    } else if (ctype == NDGE_SQ_BLOB) {
        i32 nb = g_ndge_sq.fn_column_bytes(stmt, col);
        char btxt[NDGE_SQ_META_RES];
        isize bl = cstr_fmt(btxt, (isize)sizeof(btxt), "<BLOB %d bytes>", nb);
        ndge_sq_out_mem(body, btxt, bl);
    } else {
        const u8 *txt = g_ndge_sq.fn_column_text(stmt, col);
        i32 nb = g_ndge_sq.fn_column_bytes(stmt, col);
        if (txt && nb > 0) ndge_sq_out_esc(body, txt, (isize)nb);
    }
}

static i32 ndge_sq_op_query(Str in, u8 *out_data, u32 out_cap, u32 *out_len,
                            char *err_buf, u32 err_cap) {
    if (out_cap <= (u32)NDGE_SQ_META_RES) {
        return ndge_sq_err(ND_ERR_OVERFLOW, err_buf, err_cap, "query buffer too small");
    }
    Cut c1 = str_cut(in, '\n');
    Cut c2 = c1.ok ? str_cut(c1.tail, '\n') : (Cut){0};
    if (!c1.ok || !c2.ok) {
        return ndge_sq_err(ND_ERR_INVALID_ARG, err_buf, err_cap, "query requires db_path\\nmax_rows\\nsql");
    }
    i64 max_rows = NDGE_SQ_DEF_ROWS;
    if (str_parse_i64(ndge_sq_chomp_cr(c2.head), &max_rows)) {
        if (max_rows <= 0) max_rows = NDGE_SQ_DEF_ROWS;
        if (max_rows > NDGE_SQ_MAX_ROWS) max_rows = NDGE_SQ_MAX_ROWS;
    }
    NdgSqliteDb *db = 0;
    i32 orc = ndge_sq_open_db(ndge_sq_chomp_cr(c1.head), 1, &db, 0, err_buf, err_cap);
    if (orc != ND_OK) return orc;

    u64 t0 = os_now_ns();
    i32 chg0 = g_ndge_sq.fn_total_changes(db);
    NdgeOut body = { out_data + NDGE_SQ_META_RES, out_cap - (u32)NDGE_SQ_META_RES, 0u, 0 };
    i32 col_cnt = 0;
    i64 row_cnt = 0;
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
        NdgSqliteStmt *stmt = 0;
        const char *tail = 0;
        if (g_ndge_sq.fn_prepare_v2(db, cur, (i32)rem, &stmt, &tail) != NDGE_SQ_OK) {
            return ndge_sq_fail_db(db, stmt, 0, err_buf, err_cap);
        }
        if (stmt) {
            i32 ncols = g_ndge_sq.fn_column_count(stmt);
            if (ncols > 0) {
                body.len = 0u;
                body.overflow = 0;
                col_cnt = ncols;
                row_cnt = 0;
                has_rowid = 0;
                wrote_cols = 1;
                ndge_sq_out_cstr(&body, "COLS");
                for (i32 c = 0; c < ncols; ++c) {
                    const char *cname = g_ndge_sq.fn_column_name(stmt, c);
                    if (cname && ndge_sq_is_rowid(cname)) has_rowid = 1;
                    ndge_sq_out_tab_esc(&body, cname ? cname : "");
                }
                ndge_sq_out_ch(&body, '\n');
                if (body.overflow) {
                    g_ndge_sq.fn_finalize(stmt);
                    g_ndge_sq.fn_close_v2(db);
                    return ndge_sq_err(ND_ERR_OVERFLOW, err_buf, err_cap, "query columns overflow");
                }
                while (row_cnt < max_rows) {
                    i32 src = g_ndge_sq.fn_step(stmt);
                    if (src == NDGE_SQ_ROW) {
                        u32 mark = body.len;
                        ndge_sq_out_cstr(&body, "ROW");
                        for (i32 c = 0; c < ncols; ++c) {
                            ndge_sq_out_ch(&body, '\t');
                            ndge_sq_emit_cell(&body, stmt, c);
                        }
                        ndge_sq_out_ch(&body, '\n');
                        if (body.overflow) {
                            body.len = mark;
                            body.overflow = 0;
                            break;
                        }
                        row_cnt++;
                    } else if (src == NDGE_SQ_DONE) {
                        break;
                    } else {
                        return ndge_sq_fail_db(db, stmt, 0, err_buf, err_cap);
                    }
                }
            } else {
                i32 src = NDGE_SQ_OK;
                while ((src = g_ndge_sq.fn_step(stmt)) == NDGE_SQ_ROW) {
                }
                if (src != NDGE_SQ_DONE) return ndge_sq_fail_db(db, stmt, 0, err_buf, err_cap);
            }
            g_ndge_sq.fn_finalize(stmt);
        }
        if (!tail || tail <= cur) break;
        rem -= (isize)(tail - cur);
        cur = tail;
    }

    if (!wrote_cols) ndge_sq_out_cstr(&body, "COLS\n");
    i32 changes = g_ndge_sq.fn_total_changes(db) - chg0;
    if (changes < 0) changes = g_ndge_sq.fn_changes(db);
    u64 t1 = os_now_ns();
    i64 elapsed_x100 = (t1 >= t0) ? (i64)((t1 - t0) / (u64)NDGE_SQ_NS_HUNDREDTH) : 0;
    g_ndge_sq.fn_close_v2(db);

    char hdr[NDGE_SQ_META_RES];
    isize hlen = cstr_fmt(hdr, (isize)sizeof(hdr), "META\t%d\t%lld\t%d\t%lld\t%d\n",
                          col_cnt, row_cnt, changes, elapsed_x100, has_rowid ? 1 : 0);
    if (hlen <= 0 || (u32)hlen > (u32)NDGE_SQ_META_RES) {
        return ndge_sq_err(ND_ERR_OVERFLOW, err_buf, err_cap, "failed to format META header");
    }
    mem_copy(out_data, hdr, (usize)hlen);
    mem_move(out_data + hlen, out_data + NDGE_SQ_META_RES, (usize)body.len);
    *out_len = (u32)hlen + body.len;
    return ND_OK;
}

static i32 ndge_sq_op_commit(Str in, u8 *out_data, u32 out_cap, u32 *out_len,
                             char *err_buf, u32 err_cap) {
    Cut first = str_cut(in, '\n');
    if (!first.ok) {
        return ndge_sq_err(ND_ERR_INVALID_ARG, err_buf, err_cap, "commit requires db_path\\nstmt1\\n...");
    }
    NdgSqliteDb *db = 0;
    i32 orc = ndge_sq_open_db(ndge_sq_chomp_cr(first.head), 0, &db, 0, err_buf, err_cap);
    if (orc != ND_OK) return orc;

    i32 chg0 = g_ndge_sq.fn_total_changes(db);
    if (g_ndge_sq.fn_exec(db, "BEGIN IMMEDIATE;", 0, 0, 0) != NDGE_SQ_OK) {
        return ndge_sq_fail_db(db, 0, 0, err_buf, err_cap);
    }

    Str rem = first.tail;
    while (rem.len > 0) {
        Cut ln = str_cut(rem, '\n');
        rem = ln.ok ? ln.tail : STR_EMPTY;
        Str line = str_trim(ndge_sq_chomp_cr(ln.head));
        if (line.len == 0) continue;

        isize scap = line.len + 1;
        char *sbuf = (char *)os_mem_alloc((usize)scap);
        if (!sbuf) {
            (void)g_ndge_sq.fn_exec(db, "ROLLBACK;", 0, 0, 0);
            g_ndge_sq.fn_close_v2(db);
            return ndge_sq_err(ND_ERR_OVERFLOW, err_buf, err_cap, "out of memory");
        }
        (void)ndge_sq_unescape(sbuf, scap, line);
        i32 erc = g_ndge_sq.fn_exec(db, sbuf, 0, 0, 0);
        os_mem_free(sbuf);
        if (erc != NDGE_SQ_OK) return ndge_sq_fail_db(db, 0, 1, err_buf, err_cap);
    }

    if (g_ndge_sq.fn_exec(db, "COMMIT;", 0, 0, 0) != NDGE_SQ_OK) {
        return ndge_sq_fail_db(db, 0, 1, err_buf, err_cap);
    }
    i32 total_chg = g_ndge_sq.fn_total_changes(db) - chg0;
    g_ndge_sq.fn_close_v2(db);

    NdgeOut out = { out_data, out_cap, 0u, 0 };
    ndge_sq_out_cstr(&out, "OK");
    ndge_sq_out_tab_i64(&out, (i64)total_chg);
    ndge_sq_out_ch(&out, '\n');
    if (out.overflow) return ndge_sq_err(ND_ERR_OVERFLOW, err_buf, err_cap, "commit output overflow");
    *out_len = out.len;
    return ND_OK;
}

static u32 ndge_sq_api_version(void) {
    return ND_PLUGIN_API_VERSION;
}

static i32 ndge_sq_info(char *out_ini, u32 out_cap) {
    static const char kInfo[] =
        "name=sqlite\n"
        "version=1.0.0\n"
        "description=SQLite 3 Workbench (Schema, Data Grid, Safe Mode Commit & SQL Console)\n"
        "exts=.sqlite|.sqlite3|.db\n";
    if (!out_ini || out_cap == 0u) return ND_ERR_INVALID_ARG;
    return (i32)cstr_copy_cstr(out_ini, (isize)out_cap, kInfo);
}

static i32 ndge_sq_call(const char *op, const u8 *in_data, u32 in_len,
                        u8 *out_data, u32 out_cap, u32 *out_len,
                        char *err_buf, u32 err_cap) {
    if (out_len) *out_len = 0u;
    if (!op || !out_len || !out_data) {
        return ndge_sq_err(ND_ERR_INVALID_ARG, err_buf, err_cap, "invalid arguments");
    }
    if (cstr_eq(op, "info")) {
        i32 n = ndge_sq_info((char *)out_data, out_cap);
        if (n < 0) return n;
        *out_len = (u32)n;
        return ND_OK;
    }
    if (!ndge_sq_ensure_lib(err_buf, err_cap)) return ND_ERR_LOAD_FAIL;

    Str in = str_make(in_data, (isize)in_len);
    if (cstr_eq(op, "schema")) return ndge_sq_op_schema(in, out_data, out_cap, out_len, err_buf, err_cap);
    if (cstr_eq(op, "query")) return ndge_sq_op_query(in, out_data, out_cap, out_len, err_buf, err_cap);
    if (cstr_eq(op, "commit") || cstr_eq(op, "exec")) {
        return ndge_sq_op_commit(in, out_data, out_cap, out_len, err_buf, err_cap);
    }
    return ndge_sq_err(ND_ERR_UNKNOWN_OP, err_buf, err_cap, "unknown sqlite op");
}

static void ndge_sq_shutdown(void) {
    if (!g_ndge_sq.loaded) return;
#ifdef _WIN32
    if (g_ndge_sq.lib) (void)FreeLibrary(g_ndge_sq.lib);
#endif
    mem_zero(&g_ndge_sq, sizeof(g_ndge_sq));
}

/* ---- Framed Binary Pipe RPC & Slot Registry ---- */

static b32 ndge_read_exact(u8 *dst, usize len) {
    usize done = 0u;
    while (done < len) {
        isize want = (len - done > (usize)NDGE_IO_CHUNK) ? (isize)NDGE_IO_CHUNK : (isize)(len - done);
        isize got = os_stdio_read(dst + done, want);
        if (got <= 0) return 0;
        done += (usize)got;
    }
    return 1;
}

static b32 ndge_send_resp(u32 req_id, i32 status, const u8 *body, u32 body_len,
                          const char *err, u32 err_len) {
    NdgRespHdr hdr;
    hdr.magic = (u32)NDG_MAGIC;
    hdr.req_id = req_id;
    hdr.status = status;
    hdr.body_len = body_len;
    hdr.err_len = err_len;
    if (!os_stdio_write((const u8 *)&hdr, (isize)sizeof(hdr))) return 0;
    if (body_len > 0u && body && !os_stdio_write(body, (isize)body_len)) return 0;
    if (err_len > 0u && err && !os_stdio_write((const u8 *)err, (isize)err_len)) return 0;
    return 1;
}

static b32 ndge_send_err(u32 req_id, i32 status, const char *msg) {
    const char *m = (msg && msg[0]) ? msg : "guest error";
    return ndge_send_resp(req_id, status, 0, 0u, m, (u32)cstr_len(m));
}

static NdgeSlot *ndge_find_slot(NdgeHost *h, const char *name) {
    for (i32 i = 0; i < NDGE_MAX_PLUGINS; ++i) {
        if (h->slots[i].used && cstr_eq(h->slots[i].name, name)) return &h->slots[i];
    }
    return 0;
}

static NdgeSlot *ndge_alloc_slot(NdgeHost *h) {
    for (i32 i = 0; i < NDGE_MAX_PLUGINS; ++i) {
        if (!h->slots[i].used) return &h->slots[i];
    }
    return 0;
}

static void ndge_unload_slot(NdgeHost *h, NdgeSlot *slot) {
    if (!slot || !slot->used) return;
    if (slot->fn_shutdown) slot->fn_shutdown();
    if (!slot->is_builtin && slot->lib) ndge_dl_close(h, slot->lib);
    mem_zero(slot, sizeof(*slot));
}

static void ndge_unload_all(NdgeHost *h) {
    for (i32 i = 0; i < NDGE_MAX_PLUGINS; ++i) ndge_unload_slot(h, &h->slots[i]);
    if (g_ndge_sq.loaded) {
        void *sqlib = g_ndge_sq.lib;
        ndge_sq_shutdown();
#ifndef _WIN32
        if (sqlib) ndge_dl_close(h, sqlib);
#else
        (void)sqlib;
#endif
    }
}

static NdgeSlot *ndge_bind_builtin_sqlite(NdgeHost *h, const char *name) {
    NdgeSlot *existing = ndge_find_slot(h, name);
    if (existing) ndge_unload_slot(h, existing);
    NdgeSlot *slot = ndge_alloc_slot(h);
    if (!slot) return 0;
    slot->used = 1;
    slot->is_builtin = 1;
    cstr_copy_cstr(slot->name, NDGE_NAME_CAP, name);
    cstr_copy_cstr(slot->path, NDGE_PATH_CAP, "builtin:sqlite");
    slot->fn_version = ndge_sq_api_version;
    slot->fn_info = ndge_sq_info;
    slot->fn_call = ndge_sq_call;
    slot->fn_shutdown = ndge_sq_shutdown;
    return slot;
}

static b32 ndge_reply_slot_info(u32 req_id, const NdgeSlot *slot) {
    ArenaTemp sc = scratch_begin(0, 0);
    char *info_buf = arena_push(sc.arena, char, NDGE_INFO_CAP);
    u32 info_len = 0u;
    if (slot && slot->fn_info) {
        info_buf[0] = 0;
        i32 irc = slot->fn_info(info_buf, (u32)NDGE_INFO_CAP);
        if (irc > 0) {
            info_len = (irc < (i32)NDGE_INFO_CAP) ? (u32)irc : (u32)(NDGE_INFO_CAP - 1);
        } else if (irc == 0 && info_buf[0]) {
            info_buf[NDGE_INFO_CAP - 1] = 0;
            info_len = (u32)cstr_len(info_buf);
        }
    }
    b32 ok = ndge_send_resp(req_id, ND_OK, (const u8 *)info_buf, info_len, 0, 0u);
    scratch_end(sc);
    return ok;
}

static b32 ndge_handle_load(NdgeHost *h, u32 req_id, const char *name, const char *path) {
    if (!name[0] || !path[0]) {
        return ndge_send_err(req_id, ND_ERR_INVALID_ARG, "LOAD requires plugin name and path");
    }
    if (cstr_eq(path, "builtin:sqlite")) {
        NdgeSlot *bs = ndge_bind_builtin_sqlite(h, name);
        if (!bs) return ndge_send_err(req_id, ND_ERR_OVERFLOW, "plugin slot table full");
        return ndge_reply_slot_info(req_id, bs);
    }

    NdgeSlot *existing = ndge_find_slot(h, name);
    if (existing) ndge_unload_slot(h, existing);
    NdgeSlot *slot = ndge_alloc_slot(h);
    if (!slot) return ndge_send_err(req_id, ND_ERR_OVERFLOW, "plugin slot table full");

    ArenaTemp sc = scratch_begin(0, 0);
    char *dl_err = arena_push(sc.arena, char, NDGE_ERR_CAP);
    void *lib = ndge_dl_open(h, path, dl_err, NDGE_ERR_CAP);
    if (!lib) {
        b32 ok = ndge_send_err(req_id, ND_ERR_LOAD_FAIL, dl_err[0] ? dl_err : "failed to load plugin");
        scratch_end(sc);
        return ok;
    }
    scratch_end(sc);

    NdPluginApiVersionFn fn_ver = 0;
    NdPluginCallFn fn_call = 0;
    NdPluginInfoFn fn_info = 0;
    NdPluginShutdownFn fn_shut = 0;
    (void)ndge_dl_sym(lib, "nd_plugin_api_version", (void **)&fn_ver);
    (void)ndge_dl_sym(lib, "nd_plugin_call", (void **)&fn_call);
    (void)ndge_dl_sym(lib, "nd_plugin_info", (void **)&fn_info);
    (void)ndge_dl_sym(lib, "nd_plugin_shutdown", (void **)&fn_shut);

    if (!fn_ver || !fn_call) {
        ndge_dl_close(h, lib);
        return ndge_send_err(req_id, ND_ERR_LOAD_FAIL, "missing nd_plugin_api_version/nd_plugin_call");
    }
    if (fn_ver() != ND_PLUGIN_API_VERSION) {
        ndge_dl_close(h, lib);
        return ndge_send_err(req_id, ND_ERR_API_MISMATCH, "plugin API version mismatch");
    }

    slot->used = 1;
    slot->is_builtin = 0;
    cstr_copy_cstr(slot->name, NDGE_NAME_CAP, name);
    cstr_copy_cstr(slot->path, NDGE_PATH_CAP, path);
    slot->lib = lib;
    slot->fn_version = fn_ver;
    slot->fn_info = fn_info;
    slot->fn_call = fn_call;
    slot->fn_shutdown = fn_shut;
    return ndge_reply_slot_info(req_id, slot);
}

static b32 ndge_handle_call(NdgeHost *h, u32 req_id, const char *name, const char *op,
                            const u8 *body, u32 body_len) {
    NdgeSlot *slot = ndge_find_slot(h, name);
    if (!slot && str_eq_nocase(str_from_cstr(name), STR("sqlite"))) {
        slot = ndge_bind_builtin_sqlite(h, name);
    }
    if (!slot || !slot->fn_call) {
        return ndge_send_err(req_id, ND_ERR_NOT_LOADED, "plugin not loaded");
    }

    ArenaTemp sc = scratch_begin(0, 0);
    char *err_buf = arena_push(sc.arena, char, NDGE_ERR_CAP);
    err_buf[0] = 0;
    u32 out_len = 0u;
    i32 rc = slot->fn_call(op, body, body_len, h->out_buf, (u32)NDGE_OUT_BUF_CAP,
                           &out_len, err_buf, (u32)NDGE_ERR_CAP);
    if (out_len > (u32)NDGE_OUT_BUF_CAP) out_len = (u32)NDGE_OUT_BUF_CAP;
    err_buf[NDGE_ERR_CAP - 1] = 0;
    u32 err_len = (u32)cstr_len(err_buf);
    b32 ok = ndge_send_resp(req_id, rc, h->out_buf, out_len, err_buf, err_len);
    scratch_end(sc);
    return ok;
}

static i32 note_guest_run_embedded(void) {
    NdgeHost *h = (NdgeHost *)os_mem_calloc(1u, sizeof(NdgeHost));
    if (!h) return 1;
    h->out_buf = (u8 *)os_mem_alloc((usize)NDGE_OUT_BUF_CAP);
    if (!h->out_buf) {
        os_mem_free(h);
        return 1;
    }

    for (;;) {
        NdgReqHdr hdr;
        if (!ndge_read_exact((u8 *)&hdr, sizeof(hdr))) break;
        if (hdr.magic != (u32)NDG_MAGIC) {
            (void)ndge_send_err(hdr.req_id, ND_ERR_INVALID_ARG, "bad magic");
            break;
        }
        u64 total_payload = (u64)hdr.name_len + (u64)hdr.op_len + (u64)hdr.body_len;
        if (hdr.name_len >= (u32)NDGE_NAME_CAP || hdr.op_len >= (u32)NDGE_OP_CAP ||
            total_payload > (u64)NDG_MAX_MSG) {
            (void)ndge_send_err(hdr.req_id, ND_ERR_OVERFLOW, "request exceeds limits");
            break;
        }

        char name[NDGE_NAME_CAP];
        char op[NDGE_OP_CAP];
        name[0] = 0;
        op[0] = 0;
        if (hdr.name_len > 0u) {
            if (!ndge_read_exact((u8 *)name, (usize)hdr.name_len)) break;
            name[hdr.name_len] = 0;
        }
        if (hdr.op_len > 0u) {
            if (!ndge_read_exact((u8 *)op, (usize)hdr.op_len)) break;
            op[hdr.op_len] = 0;
        }

        u8 *body = 0;
        if (hdr.body_len > 0u) {
            body = (u8 *)os_mem_alloc((usize)hdr.body_len + 1u);
            if (!body) {
                (void)ndge_send_err(hdr.req_id, ND_ERR_OVERFLOW, "out of memory");
                break;
            }
            if (!ndge_read_exact(body, (usize)hdr.body_len)) {
                os_mem_free(body);
                break;
            }
            body[hdr.body_len] = 0;
        }

        b32 ok = 1;
        if (hdr.kind == (u32)NDG_REQ_PING) {
            static const u8 kPong[] = "pong";
            ok = ndge_send_resp(hdr.req_id, ND_OK, kPong, (u32)NDGE_PONG_LEN, 0, 0u);
        } else if (hdr.kind == (u32)NDG_REQ_LOAD) {
            const char *path = body ? (const char *)body : "";
            ok = ndge_handle_load(h, hdr.req_id, name, path);
        } else if (hdr.kind == (u32)NDG_REQ_UNLOAD) {
            NdgeSlot *slot = ndge_find_slot(h, name);
            if (!slot) {
                ok = ndge_send_err(hdr.req_id, ND_ERR_NOT_LOADED, "plugin not loaded");
            } else {
                ndge_unload_slot(h, slot);
                ok = ndge_send_resp(hdr.req_id, ND_OK, 0, 0u, 0, 0u);
            }
        } else if (hdr.kind == (u32)NDG_REQ_CALL) {
            ok = ndge_handle_call(h, hdr.req_id, name, op, body, hdr.body_len);
        } else if (hdr.kind == (u32)NDG_REQ_QUIT) {
            (void)ndge_send_resp(hdr.req_id, ND_OK, 0, 0u, 0, 0u);
            os_mem_free(body);
            break;
        } else {
            ok = ndge_send_err(hdr.req_id, ND_ERR_UNKNOWN_OP, "unknown request kind");
        }

        os_mem_free(body);
        if (!ok) break;
    }

    ndge_unload_all(h);
    os_mem_free(h->out_buf);
    os_mem_free(h);
    os_scratch_release();
    return 0;
}
