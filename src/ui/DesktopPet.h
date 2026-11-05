#pragma once

#include <QImage>
#include <QJsonArray>
#include <QObject>
#include <QPoint>
#include <QRect>
#include <QRectF>
#include <QRegion>
#include <QSize>
#include <QUrl>
#include <QVariantList>

class QWindow;
class ResearchStore;

// The desktop pets (QML: DesktopPet): a tuxedo cat drawn in a small window that floats above other apps
// while Owelk runs, and picture pets made from the reader's own pictures (a face for each moment: waiting,
// writing an answer, held, poked ...), up to three of them out at once. Their switches, size and places are
// kept with the settings, their pictures in the data folder (pictures/). Also the background picture
// behind Home and around PDF pages.
class DesktopPet : public QObject {
    Q_OBJECT
    // The pet's name: 알맹이, Allmeng-E in English text.
    Q_PROPERTY(QString name READ name CONSTANT)
    Q_PROPERTY(QString englishName READ englishName CONSTANT)
    // How much faster than real time the pet lives: 1, unless OWELK_PET_PACE says otherwise (to watch it all
    // in a short time).
    Q_PROPERTY(qreal pace READ pace CONSTANT)
    // What it does first when it appears: sit, unless OWELK_PET_FIRST names another (nap, groom ...).
    Q_PROPERTY(QString first READ first CONSTANT)
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY changed)
    // "small", "medium" or "large"; height is the cat's height in points for it.
    Q_PROPERTY(QString size READ size WRITE setSize NOTIFY changed)
    Q_PROPERTY(int height READ height NOTIFY changed)
    // After this many minutes of reading in Owelk the pet suggests a break: 0 (never), 25, 50 or 90.
    Q_PROPERTY(int breakMinutes READ breakMinutes WRITE setBreakMinutes NOTIFY changed)
    // Not on Wayland, where a window can neither stay above others nor say where it goes.
    Q_PROPERTY(bool supported READ supported CONSTANT)
    // The cat tower: "always" (it stands where the user put it) or "sleeping" (it comes there for a nap).
    Q_PROPERTY(QString towerMode READ towerMode WRITE setTowerMode NOTIFY changed)
    // What the tower is: "one", "two" or "three" tiers, or a "hammock".
    Q_PROPERTY(QString towerKind READ towerKind WRITE setTowerKind NOTIFY changed)
    // The screen is locked or asleep, or Owelk is hidden (macOS): the pet stops whatever it does.
    Q_PROPERTY(bool dormant READ dormant WRITE setDormant NOTIFY dormantChanged)
    // The pets, in their order: the cat, then the picture pets made in the Pets window. Each is {id, kind ("cat"
    // or "picture"), name, on, profile (its picture's url, may be empty), pictured (it has a picture to show),
    // faces: {mood: {frames: [{url, aspect (width over height), animated}], mode ("random" or "cycle")}}}.
    Q_PROPERTY(QVariantList pets READ pets NOTIFY petsChanged)
    // The ids of the pets that are out (on and, for a picture pet, with a picture), in order: the first one says
    // things in a bubble; the others show them on their faces only.
    Q_PROPERTY(QStringList petsOut READ petsOut NOTIFY petsChanged)
    Q_PROPERTY(int maxPetsOn READ maxPetsOn CONSTANT)
    // The moments a picture pet has faces for (petMoods()).
    Q_PROPERTY(QStringList moods READ petMoods CONSTANT)
    // The picture files this build reads, as a file dialog filter ("*.png *.jpg ...").
    Q_PROPERTY(QString pictureFilter READ pictureFilter CONSTANT)
    // The background picture behind Home and around PDF pages (empty: none). A cut-out (a picture with a
    // transparent background) stands at the bottom; a photo covers the area, cropped.
    Q_PROPERTY(QUrl backdrop READ backdrop NOTIFY backdropChanged)
    Q_PROPERTY(bool backdropCutout READ backdropCutout NOTIFY backdropChanged)
    Q_PROPERTY(qreal backdropAspect READ backdropAspect NOTIFY backdropChanged)
    // How much of it shows (percent, 5-100), where it stands or which part is kept ("left", "center", "right"),
    // and how tall a cut-out stands (percent of the area's height, 40-100).
    Q_PROPERTY(int backdropStrength READ backdropStrength WRITE setBackdropStrength NOTIFY backdropChanged)
    Q_PROPERTY(QString backdropAlign READ backdropAlign WRITE setBackdropAlign NOTIFY backdropChanged)
    Q_PROPERTY(int backdropScale READ backdropScale WRITE setBackdropScale NOTIFY backdropChanged)
    // Also through PDF pages, under the ink, as strong as around them.
    Q_PROPERTY(bool backdropThroughPages READ backdropThroughPages WRITE setBackdropThroughPages NOTIFY backdropChanged)
    // Photos added as faces are cut out to their subject (macOS 14 and later).
    Q_PROPERTY(bool liftsPhotos READ liftsSubjects CONSTANT)

public:
    explicit DesktopPet(ResearchStore *store = nullptr, QObject *parent = nullptr);

    static QString name() { return QString::fromUtf8("\xec\x95\x8c\xeb\xa7\xb9\xec\x9d\xb4"); }
    static QString englishName() { return QStringLiteral("Allmeng-E"); }
    static qreal pace();
    static QString first();
    bool enabled() const { return m_enabled; }
    void setEnabled(bool on);
    QString size() const { return m_size; }
    void setSize(const QString &size);
    int height() const;
    int breakMinutes() const { return m_breakMinutes; }
    void setBreakMinutes(int minutes);
    static bool supported();
    QString towerKind() const { return m_towerKind; }
    void setTowerKind(const QString &kind);
    QString towerMode() const { return m_towerMode; }
    void setTowerMode(const QString &mode);
    bool dormant() const { return m_dormant; }
    void setDormant(bool dormant);
    QVariantList pets() const;
    QStringList petsOut() const;
    static int maxPetsOn() { return 3; }
    // usual (the rest of the time), think (an answer is being written), talk (saying something), happy (good
    // news), worried (something failed), rest (time for a break), sleepy (nothing for a while), held (dragged),
    // poke (clicked).
    static QStringList petMoods();
    static QString pictureFilter();
    QUrl backdrop() const;
    bool backdropCutout() const { return m_backdropCutout; }
    qreal backdropAspect() const { return m_backdropAspect; }
    int backdropStrength() const { return m_backdropStrength; }
    void setBackdropStrength(int percent);
    QString backdropAlign() const { return m_backdropAlign; }
    void setBackdropAlign(const QString &align);
    int backdropScale() const { return m_backdropScale; }
    void setBackdropScale(int percent);
    bool backdropThroughPages() const { return m_backdropThroughPages; }
    void setBackdropThroughPages(bool on);

    // One pet as in pets (empty when there is none by that id).
    Q_INVOKABLE QVariantMap pet(const QString &id) const;
    // A new picture pet, with no pictures yet; out as soon as it has one, if fewer than three are out. Its id.
    Q_INVOKABLE QString addPet(const QString &name);
    // A picture pet goes, with its pictures (the cat cannot be removed, only turned off).
    Q_INVOKABLE bool removePet(const QString &id);
    Q_INVOKABLE bool renamePet(const QString &id, const QString &name);
    // On or off; false when three are on already.
    Q_INVOKABLE bool setPetOn(const QString &id, bool on);
    // Faces for one of a picture pet's moments, kept like its other pictures (up to six each): the number added.
    Q_INVOKABLE int addPetFaces(const QString &id, const QString &mood, const QVariantList &files);
    Q_INVOKABLE void removePetFace(const QString &id, const QString &mood, int index);
    // "random" (another one each time the moment comes) or "cycle" (one after another while it lasts).
    Q_INVOKABLE void setPetFaceMode(const QString &id, const QString &mood, const QString &mode);
    // The picture that stands for a picture pet (in the Pets window, and as the background when chosen).
    Q_INVOKABLE bool setPetProfile(const QString &id, const QUrl &file);
    // Where a picture pet's window goes: where it was left while that is still on a screen, else along the bottom
    // of the main screen, the index-th from the right.
    Q_INVOKABLE QPoint placeFor(const QString &id, int width, int height, int index) const;
    Q_INVOKABLE void rememberFor(const QString &id, int x, int y);
    // The background picture: a copy of the file is kept. False if it is not a picture this build reads.
    Q_INVOKABLE bool setBackdropFile(const QUrl &file);
    Q_INVOKABLE void clearBackdrop();
    // Pictures as kept in the data folder: a copy no larger than needed (an animated GIF or WebP as it is, to
    // keep moving), with its aspect and whether it has a transparent background. Empty file when unreadable.
    // A cut-out (most of its border transparent) is trimmed to what is drawn; with lift, a photo with a background
    // is cut out to its subject where the system can (macOS 14 and later), and the photo is kept as the original.
    // An animation keeps its file: crop is the part of it that is drawn (0-1 of its size), aspect that part's.
    struct Kept {
        QString file;
        qreal aspect = 1;
        bool animated = false;
        bool cutout = false;
        QString original;
        QRectF crop;
        qreal imageAspect = 1;
    };
    static Kept keepPicture(
        const QString &source, const QString &folder, const QString &stem, int longest, bool lift = false);
    // A cut-out's share of transparent border, and the smallest rectangle holding what is drawn.
    static qreal transparentBorder(const QImage &image);
    // The share of the picture that is see-through.
    static qreal transparentShare(const QImage &image);
    // A cut-out: a picture on a transparent ground, as drawn or as kept (trimmed).
    static bool isCutout(const QImage &image);
    static QRect visibleBounds(const QImage &image);
    // The subject of a photo on a transparent ground (macOS 14 and later); null elsewhere or when none is found.
    static QImage liftSubject(const QImage &image);
    static bool liftsSubjects();
    // A face that was cut out from a photo goes back to the photo as it was.
    Q_INVOKABLE void useOriginalFace(const QString &id, const QString &mood, int index);
    // The same for the profile picture.
    Q_INVOKABLE void useOriginalProfile(const QString &id);

    // Where a pet window of this size goes: where it was left while that is still on a screen, else the
    // bottom right of the main screen.
    Q_INVOKABLE QPoint place(int width, int height) const;
    Q_INVOKABLE void remember(int x, int y);
    // Where the tower stands (the middle of its base): where the user left it while that is still on a
    // screen, else the place given.
    Q_INVOKABLE QPoint towerPlace(int defaultX, int defaultY) const;
    Q_INVOKABLE void rememberTower(int x, int y);
    // The pointer, in screen points; and a window moved to a place in one step (a drag follows the pointer).
    Q_INVOKABLE QPoint cursor() const;
    Q_INVOKABLE void move(QWindow *window, int x, int y) const;
    // A window in front of the other pet window, without bringing Owelk forward (raise() on macOS does).
    Q_INVOKABLE void raiseWindow(QWindow *window) const;
    // A window that stays above other apps' but always below the pet's own (macOS window levels; elsewhere
    // the order they were raised in), so the cat is never behind the tower it walks past.
    Q_INVOKABLE void placeBelowPet(QWindow *window) const;
    // Before a pet window (or its speech bubble) is first shown: a transparent surface, and on macOS
    // kept on screen while another app is in front.
    Q_INVOKABLE void prepare(QWindow *window);
    // Once shown, on macOS: on every desktop (Space) and beside full-screen apps, left out of window
    // cycling. Elsewhere staying on top is all there is.
    Q_INVOKABLE void floatEverywhere(QWindow *window);
    // Clicks on the transparent parts of a pet window go to whatever is behind it. image is the window's
    // content as drawn (a grab of it), area its size in points; the cat may hop up to rise points.
    Q_INVOKABLE void letClicksThrough(QWindow *window, const QImage &image, const QSize &area, int rise);
    // The part that takes clicks, in window points: where something is drawn, a little around it and up
    // as far as it hops. Empty for an image with no transparency or nothing drawn (all of the window
    // takes them).
    static QRegion drawnRegion(const QImage &image, const QSize &area, int rise);
    // The smallest rectangle of the window that takes clicks (the whole window when none is set).
    Q_INVOKABLE QRect clickArea(QWindow *window) const;
    // Whether the left mouse button is down now, also while the system moves a window (a drag).
    Q_INVOKABLE bool leftButtonDown() const;

signals:
    void changed();
    void dormantChanged();
    void petsChanged();
    void backdropChanged();

private:
    void save(const QString &key, const QString &value);
    QString pictureFolder() const;
    // The pets as kept (settings pet.pets): [{id, kind, name, on, profile, faces: {mood: [{file, aspect, animated}]},
    // modes: {mood: mode}}], file names in pictureFolder().
    QJsonArray m_pets;
    int petIndex(const QString &id) const;
    void savePets();
    QString m_backdrop;
    bool m_backdropCutout = false;
    qreal m_backdropAspect = 1;
    int m_backdropStrength = 25;
    QString m_backdropAlign = "right";
    int m_backdropScale = 70;
    bool m_backdropThroughPages = true;
    ResearchStore *m_store = nullptr;
    bool m_enabled = false;
    bool m_dormant = false;
    QString m_size = "medium";
    QString m_towerMode = "always";
    QString m_towerKind = "one";
    int m_breakMinutes = 50;
};
