// SPDX-License-Identifier: GPL-3.0-only
import CoreGraphics
import Darwin
import Foundation
import XCTest
@testable import SimCore

/// Build the real host launcher with make native, then run
/// ZYPEROS_TEST_NATIVE=1 make check-simulator. No display, VM or game cores.
final class NativeLauncherTests: XCTestCase {
    private struct State: Decodable {
        let device: String
        let panel: [Int]
        let screen: String
        let cursor: Int
        let focus: String
    }

    /// Keep only the newest image. The reader must keep draining the socket
    /// even while the test waits for the launcher's response to a command.
    private final class Frames {
        let changed = NSCondition()
        var image: CGImage?
        var ended = false
        var failure: String?

        func receive(_ frame: CGImage) {
            changed.lock()
            image = frame
            changed.signal()
            changed.unlock()
        }

        func exit(_ error: String?) {
            changed.lock()
            ended = true
            failure = error
            changed.signal()
            changed.unlock()
        }

        func next(until deadline: Date) throws -> CGImage {
            changed.lock()
            defer { changed.unlock() }
            while image == nil && !ended && changed.wait(until: deadline) {}
            let result = try XCTUnwrap(image, failure ?? "No panel frame")
            image = nil
            return result
        }
    }

    private func state(_ directory: URL, id: String) throws -> State {
        let socket = try UnixSocket(connectingTo: directory.appendingPathComponent(id + ".sock").path)
        defer { socket.close() }
        var timeout = timeval(tv_sec: 10, tv_usec: 0)
        guard setsockopt(socket.fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, socklen_t(MemoryLayout<timeval>.size)) == 0
        else { throw SocketError.system("receive timeout", errno) }
        try socket.write("state\n")
        var reply = Data()
        while reply.last != 10 {
            let bytes = try socket.readSome()
            guard !bytes.isEmpty else { throw SocketError.closed }
            reply.append(contentsOf: bytes)
        }
        return try JSONDecoder().decode(State.self, from: reply)
    }

    func testQueuedStickPositionsRespectButtonAndCenterEdges() {
        let queue = NativeInputQueue()
        XCTAssertTrue(queue.append(.stick("l", 2, 4)))
        XCTAssertEqual(queue.take(), .stick("l", 2, 4))
        // Simulate a busy connection. Enqueue many samples on both sides.
        for i in 1...1000 {
            XCTAssertFalse(queue.append(.stick("l", i, i)))
            XCTAssertFalse(queue.append(.stick("r", -i, 0)))
        }
        XCTAssertFalse(queue.append(.button(.a, true)))
        XCTAssertFalse(queue.append(.stick("l", 1001, 1001)))
        XCTAssertFalse(queue.append(.stick("l", 1100, 1100)))
        XCTAssertFalse(queue.append(.stick("l", 0, 0)))
        XCTAssertFalse(queue.append(.stick("l", -12, 22)))
        XCTAssertFalse(queue.append(.button(.a, false)))
        XCTAssertEqual(queue.take(), .stick("l", 1000, 1000))
        XCTAssertEqual(queue.take(), .stick("r", -1000, 0))
        XCTAssertEqual(queue.take()?.line, "press a")
        XCTAssertEqual(queue.take(), .stick("l", 1100, 1100))
        XCTAssertEqual(queue.take()?.line, "stick l 0 0")
        XCTAssertEqual(queue.take(), .stick("l", -12, 22))
        XCTAssertEqual(queue.take()?.line, "release a")
        XCTAssertNil(queue.take())
        XCTAssertTrue(queue.append(.button(.x, true)))
        queue.close()
        XCTAssertNil(queue.take())
        XCTAssertFalse(queue.append(.button(.x, false)))
    }

    func testQuitDuringStartupCleansAllSessions() throws {
        let root = URL(fileURLWithPath: #filePath).deletingLastPathComponent()
            .deletingLastPathComponent().deletingLastPathComponent().deletingLastPathComponent()
        let desk = root.appendingPathComponent("tools/desk")
        let sessions = DispatchGroup()
        let first = NativeLauncher(desk: desk, device: .standard, sessions: sessions)
        let second = NativeLauncher(desk: desk, device: .standard, sessions: sessions)
        try first.start()
        first.stop()
        try second.start()
        second.stop()
        XCTAssertEqual(sessions.wait(timeout: .now() + 15), .success)
        for app in [first, second] {
            XCTAssertFalse(FileManager.default.fileExists(atPath: app.directory.deletingLastPathComponent().path))
        }
    }

    func testNativeProfiles() throws {
        try XCTSkipUnless(ProcessInfo.processInfo.environment["ZYPEROS_TEST_NATIVE"] == "1",
                          "Set ZYPEROS_TEST_NATIVE=1 after make native")
        let root = URL(fileURLWithPath: #filePath).deletingLastPathComponent()
            .deletingLastPathComponent().deletingLastPathComponent().deletingLastPathComponent()
        let desk = root.appendingPathComponent("tools/desk")
        XCTAssertTrue(FileManager.default.isExecutableFile(atPath: root.appendingPathComponent("build-native/zyperos").path))
        for device in Handheld.all {
            try exercise(desk, device: device, tutorial: false)
            try exercise(desk, device: device, tutorial: true)
        }
    }

    private func exercise(_ desk: URL, device: Handheld, tutorial: Bool) throws {
        let id = device.id
        let label = "\(id) \(tutorial ? "tutorial" : "home")"
        let app = NativeLauncher(desk: desk, device: device, tutorial: tutorial)
        let frames = Frames()
        let stopped = expectation(description: "child process exited: \(label)")
        app.onFrame = frames.receive
        app.onError = { message in XCTFail("\(label): \(message)") }
        app.onExit = { error in
            frames.exit(error)
            XCTAssertNil(error, label)
            stopped.fulfill()
        }
        try app.start()
        defer {
            app.stop()
            wait(for: [stopped], timeout: 15)
            XCTAssertFalse(FileManager.default.fileExists(atPath: app.directory.deletingLastPathComponent().path),
                           "\(label): temporary session removed after exit")
        }

        let deadline = Date().addingTimeInterval(30)
        var image = try frames.next(until: deadline)
        let expected = [Int(device.panel.w), Int(device.panel.h)]
        XCTAssertEqual([image.width, image.height], expected, label)
        var state = try self.state(app.directory, id: id)
        XCTAssertEqual(state.device, id, label)
        XCTAssertEqual(state.panel, expected, label)

        if tutorial {
            // The tutorial deliberately ignores START for the first 250 ms
            // of a step (src/tour.c, DEAF_MS). Follow actual displayed frames.
            let first = FrameLog.now()
            while FrameLog.now() - first < 250 { image = try frames.next(until: deadline) }
            state = try self.state(app.directory, id: id)
            XCTAssertNotEqual(state.screen, "systems", label)
            app.button(.start, down: true)
            app.button(.start, down: false)
        }

        while state.screen != "systems" && Date() < deadline {
            image = try frames.next(until: deadline)
            state = try self.state(app.directory, id: id)
        }
        XCTAssertEqual(state.screen, "systems", label)
        XCTAssertFalse(state.focus.isEmpty, label)
        let region = CGRect(x: 0, y: image.height / 2, width: image.width, height: image.height / 4)
        let before = FrameLog.hash(image, rect: region)
        let cursor = state.cursor
        let direction: PadButton = cursor == 0 ? .right : .left
        app.button(direction, down: true)
        app.button(direction, down: false)
        // A changing clock or idle sprite alone is not evidence of input.
        // The launcher's actual selection and the image must both change.
        while Date() < deadline {
            image = try frames.next(until: deadline)
            state = try self.state(app.directory, id: id)
            if state.cursor != cursor && FrameLog.hash(image, rect: region) != before { break }
        }
        XCTAssertEqual(state.screen, "systems", label)
        XCTAssertNotEqual(state.cursor, cursor, label)
        XCTAssertNotEqual(FrameLog.hash(image, rect: region), before, label)
        print("native \(label): \(image.width)x\(image.height), selection \(cursor) -> \(state.cursor)")
    }
}
