#pragma once

/*
 * app/note_sym_scan.h — Shared Code Symbol & Document Heading Line Matchers (Pure C11).
 *
 * Included by app/note_quick_open.h (via app/note_popovers.c) and
 * app/note_word_outline.h (via app/note_views.c).
 * Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe.
 */

enum {
    NSYM_MAX_HEAD_LVL  = 6,
    NSYM_MAX_HEAD_IND  = 3,
    NSYM_TEX_LVL_CHAP  = 1,
    NSYM_TEX_LVL_SEC   = 2,
    NSYM_TEX_LVL_SUB   = 3,
    NSYM_TEX_LVL_SSUB  = 4,
    NSYM_FENCE_MIN_LEN = 3,
    NSYM_FENCE_IND_MAX = 3,
};

static inline b32 note_sym_match_code_line(Str line, b32 strip_open_brace,
                                           Str *out_label, const char **out_kind, u8 *out_lvl) {
    isize ind = 0;
    while (ind < line.len && (line.data[ind] == ' ' || line.data[ind] == '\t')) ind++;
    if (ind >= line.len) return 0;
    Str t = str_trim(str_slice(line, ind, line.len));
    if (t.len <= 0) return 0;
    if (str_starts_with(t, STR("//")) || str_starts_with(t, STR("/*")) ||
        t.data[0] == '*' || t.data[0] == '#') {
        return 0;
    }

    static const char *const kTypeKw[] = {
        "struct ", "class ", "interface ", "trait ", "enum ", "impl ", "typedef struct",
    };
    for (usize i = 0; i < countof(kTypeKw); ++i) {
        if (str_starts_with(t, str_from_cstr(kTypeKw[i]))) {
            Str lbl = t;
            if (strip_open_brace && lbl.len > 1 && lbl.data[lbl.len - 1] == '{') {
                lbl = str_trim(str_slice(lbl, 0, lbl.len - 1));
            }
            *out_label = lbl;
            if (out_kind) *out_kind = "type";
            *out_lvl = (ind > 0) ? 2u : 1u;
            return 1;
        }
    }

    static const char *const kFnKw[] = {
        "def ", "async def ", "fn ", "pub fn ", "pub(crate) fn ", "async fn ",
        "func ", "function ", "export function ", "export async function ",
        "async function ", "proc ",
    };
    for (usize i = 0; i < countof(kFnKw); ++i) {
        if (str_starts_with(t, str_from_cstr(kFnKw[i]))) {
            Str lbl = t;
            if (strip_open_brace && lbl.len > 1 && lbl.data[lbl.len - 1] == '{') {
                lbl = str_trim(str_slice(lbl, 0, lbl.len - 1));
            }
            *out_label = lbl;
            if (out_kind) *out_kind = "fn";
            *out_lvl = (ind > 0) ? 2u : 1u;
            return 1;
        }
    }

    /* Odin declarations: `name :: proc` / `name :: struct` */
    isize odin_sep = str_find(t, STR("::"));
    if (odin_sep > 0 && ind == 0) {
        Str rhs = str_trim(str_slice(t, odin_sep + 2, t.len));
        if (str_starts_with(rhs, STR("proc")) || str_starts_with(rhs, STR("struct")) ||
            str_starts_with(rhs, STR("enum")) || str_starts_with(rhs, STR("union"))) {
            b32 is_proc = str_starts_with(rhs, STR("proc"));
            *out_label = str_trim(str_slice(t, 0, odin_sep));
            if (out_kind) *out_kind = is_proc ? "fn" : "type";
            *out_lvl = is_proc ? 2u : 1u;
            return 1;
        }
    }

    /* C/C++ top-level typed or static function signatures ending in `{` or `)` */
    if (ind == 0 && (str_starts_with(t, STR("static ")) || str_find(t, STR("(")) > 0)) {
        isize lp = str_find(t, STR("("));
        if (lp > 0 && !str_starts_with(t, STR("if ")) && !str_starts_with(t, STR("if(")) &&
            !str_starts_with(t, STR("for ")) && !str_starts_with(t, STR("for(")) &&
            !str_starts_with(t, STR("while ")) && !str_starts_with(t, STR("while(")) &&
            !str_starts_with(t, STR("switch ")) && !str_starts_with(t, STR("return ")) &&
            !str_starts_with(t, STR("else")) &&
            (t.data[t.len - 1] == '{' || t.data[t.len - 1] == ')')) {
            Str sig = str_trim(str_slice(t, 0, lp));
            isize sp = sig.len;
            while (sp > 0 && sig.data[sp - 1] != ' ' && sig.data[sp - 1] != '\t' &&
                   sig.data[sp - 1] != '*') {
                sp--;
            }
            Str name = str_slice(sig, sp, sig.len);
            if (name.len > 0 && (ascii_is_alpha(name.data[0]) || name.data[0] == '_')) {
                *out_label = name;
                if (out_kind) *out_kind = "fn";
                *out_lvl = 1u;
                return 1;
            }
        }
    }
    return 0;
}

static inline b32 note_sym_match_latex_line(Str line, Str *out_title,
                                            const char **out_kind, u8 *out_lvl) {
    static const struct { const char *cmd; const char *kind; u8 lvl; } kTex[] = {
        { "\\chapter",       "ch",   (u8)NSYM_TEX_LVL_CHAP },
        { "\\subsubsection", "sub3", (u8)NSYM_TEX_LVL_SSUB },
        { "\\subsection",    "sub",  (u8)NSYM_TEX_LVL_SUB  },
        { "\\section",       "sec",  (u8)NSYM_TEX_LVL_SEC  },
    };
    Str t = str_trim(line);
    if (t.len <= 0 || t.data[0] == '%') return 0;
    for (usize i = 0; i < countof(kTex); ++i) {
        Str cmd = str_from_cstr(kTex[i].cmd);
        if (!str_starts_with(t, cmd)) continue;
        isize p = cmd.len;
        if (p < t.len && t.data[p] == '*') p++;
        while (p < t.len && (t.data[p] == ' ' || t.data[p] == '\t')) p++;
        if (p < t.len && t.data[p] == '[') {
            while (p < t.len && t.data[p] != ']') p++;
            if (p < t.len) p++;
            while (p < t.len && (t.data[p] == ' ' || t.data[p] == '\t')) p++;
        }
        if (p >= t.len || t.data[p] != '{') continue;
        isize s = p + 1;
        isize e = s;
        i32 depth = 1;
        while (e < t.len && depth > 0) {
            if (t.data[e] == '{') depth++;
            else if (t.data[e] == '}') {
                depth--;
                if (depth == 0) break;
            }
            e++;
        }
        if (e > s) {
            *out_title = str_trim(str_slice(t, s, e));
            if (out_kind) *out_kind = kTex[i].kind;
            *out_lvl = kTex[i].lvl;
            return (out_title->len > 0) ? 1 : 0;
        }
    }
    return 0;
}

static inline b32 note_sym_match_atx_heading(Str line, Str *out_title, u8 *out_lvl) {
    isize p = 0;
    while (p < line.len && p < NSYM_MAX_HEAD_IND && line.data[p] == ' ') p++;
    if (p >= line.len || line.data[p] != '#') return 0;
    isize hp = p;
    while (hp < line.len && line.data[hp] == '#' && hp - p < NSYM_MAX_HEAD_LVL) hp++;
    i32 lvl = (i32)(hp - p);
    if (lvl <= 0 || hp >= line.len || (line.data[hp] != ' ' && line.data[hp] != '\t')) return 0;
    Str title = str_trim(str_slice(line, hp, line.len));
    while (title.len > 0 && title.data[title.len - 1] == '#') title.len--;
    title = str_trim(title);
    if (title.len <= 0) return 0;
    *out_title = title;
    *out_lvl = (u8)lvl;
    return 1;
}

static inline b32 note_sym_match_prefix_heading(Str line, u8 marker, Str *out_title, u8 *out_lvl) {
    if (line.len < 2 || line.data[0] != marker) return 0;
    isize hp = 0;
    while (hp < line.len && line.data[hp] == marker && hp < NSYM_MAX_HEAD_LVL) hp++;
    if (hp <= 0 || hp >= line.len || (line.data[hp] != ' ' && line.data[hp] != '\t')) return 0;
    Str title = str_trim(str_slice(line, hp, line.len));
    if (title.len <= 0) return 0;
    *out_title = title;
    *out_lvl = (u8)hp;
    return 1;
}

static inline b32 note_sym_md_fence_toggle(Str line, b32 *io_in_fence, u8 *io_ch, i32 *io_len) {
    isize p = 0;
    while (p < line.len && p < NSYM_FENCE_IND_MAX && line.data[p] == ' ') p++;
    if (p >= line.len) return 0;
    u8 ch = line.data[p];
    if (ch != '`' && ch != '~') return 0;
    isize run = 0;
    while (p + run < line.len && line.data[p + run] == ch) run++;
    if (run < NSYM_FENCE_MIN_LEN) return 0;
    if (!*io_in_fence) {
        *io_in_fence = 1;
        *io_ch = ch;
        *io_len = (i32)run;
        return 1;
    }
    if (ch == *io_ch && (i32)run >= *io_len) {
        Str rest = str_trim(str_slice(line, p + run, line.len));
        if (rest.len == 0) {
            *io_in_fence = 0;
            *io_ch = 0u;
            *io_len = 0;
            return 1;
        }
    }
    return 0;
}
