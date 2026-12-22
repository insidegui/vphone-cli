// Read-only research utility. Run with xcrun swift ExclaveFirmwareSurvey.swift <restore.ipsw> ...
// A component only counts for the identity that declares it, even in a multi-board IPSW.
import Foundation

private struct VPhoneRestoreManifest: Decodable {
    let ProductBuildVersion: String
    let BuildIdentities: [Identity]

    struct Identity: Decodable {
        let ApChipID: String
        let Info: Details
        let Manifest: [String: Component]
    }

    struct Details: Decodable {
        let DeviceClass: String
        let Variant: String
    }

    struct Component: Decodable {
        struct Details: Decodable { let Path: String? }
        let Info: Details?
    }
}

private func unzip(_ arguments: [String]) throws -> Data {
    let process = Process()
    process.executableURL = URL(fileURLWithPath: "/usr/bin/unzip")
    process.arguments = arguments
    let output = Pipe()
    process.standardOutput = output
    try process.run()
    let data = output.fileHandleForReading.readDataToEndOfFile()
    process.waitUntilExit()
    guard process.terminationStatus == 0 else { throw CocoaError(.fileReadCorruptFile) }
    return data
}

private let components = [
    "Ap,SecurePageTableMonitor", "KernelCache", "DeviceTree",
    "Ap,cL4", "Ap,RestorecL4", "Ap,ExclaveOS", "Ap,ExclaveOSVolume",
    "Ap,ExclaveOSIntegrityCatalog", "Ap,ExclaveOSTrustCache",
]

private func survey(_ path: String) throws {
    let archive = URL(fileURLWithPath: path).path
    let data = try unzip(["-p", archive, "BuildManifest.plist"])
    let manifest = try PropertyListDecoder().decode(VPhoneRestoreManifest.self, from: data)
    let listing = try unzip(["-Z1", archive])
    let members = Set(String(decoding: listing, as: UTF8.self).split(whereSeparator: \.isNewline).map(String.init))
    for (index, identity) in manifest.BuildIdentities.enumerated() {
        let fields = [manifest.ProductBuildVersion, String(index), identity.Info.DeviceClass,
                      identity.ApChipID, identity.Info.Variant, String(identity.Manifest.count)]
        let paths = components.map { name -> String in
            guard let component = identity.Manifest[name] else { return "-" }
            guard let member = component.Info?.Path, !member.isEmpty else { return "NO_PATH" }
            return members.contains(member) ? member : "MISSING(\(member))"
        }
        print((fields + paths).joined(separator: "\t"))
    }
}

guard CommandLine.arguments.count > 1 else {
    FileHandle.standardError.write(Data("Usage: xcrun swift ExclaveFirmwareSurvey.swift <restore.ipsw> ...\n".utf8))
    exit(2)
}
print((["build", "index", "board", "chip", "variant", "entries"] + components).joined(separator: "\t"))
var failed = false
for path in CommandLine.arguments.dropFirst() {
    do {
        try survey(path)
    } catch {
        FileHandle.standardError.write(Data("\(path) — \(error)\n".utf8))
        failed = true
    }
}
if failed { exit(1) }
