#include "../vphone_hv_xlat.h"
#include <assert.h>
#include <stdio.h>

extern const uint32_t mte_tco[6], mte_register[10], mte_other[10];

static void check(unsigned i, uint64_t a, uint64_t b, uint64_t sp, uint64_t expected, unsigned flags) {
    uint64_t pstate = 0xf00003c4U, result = 0;
    bool write_sp = false;
    assert(vphone_xlat_emulate_mte(mte_register[i], a, b, sp, &pstate, &result, &write_sp));
    assert(result == expected);
    assert(write_sp == (i == 6 || i == 7));
    assert(pstate == ((flags << 28) | 0x3c4U));
}

int main(void) {
    const uint32_t expected[] = {VP_TCO_CLEAR, VP_TCO_SET, VP_TCO_READ + 9,
                                 VP_TCO_WRITE + 10, VP_TCO_WRITE + 31, VP_TCO_READ + 31};
    for (size_t i = 0; i < sizeof(expected) / sizeof(expected[0]); i++)
        assert(vphone_xlat_tco_hvc(mte_tco[i]) == expected[i]);

    for (unsigned tag = 0; tag < 16; tag++) {
        uint64_t base = UINT64_C(0xa000000000001000);
        uint64_t tagged = base | ((uint64_t)tag << 56);
        check(0, tagged, 0, 0, base + 1008, 15);
        check(1, tagged, 0, 0, base - 16, 15);
        check(2, tagged, 0xffff, 0, base, 15);
        check(3, tagged, base, 0, base | (1ULL << tag), 15);
        check(4, tagged, base, 0, 0, 15);
        check(5, tagged, base, 0, 0, 6);
        check(6, 0, 0, tagged, base + 32, 15);
        check(7, 0, 0, tagged, base, 15);
        check(8, 0, 0, tagged, 1ULL << tag, 15);
        check(9, tagged, 0, base + 1, UINT64_MAX, 8);
    }
    // Opposite signs after sign-extending bit 55. Carry is unsigned.
    uint64_t neg = 1ULL << 55;
    check(5, neg, neg - 1, 0, 1 - (1ULL << 56), 10);
    check(5, neg - 1, neg, 0, (1ULL << 56) - 1, 0);
    check(5, 4, 3, 0, 1, 2);
    for (size_t i = 0; i < sizeof(mte_other) / sizeof(mte_other[0]); i++) {
        uint64_t pstate = 1, result = 2;
        bool write_sp = true;
        assert(!vphone_xlat_tco_hvc(mte_other[i]));
        assert(!vphone_xlat_emulate_mte(mte_other[i], 3, 4, 5, &pstate, &result, &write_sp));
        assert(pstate == 1 && result == 2 && write_sp);
    }
    puts("MTE register, flag and non-match cases passed");
}
