#include "TrayManager.h"

#include <QAction>
#include <QFont>
#include <QMenu>
#include <QPainter>
#include <QPixmap>
#include <QSystemTrayIcon>

TrayManager::TrayManager(QObject *parent) : QObject(parent)
{
    m_tray = new QSystemTrayIcon(makeIcon(false, false), this);
    auto *trayMenu = new QMenu(); // tray takes ownership
    m_connectAction = trayMenu->addAction(QStringLiteral("Connect"), this,
                                          [this]() { emit connectToggleRequested(); });
    m_psiphonAction = trayMenu->addAction(QStringLiteral("Use Psiphon tunnel"), this,
                                          [this](bool on) { emit psiphonToggleRequested(on); });
    m_psiphonAction->setCheckable(true);
    trayMenu->addSeparator();
    m_showAction = trayMenu->addAction(QStringLiteral("Show window"), this,
                                       [this]() { emit showRequested(); });
    trayMenu->addSeparator();
    m_quitAction = trayMenu->addAction(QStringLiteral("Quit completely"), this,
                                       [this]() { emit quitRequested(); });
    m_tray->setContextMenu(trayMenu);
    connect(m_tray, &QSystemTrayIcon::activated, this,
            [this](QSystemTrayIcon::ActivationReason r) { emit activated(r); });
    m_tray->show();
}

QIcon TrayManager::makeIcon(bool connected, bool psiphon)
{
    // State is encoded twice so it stays readable at menu-bar size:
    // background color (gray / green / violet) plus a status dot
    // (red when disconnected, green when connected).
    const QColor bg = psiphon ? QColor(124, 58, 237)
                              : (connected ? QColor(22, 163, 74) : QColor(107, 114, 128));
    const QColor dot = connected ? QColor(34, 197, 94) : QColor(239, 68, 68);
    QPixmap pix(64, 64);
    pix.fill(Qt::transparent);
    QPainter painter(&pix);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setBrush(bg);
    painter.setPen(Qt::NoPen);
    painter.drawRoundedRect(2, 2, 60, 60, 12, 12);
    painter.setPen(Qt::white);
    QFont font = painter.font();
    font.setPointSize(32);
    font.setBold(true);
    painter.setFont(font);
    painter.drawText(QRect(0, 0, 64, 60), Qt::AlignCenter, QStringLiteral("P"));
    painter.setBrush(Qt::white);
    painter.drawEllipse(QPoint(48, 48), 11, 11);
    painter.setBrush(dot);
    painter.drawEllipse(QPoint(48, 48), 8, 8);
    return QIcon(pix);
}

void TrayManager::refresh(bool connected, bool psiphon, const QString &tooltip, const QString &connectText,
                          bool psiphonChecked, bool psiphonEnabled, const QString &psiphonText,
                          const QString &showText, const QString &quitText)
{
    m_tray->setIcon(makeIcon(connected, psiphon));
    m_tray->setToolTip(tooltip);
    reapplyTexts(connectText, psiphonText, showText, quitText, psiphonChecked, psiphonEnabled);
}

void TrayManager::reapplyTexts(const QString &connectText, const QString &psiphonText, const QString &showText,
                               const QString &quitText, bool psiphonChecked, bool psiphonEnabled)
{
    if (m_connectAction)
        m_connectAction->setText(connectText);
    if (m_psiphonAction) {
        m_psiphonAction->setText(psiphonText);
        m_psiphonAction->setChecked(psiphonChecked);
        m_psiphonAction->setEnabled(psiphonEnabled);
    }
    if (m_showAction)
        m_showAction->setText(showText);
    if (m_quitAction)
        m_quitAction->setText(quitText);
}
