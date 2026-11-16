#pragma once

#include <QDateTime>
#include <QHash>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
#include <functional>

class QNetworkAccessManager;
class QNetworkReply;
class QTimer;
class ResearchStore;

// For You: new papers in the fields the reader follows. Topics (words and arXiv categories) are looked up
// on arXiv; followed collections ask Semantic Scholar for papers like theirs (by their arXiv IDs and
// DOIs); followed people (Semantic Scholar authors, found by name) bring their own new papers. Papers found wait until added to the Library (the PDF is downloaded, named and filed) or
// dismissed; papers already in the Library or dismissed are not shown again. Checked when asked and, when
// on, once a day while Owelk runs. Topics, followed collections, the papers found with the AI's reasons and
// what became of them live in the library (foryou_* tables), so they sync; how often and how far back to
// look are settings (forYou.*) of this computer.
class ForYou final : public QObject {
    Q_OBJECT
    // The papers waiting, most relevant first: {id, title, authors, date, year, abstract, arxiv, doi, pdf,
    // hasPdf (a free PDF to fetch), url, source, sourceName, score, why}.
    Q_PROPERTY(QVariantList items READ items NOTIFY changed)
    // Whether a topic, collection, Semantic Scholar author, or OpenAlex researcher/institution is followed.
    Q_PROPERTY(bool configured READ configured NOTIFY settingsChanged)
    Q_PROPERTY(bool checking READ checking NOTIFY checkingChanged)
    // When the last check finished (empty before the first), and what went wrong in it.
    Q_PROPERTY(QDateTime lastChecked READ lastChecked NOTIFY changed)
    Q_PROPERTY(QString problem READ problem NOTIFY changed)
    // Papers being downloaded by Add (their ids).
    Q_PROPERTY(QStringList adding READ adding NOTIFY addingChanged)
    // The AI reading the papers found (Explain), and what went wrong the last time.
    Q_PROPERTY(bool explaining READ explaining NOTIFY explainingChanged)
    Q_PROPERTY(QString aiProblem READ aiProblem NOTIFY changed)
    // The paper whose PDF is coming for a preview (its id), or empty.
    Q_PROPERTY(QString previewing READ previewing NOTIFY previewingChanged)
    Q_PROPERTY(bool hasOpenAlexKey READ hasOpenAlexKey NOTIFY settingsChanged)
    Q_PROPERTY(int entityRetrySeconds READ entityRetrySeconds NOTIFY entitySearchStateChanged)
    Q_PROPERTY(int peopleRetrySeconds READ peopleRetrySeconds NOTIFY peopleSearchStateChanged)
public:
    explicit ForYou(ResearchStore *store, QObject *parent = nullptr);
    QVariantList items() const;
    bool configured() const;
    bool checking() const { return m_checking; }
    QDateTime lastChecked() const { return m_lastChecked; }
    QString problem() const { return m_problem; }
    QStringList adding() const { return m_adding; }
    bool explaining() const { return m_explaining; }
    QString aiProblem() const { return m_aiProblem; }
    QString previewing() const { return m_previewing; }
    // Reads what was found and starts the daily check (a little after launch, then every hour).
    void start();
    // Read again (rows arrived from another computer).
    void reload();

    // Topics: [{id, words, categories, on}]; words and categories are comma-separated.
    Q_INVOKABLE QVariantList topics() const;
    Q_INVOKABLE bool saveTopics(const QVariantList &topics);
    Q_INVOKABLE bool following(const QString &collectionId) const;
    Q_INVOKABLE void follow(const QString &collectionId, bool on);
    // How many of a collection's papers can be looked up (they have an arXiv ID or a DOI).
    Q_INVOKABLE int usablePapers(const QString &collectionId) const;
    // People followed: [{id (a Semantic Scholar author ID), name, detail (affiliation, papers, h-index)}].
    Q_INVOKABLE QVariantList people() const;
    Q_INVOKABLE bool followingPerson(const QString &id) const;
    Q_INVOKABLE void followPerson(const QVariantMap &person, bool on);
    // Researchers by that name (one Semantic Scholar search), up to five closest names: answered by
    // peopleFound(name, [{id, name, detail, papers}], error). Sends only the name.
    Q_INVOKABLE void findPeople(const QString &name);
    // Up to five spelling suggestions, not verified identities. Only the chosen spelling is queried.
    Q_INVOKABLE QStringList peopleSearchSuggestions(const QString &name) const;
    int peopleRetrySeconds() const;
    // Identity details for an existing follow, loaded only when expanded. Cached for this session.
    Q_INVOKABLE void personDetails(const QString &id);
    // OpenAlex identities are separate from existing Semantic Scholar author IDs.
    Q_INVOKABLE QVariantList entities() const;
    Q_INVOKABLE bool followingEntity(const QString &id) const;
    Q_INVOKABLE void followEntity(const QVariantMap &entity, bool on);
    Q_INVOKABLE void findEntities(const QString &name, const QString &kind);
    Q_INVOKABLE QStringList entitySearchSuggestions(const QString &name, const QString &kind) const;
    bool hasOpenAlexKey() const;
    Q_INVOKABLE bool setOpenAlexKey(const QString &key);
    int entityRetrySeconds() const;
    // Where the papers shown came from: [{key, name, count}].
    Q_INVOKABLE QVariantList sources() const;
    Q_INVOKABLE void refresh();
    Q_INVOKABLE void dismiss(const QStringList &ids);
    // Downloads each paper's PDF into the Library (into its collection when it came from one). A paper
    // with no PDF to fetch opens its page instead (webRequested). One paper added alone opens once it is
    // there (addedToLibrary with open); several at once do not.
    Q_INVOKABLE void add(const QStringList &ids);
    // Open in Reader (or in a new tab): the paper is added as Add does and opens once it is in the Library.
    Q_INVOKABLE void open(const QString &id, bool newTab = false);
    // The AI scores the papers not yet explained (0-100, most relevant first) and gives each one sentence on
    // why (score, why), from what is followed. Done after each check when forYou.ai is on.
    Q_INVOKABLE void explain();
    // A paper's PDF to read before deciding: fetched into <data>/foryou-preview (kept a week) and not
    // added to the Library; Add then uses it rather than fetching again. Answered by previewReady(id,
    // file) or previewFailed(id, why).
    Q_INVOKABLE void preview(const QString &id);
    // A paper's page opened (Open Page, Get PDF on Its Page): a PDF of it that then reaches the Library gets
    // Add's details and collection, and the paper leaves the list.
    Q_INVOKABLE void expect(const QString &id);
    // Whether the AI can be asked (set up in Settings › AI, and agreed to).
    Q_INVOKABLE bool aiReady() const;
    Q_INVOKABLE QString aiName() const;

signals:
    void changed();
    void settingsChanged();
    void checkingChanged();
    void addingChanged();
    void explainingChanged();
    void previewingChanged();
    void previewReady(const QString &id, const QUrl &file);
    void previewFailed(const QString &id, const QString &why);
    void webRequested(const QUrl &url);
    // A paper is in the Library now (source: its PDF there); open: it was added alone, to be read now.
    void addedToLibrary(const QString &id, const QUrl &source, bool open, bool newTab);
    void entitiesFound(const QString &name, const QString &kind, const QVariantList &entities, const QString &error);
    void entitySearchStateChanged();
    void peopleFound(const QString &name, const QVariantList &people, const QString &error);
    void peopleSearchStateChanged();
    void personDetailsFound(const QString &id, const QVariantMap &person, const QString &error);

private:
    struct Job {
        QString source, sourceName;
        std::function<void(Job)> run;
    };
    void checkIfDue();
    void runNext();
    void finishCheck();
    void found(const QVariantList &papers, const QString &source, const QString &sourceName);
    void addNext();
    void finishAdd(const QVariantMap &item, const QUrl &file);
    // A PDF's bytes into the Library under the paper's name, then finishAdd.
    bool saveIntoLibrary(const QVariantMap &paper, const QByteArray &bytes);
    QString previewPath(const QString &id) const;
    // The details Add gives a paper (from arXiv or Semantic Scholar), and its collection.
    void finishDetails(const QVariantMap &paper, const QUrl &url);
    QVariantMap item(const QString &id) const;
    void ranked(int request, const QVariantList &ranking, const QString &error);
    // Papers now in the Library (added here, or a PDF got from their page) leave the list.
    void dropKept();
    // What is followed, as text for the AI: topics, and some titles from each followed collection.
    QString interests() const;
    // Most relevant first (papers the AI scored), then newest.
    void sortItems();
    void load();
    bool exec(const QString &sql, const QVariantList &values) const;
    QDateTime since() const;
    QString graphBase() const;
    void cachePerson(const QString &key, const QVariantMap &person);
    void limitPeopleRequests(QNetworkReply *reply);
    void appendOpenAlexJobs(const QDateTime &from, const QDateTime &to, int limit);
    QString openAlexError(QNetworkReply *reply);
    QDateTime m_entityRetryUntil;
    QTimer *m_entityRetryTimer = nullptr;
    int m_entityRequest = 0;
    QPointer<QNetworkReply> m_entityReply;
    QString m_entityLookup;
    ResearchStore *m_store;
    QNetworkAccessManager *m_network = nullptr;
    QHash<QString, QVariantMap> m_personDetails;
    QSet<QString> m_loadingPeople;
    int m_peopleRequest = 0;
    QPointer<QNetworkReply> m_peopleReply;
    QString m_peopleName;
    QDateTime m_peopleRetryUntil;
    QTimer *m_peopleRetryTimer = nullptr;
    struct PeopleSearchCache {
        QDateTime expires;
        QVariantList rows;
    };
    QHash<QString, PeopleSearchCache> m_peopleSearchCache;
    QHash<QString, PeopleSearchCache> m_entitySearchCache;
    QTimer *m_daily = nullptr;
    QTimer *m_libraryCheck = nullptr;
    QVariantList m_items;
    // Papers dismissed or added (here or on another computer): not suggested again.
    QStringList m_handled;
    QDateTime m_lastChecked;
    QString m_problem;
    QStringList m_problems;
    bool m_checking = false;
    QList<Job> m_jobs;
    int m_jobCount = 0;
    QVariantList m_found;
    QStringList m_adding;
    QStringList m_addQueue;
    // Papers added alone, opened once they are in the Library.
    QSet<QString> m_openWhenAdded, m_openInNewTab;
    // Papers Add sent to the browser (the direct download failed), finished when they reach the Library.
    QHash<QString, QVariantMap> m_viaBrowser;
    QString m_previewing;
    QNetworkReply *m_previewReply = nullptr;
    bool m_explaining = false;
    int m_rankRequest = -1;
    QString m_aiProblem;
};

namespace ForYouParse {
// The arXiv search_query for a topic: any of the words (comma-separated phrases) in any of the categories,
// submitted in [from, to].
QString arxivQuery(const QString &words, const QString &categories, const QDateTime &from, const QDateTime &to);
// Papers in an arXiv API answer (Atom) or a Semantic Scholar recommendations answer (JSON).
QVariantList arxivEntries(const QByteArray &atom);
QVariantList recommendations(const QByteArray &json);
QVariantList openAlexWorks(const QByteArray &json);
QVariantList openAlexEntities(const QByteArray &json, const QString &kind);
// The papers of a Semantic Scholar paper batch (POST /paper/batch), unknown ones left out.
QVariantList paperBatch(const QByteArray &json);
// Researchers: {id, name, detail, papers, affiliation, homepage, profileLoaded}.
QVariantList people(const QByteArray &json);
QVariantMap person(const QByteArray &json);
QVariantList closestPeople(QVariantList rows, const QString &name);
// From an author's paper list, the papers dated on or after oldest, newest first, at most limit.
QStringList recentPaperIds(const QByteArray &json, const QDate &oldest, int limit);
// An address a PDF can be fetched from (not a DOI link, which leads to a publisher's page).
bool isPdfAddress(const QString &address);
}
