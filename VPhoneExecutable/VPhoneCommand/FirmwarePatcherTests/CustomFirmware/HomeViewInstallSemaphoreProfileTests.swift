@testable import FirmwarePatcher
import Foundation
import Testing
import VPhonePatchKit

private enum HomeViewSemaphoreNativeFixture {
    static let url = URL(fileURLWithPath: #filePath)
        .deletingLastPathComponent().deletingLastPathComponent().deletingLastPathComponent()
        .deletingLastPathComponent().deletingLastPathComponent()
        .appending(path: "ipsws/ref_extract/homeview/kernelcache.research.vphone600.decompressed")
}

@Suite("HomeView installation semaphore profiles")
struct HomeViewInstallSemaphoreProfileTests {
    private let names = ["default", "appleevent-send", "authorization-right-obtain", "syscall-mach", "syscall-unix", "syscall-mig"]

    private struct Fixture {
        var bytes: Data
        let slots: [Int]
        let nodes: Int
        let collection: Int
    }

    private func fixture(donor: Bool = true, terminalMismatch: Bool = false) -> Fixture {
        var bytes = Data((names.joined(separator: "\0") + "\0").utf8)
        bytes.append(contentsOf: [0xFF, 0x11, 0x29])
        let start = bytes.count
        // One regex reference makes the profile table unaligned (18 bytes).
        let profiles = VPhoneHomeViewInstallSemaphoreProfiles.paths + ["/usr/libexec/timed", "/usr/libexec/donor"]
        let table = 18, stride = 8 + names.count * 2
        let nodes = (table + profiles.count * stride + 7) & ~7
        let nodeCount = 5, dataBase = nodes + nodeCount * 8
        var blob = Data(repeating: 0, count: dataBase)
        func word(_ value: Int, _ at: Int) {
            var value = UInt16(value).littleEndian
            withUnsafeBytes(of: &value) { blob.replaceSubrange(at ..< at + 2, with: $0) }
        }
        func record(_ value: Data) -> Int {
            while (blob.count - dataBase) % 8 != 0 { blob.append(0) }
            let index = (blob.count - dataBase) / 8
            blob.append(value)
            return index
        }
        word(0x8000, 0); word(nodeCount, 2); blob[4] = UInt8(names.count)
        word(profiles.count, 10); word(1, 12)
        var slots: [Int] = []
        for (index, path) in profiles.enumerated() {
            let text = Data((path + "\0").utf8)
            var length = UInt16(text.count).littleEndian
            var value = withUnsafeBytes(of: &length) { Data($0) }; value.append(text)
            let reference = record(value), profile = table + index * stride
            word(reference, profile)
            for op in names.indices { word(0, profile + 8 + op * 2) }
            let slot = profile + 8 + 3 * 2
            // Deliberately share the original predicate with another profile
            // and a different operation: a node/bitmap mutation would be wrong.
            word(index == 3 ? 3 : 2, slot)
            word(2, profile + 8 + 4 * 2)
            if index < 2 { slots.append(start + slot) }
        }
        func bitmap(_ bits: [Int]) -> Int {
            var value = Data([1, 0, 12, 0] + Array(repeating: UInt8(0), count: 12))
            for bit in bits { value[4 + bit / 8] |= 1 << (bit % 8) }
            return record(value)
        }
        let original = bitmap([33, 36, 77])
        let desired = bitmap(donor ? [33, 36, 38, 77] : [33, 36, 77])
        blob[nodes] = 1 // plain allow
        blob[nodes + 8] = 1; blob[nodes + 9] = 5 // deny + no-report
        blob[nodes + 32] = 1; blob[nodes + 33] = 2 // different allow modifier
        for (index, argument) in [(2, original), (3, desired)] {
            let at = nodes + index * 8
            blob[at + 1] = 203
            word(argument, at + 2)
            word(index == 3 && terminalMismatch ? 4 : 0, at + 4)
            word(1, at + 6)
        }
        bytes.append(blob)
        return Fixture(bytes: bytes, slots: slots, nodes: start + nodes, collection: start)
    }

    @Test func changesOnlyTwoOperationRootsAndIsIdempotent() throws {
        let fixture = fixture()
        let edits = try VPhoneHomeViewInstallSemaphoreProfiles.edits(in: fixture.bytes)
        #expect(edits.map(\.offset) == fixture.slots)
        #expect(edits.allSatisfy { $0.root == 3 })
        var actual = fixture.bytes, expected = fixture.bytes
        for edit in edits {
            var root = edit.root.littleEndian
            withUnsafeBytes(of: &root) { actual.replaceSubrange(edit.offset ..< edit.offset + 2, with: $0) }
        }
        for slot in fixture.slots { expected[slot] = 3; expected[slot + 1] = 0 }
        #expect(actual == expected) // Includes every other profile, operation and data byte.
        #expect(try VPhoneHomeViewInstallSemaphoreProfiles.edits(in: actual).isEmpty)
        let inventory = try VPhoneHomeViewInstallSemaphoreProfiles.operationInventory(in: actual)
        let oldCollection = try #require(VPhoneHomeViewInstallSemaphoreProfiles.Collection(data: fixture.bytes, start: fixture.collection, operations: inventory))
        let newCollection = try #require(VPhoneHomeViewInstallSemaphoreProfiles.Collection(data: actual, start: fixture.collection, operations: inventory))
        let old = try oldCollection.predicate(2), new = try newCollection.predicate(3)
        for trap in 0 ... Int(UInt16.max) {
            #expect(new.bits.contains(trap) == (old.bits.contains(trap) || trap == 38))
        }
        #expect(old.allow == new.allow && old.deny == new.deny)
    }

    @Test func refusesMissingDonorAndDifferentTerminalModifiers() {
        for fixture in [fixture(donor: false), fixture(terminalMismatch: true)] {
            #expect(throws: (any Error).self) { try VPhoneHomeViewInstallSemaphoreProfiles.edits(in: fixture.bytes) }
        }
    }

    @Test func rejectsTruncationUnknownSchemaAndAmbiguousCollections() {
        let f = fixture()
        var schema = f.bytes; schema[f.collection + 6] = 1
        var invalidRoot = f.bytes; invalidRoot[f.slots[0]] = 255
        var wrongFilter = f.bytes; wrongFilter[f.nodes + 2 * 8 + 1] = 202
        var ambiguous = f.bytes; ambiguous.append(f.bytes.subdata(in: f.collection ..< f.bytes.count))
        for data in [Data(f.bytes.dropLast(10)), schema, invalidRoot, wrongFilter, ambiguous] {
            #expect(throws: (any Error).self) { try VPhoneHomeViewInstallSemaphoreProfiles.edits(in: data) }
        }
    }

    @Test func disabledAndUnrestrictedPatcherKeepReferenceBytes() throws {
        let fixture = fixture()
        for gate in [VPhonePatchGate.unrestricted, VPhonePatchGate(declared: [FirmwareKernelCustomFirmwarePatchSet.homeViewInstallSemaphores], enabled: [])] {
            let patcher = KernelCustomFirmwarePatcher(data: fixture.bytes, verbose: false)
            patcher.gate = gate
            try patcher.patchHomeViewInstallSemaphores()
            #expect(patcher.patches.isEmpty)
            #expect(patcher.patchedData == fixture.bytes)
        }
    }

    @Test(.enabled(if: FileManager.default.fileExists(atPath: HomeViewSemaphoreNativeFixture.url.path)))
    func nativeKernelPreservesEveryOtherPolicyDecision() throws {
        let original = try Data(contentsOf: HomeViewSemaphoreNativeFixture.url)
        let inventory = try VPhoneHomeViewInstallSemaphoreProfiles.operationInventory(in: original)
        let edits = try VPhoneHomeViewInstallSemaphoreProfiles.edits(in: original)
        #expect(edits.count == 2)
        #expect(edits.map(\.path) == VPhoneHomeViewInstallSemaphoreProfiles.paths)
        var patched = original
        for edit in edits {
            var value = edit.root.littleEndian
            withUnsafeBytes(of: &value) { patched.replaceSubrange(edit.offset ..< edit.offset + 2, with: $0) }
        }
        #expect(try VPhoneHomeViewInstallSemaphoreProfiles.edits(in: patched).isEmpty)
        var restored = patched
        for edit in edits { restored.replaceSubrange(edit.offset ..< edit.offset + 2, with: original[edit.offset ..< edit.offset + 2]) }
        #expect(restored == original)
        // Locate the validated collection from each edit's profile name/slot;
        // this is the private native corpus, without fixed fixture offsets.
        for edit in edits {
            var cursor = 0
            var selected: VPhoneHomeViewInstallSemaphoreProfiles.Collection?
            while let range = original.range(of: Data([0, 0x80]), in: cursor ..< original.count) {
                if let collection = VPhoneHomeViewInstallSemaphoreProfiles.Collection(data: original, start: range.lowerBound, operations: inventory),
                   let profile = collection.profiles[edit.path],
                   let mach = inventory.firstIndex(of: "syscall-mach"), profile + 8 + mach * 2 == edit.offset {
                    selected = collection; break
                }
                cursor = range.lowerBound + 1
            }
            let collection = try #require(selected)
            let before = try collection.predicate(Int(original.loadLE(UInt16.self, at: edit.offset)))
            let after = try collection.predicate(Int(edit.root))
            #expect(before.allow == after.allow && before.deny == after.deny)
            for trap in 0 ... Int(UInt16.max) {
                #expect(after.bits.contains(trap) == (before.bits.contains(trap) || trap == 38))
            }
        }
    }
}
