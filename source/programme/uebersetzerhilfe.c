// Zusatz fuer den ARM-Uebersetzer (a2x) auf macOS 27. Wird von a2xhost selbst geladen (A2X_RBFB=1 -> /Library/NullMoth/lib/rbdest.dylib),
// nur in Programmen, die in /Library/NullMoth/a2x/env stehen. Aendert nichts auf der Platte, nur den Speicher des eigenen Prozesses.
// 1. Rueckgabe von C++-Funktionsobjekten: a2x kopiert sie Byte fuer Byte aus einem Zwischenspeicher; der Zeiger des Objekts auf sich selbst
//    zeigt danach in freigegebenen Speicher (Finder-Absturz beim Oeffnen von Ordnern). Hier wird er nach dem Kopieren mitgezogen.
// 2. Swift-Vergleiche (Equatable/Hashable): Apples Bibliotheken rufen die ARM-Funktion direkt auf, a2x bemerkt das nur ueber einen
//    abgefangenen Speicherfehler. Hier bekommen die Tabellen gleich den schnellen Einsprung von a2x (___arm2x86_cb/_near).
// 3. CGRegionGetBoundingBox: a2x kennt die Rueckgabe (Rechteck) nicht; loginwindow stuerzte daran ab und riss die Sitzung mit.
// 4. a2x fragt bei jedem abgefangenen Speicherfehler den Kernel, ob eine Bibliothek die Fehlerbehandlung des Threads verstellt hat.
//    Hier geschieht das hoechstens alle 20 ms je Thread (Menueleiste: rund ein Drittel der Zeit fuer Speicherfehler).
#include <dlfcn.h>
#include <mach-o/dyld.h>
#include <mach-o/getsect.h>
#include <mach/mach.h>
#include <mach/mach_vm.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <os/log.h>
#include <stdatomic.h>
typedef struct { double x, y, b, h; } CGRect_;
typedef struct mach_header_64 MH;
static int laut; static os_log_t L;
#define sag(...) do { char z_[400]; snprintf(z_, sizeof z_, __VA_ARGS__); os_log(L, "%{public}s", z_); if (laut) fprintf(stderr, "hilfe: %s\n", z_); } while (0)

static int setze(void *ort, const void *neu, size_t n) {
  mach_vm_address_t s = (mach_vm_address_t)ort & ~0xfffULL, e = ((mach_vm_address_t)ort + n + 0xfff) & ~0xfffULL, a = s; mach_vm_size_t g = 0;
  vm_region_basic_info_data_64_t i; mach_msg_type_number_t c = VM_REGION_BASIC_INFO_COUNT_64; mach_port_t o;
  if (mach_vm_region(mach_task_self(), &a, &g, VM_REGION_BASIC_INFO_64, (vm_region_info_t)&i, &c, &o) || a > s) return 0;
  if (!(i.protection & VM_PROT_WRITE) && mach_vm_protect(mach_task_self(), s, e - s, 0, VM_PROT_READ | VM_PROT_WRITE | VM_PROT_COPY)) return 0;
  memcpy(ort, neu, n);
  if (!(i.protection & VM_PROT_WRITE)) mach_vm_protect(mach_task_self(), s, e - s, 0, i.protection);
  return 1; }

// ---- 1. Selbstzeiger
static uintptr_t von_, bis_;
static void *kopie(void *z, const void *q, size_t n) {
  uintptr_t r = (uintptr_t)__builtin_return_address(0); void *e = memcpy(z, q, n);
  if (r >= von_ && r < bis_ && n == 32 && z != q && !((uintptr_t)z & 7)) { uintptr_t *w = z; if (w[3] == (uintptr_t)q) w[3] = (uintptr_t)z; } // std::function: Puffer 24 Byte + Zeiger
  return e; }
static int haken(const MH *h, intptr_t sl, const char *name, void *neu) { // einen Eintrag in der Aufrufliste des Uebersetzers selbst umlenken
  int n = 0; const struct load_command *l = (void *)(h + 1);
  const struct symtab_command *st = 0; const struct dysymtab_command *dy = 0; const struct segment_command_64 *le = 0;
  for (uint32_t i = 0; i < h->ncmds; i++, l = (void *)((char *)l + l->cmdsize)) {
    if (l->cmd == LC_SYMTAB) st = (void *)l; if (l->cmd == LC_DYSYMTAB) dy = (void *)l;
    if (l->cmd == LC_SEGMENT_64 && !strcmp(((struct segment_command_64 *)l)->segname, "__LINKEDIT")) le = (void *)l; }
  if (!st || !dy || !le) return 0;
  char *b = (char *)(le->vmaddr + sl - le->fileoff); struct nlist_64 { uint32_t x; uint8_t t, s; uint16_t d; uint64_t v; } *sy = (void *)(b + st->symoff); char *tx = b + st->stroff; uint32_t *in = (uint32_t *)(b + dy->indirectsymoff);
  l = (void *)(h + 1);
  for (uint32_t i = 0; i < h->ncmds; i++, l = (void *)((char *)l + l->cmdsize)) { if (l->cmd != LC_SEGMENT_64) continue;
    const struct segment_command_64 *g = (void *)l; const struct section_64 *s = (void *)(g + 1);
    for (uint32_t k = 0; k < g->nsects; k++, s++) { uint32_t t = s->flags & SECTION_TYPE; if (t != S_LAZY_SYMBOL_POINTERS && t != S_NON_LAZY_SYMBOL_POINTERS) continue;
      for (uint32_t j = 0; j < s->size / 8; j++) { uint32_t x = in[s->reserved1 + j]; if (x >= st->nsyms || strcmp(tx + sy[x].x, name)) continue;
        if (setze((void *)(s->addr + sl + 8 * j), &neu, 8)) n++; } } }
  return n; }

// ---- 2. Swift-Tabellen
static void *(*cb_)(void *); static void *(*nah_)(void *, uintptr_t, uintptr_t);
static uintptr_t ab, ae;
static int lesbar(const void *p, size_t n) { mach_vm_size_t g = 0; char z[64]; return n <= 64 && !mach_vm_read_overwrite(mach_task_self(), (mach_vm_address_t)p, n, (mach_vm_address_t)z, &g) && g == n; }
static void *rel(const int32_t *p) { int32_t v; mach_vm_size_t g = 0; return mach_vm_read_overwrite(mach_task_self(), (mach_vm_address_t)p, 4, (mach_vm_address_t)&v, &g) || !v ? 0 : (char *)p + v; }
static void *relind(const int32_t *p) { char *a = rel(p); if (!a || !((uintptr_t)a - (uintptr_t)p & 1)) return a; void *z = 0; mach_vm_size_t g = 0; return mach_vm_read_overwrite(mach_task_self(), (mach_vm_address_t)(a - 1), 8, (mach_vm_address_t)&z, &g) ? 0 : z; }
static int tabellen(int32_t *p, unsigned long n) {
  int neu = 0; int nahe = 0;
  for (unsigned long i = 0; i < n / 4; i++) {
    int32_t *k = relind(p + i); if (!k || !lesbar(k, 24)) continue; uint32_t *pr = relind(k); uint32_t fl = (uint32_t)k[3]; if (!pr || !lesbar(pr, 24)) continue;
    char *na = rel((int32_t *)pr + 2); if (!na || !lesbar(na, 10)) continue;
    int g = !strcmp(na, "Equatable") || !strcmp(na, "Hashable"); if (!g) continue;
    if ((uintptr_t)pr >= ab && (uintptr_t)pr < ae) continue; // eigenes Protokoll gleichen Namens
    uint32_t sig = pr[3], anz = pr[4]; uint32_t *anf = pr + 6 + 3 * sig; if (sig > 16 || anz > 16 || !anz || !lesbar(anf + 2 * anz - 1, 4)) continue;
    // fest eingetragene Tabelle
    void **w = rel(k + 2);
    if (w && lesbar(w, 8) && lesbar(w + anz, 8)) for (uint32_t j = 0; j < anz && j < 8; j++) { uint32_t f = anf[2 * j]; int art = f & 15; if (art < 1 || art > 3 || (f & 0x20)) continue;
      if ((fl & (1u << 16)) && !((uintptr_t)w[1 + j] >= ab && (uintptr_t)w[1 + j] < ae)) continue; uintptr_t v = (uintptr_t)w[1 + j]; if (v < ab || v >= ae || (v & 3)) continue;
      void *t = cb_((void *)v); if (t && t != (void *)v && setze(w + 1 + j, &t, 8)) neu++; }
    // Liste, aus der die Laufzeit die Tabelle erst baut
    if (fl & (1u << 16)) { int32_t *q = k + 4; if (fl & (1u << 6)) q++; q += 3 * ((fl >> 8) & 0xff); if (!lesbar(q, 4)) continue; uint32_t m = (uint32_t)*q++; if (!m || m > 64 || !lesbar(q + 2 * m - 1, 4)) continue;
      for (uint32_t j = 0; j < m; j++, q += 2) { uint32_t *an = relind(q); if (!an || !lesbar(an, 8)) continue; int art = *an & 15; if (art < 1 || art > 3 || (*an & 0x20)) continue;
        uintptr_t v = (uintptr_t)rel(q + 1); if (v < ab || v >= ae || (v & 3) || nahe >= 2500) continue;
        void *t = nah_((void *)v, 0x100000000ULL, 0); if (!t || t == (void *)v) continue; intptr_t d = (intptr_t)t - (intptr_t)(q + 1); if (d != (int32_t)d) continue;
        int32_t d3 = (int32_t)d; if (setze(q + 1, &d3, 4)) { neu++; nahe++; } } } }
  return neu; }

// Kopier- und Aufraeumfunktionen der Swift-Typen (Value Witness Tables): 8 Funktionen, dann Groesse, Schrittweite, Merkmale. Alle mit normaler C-Uebergabe.
static int cvw(uint64_t f) { // fertige Kopierfunktion der Swift-Laufzeit? (Antworten gemerkt, es sind nur wenige verschiedene)
  static struct { uint64_t f; int ja; } m[64]; static int n; for (int i = 0; i < n; i++) if (m[i].f == f) return m[i].ja;
  Dl_info d; int ja = dladdr((void *)f, &d) && d.dli_sname && d.dli_saddr == (void *)f && !strncmp(d.dli_sname, "swift_cvw_", 10); if (n < 64) { m[n].f = f; m[n++].ja = ja; } return ja; }
static int typtabellen(uint64_t a, uint64_t n) {
  int neu = 0; for (uint64_t *w = (void *)a, *e = (void *)(a + n); w + 11 <= e; w++) {
    int im = 0, ok = 1; for (int k = 0; k < 8 && ok; k++) { if (w[k] >= ab && w[k] < ae && !(w[k] & 3)) im++; else if (w[k] < 0x100000000ULL || w[k] >> 47) ok = 0; }
    if (!ok || !im) continue; uint64_t gr = w[8], sw = w[9]; uint32_t me = (uint32_t)w[10]; uint64_t al = me & 0xff;
    if (gr > 1 << 20 || sw < gr || sw > gr + 16 || !sw || (al & (al + 1)) || al > 15 || (sw & al) || (me >> 26)) continue;
    if (im < 6) { for (int k = 0; k < 8 && ok; k++) if (!(w[k] >= ab && w[k] < ae) && !cvw(w[k])) ok = 0; if (!ok) continue; }
    void *t[8]; memcpy(t, w, 64); for (int k = 0; k < 8; k++) if (w[k] >= ab && w[k] < ae) { void *x = cb_(t[k]); if (x) t[k] = x; }
    if (setze(w, t, 64)) neu++; w += 10; }
  return neu; }

// Lage der Tabellen aus der Programmdatei lesen (a2x blendet den Kopf im Speicher aus); gilt nur, wenn a2x das Programm an die vorgesehene Adresse geladen hat
#include <crt_externs.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <libkern/OSByteOrder.h>
#include <mach-o/fat.h>
static struct { uint64_t a, n; } dat[8]; static int datn;
static int32_t *proto(unsigned long *n) {
  char **av = *_NSGetArgv(); int ac = *_NSGetArgc(); int32_t *e = 0;
  for (int i = 0; i < ac && i < 2 && !e; i++) { int f = open(av[i], O_RDONLY); struct stat st; if (f < 0) continue; if (fstat(f, &st) || st.st_size < 4096) { close(f); continue; }
    size_t g = (size_t)st.st_size; char *d = mmap(0, g, PROT_READ, MAP_PRIVATE, f, 0); close(f); if (d == MAP_FAILED) continue;
    size_t os[8] = { 0 }; int on = 1; struct fat_header *fh = (void *)d; if (fh->magic == OSSwapHostToBigInt32(FAT_MAGIC)) { struct fat_arch *a = (void *)(fh + 1); uint32_t c = OSSwapBigToHostInt32(fh->nfat_arch); on = 0;
      for (uint32_t k = 0; k < c && k < 8; k++) if (OSSwapBigToHostInt32(a[k].cputype) == CPU_TYPE_ARM64) os[on++] = OSSwapBigToHostInt32(a[k].offset); }
    for (int z = 0; z < on && !e; z++) { size_t o = os[z]; const MH *h = (void *)(d + o); if (o + sizeof *h >= g || h->magic != MH_MAGIC_64 || h->cputype != CPU_TYPE_ARM64 || o + sizeof *h + h->sizeofcmds >= g) continue;
      const struct load_command *l = (void *)(h + 1); int passt = 0; datn = 0;
      for (uint32_t k = 0; k < h->ncmds; k++, l = (void *)((char *)l + l->cmdsize)) { if (l->cmd != LC_SEGMENT_64) continue; const struct segment_command_64 *sg = (void *)l; const struct section_64 *se = (void *)(sg + 1);
        if (!strcmp(sg->segname, "__TEXT")) { if (sg->vmaddr != ab) break; for (uint32_t q = 0; q < sg->nsects; q++) if (!strncmp(se[q].sectname, "__swift5_proto", 16) && o + se[q].offset + se[q].size <= g) {
              char *im = malloc(se[q].size); mach_vm_size_t n2 = 0; if (im && !mach_vm_read_overwrite(mach_task_self(), se[q].addr, se[q].size, (mach_vm_address_t)im, &n2) && n2 == se[q].size && !memcmp(im, d + o + se[q].offset, n2)) { passt = 1; e = (int32_t *)se[q].addr; *n = se[q].size; } free(im); } }
        else if (passt && (!strncmp(sg->segname, "__DATA_CONST", 16) || !strncmp(sg->segname, "__AUTH_CONST", 16))) for (uint32_t q = 0; q < sg->nsects; q++) if (datn < 8 && !strncmp(se[q].sectname, "__const", 16)) { dat[datn].a = se[q].addr; dat[datn++].n = se[q].size; } } }
    munmap(d, g); }
  return e; }

// ---- 3. Rechteck-Rueckgabe: ARM erwartet vier Kommazahlen in v0-v3, a2x uebernimmt je nach Aufrufweg xmm0-3 oder nur xmm0-1 (dort zeigt rbx auf seine v-Register, v2/v3 werden direkt geschrieben)
CGRect_ (*box_)(void *) __attribute__((visibility("hidden"))); uintptr_t nach_ __attribute__((visibility("hidden")));
void box_holen(void *g, double *z) __attribute__((visibility("hidden"))); void box_holen(void *g, double *z) { CGRect_ r = { 0, 0, 0, 0 }; if (g) r = box_(g); memcpy(z, &r, 32); }
void box_sprung(void) __attribute__((visibility("hidden")));
__asm__(".text\n.p2align 4\n_box_sprung:\n pushq %rbp\n movq %rsp,%rbp\n subq $48,%rsp\n movq %rsp,%rsi\n callq _box_holen\n movq 8(%rbp),%rax\n cmpq _nach_(%rip),%rax\n jne 1f\n"
        " movq 16(%rsp),%xmm0\n movdqu %xmm0,0x20(%rbx)\n movq 24(%rsp),%xmm0\n movdqu %xmm0,0x30(%rbx)\n1: movsd (%rsp),%xmm0\n movsd 8(%rsp),%xmm1\n movsd 16(%rsp),%xmm2\n movsd 24(%rsp),%xmm3\n leaveq\n retq\n");
static void *mein_dlsym(void *g, const char *n) { void *e = dlsym(g, n); if (e && n && !strcmp(n, "CGRegionGetBoundingBox")) { box_ = (CGRect_ (*)(void *))e; return (void *)box_sprung; } return e; }

static int importe(void *alt, void *neu) { // schon eingetragene Adressen im ARM-Programm und seinen ARM-Bibliotheken austauschen
  int n = 0; mach_vm_address_t a = 0x100000000ULL; while (a < 0x360000000ULL) { mach_vm_size_t g = 0; vm_region_basic_info_data_64_t i; mach_msg_type_number_t c = VM_REGION_BASIC_INFO_COUNT_64; mach_port_t o;
    if (mach_vm_region(mach_task_self(), &a, &g, VM_REGION_BASIC_INFO_64, (vm_region_info_t)&i, &c, &o) || a >= 0x360000000ULL) break;
    if ((i.protection & VM_PROT_READ) && !(i.protection & VM_PROT_EXECUTE) && g <= (64u << 20)) for (void **q = (void **)a; (uint64_t)(q + 1) <= a + g; q++) if (*q == alt && setze(q, &neu, 8)) n++;
    a += g; }
  return n; }

// ---- 4. seltener nachfragen (laeuft im Signal: nur pthread-Schluessel und Uhr, kein malloc)
#include <mach/mach_time.h>
static pthread_key_t uhr_; static uint64_t takt_;
static kern_return_t mein_ports(thread_t t, exception_mask_t m, exception_mask_array_t ma, mach_msg_type_number_t *n, exception_handler_array_t h, exception_behavior_array_t b, exception_flavor_array_t f) {
  if (m == EXC_MASK_BAD_ACCESS && n) { uint64_t j = mach_absolute_time(), v = (uint64_t)pthread_getspecific(uhr_); if (v && j - v < takt_) { *n = 0; return KERN_SUCCESS; } pthread_setspecific(uhr_, (void *)(j | 1)); }
  return thread_get_exception_ports(t, m, ma, n, h, b, f); }

// Notbremse: startet dasselbe Programm zum vierten Mal in 90 Sekunden, bleibt die Hilfe aus
#include <time.h>
static int zu_oft(void) {
  char f[200], z[32]; const char *v = getenv("M27_MERK"); snprintf(f, sizeof f, "%s/mac27-hilfe-%u-%s", v ? v : "/private/tmp", getuid(), getprogname()); for (char *c = f + strlen(v ? v : "/private/tmp") + 1; *c; c++) if (*c == '/' || *c == ' ') *c = '_';
  int d = open(f, O_RDWR | O_CREAT | O_APPEND | O_NOFOLLOW, 0600); if (d < 0) return 0; long j = (long)time(0); int n = 0; FILE *l = fdopen(d, "a+"); if (!l) { close(d); return 0; }
  rewind(l); while (fgets(z, sizeof z, l)) { long t = atol(z); if (t <= j && j - t < 90) n++; }
  fprintf(l, "%ld\n", j); fclose(l); return n >= 3; }

// ---- 5. WindowServer: Glas-Werte an die Grafikkarte melden
// QuartzCore 27 legt die neuen Glas-Schalter (Fuellung, Randart, Glanzlicht) in einen "Managed"-Puffer und meldet die Aenderung nicht (didModifyRange fehlt).
// Karten mit eigenem Speicher lesen dann alte Werte, das Glas springt. Hier wird Apples eigene Meldefunktion beim Uebergeben des Blocks mit aufgerufen.
static void (*glas_alt)(void *, void *); static void (*glas_melden)(void *, void *, unsigned long, unsigned long); static atomic_ulong glas_n;
static void glas_neu(void *k, void *p) { // p: +8 Laenge, +0x20 MTLBuffer, +0x28 Anfang im Puffer
  if (p) { unsigned long n = *(uint32_t *)((char *)p + 8); if (n && n <= 0x40000 && *(void **)((char *)p + 0x20)) { glas_melden(k, p, n, 0); if (!atomic_fetch_add(&glas_n, 1)) sag("Glas: erste Meldung an die Grafikkarte, %lu Byte", n); } }
  glas_alt(k, p); }
static void glas_bild(const struct mach_header *mh, intptr_t sl) {
  static int fertig; if (fertig) return; Dl_info di; if (!dladdr(mh, &di) || !di.dli_fname || !strstr(di.dli_fname, "/QuartzCore.framework/")) return;
  static const uint8_t a[] = { 0x55,0x48,0x89,0xe5,0x48,0x89,0xb7,0x40,0x02,0x00,0x00,0x5d,0xc3 }, m[] = { 0x55,0x48,0x89,0xe5,0x48,0x89,0xd0,0x48,0x8b,0x7e,0x20,0x8b,0x56,0x28,0x48,0x01,0xca };
  const MH *h = (const MH *)mh; unsigned long g = 0; uint8_t *t = getsectiondata(h, "__TEXT", "__text", &g), *f = 0, *mf = 0; int za = 0, zm = 0; if (!t) { sag("Glas: kein Programmtext"); return; }
  for (uint8_t *q = t; (q = memmem(q, g - (size_t)(q - t), a, sizeof a)); q++) { f = q; za++; }
  for (uint8_t *q = t; (q = memmem(q, g - (size_t)(q - t), m, sizeof m)); q++) { mf = q; zm++; }
  if (za != 1 || zm != 1) { sag("Glas: andere QuartzCore-Fassung (%d/%d), nichts geaendert", za, zm); return; }
  void **ort = 0; int n = 0; const struct load_command *l = (void *)(h + 1);
  for (uint32_t i = 0; i < h->ncmds; i++, l = (void *)((char *)l + l->cmdsize)) { if (l->cmd != LC_SEGMENT_64) continue; const struct segment_command_64 *s = (void *)l;
    if (strncmp(s->segname, "__DATA", 6) && strncmp(s->segname, "__AUTH", 6)) continue;
    void **z = (void **)((s->vmaddr + (uintptr_t)sl + 7) & ~7UL), **e = (void **)((s->vmaddr + (uintptr_t)sl + s->vmsize) & ~7UL);
    for (void **q = z + 1; q < e; q++) if (*q == (void *)f && q[-1] == (void *)mf) { ort = q; n++; } }
  if (n != 1) { sag("Glas: %d Tabellen statt einer, nichts geaendert", n); return; }
  fertig = 1; glas_alt = (void (*)(void *, void *))f; glas_melden = (void (*)(void *, void *, unsigned long, unsigned long))mf; void *w = (void *)glas_neu;
  sag("Glas: Meldung %s", setze(ort, &w, 8) && *ort == w ? "eingebaut" : "NICHT eingebaut (Speicher gesperrt)"); }

// ---- 6. Kontrollzentrum mit alter Menueleiste (MenuBarQFA aus)
// Das Kontrollzentrum von 27 wartet vor dem Aufklappen immer auf die Rueckmeldung "Menueleiste ist sichtbar". Der alte Zweig in AppKit ruft sie nicht auf, wenn die Leiste
// schon sichtbar ist (er setzt nur alreadyInState, das liest das Kontrollzentrum nicht). Hier wird sie dann nachgeholt, genau einmal.
#include <objc/runtime.h>
#include <objc/message.h>
#include <dispatch/dispatch.h>
#include <Block.h>
#include <stdbool.h>
typedef void (^fertig_)(void *); typedef signed char (*sicht_)(id, SEL, signed char, signed char, signed char *, fertig_);
static sicht_ sicht_alt; static atomic_ulong sicht_n;
static signed char sicht_neu(id k, SEL c, signed char an, signed char sperre, signed char *schon, fertig_ f) {
  signed char s = 0; if (!f) return sicht_alt(k, c, an, sperre, schon, f);
  atomic_int *z = calloc(1, sizeof *z); if (!z) return sicht_alt(k, c, an, sperre, schon, f);
  fertig_ g = Block_copy(f), w = ^(void *t) { if (!atomic_exchange(z, 1)) g(t); }; // z bleibt absichtlich liegen (4 Byte je Klick)
  signed char r = sicht_alt(k, c, an, sperre, &s, w); if (schon) *schon = s;
  if (r && s) { if (!atomic_fetch_add(&sicht_n, 1)) sag("Kontrollzentrum: Rueckmeldung nachgeholt"); w = Block_copy(w); dispatch_async(dispatch_get_main_queue(), ^{ w(0); }); }
  return r; }
static void kontrollzentrum(void) {
  bool (*an)(const char *, const char *) = dlsym(RTLD_DEFAULT, "_os_feature_enabled_impl");
  if (!an || an("MenuBar", "MenuBarQFA")) { sag("Kontrollzentrum: neue Menueleiste, nichts zu tun"); return; }
  if (!dlopen("/System/Library/Frameworks/AppKit.framework/AppKit", RTLD_NOW)) { sag("Kontrollzentrum: AppKit fehlt"); return; }
  Class k = objc_getClass("NSMenu"); Method m = k ? class_getClassMethod(k, sel_registerName("_requestMenuBarVisibility:lock:alreadyInState:completionBlock:")) : 0; const char *t = m ? method_getTypeEncoding(m) : 0;
  if (!m || method_getNumberOfArguments(m) != 6) { sag("Kontrollzentrum: AppKit unbekannt (%s)", t ? t : "-"); return; }
  sicht_alt = (sicht_)method_getImplementation(m); method_setImplementation(m, (IMP)sicht_neu); sag("Kontrollzentrum: Rueckmeldung eingebaut (%s)", t); }

// ---- 7. Zusatzargumente ("..." in ObjC-Methoden)
// a2x merkt sich je Klasse und Methode einen Aufrufplan, die Tabelle hat aber nur 4096 Plaetze. Ist sie voll (Finder nach einiger Zeit), nimmt es den allgemeinen Weg ueber
// ffi_call, und der laesst die Zusatzargumente weg: der Hinweis "Papierkorb wirklich loeschen?" las dann Zufallswerte und stuerzte ab. Hier werden sie wie im Plan-Weg
// vom ARM-Stapel dazugelegt (gleiche Bedingungen wie dort: hoechstens 8 feste Argumente, alle ganzzahlig oder Zeiger).
#include <objc/runtime.h>
#include <objc/message.h>
#include <ffi/ffi.h>
static int (*zv_)(void *); static uint64_t (*platz_)(uint64_t); static void *spf_; static _Atomic uintptr_t zvm_[4096]; static atomic_ulong zv_n;
extern id objc_msgSendSuper2(void);
typedef struct { void *(*holen)(void *); unsigned long k, o; } tlv_;
static int zusatz(void *imp) { // Antwort je Methode merken: Adresse * 2 + Antwort
  uintptr_t a = (uintptr_t)imp; _Atomic uintptr_t *p = &zvm_[(a >> 4 ^ a >> 16) & 4095]; uintptr_t w = atomic_load_explicit(p, memory_order_relaxed); if (w >> 1 == a) return w & 1;
  int j = zv_(imp) != 0; atomic_store_explicit(p, a << 1 | (uintptr_t)j, memory_order_relaxed); return j; }
static int glatt(const ffi_type *t) { return t->type == FFI_TYPE_POINTER || t->type == FFI_TYPE_INT || (t->type >= FFI_TYPE_UINT8 && t->type <= FFI_TYPE_SINT64); }
static void mein_ffi(ffi_cif *c, void (*fn)(void), void *r, void **av) {
  unsigned n = c->nargs; if (n < 3 || n > 8 || !av || c->rtype->type == FFI_TYPE_STRUCT || c->rtype->type == FFI_TYPE_LONGDOUBLE) goto normal;
  for (unsigned i = 0; i < n; i++) if (!glatt(c->arg_types[i])) goto normal;
  void *imp = (void *)fn; SEL s = *(SEL *)av[1];
  if ((void *)fn == (void *)objc_msgSend) { id o = *(id *)av[0]; if (!o || !s) goto normal; imp = (void *)class_getMethodImplementation(object_getClass(o), s); }
  else if ((void *)fn == (void *)objc_msgSendSuper2) { struct { id o; Class k; } *u = *(void **)av[0]; if (!u || !u->k || !s) goto normal; Class e = class_getSuperclass(u->k); if (!e) goto normal; imp = (void *)class_getMethodImplementation(e, s); }
  if (!imp || !zusatz(imp)) goto normal;
  { tlv_ *t = spf_; uint64_t sp = *(uint64_t *)t->holen(t); if (!sp || (sp & 7)) goto normal; uint64_t g = platz_(sp) / 8; unsigned m = g < 24 ? (unsigned)g : 24; if (!m) goto normal;
    ffi_cif d; ffi_type *ty[32]; void *w[32]; uint64_t z[24]; memcpy(z, (void *)sp, 8 * m); for (unsigned i = 0; i < n; i++) { ty[i] = c->arg_types[i]; w[i] = av[i]; } for (unsigned i = 0; i < m; i++) { ty[n + i] = &ffi_type_uint64; w[n + i] = &z[i]; }
    if (ffi_prep_cif_var(&d, c->abi, n, n + m, c->rtype, ty) != FFI_OK) goto normal;
    if (!atomic_fetch_add(&zv_n, 1)) sag("Zusatzargumente: erster Aufruf ergaenzt (%s)", sel_getName(s));
    ffi_call(&d, fn, r, w); return; }
normal: ffi_call(c, fn, r, av); }
static void *hostname_(const MH *h, intptr_t sl, const char *name) { // Adresse eines Namens in a2x selbst (auch Thread-Variablen, dort die Beschreibung)
  const struct load_command *l = (void *)(h + 1); const struct symtab_command *st = 0; const struct segment_command_64 *le = 0;
  for (uint32_t i = 0; i < h->ncmds; i++, l = (void *)((char *)l + l->cmdsize)) { if (l->cmd == LC_SYMTAB) st = (void *)l; if (l->cmd == LC_SEGMENT_64 && !strcmp(((struct segment_command_64 *)l)->segname, "__LINKEDIT")) le = (void *)l; }
  if (!st || !le) return 0; char *b = (char *)(le->vmaddr + sl - le->fileoff); struct { uint32_t x; uint8_t t, s; uint16_t d; uint64_t v; } *sy = (void *)(b + st->symoff);
  for (uint32_t i = 0; i < st->nsyms; i++) if ((sy[i].t & 0xee) == 0x0e && !strcmp(b + st->stroff + sy[i].x, name)) return (void *)(sy[i].v + sl); return 0; }
static void zusatz_an(const MH *h) {
  intptr_t sl = _dyld_get_image_vmaddr_slide(0); zv_ = dlsym(RTLD_MAIN_ONLY, "a2x_imp_is_variadic"); platz_ = dlsym(RTLD_MAIN_ONLY, "a2x_region_room"); spf_ = hostname_(h, sl, "___arm_sp");
  if (!zv_ || !platz_ || !spf_) { sag("Zusatzargumente: Uebersetzer unbekannt"); return; } sag("Zusatzargumente: %d Stelle(n)", haken(h, sl, "_ffi_call", (void *)mein_ffi)); }

// ---- 8. Ende einer Swift-Aufgabengruppe
// Bei "Optional von etwas mit Objekt-Zeiger" schreibt die Intel-Laufzeit fuer "keine weiteren" eine 2 (Bit 0 ist auf Intel vergeben), ARM-Programme vergleichen mit 1. Der Finder nahm
// die 2 als Objekt und stuerzte ab. Hier wird genau dieser eine Vergleich im Speicher des Finders geaendert; passt das Muster nicht genau einmal, bleibt alles, wie es ist.
static void listenende(void) {
  static const struct { const char *prog; uint32_t m[4]; int k; uint32_t alt, neu; } T[] = {
    { "Finder", { 0xa9c4d713, 0xf9404717, 0xf10006bf, 0x540004c1 }, 2, 0xf10006bf, 0xf1000abf }, // cmp x21,#1 -> #2
#ifdef PROBE
    { "a_arm", { 0xa9c4de75, 0xb40000d7, 0xaa1503f9, 0xf10006ff }, 3, 0xf10006ff, 0xf1000aff },
#endif
  };
  for (unsigned i = 0; i < sizeof T / sizeof *T; i++) { if (strcmp(getprogname(), T[i].prog)) continue; uint32_t *f = 0; int n = 0; intptr_t *vs = dlsym(RTLD_MAIN_ONLY, "a2x_alias_delta"); // a2x sperrt Seiten mit Programmcode und liest sie um diesen Abstand versetzt
    for (int r = 0; r < 2; r++) { intptr_t vz = r ? (vs ? *vs : 0) : 0; if (r && !vz) break; uintptr_t a = ab + vz, ende = ae + vz;
    while (a < ende) { mach_vm_address_t b = a; mach_vm_size_t g = 0; vm_region_basic_info_data_64_t v; mach_msg_type_number_t c = VM_REGION_BASIC_INFO_COUNT_64; mach_port_t o;
      if (mach_vm_region(mach_task_self(), &b, &g, VM_REGION_BASIC_INFO_64, (vm_region_info_t)&v, &c, &o) || b >= ende) break; uintptr_t s = b < a ? a : b, e = b + g > ende ? ende : b + g;
      if (v.protection & VM_PROT_READ) for (uint32_t *q = (uint32_t *)s; (uintptr_t)(q + 4) <= e; q++) if (*q == T[i].m[0] && !memcmp(q, T[i].m, 16)) { f = q; n++; } a = b + g; } }
    if (n != 1) { sag("Listenende: %d Stellen statt einer, nichts geaendert", n); continue; }
    sag("Listenende: %s", f[T[i].k] == T[i].alt && setze(f + T[i].k, &T[i].neu, 4) && f[T[i].k] == T[i].neu ? "berichtigt" : "NICHT berichtigt (Speicher gesperrt)"); } }

// ---- 9. Vorschau: fehlendes Apple-Framework SpatialPreview (Vision Pro)
// a2x fuehrt eine Liste der Stellen, an denen eine Funktion fehlt (Adresse der Stelle, Name). Was unser Ersatz kennt, wird dort eingetragen.
static void fehlende(const char *pfad, const char *anfang) {
  uint8_t *p = dlsym(RTLD_MAIN_ONLY, "a2x_missing_slot_note"); uint32_t *z = 0; struct { void **ort; const char *name; } *t = 0; if (!p) { sag("Ersatz: Uebersetzer unbekannt"); return; }
  for (int i = 0; i < 120 && !(z && t); i++) { if (!z && p[i] == 0x44 && p[i + 1] == 0x8b && p[i + 2] == 0x3d) z = (void *)(p + i + 7 + *(int32_t *)(p + i + 3)); if (!t && p[i] == 0x48 && p[i + 1] == 0x8d && p[i + 2] == 0x0d) t = (void *)(p + i + 7 + *(int32_t *)(p + i + 3)); }
  if (!z || !t || !lesbar(z, 4) || *z > 8192) { sag("Ersatz: Liste nicht gefunden"); return; }
  void *g = 0; int n = 0, da = 0, rest = 0; size_t al = strlen(anfang);
  for (uint32_t i = 0; i < *z; i++) { const char *s = t[i].name; if (!s) continue; if (*s == '_') s++; if (strncmp(s, anfang, al)) { rest++; if (laut) sag("  fehlt weiterhin: %s", t[i].name); continue; } da++;
    if (!g && !(g = dlopen(pfad, RTLD_NOW | RTLD_LOCAL))) { sag("Ersatz: %s", dlerror()); return; }
    void *f = dlsym(g, s); if (f && t[i].ort && lesbar(t[i].ort, 8) && setze(t[i].ort, &f, 8)) n++; else sag("Ersatz: %s nicht eingetragen", s); }
  sag("Ersatz: %d von %d Stellen eingetragen, %d andere fehlen", n, da, rest); }

__attribute__((constructor)) static void start(void) {
  laut = getenv("M27_LAUT") != 0; L = os_log_create("com.mac27.hilfe", "a2x"); const char *aus = getenv("M27_HILFE_AUS"); int maske = aus ? atoi(aus) : 0;
  if (!strcmp(getprogname(), "WindowServer")) { if (maske & 32) sag("Glas: ausgeschaltet"); else _dyld_register_func_for_add_image(glas_bild); return; } // im WindowServer nur das Glas, sonst nichts
  if (!strcmp(getprogname(), "ControlCenter")) { if (maske & 64) sag("Kontrollzentrum: ausgeschaltet"); else if (zu_oft()) sag("zu viele Neustarts, Hilfe bleibt aus"); else kontrollzentrum(); return; }
  if (!strcmp(getprogname(), "Preview")) { // nur diese zwei Teile; keine Notbremse, denn ohne den Ersatz stuerzt die Vorschau sicher ab
    const MH *v = (const MH *)_dyld_get_image_header(0); if (v && v->filetype == MH_EXECUTE && v->cputype == CPU_TYPE_X86_64) { if (!(maske & 128)) zusatz_an(v); if (!(maske & 512)) fehlende(getenv("M27_ERSATZ") ? getenv("M27_ERSATZ") : "/Library/NullMoth/lib/spatialvorschau.dylib", "$s14SpatialPreview"); } return; }
  setenv("RB_DISABLE_GPU", "1", 1); // RenderBox von 27 setzt Apple-Grafikchips voraus (Bildinhalt zuruecklesen)
  if (zu_oft()) { sag("zu viele Neustarts, Hilfe bleibt aus"); return; }
  const MH *h = (const MH *)_dyld_get_image_header(0); if (!h || h->filetype != MH_EXECUTE || h->cputype != CPU_TYPE_X86_64) return;
  uintptr_t *tb = dlsym(RTLD_MAIN_ONLY, "__arm_text_base"), *ts = dlsym(RTLD_MAIN_ONLY, "__arm_text_size"); char *ms = dlsym(RTLD_MAIN_ONLY, "__arm2x86_objc_msgSend"), *me = dlsym(RTLD_MAIN_ONLY, "__arm2x86_objc_msgSendSuper2");
  cb_ = dlsym(RTLD_MAIN_ONLY, "__arm2x86_cb"); nah_ = dlsym(RTLD_MAIN_ONLY, "__arm2x86_cb_near");
  if (!(maske & 1) && ms && me && me > ms) { von_ = (uintptr_t)ms; bis_ = (uintptr_t)me; sag("Selbstzeiger: %d Stelle(n) umgelenkt", haken(h, _dyld_get_image_vmaddr_slide(0), "_memcpy", (void *)kopie)); }
  if (!(maske & 128) && strcmp(getprogname(), "loginwindow")) zusatz_an(h); // das Anmeldeprogramm bleibt, wie es war: stuerzt es ab, endet die Sitzung
  // 3: Stelle suchen, an der a2x aus einem Aufruf zurueckkehrt (Befehlsfolge muss genau einmal vorkommen)
  if (!(maske & 8)) { unsigned long g = 0; uint8_t *t = getsectiondata(h, "__TEXT", "__text", &g), *f = 0; int za = 0; static const uint8_t m[] = { 0x49,0x89,0x06,0x49,0x89,0x56,0x08,0xf3,0x0f,0x7e,0xc0,0x66,0x0f,0x7f,0x03,0xf3,0x0f,0x7e,0xc1,0x66,0x0f,0x7f,0x43,0x10 };
    for (uint8_t *q = t; q && (q = memmem(q, g - (size_t)(q - t), m, sizeof m)); q++) { f = q; za++; }
    void *cg = dlsym(RTLD_DEFAULT, "CGRegionGetBoundingBox");
    if (za == 1 && cg) { nach_ = (uintptr_t)f; box_ = (CGRect_ (*)(void *))cg; int hk = haken(h, _dyld_get_image_vmaddr_slide(0), "_dlsym", (void *)mein_dlsym); sag("Rechteck-Rueckgabe: %d Stelle(n), %d Importe", hk, importe(cg, (void *)box_sprung)); } else sag("Rechteck-Rueckgabe: Uebersetzer unbekannt (%d)", za); }
  if (!tb || !ts || !cb_ || !nah_) { sag("Uebersetzer unbekannt, Tabellen unveraendert"); return; }
  ab = *tb; ae = ab + *ts; sag("Programm: Text %lx-%lx", ab, ae);
  if (!(maske & 256)) listenende();
  if (!(maske & 16)) { mach_timebase_info_data_t z; if (!mach_timebase_info(&z) && z.numer && !pthread_key_create(&uhr_, 0)) { takt_ = 20000000ULL * z.denom / z.numer; sag("Nachfragen: %d Stelle(n)", haken(h, _dyld_get_image_vmaddr_slide(0), "_thread_get_exception_ports", (void *)mein_ports)); } }
  if (maske & 2) return;
  unsigned long n = 0; int32_t *p = ab ? proto(&n) : 0; if (!p || !lesbar(p, 4)) { sag("keine Swift-Tabellen"); return; }
  int v = tabellen(p, n), ty = 0; if (!(maske & 4)) for (int i = 0; i < datn; i++) if (lesbar((void *)dat[i].a, 8) && lesbar((void *)(dat[i].a + dat[i].n - 8), 8)) ty += typtabellen(dat[i].a, dat[i].n);
  sag("schneller Einsprung: %d Vergleiche, %d Typen", v, ty); }
