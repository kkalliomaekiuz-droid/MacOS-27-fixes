#!/bin/bash
# Packt jede App in eine eigene gestaltete DMG: dmg.sh <zielordner>   (vorher bauen.sh laufen lassen)
set -eu; ZO="$(cd "$1" && pwd)"; cd "$(dirname "$0")"; Q="$(cd ../.. && pwd)"; A="$(mktemp -d "${TMPDIR:-/tmp}/mac27dmg.XXXXXX")"
swiftc -O -o "$A/hg" hintergrund.swift & h=$!; swiftc -o "$A/sym" ../symbol.swift & s=$!; clang -o "$A/alias" alias.m -framework CoreServices; wait $h; wait $s; O="$A"
packe() { # name zeile farbe1 farbe2
[ -d "$Q/$1.app" ] || return 0; local V="$1" Z="$ZO/$1.dmg" m="/Volumes/$1"; A="$O/$1"; mkdir "$A"; [ ! -e "$m" ] || { echo "$m ist schon geoeffnet"; exit 1; }; [ ! -e "$Z" ] || { echo "$Z gibt es schon"; exit 1; }
"$O/hg" "$A/1.png" 1 "Drag $V to Applications" "$2"; "$O/hg" "$A/2.png" 2 "Drag $V to Applications" "$2"; tiffutil -cathidpicheck "$A/1.png" "$A/2.png" -out "$A/bg.tiff" 2>/dev/null >&2; "$O/sym" externaldrive.fill "$3" "$4" "$A/v.iconset"; iconutil -c icns -o "$A/v.icns" "$A/v.iconset"
hdiutil create -quiet -size 24m -fs HFS+ -volname "$V" -layout NONE "$A/rw.dmg"; hdiutil attach -quiet -nobrowse -noautoopen "$A/rw.dmg"; trap "hdiutil detach -quiet '$m' 2>/dev/null || true" EXIT
cp -R "$Q/$V.app" "$m/"; codesign -v --deep --strict "$m/$V.app"; ln -s /Applications "$m/Applications"; mkdir "$m/.background"; cp "$A/bg.tiff" "$m/.background/bild.tiff"
"$O/alias" "$m/.background/bild.tiff" "$A/alias.dat"; python3 dsstore.py "$A/alias.dat" "$m/.DS_Store" 680 468 112 "$V.app=200,196" "Applications=480,196"
cp "$A/v.icns" "$m/.VolumeIcon.icns"; xattr -wx com.apple.FinderInfo 0000000000000000040000000000000000000000000000000000000000000000 "$m"; rm -rf "$m/.fseventsd"; sync
hdiutil detach -quiet "$m"; trap - EXIT; hdiutil convert -quiet "$A/rw.dmg" -format UDZO -imagekey zlib-level=9 -o "$Z"; hdiutil verify -quiet "$Z"
osascript -l JavaScript -e 'ObjC.import("AppKit"); function run(a) { return $.NSWorkspace.sharedWorkspace.setIconForFileOptions($.NSImage.alloc.initWithContentsOfFile(a[0]), a[1], 0) }' "$A/v.icns" "$Z" >/dev/null
echo "gebaut: $Z ($(du -h "$Z" | cut -f1))"; }
packe "Mac27 Polaris" "Open it in macOS 26 Tahoe. Use this app first." FF7A59 C4242B
packe "MacOS 27 fixes" "Open it in macOS 26 Tahoe, after Mac27 Polaris." 4FA8FF 1B5FD9
