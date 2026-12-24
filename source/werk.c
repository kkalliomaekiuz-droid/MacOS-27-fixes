// Werkzeug der beiden Mac27-Apps. Liest nur Tahoe und das KDK, schreibt nur in den Arbeitsordner, den ihm das Skript nennt.
//   werk treiber <liste> <differenzen> <ordner> [cache]   Treiber aus Tahoes Cache bzw. Tahoes Dateien plus Differenz herstellen und pruefen
//   werk treiberpruef <liste> <extensions>                 0 = alle Dateien stimmen, 1 = nicht, 2 = keine da
//   werk bilder | auszug | namen | laden                   Treiber aus dem Cache eines beliebigen Tahoe 26 herstellen, siehe auszug.h
//   werk flick <datei> <symbol> <abstand> <alt> <neu>      eine Stelle in einem Kext aendern (nur wenn dort genau <alt> steht)
//   werk kcpruef <kc>                                      0 = Sammlung enthaelt alle AMD-Kexte samt den drei Aenderungen
//   werk duenn <datei> <ziel>                              nur den Intel-Teil uebernehmen
//   werk ladebefehl <datei> <bibliothek>                   Bibliothek beim Start mitladen
//   werk besitzer <abbild> <uid> <gid>                     Eintraege in einem HFS-Abbild auf root setzen (kmutil nimmt nur root-Dateien)
#include <CommonCrypto/CommonDigest.h>
#include <compression.h>
#include <dispatch/dispatch.h>
#include <fcntl.h>
#include <libkern/OSByteOrder.h>
#include <mach-o/fat.h>
#include <mach-o/loader.h>
#include <mach-o/nlist.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
typedef struct { uint8_t *p; size_t n; } Teil;
static void ende(const char *f, ...) { va_list a; va_start(a, f); fprintf(stderr, "ERROR: "); vfprintf(stderr, f, a); fprintf(stderr, "\n"); va_end(a); exit(1); }
static int liesdatei(const char *pf, Teil *t) { // nur lesen, eigene Kopie im Speicher
  int f = open(pf, O_RDONLY); struct stat s; if (f < 0) return 0; if (fstat(f, &s) || !S_ISREG(s.st_mode)) { close(f); return 0; }
  t->n = s.st_size; t->p = malloc(t->n + 8); if (!t->p) ende("out of memory"); size_t o = 0; while (o < t->n) { ssize_t r = read(f, t->p + o, t->n - o > (1u << 30) ? 1u << 30 : t->n - o); if (r <= 0) break; o += r; }
  close(f); if (o != t->n) { free(t->p); return 0; } memset(t->p + t->n, 0, 8); return 1; }
static void schreib(const char *pf, const uint8_t *p, size_t n, int modus) {
  char neu[2048]; snprintf(neu, sizeof neu, "%s.neu", pf); int f = open(neu, O_WRONLY | O_CREAT | O_TRUNC, 0644); if (f < 0) ende("cannot write %s", neu);
  size_t o = 0; while (o < n) { ssize_t r = write(f, p + o, n - o > (1u << 30) ? 1u << 30 : n - o); if (r <= 0) ende("cannot write %s", neu); o += r; } fchmod(f, modus); if (close(f) || rename(neu, pf)) ende("cannot create %s", pf); }
static void summe(const uint8_t *p, size_t n, char *x) { uint8_t h[32]; CC_SHA256_CTX c; CC_SHA256_Init(&c); while (n) { size_t k = n > (1u << 30) ? 1u << 30 : n; CC_SHA256_Update(&c, p, (CC_LONG)k); p += k; n -= k; } CC_SHA256_Final(h, &c); for (int i = 0; i < 32; i++) sprintf(x + 2 * i, "%02x", h[i]); }

// ---- Tahoes Cache
typedef struct { uint64_t a, n, o, so; uint8_t *m; size_t g; } Karte;
static Karte karte[256]; static int karten;
static uint32_t u32(const uint8_t *p) { uint32_t v; memcpy(&v, p, 4); return v; }
static uint64_t u64(const uint8_t *p) { uint64_t v; memcpy(&v, p, 8); return v; }
static uint16_t u16(const uint8_t *p) { uint16_t v; memcpy(&v, p, 2); return v; }
static int cache_auf(const char *basis) {
  for (int i = 0; i < 100; i++) { char pf[2048]; if (i) snprintf(pf, sizeof pf, "%s.%02d", basis, i); else snprintf(pf, sizeof pf, "%s", basis);
    int f = open(pf, O_RDONLY); struct stat s; if (f < 0) { if (i) break; return 0; } fstat(f, &s); uint8_t *m = mmap(0, s.st_size, PROT_READ, MAP_PRIVATE, f, 0); close(f); if (m == MAP_FAILED || s.st_size < 0x4000 || memcmp(m, "dyld_v1", 7)) return 0;
    uint32_t mo = u32(m + 0x138), mc = u32(m + 0x13c); if (mc > 32 || mo + 56ull * mc > (uint64_t)s.st_size) return 0;
    for (uint32_t k = 0; k < mc && karten < 256; k++) { uint8_t *q = m + mo + 56 * k; Karte c = { u64(q), u64(q + 8), u64(q + 16), u64(q + 32) ? u64(q + 24) : 0, m, (size_t)s.st_size }; if (c.o + c.n <= c.g && c.so < c.g) karte[karten++] = c; } }
  return karten > 0; }
static void kette(uint8_t *d, size_t n, size_t q, uint64_t mask, uint64_t add, int sh) {
  while (q + 8 <= n) { uint64_t w = u64(d + q), z = w & ~mask; if (z) z += add; memcpy(d + q, &z, 8); w = (w & mask) >> sh; if (!w) break; q += w; } }
static int seiten(uint64_t a, uint64_t n, uint8_t *aus) { // Zeiger werden auf ihren echten Wert aufgeloest (Zeigerformat 2)
  for (int i = 0; i < karten; i++) { Karte *c = karte + i; if (a < c->a || a + n > c->a + c->n) continue;
    uint64_t p0 = (a - c->a) & ~4095ull, p1 = (a - c->a + n + 4095) & ~4095ull; if (p1 > c->n) p1 = c->n; size_t g = p1 - p0; uint8_t *d = malloc(g + 8); if (!d) return 0; memcpy(d, c->m + c->o + p0, g);
    if (c->so) { const uint8_t *s = c->m + c->so; if (u32(s) != 2 || u32(s + 4) != 4096) { free(d); return 0; } uint32_t st = u32(s + 8), ex = u32(s + 16); uint64_t mask = u64(s + 24), add = u64(s + 32); int sh = __builtin_ctzll(mask) - 2;
      for (uint64_t pg = p0 / 4096; pg < (p1 + 4095) / 4096; pg++) { uint16_t x = u16(s + st + 2 * pg); size_t b = pg * 4096 - p0; if (x == 0x4000) continue;
        if (x & 0x8000) { for (uint32_t j = x & 0x3fff;; j++) { uint16_t y = u16(s + ex + 2 * j); kette(d, g, b + (y & 0x3fff) * 4, mask, add, sh); if (y & 0x8000) break; } } else kette(d, g, b + x * 4, mask, add, sh); } }
    memcpy(aus, d + (a - c->a - p0), n); free(d); return 1; }
  return 0; }

// ---- Liste: art|datei|groesse|soll|differenz|plan        art: cache, platte, gleich
typedef struct { char art[8], datei[256], soll[65], diff[80], plan[600]; size_t n; } Zeile;
static Zeile *zeilen; static int anzahl;
static void liste_lesen(const char *pf) { FILE *f = fopen(pf, "r"); if (!f) ende("list is missing"); char z[1400]; zeilen = calloc(200, sizeof *zeilen);
  while (fgets(z, sizeof z, f) && anzahl < 200) { z[strcspn(z, "\n")] = 0; if (!*z || *z == '#') continue; char *r = z, *t[6] = {0}; for (int i = 0; i < 6; i++) t[i] = strsep(&r, "|"); if (!t[5] || strstr(t[1], "..")) ende("list is damaged"); Zeile *q = zeilen + anzahl++;
    strlcpy(q->art, t[0], sizeof q->art); strlcpy(q->datei, t[1], sizeof q->datei); q->n = strtoull(t[2], 0, 10); strlcpy(q->soll, t[3], 65); strlcpy(q->diff, t[4], sizeof q->diff); strlcpy(q->plan, t[5], sizeof q->plan); } fclose(f); if (!anzahl) ende("list is empty"); }
static const char *baue(Zeile *q, const char *diffs, const char *ordner) { // NULL = in Ordnung, sonst Grund
  char pf[2048], x[65]; snprintf(pf, sizeof pf, "%s/%s", ordner, q->datei); Teil t = {0}, d = {0}; uint8_t *b = calloc(1, q->n + 8), *e; const char *r = NULL; if (!b) return "out of memory";
  if (strcmp(q->art, "cache")) { if (!liesdatei(pf, &t)) { free(b); return "missing in Tahoe"; } memcpy(b, t.p, t.n < q->n ? t.n : q->n); if (t.n > q->n || !strcmp(q->art, "gleich")) { if (!strcmp(q->art, "gleich") && t.n != q->n) r = "different size in Tahoe"; } free(t.p); }
  else { size_t o = 0; char *p = q->plan, *s; while ((s = strsep(&p, ",")) && *s) { char *k; uint64_t a = strtoull(s, &k, 16), n = *k == ':' ? strtoull(k + 1, 0, 10) : 0; if (o + n > q->n) { r = "bad build plan"; break; } if (a && !seiten(a, n, b + o)) { r = "not in the cache of this Tahoe"; break; } o += n; } }
  if (!r && *q->diff) { char dp[2048]; snprintf(dp, sizeof dp, "%s/%s", diffs, q->diff); if (!liesdatei(dp, &d)) r = "difference file is missing"; else { e = malloc(q->n + 1); size_t g = e ? compression_decode_buffer(e, q->n + 1, d.p, d.n, NULL, COMPRESSION_LZMA) : 0; if (g != q->n) r = "cannot read the difference file"; else for (size_t i = 0; i < q->n; i++) b[i] ^= e[i]; free(e); free(d.p); } }
  if (!r) { summe(b, q->n, x); if (strcmp(x, q->soll)) r = "checksum does not match (different Tahoe?)"; }
  if (!r && strcmp(q->art, "gleich")) { char o[2048]; strlcpy(o, pf, sizeof o); *strrchr(o, '/') = 0; mkdir(o, 0755); schreib(pf, b, q->n, strstr(q->datei, "/MacOS/") || strstr(q->datei, ".dylib") ? 0755 : 0644); }
  free(b); return r; }
static int treiber(const char *l, const char *diffs, const char *ordner, const char *cache) {
  liste_lesen(l); if (!cache_auf(cache)) ende("cannot read the cache of Tahoe: %s", cache); const char **r = calloc(anzahl, sizeof *r); __block _Atomic int schlecht = 0;
  dispatch_apply(anzahl, dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^(size_t i) { r[i] = baue(zeilen + i, diffs, ordner); if (r[i]) schlecht++; });
  for (int i = 0; i < anzahl; i++) if (r[i]) fprintf(stderr, "%s: %s\n", zeilen[i].datei, r[i]); printf("%d of %d driver files built and checked\n", anzahl - schlecht, anzahl); return schlecht ? 3 : 0; }
static int treiberpruef(const char *l, const char *ordner) {
  liste_lesen(l); __block _Atomic int gut = 0, da = 0;
  dispatch_apply(anzahl, dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^(size_t i) { char pf[2048], x[65]; Teil t; snprintf(pf, sizeof pf, "%s/%s", ordner, zeilen[i].datei); if (!liesdatei(pf, &t)) return; da++; summe(t.p, t.n, x); free(t.p); if (!strcmp(x, zeilen[i].soll)) gut++; });
  printf("%d of %d driver files match\n", (int)gut, anzahl); return gut == anzahl ? 0 : da ? 1 : 2; }

// ---- Kexte
static struct mach_header_64 *kopf(uint8_t *p, size_t n, const char *was) { struct mach_header_64 *h = (void *)p; if (n < 4096 || h->magic != MH_MAGIC_64 || h->cputype != CPU_TYPE_X86_64 || sizeof *h + h->sizeofcmds > n) ende("%s is not an Intel program", was); return h; }
static size_t hex(const char *s, uint8_t *z, size_t g) { size_t n = strlen(s) / 2; if (n > g || strlen(s) % 2) ende("bad hex value"); for (size_t i = 0; i < n; i++) { unsigned v; if (sscanf(s + 2 * i, "%2x", &v) != 1) ende("bad hex value"); z[i] = v; } return n; }
static int flick(const char *pf, const char *sym, const char *ab, const char *alt, const char *neu) {
  Teil t; struct stat st; if (!liesdatei(pf, &t) || stat(pf, &st)) ende("%s is missing", pf); struct mach_header_64 *h = kopf(t.p, t.n, pf); uint64_t ta = 0, tl = 0, tf = 0; struct symtab_command *sy = 0; struct load_command *l = (void *)(h + 1);
  for (uint32_t i = 0; i < h->ncmds; i++, l = (void *)((char *)l + l->cmdsize)) { if (l->cmd == LC_SYMTAB) sy = (void *)l; if (l->cmd == LC_SEGMENT_64) { struct segment_command_64 *g = (void *)l; struct section_64 *s = (void *)(g + 1); for (uint32_t k = 0; k < g->nsects; k++) if (!strncmp(s[k].sectname, "__text", 16)) { ta = s[k].addr; tl = s[k].size; tf = s[k].offset; } } }
  if (!sy || !tl || tf + tl > t.n || sy->symoff + 16ull * sy->nsyms > t.n || sy->stroff + (uint64_t)sy->strsize > t.n) ende("%s: unknown layout", pf);
  struct nlist_64 *n = (void *)(t.p + sy->symoff); char *z = (char *)t.p + sy->stroff; uint8_t a[32], b[32]; size_t la = hex(alt, a, 32), lb = hex(neu, b, 32); if (la != lb) ende("bad length");
  for (uint32_t i = 0; i < sy->nsyms; i++) { if ((n[i].n_type & N_STAB) || (n[i].n_type & N_TYPE) != N_SECT || n[i].n_un.n_strx >= sy->strsize || strcmp(z + n[i].n_un.n_strx, sym)) continue;
    uint64_t o = n[i].n_value - ta + tf + strtoull(ab, 0, 16); if (o < tf || o + la > tf + tl) ende("%s: position out of range", sym); if (!memcmp(t.p + o, b, lb)) { printf("%s: already patched\n", sym); return 0; }
    if (memcmp(t.p + o, a, la)) ende("%s: unexpected content, this KDK does not match", sym); memcpy(t.p + o, b, lb); schreib(pf, t.p, t.n, st.st_mode & 0777); printf("%s: patched\n", sym); return 0; }
  ende("%s: function not found", sym); return 1; }
static int kcpruef(const char *pf) {
  static const char *k[] = { "com.apple.kext.AMD9500Controller", "com.apple.kext.AMDFramebuffer", "com.apple.kext.AMDSupport", "com.apple.kext.AMDRadeonServiceManager", "com.apple.kext.AMDRadeonX4000", "com.apple.kext.AMDRadeonX4000HWServices", "com.apple.kext.AMDRadeonX4000HWLibs", "com.apple.driver.AppleMCCSControl", "com.nullmoth.NMXAudio" };
  // Bytefolgen rund um die drei Aenderungen (ohne Adressen, die sich beim Bau verschieben)
  static const char *w[] = { "31c039c8eb07c745f4bc0200e0", "31c0483b8550feffff90e939080000", "c6809804000005c6806d0f0300ff" };
  Teil t; if (!liesdatei(pf, &t)) { printf("no collection found\n"); return 2; } struct mach_header_64 *h = (void *)t.p; if (t.n < 4096 || h->magic != MH_MAGIC_64 || h->filetype != MH_FILESET) ende("not a kext collection"); int fehlt = 0;
  for (int i = 0; i < 9; i++) { struct load_command *l = (void *)(h + 1); uint64_t o = 0; for (uint32_t c = 0; c < h->ncmds; c++, l = (void *)((char *)l + l->cmdsize)) if (l->cmd == LC_FILESET_ENTRY) { struct fileset_entry_command *e = (void *)l; if (!strcmp((char *)l + e->entry_id.offset, k[i])) o = e->fileoff; }
    if (!o || o + 4096 > t.n) { printf("missing: %s\n", k[i]); fehlt++; continue; } if (i > 2) continue;
    struct mach_header_64 *m = (void *)(t.p + o); l = (void *)(m + 1); int gut = 0; uint8_t b[32]; size_t n = hex(w[i], b, 32);
    for (uint32_t c = 0; c < m->ncmds; c++, l = (void *)((char *)l + l->cmdsize)) if (l->cmd == LC_SEGMENT_64) { struct segment_command_64 *g = (void *)l; struct section_64 *s = (void *)(g + 1); for (uint32_t q = 0; q < g->nsects; q++) if (!strncmp(s[q].sectname, "__text", 16) && s[q].offset + s[q].size <= t.n && memmem(t.p + s[q].offset, s[q].size, b, n)) gut = 1; }
    if (!gut) { printf("not patched: %s\n", k[i]); fehlt++; } }
  if (!fehlt) printf("all AMD kexts present and patched\n"); return fehlt ? 1 : 0; }

static int duenn(const char *q, const char *z) { Teil t; if (!liesdatei(q, &t)) ende("%s is missing", q); struct fat_header *f = (void *)t.p; uint8_t *p = t.p; size_t n = t.n;
  if (t.n > 4096 && OSSwapBigToHostInt32(f->magic) == FAT_MAGIC) { struct fat_arch *a = (void *)(f + 1); p = 0; for (uint32_t i = 0; i < OSSwapBigToHostInt32(f->nfat_arch) && i < 8; i++) if (OSSwapBigToHostInt32(a[i].cputype) == CPU_TYPE_X86_64) { p = t.p + OSSwapBigToHostInt32(a[i].offset); n = OSSwapBigToHostInt32(a[i].size); } if (!p || p + n > t.p + t.n) ende("%s has no Intel part", q); }
  kopf(p, n, q); schreib(z, p, n, 0755); return 0; }
static int ladebefehl(const char *pf, const char *lib) { Teil t; if (!liesdatei(pf, &t)) ende("%s is missing", pf); struct mach_header_64 *h = kopf(t.p, t.n, pf); struct load_command *l = (void *)(h + 1); uint64_t frei = t.n; size_t g = (sizeof(struct dylib_command) + strlen(lib) + 8) & ~7ull;
  for (uint32_t i = 0; i < h->ncmds; i++, l = (void *)((char *)l + l->cmdsize)) { if (l->cmd == LC_LOAD_DYLIB && !strcmp((char *)l + ((struct dylib_command *)l)->dylib.name.offset, lib)) return 0; if (l->cmd == LC_SEGMENT_64) { struct segment_command_64 *s = (void *)l; struct section_64 *k = (void *)(s + 1); for (uint32_t j = 0; j < s->nsects; j++) if (k[j].offset && k[j].offset < frei) frei = k[j].offset; } }
  size_t o = sizeof *h + h->sizeofcmds; if (o + g > frei) ende("no room for the load command"); for (size_t i = 0; i < g; i++) if (t.p[o + i]) ende("space already used");
  struct dylib_command *d = (void *)(t.p + o); d->cmd = LC_LOAD_DYLIB; d->cmdsize = (uint32_t)g; d->dylib.name.offset = sizeof *d; d->dylib.timestamp = 2; d->dylib.current_version = d->dylib.compatibility_version = 0x10000; strcpy((char *)(d + 1), lib); h->ncmds++; h->sizeofcmds += g; schreib(pf, t.p, t.n, 0755); return 0; }
static int besitzer(const char *pf, uint32_t uid, uint32_t gid) { Teil t; if (!liesdatei(pf, &t)) ende("%s is missing", pf); int n = 0; uint32_t u = OSSwapHostToBigInt32(uid), g = OSSwapHostToBigInt32(gid);
  for (size_t i = 0; i + 12 <= t.n; i += 2) if (!memcmp(t.p + i, &u, 4) && !memcmp(t.p + i + 4, &g, 4)) { uint16_t m = OSReadBigInt16(t.p, i + 10); if (m == 0100755 || m == 0100644 || m == 0040755) { memset(t.p + i, 0, 8); n++; } }
  schreib(pf, t.p, t.n, 0644); printf("%d entries set to root\n", n); return 0; }
#include "auszug.h"
int main(int c, char **v) {
  if (c == 5 && !strcmp(v[1], "auszug")) return auszug(v[2], v[3], v[4]);
  if (c == 3 && !strcmp(v[1], "bilder")) return amdbilder(v[2]);
  if (c == 3 && !strcmp(v[1], "laden")) return laden(v[2]);
  if (c >= 5 && !strcmp(v[1], "namen")) return namenpruef(v[2], v[3], c - 4, v + 4);
  if (c >= 5 && !strcmp(v[1], "treiber")) return treiber(v[2], v[3], v[4], c > 5 ? v[5] : "/System/Volumes/Preboot/Cryptexes/OS/System/Library/dyld/dyld_shared_cache_x86_64h");
  if (c == 4 && !strcmp(v[1], "treiberpruef")) return treiberpruef(v[2], v[3]);
  if (c == 7 && !strcmp(v[1], "flick")) return flick(v[2], v[3], v[4], v[5], v[6]);
  if (c == 3 && !strcmp(v[1], "kcpruef")) return kcpruef(v[2]);
  if (c == 4 && !strcmp(v[1], "duenn")) return duenn(v[2], v[3]);
  if (c == 4 && !strcmp(v[1], "ladebefehl")) return ladebefehl(v[2], v[3]);
  if (c == 5 && !strcmp(v[1], "besitzer")) return besitzer(v[2], atoi(v[3]), atoi(v[4]));
  fprintf(stderr, "unknown command\n"); return 64; }
