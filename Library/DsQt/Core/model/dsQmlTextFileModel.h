#ifndef DSQMLTEXTFILEMODEL_H
#define DSQMLTEXTFILEMODEL_H

#include <QAbstractListModel>
#include <QList>
#include <QQmlEngine>
#include <QStringList>
#include <QTimer>

namespace dsqt::model {

/**
 * @class DsQmlTextFileModel
 * @brief A QML list model that tails a text file, such as a log file, one row per line.
 *
 * The model keeps the last @ref maximumLineCount lines of the file and polls it for new lines.
 * The initial read happens on a worker thread, so a large file does not block the UI; while it
 * runs, @ref loading is true.
 *
 * Every line is given a level (debug, info, warning or error). The level is read from the line
 * header of the formats DsQt deals with: DsQt's own log, BridgeSync (spdlog) and DsAppHost
 * (log4net). A line without a recognised header, such as the second line of a multi-line
 * message, takes the level of the line above it.
 *
 * Rows can be filtered by level (@ref levels) and, optionally, to the lines containing
 * @ref searchText (@ref matchesOnly). Lines are identified by a @c lineId that does not change
 * while the line is held, so a view can keep a selection while the filter changes or old lines
 * are dropped.
 */
class DsQmlTextFileModel : public QAbstractListModel {
    Q_OBJECT
    QML_NAMED_ELEMENT(DsTextFileModel)
    Q_PROPERTY(QString file READ file WRITE setFile NOTIFY fileChanged)
    Q_PROPERTY(
        qsizetype maximumLineCount READ maximumLineCount WRITE setMaximumLineCount NOTIFY maximumLineCountChanged)
    Q_PROPERTY(int levels READ levels WRITE setLevels NOTIFY levelsChanged)
    Q_PROPERTY(QString searchText READ searchText WRITE setSearchText NOTIFY searchTextChanged)
    Q_PROPERTY(bool caseSensitive READ caseSensitive WRITE setCaseSensitive NOTIFY caseSensitiveChanged)
    Q_PROPERTY(bool matchesOnly READ matchesOnly WRITE setMatchesOnly NOTIFY matchesOnlyChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY loadingChanged)
    Q_PROPERTY(bool fileExists READ fileExists NOTIFY fileExistsChanged)
    Q_PROPERTY(int lineCount READ lineCount NOTIFY countsChanged)
    Q_PROPERTY(QList<int> levelCounts READ levelCounts NOTIFY countsChanged)
    Q_PROPERTY(int matchCount READ matchCount NOTIFY countsChanged)
    Q_PROPERTY(int longestRow READ longestRow NOTIFY countsChanged)

  public:
    /// Line levels. As flags, they make up the @ref levels filter.
    enum Level { Debug = 0x1, Info = 0x2, Warning = 0x4, Error = 0x8, AllLevels = 0xF };
    Q_ENUM(Level)

    enum Roles { LevelRole = Qt::UserRole + 1, LineIdRole };

    explicit DsQmlTextFileModel(QObject* parent = nullptr);
    ~DsQmlTextFileModel() override;

    /// The path of the file being tailed.
    QString file() const { return m_path; }
    /// Sets the file to tail. Setting the current path again does nothing; set "" first to reload.
    void setFile(const QString& path);

    /// The most lines held. Older lines are dropped as new ones arrive. Default 500.
    qsizetype maximumLineCount() const { return m_maxLineCount; }
    void      setMaximumLineCount(qsizetype count);

    /// The levels shown, as a combination of Level flags. Default: all.
    int  levels() const { return m_levels; }
    void setLevels(int levels);

    /// Text to look for. Rows containing it are counted in matchCount and found by findNext().
    QString searchText() const { return m_searchText; }
    void    setSearchText(const QString& text);

    bool caseSensitive() const { return m_caseSensitive; }
    void setCaseSensitive(bool caseSensitive);

    /// When true and searchText is set, only the rows containing searchText are shown.
    bool matchesOnly() const { return m_matchesOnly; }
    void setMatchesOnly(bool matchesOnly);

    /// True while the initial read of the file runs on a worker thread.
    bool loading() const { return m_loading; }
    /// True when the file exists.
    bool fileExists() const { return m_fileExists; }

    /// The number of lines held, shown or not.
    int lineCount() const { return int(m_lines.size()); }
    /// The number of lines held per level: debug, info, warning, error.
    QList<int> levelCounts() const;
    /// The number of rows shown that contain searchText.
    int matchCount() const { return m_matchCount; }
    /// The length in characters of the longest row shown, with tabs expanded.
    int longestRow() const { return m_longestRow; }

    int                    rowCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant               data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    /// Returns the row of the next row containing searchText, after @p fromRow (or before it when
    /// @p backwards is true), wrapping around. Returns -1 when no row matches.
    Q_INVOKABLE int findNext(int fromRow, bool backwards = false) const;

    /// Returns which match @p row is, counting from 1 among the rows shown that contain searchText,
    /// or 0 when the row does not contain it.
    Q_INVOKABLE int matchOrdinal(int row) const;

    /// Returns the row showing line @p lineId or, when that line is not shown, the first row after
    /// it. Returns rowCount() when there is none.
    Q_INVOKABLE int rowForLineId(int lineId) const;

    /// Returns the lineId shown in @p row, or -1.
    Q_INVOKABLE int lineIdAt(int row) const;

    /// Returns the text of the rows shown from line @p fromLineId, column @p fromColumn, up to line
    /// @p toLineId, column @p toColumn (exclusive), one row per line. The two ends may be given in
    /// either order. Lines hidden by the filter are left out.
    Q_INVOKABLE QString textBetween(int fromLineId, int fromColumn, int toLineId, int toColumn) const;

    /// Returns the text of all rows shown, one row per line.
    Q_INVOKABLE QString allText() const;

    /// Opens the file in the application registered for its type.
    Q_INVOKABLE bool openFile() const;
    /// Opens the folder holding the file and, where the platform allows, selects the file.
    Q_INVOKABLE bool showInFolder() const;

    /// Returns the level of @p line, or @p previous when the line has no recognised header.
    static Level levelOf(QStringView line, Level previous);

  signals:
    void fileChanged();
    void maximumLineCountChanged();
    void levelsChanged();
    void searchTextChanged();
    void caseSensitiveChanged();
    void matchesOnlyChanged();
    void loadingChanged();
    void fileExistsChanged();
    void countsChanged();

    /// Emitted after lines were loaded or added.
    void contentUpdated();

  private:
    void   reload();
    void   applyLoaded(quint64 generation, const QStringList& lines, const QList<quint8>& levels, qint64 endPosition,
                       bool exists);
    void   poll();
    void   appendLines(const QStringList& lines, const QList<quint8>& levels);
    void   trimLines();
    void   rebuildRows();
    void   updateSearch();
    bool   isShown(qsizetype index) const;
    bool   matches(qsizetype index) const;
    int    displayLength(qsizetype index) const;
    void   setLoading(bool loading);
    void   setFileExists(bool exists);
    QString rowText(qsizetype index, int from, int to) const;

    QString        m_path;
    QTimer*        m_timer        = nullptr;
    qint64         m_lastPosition = 0;
    qsizetype      m_maxLineCount = 500;
    quint64        m_generation   = 0;
    bool           m_loading      = false;
    bool           m_fileExists   = false;

    // Lines held. m_firstLineId is the lineId of m_lines[0].
    QStringList    m_lines;
    QList<quint8>  m_lineLevels;
    int            m_firstLineId = 0;
    int            m_counts[4]   = {0, 0, 0, 0};

    // Rows shown: the lineIds of the lines that pass the filter, in order.
    QList<int>     m_rows;
    int            m_matchCount = 0;
    int            m_longestRow = 0;

    int            m_levels        = AllLevels;
    QString        m_searchText;
    bool           m_caseSensitive = false;
    bool           m_matchesOnly   = false;
};

} // namespace dsqt::model

#endif
