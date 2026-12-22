import Foundation
import Hypervisor

// Indices into the entry table in AMXInstructions.s. The emulated run
// deliberately uses the very same code as the native EL1 attempt.
enum Entry: Int, CaseIterable {
    case control, amxID, config, product, user
}

func check(_ rc: hv_return_t, _ line: Int = #line) {
    precondition(rc == HV_SUCCESS, "HVF error \(rc) at line \(line)")
}

func run() {
    let page = 16384
    let code = UnsafeMutableRawPointer.allocate(byteCount: page * 2, alignment: page)
    defer { code.deallocate() }
    let data = code + page
    data.initializeMemory(as: UInt8.self, repeating: 0, count: page)
    let input = data.bindMemory(to: Float.self, capacity: 48)
    for i in 0..<16 {
        input[i] = Float(i) + 1
        input[i + 16] = Float(i) + 2
    }
    func valid() -> Bool { (0..<16).allSatisfy { input[$0 + 32] == 2 * Float($0 + 1) } }
    if CommandLine.arguments.dropFirst().first == "--host" {
        amx_host_product(data, data + 64, data + 128)
        print("host product row matches:", valid())
        precondition(valid())
        return
    }
    let entries = (amx_probe_code() + 2048).assumingMemoryBound(to: UInt32.self)
    let length = Int(entries[Entry.allCases.count])
    precondition(length < page)
    code.initializeMemory(as: UInt8.self, repeating: 0, count: page)
    code.copyMemory(from: amx_probe_code(), byteCount: length)
    sys_icache_invalidate(code, page)
    let base: UInt64 = 0x100000
    let buffer = base + UInt64(page)
    check(hv_vm_create(nil))
    defer { check(hv_vm_destroy()) }
    check(hv_vm_map(code, base, page, UInt64(HV_MEMORY_READ | HV_MEMORY_EXEC)))
    check(hv_vm_map(data, buffer, page, UInt64(HV_MEMORY_READ | HV_MEMORY_WRITE)))
    let cases = Entry.allCases.map { ($0, false) } + [(.product, true)]
    for (entry, emulate) in cases {
        var vcpu: hv_vcpu_t = 0
        var info: UnsafeMutablePointer<hv_vcpu_exit_t>?
        check(hv_vcpu_create(&vcpu, &info, nil))
        defer { check(hv_vcpu_destroy(vcpu)) }
        for j in 32..<48 { input[j] = 0 }
        let start = base + UInt64(entries[entry.rawValue])
        check(hv_vcpu_set_sys_reg(vcpu, HV_SYS_REG_VBAR_EL1, base))
        check(hv_vcpu_set_sys_reg(vcpu, HV_SYS_REG_CPACR_EL1, 3 << 20))
        check(hv_vcpu_set_reg(vcpu, HV_REG_CPSR, entry == .user ? 0x3c0 : 0x3c5))
        check(hv_vcpu_set_reg(vcpu, HV_REG_PC, start))
        check(hv_vcpu_set_reg(vcpu, HV_REG_X0, buffer))
        check(hv_vcpu_set_reg(vcpu, HV_REG_X1, buffer + 64))
        check(hv_vcpu_set_reg(vcpu, HV_REG_X2, buffer + 128))
        check(hv_vcpu_set_reg(vcpu, HV_REG_X4, 0))
        if emulate { amx_test_start(vcpu, code, base, UInt64(page)) }
        var steps = 0
        while true {
            check(hv_vcpu_run(vcpu))
            let trap = info!.pointee
            precondition(trap.reason == HV_EXIT_REASON_EXCEPTION)
            guard emulate, trap.exception.syndrome == 0x5a0047e4, steps < 6 else { break }
            var next: UInt64 = 0
            check(hv_vcpu_get_reg(vcpu, HV_REG_PC, &next))
            guard amx_test_step(vcpu, 0x47e4, next) != 0 else { break }
            steps += 1
        }
        let syndrome = info!.pointee.exception.syndrome
        var pc: UInt64 = 0, elr: UInt64 = 0, esr: UInt64 = 0, value: UInt64 = 0
        check(hv_vcpu_get_reg(vcpu, HV_REG_PC, &pc))
        check(hv_vcpu_get_reg(vcpu, HV_REG_X4, &value))
        check(hv_vcpu_get_sys_reg(vcpu, HV_SYS_REG_ELR_EL1, &elr))
        check(hv_vcpu_get_sys_reg(vcpu, HV_SYS_REG_ESR_EL1, &esr))
        let name = emulate ? "EL1 software" : (entry == .user ? "EL0 product" : "EL1 \(entry)")
        print(name, String(format: "start=%llx pc=%llx exit=%llx elr=%llx esr=%llx x4=%llx",
                           start, pc, syndrome, elr, esr, value))
        if entry == .control { precondition(value == 42 && syndrome == 0x5a000041) }
        if entry == .product || entry == .user {
            print("  product row matches:", valid(), "emulated:", steps)
        }
        if emulate { precondition(valid() && steps == 6 && syndrome == 0x5a000041) }
    }
}

run()
