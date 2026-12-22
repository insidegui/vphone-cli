// Apple AMX encodings from https://github.com/corsix/amx/blob/main/aarch64.h
// This is an isolated test program. Only the software case uses the VMM.
.text
.macro AMX op, reg
    .long (0x201000 | (\op << 5) | \reg)
.endm

.macro OUTER_PRODUCT
    mov x3, #0
    nop
    nop
    nop
    AMX 17, 0   // SET
    AMX 0, 0    // LDX row 0 from [x0]
    AMX 1, 1    // LDY row 0 from [x1]
    AMX 12, 3   // FMA32, default matrix mode
    AMX 5, 2    // STZ row 0 to [x2]
    nop
    nop
    nop
    AMX 17, 1   // CLR
.endm

.globl _amx_host_product
_amx_host_product:
    OUTER_PRODUCT
    ret

.globl _amx_probe_code
_amx_probe_code:
    adr x0, Lvectors
    ret

.p2align 11
Lvectors:
    .set slot, 0
    .rept 16
    hvc #(0x47e0 + slot)
    .set slot, slot + 1
    .space 124
    .endr
    // Entry offsets relative to VBAR, in the same order as the Swift cases.
    .long Lcontrol - Lvectors, Lread - Lvectors, Lconfig - Lvectors, Lproduct - Lvectors, Luser - Lvectors
    .long Lend - Lvectors
Lcontrol:
    mov x4, #42
    hvc #0x41
Lread:
    mrs x4, S3_6_C15_C2_7
    hvc #0x41
Lconfig:
    mov x4, #0x100
    msr S3_4_C15_C1_4, x4
    isb
    hvc #0x41
Lproduct:
    OUTER_PRODUCT
    hvc #0x41
Luser:
    OUTER_PRODUCT
    svc #0x41
Lend:
