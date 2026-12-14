# HomeView installation timed waits

`kernel-exp-homeview_install_semaphores` is selected by the HomeView preset
only on userland27.2 over cloudOS26.4. It changes compiled policy data, not
ARM instructions. Applying the new kernel to an existing machine uses
`cfw update-kernel`; a guest environment update alone does not apply it.

## Native reveal

Kernel: `kernelcache.research.vphone600`, Darwin25.4.0,
xnu-12377.100.591.502.1~2/RELEASE_ARM64_VRESEARCH1. Original IM4P SHA-256:
`c853504319f27bfb3283253d8a5f36c3d0166ea7f4b178fca26fe6352b4de951`;
decompressed SHA-256:
`86895a2eebeb7fcfb68bcd60f2d7e685687faea07ee31166fb58c872b38e0d92`.
The local research symbol database entry exists but its historical JSON
export is absent. These findings use the shipped collection and XNU source.

Both mobile_installation_proxy and installcoordination_proxy crash in
`TVSCacheDelete.synchronouslyFetchApplicationsState` → libdispatch timed wait
with KERN_DENIED53. The routine creates a fresh semaphore and uses a normal
ten-second timeout. Standard semaphore_timedwait_trap38 is used. XNU's
`osfmk/arm64/bsd_arm64.c` consults the per-task filter before invoking a trap;
the normal `sync_sema.c` implementation does not return KERN_DENIED. A
temporary mobile process with the native proxy's exact entitlement set and
identifier successfully reads native quota state1, without overriding it.

The kernel's native Protobox collection selects profiles by exact executable
path. The two proxy syscall-mach roots are numeric predicates allowing33/36
and omitting38. An existing native predicate, used by lskdd/crash_mover,
differs only by bit38. Its complete allow and deny terminals are identical.
The original bitmap is shared with timed and must not be changed.

## Production discovery and validation

1. Read the ordered, NUL-terminated Sandbox operation inventory anchored by
   default/appleevent-send/authorization-right-obtain. Derive syscall-mach's
   index; it is not a patch constant.
2. Find a unique compiled collection by its validated header, bounds, profile
   records and the two exact executable paths. Parse declared counts and
   eight-byte node alignment; no kernel file offset, virtual address, node
   index or bitmap argument index is fixed in the patcher.
3. Require the supported wire schema and direct numeric Mach-trap predicate
   leading to allow/deny terminals. Read the numeric-set bit vector from the
   declared argument reference. Unknown shapes fail closed.
4. Find an existing predicate with exactly the original bit vector plus38,
   the same filter and byte-identical terminal/modifier data. Compute both
   edits before writing. Retarget only each selected LE16 operation root.
5. Compare the result over the entire uint16 input domain, preserving all
   other operation roots and every non-edit byte. Repeat application must
   produce no changes; missing or malformed data must leave input intact.
6. Build/patch through the HomeView plan and update the kernel without a
   restore. Retry actual Xcode Run and observe the quota query completing,
   followed by the native install/signature stage. Runtime verification is
   performed below.

## Validation

Synthetic cases cover unknown schemas, truncation, missing equivalent nodes,
terminal modifier changes, shared original nodes/bitmaps, ambiguous collections,
idempotence, and disabled/unrestricted reference mode. The exact original
native kernel fixture passes the full65536-input comparison for both target
profiles. Restoring the two LE16 operation roots yields byte-identical input;
every other profile/operation and all node/bitmap bytes remain unchanged.

Candidate `2.15.0-local.3c945449` emitted the two declared data records and
updated the personalized Preboot kernelcache without changing its size or
manifest. HomeView booted and vphoned answered in six seconds. Actual Xcode
Run no longer crashes in libdispatch: its native quota query waits normally
and returns an unknown-state error after an independent denied atvcached
lookup. The trap admission is verified; subsequent service/signature gates
are separate from this patch.

The collection/node formats are cross-checked against
[SandBlaster's collection parser](https://github.com/cellebrite-labs/sandblaster/blob/master/reverse-sandbox/reverse_sandbox.py)
and [operation-node parser](https://github.com/cellebrite-labs/sandblaster/blob/master/reverse-sandbox/operation_node.py).
The numeric-set header matches its sandbox_filter.py parser; ordinary bit
indexing is corroborated independently by the native disassembly/decompiled
allowed set. Its older machtrap bitmap loop has a defect and is not copied.
The shipped schema's numeric Mach-trap filter opcode is explicitly checked;
newer schemas require a new reveal rather than permissive decoding.
