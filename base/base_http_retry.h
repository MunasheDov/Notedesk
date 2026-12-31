#pragma once

#include "base/base_os.h"

enum { OS_HTTP_RETRY_MAX = 2147483647 };

static inline i32 os_http_retry_decimal(const u8 *p, isize len) {
    i32 n = 0;
    for (isize i = 0; i < len; ++i) {
        if (!ascii_is_digit(p[i])) return -1;
        i32 digit = p[i] - '0';
        if (n > (OS_HTTP_RETRY_MAX - digit) / STR_DEC_BASE) return -1;
        n = n * STR_DEC_BASE + digit;
    }
    return n;
}

static inline i32 os_http_retry_seconds_at(Str value, i64 unix_sec) {
    value = str_trim(value);
    if (value.len <= 0) return 0;
    const u8 *p = value.data;
    if (ascii_is_digit(p[0])) {
        i32 delay = os_http_retry_decimal(p, value.len);
        return delay < 0 ? 0 : delay;
    }

    /* IMF-fixdate: Sun, 06 Nov 1994 08:49:37 GMT */
    enum {
        DAY = 5, MONTH = 8, YEAR = 12, HOUR = 17, MINUTE = 20, SECOND = 23, DATE_LEN = 29,
        NAME_LEN = 3, YEAR_LEN = 4, LEAP_INTERVAL = 4,
        MONTH_COUNT = 12, WEEK_DAYS = 7, YEAR_DAYS = 365, CENTURY = 100, CYCLE = 400,
        EPOCH_DAYS = 719162, DAY_HOURS = 24, MINUTE_SEC = 60, HOUR_SEC = 3600, DAY_SEC = 86400,
    };
    static const char months[] = "JanFebMarAprMayJunJulAugSepOctNovDec";
    static const char weekdays[] = "MonTueWedThuFriSatSun";
    static const i32 lengths[] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    if (value.len != DATE_LEN || !mem_eq(p + NAME_LEN, ", ", 2) || p[MONTH - 1] != ' ' ||
        p[YEAR - 1] != ' ' || p[HOUR - 1] != ' ' || p[MINUTE - 1] != ':' ||
        p[SECOND - 1] != ':' || !str_ends_with(value, STR(" GMT"))) return 0;

    i32 day = os_http_retry_decimal(p + DAY, 2);
    i32 year = os_http_retry_decimal(p + YEAR, YEAR_LEN);
    i32 hour = os_http_retry_decimal(p + HOUR, 2);
    i32 minute = os_http_retry_decimal(p + MINUTE, 2);
    i32 second = os_http_retry_decimal(p + SECOND, 2);
    if (day < 1 || year < 1 || hour < 0 || hour >= DAY_HOURS || minute < 0 ||
        minute >= MINUTE_SEC || second < 0 || second >= MINUTE_SEC) return 0;

    b32 leap = year % LEAP_INTERVAL == 0 && (year % CENTURY != 0 || year % CYCLE == 0);
    i32 month = 0;
    while (month < MONTH_COUNT && !mem_eq(p + MONTH, months + month * NAME_LEN, NAME_LEN)) month++;
    if (month == MONTH_COUNT || day > lengths[month] + (month == 1 && leap)) return 0;

    /* Count from Monday, 01 Jan 0001, then shift to the Unix epoch. */
    i32 y = year - 1;
    i32 days = y * YEAR_DAYS + y / LEAP_INTERVAL - y / CENTURY + y / CYCLE + day - 1;
    for (i32 i = 0; i < month; ++i) days += lengths[i];
    if (month > 1 && leap) days++;
    if (!mem_eq(p, weekdays + (days % WEEK_DAYS) * NAME_LEN, NAME_LEN)) return 0;

    i64 target = (i64)(days - EPOCH_DAYS) * DAY_SEC + hour * HOUR_SEC + minute * MINUTE_SEC + second;
    if (unix_sec >= target || unix_sec < target - OS_HTTP_RETRY_MAX) return 0;
    return (i32)(target - unix_sec);
}

static inline i32 os_http_retry_seconds(Str value) {
    return os_http_retry_seconds_at(value, os_unix_time_sec());
}

static inline i32 os_http_parse_retry_after_err(const char *err) {
    if (!err || !err[0]) return 0;
    Str s = str_from_cstr(err);
    Str key = STR("retry-after=");
    isize pos = str_find(s, key);
    if (pos < 0) return 0;
    return os_http_retry_seconds_at(str_slice(s, pos + key.len, s.len), 0);
}
