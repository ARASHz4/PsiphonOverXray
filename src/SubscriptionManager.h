#pragma once

#include <QObject>
#include <QStringList>
#include <QUrl>

class QNetworkAccessManager;
class QNetworkReply;

// Fetches a subscription URL, decodes Base64 output if needed and extracts share links.
class SubscriptionManager : public QObject {
    Q_OBJECT

public:
    explicit SubscriptionManager(QObject *parent = nullptr);

    void fetch(const QUrl &url);
    static QStringList parseLinks(const QString &content);

signals:
    void linksReady(const QStringList &links);
    void fetchFailed(const QString &message);

private slots:
    void onFinished(QNetworkReply *reply);

private:
    QNetworkAccessManager *m_net = nullptr;
};
