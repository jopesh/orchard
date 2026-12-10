#include "player.h"

#include <QJsonDocument>
#include <QLoggingCategory>
#include <QJsonObject>
#include <QtMath>
#include <tuple>

// QT_LOGGING_RULES="orchard.bridge.debug=true" shows what the page reports.
Q_LOGGING_CATEGORY(bridgeLog, "orchard.bridge", QtWarningMsg)

Player::Player(const QUrl &startUrl, const QString &widevinePath, QObject *parent)
    : QObject(parent), m_startUrl(startUrl), m_widevinePath(widevinePath) {
    m_positionClock.start();
}

double Player::position() const {
    double seconds = m_position;
    if (m_playing)
        seconds += m_positionClock.elapsed() / 1000.0;
    return m_duration > 0 ? qMin(seconds, m_duration) : seconds;
}

bool Player::handleConsoleMessage(const QString &message) {
    if (!message.startsWith(QLatin1String(messagePrefix)))
        return false;
    const QJsonObject data = QJsonDocument::fromJson(message.mid(int(qstrlen(messagePrefix))).toUtf8()).object();
    const QString type = data.value("type").toString();
    qCDebug(bridgeLog).noquote() << message.mid(int(qstrlen(messagePrefix)));

    if (type == "hello") {
        pageReset();
    } else if (type == "drm") {
        const Drm drm = data.value("ok").toBool() ? Drm::Ready : Drm::Unavailable;
        if (drm != m_drm) {
            m_drm = drm;
            emit drmChanged();
        }
    } else if (type == "track") {
        // Only https artwork: it goes to the window and to MPRIS clients,
        // which would fetch anything else too.
        QString artwork = data.value("artwork").toString();
        if (QUrl(artwork).scheme() != "https")
            artwork.clear();
        const auto before = std::tie(m_trackId, m_title, m_artist, m_album, m_artworkUrl, m_duration);
        const auto old = std::make_tuple(m_trackId, m_title, m_artist, m_album, m_artworkUrl, m_duration);
        m_trackId = data.value("id").toString();
        m_title = data.value("title").toString();
        m_artist = data.value("artist").toString();
        m_album = data.value("album").toString();
        m_artworkUrl = artwork;
        m_duration = qMax(0.0, data.value("duration").toDouble());
        if (before != old)
            emit trackChanged();
    } else if (type == "state") {
        const double before = position();
        const bool wasConnected = m_connected, wasPlaying = m_playing;
        const double wasVolume = m_volume;
        m_connected = true;
        m_playing = data.value("playing").toBool();
        m_volume = qBound(0.0, data.value("volume").toDouble(m_volume), 1.0);
        m_position = qMax(0.0, data.value("position").toDouble());
        m_positionClock.restart();
        if (!wasConnected || m_playing != wasPlaying || m_volume != wasVolume)
            emit stateChanged();
        if (data.value("seeked").toBool() || qAbs(m_position - before) > 2)
            emit seeked(m_position);
    }
    return true;
}

void Player::pageReset() {
    const bool hadTrack = !m_trackId.isEmpty() || !m_title.isEmpty() || !m_artist.isEmpty()
                       || !m_album.isEmpty() || !m_artworkUrl.isEmpty() || m_duration != 0;
    const bool hadState = m_connected || m_playing;
    m_connected = false;
    m_playing = false;
    m_trackId.clear();
    m_title.clear();
    m_artist.clear();
    m_album.clear();
    m_artworkUrl.clear();
    m_duration = 0;
    m_position = 0;
    if (hadTrack)
        emit trackChanged();
    if (hadState)
        emit stateChanged();
}

void Player::send(const QString &name, double value) {
    // The bridge may not be there yet, or any more, so the call is guarded.
    // Names are Orchard's own fixed words, never text from the page.
    emit command(QString("window.__orchardCommand && window.__orchardCommand('%1', %2)")
                     .arg(name, QString::number(qIsFinite(value) ? value : 0, 'g', 10)));
}

void Player::playPause() { send(m_playing ? "pause" : "play"); }
void Player::play() { send("play"); }
void Player::pause() { send("pause"); }
void Player::stop() { send("stop"); }
void Player::next() { send("next"); }
void Player::previous() { send("previous"); }
void Player::seekTo(double seconds) { send("seek", qMax(0.0, m_duration > 0 ? qMin(seconds, m_duration) : seconds)); }
void Player::setVolume(double volume) { send("volume", qBound(0.0, volume, 1.0)); }
