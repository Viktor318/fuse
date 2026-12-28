/* LaterKeys.swift: How the keys of the 128K, +2 and +3 look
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

import UIKit

/* A colour that can be made lighter or translucent */
struct Tone {
  var red, green, blue: CGFloat
  var alpha: CGFloat = 1

  init(_ rgb: UInt32, _ alpha: CGFloat = 1) {
    red = CGFloat(rgb >> 16 & 0xff) / 255
    green = CGFloat(rgb >> 8 & 0xff) / 255
    blue = CGFloat(rgb & 0xff) / 255
    self.alpha = alpha
  }

  func lighter(_ part: CGFloat) -> Tone {
    var tone = self
    tone.red += (1 - red) * part
    tone.green += (1 - green) * part
    tone.blue += (1 - blue) * part
    return tone
  }
  func times(_ strength: CGFloat) -> Tone {
    var tone = self
    tone.alpha *= strength
    return tone
  }
  var color: UIColor {
    UIColor(red: red, green: green, blue: blue, alpha: alpha)
  }
}

/* A gradient: the place of each colour, from 0 to 1 */
typealias Tones = [(place: CGFloat, tone: Tone)]

/* The colours of a keyboard. base: the plate of the 128K, the sides of the
   +2 and +3 keys; top: where the finger goes, from the top to the bottom on
   the 128K, from the left to the right on the others */
private struct Look {
  let base, line: Tone
  var front: Tones = []
  let top, rim: Tones

  static func of(_ kind: KeyboardKind) -> Look {
    switch kind {
    case .plus2:
      return Look(base: Tone(0x2c302f), line: Tone(0x454a49),
                  front: [(0, Tone(0x252928)), (1, Tone(0x363b3a))],
                  top: [(0, Tone(0x686d6d)), (0.22, Tone(0x5e6363)),
                        (0.62, Tone(0x767b7c)), (1, Tone(0x6a6f6f))],
                  rim: [(0, Tone(0x9ba1a1, 0.75)), (1, Tone(0x9ba1a1, 0.75))])
    case .plus3:
      return Look(base: Tone(0x0b0c0d), line: Tone(0x232426),
                  front: [(0, Tone(0x060707)), (1, Tone(0x131416))],
                  top: [(0, Tone(0x202123)), (0.22, Tone(0x191a1c)),
                        (0.62, Tone(0x2f3033)), (1, Tone(0x232426))],
                  rim: [(0, Tone(0x6c6e71, 0.75)), (1, Tone(0x6c6e71, 0.75))])
    default:
      return Look(base: Tone(0x141517), line: Tone(0x2b2d31),
                  top: [(0, Tone(0x0a0b0c)), (0.45, Tone(0x131416)),
                        (1, Tone(0x2b2e33))],
                  rim: [(0, Tone(0x7a7f87)), (0.3, Tone(0x7a7f87, 0.45)),
                        (1, Tone(0x7a7f87, 0.8))])
    }
  }
}

/* Fills the path with a gradient, or, with line, only its outline of that
   width */
func paint(_ path: UIBezierPath, _ tones: Tones, _ start: CGPoint,
           _ end: CGPoint, line: CGFloat? = nil) {
  guard let context = UIGraphicsGetCurrentContext(),
        let gradient = CGGradient(
          colorsSpace: CGColorSpaceCreateDeviceRGB(),
          colors: tones.map { $0.tone.color.cgColor } as CFArray,
          locations: tones.map { $0.place }) else { return }
  context.saveGState()
  context.addPath(path.cgPath)
  if let line = line {
    context.setLineWidth(line)
    context.replacePathWithStrokedPath()
  }
  context.clip()
  context.drawLinearGradient(
    gradient, start: start, end: end,
    options: [.drawsBeforeStartLocation, .drawsAfterEndLocation])
  context.restoreGState()
}

final class LaterKeys {
  private let is128: Bool
  private let look: Look
  /* The sizes below are for keys of 75.3 x 92 points, those of the largest
     iPad in portrait. up: for the heights; size: for everything else */
  private let up, size: CGFloat

  /* The sizes of the letters: the same in each of these groups, so the
     longest text of the group decides it */
  private var label: CGFloat = 12.9	// 128K: above the key
  private var inner: CGFloat = 13	// 128K: PLOT, STOP
  private var name: CGFloat = 14.2	// TRUE VIDEO, CAPS LOCK
  private var shift: CGFloat = 14.2	// SYMBOL SHIFT
  private var graph: CGFloat = 14.2
  private var extend: CGFloat = 17

  /* The state of the key that is being drawn */
  private var down = false
  private var over: CGFloat?

  init(kind: KeyboardKind, keys: [Key], unit: CGFloat, height: CGFloat) {
    is128 = kind == .spectrum128
    look = Look.of(kind)
    up = height / 92
    size = min(up, unit * 13.6 / 1024)

    let width = unit - (is128 ? 4 : 15) * size
    let letters = keys.filter { !$0.keyword.isEmpty }
    label = fit(12.9, letters.flatMap { [$0.above, $0.below] },
                width - 3 * size)
    inner = fit(13, letters.filter { !$0.isNumber }.map { $0.keyword },
                width - 14 * size)
    let names = keys.filter { $0.width == 1 && $0.main.count > 1 &&
                              $0.main != "GRAPH" && !$0.isShift }
    name = fit(is128 ? 14.2 : 21,
               names.flatMap { lines(of: $0) },
               width - (is128 ? 17 : 8) * size)
    shift = fit(is128 ? 14.2 : 21,
                keys.filter { $0.width == 1 && $0.isShift }
                  .flatMap { lines(of: $0) },
                width - (is128 ? 17 : 8) * size)
    graph = fit(is128 ? 14.2 : 21, ["GRAPH"],
                width - (is128 ? 13 : 8) * size)
    extend = fit(is128 ? 17 : 21, is128 ? ["EXTEND"] : ["EXTEND MODE"],
                 unit * (is128 ? 1.6 : 1.8) - 31 * size)
    if !is128 {
      /* The same on all the narrow keys; where there is room, in landscape,
         also the same as on the wide ones */
      name = min(name, shift, graph)
      shift = name
      /* The top of the slanted H needs more room on the right */
      graph = min(name, fit(21, ["GRAPH"], width - 13 * size))
    }
  }

  // MARK: Texts

  private func font(_ size: CGFloat) -> UIFont {
    if is128 { return UIFont.systemFont(ofSize: size, weight: .bold) }
    /* Narrow and slanted; the font has no slanted version of its own */
    let slant = CGAffineTransform(a: 1, b: 0, c: 0.21, d: 1, tx: 0, ty: 0)
    let narrow = UIFont(name: "HelveticaNeue-CondensedBold", size: size) ??
      UIFont.systemFont(ofSize: size, weight: .bold, width: .condensed)
    return UIFont(descriptor: narrow.fontDescriptor.withMatrix(slant),
                  size: size)
  }

  private func width(of text: String, _ size: CGFloat) -> CGFloat {
    (text as NSString).size(withAttributes: [.font: font(size)]).width
  }

  /* The largest size, up to this one, at which each text is that narrow */
  private func fit(_ most: CGFloat, _ texts: [String], _ room: CGFloat)
    -> CGFloat {
    let most = most * size
    let widest = texts.map { width(of: $0, most) }.max() ?? 0
    return widest > room ? most * room / widest : most
  }

  /* The middle of the capitals is at y */
  private func write(_ text: String, _ x: CGFloat, _ y: CGFloat,
                     _ size: CGFloat, centred: Bool = false,
                     color: UIColor = .white, shadow: Bool = true) {
    let font = self.font(size)
    var attributes: [NSAttributedString.Key: Any] = [
      .font: font, .foregroundColor: color.withAlphaComponent(ink)]
    if over != nil && shadow {
      /* Readable on any colour of the picture */
      let dark = NSShadow()
      dark.shadowColor = UIColor.black
      dark.shadowBlurRadius = 3
      dark.shadowOffset = .zero
      attributes[.shadow] = dark
    }
    let left = centred ? x - width(of: text, size) / 2 : x
    (text as NSString).draw(
      at: CGPoint(x: left, y: y + font.capHeight / 2 - font.ascender),
      withAttributes: attributes)
  }

  /* The texts can be read also when the keys are at their faintest */
  private var ink: CGFloat { 0.7 + (over ?? 1) * 0.3 }

  /* The signs that the font has in another shape; dark: with something dark
     around them over the picture */
  private func lines(_ strokes: [[(CGFloat, CGFloat)]], _ x: CGFloat,
                     _ y: CGFloat, width: CGFloat, closed: Bool = false,
                     dark: Bool = true) {
    let path = UIBezierPath()
    for points in strokes {
      for (index, point) in points.enumerated() {
        let place = CGPoint(x: x + point.0 * size, y: y + point.1 * size)
        if index == 0 {
          path.move(to: place)
        } else {
          path.addLine(to: place)
        }
      }
      if closed { path.close() }
    }
    if over != nil && dark {
      UIColor(white: 0, alpha: 0.6).setStroke()
      path.lineWidth = (width + 2.5) * size
      path.stroke()
    }
    UIColor(white: 1, alpha: ink).setStroke()
    path.lineWidth = width * size
    path.stroke()
  }
  private func line(_ points: [(CGFloat, CGFloat)], _ x: CGFloat,
                    _ y: CGFloat, width: CGFloat, closed: Bool = false,
                    dark: Bool = true) {
    lines([points], x, y, width: width, closed: closed, dark: dark)
  }

  // MARK: Surfaces

  /* Over the picture the keys are as strong as it is set; a pressed one is
     to be seen also when they are faint */
  private func body(_ tone: Tone) -> Tone {
    let strength = over ?? 1
    return (down ? tone.lighter(0.4) : tone)
      .times(down ? max(strength, 0.7) : strength)
  }
  private func edge(_ tone: Tone) -> Tone {
    guard let over = over else { return tone }
    return tone.lighter(0.3).times(0.3 + over * 0.4)
  }

  private func plate(_ path: UIBezierPath) {
    body(look.base).color.setFill()
    path.fill()
    edge(look.line).color.setStroke()
    path.lineWidth = 1
    path.stroke()
  }

  /* The part for the finger, with its light and its rim */
  private func top(_ path: UIBezierPath, _ area: CGRect) {
    let start = CGPoint(x: area.minX, y: area.minY)
    let end = is128 ? CGPoint(x: area.minX, y: area.maxY)
                    : CGPoint(x: area.maxX, y: area.minY)
    paint(path, look.top.map { ($0.place, body($0.tone)) }, start, end)
    paint(path, look.rim.map { ($0.place, edge($0.tone)) }, start, end,
          line: is128 ? 1.5 : 1)
  }

  // MARK: Keys

  /* area: that of the key, with the half of the gaps around it; upper: the
     second part of ENTER, in the row above */
  func draw(_ key: Key, _ area: CGRect, upper: CGRect?, down: Bool,
            over: CGFloat?) {
    self.down = down
    self.over = over
    if is128 { draw128(key, area, upper) } else { drawPlus(key, area, upper) }
  }

  /* 128K: a square plate, and on it the round part for the finger */
  private func draw128(_ key: Key, _ area: CGRect, _ upper: CGRect?) {
    let base = area.insetBy(dx: 2 * size, dy: 2 * size)
    let dish = CGRect(x: base.minX + 5 * size, y: base.minY + 28.5 * up,
                      width: base.width - 10 * size,
                      height: base.height - 31 * up)
    let shape: UIBezierPath
    var light = dish

    if let upper = upper {
      let part = upper.insetBy(dx: 2 * size, dy: 2 * size)
      let left = part.minX + 5 * size, head = part.minY + 28.5 * up
      plate(LaterKeys.corner(base, part, radius: 0))
      shape = dishes(dish, left: left, head: head)
      light = CGRect(x: dish.minX, y: head, width: dish.width,
                     height: dish.maxY - head)
    } else {
      plate(UIBezierPath(rect: base))
      shape = self.dish(dish)
    }
    if over == nil {
      /* Its shadow */
      let shadow = shape.copy() as! UIBezierPath
      shadow.apply(CGAffineTransform(translationX: 1.6 * size,
                                     y: 1.6 * size))
      Tone(0x050506).color.setFill()
      shadow.fill()
      Tone(0x050506).color.setStroke()
      shadow.lineWidth = 1.5
      shadow.stroke()
    }
    top(shape, light)

    let x = dish.midX, middle = dish.minY + dish.height * 0.48
    if key.code == SpectrumKey.enter {
      write(key.main, x, dish.midY, 19 * size, centred: true)
    } else if let turn = LaterKeys.arrows[key.main] {
      let points = LaterKeys.arrow.map { turn($0.0, $0.1) }
      line(points, x, middle, width: 1.6, closed: true)
    } else if key.main.count > 1 {
      let lines = self.lines(of: key)
      let letters = key.main == "GRAPH" ? graph :
        key.main == "EXTEND MODE" ? extend :
        key.main == "EDIT" || key.width == 1 ? (key.isShift ? shift : name)
                                             : 19 * size
      for (index, text) in lines.enumerated() {
        let row = CGFloat(index) - CGFloat(lines.count - 1) / 2
        write(text, x, middle + row * letters * 1.02, letters, centred: true)
      }
    } else if key.keyword.isEmpty {
      let drop: CGFloat = key.main == "\"" ? 5 : key.main == ";" ? 0 : -4
      write(key.main, x, middle + drop * size, 28 * size, centred: true)
    } else {
      legends(key, base, dish)
    }
  }

  /* The texts of the letters and numbers on the 128K */
  private func legends(_ key: Key, _ base: CGRect, _ dish: CGRect) {
    let x = dish.midX
    let first = base.minY + 7.6 * up, second = first + label * 0.96
    if key.isNumber && key.above == "BLACK" {
      /* On white, or it couldn't be seen */
      let width = self.width(of: key.above, label) + 6 * size
      UIColor(white: 1, alpha: ink).setFill()
      UIBezierPath(roundedRect: CGRect(x: x - width / 2,
                                       y: first - label * 0.48, width: width,
                                       height: label * 0.96),
                   cornerRadius: 1.5).fill()
      write(key.above, x, first, label, centred: true, color: .black,
            shadow: false)
    } else {
      write(key.above, x, first, label, centred: true,
            color: key.isNumber ? KeyboardUIView.inks[key.above] ?? .white
                                : .white)
    }
    if key.main == "A" {
      line([(-8, 1.5), (-5.5, -1), (-3, -1.5), (0, 0), (3, 1.5), (5.5, 1),
            (8, -1.5)], x, second, width: 1.8)
    } else {
      write(key.below, x, second,
            ["[", "]", "{", "}", "|", "\\"].contains(key.below) ? label * 0.82
                                                                : label,
            centred: true)
    }

    let bottom = dish.maxY - 13.5 * up
    write(key.main, x, bottom, 25 * size, centred: true)
    if key.isNumber {
      if key.main == "0" {
        line([(-5, 8), (5, -8)], x, bottom, width: 2, dark: false)
      }
      let y = dish.minY + 17 * up
      graphic(key, x - 14 * size, y)
      if key.symbol == "_" {
        line([(7, 1), (20, 1)], x, y, width: 2)
      } else {
        write(key.symbol, x + 14 * size, y, 19 * size, centred: true)
      }
    } else {
      let y = dish.minY + 10.5 * up
      write(key.keyword, x, y, inner, centred: true)
      if key.hasWord {
        write(key.symbol, x, y + inner * 0.98, inner, centred: true)
      } else if !LaterKeys.moved.contains(key.main) {
        write(key.symbol, x + 17.5 * size, y + 15 * up, 17 * size,
              centred: true)
      }
    }
  }

  /* The graphic character: on this machine the ink is white. The bits: top
     right, top left, bottom right, bottom left; 8 has none of them. */
  private func graphic(_ key: Key, _ x: CGFloat, _ y: CGFloat) {
    guard let value = key.main.first?.wholeNumberValue,
          (1...8).contains(value) else { return }
    /* On whole points, or a line can be seen between the quarters */
    let half = max(4, (13 * size).rounded() / 2)
    let left = (x - half).rounded(), head = (y - half).rounded()
    UIColor(white: 1, alpha: ink).setFill()
    for (bit, right, low) in [(1, 1, 0), (2, 0, 0), (4, 1, 1),
                              (8, 0, 1)] as [(Int, CGFloat, CGFloat)]
    where value & 7 & bit != 0 {
      UIRectFill(CGRect(x: left + right * half, y: head + low * half,
                        width: half, height: half))
    }
    UIColor(white: 1, alpha: ink).setStroke()
    let frame = UIBezierPath(rect: CGRect(x: left, y: head, width: 2 * half,
                                          height: 2 * half))
    frame.lineWidth = 1.3
    frame.stroke()
  }

  /* +2 and +3: the sides of the key, and on them its top, hollow from the
     left to the right */
  private func drawPlus(_ key: Key, _ area: CGRect, _ upper: CGRect?) {
    let base = area.insetBy(dx: 1.5 * size, dy: 1.5 * size)
    func face(_ base: CGRect) -> CGRect {
      CGRect(x: base.minX + 6 * size, y: base.minY + 3 * up,
             width: base.width - 12 * size, height: base.height - 20 * up)
    }
    let top = face(base)
    if let upper = upper {
      let part = upper.insetBy(dx: 1.5 * size, dy: 1.5 * size)
      plate(LaterKeys.corner(base, part, radius: 3))
      front(base, top)
      let shape = LaterKeys.corner(top, face(part), radius: 3, sag: 4 * up)
      self.top(shape, top)
    } else {
      plate(UIBezierPath(roundedRect: base, cornerRadius: 3))
      front(base, top)
      let corners = UIBezierPath()
      for (from, to) in [((base.minX, base.minY), (top.minX, top.minY)),
                         ((base.maxX, base.minY), (top.maxX, top.minY)),
                         ((base.minX, base.maxY), (top.minX, top.maxY)),
                         ((base.maxX, base.maxY), (top.maxX, top.maxY))] {
        corners.move(to: CGPoint(x: from.0, y: from.1))
        corners.addLine(to: CGPoint(x: to.0, y: to.1))
      }
      edge(look.line).color.setStroke()
      corners.lineWidth = 1
      corners.stroke()
      self.top(LaterKeys.face(top, sag: 4 * up), top)
    }

    let x = top.minX + 8 * size, bottom = top.maxY
    if key.code == SpectrumKey.enter {
      let y = bottom - 15 * up, letters = 21 * size
      write(key.main, x + size, y, letters)
      let start = x + 7 * size + width(of: key.main, letters)
      let end = max(start + 6 * size, top.maxX - 20 * size)
      line([(0, 0), ((end - start) / size, 0),
            ((end - start) / size, -40 * up / size)], start, y, width: 2.6)
    } else if let turn = LaterKeys.arrows[key.main] {
      let points = [(6.5, -12), (-6.5, 0), (6.5, 12)]
        .map { turn(CGFloat($0.0), CGFloat($0.1)) }
      line(points, top.midX, top.midY + 2 * up, width: 4.6)
    } else if key.main.count > 1 {
      let lines = self.lines(of: key)
      let letters = key.main == "GRAPH" ? graph :
        key.main == "EXTEND MODE" ? extend :
        key.width > 1 ? 21 * size : key.isShift ? shift : name
      let left = key.width == 1 ? top.minX + 6 * size : x + size
      for (index, text) in lines.enumerated() {
        let above = CGFloat(lines.count - 1 - index) * letters * 1.08
        write(text, left, bottom - 14.5 * up - above, letters)
      }
    } else if key.main == "\"" {
      let y = bottom - 17.5 * up
      lines([[(13, -4.5), (10, 4.5)], [(20, -4.5), (17, 4.5)]], x, y,
            width: 3.6)
    } else if key.keyword.isEmpty {
      write(key.main, x + 8 * size, bottom - 20.5 * up, 36 * size)
    } else {
      let y = bottom - 19.5 * up
      write(key.main, x + 3 * size, y, 34 * size)
      if key.main == "0" {
        line([(2, 14.5), (21, -14.5)], x, y, width: 2.2, dark: false)
      }
      sign(key, x, top.minY + 16 * up)
    }
  }

  /* The sign above the letter of the +2 and +3, and the words of the tape
     commands */
  private func sign(_ key: Key, _ x: CGFloat, _ y: CGFloat) {
    let words = ["R": "RUN", "I": "CODE", "J": "LOAD"]
    if let word = words[key.main] {
      write(word, x + (key.main == "I" ? 4 : 17) * size, y,
            (key.main == "I" ? 17 : 15) * size)
    }
    guard key.symbol.count == 1 && !LaterKeys.moved.contains(key.main)
    else { return }
    let x = x + (key.main == "R" || key.main == "J" ? 1 : 5) * size
    switch key.symbol {
    case "_": line([(2, 1), (16, 1)], x, y, width: 2.4)
    case "−": line([(0, 0), (11, 0)], x, y, width: 2.6)
    case "+":
      lines([[(0, 0), (13, 0)], [(7.5, -6.5), (5.5, 6.5)]], x, y, width: 2.6)
    case "=":
      lines([[(1, -3.5), (14, -3.5)], [(0, 3), (13, 3)]], x, y, width: 2.6)
    case "<": line([(14, -6), (1, 0), (13, 6)], x, y, width: 2.6)
    case ">": line([(1, -6), (14, 0), (0, 6)], x, y, width: 2.6)
    case "↑":
      lines([[(4, 9), (8, -9)], [(2, -3), (8, -9), (12, -2)]], x, y,
            width: 2.4)
    case "*": write("*", x + size, y + 4 * size, 34 * size)
    case "@": write("@", x - 2 * size, y, 24 * size)
    default: write(key.symbol, x + size, y, 24 * size)
    }
  }

  /* The front side of a +2 or +3 key, below its top */
  private func front(_ base: CGRect, _ top: CGRect) {
    let path = UIBezierPath()
    path.move(to: CGPoint(x: base.minX + 1, y: base.maxY - 1))
    path.addLine(to: CGPoint(x: top.minX, y: top.maxY))
    path.addLine(to: CGPoint(x: top.maxX, y: top.maxY))
    path.addLine(to: CGPoint(x: base.maxX - 1, y: base.maxY - 1))
    path.close()
    paint(path, look.front.map { ($0.place, body($0.tone)) },
          CGPoint(x: base.minX, y: top.maxY),
          CGPoint(x: base.minX, y: base.maxY))
  }

  // MARK: Shapes

  /* These have keys of their own on the later machines */
  private static let moved: Set<String> = ["O", "P", "N", "M"]

  private func lines(of key: Key) -> [String] {
    /* In two lines where the key is narrow */
    let single = key.width > 1 && !(is128 && key.main == "EXTEND MODE")
    let name = is128 ? key.main
      : key.main.replacingOccurrences(of: "SYMBOL", with: "SYMB")
    return single ? [name] : name.split(separator: " ").map(String.init)
  }

  /* The arrow to the left, and how it is turned for the others */
  private static let arrow: [(CGFloat, CGFloat)] = [
    (-12.5, 0), (-1.25, -10), (-1.25, -4.5), (12.5, -4.5), (12.5, 4.5),
    (-1.25, 4.5), (-1.25, 10)]
  private typealias Turn = (CGFloat, CGFloat) -> (CGFloat, CGFloat)
  private static let arrows: [String: Turn] = [
    "⇦": { x, y in (x, y) }, "⇨": { x, y in (-x, y) },
    "⇧": { x, y in (y, x) }, "⇩": { x, y in (y, -x) },
  ]

  /* A little higher in the middle, and round at the bottom */
  private func head(_ path: UIBezierPath, from left: CGFloat,
                    to right: CGFloat, _ y: CGFloat) {
    let round = 7 * size
    path.addQuadCurve(to: CGPoint(x: left + round, y: y + size),
                      controlPoint: CGPoint(x: left + size / 2,
                                            y: y + 1.5 * size))
    path.addQuadCurve(to: CGPoint(x: right - round, y: y + size),
                      controlPoint: CGPoint(x: (left + right) / 2,
                                            y: y - 1.5 * size))
    path.addQuadCurve(to: CGPoint(x: right, y: y + round),
                      controlPoint: CGPoint(x: right - size / 2,
                                            y: y + 1.5 * size))
  }

  private func foot(_ path: UIBezierPath, _ area: CGRect) {
    let across = min(area.width / 2, 34 * size), high = area.height * 0.74
    /* How near to a circle a curve comes */
    let bend: CGFloat = 0.4477
    let side = area.maxY - high
    path.addLine(to: CGPoint(x: area.maxX, y: side))
    path.addCurve(
      to: CGPoint(x: area.maxX - across, y: area.maxY),
      controlPoint1: CGPoint(x: area.maxX, y: area.maxY - high * bend),
      controlPoint2: CGPoint(x: area.maxX - across * bend, y: area.maxY))
    path.addLine(to: CGPoint(x: area.minX + across, y: area.maxY))
    path.addCurve(
      to: CGPoint(x: area.minX, y: side),
      controlPoint1: CGPoint(x: area.minX + across * bend, y: area.maxY),
      controlPoint2: CGPoint(x: area.minX, y: area.maxY - high * bend))
  }

  private func dish(_ area: CGRect) -> UIBezierPath {
    let path = UIBezierPath()
    path.move(to: CGPoint(x: area.minX, y: area.minY + 7 * size))
    head(path, from: area.minX, to: area.maxX, area.minY)
    foot(path, area)
    path.close()
    return path
  }

  /* That of ENTER: its left side is lower than the right one */
  private func dishes(_ area: CGRect, left: CGFloat, head y: CGFloat)
    -> UIBezierPath {
    let path = UIBezierPath(), round = 7 * size, small = 4 * size
    path.move(to: CGPoint(x: left, y: y + round))
    head(path, from: left, to: area.maxX, y)
    foot(path, area)
    path.addLine(to: CGPoint(x: area.minX, y: area.minY + round))
    path.addQuadCurve(to: CGPoint(x: area.minX + round, y: area.minY + size),
                      controlPoint: CGPoint(x: area.minX + size / 2,
                                            y: area.minY + 1.5 * size))
    path.addLine(to: CGPoint(x: left - small, y: area.minY + size))
    path.addQuadCurve(to: CGPoint(x: left, y: area.minY + size - small),
                      controlPoint: CGPoint(x: left, y: area.minY + size))
    path.close()
    return path
  }

  /* The top of a +2 or +3 key; sag: how much lower its middle is at the
     bottom */
  private static func face(_ area: CGRect, sag: CGFloat) -> UIBezierPath {
    outline([CGPoint(x: area.minX, y: area.minY),
             CGPoint(x: area.maxX, y: area.minY),
             CGPoint(x: area.maxX, y: area.maxY),
             CGPoint(x: area.minX, y: area.maxY)],
            radius: 3, bent: 2, sag: sag)
  }

  /* The shape of ENTER: upper is above the right end of lower */
  private static func corner(_ lower: CGRect, _ upper: CGRect,
                             radius: CGFloat, sag: CGFloat = 0)
    -> UIBezierPath {
    outline([CGPoint(x: upper.minX, y: upper.minY),
             CGPoint(x: upper.maxX, y: upper.minY),
             CGPoint(x: lower.maxX, y: lower.maxY),
             CGPoint(x: lower.minX, y: lower.maxY),
             CGPoint(x: lower.minX, y: lower.minY),
             CGPoint(x: upper.minX, y: lower.minY)],
            radius: radius, bent: 2, sag: sag)
  }

  /* With round corners; bent: the side after this point is curved */
  private static func outline(_ points: [CGPoint], radius: CGFloat,
                              bent: Int, sag: CGFloat) -> UIBezierPath {
    func toward(_ from: CGPoint, _ to: CGPoint) -> CGPoint {
      let length = max(1, hypot(to.x - from.x, to.y - from.y))
      return CGPoint(x: from.x + (to.x - from.x) * radius / length,
                     y: from.y + (to.y - from.y) * radius / length)
    }
    let path = UIBezierPath()
    for (index, point) in points.enumerated() {
      let before = points[(index + points.count - 1) % points.count]
      let after = points[(index + 1) % points.count]
      let start = toward(point, before)
      if index == 0 {
        path.move(to: start)
      } else if index == bent + 1 {
        path.addQuadCurve(to: start,
                          controlPoint: CGPoint(x: (before.x + point.x) / 2,
                                                y: point.y + sag))
      } else {
        path.addLine(to: start)
      }
      path.addQuadCurve(to: toward(point, after), controlPoint: point)
    }
    path.close()
    return path
  }
}
