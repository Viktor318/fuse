/* Texts.swift: The Hungarian texts of the application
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

let hungarian = Locale.preferredLanguages.first?.hasPrefix("hu") ?? false

/* The words are those of the shared glossary of the Hungarian editions */
private let texts: [String: String] = [
  "Open": "Megnyitás",
  "Machine": "Gép",
  "Keyboard": "Billentyűzet",
  "Joystick": "Joystick",
  "Pause": "Szünet",
  "Continue": "Folytatás",
  "Paused": "Szünet",
  "Tape": "Kazetta",
  "Play / Stop": "Lejátszás / Leállítás",
  "Rewind": "Visszatekerés",
  "Save snapshot": "Pillanatkép mentése",
  "Load snapshot…": "Pillanatkép betöltése…",
  "Snapshots": "Pillanatképek",
  "No saved snapshots": "Nincs mentett pillanatkép",
  "Browse…": "Tallózás…",
  "Delete": "Törlés",
  "Reset": "Újraindítás",
  "Hard reset": "Hidegindítás",
  "Joystick type": "Joystick típusa",
  "Cursor": "Kurzor",
  "None": "Nincs",
  "Smooth picture": "Simított kép",
  "Keyboard on the picture": "Billentyűzet a képre",
  "Keyboard below the picture": "Billentyűzet a kép alá",
  "Strength of the keys": "Gombok erőssége",
  "Keyboard to the top": "Billentyűzet felülre",
  "Keyboard to the bottom": "Billentyűzet alulra",
  "Full screen": "Teljes képernyő",
  "Leave full screen": "Kilépés a teljes képernyőből",
  "About": "Névjegy",
  "OK": "OK",
  "Cancel": "Mégse",
  "Discard": "Elvetés",
  "More": "Egyebek",
  "Error": "Hiba",
  "Unsaved changes":
    "Mentetlen módosítások",
  "The changes of the tape or disk in the machine will be lost.":
    "A gépben lévő kazetta vagy lemez módosításai elvesznek.",
  "Snapshot saved: %@": "Pillanatkép elmentve: %@",
  "The file couldn't be read: %@": "A fájl nem olvasható: %@",
  "The emulator couldn't start: %@": "Az emulátor nem indult el: %@",
  "Hungarian edition for the iPad, test version":
    "Magyar kiadás iPadre, próbaváltozat",
  "Free software under the GNU General Public License, version 2 or later, without any warranty.":
    "Szabad szoftver a GNU General Public License 2-es vagy újabb változata szerint, mindenféle garancia nélkül.",
  "Source code": "Forráskód",
  "Licence": "Licenc",
  "The ROM images are the copyright of their owners; Amstrad allows distributing those of the Spectrum with emulators.":
    "A ROM-ok a tulajdonosaik szerzői jogvédelme alatt állnak; a Spectruméit az Amstrad engedélyével lehet emulátorokkal terjeszteni.",
]

func T(_ english: String) -> String {
  hungarian ? texts[english] ?? english : english
}
