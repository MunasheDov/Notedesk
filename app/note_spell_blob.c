/*
 * app/note_spell_blob.c — Embedded Zlib Spell Dictionary Blob Translation Unit (Pure C11).
 *
 * Isolates gen/spell_dict_blob.h (7,968 lines) so editing app/ headers never reparses it.
 */

#include "app/note_ui.h"
#include "gen/spell_dict_blob.h"

const u8 *note_spell_dict_zlib(isize *out_zlen, isize *out_raw_len) {
    if (out_zlen) *out_zlen = (isize)NOTE_SPELL_DICT_ZLIB_LEN;
    if (out_raw_len) *out_raw_len = (isize)NOTE_SPELL_DICT_RAW_LEN;
    return kNoteSpellDictZlib;
}
