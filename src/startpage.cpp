#include "startpage.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSaveFile>

StartPage::StartPage(const QString &file, QObject *parent) : QObject(parent), m_file(file), m_url(root) {
    QFile saved(m_file);
    if (m_file.isEmpty() || !saved.open(QIODevice::ReadOnly))
        return;
    const QUrl url(QString::fromUtf8(saved.readLine(4096)).trimmed());
    if (isLanding(url))
        m_url = url;
}

bool StartPage::isLanding(const QUrl &url) {
    static const QRegularExpression path("^/[a-z]{2}(/[a-z-]+)?$");
    return url.isValid() && url.scheme() == "https"
        && (url.host() == "music.apple.com" || url.host() == "classical.music.apple.com") && url.userInfo().isEmpty()
        && url.port() == -1 && !url.hasFragment() && path.match(url.path()).hasMatch();
}

void StartPage::landed(const QUrl &url) {
    if (m_file.isEmpty() || !isLanding(url))
        return;
    QFile current(m_file);
    if (current.open(QIODevice::ReadOnly) && QUrl(QString::fromUtf8(current.readLine(4096)).trimmed()) == url)
        return;
    current.close();
    QDir().mkpath(QFileInfo(m_file).absolutePath());
    QSaveFile saved(m_file);
    if (saved.open(QIODevice::WriteOnly)) {
        saved.write(url.toString(QUrl::FullyEncoded).toUtf8() + '\n');
        saved.commit();
    }
}
