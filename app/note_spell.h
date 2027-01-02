#pragma once

/*
 * app/note_spell.h — Offline Compressed Dictionary Spell Checker (Pure C11).
 *
 * Features:
 *   - Lazy zero-cost startup: compressed English dictionary (~124 KB zlib, 73k+ words)
 *     is not decompressed or allocated until app->spell_check is enabled and a prose
 *     document is rendered or queried.
 *   - Loads built-in NDS1 front-coded English dictionary + local user/system wordlists:
 *     <config_dir>/dictionary.txt, <config_dir>/dicts/ (.txt, .dic), /usr/share/dict/words.
 *   - Smart prose filtering: skips 1-letter words, numbers/hex, ALL-CAPS acronyms,
 *     camelCase, snake_case, digit-bearing identifiers, URLs, paths, inline `code`,
 *     Markdown link URLs, contractions, and regular English inflections.
 *   - Fast edit-distance 1/2 suggestions preserving capitalization + right-click context
 *     preparation + visible-line 2px red sawtooth wavy underlines.
 *
 * Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe, kit scalar types only.
 */

#include "app/note_ui.h"
#include "app/note_v3_ext.h"
#include "base/base_inflate.h"

enum {
    NSP_DICT_MAGIC        = 0x3153444Eu, /* "NDS1" */
    NSP_DICT_HDR_BYTES    = 12,
    NSP_DICT_OFF_WORDS    = 4,
    NSP_DICT_OFF_STREAM   = 8,
    NSP_SET_INIT_CAP      = 131072,
    NSP_SET_MAX_CAP       = 1048576,
    NSP_LOAD_NUM          = 7,
    NSP_LOAD_DEN          = 10,
    NSP_MAX_LOCAL_DICTS   = 16,
    NSP_MAX_LOCAL_BYTES   = 2 * 1024 * 1024,
    NSP_DIR_SCAN_CAP      = 64,
    NSP_DECOMP_ARENA_KB   = 128,
    NSP_WAVE_Y_OFF        = 2,
    NSP_ALPHA_COUNT       = 26,
    NSP_ED2_TARGET_SUGS   = 3,
    NSP_LEV_MAX_DIST      = 2,
    NSP_SHIFT_8           = 8u,
    NSP_SHIFT_16          = 16u,
    NSP_SHIFT_24          = 24u,
    NSP_BYTE3_OFF         = 3,
    NSP_MIN_STEM_2        = 2,
    NSP_MIN_STEM_3        = 3,
    NSP_SFX_2             = 2,
    NSP_SFX_3             = 3,
    NSP_SFX_4             = 4,
    NSP_URL_PROTO_LEN     = 3,
    NSP_VOWEL_COUNT       = 6,
    NSP_MIN_LINE_WAVE_W   = 2,
    NSP_ASCII_EXT_START   = 0x80u,
    NSP_UTF8_3B_LEAD      = 0xE0u,
};

typedef struct {
    u64   *slots;
    u32    slot_cap;
    u32    slot_count;
    u8    *dict_raw;
    isize  dict_raw_len;
    u32    dict_words;
    isize  letter_off[NSP_ALPHA_COUNT + 1];
    u32    letter_idx[NSP_ALPHA_COUNT + 1];
    b32    loaded;
    b32    has_non_ascii_dict;
    u64    dict_gen;
} NoteSpellState;

/* ---- Open-Addressed 64-Bit Hash Set ---- */

static inline u32 nsp_rd_u32_le(const u8 *p) {
    return (u32)p[0] | ((u32)p[1] << NSP_SHIFT_8) |
           ((u32)p[2] << NSP_SHIFT_16) | ((u32)p[NSP_BYTE3_OFF] << NSP_SHIFT_24);
}

static inline u64 nsp_word_hash(const char *s, isize len) {
    u64 h = hash64_bytes(s, len);
    return (h == 0ull) ? 1ull : h;
}

static b32 nsp_set_grow(NoteSpellState *sp, u32 new_cap) {
    if (!sp || new_cap > (u32)NSP_SET_MAX_CAP) return 0;
    u64 *ns = (u64 *)os_mem_calloc((usize)new_cap, sizeof(u64));
    if (!ns) return 0;
    u32 nmask = new_cap - 1u;
    for (u32 i = 0u; i < sp->slot_cap; ++i) {
        u64 h = sp->slots[i];
        if (h == 0ull) continue;
        u32 idx = (u32)h & nmask;
        while (ns[idx] != 0ull) idx = (idx + 1u) & nmask;
        ns[idx] = h;
    }
    os_mem_free(sp->slots);
    sp->slots = ns;
    sp->slot_cap = new_cap;
    return 1;
}

static void nsp_set_insert_hash(NoteSpellState *sp, u64 h) {
    if (!sp || !sp->slots || sp->slot_cap == 0u || h == 0ull) return;
    if ((u64)(sp->slot_count + 1u) * (u64)NSP_LOAD_DEN >=
        (u64)sp->slot_cap * (u64)NSP_LOAD_NUM) {
        if (sp->slot_cap < (u32)NSP_SET_MAX_CAP) {
            (void)nsp_set_grow(sp, sp->slot_cap * 2u);
        }
    }
    if (sp->slot_count + 1u >= sp->slot_cap) return;
    u32 mask = sp->slot_cap - 1u;
    u32 idx = (u32)h & mask;
    for (u32 step = 0u; step < sp->slot_cap; ++step) {
        u64 cur = sp->slots[idx];
        if (cur == h) return;
        if (cur == 0ull) {
            sp->slots[idx] = h;
            sp->slot_count++;
            return;
        }
        idx = (idx + 1u) & mask;
    }
}

static b32 nsp_set_has(const NoteSpellState *sp, const char *low, isize len) {
    if (!sp || !sp->slots || sp->slot_cap == 0u || len <= 0) return 0;
    u64 h = nsp_word_hash(low, len);
    u32 mask = sp->slot_cap - 1u;
    u32 idx = (u32)h & mask;
    for (u32 step = 0u; step < sp->slot_cap; ++step) {
        u64 cur = sp->slots[idx];
        if (cur == h) return 1;
        if (cur == 0ull) return 0;
        idx = (idx + 1u) & mask;
    }
    return 0;
}

static void nsp_set_insert_word(NoteSpellState *sp, Str word) {
    if (!sp || word.len <= 0 || word.len >= NOTE_SPELL_WORD_CAP) return;
    char low[NOTE_SPELL_WORD_CAP];
    for (isize i = 0; i < word.len; ++i) {
        u8 ch = word.data[i];
        if (ch >= (u8)NSP_ASCII_EXT_START) sp->has_non_ascii_dict = 1;
        low[i] = (char)ascii_lower(ch);
    }
    nsp_set_insert_hash(sp, nsp_word_hash(low, word.len));
}

/* ---- Built-In NDS1 & Local Wordlist Loaders ---- */

static void nsp_ingest_wordlist(NoteSpellState *sp, const u8 *data, isize len) {
    if (!sp || !data || len <= 0) return;
    isize p = 0;
    while (p < len) {
        while (p < len && (data[p] == '\n' || data[p] == '\r' || data[p] == ' ' || data[p] == '\t')) p++;
        if (p >= len) break;
        isize start = p;
        while (p < len && data[p] != '\n' && data[p] != '\r') p++;
        isize end = p;
        if (data[start] == '#') continue;
        /* Strip Hunspell .dic affix flags (/...) and trailing whitespace */
        for (isize k = start; k < end; ++k) {
            if (data[k] == '/' || data[k] == '\t') {
                end = k;
                break;
            }
        }
        while (end > start && (data[end - 1] == ' ' || data[end - 1] == '\t')) end--;
        isize wlen = end - start;
        if (wlen <= 0 || wlen >= NOTE_SPELL_WORD_CAP) continue;
        b32 all_dig = 1;
        for (isize k = start; k < end; ++k) {
            if (!ascii_is_digit(data[k])) {
                all_dig = 0;
                break;
            }
        }
        if (all_dig) continue;
        nsp_set_insert_word(sp, str_make(data + start, wlen));
    }
}

static void nsp_load_wordlist_file(NoteSpellState *sp, const char *path) {
    if (!sp || !path || !path[0]) return;
    u8 *data = 0;
    isize len = 0;
    if (!os_fs_read_file(path, NSP_MAX_LOCAL_BYTES, &data, &len)) return;
    if (data && len > 0) nsp_ingest_wordlist(sp, data, len);
    os_mem_free(data);
}

static void nsp_load_builtin_nds1(NoteSpellState *sp) {
    isize zlen = 0;
    isize raw_len = 0;
    const u8 *zdata = note_spell_dict_zlib(&zlen, &raw_len);
    if (!zdata || zlen <= 0 || raw_len < NSP_DICT_HDR_BYTES) return;
    u8 *raw = (u8 *)os_mem_alloc((usize)raw_len);
    if (!raw) return;
    Arena tmp = arena_create(KB(NSP_DECOMP_ARENA_KB));
    isize got = zlib_decompress(zdata, zlen, raw, raw_len, &tmp);
    arena_destroy(&tmp);
    if (got != raw_len || got < NSP_DICT_HDR_BYTES ||
        nsp_rd_u32_le(raw) != (u32)NSP_DICT_MAGIC) {
        os_mem_free(raw);
        return;
    }
    u32 wcount = nsp_rd_u32_le(raw + NSP_DICT_OFF_WORDS);
    u32 sbytes = nsp_rd_u32_le(raw + NSP_DICT_OFF_STREAM);
    if ((isize)sbytes != got - NSP_DICT_HDR_BYTES) {
        os_mem_free(raw);
        return;
    }
    sp->dict_raw = raw;
    sp->dict_raw_len = got;
    sp->dict_words = wcount;

    for (i32 b = 0; b <= NSP_ALPHA_COUNT; ++b) {
        sp->letter_off[b] = got;
        sp->letter_idx[b] = wcount;
    }
    char cur[NOTE_SPELL_WORD_CAP];
    isize cur_len = 0;
    isize p = NSP_DICT_HDR_BYTES;
    for (u32 i = 0u; i < wcount && p + 2 <= got; ++i) {
        isize entry_p = p;
        isize pfx = (isize)raw[p++];
        isize sfx = (isize)raw[p++];
        if (pfx > cur_len || pfx + sfx >= NOTE_SPELL_WORD_CAP || p + sfx > got) break;
        if (sfx > 0) mem_copy(cur + pfx, raw + p, (usize)sfx);
        p += sfx;
        cur_len = pfx + sfx;
        if (cur_len > 0) {
            if (pfx == 0 && cur[0] >= 'a' && cur[0] <= 'z') {
                i32 bi = (i32)(cur[0] - 'a');
                if (sp->letter_idx[bi] == wcount) {
                    sp->letter_off[bi] = entry_p;
                    sp->letter_idx[bi] = i;
                }
            }
            nsp_set_insert_hash(sp, nsp_word_hash(cur, cur_len));
        }
    }
    for (i32 b = NSP_ALPHA_COUNT - 1; b >= 0; --b) {
        if (sp->letter_idx[b] == wcount) {
            sp->letter_off[b] = sp->letter_off[b + 1];
            sp->letter_idx[b] = sp->letter_idx[b + 1];
        }
    }
}

static void nsp_load_local_dicts(NoteSpellState *sp, const NoteApp *app) {
    ArenaTemp sc = scratch_begin(0, 0);
    char *path = arena_push_raw(sc.arena, char, PATH_CAP);
    if (app && app->config_dir[0] && path) {
        cstr_fmt(path, PATH_CAP, "%s/dictionary.txt", app->config_dir);
        nsp_load_wordlist_file(sp, path);

        char *ddir = arena_push_raw(sc.arena, char, PATH_CAP);
        OS_DirEntry *ents = arena_push_raw(sc.arena, OS_DirEntry, NSP_DIR_SCAN_CAP);
        if (ddir && ents) {
            cstr_fmt(ddir, PATH_CAP, "%s/dicts", app->config_dir);
            isize n = os_fs_list_dir(ddir, ents, NSP_DIR_SCAN_CAP);
            i32 loaded_files = 0;
            for (isize i = 0; i < n && loaded_files < NSP_MAX_LOCAL_DICTS; ++i) {
                if (ents[i].is_dir) continue;
                Str nm = str_from_cstr(ents[i].name);
                if (!str_ends_with_nocase(nm, STR(".txt")) &&
                    !str_ends_with_nocase(nm, STR(".dic"))) {
                    continue;
                }
                cstr_fmt(path, PATH_CAP, "%s/%s", ddir, ents[i].name);
                nsp_load_wordlist_file(sp, path);
                loaded_files++;
            }
        }
    }
    nsp_load_wordlist_file(sp, "/usr/share/dict/words");
    scratch_end(sc);
}

static NoteSpellState *note_spell_ensure_loaded(NoteApp *app) {
    if (!app) return 0;
    NoteAppV3State *v3 = note_app_v3_ensure(app);
    if (!v3) return 0;
    NoteSpellState *sp = (NoteSpellState *)v3->spell;
    if (!sp) {
        sp = (NoteSpellState *)os_mem_calloc(1, sizeof(NoteSpellState));
        if (!sp) return 0;
        v3->spell = sp;
    }
    if (!sp->loaded) {
        sp->slots = (u64 *)os_mem_calloc((usize)NSP_SET_INIT_CAP, sizeof(u64));
        if (!sp->slots) return 0;
        sp->slot_cap = (u32)NSP_SET_INIT_CAP;
        sp->loaded = 1;
        nsp_load_builtin_nds1(sp);
        nsp_load_local_dicts(sp, app);
    }
    return sp;
}

static void note_spell_free(NoteAppV3State *v3) {
    if (!v3 || !v3->spell) return;
    NoteSpellState *sp = (NoteSpellState *)v3->spell;
    os_mem_free(sp->slots);
    os_mem_free(sp->dict_raw);
    os_mem_free(sp);
    v3->spell = 0;
}

/* ---- Smart Prose Word Checking & Inflections ---- */

static inline b32 nsp_is_prose_tab(const NoteTab *tab) {
    if (!tab || tab->is_diff || tab->doc.is_binary) return 0;
    if (tab->doc_mode == NOTE_MODE_DOCUMENT || tab->doc_mode == NOTE_MODE_MARKDOWN) return 1;
    if (tab->doc_mode == NOTE_MODE_PLAIN &&
        (tab->lang == SYN_LANG_PLAIN || tab->lang == SYN_LANG_MARKDOWN)) {
        return 1;
    }
    return 0;
}

static b32 nsp_has_stem_plus(const NoteSpellState *sp, const char *low, isize stem_len, char extra) {
    if (stem_len < NSP_MIN_STEM_2 || stem_len + 1 >= NOTE_SPELL_WORD_CAP) return 0;
    char buf[NOTE_SPELL_WORD_CAP];
    mem_copy(buf, low, (usize)stem_len);
    buf[stem_len] = extra;
    return nsp_set_has(sp, buf, stem_len + 1);
}

static b32 nsp_check_inflection(const NoteSpellState *sp, const char *low, isize len) {
    if (len >= NSP_SFX_4 && low[len - NSP_SFX_3] == 'i' && low[len - 2] == 'e' && low[len - 1] == 's') {
        if (nsp_has_stem_plus(sp, low, len - NSP_SFX_3, 'y')) return 1;
    }
    if (len >= NSP_SFX_4 && low[len - NSP_SFX_3] == 'i' && low[len - 2] == 'e' && low[len - 1] == 'd') {
        if (nsp_has_stem_plus(sp, low, len - NSP_SFX_3, 'y')) return 1;
    }
    if (len >= NSP_SFX_3 && low[len - 1] == 's') {
        if (nsp_set_has(sp, low, len - 1)) return 1;
        if (len >= NSP_SFX_4 && low[len - 2] == 'e' && nsp_set_has(sp, low, len - 2)) return 1;
    }
    if (len >= NSP_SFX_3 && low[len - 1] == 'd') {
        if (nsp_set_has(sp, low, len - 1)) return 1;
    }
    if (len >= NSP_SFX_4 && low[len - 2] == 'e' && low[len - 1] == 'd') {
        isize sl = len - 2;
        if (nsp_set_has(sp, low, sl) || nsp_has_stem_plus(sp, low, sl, 'e')) return 1;
        if (sl >= NSP_MIN_STEM_3 && low[sl - 1] == low[sl - 2] && nsp_set_has(sp, low, sl - 1)) return 1;
    }
    if (len > NSP_SFX_4 && low[len - NSP_SFX_3] == 'i' && low[len - 2] == 'n' && low[len - 1] == 'g') {
        isize sl = len - NSP_SFX_3;
        if (nsp_set_has(sp, low, sl) || nsp_has_stem_plus(sp, low, sl, 'e')) return 1;
        if (sl >= NSP_MIN_STEM_3 && low[sl - 1] == low[sl - 2] && nsp_set_has(sp, low, sl - 1)) return 1;
    }
    if (len >= NSP_SFX_4 && low[len - 2] == 'l' && low[len - 1] == 'y') {
        isize sl = len - 2;
        if (nsp_set_has(sp, low, sl)) return 1;
        if (sl >= NSP_MIN_STEM_3 && low[sl - 1] == 'i' && nsp_has_stem_plus(sp, low, sl - 1, 'y')) return 1;
    }
    if (len >= NSP_SFX_4 && low[len - 2] == 'e' && low[len - 1] == 'r') {
        isize sl = len - 2;
        if (nsp_set_has(sp, low, sl) || nsp_has_stem_plus(sp, low, sl, 'e')) return 1;
        if (sl >= NSP_MIN_STEM_3 && low[sl - 1] == 'i' && nsp_has_stem_plus(sp, low, sl - 1, 'y')) return 1;
        if (sl >= NSP_MIN_STEM_3 && low[sl - 1] == low[sl - 2] && nsp_set_has(sp, low, sl - 1)) return 1;
    }
    if (len > NSP_SFX_4 && low[len - NSP_SFX_3] == 'e' && low[len - 2] == 's' && low[len - 1] == 't') {
        isize sl = len - NSP_SFX_3;
        if (nsp_set_has(sp, low, sl) || nsp_has_stem_plus(sp, low, sl, 'e')) return 1;
        if (sl >= NSP_MIN_STEM_3 && low[sl - 1] == 'i' && nsp_has_stem_plus(sp, low, sl - 1, 'y')) return 1;
        if (sl >= NSP_MIN_STEM_3 && low[sl - 1] == low[sl - 2] && nsp_set_has(sp, low, sl - 1)) return 1;
    }
    return 0;
}

static b32 nsp_check_lower_single(const NoteSpellState *sp, const char *low, isize len) {
    if (len <= 1) return 1;
    if (nsp_set_has(sp, low, len)) return 1;
    if (nsp_check_inflection(sp, low, len)) return 1;
    return 0;
}

static b32 nsp_check_contraction(const NoteSpellState *sp, const char *low, isize len, isize ap) {
    isize tail_len = len - (ap + 1);
    Str tail = str_make(low + ap + 1, tail_len);
    if (str_eq(tail, STR("s")) || str_eq(tail, STR("d")) ||
        str_eq(tail, STR("m")) || str_eq(tail, STR("ve")) ||
        str_eq(tail, STR("ll")) || str_eq(tail, STR("re"))) {
        if (ap == 1 && low[0] == 'i') return 1;
        return nsp_check_lower_single(sp, low, ap);
    }
    if (str_eq(tail, STR("t")) && ap >= NSP_MIN_STEM_2 && low[ap - 1] == 'n') {
        isize pfx = ap - 1;
        Str ps = str_make(low, pfx);
        if (str_eq(ps, STR("ca")) || str_eq(ps, STR("wo")) ||
            str_eq(ps, STR("sha")) || str_eq(ps, STR("ai"))) {
            return 1;
        }
        return nsp_check_lower_single(sp, low, pfx);
    }
    return 0;
}

static b32 note_spell_check_word_state(const NoteSpellState *sp, Str word) {
    if (!sp || !sp->loaded) return 1;
    while (word.len > 0 && word.data[0] == '\'') {
        word.data++;
        word.len--;
    }
    while (word.len > 0 && word.data[word.len - 1] == '\'') word.len--;
    if (word.len <= 1 || word.len >= NOTE_SPELL_WORD_CAP) return 1;

    i32 upper_cnt = 0;
    i32 lower_cnt = 0;
    b32 inner_upper = 0;
    b32 has_non_ascii = 0;
    b32 has_hyphen = 0;
    isize ap_pos = IDX_NONE;
    char low[NOTE_SPELL_WORD_CAP];

    for (isize i = 0; i < word.len; ++i) {
        u8 ch = word.data[i];
        if (ascii_is_digit(ch)) return 1;
        if (ch == '_' || ch == '/' || ch == '\\' || ch == '@' || ch == ':') return 1;
        if (ch >= (u8)NSP_ASCII_EXT_START) {
            if (!sp->has_non_ascii_dict || ch >= (u8)NSP_UTF8_3B_LEAD) return 1;
            has_non_ascii = 1;
            low[i] = (char)ch;
            continue;
        }
        if (ch >= 'A' && ch <= 'Z') {
            upper_cnt++;
            if (i > 0) inner_upper = 1;
            low[i] = (char)ascii_lower(ch);
        } else if (ch >= 'a' && ch <= 'z') {
            lower_cnt++;
            low[i] = (char)ch;
        } else if (ch == '\'') {
            ap_pos = i;
            low[i] = '\'';
        } else if (ch == '-') {
            has_hyphen = 1;
            low[i] = '-';
        } else {
            return 1;
        }
    }

    if (upper_cnt >= 2 && lower_cnt == 0) return 1;
    if (inner_upper && lower_cnt > 0) return 1;
    if (nsp_set_has(sp, low, word.len)) return 1;
    if (has_non_ascii) return 0;

    if (has_hyphen) {
        isize start = 0;
        b32 all_ok = 1;
        for (isize i = 0; i <= word.len; ++i) {
            if (i == word.len || low[i] == '-') {
                if (i > start && !nsp_check_lower_single(sp, low + start, i - start)) {
                    all_ok = 0;
                    break;
                }
                start = i + 1;
            }
        }
        if (all_ok) return 1;
    }

    if (ap_pos > 0 && nsp_check_contraction(sp, low, word.len, ap_pos)) return 1;
    if (ap_pos < 0 && !has_hyphen && nsp_check_inflection(sp, low, word.len)) return 1;
    return 0;
}

static b32 note_spell_check_word(NoteApp *app, Str word) {
    NoteSpellState *sp = note_spell_ensure_loaded(app);
    if (!sp) return 1;
    return note_spell_check_word_state(sp, word);
}

/* ---- Fast Edit-Distance 1/2 Suggestion Generator ---- */

typedef struct {
    char  (*out)[NOTE_SPELL_WORD_CAP];
    i32    count;
    b32    cap_first;
    b32    all_upper;
} NspSugOut;

static void nsp_sug_push(NspSugOut *so, const char *low, isize len) {
    if (so->count >= NOTE_SPELL_MAX_SUGS || len <= 0 || len >= NOTE_SPELL_WORD_CAP) return;
    char fmt[NOTE_SPELL_WORD_CAP];
    for (isize i = 0; i < len; ++i) {
        u8 ch = (u8)low[i];
        if (so->all_upper || (so->cap_first && i == 0)) ch = ascii_upper(ch);
        fmt[i] = (char)ch;
    }
    fmt[len] = 0;
    for (i32 i = 0; i < so->count; ++i) {
        if (cstr_eq(so->out[i], fmt)) return;
    }
    mem_copy(so->out[so->count++], fmt, (usize)(len + 1));
}

static void nsp_sug_ed1(const NoteSpellState *sp, const char *low, isize len, NspSugOut *so) {
    char cand[NOTE_SPELL_WORD_CAP];
    /* 1. Adjacent transpositions */
    for (isize i = 0; i + 1 < len && so->count < NOTE_SPELL_MAX_SUGS; ++i) {
        if (low[i] == low[i + 1]) continue;
        mem_copy(cand, low, (usize)len);
        cand[i] = low[i + 1];
        cand[i + 1] = low[i];
        if (nsp_set_has(sp, cand, len)) nsp_sug_push(so, cand, len);
    }
    /* 2. Single-character deletions */
    if (len > 2) {
        for (isize i = 0; i < len && so->count < NOTE_SPELL_MAX_SUGS; ++i) {
            if (i > 0) mem_copy(cand, low, (usize)i);
            if (i + 1 < len) mem_copy(cand + i, low + i + 1, (usize)(len - i - 1));
            if (nsp_set_has(sp, cand, len - 1)) nsp_sug_push(so, cand, len - 1);
        }
    }
    /* 3. Single-character substitutions */
    for (isize i = 0; i < len && so->count < NOTE_SPELL_MAX_SUGS; ++i) {
        mem_copy(cand, low, (usize)len);
        for (i32 c = 0; c < NSP_ALPHA_COUNT && so->count < NOTE_SPELL_MAX_SUGS; ++c) {
            char ch = (char)('a' + c);
            if (ch == low[i]) continue;
            cand[i] = ch;
            if (nsp_set_has(sp, cand, len)) nsp_sug_push(so, cand, len);
        }
    }
    /* 4. Single-character insertions */
    if (len + 1 < NOTE_SPELL_WORD_CAP) {
        for (isize i = 0; i <= len && so->count < NOTE_SPELL_MAX_SUGS; ++i) {
            if (i > 0) mem_copy(cand, low, (usize)i);
            if (i < len) mem_copy(cand + i + 1, low + i, (usize)(len - i));
            for (i32 c = 0; c < NSP_ALPHA_COUNT && so->count < NOTE_SPELL_MAX_SUGS; ++c) {
                cand[i] = (char)('a' + c);
                if (nsp_set_has(sp, cand, len + 1)) nsp_sug_push(so, cand, len + 1);
            }
        }
    }
}

static void nsp_sug_ed2_targeted(const NoteSpellState *sp, const char *low, isize len, NspSugOut *so) {
    static const char kVowels[NSP_VOWEL_COUNT] = { 'a', 'e', 'i', 'o', 'u', 'y' };
    char mid[NOTE_SPELL_WORD_CAP];
    /* Duplicate or deduplicate adjacent letters + ED1 */
    for (isize i = 0; i < len && so->count < NSP_ED2_TARGET_SUGS; ++i) {
        if (i + 1 < len && low[i] == low[i + 1] && len > 2) {
            if (i > 0) mem_copy(mid, low, (usize)i);
            mem_copy(mid + i, low + i + 1, (usize)(len - i - 1));
            nsp_sug_ed1(sp, mid, len - 1, so);
        }
        if (len + 1 < NOTE_SPELL_WORD_CAP && (i == 0 || low[i] != low[i - 1])) {
            if (i > 0) mem_copy(mid, low, (usize)i);
            mid[i] = low[i];
            mem_copy(mid + i + 1, low + i, (usize)(len - i));
            nsp_sug_ed1(sp, mid, len + 1, so);
        }
    }
    /* Vowel swaps + ED1 */
    for (isize i = 0; i < len && so->count < NSP_ED2_TARGET_SUGS; ++i) {
        b32 is_v = 0;
        for (i32 v = 0; v < NSP_VOWEL_COUNT; ++v) {
            if (low[i] == kVowels[v]) is_v = 1;
        }
        if (!is_v) continue;
        mem_copy(mid, low, (usize)len);
        for (i32 v = 0; v < NSP_VOWEL_COUNT && so->count < NSP_ED2_TARGET_SUGS; ++v) {
            if (kVowels[v] == low[i]) continue;
            mid[i] = kVowels[v];
            nsp_sug_ed1(sp, mid, len, so);
        }
    }
}

static i32 nsp_damerau_lev_bounded(const char *a, isize al, const char *b, isize bl) {
    if (i32_abs((i32)(al - bl)) > NSP_LEV_MAX_DIST) return NSP_LEV_MAX_DIST + 1;
    u8 row0[NOTE_SPELL_WORD_CAP];
    u8 row1[NOTE_SPELL_WORD_CAP];
    u8 row2[NOTE_SPELL_WORD_CAP];
    for (isize j = 0; j <= bl; ++j) row1[j] = (u8)j;
    for (isize i = 1; i <= al; ++i) {
        row2[0] = (u8)i;
        u8 row_min = row2[0];
        for (isize j = 1; j <= bl; ++j) {
            u8 cost = (a[i - 1] == b[j - 1]) ? 0u : 1u;
            u8 del = (u8)(row1[j] + 1u);
            u8 ins = (u8)(row2[j - 1] + 1u);
            u8 sub = (u8)(row1[j - 1] + cost);
            u8 best = (del < ins) ? del : ins;
            if (sub < best) best = sub;
            if (i > 1 && j > 1 && a[i - 1] == b[j - 2] && a[i - 2] == b[j - 1]) {
                u8 tr = (u8)(row0[j - 2] + 1u);
                if (tr < best) best = tr;
            }
            row2[j] = best;
            if (best < row_min) row_min = best;
        }
        if (row_min > (u8)NSP_LEV_MAX_DIST) return NSP_LEV_MAX_DIST + 1;
        mem_copy(row0, row1, (usize)(bl + 1));
        mem_copy(row1, row2, (usize)(bl + 1));
    }
    return (i32)row1[bl];
}

static void nsp_sug_scan_bucket(const NoteSpellState *sp, i32 bi,
                                const char *low, isize len, NspSugOut *so) {
    if (bi < 0 || bi >= NSP_ALPHA_COUNT) return;
    isize p = sp->letter_off[bi];
    isize end_p = sp->letter_off[bi + 1];
    u32 idx = sp->letter_idx[bi];
    u32 end_idx = sp->letter_idx[bi + 1];
    char cur[NOTE_SPELL_WORD_CAP];
    isize cur_len = 0;
    for (u32 i = idx; i < end_idx && p + 2 <= end_p; ++i) {
        isize pfx = (isize)sp->dict_raw[p++];
        isize sfx = (isize)sp->dict_raw[p++];
        if (pfx > cur_len || pfx + sfx >= NOTE_SPELL_WORD_CAP || p + sfx > end_p) break;
        if (sfx > 0) mem_copy(cur + pfx, sp->dict_raw + p, (usize)sfx);
        p += sfx;
        cur_len = pfx + sfx;
        if (i32_abs((i32)(cur_len - len)) > NSP_LEV_MAX_DIST) continue;
        if (nsp_damerau_lev_bounded(low, len, cur, cur_len) <= NSP_LEV_MAX_DIST) {
            nsp_sug_push(so, cur, cur_len);
            if (so->count >= NOTE_SPELL_MAX_SUGS) break;
        }
    }
}

static void nsp_sug_scan_builtin(const NoteSpellState *sp, const char *low, isize len, NspSugOut *so) {
    if (!sp->dict_raw || sp->dict_raw_len <= NSP_DICT_HDR_BYTES || len <= 0) return;
    i32 b0 = (low[0] >= 'a' && low[0] <= 'z') ? (i32)(low[0] - 'a') : IDX_NONE;
    if (b0 >= 0) nsp_sug_scan_bucket(sp, b0, low, len, so);
    if (so->count < NSP_ED2_TARGET_SUGS && len >= 2 && low[1] >= 'a' && low[1] <= 'z') {
        i32 b1 = (i32)(low[1] - 'a');
        if (b1 != b0) nsp_sug_scan_bucket(sp, b1, low, len, so);
    }
}

static i32 note_spell_suggest(NoteApp *app, Str word,
                              char out_sugs[NOTE_SPELL_MAX_SUGS][NOTE_SPELL_WORD_CAP]) {
    if (!app || !out_sugs || word.len <= 0 || word.len >= NOTE_SPELL_WORD_CAP) return 0;
    NoteSpellState *sp = note_spell_ensure_loaded(app);
    if (!sp) return 0;

    char low[NOTE_SPELL_WORD_CAP];
    b32 all_upper = (word.len >= 2) ? 1 : 0;
    b32 cap_first = (word.data[0] >= 'A' && word.data[0] <= 'Z') ? 1 : 0;
    for (isize i = 0; i < word.len; ++i) {
        u8 ch = word.data[i];
        if (ascii_is_alpha(ch) && !(ch >= 'A' && ch <= 'Z')) all_upper = 0;
        low[i] = (char)ascii_lower(ch);
    }

    NspSugOut so = { out_sugs, 0, cap_first, all_upper };
    nsp_sug_ed1(sp, low, word.len, &so);
    if (so.count < NSP_ED2_TARGET_SUGS) {
        nsp_sug_ed2_targeted(sp, low, word.len, &so);
    }
    if (so.count < 2) {
        nsp_sug_scan_builtin(sp, low, word.len, &so);
    }
    return so.count;
}

/* ---- Personal Dictionary, Session Ignore & Toggle ---- */

void note_spell_toggle(NoteApp *app) {
    if (!app) return;
    app->spell_check = !app->spell_check;
    note_app_mark_config_dirty(app, 0, app->last_time_sec);
    note_app_set_status(app, app->spell_check ? "Spell Check: On" : "Spell Check: Off");
    app->fast_paint.valid = 0;
    app->immediate_redraw = 1;
}

void note_spell_ignore_session(NoteApp *app, Str word) {
    if (!app) return;
    word = str_trim(word);
    if (word.len <= 0 || word.len >= NOTE_SPELL_WORD_CAP) return;
    NoteSpellState *sp = note_spell_ensure_loaded(app);
    if (!sp) return;
    nsp_set_insert_word(sp, word);
    sp->dict_gen++;
    note_app_set_status_fmt(app, "Ignored '%.*s' for this session", (i32)word.len, word.cdata);
    app->fast_paint.valid = 0;
    app->immediate_redraw = 1;
}

void note_spell_add_personal(NoteApp *app, Str word) {
    if (!app) return;
    word = str_trim(word);
    if (word.len <= 0 || word.len >= NOTE_SPELL_WORD_CAP) return;
    NoteSpellState *sp = note_spell_ensure_loaded(app);
    if (!sp) return;
    nsp_set_insert_word(sp, word);
    sp->dict_gen++;

    if (app->config_dir[0]) {
        os_fs_mkdir_p(app->config_dir);
        ArenaTemp sc = scratch_begin(0, 0);
        char *path = arena_push_raw(sc.arena, char, PATH_CAP);
        if (path) {
            cstr_fmt(path, PATH_CAP, "%s/dictionary.txt", app->config_dir);
            u8 *old_data = 0;
            isize old_len = 0;
            (void)os_fs_read_file(path, NSP_MAX_LOCAL_BYTES, &old_data, &old_len);
            b32 need_nl = (old_data && old_len > 0 && old_data[old_len - 1] != '\n') ? 1 : 0;
            isize new_len = old_len + (need_nl ? 1 : 0) + word.len + 1;
            u8 *out = (u8 *)os_mem_alloc((usize)new_len);
            if (out) {
                isize pos = 0;
                if (old_data && old_len > 0) {
                    mem_copy(out, old_data, (usize)old_len);
                    pos += old_len;
                }
                if (need_nl) out[pos++] = '\n';
                for (isize i = 0; i < word.len; ++i) {
                    out[pos++] = ascii_lower(word.data[i]);
                }
                out[pos++] = '\n';
                (void)os_fs_write_file_atomic(path, out, pos);
                os_mem_free(out);
            }
            os_mem_free(old_data);
        }
        scratch_end(sc);
    }

    note_app_set_status_fmt(app, "Added '%.*s' to dictionary", (i32)word.len, word.cdata);
    app->fast_paint.valid = 0;
    app->immediate_redraw = 1;
}

/* ---- Prose Line Word Scanner, Wavy Underline Renderer & Context Menu Prep ---- */

static inline b32 nsp_is_token_char(u8 ch) {
    return (ascii_is_alnum(ch) || ch == '\'' || ch == '_' || ch >= (u8)NSP_ASCII_EXT_START) ? 1 : 0;
}

static b32 nsp_is_url_start(Str line, isize p) {
    Str tail = str_slice(line, p, line.len);
    return (str_starts_with_nocase(tail, STR("http://")) ||
            str_starts_with_nocase(tail, STR("https://")) ||
            str_starts_with_nocase(tail, STR("ftp://")) ||
            str_starts_with_nocase(tail, STR("mailto:")) ||
            str_starts_with_nocase(tail, STR("www."))) ? 1 : 0;
}

static isize nsp_skip_url(Str line, isize p) {
    while (p < line.len) {
        u8 ch = line.data[p];
        if (ascii_is_space(ch) || ch == ')' || ch == ']' || ch == '>' || ch == '"' || ch == '\'') {
            break;
        }
        p++;
    }
    return p;
}

static b32 nsp_next_prose_word(Str line, isize *io_pos, b32 *io_in_code,
                               isize *out_w0, isize *out_w1) {
    isize p = *io_pos;
    b32 in_code = *io_in_code;
    while (p < line.len) {
        u8 ch = line.data[p];
        if (ch == '`') {
            in_code = !in_code;
            p++;
            continue;
        }
        if (in_code) {
            p++;
            continue;
        }
        /* Skip Markdown link destination: [text](url) */
        if (ch == ']' && p + 1 < line.len && line.data[p + 1] == '(') {
            p += 2;
            while (p < line.len && line.data[p] != ')' && !ascii_is_space(line.data[p])) p++;
            if (p < line.len && line.data[p] == ')') p++;
            continue;
        }
        if (!nsp_is_token_char(ch)) {
            p++;
            continue;
        }
        u8 lc = ascii_lower(ch);
        if ((lc == 'h' || lc == 'f' || lc == 'm' || lc == 'w') && nsp_is_url_start(line, p)) {
            p = nsp_skip_url(line, p);
            continue;
        }
        isize t0 = p;
        b32 skip_tok = 0;
        while (p < line.len) {
            u8 c = line.data[p];
            if (nsp_is_token_char(c)) {
                if (c == '_') skip_tok = 1;
                p++;
                continue;
            }
            if ((c == '/' || c == '\\' || c == '@' || c == ':') &&
                p + 1 < line.len && !ascii_is_space(line.data[p + 1])) {
                skip_tok = 1;
                p++;
                continue;
            }
            if (c == '-' && p > t0 && p + 1 < line.len && ascii_is_alpha(line.data[p + 1])) {
                p++;
                continue;
            }
            break;
        }
        if (skip_tok) continue;
        isize w0 = t0;
        isize w1 = p;
        while (w0 < w1 && line.data[w0] == '\'') w0++;
        while (w1 > w0 && line.data[w1 - 1] == '\'') w1--;
        if (w1 - w0 <= 1) continue;
        *io_pos = p;
        *io_in_code = in_code;
        *out_w0 = w0;
        *out_w1 = w1;
        return 1;
    }
    *io_pos = p;
    *io_in_code = in_code;
    return 0;
}

static void note_spell_draw_line_waves(SwCanvas *c, NoteApp *app, const NoteTab *tab,
                                       Str line, i32 seg_start, i32 seg_end,
                                       OS_FontStyle fstyle, i32 fpx, i32 tab_w,
                                       i32 base_x, i32 baseline_y, Color wave_col) {
    enum { NSP_LINE_CACHE_MAX = 64 };
    if (!c || !app || !app->spell_check || !nsp_is_prose_tab(tab)) return;
    isize s0 = isize_clamp(0, (isize)seg_start, line.len);
    isize s1 = isize_clamp(s0, (isize)seg_end, line.len);
    if (s1 <= s0) return;

    NoteSpellState *sp = note_spell_ensure_loaded(app);
    if (!sp) return;

    static u64 s_uid = 0, s_gen = 0, s_dict_gen = 0, s_hash = 0;
    static isize s_len = -1;
    static i32 s_cnt = 0;
    static i32 s_w0[NSP_LINE_CACHE_MAX], s_w1[NSP_LINE_CACHE_MAX];

    u64 line_hash = hash64_bytes(line.data, line.len);
    if (s_uid != tab->tab_uid || s_gen != tab->doc.edit_gen ||
        s_dict_gen != sp->dict_gen || s_len != line.len || s_hash != line_hash) {
        s_uid = tab->tab_uid;
        s_gen = tab->doc.edit_gen;
        s_dict_gen = sp->dict_gen;
        s_len = line.len;
        s_hash = line_hash;
        s_cnt = 0;
        isize pos = 0, w0 = 0, w1 = 0;
        b32 in_code = 0;
        while (s_cnt < NSP_LINE_CACHE_MAX && nsp_next_prose_word(line, &pos, &in_code, &w0, &w1)) {
            if (note_spell_check_word_state(sp, str_slice(line, w0, w1))) continue;
            s_w0[s_cnt] = (i32)w0;
            s_w1[s_cnt] = (i32)w1;
            s_cnt++;
        }
    }

    isize cur_b = s0;
    i32 cur_x = 0;
    for (i32 i = 0; i < s_cnt; ++i) {
        if ((isize)s_w1[i] <= s0) continue;
        if ((isize)s_w0[i] >= s1) break;
        isize d0 = isize_max((isize)s_w0[i], s0);
        isize d1 = isize_min((isize)s_w1[i], s1);
        if (d0 > cur_b) {
            cur_x += note_measure_span_px(line, cur_b, d0, cur_x, fstyle, fpx, tab_w);
            cur_b = d0;
        }
        i32 x0 = base_x + cur_x;
        if (d1 > cur_b) {
            cur_x += note_measure_span_px(line, cur_b, d1, cur_x, fstyle, fpx, tab_w);
            cur_b = d1;
        }
        i32 x1 = base_x + cur_x;
        i32 w = i32_max(NSP_MIN_LINE_WAVE_W, x1 - x0);
        draw_squiggle_underline(c, x0, baseline_y + NSP_WAVE_Y_OFF, w, wave_col);
    }
}

static b32 note_spell_prepare_ctx(NoteApp *app, NoteTab *tab, i64 doc_off) {
    if (!app) return 0;
    NoteAppV3State *v3 = (NoteAppV3State *)app->v3_app;
    if (v3) {
        v3->ctx_has_spell = 0;
        v3->ctx_spell_sug_count = 0;
        v3->ctx_spell_word[0] = 0;
    }
    if (!app->spell_check || !nsp_is_prose_tab(tab)) return 0;
    if (doc_off < 0 || doc_off > tab->doc.total_bytes) return 0;

    ArenaTemp sc = scratch_begin(0, 0);
    u8 *lbuf = arena_push_raw(sc.arena, u8, NOTE_LINE_READ_CAP);
    if (!lbuf) {
        scratch_end(sc);
        return 0;
    }
    i64 ln = doc_line_from_offset(&tab->doc, doc_off);
    i64 lstart = 0;
    i64 lread = doc_read_line(&tab->doc, ln, lbuf, NOTE_LINE_READ_CAP, &lstart, 0);
    isize rel = (isize)i64_clamp(0, doc_off - lstart, lread);
    Str line = str_make(lbuf, (isize)lread);

    NoteSpellState *sp = note_spell_ensure_loaded(app);
    b32 hit = 0;
    if (sp) {
        isize pos = 0;
        b32 in_code = 0;
        isize w0 = 0;
        isize w1 = 0;
        while (nsp_next_prose_word(line, &pos, &in_code, &w0, &w1)) {
            if (rel < w0) break;
            if (rel >= w0 && rel <= w1) {
                Str word = str_slice(line, w0, w1);
                if (word.len < NOTE_SPELL_WORD_CAP && !note_spell_check_word_state(sp, word)) {
                    v3 = note_app_v3_ensure(app);
                    if (v3) {
                        v3->ctx_has_spell = 1;
                        v3->ctx_spell_lo = lstart + (i64)w0;
                        v3->ctx_spell_hi = lstart + (i64)w1;
                        cstr_copy(v3->ctx_spell_word, NOTE_SPELL_WORD_CAP, word);
                        v3->ctx_spell_sug_count = note_spell_suggest(app, word, v3->ctx_spell_sugs);
                        hit = 1;
                    }
                }
                break;
            }
        }
    }
    scratch_end(sc);
    return hit;
}
