#include "appconfig.h"
#include "maincontroller.h"
#include "mainwindow.h"
#include "theme.h"

#ifdef SMARTWH_FONT_CHECK
#include "packagedfontcheck.h"
#endif

#include <QApplication>
#include <QIcon>
#include <QLibraryInfo>
#include <QTranslator>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#include <shobjidl.h>

#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
static void selectWindowsDirectWrite()
{
    // Qt 6.8's native Windows font backend is DirectWrite. A legacy fontengine
    // or nodirectwrite option inherited from another Qt app takes precedence.
    auto platforms = qEnvironmentVariable("QT_QPA_PLATFORM", QStringLiteral("windows")).split(';');
    for (QString &platform : platforms) {
        auto options = platform.split(':');
        if (options.first().compare(QStringLiteral("windows"), Qt::CaseInsensitive) != 0)
            continue;
        options.removeIf([](const QString &option) {
            return option.startsWith(QStringLiteral("fontengine=")) || option == QStringLiteral("nodirectwrite");
        });
        options.append(QStringLiteral("fontengine=native"));
        platform = options.join(':');
    }
    qputenv("QT_QPA_PLATFORM", platforms.join(';').toUtf8());
}
#endif
#endif

int main(int argc, char *argv[])
{
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    QApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
    QApplication::setAttribute(Qt::AA_UseHighDpiPixmaps);
#endif
#ifdef Q_OS_WIN
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
    selectWindowsDirectWrite();
#endif
    // Matches the Start menu shortcut across upgrades and portable builds.
    if (FAILED(SetCurrentProcessExplicitAppUserModelID(L"1Stankin.SmartWarehouse.Desktop")))
        qWarning("Could not register the Windows application ID");
#endif
    QApplication app(argc, argv);
    QApplication::setOrganizationName(QStringLiteral("smartWH"));
    QApplication::setApplicationName(QStringLiteral("smartWH-desktop"));
    QApplication::setApplicationDisplayName(QStringLiteral("Smart Warehouse"));
    Theme::installStyle();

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
#ifdef Q_OS_WIN
    QApplication::setWindowIcon(QIcon(QStringLiteral(":/assets/smartwh.ico")));
#else
    QApplication::setWindowIcon(QIcon(QStringLiteral(":/assets/logo-dark.svg")));
#endif

#ifdef SMARTWH_FONT_CHECK
    if (app.arguments().contains(QStringLiteral("--check-fonts")))
        return checkPackagedFonts();
#endif

    AppConfig config;
    MainWindow window;
    MainController controller(&config, &window);

    window.show();
    controller.start();
    return app.exec();
}
