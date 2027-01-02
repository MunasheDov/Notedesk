#pragma once

/*
 * app/note_doc.h — Arbitrary-Size Memory-Mapped Piece-Table Document Engine (Pure C11).
 *
 * - Files opened from disk are read-only mmap'd (zero full-file RAM copy).
 * - Top and bottom 256 KiB are prefetched & line-indexed on open for instant start/end jumps.
 * - Large files (>4 MiB) split orig into 1 MiB chunk pieces with progressive background/step
 *   line counting so scrolling, jumping to EOF, and editing stay instant at arbitrary file sizes.
 * - Supports full UTF-8 + CJK codepoint stepping, word classes, all standard editing chords,
 *   line-ending detection & conversion (LF / CRLF / CR), utilities, and Find/Replace.
 */

#include "base/base_os.h"
#include "app/note_handles.h"

typedef u8 NoteEol;
enum {
    NOTE_EOL_LF   = 0,
    NOTE_EOL_CRLF = 1,
    NOTE_EOL_CR   = 2,
    NOTE_EOL_COUNT = 3,
};

typedef u8 NoteEncoding;
enum {
    NOTE_ENC_UTF8     = 0,
    NOTE_ENC_UTF8_BOM = 1,
    NOTE_ENC_UTF16_LE = 2,
    NOTE_ENC_UTF16_BE = 3,
    NOTE_ENC_WIN1252  = 4,
    NOTE_ENC_COUNT    = 5,
};

typedef u8 NotePieceSrc;
enum {
    NOTE_SRC_ORIG = 0,
    NOTE_SRC_ADD  = 1,
};

typedef u8 NoteCaseMode;
enum {
    NOTE_CASE_UPPER = 0,
    NOTE_CASE_LOWER = 1,
    NOTE_CASE_TITLE = 2,
};

enum {
    NOTE_PIECE_CHUNK_BYTES = 1024 * 1024,
    NOTE_SYNC_INDEX_LIMIT  = 4 * 1024 * 1024,
    NOTE_PREFETCH_BYTES    = 256 * 1024,
    NOTE_SAMPLE_BYTES      = 4096,
    NOTE_LINE_READ_CAP     = 16384,
    NOTE_FIND_CHUNK_BYTES     = 65536,
    NOTE_MAX_FIND_COUNT       = 99999,
    NOTE_CLEAN_HASH_MAX_BYTES = 128 * 1024,
};

typedef struct {
    i64          off;
    i64          len;
    i64          lf_count;
    NotePieceSrc src;
    b32          lf_known;
} NotePiece;

typedef struct NoteUndoLog NoteUndoLog;
typedef struct NoteDoc NoteDoc;
typedef void (*NoteDocEditFn)(void *ctx, const NoteDoc *doc, i64 off, i64 del_len, i64 ins_len);
typedef void (*NoteDocSwapFn)(void *ctx, const NoteDoc *doc, i64 a_s, i64 a_e, i64 b_s, i64 b_e);

struct NoteDoc {
    OS_FileMap   orig_map;
    char         orig_path[PATH_CAP];
    u8          *add_buf;
    i64          add_len;
    i64          add_cap;

    NotePiece   *pieces;
    i32          piece_count;
    i32          piece_cap;

    i64          total_bytes;
    i64          known_lf_count;
    i64          indexed_bytes;
    b32          fully_indexed;

    NoteEol      eol;
    NoteEncoding encoding;
    b32          has_bom;
    b32          is_binary;
    b32          dirty;
    u64          edit_gen;
    u64          saved_gen;
    u64          clean_hash;
    i64          clean_bytes;
    b32          has_clean_hash;
    NoteEol      clean_eol;
    NoteEncoding clean_encoding;
    b32          clean_bom;
    i64          min_dirty_off;

    i64          cursor;
    i64          sel_anchor;
    b32          has_sel;
    i32          preferred_x;

    /* Fast last-piece & intra-piece exact line/offset lookup cache */
    PieceH       cache_piece;
    i64          cache_piece_doc_off;
    i64          cache_piece_line;
    PieceH       cache_exact;
    i64          cache_exact_piece_off;
    i64          cache_exact_line;
    i64          cache_exact_off;

    NoteUndoLog  *undo;
    b32           undo_dirty;
    f64           undo_dirty_since;

    NoteDocEditFn on_edit;
    NoteDocSwapFn on_swap;
    void         *on_edit_ctx;
    b32           suppress_edit_cb;
};

/* ---- Lifecycle & File I/O ---- */

void doc_init(NoteDoc *d);
void doc_free(NoteDoc *d);
void doc_set_text_mem(NoteDoc *d, Str text);
b32  doc_open_mem(NoteDoc *d, Str bytes);
void doc_set_text_mem_with_encoding(NoteDoc *d, Str bytes, NoteEncoding enc, b32 force_text);
b32  doc_open_file(NoteDoc *d, const char *path, char *err, isize err_cap);
b32  doc_open_file_with_encoding(NoteDoc *d, const char *path, NoteEncoding enc, b32 force_text,
                                 char *err, isize err_cap);
b32  doc_save_file(NoteDoc *d, const char *path, char *err, isize err_cap);
b32  doc_set_encoding(NoteDoc *d, NoteEncoding enc);
Str  doc_encoding_label(NoteEncoding enc);
b32  doc_index_step(NoteDoc *d, i64 budget_bytes);
u64  doc_content_signature(const NoteDoc *d);

/* ---- Random-Access Read & Line Queries ---- */

i64  doc_total_lines(const NoteDoc *d);
i64  doc_read_bytes(const NoteDoc *d, i64 offset, u8 *dst, i64 max_len);
u8   doc_byte_at(const NoteDoc *d, i64 offset);
void doc_line_bounds(const NoteDoc *d, i64 line_idx, i64 *out_start,
                     i64 *out_end_no_eol, i64 *out_next_line);
i64  doc_line_from_offset(const NoteDoc *d, i64 offset);
i64  doc_offset_from_line(const NoteDoc *d, i64 line_idx);
i64  doc_col_from_offset(const NoteDoc *d, i64 offset);
i64  doc_read_line(const NoteDoc *d, i64 line_idx, u8 *dst, i64 dst_cap,
                   i64 *out_start, i64 *out_full_len);
Str  doc_eol_label(NoteEol eol);

/* ---- Raw Piece-Table Mutations (also called by Undo/Redo) ---- */

b32  doc_raw_insert(NoteDoc *d, i64 offset, const u8 *bytes, i64 len);
b32  doc_raw_delete(NoteDoc *d, i64 offset, i64 len);
void doc_mark_edited(NoteDoc *d);
void doc_mark_clean(NoteDoc *d);
void doc_refresh_dirty(NoteDoc *d);

/* ---- UTF-8 + CJK Stepping & Selection ---- */

i64  doc_step_left(const NoteDoc *d, i64 pos);
i64  doc_step_right(const NoteDoc *d, i64 pos);
i64  doc_word_left(const NoteDoc *d, i64 pos);
i64  doc_word_right(const NoteDoc *d, i64 pos);
void doc_expand_word_at(const NoteDoc *d, i64 pos, i64 *out_lo, i64 *out_hi);
b32  doc_sel_range(const NoteDoc *d, i64 *out_lo, i64 *out_hi);
void doc_clear_sel(NoteDoc *d);
void doc_move_cursor(NoteDoc *d, i64 target, b32 extend_sel);
void doc_select_all(NoteDoc *d);
void doc_select_line(NoteDoc *d);
void doc_move_home(NoteDoc *d, b32 extend_sel);
void doc_move_end(NoteDoc *d, b32 extend_sel);
void doc_move_vertical_logical(NoteDoc *d, i64 delta_lines, b32 extend_sel);

/* ---- High-Level Undoable Editing Chords ---- */

b32  doc_insert_text(NoteDoc *d, Str text, f64 now_sec, b32 allow_coalesce);
b32  doc_replace_range(NoteDoc *d, i64 lo, i64 hi, Str repl,
                       i64 cur_after, i64 anc_after, b32 has_sel_after, f64 now_sec);
b32  doc_insert_text_code(NoteDoc *d, Str text, b32 code_mode, i32 indent_width, f64 now_sec);
b32  doc_paste_text(NoteDoc *d, Str text, f64 now_sec);
b32  doc_backspace(NoteDoc *d, b32 by_word, b32 to_line_start, f64 now_sec);
b32  doc_backspace_smart(NoteDoc *d, b32 by_word, b32 to_line_start,
                         b32 smart_indent, i32 indent_width, f64 now_sec);
b32  doc_delete(NoteDoc *d, b32 by_word, f64 now_sec);
b32  doc_insert_newline(NoteDoc *d, b32 auto_indent, f64 now_sec);
b32  doc_insert_newline_code(NoteDoc *d, b32 auto_indent, b32 code_mode, b32 colon_indent,
                             i32 indent_width, b32 use_spaces, f64 now_sec);
b32  doc_insert_line_rel(NoteDoc *d, b32 above, b32 auto_indent, f64 now_sec);
b32  doc_indent_selection(NoteDoc *d, b32 outdent, i32 tab_width, b32 use_spaces, f64 now_sec);
b32  doc_detect_indent(const NoteDoc *d, b32 *out_use_spaces, i32 *out_tab_width);
b32  doc_duplicate_selection_or_line(NoteDoc *d, f64 now_sec);
b32  doc_delete_line(NoteDoc *d, f64 now_sec);
b32  doc_move_lines(NoteDoc *d, i32 dir, f64 now_sec);
b32  doc_move_range(NoteDoc *d, i64 src_lo, i64 src_hi, i64 dst_off, b32 copy_only, f64 now_sec);
b32  doc_toggle_line_comment(NoteDoc *d, Str prefix, f64 now_sec);
b32  doc_toggle_markdown_checkbox(NoteDoc *d, i64 line_idx, f64 now_sec);

/* ---- Utilities & Find/Replace ---- */

b32  doc_convert_eol(NoteDoc *d, NoteEol new_eol, f64 now_sec);
b32  doc_trim_trailing_whitespace(NoteDoc *d, f64 now_sec);
b32  doc_sort_lines(NoteDoc *d, b32 descending, f64 now_sec);
b32  doc_sort_lines_ex(NoteDoc *d, b32 descending, b32 ignore_case, b32 numeric, f64 now_sec);
b32  doc_transform_ident_case(NoteDoc *d, i32 mode, f64 now_sec);
b32  doc_transform_case(NoteDoc *d, NoteCaseMode mode, f64 now_sec);
b32  doc_dedupe_lines(NoteDoc *d, f64 now_sec);
b32  doc_remove_blank_lines(NoteDoc *d, f64 now_sec);
b32  doc_join_lines(NoteDoc *d, f64 now_sec);
b32  doc_reflow_paragraph(NoteDoc *d, i32 wrap_cols, f64 now_sec);
b32  doc_reverse_lines(NoteDoc *d, f64 now_sec);
b32  doc_number_lines(NoteDoc *d, f64 now_sec);

b32  doc_find_next(const NoteDoc *d, Str query, i64 from_off, b32 case_sensitive,
                   b32 backward, i64 *out_lo, i64 *out_hi);
b32  doc_find_next_ex(const NoteDoc *d, Str query, i64 from_off, b32 case_sensitive,
                      b32 whole_word, b32 backward, i64 *out_lo, i64 *out_hi);
b32  doc_find_next_range_ex(const NoteDoc *d, Str query, i64 from_off, b32 case_sensitive,
                            b32 whole_word, b32 backward, i64 range_lo, i64 range_hi,
                            i64 *out_lo, i64 *out_hi);
i32  doc_count_matches(const NoteDoc *d, Str query, b32 case_sensitive, i32 cap);
i32  doc_count_matches_ex(const NoteDoc *d, Str query, b32 case_sensitive,
                          b32 whole_word, i32 cap);
i32  doc_count_matches_ex2(const NoteDoc *d, Str query, b32 case_sensitive,
                           b32 whole_word, i32 cap, b32 *out_capped);
b32  doc_replace_current(NoteDoc *d, Str query, Str replacement, b32 case_sensitive, f64 now_sec);
b32  doc_replace_current_ex(NoteDoc *d, Str query, Str replacement, b32 case_sensitive,
                            b32 whole_word, f64 now_sec);
i32  doc_replace_all(NoteDoc *d, Str query, Str replacement, b32 case_sensitive, f64 now_sec);
i32  doc_replace_all_ex(NoteDoc *d, Str query, Str replacement, b32 case_sensitive,
                        b32 whole_word, f64 now_sec);
b32  doc_find_next_regex(const NoteDoc *d, Str pattern, i64 from_off, b32 case_sensitive,
                         b32 backward, i64 *out_lo, i64 *out_hi, b32 *out_bad_regex);
i32  doc_count_matches_regex(const NoteDoc *d, Str pattern, b32 case_sensitive,
                             i32 cap, b32 *out_bad_regex);
b32  doc_replace_current_regex(NoteDoc *d, Str pattern, Str replacement,
                               b32 case_sensitive, f64 now_sec, b32 *out_bad_regex);
i32  doc_replace_all_regex(NoteDoc *d, Str pattern, Str replacement,
                           b32 case_sensitive, f64 now_sec, b32 *out_bad_regex);
