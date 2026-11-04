#pragma once

#include <QObject>
#include <QQueue>
#include <QStringList>
#include <QUrl>

class QProcess;

// Word and Hangul documents (docx, doc, odt, rtf, hwp, hwpx ...) are shown as PDFs: LibreOffice, when this
// computer has it, makes the PDF in the background (its own profile, so a LibreOffice already open is not
// disturbed) and Owelk opens that. The document itself is never touched; a converted PDF is kept by the
// source's place, size and date, so the same file is converted once.
class OfficeConverter : public QObject {
    Q_OBJECT
    // LibreOffice is there to convert with.
    Q_PROPERTY(bool available READ available NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    // Suffixes this converts, for file dialogs ("docx", "hwp" ...).
    Q_PROPERTY(QStringList extensions READ extensions CONSTANT)

public:
    explicit OfficeConverter(const QString &dataDir, QObject *parent = nullptr);

    bool available() const { return !program().isEmpty(); }
    bool busy() const { return m_running || !m_queue.isEmpty(); }
    static QStringList extensions();
    static bool isOfficeFile(const QString &path);
    // The program that converts: OWELK_SOFFICE, else LibreOffice's soffice where it is usually installed or on PATH.
    static QString program();

    Q_INVOKABLE bool isOffice(const QUrl &file) const;
    // Converts (or finds the earlier conversion of) the file: converted() or failed() follows.
    Q_INVOKABLE void convert(const QUrl &file);
    // The document a converted PDF came from (empty for any other file).
    Q_INVOKABLE QString originalOf(const QString &pdf) const;
    // Where the converted PDF of a file is kept (the file may not be there yet).
    QString cachedPdf(const QString &source) const;

signals:
    void changed();
    void converted(const QUrl &source, const QUrl &pdf);
    void failed(const QUrl &source, const QString &why);

private:
    void next();
    void finish(const QString &source, const QString &output, const QString &error);
    QString m_dataDir;
    QQueue<QString> m_queue;
    bool m_running = false;
};
