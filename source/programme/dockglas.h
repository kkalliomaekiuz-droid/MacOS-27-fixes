// Dock-Menue: Hintergrund wie bei allen anderen Menues.
// AppKit zeichnet das Dock-Menue als Sprechblase (_NSPopupMenuWindowPopoverFrame): eigene Glasart (21) und eine Form, die RenderBox im Programm erst als Bild ausrechnet.
// Unter macOS 27 auf der RX 570 bleibt dieser Hintergrund durchsichtig, normale Menues (Glasart 0, Unterart "menu", einfache runde Form) sind in Ordnung.
// Hier bekommt der Rahmen genau diese Werte. Der kleine Pfeil faellt dadurch weg. Ausschalten: Datei /Library/Mac27-Diagnose/dockglas-aus anlegen.
#define M27_RADIUS 12.0 // Radius der normalen Glas-Menues in AppKit 27
static CGRect m27_innen(id s, CGRect r) { return ((CGRect (*)(id, SEL, CGRect, NSUInteger))objc_msgSend_stret)(s, @selector(contentRectForFrameRect:styleMask:), r, 0); }
// Umriss des Rahmens (Fenstermaske und Fensterschatten): rundes Rechteck ohne Pfeil. Das Glas selbst bekommt ihn in m27_formen wieder abgenommen und nimmt seine eigene runde Form.
static CGPathRef m27_form(id s, SEL c, CGRect r) { CGRect i = m27_innen(s, r); if (CGRectIsNull(i) || i.size.width < 2 * M27_RADIUS || i.size.height < 2 * M27_RADIUS) return NULL; return CGPathCreateWithRoundedRect(i, M27_RADIUS, M27_RADIUS, NULL); }
static NSInteger m27_art(id s, SEL c) { return 0; }
static NSView *m27_glas(NSView *v) { for (NSView *k in v.subviews) if ([k isKindOfClass:NSClassFromString(@"NSGlassEffectView")]) return k; return nil; }
static void m27_einstellen(NSView *rahmen) { NSView *g = m27_glas(rahmen); SEL u = NSSelectorFromString(@"set_subvariant:"), a = NSSelectorFromString(@"set_adaptiveAppearance:"), v = NSSelectorFromString(@"set_variant:");
  if ([g respondsToSelector:@selector(setCornerRadius:)]) ((void (*)(id, SEL, CGFloat))objc_msgSend)(g, @selector(setCornerRadius:), M27_RADIUS);
  if ([g respondsToSelector:v]) ((void (*)(id, SEL, NSInteger))objc_msgSend)(g, v, 0);
  if ([g respondsToSelector:a]) ((void (*)(id, SEL, NSInteger))objc_msgSend)(g, a, 1);
  if ([g respondsToSelector:u]) ((void (*)(id, SEL, id))objc_msgSend)(g, u, @"menu"); }
// Das Glas fuellt sonst den ganzen Rahmen samt Rand fuer den Pfeil: auf die Menueflaeche setzen
static void m27_lage(NSView *r) { NSView *g = m27_glas(r); CGRect b = r.bounds, i = m27_innen(r, b); if (!g || CGRectIsNull(i) || i.size.width <= 0 || i.size.height <= 0) return; CGFloat u = NSMinY(i), o = NSMaxY(b) - NSMaxY(i); // contentRect zaehlt von unten
  for (NSLayoutConstraint *k in r.constraints) if (k.firstItem == g && k.secondItem == r && k.firstAttribute == k.secondAttribute) switch (k.firstAttribute) {
    case NSLayoutAttributeLeading: k.constant = NSMinX(i); break; case NSLayoutAttributeTrailing: k.constant = NSMaxX(i) - NSMaxX(b); break;
    case NSLayoutAttributeTop: k.constant = o; break; case NSLayoutAttributeBottom: k.constant = -u; break; default: break; } }
// Das einfache Glas wirft einen eigenen Schatten ueber die Menueflaeche hinaus; das Fenster ist dafuer zu klein, er endete an einer harten Kante. Den Schatten zeichnet hier ohnehin das Fenster.
static void m27_schatten(NSView *r) { NSView *g = m27_glas(r); if (!g) return; g.clipsToBounds = YES; g.layer.cornerRadius = M27_RADIUS; g.layer.masksToBounds = YES; }
static void (*m27_form_alt)(id, SEL, BOOL, BOOL);
static void m27_formen(id s, SEL c, BOOL w, BOOL i) { m27_form_alt(s, c, w, i); NSView *g = m27_glas(s); if ([g respondsToSelector:NSSelectorFromString(@"_setPath:")]) ((void (*)(id, SEL, CGPathRef))objc_msgSend)(g, NSSelectorFromString(@"_setPath:"), NULL); m27_lage(s); m27_schatten(s);
  static bool einmal; CGRect f = m27_innen(s, [(NSView *)s bounds]); if (!einmal && g && f.size.width > 1 && f.size.height > 1) { einmal = true; sag([NSString stringWithFormat:@"Glas: runde Form gesetzt, Menue %gx%g", f.size.width, f.size.height]); } }
static id (*m27_init_alt)(id, SEL, CGRect);
static id m27_init(id s, SEL c, CGRect r) { id e = m27_init_alt(s, c, r); if (e) m27_einstellen(e); return e; }
static NSString *dockglas(void) {
  if (access("/Library/Mac27-Diagnose/dockglas-aus", F_OK) == 0) return @"ausgeschaltet";
  Class k = NSClassFromString(@"_NSPopupMenuWindowPopoverFrame"); SEL f = NSSelectorFromString(@"_copyFrameMaskPathInRect:"), v = NSSelectorFromString(@"_glassVariant"), i = @selector(initWithFrame:), t = NSSelectorFromString(@"tileAndSetWindowShape:updateContentView:");
  Method mf = k ? class_getInstanceMethod(k, f) : 0, mv = k ? class_getInstanceMethod(k, v) : 0, mi = k ? class_getInstanceMethod(k, i) : 0, mt = k ? class_getInstanceMethod(k, t) : 0;
  if (!mf || !mv || !mi || !mt || !class_getInstanceMethod(k, @selector(contentRectForFrameRect:styleMask:))) return @"AppKit unbekannt, nichts geaendert";
  m27_form_alt = (void *)method_getImplementation(mt); class_replaceMethod(k, t, (IMP)m27_formen, method_getTypeEncoding(mt));
  m27_init_alt = (void *)method_getImplementation(mi); // nur in der Unterklasse fuer Menues ersetzen, normale Popover bleiben unveraendert
  class_replaceMethod(k, i, (IMP)m27_init, method_getTypeEncoding(mi)); class_replaceMethod(k, f, (IMP)m27_form, method_getTypeEncoding(mf)); class_replaceMethod(k, v, (IMP)m27_art, method_getTypeEncoding(mv));
  return @"eingebaut"; }
