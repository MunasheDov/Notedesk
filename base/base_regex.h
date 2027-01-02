#pragma once

/*
 * Pure-C11 Linear-Time Regular Expression Engine (Thompson / PikeVM NFA).
 * Zero libc/POSIX, zero recursion, -Wstack-usage=4096 safe, guaranteed O(N * M) time.
 * Supports: literals, UTF-8, escapes (\d\D\w\W\s\S\t\n\r\f\v\. etc.), '.',
 * char classes [...]/[^...], greedy & lazy quantifiers (* + ? *? +? ??),
 * capturing (...) & non-capturing (?:...) groups, alternation |, anchors ^ $ \b \B.
 */

#include "base_str.h"

enum {
    BASE_REGEX_MAX_CAPS    = 10,
    BASE_REGEX_MAX_SLOTS   = BASE_REGEX_MAX_CAPS * 2,
    BASE_REGEX_MAX_INSTS   = 4096,
    BASE_REGEX_MAX_DEPTH   = 64,
    BASE_REGEX_MAX_CLASSES = 256,
    BASE_REGEX_INIT_CAP    = 64,
    BASE_REGEX_GROW        = 2,
    BASE_REGEX_ASCII_WORDS = 4,
    BASE_REGEX_WORD_SHIFT  = 5,
    BASE_REGEX_WORD_MASK   = 31,
    BASE_REGEX_ASCII_LIMIT = 128,
    BASE_REGEX_STACK_PAD   = 4,
};

typedef struct {
    isize start;
    isize end;
} BaseRegexSpan;

enum {
    RE_OP_CHAR    = 0,
    RE_OP_ANY     = 1,
    RE_OP_CLASS   = 2,
    RE_OP_BUILTIN = 3,
    RE_OP_ANCHOR  = 4,
    RE_OP_SPLIT   = 5,
    RE_OP_JMP     = 6,
    RE_OP_SAVE    = 7,
    RE_OP_MATCH   = 8,
};

enum {
    RE_CLS_D      = 0,
    RE_CLS_NOT_D  = 1,
    RE_CLS_W      = 2,
    RE_CLS_NOT_W  = 3,
    RE_CLS_S      = 4,
    RE_CLS_NOT_S  = 5,
    RE_ANC_BOL    = 0,
    RE_ANC_EOL    = 1,
    RE_ANC_WB     = 2,
    RE_ANC_NOT_WB = 3,
};

typedef struct {
    u8  op;
    u8  sub;
    u16 arg;
    u32 cp;
    i32 x;
    i32 y;
} BaseRegexInst;

typedef struct {
    u32 lo;
    u32 hi;
} BaseRegexRange;

typedef struct {
    u32 ascii[BASE_REGEX_ASCII_WORDS];
    u16 range_off;
    u16 range_len;
    u8  negated;
} BaseRegexClass;

typedef struct {
    BaseRegexInst  *prog;
    i32             prog_len;
    i32             prog_cap;
    BaseRegexClass *classes;
    i32             class_len;
    i32             class_cap;
    BaseRegexRange *ranges;
    i32             range_len;
    i32             range_cap;
    i32             cap_count;
    b32             case_insensitive;
} BaseRegex;

typedef struct {
    i32 full_start;
    i32 alt_start;
    i32 last_atom;
    i32 patch_head;
    i32 cap_idx;
} ReGroupFrame;

typedef struct {
    i32   pc;
    isize caps[BASE_REGEX_MAX_SLOTS];
} ReThread;

static inline void base_regex_free(BaseRegex *re) {
    if (!re) return;
    os_mem_free(re->prog);
    os_mem_free(re->classes);
    os_mem_free(re->ranges);
    mem_zero(re, sizeof(*re));
}

static inline void re_set_err(char *err_out, isize err_cap, const char *msg) {
    if (err_out && err_cap > 0) cstr_copy_cstr(err_out, err_cap, msg);
}

static inline b32 re_is_word_cp(u32 cp) {
    return (cp < BASE_REGEX_ASCII_LIMIT && (ascii_is_alnum((u8)cp) || cp == '_')) ? 1 : 0;
}

static inline b32 re_match_builtin(u8 sub, u32 cp) {
    b32 ascii = (cp < BASE_REGEX_ASCII_LIMIT);
    switch (sub) {
    case RE_CLS_D:     return ascii && ascii_is_digit((u8)cp);
    case RE_CLS_NOT_D: return !(ascii && ascii_is_digit((u8)cp));
    case RE_CLS_W:     return re_is_word_cp(cp);
    case RE_CLS_NOT_W: return !re_is_word_cp(cp);
    case RE_CLS_S:     return ascii && ascii_is_space((u8)cp);
    case RE_CLS_NOT_S: return !(ascii && ascii_is_space((u8)cp));
    default:           return 0;
    }
}

static inline b32 re_grow_array(void **ptr, i32 *cap, i32 len, i32 max_cap, usize elem_sz) {
    if (len >= max_cap) return 0;
    if (len < *cap) return 1;
    i32 ncap = (*cap > 0) ? (*cap * BASE_REGEX_GROW) : BASE_REGEX_INIT_CAP;
    if (ncap > max_cap) ncap = max_cap;
    void *np = os_mem_realloc(*ptr, (usize)ncap * elem_sz);
    if (!np) return 0;
    *ptr = np;
    *cap = ncap;
    return 1;
}

static inline b32 re_push_inst(BaseRegex *re, BaseRegexInst ins) {
    if (!re_grow_array((void **)&re->prog, &re->prog_cap, re->prog_len,
                       BASE_REGEX_MAX_INSTS, sizeof(BaseRegexInst))) return 0;
    re->prog[re->prog_len++] = ins;
    return 1;
}

static inline b32 re_insert_inst(BaseRegex *re, i32 pos, BaseRegexInst ins) {
    if (pos < 0 || pos > re->prog_len) return 0;
    BaseRegexInst z = {0};
    if (!re_push_inst(re, z)) return 0;
    i32 moved = re->prog_len - 1 - pos;
    if (moved > 0) mem_move(re->prog + pos + 1, re->prog + pos, (usize)moved * sizeof(BaseRegexInst));
    re->prog[pos] = ins;
    for (i32 k = pos + 1; k < re->prog_len; ++k) {
        if (re->prog[k].op == RE_OP_JMP && re->prog[k].x >= pos) re->prog[k].x++;
        else if (re->prog[k].op == RE_OP_SPLIT) {
            if (re->prog[k].x >= pos) re->prog[k].x++;
            if (re->prog[k].y >= pos) re->prog[k].y++;
        }
    }
    return 1;
}

static inline b32 re_push_range(BaseRegex *re, u32 lo, u32 hi) {
    if (!re_grow_array((void **)&re->ranges, &re->range_cap, re->range_len,
                       BASE_REGEX_MAX_INSTS, sizeof(BaseRegexRange))) return 0;
    re->ranges[re->range_len].lo = lo;
    re->ranges[re->range_len].hi = hi;
    re->range_len++;
    return 1;
}

static inline void re_class_bit(BaseRegexClass *cls, u32 c) {
    cls->ascii[c >> BASE_REGEX_WORD_SHIFT] |= (1u << (c & BASE_REGEX_WORD_MASK));
}

static inline b32 re_class_add_range(BaseRegex *re, BaseRegexClass *cls, u32 lo, u32 hi, b32 ci) {
    if (lo < BASE_REGEX_ASCII_LIMIT) {
        u32 a_hi = u32_min(hi, BASE_REGEX_ASCII_LIMIT - 1);
        for (u32 c = lo; c <= a_hi; ++c) {
            re_class_bit(cls, c);
            if (ci) {
                re_class_bit(cls, (u32)ascii_lower((u8)c));
                re_class_bit(cls, (u32)ascii_upper((u8)c));
            }
        }
    }
    if (hi >= BASE_REGEX_ASCII_LIMIT) {
        if (!re_push_range(re, u32_max(lo, BASE_REGEX_ASCII_LIMIT), hi)) return 0;
        cls->range_len++;
    }
    return 1;
}

static inline b32 re_class_add_builtin(BaseRegex *re, BaseRegexClass *cls, u8 sub) {
    for (u32 c = 0; c < BASE_REGEX_ASCII_LIMIT; ++c) {
        if (re_match_builtin(sub, c)) re_class_bit(cls, c);
    }
    if (sub == RE_CLS_NOT_D || sub == RE_CLS_NOT_W || sub == RE_CLS_NOT_S) {
        if (!re_push_range(re, BASE_REGEX_ASCII_LIMIT, UTF8_MAX_CP)) return 0;
        cls->range_len++;
    }
    return 1;
}

static inline b32 re_esc_out(u8 *ok, u8 *os, u8 k, u8 s) {
    *ok = k;
    *os = s;
    return 1;
}

static inline b32 re_parse_escape(const u8 **pp, const u8 *end, b32 in_class,
                                  u8 *out_kind, u8 *out_sub, u32 *out_cp) {
    *out_kind = RE_OP_CHAR;
    *out_sub = 0;
    *out_cp = 0;
    if (*pp >= end) return 0;
    u32 cp = utf8_next(pp, end);
    if (cp == 'd') return re_esc_out(out_kind, out_sub, RE_OP_BUILTIN, RE_CLS_D);
    if (cp == 'D') return re_esc_out(out_kind, out_sub, RE_OP_BUILTIN, RE_CLS_NOT_D);
    if (cp == 'w') return re_esc_out(out_kind, out_sub, RE_OP_BUILTIN, RE_CLS_W);
    if (cp == 'W') return re_esc_out(out_kind, out_sub, RE_OP_BUILTIN, RE_CLS_NOT_W);
    if (cp == 's') return re_esc_out(out_kind, out_sub, RE_OP_BUILTIN, RE_CLS_S);
    if (cp == 'S') return re_esc_out(out_kind, out_sub, RE_OP_BUILTIN, RE_CLS_NOT_S);
    if (!in_class && cp == 'b') return re_esc_out(out_kind, out_sub, RE_OP_ANCHOR, RE_ANC_WB);
    if (!in_class && cp == 'B') return re_esc_out(out_kind, out_sub, RE_OP_ANCHOR, RE_ANC_NOT_WB);
    if (cp == 't') cp = '\t';
    else if (cp == 'n') cp = '\n';
    else if (cp == 'r') cp = '\r';
    else if (cp == 'f') cp = '\f';
    else if (cp == 'v') cp = '\v';
    *out_cp = cp;
    return 1;
}

static inline b32 re_class_next_atom(const u8 **pp, const u8 *end,
                                     u8 *out_kind, u8 *out_sub, u32 *out_cp) {
    *out_kind = RE_OP_CHAR;
    *out_sub = 0;
    *out_cp = 0;
    if (*pp >= end) return 0;
    if (**pp == '\\') {
        (*pp)++;
        return re_parse_escape(pp, end, 1, out_kind, out_sub, out_cp);
    }
    *out_cp = utf8_next(pp, end);
    return 1;
}

static inline b32 re_parse_class(BaseRegex *re, const u8 **pp, const u8 *end,
                                 u16 *out_idx, char *err_out, isize err_cap) {
    if (re->class_len >= BASE_REGEX_MAX_CLASSES) {
        re_set_err(err_out, err_cap, "too many character classes");
        return 0;
    }
    BaseRegexClass cls;
    mem_zero(&cls, sizeof(cls));
    cls.range_off = (u16)re->range_len;
    const u8 *p = *pp;
    if (p < end && *p == '^') {
        cls.negated = 1;
        p++;
    }
    b32 first = 1;
    while (p < end && (*p != ']' || first)) {
        first = 0;
        u8 k1 = 0;
        u8 sub1 = 0;
        u32 c1 = 0;
        if (!re_class_next_atom(&p, end, &k1, &sub1, &c1)) {
            re_set_err(err_out, err_cap, "trailing backslash in class");
            return 0;
        }
        if (k1 == RE_OP_BUILTIN) {
            if (!re_class_add_builtin(re, &cls, sub1)) {
                re_set_err(err_out, err_cap, "pattern too complex");
                return 0;
            }
            continue;
        }
        u32 c2 = c1;
        if (p + 1 < end && *p == '-' && p[1] != ']') {
            p++;
            u8 k2 = 0;
            u8 sub2 = 0;
            if (!re_class_next_atom(&p, end, &k2, &sub2, &c2) || k2 == RE_OP_BUILTIN || c2 < c1) {
                re_set_err(err_out, err_cap, "invalid character range");
                return 0;
            }
        }
        if (!re_class_add_range(re, &cls, c1, c2, re->case_insensitive)) {
            re_set_err(err_out, err_cap, "pattern too complex");
            return 0;
        }
    }
    if (p >= end || *p != ']') {
        re_set_err(err_out, err_cap, "unclosed character class");
        return 0;
    }
    p++;
    if (!re_grow_array((void **)&re->classes, &re->class_cap, re->class_len,
                       BASE_REGEX_MAX_CLASSES, sizeof(BaseRegexClass))) {
        re_set_err(err_out, err_cap, "too many character classes");
        return 0;
    }
    *out_idx = (u16)re->class_len;
    re->classes[re->class_len++] = cls;
    *pp = p;
    return 1;
}

static inline void re_patch_jmps(BaseRegex *re, i32 head, i32 target) {
    for (i32 cur = head; cur >= 0 && cur < re->prog_len;) {
        i32 next = re->prog[cur].x;
        re->prog[cur].x = target;
        cur = next;
    }
}

enum { RE_ATOM_EMPTY = -2 };

static inline b32 re_apply_quant(BaseRegex *re, i32 atom_start, u8 qch, b32 lazy,
                                 char *err_out, isize err_cap) {
    if (atom_start == RE_ATOM_EMPTY) return 1;
    if (atom_start < 0 || atom_start >= re->prog_len) {
        re_set_err(err_out, err_cap, "nothing to repeat");
        return 0;
    }
    i32 e = re->prog_len;
    if (qch == '+') {
        BaseRegexInst sp = { RE_OP_SPLIT, 0, 0, 0, lazy ? (e + 1) : atom_start, lazy ? atom_start : (e + 1) };
        if (re_push_inst(re, sp)) return 1;
        re_set_err(err_out, err_cap, "pattern too complex");
        return 0;
    }
    i32 after = (qch == '*') ? (e + 2) : (e + 1);
    BaseRegexInst sp = { RE_OP_SPLIT, 0, 0, 0, lazy ? after : (atom_start + 1), lazy ? (atom_start + 1) : after };
    if (!re_insert_inst(re, atom_start, sp)) {
        re_set_err(err_out, err_cap, "pattern too complex");
        return 0;
    }
    if (qch == '*') {
        BaseRegexInst jp = { RE_OP_JMP, 0, 0, 0, atom_start, 0 };
        if (!re_push_inst(re, jp)) {
            re_set_err(err_out, err_cap, "pattern too complex");
            return 0;
        }
    }
    return 1;
}

static inline b32 base_regex_compile(BaseRegex *re, Str pattern, b32 case_insensitive,
                                     char *err_out, isize err_cap) {
    if (err_out && err_cap > 0) err_out[0] = 0;
    if (!re) return 0;
    mem_zero(re, sizeof(*re));
    re->case_insensitive = case_insensitive ? 1 : 0;
    re->cap_count = 1;

    ArenaTemp scr = scratch_begin(0, 0);
    ReGroupFrame *frames = arena_push_raw(scr.arena, ReGroupFrame, BASE_REGEX_MAX_DEPTH + 1);
    i32 depth = 0;

    BaseRegexInst s0 = { RE_OP_SAVE, 0, 0, 0, 0, 0 };
    if (!re_push_inst(re, s0)) goto fail_complex;
    frames[0] = (ReGroupFrame){ 0, re->prog_len, IDX_NONE, IDX_NONE, IDX_NONE };

    const u8 *p = pattern.data;
    const u8 *end = (pattern.data && pattern.len > 0) ? (pattern.data + pattern.len) : pattern.data;
    while (p < end) {
        u8 ch = *p;
        ReGroupFrame *fr = &frames[depth];
        if (ch == '(') {
            if (depth >= BASE_REGEX_MAX_DEPTH) {
                re_set_err(err_out, err_cap, "too many nested groups");
                goto fail;
            }
            p++;
            b32 non_cap = 0;
            if (p < end && *p == '?') {
                if (p + 1 < end && p[1] == ':') {
                    non_cap = 1;
                    p += 2;
                } else {
                    re_set_err(err_out, err_cap, "unsupported group syntax");
                    goto fail;
                }
            }
            i32 full_s = re->prog_len;
            i32 cap_i = IDX_NONE;
            if (!non_cap && re->cap_count < BASE_REGEX_MAX_CAPS) {
                cap_i = re->cap_count++;
                BaseRegexInst sv = { RE_OP_SAVE, 0, (u16)(cap_i * 2), 0, 0, 0 };
                if (!re_push_inst(re, sv)) goto fail_complex;
            }
            frames[++depth] = (ReGroupFrame){ full_s, re->prog_len, IDX_NONE, IDX_NONE, cap_i };
        } else if (ch == ')') {
            if (depth <= 0) {
                re_set_err(err_out, err_cap, "unmatched closing parenthesis");
                goto fail;
            }
            p++;
            re_patch_jmps(re, fr->patch_head, re->prog_len);
            if (fr->cap_idx >= 0) {
                BaseRegexInst sv = { RE_OP_SAVE, 0, (u16)(fr->cap_idx * 2 + 1), 0, 0, 0 };
                if (!re_push_inst(re, sv)) goto fail_complex;
            }
            i32 g_start = (re->prog_len == fr->full_start) ? RE_ATOM_EMPTY : fr->full_start;
            frames[--depth].last_atom = g_start;
        } else if (ch == '|') {
            p++;
            i32 as = fr->alt_start;
            BaseRegexInst sp = { RE_OP_SPLIT, 0, 0, 0, as + 1, 0 };
            if (!re_insert_inst(re, as, sp)) goto fail_complex;
            i32 jmp_pc = re->prog_len;
            BaseRegexInst jp = { RE_OP_JMP, 0, 0, 0, fr->patch_head, 0 };
            if (!re_push_inst(re, jp)) goto fail_complex;
            fr->patch_head = jmp_pc;
            re->prog[as].y = re->prog_len;
            fr->alt_start = re->prog_len;
            fr->last_atom = IDX_NONE;
        } else if (ch == '*' || ch == '+' || ch == '?') {
            p++;
            b32 lazy = (p < end && *p == '?') ? 1 : 0;
            if (lazy) p++;
            if (!re_apply_quant(re, fr->last_atom, ch, lazy, err_out, err_cap)) goto fail;
            fr->last_atom = IDX_NONE;
        } else if (ch == '^' || ch == '$') {
            p++;
            fr->last_atom = IDX_NONE;
            BaseRegexInst an = { RE_OP_ANCHOR, (ch == '^') ? RE_ANC_BOL : RE_ANC_EOL, 0, 0, 0, 0 };
            if (!re_push_inst(re, an)) goto fail_complex;
        } else if (ch == '.') {
            p++;
            fr->last_atom = re->prog_len;
            BaseRegexInst any = { RE_OP_ANY, 0, 0, 0, 0, 0 };
            if (!re_push_inst(re, any)) goto fail_complex;
        } else if (ch == '[') {
            p++;
            u16 cidx = 0;
            if (!re_parse_class(re, &p, end, &cidx, err_out, err_cap)) goto fail;
            fr->last_atom = re->prog_len;
            BaseRegexInst ci = { RE_OP_CLASS, 0, cidx, 0, 0, 0 };
            if (!re_push_inst(re, ci)) goto fail_complex;
        } else if (ch == '\\') {
            p++;
            u8 kind = 0;
            u8 sub = 0;
            u32 cp = 0;
            if (!re_parse_escape(&p, end, 0, &kind, &sub, &cp)) {
                re_set_err(err_out, err_cap, "trailing backslash");
                goto fail;
            }
            fr->last_atom = (kind == RE_OP_ANCHOR) ? IDX_NONE : re->prog_len;
            BaseRegexInst ins = { kind, sub, 0, cp, 0, 0 };
            if (!re_push_inst(re, ins)) goto fail_complex;
        } else {
            u32 cp = utf8_next(&p, end);
            fr->last_atom = re->prog_len;
            BaseRegexInst ch_i = { RE_OP_CHAR, 0, 0, cp, 0, 0 };
            if (!re_push_inst(re, ch_i)) goto fail_complex;
        }
    }

    if (depth != 0) {
        re_set_err(err_out, err_cap, "unclosed group");
        goto fail;
    }
    re_patch_jmps(re, frames[0].patch_head, re->prog_len);
    BaseRegexInst s1 = { RE_OP_SAVE, 0, 1, 0, 0, 0 };
    BaseRegexInst mt = { RE_OP_MATCH, 0, 0, 0, 0, 0 };
    if (!re_push_inst(re, s1) || !re_push_inst(re, mt)) goto fail_complex;
    scratch_end(scr);
    return 1;

fail_complex:
    re_set_err(err_out, err_cap, "pattern too complex");
fail:
    scratch_end(scr);
    base_regex_free(re);
    return 0;
}

static inline b32 re_anchor_holds(u8 sub, Str text, isize pos, b32 at_line_start, b32 at_line_end) {
    if (sub == RE_ANC_BOL) {
        return ((pos == 0 && at_line_start) || (pos > 0 && text.data[pos - 1] == '\n')) ? 1 : 0;
    }
    if (sub == RE_ANC_EOL) {
        if (pos == text.len && at_line_end) return 1;
        if (pos < text.len && text.data[pos] == '\n') return 1;
        return (pos + 1 < text.len && text.data[pos] == '\r' && text.data[pos + 1] == '\n') ? 1 : 0;
    }
    b32 prev_w = (pos > 0) ? re_is_word_cp((u32)text.data[pos - 1]) : 0;
    b32 next_w = (pos < text.len) ? re_is_word_cp((u32)text.data[pos]) : 0;
    return (sub == RE_ANC_WB) ? (prev_w != next_w) : (prev_w == next_w);
}

static inline b32 re_match_class(const BaseRegex *re, const BaseRegexClass *cls, u32 cp) {
    b32 hit = 0;
    if (cp < BASE_REGEX_ASCII_LIMIT) {
        hit = ((cls->ascii[cp >> BASE_REGEX_WORD_SHIFT] >> (cp & BASE_REGEX_WORD_MASK)) & 1u) != 0u;
    } else {
        i32 end = (i32)cls->range_off + (i32)cls->range_len;
        for (i32 i = (i32)cls->range_off; i < end; ++i) {
            if (cp >= re->ranges[i].lo && cp <= re->ranges[i].hi) {
                hit = 1;
                break;
            }
        }
    }
    return cls->negated ? !hit : hit;
}

static inline b32 re_inst_matches(const BaseRegex *re, const BaseRegexInst *ins, u32 cp) {
    if (ins->op == RE_OP_CHAR) {
        if (re->case_insensitive && ins->cp < BASE_REGEX_ASCII_LIMIT && cp < BASE_REGEX_ASCII_LIMIT) {
            return ascii_lower((u8)cp) == ascii_lower((u8)ins->cp);
        }
        return cp == ins->cp;
    }
    if (ins->op == RE_OP_ANY) return cp != '\n';
    if (ins->op == RE_OP_CLASS) return re_match_class(re, &re->classes[ins->arg], cp);
    if (ins->op == RE_OP_BUILTIN) return re_match_builtin(ins->sub, cp);
    return 0;
}

static inline void re_add_thread(const BaseRegex *re, ReThread *list, i32 *io_len,
                                 ReThread *stack, i32 stack_cap, u32 *visited, u32 gen,
                                 i32 start_pc, const isize *caps, Str text, isize pos,
                                 b32 at_line_start, b32 at_line_end) {
    i32 sp = 0;
    stack[sp].pc = start_pc;
    mem_copy(stack[sp].caps, caps, sizeof(stack[sp].caps));
    sp++;

    while (sp > 0) {
        ReThread cur = stack[--sp];
        i32 pc = cur.pc;
        if (pc < 0 || pc >= re->prog_len || visited[pc] == gen) continue;
        visited[pc] = gen;
        const BaseRegexInst *ins = &re->prog[pc];
        if (ins->op == RE_OP_JMP) {
            if (sp < stack_cap) {
                cur.pc = ins->x;
                stack[sp++] = cur;
            }
        } else if (ins->op == RE_OP_SPLIT) {
            if (sp < stack_cap) {
                ReThread b2 = cur;
                b2.pc = ins->y;
                stack[sp++] = b2;
            }
            if (sp < stack_cap) {
                cur.pc = ins->x;
                stack[sp++] = cur;
            }
        } else if (ins->op == RE_OP_SAVE) {
            if (ins->arg < BASE_REGEX_MAX_SLOTS) cur.caps[ins->arg] = pos;
            if (sp < stack_cap) {
                cur.pc = pc + 1;
                stack[sp++] = cur;
            }
        } else if (ins->op == RE_OP_ANCHOR) {
            if (re_anchor_holds(ins->sub, text, pos, at_line_start, at_line_end) && sp < stack_cap) {
                cur.pc = pc + 1;
                stack[sp++] = cur;
            }
        } else if (*io_len < re->prog_len) {
            list[(*io_len)++] = cur;
        }
    }
}

static inline isize re_step_utf8(Str text, isize pos, u32 *out_cp) {
    if (pos >= text.len) {
        *out_cp = 0;
        return text.len;
    }
    if (text.data[pos] < UTF8_ASCII_LIMIT) {
        *out_cp = (u32)text.data[pos];
        return pos + 1;
    }
    const u8 *p = text.data + pos;
    *out_cp = utf8_next(&p, text.data + text.len);
    return (isize)(p - text.data);
}

static inline u32 re_next_gen(u32 *io_gen, u32 *visited, i32 n_inst) {
    if (*io_gen == 0u) {
        mem_zero(visited, (usize)n_inst * sizeof(u32));
        *io_gen = 1u;
    }
    return (*io_gen)++;
}

static inline b32 base_regex_find(const BaseRegex *re, Str text, isize from_off,
                                  b32 at_line_start, b32 at_line_end,
                                  BaseRegexSpan *out_caps, i32 *out_cap_count) {
    if (!re || !re->prog || re->prog_len <= 0) return 0;
    if (text.len < 0 || (text.len > 0 && !text.data)) return 0;
    if (from_off < 0) from_off = 0;
    if (from_off > text.len) return 0;

    ArenaTemp scr = scratch_begin(0, 0);
    i32 n_inst = re->prog_len;
    i32 stack_cap = n_inst * BASE_REGEX_GROW + BASE_REGEX_STACK_PAD;
    ReThread *clist = arena_push_raw(scr.arena, ReThread, n_inst);
    ReThread *nlist = arena_push_raw(scr.arena, ReThread, n_inst);
    ReThread *stack = arena_push_raw(scr.arena, ReThread, stack_cap);
    u32 *visited = arena_push(scr.arena, u32, n_inst);

    isize init_caps[BASE_REGEX_MAX_SLOTS];
    isize best_caps[BASE_REGEX_MAX_SLOTS];
    for (i32 i = 0; i < BASE_REGEX_MAX_SLOTS; ++i) {
        init_caps[i] = IDX_NONE;
        best_caps[i] = IDX_NONE;
    }

    i32 clen = 0;
    u32 gen = 1u;
    u32 cur_gen = gen++;
    b32 matched = 0;
    isize pos = from_off;

    for (;;) {
        if (!matched) {
            re_add_thread(re, clist, &clen, stack, stack_cap, visited, cur_gen,
                          0, init_caps, text, pos, at_line_start, at_line_end);
        }
        if (clen == 0) {
            if (matched || pos >= text.len) break;
            u32 skip_cp = 0;
            pos = re_step_utf8(text, pos, &skip_cp);
            cur_gen = re_next_gen(&gen, visited, n_inst);
            continue;
        }
        i32 nlen = 0;
        u32 next_gen = re_next_gen(&gen, visited, n_inst);
        u32 cp = 0;
        isize next_pos = (pos < text.len) ? re_step_utf8(text, pos, &cp) : text.len;
        for (i32 i = 0; i < clen; ++i) {
            const BaseRegexInst *ins = &re->prog[clist[i].pc];
            if (ins->op == RE_OP_MATCH) {
                mem_copy(best_caps, clist[i].caps, sizeof(best_caps));
                matched = 1;
                break;
            }
            if (pos < text.len &&
                !(ins->op == RE_OP_ANY && cp == '\r' && pos + 1 < text.len && text.data[pos + 1] == '\n') &&
                re_inst_matches(re, ins, cp)) {
                re_add_thread(re, nlist, &nlen, stack, stack_cap, visited, next_gen,
                              clist[i].pc + 1, clist[i].caps, text, next_pos,
                              at_line_start, at_line_end);
            }
        }
        ReThread *tmp = clist;
        clist = nlist;
        nlist = tmp;
        clen = nlen;
        cur_gen = next_gen;
        if (pos >= text.len || (matched && clen == 0)) break;
        pos = next_pos;
    }

    scratch_end(scr);
    if (!matched) return 0;

    i32 cnt = i32_clamp(1, re->cap_count, BASE_REGEX_MAX_CAPS);
    if (out_cap_count) *out_cap_count = cnt;
    if (out_caps) {
        for (i32 i = 0; i < cnt; ++i) {
            out_caps[i].start = best_caps[i * 2];
            out_caps[i].end = best_caps[i * 2 + 1];
        }
    }
    return 1;
}

static inline isize re_expand_cap(Str text, const BaseRegexSpan *caps, i32 cap_count,
                                  i32 idx, b32 has_out, StrBuf *sb) {
    if (!caps || idx < 0 || idx >= cap_count) return 0;
    if (caps[idx].start < 0 || caps[idx].end < caps[idx].start || caps[idx].end > text.len) return 0;
    Str cap_s = str_slice(text, caps[idx].start, caps[idx].end);
    if (has_out) sb_str(sb, cap_s);
    return cap_s.len;
}

static inline isize base_regex_expand_replace(Str repl, Str text, const BaseRegexSpan *caps,
                                              i32 cap_count, char *out, isize out_cap) {
    b32 has_out = (out != 0 && out_cap > 0);
    StrBuf sb = has_out ? sb_from_buf(out, out_cap) : (StrBuf){ 0, 0, 0 };
    isize total = 0;
    for (isize i = 0; i < repl.len; ++i) {
        u8 ch = repl.data[i];
        if (ch == '$' && i + 1 < repl.len) {
            u8 nx = repl.data[i + 1];
            if (nx == '$') {
                if (has_out) sb_char(&sb, '$');
                total++;
                i++;
                continue;
            }
            if (nx == '&' || (nx >= '0' && nx <= '9')) {
                i32 idx = (nx == '&') ? 0 : (i32)(nx - '0');
                total += re_expand_cap(text, caps, cap_count, idx, has_out, &sb);
                i++;
                continue;
            }
        }
        if (ch == '\\' && i + 1 < repl.len) {
            u8 nx = repl.data[i + 1];
            if (nx >= '1' && nx <= '9') {
                total += re_expand_cap(text, caps, cap_count, (i32)(nx - '0'), has_out, &sb);
                i++;
                continue;
            }
            if (nx == 'n' || nx == 't' || nx == 'r' || nx == '\\') {
                char rep = (nx == 'n') ? '\n' : ((nx == 't') ? '\t' : ((nx == 'r') ? '\r' : '\\'));
                if (has_out) sb_char(&sb, rep);
                total++;
                i++;
                continue;
            }
        }
        if (has_out) sb_char(&sb, (char)ch);
        total++;
    }
    return has_out ? sb.len : total;
}
