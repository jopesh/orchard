#pragma once

#include <QElapsedTimer>
#include <QObject>
#include <QString>
#include <QUrl>

// What Apple Music's page is playing, as the injected bridge (bridge.js)
// reports it, and the controls that drive it. The page owns playback; Orchard
// only mirrors it for the window's header and for MPRIS, and sends commands
// back as JavaScript for the web view to run.
class Player : public QObject {
    Q_OBJECT
    Q_PROPERTY(QUrl startUrl READ startUrl CONSTANT)
    Q_PROPERTY(QString widevinePath READ widevinePath CONSTANT)
    Q_PROPERTY(Drm drm READ drm NOTIFY drmChanged)
    Q_PROPERTY(bool drmUnavailable READ drmUnavailable NOTIFY drmChanged)
    Q_PROPERTY(bool drmReady READ drmReady NOTIFY drmChanged)
    Q_PROPERTY(bool connected READ connected NOTIFY stateChanged)
    Q_PROPERTY(bool hasTrack READ hasTrack NOTIFY trackChanged)
    Q_PROPERTY(QString trackId READ trackId NOTIFY trackChanged)
    Q_PROPERTY(QString title READ title NOTIFY trackChanged)
    Q_PROPERTY(QString artist READ artist NOTIFY trackChanged)
    Q_PROPERTY(QString album READ album NOTIFY trackChanged)
    Q_PROPERTY(QString artworkUrl READ artworkUrl NOTIFY trackChanged)
    Q_PROPERTY(double duration READ duration NOTIFY trackChanged)
    Q_PROPERTY(bool playing READ playing NOTIFY stateChanged)
    Q_PROPERTY(double volume READ volume NOTIFY stateChanged)

public:
    enum class Drm { Unknown, Ready, Unavailable };
    Q_ENUM(Drm)

    explicit Player(const QUrl &startUrl = QUrl("https://music.apple.com/"), const QString &widevinePath = {},
                    QObject *parent = nullptr);

    QUrl startUrl() const { return m_startUrl; }
    QString widevinePath() const { return m_widevinePath; }
    Drm drm() const { return m_drm; }
    bool drmUnavailable() const { return m_drm == Drm::Unavailable; }
    bool drmReady() const { return m_drm == Drm::Ready; }
    bool connected() const { return m_connected; }
    bool hasTrack() const { return !m_trackId.isEmpty(); }
    QString trackId() const { return m_trackId; }
    QString title() const { return m_title; }
    QString artist() const { return m_artist; }
    QString album() const { return m_album; }
    QString artworkUrl() const { return m_artworkUrl; }
    double duration() const { return m_duration; }
    bool playing() const { return m_playing; }
    double volume() const { return m_volume; }

    // Seconds into the track now. The page reports the time only when it
    // jumps, so between reports this counts forward on its own while playing.
    double position() const;

    // Takes a console message from the page; true when it came from the
    // bridge, so the window can leave Apple's own logging alone.
    Q_INVOKABLE bool handleConsoleMessage(const QString &message);
    // The page is gone (a new document, or its renderer crashed), and what
    // it was playing with it.
    Q_INVOKABLE void pageReset();

    Q_INVOKABLE void playPause();
    Q_INVOKABLE void play();
    Q_INVOKABLE void pause();
    Q_INVOKABLE void stop();
    Q_INVOKABLE void next();
    Q_INVOKABLE void previous();
    Q_INVOKABLE void seekTo(double seconds);
    Q_INVOKABLE void seekBy(double seconds) { seekTo(position() + seconds); }
    Q_INVOKABLE void setVolume(double volume);

    static constexpr const char *messagePrefix = "orchard-bridge:";

signals:
    void drmChanged();
    void trackChanged();
    void stateChanged();
    // The time jumped (a seek), rather than running on as it plays.
    void seeked(double seconds);
    // JavaScript for the web view to run in the page.
    void command(const QString &script);

private:
    void send(const QString &name, double value = 0);

    QUrl m_startUrl;
    QString m_widevinePath;
    Drm m_drm = Drm::Unknown;
    bool m_connected = false;
    QString m_trackId, m_title, m_artist, m_album, m_artworkUrl;
    double m_duration = 0;
    bool m_playing = false;
    double m_volume = 1;
    double m_position = 0;
    QElapsedTimer m_positionClock;
};
