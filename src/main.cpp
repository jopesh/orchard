// orchard — Apple Music on the Omarchy desktop: music.apple.com in a themed
// window, with Widevine for full tracks and MPRIS for the media keys.

#include <QGuiApplication>
#include <QFile>
#include <QIcon>
#include <QKeySequence>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QStandardPaths>
#include <QStyleHints>
#include <QtWebEngineQuick/qtwebenginequickglobal.h>
#include <QTimer>
#include <QUrl>
#include <cstdio>
#include <cstring>

#include "mpris.h"
#include "player.h"
#include "pagetheme.h"
#include "startpage.h"
#include "theme.h"
#include "translator.h"
#include "widevine.h"

int main(int argc, char *argv[]) {
    // Answered before any window exists, so they work without a display.
    for (int i = 1; i < argc; ++i) {
        if (!std::strcmp(argv[i], "--version")) {
            std::puts("orchard " ORCHARD_VERSION);
            return 0;
        }
        if (!std::strcmp(argv[i], "--help") || !std::strcmp(argv[i], "-h")) {
            std::puts("Usage: orchard\n\nApple Music in a window. Plays full tracks with the Widevine CDM that\n"
                      "Chromium or Chrome installed; ORCHARD_WIDEVINE_PATH points at another one.");
            return 0;
        }
    }

    const bool looking = qEnvironmentVariableIsSet("OMARCHY_LOOK_SCREENSHOT");
    // One Orchard at a time: if another already owns the MPRIS name, raise it
    // and leave before Qt, Wayland or WebEngine start up.
    if (!looking && Mpris::raiseExisting())
        return 0;

    // Qt WebEngine reads its Chromium flags once, before the application
    // exists, so the CDM is found and handed over here.
    const QString widevine = Widevine::find();
    if (!widevine.isEmpty()) {
        QByteArray flags = qgetenv("QTWEBENGINE_CHROMIUM_FLAGS");
        if (!flags.contains("--widevine-path"))
            qputenv("QTWEBENGINE_CHROMIUM_FLAGS", flags + " --widevine-path=" + QFile::encodeName(widevine));
    }
    QtWebEngineQuick::initialize();

    QGuiApplication app(argc, argv);
    app.setApplicationName("orchard");
    app.setApplicationVersion(ORCHARD_VERSION);

    // Matches the window to orchard.desktop, so the compositor (Wayland app_id)
    // and the launcher pick up the installed icon.
    app.setDesktopFileName("orchard");

    QQuickStyle::setStyle("Material");

    // Closing the window hides it while the music plays on, so the app ends
    // only on Ctrl+Q or MPRIS's Quit. Without this, closing Apple's sign-in
    // window while the main one is hidden would leave no window visible, and
    // Qt would quit in the middle of a song.
    app.setQuitOnLastWindowClosed(false);

    // Installed before anything is translated, and every qsTr() binding is
    // re-evaluated when the Omarchy language changes.
    Translator translator;
    app.installTranslator(&translator);

    Theme theme;
    // Outlives the engine below, whose bindings read it until the end.
    PageTheme pageTheme(&theme);
    // The page follows the window's light or dark too, through
    // prefers-color-scheme, which Qt WebEngine takes from the style hints.
    auto followScheme = [&theme] {
        QGuiApplication::styleHints()->setColorScheme(theme.light() ? Qt::ColorScheme::Light : Qt::ColorScheme::Dark);
    };
    followScheme();
    QObject::connect(&theme, &Theme::changed, &app, followScheme);

    // A start URL given by hand, or a look at the window, keeps nothing.
    const QString start = qEnvironmentVariable("ORCHARD_START_URL");
    StartPage startPage(start.isEmpty() && !looking
                            ? QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/start-page"
                            : QString());
    Player player(start.isEmpty() ? startPage.url() : QUrl(start), widevine);
    Mpris mpris(&player);
    // One Orchard at a time: its web profile can't be shared. Holding the
    // MPRIS name is the lock, so a second launch racing this one raises it and
    // leaves.
    if (!looking && !mpris.registerOnBus() && mpris.nameTaken()) {
        Mpris::raiseExisting();
        return 0;
    }

    QQmlApplicationEngine engine;
    QObject::connect(&translator, &Translator::changed, &engine, &QQmlEngine::retranslate);
    engine.rootContext()->setContextProperty("translator", &translator);
    engine.rootContext()->setContextProperty("theme", &theme);
    engine.rootContext()->setContextProperty("pageTheme", &pageTheme);
    engine.rootContext()->setContextProperty("player", &player);
    engine.rootContext()->setContextProperty("startPage", &startPage);
    // A look at the window opens no persistent profile, so it never touches
    // the one a running Orchard holds.
    engine.rootContext()->setContextProperty("privateProfile", looking);
    engine.load(QUrl("qrc:/Main.qml"));
    if (engine.rootObjects().isEmpty())
        return 1;

    mpris.setWindow(engine.rootObjects().constFirst());

    // Icon theme lookup scans XDG directories synchronously, so run it once
    // the page load is already under way. The compiled-in copy covers a run
    // from build/, and needs qt6-svg's icon engine.
    QTimer::singleShot(0, &app, [&app] {
        app.setWindowIcon(QIcon::fromTheme("orchard", QIcon(":/orchard.svg")));
    });

    // `omarchy agent look app` runs the app offscreen with these set, to see
    // the window without a display: size it to OMARCHY_LOOK_SIZE when given,
    // press the keys in OMARCHY_LOOK_KEYS through the window's Shortcuts,
    // save it once it has settled, and quit.
    if (const QString shot = qEnvironmentVariable("OMARCHY_LOOK_SCREENSHOT"); !shot.isEmpty()) {
        const QStringList size = qEnvironmentVariable("OMARCHY_LOOK_SIZE").split('x');
        if (auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst()); window && size.size() == 2)
            window->resize(size[0].toInt(), size[1].toInt());
        const QStringList keys = qEnvironmentVariable("OMARCHY_LOOK_KEYS").split(' ', Qt::SkipEmptyParts);
        for (int i = 0; i < keys.size(); ++i) {
            QTimer::singleShot(800 + i * 300, &app, [&engine, key = QKeySequence(keys[i])] {
                for (QObject *shortcut : engine.rootObjects().constFirst()->findChildren<QObject *>()) {
                    if (qstrcmp(shortcut->metaObject()->className(), "QQuickShortcut") == 0
                        && shortcut->property("enabled").toBool()
                        && QKeySequence(shortcut->property("sequence").toString()) == key) {
                        QMetaObject::invokeMethod(shortcut, "activated");
                        break;
                    }
                }
            });
        }
        const int delay = qEnvironmentVariableIsSet("OMARCHY_LOOK_DELAY_MS") ? qEnvironmentVariableIntValue("OMARCHY_LOOK_DELAY_MS") : 1500;
        QTimer::singleShot(800 + keys.size() * 300 + delay, &app, [&engine, shot] {
            QObject *root = engine.rootObjects().constFirst();
            if (auto *window = qobject_cast<QQuickWindow *>(root))
                window->grabWindow().save(shot);
            // Through the window's quit(), since a plain quit is refused by
            // the window, which only hides when it is closed.
            QMetaObject::invokeMethod(root, "quit");
        });
    }

    return app.exec();
}
