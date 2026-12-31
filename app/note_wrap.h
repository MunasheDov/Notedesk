#pragma once

/*
 * app/note_wrap.h — Intelligent CJK-Aware Word Wrap & Tab-Aware Text Measurement (Pure C11).
 *
 * Wraps individual logical lines on demand (for virtual viewport rendering of arbitrary-size files).
 * Respects word boundaries, punctuation break opportunities, and CJK kinsoku line-breaking rules;
 * falls back to UTF-8 codepoint split only when a single unbroken token exceeds viewport width.
 */

#include "base/base_os.h"

enum {
    NOTE_WRAP_MAX_SEGS = 512,
    NOTE_TAB_MIN       = 1,
    NOTE_TAB_MAX       = 16,
};

typedef struct {
    i32 start;
    i32 end;
    i32 width_px;
} NoteWrapSeg;

b32   note_cp_is_cjk(u32 cp);
b32   note_cp_is_cjk_no_start(u32 cp);
b32   note_cp_is_cjk_no_end(u32 cp);

i32   note_tab_advance_px(i32 cur_x, i32 space_w, i32 tab_width);
i32   note_tab_advance_26_6(i32 cur_x_26_6, i32 space_adv_26_6, i32 tab_width);
i32   note_space_adv_26_6(const OS_FontPage *pg, OS_FontStyle style, i32 font_px);
i32   note_measure_span_26_6(Str line, isize start_byte, isize end_byte, i32 start_x_26_6,
                             OS_FontStyle style, i32 font_px, i32 tab_width);
i32   note_measure_span_px(Str line, isize start_byte, isize end_byte, i32 start_x,
                           OS_FontStyle style, i32 font_px, i32 tab_width);
isize note_byte_from_x_px(Str line, isize seg_start, isize seg_end, i32 target_x,
                          OS_FontStyle style, i32 font_px, i32 tab_width);

i32   note_wrap_line(Str line, OS_FontStyle style, i32 font_px, i32 tab_width,
                     i32 max_w_px, NoteWrapSeg *out_segs, i32 max_segs);
