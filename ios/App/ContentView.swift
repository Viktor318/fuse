/* ContentView.swift: The window of the application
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

import SwiftUI
import UniformTypeIdentifiers

struct ContentView: View {
  @EnvironmentObject var emulator: Emulator
  @AppStorage("showKeyboard") private var showKeyboard = true
  @AppStorage("showJoystick") private var showJoystick = false
  @AppStorage("smooth") private var smooth = false
  /* In landscape the picture has the whole height, with the keyboard on it */
  @AppStorage("overPicture") private var overPicture = false
  @AppStorage("keyboardOnTop") private var keyboardOnTop = false
  @AppStorage("keyOpacity") private var strength = 0.4
  @AppStorage("fullScreen") private var fullScreen = false
  @State private var opening = false
  @State private var about = false
  @State private var snapshots = false
  @State private var browse = false
  @State private var settings = false
  @AppStorage("border") private var border = 0
  @AppStorage("sharp") private var sharp = true
  @AppStorage("joystickScale") private var joystickScale = 1.0
  @AppStorage("joystickStrength") private var joystickStrength = 0.5
  @AppStorage("stayAwake") private var stayAwake = true

  var body: some View {
    screen
      .sheet(isPresented: $about) { AboutView() }
      .sheet(isPresented: $settings, onDismiss: { emulator.wait(false) }) {
        SettingsView().environmentObject(emulator)
      }
      .onChange(of: stayAwake, initial: true) { _, on in
        UIApplication.shared.isIdleTimerDisabled = on && !emulator.paused
      }
      .onChange(of: emulator.paused) { _, paused in
        UIApplication.shared.isIdleTimerDisabled = stayAwake && !paused
      }
      .sheet(isPresented: $snapshots, onDismiss: {
        /* One window can only come after the other has gone */
        if browse { opening = true }
        browse = false
      }) {
        SnapshotsView(browse: $browse).environmentObject(emulator)
      }
  }

  private var screen: some View {
    GeometryReader { window in
      let landscape = window.size.width > window.size.height
      let over = overPicture && landscape
      /* The whole size on the 12.9" iPad, both in portrait and in landscape.
         Higher in landscape, and the picture would have to be smaller; on
         the smaller iPads that comes a little sooner. */
      let share: CGFloat = window.size.height > 900 ? 0.4355 : 0.42
      let keyboardHeight = min(
        KeyboardUIView.fullHeight,
        window.size.width * KeyboardUIView.fullHeight / 1024,
        window.size.height * share)

      VStack(spacing: 0) {
        if !fullScreen { bar(landscape: landscape) }
        ZStack {
          ScreenView(smooth: smooth, border: border, sharp: sharp)
            .ignoresSafeArea(edges: fullScreen ? .all : [])
          /* On the picture: the keyboard at the top or at the bottom, and
             the joystick where the keyboard isn't */
          VStack(spacing: 0) {
            if over && showKeyboard && keyboardOnTop {
              OverlayKeyboardView(strength: $strength, onTop: $keyboardOnTop)
                .frame(height: keyboardHeight)
            }
            if showJoystick {
              JoystickView(size: joystickScale, strength: joystickStrength)
            } else {
              Spacer(minLength: 0)
            }
            if over && showKeyboard && !keyboardOnTop {
              OverlayKeyboardView(strength: $strength, onTop: $keyboardOnTop)
                .frame(height: keyboardHeight)
            }
          }
          if emulator.paused {
            Text(T("Paused"))
              .font(.title2.bold())
              .padding(12)
              .background(.black.opacity(0.7),
                          in: RoundedRectangle(cornerRadius: 10))
              .foregroundColor(.white)
              .allowsHitTesting(false)
          }
          if fullScreen {
            /* On the border, at the edge without the keyboard */
            VStack {
              let below = over && showKeyboard && keyboardOnTop
              if below { Spacer() }
              fullScreenButtons(landscape: landscape)
              if !below { Spacer() }
            }
            .padding(6)
          }
        }
        if showKeyboard && !over {
          KeyboardView().frame(height: keyboardHeight)
        }
      }
    }
    .statusBarHidden(fullScreen)
    .onAppear {
      /* For the test in the simulator */
      if ProcessInfo.processInfo.arguments.contains("--settings") {
        DispatchQueue.main.asyncAfter(deadline: .now() + 8) {
          settings = true
        }
      }
      if ProcessInfo.processInfo.arguments.contains("--about") {
        DispatchQueue.main.asyncAfter(deadline: .now() + 8) { about = true }
      }
      if ProcessInfo.processInfo.arguments.contains("--snapshots") {
        DispatchQueue.main.asyncAfter(deadline: .now() + 5) {
          emulator.saveSnapshot(quietly: true)
        }
        DispatchQueue.main.asyncAfter(deadline: .now() + 8) {
          snapshots = true
        }
      }
    }
    .background(Color.black)
    .preferredColorScheme(.dark)
    .persistentSystemOverlays(.hidden)
    .fileImporter(isPresented: $opening, allowedContentTypes: [.data]) {
      switch $0 {
      case .success(let url):
        emulator.open(url)
      case .failure(let error):
        emulator.message = Message(title: T("Error"),
                                   text: error.localizedDescription)
      }
    }
    .alert(item: $emulator.message) {
      Alert(title: Text($0.title), message: Text($0.text),
            dismissButton: .default(Text(T("OK"))))
    }
    .background(
      /* A view has room for one alert only */
      Color.clear.alert(T("Unsaved changes"), isPresented: $emulator.unsaved) {
        Button(T("Discard"), role: .destructive) {
          emulator.answerUnsaved(discard: true)
        }
        Button(T("Cancel"), role: .cancel) {
          emulator.answerUnsaved(discard: false)
        }
      } message: {
        Text(T("The changes of the tape or disk in the machine will be lost."))
      }
    )
  }

  private var keyboardButton: some View {
    BarButton(label: "Keyboard", on: showKeyboard, font: 24) {
      showKeyboard.toggle()
    } icon: {
      Image(systemName: "keyboard")
    }
  }

  /* Only in landscape: in portrait the keyboard is always below */
  @ViewBuilder private func modeButton(landscape: Bool) -> some View {
    if landscape && showKeyboard {
      BarButton(label: overPicture ? "Keyboard below the picture"
                                   : "Keyboard on the picture") {
        overPicture.toggle()
      } icon: {
        KeyboardModeIcon(over: overPicture)
      }
    }
  }

  private func fullScreenButtons(landscape: Bool) -> some View {
    HStack(spacing: 6) {
      BarButton(label: "Leave full screen") { fullScreen = false } icon: {
        Image(systemName: "arrow.down.right.and.arrow.up.left")
      }
      keyboardButton
      modeButton(landscape: landscape)
    }
    .padding(.horizontal, 8)
    .background(.black.opacity(0.35), in: Capsule())
    .opacity(0.7)
  }

  private func bar(landscape: Bool) -> some View {
    HStack(spacing: 6) {
      Button { opening = true } label: {
        Label { Text(T("Open")) } icon: {
          Image(systemName: "folder").font(.system(size: 25))
        }
          .frame(minHeight: BarButton<Image>.size)
          .contentShape(Rectangle())
      }
      .padding(.trailing, 14)
      Menu {
        ForEach(emulator.machines) { machine in
          Button { emulator.select(machine.id) } label: {
            if machine.id == emulator.machine {
              Label(machine.name, systemImage: "checkmark")
            } else {
              Text(machine.name)
            }
          }
        }
      } label: {
        Text(emulator.machines.first { $0.id == emulator.machine }?.name ??
             T("Machine"))
          .frame(minHeight: BarButton<Image>.size)
          .contentShape(Rectangle())
      }

      Spacer()

      BarButton(label: emulator.paused ? "Continue" : "Pause") {
        emulator.togglePause()
      } icon: {
        Image(systemName: emulator.paused ? "play.fill" : "pause.fill")
      }
      BarButton(label: "Joystick", on: showJoystick, font: 24) {
        showJoystick.toggle()
      } icon: {
        Image(systemName: "gamecontroller")
      }
      keyboardButton
      modeButton(landscape: landscape)
      BarButton(label: "Full screen") { fullScreen = true } icon: {
        Image(systemName: "arrow.up.left.and.arrow.down.right")
      }
      more
    }
    .padding(.horizontal, 16)
    .padding(.vertical, 3)
    .tint(.white)
    .background(Color(white: 0.15))
  }

  private var more: some View {
    Menu {
      Button { emulator.saveSnapshot() } label: {
        Label(T("Save snapshot"), systemImage: "camera")
      }
      Button { snapshots = true } label: {
        Label(T("Load snapshot…"), systemImage: "clock.arrow.circlepath")
      }
      Menu(T("Tape")) {
        Button(T("Play / Stop")) { fuse_ios_tape_toggle() }
        Button(T("Rewind")) { fuse_ios_tape_rewind() }
      }
      Divider()
      Button(T("Reset")) { fuse_ios_reset(0) }
      Button(T("Hard reset")) { fuse_ios_reset(1) }
      Divider()
      Button { settings = true } label: {
        Label(T("Settings…"), systemImage: "gearshape")
      }
      Button(T("About")) { about = true }
    } label: {
      Image(systemName: "ellipsis.circle")
        .font(.system(size: 27))
        .frame(width: BarButton<Image>.size, height: BarButton<Image>.size)
        .contentShape(Rectangle())
    }
    .accessibilityLabel(T("More"))
  }
}

/* An icon that is easy to hit with a finger: Apple asks for 44 points */
private struct BarButton<Icon: View>: View {
  static var size: CGFloat { 44 }

  let label: String
  var on = false
  /* The symbols are drawn about 32 points wide; the wide ones need a smaller
     font for that */
  var font: CGFloat = 27
  let action: () -> Void
  @ViewBuilder let icon: () -> Icon

  var body: some View {
    Button(action: action) {
      icon()
        .font(.system(size: font))
        .foregroundColor(.white)
        .frame(width: Self.size, height: Self.size)
        .background(Color(white: 1, opacity: on ? 0.22 : 0),
                    in: RoundedRectangle(cornerRadius: 9))
        .contentShape(Rectangle())
    }
    .buttonStyle(.plain)
    .accessibilityLabel(T(label))
    .accessibilityAddTraits(on ? .isSelected : [])
  }
}

/* The present mode of the keyboard: solid when it has a place of its own,
   dashed when it is on the picture */
private struct KeyboardModeIcon: View {
  let over: Bool

  var body: some View {
    ZStack {
      RoundedRectangle(cornerRadius: 3)
        .stroke(style: StrokeStyle(lineWidth: 2.2, lineCap: .round,
                                   dash: over ? [3.5, 4.8] : []))
      VStack(spacing: 5) {
        HStack(spacing: 4.6) {
          ForEach(0..<4, id: \.self) { _ in
            Circle().frame(width: 2.7, height: 2.7)
          }
        }
        Capsule().frame(width: 13, height: 2.4)
      }
    }
    .frame(width: 33, height: 22)
  }
}

/* Which build of the application this is */
private struct Build {
  let version, engine, built, system: String

  init() {
    let info = { (key: String) in
      Bundle.main.object(forInfoDictionaryKey: key) as? String ?? "?"
    }
    version = info("CFBundleShortVersionString") +
              " (" + info("CFBundleVersion") + ")"
    engine = info("FuseEngineVersion")

    let format = DateFormatter()
    format.locale = Locale(identifier: "en_US_POSIX")
    format.dateFormat = "yyyy-MM-dd"
    var date = info("FuseBuildDate")
    if let day = format.date(from: date) {
      let local = DateFormatter()
      local.locale = Locale(identifier: hungarian ? "hu" : "en")
      local.dateStyle = .medium
      date = local.string(from: day)
    }
    built = date + " · " + info("FuseCommit")
    system = UIDevice.current.systemName + " " + UIDevice.current.systemVersion
  }

  struct Row: Identifiable {
    let id, value: String
  }

  var rows: [Row] {
    [Row(id: T("Application"), value: version),
     Row(id: T("Fuse engine"), value: engine),
     Row(id: T("Built"), value: built), Row(id: T("System"), value: system)]
  }

  var text: String {
    rows.map { $0.id + ": " + $0.value }.joined(separator: "\n")
  }
}

struct AboutView: View {
  @Environment(\.dismiss) private var dismiss
  @State private var copied = false
  private let build = Build()

  private var licence: String {
    guard let url = Bundle.main.url(forResource: "COPYING",
                                    withExtension: nil),
          let text = try? String(contentsOf: url, encoding: .utf8) else {
      return ""
    }
    return text
  }

  var body: some View {
    NavigationStack {
      List {
        Section {
          HStack(spacing: 16) {
            Image("Logo").resizable()
              .frame(width: 72, height: 72)
              .clipShape(RoundedRectangle(cornerRadius: 16))
            VStack(alignment: .leading, spacing: 4) {
              Text(T("Fuse for the iPad")).font(.title2.bold())
              Text(String(format: T("Version %@"), build.version))
              Text(T("Hungarian edition for the iPad, test version"))
                .font(.subheadline).foregroundColor(.secondary)
            }
          }
          .padding(.vertical, 6)
        }
        Section {
          ForEach(build.rows) { row in
            LabeledContent(row.id, value: row.value)
          }
          Button(copied ? T("Copied") : T("Copy these data")) {
            UIPasteboard.general.string = build.text
            copied = true
          }
        }
        Section {
          Text("Fuse – the Free Unix Spectrum Emulator").font(.headline)
          Text("© 1999–2026 Philip Kendall and others\n© 2026 Viktor318")
          Text(T("Free software under the GNU General Public License, version 2 or later, without any warranty."))
          Text(T("The ROM images are the copyright of their owners; Amstrad allows distributing those of the Spectrum with emulators."))
        }
        Link(T("Source code"),
             destination: URL(string:
               "https://github.com/Viktor318/fuse/tree/ios")!)
        NavigationLink(T("Licence")) {
          ScrollView {
            Text(licence).font(.footnote.monospaced()).padding()
          }
          .navigationTitle(T("Licence"))
        }
      }
      .navigationTitle(T("About"))
      .toolbar { Button(T("OK")) { dismiss() } }
    }
  }
}
