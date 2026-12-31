#pragma once

/*
 * app/test_fuzz.h — Deterministic Structured Fuzzing Suite (Pure C11).
 *
 * Included by app/test_core.c. Zero libc/POSIX, Win64 -Wstack-usage=4096 safe.
 * - UTF-8 / Wrap / Nav adversarial inputs (200 cases incl. 16 KiB zero-newline & kinsoku)
 * - All 26 Syntax Tokenizers + Markdown/GFM ragged 64-col pipe tables
 * - CSV/TSV round-trip property (100 random strings) + malformed quotes
 * - Untrusted decoders (.ndundo, LZ, Zlib, NDPT, manifest, config, regex, IPC batch)
 */

#include "base/base_lz.h"
#include "base/base_inflate.h"
#include "base/base_patch.h"
#include "base/base_regex.h"
#include "app/note_table.h"
#include "app/note_agent.h"

static u64 fuzz_rng(u64 *s) {
    u64 x = *s;
    x ^= x << 13u;
    x ^= x >> 7u;
    x ^= x << 17u;
    *s = x;
    return x;
}

static void fuzz_fill_adversarial_utf8(u64 *rng, i32 idx, u8 *buf, isize cap, isize *out_len) {
    static const u8 kEvil[][6] = {
        { 0x00u, 0x01u, 0x7Fu, 0x1Bu, 0x00u, 0x00u },
        { 0xEDu, 0xA0u, 0x80u, 0xEDu, 0xBFu, 0xBFu }, /* UTF-16 surrogates */
        { 0xC0u, 0xAFu, 0xE0u, 0x80u, 0xAFu, 0xFFu }, /* overlong + 0xFF */
        { 0xF4u, 0x90u, 0x80u, 0x80u, 0xFEu, 0x80u }, /* > U+10FFFF + cont */
        { 0xE6u, 0x97u, 0xA5u, 0xE3u, 0x80u, 0x82u }, /* 日。 kinsoku */
        { 0xE3u, 0x80u, 0x8Cu, 0xE8u, 0xAAu, 0x9Eu }, /* 「語 kinsoku */
        { 0xF0u, 0x9Fu, 0x9Au, 0x80u, '\t',  ' '   }, /* emoji + tab */
        { 0xF0u, 0x9Fu, 0xE2u, 0x80u, 0xC2u, 0x81u }, /* truncated multibyte */
    };
    isize target = (idx == 0) ? 16384 : (isize)(fuzz_rng(rng) % 192u);
    if (target > cap) target = cap;
    isize n = 0;
    while (n < target) {
        u64 r = fuzz_rng(rng);
        if ((r & 3u) == 0u) {
            isize e = (isize)((r >> 2u) % countof(kEvil));
            isize take = isize_min(6, target - n);
            mem_copy(buf + n, kEvil[e], (usize)take);
            n += take;
        } else {
            u8 b = (u8)(r >> 8u);
            if (b == '\n' || b == '\r') b = '\t';
            buf[n++] = b;
        }
    }
    *out_len = n;
}

static void fuzz_utf8_wrap_nav(void) {
    u64 rng = 0xF022123456789ABCu;
    u8 *buf = (u8 *)os_mem_alloc(16384);
    NoteWrapSeg *segs = (NoteWrapSeg *)os_mem_alloc(NOTE_WRAP_MAX_SEGS * sizeof(NoteWrapSeg));
    NoteDoc *d = (NoteDoc *)os_mem_calloc(1, sizeof(NoteDoc));
    CHECK(buf != 0 && segs != 0 && d != 0);
    if (!buf || !segs || !d) {
        os_mem_free(buf);
        os_mem_free(segs);
        os_mem_free(d);
        return;
    }
    doc_init(d);

    b32 ok = 1;
    static const i32 kWidths[] = { 1, 8, 16, 24, 48, 96, 240 };
    for (i32 tc = 0; tc < 200 && ok; ++tc) {
        isize len = 0;
        fuzz_fill_adversarial_utf8(&rng, tc, buf, 16384, &len);
        Str line = str_make(buf, len);
        doc_set_text_mem(d, line);

        /* Forward & backward UTF-8 nav must strictly progress and terminate in <= len steps */
        i64 pos = 0;
        i64 steps = 0;
        while (pos < d->total_bytes) {
            i64 nxt = doc_step_right(d, pos);
            if (nxt <= pos || nxt > d->total_bytes || ++steps > d->total_bytes) {
                ok = 0;
                break;
            }
            pos = nxt;
        }
        steps = 0;
        while (ok && pos > 0) {
            i64 prv = doc_step_left(d, pos);
            if (prv >= pos || prv < 0 || ++steps > d->total_bytes) {
                ok = 0;
                break;
            }
            pos = prv;
        }

        /* Wrap coverage & bad codepoint guard */
        g_mock_glyph_bad_cp_cnt = 0;
        i32 max_w = kWidths[tc % countof(kWidths)];
        i32 tab_w = 1 + (tc % 8);
        i32 nseg = note_wrap_line(line, OS_FONT_MONO, 15, tab_w, max_w, segs, NOTE_WRAP_MAX_SEGS);
        if (nseg < 1 || nseg > NOTE_WRAP_MAX_SEGS || g_mock_glyph_bad_cp_cnt != 0) ok = 0;
        if (ok) {
            if (segs[0].start != 0 || segs[nseg - 1].end != (i32)len) ok = 0;
            for (i32 i = 0; i < nseg && ok; ++i) {
                if (segs[i].start < 0 || segs[i].end > (i32)len || segs[i].start > segs[i].end) ok = 0;
                if (i > 0 && segs[i].start != segs[i - 1].end) ok = 0;
                if (len > 0 && segs[i].start == segs[i].end) ok = 0;
            }
            i32 probe_x[4] = { -16, 0, max_w / 2, 100000 };
            for (i32 p = 0; p < 4 && ok; ++p) {
                isize bpos = note_byte_from_x_px(line, segs[0].start, segs[0].end,
                                                 probe_x[p], OS_FONT_MONO, 15, tab_w);
                if (bpos < segs[0].start || bpos > segs[0].end) ok = 0;
            }
        }
    }
    CHECK(ok);

    doc_free(d);
    os_mem_free(d);
    os_mem_free(segs);
    os_mem_free(buf);
}

static b32 fuzz_check_spans(const SynSpan *sp, i32 cnt, i32 max_sp, isize src_len) {
    if (cnt < 0 || cnt > max_sp) return 0;
    i32 prev = 0;
    for (i32 i = 0; i < cnt; ++i) {
        if (sp[i].start < prev || sp[i].start >= sp[i].end || sp[i].end > (i32)src_len) return 0;
        if (sp[i].kind >= SYN_KIND_COUNT) return 0;
        prev = sp[i].end;
    }
    return 1;
}

static void fuzz_all_syntax_tokenizers(void) {
    SynSpan *spans = (SynSpan *)os_mem_alloc(SYN_MAX_SPANS * sizeof(SynSpan));
    u8 *ragged = (u8 *)os_mem_alloc(4096);
    CHECK(spans != 0 && ragged != 0);
    if (!spans || !ragged) {
        os_mem_free(spans);
        os_mem_free(ragged);
        return;
    }

    /* Build a ragged 64-column GFM pipe table + unclosed fences/comments/strings */
    StrBuf sb = sb_from_buf((char *)ragged, 4096);
    sb_cstr(&sb, "|");
    for (i32 c = 0; c < 64; ++c) sb_fmt(&sb, " h%d\\|x |", c);
    sb_cstr(&sb, "\n|");
    for (i32 c = 0; c < 64; ++c) sb_cstr(&sb, ":---|");
    sb_cstr(&sb, "\n| a | **unclosed `code | [link](http://x\n```rust\n/* /* nested\n");
    Str ragged_md = str_make(ragged, sb.len);

    static const char *const kAdversarial[] = {
        "/* /* /* /* unclosed nested comment {- {- --[[ <!-- \"str\\\" ''' \"\"\" `tick",
        "\"unclosed \\\" escape\n'unclosed \\' \\\n#include <unclosed\n0xZZZZ 1e999999",
        "r###\"unclosed raw string\n[[[unclosed lua\n; lisp (((((\n--- a\n+++ b\n@@ -1 +1 @@\n",
        "a,\"b,\"\"c\",d\n[sec\nkey = \"unclosed\nSELECT 'unclosed FROM t -- cmt\n",
    };

    b32 ok = 1;
    NoteSynState states[] = {
        { SYN_ST_NONE, 0 }, { SYN_ST_BLOCK_CMT, 1 }, { SYN_ST_BLOCK_CMT, 3 },
        { SYN_ST_TRIPLE_DQ, 0 }, { SYN_ST_TRIPLE_SQ, 0 }, { SYN_ST_BACKTICK, 0 },
    };
    for (i32 lang = 0; lang < SYN_LANG_COUNT && ok; ++lang) {
        for (isize s = 0; s < countof(kAdversarial) && ok; ++s) {
            Str src = str_from_cstr(kAdversarial[s]);
            i32 n = syn_tokenize(src, (SynLang)lang, spans, SYN_MAX_SPANS);
            if (!fuzz_check_spans(spans, n, SYN_MAX_SPANS, src.len)) ok = 0;
            NoteSynState st = states[(lang + (i32)s) % countof(states)];
            i32 nx = syn_tokenize_ex(src, (SynLang)lang, st, spans, SYN_MAX_SPANS);
            if (!fuzz_check_spans(spans, nx, SYN_MAX_SPANS, src.len)) ok = 0;
        }
        i32 nm = syn_tokenize(ragged_md, (SynLang)lang, spans, SYN_MAX_SPANS);
        if (!fuzz_check_spans(spans, nm, SYN_MAX_SPANS, ragged_md.len)) ok = 0;
    }

    i32 m1 = syn_tokenize_markdown(ragged_md, 0, SYN_LANG_PLAIN, '`', 3, spans, SYN_MAX_SPANS);
    i32 m2 = syn_tokenize_markdown(ragged_md, 1, SYN_LANG_RUST, '~', 4, spans, SYN_MAX_SPANS);
    if (!fuzz_check_spans(spans, m1, SYN_MAX_SPANS, ragged_md.len) ||
        !fuzz_check_spans(spans, m2, SYN_MAX_SPANS, ragged_md.len)) {
        ok = 0;
    }
    CHECK(ok);

    os_mem_free(ragged);
    os_mem_free(spans);
}

static void fuzz_csv_tsv_roundtrip(void) {
    static const u8 kAlph[] = "ab12\", \t\r\n,;\"\"\xE6\x97\xA5";
    Arena a = arena_create(KB(32));
    NoteTblCell *cells = (NoteTblCell *)os_mem_calloc(64, sizeof(NoteTblCell));
    u8 *tbuf = (u8 *)os_mem_alloc(512);
    CHECK(cells != 0 && tbuf != 0);
    if (!cells || !tbuf) {
        arena_destroy(&a);
        os_mem_free(cells);
        os_mem_free(tbuf);
        return;
    }

    u64 rng = 0xC570F02212345678ull;
    u8 raw[64];
    b32 ok = 1;
    for (i32 tc = 0; tc < 100 && ok; ++tc) {
        arena_reset(&a);
        isize len = (tc == 0) ? 0 : (1 + (isize)(fuzz_rng(&rng) % 48u));
        for (isize i = 0; i < len; ++i) raw[i] = kAlph[fuzz_rng(&rng) % (sizeof(kAlph) - 1)];
        Str s = str_make(raw, len);

        /* CSV round-trip: parse(format(x, ',')) == x */
        Str cfmt = note_tbl_format_cell(&a, s, ',');
        if (len == 0) {
            if (cfmt.len != 0) ok = 0;
        } else {
            i32 tused = 0;
            i32 nc = note_tbl_parse_row(cfmt, ',', cells, 8, tbuf, 512, &tused);
            if (nc != 1 || tused != (i32)len || !mem_eq(tbuf + cells[0].text_off, raw, (usize)len)) {
                ok = 0;
            }
        }

        /* TSV sanitization + round-trip */
        Str tfmt = note_tbl_format_cell(&a, s, '\t');
        if (tfmt.len != len) ok = 0;
        for (isize i = 0; i < tfmt.len && ok; ++i) {
            if (tfmt.data[i] == '\t' || tfmt.data[i] == '\r' || tfmt.data[i] == '\n') ok = 0;
        }
        if (ok && len > 0) {
            i32 tused = 0;
            i32 nc = note_tbl_parse_row(tfmt, '\t', cells, 8, tbuf, 512, &tused);
            if (nc != 1 || tused != (i32)tfmt.len ||
                !mem_eq(tbuf + cells[0].text_off, tfmt.data, (usize)tfmt.len)) {
                ok = 0;
            }
        }
    }

    /* Malformed unclosed quotes & tight output caps must never OOB */
    static const char *const kBadCsv[] = {
        "\"unclosed", "a,\"unclosed,b", "\"\"\"\"\"", "\"a\"\"b\"garbage,c", ",,,,,,"
    };
    for (isize i = 0; i < countof(kBadCsv) && ok; ++i) {
        Str line = str_from_cstr(kBadCsv[i]);
        i32 caps[] = { 0, 1, 3, 512 };
        for (isize ci = 0; ci < countof(caps) && ok; ++ci) {
            i32 tused = 0;
            i32 nc = note_tbl_parse_row(line, ',', cells, 64, tbuf, caps[ci], &tused);
            if (nc < 0 || nc > 64 || tused < 0 || tused > caps[ci]) ok = 0;
            for (i32 k = 0; k < nc && ok; ++k) {
                if (cells[k].raw_s < 0 || cells[k].raw_e < cells[k].raw_s ||
                    cells[k].raw_e > (i32)line.len || cells[k].text_off < 0 ||
                    cells[k].text_off + cells[k].text_len > caps[ci]) {
                    ok = 0;
                }
            }
        }
    }
    CHECK(ok);

    arena_destroy(&a);
    os_mem_free(cells);
    os_mem_free(tbuf);
}

static void fuzz_untrusted_decoders(void) {
    u64 rng = 0xDEC0DE5512349876ull;
    Arena scratch = arena_create(KB(256));
    u8 *in_buf = (u8 *)os_mem_alloc(1024);
    u8 *out_buf = (u8 *)os_mem_alloc(2048);
    u8 *ops_buf = (u8 *)os_mem_alloc(2048);
    UpdateManifest *mf = (UpdateManifest *)os_mem_calloc(1, sizeof(UpdateManifest));
    NoteDoc *d = (NoteDoc *)os_mem_calloc(1, sizeof(NoteDoc));
    CHECK(in_buf != 0 && out_buf != 0 && ops_buf != 0 && mf != 0 && d != 0);
    if (!in_buf || !out_buf || !ops_buf || !mf || !d) {
        arena_destroy(&scratch);
        os_mem_free(in_buf);
        os_mem_free(out_buf);
        os_mem_free(ops_buf);
        os_mem_free(mf);
        os_mem_free(d);
        return;
    }

    b32 ok = 1;
    /* 1. LZ, Zlib & NDPT decoders */
    const u8 patch_src[16] = "0123456789abcdef";
    u8 src_sha[UPD_SHA256_BYTES];
    upd_sha256_bytes(patch_src, sizeof(patch_src), src_sha);
    char perr[ERR_CAP];
    for (i32 tc = 0; tc < 64 && ok; ++tc) {
        isize len = (tc == 0) ? 0 : (1 + (isize)(fuzz_rng(&rng) % 256u));
        for (isize i = 0; i < len; ++i) in_buf[i] = (u8)(fuzz_rng(&rng) & 0xFFu);
        if (tc == 1 && len >= 32) mem_set(in_buf, 0xFFu, 32);

        isize lz_n = lz_decompress(in_buf, len, out_buf, 2048);
        if (lz_n > 2048) ok = 0;

        if (len >= 6) {
            in_buf[0] = 0x78u;
            in_buf[1] = 0x9Cu;
        }
        arena_reset(&scratch);
        isize zl_n = zlib_decompress(in_buf, len, out_buf, 2048, &scratch);
        if (zl_n > 2048) ok = 0;

        /* Mutated NDPT with valid magic + matching src_sha256 to penetrate op loop */
        if (len >= NDPATCH_HDR_SIZE + 4) {
            u32 m = NDPATCH_MAGIC;
            u32 v = NDPATCH_VERSION;
            u32 fl = (tc & 1) ? (u32)NDPATCH_FLAG_ZLIB : 0u;
            u32 res = 0u;
            u64 ssz = 16u;
            u64 dsz = (u64)(fuzz_rng(&rng) % 512u);
            u64 rlen = (u64)(len - NDPATCH_HDR_SIZE);
            mem_copy(in_buf + NDPATCH_OFF_MAGIC, &m, 4);
            mem_copy(in_buf + NDPATCH_OFF_VERSION, &v, 4);
            mem_copy(in_buf + NDPATCH_OFF_FLAGS, &fl, 4);
            mem_copy(in_buf + NDPATCH_OFF_RESERVED, &res, 4);
            mem_copy(in_buf + NDPATCH_OFF_SRC_SIZE, &ssz, 8);
            mem_copy(in_buf + NDPATCH_OFF_SRC_SHA256, src_sha, UPD_SHA256_BYTES);
            mem_copy(in_buf + NDPATCH_OFF_DST_SIZE, &dsz, 8);
            mem_copy(in_buf + NDPATCH_OFF_RAW_OPS, &rlen, 8);
            arena_reset(&scratch);
            (void)ndpatch_apply_into(patch_src, 16, in_buf, len, out_buf, 2048,
                                     ops_buf, 2048, &scratch, perr, ERR_CAP);
        }

        /* Mutated manifest */
        (void)upd_manifest_parse(str_make(in_buf, len), mf);
    }

    /* 2. Mutated .ndundo v1/v2 blobs */
    mock_vfs_reset();
    doc_init(d);
    doc_set_text_mem(d, STR("hello world\n"));
    for (i32 tc = 0; tc < 32 && ok; ++tc) {
        isize len = (isize)(fuzz_rng(&rng) % 192u);
        for (isize i = 0; i < len; ++i) in_buf[i] = (u8)(fuzz_rng(&rng) & 0xFFu);
        if (len >= 8) {
            u32 mg = 0x55444E4Eu;
            u32 vr = (tc & 1) ? 2u : 1u;
            mem_copy(in_buf, &mg, 4);
            mem_copy(in_buf + 4, &vr, 4);
        }
        (void)mock_vfs_put("/mock/cache/undo/fuzz.ndundo", in_buf, len);
        (void)note_undo_load_disk(d, "/mock/cache/undo/fuzz.ndundo");
    }
    doc_free(d);

    /* 3. Adversarial base_regex_compile + base_regex_find */
    static const char *const kBadRe[] = {
        "(", ")", "[", "[]", "[^]", "\\", "(((", "*abc", "+abc", "?abc",
        "a*+", "[z-a]", "(?:unclosed", "(?x)bad", "([a-z]+)|([0-9]*?)$",
        "^\\b(foo|bar)\\w+\\d*\\s*$", "\xE6\x97\xA5+[\xE6\x97\xA5-\xE8\xAA\x9E]*"
    };
    BaseRegex re;
    BaseRegexSpan caps[BASE_REGEX_MAX_CAPS];
    Str hay = STR("foo123 bar \xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E xyz");
    for (i32 tc = 0; tc < 48 && ok; ++tc) {
        Str pat = STR_EMPTY;
        if (tc < (i32)countof(kBadRe)) {
            pat = str_from_cstr(kBadRe[tc]);
        } else {
            isize plen = 1 + (isize)(fuzz_rng(&rng) % 24u);
            static const char kReCh[] = "ab09.*+?()[]|^$\\dws-?:";
            for (isize i = 0; i < plen; ++i) {
                in_buf[i] = (u8)kReCh[fuzz_rng(&rng) % (sizeof(kReCh) - 1)];
            }
            pat = str_make(in_buf, plen);
        }
        if (base_regex_compile(&re, pat, (tc & 1) ? 1 : 0, perr, ERR_CAP)) {
            i32 ncap = 0;
            if (base_regex_find(&re, hay, 0, 1, 1, caps, &ncap)) {
                if (ncap < 1 || caps[0].start < 0 || caps[0].end < caps[0].start ||
                    caps[0].end > hay.len) {
                    ok = 0;
                }
            }
            base_regex_free(&re);
        }
    }

    /* 4. Adversarial config.ini + IPC batch parser / executor */
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    if (app) {
        note_app_init(app);
        char cfg_path[PATH_CAP];
#ifdef _WIN32
        cstr_fmt(cfg_path, PATH_CAP, "%s\\config.ini", app->config_dir);
#else
        cstr_fmt(cfg_path, PATH_CAP, "%s/config.ini", app->config_dir);
#endif
        static const char *const kBadCfg[] = {
            "theme=99999\nfont_size=-500\ntab_width=0\nword_wrap=bogus\n",
            "margin=99\nfont_size=99999999999999\n====\n\x01\x02\x03\n",
            "[recent]\n/no/newline\0hidden=1"
        };
        for (isize i = 0; i < countof(kBadCfg); ++i) {
            (void)mock_vfs_put(cfg_path, (const u8 *)kBadCfg[i], cstr_len(kBadCfg[i]));
            note_app_load_config(app);
            if (app->tab_width < NOTE_TAB_MIN || app->tab_width > NOTE_TAB_MAX) ok = 0;
        }

        static const char *const kBadBatches[] = {
            "INPUT_TEXT @999999999\nhi",
            "INPUT_TEXT @10\nabc",
            "FIND \"unclosed; END",
            "FIND 'unclosed; END",
            "FIND r\"unclosed; END",
            "INPUT_TEXT @-5\nhi; END",
            "UNKNOWN_CMD 1 2 3; END",
            ";;;; ; ; END",
            "OVERLAY_ADD 999999 -5 999999 bogus \"hi\"; END",
        };
        b32 quit = 0;
        for (isize i = 0; i < countof(kBadBatches); ++i) {
            Str b = str_from_cstr(kBadBatches[i]);
            b32 comp = os_ipc_batch_complete(b.data, b.len);
            if (i < 5 && comp) ok = 0;
            StrBuf ob = sb_from_buf((char *)out_buf, 2048);
            (void)note_agent_exec_batch(app, b, &ob, &quit, 50.0);
        }
        note_app_shutdown(app);
        os_mem_free(app);
    }

    CHECK(ok);
    mock_vfs_reset();
    arena_destroy(&scratch);
    os_mem_free(in_buf);
    os_mem_free(out_buf);
    os_mem_free(ops_buf);
    os_mem_free(mf);
    os_mem_free(d);
}

static void run_fuzz_tests(void) {
    fuzz_utf8_wrap_nav();
    fuzz_all_syntax_tokenizers();
    fuzz_csv_tsv_roundtrip();
    fuzz_untrusted_decoders();
}
