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
    LOG_CSV_MAX_ROWS      = 50000,
    LOG_CSV_MAX_BYTES     = 16 * 1024 * 1024,
    LOG_CSV_INIT_CAP      = 4096,
    LOG_CSV_PRI_MAX_DIG   = 3,
    LOG_CSV_SEV_MASK      = 7,
    LOG_CSV_DATE_LEN      = 10,
    LOG_CSV_TIME_LEN      = 8,
    LOG_CSV_TIME_M_OFF    = 3,
    LOG_CSV_TIME_S_OFF    = 6,
    LOG_CSV_DATE_D2_OFF   = 5,
    LOG_CSV_DATE_D3_OFF   = 8,
    LOG_CSV_MON_LEN       = 3,
    LOG_CSV_YEAR_LEN      = 4,
    LOG_CSV_TZ_COLON_LEN  = 6,
    LOG_CSV_TZ_PLAIN_LEN  = 5,
    LOG_CSV_CLF_MIN       = 20,
    LOG_CSV_MIN_KV_PAIRS  = 2,
    LOG_CSV_MAX_KV_SCAN   = 64,
    LOG_CSV_SRC_MAX_LEN   = 48,
    LOG_CSV_HDR_PASSES    = 4,
    LOG_CSV_HTTP_WARN     = 400,
    LOG_CSV_HTTP_ERR      = 500,
    LOG_CSV_HTTP_MAX      = 599,
    LOG_CSV_MAX_FRAC      = 16,
    LOG_CSV_RFC5424_SD_MAX = 8,
};

typedef struct {
    u8   *data;
    isize len;
    isize cap;
    b32   capped;
    b32   oom;
} LogCsvBuf;

typedef struct {
    Str ts;
    Str level;
    Str source;
    Str msg;
    b32 msg_unesc;
} LogCsvRow;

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
            } else if (nx == '\\') {
                log_csv_byte(b, '\\');
            } else if (nx == 'n') {
                log_csv_byte(b, '\n');
            } else if (nx == 't') {
                log_csv_byte(b, '\t');
            } else {
                log_csv_byte(b, nx);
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
    static const char *const kSev[] = {
        "EMERG", "ALERT", "CRIT", "ERROR", "WARN", "NOTICE", "INFO", "DEBUG",
    };
    const u8 *d = line.data;
    isize n = line.len;
    if (n < LOG_CSV_TIME_LEN || d[0] != '<') return 0;
    isize p = 1;
    i32 pri = 0;
    while (p < n && ascii_is_digit(d[p]) && p - 1 < LOG_CSV_PRI_MAX_DIG) {
        pri = pri * STR_DEC_BASE + (i32)(d[p] - '0');
        p++;
    }
    if (p == 1 || p + 2 >= n || d[p] != '>' || d[p + 1] != '1' || d[p + 2] != ' ') return 0;
    p += 2;
    Str ts = log_csv_next_tok(d, n, &p);
    Str host = log_csv_next_tok(d, n, &p);
    Str app = log_csv_next_tok(d, n, &p);
    Str proc = log_csv_next_tok(d, n, &p);
    (void)proc;
    if (ts.len == 0 || host.len == 0 || app.len == 0) return 0;

    isize save = p;
    Str t1 = log_csv_next_tok(d, n, &p);
    if (str_eq(t1, STR("-"))) {
        isize after_t1 = p;
        isize np = log_csv_skip_ws(d, n, p);
        if (np < n && d[np] == '[') {
            p = log_csv_skip_sd(d, n, np);
        } else {
            Str t2 = log_csv_next_tok(d, n, &after_t1);
            if (str_eq(t2, STR("-"))) p = after_t1;
        }
    } else if (t1.len > 0 && t1.data[0] == '[') {
        p = log_csv_skip_sd(d, n, log_csv_skip_ws(d, n, save));
    } else if (t1.len > 0) {
        isize np = log_csv_skip_ws(d, n, p);
        if (np < n && d[np] == '[') {
            p = log_csv_skip_sd(d, n, np);
        } else if (np < n && d[np] == '-' && (np + 1 >= n || d[np + 1] == ' ' || d[np + 1] == '\t')) {
            p = np + 1;
        } else {
            p = save;
        }
    }
    p = log_csv_skip_ws(d, n, p);
    out->ts = str_eq(ts, STR("-")) ? STR_EMPTY : ts;
    out->level = str_from_cstr(kSev[pri & LOG_CSV_SEV_MASK]);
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
    isize n = line.len;
    isize p = log_csv_skip_ws(d, n, 0);
    if (p >= n || !ascii_is_alpha(d[p])) return 0;

    LogCsvRow r = {0};
    i32 kv_cnt = 0;
    i32 known_cnt = 0;
    for (i32 step = 0; step < LOG_CSV_MAX_KV_SCAN && p < n; ++step) {
        p = log_csv_skip_ws(d, n, p);
        if (p >= n) break;
        isize k0 = p;
        while (p < n && (ascii_is_alnum(d[p]) || d[p] == '_' || d[p] == '-' || d[p] == '.')) p++;
        if (p == k0 || p >= n || d[p] != '=') return 0;
        Str key = str_make(d + k0, p - k0);
        p++;
        b32 quoted = 0;
        Str val = STR_EMPTY;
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
    isize n = line.len;
    isize lb = str_find(line, STR("["));
    if (lb <= 0 || lb > LOG_CSV_SRC_MAX_LEN) return 0;
    isize rb = str_find(str_slice(line, lb + 1, n), STR("]"));
    if (rb <= 0) return 0;
    rb += lb + 1;
    if (log_csv_scan_clf_ts(d, rb, lb + 1) <= lb + 1) return 0;

    isize p = 0;
    Str host = log_csv_next_tok(d, lb, &p);
    isize mp = log_csv_skip_ws(d, n, rb + 1);
    Str msg = str_slice(line, mp, n);
    Str lv = STR("INFO");
    if (mp < n && d[mp] == '"') {
        isize q = mp + 1;
        while (q < n && d[q] != '"') {
            if (d[q] == '\\' && q + 1 < n) q += 2;
            else q++;
        }
        if (q < n) {
            isize sp = q + 1;
            Str code = log_csv_next_tok(d, n, &sp);
            i64 status = 0;
            if (str_parse_i64(code, &status)) {
                if (status >= LOG_CSV_HTTP_ERR && status <= LOG_CSV_HTTP_MAX) lv = STR("ERROR");
                else if (status >= LOG_CSV_HTTP_WARN && status < LOG_CSV_HTTP_ERR) lv = STR("WARN");
            }
        }
    }
    out->ts = str_slice(line, lb + 1, rb);
    out->level = lv;
    out->source = host;
    out->msg = msg;
    out->msg_unesc = 0;
    return 1;
}

static b32 log_csv_try_structured(Str line, LogCsvRow *out) {
    const u8 *d = line.data;
    isize n = line.len;
    isize p = log_csv_skip_ws(d, n, 0);
    LogCsvRow r = {0};

    if (p < n && d[p] == '<') {
        static const char *const kSev[] = {
            "EMERG", "ALERT", "CRIT", "ERROR", "WARN", "NOTICE", "INFO", "DEBUG",
        };
        isize q = p + 1;
        i32 pri = 0;
        while (q < n && ascii_is_digit(d[q]) && q - (p + 1) < LOG_CSV_PRI_MAX_DIG) {
            pri = pri * STR_DEC_BASE + (i32)(d[q] - '0');
            q++;
        }
        if (q > p + 1 && q < n && d[q] == '>') {
            r.level = str_from_cstr(kSev[pri & LOG_CSV_SEV_MASK]);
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
            isize rb = IDX_NONE;
            isize lim = isize_min(n, p + LOG_CSV_SRC_MAX_LEN + 2);
            for (isize q = p + 1; q < lim; ++q) {
                if (d[q] == ']') {
                    rb = q;
                    break;
                }
            }
            if (rb > p + 1) {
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
