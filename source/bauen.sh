#!/bin/bash
# Baut die Apps, deren Dateien hier liegen, neu nach ../  (braucht Apples Befehlszeilenwerkzeuge; die fertigen Apps brauchen sie nicht)
set -eu; cd "$(dirname "$0")"; A="$(mktemp -d "${TMPDIR:-/tmp}/mac27bau.XXXXXX")"; Z="$(cd .. && pwd)"
clang -arch x86_64 -mmacosx-version-min=14.0 -O2 -Wall -Wno-missing-braces -lcompression -o "$A/werk" werk.c & swiftc -parse-as-library -swift-version 5 -O -target x86_64-apple-macos14.0 -o "$A/app" App.swift & swiftc -o "$A/symbol" symbol.swift & wait %1; wait %2; wait %3
app() { # name kennung json motor symbol farbe1 farbe2
  [ -f "$3" ] || return 0; local v=1.4 b=6 name="$1" a="$A/$1.app" r; r="$a/Contents/Resources"; mkdir -p "$a/Contents/MacOS" "$r/dateien"; cp "$A/app" "$a/Contents/MacOS/Mac27"; cp "$A/werk" gemeinsam.sh "$4" "$r/"; cp "$3" "$r/app.json"
  "$A/symbol" "$5" "$6" "$7" "$A/$3.iconset"; iconutil -c icns -o "$r/AppIcon.icns" "$A/$3.iconset"
  cat > "$a/Contents/Info.plist" <<P
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict><key>CFBundleExecutable</key><string>Mac27</string><key>CFBundleIdentifier</key><string>$2</string><key>CFBundleName</key><string>$1</string><key>CFBundleDisplayName</key><string>$1</string><key>CFBundlePackageType</key><string>APPL</string><key>CFBundleShortVersionString</key><string>$v</string><key>CFBundleVersion</key><string>$b</string><key>CFBundleIconFile</key><string>AppIcon</string><key>CFBundleDevelopmentRegion</key><string>en</string><key>LSMinimumSystemVersion</key><string>14.0</string><key>NSHighResolutionCapable</key><true/></dict></plist>
P
  shift 7; for f in "$@"; do cp "dateien/$f" "$r/dateien/"; case "$f" in *.plist|*.liste|*.js|rb-cpu-default|schalter.sh) chmod 644 "$r/dateien/$f";; *) chmod 755 "$r/dateien/$f";; esac; done; if [ -f "$r/dateien/treiber.liste" ]; then cp -R differenzen "$r/"; fi
  xattr -cr "$a"; codesign -f -s - "$r/werk"; codesign -f -s - "$a"; codesign -v --deep --strict "$a"
  [ ! -e "$Z/$name.app" ] || mv "$Z/$name.app" "$A/alt-$name.app"; mv "$a" "$Z/$name.app"; echo "gebaut: $Z/$name.app ($(du -sh "$Z/$name.app" | cut -f1))"; }
app "MacOS 27 fixes" com.mac27.oberflaeche oberflaeche.json motor-oberflaeche.sh dock.rectangle 4FA8FF 1B5FD9 dockdienste symbole.sh rbdest.dylib spatialvorschau.dylib rb-cpu-default MenuBar.plist com.mac27.dockdienste.plist com.mac27.symbole-system.plist com.mac27.symbole.plist Mac27Dock Mac27Dock-Info.plist dockbruecke.dylib
app "Mac27 Polaris" com.mac27.polaris polaris.json motor-polaris.sh cpu FF7A59 C4242B treiber.liste freigeben schalter.sh displaypolicyd-start.sh farbmodus.sh farbmodus.js rbdest.dylib com.mac27.displaypolicyd.plist com.mac27.farbmodus.plist
