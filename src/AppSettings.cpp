#include "AppSettings.h"

#include <QSettings>

namespace {
const char *kKeyUrl = "subscriptionUrl";
const char *kKeyLinks = "configLinks";
const char *kKeyCfgIdx = "selectedConfigIndex";
const char *kKeyRegionIdx = "regionIndex";
const char *kKeyRegionCode = "regionCode";
const char *kKeyModeIdx = "modeIndex";
const char *kKeyLanguage = "language";
} // namespace

AppSettingsData AppSettings::load() const
{
    QSettings settings;
    AppSettingsData d;
    d.subscriptionUrl = settings.value(QString::fromLatin1(kKeyUrl)).toString();
    d.configLinks = settings.value(QString::fromLatin1(kKeyLinks)).toStringList();
    d.selectedConfigIndex = settings.value(QString::fromLatin1(kKeyCfgIdx), -1).toInt();
    d.regionIndex = settings.value(QString::fromLatin1(kKeyRegionIdx), 0).toInt();
    d.regionCode = settings.value(QString::fromLatin1(kKeyRegionCode)).toString();
    d.modeIndex = settings.value(QString::fromLatin1(kKeyModeIdx), 0).toInt();
    d.usePsiphon = settings.value(QStringLiteral("usePsiphon"), true).toBool();
    d.tunMode = settings.value(QStringLiteral("tunMode"), false).toBool();
    d.systemProxyMode = settings.value(QStringLiteral("systemProxyMode"), true).toBool();
    d.tunEngine = settings.value(QStringLiteral("tunEngine"), QStringLiteral("singbox")).toString();
    d.themeMode = settings.value(QStringLiteral("themeMode"), QStringLiteral("system")).toString();
    d.language = settings.value(QString::fromLatin1(kKeyLanguage), QStringLiteral("fa")).toString();
    return d;
}

void AppSettings::save(const AppSettingsData &data) const
{
    QSettings settings;
    settings.setValue(QString::fromLatin1(kKeyUrl), data.subscriptionUrl);
    settings.setValue(QString::fromLatin1(kKeyLinks), data.configLinks);
    settings.setValue(QString::fromLatin1(kKeyCfgIdx), data.selectedConfigIndex);
    settings.setValue(QString::fromLatin1(kKeyRegionIdx), data.regionIndex);
    settings.setValue(QString::fromLatin1(kKeyRegionCode), data.regionCode);
    settings.setValue(QString::fromLatin1(kKeyModeIdx), data.modeIndex);
    settings.setValue(QStringLiteral("usePsiphon"), data.usePsiphon);
    settings.setValue(QStringLiteral("tunMode"), data.tunMode);
    settings.setValue(QStringLiteral("systemProxyMode"), data.systemProxyMode);
    settings.setValue(QStringLiteral("tunEngine"), data.tunEngine);
    settings.setValue(QStringLiteral("themeMode"), data.themeMode);
    settings.setValue(QString::fromLatin1(kKeyLanguage), data.language);
    settings.sync();
}

void AppSettings::setSubscriptionUrl(const QString &url) const
{
    QSettings settings;
    settings.setValue(QString::fromLatin1(kKeyUrl), url);
    settings.sync();
}

void AppSettings::setSelectedConfigIndex(int index) const
{
    QSettings settings;
    settings.setValue(QString::fromLatin1(kKeyCfgIdx), index);
    settings.sync();
}

void AppSettings::setRegion(int index, const QString &code) const
{
    QSettings settings;
    settings.setValue(QString::fromLatin1(kKeyRegionIdx), index);
    settings.setValue(QString::fromLatin1(kKeyRegionCode), code);
    settings.sync();
}

void AppSettings::setModeIndex(int index) const
{
    QSettings settings;
    settings.setValue(QString::fromLatin1(kKeyModeIdx), index);
    settings.sync();
}

void AppSettings::setLanguage(const QString &language) const
{
    QSettings settings;
    settings.setValue(QString::fromLatin1(kKeyLanguage), language);
    settings.sync();
}

void AppSettings::setUsePsiphon(bool on) const
{
    QSettings settings;
    settings.setValue(QStringLiteral("usePsiphon"), on);
    settings.sync();
}

void AppSettings::setTunMode(bool on) const
{
    QSettings settings;
    settings.setValue(QStringLiteral("tunMode"), on);
    settings.sync();
}

void AppSettings::setSystemProxyMode(bool on) const
{
    QSettings settings;
    settings.setValue(QStringLiteral("systemProxyMode"), on);
    settings.sync();
}

void AppSettings::setTunEngine(const QString &engine) const
{
    QSettings settings;
    settings.setValue(QStringLiteral("tunEngine"), engine);
    settings.sync();
}

void AppSettings::setThemeMode(const QString &mode) const
{
    QSettings settings;
    settings.setValue(QStringLiteral("themeMode"), mode);
    settings.sync();
}

AppSettings::WindowGeometry AppSettings::windowGeometry() const
{
    QSettings settings;
    WindowGeometry g;
    g.width = settings.value(QStringLiteral("windowWidth")).toInt();
    g.height = settings.value(QStringLiteral("windowHeight")).toInt();
    g.valid = g.width > 0 && g.height > 0;
    g.x = settings.value(QStringLiteral("windowX"), 0).toInt();
    g.y = settings.value(QStringLiteral("windowY"), 0).toInt();
    g.maximized = settings.value(QStringLiteral("windowMaximized"), false).toBool();
    return g;
}

void AppSettings::setWindowGeometry(int x, int y, int width, int height, bool maximized) const
{
    QSettings settings;
    settings.setValue(QStringLiteral("windowX"), x);
    settings.setValue(QStringLiteral("windowY"), y);
    settings.setValue(QStringLiteral("windowWidth"), width);
    settings.setValue(QStringLiteral("windowHeight"), height);
    settings.setValue(QStringLiteral("windowMaximized"), maximized);
    settings.sync();
}
