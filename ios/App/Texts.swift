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
  "Load snapshot": "Pillanatkép betöltése",
  "Load BASIC text": "BASIC szöveg betöltése",
  "Save BASIC as text": "BASIC mentése szövegként",
  "Open a file": "Fájl megnyitása",
  "Remove the cartridge": "Kártya kivétele",
  "Recent files": "Legutóbbi fájlok",
  "Clear the list": "Lista törlése",
  "The file is no longer there: %@": "A fájl már nincs ott: %@",
  "Snapshots": "Pillanatképek",
  "No saved snapshots": "Nincs mentett pillanatkép",
  "Browse…": "Tallózás…",
  "Delete": "Törlés",
  "Reset": "Újraindítás",
  "Hard reset": "Hidegindítás",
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
  "Settings…": "Beállítások…",
  "Settings": "Beállítások",
  "Done": "Kész",
  "General": "Általános",
  "Picture": "Kép",
  "Sound": "Hang",
  "Continue where I left off": "Folytatás ott, ahol abbahagytad",
  "Keep the screen on": "Képernyő ébren tartása",
  "Translucent menus": "Áttetsző menük",
  "Restore the defaults": "Alapértékek visszaállítása",
  "Restore the defaults?": "Visszaállítod az alapértékeket?",
  "Size of the border": "Keret mérete",
  "Whole": "Teljes",
  "Sharp pixels": "Éles képpontok",
  "With sharp pixels every pixel has the same size, so the letters are even; the picture may be a little smaller than the space for it.":
    "Éles képpontokkal minden képpont egyforma méretű, ezért a betűk egyenletesek. A kép ilyenkor kicsit kisebb lehet a rendelkezésre álló helynél.",
  "Narrow": "Keskeny",
  "Volume of the speaker": "Hangszóró hangereje",
  "Volume of the AY": "AY hangereje",
  "AY stereo": "AY sztereó",
  "Mono": "Monó",
  "Current keyboard": "Aktuális billentyűzet",
  "Default keyboard": "Alapértelmezett billentyűzet",
  "Automatic": "Automatikus",
  "Automatic: the keyboard of the machine. If there is none for it, the default one is shown.":
    "Automatikus: a géphez illő billentyűzet. Ha a géphez nincs saját, akkor az alapértelmezett jelenik meg.",
  "Strength of the keys on the picture": "Gombok erőssége a képen",
  "Sticky SHIFT keys": "Beragadó SHIFT gombok",
  "Until the next key": "A következő gombig",
  "Continuously": "Folyamatosan",
  "CAPS SHIFT and SYMBOL SHIFT have to be held, as on the Spectrum.":
    "A CAPS SHIFT és a SYMBOL SHIFT gombot nyomva kell tartani, mint az eredeti Spectrumon.",
  "After a tap the SHIFT key stays down until it is tapped again.":
    "A SHIFT gomb egy koppintás után addig marad lenyomva, amíg újra meg nem érinted.",
  "After a tap the SHIFT key stays down until the next key.":
    "A SHIFT gomb egy koppintás után a következő gomb megnyomásáig marad lenyomva.",
  "Click when a key is pressed": "Kattanás gombnyomáskor",
  "Volume of the click": "Kattanás hangereje",
  "Vibration when a key is pressed": "Rezgés gombnyomáskor",
  "Strength of the vibration": "Rezgés erőssége",
  "Type": "Típusa",
  "Size on the screen": "Mérete a képernyőn",
  "Strength on the screen": "Erőssége a képernyőn",
  "At the start": "Induláskor",
  "The last one used": "Legutóbb választott",
  "A saved session starts with its own machine.":
    "Folytatáskor az elmentett gép indul el.",
  "Speed": "Sebesség",
  "Automatic loading": "Automatikus betöltés",
  "Fast loading": "Gyorstöltés",
  "Sound of loading": "Betöltés hangja",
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
  "Fuse for the iPad": "Fuse iPadre",
  "Version %@": "%@ változat",
  "Application": "Alkalmazás",
  "Fuse engine": "Fuse mag",
  "Built": "Összeállítás",
  "System": "Rendszer",
  "Copy these data": "Adatok másolása",
  "Copied": "Másolva",
  "Source code": "Forráskód",
  "Licence": "Licenc",
  "The ROM images are the copyright of their owners; Amstrad allows distributing those of the Spectrum with emulators.":
    "A ROM-ok a tulajdonosaik szerzői jogvédelme alatt állnak; a Spectruméit az Amstrad engedélyével lehet emulátorokkal terjeszteni.",
]

func T(_ english: String) -> String {
  hungarian ? texts[english] ?? english : english
}
