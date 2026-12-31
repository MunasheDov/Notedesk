/*
 * test_clint — Unit & Performance Test Suite for tools/clint/.
 * Runs cleanly under Linux (including ASan + UBSan) and Windows via base/nob.h.
 */

#include "base/nob.h"
#include "tools/clint/clint.h"

#ifdef _WIN32
static f64 now_ms(void) {
    LARGE_INTEGER freq, cnt;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&cnt);
    return (f64)cnt.QuadPart * 1000.0 / (f64)freq.QuadPart;
}
#else
#include <time.h>
static f64 now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (f64)ts.tv_sec * 1000.0 + (f64)ts.tv_nsec / 1000000.0;
}
#endif

static i32 g_pass = 0;
static i32 g_fail = 0;

static void check(b32 cond, const char *name) {
    if (cond) {
        g_pass++;
    } else {
        g_fail++;
        nob_err("FAIL: %s\n", name);
    }
}

static void scan_one(const ClintConfig *cfg, const char *path, const char *src,
                     u32 out_totals[CLINT_RULE_COUNT], StrBuf *report_out) {
    ClintEngine eng;
    clint_engine_init(&eng, cfg);
    clint_engine_scan_buffer(&eng, path, (const u8 *)src, (usize)cstr_len(src), 0);
    clint_engine_finish(&eng);
    for (u32 r = 0; r < CLINT_RULE_COUNT; ++r) out_totals[r] = eng.totals[r];
    if (report_out) clint_format_report(&eng, CLINT_FMT_COMPACT, 0, report_out);
    clint_engine_free(&eng);
}

static void test_path_and_ini(void) {
    check(clint_path_match(STR("build/foo.c"), STR("build/")), "dir prefix match");
    check(clint_path_match(STR("a/build/foo.c"), STR("build/")), "nested dir segment match");
    check(clint_path_match(STR("build"), STR("build/")), "dir itself match");
    check(!clint_path_match(STR("builder/foo.c"), STR("build/")), "dir prefix boundary");
    check(clint_path_match(STR("platform/os_linux_net.c"), STR("platform/os_linux_*")), "glob path match");
    check(clint_path_match(STR("tools/style_check.c"), STR("*.c")), "basename glob match");
    check(clint_path_match(STR("./base/base.h"), STR("base/base.h")), "dot-slash normalized match");

    Arena a = arena_create(KB(16));
    ClintConfig cfg;
    clint_config_default(&cfg);
    const char *ini =
        "# comment\n"
        "[clint]\n"
        "roots = src, tools\n"
        "max_file_lines = 500\n"
        "rep_min_tokens = 24\n"
        "strict_rep = 1\n"
        "forbid_stl = 1\n"
        "[exclude]\n"
        "skip = build/, gen/\n"
        "libc = platform/*, tools/*.c\n"
        "posix = platform/*\n"
        "[boundaries]\n"
        "base/ = app/, secret_\n";
    char ebuf[128];
    StrBuf esb = sb_from_buf(ebuf, (isize)sizeof(ebuf));
    b32 ok = clint_config_load_ini(&a, &cfg, str_from_cstr(ini), &esb);
    check(ok, "ini parses cleanly");
    check(cfg.roots.count == 2 && cfg.max_file_lines == 500 && cfg.rep_min_tokens == 24, "ini scalar values");
    check(cfg.strict_rep == 1 && cfg.forbid_stl == 1, "ini boolean toggles");
    check(cfg.libc_exclude.count == 2 && cfg.posix_exclude.count == 1, "ini exclude lists");
    check(cfg.boundaries.count == 2, "ini boundary rules");

    /* Strict INI validation rejects unknown keys & bad numeric values */
    {
        ClintConfig bad_cfg;
        clint_config_default(&bad_cfg);
        esb.len = 0;
        check(!clint_config_load_ini(&a, &bad_cfg, STR("[clint]\nunknown_key = 1\n"), &esb),
              "ini rejects unknown key in [clint]");
        esb.len = 0;
        check(!clint_config_load_ini(&a, &bad_cfg, STR("[exclude]\nbogus = foo/\n"), &esb),
              "ini rejects unknown key in [exclude]");
        esb.len = 0;
        check(!clint_config_load_ini(&a, &bad_cfg, STR("[clint]\nmax_file_lines = banana\n"), &esb),
              "ini rejects non-integer max_file_lines");
        esb.len = 0;
        check(!clint_config_load_ini(&a, &bad_cfg, STR("[clint]\nstrict_rep = 2\n"), &esb),
              "ini rejects non-boolean strict_rep");
        esb.len = 0;
        check(!clint_config_load_ini(&a, &bad_cfg, STR("roots = src\n"), &esb),
              "ini rejects key outside section");
    }
    arena_destroy(&a);
}

static void test_style_rules(void) {
    Arena a = arena_create(KB(16));
    ClintConfig cfg;
    clint_config_default(&cfg);
    cfg.enabled_rules = CLINT_MASK_STYLE;
    clint_patlist_add(&a, &cfg.type_exclude, STR("base/base.h"));
    clint_patlist_add(&a, &cfg.raw_long_exclude, STR("platform/*"));
    clint_patlist_add(&a, &cfg.magic_exclude, STR("app/test_*"));

    u32 t[CLINT_RULE_COUNT];

    /* 1. Clean code */
    const char *clean =
        "enum { MY_CAP = 64, MY_MASK = 0xFF };\n"
        "static const u32 LUT[4] = { 10, 20, 30, 40 };\n"
        "BASE_STATIC_ASSERT(sizeof(i32) == 4, \"ok\");\n"
        "static inline i32 add_shift(i32 a, i32 b) {\n"
        "    for (i32 i = 0; i < 2; ++i) {\n"
        "        a += (b >> 16) + 1;\n"
        "    }\n"
        "    return a;\n"
        "}\n";
    scan_one(&cfg, "app/clean.c", clean, t, 0);
    u32 sum = 0;
    for (u32 r = 0; r < CLINT_RULE_COUNT; ++r) sum += t[r];
    check(sum == 0, "clean file has 0 style violations");

    /* 2. Legacy types, raw long, cramped comma, multi stmt, magic number */
    const char *bad =
        "uint32_t x = 42;\n"
        "size_t n = 1;\n"
        "unsigned long v = 0;\n"
        "i32 f(i32 a,i32 b) {\n"
        "    a = 1; b = 2;\n"
        "    return a + b;\n"
        "}\n";
    char rbuf[1024];
    StrBuf rsb = sb_from_buf(rbuf, (isize)sizeof(rbuf));
    scan_one(&cfg, "app/bad.c", bad, t, &rsb);
    check(t[CLINT_RULE_LEGACY_TYPES] == 2, "legacy_types detected (2)");
    check(t[CLINT_RULE_RAW_LONG] == 1, "raw_long detected (1)");
    check(t[CLINT_RULE_CRAMPED_COMMA] == 1, "cramped_comma detected (1)");
    check(t[CLINT_RULE_MULTI_STMT] == 1, "multi_stmt detected (1)");
    check(t[CLINT_RULE_MAGIC_NUM] == 1, "magic_num detected (1)");
    check(str_find(str_from_cstr(rbuf), STR("app/bad.c [type=2 long=1 comma=1 multi=1 magic=1]:")) >= 0,
          "compact agent-first report format");

    /* 3. Exempt base.h, raw_long in platform/, magic in app/test_* */
    scan_one(&cfg, "base/base.h", "typedef uint32_t u32;\ntypedef unsigned long usize;\n", t, 0);
    check(t[CLINT_RULE_LEGACY_TYPES] == 0 && t[CLINT_RULE_RAW_LONG] == 0, "type_exclude exempts base.h");

    scan_one(&cfg, "platform/os.c", "unsigned long x = 0;\n", t, 0);
    check(t[CLINT_RULE_RAW_LONG] == 0, "raw_long_exclude exempts platform/");

    scan_one(&cfg, "app/test_foo.c", "i32 x = 12345;\n", t, 0);
    check(t[CLINT_RULE_MAGIC_NUM] == 0, "magic_exclude exempts app/test_*");

    /* 4. Line limit */
    cfg.max_file_lines = 5;
    scan_one(&cfg, "app/big.c", "i32 a;\ni32 b;\ni32 c;\ni32 d;\ni32 e;\n", t, 0);
    check(t[CLINT_RULE_FILE_LINES] == 1, "file_lines flags >= max_file_lines");
    cfg.max_file_lines = CLINT_DEFAULT_MAX_LINES;

    /* 5. Scanner edge-case regressions */
    const char *edge_clean =
        "static const u32 ALLMAN_TBL[] =\n"
        "{\n"
        "    10, 20, 30\n"
        "};\n"
        "const i32 FILE_SCOPE_CONST = 42;\n"
        "void edge_ok(i32 a) {\n"
        "    if (a) { enum { INLINE_ENUM = 42 }; }\n"
        "    for (i32 i = 0; i < 2; ++i) a++;\n"
        "}\n";
    scan_one(&cfg, "app/edge_ok.c", edge_clean, t, 0);
    check(t[CLINT_RULE_MAGIC_NUM] == 0 && t[CLINT_RULE_MULTI_STMT] == 0,
          "allman const table, inline enum, and single-stmt for are clean");

    const char *edge_bad =
        "void edge_bad(i32 a) {\n"
        "    const i32 sneaky = compute(999, 12345);\n"
        "    enum Foo x = 77;\n"
        "    i32 b = 1; ++b;\n"
        "    i32 c = 1; --c;\n"
        "    for (i32 i = 0; i < 2; ++i) { a = 1; b = 2; }\n"
        "}\n";
    scan_one(&cfg, "app/edge_bad.c", edge_bad, t, 0);
    check(t[CLINT_RULE_MAGIC_NUM] == 3, "local const call args & enum var init flagged (3)");
    check(t[CLINT_RULE_MULTI_STMT] == 3, "prefix ++/-- and multi-stmt for body flagged (3)");

    arena_destroy(&a);
}

static void test_libc_posix_boundaries(void) {
    Arena a = arena_create(KB(16));
    ClintConfig cfg;
    clint_config_default(&cfg);
    cfg.enabled_rules = CLINT_MASK_LIBC_POSIX;
    cfg.forbid_stl = 1;
    clint_patlist_add(&a, &cfg.libc_exclude, STR("platform/os_linux_*"));
    clint_patlist_add(&a, &cfg.posix_exclude, STR("platform/*"));
    clint_patlist_add(&a, &cfg.crt_mem_files, STR("platform/os_win32_*"));
    clint_config_add_boundary(&a, &cfg, STR("base/"), STR("app/"));
    clint_config_add_boundary(&a, &cfg, STR("base/"), STR("chan_"));

    u32 t[CLINT_RULE_COUNT];

    const char *bad_app =
        "#include <stdio.h>\n"
        "#include <unistd.h>\n"
        "#include <sys/stat.h>\n"
        "#include <vector>\n"
        "void f(void) {\n"
        "    void *p = malloc(16);\n"
        "    free(p);\n"
        "    void *h = dlopen(\"x\", 0);\n"
        "    int fd = open(\"a\", 0);\n"
        "    close(fd);\n"
        "}\n";
    scan_one(&cfg, "app/viol.c", bad_app, t, 0);
    check(t[CLINT_RULE_LIBC] == 3, "libc header + malloc + free caught (3)");
    check(t[CLINT_RULE_POSIX] == 5, "posix headers + dlopen + open + close caught (5)");
    check(t[CLINT_RULE_BOUNDARY] == 1, "forbid_stl catches <vector>");

    /* Member calls .open() / ->close() / .free() must NOT false-positive */
    const char *members =
        "void g(Obj *o, Obj v) {\n"
        "    o->open(1);\n"
        "    o->close();\n"
        "    v.free();\n"
        "    v.read(0);\n"
        "}\n";
    scan_one(&cfg, "app/ok.c", members, t, 0);
    check(t[CLINT_RULE_LIBC] == 0 && t[CLINT_RULE_POSIX] == 0, "member accesses do not false-positive");

    /* Exclusions work for libc & posix */
    scan_one(&cfg, "platform/os_linux_sys.c", bad_app, t, 0);
    check(t[CLINT_RULE_LIBC] == 0 && t[CLINT_RULE_POSIX] == 0, "libc_exclude & posix_exclude respected");

    /* Win32 CRT mem definitions exempt, calls still flagged */
    const char *win_crt =
        "#include <windows.h>\n"
        "void *memcpy(void *d, const void *s, usize n) { return d; }\n"
        "void f(void) { printf(\"no\"); }\n";
    scan_one(&cfg, "platform/os_win32_window.c", win_crt, t, 0);
    check(t[CLINT_RULE_POSIX] == 0, "posix_exclude exempts <windows.h> in platform/");
    check(t[CLINT_RULE_LIBC] == 1, "crt_mem_files exempts memcpy def but flags printf call");

    /* Boundary rules */
    const char *bad_base =
        "#include \"base/base.h\"\n"
        "#include \"app/foo.h\"\n"
        "#include \"chan_types.h\"\n";
    scan_one(&cfg, "base/bad.h", bad_base, t, 0);
    check(t[CLINT_RULE_BOUNDARY] == 2, "custom boundary rules catch app/ and chan_ in base/");

    /* Case-insensitive Windows/libc headers & indented #include column */
    {
        const char *win_hdrs =
            "#include <Windows.h>\n"
            "#include <STDIO.H>\n"
            "    #include <stdlib.h>\n";
        ClintEngine eng;
        clint_engine_init(&eng, &cfg);
        clint_engine_scan_buffer(&eng, "app/hdrs.c", (const u8 *)win_hdrs, (usize)cstr_len(win_hdrs), 0);
        clint_engine_finish(&eng);
        check(eng.totals[CLINT_RULE_POSIX] == 1 && eng.totals[CLINT_RULE_LIBC] == 2,
              "case-insensitive Windows.h & STDIO.H caught");
        check(eng.diag_count == 3 && eng.diags[2].col == 14,
              "indented #include reports column from line start (14)");
        clint_engine_free(&eng);
    }

    arena_destroy(&a);
}

static void test_repetition_engine(void) {
    ClintConfig cfg;
    clint_config_default(&cfg);
    cfg.enabled_rules = CLINT_MASK_REP;

    const char *fn_a =
        "i32 compute_sum(const i32 *arr, i32 count) {\n"
        "    i32 acc = 0;\n"
        "    for (i32 i = 0; i < count; i++) {\n"
        "        if (arr[i] > 0) {\n"
        "            acc += arr[i] * 2;\n"
        "        } else {\n"
        "            acc -= arr[i];\n"
        "        }\n"
        "    }\n"
        "    return acc;\n"
        "}\n";

    const char *fn_b_renamed =
        "i32 calc_total(const i32 *vals, i32 len) {\n"
        "    i32 sum = 0;\n"
        "    for (i32 k = 0; k < len; k++) {\n"
        "        if (vals[k] > 0) {\n"
        "            sum += vals[k] * 2;\n"
        "        } else {\n"
        "            sum -= vals[k];\n"
        "        }\n"
        "    }\n"
        "    return sum;\n"
        "}\n";

    /* 1. Exact clone */
    {
        ClintEngine eng;
        clint_engine_init(&eng, &cfg);
        clint_engine_scan_buffer(&eng, "a.c", (const u8 *)fn_a, (usize)cstr_len(fn_a), 0);
        clint_engine_scan_buffer(&eng, "b.c", (const u8 *)fn_a, (usize)cstr_len(fn_a), 0);
        clint_engine_finish(&eng);
        check(eng.clone_count == 1 && eng.clones[0].exact == 1, "exact clone detected (single deduped entry)");
        check(!clint_engine_failed(&eng), "advisory mode does not fail exit status");
        clint_engine_free(&eng);
    }

    /* 2. Alpha-renamed 3-way clone clustered into 1 cluster of 3 sites */
    {
        ClintConfig scfg = cfg;
        scfg.strict_rep = 1;
        ClintEngine eng;
        clint_engine_init(&eng, &scfg);
        clint_engine_scan_buffer(&eng, "a.c", (const u8 *)fn_a, (usize)cstr_len(fn_a), 0);
        clint_engine_scan_buffer(&eng, "b.c", (const u8 *)fn_b_renamed, (usize)cstr_len(fn_b_renamed), 0);
        clint_engine_scan_buffer(&eng, "c.c", (const u8 *)fn_b_renamed, (usize)cstr_len(fn_b_renamed), 0);
        clint_engine_finish(&eng);
        char rbuf[1024];
        StrBuf rsb = sb_from_buf(rbuf, (isize)sizeof(rbuf));
        clint_format_report(&eng, CLINT_FMT_COMPACT, 0, &rsb);
        char lbuf[1024];
        StrBuf lsb = sb_from_buf(lbuf, (isize)sizeof(lbuf));
        clint_format_report(&eng, CLINT_FMT_LINE, 0, &lsb);
        check(eng.clone_count == 1 && eng.clones[0].site_count == 3 && eng.clones[0].exact == 0,
              "3-way renamed clone clustered into 1 finding with 3 sites");
        check(clint_engine_failed(&eng), "strict_rep fails exit status on clone");
        check(str_find(str_from_cstr(rbuf), STR("(3x)")) >= 0, "compact report displays (3x) cluster");
        check(str_find(str_from_cstr(lbuf), STR("c.c:")) >= 0, "line report includes 3rd site");
        clint_engine_free(&eng);
    }

    /* 2b. Switch/case dispatch table produces zero false-positive clones */
    {
        const char *sw =
            "i32 map_key(i32 k) {\n"
            "    switch (k) {\n"
            "        case K0: case KP0: return R0;\n"
            "        case K1: case KP1: return R1;\n"
            "        case K2: case KP2: return R2;\n"
            "        case K3: case KP3: return R3;\n"
            "        case K4: case KP4: return R4;\n"
            "        case K5: case KP5: return R5;\n"
            "        case K6: case KP6: return R6;\n"
            "        case K7: case KP7: return R7;\n"
            "        case K8: case KP8: return R8;\n"
            "        case K9: case KP9: return R9;\n"
            "    }\n"
            "    return 0;\n"
            "}\n";
        ClintEngine eng;
        clint_engine_init(&eng, &cfg);
        clint_engine_scan_buffer(&eng, "sw.c", (const u8 *)sw, (usize)cstr_len(sw), 0);
        clint_engine_finish(&eng);
        check(eng.clone_count == 0, "switch/case dispatch table produces 0 clone false positives");
        clint_engine_free(&eng);
    }

    /* 2c. Transitive cluster merge unites (A,B) and (C,D) when (B,C) arrives */
    {
        ClintEngine eng;
        clint_engine_init(&eng, &cfg);
        clint_engine_scan_buffer(&eng, "a.c", (const u8 *)fn_a, (usize)cstr_len(fn_a), 0);
        clint_engine_scan_buffer(&eng, "b.c", (const u8 *)fn_a, (usize)cstr_len(fn_a), 0);
        clint_engine_scan_buffer(&eng, "c.c", (const u8 *)fn_a, (usize)cstr_len(fn_a), 0);
        clint_engine_scan_buffer(&eng, "d.c", (const u8 *)fn_a, (usize)cstr_len(fn_a), 0);
        u32 n = (u32)eng.files[0].ntoks;
        clint_record_clone(&eng, 0u, 0u, 1u, 0u, n, 1);
        clint_record_clone(&eng, 2u, 0u, 3u, 0u, n, 1);
        check(eng.clone_count == 2, "two disjoint clusters before bridge");
        clint_record_clone(&eng, 1u, 0u, 2u, 0u, n, 1);
        check(eng.clone_count == 1 && eng.clones[0].site_count == 4,
              "transitive bridge merges into single 4-site cluster");
        clint_engine_free(&eng);
    }

    /* 3. Zero false positives on includes, enums, data tables, structs, generated files */
    {
        const char *noise =
            "#pragma once\n"
            "#include <stdio.h>\n"
            "#include <stdlib.h>\n"
            "enum Noise { N0 = 0, N1 = 1, N2 = 2, N3 = 3, N4 = 4, N5 = 5, N6 = 6, N7 = 7, N8 = 8, N9 = 9 };\n"
            "static const u32 TBL[] = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20 };\n"
            "struct S { u8 a; u8 b; u16 c; u32 d; u64 e; i8 f; i16 g; i32 h; i64 i; f32 j; f64 k; };\n"
            "static inline i32 t1(i32 x) { return x + 1; }\n"
            "static inline i32 t2(i32 x) { return x + 2; }\n"
            "static inline i32 t3(i32 x) { return x + 3; }\n"
            "static inline i32 t4(i32 x) { return x + 4; }\n";
        ClintEngine eng;
        clint_engine_init(&eng, &cfg);
        clint_engine_scan_buffer(&eng, "n1.h", (const u8 *)noise, (usize)cstr_len(noise), 0);
        clint_engine_scan_buffer(&eng, "n2.h", (const u8 *)noise, (usize)cstr_len(noise), 0);
        clint_engine_finish(&eng);
        check(eng.clone_count == 0, "zero false positives on noise/data/tiny fns");
        clint_engine_free(&eng);
    }

    /* 4. Git-diff delta filtering suppresses pre-existing clones, catches new clones */
    {
        ClintEngine eng;
        clint_engine_init(&eng, &cfg);
        clint_engine_scan_buffer(&eng, "a.c", (const u8 *)fn_a, (usize)cstr_len(fn_a), 0);
        clint_engine_scan_buffer(&eng, "b.c", (const u8 *)fn_a, (usize)cstr_len(fn_a), 1);
        /* Pre-existing identical b.c in base -> delta = 0 -> suppressed */
        clint_engine_add_git_base_blob(&eng, (const u8 *)fn_a, (usize)cstr_len(fn_a));
        u32 added[4] = { 2, 3, 4, 5 };
        clint_engine_mark_added_lines(&eng, "b.c", added, 4u);
        clint_engine_finish(&eng);
        check(eng.clone_count == 0, "git-diff mode suppresses pre-existing clone");
        clint_engine_free(&eng);
    }
    {
        ClintEngine eng;
        clint_engine_init(&eng, &cfg);
        clint_engine_scan_buffer(&eng, "a.c", (const u8 *)fn_a, (usize)cstr_len(fn_a), 0);
        clint_engine_scan_buffer(&eng, "b.c", (const u8 *)fn_a, (usize)cstr_len(fn_a), 1);
        /* Base blob was empty/different -> delta > 0 -> reported! */
        const char *old_b = "i32 stub(void) { return 0; }\n";
        clint_engine_add_git_base_blob(&eng, (const u8 *)old_b, (usize)cstr_len(old_b));
        u32 added[4] = { 2, 3, 4, 5 };
        clint_engine_mark_added_lines(&eng, "b.c", added, 4u);
        clint_engine_finish(&eng);
        check(eng.clone_count == 1, "git-diff mode flags newly added clone");
        clint_engine_free(&eng);
    }
}

static void test_fused_benchmark_50k(void) {
    ClintConfig cfg;
    clint_config_default(&cfg);
    cfg.enabled_rules = CLINT_MASK_ALL;

    /* Build 20 in-memory files (~50,000 tokens total) and scan with ALL rules fused */
    char *file_bufs[20];
    usize file_lens[20];
    char names[20][32];
    for (i32 f = 0; f < 20; ++f) {
        cstr_fmt(names[f], (isize)sizeof(names[f]), "src/mod_%02d.c", f);
        usize cap = 32768u;
        file_bufs[f] = (char *)os_mem_alloc(cap);
        StrBuf sb = sb_from_buf(file_bufs[f], (isize)cap);
        for (i32 fn = 0; fn < 25; ++fn) {
            sb_fmt(&sb,
                "static i32 fn_%d_%d(i32 a, i32 b, i32 c) {\n"
                "    i32 s = a + %d;\n"
                "    for (i32 i = 0; i < b; i++) {\n"
                "        if ((i + %d) & 1) { s += c * %d; } else { s -= i + %d; }\n"
                "    }\n"
                "    switch (s & 3) {\n"
                "        case 0: return s + %d;\n"
                "        case 1: return s - %d;\n"
                "        default: return s ^ %d;\n"
                "    }\n"
                "}\n",
                f, fn, f * 100 + fn, fn, f + 3, fn + 7, f + 1, fn + 2, f ^ fn);
        }
        file_lens[f] = (usize)sb.len;
    }

    f64 t0 = now_ms();
    ClintEngine eng;
    clint_engine_init(&eng, &cfg);
    for (i32 f = 0; f < 20; ++f) {
        clint_engine_scan_buffer(&eng, names[f], (const u8 *)file_bufs[f], file_lens[f], 0);
    }
    clint_engine_finish(&eng);
    f64 ms = now_ms() - t0;

    usize total_toks = 0u;
    for (usize i = 0; i < eng.file_count; ++i) total_toks += eng.files[i].ntoks;
    nob_print("BENCH: %u files, %u tokens (all rules fused) in %.2f ms\n",
              (u32)eng.file_count, (u32)total_toks, ms);
#if defined(__SANITIZE_ADDRESS__)
    f64 ms_limit = 1000.0;
#else
    f64 ms_limit = 200.0;
#endif
    check(total_toks > 45000u && ms < ms_limit, "50k-token fused scan within budget");

    clint_engine_free(&eng);
    for (i32 f = 0; f < 20; ++f) os_mem_free(file_bufs[f]);
}

int main(void) {
    test_path_and_ini();
    test_style_rules();
    test_libc_posix_boundaries();
    test_repetition_engine();
    test_fused_benchmark_50k();
    nob_print("test_clint: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
