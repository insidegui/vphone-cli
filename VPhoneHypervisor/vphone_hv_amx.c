#include "vphone_hv_amx.h"

#include <math.h>
#include <string.h>

// Apple AMX instruction layouts: https://github.com/corsix/amx
// This research subset implements single-row transfers and aligned FP32
// outer products. Reject other modes rather than silently dropping modifiers.
bool vphone_amx_exec(vphone_amx_t *state, uint32_t insn, uint64_t operand,
                     uint8_t *ram, uint64_t base, uint64_t size) {
    if ((insn & 0xfffffc00U) != 0x00201000U) return false;
    unsigned op = (insn >> 5) & 31U;
    if (op == 17) { // SET / CLR use an immediate, not a GPR
        unsigned arg = insn & 31U;
        if (arg > 1 || state->active != (arg == 1)) return false;
        memset(state, 0, sizeof(*state));
        state->active = (arg == 0);
        return true;
    }
    if (!state->active) return false;
    if (op <= 5) { // LDX, LDY, STX, STY, LDZ, STZ
        unsigned row = operand >> 56;
        if (row >= (op < 4 ? 8U : 64U)) return false;
        uint64_t addr = operand & UINT64_C(0x00ffffffffffffff);
        size_t len = sizeof(state->x[0]);
        if (!ram || addr < base || len > size || addr - base > size - len) return false;
        uint8_t *ptr = ram + (addr - base);
        float *reg = op >= 4 ? state->z[row] : (op & 1U) ? state->y[row] : state->x[row];
        if (op == 2 || op == 3 || op == 5) memcpy(ptr, reg, len);
        else memcpy(reg, ptr, len);
        return true;
    }
    if (op == 12) { // FMA32 matrix mode, all lanes, no input conversions
        const uint64_t fields = (3ULL << 20) | (7ULL << 16) | (7ULL << 6);
        if (operand & ~fields) return false;
        const float *x = state->x[(operand >> 16) & 7U];
        const float *y = state->y[(operand >> 6) & 7U];
        unsigned plane = (operand >> 20) & 3U;
        for (unsigned j = 0; j < 16; j++) {
            float *z = state->z[4 * j + plane];
            for (unsigned i = 0; i < 16; i++) z[i] = fmaf(x[i], y[j], z[i]);
        }
        return true;
    }
    return false;
}
