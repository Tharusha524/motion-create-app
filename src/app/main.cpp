#include "core/Version.h"
#include "core/project/ProjectManager.h"
#include "core/settings/AppSettings.h"
#include "core/util/Logging.h"
#include "ui/MainWindow.h"
#include "ui/theme/ThemeManager.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QDir>
#include <QStandardPaths>
#include <QTimer>

int main(int argc, char* argv[])
{
    QApplication::setOrganizationName(cf::app::organization());
    QApplication::setApplicationName(cf::app::name());
    QApplication::setApplicationVersion(cf::app::version());
    QApplication app(argc, argv);

    const QString logDir =
        QDir(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)).filePath(QStringLiteral("logs"));
    const QString logFile = cf::logging::installFileLogger(logDir);
    qCInfo(lcUi) << cf::app::name() << cf::app::version() << "starting; Qt" << qVersion() << "; log:" << logFile;

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Offline-first 2D cartoon creation studio"));
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addPositionalArgument(QStringLiteral("project"), QStringLiteral("Project folder or project.json to open"));
    parser.process(app);

    auto settings = cf::AppSettings::createDefault();
    cf::ui::ThemeManager theme;
    theme.apply(settings->theme());

    cf::ProjectManager projects(*settings);
    cf::ui::MainWindow window(projects, *settings, theme);
    window.show();

    if (!parser.positionalArguments().isEmpty()) {
        const QString path = parser.positionalArguments().constFirst();
        QTimer::singleShot(0, &window, [&window, path] { window.openProjectInteractive(path); });
    }

    const int code = app.exec();
    qCInfo(lcUi) << "Exiting with code" << code;
    return code;
}
