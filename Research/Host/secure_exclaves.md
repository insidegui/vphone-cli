# Secure Exclaves on vPhone

2026-12-22 · vPhone baseline [`e7eda1b3`](https://github.com/Lakr233/vphone-cli/commit/e7eda1b315acc161b54b7574beb1c383f35224c4) · SPTM survey `e40312a1` · Layout comparison `1241c4ed` · Firmware compatibility, step 1

**Neither cloudOS 26.4 beta (23E5207q) nor 27.2 (24B115) supplies a working Secure Exclaves configuration for vPhone.** Both IPSWs contain ExclaveCore and exclaveOS for the physical `j226cap` board. None of the six virtual board identities selects those components. Their XNU builds also lack the Exclave boot-task section present in the hardware builds. The 27.2 mixed kernel retains this limitation.

The evidence rules out enabling Exclaves on these builds by supplying a bundle or changing a DeviceTree property alone. Whether the `vresearch1` Secure Page Table Monitor (SPTM) could independently start an appropriate Secure Kernel (SK) remains open. No matching virtual-board payload was found, and no SK boot or isolation test was performed.

**The [virtual SPTM survey](#virtual-sptm-compatibility-survey) found no compatible monitor for the 23E5207q J226 kernel.** The [boot argument comparison](#sptm-boot-arguments-and-page-tables) explains the panic. T8142 adds tag-storage metadata and the virtual layout includes a reset vector. J226 looks for the memory flags eight bytes past their virtual location. The initial page-table geometry matches, but the translation controls differ. The [physical T8142 monitor](#t8142-sptm-stops-before-the-kernel) stops earlier at an EL2 register read.

The [latest offline link](#final-offline-relink) retained all 194 requested identifiers, 181 executable images and five XNU Exclave boot tasks. I [checked all 36 inferred bindings](#validation-of-the-36-inferred-bindings). Some short functions remain ambiguous and several donor labels misidentify virtual methods. The two [DriverKit records](#preserving-the-two-driverkit-records) now appear with regenerated identity fields.

## What the hypervisor can model

`vphone-hv` controls the virtual hardware through Hypervisor.framework with [one public entitlement](../../VPhoneHypervisor/entitlements.plist). [Host SIP stays enabled](../../Documents/en/get-started/host-setup.md). Guest isolation is a separate question.

Apple's [Secure Exclaves architecture](https://security.apple.com/blog/secure-exclaves/) runs XNU and exclaveOS on the application processor. XNU donates execution time to a capability-based L4 microkernel. The microkernel and SPTM cooperate to isolate memory. Secure IPC limits communication between services. On supported products, protected sensor paths and an indicator controller govern when raw audio or video may reach Darwin.

The Secure Enclave Processor (SEP) is a different subsystem. Running Apple SEPOS in a second VM establishes that vPhone can host another firmware environment. Exclaves additionally require the application processor's execution and memory model.

| Area | Implemented at this revision | Implication for research |
| --- | --- | --- |
| CPU and boot | [ARM64 vCPUs, GIC and SMP](../../VPhoneHypervisor/vphone_hv_main.c#L652), direct boot from staged firmware, OpenAVB for DFU | The VMM controls initial machine state. Normal boot skips iBoot, so the VMM must account for its firmware handoff. |
| Privileged execution | Apple SPTM and Trusted Execution Monitor (TXM) images, [instruction translation](../../VPhoneHypervisor/vphone_hv_boot.c#L739), guarded register state, [shadow page tables](../../VPhoneHypervisor/vphone_hv_shadow.c#L267) | Running monitor code demonstrates execution compatibility. Enforcing separate XNU, SPTM and SK memory views is a further requirement. |
| SEP | [Separate VM](../../VPhoneHypervisor/vphone_hv_sep_vcpu.c#L801), OpenSEP, SEPOS, mailbox and storage | Useful precedent for a separately isolated service model. A separate VM would change Apple's shared-core scheduling semantics. |
| Devices | [VirtIO disk, networking, sound, input, VSock, balloon, shared files, power, graphics, video, scaler and USB](../../VPhoneHypervisor/vphone_hv_main.c#L769) | [Custom VirtIO devices](../../VPhoneHypervisor/vphone_hv_periph.h#L123) could model sensors, thermal events and power transitions with suitable guest drivers. |
| Inspection | [Pause, resume, warm snapshots, GDB and RAM access](../../VPhoneHypervisor/vphone_hv_embed.h#L79) | Useful for repeatable observations. Snapshots and inspection interfaces would need an explicit policy for private state. |

### Security boundary

With a trusted Mac and VMM, a research model could isolate private data from guest XNU and permit only defined messages. In the current implementation, [guest DRAM](guest_dram_backing.md) has shared backing. The SEP worker maps application-processor RAM and [VirtIO access](../../VPhoneHypervisor/vphone_hv_pci_vq.c#L10) translates addresses within that RAM. CPU page permissions alone cannot express which device may read each private page. A model would need consistent ownership rules across vCPUs, device access, shared buffers and restore.

[Hypervisor.framework memory management](https://developer.apple.com/documentation/hypervisor/memory-management) maps host-process memory into the guest. The host remains trusted. A probe on one M2 Max running macOS 27.2.1 reported ordinary virtualization available and [guest EL2 support](https://developer.apple.com/documentation/hypervisor/hv_vm_config_get_el2_supported%28_%3A%29) false. That result applies to the host's nested virtualization API. It does not establish what a guest SPTM build implements.

For HomeView, a useful model could demonstrate that synthetic camera frames stay private during ambient sensing and only recognition metadata reaches Darwin. Physical assurance also depends on coprocessor compartments, memory filters, isolated Neural Engine queues and a trusted indicator path. The current camera, audio and display bridges do not reproduce that chain. The [accelerator study](hypervisor_paravirt_accelerators_and_usb.md) documents separate constraints on host ANE access.

## Firmware evidence

### Restore identities and DeviceTrees

Inspected all 19 build identities in four local IPSWs, including the research variants. For each surveyed key, I compared `Info.Path` with the ZIP directory. In a separate check, all 51 SPTM, kernelcache and DeviceTree references in the 17 nonempty identities matched their manifest SHA-384 digests. That covers 30 distinct files across the four archives. Indices are zero-based within each build. The table groups matching observations and omits the two empty `j475dap` placeholders.

| OS build | Board and identity indices | SPTM target | Exclave components | Product flags | I/O ranges | XNU boot tasks |
| --- | --- | --- | --- | --- | --- | --- |
| cloudOS 26.4 beta `23E5207q` | `vphone600ap` 3, 5 | `vresearch1` | 0/6 | 0, 0 | absent | absent |
| same | `vresearch101ap` 4, 6 | `vresearch1` | 0/6 | 0, 0 | absent | absent |
| same | `j226cap` 0 | `t8142` | 6/6 | 1, 1 | present | 120 bytes |
| same | `j236cap` 1 | `t6020` | 0/6 | 0, 0 | absent | absent |
| cloudOS 27.2 `24B115` | `vresearch101ap` 3, 4 | `vresearch1` | 0/6 | 0, 0 | absent | absent |
| same | `j226cap` 0 | `t8142` | 6/6 | 1, 1 | present | 192 bytes |
| same | `j236cap` 1 | `t6020` | 0/6 | 0, 0 | absent | absent |
| iOS 27.0.1 `24A446` | `d17ap` 0, 1 | `t8110` | 0/6 | 0, 0 | absent | absent |
| iOS 27.3 `24C69` | `d47ap` 0–3 | `t8140` | 6/6 | 1, 1 | present | 192 bytes |
| same | `d47ap` 4, recovery | `t8140` | restore cL4 only | 1, 1 | present | 192 bytes |

Product flags are `/product/has-exclaves` and `/product/exclaves-enabled`, in that order. I/O ranges refer to `/defaults/exclave-io-ranges`. These are observations of the original DeviceTrees before vPhone processing. The six components are the set observed in the positive controls. Future releases may package them differently.

- `Ap,cL4` selects the normal ExclaveCore bundle. `Ap,RestorecL4` selects the restore bundle.
- `Ap,ExclaveOS`, `Ap,ExclaveOSVolume`, `Ap,ExclaveOSIntegrityCatalog` and `Ap,ExclaveOSTrustCache` select the OS image, volume root hash, integrity catalog and trust cache.

Both cloudOS builds select `exclavecore_bundle.j226.RELEASE.im4p` for `j226cap` (chip `0x8142`). The associated OS images are `094-39073-028.dmg.aea` and `141-10158-224.dmg.aea`, respectively. Both virtual boards identify as chip `0xFE01`. No manifest binds the j226 bundle to that chip. The iPhone `d47ap` control selects a third target, `0x8140`. Component presence was checked without opening the OS volumes or validating their signatures.

### XNU build support

In Apple's [XNU boot task definitions](https://github.com/apple-oss-distributions/xnu/blob/xnu-12377.1.9/osfmk/kern/exclaves_boot.h#L29-L74), `CONFIG_EXCLAVES` enables registration in `__DATA_CONST,__exclaves_bt`. The [boot code](https://github.com/apple-oss-distributions/xnu/blob/xnu-12377.1.9/osfmk/kern/exclaves_boot.c#L93-L153) expects a nonempty task list and checks `SPTMArgs->sk_bootstrapped`. The [disabled implementation](https://github.com/apple-oss-distributions/xnu/blob/xnu-12377.1.9/osfmk/kern/exclaves_boot.c#L480-L500) supplies status stubs. The [status sysctls](https://github.com/apple-oss-distributions/xnu/blob/xnu-12377.1.9/bsd/kern/kern_sysctl.c#L6573-L6661) are registered in both configurations.

I inspected the embedded `com.apple.kernel` Mach-O in each collection. The physical controls with the boot-task section also contain `exclaves_oslog_init`, `exclaves_storage_init` and `task_conclave` in the kernel's own `__TEXT,__cstring`. All six virtual kernels lack those three markers and the section. Both groups contain `exclaves_status` and `exclaves_boot_stage`. Finding a status name, an audio kext or a userland framework alone gives a false impression of support.

| Kernel files | Embedded XNU UUID | Build |
| --- | --- | --- |
| `23E5207q` release and research variants of `vphone600` and `vresearch101` | `784F88D3-2AF5-3D4A-AB00-365607646E44` | `12377.100.591.502.1~2/RELEASE_ARM64_VRESEARCH1` |
| `23E5207q` release `j226c` | `0A8F96D8-D467-33BF-B045-BA1A88BA1EF6` | `12377.100.591.502.1~2/RELEASE_ARM64_T8142` |
| `24B115` release and research variants of `vresearch101`, plus cached `27.2_24B119` mix | `1B105A34-88BB-3EC3-BD36-16E6A2851616` | `13432.42.3~28/RELEASE_ARM64_VRESEARCH1` |
| `24B115` release `j226c` | `EFC70C19-1D39-31C9-856A-C7A53283B63A` | `13432.42.3~28/RELEASE_ARM64_T8142` |

The `27.2_24B119` label names the mix recipe. Its embedded kernel matches the `24B115` UUID and still lacks the boot-task section. Matching UUIDs identify the kernel build. The surrounding kext collections can differ.

**The virtual kernels show strong evidence that Exclaves were compiled out.** The positive controls use the same XNU versions as the virtual targets within each cloudOS IPSW. The public source tag predates both builds. The original per-kernel symbol JSON files were absent from this checkout, so the main comparison uses fileset metadata and strings.

As a secondary check, the local [reconstructed KDKs](../Kernel/native_kdk_export.md) associate `_exclaves_get_status` with a constant return in each matching kernel UUID. In the `kernelcache.release.vphone600` donor export, the label at `0xfffffe00072bb498` returns 255, the [reference unsupported value](https://github.com/apple-oss-distributions/xnu/blob/xnu-12377.1.9/osfmk/mach/exclaves.h#L83-L88). In the 27.2 mix input export, the label at `0xfffffe00072ceea4` returns 46. The latter differs from the reference status enum. Exported addresses belong to the reconstructed images and the names can be synthesized. Neither observation establishes the live guest's sysctl value.

### SPTM evidence and its limits

| Build | SPTM release version | `vresearch1` UUID | `t8142` UUID |
| --- | --- | --- | --- |
| `23E5207q` | `611.100.110` | `456B57B5-4706-30E5-954F-4CF90404ADBC` | `7E83AA21-7FC0-36BA-B61D-C73FD70EAFE5` |
| `24B115` | `820.40.24` | `1DC8FB2D-4E13-3420-8209-717FF729B4DD` | `316C9FC2-FAC8-3935-95A0-8091FEE39F88` |

Both virtual monitors contain `CL4-entry`, `ExclaveOSIntegrityCatalog`, `ExclaveOSTrustCache`, `exclaves-enabled` and `Starting SK...`. They also contain a diagnostic about SK-owned memory without EL2 support. Neither contains the `SK bootstrap complete.` string found in both `t8142` controls. The latter string also occurs in `t6020` and `t8110` monitors whose identities lack the payload. The embedded strings distinguish builds. No execution trace establishes whether SK initialization works, is reachable or requires guest EL2.

### What vPhone passes to the monitor

1. The [hybrid restore manifest](../../VPhoneExecutable/VPhoneCommand/FirmwarePatcher/Manifest/FirmwareManifest.swift#L415-L457) selects cloudOS monitors and a virtual kernel, then imports the guest OS and its static trust cache. It does not import the six Exclave components from a physical board.
2. [Preboot staging](../../VPhoneKit/VPhoneCoreKit/VirtualMachine/VPhoneBootCommand.swift#L476-L546) and the [normal loader](../../VPhoneHypervisor/vphone_hv_boot.c#L1619-L1626) have no SK payload or ExclaveOS catalog input.
3. The [DeviceTree handoff](../../VPhoneHypervisor/vphone_hv_boot.c#L1884-L1912) populates `cl4-entropy` but writes an all-ones address and zero length for every `CL4-*` entry, including code, data and entry point. These are empty placeholders.
4. The [trap handler](../../VPhoneHypervisor/vphone_hv_trap.c#L189-L199) recognizes an SK resume tag during SPTM exception bookkeeping. This is independent of booting the domain.

## Can j226cap be the kernelcache base?

The [existing mixer](../../VPhoneExecutable/VPhoneCommand/FirmwarePatcher/KernelCache/KernelCacheKDK.swift#L64-L139) can select kexts from multiple sources while keeping the base XNU and its kernel programming interfaces (KPIs). All 15 [base recipes](../../VPhoneExecutable/VPhoneVirtualization/Resources/kernelcache_recipes/README.md) use `kernelcache.release.vresearch101`. The [firmware pipeline](../../VPhoneExecutable/VPhoneCommand/FirmwarePatcher/Pipeline/FirmwarePipelineComponents.swift#L348-L382) takes the pristine `RestoreKernelCache` from the selected virtual identity. The [recipe lookup](../../VPhoneExecutable/VPhoneCommand/FirmwarePatcher/KernelCache/KernelCacheRecipes.swift#L170-L180) requires a matching hash and guest family. Neither `j226c` collection has a recipe. SPTM is a [separate firmware input](../../VPhoneHypervisor/vphone_hv_boot.c#L1619-L1636) outside the mixer's control.

### What the donor covers

I checked the [27.2 recipe](../../VPhoneExecutable/VPhoneVirtualization/Resources/kernelcache_recipes/bases/27.2_24B119/manifest.json) against the original IM4Ps. The base hash matches cloudOS `24B115` and the donor hash matches `vphone600` from `23E5207q`. The cached output contains exactly the [162 requested identifiers](../../VPhoneExecutable/VPhoneVirtualization/Resources/kernelcache_recipes/bases/27.2_24B119/kexts.txt). I calculated all four selections from the source bundle metadata, including KPI and codeless entries. The first row describes the shipping recipe. The third is the offline experiment below.

| Selection | Base retained | Donor additions | Base omitted | Declared library dependencies checked |
| --- | ---: | ---: | ---: | ---: |
| Current 27.2 recipe, `vresearch101` base | 130 | 32 | 7 | 1,157 |
| Same list, `24B115` `j226c` base | 115 | 47 | 73 | 1,158 |
| Keep all `23E5207q` `j226c`, add core drivers from same-build `vphone600` | 188 | 6 | 0 | 1,444 |
| Keep all `24B115` `j226c`, add core drivers from same-build `vresearch101` | 188 | 6 | 0 | 1,454 |

The current mix already gets its virtual platform, interrupt controller and VirtIO stack from `vresearch101`. Of the 47 identifiers missing from a `j226c` base, 19 come from that virtual base today. The older donor has all 47, but applying the 162-entry list would discard `com.apple.ExclaveKextClient`, `com.apple.driver.ExclaveSEPManagerProxy`, the Apple interrupt controller and T8142 platform drivers. The list describes the whole output. It is unsuitable as a list of additions.

For the smaller test I started with `AppleVirtualPlatform`, `AppleARMGIC`, `AppleVPIOP`, `AppleVirtIO` and `AppleVirtIOStorage`. Following their declared dependencies with the physical base taking precedence added only `AppleCallbackPowerSource`. All four selections had providers for every requested library version. These checks cover bundle metadata. The link experiment below tests binary imports.

The strongest evidence for trying this **within one cloudOS build** is that every shared executable kext had the same Mach-O UUID across the two boards. That was 101 of 101 for `23E5207q` and 105 of 105 for `24B115`, including `AppleARMPlatform`, `AppleSEPManager` and `IOPCIFamily`. The virtual-only drivers have no physical counterpart to compare. On `24B115`, using `vresearch101` for all six also keeps `AppleVirtIO` at version 263 instead of importing version 248 from the older donor.

### 23E5207q link experiment

The [Swift prototype](J226KernelCollection.swift) uses the repository's [KDK extractor](../../VPhoneExecutable/VPhoneCommand/FirmwarePatcher/KernelCache/KDK/KDKExtraction.swift#L12-L93) and [volume staging code](../../VPhoneExecutable/VPhoneCommand/FirmwarePatcher/KernelCache/KernelCacheKDK.swift#L170-L228). I used the two release collections from the same cloudOS 26.4 beta IPSW. Their first kexts report different SDK builds, which explains the different KDK names.

| Input | Reconstructed KDK | Fileset images including XNU | Prelink identifiers |
| --- | --- | ---: | ---: |
| `kernelcache.release.j226c` | `KDK_26.4_23E5207h.kdk` | 175 | 188 |
| `kernelcache.release.vphone600` | `KDK_26.4_23E5207i.kdk` | 144 | 160 |

Both KDKs extracted without unresolved internal references. The T8142 XNU has zero symbols in `LC_SYMTAB`, and the repository ships no matching T8142 symbol map. I used native symbol synthesis for the base in the first two mixed attempts. For the donor I compared native synthesis with the [shipped donor map](../../VPhoneExecutable/VPhoneVirtualization/Resources/kernelcache_recipes/donors/vphone600_26.4_23E5207q/manifest.json). The older per-kernel JSON in `Research/KernelSymbols` was unavailable.

In the initial comparison, both mixed volumes matched every one of the control's 373 regular files by relative path and SHA-256. Each added only six executables and their six plists. This includes preserving the base's generated `System.kext` parent alongside the KPI plug-ins. The parent does not count as an extra prelink identifier.

**Two issues affected the test setup.** An unmodified host `kmutil` returned success with only XNU in its output. I checked the resulting fileset and prelink inventory for every successful link. The project's `fw kernelcache` staged 194 identifiers using an isolated research recipe, then stopped in [`buildRootLength`](../../VPhoneExecutable/VPhoneCommand/FirmwarePatcher/KernelCache/KernelCacheMixer.swift#L43-L52). Its first codeless path belongs to DriverKit under `/System/Library/DriverExtensions/`. The helper expects `/System/Library/Extensions/` near the first key. I ran the [offline link step](../../VPhoneExecutable/VPhoneCommand/FirmwarePatcher/KernelCache/KernelCollectionBuilder.swift#L39-L55) separately against the staged volumes. The shipping recipes, installed VMs and firmware stayed unchanged.

The [matching builder](../../VPhoneExecutable/VPhoneCommand/FirmwarePatcher/KernelCache/Builder/KernelCollectionToolchain.swift#L58-L63) was `487.100.11` from macOS 26.5 (`25F71`). The initial run with the host generation `514.40.8` gave the same stock inventory and failed on the same six additions with native synthesis.

| Matching builder input | Requested IDs | `kmutil` exit | Observed result |
| --- | ---: | ---: | --- |
| Reconstructed `j226c` control | 188 | 0 | 175 fileset images, 186 prelink identifiers |
| Full base plus six, native synthesis | 194 | 31 | All six reported missing exports |
| Full base plus six, donor map | 194 | 31 | All six reported missing exports under different names |

The control retained the original fileset identifiers, T8142 XNU UUID and all 120 bytes of `__exclaves_bt` (SHA-256 `ac3799fe51b7e428171f9312b75fb755a98d1fa71e67acc2302e86a8dc199dac`). It omitted the DriverKit entries `com.apple.AppleUserHIDDrivers` and `com.apple.DriverKit.AppleUserECM`. They have metadata in the source collection and no Mach-O fileset entries. Explicitly supplying the two reconstructed `.dext` paths also yielded 186 IDs. The control is an incomplete reconstruction.

With the donor map, five drivers reported `__ZN11OSMetaClassdlEPvm` ([`OSMetaClass::operator delete(void *, size_t)`](https://github.com/apple-oss-distributions/xnu/blob/xnu-12377.1.9/libkern/libkern/c%2B%2B/OSMetaClass.h#L1339-L1344)). `AppleVirtualPlatform` reported a synthetic data symbol. The [name generator](../../VPhoneExecutable/VPhoneCommand/FirmwarePatcher/KernelCache/KDK/KDKLinkSymbols.swift#L88-L100) uses function ordinals and section offsets, which can differ across XNU builds. Identical synthetic names can also refer to different code.

As an independent check, I compared the union of the six drivers' undefined external names (`xcrun nm -guj`) with defined external names (`xcrun nm -gjU`) in the reconstructed kernel, extensions and KPI bundles.

| Donor extraction | Distinct imported names | Missing in donor KDK | Missing in mixed KDK |
| --- | ---: | ---: | ---: |
| Native synthesis | 1,269 | 0 | 599 |
| Shipped symbol map | 1,269 | 0 | 1,140 |

These are name comparisons across the whole collection. They do not establish how many functions are actually missing or which providers the linker permits. The two failures establish that the reconstructed interfaces are insufficient. They leave open whether the original binaries have compatible interfaces.

### T8142 symbol map and link retry

**A map limited to the six drivers' imports was enough to link the collection.** It covers 1,234 targets in `kernelcache.release.j226c`, including 674 in XNU. The other 35 imports resolve within the six additions. The map uses the original unslid collection addresses as decimal JSON keys and the names expected by the donor as values. Some names are synthetic. This is a build-specific link map, with no claim to complete Apple symbolication.

The [usual recipe procedure](../../VPhoneExecutable/VPhoneVirtualization/Resources/kernelcache_recipes/README.md#adding-a-base) starts with BinDiff and a symbolicated KDK from the same family, then verifies ambiguous assignments. I found no matching symbolicated T8142 KDK locally. The installed `ipsw` 3.1.763 also lacked the recipe's `--bindiff` and `--aliases` options. Instead, the [Swift map generator](J226LinkMap.swift) uses the two original release collections as evidence for each other.

1. Recover cross-image pointers and branches with the repository's [KDK code](../../VPhoneExecutable/VPhoneCommand/FirmwarePatcher/KernelCache/KDK/KDKLinkSymbols.swift). Apply the shipped map to `kernelcache.release.vphone600` and collect the six drivers' 1,269 distinct imports.
2. Match executable kexts by bundle ID and Mach-O UUID. For 560 targets in these shared providers, retain the offset within a unique section of the same segment, name and size.
3. Use the 101 shared kexts as consumers of XNU. At corresponding sites, compare references of the same kind and require a unique target in both directions in matching kernel sections. This identifies 2,489 target pairs, including 2,246 function starts. The six drivers need 638 of those pairs. For example, `__ZN11OSMetaClassdlEPvm` at `0xfffffe0009237970` in the [donor map](../../VPhoneExecutable/VPhoneVirtualization/Resources/kernelcache_recipes/donors/vphone600_26.4_23E5207q/symbols.json.gz) maps to `0xfffffe0009f1c174` in the original T8142 collection.

These 1,198 matches form `matched.json`. With that map the missing-name count fell from 1,140 to 36. The linker still reported failures for five drivers. Only `AppleVPIOP` had no reported binding error. The expanded `candidate.json` adds the following **36 inferences**. The generator lists their names and methods in `inferred.tsv`.

| Evidence for the remaining imports | Count | How the candidate was selected |
| --- | ---: | --- |
| Virtual method | 11 | Corresponding vtable slot in uniquely named classes of equal size, with all observed matches agreeing |
| C++ class data | 4 | Vtable headers, metaclass metadata or a unique pointer to the matched metaclass |
| Global data | 1 | A unique constant pointer whose referent has all ten corresponding function users observed for `_kernel_pmap` |
| Function between two matched starts | 17 | Same number of intervening functions, same relative position and at least 80% mnemonic sequence similarity |
| Function in a changed interval | 3 | Best local sequence match including the three functions on either side, with a minimum score and separation from the runner-up |

The score uses the longest common subsequence of decoded mnemonics, ignoring `bti`. It cannot verify argument types, object layout or semantics. A second comparison with 322 additional function matches produced the same map. Repeated code, folded functions and changed vtable layouts remain sources of error.

I prioritized the synthetic names ending in `.f793`, `.f4002` and `.f7566` for [independent review](#three-functions-from-changed-intervals). Their seven-function similarity scores were 651, 682 and 587 out of 700. The first had only one candidate above the individual similarity threshold. The other two runners-up scored 244 and 238.

#### Relevance of insert_kext

[mowisec/insert_kext](https://github.com/mowisec/insert_kext#readme) compiles freestanding code for an already linked image and relies on build-specific address information. It supplies neither the J226 symbol map nor a linker for six existing Apple kexts. Its suggestions to pin the input digest and check C++ identities through vtables apply here. I used [`ipsw kernel cpp`](https://blacktop.github.io/ipsw/docs/cli/ipsw/kernel/cpp/) for class metadata and the existing vPhone extractor and offline builder for the link. No code from that project was run or incorporated.

#### Link and output checks

All three runs below used builder `487.100.11`. The mixed inputs requested the full 188-entry base plus the six additions. Both successful links warned about `KextExcludeList`.

| Input | Missing import names | Exit | Fileset images including XNU | Prelink IDs returned / requested |
| --- | ---: | ---: | ---: | ---: |
| Base only with candidate map | — | 0 | 175 | 186 / 188 |
| Base plus six with matched map | 36 | 31 | — | — |
| Base plus six with candidate map | 0 | 0 | 181 | 192 / 194 |

- **Executables.** All 181 UUIDs matched their respective source images, including T8142 XNU `0A8F96D8-D467-33BF-B045-BA1A88BA1EF6`. The only new executables were the six requested drivers. The same two DriverKit records were missing in the control and the mix, `com.apple.AppleUserHIDDrivers` and `com.apple.DriverKit.AppleUserECM`.
- **Bindings.** I decoded the linked collection and compared cross-image pointers and branches by image, section and relative offset. All 420,478 checked references from original kexts retained their targets. All 17,010 checked references from the six new drivers landed at the expected targets, covering all 1,269 imports. This checks that the linker followed the map. A wrong inferred target could still pass.
- **Exclaves.** The 120-byte `__DATA_CONST,__exclaves_bt` section changed bytes after relocation. Decoding the five records gave the same names, ranks and section-relative function and string locations as the original. The tasks are `exclaves_aoe_boot`, `exclaves_inspection_init`, `exclaves_oslog_init`, `exclaves_sensor_boot` and `exclaves_storage_init`. Their presence says nothing about whether SPTM started the SK.

| Local output | SHA-256 |
| --- | --- |
| `matched.json` | `198c284c58934b878ee56e829c1f7be61b7ada4506f51284d849115422487fd1` |
| `candidate.json` | `b62b178c620c46311007c41968d90a948d73ddc56bea090284211a34d5058fd1` |
| Mixed IM4P before postprocessing, 17,963,187 bytes | `38017b96868b35c66c60a1f3f5e34200274b6d811aa7b6b47cb4f0e954612050` |

### Validation of the 36 inferred bindings

**All 36 targets are consistent with the observed use by the six drivers. Several names are misleading, and a few short routines remain indistinguishable.** I kept the original donor tokens on both sides of the link. Using a more plausible function name on just one side would change the link contract. The final candidate map has the same digest as the first successful mix.

I compared the two pinned **release** collections again. The [second Swift check](J226BindingAudit.swift) uses decoded immediate operands and memory displacements. It discards branch targets, recovered address materializations and stack accesses. It compares unordered counts of the remaining operations and operands, independent of function order, neighbours and vtable position. It uses the same two binaries and decoder as the original experiment. A separate symbolicated T8142 build was unavailable.

| Result against all 21,266 T8142 XNU text functions | Imports | Interpretation |
| --- | ---: | --- |
| Unique highest score | 18 | Stronger evidence for the proposed address. The score does not prove a prototype or structure layout. |
| Tied for highest with nonempty evidence | 11 | Requires call-site, class or other context. |
| No distinguishing operands | 2 | The interrupt start and end wrappers have no usable features. |
| Data | 5 | Checked through class construction, pointer targets and consumers. |

No other function scored higher than a proposed match. The score is twice the sum of the smaller count for each shared feature, divided by the total feature count in both functions. The tool reports basis points rounded down, the best other score and the number of ties in `bindings.tsv`. An empty profile gets zero. Its tie count is uninformative.

#### Three functions from changed intervals

| Donor suffix | Candidate / best other | Independent evidence |
| --- | ---: | --- |
| `.f793` | 67.62% / 40.47% | Both implementations check the caller's count and write successive result sizes of 24, 38, 40 and 62 words. The VirtIO caller supplies a buffer and count. This agrees with the versioned output of [`vm_stats`](https://github.com/apple-oss-distributions/xnu/blob/xnu-12377.1.9/osfmk/kern/host.c#L802-L892). |
| `.f4002` | 57.14% / 57.14% | Both T8142 candidates consult the same pmap object and use the same three helpers. Only the proposed function and the donor shift the translated address right by 14 before returning. The other candidate at `0xfffffe0009a1e2f4` returns the address. This distinguishes the page-number result expected from [`pmap_find_phys`](https://github.com/apple-oss-distributions/xnu/blob/xnu-12377.1.9/osfmk/arm64/sptm/pmap/pmap.c#L6466-L6475). |
| `.f7566` | 87.80% / 56.25% | In both images the installed callback references the string `arp_rtrequest`. The caller walks interface addresses. The flag update and request arguments agree with [`arp_ifinit`](https://github.com/apple-oss-distributions/xnu/blob/xnu-12377.1.9/bsd/netinet/in_arp.c#L2272-L2284), exported as [`inet_arp_init_ifaddr`](https://github.com/apple-oss-distributions/xnu/blob/xnu-12377.1.9/bsd/netinet/in_arp.h#L126-L131). |

#### Checking the 11 virtual methods

I compared `ipsw kernel cpp --methods` for both kernels and the donor subclasses. I also compiled minimal declarations of the original virtual methods with Apple Clang 21.0.0 for arm64e and compared the [compiler's virtual method discriminators](https://clang.llvm.org/docs/PointerAuthentication.html) with the slot metadata. Each declaration matched one slot in the relevant class on both boards. These are ABI observations. The short unsupported implementations alone match 47 other T8142 functions each.

- `IOInterruptEventSource` slots 14, 17, 22 and 23 match `free`, `setWorkLoop`, `enable` and `disable`. The original declarations are in `OSObject` and [`IOEventSource`](https://github.com/apple-oss-distributions/xnu/blob/xnu-12377.1.9/iokit/IOKit/IOEventSource.h#L186-L274). The enable and disable bodies invoke different provider methods and make opposite flag updates.
- [`IORTC`](https://github.com/apple-oss-distributions/xnu/blob/xnu-12377.1.9/iokit/IOKit/rtc/IORTCController.h#L61-L73) slots 170 and 171 match the UTC getter and setter. Both `ApplePL031RTC` and `AppleVirtualPlatformRTC` inherit those two targets and the next three entries in the table below.
- [`IONVRAMController`](https://github.com/apple-oss-distributions/xnu/blob/xnu-12377.1.9/iokit/IOKit/nvram/IONVRAMController.h#L39-L48) has two adjacent [unsupported defaults](https://github.com/apple-oss-distributions/xnu/blob/xnu-12377.1.9/iokit/Families/IONVRAM/IONVRAMController.cpp#L49-L60). `AppleVirtIONVRAM` inherits both. Its only reference to the donor token labelled `exclaveRegisterANEUpcallWorkEnd` is in slot 170. **This import provides no evidence of an Exclave ANE upcall.**

| Slot, zero-based | Link token, abbreviated | Best supported meaning |
| --- | --- | --- |
| IORTC 173 | `setMonotonicClockOffset` | `getMonotonicClockOffset` |
| IORTC 174 | `getMonotonicClockAndTimestamp` | `setMonotonicClockOffset` |
| IORTC 175 | `.f17419` | `getMonotonicClockAndTimestamp` |
| IONVRAMController 169 | `eraseBank` | `select` |
| IONVRAMController 170 | `IOService::exclaveRegisterANEUpcallWorkEnd` | `eraseBank` |

#### Remaining 17 functions and five data targets

| Group | Count | Evidence and residual uncertainty |
| --- | ---: | --- |
| Buffer and I/O | 5 | `buf_setcount`, `uio_update` and `mbuf_get_tso_requested` ranked first outright. The two [buffer attribute getters](https://github.com/apple-oss-distributions/xnu/blob/xnu-12377.1.9/bsd/vfs/vfs_bio.c#L402-L430) load adjacent fields at offsets 0 and 8 on both boards, matching [`ba_cpx` and `ba_cp_file_off`](https://github.com/apple-oss-distributions/xnu/blob/xnu-12377.1.9/bsd/sys/buf_internal.h#L91-L96). Their very short bodies recur elsewhere. |
| VSOCK | 4 | `vsock_add_transport` and `vsock_remove_transport` update the same transport table in opposite directions. `.f11542` processes message operations and socket buffers. `.f11565` walks bound sockets under a lock. The latter two agree with [`vsock_put_message` and `vsock_reset_transport`](https://github.com/apple-oss-distributions/xnu/blob/xnu-12377.1.9/bsd/kern/vsock_domain.c#L677-L778). All four ranked first outright. |
| Power and interrupt event construction | 3 | The capacity getters read distinct keys at the same respective offsets in both kernels. The block-based interrupt source factory references both block copy and release. All three ranked first outright. |
| Interrupt timestamps | 3 | The GIC caller uses all three. The spurious interrupt routine has an identical peer. The [start and end wrappers](https://github.com/apple-oss-distributions/xnu/blob/xnu-12377.1.9/iokit/Kernel/IOInterruptController.cpp#L450-L506) forward the same argument to the same helper within each kernel. The chosen addresses fit the context, but the bodies do not establish which is which. |
| IORTC construction and destruction | 2 | In both images the constructor installs the correct IORTC vtable. The destructor stores the same sentinel but has 178 tied alternatives. Its exact identity remains provisional. |
| Class data | 4 | The IOPMGR and IORTC constructors refer to the respective table headers. The two builds agree on all 177 and 176 method positions and discriminators respectively. The IORTC metaclass pointer resolves to the proposed `gMetaClass` object in each kernel. |
| `_kernel_pmap` | 1 | Both pointers lead to the object compared with the first argument of `.f4002`. This is consistent with the ten matched users from the first pass. The pointer and function checks share evidence. |

<details>
<summary>All 36 donor tokens and addresses in the original release collections</summary>

The first address is in `kernelcache.release.vphone600`, the second in `kernelcache.release.j226c`. The labels are the actual input to the linker. A tie count excludes the proposed match. These addresses do not apply after linking.

| # | Donor token | vphone600 | j226c | Operand result |
| ---: | --- | --- | --- | --- |
| 1 | `__ZTV6IOPMGR` | `0xfffffe0007764720` | `0xfffffe0007afe748` | data |
| 2 | `_kernel_pmap` | `0xfffffe0007767198` | `0xfffffe0007b011b0` | data |
| 3 | `__ZN5IORTC9metaClassE` | `0xfffffe0007770f30` | `0xfffffe0007b0af48` | data |
| 4 | `__ZTV5IORTC` | `0xfffffe0007770f40` | `0xfffffe0007b0af58` | data |
| 5 | `__ZN16IOPlatformExpert_kc.TEXT_EXEC.text.f793` | `0xfffffe0008bf817c` | `0xfffffe00098b9964` | unique |
| 6 | `__ZN16IOPlatformExpert_kc.TEXT_EXEC.text.f4002` | `0xfffffe0008d46d34` | `0xfffffe0009a1e604` | tie +1 |
| 7 | `_bufattr_cpx` | `0xfffffe0008d82dbc` | `0xfffffe0009a6db44` | tie +15 |
| 8 | `_bufattr_cpoff` | `0xfffffe0008d82dcc` | `0xfffffe0009a6db5c` | tie +16 |
| 9 | `_buf_setcount` | `0xfffffe0008d83444` | `0xfffffe0009a6e1ec` | unique |
| 10 | `__ZN16IOPlatformExpert_kc.TEXT_EXEC.text.f7566` | `0xfffffe0008f4f85c` | `0xfffffe0009c3a028` | unique |
| 11 | `_uio_update` | `0xfffffe00090e7848` | `0xfffffe0009dcdeb0` | unique |
| 12 | `_mbuf_get_tso_requested` | `0xfffffe00091076b4` | `0xfffffe0009ded9d0` | unique |
| 13 | `__ZN16IOPlatformExpert_kc.TEXT_EXEC.text.f11542` | `0xfffffe00091619a8` | `0xfffffe0009e46050` | unique |
| 14 | `_vsock_add_transport` | `0xfffffe0009163444` | `0xfffffe0009e47ab0` | unique |
| 15 | `_vsock_remove_transport` | `0xfffffe0009163488` | `0xfffffe0009e47af8` | unique |
| 16 | `__ZN16IOPlatformExpert_kc.TEXT_EXEC.text.f11565` | `0xfffffe00091634cc` | `0xfffffe0009e47b40` | unique |
| 17 | `__ZN15IOPMPowerSource15currentCapacityEv` | `0xfffffe00092fd888` | `0xfffffe0009fdec24` | unique |
| 18 | `__ZN15IOPMPowerSource11maxCapacityEv` | `0xfffffe00092fd94c` | `0xfffffe0009fdece8` | unique |
| 19 | `__ZN22IOInterruptEventSource7disableEv` | `0xfffffe0009305094` | `0xfffffe0009fe63b4` | unique |
| 20 | `__ZN22IOInterruptEventSource6enableEv` | `0xfffffe00093050f4` | `0xfffffe0009fe6414` | unique |
| 21 | `__ZN22IOInterruptEventSource11setWorkLoopEP10IOWorkLoop` | `0xfffffe0009305154` | `0xfffffe0009fe6474` | unique |
| 22 | `__ZN22IOInterruptEventSource4freeEv` | `0xfffffe0009305570` | `0xfffffe0009fe6880` | unique |
| 23 | `__ZN22IOInterruptEventSource20interruptEventSourceEP8OSObjectP9IOServiceiU13block_pointerFvPS_iE` | `0xfffffe0009305f50` | `0xfffffe0009fe724c` | unique |
| 24 | `__ZN21IOInterruptController26timeStampSpuriousInterruptEv` | `0xfffffe00093455c8` | `0xfffffe000a0263b0` | tie +1 |
| 25 | `__ZN21IOInterruptController30timeStampInterruptHandlerStartEiP17IOInterruptVector` | `0xfffffe00093455ec` | `0xfffffe000a0263e4` | empty |
| 26 | `__ZN21IOInterruptController28timeStampInterruptHandlerEndEiP17IOInterruptVector` | `0xfffffe00093455f4` | `0xfffffe000a0263f0` | empty |
| 27 | `__ZN16IOPlatformExpert_kc.TEXT_EXEC.text.f17419` | `0xfffffe0009366d08` | `0xfffffe000a04719c` | tie +47 |
| 28 | `__ZN5IORTC29getMonotonicClockAndTimestampEPyS0_` | `0xfffffe0009366d14` | `0xfffffe000a0471ac` | tie +47 |
| 29 | `__ZN5IORTC23setMonotonicClockOffsetEx` | `0xfffffe0009366d20` | `0xfffffe000a0471bc` | tie +47 |
| 30 | `__ZN5IORTC15setUTCTimeOfDayEmj` | `0xfffffe0009366d2c` | `0xfffffe000a0471cc` | unique |
| 31 | `__ZN5IORTC15getUTCTimeOfDayEPmPj` | `0xfffffe0009366d50` | `0xfffffe000a047200` | unique |
| 32 | `__ZN5IORTCC2EPK11OSMetaClass` | `0xfffffe00093672cc` | `0xfffffe000a04775c` | tie +115 |
| 33 | `__ZN5IORTCD2Ev` | `0xfffffe00093672f4` | `0xfffffe000a047788` | tie +178 |
| 34 | `__ZN9IOService31exclaveRegisterANEUpcallWorkEndEPNS_19IOExclaveProxyStateEU13block_pointerFbyyyE` | `0xfffffe0009393edc` | `0xfffffe000a076d24` | tie +47 |
| 35 | `__ZN17IONVRAMController9eraseBankEv` | `0xfffffe0009393ee8` | `0xfffffe000a076d34` | tie +47 |
| 36 | `__ZN5IORTC10gMetaClassE` | `0xfffffe000966b9b0` | `0xfffffe000a2d8878` | data |

</details>

### Preserving the two DriverKit records

**Both identifiers and all 15 personality names now survive the link. The original DriverKit identities do not.** The source contains prelink metadata for `com.apple.AppleUserHIDDrivers` and `com.apple.DriverKit.AppleUserECM`. Each names a userspace executable, but neither has a fileset image. [KDK extraction](../../VPhoneExecutable/VPhoneCommand/FirmwarePatcher/KernelCache/KDK/KDKExtraction.swift#L110-L141) reconstructs flat `.kext` directories containing just `Info.plist` for these records.

I varied only the two bundles on a scratch copy and used the same 487.100.11 builder, kernel, map and ordered ID lists each time. The base-only runs distinguish a packaging problem from an interaction with the six added drivers.

| Staged form | Base prelink IDs | Mixed prelink IDs |
| --- | ---: | ---: |
| Original reconstructed `.kext`, package type `DEXT`, executable named but absent | 186 | 192 |
| Change package type to `KEXT`, with or without the executable key | 186 | — |
| Move to `DriverExtensions/*.dext`, add that repository and omit the executable key | 186 | 192 |
| Keep `Extensions/*.kext` and type `DEXT`, omit only `CFBundleExecutable` | **188** | **194** |

The [experimental staging option](J226KernelCollection.swift) checks that each bundle contains only the expected plist. It saves the two original prelink dictionaries to `driverkit-original.plist`. I decoded that file and verified both dictionaries equal the originals. This separate file preserves the evidence for comparison. The linker receives only the staged copies.

For both linked collections, I compared all top-level values and every property of each personality. HID retained 13 personalities and ECM retained two. The only differences within them were `IOUserServerCDHash` and `kOSBundleDextUniqueIdentifier`, in all 15. The other seven changed top-level fields were the missing executable and `OSBundleUUID`, both paths, `_InfoPlistDigest`, `kOSBundleDextUniqueIdentifier` and `OSBundleTeamIdentifier` (Apple to None). The Mac's installed bundles have different arm64e UUIDs and SDK versions. I did not substitute them. Exact reproduction still needs the matching DriverKit inputs or evidence that the builder can preserve the original metadata.

#### Final offline relink

Both links exited zero with the same `KextExcludeList` warning as before. The control has all 188 requested IDs and 175 original executable UUIDs. The mixed IM4P has all 194 requested IDs, the original 175 executables and exactly the six donor executables. All 181 UUIDs match their inputs. The decoded five Exclave task records still match. I repeated the cross-image checks on the new output. All 420,478 original references and 17,010 references from new drivers matched, including **79 references to all 36 inferred targets**. This verifies the destinations chosen by the linker, independently of whether the candidate labels are correct.

| Builder output | Bytes | SHA-256 for this run |
| --- | ---: | --- |
| Control | 17,784,079 | `d7ec82f5bfe9d821ec5d290e0d84accb1c231d3196ff316d4badf7bad4fbbdf4` |
| Mixed | 17,964,907 | `87d023d02aeb792018e0dfa15879ba510a19a10841383f2660c79cf305aa35d6` |

The builder records absolute paths, so another staged root can change the output digest. These are unmodified builder outputs. No DriverKit executable, firmware patch or production recipe was added.

## 23E5207q boot results

**The baseline mixed image entered XNU with the virtual monitor and stopped at scalar `UMIN`.** The [CSSC retry](#cssc-emulation-on-m2-max) reached TCO, the [MTE retry](#mte-instruction-prototype-on-m2-max) reached AMX identification and the [AMX retry](#amx-emulation-on-m2-max) reached CPU cluster selection. The [E cluster and MTE register retry](#single-e-cluster-and-mte-system-registers) reached the memory configuration check. With the physical monitor the first blocker moved earlier, to a read of `TPIDR_EL2` inside SPTM. The original Apple images reproduced both failures independently of the six additions.

### Test setup and controls

I built the repository's [standalone VMM](../../VPhoneHypervisor/Makefile) at `e7eda1b3` and ran it on an M2 Max, macOS 27.2.1 (`26B131`). The mixed input was the [final 194-ID IM4P](#final-offline-relink), SHA-256 `87d023d02aeb792018e0dfa15879ba510a19a10841383f2660c79cf305aa35d6`. Each configuration used a separate scratch folder, two vCPUs, 4 GiB RAM, headless display, PCI, OpenSEP and the release vphone600 SEP firmware. I disabled paravirtual graphics and persistent translation caching. There was no installed VM disk, host network bridge or shared folder.

These were [direct boots](../../VPhoneHypervisor/vphone_hv_boot.c#L1619-L1642) into the IPSW's restore ramdisk `094-39914-031.dmg` with its trust cache and the shared release TXM. The DeviceTree was `vphone600ap` except for the last row. The VMM still supplied virtual hardware and its normal monitor handoff, including empty CL4 ranges. The runs tested early execution. They did not attempt a restore, an installed OS boot or an SK launch.

| SPTM | Kernelcache | Furthest confirmed point | How the run ended |
| --- | --- | --- | --- |
| `vresearch1` | Original `vphone600` | TXM complete, second CPU online, `md0` mounted, `launchd` started the restore environment | Bounded by the test watchdog |
| `vresearch1` | Original `j226c` | TXM complete, XNU boot code | `UMIN` exception, vCPU loop exited |
| `vresearch1` | Rebuilt `j226c` control | Same | Same |
| `vresearch1` | **Mixed** | Same | Same |
| `t8142` | Original `vphone600` | Monitor startup, no TXM completion | `TPIDR_EL2` exception, watchdog |
| `t8142` | Original `j226c` | Same | Same |
| `t8142` | Rebuilt `j226c` control | Same | Same |
| `t8142` | **Mixed** | Same | Same |
| `t8142` | **Mixed**, `j226cap` DeviceTree | Same | Same |

In the stock virtual run the VMM recorded first UART output at 276 ms, root mount at 509 ms and `launchd` at 518 ms. The serial log confirmed `BSD root: md0` and `Restore environment starting.` All eight other configurations had zero UART bytes and zero secondary CPU starts. The early verbose warning about a write to `S2_0_c1_c0_4` also appeared in the successful control. It did not stop that boot.

### Virtual SPTM reaches the kernel

With the mixed image the last monitor message was `TXM bootstrap complete.` The saved exception address was in XNU's `__TEXT_BOOT_EXEC,__bootcode`, in a loop scanning Mach-O segment commands for a minimum address. This is consistent with [XNU's early collection setup](https://github.com/apple-oss-distributions/xnu/blob/xnu-12377.1.9/osfmk/arm/arm_init.c#L232-L279). I could identify the code by its instructions and section, without assigning it an exact symbol from a different build.

The faulting instruction was `umin x8, x11, x8`. Arm specifies [scalar UMIN (register)](https://support.arm.com/documentation/ddi0602/2023-09/Base-Instructions/UMIN--register---Unsigned-Minimum--register--) as part of FEAT_CSSC. This host reported `hw.optional.arm.FEAT_CSSC: 0`. The guest raised a synchronous exception with `ESR_EL1 = 0x02000000` (exception class zero). I verified that the instruction in guest memory at the saved address still matched the original file. The same instruction faulted at boot-segment offset `+0x49a4` in all three T8142 kernels.

This failure ended the run in about 0.3–0.4 seconds with 125 hypervisor calls, well before either the 8- or 12-second watchdog. The [vector handler](../../VPhoneHypervisor/vphone_hv_trap.c#L1374-L1391) received slot zero (`0x47e0`) outside guarded execution and returned false with emulation off. That [ends the vCPU loop](../../VPhoneHypervisor/vphone_hv_vcpu.c#L1872), but the [CLI worker](../../VPhoneHypervisor/vphone_hv_cli.c#L91-L98) still returned zero. **Exit status alone would have classified this failed boot as a success.**

### T8142 SPTM stops before the kernel

The monitor itself executed `mrs x8, TPIDR_EL2` from guest EL1. Arm's [TPIDR_EL2 access rules](https://support.arm.com/documentation/ddi0601/2024-03/AArch64-Registers/TPIDR-EL2--EL2-Software-Thread-ID-Register) make that read undefined at EL1 in the absence of the relevant nested virtualization behavior. The [VMM creates the default VM](../../VPhoneHypervisor/vphone_hv_main.c#L652-L653) and [starts CPU 0 at EL1](../../VPhoneHypervisor/vphone_hv_cli.c#L91-L94). This Mac also reported no guest EL2 support.

All five T8142 monitor runs recorded the same saved instruction and exception class, 21 hypervisor calls and no kernel output. The watchdog found CPU 0 in the monitor's wait loop. In the mixed case the count stayed at 21 with watchdog limits of 3, 8 and 12 seconds. Changing the kernelcache or substituting the J226 DeviceTree did not move this failure. This establishes an early monitor execution requirement for this build. It does not establish the requirements of the Secure Kernel itself.

### How the fault sites were verified

I first reproduced the stops with the standalone VMM's verbose exit log and benchmark JSON. I then used a scratch build with additional logging only. It recorded the [loaded segment ranges](../../VPhoneHypervisor/vphone_hv_boot.c#L1723-L1763), stop reason, saved execution mode and the instruction at the translated exception return address. I used [the VMM's guest address translation](../../VPhoneHypervisor/vphone_hv_mmu.c#L91-L103) to map `ELR_EL1` to a physical address, subtracted the loaded segment base and added the segment's file offset. I compared the word with the decompressed input and decoded it with `ARM64Disassembler`. No exception handling or guest instruction behavior changed for this check.

| Mixed run with virtual tree | Saved `ELR_EL1` | Guest physical address | Segment and relative offset | Decompressed file offset |
| --- | --- | --- | --- | --- |
| `vresearch1` | `0xfffffe002a3ec9a4` | `0x862d89a4` | XNU `__TEXT_BOOT_EXEC + 0x49a4` | `0x31949a4` in mixed KC |
| `t8142` | `0xfffffe0007351280` | `0x87351280` | SPTM `__TEXT_EXEC + 0x5d280` | `0xf9280` in SPTM |

The unmodified and rebuilt J226 controls put the XNU instruction at file offset `0x30f89a4`. The virtual addresses above belong to individual runs. The final PC in each verbose log was in an exception vector or wait loop. Using it instead of the saved exception address would misidentify the blocker.

**The experiment stopped before driver attachment.** It cannot validate the six drivers at runtime, distinguish the ambiguous linker bindings, exercise DriverKit matching or establish Exclave isolation. The two different failures explain why the next test depends on which monitor is under study.

### CSSC emulation on M2 Max

**The mixed kernel passed the original `UMIN` fault. The next confirmed fault with CSSC alone was `msr TCO, #1` during a string comparison in early XNU.** The original and relinked J226 controls reproduced it. All three stopped before the first UART byte or secondary CPU start.

I rebuilt the standalone VMM with the [CSSC decoder](../../VPhoneHypervisor/vphone_hv_xlat.c#L45-L82) and an opt-in [exception handler](../../VPhoneHypervisor/vphone_hv_trap.c#L785-L832). I kept the 23E5207q inputs, virtual `vresearch1` SPTM, `vphone600ap` tree and restore ramdisk from the [baseline](#test-setup-and-controls). The mixed IM4P hash was unchanged. The separate `t8142` monitor failure precedes this path.

| Kernelcache | CSSC fallback | Emulations on CPU 0 | Result |
| --- | --- | ---: | --- |
| Mixed | Off | 0 | Original `UMIN` stop after 125 hypervisor calls, 354 ms |
| Mixed | On | 45 | 178 hypervisor calls, then watchdog in XNU's synchronous vector |
| Original `j226c` | On | 45 | Same |
| Relinked `j226c` control | On | 45 | Same |
| Original `vphone600` | On | 0 | Mounted `md0` at 549 ms and reached `launchd` at 559 ms |

The three J226 configurations gave the same counts with 5- and 12-second watchdogs. A trace recorded nine executions at each of five `__TEXT_BOOT_EXEC` offsets. They were `UMIN` at `+0x49a4`, `+0x4fb0` and `+0x4fc8`, and `UMAX` at `+0x4fb4` and `+0x4fcc`. The 45 emulations cover this early scan. They provide no runtime evidence for the six drivers.

#### What the prototype handles

`VPHONE_HV_EXPERIMENTAL_CSSC=1` enables a fallback while the existing monitor vectors still receive early XNU exceptions. It accepts only unguarded synchronous AArch64 EL1 exceptions at the expected vector entry, with `ESR_EL1 = 0x02000000` and a matching saved mode. It fetches the word at the translated `ELR_EL1`, computes the register result, restores the saved processor state including flags and resumes at `ELR_EL1 + 4`. Other instructions retain the existing failure path.

The decoder supports scalar W and X forms of `ABS`, `CNT`, `CTZ`, `SMAX`, `UMAX`, `SMIN` and `UMIN`. The min/max forms take a register or an eight-bit immediate, [signed](https://support.arm.com/documentation/ddi0602/2025-09/Base-Instructions/SMAX--immediate---Signed-maximum--immediate--) or [unsigned](https://support.arm.com/documentation/ddi0602/2025-09/Base-Instructions/UMAX--immediate---Unsigned-maximum--immediate--) as appropriate. [Arithmetic tests](../../VPhoneHypervisor/Tests/CSSCTests.c) use [assembler-generated words](../../VPhoneHypervisor/Tests/CSSCInstructions.s) and C reference results, including every immediate encoding. [Register tests](../../VPhoneHypervisor/Tests/CSSCTrapTests.c) exercise the HVC handler with simulated register state and check flags, PC, aliased operands, zero registers and rejection of unrelated exceptions.

The CSSC fallback adds no writes to guest code and leaves CPU feature registers unchanged. With CSSC alone, the fallback loses visibility when XNU installs its own vectors. The [MTE experiment](#mte-instruction-prototype-on-m2-max) adds a second opportunity at those vectors. It provides no EL0 or guarded-mode coverage and makes no timing guarantees. The repository's separate [kernel CSSC fallback](../Guest/iphone_duo_bringup.md#kernel-cssc-fallback-2026-10-25) handles EL0 instructions after XNU is running. It cannot receive this early EL1 fault.

#### Distinguishing the first fault from the vector loop

At watchdog expiry both PC and `ELR_EL1` pointed at `VBAR_EL1 + 0x200`, the EL1 SP1 synchronous vector. Its first instruction was `msr TCO, #0`. The [XNU vector layout](https://github.com/apple-oss-distributions/xnu/blob/f6217f891ac0bb64f3d375211650a4c1ff8ca1ea/osfmk/arm64/locore.s#L424-L447) places the EL1 SP0 synchronous vector at the base. That entry also started with `msr TCO, #0`. A fault on vector entry overwrites the saved return address.

To recover the earlier exception, I used a separate diagnostic build that stopped on an instruction fetch at the SP0 vector **before** its first instruction ran. It alternated guest execute watches between the comparison and vector pages, allowing unrelated fetches to proceed. The saved mode was EL1t and the syndrome was `0x02000000`. I translated the saved address and checked the guest instruction against the decompressed file with `ARM64Disassembler`.

| Kernelcache | Saved `ELR_EL1` on SP0 entry | Guest physical address | File offset of `msr TCO, #1` | File offset of SP1 vector |
| --- | --- | --- | --- | --- |
| Mixed | `0xfffffe0029b2f51c` | `0x85a1b51c` | `0x28d751c` | `0x28d3200` |
| Original and relinked `j226c` | `0xfffffe00299f751c` | `0x859b351c` | `0x283b51c` | `0x2837200` |

The [matched map](#t8142-symbol-map-and-link-retry) labels the original comparison routine `_strncmp` at unslid `0xfffffe000983f4d0`. The fault is at `+0x4c`. The name comes from the cross-build match. The instruction and offset were verified independently in all three images.

Arm specifies that [`MSR` immediate writes to PSTATE.TCO](https://support.arm.com/documentation/ddi0602/2025-09/Base-Instructions/MSR--immediate---Move-immediate-value-to-special-register-) require FEAT_MTE. This M2 Max reported `hw.optional.arm.FEAT_MTE = 0` and `hw.optional.arm.FEAT_MTE2 = 0`. The CSSC prototype leaves memory tagging untouched. Handling a TCO write alone would provide no evidence of tag storage, checking or fault delivery.

### MTE instruction prototype on M2 Max

**With CSSC and the MTE prototype enabled and AMX emulation off, the 23E5207q mixed kernel passed the TCO fault and printed its first XNU panic.** The original and relinked J226 controls printed the same message.

```text
panic: AMXIDR_EL1 doesn't advertise any known version of AMX @machine_routines_apple.c:174
Kernel panicked very early before serial init, spinning forever...
```

This retry used the [same direct boot setup](#test-setup-and-controls) on the M2 Max, with `vresearch1`, the virtual DeviceTree and the restore ramdisk. I compared all four kernelcache inputs byte for byte with the originals from the previous experiment. The new code runs in the standalone VMM. It leaves the source IM4Ps unchanged.

| Kernelcache | CSSC | MTE prototype | CSSC emulations | Hypervisor calls | Outcome |
| --- | --- | --- | ---: | ---: | --- |
| Mixed | Off | Off or on | 0 | 125 | Original `UMIN` fault |
| Mixed | On | Off | 45 | 178 | TCO fault and vector loop |
| Mixed | On | On | 54 | 352 | AMX panic, watchdog at 12 seconds |
| Original and relinked `j226c` | On | On | 54 each | 352 each | Same panic, watchdog at 6 seconds |
| Original `vphone600` | On | On | 0 | Varies | Mounted `md0` at 612 ms and reached `launchd` at 621 ms, zero TCO accesses |

The mixed run recorded its first output at 355 ms. All three J226 configurations wrote 158 characters through the [early console hook](../../VPhoneHypervisor/vphone_hv_trap.c#L1478). That hook sets `first_uart` and increments `hvc.uart_putc` in the benchmark JSON. The separate [UART MMIO counter](../../VPhoneHypervisor/vphone_hv_mmio.c#L164) stayed at zero. No second CPU, root mount, driver attachment or Secure Kernel startup was observed.

#### How far the emulator goes

Arm distinguishes [instruction-only MTE from in-memory allocation tags and checking](https://support.arm.com/documentation/ddi0601/2024-03/AArch64-Registers/ID-AA64PFR1-EL1--AArch64-Processor-Feature-Register-1?lang=en). This prototype implements a **subset of the instructions**. It makes no change to the guest's reported MTE level.

- The [opt-in gate](../../VPhoneHypervisor/vphone_hv_main.c#L663-L672) requires an HVF guest MTE field of zero and a direct ramdisk boot. The [VMM translator](../../VPhoneHypervisor/vphone_hv_boot.c#L770-L775) converts TCO accesses in the kernel's executable and boot segments into hypervisor calls. This includes the first instruction of the synchronous vectors, where waiting for another undefined-instruction exception would cause recursion.
- The [handler](../../VPhoneHypervisor/vphone_hv_trap.c#L834-L858) keeps a TCO bit per vCPU. It accepts immediate writes and register reads and writes. On a synchronous vector entry it first checks whether the interrupted instruction can be emulated. If so, the interrupted code resumes with TCO preserved. Otherwise XNU continues through its own vector. The prototype does not model TCO across all exception returns.
- The [register emulator](../../VPhoneHypervisor/vphone_hv_xlat.c#L6-L43) handles `ADDG`, `SUBG`, `IRG`, `GMI`, `SUBP` and `SUBPS` in the unguarded EL1 path. With allocation tag access disabled, [Arm's tag selection rules](https://www.scs.stanford.edu/~zyedidia/arm64/shared_pseudocode.html) give a zero tag for `ADDG`, `SUBG` and `IRG`. These operations were exercised in [tests](../../VPhoneHypervisor/Tests/MTETests.c). The boot trace exercised only the two immediate TCO writes.

**Memory protection remains unimplemented.** The VMM has no allocation-tag store, `LDG`/`STG` emulation, ordinary load/store tag checks or tag fault delivery. [Hypervisor.framework maps memory at page granularity](https://developer.apple.com/documentation/hypervisor/hv_vm_map%28_%3A_%3A_%3A_%3A%29). The existing VMM receives no callback for each permitted native memory access. A faithful software model would need to observe relevant accesses, associate tags with physical 16-byte granules across aliases, enforce checks and deliver faults. A TCO register alone cannot test any of those properties.

#### Locating the AMX panic

A diagnostic build logged TCO transitions and the final unguarded system-register reads. I compared the translated addresses with the loaded segments and decoded the original instructions with `ARM64Disassembler`. All offsets below are in the decompressed collection.

| Kernelcache | TCO set | TCO cleared | Final identification read |
| --- | --- | --- | --- |
| Mixed | `0x28d751c` | `0x28d7664` | `0x2ad5fb4` |
| Original and relinked `j226c` | `0x283b51c` | `0x283b664` | `0x2a39fb4` |

Nine further CSSC instructions arrived through the XNU vectors, seven `UMIN`, one `UMAX` and one `ABS`. The last saved exception address identifies a handled instruction. The panic text and register trace identify the subsequent failure.

In each case the [VMM register handler](../../VPhoneHypervisor/vphone_hv_trap.c#L507-L528) returned zero for `mrs x8, S3_6_C15_C2_7`. In the mixed run the instruction was at guest PC `0xfffffe0029d2dfb4`, physical address `0x85c19fb4`. The zero path references the AMXIDR diagnostic at file offset `0x5dcbb` and supplies line 174. This identifies the guest-visible value that led to the panic. It says nothing about the physical Mac's AMX version. The [public XNU source at that line](https://github.com/apple-oss-distributions/xnu/blob/f6217f891ac0bb64f3d375211650a4c1ff8ca1ea/osfmk/arm/machine_routines_apple.c#L169-L180) differs from the shipping kernel.

### AMX emulation on M2 Max

**The M2 Max executed Apple AMX in a macOS process. The same instructions faulted in a default Hypervisor.framework VM.** The [software prototype](../../VPhoneHypervisor/vphone_hv_amx.c) completed a small matrix computation in the VM. The 23E5207q mixed kernel used only the identification register before it reached a different panic.

#### Native execution and software comparison

I found no public Apple AMX enable switch, register file or save/restore API in the [Hypervisor.framework](https://developer.apple.com/documentation/Hypervisor) headers in the macOS 27.3 SDK. The `hv_vcpu_get_sme_state` and `hv_vcpu_get_sme_za_reg` interfaces in `hv_vcpu.h` describe Arm SME. They do not expose Apple's AMX instruction set. I tested the default VM configuration used by vPhone on macOS 27.2.1 (26B131). These observations cover this host and API configuration.

The [Swift probe](../../VPhoneHypervisor/Tests/AMXProbe.swift) uses two 16 KiB guest pages, one for code and vectors and one for data, with a fresh vCPU per case. It loads two vectors of 16 floats starting at 1 and 2. The [common assembly sequence](../../VPhoneHypervisor/Tests/AMXInstructions.s) runs `SET`, `LDX`, `LDY`, `FMA32`, `STZ`, `CLR`. Starting with a zero accumulator, the first output row should be 2, 4, …, 32. The raw guest tests run without vPhone's instruction translator or register model.

| Test | Observed result |
| --- | --- |
| Host process, explicit native test | All 16 output floats matched |
| EL1 control | Moved 42 to X4 and reached the completion HVC |
| EL1 read of `S3_6_C15_C2_7` | HVF system-register exit `0x623fbc85`. The read did not complete |
| EL1 write of `0x100` to `S3_4_C15_C1_4` as seen in XNU | HVF system-register exit `0x62393c82`. The write did not complete |
| Raw guest EL1 and EL0 computation | Both faulted on `SET` at entry + 16. Guest `ESR_EL1 = 0xfe000003`, vector slots 4 and 8 respectively |
| EL1 with the [vPhone exception dispatcher](../../VPhoneHypervisor/Tests/AMXProbe.h) | Six instructions emulated, completion HVC reached, all 16 floats matched |

The raw tests distinguish a guest synchronous exception from an HVF system-register exit. The probe's vectors report exceptions with HVC. Simply returning a version to XNU cannot make the guest execute AMX natively. Only the explicit host test runs AMX directly. The VMM implements the guest operations in software.

#### What the prototype models

- `VPHONE_HV_EXPERIMENTAL_AMX=1` selects a [direct ramdisk experiment](../../VPhoneHypervisor/vphone_hv_main.c#L658-L662). It defaults off and excludes DFU, disk boot and snapshot restore. [Warm snapshot saves](../../VPhoneHypervisor/vphone_hv_vcpu.c#L861-L869) are unavailable with the experiment enabled. The AMX change uses existing register and vector handling. It adds no guest binary patch or translation-cache variant.
- The [unguarded register handler](../../VPhoneHypervisor/vphone_hv_trap.c#L514-L521) exposes read-only `AMXIDR_EL1 = 1`. In the mixed collection, the read at `0x2ad5fb4` is followed by tests of bits 5 through 0. Bit 0 selects version 1 at `0x2ad5fd8`. This is the lowest version recognized by this kernel. It is a synthetic choice, with no measurement of the host's version or claim of complete v1 support.
- The [exception handler](../../VPhoneHypervisor/vphone_hv_trap.c#L761-L805) accepts the observed syndrome at an unguarded EL1 synchronous vector, validates the saved state and decodes the interrupted instruction. Each vCPU has private X, Y and Z registers. The model supports `SET` and `CLR`, [single-row loads and stores](https://github.com/corsix/amx/blob/main/ldst.md) for all three banks and aligned, unmasked [FP32 matrix multiply-accumulate](https://github.com/corsix/amx/blob/main/fma.md). Instruction fields follow the [community description of Apple AMX encodings](https://github.com/corsix/amx/blob/main/aarch64.md). [Unit tests](../../VPhoneHypervisor/Tests/AMXTests.c) check all 256 results after two accumulations, nonzero row selection, register isolation and bounds.
- Transfers are limited to 64 bytes inside guest DRAM above the firmware reservation while stage 1 translation is off. Unsupported modes and addresses remain unhandled. There is no EL0 emulation, translated data access, full floating-point environment, lazy ownership or guest thread context management. This cannot establish AMX isolation or run arbitrary AMX applications.

#### Mixed boot with AMX enabled

I byte-compared all four kernelcaches with the previous inputs and kept the virtual monitor, virtual DeviceTree, restore ramdisk, two vCPUs and 4 GiB of RAM. CSSC and the MTE instruction prototype were on throughout. The comparison used verbose logging and disabled the translation cache.

| Kernelcache | AMX experiment | ID reads / emulated / rejected | CSSC operations | Outcome |
| --- | --- | --- | ---: | --- |
| Mixed, 4 s | Off | Counters off | 54 | Original AMXIDR panic, 352 hypervisor calls |
| Mixed, 5 s and 12 s | On | 1 / 0 / 0 | 635 | Cluster panic, 933 calls each |
| Original and relinked `j226c`, 5 s and 6 s each | On | 1 / 0 / 0 per run | 635 | Same cluster panic, 933 calls each |
| Original `vphone600`, 5 s | On | 0 / 0 / 0 on both CPUs | 0 | Mounted root at 615 ms, reached `launchd` at 643 ms |

```text
panic: Unexpected cluster type 0 @processor.c:2022
Kernel panicked very early before serial init, spinning forever...
```

All six J226 runs with the experiment enabled logged `tco=6 set=3 vectors=590 arithmetic=0` and 118 early console characters. The 12-second mixed run produced its first output at 351 ms. No second CPU came online and no root mount or `launchd` was observed. All eight VMM processes exited with status zero. **The boot demonstrates progress through AMX identification only.** Evidence for instruction execution comes from the separate computation above.

#### Locating the cluster panic

I located the diagnostic string at decompressed mixed file offset `0x4ced9` and used `ARM64Disassembler` to find its `ADRP` and `ADD` reference at `0x29734d0`. The block at `0x29734bc` supplies line 2022 and the unexpected value. Its predecessor at `0x2973368` loads a cluster type and accepts only 1 or 2. The original J226 kernel has the same comparison at `0x28d7368`.

| 23E5207q DeviceTree | CPU nodes | `cluster-type` | `cluster-id` | `reg` |
| --- | --- | --- | --- | --- |
| `vphone600ap` | 32 × `ARM,v8`, [trimmed to two](../../VPhoneHypervisor/vphone_hv_boot.c#L1872) | Absent | Absent | 0 and 1 retained |
| `j226cap` | 6 × `apple,sawtooth` | E | 0 | 0–5 |
| `j226cap` | 4 × `apple,everest` | P | 1 | `0x100`–`0x103` |

The [public XNU enumeration](https://github.com/apple-oss-distributions/xnu/blob/f6217f891ac0bb64f3d375211650a4c1ff8ca1ea/osfmk/arm/machine_routines.h#L259-L263) assigns 0 to SMP, 1 to E and 2 to P. Its [topology parser](https://github.com/apple-oss-distributions/xnu/blob/f6217f891ac0bb64f3d375211650a4c1ff8ca1ea/osfmk/arm64/machine_routines.c#L1207-L1214) defaults to SMP, and its [processor code](https://github.com/apple-oss-distributions/xnu/blob/f6217f891ac0bb64f3d375211650a4c1ff8ca1ea/osfmk/kern/processor.c#L1919-L1935) handles that case. The shipping J226 comparison rejects it. The AMX experiment kept the tree unchanged. The [next comparison](#single-e-cluster-and-mte-system-registers) varied the cluster type alone.

### Single E cluster and MTE system registers

**The mixed kernel passed CPU cluster selection and MTE register setup. It then reported a mismatch between the virtual SPTM and the J226 kernel's memory configuration.** The original `kernelcache.release.j226c` and the relinked J226 control reported the same mismatch. This result is independent of adding the six virtualization kexts.

#### Isolating the topology issue

I first tested scratch copies of the 23E5207q virtual DeviceTree with two vCPUs. I kept `reg` at 0 and 1 and left `cluster-id` absent. With no `cluster-type` or a two-byte zero value, the mixed kernel panicked on type 0. Setting both types to `E` or both to `P` reached the same later instruction. Only two bytes differed between the zero and E trees, one per CPU. The E result repeated with the original J226 kernel. The first scratch serialization omitted [template sanitization](../../VPhoneHypervisor/vphone_hv_fw.c#L466-L472) and caused an earlier tunable-size panic even in the control. I discarded that comparison and repeated it with the normal sanitization step.

The implemented [direct-boot option](../../VPhoneHypervisor/vphone_hv_boot.c#L1871-L1883) uses the original IM4P. Set `VPHONE_HV_EXPERIMENTAL_E_CLUSTER=1` to label all retained CPUs as one efficiency cluster. It defaults off and applies only to direct ramdisk boots. The [DeviceTree helper](../../VPhoneHypervisor/vphone_hv_fw.c#L416-L442) requires one node per vCPU with 32-bit `reg` values in order from zero, and no existing `cluster-type` or `cluster-id`. An incompatible tree fails the opt-in boot. Each CPU gets `cluster-type` as `45 00` and a 32-bit zero `cluster-id`. CPU identity, `compatible`, MPIDR, PSCI and the GIC remain unchanged. The label describes guest topology only. It does not pin host threads to efficiency cores.

This models one cluster. A full 6E + 4P J226 layout would exceed the [eight-vCPU limit](../../VPhoneHypervisor/vphone_hv.h#L17). The [PSCI handlers](../../VPhoneHypervisor/vphone_hv_psci.c#L196-L216) also reject second-cluster IDs such as `0x100`, and the [per-CPU state lookup](../../VPhoneHypervisor/vphone_hv_boot.c#L889-L893) uses only the low six MPIDR bits. A second cluster would require a consistent mapping from affinities to distinct vCPU indices.

#### MTE system registers

With the E cluster and the earlier MTE model, CPU 0 reported `Undefined kernel instruction` at `0xfffffe0029d1c8e4`, word `0xd53810c8`. I decoded the following accesses with `ARM64Disassembler` and compared them with the new verbose trace. Offsets are in the decompressed collections.

| Access in order | Mixed | Original and relinked J226 |
| --- | --- | --- |
| `MRS X8, GCR_EL1` | `0x2ac48e4` | `0x2a288e4` |
| `MSR GCR_EL1, X8` after setting RRND | `0x2ac48ec` | `0x2a288ec` |
| `MSR RGSR_EL1, X8` | `0x2ac48fc` | `0x2a288fc` |

The [extended handler](../../VPhoneHypervisor/vphone_hv_trap.c#L726-L759) uses the existing `VPHONE_HV_EXPERIMENTAL_MTE=1` option and unguarded EL1 synchronous exception path. Each vCPU has separate, initially zero register state. Reads and writes use the defined fields of [GCR_EL1](https://support.arm.com/documentation/111107/2026-06/AArch64-Registers/GCR-EL1--Tag-Control-Register-) and [RGSR_EL1](https://arm.jonpalmisc.com/latest_sysreg/AArch64-rgsr_el1). The seed field spans bits 23–8 with RRND clear and 55–8 with RRND set. The model stores both status bits in [TFSR_EL1](https://support.arm.com/documentation/ddi0601/2024-06/AArch64-Registers/TFSR-EL1--Tag-Fault-Status-Register--EL1-) and [TFSRE0_EL1](https://support.arm.com/documentation/ddi0601/2026-09/AArch64-Registers/TFSRE0-EL1--Tag-Fault-Status-Register--EL0--). Only [tests](../../VPhoneHypervisor/Tests/CSSCTrapTests.c) exercised the two status registers. The guest still reports MTE level zero. The model does not generate random tags, advance the seed, store allocation tags, enforce tag checks or deliver tag faults.

#### Boot results and the SPTM mismatch

I rebuilt the standalone VMM on M2 Max and byte-compared the four kernelcaches and the virtual DeviceTree with the previous inputs. Each run used the `vresearch1` SPTM, virtual platform, two vCPUs, restore ramdisk, CSSC, MTE and AMX experiments. The main comparison used 4 GiB and disabled the translation cache.

| Input and configuration | MTE system register accesses | Hypervisor calls | Furthest observation |
| --- | ---: | ---: | --- |
| Mixed, cluster option off | 0 | 933 | Original cluster type 0 panic |
| Mixed, E cluster, intermediate build before register support | 0 | 972 | Undefined `MRS X8, GCR_EL1` |
| Mixed, E cluster, 6 s and 12 s | 3 | 1,030 each | `ARM_LARGE_MEMORY` mismatch |
| Original and relinked J226, E cluster, 6 s each | 3 each | 1,030 each | Same mismatch |
| Original `kernelcache.release.vphone600`, E cluster, 5 s | 0 on both CPUs | Varies | Second CPU started, root mounted at 623 ms, `launchd` at 633 ms |

```text
panic: Mismatch of ARM_LARGE_MEMORY in SPTM (0)/XNU (0x10) @arm_init_sptm.c:1047
```

The 12-second mixed run recorded its first console character at 354 ms. The J226 runs with both changes logged 698 CSSC operations, `tco=6 set=3 vectors=656 arithmetic=0 sysregs=3`, one AMX ID read, zero AMX operations and 148 early console characters. None started a second CPU, mounted root or reached driver attachment or Secure Kernel startup. All VMM runs exited with status zero, including the panics.

The [public XNU startup check](https://github.com/apple-oss-distributions/xnu/blob/f6217f891ac0bb64f3d375211650a4c1ff8ca1ea/osfmk/arm64/sptm/arm_init_sptm.c#L900-L926) compares a flag supplied by SPTM with a compile-time XNU setting. The shipping mixed image tests bit 4 at `0x2ac4908`, then supplies the observed diagnostic values and line 1047 at `0x2ac4c08` when that bit is clear. **`0x10` is a feature mask.** Repeating with 2 GiB yielded exactly the same panic and register trace. In [public XNU](https://github.com/apple-oss-distributions/xnu/blob/f6217f891ac0bb64f3d375211650a4c1ff8ca1ea/osfmk/arm64/sptm/pmap/pmap.h#L115-L123), the option changes the bootstrap page-table reservation from 8 to 34 pages. The [follow-up survey](#virtual-sptm-compatibility-survey) checked which word each kernel actually reads.

### Virtual SPTM compatibility survey

**The 23E5207q virtual monitor already supplies the required memory flags for its own kernels. I found no virtual monitor that passed the J226 check.** The earlier panic shows what J226 read. The virtual and physical kernels disagree on where to read it.

#### Where XNU reads the flags

[Public XNU copies the SPTM boot arguments](https://github.com/apple-oss-distributions/xnu/blob/f6217f891ac0bb64f3d375211650a4c1ff8ca1ea/osfmk/arm64/sptm/arm_init_sptm.c#L696-L700) and later [checks the memory configuration](https://github.com/apple-oss-distributions/xnu/blob/f6217f891ac0bb64f3d375211650a4c1ff8ca1ea/osfmk/arm64/sptm/arm_init_sptm.c#L900-L926). I traced both checks in the shipping kernels. Each kernel below requires bit 4 (`ARM_LARGE_MEMORY`) set and bit 5 (`ARM_LARGE_MEMORY_KERNONLY`) clear. The expected result of `feature_flags & 0x30` is therefore `0x10`.

| Build | Kernelcache | Flag load in decompressed file | Offset in SPTM arguments |
| --- | --- | ---: | ---: |
| 23E5207q | `kernelcache.release.vphone600` | `0x1d50cb0` | `+0x340` |
| 23E5207q | `kernelcache.release.vresearch101` | `0x1ba8cb0` | `+0x340` |
| 23E5207q | `kernelcache.release.j226c` | `0x2a28904` | `+0x348` |
| 23E5207q | [Final mixed kernelcache](#final-offline-relink) | `0x2ac4904` | `+0x348` |
| 23E244 | `kernelcache.release.vresearch101` | `0x1b8f7e0` | `+0x340` |
| 24B115 | `kernelcache.release.vresearch101` | `0x251f788` | `+0x358` |

A temporary VMM diagnostic sampled only those two bits from J226's copy of the boot arguments at CPU 0's existing `MSR RGSR_EL1` trap, just before the flag load. With **all 11 distinct 23-series monitors**, the mixed kernel's copy held `0x10` at `+0x340` and zero at `+0x348` after masking. With 24B115 it also saw zero at `+0x348`. The newer virtual kernel reads farther into the structure. J226's copy alone cannot establish the value delivered to that kernel. The observer made no changes to guest code, register state or boot arguments.

The same-build comparison points to a difference in the SPTM–XNU boot argument layout. It explains why the diagnostic prints zero even when the virtual kernel expects and receives the required bits. It does not establish a uniform eight-byte shift, compatible page-table reservations or a compatible runtime monitor interface.

#### Search coverage

On 2026-12-22 I found 30 distinct Apple-hosted OS archive URLs in the [public PCC release data](https://security.apple.com/blog/pcc-security-research/), including all 16 cloudOS URLs in the [vPhone catalog](../../VPhoneKit/VPhoneCoreKit/Firmware/VPhoneFirmwareCatalog.swift). Entry `00027` from 2024-09-23 (`69fd2c17…`, no OS build listed) returned HTTP 403. The remaining **29 archives** had 74 virtual build identities, 16 for `vphone600ap` and 58 for `vresearch101ap`. All selected `Firmware/sptm.vresearch1.release.im4p`. Their manifest digests and file contents identified **19 distinct monitors**. The [per-build inventory](virtual_sptm_survey.tsv) records the source URLs, UUIDs, SHA-384 digests and representative builds tested.

I also checked the [UniversalMac archives](../../VPhoneExecutable/VPhoneCommand/FirmwarePatcher/KernelCache/Builder/KernelCollectionToolchain.swift#L46-L68) for 24B83, 24G90, 25F71 and 26B131. None of their 12 `vma2macosap` identities selected an SPTM, and the archives had no standalone virtual SPTM to try. This search covers publicly retrievable images in those sources.

#### Boot results on M2 Max

I used the standalone VMM at `e40312a1`, two vCPUs, 4 GiB, the single E cluster, CSSC, MTE and AMX experiments, and no translation cache. All trials kept the 23E5207q restore ramdisk, trust cache and SEP inputs fixed. Each ran in a scratch directory without an installed disk or network.

I screened all 19 monitors with the original 23E5207q J226 kernel. Changing only SPTM left seven runs at the memory panic, five without a TXM bootstrap completion message and seven with seed-size errors. For the 12 early stops I repeated the test with each monitor's own TXM and `vresearch101ap` DeviceTree together. Seven more reached the same memory panic, including 22C161 and 22D72.

**In total, 14 monitors reproduced the panic and five remain inconclusive.** 22B15054b and 22B83 reported a short random seed field. 22F30, 22F76 and 22G86 expected 256 seed bytes and received 24. None of the seven 22-series companion kernels contained the exact memory diagnostic used to identify the configuration.

I retried the unchanged mixed IM4P (SHA-256 `87d023d02aeb792018e0dfa15879ba510a19a10841383f2660c79cf305aa35d6`) with all 12 monitors whose matching virtual kernels demonstrably require both memory settings. Each control used the representative build's own `kernelcache.release.vresearch101`, DeviceTree, TXM and SPTM.

| Representative builds | DeviceTree and TXM for mixed boot | Mixed J226 | Matching virtual kernel |
| --- | --- | --- | --- |
| 23E5207q, 23E244, 23F5069b, 23F75, 23G71, 23G82, 23H20 | Fixed 23E5207q `vphone600ap` tree and TXM | 7 memory panics | 7 reached `launchd` |
| 23B85, 23C55, 23D5114d, 23D129 | Each build's `vresearch101ap` tree and TXM | 4 memory panics | 4 started CPU 1, then panicked before mounting root |
| 24B115 | Its `vresearch101ap` tree and TXM | 1 memory panic | Reached `launchd` |

**All 12 mixed boots stopped at `Mismatch of ARM_LARGE_MEMORY in SPTM (0)/XNU (0x10) @arm_init_sptm.c:1047` before CPU 1 started.** An additional stock 23E5207q `vphone600` control reached `launchd`. Repeats with the ordinary VMM on 23E5207q, 23E244 and 24B115 reproduced the mixed panic. No run with J226 reached driver attachment or Secure Kernel startup.

### SPTM boot arguments and page tables

**The 23E5207q virtual and J226 kernels agree on the initial page-table geometry. They disagree on the SPTM handoff.** T8142 supplies two fields describing memory for allocation tags. The virtual platform supplies a reset vector that the physical layout omits. The resulting displacement changes twice before the memory flags. J226 also expects different translation controls. A matching page size alone cannot establish runtime compatibility.

#### How the layouts diverge

I traced both [release monitors](#sptm-evidence-and-its-limits) as writers and all four kernelcaches as readers. The [XNU entry convention](https://github.com/apple-oss-distributions/xnu/blob/f6217f891ac0bb64f3d375211650a4c1ff8ca1ea/osfmk/arm64/sptm/start_sptm.s#L56-L66) separates ordinary boot arguments from SPTM arguments. All four kernels copy `0x480` bytes of ordinary boot arguments. The [second copy](https://github.com/apple-oss-distributions/xnu/blob/f6217f891ac0bb64f3d375211650a4c1ff8ca1ea/osfmk/arm64/sptm/arm_init_sptm.c#L696-L711) takes **`0x348` bytes on VRESEARCH1 and `0x350` bytes on T8142**. The mixed kernel follows the original J226 layout.

Offsets below are relative to the SPTM argument block. Each row describes observed accesses, with field names inferred from the corresponding source and data flow. The [public header](https://github.com/apple-oss-distributions/xnu/blob/f6217f891ac0bb64f3d375211650a4c1ff8ca1ea/osfmk/arm64/sptm/sptm.h#L33-L42) imports the private type. Gaps in this table are unclassified.

| Field or use | `vresearch1` → virtual XNU | `t8142` → J226 XNU |
| --- | --- | --- |
| [Physical map base and end](https://github.com/apple-oss-distributions/xnu/blob/f6217f891ac0bb64f3d375211650a4c1ff8ca1ea/osfmk/arm64/sptm/arm_init_sptm.c#L1704-L1705), first available physical address | `+0x008`, `+0x010`, `+0x018` | Same |
| [ASID count](https://github.com/apple-oss-distributions/xnu/blob/f6217f891ac0bb64f3d375211650a4c1ff8ca1ea/osfmk/arm64/sptm/pmap/pmap.c#L1759-L1763) | `+0x068` | Same |
| Panic pointer, [start of `libsptm_state`](https://github.com/apple-oss-distributions/xnu/blob/f6217f891ac0bb64f3d375211650a4c1ff8ca1ea/osfmk/arm64/sptm/arm_init_sptm.c#L719-L730) | `+0x198`, `+0x1a0` | Same |
| [Kernel root table physical address](https://github.com/apple-oss-distributions/xnu/blob/f6217f891ac0bb64f3d375211650a4c1ff8ca1ea/osfmk/arm64/sptm/arm_init_sptm.c#L1724-L1735) | `+0x1d8` | Same |
| Tag-storage page count (32 bits) and physical base (64 bits) | No corresponding pair | `+0x2d8`, `+0x2e0` |
| [Auxiliary kernel collection](https://github.com/apple-oss-distributions/xnu/blob/f6217f891ac0bb64f3d375211650a4c1ff8ca1ea/osfmk/arm64/sptm/arm_init_sptm.c#L1476-L1484), three words | `+0x2d8…+0x2e8` | `+0x2e8…+0x2f8` |
| [SK, XNU and TXM timestamps](https://github.com/apple-oss-distributions/xnu/blob/f6217f891ac0bb64f3d375211650a4c1ff8ca1ea/pexpert/arm/pe_init.c#L372-L378) | `+0x2f0`, `+0x2f8`, `+0x300` | `+0x300`, `+0x308`, `+0x310` |
| [Virtual reset vector](https://github.com/apple-oss-distributions/xnu/blob/f6217f891ac0bb64f3d375211650a4c1ff8ca1ea/osfmk/arm64/sptm/arm_init_sptm.c#L709-L711) | `+0x310` | Absent between the timestamps and I/O data |
| [I/O ranges and count](https://github.com/apple-oss-distributions/xnu/blob/f6217f891ac0bb64f3d375211650a4c1ff8ca1ea/osfmk/arm64/sptm/pmap/pmap_data.c#L376-L379) | `+0x320`, `+0x328` | `+0x328`, `+0x330` |
| I/O filters and count | `+0x330`, `+0x338` | `+0x338`, `+0x340` |
| Feature flags | `+0x340` | `+0x348` |

**Why the extra 16 bytes matter.** T8142 reads `/chosen/dram-size`, computes the number of 16 KiB tag-storage pages as `dram_size >> 19` and obtains a physical base separately. Its bounds diagnostic names the two endpoints `sptm_first_tag_storage_paddr` and `sptm_last_tag_storage_paddr`. J226 reconstructs the end as `base + (count << 14)` and adds the count to the number of managed pages when sizing page metadata. This corresponds to one byte per 32 bytes of DRAM, consistent with [four tag bits per 16-byte granule](https://docs.kernel.org/6.2/arm64/memory-tagging-extension.html). For a 4 GiB guest this implies 8,192 pages, or 128 MiB of tag storage. The [MTE prototype](#mte-system-registers) provides no allocation-tag backing.

**Why the final difference is eight bytes.** The three AuxKC words and three timestamps move by 16 bytes. The virtual-only reset-vector slot accounts for eight bytes in the other direction. The I/O records and flags therefore differ by eight bytes. The writer in each monitor sets bit 4 in the final word of its own record. J226's flag load begins exactly at the end of the virtual record.

In all eight [live checks](#live-root-checks-on-m2-max) the three AuxKC words were zero, the I/O range count was four and the filter count was zero. Under J226's interpretation the tag-storage pair would be zero, the range count would occupy the range-pointer slot and the low 32 bits of the virtual flags would give a filter count of 16. J226 panicked before consuming those I/O records.

#### Page-table compatibility

I followed the [kernel pmap initialization](https://github.com/apple-oss-distributions/xnu/blob/f6217f891ac0bb64f3d375211650a4c1ff8ca1ea/osfmk/arm64/sptm/pmap/pmap.c#L1725-L1739) to the [16 KiB kernel attributes](https://github.com/apple-oss-distributions/xnu/blob/f6217f891ac0bb64f3d375211650a4c1ff8ca1ea/osfmk/arm64/sptm/pmap/pmap.c#L317-L336) in each image. The four [level descriptors](https://github.com/apple-oss-distributions/xnu/blob/f6217f891ac0bb64f3d375211650a4c1ff8ca1ea/osfmk/arm64/sptm/pmap/pmap_pt_geometry.h#L60-L68) are byte-identical across all four kernels, including index, validity and descriptor-type masks. The active levels are L1 to L3, with shifts 36, 25 and 14. They cover 64 GiB, 32 MiB and 16 KiB per entry. All four use geometry ID 2, a 47-bit kernel VA range and 2,048 entries per full table.

The [large-memory reservation](https://github.com/apple-oss-distributions/xnu/blob/f6217f891ac0bb64f3d375211650a4c1ff8ca1ea/osfmk/arm64/sptm/pmap/pmap.h#L115-L123) is 34 pages or `0x88000` bytes. Each image has exactly that many whole, aligned, zero-filled pages following the argument copies in `__DATA_CONST,__const`, consistent with [`bootstrap_pagetables`](https://github.com/apple-oss-distributions/xnu/blob/f6217f891ac0bb64f3d375211650a4c1ff8ca1ea/osfmk/arm64/sptm/arm_init_sptm.c#L377-L382). The symbol is unconfirmed. In every live observation these pages were still zero and the kernel root lay outside them. XNU takes its root from SPTM.

| Translation control | Virtual pair | T8142 and J226 |
| --- | --- | --- |
| Monitor's early `MSR TCR_EL1` and kernel attribute value | `0x000800226511a511` | `0x310800336511a511` |
| `T0SZ`, `T1SZ` | 17, 17 | 17, 17 |
| Physical address size (`IPS`) | 40 bits | 42 bits |
| Hardware ASID width (`AS`) | 8 bits | 16 bits |
| `E0PD1` | Clear | Set |
| `MTX0`, `MTX1` (bits 60 and 61) | Both clear | Both set |

The [XNU register definitions](https://github.com/apple-oss-distributions/xnu/blob/f6217f891ac0bb64f3d375211650a4c1ff8ca1ea/osfmk/arm64/proc_reg.h#L958-L990) identify the address-size, ASID and `E0PD1` fields. Arm defines [`MTX0` and `MTX1`](https://support.arm.com/documentation/111107/2026-06/AArch64-Registers/TCR-EL1--Translation-Control-Register--EL1-) for [canonical tagging on CPUs that support it](https://arm.jonpalmisc.com/latest_sysreg/AArch64-tcr_el1). Those settings affect tagged address generation even though the descriptor masks match. The M2 Max trials did not exercise this behavior. The physical value is static evidence from two matching images. The physical monitor [stopped before XNU](#t8142-sptm-stops-before-the-kernel), so there is no live T8142 comparison.

#### Live root checks on M2 Max

I ran eight direct boots with the **unmodified `vresearch1` IM4P**. A temporary read-only diagnostic in the standalone VMM sampled CPU 0 at the first hypervisor call where the published SPTM pointer translated to the expected kernel copy. All eight samples had the virtual `TCR_EL1` value, an aligned root in guest RAM at `+0x1d8` matching the base of `TTBR1_EL1`, ordered page-aligned physical map bounds and a page-aligned first available address in RAM.

The [TCR-based and fixed 16 KiB walkers](../../VPhoneHypervisor/vphone_hv_mmu.c#L29-L91) agreed with the loader's expected physical locations for all 40 comparisons across the eight boots. The five locations were the embedded XNU Mach-O header, ordinary boot argument copy, SPTM pointer, SPTM copy and the word at `+0x340`. These are targeted checks of the initial kernel mappings. They do not cover the full address space, later mapping changes, ASID reuse, tag enforcement or SK isolation.

| 23E5207q kernelcache | DeviceTree | `num_asids` | 2 GiB | 4 GiB |
| --- | --- | ---: | --- | --- |
| `kernelcache.release.vphone600` | `vphone600ap` | 2,048 | `launchd` 634 ms | `launchd` 643 ms |
| `kernelcache.release.vresearch101` | `vresearch101ap` | 16,384 | `launchd` 537 ms | `launchd` 542 ms |
| `kernelcache.release.j226c` | `vphone600ap` | 2,048 | Memory panic | Memory panic |
| [Final mixed IM4P](#final-offline-relink) | `vphone600ap` | 2,048 | Memory panic | Memory panic |

The ASID count supplied to XNU is a separate software parameter. The `vresearch101ap` tree specifies `pmap-max-asids = 16384`. Both trees ran with the same hardware ASID width. All four J226 runs reproduced the [line 1047 panic](#boot-results-and-the-sptm-mismatch) before CPU 1 or root mount. None exercised J226's later pmap setup.

### Platform questions beyond the first failures

I ran the [VMM's firmware readers](../../VPhoneHypervisor/vphone_hv_fw.c#L61-L180) on the original release images. Both `j226c` kernelcaches and both T8142 SPTMs parsed with nonzero entry points. Both physical DeviceTrees parsed too. The obstacle is what those images expect the machine to provide.

| Interface | Virtual boards | `j226cap` |
| --- | --- | --- |
| Platform and I/O bus | `AppleVirtualPlatformARM`, `arm-io,vmapple1` | `AppleARM`, `arm-io,t8142` |
| Interrupts | `ARM,gicv3` → `AppleARMGICv3` | `aic,3` → `AppleInterruptControllerV3` |
| Serial and PCIe | `arm,pl011`, `pcie,vmapple1` | `uart-1,samsung`, `apciec,t8142` |
| SEP and Exclave I/O | `iop-sep,vpiop`, no AOP Exclave mailbox | `iop-sep,ascwrap-v6`, SEP DART and `aop-exclave-mailbox` |

1. **SPTM runs first.** The [loader](../../VPhoneHypervisor/vphone_hv_boot.c#L1884-L1935) starts the monitor with virtual chip/board IDs `0xFE01/0x90` and empty CL4 ranges. The physical manifest specifies `0x8142/0x04`. The two release identities share a TXM path within each build, but select distinct SPTM and SEP firmware. A kext cannot supply the monitor's earlier handoff. There is no evidence yet that the T8142 SPTM can initialize on the [virtual memory map](../../VPhoneHypervisor/vphone_hv.h#L12-L55).
2. **Interrupt setup also lives in XNU.** In [Apple's platform code](https://github.com/apple-oss-distributions/xnu/blob/xnu-12377.1.9/pexpert/arm/pe_fiq.c#L15-L177), `HAS_GIC_V3` selects the GIC initialization called by [`PE_init_cpu`](https://github.com/apple-oss-distributions/xnu/blob/xnu-12377.1.9/pexpert/arm/hwtrace/hwtrace.c#L482-L491). The virtual release kernels contain `/arm-io/gic` and `find_gicr_pe_base` in XNU's own `__TEXT,__cstring`. Both T8142 kernels lack these strings. This is evidence of a build-time difference. Adding `AppleARMGIC` leaves that code unchanged.
3. **Drivers must attach to devices.** The donor's IOKit personalities match the virtual root, bus, GIC and SEP names above. Keeping the physical tree leaves those matches unsatisfied. Keeping the virtual tree loses the physical Exclave I/O descriptions. The VMM [creates a GIC](../../VPhoneHypervisor/vphone_hv_main.c#L680-L685) and lacks a T8142 AIC model. Renaming nodes cannot provide the missing interrupt, mailbox or DMA behavior.

## Reproduce the survey

Run the [Swift survey](ExclaveFirmwareSurvey.swift) from the repository root on a Mac with Xcode. It reads each local IPSW's manifest and member list using the system `unzip`. It writes a tab-separated table to standard output without extracting files to disk.

```zsh
xcrun swift Research/Host/ExclaveFirmwareSurvey.swift ~/.vphone/ipsws/*.ipsw
```

A dash means the identity omits that key. `NO_PATH` means the key exists without an archive path. `MISSING(...)` means the advertised path was absent from the ZIP listing. Check the variant and entry count before interpreting a recovery identity or empty placeholder.

For the second pass I used the standalone `ipsw` 3.1.763 utility for read-only decoding. It is optional research tooling. Run the following in a fresh scratch directory with `archive` set to the absolute path of the local cloudOS `24B115` IPSW. The three paths below come from its `vresearch101ap` research identity.

```zsh
set -euo pipefail
unzip -p "$archive" Firmware/all_flash/DeviceTree.vresearch101ap.im4p > tree.im4p
unzip -p "$archive" kernelcache.research.vresearch101 > kernel.im4p
unzip -p "$archive" Firmware/sptm.vresearch1.release.im4p > sptm.im4p
ipsw dtree tree.im4p --json > tree.json
ipsw img4 im4p extract --output kernel.raw kernel.im4p
ipsw img4 im4p extract --output sptm.raw sptm.im4p
ipsw --no-color macho info -t com.apple.kernel -l kernel.raw > kernel-loads.txt
xcrun dwarfdump --uuid sptm.raw
LC_ALL=C strings -a sptm.raw > sptm-strings.txt
```

Check the two product properties and the defaults node in `tree.json`. In `kernel-loads.txt`, confirm the embedded UUID and look for `__DATA_CONST.__exclaves_bt`. Repeat with `j226cap` as a positive control. The top-level fileset header alone cannot answer the kernel question.

For the mix comparison use the **release** collections. Enumerate identifiers with `ipsw --no-color kernel kexts kernel.raw --json`. For executable comparisons, intersect the two sets of `LC_FILESET_ENTRY` names, exclude `com.apple.kernel` and compare `LC_UUID` from `ipsw --no-color macho info -t "$identifier" -l kernel.raw`. For dependency counts, read `_PrelinkInfoDictionary` in `__PRELINK_INFO,__info`, index by `CFBundleIdentifier` and select the base first. Count one edge per consumer and library in `OSBundleLibraries_arm64` where present, otherwise `OSBundleLibraries`. I used `OSKextParseVersionString` to compare each requested version with the provider's `CFBundleVersion` and any declared lower bound in `OSBundleCompatibleVersion`. Compare `IOKitPersonalities` against the unmodified trees separately.

The cloudOS manifests were also decoded independently with REA. The SHA-256 values identify the original `BuildManifest.plist` bytes for comparison outside that session.

| Build | Manifest SHA-256 | REA inspection |
| --- | --- | --- |
| `23E5207q` | `96b65481173fb8dbb87ba4a770cbf9ca26512ea3222ea38ca9e23532db29ccc4` | `ev_741aa3ea8b018bb8c0b259911575811f6359498dd2c3e4d502db87ccaa345ae4` |
| `24B115` | `7ecf4ec84e9f795f29612a133daf5eff96580bbb7145f0fa19e6159acd100376` | `ev_ec842acb7f118b7506f0c234f7f3b076c3b5e30c0cfaeafa5dc04f7d787e146d` |

### Reproduce the 23E5207q map and staging test

Run from the repository root on macOS with Xcode. Set `archive` to the local cloudOS **23E5207q** IPSW and `bundle` to the path of a built `VPhone.bundle` (tested with 3.2.0). The script uses the bundle's `VPhonePatchKit` framework. The following builds only the standalone research tool. It checks input digests and requires a new output directory.

```zsh
set -euo pipefail
export DEVELOPER_DIR="$(xcode-select -p)"
work=$(mktemp -d)
kc=VPhoneExecutable/VPhoneCommand/FirmwarePatcher/KernelCache
fw="$bundle/Contents/Frameworks"
recipes=VPhoneExecutable/VPhoneVirtualization/Resources/kernelcache_recipes
unzip -qj "$archive" kernelcache.release.j226c kernelcache.release.vphone600 -d "$work"
for board in j226c vphone600; do
  ipsw img4 im4p extract --output "$work/$board.raw" "$work/kernelcache.release.$board"
  ipsw --no-color kernel cpp -e com.apple.kernel --json "$work/$board.raw" > "$work/$board.cpp.json"
done
gzip -dc "$recipes/donors/vphone600_26.4_23E5207q/symbols.json.gz" > "$work/donor-symbols.json"
xcrun swiftc -swift-version 6 -O -whole-module-optimization -module-name VPhoneCoreKit \
  -emit-module -emit-module-path "$work/VPhoneCoreKit.swiftmodule" -emit-object \
  VPhoneKit/VPhoneCoreKit/Process/{VPhoneHostFilePermissions,VPhoneInvokingUser}.swift -o "$work/core.o"
xcrun swiftc -swift-version 6 -O -whole-module-optimization -I "$work" -F "$fw" \
  -framework VPhonePatchKit -Xlinker -rpath -Xlinker "$fw" "$work/core.o" \
  "$kc"/KDK/*.swift "$kc/KernelCacheKDK.swift" Research/Host/J226{KernelCollection,LinkMap,BindingAudit}.swift -o "$work/prepare"
"$work/prepare" "$work/j226c.raw" "$work/vphone600.raw" "$work/donor-symbols.json" \
  "$work/prototype" "$work" --codeless-dexts
print -r -- "$work/prototype"
```

The final positional argument points to the class JSON files. The tool writes `matched.json`, `candidate.json`, `inferred.tsv` and `bindings.tsv` under `prototype`. It checks both map digests and stages `control` and `mapped` with their ordered `.ids` lists. The audit reports the scores separately and never changes the map. A fresh run reproduced the original maps and the full operand report byte for byte.

The optional `--codeless-dexts` flag saves `driverkit-original.plist` and changes only the two DEXT plists in each staged volume. Omit the flag for the earlier 186/192-ID control and mix. Omit both the flag and the class directory for the original inputs with no T8142 map. Use a fresh output directory each time.

For the virtual method check I collected the tables separately. This mode emits a different JSON schema from the class metadata used by the generator.

```zsh
set -euo pipefail
for board in j226c vphone600; do
  ipsw --no-color kernel cpp --methods -e com.apple.kernel --json "$work/$board.raw" > "$work/$board.methods.json"
done
ipsw --no-color kernel cpp --methods -e com.apple.iokit.AppleVirtIOStorage \
  -e com.apple.driver.AppleVirtualPlatform --json "$work/vphone600.raw" > "$work/subclasses.json"
```

I used declarations from [XNU 12377.1.9](https://github.com/apple-oss-distributions/xnu/tree/xnu-12377.1.9). For each class I compiled the original method declarations with the first virtual method defined out of line to emit the vtable. With `xcrun clang++ -target arm64e-apple-macos15.2 -fno-rtti -S -emit-llvm`, compare the final integer of each method's LLVM virtual pointer record with the `pac` field in the method JSON. Compare within the declaring class and its overrides. Use the real tables for slot positions and targets. The minimal declarations establish signatures only.

For the separate link test I used the project's [offline toolchain](../0_binary_patch_comparison.md#the-kmutil-of-the-bases-own-release) as an ordinary user, with each list in its recorded order. The link used a 186-byte volume path matching the five iPhoneOS codeless entries. The two DriverKit paths have 195-byte prefixes. I inspected the builder's raw IM4P output before any postprocessing. Compare decoded prelink IDs against the requested list and `LC_FILESET_ENTRY` identifiers against the input fileset plus the six executable additions. Exit zero alone is insufficient.

### Reproduce the direct boot comparison

Use the standalone [VMM command line](../../VPhoneHypervisor/vphone_hv_cli.c#L105-L142) in a new scratch folder per run. Set `archive` to the 23E5207q IPSW and `kernelcache` to the IM4P under test. Use `kernelcache.release.vphone600` from that archive first as a positive control. The following runs one case with no installed disk. Set `monitor=t8142` to change only SPTM, or `board=j226cap` for the physical DeviceTree comparison.

```zsh
set -euo pipefail
export DEVELOPER_DIR="$(xcode-select -p)"
run=$(mktemp -d)
monitor=${monitor:-vresearch1}
board=${board:-vphone600ap}
make -C VPhoneHypervisor OUT="$run/bin" all
cp "$kernelcache" "$run/kc.im4p"
cp VPhoneExecutable/VPhoneVirtualization/Resources/OpenSEP/OpenSEP.bin "$run/"
unzip -p "$archive" "Firmware/sptm.$monitor.release.im4p" > "$run/sptm.im4p"
unzip -p "$archive" Firmware/txm.iphoneos.release.im4p > "$run/txm.im4p"
unzip -p "$archive" "Firmware/all_flash/DeviceTree.$board.im4p" > "$run/dt.im4p"
unzip -p "$archive" Firmware/all_flash/sep-firmware.vphone600.RELEASE.im4p > "$run/sep-firmware.im4p"
unzip -p "$archive" 094-39914-031.dmg > "$run/ramdisk.im4p"
unzip -p "$archive" Firmware/094-39914-031.dmg.trustcache > "$run/trustcache.im4p"
print -r -- "$run"
(cd "$run" && ./bin/vphone-hv --headless --fw-dir . --no-pg --no-aot-cache \
  --smp 2 --dram-mb 4096 --wd 12 --vsock-sock ./test.sock --bench-json ./bench.json -v > boot.log 2>&1)
```

Check the monitor messages, `CPU0 EXIT` and `STATS` in `boot.log` alongside `timings_ms` in `bench.json`. Zero times for first UART output, root mount and launchd mean the milestones were never observed. The normal build prints the final PC, ELR and syndrome. The extra physical-address and instruction observations above came from the diagnostic build only.

### Reproduce the CSSC retry

Run the [direct boot comparison](#reproduce-the-direct-boot-comparison) in fresh directories with `monitor=vresearch1` and `board=vphone600ap`. First leave `VPHONE_HV_EXPERIMENTAL_CSSC` unset. For the second run, use the same kernelcache and set the variable before launching the VMM. These commands also run the CPU tests from the repository root.

```zsh
set -euo pipefail
export DEVELOPER_DIR="$(xcode-select -p)"
make -C VPhoneHypervisor OUT="$(mktemp -d)" test-cssc test-code-copies
export VPHONE_HV_EXPERIMENTAL_CSSC=1
```

With `-v`, look for `[CPU0 CSSC] first` and `[CPU0 CSSC] emulated=45` in the mixed log. The stock virtual control should reach `launchd` without a CSSC line. Check `bench.json` and the UART output in both runs. The diagnostic vector-entry stop is separate from this build. Unset the variable after testing.

### Reproduce the MTE retry

Use the [direct boot commands](#reproduce-the-direct-boot-comparison) with the mixed IM4P, `vresearch1` monitor and `vphone600ap` tree. Before launching, run the tests from the repository root and enable both experiments in the same shell.

```zsh
set -euo pipefail
export DEVELOPER_DIR="$(xcode-select -p)"
make -C VPhoneHypervisor OUT="$(mktemp -d)" test-mte test-cssc test-code-copies
export VPHONE_HV_EXPERIMENTAL_CSSC=1
export VPHONE_HV_EXPERIMENTAL_MTE=1
```

Check the startup message for `guest MTE=0`, the panic text and the verbose counts `emulated=54` and `tco=2 set=1 vectors=9 arithmetic=0`. Repeat with one variable unset at a time. The additional trace of register values came from the diagnostic build. Unset both variables when finished.

The experiment excludes disk boots, DFU and snapshot restore. [Snapshot saving](../../VPhoneHypervisor/vphone_hv_vcpu.c#L861-L869) is unavailable during the experiment because the snapshot format lacks the extra state. The main comparison used `--no-aot-cache`. A separate five-run check with caching enabled verified the [translation cache key](../../VPhoneHypervisor/vphone_hv_boot.c#L1242-L1251). The first boot in each mode missed, the second hit, and switching back to MTE on hit again. Each mode reproduced its own stopping point.

### Reproduce the AMX retry

Leave `VPHONE_HV_EXPERIMENTAL_E_CLUSTER` unset for the cluster panic comparison.

Run the register and arithmetic tests first. The separate `test-amx-hvf` target builds and signs the probe with the public hypervisor entitlement and runs the small VM. The optional `"$out/AMXProbe" --host` control executes Apple AMX instructions directly in the test process. Only use it on a host known to support them. It can fault on other Macs.

```zsh
set -euo pipefail
export DEVELOPER_DIR="$(xcode-select -p)"
out=$(mktemp -d)
make -C VPhoneHypervisor OUT="$out" test-amx test-mte test-cssc test-code-copies
make -C VPhoneHypervisor OUT="$out" test-amx-hvf
export VPHONE_HV_EXPERIMENTAL_CSSC=1
export VPHONE_HV_EXPERIMENTAL_MTE=1
unset VPHONE_HV_EXPERIMENTAL_AMX
```

Run the [direct boot comparison](#reproduce-the-direct-boot-comparison) with the mixed IM4P, `monitor=vresearch1` and `board=vphone600ap`. Check for the AMXIDR panic. Then set `export VPHONE_HV_EXPERIMENTAL_AMX=1` in that shell and repeat in fresh directories for the mixed IM4P and the three controls. Look for `[CPU0 AMX] id_reads=1 ops=0 rejected=0` and the cluster panic in the three J226 logs. Compare `timings_ms` and `hvc` in each `bench.json`. Unset all three variables after testing.

### Reproduce the E cluster and MTE retry

Use the original `vphone600ap` DeviceTree IM4P. The standalone VMM applies the topology after sanitizing and trimming the tree. From the repository root, prepare the controls in the same shell.

```zsh
set -euo pipefail
export DEVELOPER_DIR="$(xcode-select -p)"
out=$(mktemp -d)
make -C VPhoneHypervisor OUT="$out" all test-cpu-cluster test-mte test-cssc test-amx test-code-copies test-nvram-bank
export VPHONE_HV_EXPERIMENTAL_CSSC=1
export VPHONE_HV_EXPERIMENTAL_MTE=1
export VPHONE_HV_EXPERIMENTAL_AMX=1
unset VPHONE_HV_EXPERIMENTAL_E_CLUSTER
```

1. Run the [direct boot comparison](#reproduce-the-direct-boot-comparison) with the mixed IM4P, `monitor=vresearch1` and `board=vphone600ap`. Confirm the type 0 panic.
2. Set `export VPHONE_HV_EXPERIMENTAL_E_CLUSTER=1` and repeat with the four kernelcaches in fresh directories. Check for `Experimental E cluster id=0 cpus=2`. Compare the MTE trace, panic text, `psci_on` and `bench.json`. The intermediate undefined-instruction row predates register support. Both MTE stages now share one switch.
3. Repeat the mixed case with `--dram-mb 2048`. For the optional cache check, omit `--no-aot-cache`, use one temporary `HOME` across three runs and toggle the E cluster off, on, off. I observed a miss and two hits. Both off runs reproduced the cluster panic and the on run reached the memory mismatch. The [tree is built after cache handling](../../VPhoneHypervisor/vphone_hv_boot.c#L1856-L1883), so changing topology needs no new code cache key.
4. Unset all four experiment variables after testing.

### Reproduce the virtual SPTM survey

For the public archive list I used `ipsw` 3.1.763. The list changes over time. The [inventory](virtual_sptm_survey.tsv) pins the 29 readable archives for this comparison.

```zsh
set -euo pipefail
ipsw --no-color download pcc --info --urls |
  awk '$1 == "OS" {print $2}' |
  grep '^https://updates\.cdn-apple\.com/private-cloud-compute/' |
  sort -u
```

1. Read the root `BuildManifest.plist` and selected members with [VPhoneRemoteZip](../../VPhoneKit/VPhoneCoreKit/Firmware/VPhoneRemoteZip.swift#L67-L150). For each virtual identity, compare the raw IM4P SHA-384 with `Manifest → Ap,SecurePageTableMonitor → Digest` for the normal boot entry. The restore entry can have a different digest for the same path. Group identical IM4Ps by bytes. I also compared SHA-256 hashes of their decompressed contents.
2. For each `tested_build`, verify the matching virtual kernel, TXM and tree against the manifest. In the decompressed kernel, use `ARM64Disassembler` to follow `ADRP` and `ADD` references to the memory panic string in `com.apple.kernel`. Trace the branch into that diagnostic back to `TBZ` on bit 4 and the preceding `LDR` in `__TEXT_EXEC`. Check the following `AND` with `0x20` and `CBNZ` against the kernel-only diagnostic. The TSV offset describes that representative's virtual kernel. A dash means a version string or diagnostic was unavailable.
3. Start with the [E cluster and MTE retry](#reproduce-the-e-cluster-and-mte-retry). Substitute each representative's SPTM, then the paired inputs specified in the [boot results](#boot-results-on-m2-max). For the virtual controls use all four matching components. Compare the panic, `psci_on` and `bench.json` timings. The ordinary VMM reproduces the boot outcomes. Only the temporary observer printed the masked words.
4. The 65 bounded trials comprised 19 original J226 screens, 12 paired retries and 13 virtual controls (4 seconds each), six original J226 observations and 12 mixed observations (3 seconds each), plus three uninstrumented mixed repeats (5–6 seconds). Count distinct monitors by `tested_build`, since a version string can identify multiple binaries.

### Reproduce the SPTM layout comparison

Use the 23E5207q release inputs in the [monitor survey](#reproduce-the-virtual-sptm-survey), the matching `sptm.t8142.release.im4p` and the [final mix](#final-offline-relink). The offsets below are in the decompressed files. They locate observations for this build only. The [monitor UUIDs](#sptm-evidence-and-its-limits) and [kernel UUIDs](#xnu-build-support) distinguish the builds. The symbol database's `kernelcache.release.vphone600` JSON was unavailable and the shipped donor map did not label these functions.

1. For each monitor, follow the [cold entry arguments](https://github.com/apple-oss-distributions/xnu/blob/f6217f891ac0bb64f3d375211650a4c1ff8ca1ea/osfmk/arm64/sptm/start_sptm.s#L37-L60) with `ARM64Disassembler`. Use the address passed in `x2` as the origin for the stores. Cross-check the ASID word against the `pmap-max-asids` property lookup. The physical writer's extra count comes from `dram-size`. Its base and limit recur in the tag-storage bounds diagnostic.
2. In each `com.apple.kernel`, follow the two copy calls and the global pointer published after the second one. Use [KDKRecovery](../../VPhoneExecutable/VPhoneCommand/FirmwarePatcher/KernelCache/KDK/KDKRecovery.swift#L157-L194) references to both the pointer and copy. Confirm the load widths and paired reads in the disassembly. The virtual and J226 helper initializers each have the same 24 load instructions from the input, with the last at `libsptm_state + 0xd8`. Identical accesses do not prove identical contents.
3. Follow the kernel pmap's attribute assignment and its fixed-up level-info pointer. Compare all four seven-word descriptors (224 bytes), the root and leaf levels, page size, shift, geometry ID, VA mask and TCR. Cross-check the TCR against each monitor's early register write. Count complete, aligned, zero-filled 16 KiB pages after the copies in the same section.
4. Repeat the [E cluster and MTE comparison](#reproduce-the-e-cluster-and-mte-retry) at 2,048 and 4,096 MiB with the four inputs in the [live checks](#live-root-checks-on-m2-max), using a four-second watchdog. Use the ordinary VMM to compare the panic and boot milestones. For the extra observations I used a scratch build of `1241c4ed` that compared the two walkers against the [staged collection](../../VPhoneHypervisor/vphone_hv_boot.c#L1819-L1823) and recorded counts and equality checks. It did not change boot arguments, guest registers, tables, firmware or panic behavior.

| Monitor | Cold `x2` setup | Tag count and base stores | Final flags store | Early TCR write |
| --- | ---: | --- | ---: | ---: |
| `vresearch1` | `0xae5a8` | Absent | `0xaea28` | `0x940a8` |
| `t8142` | `0xbc5ec` | `0xbc844`, `0xbc850` | `0xbcaa8` | `0x9c0b8` |

| Collection | SPTM copy size instruction | Root load | First I/O range load | Kernel attributes | Level descriptors |
| --- | ---: | ---: | ---: | ---: | ---: |
| `vphone600` | `0x1d50824` | `0x1d51150` | `0x1d4d97c` | `0x69cae8` | `0x9978` |
| `vresearch101` | `0x1ba8824` | `0x1ba9150` | `0x1ba597c` | `0x68cae8` | `0x9978` |
| `j226c` | `0x2a28400` | `0x2a28dac` | `0x2a255a0` | `0xa36ba0` | `0xa448` |
| Mixed | `0x2ac4400` | `0x2ac4dac` | `0x2ac15a0` | `0xa46ba0` | `0xa448` |

## Decision for the next phase

**Keep the mixed IM4P experimental.** The [initial page tables](#page-table-compatibility) support the sampled kernel mappings. The [argument layouts](#how-the-layouts-diverge) disagree on tag storage, auxiliary image metadata, timestamps, reset handling and I/O metadata as well as the location of the flags. A further monitor candidate needs evidence for these fields and for J226's translation controls. The next independent questions are how the platform supplies allocation-tag storage and whether its runtime pmap interface supports the J226 configuration. Secondary CPU startup on J226, AMX context switching, interrupts and driver attachment remain untested. For the physical monitor, establish the guest execution level and register behavior it expects before testing the payload.

The final mix meets the [production mixer's identifier check](../../VPhoneExecutable/VPhoneCommand/FirmwarePatcher/KernelCache/KernelCacheMixer.swift#L366-L378). That check cannot detect the changed DriverKit identity fields. The earlier build-root issue remains. Before adopting a recipe, test the matching DriverKit 23.0 bundles against the archived dictionaries and check the short wrappers, getters and destructor against an exact T8142 symbol source if one becomes available.

Keep the virtual builds as negative controls. Treat T8142 monitor startup, early CPU and interrupt initialization, driver attachment and SK payload handoff as independent tests. A virtual identity shipping the full Exclave stack would avoid this platform port. For the [reference XNU status model](https://github.com/apple-oss-distributions/xnu/blob/xnu-12377.1.9/osfmk/mach/exclaves.h#L73-L88), separate monitor bootstrap, ExclaveCore readiness and ExclaveKit readiness. A reported unsupported status alone cannot distinguish missing SK startup from a stub kernel.

If the goal is to study the privacy policy independently, a synthetic service with isolated memory and a narrow message interface can exercise that policy now. Record such results as model behavior. Reserve claims about Apple's microkernel, secure sensor routing and indicator guarantees for a matching stack and validation on hardware.
