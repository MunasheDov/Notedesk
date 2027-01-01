#pragma once

/*
 * app/note_sheet_math.h — Freestanding f64 Math, Median & Number Formatting
 * for NoteDesk Spreadsheet Formula Engine (Pure C11, Zero libm/libc).
 *
 * Included by app/note_sheet_eval.h. Win64 -Wstack-usage=4096 safe.
 */

enum {
    NSH_EVAL_DEC_SCALE   = 10000,
    NSH_EVAL_DEC_DIGS    = 4,
    NSH_EVAL_DEC_BASE    = 10,
    NSH_EVAL_BUF_CAP     = 64,
    NSH_EVAL_SQRT_ITERS  = 16,
    NSH_EVAL_LN_TERMS    = 14,
    NSH_EVAL_EXP_TERMS   = 20,
    NSH_EVAL_ROUND_MAX_D = 9,
    NSH_EVAL_POW_INT_MAX = 1024,
};

static const f64 NSH_EVAL_MAX_ABS  = 1.0e13;
static const f64 NSH_EVAL_ROUND    = 0.5;
static const f64 NSH_EVAL_ZERO_EPS = 1.0e-12;
static const f64 NSH_EVAL_PCT_MUL  = 0.01;
static const f64 NSH_EVAL_LN2      = 0.6931471805599453;
static const f64 NSH_EVAL_INV_LN2  = 1.4426950408889634;
static const f64 NSH_EVAL_TWO      = 2.0;
static const f64 NSH_EVAL_FOUR     = 4.0;
static const f64 NSH_EVAL_QUARTER  = 0.25;
static const f64 NSH_EVAL_EXP_LIM  = 700.0;
static const f64 NSH_EVAL_INT_LIM  = 1.0e15;

static f64 nsh_f64_floor(f64 x) {
    if (x != x || x >= NSH_EVAL_INT_LIM || x <= -NSH_EVAL_INT_LIM) return x;
    i64 i = (i64)x;
    return ((f64)i > x) ? (f64)(i - 1) : (f64)i;
}

static f64 nsh_f64_ceil(f64 x) {
    if (x != x || x >= NSH_EVAL_INT_LIM || x <= -NSH_EVAL_INT_LIM) return x;
    i64 i = (i64)x;
    return ((f64)i < x) ? (f64)(i + 1) : (f64)i;
}

static f64 nsh_f64_sqrt(f64 x) {
    if (x <= 0.0 || x != x) return 0.0;
    f64 s = x;
    f64 m = 1.0;
    while (s >= NSH_EVAL_FOUR) {
        s *= NSH_EVAL_QUARTER;
        m *= NSH_EVAL_TWO;
    }
    while (s < NSH_EVAL_QUARTER) {
        s *= NSH_EVAL_FOUR;
        m *= NSH_EVAL_ROUND;
    }
    f64 g = m * (NSH_EVAL_ROUND + NSH_EVAL_ROUND * s);
    for (i32 i = 0; i < NSH_EVAL_SQRT_ITERS; ++i) {
        if (g <= 0.0) break;
        g = NSH_EVAL_ROUND * (g + x / g);
    }
    return g;
}

static f64 nsh_f64_ln(f64 x) {
    if (x <= 0.0 || x != x) return 0.0;
    i32 k = 0;
    while (x >= NSH_EVAL_TWO) {
        x *= NSH_EVAL_ROUND;
        k++;
    }
    while (x < 1.0) {
        x *= NSH_EVAL_TWO;
        k--;
    }
    f64 t = (x - 1.0) / (x + 1.0);
    f64 t2 = t * t;
    f64 term = t;
    f64 sum = 0.0;
    for (i32 i = 0; i < NSH_EVAL_LN_TERMS; ++i) {
        sum += term / (f64)(2 * i + 1);
        term *= t2;
    }
    return NSH_EVAL_TWO * sum + (f64)k * NSH_EVAL_LN2;
}

static f64 nsh_f64_exp(f64 x) {
    if (x != x) return 0.0;
    if (x > NSH_EVAL_EXP_LIM) return NSH_EVAL_MAX_ABS * NSH_EVAL_MAX_ABS;
    if (x < -NSH_EVAL_EXP_LIM) return 0.0;
    i32 k = (i32)nsh_f64_floor(x * NSH_EVAL_INV_LN2 + NSH_EVAL_ROUND);
    f64 r = x - (f64)k * NSH_EVAL_LN2;
    f64 sum = 1.0;
    f64 term = 1.0;
    for (i32 i = 1; i <= NSH_EVAL_EXP_TERMS; ++i) {
        term *= r / (f64)i;
        sum += term;
    }
    while (k > 0) {
        sum *= NSH_EVAL_TWO;
        k--;
    }
    while (k < 0) {
        sum *= NSH_EVAL_ROUND;
        k++;
    }
    return sum;
}

static f64 nsh_f64_pow(f64 base, f64 exp_v, b32 *out_div0, b32 *out_err) {
    if (exp_v == 0.0) return 1.0;
    f64 fl = nsh_f64_floor(exp_v + NSH_EVAL_ROUND);
    if (f64_abs(exp_v - fl) < NSH_EVAL_ZERO_EPS && f64_abs(fl) <= (f64)NSH_EVAL_POW_INT_MAX) {
        i32 ei = (i32)fl;
        b32 neg = (ei < 0) ? 1 : 0;
        u32 e = (u32)(neg ? -ei : ei);
        if (neg && f64_abs(base) < NSH_EVAL_ZERO_EPS) {
            if (out_div0) *out_div0 = 1;
            return 0.0;
        }
        f64 res = 1.0;
        f64 b = base;
        while (e > 0u) {
            if (e & 1u) res *= b;
            b *= b;
            e >>= 1;
        }
        return neg ? (1.0 / res) : res;
    }
    if (base < 0.0) {
        if (out_err) *out_err = 1;
        return 0.0;
    }
    if (base == 0.0) {
        if (exp_v < 0.0 && out_div0) *out_div0 = 1;
        return 0.0;
    }
    return nsh_f64_exp(exp_v * nsh_f64_ln(base));
}

static f64 nsh_f64_round_digits(f64 x, i32 digits) {
    i32 d = i32_clamp(-NSH_EVAL_ROUND_MAX_D, digits, NSH_EVAL_ROUND_MAX_D);
    f64 mult = 1.0;
    i32 ad = (d < 0) ? -d : d;
    for (i32 i = 0; i < ad; ++i) mult *= (f64)NSH_EVAL_DEC_BASE;
    f64 scaled = (d >= 0) ? (x * mult) : (x / mult);
    f64 r = (scaled >= 0.0) ? nsh_f64_floor(scaled + NSH_EVAL_ROUND)
                            : -nsh_f64_floor(-scaled + NSH_EVAL_ROUND);
    return (d >= 0) ? (r / mult) : (r * mult);
}

static void nsh_sift_down(f64 *a, i32 start, i32 count) {
    i32 root = start;
    while (root * 2 + 1 < count) {
        i32 child = root * 2 + 1;
        if (child + 1 < count && a[child] < a[child + 1]) child++;
        if (a[root] < a[child]) {
            f64 tmp = a[root];
            a[root] = a[child];
            a[child] = tmp;
            root = child;
        } else {
            return;
        }
    }
}

static f64 nsh_calc_median(f64 *vals, i32 n) {
    if (!vals || n <= 0) return 0.0;
    for (i32 i = n / 2 - 1; i >= 0; --i) nsh_sift_down(vals, i, n);
    for (i32 end = n - 1; end > 0; --end) {
        f64 tmp = vals[0];
        vals[0] = vals[end];
        vals[end] = tmp;
        nsh_sift_down(vals, 0, end);
    }
    if ((n & 1) != 0) return vals[n / 2];
    return (vals[n / 2 - 1] + vals[n / 2]) * NSH_EVAL_ROUND;
}

static Str nsh_fmt_f64(f64 v, char *buf, isize cap) {
    if (!buf || cap <= 2 || v != v) return STR_EMPTY;
    b32 neg = (v < 0.0) ? 1 : 0;
    f64 av = neg ? -v : v;
    if (av >= NSH_EVAL_MAX_ABS) return STR_EMPTY;
    u64 scaled = (u64)(av * (f64)NSH_EVAL_DEC_SCALE + NSH_EVAL_ROUND);
    if (scaled == 0u) neg = 0;
    u64 ipart = scaled / (u64)NSH_EVAL_DEC_SCALE;
    u64 fpart = scaled % (u64)NSH_EVAL_DEC_SCALE;
    char rev[NSH_EVAL_BUF_CAP];
    isize rlen = 0;
    isize p = 0;
    do {
        if (rlen + 1 < (isize)NSH_EVAL_BUF_CAP) rev[rlen++] = (char)('0' + (ipart % (u64)NSH_EVAL_DEC_BASE));
        ipart /= (u64)NSH_EVAL_DEC_BASE;
    } while (ipart > 0u);
    if (neg && p + 1 < cap) buf[p++] = '-';
    for (isize i = 0; i < rlen && p + 1 < cap; ++i) buf[p++] = rev[rlen - 1 - i];
    if (fpart > 0u && p + 2 < cap) {
        char fdigs[NSH_EVAL_DEC_DIGS];
        for (i32 d = NSH_EVAL_DEC_DIGS - 1; d >= 0; --d) {
            fdigs[d] = (char)('0' + (fpart % (u64)NSH_EVAL_DEC_BASE));
            fpart /= (u64)NSH_EVAL_DEC_BASE;
        }
        i32 flen = NSH_EVAL_DEC_DIGS;
        while (flen > 0 && fdigs[flen - 1] == '0') flen--;
        if (flen > 0) {
            buf[p++] = '.';
            for (i32 d = 0; d < flen && p + 1 < cap; ++d) buf[p++] = fdigs[d];
        }
    }
    buf[p] = 0;
    return str_make(buf, p);
}
