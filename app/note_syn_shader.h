#pragma once

/*
 * app/note_syn_shader.h — Unity ShaderLab, HLSL, Cg & Compute Shader Tokenizer (Pure C11).
 * Included by app/note_syntax.c after app/note_syn_yaml.h.
 */

static i32 syn_tokenize_shader_ex(const u8 *d, i32 len, NoteSynState init_state,
                                  SynSpan *out, i32 cap) {
    (void)d;
    (void)len;
    (void)init_state;
    (void)out;
    (void)cap;
    return 0;
}
