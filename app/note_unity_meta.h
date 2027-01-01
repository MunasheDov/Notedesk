#pragma once

/*
 * app/note_unity_meta.h — Lazy Unity Project .meta GUID Index, ClassIDs & Log Stacktraces (Pure C11).
 */

#include "app/note_ui.h"

void note_unity_meta_free(NoteApp *app) {
    NoteAppV3State *v3 = app ? (NoteAppV3State *)app->v3_app : 0;
    if (!v3 || !v3->unity_meta) return;
    os_mem_free(v3->unity_meta);
    v3->unity_meta = 0;
}
