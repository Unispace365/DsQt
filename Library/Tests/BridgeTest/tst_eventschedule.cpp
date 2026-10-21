#include "testHelpers.h"

#include "bridge/dsQmlBridge.h"
#include "model/dsQmlEventSchedule.h"

#include <QAbstractItemModelTester>
#include <QPointer>
#include <QSignalSpy>
#include <QTest>

#include <memory>

namespace dsqt::bridge {
/// Friend of DsQmlBridge: publishes a database without running the SQL queries.
struct DsQmlBridgeTestAccess {
    static void setDatabase(DatabaseContent content) { DsQmlBridge::instance().setDatabase(std::move(content)); }
};
} // namespace dsqt::bridge

namespace dsqt::model {

using namespace dsqt::bridge;
using namespace testing;

// Tests for DsEventSchedule (DsQmlEventSchedule): the event objects it hands to QML stay valid and are updated in place,
// and the eventsModel and timelineModel only signal what changed.
//
// The schedule normally updates on every clock tick and on every database change, using the current time. The tests
// switch both off and run update() with a fixed date and time instead (see init() and runUpdate()).
class DsEventScheduleTest : public QObject {
    Q_OBJECT

  private slots:
    void init();
    void cleanup();

    void sameState_keepsObjectsAndSignalsNothing();
    void eventStarts_updatesInPlace();
    void editedTitle_updatesInPlace();
    void removedEvent_isDeleted();
    void newEvent_isAdded();
    void timeline_sameEventTwice();
    void model_eventRole_isTheScheduleObject();

  private:
    void publish(const DatabaseRecordList& events);
    void runUpdate(const QDateTime& at);
    DsQmlEvent* find(const QString& uid) const;
    static QStringList uidsOf(const QList<DsQmlEvent*>& events);
    static QStringList uidsOf(const DsEventListModel* model);

    std::unique_ptr<DsQmlEventSchedule>       m_schedule;
    std::unique_ptr<QAbstractItemModelTester> m_eventsTester;
    std::unique_ptr<QAbstractItemModelTester> m_timelineTester;
};

void DsEventScheduleTest::init() {
    m_schedule = std::make_unique<DsQmlEventSchedule>();
    // Drive the schedule by hand: no clock ticks, no automatic updates on database changes.
    m_schedule->setClock(nullptr);
    QObject::disconnect(&DsQmlBridge::instance(), nullptr, m_schedule.get(), nullptr);

    // Constructing the schedule and switching off its clock already started an update, with the current date. Let it
    // finish, so it cannot be mistaken for one of ours. (update() ignores a request while another one is running.)
    QTRY_VERIFY(m_schedule->m_watcher.isFinished());
    QTest::qWait(50); // Deliver its finished() signal.

    using Mode       = QAbstractItemModelTester::FailureReportingMode;
    m_eventsTester   = std::make_unique<QAbstractItemModelTester>(m_schedule->eventsModel(), Mode::QtTest);
    m_timelineTester = std::make_unique<QAbstractItemModelTester>(m_schedule->timelineModel(), Mode::QtTest);
}

void DsEventScheduleTest::cleanup() {
    m_eventsTester.reset();
    m_timelineTester.reset();
    m_schedule.reset();
    publish({});
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
}

void DsEventScheduleTest::publish(const DatabaseRecordList& events) {
    DatabaseContent content;
    for (const auto& event : events)
        DatabaseContentTestAccess::add(content, event);
    DsQmlBridgeTestAccess::setDatabase(content);
}

void DsEventScheduleTest::runUpdate(const QDateTime& at) {
    QVERIFY2(!m_schedule->m_watcher.isRunning(), "update() would ignore this request");
    // onUpdated() is connected to the watcher before this spy, so it has run when the spy sees the signal.
    QSignalSpy finished(&m_schedule->m_watcher, &QFutureWatcherBase::finished);
    m_schedule->update(at);
    QVERIFY(finished.wait(5000));
}

DsQmlEvent* DsEventScheduleTest::find(const QString& uid) const {
    for (DsQmlEvent* event : m_schedule->m_events)
        if (event->uid() == uid) return event;
    return nullptr;
}

QStringList DsEventScheduleTest::uidsOf(const QList<DsQmlEvent*>& events) {
    QStringList result;
    for (const DsQmlEvent* event : events)
        result.append(event->uid());
    return result;
}

QStringList DsEventScheduleTest::uidsOf(const DsEventListModel* model) {
    QStringList result;
    for (int row = 0; row < model->rowCount(); ++row)
        result.append(model->index(row).data(DsEventListModel::UidRole).toString());
    return result;
}

void DsEventScheduleTest::sameState_keepsObjectsAndSignalsNothing() {
    publish({makeEvent("A", QTime(9, 0), QTime(17, 0)), makeEvent("B", QTime(11, 0), QTime(13, 0))});
    runUpdate(at(10));
    QVERIFY(m_schedule->current());
    QCOMPARE(m_schedule->current()->uid(), QString("A"));
    const QList<DsQmlEvent*> events   = m_schedule->m_events;
    const QList<DsQmlEvent*> timeline = m_schedule->m_timeline;
    DsQmlEvent* const        current  = m_schedule->current();

    QSignalSpy changed(m_schedule.get(), &DsQmlEventSchedule::eventsChanged);
    QSignalSpy modelChanges(m_schedule->eventsModel(), &QAbstractItemModel::dataChanged);
    QSignalSpy timelineChanges(m_schedule->timelineModel(), &QAbstractItemModel::dataChanged);

    // A second later, nothing has changed: the same objects, and no signals at all.
    runUpdate(at(10, 0, 1));
    QCOMPARE(changed.count(), 0);
    QCOMPARE(m_schedule->current(), current);
    QCOMPARE(m_schedule->m_events, events);
    QCOMPARE(m_schedule->m_timeline, timeline);
    QCOMPARE(modelChanges.count(), 0);
    QCOMPARE(timelineChanges.count(), 0);
}

void DsEventScheduleTest::eventStarts_updatesInPlace() {
    publish({makeEvent("A", QTime(9, 0), QTime(17, 0)), makeEvent("B", QTime(11, 0), QTime(13, 0))});
    runUpdate(at(10));
    QPointer<DsQmlEvent> b = find("B");
    QVERIFY(b);
    QVERIFY(!b->isNow());

    QSignalSpy isNow(b.data(), &DsQmlEvent::isNowChanged);
    QSignalSpy changed(m_schedule.get(), &DsQmlEventSchedule::eventsChanged);
    QSignalSpy modelChanges(m_schedule->eventsModel(), &QAbstractItemModel::dataChanged);
    QSignalSpy inserts(m_schedule->eventsModel(), &QAbstractItemModel::rowsInserted);
    QSignalSpy removes(m_schedule->eventsModel(), &QAbstractItemModel::rowsRemoved);

    // At 12:00 B has started and takes priority: it is the same object, now active.
    runUpdate(at(12));
    QVERIFY(b);
    QCOMPARE(m_schedule->current(), b.data());
    QVERIFY(b->isNow());
    QCOMPARE(isNow.count(), 1);
    QCOMPARE(changed.count(), 1);

    // The model follows without recreating rows.
    QCOMPARE(inserts.count() + removes.count(), 0);
    QVERIFY(modelChanges.count() > 0);
    QCOMPARE(uidsOf(m_schedule->eventsModel()), uidsOf(m_schedule->m_events));
    QCOMPARE(m_schedule->eventsModel()->index(0).data(DsEventListModel::IsNowRole).toBool(), true);
}

void DsEventScheduleTest::editedTitle_updatesInPlace() {
    publish({makeEvent("A", QTime(9, 0), QTime(17, 0))});
    runUpdate(at(10));
    QPointer<DsQmlEvent> a = m_schedule->current();
    QVERIFY(a);
    QCOMPARE(a->title(), QString("A"));

    DatabaseRecord renamed = makeEvent("A", QTime(9, 0), QTime(17, 0));
    renamed.insert("record_name", "Renamed");
    publish({renamed});

    QSignalSpy title(a.data(), &DsQmlEvent::titleChanged);
    QSignalSpy changed(m_schedule.get(), &DsQmlEventSchedule::eventsChanged);
    QSignalSpy modelChanges(m_schedule->eventsModel(), &QAbstractItemModel::dataChanged);
    runUpdate(at(10));

    QCOMPARE(m_schedule->current(), a.data());
    QCOMPARE(a->title(), QString("Renamed"));
    QCOMPARE(title.count(), 1);
    QCOMPARE(changed.count(), 1); // An edit is a change, even though nothing else differs.
    QCOMPARE(modelChanges.count(), 1);
    QCOMPARE(modelChanges.first().at(2).value<QList<int>>(), QList<int>{DsEventListModel::TitleRole});
    QCOMPARE(m_schedule->eventsModel()->get(0).value("title").toString(), QString("Renamed"));
}

void DsEventScheduleTest::removedEvent_isDeleted() {
    publish({makeEvent("A", QTime(9, 0), QTime(17, 0)), makeEvent("B", QTime(11, 0), QTime(13, 0))});
    runUpdate(at(10));
    QPointer<DsQmlEvent> a = find("A");
    QPointer<DsQmlEvent> b = find("B");

    QSignalSpy countChanged(m_schedule->eventsModel(), &DsEventListModel::countChanged);
    publish({makeEvent("A", QTime(9, 0), QTime(17, 0))});
    runUpdate(at(10));

    QCOMPARE(uidsOf(m_schedule->m_events), QStringList{"A"});
    QCOMPARE(find("A"), a.data()); // A is kept.
    QCOMPARE(m_schedule->eventsModel()->count(), 1);
    QCOMPARE(countChanged.count(), 1);

    // B is deleted later, so that nothing that still used it this turn breaks.
    QVERIFY(b);
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QVERIFY(!b);
    QVERIFY(a);
}

void DsEventScheduleTest::newEvent_isAdded() {
    publish({makeEvent("A", QTime(9, 0), QTime(17, 0))});
    runUpdate(at(10));
    QPointer<DsQmlEvent> a = find("A");

    QSignalSpy inserts(m_schedule->eventsModel(), &QAbstractItemModel::rowsInserted);
    QSignalSpy changed(m_schedule.get(), &DsQmlEventSchedule::eventsChanged);
    publish({makeEvent("A", QTime(9, 0), QTime(17, 0)), makeEvent("B", QTime(14, 0), QTime(15, 0))});
    runUpdate(at(10));

    QCOMPARE(find("A"), a.data());
    QVERIFY(find("B"));
    QCOMPARE(find("B")->parent(), m_schedule.get());
    QCOMPARE(inserts.count(), 1);
    QCOMPARE(changed.count(), 1);
    QCOMPARE(uidsOf(m_schedule->eventsModel()), uidsOf(m_schedule->m_events));
}

void DsEventScheduleTest::timeline_sameEventTwice() {
    // B interrupts A: the timeline is A, B, A.
    publish({makeEvent("A", QTime(9, 0), QTime(17, 0)), makeEvent("B", QTime(11, 0), QTime(13, 0))});
    runUpdate(at(10));
    const QList<DsQmlEvent*> timeline = m_schedule->m_timeline;
    QCOMPARE(uidsOf(timeline), (QStringList{"A", "B", "A"}));
    QVERIFY(timeline[0] != timeline[2]); // Two slots, two objects.
    QCOMPARE(timeline[0]->start().time(), QTime(9, 0));
    QCOMPARE(timeline[2]->start().time(), QTime(13, 0));

    const DsEventListModel* model = m_schedule->timelineModel();
    QCOMPARE(uidsOf(model), (QStringList{"A", "B", "A"}));
    QCOMPARE(model->index(2).data(DsEventListModel::StartRole).toDateTime().time(), QTime(13, 0));

    // Later the same day the timeline is the same: same objects, both A slots matched to their own object.
    QSignalSpy changes(model, &QAbstractItemModel::dataChanged);
    runUpdate(at(15));
    QCOMPARE(m_schedule->m_timeline, timeline);
    QCOMPARE(changes.count(), 0);
}

void DsEventScheduleTest::model_eventRole_isTheScheduleObject() {
    publish({makeEvent("A", QTime(9, 0), QTime(17, 0)), makeEvent("B", QTime(11, 0), QTime(13, 0))});
    runUpdate(at(12));
    const DsEventListModel* model = m_schedule->eventsModel();
    for (int row = 0; row < model->rowCount(); ++row) {
        QCOMPARE(model->index(row).data(DsEventListModel::EventRole).value<DsQmlEvent*>(), m_schedule->m_events[row]);
        QCOMPARE(model->index(row).data(DsEventListModel::TitleRole).toString(), m_schedule->m_events[row]->title());
    }
    QCOMPARE(model->get(0).value("event").value<DsQmlEvent*>(), m_schedule->current());
}

} // namespace dsqt::model

QTEST_MAIN(dsqt::model::DsEventScheduleTest)
#include "tst_eventschedule.moc"
