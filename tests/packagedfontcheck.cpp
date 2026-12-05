#include "packagedfontcheck.h"
#include "appconfig.h"
#include "maincontroller.h"
#include "mainwindow.h"
#include "theme.h"

#include <QApplication>
#include <QDebug>
#include <QDir>
#include <QGlyphRun>
#include <QRawFont>
#include <QSettings>
#include <QTemporaryDir>
#include <QTextLayout>

#ifdef SMARTWH_CHECK_DIRECTWRITE
#include <QtGui/private/qrawfont_p.h>

#include <bitset>
#endif

// Compare actual glyph outlines so that synthetic bold and system fallbacks also fail.
static bool usesFace(const QFont &font, const QString &face, const QString &widgetName)
{
    const QRawFont expected(QStringLiteral(":/assets/%1.ttf").arg(face), 16);
    const QByteArray outlines = expected.fontTable("glyf");
    QTextLayout sample(QStringLiteral("Съёмка склада №42 ABC"), font);
    sample.beginLayout();
    sample.createLine();
    sample.endLayout();
    const auto runs = sample.glyphRuns();
    if (outlines.isEmpty() || runs.isEmpty())
        return false;
    for (const QGlyphRun &run : runs) {
#ifdef SMARTWH_CHECK_DIRECTWRITE
        const auto *engine = QRawFontPrivate::get(run.rawFont())->fontEngine;
        if (!engine || engine->type() != QFontEngine::DirectWrite) {
            qCritical() << widgetName << "expected DirectWrite for" << face;
            return false;
        }
#endif
        if (run.rawFont().fontTable("glyf") != outlines || run.glyphIndexes().contains(0)) {
            qCritical() << widgetName << "expected" << face << "got"
                        << run.rawFont().familyName() << run.rawFont().styleName();
            return false;
        }
    }
    return true;
}

#ifdef SMARTWH_CHECK_DIRECTWRITE
static bool hasSmoothTextEdges(QWidget &window, QWidget &label)
{
    // Sample a real text-only label on its opaque, uniform banner. Do not rescale the grab.
    const QRect bounds(label.mapTo(&window, QPoint()), label.size());
    const QImage pixels = window.grab(bounds).toImage().convertToFormat(QImage::Format_RGB32);
    std::bitset<256> levels;
    for (int y = 0; y < pixels.height(); ++y) {
        const auto *row = reinterpret_cast<const QRgb *>(pixels.constScanLine(y));
        for (int x = 0; x < pixels.width(); ++x)
            levels.set(qRed(row[x]));
    }
    // The asymmetric masks in the previous Windows build yielded only 7-9 levels.
    if (levels.count() < 16) {
        qCritical() << label.objectName() << "coarse text edges, channel levels:" << levels.count();
        return false;
    }
    return true;
}
#endif

int checkPackagedFonts()
{
    QTemporaryDir settings;
    if (!settings.isValid())
        return 1;
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settings.path());

    AppConfig config;
    MainWindow window;
    MainController controller(&config, &window);
    window.show();
    const QString screenshotDir = qEnvironmentVariable("SMARTWH_FONT_SCREENSHOT_DIR");
    const struct { const char *widget; const char *face; } samples[] = {
        {"ProductsTable", "Onest-Regular"}, {"viewJournalButton", "Onest-SemiBold"},
        {"StatusTitle", "Onest-Bold"}, {"greetingLabel", "Onest-ExtraBold"},
        {"productsValue", "IBMPlexMono-SemiBold"}
    };

    for (const auto mode : {Theme::Mode::Light, Theme::Mode::Dark}) {
        Theme::instance().setMode(mode);
        QApplication::processEvents();
        for (const auto &sample : samples) {
            const QString name = QString::fromLatin1(sample.widget);
            auto *widget = window.findChild<QWidget *>(name);
            if (!widget) {
                qCritical() << "Missing font sample" << name;
                return 1;
            }
            widget->ensurePolished();
            if (!usesFace(widget->font(), QString::fromLatin1(sample.face), name))
                return 1;
#ifdef SMARTWH_CHECK_DIRECTWRITE
            if (name == QStringLiteral("StatusTitle") && !hasSmoothTextEdges(window, *widget))
                return 1;
#endif
        }
        if (!usesFace(Theme::monoFont(), QStringLiteral("IBMPlexMono-Regular"), QStringLiteral("journal")))
            return 1;
        if (!screenshotDir.isEmpty()) {
            const QString fileName = mode == Theme::Mode::Light ? QStringLiteral("light.png") : QStringLiteral("dark.png");
            if (!window.grab().save(QDir(screenshotDir).filePath(fileName)))
                return 1;
        }
    }
    return 0;
}
