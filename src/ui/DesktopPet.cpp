#include "DesktopPet.h"
#include "ResearchStore.h"
#include <QCursor>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImageReader>
#include <QJsonDocument>
#include <QJsonObject>
#include <QtMath>
#include <QRect>
#include <QScreen>
#include <QSurfaceFormat>
#include <QUuid>
#include <QWindow>

#ifdef Q_OS_MACOS
// DesktopPetMac.mm
void desktopPetFloatEverywhere(QWindow *window);
bool desktopPetPassThrough(QWindow *window, const QRegion &region);
bool desktopPetLeftButtonDown();
void desktopPetOrderFront(QWindow *window);
void desktopPetLevelBelow(QWindow *window);
void desktopPetWatchDormancy(DesktopPet *pet);
#endif

DesktopPet::DesktopPet(ResearchStore *store, QObject *parent) : QObject(parent), m_store(store)
{
#ifdef Q_OS_MACOS
    desktopPetWatchDormancy(this);
#endif
    if (!m_store) {
        m_pets.append(QJsonObject{{"id", "cat"}, {"kind", "cat"}, {"on", true}});
        return;
    }
    m_enabled = m_store->setting("pet.enabled") == "1";
    if (const auto size = m_store->setting("pet.size"); size == "small" || size == "large") m_size = size;
    if (m_store->setting("pet.towerMode") == "sleeping") m_towerMode = "sleeping";
    if (const auto kind = m_store->setting("pet.towerKind"); kind == "two" || kind == "three" || kind == "hammock") m_towerKind = kind;
    const auto minutes = m_store->setting("pet.breakMinutes", "50").toInt();
    if (minutes == 0 || minutes == 25 || minutes == 90) m_breakMinutes = minutes;
    m_pets = QJsonDocument::fromJson(m_store->setting("pet.pets").toUtf8()).array();
    // The cat is always among them, first unless moved (out as before the picture pets came).
    if (petIndex("cat") < 0) m_pets.prepend(QJsonObject{{"id", "cat"}, {"kind", "cat"}, {"on", true}});
    const auto backdrop = QJsonDocument::fromJson(m_store->setting("pet.backdrop").toUtf8()).object();
    m_backdrop = backdrop.value("file").toString();
    m_backdropCutout = backdrop.value("cutout").toBool();
    m_backdropAspect = backdrop.value("aspect").toDouble(1);
    m_backdropStrength = qBound(5, m_store->setting("pet.backdropStrength", "25").toInt(), 100);
    if (const auto align = m_store->setting("pet.backdropAlign"); align == "left" || align == "center")
        m_backdropAlign = align;
    m_backdropScale = qBound(40, m_store->setting("pet.backdropScale", "70").toInt(), 100);
}

QString DesktopPet::pictureFolder() const
{
    return m_store ? m_store->dataDirectory() + "/pictures" : QString();
}

QStringList DesktopPet::petMoods()
{
    return {"usual", "think", "talk", "happy", "worried", "rest", "sleepy", "held", "poke"};
}

QString DesktopPet::pictureFilter()
{
    QStringList patterns;
    const auto formats = QImageReader::supportedImageFormats();
    for (const char *format : {"png", "jpg", "jpeg", "gif", "webp", "bmp", "tif", "tiff", "heic", "heif", "avif"})
        if (formats.contains(format)) patterns << QStringLiteral("*.") + format;
    return patterns.join(' ');
}

int DesktopPet::petIndex(const QString &id) const
{
    for (int i = 0; i < m_pets.size(); ++i)
        if (m_pets[i].toObject().value("id").toString() == id) return i;
    return -1;
}

void DesktopPet::savePets()
{
    save("pet.pets", QString::fromUtf8(QJsonDocument(m_pets).toJson(QJsonDocument::Compact)));
    emit petsChanged();
}

QVariantMap DesktopPet::pet(const QString &id) const
{
    const int index = petIndex(id);
    if (index < 0) return {};
    const auto pet = m_pets[index].toObject();
    const QDir folder(pictureFolder());
    const auto url = [&](const QString &file) {
        return file.isEmpty() || folder.path().isEmpty() ? QUrl() : QUrl::fromLocalFile(folder.filePath(file));
    };
    QVariantMap faces;
    const auto modes = pet.value("modes").toObject();
    const auto kept = pet.value("faces").toObject();
    for (const auto &mood : petMoods()) {
        QVariantList frames;
        for (const auto &value : kept.value(mood).toArray()) {
            const auto face = value.toObject();
            frames.append(QVariantMap{{"url", url(face.value("file").toString())},
                {"aspect", face.value("aspect").toDouble(1)}, {"animated", face.value("animated").toBool()}});
        }
        if (!frames.isEmpty())
            faces.insert(mood, QVariantMap{{"frames", frames}, {"mode", modes.value(mood).toString("random")}});
    }
    const bool cat = pet.value("kind").toString() == "cat";
    const auto profile = pet.value("profile").toObject();
    return {{"id", id}, {"kind", cat ? "cat" : "picture"}, {"name", cat ? name() : pet.value("name").toString()},
        {"on", pet.value("on").toBool()}, {"profile", url(profile.value("file").toString())},
        {"profileAspect", profile.value("aspect").toDouble(1)},
        {"pictured", cat || !profile.isEmpty() || !faces.isEmpty()}, {"faces", faces}};
}

QVariantList DesktopPet::pets() const
{
    QVariantList list;
    for (const auto &value : m_pets) list.append(pet(value.toObject().value("id").toString()));
    return list;
}

QStringList DesktopPet::petsOut() const
{
    QStringList ids;
    for (const auto &value : pets()) {
        const auto pet = value.toMap();
        if (pet.value("on").toBool() && pet.value("pictured").toBool() && ids.size() < maxPetsOn())
            ids << pet.value("id").toString();
    }
    return ids;
}

QString DesktopPet::addPet(const QString &name)
{
    int on = 0;
    for (const auto &value : m_pets) on += value.toObject().value("on").toBool();
    const auto id = "p" + QUuid::createUuid().toString(QUuid::Id128).left(10);
    const auto named = name.simplified().left(40);
    m_pets.append(QJsonObject{{"id", id}, {"kind", "picture"},
        {"name", named.isEmpty() ? QString("Pet %1").arg(m_pets.size()) : named}, {"on", on < maxPetsOn()}});
    savePets();
    return id;
}

bool DesktopPet::removePet(const QString &id)
{
    const int index = petIndex(id);
    if (index < 0 || m_pets[index].toObject().value("kind").toString() == "cat") return false;
    const auto pet = m_pets[index].toObject();
    const QDir folder(pictureFolder());
    QFile::remove(folder.filePath(pet.value("profile").toObject().value("file").toString()));
    for (const auto &frames : pet.value("faces").toObject())
        for (const auto &face : frames.toArray())
            QFile::remove(folder.filePath(face.toObject().value("file").toString()));
    m_pets.removeAt(index);
    if (m_store) m_store->setSetting("pet.position." + id, "");
    savePets();
    return true;
}

bool DesktopPet::renamePet(const QString &id, const QString &name)
{
    const int index = petIndex(id);
    const auto named = name.simplified().left(40);
    if (index < 0 || named.isEmpty() || m_pets[index].toObject().value("kind").toString() == "cat") return false;
    auto pet = m_pets[index].toObject();
    pet.insert("name", named);
    m_pets[index] = pet;
    savePets();
    return true;
}

bool DesktopPet::setPetOn(const QString &id, bool on)
{
    const int index = petIndex(id);
    if (index < 0) return false;
    auto pet = m_pets[index].toObject();
    if (pet.value("on").toBool() == on) return true;
    if (on) {
        int count = 0;
        for (const auto &value : m_pets) count += value.toObject().value("on").toBool();
        if (count >= maxPetsOn()) return false;
    }
    pet.insert("on", on);
    m_pets[index] = pet;
    savePets();
    return true;
}

int DesktopPet::addPetFaces(const QString &id, const QString &mood, const QVariantList &files)
{
    const int index = petIndex(id);
    if (index < 0 || !petMoods().contains(mood) || m_pets[index].toObject().value("kind").toString() == "cat") return 0;
    auto pet = m_pets[index].toObject();
    auto faces = pet.value("faces").toObject();
    auto frames = faces.value(mood).toArray();
    int added = 0;
    for (const auto &value : files) {
        if (frames.size() >= 6) break;
        const auto url = value.toUrl();
        if (!url.isLocalFile()) continue;
        const auto kept = keepPicture(url.toLocalFile(), pictureFolder(), id + "-" + mood, 1200);
        if (kept.file.isEmpty()) continue;
        frames.append(QJsonObject{{"file", kept.file}, {"aspect", kept.aspect}, {"animated", kept.animated}});
        ++added;
    }
    if (!added) return 0;
    faces.insert(mood, frames);
    pet.insert("faces", faces);
    m_pets[index] = pet;
    savePets();
    return added;
}

void DesktopPet::removePetFace(const QString &id, const QString &mood, int at)
{
    const int index = petIndex(id);
    if (index < 0) return;
    auto pet = m_pets[index].toObject();
    auto faces = pet.value("faces").toObject();
    auto frames = faces.value(mood).toArray();
    if (at < 0 || at >= frames.size()) return;
    QFile::remove(QDir(pictureFolder()).filePath(frames[at].toObject().value("file").toString()));
    frames.removeAt(at);
    if (frames.isEmpty())
        faces.remove(mood);
    else
        faces.insert(mood, frames);
    pet.insert("faces", faces);
    m_pets[index] = pet;
    savePets();
}

void DesktopPet::setPetFaceMode(const QString &id, const QString &mood, const QString &mode)
{
    const int index = petIndex(id);
    if (index < 0 || !petMoods().contains(mood) || (mode != "random" && mode != "cycle")) return;
    auto pet = m_pets[index].toObject();
    auto modes = pet.value("modes").toObject();
    if (modes.value(mood).toString("random") == mode) return;
    modes.insert(mood, mode);
    pet.insert("modes", modes);
    m_pets[index] = pet;
    savePets();
}

bool DesktopPet::setPetProfile(const QString &id, const QUrl &file)
{
    const int index = petIndex(id);
    if (index < 0 || !file.isLocalFile() || m_pets[index].toObject().value("kind").toString() == "cat") return false;
    const auto kept = keepPicture(file.toLocalFile(), pictureFolder(), id + "-profile", 1200);
    if (kept.file.isEmpty()) return false;
    auto pet = m_pets[index].toObject();
    QFile::remove(QDir(pictureFolder()).filePath(pet.value("profile").toObject().value("file").toString()));
    pet.insert("profile", QJsonObject{{"file", kept.file}, {"aspect", kept.aspect}, {"animated", kept.animated}});
    m_pets[index] = pet;
    savePets();
    return true;
}

QPoint DesktopPet::placeFor(const QString &id, int width, int height, int index) const
{
    const auto saved = m_store ? m_store->setting("pet.position." + id).split(',') : QStringList();
    if (saved.size() == 2) {
        const QRect rect(saved[0].toInt(), saved[1].toInt(), width, height);
        for (const auto *screen : QGuiApplication::screens())
            if (screen->availableGeometry().contains(rect.center())) return rect.topLeft();
    }
    const auto *screen = QGuiApplication::primaryScreen();
    const QRect area = screen ? screen->availableGeometry() : QRect(0, 0, 1280, 800);
    // Side by side along the bottom, leaving the corner to the cat.
    const int step = qMax(width, 180) + 24;
    return {qMax(area.x(), area.x() + area.width() - width - 24 - (index + 1) * step),
        area.y() + area.height() - height - 24};
}

void DesktopPet::rememberFor(const QString &id, int x, int y)
{
    save("pet.position." + id, QString("%1,%2").arg(x).arg(y));
}

QUrl DesktopPet::backdrop() const
{
    if (m_backdrop.isEmpty() || pictureFolder().isEmpty()) return {};
    const auto path = QDir(pictureFolder()).filePath(m_backdrop);
    return QFileInfo::exists(path) ? QUrl::fromLocalFile(path) : QUrl();
}

bool DesktopPet::setBackdropFile(const QUrl &file)
{
    if (!file.isLocalFile()) return false;
    const auto kept = keepPicture(file.toLocalFile(), pictureFolder(), "backdrop", 2560);
    if (kept.file.isEmpty()) return false;
    if (!m_backdrop.isEmpty()) QFile::remove(QDir(pictureFolder()).filePath(m_backdrop));
    m_backdrop = kept.file;
    m_backdropCutout = kept.cutout;
    m_backdropAspect = kept.aspect;
    save("pet.backdrop",
        QString::fromUtf8(
            QJsonDocument(QJsonObject{{"file", kept.file}, {"cutout", kept.cutout}, {"aspect", kept.aspect}})
                .toJson(QJsonDocument::Compact)));
    emit backdropChanged();
    return true;
}

void DesktopPet::clearBackdrop()
{
    if (m_backdrop.isEmpty()) return;
    QFile::remove(QDir(pictureFolder()).filePath(m_backdrop));
    m_backdrop.clear();
    save("pet.backdrop", "");
    emit backdropChanged();
}

void DesktopPet::setBackdropStrength(int percent)
{
    percent = qBound(5, percent, 100);
    if (percent == m_backdropStrength) return;
    m_backdropStrength = percent;
    save("pet.backdropStrength", QString::number(percent));
    emit backdropChanged();
}

void DesktopPet::setBackdropAlign(const QString &align)
{
    if ((align != "left" && align != "center" && align != "right") || align == m_backdropAlign) return;
    m_backdropAlign = align;
    save("pet.backdropAlign", align);
    emit backdropChanged();
}

void DesktopPet::setBackdropScale(int percent)
{
    percent = qBound(40, percent, 100);
    if (percent == m_backdropScale) return;
    m_backdropScale = percent;
    save("pet.backdropScale", QString::number(percent));
    emit backdropChanged();
}

DesktopPet::Kept DesktopPet::keepPicture(const QString &source, const QString &folder, const QString &stem, int longest)
{
    Kept kept;
    if (folder.isEmpty() || !QDir().mkpath(folder)) return kept;
    QImageReader reader(source);
    reader.setAutoTransform(true);
    if (!reader.canRead()) return kept;
    const QString unique = stem + "-" + QString::number(QDateTime::currentMSecsSinceEpoch());
    const auto name = [&](const QString &suffix) {
        auto file = unique + "." + suffix;
        // Several kept within the same millisecond.
        for (int n = 2; QFile::exists(QDir(folder).filePath(file)); ++n)
            file = QString("%1-%2.%3").arg(unique).arg(n).arg(suffix);
        return file;
    };
    const auto transparent = [](const QImage &image) {
        if (!image.hasAlphaChannel()) return false;
        const auto argb = image.convertToFormat(QImage::Format_ARGB32);
        for (int y = 0; y < argb.height(); y += qMax(1, argb.height() / 200)) {
            const auto *line = reinterpret_cast<const QRgb *>(argb.constScanLine(y));
            for (int x = 0; x < argb.width(); x += qMax(1, argb.width() / 200))
                if (qAlpha(line[x]) < 250) return true;
        }
        return false;
    };
    // An animation stays as it is (frames re-encoded would stand still), unless it is too large to keep.
    if (reader.supportsAnimation() && reader.imageCount() > 1 && QFileInfo(source).size() <= 30 * 1024 * 1024) {
        const auto size = reader.size();
        const auto first = reader.read();
        const auto file = name(QFileInfo(source).suffix().toLower());
        if (first.isNull() || !QFile::copy(source, QDir(folder).filePath(file))) return kept;
        kept = {file,
            size.height() > 0 ? qreal(size.width()) / size.height() : qreal(first.width()) / qMax(1, first.height()),
            true, transparent(first)};
        return kept;
    }
    auto image = reader.read();
    if (image.isNull()) return kept;
    if (qMax(image.width(), image.height()) > longest)
        image = image.scaled(longest, longest, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    const bool cutout = transparent(image);
    // A cut-out keeps its transparency; a photo is smaller as JPEG.
    const auto file = name(cutout ? "png" : "jpg");
    if (!image.save(QDir(folder).filePath(file), cutout ? "PNG" : "JPG", cutout ? -1 : 90)) return kept;
    return {file, qreal(image.width()) / qMax(1, image.height()), false, cutout};
}

void DesktopPet::save(const QString &key, const QString &value)
{
    if (m_store) m_store->setSetting(key, value);
}

void DesktopPet::setEnabled(bool on)
{
    if (on == m_enabled) return;
    m_enabled = on;
    save("pet.enabled", on ? "1" : "0");
    emit changed();
}

void DesktopPet::setSize(const QString &size)
{
    if ((size != "small" && size != "medium" && size != "large") || size == m_size) return;
    m_size = size;
    save("pet.size", size);
    emit changed();
}

void DesktopPet::setTowerMode(const QString &mode)
{
    if ((mode != "always" && mode != "sleeping") || mode == m_towerMode) return;
    m_towerMode = mode;
    save("pet.towerMode", mode);
    emit changed();
}

void DesktopPet::setTowerKind(const QString &kind)
{
    if ((kind != "one" && kind != "two" && kind != "three" && kind != "hammock") || kind == m_towerKind) return;
    m_towerKind = kind;
    save("pet.towerKind", kind);
    emit changed();
}

void DesktopPet::setBreakMinutes(int minutes)
{
    if ((minutes != 0 && minutes != 25 && minutes != 50 && minutes != 90) || minutes == m_breakMinutes) return;
    m_breakMinutes = minutes;
    save("pet.breakMinutes", QString::number(minutes));
    emit changed();
}

void DesktopPet::setDormant(bool dormant)
{
    if (dormant == m_dormant) return;
    m_dormant = dormant;
    emit dormantChanged();
}

qreal DesktopPet::pace()
{
    bool ok = false;
    const auto value = qEnvironmentVariable("OWELK_PET_PACE").toDouble(&ok);
    return ok && value >= 1 && value <= 1000 ? value : 1;
}

QString DesktopPet::first()
{
    const auto name = qEnvironmentVariable("OWELK_PET_FIRST");
    static const QStringList known{"sit", "groom", "wander", "zoomies", "nap", "belly", "stretch"};
    return known.contains(name) ? name : QStringLiteral("sit");
}

int DesktopPet::height() const
{
    return m_size == "small" ? 120 : m_size == "large" ? 220 : 160;
}

bool DesktopPet::supported()
{
    return !QGuiApplication::platformName().startsWith(QLatin1String("wayland"));
}

QPoint DesktopPet::place(int width, int height) const
{
    const auto saved = m_store ? m_store->setting("pet.position").split(',') : QStringList();
    if (saved.size() == 2) {
        const QRect rect(saved[0].toInt(), saved[1].toInt(), width, height);
        // Still on a screen (one may have been unplugged since).
        for (const auto *screen : QGuiApplication::screens())
            if (screen->availableGeometry().contains(rect.center())) return rect.topLeft();
    }
    const auto *screen = QGuiApplication::primaryScreen();
    const QRect area = screen ? screen->availableGeometry() : QRect(0, 0, 1280, 800);
    return {area.x() + area.width() - width - 24, area.y() + area.height() - height - 24};
}

QPoint DesktopPet::towerPlace(int defaultX, int defaultY) const
{
    const auto saved = m_store ? m_store->setting("pet.tower").split(',') : QStringList();
    if (saved.size() == 2) {
        const QPoint at(saved[0].toInt(), saved[1].toInt());
        // Still on a screen (one may have been unplugged since); its base may sit on the screen's lower edge.
        for (const auto *screen : QGuiApplication::screens())
            if (screen->geometry().contains(at - QPoint(0, 8))) return at;
    }
    return {defaultX, defaultY};
}

void DesktopPet::rememberTower(int x, int y)
{
    save("pet.tower", QString("%1,%2").arg(x).arg(y));
}

QPoint DesktopPet::cursor() const
{
    return QCursor::pos();
}

void DesktopPet::move(QWindow *window, int x, int y) const
{
    if (window) window->setPosition(x, y);
}

void DesktopPet::raiseWindow(QWindow *window) const
{
    if (!window) return;
#ifdef Q_OS_MACOS
    desktopPetOrderFront(window);
#else
    window->raise();
#endif
}

void DesktopPet::placeBelowPet(QWindow *window) const
{
#ifdef Q_OS_MACOS
    desktopPetLevelBelow(window);
#else
    Q_UNUSED(window)
#endif
}

void DesktopPet::remember(int x, int y)
{
    save("pet.position", QString("%1,%2").arg(x).arg(y));
}

void DesktopPet::prepare(QWindow *window)
{
    if (!window) return;
    auto format = window->requestedFormat();
    format.setAlphaBufferSize(8);
    window->setFormat(format);
    // Qt::Tool windows hide while another app is active on macOS unless asked not to.
    window->setProperty("_q_macAlwaysShowToolWindow", true);
}

void DesktopPet::floatEverywhere(QWindow *window)
{
#ifdef Q_OS_MACOS
    desktopPetFloatEverywhere(window);
#else
    Q_UNUSED(window)
#endif
}

QRect DesktopPet::clickArea(QWindow *window) const
{
    if (!window) return {};
    return window->mask().isEmpty() ? QRect(QPoint(), window->size()) : window->mask().boundingRect();
}

bool DesktopPet::leftButtonDown() const
{
#ifdef Q_OS_MACOS
    return desktopPetLeftButtonDown();
#else
    return QGuiApplication::mouseButtons().testFlag(Qt::LeftButton);
#endif
}

QRegion DesktopPet::drawnRegion(const QImage &grabbed, const QSize &area, int rise)
{
    if (grabbed.isNull() || !grabbed.hasAlphaChannel() || area.isEmpty()) return {};
    const auto image = grabbed.convertToFormat(QImage::Format_ARGB32);
    // The grab may have more pixels than the window has points.
    const qreal sx = qreal(area.width()) / image.width(), sy = qreal(area.height()) / image.height();
    // A few points around what is drawn, so its soft edge always takes the click.
    constexpr int margin = 3;
    QRegion region;
    for (int y = 0; y < image.height(); ++y) {
        const auto *line = reinterpret_cast<const QRgb *>(image.constScanLine(y));
        for (int x = 0; x < image.width();) {
            if (qAlpha(line[x]) < 16) {
                ++x;
                continue;
            }
            int end = x;
            while (end < image.width() && qAlpha(line[end]) >= 16) ++end;
            const int left = qFloor(x * sx), right = qCeil(end * sx), top = qFloor(y * sy), rows = qCeil(sy);
            region += QRect(left - margin, top - margin - rise, right - left + 2 * margin, rows + 2 * margin + rise);
            x = end;
        }
    }
    return region;
}

void DesktopPet::letClicksThrough(QWindow *window, const QImage &image, const QSize &area, int rise)
{
    if (!window) return;
    const auto region = drawnRegion(image, area, rise);
#ifdef Q_OS_MACOS
    // A shape (mask) on macOS clips the drawing but still takes every click in the window's frame.
    if (desktopPetPassThrough(window, region)) return;
#endif
    window->setMask(region);
}
