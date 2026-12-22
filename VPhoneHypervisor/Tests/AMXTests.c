#include "../vphone_hv_amx.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

#define AMX(op, reg) (0x00201000U | ((op) << 5) | (reg))
#define ROW(i) ((uint64_t)(i) << 56)
static const uint64_t base = 0x80000000;
static float ram[3][16];

static bool step(vphone_amx_t *state, uint32_t insn, uint64_t operand) {
    return vphone_amx_exec(state, insn, operand, (uint8_t *)ram, base, sizeof(ram));
}

int main(void) {
    vphone_amx_t a = {0}, b = {0};
    const uint32_t set = AMX(17, 0), clear = AMX(17, 1);
    assert(!step(&a, 0, 0) && !step(&a, AMX(0, 1), base));
    assert(step(&a, set, 0) && !step(&a, set, 0));
    assert(!step(&a, AMX(17, 2), 0) && !step(&a, AMX(11, 0), 0));
    assert(!step(&a, AMX(0, 0), ROW(8) | base));
    assert(!step(&a, AMX(5, 0), ROW(64) | base));
    assert(!step(&a, AMX(0, 0), base - 1));
    assert(!step(&a, AMX(5, 0), base + sizeof(ram) - 63));
    assert(!vphone_amx_exec(&a, AMX(0, 0), base, (uint8_t *)ram, base, 63));
    assert(!vphone_amx_exec(&a, AMX(5, 0), base, NULL, base, sizeof(ram)));
    assert(!step(&a, AMX(12, 0), 1));        // unaligned offset
    assert(!step(&a, AMX(12, 0), 1ULL << 63)); // vector mode

    for (unsigned i = 0; i < 16; ++i) {
        ram[0][i] = i + 1;
        ram[1][i] = 16 - i;
    }
    assert(step(&a, AMX(0, 0), ROW(7) | base));
    assert(step(&a, AMX(1, 1), ROW(5) | (base + 64)));
    assert(step(&a, AMX(2, 2), ROW(7) | (base + 128)));
    assert(!memcmp(ram[0], ram[2], 64));
    assert(step(&a, AMX(3, 2), ROW(5) | (base + 128)));
    assert(!memcmp(ram[1], ram[2], 64));
    assert(step(&a, AMX(4, 0), ROW(63) | base));
    uint64_t operand = (3U << 20) | (7U << 16) | (5U << 6);
    assert(step(&a, AMX(12, 3), operand));
    assert(step(&a, AMX(12, 3), operand));
    for (unsigned j = 0; j < 16; j++) {
        assert(step(&a, AMX(5, 2), ROW(4 * j + 3) | (base + 128)));
        for (unsigned i = 0; i < 16; i++) {
            float initial = j == 15 ? ram[0][i] : 0;
            assert(ram[2][i] == initial + 2 * ram[0][i] * ram[1][j]);
            assert(a.z[4 * j][i] == 0);
        }
    }
    assert(!b.active && step(&b, set, 0));
    assert(b.z[63][0] == 0 && a.z[63][0] == 3);
    assert(step(&a, clear, 0) && !a.active && b.active);
    assert(!step(&a, AMX(12, 3), operand));
    assert(step(&a, set, 0) && !memcmp(a.z, b.z, sizeof(a.z)));
    assert(a.x[7][0] == 0 && a.y[5][0] == 0);
    puts("AMX state, row transfers, FP32 outer products and bounds tests passed");
}
