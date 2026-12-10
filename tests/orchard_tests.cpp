#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalServer>
#include <QLocalSocket>
#include <QQmlApplicationEngine>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QtTest>

#include <QSignalSpy>
#include <QStandardPaths>
#include <QtWebEngineQuick/qtwebenginequickglobal.h>

#include "mpris.h"
#include "player.h"
#include "pagetheme.h"
#include "startpage.h"
#include "theme.h"
#include "translator.h"
#include "widevine.h"

#include <cmath>

namespace {

bool write(const QString &path, const QByteArray &contents) {
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(contents) == contents.size();
}

// The window's item with this objectName. What a Repeater, ListView or Loader
// makes isn't a QObject child of the window, so findChild never finds it; walk
// the items instead. Popups aren't items: find those with findChild.
QQuickItem *item(QQuickItem *from, const QString &name) {
    for (auto *child : from->childItems()) {
        if (child->objectName() == name)
            return child;
        if (auto *found = item(child, name))
            return found;
    }
    return nullptr;
}

// Stands in for Hyprland's .socket.sock: answers j/getoption queries with
// `response` and counts how many times it was asked.
class FakeHyprlandSocket : public QObject {
public:
    bool listen(const QString &path) {
        connect(&server, &QLocalServer::newConnection, this, [this] {
            while (auto *client = server.nextPendingConnection()) {
                connect(client, &QLocalSocket::readyRead, client, [this, client] {
                    if (client->readAll() == "j/getoption decoration:rounding") {
                        ++calls;
                        client->write(response);
                        client->disconnectFromServer();
                    }
                });
                connect(client, &QLocalSocket::disconnected, client, &QObject::deleteLater);
            }
        });
        return server.listen(path);
    }
    QString path() const { return server.fullServerName(); }

    QLocalServer server;
    QByteArray response;
    int calls = 0;
};

// A message as the page's bridge logs it. Built rather than written as a raw
// string literal, which moc can't read.
QString bridge(const QJsonObject &data) {
    return Player::messagePrefix + QString::fromUtf8(QJsonDocument(data).toJson(QJsonDocument::Compact));
}

QJsonObject readCatalog(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object() : QJsonObject();
}

// The placeholders in a text, sorted: %1 to %99, and the count (%n, %Ln).
QStringList placeholders(const QString &text) {
    static const QRegularExpression placeholder("%L?(?:[1-9][0-9]?|n)");
    QStringList found;
    for (auto it = placeholder.globalMatch(text); it.hasNext();)
        found << it.next().captured();
    found.sort();
    return found;
}

// Every text the sources hand to qsTr() or tr(), and whether a call passes it
// a count. It walks the code a token at a time, so a string never hides a
// comment or the other way round, C++'s adjacent literals join, and QML's
// single quotes count. A text that isn't a literal can't be in a catalog.
QMap<QString, bool> translatables(const QString &folder, QStringList *problems) {
    QMap<QString, bool> found;
    for (const QFileInfo &info : QDir(folder).entryInfoList({"*.qml", "*.js", "*.cpp", "*.h"}, QDir::Files)) {
        QFile file(info.filePath());
        if (!file.open(QIODevice::ReadOnly))
            continue;
        const QString code = QString::fromUtf8(file.readAll());
        qsizetype i = 0;
        auto literal = [&](QString *text) {
            const QChar quote = code[i++];
            for (; i < code.size() && code[i] != quote; ++i) {
                if (code[i] == '\\' && i + 1 < code.size()) {
                    const QChar escaped = code[++i];
                    const int digits = escaped == 'u' ? 4 : escaped == 'x' ? 2 : 0;
                    bool hex = false;
                    const ushort unit = code.mid(i + 1, digits).toUShort(&hex, 16);
                    if (digits && hex) {
                        *text += QChar(unit);
                        i += digits;
                    } else {
                        *text += escaped == 'n' ? QChar('\n') : escaped == 't' ? QChar('\t') : escaped;
                    }
                } else {
                    *text += code[i];
                }
            }
            ++i;
        };
        auto skipSpace = [&] {
            while (i < code.size() && code[i].isSpace())
                ++i;
        };
        while (i < code.size()) {
            const QChar c = code[i];
            if (code.mid(i, 2) == "//") {
                i = code.indexOf('\n', i);
                if (i < 0)
                    break;
            } else if (code.mid(i, 2) == "/*") {
                i = code.indexOf("*/", i + 2);
                if (i < 0)
                    break;
                i += 2;
            } else if (c == '"' || c == '\'') {
                QString skipped;
                literal(&skipped);
            } else if (c.isLetter() || c == '_') {
                const qsizetype start = i;
                while (i < code.size() && (code[i].isLetterOrNumber() || code[i] == '_'))
                    ++i;
                const QString word = code.mid(start, i - start);
                skipSpace();
                if ((word != "qsTr" && word != "tr") || i >= code.size() || code[i] != '(')
                    continue;
                ++i;
                skipSpace();
                if (i >= code.size() || (code[i] != '"' && code[i] != '\'')) {
                    *problems << info.fileName() + ": not a literal: " + code.mid(start, 40);
                    continue;
                }
                QString text;
                do {
                    literal(&text);
                    skipSpace();
                } while (i < code.size() && code[i] == '"');
                // The arguments after the text, to the call's closing parenthesis.
                int depth = 0, commas = 0;
                while (i < code.size()) {
                    const QChar d = code[i];
                    if (d == '"' || d == '\'') {
                        QString skipped;
                        literal(&skipped);
                        continue;
                    }
                    if (d == '(' || d == '[' || d == '{')
                        ++depth;
                    else if ((d == ')' || d == ']' || d == '}') && depth-- == 0)
                        break;
                    else if (d == ',' && depth == 0)
                        ++commas;
                    ++i;
                }
                found[text] = found.value(text) || commas >= 2;
            } else {
                ++i;
            }
        }
    }
    return found;
}

} // namespace

// Stands in for QWebEngineWebAuthUxRequest, down to its two traps: the PIN
// request changes without a signal, and once the request has ended, asking it
// anything but its state crashes the real one, so here each such read is
// counted.
class FakeKeyRequest : public QObject {
    Q_OBJECT
    Q_PROPERTY(int state READ state NOTIFY stateChanged)
    Q_PROPERTY(QString relyingPartyId READ relyingPartyId CONSTANT)
    Q_PROPERTY(QStringList userNames READ userNames CONSTANT)
    Q_PROPERTY(QVariantMap pinRequest READ pinRequest CONSTANT)
    Q_PROPERTY(int requestFailureReason READ requestFailureReason CONSTANT)

public:
    int state() const { return m_state; }
    QString relyingPartyId() const { return read(QStringLiteral("apple.com")); }
    QStringList userNames() const { return read(QStringList()); }
    QVariantMap pinRequest() const { return read(m_pin); }
    int requestFailureReason() const { return read(failureReason); }

    void setState(int state) { m_state = state; emit stateChanged(); }
    // The key asks for its PIN, again after a wrong one.
    void ask(int reason, int error, int attempts) {
        m_pin = {{"reason", reason}, {"error", error}, {"remainingAttempts", attempts}, {"minPinLength", 4}};
        setState(2);
    }

    Q_INVOKABLE void setPin(const QString &text) { pin = text; }
    Q_INVOKABLE void cancel() { cancelled = true; }
    Q_INVOKABLE void retry() {}
    Q_INVOKABLE void setSelectedAccount(const QString &) {}

    QString pin;
    bool cancelled = false;
    int failureReason = 0;
    mutable int lateReads = 0;

signals:
    void stateChanged();

private:
    template <typename T> T read(const T &value) const {
        if (m_state == 5 || m_state == 6)
            ++lateReads;
        return value;
    }
    int m_state = 3;
    QVariantMap m_pin{{"reason", 0}, {"error", 0}, {"remainingAttempts", 0}, {"minPinLength", 0}};
};

class OrchardTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() { QQuickStyle::setStyle("Material"); }

    void playerFollowsTheBridge() {
        Player player(QUrl("about:blank"));
        QSignalSpy track(&player, &Player::trackChanged);
        QVERIFY(!player.handleConsoleMessage("Apple's own logging"));
        QVERIFY(track.isEmpty());

        QVERIFY(player.handleConsoleMessage(
            bridge({{"type", "track"}, {"id", "1440818839"}, {"title", "Song"}, {"artist", "Band"}, {"album", "Record"}, {"artwork", "https://a/600x600.jpg"}, {"duration", 200.5}})));
        QCOMPARE(track.size(), 1);
        QVERIFY(player.hasTrack());
        QCOMPARE(player.title(), QString("Song"));
        QCOMPARE(player.artist(), QString("Band"));
        QCOMPARE(player.duration(), 200.5);

        QVERIFY(player.handleConsoleMessage(bridge({{"type", "state"}, {"playing", true}, {"position", 10}, {"volume", 0.5}})));
        QVERIFY(player.connected());
        QVERIFY(player.playing());
        QCOMPARE(player.volume(), 0.5);
        // Between reports the position runs on by itself while playing.
        QTest::qWait(250);
        QVERIFY(player.position() > 10.1);
        QVERIFY(player.position() < 11);

        QVERIFY(player.handleConsoleMessage(bridge({{"type", "state"}, {"playing", false}, {"position", 20}})));
        QTest::qWait(100);
        QCOMPARE(player.position(), 20.0);

        // A new document says hello, and forgets the old one's track.
        QVERIFY(player.handleConsoleMessage(bridge({{"type", "hello"}})));
        QVERIFY(!player.hasTrack());
        QVERIFY(!player.connected());
    }

    void playerReportsSeeks() {
        Player player(QUrl("about:blank"));
        QSignalSpy track(&player, &Player::trackChanged);
        QSignalSpy state(&player, &Player::stateChanged);
        QSignalSpy seeked(&player, &Player::seeked);
        // A hello before anything played leaves nothing to reset.
        QVERIFY(player.handleConsoleMessage(bridge({{"type", "hello"}})));
        QCOMPARE(track.size(), 0);
        QCOMPARE(state.size(), 0);

        QVERIFY(player.handleConsoleMessage(bridge({{"type", "state"}, {"playing", false}, {"position", 0}})));
        QCOMPARE(state.size(), 1);
        QVERIFY(player.handleConsoleMessage(bridge({{"type", "state"}, {"playing", true}, {"position", 0.5}})));
        QCOMPARE(state.size(), 2);
        QCOMPARE(seeked.size(), 0);
        // A seek that keeps the same playback state and volume reports only the seek.
        QVERIFY(player.handleConsoleMessage(bridge({{"type", "state"}, {"playing", true}, {"position", 90}, {"seeked", true}})));
        QCOMPARE(state.size(), 2);
        QCOMPARE(seeked.size(), 1);
        QCOMPARE(seeked.first().first().toDouble(), 90.0);
    }

    void playerSendsCommands() {
        Player player(QUrl("about:blank"));
        QSignalSpy command(&player, &Player::command);
        player.playPause();
        QVERIFY(command.takeFirst().first().toString().contains("__orchardCommand('play', 0)"));
        player.handleConsoleMessage(bridge({{"type", "state"}, {"playing", true}, {"position", 0}}));
        player.playPause();
        QVERIFY(command.takeFirst().first().toString().contains("'pause'"));
        player.setVolume(4);
        QVERIFY(command.takeFirst().first().toString().contains("('volume', 1)"));
        player.handleConsoleMessage(bridge({{"type", "track"}, {"id", "a"}, {"title", "t"}, {"duration", 100}}));
        player.seekTo(500);
        QVERIFY(command.takeFirst().first().toString().contains("('seek', 100)"));
        player.seekTo(-5);
        QVERIFY(command.takeFirst().first().toString().contains("('seek', 0)"));
    }

    void playerKeepsOnlyHttpsArtwork() {
        Player player(QUrl("about:blank"));
        QSignalSpy track(&player, &Player::trackChanged);
        player.handleConsoleMessage(bridge({{"type", "track"}, {"id", "1"}, {"artwork", "file:///etc/passwd"}}));
        QVERIFY(player.artworkUrl().isEmpty());
        player.handleConsoleMessage(bridge({{"type", "track"}, {"id", "1"}, {"artwork", "https://a/b.jpg"}}));
        QCOMPARE(player.artworkUrl(), QString("https://a/b.jpg"));
        // The same track again announces nothing.
        player.handleConsoleMessage(bridge({{"type", "track"}, {"id", "1"}, {"artwork", "https://a/b.jpg"}}));
        QCOMPARE(track.size(), 2);
    }

    void playerTracksDrm() {
        Player player(QUrl("about:blank"));
        QCOMPARE(player.drm(), Player::Drm::Unknown);
        QVERIFY(player.handleConsoleMessage(bridge({{"type", "drm"}, {"ok", false}})));
        QVERIFY(player.drmUnavailable());
        QVERIFY(player.handleConsoleMessage(bridge({{"type", "drm"}, {"ok", true}})));
        QCOMPARE(player.drm(), Player::Drm::Ready);
    }

    void widevinePicksTheNewest() {
        QTemporaryDir chromium, chrome;
        const QString lib = "/_platform_specific/linux_x64/libwidevinecdm.so";
        for (const char *version : {"4.10.2830.0", "4.10.3112.0", "not-a-version"}) {
            QVERIFY(QDir().mkpath(QFileInfo(chromium.path() + '/' + QString(version) + lib).absolutePath()));
            QVERIFY(write(chromium.path() + '/' + QString(version) + lib, "cdm"));
        }
        QVERIFY(QDir().mkpath(QFileInfo(chrome.path() + lib).absolutePath()));
        QVERIFY(write(chrome.path() + lib, "cdm"));

        qunsetenv("ORCHARD_WIDEVINE_PATH");
        QCOMPARE(Widevine::find({chrome.path(), chromium.path()}), chromium.path() + "/4.10.3112.0" + lib);
        QCOMPARE(Widevine::find({chrome.path()}), chrome.path() + lib);
        QVERIFY(Widevine::find({chromium.path() + "/missing"}).isEmpty());

        qputenv("ORCHARD_WIDEVINE_PATH", (chrome.path() + lib).toUtf8());
        QCOMPARE(Widevine::find({chromium.path()}), chrome.path() + lib);
        qputenv("ORCHARD_WIDEVINE_PATH", "/nowhere/libwidevinecdm.so");
        QVERIFY(Widevine::find({chromium.path()}).isEmpty());
        qunsetenv("ORCHARD_WIDEVINE_PATH");
    }

    void mprisDescribesTheTrack() {
        Player player(QUrl("about:blank"));
        QCOMPARE(Mpris::playbackStatus(player), QString("Stopped"));
        QVariantMap empty = Mpris::metadata(player);
        QCOMPARE(empty.value("mpris:trackid").value<QDBusObjectPath>().path(),
                 QString("/org/mpris/MediaPlayer2/TrackList/NoTrack"));

        player.handleConsoleMessage(
            bridge({{"type", "track"}, {"id", "i.ABC-12.x"}, {"title", "Song"}, {"artist", "Band"}, {"album", "Record"}, {"artwork", "https://a/b.jpg"}, {"duration", 2.5}}));
        const QVariantMap map = Mpris::metadata(player);
        const QString path = map.value("mpris:trackid").value<QDBusObjectPath>().path();
        QVERIFY(path.startsWith("/org/orchard/track/t"));
        QVERIFY(!path.contains('.'));
        QCOMPARE(map.value("xesam:title").toString(), QString("Song"));
        QCOMPARE(map.value("xesam:artist").toStringList(), QStringList{"Band"});
        QCOMPARE(map.value("xesam:album").toString(), QString("Record"));
        QCOMPARE(map.value("mpris:artUrl").toString(), QString("https://a/b.jpg"));
        QCOMPARE(map.value("mpris:length").toLongLong(), 2500000LL);
        QCOMPARE(Mpris::playbackStatus(player), QString("Paused"));

        // SetPosition only seeks the track it names.
        Mpris mpris(&player);
        auto *adaptor = mpris.findChild<MprisPlayer *>();
        QVERIFY(adaptor);
        QSignalSpy command(&player, &Player::command);
        adaptor->SetPosition(QDBusObjectPath("/org/orchard/track/tother"), 1000000);
        QVERIFY(command.isEmpty());
        adaptor->SetPosition(QDBusObjectPath(path), 3000000);
        QVERIFY(command.isEmpty());
        adaptor->SetPosition(QDBusObjectPath(path), 1000000);
        QCOMPARE(command.size(), 1);
        QVERIFY(command.first().first().toString().contains("('seek', 1)"));
    }

    void themeFallsBack() {
        QTemporaryDir dir;
        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#FFD60A"));
        QCOMPARE(theme.accentForeground(), QColor("black"));
        QVERIFY(!theme.light());
        QCOMPARE(theme.radius(), 0);
    }

    void themeReadsThePalette() {
        QTemporaryDir dir;
        QVERIFY(QDir(dir.path()).mkpath("theme"));
        QVERIFY(write(dir.path() + "/theme/colors.toml", "mode = \"light\"\n"
                                                         "theme_type = \"dark\"\n"
                                                         "accent = \"#112233\"\n"
                                                         "bg = #fafafa # paper\n"
                                                         "foreground = '#202020'\n"
                                                         "color1 = \"#aa0000\"\n"));

        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#112233"));
        QCOMPARE(theme.accentForeground(), QColor("white"));
        QCOMPARE(theme.background(), QColor("#fafafa"));
        QCOMPARE(theme.foreground(), QColor("#202020"));
        QCOMPARE(theme.colors().value("red").value<QColor>(), QColor("#aa0000"));
        QVERIFY(theme.light());
    }

    void themeAsksHyprlandAgainOnlyWhenItReloads() {
        // The fake Hyprland lives outside the theme directory, whose changes
        // the Theme also follows.
        QTemporaryDir dir, hypr;
        FakeHyprlandSocket control;
        control.response = "{\"int\":4}";
        QVERIFY(control.listen(hypr.filePath("control.sock")));
        QLocalServer events;
        QVERIFY(events.listen(hypr.filePath("events.sock")));

        // Asked once on start; connecting the event socket right away reuses it.
        Theme theme(dir.path(), nullptr, control.path(), events.fullServerName());
        QTRY_VERIFY(events.hasPendingConnections());
        QLocalSocket *hyprland = events.nextPendingConnection();
        QTRY_COMPARE(theme.radius(), 4);
        QCOMPARE(control.calls, 1);

        control.response = "{\"int\":10}";
        QTest::qWait(300);
        QCOMPARE(control.calls, 1);
        // Events arrive in pieces; only a whole configreloaded line counts.
        hyprland->write("activewindow>>kitty,~\nconfigrel");
        hyprland->flush();
        QTest::qWait(100);
        QCOMPARE(control.calls, 1);
        hyprland->write("oaded>>\n");
        QTRY_COMPARE(theme.radius(), 10);
        QCOMPARE(control.calls, 2);
    }

    void themeReachesHyprlandOnceItListens() {
        QTemporaryDir dir, hypr;
        FakeHyprlandSocket control;
        control.response = "{\"int\":4}";
        QVERIFY(control.listen(hypr.filePath("control.sock")));
        Theme theme(dir.path(), nullptr, control.path(), hypr.filePath("events.sock"));
        QTRY_COMPARE(theme.radius(), 4);

        control.response = "{\"int\":8}";
        QLocalServer events;
        QVERIFY(events.listen(hypr.filePath("events.sock")));
        QTRY_VERIFY_WITH_TIMEOUT(events.hasPendingConnections(), 5000);
        QTRY_COMPARE(theme.radius(), 8);
    }

    void translatorFallsBackToEnglish() {
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("en"));
        QVERIFY(translator.translate("Main", "Save").isNull());
    }

    void translatorFollowsTheLanguageFile() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/language", "pt-BR\n"));
        QVERIFY(write(dir.path() + "/pt.json", R"({"Save": "Guardar", "Open": "Abrir"})"));
        QVERIFY(write(dir.path() + "/pt-BR.json", R"({"Save": "Salvar"})"));

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("pt-BR"));
        QCOMPARE(translator.translate("Main", "Save"), QString("Salvar"));
        QCOMPARE(translator.translate("Main", "Open"), QString("Abrir"));
        QVERIFY(translator.translate("Main", "Quit").isNull());
    }

    void translatorSeesAFirstPick() {
        // Before the first pick there is no ~/.config/omarchy to watch.
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/da.json", R"({"Save": "Gem"})"));
        Translator translator(dir.path() + "/omarchy/language", dir.path());
        QVERIFY(QDir(dir.path()).mkpath("omarchy"));
        QVERIFY(write(dir.path() + "/omarchy/language", "da\n"));
        QTRY_COMPARE(translator.translate("Main", "Save"), QString("Gem"));
    }

    void translatorPicksPluralForms() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/language", "ru\n"));
        QVERIFY(write(dir.path() + "/en.json", R"({"%n clips": {"one": "%n clip", "other": "%n clips"},
                                                   "%n files": {"one": "%n file", "other": "%n files"}})"));
        QVERIFY(write(dir.path() + "/ru.json", R"({"%n clips": {"one": "%n клип", "few": "%n клипа", "many": "%n клипов", "other": "%n клипа"}})"));

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 21), QString("%n клип"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 22), QString("%n клипа"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 25), QString("%n клипов"));
        // An untranslated counted string falls back to English, with English rules.
        QCOMPARE(translator.translate("Main", "%n files", nullptr, 21), QString("%n files"));
    }

    void englishCatalogListsEveryString() {
        // en.json is what translators work from: every text the sources
        // translate is in it, as itself or, when counted, as its English
        // plural forms, and nothing else is.
        const QString sources = QFileInfo(QFINDTESTDATA("../src/Main.qml")).absolutePath();
        QStringList problems;
        const QMap<QString, bool> used = translatables(sources, &problems);
        const QJsonObject english = readCatalog(sources + "/i18n/en.json");
        for (auto it = used.begin(); it != used.end(); ++it) {
            const QJsonValue value = english.value(it.key());
            if (value.isUndefined())
                problems << "missing from en.json: " + it.key();
            else if (it.value() && (value.toObject().keys() != QStringList{"one", "other"}
                                    || value.toObject().value("other").toString() != it.key()))
                problems << "counted, so needs its one and other forms: " + it.key();
            else if (!it.value() && value.toString() != it.key())
                problems << "should be itself: " + it.key();
        }
        for (const QString &key : english.keys())
            if (!used.contains(key))
                problems << "in en.json but no source translates it: " + key;
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    void catalogsMatchTheEnglishOne() {
        // A catalog may lack a string (it shows in English meanwhile), but what
        // it has translates something in en.json, with the same placeholders,
        // and a counted string has every form its language uses.
        const QString folder = QFileInfo(QFINDTESTDATA("../src/i18n/en.json")).absolutePath();
        const QJsonObject english = readCatalog(folder + "/en.json");
        QStringList problems;
        for (const QFileInfo &file : QDir(folder).entryInfoList({"*.json"}, QDir::Files)) {
            const QString code = file.completeBaseName();
            const QJsonObject catalog = readCatalog(file.filePath());
            if (catalog.isEmpty())
                problems << code + ": not a JSON object, or empty";
            // Some languages reach a form only at a million ("many" in French).
            QSet<QString> categories{"other", Translator::pluralCategory(code, 1000000)};
            for (long long n = 0; n <= 1000; ++n)
                categories << Translator::pluralCategory(code, n);
            for (auto it = catalog.begin(); it != catalog.end(); ++it) {
                const QString where = code + ": " + it.key() + ": ";
                const QJsonValue source = english.value(it.key());
                if (source.isUndefined()) {
                    problems << where + "not in en.json";
                } else if (source.isString()) {
                    if (!it.value().isString() || it.value().toString().isEmpty())
                        problems << where + "needs a translation";
                    else if (placeholders(it.value().toString()) != placeholders(it.key()))
                        problems << where + "has other placeholders than the English";
                } else {
                    const QJsonObject forms = it.value().toObject();
                    const QStringList wanted = placeholders(source.toObject().value("other").toString());
                    for (const QString &category : categories)
                        if (forms.value(category).toString().isEmpty())
                            problems << where + "needs its " + category + " form";
                    // A form other than "other" may say its number in words.
                    for (auto form = forms.begin(); form != forms.end(); ++form) {
                        const QStringList has = placeholders(form.value().toString());
                        QStringList needed = wanted;
                        if (form.key() != "other")
                            needed.removeIf([&](const QString &p) { return p.endsWith('n') && !has.contains(p); });
                        if (has != needed)
                            problems << where + form.key() + " has other placeholders than the English";
                    }
                }
            }
        }
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    void pageThemeUsesThePalette() {
        QTemporaryDir dir;
        QVERIFY(QDir(dir.path()).mkpath("theme"));
        QVERIFY(write(dir.path() + "/theme/colors.toml", "mode = \"light\"\n"
                                                         "accent = \"#112233\"\n"
                                                         "background = \"#fafafa\"\n"
                                                         "foreground = \"#202020\"\n"
                                                         "selection = \"#ccddee\"\n"));
        Theme theme(dir.path());
        PageTheme page(&theme);
        const QString css = PageTheme::css(theme);
        QVERIFY(css.contains("color-scheme:light"));
        QVERIFY(css.contains("--pageBG:#fafafa!important"));
        QVERIFY(css.contains("--pageBG-rgb:250,250,250!important"));
        QVERIFY(css.contains("--systemPrimary:#202020!important"));
        QVERIFY(css.contains("--keyColor:#112233!important"));
        QVERIFY(css.contains("--navSidebarSelectedState:#ccddee!important"));
        // Artwork-tinted pages restyle the app's container with Apple's
        // on-light and on-dark variants; those name the theme's colors too.
        QVERIFY(css.contains(":root .app-container.app-container{"));
        QVERIFY(css.contains("--systemPrimary-onDark:#202020!important"));
        QVERIFY(css.contains("--systemSecondary-vibrantOnLight-blended-plusD:"));
        QVERIFY(css.contains("--joe-color:#fafafa!important"));
        QVERIFY(css.contains("--button-pill-background-color:#112233!important"));
        // scrollbar-color inherits from :root rather than matching every node with *.
        QVERIFY(css.contains("scrollbar-color:"));
        QVERIFY(!css.contains("*{"));
        // Every placeholder was filled.
        QVERIFY(!css.contains(QRegularExpression("%\\d")));
        // A key the theme leaves out is derived, never left empty.
        QVERIFY(!css.contains(":!important"));
        // The CSS reaches the page as a string literal, not as code.
        QVERIFY(page.script().contains("'music.apple.com'"));
        // Apple Music Classical shares Apple Music's colors, and its own
        // player's are named too.
        QVERIFY(page.script().contains("'classical.music.apple.com'"));
        QVERIFY(css.contains("--chromePlayerBGFill:"));
        // It goes in before the page has an <html>, and back when Apple drops it.
        QVERIFY(page.script().contains("MutationObserver"));
        QVERIFY(page.script().endsWith("\");"));

        // A theme with only its base colors: selection and muted come from
        // them, not from the dark fallback palette or the background.
        QVERIFY(write(dir.path() + "/theme/colors.toml", "accent = \"#112233\"\n"
                                                         "background = \"#fafafa\"\n"
                                                         "foreground = \"#202020\"\n"));
        Theme sparse(dir.path());
        const QString derived = PageTheme::css(sparse);
        QVERIFY(!derived.contains("--navSidebarSelectedState:#fafafa"));
        QVERIFY(!derived.contains("#3a3a40"));
        QVERIFY(!derived.contains("#5c5c66"));

        // A muted color meant for borders (Nord's, 1.7:1 on its background)
        // is too faint for text: secondary text fades only as far as 4.5:1.
        QVERIFY(write(dir.path() + "/theme/colors.toml", "background = \"#2e3440\"\n"
                                                         "foreground = \"#d8dee9\"\n"
                                                         "muted = \"#4c566a\"\n"));
        Theme nord(dir.path());
        const QString nordCss = PageTheme::css(nord);
        QVERIFY(!nordCss.contains("--systemSecondary:#4c566a"));
        const QColor secondary(QRegularExpression("--systemSecondary:(#[0-9a-f]{6})").match(nordCss).captured(1));
        QVERIFY(secondary.isValid());
        auto linear = [](double v) { return v <= .04045 ? v / 12.92 : std::pow((v + .055) / 1.055, 2.4); };
        auto luminance = [&](const QColor &c) {
            return .2126 * linear(c.redF()) + .7152 * linear(c.greenF()) + .0722 * linear(c.blueF());
        };
        const double ratio = (luminance(secondary) + .05) / (luminance(QColor("#2e3440")) + .05);
        QVERIFY2(ratio >= 4.5 && ratio < 5.5, qPrintable(QString::number(ratio)));

        // One that reads is kept as it is.
        QVERIFY(write(dir.path() + "/theme/colors.toml", "background = \"#2e3440\"\n"
                                                         "foreground = \"#d8dee9\"\n"
                                                         "muted = \"#a0a8b8\"\n"));
        Theme readable(dir.path());
        QVERIFY(PageTheme::css(readable).contains("--systemSecondary:#a0a8b8!important"));
    }

    void pageThemeRestylesOnlyWhenTheCssChanges() {
        QTemporaryDir dir, hypr;
        QVERIFY(QDir(dir.path()).mkpath("theme"));
        QVERIFY(write(dir.path() + "/theme/colors.toml", "accent = \"#112233\"\n"));
        FakeHyprlandSocket control;
        control.response = "{\"int\":4}";
        QVERIFY(control.listen(hypr.filePath("control.sock")));
        QLocalServer events;
        QVERIFY(events.listen(hypr.filePath("events.sock")));
        Theme theme(dir.path(), nullptr, control.path(), events.fullServerName());
        QTRY_VERIFY(events.hasPendingConnections());
        QLocalSocket *hyprland = events.nextPendingConnection();
        QTRY_COMPARE(theme.radius(), 4);

        PageTheme page(&theme);
        QSignalSpy themeChanged(&theme, &Theme::changed);
        QSignalSpy pageChanged(&page, &PageTheme::changed);
        const QString before = page.script();

        // The window's corners change, which the page doesn't show.
        control.response = "{\"int\":10}";
        hyprland->write("configreloaded>>\n");
        QTRY_COMPARE(theme.radius(), 10);
        QCOMPARE(themeChanged.size(), 1);
        QCOMPARE(pageChanged.size(), 0);
        QCOMPARE(page.script(), before);

        // A new accent does restyle it.
        QVERIFY(write(dir.path() + "/theme/colors.toml", "accent = \"#445566\"\n"));
        QTRY_COMPARE(pageChanged.size(), 1);
        QVERIFY(page.script() != before);
        QVERIFY(page.script().contains("#445566"));
    }

    void startPageRemembersTheLanding() {
        QTemporaryDir dir;
        const QString file = dir.path() + "/state/start-page";

        // Nothing kept yet: Apple Music's root, which redirects.
        QCOMPARE(StartPage(file).url(), QUrl(StartPage::root));

        // A storefront's page is kept, and opened next time.
        StartPage(file).landed(QUrl("https://music.apple.com/de/home"));
        QCOMPARE(StartPage(file).url(), QUrl("https://music.apple.com/de/home"));
        StartPage(file).landed(QUrl("https://music.apple.com/us/new?l=es-MX"));
        QCOMPARE(StartPage(file).url(), QUrl("https://music.apple.com/us/new?l=es-MX"));
        // Apple Music Classical lands on the storefront itself, and is
        // opened next time just the same.
        StartPage(file).landed(QUrl("https://classical.music.apple.com/de"));
        QCOMPARE(StartPage(file).url(), QUrl("https://classical.music.apple.com/de"));
        StartPage(file).landed(QUrl("https://music.apple.com/us/new?l=es-MX"));
        QCOMPARE(StartPage(file).url(), QUrl("https://music.apple.com/us/new?l=es-MX"));

        // Anything else is not a landing, and leaves the kept one alone.
        for (const char *other : {"https://music.apple.com/", "http://music.apple.com/de/home",
                                  "https://evil.example/de/home", "https://music.apple.com/de/album/x/123",
                                  "https://music.apple.com:8443/de/home", "https://music.apple.com/de/home#x",
                                  "https://classical.music.apple.com/de/album/x/123",
                                  "https://classical.music.apple.com.evil.example/de", "about:blank"}) {
            QVERIFY2(!StartPage::isLanding(QUrl(other)), other);
            StartPage(file).landed(QUrl(other));
        }
        QCOMPARE(StartPage(file).url(), QUrl("https://music.apple.com/us/new?l=es-MX"));

        // A file that doesn't hold a landing counts as none.
        QVERIFY(write(file, "javascript:alert(1)\n"));
        QCOMPARE(StartPage(file).url(), QUrl(StartPage::root));

        // Without a file nothing is read or written.
        StartPage none;
        none.landed(QUrl("https://music.apple.com/de/home"));
        QCOMPARE(none.url(), QUrl(StartPage::root));
    }

    void windowLoadsAndAnswersTheKeyboard() {
        // A temp language and theme, so the test never depends on the desktop's.
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language");
        QCoreApplication::installTranslator(&translator);
        Theme theme(dir.path());
        // No Widevine, so the window has to say so.
        Player player(QUrl("about:blank"), QString());
        PageTheme pageTheme(&theme);

        QQmlApplicationEngine engine;
        QStringList warnings;
        connect(&engine, &QQmlEngine::warnings, this, [&](const QList<QQmlError> &errors) {
            for (const auto &error : errors)
                warnings << error.toString();
        });
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("player", &player);
        engine.rootContext()->setContextProperty("pageTheme", &pageTheme);
        StartPage startPage;
        engine.rootContext()->setContextProperty("startPage", &startPage);
        engine.rootContext()->setContextProperty("privateProfile", true);
        engine.load(QUrl("qrc:/Main.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window);
        QVERIFY(QTest::qWaitForWindowExposed(window));
        window->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(window));

        auto *banner = item(window->contentItem(), "banner");
        QVERIFY(banner);
        QVERIFY(banner->isVisible());
        QVERIFY(item(window->contentItem(), "bannerText")->property("text").toString().contains("Widevine"));

        // Once the page reports working DRM, a CDM was found after all, and
        // the banner drops its inner controls.
        player.handleConsoleMessage(bridge({{"type", "drm"}, {"ok", true}}));
        QTRY_VERIFY(!banner->isVisible());
        QVERIFY(!item(window->contentItem(), "bannerText"));

        // The title says what plays, for the window switcher.
        QCOMPARE(window->title(), QString("Orchard"));
        player.handleConsoleMessage(bridge({{"type", "track"}, {"id", "1"}, {"title", "Song"}, {"artist", "Band"}}));
        QCOMPARE(window->title(), QString("Song by Band"));

        // The transport shortcuts reach the page as commands.
        QSignalSpy command(&player, &Player::command);
        QTest::keyClick(window, Qt::Key_P, Qt::ControlModifier);
        QTest::keyClick(window, Qt::Key_Period, Qt::ControlModifier);
        QCOMPARE(command.size(), 2);
        QVERIFY(command.at(0).first().toString().contains("'play'"));
        QVERIFY(command.at(1).first().toString().contains("'next'"));

        // The shortcuts are made the first time they're asked for.
        QVERIFY(!window->findChild<QObject *>("help"));
        QTest::keyClick(window, Qt::Key_F1);
        auto *help = window->findChild<QObject *>("help");
        QVERIFY(help);
        QTRY_VERIFY(help->property("opened").toBool());
        // A Material popup animates out: `opened` drops at once, `visible` after.
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!help->property("visible").toBool());

        // A security key sign-in: the dialog follows the request's states.
        FakeKeyRequest fake;
        auto *request = &fake;
        QVERIFY(!window->findChild<QObject *>("securityKey"));
        QMetaObject::invokeMethod(window, "showSecurityKey", Q_ARG(QVariant, QVariant::fromValue<QObject *>(request)));
        auto *key = window->findChild<QObject *>("securityKey");
        QVERIFY(key);
        QTRY_VERIFY(key->property("opened").toBool());
        QCOMPARE(key->property("heading").toString(), QString("Touch your security key"));
        QCOMPARE(key->property("message").toString(), QString("Touch your key to sign in to apple.com."));

        // The key asks for its PIN: typed and sent with Enter.
        fake.ask(2, 0, 8);
        QCOMPARE(key->property("heading").toString(), QString("Enter your security key's PIN"));
        for (const char c : {'1', '2', '3', '4'})
            QTest::keyClick(window, c);
        QTest::keyClick(window, Qt::Key_Return);
        QCOMPARE(fake.pin, QString("1234"));
        fake.ask(2, 2, 7);
        QCOMPARE(key->property("pinError").toString(), QString("Wrong PIN. 7 attempts left."));
        if (const QByteArray shot = qgetenv("ORCHARD_TEST_SHOT"); !shot.isEmpty())
            window->grabWindow().save(QString::fromLocal8Bit(shot));

        // A half-typed PIN and the wrong-PIN line go once the key moves on.
        QTest::keyClick(window, '9');
        fake.setState(3);
        QCOMPARE(key->property("pinError").toString(), QString());
        QCOMPARE(window->findChild<QObject *>("securityKeyPin")->property("text").toString(), QString());

        // A failure says why; Escape declines and closes.
        fake.failureReason = 1;
        fake.setState(4);
        QVERIFY(key->property("message").toString().contains("isn't registered"));
        QTest::keyClick(window, Qt::Key_Escape);
        QVERIFY(fake.cancelled);
        QTRY_VERIFY(!key->property("visible").toBool());

        // Done closes it without a word.
        QMetaObject::invokeMethod(key, "show", Q_ARG(QVariant, QVariant::fromValue<QObject *>(request)));
        fake.setState(6);
        QTRY_VERIFY(!key->property("visible").toBool());
        QCOMPARE(fake.lateReads, 0);

        // Runs a script in the page and waits for its answer, as text.
        auto *web = item(window->contentItem(), "web");
        QVERIFY(web);
        auto *settings = web->property("settings").value<QObject *>();
        QVERIFY(settings);
        QCOMPARE(settings->property("autoLoadIconsForPage").toBool(), false);
        QCOMPARE(settings->property("pdfViewerEnabled").toBool(), false);
        QCOMPARE(settings->property("dnsPrefetchEnabled").toBool(), true);
        auto evaluate = [&](const QString &script) {
            QObject answer;
            answer.setObjectName("\x01pending");
            QJSValue holder = engine.newQObject(&answer);
            QQmlEngine::setObjectOwnership(&answer, QQmlEngine::CppOwnership);
            const QJSValue callback =
                engine.evaluate("(function (h) { return function (r) { h.objectName = String(r) } })").call({holder});
            QMetaObject::invokeMethod(web, "runJavaScript", Q_ARG(QString, script), Q_ARG(QJSValue, callback));
            if (!QTest::qWaitFor([&] { return answer.objectName() != "\x01pending"; }, 5000))
                return QString("no answer");
            return answer.objectName();
        };
        QTRY_VERIFY(!web->property("loading").toBool());
        // Stands in for the bridge, so the page shows which command reached it,
        // and marks the document, so a reload would show.
        QCOMPARE(evaluate("window.__orchardCommand = function (name) { window.__orchardLast = name }; 'ready'"),
                 QString("ready"));
        QCOMPARE(evaluate("document.visibilityState"), QString("visible"));

        // The window hands Qt's quit to the test rather than to the app.
        disconnect(&engine, &QQmlEngine::quit, qApp, nullptr);
        QSignalSpy quit(&engine, &QQmlEngine::quit);
        Mpris mpris(&player);
        mpris.setWindow(window);
        auto *root = mpris.findChild<MprisRoot *>();
        QVERIFY(root);

        // The page has the keyboard, as it does when the user closes it.
        web->forceActiveFocus();
        QVERIFY(web->hasActiveFocus());
        // Ctrl+W hides the window into the bar: no quit, the page lives on
        // where it was, hidden, and still takes the player's commands.
        QTest::keyClick(window, Qt::Key_W, Qt::ControlModifier);
        QTRY_VERIFY(!window->isVisible());
        QVERIFY(quit.isEmpty());
        QTRY_COMPARE(evaluate("document.visibilityState"), QString("hidden"));
        player.next();
        QTRY_COMPARE(evaluate("String(window.__orchardLast)"), QString("next"));

        // MPRIS's Raise, which a second launch sends too, brings it back on
        // the same document.
        root->Raise();
        QTRY_VERIFY(window->isVisible());
        QVERIFY(QTest::qWaitForWindowExposed(window));
        QTRY_COMPARE(evaluate("document.visibilityState"), QString("visible"));
        QCOMPARE(evaluate("String(window.__orchardLast)"), QString("next"));
        QTRY_VERIFY(web->hasActiveFocus());

        // The compositor's close (Super+W) hides it the same way.
        QVERIFY(!window->close());
        QVERIFY(!window->isVisible());
        QVERIFY(quit.isEmpty());
        root->Raise();
        QTRY_VERIFY(window->isVisible());

        // The switch to the other player is always there; the back and
        // forward arrows wait until there is somewhere to go, then take the
        // view back and forward.
        auto *history = item(window->contentItem(), "history");
        auto *back = item(window->contentItem(), "historyBack");
        auto *forward = item(window->contentItem(), "historyForward");
        auto *playerSwitch = item(window->contentItem(), "playerSwitch");
        QVERIFY(history && back && forward && playerSwitch);
        QVERIFY(history->isVisible());
        QVERIFY(playerSwitch->isVisible());
        QVERIFY(!back->isVisible());
        QVERIFY(!forward->isVisible());
        QCOMPARE(playerSwitch->property("label").toString(), QString("Switch to Apple Music Classical"));

        // The buttons sit centred on Apple's logo and end where its sidebar's
        // items end, as the page reports them, but never over the logo.
        auto *webItem = item(window->contentItem(), "web");
        auto layout = [&](const QByteArray &json) {
            QMetaObject::invokeMethod(window, "handleLayoutMessage", Q_ARG(QVariant, QString("orchard-layout:" + json)));
        };
        const qreal top = webItem->y();
        layout(R"({"rtl":false,"logoLeft":38,"logoRight":142,"logoMiddle":35,"itemsLeft":33,"itemsRight":234})");
        QCOMPARE(history->x() + history->width(), 234.0);
        QCOMPARE(history->y() + history->height() / 2, top + 35);
        // A long logo pushes them past the items' end rather than over it.
        layout(R"({"rtl":false,"logoLeft":38,"logoRight":220,"logoMiddle":35,"itemsLeft":33,"itemsRight":234})");
        QCOMPARE(history->x(), 228.0);
        // A right-to-left storefront has its sidebar on the right.
        layout(R"({"rtl":true,"logoLeft":900,"logoRight":1004,"logoMiddle":40,"itemsLeft":808,"itemsRight":1009})");
        QCOMPARE(history->x(), 808.0);
        // Anything else is ignored, and the buttons keep their old place.
        layout(R"({"rtl":false,"logoLeft":"x","logoRight":142,"logoMiddle":35,"itemsLeft":33,"itemsRight":234})");
        QCOMPARE(history->x() + history->width(), 248.0);
        QCOMPARE(history->y() + history->height() / 2, top + 42);
        layout("not json");
        QCOMPARE(history->x() + history->width(), 248.0);

        // The switch keeps the storefront and the language, and falls back
        // to Apple's root, which picks them, when the page has none.
        auto switchTarget = [&](const QString &from, bool toClassical) {
            QVariant target;
            QMetaObject::invokeMethod(window, "switchTarget", Q_RETURN_ARG(QVariant, target), Q_ARG(QVariant, from),
                                      Q_ARG(QVariant, toClassical));
            return target.toString();
        };
        QCOMPARE(switchTarget("https://music.apple.com/de/album/x/123", true),
                 QString("https://classical.music.apple.com/de"));
        QCOMPARE(switchTarget("https://music.apple.com/us/new?l=es-MX", true),
                 QString("https://classical.music.apple.com/us?l=es-MX"));
        QCOMPARE(switchTarget("https://classical.music.apple.com/de/browse/catalog", false),
                 QString("https://music.apple.com/de"));
        QCOMPARE(switchTarget("about:blank", true), QString("https://classical.music.apple.com/"));
        // Only a language code goes along, never anything else from the URL.
        QCOMPARE(switchTarget("https://music.apple.com/us/new?l=x%26y%3Dz", true),
                 QString("https://classical.music.apple.com/us"));
        // Each page's title says it has loaded, before the next one opens.
        const QUrl first("data:text/html,<title>first</title>"), second("data:text/html,<title>second</title>");
        web->setProperty("url", first);
        QTRY_COMPARE(web->property("title").toString(), QString("first"));
        web->setProperty("url", second);
        QTRY_COMPARE(web->property("title").toString(), QString("second"));
        QTRY_VERIFY(back->isVisible());
        QVERIFY(forward->isVisible());
        QTRY_VERIFY(back->isEnabled());
        QVERIFY(!forward->isEnabled());
        QMetaObject::invokeMethod(back, "clicked");
        QTRY_COMPARE(web->property("title").toString(), QString("first"));
        QTRY_VERIFY(forward->isEnabled());
        QMetaObject::invokeMethod(forward, "clicked");
        QTRY_COMPARE(web->property("title").toString(), QString("second"));
        QTRY_VERIFY(!forward->isEnabled());

        // Hidden and quiet, the page rests: frozen first, then discarded.
        enum { Active, Frozen, Discarded };
        auto lifecycle = [&] { return web->property("lifecycleState").toInt(); };
        auto pending = [&] { return window->property("pendingCommands").toList().size(); };
        window->setProperty("restCheck", 50);
        window->setProperty("discardAfter", 300);
        // Playing keeps it awake.
        player.handleConsoleMessage(bridge({{"type", "state"}, {"playing", true}}));
        QVERIFY(!window->close());
        QTest::qWait(400);
        QCOMPARE(lifecycle(), int(Active));
        player.handleConsoleMessage(bridge({{"type", "state"}, {"playing", false}}));
        QTRY_COMPARE(lifecycle(), int(Frozen));
        QTRY_COMPARE(lifecycle(), int(Discarded));
        // What it played stays in the bar, ready to play again.
        QVERIFY(player.connected());

        // A command wakes it, and waits for the bridge on the page that
        // loads again.
        player.play();
        QCOMPARE(lifecycle(), int(Active));
        QCOMPARE(pending(), 1);
        QTRY_COMPARE(web->property("title").toString(), QString("second"));
        QTRY_VERIFY(!web->property("loading").toBool());
        QCOMPARE(evaluate("window.__orchardCommand = function (name) { window.__orchardLast = name }; 'ready'"),
                 QString("ready"));
        player.handleConsoleMessage(bridge({{"type", "hello"}}));
        QCOMPARE(pending(), 1);
        player.handleConsoleMessage(bridge({{"type", "state"}, {"playing", false}}));
        QCOMPARE(pending(), 0);
        QTRY_COMPARE(evaluate("String(window.__orchardLast)"), QString("play"));

        // Still hidden and quiet, so it freezes again; showing it wakes it.
        QTRY_COMPARE(lifecycle(), int(Frozen));
        window->setProperty("restCheck", 60 * 1000);
        root->Raise();
        QTRY_VERIFY(window->isVisible());
        QCOMPARE(lifecycle(), int(Active));
        QTRY_COMPARE(evaluate("document.visibilityState"), QString("visible"));

        // MPRIS's Quit and Ctrl+Q both quit.
        root->Quit();
        QCOMPARE(quit.size(), 1);
        QVERIFY(QTest::qWaitForWindowExposed(window));
        QTest::keyClick(window, Qt::Key_Q, Qt::ControlModifier);
        QCOMPARE(quit.size(), 2);
        QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join('\n')));
        QCoreApplication::removeTranslator(&translator);

        // Qt quits by sending the application a Quit event, which closes every
        // window and stops if one refuses. Once the window is quitting it lets
        // the close through. This ends the test's event loops too, so it comes
        // last, in the last test.
        QEvent quitEvent(QEvent::Quit);
        QCoreApplication::sendEvent(qApp, &quitEvent);
        QVERIFY(quitEvent.isAccepted());
        QVERIFY(!window->isVisible());
    }
};

// Qt WebEngine must start before the application exists, which QTEST_MAIN
// doesn't allow for.
int main(int argc, char *argv[]) {
    QtWebEngineQuick::initialize();
    // Keeps anything the engine writes out of the user's own folders.
    QStandardPaths::setTestModeEnabled(true);
    QGuiApplication app(argc, argv);
    OrchardTests tests;
    return QTest::qExec(&tests, argc, argv);
}
#include "orchard_tests.moc"
