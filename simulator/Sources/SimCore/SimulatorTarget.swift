// SPDX-License-Identifier: GPL-3.0-only
import Foundation

/// The QEMU guest is always a Pixel 2. A native target runs the host
/// launcher with a specific device profile, including its screen and keys.
public enum SimulatorTarget: Hashable, Identifiable {
    case pixel2VM
    case native(String)

    public var id: String {
        switch self {
        case .pixel2VM: return "vm"
        case let .native(id): return id
        }
    }

    public var isNative: Bool { self != .pixel2VM }

    public var handheld: Handheld {
        switch self {
        case .pixel2VM: return .standard
        case let .native(id):
            guard let model = Handheld.named(id) else { preconditionFailure("No registered profile for \(id)") }
            return model
        }
    }

    public var name: String { handheld.name + (isNative ? " · Native" : " · QEMU") }

    public static let all: [SimulatorTarget] = [.pixel2VM] + Handheld.all.map { .native($0.id) }

    public static func named(_ id: String) -> SimulatorTarget? { all.first { $0.id == id } }
}
