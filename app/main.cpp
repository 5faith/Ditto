#include <QApplication>
#include <QDir>
#include <QFileInfo>
#include <QStringList>

#include <cstdlib>
#include <string>

#include "ditto/platform/platform.h"
#include "ditto/ui/application.h"

namespace {

std::string resolveResourceDir() {
    if (const char* env = std::getenv("DITTO_RESOURCE_DIR")) {
        if (*env && QFileInfo::exists(QString::fromUtf8(env))) {
            return env;
        }
    }
#ifdef DITTO_SOURCE_RESOURCES_DIR
    if (QFileInfo::exists(QString::fromUtf8(DITTO_SOURCE_RESOURCES_DIR))) {
        return DITTO_SOURCE_RESOURCES_DIR;
    }
#endif
    const QString appDir = QCoreApplication::applicationDirPath();
    const QStringList candidates = {
        appDir + "/share/ditto",
        appDir + "/../Resources/share/ditto",
        appDir + "/../share/ditto",
    };
    for (const QString& candidate : candidates) {
        if (QFileInfo::exists(candidate)) {
            return QDir(candidate).absolutePath().toStdString();
        }
    }
    return {};
}

} // namespace

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("RDitto"));
    app.setOrganizationName(QStringLiteral("RDitto"));
    app.setQuitOnLastWindowClosed(false);

    auto backend = ditto::platform::createPlatformBackend();
    ditto::ui::Application ditto(std::move(backend), resolveResourceDir());
    if (!ditto.initialize()) {
        return 1;
    }
    return app.exec();
}
