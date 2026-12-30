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
    // macOS menu-bar extras must be template (mask/tint) images: the
    // system tints the silhouette black/white to match the menu bar.
    // Color is impossible in that mode (tint is per-image: a colored dot
    // on a tinted shield cannot exist), so state is encoded purely in
    // the silhouette's opacity: faint shield when disconnected, solid
    // (full-opacity) shield when connected. No dot/notch at all.
    const int px = 36; // 18pt @2x
    QPixmap pix(px, px);
    pix.fill(Qt::transparent);
    QPainter painter(&pix);
    painter.setRenderHint(QPainter::Antialiasing);
    const int alpha = connected ? 255 : 115;
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(0, 0, 0, alpha));
    // App emblem silhouette: shield with a punched "P" (PsiphonOverXray) —
    // matches the app icon; the letter is knocked out so it reads as a
    // light letter inside the dark shield on either menu-bar theme.
    QPainterPath shield;
    shield.moveTo(18, 2.0);
    shield.lineTo(29.7, 5.7);
    shield.lineTo(29.7, 16.7);
    shield.cubicTo(29.7, 25.3, 24.4, 30.7, 18, 34.0);
    shield.cubicTo(11.6, 30.7, 6.3, 25.3, 6.3, 16.7);
    shield.lineTo(6.3, 5.7);
    shield.closeSubpath();
    painter.fillPath(shield, painter.brush());
    painter.setCompositionMode(QPainter::CompositionMode_Clear);
    {
        QFont letter = painter.font();
        letter.setFamily(QStringLiteral("Arial Rounded MT Bold"));
        letter.setPixelSize(19);
        letter.setBold(true);
        painter.setFont(letter);
        // drawText paints with the pen (NoPen above would draw nothing);
        // in Clear mode any pen color erases, punching the letter out.
        painter.setPen(Qt::black);
        painter.drawText(QRectF(8, 7, 20, 22), Qt::AlignCenter, QStringLiteral("P"));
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
