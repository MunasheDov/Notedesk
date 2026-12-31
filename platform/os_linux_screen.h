#pragma once

/*
 * Linux Screen-Type Detection Helper (Xft XResourceManager + XRandR + DRM sysfs EDID).
 * Pure C11, 100% dlopen — zero X11/XRandR compile-time header dependencies.
 */

#include "platform/os_display_edid.h"
#include "base/base_dl.h"

#include <dirent.h>
#include <fcntl.h>
#include <unistd.h>

enum {
    LIN_EDID_BUF_CAP       = 256,
    LIN_DEV_NAME_CAP       = 64,
    LIN_DRM_PATH_CAP       = 512,
    LIN_DRM_STATUS_CAP     = 32,
    LIN_RR_ROTATE_90       = 2,
    LIN_RR_ROTATE_180      = 4,
    LIN_RR_ROTATE_270      = 8,
    LIN_SUBPX_RGB          = 1,
    LIN_SUBPX_BGR          = 2,
    LIN_SUBPX_VRGB         = 3,
    LIN_SUBPX_VBGR         = 4,
    LIN_SUBPX_NONE         = 5,
    LIN_XA_INTEGER         = 19,
    LIN_EDID_LONG_LEN      = 64,
    LIN_XFT_VAL_CAP        = 32,
    LIN_FC_SUBPX_RGB       = 1,
    LIN_FC_SUBPX_BGR       = 2,
    LIN_FC_SUBPX_VRGB      = 3,
    LIN_FC_SUBPX_VBGR      = 4,
    LIN_FC_SUBPX_NONE      = 5,
};

typedef unsigned long LinXID;
typedef unsigned long LinAtom;
typedef unsigned long LinTime;

typedef struct {
    LinTime  timestamp;
    LinTime  config_timestamp;
    int      ncrtc;
    LinXID  *crtcs;
    int      noutput;
    LinXID  *outputs;
    int      nmode;
    void    *modes;
} LinXRRScreenResources;

typedef struct {
    LinTime        timestamp;
    int            x, y;
    unsigned int   width, height;
    LinXID         mode;
    unsigned short rotation;
    int            noutput;
    LinXID        *outputs;
    unsigned short rotations;
    int            npossible;
    LinXID        *possible;
} LinXRRCrtcInfo;

typedef struct {
    LinTime        timestamp;
    LinXID         crtc;
    char          *name;
    int            name_len;
    unsigned long  mm_width;
    unsigned long  mm_height;
    unsigned short connection;
    unsigned short subpixel_order;
    int            ncrtc;
    LinXID        *crtcs;
    int            nclone;
    LinXID        *clones;
    int            nmode;
    int            npreferred;
    LinXID        *modes;
} LinXRROutputInfo;

static inline OS_OsSubpxPref os_linux_subpx_from_code(int code) {
    switch (code) {
    case LIN_SUBPX_RGB:  return OS_SUBPX_PREF_RGB;
    case LIN_SUBPX_BGR:  return OS_SUBPX_PREF_BGR;
    case LIN_SUBPX_VRGB:
    case LIN_SUBPX_VBGR: return OS_SUBPX_PREF_VERTICAL;
    case LIN_SUBPX_NONE: return OS_SUBPX_PREF_NONE;
    default:             return OS_SUBPX_PREF_UNKNOWN;
    }
}

static inline b32 os_linux_xft_find_value(const char *rm, const char *key, char *out, isize out_cap) {
    if (!rm || !key || !out || out_cap <= 0) return 0;
    out[0] = '\0';
    isize klen = 0;
    while (key[klen]) ++klen;
    const char *p = rm;
    while (*p) {
        b32 match = 1;
        for (isize i = 0; i < klen; ++i) {
            if (p[i] != key[i]) {
                match = 0;
                break;
            }
        }
        if (match) {
            const char *v = p + klen;
            while (*v == ' ' || *v == '\t') ++v;
            isize n = 0;
            while (*v && *v != '\n' && *v != '\r' && *v != ' ' && *v != '\t' && n < out_cap - 1) {
                out[n++] = *v++;
            }
            out[n] = '\0';
            return n > 0;
        }
        while (*p && *p != '\n') ++p;
        if (*p == '\n') ++p;
    }
    return 0;
}

static inline OS_OsSubpxPref os_linux_parse_xft_pref(const char *rm) {
    if (!rm) return OS_SUBPX_PREF_UNKNOWN;
    char val[LIN_XFT_VAL_CAP];
    if (os_linux_xft_find_value(rm, "Xft.antialias:", val, (isize)sizeof(val))) {
        Str s = str_from_cstr(val);
        if (str_eq_nocase(s, STR("0")) || str_eq_nocase(s, STR("false"))) {
            return OS_SUBPX_PREF_NONE;
        }
    }
    if (os_linux_xft_find_value(rm, "Xft.rgba:", val, (isize)sizeof(val))) {
        Str s = str_from_cstr(val);
        if (str_eq_nocase(s, STR("rgb")))  return OS_SUBPX_PREF_RGB;
        if (str_eq_nocase(s, STR("bgr")))  return OS_SUBPX_PREF_BGR;
        if (str_eq_nocase(s, STR("vrgb"))) return OS_SUBPX_PREF_VERTICAL;
        if (str_eq_nocase(s, STR("vbgr"))) return OS_SUBPX_PREF_VERTICAL;
        if (str_eq_nocase(s, STR("none"))) return OS_SUBPX_PREF_NONE;
    }
    return OS_SUBPX_PREF_UNKNOWN;
}

static inline isize os_linux_read_drm_edid(u8 *out_edid, isize out_cap, char *out_name, isize name_cap) {
    DIR *dir = opendir("/sys/class/drm");
    if (!dir) return 0;
    isize got = 0;
    struct dirent *ent;
    while ((ent = readdir(dir)) != 0) {
        if (!str_starts_with(str_from_cstr(ent->d_name), STR("card"))) {
            continue;
        }
        b32 has_dash = 0;
        for (isize i = 0; ent->d_name[i]; ++i) {
            if (ent->d_name[i] == '-') {
                has_dash = 1;
                break;
            }
        }
        if (!has_dash) continue;

        char spath[LIN_DRM_PATH_CAP];
        cstr_fmt(spath, (isize)sizeof(spath), "/sys/class/drm/%s/status", ent->d_name);
        int sfd = open(spath, O_RDONLY);
        if (sfd < 0) continue;
        char sbuf[LIN_DRM_STATUS_CAP];
        isize sn = (isize)read(sfd, sbuf, sizeof(sbuf) - 1);
        close(sfd);
        if (sn <= 0) continue;
        sbuf[sn] = '\0';
        Str st = str_from_cstr(sbuf);
        if (!str_starts_with(st, STR("connected"))) continue;

        char epath[LIN_DRM_PATH_CAP];
        cstr_fmt(epath, (isize)sizeof(epath), "/sys/class/drm/%s/edid", ent->d_name);
        int efd = open(epath, O_RDONLY);
        if (efd < 0) continue;
        isize en = (isize)read(efd, out_edid, (usize)out_cap);
        close(efd);
        if (en >= OS_EDID_MIN_LEN) {
            got = en;
            if (out_name && name_cap > 0 && !out_name[0]) {
                cstr_copy_cstr(out_name, name_cap, ent->d_name);
            }
            break;
        }
    }
    closedir(dir);
    return got;
}

static inline OS_ScreenFontInfo os_linux_detect_screen_info(f32 dpi_scale, OS_OsSubpxPref fc_pref) {
    OS_OsSubpxPref os_pref = OS_SUBPX_PREF_UNKNOWN;
    OS_OsSubpxPref rr_pref = OS_SUBPX_PREF_UNKNOWN;
    i32  pix_w = 0;
    i32  pix_h = 0;
    i32  rr_mm_w = 0;
    i32  rr_mm_h = 0;
    i32  rotation_deg = 0;
    u8   edid_buf[LIN_EDID_BUF_CAP];
    isize edid_len = 0;
    char dev_name[LIN_DEV_NAME_CAP];
    dev_name[0] = '\0';

    static struct {
        void  *xlib;
        void  *rlib;
        b32    x_tried;
        b32    x_ok;
        b32    r_tried;
        b32    r_ok;
        void  *(*open_display)(const char *);
        int    (*close_display)(void *);
        LinXID (*default_root)(void *);
        char  *(*rm_string)(void *);
        LinAtom (*intern_atom)(void *, const char *, int);
        int    (*xfree)(void *);
        LinXRRScreenResources *(*get_res_cur)(void *, LinXID);
        LinXRRScreenResources *(*get_res)(void *, LinXID);
        void                   (*free_res)(LinXRRScreenResources *);
        LinXRRCrtcInfo        *(*get_crtc)(void *, LinXRRScreenResources *, LinXID);
        void                   (*free_crtc)(LinXRRCrtcInfo *);
        LinXRROutputInfo      *(*get_out)(void *, LinXRRScreenResources *, LinXID);
        void                   (*free_out)(LinXRROutputInfo *);
        int                    (*get_out_prop)(void *, LinXID, LinAtom, long, long,
                                               int, int, LinAtom, LinAtom *, int *,
                                               unsigned long *, unsigned long *,
                                               unsigned char **);
    } s_dl = {0};

    if (!s_dl.x_tried) {
        s_dl.x_tried = 1;
        static const char *const kX11Names[] = { "libX11.so.6", "libX11.so" };
        s_dl.xlib = dl_open_any(kX11Names, countof(kX11Names));
        if (s_dl.xlib) {
            const DlSym kX11Syms[] = {
                DL_REQ_ENTRY(s_dl.open_display,  "XOpenDisplay"),
                DL_REQ_ENTRY(s_dl.close_display, "XCloseDisplay"),
                DL_REQ_ENTRY(s_dl.default_root,  "XDefaultRootWindow"),
                DL_OPT_ENTRY(s_dl.rm_string,     "XResourceManagerString"),
                DL_OPT_ENTRY(s_dl.intern_atom,   "XInternAtom"),
                DL_OPT_ENTRY(s_dl.xfree,         "XFree"),
            };
            s_dl.x_ok = dl_load_syms(s_dl.xlib, kX11Syms, countof(kX11Syms));
        }
    }
    if (s_dl.x_ok) {
        void *dpy = s_dl.open_display(0);
        if (dpy) {
            if (s_dl.rm_string) {
                const char *rm = s_dl.rm_string(dpy);
                os_pref = os_linux_parse_xft_pref(rm);
            }
            if (!s_dl.r_tried) {
                s_dl.r_tried = 1;
                static const char *const kRrNames[] = { "libXrandr.so.2", "libXrandr.so" };
                s_dl.rlib = dl_open_any(kRrNames, countof(kRrNames));
                if (s_dl.rlib) {
                    const DlSym kRrSyms[] = {
                        DL_OPT_ENTRY(s_dl.get_res_cur,  "XRRGetScreenResourcesCurrent"),
                        DL_OPT_ENTRY(s_dl.get_res,      "XRRGetScreenResources"),
                        DL_REQ_ENTRY(s_dl.free_res,     "XRRFreeScreenResources"),
                        DL_REQ_ENTRY(s_dl.get_crtc,     "XRRGetCrtcInfo"),
                        DL_REQ_ENTRY(s_dl.free_crtc,    "XRRFreeCrtcInfo"),
                        DL_REQ_ENTRY(s_dl.get_out,      "XRRGetOutputInfo"),
                        DL_REQ_ENTRY(s_dl.free_out,     "XRRFreeOutputInfo"),
                        DL_OPT_ENTRY(s_dl.get_out_prop, "XRRGetOutputProperty"),
                    };
                    s_dl.r_ok = dl_load_syms(s_dl.rlib, kRrSyms, countof(kRrSyms)) &&
                                (s_dl.get_res_cur || s_dl.get_res);
                }
            }
            if (s_dl.r_ok) {
                LinXID root = s_dl.default_root(dpy);
                LinXRRScreenResources *res = s_dl.get_res_cur
                    ? s_dl.get_res_cur(dpy, root)
                    : s_dl.get_res(dpy, root);
                if (res) {
                    for (int ci = 0; ci < res->ncrtc; ++ci) {
                        LinXRRCrtcInfo *crtc = s_dl.get_crtc(dpy, res, res->crtcs[ci]);
                        if (!crtc) continue;
                        if (crtc->width > 0 && crtc->height > 0 && crtc->noutput > 0) {
                            pix_w = (i32)crtc->width;
                            pix_h = (i32)crtc->height;
                            if (crtc->rotation == LIN_RR_ROTATE_90) {
                                rotation_deg = OS_EDID_ROT_90;
                            } else if (crtc->rotation == LIN_RR_ROTATE_180) {
                                rotation_deg = OS_EDID_ROT_180;
                            } else if (crtc->rotation == LIN_RR_ROTATE_270) {
                                rotation_deg = OS_EDID_ROT_270;
                            }
                            LinXID out_id = crtc->outputs[0];
                            LinXRROutputInfo *oi = s_dl.get_out(dpy, res, out_id);
                            if (oi) {
                                rr_pref = os_linux_subpx_from_code((int)oi->subpixel_order);
                                rr_mm_w = (i32)oi->mm_width;
                                rr_mm_h = (i32)oi->mm_height;
                                if (oi->name && oi->name_len > 0) {
                                    isize n = (isize)oi->name_len;
                                    if (n >= LIN_DEV_NAME_CAP) n = LIN_DEV_NAME_CAP - 1;
                                    mem_copy(dev_name, oi->name, n);
                                    dev_name[n] = '\0';
                                }
                                s_dl.free_out(oi);
                            }
                            if (s_dl.get_out_prop && s_dl.intern_atom && s_dl.xfree) {
                                LinAtom edid_atom = s_dl.intern_atom(dpy, "EDID", 1);
                                if (edid_atom) {
                                    LinAtom actual_type = 0;
                                    int actual_fmt = 0;
                                    unsigned long nitems = 0;
                                    unsigned long bytes_after = 0;
                                    unsigned char *prop = 0;
                                    if (s_dl.get_out_prop(dpy, out_id, edid_atom, 0,
                                                          LIN_EDID_LONG_LEN, 0, 0,
                                                          LIN_XA_INTEGER, &actual_type,
                                                          &actual_fmt, &nitems,
                                                          &bytes_after, &prop) == 0 && prop) {
                                        if (nitems > 0) {
                                            isize copy_n = (isize)nitems;
                                            if (copy_n > LIN_EDID_BUF_CAP) copy_n = LIN_EDID_BUF_CAP;
                                            mem_copy(edid_buf, prop, copy_n);
                                            edid_len = copy_n;
                                        }
                                        s_dl.xfree(prop);
                                    }
                                }
                            }
                            s_dl.free_crtc(crtc);
                            break;
                        }
                        s_dl.free_crtc(crtc);
                    }
                    s_dl.free_res(res);
                }
            }
            s_dl.close_display(dpy);
        }
    }

    if (os_pref == OS_SUBPX_PREF_UNKNOWN && fc_pref != OS_SUBPX_PREF_UNKNOWN) {
        os_pref = fc_pref;
    }
    if (os_pref == OS_SUBPX_PREF_UNKNOWN && rr_pref != OS_SUBPX_PREF_UNKNOWN) {
        os_pref = rr_pref;
    }
    if (edid_len < OS_EDID_MIN_LEN) {
        edid_len = os_linux_read_drm_edid(edid_buf, LIN_EDID_BUF_CAP, dev_name, LIN_DEV_NAME_CAP);
    }

    OS_ScreenFontInfo si = os_screen_decide_render_mode(
        dpi_scale, pix_w, pix_h, rotation_deg, os_pref, edid_buf, edid_len, dev_name);
    if (si.ppi <= 0 && rr_mm_w > 0 && rr_mm_h > 0 && pix_w > 0 && pix_h > 0) {
        i32 ppi = os_screen_compute_ppi(pix_w, pix_h, rr_mm_w, rr_mm_h);
        si.ppi = ppi;
        if (ppi >= OS_EDID_HIDPI_PPI && si.detected_mode != OS_FONT_RENDER_GRAYSCALE) {
            si.detected_mode = OS_FONT_RENDER_GRAYSCALE;
            si.reason = OS_SCREEN_REASON_HIDPI;
        }
    }
    return si;
}
