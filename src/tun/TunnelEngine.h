#pragma once

#include <QObject>
#include <QString>
#include <functional>

class ProcessManager;
class TunBackend;

// One tunnel engine implementation (sing-box pre-core or tun2proxy).
// The per-OS TunBackend only provides platform primitives (elevated
// launch, pid tracking, interface/DNS queries, routes); everything that
// differs between tunnel engines — config generation, selector handling,
// route/DNS policy — lives in the concrete engine classes here.
// TunManager owns both engines and delegates by the selected engine.
class TunnelEngine : public QObject {
    Q_OBJECT

public:
    TunnelEngine(ProcessManager *proc, TunBackend *backend, const QString &supportDir,
                 std::function<void(const QString &)> logFn,
                 std::function<void(const QString &)> errorFn, QObject *parent = nullptr);
    ~TunnelEngine() override = default;

    void setBackend(TunBackend *backend) { m_backend = backend; }

    virtual bool start(bool psiphonActive) = 0;
    virtual void stop() = 0;
    virtual void applySelector(bool psiphonActive) { Q_UNUSED(psiphonActive); }
    // Scoped per-interface DNS for this engine (sing-box only; tun2proxy
    // must not touch system DNS in any form).
    virtual void applyScopedDns() {}

protected:
    // Keeps the "TunManager" translation context of the moved code.
    QString trTun(const char *en) const;
    void logLine(const QString &line);
    void emitError(const QString &message);
    // Shared start guard: refuse when a foreign TUN owns the default
    // route. Logs + emits the error; returns true on conflict.
    bool checkForeignConflict();
    void writePidFile();

    ProcessManager *m_proc = nullptr;
    TunBackend *m_backend = nullptr;
    QString m_supportDir;
    std::function<void(const QString &)> m_logFn;
    std::function<void(const QString &)> m_errorFn;
};
