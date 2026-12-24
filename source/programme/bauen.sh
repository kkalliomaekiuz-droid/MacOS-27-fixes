#!/bin/bash
# Rebuilds the helper programs into ../dateien
set -eu; cd "$(dirname "$0")"; Z=../dateien
clang -arch x86_64 -mmacosx-version-min=26.0 -O1 -Wno-everything -o $Z/dockdienste dockdienste.c; codesign -f -s - --entitlements dockdienste.entitlements $Z/dockdienste
clang -arch x86_64 -mmacosx-version-min=26.0 -O1 -fobjc-arc -dynamiclib -framework AppKit -framework QuartzCore -install_name @executable_path/dockbruecke.dylib -o $Z/dockbruecke.dylib dockbruecke.m; codesign -f -s - $Z/dockbruecke.dylib
clang -arch x86_64 -mmacosx-version-min=26.0 -O1 -Wno-everything -dynamiclib -lobjc -lffi -install_name /Library/NullMoth/lib/rbdest.dylib -o $Z/rbdest.dylib uebersetzerhilfe.c; codesign -f -s - $Z/rbdest.dylib
swiftc -target x86_64-apple-macos26.0 -O -enable-library-evolution -module-name SpatialPreview -emit-library -Xlinker -install_name -Xlinker /Library/NullMoth/lib/spatialvorschau.dylib -o $Z/spatialvorschau.dylib SpatialPreview.swift; codesign -f -s - $Z/spatialvorschau.dylib
clang -arch x86_64 -mmacosx-version-min=26.0 -O1 -o $Z/Mac27Dock Mac27Dock.c; codesign -f -s - -i com.mac27.dock $Z/Mac27Dock
