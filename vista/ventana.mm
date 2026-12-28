// La ventana de la vista previa en la Mac: muestra lo dibujado y pasa el teclado y el ratón.
#define GL_SILENCE_DEPRECATION
#import <Cocoa/Cocoa.h>
#import <QuartzCore/QuartzCore.h>
#include <OpenGL/gl3.h>
#include <cstdio>
#include <cstring>
#include <functional>
#include <unistd.h>
static NSWindow* v = nil;
bool ventanaAbre(CGLContextObj x) {
    [NSApplication sharedApplication];
    [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
    [NSApp finishLaunching];
    v = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, 1280, 720) styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable | NSWindowStyleMaskMiniaturizable backing:NSBackingStoreBuffered defer:NO];
    v.releasedWhenClosed = NO;
    v.title = @"nouaNX  ·  Flechas  ·  A  B  X  Y  L  R (mantenla: Ajustes)  ·  Q = ZL  ·  E = ZR  ·  +  −  ·  H = HOME  ·  U = bloquear  ·  Ratón = dedo";
    NSView* q = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 1280, 720)];
    q.wantsLayer = YES;
    q.layer.contentsGravity = kCAGravityResize;
    q.layer.backgroundColor = NSColor.blackColor.CGColor;
    v.contentView = q;
    [v center];
    [v makeKeyAndOrderFront:nil];
    [NSApp activateIgnoringOtherApps:YES];
    std::printf("ventana %ld\n", (long)v.windowNumber); std::fflush(stdout);
    return true;
}
bool ventanaPaso(GLuint fb, std::function<void(int, bool, bool)> tecla, std::function<void(int, float, float)> dedo) {
    @autoreleasepool {
        while (NSEvent* e = [NSApp nextEventMatchingMask:NSEventMaskAny untilDate:nil inMode:NSDefaultRunLoopMode dequeue:YES]) {
            const NSEventType t = e.type;
            if ((t == NSEventTypeKeyDown || t == NSEventTypeKeyUp)) {
                if (e.modifierFlags & NSEventModifierFlagCommand) { if (t == NSEventTypeKeyDown && [e.charactersIgnoringModifiers isEqual:@"q"]) return false; continue; }
                NSString* s = e.charactersIgnoringModifiers.lowercaseString;
                if (s.length) tecla([s characterAtIndex:0], t == NSEventTypeKeyDown, t == NSEventTypeKeyDown && e.isARepeat);
                continue;
            }
            if (e.window == v && (t == NSEventTypeLeftMouseDown || t == NSEventTypeLeftMouseDragged || t == NSEventTypeLeftMouseUp)) {
                const NSPoint p = e.locationInWindow;
                static bool dentro = false;
                if (t == NSEventTypeLeftMouseDown) dentro = p.y < 720;
                if (dentro) dedo(t == NSEventTypeLeftMouseDown ? 0 : t == NSEventTypeLeftMouseUp ? 2 : 1, p.x, 720 - p.y);
            }
            [NSApp sendEvent:e];
        }
        if (!v.visible && !v.miniaturized) return false;
        // La imagen se le da a la capa de la vista: con OpenGL directo, macOS dejaba la ventana en blanco.
        const size_t fila = 1280 * 4;
        NSMutableData* px = [NSMutableData dataWithLength:fila * 720];
        NSMutableData* al = [NSMutableData dataWithLength:fila * 720];
        glBindFramebuffer(GL_FRAMEBUFFER, fb);
        glReadPixels(0, 0, 1280, 720, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, px.mutableBytes);
        for (int y = 0; y < 720; ++y) std::memcpy((char*)al.mutableBytes + y * fila, (const char*)px.bytes + (719 - y) * fila, fila);
        static CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
        CGDataProviderRef dp = CGDataProviderCreateWithCFData((__bridge CFDataRef)al);
        CGImageRef im = CGImageCreate(1280, 720, 8, 32, fila, cs, kCGBitmapByteOrder32Little | kCGImageAlphaNoneSkipFirst, dp, nullptr, false, kCGRenderingIntentDefault);
        [CATransaction begin];
        [CATransaction setDisableActions:YES];
        v.contentView.layer.contents = (__bridge id)im;
        [CATransaction commit];
        [CATransaction flush];
        CGImageRelease(im);
        CGDataProviderRelease(dp);
        usleep(9000);
    }
    return true;
}
