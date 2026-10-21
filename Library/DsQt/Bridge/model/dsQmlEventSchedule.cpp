#include "model/dsQmlEventSchedule.h"
#include "bridge/dsQmlBridge.h"
#include "ui/dsQmlClock.h"

namespace dsqt::model {

DsQmlEvent::DsQmlEvent(const bridge::DatabaseRecord& model, qsizetype order, QObject* parent)
    : QObject(parent)
    , m_record(model)
    , m_order(order) {
    m_title = m_record.value("record_name").toString();
    m_start = m_record.value(DsQmlEventSchedule::StartDateTime).toDateTime();
    m_end   = m_record.value(DsQmlEventSchedule::EndDateTime).toDateTime();
}

int DsQmlEvent::days() const {
    return m_record.value(DsQmlEventSchedule::EffectiveDays).toInt();
}

void DsQmlEvent::updateFrom(const DsQmlEvent& other) {
    if (m_record != other.m_record) {
        m_record = other.m_record;
        emit recordChanged();
    }
    setTitle(other.m_title);
    setStart(other.m_start);
    setEnd(other.m_end);
    setOrder(other.m_order);
    setIsNow(other.m_isNow);
}

ContentModel *DsQmlEvent::model() const {
    if(!m_model) {
        QString modelUid = m_record.value("uid").toString();
        m_model = bridge::DsQmlBridge::instance().getRecordById(modelUid);
    }
    return m_model;
}

DsQmlEventSchedule::DsQmlEventSchedule(QObject* parent)
    : DsQmlEventSchedule("", parent) {
}

DsQmlEventSchedule::DsQmlEventSchedule(const QString& type_name, QObject* parent)
    : QObject(parent)
    , m_type_name(type_name) {
    // Listen for changes.
    connect(this, &DsQmlEventSchedule::clockChanged, this, &DsQmlEventSchedule::updateNow);
    connect(this, &DsQmlEventSchedule::typeChanged, this, &DsQmlEventSchedule::updateNow);

    // Listen to content updates.
    connect(&bridge::DsQmlBridge::instance(), &bridge::DsQmlBridge::databaseChanged, this,
            &DsQmlEventSchedule::updateNow);

    // databaseChanged() arrives before the ContentModel tree is up to date, so DsQmlEvent::model() may not find the
    // event's ContentModel yet. Once the tree is done, tell QML to read the events (and their models) again.
    connect(&bridge::DsQmlBridge::instance(), &bridge::DsQmlBridge::bridgeUpdated, this, [this]() {
        if (!m_events.isEmpty() || !m_timeline.isEmpty()) emit eventsChanged();
    });

    // Connect the watcher to handle task completion.
    connect(&m_watcher, &QFutureWatcher<FutureResult>::finished, this, &DsQmlEventSchedule::onUpdated);

    //
    m_defaultClock = new ui::DsQmlClock();
    setClock(m_defaultClock);
}

DsQmlEventSchedule::~DsQmlEventSchedule() {
    if (m_defaultClock) m_defaultClock->deleteLater();
}

QQmlListProperty<DsQmlEvent> DsQmlEventSchedule::events() {
    return QQmlListProperty<DsQmlEvent>(this, &m_events);
}

QQmlListProperty<DsQmlEvent> DsQmlEventSchedule::timeline() {
    return QQmlListProperty<DsQmlEvent>(this, &m_timeline);
}


/// Reads the current time from the clock (or system time as a fallback) and kicks off an
/// asynchronous update.
void DsQmlEventSchedule::updateNow() {
    if (m_clock)
        m_local_date_time = m_clock->now();
    else
        m_local_date_time = QDateTime::currentDateTime();

    update(m_local_date_time);
}

/// Called on the main thread when the background task completes. Diffs the new event lists
/// against the current ones and emits eventsChanged only when something has changed.
void DsQmlEventSchedule::onUpdated() {
    // This runs in the main thread when the background task completes.
    FutureResult result = m_watcher.result();

    // Keep the objects that QML already holds, and update them in place.
    bool hasChanged = reconcile(m_events, result.events);
    hasChanged |= reconcile(m_timeline, result.timeline);

    // The models only signal what differs, so this is cheap when nothing changed.
    m_eventsModel.setEvents(m_events);
    m_timelineModel.setEvents(m_timeline);

    if (hasChanged) emit eventsChanged();
}

bool DsQmlEventSchedule::reconcile(QList<DsQmlEvent*>& current, const QList<DsQmlEvent*>& next) {
    // Match by uid. An event can appear more than once in a timeline: the n-th occurrence is matched with the n-th.
    auto              uid         = [](const DsQmlEvent* event) { return event->uid(); };
    const QStringList currentKeys = numberedKeys(current, uid);
    const QStringList nextKeys    = numberedKeys(next, uid);

    QHash<QString, DsQmlEvent*> existing;
    existing.reserve(current.size());
    for (qsizetype i = 0; i < current.size(); ++i)
        existing.insert(currentKeys[i], current[i]);

    bool               changed = current.size() != next.size();
    QList<DsQmlEvent*> result;
    result.reserve(next.size());
    for (qsizetype i = 0; i < next.size(); ++i) {
        DsQmlEvent* fresh = next[i];
        if (DsQmlEvent* kept = existing.take(nextKeys[i])) {
            // Same event: keep the object QML may hold, and take over the new state (emitting its change signals).
            changed |= i >= current.size() || current[i] != kept || *kept != *fresh;
            kept->updateFrom(*fresh);
            delete fresh; // Created for this update only; it was moved to this thread in update().
            result.append(kept);
        } else {
            // New event.
            fresh->setParent(this);
            result.append(fresh);
            changed = true;
        }
    }

    // Events that are no longer listed. Deleted later, so that anything still using them this turn is safe.
    for (DsQmlEvent* gone : std::as_const(existing)) {
        gone->deleteLater();
        changed = true;
    }

    current = result;
    return changed;
}

/// Performs the full filter → sort → timeline pipeline on a background thread.
/// The result is handed back to the main thread via m_watcher / onUpdated().
/// If a previous update is still running the call is dropped (see TODO in body).
void DsQmlEventSchedule::update(const QDateTime& localDateTime) {
    if (m_watcher.isRunning()) return; // TODO handle this better.

    // Capture selected type name.
    QString typeName = m_type_name;

    // Capture main thread pointer.
    QThread* mainThread = QThread::currentThread();

    // Perform update on a background thread.
    QFuture<FutureResult> future = QtConcurrent::run([=]() {
        FutureResult result;

        // Obtain all events from bridge.
        const auto& content  = bridge::DsQmlBridge::instance().database();
        const auto  platform = content.getPlatform();

        auto events = content.events();
        if (!events.isEmpty()) {
            // Only keep events for the current platform.
            filterEvents(events, platform);
            // Only keep events of a specific type.
            filterEvents(events, typeName);
            // Only keep today's events.
            filterEvents(events, localDateTime.date());
            // Sort them by priority.
            sortEvents(events, localDateTime);

            // Convert events to internal representation.
            for (const auto& event : std::as_const(events)) {
                // No parent yet, as we're in a different thread.
                DsQmlEvent* item = new DsQmlEvent(event, result.events.size(), nullptr);
                if(bridge::isEventNow(item->record(),localDateTime)) item->setIsNow(true);

                // Move to main thread.
                item->moveToThread(mainThread);
                // Add to result.
                result.events.append(item);
            }

            // Create event timeline.
            const auto timeline = eventTimeline(events, localDateTime.date());

            // Convert timeline events to internal representation.
            for (const auto& event : std::as_const(timeline)) {
                // No parent yet, as we're in a different thread.
                DsQmlEvent* item = new DsQmlEvent(event, result.timeline.size(), nullptr);
                // Move to main thread.
                item->moveToThread(mainThread);
                // Add to result.
                result.timeline.append(item);
            }
        }

        return result;
    });

    // Set the future in the watcher to track completion.
    m_watcher.setFuture(future);
}

bool DsQmlEvent::isNow() const
{
    return m_isNow;
}

void DsQmlEvent::setIsNow(bool newIsNow)
{
    if (m_isNow == newIsNow)
        return;
    m_isNow = newIsNow;
    emit isNowChanged();
}

// ---- DsEventListModel ----------------------------------------------------------------------------------------------

DsEventListModel::Row DsEventListModel::toRow(DsQmlEvent* event) {
    Row row;
    row.uid                  = event->uid();
    row.type                 = event->type();
    row.title                = event->title();
    row.start                = event->start();
    row.end                  = event->end();
    row.days                 = event->days();
    row.order                = event->order();
    row.isNow                = event->isNow();
    row.secondsSinceMidnight = event->secondsSinceMidnight();
    row.durationInSeconds    = event->durationInSeconds();
    row.event                = event;
    return row;
}

void DsEventListModel::setEvents(const QList<DsQmlEvent*>& events) {
    QList<Row> rows;
    rows.reserve(events.size());
    for (DsQmlEvent* event : events)
        rows.append(toRow(event));

    const int before = count();
    applyDiff(
        m_rows, rows, [](const Row& row) { return row.uid; },
        [](const Row& a, const Row& b) {
            QList<int> roles;
            if (a.type != b.type) roles << TypeRole;
            if (a.title != b.title) roles << TitleRole;
            if (a.start != b.start) roles << StartRole;
            if (a.end != b.end) roles << EndRole;
            if (a.days != b.days) roles << DaysRole;
            if (a.order != b.order) roles << OrderRole;
            if (a.isNow != b.isNow) roles << IsNowRole;
            if (a.secondsSinceMidnight != b.secondsSinceMidnight) roles << SecondsSinceMidnightRole;
            if (a.durationInSeconds != b.durationInSeconds) roles << DurationInSecondsRole;
            if (a.event != b.event) roles << EventRole;
            return roles;
        });
    if (count() != before) emit countChanged();
}

QVariantMap DsEventListModel::get(int row) const {
    if (row < 0 || row >= m_rows.size()) return {};
    QVariantMap result;
    const auto  names = roleNames();
    for (auto it = names.cbegin(); it != names.cend(); ++it)
        result.insert(QString::fromUtf8(it.value()), value(m_rows[row], it.key()));
    return result;
}

int DsEventListModel::rowCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : count();
}

QVariant DsEventListModel::data(const QModelIndex& index, int role) const {
    if (!checkIndex(index, CheckIndexOption::IndexIsValid | CheckIndexOption::ParentIsInvalid)) return {};
    return value(m_rows[index.row()], role);
}

QHash<int, QByteArray> DsEventListModel::roleNames() const {
    return {{UidRole, "uid"},
            {TypeRole, "type"},
            {TitleRole, "title"},
            {StartRole, "start"},
            {EndRole, "end"},
            {DaysRole, "days"},
            {OrderRole, "order"},
            {IsNowRole, "isNow"},
            {SecondsSinceMidnightRole, "secondsSinceMidnight"},
            {DurationInSecondsRole, "durationInSeconds"},
            {EventRole, "event"}};
}

QVariant DsEventListModel::value(const Row& row, int role) {
    switch (role) {
    case UidRole: return row.uid;
    case TypeRole: return row.type;
    case TitleRole: return row.title;
    case StartRole: return row.start;
    case EndRole: return row.end;
    case DaysRole: return row.days;
    case OrderRole: return row.order;
    case IsNowRole: return row.isNow;
    case SecondsSinceMidnightRole: return row.secondsSinceMidnight;
    case DurationInSecondsRole: return row.durationInSeconds;
    case EventRole: return QVariant::fromValue(row.event);
    default: return {};
    }
}

} // namespace dsqt::model
