/* RecentFiles.swift: The files opened last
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

struct RecentFile: Codable, Identifiable, Equatable {
  /* In the folder of the application: the path from there, because the
     folder itself moves when the application is updated */
  let path: String
  /* Elsewhere: this is what gives the right to read it again */
  let bookmark: Data?
  let basic: Bool

  var id: String { path }
  var name: String { (path as NSString).lastPathComponent }

  /* To be called while the file may be read */
  init?(_ url: URL, basic: Bool) {
    self.basic = basic
    if let inside = Emulator.pathInDocuments(url) {
      path = inside
      bookmark = nil
    } else {
      guard let data = try? url.bookmarkData() else { return nil }
      path = url.standardizedFileURL.path
      bookmark = data
    }
  }

  /* nil if it is no longer there */
  var url: URL? {
    guard let bookmark = bookmark else {
      let url = Emulator.documents.appendingPathComponent(path)
      return FileManager.default.fileExists(atPath: url.path) ? url : nil
    }
    var old = false
    return try? URL(resolvingBookmarkData: bookmark,
                    bookmarkDataIsStale: &old)
  }
}

enum RecentFiles {
  static let most = 8
  private static let key = "recentFiles"

  static func load() -> [RecentFile] {
    guard let data = UserDefaults.standard.data(forKey: key) else {
      return []
    }
    return (try? JSONDecoder().decode([RecentFile].self, from: data)) ?? []
  }

  static func save(_ files: [RecentFile]) {
    UserDefaults.standard.set(try? JSONEncoder().encode(files), forKey: key)
  }
}
