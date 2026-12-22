#pragma once
#include "../vphone_hv_main_internal.h"

const void * _Nonnull amx_probe_code(void);
void amx_host_product(const void * _Nonnull a, const void * _Nonnull b, void * _Nonnull c);

// Bind the two test pages to the production exception dispatcher.
static inline void amx_test_start(hv_vcpu_t vcpu, void * _Nonnull ram, uint64_t base, uint64_t page) {
    static vphone_hv_vmm_ctx_t ctx;
    vphone_hv_t_cpu = &vphone_hv_g_cpu_ctxs[0];
    vphone_hv_t_cpu->vcpu = vcpu;
    vphone_hv_g_dram_base = base;
    vphone_hv_g_dram_size = 2 * page;
    vphone_hv_g_ram = ram;
    ctx.top_of_k = base + page;
    vphone_hv_g_active_vctx = &ctx;
    vphone_hv_g_emulate_amx = true;
}

static inline uint32_t amx_test_step(hv_vcpu_t vcpu, uint32_t imm, uint64_t pc) {
    return vphone_hv_handle_hvc(vphone_hv_g_active_vctx, vcpu, imm, pc);
}
