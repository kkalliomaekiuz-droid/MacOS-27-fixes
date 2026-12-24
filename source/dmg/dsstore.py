# dsstore.py <alias> <ziel> <breite> <hoehe> <symbolgroesse> name=x,y ...  : Fensteranordnung als .DS_Store (ein Blatt genuegt)
import plistlib, struct, sys
alias, ziel, b, h, g = open(sys.argv[1], 'rb').read(), sys.argv[2], int(sys.argv[3]), int(sys.argv[4]), int(sys.argv[5])
P = lambda d: plistlib.dumps(d, fmt=plistlib.FMT_BINARY)
fenster = P(dict(ShowStatusBar=False, ShowToolbar=False, ShowSidebar=False, ShowTabView=False, ShowPathbar=False, ContainerShowSidebar=False, SidebarWidth=0, WindowBounds='{{240, 200}, {%d, %d}}' % (b, h)))
ansicht = P(dict(viewOptionsVersion=1, backgroundType=2, backgroundImageAlias=alias, backgroundColorRed=1.0, backgroundColorGreen=1.0, backgroundColorBlue=1.0, iconSize=float(g), textSize=13.0, gridSpacing=100.0, gridOffsetX=0.0, gridOffsetY=0.0, labelOnBottom=True, showIconPreview=True, showItemInfo=False, arrangeBy='none', scrollPositionX=0.0, scrollPositionY=0.0))
blob = lambda d: b'blob' + struct.pack('>I', len(d)) + d
eintr = [('.', b'bwsp', blob(fenster)), ('.', b'icvp', blob(ansicht)), ('.', b'icvl', b'type' + b'icnv'), ('.', b'vSrn', b'long' + struct.pack('>I', 1))]
for a in sys.argv[6:]:
    n, p = a.rsplit('=', 1); x, y = map(int, p.split(',')); eintr.append((n, b'Iloc', blob(struct.pack('>II', x, y) + b'\xff' * 6 + b'\0\0')))
eintr.sort(key=lambda e: (e[0].lower(), e[1]))
blatt = struct.pack('>II', 0, len(eintr)) + b''.join(struct.pack('>I', len(n)) + n.encode('utf-16-be') + i + d for n, i, d in eintr)
assert len(blatt) <= 4096, len(blatt)
# Speicherverwalter: Kopf 0-32, DSDB 32, Wurzel 2048 (2 KB), Blatt 4096 (4 KB); der Rest ist frei
wurzel = struct.pack('>II', 3, 0) + struct.pack('>III', 2048 | 11, 32 | 5, 4096 | 12) + b'\0' * 4 * 253 + struct.pack('>I', 1) + b'\x04DSDB' + struct.pack('>I', 1)
frei = {k: [1 << k] for k in range(6, 11)}; frei.update({k: [1 << k] for k in range(13, 31)})
for k in range(32): wurzel += struct.pack('>I', len(frei.get(k, []))) + b''.join(struct.pack('>I', o) for o in frei.get(k, []))
d = bytearray(8192); d[32:52] = struct.pack('>IIIII', 2, 0, len(eintr), 1, 4096); d[2048:2048 + len(wurzel)] = wurzel; d[4096:4096 + len(blatt)] = blatt
d[0:32] = b'Bud1' + struct.pack('>III', 2048, 2048, 2048) + b'\0' * 16
open(ziel, 'wb').write(b'\0\0\0\1' + bytes(d))
