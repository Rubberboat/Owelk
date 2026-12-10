#include "AppIcon.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>

#ifdef Q_OS_MACOS
#include <algorithm>
#include <iterator>
#include <sys/xattr.h>

namespace {
// Finder keeps a custom folder icon in a file named "Icon\r" inside the folder. The file itself is empty: the
// picture is in its resource fork.
bool iconHasPicture(const QString &bundle)
{
    return getxattr(QFile::encodeName(bundle + "/Icon\r").constData(), "com.apple.ResourceFork", nullptr, 0, 0, 0) > 0;
}
}
#endif

QString AppIcon::bundlePath()
{
#ifdef Q_OS_MACOS
    // …/Owelk.app/Contents/MacOS/owelk
    QDir dir(QCoreApplication::applicationDirPath());
    if (dir.dirName() != "MacOS" || !dir.cdUp() || dir.dirName() != "Contents" || !dir.cdUp()) return {};
    return dir.absolutePath().endsWith(".app") ? dir.absolutePath() : QString();
#else
    return {};
#endif
}

bool AppIcon::hasCustomIcon(const QString &bundle)
{
#ifdef Q_OS_MACOS
    return iconHasPicture(bundle);
#else
    return QFileInfo::exists(bundle + "/Icon\r");
#endif
}

bool AppIcon::removeBrokenIcon(const QString &bundle)
{
#ifdef Q_OS_MACOS
    const auto icon = bundle + "/Icon\r";
    if (bundle.isEmpty() || !QFileInfo::exists(icon) || iconHasPicture(bundle) || !QFile::remove(icon)) return false;
    // The folder's Finder information is 32 bytes with its flags in bytes 8 and 9; "has a custom icon" is 0x0400.
    const auto folder = QFile::encodeName(bundle);
    char info[32] = {};
    if (getxattr(folder.constData(), "com.apple.FinderInfo", info, sizeof info, 0, 0) == ssize_t(sizeof info)) {
        info[8] = char(info[8] & ~0x04);
        if (std::all_of(std::begin(info), std::end(info), [](char byte) { return byte == 0; }))
            removexattr(folder.constData(), "com.apple.FinderInfo", 0);
        else
            setxattr(folder.constData(), "com.apple.FinderInfo", info, sizeof info, 0, 0);
    }
    return true;
#else
    Q_UNUSED(bundle);
    return false;
#endif
}

#ifndef Q_OS_MACOS
void AppIcon::setBundleIcon(const QString &, const QString &) { }
#endif
