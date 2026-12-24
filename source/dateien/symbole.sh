#!/bin/bash
# Laeuft beim Anmelden: laesst macOS 27 App-Symbole in Software zeichnen (Apples Schalter FORCE_SOFTWARE_RENDERER) und gibt dem Systemdienst
# dockdienste das Zeichen, den Symboldienst neu zu starten, damit er den Schalter auch bekommt.
/bin/launchctl setenv FORCE_SOFTWARE_RENDERER 1; r=$?
[ "$(/usr/bin/id -u)" = 0 ] || : > /private/tmp/mac27-symbole-bereit
echo "$(/bin/date '+%F %T') Benutzer $(/usr/bin/id -u): Symbole in Software, setenv $r, gesetzt: $(/bin/launchctl getenv FORCE_SOFTWARE_RENDERER)"
