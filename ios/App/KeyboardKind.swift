/* KeyboardKind.swift: Which keyboard is on the screen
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

import CoreGraphics

enum KeyboardKind: String, CaseIterable, Identifiable {
  case spectrum48 = "48", spectrum128 = "128"
  case plus2 = "plus2", plus3 = "plus3"

  var id: String { rawValue }
  var name: String {
    switch self {
    case .spectrum48: return "Spectrum 48K"
    case .spectrum128: return "Spectrum 128K"
    case .plus2: return "Spectrum +2"
    case .plus3: return "Spectrum +2A / +3"
    }
  }

  /* Four rows with texts around the keys, or five */
  var isOld: Bool { self == .spectrum48 }

  /* The height that goes with a width of 1024. In landscape the picture
     would have to be smaller with a higher one. */
  static let height: CGFloat = 421
  func height(landscape: Bool) -> CGFloat {
    isOld || landscape ? KeyboardKind.height : 460
  }

  /* That of the machine, if there is one */
  private init?(machine: String) {
    switch machine {
    case "16", "48", "48_ntsc": self = .spectrum48
    case "128": self = .spectrum128
    case "plus2": self = .plus2
    case "plus2a", "plus3", "plus3e": self = .plus3
    default: return nil
    }
  }

  /* chosen: empty if it goes with the machine; other: for the machines
     without a keyboard of their own here */
  init(chosen: String, other: String, machine: String) {
    self = KeyboardKind(rawValue: chosen) ?? KeyboardKind(machine: machine) ??
           KeyboardKind(rawValue: other) ?? .spectrum48
  }
}
