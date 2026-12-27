/* JoystickView.swift: The joystick on the screen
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

/* fuse_host_joystick_button */
private enum Button: Int32 {
  case left, right, up, down, fire
}

/* The directions on the left, fire on the right */
struct JoystickView: UIViewRepresentable {
  let size: Double
  let strength: Double
  /* At least this much is free below fire */
  var below: CGFloat = 0

  func makeUIView(context: Context) -> JoystickUIView { JoystickUIView() }
  func updateUIView(_ view: JoystickUIView, context: Context) {
    view.size = size
    view.strength = strength
    view.below = below
  }
}

final class JoystickUIView: UIView {
  /* 1 is the normal size */
  var size = 1.0 { didSet { if size != oldValue { setNeedsDisplay() } } }
  /* From 0 to 1 */
  var strength = 0.5 {
    didSet { if strength != oldValue { setNeedsDisplay() } }
  }

  var below: CGFloat = 0 {
    didSet { if below != oldValue { setNeedsDisplay() } }
  }

  private var pressed = Set<Button>()
  private var directions: UITouch?
  private var fires = Set<UITouch>()

  override init(frame: CGRect) {
    super.init(frame: frame)
    backgroundColor = .clear
    isMultipleTouchEnabled = true
    contentMode = .redraw
  }

  required init?(coder: NSCoder) { fatalError() }

  private var radius: CGFloat { min(bounds.height / 2 - 8, 110 * CGFloat(size)) }
  /* The two are always at the same height */
  private var middle: CGFloat {
    bounds.maxY - max(radius + 8, radius * 0.7 + below)
  }
  private var stick: CGPoint { CGPoint(x: radius + 24, y: middle) }
  private var fire: CGPoint {
    CGPoint(x: bounds.maxX - radius * 0.7 - 24, y: middle)
  }

  /* Touches elsewhere are for the view below */
  override func point(inside point: CGPoint, with event: UIEvent?) -> Bool {
    hypot(point.x - stick.x, point.y - stick.y) < radius * 1.3 ||
      hypot(point.x - fire.x, point.y - fire.y) < radius
  }

  override func draw(_ rect: CGRect) {
    let line = UIColor(white: 1, alpha: 0.15 + 0.6 * CGFloat(strength))
    line.setStroke()

    let circle = UIBezierPath(arcCenter: stick, radius: radius,
                              startAngle: 0, endAngle: 2 * .pi,
                              clockwise: true)
    UIColor(white: 0.5, alpha: 0.05 + 0.4 * CGFloat(strength)).setFill()
    circle.fill()
    circle.lineWidth = 2
    circle.stroke()

    let arrows: [(Button, CGFloat)] =
      [(.right, 0), (.down, .pi / 2), (.left, .pi), (.up, -.pi / 2)]
    for (button, angle) in arrows {
      let point = { (distance: CGFloat, turn: CGFloat) in
        CGPoint(x: self.stick.x + cos(angle + turn) * distance * self.radius,
                y: self.stick.y + sin(angle + turn) * distance * self.radius)
      }
      let arrow = UIBezierPath()
      arrow.move(to: point(0.88, 0))
      arrow.addLine(to: point(0.6, 0.35))
      arrow.addLine(to: point(0.6, -0.35))
      arrow.close()
      (pressed.contains(button) ? UIColor.white : line).setFill()
      arrow.fill()
    }

    let button = UIBezierPath(arcCenter: fire, radius: radius * 0.7,
                              startAngle: 0, endAngle: 2 * .pi,
                              clockwise: true)
    UIColor(red: 0.85, green: 0.1, blue: 0.1,
            alpha: pressed.contains(.fire)
              ? 0.9 : 0.1 + 0.6 * CGFloat(strength)).setFill()
    button.fill()
    button.lineWidth = 2
    button.stroke()
  }

  private func update() {
    var now = Set<Button>()
    if let touch = directions {
      let point = touch.location(in: self)
      let x = point.x - stick.x, y = point.y - stick.y
      if hypot(x, y) > radius * 0.2 {
        /* Eight directions of the same size: tan 22.5° */
        if abs(x) > abs(y) * 0.414 { now.insert(x < 0 ? .left : .right) }
        if abs(y) > abs(x) * 0.414 { now.insert(y < 0 ? .up : .down) }
      }
    }
    if !fires.isEmpty { now.insert(.fire) }

    for button in pressed.subtracting(now) {
      fuse_ios_joystick(button.rawValue, 0)
    }
    for button in now.subtracting(pressed) {
      fuse_ios_joystick(button.rawValue, 1)
    }
    if now != pressed {
      if !now.subtracting(pressed).isEmpty { KeyFeedback.shared.press() }
      pressed = now
      setNeedsDisplay()
    }
  }

  override func touchesBegan(_ touches: Set<UITouch>, with event: UIEvent?) {
    for touch in touches {
      if touch.location(in: self).x < bounds.midX {
        directions = touch
      } else {
        fires.insert(touch)
      }
    }
    update()
  }

  override func touchesMoved(_ touches: Set<UITouch>, with event: UIEvent?) {
    update()
  }

  override func touchesEnded(_ touches: Set<UITouch>, with event: UIEvent?) {
    if let touch = directions, touches.contains(touch) { directions = nil }
    fires.subtract(touches)
    update()
  }

  override func touchesCancelled(_ touches: Set<UITouch>,
                                 with event: UIEvent?) {
    touchesEnded(touches, with: event)
  }

  override func willMove(toWindow window: UIWindow?) {
    super.willMove(toWindow: window)
    if window == nil {
      directions = nil
      fires = []
      update()
    }
  }
}
