/*
 * app/note_vis_3d.c — Binary Inspector & Visual / 3D Preview Viewports TU (Pure C11).
 *
 * Compiles PE/ELF inspection, SVG/DOT/MTL previews, and the multithreaded 3D viewer
 * in parallel with app/note_views.c.
 */

#include "app/note_bin_view.h"
#include "app/note_vis_preview.h"

void note_tab_trim_vis_preview(NoteTab *tab) {
    if (!tab || !tab->vis_preview) return;
    NoteVisPreview *vp = (NoteVisPreview *)tab->vis_preview;
    if (vp->pixels) {
        os_mem_free(vp->pixels);
        vp->pixels = 0;
        vp->pix_cap = 0;
        vp->pix_w = 0;
        vp->pix_h = 0;
    }
    if (vp->zbuf) {
        os_mem_free(vp->zbuf);
        vp->zbuf = 0;
        vp->zbuf_cap = 0;
    }
    vp->cache_valid = 0;
}

u64 note_vis_and_bin_ram_bytes(const NoteTab *tab) {
    if (!tab) return 0;
    u64 b = 0;
    if (tab->vis_preview) {
        const NoteVisPreview *vp = (const NoteVisPreview *)tab->vis_preview;
        b += (u64)sizeof(NoteVisPreview);
        if (vp->pixels && vp->pix_cap > 0) b += (u64)vp->pix_cap * (u64)sizeof(u32);
        if (vp->zbuf && vp->zbuf_cap > 0) b += (u64)vp->zbuf_cap * (u64)sizeof(f32);
        if (vp->mesh_3d) {
            const Note3dMesh *m = vp->mesh_3d;
            b += (u64)sizeof(Note3dMesh);
            if (m->verts && m->vert_cap > 0) b += (u64)m->vert_cap * (u64)sizeof(Note3dVert);
            if (m->tris && m->tri_cap > 0) b += (u64)m->tri_cap * (u64)sizeof(Note3dTri);
        }
    }
    if (tab->bin_view) b += (u64)sizeof(NoteBinViewState);
    return b;
}
