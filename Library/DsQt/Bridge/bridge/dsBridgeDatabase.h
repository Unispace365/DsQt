#ifndef DSBRIDGEDATABASE_H
#define DSBRIDGEDATABASE_H

#include <QDateTime>
#include <QHash>
#include <QRectF>
#include <QString>
#include <QTimeZone>
#include <QUrl>
#include <QVariantHash>

#include <algorithm>
#include <bitset>
#include <set>

namespace dsqt::bridge {

class DatabaseResource : public QVariantHash {
  public:
    DatabaseResource() = default;

    explicit DatabaseResource(const QVariantHash& hash)
        : QVariantHash(hash) {}

    /// Returns true if the resource contains all required fields.
    bool isValid() const {
        return contains("filepath") && contains("crop") && contains("type") && contains("width") && contains("height");
    }

    /// Returns the file path of the resource. If the resource is invalid or the `filepath` field is missing, returns
    /// the specified default value.
    /// @deprecated Use url() instead. filepath() only understands file URLs: for a plain path, which is what Bridge
    /// usually stores, it returns an empty string. For a local path, use url().toLocalFile().
    [[deprecated("Use url() instead; filepath() returns an empty string for plain paths. For a local path, use "
                 "url().toLocalFile().")]]
    QString filepath(const QString& defaultValue = "") const {
        return QUrl(value("filepath", defaultValue).toString()).toLocalFile();
    }
    /// Returns the location of the resource as a URL, or an empty URL if the resource has none. Bridge stores either a
    /// plain local path ("C:/media/logo.png") or a file URL ("file:///C:/media/logo.png"); both are returned as a file
    /// URL. Web resources ("https://...") are returned as they are. Use this for QML sources and media players.
    QUrl url() const { return toUrl(value("filepath", {}).toString()); }
    /// Returns the type of the resource in lower case: "image", "video", "pdf", "web", ... (see DsResource). If the
    /// resource is invalid or the `type` field is missing, returns an empty string.
    QString type() const { return value("type", {}).toString().toLower(); }
    /// Returns the width of the resource. If the resource is invalid or the `width` field is missing, returns 0.
    qreal width() const {
        qreal w{0};
        toFloat(value("width"), w);
        return w;
    }
    /// Returns the height of the resource. If the resource is invalid or the `height` field is missing, returns 0.
    qreal height() const {
        qreal h{0};
        toFloat(value("height"), h);
        return h;
    }
    /// Returns the crop rectangle of the resource. If the resource is invalid or the `crop` field is missing, returns a
    /// default rectangle {0, 0, 1, 1}.
    QRectF crop() const {
        qreal x{0}, y{0}, w{1}, h{1};
        QVariantList params = value("crop", {}).toList();
        if (params.size() == 4 && toFloat(params[0], x) && toFloat(params[1], y) && toFloat(params[2], w) &&
            toFloat(params[3], h))
            return {x, y, w, h};
        return {0, 0, 1, 1};
    }

    /// Turns a stored location into a URL: plain paths become file URLs, URLs are returned as they are.
    static QUrl toUrl(const QString& location) {
        if (location.isEmpty()) return {};
        const QUrl url(location);
        // A one-letter scheme is a Windows drive ("C:/media/logo.png"), not a URL scheme.
        if (url.isValid() && url.scheme().size() > 1) return url;
        return QUrl::fromLocalFile(location);
    }

  private:
    bool toFloat(const QVariant& value, qreal& result) const {
        bool ok = true;
        auto n  = value.toFloat(&ok);
        result  = ok ? n : result;
        return ok;
    }
};

class DatabaseRecord;
using DatabaseRecordList = QList<DatabaseRecord>;
using DatabaseRecordHash = QHash<QString, DatabaseRecord>;

class DatabaseRecord : public QVariantHash {
  public:
    DatabaseRecord() = default;

    explicit DatabaseRecord(const QVariantHash& hash)
        : QVariantHash(hash) {}

    /// Returns the unique identifier of the record.
    QString uid() const { return value("uid", {}).toString(); }
    /// Returns the name of the record as entered in the CMS.
    QString recordName() const { return value("record_name", {}).toString(); }
    /// Returns the display name of the content type, as entered in the CMS. Editors can change it, so do not use it to
    /// recognise a type: use typeKey() or typeUid() instead.
    QString typeName() const { return value("type_name", {}).toString(); }
    /// Returns the app key of the content type, as entered in the CMS. Can be empty, and different types can share it.
    QString typeKey() const { return value("type_key", {}).toString(); }
    /// Returns the unique identifier of the content type. Never empty, and unique, but not readable.
    QString typeUid() const { return value("type_uid", {}).toString(); }
    /// Returns true if the record's content type has the specified app key (see typeKey()). Always false for an empty
    /// key.
    bool is(const QString& typeKey) const { return !typeKey.isEmpty() && this->typeKey() == typeKey; }
    /// Returns the sort order, or -1 if unknown.
    int rank() const { return value("rank", -1).toInt(); }

    /// Returns the value of the specified key as text (TEXT and RICH_TEXT fields, OPTIONS fields return the option's
    /// app key). If the record does not have the key, returns the default value.
    QString text(const QString& key, const QString& defaultValue = {}) const {
        const QVariant v = value(key);
        return v.isValid() ? v.toString() : defaultValue;
    }
    /// Returns the value of the specified key as a number (NUMBER fields). If the record does not have the key, or the
    /// value is not a number, returns the default value.
    double number(const QString& key, double defaultValue = 0.0) const {
        bool         ok = false;
        const double n  = value(key).toDouble(&ok);
        return ok ? n : defaultValue;
    }
    /// Returns the value of the specified key as a boolean (CHECKBOX fields). If the record does not have the key,
    /// returns the default value.
    bool flag(const QString& key, bool defaultValue = false) const {
        const QVariant v = value(key);
        return v.isValid() ? v.toBool() : defaultValue;
    }

    /// Returns the value of the specified key as a list of strings, split by the specified separator.
    QStringList list(const QString& key, QChar sep = ',') const {
        return value(key, {}).toString().split(sep, Qt::SkipEmptyParts);
    }

    /// Returns the unique identifier(s) of the record's parent(s).
    /// To obtain the actual records, call DatabaseContent::find(parentUids()).
    QStringList parentUids() const { return value("parent_uid",{}).toStringList(); }
    /// Returns the unique identifier(s) of the record's child(ren).
    /// To obtain the actual records, call DatabaseContent::find(childUids()).
    QStringList childUids() const { return value("child_uid",{}).toStringList(); }

    /// Returns true if this record is root content.
    bool isRoot() const { return value("variant", {}).toString() == "ROOT_CONTENT"; }
    /// Returns true if this record is an event.
    bool isEvent() const { return value("variant", {}).toString() == "SCHEDULE"; }
    /// Returns true if this record is a platform.
    bool isPlatform() const { return value("variant", {}).toString() == "ROOT_PLATFORM"; }

    /// Returns true if the specified key corresponds to a valid resource.
    bool isResource(const QString& key) const {
        auto res = resource(key);
        return res.isValid();
    }
    /// If the specified key corresponds to a valid resource, returns the resource. Otherwise, returns an invalid
    /// resource.
    DatabaseResource resource(const QString& key) const { return DatabaseResource(value(key).toHash()); }

    /// If this record is a resource, returns the file path.
    /// @deprecated Use url(key) instead. filepath() only understands file URLs: for a plain path, which is what Bridge
    /// usually stores, it returns an empty string. For a local path, use url(key).toLocalFile().
    [[deprecated("Use url(key) instead; filepath() returns an empty string for plain paths. For a local path, use "
                 "url(key).toLocalFile().")]]
    QString filepath(const QString& key, const QString& defaultValue = "") const {
        QVariantHash fileinfo = value(key, {}).toHash();
        return QUrl(fileinfo.value("filepath", defaultValue).toString()).toLocalFile();
    }
    /// If the specified key is a resource, returns its location as a URL (see DatabaseResource::url()). Otherwise,
    /// returns an empty URL.
    QUrl url(const QString& key) const { return resource(key).url(); }

    /// If this record is an event, returns the start date and time.
    QDateTime start() const { return value("start_date_time", {}).toDateTime(); }
    /// If this record is an event, returns the end date and time.
    QDateTime end() const { return value("end_date_time", {}).toDateTime(); }
    /// If this record is an event, returns the weekdays for which the event is scheduled.
    int days() const { return value("effective_days", 0x7F).toInt() & 0x7F; }
};

class DatabaseContent {
  public:
    DatabaseContent() = default;

    /// Finds a record by its uid. If the record is not found, an empty record is returned.
    DatabaseRecord find(const QString& uid) const { return m_records.value(uid); }
    /// Finds records by their uids. If a record is not found, it is skipped.
    DatabaseRecordList find(const QStringList& uids) const {
        DatabaseRecordList result;
        for (const auto& uid : uids) {
            if (auto itr = m_records.constFind(uid); itr != m_records.constEnd()) result.append(itr.value());
        }
        return result;
    }

    /// Returns a list of record uids, sorted in the correct order.
    const QStringList& recordUids() const { return m_sorted; }
    /// Returns a list of record uids for all content root records.
    const QStringList& contentUids() const { return m_content; }
    /// Returns a list of record uids for all event records.
    const QStringList& eventUids() const { return m_events; }
    /// Returns a list of record uids for all platform records.
    const QStringList& platformUids() const { return m_platforms; }
    /// Returns a list of tag uids.
    const QStringList& tagUids() const { return m_tags; }

    /// Returns all records.
    const DatabaseRecordHash& records() const { return m_records; }
    /// Returns all content root records.
    DatabaseRecordList content() const { return find(m_content); }
    /// Returns all event records.
    DatabaseRecordList events() const { return find(m_events); }
    /// Returns all platform records.
    DatabaseRecordList platforms() const { return find(m_platforms); }
    /// Returns all tags.
    DatabaseRecordList tags() const { return find(m_tags); }

    /// Returns distinct tag uids assigned directly to a record or selected in its TAGS fields.
    QStringList tagUidsForRecord(const QString& recordUid) const { return m_recordTags.value(recordUid); }

    /// Returns the ancestor uid chain for the given uid, walking up the tree by prepending each parent uid.
    /// Traversal stops if any record in the chain has 0 or more than 1 parent uid.
    /// Returns an empty list if the starting record itself does not have exactly 1 parent uid.
    QStringList pathUids(const QString& uid) const {
        QStringList path;
        QString current = uid;

        std::set<QString> visited;
        visited.insert(current);

        while (true) {
            auto itr = m_records.constFind(current);
            if (itr == m_records.constEnd()) break;

            const auto parents = itr.value().parentUids();
            if (parents.size() != 1) break;

            const auto parent = parents.first();
            if (parent.isEmpty() || !m_records.contains(parent) || visited.find(parent) != visited.end()) break;

            path.prepend(parent);
            visited.insert(parent);
            current = parent;
        }
        return path;
    }

    /// For each uid in the list, returns the value of the specified key in the corresponding record.
    /// If a record does not exist or does not contain the key, an empty QVariant is added.
    QVariantList values(const QStringList& uids, const QString& key) const {
        QVariantList result;
        result.reserve(uids.size());
        for (const auto& uid : uids)
            result.append(m_records.value(uid).value(key));
        return result;
    }

    /// Returns the platform record based on the [platform.id] in app_settings.
    DatabaseRecord getPlatform() const;
    /// Returns the first platform record found with the specified type name.
    DatabaseRecord getPlatform(const QString& typeName) const;
    /// Returns this platform's currently active event, based on the specified local date and time. If there are
    /// multiple active events, the one with the highest priority (see sortEvents()) is returned. If there are no
    /// active events, an empty record is returned. Only events scheduled for the platform from getPlatform() are
    /// considered; if no platform is configured, all events are.
    DatabaseRecord getCurrentEvent(const QDateTime& localDateTime) const;
    /// Returns the first moment after the specified local date and time at which one of this platform's events starts
    /// or ends, or an invalid QDateTime if none of them does. The current event (see getCurrentEvent()) can only change
    /// at such a moment, so this is when to look again: set a timer instead of polling. Considers the same events as
    /// getCurrentEvent(). See also nextEventChange().
    QDateTime nextChange(const QDateTime& localDateTime) const;

  private:
    friend class DatabaseIterator;
    friend class DatabaseTree;
    friend class DsBridgeSqlQuery;
    friend struct DatabaseContentTestAccess; // Lets unit tests fill the database directly.

    void addRecordTag(const QString& recordUid, const QString& tagUid) {
        auto& tags = m_recordTags[recordUid];
        if (!tags.contains(tagUid)) tags.append(tagUid);
    }

    /// Links all records to their parents and all parents to their children.
    void buildTree() {
        // Clear existing list of children.
        for (auto node : m_records.asKeyValueRange()) {
            node.second["child_uid"] = QStringList();
        }
        // Create the sorted list of records.
        m_sorted = m_records.keys();
        std::sort(m_sorted.begin(), m_sorted.end(), [&](const QString& uid1, const QString& uid2) {
            int rank1 = m_records.value(uid1).value("rank").toInt();
            int rank2 = m_records.value(uid2).value("rank").toInt();
            return rank1 < rank2; // Ascending order
        });
        // Populate list of children. Children are sorted in order.
        for (auto node : m_records.asKeyValueRange()) {
            const auto uid         = node.second["uid"].toString();
            const auto parent_uids = node.second["parent_uid"].toStringList();
            if (parent_uids.size() != 1) continue; // Skip records with multiple parents, or no parents at all.
            for (const auto& parent_uid : parent_uids) {
                const auto id = parent_uid.trimmed();
                if (m_records.contains(id)) {
                    auto children = m_records[id]["child_uid"].toStringList();
                    if (!children.contains(uid)) children.append(uid);
                    std::sort(children.begin(), children.end(), [&](const QString& uid1, const QString& uid2) {
                        int rank1 = m_records.value(uid1).value("rank").toInt();
                        int rank2 = m_records.value(uid2).value("rank").toInt();
                        return rank1 < rank2; // Ascending order
                    });
                    m_records[id]["child_uid"] = children;
                }
            }
        }
    }

    DatabaseRecordHash m_records;   // All records.
    QStringList        m_content;   // All content records.
    QStringList        m_platforms; // All platform records.
    QStringList        m_events;    // All event records.
    QStringList        m_tags;      // All tags.
    QHash<QString, QStringList> m_recordTags; // Record uid -> distinct tags from both assignment sources.
    QStringList        m_sorted;    // All records sorted in order.
    QStringList        m_queue;     // All records in the order in which they need to be processed.
};

// Iterator class for tree traversal
class DatabaseIterator {
  public:
    DatabaseIterator(DatabaseRecordHash& nodes, const QStringList& order, qsizetype index)
        : m_nodes(nodes)
        , m_order(order)
        , m_index(index) {}

    // Dereference operator
    const DatabaseRecord& operator*() const { return m_nodes[m_order[m_index]]; }

    // Pointer operator
    const DatabaseRecord* operator->() const { return &m_nodes[m_order[m_index]]; }

    // Increment operator (pre-increment)
    DatabaseIterator& operator++() {
        if (m_index < m_order.size()) {
            ++m_index;
        }
        return *this;
    }

    // Equality operator
    bool operator==(const DatabaseIterator& other) const {
        return m_index == other.m_index && &m_nodes == &other.m_nodes;
    }

    // Inequality operator
    bool operator!=(const DatabaseIterator& other) const { return !(*this == other); }

  private:
    DatabaseRecordHash& m_nodes; // Reference to the node hash
    const QStringList&  m_order; // UIDs in the correct order
    qsizetype           m_index; // Current position in traversal
};

// Helper class to traverse the database.
class DatabaseTree {
  public:
    enum class Traversal { PreOrder, PostOrder, Roots };

    DatabaseTree(DatabaseRecordHash& nodes, const QString& rootUid, Traversal order = Traversal::PostOrder)
        : m_nodes(nodes) {
        if (order == Traversal::Roots) {
            // rootsTraversal() iterates all nodes and does not use rootUid,
            // so it is safe to call even when rootUid is empty or not in the map.
            rootsTraversal();
        } else if (m_nodes.contains(rootUid)) {
            switch (order) {
            case Traversal::PreOrder: // Visits the root node first, then recursively traverses its children.
                preOrderTraversal(rootUid);
                break;
            case Traversal::PostOrder: // Visits the child nodes before their parents, with the root node visited
                                       // last.
                postOrderTraversal(rootUid);
                break;
            default:
                break;
            }
        }
    }

    DatabaseTree(DatabaseContent& content, Traversal order = Traversal::PostOrder)
        : DatabaseTree(content.m_records, content.m_content.isEmpty() ? QString() : content.m_content.front(), order) {}

    // Begin iterator
    DatabaseIterator begin() const { return DatabaseIterator(m_nodes, m_order, 0); }

    // End iterator
    DatabaseIterator end() const { return DatabaseIterator(m_nodes, m_order, m_order.size()); }

  private:
    // Recursive pre-order traversal
    void preOrderTraversal(const QString& uid) {
        // Visit the node itself first
        m_order.append(uid);
        // Then visit children
        const QStringList children = m_nodes[uid]["child_uid"].toStringList();
        for (const QString& childUid : children) {
            if (m_nodes.contains(childUid)) {
                preOrderTraversal(childUid);
            }
        }
    }

    // Recursive post-order traversal
    void postOrderTraversal(const QString& uid) {
        // Visit children first
        const QStringList children = m_nodes[uid]["child_uid"].toStringList();
        for (const QString& childUid : children) {
            if (m_nodes.contains(childUid)) {
                postOrderTraversal(childUid);
            }
        }
        // Then visit the node itself
        m_order.append(uid);
    }

    // Roots traversal
    void rootsTraversal() {
        for (const auto itr : m_nodes.asKeyValueRange()) {
            const auto& record = itr.second;
            if (!record.contains("parent_uid")) continue;
            const auto parents = record["parent_uid"].toStringList();
            if (parents.size() != 1) m_order.append(itr.first);
        }
    }

    DatabaseRecordHash& m_nodes; // Reference to the node hash (non-const for modification)
    QStringList         m_order; // UIDs of nodes in post-order
};

/// Returns whether the event is scheduled for the specified day, taking into account the weekdays.
static bool isToday(const QDate& localDate, const QDateTime& eventStart, const QDateTime& eventEnd,
                    int dayFlags = 0x7F) {
    if (!eventStart.isValid() || !eventEnd.isValid() || localDate < eventStart.date() || localDate > eventEnd.date())
        return false;

    // Returns the weekday (0 to 6, where 0 = Sunday, 1 = Monday, ..., 6 = Saturday).
    const int dayNumber = localDate.dayOfWeek() % 7;
    const int dayFlag   = 0x1 << dayNumber;
    if (dayFlags & dayFlag) return true;

    return false;
}

/// Returns whether the event is scheduled for the specified date and time, taking into account specific times or
/// weekdays.
static bool isNow(const QDateTime& localDateTime, const QDateTime& eventStart, const QDateTime& eventEnd,
                  int dayFlags = 0x7F) {
    if (!isToday(localDateTime.date(), eventStart, eventEnd, dayFlags)) return false;
    if (localDateTime.time() < eventStart.time()) return false;
    if (localDateTime.time() >= eventEnd.time()) return false;
    return true;
}

/// Returns whether the event is scheduled during the time span.
static bool isWithinSpan(const QDateTime& spanStart, const QDateTime& spanEnd, const QDateTime& eventStart,
                         const QDateTime& eventEnd) {
    if (!spanStart.isValid() || !spanEnd.isValid() || spanStart > spanEnd) return false;     // Invalid span.
    if (!eventStart.isValid() || !eventEnd.isValid() || eventStart > eventEnd) return false; // Invalid event.
    return (spanEnd >= eventStart && eventEnd >= spanStart);
}

/// Returns the number of seconds since midnight for the given local date and time.
static int secondsSinceMidnight(const QDateTime& localDateTime) {
    return QTime(0, 0).secsTo(localDateTime.time());
}

/// Returns the duration in seconds between the start and end times of the event.
static int durationInSeconds(const QDateTime& spanStart, const QDateTime& spanEnd) {
    return spanStart.time().secsTo(spanEnd.time());
}

// Returns whether the specified event is currently scheduled, taking into account specific times or weekdays.
static bool isEventNow(const DatabaseRecord& event, const QDateTime& localDateTime) {
    return isNow(localDateTime, event.start(), event.end(), event.days());
}

// Returns whether the specified event is scheduled for today, taking into account the weekdays.
static bool isEventToday(const DatabaseRecord& event, const QDate& localDate) {
    return isToday(localDate, event.start(), event.end(), event.days());
}

// Returns whether the specified event is within the time span.
static bool isEventWithinSpan(const DatabaseRecord& event, const QDateTime& spanStart, const QDateTime& spanEnd) {
    return isWithinSpan(spanStart, spanEnd, event.start(), event.end());
}

// Removes all events that are not of the specified type. Returns the number of removed events.
static size_t filterEvents(DatabaseRecordList& events, const QString& typeName) {
    auto heuristic = [&typeName](const DatabaseRecord& record) -> bool {
        return record.value("type_name", "").toString() != typeName;
    };

    size_t sz = events.size();
    if (!typeName.isEmpty()) events.removeIf(heuristic);
    return sz - events.size();
}

// Removes all events that are not scheduled for the specified platform. Returns the number of removed events.
static size_t filterEvents(DatabaseRecordList& events, const DatabaseRecord& platform) {
    if (!platform.isPlatform()) return 0;

    auto heuristic = [&platform](const DatabaseRecord& record) -> bool {
        const auto uids = record.parentUids();
        return !uids.contains(platform.uid());
    };

    size_t sz = events.size();
    events.removeIf(heuristic);
    return sz - events.size();
}

// Removes all events that are not scheduled at the specified date and time. Returns the number of removed events.
static size_t filterEvents(DatabaseRecordList& events, const QDateTime& localDateTime) {
    auto heuristic = [&localDateTime](const DatabaseRecord& record) -> bool {
        return !isEventNow(record, localDateTime);
    };

    size_t sz = events.size();
    events.removeIf(heuristic);
    return sz - events.size();
}

// Removes all events that are not scheduled at the specified date. Returns the number of removed events.
static size_t filterEvents(DatabaseRecordList& events, const QDate& localDate) {
    auto heuristic = [&localDate](const DatabaseRecord& record) -> bool {
        return !isEventToday(record, localDate);
    };

    size_t sz = events.size();
    events.removeIf(heuristic);
    return sz - events.size();
}

// Removes all events that are not within the specified time range. Does not check for specific times or weekdays.
// Returns the number of removed events.
static size_t filterEvents(DatabaseRecordList& events, const QDateTime& spanStart, const QDateTime& spanEnd) {
    auto heuristic = [&spanStart, &spanEnd](const DatabaseRecord& record) -> bool {
        return !isEventWithinSpan(record, spanStart, spanEnd);
    };

    size_t sz = events.size();
    events.removeIf(heuristic);
    return sz - events.size();
}

// Sorts events by the default sorting heuristic. Sorted from highest to lowest priority.
static void sortEvents(DatabaseRecordList& events, const QDateTime& localDateTime = QDateTime().currentDateTime()) {
    auto heuristic = [&localDateTime](const DatabaseRecord& a, const DatabaseRecord& b) -> bool {
        const auto startA = a.start();
        const auto startB = b.start();
        const auto endA   = a.end();
        const auto endB   = b.end();
        const auto daysA  = a.days();
        const auto daysB  = b.days();

        // Active Event trumps Inactive event
        const auto isActiveA = isNow(localDateTime, startA, endA, daysA);
        const auto isActiveB = isNow(localDateTime, startB, endB, daysB);
        if (isActiveA != isActiveB) return isActiveA;

        // Recently Started trumps Previously started
        const auto sinceStartA = startA.time().secsTo(localDateTime.time());
        const auto sinceStartB = startB.time().secsTo(localDateTime.time());
        if (sinceStartA == sinceStartB) { // Starting at the same time.
            const auto durationA = durationInSeconds(startA, endA);
            const auto durationB = durationInSeconds(startB, endB);
            if (durationA == durationB) { // Same duration:
                const auto countA = std::bitset<8>(daysA).count();
                const auto countB = std::bitset<8>(daysB).count();
                if (countA != countB) return countA < countB; // Fewer days has higher priority.

                // Fall back to the uid to guarantee a stable, reproducible order.
                return a.uid() < b.uid();
            } else                                         // Different duration:
                return durationA < durationB;              // Shorter duration has higher priority.
        } else if ((sinceStartA < 0) != (sinceStartB < 0)) // Only one has already started.
            return sinceStartA >= 0;                       // A has started, priority over B.

        return sinceStartA >= 0
                   ? sinceStartA < sinceStartB  // Both have started: later start time has higher priority.
                   : sinceStartA > sinceStartB; // Both have not yet started: earlier start time has higher priority.
    };

    // Sort from highest priority to lowest priority.
    std::stable_sort(events.begin(), events.end(), heuristic);
}

// Returns the first moment after the specified date and time at which one of the events starts or ends, or an invalid
// QDateTime if none of them does. Takes into account the dates, the daily start and end times and the weekdays of each
// event, like isNow(). Events whose end time is not after their start time are never active (see isNow()), so they
// are ignored. The result is in the time zone of `localDateTime`.
static QDateTime nextEventChange(const DatabaseRecordList& events, const QDateTime& localDateTime) {
    QDateTime result;
    for (const auto& event : events) {
        const QDateTime start = event.start();
        const QDateTime end   = event.end();
        if (!start.isValid() || !end.isValid() || end.time() <= start.time()) continue;

        // Weekdays repeat every week, so the next start or end is at most a week after the first day to check.
        QDate       day  = std::max(localDateTime.date(), start.date());
        const QDate last = std::min(end.date(), day.addDays(7));
        for (; day <= last; day = day.addDays(1)) {
            if (!isToday(day, start, end, event.days())) continue;
            const QDateTime begins(day, start.time(), localDateTime.timeZone());
            const QDateTime ends(day, end.time(), localDateTime.timeZone());
            const QDateTime candidate = begins > localDateTime ? begins : ends;
            if (candidate > localDateTime) {
                if (!result.isValid() || candidate < result) result = candidate;
                break;
            }
        }
    }
    return result;
}

// Given a list of events, returns a timeline of events for the specified date.
static DatabaseRecordList eventTimeline(DatabaseRecordList events, const QDate& localDate = QDate().currentDate()) {
    DatabaseRecordList result;

    if (!events.empty()) {
        // First, filter out events that are not scheduled for the specified date.
        filterEvents(events, localDate);

        // Collect all unique start and end times of the events as checkpoints.
        std::set<QTime> checkpoints;
        for (auto& event : std::as_const(events)) {
            checkpoints.insert(event.start().time());
            checkpoints.insert(event.end().time());
        }

        // Iterate through checkpoints and build the timeline. At each checkpoint, the current event is determined by
        // sorting all events by the default heuristic, and taking the first one. If the current event is the same as
        // the previous event, they are merged into one event with the start time of the previous event and the end time
        // of the current event. If the current event is different from the previous event, it is added to the result as
        // a new event.
        QDateTime current(localDate, QTime());
        for (const auto& checkpoint : checkpoints) {
            // Find current event.
            current.setTime(checkpoint);
            sortEvents(events, current);

            // Take the first event as the current event and set its start time to the current checkpoint.
            DatabaseRecord event     = events.front();
            event["start_date_time"] = current;

            // Compare to previous event.
            if (!result.empty()) {
                auto& previous = result.back();
                // Truncate previous event if it ends after the current checkpoint.
                if (previous.end().time() > current.time()) {
                    previous["end_date_time"] = current;
                }
                // Merge with previous event if they are the same and adjacent.
                if (previous.uid() == event.uid() && previous.end() == event.start()) {
                    previous["end_date_time"] = event.end();
                } else {
                    // Add to result.
                    result.append(event);
                }
            } else {
                // Add to result.
                result.append(event);
            }
        }

        // Remove events with invalid durations, as this can happen when events are truncated or merged.
        result.removeIf([](const DatabaseRecord& item) {
            const int durationInSeconds = item.start().time().secsTo(item.end().time());
            return durationInSeconds <= 0;
        });
    }

    return result;
}

} // namespace dsqt::bridge

#endif
