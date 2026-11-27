#include "widevine.h"

#include <QDir>
#include <QFileInfo>
#include <QVersionNumber>

namespace Widevine {

namespace {

const char *const library = "_platform_specific/linux_x64/libwidevinecdm.so";

} // namespace

QStringList defaultRoots() {
    const QString home = QDir::homePath();
    return {
        home + "/.config/chromium/WidevineCdm",
        home + "/.config/google-chrome/WidevineCdm",
        home + "/.config/BraveSoftware/Brave-Browser/WidevineCdm",
        home + "/.config/Sidra/WidevineCdm",
        "/usr/lib/chromium/WidevineCdm",
        "/opt/google/chrome/WidevineCdm",
    };
}

QString find(const QStringList &roots) {
    if (const QString forced = qEnvironmentVariable("ORCHARD_WIDEVINE_PATH"); !forced.isEmpty())
        return QFileInfo(forced).isFile() ? forced : QString();

    QString best;
    QVersionNumber bestVersion;
    auto consider = [&](const QString &path, const QVersionNumber &version) {
        if (QFileInfo(path).isFile() && (best.isEmpty() || version > bestVersion)) {
            best = path;
            bestVersion = version;
        }
    };
    for (const QString &root : roots) {
        // An unversioned CDM, as Chrome installs it, counts as the oldest.
        consider(root + '/' + library, QVersionNumber(0));
        for (const QString &entry : QDir(root).entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
            const QVersionNumber version = QVersionNumber::fromString(entry);
            if (!version.isNull())
                consider(root + '/' + entry + '/' + library, version);
        }
    }
    return best;
}

} // namespace Widevine
