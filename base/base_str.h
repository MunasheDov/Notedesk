#pragma once

/*
 * Unified Freestanding C11 String, Parsing & Formatting Library (Zero Libc).
 * Built directly on base/base.h: ASCII helpers, C-string helpers, counted Str + Cut,
 * numeric parsers, and StrBuf / printf-compatible formatting (sb_fmt, cstr_fmt, str_fmt).
 */

#include "base.h"

/* ---- ASCII Helpers ---- */

enum {
    ASCII_CASE_DELTA     = 32,
    STR_DEC_BASE         = 10,
    STR_HEX_BASE         = 16,
    STR_FLOAT_EXP_MAX    = 308,
    STR_DIGITS_BUF_CAP   = 32,
    STR_DIGITS_MAX_LEN   = 31,
    STR_FLOAT_BUF_CAP    = 64,
    STR_FMT_PREC_G       = 4,
    STR_FMT_PREC_F       = 6,
    STR_FMT_PREC_MAX     = 9,
    STR_FMT_WIDTH_MAX    = 1024,
    STR_URL_MAX_LEN      = 2048,
    STR_HTTP_SCHEME_LEN  = 7,
    STR_HTTPS_SCHEME_LEN = 8,
    STR_BOARD_CODE_MAX   = 14,
};

enum {
    STR_LENMOD_INT  = 0,
    STR_LENMOD_LONG = 1,
    STR_LENMOD_LL   = 2,
    STR_LENMOD_SIZE = 3,
};

static const f64 STR_DEC_BASE_F64 = 10.0;
static const f64 STR_DEC_TENTH    = 0.1;
static const f64 STR_FMT_INF_MAX  = 1e15;

static inline u8 ascii_lower(u8 c) {
    return (c >= 'A' && c <= 'Z') ? (u8)(c + ASCII_CASE_DELTA) : c;
}

static inline u8 ascii_upper(u8 c) {
    return (c >= 'a' && c <= 'z') ? (u8)(c - ASCII_CASE_DELTA) : c;
}

static inline b32 ascii_is_space(u8 c) {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v';
}

static inline b32 ascii_is_digit(u8 c) {
    return c >= '0' && c <= '9';
}

static inline b32 ascii_is_alpha(u8 c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

static inline b32 ascii_is_alnum(u8 c) {
    return ascii_is_alpha(c) || ascii_is_digit(c);
}

static inline b32 ascii_is_xdigit(u8 c) {
    return ascii_is_digit(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}

/* ---- C-String Helpers ---- */

static inline isize cstr_len(const char *s) {
    if (!s) return 0;
    const char *p = s;
    while (*p) ++p;
    return (isize)(p - s);
}

static inline b32 cstr_eq(const char *a, const char *b) {
    if (!a || !b) return a == b;
    while (*a && *a == *b) {
        ++a;
        ++b;
    }
    return *a == *b;
}

static inline i32 cstr_cmp(const char *a, const char *b) {
    if (!a) a = "";
    if (!b) b = "";
    while (*a && *a == *b) {
        ++a;
        ++b;
    }
    return (i32)(u8)*a - (i32)(u8)*b;
}

static inline i32 cstr_ncmp(const char *a, const char *b, isize n) {
    if (!a) a = "";
    if (!b) b = "";
    for (isize i = 0; i < n; ++i) {
        if (a[i] != b[i] || !a[i]) return (i32)(u8)a[i] - (i32)(u8)b[i];
    }
    return 0;
}

static inline b32 cstr_starts_with(const char *s, const char *prefix) {
    if (!s || !prefix) return 0;
    while (*prefix) {
        if (*s != *prefix) return 0;
        ++s;
        ++prefix;
    }
    return 1;
}

static inline const char *cstr_find_char(const char *s, char ch) {
    if (!s) return 0;
    for (const char *p = s; *p; ++p) {
        if (*p == ch) return p;
    }
    return ch == 0 ? s + cstr_len(s) : 0;
}

static inline const char *cstr_find_last_char(const char *s, char ch) {
    if (!s) return 0;
    const char *found = 0;
    for (const char *p = s; *p; ++p) {
        if (*p == ch) found = p;
    }
    return found;
}

/* ---- Counted String (Str) + Zero-Alloc Cut Parsing ---- */

typedef struct {
    union {
        u8         *data;
        const char *cdata;
    };
    isize len;
} Str;

typedef struct {
    Str head;
    Str tail;
    b32 ok;
} Cut;

#define STR(lit)      ((Str){ .cdata = (lit), .len = (isize)(sizeof(lit) - 1) })
#define STR_EMPTY     ((Str){ .data = 0, .len = 0 })

static inline Str str_make(const void *p, isize n) {
    Str s = { .data = (u8 *)p, .len = n };
    return s;
}

static inline Str str_from_cstr(const char *s) {
    if (!s) return STR_EMPTY;
    return str_make(s, cstr_len(s));
}

static inline Str str_slice(Str s, isize start, isize end) {
    start = isize_clamp(0, start, s.len);
    end   = isize_clamp(start, end, s.len);
    return str_make(s.data + start, end - start);
}

static inline b32 str_eq(Str a, Str b) {
    if (a.len != b.len) return 0;
    if (a.len == 0) return 1;
    return mem_eq(a.data, b.data, (usize)a.len);
}

static inline b32 str_eq_cstr(Str a, const char *b) {
    return str_eq(a, str_from_cstr(b));
}

static inline b32 str_eq_nocase(Str a, Str b) {
    if (a.len != b.len) return 0;
    for (isize i = 0; i < a.len; ++i) {
        if (ascii_lower(a.data[i]) != ascii_lower(b.data[i])) return 0;
    }
    return 1;
}

static inline b32 str_starts_with(Str s, Str prefix) {
    if (prefix.len > s.len) return 0;
    if (prefix.len == 0) return 1;
    return mem_eq(s.data, prefix.data, (usize)prefix.len);
}

static inline b32 str_starts_with_nocase(Str s, Str prefix) {
    if (prefix.len > s.len) return 0;
    for (isize i = 0; i < prefix.len; ++i) {
        if (ascii_lower(s.data[i]) != ascii_lower(prefix.data[i])) return 0;
    }
    return 1;
}

static inline b32 str_ends_with(Str s, Str suffix) {
    if (suffix.len > s.len) return 0;
    if (suffix.len == 0) return 1;
    return mem_eq(s.data + (s.len - suffix.len), suffix.data, (usize)suffix.len);
}

static inline b32 str_ends_with_nocase(Str s, Str suffix) {
    if (suffix.len > s.len) return 0;
    isize off = s.len - suffix.len;
    for (isize i = 0; i < suffix.len; ++i) {
        if (ascii_lower(s.data[off + i]) != ascii_lower(suffix.data[i])) return 0;
    }
    return 1;
}

static inline isize str_find(Str hay, Str needle) {
    if (needle.len <= 0) return 0;
    if (needle.len > hay.len) return -1;
    u8 first = needle.data[0];
    isize last = hay.len - needle.len;
    for (isize i = 0; i <= last; ++i) {
        if (hay.data[i] != first) continue;
        isize j = 1;
        while (j < needle.len && hay.data[i + j] == needle.data[j]) ++j;
        if (j == needle.len) return i;
    }
    return -1;
}

static inline isize str_find_nocase_from(Str hay, Str needle, isize start) {
    if (needle.len <= 0) return (start >= 0 && start <= hay.len) ? start : -1;
    if (start < 0) start = 0;
    if (start > hay.len || needle.len > hay.len - start) return -1;
    isize last = hay.len - needle.len;
    u8 first = ascii_lower(needle.data[0]);
    for (isize i = start; i <= last; ++i) {
        if (ascii_lower(hay.data[i]) == first) {
            isize j = 1;
            while (j < needle.len && ascii_lower(hay.data[i + j]) == ascii_lower(needle.data[j])) ++j;
            if (j == needle.len) return i;
        }
    }
    return -1;
}

static inline b32 str_contains_nocase(Str hay, Str needle) {
    if (needle.len == 0) return 1;
    return str_find_nocase_from(hay, needle, 0) >= 0;
}

static inline i32 str_count_nocase(Str hay, Str needle) {
    if (needle.len <= 0 || needle.len > hay.len) return 0;
    i32 cnt = 0;
    isize pos = 0;
    while (pos <= hay.len - needle.len) {
        isize found = str_find_nocase_from(hay, needle, pos);
        if (found < 0) break;
        cnt++;
        pos = found + needle.len;
    }
    return cnt;
}

static inline Str str_trim(Str s) {
    while (s.len > 0 && ascii_is_space(s.data[0])) {
        s.data++;
        s.len--;
    }
    while (s.len > 0 && ascii_is_space(s.data[s.len - 1])) {
        s.len--;
    }
    return s;
}

static inline Cut str_cut(Str s, u8 sep) {
    for (isize i = 0; i < s.len; ++i) {
        if (s.data[i] == sep) {
            Cut c = { str_make(s.data, i), str_make(s.data + i + 1, s.len - i - 1), 1 };
            return c;
        }
    }
    Cut c = { s, STR_EMPTY, 0 };
    return c;
}

static inline Str str_clone(Arena *a, Str s) {
    if (s.len <= 0) return STR_EMPTY;
    u8 *p = arena_push_raw(a, u8, s.len + 1);
    mem_copy(p, s.data, (usize)s.len);
    p[s.len] = 0;
    return str_make(p, s.len);
}

static inline const char *str_to_cstr(Arena *a, Str s) {
    u8 *p = arena_push_raw(a, u8, s.len + 1);
    if (s.len > 0) mem_copy(p, s.data, (usize)s.len);
    p[s.len] = 0;
    return (const char *)p;
}

static inline isize cstr_copy(char *dst, isize dst_cap, Str s) {
    if (!dst || dst_cap <= 0) return 0;
    isize n = isize_min(s.len, dst_cap - 1);
    if (n > 0) {
        mem_copy(dst, s.data, (usize)n);
        if (n < s.len && ((u8)dst[n - 1] & UTF8_ASCII_LIMIT)) {
            isize lead = n - 1;
            while (lead > 0 && ((u8)dst[lead] & UTF8_CONT_MASK) == UTF8_CONT_TAG) lead--;
            u8 b0 = (u8)dst[lead];
            isize expected = 1;
            if ((b0 & UTF8_LEAD2_MASK) == UTF8_LEAD2_TAG) expected = UTF8_LEN_2;
            else if ((b0 & UTF8_LEAD3_MASK) == UTF8_LEAD3_TAG) expected = UTF8_LEN_3;
            else if ((b0 & UTF8_LEAD4_MASK) == UTF8_LEAD4_TAG) expected = UTF8_LEN_4;
            if (lead + expected > n) n = lead;
        }
    }
    dst[n] = 0;
    return n;
}

static inline isize cstr_copy_cstr(char *dst, isize dst_cap, const char *s) {
    return cstr_copy(dst, dst_cap, str_from_cstr(s));
}

static inline u64 hash64_str(Str s) {
    return hash64_bytes(s.data, s.len);
}

/* ---- Numeric Parsing ---- */

static inline b32 str_parse_i64(Str s, i64 *out) {
    s = str_trim(s);
    if (s.len == 0) return 0;
    isize i = 0;
    b32 neg = 0;
    if (s.data[i] == '-') {
        neg = 1;
        i++;
    } else if (s.data[i] == '+') {
        i++;
    }
    if (i >= s.len || !ascii_is_digit(s.data[i])) return 0;
    u64 limit = neg ? ((u64)I64_MAX + 1ULL) : (u64)I64_MAX;
    u64 acc = 0;
    for (; i < s.len; ++i) {
        if (!ascii_is_digit(s.data[i])) return 0;
        u64 dig = (u64)(s.data[i] - '0');
        if (acc > (limit - dig) / (u64)STR_DEC_BASE) return 0;
        acc = acc * (u64)STR_DEC_BASE + dig;
    }
    if (out) {
        if (neg) *out = (acc == (u64)I64_MAX + 1ULL) ? I64_MIN : -(i64)acc;
        else *out = (i64)acc;
    }
    return 1;
}

static inline b32 str_parse_f64(Str s, f64 *out) {
    s = str_trim(s);
    if (s.len == 0) return 0;
    isize i = 0;
    b32 neg = 0;
    if (s.data[i] == '-') {
        neg = 1;
        i++;
    } else if (s.data[i] == '+') {
        i++;
    }
    b32 any = 0;
    f64 val = 0.0;
    while (i < s.len && ascii_is_digit(s.data[i])) {
        val = val * STR_DEC_BASE_F64 + (f64)(s.data[i] - '0');
        any = 1;
        i++;
    }
    if (i < s.len && s.data[i] == '.') {
        i++;
        f64 frac = STR_DEC_TENTH;
        while (i < s.len && ascii_is_digit(s.data[i])) {
            val += (f64)(s.data[i] - '0') * frac;
            frac *= STR_DEC_TENTH;
            any = 1;
            i++;
        }
    }
    if (any && i < s.len && (s.data[i] == 'e' || s.data[i] == 'E')) {
        isize ep = i + 1;
        b32 eneg = 0;
        if (ep < s.len && s.data[ep] == '-') {
            eneg = 1;
            ep++;
        } else if (ep < s.len && s.data[ep] == '+') {
            ep++;
        }
        if (ep < s.len && ascii_is_digit(s.data[ep])) {
            i32 ev = 0;
            while (ep < s.len && ascii_is_digit(s.data[ep])) {
                if (ev < STR_FLOAT_EXP_MAX) ev = ev * STR_DEC_BASE + (s.data[ep] - '0');
                ep++;
            }
            f64 p10 = 1.0;
            f64 b10 = STR_DEC_BASE_F64;
            while (ev > 0) {
                if (ev & 1) p10 *= b10;
                b10 *= b10;
                ev >>= 1;
            }
            val = eneg ? (val / p10) : (val * p10);
            i = ep;
        }
    }
    if (!any) return 0;
    if (out) *out = neg ? -val : val;
    return 1;
}

static inline b32 str_parse_f32(Str s, f32 *out) {
    f64 v = 0.0;
    if (!str_parse_f64(s, &v)) return 0;
    if (out) *out = (f32)v;
    return 1;
}

/* ---- StrBuf & printf-Compatible Formatter ---- */

typedef struct {
    u8   *buf;
    isize cap;
    isize len;
} StrBuf;

static inline StrBuf sb_from_buf(char *buf, isize cap) {
    StrBuf sb = { (u8 *)buf, cap, 0 };
    if (buf && cap > 0) buf[0] = 0;
    return sb;
}

static inline void sb_char(StrBuf *sb, char c) {
    if (sb && sb->buf && sb->len + 1 < sb->cap) {
        sb->buf[sb->len++] = (u8)c;
        sb->buf[sb->len]   = 0;
    }
}

static inline void sb_str(StrBuf *sb, Str s) {
    if (!sb || !sb->buf || !s.data || s.len <= 0 || sb->cap <= 0) return;
    isize avail = (sb->len + 1 < sb->cap) ? (sb->cap - 1 - sb->len) : 0;
    isize n = isize_min(s.len, avail);
    if (n > 0) mem_copy(sb->buf + sb->len, s.data, (usize)n);
    sb->len += n;
    sb->buf[sb->len] = 0;
}

static inline void sb_cstr(StrBuf *sb, const char *c) {
    sb_str(sb, str_from_cstr(c));
}

static inline void sb_u64_pad(StrBuf *sb, u64 v, i32 min_digits, char pad_char) {
    char tmp[STR_DIGITS_BUF_CAP];
    i32 n = 0;
    if (v == 0) {
        tmp[n++] = '0';
    } else {
        while (v > 0 && n < STR_DIGITS_MAX_LEN) {
            tmp[n++] = (char)('0' + (v % (u64)STR_DEC_BASE));
            v /= (u64)STR_DEC_BASE;
        }
    }
    while (n < min_digits && n < STR_DIGITS_MAX_LEN) tmp[n++] = pad_char;
    while (n > 0) sb_char(sb, tmp[--n]);
}

static inline isize sb_fmt_emit_digits(StrBuf *sb, const char *digits, i32 nd,
                                       i32 pad, b32 flag_left, b32 flag_zero) {
    isize n = 0;
    if (!flag_left && flag_zero) {
        for (i32 i = 0; i < pad; ++i) {
            if (sb) sb_char(sb, '0');
            n++;
        }
    }
    for (i32 i = nd - 1; i >= 0; --i) {
        if (sb) sb_char(sb, digits[i]);
        n++;
    }
    if (flag_left) {
        for (i32 i = 0; i < pad; ++i) {
            if (sb) sb_char(sb, ' ');
            n++;
        }
    }
    return n;
}

static inline isize sb_vfmt(StrBuf *sb, const char *fmt, va_list ap) BASE_PRINTF(2, 0);
static inline isize sb_vfmt(StrBuf *sb, const char *fmt, va_list ap) {
    isize total = 0;
    if (!fmt) return 0;
    const char *p = fmt;
    while (*p) {
        if (*p != '%') {
            if (sb) sb_char(sb, *p);
            total++;
            p++;
            continue;
        }
        p++;
        if (*p == '%') {
            if (sb) sb_char(sb, '%');
            total++;
            p++;
            continue;
        }
        b32 flag_left = 0;
        b32 flag_zero = 0;
        b32 flag_plus = 0;
        for (;;) {
            if (*p == '-') {
                flag_left = 1;
                p++;
            } else if (*p == '0') {
                flag_zero = 1;
                p++;
            } else if (*p == '+') {
                flag_plus = 1;
                p++;
            } else {
                break;
            }
        }
        i32 width = 0;
        if (*p == '*') {
            width = va_arg(ap, i32);
            if (width < 0) {
                flag_left = 1;
                width = (width == I32_MIN) ? STR_FMT_WIDTH_MAX : -width;
            }
            if (width > STR_FMT_WIDTH_MAX) width = STR_FMT_WIDTH_MAX;
            p++;
        } else {
            while (*p >= '0' && *p <= '9') {
                if (width < STR_FMT_WIDTH_MAX) {
                    width = width * STR_DEC_BASE + (*p - '0');
                    if (width > STR_FMT_WIDTH_MAX) width = STR_FMT_WIDTH_MAX;
                }
                p++;
            }
        }
        i32 prec = IDX_NONE;
        if (*p == '.') {
            p++;
            if (*p == '*') {
                prec = va_arg(ap, i32);
                if (prec < 0) prec = IDX_NONE;
                else if (prec > STR_FMT_WIDTH_MAX) prec = STR_FMT_WIDTH_MAX;
                p++;
            } else {
                prec = 0;
                while (*p >= '0' && *p <= '9') {
                    if (prec < STR_FMT_WIDTH_MAX) {
                        prec = prec * STR_DEC_BASE + (*p - '0');
                        if (prec > STR_FMT_WIDTH_MAX) prec = STR_FMT_WIDTH_MAX;
                    }
                    p++;
                }
            }
        }
        i32 len_mod = STR_LENMOD_INT;
        if (*p == 'l') {
            p++;
            len_mod = STR_LENMOD_LONG;
            if (*p == 'l') {
                p++;
                len_mod = STR_LENMOD_LL;
            }
        } else if (*p == 'z') {
            p++;
            len_mod = STR_LENMOD_SIZE;
        }
        char spec = *p;
        if (!spec) break;
        p++;

        if (spec == 's') {
            const char *s = va_arg(ap, const char *);
            if (!s) s = "(null)";
            isize slen = 0;
            if (prec >= 0) {
                while (slen < prec && s[slen]) slen++;
            } else {
                slen = cstr_len(s);
            }
            i32 pad = ((isize)width > slen) ? (i32)((isize)width - slen) : 0;
            if (!flag_left) {
                for (i32 i = 0; i < pad; ++i) {
                    if (sb) sb_char(sb, ' ');
                    total++;
                }
            }
            if (sb && slen > 0) sb_str(sb, str_make(s, slen));
            total += slen;
            if (flag_left) {
                for (i32 i = 0; i < pad; ++i) {
                    if (sb) sb_char(sb, ' ');
                    total++;
                }
            }
        } else if (spec == 'c') {
            char ch = (char)va_arg(ap, i32);
            i32 pad = width > 1 ? width - 1 : 0;
            if (!flag_left) {
                for (i32 i = 0; i < pad; ++i) {
                    if (sb) sb_char(sb, ' ');
                    total++;
                }
            }
            if (sb) sb_char(sb, ch);
            total++;
            if (flag_left) {
                for (i32 i = 0; i < pad; ++i) {
                    if (sb) sb_char(sb, ' ');
                    total++;
                }
            }
        } else if (spec == 'd' || spec == 'i') {
            i64 val = 0;
            if (len_mod == STR_LENMOD_LL) val = va_arg(ap, i64);
            else if (len_mod == STR_LENMOD_SIZE) val = (i64)va_arg(ap, isize);
            else if (len_mod == STR_LENMOD_LONG) val = (i64)va_arg(ap, long);
            else val = (i64)va_arg(ap, i32);
            char sign = 0;
            u64 mag = 0;
            if (val < 0) {
                sign = '-';
                mag = (u64)(-(val + 1)) + 1ULL;
            } else {
                if (flag_plus) sign = '+';
                mag = (u64)val;
            }
            char digits[STR_DIGITS_BUF_CAP];
            i32 nd = 0;
            if (mag == 0) {
                digits[nd++] = '0';
            } else {
                while (mag > 0 && nd < STR_DIGITS_MAX_LEN) {
                    digits[nd++] = (char)('0' + (mag % (u64)STR_DEC_BASE));
                    mag /= (u64)STR_DEC_BASE;
                }
            }
            i32 pad = width > (nd + (sign ? 1 : 0)) ? width - (nd + (sign ? 1 : 0)) : 0;
            if (!flag_left && !flag_zero) {
                for (i32 i = 0; i < pad; ++i) {
                    if (sb) sb_char(sb, ' ');
                    total++;
                }
            }
            if (sign) {
                if (sb) sb_char(sb, sign);
                total++;
            }
            total += sb_fmt_emit_digits(sb, digits, nd, pad, flag_left, flag_zero);
        } else if (spec == 'u' || spec == 'x' || spec == 'X' || spec == 'p') {
            u64 val = 0;
            b32 is_ptr = (spec == 'p');
            if (is_ptr) val = (u64)(uptr)va_arg(ap, void *);
            else if (len_mod == STR_LENMOD_LL) val = va_arg(ap, u64);
            else if (len_mod == STR_LENMOD_SIZE) val = (u64)va_arg(ap, usize);
            else if (len_mod == STR_LENMOD_LONG) val = (u64)va_arg(ap, unsigned long);
            else val = (u64)va_arg(ap, u32);
            u64 base = (spec == 'u') ? (u64)STR_DEC_BASE : (u64)STR_HEX_BASE;
            const char *alpha = (spec == 'X') ? "0123456789ABCDEF" : "0123456789abcdef";
            char digits[STR_DIGITS_BUF_CAP];
            i32 nd = 0;
            if (val == 0) {
                digits[nd++] = '0';
            } else {
                while (val > 0 && nd < STR_DIGITS_MAX_LEN) {
                    digits[nd++] = alpha[val % base];
                    val /= base;
                }
            }
            i32 prefix_len = is_ptr ? 2 : 0;
            i32 pad = width > (nd + prefix_len) ? width - (nd + prefix_len) : 0;
            if (!flag_left && !flag_zero) {
                for (i32 i = 0; i < pad; ++i) {
                    if (sb) sb_char(sb, ' ');
                    total++;
                }
            }
            if (is_ptr) {
                if (sb) {
                    sb_char(sb, '0');
                    sb_char(sb, 'x');
                }
                total += 2;
            }
            total += sb_fmt_emit_digits(sb, digits, nd, pad, flag_left, flag_zero);
        } else if (spec == 'f' || spec == 'g') {
            f64 val = va_arg(ap, f64);
            i32 dec = prec >= 0 ? prec : (spec == 'g' ? STR_FMT_PREC_G : STR_FMT_PREC_F);
            if (dec > STR_FMT_PREC_MAX) dec = STR_FMT_PREC_MAX;
            char fbuf[STR_FLOAT_BUF_CAP];
            StrBuf fb = sb_from_buf(fbuf, (isize)sizeof(fbuf));
            if (val != val) {
                sb_cstr(&fb, "nan");
            } else {
                b32 neg = val < 0.0;
                if (neg) val = -val;
                if (val > STR_FMT_INF_MAX) {
                    if (neg) sb_char(&fb, '-');
                    sb_cstr(&fb, "inf");
                } else {
                    if (neg) sb_char(&fb, '-');
                    else if (flag_plus) sb_char(&fb, '+');
                    u64 mult = 1;
                    for (i32 i = 0; i < dec; ++i) mult *= (u64)STR_DEC_BASE;
                    u64 whole = (u64)val;
                    f64 frac_f = val - (f64)whole;
                    u64 frac = (u64)(frac_f * (f64)mult + 0.5);
                    if (frac >= mult) {
                        frac -= mult;
                        whole += 1ULL;
                    }
                    sb_u64_pad(&fb, whole, 1, '0');
                    if (dec > 0) {
                        sb_char(&fb, '.');
                        sb_u64_pad(&fb, frac, dec, '0');
                        if (spec == 'g') {
                            while (fb.len > 0 && fb.buf[fb.len - 1] == '0') fb.len--;
                            if (fb.len > 0 && fb.buf[fb.len - 1] == '.') fb.len--;
                            fb.buf[fb.len] = 0;
                        }
                    }
                }
            }
            i32 pad = ((isize)width > fb.len) ? (i32)((isize)width - fb.len) : 0;
            char pchar = (!flag_left && flag_zero) ? '0' : ' ';
            if (!flag_left) {
                for (i32 i = 0; i < pad; ++i) {
                    if (sb) sb_char(sb, pchar);
                    total++;
                }
            }
            if (sb && fb.len > 0) sb_str(sb, str_make(fb.buf, fb.len));
            total += fb.len;
            if (flag_left) {
                for (i32 i = 0; i < pad; ++i) {
                    if (sb) sb_char(sb, ' ');
                    total++;
                }
            }
        } else {
            if (sb) {
                sb_char(sb, '%');
                sb_char(sb, spec);
            }
            total += 2;
        }
    }
    return total;
}

static inline isize sb_fmt(StrBuf *sb, const char *fmt, ...) BASE_PRINTF(2, 3);
static inline isize sb_fmt(StrBuf *sb, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    isize n = sb_vfmt(sb, fmt, ap);
    va_end(ap);
    return n;
}

static inline isize cstr_vfmt(char *dst, isize cap, const char *fmt, va_list ap) BASE_PRINTF(3, 0);
static inline isize cstr_vfmt(char *dst, isize cap, const char *fmt, va_list ap) {
    StrBuf sb = sb_from_buf(dst, cap);
    return sb_vfmt(cap > 0 ? &sb : 0, fmt, ap);
}

static inline isize cstr_fmt(char *dst, isize cap, const char *fmt, ...) BASE_PRINTF(3, 4);
static inline isize cstr_fmt(char *dst, isize cap, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    isize n = cstr_vfmt(dst, cap, fmt, ap);
    va_end(ap);
    return n;
}

static inline Str str_fmt(Arena *a, const char *fmt, ...) BASE_PRINTF(2, 3);
static inline Str str_fmt(Arena *a, const char *fmt, ...) {
    va_list ap1, ap2;
    va_start(ap1, fmt);
    va_copy(ap2, ap1);
    isize n = sb_vfmt(0, fmt, ap1);
    va_end(ap1);
    if (n <= 0) {
        va_end(ap2);
        return STR_EMPTY;
    }
    u8 *p = arena_push_raw(a, u8, n + 1);
    StrBuf sb = sb_from_buf((char *)p, n + 1);
    sb_vfmt(&sb, fmt, ap2);
    va_end(ap2);
    return str_make(p, sb.len);
}

/* ---- Strict Untrusted Network Input Validators ---- */

static inline b32 str_url_is_http(const char *url) {
    if (!url || !url[0]) return 0;
    Str s = str_from_cstr(url);
    if (s.len > STR_URL_MAX_LEN) return 0;
    isize host_off = 0;
    if (str_starts_with_nocase(s, STR("https://"))) host_off = STR_HTTPS_SCHEME_LEN;
    else if (str_starts_with_nocase(s, STR("http://"))) host_off = STR_HTTP_SCHEME_LEN;
    else return 0;
    if (s.len <= host_off) return 0;
    u8 h0 = s.data[host_off];
    if (h0 == '/' || h0 == '?' || h0 == '#' || h0 == '@') return 0;
    for (isize i = 0; i < s.len; ++i) {
        u8 c = s.data[i];
        if (c <= ASCII_SPACE || c == ASCII_DEL) return 0;
    }
    return 1;
}

static inline b32 str_is_board_code(Str s) {
    if (s.len <= 0 || s.len > STR_BOARD_CODE_MAX) return 0;
    for (isize i = 0; i < s.len; ++i) {
        if (!ascii_is_alnum(s.data[i])) return 0;
    }
    return 1;
}

typedef u8 StrCharClass;
enum {
    STR_CHAR_NL    = 0,
    STR_CHAR_SPACE = 1,
    STR_CHAR_WORD  = 2,
    STR_CHAR_PUNCT = 3,
};

static inline StrCharClass str_char_class(u8 c) {
    if (c == '\n' || c == '\r') return STR_CHAR_NL;
    if (c == ' ' || c == '\t') return STR_CHAR_SPACE;
    if (ascii_is_alnum(c) || c == '_' || c >= (u8)ASCII_DEL) return STR_CHAR_WORD;
    return STR_CHAR_PUNCT;
}

static inline void str_expand_word_at(Str s, isize idx, isize *out_lo, isize *out_hi) {
    if (s.len <= 0) {
        if (out_lo) *out_lo = 0;
        if (out_hi) *out_hi = 0;
        return;
    }
    isize p = isize_clamp(0, idx, s.len - 1);
    if (idx > 0 && idx < s.len && str_char_class(s.data[p]) == STR_CHAR_NL &&
        str_char_class(s.data[p - 1]) != STR_CHAR_NL) {
        p--;
    }
    StrCharClass cls = str_char_class(s.data[p]);
    isize lo = p;
    isize hi = p + 1;
    if (cls != STR_CHAR_NL) {
        while (lo > 0 && str_char_class(s.data[lo - 1]) == cls) lo--;
        while (hi < s.len && str_char_class(s.data[hi]) == cls) hi++;
    }
    if (out_lo) *out_lo = lo;
    if (out_hi) *out_hi = hi;
}

static inline void str_expand_line_at(Str s, isize idx, isize *out_lo, isize *out_hi) {
    if (s.len <= 0) {
        if (out_lo) *out_lo = 0;
        if (out_hi) *out_hi = 0;
        return;
    }
    isize p = isize_clamp(0, idx, s.len);
    if (p == s.len && p > 0) p--;
    if (p > 0 && s.data[p] == '\n' && s.data[p - 1] != '\n') p--;
    isize lo = p;
    isize hi = p;
    while (lo > 0 && s.data[lo - 1] != '\n') lo--;
    while (hi < s.len && s.data[hi] != '\n') hi++;
    if (out_lo) *out_lo = lo;
    if (out_hi) *out_hi = hi;
}

enum {
    BASE_URL_EXT_BUF_CAP = 8,
    BASE_URL_EXT_MIN_LEN = 2,
    BASE_URL_EXT_MAX_LEN = 6,
    STR_FILE_SCHEME_LEN  = 7,
    STR_LOCALHOST_LEN    = 9,
    STR_WIN_URI_MIN_LEN  = 4,
    STR_URI_ESC_LEN      = 3,
    STR_HEX_NIBBLE_SHIFT = 4,
};

static inline i32 str_hex_val(u8 c) {
    if (c >= '0' && c <= '9') return (i32)(c - '0');
    if (c >= 'a' && c <= 'f') return (i32)(c - 'a') + STR_DEC_BASE;
    if (c >= 'A' && c <= 'F') return (i32)(c - 'A') + STR_DEC_BASE;
    return IDX_NONE;
}

static inline isize str_uri_decode_file_path(Str uri, char *out, isize cap) {
    if (!out || cap <= 0) return 0;
    out[0] = 0;
    Str s = str_trim(uri);
    if (s.len <= 0) return 0;
    if (str_starts_with_nocase(s, STR("file://"))) {
        s = str_slice(s, STR_FILE_SCHEME_LEN, s.len);
        if (str_starts_with_nocase(s, STR("localhost/"))) {
            s = str_slice(s, STR_LOCALHOST_LEN, s.len);
        }
        if (s.len >= STR_WIN_URI_MIN_LEN && s.data[0] == '/' &&
            ascii_is_alpha(s.data[1]) && s.data[2] == ':' &&
            (s.data[STR_URI_ESC_LEN] == '/' || s.data[STR_URI_ESC_LEN] == '\\')) {
            s = str_slice(s, 1, s.len);
        }
    }
    if (s.len <= 0) return 0;
    StrBuf db = sb_from_buf(out, cap);
    for (isize i = 0; i < s.len; ++i) {
        if (s.data[i] == '%' && i + STR_URI_ESC_LEN <= s.len) {
            i32 hi = str_hex_val(s.data[i + 1]);
            i32 lo = str_hex_val(s.data[i + 2]);
            if (hi >= 0 && lo >= 0) {
                u8 ch = (u8)((hi << STR_HEX_NIBBLE_SHIFT) | lo);
                if (ch != 0) {
                    sb_char(&db, (char)ch);
                    i += 2;
                    continue;
                }
            }
        }
        sb_char(&db, (char)s.data[i]);
    }
    return db.len;
}

static const u64 BASE_URL_CACHE_SEED2 = 0x84222325cbf29ce4ull;

static inline b32 base_url_cache_path(const char *dir, const char *url, char *out, isize cap) {
    if (!out || cap <= 0) return 0;
    out[0] = 0;
    if (!dir || !dir[0] || !url || !url[0]) return 0;
    isize ulen = cstr_len(url);
    u64 h1 = hash64_bytes_seed(url, ulen, FNV1A_64_OFFSET);
    u64 h2 = hash64_bytes_seed(url, ulen, BASE_URL_CACHE_SEED2);

    char ext[BASE_URL_EXT_BUF_CAP] = ".bin";
    const char *q = cstr_find_char(url, '?');
    const char *frag = cstr_find_char(url, '#');
    const char *path_end = url + ulen;
    if (q && q < path_end) path_end = q;
    if (frag && frag < path_end) path_end = frag;

    const char *dot = 0;
    const char *sl = 0;
    for (const char *p = url; p < path_end; ++p) {
        if (*p == '/') sl = p;
        else if (*p == '.') dot = p;
    }
    if (dot && (!sl || dot > sl)) {
        isize elen = (isize)(path_end - dot);
        if (elen >= BASE_URL_EXT_MIN_LEN && elen <= BASE_URL_EXT_MAX_LEN) {
            b32 ok = 1;
            for (isize i = 1; i < elen; ++i) {
                if (!ascii_is_alnum((u8)dot[i])) {
                    ok = 0;
                    break;
                }
            }
            if (ok) {
                mem_copy(ext, dot, (usize)elen);
                ext[elen] = 0;
            }
        }
    }
    cstr_fmt(out, cap, "%s/%016llx%016llx%s", dir, h1, h2, ext);
    return out[0] != 0;
}
