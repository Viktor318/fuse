/* SettingsView.swift: The settings, one page for each subject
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

private enum Page: Int, CaseIterable, Identifiable {
  case general, picture, sound, keyboard, joystick, machine, tape

  var id: Int { rawValue }
  var name: String {
    switch self {
    case .general: return T("General")
    case .picture: return T("Picture")
    case .sound: return T("Sound")
    case .keyboard: return T("Keyboard")
    case .joystick: return T("Joystick")
    case .machine: return T("Machine")
    case .tape: return T("Tape")
    }
  }
  var symbol: String {
    switch self {
    case .general: return "gearshape"
    case .picture: return "tv"
    case .sound: return "speaker.wave.2"
    case .keyboard: return "keyboard"
    case .joystick: return "gamecontroller"
    case .machine: return "cpu"
    case .tape: return "recordingtape"
    }
  }
}

/* Every change is valid at once. The subjects are on the left; in a narrow
   window they are a list, and a page opens from it. */
struct SettingsView: View {
  @EnvironmentObject private var emulator: Emulator
  @Environment(\.dismiss) private var dismiss
  @AppStorage("settingsPage") private var page = 0

  private var selected: Page { Page(rawValue: page) ?? .general }

  var body: some View {
    GeometryReader { window in
      if window.size.width >= 500 {
        VStack(spacing: 0) {
          ZStack {
            Text(T("Settings")).font(.headline)
            HStack {
              Spacer()
              Button(T("Done")) { dismiss() }
                .frame(minWidth: 44, minHeight: 44)
            }
          }
          .padding(.horizontal, 20)
          .padding(.vertical, 6)
          HStack(spacing: 0) {
            sidebar.frame(width: 180)
            Divider()
            PageView(page: selected)
          }
        }
        .background(Color(.systemGroupedBackground))
        .onAppear { settle(selected) }
        .onChange(of: page) { settle(selected) }
      } else {
        NavigationStack {
          List(Page.allCases) { page in
            NavigationLink {
              PageView(page: page)
                .navigationTitle(page.name)
                .onAppear { settle(page) }
            } label: {
              Label(page.name, systemImage: page.symbol)
                .frame(minHeight: 32)
            }
          }
          .navigationTitle(T("Settings"))
          .navigationBarTitleDisplayMode(.inline)
          .toolbar { Button(T("Done")) { dismiss() } }
        }
        .onAppear { settle(.general) }
      }
    }
  }

  /* The machine waits, except where its sound is to be heard */
  private func settle(_ page: Page) { emulator.wait(page != .sound) }

  private var sidebar: some View {
    ScrollView {
      VStack(spacing: 2) {
        ForEach(Page.allCases) { item in
          Button { page = item.rawValue } label: {
            HStack(spacing: 10) {
              Image(systemName: item.symbol).frame(width: 28)
              Text(item.name).lineLimit(1).minimumScaleFactor(0.8)
              Spacer(minLength: 0)
            }
            .padding(.horizontal, 10)
            .frame(minHeight: 44)
            .background(item == selected ? Color.accentColor.opacity(0.3)
                                         : Color.clear,
                        in: RoundedRectangle(cornerRadius: 9))
            .contentShape(Rectangle())
          }
          .buttonStyle(.plain)
          .accessibilityAddTraits(item == selected ? .isSelected : [])
        }
      }
      .padding(10)
    }
  }
}

private struct PageView: View {
  let page: Page

  var body: some View {
    Form {
      switch page {
      case .general: GeneralPage()
      case .picture: PicturePage()
      case .sound: SoundPage()
      case .keyboard: KeyboardPage()
      case .joystick: JoystickPage()
      case .machine: MachinePage()
      case .tape: TapePage()
      }
    }
  }
}

/* The name above, the slider below it: long names fit too */
private struct SliderRow: View {
  let name: String
  @Binding var value: Double
  var range: ClosedRange<Double> = 0...1
  /* 1 is 100%, whatever the range is; else 100% is the end of the range */
  var literal = false
  /* When it is let go */
  var ended: () -> Void = {}

  private var share: Int {
    if literal {
      let shown = min(range.upperBound, max(range.lowerBound, value))
      return Int((shown * 100).rounded())
    }
    return Int(((value - range.lowerBound) /
                (range.upperBound - range.lowerBound) * 100).rounded())
  }

  var body: some View {
    VStack(alignment: .leading, spacing: 4) {
      HStack {
        Text(T(name))
        Spacer()
        Text("\(share)%").foregroundColor(.secondary).monospacedDigit()
      }
      /* Steps of 5% make 100% easy to find */
      Slider(value: Binding(
        get: { value },
        set: { value = literal ? ($0 * 20).rounded() / 20 : $0 }
      ), in: range) { moving in
        if !moving { ended() }
      }
      .accessibilityLabel(T(name))
    }
    .padding(.vertical, 2)
  }
}

private struct GeneralPage: View {
  @AppStorage("resume") private var resume = true
  @AppStorage("stayAwake") private var stayAwake = true
  @AppStorage("clearMenus") private var clearMenus = true
  @State private var asking = false

  var body: some View {
    Section {
      Toggle(T("Continue where I left off"), isOn: $resume)
      Toggle(T("Keep the screen on"), isOn: $stayAwake)
      Toggle(T("Translucent menus"), isOn: $clearMenus)
    }
    Section {
      Button(T("Restore the defaults"), role: .destructive) { asking = true }
        .alert(T("Restore the defaults?"), isPresented: $asking) {
          Button(T("Restore the defaults"), role: .destructive) {
            Settings.restoreDefaults()
          }
          Button(T("Cancel"), role: .cancel) {}
        }
    }
  }
}

private struct PicturePage: View {
  @AppStorage("smooth") private var smooth = false
  @AppStorage("border") private var border = 0
  @AppStorage("sharp") private var sharp = true

  var body: some View {
    Section {
      Picker(T("Size of the border"), selection: $border) {
        Text(T("Whole")).tag(0)
        Text(T("Narrow")).tag(1)
        Text(T("None")).tag(2)
      }
    }
    Section {
      Toggle(T("Sharp pixels"), isOn: $sharp)
      Toggle(T("Smooth picture"), isOn: $smooth)
    } footer: {
      Text(T("With sharp pixels every pixel has the same size, so the letters are even; the picture may be a little smaller than the space for it."))
    }
  }
}

private struct SoundPage: View {
  @AppStorage("speakerVolume") private var speaker = 50.0
  @AppStorage("ayVolume") private var ay = 50.0
  @AppStorage("ayStereo") private var stereo = 1

  var body: some View {
    SliderRow(name: "Volume of the speaker", value: $speaker, range: 0...100)
      .onChange(of: speaker) { Settings.apply(.speakerVolume) }
    SliderRow(name: "Volume of the AY", value: $ay, range: 0...100)
      .onChange(of: ay) { Settings.apply(.ayVolume) }
    Picker(T("AY stereo"), selection: $stereo) {
      Text("ABC").tag(1)
      Text("ACB").tag(2)
      Text(T("Mono")).tag(0)
    }
    .onChange(of: stereo) { Settings.apply(.ayStereo) }
  }
}

private struct KeyboardPage: View {
  @AppStorage("keyboard") private var keyboard = ""
  @AppStorage("defaultKeyboard") private var defaultKeyboard = "48"
  @AppStorage("keyOpacity") private var strength = 0.4
  @AppStorage("stickyShift") private var stickyShift = false
  @AppStorage("lockShift") private var lockShift = false
  @AppStorage("click") private var click = false
  @AppStorage("clickVolume") private var clickVolume = 0.5
  @AppStorage("vibration") private var vibration = false
  @AppStorage("vibrationStrength") private var vibrationStrength = 0.5

  var body: some View {
    Section {
      Picker(T("Current keyboard"), selection: $keyboard) {
        Text(T("Automatic")).tag("")
        ForEach(KeyboardKind.allCases) { Text($0.name).tag($0.rawValue) }
      }
      Picker(T("Default keyboard"), selection: $defaultKeyboard) {
        ForEach(KeyboardKind.allCases) { Text($0.name).tag($0.rawValue) }
      }
      .disabled(!keyboard.isEmpty)
    } footer: {
      Text(T("Automatic: the keyboard of the machine. If there is none for it, the default one is shown."))
    }
    Section {
      SliderRow(name: "Strength of the keys on the picture", value: $strength,
                range: Settings.strengths, literal: true)
    }
    Section {
      Toggle(T("Sticky SHIFT keys"), isOn: $stickyShift)
      if stickyShift {
        Picker(T("Sticky SHIFT keys"), selection: $lockShift) {
          Text(T("Until the next key")).tag(false)
          Text(T("Continuously")).tag(true)
        }
        .pickerStyle(.inline)
        .labelsHidden()
      }
    } footer: {
      Text(!stickyShift
        ? T("CAPS SHIFT and SYMBOL SHIFT have to be held, as on the Spectrum.")
        : lockShift
        ? T("After a tap the SHIFT key stays down until it is tapped again.")
        : T("After a tap the SHIFT key stays down until the next key."))
    }
    Section {
      Toggle(T("Click when a key is pressed"), isOn: $click)
      if click {
        SliderRow(name: "Volume of the click", value: $clickVolume) {
          KeyFeedback.shared.click()
        }
      }
    }
    if KeyFeedback.canVibrate {
      Section {
        Toggle(T("Vibration when a key is pressed"), isOn: $vibration)
        if vibration {
          SliderRow(name: "Strength of the vibration",
                    value: $vibrationStrength) {
            KeyFeedback.shared.vibrate()
          }
        }
      }
    }
  }
}

private struct JoystickPage: View {
  @AppStorage("joystick") private var type = 2
  @AppStorage("joystickScale") private var size = 1.0
  @AppStorage("joystickStrength") private var strength = 0.5

  var body: some View {
    /* joystick_type_t in fuse-joystick.h */
    Picker(T("Type"), selection: $type) {
      Text("Kempston").tag(2)
      Text(T("Cursor")).tag(1)
      Text("Sinclair 1").tag(3)
      Text("Sinclair 2").tag(4)
      Text(T("None")).tag(0)
    }
    .onChange(of: type) { fuse_ios_set_joystick_type(Int32(type)) }
    SliderRow(name: "Size on the screen", value: $size, range: 0.5...1.5,
              literal: true)
    SliderRow(name: "Strength on the screen", value: $strength,
              range: Settings.strengths, literal: true)
  }
}

private struct MachinePage: View {
  @EnvironmentObject private var emulator: Emulator
  @AppStorage("startMachine") private var first = ""
  @AppStorage("speed") private var speed = 100

  var body: some View {
    Section {
      Picker(T("At the start"), selection: $first) {
        Text(T("The last one used")).tag("")
        ForEach(emulator.machines) { Text($0.name).tag($0.id) }
      }
    } footer: {
      Text(T("A saved session starts with its own machine."))
    }
    Section {
      Picker(T("Speed"), selection: $speed) {
        ForEach([50, 100, 200, 400, 1000], id: \.self) {
          Text(verbatim: "\($0)%").tag($0)
        }
      }
      .onChange(of: speed) { Settings.apply(.speed) }
    }
  }
}

private struct TapePage: View {
  @AppStorage("autoLoad") private var autoLoad = true
  @AppStorage("fastLoad") private var fastLoad = true
  @AppStorage("loadingSound") private var loadingSound = true

  var body: some View {
    Toggle(T("Automatic loading"), isOn: $autoLoad)
      .onChange(of: autoLoad) { Settings.apply(.autoLoad) }
    Toggle(T("Fast loading"), isOn: $fastLoad)
      .onChange(of: fastLoad) { Settings.apply(.fastLoad) }
    Toggle(T("Sound of loading"), isOn: $loadingSound)
      .onChange(of: loadingSound) { Settings.apply(.loadingSound) }
  }
}
