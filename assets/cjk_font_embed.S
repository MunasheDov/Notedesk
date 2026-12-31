.section .rodata
.balign 16
.globl note_embedded_cjk_font
.globl note_embedded_cjk_font_end
note_embedded_cjk_font:
.incbin "assets/fonts/DroidSansFallbackFull.ttf.z"
note_embedded_cjk_font_end:
#ifndef _WIN32
.section .note.GNU-stack,"",@progbits
#endif
