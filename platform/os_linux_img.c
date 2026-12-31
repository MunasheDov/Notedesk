/*
 * Linux Hardened Image Decoders (dlopen libturbojpeg, libjpeg, libpng16, libwebp + base_gif.h)
 * and Video Playback (dlopen GStreamer 1.0 playbin + BGRA appsink) (Pure C11).
 */

#define _POSIX_C_SOURCE 200809L
#define _DEFAULT_SOURCE

#include "platform/os_linux_internal.h"
#include "base/base_gif.h"
#include "base/base_dl.h"
#include "base/base_prof.h"

#include <pthread.h>
#include <setjmp.h>
#include <stdio.h>
#include <sys/stat.h>
#include <unistd.h>

#include <jpeglib.h>
#include <png.h>

static pthread_mutex_t g_img_dl_mu = PTHREAD_MUTEX_INITIALIZER;

static void img_set_single_frame(OS_DecodedImage *out, u32 *pixels, i32 w, i32 h) {
    out->pixels = pixels;
    out->delays_ms = 0;
    out->frame_count = 1;
    out->w = w;
    out->h = h;
}

static b32 img_dl_load_once(b32 *tried, b32 *ok, void **lib_out,
                            const char *const *names, isize nnames,
                            const DlSym *syms, isize nsyms) {
    pthread_mutex_lock(&g_img_dl_mu);
    if (!*tried) {
        *tried = 1;
        void *h = dl_open_any(names, nnames);
        if (h) {
            *lib_out = h;
            *ok = dl_load_syms(h, syms, nsyms);
        }
    }
    b32 res = *ok;
    pthread_mutex_unlock(&g_img_dl_mu);
    return res;
}

/* ---- 1a. dlopen libturbojpeg.so.0 (preferred universal C ABI across Linux distros) ---- */

enum { OS_TJPF_BGRA = 8 };

static struct {
    void *lib;
    b32   tried;
    b32   ok;
    void *(*init_decompress)(void);
    int   (*decompress_header3)(void *, const unsigned char *, unsigned long, int *, int *, int *, int *);
    int   (*decompress2)(void *, const unsigned char *, unsigned long, unsigned char *, int, int, int, int, int);
    int   (*destroy)(void *);
} g_tj;

static b32 tj_load_syms(void) {
    static const char *const kNames[] = { "libturbojpeg.so.0", "libturbojpeg.so" };
    const DlSym kSyms[] = {
        DL_REQ_ENTRY(g_tj.init_decompress,    "tjInitDecompress"),
        DL_REQ_ENTRY(g_tj.decompress_header3, "tjDecompressHeader3"),
        DL_REQ_ENTRY(g_tj.decompress2,        "tjDecompress2"),
        DL_REQ_ENTRY(g_tj.destroy,            "tjDestroy"),
    };
    return img_dl_load_once(&g_tj.tried, &g_tj.ok, &g_tj.lib,
                            kNames, countof(kNames), kSyms, countof(kSyms));
}

static b32 decode_jpeg_turbo(const u8 *data, isize len, i32 max_w, i32 max_h, OS_DecodedImage *out) {
    void *tj = g_tj.init_decompress();
    if (!tj) return 0;
    int src_w = 0, src_h = 0, subsamp = 0, colorspace = 0;
    u32 *pixels = 0;
    if (g_tj.decompress_header3(tj, data, (unsigned long)len, &src_w, &src_h, &subsamp, &colorspace) != 0) goto fail;
    if (!base_img_src_dims_valid((i32)src_w, (i32)src_h)) goto fail;
    i32 dst_w = (i32)src_w;
    i32 dst_h = (i32)src_h;
    if (max_w > 0 && max_h > 0) {
        for (i32 denom = 2; denom <= MEDIA_MAX_JPEG_DENOM; denom *= 2) {
            i32 nw = (src_w + denom - 1) / denom;
            i32 nh = (src_h + denom - 1) / denom;
            if (nw < max_w || nh < max_h) break;
            dst_w = nw;
            dst_h = nh;
        }
    }
    if (!base_img_dims_valid(dst_w, dst_h)) goto fail;

    pixels = (u32 *)os_mem_alloc((usize)dst_w * (usize)dst_h * sizeof(u32));
    if (!pixels) goto fail;
    if (g_tj.decompress2(tj, data, (unsigned long)len, (unsigned char *)pixels, dst_w, dst_w * MEDIA_RGBA_BYTES, dst_h, OS_TJPF_BGRA, 0) != 0) goto fail;

    g_tj.destroy(tj);
    img_set_single_frame(out, pixels, dst_w, dst_h);
    return 1;
fail:
    os_mem_free(pixels);
    g_tj.destroy(tj);
    return 0;
}

/* ---- 1b. Fallback dlopen libjpeg.so.8 / libjpeg.so ---- */

static struct {
    void *lib;
    b32   tried;
    b32   ok;
    struct jpeg_error_mgr *(*std_error)(struct jpeg_error_mgr *);
    void       (*create_decompress)(j_decompress_ptr, int, usize);
    void       (*destroy_decompress)(j_decompress_ptr);
    void       (*mem_src)(j_decompress_ptr, const unsigned char *, unsigned long);
    int        (*read_header)(j_decompress_ptr, boolean);
    boolean    (*start_decompress)(j_decompress_ptr);
    JDIMENSION (*read_scanlines)(j_decompress_ptr, JSAMPARRAY, JDIMENSION);
    boolean    (*finish_decompress)(j_decompress_ptr);
} g_jpeg;

static b32 jpeg_load_syms(void) {
    static const char *const kNames[] = { "libjpeg.so.8", "libjpeg.so" };
    const DlSym kSyms[] = {
        DL_REQ_ENTRY(g_jpeg.std_error,          "jpeg_std_error"),
        DL_REQ_ENTRY(g_jpeg.create_decompress,  "jpeg_CreateDecompress"),
        DL_REQ_ENTRY(g_jpeg.destroy_decompress, "jpeg_destroy_decompress"),
        DL_REQ_ENTRY(g_jpeg.mem_src,            "jpeg_mem_src"),
        DL_REQ_ENTRY(g_jpeg.read_header,        "jpeg_read_header"),
        DL_REQ_ENTRY(g_jpeg.start_decompress,   "jpeg_start_decompress"),
        DL_REQ_ENTRY(g_jpeg.read_scanlines,     "jpeg_read_scanlines"),
        DL_REQ_ENTRY(g_jpeg.finish_decompress,  "jpeg_finish_decompress"),
    };
    return img_dl_load_once(&g_jpeg.tried, &g_jpeg.ok, &g_jpeg.lib,
                            kNames, countof(kNames), kSyms, countof(kSyms));
}

typedef struct {
    struct jpeg_error_mgr pub;
    jmp_buf               jb;
} SafeJpegErr;

static void safe_jpeg_error_exit(j_common_ptr cinfo) {
    SafeJpegErr *e = (SafeJpegErr *)cinfo->err;
    longjmp(e->jb, 1);
}

static void safe_jpeg_output_msg(j_common_ptr cinfo) { (void)cinfo; }

static b32 decode_jpeg_libjpeg(const u8 *data, isize len, i32 max_w, i32 max_h, OS_DecodedImage *out) {
    if (!jpeg_load_syms()) return 0;
    struct jpeg_decompress_struct cinfo = {0};
    SafeJpegErr jerr = {0};
    cinfo.err = g_jpeg.std_error(&jerr.pub);
    jerr.pub.error_exit = safe_jpeg_error_exit;
    jerr.pub.output_message = safe_jpeg_output_msg;

    u32 *volatile pixels = 0;
    u8  *volatile rowbuf = 0;
    if (setjmp(jerr.jb)) goto fail;

    g_jpeg.create_decompress(&cinfo, JPEG_LIB_VERSION, sizeof(cinfo));
    g_jpeg.mem_src(&cinfo, data, (unsigned long)len);
    if (g_jpeg.read_header(&cinfo, TRUE) != JPEG_HEADER_OK) goto fail;
    if (!base_img_src_dims_valid((i32)cinfo.image_width, (i32)cinfo.image_height)) goto fail;

    if (max_w > 0 && max_h > 0) {
        unsigned int num = MEDIA_MAX_JPEG_DENOM;
        while (num > 1 && (cinfo.image_width * (num / 2)) / MEDIA_MAX_JPEG_DENOM >= (unsigned int)max_w &&
               (cinfo.image_height * (num / 2)) / MEDIA_MAX_JPEG_DENOM >= (unsigned int)max_h) {
            num /= 2;
        }
        cinfo.scale_num = num;
        cinfo.scale_denom = MEDIA_MAX_JPEG_DENOM;
    }
    cinfo.out_color_space = JCS_RGB;

    g_jpeg.start_decompress(&cinfo);
    i32 w = (i32)cinfo.output_width;
    i32 h = (i32)cinfo.output_height;
    if (!base_img_dims_valid(w, h)) goto fail;

    pixels = (u32 *)os_mem_alloc((usize)w * (usize)h * sizeof(u32));
    rowbuf = (u8 *)os_mem_alloc((usize)w * MEDIA_RGB_BYTES);
    if (!pixels || !rowbuf) goto fail;

    while ((i32)cinfo.output_scanline < h) {
        i32 y = (i32)cinfo.output_scanline;
        JSAMPROW rowp[1] = { rowbuf };
        g_jpeg.read_scanlines(&cinfo, rowp, 1);
        u32 *dst = pixels + (usize)y * (usize)w;
        const u8 *src = rowbuf;
        for (i32 x = 0; x < w; ++x) {
            dst[x] = MEDIA_ALPHA_OPAQUE | ((u32)src[x * MEDIA_RGB_BYTES + 0] << 16) | ((u32)src[x * MEDIA_RGB_BYTES + 1] << 8) | (u32)src[x * MEDIA_RGB_BYTES + 2];
        }
    }

    g_jpeg.finish_decompress(&cinfo);
    g_jpeg.destroy_decompress(&cinfo);
    os_mem_free(rowbuf);
    img_set_single_frame(out, pixels, w, h);
    return 1;
fail:
    os_mem_free(rowbuf);
    os_mem_free(pixels);
    g_jpeg.destroy_decompress(&cinfo);
    return 0;
}

static b32 decode_jpeg(const u8 *data, isize len, i32 max_w, i32 max_h, OS_DecodedImage *out) {
    if (len < MEDIA_JPEG_MIN_LEN) return 0;
    if (tj_load_syms()) return decode_jpeg_turbo(data, len, max_w, max_h, out);
    return decode_jpeg_libjpeg(data, len, max_w, max_h, out);
}

/* ---- 2. dlopen libpng16.so.16 ---- */

typedef struct {
    u8   *data;
    isize len;
    isize cap;
    isize max_bytes;
    b32   oom;
} PngOutBuf;

static struct {
    void *lib;
    b32   tried;
    b32   ok;
    b32   can_write;
    png_structp (*create_read_struct)(png_const_charp, png_voidp, png_error_ptr, png_error_ptr);
    png_infop   (*create_info_struct)(png_const_structrp);
    void        (*destroy_read_struct)(png_structpp, png_infopp, png_infopp);
    jmp_buf    *(*set_longjmp_fn)(png_structrp, png_longjmp_ptr, usize);
    void        (*set_read_fn)(png_structrp, png_voidp, png_rw_ptr);
    void        (*set_user_limits)(png_structrp, png_uint_32, png_uint_32);
    void        (*read_info)(png_structrp, png_inforp);
    png_uint_32 (*get_IHDR)(png_const_structrp, png_const_inforp, png_uint_32 *, png_uint_32 *, int *, int *, int *, int *, int *);
    void        (*set_palette_to_rgb)(png_structrp);
    void        (*set_expand_gray_1_2_4_to_8)(png_structrp);
    void        (*set_tRNS_to_alpha)(png_structrp);
    void        (*set_strip_16)(png_structrp);
    void        (*set_gray_to_rgb)(png_structrp);
    void        (*set_filler)(png_structrp, png_uint_32, int);
    void        (*set_bgr)(png_structrp);
    void        (*read_update_info)(png_structrp, png_inforp);
    void        (*read_image)(png_structrp, png_bytepp);
    void        (*read_end)(png_structrp, png_inforp);
    png_voidp   (*get_io_ptr)(png_const_structrp);
    void        (*error)(png_const_structrp, png_const_charp);
    png_uint_32 (*get_valid)(png_const_structrp, png_const_inforp, png_uint_32);
    png_structp (*create_write_struct)(png_const_charp, png_voidp, png_error_ptr, png_error_ptr);
    void        (*destroy_write_struct)(png_structpp, png_infopp);
    void        (*set_write_fn)(png_structrp, png_voidp, png_rw_ptr, png_flush_ptr);
    void        (*set_IHDR)(png_const_structrp, png_inforp, png_uint_32, png_uint_32, int, int, int, int, int);
    void        (*write_info)(png_structrp, png_const_inforp);
    void        (*write_image)(png_structrp, png_bytepp);
    void        (*write_end)(png_structrp, png_inforp);
} g_png;

static b32 png_load_syms(void) {
    pthread_mutex_lock(&g_img_dl_mu);
    if (!g_png.tried) {
        g_png.tried = 1;
        static const char *const kNames[] = { "libpng16.so.16", "libpng.so" };
        void *h = dl_open_any(kNames, countof(kNames));
        if (h) {
            const DlSym kReadSyms[] = {
                DL_REQ_ENTRY(g_png.create_read_struct,         "png_create_read_struct"),
                DL_REQ_ENTRY(g_png.create_info_struct,         "png_create_info_struct"),
                DL_REQ_ENTRY(g_png.destroy_read_struct,        "png_destroy_read_struct"),
                DL_REQ_ENTRY(g_png.set_longjmp_fn,             "png_set_longjmp_fn"),
                DL_REQ_ENTRY(g_png.set_read_fn,                "png_set_read_fn"),
                DL_OPT_ENTRY(g_png.set_user_limits,            "png_set_user_limits"),
                DL_REQ_ENTRY(g_png.read_info,                  "png_read_info"),
                DL_REQ_ENTRY(g_png.get_IHDR,                   "png_get_IHDR"),
                DL_REQ_ENTRY(g_png.set_palette_to_rgb,         "png_set_palette_to_rgb"),
                DL_REQ_ENTRY(g_png.set_expand_gray_1_2_4_to_8, "png_set_expand_gray_1_2_4_to_8"),
                DL_REQ_ENTRY(g_png.set_tRNS_to_alpha,          "png_set_tRNS_to_alpha"),
                DL_REQ_ENTRY(g_png.set_strip_16,               "png_set_strip_16"),
                DL_REQ_ENTRY(g_png.set_gray_to_rgb,            "png_set_gray_to_rgb"),
                DL_REQ_ENTRY(g_png.set_filler,                 "png_set_filler"),
                DL_REQ_ENTRY(g_png.set_bgr,                    "png_set_bgr"),
                DL_REQ_ENTRY(g_png.read_update_info,           "png_read_update_info"),
                DL_REQ_ENTRY(g_png.read_image,                 "png_read_image"),
                DL_REQ_ENTRY(g_png.read_end,                   "png_read_end"),
                DL_REQ_ENTRY(g_png.get_io_ptr,                 "png_get_io_ptr"),
                DL_REQ_ENTRY(g_png.error,                      "png_error"),
                DL_REQ_ENTRY(g_png.get_valid,                  "png_get_valid"),
            };
            const DlSym kWriteSyms[] = {
                DL_REQ_ENTRY(g_png.create_write_struct,  "png_create_write_struct"),
                DL_REQ_ENTRY(g_png.destroy_write_struct, "png_destroy_write_struct"),
                DL_REQ_ENTRY(g_png.set_write_fn,         "png_set_write_fn"),
                DL_REQ_ENTRY(g_png.set_IHDR,             "png_set_IHDR"),
                DL_REQ_ENTRY(g_png.write_info,           "png_write_info"),
                DL_REQ_ENTRY(g_png.write_image,          "png_write_image"),
                DL_REQ_ENTRY(g_png.write_end,            "png_write_end"),
            };
            g_png.lib = h;
            g_png.ok = dl_load_syms(h, kReadSyms, countof(kReadSyms));
            g_png.can_write = g_png.ok && dl_load_syms(h, kWriteSyms, countof(kWriteSyms));
        }
    }
    b32 ok = g_png.ok;
    pthread_mutex_unlock(&g_img_dl_mu);
    return ok;
}

typedef struct {
    const u8 *data;
    isize     len;
    isize     pos;
} PngMemReader;

static void png_mem_read_cb(png_structp png_ptr, png_bytep out, png_size_t count) {
    PngMemReader *r = (PngMemReader *)g_png.get_io_ptr(png_ptr);
    if (!r || r->pos >= r->len || count > (png_size_t)(r->len - r->pos)) {
        g_png.error(png_ptr, "EOF");
        return;
    }
    mem_copy(out, r->data + r->pos, count);
    r->pos += (isize)count;
}

static void png_silent_warn(png_structp png_ptr, png_const_charp msg) {
    (void)png_ptr;
    (void)msg;
}

static b32 decode_png(const u8 *data, isize len, OS_DecodedImage *out) {
    if (!png_load_syms() || len < MEDIA_PNG_MIN_LEN) return 0;
    png_structp png = g_png.create_read_struct(PNG_LIBPNG_VER_STRING, 0, 0, png_silent_warn);
    if (!png) return 0;
    png_infop info = g_png.create_info_struct(png);
    if (!info) {
        g_png.destroy_read_struct(&png, 0, 0);
        return 0;
    }
    u32 *volatile pixels = 0;
    png_bytep *volatile rows = 0;
    if (setjmp(*g_png.set_longjmp_fn(png, longjmp, sizeof(jmp_buf)))) goto fail;
    if (g_png.set_user_limits) g_png.set_user_limits(png, IMG_MAX_DIM, IMG_MAX_DIM);
    PngMemReader mr = { data, len, 0 };
    g_png.set_read_fn(png, &mr, png_mem_read_cb);
    g_png.read_info(png, info);
    png_uint_32 w = 0, h = 0;
    int bit_depth = 0, color_type = 0;
    g_png.get_IHDR(png, info, &w, &h, &bit_depth, &color_type, 0, 0, 0);
    if (!base_img_dims_valid((i32)w, (i32)h)) goto fail;
    if (bit_depth == MEDIA_PNG_BIT_DEPTH_16) g_png.set_strip_16(png);
    if (color_type == PNG_COLOR_TYPE_PALETTE) g_png.set_palette_to_rgb(png);
    if (color_type == PNG_COLOR_TYPE_GRAY && bit_depth < MEDIA_PNG_BIT_DEPTH_8) g_png.set_expand_gray_1_2_4_to_8(png);
    if (g_png.get_valid(png, info, PNG_INFO_tRNS)) g_png.set_tRNS_to_alpha(png);
    if (color_type == PNG_COLOR_TYPE_GRAY || color_type == PNG_COLOR_TYPE_GRAY_ALPHA) g_png.set_gray_to_rgb(png);
    if (!(color_type & PNG_COLOR_MASK_ALPHA) && !g_png.get_valid(png, info, PNG_INFO_tRNS)) g_png.set_filler(png, RGBA_MAX, PNG_FILLER_AFTER);
    g_png.set_bgr(png);
    g_png.read_update_info(png, info);
    pixels = (u32 *)os_mem_alloc((usize)w * (usize)h * sizeof(u32));
    rows = (png_bytep *)os_mem_alloc((usize)h * sizeof(png_bytep));
    if (!pixels || !rows) goto fail;
    for (png_uint_32 y = 0; y < h; ++y) rows[y] = (png_bytep)(pixels + (usize)y * (usize)w);
    g_png.read_image(png, rows);
    g_png.read_end(png, 0);
    os_mem_free(rows);
    g_png.destroy_read_struct(&png, &info, 0);
    img_set_single_frame(out, pixels, (i32)w, (i32)h);
    return 1;
fail:
    os_mem_free(rows);
    os_mem_free(pixels);
    g_png.destroy_read_struct(&png, &info, 0);
    return 0;
}

static void png_mem_write_cb(png_structp png_ptr, png_bytep data, png_size_t length) {
    PngOutBuf *b = (PngOutBuf *)g_png.get_io_ptr(png_ptr);
    if (!b || length == 0) return;
    if (b->len >= b->max_bytes || length > (png_size_t)(b->max_bytes - b->len)) {
        b->oom = 1;
        g_png.error(png_ptr, "OOM");
        return;
    }
    isize need = b->len + (isize)length;
    if (need > b->cap) {
        isize ncap = b->cap > 0 ? b->cap * 2 : MEDIA_PNG_INIT_CAP;
        while (ncap < need && ncap < b->max_bytes) ncap = (ncap > b->max_bytes / 2) ? b->max_bytes : ncap * 2;
        if (ncap > b->max_bytes) ncap = b->max_bytes;
        u8 *nd = (u8 *)os_mem_realloc(b->data, (usize)ncap);
        if (!nd) {
            b->oom = 1;
            g_png.error(png_ptr, "OOM");
            return;
        }
        b->data = nd;
        b->cap = ncap;
    }
    mem_copy(b->data + b->len, data, length);
    b->len += (isize)length;
}

static void png_mem_flush_cb(png_structp png_ptr) { (void)png_ptr; }

b32 os_encode_png(const u32 *pixels, i32 w, i32 h, u8 **out_data, isize *out_len) {
    if (out_data) *out_data = 0;
    if (out_len) *out_len = 0;
    if (!pixels || w <= 0 || h <= 0 || !out_data || !out_len) return 0;
    if (!png_load_syms() || !g_png.can_write) return 0;

    png_structp png = g_png.create_write_struct(PNG_LIBPNG_VER_STRING, 0, 0, png_silent_warn);
    if (!png) return 0;
    png_infop info = g_png.create_info_struct(png);
    if (!info) {
        g_png.destroy_write_struct(&png, 0);
        return 0;
    }

    PngOutBuf buf = { 0, 0, 0, MB(MEDIA_PNG_MAX_MB), 0 };
    u8 *volatile rgba_buf = 0;
    png_bytep *volatile rows = 0;
    if (setjmp(*g_png.set_longjmp_fn(png, longjmp, sizeof(jmp_buf)))) goto fail;
    b32 has_alpha = 0;
    usize npx = (usize)w * (usize)h;
    for (usize i = 0; i < npx; ++i) {
        if ((pixels[i] >> 24) != RGBA_MAX) {
            has_alpha = 1;
            break;
        }
    }
    i32 ch = has_alpha ? MEDIA_RGBA_BYTES : MEDIA_RGB_BYTES;
    g_png.set_write_fn(png, &buf, png_mem_write_cb, png_mem_flush_cb);
    g_png.set_IHDR(png, info, (png_uint_32)w, (png_uint_32)h, MEDIA_PNG_BIT_DEPTH_8, has_alpha ? PNG_COLOR_TYPE_RGBA : PNG_COLOR_TYPE_RGB,
                   PNG_INTERLACE_NONE, PNG_COMPRESSION_TYPE_DEFAULT, PNG_FILTER_TYPE_DEFAULT);
    g_png.write_info(png, info);
    rgba_buf = (u8 *)os_mem_alloc(npx * (usize)ch);
    rows = (png_bytep *)os_mem_alloc((usize)h * sizeof(png_bytep));
    if (!rgba_buf || !rows) goto fail;
    for (i32 y = 0; y < h; ++y) {
        const u32 *src = pixels + (usize)y * (usize)w;
        u8 *dst = rgba_buf + (usize)y * (usize)w * (usize)ch;
        for (i32 x = 0; x < w; ++x) {
            u32 p = src[x];
            dst[x * ch + 0] = (u8)((p >> 16) & BYTE_MASK);
            dst[x * ch + 1] = (u8)((p >> 8)  & BYTE_MASK);
            dst[x * ch + 2] = (u8)(p         & BYTE_MASK);
            if (has_alpha) dst[x * MEDIA_RGBA_BYTES + MEDIA_RGB_BYTES] = (u8)((p >> 24) & BYTE_MASK);
        }
        rows[y] = dst;
    }
    g_png.write_image(png, rows);
    g_png.write_end(png, 0);
    os_mem_free(rows);
    os_mem_free(rgba_buf);
    g_png.destroy_write_struct(&png, &info);
    if (!buf.data || buf.len <= 0) {
        os_mem_free(buf.data);
        return 0;
    }
    *out_data = buf.data;
    *out_len = buf.len;
    return 1;
fail:
    os_mem_free(rows);
    os_mem_free(rgba_buf);
    os_mem_free(buf.data);
    g_png.destroy_write_struct(&png, &info);
    return 0;
}

/* ---- 3. dlopen libwebp.so.7 / libwebp.so.6 / libwebp.so ---- */

static struct {
    void *lib;
    b32   tried;
    b32   ok;
    int   (*get_info)(const u8 *, usize, int *, int *);
    u8   *(*decode_bgra)(const u8 *, usize, int *, int *);
    void  (*webp_free)(void *);
} g_webp;

static b32 webp_load_syms(void) {
    static const char *const kNames[] = { "libwebp.so.7", "libwebp.so.6", "libwebp.so" };
    const DlSym kSyms[] = {
        DL_REQ_ENTRY(g_webp.get_info,    "WebPGetInfo"),
        DL_REQ_ENTRY(g_webp.decode_bgra, "WebPDecodeBGRA"),
        DL_OPT_ENTRY(g_webp.webp_free,   "WebPFree"),
    };
    return img_dl_load_once(&g_webp.tried, &g_webp.ok, &g_webp.lib,
                            kNames, countof(kNames), kSyms, countof(kSyms));
}

static b32 decode_webp(const u8 *data, isize len, OS_DecodedImage *out) {
    if (!webp_load_syms() || len < MEDIA_WEBP_MIN_LEN) return 0;
    int w = 0, h = 0;
    if (!g_webp.get_info(data, (usize)len, &w, &h) || !base_img_dims_valid((i32)w, (i32)h)) return 0;
    u8 *bgra = g_webp.decode_bgra(data, (usize)len, &w, &h);
    if (!bgra) return 0;
    u32 *pixels = (u32 *)os_mem_alloc((usize)w * (usize)h * sizeof(u32));
    if (pixels) mem_copy(pixels, bgra, (usize)w * (usize)h * sizeof(u32));
    if (g_webp.webp_free) g_webp.webp_free(bgra);
    else os_mem_free(bgra);
    if (!pixels) return 0;
    img_set_single_frame(out, pixels, (i32)w, (i32)h);
    return 1;
}

b32 os_decode_image(const u8 *data, isize len, i32 max_w, i32 max_h, OS_DecodedImage *out) {
    if (!out) return 0;
    OS_DecodedImage z = {0};
    *out = z;
    if (!data || len < MEDIA_IMG_SNIFF_MIN) return 0;

    b32 ok = 0;
    if (data[0] == MEDIA_JPEG_MAGIC_0 && data[1] == MEDIA_JPEG_MAGIC_1) ok = decode_jpeg(data, len, max_w, max_h, out);
    else if (data[0] == MEDIA_PNG_MAGIC_0 && data[1] == 'P' && data[2] == 'N' && data[MEDIA_RGB_BYTES] == 'G') ok = decode_png(data, len, out);
    else if (mem_eq(data, "GIF8", MEDIA_RGBA_BYTES)) ok = base_decode_gif(data, len, max_w, max_h, out);
    else if (len >= MEDIA_WEBP_MIN_LEN && mem_eq(data, "RIFF", MEDIA_RGBA_BYTES) && mem_eq(data + MEDIA_WEBP_FOURCC_OFF, "WEBP", MEDIA_RGBA_BYTES)) ok = decode_webp(data, len, out);

    if (ok) base_downscale_image_if_needed(out, max_w, max_h);
    return ok;
}

void os_decoded_image_free(OS_DecodedImage *img) {
    if (!img) return;
    os_mem_free(img->pixels);
    os_mem_free(img->delays_ms);
    OS_DecodedImage z = {0};
    *img = z;
}

