#include "RegionCatalog.h"

namespace {
struct Region {
    const char *code;
    const char *name; // English; Persian translation lives in the .ts file
    const char *flag;
};
const Region kRegions[] = {
    {"US", "United States", "🇺🇸"},
    {"DE", "Germany", "🇩🇪"},
    {"CA", "Canada", "🇨🇦"},
    {"FR", "France", "🇫🇷"},
    {"GB", "United Kingdom", "🇬🇧"},
    {"IT", "Italy", "🇮🇹"},
    {"NL", "Netherlands", "🇳🇱"},
    {"FI", "Finland", "🇫🇮"},
    {"NO", "Norway", "🇳🇴"},
    {"DK", "Denmark", "🇩🇰"},
    {"JP", "Japan", "🇯🇵"},
    {"CH", "Switzerland", "🇨🇭"},
    {"ES", "Spain", "🇪🇸"},
    {"PL", "Poland", "🇵🇱"},
    {"SE", "Sweden", "🇸🇪"},
    {"AT", "Austria", "🇦🇹"},
    {"IN", "India", "🇮🇳"},
    {"CZ", "Czechia", "🇨🇿"},
    {"AU", "Australia", "🇦🇺"},
    {"BE", "Belgium", "🇧🇪"},
    {"ID", "Indonesia", "🇮🇩"},
    {"IE", "Ireland", "🇮🇪"},
    {"RO", "Romania", "🇷🇴"},
    {"RS", "Serbia", "🇷🇸"},
    {"SG", "Singapore", "🇸🇬"},
};
constexpr int kCount = static_cast<int>(sizeof(kRegions) / sizeof(kRegions[0]));
} // namespace

int RegionCatalog::count()
{
    return kCount;
}

QString RegionCatalog::codeAt(int index)
{
    if (index < 0 || index >= kCount)
        return QString();
    return QString::fromLatin1(kRegions[index].code);
}

QString RegionCatalog::nameAt(int index)
{
    if (index < 0 || index >= kCount)
        return QString();
    return QString::fromLatin1(kRegions[index].name);
}

QString RegionCatalog::flagAt(int index)
{
    if (index < 0 || index >= kCount)
        return QString();
    return QString::fromUtf8(kRegions[index].flag);
}

int RegionCatalog::indexOfCode(const QString &code)
{
    for (int i = 0; i < kCount; ++i) {
        if (QString::fromLatin1(kRegions[i].code) == code)
            return i;
    }
    return -1;
}
