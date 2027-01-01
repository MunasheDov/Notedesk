/*
 * app/note_spell_blob.c — Single-TU Embedded Zlib Assets (Spell Dict, Icons, Changelog) (Pure C11).
 *
 * Isolates generated compressed blobs in one TU to eliminate cross-TU duplication and keep incremental builds fast.
 */

#include "app/note_ui.h"
#include "base/base_inflate.h"
#include "gen/spell_dict_blob.h"
#include "gen/icon_data.h"
#include "gen/changelog_data.h"

enum {
    NBLOB_ICON_COUNT = 3,
    NBLOB_ICON_16    = 16,
    NBLOB_ICON_32    = 32,
    NBLOB_ICON_48    = 48,
};

const u8 *note_spell_dict_zlib(isize *out_zlen, isize *out_raw_len) {
    if (out_zlen) *out_zlen = (isize)NOTE_SPELL_DICT_ZLIB_LEN;
    if (out_raw_len) *out_raw_len = (isize)NOTE_SPELL_DICT_RAW_LEN;
    return kNoteSpellDictZlib;
}

const OS_IconImage *note_window_icons(isize *out_count) {
    static u32 *s_icon_pixels = 0;
    static OS_IconImage s_icons[NBLOB_ICON_COUNT];
    static b32 s_init = 0;
    if (!s_init) {
        s_init = 1;
        u8 *raw = (u8 *)os_mem_alloc((usize)NOTE_ICONS_RAW_LEN);
        if (raw) {
            ArenaTemp sc = scratch_begin(0, 0);
            isize got = zlib_decompress(kNoteIconsZlib, (isize)NOTE_ICONS_ZLIB_LEN,
                                        raw, (isize)NOTE_ICONS_RAW_LEN, sc.arena);
            scratch_end(sc);
            if (got == (isize)NOTE_ICONS_RAW_LEN) {
                s_icon_pixels = (u32 *)raw;
                s_icons[0] = (OS_IconImage){ s_icon_pixels, NBLOB_ICON_16, NBLOB_ICON_16 };
                s_icons[1] = (OS_IconImage){ s_icon_pixels + (NBLOB_ICON_16 * NBLOB_ICON_16),
                                             NBLOB_ICON_32, NBLOB_ICON_32 };
                s_icons[2] = (OS_IconImage){ s_icon_pixels + (NBLOB_ICON_16 * NBLOB_ICON_16 + NBLOB_ICON_32 * NBLOB_ICON_32),
                                             NBLOB_ICON_48, NBLOB_ICON_48 };
            } else {
                os_mem_free(raw);
            }
        }
    }
    if (!s_icon_pixels) {
        if (out_count) *out_count = 0;
        return 0;
    }
    if (out_count) *out_count = NBLOB_ICON_COUNT;
    return s_icons;
}

Str note_bundled_changelog(void) {
    static u8 *s_buf = 0;
    static isize s_len = 0;
    static b32 s_init = 0;
    if (!s_init) {
        s_init = 1;
        isize rlen = (isize)NOTE_CHANGELOG_RAW_LEN;
        if (rlen > 0) {
            u8 *raw = (u8 *)os_mem_alloc((usize)rlen + 1u);
            if (raw) {
                ArenaTemp sc = scratch_begin(0, 0);
                isize got = zlib_decompress(kNoteChangelogZlib, (isize)NOTE_CHANGELOG_ZLIB_LEN,
                                            raw, rlen, sc.arena);
                scratch_end(sc);
                if (got == rlen) {
                    raw[rlen] = 0;
                    s_buf = raw;
                    s_len = rlen;
                } else {
                    os_mem_free(raw);
                }
            }
        }
    }
    return s_buf ? str_make(s_buf, s_len) : STR_EMPTY;
}
