#include "../vphone_hv_xlat.h"

#include <assert.h>
#include <stdio.h>

extern const uint32_t cssc_register[2][7], cssc_immediate[256][2][4], cssc_other[7];

static void check(uint32_t insn, uint64_t a, uint64_t b, uint64_t expected) {
    uint64_t result;
    assert(vphone_xlat_emulate_cssc(insn, a, b, &result));
    assert(result == expected);
}

static void check_width(unsigned wide, uint64_t a, uint64_t b) {
    const uint32_t *reg = cssc_register[wide];
    unsigned width = wide ? 64 : 32;
    uint64_t x = wide ? a : (uint32_t)a, y = wide ? b : (uint32_t)b;
    int64_t sx = wide ? (int64_t)a : (int32_t)a, sy = wide ? (int64_t)b : (int32_t)b;
    unsigned count = 0, trailing = width;
    for (unsigned bit = 0; bit < width; bit++) {
        if ((x >> bit) & 1) {
            if (!count) trailing = bit;
            count++;
        }
    }
    check(reg[0], a, b, sx < 0 ? 0 - (uint64_t)sx : x);
    check(reg[1], a, b, count);
    check(reg[2], a, b, trailing);
    check(reg[3], a, b, sx > sy ? x : y);
    check(reg[4], a, b, x > y ? x : y);
    check(reg[5], a, b, sx < sy ? x : y);
    check(reg[6], a, b, x < y ? x : y);

    for (unsigned i = 0; i < 256; i++) {
        const uint32_t *imm = cssc_immediate[i][wide];
        int64_t s = (int)i - 128;
        uint64_t bits = wide ? (uint64_t)s : (uint32_t)s;
        check(imm[0], a, b, sx > s ? x : bits);
        check(imm[1], a, b, x > i ? x : i);
        check(imm[2], a, b, sx < s ? x : bits);
        check(imm[3], a, b, x < i ? x : i);
    }
}

int main(void) {
    const uint64_t values[] = {
        0, 1, 127, 128, 255, 256, INT32_MAX, UINT32_C(0x80000000), UINT32_MAX,
        UINT64_C(0xeeeeeeee00000000), INT64_MAX, UINT64_C(1) << 63, UINT64_MAX
    };
    const size_t n = sizeof(values) / sizeof(values[0]);
    for (size_t i = 0; i < n; i++)
        for (size_t j = 0; j < n; j++)
            for (unsigned wide = 0; wide < 2; wide++)
                check_width(wide, values[i], values[j]);

    for (size_t i = 0; i < sizeof(cssc_other) / sizeof(cssc_other[0]); i++) {
        uint64_t result = 42;
        assert(!vphone_xlat_emulate_cssc(cssc_other[i], 1, 2, &result));
        assert(result == 42);
    }
    puts("CSSC register, immediate and non-CSSC cases passed");
    return 0;
}
