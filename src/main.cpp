#include <QApplication>
#include <QIcon>
#include <QLibraryInfo>
#include <QLocalServer>
#include <QLocalSocket>
#include <QEventLoop>
#include <QQmlApplicationEngine>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQuickWindow>

#include "AppController.h"
#include "Version.h"

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("PsiphonOverXray"));
    app.setOrganizationName(QStringLiteral("Local"));
    app.setApplicationVersion(QStringLiteral(APP_VERSION));
    // Taskbar/window icon (the exe-embedded .ico alone does not reach the
    // QML window on Windows, so the taskbar button showed no icon).
    app.setWindowIcon(QIcon(QStringLiteral(":/icons/PsiphonOverXray.svg")));

    // Single-instance guard: two copies running at once fight over the
    // fixed engine/TUN ports (18080/1081/utun100) and the second one's
    // engine dies with a bind error that looks like a config failure.
    // A second launch just asks the first instance to show its window.
    const QString instanceServer = QStringLiteral("PsiphonOverXray-single-instance");
    {
        QLocalSocket probe;
        probe.connectToServer(instanceServer);
        if (probe.waitForConnected(200)) {
            probe.write("show\n");
            probe.waitForBytesWritten(200);
            return 0;
        }
    }
    QLocalServer instanceListener;
    if (!instanceListener.listen(instanceServer)) {
        QLocalServer::removeServer(instanceServer); // stale socket from a crashed instance
        instanceListener.listen(instanceServer);
    }

    // Single QML controller: owns all logic and the QML-facing API.
    AppController controller;
    QObject::connect(&instanceListener, &QLocalServer::newConnection, &app, [&]() {
        if (QLocalSocket *sock = instanceListener.nextPendingConnection()) {
            sock->readAll();
            controller.dockReopen(); // show/raise the existing window
            sock->disconnectFromServer();
            sock->deleteLater();
        }
    });

    // No QT_QUICK_CONTROLS_STYLE override: Qt picks the OS default style
    // (macOS Style on macOS, Windows Style on Windows, Fusion on Linux...).
    // Trade-off: native styles ignore some QML background/contentItem
    // customization (e.g. PButton colors on macOS), in exchange for native
    // control behaviour (pressed/disabled states, scroll bars, menus).

    QQmlApplicationEngine engine;
    controller.setQmlEngine(&engine); // lets applyLanguage() retranslate QML strings
    // Deployed bundle: QML modules live in Contents/Resources/qml (macdeployqt).
    // Dev builds: fall back to the Qt installation's qml import path.
    engine.addImportPath(QCoreApplication::applicationDirPath() + QStringLiteral("/../Resources/qml"));
    engine.addImportPath(QLibraryInfo::path(QLibraryInfo::Qml2ImportsPath));
    // No context property: the controller is passed as an initial
    // property of the root window (main.qml declares it and forwards it
    // explicitly), keeping every QML file Bound-clean with no lint
    // suppression.
    QQmlComponent component(&engine, QUrl(QStringLiteral("qrc:/qml/main.qml")));
    if (component.status() != QQmlComponent::Ready) {
        // Local imports can still make the component load asynchronously;
        // createWithInitialProperties requires Ready, so wait for the
        // status change (QQmlApplicationEngine::load handles this itself).
        QEventLoop loop;
        QObject::connect(&component, &QQmlComponent::statusChanged, &loop,
                         [&](QQmlComponent::Status status) {
                             if (status == QQmlComponent::Ready
                                 || status == QQmlComponent::Error)
                                 loop.quit();
                         });
        loop.exec();
    }
    if (component.status() != QQmlComponent::Ready)
        return -1;
    QObject *rootObj = component.createWithInitialProperties(
        {{QStringLiteral("appController"), QVariant::fromValue(&controller)}},
        engine.rootContext());
    if (!rootObj)
        return -1;

    auto *window = qobject_cast<QQuickWindow *>(rootObj);
    controller.setQmlWindow(window);
    const bool maximized = controller.restoreWindowState(window); // saved size/position/maximized state
    if (window) {
        if (maximized)
            window->setVisibility(QWindow::Maximized);
        else
            window->show();
    }

    return app.exec();
}
