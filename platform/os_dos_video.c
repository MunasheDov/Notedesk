/*
 * 32-bit Protected-Mode DOS (DJGPP / DPMI) Video, VESA VBE 2.0/3.0 Linear Framebuffer,
 * Dirty-Rect Blitter, Software Cursor Compositor, Windowing & Offline Media/IPC/HTTP Stubs.
 *
 * Pure freestanding C11, zero libc headers, zero app-domain types.
 */

#include "platform/os_dos_input.h"

#ifdef __DJGPP__
#include <dpmi.h>
#include <go32.h>
#include <pc.h>
#include <sys/movedata.h>
#endif

enum {
    DOS_VID_VBE_MIN_VER     = 0x0200u,
    DOS_VID_VBE_MODE_MAX    = 256,
    DOS_VID_FAR_SEG_SHIFT   = 4,
    DOS_VID_FAR_LO_MASK     = 0x0Fu,
    DOS_VID_FAR_OFF_MASK    = 0xFFFFu,
    DOS_VID_LFB_ALIGN_MASK  = 0xFFFu,
    DOS_VID_LFB_PAGE_BYTES  = 4096u,
    DOS_VID_VGA_STATUS_PORT = 0x03DAu,
    DOS_VID_VGA_VRETRACE    = 0x08u,
    DOS_VID_VSYNC_SPIN_MAX  = 200000,
    DOS_VID_SCORE_BPP32     = 300,
    DOS_VID_SCORE_BPP24     = 200,
    DOS_VID_SCORE_BPP16     = 100,
    DOS_VID_SCORE_RES_HI    = 3000,
    DOS_VID_SCORE_RES_MID   = 2000,
    DOS_VID_SCORE_RES_LO    = 1000,
    DOS_VID_SCORE_EXACT     = 5000,
    DOS_VID_WAIT_SLICE_MS   = 4,
    DOS_VID_WAIT_MAX_MS     = 50,
};

typedef struct {
    b32           active;
    b32           gfx_mode_set;
    b32           should_close;
    b32           first_poll;
    b32           fullscreen;
    b32           maximized;
    b32           custom_chrome;
    b32           visible;
    DosVideoMode  mode;
    u32          *fb;
    u8           *row_buf;
    isize         row_buf_cap;
    u32           bg_rgb;
    OS_Cursor     cursor;
    b32           prev_cur_valid;
    i32           prev_cur_x;
    i32           prev_cur_y;
    OS_Cursor     prev_cursor;
    DosMouseState mouse;
    char          title[DOS_TITLE_CAP];
    void        (*resize_cb)(void *ctx);
    void         *resize_ctx;
#ifdef __DJGPP__
    __dpmi_meminfo lfb_map;
    i32            lfb_sel;
    b32            lfb_mapped;
#else
    u8           *mock_lfb;
    usize         mock_lfb_bytes;
#endif
} DosVideoState;

static DosVideoState g_dos_vid;

static i32 dos_vid_score_mode(i32 req_w, i32 req_h, const DosVbeModeInfo *mi) {
    if ((mi->attributes & DOS_VBE_ATTR_REQUIRED) != DOS_VBE_ATTR_REQUIRED) return 0;
    if (mi->memory_model != DOS_VBE_MEM_DIRECT) return 0;
    if (mi->phys_base_ptr == 0u) return 0;
    if (mi->width < DOS_MIN_W || mi->height < DOS_MIN_H) return 0;

    i32 bpp_score = 0;
    if (mi->bpp == DOS_BPP_32) bpp_score = DOS_VID_SCORE_BPP32;
    else if (mi->bpp == DOS_BPP_24) bpp_score = DOS_VID_SCORE_BPP24;
    else if (mi->bpp == DOS_BPP_16) bpp_score = DOS_VID_SCORE_BPP16;
    else return 0;

    i32 res_score = 0;
    if (mi->width == req_w && mi->height == req_h) res_score = DOS_VID_SCORE_EXACT;
    else if (mi->width == DOS_DEFAULT_W && mi->height == DOS_DEFAULT_H) res_score = DOS_VID_SCORE_RES_HI;
    else if (mi->width == DOS_MID_W && mi->height == DOS_MID_H) res_score = DOS_VID_SCORE_RES_MID;
    else if (mi->width == DOS_MIN_W && mi->height == DOS_MIN_H) res_score = DOS_VID_SCORE_RES_LO;
    else return 0;

    return res_score + bpp_score;
}

static i32 dos_vid_bytes_per_px(i32 bpp) {
    if (bpp == DOS_BPP_32) return DOS_BYTES_PER_PX_32;
    if (bpp == DOS_BPP_24) return DOS_BYTES_PER_PX_24;
    return DOS_BYTES_PER_PX_16;
}

#ifdef __DJGPP__
static b32 dos_vid_init_vbe(i32 req_w, i32 req_h) {
    DosVbeInfo info;
    mem_zero(&info, sizeof(info));
    info.signature[0] = 'V';
    info.signature[1] = 'B';
    info.signature[2] = 'E';
    info.signature[DOS_VBE_SIG_LEN - 1] = '2';

    dosmemput(&info, sizeof(info), __tb);
    __dpmi_regs r;
    mem_zero(&r, sizeof(r));
    r.x.ax = DOS_VBE_FN_GET_INFO;
    r.x.es = (u16)(__tb >> DOS_VID_FAR_SEG_SHIFT);
    r.x.di = (u16)(__tb & DOS_VID_FAR_LO_MASK);
    __dpmi_int(DOS_INT_VIDEO, &r);
    if (r.x.ax != DOS_VBE_OK_AX) return 0;

    dosmemget(__tb, sizeof(info), &info);
    if (info.signature[0] != 'V' || info.signature[1] != 'E' ||
        info.signature[2] != 'S' || info.signature[DOS_VBE_SIG_LEN - 1] != 'A') {
        return 0;
    }
    if (info.version < DOS_VID_VBE_MIN_VER) return 0;

    u32 list_seg = (info.video_mode_ptr >> 16) & DOS_VID_FAR_OFF_MASK;
    u32 list_off = info.video_mode_ptr & DOS_VID_FAR_OFF_MASK;
    u32 list_lin = (list_seg << DOS_VID_FAR_SEG_SHIFT) + list_off;

    u16 modes[DOS_VID_VBE_MODE_MAX];
    i32 mode_cnt = 0;
    for (i32 i = 0; i < DOS_VID_VBE_MODE_MAX; ++i) {
        u16 m = 0u;
        dosmemget(list_lin + (u32)i * (u32)sizeof(u16), sizeof(u16), &m);
        if (m == DOS_VBE_MODE_END) break;
        modes[mode_cnt++] = m;
    }

    i32 best_score = 0;
    DosVideoMode best;
    mem_zero(&best, sizeof(best));
    for (i32 i = 0; i < mode_cnt; ++i) {
        mem_zero(&r, sizeof(r));
        r.x.ax = DOS_VBE_FN_GET_MODE;
        r.x.cx = modes[i];
        r.x.es = (u16)(__tb >> DOS_VID_FAR_SEG_SHIFT);
        r.x.di = (u16)(__tb & DOS_VID_FAR_LO_MASK);
        __dpmi_int(DOS_INT_VIDEO, &r);
        if (r.x.ax != DOS_VBE_OK_AX) continue;

        DosVbeModeInfo mi;
        dosmemget(__tb, sizeof(mi), &mi);
        i32 sc = dos_vid_score_mode(req_w, req_h, &mi);
        if (sc > best_score) {
            best_score = sc;
            best.w = (i32)mi.width;
            best.h = (i32)mi.height;
            best.pitch = (mi.lin_pitch > 0u) ? (i32)mi.lin_pitch : (i32)mi.pitch;
            best.bpp = (i32)mi.bpp;
            best.phys_base = mi.phys_base_ptr;
            best.mode_num = modes[i];
            best.red_mask = mi.red_mask;
            best.red_pos = mi.red_pos;
            best.green_mask = mi.green_mask;
            best.green_pos = mi.green_pos;
            best.blue_mask = mi.blue_mask;
            best.blue_pos = mi.blue_pos;
        }
    }
    if (best_score <= 0 || best.pitch <= 0) return 0;

    u32 lfb_bytes = (u32)best.pitch * (u32)best.h;
    lfb_bytes = (lfb_bytes + DOS_VID_LFB_ALIGN_MASK) & ~DOS_VID_LFB_ALIGN_MASK;
    if (lfb_bytes < DOS_VID_LFB_PAGE_BYTES) lfb_bytes = DOS_VID_LFB_PAGE_BYTES;

    g_dos_vid.lfb_map.address = best.phys_base;
    g_dos_vid.lfb_map.size = lfb_bytes;
    if (__dpmi_physical_address_mapping(&g_dos_vid.lfb_map) != 0) return 0;

    i32 sel = __dpmi_allocate_ldt_descriptors(1);
    if (sel < 0) {
        __dpmi_free_physical_address_mapping(&g_dos_vid.lfb_map);
        return 0;
    }
    if (__dpmi_set_segment_base_address(sel, g_dos_vid.lfb_map.address) != 0 ||
        __dpmi_set_segment_limit(sel, lfb_bytes - 1u) != 0) {
        __dpmi_free_ldt_descriptor(sel);
        __dpmi_free_physical_address_mapping(&g_dos_vid.lfb_map);
        return 0;
    }

    mem_zero(&r, sizeof(r));
    r.x.ax = DOS_VBE_FN_SET_MODE;
    r.x.bx = (u16)(best.mode_num | DOS_VBE_MODE_LFB_BIT);
    __dpmi_int(DOS_INT_VIDEO, &r);
    if (r.x.ax != DOS_VBE_OK_AX) {
        __dpmi_free_ldt_descriptor(sel);
        __dpmi_free_physical_address_mapping(&g_dos_vid.lfb_map);
        return 0;
    }

    g_dos_vid.mode = best;
    g_dos_vid.lfb_sel = sel;
    g_dos_vid.lfb_mapped = 1;
    g_dos_vid.gfx_mode_set = 1;
    return 1;
}

static void dos_vid_blit_rect_to_lfb(const u32 *src, i32 src_w, i32 sx, i32 sy,
                                     i32 dx, i32 dy, i32 w, i32 h) {
    if (!g_dos_vid.lfb_mapped || !src || w <= 0 || h <= 0) return;
    i32 bpp = g_dos_vid.mode.bpp;
    i32 bpx = dos_vid_bytes_per_px(bpp);
    i32 pitch = g_dos_vid.mode.pitch;
    usize row_bytes = (usize)w * (usize)bpx;

    if (bpp == DOS_BPP_32) {
        for (i32 r = 0; r < h; ++r) {
            const u32 *sr = src + (usize)(sy + r) * (usize)src_w + (usize)sx;
            u32 dst_off = (u32)(dy + r) * (u32)pitch + (u32)dx * (u32)DOS_BYTES_PER_PX_32;
            movedata(_my_ds(), (unsigned)(uptr)sr, (unsigned)g_dos_vid.lfb_sel, dst_off, row_bytes);
        }
        return;
    }

    if (!g_dos_vid.row_buf || (isize)row_bytes > g_dos_vid.row_buf_cap) return;
    for (i32 r = 0; r < h; ++r) {
        const u32 *sr = src + (usize)(sy + r) * (usize)src_w + (usize)sx;
        if (bpp == DOS_BPP_24) {
            os_dos_blit_xrgb_to_bgr24(g_dos_vid.row_buf, (i32)row_bytes, sr, w, 0, 0, w, 1);
        } else {
            os_dos_blit_xrgb_to_rgb565(g_dos_vid.row_buf, (i32)row_bytes, sr, w, 0, 0, w, 1);
        }
        u32 dst_off = (u32)(dy + r) * (u32)pitch + (u32)dx * (u32)bpx;
        movedata(_my_ds(), (unsigned)(uptr)g_dos_vid.row_buf, (unsigned)g_dos_vid.lfb_sel, dst_off, row_bytes);
    }
}

void dos_video_emergency_text_mode(void) {
    if (!g_dos_vid.gfx_mode_set) return;
    __dpmi_regs r;
    mem_zero(&r, sizeof(r));
    r.x.ax = DOS_VGA_TEXT_MODE_03;
    __dpmi_int(DOS_INT_VIDEO, &r);
    g_dos_vid.gfx_mode_set = 0;
}
#else
static b32 dos_vid_init_vbe(i32 req_w, i32 req_h) {
    i32 w = (req_w >= DOS_MIN_W) ? req_w : DOS_DEFAULT_W;
    i32 h = (req_h >= DOS_MIN_H) ? req_h : DOS_DEFAULT_H;
    g_dos_vid.mode.w = w;
    g_dos_vid.mode.h = h;
    g_dos_vid.mode.bpp = DOS_BPP_32;
    g_dos_vid.mode.pitch = w * DOS_BYTES_PER_PX_32;
    g_dos_vid.mode.phys_base = 0u;
    g_dos_vid.mode.mode_num = 0u;
    g_dos_vid.mock_lfb_bytes = (usize)g_dos_vid.mode.pitch * (usize)h;
    g_dos_vid.mock_lfb = (u8 *)os_mem_calloc(1u, g_dos_vid.mock_lfb_bytes);
    if (!g_dos_vid.mock_lfb) return 0;
    g_dos_vid.gfx_mode_set = 1;
    (void)dos_vid_score_mode;
    return 1;
}

static void dos_vid_blit_rect_to_lfb(const u32 *src, i32 src_w, i32 sx, i32 sy,
                                     i32 dx, i32 dy, i32 w, i32 h) {
    if (!g_dos_vid.mock_lfb || !src || w <= 0 || h <= 0) return;
    i32 bpp = g_dos_vid.mode.bpp;
    i32 bpx = dos_vid_bytes_per_px(bpp);
    i32 pitch = g_dos_vid.mode.pitch;
    u8 *dst = g_dos_vid.mock_lfb + (usize)dy * (usize)pitch + (usize)dx * (usize)bpx;
    const u32 *src_off = src + (usize)sy * (usize)src_w + (usize)sx;
    if (bpp == DOS_BPP_32) {
        os_dos_blit_xrgb_to_xrgb32(dst, pitch, src_off, src_w, 0, 0, w, h);
    } else if (bpp == DOS_BPP_24) {
        os_dos_blit_xrgb_to_bgr24(dst, pitch, src_off, src_w, 0, 0, w, h);
    } else {
        os_dos_blit_xrgb_to_rgb565(dst, pitch, src_off, src_w, 0, 0, w, h);
    }
}

void dos_video_emergency_text_mode(void) {
    g_dos_vid.gfx_mode_set = 0;
}
#endif

static void dos_vid_composite_cursor(void) {
    if (!g_dos_vid.active || !g_dos_vid.fb) return;
    i32 fb_w = g_dos_vid.mode.w;
    i32 fb_h = g_dos_vid.mode.h;
    i32 cx = g_dos_vid.mouse.x;
    i32 cy = g_dos_vid.mouse.y;
    i32 hx = 0;
    i32 hy = 0;
    os_dos_cursor_hotspot(g_dos_vid.cursor, &hx, &hy);

    i32 rx = 0;
    i32 ry = 0;
    i32 rw = 0;
    i32 rh = 0;
    if (!os_rect_clamp_fb(cx - hx, cy - hy, DOS_CURSOR_W, DOS_CURSOR_H, fb_w, fb_h,
                          &rx, &ry, &rw, &rh)) {
        g_dos_vid.prev_cur_valid = 0;
        return;
    }

    u32 patch[DOS_CURSOR_PIXELS];
    for (i32 row = 0; row < rh; ++row) {
        const u32 *sr = g_dos_vid.fb + (usize)(ry + row) * (usize)fb_w + (usize)rx;
        mem_copy(patch + (usize)row * (usize)rw, sr, (usize)rw * sizeof(u32));
    }
    os_dos_draw_cursor(patch, rw, rh, cx - rx, cy - ry, g_dos_vid.cursor);
    dos_vid_blit_rect_to_lfb(patch, rw, 0, 0, rx, ry, rw, rh);

    g_dos_vid.prev_cur_valid = 1;
    g_dos_vid.prev_cur_x = cx;
    g_dos_vid.prev_cur_y = cy;
    g_dos_vid.prev_cursor = g_dos_vid.cursor;
}

static void dos_vid_restore_prev_cursor(void) {
    if (!g_dos_vid.prev_cur_valid || !g_dos_vid.fb) return;
    i32 hx = 0;
    i32 hy = 0;
    os_dos_cursor_hotspot(g_dos_vid.prev_cursor, &hx, &hy);
    i32 rx = 0;
    i32 ry = 0;
    i32 rw = 0;
    i32 rh = 0;
    if (os_rect_clamp_fb(g_dos_vid.prev_cur_x - hx, g_dos_vid.prev_cur_y - hy,
                         DOS_CURSOR_W, DOS_CURSOR_H, g_dos_vid.mode.w, g_dos_vid.mode.h,
                         &rx, &ry, &rw, &rh)) {
        dos_vid_blit_rect_to_lfb(g_dos_vid.fb, g_dos_vid.mode.w, rx, ry, rx, ry, rw, rh);
    }
    g_dos_vid.prev_cur_valid = 0;
}

void dos_video_get_cursor_pos(i32 *out_x, i32 *out_y) {
    if (out_x) *out_x = g_dos_vid.mouse.x;
    if (out_y) *out_y = g_dos_vid.mouse.y;
}

/* ---- base/base_os.h Window & Event Loop API ---- */

void os_window_set_initial_placement(const OS_WindowPlacement *placement) {
    (void)placement;
}

b32 os_window_get_placement(OS_WindowPlacement *out) {
    if (!out || !g_dos_vid.active) return 0;
    out->x = 0;
    out->y = 0;
    out->w = g_dos_vid.mode.w;
    out->h = g_dos_vid.mode.h;
    out->has_pos = 1;
    out->maximized = 1;
    return 1;
}

void os_window_set_custom_chrome(b32 enabled) { g_dos_vid.custom_chrome = enabled ? 1 : 0; }
b32  os_window_has_custom_chrome(void) { return g_dos_vid.custom_chrome; }

void os_window_set_caption_rect(i32 x, i32 y, i32 w, i32 h) {
    (void)x;
    (void)y;
    (void)w;
    (void)h;
}

void os_window_set_ime_spot(i32 x, i32 y, i32 w, i32 h) {
    (void)x;
    (void)y;
    (void)w;
    (void)h;
}

void os_window_ime_commit(void) {}

void os_window_set_frame_theme(b32 is_dark, u32 border_rgb) {
    (void)is_dark;
    (void)border_rgb;
}

void os_window_set_bg_color(u32 bg_rgb) { g_dos_vid.bg_rgb = bg_rgb; }

void os_window_set_resize_cb(void (*cb)(void *ctx), void *ctx) {
    g_dos_vid.resize_cb = cb;
    g_dos_vid.resize_ctx = ctx;
}

void os_window_minimize(void) {}
void os_window_set_start_hidden(b32 hidden) { (void)hidden; }
void os_window_show(void) { g_dos_vid.visible = 1; }
void os_window_hide(void) { g_dos_vid.visible = 0; }
void os_window_focus(void) {}

void os_window_set_pos(i32 screen_x, i32 screen_y) {
    (void)screen_x;
    (void)screen_y;
}

b32 os_window_get_screen_rect(i32 *out_x, i32 *out_y, i32 *out_w, i32 *out_h) {
    if (!g_dos_vid.active) return 0;
    if (out_x) *out_x = 0;
    if (out_y) *out_y = 0;
    if (out_w) *out_w = g_dos_vid.mode.w;
    if (out_h) *out_h = g_dos_vid.mode.h;
    return 1;
}

b32 os_cursor_screen_pos(i32 *out_x, i32 *out_y) {
    if (!g_dos_vid.active) return 0;
    dos_video_get_cursor_pos(out_x, out_y);
    return 1;
}

u32 os_window_other_pid_at_screen_pos(i32 screen_x, i32 screen_y) {
    (void)screen_x;
    (void)screen_y;
    return 0u;
}

b32 os_drag_preview_show(i32 screen_x, i32 screen_y, i32 w, i32 h, const u32 *bgra_pixels) {
    (void)screen_x;
    (void)screen_y;
    (void)w;
    (void)h;
    (void)bgra_pixels;
    return 0;
}

void os_drag_preview_move(i32 screen_x, i32 screen_y) {
    (void)screen_x;
    (void)screen_y;
}

void os_drag_preview_hide(void) {}
void os_window_toggle_maximize(void) { g_dos_vid.maximized = !g_dos_vid.maximized; }
b32  os_window_is_maximized(void) { return 1; }
void os_window_toggle_fullscreen(void) { g_dos_vid.fullscreen = 1; }
b32  os_window_is_fullscreen(void) { return 1; }

b32 os_window_init(i32 w, i32 h, const char *title) {
    if (g_dos_vid.active) return 1;
    mem_zero(&g_dos_vid, sizeof(g_dos_vid));
    if (title) cstr_copy_cstr(g_dos_vid.title, DOS_TITLE_CAP, title);
    if (!dos_vid_init_vbe(w, h)) return 0;

    usize fb_pixels = (usize)g_dos_vid.mode.w * (usize)g_dos_vid.mode.h;
    g_dos_vid.fb = (u32 *)os_mem_calloc(fb_pixels, sizeof(u32));
    if (!g_dos_vid.fb) {
        os_window_shutdown();
        return 0;
    }

    isize row_cap = (isize)g_dos_vid.mode.w * (isize)DOS_BYTES_PER_PX_32;
    g_dos_vid.row_buf = (u8 *)os_mem_alloc((usize)row_cap);
    if (!g_dos_vid.row_buf) {
        os_window_shutdown();
        return 0;
    }
    g_dos_vid.row_buf_cap = row_cap;

    os_dos_mouse_init_hw(&g_dos_vid.mouse, g_dos_vid.mode.w, g_dos_vid.mode.h);
    g_dos_vid.cursor = OS_CURSOR_ARROW;
    g_dos_vid.active = 1;
    g_dos_vid.first_poll = 1;
    g_dos_vid.fullscreen = 1;
    g_dos_vid.maximized = 1;
    g_dos_vid.visible = 1;
    return 1;
}

void os_window_shutdown(void) {
    dos_video_emergency_text_mode();
#ifdef __DJGPP__
    if (g_dos_vid.lfb_mapped) {
        __dpmi_free_ldt_descriptor(g_dos_vid.lfb_sel);
        __dpmi_free_physical_address_mapping(&g_dos_vid.lfb_map);
        g_dos_vid.lfb_mapped = 0;
    }
#else
    if (g_dos_vid.mock_lfb) {
        os_mem_free(g_dos_vid.mock_lfb);
        g_dos_vid.mock_lfb = 0;
        g_dos_vid.mock_lfb_bytes = 0u;
    }
#endif
    if (g_dos_vid.row_buf) {
        os_mem_free(g_dos_vid.row_buf);
        g_dos_vid.row_buf = 0;
    }
    if (g_dos_vid.fb) {
        os_mem_free(g_dos_vid.fb);
        g_dos_vid.fb = 0;
    }
    g_dos_vid.active = 0;
    g_dos_vid.prev_cur_valid = 0;
}

b32  os_window_should_close(void) { return g_dos_vid.should_close; }
void os_window_request_quit(void) { g_dos_vid.should_close = 1; }

void os_window_poll(OS_Input *inp) {
    if (!inp) return;
    inp->key_count = 0;
    inp->text_len = 0;
    inp->scroll_x = 0.0f;
    inp->scroll_y = 0.0f;
    inp->scroll_is_smooth = 0;
    inp->ime_changed = 0;
    inp->exposed = g_dos_vid.first_poll ? 1 : 0;
    g_dos_vid.first_poll = 0;
    for (i32 i = 0; i < OS_MBTN_COUNT; ++i) {
        inp->btn_pressed[i] = 0;
        inp->btn_released[i] = 0;
    }

    inp->win_w = g_dos_vid.mode.w;
    inp->win_h = g_dos_vid.mode.h;
    inp->focused = 1;
    inp->visible = g_dos_vid.visible;
    inp->minimized = 0;
    inp->refresh_hz = DOS_REFRESH_HZ;
    inp->drag_hovering = 0;
    inp->has_dropped_files = 0;
    inp->has_dropped_text = 0;

    if (g_dos_vid.active) {
        os_dos_input_poll_hw(&g_dos_vid.mouse, inp);
    }
}

void os_window_wait_event(i32 timeout_ms) {
    if (timeout_ms == 0) return;
    i32 wait_ms = (timeout_ms < 0 || timeout_ms > DOS_VID_WAIT_MAX_MS)
        ? DOS_VID_WAIT_SLICE_MS
        : i32_min(timeout_ms, DOS_VID_WAIT_SLICE_MS);
    os_delay_ms(wait_ms);
}

void os_window_set_extra_wait_fd(i32 fd) { (void)fd; }

void os_window_set_extra_wait_fd_ex(i32 fd, b32 want_write) {
    (void)fd;
    (void)want_write;
}

void os_window_set_extra_wait_handle(void *handle) { (void)handle; }
f32  os_window_refresh_hz(void) { return DOS_REFRESH_HZ; }

b32 os_window_wait_vsync(void) {
#ifdef __DJGPP__
    if (!g_dos_vid.gfx_mode_set) return 0;
    for (i32 i = 0; i < DOS_VID_VSYNC_SPIN_MAX; ++i) {
        if ((inportb(DOS_VID_VGA_STATUS_PORT) & DOS_VID_VGA_VRETRACE) == 0u) break;
    }
    for (i32 i = 0; i < DOS_VID_VSYNC_SPIN_MAX; ++i) {
        if ((inportb(DOS_VID_VGA_STATUS_PORT) & DOS_VID_VGA_VRETRACE) != 0u) return 1;
    }
#endif
    return 0;
}

u32 *os_window_pixels(i32 *out_w, i32 *out_h) {
    if (out_w) *out_w = g_dos_vid.mode.w;
    if (out_h) *out_h = g_dos_vid.mode.h;
    return g_dos_vid.fb;
}

u64 os_window_fb_bytes(i32 *out_buf_count, i32 *out_w, i32 *out_h) {
    if (out_buf_count) *out_buf_count = g_dos_vid.fb ? 1 : 0;
    if (out_w) *out_w = g_dos_vid.mode.w;
    if (out_h) *out_h = g_dos_vid.mode.h;
    if (!g_dos_vid.fb) return 0u;
    return (u64)g_dos_vid.mode.w * (u64)g_dos_vid.mode.h * (u64)sizeof(u32);
}

void os_window_prewarm(void) {}
b32  os_window_fb_preserved(void) { return 1; }

void os_window_present_rects(const OS_Rect *rects, isize count) {
    if (!g_dos_vid.active || !g_dos_vid.fb) return;
    dos_vid_restore_prev_cursor();
    if (!rects || count <= 0) {
        dos_vid_blit_rect_to_lfb(g_dos_vid.fb, g_dos_vid.mode.w,
                                 0, 0, 0, 0, g_dos_vid.mode.w, g_dos_vid.mode.h);
    } else {
        for (isize i = 0; i < count; ++i) {
            i32 rx = 0;
            i32 ry = 0;
            i32 rw = 0;
            i32 rh = 0;
            if (os_rect_clamp_fb(rects[i].x, rects[i].y, rects[i].w, rects[i].h,
                                 g_dos_vid.mode.w, g_dos_vid.mode.h, &rx, &ry, &rw, &rh)) {
                dos_vid_blit_rect_to_lfb(g_dos_vid.fb, g_dos_vid.mode.w, rx, ry, rx, ry, rw, rh);
            }
        }
    }
    dos_vid_composite_cursor();
}

void os_window_present(void) { os_window_present_rects(0, 0); }

void os_set_window_title(const char *title) {
    if (!title) return;
    cstr_copy_cstr(g_dos_vid.title, DOS_TITLE_CAP, title);
}

void os_set_window_icon(const OS_IconImage *icons, isize count) {
    (void)icons;
    (void)count;
}

void os_set_cursor(OS_Cursor cursor) { g_dos_vid.cursor = cursor; }
void os_wake_event_loop(void) {}

isize os_window_take_dropped_files(Arena *a, Str *out_paths, isize max_paths) {
    (void)a;
    (void)out_paths;
    (void)max_paths;
    return 0;
}

Str os_window_take_dropped_text(Arena *a) {
    (void)a;
    return STR_EMPTY;
}

b32 os_window_begin_drag_text(Str utf8_text) {
    (void)utf8_text;
    return 0;
}

b32 os_window_begin_drag_file(const char *abs_path) {
    (void)abs_path;
    return 0;
}

/* ---- Offline DOS Stubs: Video, HTTP & IPC ---- */

void os_http_set_gate(OS_HttpGate gate) { (void)gate; }

b32 os_http_get_sync(const char *u, const char *ims, isize mb, u8 **ob, isize *ol,
                     i32 *os, char lm[LM_CAP], char er[ERR_CAP]) {
    (void)u;
    (void)ims;
    (void)mb;
    if (ob) *ob = 0;
    if (ol) *ol = 0;
    if (os) *os = 0;
    if (lm) lm[0] = 0;
    if (er) cstr_copy_cstr(er, ERR_CAP, "Offline on DOS");
    return 0;
}

b32 os_http_get_stream(const char *u, isize mb, OS_HttpStreamChunkFn cb, void *ctx,
                       i32 *os, char er[ERR_CAP]) {
    (void)u;
    (void)mb;
    (void)cb;
    (void)ctx;
    if (os) *os = 0;
    if (er) cstr_copy_cstr(er, ERR_CAP, "Offline on DOS");
    return 0;
}

void os_http_preconnect(const char *origin_url) { (void)origin_url; }

void os_http_get_batch(OS_HttpBatchPullFn p, OS_HttpBatchDoneFn d, void *c) {
    (void)p;
    (void)d;
    (void)c;
}

void os_http_batch_wake(void) {}

void os_video_prewarm(void) {}
void os_video_set_cache_dir(const char *dir) { (void)dir; }

b32 os_video_is_cached(const char *url) {
    (void)url;
    return 0;
}

OS_VideoHandle os_video_open(const char *u, f32 v, b32 l) {
    (void)u;
    (void)v;
    (void)l;
    OS_VideoHandle h = {0};
    return h;
}

OS_VideoFrame os_video_poll(OS_VideoHandle h, b32 *nf) {
    (void)h;
    if (nf) *nf = 0;
    OS_VideoFrame f;
    mem_zero(&f, sizeof(f));
    f.failed = 1;
    return f;
}

void os_video_set_playing(OS_VideoHandle h, b32 p) {
    (void)h;
    (void)p;
}

void os_video_set_volume(OS_VideoHandle h, f32 v, b32 m) {
    (void)h;
    (void)v;
    (void)m;
}

void os_video_set_loop(OS_VideoHandle h, b32 l) {
    (void)h;
    (void)l;
}

void os_video_seek(OS_VideoHandle h, f64 s, b32 a) {
    (void)h;
    (void)s;
    (void)a;
}

void os_video_close(OS_VideoHandle h) { (void)h; }

u64 os_video_ram_bytes(i32 *cnt) {
    if (cnt) *cnt = 0;
    return 0u;
}

b32 os_ipc_listen(OS_IpcServer *s, const char *ep) {
    (void)ep;
    if (s) mem_zero(s, sizeof(*s));
    return 0;
}

void os_ipc_close(OS_IpcServer *s) {
    if (s) mem_zero(s, sizeof(*s));
}

isize os_ipc_poll_req(OS_IpcServer *s, u8 *b, isize c) {
    (void)s;
    (void)b;
    (void)c;
    return 0;
}

b32 os_ipc_poll_req_view(OS_IpcServer *s, const u8 **d, isize *l) {
    (void)s;
    if (d) *d = 0;
    if (l) *l = 0;
    return 0;
}

b32 os_ipc_reply(OS_IpcServer *s, const u8 *d, isize l) {
    (void)s;
    (void)d;
    (void)l;
    return 0;
}

void os_ipc_abort_client(OS_IpcServer *s, const u8 *d, isize l) {
    (void)s;
    (void)d;
    (void)l;
}

b32 os_ipc_is_alive(const OS_IpcServer *s) { return s ? s->active : 0; }

i32 os_ipc_wait_fd(const OS_IpcServer *s) {
    (void)s;
    return IDX_NONE;
}

void *os_ipc_wait_handle(const OS_IpcServer *s) {
    (void)s;
    return 0;
}

b32 os_ipc_want_write(const OS_IpcServer *s) {
    (void)s;
    return 0;
}

b32 os_ipc_tick_tx(OS_IpcServer *s, f64 t) {
    (void)s;
    (void)t;
    return 0;
}

b32 os_ipc_connect_send(const char *ep, const u8 *r, isize rl, u8 **o, isize *ol) {
    (void)ep;
    (void)r;
    (void)rl;
    if (o) *o = 0;
    if (ol) *ol = 0;
    return 0;
}

b32 os_subproc_spawn(const char *e, const char *const *a, OS_Subproc *o) {
    (void)e;
    (void)a;
    if (o) mem_zero(o, sizeof(*o));
    return 0;
}

b32 os_subproc_spawn_ex(const char *e, const char *const *a, const char *c, OS_Subproc *o) {
    (void)e;
    (void)a;
    (void)c;
    if (o) mem_zero(o, sizeof(*o));
    return 0;
}

b32 os_subproc_write_all(OS_Subproc *p, const u8 *d, isize l, i32 t) {
    (void)p;
    (void)d;
    (void)l;
    (void)t;
    return 0;
}

isize os_subproc_read_exact(OS_Subproc *p, u8 *d, isize l, i32 t) {
    (void)p;
    (void)d;
    (void)l;
    (void)t;
    return 0;
}

isize os_subproc_read_avail(OS_Subproc *p, u8 *d, isize c, i32 t) {
    (void)p;
    (void)d;
    (void)c;
    (void)t;
    return 0;
}

void os_subproc_close_stdin(OS_Subproc *p) { (void)p; }

b32 os_subproc_is_alive(OS_Subproc *p, i32 *ec) {
    (void)p;
    if (ec) *ec = 0;
    return 0;
}

void os_subproc_kill(OS_Subproc *p) { (void)p; }

b32 os_set_taskbar_actions(const char *a, const char *e, const char *c,
                           const OS_TaskbarAction *act, isize n) {
    (void)a;
    (void)e;
    (void)c;
    (void)act;
    (void)n;
    return 0;
}
