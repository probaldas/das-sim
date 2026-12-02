// DasSim.app: the double-click way to run DasSim.
//
// DasSim can't ship your firmware ready-built: it compiles each firmware from
// source for the Mac. So this app is a small launcher, like Xcode starting the
// iOS Simulator for you:
//
//   1. Remember one firmware folder (a PlatformIO project for the StopWatch).
//   2. Write a sim build project for it in
//      ~/Library/Application Support/DasSim/Targets/<Name>/  (the same thing
//      as DasSim's targets/dasorb folder, made for you; your folder is only read)
//   3. Run `pio run` there and show progress (and the log if it fails).
//   4. Replace itself with the built program (execv): one app, one Dock icon,
//      one window. A folder that's already a DasSim project is built as it is.
//
// Opening DasSim while the firmware runs brings it to the front; quit and open
// again to rebuild. The simulator itself (the
// Arduino/ESP layer in DasSim's src/ and include/) ships inside this app's
// Resources/DasSim folder, untouched.
//
// Built by scripts/build-app.sh: one file, no Xcode project.

import AppKit
import SwiftUI

// MARK: - App

@main
struct DasSimApp: App {
    @NSApplicationDelegateAdaptor(AppDelegate.self) var appDelegate
    @StateObject private var model = Launcher()

    var body: some Scene {
        Window("DasSim", id: "main") {
            LauncherView()
                .environmentObject(model)
                .frame(width: 460)
                .fixedSize()
                .onAppear { model.start() }
        }
        .windowResizability(.contentSize)
        .commands {
            CommandGroup(replacing: .newItem) {
                Button("Open Firmware Folder…") { model.chooseFolder() }
                    .keyboardShortcut("o")
                Button("Build and Run") { model.build() }
                    .keyboardShortcut("r")
                    .disabled(model.firmware == nil || model.isBusy)
            }
        }
    }
}

final class AppDelegate: NSObject, NSApplicationDelegate {
    func applicationShouldTerminateAfterLastWindowClosed(_ app: NSApplication) -> Bool { true }

    func applicationWillTerminate(_ note: Notification) {
        MainActor.assumeIsolated { Launcher.current?.shutdown() }
    }

    func applicationDidFinishLaunching(_ note: Notification) {
        // `DasSim.app/Contents/MacOS/DasSim --snapshot <dir>` saves a PNG of each
        // window state and quits (for READMEs and checking the layout).
        let args = CommandLine.arguments
        if let i = args.firstIndex(of: "--snapshot"), i + 1 < args.count {
            MainActor.assumeIsolated { Snapshots.save(to: URL(fileURLWithPath: args[i + 1])) }
            exit(0)
        }
    }
}

@MainActor
enum Snapshots {
    static func save(to dir: URL) {
        try? FileManager.default.createDirectory(at: dir, withIntermediateDirectories: true)
        let fw = Firmware(folder: URL(fileURLWithPath: NSHomeDirectory() + "/Projects/MyWatch/firmware"))
        let states: [(String, Launcher.Phase, String)] = [
            ("welcome", .welcome, ""),
            ("building", .building, "Compiling home_screen.cpp"),
            ("failed", .failed("Build failed"), ""),
            ("missing", .missing(["platformio", "sdl2"]), ""),
            ("wrong-folder", .failed("“hello” has no StopWatch firmware in it."), ""),
        ]
        for (name, phase, status) in states {
            let model = Launcher()
            model.phase = phase
            model.status = status
            if phase != .welcome { model.firmware = fw }
            if name == "wrong-folder" {
                model.detail = "Choose your watch firmware's folder: the one whose platformio.ini has an environment for the ESP32 (platform = espressif32), such as [env:stopwatch]."
            } else if case .failed = phase {
                model.showLog = true
                model.log = "src/home_screen.cpp:42:5: error: use of undeclared identifier 'drawRing'\n   42 |     drawRing(cx, cy, 200);\n      |     ^\n1 error generated.\n*** [.pio/build/sim/src/home_screen.o] Error 1\n"
            }
            // A real (offscreen) window, so buttons and the log draw as AppKit draws them.
            let host = NSHostingView(rootView: LauncherView().environmentObject(model).frame(width: 460).fixedSize()
                .background(Color(nsColor: .windowBackgroundColor)))
            host.appearance = NSAppearance(named: .darkAqua)
            let window = NSWindow(contentRect: NSRect(origin: .zero, size: host.fittingSize),
                                  styleMask: [.titled], backing: .buffered, defer: false)
            window.appearance = NSAppearance(named: .darkAqua)
            window.contentView = host
            host.frame = NSRect(origin: .zero, size: host.fittingSize)
            host.layoutSubtreeIfNeeded()
            RunLoop.main.run(until: Date().addingTimeInterval(0.3))
            guard let rep = host.bitmapImageRepForCachingDisplay(in: host.bounds) else { continue }
            host.cacheDisplay(in: host.bounds, to: rep)
            try? rep.representation(using: .png, properties: [:])?
                .write(to: dir.appendingPathComponent("\(name).png"))
        }
    }
}

// MARK: - Model

/// Where DasSim keeps its files. Nothing here is inside the user's firmware folder.
enum Paths {
    static let support = FileManager.default.homeDirectoryForCurrentUser
        .appendingPathComponent("Library/Application Support/DasSim")
    static let targets = support.appendingPathComponent("Targets")

    /// DasSim's own sources (src/, include/, scripts/, library.json).
    /// Inside the app in a release; DASSIM_ROOT points at a checkout while developing.
    static var library: URL {
        if let root = ProcessInfo.processInfo.environment["DASSIM_ROOT"] {
            return URL(fileURLWithPath: root)
        }
        return Bundle.main.resourceURL!.appendingPathComponent("DasSim")
    }
}

/// The firmware the user picked.
struct Firmware: Equatable {
    let folder: URL      // holds platformio.ini
    var name: String {   // "DasOrb" for .../DasOrb/firmware
        let last = folder.lastPathComponent
        if ["firmware", "fw"].contains(last.lowercased()) {
            return folder.deletingLastPathComponent().lastPathComponent
        }
        return last
    }
    var target: URL { Paths.targets.appendingPathComponent(name) }
}

@MainActor
final class Launcher: ObservableObject {
    enum Phase: Equatable {
        case welcome                // no firmware chosen yet
        case missing([String])      // tools to install first
        case building
        case failed(String)         // headline
        case launched
    }

    @Published var phase: Phase = .welcome
    @Published var firmware: Firmware?
    @Published var status = ""
    @Published var log = ""
    @Published var showLog = false
    @Published var detail = ""

    private var process: Process?
    private var quitting = false
    static weak var current: Launcher?
    private var tools: Tools?
    private let defaultsKey = "firmwareFolder"

    var isBusy: Bool { phase == .building }

    func start() {
        Self.current = self
        guard firmware == nil, phase == .welcome else { return }
        // Hold Option while opening DasSim to pick another folder.
        let optionHeld = NSEvent.modifierFlags.contains(.option)
        if !optionHeld, let path = UserDefaults.standard.string(forKey: defaultsKey),
           FileManager.default.fileExists(atPath: path + "/platformio.ini") {
            firmware = Firmware(folder: URL(fileURLWithPath: path))
            build()
        }
    }

    func chooseFolder() {
        guard !isBusy else { return }
        let panel = NSOpenPanel()
        panel.canChooseDirectories = true
        panel.canChooseFiles = false
        panel.allowsMultipleSelection = false
        panel.prompt = "Choose"
        panel.message = "Choose the folder that holds your firmware's platformio.ini"
        // A sheet, not runModal(): a modal loop would hold up Quit (⌘Q, Apple Events).
        let done: (NSApplication.ModalResponse) -> Void = { response in
            if response == .OK, let url = panel.url { self.use(url) }
        }
        if let window = NSApp.windows.first(where: { $0.isVisible }) {
            panel.beginSheetModal(for: window, completionHandler: done)
        } else {
            panel.begin(completionHandler: done)
        }
    }

    func use(_ url: URL) {
        let fm = FileManager.default
        var folder = url
        // Accept the project folder above it too (DasOrb/ instead of DasOrb/firmware/).
        if !fm.fileExists(atPath: folder.appendingPathComponent("platformio.ini").path) {
            let sub = folder.appendingPathComponent("firmware")
            if fm.fileExists(atPath: sub.appendingPathComponent("platformio.ini").path) {
                folder = sub
            } else {
                let alert = NSAlert()
                alert.messageText = "No platformio.ini in “\(url.lastPathComponent)”"
                alert.informativeText = "DasSim builds PlatformIO projects for the M5Stack StopWatch. Choose the folder that holds platformio.ini."
                if let window = NSApp.windows.first(where: { $0.isVisible }) {
                    alert.beginSheetModal(for: window)
                }
                return
            }
        }
        firmware = Firmware(folder: folder)
        UserDefaults.standard.set(folder.path, forKey: defaultsKey)
        build()
    }

    func stop() {
        if let p = process { Self.terminateTree(p.processIdentifier) }
    }

    /// Quitting DasSim mid-build stops the build too, instead of leaving pio running.
    func shutdown() {
        quitting = true
        stop()
    }

    /// SIGTERM to a process and everything it started (pio → scons → clang).
    nonisolated static func terminateTree(_ pid: pid_t) {
        var all: [pid_t] = [pid]
        var i = 0
        while i < all.count {
            let kids = Tools.run("/usr/bin/pgrep", ["-P", String(all[i])])?
                .split(separator: "\n").compactMap { pid_t($0) } ?? []
            all += kids
            i += 1
        }
        for p in all.reversed() { kill(p, SIGTERM) }
    }

    func build() {
        guard let fw = firmware, !isBusy else { return }
        phase = .building
        status = "Checking tools…"
        log = ""
        detail = ""
        showLog = false
        Task {
            do {
                let tools: Tools
                if let known = self.tools { tools = known } else { tools = await Tools.find() }
                if !tools.missing.isEmpty {
                    phase = .missing(tools.missing)
                    return
                }
                self.tools = tools  // only remember a complete set; Try Again looks again
                status = "Reading platformio.ini…"
                let config = try await Target.readConfig(of: fw, tools: tools)
                try Target.write(for: fw, config: config)
                status = "Starting the build…"
                let ok = try await runBuild(fw, config: config, tools: tools)
                if !ok {
                    if phase == .building { fail("Build failed") }
                    return
                }
                if quitting { return }
                status = "Starting \(fw.name)…"
                phase = .launched
                try Runner.exec(program: config.program(for: fw), logDir: config.buildDir(for: fw))
            } catch {
                fail(error.localizedDescription)
            }
        }
    }

    /// The first line is the headline, the rest is shown under it.
    private func fail(_ message: String) {
        let lines = message.split(separator: "\n", maxSplits: 1).map(String.init)
        detail = lines.count > 1 ? lines[1] : ""
        phase = .failed(lines.first ?? message)
        showLog = !log.isEmpty
    }

    /// `pio run` in the target folder, streaming its output into the log.
    private func runBuild(_ fw: Firmware, config: Target.Config, tools: Tools) async throws -> Bool {
        let p = Process()
        p.executableURL = tools.pio
        p.arguments = ["run", "-d", config.buildDir(for: fw).path] + (config.simEnv.map { ["-e", $0] } ?? [])
        p.environment = tools.environment
        let pipe = Pipe()
        p.standardOutput = pipe
        p.standardError = pipe
        pipe.fileHandleForReading.readabilityHandler = { [weak self] h in
            let data = h.availableData
            guard !data.isEmpty, let text = String(data: data, encoding: .utf8) else { return }
            Task { @MainActor in self?.append(text) }
        }
        process = p
        defer { process = nil }
        return try await withCheckedThrowingContinuation { cont in
            p.terminationHandler = { p in
                pipe.fileHandleForReading.readabilityHandler = nil
                let rest = pipe.fileHandleForReading.readDataToEndOfFile()
                Task { @MainActor in
                    if let s = String(data: rest, encoding: .utf8) { self.append(s) }
                    if p.terminationReason == .uncaughtSignal { self.fail("Build stopped") }
                    cont.resume(returning: p.terminationStatus == 0)
                }
            }
            do { try p.run() } catch { cont.resume(throwing: error) }
        }
    }

    private func append(_ text: String) {
        log += text
        if log.count > 400_000 { log = String(log.suffix(300_000)) }
        // One readable line of progress from PlatformIO's output.
        for line in text.split(separator: "\n").reversed() {
            if line.hasPrefix("Compiling ") {
                status = "Compiling " + (line.split(separator: "/").last.map(String.init) ?? "")
                    .replacingOccurrences(of: ".o", with: "")
                return
            }
            if line.hasPrefix("Linking ") { status = "Linking…"; return }
            if line.contains("Installing") || line.contains("Downloading") || line.contains("Library Manager") {
                status = "Downloading libraries (first build only)…"
                return
            }
        }
    }
}

// MARK: - Tools

/// PlatformIO, Apple's compiler and SDL2. The Homebrew cask installs the first
/// and last; Apple's Command Line Tools come with Homebrew itself.
struct Tools {
    let pio: URL
    let environment: [String: String]
    let missing: [String]

    static func find() async -> Tools {
        await Task.detached {
            var env = ProcessInfo.processInfo.environment
            // Apps opened from Finder get a bare PATH. Ask the login shell for the
            // user's own (where pip, pipx or Homebrew put `pio`), plus Homebrew's.
            let shell = env["SHELL"] ?? "/bin/zsh"
            let loginPath = run(shell, ["-l", "-c", "printf %s \"$PATH\""]) ?? ""
            let path = [loginPath, "/opt/homebrew/bin", "/usr/local/bin",
                        NSHomeDirectory() + "/.platformio/penv/bin", "/usr/bin", "/bin", "/usr/sbin", "/sbin"]
                .filter { !$0.isEmpty }.joined(separator: ":")
            env["PATH"] = path

            var missing: [String] = []
            let fm = FileManager.default
            let pio = path.split(separator: ":").map { URL(fileURLWithPath: String($0)).appendingPathComponent("pio") }
                .first { fm.isExecutableFile(atPath: $0.path) }
            if pio == nil { missing.append("platformio") }
            if run("/usr/bin/xcode-select", ["-p"]) == nil { missing.append("clt") }
            let sdl = ["/opt/homebrew/include/SDL2/SDL.h", "/usr/local/include/SDL2/SDL.h"]
            if !sdl.contains(where: fm.fileExists(atPath:)) { missing.append("sdl2") }
            return Tools(pio: pio ?? URL(fileURLWithPath: "/usr/bin/false"), environment: env, missing: missing)
        }.value
    }

    /// Runs a command and returns its output, or nil if it failed.
    static func run(_ tool: String, _ args: [String], env: [String: String]? = nil, in dir: URL? = nil) -> String? {
        let p = Process()
        p.executableURL = URL(fileURLWithPath: tool)
        p.arguments = args
        if let env { p.environment = env }
        if let dir { p.currentDirectoryURL = dir }
        let out = Pipe()
        p.standardOutput = out
        p.standardError = FileHandle.nullDevice
        p.standardInput = FileHandle.nullDevice
        do { try p.run() } catch { return nil }
        let data = out.fileHandleForReading.readDataToEndOfFile()
        p.waitUntilExit()
        guard p.terminationStatus == 0 else { return nil }
        return String(data: data, encoding: .utf8)
    }
}

// MARK: - Target (the sim build project DasSim writes for a firmware)

struct LaunchError: LocalizedError {
    let errorDescription: String?
    init(_ s: String) { errorDescription = s }
}

enum Target {
    struct Config {
        var srcDir: URL
        var includeDir: URL?
        var libDir: URL?
        var libDeps: [String]
        var defines: [String]
        /// Set when the folder is already a DasSim project (an [env:...] with
        /// platform = native that runs dassim_project.py, like DasSim's own
        /// targets/ and examples/): it's built as it is, in its own folder.
        var simEnv: String? = nil

        func buildDir(for fw: Firmware) -> URL { simEnv == nil ? fw.target : fw.folder }
        func program(for fw: Firmware) -> URL {
            buildDir(for: fw).appendingPathComponent(".pio/build/\(simEnv ?? "sim")/program")
        }
    }

    /// Reads the firmware's watch environment with `pio project config`, which
    /// resolves `extends`, `${...}` and defaults for us.
    static func readConfig(of fw: Firmware, tools: Tools) async throws -> Config {
        let json = await Task.detached {
            Tools.run(tools.pio.path, ["project", "config", "--json-output", "-d", fw.folder.path], env: tools.environment)
        }.value
        guard let json, let start = json.firstIndex(of: "["),
              let parsed = try? JSONSerialization.jsonObject(with: Data(json[start...].utf8)) as? [[Any]] else {
            throw LaunchError("Couldn't read platformio.ini in \(fw.folder.path)")
        }
        // [[section, [[key, value], ...]], ...]; a value is a string or a list of strings.
        var sections: [(String, [String: [String]])] = []
        for entry in parsed {
            guard entry.count == 2, let name = entry[0] as? String, let pairs = entry[1] as? [[Any]] else { continue }
            var values: [String: [String]] = [:]
            for pair in pairs where pair.count == 2 {
                guard let key = pair[0] as? String else { continue }
                if let s = pair[1] as? String { values[key] = s.split(separator: "\n").map(String.init) }
                else if let list = pair[1] as? [Any] { values[key] = list.map { "\($0)" } }
                else { values[key] = ["\(pair[1])"] }
            }
            sections.append((name, values))
        }
        let main = sections.first { $0.0 == "platformio" }?.1 ?? [:]
        let envs = sections.filter { $0.0.hasPrefix("env:") }
        // The watch environment: the default one, else the first that isn't a PC build.
        let wanted = main["default_envs"]?.flatMap { $0.split(separator: ",") }
            .map { "env:" + $0.trimmingCharacters(in: .whitespaces) } ?? []
        guard let env = envs.first(where: { wanted.contains($0.0) && $0.1["platform"]?.first != "native" })
                ?? envs.first(where: { $0.1["platform"]?.first != "native" }) else {
            // Already a simulator project? Build it as it is.
            let isSim: ((String, [String: [String]])) -> Bool = {
                $0.1["platform"]?.first == "native"
                    && ($0.1["extra_scripts"] ?? []).contains { $0.contains("dassim_project.py") }
            }
            if let sim = envs.first(where: { wanted.contains($0.0) && isSim($0) }) ?? envs.first(where: isSim) {
                return Config(srcDir: fw.folder, includeDir: nil, libDir: nil, libDeps: [], defines: [],
                              simEnv: String(sim.0.dropFirst("env:".count)))
            }
            throw LaunchError("""
                “\(fw.folder.lastPathComponent)” has no StopWatch firmware in it.
                Choose your watch firmware's folder: the one whose platformio.ini has an \
                environment for the ESP32 (platform = espressif32), such as [env:stopwatch].
                """)
        }
        let values = env.1

        func dir(_ key: String, default def: String) -> URL? {
            let raw = main[key]?.first ?? def
            let url = raw.hasPrefix("/") ? URL(fileURLWithPath: raw) : fw.folder.appendingPathComponent(raw)
            return FileManager.default.fileExists(atPath: url.path) ? url.standardizedFileURL : nil
        }
        guard let src = dir("src_dir", default: "src") else {
            throw LaunchError("No source folder (src) in \(fw.folder.path)")
        }

        // Libraries: keep the firmware's, minus hardware-only ones DasSim replaces.
        let hardwareOnly = ["nimble-arduino"]
        var deps: [String] = []
        for dep in values["lib_deps"] ?? [] {
            let d = dep.trimmingCharacters(in: .whitespaces)
            if d.isEmpty || hardwareOnly.contains(where: d.lowercased().contains) { continue }
            deps.append(absolutize(d, in: fw.folder))
        }
        for m5 in ["m5stack/M5Unified", "m5stack/M5GFX"] where !deps.contains(where: { $0.contains(m5) }) {
            deps.append(m5)
        }

        // Only -D defines carry over; the rest are compiler options for the ESP32.
        let defines = (values["build_flags"] ?? [])
            .flatMap { $0.split(separator: " ").map(String.init) }
            .filter { $0.hasPrefix("-D") && !$0.hasPrefix("-DDASSIM") }

        return Config(srcDir: src, includeDir: dir("include_dir", default: "include"),
                      libDir: dir("lib_dir", default: "lib"), libDeps: deps, defines: defines)
    }

    /// Local library paths in lib_deps are relative to the firmware folder.
    private static func absolutize(_ dep: String, in folder: URL) -> String {
        for scheme in ["symlink://", "file://"] where dep.hasPrefix(scheme) {
            let path = String(dep.dropFirst(scheme.count))
            if path.hasPrefix("/") || path.hasPrefix("~") { return dep }
            return scheme + folder.appendingPathComponent(path).standardizedFileURL.path
        }
        if dep.hasPrefix("./") || dep.hasPrefix("../") {
            return folder.appendingPathComponent(dep).standardizedFileURL.path
        }
        return dep
    }

    /// Writes Targets/<Name>/platformio.ini. Rewritten before every build.
    static func write(for fw: Firmware, config c: Config) throws {
        if c.simEnv != nil { return }  // a DasSim project already: nothing to write
        let lib = Paths.library
        guard FileManager.default.fileExists(atPath: lib.appendingPathComponent("library.json").path) else {
            throw LaunchError("DasSim's simulator files are missing from \(lib.path). Reinstall DasSim.")
        }
        var ini = """
        ; Made by DasSim.app for \(fw.folder.path)
        ; Rewritten on every build: change the firmware's own platformio.ini instead.
        ; Run by hand with:  pio run -d "<this folder>" -t exec

        [platformio]
        default_envs = sim
        src_dir = \(c.srcDir.path)

        """
        if let inc = c.includeDir { ini += "include_dir = \(inc.path)\n" }
        if let l = c.libDir { ini += "lib_dir = \(l.path)\n" }
        ini += """

        [env:sim]
        platform = native
        extra_scripts = pre:\(lib.appendingPathComponent("scripts/dassim_project.py").path)
        lib_deps =
            symlink://\(lib.path)

        """
        ini += c.libDeps.map { "    \($0)\n" }.joined()
        ini += "build_flags =\n    -std=gnu++17\n    -DDASSIM_APP_NAME=\\\"\(fw.name)\\\"\n"
        ini += c.defines.map { "    \($0)\n" }.joined()

        try FileManager.default.createDirectory(at: fw.target, withIntermediateDirectories: true)
        let file = fw.target.appendingPathComponent("platformio.ini")
        // Leave the file alone when nothing changed, so PlatformIO doesn't rebuild everything.
        if (try? String(contentsOf: file, encoding: .utf8)) != ini {
            try ini.write(to: file, atomically: true, encoding: .utf8)
        }
    }
}

// MARK: - Runner (become the built firmware)

/// One app, one window: DasSim doesn't start the firmware as a second app. It
/// replaces itself with it (execv), so the process macOS knows as DasSim (same
/// Dock icon, same pid) now runs the firmware. Opening DasSim again while it
/// runs just brings the StopWatch window to the front, as for any running app.
enum Runner {
    static func exec(program: URL, logDir: URL) throws -> Never {
        let fm = FileManager.default
        guard fm.isExecutableFile(atPath: program.path) else { throw LaunchError("The build made no program") }

        // Serial output goes to a file, since there's no terminal.
        let logURL = logDir.appendingPathComponent("serial.log")
        fm.createFile(atPath: logURL.path, contents: nil)
        let log = open(logURL.path, O_WRONLY | O_TRUNC)
        let null = open("/dev/null", O_RDONLY)
        if log >= 0 { dup2(log, 1); dup2(log, 2) }
        if null >= 0 { dup2(null, 0) }

        let args = [program.path]
        var argv: [UnsafeMutablePointer<CChar>?] = args.map { strdup($0) } + [nil]
        execv(program.path, &argv)
        // Only reached if execv failed.
        throw LaunchError("Couldn't start \(program.lastPathComponent): \(String(cString: strerror(errno)))")
    }
}

// MARK: - Window

struct LauncherView: View {
    @EnvironmentObject var model: Launcher

    var body: some View {
        VStack(spacing: 14) {
            Image(nsImage: NSApp.applicationIconImage)
                .resizable()
                .frame(width: 96, height: 96)
            content
            if model.showLog { logView }
        }
        .padding(28)
        .onDrop(of: [.fileURL], isTargeted: nil) { providers in
            _ = providers.first?.loadObject(ofClass: URL.self) { url, _ in
                if let url { Task { @MainActor in model.use(url) } }
            }
            return true
        }
    }

    @ViewBuilder private var content: some View {
        switch model.phase {
        case .welcome:
            Text("No firmware yet").font(.title2.bold())
            Text("DasSim doesn't run .bin files. It builds your firmware's source code for the Mac and runs it in a StopWatch window.\n\nChoose the folder that holds your firmware's platformio.ini, or drag it here. DasSim only reads it.")
                .multilineTextAlignment(.center)
                .foregroundStyle(.secondary)
                .fixedSize(horizontal: false, vertical: true)
            Button("Choose Firmware Folder…") { model.chooseFolder() }
                .keyboardShortcut(.defaultAction)
                .controlSize(.large)

        case .missing(let tools):
            Text("DasSim needs a few free tools").font(.title2.bold())
            VStack(alignment: .leading, spacing: 8) {
                if tools.contains("clt") {
                    Label("Apple's Command Line Tools (the compiler)", systemImage: "hammer")
                }
                if tools.contains("platformio") { Label("PlatformIO", systemImage: "shippingbox") }
                if tools.contains("sdl2") { Label("SDL2", systemImage: "macwindow") }
            }
            Text(installHint(tools))
                .font(.system(.body, design: .monospaced))
                .textSelection(.enabled)
                .padding(8)
                .background(.quaternary, in: RoundedRectangle(cornerRadius: 6))
            HStack {
                if tools.contains("clt") {
                    Button("Install Command Line Tools") {
                        _ = Tools.run("/usr/bin/xcode-select", ["--install"])
                    }
                }
                Button("Try Again") { model.build() }.keyboardShortcut(.defaultAction)
            }

        case .building:
            Text("Building \(model.firmware?.name ?? "")").font(.title2.bold())
            ProgressView().controlSize(.small)
            Text(model.status)
                .font(.callout)
                .foregroundStyle(.secondary)
                .lineLimit(1)
                .truncationMode(.middle)
            HStack {
                Button(model.showLog ? "Hide Log" : "Show Log") { model.showLog.toggle() }
                Button("Stop") { model.stop() }
            }

        case .failed(let headline):
            Text(headline).font(.title2.bold()).multilineTextAlignment(.center)
            if !model.detail.isEmpty {
                Text(model.detail)
                    .multilineTextAlignment(.center)
                    .foregroundStyle(.secondary)
                    .fixedSize(horizontal: false, vertical: true)
            }
            if let fw = model.firmware {
                Text(fw.folder.path).font(.callout).foregroundStyle(.secondary).textSelection(.enabled)
            }
            HStack {
                Button("Choose Another Folder…") { model.chooseFolder() }
                if !model.log.isEmpty {
                    Button("Copy Log") {
                        NSPasteboard.general.clearContents()
                        NSPasteboard.general.setString(model.log, forType: .string)
                    }
                }
                Button("Try Again") { model.build() }.keyboardShortcut(.defaultAction)
            }

        case .launched:
            Text("\(model.firmware?.name ?? "Firmware") is running").font(.title2.bold())
        }
    }

    private var logView: some View {
        ScrollViewReader { proxy in
            ScrollView {
                Text(model.log.isEmpty ? " " : model.log)
                    .font(.system(size: 11, design: .monospaced))
                    .textSelection(.enabled)
                    .frame(maxWidth: .infinity, alignment: .leading)
                    .padding(8)
                    .id("end")
            }
            .frame(height: 220)
            .background(.black.opacity(0.25), in: RoundedRectangle(cornerRadius: 6))
            .onChange(of: model.log) { _ in proxy.scrollTo("end", anchor: .bottom) }
        }
    }

    private func installHint(_ tools: [String]) -> String {
        let brew = tools.filter { $0 != "clt" }.map { $0 == "sdl2" ? "sdl2" : "platformio" }
        return brew.isEmpty ? "xcode-select --install" : "brew install " + brew.joined(separator: " ")
    }
}
