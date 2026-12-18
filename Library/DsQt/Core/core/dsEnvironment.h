#ifndef DSENVIRONMENT_H
#define DSENVIRONMENT_H

#include <QDebug>
#include <qloggingcategory.h>
#include <string>
#include <utility>
#include <QList>
#include <QString>

Q_DECLARE_LOGGING_CATEGORY(lgEnv)
Q_DECLARE_LOGGING_CATEGORY(lgEnvVerbose)
namespace dsqt {

/**
 * @brief Forward declaration of settings classes.
 */
class Settings;
class SettingsFile;

/**
 * @brief The DsEnvironment class provides access to environment data, such as file paths.
 *
 * This class offers static methods to handle path expansion, contraction, and retrieval of
 * various application and system folders. It is non-instantiable.
 */
class DsEnvironment {
  public:
    DsEnvironment()                     = delete;
    DsEnvironment(const DsEnvironment&) = delete;

    /**
     * @brief Expands the given path by replacing environment variables with their actual values.
     *
     * Supported variables:
     * - %APP% -- expanded to the application folder
     * - %LOCAL% -- expanded to the shared user data folder (AppData/Local/Downstream on Windows)
     * - %PP% -- expands to the project path, e.g., "%LOCAL%/cache/%PP%/images/"
     * - %CFG_FOLDER% -- expands to the configuration folder, if it exists
     * - %DOCUMENTS% -- expands to the current user documents folder
     *
     * @param path The path string to expand.
     * @return The expanded path as a std::string.
     */
    static std::string expand(const std::string& path);

    /**
     * @brief Expands the given path by replacing environment variables with their actual values (QString version).
     *
     * Supported variables:
     * - %APP% -- expanded to the application folder
     * - %LOCAL% -- expanded to the shared user data folder (AppData/Local/Downstream on Windows)
     * - %PP% -- expands to the project path, e.g., "%LOCAL%/cache/%PP%/images/"
     * - %CFG_FOLDER% -- expands to the configuration folder, if it exists
     * - %DOCUMENTS% -- expands to the current user documents folder
     *
     * @param path The path QString to expand.
     * @return The expanded path as a QString.
     */
    static QString expandq(QString path);

    static QStringList expandq(const QStringList &paths);

    /**
     * @brief Contracts the given path by inserting applicable environment variables where possible.
     *
     * See expand() for the list of supported variables.
     *
     * @param path The path string to contract.
     * @return The contracted path as a std::string.
     */
    static std::string contract(const std::string& path);

    /**
     * @brief Contracts the given path by inserting applicable environment variables where possible (QString version).
     *
     * See expand() for the list of supported variables.
     *
     * @param path The path QString to contract.
     * @return The contracted path as a QString.
     */
    static QString contract(QString path);

    /// A path variable and the folder it stands for, e.g. {"%LOCAL%", "C:/Users/me/AppData/Local/Downstream"}.
    using PathVariable = std::pair<QString, QString>;

    /**
     * @brief The variables that name a root folder, with their current folders:
     * %APP%, %LOCAL%, %DOCUMENTS%, %SHARED%, %CFG_FOLDER% and %RES%.
     *
     * Variables whose folder is not known (yet) are left out. %PP% is not a root
     * folder but a name used inside paths, so it is never included.
     */
    static QList<PathVariable> pathVariables();

    /**
     * @brief Rewrites an absolute path to start with the variable of the deepest
     * root folder that contains it.
     *
     * "C:/Users/me/AppData/Local/Downstream/cache" becomes "%LOCAL%/cache".
     * Unlike contract(), only the start of the path
     * is ever replaced, and only on a folder boundary ("Documents2" does not match
     * "Documents"); either slash is accepted, case is ignored on Windows, and the
     * result uses forward slashes. A trailing slash is kept. A path outside every
     * root comes back cleaned but otherwise unchanged.
     *
     * @param path An absolute path, e.g. from a file dialog.
     * @return The path with a variable prefix where possible.
     */
    static QString contractPath(const QString& path);

    /// contractPath() against an explicit list of variables (for tests and tools).
    static QString contractPath(const QString& path, const QList<PathVariable>& variables);

    /**
     * @brief Retrieves the path to a specified app folder, optionally appending a file name.
     *
     * Currently, only "SETTINGS" is valid for folderName. The function searches up the application path
     * to locate the folder, making it suitable for both development and production environments.
     * If fileName is provided, it is appended if the folder exists.
     *
     * @param folderName The name of the application folder to find (e.g., "SETTINGS").
     * @param fileName Optional file name to append to the folder path.
     * @param verify If true, verifies that the folder or file exists; otherwise returns an empty string if not found.
     * @return The path to the application folder (with optional file appended), or empty if not found and verify is
     * true.
     */
    static QString getAppFolder(const QString& folderName, const QString& fileName = {}, bool verify = false);

    /**
     * @brief Retrieves the path to a local settings file or folder.
     *
     * If fileName is empty, returns the local settings folder path.
     *
     * @param fileName The name of the settings file (optional).
     * @return The path to the local settings file or folder.
     */
    static QString getLocalSettingsPath(const QString& fileName = {});

    /**
     * @brief Loads settings from a file, first attempting the app path, then the local path.
     *
     * Note: Loading settings directly from a DsSettings object does not follow the fallback path.
     *
     * @param settingsName The name of the settings to load.
     * @param fileName The file name to load from.
     * @param lookForOverrides If true, looks for override files.
     * @return A pointer to the loaded SettingsFile, or nullptr on failure.
     */
    static SettingsFile* loadSettings(const QString& settingsName, const QString& fileName,
                                      bool lookForOverrides = true,bool forceOverrides = false);

    /**
     * @brief Loads the engine settings.
     *
     * @return True if settings were loaded successfully, false otherwise.
     */
    static bool loadEngineSettings();

    /// A folder that loadEngineSettings() adds to the settings search paths.
    struct SettingsLocation {
        QString name;    ///< "Application", "Application Platform", "Local" or "Local Platform"
        QString pattern; ///< as configured, e.g. "%LOCAL%/settings/%PP%/%CFG_FOLDER%"
        QString folder;  ///< `pattern` expanded; empty while one of its variables is not set
    };

    /**
     * @brief The folders settings files are read from, lowest priority first.
     *
     * - Application: %APP%/settings, the files installed with the application.
     * - Application Platform: %APP%/settings/%CFG_FOLDER%, the installed files for the
     *   configuration named by configuration.toml's config_folder.
     * - Local: %LOCAL%/settings/%PP%, this machine's files for the project
     *   (engine.project_path), outside the installation.
     * - Local Platform: %LOCAL%/settings/%PP%/%CFG_FOLDER%, this machine's files for
     *   the configuration.
     *
     * A file in a later folder overrides the same keys of the files before it.
     * A folder is only searched once its variables are known (see Settings::searchPaths()).
     */
    static QList<SettingsLocation> settingsLocations();

    /**
     * @brief Checks if settings files exist at the appropriate paths.
     *
     * @note This method is not implemented.
     *
     * @param fileName The settings file name to check.
     * @return True if settings exist, false otherwise.
     */
    static bool hasSettings(const QString& fileName);

    // /**
    //  * @brief Saves settings to a local file path.
    //  *
    //  * @note This method is not implemented.
    //  *
    //  * @param fileName The file name to save to.
    //  * @param setting The DsSettings object to save.
    //  */
    // static void saveSettings(const QString& fileName, dsqt::DsSettings& setting);

    /**
     * @brief Overrides the expansion behavior for config directory files.
     *
     * @param doOverride True to enable override, false otherwise.
     */
    static void setConfigDirFileExpandOverride(bool doOverride);

    /**
     * @brief Initializes the environment.
     */
    static void initialize();

    /**
     * @brief Retrieves the engine settings.
     *
     * @return A pointer to the engine SettingsFile.
     */
    static SettingsFile* engineSettings();

    /**
     * @brief Retrieves the application settings.
     *
     * @return A pointer to the engine SettingsFile.
     */
    static SettingsFile* appSettings();

    /**
     * @brief Retrieves the %LOCAL% data folder (legacy method name).
     *
     * @return The shared user data folder, or the application's sandbox data folder on iOS.
     */
    static QString getDownstreamDocumentsFolder();

  private:
    static void update();

    static QString            sDocuments;
    static QString            sDocumentsDownstream;
    static QString            sAppRootFolder;
    static QString            sProjectPath;
    static QString            sConfigFolder;
    static QString            sSharedFolder;
    static QString            sResourceFolder;
    static QRegularExpression sEnvRe;
};

} // namespace dsqt

using DsEnv = dsqt::DsEnvironment;

#endif // DSENVIRONMENT_H
