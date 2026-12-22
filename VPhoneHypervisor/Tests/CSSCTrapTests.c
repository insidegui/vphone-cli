#define _DARWIN_C_SOURCE
#include "../vphone_hv_main_internal.h"
#include <assert.h>
#include <stdlib.h>
#include <stdio.h>

extern const uint32_t cssc_register[2][7], cssc_other[7], cssc_zero[2];
static vphone_hv_ap_cpu_t cpu;
static vphone_hv_vmm_ctx_t ctx;
static uint64_t gprs[31], pc, cpsr, spsr, esr, elr, vbar;
static unsigned writes;

// The test executable supplies the register file. With SCTLR.M clear, the
// VMM fetches the instruction directly from our single word of guest RAM.
hv_return_t hv_vcpu_get_reg(hv_vcpu_t vcpu, hv_reg_t reg, uint64_t *value) {
    assert(vcpu == cpu.vcpu && reg <= HV_REG_X30);
    *value = gprs[reg - HV_REG_X0];
    return HV_SUCCESS;
}

hv_return_t hv_vcpu_set_reg(hv_vcpu_t vcpu, hv_reg_t reg, uint64_t value) {
    assert(vcpu == cpu.vcpu);
    ++writes;
    if (reg == HV_REG_PC) pc = value;
    else if (reg == HV_REG_CPSR) cpsr = value;
    else { assert(reg <= HV_REG_X30); gprs[reg - HV_REG_X0] = value; }
    return HV_SUCCESS;
}

hv_return_t hv_vcpu_get_sys_reg(hv_vcpu_t vcpu, hv_sys_reg_t reg, uint64_t *value) {
    assert(vcpu == cpu.vcpu);
    switch (reg) {
    case HV_SYS_REG_SCTLR_EL1: *value = 0; break;
    case HV_SYS_REG_VBAR_EL1: *value = vbar; break;
    case HV_SYS_REG_SPSR_EL1: *value = spsr; break;
    case HV_SYS_REG_ESR_EL1: *value = esr; break;
    case HV_SYS_REG_ELR_EL1: *value = elr; break;
    default: return HV_ERROR;
    }
    return HV_SUCCESS;
}

static bool trap(uint32_t slot) {
    return vphone_hv_handle_hvc(&ctx, cpu.vcpu, 0x47e0U + slot, vbar + slot * 128 + 4);
}

int main(void) {
    vphone_hv_t_cpu = &cpu;
    vbar = vphone_hv_g_dram_base + 0x800;
    uint32_t word = cssc_register[1][6];
    vphone_hv_g_ram = (uint8_t *)&word;
    vphone_hv_g_dram_size = sizeof(word);
    elr = vphone_hv_g_dram_base;
    esr = 1ULL << 25;
    spsr = 0xa00003c4;

    // Disabled, wrong vector, inconsistent saved state and unrelated opcodes.
    unsetenv("VPHONE_HV_EXPERIMENTAL_CSSC");
    assert(!trap(0));
    setenv("VPHONE_HV_EXPERIMENTAL_CSSC", "1", 1);
    assert(!trap(1) && !trap(8) && !trap(4));
    assert(!vphone_hv_handle_hvc(&ctx, cpu.vcpu, 0x47e0, vbar));
    esr = 0;
    assert(!trap(0));
    esr = 1ULL << 25;
    elr += 4;
    assert(!trap(0));
    elr -= 4;
    word = cssc_other[5];
    assert(!trap(0));
    assert(cpu.cssc_cnt == 0 && writes == 0);

    // EL1t, aliased destination (umin x8, x11, x8) and saved flags.
    word = cssc_register[1][6];
    gprs[8] = 43; gprs[11] = 42;
    assert(trap(0));
    assert(gprs[8] == 42 && gprs[11] == 42 && pc == elr + 4 && cpsr == spsr && writes == 3);

    // EL1h, zero extension, zero source and discarded result.
    spsr |= 1;
    word = cssc_register[0][6];
    gprs[1] = 0x100000011ULL; gprs[2] = 0x200000021ULL;
    assert(trap(4) && gprs[0] == 0x11 && pc == elr + 4 && cpsr == spsr);
    word = cssc_zero[0];
    assert(trap(4) && gprs[0] == 0 && writes == 9);
    word = cssc_zero[1];
    assert(trap(4) && writes == 11 && cpu.cssc_cnt == 4);
    puts("CSSC exception and register tests passed");
}
