#pragma once

#include <QDir>
#include <QHash>
#include <QList>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QUrl>
#include <QVariantList>

class QNetworkReply;

// Finding pictures for a picture pet (or the background) without downloading, cropping and choosing them
// by hand: a name or a topic is searched on Wikimedia Commons (photos with an open licence, no key) or,
// with the reader's own free key, on Giphy (GIFs and memes). The results are listed with a thumbnail;
// the ones chosen are downloaded into the data folder and handed over as files (the pet window crops and
// cuts them out as it does any picture). Nothing is kept except what is chosen; every result carries its
// licence or credit.
class PictureSearch : public QObject {
    Q_OBJECT
    // The results of the last search: {id, title, thumb (a file, once downloaded), full, credit, license,
    // page, source ("commons" or "giphy"), animated}.
    Q_PROPERTY(QVariantList results READ results NOTIFY resultsChanged)
    Q_PROPERTY(bool searching READ searching NOTIFY busyChanged)
    Q_PROPERTY(bool fetching READ fetching NOTIFY busyChanged)
    // What went wrong the last time (empty when nothing did).
    Q_PROPERTY(QString problem READ problem NOTIFY problemChanged)
    // The reader's Giphy API key (GIFs and memes are searched only with one).
    Q_PROPERTY(QString giphyKey READ giphyKey WRITE setGiphyKey NOTIFY giphyKeyChanged)

public:
    explicit PictureSearch(const QString &dataDir, QObject *parent = nullptr);

    QVariantList results() const { return m_results; }
    bool searching() const { return m_search != nullptr; }
    bool fetching() const { return m_fetches > 0; }
    QString problem() const { return m_problem; }
    QString giphyKey() const { return m_giphyKey; }
    void setGiphyKey(const QString &key);

    // Where the services are (tests point them at a local server, which also allows plain http).
    void setEndpoints(const QUrl &commons, const QUrl &giphy);

    // "photos" (Wikimedia Commons) or "gifs" (Giphy, needs the key).
    Q_INVOKABLE void search(const QString &query, const QString &source = QStringLiteral("photos"));
    Q_INVOKABLE void clear();
    // Downloads the results at these positions: fetched(files) follows with the ones that came (in order).
    Q_INVOKABLE void fetch(const QVariantList &indices);

    static QVariantList parseCommons(const QByteArray &json);
    static QVariantList parseGiphy(const QByteArray &json);
    static QString plainText(const QString &html);

signals:
    void resultsChanged();
    void busyChanged();
    void problemChanged();
    void giphyKeyChanged();
    void fetched(const QVariantList &files);

private:
    struct Batch {
        QList<QUrl> files;
        int waiting = 0;
    };
    QNetworkReply *get(const QUrl &url);
    bool allowed(const QUrl &url) const;
    QString fileFor(const QUrl &url, const QString &folder, const QByteArray &contentType) const;
    void fail(const QString &why);
    void downloadThumbs(const QString &query, int generation);
    QNetworkAccessManager m_network;
    QString m_dataDir;
    QVariantList m_results;
    QPointer<QNetworkReply> m_search;
    int m_fetches = 0;
    int m_generation = 0;
    QString m_problem, m_giphyKey;
    QUrl m_commons, m_giphy;
    bool m_insecureOk = false;
};
