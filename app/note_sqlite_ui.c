/*
 * app/note_sqlite_ui.c — Hybrid Plugin Manager & SQLite Workbench TU (Pure C11).
 *
 * Compiles app/note_plugins.h (WASM VM + guest C-FFI), widgets/w_grid.h,
 * app/note_sqlite_btree.h, app/note_sqlite_view.h, and app/note_sqlite_eval.h
 * in parallel with app/note_views.c.
 */

#include "app/note_codec_types.h"
#include "app/note_plugins.h"
#include "widgets/w_grid.h"
#include "app/note_sqlite_btree.h"
#include "app/note_sqlite_view.h"
#include "app/note_sqlite_ac.h"
#include "app/note_sqlite_blob.h"
