#pragma once

#include <QColor>
#include <QFileSystemWatcher>
#include <QHash>
#include <QLocalSocket>
#include <QObject>
#include <QTimer>
#include <QVariantMap>

// Follows the Omarchy theme live: its whole palette, whether it is light or
// dark, and Hyprland's window rounding as radius.
class Theme : public QObject {
    Q_OBJECT
    Q_PROPERTY(QColor accent READ accent NOTIFY changed)
    Q_PROPERTY(QColor accentForeground READ accentForeground NOTIFY changed)
    Q_PROPERTY(QColor background READ background NOTIFY changed)
    Q_PROPERTY(QColor foreground READ foreground NOTIFY changed)
    Q_PROPERTY(QVariantMap colors READ colors NOTIFY changed)
    Q_PROPERTY(bool light READ light NOTIFY changed)
    Q_PROPERTY(int radius READ radius NOTIFY changed)

public:
    // Tests pass a temp directory and their own Hyprland sockets.
    explicit Theme(const QString &currentDirectory = {}, QObject *parent = nullptr, const QString &hyprlandSocket = {},
                   const QString &hyprlandEvents = {});
    ~Theme() override;

    QColor accent() const { return color("accent"); }
    QColor accentForeground() const { return m_accentForeground; }
    QColor background() const { return color("background"); }
    QColor foreground() const { return color("foreground"); }
    QVariantMap colors() const { return m_colorMap; }
    bool light() const { return m_light; }
    int radius() const { return m_radius; }

    struct Palette {
        QHash<QString, QColor> colors;
        bool light = false;
    };
    static Palette readThemeColors(const QString &path);

    // Whether the theme itself names this color, rather than leaving it to
    // the fallback palette that colors() fills in.
    bool has(const QString &key) const { return m_colors.contains(key); }

signals:
    void changed();

private:
    QColor color(const QString &key) const;
    void reload();
    void updateDerived();
    void refreshRounding();

    QString m_directory;
    QHash<QString, QColor> m_colors;
    QVariantMap m_colorMap;
    QColor m_accentForeground;
    bool m_light = false;
    QFileSystemWatcher m_watcher;
    QTimer m_debounce;
    QString m_hyprlandSocket;
    int m_radius = 0;
    bool m_roundingAgain = false;
    QLocalSocket m_roundingSocket;
    QByteArray m_roundingReply;
    QTimer m_roundingTimeout;
    QLocalSocket m_events;
    bool m_eventsLost = false;
    QTimer m_reconnect;
};
