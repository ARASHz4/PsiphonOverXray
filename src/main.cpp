#include <QApplication>

#include "mainwindow.h"

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("PsiphonOverXray"));
    app.setOrganizationName(QStringLiteral("Local"));

    MainWindow window;
    window.show();
    return app.exec();
}
