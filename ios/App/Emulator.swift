/* Emulator.swift: The state of the emulator for the user interface
   Copyright (c) 2026 Viktor (GitHub: Viktor318)

   This program is free software; you can redistribute it and/or modify
   it under the terms of the GNU General Public License as published by
   the Free Software Foundation; either version 2 of the License, or
   (at your option) any later version.

   This program is distributed in the hope that it will be useful,
   but WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
   GNU General Public License for more details.

   You should have received a copy of the GNU General Public License along
   with this program; if not, write to the Free Software Foundation, Inc.,
   51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.
*/

import AVFoundation
import SwiftUI

struct Machine: Identifiable {
  let id: String
  let name: String
}

/* Shown in an alert */
struct Message: Identifiable {
  let id = UUID()
  let title: String
  let text: String
}

final class Emulator: NSObject, ObservableObject {
  @Published var machines: [Machine] = []
  @Published var machine = "48"
  /* Is there a ROM cartridge in the machine? */
  @Published private(set) var cartridge = false
  @Published var paused = false
  @Published var message: Message?
  @Published var unsaved = false
  @Published private(set) var recent = RecentFiles.load()
  /* The question before a BASIC program is loaded, and the program that
     waits to be saved */
  @Published var basicQuestion: String?
  @Published var basicText: BasicText?
  /* The name of the BASIC program loaded last */
  private(set) var basicName: String?
  private var basicFile = ""
  private var basicLoading = false
  @AppStorage("machine") private var savedMachine = "48"
  @AppStorage("joystick") private var savedJoystick = 2

  /* The view that shows the picture */
  weak var screen: ScreenUIView? {
    /* A new view needs the picture also if nothing changes on it */
    didSet { serial = 0 }
  }

  private var started = false
  private var active = true
  /* Paused because of a call or the sound of another application */
  private var pausedByInterruption = false
  private var activated = Date.distantPast
  private var audioRetry: Timer?
  /* A window is open in front of the picture */
  private var waiting = false
  private var link: CADisplayLink?
  private var pixels = [UInt32](
    repeating: 0, count: Int(FUSE_IOS_MAX_WIDTH * FUSE_IOS_MAX_HEIGHT))
  private var serial: UInt32 = 0

  // MARK: Start and stop

  func start() {
    guard !started else { return }
    started = true
    Settings.register()

    let session = AVAudioSession.sharedInstance()
    var rate = 0.0
    var frames: UInt32 = 0
    do {
      try activateSound()
      rate = session.sampleRate
      frames = UInt32((session.ioBufferDuration * rate).rounded(.up))
    } catch {
      NSLog("Fuse: no audio session: \(error)")
    }
    NotificationCenter.default.addObserver(
      self, selector: #selector(audioInterrupted),
      name: AVAudioSession.interruptionNotification, object: session)
    NotificationCenter.default.addObserver(
      self, selector: #selector(audioReset),
      name: AVAudioSession.mediaServicesWereResetNotification, object: session)

    let roms = Bundle.main.bundlePath + "/roms"
    NSLog("Fuse: starting, sound at \(rate) Hz, \(frames) frames")
    /* Not for ever, should the saved session be what makes it fail */
    let failures = UserDefaults.standard.integer(forKey: "failedStarts")
    UserDefaults.standard.set(failures + 1, forKey: "failedStarts")
    DispatchQueue.main.asyncAfter(deadline: .now() + 5) {
      UserDefaults.standard.set(0, forKey: "failedStarts")
    }
    let first = Settings.string(.startMachine)
    let resume = Settings.bool(.resume) && failures < 2
    _ = fuse_ios_start(roms, dataFolder.path,
                       first.isEmpty ? savedMachine : first, rate, frames,
                       hungarian ? 1 : 0, resume ? 1 : 0)
    Settings.applyAll()
    fuse_ios_set_joystick_type(Int32(savedJoystick))

    let link = CADisplayLink(target: LinkTarget(self),
                             selector: #selector(LinkTarget.tick))
    link.preferredFrameRateRange =
      CAFrameRateRange(minimum: 50, maximum: 60, preferred: 60)
    link.add(to: .main, forMode: .common)
    self.link = link

    /* For the test in the simulator: --open file, --interrupt (an
       interruption that never ends) */
    let arguments = ProcessInfo.processInfo.arguments
    if arguments.contains("--interrupt") {
      DispatchQueue.main.asyncAfter(deadline: .now() + 6) {
        NotificationCenter.default.post(
          name: AVAudioSession.interruptionNotification, object: session,
          userInfo: [AVAudioSessionInterruptionTypeKey:
                       AVAudioSession.InterruptionType.began.rawValue])
      }
    }
    if let index = arguments.firstIndex(of: "--open"),
       index + 1 < arguments.count {
      DispatchQueue.main.asyncAfter(deadline: .now() + 3) {
        self.open(URL(fileURLWithPath: arguments[index + 1]))
      }
    }
  }

  /* In the background the emulation waits */
  func setActive(_ active: Bool) {
    guard self.active != active else { return }
    self.active = active
    if active {
      activated = Date()
      /* The end of an interruption is not always reported */
      endInterruption()
      logLife()
    } else {
      fuse_ios_release_all()
    }
    updatePause()
  }

  private var dataFolder: URL {
    let folder = FileManager.default.urls(
      for: .applicationSupportDirectory, in: .userDomainMask)[0]
    try? FileManager.default.createDirectory(
      at: folder, withIntermediateDirectories: true)
    return folder
  }

  /* The system may close the application in the background without a word:
     what is running is saved on the way there, and goes on at the next
     start */
  func saveSession() {
    guard Settings.bool(.resume) else { return }
    let application = UIApplication.shared
    var task = UIBackgroundTaskIdentifier.invalid
    let end = {
      if task != .invalid { application.endBackgroundTask(task) }
      task = .invalid
    }
    task = application.beginBackgroundTask(expirationHandler: end)
    UserDefaults.standard.set(0, forKey: "failedStarts")
    fuse_ios_save_session()
    DispatchQueue.global(qos: .userInitiated).async {
      let late = fuse_ios_wait(10000) != 0
      NSLog("Fuse: session \(late ? "not saved in time" : "saved")")
      DispatchQueue.main.async(execute: end)
    }
  }

  func togglePause() {
    pausedByInterruption = false
    paused.toggle()
    updatePause()
  }

  private func activateSound() throws {
    let session = AVAudioSession.sharedInstance()
    /* Sound also with the ringer off */
    try session.setCategory(.playback, mode: .default)
    try session.setPreferredSampleRate(48000)
    try session.setPreferredIOBufferDuration(0.01)
    try session.setActive(true)
  }

  private func updatePause() {
    audioRetry?.invalidate()
    audioRetry = nil
    let run = active && !paused && !waiting
    if run {
      do {
        try activateSound()
      } catch {
        /* Without sound for now: the emulation goes on, and the sound is
           started again when it can be */
        NSLog("Fuse: no sound yet: \(error)")
        audioRetry = Timer.scheduledTimer(withTimeInterval: 2,
                                          repeats: false) { [weak self] _ in
          self?.restartSound()
        }
      }
    }
    fuse_ios_set_paused(run ? 0 : 1)
    link?.isPaused = !active
  }

  /* The engine opens the sound output when it goes on after a pause */
  private func restartSound() {
    fuse_ios_set_paused(1)
    updatePause()
  }

  func wait(_ waiting: Bool) {
    guard self.waiting != waiting else { return }
    self.waiting = waiting
    if waiting { fuse_ios_release_all() }
    updatePause()
  }

  private func endInterruption() {
    guard pausedByInterruption else { return }
    pausedByInterruption = false
    paused = false
  }

  /* A call or another application takes the sound */
  @objc private func audioInterrupted(_ notification: Notification) {
    guard let value = notification.userInfo?[
            AVAudioSessionInterruptionTypeKey] as? UInt else { return }
    let began = value == AVAudioSession.InterruptionType.began.rawValue
    DispatchQueue.main.async {
      NSLog("Fuse: interruption \(began ? "began" : "ended")")
      /* In the background it waits anyway */
      guard self.active else { return }
      if !began {
        self.endInterruption()
        self.restartSound()
      } else if Date().timeIntervalSince(self.activated) < 3 {
        /* An old one, from the time in the background; its end may never
           come */
        self.restartSound()
      } else if !self.paused {
        /* The user sees the pause, and can end it too */
        self.pausedByInterruption = true
        self.paused = true
        self.updatePause()
      }
    }
  }

  /* The sound system of the iPad was restarted */
  @objc private func audioReset(_ notification: Notification) {
    DispatchQueue.main.async {
      if self.active { self.restartSound() }
    }
  }

  /* For the test in the simulator, and for finding faults: does it run? */
  private func logLife() {
    let before = fuse_ios_frames()
    DispatchQueue.main.asyncAfter(deadline: .now() + 4) {
      let run = fuse_ios_frames() &- before
      NSLog("Fuse: \(run) frames in 4 s after activation, " +
            "\(self.paused ? "paused" : "running")")
    }
  }

  // MARK: Picture and events

  fileprivate func tick() {
    var width: Int32 = 0, height: Int32 = 0
    if fuse_ios_copy_frame(&pixels, &width, &height, &serial) != 0 {
      screen?.show(pixels, width: Int(width), height: Int(height))
    }

    var text = [CChar](repeating: 0, count: 1024)
    while true {
      let event = fuse_ios_poll_event(&text, text.count)
      if event == FUSE_IOS_EVENT_NONE { break }
      handle(event, String(cString: text))
    }
  }

  private func handle(_ event: fuse_ios_event, _ text: String) {
    NSLog("Fuse: event \(event.rawValue) \(text)")
    switch event {
    case FUSE_IOS_EVENT_READY:
      var list: [Machine] = []
      var id: UnsafePointer<CChar>?, name: UnsafePointer<CChar>?
      while fuse_ios_machine(list.count, &id, &name) != 0 {
        list.append(Machine(id: String(cString: id!),
                            name: String(cString: name!)))
      }
      machines = list
    case FUSE_IOS_EVENT_MACHINE:
      machine = text
    case FUSE_IOS_EVENT_CARTRIDGE:
      cartridge = text == "1"
    case FUSE_IOS_EVENT_FAILED:
      message = Message(
        title: T("Error"),
        text: String(format: T("The emulator couldn't start: %@"), text))
    case FUSE_IOS_EVENT_INFO:
      /* How many lines were loaded */
      guard basicLoading else { break }
      basicLoading = false
      message = Message(title: "Fuse", text: text)
    case FUSE_IOS_EVENT_BASIC_QUESTION:
      basicQuestion = text
    case FUSE_IOS_EVENT_BASIC_SAVED:
      basicSaved(text)
    case FUSE_IOS_EVENT_WARNING, FUSE_IOS_EVENT_ERROR:
      basicLoading = false
      message = Message(title: event == FUSE_IOS_EVENT_ERROR ?
                          T("Error") : "Fuse", text: text)
    case FUSE_IOS_EVENT_UNSAVED:
      unsaved = true
    default:
      break
    }
  }

  // MARK: Requests

  func select(_ machine: String) {
    savedMachine = machine
    fuse_ios_select_machine(machine)
  }

  func answerUnsaved(discard: Bool) {
    fuse_ios_answer_unsaved(discard ? 1 : 0)
  }

  static var documents: URL {
    FileManager.default.urls(for: .documentDirectory, in: .userDomainMask)[0]
  }

  /* A folder in that of the application, made when it is needed first */
  private static func folder(_ name: String) -> URL {
    let folder = documents.appendingPathComponent(name, isDirectory: true)
    try? FileManager.default.createDirectory(
      at: folder, withIntermediateDirectories: true)
    return folder
  }
  static var snapshots: URL { folder("Snapshots") }
  static var basic: URL { folder("BASIC") }

  static func pathInDocuments(_ url: URL) -> String? {
    let path = url.standardizedFileURL.path
    let documents = Emulator.documents.standardizedFileURL.path + "/"
    guard path.hasPrefix(documents) else { return nil }
    return String(path.dropFirst(documents.count))
  }

  func open(_ url: URL, basic: Bool = false) {
    /* What was opened is to be seen */
    if paused { togglePause() }
    let access = url.startAccessingSecurityScopedResource()
    defer { if access { url.stopAccessingSecurityScopedResource() } }

    let basic = basic || BasicText.isText(url)
    do {
      let path = try local(url).path
      remember(RecentFile(url, basic: basic))
      if basic {
        basicName = url.deletingPathExtension().lastPathComponent
        basicFile = path
        basicLoading = true
        fuse_ios_load_basic(path, 0)
      } else {
        basicName = nil
        fuse_ios_open(path)
      }
    } catch {
      message = Message(
        title: T("Error"),
        text: String(format: T("The file couldn't be read: %@"),
                     error.localizedDescription))
    }
  }

  /* The engine opens the file later and on another thread, when the right
     to read a file of another application may be gone: it gets a copy */
  private func local(_ url: URL) throws -> URL {
    if Emulator.pathInDocuments(url) != nil { return url }

    let manager = FileManager.default
    let folder = manager.temporaryDirectory
      .appendingPathComponent(UUID().uuidString)
    try manager.createDirectory(at: folder, withIntermediateDirectories: true)
    let copy = folder.appendingPathComponent(url.lastPathComponent)
    var failure: Error?
    var coordination: NSError?
    /* Also downloads it if it is only in the cloud */
    NSFileCoordinator().coordinate(readingItemAt: url,
                                   error: &coordination) { source in
      do { try manager.copyItem(at: source, to: copy) }
      catch { failure = error }
    }
    if let error = failure ?? coordination { throw error }
    return copy
  }

  // MARK: Recent files

  private func remember(_ file: RecentFile?) {
    guard let file = file else { return }
    recent = Array(([file] + recent.filter { $0.id != file.id })
                     .prefix(RecentFiles.most))
    RecentFiles.save(recent)
  }

  func open(_ file: RecentFile) {
    if let url = file.url {
      open(url, basic: file.basic)
      return
    }
    recent.removeAll { $0.id == file.id }
    RecentFiles.save(recent)
    message = Message(
      title: T("Error"),
      text: String(format: T("The file is no longer there: %@"), file.name))
  }

  func forgetRecent() {
    recent = []
    RecentFiles.save(recent)
  }

  // MARK: BASIC programs as text

  /* After the question whether the machine may be reset */
  func answerBasic(reset: Bool) {
    if reset {
      fuse_ios_load_basic(basicFile, 1)
    } else {
      basicLoading = false
    }
  }

  /* The engine writes it to a file of its own; where it goes from there is
     asked when it is ready */
  func saveBasic() {
    fuse_ios_save_basic(FileManager.default.temporaryDirectory
                          .appendingPathComponent("fuse-program.bas").path)
  }

  private func basicSaved(_ path: String) {
    let file = URL(fileURLWithPath: path)
    if let data = try? Data(contentsOf: file) {
      basicText = BasicText(data: data)
    }
    try? FileManager.default.removeItem(at: file)
  }

  // MARK: Snapshots

  func saveSnapshot(quietly: Bool = false) {
    let format = DateFormatter()
    format.locale = Locale(identifier: "en_US_POSIX")
    format.dateFormat = "yyyy-MM-dd HH.mm.ss"
    let name = "Fuse \(format.string(from: Date())).szx"
    fuse_ios_save_snapshot(Emulator.snapshots.appendingPathComponent(name).path)
    if quietly { return }
    message = Message(title: "Fuse",
                      text: String(format: T("Snapshot saved: %@"), name))
  }
}

/* The display link keeps its target; the emulator isn't to be kept by it */
private final class LinkTarget: NSObject {
  weak var emulator: Emulator?
  init(_ emulator: Emulator) { self.emulator = emulator }
  @objc func tick() { emulator?.tick() }
}
