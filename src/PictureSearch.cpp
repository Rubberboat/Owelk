#include "PictureSearch.h"
#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QUrlQuery>
#include <algorithm>
#include <memory>

namespace {
constexpr qint64 kMaxPicture = 25 * 1024 * 1024;
constexpr int kResultLimit = 30;
const QStringList kExtensions = {"jpg", "jpeg", "png", "webp", "gif"};
}

PictureSearch::PictureSearch(const QString &dataDir, QObject *parent)
    : QObject(parent),
      m_dataDir(dataDir),
      m_commons(QStringLiteral("https://commons.wikimedia.org/w/api.php")),
      m_giphy(QStringLiteral("https://api.giphy.com/v1/gifs/search"))
{
    m_network.setRedirectPolicy(QNetworkRequest::NoLessSafeRedirectPolicy);
}

void PictureSearch::setEndpoints(const QUrl &commons, const QUrl &giphy)
{
    m_commons = commons;
    m_giphy = giphy;
    m_insecureOk = true;
}

void PictureSearch::setGiphyKey(const QString &key)
{
    const QString trimmed = key.trimmed();
    if (trimmed == m_giphyKey) return;
    m_giphyKey = trimmed;
    emit giphyKeyChanged();
}

QString PictureSearch::plainText(const QString &html)
{
    QString text = html;
    text.remove(QRegularExpression(QStringLiteral("<[^>]*>")));
    text.replace(QStringLiteral("&amp;"), QStringLiteral("&")).replace(QStringLiteral("&quot;"), QStringLiteral("\""));
    text.replace(QStringLiteral("&#039;"), QStringLiteral("'")).replace(QStringLiteral("&lt;"), QStringLiteral("<"));
    text.replace(QStringLiteral("&gt;"), QStringLiteral(">"));
    return text.simplified();
}

QVariantList PictureSearch::parseCommons(const QByteArray &json)
{
    const auto pages = QJsonDocument::fromJson(json).object().value("query").toObject().value("pages").toObject();
    struct Row {
        int index;
        QVariantMap map;
    };
    QList<Row> rows;
    for (auto it = pages.begin(); it != pages.end(); ++it) {
        const auto page = it.value().toObject();
        const auto info = page.value("imageinfo").toArray().first().toObject();
        const QString mime = info.value("mime").toString();
        if (mime != "image/jpeg" && mime != "image/png" && mime != "image/webp" && mime != "image/gif") continue;
        const int width = info.value("width").toInt(), height = info.value("height").toInt();
        if (width < 500 || height < 400) continue; // too small to stand as a face
        const QString thumb = info.value("thumburl").toString();
        QString full = info.value("url").toString();
        // A 1600-pixel copy is enough, and spares downloading a camera original.
        if (width > 1700 && thumb.contains(QStringLiteral("/320px-")) && mime != "image/gif") {
            full = thumb;
            full.replace(QStringLiteral("/320px-"), QStringLiteral("/1600px-"));
        }
        if (full.isEmpty() || thumb.isEmpty()) continue;
        const auto meta = info.value("extmetadata").toObject();
        QVariantMap map;
        map["id"] = page.value("pageid").toInt();
        map["title"] = QString(page.value("title").toString()).remove(QRegularExpression("^File:")).remove(QRegularExpression("\\.[A-Za-z0-9]+$"));
        map["thumbRemote"] = thumb;
        map["thumb"] = QString();
        map["full"] = full;
        map["license"] = plainText(meta.value("LicenseShortName").toObject().value("value").toString());
        map["credit"] = plainText(meta.value("Artist").toObject().value("value").toString());
        map["page"] = info.value("descriptionurl").toString();
        map["source"] = QStringLiteral("commons");
        map["animated"] = mime == "image/gif";
        rows.append({page.value("index").toInt(), map});
    }
    std::stable_sort(rows.begin(), rows.end(), [](const Row &a, const Row &b) { return a.index < b.index; });
    QVariantList out;
    for (const auto &row : rows) out.append(row.map);
    return out;
}

QVariantList PictureSearch::parseGiphy(const QByteArray &json)
{
    QVariantList out;
    for (const auto &value : QJsonDocument::fromJson(json).object().value("data").toArray()) {
        const auto item = value.toObject();
        const auto images = item.value("images").toObject();
        QString thumb = images.value("fixed_width_small_still").toObject().value("url").toString();
        if (thumb.isEmpty()) thumb = images.value("fixed_width_still").toObject().value("url").toString();
        QString full = images.value("downsized").toObject().value("url").toString();
        if (full.isEmpty()) full = images.value("original").toObject().value("url").toString();
        if (thumb.isEmpty() || full.isEmpty()) continue;
        QVariantMap map;
        map["id"] = item.value("id").toString();
        map["title"] = item.value("title").toString();
        map["thumbRemote"] = thumb;
        map["thumb"] = QString();
        map["full"] = full;
        map["license"] = QStringLiteral("GIPHY");
        map["credit"] = item.value("username").toString();
        map["page"] = item.value("url").toString();
        map["source"] = QStringLiteral("giphy");
        map["animated"] = true;
        out.append(map);
    }
    return out;
}

bool PictureSearch::allowed(const QUrl &url) const
{
    return url.scheme() == QLatin1String("https") || (m_insecureOk && url.scheme() == QLatin1String("http"));
}

QNetworkReply *PictureSearch::get(const QUrl &url)
{
    QNetworkRequest request(url);
    // Wikimedia asks automated clients to say who they are; no contact details of the reader go along.
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("Owelk/1.0 (desktop PDF reader; picture search)"));
    request.setTransferTimeout(30000);
    return m_network.get(request);
}

void PictureSearch::fail(const QString &why)
{
    m_problem = why;
    emit problemChanged();
}

void PictureSearch::clear()
{
    ++m_generation;
    if (m_search) m_search->abort();
    m_results.clear();
    m_problem.clear();
    emit resultsChanged();
    emit problemChanged();
}

void PictureSearch::search(const QString &query, const QString &source)
{
    const QString text = query.simplified();
    ++m_generation;
    if (m_search) m_search->abort();
    m_problem.clear();
    m_results.clear();
    emit problemChanged();
    emit resultsChanged();
    QDir(QDir(m_dataDir).filePath("picture-search/thumbs")).removeRecursively();
    if (text.isEmpty()) return;
    const bool gifs = source == QLatin1String("gifs");
    if (gifs && m_giphyKey.isEmpty()) {
        fail(QStringLiteral("GIFs and memes come from Giphy: paste your free Giphy API key (developers.giphy.com) first."));
        return;
    }
    QUrl url = gifs ? m_giphy : m_commons;
    QUrlQuery params;
    if (gifs) {
        params.addQueryItem("api_key", m_giphyKey);
        params.addQueryItem("q", text);
        params.addQueryItem("limit", QString::number(kResultLimit));
        params.addQueryItem("rating", "pg-13");
    } else {
        params.addQueryItem("action", "query");
        params.addQueryItem("format", "json");
        params.addQueryItem("generator", "search");
        params.addQueryItem("gsrnamespace", "6");
        params.addQueryItem("gsrsearch", text + QStringLiteral(" filetype:bitmap"));
        params.addQueryItem("gsrlimit", QString::number(kResultLimit));
        params.addQueryItem("prop", "imageinfo");
        params.addQueryItem("iiprop", "url|size|mime|extmetadata");
        params.addQueryItem("iiurlwidth", "320");
        params.addQueryItem("iiextmetadatafilter", "LicenseShortName|Artist");
    }
    url.setQuery(params);
    const int generation = m_generation;
    m_search = get(url);
    emit busyChanged();
    connect(m_search, &QNetworkReply::finished, this, [this, reply = QPointer<QNetworkReply>(m_search), generation, gifs, text] {
        if (!reply) return;
        const auto body = reply->readAll();
        const auto error = reply->error();
        reply->deleteLater();
        if (generation != m_generation) return; // a newer search took over
        m_search = nullptr;
        emit busyChanged();
        if (error != QNetworkReply::NoError) {
            fail(error == QNetworkReply::AuthenticationRequiredError || error == QNetworkReply::ContentAccessDenied
                    ? QStringLiteral("The picture service refused the request (is the Giphy key right?).")
                    : QStringLiteral("The search could not reach the picture service. Check the connection."));
            return;
        }
        m_results = gifs ? parseGiphy(body) : parseCommons(body);
        if (m_results.isEmpty()) fail(QStringLiteral("Nothing found for “%1”. Try another spelling or name.").arg(text));
        emit resultsChanged();
        downloadThumbs(text, generation);
    });
}

QString PictureSearch::fileFor(const QUrl &url, const QString &folder, const QByteArray &contentType) const
{
    QString ext = QFileInfo(url.path()).suffix().toLower();
    if (!kExtensions.contains(ext)) {
        const QString type = QString::fromLatin1(contentType).toLower();
        ext = type.contains("png") ? "png" : type.contains("gif") ? "gif" : type.contains("webp") ? "webp" : "jpg";
    }
    const QString stem = QString::fromLatin1(QCryptographicHash::hash(url.toEncoded(), QCryptographicHash::Sha1).toHex().left(14));
    return QDir(m_dataDir).filePath(folder + "/" + stem + "." + ext);
}

void PictureSearch::downloadThumbs(const QString &, int generation)
{
    for (int i = 0; i < m_results.size(); ++i) {
        const QUrl remote(m_results.at(i).toMap().value("thumbRemote").toString());
        if (!allowed(remote)) continue;
        auto *reply = get(remote);
        connect(reply, &QNetworkReply::finished, this, [this, reply, i, generation] {
            const auto body = reply->readAll();
            const auto type = reply->header(QNetworkRequest::ContentTypeHeader).toByteArray();
            const bool ok = reply->error() == QNetworkReply::NoError && body.size() < kMaxPicture;
            const QUrl remoteUrl = reply->url();
            reply->deleteLater();
            if (!ok || generation != m_generation || i >= m_results.size()) return;
            const QString path = fileFor(remoteUrl, "picture-search/thumbs", type);
            QDir().mkpath(QFileInfo(path).absolutePath());
            QFile file(path);
            if (!file.open(QIODevice::WriteOnly)) return;
            file.write(body);
            file.close();
            auto row = m_results.at(i).toMap();
            row["thumb"] = QUrl::fromLocalFile(path).toString();
            m_results[i] = row;
            emit resultsChanged();
        });
    }
}

void PictureSearch::fetch(const QVariantList &indices)
{
    // What an earlier fetch brought was copied by whoever took it.
    if (m_fetches == 0) QDir(QDir(m_dataDir).filePath("picture-search/pictures")).removeRecursively();
    auto batch = std::make_shared<Batch>();
    struct Wanted {
        int position;
        QUrl url;
    };
    QList<Wanted> wanted;
    for (const auto &value : indices) {
        const int i = value.toInt();
        if (i < 0 || i >= m_results.size()) continue;
        const QUrl url(m_results.at(i).toMap().value("full").toString());
        if (allowed(url)) wanted.append({int(wanted.size()), url});
    }
    if (wanted.isEmpty()) {
        emit fetched({});
        return;
    }
    batch->files.resize(wanted.size());
    batch->waiting = wanted.size();
    m_fetches += wanted.size();
    emit busyChanged();
    for (const auto &item : wanted) {
        auto *reply = get(item.url);
        // A picture bigger than a camera's JPEG is not wanted: stop as soon as it shows.
        connect(reply, &QNetworkReply::downloadProgress, reply, [reply](qint64 received, qint64 total) {
            if (received > kMaxPicture || total > kMaxPicture) reply->abort();
        });
        connect(reply, &QNetworkReply::finished, this, [this, reply, batch, position = item.position] {
            const auto body = reply->readAll();
            const auto type = reply->header(QNetworkRequest::ContentTypeHeader).toByteArray();
            const bool ok = reply->error() == QNetworkReply::NoError && !body.isEmpty();
            const QUrl remote = reply->url();
            reply->deleteLater();
            if (ok) {
                const QString path = fileFor(remote, "picture-search/pictures", type);
                QDir().mkpath(QFileInfo(path).absolutePath());
                QFile file(path);
                if (file.open(QIODevice::WriteOnly)) {
                    file.write(body);
                    file.close();
                    // Only what reads as a picture is handed over.
                    if (QImageReader(path).canRead()) batch->files[position] = QUrl::fromLocalFile(path);
                    else QFile::remove(path);
                }
            }
            --m_fetches;
            if (--batch->waiting > 0) {
                emit busyChanged();
                return;
            }
            QVariantList files;
            for (const auto &url : std::as_const(batch->files))
                if (url.isValid()) files.append(url);
            if (files.isEmpty()) fail(QStringLiteral("The pictures could not be downloaded."));
            emit busyChanged();
            emit fetched(files);
        });
    }
}
