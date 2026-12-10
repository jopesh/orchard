#include "pagetheme.h"

#include <QColor>
#include <QJsonDocument>
#include <QJsonValue>
#include <QStringList>
#include <algorithm>
#include <cmath>

#include "theme.h"

namespace {

QString rgb(const QColor &c) { return QStringLiteral("%1,%2,%3").arg(c.red()).arg(c.green()).arg(c.blue()); }
QString hex(const QColor &c) { return c.name(QColor::HexRgb); }
QString alpha(const QColor &c, double a) { return QStringLiteral("rgba(%1,%2)").arg(rgb(c), QString::number(a)); }

double luminance(const QColor &c) {
    auto linear = [](double v) { return v <= .04045 ? v / 12.92 : std::pow((v + .055) / 1.055, 2.4); };
    return .2126 * linear(c.redF()) + .7152 * linear(c.greenF()) + .0722 * linear(c.blueF());
}

// WCAG's contrast ratio, from 1 (none) to 21 (black on white).
double contrast(const QColor &a, const QColor &b) {
    const double la = luminance(a), lb = luminance(b);
    return (std::max(la, lb) + .05) / (std::min(la, lb) + .05);
}

QColor mix(const QColor &a, const QColor &b, double t) {
    return QColor::fromRgbF(float(a.redF() + (b.redF() - a.redF()) * t), float(a.greenF() + (b.greenF() - a.greenF()) * t),
                            float(a.blueF() + (b.blueF() - a.blueF()) * t));
}

} // namespace

PageTheme::PageTheme(Theme *theme, QObject *parent) : QObject(parent), m_theme(theme) {
    rebuild();
    connect(theme, &Theme::changed, this, [this] {
        const QString before = m_script;
        rebuild();
        if (m_script != before)
            emit changed();
    });
}

QString PageTheme::css(const Theme &theme) {
    const QVariantMap colors = theme.colors();
    const QColor bg = theme.background(), fg = theme.foreground(), accent = theme.accent();
    // A theme names only some of these; the rest come from its two base
    // colors, not from the dark fallback palette colors() fills in. One that
    // is just the background (the last alias for selection) counts as unnamed,
    // or the selected row and selected text vanish into the page.
    auto pick = [&](const char *key, const QColor &fallback) {
        const QColor c = colors.value(key).value<QColor>();
        return theme.has(key) && c.isValid() && c != bg ? c : fallback;
    };
    const QColor surface = pick("lighter_background", mix(bg, fg, 0.06));
    const QColor sidebar = pick("dark_background", mix(bg, theme.light() ? fg : QColor("black"), 0.04));
    const QColor muted = pick("muted", mix(fg, bg, 0.4));
    // Apple's secondary text (artists, times, captions) takes the theme's
    // muted color when it reads on the page. Many themes' muted is a color
    // for comments and borders that doesn't (Nord's is 1.7:1), so then the
    // text color fades toward the background only as far as WCAG's 4.5:1 for
    // body text allows. Tertiary text (dates, footnotes) keeps its fade down
    // to 3:1, the floor for large text.
    auto readable = [&] {
        if (contrast(muted, bg) >= 4.5)
            return muted;
        for (double t = 0.4; t > 0; t -= 0.01)
            if (contrast(mix(fg, bg, t), bg) >= 4.5)
                return mix(fg, bg, t);
        return fg;
    };
    const QColor secondary = readable();
    double faded = 0.45;
    while (faded < 1 && contrast(mix(bg, fg, faded), bg) < 3)
        faded += 0.01;
    const QString tertiary = alpha(fg, std::round(faded * 100) / 100);
    const QColor selection = pick("selection", mix(bg, accent, 0.3));

    const QList<std::pair<QString, QString>> vars{
        {"pageBG", hex(bg)}, {"pageBG-rgb", rgb(bg)},
        {"pageBG-light", hex(bg)}, {"pageBG-light-rgb", rgb(bg)},
        {"pageBG-dark", hex(bg)}, {"pageBG-dark-rgb", rgb(bg)},
        {"footerBg", hex(bg)}, {"mobileNavigationBG", hex(bg)}, {"lyricsBg", hex(bg)},

        {"systemPrimary", hex(fg)}, {"systemPrimary-vibrant", hex(fg)},
        {"systemSecondary", hex(secondary)}, {"systemSecondary-vibrant", hex(secondary)},
        {"systemTertiary", tertiary}, {"systemTertiary-vibrant", tertiary},
        {"systemQuaternary", alpha(fg, 0.12)}, {"systemQuaternary-vibrant", hex(surface)},
        {"systemQuinary", alpha(fg, 0.05)}, {"systemQuinary-vibrant", hex(surface)},

        // Apple Music's pink becomes the theme's accent.
        {"keyColor", hex(accent)}, {"musicKeyColor", hex(accent)}, {"keyAccentColor", hex(accent)},
        {"systemPink", hex(accent)}, {"systemPink-vibrant", hex(accent)},
        {"systemLink", hex(accent)}, {"systemLink-vibrant", hex(accent)},
        {"sk-focus-color", alpha(accent, 0.6)}, {"keyColor-focus-color", alpha(accent, 0.6)},
        {"button-pill-background-color", hex(accent)}, {"button-pill-color", hex(accent)},
        // Apple's black "key" panels (the Sign In pill, the offer banners)
        // become raised surfaces, with buttons in the accent on them.
        {"keyColorBG", hex(surface)}, {"bannerDarkGray", hex(surface)},
        {"buttonBackgroundColor", hex(accent)}, {"buttonTextColor", hex(theme.accentForeground())},

        {"navSidebarBG", hex(sidebar)}, {"navSidebarSelectedState", hex(selection)},
        {"labelDivider", alpha(fg, 0.12)}, {"labelDivider-vibrant", alpha(fg, 0.1)}, {"vibrantDivider", alpha(fg, 0.12)},
        {"keyline-border-style", ".5px solid " + alpha(fg, 0.15)}, {"searchBarBorderColor", alpha(fg, 0.15)},
        {"searchBoxIconFill", hex(secondary)},

        // The glass panels (the player, headers, menus) take the raised surface.
        {"playerBackground", alpha(surface, 0.94)}, {"playerBackgroundFallback", hex(surface)},
        {"miniPlayerBackground", alpha(surface, 0.94)}, {"fallbackMaterialBG", hex(surface)},
        {"glassMaterialBackground", alpha(surface, 0.9)},
        // Apple Music Classical's player sits across the top, with a display
        // in the middle like the Music app's, in colors of its own.
        {"chromePlayerBGFill", alpha(surface, 0.94)}, {"lcd-bg-color", hex(mix(surface, fg, 0.06))},
        {"lcd-artworkHoverBGColor", alpha(bg, 0.3)},
        {"playerGradientTop", "transparent"}, {"playerGradientBottom", "transparent"},
        {"chromePlayerTrackElapsedColor", alpha(fg, 0.6)}, {"chromePlayerVolumeTrackColor", alpha(fg, 0.15)},
        {"chromePlayerVolumeThumbColor", hex(fg)}, {"chromePlayerVolumeIconColor", alpha(fg, 0.4)},
        {"playerMissingArtworkBg", hex(mix(surface, fg, 0.08))}, {"playerMissingArtworkIcon", alpha(fg, 0.35)},
        {"playerPlatterButtonIconFill", hex(fg)}, {"chromeBorderColor", alpha(fg, 0.12)},
        {"systemHeaderMaterialSover", alpha(bg, 0.9)}, {"systemToolbarTitlebarMaterialSover", alpha(bg, 0.9)},
        {"systemStandardUltrathinMaterialSover", alpha(surface, 0.6)},
        {"systemStandardThinMaterialSover", alpha(surface, 0.75)},
        {"systemStandardMediumMaterialSover", alpha(surface, 0.85)},
        {"systemStandardThickMaterialSover", alpha(surface, 0.92)},
        {"systemStandardUltrathickMaterialSover", alpha(surface, 0.96)},
        {"systemGroupedBackgroundSecondary", hex(surface)}, {"opaqueShelfBG", hex(surface)},
        {"genericJoeColor", hex(surface)}, {"modalCloseButtonBGColor", hex(surface)},
        {"shelfBG", alpha(fg, 0.04)}, {"cardHoverColor", alpha(fg, 0.15)},
        {"tracklistAltRowColor", alpha(fg, 0.025)}, {"tracklistHoverColor", alpha(fg, 0.07)},
        {"contextMenuTextColor", hex(fg)}, {"contextMenuBorderColor", alpha(fg, 0.15)},
        {"segmentedControlBG", alpha(fg, 0.08)}, {"segmentedControlSelectedBG", hex(surface)},
        {"segmentedControlSelectedText", hex(fg)},
    };

    // Album and playlist pages tint themselves from the artwork: the app's
    // container takes is-light-theme or is-dark-theme, an artwork color
    // (--joe-color) inline, and points the text colors at Apple's on-light
    // or on-dark variants. Every variant names the theme's color too, so
    // whichever one a page picks, it lands on the theme.
    QList<std::pair<QString, QString>> variants{
        {"joe-color", hex(bg)}, {"joeColor", hex(bg)}, {"genericJoeColor", hex(surface)},
        {"opaqueShelfBG-blended-plusD", hex(surface)},
        {"navigation-border-color-onLight", alpha(fg, 0.12)}, {"navigation-border-color-onDark", alpha(fg, 0.12)},
    };
    const QList<std::pair<QString, QString>> families{
        {"systemPrimary", hex(fg)}, {"systemSecondary", hex(secondary)}, {"systemTertiary", tertiary},
        {"systemQuaternary", alpha(fg, 0.12)}, {"systemQuinary", alpha(fg, 0.05)},
        {"labelDivider", alpha(fg, 0.12)}, {"glassMaterialBackground", alpha(surface, 0.9)},
    };
    for (const auto &[family, value] : families)
        for (const char *on : {"-onLight", "-onDark", "-vibrantOnLight", "-vibrantOnDark"})
            for (const char *ic : {"", "_IC"})
                for (const char *blend : {"", "-blended-plusD", "-blended-plusL"})
                    variants.append({family + on + ic + blend, value});

    QStringList lines;
    for (const auto &[name, value] : vars + variants)
        lines << QStringLiteral("--%1:%2!important;").arg(name, value);
    // Apple sets these on the root, and again under its dark-mode query, so
    // a doubled :root outranks both. Artwork-tinted pages set them again on
    // the app's container, inline and from its light or dark class, so it
    // takes them too. scrollbar-color inherits down the tree (including into
    // shadow roots), so setting it on :root avoids a universal * rule.
    return QStringLiteral(":root:root,:root .app-container.app-container{color-scheme:%1;scrollbar-color:%6 transparent;%2}"
                          "html,body{background:%3!important;color:%4}"
                          "::selection{background:%5}"
                          // The artwork-tinted header paints its buttons
                          // black or white and blends them into the artwork;
                          // here they sit on the theme, in its accent.
                          ".container-detail-header :is(.headings,.headings__badges,.truncate-wrapper,"
                          ".primary-actions__button,.secondary-actions){mix-blend-mode:normal!important}"
                          ".container-detail-header :is(.primary-actions__button--play,.primary-actions__button--cta-button){"
                          "--keyColor:%7!important;--keyColor-rgb:%8!important;"
                          "--button-pill-color:%9!important;--button-pill-background-color:%7!important;"
                          "--button-action-color:%9!important;--button-action-background-color:%7!important;"
                          "--pillButtonBackgroundColor:%7!important;--pillButtonTextColor:%9!important}"
                          ".container-detail-header :is(.primary-actions__button--add-to-library,"
                          ".primary-actions__button--shuffle,.secondary-actions){"
                          "--keyColor:%4!important;--keyColor-rgb:%10!important;"
                          "--button-circle-background-color:%11!important;--button-circle-border-color:%11!important;"
                          "--add-to-library-bg-color:%11!important;--add-to-library-border-color:%11!important;"
                          "--button-action-background-color:%11!important;--button-action-color:%11!important;"
                          "--addToLibraryFillOverride:%4!important;--button-action-fill-overrride:%4!important;"
                          "--iconEllipsisFill:%4!important}"
                          // A selected row, the volume slider and the shelf
                          // arrows are drawn in black or white for the
                          // artwork's lightness, not the theme's.
                          ".app-container .songs-list-row--selected{color:%4!important;--linkColor:%4!important;"
                          "--explicitFillOverride:%4!important;--contextMenuEllipsisFillOverride:%4!important;"
                          "--addToLibraryFillOverride:%4!important;--playButtonIconColor:%4!important;"
                          "--playButtonIconHoverColor:%4!important;--nonPlatterIconFill:%4!important}"
                          ".app-container :is(.chrome-volume__slider,.shelf-grid-nav__arrow){background-color:%12!important}"
                          // Classical's Sign In pill writes in the page's
                          // background, which vanishes on the raised surface
                          // the pill takes here.
                          ".commerce-button.signin--compact{--text-color:%4!important}"
                          // Orchard is the app: no button to open another one.
                          ".navigation__native-cta{display:none!important}"
                          // The sidebar at Apple's smaller step, set on the
                          // nav itself so it outranks the root's media queries.
                          ".navigation{--title-navigation:400 14px/1.4285914286 "
                          "var(--title-navigation-font-family-locale,var(--title-navigation-font-family,"
                          "var(--font-family)))!important}")
        .arg(theme.light() ? "light" : "dark", lines.join(QString()), hex(bg), hex(fg), hex(selection),
             alpha(muted, 0.5))
        .arg(hex(accent), rgb(accent), hex(theme.accentForeground()), rgb(fg), alpha(fg, 0.08), alpha(surface, 0.9));
}

void PageTheme::rebuild() {
    // Only Apple's two players, Apple Music and Apple Music Classical, which
    // share one set of colors; the CSS travels as a JSON string, so nothing in
    // it is read as script.
    m_script = QStringLiteral(
               "(function(css){"
               "if(location.hostname!=='music.apple.com'&&location.hostname!=='classical.music.apple.com')return;"
               // One sheet per document, kept on the window, so a theme switch
               // updates the very sheet the watcher below puts back.
               "var s=window.__orchardThemeSheet;"
               "if(!s){s=window.__orchardThemeSheet=document.createElement('style');s.id='orchard-theme';}"
               "s.textContent=css;"
               // The doubled :root and !important win wherever the sheet sits,
               // so it only has to be in before the first paint. At document
               // creation there is no <html> yet: it goes in the moment the
               // parser makes one, before anything is drawn.
               "var put=function(){var p=document.head||document.documentElement;"
               "if(p&&!s.isConnected)p.appendChild(s);};"
               // Apple's page rebuilds its <head> as it starts, dropping what
               // it didn't put there itself, so the sheet goes back in each
               // time. Only <html> and <head> are watched, never the page.
               "if(!window.__orchardThemeKept){window.__orchardThemeKept=true;"
               "var watched=[];"
               "var keep=new MutationObserver(function(){put();watch();});"
               "var watch=function(){[document,document.documentElement,document.head].forEach(function(n){"
               "if(n&&watched.indexOf(n)<0){watched.push(n);keep.observe(n,{childList:true});}});};"
               "watch();}"
               "put();"
               "})(%1);")
        .arg(QString::fromUtf8(QJsonDocument::fromVariant(QVariantList{css(*m_theme)}).toJson(QJsonDocument::Compact).chopped(1).mid(1)));
}
