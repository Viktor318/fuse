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
  @AppStorage("keyStrength") private var strength = KeyStrength.medium
  @AppStorage("fullScreen") private var fullScreen = false
  @State private var opening = false
  @State private var about = false

  /* joystick_type_t in fuse-joystick.h */
  private let joysticks: [(Int, String)] = [
    (2, "Kempston"), (1, "Cursor"), (3, "Sinclair 1"), (4, "Sinclair 2"),
    (0, "None"),
  ]

  var body: some View {
    GeometryReader { window in
      let landscape = window.size.width > window.size.height
      let over = overPicture && landscape
      let keyboardHeight = min(window.size.width * 0.32,
                               window.size.height * 0.42)

      VStack(spacing: 0) {
        if !fullScreen { bar(over: over) }
        ZStack {
          ScreenView(smooth: smooth)
            .ignoresSafeArea(edges: fullScreen ? .all : [])
          /* On the picture: the keyboard at the top or at the bottom, and
             the joystick where the keyboard isn't */
          VStack(spacing: 0) {
            if over && showKeyboard && keyboardOnTop {
              KeyboardView(over: strength).frame(height: keyboardHeight)
            }
            if showJoystick { JoystickView() } else { Spacer(minLength: 0) }
            if over && showKeyboard && !keyboardOnTop {
              KeyboardView(over: strength).frame(height: keyboardHeight)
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
              fullScreenButtons(over: over)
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
    .sheet(isPresented: $about) { AboutView() }
  }

  private var keyboardButton: some View {
    Toggle(isOn: $showKeyboard) {
      Image(systemName: "keyboard")
    }
    .toggleStyle(.button)
    .accessibilityLabel(T("Keyboard"))
  }

  private var moveButton: some View {
    Button { keyboardOnTop.toggle() } label: {
      Image(systemName: keyboardOnTop ? "arrow.down.to.line"
                                      : "arrow.up.to.line")
    }
    .accessibilityLabel(T(keyboardOnTop ? "Keyboard to the bottom"
                                        : "Keyboard to the top"))
  }

  private func fullScreenButtons(over: Bool) -> some View {
    HStack(spacing: 22) {
      Button { fullScreen = false } label: {
        Image(systemName: "arrow.down.right.and.arrow.up.left")
      }
      .accessibilityLabel(T("Leave full screen"))
      keyboardButton
      if over && showKeyboard { moveButton }
    }
    .padding(.horizontal, 14)
    .padding(.vertical, 4)
    .tint(.white)
    .background(.black.opacity(0.35), in: Capsule())
    .opacity(0.7)
  }

  private func bar(over: Bool) -> some View {
    HStack(spacing: 22) {
      Button { opening = true } label: {
        Label(T("Open"), systemImage: "folder")
      }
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
      }

      Spacer()

      Button { emulator.togglePause() } label: {
        Image(systemName: emulator.paused ? "play.fill" : "pause.fill")
      }
      .accessibilityLabel(T(emulator.paused ? "Continue" : "Pause"))
      Toggle(isOn: $showJoystick) {
        Image(systemName: "gamecontroller")
      }
      .toggleStyle(.button)
      .accessibilityLabel(T("Joystick"))
      keyboardButton
      if over && showKeyboard { moveButton }
      Button { fullScreen = true } label: {
        Image(systemName: "arrow.up.left.and.arrow.down.right")
      }
      .accessibilityLabel(T("Full screen"))
      more
    }
    .padding(.horizontal, 16)
    .padding(.vertical, 6)
    .tint(.white)
    .background(Color(white: 0.15))
  }

  private var more: some View {
    Menu {
      Button { emulator.saveSnapshot() } label: {
        Label(T("Save snapshot"), systemImage: "camera")
      }
      Menu(T("Tape")) {
        Button(T("Play / Stop")) { fuse_ios_tape_toggle() }
        Button(T("Rewind")) { fuse_ios_tape_rewind() }
      }
      Picker(T("Joystick type"),
             selection: Binding(get: { emulator.joystickType },
                                set: { emulator.joystickType = $0 })) {
        ForEach(joysticks, id: \.0) { Text(T($0.1)).tag($0.0) }
      }
      .pickerStyle(.menu)
      Toggle(T("Smooth picture"), isOn: $smooth)
      Toggle(T("Keyboard over the picture (landscape)"), isOn: $overPicture)
      Picker(T("Strength of the keys"), selection: $strength) {
        ForEach(KeyStrength.allCases, id: \.self) { Text(T($0.name)).tag($0) }
      }
      .pickerStyle(.menu)
      Divider()
      Button(T("Reset")) { fuse_ios_reset(0) }
      Button(T("Hard reset")) { fuse_ios_reset(1) }
      Divider()
      Button(T("About")) { about = true }
    } label: {
      Image(systemName: "ellipsis.circle")
    }
    .accessibilityLabel(T("More"))
  }
}

struct AboutView: View {
  @Environment(\.dismiss) private var dismiss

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
          Text("Fuse – the Free Unix Spectrum Emulator").font(.headline)
          Text(T("Hungarian edition for the iPad, test version"))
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
