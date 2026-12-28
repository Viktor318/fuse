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

  /* The place beside the keys, on both sides */
  static func side(_ width: CGFloat) -> CGFloat { max(44, width * 0.08) }

  var body: some View {
    GeometryReader { area in
      let side = OverlayKeyboardView.side(area.size.width)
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
  @AppStorage("stickyShift") var stickyShift = false
  @AppStorage("lockShift") var lockShift = false

  func makeUIView(context: Context) -> KeyboardUIView { KeyboardUIView() }
  func updateUIView(_ view: KeyboardUIView, context: Context) {
    view.over = over
    view.sticky = !stickyShift ? .off : lockShift ? .locked : .nextKey
  }
}

private extension UIColor {
  convenience init(rgb: UInt32) {
    self.init(red: CGFloat(rgb >> 16 & 0xff) / 255,
              green: CGFloat(rgb >> 8 & 0xff) / 255,
              blue: CGFloat(rgb & 0xff) / 255, alpha: 1)
  }
}

private struct Key {
  let code: Int32
  let main: String
  /* keyword: on the key; symbol: with Symbol Shift; above and below: in
     extended mode, below with Symbol Shift too */
  var keyword = "", symbol = "", above = "", below = ""
  var width: CGFloat = 1

  var isNumber: Bool { main.count == 1 && main.first!.isNumber }
  /* STOP, AND: a word with Symbol Shift, not a sign */
  var hasWord: Bool { symbol.count > 1 && symbol.first!.isLetter }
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
      3~TRUE VIDEO~#~MAGENTA~LINE
      4~INV. VIDEO~$~GREEN~OPEN #
      5~⇦~%~CYAN~CLOSE #
      6~⇩~&~YELLOW~MOVE
      7~⇧~'~WHITE~ERASE
      8~⇨~(~~POINT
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
      G~GO TO~THEN~ABS~}
      H~GO SUB~↑~SQR~CIRCLE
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
  private var letters: CGFloat { 0.7 + CGFloat(over ?? 1) * 0.3 }

  private static let background = UIColor(rgb: 0x17181b)

  /* area: where a touch is for the key; body: the key itself */
  private var places: [(key: Key, area: CGRect, body: CGRect)] = []

  /* The sizes below are for a keyboard of this height; on the smaller iPads
     all of them are smaller */
  static let fullHeight: CGFloat = 421
  private static let keyHeight: CGFloat = 66
  /* A line of text above or below the keys */
  private static let lineHeight: CGFloat = 16.6

  /* The size of the texts: the same everywhere in each of these groups, so
     the longest text of the group decides it */
  private struct Sizes {
    var scale: CGFloat = 1
    var letter: CGFloat = 33.5	// and the numbers
    var sign: CGFloat = 27.5	// ! @ <= and the others in red
    var word: CGFloat = 18	// PLOT, STOP, CAPS SHIFT
    var enter: CGFloat = 20
    var space: CGFloat = 22
    var label: CGFloat = 14.2	// above and below the keys
  }
  private var sizes = Sizes()
  private var touched: [UITouch: Int32] = [:]
  /* Shifts stay down after a tap, until the next key */
  private var latched = Set<Int32>()

  /* How long a shift is down after a tap: not at all, until the next key, or
     until the next tap on it */
  enum Sticky { case off, nextKey, locked }
  var sticky = Sticky.off {
    didSet {
      if sticky != oldValue {
        releaseLatched()
        setNeedsDisplay()
      }
    }
  }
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
    guard bounds.width > 0 && bounds.height > 0 else { return }
    let scale = bounds.height / KeyboardUIView.fullHeight
    let line = KeyboardUIView.lineHeight * scale
    let height = KeyboardUIView.keyHeight * scale
    /* The bottom row is as wide as the keyboard; the others are a little to
       the right, as on the machine. The space on the left of the numbers is
       the same as on the right of the row below them. */
    let unit = bounds.width / 10.5
    let shift: [CGFloat] = [0.15, 0.35, 0.5, 0]
    var y: CGFloat = 0
    for (row, keys) in KeyboardUIView.rows.enumerated() {
      /* The numbers have two lines above them */
      let above = (row == 0 ? 2 : 1) * line + scale
      let whole = above + height + line + scale
      var x = shift[row] * unit
      for key in keys {
        let area = CGRect(x: x, y: y, width: key.width * unit, height: whole)
        places.append((key, area,
                       CGRect(x: area.minX + 4 * scale, y: y + above,
                              width: area.width - 8 * scale, height: height)))
        x += area.width
      }
      y += whole
    }
    measure(scale)
    setNeedsDisplay()
  }

  private func measure(_ scale: CGFloat) {
    var labels: [(String, CGFloat)] = [], words: [(String, CGFloat)] = []
    var signs: [(String, CGFloat)] = [], enter: [(String, CGFloat)] = []
    var space: [(String, CGFloat)] = []
    let full = Sizes()
    let letter = full.letter * scale
    for (key, _, body) in places {
      let inner = body.width - 10 * scale
      labels += [(key.above, body.width - 4 * scale),
                 (key.below, body.width - 4 * scale)]
      if key.isNumber {
        if Arrow(rawValue: key.keyword) == nil {
          labels.append((key.keyword, body.width - 4 * scale))
        }
      } else if key.symbol.isEmpty {
        if key.code == SpectrumKey.space {
          space.append((key.main, inner))
        } else if key.code == SpectrumKey.enter {
          enter.append((key.main, inner))
        } else {
          words += key.main.split(separator: " ").map { (String($0), inner) }
        }
      } else {
        words.append((key.keyword, inner))
        let beside = inner - 4 * scale -
          KeyboardUIView.width(of: key.main, size: letter)
        if key.hasWord {
          words.append((key.symbol, beside))
        } else {
          signs.append((key.symbol, beside))
        }
      }
    }
    sizes = Sizes(scale: scale, letter: letter,
                  sign: KeyboardUIView.fit(full.sign * scale, signs),
                  word: KeyboardUIView.fit(full.word * scale, words),
                  enter: KeyboardUIView.fit(full.enter * scale, enter),
                  space: KeyboardUIView.fit(full.space * scale, space),
                  label: KeyboardUIView.fit(full.label * scale, labels))
  }

  private static func width(of text: String, size: CGFloat) -> CGFloat {
    let font = UIFont.systemFont(ofSize: size, weight: .bold)
    return (text as NSString).size(withAttributes: [.font: font]).width
  }

  /* The largest size, up to the given one, at which each text fits its
     width */
  private static func fit(_ size: CGFloat, _ texts: [(String, CGFloat)])
    -> CGFloat {
    var size = size
    for (text, room) in texts {
      while size > 4 && width(of: text, size: size) > room { size *= 0.99 }
    }
    return size
  }

  // MARK: Drawing

  private func write(_ text: String, in area: CGRect, size: CGFloat,
                     color: UIColor, align: NSTextAlignment = .center,
                     shadow: Bool = true) {
    guard !text.isEmpty else { return }
    var attributes: [NSAttributedString.Key: Any] = [
      .font: UIFont.systemFont(ofSize: size, weight: .bold),
      .foregroundColor: color.withAlphaComponent(letters)]
    if over != nil && shadow {
      /* Readable on any colour of the picture */
      let dark = NSShadow()
      dark.shadowColor = UIColor.black
      dark.shadowBlurRadius = 3
      dark.shadowOffset = .zero
      attributes[.shadow] = dark
    }
    let measured = (text as NSString).size(withAttributes: attributes)
    let free = area.width - measured.width
    let x = align == .left ? 0 : align == .right ? free : free / 2
    (text as NSString).draw(
      at: CGPoint(x: area.minX + x, y: area.midY - measured.height / 2),
      withAttributes: attributes)
  }

  /* The colours of the names above the numbers */
  private static let inks: [String: UIColor] = [
    "BLUE": UIColor(rgb: 0x5b6cf0), "RED": UIColor(rgb: 0xff3b36),
    "MAGENTA": UIColor(rgb: 0xe052d2), "GREEN": UIColor(rgb: 0x35c94a),
    "CYAN": UIColor(rgb: 0x3fd8e0), "YELLOW": UIColor(rgb: 0xf6ec2e),
    "WHITE": .white, "BLACK": .black,
  ]

  private let red = UIColor(rgb: 0xff574b)
  private let green = UIColor(rgb: 0x62c93f)

  override func draw(_ rect: CGRect) {
    let down = Set(touched.values).union(latched)

    if let over = over {
      /* The picture can have the colours of the texts: something dark
         behind them, as strong as the keys */
      KeyboardUIView.background.withAlphaComponent(CGFloat(over) * 0.75)
        .setFill()
      UIRectFill(bounds)
    }

    let scale = sizes.scale
    let height = KeyboardUIView.lineHeight * scale
    for (key, _, body) in places {
      drawBody(body, down: down.contains(key.code))

      let line = CGRect(x: body.minX + 2 * scale, y: body.minY - height,
                        width: body.width - 4 * scale, height: height)
      if key.isNumber {
        drawInk(key.above, in: line.offsetBy(dx: 0, dy: -height))
        if let arrow = Arrow(rawValue: key.keyword) {
          drawArrow(arrow, in: line)
        } else {
          write(key.keyword, in: line, size: sizes.label, color: .white,
                align: .left)
        }
      } else {
        write(key.above, in: line, size: sizes.label, color: green,
              align: .left)
      }
      write(key.below, in: line.offsetBy(dx: 0, dy: height + body.height),
            size: sizes.label, color: red, align: .left)

      let inner = body.insetBy(dx: 5 * scale, dy: 0)
      if key.symbol.isEmpty {
        drawName(key, in: inner)
      } else if key.isNumber {
        drawNumber(key, in: inner)
      } else {
        drawLetter(key, in: inner)
      }
    }
  }

  private func drawBody(_ body: CGRect, down: Bool) {
    let shape = UIBezierPath(roundedRect: body, cornerRadius: 5)
    /* A pressed key is to be seen also when they are faint */
    let strength = CGFloat(over ?? 1)
    UIColor(rgb: down ? 0x86a5ae : 0x48666e)
      .withAlphaComponent(down ? max(strength, 0.7) : strength).setFill()
    shape.fill()
    UIColor(rgb: over == nil ? 0x5d7d86 : 0x9dbbc4)
      .withAlphaComponent(over == nil ? 1 : 0.3 + strength * 0.4).setStroke()
    shape.stroke()
  }

  /* The arrows above 5 to 8, in outline as on the 48K; those of the font are
     too small */
  private enum Arrow: String {
    case left = "⇦", down = "⇩", up = "⇧", right = "⇨"
  }

  private func drawArrow(_ arrow: Arrow, in line: CGRect) {
    let height = sizes.label
    let flat = arrow == .left || arrow == .right
    let width = height * (flat ? 1.85 : 1.7)
    /* How far along the arrow, from the point, and how far across it */
    let outline: [(along: CGFloat, across: CGFloat)] = [
      (0, 0.5), (0.58, 0), (0.58, 0.27), (1, 0.27),
      (1, 0.73), (0.58, 0.73), (0.58, 1),
    ]
    let path = UIBezierPath()
    for (index, point) in outline.enumerated() {
      let x: CGFloat, y: CGFloat
      switch arrow {
      case .left: (x, y) = (point.along, point.across)
      case .right: (x, y) = (1 - point.along, point.across)
      case .up: (x, y) = (point.across, point.along)
      case .down: (x, y) = (point.across, 1 - point.along)
      }
      let place = CGPoint(x: line.minX + 1 + x * width,
                          y: line.midY - height / 2 + y * height)
      if index == 0 { path.move(to: place) } else { path.addLine(to: place) }
    }
    path.close()
    path.lineJoinStyle = .round
    if over != nil {
      UIColor(white: 0, alpha: 0.6).setStroke()
      path.lineWidth = 4
      path.stroke()
    }
    UIColor(white: 1, alpha: letters).setStroke()
    path.lineWidth = max(1.2, height * 0.12)
    path.stroke()
  }

  /* The name of a colour in that colour */
  private func drawInk(_ name: String, in line: CGRect) {
    if name == "BLACK" {
      /* On white, or it couldn't be seen */
      let width = KeyboardUIView.width(of: name, size: sizes.label)
      UIColor(white: 1, alpha: letters).setFill()
      UIRectFill(CGRect(x: line.minX - 2, y: line.minY + 1,
                        width: width + 4, height: line.height - 1))
    }
    write(name, in: line, size: sizes.label,
          color: KeyboardUIView.inks[name] ?? green, align: .left,
          shadow: name != "BLACK")
  }

  /* A line of the key, its middle at this part of the height */
  private func line(_ part: CGFloat, of inner: CGRect) -> CGRect {
    CGRect(x: inner.minX, y: inner.minY + inner.height * part,
           width: inner.width, height: 0)
  }

  /* ENTER and SPACE; CAPS SHIFT and SYMBOL SHIFT in two lines */
  private func drawName(_ key: Key, in inner: CGRect) {
    let lines = key.main.split(separator: " ").map(String.init)
    let size = key.code == SpectrumKey.space ? sizes.space
      : key.code == SpectrumKey.enter ? sizes.enter : sizes.word
    for (index, text) in lines.enumerated() {
      let place = CGFloat(index) - CGFloat(lines.count - 1) / 2
      write(text, in: line(0.5, of: inner).offsetBy(dx: 0,
                                                    dy: place * size * 1.2),
            size: size, color: key.code == SpectrumKey.symbol ? red : .white)
    }
  }

  /* The number, the graphic character and the symbol */
  private func drawNumber(_ key: Key, in inner: CGRect) {
    write(key.main, in: line(0.5, of: inner), size: sizes.letter,
          color: .white, align: .left)

    let value = key.main.first!.wholeNumberValue ?? 0
    let half = (inner.height * 0.18).rounded()
    if (1...8).contains(value) {
      /* The bits of the character: top right, top left, bottom right, bottom
         left; 8 has none of them. The ink is the key, the paper is white. */
      /* On whole points, or a line can be seen between the quarters */
      let box = CGRect(x: (inner.maxX - 2 * half - 1).rounded(),
                       y: (inner.minY + 4 * sizes.scale).rounded(),
                       width: 2 * half, height: 2 * half)
      UIColor(white: 1, alpha: letters).setFill()
      for (bit, x, y) in [(1, half, 0), (2, 0, 0), (4, half, half),
                          (8, 0, half)] as [(Int, CGFloat, CGFloat)]
      where value & 7 & bit == 0 {
        UIRectFill(CGRect(x: box.minX + x, y: box.minY + y,
                          width: half, height: half))
      }
      UIColor(white: 1, alpha: letters).setStroke()
      UIBezierPath(rect: box).stroke()
    }
    write(key.symbol, in: line(0.71, of: inner), size: sizes.sign,
          color: red, align: .right)
  }

  private func drawLetter(_ key: Key, in inner: CGRect) {
    write(key.main, in: line(0.34, of: inner), size: sizes.letter,
          color: .white, align: .left)
    write(key.symbol, in: line(0.34, of: inner),
          size: key.hasWord ? sizes.word : sizes.sign, color: red,
          align: .right)
    write(key.keyword, in: line(0.8, of: inner), size: sizes.word,
          color: .white, align: .right)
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
      if KeyboardUIView.shifts.contains(code) && !usedShift &&
          sticky != .off {
        latched.insert(code)
        /* Both shifts: extended mode, nothing to wait for */
        if latched == KeyboardUIView.shifts { releaseLatched() }
      } else {
        fuse_ios_spectrum_key(code, 0)
        if !KeyboardUIView.shifts.contains(code) && sticky == .nextKey {
          releaseLatched()
        }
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
