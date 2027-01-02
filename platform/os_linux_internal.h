#pragma once

/*
 * Internal contracts shared across Linux OS translation units:
 *   os_linux_sys.c, os_linux_font.c, os_linux_x11.c, os_linux_net.c, os_linux_media.c
 */

#include "platform/os_linux_compat.h"
#include "base/base_os.h"

/* POSIX full-buffer I/O helpers (implemented in platform/os_linux_sys.c) */
b32   linux_write_all(int fd, const u8 *buf, isize len);
isize linux_read_all(int fd, u8 *buf, isize cap);
b32   linux_http_get_range(const char *url, i64 range_start, i64 range_end, isize max_bytes,
                           u8 **out_body, isize *out_len, i32 *out_status);
void  linux_fs_set_errno(int err_no);
void  linux_fs_set_err(OS_FsErr err);
u64   linux_peak_rss_bytes(void);

/* Shared Linux media constants (keeps os_linux_media.c under 1000 lines) */
enum {
    MEDIA_MAX_JPEG_DENOM     = 8,
    MEDIA_RGB_BYTES          = 3,
    MEDIA_RGBA_BYTES         = 4,
    MEDIA_ALPHA_OPAQUE       = 0xFF000000u,
    MEDIA_JPEG_MIN_LEN       = 4,
    MEDIA_PNG_MIN_LEN        = 8,
    MEDIA_PNG_BIT_DEPTH_8    = 8,
    MEDIA_PNG_BIT_DEPTH_16   = 16,
    MEDIA_PNG_INIT_CAP       = 65536,
    MEDIA_PNG_MAX_MB         = 32,
    MEDIA_WEBP_MIN_LEN       = 12,
    MEDIA_WEBP_FOURCC_OFF    = 8,
    MEDIA_IMG_SNIFF_MIN      = 8,
    MEDIA_JPEG_MAGIC_0       = 0xFFu,
    MEDIA_JPEG_MAGIC_1       = 0xD8u,
    MEDIA_PNG_MAGIC_0        = 0x89u,
    MEDIA_GST_PTR_SLOTS      = 4,
    MEDIA_VID_BUF_BYTES      = 2 * 1024 * 1024,
    MEDIA_VID_EXT_CAP        = 10,
    MEDIA_VID_EXT_MAX        = 8,
    MEDIA_VID_MAX_DIM        = 4096,
    MEDIA_VID_DL_MAX_MB      = 256,
    MEDIA_VID_URI_CAP        = 640,
    MEDIA_VID_LOCAL_CAP      = 560,
    MEDIA_VID_CACHE_DIR_CAP  = 480,
    MEDIA_VID_FILE_SCHEME_LEN = 7,
};

static const f64 MEDIA_VID_NS_PER_SEC       = 1e9;
static const f64 MEDIA_VID_INV_NS_PER_SEC   = 1e-9;
static const f32 MEDIA_VID_MUTE_EPS         = 0.001f;
static const f64 MEDIA_VID_DEFAULT_DUR_SEC  = 3600.0;
static const f64 MEDIA_VID_ACCURATE_DUR_SEC = 60.0;
