/* Headless core unit tests: Linux Release/ASan+UBSan and CRT-free Win64. */
#include "base/base.h"
#include "base/base_updater.h"
#include "app/note_types.h"
#include "app/note_doc.h"
#include "app/note_undo.h"
#include "app/note_wrap.h"
#include "app/note_syntax.h"
#include "app/note_ui.h"
#include "app/note_commands.h"
#include "app/note_preview.h"
#include "app/note_jobs.h"

#ifdef _WIN32
#include <windows.h>

__attribute__((used, optimize("no-tree-loop-distribute-patterns")))
void *memcpy(void *dst, const void *src, usize n) {
    u8 *d = (u8 *)dst;
    const u8 *s = (const u8 *)src;
    for (usize i = 0; i < n; ++i) d[i] = s[i];
    return dst;
}

__attribute__((used, optimize("no-tree-loop-distribute-patterns")))
void *memset(void *dst, i32 v, usize n) {
    u8 *d = (u8 *)dst;
    for (usize i = 0; i < n; ++i) d[i] = (u8)v;
    return dst;
}

__attribute__((used, optimize("no-tree-loop-distribute-patterns")))
void *memmove(void *dst, const void *src, usize n) {
    u8 *d = (u8 *)dst;
    const u8 *s = (const u8 *)src;
    if (d < s) {
        for (usize i = 0; i < n; ++i) d[i] = s[i];
    } else if (d > s) {
        for (usize i = n; i > 0; --i) d[i - 1] = s[i - 1];
    }
    return dst;
}

__attribute__((used, optimize("no-tree-loop-distribute-patterns")))
i32 memcmp(const void *a, const void *b, usize n) {
    const u8 *x = (const u8 *)a;
    const u8 *y = (const u8 *)b;
    for (usize i = 0; i < n; ++i) {
        if (x[i] != y[i]) return (i32)x[i] - (i32)y[i];
    }
    return 0;
}

__attribute__((naked, used))
void ___chkstk_ms(void) {
    __asm__ volatile(
        "pushq %%rcx\n\t"
        "pushq %%rax\n\t"
        "cmpq  $0x1000, %%rax\n\t"
        "lea   24(%%rsp), %%rcx\n\t"
        "jb    2f\n\t"
        "1:\n\t"
        "subq  $0x1000, %%rcx\n\t"
        "orq   $0, (%%rcx)\n\t"
        "subq  $0x1000, %%rax\n\t"
        "cmpq  $0x1000, %%rax\n\t"
        "ja    1b\n\t"
        "2:\n\t"
        "subq  %%rax, %%rcx\n\t"
        "orq   $0, (%%rcx)\n\t"
        "popq  %%rax\n\t"
        "popq  %%rcx\n\t"
        "ret\n\t"
        :::
    );
}

static void *test_raw_alloc(usize size) { return HeapAlloc(GetProcessHeap(), 0, size ? size : 1); }

static void *test_raw_calloc(usize count, usize elem_size) {
    usize total = count * elem_size;
    return HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, total ? total : 1);
}

static void *test_raw_realloc(void *ptr, usize size) {
    return HeapReAlloc(GetProcessHeap(), 0, ptr, size ? size : 1);
}

static void test_raw_free(void *ptr) {
    if (ptr) HeapFree(GetProcessHeap(), 0, ptr);
}

static void test_write_stream(b32 is_err, const char *s, isize n) {
    HANDLE h = GetStdHandle(is_err ? STD_ERROR_HANDLE : STD_OUTPUT_HANDLE);
    DWORD w = 0;
    if (h && h != INVALID_HANDLE_VALUE && n > 0) WriteFile(h, s, (DWORD)n, &w, 0);
}
#else
#include <stdlib.h>
#include <unistd.h>

static void *test_raw_alloc(usize size) { return malloc(size ? size : 1); }
static void *test_raw_calloc(usize count, usize elem_size) { return calloc(count ? count : 1, elem_size ? elem_size : 1); }
static void *test_raw_realloc(void *ptr, usize size) { return realloc(ptr, size ? size : 1); }
static void  test_raw_free(void *ptr) { free(ptr); }

static void test_write_stream(b32 is_err, const char *s, isize n) {
    if (n > 0) {
        isize r = write(is_err ? 2 : 1, s, (usize)n);
        (void)r;
    }
}
#endif

static i64 g_mock_oom_countdown = 0; /* >0: fail when decrement reaches 0 */
static b32 g_mock_oom_sticky    = 0; /* 1: keep failing after hitting 0 */
static i64 g_mock_alloc_live    = 0; /* exact live non-null heap alloc count */

static b32 test_mock_oom_should_fail(void) {
    if (g_mock_oom_countdown > 0) {
        g_mock_oom_countdown--;
        if (g_mock_oom_countdown == 0) return 1;
    } else if (g_mock_oom_sticky) {
        return 1;
    }
    return 0;
}

void *os_mem_alloc(usize size) {
    if (test_mock_oom_should_fail()) return 0;
    void *p = test_raw_alloc(size);
    if (p) g_mock_alloc_live++;
    return p;
}

void *os_mem_calloc(usize count, usize elem_size) {
    if (test_mock_oom_should_fail()) return 0;
    void *p = test_raw_calloc(count, elem_size);
    if (p) g_mock_alloc_live++;
    return p;
}

void *os_mem_realloc(void *ptr, usize size) {
    if (!ptr) return os_mem_alloc(size);
    if (test_mock_oom_should_fail()) return 0;
    return test_raw_realloc(ptr, size);
}

void os_mem_free(void *ptr) {
    if (!ptr) return;
    g_mock_alloc_live--;
    test_raw_free(ptr);
}

static void test_log(b32 is_err, const char *fmt, ...) BASE_PRINTF(2, 3);
static void test_log(b32 is_err, const char *fmt, ...) {
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    isize n = cstr_vfmt(buf, (isize)sizeof(buf), fmt, ap);
    va_end(ap);
    if (n > 0) test_write_stream(is_err, buf, isize_min(n, (isize)sizeof(buf) - 1));
}

static i32 g_tests_run    = 0;
static i32 g_tests_failed = 0;

#define CHECK(cond) do { \
    g_tests_run++; \
    if (!(cond)) { \
        test_log(1, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        g_tests_failed++; \
    } \
} while (0)

#include "app/test_mocks.h"

/* ---- Shared Test Helpers ---- */

static b32 doc_equals(const NoteDoc *d, const char *expected) {
    isize elen = cstr_len(expected);
    if (d->total_bytes != (i64)elen) return 0;
    if (elen == 0) return 1;
    u8 *buf = (u8 *)os_mem_alloc((usize)elen);
    if (!buf) return 0;
    i64 got = doc_read_bytes(d, 0, buf, (i64)elen);
    b32 eq = (got == (i64)elen) && mem_eq(buf, expected, (usize)elen);
    os_mem_free(buf);
    return eq;
}

static b32 vfs_equals(const char *path, const u8 *expected, isize elen) {
    u8 *data = 0;
    isize len = 0;
    if (!os_fs_read_file(path, 16 * 1024 * 1024, &data, &len)) return 0;
    b32 eq = (len == elen) && (elen == 0 || mem_eq(data, expected, (usize)elen));
    os_mem_free(data);
    return eq;
}

/* ---- 1. Piece Table & Arbitrary-Size Mmap ---- */

static void test_piece_table_and_large_mmap(void) {
    mock_vfs_reset();
    NoteDoc d;
    doc_init(&d);

    /* Empty file */
    CHECK(mock_vfs_put("/empty.txt", (const u8 *)"", 0));
    char err[ERR_CAP];
    CHECK(doc_open_file(&d, "/empty.txt", err, ERR_CAP));
    CHECK(d.total_bytes == 0);
    CHECK(doc_total_lines(&d) == 1);
    CHECK(d.fully_indexed == 1);
    CHECK(d.has_bom == 0);
    CHECK(d.eol == NOTE_EOL_LF);

    /* Small UTF-8 file */
    const char *small_txt = "alpha\nbeta\ngamma";
    CHECK(mock_vfs_put("/small.txt", (const u8 *)small_txt, cstr_len(small_txt)));
    CHECK(doc_open_file(&d, "/small.txt", err, ERR_CAP));
    CHECK(doc_equals(&d, small_txt));
    CHECK(doc_total_lines(&d) == 3);
    CHECK(d.has_bom == 0);
    CHECK(d.eol == NOTE_EOL_LF);

    /* UTF-8 BOM + CRLF file round-trip */
    const u8 bom_crlf[] = "\xEF\xBB\xBF" "first\r\nsecond\r\n";
    isize bom_len = (isize)sizeof(bom_crlf) - 1;
    CHECK(mock_vfs_put("/bom.txt", bom_crlf, bom_len));
    CHECK(doc_open_file(&d, "/bom.txt", err, ERR_CAP));
    CHECK(d.has_bom == 1);
    CHECK(d.eol == NOTE_EOL_CRLF);
    CHECK(doc_total_lines(&d) == 3);
    CHECK(doc_equals(&d, "first\r\nsecond\r\n"));
    doc_move_cursor(&d, 5, 0);
    CHECK(doc_insert_text(&d, STR("!"), 1.0, 0));
    CHECK(doc_save_file(&d, "/bom.txt", err, ERR_CAP));
    const u8 bom_expect[] = "\xEF\xBB\xBF" "first!\r\nsecond\r\n";
    CHECK(vfs_equals("/bom.txt", bom_expect, (isize)sizeof(bom_expect) - 1));
    CHECK(d.dirty == 0);
    CHECK(d.has_bom == 1);
    CHECK(d.eol == NOTE_EOL_CRLF);

    /* 5 MiB synthetic file (> NOTE_SYNC_INDEX_LIMIT = 4 MiB) */
    const i64 line_len = 32;
    const i64 line_cnt = 163840;
    const isize big_size = (isize)(line_len * line_cnt);
    u8 *big = (u8 *)os_mem_alloc((usize)big_size);
    CHECK(big != 0);
    for (i64 i = 0; i < line_cnt; ++i) {
        u8 *dst = big + i * line_len;
        mem_set(dst, 'a' + (i32)(i % 26), (usize)(line_len - 1));
        dst[line_len - 1] = '\n';
    }
    CHECK(mock_vfs_put("/big5mb.log", big, big_size));
    os_mem_free(big);

    g_mock_prefetch_calls = 0;
    CHECK(doc_open_file(&d, "/big5mb.log", err, ERR_CAP));
    CHECK(g_mock_prefetch_calls >= 2);
    CHECK(d.total_bytes == (i64)big_size);
    CHECK(d.fully_indexed == 0);
    CHECK(d.piece_count >= 5);

    /* Immediate EOF jump before full indexing */
    i64 est_lines = doc_total_lines(&d);
    CHECK(est_lines == line_cnt + 1);
    i64 ls = 0;
    i64 le = 0;
    i64 ln = 0;
    doc_line_bounds(&d, est_lines - 1, &ls, &le, &ln);
    CHECK(ls == (i64)big_size);
    CHECK(le == (i64)big_size);
    doc_line_bounds(&d, est_lines - 2, &ls, &le, &ln);
    CHECK(ls == (i64)big_size - line_len);
    CHECK(le == (i64)big_size - 1);

    /* Edit at start & end while lazily indexed */
    doc_move_cursor(&d, 0, 0);
    CHECK(doc_insert_text(&d, STR("HEAD:"), 2.0, 0));
    doc_move_cursor(&d, d.total_bytes, 0);
    CHECK(doc_insert_text(&d, STR(":TAIL"), 2.1, 0));
    CHECK(d.total_bytes == (i64)big_size + 10);

    /* Run incremental background indexing to completion */
    i32 steps = 0;
    while (!d.fully_indexed && steps < 64) {
        b32 did = doc_index_step(&d, NOTE_PIECE_CHUNK_BYTES);
        if (did) steps++;
    }
    CHECK(d.fully_indexed == 1);
    CHECK(steps >= 2);
    CHECK(doc_total_lines(&d) == line_cnt + 1);

    /* Stream-save & verify exact byte integrity */
    CHECK(doc_save_file(&d, "/big5mb_out.log", err, ERR_CAP));
    MockVfsFile *saved = mock_vfs_find("/big5mb_out.log");
    CHECK(saved != 0);
    CHECK(saved && saved->len == big_size + 10);
    CHECK(saved && mem_eq(saved->data, "HEAD:", 5));
    CHECK(saved && mem_eq(saved->data + saved->len - 5, ":TAIL", 5));
    CHECK(saved && saved->data[5 + 31] == '\n');
    CHECK(saved && saved->data[5 + line_len * 50000] == (u8)('a' + (50000 % 26)));

    doc_free(&d);
    CHECK(g_mock_open_maps == 0);
    mock_vfs_reset();
}

/* ---- 2. All Movement & Editing Chords ---- */

static void test_movement_and_editing_chords(void) {
    NoteDoc d;
    doc_init(&d);

    /* Typing + backspace + delete */
    CHECK(doc_insert_text(&d, STR("hello world"), 1.0, 1));
    CHECK(doc_equals(&d, "hello world"));
    CHECK(doc_backspace(&d, 0, 0, 2.0));
    CHECK(doc_equals(&d, "hello worl"));
    doc_move_cursor(&d, 5, 0);
    CHECK(doc_delete(&d, 0, 3.0));
    CHECK(doc_equals(&d, "helloworl"));

    /* Word left/right, word backspace/delete, delete to line start */
    doc_set_text_mem(&d, STR("one two three four"));
    doc_move_cursor(&d, d.total_bytes, 0);
    CHECK(doc_word_left(&d, d.cursor) == 14);
    CHECK(doc_word_right(&d, 0) == 3);
    CHECK(doc_backspace(&d, 1, 0, 4.0));
    CHECK(doc_equals(&d, "one two three "));
    doc_move_cursor(&d, 0, 0);
    CHECK(doc_delete(&d, 1, 5.0));
    CHECK(doc_equals(&d, " two three "));
    doc_move_cursor(&d, 5, 0);
    CHECK(doc_backspace(&d, 0, 1, 6.0));
    CHECK(doc_equals(&d, "three "));

    /* Smart Home toggle, End, Select All, Select Line */
    doc_set_text_mem(&d, STR("    indented line\nsecond"));
    doc_move_cursor(&d, 10, 0);
    doc_move_home(&d, 0);
    CHECK(d.cursor == 4);
    doc_move_home(&d, 0);
    CHECK(d.cursor == 0);
    doc_move_home(&d, 0);
    CHECK(d.cursor == 4);
    doc_move_end(&d, 0);
    CHECK(d.cursor == 17);
    doc_select_line(&d);
    i64 lo = 0;
    i64 hi = 0;
    CHECK(doc_sel_range(&d, &lo, &hi) && lo == 0 && hi == 18);
    doc_select_all(&d);
    CHECK(doc_sel_range(&d, &lo, &hi) && lo == 0 && hi == d.total_bytes);

    /* Enter with auto-indent, Ctrl+Enter (below), Ctrl+Shift+Enter (above) */
    doc_set_text_mem(&d, STR("  foo"));
    doc_move_cursor(&d, 5, 0);
    CHECK(doc_insert_newline(&d, 1, 7.0));
    CHECK(doc_equals(&d, "  foo\n  "));
    CHECK(d.cursor == 8);
    CHECK(doc_insert_text(&d, STR("bar"), 7.1, 0));
    doc_move_cursor(&d, 3, 0);
    CHECK(doc_insert_line_rel(&d, 0, 1, 8.0));
    CHECK(doc_equals(&d, "  foo\n  \n  bar"));
    CHECK(d.cursor == 8);
    doc_move_cursor(&d, 3, 0);
    CHECK(doc_insert_line_rel(&d, 1, 1, 9.0));
    CHECK(doc_equals(&d, "  \n  foo\n  \n  bar"));
    CHECK(d.cursor == 2);

    /* Tab / Shift+Tab single-line & multi-line block indent/outdent (spaces & tabs) */
    doc_set_text_mem(&d, STR("a\nb\nc"));
    doc_move_cursor(&d, 0, 0);
    CHECK(doc_indent_selection(&d, 0, 4, 1, 10.0));
    CHECK(doc_equals(&d, "    a\nb\nc"));
    CHECK(doc_indent_selection(&d, 1, 4, 1, 10.5));
    CHECK(doc_equals(&d, "a\nb\nc"));
    doc_select_all(&d);
    CHECK(doc_indent_selection(&d, 0, 2, 1, 11.0));
    CHECK(doc_equals(&d, "  a\n  b\n  c"));
    CHECK(doc_indent_selection(&d, 1, 2, 1, 11.5));
    CHECK(doc_equals(&d, "a\nb\nc"));
    doc_select_all(&d);
    CHECK(doc_indent_selection(&d, 0, 4, 0, 12.0));
    CHECK(doc_equals(&d, "\ta\n\tb\n\tc"));
    CHECK(doc_indent_selection(&d, 1, 4, 0, 12.5));
    CHECK(doc_equals(&d, "a\nb\nc"));

    /* Duplicate line/selection, Delete line, Move lines up/down */
    doc_set_text_mem(&d, STR("aa\nbb\ncc"));
    doc_move_cursor(&d, 4, 0);
    CHECK(doc_duplicate_selection_or_line(&d, 13.0));
    CHECK(doc_equals(&d, "aa\nbb\nbb\ncc"));
    doc_move_cursor(&d, 0, 0);
    doc_move_cursor(&d, 2, 1);
    CHECK(doc_duplicate_selection_or_line(&d, 13.5));
    CHECK(doc_equals(&d, "aaaa\nbb\nbb\ncc"));
    doc_move_cursor(&d, 6, 0);
    CHECK(doc_delete_line(&d, 14.0));
    CHECK(doc_equals(&d, "aaaa\nbb\ncc"));
    doc_move_cursor(&d, 5, 0);
    CHECK(doc_move_lines(&d, -1, 14.5));
    CHECK(doc_equals(&d, "bb\naaaa\ncc"));
    CHECK(doc_move_lines(&d, 1, 15.0));
    CHECK(doc_equals(&d, "aaaa\nbb\ncc"));

    /* Toggle line comment (single & multi-line) */
    doc_set_text_mem(&d, STR("  int x = 1;\n  int y = 2;"));
    doc_select_all(&d);
    CHECK(doc_toggle_line_comment(&d, STR("//"), 16.0));
    CHECK(doc_equals(&d, "  // int x = 1;\n  // int y = 2;"));
    CHECK(doc_toggle_line_comment(&d, STR("//"), 16.5));
    CHECK(doc_equals(&d, "  int x = 1;\n  int y = 2;"));

    /* Paste with CRLF / CR normalization */
    doc_set_text_mem(&d, STR("X"));
    d.eol = NOTE_EOL_LF;
    doc_move_cursor(&d, 1, 0);
    CHECK(doc_paste_text(&d, STR("1\r\n2\r3"), 17.0));
    CHECK(doc_equals(&d, "X1\n2\n3"));
    d.eol = NOTE_EOL_CRLF;
    doc_move_cursor(&d, d.total_bytes, 0);
    CHECK(doc_paste_text(&d, STR("\n4\r5"), 17.5));
    CHECK(doc_equals(&d, "X1\n2\n3\r\n4\r\n5"));

    doc_free(&d);
}

/* ---- 3. CJK Support & Intelligent Word Wrap ---- */

static void test_cjk_and_word_wrap(void) {
    NoteDoc d;
    doc_init(&d);

    /* Mixed ASCII + Kanji + Hiragana + Katakana + Hangul + 4-byte Emoji */
    const char *mix = "hi日本語ひらがなカタカナ한국어\xF0\x9F\x9A\x80!";
    doc_set_text_mem(&d, str_from_cstr(mix));

    /* Forward UTF-8 stepping visits exact codepoint boundaries */
    i64 expected_offs[] = {
        0, 1, 2, 5, 8, 11, 14, 17, 20, 23, 26, 29, 32, 35, 38, 41, 44, 48, 49
    };
    i64 pos = 0;
    for (isize i = 0; i < countof(expected_offs) - 1; ++i) {
        CHECK(pos == expected_offs[i]);
        pos = doc_step_right(&d, pos);
    }
    CHECK(pos == expected_offs[countof(expected_offs) - 1]);
    for (isize i = countof(expected_offs) - 1; i > 0; --i) {
        CHECK(pos == expected_offs[i]);
        pos = doc_step_left(&d, pos);
    }
    CHECK(pos == 0);

    /* CJK word boundaries across script classes */
    CHECK(doc_word_right(&d, 0) == 2);
    CHECK(doc_word_right(&d, 2) == 11);
    CHECK(doc_word_right(&d, 11) == 23);
    CHECK(doc_word_right(&d, 23) == 35);
    CHECK(doc_word_right(&d, 35) == 44);
    CHECK(doc_word_left(&d, 44) == 35);
    CHECK(doc_word_left(&d, 35) == 23);
    CHECK(doc_word_left(&d, 23) == 11);
    CHECK(doc_word_left(&d, 11) == 2);

    i64 lo = 0;
    i64 hi = 0;
    doc_expand_word_at(&d, 5, &lo, &hi);
    CHECK(lo == 2 && hi == 11);
    doc_expand_word_at(&d, 14, &lo, &hi);
    CHECK(lo == 11 && hi == 23);
    doc_expand_word_at(&d, 38, &lo, &hi);
    CHECK(lo == 35 && hi == 44);

    /* Tab advance & span measurement with deterministic 8px ASCII / 16px CJK */
    CHECK(note_tab_advance_px(0, 8, 4) == 32);
    CHECK(note_tab_advance_px(8, 8, 4) == 24);
    CHECK(note_measure_span_px(STR("a\tb"), 0, 3, 0, OS_FONT_MONO, 15, 4) == 40);
    CHECK(note_measure_span_px(STR("日本"), 0, 6, 0, OS_FONT_MONO, 15, 4) == 32);
    CHECK(note_byte_from_x_px(STR("日本"), 0, 6, 15, OS_FONT_MONO, 15, 4) == 3);

    /* Word wrap: English word boundary (8px per char, max_w = 80px = 10 chars) */
    NoteWrapSeg segs[16];
    Str eng = STR("hello world again");
    i32 n = note_wrap_line(eng, OS_FONT_MONO, 15, 4, 80, segs, 16);
    CHECK(n == 3);
    CHECK(str_eq(str_slice(eng, segs[0].start, segs[0].end), STR("hello ")));
    CHECK(str_eq(str_slice(eng, segs[1].start, segs[1].end), STR("world ")));
    CHECK(str_eq(str_slice(eng, segs[2].start, segs[2].end), STR("again")));

    /* Oversized unbroken English token falls back to codepoint split */
    Str long_tok = STR("abcdefghijkl");
    n = note_wrap_line(long_tok, OS_FONT_MONO, 15, 4, 40, segs, 16);
    CHECK(n == 3);
    CHECK(segs[0].end - segs[0].start == 5);
    CHECK(segs[1].end - segs[1].start == 5);
    CHECK(segs[2].end - segs[2].start == 2);

    /* Punctuation break opportunity ('/') */
    Str path_s = STR("alpha/beta/gamma");
    n = note_wrap_line(path_s, OS_FONT_MONO, 15, 4, 88, segs, 16);
    CHECK(n == 2);
    CHECK(str_eq(str_slice(path_s, segs[0].start, segs[0].end), STR("alpha/beta/")));
    CHECK(str_eq(str_slice(path_s, segs[1].start, segs[1].end), STR("gamma")));

    /* CJK clean character wrap + kinsoku prohibited line-start ('。') */
    /* 4 CJK chars = 64px; max_w = 48px (3 chars): "日本語。" must NOT start next line with "。"! */
    Str jp_stop = STR("日本語。");
    n = note_wrap_line(jp_stop, OS_FONT_MONO, 15, 4, 48, segs, 16);
    CHECK(n == 2);
    CHECK(str_eq(str_slice(jp_stop, segs[0].start, segs[0].end), STR("日本")));
    CHECK(str_eq(str_slice(jp_stop, segs[1].start, segs[1].end), STR("語。")));

    /* CJK kinsoku prohibited line-start ('」') */
    Str jp_close = STR("日本語」");
    n = note_wrap_line(jp_close, OS_FONT_MONO, 15, 4, 48, segs, 16);
    CHECK(n == 2);
    CHECK(str_eq(str_slice(jp_close, segs[0].start, segs[0].end), STR("日本")));
    CHECK(str_eq(str_slice(jp_close, segs[1].start, segs[1].end), STR("語」")));

    /* CJK kinsoku prohibited line-end ('「'): "日本「語" at 48px must NOT orphan "「" on line 0 */
    Str jp_open = STR("日本「語");
    n = note_wrap_line(jp_open, OS_FONT_MONO, 15, 4, 48, segs, 16);
    CHECK(n == 2);
    CHECK(str_eq(str_slice(jp_open, segs[0].start, segs[0].end), STR("日本")));
    CHECK(str_eq(str_slice(jp_open, segs[1].start, segs[1].end), STR("「語")));

    doc_free(&d);
}

/* ---- 4. Utilities & Find/Replace ---- */

static void test_utilities_and_find_replace(void) {
    mock_vfs_reset();
    NoteDoc d;
    doc_init(&d);
    char err[ERR_CAP];

    /* EOL conversion LF -> CRLF -> CR -> LF + saved byte verification */
    doc_set_text_mem(&d, STR("a\nb\nc"));
    CHECK(doc_convert_eol(&d, NOTE_EOL_CRLF, 1.0));
    CHECK(doc_equals(&d, "a\r\nb\r\nc"));
    CHECK(doc_save_file(&d, "/eol.txt", err, ERR_CAP));
    CHECK(vfs_equals("/eol.txt", (const u8 *)"a\r\nb\r\nc", 7));

    CHECK(doc_convert_eol(&d, NOTE_EOL_CR, 2.0));
    CHECK(doc_equals(&d, "a\rb\rc"));
    CHECK(doc_save_file(&d, "/eol.txt", err, ERR_CAP));
    CHECK(vfs_equals("/eol.txt", (const u8 *)"a\rb\rc", 5));

    CHECK(doc_convert_eol(&d, NOTE_EOL_LF, 3.0));
    CHECK(doc_equals(&d, "a\nb\nc"));
    CHECK(doc_save_file(&d, "/eol.txt", err, ERR_CAP));
    CHECK(vfs_equals("/eol.txt", (const u8 *)"a\nb\nc", 5));

    /* Trim trailing whitespace */
    doc_set_text_mem(&d, STR("  keep   \t\nline2\t \n  \nend "));
    CHECK(doc_trim_trailing_whitespace(&d, 4.0));
    CHECK(doc_equals(&d, "  keep\nline2\n\nend"));

    /* Sort lines ascending & descending */
    doc_set_text_mem(&d, STR("cherry\napple\nbanana"));
    CHECK(doc_sort_lines(&d, 0, 5.0));
    CHECK(doc_equals(&d, "apple\nbanana\ncherry"));
    CHECK(doc_sort_lines(&d, 1, 6.0));
    CHECK(doc_equals(&d, "cherry\nbanana\napple"));

    /* Case conversion UPPER / lower / Title */
    doc_set_text_mem(&d, STR("hello WORLD 42test"));
    doc_select_all(&d);
    CHECK(doc_transform_case(&d, NOTE_CASE_UPPER, 7.0));
    CHECK(doc_equals(&d, "HELLO WORLD 42TEST"));
    doc_select_all(&d);
    CHECK(doc_transform_case(&d, NOTE_CASE_LOWER, 8.0));
    CHECK(doc_equals(&d, "hello world 42test"));
    doc_select_all(&d);
    CHECK(doc_transform_case(&d, NOTE_CASE_TITLE, 9.0));
    CHECK(doc_equals(&d, "Hello World 42test"));

    /* Find next/prev (case-sensitive & insensitive, wrap-around) + Count + Replace */
    doc_set_text_mem(&d, STR("Foo bar foo BAR foo"));
    CHECK(doc_count_matches(&d, STR("foo"), 1, 100) == 2);
    CHECK(doc_count_matches(&d, STR("foo"), 0, 100) == 3);

    i64 lo = 0;
    i64 hi = 0;
    CHECK(doc_find_next(&d, STR("foo"), 0, 1, 0, &lo, &hi) && lo == 8 && hi == 11);
    CHECK(doc_find_next(&d, STR("foo"), 11, 1, 0, &lo, &hi) && lo == 16 && hi == 19);
    CHECK(doc_find_next(&d, STR("foo"), 19, 1, 0, &lo, &hi) && lo == 8 && hi == 11);
    CHECK(doc_find_next(&d, STR("foo"), 0, 0, 0, &lo, &hi) && lo == 0 && hi == 3);
    CHECK(doc_find_next(&d, STR("foo"), 8, 0, 1, &lo, &hi) && lo == 0 && hi == 3);
    CHECK(doc_find_next(&d, STR("foo"), 0, 0, 1, &lo, &hi) && lo == 16 && hi == 19);

    /* Replace current */
    doc_move_cursor(&d, 0, 0);
    doc_move_cursor(&d, 3, 1);
    CHECK(doc_replace_current(&d, STR("foo"), STR("baz"), 0, 10.0));
    CHECK(doc_equals(&d, "baz bar foo BAR foo"));

    /* Replace All in a single undo group */
    i32 depth_before = note_doc_undo_depth(&d);
    i32 rep_n = doc_replace_all(&d, STR("foo"), STR("qux"), 0, 11.0);
    CHECK(rep_n == 2);
    CHECK(doc_equals(&d, "baz bar qux BAR qux"));
    CHECK(note_doc_undo_depth(&d) == depth_before + 1);
    CHECK(note_doc_undo(&d));
    CHECK(doc_equals(&d, "baz bar foo BAR foo"));
    CHECK(note_doc_redo(&d));
    CHECK(doc_equals(&d, "baz bar qux BAR qux"));

    doc_free(&d);
    mock_vfs_reset();
}

/* ---- 5. Persistent Cache-Backed Undo/Redo ---- */

static void test_persistent_undo_and_cache(void) {
    mock_vfs_reset();
    NoteDoc d;
    doc_init(&d);
    char err[ERR_CAP];

    /* Typing coalescing: prose word + trailing space stays 1 group, next word starts group 2 */
    CHECK(doc_insert_text(&d, STR("h"), 10.00, 1));
    CHECK(doc_insert_text(&d, STR("i"), 10.10, 1));
    CHECK(note_doc_undo_depth(&d) == 1);
    CHECK(doc_insert_text(&d, STR(" "), 10.20, 1));
    CHECK(note_doc_undo_depth(&d) == 1);
    CHECK(doc_insert_text(&d, STR("x"), 10.30, 1));
    CHECK(doc_insert_text(&d, STR("y"), 10.40, 1));
    CHECK(note_doc_undo_depth(&d) == 2);
    CHECK(doc_equals(&d, "hi xy"));

    /* Backspace coalescing */
    CHECK(doc_backspace(&d, 0, 0, 10.50));
    CHECK(doc_backspace(&d, 0, 0, 10.60));
    CHECK(doc_equals(&d, "hi "));
    CHECK(note_doc_undo_depth(&d) == 3);

    /* Delete coalescing */
    doc_move_cursor(&d, 0, 0);
    CHECK(doc_delete(&d, 0, 10.70));
    CHECK(doc_delete(&d, 0, 10.80));
    CHECK(doc_equals(&d, " "));
    CHECK(note_doc_undo_depth(&d) == 4);

    /* Multi-step undo/redo restoring text + cursor */
    CHECK(note_doc_undo(&d));
    CHECK(doc_equals(&d, "hi ") && d.cursor == 0);
    CHECK(note_doc_undo(&d));
    CHECK(doc_equals(&d, "hi xy") && d.cursor == 5);
    CHECK(note_doc_redo(&d));
    CHECK(doc_equals(&d, "hi ") && d.cursor == 3);

    /* Selection restoration on undo/redo */
    doc_move_cursor(&d, 0, 0);
    doc_move_cursor(&d, 2, 1);
    CHECK(doc_insert_text(&d, STR("YO"), 12.0, 0));
    CHECK(doc_equals(&d, "YO "));
    CHECK(note_doc_undo(&d));
    CHECK(doc_equals(&d, "hi ") && d.has_sel && d.sel_anchor == 0 && d.cursor == 2);
    CHECK(note_doc_redo(&d));
    CHECK(doc_equals(&d, "YO ") && !d.has_sel && d.cursor == 2);

    /* Disk persistence round-trip across simulated restart */
    CHECK(doc_save_file(&d, "/work/note.txt", err, ERR_CAP));
    char cache_path[PATH_CAP];
    note_undo_make_cache_path("/mock/cache", "/work/note.txt", 0, cache_path, PATH_CAP);
    CHECK(note_undo_save_disk(&d, cache_path));

    NoteDoc d2;
    doc_init(&d2);
    CHECK(doc_open_file(&d2, "/work/note.txt", err, ERR_CAP));
    CHECK(note_undo_load_disk(&d2, cache_path));
    CHECK(note_doc_can_undo(&d2));
    CHECK(note_doc_undo(&d2));
    CHECK(doc_equals(&d2, "hi "));
    CHECK(note_doc_redo(&d2));
    CHECK(doc_equals(&d2, "YO "));
    doc_free(&d2);

    /* External-modification guard: reject mismatched file signature */
    CHECK(mock_vfs_put("/work/note.txt", (const u8 *)"TAMPERED!", 9));
    NoteDoc d3;
    doc_init(&d3);
    CHECK(doc_open_file(&d3, "/work/note.txt", err, ERR_CAP));
    CHECK(!note_undo_load_disk(&d3, cache_path));
    CHECK(!note_doc_can_undo(&d3));
    doc_free(&d3);
    doc_free(&d);

    /* Cache pruning: expired files + oversized LRU eviction */
    mock_vfs_reset();
    g_mock_unix_time = 1767000000;
    const i64 expired_t = g_mock_unix_time - (i64)UNDO_CACHE_MAX_AGE_S - 100;
    CHECK(mock_vfs_put_ex("/mock/cache/undo/old.ndundo", (const u8 *)"x", 1, expired_t, 128));
    const i64 lru_sz = ((i64)UNDO_CACHE_MAX_BYTES * 2) / 5;
    CHECK(mock_vfs_put_ex("/mock/cache/undo/lru1.ndundo", (const u8 *)"x", 1, g_mock_unix_time - 300, lru_sz));
    CHECK(mock_vfs_put_ex("/mock/cache/undo/lru2.ndundo", (const u8 *)"x", 1, g_mock_unix_time - 200, lru_sz));
    CHECK(mock_vfs_put_ex("/mock/cache/undo/lru3.ndundo", (const u8 *)"x", 1, g_mock_unix_time - 100, lru_sz));
    note_undo_prune_cache("/mock/cache");
    CHECK(!mock_vfs_exists("/mock/cache/undo/old.ndundo"));
    CHECK(!mock_vfs_exists("/mock/cache/undo/lru1.ndundo"));
    CHECK(mock_vfs_exists("/mock/cache/undo/lru2.ndundo"));
    CHECK(mock_vfs_exists("/mock/cache/undo/lru3.ndundo"));
    mock_vfs_reset();
}

/* ---- 6. Syntax Highlighting & Language Detection ---- */

static void test_syntax_and_lang_detection(void) {
    CHECK(syn_verify_tables_sorted() == 1);

    /* Extension detection */
    CHECK(syn_detect_lang_by_path(STR("main.c"), STR_EMPTY) == SYN_LANG_C);
    CHECK(syn_detect_lang_by_path(STR("script.py"), STR_EMPTY) == SYN_LANG_PYTHON);
    CHECK(syn_detect_lang_by_path(STR("lib.rs"), STR_EMPTY) == SYN_LANG_RUST);
    CHECK(syn_detect_lang_by_path(STR("app.js"), STR_EMPTY) == SYN_LANG_JS);
    CHECK(syn_detect_lang_by_path(STR("data.json"), STR_EMPTY) == SYN_LANG_JSON);
    CHECK(syn_detect_lang_by_path(STR("build.sh"), STR_EMPTY) == SYN_LANG_SHELL);
    CHECK(syn_detect_lang_by_path(STR("index.html"), STR_EMPTY) == SYN_LANG_HTML);
    CHECK(syn_detect_lang_by_path(STR("readme.txt"), STR_EMPTY) == SYN_LANG_PLAIN);

    /* Content heuristic detection on scratch buffers */
    Str c_src = STR("#include <stdio.h>\nint main(void) { return 0; }\n");
    Str py_src = STR("import os\ndef greet(name):\n    if name is None:\n        return False\n");
    Str rs_src = STR("use std::io;\nfn main() {\n    let mut x: usize = 0;\n    println!(\"{}\", x);\n}\n");
    Str json_src = STR("{\"name\": \"notedesk\", \"version\": 1, \"ok\": true}\n");
    Str sql_src = STR("SELECT id, name FROM users WHERE active = 1 ORDER BY id;\n");
    Str diff_src = STR("--- a/foo.c\n+++ b/foo.c\n@@ -1,2 +1,2 @@\n-old\n+new\n");

    CHECK(syn_detect_lang(c_src) == SYN_LANG_C);
    CHECK(syn_detect_lang(py_src) == SYN_LANG_PYTHON);
    CHECK(syn_detect_lang(rs_src) == SYN_LANG_RUST);
    CHECK(syn_detect_lang(json_src) == SYN_LANG_JSON);
    CHECK(syn_detect_lang(sql_src) == SYN_LANG_SQL);
    CHECK(syn_detect_lang(diff_src) == SYN_LANG_DIFF);

    CHECK(str_eq(syn_line_comment_prefix(SYN_LANG_C), STR("// ")));
    CHECK(str_eq(syn_line_comment_prefix(SYN_LANG_PYTHON), STR("# ")));
    CHECK(str_eq(syn_line_comment_prefix(SYN_LANG_SQL), STR("-- ")));

    /* Span ordering & non-overlap invariants */
    SynSpan *spans = (SynSpan *)os_mem_alloc(256 * sizeof(SynSpan));
    CHECK(spans != 0);
    const Str samples[] = { c_src, py_src, rs_src, json_src, sql_src, diff_src };
    const SynLang langs[] = {
        SYN_LANG_C, SYN_LANG_PYTHON, SYN_LANG_RUST, SYN_LANG_JSON, SYN_LANG_SQL, SYN_LANG_DIFF
    };
    for (isize s = 0; s < countof(samples); ++s) {
        i32 cnt = syn_tokenize(samples[s], langs[s], spans, 256);
        CHECK(cnt > 0);
        i32 prev_end = 0;
        for (i32 i = 0; i < cnt; ++i) {
            CHECK(spans[i].start >= prev_end);
            CHECK(spans[i].start < spans[i].end);
            CHECK(spans[i].end <= (i32)samples[s].len);
            CHECK(spans[i].kind < SYN_KIND_COUNT);
            prev_end = spans[i].end;
        }
    }
    CHECK(syn_tokenize(STR_EMPTY, SYN_LANG_C, spans, 256) == 0);
    os_mem_free(spans);
}

/* ---- 7. Scratch File System, Recent Files & Config Round-Trip ---- */

static void test_scratch_recent_and_config_roundtrip(void) {
    mock_vfs_reset();
    g_mock_now_sec = 200.0;
    g_mock_unix_time = 1767001000;
    g_mock_dialog_save_path[0] = 0;
    g_mock_dialog_open_path[0] = 0;

    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app != 0);
    note_app_init(app);
    CHECK(app->tab_count == 1);
    NoteTab *t = note_app_active_tab(app);
    CHECK(t != 0 && t->is_scratch == 1 && t->scratch_has_file == 0);

    /* Edit scratch tab & flush auto-save */
    CHECK(doc_insert_text(&t->doc, STR("Draft shopping list\n- coffee\n"), 201.0, 0));
    note_app_flush_scratches_and_undo(app, 205.0, 1);
    CHECK(t->scratch_has_file == 1);
    CHECK(mock_vfs_exists(t->path));
    CHECK(app->recent_count == 1);
    CHECK(app->recent[0].is_scratch == 1);
    CHECK(cstr_eq(app->recent[0].path, t->path));
    CHECK(cstr_eq(t->display_title, "Draft shopping list"));

    char old_scratch_path[PATH_CAP];
    cstr_copy_cstr(old_scratch_path, PATH_CAP, t->path);

    /* Save As promotes scratch to real file & cleans up scratch */
    cstr_copy_cstr(g_mock_dialog_save_path, PATH_CAP, "/docs/promoted.py");
    CHECK(note_app_save_tab(app, app->active_tab, 1));
    CHECK(t->is_scratch == 0);
    CHECK(cstr_eq(t->path, "/docs/promoted.py"));
    CHECK(t->lang == SYN_LANG_PYTHON);
    CHECK(mock_vfs_exists("/docs/promoted.py"));
    CHECK(!mock_vfs_exists(old_scratch_path));
    CHECK(app->recent_count == 1);
    CHECK(app->recent[0].is_scratch == 0);
    CHECK(cstr_eq(app->recent[0].path, "/docs/promoted.py"));

    /* Mutate settings & save config, then reload into fresh NoteApp */
    note_app_set_theme(app, THEME_LIGHT);
    note_app_set_editor_font(app, "Consolas");
    note_app_set_editor_font_size(app, 19);
    app->word_wrap = 0;
    app->use_spaces = 0;
    app->tab_width = 2;
    app->show_whitespace = 1;
    note_app_save_config(app);
    note_app_shutdown(app);
    os_mem_free(app);

    NoteApp *app2 = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    CHECK(app2 != 0);
    note_app_init(app2);
    CHECK(app2->theme_id == THEME_LIGHT);
    CHECK(cstr_eq(app2->editor_font, "Consolas"));
    CHECK(app2->editor_font_size == 19);
    CHECK(app2->word_wrap == 0);
    CHECK(app2->use_spaces == 0);
    CHECK(app2->tab_width == 2);
    CHECK(app2->show_whitespace == 1);
    CHECK(app2->recent_count == 1);
    CHECK(app2->recent[0].is_scratch == 0);
    CHECK(cstr_eq(app2->recent[0].path, "/docs/promoted.py"));
    note_app_shutdown(app2);
    os_mem_free(app2);

    CHECK(g_mock_open_maps == 0);
    mock_vfs_reset();
}

/* ---- 8. Updater Core ---- */

static void test_updater_core(void) {
    /* SHA-256 FIPS 180-4 test vectors */
    char hex[UPD_SHA256_HEX_CAP];
    upd_sha256_hex((const u8 *)"", 0, hex);
    CHECK(cstr_eq(hex, "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"));
    upd_sha256_hex((const u8 *)"abc", 3, hex);
    CHECK(cstr_eq(hex, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"));

    /* SemVer comparisons */
    CHECK(upd_semver_cmp("0.1.0", "0.2.0") < 0);
    CHECK(upd_semver_cmp("v1.2.3", "1.2.3") == 0);
    CHECK(upd_semver_cmp("2.0.0", "1.9.9") > 0);
    CHECK(upd_semver_cmp("0.1.10", "0.1.2") > 0);

    /* Manifest parsing with [changelog] section */
    Str mf_text = STR(
        "version = 0.2.1\n"
        "notes = NoteDesk v0.2.1\n"
        "linux_url = notedesk\n"
        "linux_sha256 = aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa\n"
        "linux_size = 123456\n"
        "win_url = notedesk.exe\n"
        "win_sha256 = bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb\n"
        "win_size = 234567\n"
        "\n"
        "[changelog]\n"
        "## v0.2.1 (2026-12-30)\n"
        "- Fast mmap piece table\n"
        "- CJK kinsoku wrap\n"
    );
    UpdateManifest *mf = (UpdateManifest *)os_mem_calloc(1, sizeof(UpdateManifest));
    CHECK(mf != 0);
    CHECK(upd_manifest_parse(mf_text, mf));
    CHECK(cstr_eq(mf->version, "0.2.1"));
    CHECK(cstr_eq(mf->notes, "NoteDesk v0.2.1"));
    CHECK(cstr_eq(mf->linux_url, "notedesk"));
    CHECK(mf->linux_size == 123456);
    CHECK(cstr_eq(mf->win_url, "notedesk.exe"));
    CHECK(mf->win_size == 234567);
    CHECK(str_starts_with(str_from_cstr(mf->changelog), STR("## v0.2.1 (2026-12-30)\n- Fast")));

    char cl_ver[UPD_VER_CAP];
    Str cl_lbl = STR_EMPTY;
    CHECK(upd_changelog_parse_header(STR("## v0.2.1 (2026-12-30)"), cl_ver, &cl_lbl));
    CHECK(cstr_eq(cl_ver, "0.2.1"));
    CHECK(str_eq(cl_lbl, STR("v0.2.1 (2026-12-30)")));
    os_mem_free(mf);

    /* Asset reference resolution */
    char resolved[UPD_URL_CAP];
    upd_resolve_asset_ref("https://example.com/rel/manifest.ini", "notedesk",
                          resolved, UPD_URL_CAP);
    CHECK(cstr_eq(resolved, "https://example.com/rel/notedesk"));
    upd_resolve_asset_ref("/tmp/dist/manifest.ini", "notedesk.exe",
                          resolved, UPD_URL_CAP);
    CHECK(cstr_eq(resolved, "/tmp/dist/notedesk.exe"));
    upd_resolve_asset_ref("https://example.com/rel/manifest.ini", "https://cdn.example.com/bin",
                          resolved, UPD_URL_CAP);
    CHECK(cstr_eq(resolved, "https://cdn.example.com/bin"));
}

#include "app/test_extra.h"
#include "app/test_agent_md.h"
#include "app/test_agent_adv.h"
#include "app/test_table_langs.h"
#include "app/test_polish.h"
#include "app/test_perf_agent.h"
#include "app/test_oracle.h"
#include "app/test_fuzz.h"
#include "app/test_fault.h"
#include "app/test_codecs.h"
#include "app/test_w10_w13.h"
#include "app/test_w15_w17.h"
#include "app/test_w19_w21.h"
#include "app/test_w24.h"
#include "app/test_sheet_style.h"
#include "app/test_vis_ext.h"
#include "app/test_viewstate.h"
#include "app/test_w26_ux.h"
#include "app/test_w27_ux.h"
#include "app/test_w28_audit.h"
#include "app/test_w29_handles.h"
#include "app/test_w30_safety.h"
#include "app/test_w30_chrome.h"
#include "app/test_w30_status.h"
#include "app/test_w30_find.h"
#include "app/test_w31_mc.h"
#include "app/test_w31_enc.h"
#include "app/test_w31_ergo.h"
#include "app/test_w31_nav.h"

/* ---- Entrypoint ---- */

static i32 run_all_tests(void) {
    test_piece_table_and_large_mmap();
    test_movement_and_editing_chords();
    test_cjk_and_word_wrap();
    test_utilities_and_find_replace();
    test_persistent_undo_and_cache();
    test_syntax_and_lang_detection();
    test_scratch_recent_and_config_roundtrip();
    test_updater_core();
    test_binary_file_safety();
    test_config_live_reload_and_resilience();
    test_code_indent_and_themes();
    test_line_cache_fwd_bwd();
    test_adversarial_regressions();
    test_markdown_and_unified_commands();
    test_session_open_and_metadata();
    test_drag_move_checkbox_codefont_and_agent();
    run_agent_adv_tests();
    run_table_and_lang_tests();
    run_polish_tests();
    run_perf_and_agent_tests();
    run_oracle_tests();
    run_fuzz_tests();
    run_fault_tests();
    run_codec_tests();
    run_w10_w13_tests();
    run_w15_w17_tests();
    run_w19_w21_tests();
    run_w24_tests();
    run_sheet_style_tests();
    run_vis_ext_tests();
    run_viewstate_and_pin_tests();
    run_w26_ux_tests();
    run_w27_ux_tests();
    run_w28_audit_tests();
    run_w29_handle_tests();
    run_w30_safety_tests();
    run_w30_chrome_tests();
    run_w30_status_tests();
    run_w30_find_tests();
    run_w31_mc_tests();
    run_w31_enc_tests();
    run_w31_ergo_tests();
    run_w31_nav_tests();
    os_scratch_release();
    test_log(0, "NoteDesk core tests: %d assertions, %d failed\n", g_tests_run, g_tests_failed);
    return g_tests_failed == 0 ? 0 : 1;
}

#ifdef _WIN32
void mainCRTStartup(void) {
    ExitProcess((UINT)run_all_tests());
}
#else
int main(void) {
    return run_all_tests();
}
#endif
