#pragma once

/*
 * app/note_log_table.h — Structured .log to 4-Column CSV Converter (Pure C11).
 * Parses ISO 8601 / RFC 3339, RFC 5424 / RFC 3164 syslog, bracketed logs,
 * Apache/CLF, and logfmt lines into Timestamp,Level,Source,Message CSV.
 * Plain/unstructured lines fall back cleanly to the Message column.
 * Zero libc, bounded rows/bytes, Win64 small-stack safe.
 */

#include "base/base_str.h"

enum {
    LOG_SEV_BIT_ERR = 1u << 0, LOG_SEV_BIT_WARN = 1u << 1, LOG_SEV_BIT_INFO = 1u << 2,
    LOG_SEV_BIT_DEBUG = 1u << 3, LOG_SEV_BIT_OTHER = 1u << 4,
    LOG_SEV_MASK_ALL4 = LOG_SEV_BIT_ERR | LOG_SEV_BIT_WARN | LOG_SEV_BIT_INFO | LOG_SEV_BIT_DEBUG,
};

static inline u8 note_log_classify_sev(Str level) {
    Str w = str_trim(level);
    if (w.len <= 0) return (u8)LOG_SEV_BIT_OTHER;
    static const char *const kErr[] = { "FATAL", "CRIT", "CRITICAL", "ERROR", "ERR", "FAIL", "PANIC", "EMERG", "ALERT" };
    static const char *const kWarn[] = { "WARN", "WARNING" };
    static const char *const kInfo[] = { "INFO", "NOTICE" };
    static const char *const kDbg[] = { "DEBUG", "TRACE", "VERBOSE" };
    for (isize i = 0; i < (isize)countof(kErr); ++i) if (str_eq_nocase(w, str_from_cstr(kErr[i]))) return (u8)LOG_SEV_BIT_ERR;
    for (isize i = 0; i < (isize)countof(kWarn); ++i) if (str_eq_nocase(w, str_from_cstr(kWarn[i]))) return (u8)LOG_SEV_BIT_WARN;
    for (isize i = 0; i < (isize)countof(kInfo); ++i) if (str_eq_nocase(w, str_from_cstr(kInfo[i]))) return (u8)LOG_SEV_BIT_INFO;
    for (isize i = 0; i < (isize)countof(kDbg); ++i) if (str_eq_nocase(w, str_from_cstr(kDbg[i]))) return (u8)LOG_SEV_BIT_DEBUG;
    return (u8)LOG_SEV_BIT_OTHER;
}

#ifndef NOTE_LOG_TABLE_UI

enum {
    LOG_CSV_MAX_ROWS = 50000, LOG_CSV_MAX_BYTES = 16 * 1024 * 1024, LOG_CSV_INIT_CAP = 4096,
    LOG_CSV_PRI_MAX_DIG = 3, LOG_CSV_SEV_MASK = 7, LOG_CSV_DATE_LEN = 10, LOG_CSV_TIME_LEN = 8,
    LOG_CSV_TIME_M_OFF = 3, LOG_CSV_TIME_S_OFF = 6, LOG_CSV_DATE_D2_OFF = 5, LOG_CSV_DATE_D3_OFF = 8,
    LOG_CSV_MON_LEN = 3, LOG_CSV_YEAR_LEN = 4, LOG_CSV_TZ_COLON_LEN = 6, LOG_CSV_TZ_PLAIN_LEN = 5,
    LOG_CSV_CLF_MIN = 20, LOG_CSV_MIN_KV_PAIRS = 2, LOG_CSV_MAX_KV_SCAN = 64, LOG_CSV_SRC_MAX_LEN = 48,
    LOG_CSV_HDR_PASSES = 4, LOG_CSV_HTTP_WARN = 400, LOG_CSV_HTTP_ERR = 500, LOG_CSV_HTTP_MAX = 599,
    LOG_CSV_MAX_FRAC = 16, LOG_CSV_RFC5424_SD_MAX = 8,
};

static const char *const kLogRfcSev[] = { "EMERG", "ALERT", "CRIT", "ERROR", "WARN", "NOTICE", "INFO", "DEBUG" };

typedef struct { u8 *data; isize len, cap; b32 capped, oom; } LogCsvBuf;
typedef struct { Str ts, level, source, msg; b32 msg_unesc; } LogCsvRow;

static b32 log_csv_reserve(LogCsvBuf *b, isize extra) {
    if (b->capped || b->oom) return 0;
    if (extra <= 0) return 1;
    if (extra > LOG_CSV_MAX_BYTES - b->len) {
        b->capped = 1;
        return 0;
    }
    isize need = b->len + extra;
    if (need <= b->cap) return 1;
    isize ncap = (b->cap > 0) ? b->cap : LOG_CSV_INIT_CAP;
    while (ncap < need && ncap < LOG_CSV_MAX_BYTES) {
        ncap = (ncap > LOG_CSV_MAX_BYTES / 2) ? LOG_CSV_MAX_BYTES : (ncap * 2);
    }
    if (ncap < need) ncap = need;
    u8 *nd = (u8 *)os_mem_realloc(b->data, (usize)ncap);
    if (!nd) {
        b->oom = 1;
        return 0;
    }
    b->data = nd;
    b->cap = ncap;
    return 1;
}

static void log_csv_byte(LogCsvBuf *b, u8 c) {
    if (!log_csv_reserve(b, 1)) return;
    b->data[b->len++] = c;
}

static void log_csv_bytes(LogCsvBuf *b, const u8 *p, isize n) {
    if (!p || n <= 0 || !log_csv_reserve(b, n)) return;
    mem_copy(b->data + b->len, p, (usize)n);
    b->len += n;
}

static void log_csv_field(LogCsvBuf *b, Str f, b32 unesc) {
    if (!f.data || f.len <= 0) return;
    b32 need_q = 0;
    for (isize i = 0; i < f.len; ++i) {
        u8 c = f.data[i];
        if (unesc && c == '\\' && i + 1 < f.len) {
            u8 nx = f.data[i + 1];
            if (nx == '"' || nx == 'n' || nx == 'r') need_q = 1;
            i++;
            continue;
        }
        if (c == ',' || c == '"' || c == '\n' || c == '\r') {
            need_q = 1;
            break;
        }
    }
    if (!need_q && !unesc) {
        log_csv_bytes(b, f.data, f.len);
        return;
    }
    if (need_q) log_csv_byte(b, '"');
    for (isize i = 0; i < f.len && !b->capped && !b->oom; ++i) {
        u8 c = f.data[i];
        if (unesc && c == '\\' && i + 1 < f.len) {
            u8 nx = f.data[++i];
            if (nx == '"') {
                log_csv_byte(b, '"');
                if (need_q) log_csv_byte(b, '"');
            } else {
                u8 out_c = (nx == 'n') ? (u8)'\n' : ((nx == 't') ? (u8)'\t' : nx);
                log_csv_byte(b, out_c);
            }
            continue;
        }
        if (c == '"' && need_q) log_csv_byte(b, '"');
        log_csv_byte(b, c);
    }
    if (need_q) log_csv_byte(b, '"');
}

static void log_csv_emit_row(LogCsvBuf *b, const LogCsvRow *r) {
    log_csv_field(b, r->ts, 0);
    log_csv_byte(b, ',');
    log_csv_field(b, r->level, 0);
    log_csv_byte(b, ',');
    log_csv_field(b, r->source, 0);
    log_csv_byte(b, ',');
    log_csv_field(b, r->msg, r->msg_unesc);
    log_csv_byte(b, '\n');
}

/* ---- Timestamp, Level & Token Helpers ---- */

static b32 log_csv_digits(const u8 *d, isize n, isize pos, isize cnt) {
    if (pos + cnt > n) return 0;
    for (isize k = 0; k < cnt; ++k) {
        if (!ascii_is_digit(d[pos + k])) return 0;
    }
    return 1;
}

static b32 log_csv_is_month(const u8 *d, isize n, isize pos) {
    static const char *const kMon[] = {
        "jan", "feb", "mar", "apr", "may", "jun", "jul", "aug", "sep", "oct", "nov", "dec",
    };
    if (pos + LOG_CSV_MON_LEN > n) return 0;
    Str m = str_make(d + pos, LOG_CSV_MON_LEN);
    for (isize i = 0; i < countof(kMon); ++i) {
        if (str_eq_nocase(m, str_from_cstr(kMon[i]))) return 1;
    }
    return 0;
}

static isize log_csv_scan_time(const u8 *d, isize n, isize pos) {
    if (pos + LOG_CSV_TIME_LEN > n) return pos;
    if (!log_csv_digits(d, n, pos, 2) || d[pos + 2] != ':' ||
        !log_csv_digits(d, n, pos + LOG_CSV_TIME_M_OFF, 2) ||
        d[pos + LOG_CSV_DATE_D2_OFF] != ':' ||
        !log_csv_digits(d, n, pos + LOG_CSV_TIME_S_OFF, 2)) {
        return pos;
    }
    isize p = pos + LOG_CSV_TIME_LEN;
    if (p + 1 < n && (d[p] == '.' || d[p] == ',') && ascii_is_digit(d[p + 1])) {
        p++;
        for (isize s = 0; s < LOG_CSV_MAX_FRAC && p < n && ascii_is_digit(d[p]); ++s) p++;
    }
    return p;
}

static isize log_csv_scan_tz(const u8 *d, isize n, isize pos) {
    if (pos >= n) return pos;
    if (d[pos] == 'Z' || d[pos] == 'z') return pos + 1;
    if (d[pos] == '+' || d[pos] == '-') {
        if (pos + LOG_CSV_TZ_COLON_LEN <= n && log_csv_digits(d, n, pos + 1, 2) &&
            d[pos + LOG_CSV_TIME_M_OFF] == ':' && log_csv_digits(d, n, pos + LOG_CSV_YEAR_LEN, 2)) {
            return pos + LOG_CSV_TZ_COLON_LEN;
        }
        if (pos + LOG_CSV_TZ_PLAIN_LEN <= n && log_csv_digits(d, n, pos + 1, LOG_CSV_YEAR_LEN)) {
            return pos + LOG_CSV_TZ_PLAIN_LEN;
        }
    }
    return pos;
}

static isize log_csv_scan_iso_ts(const u8 *d, isize n, isize pos) {
    if (pos + LOG_CSV_DATE_LEN <= n &&
        log_csv_digits(d, n, pos, LOG_CSV_YEAR_LEN) &&
        (d[pos + LOG_CSV_YEAR_LEN] == '-' || d[pos + LOG_CSV_YEAR_LEN] == '/') &&
        log_csv_digits(d, n, pos + LOG_CSV_DATE_D2_OFF, 2) &&
        d[pos + LOG_CSV_DATE_D3_OFF - 1] == d[pos + LOG_CSV_YEAR_LEN] &&
        log_csv_digits(d, n, pos + LOG_CSV_DATE_D3_OFF, 2)) {
        isize p = pos + LOG_CSV_DATE_LEN;
        if (p + 1 < n && (d[p] == 'T' || d[p] == 't' || d[p] == ' ')) {
            isize tp = log_csv_scan_time(d, n, p + 1);
            if (tp > p + 1) p = log_csv_scan_tz(d, n, tp);
        }
        return p;
    }
    return pos;
}

static isize log_csv_scan_clf_ts(const u8 *d, isize n, isize pos) {
    if (pos + LOG_CSV_CLF_MIN > n) return pos;
    if (!log_csv_digits(d, n, pos, 2) || d[pos + 2] != '/') return pos;
    if (!log_csv_is_month(d, n, pos + LOG_CSV_MON_LEN)) return pos;
    isize y0 = pos + LOG_CSV_MON_LEN + LOG_CSV_MON_LEN + 1;
    if (d[y0 - 1] != '/' || !log_csv_digits(d, n, y0, LOG_CSV_YEAR_LEN) ||
        d[y0 + LOG_CSV_YEAR_LEN] != ':') {
        return pos;
    }
    isize tp = log_csv_scan_time(d, n, y0 + LOG_CSV_YEAR_LEN + 1);
    if (tp <= y0 + LOG_CSV_YEAR_LEN + 1) return pos;
    isize sp = tp;
    while (sp < n && (d[sp] == ' ' || d[sp] == '\t')) sp++;
    isize tz = log_csv_scan_tz(d, n, sp);
    return (tz > sp) ? tz : tp;
}

static isize log_csv_scan_syslog_ts(const u8 *d, isize n, isize pos) {
    if (!log_csv_is_month(d, n, pos)) return pos;
    isize p = pos + LOG_CSV_MON_LEN;
    if (p >= n || d[p] != ' ') return pos;
    while (p < n && d[p] == ' ') p++;
    isize d0 = p;
    while (p < n && ascii_is_digit(d[p]) && p - d0 < 2) p++;
    if (p == d0 || p >= n || d[p] != ' ') return pos;
    while (p < n && d[p] == ' ') p++;
    isize tp = log_csv_scan_time(d, n, p);
    return (tp > p) ? tp : pos;
}

static b32 log_csv_is_level(Str w) {
    static const char *const kLv[] = {
        "FATAL", "CRIT", "CRITICAL", "ERROR", "ERR", "FAIL", "PANIC", "EMERG", "ALERT",
        "WARN", "WARNING", "INFO", "NOTICE", "DEBUG", "TRACE", "VERBOSE",
    };
    if (w.len < 2 || w.len > LOG_CSV_DATE_LEN) return 0;
    for (isize i = 0; i < countof(kLv); ++i) {
        if (str_eq_nocase(w, str_from_cstr(kLv[i]))) return 1;
    }
    return 0;
}

static Str log_csv_next_tok(const u8 *d, isize n, isize *io_p) {
    isize p = *io_p;
    while (p < n && (d[p] == ' ' || d[p] == '\t')) p++;
    isize s = p;
    while (p < n && d[p] != ' ' && d[p] != '\t') p++;
    *io_p = p;
    return str_make(d + s, p - s);
}

static isize log_csv_skip_ws(const u8 *d, isize n, isize p) {
    while (p < n && (d[p] == ' ' || d[p] == '\t')) p++;
    return p;
}

/* ---- Format-Specific Line Parsers ---- */

static isize log_csv_skip_sd(const u8 *d, isize n, isize np) {
    for (isize sd = 0; sd < LOG_CSV_RFC5424_SD_MAX && np < n && d[np] == '['; ++sd) {
        while (np < n && d[np] != ']') np++;
        if (np < n) np++;
    }
    return np;
}

static b32 log_csv_try_rfc5424(Str line, LogCsvRow *out) {
    const u8 *d = line.data;
    isize n = line.len;
    if (n < LOG_CSV_TIME_LEN || d[0] != '<') return 0;
    isize p = 1;
    i32 pri = 0;
    while (p < n && ascii_is_digit(d[p]) && p - 1 < LOG_CSV_PRI_MAX_DIG) {
        pri = pri * STR_DEC_BASE + (i32)(d[p++] - '0');
    }
    if (p == 1 || p + 2 >= n || d[p] != '>' || d[p + 1] != '1' || d[p + 2] != ' ') return 0;
    p += 2;
    Str ts = log_csv_next_tok(d, n, &p), host = log_csv_next_tok(d, n, &p);
    Str app = log_csv_next_tok(d, n, &p), proc = log_csv_next_tok(d, n, &p);
    (void)proc;
    if (ts.len == 0 || host.len == 0 || app.len == 0) return 0;
    isize save = p;
    Str t1 = log_csv_next_tok(d, n, &p);
    if (str_eq(t1, STR("-"))) {
        isize after_t1 = p, np = log_csv_skip_ws(d, n, p);
        if (np < n && d[np] == '[') p = log_csv_skip_sd(d, n, np);
        else if (str_eq(log_csv_next_tok(d, n, &after_t1), STR("-"))) p = after_t1;
    } else if (t1.len > 0 && t1.data[0] == '[') {
        p = log_csv_skip_sd(d, n, log_csv_skip_ws(d, n, save));
    } else if (t1.len > 0) {
        isize np = log_csv_skip_ws(d, n, p);
        if (np < n && d[np] == '[') p = log_csv_skip_sd(d, n, np);
        else if (np < n && d[np] == '-' && (np + 1 >= n || d[np + 1] == ' ' || d[np + 1] == '\t')) p = np + 1;
        else p = save;
    }
    p = log_csv_skip_ws(d, n, p);
    out->ts = str_eq(ts, STR("-")) ? STR_EMPTY : ts;
    out->level = str_from_cstr(kLogRfcSev[pri & LOG_CSV_SEV_MASK]);
    out->source = str_eq(app, STR("-")) ? (str_eq(host, STR("-")) ? STR_EMPTY : host) : app;
    out->msg = str_slice(line, p, n);
    out->msg_unesc = 0;
    return 1;
}

static b32 log_csv_key_in(Str k, const char *const *list, isize cnt) {
    for (isize i = 0; i < cnt; ++i) {
        if (str_eq_nocase(k, str_from_cstr(list[i]))) return 1;
    }
    return 0;
}

static b32 log_csv_try_logfmt(Str line, LogCsvRow *out) {
    static const char *const kTsKeys[] = { "time", "ts", "timestamp", "date", "datetime", "t" };
    static const char *const kLvKeys[] = { "level", "lvl", "severity", "sev" };
    static const char *const kSrcKeys[] = {
        "source", "src", "component", "comp", "logger", "service", "svc",
        "module", "mod", "app", "caller", "subsystem",
    };
    static const char *const kMsgKeys[] = { "msg", "message", "err", "error", "text" };

    const u8 *d = line.data;
    isize n = line.len, p = log_csv_skip_ws(d, n, 0);
    if (p >= n || !ascii_is_alpha(d[p])) return 0;
    LogCsvRow r = {0};
    i32 kv_cnt = 0, known_cnt = 0;
    for (i32 step = 0; step < LOG_CSV_MAX_KV_SCAN && p < n; ++step) {
        p = log_csv_skip_ws(d, n, p);
        if (p >= n) break;
        isize k0 = p;
        while (p < n && (ascii_is_alnum(d[p]) || d[p] == '_' || d[p] == '-' || d[p] == '.')) p++;
        if (p == k0 || p >= n || d[p] != '=') return 0;
        Str key = str_make(d + k0, p++ - k0), val = STR_EMPTY;
        b32 quoted = 0;
        if (p < n && d[p] == '"') {
            quoted = 1;
            isize v0 = ++p;
            while (p < n) {
                if (d[p] == '\\' && p + 1 < n) {
                    p += 2;
                    continue;
                }
                if (d[p] == '"') break;
                p++;
            }
            val = str_make(d + v0, p - v0);
            if (p < n && d[p] == '"') p++;
        } else {
            isize v0 = p;
            while (p < n && d[p] != ' ' && d[p] != '\t') p++;
            val = str_make(d + v0, p - v0);
        }
        kv_cnt++;
        if (r.ts.len == 0 && log_csv_key_in(key, kTsKeys, countof(kTsKeys))) {
            r.ts = val;
            known_cnt++;
        } else if (r.level.len == 0 && log_csv_key_in(key, kLvKeys, countof(kLvKeys))) {
            r.level = val;
            known_cnt++;
        } else if (r.source.len == 0 && log_csv_key_in(key, kSrcKeys, countof(kSrcKeys))) {
            r.source = val;
            known_cnt++;
        } else if (r.msg.len == 0 && log_csv_key_in(key, kMsgKeys, countof(kMsgKeys))) {
            r.msg = val;
            r.msg_unesc = quoted;
            known_cnt++;
        }
    }
    if (kv_cnt < LOG_CSV_MIN_KV_PAIRS || known_cnt == 0) return 0;
    if (r.msg.len == 0) r.msg = line;
    *out = r;
    return 1;
}

static b32 log_csv_try_clf(Str line, LogCsvRow *out) {
    const u8 *d = line.data;
    isize n = line.len, lb = str_find(line, STR("["));
    if (lb <= 0 || lb > LOG_CSV_SRC_MAX_LEN) return 0;
    isize rb = str_find(str_slice(line, lb + 1, n), STR("]"));
    if (rb <= 0) return 0;
    rb += lb + 1;
    if (log_csv_scan_clf_ts(d, rb, lb + 1) <= lb + 1) return 0;
    isize p = 0, mp = log_csv_skip_ws(d, n, rb + 1);
    Str host = log_csv_next_tok(d, lb, &p), lv = STR("INFO");
    if (mp < n && d[mp] == '"') {
        isize q = mp + 1;
        while (q < n && d[q] != '"') q += (d[q] == '\\' && q + 1 < n) ? 2 : 1;
        if (q < n) {
            isize sp = q + 1;
            i64 status = 0;
            if (str_parse_i64(log_csv_next_tok(d, n, &sp), &status)) {
                if (status >= LOG_CSV_HTTP_ERR && status <= LOG_CSV_HTTP_MAX) lv = STR("ERROR");
                else if (status >= LOG_CSV_HTTP_WARN && status < LOG_CSV_HTTP_ERR) lv = STR("WARN");
            }
        }
    }
    *out = (LogCsvRow){ str_slice(line, lb + 1, rb), lv, host, str_slice(line, mp, n), 0 };
    return 1;
}

static b32 log_csv_is_space_src(const u8 *d, isize n, isize s0, isize s1, isize after) {
    if (s1 <= s0 || after >= n || (d[after] != ' ' && d[after] != '\t')) return 0;
    if (!ascii_is_alpha(d[s0]) && d[s0] != '_') return 0;
    if (!ascii_is_alnum(d[s1 - 1])) return 0;
    isize next_p = log_csv_skip_ws(d, n, after);
    if (next_p >= n) return 0;
    if (after > s1) return 1;
    if (d[next_p] == '-' && next_p + 1 < n && (d[next_p + 1] == ' ' || d[next_p + 1] == '\t')) return 1;
    b32 has_sep = 0, has_dash = 0, has_upper = 0;
    for (isize i = s0; i < s1; ++i) {
        u8 ch = d[i];
        if (ch == '.' || ch == '_' || ch == '/') has_sep = 1;
        else if (ch == '-') has_dash = 1;
        else if (ch >= 'A' && ch <= 'Z') has_upper = 1;
    }
    if (has_sep || (has_dash && !has_upper)) return 1;
    isize k = next_p;
    if (ascii_is_alpha(d[k]) || d[k] == '_') {
        while (k < n && (ascii_is_alnum(d[k]) || d[k] == '_' || d[k] == '-' || d[k] == '.')) k++;
        if (k > next_p && k < n && d[k] == '=') return 1;
    }
    return 0;
}

static b32 log_csv_try_structured(Str line, LogCsvRow *out) {
    const u8 *d = line.data;
    isize n = line.len;
    isize p = log_csv_skip_ws(d, n, 0);
    LogCsvRow r = {0};

    if (p < n && d[p] == '<') {
        isize q = p + 1;
        i32 pri = 0;
        while (q < n && ascii_is_digit(d[q]) && q - (p + 1) < LOG_CSV_PRI_MAX_DIG) {
            pri = pri * STR_DEC_BASE + (i32)(d[q++] - '0');
        }
        if (q > p + 1 && q < n && d[q] == '>') {
            r.level = str_from_cstr(kLogRfcSev[pri & LOG_CSV_SEV_MASK]);
            p = q + 1;
        }
    }

    for (i32 pass = 0; pass < LOG_CSV_HDR_PASSES && p < n; ++pass) {
        p = log_csv_skip_ws(d, n, p);
        if (p < n && (r.ts.len > 0 || r.level.len > 0) &&
            (d[p] == '|' || (d[p] == '-' && p + 1 < n && d[p + 1] == ' '))) {
            p = log_csv_skip_ws(d, n, p + 1);
        }
        if (p >= n) break;

        if (d[p] == '[') {
            isize lim = isize_min(n, p + LOG_CSV_SRC_MAX_LEN + 2);
            isize rb_rel = str_find(str_slice(line, p + 1, lim), STR("]"));
            if (rb_rel > 0) {
                isize rb = p + 1 + rb_rel;
                Str inner = str_trim(str_slice(line, p + 1, rb));
                if (r.ts.len == 0 && (log_csv_scan_iso_ts(inner.data, inner.len, 0) > 0 ||
                                      log_csv_scan_clf_ts(inner.data, inner.len, 0) > 0 ||
                                      log_csv_scan_time(inner.data, inner.len, 0) > 0)) {
                    r.ts = inner;
                    p = rb + 1;
                    continue;
                }
                if (r.level.len == 0 && log_csv_is_level(inner)) {
                    r.level = inner;
                    p = rb + 1;
                    continue;
                }
                if (r.source.len == 0 && (r.ts.len > 0 || r.level.len > 0) && inner.len > 0) {
                    r.source = inner;
                    p = rb + 1;
                    continue;
                }
            }
            break;
        }

        if (r.ts.len == 0) {
            isize te = log_csv_scan_iso_ts(d, n, p);
            b32 is_sys = 0;
            if (te <= p) te = log_csv_scan_time(d, n, p);
            if (te <= p) {
                te = log_csv_scan_syslog_ts(d, n, p);
                is_sys = (te > p);
            }
            if (te > p && (te >= n || d[te] == ' ' || d[te] == '\t' || d[te] == '|' || d[te] == ',')) {
                r.ts = str_slice(line, p, te);
                p = te;
                if (is_sys) {
                    isize sp = p;
                    Str host = log_csv_next_tok(d, n, &sp);
                    Str proc = log_csv_next_tok(d, n, &sp);
                    if (host.len > 0 && proc.len > 1 && proc.data[proc.len - 1] == ':') {
                        Str sname = str_slice(proc, 0, proc.len - 1);
                        isize lb = str_find(sname, STR("["));
                        if (lb > 0) sname = str_slice(sname, 0, lb);
                        r.source = sname;
                        p = sp;
                    }
                }
                continue;
            }
        }

        if (r.level.len == 0 && ascii_is_alpha(d[p])) {
            isize w0 = p;
            isize w1 = p;
            while (w1 < n && ascii_is_alpha(d[w1]) && w1 - w0 <= LOG_CSV_DATE_LEN) w1++;
            Str w = str_make(d + w0, w1 - w0);
            if (log_csv_is_level(w) && (w1 >= n || d[w1] == ' ' || d[w1] == '\t' || d[w1] == ':' || d[w1] == '|')) {
                r.level = w;
                p = (w1 < n && d[w1] == ':') ? (w1 + 1) : w1;
                continue;
            }
        }

        if (r.source.len == 0 && (r.ts.len > 0 || r.level.len > 0) &&
            (ascii_is_alnum(d[p]) || d[p] == '_')) {
            isize s0 = p;
            isize s1 = p;
            while (s1 < n && s1 - s0 < LOG_CSV_SRC_MAX_LEN &&
                   (ascii_is_alnum(d[s1]) || d[s1] == '_' || d[s1] == '-' || d[s1] == '.' || d[s1] == '/')) {
                s1++;
            }
            isize after = s1;
            if (after < n && d[after] == '[') {
                while (after < n && d[after] != ']' && after - s1 < LOG_CSV_DATE_LEN) after++;
                if (after < n && d[after] == ']') after++;
            }
            if (s1 > s0 && after < n && d[after] == ':' &&
                (after + 1 >= n || d[after + 1] == ' ' || d[after + 1] == '\t')) {
                r.source = str_make(d + s0, s1 - s0);
                p = after + 1;
                continue;
            }
            isize pipe = log_csv_skip_ws(d, n, s1);
            if (s1 > s0 && pipe < n && d[pipe] == '|') {
                r.source = str_make(d + s0, s1 - s0);
                p = pipe + 1;
                continue;
            }
            if (r.level.len > 0 && log_csv_is_space_src(d, n, s0, s1, after)) {
                r.source = str_make(d + s0, s1 - s0);
                p = after;
                continue;
            }
        }
        break;
    }

    if (r.ts.len == 0 && r.level.len == 0) return 0;
    p = log_csv_skip_ws(d, n, p);
    if (p + 1 < n && (d[p] == '-' || d[p] == '|') && (d[p + 1] == ' ' || d[p + 1] == '\t')) {
        p = log_csv_skip_ws(d, n, p + 1);
    }
    r.msg = str_slice(line, p, n);
    *out = r;
    return 1;
}

static void log_csv_parse_line(Str line, LogCsvRow *out) {
    mem_zero(out, sizeof(*out));
    if (log_csv_try_rfc5424(line, out)) return;
    if (log_csv_try_logfmt(line, out)) return;
    if (log_csv_try_clf(line, out)) return;
    if (log_csv_try_structured(line, out)) return;
    out->msg = line;
}

/* ---- Public Entry Point ---- */

b32 note_log_to_csv(Arena *a, Str log_text, Str *out_csv) {
    if (out_csv) *out_csv = STR_EMPTY;
    if (!a || !out_csv) return 0;

    LogCsvBuf buf = {0};
    Str hdr = STR("Timestamp,Level,Source,Message\n");
    log_csv_bytes(&buf, hdr.data, hdr.len);

    if (log_text.data && log_text.len > 0) {
        const u8 *d = log_text.data;
        isize n = log_text.len;
        isize pos = 0;
        i32 rows = 0;
        while (pos < n && rows < LOG_CSV_MAX_ROWS && !buf.capped && !buf.oom) {
            isize ls = pos;
            while (pos < n && d[pos] != '\n') pos++;
            isize le = pos;
            if (pos < n && d[pos] == '\n') pos++;
            while (le > ls && d[le - 1] == '\r') le--;
            if (le <= ls) continue;
            LogCsvRow row;
            log_csv_parse_line(str_make(d + ls, le - ls), &row);
            log_csv_emit_row(&buf, &row);
            rows++;
        }
    }

    b32 ok = !buf.oom;
    if (ok && buf.data && buf.len > 0) {
        *out_csv = str_clone(a, str_make(buf.data, buf.len));
    }
    if (buf.data) os_mem_free(buf.data);
    return ok;
}

#else /* NOTE_LOG_TABLE_UI */

enum {
    LOG_UI_COL_TS = 0, LOG_UI_COL_LEVEL = 1, LOG_UI_COL_SRC = 2, LOG_UI_COL_MSG = 3, LOG_UI_MIN_COLS = 4,
    LOG_UI_WARN_DK_R = 229, LOG_UI_WARN_DK_G = 169, LOG_UI_WARN_DK_B = 59,
    LOG_UI_WARN_LT_R = 180, LOG_UI_WARN_LT_G = 112, LOG_UI_WARN_LT_B = 10,
    LOG_UI_LIGHT_LUMA = 128, LOG_UI_SEV_BG_ALPHA = 28, LOG_UI_FLT_W_DP = 164, LOG_UI_FLT_MIN_W = 80,
    LOG_UI_MSG_BASE_DP = 320, LOG_UI_MSG_BASE_MIN = 200, LOG_UI_DET_PAD_DP = 6, LOG_UI_DET_PAD_MIN = 4,
    LOG_UI_DET_MIN_H = 44, LOG_UI_DET_LINES = 2, LOG_UI_FIND_PROBE = 12, LOG_UI_MAX_SORT_ROWS = 50000,
};

static const u64 LOG_UI_HASH_MIX = 0x9E3779B97F4A7C15ull;

static inline u8 note_log_get_sev_mask(const NoteTab *tab) {
    const NoteTabV3Ext *v3 = note_tbl_is_log(tab) ? note_tab_v3_get(tab) : 0;
    return v3 ? v3->log_sev_mask : 0;
}
void note_log_set_sev_mask_pub(NoteTab *tab, u8 mask) {
    if (!tab) return;
    NoteTabV3Ext *v3 = note_tab_v3_ensure(tab);
    u8 m = mask & (u8)LOG_SEV_MASK_ALL4;
    if (v3) v3->log_sev_mask = (m == (u8)LOG_SEV_MASK_ALL4) ? 0 : m;
    if (tab->table) {
        NoteTblUxExt *ux = note_tbl_ux_ext_get(tab->table);
        if (ux) ux->filter_q_hash = 0;
        tab->table->scroll_row = 0;
        tab->table->scroll_rem_px = 0.0f;
    }
}
u8 note_log_classify_sev_pub(Str level) { return note_log_classify_sev(level); }
isize note_log_read_csv_line_pub(const NoteTab *tab, i64 row, u8 *buf, isize cap) {
    const NoteDoc *doc = note_tbl_doc_const(tab);
    if (!doc || !buf || cap <= 1 || row < 0 || row >= doc_total_lines(doc)) return 0;
    i64 got = doc_read_line(doc, row, buf, cap - 1, 0, 0);
    buf[got > 0 ? got : 0] = 0;
    return (isize)(got > 0 ? got : 0);
}
static inline Str note_log_cell_str(const u8 *tb, const NoteTblCell *cs, i32 nc, i32 col) {
    return (col >= 0 && col < nc && cs[col].text_len > 0) ? str_make(tb + cs[col].text_off, cs[col].text_len) : STR_EMPTY;
}
static inline Color note_log_sev_color(const ThemePalette *th, u8 sev) {
    if (sev == (u8)LOG_SEV_BIT_ERR) return th->danger_fg;
    if (sev == (u8)LOG_SEV_BIT_WARN) {
        return (th->bg.r > LOG_UI_LIGHT_LUMA)
                   ? rgba(LOG_UI_WARN_LT_R, LOG_UI_WARN_LT_G, LOG_UI_WARN_LT_B, RGBA_MAX)
                   : rgba(LOG_UI_WARN_DK_R, LOG_UI_WARN_DK_G, LOG_UI_WARN_DK_B, RGBA_MAX);
    }
    return (sev == (u8)LOG_SEV_BIT_INFO) ? th->accent_bg : th->muted_text;
}
static void note_log_style_level_cell(const ThemePalette *th, Str level,
                                      b32 *io_has_bg, Color *io_bg, Color *io_fg, b32 *out_bold) {
    u8 sev = note_log_classify_sev(level);
    Color fc = note_log_sev_color(th, sev);
    *io_fg = fc;
    if (out_bold) *out_bold = (sev != (u8)LOG_SEV_BIT_DEBUG && sev != (u8)LOG_SEV_BIT_OTHER) ? 1 : 0;
    if (sev == (u8)LOG_SEV_BIT_ERR || sev == (u8)LOG_SEV_BIT_WARN || sev == (u8)LOG_SEV_BIT_INFO) {
        *io_has_bg = 1;
        *io_bg = rgba(fc.r, fc.g, fc.b, LOG_UI_SEV_BG_ALPHA);
    }
}
static void note_log_fit_msg_col(const NoteApp *app, const NoteTab *tab, NoteTableState *ts, Rect ed_r) {
    if (!app || !note_tbl_is_log(tab) || !ts || ts->col_count < LOG_UI_MIN_COLS || ts->col_manual[LOG_UI_COL_MSG] || ed_r.w <= 0) return;
    f32 dpi = editor_dpi(app), z = note_app_effective_scale(app);
    const NoteDoc *doc = note_tbl_doc_const(tab);
    i32 gut_w = note_table_calc_gutter_w(i64_max(1, doc ? doc_total_lines(doc) : 1), editor_font_px(app), dpi,
                                         NTBL_GUTTER_W_DP, NTBL_GUTTER_MIN_W, NTBL_GUTTER_PAD_X_DP, NTBL_GUTTER_PAD_MIN, NTBL_GUTTER_MIN_DIGS);
    i32 other = ts->col_widths[LOG_UI_COL_TS] + ts->col_widths[LOG_UI_COL_LEVEL] + ts->col_widths[LOG_UI_COL_SRC];
    i32 rem = ed_r.w - gut_w - ui_sc(z, app->tw.sbar_w, NE_VBAR_MIN_W) - other;
    i32 base_cap = ui_sc(dpi, (f32)LOG_UI_MSG_BASE_DP, LOG_UI_MSG_BASE_MIN);
    ts->col_widths[LOG_UI_COL_MSG] = i32_max(i32_min(ts->col_widths[LOG_UI_COL_MSG], base_cap), rem);
}
static i32 note_log_detail_strip_h(const NoteApp *app, i32 row_h) {
    f32 z = note_app_effective_scale(app);
    OS_FontMetrics fm11 = os_font_metrics(OS_FONT_BOLD, ui_font_px(z, app->tw.font_ui_xs));
    i32 pad = ui_sc(z, (f32)LOG_UI_DET_PAD_DP, LOG_UI_DET_PAD_MIN);
    return i32_max(LOG_UI_DET_MIN_H, fm11.line_height + row_h * LOG_UI_DET_LINES + pad * 2);
}
static void note_log_refresh_filter(const NoteTab *tab, const NoteTableState *ts, NoteTblUxExt *ux) {
    const NoteDoc *doc = note_tbl_doc_const(tab);
    if (!doc) return;
    Str q = textbox_str(&ux->filter_box);
    u8 mask = note_log_get_sev_mask(tab), delim = note_tbl_delim(tab->lang);
    u64 qh = ((q.len > 0) ? hash64_str(q) : 1u) ^ ((u64)mask * LOG_UI_HASH_MIX);
    if (ux->filter_doc_gen == doc->edit_gen && ux->filter_doc_bytes == doc->total_bytes &&
        ux->filter_q_hash == qh && ux->filter_has_header == ts->has_header && ux->filter_delim == delim) return;
    ux->vis_count = 0;
    i64 lim = i64_min(doc_total_lines(doc), (i64)NOTE_TBL_SORT_MAX_ROWS);
    ArenaTemp sc = scratch_begin(0, 0);
    u8 *lb = arena_push_raw(sc.arena, u8, NOTE_LINE_READ_CAP), *tb = arena_push_raw(sc.arena, u8, NOTE_TBL_CELL_TEXT_CAP);
    NoteTblCell *cs = arena_push_raw(sc.arena, NoteTblCell, NOTE_TBL_MAX_COLS);
    u8 parent_sev = (u8)LOG_SEV_BIT_OTHER;
    for (i64 r = ts->has_header ? 1 : 0; r < lim; ++r) {
        i32 nc = note_tbl_read_parse(doc, r, delim, lb, cs, tb);
        Str tss = str_trim(note_log_cell_str(tb, cs, nc, LOG_UI_COL_TS)), lvs = str_trim(note_log_cell_str(tb, cs, nc, LOG_UI_COL_LEVEL));
        u8 sev = (tss.len == 0 && lvs.len == 0) ? parent_sev : note_log_classify_sev(lvs);
        if (tss.len > 0 || lvs.len > 0) parent_sev = sev;
        if (mask != 0 && (sev & mask) == 0) continue;
        if (q.len > 0) {
            b32 qhit = 0;
            for (i32 c = 0; c < nc && !qhit; ++c) {
                if (cs[c].text_len > 0 && note_tbl_str_contains_nocase(str_make(tb + cs[c].text_off, cs[c].text_len), q)) qhit = 1;
            }
            if (!qhit) continue;
        }
        if (ux->vis_count >= ux->vis_cap) {
            i64 ncap = (ux->vis_cap > 0) ? (ux->vis_cap * 2) : (i64)NTBL_UX_VIS_INIT_CAP;
            i64 *nr = (i64 *)os_mem_realloc(ux->vis_rows, (usize)ncap * sizeof(i64));
            if (!nr) break;
            ux->vis_rows = nr;
            ux->vis_cap = ncap;
        }
        ux->vis_rows[ux->vis_count++] = r;
    }
    scratch_end(sc);
    ux->filter_doc_gen = doc->edit_gen;
    ux->filter_doc_bytes = doc->total_bytes;
    ux->filter_q_hash = qh;
    ux->filter_has_header = ts->has_header;
    ux->filter_delim = delim;
}
static i64 note_log_doc_row_to_vis(const NoteTab *tab, const NoteTableState *ts, i64 doc_row) {
    if (!note_tbl_ux_filter_active(tab, ts)) return i64_max(0, doc_row - (ts->has_header ? 1 : 0));
    NoteTblUxExt *ux = note_tbl_ux_ext_ensure(ts);
    if (!ux) return 0;
    note_tbl_ux_refresh_filter(tab, ts, ux);
    for (i64 i = 0; i < ux->vis_count; ++i) if (ux->vis_rows[i] == doc_row) return i;
    return 0;
}
static b32 note_log_sync_find_cursor(NoteTab *tab, NoteTableState *ts, i64 raw_off,
                                     Str query, b32 case_sens, b32 whole_word) {
    NoteDoc *csv = note_tbl_doc(tab, ts);
    if (!csv) return 0;
    i64 csv_total = doc_total_lines(csv);
    if (csv_total <= 1) {
        note_tbl_set_cursor(ts, 0, 0, 0);
        return 1;
    }
    i64 off = i64_clamp(0, raw_off, tab->doc.total_bytes), raw_ln = doc_line_from_offset(&tab->doc, off), raw_ls = 0;
    ArenaTemp sc = scratch_begin(0, 0);
    u8 *rlb = arena_push_raw(sc.arena, u8, NOTE_LINE_READ_CAP), *lb = arena_push_raw(sc.arena, u8, NOTE_LINE_READ_CAP);
    u8 *tb = arena_push_raw(sc.arena, u8, NOTE_TBL_CELL_TEXT_CAP);
    NoteTblCell *cs = arena_push_raw(sc.arena, NoteTblCell, NOTE_TBL_MAX_COLS);
    i64 rlen = doc_read_line(&tab->doc, raw_ln, rlb, NOTE_LINE_READ_CAP, &raw_ls, 0);
    Str raw_line = str_make(rlb, (isize)rlen);
    isize rel = (isize)i64_clamp(0, off - raw_ls, rlen), pe = rel;
    while (query.len <= 0 && pe < raw_line.len && pe - rel < LOG_UI_FIND_PROBE && raw_line.data[pe] != ' ' && raw_line.data[pe] != '\t') pe++;
    Str needle = (query.len > 0) ? query : str_slice(raw_line, rel, pe);
    u8 delim = note_tbl_delim(tab->lang);
    i64 target_row = 1;
    if (!table_col_h_is_valid(ts->sort_col)) {
        if (csv_total == doc_total_lines(&tab->doc) + 1) target_row = raw_ln + 1;
        else {
            i64 cnt = 0;
            for (i64 r = 0; r < raw_ln && cnt < (i64)LOG_UI_MAX_SORT_ROWS; ++r) {
                i64 ls = 0, le = 0;
                doc_line_bounds(&tab->doc, r, &ls, &le, 0);
                if (le > ls) cnt++;
            }
            target_row = 1 + cnt;
        }
        target_row = i64_clamp(1, target_row, csv_total - 1);
    } else {
        i64 fallback = IDX_NONE, scan_lim = i64_min(csv_total, (i64)LOG_UI_MAX_SORT_ROWS);
        for (i64 r = 1; r < scan_lim; ++r) {
            i32 nc = note_tbl_read_parse(csv, r, delim, lb, cs, tb);
            Str ms = note_log_cell_str(tb, cs, nc, LOG_UI_COL_MSG), ts_c = note_log_cell_str(tb, cs, nc, LOG_UI_COL_TS);
            if (ms.len > 0 && str_find(raw_line, ms) >= 0 && (ts_c.len == 0 || str_find(raw_line, ts_c) >= 0)) {
                fallback = r;
                break;
            }
            for (i32 c = 0; fallback < 0 && needle.len > 0 && c < nc; ++c) {
                Str cv = note_log_cell_str(tb, cs, nc, c);
                if (md_hl_find_next(cv, 0, (i32)cv.len, needle, case_sens, (query.len > 0) ? whole_word : 0) >= 0) fallback = r;
            }
        }
        if (fallback > 0) target_row = fallback;
    }
    i32 nc = note_tbl_read_parse(csv, target_row, delim, lb, cs, tb);
    i32 target_col = i32_min(LOG_UI_COL_MSG, i32_max(0, nc - 1));
    for (i32 c = 0; needle.len > 0 && c < nc; ++c) {
        Str cv = note_log_cell_str(tb, cs, nc, c);
        if (md_hl_find_next(cv, 0, (i32)cv.len, needle, case_sens, (query.len > 0) ? whole_word : 0) >= 0) {
            target_col = c;
            break;
        }
    }
    scratch_end(sc);
    if (ts->col_count <= target_col) ts->col_count = i32_clamp(1, target_col + 1, NOTE_TBL_MAX_COLS);
    ts->col_selected = table_col_h_nil();
    note_tbl_set_cursor(ts, target_row, target_col, 0);
    return 1;
}
static NoteTblSortStatus note_log_sort_by_col(NoteDoc *doc, u8 delim, i32 col, b32 desc, b32 has_header, f64 now_sec) {
    if (!doc || col < 0 || col >= NOTE_TBL_MAX_COLS || doc->total_bytes <= 0) return NOTE_TBL_SORT_ERR;
    if (doc->total_bytes > (i64)NOTE_TBL_SORT_MAX_BYTES) return NOTE_TBL_SORT_TOO_BIG;
    NoteTblDocLines dl;
    b32 ml_q = 0;
    if (!note_tbl_load_doc_checked(doc, delim, &dl, &ml_q)) return ml_q ? NOTE_TBL_SORT_ML_QUOTES : NOTE_TBL_SORT_TOO_BIG;
    isize start_row = has_header ? 1 : 0, data_n = (dl.line_count > start_row) ? (dl.line_count - start_row) : 0;
    if (data_n <= 1) {
        note_tbl_free_doc_lines(&dl);
        return NOTE_TBL_SORT_UNCHANGED;
    }
    isize *g_first = (isize *)os_mem_alloc((usize)data_n * sizeof(isize));
    isize *g_cnt = (isize *)os_mem_alloc((usize)data_n * sizeof(isize));
    NoteTblSortRow *rows = (NoteTblSortRow *)os_mem_alloc((usize)data_n * NOTE_TBL_GROW_FACTOR * sizeof(NoteTblSortRow));
    if (!g_first || !g_cnt || !rows) {
        os_mem_free(g_first);
        os_mem_free(g_cnt);
        os_mem_free(rows);
        note_tbl_free_doc_lines(&dl);
        return NOTE_TBL_SORT_ERR;
    }
    ArenaTemp sc = scratch_begin(0, 0);
    NoteTblCell *cells = arena_push_raw(sc.arena, NoteTblCell, NOTE_TBL_MAX_COLS);
    u8 *tbuf = arena_push_raw(sc.arena, u8, NOTE_TBL_CELL_TEXT_CAP);
    Arena key_a = arena_create(KB(NOTE_TBL_KEY_ARENA_KB));
    isize gn = 0;
    for (isize i = 0; i < data_n; ++i) {
        Str line = dl.lines[start_row + i];
        i32 nc = note_tbl_parse_row(line, delim, cells, NOTE_TBL_MAX_COLS, tbuf, NOTE_TBL_CELL_TEXT_CAP, 0);
        if (str_trim(note_log_cell_str(tbuf, cells, nc, LOG_UI_COL_TS)).len == 0 &&
            str_trim(note_log_cell_str(tbuf, cells, nc, LOG_UI_COL_LEVEL)).len == 0 && gn > 0) {
            g_cnt[gn - 1]++;
            continue;
        }
        Str key = (col < nc) ? str_clone(&key_a, note_log_cell_str(tbuf, cells, nc, col)) : STR_EMPTY;
        f64 nv = 0.0;
        b32 empty = (str_trim(key).len == 0) ? 1 : 0, is_num = (!empty && note_tbl_str_is_numeric(key, &nv)) ? 1 : 0;
        g_first[gn] = start_row + i;
        g_cnt[gn] = 1;
        rows[gn] = (NoteTblSortRow){ line, key, nv, is_num, empty, gn };
        gn++;
    }
    NoteTblSortStatus status = NOTE_TBL_SORT_UNCHANGED;
    if (gn > 1) {
        note_tbl_merge_sort_rows(rows, rows + gn, gn, desc);
        u8 eol_b[NOTE_TBL_EOL_MAX];
        i64 eol_len = note_tbl_eol_bytes(doc->eol, eol_b);
        NoteTblBuf out = note_tbl_buf_init(dl.src_len + (i64)dl.line_count);
        b32 first_out = 1;
        for (isize r = 0; r < start_row && !out.failed; ++r) {
            if (!first_out) note_tbl_buf_push(&out, eol_b, eol_len);
            note_tbl_buf_push_str(&out, dl.lines[r]);
            first_out = 0;
        }
        for (isize gi = 0; gi < gn && !out.failed; ++gi) {
            for (isize g = rows[gi].orig_idx, k = 0; k < g_cnt[g] && !out.failed; ++k) {
                if (!first_out) note_tbl_buf_push(&out, eol_b, eol_len);
                note_tbl_buf_push_str(&out, dl.lines[g_first[g] + k]);
                first_out = 0;
            }
        }
        if (!out.failed && dl.has_trailing_eol) note_tbl_buf_push(&out, eol_b, eol_len);
        if (!out.failed && (out.len != dl.src_len || !mem_eq(out.data, dl.src, (usize)out.len))) {
            status = note_tbl_replace_span(doc, 0, doc->total_bytes, out.data, out.len, now_sec) ? NOTE_TBL_SORT_CHANGED : NOTE_TBL_SORT_ERR;
        }
        note_tbl_buf_free(&out);
    }
    scratch_end(sc);
    arena_destroy(&key_a);
    os_mem_free(g_first);
    os_mem_free(g_cnt);
    os_mem_free(rows);
    note_tbl_free_doc_lines(&dl);
    return status;
}
static void note_log_draw_toolbar(NoteUi *ui, NoteTab *tab, NoteTableState *ts, Rect bar_r, i64 vis_rows, i64 total_data) {
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;
    i32 f11 = ui_font_px(z, app->tw.font_ui_xs), gap = ui_sc(z, (f32)NTBL_BAR_GAP_DP, NTBL_BAR_GAP_MIN);
    i32 pad = ui_sc(z, (f32)NSH_BTN_PAD_DP, NSH_BTN_PAD_MIN);
    OS_FontMetrics fm11 = os_font_metrics(OS_FONT_BOLD, f11);
    note_surface_begin(c, NOTE_WT_FORMAT_BAR, STR("log_filter_bar"), bar_r, UI_WF_NONE);
    draw_rect_fill(c, bar_r, th->bar_bg);
    draw_rect_fill(c, rect_get_bottom(bar_r, 1), th->bar_border);
    Rect row = rect_make(bar_r.x + gap, bar_r.y, i32_max(0, bar_r.w - gap * 2), i32_max(1, bar_r.h - 1));
    NoteTblUxExt *ux = note_tbl_ux_ext_ensure(ts);
    if (ux) {
        if (ux->filter_box.len > 0 && row.w >= row.h) {
            Rect fx_r = rect_cut_right(&row, row.h);
            UiBtnResult fxres = ui_icon_button(&ui->f, fx_r, DRAW_ICON_CLOSE, 1, 0, 0, 1);
            if (fxres.hovered) chrome_set_tooltip(ui, &app->anchors, fx_r, STR("Clear log filter"), 1);
            if (fxres.clicked) {
                textbox_clear(&ux->filter_box);
                ts->scroll_row = 0;
                *ui->f.needs_redraw = 1;
            }
        }
        i32 fw = ui_sc(z, (f32)LOG_UI_FLT_W_DP, LOG_UI_FLT_MIN_W);
        if (row.w >= fw + gap) {
            Rect flt_r = rect_cut_right(&row, fw);
            b32 f_foc = (ux->filter_focused && app->focus == FOCUS_EDITOR && app->popover == POP_NONE) ? 1 : 0;
            if (ui_textbox(&ui->f, flt_r, &ux->filter_box, STR("Filter\xE2\x80\xA6"), f_foc)) {
                ux->filter_focused = 1;
                app->focus = FOCUS_EDITOR;
                *ui->f.needs_redraw = 1;
            }
            if (row.w >= gap) (void)rect_cut_right(&row, gap);
        }
    }
    u8 mask = note_log_get_sev_mask(tab);
    static const char *const kSevLbl[] = { "All", "ERR", "WARN", "INFO", "DBG" };
    static const u8 kSevBit[] = { 0, LOG_SEV_BIT_ERR, LOG_SEV_BIT_WARN, LOG_SEV_BIT_INFO, LOG_SEV_BIT_DEBUG };
    for (i32 si = 0; si < (i32)countof(kSevLbl); ++si) {
        Str lbl = str_from_cstr(kSevLbl[si]);
        i32 bw = os_text_width(OS_FONT_BOLD, f11, lbl) + pad;
        if (row.w < bw) break;
        Rect br = rect_cut_left(&row, bw);
        b32 act = (si == 0) ? (mask == 0) : ((mask & kSevBit[si]) != 0);
        UiBtnResult res = ui_button(&ui->f, br, lbl, f11, 1, act, 0, 1);
        if (act && br.w > 2) draw_rect_fill(c, rect_get_bottom(br, NTBL_STRIPE_H), (si == 0) ? th->accent_bg : note_log_sev_color(th, kSevBit[si]));
        if (res.hovered) chrome_set_tooltip(ui, &app->anchors, br, STR("Filter log rows by severity"), 1);
        if (res.clicked) {
            note_log_set_sev_mask_pub(tab, (si == 0) ? 0 : (u8)(mask ^ kSevBit[si]));
            app->focus = FOCUS_EDITOR;
            *ui->f.needs_redraw = 1;
            app->immediate_redraw = 1;
        }
        if (row.w >= gap) (void)rect_cut_left(&row, gap);
    }
    Str cnt_s = (vis_rows != total_data) ? str_fmt(&app->frame, "%lld / %lld rows", vis_rows, total_data) : str_fmt(&app->frame, "%lld rows", total_data);
    if (row.w >= os_text_width(OS_FONT_REGULAR, f11, cnt_s) + gap) {
        draw_text(c, OS_FONT_REGULAR, f11, row.x + gap, row.y + (row.h - fm11.line_height) / 2, cnt_s, th->muted_text);
    }
    note_surface_end(c);
}
static void note_log_draw_detail_strip(NoteUi *ui, const NoteTab *tab, const NoteTableState *ts, Rect strip_r, i64 total_rows) {
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;
    i32 f11 = ui_font_px(z, app->tw.font_ui_xs), fpx = editor_font_px(app), row_h = i32_max(1, editor_line_height(app));
    i32 pad = ui_sc(z, (f32)LOG_UI_DET_PAD_DP, LOG_UI_DET_PAD_MIN);
    OS_FontMetrics fm11 = os_font_metrics(OS_FONT_BOLD, f11), fmm = os_font_metrics(OS_FONT_MONO, fpx);
    note_surface_begin(c, NOTE_WT_SHEET_BAR, STR("log_detail_strip"), strip_r, UI_WF_ALLOW_TEXT_CLIP);
    draw_rect_fill(c, strip_r, th->bar_bg);
    draw_rect_fill(c, rect_get_top(strip_r, 1), th->gutter_border);
    Rect inner = rect_make(strip_r.x + pad, strip_r.y + pad, i32_max(1, strip_r.w - pad * 2), i32_max(1, strip_r.h - pad * 2));
    i64 sel_r = (ts->has_header && ts->cur_row == 0 && total_rows > 1) ? note_tbl_ux_vis_to_doc_row(tab, ts, 0, total_rows) : ts->cur_row;
    const NoteDoc *doc = note_tbl_doc_const(tab);
    ArenaTemp sc = scratch_begin(0, 0);
    u8 *lb = arena_push_raw(sc.arena, u8, NOTE_LINE_READ_CAP), *tb = arena_push_raw(sc.arena, u8, NOTE_TBL_CELL_TEXT_CAP);
    NoteTblCell *cs = arena_push_raw(sc.arena, NoteTblCell, NOTE_TBL_MAX_COLS);
    NoteWrapSeg *segs = arena_push_raw(sc.arena, NoteWrapSeg, NOTE_WRAP_MAX_SEGS);
    i32 nc = (doc && sel_r >= 0 && sel_r < total_rows) ? note_tbl_read_parse(doc, sel_r, note_tbl_delim(tab->lang), lb, cs, tb) : 0;
    Str ts_s = note_log_cell_str(tb, cs, nc, LOG_UI_COL_TS), lv_s = note_log_cell_str(tb, cs, nc, LOG_UI_COL_LEVEL);
    Str sr_s = note_log_cell_str(tb, cs, nc, LOG_UI_COL_SRC), ms_s = note_log_cell_str(tb, cs, nc, LOG_UI_COL_MSG);
    canvas_push_clip(c, inner);
    i32 mx = inner.x, my = inner.y;
    Str rlbl = str_fmt(&app->frame, "Row %lld", (sel_r > 0) ? sel_r : 1);
    draw_text(c, OS_FONT_BOLD, f11, mx, my, rlbl, th->muted_text);
    mx += os_text_width(OS_FONT_BOLD, f11, rlbl) + pad;
    if (lv_s.len > 0 && mx < inner.x + inner.w) {
        draw_text(c, OS_FONT_BOLD, f11, mx, my, lv_s, note_log_sev_color(th, note_log_classify_sev(lv_s)));
        mx += os_text_width(OS_FONT_BOLD, f11, lv_s) + pad;
    }
    if (ts_s.len > 0 && mx < inner.x + inner.w) {
        draw_text(c, OS_FONT_REGULAR, f11, mx, my, ts_s, th->muted_text);
        mx += os_text_width(OS_FONT_REGULAR, f11, ts_s) + pad;
    }
    if (sr_s.len > 0 && mx < inner.x + inner.w) {
        Str sfit = note_tbl_common_fit_cell(&app->frame, OS_FONT_BOLD, f11, sr_s, i32_max(0, inner.x + inner.w - mx));
        draw_text(c, OS_FONT_BOLD, f11, mx, my, sfit, th->text);
    }
    i32 msg_y = my + fm11.line_height + 2;
    if (ms_s.len > 0 && inner.w > 0) {
        i32 nseg = note_wrap_line(ms_s, OS_FONT_MONO, fpx, note_tab_effective_tab_width(app, tab), inner.w, segs, NOTE_WRAP_MAX_SEGS);
        i32 draw_n = i32_min(nseg, LOG_UI_DET_LINES);
        for (i32 si = 0; si < draw_n; ++si) {
            Str ls = (si == draw_n - 1 && nseg > draw_n)
                         ? note_tbl_common_fit_cell(&app->frame, OS_FONT_MONO, fpx, str_slice(ms_s, segs[si].start, ms_s.len), inner.w)
                         : str_slice(ms_s, segs[si].start, segs[si].end);
            i32 ly = msg_y + si * row_h;
            if (ly + fmm.line_height <= inner.y + inner.h + 2) draw_text(c, OS_FONT_MONO, fpx, inner.x, ly, ls, th->text);
        }
    }
    canvas_pop_clip(c);
    scratch_end(sc);
    note_surface_end(c);
}

#endif /* NOTE_LOG_TABLE_UI */
