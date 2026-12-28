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
  /* The file to open is a BASIC program as text */
  @State private var openingBasic = false
  @State private var about = false
  @State private var snapshots = false
  @State private var browse = false
  @State private var settings = false
  @State private var menu: OpenMenu?
  /* Where the name of the machine begins: its menu is below it */
  @State private var machineLeft: CGFloat = 0
  @AppStorage("border") private var border = 0
  @AppStorage("sharp") private var sharp = true
  @AppStorage("joystickScale") private var joystickScale = 1.0
  @AppStorage("joystickStrength") private var joystickStrength = 0.5
  @AppStorage("stayAwake") private var stayAwake = true
  @AppStorage("clearMenus") private var clearMenus = true
  @AppStorage("keyboard") private var keyboard = ""
  @AppStorage("defaultKeyboard") private var defaultKeyboard = "48"

  private var kind: KeyboardKind {
    KeyboardKind(chosen: keyboard, other: defaultKeyboard,
                 machine: emulator.machine)
  }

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
        if browse { browseFiles() }
        browse = false
      }) {
        SnapshotsView(browse: $browse).environmentObject(emulator)
      }
  }

  private var screen: some View {
    GeometryReader { window in
      let landscape = window.size.width > window.size.height
      let over = overPicture && landscape
      let solid = showKeyboard && !over
      let insets = window.safeAreaInsets
      /* In full screen up to the edges of the screen */
      let height = window.size.height +
        (fullScreen ? insets.top + insets.bottom : 0)
      /* The whole size on the 12.9" iPad, both in portrait and in landscape.
         Higher in landscape, and the picture would have to be smaller; on
         the smaller iPads that comes a little sooner. */
      let share: CGFloat = height > 900 ? 0.4355 : fullScreen ? 0.407 : 0.42
      let whole = kind.height(landscape: landscape)
      /* The picture is as wide as the window in portrait: a higher keyboard
         gets only what that leaves */
      let room = landscape ? whole :
        max(window.size.width * KeyboardKind.height / 1024,
            height - (fullScreen ? 0 : 50) - window.size.width * 0.75)
      let keyboardHeight = min(whole, window.size.width * whole / 1024,
                               height * share, room)

      ZStack(alignment: .topLeading) {
        VStack(spacing: 0) {
          if !fullScreen { bar(landscape: landscape) }
          picture(insets: insets, landscape: landscape,
                  keyboardHeight: keyboardHeight)
          if solid {
            /* In landscape as wide as on the picture */
            KeyboardView(kind: kind)
              .frame(height: keyboardHeight)
              .padding(.horizontal, landscape
                ? OverlayKeyboardView.side(window.size.width) : 0)
          }
        }
        .ignoresSafeArea(edges: fullScreen ? .all : [])
        if let menu = menu, !fullScreen {
          opened(menu, in: window.size)
        }
      }
      .coordinateSpace(name: "window")
    }
    .statusBarHidden(fullScreen)
    /* The keyboard is at the edge: a swipe there isn't to leave at once */
    .defersSystemGestures(on: fullScreen ? .bottom : [])
    .onAppear {
      /* For the test in the simulator */
      if ProcessInfo.processInfo.arguments.contains("--settings") {
        DispatchQueue.main.asyncAfter(deadline: .now() + 8) {
          settings = true
        }
      }
      if ProcessInfo.processInfo.arguments.contains("--menu") {
        DispatchQueue.main.asyncAfter(deadline: .now() + 8) { menu = .more }
      }
      if ProcessInfo.processInfo.arguments.contains("--files") {
        DispatchQueue.main.asyncAfter(deadline: .now() + 8) { menu = .files }
      }
      if ProcessInfo.processInfo.arguments.contains("--save-basic") {
        DispatchQueue.main.asyncAfter(deadline: .now() + 6) {
          emulator.saveBasic()
        }
      }
      if ProcessInfo.processInfo.arguments.contains("--machines") {
        DispatchQueue.main.asyncAfter(deadline: .now() + 8) {
          menu = .machines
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
    .fileImporter(isPresented: $opening,
                  allowedContentTypes: openingBasic ? BasicText.loadable
                                                    : [.data]) {
      switch $0 {
      case .success(let url):
        emulator.open(url, basic: openingBasic)
      case .failure(let error):
        emulator.message = Message(title: T("Error"),
                                   text: error.localizedDescription)
      }
    }
    .fileDialogDefaultDirectory(openingBasic ? Emulator.basic : nil)
    .background(basicWindows)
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

  private func browseFiles(basic: Bool = false) {
    openingBasic = basic
    opening = true
  }

  /* Where to save the BASIC program, and the question before one is loaded */
  private var basicWindows: some View {
    Color.clear
      .fileExporter(isPresented: Binding(
                      get: { emulator.basicText != nil },
                      set: { if !$0 { emulator.basicText = nil } }),
                    document: emulator.basicText, contentType: .basicText,
                    defaultFilename: emulator.basicName ?? "program") {
        if case .failure(let error) = $0 {
          emulator.message = Message(title: T("Error"),
                                     text: error.localizedDescription)
        }
      }
      .fileDialogDefaultDirectory(emulator.basicText == nil ? nil
                                                            : Emulator.basic)
      .alert(T("Load BASIC text"), isPresented: Binding(
               get: { emulator.basicQuestion != nil },
               set: { if !$0 { emulator.basicQuestion = nil } })) {
        Button(T("Continue")) { emulator.answerBasic(reset: true) }
        Button(T("Cancel"), role: .cancel) {
          emulator.answerBasic(reset: false)
        }
      } message: {
        Text(emulator.basicQuestion ?? "")
      }
  }

  /* The picture and what is on it */
  private func picture(insets: EdgeInsets, landscape: Bool,
                       keyboardHeight: CGFloat) -> some View {
    let over = overPicture && landscape
    let solid = showKeyboard && !over
    /* In full screen the buttons have to fit below fire */
    let free: CGFloat = fullScreen && !solid ? 78 - insets.bottom : 0
    let bottom: CGFloat = fullScreen && !solid ? insets.bottom : 0
    /* On the right, at the edge without the keyboard */
    let corner: Alignment = over && showKeyboard && keyboardOnTop
      ? .bottomTrailing : .topTrailing
    return ZStack {
      ScreenView(smooth: smooth, border: border, sharp: sharp)
      /* On the picture: the keyboard at the top or at the bottom, and
         the joystick where the keyboard isn't */
      VStack(spacing: 0) {
        if over && showKeyboard && keyboardOnTop {
          OverlayKeyboardView(kind: kind, strength: $strength,
                              onTop: $keyboardOnTop)
            .frame(height: keyboardHeight)
        }
        if showJoystick {
          JoystickView(size: joystickScale, strength: joystickStrength,
                       below: free)
        } else {
          Spacer(minLength: 0)
        }
        if over && showKeyboard && !keyboardOnTop {
          OverlayKeyboardView(kind: kind, strength: $strength,
                              onTop: $keyboardOnTop)
            .frame(height: keyboardHeight)
        }
      }
      .padding(.top, fullScreen ? insets.top : 0)
      .padding(.bottom, bottom)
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
        fullScreenButtons(landscape: landscape)
          .padding(6)
          .frame(maxWidth: .infinity, maxHeight: .infinity,
                 alignment: corner)
      }
    }
  }

  private var keyboardButton: some View {
    BarButton(label: "Keyboard", on: showKeyboard, font: 24) {
      showKeyboard.toggle()
    } icon: {
      Image(systemName: "keyboard")
    }
  }

  /* Only in landscape: in portrait the keyboard is always below. Without a
     keyboard it stays, or the buttons beside it would move. */
  @ViewBuilder private func modeButton(landscape: Bool) -> some View {
    if landscape {
      BarButton(label: overPicture ? "Keyboard below the picture"
                                   : "Keyboard on the picture") {
        overPicture.toggle()
      } icon: {
        KeyboardModeIcon(over: overPicture)
      }
      .disabled(!showKeyboard)
      .opacity(showKeyboard ? 1 : 0.35)
    }
  }

  private var pauseButton: some View {
    BarButton(label: emulator.paused ? "Continue" : "Pause") {
      emulator.togglePause()
    } icon: {
      Image(systemName: emulator.paused ? "play.fill" : "pause.fill")
    }
  }

  private var joystickButton: some View {
    BarButton(label: "Joystick", on: showJoystick, font: 24) {
      showJoystick.toggle()
    } icon: {
      Image(systemName: "gamecontroller")
    }
  }

  /* In the order of the toolbar, without the pause */
  private func fullScreenButtons(landscape: Bool) -> some View {
    HStack(spacing: 6) {
      joystickButton
      keyboardButton
      modeButton(landscape: landscape)
      BarButton(label: "Leave full screen") { fullScreen = false } icon: {
        Image(systemName: "arrow.down.right.and.arrow.up.left")
      }
    }
    .padding(.horizontal, 8)
    .background(.black.opacity(0.35), in: Capsule())
    .opacity(0.7)
  }

  private func bar(landscape: Bool) -> some View {
    HStack(spacing: 6) {
      Button { menu = .files } label: {
        Label { Text(T("Open")) } icon: {
          Image(systemName: "folder").font(.system(size: 25))
        }
          .frame(minHeight: BarButton<Image>.size)
          .contentShape(Rectangle())
      }
      .padding(.trailing, 14)
      Button { menu = .machines } label: {
        Text(emulator.machines.first { $0.id == emulator.machine }?.name ??
             T("Machine"))
          .frame(minHeight: BarButton<Image>.size)
          .contentShape(Rectangle())
      }
      .background(GeometryReader { place in
        let left = place.frame(in: .named("window")).minX
        Color.clear.onChange(of: left, initial: true) { _, now in
          machineLeft = now
        }
      })

      Spacer()

      pauseButton
      joystickButton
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
    BarButton(label: "More") { menu = .more } icon: {
      Image(systemName: "ellipsis.circle")
    }
  }

  // MARK: Menus

  /* The menus of the system have small letters that can't be changed */
  private enum OpenMenu { case files, more, machines }

  private var menuGround: AnyShapeStyle {
    clearMenus ? AnyShapeStyle(.thinMaterial)
               : AnyShapeStyle(Color(white: 0.17))
  }

  private func opened(_ which: OpenMenu, in window: CGSize) -> some View {
    let width = min(window.width - 16, which == .machines ? 280 : 330)
    let left = which == .more ? window.width - width - 12 :
               which == .files ? 12 : machineLeft - 16
    return ZStack(alignment: .topLeading) {
      /* A tap elsewhere closes it */
      Color.black.opacity(clearMenus ? 0.01 : 0.15)
        .contentShape(Rectangle())
        .onTapGesture { menu = nil }
        .accessibilityLabel(T("Cancel"))
        .accessibilityAddTraits(.isButton)
      ViewThatFits(in: .vertical) {
        rows(of: which)
        ScrollView { rows(of: which) }
      }
      .frame(width: width)
      .background(menuGround, in: RoundedRectangle(cornerRadius: 14))
      .overlay(RoundedRectangle(cornerRadius: 14)
        .stroke(Color(white: 1, opacity: 0.2)))
      .clipShape(RoundedRectangle(cornerRadius: 14))
      .shadow(color: .black.opacity(0.6), radius: 14, y: 6)
      .padding(.top, 48)
      .padding(.bottom, 8)
      .padding(.leading, max(8, min(left, window.width - width - 8)))
    }
    .accessibilityAddTraits(.isModal)
  }

  @ViewBuilder private func rows(of which: OpenMenu) -> some View {
    switch which {
    case .files:
      VStack(spacing: 0) {
        MenuRow(T("Open a file"), icon: "folder") {
          menu = nil
          browseFiles()
        }
        if emulator.cartridge {
          MenuRow(T("Remove the cartridge"), icon: "eject") {
            menu = nil
            fuse_ios_eject_cartridge()
          }
        }
        if !emulator.recent.isEmpty {
          MenuLine()
          Text(T("Recent files"))
            .font(.subheadline.weight(.semibold))
            .foregroundColor(.secondary)
            .frame(maxWidth: .infinity, alignment: .leading)
            .padding(.horizontal, 16)
            .padding(.vertical, 8)
          ForEach(emulator.recent) { file in
            MenuRow(file.name, icon: "doc.text") {
              menu = nil
              emulator.open(file)
            }
          }
          MenuLine()
          MenuRow(T("Clear the list"), icon: "trash") {
            menu = nil
            emulator.forgetRecent()
          }
        }
      }
      .padding(.vertical, 6)
    case .machines:
      VStack(spacing: 0) {
        ForEach(emulator.machines) { machine in
          MenuRow(machine.name,
                  icon: machine.id == emulator.machine ? "checkmark" : nil) {
            menu = nil
            emulator.select(machine.id)
          }
        }
      }
      .padding(.vertical, 6)
    case .more:
      MoreRows(choose: { action in
        menu = nil
        action()
      }, save: { emulator.saveSnapshot() }, load: { snapshots = true },
         loadBasic: { browseFiles(basic: true) },
         saveBasic: { emulator.saveBasic() },
         settings: { settings = true }, about: { about = true })
    }
  }
}

private struct MoreRows: View {
  let choose: (@escaping () -> Void) -> Void
  let save, load, loadBasic, saveBasic, settings, about: () -> Void
  @State var tape = false

  var body: some View {
    VStack(spacing: 0) {
      MenuRow(T("Save snapshot"), icon: "camera") { choose(save) }
      MenuRow(T("Load snapshot"), icon: "clock.arrow.circlepath") {
        choose(load)
      }
      MenuLine()
      MenuRow(T("Load BASIC text"), icon: "square.and.arrow.down") {
        choose(loadBasic)
      }
      MenuRow(T("Save BASIC as text"), icon: "square.and.arrow.up") {
        choose(saveBasic)
      }
      MenuLine()
      MenuRow(T("Tape"), icon: "recordingtape",
              end: tape ? "chevron.down" : "chevron.right") { tape.toggle() }
      if tape {
        MenuRow(T("Play / Stop"), inner: true) {
          choose { fuse_ios_tape_toggle() }
        }
        MenuRow(T("Rewind"), inner: true) {
          choose { fuse_ios_tape_rewind() }
        }
      }
      MenuLine()
      MenuRow(T("Reset")) { choose { fuse_ios_reset(0) } }
      MenuRow(T("Hard reset")) { choose { fuse_ios_reset(1) } }
      MenuLine()
      MenuRow(T("Settings…"), icon: "gearshape") { choose(settings) }
      MenuRow(T("About"), icon: "info.circle") { choose(about) }
    }
    .padding(.vertical, 6)
  }
}

private struct MenuLine: View {
  var body: some View {
    Divider().padding(.horizontal, 16).padding(.vertical, 4)
  }
}

/* With the letters of the toolbar */
private struct MenuRow: View {
  let text: String
  let icon, end: String?
  let inner: Bool
  let action: () -> Void

  init(_ text: String, icon: String? = nil, end: String? = nil,
       inner: Bool = false, action: @escaping () -> Void) {
    self.text = text
    self.icon = icon
    self.end = end
    self.inner = inner
    self.action = action
  }

  var body: some View {
    Button(action: action) {
      HStack(spacing: 12) {
        ZStack {
          if let icon = icon { Image(systemName: icon) }
        }
        .frame(width: 26)
        Text(text)
          .lineLimit(1)
          .truncationMode(.middle)
          .padding(.leading, inner ? 20 : 0)
        Spacer(minLength: 0)
        if let end = end { Image(systemName: end).font(.footnote.bold()) }
      }
      .font(.body)
      .foregroundColor(.white)
      .padding(.horizontal, 16)
      .frame(minHeight: 44)
      .contentShape(Rectangle())
    }
    .buttonStyle(MenuRowStyle())
    .accessibilityAddTraits(icon == "checkmark" ? .isSelected : [])
  }
}

private struct MenuRowStyle: ButtonStyle {
  func makeBody(configuration: Configuration) -> some View {
    configuration.label
      .background(Color(white: 1, opacity: configuration.isPressed ? 0.15 : 0))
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
      .navigationBarTitleDisplayMode(.inline)
      .toolbar {
        ToolbarItem(placement: .principal) {
          Text(T("About")).font(.title2.bold())
        }
        ToolbarItem(placement: .confirmationAction) {
          Button(T("OK")) { dismiss() }
        }
      }
    }
  }
}
