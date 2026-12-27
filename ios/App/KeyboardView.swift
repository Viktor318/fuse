/* KeyboardView.swift: The Spectrum keyboard on the screen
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

/* fuse_host_key; the letters and the numbers are their ASCII codes */
enum SpectrumKey {
  static let enter: Int32 = 0x100
  static let caps: Int32 = 0x101
  static let symbol: Int32 = 0x102
  static let space: Int32 = 0x20
}

/* The keyboard on the picture: the strength of the keys can be set on its
   left, the button on its right moves it to the top or to the bottom */
struct OverlayKeyboardView: View {
  @Binding var strength: Double
  @Binding var onTop: Bool

  var body: some View {
    GeometryReader { area in
      let side = max(44, area.size.width * 0.08)
      HStack(spacing: 0) {
        VStack(spacing: 6) {
          Image(systemName: "circle.fill")
          StrengthSlider(value: $strength)
          Image(systemName: "circle.dotted")
        }
        .font(.footnote)
        .shadow(color: .black, radius: 2)
        .padding(.vertical, area.size.height * 0.08)
        .frame(width: side)

        KeyboardView(over: strength)

        Button { onTop.toggle() } label: {
          Image(systemName: onTop ? "arrow.down.to.line" : "arrow.up.to.line")
            .font(.title3)
            .frame(width: 44, height: 44)
            .background(.black.opacity(0.5), in: Circle())
            .overlay(Circle().stroke(.white.opacity(0.6)))
        }
        .accessibilityLabel(T(onTop ? "Keyboard to the bottom"
                                    : "Keyboard to the top"))
        .frame(width: side)
      }
      .foregroundColor(.white)
    }
  }
}

/* A vertical slider for Settings.strengths, the faintest at the bottom */
private struct StrengthSlider: View {
  @Binding var value: Double

  /* From 0 to 1 along the slider */
  private var place: Double {
    let range = Settings.strengths
    let share = (value - range.lowerBound) /
                (range.upperBound - range.lowerBound)
    return min(1.0, max(0.0, share))
  }

  private func set(_ place: Double) {
    let range = Settings.strengths
    value = range.lowerBound +
            min(1.0, max(0.0, place)) * (range.upperBound - range.lowerBound)
  }

  var body: some View {
    GeometryReader { area in
      let knob: CGFloat = 26
      let way = max(1, area.size.height - knob)
      ZStack(alignment: .top) {
        Capsule().fill(.black.opacity(0.5))
          .overlay(Capsule().stroke(.white.opacity(0.5)))
          .frame(width: 8)
        Circle().fill(.white)
          .frame(width: knob, height: knob)
          .offset(y: (1 - CGFloat(place)) * way)
      }
      .frame(maxWidth: .infinity)
      .contentShape(Rectangle())
      .gesture(DragGesture(minimumDistance: 0).onChanged { drag in
        let down: CGFloat = (drag.location.y - knob / 2) / way
        set(1.0 - Double(down))
      })
    }
    .accessibilityElement()
    .accessibilityLabel(T("Strength of the keys"))
    .accessibilityValue("\(Int((value * 100).rounded())) %")
    .accessibilityAdjustableAction { direction in
      let step: Double = direction == .increment ? 0.1 : -0.1
      set(place + step)
    }
  }
}

struct KeyboardView: UIViewRepresentable {
  /* The strength of the keys, 0 to 1, when they are over the picture;
     nil: a keyboard of its own */
  var over: Double?

  func makeUIView(context: Context) -> KeyboardUIView { KeyboardUIView() }
  func updateUIView(_ view: KeyboardUIView, context: Context) {
    view.over = over
  }
}

private struct Key {
  let code: Int32
  let main: String
  /* keyword: on the key; symbol: with Symbol Shift; above and below: in
     extended mode, below with Symbol Shift too */
  var keyword = "", symbol = "", above = "", below = ""
  var width: CGFloat = 1
}

final class KeyboardUIView: UIView {
  private static func keys(_ rows: String) -> [Key] {
    rows.split(separator: "\n").map { line in
      let part = line.split(separator: "~", omittingEmptySubsequences: false)
        .map(String.init)
      return Key(code: Int32(Character(part[0].lowercased()).asciiValue!),
                 main: part[0], keyword: part[1], symbol: part[2],
                 above: part[3], below: part[4])
    }
  }

  private static let rows: [[Key]] = [
    keys("""
      1~EDIT~!~BLUE~DEF FN
      2~CAPS LOCK~@~RED~FN
      3~TRUE VID~#~MAGENTA~LINE
      4~INV VID~$~GREEN~OPEN #
      5~←~%~CYAN~CLOSE #
      6~↓~&~YELLOW~MOVE
      7~↑~'~WHITE~ERASE
      8~→~(~~POINT
      9~GRAPHICS~)~~CAT
      0~DELETE~_~BLACK~FORMAT
      """),
    keys("""
      Q~PLOT~<=~SIN~ASN
      W~DRAW~<>~COS~ACS
      E~REM~>=~TAN~ATN
      R~RUN~<~INT~VERIFY
      T~RAND~>~RND~MERGE
      Y~RETURN~AND~STR$~[
      U~IF~OR~CHR$~]
      I~INPUT~AT~CODE~IN
      O~POKE~;~PEEK~OUT
      P~PRINT~"~TAB~©
      """),
    keys("""
      A~NEW~STOP~READ~∼
      S~SAVE~NOT~RESTORE~|
      D~DIM~STEP~DATA~\\
      F~FOR~TO~SGN~{
      G~GOTO~THEN~ABS~}
      H~GOSUB~↑~SQR~CIRCLE
      J~LOAD~−~VAL~VAL$
      K~LIST~+~LEN~SCREEN$
      L~LET~=~USR~ATTR
      """) + [Key(code: SpectrumKey.enter, main: "ENTER")],
    [Key(code: SpectrumKey.caps, main: "CAPS SHIFT", width: 1.25)] + keys("""
      Z~COPY~:~LN~BEEP
      X~CLEAR~£~EXP~INK
      C~CONT~?~LPRINT~PAPER
      V~CLS~/~LLIST~FLASH
      B~BORDER~*~BIN~BRIGHT
      N~NEXT~,~INKEY$~OVER
      M~PAUSE~.~PI~INVERSE
      """) + [Key(code: SpectrumKey.symbol, main: "SYMBOL SHIFT"),
              Key(code: SpectrumKey.space, main: "SPACE", keyword: "BREAK",
                  width: 1.25)],
  ]

  var over: Double? {
    didSet {
      guard over != oldValue else { return }
      isOpaque = over == nil
      backgroundColor = over == nil ? KeyboardUIView.background : .clear
      setNeedsDisplay()
    }
  }

  /* The letters can be read also when the keys are at their faintest */
  private var letters: CGFloat { 0.5 + CGFloat(over ?? 1) * 0.5 }

  private static let background = UIColor(white: 0.1, alpha: 1)

  private var places: [(key: Key, area: CGRect)] = []
  private var touched: [UITouch: Int32] = [:]
  /* Shifts stay down after a tap, until the next key */
  private var latched = Set<Int32>()
  private var usedShift = false
  private static let shifts: Set<Int32> =
    [SpectrumKey.caps, SpectrumKey.symbol]

  override init(frame: CGRect) {
    super.init(frame: frame)
    backgroundColor = KeyboardUIView.background
    isMultipleTouchEnabled = true
    contentMode = .redraw
  }

  required init?(coder: NSCoder) { fatalError() }

  override func layoutSubviews() {
    super.layoutSubviews()
    places = []
    let height = bounds.height / CGFloat(KeyboardUIView.rows.count)
    /* Each row a little to the right, as on the machine */
    let shift: [CGFloat] = [0, 0.4, 0.55, 0]
    let unit = bounds.width / 10.6
    for (row, keys) in KeyboardUIView.rows.enumerated() {
      let total = keys.reduce(0) { $0 + $1.width }
      let start = min(shift[row], 10.6 - total)
      /* The bottom row is as wide as the keyboard */
      let size = row == 3 ? bounds.width / total : unit
      var x = row == 3 ? 0 : start * unit
      for key in keys {
        places.append((key, CGRect(x: x, y: CGFloat(row) * height,
                                   width: key.width * size, height: height)))
        x += key.width * size
      }
    }
    setNeedsDisplay()
  }

  // MARK: Drawing

  private func write(_ text: String, in area: CGRect, size: CGFloat,
                     color: UIColor, bold: Bool = false,
                     align: NSTextAlignment = .center) {
    guard !text.isEmpty else { return }
    let style = NSMutableParagraphStyle()
    style.alignment = align
    var size = size
    var attributes: [NSAttributedString.Key: Any] = [:]
    var measured = CGSize.zero
    /* Smaller until it fits */
    repeat {
      attributes = [
        .font: UIFont.systemFont(ofSize: size, weight: bold ? .bold : .medium),
        .foregroundColor: color.withAlphaComponent(letters),
        .paragraphStyle: style]
      if over != nil {
        /* Readable on any colour of the picture */
        let shadow = NSShadow()
        shadow.shadowColor = UIColor.black
        shadow.shadowBlurRadius = 3
        shadow.shadowOffset = .zero
        attributes[.shadow] = shadow
      }
      measured = (text as NSString).size(withAttributes: attributes)
      size *= 0.9
    } while measured.width > area.width && size > 4
    (text as NSString).draw(
      in: CGRect(x: area.minX, y: area.midY - measured.height / 2,
                 width: area.width, height: measured.height),
      withAttributes: attributes)
  }

  override func draw(_ rect: CGRect) {
    /* Lighter over the picture, which can have the same colours */
    let red = over == nil
      ? UIColor(red: 1, green: 0.35, blue: 0.35, alpha: 1)
      : UIColor(red: 1, green: 0.72, blue: 0.72, alpha: 1)
    let green = over == nil
      ? UIColor(red: 0.35, green: 0.9, blue: 0.4, alpha: 1)
      : UIColor(red: 0.7, green: 1, blue: 0.72, alpha: 1)
    let down = Set(touched.values).union(latched)

    for (key, area) in places {
      let cell = area.insetBy(dx: 3, dy: 1)
      let label = cell.height * 0.17
      let body = CGRect(x: cell.minX, y: cell.minY + label,
                        width: cell.width, height: cell.height - 2 * label)
      let shape = UIBezierPath(roundedRect: body, cornerRadius: 6)
      if let over = over {
        (down.contains(key.code) ? UIColor(white: 1, alpha: 0.6)
                                 : UIColor(white: 0, alpha: CGFloat(over) * 0.9))
          .setFill()
        shape.fill()
        UIColor(white: 1, alpha: 0.2 + CGFloat(over) * 0.4).setStroke()
        shape.stroke()
      } else {
        (down.contains(key.code) ? UIColor(white: 0.55, alpha: 1)
                                 : UIColor(white: 0.27, alpha: 1)).setFill()
        shape.fill()
      }

      write(key.above, in: CGRect(x: cell.minX, y: cell.minY,
                                  width: cell.width, height: label),
            size: label * 0.8, color: green)
      write(key.below, in: CGRect(x: cell.minX, y: cell.maxY - label,
                                  width: cell.width, height: label),
            size: label * 0.8, color: red)

      let inner = body.insetBy(dx: 5, dy: 1)
      if key.symbol.isEmpty {
        write(key.main, in: inner, size: body.height * 0.32, color: .white,
              bold: true)
      } else {
        let top = body.height * 0.62
        write(key.main, in: CGRect(x: inner.minX, y: inner.minY,
                                   width: inner.width * 0.45, height: top),
              size: body.height * 0.52, color: .white, bold: true,
              align: .left)
        write(key.symbol, in: CGRect(x: inner.minX + inner.width * 0.45,
                                     y: inner.minY,
                                     width: inner.width * 0.55, height: top),
              size: body.height * 0.34, color: red, bold: true, align: .right)
        write(key.keyword, in: CGRect(x: inner.minX, y: inner.minY + top,
                                      width: inner.width,
                                      height: inner.height - top),
              size: body.height * 0.24, color: UIColor(white: 0.85, alpha: 1))
      }
    }
  }

  // MARK: Touches

  private func key(at point: CGPoint) -> Int32? {
    places.first { $0.area.contains(point) }?.key.code
  }

  override func touchesBegan(_ touches: Set<UITouch>, with event: UIEvent?) {
    for touch in touches {
      guard let code = key(at: touch.location(in: self)) else { continue }
      if KeyboardUIView.shifts.contains(code) {
        if latched.remove(code) != nil {	// the second tap lets it go
          fuse_ios_spectrum_key(code, 0)
          continue
        }
        usedShift = false
      } else {
        usedShift = true
      }
      touched[touch] = code
      fuse_ios_spectrum_key(code, 1)
      KeyFeedback.shared.press()
    }
    setNeedsDisplay()
  }

  override func touchesEnded(_ touches: Set<UITouch>, with event: UIEvent?) {
    for touch in touches {
      guard let code = touched.removeValue(forKey: touch) else { continue }
      if KeyboardUIView.shifts.contains(code) && !usedShift {
        latched.insert(code)
        /* Both shifts: extended mode, nothing to wait for */
        if latched == KeyboardUIView.shifts { releaseLatched() }
      } else {
        fuse_ios_spectrum_key(code, 0)
        if !KeyboardUIView.shifts.contains(code) { releaseLatched() }
      }
    }
    setNeedsDisplay()
  }

  override func touchesCancelled(_ touches: Set<UITouch>,
                                 with event: UIEvent?) {
    for touch in touches {
      if let code = touched.removeValue(forKey: touch) {
        fuse_ios_spectrum_key(code, 0)
      }
    }
    setNeedsDisplay()
  }

  private func releaseLatched() {
    for code in latched { fuse_ios_spectrum_key(code, 0) }
    latched = []
  }

  override func willMove(toWindow window: UIWindow?) {
    super.willMove(toWindow: window)
    if window == nil {
      for code in touched.values { fuse_ios_spectrum_key(code, 0) }
      touched = [:]
      releaseLatched()
    }
  }
}
