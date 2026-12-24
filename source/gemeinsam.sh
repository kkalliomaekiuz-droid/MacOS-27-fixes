# Gemeinsamer Teil der beiden Mac27-Apps. Aufruf:  motor.sh status|installieren|zurueck <System von 27> <Daten von 27> [teil ...]
# Ersetzte Dateien werden umbenannt (.vorher-Datum), nichts wird geloescht. macOS 26, EFI und Boot-Argumente bleiben unveraendert.
set -u; export PATH=/usr/bin:/bin:/usr/sbin:/sbin LC_ALL=C; umask 022
R="$(cd "$(dirname "$0")" && pwd)"; W="$R/werk"; F="$R/dateien"
BEFEHL="${1:-}"; SYS="${2:-}"; ZIEL="${3:-}"; [ $# -ge 3 ] && shift 3 || shift $#
NEU=0; TEILE=""; for t in "$@"; do case "$t" in --neu) NEU=1;; *[!a-z]*) echo "ERROR: Unknown part $t"; exit 64;; *) TEILE="$TEILE $t";; esac; done
S="$(date +%Y%m%d-%H%M%S)-$$"; TEST="${MAC27_TEST:-}"; OWN="-o root -g wheel"; [ -z "$TEST" ] || OWN=""
sag() { echo "$*"; }; ab() { echo "ERROR: $*"; exit 1; }
schritt() { echo "STEP $*"; }
# ---- Ziel pruefen: nur ein macOS 27.2 mit NullMoth, nie das laufende System
[ -d "$SYS" ] && [ -d "$ZIEL" ] || ab "macOS 27 was not found."
if [ -z "$TEST" ]; then
  for v in "$SYS" "$ZIEL"; do case "$v" in /Volumes/?*) ;; *) ab "Target not allowed: $v";; esac
    [ "$(stat -f %d "$v")" != "$(stat -f %d /)" ] && [ "$(stat -f %d "$v")" != "$(stat -f %d /System/Volumes/Data)" ] || ab "This is the running system. Nothing was changed."; done
fi
BAU="$(plutil -extract ProductBuildVersion raw -o - "$SYS/System/Library/CoreServices/SystemVersion.plist" 2>/dev/null)"
[ "$BAU" = 26B123 ] || ab "This app is only tested with macOS 27.2 (26B123), found: ${BAU:-unknown}. Nothing was changed."
N="$ZIEL/Library/NullMoth"; [ -f "$N/bringup/ws-gate.sh" ] && [ -d "$N/a2x" ] && [ -d "$N/lib" ] || ab "NullMoth is not installed on this macOS 27. Nothing was changed."
D="$ZIEL/Library/Mac27-Diagnose"; LD="$ZIEL/Library/LaunchDaemons"; LA="$ZIEL/Library/LaunchAgents"; P="$ZIEL/Library/Preferences"; EXT="$SYS/System/Library/Extensions"; KC="$ZIEL/Library/KernelCollections/AuxiliaryKernelExtensions.kc"
if [ "$BEFEHL" != status ] && [ -z "$TEST" ] && [ "$(id -u)" != 0 ]; then ab "Administrator rights are required."; fi
# ---- Bausteine
weg() { if [ -e "$1" ] || [ -L "$1" ]; then mv "$1" "$1.vorher-$S" || ab "cannot rename $1"; fi; }
ein() { # quelle ziel rechte: nur wenn anders; erst fertig hinlegen, dann tauschen
  if [ -f "$2" ] && cmp -s "$1" "$2" && [ "$(stat -f %Lp "$2")" = "$3" ]; then return 0; fi
  [ -f "$1" ] || ab "file missing in the app: $1"
  /usr/bin/install $OWN -m "$3" "$1" "$2.neu-$S" || ab "cannot write $2"
  weg "$2"; mv "$2.neu-$S" "$2" || ab "cannot replace $2, previous version: $2.vorher-$S"; sag "  installed: ${2#"$ZIEL"}"; }
ordner() { [ -d "$1" ] || /usr/bin/install $OWN -d -m 755 "$1" || ab "cannot create $1"; }
gleich() { [ -f "$2" ] && cmp -s "$1" "$2"; }
env_da() { for p in "$@"; do grep -qx "$p A2X_RBFB=1" "$N/a2x/env" 2>/dev/null || return 1; done; }
env_an() { env_da "$@" && return 0; local t; t="$(mktemp -t m27env)"; if [ -s "$N/a2x/env" ]; then sed -e '$a\' "$N/a2x/env" > "$t"; else echo "# Einstellungen je Programm fuer den ARM-Uebersetzer. A2X_RBFB=1 laedt /Library/NullMoth/lib/rbdest.dylib" > "$t"; fi
  for p in "$@"; do grep -qx "$p A2X_RBFB=1" "$t" || echo "$p A2X_RBFB=1" >> "$t"; done; ein "$t" "$N/a2x/env" 644; }
env_aus() { [ -f "$N/a2x/env" ] || return 0; local t; t="$(mktemp -t m27env)"; cp "$N/a2x/env" "$t"; for p in "$@"; do grep -vx "$p A2X_RBFB=1" "$t" > "$t.b"; mv "$t.b" "$t"; done; ein "$t" "$N/a2x/env" 644; }
hilfe_an() { ein "$F/rbdest.dylib" "$N/lib/rbdest.dylib" 755; }
letzte() { ls -1dt "$1".vorher-* 2>/dev/null | head -1; }   # neueste fruehere Fassung
melde() { echo "PART|$1|$2|$3"; }                           # teil|ok,halb,fehlt|text
stand() { # teil gefunden gesamt
  if [ "$2" = "$3" ]; then melde "$1" ok "Installed"; elif [ "$2" = 0 ] || [ $K = 0 ]; then melde "$1" fehlt "Not installed"; else melde "$1" halb "Only partly installed ($2 of $3)"; fi; }
z() { G=$((G + 1)); if "$@"; then J=$((J + 1)); fi; }; zk() { local j=$J; z "$@"; [ $J = $j ] || K=1; }; null() { G=0; J=0; K=0; } # zk = Schalter, ohne ihn ist der Teil aus
lauf() { # Reihenfolge und Fehlerbehandlung fuer alle Teile
  case "$BEFEHL" in
    status) for t in $ALLE; do null; "status_$t"; done;;
    installieren|zurueck) [ -n "$TEILE" ] || ab "Nothing selected."; for t in $TEILE; do case " $ALLE " in *" $t "*) ;; *) ab "Unknown part $t";; esac; done
      n=0; m=$(echo $TEILE | wc -w | tr -d ' '); for t in $ALLE; do case " $TEILE " in *" $t "*) n=$((n + 1)); schritt "$n/$m $t"; "${BEFEHL}_$t";; esac; done; [ -n "$TEST" ] || /bin/sync; echo "DONE";;
    *) ab "Unknown command";; esac; }
