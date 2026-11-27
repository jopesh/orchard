#pragma once

#include <QString>
#include <QStringList>

// Apple Music's full tracks are Widevine-encrypted, and Qt WebEngine ships
// without the Widevine CDM. Chromium downloads one into its profile, and Chrome
// and other Electron apps bring their own, so Orchard borrows whichever is
// newest rather than downloading Google's binary itself.
namespace Widevine {

// Where a CDM may live: each folder holds either the CDM's own layout
// (_platform_specific/linux_x64/libwidevinecdm.so) or versioned folders of it.
QStringList defaultRoots();

// The newest libwidevinecdm.so under the roots, or empty when there is none.
// ORCHARD_WIDEVINE_PATH, when set, wins.
QString find(const QStringList &roots = defaultRoots());

} // namespace Widevine
