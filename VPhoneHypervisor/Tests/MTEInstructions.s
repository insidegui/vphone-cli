// Assembler-generated data, never executed by the test process.
.arch armv8.5-a+memtag
.const
.p2align 2
.globl _mte_tco
_mte_tco:
    msr tco, #0
    msr tco, #1
    mrs x9, tco
    msr tco, x10
    msr tco, xzr
    mrs xzr, tco

.globl _mte_sysreg
_mte_sysreg:
    msr gcr_el1, x8
    mrs x9, gcr_el1
    msr rgsr_el1, x8
    mrs x9, rgsr_el1
    msr tfsr_el1, x8
    mrs x9, tfsr_el1
    msr tfsre0_el1, x8
    mrs x9, tfsre0_el1
    msr gcr_el1, xzr
    mrs xzr, gcr_el1
    mrs x9, sctlr_el1

.globl _mte_register
_mte_register:
    addg x0, x1, #1008, #15
    subg x0, x1, #16, #3
    irg x0, x1, x2
    gmi x0, x1, x2
    subp x0, x1, x2
    subps x0, x1, x2
    addg sp, sp, #32, #1
    irg sp, sp
    gmi xzr, sp, x2
    subps xzr, x1, sp

.globl _mte_other
_mte_other:
    msr daifset, #1
    msr pan, #0
    msr dit, #1
    mrs x0, nzcv
    add x0, x1, #1
    sub x0, x1, x2
    udiv x0, x1, x2
    ldg x0, [x1]
    stg x0, [x1]
    stzg x0, [x1]
