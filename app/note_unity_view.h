#pragma once

/*
 * app/note_unity_view.h — Unity Scene/Prefab Hierarchy Inspector & .mat Material Preview (Pure C11).
 */

#include "app/note_unity_meta.h"

void note_unity_view_free(NoteTab *tab) {
    if (!tab || !tab->v3_ext) return;
    NoteTabV3Ext *ext = (NoteTabV3Ext *)tab->v3_ext;
    if (ext->unity_view) {
        os_mem_free(ext->unity_view);
        ext->unity_view = 0;
    }
}

u64 note_unity_ram_bytes(const NoteApp *app) {
    (void)app;
    return 0;
}

void note_unity_view_draw_pane(NoteUi *ui, NoteTab *tab, Rect preview_r) {
    (void)tab;
    if (!ui || !ui->f.c || preview_r.w <= 0 || preview_r.h <= 0) return;
    draw_rect_fill(ui->f.c, preview_r, ui->th->bg);
}
