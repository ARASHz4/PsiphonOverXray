#pragma once

#include "TunBackend.h"

// MacTunBackend backend: see TunBackend.h. The implementation lives in
// MacTunBackend.cpp and is only compiled on its platform.
class MacTunBackend : public TunBackend {
public:
    using TunBackend::TunBackend;

    bool startTun(const QString &binaryPath, const QString &configPath, const QString &logPath,
                  QString &error, bool allowElevatedFallback) override;
    bool startTun2Proxy(const QString &binaryPath, int socksPort, const QString &logPath,
                        QString &error, bool allowElevatedFallback) override;
    void stopTun() override;
    bool tunRunning() const override;
    void checkAlive() override;
    void adoptTunPid(qint64 pid) override;
    bool ensureTunSudoers(const QString &bundledBinary, QString &error, bool *installAttempted) override;
    void removeInstalledHelper() override;

    QString defaultInterfaceName() const override;
    void applyInterfaceDns() override;
    void removeInterfaceDns() override;
    void applyScopedDns() override;
    void restoreLegacyDns(bool allowElevatedFallback) override;
    void restoreSystemDnsSnapshot() override;
    bool setupDefaultRoutes(QString &error) override;
    bool removeDefaultRoutes() override;
    void flushConnectionStates() override;
    QString foreignTunInterface() const override;

private:
    QString tunDnsServiceName() const;
    QString tunDnsBackupPath() const;
    QString dnsSnapshotPath() const;
    // Default-route management for tun2proxy (launched without --setup so
    // it never rewrites the Wi-Fi service DNS / /etc/resolv.conf): the app
    // installs the tunnel default route itself and restores the original.
    bool setupTunRoutes(QString &error);
    bool removeTunRoutes();
    bool runRouteCommand(const QStringList &args);
    QString tunPeerGateway() const;
    bool runRouteSequence(const QList<QStringList> &commands, int firstRequiredIndex);
    QString m_routesOrigGateway;
    QString m_routesOrigIface;
    bool m_routesInstalled = false;
    QStringList m_dnsRouteIps;
    QStringList m_dnsRouteIpsV6;
    QString m_dnsRouteGateway;
    int m_routeSudoOk = -1; // cached sudo-route probe: -1 unknown, 0 no, 1 yes
};
