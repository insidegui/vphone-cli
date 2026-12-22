// Standalone, offline 23E5207q experiment. See secure_exclaves.md for build instructions.
// Compile alongside the repository's KDK extractor and KernelCacheKDK.
import CryptoKit
import Foundation
import VPhonePatchKit

@main
enum VPhoneJ226KernelCollection {
    static let additions = [
        "com.apple.driver.AppleARMGIC",
        "com.apple.driver.AppleCallbackPowerSource",
        "com.apple.driver.AppleVPIOP",
        "com.apple.driver.AppleVirtIO",
        "com.apple.driver.AppleVirtualPlatform",
        "com.apple.iokit.AppleVirtIOStorage",
    ]

    struct Source {
        let data: Data
        let identifiers: [String]

        init(_ path: String, sha256: String, count: Int) throws {
            data = try Data(contentsOf: URL(fileURLWithPath: path))
            let digest = SHA256.hash(data: data).map { String(format: "%02x", $0) }.joined()
            guard digest == sha256 else {
                throw PatcherError.invalidFormat("Expected the decompressed 23E5207q release collection at \(path)")
            }
            let collection = try KDKKernelCollection(data)
            identifiers = try collection.prelinkInfo().compactMap { $0["CFBundleIdentifier"] as? String }
            guard identifiers.count == count, Set(identifiers).count == count else {
                throw PatcherError.invalidFormat("Unexpected prelink inventory in \(path)")
            }
        }

        func extract(to directory: URL, known: [UInt64: [String]] = [:]) throws -> URL {
            try KDKExtraction.extract(data, to: directory, known: known) { print($0) }
        }
    }

    static func main() {
        do {
            try prepare()
        } catch {
            FileHandle.standardError.write(Data("Staging failed: \(error)\n".utf8))
            exit(1)
        }
    }

    // These are userspace extensions. Only their prelink dictionaries are in
    // the IPSW kernelcache. Preserve the originals for a field-by-field comparison.
    static let driverKitIDs = ["com.apple.AppleUserHIDDrivers", "com.apple.DriverKit.AppleUserECM"]

    static func stageCodelessDriverKit(in volume: URL) throws {
        for id in driverKitIDs {
            let bundle = volume.appending(path: "System/Library/Extensions/\(id).kext")
            let url = bundle.appending(path: "Info.plist")
            let data = try Data(contentsOf: url)
            guard var info = try PropertyListSerialization.propertyList(from: data, format: nil) as? [String: Any],
                  info["CFBundleIdentifier"] as? String == id, info["CFBundlePackageType"] as? String == "DEXT",
                  info["CFBundleExecutable"] as? String == id,
                  try FileManager.default.contentsOfDirectory(atPath: bundle.path) == ["Info.plist"] else {
                throw PatcherError.invalidFormat("Expected a metadata-only DriverKit bundle for \(id)")
            }
            // kmutil otherwise skips the record. It regenerates identity fields,
            // so this mode can only test the inventory and matching properties.
            info.removeValue(forKey: "CFBundleExecutable")
            try KDKExtraction.writePlist(info, to: url)
        }
    }

    static func prepare() throws {
        var args = CommandLine.arguments
        let codeless = args.last == "--codeless-dexts"
        if codeless { args.removeLast() }
        guard (5 ... 6).contains(args.count), geteuid() != 0 else {
            throw PatcherError.invalidFormat("Run as an ordinary user with j226c.raw vphone600.raw donor-symbols.json NEW_DIRECTORY [CLASS_DIRECTORY] [--codeless-dexts]")
        }
        let base = try Source(args[1], sha256: "c2deb11730c13a6eb2227d1fb488f747dcc92f137438c263a4c4018dfc97619d", count: 188)
        let donor = try Source(args[2], sha256: "681801fe328b00ff8ec2e94a3d84bf9f9a7a1b954640d0c40f8dd02434270935", count: 160)
        guard Set(additions).isDisjoint(with: base.identifiers), Set(additions).isSubset(of: donor.identifiers) else {
            throw PatcherError.invalidFormat("The six additions must be exclusive to the donor")
        }
        let map = try Data(contentsOf: URL(fileURLWithPath: args[3]))
        guard SHA256.hash(data: map).map({ String(format: "%02x", $0) }).joined() ==
            "bc8b5aa410c5fc510f8edc2873c1f795917b4aeb5032a921a127ff6b07dbebe2" else {
            throw PatcherError.invalidFormat("Expected the unpacked vphone600_26.4_23E5207q donor symbol map")
        }
        let root = URL(fileURLWithPath: args[4], isDirectory: true)
        try FileManager.default.createDirectory(at: root, withIntermediateDirectories: false, attributes: [.posixPermissions: 0o700])

        if codeless {
            let original = try KDKKernelCollection(base.data).prelinkInfo().filter { $0["CFBundlePackageType"] as? String == "DEXT" }
            guard original.count == driverKitIDs.count,
                  Set(original.compactMap { $0["CFBundleIdentifier"] as? String }) == Set(driverKitIDs) else {
                throw PatcherError.invalidFormat("Unexpected DriverKit inventory")
            }
            try KDKExtraction.writePlist(["_PrelinkInfoDictionary": original], to: root.appending(path: "driverkit-original.plist"))
        }

        let donorSymbols = try KDKLinkSymbols.loadKnown(map)
        var baseSymbols: [UInt64: [String]] = [:]
        if args.count == 6 {
            baseSymbols = try VPhoneJ226LinkMap.generate(
                base: base.data, donor: donor.data, donorSymbols: donorSymbols,
                classes: URL(fileURLWithPath: args[5]), output: root,
            )
        }
        let baseKDK = try base.extract(to: root.appending(path: "base"), known: baseSymbols)
        let kernel = try Data(contentsOf: baseKDK.appending(path: "System/Library/Kernels/kernel"))
        func stage(_ label: String, _ kdk: URL, _ identifiers: [String]) throws {
            let volume = root.appending(path: label)
            let staged = try KernelCacheKDK.makeVolume(kdk: kdk, identifiers: identifiers, output: volume)
            if codeless { try stageCodelessDriverKit(in: volume) }
            let bundles = try KernelCacheKDK.bundles(in: volume)
            guard Set(bundles.keys) == Set(identifiers).union(["com.apple.kernel"]),
                  try Data(contentsOf: staged) == kernel else {
                throw PatcherError.invalidFormat("Unexpected kernel or bundle set in \(label)")
            }
            try (identifiers.joined(separator: "\n") + "\n")
                .write(to: root.appending(path: "\(label).ids"), atomically: true, encoding: .utf8)
            print("Staged \(label) with \(identifiers.count) identifiers and the j226c kernel")
        }
        try stage("control", baseKDK, base.identifiers)
        let wanted = base.identifiers + additions
        for label in baseSymbols.isEmpty ? ["mixed", "mapped"] : ["mapped"] {
            let work = root.appending(path: "\(label)-inputs")
            let known = label == "mapped" ? donorSymbols : [:]
            let donorKDK = try donor.extract(to: work.appending(path: "donor"), known: known)
            let mixed = work.appending(path: baseKDK.lastPathComponent)
            // Preserve the System.kext parent that extraction creates for the KPIs.
            // It isn't an extra prelink entry or an argument to kmutil.
            let result = try KernelCacheKDK.mix(base: baseKDK, donor: donorKDK, wanted: wanted + ["com.apple.kernel"], output: mixed)
            guard result.removed.isEmpty, Set(result.added) == Set(additions) else {
                throw PatcherError.invalidFormat("Mix changed bundles outside the six additions")
            }
            try stage(label, mixed, wanted)
        }
    }
}
