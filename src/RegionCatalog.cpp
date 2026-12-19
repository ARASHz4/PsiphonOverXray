#include "RegionCatalog.h"

namespace {
struct Region {
    const char *code;
    const char *flag;
};
const Region kRegions[] = {
    {"US", "🇺🇸"},
    {"DE", "🇩🇪"},
    {"CA", "🇨🇦"},
    {"FR", "🇫🇷"},
    {"GB", "🇬🇧"},
    {"IT", "🇮🇹"},
    {"NL", "🇳🇱"},
    {"FI", "🇫🇮"},
    {"NO", "🇳🇴"},
    {"DK", "🇩🇰"},
    {"JP", "🇯🇵"},
    {"CH", "🇨🇭"},
    {"ES", "🇪🇸"},
    {"PL", "🇵🇱"},
    {"SE", "🇸🇪"},
    {"AT", "🇦🇹"},
    {"IN", "🇮🇳"},
    {"CZ", "🇨🇿"},
    {"AU", "🇦🇺"},
    {"BE", "🇧🇪"},
    {"ID", "🇮🇩"},
    {"IE", "🇮🇪"},
    {"RO", "🇷🇴"},
    {"RS", "🇷🇸"},
    {"SG", "🇸🇬"},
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
