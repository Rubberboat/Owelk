#pragma once

#include <QString>

// The app's icon in Finder (macOS): a custom icon on the bundle, or none for the bundle's own.
namespace AppIcon {
// The .app this process runs from; empty outside a macOS bundle (tests, Linux, Windows).
QString bundlePath();
// A custom icon Finder can draw: "Icon\r" with its picture (kept in that file's resource fork).
bool hasCustomIcon(const QString &bundle);
// Removes an "Icon\r" that lost its picture and the folder's custom-icon flag. A copy made without resource
// forks (rsync -a, a zip, a cloud folder) leaves the two behind, and Finder and the Dock then draw the app as a
// plain folder while it is not running. A working custom icon is left alone. True when something was removed.
bool removeBrokenIcon(const QString &bundle);
// image: a PNG (resource or file path); empty restores the bundle's own icon.
void setBundleIcon(const QString &bundle, const QString &image);
}
