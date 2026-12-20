#pragma once

#include <QString>

enum class AppLanguage { Fa, En };

inline AppLanguage languageFromString(const QString &s)
{
    return s == QStringLiteral("en") ? AppLanguage::En : AppLanguage::Fa;
}

inline QString languageToString(AppLanguage lang)
{
    return lang == AppLanguage::En ? QStringLiteral("en") : QStringLiteral("fa");
}
