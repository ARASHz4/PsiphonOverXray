#pragma once

#include <QString>

enum class AppLanguage { Fa, En };

inline QString localizedText(AppLanguage lang, const char *fa, const char *en)
{
    return lang == AppLanguage::Fa ? QString::fromUtf8(fa) : QString::fromLatin1(en);
}

inline AppLanguage languageFromString(const QString &s)
{
    return s == QStringLiteral("en") ? AppLanguage::En : AppLanguage::Fa;
}

inline QString languageToString(AppLanguage lang)
{
    return lang == AppLanguage::En ? QStringLiteral("en") : QStringLiteral("fa");
}
