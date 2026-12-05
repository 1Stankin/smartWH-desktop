#include "appconfig.h"
#include "maincontroller.h"
#include "mainwindow.h"
#include "theme.h"

#include <QApplication>
#include <QIcon>
#include <QLibraryInfo>
#include <QTranslator>
#include <QStyleFactory>

int main(int argc, char *argv[])
{
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    QApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
    QApplication::setAttribute(Qt::AA_UseHighDpiPixmaps);
#endif
    QApplication app(argc, argv);
    QApplication::setOrganizationName(QStringLiteral("smartWH"));
    QApplication::setApplicationName(QStringLiteral("smartWH-desktop"));
    QApplication::setApplicationDisplayName(QStringLiteral("Smart Warehouse"));
    QApplication::setStyle(QStyleFactory::create(QStringLiteral("Fusion")));

    QTranslator qtTranslator;
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    const QString translationsPath = QLibraryInfo::path(QLibraryInfo::TranslationsPath);
#else
    const QString translationsPath = QLibraryInfo::location(QLibraryInfo::TranslationsPath);
#endif
    if (qtTranslator.load(QStringLiteral("qtbase_ru"), translationsPath))
        app.installTranslator(&qtTranslator);

    Theme::installFonts();
    Theme::instance().apply();
    QApplication::setWindowIcon(Theme::instance().logoIcon());

    AppConfig config;
    MainWindow window;
    MainController controller(&config, &window);

    window.show();
    controller.start();
    return app.exec();
}
