#include "mpris.h"

#include <QCryptographicHash>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDebug>

namespace {

const char *const service = "org.mpris.MediaPlayer2.orchard";
const char *const path = "/org/mpris/MediaPlayer2";

// An object path may hold only [A-Za-z0-9_], and Apple's ids can hold more
// (library ids carry dots), so the id is hashed into one.
QDBusObjectPath trackPath(const QString &id) {
    if (id.isEmpty())
        return QDBusObjectPath("/org/mpris/MediaPlayer2/TrackList/NoTrack");
    return QDBusObjectPath(QStringLiteral("/org/orchard/track/t")
                           + QString::fromLatin1(QCryptographicHash::hash(id.toUtf8(), QCryptographicHash::Sha1).toHex()));
}

} // namespace

Mpris::Mpris(Player *player, QObject *parent) : QObject(parent), m_player(player) {
    new MprisRoot(this);
    auto *adaptor = new MprisPlayer(this);

    connect(player, &Player::trackChanged, this, [this] {
        if (!m_registered)
            return;
        QVariantMap changed{{"Metadata", metadata(*m_player)}};
        const int canSeek = m_player->hasTrack() && m_player->duration() > 0 ? 1 : 0;
        if (canSeek != m_announcedCanSeek) {
            m_announcedCanSeek = canSeek;
            changed.insert("CanSeek", canSeek == 1);
        }
        const QString status = playbackStatus(*m_player);
        if (status != m_announcedStatus) {
            m_announcedStatus = status;
            changed.insert("PlaybackStatus", status);
        }
        propertiesChanged("org.mpris.MediaPlayer2.Player", changed);
    });
    connect(player, &Player::stateChanged, this, [this] {
        if (!m_registered)
            return;
        QVariantMap changed;
        const QString status = playbackStatus(*m_player);
        if (status != m_announcedStatus) {
            m_announcedStatus = status;
            changed.insert("PlaybackStatus", status);
        }
        const double volume = m_player->volume();
        if (volume != m_announcedVolume) {
            m_announcedVolume = volume;
            changed.insert("Volume", volume);
        }
        const int can = m_player->connected() ? 1 : 0;
        if (can != m_announcedCanControl) {
            m_announcedCanControl = can;
            const bool able = can == 1;
            changed.insert("CanGoNext", able);
            changed.insert("CanGoPrevious", able);
            changed.insert("CanPlay", able);
            changed.insert("CanPause", able);
        }
        if (!changed.isEmpty())
            propertiesChanged("org.mpris.MediaPlayer2.Player", changed);
    });
    connect(player, &Player::seeked, adaptor, [adaptor](double seconds) { emit adaptor->Seeked(qlonglong(seconds * 1e6)); });
}

Mpris::~Mpris() {
    if (m_registered) {
        QDBusConnection::sessionBus().unregisterObject(path);
        QDBusConnection::sessionBus().unregisterService(service);
    }
}

bool Mpris::registerOnBus() {
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        qWarning() << "MPRIS: no session bus:" << bus.lastError().message();
        return false;
    }
    if (!bus.registerObject(path, this, QDBusConnection::ExportAdaptors)) {
        qWarning() << "MPRIS: couldn't export" << path;
        return false;
    }
    // Another Orchard holds the name already; this one stays off the bus.
    if (!bus.registerService(service)) {
        bus.unregisterObject(path);
        m_nameTaken = true;
        return false;
    }
    m_registered = true;
    return true;
}

bool Mpris::raiseExisting() {
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected())
        return false;
    const QDBusMessage reply = bus.call(QDBusMessage::createMethodCall(service, path, "org.mpris.MediaPlayer2", "Raise"));
    return reply.type() == QDBusMessage::ReplyMessage;
}

void Mpris::setWindow(QObject *window) {
    connect(this, &Mpris::raiseRequested, window, [window] { QMetaObject::invokeMethod(window, "present"); });
    connect(this, &Mpris::quitRequested, window, [window] { QMetaObject::invokeMethod(window, "quit"); });
}

QVariantMap Mpris::metadata(const Player &player) {
    QVariantMap map{{"mpris:trackid", QVariant::fromValue(trackPath(player.trackId()))}};
    if (!player.hasTrack())
        return map;
    map["xesam:title"] = player.title();
    if (!player.artist().isEmpty())
        map["xesam:artist"] = QStringList{player.artist()};
    if (!player.album().isEmpty())
        map["xesam:album"] = player.album();
    if (!player.artworkUrl().isEmpty())
        map["mpris:artUrl"] = player.artworkUrl();
    if (player.duration() > 0)
        map["mpris:length"] = qlonglong(player.duration() * 1e6);
    return map;
}

QString Mpris::playbackStatus(const Player &player) {
    if (player.playing())
        return "Playing";
    return player.hasTrack() ? "Paused" : "Stopped";
}

void Mpris::propertiesChanged(const QString &interface, const QVariantMap &changed) {
    if (!m_registered)
        return;
    QDBusMessage signal = QDBusMessage::createSignal(path, "org.freedesktop.DBus.Properties", "PropertiesChanged");
    signal << interface << changed << QStringList();
    QDBusConnection::sessionBus().send(signal);
}

MprisRoot::MprisRoot(Mpris *parent) : QDBusAbstractAdaptor(parent), m_mpris(parent) {}

void MprisRoot::Raise() { emit m_mpris->raiseRequested(); }
void MprisRoot::Quit() { emit m_mpris->quitRequested(); }

MprisPlayer::MprisPlayer(Mpris *parent) : QDBusAbstractAdaptor(parent), m_mpris(parent) {
    // Properties are announced by Mpris's own PropertiesChanged signal.
    setAutoRelaySignals(false);
}

void MprisPlayer::SetPosition(const QDBusObjectPath &trackId, qlonglong position) {
    // The spec ignores a request for a track that is no longer playing.
    // and one past either end of it.
    if (trackId == trackPath(player()->trackId()) && position >= 0 && position <= qlonglong(player()->duration() * 1e6))
        player()->seekTo(position / 1e6);
}
