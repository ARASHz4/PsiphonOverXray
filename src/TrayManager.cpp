#include "TrayManager.h"

#include <QAction>
#include <QFont>
#include <QMenu>
#include <QPainter>
#include <QPainterPath>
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
#if defined(Q_OS_MACOS)
    // macOS menu-bar extras must be template (mask) images: a monochrome
    // silhouette whose alpha the system tints black/white to match the
    // menu bar. A color image renders as-is (a big colored square) and
    // never adapts. State is encoded in the silhouette itself: faint
    // when disconnected, solid when connected, solid + a punched badge
    // dot at the lower-right when the Psiphon tunnel is on.
    const int px = 36; // 18pt @2x
    QPixmap pix(px, px);
    pix.fill(Qt::transparent);
    QPainter painter(&pix);
    painter.setRenderHint(QPainter::Antialiasing);
    const int alpha = connected ? 255 : 115;
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(0, 0, 0, alpha));
    // Droplet silhouette (app emblem): round bulb + tapered top.
    painter.drawEllipse(QRectF(8.5, 12.5, 19, 19));
    QPainterPath tip;
    tip.moveTo(18, 2.5);
    tip.lineTo(10.5, 17);
    tip.lineTo(25.5, 17);
    tip.closeSubpath();
    painter.fillPath(tip, painter.brush());
    if (connected) {
        painter.setCompositionMode(QPainter::CompositionMode_Clear);
        if (psiphon)
            painter.drawEllipse(QPointF(28.5, 28.5), 4.5, 4.5);
        else
            painter.drawEllipse(QPointF(18, 22), 3.2, 3.2);
    }
    painter.end();
    pix.setDevicePixelRatio(2.0); // 36px backing for an 18pt menu-bar slot
    QIcon icon;
    icon.addPixmap(pix, QIcon::Normal, QIcon::Off);
    icon.setIsMask(true); // NSImage template: system tints it
    return icon;
#else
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
#endif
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
