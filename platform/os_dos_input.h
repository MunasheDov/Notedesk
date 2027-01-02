#pragma once

/*
 * 32-bit Protected-Mode DOS (DJGPP / DPMI) Input Layer:
 *   - BIOS INT 16h (11h/10h/12h) extended keyboard polling & AT scancode/modifier mapping
 *   - INT 33h DOS mouse driver (0000h/0003h/0007h/0008h/0011h CuteMouse wheel extension)
 *
 * Pure freestanding C11, zero app-domain types, zero libc headers.
 * The pure mapping functions os_dos_map_bios_key() and os_dos_mouse_update() compile
 * cleanly on both DJGPP and Linux host builds (for unit testing).
 */

#include "platform/os_dos_internal.h"

#ifdef __DJGPP__
#include <dpmi.h>
#endif

enum {
    /* BIOS INT 16h shift status flags (AH=12h / BDA 0040:0017) */
    DOS_BIOS_FLAG_RSHIFT    = 0x01u,
    DOS_BIOS_FLAG_LSHIFT    = 0x02u,
    DOS_BIOS_FLAG_CTRL      = 0x04u,
    DOS_BIOS_FLAG_ALT       = 0x08u,
    DOS_BIOS_SHIFT_MASK     = DOS_BIOS_FLAG_RSHIFT | DOS_BIOS_FLAG_LSHIFT,

    /* BIOS INT 16h function codes */
    DOS_KBD_FN_READ_EXT     = 0x1000u,
    DOS_KBD_FN_PEEK_EXT     = 0x1100u,
    DOS_KBD_FN_FLAGS_EXT    = 0x1200u,
    DOS_KBD_ZF_MASK         = 0x0040u,
    DOS_KBD_POLL_MAX        = 16,

    /* Special ASCII values from BIOS INT 16h */
    DOS_ASCII_EXT_00        = 0x00u,
    DOS_ASCII_EXT_E0        = 0xE0u,
    DOS_ASCII_CTRL_A        = 0x01u,
    DOS_ASCII_CTRL_Z        = 0x1Au,
    DOS_ASCII_BS            = 0x08u,
    DOS_ASCII_TAB           = 0x09u,
    DOS_ASCII_LF            = 0x0Au,
    DOS_ASCII_CR            = 0x0Du,
    DOS_ASCII_ESC           = 0x1Bu,
    DOS_ASCII_PRINT_MIN     = 0x20u,
    DOS_ASCII_PRINT_MAX     = 0x7Eu,
    DOS_ASCII_CTRL_BS       = 0x7Fu,

    /* Standard AT Set-1 scancodes returned in AH by INT 16h */
    DOS_SC_ESC              = 0x01u,
    DOS_SC_1                = 0x02u,
    DOS_SC_9                = 0x0Au,
    DOS_SC_0                = 0x0Bu,
    DOS_SC_MINUS            = 0x0Cu,
    DOS_SC_EQUAL            = 0x0Du,
    DOS_SC_BS               = 0x0Eu,
    DOS_SC_TAB              = 0x0Fu,
    DOS_SC_Q                = 0x10u,
    DOS_SC_W                = 0x11u,
    DOS_SC_E                = 0x12u,
    DOS_SC_R                = 0x13u,
    DOS_SC_T                = 0x14u,
    DOS_SC_Y                = 0x15u,
    DOS_SC_U                = 0x16u,
    DOS_SC_I                = 0x17u,
    DOS_SC_O                = 0x18u,
    DOS_SC_P                = 0x19u,
    DOS_SC_LBRACKET         = 0x1Au,
    DOS_SC_RBRACKET         = 0x1Bu,
    DOS_SC_ENTER            = 0x1Cu,
    DOS_SC_A                = 0x1Eu,
    DOS_SC_S                = 0x1Fu,
    DOS_SC_D                = 0x20u,
    DOS_SC_F                = 0x21u,
    DOS_SC_G                = 0x22u,
    DOS_SC_H                = 0x23u,
    DOS_SC_J                = 0x24u,
    DOS_SC_K                = 0x25u,
    DOS_SC_L                = 0x26u,
    DOS_SC_BACKSLASH        = 0x2Bu,
    DOS_SC_Z                = 0x2Cu,
    DOS_SC_X                = 0x2Du,
    DOS_SC_C                = 0x2Eu,
    DOS_SC_V                = 0x2Fu,
    DOS_SC_B                = 0x30u,
    DOS_SC_N                = 0x31u,
    DOS_SC_M                = 0x32u,
    DOS_SC_COMMA            = 0x33u,
    DOS_SC_PERIOD           = 0x34u,
    DOS_SC_SLASH            = 0x35u,
    DOS_SC_F1               = 0x3Bu,
    DOS_SC_F2               = 0x3Cu,
    DOS_SC_F3               = 0x3Du,
    DOS_SC_F5               = 0x3Fu,
    DOS_SC_F7               = 0x41u,
    DOS_SC_F10              = 0x44u,
    DOS_SC_HOME             = 0x47u,
    DOS_SC_UP               = 0x48u,
    DOS_SC_PGUP             = 0x49u,
    DOS_SC_LEFT             = 0x4Bu,
    DOS_SC_RIGHT            = 0x4Du,
    DOS_SC_END              = 0x4Fu,
    DOS_SC_DOWN             = 0x50u,
    DOS_SC_PGDN             = 0x51u,
    DOS_SC_DEL              = 0x53u,

    /* BIOS extended Shift/Ctrl/Alt function & navigation scancodes */
    DOS_SC_SF1              = 0x54u,
    DOS_SC_SF2              = 0x55u,
    DOS_SC_SF3              = 0x56u,
    DOS_SC_SF5              = 0x58u,
    DOS_SC_SF7              = 0x5Au,
    DOS_SC_SF10             = 0x5Du,
    DOS_SC_CF1              = 0x5Eu,
    DOS_SC_CF2              = 0x5Fu,
    DOS_SC_CF3              = 0x60u,
    DOS_SC_CF5              = 0x62u,
    DOS_SC_CF7              = 0x64u,
    DOS_SC_CF10             = 0x67u,
    DOS_SC_AF1              = 0x68u,
    DOS_SC_AF2              = 0x69u,
    DOS_SC_AF3              = 0x6Au,
    DOS_SC_AF5              = 0x6Cu,
    DOS_SC_AF7              = 0x6Eu,
    DOS_SC_AF10             = 0x71u,
    DOS_SC_CLEFT            = 0x73u,
    DOS_SC_CRIGHT           = 0x74u,
    DOS_SC_CEND             = 0x75u,
    DOS_SC_CPGDN            = 0x76u,
    DOS_SC_CHOME            = 0x77u,
    DOS_SC_ALT_1            = 0x78u,
    DOS_SC_ALT_9            = 0x80u,
    DOS_SC_ALT_0            = 0x81u,
    DOS_SC_ALT_MINUS        = 0x82u,
    DOS_SC_ALT_EQUAL        = 0x83u,
    DOS_SC_CPGUP            = 0x84u,
    DOS_SC_F11              = 0x85u,
    DOS_SC_F12              = 0x86u,
    DOS_SC_SF11             = 0x87u,
    DOS_SC_SF12             = 0x88u,
    DOS_SC_CF11             = 0x89u,
    DOS_SC_CF12             = 0x8Au,
    DOS_SC_AF11             = 0x8Bu,
    DOS_SC_AF12             = 0x8Cu,
    DOS_SC_CUP              = 0x8Du,
    DOS_SC_CDOWN            = 0x91u,
    DOS_SC_CDEL             = 0x93u,
    DOS_SC_ALEFT            = 0x9Bu,
    DOS_SC_ARIGHT           = 0x9Du,

    /* INT 33h Mouse function codes & button masks */
    DOS_MOUSE_FN_RESET      = 0x0000u,
    DOS_MOUSE_FN_STATE      = 0x0003u,
    DOS_MOUSE_FN_X_BOUNDS   = 0x0007u,
    DOS_MOUSE_FN_Y_BOUNDS   = 0x0008u,
    DOS_MOUSE_FN_WHEEL_CAPS = 0x0011u,
    DOS_MOUSE_WHEEL_SIG     = 0x574Du,
    DOS_MOUSE_BTN_LEFT      = 0x0001u,
    DOS_MOUSE_BTN_RIGHT     = 0x0002u,
    DOS_MOUSE_BTN_MIDDLE    = 0x0004u,
    DOS_MOUSE_BTN_COUNT     = 3,
    DOS_FKEY_BANK_LEN       = 10,
    DOS_FKEY_MOD_COUNT      = 4,
};

typedef struct {
    u8  scan;
    u16 key;
    u8  mod;
} DosExtKeyMap;

static inline u32 os_dos_bios_mods(u8 bios_flags) {
    u32 mods = 0u;
    if ((bios_flags & DOS_BIOS_SHIFT_MASK) != 0u) mods |= OS_MOD_SHIFT;
    if ((bios_flags & DOS_BIOS_FLAG_CTRL) != 0u)  mods |= OS_MOD_CTRL;
    if ((bios_flags & DOS_BIOS_FLAG_ALT) != 0u)   mods |= OS_MOD_ALT;
    return mods;
}

typedef struct {
    i32 x;
    i32 y;
    i32 max_w;
    i32 max_h;
    u16 prev_buttons;
    b32 has_mouse;
    b32 has_wheel;
} DosMouseState;

static inline void os_dos_push_key(OS_Input *inp, OS_Key key, u32 mods) {
    if (!inp || key == OS_KEY_NONE) return;
    if (inp->key_count < OS_INPUT_KEY_CAP) {
        OS_KeyEvent ev = { key, mods, 0 };
        inp->keys[inp->key_count++] = ev;
    }
}

static inline void os_dos_push_text_byte(OS_Input *inp, u8 ch) {
    if (!inp || inp->text_len >= OS_INPUT_TEXT_CAP) return;
    inp->text_utf8[inp->text_len++] = ch;
}

static inline OS_Key os_dos_ascii_to_key(u8 ch) {
    if (ch >= 'a' && ch <= 'z') return (OS_Key)(OS_KEY_A + (u32)(ch - 'a'));
    if (ch >= 'A' && ch <= 'Z') return (OS_Key)(OS_KEY_A + (u32)(ch - 'A'));
    if (ch == '0') return OS_KEY_ZERO;
    if (ch >= '1' && ch <= '9') return (OS_Key)(OS_KEY_1 + (u32)(ch - '1'));
    switch (ch) {
        case ' ':  return OS_KEY_SPACE;
        case '+':
        case '=':  return OS_KEY_PLUS;
        case '-':
        case '_':  return OS_KEY_MINUS;
        case '/':
        case '?':  return OS_KEY_SLASH;
        case '\\':
        case '|':  return OS_KEY_BACKSLASH;
        case ',':
        case '<':  return OS_KEY_COMMA;
        case '.':
        case '>':  return OS_KEY_PERIOD;
        case '[':
        case '{':  return OS_KEY_LBRACKET;
        case ']':
        case '}':  return OS_KEY_RBRACKET;
        default:   return OS_KEY_NONE;
    }
}

static inline OS_Key os_dos_scan_to_alpha_key(u8 scan) {
    static const u8 kAlpha[DOS_SC_SLASH + 1] = {
        [DOS_SC_Q] = OS_KEY_Q, [DOS_SC_W] = OS_KEY_W, [DOS_SC_E] = OS_KEY_E, [DOS_SC_R] = OS_KEY_R,
        [DOS_SC_T] = OS_KEY_T, [DOS_SC_Y] = OS_KEY_Y, [DOS_SC_U] = OS_KEY_U, [DOS_SC_I] = OS_KEY_I,
        [DOS_SC_O] = OS_KEY_O, [DOS_SC_P] = OS_KEY_P, [DOS_SC_LBRACKET] = OS_KEY_LBRACKET,
        [DOS_SC_RBRACKET] = OS_KEY_RBRACKET, [DOS_SC_A] = OS_KEY_A, [DOS_SC_S] = OS_KEY_S,
        [DOS_SC_D] = OS_KEY_D, [DOS_SC_F] = OS_KEY_F, [DOS_SC_G] = OS_KEY_G, [DOS_SC_H] = OS_KEY_H,
        [DOS_SC_J] = OS_KEY_J, [DOS_SC_K] = OS_KEY_K, [DOS_SC_L] = OS_KEY_L,
        [DOS_SC_BACKSLASH] = OS_KEY_BACKSLASH, [DOS_SC_Z] = OS_KEY_Z, [DOS_SC_X] = OS_KEY_X,
        [DOS_SC_C] = OS_KEY_C, [DOS_SC_V] = OS_KEY_V, [DOS_SC_B] = OS_KEY_B, [DOS_SC_N] = OS_KEY_N,
        [DOS_SC_M] = OS_KEY_M, [DOS_SC_COMMA] = OS_KEY_COMMA, [DOS_SC_PERIOD] = OS_KEY_PERIOD,
        [DOS_SC_SLASH] = OS_KEY_SLASH,
    };
    return (scan < (u8)countof(kAlpha)) ? (OS_Key)kAlpha[scan] : OS_KEY_NONE;
}

static inline OS_Key os_dos_map_extended_scan(u8 scan, u32 *io_mods) {
    static const OS_Key kFn10[DOS_FKEY_BANK_LEN] = {
        OS_KEY_F1, OS_KEY_F2, OS_KEY_F3, OS_KEY_NONE, OS_KEY_F5,
        OS_KEY_NONE, OS_KEY_F7, OS_KEY_NONE, OS_KEY_NONE, OS_KEY_F10,
    };
    static const u32 kMod4[DOS_FKEY_MOD_COUNT] = { 0u, OS_MOD_SHIFT, OS_MOD_CTRL, OS_MOD_ALT };
    static const DosExtKeyMap kNav[] = {
        { DOS_SC_TAB,       OS_KEY_TAB,       OS_MOD_SHIFT },
        { DOS_SC_HOME,      OS_KEY_HOME,      0u },
        { DOS_SC_UP,        OS_KEY_UP,        0u },
        { DOS_SC_PGUP,      OS_KEY_PAGE_UP,   0u },
        { DOS_SC_LEFT,      OS_KEY_LEFT,      0u },
        { DOS_SC_RIGHT,     OS_KEY_RIGHT,     0u },
        { DOS_SC_END,       OS_KEY_END,       0u },
        { DOS_SC_DOWN,      OS_KEY_DOWN,      0u },
        { DOS_SC_PGDN,      OS_KEY_PAGE_DOWN, 0u },
        { DOS_SC_DEL,       OS_KEY_DELETE,    0u },
        { DOS_SC_CLEFT,     OS_KEY_LEFT,      OS_MOD_CTRL },
        { DOS_SC_CRIGHT,    OS_KEY_RIGHT,     OS_MOD_CTRL },
        { DOS_SC_CUP,       OS_KEY_UP,        OS_MOD_CTRL },
        { DOS_SC_CDOWN,     OS_KEY_DOWN,      OS_MOD_CTRL },
        { DOS_SC_CHOME,     OS_KEY_HOME,      OS_MOD_CTRL },
        { DOS_SC_CEND,      OS_KEY_END,       OS_MOD_CTRL },
        { DOS_SC_CPGUP,     OS_KEY_PAGE_UP,   OS_MOD_CTRL },
        { DOS_SC_CPGDN,     OS_KEY_PAGE_DOWN, OS_MOD_CTRL },
        { DOS_SC_CDEL,      OS_KEY_DELETE,    OS_MOD_CTRL },
        { DOS_SC_ALEFT,     OS_KEY_LEFT,      OS_MOD_ALT },
        { DOS_SC_ARIGHT,    OS_KEY_RIGHT,     OS_MOD_ALT },
        { DOS_SC_ALT_0,     OS_KEY_ZERO,      OS_MOD_ALT },
        { DOS_SC_ALT_MINUS, OS_KEY_MINUS,     OS_MOD_ALT },
        { DOS_SC_ALT_EQUAL, OS_KEY_PLUS,      OS_MOD_ALT },
    };

    u32 mods = *io_mods;
    OS_Key k = OS_KEY_NONE;
    if (scan >= DOS_SC_ALT_1 && scan <= DOS_SC_ALT_9) {
        mods |= OS_MOD_ALT;
        k = (OS_Key)(OS_KEY_1 + (u32)(scan - DOS_SC_ALT_1));
    } else if (scan >= DOS_SC_F1 && scan <= DOS_SC_F10) {
        k = kFn10[scan - DOS_SC_F1];
    } else if (scan >= DOS_SC_SF1 && scan <= DOS_SC_AF10) {
        u32 off = (u32)(scan - DOS_SC_SF1);
        k = kFn10[off % (u32)DOS_FKEY_BANK_LEN];
        if (k != OS_KEY_NONE) mods |= kMod4[1u + off / (u32)DOS_FKEY_BANK_LEN];
    } else if (scan >= DOS_SC_F11 && scan <= DOS_SC_AF12) {
        u32 off = (u32)(scan - DOS_SC_F11);
        k = (off & 1u) ? OS_KEY_F12 : OS_KEY_F11;
        mods |= kMod4[off >> 1u];
    } else {
        for (isize i = 0; i < (isize)countof(kNav); ++i) {
            if (kNav[i].scan == scan) {
                k = (OS_Key)kNav[i].key;
                mods |= (u32)kNav[i].mod;
                break;
            }
        }
        if (k == OS_KEY_NONE) {
            k = os_dos_scan_to_alpha_key(scan);
            if (k != OS_KEY_NONE && (mods & OS_MOD_CTRL) == 0u) mods |= OS_MOD_ALT;
        }
    }
    *io_mods = mods;
    return k;
}

static inline void os_dos_map_bios_key(u8 ascii, u8 scan, u8 bios_flags, OS_Input *inp) {
    if (!inp) return;
    u32 mods = os_dos_bios_mods(bios_flags);
    inp->mods = mods;

    if (ascii == DOS_ASCII_EXT_00 || ascii == DOS_ASCII_EXT_E0) {
        OS_Key ek = os_dos_map_extended_scan(scan, &mods);
        inp->mods = mods;
        os_dos_push_key(inp, ek, mods);
        return;
    }

    if (ascii == DOS_ASCII_ESC) {
        os_dos_push_key(inp, OS_KEY_ESCAPE, mods);
        return;
    }
    if (ascii == DOS_ASCII_BS || ascii == DOS_ASCII_CTRL_BS) {
        if (ascii == DOS_ASCII_CTRL_BS) mods |= OS_MOD_CTRL;
        os_dos_push_key(inp, OS_KEY_BACKSPACE, mods);
        return;
    }
    if (ascii == DOS_ASCII_TAB) {
        os_dos_push_key(inp, OS_KEY_TAB, mods);
        return;
    }
    if (ascii == DOS_ASCII_CR || ascii == DOS_ASCII_LF) {
        if (ascii == DOS_ASCII_LF) mods |= OS_MOD_CTRL;
        os_dos_push_key(inp, OS_KEY_RETURN, mods);
        return;
    }
    if (ascii >= DOS_ASCII_CTRL_A && ascii <= DOS_ASCII_CTRL_Z) {
        mods |= OS_MOD_CTRL;
        inp->mods = mods;
        OS_Key ck = (OS_Key)(OS_KEY_A + (u32)(ascii - DOS_ASCII_CTRL_A));
        os_dos_push_key(inp, ck, mods);
        return;
    }
    if (ascii >= DOS_ASCII_PRINT_MIN && ascii <= DOS_ASCII_PRINT_MAX) {
        OS_Key pk = os_dos_ascii_to_key(ascii);
        if (pk != OS_KEY_NONE) {
            os_dos_push_key(inp, pk, mods);
        }
        if ((mods & (OS_MOD_CTRL | OS_MOD_ALT)) == 0u) {
            os_dos_push_text_byte(inp, ascii);
        }
    }
}

static inline void os_dos_mouse_update(DosMouseState *ms, i32 x, i32 y, u16 buttons,
                                       i8 wheel_delta, OS_Input *inp) {
    if (!ms || !inp) return;
    if (ms->max_w > 0) x = i32_clamp(0, x, ms->max_w - 1);
    if (ms->max_h > 0) y = i32_clamp(0, y, ms->max_h - 1);
    ms->x = x;
    ms->y = y;
    inp->mouse_x = x;
    inp->mouse_y = y;
    inp->mouse_in_window = 1;

    static const u16 kMasks[DOS_MOUSE_BTN_COUNT] = {
        DOS_MOUSE_BTN_LEFT,
        DOS_MOUSE_BTN_MIDDLE,
        DOS_MOUSE_BTN_RIGHT,
    };
    static const OS_MouseBtn kBtns[DOS_MOUSE_BTN_COUNT] = {
        OS_MBTN_LEFT,
        OS_MBTN_MIDDLE,
        OS_MBTN_RIGHT,
    };
    for (isize i = 0; i < countof(kMasks); ++i) {
        b32 was_down = (ms->prev_buttons & kMasks[i]) != 0u;
        b32 is_down = (buttons & kMasks[i]) != 0u;
        OS_MouseBtn b = kBtns[i];
        inp->btn_down[b] = is_down;
        if (is_down && !was_down) inp->btn_pressed[b] = 1;
        if (!is_down && was_down) inp->btn_released[b] = 1;
    }
    ms->prev_buttons = buttons;
    if (wheel_delta != 0) {
        inp->scroll_y += (f32)wheel_delta;
    }
}

#ifdef __DJGPP__
static inline __dpmi_regs os_dos_dpmi_int(i32 intr, u16 ax, u16 cx, u16 dx) {
    __dpmi_regs r;
    mem_zero(&r, sizeof(r));
    r.x.ax = ax;
    r.x.cx = cx;
    r.x.dx = dx;
    __dpmi_int(intr, &r);
    return r;
}

static inline void os_dos_mouse_init_hw(DosMouseState *ms, i32 w, i32 h) {
    mem_zero(ms, sizeof(*ms));
    ms->max_w = w;
    ms->max_h = h;
    ms->x = w / 2;
    ms->y = h / 2;

    __dpmi_regs r = os_dos_dpmi_int(DOS_INT_MOUSE, DOS_MOUSE_FN_RESET, 0u, 0u);
    if (r.x.ax == 0u) return;
    ms->has_mouse = 1;

    r = os_dos_dpmi_int(DOS_INT_MOUSE, DOS_MOUSE_FN_WHEEL_CAPS, 0u, 0u);
    if (r.x.ax == DOS_MOUSE_WHEEL_SIG && (r.x.cx & 1u) != 0u) {
        ms->has_wheel = 1;
    }

    (void)os_dos_dpmi_int(DOS_INT_MOUSE, DOS_MOUSE_FN_X_BOUNDS, 0u, (u16)(w > 1 ? w - 1 : 0));
    (void)os_dos_dpmi_int(DOS_INT_MOUSE, DOS_MOUSE_FN_Y_BOUNDS, 0u, (u16)(h > 1 ? h - 1 : 0));
}

static inline void os_dos_input_poll_hw(DosMouseState *ms, OS_Input *inp) {
    __dpmi_regs r = os_dos_dpmi_int(DOS_INT_KEYBOARD, DOS_KBD_FN_FLAGS_EXT, 0u, 0u);
    inp->mods = os_dos_bios_mods(r.h.al);

    for (i32 n = 0; n < DOS_KBD_POLL_MAX; ++n) {
        r = os_dos_dpmi_int(DOS_INT_KEYBOARD, DOS_KBD_FN_PEEK_EXT, 0u, 0u);
        if ((r.x.flags & DOS_KBD_ZF_MASK) != 0u) break;

        r = os_dos_dpmi_int(DOS_INT_KEYBOARD, DOS_KBD_FN_READ_EXT, 0u, 0u);
        __dpmi_regs rf = os_dos_dpmi_int(DOS_INT_KEYBOARD, DOS_KBD_FN_FLAGS_EXT, 0u, 0u);
        os_dos_map_bios_key(r.h.al, r.h.ah, rf.h.al, inp);
    }

    if (ms && ms->has_mouse) {
        r = os_dos_dpmi_int(DOS_INT_MOUSE, DOS_MOUSE_FN_STATE, 0u, 0u);
        u16 btns = (u16)(r.x.bx & (DOS_MOUSE_BTN_LEFT | DOS_MOUSE_BTN_RIGHT | DOS_MOUSE_BTN_MIDDLE));
        i8 wheel = ms->has_wheel ? (i8)r.h.bh : 0;
        os_dos_mouse_update(ms, (i32)r.x.cx, (i32)r.x.dx, btns, wheel, inp);
    }
}
#else
static inline void os_dos_mouse_init_hw(DosMouseState *ms, i32 w, i32 h) {
    mem_zero(ms, sizeof(*ms));
    ms->max_w = w;
    ms->max_h = h;
    ms->x = w / 2;
    ms->y = h / 2;
}

static inline void os_dos_input_poll_hw(DosMouseState *ms, OS_Input *inp) {
    if (ms && inp) {
        inp->mouse_x = ms->x;
        inp->mouse_y = ms->y;
        inp->mouse_in_window = 1;
    }
}
#endif
