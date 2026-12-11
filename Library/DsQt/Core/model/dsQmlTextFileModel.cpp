#include "model/dsQmlTextFileModel.h"

#include <QCoreApplication>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QPointer>
#include <QProcess>
#include <QRegularExpression>
#include <QThreadPool>
#include <QUrl>

#include <algorithm>

namespace dsqt::model {

namespace {

    // A larger change than this is read on a worker thread rather than while polling.
    constexpr qint64 kMaxPollRead = 4 * 1024 * 1024;

    int levelIndex(quint8 level) {
        switch (level) {
        case DsQmlTextFileModel::Debug: return 0;
        case DsQmlTextFileModel::Info: return 1;
        case DsQmlTextFileModel::Warning: return 2;
        default: return 3;
        }
    }

    struct Lines {
        QStringList   text;
        QList<quint8> levels;
    };

    // Splits complete lines off @p data. Returns the number of bytes used; a trailing partial line
    // is left for the next read.
    qsizetype splitLines(const QByteArray& data, quint8 previous, Lines& out) {
        qsizetype start = 0;
        while (true) {
            const qsizetype end = data.indexOf('\n', start);
            if (end < 0) break;
            qsizetype len = end - start;
            if (len > 0 && data.at(end - 1) == '\r') --len;
            QString line = QString::fromUtf8(data.constData() + start, len);
            if (line.startsWith(QChar(0xFEFF))) line.remove(0, 1);
            previous = DsQmlTextFileModel::levelOf(line, DsQmlTextFileModel::Level(previous));
            out.text.append(line);
            out.levels.append(previous);
            start = end + 1;
        }
        return start;
    }

    // Returns the position to start reading from to get the last @p maxLines lines of the file.
    qint64 tailStart(QFile& file, qint64 size, qsizetype maxLines) {
        constexpr qint64 chunkSize = 64 * 1024;
        qsizetype        found     = 0;
        qint64           pos       = size;
        // The last byte is usually the newline ending the last line; it does not start one.
        bool skipLast = true;
        while (pos > 0) {
            const qint64 readPos = qMax(qint64(0), pos - chunkSize);
            file.seek(readPos);
            const QByteArray chunk = file.read(pos - readPos);
            if (chunk.isEmpty()) break;
            for (qsizetype i = chunk.size() - 1; i >= 0; --i) {
                if (chunk.at(i) != '\n') continue;
                if (skipLast && readPos + i == size - 1) continue;
                if (++found == maxLines) return readPos + i + 1;
            }
            skipLast = false;
            pos      = readPos;
        }
        return 0;
    }

    struct LoadResult {
        Lines  lines;
        qint64 endPosition = 0;
        bool   exists      = false;
    };

    LoadResult loadTail(const QString& path, qsizetype maxLines) {
        LoadResult result;
        QFile      file(path);
        result.exists = file.exists();
        if (!file.open(QIODevice::ReadOnly)) return result;
        const qint64 size  = file.size();
        const qint64 start = tailStart(file, size, maxLines);
        file.seek(start);
        const QByteArray data = file.read(size - start);
        result.endPosition    = start + splitLines(data, DsQmlTextFileModel::Info, result.lines);
        return result;
    }

} // namespace

DsQmlTextFileModel::DsQmlTextFileModel(QObject* parent)
    : QAbstractListModel(parent) {
    // Files still open for writing do not reliably trigger file system notifications, so poll.
    m_timer = new QTimer(this);
    m_timer->setInterval(500);
    connect(m_timer, &QTimer::timeout, this, &DsQmlTextFileModel::poll);
}

DsQmlTextFileModel::~DsQmlTextFileModel() = default;

void DsQmlTextFileModel::setFile(const QString& path) {
    if (path == m_path) return;
    m_path = path;
    reload();
    emit fileChanged();
}

void DsQmlTextFileModel::setMaximumLineCount(qsizetype count) {
    count = qMax<qsizetype>(1, count);
    if (m_maxLineCount == count) return;
    m_maxLineCount = count;
    reload();
    emit maximumLineCountChanged();
}

void DsQmlTextFileModel::setLevels(int levels) {
    levels &= AllLevels;
    if (m_levels == levels) return;
    m_levels = levels;
    rebuildRows();
    emit levelsChanged();
}

void DsQmlTextFileModel::setSearchText(const QString& text) {
    if (m_searchText == text) return;
    m_searchText = text;
    updateSearch();
    emit searchTextChanged();
}

void DsQmlTextFileModel::setCaseSensitive(bool caseSensitive) {
    if (m_caseSensitive == caseSensitive) return;
    m_caseSensitive = caseSensitive;
    updateSearch();
    emit caseSensitiveChanged();
}

void DsQmlTextFileModel::setMatchesOnly(bool matchesOnly) {
    if (m_matchesOnly == matchesOnly) return;
    m_matchesOnly = matchesOnly;
    rebuildRows();
    emit matchesOnlyChanged();
}

QList<int> DsQmlTextFileModel::levelCounts() const {
    return {m_counts[0], m_counts[1], m_counts[2], m_counts[3]};
}

int DsQmlTextFileModel::rowCount(const QModelIndex& parent) const {
    if (parent.isValid()) return 0;
    return int(m_rows.size());
}

QVariant DsQmlTextFileModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() >= m_rows.size()) return {};
    const int       lineId = m_rows.at(index.row());
    const qsizetype i      = lineId - m_firstLineId;
    switch (role) {
    case Qt::DisplayRole: return m_lines.at(i);
    case LevelRole: return int(m_lineLevels.at(i));
    case LineIdRole: return lineId;
    default: return {};
    }
}

QHash<int, QByteArray> DsQmlTextFileModel::roleNames() const {
    return {{Qt::DisplayRole, "display"}, {LevelRole, "level"}, {LineIdRole, "lineId"}};
}

int DsQmlTextFileModel::findNext(int fromRow, bool backwards) const {
    const int count = int(m_rows.size());
    if (count == 0 || m_searchText.isEmpty()) return -1;
    if (fromRow < 0 || fromRow >= count) fromRow = backwards ? count : -1;
    const int step = backwards ? -1 : 1;
    int       row  = fromRow;
    for (int n = 0; n < count; ++n) {
        row = (row + step + count) % count;
        if (matches(m_rows.at(row) - m_firstLineId)) return row;
    }
    return -1;
}

int DsQmlTextFileModel::matchOrdinal(int row) const {
    if (row < 0 || row >= m_rows.size() || !matches(m_rows.at(row) - m_firstLineId)) return 0;
    int ordinal = 1;
    for (int r = 0; r < row; ++r)
        if (matches(m_rows.at(r) - m_firstLineId)) ++ordinal;
    return ordinal;
}

int DsQmlTextFileModel::rowForLineId(int lineId) const {
    return int(std::lower_bound(m_rows.cbegin(), m_rows.cend(), lineId) - m_rows.cbegin());
}

int DsQmlTextFileModel::lineIdAt(int row) const {
    if (row < 0 || row >= m_rows.size()) return -1;
    return m_rows.at(row);
}

QString DsQmlTextFileModel::textBetween(int fromLineId, int fromColumn, int toLineId, int toColumn) const {
    if (fromLineId > toLineId || (fromLineId == toLineId && fromColumn > toColumn)) {
        std::swap(fromLineId, toLineId);
        std::swap(fromColumn, toColumn);
    }
    QStringList parts;
    for (qsizetype row = rowForLineId(fromLineId); row < m_rows.size(); ++row) {
        const int lineId = m_rows.at(row);
        if (lineId > toLineId) break;
        const int from = lineId == fromLineId ? fromColumn : 0;
        const int to   = lineId == toLineId ? toColumn : -1;
        parts.append(rowText(lineId - m_firstLineId, from, to));
    }
    return parts.join(QLatin1Char('\n'));
}

QString DsQmlTextFileModel::allText() const {
    if (m_rows.isEmpty()) return {};
    return textBetween(m_rows.first(), 0, m_rows.last(), int(m_lines.at(m_rows.last() - m_firstLineId).size()));
}

bool DsQmlTextFileModel::openFile() const {
    if (m_path.isEmpty() || !QFileInfo::exists(m_path)) return false;
    return QDesktopServices::openUrl(QUrl::fromLocalFile(m_path));
}

bool DsQmlTextFileModel::showInFolder() const {
    if (m_path.isEmpty()) return false;
    const QFileInfo info(m_path);
    if (info.exists()) {
#if defined(Q_OS_WIN)
        // QProcess would quote the whole argument, which explorer does not accept.
        QProcess explorer;
        explorer.setProgram(QStringLiteral("explorer.exe"));
        explorer.setNativeArguments(QStringLiteral("/select,\"%1\"").arg(QDir::toNativeSeparators(info.absoluteFilePath())));
        if (explorer.startDetached()) return true;
#elif defined(Q_OS_MACOS)
        if (QProcess::startDetached(QStringLiteral("open"), {QStringLiteral("-R"), info.absoluteFilePath()})) return true;
#endif
    }
    const QDir dir = info.absoluteDir();
    if (!dir.exists()) return false;
    return QDesktopServices::openUrl(QUrl::fromLocalFile(dir.absolutePath()));
}

DsQmlTextFileModel::Level DsQmlTextFileModel::levelOf(QStringView line, Level previous) {
    if (line.isEmpty()) return previous;

    const QChar first = line.front();
    if (first.isDigit()) {
        // DsQt (QtLogger): "30.11.2026 16:37:57 I message"; the debug letter is a space.
        static const QRegularExpression dsqt(
            QStringLiteral("^\\d\\d\\.\\d\\d\\.\\d{4} \\d\\d:\\d\\d:\\d\\d(?:\\.\\d+)? ([ IWEFS]) "));
        const auto match = dsqt.matchView(line);
        if (match.hasMatch()) {
            switch (match.capturedView(1).front().unicode()) {
            case ' ': return Debug;
            case 'W': return Warning;
            case 'E':
            case 'F': return Error;
            default: return Info;
            }
        }
    } else if (first == QLatin1Char('[')) {
        // DsAppHost (log4net): "[DSAppHostLib.Controller] INFO  2026-11-19 07:08:15 - message".
        static const QRegularExpression log4net(QStringLiteral("^\\[[^\\]]*\\] (DEBUG|INFO|WARN|ERROR|FATAL)\\b"));
        // BridgeSync (spdlog): "[2026-11-25 16:48:27.799] [bridge::sync] [info] message".
        static const QRegularExpression spdlog(
            QStringLiteral("^\\[[^\\]]*\\](?: \\[[^\\]]*\\])? \\[(trace|debug|info|warning|warn|error|err|critical)\\]"),
            QRegularExpression::CaseInsensitiveOption);
        auto match = log4net.matchView(line);
        if (!match.hasMatch()) match = spdlog.matchView(line);
        if (match.hasMatch()) {
            const QStringView level = match.capturedView(1);
            switch (level.front().toLower().unicode()) {
            case 't':
            case 'd': return Debug;
            case 'i': return Info;
            case 'w': return Warning;
            default: return Error;
            }
        }
    } else {
        return previous;
    }

    // Some other format with a timestamp or bracket up front: look for a level word near the start.
    static const QRegularExpression generic(
        QStringLiteral("\\b(TRACE|DEBUG|INFO|WARN|WARNING|ERROR|CRITICAL|FATAL)\\b"));
    const auto match = generic.matchView(line.left(32));
    if (!match.hasMatch()) return previous;
    switch (match.capturedView(1).front().unicode()) {
    case 'T':
    case 'D': return Debug;
    case 'I': return Info;
    case 'W': return Warning;
    default: return Error;
    }
}

void DsQmlTextFileModel::reload() {
    ++m_generation;
    m_lastPosition = 0;

    beginResetModel();
    m_firstLineId += int(m_lines.size());
    m_lines.clear();
    m_lineLevels.clear();
    m_rows.clear();
    std::fill(std::begin(m_counts), std::end(m_counts), 0);
    m_matchCount = 0;
    m_longestRow = 0;
    endResetModel();
    emit countsChanged();

    if (m_path.isEmpty()) {
        m_timer->stop();
        setLoading(false);
        setFileExists(false);
        emit contentUpdated();
        return;
    }

    setLoading(true);
    m_timer->start();

    // Read the file on a worker thread. The result is handed back through the application object,
    // which outlives this model, and dropped when the model is gone or reloaded meanwhile.
    QPointer<DsQmlTextFileModel> self       = this;
    const quint64                generation = m_generation;
    const QString                path       = m_path;
    const qsizetype              maxLines   = m_maxLineCount;
    QThreadPool::globalInstance()->start([self, generation, path, maxLines]() {
        LoadResult result = loadTail(path, maxLines);
        QMetaObject::invokeMethod(
            QCoreApplication::instance(),
            [self, generation, result = std::move(result)]() {
                if (self)
                    self->applyLoaded(generation, result.lines.text, result.lines.levels, result.endPosition,
                                      result.exists);
            },
            Qt::QueuedConnection);
    });
}

void DsQmlTextFileModel::applyLoaded(quint64 generation, const QStringList& lines, const QList<quint8>& levels,
                                     qint64 endPosition, bool exists) {
    if (generation != m_generation) return;
    m_lastPosition = endPosition;
    setFileExists(exists);
    // No rows are shown at this point (reload() cleared them); rebuildRows() adds them.
    m_lines      = lines;
    m_lineLevels = levels;
    for (const quint8 level : levels) ++m_counts[levelIndex(level)];
    setLoading(false);
    rebuildRows();
    emit contentUpdated();
}

void DsQmlTextFileModel::poll() {
    if (m_loading || m_path.isEmpty()) return;

    QFile file(m_path);
    setFileExists(file.exists());
    if (!file.open(QIODevice::ReadOnly)) return;

    const qint64 size = file.size();
    if (size < m_lastPosition || size - m_lastPosition > kMaxPollRead) {
        // The file was replaced or emptied, or a lot was added at once. Read it afresh.
        file.close();
        reload();
        return;
    }
    if (size == m_lastPosition) return;

    file.seek(m_lastPosition);
    const QByteArray data = file.read(size - m_lastPosition);
    file.close();

    Lines lines;
    const quint8 previous = m_lineLevels.isEmpty() ? quint8(Info) : m_lineLevels.last();
    m_lastPosition += splitLines(data, previous, lines);
    if (lines.text.isEmpty()) return;

    appendLines(lines.text, lines.levels);
}

void DsQmlTextFileModel::appendLines(const QStringList& lines, const QList<quint8>& levels) {
    const qsizetype first = m_lines.size();
    m_lines.append(lines);
    m_lineLevels.append(levels);
    for (const quint8 level : levels) ++m_counts[levelIndex(level)];

    QList<int> added;
    for (qsizetype i = first; i < m_lines.size(); ++i) {
        if (!isShown(i)) continue;
        added.append(m_firstLineId + int(i));
        if (matches(i)) ++m_matchCount;
        m_longestRow = qMax(m_longestRow, displayLength(i));
    }
    if (!added.isEmpty()) {
        const int row = int(m_rows.size());
        beginInsertRows({}, row, row + int(added.size()) - 1);
        m_rows.append(added);
        endInsertRows();
    }

    trimLines();
    emit countsChanged();
    emit contentUpdated();
}

void DsQmlTextFileModel::trimLines() {
    const qsizetype excess = m_lines.size() - m_maxLineCount;
    if (excess <= 0) return;

    // Remove the rows first, so the model stays consistent while views are told about it.
    const int       newFirstLineId = m_firstLineId + int(excess);
    const qsizetype gone           = rowForLineId(newFirstLineId);
    if (gone > 0) {
        for (qsizetype row = 0; row < gone; ++row)
            if (matches(m_rows.at(row) - m_firstLineId)) --m_matchCount;
        beginRemoveRows({}, 0, int(gone) - 1);
        m_rows.remove(0, gone);
        endRemoveRows();
    }

    for (qsizetype i = 0; i < excess; ++i) --m_counts[levelIndex(m_lineLevels.at(i))];
    m_lines.remove(0, excess);
    m_lineLevels.remove(0, excess);
    m_firstLineId = newFirstLineId;
}

void DsQmlTextFileModel::rebuildRows() {
    beginResetModel();
    m_rows.clear();
    m_rows.reserve(m_lines.size());
    m_matchCount = 0;
    m_longestRow = 0;
    for (qsizetype i = 0; i < m_lines.size(); ++i) {
        if (!isShown(i)) continue;
        m_rows.append(m_firstLineId + int(i));
        if (matches(i)) ++m_matchCount;
        m_longestRow = qMax(m_longestRow, displayLength(i));
    }
    endResetModel();
    emit countsChanged();
}

void DsQmlTextFileModel::updateSearch() {
    // The rows shown only depend on the search when filtering by it.
    if (m_matchesOnly) {
        rebuildRows();
        return;
    }
    m_matchCount = 0;
    if (!m_searchText.isEmpty())
        for (const int lineId : std::as_const(m_rows))
            if (matches(lineId - m_firstLineId)) ++m_matchCount;
    emit countsChanged();
}

bool DsQmlTextFileModel::isShown(qsizetype index) const {
    if (!(m_lineLevels.at(index) & m_levels)) return false;
    if (m_matchesOnly && !m_searchText.isEmpty()) return matches(index);
    return true;
}

bool DsQmlTextFileModel::matches(qsizetype index) const {
    if (m_searchText.isEmpty()) return false;
    return m_lines.at(index).contains(m_searchText, m_caseSensitive ? Qt::CaseSensitive : Qt::CaseInsensitive);
}

int DsQmlTextFileModel::displayLength(qsizetype index) const {
    const QString& line = m_lines.at(index);
    return int(line.size() + 7 * line.count(QLatin1Char('\t')));
}

void DsQmlTextFileModel::setLoading(bool loading) {
    if (m_loading == loading) return;
    m_loading = loading;
    emit loadingChanged();
}

void DsQmlTextFileModel::setFileExists(bool exists) {
    if (m_fileExists == exists) return;
    m_fileExists = exists;
    emit fileExistsChanged();
}

QString DsQmlTextFileModel::rowText(qsizetype index, int from, int to) const {
    const QString& line = m_lines.at(index);
    from                = qBound(0, from, int(line.size()));
    if (to < 0 || to > line.size()) to = int(line.size());
    if (to <= from) return {};
    return line.mid(from, to - from);
}

} // namespace dsqt::model
