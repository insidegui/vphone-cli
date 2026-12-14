// Data-only compatibility for HomeView 27.2 on the cloudOS 26.4 kernel.
// The two native installation proxies gained a TVSCacheDelete timed wait.
// Reuse a native Protobox predicate that differs only by admitting that trap.
// See Research/Guest/homeview_xcode.md for the native reveal and format sources.

import Foundation
import VPhonePatchKit

extension KernelCustomFirmwarePatcher {
    func patchHomeViewInstallSemaphores() throws {
        let identifier = FirmwareKernelCustomFirmwarePatchSet.homeViewInstallSemaphores
        // There is no HomeView context in the unrestricted reference-corpus mode.
        guard !gate.isUnrestricted, gate.isEnabled(identifier) else { return }
        let edits = try VPhoneHomeViewInstallSemaphoreProfiles.edits(in: buffer.data)
        for (site, edit) in edits.enumerated() {
            var root = edit.root.littleEndian
            let bytes = withUnsafeBytes(of: &root) { Data($0) }
            // This is a compiled policy's LE16 operation root, not ARM code.
            emit(edit.offset, bytes, patchID: "\(identifier).\(site)",
                 description: "\(edit.path): admit semaphore_timedwait (Mach trap 38) only")
        }
        log("  [+] HomeView installation semaphore profiles: \(edits.count) operation roots updated")
    }
}

enum VPhoneHomeViewInstallSemaphoreProfiles {
    static let paths = [
        "/usr/libexec/mobile_installation_proxy",
        "/System/Library/PrivateFrameworks/InstallCoordination.framework/Support/installcoordination_proxy",
    ]
    static let timedWait = 38

    struct Edit {
        let offset: Int
        let root: UInt16
        let path: String
    }

    /// Collection/header and numeric-set wire formats are validated against the
    /// native 26.4 Sandbox blob. There are no kernel addresses or node indices.
    static func edits(in data: Data) throws -> [Edit] {
        let inventory = try operationInventory(in: data)
        guard let mach = inventory.firstIndex(of: "syscall-mach"),
              inventory.contains("syscall-unix"), inventory.contains("syscall-mig") else {
            throw PatcherError.invalidFormat("HomeView semaphore: missing Sandbox operation inventory")
        }
        var candidates: [Collection] = []
        var cursor = data.startIndex
        let magic = Data([0x00, 0x80]) // Compiled Sandbox collection format.
        while cursor < data.endIndex,
              let range = data.range(of: magic, in: cursor ..< data.endIndex) {
            if let collection = Collection(data: data, start: range.lowerBound, operations: inventory),
               mach < collection.operationCount,
               paths.allSatisfy({ collection.profiles[$0] != nil }) {
                candidates.append(collection)
            }
            cursor = range.lowerBound + 1
        }
        guard candidates.count == 1, let collection = candidates.first else {
            throw PatcherError.patchSiteNotFound("HomeView semaphore: expected one native proxy profile collection, found \(candidates.count)")
        }
        // Compute both edits before the caller mutates anything.
        return try paths.compactMap { path in
            guard let profile = collection.profiles[path] else {
                throw PatcherError.invalidFormat("HomeView semaphore: missing profile")
            }
            let slot = profile + 8 + mach * 2
            let root = Int(collection.word(slot))
            let original = try collection.predicate(root)
            guard original.bits.contains(33), original.bits.contains(36) else {
                throw PatcherError.invalidFormat("HomeView semaphore: unexpected native semaphore policy")
            }
            if original.bits.contains(timedWait) { return nil }
            var desired = original.bits
            desired.insert(timedWait)
            // Multiple native nodes may have identical semantics. Choose the
            // first, deterministically; preserve complete terminal/modifier data.
            for index in 0 ..< collection.nodeCount {
                guard let candidate = try? collection.predicate(index),
                      candidate.filter == original.filter,
                      candidate.allow == original.allow, candidate.deny == original.deny,
                      candidate.bits == desired else { continue }
                return Edit(offset: slot, root: UInt16(index), path: path)
            }
            throw PatcherError.patchSiteNotFound("HomeView semaphore: no native predicate adds only timed wait for \(path)")
        }
    }

    /// Native operation names are a contiguous, ordered C-string inventory.
    /// Discover the index instead of baking in syscall-mach's current position.
    static func operationInventory(in data: Data) throws -> [String] {
        let anchor = Data("default\0appleevent-send\0authorization-right-obtain\0".utf8)
        var cursor = 0
        var inventories: [[String]] = []
        while cursor < data.count, let range = data.range(of: anchor, in: cursor ..< data.count) {
            var names: [String] = []
            var offset = range.lowerBound
            // The collection header supplies the operation count. Read a
            // bounded prefix here; don't infer that count from adjacent strings.
            while names.count < 255, offset < data.count,
                  let end = data[offset...].firstIndex(of: 0), end - offset <= 128, end > offset,
                  let name = String(data: data.subdata(in: offset ..< end), encoding: .utf8),
                  name.utf8.allSatisfy({ (45 ... 57).contains($0) || (97 ... 122).contains($0) || $0 == 42 }) {
                names.append(name)
                offset = end + 1
            }
            if names.count >= 3 {
                inventories.append(names)
            }
            cursor = range.lowerBound + 1
        }
        guard inventories.count == 1, let names = inventories.first else {
            throw PatcherError.patchSiteNotFound("HomeView semaphore: ambiguous or unsupported operation inventory")
        }
        return names
    }

    struct Predicate {
        let filter: UInt8
        let bits: Set<Int>
        let allow: Data
        let deny: Data
    }

    struct Collection {
        let data: Data
        let start: Int
        let nodeCount: Int
        let operationCount: Int
        let nodeStart: Int
        let dataStart: Int
        let profiles: [String: Int]

        func word(_ offset: Int) -> UInt16 { data.loadLE(UInt16.self, at: offset) }

        init?(data: Data, start: Int, operations inventory: [String]) {
            guard start >= 0, start + 16 <= data.count,
                  data.loadLE(UInt16.self, at: start) == 0x8000,
                  data[start + 6 ..< start + 10].allSatisfy({ $0 == 0 }),
                  data.loadLE(UInt16.self, at: start + 14) == 0 else { return nil }
            let operations = Int(data[start + 4])
            guard operations > 0, operations <= inventory.count,
                  Set(inventory.prefix(operations)).count == operations else { return nil }
            let count = Int(data.loadLE(UInt16.self, at: start + 2))
            let profileCount = Int(data.loadLE(UInt16.self, at: start + 10))
            let regexCount = Int(data.loadLE(UInt16.self, at: start + 12))
            guard count > 0, profileCount > 0, profileCount <= 4096 else { return nil }
            let profileStart = start + 16 + 2 * (regexCount + Int(data[start + 5]))
            let stride = 8 + 2 * operations
            let nodeStart = start + ((profileStart - start + profileCount * stride + 7) & ~7)
            let dataStart = nodeStart + count * 8
            guard profileStart <= nodeStart, dataStart <= data.count else { return nil }
            var profiles: [String: Int] = [:]
            for index in 0 ..< profileCount {
                let offset = profileStart + index * stride
                let nameAt = dataStart + Int(data.loadLE(UInt16.self, at: offset)) * 8
                guard nameAt + 2 <= data.count else { return nil }
                let length = Int(data.loadLE(UInt16.self, at: nameAt))
                guard length > 1, length <= 2048, nameAt + 2 + length <= data.count,
                      data[nameAt + 1 + length] == 0,
                      let name = String(data: data.subdata(in: nameAt + 2 ..< nameAt + 1 + length), encoding: .utf8),
                      profiles[name] == nil else { return nil }
                profiles[name] = offset
                // Every root must refer to an existing declared node.
                for operation in 0 ..< operations {
                    guard Int(data.loadLE(UInt16.self, at: offset + 8 + operation * 2)) < count else { return nil }
                }
            }
            self.data = data
            self.start = start
            nodeCount = count
            operationCount = operations
            self.nodeStart = nodeStart
            self.dataStart = dataStart
            self.profiles = profiles
        }

        func predicate(_ index: Int) throws -> Predicate {
            guard index >= 0, index < nodeCount else {
                throw PatcherError.invalidFormat("HomeView semaphore: invalid policy node")
            }
            let offset = nodeStart + index * 8
            // Sandbox 26.4's numeric Mach-trap set filter. This is a policy
            // bytecode opcode, not an ARM instruction. Unknown schemas fail.
            guard data[offset] == 0, data[offset + 1] == 203 else {
                throw PatcherError.invalidFormat("HomeView semaphore: expected a numeric Mach-trap predicate")
            }
            let bitmap = dataStart + Int(word(offset + 2)) * 8
            guard bitmap + 4 <= data.count, word(bitmap) == 1 else {
                throw PatcherError.invalidFormat("HomeView semaphore: unsupported numeric set")
            }
            let length = Int(word(bitmap + 2))
            guard length > timedWait / 8, length <= 8192, bitmap + 4 + length <= data.count else {
                throw PatcherError.invalidFormat("HomeView semaphore: truncated numeric set")
            }
            let match = Int(word(offset + 4)), unmatch = Int(word(offset + 6))
            guard match < nodeCount, unmatch < nodeCount else {
                throw PatcherError.invalidFormat("HomeView semaphore: invalid predicate branches")
            }
            let allow = data.subdata(in: nodeStart + match * 8 ..< nodeStart + (match + 1) * 8)
            let deny = data.subdata(in: nodeStart + unmatch * 8 ..< nodeStart + (unmatch + 1) * 8)
            guard allow[0] == 1, allow[1] & 1 == 0, deny[0] == 1, deny[1] & 1 == 1 else {
                throw PatcherError.invalidFormat("HomeView semaphore: expected direct allow/deny terminals")
            }
            var bits: Set<Int> = []
            for byte in 0 ..< length {
                let value = data[bitmap + 4 + byte]
                for bit in 0 ..< 8 where value & (1 << bit) != 0 { bits.insert(byte * 8 + bit) }
            }
            return Predicate(filter: data[offset + 1], bits: bits, allow: allow, deny: deny)
        }
    }
}
