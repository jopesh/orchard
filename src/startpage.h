#pragma once

#include <QObject>
#include <QString>
#include <QUrl>

// Where Orchard opens Apple Music. Apple answers music.apple.com/ with a
// redirect to the storefront's own page (/de/home, /us/new), and lets that
// be cached for only a minute, so nearly every launch waited on a round trip
// before the page itself was even asked for. The page the last launch landed
// on is kept in a file, and the next launch opens it directly. Switching to
// Apple Music Classical counts too, so Orchard reopens the player last used.
class StartPage : public QObject {
    Q_OBJECT
    Q_PROPERTY(QUrl url READ url CONSTANT)

public:
    static constexpr const char *root = "https://music.apple.com/";

    // Without a file nothing is remembered, and Apple Music opens at its root.
    explicit StartPage(const QString &file = {}, QObject *parent = nullptr);

    // The page to open: the one last landed on, or Apple Music's root.
    QUrl url() const { return m_url; }

    // The first page the window finished loading. Kept for the next launch
    // when it is a storefront's own page; anything else is left alone.
    Q_INVOKABLE void landed(const QUrl &url);

    // A storefront's page on Apple Music or Apple Music Classical: https,
    // music.apple.com or classical.music.apple.com, and a path of a country
    // code and at most one more word (Classical lands on /de itself).
    static bool isLanding(const QUrl &url);

private:
    QString m_file;
    QUrl m_url;
};
