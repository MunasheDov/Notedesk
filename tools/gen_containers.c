/*
 * Zero-Dependency C11 Typesafe Container Codegen Tool.
 *
 * Reads a declarative table (.def) and generates clean, readable C11 container types:
 *   include "<header>"
 *   slice   <TypeName>  <fn_prefix>  <ElemType>
 *   array   <TypeName>  <fn_prefix>  <ElemType>
 *   ring    <TypeName>  <fn_prefix>  <ElemType>  <Pow2Cap>
 *   map     <TypeName>  <fn_prefix>  <KeyType>   <ValType>   <i64|u64|str>
 *
 * Built on base/nob.h + base/base_str.h; only rewrites output if content changed.
 */

#include "base/nob.h"

typedef struct {
    char *buf;
    isize len;
    isize cap;
} OutCode;

static void out_reserve(OutCode *o, isize extra) {
    if (o->len + extra + 1 <= o->cap) return;
    isize ncap = o->cap > 0 ? o->cap * 2 : 16384;
    while (ncap < o->len + extra + 1) ncap *= 2;
    o->buf = (char *)nob_xrealloc(o->buf, (usize)ncap);
    o->cap = ncap;
}

static void out_fmt(OutCode *o, const char *fmt, ...) BASE_PRINTF(2, 3);
static void out_fmt(OutCode *o, const char *fmt, ...) {
    va_list ap1, ap2;
    va_start(ap1, fmt);
    va_copy(ap2, ap1);
    isize n = sb_vfmt(0, fmt, ap1);
    va_end(ap1);
    if (n > 0) {
        out_reserve(o, n);
        StrBuf sb = sb_from_buf(o->buf + o->len, o->cap - o->len);
        sb_vfmt(&sb, fmt, ap2);
        o->len += sb.len;
    }
    va_end(ap2);
}

static Str next_tok(Str *rem) {
    while (rem->len > 0 && ascii_is_space(rem->data[0])) {
        rem->data++;
        rem->len--;
    }
    if (rem->len <= 0) return STR_EMPTY;
    if (rem->data[0] == '"') {
        isize i = 1;
        while (i < rem->len && rem->data[i] != '"') i++;
        if (i < rem->len) i++;
        Str t = str_make(rem->data, i);
        rem->data += i;
        rem->len -= i;
        return t;
    }
    isize i = 0;
    while (i < rem->len && !ascii_is_space(rem->data[i])) i++;
    Str t = str_make(rem->data, i);
    rem->data += i;
    rem->len -= i;
    return t;
}

static void emit_slice(OutCode *o, const char *type_name, const char *pfx, const char *elem) {
    out_fmt(o,
        "/* ---- Slice: %s (%s) ---- */\n"
        "typedef struct {\n"
        "    %s *data;\n"
        "    isize len;\n"
        "    isize cap;\n"
        "} %s;\n\n"
        "static inline %s %s_view(%s *data, isize len) {\n"
        "    %s s = { data, len, len };\n"
        "    return s;\n"
        "}\n\n"
        "static inline %s *%s_at(%s s, isize i) {\n"
        "    BASE_ASSERT(i >= 0 && i < s.len);\n"
        "    return &s.data[i];\n"
        "}\n\n"
        "static inline %s *%s_push(Arena *a, %s *s) {\n"
        "    if (s->len >= s->cap) {\n"
        "        isize ncap = s->cap > 0 ? s->cap * 2 : 16;\n"
        "        if (s->data && (u8 *)(s->data + s->cap) == a->beg) {\n"
        "            arena_push(a, %s, ncap - s->cap);\n"
        "            s->cap = ncap;\n"
        "        } else {\n"
        "            %s *nd = arena_push(a, %s, ncap);\n"
        "            if (s->len > 0) mem_copy(nd, s->data, (usize)(s->len * (isize)sizeof(%s)));\n"
        "            s->data = nd;\n"
        "            s->cap = ncap;\n"
        "        }\n"
        "    }\n"
        "    %s *slot = &s->data[s->len++];\n"
        "    mem_zero(slot, sizeof(%s));\n"
        "    return slot;\n"
        "}\n\n"
        "static inline void %s_append(Arena *a, %s *s, %s val) {\n"
        "    *%s_push(a, s) = val;\n"
        "}\n\n",
        type_name, elem, elem, type_name,
        type_name, pfx, elem, type_name,
        elem, pfx, type_name,
        elem, pfx, type_name, elem, elem, elem, elem, elem, elem,
        pfx, type_name, elem, pfx);
}

static void emit_array(OutCode *o, const char *type_name, const char *pfx, const char *elem) {
    out_fmt(o,
        "/* ---- Dynamic Array: %s (%s) ---- */\n"
        "typedef struct {\n"
        "    %s *data;\n"
        "    isize len;\n"
        "    isize cap;\n"
        "} %s;\n\n"
        "static inline b32 %s_reserve(%s *a, isize min_cap) {\n"
        "    if (min_cap <= a->cap) return 1;\n"
        "    isize ncap = a->cap > 0 ? a->cap * 2 : 16;\n"
        "    while (ncap < min_cap) ncap *= 2;\n"
        "    %s *nd = (%s *)os_mem_realloc(a->data, (usize)ncap * sizeof(%s));\n"
        "    if (!nd) return 0;\n"
        "    a->data = nd;\n"
        "    a->cap = ncap;\n"
        "    return 1;\n"
        "}\n\n"
        "static inline %s *%s_push(%s *a) {\n"
        "    if (!%s_reserve(a, a->len + 1)) return 0;\n"
        "    %s *slot = &a->data[a->len++];\n"
        "    mem_zero(slot, sizeof(%s));\n"
        "    return slot;\n"
        "}\n\n"
        "static inline b32 %s_append(%s *a, %s val) {\n"
        "    %s *slot = %s_push(a);\n"
        "    if (!slot) return 0;\n"
        "    *slot = val;\n"
        "    return 1;\n"
        "}\n\n"
        "static inline void %s_swap_remove(%s *a, isize idx) {\n"
        "    BASE_ASSERT(idx >= 0 && idx < a->len);\n"
        "    a->data[idx] = a->data[--a->len];\n"
        "}\n\n"
        "static inline void %s_clear(%s *a) { a->len = 0; }\n\n"
        "static inline void %s_free(%s *a) {\n"
        "    os_mem_free(a->data);\n"
        "    a->data = 0;\n"
        "    a->len = 0;\n"
        "    a->cap = 0;\n"
        "}\n\n",
        type_name, elem, elem, type_name,
        pfx, type_name, elem, elem, elem,
        elem, pfx, type_name, pfx, elem, elem,
        pfx, type_name, elem, elem, pfx,
        pfx, type_name, pfx, type_name, pfx, type_name);
}

static void emit_ring(OutCode *o, const char *type_name, const char *pfx, const char *elem, i64 cap) {
    out_fmt(o,
        "/* ---- Ring Buffer: %s (%s[%lld]) ---- */\n"
        "BASE_STATIC_ASSERT(((%lld) & ((%lld) - 1)) == 0 && (%lld) > 0, \"%s cap must be power of 2\");\n"
        "typedef struct {\n"
        "    %s  data[%lld];\n"
        "    u32 head;\n"
        "    u32 tail;\n"
        "} %s;\n\n"
        "static inline u32 %s_count(const %s *r) { return r->tail - r->head; }\n"
        "static inline b32 %s_is_empty(const %s *r) { return r->head == r->tail; }\n"
        "static inline b32 %s_is_full(const %s *r) { return (r->tail - r->head) >= %lldu; }\n"
        "static inline void %s_clear(%s *r) { r->head = 0; r->tail = 0; }\n\n"
        "static inline b32 %s_push(%s *r, %s val) {\n"
        "    if (%s_is_full(r)) return 0;\n"
        "    r->data[r->tail & %lldu] = val;\n"
        "    r->tail++;\n"
        "    return 1;\n"
        "}\n\n"
        "static inline b32 %s_pop(%s *r, %s *out) {\n"
        "    if (%s_is_empty(r)) return 0;\n"
        "    if (out) *out = r->data[r->head & %lldu];\n"
        "    r->head++;\n"
        "    return 1;\n"
        "}\n\n",
        type_name, elem, cap,
        cap, cap, cap, type_name,
        elem, cap, type_name,
        pfx, type_name, pfx, type_name, pfx, type_name, cap, pfx, type_name,
        pfx, type_name, elem, pfx, cap - 1,
        pfx, type_name, elem, pfx, cap - 1);
}

static void emit_map(OutCode *o, const char *type_name, const char *pfx,
                     const char *ktype, const char *vtype, const char *kkind) {
    const char *hash_expr = "hash64_u64((u64)key)";
    const char *eq_expr   = "m->keys[slot] == key";
    if (cstr_eq(kkind, "str")) {
        hash_expr = "hash64_str(key)";
        eq_expr   = "str_eq(m->keys[slot], key)";
    }
    out_fmt(o,
        "/* ---- Hash Map: %s (%s -> %s) ---- */\n"
        "typedef struct {\n"
        "    %s   *keys;\n"
        "    %s   *vals;\n"
        "    u8   *used;\n"
        "    isize len;\n"
        "    isize cap;\n"
        "} %s;\n\n"
        "static inline void %s_init(Arena *a, %s *m, isize min_cap) {\n"
        "    isize cap = 16;\n"
        "    while (cap < min_cap * 2) cap <<= 1;\n"
        "    m->keys = arena_push(a, %s, cap);\n"
        "    m->vals = arena_push(a, %s, cap);\n"
        "    m->used = arena_push(a, u8, cap);\n"
        "    m->len = 0;\n"
        "    m->cap = cap;\n"
        "}\n\n"
        "static inline b32 %s_put(%s *m, %s key, %s val) {\n"
        "    if (m->cap <= 0 || m->len + 1 >= m->cap) return 0;\n"
        "    u64 mask = (u64)(m->cap - 1);\n"
        "    u64 slot = %s & mask;\n"
        "    for (isize step = 0; step < m->cap; ++step) {\n"
        "        if (!m->used[slot]) {\n"
        "            m->used[slot] = 1;\n"
        "            m->keys[slot] = key;\n"
        "            m->vals[slot] = val;\n"
        "            m->len++;\n"
        "            return 1;\n"
        "        }\n"
        "        if (%s) {\n"
        "            m->vals[slot] = val;\n"
        "            return 1;\n"
        "        }\n"
        "        slot = (slot + 1u) & mask;\n"
        "    }\n"
        "    return 0;\n"
        "}\n\n"
        "static inline %s *%s_get(const %s *m, %s key) {\n"
        "    if (m->cap <= 0) return 0;\n"
        "    u64 mask = (u64)(m->cap - 1);\n"
        "    u64 slot = %s & mask;\n"
        "    for (isize step = 0; step < m->cap; ++step) {\n"
        "        if (!m->used[slot]) return 0;\n"
        "        if (%s) return &m->vals[slot];\n"
        "        slot = (slot + 1u) & mask;\n"
        "    }\n"
        "    return 0;\n"
        "}\n\n",
        type_name, ktype, vtype,
        ktype, vtype, type_name,
        pfx, type_name, ktype, vtype,
        pfx, type_name, ktype, vtype, hash_expr, eq_expr,
        vtype, pfx, type_name, ktype, hash_expr, eq_expr);
}

int main(int argc, char **argv) {
    if (argc != 3) {
        nob_die("usage: gen_containers <input.def> <output.h>");
    }
    const char *in_path = argv[1];
    const char *out_path = argv[2];

    isize src_len = 0;
    char *src = nob_read_file(in_path, &src_len);
    if (!src) nob_die("failed to read %s", in_path);

    OutCode out = {0};
    out_fmt(&out,
        "#pragma once\n\n"
        "/*\n"
        " * GENERATED FILE — DO NOT EDIT DIRECTLY.\n"
        " * Source: %s (regenerated automatically by ./nob via tools/gen_containers.c)\n"
        " */\n\n"
        "#include \"base/base.h\"\n\n",
        in_path);

    Str rem = str_make(src, src_len);
    i32 line_no = 0;
    i32 emitted = 0;
    while (rem.len > 0) {
        line_no++;
        Cut lc = str_cut(rem, '\n');
        Str line = lc.head;
        rem = lc.ok ? lc.tail : STR_EMPTY;

        // Strip '#' comments
        Cut cc = str_cut(line, '#');
        line = str_trim(cc.head);
        if (line.len == 0) continue;

        Str kind = next_tok(&line);
        if (str_eq(kind, STR("include"))) {
            Str inc = next_tok(&line);
            if (inc.len == 0) nob_die("%s:%d: expected include path", in_path, line_no);
            char ibuf[256];
            cstr_copy(ibuf, (isize)sizeof(ibuf), inc);
            out_fmt(&out, "#include %s\n", ibuf);
        } else if (str_eq(kind, STR("slice")) || str_eq(kind, STR("array"))) {
            Str tn = next_tok(&line);
            Str pf = next_tok(&line);
            Str el = next_tok(&line);
            if (tn.len == 0 || pf.len == 0 || el.len == 0) {
                nob_die("%s:%d: expected: %.*s <TypeName> <fn_prefix> <ElemType>",
                        in_path, line_no, (i32)kind.len, kind.cdata);
            }
            char tbuf[128], pbuf[128], ebuf[128];
            cstr_copy(tbuf, (isize)sizeof(tbuf), tn);
            cstr_copy(pbuf, (isize)sizeof(pbuf), pf);
            cstr_copy(ebuf, (isize)sizeof(ebuf), el);
            if (str_eq(kind, STR("slice"))) emit_slice(&out, tbuf, pbuf, ebuf);
            else emit_array(&out, tbuf, pbuf, ebuf);
            emitted++;
        } else if (str_eq(kind, STR("ring"))) {
            Str tn = next_tok(&line);
            Str pf = next_tok(&line);
            Str el = next_tok(&line);
            Str cp = next_tok(&line);
            i64 cap = 0;
            if (tn.len == 0 || pf.len == 0 || el.len == 0 || !str_parse_i64(cp, &cap) || cap <= 0) {
                nob_die("%s:%d: expected: ring <TypeName> <fn_prefix> <ElemType> <Pow2Cap>", in_path, line_no);
            }
            char tbuf[128], pbuf[128], ebuf[128];
            cstr_copy(tbuf, (isize)sizeof(tbuf), tn);
            cstr_copy(pbuf, (isize)sizeof(pbuf), pf);
            cstr_copy(ebuf, (isize)sizeof(ebuf), el);
            emit_ring(&out, tbuf, pbuf, ebuf, cap);
            emitted++;
        } else if (str_eq(kind, STR("map"))) {
            Str tn = next_tok(&line);
            Str pf = next_tok(&line);
            Str kt = next_tok(&line);
            Str vt = next_tok(&line);
            Str kk = next_tok(&line);
            if (tn.len == 0 || pf.len == 0 || kt.len == 0 || vt.len == 0 || kk.len == 0) {
                nob_die("%s:%d: expected: map <TypeName> <fn_prefix> <KeyType> <ValType> <i64|u64|str>",
                        in_path, line_no);
            }
            char tbuf[128], pbuf[128], kbuf[128], vbuf[128], kkbuf[32];
            cstr_copy(tbuf, (isize)sizeof(tbuf), tn);
            cstr_copy(pbuf, (isize)sizeof(pbuf), pf);
            cstr_copy(kbuf, (isize)sizeof(kbuf), kt);
            cstr_copy(vbuf, (isize)sizeof(vbuf), vt);
            cstr_copy(kkbuf, (isize)sizeof(kkbuf), kk);
            emit_map(&out, tbuf, pbuf, kbuf, vbuf, kkbuf);
            emitted++;
        } else {
            nob_die("%s:%d: unknown directive '%.*s'", in_path, line_no, (i32)kind.len, kind.cdata);
        }
    }

    // Ensure parent directory exists
    const char *slash = cstr_find_last_char(out_path, '/');
    if (slash) {
        char dir[512];
        cstr_copy(dir, (isize)sizeof(dir), str_make(out_path, (isize)(slash - out_path)));
        nob_mkdir_p(dir);
    }

    // Only write if content changed (avoids unnecessary downstream recompiles)
    isize old_len = 0;
    char *old = nob_read_file(out_path, &old_len);
    b32 same = old && old_len == out.len && mem_eq(old, out.buf, (usize)out.len);
    os_mem_free(old);
    if (!same) {
        if (!nob_write_file(out_path, out.buf, out.len)) {
            nob_die("failed to write %s", out_path);
        }
        nob_print("[GEN] %s (%d containers, %lld bytes)\n", out_path, emitted, (i64)out.len);
    }

    os_mem_free(out.buf);
    os_mem_free(src);
    return 0;
}
