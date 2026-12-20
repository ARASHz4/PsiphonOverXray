#include <QApplication>
#include <QLibraryInfo>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickWindow>

#include "Version.h"
#include "mainwindow.h"

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("PsiphonOverXray"));
    app.setOrganizationName(QStringLiteral("Local"));
    app.setApplicationVersion(QStringLiteral(APP_VERSION));

    // Logic controller (the former widget window stays hidden; QML is the UI).
    MainWindow controller;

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
    engine.rootContext()->setContextProperty(QStringLiteral("appController"), &controller);
    engine.load(QUrl(QStringLiteral("qrc:/qml/main.qml")));
    if (engine.rootObjects().isEmpty())
        return -1;

    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
    controller.setQmlWindow(window);
    if (window)
        window->show();

    return app.exec();
}
