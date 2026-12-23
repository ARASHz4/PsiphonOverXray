#pragma once

#include <QStringList>

// Persisted application settings (QSettings).
// Keys keep their original names for compatibility with older builds.
struct AppSettingsData {
    QString subscriptionUrl;
    QStringList configLinks;
    int selectedConfigIndex = -1;
    int regionIndex = 0;
    QString regionCode;
    int modeIndex = 0; // legacy (unused since mode selector removal)
    // NOTE: the Psiphon / TUN / system-proxy switches are session-only by
    // design and are deliberately NOT represented here: they are never
    // persisted, always start off on a fresh launch, and live only in
    // AppController/TunManager memory. Only the selected Psiphon country
    // (regionCode above) persists.
    QString tunEngine = QStringLiteral("tun2proxy"); // tun2proxy (default) | singbox | xray
    QString themeMode = QStringLiteral("system"); // system | light | dark
    QString language = QStringLiteral("fa");
};

class AppSettings {
public:
    AppSettingsData load() const;
    void save(const AppSettingsData &data) const;

    void setSubscriptionUrl(const QString &url) const;
    void setSelectedConfigIndex(int index) const;
    void setRegion(int index, const QString &code) const;
    void setModeIndex(int index) const;
    // No setters for the session-only switches: they are never stored.
    void setTunEngine(const QString &engine) const;
    void setThemeMode(const QString &mode) const;
    void setLanguage(const QString &language) const;
    struct WindowGeometry {
        int x = 0;
        int y = 0;
        int width = 0;
        int height = 0;
        bool maximized = false;
        bool valid = false;
    };
    WindowGeometry windowGeometry() const;
    void setWindowGeometry(int x, int y, int width, int height, bool maximized) const;
};
