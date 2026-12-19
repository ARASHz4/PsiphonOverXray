#include <QApplication>

#include "Version.h"

#include "mainwindow.h"

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("PsiphonOverXray"));
    app.setOrganizationName(QStringLiteral("Local"));
    app.setApplicationVersion(QStringLiteral(APP_VERSION));

    MainWindow window;
    window.show();
    return app.exec();
}
