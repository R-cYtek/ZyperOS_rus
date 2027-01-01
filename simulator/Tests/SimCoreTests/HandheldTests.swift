// SPDX-License-Identifier: GPL-3.0-only
@testable import SimCore
import Foundation
import XCTest

/// The handhelds `make handhelds` writes from the device files: each one
/// whole enough for the window to draw and press
final class HandheldTests: XCTestCase {
    func testTargetsFollowTheBuild() throws {
        let root = URL(fileURLWithPath: #filePath).deletingLastPathComponent()
            .deletingLastPathComponent().deletingLastPathComponent().deletingLastPathComponent()
        let source = try String(contentsOf: root.appendingPathComponent("config/handhelds"), encoding: .utf8)
        let ids = source.split(separator: "\n").compactMap { row -> String? in
            let body = row.prefix { $0 != "#" }
            return body.split(whereSeparator: \.isWhitespace).first.map(String.init)
        }
        XCTAssertEqual(Handheld.all.map(\.id), ids)
        XCTAssertEqual(SimulatorTarget.all.map(\.id), ["vm"] + ids)
        XCTAssertEqual(SimulatorTarget.named("vm"), .pixel2VM)
        XCTAssertFalse(SimulatorTarget.pixel2VM.isNative)
        XCTAssertEqual(SimulatorTarget.pixel2VM.handheld, .standard)
        XCTAssertNil(SimulatorTarget.named("unknown"))
        for profile in Handheld.all {
            let target = try XCTUnwrap(SimulatorTarget.named(profile.id))
            XCTAssertTrue(target.isNative)
            XCTAssertEqual(target.handheld, profile)
            XCTAssertEqual(ControlCommand(line: "device " + profile.id), .device(target))
            let buttons = profile.keys.compactMap(\.button)
            XCTAssertEqual(Set(buttons).count, buttons.count, profile.id)
            let top = profile.keys.filter { $0.kind == .shoulder }
            for (i, key) in top.enumerated() {
                for other in top.prefix(i) {
                    XCTAssertTrue(abs(key.x - other.x) >= (key.w + other.w) / 2 - 0.01 ||
                                  abs(key.y - other.y) >= (key.h + other.h) / 2 - 0.01,
                                  "\(profile.id): top buttons must be clickable separately")
                }
            }
        }
    }

    func testNativeInput() throws {
        XCTAssertEqual(ControlCommand(line: "device vm"), .device(.pixel2VM))
        XCTAssertNil(ControlCommand(line: "device desktop"))
        XCTAssertEqual(ControlCommand(line: "tutorial"), .tutorial)
        XCTAssertEqual(ControlCommand(line: "stick r -1800 1800"), .stick("r", -1800, 1800))
        XCTAssertNil(ControlCommand(line: "stick w 0 0"))
        XCTAssertNil(ControlCommand(line: "stick l -1801 0"))
        XCTAssertNil(ControlCommand(line: "stick r 0 1801"))
        XCTAssertNil(ControlCommand(line: "stick l 0"))
        let left = try XCTUnwrap(Handheld.named("smartpro")?.sticks.first)
        XCTAssertEqual(left.side, "l")
        XCTAssertEqual(left.position(x: -2, y: 0).x, -1800)
        XCTAssertEqual(left.position(x: 0, y: 0.5).y, 900)
        let diagonal = left.position(x: 1, y: -1)
        XCTAssertEqual(diagonal.x, -diagonal.y)
        XCTAssertEqual(hypot(Double(diagonal.x), Double(diagonal.y)), 1800, accuracy: 1)
        XCTAssertFalse(try XCTUnwrap(Handheld.named("smartpro")).has(.l3))
        for id in ["smartpros", "r36hpromax", "r36s", "brickpro", "g350", "r36splus", "rgb20s", "r36ultrax"] {
            let h = try XCTUnwrap(Handheld.named(id))
            XCTAssertTrue(h.has(.l3) && h.has(.r3), id)
        }
    }

    func testEveryHandheld() {
        XCTAssertFalse(Handheld.all.isEmpty)
        XCTAssertEqual(Set(Handheld.all.map(\.id)).count, Handheld.all.count, "one handheld per id")
        XCTAssertEqual(Handheld.standard.id, "pixel2", "the VM is a Pixel 2")
        for h in Handheld.all {
            func inside(_ r: Handheld.Rect, _ w: Double, _ hgt: Double, _ cy: Double = 0) -> Bool {
                abs(r.x) + r.w / 2 <= w / 2 + 0.01 && abs(r.y - cy) + r.h / 2 <= hgt / 2 + 0.01
            }
            XCTAssertTrue(inside(h.glass, h.body.w, h.body.h), "\(h.id): the glass on the body")
            XCTAssertTrue(h.screen.w <= h.glass.w && h.screen.h <= h.glass.h, "\(h.id): the screen in its glass")
            // The picture's pixels and the lit area are the same shape
            XCTAssertEqual(h.panel.w / h.panel.h, h.screen.w / h.screen.h, accuracy: 0.01, h.id)
            XCTAssertNotNil(h.dpad, "\(h.id): a d-pad")
            let faceY = (h.margin.top - h.margin.bottom) / 2
            for k in h.keys {
                XCTAssertTrue(k.kind == .dpad || k.button != nil, "\(h.id): every key presses something")
                XCTAssertTrue(inside(Handheld.Rect(x: k.x, y: k.y, w: k.w, h: k.h), h.width, h.height, faceY),
                              "\(h.id): \(k.button?.rawValue ?? "d-pad") in the drawing")
            }
            for b in [PadButton.a, .b, .start, .select, .up, .power] {
                XCTAssertTrue(h.has(b), "\(h.id): \(b.rawValue)")
            }
        }
    }

    func testButtonsAHandheldHasNot() {
        let pixel2 = Handheld.named("pixel2")!
        XCTAssertFalse(pixel2.has(.brightup), "the Pixel 2 has no brightness keys")
        XCTAssertEqual(pixel2.key(for: .left), pixel2.dpad)
        if let brick = Handheld.named("brick") {
            XCTAssertTrue(brick.has(.brightdown) && brick.has(.brightup), "the Brick's F1 and F2")
            XCTAssertEqual(brick.panel.w, 1024)
        }
        if let r36s = Handheld.named("r36s") {
            XCTAssertFalse(r36s.has(.brightup), "the R36S has no brightness keys: FN with a volume key")
            XCTAssertEqual(r36s.panel.w, 640)
            XCTAssertEqual(r36s.sticks.count, 2, "its two sticks, drawn")
        }
        XCTAssertTrue(pixel2.sticks.isEmpty, "the Pixel 2 has no sticks")
    }
}
