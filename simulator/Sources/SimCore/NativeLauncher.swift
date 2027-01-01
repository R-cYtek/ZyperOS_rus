// SPDX-License-Identifier: GPL-3.0-only
import CoreGraphics
import Darwin
import Foundation

/// The socket reads one command at a time. Keep the latest pending position
/// of each stick between button events. Returning to centre is an edge too:
/// never lose the start or end of a short flick.
final class NativeInputQueue {
    enum Input: Equatable {
        case button(PadButton, Bool)
        case stick(String, Int, Int)

        var line: String {
            switch self {
            case let .button(key, down): return "\(down ? "press" : "release") \(key.rawValue)"
            case let .stick(side, x, y): return "stick \(side) \(x) \(y)"
            }
        }
    }

    private let lock = NSLock()
    private var pending: [Input] = []
    private var draining = false
    private var closed = false

    /// True only for the producer that must start the drain.
    func append(_ input: Input) -> Bool {
        lock.withLock {
            guard !closed else { return false }
            if case let .stick(side, x, y) = input {
                for index in pending.indices.reversed() {
                    guard case let .stick(other, dx, dy) = pending[index] else { break }
                    guard side == other else { continue }
                    if (x == 0 && y == 0) == (dx == 0 && dy == 0) { pending.remove(at: index) }
                    break
                }
            }
            pending.append(input)
            guard !draining else { return false }
            draining = true
            return true
        }
    }

    func take() -> Input? {
        lock.withLock {
            guard !pending.isEmpty else {
                draining = false
                return nil
            }
            return pending.removeFirst()
        }
    }

    func close() {
        lock.withLock {
            closed = true
            pending.removeAll()
        }
    }
}

/// One host launcher using its real profile and an isolated demonstration
/// card. It never opens a window or reads the user's QEMU or desk card.
public final class NativeLauncher {
    private let child = Process()
    private let inputQueue = DispatchQueue(label: "zyperos.simulator.input")
    private let inputs = NativeInputQueue()
    private let sessions: DispatchGroup
    let directory: URL
    private let device: Handheld
    private let desk: URL
    private let tutorial: Bool

    public var onFrame: ((CGImage) -> Void)?
    public var onExit: ((String?) -> Void)?
    public var onError: ((String) -> Void)?

    /// Share a group across selections to await all retiring sessions on quit.
    public init(desk: URL, device: Handheld, tutorial: Bool = false, sessions: DispatchGroup = DispatchGroup()) {
        self.sessions = sessions
        self.desk = desk
        self.device = device
        self.tutorial = tutorial
        // macOS socket paths must fit in 104 bytes, including the longest
        // device name and the launcher's "-ctl/ctl.sock.new" suffix.
        directory = URL(fileURLWithPath: "/tmp/zy-sim-" + UUID().uuidString).appendingPathComponent("run")
    }

    public func start() throws {
        var pair: [Int32] = [-1, -1]
        guard socketpair(AF_UNIX, SOCK_STREAM, 0, &pair) == 0 else {
            throw SocketError.system("socketpair", errno)
        }
        let frames = UnixSocket(fd: pair[0])
        let writer = FileHandle(fileDescriptor: pair[1], closeOnDealloc: true)
        defer { try? writer.close() }
        child.executableURL = URL(fileURLWithPath: "/usr/bin/env")
        child.arguments = ["python3", desk.path, "run", "--device", device.id, "--no-build", "--no-cores",
                           "--headless", "--no-frame", "--simulator", directory.path] + (tutorial ? ["--tour"] : [])
        child.currentDirectoryURL = desk.deletingLastPathComponent().deletingLastPathComponent()
        child.standardOutput = writer
        child.standardInput = FileHandle.nullDevice
        let session = directory.deletingLastPathComponent()
        try FileManager.default.createDirectory(at: session, withIntermediateDirectories: false,
                                                 attributes: [.posixPermissions: 0o700])
        do { try child.run() }
        catch {
            try FileManager.default.removeItem(at: session)
            throw error
        }
        sessions.enter()
        DispatchQueue.global(qos: .userInitiated).async { [self] in
            defer { sessions.leave() }
            var failure: String?
            do {
                try receive(frames)
            } catch SocketError.closed {
                // EOF is the end of a launcher session.
            } catch {
                failure = "Panel stream failed. \(error)"
                stop()
            }
            frames.close()
            child.waitUntilExit()
            inputs.close()
            if child.terminationReason == .exit && child.terminationStatus != 0 && failure == nil {
                failure = "The \(device.name) launcher exited with code \(child.terminationStatus). Check make native."
            }
            if FileManager.default.fileExists(atPath: session.path) {
                do { try FileManager.default.removeItem(at: session) }
                catch { failure = "Could not remove the sample card. \(error)" }
            }
            onExit?(failure)
        }
    }

    public func stop() {
        inputs.close()
        if child.isRunning { child.terminate() }
    }

    /// Reading happens off the main queue. The producer sends one pair of
    /// little-endian dimensions followed by tightly packed, opaque BGRA frames.
    private func receive(_ stream: UnixSocket) throws {
        let header = try stream.read(8)
        let width = Int(device.panel.w), height = Int(device.panel.h)
        let expected = [UInt32(width).littleEndian, UInt32(height).littleEndian]
        guard expected.withUnsafeBytes({ Array($0) }) == header else {
            throw SocketError.system("panel size mismatch", EINVAL)
        }
        let color = CGColorSpaceCreateDeviceRGB()
        let bitmap = CGBitmapInfo.byteOrder32Little.union(CGBitmapInfo(rawValue: CGImageAlphaInfo.noneSkipFirst.rawValue))
        while true {
            var pixels = Data(count: width * height * 4)
            try pixels.withUnsafeMutableBytes { bytes in
                try stream.read(into: bytes.baseAddress!, count: bytes.count)
            }
            guard let provider = CGDataProvider(data: pixels as CFData),
                  let image = CGImage(width: width, height: height, bitsPerComponent: 8,
                                      bitsPerPixel: 32, bytesPerRow: width * 4, space: color, bitmapInfo: bitmap,
                                      provider: provider, decode: nil, shouldInterpolate: false, intent: .defaultIntent)
            else { throw SocketError.system("panel image", ENOMEM) }
            onFrame?(image)
        }
    }

    public func button(_ button: PadButton, down: Bool) {
        send(.button(button, down))
    }

    public func stick(_ side: String, _ x: Int, _ y: Int) {
        let limit = Handheld.Stick.limit
        guard ["l","r"].contains(side), (-limit...limit).contains(x), (-limit...limit).contains(y) else { return }
        send(.stick(side, x, y))
    }

    private func send(_ input: NativeInputQueue.Input) {
        guard inputs.append(input) else { return }
        inputQueue.async { [self] in
            while let command = inputs.take() {
                guard child.isRunning else { inputs.close(); return }
                do {
                    try deliver(command.line)
                } catch {
                    if child.isRunning { onError?("Input failed. \(error)") }
                }
            }
        }
    }

    private func deliver(_ line: String) throws {
        let link = try UnixSocket(connectingTo: directory.appendingPathComponent(device.id + ".sock").path)
        defer { link.close() }
        try link.write(line + "\n")
        var data = Data()
        while data.last != 10 {
            let chunk = try link.readSome()
            guard !chunk.isEmpty else { throw SocketError.closed }
            data.append(contentsOf: chunk)
        }
        let reply = try JSONSerialization.jsonObject(with: data) as? [String: Any]
        if reply?["ok"] as? Bool != true { onError?(reply?["error"] as? String ?? "Input failed") }
    }
}
