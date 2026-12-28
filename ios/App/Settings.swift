/* Settings.swift: The settings, their defaults, and those of the engine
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

import Foundation

/* The views use the same names with @AppStorage */
enum Setting: String {
  case resume, stayAwake, clearMenus, smooth, border, sharp
  case speakerVolume, ayVolume, ayStereo
  case keyboard, defaultKeyboard, keyOpacity, stickyShift, lockShift
  case click, clickVolume, vibration, vibrationStrength
  case joystick, joystickScale, joystickStrength
  case startMachine, speed
  case autoLoad, fastLoad, loadingSound
}

enum Settings {
  private static let defaults: [Setting: Any] = [
    .resume: true, .stayAwake: true, .clearMenus: true,
    .smooth: false, .border: 0, .sharp: true,
    .speakerVolume: 50.0, .ayVolume: 50.0, .ayStereo: 1,
    .keyboard: "", .defaultKeyboard: "48",
    .keyOpacity: 0.4, .stickyShift: false, .lockShift: false,
    .click: false, .clickVolume: 0.5,
    .vibration: false, .vibrationStrength: 0.5,
    .joystick: 2, .joystickScale: 1.0, .joystickStrength: 0.5,
    .startMachine: "", .speed: 100,
    .autoLoad: true, .fastLoad: true, .loadingSound: true,
  ]

  /* How strong the keys and the joystick are on the picture: they can't be
     made invisible, so it doesn't start from 0 */
  static let strengths: ClosedRange<Double> = 0.1...1

  private static let store = UserDefaults.standard

  /* Before the first use of the functions below */
  static func register() {
    store.register(defaults: Dictionary(
      uniqueKeysWithValues: defaults.map { ($0.key.rawValue, $0.value) }))
  }

  static func bool(_ setting: Setting) -> Bool {
    store.bool(forKey: setting.rawValue)
  }
  static func double(_ setting: Setting) -> Double {
    store.double(forKey: setting.rawValue)
  }
  static func integer(_ setting: Setting) -> Int {
    store.integer(forKey: setting.rawValue)
  }
  static func string(_ setting: Setting) -> String {
    store.string(forKey: setting.rawValue) ?? ""
  }

  static func restoreDefaults() {
    for setting in defaults.keys {
      store.removeObject(forKey: setting.rawValue)
    }
    applyAll()
    fuse_ios_set_joystick_type(Int32(integer(.joystick)))
  }

  /* Tells the engine the present value, if the setting is one of its own */
  static func apply(_ setting: Setting) {
    func send(_ option: fuse_ios_option, _ value: Int) {
      fuse_ios_set_option(Int32(option.rawValue), Int32(value))
    }
    switch setting {
    case .speakerVolume:
      send(FUSE_IOS_OPTION_SPEAKER_VOLUME, Int(double(setting).rounded()))
    case .ayVolume:
      send(FUSE_IOS_OPTION_AY_VOLUME, Int(double(setting).rounded()))
    case .ayStereo: send(FUSE_IOS_OPTION_AY_STEREO, integer(setting))
    case .speed: send(FUSE_IOS_OPTION_SPEED, integer(setting))
    case .autoLoad: send(FUSE_IOS_OPTION_AUTO_LOAD, bool(setting) ? 1 : 0)
    case .fastLoad: send(FUSE_IOS_OPTION_FAST_LOAD, bool(setting) ? 1 : 0)
    case .loadingSound:
      send(FUSE_IOS_OPTION_LOADING_SOUND, bool(setting) ? 1 : 0)
    default: break
    }
  }

  static func applyAll() {
    for setting in defaults.keys { apply(setting) }
  }
}
