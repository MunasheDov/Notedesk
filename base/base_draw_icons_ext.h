#pragma once

/*
 * base/base_draw_icons_ext.h — Extended Data-Driven Analytical SDF Vector Icons (Zero libm, Subpixel AA).
 * Included by base/base_draw_icons.h. Primitives are normalized to [-1, 1] icon coordinates.
 */

enum {
    DICN_P_SEG    = 0, /* (a, b) -> (c, d), stroke = sw * e */
    DICN_P_CIRC   = 1, /* filled circle center (a, b), radius c */
    DICN_P_RING   = 2, /* stroked circle center (a, b), radius c, stroke = sw * e */
    DICN_P_RBOX   = 3, /* filled rounded box center (a, b), half (c, d), r = e */
    DICN_P_RBOX_O = 4, /* stroked rounded box center (a, b), half (c, d), r = e, stroke = sw * f */
    DICN_P_ARC_R  = 5, /* right semicircle center (a, b), radius c, stroke = sw * e (u >= a) */
    DICN_P_ARC_B  = 6, /* bottom semicircle center (a, b), radius c, stroke = sw * e (v >= b) */
    DICN_P_TRI    = 7, /* filled triangle (a, b), (c, d), (e, f) */
};

typedef struct {
    u8  kind;
    f32 a, b, c, d, e, f;
} DrawIconPrim;

typedef struct {
    const DrawIconPrim *prims;
    i32                 count;
    b32                 mirror_x;
} DrawIconSpec;

static inline f32 draw_sdf_rbox(f32 px, f32 py, f32 cx, f32 cy, f32 hx, f32 hy, f32 r) {
    f32 dx = f32_abs(px - cx) - (hx - r);
    f32 dy = f32_abs(py - cy) - (hy - r);
    f32 ox = f32_max(dx, 0.0f);
    f32 oy = f32_max(dy, 0.0f);
    return draw_f32_sqrt(ox * ox + oy * oy) + f32_min(f32_max(dx, dy), 0.0f) - r;
}

static inline f32 draw_sdf_circle(f32 px, f32 py, f32 cx, f32 cy, f32 r) {
    f32 dx = px - cx;
    f32 dy = py - cy;
    return draw_f32_sqrt(dx * dx + dy * dy) - r;
}

static const DrawIconPrim kIcnAlignLeft[] = {
    { DICN_P_SEG, -0.66f, -0.52f,  0.66f, -0.52f, 0.85f, 0.0f },
    { DICN_P_SEG, -0.66f, -0.18f,  0.22f, -0.18f, 0.85f, 0.0f },
    { DICN_P_SEG, -0.66f,  0.18f,  0.66f,  0.18f, 0.85f, 0.0f },
    { DICN_P_SEG, -0.66f,  0.52f,  0.46f,  0.52f, 0.85f, 0.0f },
};
static const DrawIconPrim kIcnAlignCenter[] = {
    { DICN_P_SEG, -0.66f, -0.52f,  0.66f, -0.52f, 0.85f, 0.0f },
    { DICN_P_SEG, -0.44f, -0.18f,  0.44f, -0.18f, 0.85f, 0.0f },
    { DICN_P_SEG, -0.66f,  0.18f,  0.66f,  0.18f, 0.85f, 0.0f },
    { DICN_P_SEG, -0.36f,  0.52f,  0.36f,  0.52f, 0.85f, 0.0f },
};
static const DrawIconPrim kIcnAlignJustify[] = {
    { DICN_P_SEG, -0.66f, -0.52f,  0.66f, -0.52f, 0.85f, 0.0f },
    { DICN_P_SEG, -0.66f, -0.18f,  0.66f, -0.18f, 0.85f, 0.0f },
    { DICN_P_SEG, -0.66f,  0.18f,  0.66f,  0.18f, 0.85f, 0.0f },
    { DICN_P_SEG, -0.66f,  0.52f,  0.66f,  0.52f, 0.85f, 0.0f },
};
static const DrawIconPrim kIcnListBullet[] = {
    { DICN_P_CIRC, -0.56f, -0.46f, 0.11f,  0.0f,  0.0f,  0.0f },
    { DICN_P_CIRC, -0.56f,  0.00f, 0.11f,  0.0f,  0.0f,  0.0f },
    { DICN_P_CIRC, -0.56f,  0.46f, 0.11f,  0.0f,  0.0f,  0.0f },
    { DICN_P_SEG,  -0.24f, -0.46f, 0.68f, -0.46f, 0.85f, 0.0f },
    { DICN_P_SEG,  -0.24f,  0.00f, 0.68f,  0.00f, 0.85f, 0.0f },
    { DICN_P_SEG,  -0.24f,  0.46f, 0.68f,  0.46f, 0.85f, 0.0f },
};
static const DrawIconPrim kIcnListNumber[] = {
    { DICN_P_SEG, -0.56f, -0.60f, -0.56f, -0.32f, 0.85f, 0.0f },
    { DICN_P_SEG, -0.68f, -0.10f, -0.44f, -0.10f, 0.72f, 0.0f },
    { DICN_P_SEG, -0.68f,  0.10f, -0.44f,  0.10f, 0.72f, 0.0f },
    { DICN_P_SEG, -0.68f,  0.34f, -0.44f,  0.34f, 0.72f, 0.0f },
    { DICN_P_SEG, -0.68f,  0.47f, -0.44f,  0.47f, 0.72f, 0.0f },
    { DICN_P_SEG, -0.68f,  0.60f, -0.44f,  0.60f, 0.72f, 0.0f },
    { DICN_P_SEG, -0.18f, -0.46f,  0.68f, -0.46f, 0.85f, 0.0f },
    { DICN_P_SEG, -0.18f,  0.00f,  0.68f,  0.00f, 0.85f, 0.0f },
    { DICN_P_SEG, -0.18f,  0.46f,  0.68f,  0.46f, 0.85f, 0.0f },
};
static const DrawIconPrim kIcnListCheck[] = {
    { DICN_P_RBOX_O, -0.34f,  0.00f,  0.36f,  0.36f, 0.08f, 0.75f },
    { DICN_P_SEG,    -0.52f,  0.02f, -0.36f,  0.18f, 0.85f, 0.0f  },
    { DICN_P_SEG,    -0.36f,  0.18f, -0.14f, -0.16f, 0.85f, 0.0f  },
    { DICN_P_SEG,     0.18f, -0.24f,  0.72f, -0.24f, 0.85f, 0.0f  },
    { DICN_P_SEG,     0.18f,  0.24f,  0.72f,  0.24f, 0.85f, 0.0f  },
};
static const DrawIconPrim kIcnQuote[] = {
    { DICN_P_SEG, -0.58f, -0.56f, -0.58f,  0.56f, 1.15f, 0.0f },
    { DICN_P_SEG, -0.24f, -0.36f,  0.64f, -0.36f, 0.85f, 0.0f },
    { DICN_P_SEG, -0.24f,  0.00f,  0.64f,  0.00f, 0.85f, 0.0f },
    { DICN_P_SEG, -0.24f,  0.36f,  0.40f,  0.36f, 0.85f, 0.0f },
};
static const DrawIconPrim kIcnHighlight[] = {
    { DICN_P_SEG, -0.10f,  0.12f,  0.44f, -0.44f, 1.90f, 0.0f  },
    { DICN_P_TRI, -0.26f,  0.28f, -0.02f,  0.20f, -0.18f, 0.04f },
    { DICN_P_SEG, -0.64f,  0.56f,  0.64f,  0.56f, 1.15f, 0.0f  },
};
static const DrawIconPrim kIcnClearFmt[] = {
    { DICN_P_SEG, -0.48f, -0.52f,  0.52f, -0.52f, 0.85f, 0.0f },
    { DICN_P_SEG,  0.02f, -0.52f, -0.14f,  0.52f, 0.85f, 0.0f },
    { DICN_P_SEG, -0.56f, -0.26f,  0.56f,  0.56f, 1.00f, 0.0f },
};
static const DrawIconPrim kIcnPaintFmt[] = {
    { DICN_P_RBOX, -0.06f, -0.44f,  0.52f,  0.20f, 0.07f, 0.0f },
    { DICN_P_SEG,   0.46f, -0.44f,  0.62f, -0.44f, 0.85f, 0.0f },
    { DICN_P_SEG,   0.62f, -0.44f,  0.62f, -0.04f, 0.85f, 0.0f },
    { DICN_P_SEG,   0.62f, -0.04f, -0.06f, -0.04f, 0.85f, 0.0f },
    { DICN_P_SEG,  -0.06f, -0.04f, -0.06f,  0.16f, 0.85f, 0.0f },
    { DICN_P_RBOX, -0.06f,  0.42f,  0.12f,  0.26f, 0.05f, 0.0f },
};
static const DrawIconPrim kIcnLink[] = {
    { DICN_P_RBOX_O, -0.24f, 0.00f, 0.36f, 0.24f, 0.20f, 0.85f },
    { DICN_P_RBOX_O,  0.24f, 0.00f, 0.36f, 0.24f, 0.20f, 0.85f },
};
static const DrawIconPrim kIcnImage[] = {
    { DICN_P_RBOX_O,  0.00f,  0.00f,  0.66f,  0.52f, 0.08f, 0.85f },
    { DICN_P_CIRC,   -0.32f, -0.22f,  0.11f,  0.00f, 0.00f, 0.00f },
    { DICN_P_SEG,    -0.52f,  0.38f, -0.14f, -0.06f, 0.85f, 0.00f },
    { DICN_P_SEG,    -0.14f, -0.06f,  0.16f,  0.24f, 0.85f, 0.00f },
    { DICN_P_SEG,     0.04f,  0.12f,  0.32f, -0.16f, 0.85f, 0.00f },
    { DICN_P_SEG,     0.32f, -0.16f,  0.54f,  0.38f, 0.85f, 0.00f },
};
static const DrawIconPrim kIcnTable[] = {
    { DICN_P_RBOX_O,  0.00f,  0.00f,  0.64f,  0.54f, 0.06f, 0.85f },
    { DICN_P_SEG,    -0.60f, -0.16f,  0.60f, -0.16f, 1.00f, 0.00f },
    { DICN_P_SEG,    -0.60f,  0.20f,  0.60f,  0.20f, 0.72f, 0.00f },
    { DICN_P_SEG,    -0.18f, -0.50f, -0.18f,  0.50f, 0.72f, 0.00f },
    { DICN_P_SEG,     0.22f, -0.50f,  0.22f,  0.50f, 0.72f, 0.00f },
};
static const DrawIconPrim kIcnOutline[] = {
    { DICN_P_SEG, -0.64f, -0.50f, 0.64f, -0.50f, 1.00f, 0.0f },
    { DICN_P_SEG, -0.32f, -0.16f, 0.64f, -0.16f, 0.85f, 0.0f },
    { DICN_P_SEG, -0.32f,  0.18f, 0.64f,  0.18f, 0.85f, 0.0f },
    { DICN_P_SEG, -0.64f,  0.52f, 0.44f,  0.52f, 1.00f, 0.0f },
};
static const DrawIconPrim kIcnCode[] = {
    { DICN_P_SEG, -0.30f, -0.40f, -0.66f,  0.00f, 0.85f, 0.0f },
    { DICN_P_SEG, -0.66f,  0.00f, -0.30f,  0.40f, 0.85f, 0.0f },
    { DICN_P_SEG,  0.30f, -0.40f,  0.66f,  0.00f, 0.85f, 0.0f },
    { DICN_P_SEG,  0.66f,  0.00f,  0.30f,  0.40f, 0.85f, 0.0f },
    { DICN_P_SEG,  0.12f, -0.48f, -0.12f,  0.48f, 0.85f, 0.0f },
};
static const DrawIconPrim kIcnUndo[] = {
    { DICN_P_SEG,   -0.46f, -0.20f,  0.22f, -0.20f, 0.85f, 0.0f },
    { DICN_P_SEG,   -0.10f,  0.46f,  0.22f,  0.46f, 0.85f, 0.0f },
    { DICN_P_ARC_R,  0.22f,  0.13f,  0.33f,  0.00f, 0.85f, 0.0f },
    { DICN_P_SEG,   -0.56f, -0.20f, -0.22f, -0.52f, 0.85f, 0.0f },
    { DICN_P_SEG,   -0.56f, -0.20f, -0.22f,  0.12f, 0.85f, 0.0f },
};
static const DrawIconPrim kIcnSearch[] = {
    { DICN_P_RING, -0.14f, -0.14f, 0.42f, 0.00f, 0.85f, 0.0f },
    { DICN_P_SEG,   0.16f,  0.16f, 0.62f, 0.62f, 1.15f, 0.0f },
};
static const DrawIconPrim kIcnSave[] = {
    { DICN_P_RBOX_O,  0.00f,  0.00f, 0.56f, 0.56f, 0.08f, 0.85f },
    { DICN_P_RBOX_O, -0.06f, -0.34f, 0.28f, 0.20f, 0.02f, 0.68f },
    { DICN_P_RBOX_O,  0.00f,  0.30f, 0.34f, 0.24f, 0.03f, 0.68f },
};
static const DrawIconPrim kIcnFileNew[] = {
    { DICN_P_RBOX_O,  0.00f,  0.00f, 0.44f, 0.56f, 0.06f, 0.85f },
    { DICN_P_SEG,    -0.22f,  0.08f, 0.22f, 0.08f, 0.85f, 0.00f },
    { DICN_P_SEG,     0.00f, -0.14f, 0.00f, 0.30f, 0.85f, 0.00f },
};
static const DrawIconPrim kIcnFolderOpen[] = {
    { DICN_P_RBOX_O,  0.00f,  0.10f, 0.62f, 0.42f, 0.08f, 0.85f },
    { DICN_P_RBOX,   -0.30f, -0.38f, 0.26f, 0.12f, 0.04f, 0.00f },
};
static const DrawIconPrim kIcnWrap[] = {
    { DICN_P_SEG,   -0.62f, -0.44f,  0.62f, -0.44f, 0.85f, 0.0f },
    { DICN_P_SEG,   -0.62f, -0.02f,  0.32f, -0.02f, 0.85f, 0.0f },
    { DICN_P_SEG,   -0.62f,  0.42f, -0.18f,  0.42f, 0.85f, 0.0f },
    { DICN_P_ARC_R,  0.32f,  0.20f,  0.22f,  0.00f, 0.85f, 0.0f },
    { DICN_P_SEG,    0.02f,  0.42f,  0.32f,  0.42f, 0.85f, 0.0f },
    { DICN_P_SEG,   -0.02f,  0.42f,  0.16f,  0.24f, 0.85f, 0.0f },
    { DICN_P_SEG,   -0.02f,  0.42f,  0.16f,  0.60f, 0.85f, 0.0f },
};
static const DrawIconPrim kIcnStrike[] = {
    { DICN_P_SEG, -0.64f,  0.00f, 0.64f,  0.00f, 1.00f, 0.0f },
    { DICN_P_SEG, -0.34f, -0.42f, 0.34f, -0.42f, 0.85f, 0.0f },
    { DICN_P_SEG, -0.34f,  0.42f, 0.34f,  0.42f, 0.85f, 0.0f },
};
static const DrawIconPrim kIcnUnderline[] = {
    { DICN_P_SEG,   -0.36f, -0.52f, -0.36f, 0.02f, 0.85f, 0.0f },
    { DICN_P_SEG,    0.36f, -0.52f,  0.36f, 0.02f, 0.85f, 0.0f },
    { DICN_P_ARC_B,  0.00f,  0.02f,  0.36f, 0.00f, 0.85f, 0.0f },
    { DICN_P_SEG,   -0.54f,  0.56f,  0.54f, 0.56f, 1.00f, 0.0f },
};
static const DrawIconPrim kIcnMargins[] = {
    { DICN_P_SEG, -0.62f, -0.58f, -0.62f,  0.58f, 1.00f, 0.0f },
    { DICN_P_SEG,  0.62f, -0.58f,  0.62f,  0.58f, 1.00f, 0.0f },
    { DICN_P_SEG, -0.34f, -0.34f,  0.34f, -0.34f, 0.85f, 0.0f },
    { DICN_P_SEG, -0.34f,  0.00f,  0.34f,  0.00f, 0.85f, 0.0f },
    { DICN_P_SEG, -0.34f,  0.34f,  0.18f,  0.34f, 0.85f, 0.0f },
};

static inline DrawIconSpec draw_icon_ext_spec(DrawIconId icon) {
    static const DrawIconSpec kDrawIconExtSpecs[] = {
        [DRAW_ICON_ALIGN_LEFT    - DRAW_ICON_ALIGN_LEFT] = { kIcnAlignLeft,    (i32)countof(kIcnAlignLeft),    0 },
        [DRAW_ICON_ALIGN_CENTER  - DRAW_ICON_ALIGN_LEFT] = { kIcnAlignCenter,  (i32)countof(kIcnAlignCenter),  0 },
        [DRAW_ICON_ALIGN_RIGHT   - DRAW_ICON_ALIGN_LEFT] = { kIcnAlignLeft,    (i32)countof(kIcnAlignLeft),    1 },
        [DRAW_ICON_ALIGN_JUSTIFY - DRAW_ICON_ALIGN_LEFT] = { kIcnAlignJustify, (i32)countof(kIcnAlignJustify), 0 },
        [DRAW_ICON_LIST_BULLET   - DRAW_ICON_ALIGN_LEFT] = { kIcnListBullet,   (i32)countof(kIcnListBullet),   0 },
        [DRAW_ICON_LIST_NUMBER   - DRAW_ICON_ALIGN_LEFT] = { kIcnListNumber,   (i32)countof(kIcnListNumber),   0 },
        [DRAW_ICON_LIST_CHECK    - DRAW_ICON_ALIGN_LEFT] = { kIcnListCheck,    (i32)countof(kIcnListCheck),    0 },
        [DRAW_ICON_QUOTE         - DRAW_ICON_ALIGN_LEFT] = { kIcnQuote,        (i32)countof(kIcnQuote),        0 },
        [DRAW_ICON_HIGHLIGHT     - DRAW_ICON_ALIGN_LEFT] = { kIcnHighlight,    (i32)countof(kIcnHighlight),    0 },
        [DRAW_ICON_CLEAR_FMT     - DRAW_ICON_ALIGN_LEFT] = { kIcnClearFmt,     (i32)countof(kIcnClearFmt),     0 },
        [DRAW_ICON_PAINT_FMT     - DRAW_ICON_ALIGN_LEFT] = { kIcnPaintFmt,     (i32)countof(kIcnPaintFmt),     0 },
        [DRAW_ICON_LINK          - DRAW_ICON_ALIGN_LEFT] = { kIcnLink,         (i32)countof(kIcnLink),         0 },
        [DRAW_ICON_IMAGE         - DRAW_ICON_ALIGN_LEFT] = { kIcnImage,        (i32)countof(kIcnImage),        0 },
        [DRAW_ICON_TABLE         - DRAW_ICON_ALIGN_LEFT] = { kIcnTable,        (i32)countof(kIcnTable),        0 },
        [DRAW_ICON_OUTLINE       - DRAW_ICON_ALIGN_LEFT] = { kIcnOutline,      (i32)countof(kIcnOutline),      0 },
        [DRAW_ICON_CODE          - DRAW_ICON_ALIGN_LEFT] = { kIcnCode,         (i32)countof(kIcnCode),         0 },
        [DRAW_ICON_UNDO          - DRAW_ICON_ALIGN_LEFT] = { kIcnUndo,         (i32)countof(kIcnUndo),         0 },
        [DRAW_ICON_REDO          - DRAW_ICON_ALIGN_LEFT] = { kIcnUndo,         (i32)countof(kIcnUndo),         1 },
        [DRAW_ICON_SEARCH        - DRAW_ICON_ALIGN_LEFT] = { kIcnSearch,       (i32)countof(kIcnSearch),       0 },
        [DRAW_ICON_SAVE          - DRAW_ICON_ALIGN_LEFT] = { kIcnSave,         (i32)countof(kIcnSave),         0 },
        [DRAW_ICON_FILE_NEW      - DRAW_ICON_ALIGN_LEFT] = { kIcnFileNew,      (i32)countof(kIcnFileNew),      0 },
        [DRAW_ICON_FOLDER_OPEN   - DRAW_ICON_ALIGN_LEFT] = { kIcnFolderOpen,   (i32)countof(kIcnFolderOpen),   0 },
        [DRAW_ICON_WRAP          - DRAW_ICON_ALIGN_LEFT] = { kIcnWrap,         (i32)countof(kIcnWrap),         0 },
        [DRAW_ICON_STRIKE        - DRAW_ICON_ALIGN_LEFT] = { kIcnStrike,       (i32)countof(kIcnStrike),       0 },
        [DRAW_ICON_UNDERLINE     - DRAW_ICON_ALIGN_LEFT] = { kIcnUnderline,    (i32)countof(kIcnUnderline),    0 },
        [DRAW_ICON_MARGINS       - DRAW_ICON_ALIGN_LEFT] = { kIcnMargins,      (i32)countof(kIcnMargins),      0 },
    };
    DrawIconSpec empty = { 0, 0, 0 };
    if (icon < DRAW_ICON_ALIGN_LEFT) return empty;
    isize idx = (isize)icon - (isize)DRAW_ICON_ALIGN_LEFT;
    if (idx >= (isize)countof(kDrawIconExtSpecs)) return empty;
    return kDrawIconExtSpecs[idx];
}

static inline f32 draw_sdf_icon_ext(f32 u, f32 v, DrawIconId icon, f32 sw) {
    DrawIconSpec sp = draw_icon_ext_spec(icon);
    if (!sp.prims || sp.count <= 0) return 1.0f;
    f32 x = sp.mirror_x ? -u : u;
    f32 best = 1.0f;
    for (i32 i = 0; i < sp.count; ++i) {
        const DrawIconPrim *p = &sp.prims[i];
        f32 d = 1.0f;
        if (p->kind == DICN_P_SEG) {
            d = draw_sdf_seg(x, v, p->a, p->b, p->c, p->d) - sw * p->e;
        } else if (p->kind == DICN_P_CIRC) {
            d = draw_sdf_circle(x, v, p->a, p->b, p->c);
        } else if (p->kind == DICN_P_RING) {
            d = f32_abs(draw_sdf_circle(x, v, p->a, p->b, p->c)) - sw * p->e;
        } else if (p->kind == DICN_P_RBOX) {
            d = draw_sdf_rbox(x, v, p->a, p->b, p->c, p->d, p->e);
        } else if (p->kind == DICN_P_RBOX_O) {
            d = f32_abs(draw_sdf_rbox(x, v, p->a, p->b, p->c, p->d, p->e)) - sw * p->f;
        } else if (p->kind == DICN_P_ARC_R) {
            if (x >= p->a) d = f32_abs(draw_sdf_circle(x, v, p->a, p->b, p->c)) - sw * p->e;
        } else if (p->kind == DICN_P_ARC_B) {
            if (v >= p->b) d = f32_abs(draw_sdf_circle(x, v, p->a, p->b, p->c)) - sw * p->e;
        } else if (p->kind == DICN_P_TRI) {
            d = draw_sdf_tri(x, v, p->a, p->b, p->c, p->d, p->e, p->f);
        }
        best = f32_min(best, d);
    }
    return best;
}
