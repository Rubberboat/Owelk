#include "ResearchStore.h"
#include "AppInstance.h"
#include "AnnotationImageProvider.h"
#include "DesktopPet.h"
#include "OfficeConverter.h"
#include "PictureSearch.h"
#include "MathImageProvider.h"
#include "SelectionGeometry.h"
#include "Theme.h"
#include "WebAccounts.h"
#include <QCommandLineParser>
#include <QDir>
#include <QFileInfo>
#include <QApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickStyle>
#include <QtQml/QQmlExtensionPlugin>
#include <QStandardPaths>
#include <QTimer>
#include <QtWebEngineQuick/qtwebenginequickglobal.h>
#include <cstdio>

Q_IMPORT_QML_PLUGIN(OwelkStylePlugin)

int main(int argc, char *argv[])
{
    // Web tabs need WebEngine set up before the application object exists.
    QtWebEngineQuick::initialize();
    QApplication app(argc, argv);
    app.setOrganizationName("Owelk");
    app.setApplicationName("Owelk");
    app.setApplicationVersion("0.1.0");
    // The window and Dock icon follow Settings → Appearance (Theme); the macOS bundle has owelk.icns.
    app.setDesktopFileName("owelk");
    QQuickStyle::setStyle("OwelkStyle");

    QCommandLineParser parser;
    parser.setApplicationDescription("Owelk — a local research reader");
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addOption({"data-dir", "Store local data in this directory.", "directory"});
    parser.addOption({"smoke-test", "Load the UI and exit after three seconds."});
    parser.addPositionalArgument("pdf", "PDF files to open in the left and right panes.", "[pdf ...]");
    parser.process(app);
    const QString dataDir = parser.isSet("data-dir")
        ? QDir(parser.value("data-dir")).absolutePath()
        : QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    // A second launch hands its files to the Owelk already running (Linux, Windows, command line).
    AppInstance instance(dataDir);
    if (!parser.isSet("smoke-test")) {
        if (instance.forward(parser.positionalArguments())) return 0;
        // One that is still starting up gets longer; one that never answers keeps its data to itself.
        if (instance.busy() && instance.forward(parser.positionalArguments(), 15000)) return 0;
        if (instance.busy()) {
            fprintf(stderr, "Owelk: an Owelk using this data folder is running but does not answer. Quit it first.\n");
            return 1;
        }
    }
    if (!instance.listen())
        fprintf(stderr, "Owelk: files opened from later launches cannot reach this window (%s).\n",
            qPrintable(instance.serverName()));
    // Finder: Open With and double-click arrive as file-open events.
    app.installEventFilter(&instance);
    ResearchStore store(dataDir);
    QString error;
    if (!store.initialize(&error)) {
        fprintf(stderr, "Owelk: %s\n", qPrintable(error));
        return 1;
    }
    QVariantList initialFiles;
    for (const auto &path : parser.positionalArguments())
        initialFiles.append(QUrl::fromLocalFile(QFileInfo(path).absoluteFilePath()));

    SelectionGeometry selectionGeometry;
    // Read before the window exists, so the first frame already has the chosen theme.
    Theme theme(&store);
    qmlRegisterSingletonInstance("Owelk.Ui", 1, 0, "Theme", &theme);
    DesktopPet pet(&store);
    qmlRegisterSingletonInstance("Owelk.Ui", 1, 0, "DesktopPet", &pet);
    // The web tabs' accounts (Google), read from their profile once the window makes it; made before the
    // engine, so it outlives the profile that asks it about requests.
    WebAccounts webAccounts;
    QQmlApplicationEngine engine;
    engine.addImageProvider("annotation", new AnnotationImageProvider);
    engine.addImageProvider("math", new MathImageProvider);
    OfficeConverter officeConverter(dataDir);
    engine.rootContext()->setContextProperty("officeConverter", &officeConverter);
    PictureSearch pictureSearch(dataDir);
    pictureSearch.setGiphyKey(store.setting("pictures.giphyKey"));
    QObject::connect(&pictureSearch, &PictureSearch::giphyKeyChanged, &store,
        [&] { store.setSetting("pictures.giphyKey", pictureSearch.giphyKey()); });
    engine.rootContext()->setContextProperty("pictureSearch", &pictureSearch);
    engine.rootContext()->setContextProperty("selectionGeometry", &selectionGeometry);
    engine.rootContext()->setContextProperty("researchStore", &store);
    engine.rootContext()->setContextProperty("initialFiles", initialFiles);
    engine.rootContext()->setContextProperty("appInstance", &instance);
    engine.rootContext()->setContextProperty("webAccounts", &webAccounts);
    QObject::connect(
        &engine, &QQmlApplicationEngine::objectCreationFailed, &app, [] { QCoreApplication::exit(1); },
        Qt::QueuedConnection);
    engine.loadFromModule("Owelk", "Main");
    if (parser.isSet("smoke-test")) QTimer::singleShot(3000, &app, &QCoreApplication::quit);
    return app.exec();
}
