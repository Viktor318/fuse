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
  let kind: KeyboardKind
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

        KeyboardView(kind: kind, over: strength)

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
  let kind: KeyboardKind
  /* The strength of the keys, 0 to 1, when they are over the picture;
     nil: a keyboard of its own */
  var over: Double?
  @AppStorage("stickyShift") var stickyShift = false
  @AppStorage("lockShift") var lockShift = false

  func makeUIView(context: Context) -> KeyboardUIView { KeyboardUIView() }
  func updateUIView(_ view: KeyboardUIView, context: Context) {
    view.kind = kind
    view.over = over
    view.sticky = !stickyShift ? .off : lockShift ? .locked : .nextKey
  }
}

extension UIColor {
  convenience init(rgb: UInt32) {
    self.init(red: CGFloat(rgb >> 16 & 0xff) / 255,
              green: CGFloat(rgb >> 8 & 0xff) / 255,
              blue: CGFloat(rgb & 0xff) / 255, alpha: 1)
  }
}

struct Key {
  let code: Int32
  let main: String
  /* keyword: on the key; symbol: with Symbol Shift; above and below: in
     extended mode, below with Symbol Shift too */
  var keyword = "", symbol = "", above = "", below = ""
  var width: CGFloat = 1
  /* DELETE, the arrows and the others of the later machines are two keys of
     the first one together: this shift is pressed too */
  var shift: Int32?

  var isNumber: Bool { main.count == 1 && main.first!.isNumber }
  /* STOP, AND: a word with Symbol Shift, not a sign */
  var hasWord: Bool { symbol.count > 1 && symbol.first!.isLetter }
  var isShift: Bool {
    shift == nil && (code == SpectrumKey.caps || code == SpectrumKey.symbol)
  }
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

  /* The five rows of the 128K, +2 and +3 */
  private static func laterRows(_ kind: KeyboardKind) -> [[Key]] {
    let is128 = kind == .spectrum128
    let caps = SpectrumKey.caps, symbol = SpectrumKey.symbol
    func with(_ shift: Int32, _ key: Character, _ name: String,
              _ width: CGFloat = 1) -> Key {
      Key(code: Int32(key.asciiValue!), main: name, width: width,
          shift: shift)
    }
    func letters(_ row: Int) -> [Key] {
      rows[row].filter { $0.main.count == 1 }
    }
    let first: [Key] = [with(caps, "3", "TRUE VIDEO"),
                        with(caps, "4", "INV VIDEO")]
    let second: [Key] = [with(caps, "0", "DELETE", 1.6),
                         with(caps, "9", "GRAPH")]
    let third: [Key] = [
      Key(code: symbol, main: "EXTEND MODE", width: is128 ? 1.6 : 1.8,
          shift: caps),
      with(caps, "1", "EDIT", is128 ? 1.25 : 1)]
    let fourth: [Key] = [Key(code: caps, main: "CAPS SHIFT", width: 2.25),
                         with(caps, "2", "CAPS LOCK")]
    let last: [Key] = [
      Key(code: symbol, main: "SYMBOL SHIFT"), with(symbol, "o", ";"),
      with(symbol, "p", "\""), with(caps, "5", "⇦"), with(caps, "8", "⇨"),
      Key(code: SpectrumKey.space, main: "", width: 4.6),
      with(caps, "7", "⇧"), with(caps, "6", "⇩"), with(symbol, "n", ","),
      Key(code: symbol, main: "SYMBOL SHIFT")]
    let end: [Key] = [with(symbol, "m", "."),
                      Key(code: caps, main: "CAPS SHIFT", width: 2.35)]

    var all: [[Key]] = []
    all.append(first + letters(0) + [with(caps, " ", "BREAK", 1.6)])
    all.append(second + letters(1))
    all.append(third + letters(2) +
               [Key(code: SpectrumKey.enter, main: "ENTER",
                    width: is128 ? 1.75 : 1.8)])
    all.append(fourth + letters(3) + end)
    all.append(last)
    return all
  }

  var kind = KeyboardKind.spectrum48 {
    didSet {
      guard kind != oldValue else { return }
      releaseAll()
      setBackground()
      setNeedsLayout()
    }
  }
  /* What is between the keys */
  private var ground: UIColor { UIColor(rgb: kind.isOld ? 0x17181b : 0) }

  var over: Double? {
    didSet {
      guard over != oldValue else { return }
      setBackground()
      setNeedsDisplay()
    }
  }

  private func setBackground() {
    isOpaque = over == nil
    backgroundColor = over == nil ? ground : .clear
  }

  /* The letters can be read also when the keys are at their faintest */
  private var letters: CGFloat { 0.7 + CGFloat(over ?? 1) * 0.3 }

  /* area: where a touch is for the key; body: the key itself. The ENTER of
     the later machines has a second part in the row above. */
  private struct Place {
    let key: Key
    let area, body: CGRect
    var upperArea: CGRect?

    func contains(_ point: CGPoint) -> Bool {
      area.contains(point) || upperArea?.contains(point) ?? false
    }
  }
  private var places: [Place] = []

  /* The sizes below are for a keyboard of KeyboardKind.height; on the
     smaller iPads all of them are smaller */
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
  /* The pressed keys, by their place in the list */
  private var touched: [UITouch: (index: Int, key: Key)] = [:]
  /* How many of them press a key of the Spectrum: DELETE and CAPS SHIFT may
     be held together */
  private var pressed: [Int32: Int] = [:]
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
    setBackground()
    isMultipleTouchEnabled = true
    contentMode = .redraw
  }

  required init?(coder: NSCoder) { fatalError() }

  override func layoutSubviews() {
    super.layoutSubviews()
    places = []
    guard bounds.width > 0 && bounds.height > 0 else { return }
    if kind.isOld { layoutOld() } else { layoutLater() }
    setNeedsDisplay()
  }

  private func layoutOld() {
    let scale = bounds.height / KeyboardKind.height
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
        places.append(Place(
          key: key, area: area,
          body: CGRect(x: area.minX + 4 * scale, y: y + above,
                       width: area.width - 8 * scale, height: height)))
        x += area.width
      }
      y += whole
    }
    measure(scale)
  }

  /* What draws the keys of the 128K, +2 and +3 */
  private var later: LaterKeys?

  private func layoutLater() {
    let rows = KeyboardUIView.laterRows(kind)
    let unit = bounds.width / 13.6
    let height = bounds.height / 5
    for (row, keys) in rows.enumerated() {
      var x: CGFloat = 0
      for key in keys {
        let area = CGRect(x: x, y: CGFloat(row) * height,
                          width: key.width * unit, height: height)
        var place = Place(key: key, area: area, body: area)
        if key.code == SpectrumKey.enter {
          place.upperArea = CGRect(x: area.maxX - unit, y: area.minY - height,
                                   width: unit, height: height)
        }
        places.append(place)
        x += area.width
      }
    }
    later = LaterKeys(kind: kind, keys: rows.flatMap { $0 }, unit: unit,
                      height: height)
  }

  private func measure(_ scale: CGFloat) {
    var labels: [(String, CGFloat)] = [], words: [(String, CGFloat)] = []
    var signs: [(String, CGFloat)] = [], enter: [(String, CGFloat)] = []
    var space: [(String, CGFloat)] = []
    let full = Sizes()
    let letter = full.letter * scale
    for place in places {
      let key = place.key, body = place.body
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
          width(of: key.main, size: letter)
        if key.hasWord {
          words.append((key.symbol, beside))
        } else {
          signs.append((key.symbol, beside))
        }
      }
    }
    sizes = Sizes(scale: scale, letter: letter,
                  sign: fit(full.sign * scale, signs),
                  word: fit(full.word * scale, words),
                  enter: fit(full.enter * scale, enter),
                  space: fit(full.space * scale, space),
                  label: fit(full.label * scale, labels))
  }

  private func font(_ size: CGFloat) -> UIFont {
    UIFont.systemFont(ofSize: size, weight: .bold)
  }

  private func width(of text: String, size: CGFloat) -> CGFloat {
    (text as NSString).size(withAttributes: [.font: font(size)]).width
  }

  /* The largest size, up to the given one, at which each text fits its
     width */
  private func fit(_ size: CGFloat, _ texts: [(String, CGFloat)])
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
      .font: font(size),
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
  static let inks: [String: UIColor] = [
    "BLUE": UIColor(rgb: 0x3d8bff), "RED": red,
    "MAGENTA": UIColor(rgb: 0xe052d2), "GREEN": green,
    "CYAN": UIColor(rgb: 0x3fd8e0), "YELLOW": UIColor(rgb: 0xf6ec2e),
    "WHITE": .white, "BLACK": .black,
  ]

  private static let red = UIColor(rgb: 0xff3b36)
  private static let green = UIColor(rgb: 0x66db35)
  private var red: UIColor { KeyboardUIView.red }
  private var green: UIColor { KeyboardUIView.green }

  override func draw(_ rect: CGRect) {
    let touchedNow = Set(touched.values.map { $0.index })

    if let over = over {
      /* The picture can have the colours of the texts: something dark
         behind them, as strong as the keys */
      ground.withAlphaComponent(CGFloat(over) * 0.75).setFill()
      UIRectFill(bounds)
    } else if kind.isOld {
      drawRainbow()
    }

    for (index, place) in places.enumerated() {
      let down = touchedNow.contains(index) ||
        place.key.isShift && latched.contains(place.key.code)
      if kind.isOld {
        drawOld(place.key, place.body, down: down)
      } else {
        later?.draw(place.key, place.area, upper: place.upperArea, down: down,
                    over: over.map { CGFloat($0) })
      }
    }
  }

  /* The stripes of the 48K behind the keys, from the right edge to the
     bottom; over the picture they would only be in the way */
  private func drawRainbow() {
    let scale = sizes.scale
    /* Where they are at the top and at the bottom, from the right edge, and
       the width of one: measured on a photo of the machine */
    let top = bounds.maxX + 54 * scale, bottom = bounds.maxX - 97 * scale
    let wide = 16 * scale
    for (index, color) in [0xff3b2d, 0xfbb040, 0x5ecb2a, 0x1593e0]
      .enumerated() {
      let left = CGFloat(index) * wide
      let path = UIBezierPath()
      path.move(to: CGPoint(x: top + left, y: bounds.minY))
      path.addLine(to: CGPoint(x: top + left + wide, y: bounds.minY))
      path.addLine(to: CGPoint(x: bottom + left + wide, y: bounds.maxY))
      path.addLine(to: CGPoint(x: bottom + left, y: bounds.maxY))
      path.close()
      UIColor(rgb: UInt32(color)).setFill()
      path.fill()
    }
  }

  private func drawOld(_ key: Key, _ body: CGRect, down: Bool) {
    let scale = sizes.scale
    let height = KeyboardUIView.lineHeight * scale
    drawBody(body, down: down)

    let line = CGRect(x: body.minX + 2 * scale, y: body.minY - height,
                      width: body.width - 4 * scale, height: height)
    if key.isNumber {
      drawInk(key.above, in: line.offsetBy(dx: 0, dy: -height))
      if let arrow = Arrow(rawValue: key.keyword) {
        let size = sizes.label
        let flat = arrow == .left || arrow == .right
        drawArrow(arrow, in: CGRect(
          x: line.minX + 1, y: line.midY - size / 2,
          width: size * (flat ? 1.85 : 1.7), height: size))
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

  /* A rubber key in its hole: light at the top, dark at the bottom */
  private func drawBody(_ body: CGRect, down: Bool) {
    let scale = sizes.scale
    /* A pressed key is to be seen also when they are faint */
    let strength = CGFloat(over ?? 1)
    let hole = UIBezierPath(
      roundedRect: body.insetBy(dx: -1.5 * scale, dy: -1.5 * scale),
      cornerRadius: 8 * scale)
    Tone(0x040606).times(strength).color.setFill()
    hole.fill()

    let key = body.insetBy(dx: 1.5 * scale, dy: 1.5 * scale)
    let shape = UIBezierPath(roundedRect: key, cornerRadius: 6 * scale)
    let top = CGPoint(x: key.minX, y: key.minY)
    let bottom = CGPoint(x: key.minX, y: key.maxY)
    let tones: Tones = [(0, Tone(0x38616d)), (0.1, Tone(0x2b505b)),
                        (0.5, Tone(0x264852)), (0.88, Tone(0x22424b)),
                        (1, Tone(0x162d34))]
    paint(shape, tones.map { tone in
      (tone.place, (down ? tone.tone.lighter(0.4) : tone.tone)
         .times(down ? max(strength, 0.7) : strength))
    }, top, bottom)
    let edge = over == nil ? 1 : 0.3 + strength * 0.4
    paint(shape, [(0, Tone(0x7fa3ad, 0.9 * edge)),
                  (0.35, Tone(0x5d7d86, 0.55 * edge)),
                  (1, Tone(0x5d7d86, 0.3 * edge))], top, bottom, line: 1)
  }

  /* The arrows above 5 to 8, in outline as on the 48K; those of the font are
     too small */
  private enum Arrow: String {
    case left = "⇦", down = "⇩", up = "⇧", right = "⇨"
  }

  private func drawArrow(_ arrow: Arrow, in box: CGRect) {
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
      let place = CGPoint(x: box.minX + x * box.width,
                          y: box.minY + y * box.height)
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
    path.lineWidth = max(1.2, sizes.label * 0.12)
    path.stroke()
  }

  /* The name of a colour in that colour */
  private func drawInk(_ name: String, in line: CGRect) {
    if name == "BLACK" {
      /* On white, or it couldn't be seen */
      let width = self.width(of: name, size: sizes.label)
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
    if key.code == SpectrumKey.space {
      write(key.keyword, in: line(0.3, of: inner), size: sizes.word * 0.85,
            color: .white)
      write(key.main, in: line(0.66, of: inner), size: sizes.space,
            color: .white)
      return
    }
    let lines = key.main.split(separator: " ").map(String.init)
    let size = key.code == SpectrumKey.enter ? sizes.enter : sizes.word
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

    if key.main == "0" {
      let x = inner.minX + width(of: key.main, size: sizes.letter) / 2
      let high = sizes.letter * 0.3, y = inner.midY
      let path = UIBezierPath()
      path.move(to: CGPoint(x: x - high * 0.52, y: y + high))
      path.addLine(to: CGPoint(x: x + high * 0.52, y: y - high))
      UIColor(white: 1, alpha: letters).setStroke()
      path.lineWidth = sizes.letter * 0.075
      path.stroke()
    }

    let half = (inner.height * 0.18).rounded()
    drawGraphic(key, x: inner.maxX - 2 * half - 1,
                y: inner.minY + 4 * sizes.scale, half: half)
    if key.symbol == "_" {
      /* Longer than that of the font, as on the machine */
      let wide = inner.width * 0.36, high = 3 * sizes.scale
      red.withAlphaComponent(letters).setFill()
      UIRectFill(CGRect(x: inner.maxX - wide - 2 * sizes.scale,
                        y: inner.minY + inner.height * 0.71 - high / 2,
                        width: wide, height: high))
      return
    }
    write(key.symbol, in: line(0.71, of: inner), size: sizes.sign,
          color: red, align: .right)
  }

  /* The graphic character of the number keys; half: that of its width */
  private func drawGraphic(_ key: Key, x: CGFloat, y: CGFloat,
                           half: CGFloat) {
    let value = key.main.first!.wholeNumberValue ?? 0
    if (1...8).contains(value) {
      /* The bits of the character: top right, top left, bottom right, bottom
         left; 8 has none of them. The ink is the key, the paper is white. */
      /* On whole points, or a line can be seen between the quarters */
      let box = CGRect(x: x.rounded(), y: y.rounded(),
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

  private func press(_ code: Int32) {
    pressed[code, default: 0] += 1
    if pressed[code] == 1 { fuse_ios_spectrum_key(code, 1) }
  }

  private func release(_ code: Int32) {
    guard let count = pressed[code] else { return }
    pressed[code] = count > 1 ? count - 1 : nil
    if count == 1 { fuse_ios_spectrum_key(code, 0) }
  }

  private func press(_ key: Key) {
    if let shift = key.shift { press(shift) }
    press(key.code)
  }

  private func release(_ key: Key) {
    release(key.code)
    if let shift = key.shift { release(shift) }
  }

  override func touchesBegan(_ touches: Set<UITouch>, with event: UIEvent?) {
    for touch in touches {
      let point = touch.location(in: self)
      guard let index = places.firstIndex(where: { $0.contains(point) }) else {
        continue
      }
      let key = places[index].key
      if key.isShift {
        if latched.remove(key.code) != nil {	// the second tap lets it go
          release(key.code)
          continue
        }
        usedShift = false
      } else {
        usedShift = true
      }
      touched[touch] = (index, key)
      press(key)
      KeyFeedback.shared.press()
    }
    setNeedsDisplay()
  }

  override func touchesEnded(_ touches: Set<UITouch>, with event: UIEvent?) {
    for touch in touches {
      guard let key = touched.removeValue(forKey: touch)?.key else { continue }
      if key.isShift && !usedShift && sticky != .off &&
          !latched.contains(key.code) {
        latched.insert(key.code)
        /* Both shifts: extended mode, nothing to wait for */
        if latched == KeyboardUIView.shifts { releaseLatched() }
      } else {
        release(key)
        if !key.isShift && sticky == .nextKey { releaseLatched() }
      }
    }
    setNeedsDisplay()
  }

  override func touchesCancelled(_ touches: Set<UITouch>,
                                 with event: UIEvent?) {
    for touch in touches {
      if let key = touched.removeValue(forKey: touch)?.key { release(key) }
    }
    setNeedsDisplay()
  }

  private func releaseLatched() {
    for code in latched { release(code) }
    latched = []
  }

  private func releaseAll() {
    for (_, key) in touched.values { release(key) }
    touched = [:]
    releaseLatched()
  }

  override func willMove(toWindow window: UIWindow?) {
    super.willMove(toWindow: window)
    if window == nil { releaseAll() }
  }
}
