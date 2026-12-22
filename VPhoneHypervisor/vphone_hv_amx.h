#pragma once

#include <stdbool.h>
#include <stdint.h>

// One private register file per AP. No guest operand is a host pointer.
typedef struct {
    bool active;
    float x[8][16], y[8][16], z[64][16];
} vphone_amx_t;

// Only a bounded, writable, identity-mapped guest RAM range may be supplied.
// Pass NULL when no such range exists. Unsupported operations return false.
bool vphone_amx_exec(vphone_amx_t *state, uint32_t insn, uint64_t operand,
                     uint8_t *ram, uint64_t base, uint64_t size);
