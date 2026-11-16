#include "ResearchStore.h"
#include "AnnotationImageProvider.h"
#include "DesktopPet.h"
#include "OfficeConverter.h"
#include "PictureSearch.h"
#include "MathImageProvider.h"
#include "SelectionGeometry.h"
#include "Theme.h"
#include "WebAccounts.h"
#include "AppInstance.h"
#include <QFileOpenEvent>
#include <QPainter>
#include "PdfFixture.h"
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickStyle>
#include <QtQml/QQmlExtensionPlugin>
#include <QPdfDocument>
#include <QPdfSelection>
#include <QMouseEvent>
#include <QClipboard>
#include <QGuiApplication>
#include <QPointingDevice>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTemporaryDir>
#include <QDir>
#include <QFile>
#include <QUuid>
#include <QNetworkCookie>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QWebEngineCookieStore>
#include <QtWebEngineQuick/QQuickWebEngineProfile>
#include <QRegularExpression>
#include <QJsonObject>
#include <QJsonDocument>
#include <QJsonArray>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <memory>
#include <QtQuickTest/quicktest.h>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <memory>
#include <QtWebEngineQuick/qtwebenginequickglobal.h>
#include <QtTest/QTest>

Q_IMPORT_QML_PLUGIN(OwelkStylePlugin)

class ReaderSetup : public QObject {
    Q_OBJECT
public:
    // A byte-identical copy of fixture.pdf under a new name, for duplicate detection.
    // Where pose screenshots go: OWELK_PET_SHOTS names a folder to keep them in, else a temporary one.
    Q_INVOKABLE QString petShotsFolder() const
    {
        const auto folder = qEnvironmentVariable("OWELK_PET_SHOTS", m_directory.filePath("pet-shots"));
        QDir().mkpath(folder);
        return folder;
    }
    // Whether nothing is drawn within `border` pixels of the edge of an image (a grab of a window): nothing is
    // cut off by it.
    Q_INVOKABLE bool edgeIsClear(const QImage &image, int border) const
    {
        if (image.isNull()) return false;
        const auto argb = image.convertToFormat(QImage::Format_ARGB32);
        for (int y = 0; y < argb.height(); ++y)
            for (int x = 0; x < argb.width(); ++x) {
                const bool edge = x < border || y < border || x >= argb.width() - border || y >= argb.height() - border;
                if (edge && qAlpha(argb.pixel(x, y)) > 8) return false;
            }
        return true;
    }
    Q_INVOKABLE bool writeText(const QString &path, const QString &text) const
    {
        QFile file(path);
        return file.open(QIODevice::WriteOnly | QIODevice::Truncate) && file.write(text.toUtf8()) >= 0;
    }
    Q_INVOKABLE bool fileExists(const QUrl &url) const { return QFile::exists(url.toLocalFile()); }
    // A picture for the pets on disk: a PNG, cut out (a figure on a transparent ground) or not (a coloured photo
    // of the size given), or, for a name ending in .gif, a two-frame animation.
    Q_INVOKABLE QUrl pictureFixture(const QString &name, int width, int height, bool cutout) const
    {
        const auto path = m_directory.filePath(name);
        // A 20×20 animation on a transparent ground: a 10×10 square at x 2, then at x 8 (both at y 4).
        if (name.startsWith("cut-") && name.endsWith(".gif")) {
            QFile file(path);
            if (file.open(QIODevice::WriteOnly))
                file.write(QByteArray::fromBase64("R0lGODlhFAAUAIEAAAAAAMgeHgAAAAAAACH/"
                                                  "C05FVFNDQVBFMi4wAwEAAAAh+QQJCgAAACwAAAAAFAAUAAAIOQABCBxIsKDBgwgT"
                                                  "KlzIkGCAhxAjKoxIMcDEihAvYrSYcONDjRhBVhRJkaTEjh4bqlzJsqXLlywDAgAh+"
                                                  "QQJCgAAACwIAAQACgAKAIEAAADIHh4AAAAA"
                                                  "AAAIEgADCBxIsKDBgwgTKlzIsGHCgAA7"));
            return QUrl::fromLocalFile(path);
        }
        if (name.endsWith(".gif")) {
            QFile file(path);
            if (file.open(QIODevice::WriteOnly))
                file.write(QByteArray::fromBase64(
                    "R0lGODlhDAAQAIEAAMgeHgAAAAAAAAAAACH/C05FVFNDQVBFMi4wAwEAAAAh+QQJCgAAACwAAAAADAAQAAAIHgADCBxIUCCAgwgT"
                    "KlzIsKHDhxAjSpxIsaLFiw4DAgAh+QQJCgAAACwAAAAADAAQAIEeHsgAAAAAAAAAAAAIHgADCBxIUCCAgwgTKlzIsKHDhxAjSpxI"
                    "saLFiw4DAgA7"));
            return QUrl::fromLocalFile(path);
        }
        QImage image(width, height, QImage::Format_ARGB32);
        image.fill(cutout ? QColor(Qt::transparent) : QColor("#3b6"));
        if (cutout) {
            QPainter painter(&image);
            painter.fillRect(width / 4, height / 8, width / 2, height * 3 / 4, QColor("#c33"));
            // A hole in the middle: still see-through in part once trimmed to what is drawn.
            painter.setCompositionMode(QPainter::CompositionMode_Source);
            painter.fillRect(width * 3 / 8, height * 3 / 8, width / 4, height / 4, Qt::transparent);
        }
        image.save(path);
        return QUrl::fromLocalFile(path);
    }
    // What Finder sends when a PDF is opened with Owelk.
    Q_INVOKABLE void finderOpen(const QUrl &url)
    {
        QFileOpenEvent event(url);
        QCoreApplication::sendEvent(QGuiApplication::instance(), &event);
    }
    // A heavier real PDF for measurements, if OWELK_PERF_PDF names one (copied, never opened in place).
    Q_INVOKABLE QUrl perfFixture(const QString &name)
    {
        const auto from = qEnvironmentVariable("OWELK_PERF_PDF");
        if (from.isEmpty() || !QFile::exists(from)) return QUrl::fromLocalFile(m_directory.filePath("long.pdf"));
        const auto path = m_directory.filePath(name);
        QFile::remove(path);
        QFile::copy(from, path);
        return QUrl::fromLocalFile(path);
    }
    Q_INVOKABLE QUrl copyFixture(const QString &name)
    {
        const auto path = m_directory.filePath(name);
        QFile::remove(path);
        QFile::copy(m_directory.filePath("fixture.pdf"), path);
        return QUrl::fromLocalFile(path);
    }
    // A paper of its own (its own bytes and title), so adding it meets no copy already kept.
    Q_INVOKABLE QUrl uniqueFixture(const QString &name)
    {
        const auto path = m_directory.filePath(name);
        QFile::remove(path);
        writeFixture(path, "Unique Paper " + QUuid::createUuid().toString(QUuid::Id128).left(12));
        return QUrl::fromLocalFile(path);
    }
    Q_INVOKABLE QUrl koreanSearchFixture()
    {
        const auto path = m_directory.filePath("korean-search.pdf");
        if (!QFileInfo::exists(path))
            writeTextFixture(path, {"Radar odometry by Juhyun Kim.", "Machine learning by Kim Ju-hyun."});
        return QUrl::fromLocalFile(path);
    }
    // A web profile's cookie file as Chromium keeps it, with a Google sign-in or without: what WebAccounts
    // reads from it at the start.
    Q_INVOKABLE bool keptGoogleSignIn(bool signedIn)
    {
        const auto folder = m_directory.filePath(signedIn ? "cookies-in" : "cookies-out");
        QDir().mkpath(folder);
        const auto file = folder + "/Cookies";
        QFile::remove(file);
        {
            auto db = QSqlDatabase::addDatabase("QSQLITE", "test-cookies");
            db.setDatabaseName(file);
            if (!db.open()) return false;
            QSqlQuery query(db);
            query.exec("CREATE TABLE cookies(host_key TEXT,name TEXT,path TEXT,expires_utc INTEGER)");
            // Chromium's time: microseconds since 1601.
            const qint64 later = (QDateTime::currentMSecsSinceEpoch() + 86400000LL + 11644473600000LL) * 1000;
            query.exec(QStringLiteral("INSERT INTO cookies VALUES('.youtube.com','LOGIN_INFO','/',%1)").arg(later));
            query.exec(QStringLiteral("INSERT INTO cookies VALUES('example.org','SID','/',%1)").arg(later));
            if (signedIn) query.exec(QStringLiteral("INSERT INTO cookies VALUES('.google.com','SID','/',%1)").arg(later));
            else query.exec("INSERT INTO cookies VALUES('.google.com','SID','/',13000000000000000)"); // Long expired.
            db.close();
        }
        QSqlDatabase::removeDatabase("test-cookies");
        const auto cookies = WebAccounts::googleCookiesIn(file);
        return cookies.size() == 2 && WebAccounts::signedIn(cookies);
    }
    // A cookie in the web tabs' profile, as a site would set it (Google's sign-in, for Settings › Web).
    Q_INVOKABLE void setWebCookie(QObject *profile, const QString &name, const QString &domain, const QUrl &origin)
    {
        auto *quick = qobject_cast<QQuickWebEngineProfile *>(profile);
        if (!quick) return;
        QNetworkCookie cookie(name.toUtf8(), "test");
        cookie.setDomain(domain);
        cookie.setPath("/");
        cookie.setSecure(true);
        cookie.setExpirationDate(QDateTime::currentDateTimeUtc().addDays(1));
        quick->cookieStore()->setCookie(cookie, origin);
    }
    Q_INVOKABLE bool removeFile(const QUrl &url) const { return QFile::remove(url.toLocalFile()); }
    Q_INVOKABLE QVariantMap relinkFixture(bool specialPath = false)
    {
        const auto prefix = m_directory.filePath(
            (specialPath ? "relink paper 한글-" : "relink-") + QUuid::createUuid().toString(QUuid::WithoutBraces));
        const auto old = prefix + "-old.pdf", next = prefix + "-new.pdf", wrong = prefix + "-wrong.pdf";
        QFile::copy(m_directory.filePath("fixture.pdf"), old);
        QFile::copy(old, next);
        QFile::copy(m_directory.filePath("outline.pdf"), wrong);
        return {{"source", QUrl::fromLocalFile(old)}, {"candidate", QUrl::fromLocalFile(next)},
            {"wrong", QUrl::fromLocalFile(wrong)}};
    }
    Q_INVOKABLE void nativePinch(QQuickItem *item, int phase, qreal value, QPointF point)
    {
        if (!item || !item->window()) return;
        auto *window = item->window();
        const auto scene = item->mapToScene(point);
        const auto type = phase == 0 ? Qt::BeginNativeGesture
            : phase == 2             ? Qt::EndNativeGesture
                                     : Qt::ZoomNativeGesture;
        QNativeGestureEvent event(type, &m_trackpad, 2, scene, scene, window->mapToGlobal(scene), value, {}, 1);
        event.setTimestamp(++m_timestamp);
        QCoreApplication::sendEvent(window, &event);
        QCoreApplication::processEvents();
    }
    Q_INVOKABLE QString clipboardText() const { return QGuiApplication::clipboard()->text(); }
    Q_INVOKABLE int cursorShape(QQuickItem *item) const
    {
        return item && item->window() ? item->window()->cursor().shape() : -1;
    }
    Q_INVOKABLE void keyClick(QQuickItem *item, int key, int modifiers = 0)
    {
        if (!item || !item->window()) return;
        item->window()->requestActivate();
        QCoreApplication::processEvents();
        item->forceActiveFocus();
        QTest::keyClick(item->window(), Qt::Key(key), Qt::KeyboardModifiers(modifiers));
    }
    // Exercise input-device filtering inside the offscreen test window only.
    Q_INVOKABLE void pointerDrag(QQuickItem *item, QPointF start, QPointF end, bool trackpad)
    {
        if (!item || !item->window()) return;
        auto *window = item->window();
        const auto *device = trackpad ? &m_trackpad : QPointingDevice::primaryPointingDevice();
        auto send = [&](QEvent::Type type, QPointF point, Qt::MouseButton button, Qt::MouseButtons buttons) {
            const QPointF local = item->mapToScene(point);
            QMouseEvent event(type, local, window->mapToGlobal(local), button, buttons, Qt::NoModifier, device);
            event.setTimestamp(++m_timestamp);
            QCoreApplication::sendEvent(window, &event);
            QCoreApplication::processEvents();
        };
        send(QEvent::MouseButtonPress, start, Qt::LeftButton, Qt::LeftButton);
        for (int step = 1; step <= 20; ++step)
            send(QEvent::MouseMove, start + (end - start) * (step / 20.0), Qt::NoButton, Qt::LeftButton);
        send(QEvent::MouseButtonRelease, end, Qt::LeftButton, Qt::NoButton);
    }
public slots:
    void applicationAvailable()
    {
        QQuickStyle::setStyle("OwelkStyle");
        writeFixture(m_directory.filePath("fixture.pdf"));
        QImage preview(80, 60, QImage::Format_RGB32);
        preview.fill(Qt::blue);
        if (!preview.save(m_directory.filePath("preview 한글 %.png"))) qFatal("Cannot create image fixture");
        writeFixture(m_directory.filePath("long.pdf"), "Long PDF benchmark", 120);
        if (!writeOutlineFixture(m_directory.filePath("outline.pdf"))) qFatal("Cannot create outline fixture");
        if (!writeLinkFixture(m_directory.filePath("links.pdf"))) qFatal("Cannot create link fixture");
        writeReferenceFixture(m_directory.filePath("references.pdf"));
        if (!writeLinkFixture(m_directory.filePath("lost-links.pdf"), true)) qFatal("Cannot create link fixture");
        if (!writeLinkFixture(m_directory.filePath("reference-links.pdf"), false, true))
            qFatal("Cannot create link fixture");
        QDir().mkpath(m_directory.filePath("library/Group"));
        QFile::copy(m_directory.filePath("fixture.pdf"), m_directory.filePath("library/root.pdf"));
        QFile::copy(m_directory.filePath("fixture.pdf"), m_directory.filePath("library/Group/inside.pdf"));
        m_store = new ResearchStore(m_directory.filePath("data"), this);
        QString error;
        if (!m_store->initialize(&error)) qFatal("%s", qPrintable(error));
        // Fixtures open from where they are (keeping copies is covered by the store tests).
        m_store->setSetting("library.keepPdfs", "0");
        m_theme = new Theme(m_store, this);
        qmlRegisterSingletonInstance("Owelk.Ui", 1, 0, "Theme", m_theme);
        m_pet = new DesktopPet(m_store, this);
        qmlRegisterSingletonInstance("Owelk.Ui", 1, 0, "DesktopPet", m_pet);
    }
    void qmlEngineAvailable(QQmlEngine *engine)
    {
        engine->addImageProvider("annotation", new AnnotationImageProvider);
        engine->addImageProvider("math", new MathImageProvider);
        engine->rootContext()->setContextProperty("initialFiles", QVariantList{});
        engine->rootContext()->setContextProperty(
            "fixtureFolder", QUrl::fromLocalFile(m_directory.filePath("library")));
        engine->rootContext()->setContextProperty("selectionGeometry", &m_geometry);
        engine->rootContext()->setContextProperty("testInput", this);
        if (!m_office) m_office = new OfficeConverter(m_directory.filePath("data"), this);
        engine->rootContext()->setContextProperty("officeConverter", m_office);
        if (!m_pictures) m_pictures = new PictureSearch(m_directory.filePath("data"), this);
        engine->rootContext()->setContextProperty("pictureSearch", m_pictures);
        engine->rootContext()->setContextProperty("researchStore", m_store);
        if (!m_instance) {
            // Finder's file-open events, as the app receives them (no local server needed here).
            m_instance = new AppInstance(m_directory.filePath("data"), this);
            QGuiApplication::instance()->installEventFilter(m_instance);
        }
        engine->rootContext()->setContextProperty("appInstance", m_instance);
        if (!m_webAccounts) m_webAccounts = new WebAccounts(this);
        engine->rootContext()->setContextProperty("webAccounts", m_webAccounts);
        engine->rootContext()->setContextProperty(
            "fixtureSource", QUrl::fromLocalFile(m_directory.filePath("fixture.pdf")));
        engine->rootContext()->setContextProperty(
            "fixtureImage", QUrl::fromLocalFile(m_directory.filePath("preview 한글 %.png")));
        engine->rootContext()->setContextProperty(
            "outlineSource", QUrl::fromLocalFile(m_directory.filePath("outline.pdf")));
        engine->rootContext()->setContextProperty("linkSource", QUrl::fromLocalFile(m_directory.filePath("links.pdf")));
        engine->rootContext()->setContextProperty("longSource", QUrl::fromLocalFile(m_directory.filePath("long.pdf")));
        engine->rootContext()->setContextProperty(
            "referenceLinkSource", QUrl::fromLocalFile(m_directory.filePath("reference-links.pdf")));
        engine->rootContext()->setContextProperty(
            "lostLinkSource", QUrl::fromLocalFile(m_directory.filePath("lost-links.pdf")));
        engine->rootContext()->setContextProperty(
            "referenceSource", QUrl::fromLocalFile(m_directory.filePath("references.pdf")));
        {
            // Where "[2]" sits on the first page of the reference fixture, in PDF points.
            QPdfDocument references;
            references.load(m_directory.filePath("references.pdf"));
            const auto text = references.getAllText(0).text();
            engine->rootContext()->setContextProperty(
                "referenceCitation", references.getSelectionAtIndex(0, text.indexOf("[2]"), 3).boundingRectangle());
            engine->rootContext()->setContextProperty("referenceRange",
                references.getSelectionAtIndex(0, text.indexOf(QString::fromUtf8("[1\u20133]")), 5)
                    .boundingRectangle());
            engine->rootContext()->setContextProperty(
                "referenceFigure", references.getSelectionAtIndex(0, text.indexOf("Fig. 2"), 6).boundingRectangle());
            engine->rootContext()->setContextProperty(
                "referenceTable", references.getSelectionAtIndex(0, text.indexOf("Table 1"), 7).boundingRectangle());
        }
        QPdfDocument pdf;
        pdf.load(m_directory.filePath("fixture.pdf"));
        const auto text = pdf.getAllText(0).text();
        const auto line = pdf.getSelectionAtIndex(0, text.indexOf("Research finding"), 45);
        engine->rootContext()->setContextProperty("fixtureTextBounds", line.boundingRectangle());
        const int start = text.indexOf("Research finding") + 1;
        engine->rootContext()->setContextProperty(
            "fixtureLowerBounds", pdf.getSelectionAtIndex(0, start, 6).boundingRectangle());
        engine->rootContext()->setContextProperty(
            "fixtureMixedBounds", pdf.getSelectionAtIndex(0, start, 15).boundingRectangle());
    }
    void cleanupTestCase()
    {
        delete m_store;
        m_store = nullptr;
    }

    // A local web server for web-tab tests: /page.html links to /paper.pdf (the fixture PDF).
    Q_INVOKABLE QUrl webFixture(const QString &path)
    {
        if (!m_web.isListening()) {
            m_web.listen(QHostAddress::LocalHost);
            connect(&m_web, &QTcpServer::newConnection, this, [this] {
                auto *socket = m_web.nextPendingConnection();
                connect(socket, &QTcpSocket::readyRead, socket, [this, socket] {
                    auto request = socket->property("requestBuffer").toByteArray();
                    request += socket->readAll();
                    socket->setProperty("requestBuffer", request);
                    const auto headerEnd = request.indexOf("\r\n\r\n");
                    if (headerEnd < 0) return;
                    int contentLength = 0;
                    const auto headers = QString::fromUtf8(request.left(headerEnd)).split("\r\n");
                    for (const auto &line : headers)
                        if (line.startsWith("Content-Length:", Qt::CaseInsensitive)) {
                            contentLength = line.section(':', 1).trimmed().toInt();
                            break;
                        }
                    if (request.size() < headerEnd + 4 + contentLength) return;
                    const auto head = QString::fromUtf8(request).section("\r\n", 0, 0);
                    QByteArray body, type = "text/html";
                    if (head.contains("POST /api/embed")) {
                        // Ollama-style embeddings where related words share a dimension (meaning search).
                        type = "application/json";
                        const auto input = QJsonDocument::fromJson(request.mid(request.indexOf("\r\n\r\n") + 4))
                                               .object()
                                               .value("input")
                                               .toArray();
                        static const QList<QStringList> concepts{{"occlusion", "hidden", "occluded", "covered"},
                            {"observation", "view", "seen"}, {"context", "surroundings", "scene"}};
                        QJsonArray embeddings;
                        for (const auto &text : input) {
                            QJsonArray vector;
                            const auto words = text.toString().toLower().split(QRegularExpression("\\W+"));
                            for (const auto &related : concepts) {
                                double value = .01;
                                for (const auto &word : words) value += related.contains(word) ? 1 : 0;
                                vector.append(value);
                            }
                            vector.append(.05);
                            embeddings.append(vector);
                        }
                        body = QJsonDocument(QJsonObject{{"embeddings", embeddings}}).toJson(QJsonDocument::Compact);
                    } else if (head.contains("POST /v1/messages")) {
                        // A Claude-style stream for AI panel tests.
                        type = "text/event-stream";
                        // Tab organization prompts get groups back; everything else a fixed answer.
                        const bool grouping = request.contains("Group these tabs");
                        const bool sorting = request.contains("Group these papers");
                        const bool comparing = request.contains("Aspects: ");
                        const bool ranking = request.contains("decide which new papers to read");
                        QList<QByteArray> pieces = grouping
                            ? QList<QByteArray>{"{\\\"groups\\\": [{\\\"name\\\": \\\"Fixture papers\\\", ",
                                  "\\\"tabs\\\": [\\\"t1\\\", \\\"t2\\\"]}]}"}
                            : sorting
                            ? QList<QByteArray>{"{\\\"groups\\\": [{\\\"name\\\": \\\"Occlusion studies\\\", ",
                                  "\\\"papers\\\": [\\\"p1\\\", \\\"p2\\\"]}]}"}
                            : comparing
                            ? QList<QByteArray>{"| Paper | Method |\\n|---|---|\\n", "| One 2020 | occlusion |"}
                            : QList<QByteArray>{"Mock ", "answer about **occlusion**."};
                        // For You: each new paper scored, with a reason.
                        if (ranking)
                            pieces = {"{\\\"papers\\\": [{\\\"id\\\": \\\"p1\\\", \\\"score\\\": 92, ",
                                "\\\"why\\\": \\\"Directly on the odometry you follow.\\\"}]}"};
                        // Asked to rewrite an attached note (or write one): the whole note in Owelk's block.
                        // The latest request comes last in the conversation; earlier ones stay in it.
                        // A reading guide: marks for the fixture paper, one of them not on its page.
                        if (request.contains("Make a reading guide for this paper")) {
                            pieces = {"Read section 1 first.\\n<marks>\\n<mark page=\\\"1\\\" type=\\\"result\\\" "
                                      "quote=\\\"Research finding 1.5: occlusion links observation to context.\\\">"
                                      "It links them, as $x^2$ grows.</mark>\\n",
                                "<mark page=\\\"2\\\" type=\\\"term\\\" quote=\\\"words that are nowhere in this "
                                "paper\\\">Missing.</mark>\\n</marks>"};
                        } else if (request.contains("Write a new note")) {
                            pieces = {"Done.\\n<note_new title=\\\"Fresh note\\\">\\nA fresh ", "note.\\n</note_new>"};
                        } else if (request.contains("Rewrite my note")) {
                            const auto id = QRegularExpression("note id=\\\\\"([^\\\\\"]+)\\\\\"")
                                                .match(QString::fromUtf8(request))
                                                .captured(1);
                            pieces = {
                                "Here it is.\\n<note_update id=\\\"" + id.toUtf8() + "\\\" title=\\\"Rewritten\\\">\\n",
                                "# Rewritten\\n\\nNew body.\\n</note_update>"};
                        }
                        // Answers to questions come with a reasoning summary, as Claude's summarized thinking.
                        if (!grouping && !sorting && !comparing && !ranking)
                            body += "event: content_block_start\ndata: {\"type\":\"content_block_start\","
                                    "\"content_block\":{\"type\":\"thinking\"}}\n\n"
                                    "event: content_block_delta\ndata: {\"type\":\"content_block_delta\",\"delta\":"
                                    "{\"type\":\"thinking_delta\",\"thinking\":\"**Reading the selection**\"}}\n\n";
                        for (const auto &piece : pieces)
                            body += QByteArray(
                                        "event: content_block_delta\ndata: {\"type\":\"content_block_delta\",\"delta\":"
                                        "{\"type\":\"text_delta\",\"text\":\"")
                                + piece + "\"}}\n\n";
                        body += "event: message_stop\ndata: {\"type\":\"message_stop\"}\n\n";
                        // "Take your time": the answer comes after a while, so the panel can move on first.
                        if (request.contains("Take your time")) {
                            const auto reply = "HTTP/1.1 200 OK\r\nContent-Type: " + type
                                + "\r\nConnection: close\r\nContent-Length: " + QByteArray::number(body.size())
                                + "\r\n\r\n" + body;
                            QTimer::singleShot(1500, socket, [socket, reply] {
                                socket->write(reply);
                                socket->disconnectFromHost();
                            });
                            return;
                        }
                    } else if (head.contains("/openalex/authors")) {
                        type = "application/json";
                        body
                            = R"({"results":[{"id":"https://openalex.org/A77","display_name":"Juhyun Kim","works_count":12,"orcid":"https://orcid.org/0000-0001","last_known_institutions":[{"display_name":"Example University"}]}]})";
                    } else if (head.contains("/openalex/institutions")) {
                        type = "application/json";
                        body
                            = R"({"results":[{"id":"https://openalex.org/I88","display_name":"Example University","works_count":500,"country_code":"KR","geo":{"city":"Seoul"},"homepage_url":"https://example.org/university"}]})";
                    } else if (head.contains("/limited-graph/author/search")) {
                        const QByteArray body = R"({"message":"Too Many Requests"})";
                        socket->write("HTTP/1.1 429 Too Many Requests\r\nRetry-After: 2\r\nContent-Type: "
                                      "application/json\r\nConnection: close\r\nContent-Length: "
                            + QByteArray::number(body.size()) + "\r\n\r\n" + body);
                        socket->disconnectFromHost();
                        return;
                    } else if (head.contains("/graph/v1/author/search")) {
                        // Semantic Scholar for For You's people: one researcher by that name.
                        type = "application/json";
                        body = R"({"total":1,"data":[{"authorId":"77","name":"Grace Hopper","affiliations":["Navy"],"homepage":"https://example.org/hopper","paperCount":12,"hIndex":5}]})";
                    } else if (head.contains("/graph/v1/author/")) {
                        type = "application/json";
                        body = QStringLiteral(R"({"data":[{"paperId":"g1","publicationDate":"%1"}]})")
                                   .arg(QDate::currentDate().toString(Qt::ISODate))
                                   .toUtf8();
                    } else if (head.contains("/graph/v1/paper/batch")) {
                        type = "application/json";
                        body = QStringLiteral(R"([{"paperId":"g1","title":"Compilers Today","authors":[{"name":"Grace Hopper"}],"publicationDate":"%1","externalIds":{"DOI":"10.7/compilers"}}])")
                                   .arg(QDate::currentDate().toString(Qt::ISODate))
                                   .toUtf8();
                    } else if (head.contains("/graph/v1/paper/")) {
                        // Semantic Scholar: one reference and two citing papers.
                        type = "application/json";
                        body = head.contains("/references")
                            ? R"({"data":[{"citedPaper":{"paperId":"r1","title":"Cited Work","year":2018,"externalIds":{"ArXiv":"1801.00001"},"citationCount":3}}]})"
                            : R"({"data":[{"citingPaper":{"paperId":"c1","title":"Later Work","year":2024,"citationCount":9}},{"citingPaper":{"paperId":"c2","title":"Another Work","year":2025}}]})";
                    } else if (head.contains("/api/query")) {
                        // arXiv for For You: one new paper today, its PDF the fixture.
                        type = "application/atom+xml";
                        const auto today = QDate::currentDate().toString(Qt::ISODate);
                        body = ("<?xml version=\"1.0\"?><feed xmlns=\"http://www.w3.org/2005/Atom\"><entry>"
                                "<id>http://arxiv.org/abs/2609.01234v1</id><published>"
                            + today
                            + "T08:00:00Z</published><title>Fresh Odometry From arXiv</title><summary>A new "
                              "odometry method.</summary><author><name>Ada Lovelace</name></author><link title=\"pdf\" "
                              "href=\"http://127.0.0.1:"
                            + QString::number(m_web.serverPort()) + "/paper.pdf\"/></entry></feed>")
                                   .toUtf8();
                    } else if (head.contains("/recommendations/v1/papers/")) {
                        // Semantic Scholar for For You: one paper like a followed collection's.
                        type = "application/json";
                        body = QStringLiteral("{\"recommendedPapers\":[{\"paperId\":\"r9\",\"title\":\"Like Your "
                                              "Collection\",\"authors\":[{\"name\":\"Grace Hopper\"}],"
                                              "\"publicationDate\":\"%1\",\"externalIds\":{\"DOI\":\"10.7/like\"}}]}")
                                   .arg(QDate::currentDate().toString(Qt::ISODate))
                                   .toUtf8();
                    } else if (head.contains("/slow.pdf")) {
                        // A large PDF sent in pieces with its size up front, for download progress.
                        QFile pdf(m_directory.filePath("fixture.pdf"));
                        pdf.open(QIODevice::ReadOnly);
                        const auto data = pdf.readAll() + QByteArray(900 * 1024, ' ');
                        socket->write("HTTP/1.1 200 OK\r\nContent-Type: application/pdf\r\nConnection: close\r\n"
                                      "Content-Length: "
                            + QByteArray::number(data.size()) + "\r\n\r\n");
                        auto *timer = new QTimer(socket);
                        auto sent = std::make_shared<qsizetype>(0);
                        connect(timer, &QTimer::timeout, socket, [socket, timer, data, sent] {
                            const auto piece = data.mid(*sent, data.size() / 12 + 1);
                            socket->write(piece);
                            *sent += piece.size();
                            if (*sent >= data.size()) {
                                timer->stop();
                                socket->disconnectFromHost();
                            }
                        });
                        timer->start(120);
                        return;
                    } else if (head.contains("/embed.html")) {
                        // Like IEEE's getPDF.jsp: an HTML page showing the PDF in a frame.
                        body = "<html><head><title>getPDF</title></head><body>"
                               "<iframe id='frame' src='/paper.pdf' width='600' height='400'></iframe></body></html>";
                    } else if (head.contains("/paper.pdf")) {
                        QFile pdf(m_directory.filePath("fixture.pdf"));
                        pdf.open(QIODevice::ReadOnly);
                        body = pdf.readAll();
                        type = "application/pdf";
                    } else
                        body = "<html><head><title>Owelk Test Page</title></head><body><h1>Paper page</h1>"
                               "<a id='pdf' href='/paper.pdf'>PDF</a></body></html>";
                    socket->write("HTTP/1.1 200 OK\r\nContent-Type: " + type
                        + "\r\nConnection: close\r\nContent-Length: " + QByteArray::number(body.size()) + "\r\n\r\n"
                        + body);
                    socket->disconnectFromHost();
                });
            });
        }
        return QUrl(QStringLiteral("http://127.0.0.1:%1%2").arg(m_web.serverPort()).arg(path));
    }
    Q_INVOKABLE QSize imageSize(const QUrl &file) { return QImage(file.toLocalFile()).size(); }
    // A copy of a checked-in test file (tests/data), so tests never change the original.
    Q_INVOKABLE QUrl dataFile(const QString &name)
    {
        const auto target = m_directory.filePath("data-" + name);
        QFile::remove(target);
        QFile::copy(QStringLiteral(QUICK_TEST_SOURCE_DIR) + "/data/" + name, target);
        return QUrl::fromLocalFile(target);
    }
    Q_INVOKABLE QString temporaryFolder(const QString &name)
    {
        QDir().mkpath(m_directory.filePath(name));
        return m_directory.filePath(name);
    }

private:
    QTcpServer m_web;
    SelectionGeometry m_geometry;
    QPointingDevice m_trackpad{"Test trackpad", 42, QInputDevice::DeviceType::TouchPad,
        QPointingDevice::PointerType::Finger, QInputDevice::Capability::Position, 5, 3};
    quint64 m_timestamp = 1000;
    QTemporaryDir m_directory;
    ResearchStore *m_store = nullptr;
    AppInstance *m_instance = nullptr;
    WebAccounts *m_webAccounts = nullptr;
    Theme *m_theme = nullptr;
    DesktopPet *m_pet = nullptr;
    OfficeConverter *m_office = nullptr;
    PictureSearch *m_pictures = nullptr;
};

QUICK_TEST_MAIN_WITH_SETUP(reader_ui, ReaderSetup)
#include "ReaderUiTest.moc"

// QUICK_TEST_MAIN creates the application object; WebEngine must be initialised before that.
static void initializeWebEngine()
{
    QtWebEngineQuick::initialize();
}
Q_CONSTRUCTOR_FUNCTION(initializeWebEngine)
