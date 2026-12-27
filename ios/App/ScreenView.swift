/* ScreenView.swift: The picture, and the keys of a real keyboard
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
import UIKit

struct ScreenView: UIViewRepresentable {
  @EnvironmentObject var emulator: Emulator
  let smooth: Bool
  /* How much of the border is shown: 0 all of it, 1 a narrow part, 2 none */
  let border: Int
  /* Each pixel of the Spectrum the same whole number of pixels */
  let sharp: Bool

  func makeUIView(context: Context) -> ScreenUIView {
    let view = ScreenUIView()
    emulator.screen = view
    return view
  }

  func updateUIView(_ view: ScreenUIView, context: Context) {
    view.picture.magnificationFilter = smooth ? .linear : .nearest
    /* Of the 320 x 240 picture the screen itself is 256 x 192; all three
       have the same shape */
    let part: CGFloat = border == 2 ? 0.8 : border == 1 ? 0.9 : 1
    if view.part != part || view.sharp != sharp {
      view.part = part
      view.sharp = sharp
      view.setNeedsLayout()
    }
    view.picture.contentsRect = CGRect(x: (1 - part) / 2, y: (1 - part) / 2,
                                       width: part, height: part)
  }
}

final class ScreenUIView: UIView {
  let picture = CALayer()
  /* The part of the width and of the height that is shown */
  var part: CGFloat = 1
  var sharp = true
  /* The Timex machines have a picture of 640 x 480 */
  private var imageWidth = 320
  /* What each held key of the real keyboard was sent as */
  private var held: [UIKeyboardHIDUsage: [Int32]] = [:]

  override init(frame: CGRect) {
    super.init(frame: frame)
    backgroundColor = .black
    picture.contentsGravity = .resize
    picture.magnificationFilter = .nearest
    picture.actions = ["contents": NSNull(), "bounds": NSNull(),
                       "position": NSNull(), "contentsRect": NSNull()]
    layer.addSublayer(picture)
  }

  required init?(coder: NSCoder) { fatalError() }

  override func layoutSubviews() {
    super.layoutSubviews()
    let screen = window?.screen.scale ?? traitCollection.displayScale
    var height = min(bounds.width * 3 / 4, bounds.height)
    if sharp && screen > 0 {
      let lines = CGFloat(imageWidth) * 3 / 4 * part
      let times = (height * screen / lines + 0.001).rounded(.down)
      /* Too small for even one: it has to be reduced */
      if times >= 1 { height = times * lines / screen }
    }
    let width = height * 4 / 3

    /* On whole pixels of the iPad, wherever this view is in the window */
    let place = convert(CGPoint.zero, to: nil)
    func whole(_ middle: CGFloat, _ size: CGFloat, _ start: CGFloat)
      -> CGFloat {
      guard screen > 0 else { return middle - size / 2 }
      return ((middle - size / 2 + start) * screen).rounded() / screen - start
    }
    picture.frame = CGRect(x: whole(bounds.midX, width, place.x),
                           y: whole(bounds.midY, height, place.y),
                           width: width, height: height)
  }

  func show(_ pixels: [UInt32], width: Int, height: Int) {
    if width != imageWidth {
      imageWidth = width
      setNeedsLayout()
    }
    let data = pixels.withUnsafeBytes {
      Data(bytes: $0.baseAddress!, count: width * height * 4)
    }
    guard let provider = CGDataProvider(data: data as CFData) else { return }
    picture.contents = CGImage(
      width: width, height: height, bitsPerComponent: 8, bitsPerPixel: 32,
      bytesPerRow: width * 4, space: CGColorSpaceCreateDeviceRGB(),
      bitmapInfo: CGBitmapInfo(rawValue:
        CGImageAlphaInfo.noneSkipFirst.rawValue |
        CGBitmapInfo.byteOrder32Little.rawValue),
      provider: provider, decode: nil, shouldInterpolate: false,
      intent: .defaultIntent)
  }

  // MARK: Real keyboard

  override var canBecomeFirstResponder: Bool { true }

  override func didMoveToWindow() {
    super.didMoveToWindow()
    if window != nil { becomeFirstResponder() }
  }

  override func touchesBegan(_ touches: Set<UITouch>, with event: UIEvent?) {
    /* A dialog may have taken the keyboard away */
    becomeFirstResponder()
  }

  private static let special: [UIKeyboardHIDUsage: Int32] = [
    .keyboardReturnOrEnter: 0x0d, .keypadEnter: 0x0d,
    .keyboardEscape: 0x1b, .keyboardDeleteOrBackspace: 0x7f,
    .keyboardTab: 0x09, .keyboardSpacebar: 0x20,
    .keyboardUpArrow: 0x100, .keyboardDownArrow: 0x101,
    .keyboardLeftArrow: 0x102, .keyboardRightArrow: 0x103,
    .keyboardCapsLock: 0x10a,
    .keyboardLeftShift: 0x1000, .keyboardRightShift: 0x1001,
    .keyboardLeftControl: 0x1002, .keyboardRightControl: 0x1003,
    .keyboardLeftAlt: 0x1004, .keyboardRightAlt: 0x1005,
  ]

  /* The characters typed with Symbol Shift, by the key they are on. The
     layout of the keyboard (Hungarian, English...) decides the character. */
  private static let symbols: [Character: Character] = [
    "!": "1", "@": "2", "#": "3", "$": "4", "%": "5", "&": "6", "'": "7",
    "(": "8", ")": "9", "_": "0", "<": "r", ">": "t", ";": "o", "\"": "p",
    "^": "h", "-": "j", "+": "k", "=": "l", ":": "z", "£": "x", "?": "c",
    "/": "v", "*": "b", ",": "n", ".": "m",
  ]

  private static let shifts: Set<UIKeyboardHIDUsage> =
    [.keyboardLeftShift, .keyboardRightShift]

  override func pressesBegan(_ presses: Set<UIPress>,
                             with event: UIPressesEvent?) {
    var others = Set<UIPress>()
    for press in presses {
      guard let key = press.key,
            !key.modifierFlags.contains(.command) else {
        others.insert(press)
        continue
      }
      if held[key.keyCode] != nil { continue }

      if let code = ScreenUIView.special[key.keyCode] {
        fuse_ios_key(code, 1)
        held[key.keyCode] = [code]
      } else if let character = key.characters.first,
                let base = ScreenUIView.symbols[character] {
        /* Shift was only for the character, not Caps Shift */
        for shift in ScreenUIView.shifts where held[shift] != nil {
          fuse_ios_key(ScreenUIView.special[shift]!, 0)
        }
        let code = Int32(base.asciiValue!)
        fuse_ios_spectrum_key(SpectrumKey.symbol, 1)
        fuse_ios_spectrum_key(code, 1)
        held[key.keyCode] = [-code]
      } else if let character =
                  key.charactersIgnoringModifiers.lowercased().first,
                character.isASCII, character.isLetter || character.isNumber {
        let code = Int32(character.asciiValue!)
        fuse_ios_spectrum_key(code, 1)
        held[key.keyCode] = [code, 0]
      } else {
        others.insert(press)
      }
    }
    if !others.isEmpty { super.pressesBegan(others, with: event) }
  }

  override func pressesEnded(_ presses: Set<UIPress>,
                             with event: UIPressesEvent?) {
    var others = Set<UIPress>()
    for press in presses {
      guard let key = press.key,
            let sent = held.removeValue(forKey: key.keyCode) else {
        others.insert(press)
        continue
      }
      if sent[0] < 0 {			// a character with Symbol Shift
        fuse_ios_spectrum_key(-sent[0], 0)
        fuse_ios_spectrum_key(SpectrumKey.symbol, 0)
      } else if sent.count == 2 {	// a letter or a number
        fuse_ios_spectrum_key(sent[0], 0)
      } else {
        fuse_ios_key(sent[0], 0)
      }
    }
    if !others.isEmpty { super.pressesEnded(others, with: event) }
  }

  override func pressesCancelled(_ presses: Set<UIPress>,
                                 with event: UIPressesEvent?) {
    pressesEnded(presses, with: event)
  }

  override func resignFirstResponder() -> Bool {
    if !held.isEmpty {
      held = [:]
      fuse_ios_release_all()
    }
    return super.resignFirstResponder()
  }
}
