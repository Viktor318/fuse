/* BasicText.swift: A BASIC program as a text file, to be saved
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
import UniformTypeIdentifiers

extension UTType {
  static let basicText = UTType(importedAs: "hu.viktor318.fuse.basic-text")
}

struct BasicText: FileDocument {
  static let readableContentTypes: [UTType] = [.basicText]

  /* What can be chosen to load; another application may have a type of its
     own for .bas */
  static let loadable: [UTType] =
    [.basicText, .plainText, UTType(filenameExtension: "bas")]
      .compactMap { $0 }

  static func isText(_ url: URL) -> Bool {
    ["bas", "txt"].contains(url.pathExtension.lowercased())
  }

  let data: Data

  init(data: Data) { self.data = data }
  init(configuration: ReadConfiguration) throws {
    data = configuration.file.regularFileContents ?? Data()
  }
  func fileWrapper(configuration: WriteConfiguration) throws -> FileWrapper {
    FileWrapper(regularFileWithContents: data)
  }
}
