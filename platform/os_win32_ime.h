#pragma once

/*
 * platform/os_win32_ime.h — Native Win32 IMM32 Inline IME & TSF Cursor Anchoring.
 * Included by platform/os_win32_window.c so each file stays cleanly under 1,000 LOC.
 * Dynamically loads imm32.dll (zero -limm32 link dependency) and uses scratch arenas
 * for UTF-16/attribute buffers to stay well within Win64 -Wstack-usage=4096.
 */

#include <imm.h>

enum {
    WIN32_IME_CAND_COUNT  = 4,
    WIN32_IME_MAX_BYTES   = 4096,
    WIN32_IME_CURSOR_MASK = 0xFFFF,
};

typedef struct {
    HMODULE dll;
    b32     tried;
    HIMC (WINAPI *get_context)(HWND);
    BOOL (WINAPI *release_context)(HWND, HIMC);
    BOOL (WINAPI *set_comp_window)(HIMC, LPCOMPOSITIONFORM);
    BOOL (WINAPI *set_cand_window)(HIMC, LPCANDIDATEFORM);
    BOOL (WINAPI *set_comp_font_w)(HIMC, LPLOGFONTW);
    LONG (WINAPI *get_comp_str_w)(HIMC, DWORD, LPVOID, DWORD);
    BOOL (WINAPI *notify_ime)(HIMC, DWORD, DWORD, DWORD);

    u8    preedit[OS_IME_TEXT_CAP];
    isize len;
    isize cursor;
    isize target_start;
    isize target_end;
    b32   active;
    b32   changed;
    u8    pending_result[OS_IME_TEXT_CAP];
    isize pending_result_len;
    i32   spot_x;
    i32   spot_y;
    i32   spot_w;
    i32   spot_h;
    b32   has_spot;
} Win32ImeState;

static Win32ImeState g_win_ime = {0};

static void win32_push_utf8_cp(OS_Input *inp, u32 cp);

static void win32_ime_ensure_loaded(void) {
    if (g_win_ime.tried) return;
    g_win_ime.tried = 1;
    g_win_ime.dll = LoadLibraryA("imm32.dll");
    if (!g_win_ime.dll) return;
    g_win_ime.get_context     = (HIMC (WINAPI *)(HWND))(void *)GetProcAddress(g_win_ime.dll, "ImmGetContext");
    g_win_ime.release_context = (BOOL (WINAPI *)(HWND, HIMC))(void *)GetProcAddress(g_win_ime.dll, "ImmReleaseContext");
    g_win_ime.set_comp_window = (BOOL (WINAPI *)(HIMC, LPCOMPOSITIONFORM))(void *)GetProcAddress(g_win_ime.dll, "ImmSetCompositionWindow");
    g_win_ime.set_cand_window = (BOOL (WINAPI *)(HIMC, LPCANDIDATEFORM))(void *)GetProcAddress(g_win_ime.dll, "ImmSetCandidateWindow");
    g_win_ime.set_comp_font_w = (BOOL (WINAPI *)(HIMC, LPLOGFONTW))(void *)GetProcAddress(g_win_ime.dll, "ImmSetCompositionFontW");
    g_win_ime.get_comp_str_w  = (LONG (WINAPI *)(HIMC, DWORD, LPVOID, DWORD))(void *)GetProcAddress(g_win_ime.dll, "ImmGetCompositionStringW");
    g_win_ime.notify_ime      = (BOOL (WINAPI *)(HIMC, DWORD, DWORD, DWORD))(void *)GetProcAddress(g_win_ime.dll, "ImmNotifyIME");
}

static void win32_ime_clear_preedit(void) {
    g_win_ime.len = 0;
    g_win_ime.cursor = 0;
    g_win_ime.target_start = 0;
    g_win_ime.target_end = 0;
    g_win_ime.active = 0;
}

static void win32_ime_shutdown(void) {
    if (g_win_ime.dll) {
        FreeLibrary(g_win_ime.dll);
    }
    mem_zero(&g_win_ime, sizeof(g_win_ime));
}

static void win32_ime_apply_spot(HWND hwnd) {
    if (!hwnd || !g_win_ime.has_spot || g_win_ime.spot_h <= 0) return;
    win32_ime_ensure_loaded();
    if (!g_win_ime.get_context || !g_win_ime.release_context) return;
    HIMC himc = g_win_ime.get_context(hwnd);
    if (!himc) return;

    i32 sx = g_win_ime.spot_x;
    i32 sy = g_win_ime.spot_y;
    i32 sw = i32_max(1, g_win_ime.spot_w);
    i32 sh = i32_max(1, g_win_ime.spot_h);

    if (g_win_ime.set_comp_window) {
        COMPOSITIONFORM cf = {0};
        cf.dwStyle = CFS_POINT;
        cf.ptCurrentPos.x = (LONG)sx;
        cf.ptCurrentPos.y = (LONG)sy;
        g_win_ime.set_comp_window(himc, &cf);
    }
    if (g_win_ime.set_cand_window) {
        for (DWORD i = 0; i < (DWORD)WIN32_IME_CAND_COUNT; ++i) {
            CANDIDATEFORM cand = {0};
            cand.dwIndex = i;
            cand.dwStyle = CFS_EXCLUDE;
            cand.ptCurrentPos.x = (LONG)sx;
            cand.ptCurrentPos.y = (LONG)(sy + sh);
            cand.rcArea.left   = (LONG)sx;
            cand.rcArea.top    = (LONG)sy;
            cand.rcArea.right  = (LONG)(sx + sw);
            cand.rcArea.bottom = (LONG)(sy + sh);
            g_win_ime.set_cand_window(himc, &cand);
        }
    }
    if (g_win_ime.set_comp_font_w) {
        LOGFONTW lf = {0};
        lf.lfHeight = -(LONG)sh;
        lf.lfCharSet = DEFAULT_CHARSET;
        g_win_ime.set_comp_font_w(himc, &lf);
    }
    g_win_ime.release_context(hwnd, himc);
}

static void win32_ime_push_pending_cp(u32 cp) {
    if (cp < ASCII_SPACE || cp == ASCII_DEL) return;
    u8 enc[WIN32_UTF8_CP_MAX];
    isize n = utf8_encode(cp, enc);
    if (n > 0 && g_win_ime.pending_result_len + n <= (isize)sizeof(g_win_ime.pending_result)) {
        mem_copy(g_win_ime.pending_result + g_win_ime.pending_result_len, enc, (usize)n);
        g_win_ime.pending_result_len += n;
    }
}

static void win32_ime_read_result(HIMC himc, OS_Input *inp) {
    if (!himc || !g_win_ime.get_comp_str_w) return;
    LONG bytes = g_win_ime.get_comp_str_w(himc, GCS_RESULTSTR, 0, 0);
    if (bytes <= 0) return;
    if (bytes > (LONG)WIN32_IME_MAX_BYTES) bytes = (LONG)WIN32_IME_MAX_BYTES;

    ArenaTemp scratch = scratch_begin(0, 0);
    isize wcap = (isize)((usize)bytes / sizeof(WCHAR));
    WCHAR *wbuf = arena_push(scratch.arena, WCHAR, wcap + 1);
    LONG got = g_win_ime.get_comp_str_w(himc, GCS_RESULTSTR, wbuf, (DWORD)bytes);
    if (got > 0) {
        isize wn = (isize)((usize)got / sizeof(WCHAR));
        for (isize i = 0; i < wn; ++i) {
            u32 cp = (u32)wbuf[i];
            if (cp >= WIN32_SURR_HI_MIN && cp <= WIN32_SURR_HI_MAX && i + 1 < wn) {
                u32 lo = (u32)wbuf[i + 1];
                if (lo >= WIN32_SURR_LO_MIN && lo <= WIN32_SURR_LO_MAX) {
                    cp = WIN32_SURR_BASE +
                         (((cp - WIN32_SURR_HI_MIN) << WIN32_SURR_SHIFT) | (lo - WIN32_SURR_LO_MIN));
                    i++;
                }
            }
            if (inp) {
                win32_push_utf8_cp(inp, cp);
            } else {
                win32_ime_push_pending_cp(cp);
            }
        }
    }
    scratch_end(scratch);
}

static void win32_ime_read_comp(HIMC himc) {
    if (!himc || !g_win_ime.get_comp_str_w) {
        win32_ime_clear_preedit();
        return;
    }
    LONG bytes = g_win_ime.get_comp_str_w(himc, GCS_COMPSTR, 0, 0);
    if (bytes <= 0) {
        win32_ime_clear_preedit();
        return;
    }
    if (bytes > (LONG)WIN32_IME_MAX_BYTES) bytes = (LONG)WIN32_IME_MAX_BYTES;

    ArenaTemp scratch = scratch_begin(0, 0);
    isize wcap = (isize)((usize)bytes / sizeof(WCHAR));
    WCHAR *wbuf = arena_push(scratch.arena, WCHAR, wcap + 1);
    isize *u16_to_u8 = arena_push(scratch.arena, isize, wcap + 1);
    LONG got = g_win_ime.get_comp_str_w(himc, GCS_COMPSTR, wbuf, (DWORD)bytes);
    isize wn = (got > 0) ? (isize)((usize)got / sizeof(WCHAR)) : 0;
    if (wn > wcap) wn = wcap;

    isize out_n = 0;
    for (isize i = 0; i < wn; ++i) {
        u16_to_u8[i] = out_n;
        u32 cp = (u32)wbuf[i];
        b32 paired = 0;
        if (cp >= WIN32_SURR_HI_MIN && cp <= WIN32_SURR_HI_MAX && i + 1 < wn) {
            u32 lo = (u32)wbuf[i + 1];
            if (lo >= WIN32_SURR_LO_MIN && lo <= WIN32_SURR_LO_MAX) {
                cp = WIN32_SURR_BASE +
                     (((cp - WIN32_SURR_HI_MIN) << WIN32_SURR_SHIFT) | (lo - WIN32_SURR_LO_MIN));
                paired = 1;
            }
        }
        u8 enc[WIN32_UTF8_CP_MAX];
        isize en = utf8_encode(cp, enc);
        if (en > 0 && out_n + en <= (isize)OS_IME_TEXT_CAP) {
            mem_copy(g_win_ime.preedit + out_n, enc, (usize)en);
            out_n += en;
        }
        if (paired) {
            i++;
            u16_to_u8[i] = out_n;
        }
    }
    u16_to_u8[wn] = out_n;
    g_win_ime.len = out_n;

    LONG cpos = g_win_ime.get_comp_str_w(himc, GCS_CURSORPOS, 0, 0);
    if (cpos >= 0) {
        isize ci = (isize)(cpos & WIN32_IME_CURSOR_MASK);
        if (ci > wn) ci = wn;
        g_win_ime.cursor = u16_to_u8[ci];
    } else {
        g_win_ime.cursor = out_n;
    }

    g_win_ime.target_start = 0;
    g_win_ime.target_end = 0;
    LONG abytes = g_win_ime.get_comp_str_w(himc, GCS_COMPATTR, 0, 0);
    if (abytes > 0) {
        if (abytes > (LONG)WIN32_IME_MAX_BYTES) abytes = (LONG)WIN32_IME_MAX_BYTES;
        u8 *abuf = arena_push(scratch.arena, u8, (isize)abytes);
        LONG agot = g_win_ime.get_comp_str_w(himc, GCS_COMPATTR, abuf, (DWORD)abytes);
        isize lim = (agot > 0) ? (isize)i64_min((i64)agot, (i64)wn) : 0;
        isize ts = IDX_NONE;
        isize te = 0;
        for (isize i = 0; i < lim; ++i) {
            b32 is_tgt = (abuf[i] == ATTR_TARGET_CONVERTED || abuf[i] == ATTR_TARGET_NOTCONVERTED);
            if (is_tgt) {
                if (ts < 0) ts = i;
                te = i + 1;
            } else if (ts >= 0) {
                break;
            }
        }
        if (ts >= 0 && te > ts) {
            g_win_ime.target_start = u16_to_u8[ts];
            g_win_ime.target_end = u16_to_u8[te];
        }
    }

    g_win_ime.active = (g_win_ime.len > 0) ? 1 : 0;
    scratch_end(scratch);
}

static b32 win32_ime_handle_msg(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp,
                                OS_Input *inp, LRESULT *out_res) {
    switch (msg) {
        case WM_IME_SETCONTEXT:
            lp &= ~(LPARAM)ISC_SHOWUICOMPOSITIONWINDOW;
            *out_res = DefWindowProcW(hwnd, msg, wp, lp);
            return 1;
        case WM_IME_STARTCOMPOSITION:
            win32_ime_clear_preedit();
            g_win_ime.active = 1;
            g_win_ime.changed = 1;
            g_win.exposed = 1;
            win32_ime_apply_spot(hwnd);
            *out_res = 0;
            return 1;
        case WM_IME_COMPOSITION:
            if (lp == 0) {
                win32_ime_clear_preedit();
                g_win_ime.changed = 1;
                g_win.exposed = 1;
                *out_res = 0;
                return 1;
            }
            win32_ime_ensure_loaded();
            if (g_win_ime.get_context && g_win_ime.release_context) {
                HIMC himc = g_win_ime.get_context(hwnd);
                if (himc) {
                    if (lp & GCS_RESULTSTR) {
                        win32_ime_read_result(himc, inp);
                        if (!(lp & GCS_COMPSTR)) {
                            win32_ime_clear_preedit();
                        }
                        g_win_ime.changed = 1;
                        g_win.exposed = 1;
                    }
                    if (lp & GCS_COMPSTR) {
                        win32_ime_read_comp(himc);
                        g_win_ime.changed = 1;
                        g_win.exposed = 1;
                    }
                    g_win_ime.release_context(hwnd, himc);
                }
            }
            win32_ime_apply_spot(hwnd);
            *out_res = 0;
            return 1;
        case WM_IME_ENDCOMPOSITION:
            win32_ime_clear_preedit();
            g_win_ime.changed = 1;
            g_win.exposed = 1;
            *out_res = 0;
            return 1;
        case WM_IME_NOTIFY:
            if (wp == IMN_OPENCANDIDATE || wp == IMN_CHANGECANDIDATE) {
                win32_ime_apply_spot(hwnd);
            }
            return 0;
        case WM_IME_REQUEST:
            if (wp == IMR_QUERYCHARPOSITION && lp) {
                IMECHARPOSITION *cp = (IMECHARPOSITION *)lp;
                POINT pt = { (LONG)g_win_ime.spot_x, (LONG)g_win_ime.spot_y };
                ClientToScreen(hwnd, &pt);
                cp->pt = pt;
                cp->cLineHeight = (UINT)i32_max(1, g_win_ime.spot_h);
                RECT cr = {0};
                GetClientRect(hwnd, &cr);
                POINT tl = { cr.left, cr.top };
                POINT br = { cr.right, cr.bottom };
                ClientToScreen(hwnd, &tl);
                ClientToScreen(hwnd, &br);
                cp->rcDocument.left   = tl.x;
                cp->rcDocument.top    = tl.y;
                cp->rcDocument.right  = br.x;
                cp->rcDocument.bottom = br.y;
                *out_res = TRUE;
                return 1;
            }
            return 0;
        default:
            return 0;
    }
}

static void win32_ime_fill_input(OS_Input *inp) {
    if (!inp) return;
    if (g_win_ime.pending_result_len > 0) {
        isize avail = (isize)sizeof(inp->text_utf8) - inp->text_len;
        isize take = isize_min(avail, g_win_ime.pending_result_len);
        if (take > 0) {
            mem_copy(inp->text_utf8 + inp->text_len, g_win_ime.pending_result, (usize)take);
            inp->text_len += take;
        }
        g_win_ime.pending_result_len = 0;
    }
    inp->ime_len = g_win_ime.len;
    if (g_win_ime.len > 0) {
        mem_copy(inp->ime_preedit, g_win_ime.preedit, (usize)g_win_ime.len);
    }
    inp->ime_cursor = g_win_ime.cursor;
    inp->ime_target_start = g_win_ime.target_start;
    inp->ime_target_end = g_win_ime.target_end;
    inp->ime_active = g_win_ime.active;
    inp->ime_changed = g_win_ime.changed;
    g_win_ime.changed = 0;
}

void os_window_set_ime_spot(i32 x, i32 y, i32 w, i32 h) {
    if (g_win_ime.has_spot &&
        g_win_ime.spot_x == x && g_win_ime.spot_y == y &&
        g_win_ime.spot_w == w && g_win_ime.spot_h == h) {
        return;
    }
    g_win_ime.spot_x = x;
    g_win_ime.spot_y = y;
    g_win_ime.spot_w = w;
    g_win_ime.spot_h = h;
    g_win_ime.has_spot = 1;
    if (g_win.hwnd && h > 0) {
        win32_ime_apply_spot(g_win.hwnd);
    }
}

void os_window_ime_commit(void) {
    if (!g_win.hwnd || !g_win_ime.active) return;
    win32_ime_ensure_loaded();
    if (!g_win_ime.get_context || !g_win_ime.release_context || !g_win_ime.notify_ime) return;
    HIMC himc = g_win_ime.get_context(g_win.hwnd);
    if (himc) {
        g_win_ime.notify_ime(himc, NI_COMPOSITIONSTR, CPS_COMPLETE, 0);
        g_win_ime.release_context(g_win.hwnd, himc);
    }
}
