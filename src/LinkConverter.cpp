#include "LinkConverter.h"

#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMap>
#include <QSet>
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
        {
            QJsonObject headers;
            QString hostHdr = host;
            if (hostHdr.isEmpty())
                hostHdr = p.value(QStringLiteral("sni"));
            if (hostHdr.isEmpty())
                hostHdr = fallbackHost;
            if (!hostHdr.isEmpty())
                headers.insert(QStringLiteral("Host"), QJsonArray{hostHdr});
            headers.insert(QStringLiteral("User-Agent"),
                           QJsonArray{QStringLiteral("Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/124.0.0.0 Safari/537.36")});
            headers.insert(QStringLiteral("Accept-Encoding"), QJsonArray{QStringLiteral("gzip, deflate")});
            headers.insert(QStringLiteral("Connection"), QJsonArray{QStringLiteral("keep-alive")});
            headers.insert(QStringLiteral("Pragma"), QJsonArray{QStringLiteral("no-cache")});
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

bool LinkConverter::buildOutbound(const QString &link, CoreEngine &engine, QJsonObject &out, QString &error)
{
    const QUrl url(link);
    const QString scheme = url.scheme().toLower();
    const QMap<QString, QString> p = queryMap(QUrlQuery(url.query()));
    engine = CoreEngine::Xray;

    if (scheme == QStringLiteral("vless")) {
        // Flat settings: Xray >= 26.12 removed the classic vnext[] wrapper;
        // the flat form is accepted by older builds too (verified).
        QJsonObject settings;
        settings.insert(QStringLiteral("address"), url.host());
        settings.insert(QStringLiteral("port"), url.port());
        settings.insert(QStringLiteral("id"), decodePercent(url.userName()));
        settings.insert(QStringLiteral("encryption"), p.value(QStringLiteral("encryption"), QStringLiteral("none")));
        const QString flow = p.value(QStringLiteral("flow"));
        if (!flow.isEmpty())
            settings.insert(QStringLiteral("flow"), flow);
        out.insert(QStringLiteral("protocol"), QStringLiteral("vless"));
        out.insert(QStringLiteral("settings"), settings);
        out.insert(QStringLiteral("streamSettings"), streamSettingsFromParams(p, url.host()));
        out.insert(QStringLiteral("tag"), QStringLiteral("proxy"));
        return true;
    }

    if (scheme == QStringLiteral("trojan")) {
        QJsonObject settings;
        settings.insert(QStringLiteral("address"), url.host());
        settings.insert(QStringLiteral("port"), url.port());
        settings.insert(QStringLiteral("password"), decodePercent(url.userName()));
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
            error = QStringLiteral("VMess body cannot be parsed");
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
        QJsonObject settings;
        settings.insert(QStringLiteral("address"), v.value(QStringLiteral("add")).toString());
        settings.insert(QStringLiteral("port"), v.value(QStringLiteral("port")).toVariant().toInt());
        for (auto it = user.begin(); it != user.end(); ++it)
            settings.insert(it.key(), it.value());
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
                error = QStringLiteral("Shadowsocks username cannot be parsed");
                return false;
            }
            method = ui.left(idx);
            password = ui.mid(idx + 1);
        }
        QJsonObject settings;
        settings.insert(QStringLiteral("address"), url.host());
        settings.insert(QStringLiteral("port"), url.port());
        settings.insert(QStringLiteral("method"), method);
        settings.insert(QStringLiteral("password"), password);
        out.insert(QStringLiteral("protocol"), QStringLiteral("shadowsocks"));
        out.insert(QStringLiteral("settings"), settings);
        out.insert(QStringLiteral("tag"), QStringLiteral("proxy"));
        return true;
    }

    if (scheme == QStringLiteral("http")) {
        QJsonObject settings;
        settings.insert(QStringLiteral("address"), url.host());
        settings.insert(QStringLiteral("port"), url.port());
        if (!url.userName().isEmpty()) {
            QJsonObject cred;
            cred.insert(QStringLiteral("user"), decodePercent(url.userName()));
            cred.insert(QStringLiteral("pass"), decodePercent(url.password()));
            settings.insert(QStringLiteral("users"), QJsonArray{cred});
        }
        out.insert(QStringLiteral("protocol"), QStringLiteral("http"));
        out.insert(QStringLiteral("settings"), settings);
        out.insert(QStringLiteral("streamSettings"), streamSettingsFromParams(p, url.host()));
        out.insert(QStringLiteral("tag"), QStringLiteral("proxy"));
        return true;
    }

    if (scheme == QStringLiteral("socks") || scheme == QStringLiteral("socks5")) {
        QJsonObject settings;
        settings.insert(QStringLiteral("address"), url.host());
        settings.insert(QStringLiteral("port"), url.port());
        if (!url.userName().isEmpty()) {
            QJsonObject cred;
            cred.insert(QStringLiteral("user"), decodePercent(url.userName()));
            cred.insert(QStringLiteral("pass"), decodePercent(url.password()));
            settings.insert(QStringLiteral("users"), QJsonArray{cred});
        }
        out.insert(QStringLiteral("protocol"), QStringLiteral("socks"));
        out.insert(QStringLiteral("settings"), settings);
        out.insert(QStringLiteral("tag"), QStringLiteral("proxy"));
        return true;
    }

    // sing-box engines (not supported by Xray core)
    auto singTls = [&]() {
        QJsonObject tls;
        tls.insert(QStringLiteral("enabled"), true);
        tls.insert(QStringLiteral("server_name"), p.value(QStringLiteral("sni"), url.host()));
        const QString ins = p.value(QStringLiteral("insecure"));
        tls.insert(QStringLiteral("insecure"), ins == QStringLiteral("1") || ins == QStringLiteral("true"));
        const QString alpn = p.value(QStringLiteral("alpn"));
        if (!alpn.isEmpty()) {
            QJsonArray arr;
            for (const QString &a : alpn.split(QLatin1Char(',')))
                arr.append(a.trimmed());
            tls.insert(QStringLiteral("alpn"), arr);
        }
        return tls;
    };

    if (scheme == QStringLiteral("hysteria2") || scheme == QStringLiteral("hy2")) {
        engine = CoreEngine::SingBox;
        out.insert(QStringLiteral("type"), QStringLiteral("hysteria2"));
        out.insert(QStringLiteral("tag"), QStringLiteral("proxy"));
        out.insert(QStringLiteral("server"), url.host());
        out.insert(QStringLiteral("server_port"), url.port());
        out.insert(QStringLiteral("password"), decodePercent(url.userName()));
        out.insert(QStringLiteral("tls"), singTls());
        const QString obfs = p.value(QStringLiteral("obfs"));
        if (!obfs.isEmpty()) {
            QJsonObject o;
            o.insert(QStringLiteral("type"), obfs);
            const QString obp = p.value(QStringLiteral("obfs-password"));
            if (!obp.isEmpty())
                o.insert(QStringLiteral("password"), obp);
            out.insert(QStringLiteral("obfs"), o);
        }
        return true;
    }

    if (scheme == QStringLiteral("tuic")) {
        engine = CoreEngine::SingBox;
        out.insert(QStringLiteral("type"), QStringLiteral("tuic"));
        out.insert(QStringLiteral("tag"), QStringLiteral("proxy"));
        out.insert(QStringLiteral("server"), url.host());
        out.insert(QStringLiteral("server_port"), url.port());
        out.insert(QStringLiteral("uuid"), decodePercent(url.userName()));
        out.insert(QStringLiteral("password"), decodePercent(url.password()));
        QString cc = p.value(QStringLiteral("congestion_control"));
        if (cc.isEmpty())
            cc = p.value(QStringLiteral("congestion"));
        if (!cc.isEmpty())
            out.insert(QStringLiteral("congestion_control"), cc);
        out.insert(QStringLiteral("tls"), singTls());
        return true;
    }

    if (scheme == QStringLiteral("anytls")) {
        engine = CoreEngine::SingBox;
        out.insert(QStringLiteral("type"), QStringLiteral("anytls"));
        out.insert(QStringLiteral("tag"), QStringLiteral("proxy"));
        out.insert(QStringLiteral("server"), url.host());
        out.insert(QStringLiteral("server_port"), url.port());
        out.insert(QStringLiteral("password"), decodePercent(url.userName()));
        out.insert(QStringLiteral("tls"), singTls());
        return true;
    }

    error = QStringLiteral("Unsupported protocol: %1").arg(scheme);
    return false;
}

bool LinkConverter::outboundFromJsonText(const QString &text, CoreEngine &engine, QJsonObject &out, QString &error)
{
    QJsonParseError perr;
    const QJsonDocument doc = QJsonDocument::fromJson(text.toUtf8(), &perr);
    if (perr.error != QJsonParseError::NoError || !doc.isObject()) {
        error = QStringLiteral("Invalid JSON: %1").arg(perr.errorString());
        return false;
    }
    const QJsonObject root = doc.object();

    const QJsonArray outbounds = root.value(QStringLiteral("outbounds")).toArray();
    for (const QJsonValue &v : outbounds) {
        const QJsonObject ob = v.toObject();
        if (ob.contains(QStringLiteral("protocol"))) {
            const QString proto = ob.value(QStringLiteral("protocol")).toString();
            if (proto != QStringLiteral("freedom") && proto != QStringLiteral("blackhole") &&
                proto != QStringLiteral("dns")) {
                engine = CoreEngine::Xray;
                out = ob;
                if (!out.contains(QStringLiteral("tag")))
                    out.insert(QStringLiteral("tag"), QStringLiteral("proxy"));
                return true;
            }
        } else if (ob.contains(QStringLiteral("type"))) {
            const QString type = ob.value(QStringLiteral("type")).toString();
            if (type != QStringLiteral("direct") && type != QStringLiteral("dns")) {
                engine = CoreEngine::SingBox;
                out = ob;
                out.insert(QStringLiteral("tag"), QStringLiteral("proxy"));
                return true;
            }
        }
    }
    if (root.contains(QStringLiteral("protocol"))) {
        engine = CoreEngine::Xray;
        out = root;
        if (!out.contains(QStringLiteral("tag")))
            out.insert(QStringLiteral("tag"), QStringLiteral("proxy"));
        return true;
    }
    if (root.contains(QStringLiteral("type"))) {
        engine = CoreEngine::SingBox;
        out = root;
        out.insert(QStringLiteral("tag"), QStringLiteral("proxy"));
        return true;
    }
    error = QStringLiteral("JSON config must contain an Xray (protocol) or sing-box (type) outbound");
    return false;
}

QStringList LinkConverter::extractConfigPayloads(const QString &text, QString &error)
{
    error.clear();
    static const QStringList kSchemes = {
        QStringLiteral("vless://"), QStringLiteral("vmess://"), QStringLiteral("trojan://"),
        QStringLiteral("shadowsocks://"), QStringLiteral("ss://"), QStringLiteral("hysteria2://"),
        QStringLiteral("hy2://"), QStringLiteral("tuic://"), QStringLiteral("anytls://"),
        QStringLiteral("socks5://"), QStringLiteral("socks://"), QStringLiteral("http://"),
    };
    const auto isTokenChar = [](QChar c) {
        return !c.isSpace() && !QStringLiteral("\"'<>`[]{}|()\\").contains(c);
    };
    const auto balancedEnd = [&text](int start) {
        int depth = 0;
        bool inString = false;
        bool escaped = false;
        for (int j = start; j < text.size(); ++j) {
            const QChar c = text.at(j);
            if (inString) {
                if (escaped)
                    escaped = false;
                else if (c == QLatin1Char('\\'))
                    escaped = true;
                else if (c == QLatin1Char('"'))
                    inString = false;
            } else if (c == QLatin1Char('"')) {
                inString = true;
            } else if (c == QLatin1Char('{')) {
                ++depth;
            } else if (c == QLatin1Char('}') && --depth == 0) {
                return j;
            }
        }
        return -1;
    };

    QStringList payloads;
    QSet<QString> seen;
    const int len = text.size();
    for (int i = 0; i < len; ++i) {
        if (text.at(i) == QLatin1Char('{')) {
            const int end = balancedEnd(i);
            if (end > i) {
                const QString candidate = text.mid(i, end - i + 1);
                QJsonObject probe;
                CoreEngine engine = CoreEngine::Xray;
                QString err;
                if (outboundFromJsonText(candidate, engine, probe, err) && !seen.contains(candidate)) {
                    seen.insert(candidate);
                    payloads.append(candidate);
                    i = end;
                }
            }
            continue;
        }
        // URI token only at a word boundary.
        if (i > 0) {
            const QChar prev = text.at(i - 1);
            if (prev.isLetterOrNumber() || prev == QLatin1Char('+') || prev == QLatin1Char('-')
                || prev == QLatin1Char('.') || prev == QLatin1Char('/') || prev == QLatin1Char(':'))
                continue;
        }
        QString scheme;
        for (const QString &candidate : kSchemes) {
            if (text.mid(i, candidate.size()).compare(candidate, Qt::CaseInsensitive) == 0) {
                scheme = candidate;
                break;
            }
        }
        if (scheme.isEmpty())
            continue;
        int end = i;
        while (end < len && isTokenChar(text.at(end)))
            ++end;
        QString token = text.mid(i, end - i);
        while (!token.isEmpty() && QStringLiteral(".,;:!?").contains(token.back()))
            token.chop(1);
        i = end - 1;
        if (token.size() <= scheme.size() + 2)
            continue;
        QJsonObject probe;
        CoreEngine engine = CoreEngine::Xray;
        QString err;
        bool ok = false;
        if (scheme == QStringLiteral("vmess://")) {
            ok = buildOutbound(token, engine, probe, err);
        } else {
            const QUrl url(token);
            // Junk web URLs (no explicit port) are prose, not configs.
            if (!url.host().isEmpty() && url.port() != -1)
                ok = buildOutbound(token, engine, probe, err);
        }
        if (!ok) {
            if (error.isEmpty() && !err.isEmpty())
                error = err;
            continue;
        }
        if (!seen.contains(token)) {
            seen.insert(token);
            payloads.append(token);
        }
    }
    return payloads;
}
