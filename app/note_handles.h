#pragma once

/*
 * app/note_handles.h — Distinct Typed Handle Catalog for NoteDesk (Zero-Is-Empty).
 *
 * Every handle wraps a right-sized unsigned scalar (u8, u16, or u32) where raw 0 is
 * ALWAYS the empty/nil/invalid sentinel. Pools with cheap elements materialize the empty
 * sentinel at slot 0 (real items at 1..count); large-struct pools (e.g. NoteTab) keep
 * dense storage and translate via <prefix>_to_idx0 / <prefix>_from_idx0.
 */

#include "base/base.h"

/* ---- Rich Views & Data Structures (Wave A — RAM-critical compact pools) ---- */
BASE_DEFINE_HANDLE(JsonNodeH,   json_node_h,   u16) /* 1..65535 (slot 0 = nil JSON node) */
BASE_DEFINE_HANDLE(NpsFileH,    nps_file_h,    u16) /* 1..65535 (slot 0 = nil project search file) */
BASE_DEFINE_HANDLE(AnsiStyleH,  ansi_style_h,  u16) /* 1..65535 (slot 0 = plain ANSI style) */
BASE_DEFINE_HANDLE(SheetStyleH, sheet_style_h, u16) /* 1..1023  (slot 0 = empty cell style) */
BASE_DEFINE_HANDLE(N3dVertH,    n3d_vert_h,    u16) /* 1..65535 (slot 0 = nil 3D vertex) */
BASE_DEFINE_HANDLE(N3dMatH,     n3d_mat_h,     u8)  /* 1..64    (slot 0 = default clay material) */
BASE_DEFINE_HANDLE(N3dObjH,     n3d_obj_h,     u8)  /* 1..255   (slot 0 = nil / unassigned object) */
BASE_DEFINE_HANDLE(N3djNodeH,   n3dj_node_h,   u16) /* 1..32767 (slot 0 = nil glTF JSON node) */
BASE_DEFINE_HANDLE(SvgGradH,    svg_grad_h,    u8)  /* 1..64    (slot 0 = nil SVG gradient) */
BASE_DEFINE_HANDLE(SvgDefH,     svg_def_h,     u8)  /* 1..128   (slot 0 = nil SVG def) */
BASE_DEFINE_HANDLE(DotNodeH,    dot_node_h,    u8)  /* 1..160   (slot 0 = nil DOT node) */
BASE_DEFINE_HANDLE(NdbNodeH,    ndb_node_h,    u16) /* 1..2047  (slot 0 = nil dir browser node) */

/* ---- Core Editor, Diff & Spreadsheet Subsystems (Wave B) ---- */
BASE_DEFINE_HANDLE(DiffHunkH,   diff_hunk_h,   u32) /* 1..count (0 = none / unchanged row) */
BASE_DEFINE_HANDLE(DiffFoldH,   diff_fold_h,   u16) /* 1..4096  (0 = not a folded row) */
BASE_DEFINE_HANDLE(DiffLineH,   diff_line_h,   u32) /* 1..lines (0 = blank / absent side) */
BASE_DEFINE_HANDLE(NavHistH,    nav_hist_h,    u8)  /* 1..64    (0 = empty history cursor) */
BASE_DEFINE_HANDLE(UndoStateH,  undo_state_h,  u32) /* 1..count+1 (0 = unreachable saved state) */
BASE_DEFINE_HANDLE(PieceH,      piece_h,       u32) /* 1..count (0 = uncached piece ref) */
BASE_DEFINE_HANDLE(FoldH,       fold_h,        u16) /* 1..4096  (0 = nil fold region) */
BASE_DEFINE_HANDLE(DragSibH,    drag_sib_h,    u8)  /* 1..16    (0 = no hovered sibling window) */
BASE_DEFINE_HANDLE(RecentH,     recent_h,      u8)  /* 1..24    (0 = no hovered recent item) */
BASE_DEFINE_HANDLE(SheetH,      sheet_h,       u8)  /* 1..64    (0 = nil sheet) */
BASE_DEFINE_HANDLE(TableColH,   table_col_h,   u8)  /* 1..128   (0 = nil column) */

/* ---- App-Level Reference Spaces (Wave C) ---- */
BASE_DEFINE_HANDLE(TabH,         tab_h,          u8)  /* 1..16    (0 = nil / wildcard active tab) */
BASE_DEFINE_HANDLE(OverlayH,     overlay_h,      u16) /* 1..256   (0 = nil overlay) */
BASE_DEFINE_HANDLE(SqlObjH,      sql_obj_h,      u16) /* 1..256   (0 = nil SQLite schema object) */
BASE_DEFINE_HANDLE(ConsoleChanH, console_chan_h, u8)  /* 1..16    (0 = no active console channel) */
BASE_DEFINE_HANDLE(UnityObjH,    unity_obj_h,    u16) /* 1..4095  (0 = nil Unity hierarchy node) */
BASE_DEFINE_HANDLE(UnityMetaH,   unity_meta_h,   u16) /* 1..8191  (0 = nil Unity .meta GUID entry) */
