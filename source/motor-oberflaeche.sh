#!/bin/bash
# App "MacOS 27 fixes": Dock-Rechtsklick, Menueleiste, Symbole, Kontrollzentrum, Finder und Vorschau
. "$(dirname "$0")/gemeinsam.sh"
ALLE="dock menue symbole finder vorschau"
HX=Contents/XPCServices/DockHelper.xpc/Contents; TD=/System/Library/CoreServices/Dock.app/$HX
dock_gut() { codesign -v --deep "$D/Mac27Dock.app" 2>/dev/null && gleich "$F/dockbruecke.dylib" "$D/Mac27Dock.app/$HX/MacOS/dockbruecke.dylib"; }
dienst_an() { ordner "$D"; ein "$F/dockdienste" "$D/dockdienste" 755; ein "$F/com.mac27.dockdienste.plist" "$LD/com.mac27.dockdienste.plist" 644; }
status_dock() { z gleich "$F/dockdienste" "$D/dockdienste"; z gleich "$F/com.mac27.dockdienste.plist" "$LD/com.mac27.dockdienste.plist"; zk dock_gut; stand dock $J $G; }
installieren_dock() {
  dienst_an; if [ $NEU = 0 ] && dock_gut; then return 0; fi
  # Apples Dock-Menue kommt vom Tahoe dieses Rechners, die App selbst enthaelt keine Apple-Dateien
  local a; a="$(mktemp -d "${TMPDIR:-/private/tmp}/mac27-dock.XXXXXX")/Mac27Dock.app" || ab "cannot create a work folder"; mkdir -p "$a/Contents/MacOS" "$a/$HX/MacOS" || ab "cannot create a work folder"
  cp -X "$F/Mac27Dock" "$a/Contents/MacOS/Mac27Dock" && cp -X "$F/Mac27Dock-Info.plist" "$a/Contents/Info.plist" && cp -RX "$TD/Resources" "$a/$HX/" && cp -X "$TD/Info.plist" "$a/$HX/Info.plist" || ab "cannot read the Dock menu of Tahoe"
  plutil -replace LSMinimumSystemVersion -string 26.0 "$a/$HX/Info.plist"
  "$W" duenn "$TD/MacOS/DockHelper" "$a/$HX/MacOS/DockHelper" && "$W" ladebefehl "$a/$HX/MacOS/DockHelper" @executable_path/dockbruecke.dylib && cp -X "$F/dockbruecke.dylib" "$a/$HX/MacOS/" || ab "cannot adapt the Dock menu of Tahoe"
  codesign -f -s - "$a/${HX%/Contents}" 2>/dev/null && codesign -f -s - "$a" 2>/dev/null && codesign -v --deep "$a" || ab "signing the Dock menu failed"
  /usr/bin/ditto --noextattr "$a" "$D/Mac27Dock.app.neu-$S" || ab "copying failed"; [ -z "$OWN" ] || chown -R root:wheel "$D/Mac27Dock.app.neu-$S"; chmod -R u+rwX,go+rX,go-w "$D/Mac27Dock.app.neu-$S"
  weg "$D/Mac27Dock.app"; mv "$D/Mac27Dock.app.neu-$S" "$D/Mac27Dock.app" || ab "installing the Dock menu failed"; dock_gut || ab "the Dock menu is damaged after copying"; sag "  installed: Dock menu from Tahoe"; }
zurueck_dock() { weg "$D/Mac27Dock.app"; [ -f "$LA/com.mac27.symbole.plist" ] || weg "$LD/com.mac27.dockdienste.plist"; }
MB="$P/FeatureFlags/Domain/MenuBar.plist"
status_menue() { zk gleich "$F/MenuBar.plist" "$MB"; z gleich "$F/rbdest.dylib" "$N/lib/rbdest.dylib"; zk env_da MenuBarAgent; stand menue $J $G; }
installieren_menue() { ordner "$P/FeatureFlags"; ordner "$P/FeatureFlags/Domain"; if ! gleich "$F/MenuBar.plist" "$MB"; then ordner "$D"; [ ! -e "$MB" ] || mv "$MB" "$D/MenuBar.plist.vorher-$S" || ab "MenuBar.plist"; ein "$F/MenuBar.plist" "$MB" 644; fi; hilfe_an; env_an MenuBarAgent; }
zurueck_menue() { [ ! -e "$MB" ] || mv "$MB" "$D/MenuBar.plist.vorher-$S" || ab "MenuBar.plist"; env_aus MenuBarAgent; }
status_symbole() { z gleich "$F/symbole.sh" "$D/symbole.sh"; zk gleich "$F/com.mac27.symbole.plist" "$LA/com.mac27.symbole.plist"; z gleich "$F/com.mac27.symbole-system.plist" "$LD/com.mac27.symbole-system.plist"; z gleich "$F/com.mac27.dockdienste.plist" "$LD/com.mac27.dockdienste.plist"; stand symbole $J $G; }
installieren_symbole() { local neu=1; [ ! -f "$LA/com.mac27.symbole.plist" ] || neu=0; dienst_an; ein "$F/symbole.sh" "$D/symbole.sh" 755; ein "$F/com.mac27.symbole.plist" "$LA/com.mac27.symbole.plist" 644; ein "$F/com.mac27.symbole-system.plist" "$LD/com.mac27.symbole-system.plist" 644
  if [ $neu = 1 ] || [ $NEU = 1 ]; then weg "$D/symbole-neu-aufgebaut"; fi; } # macOS 27 baut den Symbol-Speicher dann beim Anmelden einmal neu auf
zurueck_symbole() { weg "$LA/com.mac27.symbole.plist"; weg "$LD/com.mac27.symbole-system.plist"; [ -d "$D/Mac27Dock.app" ] || weg "$LD/com.mac27.dockdienste.plist"; }
status_finder() { z gleich "$F/rbdest.dylib" "$N/lib/rbdest.dylib"; z gleich "$F/rb-cpu-default" "$N/a2x/rb-cpu-default"; zk env_da Finder ControlCenter loginwindow; stand finder $J $G; }
installieren_finder() { hilfe_an; ein "$F/rb-cpu-default" "$N/a2x/rb-cpu-default" 644; env_an Finder loginwindow ControlCenter; }
zurueck_finder() { env_aus Finder loginwindow ControlCenter; weg "$N/a2x/rb-cpu-default"; }
SV="$N/lib/spatialvorschau.dylib" # eigener Ersatz fuer Apples SpatialPreview (Vision Pro), das es auf 27 nur fuer ARM gibt; rbdest.dylib traegt ihn in der Vorschau ein
status_vorschau() { z gleich "$F/rbdest.dylib" "$N/lib/rbdest.dylib"; z gleich "$F/spatialvorschau.dylib" "$SV"; zk env_da Preview; stand vorschau $J $G; }
installieren_vorschau() { hilfe_an; ein "$F/spatialvorschau.dylib" "$SV" 755; env_an Preview; }
zurueck_vorschau() { env_aus Preview; weg "$SV"; }
lauf
