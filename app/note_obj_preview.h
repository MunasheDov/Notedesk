#pragma once

/*
 * app/note_obj_preview.h — 3D Orbit Control Presets & Standalone .mtl Material Sphere Swatches.
 *
 * Includes app/note_3d_parse.h + app/note_3d_render.h for unified multi-format 3D mesh viewing
 * (.obj, .glb, .gltf, .stl, .ply), provides 4 orbital control binding presets (Standard, Blender,
 * Maya, CAD) with orbit/pan/dolly/zoom/frame handling, and keeps standalone .mtl Blinn-Phong
 * shaded material sphere swatches.
 * Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe.
 */

#include "base/base_ui.h"
#include "app/note_svg_preview.h"
#include "app/note_3d_parse.h"
#include "app/note_3d_pick.h"
#include "app/note_3d_render.h"

enum {
    OBJ_MAX_MTLS        = 64,
    OBJ_MAX_MTL_BYTES   = 1024 * 1024,
    OBJ_MTL_NAME_CAP    = 64,
    OBJ_BG_TOP_LIGHT    = 0xECEFF4u,
    OBJ_BG_BOT_DARK     = 0x16181Eu,
    OBJ_CARD_BG_DARK    = 0x252933u,
    OBJ_CARD_BDR_DARK   = 0x383E4Du,
    OBJ_CARD_TXT_DARK   = 0xE6EAF2u,
    OBJ_CARD_SUB_DARK   = 0x9AA4B8u,
    OBJ_CARD_BG_LIGHT   = 0xFFFFFFu,
    OBJ_CARD_BDR_LIGHT  = 0xD0D6E0u,
    OBJ_CARD_TXT_LIGHT  = 0x1E2430u,
    OBJ_CARD_SUB_LIGHT  = 0x5E687Cu,
    OBJ_MTL_CARD_W      = 156,
    OBJ_MTL_CARD_H      = 164,
    OBJ_MTL_GAP         = 12,
    OBJ_MTL_PAD         = 16,
    OBJ_MTL_SPHERE_R    = 44,
    OBJ_MTL_SPHERE_TOP  = 14,
    OBJ_MTL_NAME_F      = 12,
    OBJ_MTL_SUB_F       = 10,
    OBJ_MTL_SUB_CAP     = 64,
    OBJ_MTL_CHK_CELL    = 8,
    OBJ_MTL_NS_DEF      = 32,
    OBJ_MTL_NS_MIN      = 2,
    OBJ_MTL_NS_MAX      = 128,
    OBJ_SHADE_RGB_N     = 3,
    OBJ_TEXT_PAD_X      = 8,
    OBJ_TEXT_GAP_Y      = 6,
    N3D_CLICK_SLOP      = 4,
};

static const f32 OBJ_CLAY_R         = 0.784f;
static const f32 OBJ_CLAY_G         = 0.769f;
static const f32 OBJ_CLAY_B         = 0.737f;
static const f32 OBJ_SPHERE_L1X     = 0.447f;
static const f32 OBJ_SPHERE_L1Y     = 0.632f;
static const f32 OBJ_SPHERE_L1Z     = 0.632f;
static const f32 OBJ_SPHERE_KA_W    = 0.24f;
static const f32 OBJ_SPHERE_AMB_W   = 0.16f;
static const f32 OBJ_SPHERE_OPA_CUT = 0.99f;
static const f32 N3D_ORBIT_SENS     = 0.0095f;
static const f32 N3D_DOLLY_SENS     = 0.0085f;
static const f32 N3D_ZOOM_WHEEL_K   = 0.095f;
static const f32 N3D_SPIN_DT_MIN    = 0.001f;
static const f32 N3D_SPIN_DT_DEF    = 0.016667f;
static const f32 N3D_SPIN_DT_MAX    = 0.05f;
static const f32 N3D_FOCUS_DIST_MIN = 0.25f;
static const f32 N3D_FOCUS_DUR      = 0.22f;
static const f64 N3D_DBLCLICK_SEC   = 0.40;

/* ---- Orbit Control Binding Presets ---- */

typedef u8 Note3dCtrlPreset;
enum {
    N3D_CTRL_STANDARD = 0,
    N3D_CTRL_BLENDER  = 1,
    N3D_CTRL_MAYA     = 2,
    N3D_CTRL_CAD      = 3,
    N3D_CTRL_COUNT    = 4,
};

typedef u8 Note3dDragMode;
enum {
    N3D_DRAG_NONE  = 0,
    N3D_DRAG_ORBIT = 1,
    N3D_DRAG_PAN   = 2,
    N3D_DRAG_DOLLY = 3,
};

static const char *const kN3dCtrlNames[N3D_CTRL_COUNT] = {
    "Standard",
    "Blender",
    "Maya",
    "CAD",
};

static const char *const kN3dCtrlHints[N3D_CTRL_COUNT] = {
    "LMB Orbit \xC2\xB7 Click Select \xC2\xB7 RMB/Shift+LMB Pan \xC2\xB7 Wheel Zoom \xC2\xB7 F/Z Focus",
    "MMB Orbit \xC2\xB7 Click Select \xC2\xB7 Shift+MMB Pan \xC2\xB7 Ctrl+MMB/Wheel Zoom \xC2\xB7 F/Z Focus",
    "Alt+LMB Orbit \xC2\xB7 Click Select \xC2\xB7 Alt+MMB Pan \xC2\xB7 Alt+RMB/Wheel Zoom \xC2\xB7 F/Z Focus",
    "MMB/RMB Orbit \xC2\xB7 Click Select \xC2\xB7 Ctrl+MMB/Shift+RMB Pan \xC2\xB7 Wheel Zoom \xC2\xB7 F/Z Focus",
};

typedef struct {
    f32              yaw;
    f32              pitch;
    f32              dist;
    f32              pan_x;
    f32              pan_y;
    f32              target[N3D_RGB_N];
    Note3dCamPreset  cam_preset;
    Note3dCtrlPreset ctrl_preset;
    Note3dDragMode   drag_mode;
    OS_MouseBtn      drag_btn;
    i32              drag_last_x;
    i32              drag_last_y;
    b32              spin_active;
    b32              focus_anim;
    f32              focus_t;
    f32              anim_start_tgt[N3D_RGB_N];
    f32              anim_goal_tgt[N3D_RGB_N];
    f32              anim_start_dist;
    f32              anim_goal_dist;
    f32              anim_start_pan_x;
    f32              anim_start_pan_y;
    i32              press_x;
    i32              press_y;
    b32              click_pending;
    f64              last_pick_t;
    N3dObjH          last_pick_obj;
} Note3dCamState;

static inline void note_3d_cam_init(Note3dCamState *cam) {
    if (!cam) return;
    mem_zero(cam, sizeof(*cam));
    cam->cam_preset = N3D_CAM_ISO;
    cam->ctrl_preset = N3D_CTRL_STANDARD;
    note_3d_cam_preset_apply(N3D_CAM_ISO, &cam->yaw, &cam->pitch, &cam->dist, &cam->pan_x, &cam->pan_y);
}

static inline void note_3d_cam_focus_obj(Note3dCamState *cam, const Note3dMesh *m, N3dObjH obj_h, b32 animate) {
    if (!cam) return;
    f32 goal_tgt[N3D_RGB_N] = { 0.0f, 0.0f, 0.0f };
    f32 goal_dist = N3D_DEF_DIST;
    if (m && BASE_HANDLE_VALID_IN(obj_h, m->obj_count)) {
        const Note3dObj *ob = &m->objs[obj_h.v];
        for (i32 k = 0; k < N3D_RGB_N; ++k) goal_tgt[k] = (ob->center[k] - m->center[k]) * m->inv_radius;
        goal_dist = f32_clamp(N3D_FOCUS_DIST_MIN, ob->radius * m->inv_radius * N3D_DEF_DIST, N3D_DIST_MAX);
    }
    if (!animate) {
        mem_copy(cam->target, goal_tgt, sizeof(cam->target));
        cam->dist = goal_dist;
        cam->pan_x = 0.0f;
        cam->pan_y = 0.0f;
        cam->focus_anim = 0;
        cam->focus_t = 0.0f;
        return;
    }
    mem_copy(cam->anim_start_tgt, cam->target, sizeof(cam->anim_start_tgt));
    mem_copy(cam->anim_goal_tgt, goal_tgt, sizeof(cam->anim_goal_tgt));
    cam->anim_start_dist = cam->dist;
    cam->anim_goal_dist = goal_dist;
    cam->anim_start_pan_x = cam->pan_x;
    cam->anim_start_pan_y = cam->pan_y;
    cam->focus_t = 0.0f;
    cam->focus_anim = 1;
}

static inline b32 note_3d_cam_tick_focus(Note3dCamState *cam, f32 dt, b32 *out_animating) {
    if (!cam || !cam->focus_anim) return 0;
    f32 step_dt = f32_clamp(N3D_SPIN_DT_MIN, (dt > 0.0f) ? dt : N3D_SPIN_DT_DEF, N3D_SPIN_DT_MAX);
    cam->focus_t += step_dt / N3D_FOCUS_DUR;
    f32 u = f32_clamp(0.0f, cam->focus_t, 1.0f);
    f32 inv = 1.0f - u;
    f32 ease = 1.0f - inv * inv * inv;
    for (i32 k = 0; k < N3D_RGB_N; ++k) {
        cam->target[k] = cam->anim_start_tgt[k] + (cam->anim_goal_tgt[k] - cam->anim_start_tgt[k]) * ease;
    }
    cam->dist = cam->anim_start_dist + (cam->anim_goal_dist - cam->anim_start_dist) * ease;
    cam->pan_x = cam->anim_start_pan_x * (1.0f - ease);
    cam->pan_y = cam->anim_start_pan_y * (1.0f - ease);
    if (u >= 1.0f) {
        cam->focus_anim = 0;
        cam->focus_t = 0.0f;
    } else if (out_animating) {
        *out_animating = 1;
    }
    return 1;
}

static b32 note_3d_detect_drag_start(Note3dCtrlPreset preset, const OS_Input *inp,
                                     Note3dDragMode *out_mode, OS_MouseBtn *out_btn) {
    b32 shift = ((inp->mods & OS_MOD_SHIFT) != 0u) ? 1 : 0;
    b32 ctrl = ((inp->mods & OS_MOD_CTRL) != 0u) ? 1 : 0;
    b32 alt = ((inp->mods & OS_MOD_ALT) != 0u) ? 1 : 0;

    if (preset == N3D_CTRL_BLENDER) {
        if (inp->btn_pressed[OS_MBTN_MIDDLE]) {
            *out_btn = OS_MBTN_MIDDLE;
            if (shift) *out_mode = N3D_DRAG_PAN;
            else if (ctrl) *out_mode = N3D_DRAG_DOLLY;
            else *out_mode = N3D_DRAG_ORBIT;
            return 1;
        }
        return 0;
    }
    if (preset == N3D_CTRL_MAYA) {
        if (!alt) return 0;
        if (inp->btn_pressed[OS_MBTN_LEFT]) {
            *out_btn = OS_MBTN_LEFT;
            *out_mode = N3D_DRAG_ORBIT;
            return 1;
        }
        if (inp->btn_pressed[OS_MBTN_MIDDLE]) {
            *out_btn = OS_MBTN_MIDDLE;
            *out_mode = N3D_DRAG_PAN;
            return 1;
        }
        if (inp->btn_pressed[OS_MBTN_RIGHT]) {
            *out_btn = OS_MBTN_RIGHT;
            *out_mode = N3D_DRAG_DOLLY;
            return 1;
        }
        return 0;
    }
    if (preset == N3D_CTRL_CAD) {
        if (inp->btn_pressed[OS_MBTN_MIDDLE]) {
            *out_btn = OS_MBTN_MIDDLE;
            *out_mode = ctrl ? N3D_DRAG_PAN : N3D_DRAG_ORBIT;
            return 1;
        }
        if (inp->btn_pressed[OS_MBTN_RIGHT]) {
            *out_btn = OS_MBTN_RIGHT;
            *out_mode = shift ? N3D_DRAG_PAN : N3D_DRAG_ORBIT;
            return 1;
        }
        return 0;
    }
    /* N3D_CTRL_STANDARD: LMB Orbit, RMB or Shift+LMB Pan */
    if (inp->btn_pressed[OS_MBTN_LEFT]) {
        *out_btn = OS_MBTN_LEFT;
        *out_mode = shift ? N3D_DRAG_PAN : N3D_DRAG_ORBIT;
        return 1;
    }
    if (inp->btn_pressed[OS_MBTN_RIGHT]) {
        *out_btn = OS_MBTN_RIGHT;
        *out_mode = N3D_DRAG_PAN;
        return 1;
    }
    if (inp->btn_pressed[OS_MBTN_MIDDLE]) {
        *out_btn = OS_MBTN_MIDDLE;
        *out_mode = N3D_DRAG_PAN;
        return 1;
    }
    return 0;
}

static inline b32 note_3d_handle_input_ex(Note3dCamState *cam, const OS_Input *inp, Rect body_r,
                                          b32 allow_input, b32 in_body, b32 allow_keys, f32 dt,
                                          const Note3dMesh *m, const Note3dRenderOpts *ro,
                                          i32 rw, i32 rh, N3dObjH *io_selected_obj,
                                          b32 *out_clicked_pick, i32 *out_click_x, i32 *out_click_y,
                                          OS_Cursor *out_cursor, b32 *out_animating) {
    if (out_clicked_pick) *out_clicked_pick = 0;
    if (!cam || !inp) return 0;
    b32 changed = 0;

    if (!allow_input) {
        cam->drag_mode = N3D_DRAG_NONE;
        cam->click_pending = 0;
        if (note_3d_cam_tick_focus(cam, dt, out_animating)) changed = 1;
        return changed;
    }

    /* Track plain LMB press for click-vs-drag object picking across all control presets */
    if (in_body && inp->btn_pressed[OS_MBTN_LEFT] &&
        (inp->mods & (OS_MOD_CTRL | OS_MOD_ALT | OS_MOD_SHIFT)) == 0u) {
        cam->click_pending = 1;
        cam->press_x = inp->mouse_x;
        cam->press_y = inp->mouse_y;
    }
    if (cam->click_pending) {
        if (i32_abs(inp->mouse_x - cam->press_x) > N3D_CLICK_SLOP ||
            i32_abs(inp->mouse_y - cam->press_y) > N3D_CLICK_SLOP) {
            cam->click_pending = 0;
        } else if (inp->btn_released[OS_MBTN_LEFT] || !inp->btn_down[OS_MBTN_LEFT]) {
            cam->click_pending = 0;
            if (ui_region_contains(body_r, inp->mouse_x, inp->mouse_y) && body_r.w > 0 && body_r.h > 0) {
                i32 lx = inp->mouse_x - body_r.x;
                i32 ly = inp->mouse_y - body_r.y;
                i32 px = (rw > 0) ? (i32)(((i64)lx * (i64)rw) / (i64)body_r.w) : lx;
                i32 py = (rh > 0) ? (i32)(((i64)ly * (i64)rh) / (i64)body_r.h) : ly;
                if (out_clicked_pick) *out_clicked_pick = 1;
                if (out_click_x) *out_click_x = px;
                if (out_click_y) *out_click_y = py;
                if (m && ro && rw > 0 && rh > 0) {
                    N3dObjH hit = note_3d_pick_object(m, ro, rw, rh, px, py);
                    if (io_selected_obj && !n3d_obj_h_eq(*io_selected_obj, hit)) {
                        *io_selected_obj = hit;
                        changed = 1;
                    }
                    f64 now = os_now_sec(), delta_t = now - cam->last_pick_t;
                    if (n3d_obj_h_is_valid(hit) && n3d_obj_h_eq(cam->last_pick_obj, hit) && delta_t >= 0.0 && delta_t <= N3D_DBLCLICK_SEC) {
                        note_3d_cam_focus_obj(cam, m, hit, 1);
                        cam->last_pick_obj = n3d_obj_h_nil();
                        cam->last_pick_t = 0.0;
                        changed = 1;
                        if (out_animating) *out_animating = 1;
                    } else {
                        cam->last_pick_obj = hit;
                        cam->last_pick_t = now;
                    }
                }
            }
        }
    }

    if (in_body && cam->drag_mode == N3D_DRAG_NONE) {
        Note3dDragMode dm = N3D_DRAG_NONE;
        OS_MouseBtn db = OS_MBTN_LEFT;
        if (note_3d_detect_drag_start(cam->ctrl_preset, inp, &dm, &db)) {
            cam->drag_mode = dm;
            cam->drag_btn = db;
            cam->drag_last_x = inp->mouse_x;
            cam->drag_last_y = inp->mouse_y;
        }
    }

    if (cam->drag_mode != N3D_DRAG_NONE) {
        if (cam->drag_btn >= OS_MBTN_COUNT || !inp->btn_down[cam->drag_btn]) {
            cam->drag_mode = N3D_DRAG_NONE;
        } else {
            i32 dx = inp->mouse_x - cam->drag_last_x;
            i32 dy = inp->mouse_y - cam->drag_last_y;
            cam->drag_last_x = inp->mouse_x;
            cam->drag_last_y = inp->mouse_y;
            if ((dx != 0 || dy != 0) && !(cam->drag_btn == OS_MBTN_LEFT && cam->click_pending)) {
                if (cam->drag_mode == N3D_DRAG_ORBIT) {
                    cam->yaw += (f32)dx * N3D_ORBIT_SENS;
                    cam->pitch = f32_clamp(-N3D_PITCH_LIMIT, cam->pitch + (f32)dy * N3D_ORBIT_SENS, N3D_PITCH_LIMIT);
                } else if (cam->drag_mode == N3D_DRAG_PAN) {
                    f32 focal = f32_max(1.0f, (f32)i32_min(body_r.w, body_r.h) * N3D_FOV_SCALE);
                    f32 scale = cam->dist / focal;
                    cam->pan_x = f32_clamp(-N3D_PAN_LIMIT, cam->pan_x + (f32)dx * scale, N3D_PAN_LIMIT);
                    cam->pan_y = f32_clamp(-N3D_PAN_LIMIT, cam->pan_y - (f32)dy * scale, N3D_PAN_LIMIT);
                    cam->focus_anim = 0;
                } else if (cam->drag_mode == N3D_DRAG_DOLLY) {
                    f32 factor = 1.0f + (f32)dy * N3D_DOLLY_SENS;
                    cam->dist = f32_clamp(N3D_DIST_MIN, cam->dist * f32_max(VIS_ROUND_HALF, factor), N3D_DIST_MAX);
                    cam->focus_anim = 0;
                }
                changed = 1;
            }
            if (out_cursor) *out_cursor = OS_CURSOR_HAND;
        }
    } else if (in_body && out_cursor) {
        *out_cursor = OS_CURSOR_HAND;
    }

    if (in_body && ui_wheel_has_y(inp)) {
        /* Unified base_scroll.h OS convention: scroll_y < 0 = wheel up (zoom in / smaller dist). */
        f32 scale_step = 1.0f + inp->scroll_y * N3D_ZOOM_WHEEL_K;
        cam->dist = f32_clamp(N3D_DIST_MIN, cam->dist * f32_max(VIS_ROUND_HALF, scale_step), N3D_DIST_MAX);
        cam->focus_anim = 0;
        changed = 1;
    }

    if (allow_keys) {
        N3dObjH sel_h = io_selected_obj ? *io_selected_obj : n3d_obj_h_nil();
        b32 want_focus_sel = 0, want_frame_all = 0;
        for (isize i = 0; i < inp->key_count; ++i) {
            u32 mods = inp->keys[i].mods;
            if ((mods & (OS_MOD_CTRL | OS_MOD_ALT)) != 0u) continue;
            OS_Key k = inp->keys[i].key;
            if (k == OS_KEY_F) {
                if ((mods & OS_MOD_SHIFT) != 0u) want_frame_all = 1;
                else want_focus_sel = 1;
            } else if (k == OS_KEY_Z && (mods & OS_MOD_SHIFT) == 0u) {
                want_focus_sel = 1;
            } else if (k == OS_KEY_HOME) {
                want_frame_all = 1;
            } else if (k == OS_KEY_ESCAPE && io_selected_obj && n3d_obj_h_is_valid(*io_selected_obj)) {
                *io_selected_obj = n3d_obj_h_nil();
                changed = 1;
            }
        }
        if ((inp->mods & (OS_MOD_CTRL | OS_MOD_ALT)) == 0u) {
            for (isize i = 0; i < inp->text_len; ++i) {
                if (inp->text_utf8[i] == '.') want_focus_sel = 1;
            }
        }
        if (want_frame_all) {
            note_3d_cam_focus_obj(cam, m, n3d_obj_h_nil(), 1);
            changed = 1;
            if (out_animating) *out_animating = 1;
        } else if (want_focus_sel) {
            if (!m && !io_selected_obj) {
                cam->cam_preset = N3D_CAM_ISO;
                mem_zero(cam->target, sizeof(cam->target));
                cam->focus_anim = 0;
                note_3d_cam_preset_apply(N3D_CAM_ISO, &cam->yaw, &cam->pitch, &cam->dist, &cam->pan_x, &cam->pan_y);
            } else {
                N3dObjH f_h = (m && BASE_HANDLE_VALID_IN(sel_h, m->obj_count)) ? sel_h : n3d_obj_h_nil();
                note_3d_cam_focus_obj(cam, m, f_h, 1);
                if (out_animating) *out_animating = 1;
            }
            changed = 1;
        }
    }

    if (note_3d_cam_tick_focus(cam, dt, out_animating)) changed = 1;

    if (cam->spin_active && cam->drag_mode == N3D_DRAG_NONE) {
        f32 step_dt = f32_clamp(N3D_SPIN_DT_MIN, dt > 0.0f ? dt : N3D_SPIN_DT_DEF, N3D_SPIN_DT_MAX);
        cam->yaw += step_dt * N3D_SPIN_SPEED;
        if (cam->yaw > VIS_TWO_PI) cam->yaw -= VIS_TWO_PI;
        changed = 1;
        if (out_animating) *out_animating = 1;
    }
    return changed;
}

static b32 note_3d_handle_input(Note3dCamState *cam, const OS_Input *inp, Rect body_r,
                                b32 allow_input, b32 in_body, f32 dt,
                                OS_Cursor *out_cursor, b32 *out_animating) {
    return note_3d_handle_input_ex(cam, inp, body_r, allow_input, in_body, in_body, dt,
                                   0, 0, 0, 0, 0, 0, 0, 0, out_cursor, out_animating);
}

/* ---- Standalone .mtl Parser & Shaded 3D Material Sphere Swatch Grid ---- */

typedef struct {
    char name[OBJ_MTL_NAME_CAP];
    char map_kd[OBJ_MTL_NAME_CAP];
    f32  ka[OBJ_SHADE_RGB_N];
    f32  kd[OBJ_SHADE_RGB_N];
    f32  ks[OBJ_SHADE_RGB_N];
    f32  ke[OBJ_SHADE_RGB_N];
    f32  ns;
    f32  opacity;
    b32  has_kd;
    b32  has_ks;
} NoteMtl;

typedef struct {
    NoteMtl items[OBJ_MAX_MTLS];
    i32     count;
    b32     was_capped;
} NoteMtlLib;

static void note_mtl_parse(Str src, NoteMtlLib *lib) {
    if (!lib) return;
    isize use_len = src.len;
    if (use_len > OBJ_MAX_MTL_BYTES) {
        use_len = OBJ_MAX_MTL_BYTES;
        lib->was_capped = 1;
    }
    NoteMtl *cur = 0;
    Str rem = str_make(src.data, use_len);

    while (rem.len > 0) {
        Cut lc = str_cut(rem, '\n');
        Str line = str_trim(lc.head);
        rem = lc.ok ? lc.tail : STR_EMPTY;
        if (line.len <= 0 || line.data[0] == '#') continue;

        Str kw = n3d_next_ws_tok(&line);
        if (str_eq_nocase(kw, STR("newmtl"))) {
            Str nm = str_trim(line);
            if (nm.len <= 0) continue;
            if (lib->count >= OBJ_MAX_MTLS) {
                lib->was_capped = 1;
                cur = 0;
                continue;
            }
            cur = &lib->items[lib->count++];
            mem_zero(cur, sizeof(*cur));
            cstr_copy(cur->name, OBJ_MTL_NAME_CAP, nm);
            cur->kd[0] = OBJ_CLAY_R;
            cur->kd[1] = OBJ_CLAY_G;
            cur->kd[2] = OBJ_CLAY_B;
            cur->ns = (f32)OBJ_MTL_NS_DEF;
            cur->opacity = 1.0f;
            continue;
        }
        if (!cur) continue;
        if (str_eq_nocase(kw, STR("Ka")) || str_eq_nocase(kw, STR("Kd")) ||
            str_eq_nocase(kw, STR("Ks")) || str_eq_nocase(kw, STR("Ke"))) {
            f32 r = 0.0f;
            f32 g = 0.0f;
            f32 b = 0.0f;
            if (!n3d_parse_f32_tok(&line, &r)) continue;
            if (!n3d_parse_f32_tok(&line, &g)) g = r;
            if (!n3d_parse_f32_tok(&line, &b)) b = g;
            f32 *dst = cur->kd;
            if (ascii_lower(kw.data[1]) == 'a') dst = cur->ka;
            else if (ascii_lower(kw.data[1]) == 's') {
                dst = cur->ks;
                cur->has_ks = 1;
            } else if (ascii_lower(kw.data[1]) == 'e') dst = cur->ke;
            else cur->has_kd = 1;
            dst[0] = f32_clamp(0.0f, r, 1.0f);
            dst[1] = f32_clamp(0.0f, g, 1.0f);
            dst[2] = f32_clamp(0.0f, b, 1.0f);
        } else if (str_eq_nocase(kw, STR("Ns"))) {
            f32 ns = (f32)OBJ_MTL_NS_DEF;
            if (n3d_parse_f32_tok(&line, &ns)) {
                cur->ns = f32_clamp((f32)OBJ_MTL_NS_MIN, ns, (f32)OBJ_MTL_NS_MAX);
            }
        } else if (str_eq_nocase(kw, STR("d"))) {
            f32 d = 1.0f;
            if (n3d_parse_f32_tok(&line, &d)) cur->opacity = f32_clamp(0.0f, d, 1.0f);
        } else if (str_eq_nocase(kw, STR("Tr"))) {
            f32 tr = 0.0f;
            if (n3d_parse_f32_tok(&line, &tr)) cur->opacity = f32_clamp(0.0f, 1.0f - tr, 1.0f);
        } else if (str_eq_nocase(kw, STR("map_Kd"))) {
            Str tex = str_trim(line);
            if (tex.len > 0) {
                isize slash = IDX_NONE;
                for (isize i = 0; i < tex.len; ++i) {
                    if (tex.data[i] == '/' || tex.data[i] == '\\') slash = i;
                }
                if (slash >= 0 && slash + 1 < tex.len) tex = str_slice(tex, slash + 1, tex.len);
                cstr_copy(cur->map_kd, OBJ_MTL_NAME_CAP, tex);
            }
        }
    }
}

static void note_mtl_draw_sphere(SwCanvas *c, i32 cx, i32 cy, i32 rad, const NoteMtl *m, b32 dark_theme) {
    if (!c || !c->pixels || rad <= 2 || !m) return;
    if (m->opacity < OBJ_SPHERE_OPA_CUT) {
        Color ck0 = dark_theme ? rgba(SVG_CHECK_DARK_A, SVG_CHECK_DARK_A, SVG_CHECK_DARK_A, RGBA_MAX)
                               : rgba(SVG_CHECK_LIGHT_A, SVG_CHECK_LIGHT_A, SVG_CHECK_LIGHT_A, RGBA_MAX);
        Color ck1 = dark_theme ? rgba(SVG_CHECK_DARK_B, SVG_CHECK_DARK_B, SVG_CHECK_DARK_B, RGBA_MAX)
                               : rgba(SVG_CHECK_LIGHT_B, SVG_CHECK_LIGHT_B, SVG_CHECK_LIGHT_B, RGBA_MAX);
        vis_draw_checkerboard(c, rect_make(cx - rad, cy - rad, rad * 2, rad * 2), OBJ_MTL_CHK_CELL, ck0, ck1);
    }

    N3dVec3 l1 = n3d_v3(OBJ_SPHERE_L1X, OBJ_SPHERE_L1Y, OBJ_SPHERE_L1Z);
    N3dVec3 l2 = n3d_v3(N3D_FILL_LX, N3D_FILL_LY, N3D_FILL_LZ);
    N3dVec3 h1 = n3d_v3_norm(n3d_v3(l1.x, l1.y, l1.z + 1.0f));
    i32 ns_i = i32_clamp(OBJ_MTL_NS_MIN, (i32)(m->ns + VIS_ROUND_HALF), OBJ_MTL_NS_MAX);
    f32 inv_r = 1.0f / (f32)rad;
    i32 y0 = i32_max(c->clip.y, cy - rad - 1);
    i32 y1 = i32_min(c->clip.y + c->clip.h - 1, cy + rad + 1);
    i32 x0 = i32_max(c->clip.x, cx - rad - 1);
    i32 x1 = i32_min(c->clip.x + c->clip.w - 1, cx + rad + 1);

    for (i32 y = y0; y <= y1; ++y) {
        f32 ny = -((f32)(y - cy) + VIS_ROUND_HALF) * inv_r;
        f32 ny2 = ny * ny;
        u32 *row = c->pixels + (usize)y * (usize)c->w;
        for (i32 x = x0; x <= x1; ++x) {
            f32 nx = ((f32)(x - cx) + VIS_ROUND_HALF) * inv_r;
            f32 r2 = nx * nx + ny2;
            f32 dist_px = draw_f32_sqrt(r2) * (f32)rad;
            f32 cov = f32_clamp(0.0f, (f32)rad - dist_px + VIS_ROUND_HALF, 1.0f);
            if (cov <= 0.0f) continue;

            f32 nz = draw_f32_sqrt(f32_max(0.0f, 1.0f - r2));
            N3dVec3 n = n3d_v3(nx, ny, nz);
            f32 d1 = f32_max(0.0f, n3d_v3_dot(n, l1));
            f32 d2 = f32_max(0.0f, n3d_v3_dot(n, l2));
            f32 ndh = f32_max(0.0f, n3d_v3_dot(n, h1));
            f32 sp = (m->has_ks && ndh > 0.0f) ? vis_f32_pow_int(ndh, ns_i) : 0.0f;

            f32 cr = m->ka[0] * OBJ_SPHERE_KA_W +
                     m->kd[0] * (OBJ_SPHERE_AMB_W + N3D_KEY_WEIGHT * d1 * N3D_KEY_TR + N3D_FILL_WEIGHT * d2 * N3D_FILL_TR) +
                     m->ks[0] * sp + m->ke[0];
            f32 cg = m->ka[1] * OBJ_SPHERE_KA_W +
                     m->kd[1] * (OBJ_SPHERE_AMB_W + N3D_KEY_WEIGHT * d1 * N3D_KEY_TG + N3D_FILL_WEIGHT * d2 * N3D_FILL_TG) +
                     m->ks[1] * sp + m->ke[1];
            f32 cb = m->ka[2] * OBJ_SPHERE_KA_W +
                     m->kd[2] * (OBJ_SPHERE_AMB_W + N3D_KEY_WEIGHT * d1 * N3D_KEY_TB + N3D_FILL_WEIGHT * d2 * N3D_FILL_TB) +
                     m->ks[2] * sp + m->ke[2];

            Color sc = rgba(n3d_f32_to_u8(cr), n3d_f32_to_u8(cg), n3d_f32_to_u8(cb), RGBA_MAX);
            draw_blend_aa_px(&row[x], sc, cov * m->opacity);
        }
    }
}

static i32 note_mtl_render_swatches(const NoteMtlLib *lib, SwCanvas *dst, i32 scroll_y, b32 dark_theme) {
    if (!dst || !dst->pixels || dst->w <= 0 || dst->h <= 0) return 0;
    Color bg = rgb_hex(dark_theme ? OBJ_BG_BOT_DARK : OBJ_BG_TOP_LIGHT);
    Color card_bg = rgb_hex(dark_theme ? OBJ_CARD_BG_DARK : OBJ_CARD_BG_LIGHT);
    Color card_bdr = rgb_hex(dark_theme ? OBJ_CARD_BDR_DARK : OBJ_CARD_BDR_LIGHT);
    Color txt_col = rgb_hex(dark_theme ? OBJ_CARD_TXT_DARK : OBJ_CARD_TXT_LIGHT);
    Color sub_col = rgb_hex(dark_theme ? OBJ_CARD_SUB_DARK : OBJ_CARD_SUB_LIGHT);
    canvas_clear(dst, bg);

    if (!lib || lib->count <= 0) return 0;
    i32 inner_w = i32_max(OBJ_MTL_CARD_W, dst->w - OBJ_MTL_PAD * 2);
    i32 cols = i32_max(1, (inner_w + OBJ_MTL_GAP) / (OBJ_MTL_CARD_W + OBJ_MTL_GAP));
    i32 rows = (lib->count + cols - 1) / cols;
    i32 content_h = OBJ_MTL_PAD * 2 + rows * OBJ_MTL_CARD_H + i32_max(0, rows - 1) * OBJ_MTL_GAP;
    i32 grid_w = cols * OBJ_MTL_CARD_W + (cols - 1) * OBJ_MTL_GAP;
    i32 start_x = i32_max(OBJ_MTL_PAD, (dst->w - grid_w) / 2);

    OS_FontMetrics fm_n = os_font_metrics(OS_FONT_BOLD, OBJ_MTL_NAME_F);
    char nbuf[OBJ_MTL_NAME_CAP];
    char sbuf[OBJ_MTL_SUB_CAP];
    char ebuf[OBJ_MTL_SUB_CAP];

    for (i32 i = 0; i < lib->count; ++i) {
        i32 col_i = i % cols;
        i32 row_i = i / cols;
        i32 cx = start_x + col_i * (OBJ_MTL_CARD_W + OBJ_MTL_GAP);
        i32 cy = OBJ_MTL_PAD + row_i * (OBJ_MTL_CARD_H + OBJ_MTL_GAP) - scroll_y;
        if (cy + OBJ_MTL_CARD_H < 0 || cy >= dst->h) continue;

        Rect cr = rect_make(cx, cy, OBJ_MTL_CARD_W, OBJ_MTL_CARD_H);
        draw_rect_fill(dst, cr, card_bg);
        draw_rect_outline(dst, cr, card_bdr, 1);

        const NoteMtl *m = &lib->items[i];
        i32 sp_cx = cr.x + cr.w / 2;
        i32 sp_cy = cr.y + OBJ_MTL_SPHERE_TOP + OBJ_MTL_SPHERE_R;
        note_mtl_draw_sphere(dst, sp_cx, sp_cy, OBJ_MTL_SPHERE_R, m, dark_theme);

        i32 max_tw = cr.w - OBJ_TEXT_PAD_X * 2;
        Str name_fit = ui_ellipsize_text(str_from_cstr(m->name), OS_FONT_BOLD, OBJ_MTL_NAME_F,
                                         max_tw, nbuf, OBJ_MTL_NAME_CAP);
        i32 ny = sp_cy + OBJ_MTL_SPHERE_R + OBJ_TEXT_GAP_Y + 2;
        if (name_fit.len > 0) {
            i32 nw = os_text_width(OS_FONT_BOLD, OBJ_MTL_NAME_F, name_fit);
            draw_text(dst, OS_FONT_BOLD, OBJ_MTL_NAME_F, cr.x + (cr.w - nw) / 2, ny, name_fit, txt_col);
        }

        if (m->map_kd[0]) {
            cstr_fmt(sbuf, OBJ_MTL_SUB_CAP, "map: %s", m->map_kd);
        } else {
            u32 hex = ((u32)n3d_f32_to_u8(m->kd[0]) << DRAW_SHIFT_R) |
                      ((u32)n3d_f32_to_u8(m->kd[1]) << DRAW_SHIFT_G) |
                      (u32)n3d_f32_to_u8(m->kd[2]);
            cstr_fmt(sbuf, OBJ_MTL_SUB_CAP, "#%06X  Ns %d", hex, (i32)(m->ns + VIS_ROUND_HALF));
        }
        Str sub_fit = ui_ellipsize_text(str_from_cstr(sbuf), OS_FONT_REGULAR, OBJ_MTL_SUB_F,
                                        max_tw, ebuf, OBJ_MTL_SUB_CAP);
        if (sub_fit.len > 0) {
            i32 sw = os_text_width(OS_FONT_REGULAR, OBJ_MTL_SUB_F, sub_fit);
            draw_text(dst, OS_FONT_REGULAR, OBJ_MTL_SUB_F, cr.x + (cr.w - sw) / 2,
                      ny + fm_n.line_height + 2, sub_fit, sub_col);
        }
    }
    return content_h;
}
