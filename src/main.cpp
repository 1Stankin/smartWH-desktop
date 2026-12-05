#include "appconfig.h"
#include "maincontroller.h"
#include "mainwindow.h"
#include "theme.h"

#include <QApplication>
#include <QStyleFactory>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QApplication::setOrganizationName(QStringLiteral("smartWH"));
    QApplication::setApplicationName(QStringLiteral("smartWH-desktop"));
    QApplication::setApplicationDisplayName(QStringLiteral("Smart Warehouse"));
    QApplication::setStyle(QStyleFactory::create(QStringLiteral("Fusion")));

    Theme::instance().apply();

    AppConfig config;
    MainWindow window;
    MainController controller(&config, &window);

    window.show();
    controller.start();
    return app.exec();
}
