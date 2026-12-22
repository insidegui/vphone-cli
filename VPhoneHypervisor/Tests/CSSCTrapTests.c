#define _DARWIN_C_SOURCE
#include "../vphone_hv_main_internal.h"
#include "../vphone_hv_xlat.h"
#include <assert.h>
#include <stdlib.h>
#include <stdio.h>

extern const uint32_t cssc_register[2][7], cssc_other[7], cssc_zero[2];
extern const uint32_t mte_tco[6], mte_register[10], mte_other[10];
extern const uint32_t mte_sysreg[11];
static vphone_hv_ap_cpu_t cpu;
static vphone_hv_vmm_ctx_t ctx;
static uint64_t gprs[31], pc, cpsr, spsr, esr, elr, vbar, sp0, sp1;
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
    case HV_SYS_REG_SP_EL0: *value = sp0; break;
    case HV_SYS_REG_SP_EL1: *value = sp1; break;
    default: return HV_ERROR;
    }
    return HV_SUCCESS;
}

hv_return_t hv_vcpu_set_sys_reg(hv_vcpu_t vcpu, hv_sys_reg_t reg, uint64_t value) {
    assert(vcpu == cpu.vcpu);
    if (reg == HV_SYS_REG_SP_EL0) sp0 = value;
    else if (reg == HV_SYS_REG_SP_EL1) sp1 = value;
    else return HV_ERROR;
    return HV_SUCCESS;
}

static bool trap(uint32_t slot) {
    return vphone_hv_handle_hvc(&ctx, cpu.vcpu, 0x47e0U + slot, vbar + slot * 128 + 4);
}

static bool tco(unsigned i, uint64_t next_pc) {
    return vphone_hv_handle_hvc(&ctx, cpu.vcpu, vphone_xlat_tco_hvc(mte_tco[i]), next_pc);
}

static void test_mte_vectors(uint32_t *word) {
    // TCO is per-vCPU. A direct HVC already points at the next instruction.
    uint64_t previous = pc;
    assert(!tco(1, pc));
    vphone_hv_g_emulate_mte = true;
    cpu.gxf.guarded = 1;
    assert(!tco(1, pc));
    cpu.gxf.guarded = 0;
    assert(tco(1, pc) && cpu.tco);
    assert(tco(2, pc) && gprs[9] == (1U << 25));
    gprs[10] = ~(1ULL << 25);
    assert(tco(3, pc) && !cpu.tco);
    assert(tco(1, pc) && tco(4, pc) && !cpu.tco);
    assert(tco(5, pc) && pc == previous);

    // A handled exception resumes the interrupted code with TCO intact.
    assert(tco(1, pc));
    *word = cssc_register[1][6];
    spsr = 0xa00003c4;
    gprs[8] = 3;
    gprs[11] = 1;
    assert(tco(0, vbar + 4) && cpu.tco && gprs[8] == 1 && cpu.cssc_cnt == 5);
    unsetenv("VPHONE_HV_EXPERIMENTAL_CSSC");
    *word = mte_register[6];
    sp0 = 32;
    sp1 = 64;
    assert(tco(0, vbar + 4) && sp0 == 64 && sp1 == 64);
    spsr |= 1;
    assert(tco(0, vbar + 0x204) && sp0 == 64 && sp1 == 96);
    assert(cpu.mte_reg_cnt == 2 && cpu.tco && pc == elr + 4);

    // An unsupported tag store must continue in the original vector.
    unsigned before = writes;
    *word = mte_other[8];
    assert(tco(0, vbar + 0x204) && !cpu.tco && writes == before);
    assert(cpu.mte_reg_cnt == 2 && cpu.mte_vector_cnt == 4);
}

static void test_mte_sysregs(uint32_t *word) {
    unsigned before = writes;
    *word = mte_sysreg[0];
    gprs[8] = UINT64_MAX;
    vphone_hv_g_emulate_mte = false;
    assert(!trap(4));
    vphone_hv_g_emulate_mte = true;
    assert(!trap(8) && !trap(0));
    *word = mte_sysreg[10]; // SCTLR_EL1
    assert(!trap(4) && writes == before && cpu.mte_sysreg_cnt == 0);

    // Narrow seed when RRND is clear. A write leaves the source untouched.
    *word = mte_sysreg[2];
    assert(trap(4) && gprs[8] == UINT64_MAX && cpu.mte_rgsr == 0xffff0f);
    assert(pc == elr + 4 && cpsr == spsr);
    const uint64_t expected[] = {0x1ffff, 0x00ffffffffffff0fULL, 1, 2};
    for (unsigned i = 0; i < 4; i++) {
        gprs[8] = i < 2 ? UINT64_MAX : (UINT64_MAX - 3) | expected[i];
        *word = mte_sysreg[i * 2];
        assert(trap(4));
    }
    assert(tco(1, pc));
    for (unsigned i = 0; i < 4; i++) {
        *word = mte_sysreg[i * 2 + 1];
        assert(tco(0, vbar + 0x204) && cpu.tco && gprs[9] == expected[i]);
    }
    assert(cpu.mte_sysreg_cnt == 9 && cpu.mte_reg_cnt == 2);

    // Same GPR mock, separate vCPU state.
    static vphone_hv_ap_cpu_t other;
    vphone_hv_t_cpu = &other;
    *word = mte_sysreg[1];
    assert(trap(4) && !gprs[9] && other.mte_sysreg_cnt == 1);
    vphone_hv_t_cpu = &cpu;
    assert(trap(4) && gprs[9] == expected[0]);
    *word = mte_sysreg[9];
    before = writes;
    assert(trap(4) && writes == before + 2); // discarded read, CPSR and PC only
    *word = mte_sysreg[8];
    assert(trap(4) && !cpu.mte_gcr);
    *word = mte_sysreg[3];
    assert(trap(4) && gprs[9] == 0xffff0f);
}

static void test_amx_vectors(uint32_t *word) {
    // AMXIDR is read-only in the opt-in, unguarded profile only.
    vphone_hv_handle_s3_access(&cpu.gxf, 1, 4, 3, 6, 15, 2, 7, pc);
    assert(!gprs[4] && !cpu.amx_id_reads);
    *word = 0x00201220; // AMX_SET
    esr = 0xfe000003;
    spsr = 0x3c5;
    assert(!trap(4));
    vphone_hv_g_emulate_amx = true;
    cpu.gxf.guarded = 1;
    vphone_hv_handle_s3_access(&cpu.gxf, 1, 4, 3, 6, 15, 2, 7, pc);
    assert(!gprs[4] && !cpu.amx_id_reads);
    cpu.gxf.guarded = 0;
    gprs[4] = 0x80;
    vphone_hv_handle_s3_access(&cpu.gxf, 0, 4, 3, 6, 15, 2, 7, pc);
    vphone_hv_handle_s3_access(&cpu.gxf, 1, 4, 3, 6, 15, 2, 7, pc);
    assert(gprs[4] == 1 && cpu.amx_id_reads == 1 && !cpu.gxf.s3_shadow[6][2][7]);

    unsigned before = writes;
    assert(!trap(8) && !trap(0));
    esr--;
    assert(!trap(4) && writes == before && !cpu.amx.active);
    esr++;
    assert(trap(4) && cpu.amx.active && pc == elr + 4 && cpsr == spsr);
    *word = cssc_register[1][6];
    assert(!trap(4) && cpu.amx_rejected == 1 && writes == before + 2);
    *word = 0x00201221; // AMX_CLR via XNU's TCO vector
    assert(tco(0, vbar + 0x204) && !cpu.amx.active && cpu.amx_ops == 2);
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
    test_mte_vectors(&word);
    test_mte_sysregs(&word);
    test_amx_vectors(&word);
    puts("CSSC, MTE and AMX exception and register tests passed");
}
