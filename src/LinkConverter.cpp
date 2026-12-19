#include "LinkConverter.h"

#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMap>
#include <QUrl>
#include <QUrlQuery>

namespace {

QString decodePercent(const QString &s)
{
    return QUrl::fromPercentEncoding(s.toUtf8());
}

QMap<QString, QString> queryMap(const QUrlQuery &q)
{
    QMap<QString, QString> m;
    const auto items = q.queryItems(QUrl::FullyDecoded);
    for (const auto &kv : items)
        m.insert(kv.first, kv.second);
    return m;
}

QJsonObject streamSettingsFromParams(const QMap<QString, QString> &p,
                                     const QString &fallbackHost = QString())
{
    QJsonObject stream;
    const QString network = p.value(QStringLiteral("type"), QStringLiteral("tcp"));
    const QString security = p.value(QStringLiteral("security"));
    stream.insert(QStringLiteral("network"), network);
    if (security == QStringLiteral("tls") || security == QStringLiteral("reality"))
        stream.insert(QStringLiteral("security"), security);

    if (security == QStringLiteral("tls")) {
        QJsonObject tls;
        QString sni = p.value(QStringLiteral("sni"));
        if (sni.isEmpty())
            sni = p.value(QStringLiteral("host"));
        if (sni.isEmpty())
            sni = fallbackHost;
        // Some SNIs get reset by DPI (e.g. subscription panel domains).
        // Send the server hostname as SNI instead, but verify the peer
        // certificate against the original SNI name.
        const bool hostIsIp = !QHostAddress(fallbackHost).isNull();
        if (!sni.isEmpty() && !fallbackHost.isEmpty() && !hostIsIp && sni != fallbackHost) {
            tls.insert(QStringLiteral("serverName"), fallbackHost);
            tls.insert(QStringLiteral("verifyPeerCertByName"), sni);
        } else if (!sni.isEmpty()) {
            tls.insert(QStringLiteral("serverName"), sni);
        }
        const QString fp = p.value(QStringLiteral("fp"));
        tls.insert(QStringLiteral("fingerprint"), fp.isEmpty() ? QStringLiteral("chrome") : fp);
        const QString alpn = p.value(QStringLiteral("alpn"));
        if (!alpn.isEmpty()) {
            QJsonArray arr;
            for (const QString &a : alpn.split(QLatin1Char(',')))
                arr.append(a.trimmed());
            tls.insert(QStringLiteral("alpn"), arr);
        }
        // Note: Xray 26 removed tlsSettings.allowInsecure; certificates are verified normally.
        stream.insert(QStringLiteral("tlsSettings"), tls);
    } else if (security == QStringLiteral("reality")) {
        QJsonObject reality;
        const QString sni = p.value(QStringLiteral("sni"));
        if (!sni.isEmpty())
            reality.insert(QStringLiteral("serverName"), sni);
        reality.insert(QStringLiteral("publicKey"), p.value(QStringLiteral("pbk")));
        reality.insert(QStringLiteral("shortId"), p.value(QStringLiteral("sid")));
        const QString spx = p.value(QStringLiteral("spx"));
        if (!spx.isEmpty())
            reality.insert(QStringLiteral("spiderX"), decodePercent(spx));
        const QString fp = p.value(QStringLiteral("fp"));
        reality.insert(QStringLiteral("fingerprint"), fp.isEmpty() ? QStringLiteral("chrome") : fp);
        stream.insert(QStringLiteral("realitySettings"), reality);
    }

    const QString path = p.value(QStringLiteral("path"));
    const QString host = p.value(QStringLiteral("host"));
    if (network == QStringLiteral("ws")) {
        QJsonObject ws;
        ws.insert(QStringLiteral("path"), path.isEmpty() ? QStringLiteral("/") : path);
        if (!host.isEmpty()) {
            QJsonObject headers;
            headers.insert(QStringLiteral("Host"), host);
            ws.insert(QStringLiteral("headers"), headers);
        }
        stream.insert(QStringLiteral("wsSettings"), ws);
    } else if (network == QStringLiteral("grpc") || network == QStringLiteral("gun")) {
        QJsonObject grpc;
        grpc.insert(QStringLiteral("serviceName"), path);
        grpc.insert(QStringLiteral("multiMode"),
                    p.value(QStringLiteral("mode")) == QStringLiteral("multi"));
        stream.insert(QStringLiteral("grpcSettings"), grpc);
    } else if (network == QStringLiteral("httpupgrade")) {
        QJsonObject up;
        up.insert(QStringLiteral("path"), path.isEmpty() ? QStringLiteral("/") : path);
        if (!host.isEmpty())
            up.insert(QStringLiteral("host"), host);
        stream.insert(QStringLiteral("httpupgradeSettings"), up);
    } else if (network == QStringLiteral("splithttp") || network == QStringLiteral("xhttp")) {
        QJsonObject xh;
        xh.insert(QStringLiteral("path"), path.isEmpty() ? QStringLiteral("/") : path);
        if (!host.isEmpty())
            xh.insert(QStringLiteral("host"), host);
        const QString mode = p.value(QStringLiteral("mode"));
        if (!mode.isEmpty())
            xh.insert(QStringLiteral("mode"), mode);
        stream.insert(QStringLiteral("xhttpSettings"), xh);
    } else if (network == QStringLiteral("quic")) {
        QJsonObject quic;
        quic.insert(QStringLiteral("security"), p.value(QStringLiteral("quicSecurity"), QStringLiteral("none")));
        quic.insert(QStringLiteral("key"), path);
        stream.insert(QStringLiteral("quicSettings"), quic);
    } else if (network == QStringLiteral("kcp")) {
        QJsonObject kcp;
        QJsonObject header;
        header.insert(QStringLiteral("type"), p.value(QStringLiteral("headerType"), QStringLiteral("none")));
        kcp.insert(QStringLiteral("header"), header);
        if (!path.isEmpty())
            kcp.insert(QStringLiteral("seed"), path);
        stream.insert(QStringLiteral("kcpSettings"), kcp);
    } else if (network == QStringLiteral("tcp") && p.value(QStringLiteral("headerType")) == QStringLiteral("http")) {
        QJsonObject tcp;
        QJsonObject header;
        header.insert(QStringLiteral("type"), QStringLiteral("http"));
        QJsonObject request;
        request.insert(QStringLiteral("version"), QStringLiteral("1.1"));
        request.insert(QStringLiteral("method"), QStringLiteral("GET"));
        request.insert(QStringLiteral("path"), QJsonArray{path.isEmpty() ? QStringLiteral("/") : path});
        if (!host.isEmpty()) {
            QJsonObject headers;
            headers.insert(QStringLiteral("Host"), QJsonArray{host});
            request.insert(QStringLiteral("headers"), headers);
        }
        header.insert(QStringLiteral("request"), request);
        tcp.insert(QStringLiteral("header"), header);
        stream.insert(QStringLiteral("tcpSettings"), tcp);
    }
    return stream;
}

} // namespace

QString LinkConverter::percentDecode(const QString &s)
{
    return decodePercent(s);
}

bool LinkConverter::buildOutbound(const QString &link, QJsonObject &out, QString &error)
{
    const QUrl url(link);
    const QString scheme = url.scheme().toLower();
    const QMap<QString, QString> p = queryMap(QUrlQuery(url.query()));

    if (scheme == QStringLiteral("vless")) {
        QJsonObject user;
        user.insert(QStringLiteral("id"), decodePercent(url.userName()));
        user.insert(QStringLiteral("encryption"), p.value(QStringLiteral("encryption"), QStringLiteral("none")));
        const QString flow = p.value(QStringLiteral("flow"));
        if (!flow.isEmpty())
            user.insert(QStringLiteral("flow"), flow);
        QJsonObject vnext;
        vnext.insert(QStringLiteral("address"), url.host());
        vnext.insert(QStringLiteral("port"), url.port());
        vnext.insert(QStringLiteral("users"), QJsonArray{user});
        QJsonObject settings;
        settings.insert(QStringLiteral("vnext"), QJsonArray{vnext});
        out.insert(QStringLiteral("protocol"), QStringLiteral("vless"));
        out.insert(QStringLiteral("settings"), settings);
        out.insert(QStringLiteral("streamSettings"), streamSettingsFromParams(p, url.host()));
        out.insert(QStringLiteral("tag"), QStringLiteral("proxy"));
        return true;
    }

    if (scheme == QStringLiteral("trojan")) {
        QJsonObject server;
        server.insert(QStringLiteral("address"), url.host());
        server.insert(QStringLiteral("port"), url.port());
        server.insert(QStringLiteral("password"), decodePercent(url.userName()));
        QJsonObject settings;
        settings.insert(QStringLiteral("servers"), QJsonArray{server});
        out.insert(QStringLiteral("protocol"), QStringLiteral("trojan"));
        out.insert(QStringLiteral("settings"), settings);
        out.insert(QStringLiteral("streamSettings"), streamSettingsFromParams(p, url.host()));
        out.insert(QStringLiteral("tag"), QStringLiteral("proxy"));
        return true;
    }

    if (scheme == QStringLiteral("vmess")) {
        const QString b64 = link.mid(QStringLiteral("vmess://").size());
        const QByteArray decoded = QByteArray::fromBase64(b64.toUtf8());
        const QJsonDocument doc = QJsonDocument::fromJson(decoded);
        if (!doc.isObject()) {
            error = QStringLiteral("بدنهٔ VMess قابل خواندن نیست");
            return false;
        }
        const QJsonObject v = doc.object();
        QJsonObject user;
        user.insert(QStringLiteral("id"), v.value(QStringLiteral("id")).toString());
        user.insert(QStringLiteral("alterId"), v.value(QStringLiteral("aid")).toVariant().toInt());
        const QString scy = v.value(QStringLiteral("scy")).toString();
        user.insert(QStringLiteral("security"), scy.isEmpty() ? QStringLiteral("auto") : scy);
        const QString flow = v.value(QStringLiteral("flow")).toString();
        if (!flow.isEmpty())
            user.insert(QStringLiteral("flow"), flow);
        QJsonObject vnext;
        vnext.insert(QStringLiteral("address"), v.value(QStringLiteral("add")).toString());
        vnext.insert(QStringLiteral("port"), v.value(QStringLiteral("port")).toVariant().toInt());
        vnext.insert(QStringLiteral("users"), QJsonArray{user});
        QJsonObject settings;
        settings.insert(QStringLiteral("vnext"), QJsonArray{vnext});
        out.insert(QStringLiteral("protocol"), QStringLiteral("vmess"));
        out.insert(QStringLiteral("settings"), settings);

        QMap<QString, QString> mp;
        mp.insert(QStringLiteral("type"), v.value(QStringLiteral("net")).toString());
        mp.insert(QStringLiteral("security"), v.value(QStringLiteral("tls")).toString());
        mp.insert(QStringLiteral("host"), v.value(QStringLiteral("host")).toString());
        mp.insert(QStringLiteral("path"), v.value(QStringLiteral("path")).toString());
        mp.insert(QStringLiteral("sni"), v.value(QStringLiteral("sni")).toString());
        mp.insert(QStringLiteral("alpn"), v.value(QStringLiteral("alpn")).toString());
        mp.insert(QStringLiteral("fp"), v.value(QStringLiteral("fp")).toString());
        mp.insert(QStringLiteral("headerType"), v.value(QStringLiteral("type")).toString());
        out.insert(QStringLiteral("streamSettings"),
                   streamSettingsFromParams(mp, v.value(QStringLiteral("add")).toString()));
        out.insert(QStringLiteral("tag"), QStringLiteral("proxy"));
        return true;
    }

    if (scheme == QStringLiteral("ss") || scheme == QStringLiteral("shadowsocks")) {
        QString method;
        QString password;
        if (!url.password().isEmpty()) {
            method = decodePercent(url.userName());
            password = decodePercent(url.password());
        } else {
            QString ui = decodePercent(url.userName());
            if (!ui.contains(QLatin1Char(':'))) {
                QByteArray dec = QByteArray::fromBase64(ui.toUtf8(), QByteArray::Base64UrlEncoding);
                if (dec.isEmpty())
                    dec = QByteArray::fromBase64(ui.toUtf8());
                ui = QString::fromUtf8(dec);
            }
            const int idx = ui.indexOf(QLatin1Char(':'));
            if (idx < 0) {
                error = QStringLiteral("یوزرنیم Shadowsocks قابل خواندن نیست");
                return false;
            }
            method = ui.left(idx);
            password = ui.mid(idx + 1);
        }
        QJsonObject server;
        server.insert(QStringLiteral("address"), url.host());
        server.insert(QStringLiteral("port"), url.port());
        server.insert(QStringLiteral("method"), method);
        server.insert(QStringLiteral("password"), password);
        QJsonObject settings;
        settings.insert(QStringLiteral("servers"), QJsonArray{server});
        out.insert(QStringLiteral("protocol"), QStringLiteral("shadowsocks"));
        out.insert(QStringLiteral("settings"), settings);
        out.insert(QStringLiteral("tag"), QStringLiteral("proxy"));
        return true;
    }

    error = QStringLiteral("پروتکل پشتیبانی نمی‌شود: %1").arg(scheme);
    return false;
}
