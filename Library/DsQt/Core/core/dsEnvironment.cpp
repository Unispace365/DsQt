#include "core/dsEnvironment.h"
#include "model/dsResource.h"
#include "settings/dsSettings.h"

#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <QRegularExpressionMatch>
#include <QStandardPaths>
#include <qapplicationstatic.h>
#include <mutex>

Q_LOGGING_CATEGORY(lgEnv, "core.environment");
Q_LOGGING_CATEGORY(lgEnvVerbose, "core.environment.verbose");

// Eagerly initialize DsEnvironment on the main thread right after
// QCoreApplication is created, before any worker thread can win the
// std::call_once race in initialize() and end up calling Settings::add()
// on the wrong thread.
static void initDsEnvironment() {
    dsqt::DsEnvironment::initialize();
}
Q_COREAPP_STARTUP_FUNCTION(initDsEnvironment)

namespace dsqt {

using namespace Qt::Literals::StringLiterals;

QString            DsEnvironment::sDocuments           = "%DOCUMENTS%";
QString            DsEnvironment::sDocumentsDownstream = "%LOCAL%";
QString            DsEnvironment::sProjectPath         = "%PP%";
QString            DsEnvironment::sAppRootFolder       = "";
QString            DsEnvironment::sConfigFolder        = "%CFG_FOLDER%";
QString            DsEnvironment::sSharedFolder        = "%SHARED%";
QString            DsEnvironment::sResourceFolder      = "%RES%";
QRegularExpression DsEnvironment::sEnvRe               = QRegularExpression(R"((.*?)(\%ENV\%)\((.*?)\)(.*))");


std::string DsEnvironment::expand(const std::string& path) {
    return expandq(QString::fromStdString(path)).toStdString();
}

QString DsEnvironment::expandq(QString path) {
    auto match = sEnvRe.match(path);
    while (match.hasCaptured(2)) {
        auto variable = match.captured(3).trimmed();
        auto value    = qEnvironmentVariable(variable.toLocal8Bit());
        if (sEnvRe.match(value).hasCaptured(2)) value.clear();

        path  = match.captured(1) + value + match.captured(4);
        match = sEnvRe.match(path);
    }

    path.replace("%APP%", sAppRootFolder);
    path.replace("%LOCAL%", sDocumentsDownstream);
    path.replace("%DOCUMENTS%", sDocuments);
    path.replace("%SHARED%", sSharedFolder);

    path.replace("%PP%", sProjectPath);
    path.replace("%CFG_FOLDER%", sConfigFolder);
    path.replace("%RES%", sResourceFolder);

    return path.contains('%') ? path : QDir::cleanPath(path);
}

QStringList DsEnvironment::expandq(const QStringList& paths) {
    QStringList result;

    for (const QString& raw : paths) {
        const QString expanded = expandq(raw);

        // Drop paths where a variable was not resolved (token still present)
        if (expanded.contains('%')) continue;

        if (!result.contains(expanded)) result.append(expanded);
    }

    return result;
}

std::string DsEnvironment::contract(const std::string& path) {
    return contract(QString::fromStdString(path)).toStdString();
}

QList<DsEnvironment::PathVariable> DsEnvironment::pathVariables() {
    const QList<PathVariable> all{
        {u"%LOCAL%"_s, sDocumentsDownstream}, {u"%DOCUMENTS%"_s, sDocuments},
        {u"%APP%"_s, sAppRootFolder},         {u"%SHARED%"_s, sSharedFolder},
        {u"%CFG_FOLDER%"_s, sConfigFolder},   {u"%RES%"_s, sResourceFolder},
    };
    QList<PathVariable> known;
    for (const PathVariable& variable : all) {
        // Before initialize() the folders still hold their own placeholders.
        if (!variable.second.isEmpty() && !variable.second.contains(u'%'))
            known.append(variable);
    }
    return known;
}

QString DsEnvironment::contractPath(const QString& path) {
    return contractPath(path, pathVariables());
}

QString DsEnvironment::contractPath(const QString& path, const QList<PathVariable>& variables) {
#ifdef Q_OS_WIN
    constexpr Qt::CaseSensitivity cs = Qt::CaseInsensitive;
#else
    constexpr Qt::CaseSensitivity cs = Qt::CaseSensitive;
#endif
    const QString normalized    = QDir::fromNativeSeparators(path.trimmed());
    const bool    trailingSlash = normalized.size() > 1 && normalized.endsWith(u'/');
    const QString p             = QDir::cleanPath(normalized);

    // The deepest root folder that contains p, matched on a folder boundary.
    QString bestVariable;
    qsizetype bestLength = -1;
    for (const auto& [variable, folder] : variables) {
        const QString root = QDir::cleanPath(QDir::fromNativeSeparators(folder));
        if (root.isEmpty() || root.contains(u'%') || root.size() <= bestLength)
            continue;
        const bool inside = p.compare(root, cs) == 0
                            || (p.startsWith(root, cs)
                                && (root.endsWith(u'/') || p.at(root.size()) == u'/'));
        if (inside) {
            bestVariable = variable;
            bestLength   = root.size();
        }
    }

    QString result = p;
    if (bestLength >= 0) {
        QString rest = p.mid(bestLength);
        if (!rest.isEmpty() && !rest.startsWith(u'/'))
            rest.prepend(u'/'); // the root itself ended in a slash, e.g. "C:/"
        result = bestVariable + rest;
    }
    if (trailingSlash && !result.endsWith(u'/'))
        result += u'/';
    return result;
}

QString DsEnvironment::contract(QString path) {
    QString p = path;
    //        // This can result in double path separators, so flatten
    p.replace(sAppRootFolder, "%APP%");
    p.replace(sProjectPath, "%PP%");
    p.replace(sDocumentsDownstream, "%LOCAL%");
    p.replace(sConfigFolder, "%CFG_FOLDER%");
    p.replace(sDocuments, "%DOCUMENTS%");
    p.replace(sSharedFolder, "%SHARED%");

    p = QDir::cleanPath(p);
    return p;
}

// The settings search paths, lowest priority first (see settingsLocations()).
#ifdef Q_OS_IOS
static const QString sAppSettingsPattern = QStringLiteral(":/settings");
#else
static const QString sAppSettingsPattern = QStringLiteral("%APP%/settings");
#endif
static const QString sAppConfigSettingsPattern   = sAppSettingsPattern + QStringLiteral("/%CFG_FOLDER%");
static const QString sLocalSettingsPattern       = QStringLiteral("%LOCAL%/settings/%PP%");
static const QString sLocalConfigSettingsPattern = QStringLiteral("%LOCAL%/settings/%PP%/%CFG_FOLDER%");

QList<DsEnvironment::SettingsLocation> DsEnvironment::settingsLocations() {
    QList<SettingsLocation> locations{
        {u"Application"_s, sAppSettingsPattern, {}},
        {u"Application Platform"_s, sAppConfigSettingsPattern, {}},
        {u"Local"_s, sLocalSettingsPattern, {}},
        {u"Local Platform"_s, sLocalConfigSettingsPattern, {}},
    };
    for (SettingsLocation& location : locations) {
        const QString folder = expandq(location.pattern);
        if (!folder.contains(u'%'))
            location.folder = folder;
    }
    return locations;
}

bool DsEnvironment::loadEngineSettings() {
    qCInfo(lgEnv) << "\nLoad Settings >>>>>>>>>>>>>>>>>>>>>>>>";

    const QString baseSettings = sAppSettingsPattern;

    // Set the search path BEFORE loading any settings.
    Settings::instance().setSearchPaths({baseSettings});


#ifdef Q_OS_IOS
    // At this point the settings search path is %APP%/settings.
    Settings::add("app_settings");

    auto* appSettings =
        Settings::instance().settingsFile("app_settings");

    if (!appSettings) {
        qCCritical(lgEnv) << "Cannot load app_settings.toml";
        return false;
    }

    const QString appName =
        appSettings->getOr<QString>("app.name", "").trimmed();

    if (appName.isEmpty()
        || appName == "."
        || appName == ".."
        || appName.contains('/')
        || appName.contains('\\')) {
        qCCritical(lgEnv) << "Invalid application directory name:" << appName;
        return false;
    }

    const QString appData = QStandardPaths::writableLocation(
        QStandardPaths::AppDataLocation);

    if (appData.isEmpty()) {
        qCCritical(lgEnv) << "Cannot determine application data directory";
        return false;
    }

    //sDocumentsDownstream = QDir(appData).filePath(appName);
    qCInfo(lgEnv) << "AppDataLocation:" << appData;
    sDocumentsDownstream = QDir::cleanPath(appData);
    sSharedFolder = sDocumentsDownstream;

    if (!QDir().mkpath(sDocumentsDownstream)) {
        qCCritical(lgEnv)
            << "Cannot create application directory:"
            << sDocumentsDownstream;
        return false;
    }

    qCInfo(lgEnv) << "%LOCAL%:" << sDocumentsDownstream;
#endif

    // Make sure the default settings path is used to find the settings.
    //Settings::instance().setSearchPaths({baseSettings});

    // Make sure the engine settings are loaded.
    qCInfo(lgEnv) << "loading main engine.toml";
    Settings::add("engine");

    // Setup the project path (%PP%).
    const auto projectPath = Settings::find<QString>("engine", "engine.project_path");
    if (!projectPath.isEmpty()) {
        sProjectPath = projectPath;
        qCDebug(lgEnv) << "Project Path:" << sProjectPath;

        // Append to search paths.
        Settings::instance().setSearchPaths({baseSettings, sLocalSettingsPattern});
    }

    // Setup config folder path (%CFG_FOLDER%).
    Settings::add("configuration");

    const auto cfgFolder = Settings::find<QString>("configuration", "config_folder");
    if (!cfgFolder.isEmpty()) {
        sConfigFolder = cfgFolder;
        qCDebug(lgEnv) << "Config Folder:" << sConfigFolder;

        // Append to search paths.
        Settings::instance().setSearchPaths({baseSettings, sAppConfigSettingsPattern,
                                             sLocalSettingsPattern, sLocalConfigSettingsPattern});
    }

    sResourceFolder = Settings::find<QString>("engine", "engine.resource.location");
    if (!sResourceFolder.isEmpty()) {
        if (sResourceFolder.contains("%USERPROFILE%")) {
#ifndef _WIN32
            sResourceFolder.replace("%USERPROFILE%", QDir::homePath());
            qCInfo(lgEnv)
                << "Non-windows workaround: Converting \"%USERPROFILE%\" to \"~\" in resources_location...";
#endif
        }
        sResourceFolder = expandq(sResourceFolder);
        sResourceFolder = QUrl::fromLocalFile(sResourceFolder).toString();

        const auto resourceDb = Settings::find<QString>("engine", "engine.resource.resource_db");
        DsResource::Id::setupPaths(sResourceFolder, QDir::fromNativeSeparators(resourceDb),
                                   QDir::fromNativeSeparators(projectPath));
    }

    #ifndef Q_OS_IOS
    qCInfo(lgEnv) << "loading main app_settings.toml";
    Settings::add("app_settings");
    #endif

    auto *engineSettings = Settings::instance().settingsFile("engine");
    if (engineSettings) {
        const QVariantMap extras = engineSettings->getObj("engine.extra");
        for (auto it = extras.cbegin(); it != extras.cend(); ++it) {
            auto *settingsFile = Settings::instance().settingsFile(it.key());
            if (!settingsFile) {
                qCDebug(lgEnv) << "Ignoring engine.extra entry for unknown settings file" << it.key();
                continue;
            }

            const QStringList extraFiles = it.value().toStringList();
            qCInfo(lgEnv) << "loading extra settings files for" << it.key() << extraFiles;
            settingsFile->setExtraFiles(extraFiles);
        }

        // Bind after all layers have loaded. bind() reuses the connection on repeated
        // initialization and also applies file reloads and runtime overrides.
        engineSettings->bind<QStringList>("engine.logging.rules", engineSettings,
            [](const QStringList &rules) {
                QLoggingCategory::setFilterRules(rules.join(QLatin1Char('\n')));
            });
    }

    qCInfo(lgEnv) << ">>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>\n";

    return true;
}

SettingsFile* DsEnvironment::engineSettings() {
    if (!Settings::instance().hasSettingsFile("engine")) loadEngineSettings();
    return Settings::instance().settingsFile("engine");
}

SettingsFile* DsEnvironment::appSettings() {
    if (!Settings::instance().hasSettingsFile("app_settings")) loadEngineSettings();
    return Settings::instance().settingsFile("app_settings");
}

SettingsFile* DsEnvironment::loadSettings(const QString& settingsName, const QString& filename,
                                          const bool lookForOverrides, const bool forceOverrides) {
    Settings::add(settingsName, filename);
    return Settings::instance().settingsFile(settingsName);
}

void DsEnvironment::initialize() {
    static std::once_flag initFlag;
    std::call_once(initFlag, []() {

#ifdef Q_OS_IOS
    sDocuments = QStandardPaths::writableLocation(
        QStandardPaths::DocumentsLocation);

    const QString appData = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);

    if (appData.isEmpty())
        qFatal("Cannot determine application data directory");

    // %LOCAL%: writable, persistent sandbox storage.
    //sDocumentsDownstream =
    //    QDir(appData).filePath("downstream");
    sDocumentsDownstream = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);

    // Must match the directory used by your Bridge cloner.
    //sDocumentsDownstream = QDir(appData).filePath("WindowActivation");
    //sSharedFolder = sDocumentsDownstream;

    // iOS has no desktop-style shared Downstream directory.
    sSharedFolder = sDocumentsDownstream;

    // %APP%: bundled settings and data.
    sAppRootFolder = QCoreApplication::applicationDirPath();

    if (!QDir().mkpath(sDocumentsDownstream))
        qFatal("Cannot create Downstream data directory");
#else
    // %DOCUMENTS% always names the OS Documents folder, including redirection.
    sDocuments = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);

    // writableLocation() returns an empty string when the OS cannot say where
    // Documents is. Never let that become a path relative to the working
    // directory: fall back to <home>/Documents (homePath() is always absolute).
    if (sDocuments.isEmpty()) {
        sDocuments = QDir::homePath() + QStringLiteral("/Documents");
        qCWarning(lgEnv).noquote() << "%DOCUMENTS%: the OS reports no Documents folder; using" << sDocuments;
    }
    sDocuments = QDir::cleanPath(sDocuments);

    // %LOCAL% is shared by applications running as this user. On Windows this
    // is AppData/Local/Downstream, without an application-specific suffix.
    const QString dataRoot = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    if (dataRoot.isEmpty() || !QDir::isAbsolutePath(dataRoot))
        qFatal("Cannot determine an absolute shared user data directory");
    sDocumentsDownstream = QDir::cleanPath(QDir(dataRoot).filePath("Downstream"));
    if (!QDir().mkpath(sDocumentsDownstream))
        qCWarning(lgEnv).noquote() << "Cannot create %LOCAL% data directory:" << sDocumentsDownstream;
    qCInfo(lgEnv).noquote() << "%LOCAL%:" << sDocumentsDownstream;

    // Detect both previous roots without moving, merging, or deleting user data.
    const QStringList previousRoots{
        QDir::cleanPath(QDir(sDocuments).filePath("downstream")),
        QDir::cleanPath(QDir::homePath() + QStringLiteral("/Documents/downstream"))
    };
#ifdef Q_OS_WIN
    constexpr Qt::CaseSensitivity pathCase = Qt::CaseInsensitive;
#else
    constexpr Qt::CaseSensitivity pathCase = Qt::CaseSensitive;
#endif
    QStringList checkedRoots{sDocumentsDownstream};
    for (const QString& previousRoot : previousRoots) {
        if (checkedRoots.contains(previousRoot, pathCase))
            continue;
        checkedRoots.append(previousRoot);
        if (QFileInfo(previousRoot).isDir()
            && !QDir(previousRoot).isEmpty(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot)) {
            qCWarning(lgEnv).noquote()
                << "Previous Downstream data exists at" << previousRoot << "; %LOCAL% now uses"
                << sDocumentsDownstream
                << ". Stop DsQt and BridgeSync, back up the old folder, copy the required data to the new folder,"
                   " and update any absolute paths before restarting. No files have been moved.";
        }
    }
#endif


        // programData/Downstream ifAvailable
        const QStringList dataPaths = QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation);
        {
            QDir sharedPath;
            for (const auto& path : dataPaths) {
                if (path.contains("ProgramData")) {
                    sharedPath = path;
                    break;
                }
            }
            if (!sharedPath.exists()) {
                sharedPath = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
            }
            sSharedFolder = QDir::cleanPath(sharedPath.filePath("Downstream"));
        }

        // app folder
        QDir currentDir = qApp->applicationDirPath();
        do {
            // auto f = p.append(sub);
            static const QStringList subfolders = {"data", "settings"};
            for (const QString& subfolder : subfolders) {
                QFileInfo subInfo(currentDir.filePath(subfolder));
                if (subInfo.exists() && subInfo.isDir()) {
                    sAppRootFolder = currentDir.absolutePath();
                    break;
                }
            }
        } while (sAppRootFolder.isEmpty() && currentDir.cdUp());

        // // Open these settings files if available. This will kick off the calls to update().
        // Settings::add("configuration");
        // Settings::add("engine");

        // // Connect to Settings to listen for changes.
        // auto app = QCoreApplication::instance();
        // QObject::connect(&Settings::instance(), &Settings::instancesChanged, app, &DsEnvironment::update);
        // QObject::connect(&Settings::instance(), &Settings::searchPathsChanged, app, &DsEnvironment::update);

        // update();
    });
}

void DsEnvironment::update() {
    // auto pp         = Settings::find<QString>("engine", "engine.project_path", "%PP%");
    // sProjectPath    = Settings::find<QString>("engine", "engine.project_path", "%PP%");
    // auto cf         = Settings::find<QString>("configuration", "config_folder", "%CFG_FOLDER%");
    // sConfigFolder   = Settings::find<QString>("configuration", "config_folder", "%CFG_FOLDER%");
    // auto rf         = expandq(Settings::find<QString>("engine", "engine.resource.location", ""));
    // sResourceFolder = expandq(Settings::find<QString>("engine", "engine.resource.location", ""));

    // // Expand environment variables based on available settings.
    // QStringList paths;
    // paths.append("%APP%/settings");
    // paths.append("%APP%/settings/%CFG_FOLDER%");
    // paths.append("%LOCAL%/settings/%PP%");
    // paths.append("%LOCAL%/settings/%PP%/%CFG_FOLDER%");

    // QStringList expanded = DsEnvironment::expandq(paths);
    // Settings::instance().setSearchPaths(expanded);
}

QString DsEnvironment::getDownstreamDocumentsFolder() {
    return sDocumentsDownstream;
}

} // namespace dsqt
