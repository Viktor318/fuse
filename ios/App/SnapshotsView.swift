/* SnapshotsView.swift: The saved snapshots, to load or to delete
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

struct SnapshotsView: View {
  @EnvironmentObject private var emulator: Emulator
  @Environment(\.dismiss) private var dismiss
  /* Set to look for a file elsewhere, after this window has gone */
  @Binding var browse: Bool
  @State private var files: [SnapshotFile] = []

  var body: some View {
    NavigationStack {
      List {
        ForEach(files) { file in
          Button {
            emulator.open(file.url)
            dismiss()
          } label: {
            VStack(alignment: .leading, spacing: 2) {
              Text(file.name)
              Text(file.date, format: .dateTime.year().month().day()
                     .hour().minute())
                .font(.footnote)
                .foregroundColor(.secondary)
            }
            .frame(maxWidth: .infinity, minHeight: 44, alignment: .leading)
            .contentShape(Rectangle())
          }
          .buttonStyle(.plain)
          .swipeActions {
            Button(T("Delete"), role: .destructive) { delete(file) }
          }
        }
      }
      .overlay {
        if files.isEmpty {
          Text(T("No saved snapshots")).foregroundColor(.secondary)
        }
      }
      .navigationTitle(T("Snapshots"))
      .toolbar {
        ToolbarItem(placement: .cancellationAction) {
          Button(T("Cancel")) { dismiss() }
        }
        ToolbarItem(placement: .primaryAction) {
          Button(T("Browse…")) {
            browse = true
            dismiss()
          }
        }
      }
    }
    .environment(\.locale, Locale(identifier: hungarian ? "hu" : "en"))
    .onAppear { files = SnapshotFile.saved() }
  }

  private func delete(_ file: SnapshotFile) {
    do {
      try FileManager.default.removeItem(at: file.url)
      files.removeAll { $0.id == file.id }
    } catch {
      files = SnapshotFile.saved()
    }
  }
}

private struct SnapshotFile: Identifiable {
  let url: URL
  let date: Date
  var id: String { url.path }
  var name: String { url.deletingPathExtension().lastPathComponent }

  /* The newest first; the older versions saved them in the folder of the
     application itself */
  static func saved() -> [SnapshotFile] {
    let kinds: Set<String> = ["szx", "z80", "sna", "sp"]
    let urls = [Emulator.snapshots, Emulator.documents].flatMap { folder in
      (try? FileManager.default.contentsOfDirectory(
        at: folder, includingPropertiesForKeys: [.contentModificationDateKey],
        options: .skipsHiddenFiles)) ?? []
    }
    return urls
      .filter { kinds.contains($0.pathExtension.lowercased()) }
      .map { url in
        let values = try? url.resourceValues(
          forKeys: [.contentModificationDateKey])
        return SnapshotFile(
          url: url, date: values?.contentModificationDate ?? .distantPast)
      }
      .sorted { $0.date > $1.date }
  }
}
