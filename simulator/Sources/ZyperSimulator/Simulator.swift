// SPDX-License-Identifier: GPL-3.0-only
import AppKit
import CoreGraphics
import ImageIO
import SimCore
import UniformTypeIdentifiers

/// One active backend: the native launcher or the Pixel 2 QEMU guest.
/// Frames and input from retiring sessions never reach a new target.
@MainActor
final class Simulator: ObservableObject {
    enum Power: String { case off, starting, on }

    @Published private(set) var power: Power = .off
    @Published private(set) var state = DeviceState()
    @Published private(set) var rumble = Rumble()
    @Published private(set) var held: Set<PadButton> = []
    @Published private(set) var status = ""
    @Published var showPanel = true
    /// Every key's keyboard key on it (Option held), and the key under the
    /// pointer
    @Published var showKeys = false
    @Published var hovered: PadButton?
    @Published var zoom: Double = 0.75

    let name: String
    /// The handheld drawn round the screen, from the device files
    /// (Handhelds.swift, `make handhelds`)
    @Published private(set) var target: SimulatorTarget
    var handheld: Handheld { target.handheld }
    var canSelectTarget: Bool { power == .off || (target.isNative && power == .on) }
    private var launcher: NativeLauncher?
    private let nativeSessions = DispatchGroup()
    private var session = UUID()
    let qemuRun: String
    let image: String?
    let vmDir: String

    /// The newest frame, and the screen view's way of hearing of each one
    private(set) var frame: CGImage?
    private(set) var frameCount = 0
    var frameSink: ((CGImage) -> Void)?
    /// Every frame as it came, timed on the screen client's thread
    private(set) var frameLog = FrameLog()
    /// Which way the frames come: "shared memory", "D-Bus" (pixels over
    /// its socket) or "VNC"
    @Published private(set) var screenPath = ""

    private var rfb: RFBClient?
    private var display: DBusDisplayClient?
    private var link: SimLink?
    /// What the window last set, given to the VM again when it comes back:
    /// a battery keeps its charge, a cable stays in, across a power cycle
    private var wantBattery: Int?
    private var wantCable: Bool?
    private var wantKind: Int?
    private var wantHeadphones: Bool?
    private var startedHere = false
    private var attaching = false
    private var rumbleOff: DispatchWorkItem?

    init(name: String, target: SimulatorTarget = .pixel2VM, qemuRun: String, image: String?) {
        self.name = name
        self.target = target
        self.qemuRun = qemuRun
        self.image = image
        let home = ProcessInfo.processInfo.environment["ZYPEROS_QEMU_HOME"] ??
            (NSHomeDirectory() + "/Library/Caches/zyperos-qemu")
        vmDir = home + "/" + name
    }

    nonisolated var vmRunning: Bool {
        guard let text = try? String(contentsOfFile: vmDir + "/qemu.pid", encoding: .utf8),
              let pid = Int32(text.trimmingCharacters(in: .whitespacesAndNewlines)) else { return false }
        return kill(pid, 0) == 0
    }

    nonisolated var sshPort: String {
        (try? String(contentsOfFile: vmDir + "/ssh.port", encoding: .utf8))?
            .trimmingCharacters(in: .whitespacesAndNewlines) ?? "?"
    }

    private func beginSession() {
        session = UUID()
        attaching = false
        frameLog = FrameLog()
        frameCount = 0
        frame = nil
        held.removeAll()
        hovered = nil
        rumbleOff?.cancel()
        rumble = Rumble()
    }

    private func currentVM(_ id: UUID) -> Bool {
        session == id && !target.isNative
    }

    // The native launcher is a separate process for each model. A previous
    // instance can finish draining frames after a device change.
    func select(_ next: SimulatorTarget) {
        guard next != target, canSelectTarget, power == .off || next.isNative else { return }
        launcher?.stop()
        launcher = nil
        screenPath = ""
        state = DeviceState()
        power = .off
        target = next
        if next.isNative {
            start()
        } else {
            beginSession()
            status = "Press POWER to start the Pixel 2 virtual machine."
        }
    }

    func startTutorial() {
        guard target.isNative, canSelectTarget else { return }
        launcher?.stop()
        launchNative(tutorial: true)
    }

    func stick(_ side: String, _ x: Int, _ y: Int) {
        if power == .on { launcher?.stick(side, x, y) }
    }

    private func launchNative(tutorial: Bool = false) {
        beginSession()
        power = .starting
        status = "Starting \(handheld.name)…"
        screenPath = "Native"
        state.backlight = 255
        let desk = URL(fileURLWithPath: qemuRun).deletingLastPathComponent().appendingPathComponent("desk")
        let app = NativeLauncher(desk: desk, device: handheld, tutorial: tutorial, sessions: nativeSessions)
        launcher = app
        // Never block the reader on the main queue. Quit waits here for
        // child cleanup. Multiple arrivals need just one screen update.
        let log = frameLog
        let repaint = DispatchSource.makeUserDataAddSource(queue: .main)
        repaint.setEventHandler { [weak self, weak app] in
            guard let self, let app, self.launcher === app, let (_, frame) = log.frames(after: 0).last else { return }
            if self.power == .starting {
                self.power = .on
                self.status = "\(self.handheld.name) · Native launcher"
            }
            self.show(frame)
        }
        repaint.resume()
        app.onFrame = { frame in
            log.add(frame)
            repaint.add(data: 1)
        }
        app.onError = { [weak self, weak app] message in
            DispatchQueue.main.async {
                guard let self, let app, self.launcher === app else { return }
                self.status = message
            }
        }
        app.onExit = { [weak self, weak app] error in
            repaint.cancel()
            if let error { NSLog("ZyperOS Simulator: %@", error) }
            DispatchQueue.main.async {
                guard let self, let app, self.launcher === app else { return }
                self.launcher = nil
                self.power = .off
                self.held.removeAll()
                self.frame = nil
                self.status = error ?? "\(self.handheld.name) is off. Press POWER to turn it on."
            }
        }
        do { try app.start() }
        catch {
            launcher = nil
            power = .off
            status = "Cannot run \(desk.path). \(error)"
        }
    }

    // ---- the VM ---------------------------------------------------------

    /// At launch: the VM if it runs already, else a new start
    func boot() {
        if !target.isNative && vmRunning { attach() } else { start() }
    }

    /// With `charger`, as a charger plugged into the Pixel 2 while it is off
    /// starts it: the RK817's plug-in reason, which U-Boot turns into
    /// zycharge=1 and ZyperOS into its charging screen (qemu-run.sh start
    /// --charger, DESIGN.md 11.25)
    func start(charger: Bool = false) {
        guard power == .off else { return }
        if target.isNative { launchNative(); return }
        beginSession()
        let current = session
        power = .starting
        status = charger ? "\(name): the charger starts it…" : "Starting \(name)…"
        startedHere = true
        var args = [qemuRun, "start", "-n", name, "--sound"]
        if charger { args.append("--charger") }
        if let image { args += ["--image", image] }
        let process = Process()
        process.executableURL = URL(fileURLWithPath: "/bin/sh")
        process.arguments = args
        let errors = Pipe()
        process.standardError = errors
        process.standardOutput = errors
        process.terminationHandler = { [weak self] p in
            let text = String(decoding: errors.fileHandleForReading.readDataToEndOfFile(), as: UTF8.self)
            Task { @MainActor in
                guard let self, self.currentVM(current) else { return }
                if p.terminationStatus != 0 {
                    self.status = text.split(separator: "\n").last.map(String.init) ?? "qemu-run.sh failed"
                    if !self.vmRunning {
                        self.session = UUID()
                        self.attaching = false
                        self.startedHere = false
                        self.power = .off
                    }
                } else if self.power == .on {
                    self.status = "\(self.name): SSH on 127.0.0.1:\(self.sshPort)"
                }
            }
        }
        do {
            try process.run()
        } catch {
            startedHere = false
            power = .off
            status = "Can't run \(qemuRun): \(error)"
            return
        }
        attach()
    }

    /// A clean power-off, as ZyperOS's own Power Off does
    func shutdown() {
        guard power != .off else { return }
        status = "Shutting down…"
        if let launcher { launcher.stop(); return }
        DispatchQueue.global().async { [qemuRun, name] in
            let p = Process()
            p.executableURL = URL(fileURLWithPath: "/bin/sh")
            p.arguments = [qemuRun, "stop", "-n", name]
            try? p.run()
            p.waitUntilExit()
        }
    }

    /// A model change can leave more than one native session finishing.
    /// Wait until every child exits and removes its private sample card.
    func quitting() {
        session = UUID()
        launcher?.stop()
        nativeSessions.wait()
        guard !target.isNative, startedHere, vmRunning else { return }
        let p = Process()
        p.executableURL = URL(fileURLWithPath: "/bin/sh")
        p.arguments = [qemuRun, "stop", "-n", name]
        try? p.run()
        p.waitUntilExit()
    }

    /// Whether the VM offers QEMU's D-Bus display (qemu-run.sh's display
    /// file), and it is wanted: ZYPEROS_SIM_SCREEN=vnc takes VNC instead
    nonisolated var wantsDBus: Bool {
        guard ProcessInfo.processInfo.environment["ZYPEROS_SIM_SCREEN"] != "vnc" else { return false }
        let display = (try? String(contentsOfFile: vmDir + "/display", encoding: .utf8)) ?? ""
        return display.trimmingCharacters(in: .whitespacesAndNewlines) == "dbus"
    }

    /// The screen and the link, as soon as QEMU's sockets answer: the screen
    /// from QEMU's D-Bus display, every frame, in memory shared with QEMU;
    /// from its VNC server where the VM has no D-Bus display or it fails
    private func attach() {
        guard !attaching && !target.isNative else { return }
        let current = session
        attaching = true
        if power == .off { power = .starting }
        let vnc = vmDir + "/vnc.sock", sim = vmDir + "/sim.sock", qmp = vmDir + "/qmp.sock"
        let started = Date()
        DispatchQueue.global().async { [weak self] in
            var client: RFBClient?
            // Two minutes for QEMU to open its socket; fifteen seconds if
            // it isn't even running by then (qemu-run.sh refused to start).
            // VNC's socket is the sign QEMU is up, whichever way is taken.
            while Date().timeIntervalSince(started) < 120 {
                guard DispatchQueue.main.sync(execute: { self?.currentVM(current) == true }) else { return }
                client = try? RFBClient(path: vnc)
                if client != nil { break }
                if !(self?.vmRunning ?? false), Date().timeIntervalSince(started) > 15 { break }
                Thread.sleep(forTimeInterval: 0.2)
            }
            guard let client else {
                DispatchQueue.main.async { self?.lost(current) }
                return
            }
            var display: DBusDisplayClient?
            var fallback = ""
            if self?.wantsDBus ?? false {
                let d = DBusDisplayClient(qmpPath: qmp)
                do {
                    try d.connect()
                    display = d
                    client.close()
                } catch {
                    d.close()
                    fallback = " (D-Bus display: \(error); VNC instead)"
                    NSLog("ZyperOS Simulator: \(error); the screen comes over VNC")
                }
            }
            let onFrame: (CGImage) -> Void = { [weak self] image in
                // Measure at arrival. Only the owning session may store it.
                let arrival = FrameLog.now()
                DispatchQueue.main.async {
                    guard let self, self.currentVM(current) else { return }
                    self.frameLog.add(image, at: arrival)
                    self.show(image)
                }
            }
            display?.onFrame = onFrame
            client.onFrame = onFrame
            let connected = DispatchQueue.main.sync {
                guard let self, self.currentVM(current) else { return false }
                self.attaching = false
                if let display { self.display = display } else { self.rfb = client }
                self.screenPath = display == nil ? "VNC" : "D-Bus"
                self.power = .on
                self.status = "\(self.name): SSH on 127.0.0.1:\(self.sshPort)\(fallback)"
                self.connectLink(sim, session: current)
                return true
            }
            guard connected else {
                display?.close()
                client.close()
                return
            }
            do {
                if let display { try display.serve() } else { try client.run() }
            } catch {
                DispatchQueue.main.async {
                    guard let self, self.currentVM(current) else { return }
                    self.status = "\(error)"
                }
            }
            DispatchQueue.main.async { self?.lost(current) }
        }
    }

    private func connectLink(_ path: String, session current: UUID) {
        DispatchQueue.global().async { [weak self] in
            for _ in 0..<50 {
                guard DispatchQueue.main.sync(execute: { self?.currentVM(current) == true }) else { return }
                if let link = try? SimLink(path: path) {
                    link.onLine = { [weak self] line in
                        DispatchQueue.main.async {
                            guard let self, self.currentVM(current) else { return }
                            self.heard(line)
                        }
                    }
                    let connected = DispatchQueue.main.sync {
                        guard let self, self.currentVM(current) else { return false }
                        self.link = link
                        if let b = self.wantBattery { link.send("battery \(b)") }
                        if let c = self.wantCable { link.send("cable \(c ? 1 : 0)") }
                        if let k = self.wantKind { link.send("kind \(k == 2 ? "computer" : "wall")") }
                        if let h = self.wantHeadphones { link.send("headphones \(h ? 1 : 0)") }
                        return true
                    }
                    guard connected else { link.close(); return }
                    link.run()
                    DispatchQueue.main.async { if self?.link === link { self?.link = nil } }
                    return
                }
                Thread.sleep(forTimeInterval: 0.2)
            }
        }
    }

    /// The screen's connection ended: the VM has gone, or will come back
    private func lost(_ current: UUID) {
        guard currentVM(current) else { return }
        session = UUID()
        attaching = false
        rfb?.close()
        rfb = nil
        display?.close()
        display = nil
        link?.close()
        link = nil
        held.removeAll()
        rumble = Rumble()
        if vmRunning {
            attach()
        } else {
            power = .off
            startedHere = false
            frame = nil
            // Nothing lit with the system off: gauge went with it
            state.leds = 0
            status = "\(name) is off. Press POWER to turn it on."
        }
    }

    private func show(_ image: CGImage) {
        frame = image
        frameCount += 1
        if let display, display.shared, screenPath != "shared memory" { screenPath = "shared memory" }
        frameSink?(image)
    }

    private func heard(_ line: String) {
        var next = state
        if next.apply(line: line) {
            if next != state { state = next }
        } else if let r = Rumble(line: line) {
            rumble = r
            rumbleOff?.cancel()
            if r.isOn, r.milliseconds > 0 {
                let off = DispatchWorkItem { [weak self] in self?.rumble = Rumble() }
                rumbleOff = off
                DispatchQueue.main.asyncAfter(deadline: .now() + .milliseconds(r.milliseconds), execute: off)
            }
        } else if line.hasPrefix("error") {
            status = "px2sim: \(line)"
        }
    }

    // ---- the buttons and the parts ----------------------------------------

    func press(_ button: PadButton) {
        guard handheld.has(button) else { return }
        if button == .power && power == .off {
            start()
            return
        }
        if target.isNative && power != .on { return }
        guard !held.contains(button) else { return }
        held.insert(button)
        if let launcher { launcher.button(button, down: true); return }
        link?.send("press \(button.rawValue)")
    }

    func release(_ button: PadButton) {
        guard held.contains(button) else { return }
        held.remove(button)
        if let launcher { launcher.button(button, down: false); return }
        link?.send("release \(button.rawValue)")
    }

    func tap(_ buttons: [PadButton], milliseconds: Int) {
        let current = session
        buttons.forEach(press)
        DispatchQueue.main.asyncAfter(deadline: .now() + .milliseconds(milliseconds)) { [weak self] in
            guard self?.session == current else { return }
            buttons.forEach { self?.release($0) }
        }
    }

    func setBattery(_ percent: Int) {
        guard !target.isNative else { return }
        wantBattery = max(0, min(100, percent))
        link?.send("battery \(wantBattery!)")
    }

    /// The cable. Plugged into a handheld that is off, it starts it, as the
    /// Pixel 2's RK817 does with a charger (measured 2026-11-06): ZyperOS's
    /// charging screen, not the home
    func setCable(_ on: Bool) {
        guard !target.isNative else { return }
        let was = state.cable
        wantCable = on
        if power == .off {
            state.cable = on
            if on && !was { start(charger: true) }
            return
        }
        link?.send("cable \(on ? 1 : 0)")
    }

    /// What the cable is in: 1 a wall charger, 2 a computer's port
    func setKind(_ kind: Int) {
        guard !target.isNative else { return }
        let k = kind == 2 ? 2 : 1
        wantKind = k
        state.kind = k
        link?.send("kind \(k == 2 ? "computer" : "wall")")
    }

    func setHeadphones(_ on: Bool) {
        guard !target.isNative else { return }
        wantHeadphones = on
        link?.send("headphones \(on ? 1 : 0)")
    }

    /// The power button, held a moment as a finger would
    func powerButton() {
        if power == .off { start() } else { tap([.power], milliseconds: 150) }
    }

    // ---- pictures ---------------------------------------------------------

    func saveScreen(to path: String) -> Bool {
        guard let frame else { return false }
        return Simulator.writePNG(frame, to: path)
    }

    /// The screen to the Desktop, as the iPhone simulator does
    func saveScreenToDesktop() {
        let stamp = ISO8601DateFormatter().string(from: Date()).replacingOccurrences(of: ":", with: ".")
        let path = NSHomeDirectory() + "/Desktop/ZyperOS \(stamp).png"
        status = saveScreen(to: path) ? "Saved \(path)" : "No screen to save"
    }

    func copyScreen() {
        guard let frame else { return }
        let image = NSImage(cgImage: frame, size: NSSize(width: frame.width, height: frame.height))
        NSPasteboard.general.clearContents()
        NSPasteboard.general.writeObjects([image])
    }

    static func writePNG(_ image: CGImage, to path: String) -> Bool {
        let url = URL(fileURLWithPath: path)
        guard let dest = CGImageDestinationCreateWithURL(url as CFURL, UTType.png.identifier as CFString, 1, nil)
        else { return false }
        CGImageDestinationAddImage(dest, image, nil)
        return CGImageDestinationFinalize(dest)
    }
}
