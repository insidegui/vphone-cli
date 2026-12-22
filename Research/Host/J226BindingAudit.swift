// Second, position-independent check on the 36 inferred imports. The results
// describe ambiguity. They never choose or change a link target.
import Foundation
import VPhonePatchKit

enum VPhoneJ226BindingAudit {
    typealias Input = VPhoneJ226LinkMap.Input

    struct Binding {
        let name: String
        let donor: UInt64
        let base: UInt64
    }

    struct Feature: Hashable {
        let operation: String
        let operand: Int
        let displacement: Bool
        let value: Int64
        let shift: UInt32
    }

    typealias Profile = [Feature: Int]

    struct Kernel {
        let input: Input
        let relocations: Set<UInt64>

        init(_ input: Input) {
            self.input = input
            let refs = input.references[VPhoneJ226LinkMap.kernel] ?? []
            relocations = Set(refs.lazy.filter { $0.kind == 6 }.map(\.source))
        }

        // Count literals and struct field accesses. Omit branch targets, address
        // materialization, stack accesses, and register selection. Order is irrelevant.
        func profile(_ function: KDKFunction) throws -> Profile {
            let bytes = try input.recovery.collection.read(Int(function.end - function.start), at: function.start)
            var result: Profile = [:]
            for op in input.recovery.disassembler.disassemble(Data(bytes), at: function.start) {
                guard op.isDecoded, !op.isJump, !op.isCall, !op.isReturn,
                      op.mnemonic != "adrp", op.mnemonic != "adr", !relocations.contains(op.address),
                      let operands = op.detail?.operands else { continue }
                if operands.contains(where: {
                    switch $0.type {
                    case .memory: $0.mem.base == .sp || $0.mem.base == .x(29)
                    case .register: $0.reg == .sp || $0.reg == .x(29)
                    default: false
                    }
                }) { continue }
                for (i, operand) in operands.enumerated() {
                    let feature: Feature
                    switch operand.type {
                    case .immediate:
                        feature = Feature(operation: op.mnemonic, operand: i, displacement: false,
                                          value: operand.imm, shift: operand.shift.amount)
                    case .memory:
                        feature = Feature(operation: op.mnemonic, operand: i, displacement: true,
                                          value: Int64(operand.mem.disp), shift: 0)
                    default: continue
                    }
                    result[feature, default: 0] += 1
                }
            }
            return result
        }
    }

    struct Score {
        let candidate: Int
        var bestOther = 0
        var ties = 0
        var better = 0
    }

    // Sørensen–Dice coefficient on multisets, floored to basis points.
    static func score(_ a: Profile, _ sizeA: Int, _ b: Profile, _ sizeB: Int) -> Int {
        guard sizeA > 0 else { return 0 }
        let common = a.reduce(0) { $0 + min($1.value, b[$1.key] ?? 0) }
        return 20000 * common / (sizeA + sizeB)
    }

    static func report(_ bindings: [Binding], donor: Input, base: Input, output: URL) throws {
        let d = Kernel(donor), b = Kernel(base)
        var rows = ["donor\tbase\tbasis_points\tbest_other\ttied_others\tbetter\tname"]
        var profiles: [(binding: Binding, profile: Profile, weight: Int)] = []
        var scores: [UInt64: Score] = [:]
        for binding in bindings {
            switch (donor.indices[binding.donor], base.indices[binding.base]) {
            case let (.some(i), .some(j)):
                let profile = try d.profile(donor.functions[i])
                let weight = profile.values.reduce(0, +)
                let target = try b.profile(base.functions[j])
                profiles.append((binding, profile, weight))
                scores[binding.base] = Score(candidate: score(profile, weight, target, target.values.reduce(0, +)))
            case (nil, nil): continue
            default: throw PatcherError.invalidFormat("Function/data disagreement for \(binding.name)")
            }
        }
        guard profiles.count == 31, bindings.count == 36 else {
            throw PatcherError.invalidFormat("Expected 31 functions and five data bindings")
        }
        for fn in base.functions {
            let profile = try b.profile(fn)
            let size = profile.values.reduce(0, +)
            for (binding, pattern, weight) in profiles where fn.start != binding.base {
                let other = score(pattern, weight, profile, size)
                var result = scores[binding.base]!
                if other == result.candidate { result.ties += 1 }
                if other > result.candidate { result.better += 1 }
                result.bestOther = max(result.bestOther, other)
                scores[binding.base] = result
            }
        }
        for binding in bindings {
            let row = [String(binding.donor, radix: 16), String(binding.base, radix: 16)]
            let stats = scores[binding.base].map {
                [String($0.candidate), String($0.bestOther), String($0.ties), String($0.better)]
            } ?? ["-", "-", "-", "-"]
            rows.append((row + stats + [binding.name]).joined(separator: "\t"))
        }
        print("Compared \(profiles.count) functions against \(base.functions.count) T8142 text functions")
        try (rows.joined(separator: "\n") + "\n").write(to: output, atomically: true, encoding: .utf8)
    }
}
