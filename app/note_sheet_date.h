#pragma once

/*
 * app/note_sheet_date.h — Google Sheets-Compatible Date Parsing, Validation & Formatting (Pure C11).
 *
 * Included by app/note_table.h. Supports:
 *   - M/D (e.g. 12/31, 1/5 -> infers current local year -> 12/31/2026, 1/5/2026)
 *   - M/D/YY & M/D/YYYY (2-digit years 00..69 -> 2000..2069, 70..99 -> 1970..1999)
 *   - YYYY-MM-DD & YYYY/MM/DD (ISO-8601)
 *   - Named months ("Dec 31", "Dec 31, 2026", "31 Dec 2026", "December 31, 2026")
 *   - Exact leap-year days-in-month validation and Howard Hinnant civil day math.
 * Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe.
 */

typedef u8 NoteDateStyle;
enum {
    NDATE_STYLE_MDY = 0, /* M/D/YYYY (Google Sheets en-US default) */
    NDATE_STYLE_ISO = 1, /* YYYY-MM-DD (ISO-8601) */
};

enum {
    NSD_YEAR_MIN       = 1000,
    NSD_YEAR_MAX       = 9999,
    NSD_YEAR_FALLBACK  = 2026,
    NSD_TWO_DIG_PIVOT  = 70,
    NSD_TWO_DIG_MAX    = 99,
    NSD_CENTURY_1900   = 1900,
    NSD_CENTURY_2000   = 2000,
    NSD_MON_MIN        = 1,
    NSD_MON_MAX        = 12,
    NSD_FEB            = 2,
    NSD_APR            = 4,
    NSD_JUN            = 6,
    NSD_SEP            = 9,
    NSD_NOV            = 11,
    NSD_FEB_DAYS       = 28,
    NSD_FEB_LEAP_DAYS  = 29,
    NSD_SHORT_MON_DAYS = 30,
    NSD_LONG_MON_DAYS  = 31,
    NSD_PARTS_MAX      = 3,
    NSD_MIN_STR_LEN    = 3,
    NSD_YEAR_DIGS_4    = 4,
    NSD_SECS_PER_DAY   = 86400,
    NSD_ERA_YEARS      = 400,
    NSD_DAYS_PER_400Y  = 146097,
    NSD_DAYS_IN_YR     = 365,
    NSD_YEAR_DIV_4     = 4,
    NSD_YEAR_DIV_100   = 100,
    NSD_EPOCH_SHIFT    = 719468,
    NSD_DOY_MUL        = 153,
    NSD_DOY_ADD        = 2,
    NSD_DOY_DIV        = 5,
    NSD_YOE_DAY_MUL    = 5,
    NSD_YOE_DAY_ADD    = 2,
    NSD_YOE_DAY_DIV    = 153,
    NSD_ERA_DAYS_ADJ1  = 1460,
    NSD_ERA_DAYS_ADJ2  = 36524,
    NSD_ERA_DAYS_ADJ3  = 146096,
    NSD_MONTH_SHIFT    = 3,
    NSD_MONTH_MOD      = 12,
    NSD_TOK_MAX        = 4,
};

static inline b32 note_sheet_is_leap_year(i64 y) {
    return ((y % NSD_YEAR_DIV_4 == 0) &&
            (y % NSD_YEAR_DIV_100 != 0 || y % NSD_ERA_YEARS == 0)) ? 1 : 0;
}

static inline i64 note_sheet_days_in_month(i64 y, i64 m) {
    if (m < NSD_MON_MIN || m > NSD_MON_MAX) return 0;
    if (m == NSD_FEB) return note_sheet_is_leap_year(y) ? NSD_FEB_LEAP_DAYS : NSD_FEB_DAYS;
    if (m == NSD_APR || m == NSD_JUN || m == NSD_SEP || m == NSD_NOV) return NSD_SHORT_MON_DAYS;
    return NSD_LONG_MON_DAYS;
}

static inline i64 note_sheet_ymd_to_days(i64 y, i64 m, i64 d) {
    i64 yr = y - ((m <= NSD_FEB) ? 1 : 0);
    i64 era = (yr >= 0 ? yr : yr - (NSD_ERA_YEARS - 1)) / NSD_ERA_YEARS;
    i64 yoe = yr - era * NSD_ERA_YEARS;
    i64 mp = m + (m > NSD_FEB ? -NSD_MONTH_SHIFT : (NSD_MONTH_MOD - NSD_MONTH_SHIFT));
    i64 doy = (NSD_DOY_MUL * mp + NSD_DOY_ADD) / NSD_DOY_DIV + d - 1;
    i64 doe = yoe * NSD_DAYS_IN_YR + yoe / NSD_YEAR_DIV_4 - yoe / NSD_YEAR_DIV_100 + doy;
    return era * NSD_DAYS_PER_400Y + doe - NSD_EPOCH_SHIFT;
}

static inline void note_sheet_days_to_ymd(i64 days, i64 *out_y, i64 *out_m, i64 *out_d) {
    i64 z = days + NSD_EPOCH_SHIFT;
    i64 era = (z >= 0 ? z : z - (NSD_DAYS_PER_400Y - 1)) / NSD_DAYS_PER_400Y;
    i64 doe = z - era * NSD_DAYS_PER_400Y;
    i64 yoe = (doe - doe / NSD_ERA_DAYS_ADJ1 + doe / NSD_ERA_DAYS_ADJ2 - doe / NSD_ERA_DAYS_ADJ3) / NSD_DAYS_IN_YR;
    i64 y = yoe + era * NSD_ERA_YEARS;
    i64 doy = doe - (NSD_DAYS_IN_YR * yoe + yoe / NSD_YEAR_DIV_4 - yoe / NSD_YEAR_DIV_100);
    i64 mp = (NSD_YOE_DAY_MUL * doy + NSD_YOE_DAY_ADD) / NSD_YOE_DAY_DIV;
    i64 d = doy - (NSD_DOY_MUL * mp + NSD_DOY_ADD) / NSD_DOY_DIV + 1;
    i64 m = mp + (mp < (NSD_MONTH_MOD - NSD_FEB) ? NSD_MONTH_SHIFT : -(NSD_MONTH_MOD - NSD_MONTH_SHIFT));
    if (m <= NSD_FEB) y++;
    if (out_y) *out_y = y;
    if (out_m) *out_m = m;
    if (out_d) *out_d = d;
}

static inline i64 note_sheet_local_year(void) {
    static const f64 NSD_YEAR_CACHE_TTL = 60.0;
    static f64 s_checked_sec = -1.0;
    static i64 s_cached_year = NSD_YEAR_FALLBACK;
    f64 now = os_now_sec();
    if (s_checked_sec >= 0.0 && now >= s_checked_sec && (now - s_checked_sec) < NSD_YEAR_CACHE_TTL) {
        return s_cached_year;
    }
    s_checked_sec = now;
    i64 sec = os_unix_time_sec();
    if (sec <= 0) return NSD_YEAR_FALLBACK;
    i64 loc = sec + (i64)os_utc_offset_sec();
    i64 days = (loc >= 0) ? (loc / NSD_SECS_PER_DAY) : ((loc - (NSD_SECS_PER_DAY - 1)) / NSD_SECS_PER_DAY);
    i64 y = NSD_YEAR_FALLBACK;
    note_sheet_days_to_ymd(days, &y, 0, 0);
    s_cached_year = (y >= NSD_YEAR_MIN && y <= NSD_YEAR_MAX) ? y : NSD_YEAR_FALLBACK;
    return s_cached_year;
}

static inline b32 note_sheet_expand_year(i64 raw_y, i32 digs, i64 *out_y) {
    if (digs == 2 && raw_y >= 0 && raw_y <= NSD_TWO_DIG_MAX) {
        *out_y = (raw_y < NSD_TWO_DIG_PIVOT) ? (NSD_CENTURY_2000 + raw_y) : (NSD_CENTURY_1900 + raw_y);
        return 1;
    }
    if (digs == NSD_YEAR_DIGS_4 && raw_y >= NSD_YEAR_MIN && raw_y <= NSD_YEAR_MAX) {
        *out_y = raw_y;
        return 1;
    }
    return 0;
}

static inline i32 note_sheet_month_from_name(Str tok) {
    static const char *const kShort[NSD_MON_MAX] = {
        "jan", "feb", "mar", "apr", "may", "jun", "jul", "aug", "sep", "oct", "nov", "dec",
    };
    static const char *const kFull[NSD_MON_MAX] = {
        "january", "february", "march", "april", "may", "june",
        "july", "august", "september", "october", "november", "december",
    };
    if (tok.len < NSD_MIN_STR_LEN) return 0;
    if (tok.data[tok.len - 1] == '.') tok.len--;
    if (str_eq_nocase(tok, STR("sept"))) return NSD_SEP;
    for (i32 i = 0; i < NSD_MON_MAX; ++i) {
        if (str_eq_nocase(tok, str_from_cstr(kShort[i])) ||
            str_eq_nocase(tok, str_from_cstr(kFull[i]))) {
            return i + 1;
        }
    }
    return 0;
}

static inline b32 note_sheet_parse_named_date(Str s, i64 *out_y, i64 *out_m, i64 *out_d) {
    Str toks[NSD_TOK_MAX];
    i32 nt = 0;
    isize i = 0;
    while (i < s.len) {
        while (i < s.len && (s.data[i] == ' ' || s.data[i] == '\t' || s.data[i] == ',' ||
                             s.data[i] == '-' || s.data[i] == '/')) i++;
        if (i >= s.len) break;
        if (nt >= NSD_TOK_MAX) return 0;
        isize st = i;
        while (i < s.len && s.data[i] != ' ' && s.data[i] != '\t' && s.data[i] != ',' &&
               s.data[i] != '-' && s.data[i] != '/') i++;
        toks[nt++] = str_slice(s, st, i);
    }
    if (nt != 2 && nt != NSD_PARTS_MAX) return 0;
    i32 m0 = note_sheet_month_from_name(toks[0]);
    i32 m1 = (m0 == 0) ? note_sheet_month_from_name(toks[1]) : 0;
    if (m0 == 0 && m1 == 0) return 0;

    i64 mm = (m0 > 0) ? (i64)m0 : (i64)m1;
    Str dtok = (m0 > 0) ? toks[1] : toks[0];
    i64 dd = 0;
    if (!str_parse_i64(dtok, &dd) || dd < 1 || dd > NSD_LONG_MON_DAYS) return 0;

    i64 yy = note_sheet_local_year();
    if (nt == NSD_PARTS_MAX) {
        i64 raw_y = 0;
        if (!str_parse_i64(toks[2], &raw_y) || !note_sheet_expand_year(raw_y, (i32)toks[2].len, &yy)) return 0;
    }
    if (dd > note_sheet_days_in_month(yy, mm)) return 0;
    *out_y = yy;
    *out_m = mm;
    *out_d = dd;
    return 1;
}

static inline b32 note_sheet_parse_date(Str raw, i64 *out_y, i64 *out_m, i64 *out_d,
                                        NoteDateStyle *out_style) {
    Str s = str_trim(raw);
    if (!s.data || s.len < NSD_MIN_STR_LEN) return 0;
    if (s.data[0] == '=' || s.data[0] == '\'') return 0;

    i64 parts[NSD_PARTS_MAX] = { 0, 0, 0 };
    i32 digs[NSD_PARTS_MAX] = { 0, 0, 0 };
    u8 sep = 0;
    i32 pi = 0;
    isize i = 0;
    b32 numeric_ok = 1;
    while (i < s.len && pi < NSD_PARTS_MAX) {
        isize start = i;
        while (i < s.len && ascii_is_digit(s.data[i])) i++;
        if (i == start || !str_parse_i64(str_slice(s, start, i), &parts[pi])) {
            numeric_ok = 0;
            break;
        }
        digs[pi] = (i32)(i - start);
        pi++;
        if (i < s.len) {
            u8 ch = s.data[i];
            if ((ch != '/' && ch != '-') || (sep != 0 && ch != sep) || pi >= NSD_PARTS_MAX) {
                numeric_ok = 0;
                break;
            }
            sep = ch;
            i++;
            if (i >= s.len) {
                numeric_ok = 0;
                break;
            }
        }
    }

    if (numeric_ok && i == s.len && sep != 0) {
        i64 yy = 0, mm = 0, dd = 0;
        NoteDateStyle st = NDATE_STYLE_MDY;
        if (pi == 2) {
            /* 2-part M/D or M-D (e.g. "12/31", "1/5") -> infer current local year like Google Sheets */
            if (digs[0] > 2 || digs[1] > 2) return 0;
            yy = note_sheet_local_year();
            mm = parts[0];
            dd = parts[1];
            st = NDATE_STYLE_MDY;
        } else if (pi == NSD_PARTS_MAX) {
            if (digs[0] == NSD_YEAR_DIGS_4 && parts[0] >= NSD_YEAR_MIN && parts[0] <= NSD_YEAR_MAX) {
                yy = parts[0];
                mm = parts[1];
                dd = parts[2];
                st = (sep == '-') ? NDATE_STYLE_ISO : NDATE_STYLE_MDY;
            } else if (note_sheet_expand_year(parts[2], digs[2], &yy)) {
                if (parts[0] >= NSD_MON_MIN && parts[0] <= NSD_MON_MAX) {
                    mm = parts[0];
                    dd = parts[1];
                } else if (parts[1] >= NSD_MON_MIN && parts[1] <= NSD_MON_MAX) {
                    dd = parts[0];
                    mm = parts[1];
                } else {
                    return 0;
                }
                st = NDATE_STYLE_MDY;
            } else {
                return 0;
            }
        } else {
            return 0;
        }
        if (mm < NSD_MON_MIN || mm > NSD_MON_MAX || dd < 1 || dd > note_sheet_days_in_month(yy, mm)) return 0;
        if (out_y) *out_y = yy;
        if (out_m) *out_m = mm;
        if (out_d) *out_d = dd;
        if (out_style) *out_style = st;
        return 1;
    }

    i64 yy = 0, mm = 0, dd = 0;
    if (note_sheet_parse_named_date(s, &yy, &mm, &dd)) {
        if (out_y) *out_y = yy;
        if (out_m) *out_m = mm;
        if (out_d) *out_d = dd;
        if (out_style) *out_style = NDATE_STYLE_MDY;
        return 1;
    }
    return 0;
}

static inline b32 note_sheet_parse_date_days(Str raw, i64 *out_days, NoteDateStyle *out_style) {
    i64 y = 0, m = 0, d = 0;
    if (!note_sheet_parse_date(raw, &y, &m, &d, out_style)) return 0;
    if (out_days) *out_days = note_sheet_ymd_to_days(y, m, d);
    return 1;
}

static inline b32 note_sheet_is_date(Str raw) {
    return note_sheet_parse_date(raw, 0, 0, 0, 0);
}

static inline Str note_sheet_fmt_date(Arena *a, i64 y, i64 m, i64 d, NoteDateStyle style) {
    if (style == NDATE_STYLE_ISO) return str_fmt(a, "%04lld-%02lld-%02lld", y, m, d);
    return str_fmt(a, "%lld/%lld/%04lld", m, d, y);
}

static inline Str note_sheet_fmt_days(Arena *a, i64 days, NoteDateStyle style) {
    i64 y = 0, m = 0, d = 0;
    note_sheet_days_to_ymd(days, &y, &m, &d);
    return note_sheet_fmt_date(a, y, m, d, style);
}

static inline b32 note_tbl_paste_should_split(const u8 *data, i64 len, u8 delim,
                                              b32 has_tab, b32 has_comma, i64 paste_rows) {
    if (has_tab) return 1;
    if (delim != (u8)',' || !has_comma) return 0;
    b32 in_q = 0, saw_quoted_sep = 0;
    i64 row_commas = 0, first_commas = -1, non_empty_rows = 0;
    b32 consistent = 1;
    for (i64 i = 0; i <= len; ++i) {
        u8 ch = (i < len) ? data[i] : (u8)'\n';
        if (ch == '"') {
            if (in_q && i + 1 < len && data[i + 1] == '"') {
                i++;
            } else {
                in_q = !in_q;
                if (!in_q && i + 1 < len && data[i + 1] == ',') saw_quoted_sep = 1;
            }
            continue;
        }
        if (!in_q && ch == ',') {
            row_commas++;
            if (i > 0 && data[i - 1] == '"') saw_quoted_sep = 1;
            continue;
        }
        if (!in_q && (ch == '\n' || ch == '\r')) {
            if (ch == '\r' && i + 1 < len && data[i + 1] == '\n') i++;
            if (row_commas > 0 || non_empty_rows > 0) {
                if (first_commas < 0) first_commas = row_commas;
                else if (row_commas != first_commas) consistent = 0;
                non_empty_rows++;
            }
            row_commas = 0;
        }
    }
    if (saw_quoted_sep) return 1;
    if (paste_rows > 1 && first_commas > 0 && consistent) return 1;
    return 0;
}
