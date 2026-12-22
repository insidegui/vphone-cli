#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/*
 * ARM64 instruction translation and emulation for VPhoneHypervisor.
 */

/* Scalar FEAT_CSSC. Pass zero for ZR. Non-CSSC words leave result untouched. */
bool vphone_xlat_emulate_cssc(uint32_t insn, uint64_t rn, uint64_t rm, uint64_t *result);

// TCO touches PSTATE[25]. Its immediate form is also the first instruction
// of some synchronous vectors, so it must be translated before execution.
enum {
    VP_TCO_READ = 0x5100, VP_TCO_WRITE = 0x5120, VP_TCO_CLEAR = 0x5140, VP_TCO_SET = 0x5141
};

static inline uint32_t vphone_xlat_tco_hvc(uint32_t insn) {
    if ((insn & 0xfffffeffU) == 0xd503409fU) return VP_TCO_CLEAR + ((insn >> 8) & 1U);
    if ((insn & 0xffdfffe0U) == 0xd51b42e0U)
        return ((insn & (1U << 21)) ? VP_TCO_READ : VP_TCO_WRITE) + (insn & 31U);
    return 0;
}

// Register operations with allocation tag access disabled. GPR inputs use
// zero for XZR. SP is the interrupted mode's stack pointer.
bool vphone_xlat_emulate_mte(uint32_t insn, uint64_t rn, uint64_t rm, uint64_t sp,
                            uint64_t *pstate, uint64_t *result, bool *write_sp);

/* Lowers a single ARM64E_X1 (FEAT_PAuth_LR / FEAT_CPA) instruction word to its
 * plain arm64e equivalent. Returns true if lowered, false otherwise. */
bool vphone_xlat_lower_x1_insn(uint32_t insn, uint32_t *out_replacement);

/* Lowers all verified paired PAuth_LR (PAC*SPPC <-> AUT/RET*SPPCi) sites within
 * a 16 KiB code page (`count` 32-bit words) plus the faulting instruction at
 * `fault_word_idx` (if < count). Optionally also rewrites MRS SPRR_PERM_EL0 ->
 * MRS SCXTNUM_EL0 on the same page. Returns number of words rewritten. */
size_t vphone_xlat_lower_x1_page(
    const uint32_t *orig_words,
    uint32_t *copy_words,
    size_t count,
    size_t fault_word_idx,
    bool also_sprr_scxtnum0
);

/* Apple Silicon proprietary GF(2^8) SIMD instructions (0x00201800..0x00201FFF):
 *   0x00201800 | (rn << 5) | rd : GF2P8AFFINEQB (imm8 = 0)
 *   0x00201C00 | (rn << 5) | rd : GF2P8MULB (mod x^8 + x^4 + x^3 + x + 1) */
static inline bool vphone_xlat_is_gfni_insn(uint32_t insn) {
    return (insn & 0xFFFFF800U) == 0x00201800U;
}

/* Emulates Apple GF2P8AFFINEQB / GF2P8MULB on 16-byte SIMD vectors (in-place on vd). */
bool vphone_xlat_emulate_gfni(uint32_t insn, uint8_t vd[16], const uint8_t vn[16]);
