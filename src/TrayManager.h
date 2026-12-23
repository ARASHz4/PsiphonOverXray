#pragma once

#include <QIcon>
#include <QObject>
#include <QString>
#include <QSystemTrayIcon>

class QAction;
class QMenu;

// Owns the tray icon and its context menu. All user-visible strings are
// supplied by AppController (which owns the translation context) through
// refresh(); this class only draws state and forwards clicks as signals.
class TrayManager : public QObject {
    Q_OBJECT

public:
    explicit TrayManager(QObject *parent = nullptr);

    void refresh(bool connected, bool psiphon, const QString &tooltip, const QString &connectText,
                 bool psiphonChecked, bool psiphonEnabled, const QString &psiphonText,
                 const QString &showText, const QString &quitText);
    void reapplyTexts(const QString &connectText, const QString &psiphonText, const QString &showText,
                      const QString &quitText, bool psiphonChecked, bool psiphonEnabled);

    static QIcon makeIcon(bool connected, bool psiphon);

signals:
    void connectToggleRequested();
    void psiphonToggleRequested(bool on);
    void showRequested();
    void quitRequested();
    void activated(QSystemTrayIcon::ActivationReason reason);

private:
    QSystemTrayIcon *m_tray = nullptr;
    QAction *m_connectAction = nullptr;
    QAction *m_psiphonAction = nullptr;
    QAction *m_showAction = nullptr;
    QAction *m_quitAction = nullptr;
};
