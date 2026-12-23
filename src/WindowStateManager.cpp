#include "WindowStateManager.h"

#include <QQuickWindow>
#include <QTimer>

#include "AppSettings.h"

WindowStateManager::WindowStateManager(AppSettings *settings, QObject *parent)
    : QObject(parent), m_settings(settings)
{
    m_saveTimer = new QTimer(this);
    m_saveTimer->setSingleShot(true);
    m_saveTimer->setInterval(500);
    connect(m_saveTimer, &QTimer::timeout, this, [this]() { save(); });
}

bool WindowStateManager::restore(QQuickWindow *window)
{
    if (!window)
        return false;
    m_window = window;
    const AppSettings::WindowGeometry g = m_settings->windowGeometry();
    if (g.valid)
        window->setGeometry(g.x, g.y, g.width, g.height);
    auto schedule = [this]() { m_saveTimer->start(); };
    connect(window, &QWindow::xChanged, this, schedule);
    connect(window, &QWindow::yChanged, this, schedule);
    connect(window, &QWindow::widthChanged, this, schedule);
    connect(window, &QWindow::heightChanged, this, schedule);
    connect(window, &QWindow::visibilityChanged, this, schedule);
    return g.maximized;
}

void WindowStateManager::save() const
{
    if (!m_window)
        return;
    const QWindow::Visibility vis = m_window->visibility();
    const bool maximized = (m_window->windowState() & Qt::WindowMaximized)
                           || vis == QWindow::Maximized || vis == QWindow::FullScreen;
    if (maximized) {
        // Keep the last normal-mode geometry; only the flag changes.
        const AppSettings::WindowGeometry prev = m_settings->windowGeometry();
        m_settings->setWindowGeometry(prev.x, prev.y, prev.width, prev.height, true);
    } else if (vis == QWindow::Windowed || vis == QWindow::Hidden) {
        m_settings->setWindowGeometry(m_window->x(), m_window->y(),
                                      m_window->width(), m_window->height(), false);
    }
    // Minimized: keep the previously saved geometry untouched.
}
