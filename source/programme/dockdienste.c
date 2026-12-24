// Helfer fuer macOS 27 (laeuft als Systemdienst, aendert keine Systemdatei):
// 1. Meldet launchd die Hilfsdienste von Apples uebersetzten Programmen nach (Dock-Rechtsklick). Erst NACHDEM das Programm seinen Bereich
//    selbst angelegt hat, sonst verwirft launchd den Eintrag ("slaying domain for rebirth", so passiert am 23.12. um 12:11).
// 2. Symbole: sobald der Benutzerdienst FORCE_SOFTWARE_RENDERER gesetzt hat (Signaldatei), startet der Symboldienst neu; beim ersten Mal
//    werden die Zwischenspeicher mit den weissen Symbolen umbenannt (nicht geloescht) und das Dock neu gestartet.
// 3. Stellt nach dem Anmelden gewaehlte Live-Schalter ein (Datei menue-variante).
#include <xpc/xpc.h>
#include <glob.h>
#include <libproc.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/sysctl.h>
#include <time.h>
#include <unistd.h>
extern void xpc_add_bundles_for_domain(xpc_object_t domain, xpc_object_t bundles);
#define AGENT "/System/Library/CoreServices/iconservicesagent"
#define DOCK "/System/Library/CoreServices/Dock.app/Contents/MacOS/Dock"
#define MEINS "/Library/Mac27-Diagnose/Mac27Dock.app" // Tahoes DockHelper als echte x86-Fassung, muss VOR Dock.app gemeldet werden
static const char *W = "", *D = "/Library/Mac27-Diagnose";
static void sag(const char *t, const char *p, int n) { char z[32]; time_t j = time(NULL); strftime(z, sizeof z, "%F %T", localtime(&j)); printf("%s %s %s %d\n", z, t, p, n); fflush(stdout); }
static char *b, *ende; static size_t gr;
// argv[0] des Prozesses; bei uebersetzten Programmen steht dort der echte Pfad. *fremd = Programmdatei ist eine andere (Uebersetzer)
static char *arg0(int pid, int *fremd) {
  if (!b) { int m[2] = { CTL_KERN, KERN_ARGMAX }, a = 0; size_t n = sizeof a; if (sysctl(m, 2, &a, &n, NULL, 0) || a <= 0) a = 1 << 20; gr = a; b = malloc(gr + 1); if (!b) exit(1); }
  int m[3] = { CTL_KERN, KERN_PROCARGS2, pid }; size_t n = gr; if (sysctl(m, 3, b, &n, NULL, 0) || n <= sizeof(int)) return NULL;
  b[n] = 0; ende = b + n; char *f = b + sizeof(int), *a = f + strlen(f); while (a < ende && !*a) a++;
  if (a >= ende) return NULL; if (fremd) *fremd = strcmp(f, a) != 0; return a;
}
static int umgebung(int pid, const char *was) { char *a = arg0(pid, NULL); if (!a) return -1; int env = 0; for (char *p = a; p < ende; p += strlen(p) + 1) { if (!strcmp(p, was)) return 1; if (!strncmp(p, "PATH=", 5) || !strncmp(p, "XPC_", 4)) env = 1; } return env ? 0 : -1; }
static int paket_von(int pid, char *paket, size_t g) {
  int fr = 0; char *a = arg0(pid, &fr); if (!a || !fr || strncmp(a, "/System/", 8) || strstr(a, "/../")) return 0;
  char *c = strstr(a, ".app/Contents/MacOS/"); if (!c || (size_t)(c - a) + 5 > g) return 0;
  size_t l = c - a + 4; memcpy(paket, a, l); paket[l] = 0; char x[1200]; struct stat s; snprintf(x, sizeof x, "%s/Contents/XPCServices", paket); return !stat(x, &s) && S_ISDIR(s.st_mode);
}
static void melde(int pid, const char *paket) {
  xpc_object_t d = xpc_dictionary_create(NULL, NULL, 0), s = xpc_dictionary_create(NULL, NULL, 0);
  xpc_dictionary_set_int64(d, "pid", pid); xpc_dictionary_set_uint64(s, paket, 1); xpc_add_bundles_for_domain(d, s); xpc_release(d); xpc_release(s);
}
// Bit 1: Bereich vom Programm selbst angelegt (nicht Uebersetzer-Starter, nicht wir). Bit 2: Dock-Hilfsdienst steht drin.
static int bereich(int pid) {
  char k[96], z[512], n[256]; int r = 0, q = 0; snprintf(k, sizeof k, "/bin/launchctl print pid/%d 2>/dev/null", pid); FILE *f = popen(k, "r"); if (!f) return 0;
  while (fgets(z, sizeof z, f)) { if (sscanf(z, " creator = %255[^[][%d]", n, &q) == 2 && q == pid && strncmp(n, "a2x", 3) && strcmp(n, "xpcproxy")) r |= 1; if (strstr(z, "com.apple.dock.helper")) r |= 2; }
  pclose(f); return r;
}
static int bereich_pfad(int pid) { char k[128], z[1024]; int r = 0; snprintf(k, sizeof k, "/bin/launchctl print pid/%d/com.apple.dock.helper 2>/dev/null", pid); FILE *f = popen(k, "r"); if (!f) return 0; while (fgets(z, sizeof z, f)) if (strstr(z, "Mac27Dock.app")) r = 1; pclose(f); return r; }
static int uid_von(int pid) { struct proc_bsdshortinfo i; return proc_pidinfo(pid, PROC_PIDT_SHORTBSDINFO, 0, &i, sizeof i) == sizeof i ? (int)i.pbsi_uid : -1; }
static int beende(const char *pfad, int uid) { static int l[16384]; int k = proc_listallpids(l, sizeof l), n = 0; for (int i = 0; i < k; i++) { if (l[i] < 2 || uid_von(l[i]) != uid) continue; char *a = arg0(l[i], NULL); if (a && !strcmp(a, pfad) && !kill(l[i], SIGKILL)) n++; } return n; }
static int beiseite(const char *muster, int uid) {
  char m[1024], neu[1400], z[32]; time_t j = time(NULL); strftime(z, sizeof z, "%Y%m%d-%H%M%S", localtime(&j)); snprintf(m, sizeof m, "%s%s", W, muster); glob_t g; int n = 0;
  if (!glob(m, 0, NULL, &g)) for (size_t i = 0; i < g.gl_pathc; i++) { struct stat s; if (lstat(g.gl_pathv[i], &s) || S_ISLNK(s.st_mode) || (uid >= 0 && (int)s.st_uid != uid)) continue;
    snprintf(neu, sizeof neu, "%s.vorher-%s-%d", g.gl_pathv[i], z, getpid()); if (!rename(g.gl_pathv[i], neu)) { n++; sag("umbenannt:", g.gl_pathv[i], 0); } else sag("FEHLER beim Umbenennen:", g.gl_pathv[i], 0); }
  globfree(&g); return n;
}
static int symbole(void) { // Rueckgabe: Benutzer, dessen Symboldienst neu gestartet wurde, sonst 0
  char s[1100], m[1100]; struct stat t; snprintf(s, sizeof s, "%s/private/tmp/mac27-symbole-bereit", W); if (lstat(s, &t) || !S_ISREG(t.st_mode) || t.st_uid < 500) return 0;
  int uid = t.st_uid; unlink(s); snprintf(m, sizeof m, "%s%s/symbole-neu-aufgebaut", W, D); int erst = lstat(m, &t) != 0;
  if (erst) { FILE *f = fopen(m, "w"); if (f) fclose(f);
    beiseite("/Library/Caches/com.apple.iconservices.store", -1); beiseite("/private/var/folders/*/*/C/com.apple.iconservices", uid); beiseite("/private/var/folders/*/*/C/com.apple.iconservicesagent", uid); beiseite("/private/var/folders/*/*/C/com.apple.dock.iconcache", uid); }
  if (*W) return uid;
  if (erst) sag("Symbol-Verwalter neu gestartet:", "iconservicesd", beende("/System/Library/CoreServices/iconservicesd", 240) + beende("/System/Library/CoreServices/iconservicesd", 0));
  sag("Symboldienst neu gestartet:", "iconservicesagent", beende(AGENT, uid)); if (erst) sag("Dock einmal neu gestartet:", "Dock", beende(DOCK, uid)); return uid;
}
int main(int c, char **v) {
  char p[1024]; setvbuf(stdout, NULL, _IOLBF, 0);
  if (c == 3 && !strcmp(v[1], "selbsttest")) { melde(getpid(), v[2]); sag("Selbsttest", v[2], getpid()); sleep(3); return 0; }
  if (c == 3 && !strcmp(v[1], "frage")) { int q = atoi(v[2]); printf("%s | Bereich %d | Schalter %d\n", paket_von(q, p, sizeof p) ? p : "nein", bereich(q), umgebung(q, "FORCE_SOFTWARE_RENDERER=1")); return 0; }
  if (c == 3 && !strcmp(v[1], "symboltest")) { W = v[2]; printf("Benutzer %d\n", symbole()); return 0; }
  char o[32] = ""; size_t n = sizeof o; sysctlbyname("kern.osproductversion", o, &n, NULL, 0); if (atoi(o) != 27) { printf("nur fuer macOS 27, hier %s\n", o); return 0; }
  // je Prozess: 0..39 = noch ansehen, 100..160 = Programm erkannt, wartet auf eigenen Bereich, 255 = fertig
  static unsigned char st[100001], da[100001], ic[100001]; static int l[16384]; int live = 0;
  for (unsigned takt = 0;; takt++) {
    int k = proc_listallpids(l, sizeof l); memset(da, 0, sizeof da);
    for (int i = 0; i < k; i++) { int q = l[i]; if (q < 2 || q > 100000) continue; da[q] = 1;
      if (st[q] < 40) { st[q]++; if (paket_von(q, p, sizeof p)) { st[q] = 100; ic[q] = 0; } else { char *a = arg0(q, NULL); if (a && !strcmp(a, AGENT) && uid_von(q) >= 500 && !ic[q] && st[q] > 8) { ic[q] = 1; sag("Symboldienst laeuft, Software-Schalter (1 = an, 0 = aus, -1 = nicht lesbar):", AGENT, umgebung(q, "FORCE_SOFTWARE_RENDERER=1")); } } continue; }
      if (st[q] < 100 || st[q] == 255 || takt % 4) continue; // einmal je Sekunde
      if (!paket_von(q, p, sizeof p)) { st[q] = 255; continue; }
      int dock = strstr(p, "/Dock.app") != NULL, r = bereich(q);
      if (r & 1) { if (dock && (r & 2)) { sag(bereich_pfad(q) ? "Rechtsklick-Dienst steht bereit, Fassung aus Tahoe:" : "Rechtsklick-Dienst steht bereit, Fassung von 27:", "Dock", q); st[q] = 255; }
        else { if (dock && !access(MEINS "/Contents/XPCServices/DockHelper.xpc/Contents/MacOS/DockHelper", X_OK)) { melde(q, MEINS); sag("Rechtsklick-Menue aus Tahoe gemeldet:", MEINS, q); usleep(100000); } melde(q, p); sag("nachgemeldet:", p, q); if (!dock) st[q] = 255; else st[q] = st[q] < 160 ? st[q] + 5 : 255; }
        if (dock && !live) { live = 1; char m[1200]; snprintf(m, sizeof m, "%s/menue-variante", D); if (!access(m, R_OK)) { snprintf(m, sizeof m, "%s/schalterlive datei %s/menue-variante", D, D); sag("Live-Schalter:", "menue-variante", system(m)); } } }
      else if (++st[q] > 170) { sag("AUFGEGEBEN, kein eigener Bereich:", p, q); st[q] = 255; }
    }
    for (int q = 0; q <= 100000; q++) if (!da[q]) st[q] = ic[q] = 0;
    if (takt % 4 == 0) symbole();
    usleep(250000);
  }
}
