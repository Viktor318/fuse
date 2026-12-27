/* KeyFeedback.swift: The click and the vibration of the keys on the screen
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
import CoreHaptics
import UIKit

final class KeyFeedback {
  static let shared = KeyFeedback()

  /* iPhones have it, iPads don't */
  static let canVibrate =
    CHHapticEngine.capabilitiesForHardware().supportsHaptics

  /* More than one, for keys pressed quickly one after the other */
  private var players: [AVAudioPlayer] = []
  private var next = 0
  private let vibrator = UIImpactFeedbackGenerator(style: .medium)

  func press() {
    if Settings.bool(.click) { click() }
    if Settings.bool(.vibration) { vibrate() }
  }

  func click() {
    if players.isEmpty {
      let sound = KeyFeedback.sound()
      players = (0..<4).compactMap { _ in try? AVAudioPlayer(data: sound) }
      players.forEach { $0.prepareToPlay() }
    }
    guard !players.isEmpty else { return }
    let player = players[next]
    next = (next + 1) % players.count
    player.volume = Float(Settings.double(.clickVolume))
    player.currentTime = 0
    player.play()
  }

  func vibrate() {
    guard KeyFeedback.canVibrate else { return }
    vibrator.impactOccurred(
      intensity: CGFloat(max(0.05, Settings.double(.vibrationStrength))))
    vibrator.prepare()
  }

  /* A short tap as a WAV file: a decaying 1800 Hz tone and some noise */
  private static func sound() -> Data {
    let rate = 44100, count = rate * 12 / 1000
    var data = Data()
    func add<T: FixedWidthInteger>(_ value: T) {
      withUnsafeBytes(of: value.littleEndian) { data.append(contentsOf: $0) }
    }
    data.append(contentsOf: Array("RIFF".utf8))
    add(UInt32(36 + count * 2))
    data.append(contentsOf: Array("WAVEfmt ".utf8))
    add(UInt32(16)); add(UInt16(1)); add(UInt16(1))
    add(UInt32(rate)); add(UInt32(rate * 2)); add(UInt16(2)); add(UInt16(16))
    data.append(contentsOf: Array("data".utf8))
    add(UInt32(count * 2))
    var noise: UInt32 = 12345
    for i in 0..<count {
      noise = noise &* 1103515245 &+ 12345
      let time = Double(i) / Double(rate)
      let hiss = Double((noise >> 16) & 0x7fff) / 16384.0 - 1.0
      let tone = sin(2.0 * Double.pi * 1800.0 * time)
      let level = exp(-time * 450.0) * (0.7 * tone + 0.3 * hiss)
      add(Int16(level * 26000.0))
    }
    return data
  }
}
