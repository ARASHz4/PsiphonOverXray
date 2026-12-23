#pragma once

#include <QObject>

class AppSettings;
class QQuickWindow;
class QTimer;

// Persists/restores the main QML window geometry (debounced saves on
// move/resize/visibility changes). Extracted from AppController.
class WindowStateManager : public QObject {
    Q_OBJECT

public:
    WindowStateManager(AppSettings *settings, QObject *parent = nullptr);

    // Applies saved geometry; returns the saved maximized flag.
    bool restore(QQuickWindow *window);
    void save() const;

private:
    AppSettings *m_settings = nullptr;
    QQuickWindow *m_window = nullptr;
    QTimer *m_saveTimer = nullptr;
};
