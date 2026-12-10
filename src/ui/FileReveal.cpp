#include "FileReveal.h"

#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QUrl>

namespace {
std::function<void(const FileReveal::Target &)> &testOpener()
{
    static std::function<void(const FileReveal::Target &)> opener;
    return opener;
}

void openFolder(const QString &folder)
{
    QDesktopServices::openUrl(QUrl::fromLocalFile(folder));
}

void selectInFileManager(const QString &path)
{
#if defined(Q_OS_MACOS)
    FileReveal::selectInFinder(path);
#elif defined(Q_OS_WIN)
    // Explorer selects what follows "/select,"; Qt quotes a path with spaces.
    if (!QProcess::startDetached("explorer.exe", {"/select,", QDir::toNativeSeparators(path)}))
        openFolder(QFileInfo(path).absolutePath());
#else
    // The desktop's file manager (Files, Dolphin, Nemo, …) answers on D-Bus; the folder alone where none does.
    // Every character but "/" is percent-encoded: dbus-send splits an array at commas.
    const auto folder = QFileInfo(path).absolutePath();
    auto *call = new QProcess;
    QObject::connect(call, &QProcess::finished, call, [call, folder](int code, QProcess::ExitStatus status) {
        if (code != 0 || status != QProcess::NormalExit) openFolder(folder);
        call->deleteLater();
    });
    QObject::connect(call, &QProcess::errorOccurred, call, [call, folder](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart) return; // finished() follows the other errors.
        openFolder(folder);
        call->deleteLater();
    });
    call->start("dbus-send",
        {"--session", "--print-reply", "--reply-timeout=3000", "--dest=org.freedesktop.FileManager1",
            "--type=method_call", "/org/freedesktop/FileManager1", "org.freedesktop.FileManager1.ShowItems",
            "array:string:file://" + QString::fromLatin1(QUrl::toPercentEncoding(path, "/")), "string:"});
#endif
}
}

FileReveal::Target FileReveal::target(const QString &path)
{
    if (path.isEmpty()) return {};
    const QFileInfo info(path);
    if (info.exists()) return {info.absoluteFilePath(), true};
    // Moved, renamed or deleted outside Owelk: the folder it was in, when that is still there.
    const auto folder = info.absolutePath();
    return QFileInfo(folder).isDir() ? Target{folder, false} : Target{};
}

bool FileReveal::show(const QString &path)
{
    const auto found = target(path);
    if (found.path.isEmpty()) return false;
    if (testOpener())
        testOpener()(found);
    else if (found.select)
        selectInFileManager(found.path);
    else
        openFolder(found.path);
    return found.select;
}

void FileReveal::setOpener(std::function<void(const Target &)> opener)
{
    testOpener() = std::move(opener);
}
