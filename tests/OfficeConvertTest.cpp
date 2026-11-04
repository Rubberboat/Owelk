#include "OfficeConverter.h"
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

class OfficeConvertTest : public QObject {
    Q_OBJECT
private slots:
    void whatIsADocument()
    {
        QVERIFY(OfficeConverter::isOfficeFile("/a/Report.DOCX"));
        QVERIFY(OfficeConverter::isOfficeFile("/a/논문.hwp"));
        QVERIFY(OfficeConverter::isOfficeFile("/a/x.hwpx"));
        QVERIFY(!OfficeConverter::isOfficeFile("/a/x.pdf"));
        QVERIFY(!OfficeConverter::isOfficeFile("/a/x.xlsx"));
    }
    void convertsOnceAndKeepsTheOriginal()
    {
        QTemporaryDir dir;
        qputenv("OWELK_SOFFICE", QByteArray(QUICK_TEST_SOURCE_DIR) + "/fake_soffice.py");
        OfficeConverter converter(dir.path() + "/data");
        QVERIFY(converter.available());
        const auto source = dir.filePath("한글 보고서.hwp");
        QFile file(source);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("original");
        file.close();
        QSignalSpy done(&converter, &OfficeConverter::converted);
        converter.convert(QUrl::fromLocalFile(source));
        QVERIFY(converter.busy());
        QTRY_COMPARE_WITH_TIMEOUT(done.count(), 1, 20000);
        const auto pdf = done.first().at(1).toUrl().toLocalFile();
        QVERIFY(pdf.endsWith(".pdf"));
        QVERIFY(QFile::exists(pdf));
        QFile result(pdf);
        QVERIFY(result.open(QIODevice::ReadOnly));
        QVERIFY(result.readAll().startsWith("%PDF"));
        // The document is as it was.
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), QByteArray("original"));
        file.close();
        // The same file again is not converted again (the earlier PDF is handed back at once).
        QFile::remove(QString(QUICK_TEST_SOURCE_DIR) + "/does-not-matter");
        converter.convert(QUrl::fromLocalFile(source));
        QTRY_COMPARE_WITH_TIMEOUT(done.count(), 2, 5000);
        QCOMPARE(done.last().at(1).toUrl().toLocalFile(), pdf);
        // Changed, it is converted again to another PDF.
        QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Append));
        file.write(" and more");
        file.close();
        converter.convert(QUrl::fromLocalFile(source));
        QTRY_COMPARE_WITH_TIMEOUT(done.count(), 3, 20000);
        QVERIFY(done.last().at(1).toUrl().toLocalFile() != pdf);
    }
    void saysWhyWhenItCannot()
    {
        QTemporaryDir dir;
        qputenv("OWELK_SOFFICE", QByteArray(QUICK_TEST_SOURCE_DIR) + "/fake_soffice.py");
        OfficeConverter converter(dir.path() + "/data");
        QSignalSpy failed(&converter, &OfficeConverter::failed);
        // A conversion that fails.
        const auto broken = dir.filePath("broken.docx");
        QFile file(broken);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("x");
        file.close();
        converter.convert(QUrl::fromLocalFile(broken));
        QTRY_COMPARE_WITH_TIMEOUT(failed.count(), 1, 20000);
        QVERIFY(failed.first().at(1).toString().contains("could not convert"));
        // Not a document, or no file.
        converter.convert(QUrl::fromLocalFile(dir.filePath("x.pdf")));
        converter.convert(QUrl::fromLocalFile(dir.filePath("missing.docx")));
        QTRY_COMPARE_WITH_TIMEOUT(failed.count(), 3, 5000);
        // No LibreOffice: it says so, and how to get it.
        qputenv("OWELK_SOFFICE", "/nonexistent/soffice");
        OfficeConverter without(dir.path() + "/other");
        QVERIFY(!without.available());
        QSignalSpy none(&without, &OfficeConverter::failed);
        without.convert(QUrl::fromLocalFile(broken));
        QTRY_COMPARE_WITH_TIMEOUT(none.count(), 1, 5000);
        QVERIFY(none.first().at(1).toString().contains("LibreOffice"));
        qunsetenv("OWELK_SOFFICE");
    }
};

QTEST_MAIN(OfficeConvertTest)
#include "OfficeConvertTest.moc"
