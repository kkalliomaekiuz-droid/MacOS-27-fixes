// Bruecke fuer Tahoes DockHelper (echte x86-Fassung) unter macOS 27: Das Dock von 27 ruft das Kontextmenue mit einem zusaetzlichen Wert
// (touchInitiated) auf. Die Bruecke nimmt diesen Aufruf an und reicht ihn an die Tahoe-Funktion weiter. Kommt die Lage des Dock-Symbols
// verfaelscht an (vier float-Werte, durch den Uebersetzer), wird die Mausposition genommen. Protokoll: /tmp/mac27-dockmenue.log
#import <AppKit/AppKit.h>
#import <objc/message.h>
#import <objc/runtime.h>
#import <QuartzCore/QuartzCore.h>
#import <unistd.h>
typedef struct FloatRect { float left, top, right, bottom; } FloatRect;
@protocol M27Dock
- (void)popupWithMenu:(NSData *)m direction:(NSInteger)d rect:(FloatRect)r dark:(bool)k orientation:(NSInteger)o fromKeyboard:(bool)f touchInitiated:(bool)t accessibilityContainer:(NSData *)a withReply:(void (^)(NSData *))w;
- (void)popupWithMenu:(NSData *)m direction:(NSInteger)d rect:(FloatRect)r dark:(BOOL)k orientation:(NSInteger)o fromKeyboard:(BOOL)f accessibilityContainer:(NSData *)a withReply:(void (^)(NSData *))w;
- (void)cancelCurrentMenuByUser:(bool)u;
@end
static void sag(NSString *t) { FILE *f = fopen("/tmp/mac27-dockmenue.log", "a"); if (!f) return; time_t j = time(NULL); char z[32]; strftime(z, sizeof z, "%F %T", localtime(&j)); fprintf(f, "%s %d %s\n", z, getpid(), t.UTF8String); fclose(f); }
#include "dockglas.h"
static FloatRect lage(FloatRect r, bool tastatur, NSInteger o) {
  NSRect h = NSScreen.screens.firstObject.frame; NSPoint m = NSEvent.mouseLocation; float x = m.x, y = NSMaxY(h) - m.y;
  bool gut = r.right > r.left && r.bottom > r.top && r.right - r.left < 600 && r.bottom - r.top < 600;
  if (gut && !tastatur) gut = x > r.left - 60 && x < r.right + 60 && y > r.top - 60 && y < r.bottom + 60;
  FloatRect e = gut ? r : (FloatRect){ x - 32, y - 32, x + 32, y + 32 };
  sag([NSString stringWithFormat:@"Menue: Lage %g %g %g %g, Maus %g %g, Seite %ld, Tastatur %d -> %s", r.left, r.top, r.right, r.bottom, x, y, (long)o, tastatur, gut ? "Lage stimmt" : "Mausposition genommen"]);
  return e;
}
static void neu(id self, SEL s, NSData *m, NSInteger d, FloatRect r, bool k, NSInteger o, bool f, bool t, NSData *a, void (^w)(NSData *)) {
  void (^tun)(void) = ^{ FloatRect e = lage(r, f, o);
    ((void (*)(id, SEL, NSData *, NSInteger, FloatRect, BOOL, NSInteger, BOOL, NSData *, void (^)(NSData *)))objc_msgSend)(self, @selector(popupWithMenu:direction:rect:dark:orientation:fromKeyboard:accessibilityContainer:withReply:), m, d, e, k, o, f, a, w); };
  tun();
}
static id (*alt)(id, SEL, Protocol *);
static id schnittstelle(id self, SEL s, Protocol *p) {
  if (p && strstr(protocol_getName(p), "DockHelperProtocol")) p = @protocol(M27Dock);
  return alt(self, s, p);
}
__attribute__((constructor)) static void an(void) { @autoreleasepool {
  Class c = objc_getClass("_TtC10DockHelper10DockHelper"); SEL n = @selector(popupWithMenu:direction:rect:dark:orientation:fromKeyboard:touchInitiated:accessibilityContainer:withReply:);
  struct objc_method_description b = protocol_getMethodDescription(@protocol(M27Dock), n, YES, YES);
  bool ok = c && class_getInstanceMethod(c, @selector(popupWithMenu:direction:rect:dark:orientation:fromKeyboard:accessibilityContainer:withReply:)) && class_addMethod(c, n, (IMP)neu, b.types);
  Method m = class_getClassMethod(NSXPCInterface.class, @selector(interfaceWithProtocol:)); alt = (void *)method_setImplementation(m, (IMP)schnittstelle);
  sag(ok ? @"Bruecke bereit" : @"FEHLER: DockHelper-Klasse passt nicht"); sag([@"Glas: " stringByAppendingString:dockglas()]); } }
