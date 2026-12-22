// Assembler fixtures for CSSCTests.c. Read as data even on pre-CSSC Macs.
.arch armv9.4-a+cssc+memtag
.const
.p2align 2
.globl _cssc_register
_cssc_register:
    abs w0, w1
    cnt w0, w1
    ctz w0, w1
    smax w0, w1, w2
    umax w0, w1, w2
    smin w0, w1, w2
    umin w0, w1, w2
    abs x30, x29
    cnt x30, x29
    ctz x30, x29
    smax x30, x29, x28
    umax x30, x29, x28
    smin x30, x29, x28
    umin x8, x11, x8

.globl _cssc_zero
_cssc_zero:
    umin w0, wzr, w2
    umin wzr, w1, w2

.globl _cssc_immediate
_cssc_immediate:
.set i, 0
.rept 256
    smax w2, w2, #(i - 128)
    umax w2, w2, #i
    smin w2, w2, #(i - 128)
    umin w2, w2, #i
    smax x2, x2, #(i - 128)
    umax x2, x2, #i
    smin x2, x2, #(i - 128)
    umin x2, x2, #i
    .set i, i + 1
.endr

.globl _cssc_other
_cssc_other:
    cls x0, x1
    clz w2, w3
    crc32b w0, w1, w2
    add w0, w1, #1
    umin v0.8b, v1.8b, v2.8b
    msr TCO, #1
    udf #0
