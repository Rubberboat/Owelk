#include "ResearchStore.h"
#include "LibrarySync.h"
#include "MathRenderer.h"
#include "WorkerConnection.h"
#include "PaperIndex.h"
#include "ReferenceFinder.h"
#include "FileFingerprint.h"
#include "FileNames.h"
#include "CitationStyle.h"
#include "AppInstance.h"
#include "AppIcon.h"
#include "FileReveal.h"
#include <QFileOpenEvent>
#include "SelectionGeometry.h"
#include "PdfFixture.h"
#include "StoreFixture.h"
#include "PaperMetadata.h"
#include "MetadataLookup.h"
#include "ForYou.h"
#include <QTcpServer>
#include <QLocalServer>
#include <QTcpSocket>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QSqlRecord>
#include <QPainter>
#include <QPdfDocument>
#include <QPdfWriter>
#include <QDirIterator>
#include <filesystem>
#include <QPdfSelection>
#include <QSignalSpy>
#include <QSqlError>
#include <QSqlQuery>
#include <QTemporaryDir>
#include "PdfAccess.h"
#include <QTimeZone>
#include <QUuid>
#include <QtTest>
#ifdef Q_OS_MACOS
#include <sys/xattr.h>
#endif

class ResearchStoreTest : public QObject {
    Q_OBJECT
private slots:
    // x-or-b's b4a29de, in this fork: with sync on, an upsert on a synced table (For You's topics here) is saved, and
    // the older triggers (OR REPLACE, which turned such an upsert into a failing INSERT) are made again.
    void upsertsAreSavedWithSyncOn()
    {
        QTemporaryDir directory;
        const auto drive = directory.filePath("Drive");
        QVERIFY(QDir().mkpath(drive));
        const auto dataDir = directory.filePath("data");
        {
            ResearchStore store(dataDir);
            QVERIFY(store.initialize(nullptr));
            QCOMPARE(store.librarySync()->setFolder(QUrl::fromLocalFile(drive)), QString());
            auto *forYou = qobject_cast<ForYou *>(store.forYou());
            QVERIFY(forYou->saveTopics({QVariantMap{{"id", "t1"}, {"words", "radar"}}}));
            // Changed: the upsert updates the row, which the update trigger notes.
            QVERIFY(forYou->saveTopics({QVariantMap{{"id", "t1"}, {"words", "radar odometry"}}}));
            QCOMPARE(forYou->topics().value(0).toMap()["words"].toString(), QString("radar odometry"));
            // The triggers an older version made.
            WorkerConnection db(dataDir + "/owelk.sqlite3", false);
            QSqlQuery query(db.db);
            QVERIFY(query.exec("DROP TRIGGER sync_foryou_topics_update"));
            QVERIFY(query.exec("CREATE TRIGGER sync_foryou_topics_update AFTER UPDATE ON foryou_topics WHEN NOT "
                               "EXISTS(SELECT 1 FROM sync_pause) BEGIN INSERT OR REPLACE INTO sync_dirty(tbl,key,time,"
                               "device) VALUES('foryou_topics',json_array(OLD.id),1,NULL); INSERT OR REPLACE INTO "
                               "sync_dirty(tbl,key,time,device) VALUES('foryou_topics',json_array(NEW.id),1,NULL); END"));
        }
        // Opened again with sync on: made again with the upsert, and a change is saved.
        ResearchStore store(dataDir);
        QVERIFY(store.initialize(nullptr));
        {
            WorkerConnection db(dataDir + "/owelk.sqlite3", true);
            QSqlQuery query(db.db);
            QVERIFY(query.exec("SELECT sql FROM sqlite_master WHERE name='sync_foryou_topics_update'") && query.next());
            QVERIFY(!query.value(0).toString().contains("OR REPLACE INTO sync_dirty"));
        }
        auto *forYou = qobject_cast<ForYou *>(store.forYou());
        QVERIFY(forYou->saveTopics({QVariantMap{{"id", "t1"}, {"words", "lidar"}}}));
        QCOMPARE(forYou->topics().value(0).toMap()["words"].toString(), QString("lidar"));
    }
    void readingReminderSurvivesRestartAndStaysWithItsPaper()
    {
        QTemporaryDir dir;
        const auto path = dir.filePath("reading.pdf"), other = dir.filePath("other.pdf");
        writeFixture(path);
        writeFixture(other, "Other paper");
        const auto source = QUrl::fromLocalFile(path);
        const auto elsewhere = QUrl::fromLocalFile(other);
        QString error;
        {
            ResearchStore store(dir.filePath("data"));
            QVERIFY(store.initialize(&error));
            QVERIFY(store.rememberDocument(source));
            QVERIFY(store.rememberDocument(elsewhere));
            QVERIFY(store.setReadingReminder(source, "Compare the ablation results"));
            QVERIFY(store.readingContext(elsewhere).value("reminder").toString().isEmpty());
            QVERIFY(!store.setReadingReminder(source, QString(501, 'x')));
            const auto thread = store.createAiThread({{"source", source}, {"title", "Question"}});
            QVERIFY(store.appendAiMessage(thread, {{"role", "user"}, {"content", "Why this baseline?"}}));
            QCOMPARE(store.readingContext(source).value("question").toString(), QString("Why this baseline?"));
            QVERIFY(store.trashAiThreads({thread}, true));
            QVERIFY(store.readingContext(source).value("question").toString().isEmpty());
        }
        ResearchStore reopened(dir.filePath("data"));
        QVERIFY(reopened.initialize(&error));
        QCOMPARE(reopened.readingContext(source).value("reminder").toString(), QString("Compare the ablation results"));
        QVERIFY(reopened.setReadingReminder(source, ""));
        QVERIFY(reopened.readingContext(source).value("reminder").toString().isEmpty());
    }
    void aSecondLaunchHandsItsFilesToTheRunningOne()
    {
        QTemporaryDir directory;
        // The running Owelk answers on its own thread here (in real use, it is another process).
        QThread thread;
        auto *running = new AppInstance(directory.filePath("data"));
        running->moveToThread(&thread);
        thread.start();
        bool listening = false;
        QMetaObject::invokeMethod(
            running,
            [&] {
                listening = running->listen();
                running->takePending();
            },
            Qt::BlockingQueuedConnection);
        QVERIFY(listening);
        QVariantList urls;
        QMutex mutex;
        connect(
            running, &AppInstance::filesRequested, running,
            [&](const QVariantList &list) {
                QMutexLocker lock(&mutex);
                urls = list;
            },
            Qt::DirectConnection);
        // Same data folder: the files go to the running one, which answers.
        AppInstance second(directory.filePath("data"));
        QCOMPARE(second.serverName(), running->serverName());
        QVERIFY(second.forward({directory.filePath("a.pdf"), directory.filePath("b c.pdf")}));
        QTRY_VERIFY([&] {
            QMutexLocker lock(&mutex);
            return urls.size() == 2;
        }());
        QMetaObject::invokeMethod(running, [running] { delete running; }, Qt::BlockingQueuedConnection);
        thread.quit();
        thread.wait();
        QCOMPARE(urls.size(), 2);
        QCOMPARE(urls[1].toUrl(), QUrl::fromLocalFile(directory.filePath("b c.pdf")));
        // Another data folder is another Owelk; with nobody running, nothing is forwarded.
        AppInstance nobody(directory.filePath("other"));
        QVERIFY(!nobody.forward({}, 300));
        QVERIFY(!nobody.busy());
        // A running one that does not answer (still starting): the launch knows, and its name is not taken.
        AppInstance stuck(directory.filePath("stuck")), late(directory.filePath("stuck"));
        QLocalServer silent;
        QVERIFY(silent.listen(stuck.serverName()));
        QVERIFY(!late.forward({}, 300));
        QVERIFY(late.busy());
        QVERIFY(!late.listen());
        QVERIFY(silent.isListening());
        // Finder's file-open event, before the window asked: kept until then.
        AppInstance finder(directory.filePath("finder"));
        QFileOpenEvent pdf(QUrl::fromLocalFile(directory.filePath("paper.pdf")));
        QVERIFY(finder.eventFilter(nullptr, &pdf));
        QFileOpenEvent other(QUrl::fromLocalFile(directory.filePath("notes.txt")));
        QVERIFY(!finder.eventFilter(nullptr, &other));
        QCOMPARE(finder.takePending(), QVariantList{QUrl::fromLocalFile(directory.filePath("paper.pdf"))});
    }
    void referencesWithoutLinksPointToTheirTargets()
    {
        QTemporaryDir directory;
        const auto path = directory.filePath("paper.pdf");
        writeReferenceFixture(path);
        QPdfDocument pdf;
        QCOMPARE(pdf.load(path), QPdfDocument::Error::None);
        // The middle of a character of `needle` (offset into it) on a page, in PDF points.
        const auto spot = [&pdf](int page, const QString &needle, int offset = 0) {
            const auto text = pdf.getAllText(page).text();
            const auto index = text.indexOf(needle);
            return index < 0 ? QPointF(-1, -1)
                             : pdf.getSelectionAtIndex(page, index + offset, 1).boundingRectangle().center();
        };
        const auto lineTop = [&pdf](int page, const QString &needle) {
            const auto text = pdf.getAllText(page).text();
            return pdf.getSelectionAtIndex(page, text.indexOf(needle), needle.size()).boundingRectangle().top();
        };
        ReferenceFinder finder(std::make_shared<std::atomic_bool>(false));
        QSignalSpy resolved(&finder, &ReferenceFinder::resolved);
        const auto resolve = [&](int page, const QPointF &point) {
            const int request = finder.resolve(QUrl::fromLocalFile(path), page, point);
            for (int i = 0; i < 100; ++i) {
                for (const auto &call : resolved)
                    if (call[0].toInt() == request) return call[1].toMap();
                resolved.wait(100);
            }
            return QVariantMap{{"timeout", true}};
        };
        // A numbered citation goes to its entry; in a list, to the number under the pointer.
        auto target = resolve(0, spot(0, "[2]", 1));
        QCOMPARE(target["label"].toString(), QString("[2]"));
        QCOMPARE(target["page"].toInt(), 2);
        QVERIFY(qAbs(target["y"].toDouble() - lineTop(2, "[2] A. Vaswani")) < 3);
        target = resolve(0, spot(0, "[1, 3]", 4));
        QCOMPARE(target["label"].toString(), QString("[3]"));
        QVERIFY(qAbs(target["y"].toDouble() - lineTop(2, "[3] S. Hochreiter")) < 3);
        // Figures and tables go to their captions (Table 1 is TABLE I), equations to their number.
        target = resolve(0, spot(0, "Fig. 2", 2));
        QCOMPARE(target["kind"].toString(), QString("figure"));
        QCOMPARE(target["page"].toInt(), 1);
        QVERIFY(qAbs(target["y"].toDouble() - lineTop(1, "Fig. 2. Overview")) < 3);
        target = resolve(0, spot(0, "Table 1", 6));
        QCOMPARE(target["page"].toInt(), 1);
        QVERIFY(qAbs(target["y"].toDouble() - lineTop(1, "TABLE I")) < 3);
        target = resolve(0, spot(0, "Eq. (3)", 5));
        QCOMPARE(target["kind"].toString(), QString("equation"));
        QCOMPARE(target["page"].toInt(), 1);
        QVERIFY(qAbs(target["y"].toDouble() - lineTop(1, "(3)")) < 3);
        // Author and year find the entry with that name and year.
        target = resolve(0, spot(0, "Vaswani et al.", 2));
        QCOMPARE(target["kind"].toString(), QString("author"));
        QCOMPARE(target["page"].toInt(), 2);
        QVERIFY(qAbs(target["y"].toDouble() - lineTop(2, "[2] A. Vaswani")) < 3);
        // Plain words and a caption itself are not references.
        QVERIFY(resolve(0, spot(0, "Plain words", 2)).isEmpty());
        QVERIFY(resolve(1, spot(1, "Fig. 2. Overview", 2)).isEmpty());
        // Several papers cited together: each entry, in order, the hovered one marked.
        target = resolve(0, spot(0, "[1, 3]", 1));
        auto entries = target["entries"].toList();
        QCOMPARE(entries.size(), 2);
        QCOMPARE(entries[0].toMap()["label"].toString(), QString("[1]"));
        QVERIFY(entries[0].toMap()["current"].toBool());
        QVERIFY(entries[1].toMap()["text"].toString().contains("Hochreiter"));
        target = resolve(0, spot(0, QString::fromUtf8("[1\u20133]"), 1));
        QCOMPARE(target["entries"].toList().size(), 3);
        QVERIFY(target["entries"].toList()[1].toMap()["text"].toString().contains("Vaswani"));
        target = resolve(0, spot(0, QString::fromUtf8("[1]\u2013[3]"), 5));
        QCOMPARE(target["entries"].toList().size(), 3);
        QCOMPARE(target["label"].toString(), QString("[3]"));
        // Text-only steps.
        QCOMPARE(ReferenceFinder::referenceAt("see [12] here", 5)["key"].toString(), QString("12"));
        QVERIFY(ReferenceFinder::referenceAt("Figure 3: A caption", 2).isEmpty());
        QCOMPARE(ReferenceFinder::referenceAt("in Figure 3 we", 5)["key"].toString(), QString("3"));
        QCOMPARE(ReferenceFinder::referenceAt(QString::fromUtf8("see [12\u201314] here"), 6)["numbers"].toStringList(),
            QStringList({"12", "13", "14"}));
        QCOMPARE(ReferenceFinder::referenceAt("see [1-30]", 6)["numbers"].toStringList().size(), 8);
        // The entry around a point in a reference list (a link's destination).
        const QString list = "References\r\n[1] A. One. 2001.\r\n[2] B. Two, a long\r\ntitle. 2002.\r\n[3] C. Three.";
        auto entry = ReferenceFinder::entryAround(list, list.indexOf("title"));
        QCOMPARE(entry["label"].toString(), QString("[2]"));
        QCOMPARE(list.mid(entry["start"].toInt(), entry["length"].toInt()).trimmed(),
            QString("[2] B. Two, a long\r\ntitle. 2002."));
        QVERIFY(ReferenceFinder::entryAround("No list here.", 3).isEmpty());
    }
    void bundledIconFontAndShaders()
    {
        // The icon font and, when built with Qt ShaderTools, the dark-pages shader are compiled in.
        QFile font(":/owelk/icons/lucide.ttf");
        QVERIFY(font.open(QIODevice::ReadOnly));
        QVERIFY(font.size() > 10000 && font.size() < 100000);
        // The window icon (Linux and Windows title bars).
        QCOMPARE(QImage(":/owelk/app/owelk.png").size(), QSize(512, 512));
        QCOMPARE(QImage(":/owelk/app/owelk-white.png").size(), QSize(512, 512));
        QCOMPARE(QImage(":/owelk/app/owelk-navy.png").size(), QSize(512, 512));
#ifdef OWELK_HAVE_SHADERS
        QFile shader(":/owelk/shaders/invert.frag.qsb");
        QVERIFY(shader.open(QIODevice::ReadOnly));
        QVERIFY(shader.size() > 100);
#endif
    }
    void markedRegionKeepsFigureCaption()
    {
        QTemporaryDir directory;
        const auto path = directory.filePath("figure.pdf");
        {
            QPdfWriter writer(path);
            writer.setResolution(72);
            writer.setPageSize(QPageSize(QPageSize::A4));
            QPainter painter(&writer);
            painter.setFont(QFont("Helvetica", 10));
            painter.drawText(QPointF(60, 80), "Body text above the figure.");
            painter.drawRect(QRectF(100, 120, 300, 200)); // The figure.
            painter.drawText(QPointF(100, 340), "Figure 2: Occlusion examples from the kitchen scene,");
            painter.drawText(QPointF(100, 353), "shown before and after aggregation.");
            painter.drawText(QPointF(60, 420), "Unrelated paragraph that is not part of the caption.");
        }
        ResearchStore store(directory.filePath("data"));
        QString error;
        QVERIFY2(store.initialize(&error), qPrintable(error));
        const auto size = QPageSize(QPageSize::A4).sizePoints();
        const auto id = markRegion(store, QUrl::fromLocalFile(path), 0,
            QRectF(95. / size.width(), 115. / size.height(), 310. / size.width(), 210. / size.height()));
        QVERIFY(!id.isEmpty());
        const auto caption = store.anchor(id)["quote"].toMap()["exact"].toString();
        QVERIFY2(caption.startsWith("Figure 2: Occlusion examples"), qPrintable(caption));
        QVERIFY2(caption.contains("after aggregation"), qPrintable(caption));
        QVERIFY(!caption.contains("Unrelated"));
        QCOMPARE(store.searchKnowledge("kitchen scene").value(0).toMap()["kind"].toString(), QString("highlight"));
    }
    void syncKeepsLibrariesTheSameThroughAFolder()
    {
        QTemporaryDir directory;
        const auto drive = directory.filePath("Drive");
        QVERIFY(QDir().mkpath(drive));
        const auto path = directory.filePath("shared.pdf");
        writeFixture(path, "Shared Paper");
        const auto source = QUrl::fromLocalFile(path);
        const auto scalar = [](const ResearchStore &store, const QString &sql) {
            WorkerConnection db(store.dataDirectory() + "/owelk.sqlite3", true);
            QSqlQuery query(db.db);
            return query.exec(sql) && query.next() ? query.value(0) : QVariant();
        };
        const auto annotate = [](ResearchStore &store, const QUrl &paper, const QString &body) {
            QSignalSpy loaded(&store, &ResearchStore::highlightsLoaded),
                done(&store, &ResearchStore::annotationFinished);
            store.loadHighlights(paper);
            QTRY_COMPARE_WITH_TIMEOUT(loaded.size(), 1, 10000);
            store.saveAnnotation(paper, 1,
                {{"kind", "text"}, {"body", body}, {"sha256", loaded.last()[4]},
                    {"rectangles", QVariantList{QVariantMap{{"x", .1}, {"y", .2}, {"width", .3}, {"height", .1}}}}});
            QTRY_COMPARE_WITH_TIMEOUT(done.size(), 1, 10000);
            QVERIFY(done.last()[0].toBool());
        };
        QString error;
        ResearchStore mac(directory.filePath("mac"));
        QVERIFY2(mac.initialize(&error), qPrintable(error));
        QVERIFY(mac.setSetting("pdfNames.parts", "title")); // Shown by their titles alone here.
        QVERIFY(mac.rememberDocument(source));
        QTRY_COMPARE_WITH_TIMEOUT(mac.paperTitle(source), QString("Shared Paper"), 10000);
        QTRY_VERIFY_WITH_TIMEOUT(!scalar(mac, "SELECT sha256 FROM documents").toString().isEmpty(), 10000);
        const auto sha = scalar(mac, "SELECT sha256 FROM documents").toString();
        annotate(mac, source, "Check the drift term");
        const auto region = markRegion(mac, source);
        QVERIFY(!region.isEmpty());
        const auto note = mac.createNote("Idea", "Radar drift");
        const auto robots = mac.createCollection("Robots");
        QVERIFY(mac.setDocumentCollection(source, robots, true));
        QVERIFY(mac.setReadingState(source, "read"));
        // A Thread of one's own in the AI panel travels with the chats in it.
        const auto chat
            = mac.createAiThread({{"title", "Drift"}, {"provider", "claude"}, {"model", "m"}, {"source", source}});
        const auto radar = mac.createAiFolder("Radar");
        QCOMPARE(mac.moveAiThreads({chat}, radar), 1);
        auto *macSync = mac.librarySync();
        QCOMPARE(macSync->setFolder(QUrl::fromLocalFile(drive)), QString());
        QVERIFY2(macSync->syncBlocking().error.isEmpty(), qPrintable(macSync->status()));
        QVERIFY(QFileInfo::exists(drive + "/Owelk/Papers/" + sha + ".pdf"));

        // A second computer choosing the same folder gets everything, the PDF and images included.
        ResearchStore ubuntu(directory.filePath("ubuntu"));
        QVERIFY2(ubuntu.initialize(&error), qPrintable(error));
        QVERIFY(ubuntu.setSetting("pdfNames.parts", "title")); // Shown by their titles alone here.
        auto *ubuntuSync = ubuntu.librarySync();
        QCOMPARE(ubuntuSync->setFolder(QUrl::fromLocalFile(drive)), QString());
        const auto outcome = ubuntuSync->syncBlocking();
        QVERIFY2(outcome.error.isEmpty(), qPrintable(outcome.error));
        QCOMPARE(outcome.waiting, 0);
        const auto papers = ubuntu.libraryDocuments();
        QCOMPARE(papers.size(), 1);
        const auto copy = papers[0].toMap()["url"].toUrl();
        QVERIFY(copy.toLocalFile().startsWith(ubuntu.dataDirectory() + "/papers/"));
        QVERIFY(QFileInfo::exists(copy.toLocalFile()));
        QCOMPARE(ubuntu.displayName(copy), QString("Shared Paper"));
        QCOMPARE(papers[0].toMap()["readingState"].toString(), QString("read"));
        QCOMPARE(ubuntu.note(note)["title"].toString(), QString("Idea"));
        QCOMPARE(ubuntu.collections().size(), 1);
        QCOMPARE(scalar(ubuntu, "SELECT body FROM highlights WHERE kind='text'").toString(),
            QString("Check the drift term"));
        QCOMPARE(scalar(ubuntu, "SELECT count(*) FROM highlights WHERE kind='area' AND deleted_at IS NULL").toInt(), 1);
        QCOMPARE(ubuntu.aiThread(chat)["folder"].toString(), radar);
        const auto folders = ubuntu.aiFolders();
        QVERIFY(std::any_of(folders.cbegin(), folders.cend(),
            [&](const QVariant &row) { return row.toMap()["id"] == radar && row.toMap()["name"] == "Radar"; }));

        // Edits travel back, and of two edits to the same note the later one wins on both.
        QVERIFY(ubuntu.saveNote(note, "Idea from Ubuntu", "Radar drift"));
        QVERIFY(ubuntuSync->syncBlocking().error.isEmpty());
        QVERIFY(macSync->syncBlocking().error.isEmpty());
        QCOMPARE(mac.note(note)["title"].toString(), QString("Idea from Ubuntu"));
        QVERIFY(mac.saveNote(note, "Older", "x"));
        QTest::qWait(5);
        QVERIFY(ubuntu.saveNote(note, "Newer", "y"));
        for (auto *sync : {macSync, ubuntuSync, macSync}) QVERIFY(sync->syncBlocking().error.isEmpty());
        QCOMPARE(mac.note(note)["title"].toString(), QString("Newer"));
        QCOMPARE(ubuntu.note(note)["title"].toString(), QString("Newer"));
        // Removals travel too; the Mac's own PDF stays where it was.
        QVERIFY(ubuntu.deleteCollection(robots));
        QVERIFY(ubuntuSync->syncBlocking().error.isEmpty());
        QVERIFY(macSync->syncBlocking().error.isEmpty());
        QCOMPARE(mac.collections().size(), 0);
        QCOMPARE(mac.libraryDocuments()[0].toMap()["url"].toUrl(), source);

        // A computer that already had the same PDF ends with one paper holding everybody's notes.
        const auto own = directory.filePath("own copy.pdf");
        QVERIFY(QFile::copy(path, own));
        ResearchStore laptop(directory.filePath("laptop"));
        QVERIFY2(laptop.initialize(&error), qPrintable(error));
        QVERIFY(laptop.setSetting("pdfNames.parts", "title")); // Shown by their titles alone here.
        QVERIFY(laptop.rememberDocument(QUrl::fromLocalFile(own)));
        QTRY_VERIFY_WITH_TIMEOUT(!scalar(laptop, "SELECT sha256 FROM documents").toString().isEmpty(), 10000);
        annotate(laptop, QUrl::fromLocalFile(own), "Laptop remark");
        QCOMPARE(laptop.librarySync()->setFolder(QUrl::fromLocalFile(drive)), QString());
        QVERIFY(laptop.librarySync()->syncBlocking().error.isEmpty());
        for (auto *store : {&laptop, &mac}) {
            if (store == &mac) QVERIFY(macSync->syncBlocking().error.isEmpty());
            QCOMPARE(store->libraryDocuments().size(), 1);
            QCOMPARE(scalar(*store, "SELECT count(*) FROM documents").toInt(), 1);
            QCOMPARE(scalar(*store, "SELECT count(*) FROM highlights WHERE deleted_at IS NULL").toInt(), 3);
            QCOMPARE(
                scalar(*store, "SELECT count(*) FROM highlights h JOIN documents d ON d.id=h.document_id").toInt(), 3);
        }
        QCOMPARE(laptop.libraryDocuments()[0].toMap()["url"].toUrl(), QUrl::fromLocalFile(own));
        QCOMPARE(scalar(laptop, "SELECT id FROM documents"), scalar(mac, "SELECT id FROM documents"));
        // A removed annotation is removed on the others too, even when they merge the papers in the same
        // pass as they read the removal.
        QVERIFY(mac.removeHighlight(region));
        QVERIFY(macSync->syncBlocking().error.isEmpty());
        QVERIFY(ubuntuSync->syncBlocking().error.isEmpty());
        QCOMPARE(scalar(ubuntu, "SELECT count(*) FROM highlights WHERE kind='area' AND deleted_at IS NULL").toInt(), 0);
        // Once everything has gone round, a pass neither sends nor receives anything.
        for (int round = 0; round < 2; ++round)
            for (auto *sync : {macSync, ubuntuSync, laptop.librarySync()})
                QVERIFY(sync->syncBlocking().error.isEmpty());
        for (auto *sync : {macSync, ubuntuSync, laptop.librarySync()}) {
            const auto quiet = sync->syncBlocking();
            QCOMPARE(quiet.sent, 0);
            QCOMPARE(quiet.received, 0);
        }
        QCOMPARE(scalar(ubuntu, "SELECT count(*) FROM documents").toInt(), 1);
    }
    void syncTakesADeletedPapersPdfOutOfTheFolder()
    {
        // A paper deleted for good takes its PDF out of the shared folder once no paper uses it (the Trash keeps it,
        // for Restore); a Library paper's PDF missing there goes back from a computer that has it.
        QTemporaryDir directory;
        const auto drive = directory.filePath("Drive");
        QVERIFY(QDir().mkpath(drive));
        const auto scalar = [](const ResearchStore &store, const QString &sql) {
            WorkerConnection db(store.dataDirectory() + "/owelk.sqlite3", true);
            QSqlQuery query(db.db);
            return query.exec(sql) && query.next() ? query.value(0) : QVariant();
        };
        QString error;
        ResearchStore mac(directory.filePath("mac")), ubuntu(directory.filePath("ubuntu"));
        QVERIFY2(mac.initialize(&error) && ubuntu.initialize(&error), qPrintable(error));
        // Read from where they are, so deleting sends nothing on this computer to the system Trash.
        QVERIFY(mac.setSetting("library.keepPdfs", "0"));
        const auto paper = QUrl::fromLocalFile(directory.filePath("paper.pdf")),
                   copy = QUrl::fromLocalFile(directory.filePath("same bytes.pdf"));
        writeFixture(paper.toLocalFile(), "Deleted Paper");
        QVERIFY(QFile::copy(paper.toLocalFile(), copy.toLocalFile()));
        QCOMPARE(mac.addDocuments({paper, copy}), 2);
        QTRY_COMPARE_WITH_TIMEOUT(
            scalar(mac, "SELECT count(DISTINCT sha256) FROM documents WHERE sha256<>''").toInt(), 1, 10000);
        QTRY_COMPARE_WITH_TIMEOUT(scalar(mac, "SELECT count(*) FROM documents WHERE sha256=''").toInt(), 0, 10000);
        const auto sha = scalar(mac, "SELECT sha256 FROM documents").toString();
        const auto shared = drive + "/Owelk/Papers/" + sha + ".pdf";
        const auto sync = [](ResearchStore &store) {
            const auto outcome = store.librarySync()->syncBlocking();
            return outcome.error.isEmpty() ? QString() : outcome.error;
        };
        QCOMPARE(mac.librarySync()->setFolder(QUrl::fromLocalFile(drive)), QString());
        QCOMPARE(sync(mac), QString());
        QVERIFY(QFileInfo::exists(shared));
        QCOMPARE(ubuntu.librarySync()->setFolder(QUrl::fromLocalFile(drive)), QString());
        QCOMPARE(sync(ubuntu), QString());
        const auto ubuntuCopy = QUrl(scalar(ubuntu, "SELECT url FROM documents").toString()).toLocalFile();
        QVERIFY(QFileInfo::exists(ubuntuCopy));

        // Gone from the folder (lost, or taken away by a computer that had not heard of this paper): back from here.
        QVERIFY(QFile::remove(shared));
        QCOMPARE(sync(mac), QString());
        QVERIFY(QFileInfo::exists(shared));

        // In the Trash, and one copy deleted for good while the other still uses the PDF: it stays.
        QCOMPARE(mac.deletePapers({paper}), 1);
        QCOMPARE(sync(mac), QString());
        QVERIFY(QFileInfo::exists(shared));
        QCOMPARE(mac.purgePapers({paper}), 1);
        QCOMPARE(sync(mac), QString());
        QVERIFY(QFileInfo::exists(shared));

        // The last paper that uses it deleted for good: the folder's copy goes; the original file stays.
        QCOMPARE(mac.deletePapers({copy}), 1);
        QCOMPARE(mac.purgePapers({copy}), 1);
        QCOMPARE(sync(mac), QString());
        QVERIFY(!QFileInfo::exists(shared));
        QVERIFY(QFileInfo::exists(paper.toLocalFile()) && QFileInfo::exists(copy.toLocalFile()));

        // Put back meanwhile (another computer sending it before it heard): the computer that hears of the deletion
        // takes it away again. (Its own copy goes to the system Trash, so the test removes it first.)
        QVERIFY(QFile::copy(paper.toLocalFile(), shared));
        QVERIFY(QFile::remove(ubuntuCopy));
        QCOMPARE(sync(ubuntu), QString());
        QCOMPARE(scalar(ubuntu, "SELECT count(*) FROM documents").toInt(), 0);
        QVERIFY(!QFileInfo::exists(shared));
        QCOMPARE(scalar(ubuntu, "SELECT count(*) FROM sync_gone").toInt(), 0);
        QCOMPARE(scalar(mac, "SELECT count(*) FROM sync_gone").toInt(), 0);
    }
    void syncKeepsFileNamesFromTheFolderInPlace()
    {
        QTemporaryDir directory;
        const auto drive = directory.filePath("Drive");
        QVERIFY(QDir().mkpath(drive));
        QString error;
        ResearchStore mac(directory.filePath("mac"));
        QVERIFY2(mac.initialize(&error), qPrintable(error));
        auto *sync = mac.librarySync();
        QCOMPARE(sync->setFolder(QUrl::fromLocalFile(drive)), QString());
        QVERIFY(sync->syncBlocking().error.isEmpty());
        // A row naming its image "../escaped.png" (written by hand or by a broken program) must not reach a file
        // outside the annotation images.
        QVERIFY(QDir().mkpath(drive + "/Owelk/devices/other") && QDir().mkpath(drive + "/Owelk/Files"));
        QFile planted(drive + "/Owelk/Files/escaped.png");
        QVERIFY(planted.open(QIODevice::WriteOnly) && planted.write("x") == 1);
        planted.close();
        const auto stamp = QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs);
        const QJsonObject row{{"id", "h1"}, {"document_id", "d1"}, {"sha256", "x"}, {"page", 0}, {"text", ""},
            {"rectangles", "[]"}, {"start_index", -1}, {"end_index", -1}, {"created_at", stamp}, {"kind", "image"},
            {"image", "../escaped.png"}};
        QFile log(drive + "/Owelk/devices/other/00000001.jsonl");
        QVERIFY(log.open(QIODevice::WriteOnly));
        log.write(QJsonDocument(QJsonObject{{"t", "highlights"}, {"k", QJsonArray{"h1"}},
                                    {"v", QDateTime::currentMSecsSinceEpoch()}, {"d", "other"}, {"r", row}})
                      .toJson(QJsonDocument::Compact)
            + '\n');
        log.close();
        QVERIFY(sync->syncBlocking().error.isEmpty());
        QVERIFY(sync->syncBlocking().error.isEmpty());
        QVERIFY(!QFileInfo::exists(mac.dataDirectory() + "/escaped.png"));
    }
    void markdownShowsMathAsImages()
    {
        QTemporaryDir directory;
        ResearchStore store(directory.filePath("data"));
        QString error;
        QVERIFY2(store.initialize(&error), qPrintable(error));
        const auto html = store.markdownHtml("Energy $E=mc^2$ with $a_1 \\cdot b_2$ and\n\n$$\\frac{a}{b}$$\n\n"
                                             "Cost $5 and $10, `$PATH`, \\$x\\$ and $$still open",
            "#3366cc", "#202020", 14);
        // Three formulas become images (the display one centred); _ inside math is not emphasis.
        QCOMPARE(html.count("image://math/"), 3);
        QVERIFY(html.contains("align=\"center\""));
        QVERIFY(!html.contains("<em>") && !html.contains("font-style:italic"));
        // Prices, code, escaped dollars and an unclosed formula stay text.
        QVERIFY(html.contains("$5 and $10"));
        QVERIFY(html.contains("$PATH"));
        QVERIFY(html.contains("$x$"));
        QVERIFY(html.contains("$$still open"));
        // The images are real drawings in the text colour, at twice the shown size.
        static const QRegularExpression image(R"re(image://math/(\w+)" width="(\d+)" height="(\d+)")re");
        const auto m = image.match(html);
        QVERIFY(m.hasMatch());
        const auto drawn = MathRenderer::cached(m.captured(1));
        QVERIFY(!drawn.isNull());
        QCOMPARE(drawn.width(), m.captured(2).toInt() * 2);
        bool inked = false;
        for (int y = 0; y < drawn.height() && !inked; ++y)
            for (int x = 0; x < drawn.width() && !inked; ++x) inked = qAlpha(drawn.pixel(x, y)) > 128;
        QVERIFY(inked);
        // Copied or quoted, the formulas come back as LaTeX.
        const auto plain = store.plainTextWithMath(html);
        QVERIFY(plain.contains("$E=mc^2$"));
        QVERIFY(plain.contains("$$\\frac{a}{b}$$"));
        QVERIFY(plain.contains("Energy"));
        // Without math the HTML is what Qt makes of the Markdown.
        QVERIFY(!store.markdownHtml("Plain **text**", "#3366cc").contains("image://"));
        // Pictures on the web are never fetched (an AI answer could carry words away in the address): their
        // alt text stays.
        const auto remote = store.markdownHtml(
            "See ![the chart](https://example.com/c.png?q=secret) and ![x][r]\n\n[r]: https://example.com/d.png",
            "#3366cc");
        QVERIFY(!remote.contains("<img") && !remote.contains("example.com"));
        QVERIFY(remote.contains("the chart"));
    }
    void quotedPassagesAreFoundOnTheirPage()
    {
        QTemporaryDir directory;
        const auto path = directory.filePath("quoted.pdf");
        writeFixture(path, "Quoted Paper");
        QPdfDocument pdf;
        QCOMPARE(pdf.load(path), QPdfDocument::Error::None);
        // Line 4 of page 2 is at y = 189 + 3 * 20 points on an A4 page (842 points high).
        const auto region = ResearchStore::passageRegion(pdf, 1, "Research finding 2.4: occlusion links observation");
        QVERIFY(!region.isEmpty());
        QVERIFY(region.y() > 0.27 && region.y() < 0.31);
        // Case, quotes and a changed ending still find the place; text from another page does not.
        QVERIFY(
            !ResearchStore::passageRegion(pdf, 1, "\u201cresearch FINDING 2.4: occlusion links something else\u201d")
                .isEmpty());
        QVERIFY(ResearchStore::passageRegion(pdf, 1, "Research finding 5.4: occlusion links observation").isEmpty());
        QVERIFY(ResearchStore::passageRegion(pdf, 9, "Research finding").isEmpty());
    }
    void figurePreviewsCoverTheFigureAndItsCaption()
    {
        QTemporaryDir directory;
        const auto path = directory.filePath("figure.pdf");
        writeFixture(path, "Figure Paper");
        QPdfDocument pdf;
        QCOMPARE(pdf.load(path), QPdfDocument::Error::None);
        // The fixture: body text down to y ~ 392, the chart at 430-595, the caption line at ~613-626,
        // then more text at 678.
        const auto all = pdf.getAllText(0).text();
        const auto at = all.indexOf("Figure 1.");
        QVERIFY(at >= 0);
        const auto caption = pdf.getSelectionAtIndex(0, int(at), 20).boundingRectangle();
        QVERIFY(!caption.isEmpty());
        const auto region = ReferenceFinder::floatRegion(pdf, 0, caption, false);
        QVERIFY(!region.isEmpty());
        const QRectF area(
            region["x"].toDouble(), region["y"].toDouble(), region["width"].toDouble(), region["height"].toDouble());
        QVERIFY2(area.top() > 380 && area.top() < 430, qPrintable(QString::number(area.top())));
        QVERIFY2(area.bottom() >= caption.bottom() && area.bottom() < 660, qPrintable(QString::number(area.bottom())));
        QVERIFY2(
            area.left() < 40 && area.right() > 340, qPrintable(QString("%1 %2").arg(area.left()).arg(area.right())));
        QVERIFY2(region["caption"].toString().startsWith("Figure 1. Capture this chart"),
            qPrintable(region["caption"].toString()));
    }
    void explainFindsTheObjectUnderThePointer()
    {
        QTemporaryDir directory;
        const auto path = directory.filePath("objects.pdf");
        writeFixture(path, "Object Paper", 1);
        QPdfDocument pdf;
        QCOMPARE(pdf.load(path), QPdfDocument::Error::None);
        // Inside the chart (430-595) and on its caption: the figure with its caption.
        for (const auto &point : {QPointF(250, 500), QPointF(120, 620)}) {
            const auto figure = ReferenceFinder::findObject(pdf, 0, point);
            QCOMPARE(figure["kind"].toString(), QString("figure"));
            QCOMPARE(figure["label"].toString(), QString("Figure 1"));
            QCOMPARE(figure["page"].toInt(), 0);
        }
        // Running text is no object.
        QVERIFY(ReferenceFinder::findObject(pdf, 0, QPointF(120, 230)).isEmpty());

        // A displayed equation between paragraphs, and an algorithm with its steps.
        const auto mathPath = directory.filePath("math.pdf");
        {
            QPdfWriter writer(mathPath);
            writer.setPageSize(QPageSize(QPageSize::A4));
            writer.setResolution(72);
            QPainter painter(&writer);
            painter.setFont(QFont("Helvetica", 11));
            painter.drawText(35, 100, "The state is propagated with the motion model of the robot as follows:");
            painter.drawText(150, 140, QString::fromUtf8("x = A x + B u + w"));
            painter.drawText(500, 140, "(2)");
            painter.drawText(35, 180, "where the noise term is drawn from a zero mean Gaussian distribution here.");
            painter.drawText(35, 260, "Algorithm 1 Frontier Selection");
            painter.drawText(35, 280, "Require: frontier set F, robot position p");
            painter.drawText(35, 298, "1: for each frontier f in F do");
            painter.drawText(35, 316, "2: score f by distance");
            painter.drawText(35, 334, "3: end for");
            painter.drawText(
                35, 400, "After the selection the robot moves to the best frontier and the map is updated.");
            painter.drawText(35, 418, "This continues until the goal object is found or the time budget is spent.");
        }
        QPdfDocument math;
        QCOMPARE(math.load(mathPath), QPdfDocument::Error::None);
        // Points on the words themselves (the writer adds page margins).
        const auto text = math.getAllText(0).text();
        const auto at = [&](const QString &words) {
            return math.getSelectionAtIndex(0, int(text.indexOf(words)), int(words.size()))
                .boundingRectangle()
                .center();
        };
        const auto equation = ReferenceFinder::findObject(math, 0, at("B u"));
        QCOMPARE(equation["kind"].toString(), QString("equation"));
        QCOMPARE(equation["label"].toString(), QString("Equation (2)"));
        const QRectF box(equation["x"].toDouble(), equation["y"].toDouble(), equation["width"].toDouble(),
            equation["height"].toDouble());
        QVERIFY(box.contains(at("(2)")) && box.contains(at("x = A")));
        QVERIFY(box.bottom() < at("where the noise").y() && box.top() > at("The state").y());
        const auto algorithm = ReferenceFinder::findObject(math, 0, at("score f"));
        QCOMPARE(algorithm["kind"].toString(), QString("algorithm"));
        QCOMPARE(algorithm["label"].toString(), QString("Algorithm 1"));
        const QRectF steps(algorithm["x"].toDouble(), algorithm["y"].toDouble(), algorithm["width"].toDouble(),
            algorithm["height"].toDouble());
        QVERIFY(steps.contains(at("Algorithm 1")) && steps.contains(at("3: end")));
        QVERIFY(!steps.contains(at("After the selection")));
        QVERIFY(ReferenceFinder::findObject(math, 0, at("propagated with")).isEmpty());
    }
    void twoColumnPagesKeepObjectsInTheirColumn()
    {
        // A two-column page: body text on the left beside an algorithm on the right, line for line (their
        // lines once ran together across the gutter), then two figures and a table caption side by side.
        QTemporaryDir directory;
        const auto path = directory.filePath("columns.pdf");
        {
            QPdfWriter writer(path);
            writer.setPageSize(QPageSize(QPageSize::A4));
            writer.setResolution(72);
            QPainter painter(&writer);
            painter.setFont(QFont("Helvetica", 9));
            // Column by column, as typesetting writes them.
            for (int line = 0; line < 22; ++line)
                painter.drawText(
                    30, 60 + line * 12, QString("Body text of the left column, line %1 here.").arg(line + 1));
            for (int line = 0; line < 22; ++line) {
                if (line == 0)
                    painter.drawText(300, 60, "Algorithm 1 Frontier Selection");
                else if (line == 1)
                    painter.drawText(300, 72, "Require: frontier set F");
                else
                    painter.drawText(
                        300 + (line % 3) * 8, 60 + line * 12, QString("%1: x%1 = step(x, %1)").arg(line - 1));
            }
            painter.drawText(30, 360, "After the steps the paper goes on in the left column as usual text.");
            painter.fillRect(QRect(40, 400, 220, 120), QColor("#bbbbbb"));
            painter.drawText(30, 540, "Fig. 6: The left figure.");
            painter.fillRect(QRect(310, 400, 220, 90), QColor("#bbbbbb"));
            painter.drawText(300, 510, "Fig. 8: The right figure.");
            painter.drawText(300, 530, "TABLE IV: The right table");
            painter.drawText(300, 548, "Method   Error   Time");
            painter.drawText(300, 562, "Ours     0.10    12");
            painter.fillRect(QRect(40, 570, 220, 80), QColor("#bbbbbb"));
            painter.drawText(30, 666, "Fig. 7: Another left figure.");
            for (int line = 0; line < 6; ++line)
                painter.drawText(
                    300, 600 + line * 12, QString("More text of the right column, line %1 here.").arg(line + 1));
        }
        QPdfDocument pdf;
        QCOMPARE(pdf.load(path), QPdfDocument::Error::None);
        const auto text = pdf.getAllText(0).text();
        const auto at = [&](const QString &words) {
            return pdf.getSelectionAtIndex(0, int(text.indexOf(words)), int(words.size())).boundingRectangle().center();
        };
        const auto label
            = [&](const QPointF &point) { return ReferenceFinder::findObject(pdf, 0, point)["label"].toString(); };
        // Every step of the algorithm, also the last ones beside the body text.
        QCOMPARE(label(at("1: x1")), QString("Algorithm 1"));
        QCOMPARE(label(at("19: x19")), QString("Algorithm 1"));
        QVERIFY(label(at("line 20 here")).isEmpty());
        // Each figure in its own column; a table's title is the table's.
        const auto rightFigure = at("Fig. 8") - QPointF(-60, 60);
        QCOMPARE(label(rightFigure), QString("Figure 8"));
        QCOMPARE(label(at("Fig. 6") - QPointF(-60, 60)), QString("Figure 6"));
        QCOMPARE(label(at("TABLE IV")), QString("Table IV"));
        QCOMPARE(label(at("Ours")), QString("Table IV"));
        QCOMPARE(label(at("Fig. 7") - QPointF(-60, 40)), QString("Figure 7"));
    }
    void wordsUnderThePointerAreFoundAcrossTheWholeGlyph()
    {
        QTemporaryDir directory;
        const auto path = directory.filePath("symbols.pdf");
        {
            QPdfWriter writer(path);
            writer.setResolution(72);
            QPainter painter(&writer);
            painter.setFont(QFont("Helvetica", 28));
            painter.drawText(40, 80, QString::fromUtf8("x ⊞ δx and y"));
        }
        QPdfDocument pdf;
        QCOMPARE(pdf.load(path), QPdfDocument::Error::None);
        const auto text = pdf.getAllText(0).text();
        const auto box = [&](const QString &part) {
            return pdf.getSelectionAtIndex(0, int(text.indexOf(part)), int(part.size())).boundingRectangle();
        };
        ReferenceFinder finder(std::make_shared<std::atomic_bool>(false));
        QSignalSpy found(&finder, &ReferenceFinder::wordFound);
        const auto source = QUrl::fromLocalFile(path);
        const auto wordAt = [&](const QPointF &point) {
            const auto before = found.size();
            finder.wordAt(source, 0, point, 1);
            [&] { QTRY_COMPARE_WITH_TIMEOUT(found.size(), before + 1, 5000); }();
            return found.last().at(1).toMap();
        };
        // Anywhere on the glyph: its middle, near its left edge, near its top (a short selection used to
        // find a character only at the glyph's right edge).
        const auto symbol = box(QString::fromUtf8("⊞"));
        QVERIFY(!symbol.isEmpty());
        for (const auto &point : {symbol.center(), QPointF(symbol.left() + 1, symbol.center().y()),
                 QPointF(symbol.center().x(), symbol.top() + 1)})
            QCOMPARE(wordAt(point)["glyph"].toString(), QString::fromUtf8("⊞"));
        QCOMPARE(wordAt(box("δx").center())["word"].toString(), QString::fromUtf8("δx"));
        // Off the text by more than the tolerance: nothing.
        QVERIFY(wordAt(QPointF(symbol.center().x(), symbol.bottom() + 20)).isEmpty());
    }
    void notesLinksBacklinksAndTrash()
    {
        QTemporaryDir directory;
        const auto path = directory.filePath("linked.pdf");
        writeFixture(path, "Linked Paper");
        const auto source = QUrl::fromLocalFile(path);
        ResearchStore store(directory.filePath("data"));
        QString error;
        QVERIFY2(store.initialize(&error), qPrintable(error));
        QVERIFY(store.rememberDocument(source));
        // The title is read from the PDF in the background.
        QTRY_COMPARE_WITH_TIMEOUT(store.paperTitle(source), QString("Linked Paper"), 10000);
        const auto region = markRegion(store, source, 1);
        QVERIFY(!region.isEmpty());
        const auto paper = store.documentLinkId(source);
        // A note body links with owelk:// URLs; saving keeps the link table in sync.
        const auto ideas = store.createNote("Ideas", "See " + store.markdownLink("document", paper));
        QVERIFY(!ideas.isEmpty());
        QVERIFY(store.markdownLink("document", paper).contains("Linked Paper"));
        QCOMPARE(store.backlinks("document", paper).size(), 1);
        const auto other = store.createNote("Other", "");
        QVERIFY(store.appendNoteLink(other, "highlight", region));
        QVERIFY(store.appendNoteLink(other, "highlight", region)); // Idempotent.
        QCOMPARE(store.note(other)["body"].toString().count("owelk://highlight/"), 1);
        // A paper's backlinks include notes that link to its annotations.
        QCOMPARE(store.backlinks("document", paper).size(), 2);
        QCOMPARE(store.backlinks("highlight", region)[0].toMap()["id"].toString(), other);
        QVERIFY(store.saveNote(ideas, "Ideas", "no links now"));
        QCOMPARE(store.backlinks("document", paper).size(), 1);
        // Search, link candidates and trash.
        QCOMPARE(store.searchKnowledge("no links now").value(0).toMap()["kind"].toString(), QString("note"));
        const auto linkedCandidates = store.linkCandidates("Linked");
        QVERIFY(std::any_of(linkedCandidates.cbegin(), linkedCandidates.cend(),
            [](const QVariant &r) { return r.toMap()["kind"] == "document"; }));
        QVERIFY(!store.purgeNote(other)); // Only trashed notes can be purged.
        QVERIFY(store.deleteNote(other));
        QVERIFY(store.backlinks("document", paper).isEmpty()); // Trashed notes are not shown as backlinks.
        QCOMPARE(store.notes(true).size(), 1);
        QVERIFY(!store.saveNote(other, "x", "y"));
        QVERIFY(store.restoreNote(other));
        QCOMPARE(store.backlinks("document", paper).size(), 1);
        QVERIFY(store.deleteNote(other));
        QVERIFY(store.purgeNote(other));
        QVERIFY(store.note(other).isEmpty());
        QVERIFY(store.backlinks("highlight", region).isEmpty());
        QVERIFY(!store.addLink("note", ideas, "note", ideas)); // No self links.
    }
    void libraryCollectionsTagsFiltersAndExclusion()
    {
        QTemporaryDir directory;
        QList<QUrl> papers;
        const QStringList titles{"Gaussian Splatting Study", "Occlusion Reasoning", "Semantic Mapping Survey"};
        for (int i = 0; i < 3; ++i) {
            const auto path = directory.filePath(QString("paper%1.pdf").arg(i));
            writeFixture(path, titles[i]);
            papers << QUrl::fromLocalFile(path);
        }
        ResearchStore store(directory.filePath("data"));
        QString error;
        QVERIFY2(store.initialize(&error), qPrintable(error));
        QVERIFY(store.setSetting("pdfNames.parts", "title")); // Shown by their titles alone here.
        for (const auto &paper : papers) QVERIFY(store.rememberDocument(paper));
        QTRY_COMPARE_WITH_TIMEOUT(store.paperTitle(papers[2]), titles[2], 10000);
        QCOMPARE(store.libraryDocuments().size(), 3);
        // Collections nest; a parent shows its sub-collections' papers. Deleting keeps the papers.
        const auto robotics = store.createCollection("Robotics"), slam = store.createCollection("SLAM", robotics);
        QVERIFY(!robotics.isEmpty() && !slam.isEmpty());
        QVERIFY(store.createCollection("Orphan", "missing-parent").isEmpty());
        QVERIFY(store.setDocumentCollection(papers[0], slam, true));
        QVERIFY(store.setDocumentCollection(papers[1], robotics, true));
        QCOMPARE(store.libraryDocuments({{"collection", robotics}}).size(), 2);
        QCOMPARE(store.libraryDocuments({{"collection", slam}}).size(), 1);
        QCOMPARE(store.collections()[1].toMap()["depth"].toInt(), 1);
        QVERIFY(store.renameCollection(slam, "Visual SLAM"));
        // Tags: case-insensitive, unused ones vanish.
        QVERIFY(store.setDocumentTags(papers[0], {"to read", "SLAM", "slam"}));
        QVERIFY(store.setDocumentTags(papers[2], {"To Read"}));
        QCOMPARE(store.tags().size(), 2);
        const auto toRead = store.tags()[1].toMap();
        QCOMPARE(toRead["name"].toString(), QString("to read"));
        QCOMPARE(store.libraryDocuments({{"tag", toRead["id"]}}).size(), 2);
        QVERIFY(store.setDocumentTags(papers[0], {}));
        QCOMPARE(store.tags().size(), 1);
        // State, favorite, text and year filters; sorting by title.
        QVERIFY(store.setReadingState(papers[1], "read"));
        QVERIFY(store.setFavorite(papers[2], true));
        QCOMPARE(store.libraryDocuments({{"state", "read"}}).size(), 1);
        QCOMPARE(store.libraryDocuments({{"favorite", true}}).size(), 1);
        QCOMPARE(store.libraryDocuments({{"text", "occlusion"}}).size(), 1);
        QVERIFY(store.updateDocumentDetails(papers[0], {{"title", titles[0]}, {"year", "2023"}}));
        QCOMPARE(store.libraryDocuments({{"yearFrom", 2020}, {"yearTo", 2024}}).size(), 1);
        QCOMPARE(store.libraryDocuments({{"sort", "title"}})[0].toMap()["name"].toString(), titles[0]);
        // Search finds collections and tags, and library scope limits saved-item search.
        const auto visualHits = store.searchKnowledge("visual");
        QVERIFY(std::any_of(visualHits.cbegin(), visualHits.cend(),
            [](const QVariant &r) { return r.toMap()["kind"] == "collection"; }));
        const QVariantList scope{papers[1]};
        QCOMPARE(store.searchKnowledge("study", {}, "filename", scope).size(), 0);
        QCOMPARE(store.searchKnowledge("study", {}, "filename").size(), 1);
        QVERIFY(store.deleteCollection(robotics));
        QCOMPARE(store.collections().size(), 1); // The sub-collection moved up.
        QCOMPARE(store.libraryDocuments({{"collection", slam}}).size(), 1);
        // Excluding a paper removes its pages from text search; including it indexes it again.
        auto *index = qobject_cast<PaperIndex *>(store.paperIndex());
        QTRY_VERIFY_WITH_TIMEOUT(!index->busy(), 20000);
        QSignalSpy found(index, &PaperIndex::searchFinished);
        const auto search = [&] {
            found.clear();
            index->searchGrouped("occlusion", {}, 0);
            return found.wait(5000) ? found[0][1].toList() : QVariantList();
        };
        QVERIFY(!search().isEmpty());
        QVERIFY(store.setExcludedFromIndex(papers[0], true));
        QVERIFY(store.setExcludedFromIndex(papers[1], true));
        QVERIFY(store.setExcludedFromIndex(papers[2], true));
        QTRY_VERIFY_WITH_TIMEOUT(!index->busy(), 10000);
        QVERIFY(search().isEmpty());
        QVERIFY(store.rememberDocument(papers[0])); // Opening an excluded paper does not re-index it.
        QTRY_VERIFY_WITH_TIMEOUT(!index->busy(), 10000);
        QVERIFY(search().isEmpty());
        QVERIFY(store.setExcludedFromIndex(papers[0], false));
        QTRY_VERIFY_WITH_TIMEOUT(!index->busy(), 20000);
        QVERIFY(!search().isEmpty());
        // A collection/tag scope restricts PDF text search to its papers.
        found.clear();
        index->searchGrouped("occlusion", {}, 0, QStringList{});
        QVERIFY(found.wait(5000));
        QVERIFY(found[0][1].toList().isEmpty());
    }
    void readingStateFavoriteAndDuplicates()
    {
        QTemporaryDir directory;
        const auto original = directory.filePath("original.pdf"), copy = directory.filePath("copy.pdf");
        writeFixture(original, "Duplicate Paper");
        QVERIFY(QFile::copy(original, copy));
        ResearchStore store(directory.filePath("data"));
        QString error;
        QVERIFY2(store.initialize(&error), qPrintable(error));
        QSignalSpy duplicates(&store, &ResearchStore::duplicateFound);
        const auto first = QUrl::fromLocalFile(original), second = QUrl::fromLocalFile(copy);
        QVERIFY(store.rememberDocument(first));
        QCOMPARE(store.documentDetails(first)["readingState"].toString(), QString("reading"));
        QVERIFY(store.setReadingState(first, "read"));
        QVERIFY(store.rememberDocument(first)); // Reopening does not demote a finished paper.
        QCOMPARE(store.documentDetails(first)["readingState"].toString(), QString("read"));
        QVERIFY(!store.setReadingState(first, "skimmed"));
        QVERIFY(store.setFavorite(first, true));
        QTRY_VERIFY_WITH_TIMEOUT(store.recentDocuments().value(0).toMap()["favorite"].toBool(), 5000);
        QTest::qWait(200);
        QVERIFY(duplicates.isEmpty()); // The only copy is not its own duplicate.
        QVERIFY(store.rememberDocument(second));
        QTRY_COMPARE_WITH_TIMEOUT(duplicates.size(), 1, 10000);
        QCOMPARE(duplicates[0][0].toUrl(), second);
        QCOMPARE(duplicates[0][1].toUrl(), first);
        QVERIFY(store.keepDuplicate(second));
        QVERIFY(store.rememberDocument(second));
        QTest::qWait(500);
        QCOMPARE(duplicates.size(), 1); // "Keep both" stops asking for this file version.
        QVERIFY(store.useExistingCopy(second, first));
        QCOMPARE(store.recentDocuments().size(), 1);
        QCOMPARE(store.recentDocuments()[0].toMap()["url"].toUrl(), first);
        QVERIFY(QFileInfo::exists(copy)); // Files are never touched.
    }
    void forYouFindsNewPapersAndAddsThem()
    {
        // The arXiv query for a topic: any of the words, in any of the categories, in the period.
        const auto from = QDateTime(QDate(2026, 1, 1), QTime(6, 0), QTimeZone::utc());
        QCOMPARE(ForYouParse::arxivQuery("lidar odometry, SLAM", "cs.RO cs.CV", from, from.addDays(7)),
            QString("(all:\"lidar odometry\" OR all:SLAM) AND (cat:cs.RO OR cat:cs.CV) AND "
                    "submittedDate:[202601010600 TO 202601080600]"));
        QVERIFY(ForYouParse::arxivQuery("", "", from, from).isEmpty());
        // Stand-ins for arXiv and Semantic Scholar, and the PDF they point to.
        QTemporaryDir directory;
        const auto fixturePdf = directory.filePath("served.pdf");
        writeFixture(fixturePdf, "Served Paper");
        QFile served(fixturePdf);
        QVERIFY(served.open(QIODevice::ReadOnly));
        const auto pdfBytes = served.readAll();
        const auto today = QDate::currentDate().toString(Qt::ISODate);
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        const auto base = QStringLiteral("http://127.0.0.1:%1").arg(server.serverPort());
        QStringList requests;
        connect(&server, &QTcpServer::newConnection, &server, [&] {
            auto *socket = server.nextPendingConnection();
            auto *buffer = new QByteArray;
            connect(socket, &QObject::destroyed, socket, [buffer] { delete buffer; });
            connect(socket, &QTcpSocket::readyRead, socket, [&, socket, buffer] {
                buffer->append(socket->readAll());
                const auto end = buffer->indexOf("\r\n\r\n");
                if (end < 0) return;
                const auto length = QRegularExpression("Content-Length: (\\d+)", QRegularExpression::CaseInsensitiveOption)
                                        .match(QString::fromLatin1(buffer->left(end))).captured(1).toInt();
                if (buffer->size() < end + 4 + length) return;
                const auto head = QString::fromUtf8(buffer->left(end));
                requests.append(QString::fromUtf8(*buffer));
                QByteArray body, type = "application/json";
                if (head.contains("/api/query")) {
                    type = "application/atom+xml";
                    body = QStringLiteral(
                        "<?xml version=\"1.0\"?><feed xmlns=\"http://www.w3.org/2005/Atom\" xmlns:arxiv=\"http://arxiv.org/schemas/atom\">"
                        "<entry><id>http://arxiv.org/abs/2601.00001v2</id><published>%1T10:00:00Z</published>"
                        "<title>Fresh  LiDAR"
                        " Odometry</title><summary>New method.</summary><author><name>Ada Lovelace</name></author><author><name>Alan Turing</name></author>"
                        "<link title=\"pdf\" href=\"%2/pdf/2601.00001v2\" rel=\"related\" type=\"application/pdf\"/><arxiv:doi>10.9/fresh</arxiv:doi></entry>"
                        "<entry><id>http://arxiv.org/abs/2601.00002v1</id><published>%1T09:00:00Z</published><title>Already Kept</title>"
                        "<author><name>Kept Author</name></author></entry></feed>")
                               .arg(today, base)
                               .toUtf8();
                } else if (head.contains("/recommendations/v1/papers/")) {
                    body = QStringLiteral(
                        "{\"recommendedPapers\":[{\"paperId\":\"s1\",\"title\":\"Like Your Collection\",\"authors\":[{\"name\":\"Grace Hopper\"}],\"year\":2026,\"publicationDate\":\"%1\",\"externalIds\":{\"DOI\":\"10.5/like\"},\"openAccessPdf\":{\"url\":\"%2/pdf/like\"}},"
                        "                        {\"paperId\":\"s2\",\"title\":\"Old Classic\",\"year\":2010,\"publicationDate\":\"2010-05-01\",\"externalIds\":{\"DOI\":\"10.5/old\"}},"
                        "                        {\"paperId\":\"s3\",\"title\":\"Fresh LiDAR Odometry\",\"publicationDate\":\"%1\",\"externalIds\":{\"ArXiv\":\"2601.00001\"}}]}")
                               .arg(today, base)
                               .toUtf8();
                } else if (head.contains("/pdf/")) {
                    type = "application/pdf";
                    body = pdfBytes;
                }
                socket->write("HTTP/1.1 200 OK\r\nContent-Type: " + type + "\r\nConnection: close\r\nContent-Length: "
                    + QByteArray::number(body.size()) + "\r\n\r\n" + body);
                socket->disconnectFromHost();
            });
        });
        ResearchStore store(directory.filePath("data"));
        QString error;
        QVERIFY2(store.initialize(&error), qPrintable(error));
        auto *forYou = qobject_cast<ForYou *>(store.forYou());
        QVERIFY(forYou);
        QVERIFY(!forYou->configured());
        store.setSetting("forYou.arxivBaseUrl", base + "/api");
        store.setSetting("forYou.recommendBaseUrl", base + "/recommendations/v1");
        store.setSetting("forYou.delayMs", "10");
        store.setSetting("pdfNames.parts", "author,year,title,-arxiv");
        // A paper already kept, and a followed collection with one paper Semantic Scholar knows.
        const auto kept = QUrl::fromLocalFile(directory.filePath("kept.pdf"));
        writeFixture(kept.toLocalFile(), "Already Kept");
        QVERIFY(store.rememberDocument(kept));
        QVERIFY(store.updateDocumentDetails(kept, {{"title", "Already Kept"}, {"arxiv", "2601.00002v1"}}));
        const auto topic = store.createCollection("Odometry");
        QVERIFY(store.setDocumentCollection(kept, topic, true));
        QCOMPARE(forYou->usablePapers(topic), 1);
        QVERIFY(forYou->saveTopics({QVariantMap{{"words", "lidar odometry, SLAM"}, {"categories", "cs.RO"}}}));
        forYou->follow(topic, true);
        QVERIFY(forYou->configured());
        QVERIFY(forYou->following(topic));
        forYou->refresh();
        QTRY_VERIFY_WITH_TIMEOUT(!forYou->checking(), 10000);
        QVERIFY2(forYou->problem().isEmpty(), qPrintable(forYou->problem()));
        QVERIFY(requests.join('\n').contains("search_query=%28all%3A%22lidar+odometry%22+OR+all%3ASLAM%29+AND+cat%3Acs.RO"));
        QVERIFY(requests.join('\n').contains("\"positivePaperIds\":[\"ArXiv:2601.00002\"]"));
        // New papers only: not the kept one, not the old one, and the same paper once.
        auto items = forYou->items();
        QCOMPARE(items.size(), 2);
        QStringList ids;
        for (const auto &value : items) ids << value.toMap()["id"].toString();
        QVERIFY(ids.contains("arxiv:2601.00001"));
        QVERIFY(ids.contains("doi:10.5/like"));
        const auto fresh = forYou->items()[ids.indexOf("arxiv:2601.00001")].toMap();
        QCOMPARE(fresh["title"].toString(), QString("Fresh LiDAR Odometry"));
        QCOMPARE(fresh["authors"].toString(), QString("Ada Lovelace, Alan Turing"));
        QCOMPARE(fresh["sourceName"].toString(), QString("lidar odometry, SLAM"));
        QVERIFY(forYou->lastChecked().isValid());
        // Dismissed papers stay away, even when found again.
        forYou->dismiss({"doi:10.5/like"});
        QCOMPARE(forYou->items().size(), 1);
        forYou->refresh();
        QTRY_VERIFY_WITH_TIMEOUT(!forYou->checking(), 10000);
        QCOMPARE(forYou->items().size(), 1);
        // Preview: the PDF comes into a cache, not the Library; Add then uses it without asking again.
        QSignalSpy previews(forYou, &ForYou::previewReady);
        forYou->preview("arxiv:2601.00001");
        QTRY_COMPARE_WITH_TIMEOUT(previews.size(), 1, 10000);
        const auto previewFile = previews[0][1].toUrl().toLocalFile();
        QVERIFY(QFileInfo(previewFile).size() > 0);
        QVERIFY(!store.hasPaper("2601.00001", ""));
        const auto asked = requests.join('\n').count("/pdf/2601.00001");
        // Add: the PDF comes into the Library, named and described from arXiv.
        forYou->add({"arxiv:2601.00001"});
        QTRY_VERIFY_WITH_TIMEOUT(forYou->adding().isEmpty(), 10000);
        QCOMPARE(forYou->items().size(), 0);
        QVERIFY(store.hasPaper("2601.00001v2", ""));
        QCOMPARE(requests.join('\n').count("/pdf/2601.00001"), asked);
        QVERIFY(!QFileInfo::exists(previewFile));
        const auto added
            = store.paperWithFile(QUrl::fromLocalFile(store.papersFolder() + "/Lovelace et al. - "
                                      + QString::number(QDate::currentDate().year()) + " - Fresh LiDAR Odometry.pdf"),
                {});
        QVERIFY(!added.isEmpty());
        QCOMPARE(store.documentDetails(added)["arxiv"].toString(), QString("2601.00001"));
        QCOMPARE(store.documentDetails(added)["doi"].toString(), QString("10.9/fresh"));
        // Kept across restarts.
        {
            ResearchStore again(directory.filePath("data"));
            QVERIFY2(again.initialize(&error), qPrintable(error));
            auto *later = qobject_cast<ForYou *>(again.forYou());
            QVERIFY(later->lastChecked().isValid());
            QCOMPARE(later->items().size(), 0);
        }
    }
    void forYouPapersWithoutAFreePdf()
    {
        QVERIFY(ForYouParse::isPdfAddress("https://arxiv.org/pdf/2601.00001"));
        QVERIFY(!ForYouParse::isPdfAddress("https://doi.org/10.1109/x"));
        QVERIFY(!ForYouParse::isPdfAddress(""));
        // A Semantic Scholar "open PDF" that is only a DOI link is no PDF; an arXiv ID still gives one.
        const auto parsed = ForYouParse::recommendations(
            "{\"recommendedPapers\":[{\"paperId\":\"a\",\"title\":\"Journal Only\",\"externalIds\":{\"DOI\":\"10.1/j\"},"
            "\"openAccessPdf\":{\"url\":\"https://doi.org/10.1/j\"}},{\"paperId\":\"b\",\"title\":\"Also On arXiv\","
            "\"externalIds\":{\"ArXiv\":\"2601.00009\"},\"openAccessPdf\":{\"url\":\"\"}}]}");
        QCOMPARE(parsed.size(), 2);
        QCOMPARE(parsed[0].toMap()["pdf"].toString(), QString());
        QCOMPARE(parsed[1].toMap()["pdf"].toString(), QString("https://arxiv.org/pdf/2601.00009"));
        // A stand-in Semantic Scholar recommending one journal paper.
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        connect(&server, &QTcpServer::newConnection, &server, [&] {
            auto *socket = server.nextPendingConnection();
            connect(socket, &QTcpSocket::readyRead, socket, [socket] {
                if (!socket->readAll().contains("\r\n\r\n")) return;
                const QByteArray body = QStringLiteral(
                    "{\"recommendedPapers\":[{\"paperId\":\"j1\",\"title\":\"Journal Only\",\"publicationDate\":\"%1\","
                    "\"externalIds\":{\"DOI\":\"10.1/j\"},\"openAccessPdf\":{\"url\":\"https://doi.org/10.1/j\"}}]}")
                                            .arg(QDate::currentDate().toString(Qt::ISODate))
                                            .toUtf8();
                socket->write("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nConnection: close\r\nContent-Length: "
                    + QByteArray::number(body.size()) + "\r\n\r\n" + body);
                socket->disconnectFromHost();
            });
        });
        QTemporaryDir directory;
        ResearchStore store(directory.filePath("data"));
        QString error;
        QVERIFY2(store.initialize(&error), qPrintable(error));
        store.setSetting("forYou.recommendBaseUrl", QStringLiteral("http://127.0.0.1:%1").arg(server.serverPort()));
        store.setSetting("forYou.delayMs", "10");
        const auto seed = QUrl::fromLocalFile(directory.filePath("seed.pdf"));
        writeFixture(seed.toLocalFile(), "Seed Paper");
        QVERIFY(store.rememberDocument(seed));
        QVERIFY(store.updateDocumentDetails(seed, {{"title", "Seed Paper"}, {"arxiv", "2501.00001"}}));
        const auto topic = store.createCollection("Journals");
        QVERIFY(store.setDocumentCollection(seed, topic, true));
        auto *forYou = qobject_cast<ForYou *>(store.forYou());
        forYou->follow(topic, true);
        forYou->refresh();
        QTRY_VERIFY_WITH_TIMEOUT(!forYou->checking(), 10000);
        QCOMPARE(forYou->items().size(), 1);
        QVERIFY(!forYou->items()[0].toMap()["hasPdf"].toBool());
        // Added with others, it is left (its page would open a tab of its own); alone, its page opens.
        QSignalSpy pages(forYou, &ForYou::webRequested);
        forYou->add({"doi:10.1/j", "doi:10.1/missing"});
        QCOMPARE(pages.size(), 0);
        QVERIFY(forYou->adding().isEmpty());
        forYou->add({"doi:10.1/j"});
        QTRY_COMPARE_WITH_TIMEOUT(pages.size(), 1, 5000);
        QCOMPARE(forYou->items().size(), 1);
        // A PDF of it that reaches the Library some other way (downloaded from that page) takes it off the list.
        const auto got = QUrl::fromLocalFile(directory.filePath("got.pdf"));
        writeFixture(got.toLocalFile(), "Journal Only");
        QCOMPARE(store.addDocuments({got}), 1);
        QVERIFY(store.updateDocumentDetails(got, {{"title", "What The PDF Says"}, {"doi", "10.1/J"}}));
        QTRY_COMPARE_WITH_TIMEOUT(forYou->items().size(), 0, 10000);
        // Its page was opened for it, so it gets Add's details and collection, and stays unread.
        const auto arrived = store.paperUrlFor("", "10.1/j");
        QCOMPARE(store.documentDetails(arrived)["title"].toString(), QString("Journal Only"));
        QCOMPARE(store.documentDetails(arrived)["readingState"].toString(), QString("unread"));
        QCOMPARE(store.libraryDocuments({{"collection", topic}}).size(), 2);
    }
    void forYouAddGoesThroughTheBrowserWhenTheDownloadFails()
    {
        // arXiv answers the query; its "PDF" address answers with a web page instead.
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        const auto base = QStringLiteral("http://127.0.0.1:%1").arg(server.serverPort());
        const auto today = QDate::currentDate().toString(Qt::ISODate);
        connect(&server, &QTcpServer::newConnection, &server, [&] {
            auto *socket = server.nextPendingConnection();
            connect(socket, &QTcpSocket::readyRead, socket, [&, socket] {
                const auto head = QString::fromUtf8(socket->readAll()).section("\r\n", 0, 0);
                const QByteArray body = head.contains("/api/query")
                    ? QStringLiteral("<?xml version=\"1.0\"?><feed xmlns=\"http://www.w3.org/2005/Atom\"><entry><id>"
                                     "http://arxiv.org/abs/2609.07777v1</id><published>%1T08:00:00Z</published><title>"
                                     "Behind A Wall</title><author><name>Ada Lovelace</name></author><link title=\"pdf\" "
                                     "href=\"%2/pdf/wall\"/></entry></feed>")
                          .arg(today, base)
                          .toUtf8()
                    : QByteArray("<html><body>Please verify you are human.</body></html>");
                socket->write("HTTP/1.1 200 OK\r\nContent-Type: text/html\r\nConnection: close\r\nContent-Length: "
                    + QByteArray::number(body.size()) + "\r\n\r\n" + body);
                socket->disconnectFromHost();
            });
        });
        QTemporaryDir directory;
        ResearchStore store(directory.filePath("data"));
        QString error;
        QVERIFY2(store.initialize(&error), qPrintable(error));
        store.setSetting("forYou.arxivBaseUrl", base + "/api");
        store.setSetting("forYou.delayMs", "10");
        auto *forYou = qobject_cast<ForYou *>(store.forYou());
        QVERIFY(forYou->saveTopics({QVariantMap{{"words", "walls"}}}));
        forYou->refresh();
        QTRY_VERIFY_WITH_TIMEOUT(!forYou->checking(), 10000);
        QCOMPARE(forYou->items().size(), 1);
        // Add: the download is not a PDF, so the PDF's address opens in the browser instead.
        QSignalSpy pages(forYou, &ForYou::webRequested);
        forYou->add({"arxiv:2609.07777"});
        QTRY_COMPARE_WITH_TIMEOUT(pages.size(), 1, 10000);
        QCOMPARE(pages[0][0].toUrl().toString(), base + "/pdf/wall");
        QCOMPARE(forYou->items().size(), 1);
        // The browser's download reaches the Library: it gets Add's details and leaves the list.
        const auto got = QUrl::fromLocalFile(directory.filePath("wall.pdf"));
        writeFixture(got.toLocalFile(), "Some Title The PDF Shows");
        QVERIFY(store.rememberDocument(got));
        QVERIFY(store.updateDocumentDetails(got, {{"title", "Some Title The PDF Shows"}, {"arxiv", "2609.07777v1"}}));
        QTRY_COMPARE_WITH_TIMEOUT(forYou->items().size(), 0, 10000);
        QCOMPARE(store.documentDetails(got)["title"].toString(), QString("Behind A Wall"));
        QCOMPARE(store.documentDetails(got)["authors"].toString(), QString("Ada Lovelace"));
    }
    void forYouSyncsBetweenComputers()
    {
        // Topics, followed collections and people, the papers found with the AI's reasons and what became of
        // them, and when it last looked, live in the library (schemas 18 and 19), so another computer gets
        // them: nothing is looked for or sent to the AI twice, and what is dismissed on one goes on the other.
        QTemporaryDir directory;
        const auto drive = directory.filePath("Drive");
        QVERIFY(QDir().mkpath(drive));
        QString error;
        ResearchStore mac(directory.filePath("mac"));
        QVERIFY2(mac.initialize(&error), qPrintable(error));
        {
            WorkerConnection db(mac.dataDirectory() + "/owelk.sqlite3", true);
            QSqlQuery version(db.db);
            QVERIFY(version.exec("PRAGMA user_version") && version.next());
            QCOMPARE(version.value(0).toInt(), 24);
        }
        auto *forYou = qobject_cast<ForYou *>(mac.forYou());
        const auto odometry = mac.createCollection("Odometry");
        QVERIFY(forYou->saveTopics({QVariantMap{{"words", "SLAM"}, {"categories", "cs.RO"}}}));
        forYou->follow(odometry, true);
        forYou->followPerson({{"id", "1741101"}, {"name", "Ada Lovelace"}, {"detail", "Analytical Engines"}}, true);
        forYou->followEntity(
            {{"id", "I123"}, {"kind", "institution"}, {"name", "Institute"}, {"homepage", "https://example.org"}},
            true);
        {
            // A paper found earlier, already explained by the AI.
            WorkerConnection db(mac.dataDirectory() + "/owelk.sqlite3", false);
            QSqlQuery found(db.db);
            QVERIFY(found.exec("INSERT INTO foryou_items(id,state,paper,found_at,score,why) VALUES('arxiv:2601.00001',"
                               "'new','{\"title\":\"Kept Paper\",\"date\":\"2026-01-02\"}','2026-10-01T00:00:00Z',88,"
                               "'On SLAM.')"));
            QVERIFY(found.exec("INSERT INTO foryou_meta(key,value) VALUES('checkedAt','2026-10-01T00:00:00Z')"));
        }
        forYou->reload();
        mac.setSetting("forYou.keepDays", "0");
        QCOMPARE(forYou->items().size(), 1);
        QCOMPARE(forYou->items()[0].toMap()["why"].toString(), QString("On SLAM."));
        QCOMPARE(forYou->items()[0].toMap()["score"].toInt(), 88);
        // Kept for the days chosen: a paper found long ago leaves the list (it is not deleted).
        mac.setSetting("forYou.keepDays", "7");
        QCOMPARE(forYou->items().size(), 0);
        mac.setSetting("forYou.keepDays", "0");
        QCOMPARE(mac.librarySync()->setFolder(QUrl::fromLocalFile(drive)), QString());
        QVERIFY(mac.librarySync()->syncBlocking().error.isEmpty());
        ResearchStore laptop(directory.filePath("laptop"));
        QVERIFY2(laptop.initialize(&error), qPrintable(error));
        laptop.setSetting("forYou.keepDays", "0");
        QCOMPARE(laptop.librarySync()->setFolder(QUrl::fromLocalFile(drive)), QString());
        QVERIFY(laptop.librarySync()->syncBlocking().error.isEmpty());
        auto *other = qobject_cast<ForYou *>(laptop.forYou());
        QCOMPARE(other->topics().size(), 1);
        QCOMPARE(other->topics()[0].toMap()["words"].toString(), QString("SLAM"));
        QVERIFY(other->following(odometry));
        QVERIFY(other->followingPerson("1741101"));
        QCOMPARE(other->people()[0].toMap()["name"].toString(), QString("Ada Lovelace"));
        QVERIFY(other->followingEntity("I123"));
        QCOMPARE(other->entities()[0].toMap()["homepage"].toString(), QString("https://example.org"));
        other->followEntity(other->entities()[0].toMap(), false);
        QCOMPARE(other->items().size(), 1);
        QCOMPARE(other->items()[0].toMap()["why"].toString(), QString("On SLAM."));
        QCOMPARE(other->lastChecked(), forYou->lastChecked());
        other->dismiss({"arxiv:2601.00001"});
        QVERIFY(laptop.librarySync()->syncBlocking().error.isEmpty());
        QVERIFY(mac.librarySync()->syncBlocking().error.isEmpty());
        QCOMPARE(forYou->items().size(), 0);
        QVERIFY(!forYou->followingEntity("I123"));
    }
    void forYouFollowsPeople()
    {
        // The parts: an author search, an author's paper dates, a batch of papers.
        const auto people = ForYouParse::people(
            R"({"total":2,"data":[{"authorId":"1","name":"Ada  Lovelace","affiliations":["Analytical Engines"],"paperCount":42,"hIndex":7},{"authorId":"2","name":"Ada Lovelace","paperCount":1}]})");
        QCOMPARE(people.size(), 2);
        QCOMPARE(people[0].toMap()["name"].toString(), QString("Ada Lovelace"));
        QCOMPARE(people[0].toMap()["detail"].toString(), QString("Analytical Engines · 42 papers · h-index 7"));
        QCOMPARE(people[1].toMap()["detail"].toString(), QString("1 paper"));
        const auto today = QDate::currentDate();
        const auto dates = QStringLiteral(R"({"data":[{"paperId":"old","publicationDate":"2001-01-01"},{"paperId":"a","publicationDate":"%1"},{"paperId":"undated","year":%3},{"paperId":"b","publicationDate":"%2"}]})")
                               .arg(today.addDays(-2).toString(Qt::ISODate), today.toString(Qt::ISODate))
                               .arg(today.year())
                               .toUtf8();
        QCOMPARE(ForYouParse::recentPaperIds(dates, today.addDays(-7), 10), QStringList({"b", "a"}));
        QCOMPARE(ForYouParse::recentPaperIds(dates, today.addDays(-7), 1), QStringList({"b"}));
        QCOMPARE(ForYouParse::paperBatch(R"([{"paperId":"b","title":"New Engine","externalIds":{"DOI":"10.1/b"}},null])").size(), 1);
        // A stand-in Semantic Scholar: one person, two papers this week and an old one.
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        QStringList requests;
        connect(&server, &QTcpServer::newConnection, &server, [&] {
            auto *socket = server.nextPendingConnection();
            auto *buffer = new QByteArray;
            connect(socket, &QObject::destroyed, [buffer] { delete buffer; });
            connect(socket, &QTcpSocket::readyRead, socket, [&, socket, buffer] {
                buffer->append(socket->readAll());
                const auto end = buffer->indexOf("\r\n\r\n");
                if (end < 0) return;
                const auto length = QRegularExpression("Content-Length: (\\d+)", QRegularExpression::CaseInsensitiveOption)
                                        .match(QString::fromLatin1(buffer->left(end)))
                                        .captured(1)
                                        .toInt();
                if (buffer->size() < end + 4 + length) return;
                const auto head = QString::fromUtf8(buffer->left(end)).section("\r\n", 0, 0);
                requests << QString::fromUtf8(*buffer);
                QByteArray body;
                if (head.contains("/author/search"))
                    body = R"({"total":1,"data":[{"authorId":"77","name":"Grace Hopper","affiliations":["Navy"],"paperCount":12}]})";
                else if (head.contains("/author/77/papers"))
                    body = QStringLiteral(R"({"data":[{"paperId":"p1","publicationDate":"%1"},{"paperId":"p2","publicationDate":"%2"},{"paperId":"p0","publicationDate":"1952-05-01"}]})")
                               .arg(today.toString(Qt::ISODate), today.addDays(-1).toString(Qt::ISODate))
                               .toUtf8();
                else if (head.contains("/paper/batch"))
                    body = QStringLiteral(R"([{"paperId":"p1","title":"Compilers Today","authors":[{"name":"Grace Hopper"}],"publicationDate":"%1","externalIds":{"ArXiv":"2610.00077"}},{"paperId":"p2","title":"Bugs Found","authors":[{"name":"Grace Hopper"}],"publicationDate":"%2","externalIds":{"DOI":"10.7/bugs"}}])")
                               .arg(today.toString(Qt::ISODate), today.addDays(-1).toString(Qt::ISODate))
                               .toUtf8();
                socket->write("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nConnection: close\r\nContent-Length: "
                    + QByteArray::number(body.size()) + "\r\n\r\n" + body);
                socket->disconnectFromHost();
            });
        });
        QTemporaryDir directory;
        ResearchStore store(directory.filePath("data"));
        QString error;
        QVERIFY2(store.initialize(&error), qPrintable(error));
        store.setSetting("forYou.graphBaseUrl", QStringLiteral("http://127.0.0.1:%1/graph/v1").arg(server.serverPort()));
        store.setSetting("forYou.delayMs", "10");
        auto *forYou = qobject_cast<ForYou *>(store.forYou());
        QVERIFY(!forYou->configured());
        // Found by name (only the name goes out), then followed.
        QSignalSpy found(forYou, &ForYou::peopleFound);
        forYou->findPeople("Grace-Hopper");
        QTRY_COMPARE_WITH_TIMEOUT(found.size(), 1, 10000);
        QVERIFY(requests.last().contains("query=Grace%20Hopper") || requests.last().contains("query=Grace+Hopper"));
        const auto results = found[0][1].toList();
        QCOMPARE(results.size(), 1);
        QCOMPARE(results[0].toMap()["detail"].toString(), QString("Navy · 12 papers"));
        QVERIFY(requests[0].contains("homepage"));
        QSignalSpy profile(forYou, &ForYou::personDetailsFound);
        forYou->personDetails("77");
        QTRY_COMPARE(profile.size(), 1);
        QCOMPARE(requests.size(), 1); // Search results already contain the identity details.
        QVERIFY(profile[0][1].toMap()["profileLoaded"].toBool());
        forYou->followPerson(results[0].toMap(), true);
        QVERIFY(forYou->followingPerson("77"));
        QVERIFY(forYou->configured());
        // A check brings their papers of the period, under their name.
        forYou->refresh();
        QTRY_VERIFY_WITH_TIMEOUT(!forYou->checking(), 10000);
        QVERIFY2(forYou->problem().isEmpty(), qPrintable(forYou->problem()));
        QVERIFY(requests.join('\n').contains("\"ids\":[\"p1\",\"p2\"]"));
        QCOMPARE(forYou->items().size(), 2);
        for (const auto &value : forYou->items()) {
            QCOMPARE(value.toMap()["source"].toString(), QString("person:77"));
            QCOMPARE(value.toMap()["sourceName"].toString(), QString("Grace Hopper"));
        }
        // No longer followed: nothing more is looked for.
        forYou->followPerson({{"id", "77"}}, false);
        QVERIFY(!forYou->followingPerson("77"));
        QVERIFY(!forYou->configured());
    }
    void forYouPersonLinksAndLazyDetails()
    {
        const auto parsed = ForYouParse::person(QJsonDocument(
            QJsonObject{{"authorId", "77"}, {"name", "Grace Hopper"},
                {"affiliations", QJsonArray{"Navy", "  Computing  "}}, {"homepage", "https://example.org/hopper"}})
                .toJson());
        QCOMPARE(parsed["affiliation"].toString(), QString("Navy, Computing"));
        QCOMPARE(parsed["homepage"].toString(), QString("https://example.org/hopper"));
        QVERIFY(parsed["profileLoaded"].toBool());
        for (const auto &address : {"", "file:///tmp/paper", "javascript:alert(1)", "example.org/hopper",
                 "https://user:password@example.org"}) {
            const auto json
                = QJsonDocument(QJsonObject{{"authorId", "77"}, {"name", "Grace Hopper"}, {"homepage", address}})
                      .toJson();
            QVERIFY(ForYouParse::person(json)["homepage"].toString().isEmpty());
        }
        QVERIFY(ForYouParse::person("invalid").isEmpty());
        QVERIFY(ForYouParse::person(R"({"error":"not found"})").isEmpty());

        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        QStringList requests;
        int retryCount = 0;
        connect(&server, &QTcpServer::newConnection, &server, [&] {
            auto *socket = server.nextPendingConnection();
            connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
            auto buffer = std::make_shared<QByteArray>();
            connect(socket, &QTcpSocket::readyRead, socket, [&, socket, buffer] {
                buffer->append(socket->readAll());
                if (!buffer->contains("\r\n\r\n")) return;
                const auto head = QString::fromUtf8(*buffer).section("\r\n", 0, 0);
                requests << head;
                QByteArray status = "200 OK";
                QByteArray body
                    = R"({"authorId":"77","name":"Grace Hopper","affiliations":["Navy"],"homepage":"https://example.org/hopper"})";
                if (head.contains("/author/88")) {
                    if (++retryCount == 1) {
                        status = "429 Too Many Requests";
                        body = "{}";
                    } else
                        body = R"({"authorId":"88","name":"Grace Hopper","homepage":null})";
                }
                // /99 deliberately returns someone else's identity. It must never populate /99's row.
                socket->write("HTTP/1.1 " + status
                    + "\r\nContent-Type: application/json\r\nConnection: close\r\nContent-Length: "
                    + QByteArray::number(body.size()) + "\r\n\r\n" + body);
                socket->disconnectFromHost();
            });
        });
        QTemporaryDir directory;
        ResearchStore store(directory.filePath("data"));
        QString error;
        QVERIFY2(store.initialize(&error), qPrintable(error));
        store.setSetting(
            "forYou.graphBaseUrl", QStringLiteral("http://127.0.0.1:%1/graph/v1").arg(server.serverPort()));
        auto *forYou = qobject_cast<ForYou *>(store.forYou());
        forYou->followPerson({{"id", "77"}, {"name", "Grace Hopper"}}, true);
        QCOMPARE(requests.size(), 0); // Merely listing existing follows does not request profiles.
        QCOMPARE(forYou->people().size(), 1);
        QSignalSpy details(forYou, &ForYou::personDetailsFound);
        forYou->personDetails("77");
        forYou->personDetails("77"); // Coalesce repeated expansion while the first request is pending.
        QTRY_COMPARE_WITH_TIMEOUT(details.size(), 1, 10000);
        QCOMPARE(requests.size(), 1);
        QVERIFY(requests[0].contains("homepage"));
        QVERIFY(!requests[0].contains("papers."));
        QCOMPARE(details[0][1].toMap()["homepage"].toString(), QString("https://example.org/hopper"));
        forYou->personDetails("77");
        QTRY_COMPARE(details.size(), 2);
        QCOMPARE(requests.size(), 1); // Reopening uses this session's cache.
        forYou->personDetails("88");
        QTRY_COMPARE(details.size(), 3);
        QVERIFY(details[2][1].toMap().isEmpty());
        QVERIFY(details[2][2].toString().contains("busy"));
        forYou->personDetails("88");
        QTRY_COMPARE(details.size(), 4);
        QVERIFY(details[3][2].toString().isEmpty());
        QVERIFY(details[3][1].toMap()["homepage"].toString().isEmpty());
        QCOMPARE(retryCount, 2); // Failures are retryable, not cached.
        forYou->personDetails("99");
        QTRY_COMPARE(details.size(), 5);
        QVERIFY(details[4][1].toMap().isEmpty());
        QVERIFY(!details[4][2].toString().isEmpty());
        QVERIFY(forYou->followingPerson("77"));
    }
    void forYouTopicsTravelAfterAnUpgradeWhileSyncing()
    {
        // Syncing already when For You's tables arrived: rows written before they were tracked travel once.
        QTemporaryDir directory;
        const auto data = directory.filePath("mac"), drive = directory.filePath("Drive");
        QVERIFY(QDir().mkpath(drive));
        QString error;
        {
            ResearchStore fresh(data);
            QVERIFY2(fresh.initialize(&error), qPrintable(error));
            QCOMPARE(fresh.librarySync()->setFolder(QUrl::fromLocalFile(drive)), QString());
            QVERIFY(fresh.librarySync()->syncBlocking().error.isEmpty());
        }
        {
            // As a version before For You left it: no triggers on its tables, and a topic written meanwhile.
            WorkerConnection db(data + "/owelk.sqlite3", false);
            QSqlQuery query(db.db);
            for (const auto &table : {"foryou_topics", "foryou_follows", "foryou_items", "foryou_meta"})
                for (const auto &kind : {"insert", "update", "delete"})
                    QVERIFY(query.exec(QString("DROP TRIGGER IF EXISTS sync_%1_%2").arg(table, kind)));
            QVERIFY(query.exec("INSERT INTO foryou_topics(id,words,categories,enabled,position) VALUES('t9','lidar','',1,0)"));
        }
        ResearchStore mac(data);
        QVERIFY2(mac.initialize(&error), qPrintable(error));
        QVERIFY(mac.librarySync()->syncBlocking().error.isEmpty());
        ResearchStore laptop(directory.filePath("laptop"));
        QVERIFY2(laptop.initialize(&error), qPrintable(error));
        QCOMPARE(laptop.librarySync()->setFolder(QUrl::fromLocalFile(drive)), QString());
        QVERIFY(laptop.librarySync()->syncBlocking().error.isEmpty());
        const auto topics = qobject_cast<ForYou *>(laptop.forYou())->topics();
        QCOMPARE(topics.size(), 1);
        QCOMPARE(topics[0].toMap()["words"].toString(), QString("lidar"));
    }
    void citationStylesMatchWhatDoiOrgWrites()
    {
        // CSL-JSON as doi.org answers it; the expected IEEE and APA lines are doi.org's own (text/x-bibliography).
        const auto csl = [](const char *json) { return QJsonDocument::fromJson(json).object(); };
        const auto journal = csl(R"json({"type":"journal-article","title":"The Structure of Ordinary Water",
            "author":[{"family":"Frank","given":"Henry S."}],"container-title":"Science","volume":"169",
            "issue":"3946","page":"635-641","issued":{"date-parts":[[1970,8,14]]},
            "DOI":"10.1126/science.169.3946.635"})json");
        QCOMPARE(CitationStyle::format(journal, "ieee").text,
            QStringLiteral("H. S. Frank, “The Structure of Ordinary Water,” Science, vol. 169, no. 3946, pp. 635–641, "
                           "Aug. 1970, doi: 10.1126/science.169.3946.635."));
        const auto apa = CitationStyle::format(journal, "apa");
        QCOMPARE(apa.text,
            QStringLiteral("Frank, H. S. (1970). The Structure of Ordinary Water. Science, 169(3946), "
                           "635–641. https://doi.org/10.1126/science.169.3946.635"));
        QVERIFY(apa.html.contains("<i>Science</i>, <i>169</i>(3946)"));
        QVERIFY(CitationStyle::complete(journal));

        const auto proceedings = csl(R"json({"type":"proceedings-article",
            "title":"Deep Residual Learning for Image Recognition",
            "author":[{"family":"He","given":"Kaiming"},{"family":"Zhang","given":"Xiangyu"},
                      {"family":"Ren","given":"Shaoqing"},{"family":"Sun","given":"Jian"}],
            "container-title":"2016 IEEE Conference on Computer Vision and Pattern Recognition (CVPR)",
            "page":"770-778","issued":{"date-parts":[[2016,6]]},"DOI":"10.1109/cvpr.2016.90",
            "publisher":"IEEE"})json");
        QCOMPARE(CitationStyle::format(proceedings, "ieee").text,
            QStringLiteral("K. He, X. Zhang, S. Ren, and J. Sun, “Deep Residual Learning for Image Recognition,” in "
                           "2016 IEEE Conference on Computer Vision and Pattern Recognition (CVPR), 2016, pp. 770–778, "
                           "doi: 10.1109/cvpr.2016.90."));
        QCOMPARE(CitationStyle::format(proceedings, "apa").text,
            QStringLiteral("He, K., Zhang, X., Ren, S., & Sun, J. (2016). Deep Residual Learning for Image Recognition. "
                           "In 2016 IEEE Conference on Computer Vision and Pattern Recognition (CVPR) (pp. 770–778). "
                           "IEEE. https://doi.org/10.1109/cvpr.2016.90"));

        // arXiv's own DOI (DataCite): a preprint, cited by its arXiv ID; more than six authors become "et al." in IEEE.
        const auto preprint = csl(R"json({"type":"article","title":"Attention Is All You Need","publisher":"arXiv",
            "author":[{"family":"Vaswani","given":"Ashish"},{"family":"Shazeer","given":"Noam"},
                      {"family":"Parmar","given":"Niki"},{"family":"Uszkoreit","given":"Jakob"},
                      {"family":"Jones","given":"Llion"},{"family":"Gomez","given":"Aidan N."},
                      {"family":"Kaiser","given":"Lukasz"},{"family":"Polosukhin","given":"Illia"}],
            "issued":{"date-parts":[[2017]]},"DOI":"10.48550/ARXIV.1706.03762"})json");
        QCOMPARE(CitationStyle::format(preprint, "ieee").text,
            QStringLiteral("A. Vaswani et al., “Attention Is All You Need,” 2017, arXiv:1706.03762."));
        const auto preprintApa = CitationStyle::format(preprint, "apa");
        QCOMPARE(preprintApa.text,
            QStringLiteral("Vaswani, A., Shazeer, N., Parmar, N., Uszkoreit, J., Jones, L., Gomez, A. N., Kaiser, L., & "
                           "Polosukhin, I. (2017). Attention Is All You Need. arXiv. "
                           "https://doi.org/10.48550/arXiv.1706.03762"));
        QVERIFY(preprintApa.html.contains("<i>Attention Is All You Need</i>."));
        QVERIFY(CitationStyle::complete(preprint));

        // Only the Library's details: no journal or conference to name, unless it is an arXiv preprint.
        const auto local = CitationStyle::fromDetails({{"title", "GaRLIO: Gravity Enhanced Radar-LiDAR-Inertial Odometry"},
            {"authors", "Chiyun Noh, Wooseong Yang"}, {"year", "2025"}, {"doi", "10.1109/ICRA55743.2025.11128334"}});
        QVERIFY(!CitationStyle::complete(local));
        QCOMPARE(CitationStyle::format(local, "ieee").text,
            QStringLiteral("C. Noh and W. Yang, “GaRLIO: Gravity Enhanced Radar-LiDAR-Inertial Odometry,” 2025, "
                           "doi: 10.1109/ICRA55743.2025.11128334."));
        QCOMPARE(CitationStyle::format(local, "apa").text,
            QStringLiteral("Noh, C., & Yang, W. (2025). GaRLIO: Gravity Enhanced Radar-LiDAR-Inertial Odometry. "
                           "https://doi.org/10.1109/ICRA55743.2025.11128334"));
        const auto arxiv = CitationStyle::fromDetails({{"title", "GauSS-MI: Gaussian Splatting Shannon Mutual"},
            {"authors", "Yuhan Xie and Jia Pan"}, {"year", "2025"}, {"arxiv", "2504.21067v2"}});
        QVERIFY(CitationStyle::complete(arxiv));
        QCOMPARE(CitationStyle::format(arxiv, "ieee").text,
            QStringLiteral("Y. Xie and J. Pan, “GauSS-MI: Gaussian Splatting Shannon Mutual,” 2025, arXiv:2504.21067."));

        // Lists: IEEE numbered as chosen, APA by author.
        const QList<CitationStyle::Entry> two{
            CitationStyle::format(proceedings, "ieee"), CitationStyle::format(journal, "ieee")};
        const auto numbered = CitationStyle::list(two, "ieee").text.split('\n');
        QVERIFY(numbered[0].startsWith("[1] K. He") && numbered[1].startsWith("[2] H. S. Frank"));
        const auto sorted = CitationStyle::list(
            {CitationStyle::format(proceedings, "apa"), CitationStyle::format(journal, "apa")}, "apa");
        QVERIFY(sorted.text.startsWith("Frank, H. S.") && sorted.html.startsWith("<p>Frank"));
    }
    void citationsAreCopiedWithDetailsFromDoiOrg()
    {
        // A local stand-in for doi.org: one DOI it knows, any other unknown.
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        QStringList asked;
        bool accepted = true;
        connect(&server, &QTcpServer::newConnection, &server, [&] {
            auto *socket = server.nextPendingConnection();
            connect(socket, &QTcpSocket::readyRead, socket, [&, socket] {
                const auto request = QString::fromUtf8(socket->readAll());
                const auto head = request.section("\r\n", 0, 0);
                asked << head;
                accepted = accepted
                    && request.contains("Accept: application/vnd.citationstyles.csl+json", Qt::CaseInsensitive);
                QByteArray body, status = "200 OK";
                if (head.contains("/10.1109/cvpr.2016.90"))
                    body = R"json({"type":"proceedings-article","title":"Deep Residual Learning for Image Recognition",
                        "author":[{"family":"He","given":"Kaiming"}],"container-title":"CVPR",
                        "issued":{"date-parts":[[2016]]},"DOI":"10.1109/cvpr.2016.90"})json";
                else
                    status = "404 Not Found";
                socket->write("HTTP/1.1 " + status + "\r\nContent-Type: application/json\r\nConnection: close\r\n"
                    + "Content-Length: " + QByteArray::number(body.size()) + "\r\n\r\n" + body);
                socket->disconnectFromHost();
            });
        });
        QTemporaryDir directory;
        ResearchStore store(directory.filePath("data"));
        QString error;
        QVERIFY2(store.initialize(&error), qPrintable(error));
        store.setSetting("citations.doiUrl", QStringLiteral("http://127.0.0.1:%1").arg(server.serverPort()));
        const auto known = QUrl::fromLocalFile(directory.filePath("known.pdf")),
                   unknown = QUrl::fromLocalFile(directory.filePath("unknown.pdf"));
        writeFixture(known.toLocalFile(), "Residual Paper");
        writeFixture(unknown.toLocalFile(), "Other Paper");
        QVERIFY(store.rememberDocument(known));
        QVERIFY(store.rememberDocument(unknown));
        // Typed in Paper Details, so reading the PDF later does not replace them.
        QTRY_COMPARE_WITH_TIMEOUT(store.paperTitle(known), QString("Residual Paper"), 10000);
        QTRY_COMPARE_WITH_TIMEOUT(store.paperTitle(unknown), QString("Other Paper"), 10000);
        QVERIFY(store.updateDocumentDetails(known, {{"title", "Residual Paper"}, {"doi", "10.1109/cvpr.2016.90"}}));
        QVERIFY(store.updateDocumentDetails(
            unknown, {{"title", "Other Paper"}, {"authors", "Ann Lee"}, {"doi", "10.9999/missing"}}));
        QSignalSpy copied(&store, &ResearchStore::citationsCopied);
        store.copyCitations({known.toString(), unknown.toString()}, "ieee");
        QTRY_COMPARE_WITH_TIMEOUT(copied.size(), 1, 10000);
        QVERIFY(accepted);
        const auto lines = copied[0][0].toString().split('\n');
        QCOMPARE(lines.size(), 2);
        QCOMPARE(lines[0], QStringLiteral("[1] K. He, “Deep Residual Learning for Image Recognition,” in CVPR, 2016, "
                                          "doi: 10.1109/cvpr.2016.90."));
        QVERIFY(lines[1].startsWith("[2] A. Lee, “") && lines[1].endsWith("doi: 10.9999/missing."));
        QCOMPARE(copied[0][1].toInt(), 1); // The unknown one: without journal or conference.
        QCOMPARE(asked.size(), 2);
        // Kept: the known paper is not asked for again.
        store.copyCitations({known.toString()}, "apa");
        QTRY_COMPARE_WITH_TIMEOUT(copied.size(), 2, 10000);
        QCOMPARE(asked.size(), 2);
        QCOMPARE(copied[1][0].toString(),
            QStringLiteral("He, K. (2016). Deep Residual Learning for Image Recognition. In CVPR. "
                           "https://doi.org/10.1109/cvpr.2016.90"));
        QCOMPARE(copied[1][1].toInt(), 0);
        // No title in the Library: the name the paper is shown by.
        QVERIFY(store.updateDocumentDetails(unknown, {{"title", ""}, {"authors", "Ann Lee"}}));
        store.copyCitations({unknown.toString()}, "ieee");
        QTRY_COMPARE_WITH_TIMEOUT(copied.size(), 3, 10000);
        QCOMPARE(copied[2][0].toString(), "A. Lee, “" + store.displayName(unknown) + ".”");
    }
    void citationsComeFromSemanticScholarAndMatchTheLibrary()
    {
        // A local stand-in for Semantic Scholar: answers by path and records what was asked.
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        QStringList requests;
        connect(&server, &QTcpServer::newConnection, &server, [&] {
            auto *socket = server.nextPendingConnection();
            connect(socket, &QTcpSocket::readyRead, socket, [&, socket] {
                const auto head = QString::fromUtf8(socket->readAll()).section("\r\n", 0, 0);
                requests.append(head);
                QByteArray body, status = "200 OK";
                if (head.contains("/search/match"))
                    body = R"({"data":[{"paperId":"m1","title":"Untitled match"}]})";
                else if (head.contains("missing"))
                    status = "404 Not Found";
                else if (head.contains("/references"))
                    body
                        = R"({"data":[{"citedPaper":{"paperId":"r1","title":"Known Cited Paper","year":2019,"authors":[{"name":"Ann Lee"},{"name":"Bo Kim"}],"externalIds":{},"citationCount":5}},
                                      {"citedPaper":{"paperId":"r2","title":"Other Paper","externalIds":{"ArXiv":"2001.00001"}}},
                                      {"citedPaper":{"paperId":null,"title":null}}]})";
                else if (head.contains("/citations"))
                    body = R"({"data":[{"citingPaper":{"paperId":"c1","title":"Low","citationCount":1}},
                                      {"citingPaper":{"paperId":"c2","title":"High","citationCount":50,"externalIds":{"DOI":"10.2/x"}}}]})";
                socket->write("HTTP/1.1 " + status
                    + "\r\nContent-Type: application/json\r\nConnection: close\r\nContent-Length: "
                    + QByteArray::number(body.size()) + "\r\n\r\n" + body);
                socket->disconnectFromHost();
            });
        });
        QTemporaryDir directory;
        ResearchStore store(directory.filePath("data"));
        QString error;
        QVERIFY2(store.initialize(&error), qPrintable(error));
        store.setSetting("citations.baseUrl", QStringLiteral("http://127.0.0.1:%1/graph/v1").arg(server.serverPort()));
        const auto paper = QUrl::fromLocalFile(directory.filePath("paper.pdf")),
                   cited = QUrl::fromLocalFile(directory.filePath("cited.pdf"));
        writeFixture(paper.toLocalFile(), "Citing Paper");
        writeFixture(cited.toLocalFile(), "Known Cited Paper");
        QVERIFY(store.rememberDocument(paper));
        QVERIFY(store.rememberDocument(cited));
        QVERIFY(store.updateDocumentDetails(paper, {{"title", "Citing Paper"}, {"doi", "10.1/abc"}}));
        QVERIFY(store.updateDocumentDetails(cited, {{"title", "Known Cited Paper"}}));
        QSignalSpy loaded(&store, &ResearchStore::citationsLoaded);
        const auto load = [&](const QUrl &source, bool refresh) {
            const int request = store.loadCitations(source, refresh);
            for (int i = 0; i < 100; ++i) {
                for (const auto &call : loaded)
                    if (call[0].toInt() == request) return call[2].toMap();
                loaded.wait(100);
            }
            return QVariantMap{{"error", "timeout"}};
        };
        auto result = load(paper, false);
        QVERIFY2(result["error"].toString().isEmpty(), qPrintable(result["error"].toString()));
        QVERIFY(requests.join(' ').contains("/graph/v1/paper/DOI:10.1/abc/references?"));
        const auto references = result["references"].toList();
        QCOMPARE(references.size(), 2); // Rows without a title are dropped.
        auto first = references[0].toMap();
        QCOMPARE(first["authors"].toString(), QString("Ann Lee et al."));
        QCOMPARE(first["year"].toString(), QString("2019"));
        QCOMPARE(first["inLibrary"].toUrl(), cited); // Same title as a Library paper.
        QCOMPARE(first["url"].toString(), QString("https://www.semanticscholar.org/paper/r1"));
        QCOMPARE(references[1].toMap()["url"].toString(), QString("https://arxiv.org/abs/2001.00001"));
        // Most cited first.
        const auto citedBy = result["citedBy"].toList();
        QCOMPARE(citedBy[0].toMap()["title"].toString(), QString("High"));
        QCOMPARE(citedBy[0].toMap()["url"].toString(), QString("https://doi.org/10.2/x"));
        // Asked again: from the cache, without the network; Refresh asks again.
        const auto asked = requests.size();
        result = load(paper, false);
        QVERIFY(result["cached"].toBool());
        QCOMPARE(requests.size(), asked);
        QCOMPARE(result["references"].toList()[0].toMap()["inLibrary"].toUrl(), cited);
        load(paper, true);
        QCOMPARE(requests.size(), asked + 2);
        // No DOI or arXiv ID: found by title first.
        result = load(cited, false);
        QVERIFY(result["error"].toString().isEmpty());
        QVERIFY(requests.join(' ').contains("/paper/search/match?query=Known"));
        QVERIFY(requests.join(' ').contains("/paper/m1/references"));
        // Unknown to Semantic Scholar.
        QVERIFY(store.updateDocumentDetails(paper, {{"title", "Citing Paper"}, {"doi", ""}, {"arxiv", "missing"}}));
        result = load(paper, true);
        QVERIFY(!result["error"].toString().isEmpty());
    }
    void onlineLookupParsesArxivAndCrossref()
    {
        // A local stand-in for arXiv and Crossref: answers by path and records what was asked.
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        QStringList requests;
        connect(&server, &QTcpServer::newConnection, &server, [&] {
            auto *socket = server.nextPendingConnection();
            connect(socket, &QTcpSocket::readyRead, socket, [&, socket] {
                const auto head = QString::fromUtf8(socket->readAll()).section("\r\n", 0, 0);
                requests.append(head);
                QByteArray body;
                if (head.contains("/arxiv"))
                    body = "<?xml version='1.0'?><feed xmlns='http://www.w3.org/2005/Atom'><title>query</title><entry>"
                           "<id>http://arxiv.org/abs/2305.01234v2</id><published>2023-05-02T00:00:00Z</published>"
                           "<title>Online\n  Title</title><author><name>Ada Lovelace</name></author>"
                           "<author><name>Alan Turing</name></author></entry></feed>";
                else if (head.contains("query.bibliographic"))
                    body
                        = R"({"message":{"items":[{"title":["Found By Title"],"DOI":"10.1/xyz","issued":{"date-parts":[[2021]]}}]}})";
                else
                    body
                        = R"({"message":{"title":["Crossref Work"],"DOI":"10.1145/3592433","author":[{"given":"Grace","family":"Hopper"}],"published-print":{"date-parts":[[2024,5]]}}})";
                socket->write("HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\nConnection: close\r\nContent-Length: "
                    + QByteArray::number(body.size()) + "\r\n\r\n" + body);
                socket->disconnectFromHost();
            });
        });
        MetadataLookup lookup;
        const auto base = QStringLiteral("http://127.0.0.1:%1").arg(server.serverPort());
        lookup.arxivBase = QUrl(base + "/arxiv");
        lookup.crossrefBase = QUrl(base + "/works");
        QSignalSpy done(&lookup, &MetadataLookup::lookupFinished);
        lookup.lookup({{"arxiv", "2305.01234"}, {"doi", "10.1/ignored"}});
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 1, 5000);
        auto found = done[0][1].toMap();
        QVERIFY2(done[0][2].toString().isEmpty(), qPrintable(done[0][2].toString()));
        QCOMPARE(found["title"].toString(), QString("Online Title"));
        QCOMPARE(found["authors"].toString(), QString("Ada Lovelace, Alan Turing"));
        QCOMPARE(found["year"].toString(), QString("2023"));
        QCOMPARE(found["source"].toString(), QString("arXiv"));
        lookup.lookup({{"doi", "10.1145/3592433"}});
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 2, 5000);
        found = done[1][1].toMap();
        QCOMPARE(found["title"].toString(), QString("Crossref Work"));
        QCOMPARE(found["authors"].toString(), QString("Grace Hopper"));
        QCOMPARE(found["year"].toString(), QString("2024"));
        QVERIFY(requests.last().contains("/works/10.1145/3592433"));
        lookup.lookup({{"title", "Something Found By Title"}});
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 3, 5000);
        QCOMPARE(done[2][1].toMap()["doi"].toString(), QString("10.1/xyz"));
        lookup.lookup({{"title", "short"}}); // Too little to search: no request is made.
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 4, 5000);
        QVERIFY(!done[3][2].toString().isEmpty());
        QCOMPARE(requests.size(), 3);
    }
    void firstPageTitleAndAuthorsFromLayout()
    {
        QTemporaryDir directory;
        const auto path = directory.filePath("layout.pdf");
        {
            QPdfWriter writer(path);
            writer.setResolution(72);
            writer.setPageSize(QPageSize(QPageSize::A4));
            QPainter painter(&writer);
            const auto line = [&](qreal y, int size, const QString &text, qreal x = 60) {
                painter.setFont(QFont("Helvetica", size));
                painter.drawText(QPointF(x, y), text);
            };
            line(24, 7, "Proceedings of the 41st International Conference on Testing, 2026");
            line(62, 24, "IEEE TRANSACTIONS ON ROBOTICS"); // Taller than the title, but a venue banner.
            line(120, 20, "Occlusion-Aware Semantic Mapping");
            line(146, 20, "with Open-Vocabulary Scene Graphs");
            line(184, 11, "Alice Smith1*, Bob Jones2 and Carol Wu1");
            line(200, 9, "1University of Testing, Korea   2Example Research Lab");
            line(216, 9, "alice@example.edu");
            line(250, 10, "Abstract");
            for (int i = 0; i < 30; ++i) {
                line(270 + i * 14, 10, "Body text of the left column number " + QString::number(i));
                line(270 + i * 14, 10, "Right column body text " + QString::number(i), 320);
            }
        }
        const auto metadata = extractPaperMetadata(path);
        QCOMPARE(metadata.title, QString("Occlusion-Aware Semantic Mapping with Open-Vocabulary Scene Graphs"));
        QCOMPARE(metadata.authors, QString("Alice Smith, Bob Jones, Carol Wu"));
        QCOMPARE(PaperMetadataText::authorNames({"J. R. R. Tolkien, Ludwig van Beethoven", "Department of Music"}),
            QStringList({"J. R. R. Tolkien", "Ludwig van Beethoven"}));
        QVERIFY(PaperMetadataText::authorNames({"Deep learning for all of us"}).isEmpty());
    }
    void paperMetadataIsReadLocally()
    {
        QTemporaryDir directory;
        const auto path = directory.filePath("2305.01234v2.pdf");
        writeFixture(path, "Declared Paper Title");
        const auto metadata = extractPaperMetadata(path);
        QCOMPARE(metadata.title, QString("Declared Paper Title"));
        QCOMPARE(metadata.arxiv, QString("2305.01234"));
        QCOMPARE(metadata.year, QString("2023"));
        QVERIFY(!PaperMetadataText::usableTitle("Microsoft Word - draft.docx", "draft.pdf"));
        QVERIFY(!PaperMetadataText::usableTitle("paper", "x.pdf"));
        QVERIFY(PaperMetadataText::usableTitle("Paper Plane: Folding Models", "x.pdf"));
        QCOMPARE(PaperMetadataText::findDoi("see doi:10.1145/3592433. Next"), QString("10.1145/3592433"));
        QCOMPARE(PaperMetadataText::findArxiv("arXiv:2101.00001v3 [cs.CV]"), QString("2101.00001"));
    }
    void urlKeyedDataMovesToDocumentIdsWithBackup()
    {
        QTemporaryDir directory;
        QVERIFY(QDir().mkpath(directory.filePath("data")));
        const auto pdf = directory.filePath("Kept paper.pdf");
        writeFixture(pdf, "Kept Paper Title");
        const auto url = QUrl::fromLocalFile(pdf).toString();
        {
            ResearchStore fresh(directory.filePath("data"));
            QString error;
            QVERIFY2(fresh.initialize(&error), qPrintable(error));
            QVERIFY(fresh.setSetting("pdfNames.parts", "title")); // Shown by their titles alone here.
        }
        {
            // Rebuild the schema-2 shape (every table keyed by file URL) as the previous release wrote it.
            auto db = QSqlDatabase::addDatabase("QSQLITE", "v2");
            db.setDatabaseName(directory.filePath("data/owelk.sqlite3"));
            QVERIFY(db.open());
            QSqlQuery query(db);
            for (const auto *sql :
                {"DROP TABLE documents", "DROP TABLE recent_documents", "DROP TABLE reading_positions",
                    "DROP TABLE IF EXISTS workspace_documents", "DROP TABLE IF EXISTS workspace_document_exclusions",
                    "DROP TABLE IF EXISTS captures", "DROP TABLE highlights", "DROP TABLE collections",
                    "DROP TABLE collection_documents", "DROP TABLE tags", "DROP TABLE document_tags",
                    "DROP TABLE notes", "DROP TABLE ai_responses", "DROP TABLE ai_messages", "DROP TABLE ai_threads",
                    "DROP TABLE links", "CREATE TABLE recent_documents (url TEXT PRIMARY KEY, opened_at TEXT NOT NULL)",
                    "CREATE TABLE reading_positions (url TEXT PRIMARY KEY, position TEXT NOT NULL)",
                    "CREATE TABLE workspaces (id TEXT PRIMARY KEY, name TEXT NOT NULL, state TEXT NOT NULL, "
                    "opened_at TEXT NOT NULL)",
                    "CREATE TABLE deleted_workspaces (id TEXT PRIMARY KEY, deleted_at TEXT NOT NULL)",
                    "CREATE TABLE workspace_captures (workspace_id TEXT NOT NULL, capture_id TEXT NOT NULL, "
                    "PRIMARY KEY(workspace_id,capture_id))",
                    "CREATE TABLE workspace_documents (workspace_id TEXT NOT NULL, url TEXT NOT NULL, "
                    "PRIMARY KEY(workspace_id,url))",
                    "CREATE TABLE workspace_document_exclusions (workspace_id TEXT NOT NULL, url TEXT NOT NULL, "
                    "PRIMARY KEY(workspace_id,url))",
                    "CREATE TABLE captures (id TEXT PRIMARY KEY, source TEXT NOT NULL, sha256 TEXT NOT NULL, "
                    "page INTEGER NOT NULL, x REAL NOT NULL, y REAL NOT NULL, width REAL NOT NULL, height REAL NOT "
                    "NULL, "
                    "image TEXT NOT NULL, created_at TEXT NOT NULL)",
                    "CREATE TABLE IF NOT EXISTS text_captures (capture_id TEXT PRIMARY KEY, text TEXT NOT NULL, "
                    "start_index INTEGER NOT NULL, end_index INTEGER NOT NULL, prefix TEXT NOT NULL, suffix TEXT NOT "
                    "NULL)",
                    "CREATE TABLE IF NOT EXISTS capture_notes (capture_id TEXT PRIMARY KEY, body TEXT NOT NULL, "
                    "updated_at TEXT NOT NULL)",
                    "CREATE TABLE IF NOT EXISTS deleted_captures (id TEXT PRIMARY KEY, deleted_at TEXT NOT NULL)",
                    "CREATE TABLE highlights (id TEXT PRIMARY KEY, source TEXT NOT NULL, sha256 TEXT NOT NULL, "
                    "page INTEGER NOT NULL,text TEXT NOT NULL,rectangles TEXT NOT NULL,start_index INTEGER NOT NULL,"
                    "end_index INTEGER NOT NULL,created_at TEXT NOT NULL,deleted_at TEXT,color TEXT NOT NULL DEFAULT "
                    "'#426b9a',kind TEXT NOT NULL DEFAULT 'highlight',body TEXT NOT NULL DEFAULT '',image TEXT NOT "
                    "NULL "
                    "DEFAULT '',drawing TEXT NOT NULL DEFAULT '[]')",
                    "PRAGMA user_version=2"})
                QVERIFY2(query.exec(sql), qPrintable(query.lastError().text()));
            for (const auto *sql : {"INSERT INTO recent_documents VALUES('%1','2026-09-01')",
                     "INSERT INTO reading_positions VALUES('%1','{\"page\":5,\"y\":0.25}')",
                     "INSERT INTO workspaces VALUES('w1','Topic','{}','2026-09-01')",
                     "INSERT INTO workspace_documents VALUES('w1','%1')",
                     "INSERT INTO workspace_document_exclusions VALUES('w2','%1')",
                     "INSERT INTO captures VALUES('91ffeb1a-df10-4a54-a6fc-8a8b2c629b13','%1','h',2,.1,.2,.3,.4,'',"
                     "'2026-09-01')",
                     "INSERT INTO text_captures VALUES('91ffeb1a-df10-4a54-a6fc-8a8b2c629b13','kept excerpt "
                     "words',0,5,'','')",
                     "INSERT INTO highlights(id,source,sha256,page,text,rectangles,start_index,end_index,created_at) "
                     "VALUES('h1','%1','h',1,'kept highlight words','[]',0,4,'2026-09-01')"})
                QVERIFY2(query.exec(QString(sql).arg(url)), qPrintable(query.lastError().text()));
            db.close();
        }
        QSqlDatabase::removeDatabase("v2");
        ResearchStore store(directory.filePath("data"));
        QString error;
        QVERIFY2(store.initialize(&error), qPrintable(error));
        QVERIFY(store.setSetting("pdfNames.parts", "title")); // Shown by their titles alone here.
        const QUrl source(url);
        QCOMPARE(store.recentDocuments().size(), 1);
        QCOMPARE(store.readingPosition(source)["page"].toInt(), 5);
        // The excerpt went on to become a highlight (schema 15).
        QCOMPARE(store.anchor("91ffeb1a-df10-4a54-a6fc-8a8b2c629b13")["source"].toUrl(), source);
        QCOMPARE(store.searchKnowledge("kept excerpt").size(), 1);
        QCOMPARE(store.searchKnowledge("kept highlight").size(), 1);
        // Workspaces became collections of their papers.
        const auto topic = store.collections().first().toMap();
        QCOMPARE(topic["name"].toString(), QString("Topic"));
        QCOMPARE(topic["count"].toInt(), 1);
        QCOMPARE(QDir(directory.filePath("data/backups")).entryList({"before-schema-3-*.sqlite3"}).size(), 1);
        // Details are read from the PDF in the background and replace the file name (for display, with the
        // parts chosen in Settings › Data).
        QTRY_COMPARE_WITH_TIMEOUT(store.displayName(source), QString("Kept Paper Title"), 10000);
        QCOMPARE(store.searchKnowledge("Kept Paper Title").first().toMap()["kind"].toString(), QString("paper"));
        QVERIFY(store.updateDocumentDetails(
            source, {{"title", "My Own Title"}, {"authors", "A. Author"}, {"year", "2024"}}));
        QCOMPARE(store.displayName(source), QString("My Own Title"));
        QCOMPARE(store.searchKnowledge("A. Author").size(), 1);
        QVERIFY(!store.updateDocumentDetails(source, {{"year", "20x4"}}));
    }
    void capturesBecomeAnnotationsAndNotes()
    {
        QTemporaryDir directory;
        const auto data = directory.filePath("data");
        const auto pdf = directory.filePath("paper.pdf");
        writeFixture(pdf);
        const auto source = QUrl::fromLocalFile(pdf);
        QString paper;
        {
            ResearchStore fresh(data);
            QString error;
            QVERIFY2(fresh.initialize(&error), qPrintable(error));
            QVERIFY(fresh.rememberDocument(source));
            paper = fresh.documentLinkId(source);
        }
        QVERIFY(!paper.isEmpty());
        QVERIFY(QDir().mkpath(data + "/captures/trash"));
        QImage clip(8, 8, QImage::Format_RGB32);
        clip.fill(Qt::red);
        QVERIFY(clip.save(data + "/captures/web.png"));
        QVERIFY(clip.save(data + "/captures/trash/gone.png"));
        {
            // The capture tables as schema 14 had them, with one capture of each kind.
            auto db = QSqlDatabase::addDatabase("QSQLITE", "v14");
            db.setDatabaseName(data + "/owelk.sqlite3");
            QVERIFY(db.open());
            QSqlQuery query(db);
            const QStringList statements{
                "CREATE TABLE captures (id TEXT PRIMARY KEY, document_id TEXT NOT NULL, sha256 TEXT NOT NULL, page "
                "INTEGER NOT NULL, x REAL NOT NULL, y REAL NOT NULL, width REAL NOT NULL, height REAL NOT NULL, image "
                "TEXT NOT NULL, created_at TEXT NOT NULL, caption TEXT NOT NULL DEFAULT '', anchor_kind TEXT NOT NULL "
                "DEFAULT 'pdf')",
                "CREATE TABLE text_captures (capture_id TEXT PRIMARY KEY, text TEXT NOT NULL, start_index INTEGER NOT "
                "NULL, end_index INTEGER NOT NULL, prefix TEXT NOT NULL, suffix TEXT NOT NULL)",
                "CREATE TABLE capture_notes (capture_id TEXT PRIMARY KEY, body TEXT NOT NULL, updated_at TEXT NOT "
                "NULL)",
                "CREATE TABLE deleted_captures (id TEXT PRIMARY KEY, deleted_at TEXT NOT NULL)",
                "INSERT INTO documents(id,url,added_at,kind) VALUES('web-doc','https://example.com/post','2026-09-01',"
                "'web')",
                "INSERT INTO captures VALUES('region','" + paper
                    + "','h',1,.1,.2,.3,.4,'region.png','2026-09-01','Figure 2: Drift','pdf')",
                "INSERT INTO capture_notes VALUES('region','compare with table one','2026-09-02')",
                "INSERT INTO captures VALUES('excerpt','" + paper + "','h',2,.1,.5,.8,.1,'','2026-09-01','','pdf')",
                "INSERT INTO text_captures VALUES('excerpt','kept excerpt words',10,28,'','')",
                "INSERT INTO captures VALUES('trashed','" + paper + "','h',3,.1,.1,.2,.2,'','2026-09-01','','pdf')",
                "INSERT INTO text_captures VALUES('trashed','thrown away words',0,5,'','')",
                "INSERT INTO deleted_captures VALUES('trashed','2026-09-03')",
                "INSERT INTO captures VALUES('web','web-doc','',0,0,0,1,1,'web.png','2026-09-01','A web chart','web')",
                "INSERT INTO capture_notes VALUES('web','seen on the blog','2026-09-02')",
                "INSERT INTO captures VALUES('gone','web-doc','',0,0,0,1,1,'gone.png','2026-09-01','','web')",
                "INSERT INTO deleted_captures VALUES('gone','2026-09-04')",
                "INSERT INTO notes(id,title,body,created_at,updated_at) VALUES('n1','Reading','See "
                "owelk://capture/excerpt and owelk://capture/web','2026-09-01','2026-09-01')",
                "INSERT INTO links(from_kind,from_id,to_kind,to_id,created_at) VALUES('note','n1','capture','excerpt',"
                "'2026-09-01')",
                "INSERT INTO links(from_kind,from_id,to_kind,to_id,created_at) VALUES('note','n1','capture','web',"
                "'2026-09-01')",
                "INSERT INTO links(from_kind,from_id,to_kind,to_id,created_at) VALUES('note','n1','capture','purged',"
                "'2026-09-01')",
                "PRAGMA user_version=14"};
            for (const auto &sql : statements) QVERIFY2(query.exec(sql), qPrintable(query.lastError().text() + sql));
            db.close();
        }
        QSqlDatabase::removeDatabase("v14");
        ResearchStore store(data);
        QString error;
        QVERIFY2(store.initialize(&error), qPrintable(error));
        QCOMPARE(QDir(data + "/backups").entryList({"before-schema-15-*.sqlite3"}).size(), 1);
        const auto rows = [&](const QString &sql) {
            WorkerConnection db(data + "/owelk.sqlite3", true);
            QSqlQuery query(db.db);
            QStringList out;
            if (query.exec(sql))
                while (query.next()) {
                    QStringList fields;
                    for (int i = 0; i < query.record().count(); ++i) fields << query.value(i).toString();
                    out << fields.join('|');
                }
            return out;
        };
        // A region is an area annotation with its caption and note; excerpts are highlights, a trashed one
        // removed (kept in the table).
        QCOMPARE(rows("SELECT kind,page,text,body,deleted_at FROM highlights WHERE id='region'"),
            QStringList{"area|1|Figure 2: Drift|compare with table one|"});
        QCOMPARE(store.anchor("region")["bounds"].toMap()["width"].toDouble(), .3);
        QCOMPARE(rows("SELECT kind,text,start_index,end_index FROM highlights WHERE id='excerpt'"),
            QStringList{"highlight|kept excerpt words|10|28"});
        QCOMPARE(
            rows("SELECT kind,deleted_at FROM highlights WHERE id='trashed'"), QStringList{"highlight|2026-09-03"});
        QCOMPARE(store.searchKnowledge("compare with table").value(0).toMap()["kind"].toString(), QString("highlight"));
        // Web clips are notes with their picture (copied next to the annotation images); a trashed one is a
        // trashed note.
        const auto web = store.note("web");
        QCOMPARE(web["title"].toString(), QString("A web chart"));
        QVERIFY(web["body"].toString().startsWith("![](annotations/web.png)"));
        QVERIFY(web["body"].toString().contains("seen on the blog"));
        QVERIFY(web["body"].toString().contains("(https://example.com/post)"));
        QVERIFY(store.markdownHtml(web["body"].toString(), "", "", 0)
                .contains(QUrl::fromLocalFile(data + "/annotations/web.png").toString()));
        QVERIFY(QFileInfo::exists(data + "/annotations/web.png"));
        QVERIFY(QFileInfo::exists(data + "/annotations/gone.png"));
        QCOMPARE(rows("SELECT deleted_at FROM notes WHERE id='gone'"), QStringList{"2026-09-04"});
        // Links and note links follow; a link to a capture deleted for good is gone.
        QCOMPARE(store.note("n1")["body"].toString(), QString("See owelk://highlight/excerpt and owelk://note/web"));
        QCOMPARE(rows("SELECT to_kind,to_id FROM links WHERE from_id='n1' ORDER BY to_id"),
            (QStringList{"highlight|excerpt", "note|web"}));
        QCOMPARE(rows("SELECT name FROM sqlite_master WHERE name LIKE '%capture%'"), QStringList{});
        QVERIFY(QFileInfo::exists(data + "/captures/web.png")); // The old files stay where they were.
    }
    void unversionedDataMigratesInPlaceAndNewerIsRefused()
    {
        QTemporaryDir directory;
        QVERIFY(QDir().mkpath(directory.filePath("data")));
        const auto file = directory.filePath("data/owelk.sqlite3");
        {
            // A pre-versioning file: highlights without annotation columns, one existing row.
            auto db = QSqlDatabase::addDatabase("QSQLITE", "legacy");
            db.setDatabaseName(file);
            QVERIFY(db.open());
            QSqlQuery query(db);
            QVERIFY(query.exec(
                "CREATE TABLE highlights (id TEXT PRIMARY KEY, source TEXT NOT NULL, sha256 TEXT NOT NULL, "
                "page INTEGER NOT NULL,text TEXT NOT NULL,rectangles TEXT NOT NULL,start_index INTEGER NOT NULL, "
                "end_index INTEGER NOT NULL,created_at TEXT NOT NULL,deleted_at TEXT)"));
            QVERIFY(query.exec(
                "INSERT INTO highlights VALUES('kept','file:///a.pdf','h',0,'old text','[]',0,8,'2026-01-01',NULL)"));
            db.close();
        }
        QSqlDatabase::removeDatabase("legacy");
        {
            ResearchStore store(directory.filePath("data"));
            QString error;
            QVERIFY2(store.initialize(&error), qPrintable(error));
            QCOMPARE(store.searchKnowledge("old text").size(), 1);
        }
        {
            auto db = QSqlDatabase::addDatabase("QSQLITE", "check");
            db.setDatabaseName(file);
            QVERIFY(db.open());
            QSqlQuery query(db);
            QVERIFY(query.exec("SELECT color,kind FROM highlights WHERE id='kept'") && query.next());
            QCOMPARE(query.value(0).toString(), ResearchStore::defaultAnnotationColor());
            QCOMPARE(query.value(1).toString(), QString("highlight"));
            QVERIFY(query.exec("PRAGMA user_version") && query.next());
            QVERIFY(query.value(0).toInt() >= 2);
            QVERIFY(query.exec("PRAGMA user_version=99"));
            db.close();
        }
        QSqlDatabase::removeDatabase("check");
        ResearchStore newer(directory.filePath("data"));
        QString error;
        QVERIFY(!newer.initialize(&error));
        QVERIFY(error.contains("newer Owelk"));
    }
    void removalPreservesOriginalAndAnnotations()
    {
        QTemporaryDir directory;
        const auto path = directory.filePath("keep.pdf");
        writeFixture(path);
        const auto source = QUrl::fromLocalFile(path);
        const auto originalSize = QFileInfo(path).size();
        QString region;
        {
            ResearchStore store(directory.filePath("data"));
            QString error;
            QVERIFY(store.initialize(&error));
            QVERIFY(store.rememberDocument(source));
            region = markRegion(store, source);
            QVERIFY(!region.isEmpty());
            QVERIFY(store.removeRecentDocument(source));
            QVERIFY(store.recentDocuments().isEmpty());
            QCOMPARE(store.anchor(region)["source"].toUrl(), source);
            QCOMPARE(QFileInfo(path).size(), originalSize);
        }
        ResearchStore reopened(directory.filePath("data"));
        QString error;
        QVERIFY(reopened.initialize(&error));
        QCOMPARE(reopened.anchor(region)["source"].toUrl(), source);
        QVERIFY(reopened.recentDocuments().isEmpty());
        QVERIFY(QFileInfo::exists(path));
    }
    void tabSessionsPersist()
    {
        QTemporaryDir directory;
        ResearchStore store(directory.path());
        QString error;
        QVERIFY(store.initialize(&error));
        const auto source = QUrl::fromLocalFile(directory.filePath("paper.pdf"));
        const QVariantMap first{{"id", "t1"}, {"source", source.toString()}, {"position", QVariantMap{{"page", 2}}}};
        const QVariantMap second{{"id", "t2"}, {"source", source.toString()}, {"position", QVariantMap{{"page", 6}}}};
        const QVariantMap group{
            {"kind", "group"}, {"id", "g1"}, {"activeTab", "t1"}, {"tabs", QVariantList{first, second}}};
        const QVariantMap state{{"version", 2}, {"tree", group}, {"activeGroup", "g1"}};
        QVERIFY(store.saveSession(state));
        QCOMPARE(store.readingPosition(source)["page"].toInt(), 2);
        QCOMPARE(store.continueReading()["id"].toString(), "t1");
    }
    void tabsThatCouldNotReopenAreKeptOnce()
    {
        QTemporaryDir directory;
        ResearchStore store(directory.path());
        QString error;
        QVERIFY(store.initialize(&error));
        QVERIFY(store.unrestoredSession().isEmpty());
        const QVariantMap first{{"version", 2}, {"tree", QVariantMap{{"kind", "group"}, {"id", "a"}}}};
        QVERIFY(store.saveSession(first));
        QVERIFY(store.keepUnrestoredSession());
        // The copy stays when the session is saved again, and a later copy replaces it.
        QVERIFY(store.saveSession(QVariantMap{{"version", 2}, {"tree", QVariantMap{{"kind", "group"}, {"id", "b"}}}}));
        QCOMPARE(store.unrestoredSession()["tree"].toMap()["id"].toString(), QString("a"));
        QVERIFY(store.keepUnrestoredSession());
        QCOMPARE(store.unrestoredSession()["tree"].toMap()["id"].toString(), QString("b"));
        QCOMPARE(store.session()["tree"].toMap()["id"].toString(), QString("b"));
    }
    void webTabAddressesSurviveSaving()
    {
        QTemporaryDir directory;
        ResearchStore store(directory.path());
        QString error;
        QVERIFY(store.initialize(&error));
        // QUrl::toString() would decode %20 to a space, which the tab layout check rejects on the next start.
        const QString address = "https://scholar.google.com/scholar?q=radar%20inertial%20odometry";
        const QVariantMap web{
            {"id", "w1"}, {"kind", "web"}, {"source", address}, {"title", ""}, {"position", QVariantMap{{"page", 0}}}};
        const QVariantMap group{{"kind", "group"}, {"id", "g1"}, {"activeTab", "w1"}, {"tabs", QVariantList{web}}};
        QVERIFY(store.saveSession(QVariantMap{{"version", 2}, {"tree", group}, {"activeGroup", "g1"}}));
        const auto tabs = store.session()["tree"].toMap()["tabs"].toList();
        QCOMPARE(tabs.size(), 1);
        QCOMPARE(tabs[0].toMap()["source"].toString(), address);
    }
    void activePaneOwnsRecentPosition()
    {
        QTemporaryDir directory;
        ResearchStore store(directory.path());
        QString error;
        QVERIFY(store.initialize(&error));
        const auto source = QUrl::fromLocalFile(directory.filePath("paper.pdf"));
        QVariantMap state{{"left", QVariantMap{{"source", source.toString()}, {"position", QVariantMap{{"page", 2}}}}},
            {"right", QVariantMap{{"source", source.toString()}, {"position", QVariantMap{{"page", 5}}}}},
            {"split", true}, {"active", 0}};
        QVERIFY(store.saveSession(state));
        QCOMPARE(store.readingPosition(source)["page"].toInt(), 2);
        state["active"] = 1;
        QVERIFY(store.saveSession(state));
        QCOMPARE(store.readingPosition(source)["page"].toInt(), 5);
        QCOMPARE(store.continueReading()["position"].toMap()["page"].toInt(), 5);
    }
    void homeDataSurvivesRestart()
    {
        QTemporaryDir directory;
        const auto path = directory.filePath("Alpha Paper.pdf");
        writeFixture(path);
        const auto source = QUrl::fromLocalFile(path);
        {
            ResearchStore store(directory.filePath("data"));
            QString error;
            QVERIFY(store.initialize(&error));
            QVERIFY(store.rememberDocument(source));
            const QVariantMap position{{"page", 3}, {"y", .2}, {"zoom", 1.4}};
            const QVariantMap state{
                {"left", QVariantMap{{"source", source.toString()}, {"position", position}}}, {"active", 0}};
            QVERIFY(store.saveSession(state));
            QCOMPARE(store.continueReading().value("position").toMap().value("page").toInt(), 3);
            QCOMPARE(store.readingPosition(source), position);
            const auto results = store.searchKnowledge("ALPHA");
            QCOMPARE(results.size(), 1);
            QCOMPARE(results[0].toMap()["kind"].toString(), "paper");
            QVERIFY(store.searchKnowledge("' OR 1=1 --").isEmpty());
            QVERIFY(store.searchKnowledge("").isEmpty());
        }
        ResearchStore reopened(directory.filePath("data"));
        QString error;
        QVERIFY(reopened.initialize(&error));
        QCOMPARE(reopened.continueReading().value("position").toMap().value("page").toInt(), 3);
    }
    void searchRanksTitlesAndMatchesWordsInAnyOrder()
    {
        QTemporaryDir directory;
        ResearchStore store(directory.filePath("data"));
        QString error;
        QVERIFY(store.initialize(&error));
        // Saved items: all words, any order; a title hit outranks a body hit.
        const auto inBody = store.createNote("Reading log", "We saw mapping fail under heavy occlusion.");
        const auto inTitle = store.createNote("Occlusion mapping", "Notes for later.");
        QVERIFY(!inBody.isEmpty() && !inTitle.isEmpty());
        auto rows = store.searchKnowledge("mapping occlusion");
        QCOMPARE(rows.size(), 2);
        QCOMPARE(rows[0].toMap()["id"].toString(), inTitle);
        QCOMPARE(rows[1].toMap()["id"].toString(), inBody);
        QVERIFY(store.searchKnowledge("mapping lidar").isEmpty());
        // PDF text: two papers with the same pages; the one whose title has the words comes first.
        const auto a = QUrl::fromLocalFile(directory.filePath("a.pdf")),
                   b = QUrl::fromLocalFile(directory.filePath("b.pdf"));
        writeFixture(a.toLocalFile());
        writeFixture(b.toLocalFile());
        QVERIFY(store.rememberDocument(a));
        QVERIFY(store.rememberDocument(b));
        auto *index = qobject_cast<PaperIndex *>(store.paperIndex());
        QTRY_VERIFY_WITH_TIMEOUT(!index->busy(), 20000);
        QSignalSpy found(index, &PaperIndex::searchFinished);
        const auto firstPaper = [&] {
            found.clear();
            index->searchGrouped("context observation", {}, 0);
            if (!found.wait(5000)) return QUrl();
            for (const auto &row : found[0][1].toList())
                if (row.toMap()["kind"] == "paperGroup") return row.toMap()["source"].toUrl();
            return QUrl();
        };
        QVERIFY(store.updateDocumentDetails(a, {{"title", "Context and Observation"}}));
        QCOMPARE(firstPaper(), a);
        store.resetDocumentDetails(a);
        // The reset re-reads the PDF's own title in the background.
        QTRY_VERIFY_WITH_TIMEOUT(store.documentDetails(a)["title"].toString() != "Context and Observation", 10000);
        QVERIFY(store.updateDocumentDetails(b, {{"title", "Observation in Context"}}));
        QCOMPARE(firstPaper(), b);
    }
    void textIndexKeepsOnlyLibraryPapers()
    {
        // A paper deleted on another computer arrives as a missing row: its index entry goes too.
        QTemporaryDir directory;
        ResearchStore store(directory.filePath("data"));
        QString error;
        QVERIFY(store.initialize(&error));
        const auto a = QUrl::fromLocalFile(directory.filePath("a.pdf")),
                   b = QUrl::fromLocalFile(directory.filePath("b.pdf"));
        writeFixture(a.toLocalFile());
        writeFixture(b.toLocalFile());
        QVERIFY(store.rememberDocument(a));
        QVERIFY(store.rememberDocument(b));
        auto *index = qobject_cast<PaperIndex *>(store.paperIndex());
        QTRY_VERIFY_WITH_TIMEOUT(!index->busy() && index->documents().size() == 2, 20000);
        {
            WorkerConnection db(store.dataDirectory() + "/owelk.sqlite3");
            QSqlQuery query(db.db);
            query.prepare("DELETE FROM documents WHERE url=?");
            query.addBindValue(b.toString());
            QVERIFY(query.exec());
        }
        QFile::remove(b.toLocalFile());
        QCOMPARE(store.pruneIndex(), 1);
        QTRY_COMPARE_WITH_TIMEOUT(index->documents().size(), 1, 10000);
        QCOMPARE(index->documents()[0].toMap()["source"].toUrl(), a);
        QCOMPARE(store.pruneIndex(), 0);
    }
    void relatedPapersAndNotesShareDistinctiveWords()
    {
        QTemporaryDir directory;
        ResearchStore store(directory.filePath("data"));
        QString error;
        QVERIFY(store.initialize(&error));
        const auto radar = QStringLiteral("Radar odometry fuses doppler velocity with inertial gravity estimates. ");
        const auto a = QUrl::fromLocalFile(directory.filePath("a.pdf")),
                   b = QUrl::fromLocalFile(directory.filePath("b.pdf")),
                   c = QUrl::fromLocalFile(directory.filePath("c.pdf"));
        writeTextFixture(a.toLocalFile(), {radar.repeated(6), "Doppler radar odometry under gravity drift."});
        writeTextFixture(
            b.toLocalFile(), {"We study doppler radar odometry and inertial velocity. " + radar.repeated(3)});
        writeTextFixture(
            c.toLocalFile(), {QStringLiteral("Semantic segmentation of indoor furniture scenes. ").repeated(8)});
        for (const auto &url : {a, b, c}) QVERIFY(store.rememberDocument(url));
        QTRY_VERIFY_WITH_TIMEOUT(!qobject_cast<PaperIndex *>(store.paperIndex())->busy(), 20000);
        const auto related = store.createNote("Odometry ideas", "Try doppler velocity for radar drift.");
        const auto unrelated = store.createNote("Furniture", "Chairs and tables in scenes.");
        QSignalSpy found(&store, &ResearchStore::relatedFound);
        const int request = store.relatedTo(a);
        QTRY_COMPARE_WITH_TIMEOUT(found.size(), 1, 10000);
        QCOMPARE(found[0][0].toInt(), request);
        const auto papers = found[0][1].toList();
        QVERIFY(!papers.isEmpty());
        QCOMPARE(papers[0].toMap()["source"].toUrl(), b);
        QVERIFY(std::none_of(
            papers.cbegin(), papers.cend(), [&](const QVariant &p) { return p.toMap()["source"].toUrl() == a; }));
        const auto notes = found[0][2].toList();
        QCOMPARE(notes.size(), 1);
        QCOMPARE(notes[0].toMap()["id"].toString(), related);
        // A note's related notes share its words; the note itself is never listed.
        const auto twin = store.createNote("Drift", "Radar doppler drift and velocity checks.");
        const auto close = store.relatedNotes(related);
        QCOMPARE(close.size(), 1);
        QCOMPARE(close[0].toMap()["id"].toString(), twin);
        QVERIFY(store.relatedNotes(unrelated).isEmpty());
    }
    void annotationsFromAnotherCopyCanBeShownWhenTheyFit()
    {
        QTemporaryDir directory;
        const auto path = directory.filePath("stamped.pdf");
        writeFixture(path, "Stamped Paper", 2);
        const auto source = QUrl::fromLocalFile(path);
        ResearchStore store(directory.filePath("data"));
        QString error;
        QVERIFY2(store.initialize(&error), qPrintable(error));
        QVERIFY(store.rememberDocument(source));
        QSignalSpy loaded(&store, &ResearchStore::highlightsLoaded), saved(&store, &ResearchStore::highlightSaved);
        {
            QPdfDocument pdf;
            QCOMPARE(pdf.load(path), QPdfDocument::Error::None);
            const auto bounds
                = pdf.getSelectionAtIndex(0, int(pdf.getAllText(0).text().indexOf("Research finding 1.2")), 40)
                      .boundingRectangle();
            const QPointF from(bounds.left(), bounds.center().y()), to(bounds.right(), bounds.center().y());
            store.highlightText(source, 0, from, to, pdf.getSelection(0, from, to).text());
        }
        QTRY_COMPARE_WITH_TIMEOUT(saved.size(), 1, 10000);
        store.loadHighlights(source);
        QTRY_COMPARE_WITH_TIMEOUT(loaded.size(), 1, 5000);
        QCOMPARE(loaded.last().at(2).toList().size(), 1);
        // The same paper downloaded again, stamped differently: other bytes, same pages.
        QFile::remove(path);
        writeFixture(path, "Stamped Paper (downloaded again)", 2);
        FileFingerprint::clearCache();
        store.loadHighlights(source);
        QTRY_COMPARE_WITH_TIMEOUT(loaded.size(), 2, 5000);
        QVERIFY(loaded.last().at(2).toList().isEmpty());
        QCOMPARE(loaded.last().at(5).toInt(), 1);
        QVERIFY(loaded.last().at(3).toString().contains("another copy"));
        QCOMPARE(store.adoptAnnotations(source)["moved"].toInt(), 1);
        store.loadHighlights(source);
        QTRY_COMPARE_WITH_TIMEOUT(loaded.size(), 3, 5000);
        QCOMPARE(loaded.last().at(2).toList().size(), 1);
        QCOMPARE(loaded.last().at(5).toInt(), 0);
        // A different paper under the same name: the words are not there, so they stay hidden.
        QFile::remove(path);
        writeTextFixture(path, {"Something else entirely.", "Nothing about findings here."});
        FileFingerprint::clearCache();
        // Asked first: nothing changes until the reader agrees, then they are deleted.
        QCOMPARE(store.adoptAnnotations(source)["misfits"].toInt(), 1);
        store.loadHighlights(source);
        QTRY_COMPARE_WITH_TIMEOUT(loaded.size(), 4, 5000);
        QCOMPARE(loaded.last().at(5).toInt(), 1);
        QCOMPARE(store.adoptAnnotations(source, true)["misfits"].toInt(), 1);
        store.loadHighlights(source);
        QTRY_COMPARE_WITH_TIMEOUT(loaded.size(), 5, 5000);
        QCOMPARE(loaded.last().at(5).toInt(), 0);
        QVERIFY(loaded.last().at(3).toString().isEmpty());
    }
    void aiConversationsGoToTheTrashFirst()
    {
        QTemporaryDir directory;
        ResearchStore store(directory.filePath("data"));
        QString error;
        QVERIFY2(store.initialize(&error), qPrintable(error));
        QStringList ids;
        for (const auto &title : {"First", "Second", "Third"}) {
            const auto id = store.createAiThread({{"title", title}, {"provider", "claude"}, {"model", "m"}});
            QVERIFY(store.appendAiMessage(id, {{"role", "user"}, {"content", QString("question about ") + title}}));
            ids << id;
        }
        QCOMPARE(store.aiThreads().size(), 3);
        // Two moved to the Trash: hidden from the list and from search, kept whole.
        QCOMPARE(store.trashAiThreads({ids[0], ids[1]}), 2);
        QCOMPARE(store.aiThreads().size(), 1);
        QCOMPARE(store.trashCount(), 2);
        QCOMPARE(store.trash()[0].toMap()["kind"].toString(), QString("ai"));
        QVERIFY(store.trash()[0].toMap()["daysLeft"].toInt() >= 29);
        const auto hits = store.searchKnowledge("question about");
        QVERIFY(std::none_of(
            hits.cbegin(), hits.cend(), [&](const QVariant &hit) { return hit.toMap()["id"].toString() == ids[0]; }));
        QCOMPARE(store.aiThread(ids[0])["messages"].toList().size(), 1);
        // A note linking to one shows where it is: in the Trash, or (deleted for good) greyed.
        const auto linked = "[First](owelk://ai/" + ids[0] + ") and [Second](owelk://ai/" + ids[1] + ")";
        QVERIFY(store.aiThread(ids[0])["trashed"].toBool());
        QVERIFY(store.linkTarget("ai", ids[0])["trashed"].toBool());
        // Restored as it was; deleted for good only from the Trash.
        QCOMPARE(store.trashAiThreads({ids[0]}, false), 1);
        QVERIFY(!store.aiThread(ids[0])["trashed"].toBool());
        QCOMPARE(store.aiThreads().size(), 2);
        QCOMPARE(store.emptyTrash(), 1);
        QVERIFY(store.aiThread(ids[1]).isEmpty());
        const auto html = store.markdownHtml(linked, "#0000aa", "#111111", 14, "#999999");
        QCOMPARE(html.count("owelk://ai/"), 1);
        QVERIFY(html.contains("Deleted conversation"));
        QCOMPARE(store.trashCount(), 0);
        QCOMPARE(store.aiThreads().size(), 2);
    }
    // A library from before x-or-b's AI came in (schema 20, Threads in ai_topics and topic_id) keeps every chat where
    // it was: a Thread of one's own becomes a folder of the same ID and name, a chat put in a paper's Thread goes to
    // that paper's folder, one that followed its paper to its paper's folder, General's are unfiled.
    void aiThreadsOfThisForkBecomeFolders()
    {
        QTemporaryDir directory;
        const auto first = QUrl::fromLocalFile(directory.filePath("first.pdf"));
        const auto second = QUrl::fromLocalFile(directory.filePath("second.pdf"));
        writeFixture(first.toLocalFile(), "First Paper");
        writeFixture(second.toLocalFile(), "Second Paper", 2);
        QString error;
        QString own, followed, putInPaper, general, ownChat, docA, docB;
        {
            ResearchStore store(directory.filePath("data"));
            QVERIFY2(store.initialize(&error), qPrintable(error));
            QVERIFY(store.setSetting("library.keepPdfs", "0"));
            QVERIFY(store.rememberDocument(first));
            QVERIFY(store.rememberDocument(second));
            const auto chat = [&](const QString &title, const QUrl &source) {
                return store.createAiThread({{"title", title}, {"provider", "claude"}, {"model", "m"}, {"source", source}});
            };
            followed = chat("Followed", first);
            putInPaper = chat("Put in B", first);
            general = chat("General", QUrl());
            ownChat = chat("Own", second);
            docA = store.documentLinkId(first);
            docB = store.documentLinkId(second);
        }
        {
            // Back to how this fork kept them (its step 17 still makes ai_topics and topic_id), then to schema 20.
            auto db = QSqlDatabase::addDatabase("QSQLITE", "fork-ai");
            db.setDatabaseName(directory.filePath("data/owelk.sqlite3"));
            QVERIFY(db.open());
            QSqlQuery q(db);
            own = "topic-1";
            for (const QString &sql :
                {QString("INSERT INTO ai_topics VALUES('%1','Radar','2026-01-01','2026-01-02')").arg(own),
                    QString("UPDATE ai_threads SET folder_id=NULL"), QString("DELETE FROM ai_folders"),
                    QString("UPDATE ai_threads SET topic_id='%1' WHERE id='%2'").arg(own, ownChat),
                    QString("UPDATE ai_threads SET topic_id='paper:%1' WHERE id='%2'").arg(docB, putInPaper),
                    QString("UPDATE ai_threads SET topic_id='general' WHERE id='%1'").arg(general),
                    QString("PRAGMA user_version=20")})
                QVERIFY2(q.exec(sql), qPrintable(sql + ": " + q.lastError().text()));
            db.close();
        }
        QSqlDatabase::removeDatabase("fork-ai");
        ResearchStore store(directory.filePath("data"));
        QVERIFY2(store.initialize(&error), qPrintable(error));
        QCOMPARE(store.aiThreads().size(), 4);
        QCOMPARE(store.aiThread(ownChat)["folder"].toString(), own);
        QCOMPARE(store.aiThread(putInPaper)["folder"].toString(), "document:" + docB);
        QCOMPARE(store.aiThread(followed)["folder"].toString(), "document:" + docA);
        QCOMPARE(store.aiThread(general)["folder"].toString(), QString());
        const auto folders = store.aiFolders();
        QVERIFY(std::any_of(folders.cbegin(), folders.cend(),
            [&](const QVariant &row) { return row.toMap()["id"] == own && row.toMap()["name"] == "Radar"; }));
        // Every message is still there, and the Manual order has its place.
        QCOMPARE(store.aiThread(ownChat)["title"].toString(), QString("Own"));
        QVERIFY(store.placeAiThreads({{ownChat, 1.0}}));
    }
    void oneTrashForPapersNotesAndConversations()
    {
        QTemporaryDir directory;
        const auto pdf = QUrl::fromLocalFile(directory.filePath("paper.pdf"));
        writeFixture(pdf.toLocalFile(), "Trashed Paper");
        ResearchStore store(directory.filePath("data"));
        QString error;
        QVERIFY2(store.initialize(&error), qPrintable(error));
        QVERIFY(store.setSetting("library.keepPdfs", "0"));
        QVERIFY(store.rememberDocument(pdf));
        const auto thread = store.createAiThread({{"title", "Old question"}, {"provider", "claude"}, {"model", "m"}});
        const auto note = store.createNote("Draft", "about it");
        // A note that stays links to the conversation and the paper.
        const auto keeper = store.createNote(
            "Keeper", "[q](owelk://ai/" + thread + ") [p](owelk://document/" + store.documentLinkId(pdf) + ")");
        QCOMPARE(store.trashAiThreads({thread}), 1);
        QTest::qWait(5);
        QVERIFY(store.deleteNote(note));
        QTest::qWait(5);
        QCOMPARE(store.deletePapers({pdf}), 1);
        // All three together, newest first.
        auto rows = store.trash();
        QCOMPARE(store.trashCount(), 3);
        QCOMPARE(rows.size(), 3);
        QCOMPARE(rows[0].toMap()["kind"].toString(), QString("paper"));
        QCOMPARE(rows[0].toMap()["url"].toUrl(), pdf);
        QCOMPARE(rows[1].toMap()["kind"].toString(), QString("note"));
        QCOMPARE(rows[2].toMap()["kind"].toString(), QString("ai"));
        QCOMPARE(store.notesLinkingTo({rows[0], rows[2]}), 1);
        QCOMPARE(store.notesLinkingTo({rows[1]}), 0);
        // Restored as they were.
        QCOMPARE(store.restoreFromTrash({rows[1]}), 1);
        QVERIFY(!store.note(note)["deleted"].toBool());
        QCOMPARE(store.trashCount(), 2);
        // Older than the chosen days: deleted for good (never with "Never").
        {
            WorkerConnection db(store.dataDirectory() + "/owelk.sqlite3");
            QSqlQuery old(db.db);
            QVERIFY(
                old.exec("UPDATE ai_threads SET trashed_at='2020-01-01T00:00:00.000Z' WHERE trashed_at IS NOT NULL"));
        }
        QVERIFY(store.setSetting("trash.days", "0"));
        store.purgeExpired();
        QCOMPARE(store.trashCount(), 2);
        QVERIFY(store.setSetting("trash.days", "30"));
        store.purgeExpired();
        QCOMPARE(store.trashCount(), 1);
        QVERIFY(store.aiThread(thread).isEmpty());
        QCOMPARE(store.emptyTrash(), 1);
        QCOMPARE(store.trashCount(), 0);
        QVERIFY(QFileInfo::exists(pdf.toLocalFile())); // A file outside Owelk is left alone.
        QVERIFY(!store.note(keeper).isEmpty());
    }
    void downloadedPdfsTakeTheirPaperName()
    {
        PaperMetadata paper;
        paper.title = "OpenFrontier: General Navigation with Visual-Language Grounded Frontiers";
        paper.authors = "Esteban Padilla-Cerdio, Boyang Sun";
        paper.year = "2026";
        QCOMPARE(PaperMetadataText::fileStem(paper),
            QString("OpenFrontier - General Navigation with Visual-Language Grounded Frontiers"));
        paper.title = QString("What? A/B \"tests\" ") + QString(120, 'x') + "...";
        QVERIFY(!PaperMetadataText::fileStem(paper).contains(QRegularExpression("[?/\"]")));
        QVERIFY(PaperMetadataText::fileStem(paper).size() <= 120);
        QCOMPARE(PaperMetadataText::fileStem({"A/B Test: Faster.", "", "", "", ""}), QString("A B Test - Faster"));
        QVERIFY(PaperMetadataText::fileStem({}).isEmpty());
        // Parts chosen in Settings, in their order, joined with " - ": the first author's family name ("et al."
        // when there are more), a four-digit year; a part the paper lacks is left out.
        const QStringList usual{"author", "year", "title"};
        QCOMPARE(PaperMetadataText::fileStem({"Attention Is All You Need", "Ashish Vaswani, Noam Shazeer", "2017", "", ""}, usual),
            QString("Vaswani et al. - 2017 - Attention Is All You Need"));
        QCOMPARE(PaperMetadataText::fileStem({"OpenFrontier: Navigation", "Esteban Padilla-Cerdio", "", "", ""}, usual),
            QString("Padilla-Cerdio - OpenFrontier - Navigation"));
        QCOMPARE(PaperMetadataText::fileStem({"Lidar Odometry", "", "2024", "", ""}, usual), QString("2024 - Lidar Odometry"));
        QCOMPARE(PaperMetadataText::fileStem({"라이다 오도메트리", "홍길동", "2025", "", ""}, usual),
            QString("홍길동 - 2025 - 라이다 오도메트리"));
        QCOMPARE(PaperMetadataText::fileStem({"Solo", "Jane Doe", "20xx", "", ""}, usual), QString("Doe - Solo"));
        QCOMPARE(PaperMetadataText::fileStem({"Untitled Authors", "", "", "", ""}, {"author", "title"}),
            QString("Untitled Authors"));
        QVERIFY(PaperMetadataText::fileStem({"", "Ashish Vaswani", "2017", "", ""}, usual).isEmpty());
        paper.title = "OpenFrontier: General Navigation with Visual-Language Grounded Frontiers";
        QCOMPARE(PaperMetadataText::fileStem(paper, usual),
            QString("Padilla-Cerdio et al. - 2026 - OpenFrontier - General Navigation with Visual-Language Grounded "
                    "Frontiers"));
        QCOMPARE(PaperMetadataText::fileStem(paper, {"title", "year"}),
            QString("OpenFrontier - General Navigation with Visual-Language Grounded Frontiers - 2026"));
        QCOMPARE(PaperMetadataText::fileStem({"Mapping", "Ada Lovelace", "1843", "", "2401.01234"}, {"arxiv", "title"}),
            QString("2401.01234 - Mapping"));
        // The title gets what the other parts leave of 120 characters (at least 40).
        paper.title = QString(200, 'y');
        QVERIFY(PaperMetadataText::fileStem(paper, usual).size() <= 120);
        QVERIFY(PaperMetadataText::fileStem(paper, usual).size() > 100);
        // Shown in Owelk, the title is as written.
        QCOMPARE(PaperMetadataText::paperName({"Radar: Odometry", "Ada Lovelace, Alan Turing", "1843", "", ""}, usual),
            QString("Lovelace et al. - 1843 - Radar: Odometry"));

        QTemporaryDir directory;
        ResearchStore store(directory.filePath("data"));
        QString error;
        QVERIFY2(store.initialize(&error), qPrintable(error));
        // Author, year and title by default; the setting keeps their order and "-" for parts that are off.
        QCOMPARE(store.fileNameParts(), (QStringList{"author", "year", "title"}));
        QCOMPARE(store.sampleFileName(store.fileNameParts()), QString("Vaswani et al. - 2017 - Attention Is All You Need.pdf"));
        QVERIFY(store.setSetting("pdfNames.parts", "year,-author,title,-arxiv"));
        QCOMPARE(store.fileNameParts(), (QStringList{"year", "title"}));
        QCOMPARE(store.sampleFileName(store.fileNameParts()), QString("2017 - Attention Is All You Need.pdf"));
        QVERIFY(store.setSetting("pdfNames.parts", "-title,-year"));
        QCOMPARE(store.fileNameParts(), QStringList{"title"}); // Nothing on: the title.
        QVERIFY(store.setSetting("pdfNames.parts", ""));
        QSignalSpy named(&store, &ResearchStore::downloadNamed);
        const auto download = store.downloadTarget("2305.01234v2.pdf", true)["url"].toUrl();
        writeFixture(download.toLocalFile(), "Downloaded Paper Title");
        store.nameDownloadedPdf(download);
        QTRY_COMPARE_WITH_TIMEOUT(named.size(), 1, 10000);
        const auto renamed = named.first().at(1).toUrl();
        QCOMPARE(named.first().at(0).toUrl(), download);
        QVERIFY2(QFileInfo(renamed.toLocalFile()).fileName().endsWith("Downloaded Paper Title.pdf"),
            qPrintable(renamed.toLocalFile()));
        QVERIFY(!QFileInfo::exists(download.toLocalFile()));
        // A file the Library uses keeps its name, and so does every download when the setting says so.
        QVERIFY(store.rememberDocument(renamed));
        store.nameDownloadedPdf(renamed);
        QTRY_COMPARE_WITH_TIMEOUT(named.size(), 2, 10000);
        QCOMPARE(named.last().at(1).toUrl(), renamed);
        QVERIFY(store.setSetting("web.pdfNames", "original"));
        const auto other = store.downloadTarget("other.pdf", true)["url"].toUrl();
        writeFixture(other.toLocalFile(), "Another Paper Title");
        store.nameDownloadedPdf(other);
        QTRY_COMPARE_WITH_TIMEOUT(named.size(), 3, 10000);
        QCOMPARE(named.last().at(1).toUrl(), other);
    }
    void anAppIconWithoutItsPictureIsCleared()
    {
#ifdef Q_OS_MACOS
        // A copy made without resource forks leaves an empty "Icon\r" and the folder's custom-icon flag: Finder
        // then draws the app as a plain folder while it is not running.
        QTemporaryDir directory;
        const auto bundle = directory.filePath("Owelk.app");
        QVERIFY(QDir().mkpath(bundle));
        const auto folder = QFile::encodeName(bundle);
        const auto file = QFile::encodeName(bundle + "/Icon\r");
        const auto leaveAnEmptyIcon = [&] {
            QFile icon(bundle + "/Icon\r");
            if (!icon.open(QIODevice::WriteOnly)) return false;
            icon.close();
            char info[32] = {};
            info[8] = 0x04;
            return setxattr(folder.constData(), "com.apple.FinderInfo", info, sizeof info, 0, 0) == 0;
        };
        QVERIFY(!AppIcon::hasCustomIcon(bundle));
        QVERIFY(!AppIcon::removeBrokenIcon(bundle)); // Nothing to clear.
        QVERIFY(leaveAnEmptyIcon());
        QVERIFY(!AppIcon::hasCustomIcon(bundle)); // Not an icon Finder can draw.
        QVERIFY(AppIcon::removeBrokenIcon(bundle));
        QVERIFY(!QFileInfo::exists(bundle + "/Icon\r"));
        QVERIFY(getxattr(folder.constData(), "com.apple.FinderInfo", nullptr, 0, 0, 0) <= 0);
        // An icon that still has its picture is left alone.
        QVERIFY(leaveAnEmptyIcon());
        QCOMPARE(setxattr(file.constData(), "com.apple.ResourceFork", "icns", 4, 0, 0), 0);
        QVERIFY(AppIcon::hasCustomIcon(bundle));
        QVERIFY(!AppIcon::removeBrokenIcon(bundle));
        QVERIFY(QFileInfo::exists(bundle + "/Icon\r"));
        QVERIFY(getxattr(folder.constData(), "com.apple.FinderInfo", nullptr, 0, 0, 0) == 32);
#else
        QSKIP("Finder icons are a macOS matter.");
#endif
    }
    void fileNamesWorkOnEverySystem()
    {
        // A name from a Mac (or a server) becomes one Windows accepts too.
        QCOMPARE(portableFileName("Is attention all you need?.pdf"), QString("Is attention all you need.pdf"));
        QCOMPARE(portableFileName("A <b> \"quoted\" | piped*.pdf"), QString("A b quoted piped.pdf"));
        QCOMPARE(portableFileName("CON.pdf"), QString("CON_.pdf"));
        QCOMPARE(portableFileName("nul.tar.pdf"), QString("nul_.tar.pdf"));
        QCOMPARE(portableFileName("Draft. .pdf"), QString("Draft.pdf"));
        QCOMPARE(portableFileName("Console notes.pdf"), QString("Console notes.pdf"));
        QVERIFY(portableFileName("???.pdf").isEmpty());
        QTemporaryDir directory;
        ResearchStore store(directory.filePath("data"));
        QString error;
        QVERIFY2(store.initialize(&error), qPrintable(error));
        QCOMPARE(QFileInfo(store.downloadTarget("Why?.pdf", true)["url"].toUrl().toLocalFile()).fileName(),
            QString("Why.pdf"));
    }
    void keptPdfsAreCopiedIntoTheLibrary()
    {
        QTemporaryDir directory;
        QVERIFY(QDir().mkpath(directory.filePath("Downloads")));
        const auto path = directory.filePath("Downloads/paper.pdf");
        writeFixture(path, "Kept Paper");
        ResearchStore store(directory.filePath("data"));
        QString error;
        QVERIFY2(store.initialize(&error), qPrintable(error));
        QVERIFY(store.setSetting("library.namePdfs", "0")); // Named after their papers: namedAfterTheirPapers.
        // A PDF from elsewhere opens as Owelk's own copy, under its name; the original stays.
        const auto kept = store.adoptPdf(QUrl::fromLocalFile(path));
        QVERIFY(kept.toLocalFile().startsWith(store.papersFolder() + "/"));
        QCOMPARE(QFileInfo(kept.toLocalFile()).fileName(), QString("paper.pdf"));
        QVERIFY(QFileInfo::exists(path));
        QVERIFY(store.rememberDocument(kept));
        QCOMPARE(store.adoptPdf(kept), kept);
        QTRY_COMPARE_WITH_TIMEOUT(store.paperTitle(kept), QString("Kept Paper"), 10000);
        QTRY_VERIFY_WITH_TIMEOUT(!store.libraryDocuments().isEmpty(), 5000);
        // The same bytes again open the same paper; a repeated download is not kept twice.
        const auto again = directory.filePath("Downloads/paper (1).pdf");
        QVERIFY(QFile::copy(path, again));
        QTRY_COMPARE_WITH_TIMEOUT(store.adoptPdf(QUrl::fromLocalFile(again)), kept, 10000);
        const auto download = store.downloadTarget("paper.pdf", true)["url"].toUrl();
        QVERIFY(download.toLocalFile().startsWith(store.papersFolder() + "/"));
        QVERIFY(download != kept);
        QVERIFY(QFile::copy(path, download.toLocalFile()));
        QCOMPARE(store.adoptPdf(download), kept);
        QVERIFY(!QFileInfo::exists(download.toLocalFile()));
        QCOMPARE(QDir(store.papersFolder()).entryList(QDir::Files).size(), 1);
        // Other downloads still go to the download folder.
        QVERIFY(!store.downloadTarget("data.zip", false)["url"].toUrl().toLocalFile().startsWith(store.papersFolder()));

        // A paper added while PDFs were not kept is copied in on request and keeps its ID; the old
        // path still finds it and the original file is untouched.
        QVERIFY(store.setSetting("library.keepPdfs", "0"));
        const auto old = QUrl::fromLocalFile(directory.filePath("old.pdf"));
        writeFixture(old.toLocalFile(), "Old Paper");
        QCOMPARE(store.addDocuments({old}), 1);
        const auto id = store.documentLinkId(old);
        QVERIFY(store.setSetting("library.keepPdfs", "1"));
        QCOMPARE(store.outsidePdfCount(), 1);
        QTRY_VERIFY_WITH_TIMEOUT(!store.busy(), 10000);
        store.copyPdfsIntoLibrary();
        QVERIFY(store.copyingPdfs());
        QTRY_VERIFY_WITH_TIMEOUT(!store.copyingPdfs(), 10000);
        QCOMPARE(store.outsidePdfCount(), 0);
        QVERIFY(QFileInfo::exists(old.toLocalFile()));
        const auto moved = store.resolvedSource(old);
        QVERIFY(moved.toLocalFile().startsWith(store.papersFolder() + "/"));
        QCOMPARE(store.documentLinkId(moved), id);
        QCOMPARE(store.documentLinkId(old), id);
        QCOMPARE(store.libraryDocuments().size(), 2);
        // Two files with the same bytes added together become one paper.
        const auto twin = QUrl::fromLocalFile(directory.filePath("twin.pdf")),
                   twinCopy = QUrl::fromLocalFile(directory.filePath("twin copy.pdf"));
        writeFixture(twin.toLocalFile(), "Twin Paper");
        QVERIFY(QFile::copy(twin.toLocalFile(), twinCopy.toLocalFile()));
        store.addDocuments({twin, twinCopy});
        QTRY_COMPARE_WITH_TIMEOUT(store.libraryDocuments().size(), 3, 5000);
    }
    void keptPdfsFollowTheirFolder()
    {
        // PDFs kept in the data folder move when the PDF folder changes (the move to Documents/Owelk Library/Papers);
        // each paper keeps its ID and the old path still finds it.
        QTemporaryDir directory;
        const auto original = directory.filePath("paper.pdf");
        writeFixture(original, "Moving Paper");
        QUrl kept;
        QString id, error;
        {
            ResearchStore store(directory.filePath("data"));
            QVERIFY2(store.initialize(&error), qPrintable(error));
            QVERIFY(store.setSetting("library.namePdfs", "0"));
            kept = store.adoptPdf(QUrl::fromLocalFile(original));
            QVERIFY(kept.toLocalFile().startsWith(directory.filePath("data/papers/")));
            QVERIFY(store.rememberDocument(kept));
            id = store.documentLinkId(kept);
            QVERIFY(store.setSetting("library.folder", directory.filePath("Documents/Owelk/Papers")));
            QTRY_VERIFY_WITH_TIMEOUT(!store.busy(), 10000);
        }
        ResearchStore store(directory.filePath("data"));
        QVERIFY2(store.initialize(&error), qPrintable(error));
        QCOMPARE(store.papersFolder(), directory.filePath("Documents/Owelk/Papers"));
        const auto moved = store.resolvedSource(kept);
        QCOMPARE(moved, QUrl::fromLocalFile(directory.filePath("Documents/Owelk/Papers/paper.pdf")));
        QVERIFY(QFileInfo::exists(moved.toLocalFile()));
        QVERIFY(!QFileInfo::exists(kept.toLocalFile()));
        QVERIFY(QFileInfo::exists(original));
        QCOMPARE(store.documentLinkId(moved), id);
        QCOMPARE(store.libraryDocuments().size(), 1);
        QCOMPARE(store.libraryDocuments()[0].toMap()["url"].toUrl(), moved);
    }
    void droppedPdfsMoveIntoThePdfFolder()
    {
        // A PDF dragged onto Owelk (from Downloads, say) moves into the PDF folder and joins the Library;
        // with "Copy" chosen the original stays. Other files are not taken.
        QTemporaryDir directory;
        QVERIFY(QDir().mkpath(directory.filePath("Downloads")));
        const auto first = directory.filePath("Downloads/first paper.pdf"), second = directory.filePath("Downloads/second.pdf");
        writeFixture(first, "Dropped First");
        writeFixture(second, "Dropped Second");
        ResearchStore store(directory.filePath("data"));
        QString error;
        QVERIFY2(store.initialize(&error), qPrintable(error));
        QVERIFY(store.setSetting("library.namePdfs", "0"));
        const auto added
            = store.takePdfs({QUrl::fromLocalFile(first), QUrl::fromLocalFile(directory.filePath("Downloads/notes.txt"))});
        QCOMPARE(added.size(), 1);
        QCOMPARE(added[0].toUrl().toLocalFile(), store.papersFolder() + "/first paper.pdf");
        QVERIFY(QFileInfo::exists(added[0].toUrl().toLocalFile()));
        QVERIFY(!QFileInfo::exists(first));
        QCOMPARE(store.libraryDocuments().size(), 1);
        QVERIFY(store.setSetting("library.dropMoves", "0"));
        const auto copied = store.takePdfs({QUrl::fromLocalFile(second)});
        QCOMPARE(copied.size(), 1);
        QVERIFY(copied[0].toUrl().toLocalFile().startsWith(store.papersFolder() + "/"));
        QVERIFY(QFileInfo::exists(second));
        QCOMPARE(store.libraryDocuments().size(), 2);
        QVERIFY(store.isFolder(QUrl::fromLocalFile(directory.filePath("Downloads"))));
        QVERIFY(!store.isFolder(copied[0].toUrl()));
        QTRY_VERIFY_WITH_TIMEOUT(!store.busy(), 10000);
    }
    void aChosenPdfFolderTakesTheKeptPdfsAlong()
    {
        // Settings › Data › PDF folder: the kept PDFs move to the chosen folder, each paper keeping its ID
        // (the old path still finds it); new PDFs go there, and the choice holds after a restart.
        QTemporaryDir directory;
        const auto original = directory.filePath("paper.pdf"), folder = directory.filePath("명현만 간장게장");
        writeFixture(original, "Folder Paper");
        QUrl kept;
        QString id, error;
        {
            ResearchStore store(directory.filePath("data"));
            QVERIFY2(store.initialize(&error), qPrintable(error));
            QVERIFY(store.setSetting("library.namePdfs", "0"));
            kept = store.adoptPdf(QUrl::fromLocalFile(original));
            QVERIFY(kept.toLocalFile().startsWith(store.papersFolder() + "/"));
            QVERIFY(store.rememberDocument(kept));
            id = store.documentLinkId(kept);
            QSignalSpy relinked(&store, &ResearchStore::sourceRelinked);
            QVERIFY(!store.choosePapersFolder(QUrl::fromLocalFile(directory.filePath("data"))));
            QVERIFY(store.choosePapersFolder(QUrl::fromLocalFile(folder)));
            QTRY_VERIFY_WITH_TIMEOUT(!store.copyingPdfs(), 10000);
            const auto moved = QUrl::fromLocalFile(folder + "/paper.pdf");
            QCOMPARE(store.papersFolder(), folder);
            QCOMPARE(store.resolvedSource(kept), moved);
            QVERIFY(QFileInfo::exists(moved.toLocalFile()));
            QVERIFY(!QFileInfo::exists(kept.toLocalFile()));
            QVERIFY(QFileInfo::exists(original));
            QCOMPARE(store.documentLinkId(moved), id);
            QCOMPARE(relinked.size(), 1);
            const auto next = directory.filePath("next.pdf");
            writeFixture(next, "Next Paper");
            QVERIFY(store.adoptPdf(QUrl::fromLocalFile(next)).toLocalFile().startsWith(folder + "/"));
            QTRY_VERIFY_WITH_TIMEOUT(!store.busy(), 10000);
        }
        ResearchStore store(directory.filePath("data"));
        QVERIFY2(store.initialize(&error), qPrintable(error));
        QCOMPARE(store.papersFolder(), folder);
        QCOMPARE(store.documentLinkId(store.resolvedSource(kept)), id);
    }
    void namedAfterTheirPapers()
    {
        // Kept PDFs take "Author et al. - Year - Title.pdf" once their details are known or edited, each paper keeping
        // its ID (the old path still finds it). A paper open in a tab for a while waits for the next start.
        QTemporaryDir directory;
        const auto first = directory.filePath("2305.01234v2.pdf"), second = directory.filePath("s41586-023.pdf");
        writeFixture(first, "Untitled One");
        writeFixture(second, "Untitled Two");
        QUrl kept, open;
        QString id, error;
        {
            ResearchStore store(directory.filePath("data"));
            QVERIFY2(store.initialize(&error), qPrintable(error));
            kept = store.adoptPdf(QUrl::fromLocalFile(first));
            open = store.adoptPdf(QUrl::fromLocalFile(second));
            QVERIFY(store.rememberDocument(kept));
            QVERIFY(store.rememberDocument(open));
            id = store.documentLinkId(kept);
            QTRY_VERIFY_WITH_TIMEOUT(!store.busy(), 10000);
            // The second has been open in a tab for an hour.
            {
                WorkerConnection db(store.dataDirectory() + "/owelk.sqlite3", false);
                QSqlQuery old(db.db);
                QVERIFY(old.exec("UPDATE documents SET added_at='2026-01-01T00:00:00.000Z' WHERE url='" + open.toString() + "'"));
            }
            QVariantMap tab{{"id", "t1"}, {"source", open.toString()}, {"position", QVariantMap{{"page", 0}}}};
            QVariantMap group{{"id", "g1"}, {"kind", "group"}, {"tabs", QVariantList{tab}}, {"activeTab", "t1"}};
            QVERIFY(store.saveSession({{"version", 2}, {"tree", group}, {"activeGroup", "g1"}}));
            QSignalSpy relinked(&store, &ResearchStore::sourceRelinked);
            QVERIFY(store.updateDocumentDetails(kept, {{"title", "Attention: All You Need"},
                                                         {"authors", "Ashish Vaswani, Noam Shazeer"}, {"year", "2017"}}));
            QVERIFY(store.updateDocumentDetails(open, {{"title", "Open Paper"}, {"authors", "Ada Lovelace"}, {"year", "1843"}}));
            const auto named = QUrl::fromLocalFile(store.papersFolder() + "/Vaswani et al. - 2017 - Attention - All You Need.pdf");
            QTRY_COMPARE_WITH_TIMEOUT(store.resolvedSource(kept), named, 10000);
            QVERIFY(QFileInfo::exists(named.toLocalFile()));
            QVERIFY(!QFileInfo::exists(kept.toLocalFile()));
            QVERIFY(QFileInfo::exists(first)); // The original outside the PDF folder is untouched.
            QCOMPARE(store.documentLinkId(named), id);
            QCOMPARE(relinked.size(), 1);
            QCOMPARE(store.resolvedSource(open), open); // Open for a while: it waits.
            // Named once: another pass changes nothing.
            store.namePdfFiles();
            QCOMPARE(relinked.size(), 1);
            QTRY_VERIFY_WITH_TIMEOUT(!store.busy(), 10000);
        }
        // At the next start the open paper takes its name too, and the saved tab follows it.
        ResearchStore store(directory.filePath("data"));
        QVERIFY2(store.initialize(&error), qPrintable(error));
        const auto later = QUrl::fromLocalFile(store.papersFolder() + "/Lovelace - 1843 - Open Paper.pdf");
        QCOMPARE(store.resolvedSource(open), later);
        const auto tree = store.session()["tree"].toMap();
        QCOMPARE(tree["tabs"].toList().value(0).toMap()["source"].toString(), later.toString());
        // Turned off, nothing is renamed.
        QVERIFY(store.setSetting("library.namePdfs", "0"));
        QVERIFY(store.updateDocumentDetails(later, {{"title", "Renamed Again"}}));
        store.namePdfFiles();
        QCOMPARE(store.resolvedSource(open), later);
        QTRY_VERIFY_WITH_TIMEOUT(!store.busy(), 10000);
        // Renamed by hand (a paper's menu, a Library selection, Settings › Data): at once, by the same parts
        // even with naming off. A file outside the PDF folder is never Owelk's to rename.
        QVERIFY(store.keptByOwelk(later));
        QVERIFY(!store.keptByOwelk(QUrl::fromLocalFile(first)));
        QSignalSpy relinked(&store, &ResearchStore::sourceRelinked);
        QCOMPARE(store.renamePapersToTitles({later, QUrl::fromLocalFile(first)}), 1);
        const auto byHand = QUrl::fromLocalFile(store.papersFolder() + "/Renamed Again.pdf");
        QCOMPARE(store.resolvedSource(open), byHand);
        QVERIFY(QFileInfo::exists(byHand.toLocalFile()));
        QVERIFY(QFileInfo::exists(first));
        QCOMPARE(relinked.size(), 1);
        QSignalSpy said(&store, &ResearchStore::message);
        QCOMPARE(store.renamePapersToTitles({byHand}), 0); // Already so named, and it says so.
        QCOMPARE(said.last().at(0).toString(), QString("The PDF already has this name."));
        // With naming on, by hand gives the full name too.
        QVERIFY(store.updateDocumentDetails(byHand, {{"title", "Renamed Again"}, {"authors", "Ada Lovelace"}, {"year", "1843"}}));
        QVERIFY(store.setSetting("library.namePdfs", "1"));
        QCOMPARE(store.renamePapersToTitles({byHand}), 1);
        const auto full = QUrl::fromLocalFile(store.papersFolder() + "/Lovelace - 1843 - Renamed Again.pdf");
        QCOMPARE(store.resolvedSource(open), full);
        QTRY_VERIFY_WITH_TIMEOUT(!store.busy(), 10000);
        // Owelk shows the paper by the same parts (the title as written), everywhere it names it; its file
        // follows a change of parts (this one is open in a tab, so by hand here).
        QVERIFY(store.updateDocumentDetails(full, {{"title", "Radar: Odometry at Night"}, {"authors", "Ada Lovelace, Alan Turing"}, {"year", "1843"}}));
        QCOMPARE(store.displayName(full), QString("Lovelace et al. - 1843 - Radar: Odometry at Night"));
        const auto rows = store.libraryDocuments();
        QVERIFY(std::any_of(rows.cbegin(), rows.cend(), [&](const QVariant &row) {
            return row.toMap()["name"].toString() == "Lovelace et al. - 1843 - Radar: Odometry at Night";
        }));
        QVERIFY(store.setSetting("pdfNames.parts", "title,-author,-year,-arxiv"));
        QCOMPARE(store.displayName(open), QString("Radar: Odometry at Night"));
        QCOMPARE(store.renamePapersToTitles({open}), 1);
        const auto radar = QUrl::fromLocalFile(store.papersFolder() + "/Radar - Odometry at Night.pdf");
        QCOMPARE(store.resolvedSource(open), radar);
        // A twin by name: "Name (1)" beside "Name" stays so, run after run, by hand or not.
        writeFixture(directory.filePath("twin.pdf"), "Twin Copy");
        const auto twin = store.adoptPdf(QUrl::fromLocalFile(directory.filePath("twin.pdf")));
        QVERIFY(store.rememberDocument(twin));
        QVERIFY(store.updateDocumentDetails(twin, {{"title", "Radar: Odometry at Night"}}));
        QCOMPARE(store.renamePapersToTitles({twin}), 1);
        const auto numbered = QUrl::fromLocalFile(store.papersFolder() + "/Radar - Odometry at Night (1).pdf");
        QCOMPARE(store.resolvedSource(twin), numbered);
        for (int run = 0; run < 2; ++run) {
            QCOMPARE(store.renamePapersToTitles({radar, numbered}), 0);
            QCOMPARE(said.last().at(0).toString(), QString("Every PDF already has this name."));
            QVERIFY(store.setSetting("library.namePdfs", "1"));
            store.namePdfFiles(true);
            QCOMPARE(store.resolvedSource(twin), numbered);
            QCOMPARE(store.resolvedSource(open), radar);
        }
        QVERIFY(store.setSetting("pdfNames.parts", ""));
        QTRY_VERIFY_WITH_TIMEOUT(!store.busy(), 10000);
    }
    void addedPdfsAreCheckedForPapersAlreadyKept()
    {
        // Before anything moves, each PDF (and each one in an added folder) is checked against the Library:
        // the same file, or the same paper by DOI, arXiv ID or title. The Library's own file is no duplicate.
        QTemporaryDir directory;
        ResearchStore store(directory.filePath("data"));
        QString error;
        QVERIFY2(store.initialize(&error), qPrintable(error));
        QVERIFY(store.setSetting("library.namePdfs", "0"));
        const auto title = QStringLiteral("Occupancy Grids for Legged Robots Walking Outdoors");
        writeFixture(directory.filePath("kept.pdf"), title);
        const auto taken = store.takePdfs({QUrl::fromLocalFile(directory.filePath("kept.pdf"))});
        QCOMPARE(taken.size(), 1);
        const auto kept = taken[0].toUrl();
        QVERIFY(store.updateDocumentDetails(kept, {{"title", title}, {"doi", "10.1000/owelk.42"}, {"arxiv", "2401.01234v2"}}));
        QVERIFY(QDir().mkpath(directory.filePath("Downloads/sub")));
        const auto at = [&](const QString &name) { return directory.filePath("Downloads/" + name); };
        QVERIFY(QFile::copy(kept.toLocalFile(), at("same bytes.pdf")));
        writeFixture(at("sub/same title.pdf"), title, 9);
        writeFixture(at("same doi.pdf"), "Another Version doi:10.1000/OWELK.42", 3);
        writeFixture(at("same arxiv.pdf"), "Preprint arXiv:2401.01234v1", 4);
        writeFixture(at("new paper.pdf"), "Something Entirely Different Here", 5);
        writeFixture(at(".hidden.pdf"), "Hidden Paper Title Here", 2);
        QSignalSpy inspected(&store, &ResearchStore::pdfsInspected);
        QSignalSpy tasks(&store, &ResearchStore::tasksChanged);
        const int request = store.inspectPdfs({QUrl::fromLocalFile(directory.filePath("Downloads")), kept});
        // While it runs it is in the status bar's progress, counting the PDFs checked; gone once done.
        QCOMPARE(store.tasks().size(), 1);
        QVERIFY(store.tasks()[0].toMap()["id"].toString().startsWith("inspect:"));
        QTRY_COMPARE_WITH_TIMEOUT(inspected.size(), 1, 20000);
        QVERIFY(store.tasks().isEmpty());
        QVERIFY(tasks.size() >= 3); // Started, checked some, finished.
        QCOMPARE(inspected[0][0].toInt(), request);
        QHash<QString, QVariantMap> byName;
        for (const auto &value : inspected[0][1].toList()) byName.insert(value.toMap()["name"].toString(), value.toMap());
        QCOMPARE(byName.size(), 6);
        QVERIFY(!byName.contains(".hidden.pdf"));
        QCOMPARE(byName["same bytes.pdf"]["reason"].toString(), QString("file"));
        QCOMPARE(byName["same doi.pdf"]["reason"].toString(), QString("doi"));
        QCOMPARE(byName["same arxiv.pdf"]["reason"].toString(), QString("arxiv"));
        QCOMPARE(byName["same title.pdf"]["reason"].toString(), QString("title"));
        QCOMPARE(byName["same title.pdf"]["relativeDir"].toString(), QString("sub"));
        QCOMPARE(byName["same bytes.pdf"]["existingName"].toString(), QFileInfo(kept.toLocalFile()).fileName());
        QCOMPARE(byName["same bytes.pdf"]["existing"].toUrl(), kept);
        QVERIFY(!byName["new paper.pdf"]["duplicate"].toBool());
        QVERIFY(!byName[QFileInfo(kept.toLocalFile()).fileName()]["duplicate"].toBool());
        // Added anyway, the same bytes become a paper of their own (moved in like any added PDF), and a
        // folder can become collections.
        auto same = byName["same bytes.pdf"];
        same.insert("separate", true);
        const auto added = store.takePdfs({same, byName["new paper.pdf"], byName["same title.pdf"]},
            {{"foldersAsCollections", true}});
        QCOMPARE(added.size(), 3);
        QVERIFY(!added.contains(kept));
        QVERIFY(!QFileInfo::exists(at("same bytes.pdf")));
        QCOMPARE(store.libraryDocuments().size(), 4);
        const auto downloads = store.collections();
        QVERIFY(std::any_of(downloads.begin(), downloads.end(), [](const QVariant &c) { return c.toMap()["name"] == "sub"; }));
        // A download nobody needs goes to the Trash; a file a paper uses does not.
        QVERIFY(!store.discardDownload(kept));
        const auto stray = QUrl::fromLocalFile(store.papersFolder() + "/stray.pdf");
        writeFixture(stray.toLocalFile(), "Stray Download Title Here", 2);
        QVERIFY(store.discardDownload(stray));
        QVERIFY(!QFileInfo::exists(stray.toLocalFile()));
        QTRY_VERIFY_WITH_TIMEOUT(!store.busy(), 10000);
    }
    void deletedPapersWaitInTheTrash()
    {
        QTemporaryDir directory;
        const auto a = QUrl::fromLocalFile(directory.filePath("a.pdf")),
                   b = QUrl::fromLocalFile(directory.filePath("b.pdf"));
        writeFixture(a.toLocalFile(), "Paper A");
        writeFixture(b.toLocalFile(), "Paper B");
        ResearchStore store(directory.filePath("data"));
        QString error;
        QVERIFY2(store.initialize(&error), qPrintable(error));
        QVERIFY(store.setSetting("library.keepPdfs", "0")); // Files outside Owelk's folder are never touched.
        const auto topic = store.createCollection("Topic");
        QCOMPARE(store.addDocuments({a, b}, topic), 2);
        const auto region = markRegion(store, a);
        QVERIFY(!region.isEmpty());
        QSignalSpy deleted(&store, &ResearchStore::papersDeleted);
        // Deleted: out of the Library, still whole in the Trash, back with its collection on Restore.
        QCOMPARE(store.deletePapers({a, b}), 2);
        QCOMPARE(deleted.size(), 1);
        QCOMPARE(store.libraryDocuments().size(), 0);
        QCOMPARE(store.trashCount(), 2);
        QCOMPARE(store.collections()[0].toMap()["count"].toInt(), 0);
        QCOMPARE(store.restorePapers({b}), 1);
        QCOMPARE(store.libraryDocuments({{"collection", topic}}).size(), 1);
        // Opening a deleted paper's file brings it back too.
        QVERIFY(store.deletePapers({b}) == 1 && store.rememberDocument(b));
        QCOMPARE(store.trashCount(), 1);
        // Deleting for good removes the paper with its annotations; its own file outside Owelk stays.
        QCOMPARE(store.purgePapers({a}), 1);
        QCOMPARE(store.trashCount(), 0);
        {
            WorkerConnection db(store.dataDirectory() + "/owelk.sqlite3", true);
            QSqlQuery query(db.db);
            QVERIFY(query.exec("SELECT count(*) FROM highlights") && query.next());
            QCOMPARE(query.value(0).toInt(), 0);
        }
        QVERIFY(QFileInfo::exists(a.toLocalFile()));
        QCOMPARE(store.libraryDocuments().size(), 1);
        // After the chosen days the Trash empties itself; "Never" keeps papers.
        QCOMPARE(store.deletePapers({b}), 1);
        {
            WorkerConnection db(store.dataDirectory() + "/owelk.sqlite3");
            QSqlQuery old(db.db);
            QVERIFY(
                old.exec("UPDATE documents SET trashed_at='2020-01-01T00:00:00.000Z' WHERE trashed_at IS NOT NULL"));
        }
        QVERIFY(store.setSetting("trash.days", "0"));
        store.purgeExpired();
        QCOMPARE(store.trashCount(), 1);
        QVERIFY(store.setSetting("trash.days", "30"));
        store.purgeExpired();
        QCOMPARE(store.trashCount(), 0);
        QVERIFY(QFileInfo::exists(b.toLocalFile()));
    }
    void deletingForGoodStartsThePdfAfresh()
    {
        // Deleting a paper for good takes the PDF's hidden entries with it (a duplicate folded into another, a missing
        // file taken out of the Library): the same PDF added again is a new paper, with nothing of the old one.
        QTemporaryDir directory;
        ResearchStore store(directory.filePath("data"));
        QString error;
        QVERIFY2(store.initialize(&error), qPrintable(error));
        QVERIFY(store.setSetting("library.keepPdfs", "0")); // Files outside Owelk's folder are never touched.
        const auto scalar = [&](const QString &sql) {
            WorkerConnection db(store.dataDirectory() + "/owelk.sqlite3", true);
            QSqlQuery query(db.db);
            return query.exec(sql) && query.next() ? query.value(0) : QVariant();
        };
        const auto paper = QUrl::fromLocalFile(directory.filePath("paper.pdf")),
                   copy = QUrl::fromLocalFile(directory.filePath("copy.pdf")),
                   other = QUrl::fromLocalFile(directory.filePath("other.pdf"));
        writeFixture(paper.toLocalFile(), "Fresh Paper");
        QVERIFY(QFile::copy(paper.toLocalFile(), copy.toLocalFile()));
        writeFixture(other.toLocalFile(), "Other Paper");
        QCOMPARE(store.addDocuments({paper, copy, other}), 3);
        QTRY_COMPARE_WITH_TIMEOUT(scalar("SELECT count(*) FROM documents WHERE sha256=''").toInt(), 0, 10000);
        // The copy marked and then hidden; the paper marked and read.
        QVERIFY(!markRegion(store, copy).isEmpty());
        QCOMPARE(store.removeFromLibrary({copy}), 1);
        QVERIFY(!markRegion(store, paper).isEmpty());
        QVERIFY(store.setReadingState(paper, "read"));
        const auto old = store.documentLinkId(paper);
        // A hidden entry for another PDF is not this paper's.
        QCOMPARE(store.removeFromLibrary({other}), 1);
        QCOMPARE(store.deletePapers({paper}), 1);
        QCOMPARE(store.purgePapers({paper}), 1);
        QCOMPARE(scalar("SELECT count(*) FROM documents").toInt(), 1);
        QCOMPARE(QUrl(scalar("SELECT url FROM documents").toString()), other);
        QCOMPARE(scalar("SELECT count(*) FROM highlights").toInt(), 0);
        QVERIFY(QFileInfo::exists(paper.toLocalFile()) && QFileInfo::exists(copy.toLocalFile()));
        // Opened again: a new paper, unmarked and no longer "read" (this fork marks a paper being opened "reading").
        QVERIFY(store.rememberDocument(copy));
        const auto fresh = store.documentLinkId(copy);
        QVERIFY(!fresh.isEmpty() && fresh != old);
        QVERIFY(scalar("SELECT reading_state FROM documents WHERE id='" + fresh + "'").toString() != QString("read"));
        QCOMPARE(scalar("SELECT count(*) FROM highlights").toInt(), 0);
        QCOMPARE(store.libraryDocuments().size(), 1);
    }
    void deleteForGoodLeavesARestoredPaperAlone()
    {
        QTemporaryDir directory;
        const auto paper = QUrl::fromLocalFile(directory.filePath("paper.pdf"));
        writeFixture(paper.toLocalFile(), "Restored Paper");
        ResearchStore store(directory.filePath("data"));
        QString error;
        QVERIFY2(store.initialize(&error), qPrintable(error));
        QVERIFY(store.setSetting("library.keepPdfs", "0"));
        QCOMPARE(store.addDocuments({paper}), 1);
        QVERIFY(!markRegion(store, paper).isEmpty());
        QCOMPARE(store.deletePapers({paper}), 1);
        // The Trash's confirm dialog keeps the rows it showed; meanwhile the paper is opened, which restores it.
        const auto rows = store.trash();
        QCOMPARE(rows.size(), 1);
        QVERIFY(store.rememberDocument(paper));
        QCOMPARE(store.trashCount(), 0);
        QCOMPARE(store.deleteForGood(rows), 0);
        QCOMPARE(store.purgePapers({paper}), 0);
        QCOMPARE(store.libraryDocuments().size(), 1);
        WorkerConnection db(store.dataDirectory() + "/owelk.sqlite3", true);
        QSqlQuery query(db.db);
        QVERIFY(query.exec("SELECT count(*) FROM highlights") && query.next());
        QCOMPARE(query.value(0).toInt(), 1);
    }
    void aPaperCanBeDeletedWithItsFile()
    {
        QTemporaryDir directory;
        const auto a = QUrl::fromLocalFile(directory.filePath("a.pdf")),
                   b = QUrl::fromLocalFile(directory.filePath("b.pdf")),
                   c = QUrl::fromLocalFile(directory.filePath("c.pdf"));
        writeFixture(a.toLocalFile(), "Paper A");
        writeFixture(b.toLocalFile(), "Paper B");
        writeFixture(c.toLocalFile(), "Paper C");
        ResearchStore store(directory.filePath("data"));
        QString error;
        QVERIFY2(store.initialize(&error), qPrintable(error));
        QVERIFY(store.setSetting("library.keepPdfs", "0")); // The papers are read from the folder they are in.
        QCOMPARE(store.addDocuments({a, b, c}, QString()), 3);
        // Files sent to the system Trash land in a folder here instead.
        const auto bin = directory.filePath("system trash");
        QVERIFY(QDir().mkpath(bin));
        ResearchStore::setFileTrash(
            [bin](const QString &path) { return QFile::rename(path, bin + "/" + QFileInfo(path).fileName()); });
        const auto putBack = qScopeGuard([] { ResearchStore::setFileTrash({}); });
        // The question before it says how many files there are and where.
        const auto plan = store.filesOfPapers({a, b});
        QCOMPARE(plan["papers"].toInt(), 2);
        QCOMPARE(plan["files"].toInt(), 2);
        QCOMPARE(plan["outside"].toInt(), 2);
        QCOMPARE(plan["missing"].toInt(), 0);
        QCOMPARE(plan["folders"].toStringList(),
            QStringList{QDir::toNativeSeparators(QFileInfo(a.toLocalFile()).absolutePath())});
        // Deleting a paper alone never touches its file.
        QCOMPARE(store.deletePapers({c}), 1);
        QVERIFY(QFileInfo::exists(c.toLocalFile()));
        // With its file: the paper waits in Owelk's Trash and the PDF leaves its folder for the system Trash.
        QSignalSpy messages(&store, &ResearchStore::message);
        QCOMPARE(store.deletePapersAndFiles({a}), 1);
        QVERIFY(!QFileInfo::exists(a.toLocalFile()));
        QVERIFY(QFileInfo::exists(bin + "/a.pdf"));
        QVERIFY(QFileInfo::exists(b.toLocalFile())); // Only the chosen paper's file.
        QCOMPARE(store.trashCount(), 2);
        QVERIFY(messages.last()[0].toString().contains("system Trash"));
        // A paper already in the Trash is not deleted again, and its file stays.
        QCOMPARE(store.deletePapersAndFiles({c}), 0);
        QVERIFY(QFileInfo::exists(c.toLocalFile()));
        // Restored without its file: a message says where to look. With the file back the paper has it again.
        messages.clear();
        QCOMPARE(store.restorePapers({a}), 1);
        QCOMPARE(messages.size(), 1);
        QVERIFY(messages.last()[0].toString().contains("system Trash"));
        QVERIFY(!store.paperFileExists(a));
        QVERIFY(QFile::rename(bin + "/a.pdf", a.toLocalFile()));
        QVERIFY(store.paperFileExists(a));
        // A file that cannot be moved stays where it is, and the message says so.
        ResearchStore::setFileTrash([](const QString &) { return false; });
        QCOMPARE(store.deletePapersAndFiles({b}), 1);
        QVERIFY(QFileInfo::exists(b.toLocalFile()));
        QVERIFY(messages.last()[0].toString().contains("could not be moved"));
    }
    void showInFolderSelectsTheFile()
    {
        QTemporaryDir directory;
        ResearchStore store(directory.filePath("data"));
        QString error;
        QVERIFY2(store.initialize(&error), qPrintable(error));
        // What would go to the file manager is collected here instead.
        QList<FileReveal::Target> shown;
        FileReveal::setOpener([&shown](const FileReveal::Target &target) { shown << target; });
        const auto putBack = qScopeGuard([] { FileReveal::setOpener({}); });
        const auto path = directory.filePath("Paper, with a comma.pdf");
        writeFixture(path, "Shown Paper");
        QSignalSpy messages(&store, &ResearchStore::message);
        QVERIFY(store.showInFolder(QUrl::fromLocalFile(path)));
        QCOMPARE(shown.size(), 1);
        QCOMPARE(shown.last().path, QFileInfo(path).absoluteFilePath());
        QVERIFY(shown.last().select);
        QCOMPARE(messages.size(), 0);
        // The file gone (moved or deleted outside Owelk): its folder opens, and a message says so.
        QVERIFY(QFile::remove(path));
        QVERIFY(!store.showInFolder(QUrl::fromLocalFile(path)));
        QCOMPARE(shown.size(), 2);
        QCOMPARE(shown.last().path, QFileInfo(path).absolutePath());
        QVERIFY(!shown.last().select);
        QCOMPARE(messages.size(), 1);
        // The folder gone too (a disk not connected): nothing opens.
        QVERIFY(!store.showInFolder(QUrl::fromLocalFile(directory.filePath("gone/paper.pdf"))));
        QCOMPARE(shown.size(), 2);
        QCOMPARE(messages.size(), 2);
        // A web page is not a file.
        QVERIFY(!store.showInFolder(QUrl("https://example.org/paper.pdf")));
        QCOMPARE(shown.size(), 2);
        QCOMPARE(messages.size(), 2);
    }
    void addRemoveAndRestoreLibraryPapers()
    {
        QTemporaryDir directory;
        ResearchStore store(directory.filePath("data"));
        QString error;
        QVERIFY(store.initialize(&error));
        QVERIFY(store.setSetting("library.keepPdfs", "0")); // Papers read from where they are.
        const auto a = QUrl::fromLocalFile(directory.filePath("a.pdf")),
                   b = QUrl::fromLocalFile(directory.filePath("b.pdf"));
        writeFixture(a.toLocalFile(), "Paper A");
        writeFixture(b.toLocalFile(), "Paper B");
        QFile notes(directory.filePath("notes.txt"));
        QVERIFY(notes.open(QIODevice::WriteOnly));
        notes.write("x");
        notes.close();
        // Added straight into a collection, without opening (not "recent"); other files are skipped.
        const auto topic = store.createCollection("Imported");
        QCOMPARE(store.addDocuments({a, b, QUrl::fromLocalFile(directory.filePath("notes.txt"))}, topic), 2);
        QCOMPARE(store.libraryDocuments({{"collection", topic}}).size(), 2);
        QVERIFY(store.recentDocuments().isEmpty());
        // Removing hides the paper everywhere but keeps the file; opening it again restores it.
        QCOMPARE(store.removeFromLibrary({a}), 1);
        QCOMPARE(store.libraryDocuments({}).size(), 1);
        QCOMPARE(store.libraryDocuments({{"collection", topic}}).size(), 1);
        QVERIFY(QFile::exists(a.toLocalFile()));
        QVERIFY(store.rememberDocument(a));
        QTRY_COMPARE_WITH_TIMEOUT(store.libraryDocuments({}).size(), 2, 2000);
    }
    void unsortedPapersAndCollectionSuggestions()
    {
        QTemporaryDir directory;
        ResearchStore store(directory.filePath("data"));
        QString error;
        QVERIFY(store.initialize(&error));
        const auto radar = QStringLiteral("Radar odometry fuses doppler velocity with inertial gravity estimates. ");
        const auto a = QUrl::fromLocalFile(directory.filePath("a.pdf")),
                   b = QUrl::fromLocalFile(directory.filePath("b.pdf")),
                   c = QUrl::fromLocalFile(directory.filePath("c.pdf"));
        writeTextFixture(a.toLocalFile(), {radar.repeated(6), "Doppler radar odometry under gravity drift."});
        writeTextFixture(
            b.toLocalFile(), {"We study doppler radar odometry and inertial velocity. " + radar.repeated(3)});
        writeTextFixture(
            c.toLocalFile(), {QStringLiteral("Semantic segmentation of indoor furniture scenes. ").repeated(8)});
        for (const auto &url : {a, b, c}) QVERIFY(store.rememberDocument(url));
        QTRY_VERIFY_WITH_TIMEOUT(!qobject_cast<PaperIndex *>(store.paperIndex())->busy(), 20000);
        QCOMPARE(store.unsortedCount(), 3);
        // Several papers go into a collection at once.
        const auto odometry = store.createCollection("Odometry"), scenes = store.createCollection("Scenes");
        QVERIFY(store.setDocumentsCollection({b}, odometry, true));
        QVERIFY(store.setDocumentsCollection({c}, scenes, true));
        QCOMPARE(store.unsortedCount(), 1);
        const auto unsorted = store.libraryDocuments({{"unsorted", true}});
        QCOMPARE(unsorted.size(), 1);
        QCOMPARE(unsorted[0].toMap()["url"].toUrl(), a);
        // The radar paper is like the one in Odometry, not like the furniture one.
        QSignalSpy suggested(&store, &ResearchStore::collectionsSuggested);
        const int request = store.suggestCollections(a);
        QTRY_COMPARE_WITH_TIMEOUT(suggested.size(), 1, 10000);
        QCOMPARE(suggested[0][0].toInt(), request);
        const auto list = suggested[0][2].toList();
        QCOMPARE(list.size(), 1);
        QCOMPARE(list[0].toMap()["id"].toString(), odometry);
        QCOMPARE(list[0].toMap()["name"].toString(), QString("Odometry"));
        // Once filed there, it is no longer suggested (and no longer unsorted).
        QVERIFY(store.setDocumentsCollection({a}, odometry, true));
        QTRY_COMPARE_WITH_TIMEOUT(store.unsortedCount(), 0, 2000);
        store.suggestCollections(a);
        QTRY_COMPARE_WITH_TIMEOUT(suggested.size(), 2, 10000);
        QVERIFY(suggested[1][2].toList().isEmpty());
        QVERIFY(store.setDocumentsCollection({a, b}, odometry, false));
        QCOMPARE(store.unsortedCount(), 2);
    }
    void lockedPdfsWorkOnceTheReaderGivesThePassword()
    {
        qputenv("OWELK_KEYCHAIN_SERVICE",
            ("org.owelk.tests." + QUuid::createUuid().toString(QUuid::WithoutBraces)).toUtf8());
        QTemporaryDir directory;
        const auto path = directory.filePath("locked.pdf");
        QVERIFY(QFile::copy(QStringLiteral(TEST_DATA_DIR) + "/locked.pdf", path));
        const auto source = QUrl::fromLocalFile(path);
        ResearchStore store(directory.filePath("data"));
        QString error;
        QVERIFY(store.initialize(&error));
        auto *index = qobject_cast<PaperIndex *>(store.paperIndex());
        QVERIFY(store.rememberDocument(source));
        QTRY_VERIFY_WITH_TIMEOUT(!index->busy(), 20000);
        const auto state = [&] {
            for (const auto &row : index->documents())
                if (row.toMap()["source"].toUrl() == source) return row.toMap()["state"].toString();
            return QString();
        };
        QCOMPARE(state(), QString("locked"));
        QPdfDocument pdf;
        QCOMPARE(PdfAccess::load(pdf, path), QPdfDocument::Error::IncorrectPassword);
        // The viewer reports the password that opened it: indexing retries and finds the text.
        store.rememberPdfPassword(source, "owelk", false);
        QTRY_COMPARE_WITH_TIMEOUT(state(), QString("ready"), 20000);
        QSignalSpy found(index, &PaperIndex::searchFinished);
        index->search("research finding");
        QVERIFY(found.wait(5000));
        QVERIFY(!found[0][1].toList().isEmpty());
        QPdfDocument reopened;
        QCOMPARE(PdfAccess::load(reopened, path), QPdfDocument::Error::None);
        // Background work such as annotations can open it too.
        QVERIFY(!markRegion(store, source).isEmpty());
        // Remembered in the keyring: a new session finds it there.
        PdfAccess::remember(path, "owelk", true, store.dataDirectory());
        PdfAccess::forget(path);
        QCOMPARE(store.pdfPassword(source), QString());
        PdfAccess::remember(path, "owelk", true, store.dataDirectory());
        QCOMPARE(store.pdfPassword(source), QString("owelk"));
        PdfAccess::forget(path);
        qunsetenv("OWELK_KEYCHAIN_SERVICE");
    }
    void scannedPagesAreReadByOcrWhenTesseractIsInstalled()
    {
        QTemporaryDir directory;
        const auto scanned = QUrl::fromLocalFile(directory.filePath("scan.pdf"));
        // One page with text, two pages that are pictures only.
        writeTextFixture(scanned.toLocalFile(), {"A typed cover page.", "", ""});
        // Without Tesseract the picture pages stay unsearchable.
        qputenv("OWELK_TESSERACT", directory.filePath("missing-tesseract").toUtf8());
        {
            ResearchStore store(directory.filePath("plain"));
            QString error;
            QVERIFY(store.initialize(&error));
            QVERIFY(store.rememberDocument(scanned));
            auto *index = qobject_cast<PaperIndex *>(store.paperIndex());
            QTRY_VERIFY_WITH_TIMEOUT(!index->busy(), 20000);
            QSignalSpy found(index, &PaperIndex::searchFinished);
            index->search("furniture");
            QVERIFY(found.wait(5000));
            QVERIFY(found[0][1].toList().isEmpty());
        }
        qputenv("OWELK_TESSERACT", QByteArray(TEST_SOURCE_DIR) + "/fake_tesseract.py");
        ResearchStore store(directory.filePath("data"));
        QString error;
        QVERIFY(store.initialize(&error));
        QTRY_VERIFY_WITH_TIMEOUT(store.ocrStatus()["languages"].toString() == "eng+kor", 10000);
        QVERIFY(store.ocrStatus()["found"].toBool());
        QVERIFY(store.rememberDocument(scanned));
        auto *index = qobject_cast<PaperIndex *>(store.paperIndex());
        QTRY_VERIFY_WITH_TIMEOUT(!index->busy(), 30000);
        QSignalSpy found(index, &PaperIndex::searchFinished);
        index->searchGrouped("furniture", {}, 0);
        QVERIFY(found.wait(5000));
        int pages = 0;
        for (const auto &row : found[0][1].toList())
            if (row.toMap()["kind"] == "text") {
                QVERIFY(row.toMap()["ocr"].toBool());
                ++pages;
            }
        QCOMPARE(pages, 2);
        // Turned off: no further OCR, and the setting is kept.
        store.setOcr(false, {});
        QVERIFY(!store.ocrStatus()["enabled"].toBool());
        QVERIFY(!index->ocr().enabled());
        qunsetenv("OWELK_TESSERACT");
    }
    void automaticBackupsShareUnchangedFiles()
    {
        QTemporaryDir directory;
        ResearchStore store(directory.filePath("data"));
        QString error;
        QVERIFY2(store.initialize(&error), qPrintable(error));
        const auto images = QDir(store.dataDirectory()).filePath("annotations");
        QVERIFY(QDir().mkpath(images));
        const auto write = [&](const QString &name, const QByteArray &bytes) {
            QFile file(images + "/" + name);
            return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
        };
        const auto links = [](const QString &path) {
            std::error_code error;
            const auto count = std::filesystem::hard_link_count(QFileInfo(path).filesystemFilePath(), error);
            return error ? 0 : int(count);
        };
        const auto read = [](const QString &path) {
            QFile file(path);
            return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
        };
        QVERIFY(write("kept.png", QByteArray(4096, 'a')));
        QVERIFY(write("changed.png", QByteArray(4096, 'b')));

        QSignalSpy done(&store, &ResearchStore::backupFinished);
        store.backUp({});
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 1, 10000);
        QVERIFY(done[0][0].toBool());
        const auto first = done[0][1].toString();
        // The same size with other bytes is a change.
        QVERIFY(write("changed.png", QByteArray(4096, 'c')));
        store.backUp({});
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 2, 10000);
        QVERIFY(done[1][0].toBool());
        const auto second = done[1][1].toString();
        QVERIFY(first != second);

        // The unchanged file is one file on disk for both backups, and never shares with the data folder.
        QCOMPARE(links(second + "/annotations/kept.png"), 2);
        QCOMPARE(links(images + "/kept.png"), 1);
        QCOMPARE(links(second + "/annotations/changed.png"), 1);
        QCOMPARE(read(second + "/annotations/changed.png"), QByteArray(4096, 'c'));
        QCOMPARE(read(first + "/annotations/changed.png"), QByteArray(4096, 'b'));
        // Rotating the older backup out leaves the newer one whole.
        QVERIFY(QDir(first).removeRecursively());
        QCOMPARE(read(second + "/annotations/kept.png"), QByteArray(4096, 'a'));
        QCOMPARE(links(second + "/annotations/kept.png"), 1);

        // A backup to a chosen folder stands alone.
        store.backUp(directory.filePath("chosen"));
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 3, 10000);
        QVERIFY(done[2][0].toBool());
        QCOMPARE(links(done[2][1].toString() + "/annotations/kept.png"), 1);
        QCOMPARE(read(done[2][1].toString() + "/annotations/kept.png"), QByteArray(4096, 'a'));
    }
    void backupRestoreCrashMarkerAndDrafts()
    {
        QTemporaryDir directory;
        const auto data = directory.filePath("data");
        const auto pdf = QUrl::fromLocalFile(directory.filePath("paper.pdf"));
        writeFixture(pdf.toLocalFile());
        QString backupPath, kept, later;
        {
            ResearchStore store(data);
            QString error;
            QVERIFY(store.initialize(&error));
            QVERIFY(!store.recoveredFromCrash());
            kept = store.createNote("Kept", "Written before the backup.");
            // A picture annotation: its file goes into the backup too.
            QImage picture(8, 8, QImage::Format_RGB32);
            picture.fill(Qt::blue);
            QVERIFY(picture.save(directory.filePath("picture.png")));
            QSignalSpy loaded(&store, &ResearchStore::highlightsLoaded),
                saved(&store, &ResearchStore::annotationFinished);
            store.loadHighlights(pdf);
            QTRY_COMPARE_WITH_TIMEOUT(loaded.size(), 1, 10000);
            store.saveAnnotation(pdf, 0,
                {{"kind", "image"}, {"imageSource", QUrl::fromLocalFile(directory.filePath("picture.png")).toString()},
                    {"sha256", loaded.last()[4]},
                    {"rectangles", QVariantList{QVariantMap{{"x", .1}, {"y", .1}, {"width", .3}, {"height", .2}}}}});
            QTRY_COMPARE_WITH_TIMEOUT(saved.size(), 1, 10000);
            QVERIFY(saved.last()[0].toBool());
            QSignalSpy done(&store, &ResearchStore::backupFinished);
            store.backUp(directory.filePath("backups"));
            QTRY_COMPARE_WITH_TIMEOUT(done.size(), 1, 10000);
            QVERIFY2(done[0][0].toBool(), qPrintable(done[0][2].toString()));
            backupPath = done[0][1].toString();
            QVERIFY(QFileInfo::exists(backupPath + "/owelk.sqlite3"));
            QVERIFY(QFileInfo::exists(backupPath + "/owelk-backup.json"));
            QCOMPARE(QDir(backupPath + "/annotations").entryList({"*.png"}).size(), 1);
            QCOMPARE(store.checkBackup(backupPath), QString());
            QVERIFY(!store.checkBackup(directory.path()).isEmpty());
            // Changes after the backup are undone by restoring it (on the next start).
            later = store.createNote("Later", "Written after the backup.");
            QVERIFY(store.scheduleRestore(backupPath));
            // Drafts: kept until saved or discarded.
            QVERIFY(store.saveDraft("note:x", "half a thought"));
            QCOMPARE(store.draft("note:x"), QString("half a thought"));
            store.clearDraft("note:x");
            QCOMPARE(store.draft("note:x"), QString());
        }
        QVERIFY(!QFileInfo::exists(data + "/.running")); // A clean exit removes the marker.
        {
            ResearchStore store(data);
            QString error;
            QVERIFY(store.initialize(&error));
            QVERIFY(store.startupMessage().startsWith("Restored the backup"));
            QVERIFY(!store.note(kept).isEmpty());
            QVERIFY(store.note(later).isEmpty());
            QCOMPARE(QDir(data + "/annotations").entryList({"*.png"}).size(), 1);
            // The previous library was moved aside, not deleted.
            QCOMPARE(QDir(data + "/backups").entryList({"before-restore-*"}, QDir::Dirs).size(), 1);
        }
        // An unexpected exit leaves the marker; the next start notices.
        QFile marker(data + "/.running");
        QVERIFY(marker.open(QIODevice::WriteOnly));
        marker.close();
        ResearchStore store(data);
        QString error;
        QVERIFY(store.initialize(&error));
        QVERIFY(store.recoveredFromCrash());
    }
    void markdownAndBibtexExports()
    {
        QTemporaryDir directory;
        const auto a = QUrl::fromLocalFile(directory.filePath("a.pdf")),
                   b = QUrl::fromLocalFile(directory.filePath("b.pdf"));
        writeFixture(a.toLocalFile(), "Radar & Lidar Odometry");
        writeFixture(b.toLocalFile(), "Radar Mapping");
        ResearchStore store(directory.filePath("data"));
        QString error;
        QVERIFY(store.initialize(&error));
        QVERIFY(store.rememberDocument(a));
        QVERIFY(store.rememberDocument(b));
        QVERIFY(store.updateDocumentDetails(a,
            {{"title", "Radar & Lidar Odometry"}, {"authors", "Ada Kim, Bo Lee"}, {"year", "2025"},
                {"doi", "10.1000/xyz_1"}}));
        QVERIFY(store.updateDocumentDetails(
            b, {{"title", "Radar Mapping"}, {"authors", "Ada Kim"}, {"year", "2025"}, {"arxiv", "2501.01234"}}));
        // Reading notes for paper A: a text box, a marked region with a comment, and a linked note.
        QSignalSpy loaded(&store, &ResearchStore::highlightsLoaded), done(&store, &ResearchStore::annotationFinished);
        store.loadHighlights(a);
        QTRY_COMPARE_WITH_TIMEOUT(loaded.size(), 1, 10000);
        store.saveAnnotation(a, 1,
            {{"kind", "text"}, {"body", "Check the drift term"}, {"color", "#d87797"}, {"sha256", loaded.last()[4]},
                {"rectangles", QVariantList{QVariantMap{{"x", .1}, {"y", .2}, {"width", .3}, {"height", .1}}}}});
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 1, 10000);
        const auto region = markRegion(store, a);
        QVERIFY(store.updateHighlight(region, ResearchStore::defaultAnnotationColor(), "Figure shows drift"));
        const auto note = store.createNote(
            "Odometry plan", "Compare with " + store.markdownLink("document", store.documentLinkId(a)));
        const auto out = directory.filePath("export");
        const auto path = store.exportPaperMarkdown(a, out);
        QVERIFY(QFileInfo::exists(path));
        QFile file(path);
        QVERIFY(file.open(QIODevice::ReadOnly));
        const auto markdown = QString::fromUtf8(file.readAll());
        QVERIFY(markdown.startsWith("# Radar & Lidar Odometry"));
        QVERIFY(markdown.contains("Ada Kim, Bo Lee · 2025 · DOI 10.1000/xyz_1"));
        QVERIFY(markdown.contains("- p. 2 · text box"));
        QVERIFY(markdown.contains("> Check the drift term"));
        QVERIFY(markdown.contains("- p. 1 · region"));
        QVERIFY(markdown.contains("> Figure shows drift"));
        QVERIFY(markdown.contains("![p. 1](Radar%20&%20Lidar%20Odometry%20images/"));
        QCOMPARE(QDir(out + "/Radar & Lidar Odometry images").entryList({"*.png"}).size(), 1);
        QVERIFY(markdown.contains("- Odometry plan"));
        // Exporting again never overwrites.
        QVERIFY(store.exportPaperMarkdown(a, out).endsWith("Radar & Lidar Odometry 2.md"));
        // Every note as a file; Owelk-only links become their text.
        QCOMPARE(store.exportNotesMarkdown(directory.filePath("notes")), 1);
        QFile exported(directory.filePath("notes/Odometry plan.md"));
        QVERIFY(exported.open(QIODevice::ReadOnly));
        const auto noteText = QString::fromUtf8(exported.readAll());
        QVERIFY(noteText.startsWith("# Odometry plan"));
        QVERIFY(!noteText.contains("owelk://"));
        QVERIFY(!note.isEmpty());
        // BibTeX: escaped, "and"-joined authors, unique keys, DOI as article, arXiv as preprint.
        const auto bib = store.bibtex({a.toString(), b.toString(), b.toString()});
        QVERIFY(bib.contains("@article{kim2025radar,"));
        QVERIFY(bib.contains("title = {Radar \\& Lidar Odometry}"));
        QVERIFY(bib.contains("author = {Ada Kim and Bo Lee}"));
        QVERIFY(bib.contains("doi = {10.1000/xyz\\_1}"));
        QVERIFY(bib.contains("@misc{kim2025radara,"));
        QVERIFY(bib.contains("eprint = {2501.01234}"));
        QVERIFY(bib.contains("@misc{kim2025radarb,"));
        QVERIFY(store.exportBibTeX({a.toString()}, directory.filePath("refs.bib")));
        QVERIFY(QFileInfo(directory.filePath("refs.bib")).size() > 50);
    }
    void annotationsHaveOneAnchor()
    {
        QTemporaryDir directory;
        const auto source = QUrl::fromLocalFile(directory.filePath("paper.pdf"));
        writeFixture(source.toLocalFile());
        ResearchStore store(directory.filePath("data"));
        QString error;
        QVERIFY(store.initialize(&error));
        const auto id = markRegion(store, source, 2, QRectF(.1, .2, .3, .1));
        QVERIFY(!id.isEmpty());
        const auto anchor = store.anchor(id);
        QCOMPARE(anchor["documentId"].toString(), store.documentLinkId(source));
        QCOMPARE(anchor["page"].toInt(), 2);
        QCOMPARE(anchor["source"].toUrl(), source);
        QVERIFY(qAbs(anchor["bounds"].toMap()["y"].toDouble() - .2) < 1e-6);
        QVERIFY(!anchor["sha256"].toString().isEmpty());
        QVERIFY(store.anchor("missing").isEmpty());
        // Opening verifies the file, then reveals the place.
        QSignalSpy ready(&store, &ResearchStore::sourceReady);
        store.openHighlight(id);
        QTRY_COMPARE_WITH_TIMEOUT(ready.size(), 1, 10000);
        QCOMPARE(ready[0][0].toUrl(), source);
        QCOMPARE(ready[0][1].toInt(), 2);
        QCOMPARE(ready[0][2].toRectF(), QRectF(.1, .2, .3, .1));
        // A changed file is not revealed; the annotation is kept.
        writeFixture(source.toLocalFile(), "Changed", 4);
        QSignalSpy messages(&store, &ResearchStore::message);
        store.openHighlight(id);
        QTRY_VERIFY_WITH_TIMEOUT(!messages.isEmpty(), 10000);
        QVERIFY(messages.last()[0].toString().contains("changed"));
        QCOMPARE(ready.size(), 1);
        QVERIFY(!store.anchor(id).isEmpty());
    }
    void pathsUseThePlatformForm()
    {
        QTemporaryDir directory;
        ResearchStore store(directory.filePath("data"));
        const auto path = directory.filePath("a folder/paper.pdf");
        const auto url = store.fileUrl(QDir::toNativeSeparators(path));
        QCOMPARE(url, QUrl::fromLocalFile(path));
        QCOMPARE(store.localPath(url), QDir::toNativeSeparators(path));
        QCOMPARE(store.localPath(QUrl("https://arxiv.org/abs/1")), QString("https://arxiv.org/abs/1"));
    }
    void selectionUsesLineRectangles()
    {
        SelectionGeometry geometry;
        const auto glyph = [](qreal x, qreal y, qreal w = 5, qreal h = 10) { return QPolygonF(QRectF(x, y, w, h)); };
        const auto joined = geometry.lineRectangles({glyph(10, 10), glyph(17, 11, 5, 9), glyph(28, 10)});
        QCOMPARE(joined.size(), 1);
        const auto rect = joined.first().toRectF();
        QCOMPARE(rect.x(), 10);
        QCOMPARE(rect.width(), 23);
        QVERIFY(qAbs(rect.top() - 8.2) < .001);
        QVERIFY(qAbs(rect.bottom() - 21.8) < .001);
        const auto separate = geometry.lineRectangles({glyph(10, 10), glyph(17, 10), glyph(200, 10), glyph(10, 30)});
        QCOMPARE(separate.size(), 3);
        const auto closeLines = geometry.lineRectangles({glyph(10, 10), glyph(10, 21)});
        QCOMPARE(closeLines.size(), 2);
        QVERIFY(closeLines[0].toRectF().bottom() <= closeLines[1].toRectF().top());
        QVERIFY(geometry.lineRectangles({}).isEmpty());
        QVERIFY(geometry.lineRectangles({QPolygonF()}).isEmpty());
    }
    void selectionHeightDoesNotFollowSelectedGlyphs()
    {
        SelectionGeometry geometry;
        const QPolygonF small(QRectF(10, 13, 5, 6));
        const QPolygonF capital(QRectF(17, 10, 5, 9));
        const QPolygonF descender(QRectF(24, 13, 5, 9));
        const auto lines = geometry.lineRectangles({small, capital, descender});
        QCOMPARE(lines.size(), 1);
        const auto a = geometry.stableRectangles({small}, lines).first().toRectF();
        const auto ag = geometry.stableRectangles({small, capital, descender}, lines).first().toRectF();
        QCOMPARE(a.top(), ag.top());
        QCOMPARE(a.bottom(), ag.bottom());
        QVERIFY(a.top() < 10);
        QVERIFY(a.bottom() > 22);
        QCOMPARE(a.width(), 5);
    }
    void textBlocksSpanningTwoLinesDoNotDoubleTheHighlight()
    {
        // Some PDFs (GaRLIO, p.2) report page text in blocks spanning two lines; a selected line must keep
        // its own height instead of borrowing the block's.
        SelectionGeometry geometry;
        const QVariantList pageLines{
            QRectF(54, 483, 245, 27), QRectF(54, 483.5, 245, 13.5), QRectF(54, 497.5, 245, 22)};
        const auto selected
            = geometry.stableRectangles({QPolygonF(QRectF(54, 486, 245, 9)), QPolygonF(QRectF(54, 498, 245, 9)),
                                            QPolygonF(QRectF(54, 510, 245, 9))},
                pageLines);
        QCOMPARE(selected.size(), 3);
        for (qsizetype i = 0; i < selected.size(); ++i) {
            const auto rect = selected[i].toRectF();
            QVERIFY2(rect.height() < 14.5, qPrintable(QString::number(rect.height())));
            if (i) QVERIFY(rect.top() >= selected[i - 1].toRectF().bottom() - 1);
        }
    }
    void marginStampDoesNotMergeLines()
    {
        // arXiv prints its identifier rotated in the left margin: one glyph box spanning most of the page.
        SelectionGeometry geometry;
        QList<QPolygonF> page{QPolygonF(QRectF(11, 213, 7, 519))};
        for (int row = 0; row < 20; ++row)
            for (qreal x : {54.0, 320.0}) page.append(QPolygonF(QRectF(x, 220 + row * 10, 240, 8)));
        const auto lines = geometry.lineRectangles(page);
        QCOMPARE(lines.size(), 41);
        int tall = 0;
        for (const auto &line : lines) tall += line.toRectF().height() > 20;
        QCOMPARE(tall, 1);
        // A selection inside one column keeps its own line height.
        const auto selected = geometry.stableRectangles({QPolygonF(QRectF(166, 220, 45, 8))}, lines);
        QCOMPARE(selected.size(), 1);
        QVERIFY(selected.first().toRectF().height() < 12);
    }
    void sessionSurvivesRestart()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QVariantMap expected{{"left",
                                       QVariantMap{{"source", "file:///paper.pdf"},
                                           {"position", QVariantMap{{"page", 4}, {"y", .38}, {"zoom", 1.2}}}}},
            {"split", true}};
        {
            ResearchStore store(directory.path());
            QString error;
            QVERIFY2(store.initialize(&error), qPrintable(error));
            QVERIFY(store.saveSession(expected));
        }
        ResearchStore reopened(directory.path());
        QString error;
        QVERIFY(reopened.initialize(&error));
        QCOMPARE(reopened.session().value("left").toMap().value("position").toMap().value("y").toDouble(), .38);
        QCOMPARE(reopened.session().value("left").toMap().value("position").toMap().value("page").toInt(), 4);
    }

    void folderListingIsReadOnlyAndScoped()
    {
        QTemporaryDir directory;
        QVERIFY(QDir(directory.path()).mkdir("Papers"));
        writeFixture(directory.filePath("sample.PDF"));
        QFile other(directory.filePath("notes.txt"));
        QVERIFY(other.open(QIODevice::WriteOnly));
        other.write("preserved");
        other.close();
        ResearchStore store(directory.filePath("data"));
        QString error;
        QVERIFY(store.initialize(&error));
        QSignalSpy listed(&store, &ResearchStore::folderLoaded);
        const int id = store.listFolder(QUrl::fromLocalFile(directory.path()));
        QTRY_COMPARE_WITH_TIMEOUT(listed.size(), 1, 10000);
        QCOMPARE(listed.first()[0].toInt(), id);
        QVERIFY(listed.first()[3].toString().isEmpty());
        const auto rows = listed.first()[2].toList();
        bool foundPdf = false, foundFolder = false;
        for (const auto &value : rows) {
            const auto row = value.toMap();
            QVERIFY(row["name"].toString() != "notes.txt");
            if (row["name"].toString() == "sample.PDF") foundPdf = true;
            if (row["name"].toString() == "Papers") foundFolder = true;
        }
        QVERIFY(foundPdf && foundFolder);
        QVERIFY(other.open(QIODevice::ReadOnly));
        QCOMPARE(other.readAll(), QByteArray("preserved"));
        store.listFolder(QUrl("https://example.com"));
        QTRY_COMPARE_WITH_TIMEOUT(listed.size(), 2, 10000);
        QVERIFY(!listed.last()[3].toString().isEmpty());
    }
};
QTEST_MAIN(ResearchStoreTest)
#include "ResearchStoreTest.moc"
