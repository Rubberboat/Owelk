#include "FileReveal.h"

#import <AppKit/AppKit.h>

void FileReveal::selectInFinder(const QString &path)
{
    @autoreleasepool {
        NSURL *file = [NSURL fileURLWithPath:path.toNSString()];
        [[NSWorkspace sharedWorkspace] activateFileViewerSelectingURLs:@[ file ]];
    }
}
