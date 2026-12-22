// Offline import map for six drivers on the two pinned cloudOS 23E5207q collections.
// An import name is a link token. Even an exact token match does not verify the ABI.
import CryptoKit
import Foundation
import VPhonePatchKit

enum VPhoneJ226LinkMap {
    typealias Map = [UInt64: [String]]
    typealias Section = KDKMachO.Section
    static let kernel = "com.apple.kernel"

    struct ClassInfo: Decodable {
        let Name: String
        let MetaPtr: UInt64
        let VtableAddr: UInt64?
        let Size: Int
    }

    struct Input {
        let recovery: KDKRecovery
        let references: [String: [KDKReference]]
        let sections: [Section]
        let functions: [KDKFunction]
        let indices: [UInt64: Int]
        let classes: [String: ClassInfo]
        let pointers: [UInt64: UInt64]
        let users: [UInt64: Set<Int>]

        init(_ data: Data, classes url: URL) throws {
            let r = try KDKRecovery(KDKKernelCollection(data))
            guard let image = r.images[kernel],
                  let text = image.codeSections.first(where: { $0.segmentName == "__TEXT_EXEC" && $0.name == "__text" })
            else { throw PatcherError.invalidFormat("Missing embedded kernel text") }
            recovery = r
            references = try r.recover()
            sections = image.sections
            functions = (r.functions[kernel] ?? []).filter {
                $0.end > $0.start && text.contains($0.start) && text.contains($0.end - 1)
            }
            let starts = functions.map(\.start)
            indices = Dictionary(uniqueKeysWithValues: starts.enumerated().map { ($0.element, $0.offset) })
            let metadata = try JSONDecoder().decode([ClassInfo].self, from: Data(contentsOf: url))
            classes = Dictionary(grouping: metadata, by: \.Name).compactMapValues { $0.count == 1 ? $0.first : nil }
            var slots: [UInt64: UInt64] = [:], uses: [UInt64: Set<Int>] = [:]
            for ref in references[kernel] ?? [] {
                if ref.kind == 2 { slots[ref.source] = ref.target }
                if ref.kind == 6 {
                    let index = starts.upperBound(ref.source) - 1
                    if index >= 0, functions[index].contains(ref.source) {
                        uses[ref.target, default: []].insert(index)
                    }
                }
            }
            pointers = slots
            users = uses
        }

        func constantPointers(to address: UInt64) -> [UInt64] {
            let section = sections.first { $0.segmentName == "__DATA_CONST" && $0.name == "__const" }
            return pointers.compactMap { slot, value in
                value == address && section?.contains(slot) == true ? slot : nil
            }
        }

        func mnemonics(_ index: Int) throws -> [String] {
            let f = functions[index]
            let bytes = try recovery.collection.read(Int(f.end - f.start), at: f.start)
            let code = recovery.disassembler.disassemble(Data(bytes), at: f.start)
            guard code.allSatisfy(\.isDecoded), code.count * 4 == bytes.count else { return [] }
            // A different set of functions has a branch-target landing instruction on T8142.
            return code.map(\.mnemonic).filter { $0 != "bti" }
        }
    }

    // A section position is comparable only inside the same identified image.
    struct SharedImage {
        let pairs: [(Section, Section)]

        init?(_ donor: KDKImage, _ base: KDKImage) {
            guard donor.identifier == base.identifier, let uuid = donor.command(KDKMachO.lcUUID),
                  uuid.bytes == base.command(KDKMachO.lcUUID)?.bytes else { return nil }
            pairs = donor.sections.compactMap { section in
                let peers = base.sections.filter { sameSection(section, $0) && section.size == $0.size }
                guard section.size > 0, peers.count == 1 else { return nil }
                return (section, peers[0])
            }
        }

        func translate(_ address: UInt64) -> UInt64? {
            guard let (from, to) = pairs.first(where: { $0.0.contains(address) }) else { return nil }
            return to.address + (address - from.address)
        }
    }

    static func sameSection(_ a: Section, _ b: Section) -> Bool {
        a.segmentName == b.segmentName && a.name == b.name
    }

    // Collect only one-to-one kernel correspondences seen from identical consumer sites.
    static func anchors(_ d: Input, _ b: Input, _ shared: [String: SharedImage]) -> [UInt64: UInt64] {
        var forward: [UInt64: Set<UInt64>] = [:], reverse: [UInt64: Set<UInt64>] = [:]
        func external(_ ref: KDKReference) -> Bool { ref.kind == 2 || ref.kind == 7 }
        for (id, image) in shared {
            let targets = Dictionary(grouping: (b.references[id] ?? []).filter(external), by: \.source)
            for ref in (d.references[id] ?? []).filter(external) {
                guard let site = image.translate(ref.source), let refs = targets[site], refs.count == 1,
                      let peer = refs.first, peer.kind == ref.kind,
                      let section = d.sections.first(where: { $0.contains(ref.target) }),
                      b.sections.contains(where: { $0.contains(peer.target) && sameSection(section, $0) })
                else { continue }
                forward[ref.target, default: []].insert(peer.target)
                reverse[peer.target, default: []].insert(ref.target)
            }
        }
        return forward.compactMapValues { sites in
            guard sites.count == 1, let target = sites.first, reverse[target]?.count == 1 else { return nil }
            return target
        }
    }

    static func classPairs(_ d: Input, _ b: Input) -> [UInt64: UInt64] {
        var matches: [UInt64: Set<UInt64>] = [:]
        for (name, x) in d.classes {
            guard let y = b.classes[name], x.Size == y.Size else { continue }
            matches[x.MetaPtr, default: []].insert(y.MetaPtr)
            guard let left = x.VtableAddr, let right = y.VtableAddr, left >= 16, right >= 16 else { continue }
            // The address point follows the two-word Itanium ABI table header.
            matches[left - 16, default: []].insert(right - 16)
            var offset: UInt64 = 0
            while let f = d.pointers[left + offset], let g = b.pointers[right + offset],
                  d.indices[f] != nil, b.indices[g] != nil {
                matches[f, default: []].insert(g)
                offset += 8
            }
        }
        return matches.compactMapValues { $0.count == 1 ? $0.first : nil }
    }

    // Twice the longest common subsequence length divided by the sum of both lengths,
    // as a percentage. This measures instruction order, ignoring register allocation.
    // The inferred names require separate review even when kmutil accepts the result.
    static func similarity(_ x: [String], _ y: [String]) -> Int {
        guard !x.isEmpty, !y.isEmpty, x.count * y.count <= 600_000 else { return 0 }
        var lengths = [Int](repeating: 0, count: y.count + 1)
        for a in x {
            var previous = 0
            for (j, b) in y.enumerated() {
                let old = lengths[j + 1]
                lengths[j + 1] = a == b ? previous + 1 : max(lengths[j], old)
                previous = old
            }
        }
        return 200 * lengths[y.count] / (x.count + y.count)
    }

    static func inferFunction(_ index: Int, _ d: Input, _ b: Input, _ pairs: [Int: Int]) throws -> (UInt64, String)? {
        guard let left = pairs.keys.filter({ $0 < index }).max(), let right = pairs.keys.filter({ $0 > index }).min(),
              let lo = pairs[left], let hi = pairs[right], lo < hi else { return nil }
        let pattern = try d.mnemonics(index)
        if hi - lo == right - left {
            let peer = lo + (index - left)
            guard try similarity(pattern, b.mnemonics(peer)) >= 80 else { return nil }
            return (b.functions[peer].start, "bracket")
        }
        // Unequal gaps need a distinct local match. Include the three neighbours
        // on both sides so a small repeated function cannot win on its own.
        guard index >= 3, index + 3 < d.functions.count else { return nil }
        var ranked: [(index: Int, score: Int)] = []
        for peer in (lo + 1) ..< hi where peer >= 3 && peer + 3 < b.functions.count {
            var score = try similarity(pattern, b.mnemonics(peer))
            guard score >= 60 else { continue }
            for delta in [-3, -2, -1, 1, 2, 3] {
                score += try similarity(d.mnemonics(index + delta), b.mnemonics(peer + delta))
            }
            ranked.append((peer, score))
        }
        ranked.sort { $0.score > $1.score }
        guard let first = ranked.first, first.score > 550,
              ranked.count == 1 || first.score > ranked[1].score + 70 else { return nil }
        return (b.functions[first.index].start, "neighborhood")
    }

    static func inferData(_ address: UInt64, _ d: Input, _ b: Input, _ pairs: [Int: Int]) -> (UInt64, String)? {
        guard let value = d.pointers[address], d.constantPointers(to: value) == [address] else { return nil }
        if value == d.classes["IORTC"]?.MetaPtr, let rtc = b.classes["IORTC"] {
            let targets = b.constantPointers(to: rtc.MetaPtr)
            return targets.count == 1 ? (targets[0], "class") : nil
        }
        // Compare users of a constant pointer's referent, not its absolute address.
        let users = Set((d.users[value] ?? []).compactMap { pairs[$0] })
        guard users.count >= 5, let section = d.sections.first(where: { $0.contains(value) }) else { return nil }
        let candidates = b.users.filter { target, sites in
            users.isSubset(of: sites) && b.sections.contains { sameSection(section, $0) && $0.contains(target) }
        }.keys.flatMap { b.constantPointers(to: $0) }
        return candidates.count == 1 ? (candidates[0], "global") : nil
    }

    static func generate(base: Data, donor: Data, donorSymbols: Map, classes: URL, output: URL) throws -> Map {
        let d = try Input(donor, classes: classes.appending(path: "vphone600.cpp.json"))
        let b = try Input(base, classes: classes.appending(path: "j226c.cpp.json"))
        let additions = Set(VPhoneJ226KernelCollection.additions)
        var shared: [String: SharedImage] = [:]
        for (id, image) in d.recovery.images where id != kernel {
            if let peer = b.recovery.images[id] { shared[id] = SharedImage(image, peer) }
        }
        let references = anchors(d, b, shared)
        let functions = Dictionary(uniqueKeysWithValues: references.compactMap { left, right -> (Int, Int)? in
            guard let i = d.indices[left], let j = b.indices[right] else { return nil }
            return (i, j)
        })
        let tables = classPairs(d, b)
        let symbols = try d.recovery.synthesizeSymbols(references: d.references, known: donorSymbols)
        let imports = Dictionary(grouping: additions.flatMap { symbols.imports[$0] ?? [] }, by: \.value)
        guard shared.count == 101, references.count == 2489, functions.count == 2246, imports.count == 1269 else {
            throw PatcherError.invalidFormat("Unexpected set of shared images or imported targets")
        }

        var direct: Map = [:], inferred: Map = [:], evidence: [String] = []
        var bindings: [VPhoneJ226BindingAudit.Binding] = []
        for (address, entries) in imports.sorted(by: { $0.key < $1.key }) {
            let names = Set(entries.map(\.name))
            guard names.count == 1, let name = names.first,
                  let owner = d.recovery.images.first(where: { $0.value.sections.contains { $0.contains(address) } })?.key
            else { throw PatcherError.invalidFormat("Missing provider or conflicting names for a driver import") }
            if additions.contains(owner) { continue }
            if let target = shared[owner]?.translate(address) ?? references[address] {
                direct[target] = [name]
                continue
            }
            let candidate: (UInt64, String)?
            if let target = tables[address] {
                candidate = (target, d.indices[address] == nil ? "class" : "slot")
            } else if let index = d.indices[address] {
                candidate = try inferFunction(index, d, b, functions)
            } else {
                candidate = inferData(address, d, b, functions)
            }
            guard owner == kernel, let (target, method) = candidate,
                  let section = d.sections.first(where: { $0.contains(address) }),
                  b.sections.contains(where: { sameSection(section, $0) && $0.contains(target) }) else {
                throw PatcherError.invalidFormat("No supported candidate for \(name)")
            }
            evidence.append("\(name)\t\(method)")
            bindings.append(.init(name: name, donor: address, base: target))
            inferred[target] = [name]
        }
        let result = try direct.merging(inferred) { _, _ in throw PatcherError.invalidFormat("Conflicting import targets") }
        guard direct.count == 1198, result.count == 1234 else {
            throw PatcherError.invalidFormat("The 23E5207q import inventory changed")
        }
        let encoder = JSONEncoder()
        encoder.outputFormatting = .sortedKeys
        // Detect drift in the experiment, including a different class extractor's output.
        // These digests establish reproducibility only. They cannot validate an inferred ABI.
        for (name, map, expected) in [
            ("matched", direct, "198c284c58934b878ee56e829c1f7be61b7ada4506f51284d849115422487fd1"),
            ("candidate", result, "b62b178c620c46311007c41968d90a948d73ddc56bea090284211a34d5058fd1"),
        ] {
            let json = try encoder.encode(Dictionary(uniqueKeysWithValues: map.map { (String($0.key), $0.value) }))
            let digest = SHA256.hash(data: json).map { String(format: "%02x", $0) }.joined()
            print("\(name) \(map.count) addresses, SHA-256 \(digest)")
            guard digest == expected else {
                throw PatcherError.invalidFormat("Generated \(name) map differs from the 23E5207q experiment")
            }
            try json.write(to: output.appending(path: name + ".json"), options: .atomic)
        }
        try (evidence.joined(separator: "\n") + "\n").write(to: output.appending(path: "inferred.tsv"), atomically: true, encoding: .utf8)
        try VPhoneJ226BindingAudit.report(bindings, donor: d, base: b, output: output.appending(path: "bindings.tsv"))
        return result
    }
}
