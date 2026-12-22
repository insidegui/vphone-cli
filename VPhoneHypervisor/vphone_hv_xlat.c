#define _DARWIN_C_SOURCE
#include "vphone_hv_xlat.h"

#include <string.h>

static uint64_t sign_extend_address(uint64_t address) {
    const uint64_t sign = UINT64_C(1) << 55;
    return ((address & ((sign << 1) - 1)) ^ sign) - sign;
}

bool vphone_xlat_emulate_mte(uint32_t insn, uint64_t rn, uint64_t rm, uint64_t sp,
                            uint64_t *pstate, uint64_t *result, bool *write_sp) {
    const uint64_t tag_mask = UINT64_C(15) << 56;
    const uint32_t op = insn & 0xffe0fc00U;
    if (((insn >> 5) & 31U) == 31U) rn = sp;

    // With allocation tag access disabled the Arm Choose*OrZero helpers
    // select tag zero. The rest of the top byte remains part of the result.
    if ((insn & 0xbfc0c000U) == 0x91800000U || op == 0x9ac01000U) {
        if (op != 0x9ac01000U) { // ADDG / SUBG, immediate in 16-byte granules
            uint64_t offset = ((insn >> 16) & 63U) * 16U;
            rn = (insn & (1U << 30)) ? rn - offset : rn + offset;
        }
        *result = rn & ~tag_mask; // IRG has no address offset
        *write_sp = (insn & 31U) == 31U;
    } else if (op == 0x9ac01400U) { // GMI
        *result = rm | (UINT64_C(1) << ((rn >> 56) & 15U));
        *write_sp = false;
    } else if (op == 0x9ac00000U || op == 0xbac00000U) { // SUBP / SUBPS
        uint64_t a = sign_extend_address(rn);
        uint64_t b = sign_extend_address(((insn >> 16) & 31U) == 31U ? sp : rm);
        *result = a - b;
        *write_sp = false;
        if (op == 0xbac00000U) {
            // Two sign-extended 56-bit operands cannot overflow signed 64 bits.
            uint64_t nzcv = ((*result >> 63) << 3) | ((*result == 0) << 2) | ((a >= b) << 1);
            *pstate = (*pstate & ~(UINT64_C(15) << 28)) | (nzcv << 28);
        }
    } else {
        return false;
    }
    return true;
}

bool vphone_xlat_emulate_cssc(uint32_t insn, uint64_t rn, uint64_t rm, uint64_t *result) {
    const unsigned width = (insn >> 31) ? 64 : 32;
    const uint64_t mask = width == 64 ? UINT64_MAX : UINT32_MAX;
    const uint64_t sign = UINT64_C(1) << (width - 1);
    rn &= mask;

    // Data processing (one source). Unsigned negation also handles INT_MIN.
    switch (insn & 0x7ffffc00U) {
    case 0x5ac01800U: // CTZ
        *result = rn ? (unsigned)__builtin_ctzll(rn) : width;
        return true;
    case 0x5ac01c00U: // CNT
        *result = __builtin_popcountll(rn);
        return true;
    case 0x5ac02000U: // ABS
        *result = (rn & sign) ? (-rn & mask) : rn;
        return true;
    }

    // SMAX, UMAX, SMIN, UMIN share the same two-bit operation field.
    unsigned op;
    if ((insn & 0x7fe0f000U) == 0x1ac06000U) {
        op = (insn >> 10) & 3U;
    } else if ((insn & 0x7ff00000U) == 0x11c00000U) {
        op = (insn >> 18) & 3U;
        rm = (insn >> 10) & 0xffU;
        if (!(op & 1U) && (rm & 0x80U)) rm |= ~UINT64_C(0xff);
    } else {
        return false;
    }
    rm &= mask;
    // Flipping the sign bit maps signed order to unsigned order at either width.
    const uint64_t bias = (op & 1U) ? 0 : sign;
    const bool minimum = (op & 2U) != 0;
    const bool less = (rn ^ bias) < (rm ^ bias);
    *result = (less == minimum) ? rn : rm;
    return true;
}

enum {
    VP_XLAT_PACIASP    = 0xD503233FU,
    VP_XLAT_PACIBSP    = 0xD503237FU,
    VP_XLAT_AUTIASP    = 0xD50323BFU,
    VP_XLAT_AUTIBSP    = 0xD50323FFU,
    VP_XLAT_RETAA      = 0xD65F0BFFU,
    VP_XLAT_RETAB      = 0xD65F0FFFU,
    VP_XLAT_AUTIA1716  = 0xD503219FU,
    VP_XLAT_AUTIB1716  = 0xD50321DFU,
    VP_XLAT_MRS_SPRR0  = 0xD53EF1A0U,
    VP_XLAT_MRS_SCXT0  = 0xD53BD0E0U,
};

static inline bool lower_fixed_pac(uint32_t insn, uint32_t *rep) {
    switch (insn) {
    case 0xDAC1A3FEU: /* PACIASPPC */
    case 0xDAC183FEU: /* PACNBIASPPC */
        *rep = VP_XLAT_PACIASP;
        return true;
    case 0xDAC1A7FEU: /* PACIBSPPC */
    case 0xDAC187FEU: /* PACNBIBSPPC */
        *rep = VP_XLAT_PACIBSP;
        return true;
    case 0xDAC1BBFEU: /* AUTIA171615 */
        *rep = VP_XLAT_AUTIA1716;
        return true;
    case 0xDAC1BFFEU: /* AUTIB171615 */
        *rep = VP_XLAT_AUTIB1716;
        return true;
    default:
        return false;
    }
}

static inline bool lower_pc_pac(uint32_t insn, uint32_t *rep) {
    switch (insn & 0xFFE0001FU) {
    case 0xF380001FU: /* AUTIASPPCi */
        *rep = VP_XLAT_AUTIASP;
        return true;
    case 0xF3A0001FU: /* AUTIBSPPCi */
        *rep = VP_XLAT_AUTIBSP;
        return true;
    case 0x5500001FU: /* RETAASPPCi */
        *rep = VP_XLAT_RETAA;
        return true;
    case 0x5520001FU: /* RETABSPPCi */
        *rep = VP_XLAT_RETAB;
        return true;
    default:
        break;
    }
    switch (insn & 0xFFFFFC1FU) {
    case 0xDAC1901EU: /* AUTIASPPCr */
        *rep = VP_XLAT_AUTIASP;
        return true;
    case 0xDAC1941EU: /* AUTIBSPPCr */
        *rep = VP_XLAT_AUTIBSP;
        return true;
    default:
        break;
    }
    switch (insn & 0xFFFFFFE0U) {
    case 0xD65F0BE0U: /* RETAASPPCr */
        *rep = VP_XLAT_RETAA;
        return true;
    case 0xD65F0FE0U: /* RETABSPPCr */
        *rep = VP_XLAT_RETAB;
        return true;
    default:
        return false;
    }
}

static inline bool lower_checked_add_sub(uint32_t insn, uint32_t *rep) {
    uint32_t fixed = insn & 0xFFE0E000U;
    bool sub;
    if (fixed == 0x9A002000U) sub = false;      /* ADDPT */
    else if (fixed == 0xDA002000U) sub = true;  /* SUBPT */
    else return false;

    uint32_t rd = insn & 31U;
    uint32_t rn = (insn >> 5) & 31U;
    uint32_t shift = (insn >> 10) & 7U;
    uint32_t rm = (insn >> 16) & 31U;
    if (rd == 31U || rn == 31U) {
        if (shift > 4U) return false;
        *rep = (sub ? 0xCB206000U : 0x8B206000U) | (rm << 16) | (shift << 10) | (rn << 5) | rd;
    } else {
        *rep = (sub ? 0xCB000000U : 0x8B000000U) | (rm << 16) | (shift << 10) | (rn << 5) | rd;
    }
    return true;
}

static inline bool lower_checked_madd_sub(uint32_t insn, uint32_t *rep) {
    uint32_t fixed = insn & 0xFFE08000U;
    bool sub;
    if (fixed == 0x9B600000U) sub = false;      /* MADDPT */
    else if (fixed == 0x9B608000U) sub = true;  /* MSUBPT */
    else return false;

    *rep = (sub ? 0x9B008000U : 0x9B000000U) | (insn & 0x001F7FFFU);
    return true;
}

bool vphone_xlat_lower_x1_insn(uint32_t insn, uint32_t *out_replacement) {
    if (!out_replacement) return false;
    return lower_fixed_pac(insn, out_replacement) ||
           lower_pc_pac(insn, out_replacement) ||
           lower_checked_add_sub(insn, out_replacement) ||
           lower_checked_madd_sub(insn, out_replacement);
}

static inline bool is_pac_epilogue(uint32_t insn, size_t *distance, bool *key_b) {
    switch (insn & 0xFFE0001FU) {
    case 0x5500001FU: /* RETAASPPCi */
    case 0xF380001FU: /* AUTIASPPCi */
        *key_b = false;
        break;
    case 0x5520001FU: /* RETABSPPCi */
    case 0xF3A0001FU: /* AUTIBSPPCi */
        *key_b = true;
        break;
    default:
        return false;
    }
    *distance = (size_t)((insn >> 5) & 0xFFFFU);
    return true;
}

static inline bool is_pac_prologue(uint32_t insn, bool key_b) {
    if (key_b) return insn == 0xDAC1A7FEU || insn == 0xDAC187FEU;
    return insn == 0xDAC1A3FEU || insn == 0xDAC183FEU;
}

size_t vphone_xlat_lower_x1_page(
    const uint32_t *orig_words,
    uint32_t *copy_words,
    size_t count,
    size_t fault_word_idx,
    bool also_sprr_scxtnum0
) {
    if (!orig_words || !copy_words || count == 0U) return 0U;
    size_t rewrites = 0U;

    /* 1. Lower the exact faulting instruction word first. */
    if (fault_word_idx < count) {
        uint32_t rep = 0U;
        if (copy_words[fault_word_idx] == orig_words[fault_word_idx] &&
            vphone_xlat_lower_x1_insn(orig_words[fault_word_idx], &rep)) {
            copy_words[fault_word_idx] = rep;
            rewrites++;
        }
    }

    /* 2. Lower all verified paired PAuth_LR prologue/epilogue pairs on this page
     * (and any SPRR_PERM_EL0 reads if SCXTNUM_EL0 is active). */
    for (size_t i = 0; i < count; i++) {
        uint32_t w = orig_words[i];
        if (also_sprr_scxtnum0 && (w & ~0x1FU) == VP_XLAT_MRS_SPRR0 && copy_words[i] == w) {
            copy_words[i] = VP_XLAT_MRS_SCXT0 | (w & 0x1FU);
            rewrites++;
            continue;
        }
        size_t dist = 0U;
        bool key_b = false;
        if (is_pac_epilogue(w, &dist, &key_b) && dist > 0U && dist <= i &&
            is_pac_prologue(orig_words[i - dist], key_b)) {
            uint32_t rep = 0U;
            if (copy_words[i] == w && vphone_xlat_lower_x1_insn(w, &rep)) {
                copy_words[i] = rep;
                rewrites++;
            }
            size_t pidx = i - dist;
            if (copy_words[pidx] == orig_words[pidx] && vphone_xlat_lower_x1_insn(orig_words[pidx], &rep)) {
                copy_words[pidx] = rep;
                rewrites++;
            }
        }
    }
    return rewrites;
}

static inline uint8_t gf2p8_mul_byte(uint8_t a, uint8_t b) {
    uint8_t p = 0U;
    for (int bit = 0; bit < 8; bit++) {
        uint8_t mask = (uint8_t)-(b & 1U);
        p ^= (uint8_t)(a & mask);
        uint8_t hi = (uint8_t)-(a >> 7);
        a = (uint8_t)((a << 1) ^ (0x1BU & hi));
        b >>= 1;
    }
    return p;
}

bool vphone_xlat_emulate_gfni(uint32_t insn, uint8_t vd[16], const uint8_t vn[16]) {
    if (!vd || !vn || !vphone_xlat_is_gfni_insn(insn)) return false;
    uint8_t out[16];
    if ((insn & 0x00000400U) != 0U) {
        /* GF2P8MULB */
        for (size_t i = 0; i < 16U; i++) {
            out[i] = gf2p8_mul_byte(vd[i], vn[i]);
        }
    } else {
        /* GF2P8AFFINEQB (imm8 = 0) */
        for (size_t lane = 0; lane < 2U; lane++) {
            size_t base = lane * 8U;
            for (size_t b = 0; b < 8U; b++) {
                uint8_t x = vd[base + b];
                uint8_t res = 0U;
                for (size_t r = 0; r < 8U; r++) {
                    uint8_t p = (uint8_t)__builtin_parity((unsigned)(x & vn[base + r]));
                    res |= (uint8_t)(p << (7U - r));
                }
                out[base + b] = res;
            }
        }
    }
    memcpy(vd, out, 16U);
    return true;
}
