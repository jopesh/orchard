#pragma once

#include <QObject>
#include <QString>

class Theme;

// Dresses Apple's page in the Omarchy palette. Apple Music draws everything
// from CSS custom properties (--pageBG, --systemPrimary, --keyColor, ...), so
// pointing those at the theme's colors recolors the whole page without
// touching its layout. Follows the theme live.
class PageTheme : public QObject {
    Q_OBJECT
    // A script that puts (or replaces) the stylesheet in the page; run when
    // a document is created and again whenever the theme changes.
    Q_PROPERTY(QString script READ script NOTIFY changed)

public:
    explicit PageTheme(Theme *theme, QObject *parent = nullptr);

    QString script() const;
    static QString css(const Theme &theme);

signals:
    void changed();

private:
    Theme *m_theme;
};
