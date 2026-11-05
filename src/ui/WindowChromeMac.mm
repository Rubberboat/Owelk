#include "WindowChrome.h"

#include <QGuiApplication>
#include <QPointer>
#include <QWindow>
#include <algorithm>
#include <cmath>
#import <AppKit/AppKit.h>
#import <objc/runtime.h>

void windowChromeToggleMaximized(QWindow *window); // WindowChrome.cpp

namespace {
// The frame a window had before it was made large (kept on the NSWindow).
char unzoomedKey;

NSWindow *nativeWindow(QWindow *window)
{
    if (!window || QGuiApplication::platformName() != QLatin1String("cocoa")) return nil;
    NSView *view = (__bridge NSView *)reinterpret_cast<void *>(window->winId());
    return view.window;
}

// Large: filling the usable part of the screen (within a few points), the way a zoom or a drag to the edges
// leaves it, or bigger, as a window restored at the screen's full size is.
bool fills(NSRect frame, NSRect area)
{
    return NSWidth(frame) >= NSWidth(area) - 16 && NSHeight(frame) >= NSHeight(area) - 16;
}

void toggleLarge(NSWindow *frame, QWindow *window)
{
    NSScreen *screen = frame.screen ?: NSScreen.mainScreen;
    if (!screen) return;
    const NSRect area = screen.visibleFrame;
    if (!fills(frame.frame, area)) {
        objc_setAssociatedObject(
            frame, &unzoomedKey, [NSValue valueWithRect:frame.frame], OBJC_ASSOCIATION_RETAIN_NONATOMIC);
        [frame setFrame:area display:YES animate:YES];
        return;
    }
    NSValue *kept = objc_getAssociatedObject(frame, &unzoomedKey);
    NSRect back = kept ? kept.rectValue : NSZeroRect;
    // Nothing to go back to (it opened large), or that was large too, or on another screen: a window a
    // little smaller than the screen, in its middle.
    if (!kept || fills(back, area) || !NSContainsRect(NSInsetRect(area, -40, -40), back)) {
        const CGFloat bar = NSHeight(frame.frame) - NSHeight([frame contentRectForFrameRect:frame.frame]);
        const CGFloat width = std::min(
            NSWidth(area), std::max<CGFloat>(std::round(NSWidth(area) * .8), window ? window->minimumWidth() : 0));
        const CGFloat height = std::min(NSHeight(area),
            std::max<CGFloat>(std::round(NSHeight(area) * .85), window ? window->minimumHeight() + bar : 0));
        back = NSMakeRect(std::round(NSMidX(area) - width / 2), std::round(NSMidY(area) - height / 2), width, height);
    }
    objc_setAssociatedObject(frame, &unzoomedKey, nil, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    [frame setFrame:back display:YES animate:YES];
}

// What the system settings ask a title bar double-click to do.
void doubleClicked(NSWindow *frame, QWindow *window)
{
    NSUserDefaults *defaults = NSUserDefaults.standardUserDefaults;
    NSString *action = [defaults stringForKey:@"AppleActionOnDoubleClick"];
    if ([action isEqualToString:@"None"]) return;
    if ([action isEqualToString:@"Minimize"] || (!action && [defaults boolForKey:@"AppleMiniaturizeOnDoubleClick"])) {
        [frame performMiniaturize:nil];
        return;
    }
    if (frame.styleMask & NSWindowStyleMaskFullScreen) {
        [frame toggleFullScreen:nil];
        return;
    }
    toggleLarge(frame, window);
}
} // namespace

void WindowChrome::titleBarDoubleClicked(QWindow *window)
{
    NSWindow *frame = nativeWindow(window);
    if (!frame) {
        windowChromeToggleMaximized(window);
        return;
    }
    @autoreleasepool {
        doubleClicked(frame, window);
    }
}

void WindowChrome::watchTitleBar(QWindow *window)
{
    static bool watching = false;
    if (watching || !nativeWindow(window)) return;
    watching = true;
    QPointer<QWindow> watched(window);
    [NSEvent addLocalMonitorForEventsMatchingMask:NSEventMaskLeftMouseDown
                                          handler:^NSEvent *(NSEvent *event) {
                                              if (event.clickCount != 2 || !watched) return event;
                                              NSWindow *frame = event.window;
                                              if (!frame || frame != nativeWindow(watched)) return event;
                                              if (frame.styleMask & NSWindowStyleMaskFullScreen) return event;
                                              // Only the title bar: above the content, not on its buttons.
                                              const NSPoint at = event.locationInWindow;
                                              if (at.y <= NSMaxY(frame.contentLayoutRect)) return event;
                                              NSView *hit = [frame.contentView.superview hitTest:at];
                                              if ([hit isKindOfClass:NSControl.class]) return event;
                                              doubleClicked(frame, watched);
                                              return nil;
                                          }];
}

void WindowChrome::apply(QWindow *window, bool follow, const QColor &color, const QColor &, bool dark)
{
    if (!window) return;
    @autoreleasepool {
        NSView *view = (__bridge NSView *)reinterpret_cast<void *>(window->winId());
        NSWindow *frame = view.window;
        if (!frame) return;
        // A transparent title bar shows the window's background color: the theme's, without the line
        // under it. The window's appearance gives the buttons the matching light or dark look.
        frame.titlebarAppearsTransparent = follow;
        frame.backgroundColor = follow ? [NSColor colorWithSRGBRed:color.redF()
                                                             green:color.greenF()
                                                              blue:color.blueF()
                                                             alpha:1]
                                       : [NSColor windowBackgroundColor];
        frame.appearance = follow ? [NSAppearance appearanceNamed:dark ? NSAppearanceNameDarkAqua : NSAppearanceNameAqua]
                                  : nil;
        if (@available(macOS 11.0, *))
            frame.titlebarSeparatorStyle = follow ? NSTitlebarSeparatorStyleNone : NSTitlebarSeparatorStyleAutomatic;
    }
}
