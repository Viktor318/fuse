# Fuse iPadre – magyar kiadás (próbaváltozat)

A magyar Windows-kiadással közös magra épülő iPad-alkalmazás. Az `ios`
ágon készül.

## Felépítés

- `build-core.sh`: a Fuse magját és a libspectrumot fordítja iOS-re
  (`iphoneos`) vagy a szimulátorra (`iphonesimulator`); az eredmény a
  `build/<sdk>/libfusecore.a`.
- `engine/`: C-réteg a mag és az alkalmazás között. A mag külön szálon fut
  az upstream beágyazási felületén (`fuse-host.h`) át.
- `App/`: a SwiftUI-alkalmazás.
- `project.yml`: ebből készíti az Xcode-projektet az `xcodegen`.
- `test/`: próba az iPad-szimulátorban.

## Fordítás

A GitHubon az *Actions > iPad* munkafolyamat minden feltöltéskor lefut; a
kész, aláíratlan alkalmazás a futás lapján, a *Fuse-iPad* csomagban van.

Macen, Xcode-dal:

    brew install automake libtool pkg-config xcodegen
    ios/build-core.sh iphoneos
    cd ios && xcodegen generate && open Fuse.xcodeproj

## Telepítés iPadre Windowsról

Az aláíratlan `.ipa` fájlt egy sideload program (például a Sideloadly vagy
az AltStore) írja alá a saját Apple-fiókoddal. Ingyenes fiókkal az aláírás
7 napig érvényes, utána meg kell ismételni; az iPaden be kell kapcsolni a
Fejlesztői módot (Beállítások > Adatvédelem és biztonság).

Az alkalmazáshoz iPadOS 17.4 vagy újabb kell.
