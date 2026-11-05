#include "DesktopPet.h"
#include <QCursor>
#include <QGuiApplication>
#include <QHash>
#include <QImage>
#include <QPointer>
#include <QRegion>
#include <QWindow>
#import <AppKit/AppKit.h>
#import <CoreImage/CoreImage.h>
#import <Vision/Vision.h>
#import <objc/message.h>

void desktopPetFloatEverywhere(QWindow *window)
{
    // Only real Cocoa windows (not the offscreen platform tests use).
    if (!window || QGuiApplication::platformName() != QLatin1String("cocoa")) return;
    @autoreleasepool {
        NSWindow *native = reinterpret_cast<NSView *>(window->winId()).window;
        if (!native) return;
        native.collectionBehavior = (native.collectionBehavior & ~NSWindowCollectionBehaviorMoveToActiveSpace)
            | NSWindowCollectionBehaviorCanJoinAllSpaces | NSWindowCollectionBehaviorFullScreenAuxiliary
            | NSWindowCollectionBehaviorIgnoresCycle;
        native.hidesOnDeactivate = NO;
        // A click or a drag on the pet, its bubble or its tower does not make Owelk the active app: when it
        // did, macOS brought Owelk's own window forward with it. Only a double click opens Owelk.
        if ([native isKindOfClass:[NSPanel class]]) {
            if (!(native.styleMask & NSWindowStyleMaskNonactivatingPanel))
                native.styleMask = native.styleMask | NSWindowStyleMaskNonactivatingPanel;
            // The window server is not always told of the mask once the panel exists; this tells it.
            const SEL prevents = NSSelectorFromString(@"_setPreventsActivation:");
            if ([native respondsToSelector:prevents])
                reinterpret_cast<void (*)(id, SEL, BOOL)>(objc_msgSend)(native, prevents, YES);
        }
    }
}

void desktopPetOrderFront(QWindow *window)
{
    if (!window || QGuiApplication::platformName() != QLatin1String("cocoa")) return;
    @autoreleasepool {
        NSWindow *native = reinterpret_cast<NSView *>(window->winId()).window;
        [native orderFront:nil];
    }
}

void desktopPetLevelBelow(QWindow *window)
{
    if (!window || QGuiApplication::platformName() != QLatin1String("cocoa")) return;
    @autoreleasepool {
        NSWindow *native = reinterpret_cast<NSView *>(window->winId()).window;
        // One level under the pet's (floating) windows, still above every ordinary window.
        if (native) native.level = NSFloatingWindowLevel - 1;
    }
}

bool desktopPetLeftButtonDown()
{
    return ([NSEvent pressedMouseButtons] & 1) != 0;
}

namespace {
// Why the pet is dormant; the notifications below set these, and the pet is told.
QPointer<DesktopPet> dormancyTarget;
bool appHidden = false, screenLocked = false, screensAsleep = false;
void tellDormancy()
{
    if (dormancyTarget) dormancyTarget->setDormant(appHidden || screenLocked || screensAsleep);
}
// Told of the lock at once (the plain observer API lets the system hold distributed notices back while the
// application is in the background, which is where the pet lives).
}
@interface PetLockObserver : NSObject
@end
@implementation PetLockObserver
- (void)locked:(NSNotification *)note { screenLocked = true; tellDormancy(); }
- (void)unlocked:(NSNotification *)note { screenLocked = false; tellDormancy(); }
@end
namespace {
void watchDormancy(NSNotificationCenter *center, NSString *name, bool *flag, bool value)
{
    // Built without ARC: the observers live as long as the program, so they are kept.
    [[center addObserverForName:name
                         object:nil
                          queue:[NSOperationQueue mainQueue]
                     usingBlock:^(NSNotification *) {
                         *flag = value;
                         tellDormancy();
                     }] retain];
}
}

// The screen locked or asleep, or Owelk hidden (Command+H): told once when that starts or ends, not polled.
void desktopPetWatchDormancy(DesktopPet *pet)
{
    if (!pet || QGuiApplication::platformName() != QLatin1String("cocoa")) return;
    const bool first = dormancyTarget.isNull();
    dormancyTarget = pet;
    if (!first) return;
    NSNotificationCenter *app = [NSNotificationCenter defaultCenter];
    NSNotificationCenter *workspace = [[NSWorkspace sharedWorkspace] notificationCenter];
    NSDistributedNotificationCenter *distributed = [NSDistributedNotificationCenter defaultCenter];
    watchDormancy(app, NSApplicationDidHideNotification, &appHidden, true);
    watchDormancy(app, NSApplicationDidUnhideNotification, &appHidden, false);
    watchDormancy(workspace, NSWorkspaceScreensDidSleepNotification, &screensAsleep, true);
    watchDormancy(workspace, NSWorkspaceScreensDidWakeNotification, &screensAsleep, false);
    PetLockObserver *lock = [[PetLockObserver alloc] init];
    [distributed addObserver:lock selector:@selector(locked:) name:@"com.apple.screenIsLocked" object:nil
          suspensionBehavior:NSNotificationSuspensionBehaviorDeliverImmediately];
    [distributed addObserver:lock selector:@selector(unlocked:) name:@"com.apple.screenIsUnlocked" object:nil
          suspensionBehavior:NSNotificationSuspensionBehaviorDeliverImmediately];
}

namespace {
// Event monitors that let clicks through a pet window, and the part of it that takes them.
struct PassThrough {
    id global = nil, local = nil;
    QRegion region;
};
QHash<QWindow *, PassThrough> &passThroughs()
{
    static QHash<QWindow *, PassThrough> map;
    return map;
}
void stopPassingThrough(QWindow *window)
{
    const auto it = passThroughs().find(window);
    if (it == passThroughs().end()) return;
    // Built without ARC: the monitors were retained when added.
    for (id monitor : {it->global, it->local})
        if (monitor) {
            [NSEvent removeMonitor:monitor];
            [monitor release];
        }
    passThroughs().erase(it);
}
}

// Qt makes a window take every click in its frame, transparent or not, and a shape only clips its
// drawing. So the window ignores the mouse while the pointer is over a transparent part, and takes it
// again over the picture: decided on each mouse move (here or in another app), not by polling. False
// when this is not a Cocoa window (the caller shapes it instead).
bool desktopPetPassThrough(QWindow *window, const QRegion &region)
{
    if (!window || QGuiApplication::platformName() != QLatin1String("cocoa")) return false;
    @autoreleasepool {
        NSWindow *native = reinterpret_cast<NSView *>(window->winId()).window;
        if (!native) return false;
        const bool watched = passThroughs().contains(window);
        stopPassingThrough(window);
        native.ignoresMouseEvents = NO;
        if (region.isEmpty()) return true;
        if (!watched) QObject::connect(window, &QObject::destroyed, [window] { stopPassingThrough(window); });
        auto &entry = passThroughs()[window];
        entry.region = region;
        const QPointer<QWindow> guard(window);
        void (^update)(void) = ^{
            if (!guard) return;
            const auto it = passThroughs().constFind(guard.data());
            if (it == passThroughs().constEnd()) return;
            const bool over = it->region.contains(QCursor::pos() - guard->geometry().topLeft());
            NSWindow *shown = reinterpret_cast<NSView *>(guard->winId()).window;
            if (shown && shown.ignoresMouseEvents == over) shown.ignoresMouseEvents = !over;
        };
        const NSEventMask moves = NSEventMaskMouseMoved | NSEventMaskLeftMouseDragged | NSEventMaskRightMouseDragged;
        entry.global = [[NSEvent addGlobalMonitorForEventsMatchingMask:moves
                                                               handler:^(NSEvent *) {
                                                                   update();
                                                               }] retain];
        entry.local = [[NSEvent addLocalMonitorForEventsMatchingMask:moves
                                                             handler:^NSEvent *(NSEvent *event) {
                                                                 update();
                                                                 return event;
                                                             }] retain];
        update();
    }
    return true;
}

bool desktopPetCanLiftSubjects()
{
    if (@available(macOS 14.0, *)) return true;
    return false;
}

// The subject of a photo (a person, an animal, a thing in front) on a transparent ground, cropped to it: what
// macOS's "lift subject" does (Vision, macOS 14 and later). Null when there is none or the system cannot.
QImage desktopPetLiftSubject(const QImage &image)
{
    if (image.isNull()) return {};
    if (@available(macOS 14.0, *)) {
        @autoreleasepool {
            CGImageRef photo = image.convertToFormat(QImage::Format_ARGB32).toCGImage();
            if (!photo) return {};
            VNImageRequestHandler *handler = [[VNImageRequestHandler alloc] initWithCGImage:photo options:@{}];
            VNGenerateForegroundInstanceMaskRequest *request = [[VNGenerateForegroundInstanceMaskRequest alloc] init];
            NSError *error = nil;
            QImage result;
            if ([handler performRequests:@[ request ] error:&error]) {
                VNInstanceMaskObservation *found = request.results.firstObject;
                if (found && found.allInstances.count > 0) {
                    CVPixelBufferRef masked = [found generateMaskedImageOfInstances:found.allInstances
                                                                 fromRequestHandler:handler
                                                           croppedToInstancesExtent:YES
                                                                              error:&error];
                    if (masked) {
                        CIImage *picture = [CIImage imageWithCVPixelBuffer:masked];
                        CIContext *context = [CIContext contextWithOptions:nil];
                        CGImageRef subject = [context createCGImage:picture fromRect:picture.extent];
                        if (subject) {
                            const size_t width = CGImageGetWidth(subject), height = CGImageGetHeight(subject);
                            QImage drawn(int(width), int(height), QImage::Format_ARGB32_Premultiplied);
                            drawn.fill(Qt::transparent);
                            CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB();
                            CGContextRef bitmap
                                = CGBitmapContextCreate(drawn.bits(), width, height, 8, drawn.bytesPerLine(), space,
                                    kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Host);
                            if (bitmap) {
                                CGContextDrawImage(bitmap, CGRectMake(0, 0, width, height), subject);
                                CGContextRelease(bitmap);
                                result = drawn.convertToFormat(QImage::Format_ARGB32);
                            }
                            CGColorSpaceRelease(space);
                            CGImageRelease(subject);
                        }
                    }
                }
            }
            [request release];
            [handler release];
            CGImageRelease(photo);
            return result;
        }
    }
    return {};
}
