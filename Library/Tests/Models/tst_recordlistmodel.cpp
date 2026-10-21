#include "model/dsRecordListModel.h"

#include <QAbstractItemModelTester>
#include <QSignalSpy>
#include <QTest>

#include <memory>

using dsqt::bridge::DatabaseRecord;
using dsqt::bridge::DatabaseRecordList;
using dsqt::model::DsRecordListModel;

namespace {

DatabaseRecord record(const QString& uid, const QString& title, double duration = 10.0) {
    return DatabaseRecord(QVariantHash{{"uid", uid}, {"record_name", title}, {"duration", duration}});
}

/// Applies every row signal of the model to its own list of uids, the way a view does.
class ShadowView : public QObject {
  public:
    explicit ShadowView(QAbstractItemModel* model) {
        auto uidAt = [model](int row) { return model->index(row, 0).data(DsRecordListModel::UidRole).toString(); };
        connect(model, &QAbstractItemModel::rowsInserted, this, [this, uidAt](const QModelIndex&, int first, int last) {
            for (int row = first; row <= last; ++row)
                uids.insert(row, uidAt(row));
        });
        connect(model, &QAbstractItemModel::rowsRemoved, this,
                [this](const QModelIndex&, int first, int last) { uids.remove(first, last - first + 1); });
        connect(model, &QAbstractItemModel::rowsMoved, this,
                [this](const QModelIndex&, int first, int, const QModelIndex&, int destination) {
                    uids.move(first, destination > first ? destination - 1 : destination);
                });
        connect(model, &QAbstractItemModel::modelReset, this, [this, model, uidAt] {
            uids.clear();
            for (int row = 0; row < model->rowCount(); ++row)
                uids.append(uidAt(row));
        });
    }
    QStringList uids;
};

QStringList uidsOf(const DatabaseRecordList& records) {
    QStringList result;
    for (const auto& r : records)
        result.append(r.uid());
    return result;
}

} // namespace

class RecordListModelTest : public QObject {
    Q_OBJECT

  private slots:
    void init();
    void cleanup();

    void roles();
    void fields_ignoreReservedAndDuplicates();
    void data();
    void get();
    void count();
    void diff_byUid();
    void changedField_onlyItsRoles();
    void unchanged_emitsNothing();
    void sameRecordTwice();
    void setFields_resets();

  private:
    void apply(const DatabaseRecordList& records);

    std::unique_ptr<DsRecordListModel>        m_model;
    std::unique_ptr<QAbstractItemModelTester> m_tester;
    std::unique_ptr<ShadowView>               m_view;
};

void RecordListModelTest::init() {
    m_model  = std::make_unique<DsRecordListModel>(QStringList{"record_name", "duration"});
    m_tester = std::make_unique<QAbstractItemModelTester>(m_model.get(),
                                                          QAbstractItemModelTester::FailureReportingMode::QtTest);
    m_view   = std::make_unique<ShadowView>(m_model.get());
}

void RecordListModelTest::cleanup() {
    m_view.reset();
    m_tester.reset();
    m_model.reset();
}

void RecordListModelTest::apply(const DatabaseRecordList& records) {
    m_model->setRecords(records);
    QCOMPARE(uidsOf(m_model->records()), uidsOf(records));
    QCOMPARE(m_model->records(), records);
    QCOMPARE(m_view->uids, uidsOf(records));
}

void RecordListModelTest::roles() {
    const auto names = m_model->roleNames();
    QCOMPARE(names.value(DsRecordListModel::UidRole), QByteArray("uid"));
    QCOMPARE(names.value(DsRecordListModel::RecordRole), QByteArray("record"));
    QCOMPARE(names.value(DsRecordListModel::FirstFieldRole), QByteArray("record_name"));
    QCOMPARE(names.value(DsRecordListModel::FirstFieldRole + 1), QByteArray("duration"));
    QCOMPARE(names.size(), 4);
}

void RecordListModelTest::fields_ignoreReservedAndDuplicates() {
    m_model->setFields({"uid", "title", "record", "title", "", "media"});
    QCOMPARE(m_model->fields(), (QStringList{"title", "media"}));
}

void RecordListModelTest::data() {
    apply({record("a", "First", 5), record("b", "Second")});
    const QModelIndex first = m_model->index(0, 0);
    QCOMPARE(first.data(DsRecordListModel::UidRole).toString(), QString("a"));
    QCOMPARE(first.data(DsRecordListModel::FirstFieldRole).toString(), QString("First"));
    QCOMPARE(first.data(DsRecordListModel::FirstFieldRole + 1).toDouble(), 5.0);
    const QVariantHash whole = first.data(DsRecordListModel::RecordRole).toHash();
    QCOMPARE(whole.value("record_name").toString(), QString("First"));
    QVERIFY(!first.data(Qt::DisplayRole).isValid());
}

void RecordListModelTest::get() {
    apply({record("a", "First")});
    const QVariantMap map = m_model->get(0);
    QCOMPARE(map.value("uid").toString(), QString("a"));
    QCOMPARE(map.value("record_name").toString(), QString("First"));
    QCOMPARE(map.value("record").toHash().value("uid").toString(), QString("a"));
    QVERIFY(m_model->get(1).isEmpty());
    QVERIFY(m_model->get(-1).isEmpty());
}

void RecordListModelTest::count() {
    QSignalSpy spy(m_model.get(), &DsRecordListModel::countChanged);
    apply({record("a", "A"), record("b", "B")});
    QCOMPARE(m_model->count(), 2);
    QCOMPARE(spy.count(), 1);
    apply({record("b", "B"), record("a", "A")}); // Same count: no signal.
    QCOMPARE(spy.count(), 1);
    apply({});
    QCOMPARE(m_model->count(), 0);
    QCOMPARE(spy.count(), 2);
}

void RecordListModelTest::diff_byUid() {
    apply({record("a", "A"), record("b", "B"), record("c", "C"), record("d", "D")});
    QSignalSpy resets(m_model.get(), &QAbstractItemModel::modelReset);
    QSignalSpy moves(m_model.get(), &QAbstractItemModel::rowsMoved);
    apply({record("d", "D"), record("b", "B"), record("x", "X"), record("a", "A")});
    QCOMPARE(resets.count(), 0);
    QVERIFY(moves.count() <= 2);
}

void RecordListModelTest::changedField_onlyItsRoles() {
    apply({record("a", "A", 10), record("b", "B", 10)});
    QSignalSpy spy(m_model.get(), &QAbstractItemModel::dataChanged);
    apply({record("a", "A", 20), record("b", "B", 10)});
    QCOMPARE(spy.count(), 1);
    QCOMPARE(spy.first().at(0).toModelIndex().row(), 0);
    const auto roles = spy.first().at(2).value<QList<int>>();
    QVERIFY(roles.contains(DsRecordListModel::RecordRole));
    QVERIFY(roles.contains(DsRecordListModel::FirstFieldRole + 1));     // duration
    QVERIFY(!roles.contains(DsRecordListModel::FirstFieldRole));        // record_name did not change
    QCOMPARE(m_model->index(0, 0).data(DsRecordListModel::FirstFieldRole + 1).toDouble(), 20.0);

    // A change in a field that is not a role still updates the record role.
    DatabaseRecord changed = record("b", "B", 10);
    changed.insert("other", 1);
    spy.clear();
    apply({record("a", "A", 20), changed});
    QCOMPARE(spy.count(), 1);
    QCOMPARE(spy.first().at(2).value<QList<int>>(), QList<int>{DsRecordListModel::RecordRole});
}

void RecordListModelTest::unchanged_emitsNothing() {
    apply({record("a", "A"), record("b", "B")});
    QSignalSpy changes(m_model.get(), &QAbstractItemModel::dataChanged);
    QSignalSpy inserts(m_model.get(), &QAbstractItemModel::rowsInserted);
    QSignalSpy removes(m_model.get(), &QAbstractItemModel::rowsRemoved);
    QSignalSpy moves(m_model.get(), &QAbstractItemModel::rowsMoved);
    apply({record("a", "A"), record("b", "B")});
    QCOMPARE(changes.count() + inserts.count() + removes.count() + moves.count(), 0);
}

void RecordListModelTest::sameRecordTwice() {
    // A playlist can contain the same record twice.
    apply({record("a", "A"), record("b", "B"), record("a", "A")});
    apply({record("a", "A"), record("a", "A")});
    apply({record("b", "B"), record("a", "A"), record("b", "B"), record("a", "A")});
}

void RecordListModelTest::setFields_resets() {
    apply({record("a", "A")});
    QSignalSpy resets(m_model.get(), &QAbstractItemModel::modelReset);
    QSignalSpy fields(m_model.get(), &DsRecordListModel::fieldsChanged);
    m_model->setFields({"duration"});
    QCOMPARE(resets.count(), 1);
    QCOMPARE(fields.count(), 1);
    QCOMPARE(m_model->roleNames().value(DsRecordListModel::FirstFieldRole), QByteArray("duration"));
    m_model->setFields({"duration"}); // Same fields: nothing happens.
    QCOMPARE(resets.count(), 1);
    QCOMPARE(m_view->uids, QStringList{"a"});
}

QTEST_GUILESS_MAIN(RecordListModelTest)
#include "tst_recordlistmodel.moc"
