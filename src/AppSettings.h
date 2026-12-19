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
    int modeIndex = 0; // 0 = via Psiphon, 1 = direct Xray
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
    void setLanguage(const QString &language) const;
};
