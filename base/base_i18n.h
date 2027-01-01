#pragma once

/*
 * base_i18n.h — Freestanding Pure-C11 Binary i18n Catalog Engine (NDI2).
 *
 * Zero libc headers, zero POSIX headers, zero app-domain dependencies.
 * Features:
 *   - Packed binary format NDI2 (magic 0x3249444E, version 2) with full bounds validation
 *   - Zlib-compressed embedded catalog loader via base/base_inflate.h (zlib_decompress)
 *   - O(1) direct enum lookup (base_i18n_str) & O(1) open-addressed FNV-1a lookup
 *     over (context, english_text) -> key_id (base_i18n_tr / base_i18n_tr_ctx)
 *   - CLDR plural rules (CJK 1-form, EN/DE/ES 2-form, FR 0/1-singular, RU Slavic 3-form)
 *   - Positional placeholder interpolation ({0}, {1}, {2}, {3} in any order)
 *   - Case-insensitive OS locale matcher (BCP-47 / POSIX locale tags)
 */

#include "base/base.h"
#include "base/base_str.h"
#include "base/base_inflate.h"

static const u32 BASE_I18N_MAGIC      = 0x3249444Eu; /* 'N','D','I','2' LE */
static const u32 BASE_I18N_VERSION    = 2u;
static const u32 BASE_I18N_HASH_EMPTY = 0xFFFFFFFFu;
static const u32 BASE_I18N_KEY_NONE   = 0xFFFFFFFFu;

enum {
    BASE_I18N_HDR_SIZE        = 32,
    BASE_I18N_HDR_OFF_VER     = 4,
    BASE_I18N_HDR_OFF_KEYS    = 8,
    BASE_I18N_HDR_OFF_LOCALES = 12,
    BASE_I18N_HDR_OFF_HCAP    = 16,
    BASE_I18N_HDR_OFF_HOFF    = 20,
    BASE_I18N_HDR_OFF_LOFF    = 24,
    BASE_I18N_HDR_OFF_SOFF    = 28,
    BASE_I18N_DESC_SIZE       = 16,
    BASE_I18N_DESC_OFF_EN     = 4,
    BASE_I18N_DESC_OFF_NAT    = 8,
    BASE_I18N_DESC_OFF_TBL    = 12,
    BASE_I18N_HSLOT_SIZE      = 16,
    BASE_I18N_HSLOT_OFF_KEY   = 8,
    BASE_I18N_HSLOT_OFF_CTX   = 12,
    BASE_I18N_U32_BYTES       = 4,
    BASE_I18N_BYTE_2          = 2,
    BASE_I18N_BYTE_3          = 3,
    BASE_I18N_BYTE_4          = 4,
    BASE_I18N_BYTE_5          = 5,
    BASE_I18N_BYTE_6          = 6,
    BASE_I18N_BYTE_7          = 7,
    BASE_I18N_SHIFT_8         = 8u,
    BASE_I18N_SHIFT_16        = 16u,
    BASE_I18N_SHIFT_24        = 24u,
    BASE_I18N_SHIFT_32        = 32u,
    BASE_I18N_SHIFT_40        = 40u,
    BASE_I18N_SHIFT_48        = 48u,
    BASE_I18N_SHIFT_56        = 56u,
    BASE_I18N_CTX_SEP         = 0x1Fu,
    BASE_I18N_PLURAL_ONE      = 0,
    BASE_I18N_PLURAL_FEW      = 1,
    BASE_I18N_PLURAL_MANY     = 2,
    BASE_I18N_MOD_10          = 10,
    BASE_I18N_MOD_100         = 100,
    BASE_I18N_RU_TEEN_LO      = 11,
    BASE_I18N_RU_FEW_LO       = 2,
    BASE_I18N_RU_FEW_HI       = 4,
    BASE_I18N_RU_FEW_EX_LO    = 12,
    BASE_I18N_RU_FEW_EX_HI    = 14,
    BASE_I18N_FMT_MIN_SPAN    = 3,
};

typedef struct {
    const u8 *blob;
    isize     blob_len;
    u32       key_count;
    u32       locale_count;
    u32       en_hash_cap;
    u32       en_hash_off;
    u32       locale_desc_off;
    u32       strings_off;
} BaseI18n;

/* ---- Unaligned-Safe Little-Endian Readers ---- */

static inline u32 base_i18n_rd_u32(const u8 *p) {
    return (u32)p[0] |
           ((u32)p[1] << BASE_I18N_SHIFT_8) |
           ((u32)p[BASE_I18N_BYTE_2] << BASE_I18N_SHIFT_16) |
           ((u32)p[BASE_I18N_BYTE_3] << BASE_I18N_SHIFT_24);
}

static inline u64 base_i18n_rd_u64(const u8 *p) {
    return (u64)p[0] |
           ((u64)p[1] << BASE_I18N_SHIFT_8) |
           ((u64)p[BASE_I18N_BYTE_2] << BASE_I18N_SHIFT_16) |
           ((u64)p[BASE_I18N_BYTE_3] << BASE_I18N_SHIFT_24) |
           ((u64)p[BASE_I18N_BYTE_4] << BASE_I18N_SHIFT_32) |
           ((u64)p[BASE_I18N_BYTE_5] << BASE_I18N_SHIFT_40) |
           ((u64)p[BASE_I18N_BYTE_6] << BASE_I18N_SHIFT_48) |
           ((u64)p[BASE_I18N_BYTE_7] << BASE_I18N_SHIFT_56);
}

static inline u64 base_i18n_hash_key(Str ctx, Str en) {
    u64 h = FNV1A_64_OFFSET;
    if (ctx.len > 0) {
        for (isize i = 0; i < ctx.len; ++i) {
            h ^= (u64)ctx.data[i];
            h *= FNV1A_64_PRIME;
        }
        h ^= (u64)BASE_I18N_CTX_SEP;
        h *= FNV1A_64_PRIME;
    }
    for (isize i = 0; i < en.len; ++i) {
        h ^= (u64)en.data[i];
        h *= FNV1A_64_PRIME;
    }
    return h;
}

/* ---- Catalog Open & Validation ---- */

static inline b32 base_i18n_open_raw(const u8 *data, isize len, BaseI18n *out) {
    if (!out) return 0;
    mem_zero(out, sizeof(*out));
    if (!data || len < BASE_I18N_HDR_SIZE) return 0;

    u32 magic = base_i18n_rd_u32(data);
    u32 ver = base_i18n_rd_u32(data + BASE_I18N_HDR_OFF_VER);
    u32 key_count = base_i18n_rd_u32(data + BASE_I18N_HDR_OFF_KEYS);
    u32 locale_count = base_i18n_rd_u32(data + BASE_I18N_HDR_OFF_LOCALES);
    u32 en_hash_cap = base_i18n_rd_u32(data + BASE_I18N_HDR_OFF_HCAP);
    u32 en_hash_off = base_i18n_rd_u32(data + BASE_I18N_HDR_OFF_HOFF);
    u32 locale_desc_off = base_i18n_rd_u32(data + BASE_I18N_HDR_OFF_LOFF);
    u32 strings_off = base_i18n_rd_u32(data + BASE_I18N_HDR_OFF_SOFF);

    if (magic != BASE_I18N_MAGIC || ver != BASE_I18N_VERSION) return 0;
    if (locale_count == 0u) return 0;
    if ((u64)strings_off >= (u64)len) return 0;
    if (data[len - 1] != 0u) return 0;

    u64 strings_len = (u64)len - (u64)strings_off;
    if (en_hash_cap != 0u && (en_hash_cap & (en_hash_cap - 1u)) != 0u) return 0;
    if ((u64)en_hash_off + (u64)en_hash_cap * (u64)BASE_I18N_HSLOT_SIZE > (u64)len) return 0;
    if ((u64)locale_desc_off + (u64)locale_count * (u64)BASE_I18N_DESC_SIZE > (u64)len) return 0;

    for (u32 li = 0u; li < locale_count; ++li) {
        const u8 *d = data + locale_desc_off + (u64)li * (u64)BASE_I18N_DESC_SIZE;
        u32 code_off = base_i18n_rd_u32(d);
        u32 en_off = base_i18n_rd_u32(d + BASE_I18N_DESC_OFF_EN);
        u32 nat_off = base_i18n_rd_u32(d + BASE_I18N_DESC_OFF_NAT);
        u32 tbl_off = base_i18n_rd_u32(d + BASE_I18N_DESC_OFF_TBL);
        if ((u64)code_off >= strings_len || (u64)en_off >= strings_len || (u64)nat_off >= strings_len) {
            return 0;
        }
        if ((u64)tbl_off + (u64)key_count * (u64)BASE_I18N_U32_BYTES > (u64)len) return 0;
        for (u32 ki = 0u; ki < key_count; ++ki) {
            u32 soff = base_i18n_rd_u32(data + tbl_off + (u64)ki * (u64)BASE_I18N_U32_BYTES);
            if ((u64)soff >= strings_len) return 0;
        }
    }

    for (u32 si = 0u; si < en_hash_cap; ++si) {
        const u8 *slot = data + en_hash_off + (u64)si * (u64)BASE_I18N_HSLOT_SIZE;
        u32 kid = base_i18n_rd_u32(slot + BASE_I18N_HSLOT_OFF_KEY);
        if (kid == BASE_I18N_HASH_EMPTY) continue;
        u32 coff = base_i18n_rd_u32(slot + BASE_I18N_HSLOT_OFF_CTX);
        if (kid >= key_count || (u64)coff >= strings_len) return 0;
    }

    out->blob = data;
    out->blob_len = len;
    out->key_count = key_count;
    out->locale_count = locale_count;
    out->en_hash_cap = en_hash_cap;
    out->en_hash_off = en_hash_off;
    out->locale_desc_off = locale_desc_off;
    out->strings_off = strings_off;
    return 1;
}

static inline b32 base_i18n_open_zlib(const u8 *zdata, isize zlen, isize raw_len, Arena *a, BaseI18n *out) {
    if (!out) return 0;
    mem_zero(out, sizeof(*out));
    if (!zdata || zlen <= 0 || raw_len < BASE_I18N_HDR_SIZE || !a) return 0;

    ArenaTemp mark = arena_temp_begin(a);
    u8 *raw = arena_push_raw(a, u8, raw_len);
    isize got = zlib_decompress(zdata, zlen, raw, raw_len, a);
    if (got != raw_len || !base_i18n_open_raw(raw, raw_len, out)) {
        arena_temp_end(mark);
        mem_zero(out, sizeof(*out));
        return 0;
    }
    return 1;
}

/* ---- Locale Metadata & Direct O(1) Lookup ---- */

static inline i32 base_i18n_locale_count(const BaseI18n *cat) {
    return (cat && cat->blob) ? (i32)cat->locale_count : 0;
}

static inline i32 base_i18n_key_count(const BaseI18n *cat) {
    return (cat && cat->blob) ? (i32)cat->key_count : 0;
}

static inline const char *base_i18n_pool_cstr(const BaseI18n *cat, u32 str_off) {
    return (const char *)(cat->blob + cat->strings_off + str_off);
}

static inline const u8 *base_i18n_locale_desc(const BaseI18n *cat, i32 lang_idx) {
    u32 idx = (lang_idx >= 0 && (u32)lang_idx < cat->locale_count) ? (u32)lang_idx : 0u;
    return cat->blob + cat->locale_desc_off + (u64)idx * (u64)BASE_I18N_DESC_SIZE;
}

static inline Str base_i18n_locale_field(const BaseI18n *cat, i32 lang_idx, u32 field_off) {
    if (!cat || !cat->blob || cat->locale_count == 0u) return STR_EMPTY;
    u32 off = base_i18n_rd_u32(base_i18n_locale_desc(cat, lang_idx) + field_off);
    return str_from_cstr(base_i18n_pool_cstr(cat, off));
}

static inline Str base_i18n_locale_code(const BaseI18n *cat, i32 lang_idx) {
    return base_i18n_locale_field(cat, lang_idx, 0u);
}

static inline Str base_i18n_locale_name_en(const BaseI18n *cat, i32 lang_idx) {
    return base_i18n_locale_field(cat, lang_idx, BASE_I18N_DESC_OFF_EN);
}

static inline Str base_i18n_locale_name_native(const BaseI18n *cat, i32 lang_idx) {
    return base_i18n_locale_field(cat, lang_idx, BASE_I18N_DESC_OFF_NAT);
}

static inline const char *base_i18n_cstr(const BaseI18n *cat, i32 lang_idx, u32 key_id) {
    if (!cat || !cat->blob || key_id >= cat->key_count || cat->locale_count == 0u) return "";
    const u8 *desc = base_i18n_locale_desc(cat, lang_idx);
    u32 tbl_off = base_i18n_rd_u32(desc + BASE_I18N_DESC_OFF_TBL);
    u32 soff = base_i18n_rd_u32(cat->blob + tbl_off + (u64)key_id * (u64)BASE_I18N_U32_BYTES);
    return base_i18n_pool_cstr(cat, soff);
}

static inline Str base_i18n_str(const BaseI18n *cat, i32 lang_idx, u32 key_id) {
    if (!cat || !cat->blob || key_id >= cat->key_count || cat->locale_count == 0u) return STR_EMPTY;
    return str_from_cstr(base_i18n_cstr(cat, lang_idx, key_id));
}

/* ---- O(1) English Text -> Translation Lookup ---- */

static inline b32 base_i18n_find_key(const BaseI18n *cat, Str ctx, Str en, u32 *out_key_id) {
    if (!cat || !cat->blob || cat->en_hash_cap == 0u || en.len <= 0) return 0;
    u64 h = base_i18n_hash_key(ctx, en);
    u32 mask = cat->en_hash_cap - 1u;
    u32 idx = (u32)(h & (u64)mask);
    for (u32 step = 0u; step < cat->en_hash_cap; ++step) {
        const u8 *slot = cat->blob + cat->en_hash_off + (u64)idx * (u64)BASE_I18N_HSLOT_SIZE;
        u32 kid = base_i18n_rd_u32(slot + BASE_I18N_HSLOT_OFF_KEY);
        if (kid == BASE_I18N_HASH_EMPTY) return 0;
        if (base_i18n_rd_u64(slot) == h) {
            u32 coff = base_i18n_rd_u32(slot + BASE_I18N_HSLOT_OFF_CTX);
            Str sc = str_from_cstr(base_i18n_pool_cstr(cat, coff));
            if (str_eq(sc, ctx) && str_eq(base_i18n_str(cat, 0, kid), en)) {
                if (out_key_id) *out_key_id = kid;
                return 1;
            }
        }
        idx = (idx + 1u) & mask;
    }
    return 0;
}

static inline Str base_i18n_tr_ctx(const BaseI18n *cat, i32 lang_idx, Str ctx, Str en) {
    if (!cat || !cat->blob || lang_idx <= 0 || (u32)lang_idx >= cat->locale_count || en.len <= 0) {
        return en;
    }
    u32 kid = 0u;
    if (!base_i18n_find_key(cat, ctx, en, &kid)) return en;
    Str res = base_i18n_str(cat, lang_idx, kid);
    return (res.len > 0) ? res : en;
}

static inline Str base_i18n_tr(const BaseI18n *cat, i32 lang_idx, Str en) {
    return base_i18n_tr_ctx(cat, lang_idx, STR_EMPTY, en);
}

static inline const char *base_i18n_tr_ctx_cstr(const BaseI18n *cat, i32 lang_idx,
                                                const char *ctx, const char *en) {
    if (!en) return "";
    if (!cat || !cat->blob || lang_idx <= 0 || (u32)lang_idx >= cat->locale_count || !en[0]) {
        return en;
    }
    u32 kid = 0u;
    if (!base_i18n_find_key(cat, str_from_cstr(ctx), str_from_cstr(en), &kid)) return en;
    const char *res = base_i18n_cstr(cat, lang_idx, kid);
    return (res && res[0]) ? res : en;
}

static inline const char *base_i18n_tr_cstr(const BaseI18n *cat, i32 lang_idx, const char *en) {
    return base_i18n_tr_ctx_cstr(cat, lang_idx, "", en);
}

/* ---- CLDR Plural Rules ---- */

static inline Str base_i18n_primary_lang(Str tag) {
    tag = str_trim(tag);
    isize n = 0;
    while (n < tag.len) {
        u8 c = tag.data[n];
        if (c == '-' || c == '_' || c == '.' || c == '@') break;
        n++;
    }
    return str_slice(tag, 0, n);
}

static inline b32 base_i18n_lang_is_slavic(Str lang_code) {
    return str_eq_nocase(base_i18n_primary_lang(lang_code), STR("ru"));
}

static inline i32 base_i18n_plural_form(Str lang_code, i64 n) {
    Str p = base_i18n_primary_lang(lang_code);
    if (str_eq_nocase(p, STR("ja")) || str_eq_nocase(p, STR("zh")) || str_eq_nocase(p, STR("ko"))) {
        return BASE_I18N_PLURAL_ONE;
    }
    u64 mag = (n < 0) ? ((u64)(-(n + 1)) + 1ull) : (u64)n;
    if (str_eq_nocase(p, STR("fr"))) {
        return (mag == 0ull || mag == 1ull) ? BASE_I18N_PLURAL_ONE : BASE_I18N_PLURAL_FEW;
    }
    if (str_eq_nocase(p, STR("ru"))) {
        u64 n10 = mag % (u64)BASE_I18N_MOD_10;
        u64 n100 = mag % (u64)BASE_I18N_MOD_100;
        if (n10 == 1ull && n100 != (u64)BASE_I18N_RU_TEEN_LO) return BASE_I18N_PLURAL_ONE;
        if (n10 >= (u64)BASE_I18N_RU_FEW_LO && n10 <= (u64)BASE_I18N_RU_FEW_HI &&
            (n100 < (u64)BASE_I18N_RU_FEW_EX_LO || n100 > (u64)BASE_I18N_RU_FEW_EX_HI)) {
            return BASE_I18N_PLURAL_FEW;
        }
        return BASE_I18N_PLURAL_MANY;
    }
    return (mag == 1ull) ? BASE_I18N_PLURAL_ONE : BASE_I18N_PLURAL_FEW;
}

static inline Str base_i18n_plural(const BaseI18n *cat, i32 lang_idx,
                                   u32 k_one, u32 k_few, u32 k_many, i64 n) {
    if (!cat || !cat->blob) return STR_EMPTY;
    Str code = base_i18n_locale_code(cat, lang_idx);
    i32 form = base_i18n_plural_form(code, n);
    u32 chosen = k_one;
    if (form == BASE_I18N_PLURAL_FEW) {
        if (base_i18n_lang_is_slavic(code)) {
            chosen = (k_few < cat->key_count) ? k_few : k_many;
        } else {
            chosen = (k_many < cat->key_count) ? k_many : k_few;
        }
    } else if (form == BASE_I18N_PLURAL_MANY) {
        chosen = (k_many < cat->key_count) ? k_many : k_few;
    }
    if (chosen >= cat->key_count) chosen = k_one;
    return base_i18n_str(cat, lang_idx, chosen);
}

/* ---- Positional Format Interpolation ({0}, {1}, {2}, {3}, ...) ---- */

static inline b32 base_i18n_parse_placeholder(Str tpl, isize pos, i32 argc,
                                              i32 *out_idx, isize *out_span) {
    if (pos + BASE_I18N_FMT_MIN_SPAN > tpl.len || tpl.data[pos] != '{') return 0;
    isize p = pos + 1;
    if (!ascii_is_digit(tpl.data[p])) return 0;
    i32 val = 0;
    while (p < tpl.len && ascii_is_digit(tpl.data[p])) {
        if (val < argc) val = val * BASE_I18N_MOD_10 + (i32)(tpl.data[p] - '0');
        p++;
    }
    if (p >= tpl.len || tpl.data[p] != '}' || val < 0 || val >= argc) return 0;
    *out_idx = val;
    *out_span = (p + 1) - pos;
    return 1;
}

static inline Str base_i18n_fmt(Arena *a, Str tpl, const Str *args, i32 argc) {
    if (!a || tpl.len <= 0) return STR_EMPTY;
    if (!args || argc <= 0) return str_clone(a, tpl);

    isize out_len = 0;
    for (isize i = 0; i < tpl.len;) {
        i32 aidx = 0;
        isize span = 0;
        if (base_i18n_parse_placeholder(tpl, i, argc, &aidx, &span)) {
            out_len += i64_max(0, args[aidx].len);
            i += span;
        } else {
            out_len++;
            i++;
        }
    }

    u8 *buf = arena_push_raw(a, u8, out_len + 1);
    isize w = 0;
    for (isize i = 0; i < tpl.len;) {
        i32 aidx = 0;
        isize span = 0;
        if (base_i18n_parse_placeholder(tpl, i, argc, &aidx, &span)) {
            if (args[aidx].len > 0 && args[aidx].data) {
                mem_copy(buf + w, args[aidx].data, (usize)args[aidx].len);
                w += args[aidx].len;
            }
            i += span;
        } else {
            buf[w++] = tpl.data[i++];
        }
    }
    buf[w] = 0u;
    return str_make(buf, w);
}

/* ---- OS Locale Matcher ---- */

static inline Str base_i18n_strip_locale_suffix(Str s) {
    s = str_trim(s);
    isize n = 0;
    while (n < s.len && s.data[n] != '.' && s.data[n] != '@') n++;
    return str_slice(s, 0, n);
}

static inline b32 base_i18n_locale_tag_eq(Str a, Str b) {
    if (a.len != b.len) return 0;
    for (isize i = 0; i < a.len; ++i) {
        u8 ca = ascii_lower(a.data[i]);
        u8 cb = ascii_lower(b.data[i]);
        if (ca == '_') ca = '-';
        if (cb == '_') cb = '-';
        if (ca != cb) return 0;
    }
    return 1;
}

static inline i32 base_i18n_match_locale(const BaseI18n *cat, Str os_locale) {
    if (!cat || !cat->blob || cat->locale_count == 0u) return 0;
    Str norm = base_i18n_strip_locale_suffix(os_locale);
    if (norm.len <= 0) return 0;

    for (i32 i = 0; i < (i32)cat->locale_count; ++i) {
        Str code = base_i18n_strip_locale_suffix(base_i18n_locale_code(cat, i));
        if (base_i18n_locale_tag_eq(norm, code)) return i;
    }

    Str prim = base_i18n_primary_lang(norm);
    if (prim.len <= 0) return 0;

    for (i32 i = 0; i < (i32)cat->locale_count; ++i) {
        Str code = base_i18n_strip_locale_suffix(base_i18n_locale_code(cat, i));
        if (str_eq_nocase(prim, code)) return i;
    }
    for (i32 i = 0; i < (i32)cat->locale_count; ++i) {
        Str code_prim = base_i18n_primary_lang(base_i18n_locale_code(cat, i));
        if (str_eq_nocase(prim, code_prim)) return i;
    }
    return 0;
}
