#include "OfficeConverter.h"
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTimer>

OfficeConverter::OfficeConverter(const QString &dataDir, QObject *parent) : QObject(parent), m_dataDir(dataDir) {}

QStringList OfficeConverter::extensions()
{
    return {"docx", "doc", "dotx", "dot", "odt", "rtf", "hwp", "hwpx"};
}

bool OfficeConverter::isOfficeFile(const QString &path)
{
    return extensions().contains(QFileInfo(path).suffix().toLower());
}

bool OfficeConverter::isOffice(const QUrl &file) const
{
    return file.isLocalFile() && isOfficeFile(file.toLocalFile());
}

QString OfficeConverter::program()
{
    if (const auto set = qEnvironmentVariable("OWELK_SOFFICE"); !set.isEmpty()) return QFileInfo::exists(set) ? set : QString();
    const QStringList places{"/Applications/LibreOffice.app/Contents/MacOS/soffice",
                             "C:/Program Files/LibreOffice/program/soffice.exe",
                             "C:/Program Files (x86)/LibreOffice/program/soffice.exe"};
    for (const auto &place : places)
        if (QFileInfo::exists(place)) return place;
    for (const auto *name : {"soffice", "libreoffice"})
        if (const auto found = QStandardPaths::findExecutable(name); !found.isEmpty()) return found;
    return {};
}

QString OfficeConverter::cachedPdf(const QString &source) const
{
    const QFileInfo info(source);
    const auto key = QCryptographicHash::hash(
        QStringLiteral("%1|%2|%3").arg(info.absoluteFilePath()).arg(info.size()).arg(info.lastModified().toMSecsSinceEpoch()).toUtf8(),
        QCryptographicHash::Sha1).toHex().left(12);
    return m_dataDir + "/converted/" + info.completeBaseName() + "-" + key + ".pdf";
}

void OfficeConverter::convert(const QUrl &file)
{
    const auto source = file.toLocalFile();
    if (!isOfficeFile(source) || !QFileInfo(source).isFile()) {
        QTimer::singleShot(0, this, [this, file] { emit failed(file, tr("This is not a document Owelk can convert.")); });
        return;
    }
    if (QFileInfo::exists(cachedPdf(source))) {
        const auto pdf = QUrl::fromLocalFile(cachedPdf(source));
        QTimer::singleShot(0, this, [this, file, pdf] { emit converted(file, pdf); });
        return;
    }
    if (!available()) {
        QTimer::singleShot(0, this, [this, file] {
            emit failed(file, tr("Word and Hangul documents open through LibreOffice. Install it (libreoffice.org) and open the file again."));
        });
        return;
    }
    if (!m_queue.contains(source)) m_queue.enqueue(source);
    emit changed();
    if (!m_running) next();
}

void OfficeConverter::next()
{
    if (m_queue.isEmpty()) {
        emit changed();
        return;
    }
    const auto source = m_queue.dequeue();
    m_running = true;
    emit changed();
    QDir().mkpath(m_dataDir);
    auto *work = new QTemporaryDir(m_dataDir + "/converting-XXXXXX");
    auto *process = new QProcess(this);
    // Its own profile: a LibreOffice the user has open is left alone, and two conversions do not meet in one.
    const auto profile = QUrl::fromLocalFile(m_dataDir + "/office-profile").toString();
    process->setProgram(program());
    process->setArguments({"-env:UserInstallation=" + profile, "--headless", "--norestore", "--nolockcheck", "--nodefault",
                           "--convert-to", "pdf", "--outdir", work->path(), source});
    auto *limit = new QTimer(process);
    limit->setSingleShot(true);
    connect(limit, &QTimer::timeout, process, [process] { process->kill(); });
    connect(process, &QProcess::errorOccurred, process, [process](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) emit process->finished(-1, QProcess::CrashExit);
    });
    connect(process, &QProcess::finished, this, [this, process, work, source](int code, QProcess::ExitStatus) {
        const auto produced = QDir(work->path()).entryList({"*.pdf"}, QDir::Files);
        QString output, error;
        if (!produced.isEmpty()) {
            const auto target = cachedPdf(source);
            QDir().mkpath(QFileInfo(target).absolutePath());
            QFile::remove(target);
            if (QFile::copy(work->path() + "/" + produced.first(), target)) {
                output = target;
                // Which document it came from, so a copy is offered next to that one.
                QFile origin(target + ".origin");
                if (origin.open(QIODevice::WriteOnly | QIODevice::Truncate)) origin.write(source.toUtf8());
            }
            else error = tr("The converted PDF could not be saved.");
        } else {
            error = tr("LibreOffice could not convert this document (exit %1).").arg(code);
        }
        delete work;
        process->deleteLater();
        m_running = false;
        finish(source, output, error);
        next();
    });
    limit->start(180000);
    process->start();
}

QString OfficeConverter::originalOf(const QString &pdf) const
{
    QFile origin(pdf + ".origin");
    if (!pdf.startsWith(m_dataDir + "/converted/") || !origin.open(QIODevice::ReadOnly)) return {};
    return QString::fromUtf8(origin.readAll());
}

void OfficeConverter::finish(const QString &source, const QString &output, const QString &error)
{
    const auto url = QUrl::fromLocalFile(source);
    if (output.isEmpty()) emit failed(url, error);
    else emit converted(url, QUrl::fromLocalFile(output));
}
