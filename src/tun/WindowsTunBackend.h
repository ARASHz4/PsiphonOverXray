#pragma once

#include "TunBackend.h"

// WindowsTunBackend backend: see TunBackend.h. The implementation lives in
// WindowsTunBackend.cpp and is only compiled on its platform.
class WindowsTunBackend : public TunBackend {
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
    bool ensurePamTid(QString &error) override;
    void removeInstalledHelper() override;

    QString defaultInterfaceName() const override;
    void applyInterfaceDns() override;
    void removeInterfaceDns() override;
    void restoreLegacyDns(bool allowElevatedFallback) override;
    QString foreignTunInterface() const override;
};
