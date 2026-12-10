#pragma once

#include <QString>
#include <functional>

// "Show in Finder": the system's file manager opens the file's folder with the file selected (Finder on macOS,
// Explorer on Windows, the desktop's file manager on Linux through org.freedesktop.FileManager1). When the file
// is gone its folder opens instead; where the file manager cannot select, the folder opens too.
namespace FileReveal {
// What show() acts on: the file when it is there (select), else its folder when that is (not selected), else
// nothing (an empty path).
struct Target {
    QString path;
    bool select = false;
};
Target target(const QString &path);
// True when the file itself was shown.
bool show(const QString &path);
// Tests: called instead of the file manager (an empty function puts the file manager back).
void setOpener(std::function<void(const Target &)> opener);
// macOS only (FileRevealMac.mm): Finder comes forward with the file selected.
void selectInFinder(const QString &path);
}
