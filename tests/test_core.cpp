#include <QtTest>

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>
#include <QTemporaryDir>

#include "AppSettings.h"
#include "LibraryManager.h"
#include "LinkConverter.h"
#include "RegionCatalog.h"
#include "TrafficMonitor.h"
#include "XrayConfigBuilder.h"

class TestCore : public QObject {
    Q_OBJECT

private slots:
    void regionCatalog()
    {
        QCOMPARE(RegionCatalog::count(), 25);
        QCOMPARE(RegionCatalog::codeAt(0), QStringLiteral("US"));
        QCOMPARE(RegionCatalog::codeAt(24), QStringLiteral("SG"));
        QCOMPARE(RegionCatalog::indexOfCode(QStringLiteral("DE")), 1);
        QCOMPARE(RegionCatalog::indexOfCode(QStringLiteral("XX")), -1);
        QVERIFY(RegionCatalog::codeAt(-1).isEmpty());
        QVERIFY(RegionCatalog::codeAt(25).isEmpty());
        QCOMPARE(RegionCatalog::kPsiphonSocksPort, 1081);
        QCOMPARE(RegionCatalog::kXraySocksPort, 18080);
    }

    void percentDecode()
    {
        QCOMPARE(LinkConverter::percentDecode(QStringLiteral("a%20b%2Fc")), QStringLiteral("a b/c"));
        QCOMPARE(LinkConverter::percentDecode(QStringLiteral("plain")), QStringLiteral("plain"));
    }

    void vlessLink()
    {
        CoreEngine engine = CoreEngine::SingBox;
        QJsonObject out;
        QString error;
        const bool ok = LinkConverter::buildOutbound(
            QStringLiteral("vless://11111111-2222-3333-4444-555555555555@example.com:443"
                           "?security=tls&sni=cdn.example.com&type=tcp#node"),
            engine, out, error);
        QVERIFY2(ok, qPrintable(error));
        QCOMPARE(engine, CoreEngine::Xray);
        QCOMPARE(out.value(QStringLiteral("protocol")).toString(), QStringLiteral("vless"));
        // Flat settings: Xray >= 26.12 removed settings.vnext[] entirely.
        const QJsonObject settings = out.value(QStringLiteral("settings")).toObject();
        QVERIFY(!settings.contains(QStringLiteral("vnext")));
        QCOMPARE(settings.value(QStringLiteral("address")).toString(), QStringLiteral("example.com"));
        QCOMPARE(settings.value(QStringLiteral("port")).toInt(), 443);
        QCOMPARE(settings.value(QStringLiteral("id")).toString(), QStringLiteral("11111111-2222-3333-4444-555555555555"));
        QCOMPARE(settings.value(QStringLiteral("encryption")).toString(), QStringLiteral("none"));
        // SNI workaround: hostname goes out as serverName, cert verified against SNI.
        const QJsonObject tls = out.value(QStringLiteral("streamSettings"))
                                    .toObject()
                                    .value(QStringLiteral("tlsSettings"))
                                    .toObject();
        QCOMPARE(tls.value(QStringLiteral("serverName")).toString(), QStringLiteral("example.com"));
        QCOMPARE(tls.value(QStringLiteral("verifyPeerCertByName")).toString(),
                 QStringLiteral("cdn.example.com"));
    }

    void xrayClassicNormalization()
    {
        // Imported JSON configs may still use the classic vnext/servers
        // wrappers that Xray >= 26.12 rejects; the builder must flatten.
        const QJsonObject classic{
            {QStringLiteral("protocol"), QStringLiteral("vless")},
            {QStringLiteral("settings"),
             QJsonObject{{QStringLiteral("vnext"),
                          QJsonArray{QJsonObject{{QStringLiteral("address"), QStringLiteral("example.com")},
                                                 {QStringLiteral("port"), 443},
                                                 {QStringLiteral("users"),
                                                  QJsonArray{QJsonObject{
                                                      {QStringLiteral("id"), QStringLiteral("11111111-2222-3333-4444-555555555555")},
                                                      {QStringLiteral("encryption"), QStringLiteral("none")}}}}} }}}},
            {QStringLiteral("tag"), QStringLiteral("proxy")}};
        const QJsonObject cfg = XrayConfigBuilder::build(classic, 18080);
        const QJsonObject out = cfg.value(QStringLiteral("outbounds")).toArray().first().toObject();
        const QJsonObject settings = out.value(QStringLiteral("settings")).toObject();
        QVERIFY(!settings.contains(QStringLiteral("vnext")));
        QCOMPARE(settings.value(QStringLiteral("address")).toString(), QStringLiteral("example.com"));
        QCOMPARE(settings.value(QStringLiteral("port")).toInt(), 443);
        QCOMPARE(settings.value(QStringLiteral("id")).toString(), QStringLiteral("11111111-2222-3333-4444-555555555555"));
    }

    void pingSurvivesDeletion()
    {
        // Ping results are keyed by config payload, not flat index: after
        // deleting a config (and the rebuild AppController performs),
        // each remaining config keeps its own result.
        AppSettingsData saved;
        saved.configLinks = {QStringLiteral("vless://a@example.com:443#aaa"),
                             QStringLiteral("vless://b@example.com:443#bbb"),
                             QStringLiteral("vless://c@example.com:443#ccc")};
        LibraryManager lib;
        lib.load(saved);
        QCOMPARE(lib.links().size(), 3);
        lib.setPingSuffix(0, QStringLiteral("111 ms"));
        lib.setPingSuffix(1, QStringLiteral("222 ms"));
        lib.setPingSuffix(2, QStringLiteral("Timeout"));

        QVERIFY(lib.removeConfigAtFlat(0));
        lib.rebuild(-1);
        QCOMPARE(lib.links().size(), 2);
        QCOMPARE(lib.pingSuffixForFlat(0), QStringLiteral("222 ms"));
        QCOMPARE(lib.pingSuffixForFlat(1), QStringLiteral("Timeout"));

        // Deleting a whole subscription entry likewise keeps survivors.
        LibraryManager::Entry sub;
        sub.isSubscription = true;
        sub.url = QStringLiteral("https://example.com/sub");
        sub.links = {QStringLiteral("vless://x@example.com:443#xxx")};
        lib.appendEntry(sub);
        lib.rebuild(-1);
        lib.setPingSuffix(2, QStringLiteral("333 ms"));
        QVERIFY(lib.removeEntry(2));
        lib.rebuild(-1);
        QCOMPARE(lib.links().size(), 2);
        QCOMPARE(lib.pingSuffixForFlat(0), QStringLiteral("222 ms"));
        QCOMPARE(lib.pingSuffixForFlat(1), QStringLiteral("Timeout"));
    }

    void hy2LinkUsesSingBox()
    {
        CoreEngine engine = CoreEngine::Xray;
        QJsonObject out;
        QString error;
        const bool ok = LinkConverter::buildOutbound(
            QStringLiteral("hysteria2://secret@hy.example.com:8443?sni=hy.example.com#hy"),
            engine, out, error);
        QVERIFY2(ok, qPrintable(error));
        QCOMPARE(engine, CoreEngine::SingBox);
        QCOMPARE(out.value(QStringLiteral("type")).toString(), QStringLiteral("hysteria2"));
        QCOMPARE(out.value(QStringLiteral("server")).toString(), QStringLiteral("hy.example.com"));
        QCOMPARE(out.value(QStringLiteral("server_port")).toInt(), 8443);
        QCOMPARE(out.value(QStringLiteral("password")).toString(), QStringLiteral("secret"));
    }

    void unknownSchemeFails()
    {
        CoreEngine engine = CoreEngine::Xray;
        QJsonObject out;
        QString error;
        QVERIFY(!LinkConverter::buildOutbound(QStringLiteral("nosuch://host:1"), engine, out, error));
        QVERIFY(!error.isEmpty());
    }

    void jsonOutboundPicksFirstNonDirect()
    {
        const QString text = QStringLiteral(
            R"({"outbounds":[{"protocol":"freedom","tag":"direct"},)"
            R"({"protocol":"vless","tag":"proxy","settings":{"vnext":[]}}]})");
        CoreEngine engine = CoreEngine::SingBox;
        QJsonObject out;
        QString error;
        QVERIFY2(LinkConverter::outboundFromJsonText(text, engine, out, error), qPrintable(error));
        QCOMPARE(out.value(QStringLiteral("protocol")).toString(), QStringLiteral("vless"));
    }

    void extractConfigsFromJunkText()
    {
        // Channel-post shape: prose header/footer and web links around the
        // actual configs; only valid configs (in order, deduped) survive.
        const QString vless1 = QStringLiteral(
            "vless://11111111-2222-3333-4444-555555555555@one.example.com:443?security=tls&type=tcp#one");
        const QString vless2 = QStringLiteral(
            "vless://66666666-7777-8888-9999-000000000000@two.example.com:8443?security=reality&type=tcp#two");
        const QString trojan = QStringLiteral(
            "trojan://secret@three.example.com:443?security=tls#three");
        const QString text = QStringLiteral(
            "⭐️ more configs here:\n  ➡️ SUB 🇷🇺🇮🇷 (https://t.me/example/27877)\n\n")
            + vless1 + QStringLiteral("\n")
            + vless2 + QStringLiteral("\n")
            + trojan + QStringLiteral("\n")
            + vless1 + QStringLiteral("\n") // exact duplicate in the same paste
            + QStringLiteral("👦@example (https://t.me/example)\n");
        QString error;
        const QStringList payloads = LinkConverter::extractConfigPayloads(text, error);
        QCOMPARE(payloads.size(), 3);
        QCOMPARE(payloads.at(0), vless1);
        QCOMPARE(payloads.at(1), vless2);
        QCOMPARE(payloads.at(2), trojan);

        // JSON config objects are found amid prose too, in text order.
        const QString json = QStringLiteral(
            R"({"outbounds":[{"protocol":"freedom","tag":"direct"},)"
            R"({"protocol":"vless","tag":"proxy","settings":{"vnext":[]}}]})");
        const QString mixed = QStringLiteral("here is a config: ") + json
            + QStringLiteral(" and a link ") + vless1;
        const QStringList mixedPayloads = LinkConverter::extractConfigPayloads(mixed, error);
        QCOMPARE(mixedPayloads.size(), 2);
        QCOMPARE(mixedPayloads.at(0), json);
        QCOMPARE(mixedPayloads.at(1), vless1);

        // Pure prose / web links only: nothing extracted.
        const QStringList none = LinkConverter::extractConfigPayloads(
            QStringLiteral("see https://t.me/example/1 and http://example.com/page for details"), error);
        QVERIFY(none.isEmpty());
    }

    void sessionSwitchesNeverPersisted()
    {
        // The Psiphon/TUN/system-proxy switches are session-only: they are
        // not part of AppSettingsData at all. Legacy keys persisted by older
        // builds must be dropped on load and never recreated by save().
        QSettings settings;
        settings.setValue(QStringLiteral("usePsiphon"), true);
        settings.setValue(QStringLiteral("tunMode"), true);
        settings.setValue(QStringLiteral("systemProxyMode"), true);
        settings.setValue(QStringLiteral("regionCode"), QStringLiteral("DE"));
        settings.sync();

        AppSettings appSettings;
        const AppSettingsData d = appSettings.load();
        QCOMPARE(d.regionCode, QStringLiteral("DE")); // selected country still persists
        QVERIFY(!settings.contains(QStringLiteral("usePsiphon")));
        QVERIFY(!settings.contains(QStringLiteral("tunMode")));
        QVERIFY(!settings.contains(QStringLiteral("systemProxyMode")));

        AppSettingsData out;
        out.regionCode = QStringLiteral("FR");
        appSettings.save(out);
        QVERIFY(!settings.contains(QStringLiteral("usePsiphon")));
        QVERIFY(!settings.contains(QStringLiteral("tunMode")));
        QVERIFY(!settings.contains(QStringLiteral("systemProxyMode")));
        QCOMPARE(settings.value(QStringLiteral("regionCode")).toString(), QStringLiteral("FR"));
    }

    void xrayStatsParsing()
    {
        quint64 lastDown = 100, lastUp = 50, deltaIn = 0, deltaOut = 0;
        const QByteArray json = R"({"stat":[
            {"name":"inbound>>>socks>>>traffic>>>downlink","value":350},
            {"name":"inbound>>>socks>>>traffic>>>uplink","value":90}]})";
        QVERIFY(TrafficMonitor::parseXrayStats(json, lastDown, lastUp, deltaIn, deltaOut));
        QCOMPARE(deltaIn, quint64(250));
        QCOMPARE(deltaOut, quint64(40));
        QCOMPARE(lastDown, quint64(350));

        // Counter reset (engine restart): counts from zero again, never negative.
        QVERIFY(TrafficMonitor::parseXrayStats(json, lastDown, lastUp, deltaIn, deltaOut));
        QCOMPARE(deltaIn, quint64(0));
        QCOMPARE(deltaOut, quint64(0));

        QVERIFY(!TrafficMonitor::parseXrayStats(QByteArrayLiteral("{}"), lastDown, lastUp, deltaIn, deltaOut));
    }

    void nettopParsing()
    {
        QHash<qint64, QPair<quint64, quint64>> last{{123, {1000, 500}}};
        const QSet<qint64> pids{123};
        quint64 deltaIn = 0, deltaOut = 0;
        const QString text = QStringLiteral(
            "time  name.pid  bytes_in  bytes_out  x\n"
            "12:00:01.000  xray.123  1600  700  0  0\n"
            "12:00:01.000  other.999  9999  9999  0  0\n" // unwatched pid: ignored
            "garbage line\n");
        TrafficMonitor::parseNettopSample(text, pids, last, deltaIn, deltaOut);
        QCOMPARE(deltaIn, quint64(600));
        QCOMPARE(deltaOut, quint64(200));
        QCOMPARE(last.value(123).first, quint64(1600));

        // Counter reset (process restart): delta is the new counter itself.
        TrafficMonitor::parseNettopSample(QStringLiteral("12:00:02.000  xray.123  10  20  0  0\n"), pids, last,
                                          deltaIn, deltaOut);
        QCOMPARE(deltaIn, quint64(10));
        QCOMPARE(deltaOut, quint64(20));
    }
};

int main(int argc, char *argv[])
{
    QCoreApplication::setOrganizationName(QStringLiteral("PsiphonOverXrayTest"));
    QCoreApplication::setApplicationName(QStringLiteral("PsiphonOverXrayTest"));
    QSettings().clear();
    TestCore test;
    return QTest::qExec(&test, argc, argv);
}
#include "test_core.moc"
