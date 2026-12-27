/* FuseApp.swift: The iPad application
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

@main
struct FuseApp: App {
  @StateObject private var emulator = Emulator()
  @Environment(\.scenePhase) private var phase

  /* The simulator can't be turned from a script: --landscape draws the
     landscape window lying on its side, for the pictures of the test */
  @ViewBuilder private var root: some View {
    if ProcessInfo.processInfo.arguments.contains("--landscape") {
      GeometryReader { window in
        ContentView()
          .frame(width: window.size.height, height: window.size.width)
          .rotationEffect(.degrees(90))
          .position(x: window.size.width / 2, y: window.size.height / 2)
      }
    } else {
      ContentView()
    }
  }

  var body: some Scene {
    WindowGroup {
      root
        .environmentObject(emulator)
        .onAppear { emulator.start() }
        .onOpenURL { emulator.open($0) }
    }
    .onChange(of: phase) { _, now in
      emulator.setActive(now == .active)
      if now == .background { emulator.saveSession() }
    }
  }
}
