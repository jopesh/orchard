#pragma once

#include <QDBusAbstractAdaptor>
#include <QDBusObjectPath>
#include <QObject>
#include <QVariantMap>

#include "player.h"

// Puts the Player on the session bus as org.mpris.MediaPlayer2.orchard, so the
// media keys (Omarchy binds them to playerctl), the bar, and the lock screen
// see and control what Apple Music is playing.
class Mpris : public QObject {
    Q_OBJECT

public:
    explicit Mpris(Player *player, QObject *parent = nullptr);
    ~Mpris() override;

    // Registers on the session bus; false, with the reason logged, when it can't.
    bool registerOnBus();
    // Registration failed because another Orchard holds the name.
    bool nameTaken() const { return m_nameTaken; }
    // Tells a running Orchard to show its window; true when one answered.
    static bool raiseExisting();

    Player *player() const { return m_player; }

    // Hands Raise and Quit to the window's present() and quit(). Closing the
    // window only hides it, so Raise has to bring it back, and Quit has to say
    // it is quitting, or the window refuses the close Qt sends on the way out
    // and the app keeps running.
    void setWindow(QObject *window);

    // The xesam/mpris metadata for what's playing.
    static QVariantMap metadata(const Player &player);
    static QString playbackStatus(const Player &player);

signals:
    void raiseRequested();
    void quitRequested();

private:
    void propertiesChanged(const QString &interface, const QVariantMap &changed);

    Player *m_player;
    bool m_registered = false;
    bool m_nameTaken = false;
    QString m_announcedStatus;
    double m_announcedVolume = -1;
    int m_announcedCanControl = -1;
    int m_announcedCanSeek = -1;
};

class MprisRoot : public QDBusAbstractAdaptor {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.mpris.MediaPlayer2")
    Q_PROPERTY(bool CanQuit READ canQuit CONSTANT)
    Q_PROPERTY(bool CanRaise READ canRaise CONSTANT)
    Q_PROPERTY(bool HasTrackList READ hasTrackList CONSTANT)
    Q_PROPERTY(QString Identity READ identity CONSTANT)
    Q_PROPERTY(QString DesktopEntry READ desktopEntry CONSTANT)
    Q_PROPERTY(QStringList SupportedUriSchemes READ supportedUriSchemes CONSTANT)
    Q_PROPERTY(QStringList SupportedMimeTypes READ supportedMimeTypes CONSTANT)

public:
    explicit MprisRoot(Mpris *parent);

    bool canQuit() const { return true; }
    bool canRaise() const { return true; }
    bool hasTrackList() const { return false; }
    QString identity() const { return "Orchard"; }
    QString desktopEntry() const { return "orchard"; }
    QStringList supportedUriSchemes() const { return {}; }
    QStringList supportedMimeTypes() const { return {}; }

public slots:
    void Raise();
    void Quit();

private:
    Mpris *m_mpris;
};

class MprisPlayer : public QDBusAbstractAdaptor {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.mpris.MediaPlayer2.Player")
    Q_PROPERTY(QString PlaybackStatus READ playbackStatus)
    Q_PROPERTY(double Rate READ rate WRITE setRate)
    Q_PROPERTY(double MinimumRate READ rate)
    Q_PROPERTY(double MaximumRate READ rate)
    Q_PROPERTY(QVariantMap Metadata READ metadata)
    Q_PROPERTY(double Volume READ volume WRITE setVolume)
    Q_PROPERTY(qlonglong Position READ position)
    Q_PROPERTY(bool CanGoNext READ canControl)
    Q_PROPERTY(bool CanGoPrevious READ canControl)
    Q_PROPERTY(bool CanPlay READ canControl)
    Q_PROPERTY(bool CanPause READ canControl)
    Q_PROPERTY(bool CanSeek READ canSeek)
    Q_PROPERTY(bool CanControl READ canControlAlways)

public:
    explicit MprisPlayer(Mpris *parent);

    QString playbackStatus() const { return Mpris::playbackStatus(*player()); }
    double rate() const { return 1.0; }
    void setRate(double) {}
    QVariantMap metadata() const { return Mpris::metadata(*player()); }
    double volume() const { return player()->volume(); }
    void setVolume(double volume) { player()->setVolume(volume); }
    qlonglong position() const { return qlonglong(player()->position() * 1e6); }
    bool canControl() const { return player()->connected(); }
    bool canSeek() const { return player()->hasTrack() && player()->duration() > 0; }
    bool canControlAlways() const { return true; }

public slots:
    void Next() { player()->next(); }
    void Previous() { player()->previous(); }
    void Pause() { player()->pause(); }
    void PlayPause() { player()->playPause(); }
    void Stop() { player()->stop(); }
    void Play() { player()->play(); }
    void Seek(qlonglong offset) { player()->seekBy(offset / 1e6); }
    void SetPosition(const QDBusObjectPath &trackId, qlonglong position);
    void OpenUri(const QString &) {}

signals:
    void Seeked(qlonglong position);

private:
    Player *player() const { return m_mpris->player(); }
    Mpris *m_mpris;
};
