#include "PictureSearch.h"
#include <QBuffer>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QUrlQuery>
#include <QtTest>

// A local stand-in for the picture services: it answers by path and remembers what it was asked.
class FakeServices : public QObject {
public:
    QTcpServer server;
    QStringList requests;
    QStringList agents;
    QByteArray png;
    FakeServices()
    {
        QImage image(900, 700, QImage::Format_RGB32);
        image.fill(Qt::darkGray);
        QBuffer buffer(&png);
        buffer.open(QIODevice::WriteOnly);
        image.save(&buffer, "PNG");
        server.listen(QHostAddress::LocalHost);
        connect(&server, &QTcpServer::newConnection, this, [this] {
            auto *socket = server.nextPendingConnection();
            auto buffer = std::make_shared<QByteArray>();
            connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
            connect(socket, &QTcpSocket::readyRead, socket, [this, socket, buffer] {
                *buffer += socket->readAll();
                if (!buffer->contains("\r\n\r\n")) return;
                const QString target = QString::fromLatin1(buffer->split(' ').value(1));
                requests << target;
                for (const auto &line : buffer->split('\n'))
                    if (line.toLower().startsWith("user-agent:")) agents << QString::fromLatin1(line.mid(11)).trimmed();
                QByteArray type = "application/json", body;
                int status = 200;
                const QUrl url(target);
                if (url.path() == "/w/api.php") body = commons();
                else if (url.path() == "/giphy") {
                    if (!target.contains("api_key=good")) status = 403;
                    body = giphy();
                } else if (url.path().endsWith(".png") || url.path().contains("px-")) {
                    type = "image/png";
                    body = png;
                } else if (url.path() == "/broken.png") {
                    type = "image/png";
                    body = "not a picture";
                } else status = 404;
                socket->write("HTTP/1.1 " + QByteArray::number(status) + " X\r\nContent-Type: " + type
                    + "\r\nConnection: close\r\nContent-Length: " + QByteArray::number(body.size()) + "\r\n\r\n" + body);
                socket->disconnectFromHost();
            });
        });
    }
    QString base() const { return QString("http://127.0.0.1:%1").arg(server.serverPort()); }
    QByteArray commons() const
    {
        auto page = [&](int index, const QString &name, int width, int height, const QString &mime) {
            return QJsonObject{{"pageid", 100 + index}, {"index", index}, {"title", "File:" + name},
                {"imageinfo", QJsonArray{QJsonObject{{"mime", mime}, {"width", width}, {"height", height},
                    {"url", base() + "/orig/" + name}, {"thumburl", base() + "/thumb/320px-" + name},
                    {"descriptionurl", "https://commons.wikimedia.org/wiki/File:" + name},
                    {"extmetadata", QJsonObject{{"LicenseShortName", QJsonObject{{"value", "CC BY-SA 4.0"}}},
                        {"Artist", QJsonObject{{"value", "<a href=\"x\">Jo &amp; Lee</a>"}}}}}}}}};
        };
        // Out of order on purpose; a tiny picture and an SVG are not wanted.
        return QJsonDocument(QJsonObject{{"query", QJsonObject{{"pages", QJsonObject{
            {"3", page(2, "Second.png", 800, 600, "image/png")},
            {"1", page(1, "First.png", 4000, 3000, "image/png")},
            {"2", page(3, "Tiny.png", 100, 80, "image/png")},
            {"4", page(4, "Drawing.svg", 900, 900, "image/svg+xml")}}}}}}).toJson();
    }
    QByteArray giphy() const
    {
        auto item = [&](const QString &id) {
            return QJsonObject{{"id", id}, {"title", "meme " + id}, {"username", "someone"}, {"url", "https://giphy.com/" + id},
                {"images", QJsonObject{{"fixed_width_small_still", QJsonObject{{"url", base() + "/thumb/" + id + ".png"}}},
                    {"downsized", QJsonObject{{"url", base() + "/gif/" + id + ".png"}}}}}};
        };
        return QJsonDocument(QJsonObject{{"data", QJsonArray{item("a"), item("b")}}}).toJson();
    }
};

class PictureSearchTest : public QObject {
    Q_OBJECT
private slots:
    void parsingKeepsRealPicturesInOrderWithTheirCredit();
    void searchesFindsThumbnailsAndDownloadsTheChosen();
    void gifsNeedTheKeyAndTheRightOne();
    void saysWhatWentWrong();
};

void PictureSearchTest::parsingKeepsRealPicturesInOrderWithTheirCredit()
{
    FakeServices fake;
    const auto rows = PictureSearch::parseCommons(fake.commons());
    QCOMPARE(rows.size(), 2); // the tiny picture and the SVG are left out
    const auto first = rows[0].toMap(), second = rows[1].toMap();
    QCOMPARE(first["title"].toString(), QString("First"));
    QCOMPARE(second["title"].toString(), QString("Second"));
    // A camera original is not fetched: the 1600-pixel copy is.
    QVERIFY(first["full"].toString().contains("/1600px-First.png"));
    QVERIFY(second["full"].toString().contains("/orig/Second.png"));
    QCOMPARE(first["license"].toString(), QString("CC BY-SA 4.0"));
    QCOMPARE(first["credit"].toString(), QString("Jo & Lee")); // markup is not shown
    QCOMPARE(PictureSearch::plainText("<b>A</b> &amp; <i>B</i>\n"), QString("A & B"));
    QVERIFY(PictureSearch::parseCommons("not json").isEmpty());
}

void PictureSearchTest::searchesFindsThumbnailsAndDownloadsTheChosen()
{
    QTemporaryDir dir;
    FakeServices fake;
    PictureSearch search(dir.path());
    search.setEndpoints(QUrl(fake.base() + "/w/api.php"), QUrl(fake.base() + "/giphy"));
    QSignalSpy results(&search, &PictureSearch::resultsChanged);
    search.search(QStringLiteral("  Ronnie   Coleman "));
    QVERIFY(search.searching());
    QTRY_VERIFY(!search.searching());
    QCOMPARE(search.results().size(), 2);
    // The thumbnails come as files, one by one.
    QTRY_VERIFY(search.results()[0].toMap()["thumb"].toString().startsWith("file:") && search.results()[1].toMap()["thumb"].toString().startsWith("file:"));
    QVERIFY(QFileInfo(QUrl(search.results()[0].toMap()["thumb"].toString()).toLocalFile()).size() > 0);
    // The query is cleaned and sent as Commons' search of bitmap files; the client says who it is.
    const auto request = fake.requests.first();
    QVERIFY(QUrlQuery(QUrl(request)).queryItemValue("gsrsearch", QUrl::FullyDecoded) == "Ronnie Coleman filetype:bitmap");
    QVERIFY(fake.agents.first().startsWith("Owelk/"));
    QVERIFY(!fake.agents.first().contains("@"));
    // Downloading the chosen ones hands over files that read as pictures, in the order asked.
    QSignalSpy fetched(&search, &PictureSearch::fetched);
    search.fetch({1, 0, 9});
    QVERIFY(search.fetching());
    QTRY_COMPARE(fetched.count(), 1);
    const auto files = fetched.first().first().toList();
    QCOMPARE(files.size(), 2);
    for (const auto &file : files) {
        QVERIFY(file.toUrl().isLocalFile());
        QVERIFY(QImage(file.toUrl().toLocalFile()).width() > 0);
    }
    QVERIFY(files[0].toUrl() != files[1].toUrl());
    QVERIFY(!search.fetching());
    search.clear();
    QVERIFY(search.results().isEmpty());
}

void PictureSearchTest::gifsNeedTheKeyAndTheRightOne()
{
    QTemporaryDir dir;
    FakeServices fake;
    PictureSearch search(dir.path());
    search.setEndpoints(QUrl(fake.base() + "/w/api.php"), QUrl(fake.base() + "/giphy"));
    search.search("ronnie coleman", "gifs");
    QVERIFY(search.problem().contains("Giphy"));
    QVERIFY(fake.requests.isEmpty()); // nothing is asked without a key
    search.setGiphyKey("  bad ");
    QCOMPARE(search.giphyKey(), QString("bad"));
    search.search("ronnie coleman", "gifs");
    QTRY_VERIFY(search.problem().contains("refused"));
    search.setGiphyKey("good");
    search.search("ronnie coleman", "gifs");
    QTRY_COMPARE(search.results().size(), 2);
    QVERIFY(search.problem().isEmpty());
    const auto row = search.results()[0].toMap();
    QCOMPARE(row["source"].toString(), QString("giphy"));
    QVERIFY(row["animated"].toBool());
    QCOMPARE(row["license"].toString(), QString("GIPHY"));
    // Only family-friendly results are asked for.
    QVERIFY(fake.requests.filter("/giphy").last().contains("rating=pg-13"));
}

void PictureSearchTest::saysWhatWentWrong()
{
    QTemporaryDir dir;
    PictureSearch search(dir.path());
    // Nothing is listening there.
    search.setEndpoints(QUrl("http://127.0.0.1:9/w/api.php"), QUrl("http://127.0.0.1:9/giphy"));
    search.search("anything");
    QTRY_VERIFY(search.problem().contains("could not reach"));
    FakeServices fake;
    search.setEndpoints(QUrl(fake.base() + "/nothing"), QUrl(fake.base() + "/giphy"));
    search.search("anything");
    QTRY_VERIFY(!search.problem().isEmpty() && !search.searching());
    // Plain http is refused outside tests: a result pointing there is never fetched.
    PictureSearch strict(dir.path());
    QSignalSpy fetched(&strict, &PictureSearch::fetched);
    strict.fetch({0});
    QCOMPARE(fetched.count(), 1);
    QVERIFY(fetched.first().first().toList().isEmpty());
}

QTEST_MAIN(PictureSearchTest)
#include "PictureSearchTest.moc"
