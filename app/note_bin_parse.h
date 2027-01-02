#pragma once

/*
 * app/note_bin_parse.h — PE32/PE32+ & ELF32/ELF64 Binary Inspector Parser (Pure C11).
 *
 * Strictly bounds-checked against malformed, truncated, and adversarial binaries.
 * Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe.
 */

#include "app/note_doc.h"

typedef u8 NoteBinFormat;
enum { NBIN_FMT_UNKNOWN = 0, NBIN_FMT_PE32 = 1, NBIN_FMT_PE32P = 2, NBIN_FMT_ELF32 = 3, NBIN_FMT_ELF64 = 4 };

typedef u8 NoteBinRelro;
enum { NBIN_RELRO_NONE = 0, NBIN_RELRO_PARTIAL = 1, NBIN_RELRO_FULL = 2 };

enum {
    NBIN_SEC_ASLR      = 1u << 0, NBIN_SEC_HIGH_ASLR = 1u << 1, NBIN_SEC_NX     = 1u << 2,
    NBIN_SEC_CFG       = 1u << 3, NBIN_SEC_NO_SEH    = 1u << 4, NBIN_SEC_SIGNED = 1u << 5,
    NBIN_SEC_PIE       = 1u << 6, NBIN_SEC_CANARY    = 1u << 7,
    NBIN_PERM_R        = 1u << 0, NBIN_PERM_W        = 1u << 1, NBIN_PERM_X     = 1u << 2,
};

enum {
    NBIN_MAX_SECTIONS    = 128,   NBIN_MAX_LIBS        = 128,   NBIN_MAX_IMPORTS    = 2048,
    NBIN_MAX_EXPORTS     = 2048,  NBIN_MAX_STRINGS     = 1024,  NBIN_MAX_PHDRS      = 256,
    NBIN_MAX_LOAD_SEGS   = 64,    NBIN_MAX_SHDRS_SCAN  = 1024,  NBIN_MAX_DYN_ENTRIES = 4096,
    NBIN_MAX_SYMS_SCAN   = 65536, NBIN_MAX_THUNKS_DLL  = 4096,  NBIN_ENTROPY_SAMPLE = 65536,
    NBIN_HIST_BUCKETS    = 256,   NBIN_CHUNK_BYTES     = 4096,  NBIN_STR_SCAN_MAX   = 4 * 1024 * 1024,
    NBIN_STR_MIN_LEN     = 5,     NBIN_STR_MAX_LEN     = 120,   NBIN_NAME_MAX_LEN   = 256,
    NBIN_ASCII_LO        = 0x20,  NBIN_ASCII_HI        = 0x7E,  NBIN_ORD_BUF_CAP    = 32,
    NBIN_F64_EXP_SHIFT   = 52,    NBIN_F64_EXP_MASK    = 0x7FF, NBIN_F64_EXP_BIAS   = 1023,
    NBIN_SHIFT_8         = 8,     NBIN_SHIFT_16        = 16,    NBIN_SHIFT_24       = 24,
    NBIN_SHIFT_32        = 32,    NBIN_BYTE3_IDX       = 3,
};

/* PE format constants */
enum {
    NBIN_PE_DOS_MIN        = 64,     NBIN_PE_LFANEW_OFF     = 0x3C,   NBIN_PE_SIG_SIZE       = 4,
    NBIN_PE_HDR_MIN        = 24,     NBIN_PE_SEC_HDR_SIZE   = 40,     NBIN_PE_SEC_NAME_LEN   = 8,
    NBIN_PE_MAGIC_32       = 0x010B, NBIN_PE_MAGIC_64       = 0x020B, NBIN_PE_OPT32_DD_OFF   = 96,
    NBIN_PE_OPT64_DD_OFF   = 112,    NBIN_PE_OPT32_NRVA_OFF = 92,     NBIN_PE_OPT64_NRVA_OFF = 108,
    NBIN_PE_OPT_ENTRY_OFF  = 16,     NBIN_PE_OPT64_BASE_OFF = 24,     NBIN_PE_OPT32_BASE_OFF = 28,
    NBIN_PE_OPT_SUBSYS_OFF = 68,     NBIN_PE_OPT_DLLCH_OFF  = 70,     NBIN_PE_COFF_NSEC_OFF  = 2,
    NBIN_PE_COFF_OPTSZ_OFF = 16,     NBIN_PE_COFF_CHAR_OFF  = 18,     NBIN_PE_SEC_VSIZE_OFF  = 8,
    NBIN_PE_SEC_VADDR_OFF  = 12,     NBIN_PE_SEC_RAWSZ_OFF  = 16,     NBIN_PE_SEC_RAWOF_OFF  = 20,
    NBIN_PE_SEC_CHAR_OFF   = 36,     NBIN_PE_DD_SIZE        = 8,      NBIN_PE_DD_MAX         = 16,
    NBIN_PE_DD_EXPORT      = 0,      NBIN_PE_DD_IMPORT      = 1,      NBIN_PE_DD_SECURITY    = 4,
    NBIN_PE_IMP_DESC_SIZE  = 20,     NBIN_PE_IMP_NAME_OFF   = 12,     NBIN_PE_IMP_FT_OFF     = 16,
    NBIN_PE_EXP_DIR_SIZE   = 40,     NBIN_PE_EXP_BASE_OFF   = 16,     NBIN_PE_EXP_NFUNC_OFF  = 20,
    NBIN_PE_EXP_NNAME_OFF  = 24,     NBIN_PE_EXP_FUNCS_OFF  = 28,     NBIN_PE_EXP_NAMES_OFF  = 32,
    NBIN_PE_EXP_ORDS_OFF   = 36,     NBIN_PE_CHAR_DLL       = 0x2000, NBIN_PE_DLL_HI_ASLR    = 0x0020,
    NBIN_PE_DLL_ASLR       = 0x0040, NBIN_PE_DLL_NX         = 0x0100, NBIN_PE_DLL_NO_SEH     = 0x0400,
    NBIN_PE_DLL_CFG        = 0x4000, NBIN_PE_SUBSYS_NATIVE  = 1,      NBIN_PE_SUBSYS_GUI     = 2,
    NBIN_PE_SUBSYS_CUI     = 3,      NBIN_PE_SUBSYS_POSIX   = 7,      NBIN_PE_SUBSYS_CE      = 9,
    NBIN_PE_SUBSYS_EFI_APP = 10,     NBIN_PE_SUBSYS_EFI_BD  = 11,     NBIN_PE_SUBSYS_EFI_RD  = 12,
    NBIN_PE_SUBSYS_XBOX    = 14,     NBIN_PE_SUBSYS_BOOT    = 16,     NBIN_PE_MACH_X86       = 0x014C,
    NBIN_PE_MACH_ARM       = 0x01C0, NBIN_PE_MACH_ARMNT     = 0x01C4, NBIN_PE_MACH_IA64      = 0x0200,
    NBIN_PE_MACH_RISCV32   = 0x5032, NBIN_PE_MACH_RISCV64   = 0x5064, NBIN_PE_MACH_X64       = 0x8664,
    NBIN_PE_MACH_ARM64     = 0xAA64, NBIN_PE_ORD_MASK       = 0xFFFF, NBIN_PE_THUNK32_SIZE   = 4,
    NBIN_PE_THUNK64_SIZE   = 8,      NBIN_PE_U32_SIZE       = 4,      NBIN_PE_U16_SIZE       = 2,
};

/* ELF format constants */
enum {
    NBIN_ELF_MAGIC0      = 0x7F, NBIN_ELF_HDR32_SIZE  = 52,  NBIN_ELF_HDR64_SIZE  = 64,
    NBIN_ELF_PHDR32_SIZE = 32,   NBIN_ELF_PHDR64_SIZE = 56,  NBIN_ELF_SHDR32_SIZE = 40,
    NBIN_ELF_SHDR64_SIZE = 64,   NBIN_ELF_DYN32_SIZE  = 8,   NBIN_ELF_DYN64_SIZE  = 16,
    NBIN_ELF_SYM32_SIZE  = 16,   NBIN_ELF_SYM64_SIZE  = 24,  NBIN_ELF_CLASS_OFF   = 4,
    NBIN_ELF_DATA_OFF    = 5,    NBIN_ELF_TYPE_OFF    = 16,  NBIN_ELF_MACH_OFF    = 18,
    NBIN_ELF_ENTRY_OFF   = 24,   NBIN_ELF32_PHOFF_OFF = 28,  NBIN_ELF32_SHOFF_OFF = 32,
    NBIN_ELF32_PHENT_OFF = 42,   NBIN_ELF32_PHNUM_OFF = 44,  NBIN_ELF32_SHENT_OFF = 46,
    NBIN_ELF32_SHNUM_OFF = 48,   NBIN_ELF32_SHSTR_OFF = 50,  NBIN_ELF64_PHOFF_OFF = 32,
    NBIN_ELF64_SHOFF_OFF = 40,   NBIN_ELF64_PHENT_OFF = 54,  NBIN_ELF64_PHNUM_OFF = 56,
    NBIN_ELF64_SHENT_OFF = 58,   NBIN_ELF64_SHNUM_OFF = 60,  NBIN_ELF64_SHSTR_OFF = 62,
    NBIN_ELF_CLASS_32    = 1,    NBIN_ELF_CLASS_64    = 2,   NBIN_ELF_DATA_LE     = 1,
    NBIN_ELF_DATA_BE     = 2,    NBIN_ET_REL          = 1,   NBIN_ET_EXEC         = 2,
    NBIN_ET_DYN          = 3,    NBIN_ET_CORE         = 4,   NBIN_EM_X86          = 3,
    NBIN_EM_MIPS         = 8,    NBIN_EM_PPC          = 20,  NBIN_EM_PPC64        = 21,
    NBIN_EM_S390         = 22,   NBIN_EM_ARM          = 40,  NBIN_EM_X86_64       = 62,
    NBIN_EM_AARCH64      = 183,  NBIN_EM_RISCV        = 243, NBIN_EM_LOONGARCH    = 258,
    NBIN_PT_LOAD         = 1,    NBIN_PT_DYNAMIC      = 2,   NBIN_PT_INTERP       = 3,
    NBIN_PF_X            = 1,    NBIN_SHT_NULL        = 0,   NBIN_SHT_SYMTAB      = 2,
    NBIN_SHT_DYNAMIC     = 6,    NBIN_SHT_NOBITS      = 8,   NBIN_SHT_DYNSYM      = 11,
    NBIN_SHF_WRITE       = 1,    NBIN_SHF_ALLOC       = 2,   NBIN_SHF_EXECINSTR   = 4,
    NBIN_DT_NULL         = 0,    NBIN_DT_NEEDED       = 1,   NBIN_DT_STRTAB       = 5,
    NBIN_DT_STRSZ        = 10,   NBIN_DT_SONAME       = 14,  NBIN_DT_RPATH        = 15,
    NBIN_DT_BIND_NOW     = 24,   NBIN_DT_RUNPATH      = 29,  NBIN_DT_FLAGS        = 30,
    NBIN_DF_BIND_NOW     = 0x8,  NBIN_DF_1_NOW        = 0x1, NBIN_STB_GLOBAL      = 1,
    NBIN_STB_WEAK        = 2,    NBIN_STT_SECTION     = 3,   NBIN_STT_FILE        = 4,
    NBIN_ST_BIND_SHIFT   = 4,    NBIN_ST_TYPE_MASK    = 0x0F,
    NBIN_SH32_FLAGS_OFF  = 8,    NBIN_SH32_ADDR_OFF   = 12,  NBIN_SH32_OFFSET_OFF = 16,
    NBIN_SH32_SIZE_OFF   = 20,   NBIN_SH32_LINK_OFF   = 24,  NBIN_SH32_ENT_OFF    = 36,
    NBIN_SH64_FLAGS_OFF  = 8,    NBIN_SH64_ADDR_OFF   = 16,  NBIN_SH64_OFFSET_OFF = 24,
    NBIN_SH64_SIZE_OFF   = 32,   NBIN_SH64_LINK_OFF   = 40,  NBIN_SH64_ENT_OFF    = 56,
    NBIN_PH32_OFFSET_OFF = 4,    NBIN_PH32_VADDR_OFF  = 8,   NBIN_PH32_FILESZ_OFF = 16,
    NBIN_PH32_FLAGS_OFF  = 24,   NBIN_PH64_FLAGS_OFF  = 4,   NBIN_PH64_OFFSET_OFF = 8,
    NBIN_PH64_VADDR_OFF  = 16,   NBIN_PH64_FILESZ_OFF = 32,  NBIN_SYM32_VAL_OFF   = 4,
    NBIN_SYM32_INFO_OFF  = 12,   NBIN_SYM32_SHNDX_OFF = 14,  NBIN_SYM64_INFO_OFF  = 4,
    NBIN_SYM64_SHNDX_OFF = 6,    NBIN_SYM64_VAL_OFF   = 8,
};

static const u32 NBIN_PE_SCN_MEM_X     = 0x20000000u;
static const u32 NBIN_PE_SCN_MEM_R     = 0x40000000u;
static const u32 NBIN_PE_SCN_MEM_W     = 0x80000000u;
static const u32 NBIN_PE_ORD_FLAG32    = 0x80000000u;
static const u64 NBIN_PE_ORD_FLAG64    = 0x8000000000000000ull;
static const u64 NBIN_PE_RVA_MASK      = 0x7FFFFFFFull;
static const u64 NBIN_F64_MANT_MASK    = 0x000FFFFFFFFFFFFFull;
static const u32 NBIN_PT_GNU_STACK     = 0x6474e551u;
static const u32 NBIN_PT_GNU_RELRO     = 0x6474e552u;
static const u64 NBIN_DT_FLAGS_1       = 0x6ffffffbull;
static const u64 NBIN_DF_1_PIE         = 0x08000000ull;

static const f32 NBIN_HIGH_ENTROPY_LIM = 7.2f;
static const f64 NBIN_MAX_ENTROPY_F64  = 8.0;
static const f64 NBIN_LN_SCALE         = 2.0;
static const f64 NBIN_INV_LN2          = 1.44269504088896340736;
static const f64 NBIN_LN_C3            = 0.33333333333333333333;
static const f64 NBIN_LN_C5            = 0.2;
static const f64 NBIN_LN_C7            = 0.14285714285714285714;
static const f64 NBIN_LN_C9            = 0.11111111111111111111;

/* ---- Parsed Binary Inspector Structures ---- */

typedef struct {
    Str name;
    u64 vaddr, vsize, raw_off, raw_size;
    f32 entropy;
    u8  perms;
} NoteBinSection;

typedef struct { Str name; i32 import_count; } NoteBinLib;
typedef struct { Str name, lib; u32 ordinal; b32 by_ordinal; } NoteBinImport;
typedef struct { Str name; u64 addr; u32 ordinal; } NoteBinExport;
typedef struct { u64 offset; Str text; } NoteBinString;

typedef struct {
    NoteBinFormat   fmt;
    b32             is_big_endian, is_64bit, is_dynamic, has_nx_info;
    NoteBinRelro    relro;
    u32             sec_flags, sec_avail;
    u64             file_size, entry_point, image_base;
    Str             format_label, short_fmt, arch, kind, linkage, subsystem;
    Str             interp, soname, rpath, runpath;
    NoteBinSection *sections;
    i32             section_count, high_entropy_count;
    NoteBinLib     *libs;
    i32             lib_count;
    NoteBinImport  *imports;
    i32             import_count;
    b32             imports_truncated;
    NoteBinExport  *exports;
    i32             export_count;
    b32             exports_truncated;
    NoteBinString  *strings;
    i32             string_count;
    b32             strings_truncated;
} NoteBinInfo;

typedef struct { const NoteDoc *doc; const u8 *direct; u64 size; } NoteBinReader;
typedef struct { u64 vaddr, offset, filesz; } NoteBinElfLoad;
typedef struct { u32 name, type, link; u64 flags, addr, offset, size, entsize; } NoteBinElfShdr;

/* ---- Bounds-Checked Reader & Endian Primitives ---- */

static inline b32 nbin_range_ok(u64 size, u64 off, u64 len) {
    return (off <= size && len <= size - off) ? 1 : 0;
}

static inline b32 nbin_read(const NoteBinReader *r, u64 off, void *dst, u64 len) {
    if (!r || !dst || !nbin_range_ok(r->size, off, len)) return 0;
    if (len == 0) return 1;
    if (r->direct) {
        mem_copy(dst, r->direct + off, (usize)len);
        return 1;
    }
    if (!r->doc) return 0;
    return ((u64)doc_read_bytes(r->doc, (i64)off, (u8 *)dst, (i64)len) == len) ? 1 : 0;
}

static inline u16 nbin_u16_le(const u8 *p) { return (u16)p[0] | ((u16)p[1] << NBIN_SHIFT_8); }

static inline u32 nbin_u32_le(const u8 *p) {
    return (u32)p[0] | ((u32)p[1] << NBIN_SHIFT_8) |
           ((u32)p[2] << NBIN_SHIFT_16) | ((u32)p[NBIN_BYTE3_IDX] << NBIN_SHIFT_24);
}

static inline u64 nbin_u64_le(const u8 *p) {
    return (u64)nbin_u32_le(p) | ((u64)nbin_u32_le(p + NBIN_PE_U32_SIZE) << NBIN_SHIFT_32);
}

static inline u16 nbin_u16_e(const u8 *p, b32 be) {
    return be ? (u16)(((u16)p[0] << NBIN_SHIFT_8) | (u16)p[1]) : nbin_u16_le(p);
}

static inline u32 nbin_u32_e(const u8 *p, b32 be) {
    if (!be) return nbin_u32_le(p);
    return ((u32)p[0] << NBIN_SHIFT_24) | ((u32)p[1] << NBIN_SHIFT_16) |
           ((u32)p[2] << NBIN_SHIFT_8) | (u32)p[NBIN_BYTE3_IDX];
}

static inline u64 nbin_u64_e(const u8 *p, b32 be) {
    if (!be) return nbin_u64_le(p);
    return ((u64)nbin_u32_e(p, 1) << NBIN_SHIFT_32) | (u64)nbin_u32_e(p + NBIN_PE_U32_SIZE, 1);
}

static inline b32 nbin_is_printable(u8 b) { return (b >= NBIN_ASCII_LO && b <= NBIN_ASCII_HI) ? 1 : 0; }

static Str nbin_clone_sanitized(Arena *a, const u8 *raw, isize len) {
    if (!a || !raw || len <= 0) return STR_EMPTY;
    u8 *dst = arena_push_raw(a, u8, len + 1);
    isize w = 0;
    for (isize i = 0; i < len && raw[i] != 0; ++i) {
        dst[w++] = nbin_is_printable(raw[i]) ? raw[i] : (u8)'.';
    }
    dst[w] = 0;
    return str_make(dst, w);
}

static Str nbin_read_cstr(const NoteBinReader *r, Arena *a, u64 off, i32 max_len) {
    if (!r || !a || off >= r->size || max_len <= 0) return STR_EMPTY;
    u64 to_read = u64_min((u64)i32_min(max_len, NBIN_NAME_MAX_LEN), r->size - off);
    u8 tmp[NBIN_NAME_MAX_LEN];
    if (!nbin_read(r, off, tmp, to_read)) return STR_EMPTY;
    isize slen = 0;
    while ((u64)slen < to_read && tmp[slen] != 0) slen++;
    return nbin_clone_sanitized(a, tmp, slen);
}

static Str nbin_read_cstr_bounded(const NoteBinReader *r, Arena *a, u64 tbl_off, u64 tbl_sz, u64 str_off) {
    if (str_off >= tbl_sz || !nbin_range_ok(r->size, tbl_off, tbl_sz)) return STR_EMPTY;
    return nbin_read_cstr(r, a, tbl_off + str_off, (i32)u64_min((u64)NBIN_NAME_MAX_LEN, tbl_sz - str_off));
}

static Str nbin_fmt_ordinal_str(Arena *a, u32 ord) {
    char obuf[NBIN_ORD_BUF_CAP];
    cstr_fmt(obuf, (isize)sizeof(obuf), "Ordinal #%u", ord);
    return str_clone(a, str_from_cstr(obuf));
}

/* ---- Pure C11 IEEE-754 log2 & Section Shannon Entropy ---- */

static f64 nbin_log2_pos(f64 x) {
    if (x <= 0.0) return 0.0;
    u64 bits = 0;
    mem_copy(&bits, &x, sizeof(bits));
    i32 exp = (i32)((bits >> NBIN_F64_EXP_SHIFT) & (u64)NBIN_F64_EXP_MASK) - NBIN_F64_EXP_BIAS;
    u64 mbits = (bits & NBIN_F64_MANT_MASK) | ((u64)NBIN_F64_EXP_BIAS << NBIN_F64_EXP_SHIFT);
    f64 m = 1.0;
    mem_copy(&m, &mbits, sizeof(m));
    f64 t = (m - 1.0) / (m + 1.0);
    f64 t2 = t * t;
    f64 t3 = t * t2;
    f64 t5 = t3 * t2;
    f64 t7 = t5 * t2;
    f64 t9 = t7 * t2;
    f64 ln_m = NBIN_LN_SCALE * (t + t3 * NBIN_LN_C3 + t5 * NBIN_LN_C5 + t7 * NBIN_LN_C7 + t9 * NBIN_LN_C9);
    return (f64)exp + ln_m * NBIN_INV_LN2;
}

static f32 nbin_calc_entropy(const NoteBinReader *r, u64 off, u64 len) {
    if (!r || off >= r->size || len == 0) return 0.0f;
    u64 sample = u64_min(len, u64_min((u64)NBIN_ENTROPY_SAMPLE, r->size - off));
    if (sample == 0) return 0.0f;

    ArenaTemp sc = scratch_begin(0, 0);
    u32 *counts = arena_push(sc.arena, u32, NBIN_HIST_BUCKETS);
    if (r->direct) {
        const u8 *p = r->direct + off;
        for (u64 i = 0; i < sample; ++i) counts[p[i]]++;
    } else {
        u8 *chunk = arena_push_raw(sc.arena, u8, NBIN_CHUNK_BYTES);
        u64 done = 0;
        while (done < sample) {
            u64 n = u64_min((u64)NBIN_CHUNK_BYTES, sample - done);
            if (!nbin_read(r, off + done, chunk, n)) break;
            for (u64 i = 0; i < n; ++i) counts[chunk[i]]++;
            done += n;
        }
        sample = done;
    }

    f64 ent = 0.0;
    if (sample > 0) {
        f64 inv_n = 1.0 / (f64)sample;
        for (i32 i = 0; i < NBIN_HIST_BUCKETS; ++i) {
            if (counts[i] == 0u) continue;
            f64 p = (f64)counts[i] * inv_n;
            ent -= p * nbin_log2_pos(p);
        }
    }
    scratch_end(sc);
    return (f32)f64_clamp(0.0, ent, NBIN_MAX_ENTROPY_F64);
}

/* ---- PE32 / PE32+ Parser ---- */

static Str nbin_pe_arch_name(u16 machine) {
    switch (machine) {
    case NBIN_PE_MACH_X64:     return STR("x86-64");
    case NBIN_PE_MACH_X86:     return STR("x86");
    case NBIN_PE_MACH_ARM64:   return STR("ARM64");
    case NBIN_PE_MACH_ARM:
    case NBIN_PE_MACH_ARMNT:   return STR("ARM");
    case NBIN_PE_MACH_RISCV32: return STR("RISC-V 32");
    case NBIN_PE_MACH_RISCV64: return STR("RISC-V 64");
    case NBIN_PE_MACH_IA64:    return STR("IA-64");
    default:                   return STR("Unknown");
    }
}

static Str nbin_pe_subsys_name(u16 subsys) {
    switch (subsys) {
    case NBIN_PE_SUBSYS_NATIVE:  return STR("Native");
    case NBIN_PE_SUBSYS_GUI:     return STR("Windows GUI");
    case NBIN_PE_SUBSYS_CUI:     return STR("Windows Console");
    case NBIN_PE_SUBSYS_POSIX:   return STR("POSIX Console");
    case NBIN_PE_SUBSYS_CE:      return STR("Windows CE");
    case NBIN_PE_SUBSYS_EFI_APP: return STR("EFI Application");
    case NBIN_PE_SUBSYS_EFI_BD:  return STR("EFI Boot Driver");
    case NBIN_PE_SUBSYS_EFI_RD:  return STR("EFI Runtime Driver");
    case NBIN_PE_SUBSYS_XBOX:    return STR("Xbox");
    case NBIN_PE_SUBSYS_BOOT:    return STR("Windows Boot");
    default:                     return STR("Unknown");
    }
}

static b32 nbin_pe_rva_to_off(const NoteBinInfo *info, u64 rva, u64 *out_off) {
    if (!info || !out_off) return 0;
    u64 min_va = U64_MAX;
    for (i32 i = 0; i < info->section_count; ++i) {
        const NoteBinSection *s = &info->sections[i];
        if (s->vaddr > 0 && s->vaddr < min_va) min_va = s->vaddr;
        u64 span = u64_max(s->vsize, s->raw_size);
        if (span == 0 || rva < s->vaddr || rva - s->vaddr >= span) continue;
        u64 delta = rva - s->vaddr;
        if (delta < s->raw_size && nbin_range_ok(info->file_size, s->raw_off, delta + 1)) {
            *out_off = s->raw_off + delta;
            return 1;
        }
        return 0;
    }
    if (rva < min_va && rva < info->file_size) {
        *out_off = rva;
        return 1;
    }
    return 0;
}

static void nbin_pe_parse_imports(const NoteBinReader *r, Arena *a, NoteBinInfo *info, u32 imp_rva, u32 imp_sz) {
    u64 desc_base = 0;
    if (imp_rva == 0u || imp_sz < NBIN_PE_IMP_DESC_SIZE || !nbin_pe_rva_to_off(info, (u64)imp_rva, &desc_base)) return;

    NoteBinLib *libs = arena_push(a, NoteBinLib, NBIN_MAX_LIBS);
    NoteBinImport *imps = arena_push(a, NoteBinImport, NBIN_MAX_IMPORTS);
    i32 lib_n = 0;
    i32 imp_n = 0;
    u64 thunk_sz = info->is_64bit ? (u64)NBIN_PE_THUNK64_SIZE : (u64)NBIN_PE_THUNK32_SIZE;

    for (i32 di = 0; di < NBIN_MAX_LIBS; ++di) {
        u8 dbuf[NBIN_PE_IMP_DESC_SIZE];
        if (!nbin_read(r, desc_base + (u64)di * NBIN_PE_IMP_DESC_SIZE, dbuf, NBIN_PE_IMP_DESC_SIZE)) break;
        u32 oft = nbin_u32_le(dbuf);
        u32 name_rva = nbin_u32_le(dbuf + NBIN_PE_IMP_NAME_OFF);
        u32 ft = nbin_u32_le(dbuf + NBIN_PE_IMP_FT_OFF);
        if (oft == 0u && name_rva == 0u && ft == 0u) break;
        u64 name_off = 0;
        if (name_rva == 0u || !nbin_pe_rva_to_off(info, (u64)name_rva, &name_off)) continue;

        Str dll = nbin_read_cstr(r, a, name_off, NBIN_NAME_MAX_LEN);
        if (dll.len <= 0) dll = STR("<unnamed>");
        i32 li = lib_n++;
        libs[li] = (NoteBinLib){ dll, 0 };

        u32 trva = (oft != 0u) ? oft : ft;
        u64 toff_base = 0;
        if (trva == 0u || !nbin_pe_rva_to_off(info, (u64)trva, &toff_base)) continue;

        for (i32 ti = 0; ti < NBIN_MAX_THUNKS_DLL; ++ti) {
            u8 tbuf[NBIN_PE_THUNK64_SIZE];
            if (!nbin_read(r, toff_base + (u64)ti * thunk_sz, tbuf, thunk_sz)) break;
            u64 val = info->is_64bit ? nbin_u64_le(tbuf) : (u64)nbin_u32_le(tbuf);
            if (val == 0ull) break;
            libs[li].import_count++;
            if (imp_n >= NBIN_MAX_IMPORTS) {
                info->imports_truncated = 1;
                continue;
            }
            b32 by_ord = info->is_64bit ? ((val & NBIN_PE_ORD_FLAG64) != 0ull)
                                        : (((u32)val & NBIN_PE_ORD_FLAG32) != 0u);
            NoteBinImport *im = &imps[imp_n++];
            im->lib = dll;
            im->by_ordinal = by_ord ? 1 : 0;
            if (by_ord) {
                im->ordinal = (u32)(val & (u64)NBIN_PE_ORD_MASK);
                im->name = nbin_fmt_ordinal_str(a, im->ordinal);
            } else {
                u64 hn_off = 0;
                im->ordinal = 0;
                if (nbin_pe_rva_to_off(info, val & NBIN_PE_RVA_MASK, &hn_off)) {
                    u8 hb[NBIN_PE_U16_SIZE];
                    if (nbin_read(r, hn_off, hb, NBIN_PE_U16_SIZE)) im->ordinal = (u32)nbin_u16_le(hb);
                    im->name = nbin_read_cstr(r, a, hn_off + NBIN_PE_U16_SIZE, NBIN_NAME_MAX_LEN);
                }
                if (im->name.len <= 0) im->name = STR("<unnamed>");
            }
        }
    }
    info->libs = (lib_n > 0) ? libs : 0;
    info->lib_count = lib_n;
    info->imports = (imp_n > 0) ? imps : 0;
    info->import_count = imp_n;
}

static void nbin_pe_parse_exports(const NoteBinReader *r, Arena *a, NoteBinInfo *info, u32 exp_rva, u32 exp_sz) {
    u64 dir_off = 0;
    if (exp_rva == 0u || exp_sz < NBIN_PE_EXP_DIR_SIZE || !nbin_pe_rva_to_off(info, (u64)exp_rva, &dir_off)) return;

    u8 eb[NBIN_PE_EXP_DIR_SIZE];
    if (!nbin_read(r, dir_off, eb, NBIN_PE_EXP_DIR_SIZE)) return;
    u32 ord_base = nbin_u32_le(eb + NBIN_PE_EXP_BASE_OFF);
    u32 nfuncs = nbin_u32_le(eb + NBIN_PE_EXP_NFUNC_OFF);
    u32 nnames = nbin_u32_le(eb + NBIN_PE_EXP_NNAME_OFF);
    u64 funcs_off = 0;
    if (nfuncs == 0u || !nbin_pe_rva_to_off(info, (u64)nbin_u32_le(eb + NBIN_PE_EXP_FUNCS_OFF), &funcs_off)) return;

    NoteBinExport *exps = arena_push(a, NoteBinExport, NBIN_MAX_EXPORTS);
    i32 exp_n = 0;
    u64 names_off = 0;
    u64 ords_off = 0;
    b32 by_name = (nnames > 0u &&
                   nbin_pe_rva_to_off(info, (u64)nbin_u32_le(eb + NBIN_PE_EXP_NAMES_OFF), &names_off) &&
                   nbin_pe_rva_to_off(info, (u64)nbin_u32_le(eb + NBIN_PE_EXP_ORDS_OFF), &ords_off)) ? 1 : 0;

    u32 total = by_name ? nnames : nfuncs;
    u32 lim = u32_min(total, (u32)NBIN_MAX_EXPORTS);
    if (total > (u32)NBIN_MAX_EXPORTS) info->exports_truncated = 1;

    for (u32 i = 0; i < lim; ++i) {
        u32 oidx = i;
        Str ename = STR_EMPTY;
        if (by_name) {
            u8 nb[NBIN_PE_U32_SIZE];
            u8 ob[NBIN_PE_U16_SIZE];
            if (!nbin_read(r, names_off + (u64)i * NBIN_PE_U32_SIZE, nb, NBIN_PE_U32_SIZE)) break;
            if (!nbin_read(r, ords_off + (u64)i * NBIN_PE_U16_SIZE, ob, NBIN_PE_U16_SIZE)) break;
            oidx = (u32)nbin_u16_le(ob);
            if (oidx >= nfuncs) continue;
            u64 noff = 0;
            if (nbin_pe_rva_to_off(info, (u64)nbin_u32_le(nb), &noff)) ename = nbin_read_cstr(r, a, noff, NBIN_NAME_MAX_LEN);
            if (ename.len <= 0) ename = STR("<unnamed>");
        }
        u8 fb[NBIN_PE_U32_SIZE];
        u32 frva = nbin_read(r, funcs_off + (u64)oidx * NBIN_PE_U32_SIZE, fb, NBIN_PE_U32_SIZE) ? nbin_u32_le(fb) : 0u;
        if (!by_name && frva == 0u) continue;
        if (!by_name) ename = nbin_fmt_ordinal_str(a, ord_base + oidx);
        exps[exp_n++] = (NoteBinExport){ ename, (u64)frva, ord_base + oidx };
    }
    info->exports = (exp_n > 0) ? exps : 0;
    info->export_count = exp_n;
}

static b32 nbin_parse_pe(const NoteBinReader *r, Arena *a, NoteBinInfo *info) {
    u8 dos[NBIN_PE_DOS_MIN];
    if (r->size < NBIN_PE_DOS_MIN || !nbin_read(r, 0, dos, NBIN_PE_DOS_MIN)) return 0;
    if (dos[0] != 'M' || dos[1] != 'Z') return 0;

    u64 pe_off = (u64)nbin_u32_le(dos + NBIN_PE_LFANEW_OFF);
    u8 hdr[NBIN_PE_HDR_MIN];
    if (!nbin_read(r, pe_off, hdr, NBIN_PE_HDR_MIN)) return 0;
    if (hdr[0] != 'P' || hdr[1] != 'E' || hdr[2] != 0 || hdr[NBIN_BYTE3_IDX] != 0) return 0;

    const u8 *coff = hdr + NBIN_PE_SIG_SIZE;
    u16 machine = nbin_u16_le(coff);
    u16 num_secs = nbin_u16_le(coff + NBIN_PE_COFF_NSEC_OFF);
    u16 opt_sz = nbin_u16_le(coff + NBIN_PE_COFF_OPTSZ_OFF);
    u16 chars = nbin_u16_le(coff + NBIN_PE_COFF_CHAR_OFF);
    u64 opt_off = pe_off + NBIN_PE_HDR_MIN;
    if (opt_sz < NBIN_PE_U16_SIZE || !nbin_range_ok(r->size, opt_off, (u64)opt_sz)) return 0;

    u8 opt[NBIN_PE_OPT64_DD_OFF];
    u64 hread = u64_min((u64)opt_sz, (u64)sizeof(opt));
    mem_zero(opt, sizeof(opt));
    if (!nbin_read(r, opt_off, opt, hread)) return 0;

    u16 magic = nbin_u16_le(opt);
    if (magic != NBIN_PE_MAGIC_32 && magic != NBIN_PE_MAGIC_64) return 0;
    b32 is_64 = (magic == NBIN_PE_MAGIC_64) ? 1 : 0;

    info->fmt = is_64 ? NBIN_FMT_PE32P : NBIN_FMT_PE32;
    info->is_64bit = is_64;
    info->format_label = is_64 ? STR("PE32+ (64-bit)") : STR("PE32 (32-bit)");
    info->short_fmt = is_64 ? STR("PE32+") : STR("PE32");
    info->arch = nbin_pe_arch_name(machine);
    if (hread >= NBIN_PE_OPT_ENTRY_OFF + NBIN_PE_U32_SIZE) {
        info->entry_point = (u64)nbin_u32_le(opt + NBIN_PE_OPT_ENTRY_OFF);
    }
    if (is_64 && hread >= NBIN_PE_OPT64_BASE_OFF + NBIN_PE_THUNK64_SIZE) {
        info->image_base = nbin_u64_le(opt + NBIN_PE_OPT64_BASE_OFF);
    } else if (!is_64 && hread >= NBIN_PE_OPT32_BASE_OFF + NBIN_PE_U32_SIZE) {
        info->image_base = (u64)nbin_u32_le(opt + NBIN_PE_OPT32_BASE_OFF);
    }

    u16 subsys = (hread >= NBIN_PE_OPT_SUBSYS_OFF + NBIN_PE_U16_SIZE) ? nbin_u16_le(opt + NBIN_PE_OPT_SUBSYS_OFF) : 0u;
    info->subsystem = nbin_pe_subsys_name(subsys);
    if (subsys == NBIN_PE_SUBSYS_NATIVE) info->kind = STR("System Driver");
    else if ((chars & NBIN_PE_CHAR_DLL) != 0u) info->kind = STR("Dynamic Library (DLL)");
    else info->kind = STR("Application (EXE)");

    info->sec_avail = NBIN_SEC_ASLR | NBIN_SEC_NX | NBIN_SEC_CFG | NBIN_SEC_NO_SEH | NBIN_SEC_SIGNED;
    if (is_64) info->sec_avail |= NBIN_SEC_HIGH_ASLR;
    if (hread >= NBIN_PE_OPT_DLLCH_OFF + NBIN_PE_U16_SIZE) {
        u16 dch = nbin_u16_le(opt + NBIN_PE_OPT_DLLCH_OFF);
        if ((dch & NBIN_PE_DLL_ASLR) != 0u) info->sec_flags |= NBIN_SEC_ASLR;
        if ((dch & NBIN_PE_DLL_HI_ASLR) != 0u) info->sec_flags |= NBIN_SEC_HIGH_ASLR;
        if ((dch & NBIN_PE_DLL_NX) != 0u) info->sec_flags |= NBIN_SEC_NX;
        if ((dch & NBIN_PE_DLL_CFG) != 0u) info->sec_flags |= NBIN_SEC_CFG;
        if ((dch & NBIN_PE_DLL_NO_SEH) != 0u) info->sec_flags |= NBIN_SEC_NO_SEH;
    }

    u32 dd_rva[NBIN_PE_DD_MAX];
    u32 dd_sz[NBIN_PE_DD_MAX];
    mem_zero(dd_rva, sizeof(dd_rva));
    mem_zero(dd_sz, sizeof(dd_sz));
    u64 dd_rel = is_64 ? (u64)NBIN_PE_OPT64_DD_OFF : (u64)NBIN_PE_OPT32_DD_OFF;
    u64 nrva_rel = is_64 ? (u64)NBIN_PE_OPT64_NRVA_OFF : (u64)NBIN_PE_OPT32_NRVA_OFF;
    if ((u64)opt_sz >= dd_rel && hread >= nrva_rel + NBIN_PE_U32_SIZE) {
        u32 ndd = u32_min(u32_min(nbin_u32_le(opt + nrva_rel), (u32)(((u64)opt_sz - dd_rel) / NBIN_PE_DD_SIZE)),
                          (u32)NBIN_PE_DD_MAX);
        for (u32 i = 0; i < ndd; ++i) {
            u8 db[NBIN_PE_DD_SIZE];
            if (!nbin_read(r, opt_off + dd_rel + (u64)i * NBIN_PE_DD_SIZE, db, NBIN_PE_DD_SIZE)) break;
            dd_rva[i] = nbin_u32_le(db);
            dd_sz[i] = nbin_u32_le(db + NBIN_PE_U32_SIZE);
        }
    }
    if (dd_rva[NBIN_PE_DD_SECURITY] != 0u && dd_sz[NBIN_PE_DD_SECURITY] != 0u) info->sec_flags |= NBIN_SEC_SIGNED;

    u64 sec_base = opt_off + (u64)opt_sz;
    i32 sec_lim = i32_min((i32)num_secs, NBIN_MAX_SECTIONS);
    if (sec_lim > 0) {
        info->sections = arena_push(a, NoteBinSection, sec_lim);
        for (i32 i = 0; i < sec_lim; ++i) {
            u8 sb[NBIN_PE_SEC_HDR_SIZE];
            if (!nbin_read(r, sec_base + (u64)i * NBIN_PE_SEC_HDR_SIZE, sb, NBIN_PE_SEC_HDR_SIZE)) break;
            NoteBinSection *s = &info->sections[info->section_count++];
            s->name = nbin_clone_sanitized(a, sb, NBIN_PE_SEC_NAME_LEN);
            if (s->name.len <= 0) s->name = STR("<unnamed>");
            s->vsize = (u64)nbin_u32_le(sb + NBIN_PE_SEC_VSIZE_OFF);
            s->vaddr = (u64)nbin_u32_le(sb + NBIN_PE_SEC_VADDR_OFF);
            s->raw_size = (u64)nbin_u32_le(sb + NBIN_PE_SEC_RAWSZ_OFF);
            s->raw_off = (u64)nbin_u32_le(sb + NBIN_PE_SEC_RAWOF_OFF);
            u32 sc = nbin_u32_le(sb + NBIN_PE_SEC_CHAR_OFF);
            s->perms = ((sc & NBIN_PE_SCN_MEM_R) ? NBIN_PERM_R : 0u) |
                       ((sc & NBIN_PE_SCN_MEM_W) ? NBIN_PERM_W : 0u) |
                       ((sc & NBIN_PE_SCN_MEM_X) ? NBIN_PERM_X : 0u);
            s->entropy = nbin_calc_entropy(r, s->raw_off, s->raw_size);
            if (s->entropy > NBIN_HIGH_ENTROPY_LIM) info->high_entropy_count++;
        }
    }

    nbin_pe_parse_imports(r, a, info, dd_rva[NBIN_PE_DD_IMPORT], dd_sz[NBIN_PE_DD_IMPORT]);
    nbin_pe_parse_exports(r, a, info, dd_rva[NBIN_PE_DD_EXPORT], dd_sz[NBIN_PE_DD_EXPORT]);
    info->is_dynamic = (info->lib_count > 0) ? 1 : 0;
    info->linkage = info->is_dynamic ? STR("Dynamic")
                                     : ((subsys == NBIN_PE_SUBSYS_NATIVE) ? STR("Native / No imports") : STR("Static"));
    return 1;
}

/* ---- ELF32 / ELF64 Parser ---- */

static Str nbin_elf_arch_name(u16 mach) {
    switch (mach) {
    case NBIN_EM_X86_64:    return STR("x86-64");
    case NBIN_EM_X86:       return STR("x86");
    case NBIN_EM_AARCH64:   return STR("ARM64");
    case NBIN_EM_ARM:       return STR("ARM");
    case NBIN_EM_RISCV:     return STR("RISC-V");
    case NBIN_EM_MIPS:      return STR("MIPS");
    case NBIN_EM_PPC:       return STR("PowerPC");
    case NBIN_EM_PPC64:     return STR("PowerPC64");
    case NBIN_EM_S390:      return STR("s390x");
    case NBIN_EM_LOONGARCH: return STR("LoongArch");
    default:                return STR("Unknown");
    }
}

static b32 nbin_elf_va_to_off(const NoteBinElfLoad *loads, i32 load_n, u64 fsz, u64 va, u64 *out_off) {
    for (i32 i = 0; i < load_n; ++i) {
        if (va >= loads[i].vaddr && va - loads[i].vaddr < loads[i].filesz) {
            u64 off = loads[i].offset + (va - loads[i].vaddr);
            if (off < fsz) {
                *out_off = off;
                return 1;
            }
        }
    }
    return 0;
}

static NoteBinElfShdr nbin_elf_read_shdr(const NoteBinReader *r, u64 shoff, u64 shent, i32 idx, b32 is_64, b32 be) {
    NoteBinElfShdr sh;
    mem_zero(&sh, sizeof(sh));
    u8 b[NBIN_ELF_SHDR64_SIZE];
    u64 need = is_64 ? (u64)NBIN_ELF_SHDR64_SIZE : (u64)NBIN_ELF_SHDR32_SIZE;
    if (idx < 0 || !nbin_read(r, shoff + (u64)idx * shent, b, need)) return sh;
    sh.name = nbin_u32_e(b, be);
    sh.type = nbin_u32_e(b + NBIN_PE_U32_SIZE, be);
    if (is_64) {
        sh.flags = nbin_u64_e(b + NBIN_SH64_FLAGS_OFF, be);
        sh.addr = nbin_u64_e(b + NBIN_SH64_ADDR_OFF, be);
        sh.offset = nbin_u64_e(b + NBIN_SH64_OFFSET_OFF, be);
        sh.size = nbin_u64_e(b + NBIN_SH64_SIZE_OFF, be);
        sh.link = nbin_u32_e(b + NBIN_SH64_LINK_OFF, be);
        sh.entsize = nbin_u64_e(b + NBIN_SH64_ENT_OFF, be);
    } else {
        sh.flags = (u64)nbin_u32_e(b + NBIN_SH32_FLAGS_OFF, be);
        sh.addr = (u64)nbin_u32_e(b + NBIN_SH32_ADDR_OFF, be);
        sh.offset = (u64)nbin_u32_e(b + NBIN_SH32_OFFSET_OFF, be);
        sh.size = (u64)nbin_u32_e(b + NBIN_SH32_SIZE_OFF, be);
        sh.link = nbin_u32_e(b + NBIN_SH32_LINK_OFF, be);
        sh.entsize = (u64)nbin_u32_e(b + NBIN_SH32_ENT_OFF, be);
    }
    return sh;
}

static b32 nbin_elf_read_dyn(const NoteBinReader *r, u64 off, b32 is_64, b32 be, u64 *out_tag, u64 *out_val) {
    u64 esz = is_64 ? (u64)NBIN_ELF_DYN64_SIZE : (u64)NBIN_ELF_DYN32_SIZE;
    u8 db[NBIN_ELF_DYN64_SIZE];
    if (!nbin_read(r, off, db, esz)) return 0;
    *out_tag = is_64 ? nbin_u64_e(db, be) : (u64)nbin_u32_e(db, be);
    *out_val = is_64 ? nbin_u64_e(db + NBIN_PE_THUNK64_SIZE, be) : (u64)nbin_u32_e(db + NBIN_PE_U32_SIZE, be);
    return (*out_tag != NBIN_DT_NULL) ? 1 : 0;
}

static void nbin_elf_parse_dynamic(const NoteBinReader *r, Arena *a, NoteBinInfo *info,
                                   u64 dyn_off, u64 dyn_sz, u64 dynstr_off, u64 dynstr_sz,
                                   const NoteBinElfLoad *loads, i32 load_n,
                                   b32 *out_bind_now, b32 *out_df1_pie) {
    if (dyn_sz == 0 || !nbin_range_ok(r->size, dyn_off, dyn_sz)) return;
    u64 esz = info->is_64bit ? (u64)NBIN_ELF_DYN64_SIZE : (u64)NBIN_ELF_DYN32_SIZE;
    u64 count = u64_min(dyn_sz / esz, (u64)NBIN_MAX_DYN_ENTRIES);
    u64 dt_str_va = 0;
    u64 dt_str_sz = 0;

    for (u64 i = 0; i < count; ++i) {
        u64 tag = 0;
        u64 val = 0;
        if (!nbin_elf_read_dyn(r, dyn_off + i * esz, info->is_64bit, info->is_big_endian, &tag, &val)) break;
        if (tag == NBIN_DT_STRTAB) dt_str_va = val;
        else if (tag == NBIN_DT_STRSZ) dt_str_sz = val;
        else if (tag == NBIN_DT_BIND_NOW) *out_bind_now = 1;
        else if (tag == NBIN_DT_FLAGS && (val & (u64)NBIN_DF_BIND_NOW) != 0ull) *out_bind_now = 1;
        else if (tag == NBIN_DT_FLAGS_1) {
            if ((val & (u64)NBIN_DF_1_NOW) != 0ull) *out_bind_now = 1;
            if ((val & NBIN_DF_1_PIE) != 0ull) *out_df1_pie = 1;
        }
    }

    if (dynstr_sz == 0 && dt_str_va != 0 && dt_str_sz > 0) {
        u64 mapped = 0;
        if (nbin_elf_va_to_off(loads, load_n, r->size, dt_str_va, &mapped) && nbin_range_ok(r->size, mapped, dt_str_sz)) {
            dynstr_off = mapped;
            dynstr_sz = dt_str_sz;
        }
    }
    if (dynstr_sz == 0 || !nbin_range_ok(r->size, dynstr_off, dynstr_sz)) return;

    NoteBinLib *libs = arena_push(a, NoteBinLib, NBIN_MAX_LIBS);
    i32 lib_n = 0;
    for (u64 i = 0; i < count; ++i) {
        u64 tag = 0;
        u64 val = 0;
        if (!nbin_elf_read_dyn(r, dyn_off + i * esz, info->is_64bit, info->is_big_endian, &tag, &val)) break;
        if (tag == NBIN_DT_NEEDED && lib_n < NBIN_MAX_LIBS) {
            Str s = nbin_read_cstr_bounded(r, a, dynstr_off, dynstr_sz, val);
            if (s.len > 0) libs[lib_n++] = (NoteBinLib){ s, IDX_NONE };
        } else if (tag == NBIN_DT_SONAME && info->soname.len == 0) {
            info->soname = nbin_read_cstr_bounded(r, a, dynstr_off, dynstr_sz, val);
        } else if (tag == NBIN_DT_RPATH && info->rpath.len == 0) {
            info->rpath = nbin_read_cstr_bounded(r, a, dynstr_off, dynstr_sz, val);
        } else if (tag == NBIN_DT_RUNPATH && info->runpath.len == 0) {
            info->runpath = nbin_read_cstr_bounded(r, a, dynstr_off, dynstr_sz, val);
        }
    }
    info->libs = (lib_n > 0) ? libs : 0;
    info->lib_count = lib_n;
}

static void nbin_elf_parse_syms(const NoteBinReader *r, Arena *a, NoteBinInfo *info,
                                NoteBinElfShdr sym_sh, u64 str_off, u64 str_sz) {
    u64 min_ent = info->is_64bit ? (u64)NBIN_ELF_SYM64_SIZE : (u64)NBIN_ELF_SYM32_SIZE;
    u64 esz = (sym_sh.entsize >= min_ent) ? sym_sh.entsize : min_ent;
    if (sym_sh.size < esz || !nbin_range_ok(r->size, sym_sh.offset, sym_sh.size) ||
        str_sz == 0 || !nbin_range_ok(r->size, str_off, str_sz)) {
        return;
    }

    u64 total = u64_min(sym_sh.size / esz, (u64)NBIN_MAX_SYMS_SCAN);
    NoteBinImport *imps = arena_push(a, NoteBinImport, NBIN_MAX_IMPORTS);
    NoteBinExport *exps = arena_push(a, NoteBinExport, NBIN_MAX_EXPORTS);
    i32 imp_n = 0;
    i32 exp_n = 0;
    b32 be = info->is_big_endian;

    for (u64 i = 0; i < total; ++i) {
        u8 sb[NBIN_ELF_SYM64_SIZE];
        if (!nbin_read(r, sym_sh.offset + i * esz, sb, min_ent)) break;
        u32 st_name = nbin_u32_e(sb, be);
        if (st_name == 0u) continue;
        u8 st_info = info->is_64bit ? sb[NBIN_SYM64_INFO_OFF] : sb[NBIN_SYM32_INFO_OFF];
        u16 st_shndx = info->is_64bit ? nbin_u16_e(sb + NBIN_SYM64_SHNDX_OFF, be)
                                      : nbin_u16_e(sb + NBIN_SYM32_SHNDX_OFF, be);
        u64 st_val = info->is_64bit ? nbin_u64_e(sb + NBIN_SYM64_VAL_OFF, be)
                                    : (u64)nbin_u32_e(sb + NBIN_SYM32_VAL_OFF, be);
        u8 bind = (u8)(st_info >> NBIN_ST_BIND_SHIFT);
        u8 stype = (u8)(st_info & NBIN_ST_TYPE_MASK);
        if (stype == NBIN_STT_SECTION || stype == NBIN_STT_FILE) continue;

        Str name = nbin_read_cstr_bounded(r, a, str_off, str_sz, (u64)st_name);
        if (name.len <= 0) continue;
        if (str_eq(name, STR("__stack_chk_fail")) || str_eq(name, STR("__stack_chk_guard"))) {
            info->sec_flags |= NBIN_SEC_CANARY;
        }
        if (st_shndx == 0u) {
            if (imp_n < NBIN_MAX_IMPORTS) imps[imp_n++] = (NoteBinImport){ name, STR_EMPTY, 0, 0 };
            else info->imports_truncated = 1;
        } else if (bind == NBIN_STB_GLOBAL || bind == NBIN_STB_WEAK) {
            if (exp_n < NBIN_MAX_EXPORTS) exps[exp_n++] = (NoteBinExport){ name, st_val, 0 };
            else info->exports_truncated = 1;
        }
    }
    info->imports = (imp_n > 0) ? imps : 0;
    info->import_count = imp_n;
    info->exports = (exp_n > 0) ? exps : 0;
    info->export_count = exp_n;
}

static b32 nbin_parse_elf(const NoteBinReader *r, Arena *a, NoteBinInfo *info) {
    u8 hdr[NBIN_ELF_HDR64_SIZE];
    u64 hread = u64_min(r->size, (u64)NBIN_ELF_HDR64_SIZE);
    if (r->size < NBIN_ELF_HDR32_SIZE || !nbin_read(r, 0, hdr, hread)) return 0;
    if (hdr[0] != (u8)NBIN_ELF_MAGIC0 || hdr[1] != 'E' || hdr[2] != 'L' || hdr[NBIN_BYTE3_IDX] != 'F') return 0;

    u8 cls = hdr[NBIN_ELF_CLASS_OFF];
    u8 enc = hdr[NBIN_ELF_DATA_OFF];
    if ((cls != NBIN_ELF_CLASS_32 && cls != NBIN_ELF_CLASS_64) ||
        (enc != NBIN_ELF_DATA_LE && enc != NBIN_ELF_DATA_BE)) {
        return 0;
    }
    b32 is_64 = (cls == NBIN_ELF_CLASS_64) ? 1 : 0;
    b32 be = (enc == NBIN_ELF_DATA_BE) ? 1 : 0;
    if (is_64 && r->size < NBIN_ELF_HDR64_SIZE) return 0;

    info->fmt = is_64 ? NBIN_FMT_ELF64 : NBIN_FMT_ELF32;
    info->is_64bit = is_64;
    info->is_big_endian = be;
    info->short_fmt = is_64 ? STR("ELF64") : STR("ELF32");
    if (is_64) info->format_label = be ? STR("ELF64 (Big-Endian)") : STR("ELF64 (Little-Endian)");
    else info->format_label = be ? STR("ELF32 (Big-Endian)") : STR("ELF32 (Little-Endian)");

    u16 etype = nbin_u16_e(hdr + NBIN_ELF_TYPE_OFF, be);
    info->arch = nbin_elf_arch_name(nbin_u16_e(hdr + NBIN_ELF_MACH_OFF, be));
    info->entry_point = is_64 ? nbin_u64_e(hdr + NBIN_ELF_ENTRY_OFF, be) : (u64)nbin_u32_e(hdr + NBIN_ELF_ENTRY_OFF, be);
    u64 phoff = is_64 ? nbin_u64_e(hdr + NBIN_ELF64_PHOFF_OFF, be) : (u64)nbin_u32_e(hdr + NBIN_ELF32_PHOFF_OFF, be);
    u64 shoff = is_64 ? nbin_u64_e(hdr + NBIN_ELF64_SHOFF_OFF, be) : (u64)nbin_u32_e(hdr + NBIN_ELF32_SHOFF_OFF, be);
    u16 phent = nbin_u16_e(hdr + (is_64 ? NBIN_ELF64_PHENT_OFF : NBIN_ELF32_PHENT_OFF), be);
    u16 phnum = nbin_u16_e(hdr + (is_64 ? NBIN_ELF64_PHNUM_OFF : NBIN_ELF32_PHNUM_OFF), be);
    u16 shent = nbin_u16_e(hdr + (is_64 ? NBIN_ELF64_SHENT_OFF : NBIN_ELF32_SHENT_OFF), be);
    u16 shnum = nbin_u16_e(hdr + (is_64 ? NBIN_ELF64_SHNUM_OFF : NBIN_ELF32_SHNUM_OFF), be);
    u16 shstr = nbin_u16_e(hdr + (is_64 ? NBIN_ELF64_SHSTR_OFF : NBIN_ELF32_SHSTR_OFF), be);

    ArenaTemp sc = scratch_begin(&a, 1);
    NoteBinElfLoad *loads = arena_push(sc.arena, NoteBinElfLoad, NBIN_MAX_LOAD_SEGS);
    i32 load_n = 0;
    u64 pt_dyn_off = 0;
    u64 pt_dyn_sz = 0;
    b32 has_interp = 0;
    b32 has_dynamic = 0;

    u64 min_ph = is_64 ? (u64)NBIN_ELF_PHDR64_SIZE : (u64)NBIN_ELF_PHDR32_SIZE;
    if (phoff > 0 && phnum > 0 && (u64)phent >= min_ph) {
        i32 plim = i32_min((i32)phnum, NBIN_MAX_PHDRS);
        for (i32 i = 0; i < plim; ++i) {
            u8 pb[NBIN_ELF_PHDR64_SIZE];
            if (!nbin_read(r, phoff + (u64)i * (u64)phent, pb, min_ph)) break;
            u32 ptype = nbin_u32_e(pb, be);
            u32 pflags = is_64 ? nbin_u32_e(pb + NBIN_PH64_FLAGS_OFF, be) : nbin_u32_e(pb + NBIN_PH32_FLAGS_OFF, be);
            u64 poff = is_64 ? nbin_u64_e(pb + NBIN_PH64_OFFSET_OFF, be) : (u64)nbin_u32_e(pb + NBIN_PH32_OFFSET_OFF, be);
            u64 pva = is_64 ? nbin_u64_e(pb + NBIN_PH64_VADDR_OFF, be) : (u64)nbin_u32_e(pb + NBIN_PH32_VADDR_OFF, be);
            u64 pfsz = is_64 ? nbin_u64_e(pb + NBIN_PH64_FILESZ_OFF, be) : (u64)nbin_u32_e(pb + NBIN_PH32_FILESZ_OFF, be);
            if (ptype == NBIN_PT_LOAD && load_n < NBIN_MAX_LOAD_SEGS) loads[load_n++] = (NoteBinElfLoad){ pva, poff, pfsz };
            else if (ptype == NBIN_PT_INTERP && pfsz > 0 && nbin_range_ok(r->size, poff, pfsz)) {
                has_interp = 1;
                info->interp = nbin_read_cstr_bounded(r, a, poff, pfsz, 0);
            } else if (ptype == NBIN_PT_DYNAMIC && pfsz > 0) {
                has_dynamic = 1;
                pt_dyn_off = poff;
                pt_dyn_sz = pfsz;
            } else if (ptype == NBIN_PT_GNU_STACK) {
                info->has_nx_info = 1;
                if ((pflags & (u32)NBIN_PF_X) == 0u) info->sec_flags |= NBIN_SEC_NX;
            } else if (ptype == NBIN_PT_GNU_RELRO && info->relro == NBIN_RELRO_NONE) {
                info->relro = NBIN_RELRO_PARTIAL;
            }
        }
    }

    NoteBinElfShdr dynsym_sh = {0};
    NoteBinElfShdr symtab_sh = {0};
    NoteBinElfShdr dyn_sh = {0};
    NoteBinElfShdr shstr_sh = {0};
    u64 min_sh = is_64 ? (u64)NBIN_ELF_SHDR64_SIZE : (u64)NBIN_ELF_SHDR32_SIZE;
    i32 slim = (shoff > 0 && shnum > 0 && (u64)shent >= min_sh) ? i32_min((i32)shnum, NBIN_MAX_SHDRS_SCAN) : 0;
    if (slim > 0 && (i32)shstr < slim) {
        shstr_sh = nbin_elf_read_shdr(r, shoff, (u64)shent, (i32)shstr, is_64, be);
        if (!nbin_range_ok(r->size, shstr_sh.offset, shstr_sh.size)) shstr_sh.size = 0;
    }

    if (slim > 0) {
        info->sections = arena_push(a, NoteBinSection, i32_min(slim, NBIN_MAX_SECTIONS));
        for (i32 i = 0; i < slim; ++i) {
            NoteBinElfShdr sh = nbin_elf_read_shdr(r, shoff, (u64)shent, i, is_64, be);
            if (sh.type == NBIN_SHT_DYNSYM) dynsym_sh = sh;
            else if (sh.type == NBIN_SHT_SYMTAB) symtab_sh = sh;
            else if (sh.type == NBIN_SHT_DYNAMIC) {
                dyn_sh = sh;
                has_dynamic = 1;
            }
            if (sh.type == NBIN_SHT_NULL || info->section_count >= NBIN_MAX_SECTIONS) continue;
            NoteBinSection *sec = &info->sections[info->section_count++];
            sec->name = (shstr_sh.size > 0) ? nbin_read_cstr_bounded(r, a, shstr_sh.offset, shstr_sh.size, (u64)sh.name) : STR_EMPTY;
            if (sec->name.len <= 0) sec->name = STR("<unnamed>");
            sec->vaddr = sh.addr;
            sec->vsize = sh.size;
            sec->raw_off = sh.offset;
            sec->raw_size = (sh.type == NBIN_SHT_NOBITS) ? 0 : sh.size;
            sec->perms = ((sh.flags & (u64)NBIN_SHF_ALLOC) ? NBIN_PERM_R : 0u) |
                         ((sh.flags & (u64)NBIN_SHF_WRITE) ? NBIN_PERM_W : 0u) |
                         ((sh.flags & (u64)NBIN_SHF_EXECINSTR) ? NBIN_PERM_X : 0u);
            sec->entropy = (sh.type != NBIN_SHT_NOBITS) ? nbin_calc_entropy(r, sh.offset, sh.size) : 0.0f;
            if (sec->entropy > NBIN_HIGH_ENTROPY_LIM) info->high_entropy_count++;
        }
    }

    NoteBinElfShdr dynstr_sh = {0};
    if (dynsym_sh.size > 0 && dynsym_sh.link < (u32)slim) {
        dynstr_sh = nbin_elf_read_shdr(r, shoff, (u64)shent, (i32)dynsym_sh.link, is_64, be);
    }

    b32 has_bind_now = 0;
    b32 has_df1_pie = 0;
    u64 use_dyn_off = (pt_dyn_sz > 0) ? pt_dyn_off : dyn_sh.offset;
    u64 use_dyn_sz = (pt_dyn_sz > 0) ? pt_dyn_sz : dyn_sh.size;
    if (use_dyn_sz > 0) {
        nbin_elf_parse_dynamic(r, a, info, use_dyn_off, use_dyn_sz, dynstr_sh.offset, dynstr_sh.size,
                               loads, load_n, &has_bind_now, &has_df1_pie);
    }
    if (info->relro == NBIN_RELRO_PARTIAL && has_bind_now) info->relro = NBIN_RELRO_FULL;

    if (dynsym_sh.size > 0 && dynstr_sh.size > 0) {
        nbin_elf_parse_syms(r, a, info, dynsym_sh, dynstr_sh.offset, dynstr_sh.size);
    } else if (symtab_sh.size > 0 && symtab_sh.link < (u32)slim) {
        NoteBinElfShdr sstr_sh = nbin_elf_read_shdr(r, shoff, (u64)shent, (i32)symtab_sh.link, is_64, be);
        nbin_elf_parse_syms(r, a, info, symtab_sh, sstr_sh.offset, sstr_sh.size);
    }

    info->sec_avail = NBIN_SEC_PIE | NBIN_SEC_NX | NBIN_SEC_CANARY;
    if (etype == NBIN_ET_DYN && (info->entry_point != 0ull || has_df1_pie)) info->sec_flags |= NBIN_SEC_PIE;
    if (etype == NBIN_ET_REL) info->kind = STR("Relocatable Object");
    else if (etype == NBIN_ET_EXEC) info->kind = STR("Executable");
    else if (etype == NBIN_ET_DYN) {
        b32 is_pie_exe = (info->soname.len == 0 && (has_interp || has_df1_pie)) ? 1 : 0;
        info->kind = is_pie_exe ? STR("Executable") : STR("Shared Library");
    }
    else if (etype == NBIN_ET_CORE) info->kind = STR("Core Dump");
    else info->kind = STR("Unknown");

    if (has_interp || info->lib_count > 0) {
        info->is_dynamic = 1;
        info->linkage = STR("Dynamic");
    } else if (etype == NBIN_ET_DYN && !has_interp && info->lib_count == 0) {
        info->is_dynamic = 0;
        info->linkage = (info->entry_point != 0ull || has_df1_pie) ? STR("Static PIE") : STR("Static");
    } else if (etype == NBIN_ET_REL) {
        info->is_dynamic = 0;
        info->linkage = STR("Relocatable");
    } else {
        info->is_dynamic = (has_dynamic && info->lib_count > 0) ? 1 : 0;
        info->linkage = info->is_dynamic ? STR("Dynamic") : STR("Static");
    }

    scratch_end(sc);
    return 1;
}

/* ---- Fast Bounded Printable Strings Scanner (PE, ELF & Generic Binary) ---- */

static b32 nbin_push_string(Arena *a, NoteBinString *out, i32 *io_count, b32 *io_trunc,
                            u64 run_off, const u8 *run_buf, i32 run_len, i32 run_total) {
    if (run_total < NBIN_STR_MIN_LEN) return 1;
    if (*io_count >= NBIN_MAX_STRINGS) {
        *io_trunc = 1;
        return 0;
    }
    out[*io_count].offset = run_off;
    out[*io_count].text = str_clone(a, str_make(run_buf, (isize)run_len));
    (*io_count)++;
    return 1;
}

static void nbin_scan_strings(const NoteBinReader *r, Arena *a, NoteBinInfo *info) {
    if (!r || !a || !info || r->size < (u64)NBIN_STR_MIN_LEN) return;
    u64 scan_lim = u64_min(r->size, (u64)NBIN_STR_SCAN_MAX);
    NoteBinString *out = arena_push(a, NoteBinString, NBIN_MAX_STRINGS);
    i32 count = 0;

    ArenaTemp sc = scratch_begin(&a, 1);
    u8 *chunk = r->direct ? 0 : arena_push_raw(sc.arena, u8, NBIN_CHUNK_BYTES);
    u8 run_buf[NBIN_STR_MAX_LEN];
    u64 run_off = 0;
    i32 run_len = 0;
    i32 run_total = 0;

    for (u64 pos = 0; pos < scan_lim;) {
        u64 n = u64_min((u64)NBIN_CHUNK_BYTES, scan_lim - pos);
        const u8 *buf = r->direct ? (r->direct + pos) : chunk;
        if (!r->direct && !nbin_read(r, pos, chunk, n)) break;
        for (u64 i = 0; i < n; ++i) {
            u8 b = buf[i];
            if (nbin_is_printable(b)) {
                if (run_total == 0) run_off = pos + i;
                if (run_len < NBIN_STR_MAX_LEN) run_buf[run_len++] = b;
                run_total++;
            } else {
                if (!nbin_push_string(a, out, &count, &info->strings_truncated, run_off, run_buf, run_len, run_total)) {
                    pos = scan_lim;
                    run_total = 0;
                    break;
                }
                run_len = 0;
                run_total = 0;
            }
        }
        pos += n;
    }
    (void)nbin_push_string(a, out, &count, &info->strings_truncated, run_off, run_buf, run_len, run_total);
    scratch_end(sc);
    info->strings = (count > 0) ? out : 0;
    info->string_count = count;
}

/* ---- Top-Level Binary Inspection Entrypoints ---- */

static void note_bin_parse_reader(const NoteBinReader *r, Arena *a, NoteBinInfo *out) {
    if (!out) return;
    mem_zero(out, sizeof(*out));
    if (!r || !a) return;
    out->file_size = r->size;
    if (!nbin_parse_pe(r, a, out) && !nbin_parse_elf(r, a, out)) {
        out->fmt = NBIN_FMT_UNKNOWN;
        out->format_label = STR("Raw Binary");
        out->short_fmt = STR("Binary");
        out->arch = STR("Unknown");
        out->kind = STR("Binary File");
        out->linkage = STR("Unknown");
    }
    nbin_scan_strings(r, a, out);
}

static void note_bin_parse_bytes(const u8 *data, u64 size, Arena *a, NoteBinInfo *out) {
    NoteBinReader r = { 0, data, data ? size : 0 };
    note_bin_parse_reader(&r, a, out);
}

static void note_bin_parse_doc(const NoteDoc *doc, Arena *a, NoteBinInfo *out) {
    NoteBinReader r = { doc, 0, (doc && doc->total_bytes > 0) ? (u64)doc->total_bytes : 0 };
    if (doc && doc->piece_count == 1 && doc->pieces && doc->pieces[0].off == 0 && doc->pieces[0].len == doc->total_bytes) {
        if (doc->pieces[0].src == NOTE_SRC_ORIG && doc->orig_map.data) r.direct = doc->orig_map.data;
        else if (doc->pieces[0].src == NOTE_SRC_ADD && doc->add_buf) r.direct = doc->add_buf;
    }
    note_bin_parse_reader(&r, a, out);
}
