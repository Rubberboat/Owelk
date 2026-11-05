#pragma once

#include <QColor>

class QWindow;

// The title bar the system draws above the window (the strip with the close, minimize and zoom
// buttons). With `follow` it takes the theme's window color, with light or dark buttons and title to
// match: macOS, and Windows 11 (Windows 10 only switches between light and dark). Without it the
// system's own title bar comes back. Elsewhere it does nothing.
namespace WindowChrome {
void apply(QWindow *window, bool follow, const QColor &color, const QColor &text, bool dark);
// A double-click on the title bar, or on the empty strip that reads as part of it (the tab bar, the top of
// Home): the window fills the screen, and the next one brings it back to the size it had. On macOS it follows
// the system's choice (Desktop & Dock › Double-click a window's title bar: zoom, minimize or nothing) and
// remembers the earlier size itself, so a window that opened at the full screen size still has one to go back
// to. Elsewhere it maximizes and restores.
void titleBarDoubleClicked(QWindow *window);
// macOS: the system title bar above `window` goes through titleBarDoubleClicked as well, instead of AppKit's
// zoom, which has nothing to go back to when the window opened at the screen's size. Elsewhere nothing.
void watchTitleBar(QWindow *window);
}
