#include "SubscriptionManager.h"

#include "Version.h"

#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>

SubscriptionManager::SubscriptionManager(QObject *parent)
    : QObject(parent), m_net(new QNetworkAccessManager(this))
{
    connect(m_net, &QNetworkAccessManager::finished, this, &SubscriptionManager::onFinished);
}

void SubscriptionManager::fetch(const QUrl &url)
{
    QNetworkRequest request(url);
    request.setRawHeader("User-Agent", ("PsiphonOverXray/" + QStringLiteral(APP_VERSION)).toUtf8());
    request.setRawHeader("Accept", "*/*");
    auto *reply = m_net->get(request);
    connect(reply, &QNetworkReply::sslErrors, this, [reply](const QList<QSslError> &errs) {
        reply->ignoreSslErrors(errs);
    });
}

QStringList SubscriptionManager::parseLinks(const QString &content)
{
    QString text = content.trimmed();
    if (!text.contains(QStringLiteral("://")))
        text = QString::fromUtf8(QByteArray::fromBase64(text.toUtf8()));

    QStringList links;
    const QStringList lines = text.split(QRegularExpression(QStringLiteral("[\\r\\n]+")), Qt::SkipEmptyParts);
    for (const QString &rawLine : lines) {
        const QString line = rawLine.trimmed();
        const int sep = line.indexOf(QStringLiteral("://"));
        if (sep < 0)
            continue;
        const QString scheme = line.left(sep).toLower();
        if (scheme == QStringLiteral("vless") || scheme == QStringLiteral("vmess") ||
            scheme == QStringLiteral("trojan") || scheme == QStringLiteral("ss") ||
            scheme == QStringLiteral("shadowsocks") || scheme == QStringLiteral("http") ||
            scheme == QStringLiteral("socks") || scheme == QStringLiteral("socks5") ||
            scheme == QStringLiteral("hysteria2") || scheme == QStringLiteral("hy2") ||
            scheme == QStringLiteral("tuic") || scheme == QStringLiteral("anytls"))
            links.append(line);
    }
    return links;
}

void SubscriptionManager::onFinished(QNetworkReply *reply)
{
    if (reply->error() != QNetworkReply::NoError) {
        emit fetchFailed(reply->errorString());
        reply->deleteLater();
        return;
    }

    const QString content = QString::fromUtf8(reply->readAll()).trimmed();
    reply->deleteLater();

    if (content.startsWith(QStringLiteral("proxies:"))) {
        emit fetchFailed(QStringLiteral("Clash YAML subscription is not supported (Base64 share links required)"));
        return;
    }

    const QStringList links = parseLinks(content);
    if (links.isEmpty())
        emit fetchFailed(QStringLiteral("No VLESS/VMess/Trojan/Shadowsocks configs found in the subscription"));
    else
        emit linksReady(links);
}
