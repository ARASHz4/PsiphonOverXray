#include "PsiphonConfigBuilder.h"

#include "RegionCatalog.h"

namespace {
// Replaced with the real key from psiphon01/psiphon.config after writing this file.
const char *kRemoteServerListPublicKey = "MIICIDANBgkqhkiG9w0BAQEFAAOCAg0AMIICCAKCAgEAt7Ls+/39r+T6zNW7GiVpJfzq/xvL9SBH5rIFnk0RXYEYavax3WS6HOD35eTAqn8AniOwiH+DOkvgSKF2caqk/y1dfq47Pdymtwzp9ikpB1C5OfAysXzBiwVJlCdajBKvBZDerV1cMvRzCKvKwRmvDmHgphQQ7WfXIGbRbmmk6opMBh3roE42KcotLFtqp0RRwLtcBRNtCdsrVsjiI1Lqz/lH+T61sGjSjQ3CHMuZYSQJZo/KrvzgQXpkaCTdbObxHqb6/+i1qaVOfEsvjoiyzTxJADvSytVtcTjijhPEV6XskJVHE1Zgl+7rATr/pDQkw6DPCNBS1+Y6fy7GstZALQXwEDN/qhQI9kWkHijT8ns+i1vGg00Mk/6J75arLhqcodWsdeG/M/moWgqQAnlZAGVtJI1OgeF5fsPpXu4kctOfuZlGjVZXQNW34aOzm8r8S0eVZitPlbhcPiR4gT/aSMz/wd8lZlzZYsje/Jr8u/YtlwjjreZrGRmG8KMOzukV3lLmMppXFMvl4bxv6YFEmIuTsOhbLTwFgh7KYNjodLj/LsqRVfwz31PgWQFTEPICV7GCvgVlPRxnofqKSjgTWI4mxDhBpVcATvaoBl1L/6WLbFvBsoAUBItWwctO2xalKxF5szhGm8lccoc5MZr8kfE0uxMgsxz4er68iCID+rsCAQM=";
} // namespace

QJsonObject PsiphonConfigBuilder::build(int regionIndex, int xraySocksPort, const QString &dataDir)
{
    QJsonObject cfg;
    cfg.insert(QStringLiteral("LocalSocksProxyPort"), RegionCatalog::kPsiphonSocksPort);
    cfg.insert(QStringLiteral("LocalHttpProxyPort"), RegionCatalog::kPsiphonHttpPort);
    cfg.insert(QStringLiteral("EgressRegion"), RegionCatalog::codeAt(regionIndex));
    cfg.insert(QStringLiteral("PropagationChannelId"), QStringLiteral("FFFFFFFFFFFFFFFF"));
    cfg.insert(QStringLiteral("SponsorId"), QStringLiteral("FFFFFFFFFFFFFFFF"));
    cfg.insert(QStringLiteral("RemoteServerListDownloadFilename"), QStringLiteral("remote_server_list"));
    cfg.insert(QStringLiteral("RemoteServerListUrl"),
               QStringLiteral("https://s3.amazonaws.com//psiphon/web/mjr4-p23r-puwl/server_list_compressed"));
    cfg.insert(QStringLiteral("RemoteServerListSignaturePublicKey"),
               QString::fromLatin1(kRemoteServerListPublicKey));
    cfg.insert(QStringLiteral("UseIndistinguishableTLS"), true);
    cfg.insert(QStringLiteral("DataRootDirectory"), dataDir);
    cfg.insert(QStringLiteral("UpstreamProxyURL"),
               QStringLiteral("socks5://127.0.0.1:%1").arg(xraySocksPort));
    return cfg;
}
