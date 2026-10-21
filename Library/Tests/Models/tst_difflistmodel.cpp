#include "model/dsDiffListModel.h"

#include <QAbstractItemModelTester>
#include <QElapsedTimer>
#include <QRandomGenerator>
#include <QSignalSpy>
#include <QTest>

#include <algorithm>
#include <memory>

using dsqt::model::DiffListModel;

namespace {

struct Row {
    QString key;
    QString value;
    bool    operator==(const Row&) const = default;
};

/// The smallest possible DiffListModel: rows with a key and a value.
class TestModel : public DiffListModel {
    Q_OBJECT
  public:
    enum Role { KeyRole = Qt::UserRole + 1, ValueRole };

    using DiffListModel::DiffListModel;

    int rowCount(const QModelIndex& parent = {}) const override { return parent.isValid() ? 0 : int(m_rows.size()); }

    QVariant data(const QModelIndex& index, int role) const override {
        if (!checkIndex(index, CheckIndexOption::IndexIsValid)) return {};
        const Row& row = m_rows[index.row()];
        if (role == KeyRole) return row.key;
        if (role == ValueRole || role == Qt::DisplayRole) return row.value;
        return {};
    }

    QHash<int, QByteArray> roleNames() const override { return {{KeyRole, "key"}, {ValueRole, "value"}}; }

    void setRows(const QList<Row>& rows) {
        applyDiff(m_rows, rows, [](const Row& r) { return r.key; },
                  [](const Row& a, const Row& b) { return a.value == b.value ? QList<int>{} : QList<int>{ValueRole}; });
    }

    const QList<Row>& rows() const { return m_rows; }

  private:
    QList<Row> m_rows;
};

/// Applies every signal of the model to its own copy of the rows, the way a view does. If the signals describe the
/// change correctly, the copy always equals the model.
class ShadowView : public QObject {
  public:
    explicit ShadowView(TestModel* model)
        : m_model(model) {
        connect(model, &QAbstractItemModel::rowsInserted, this, [this](const QModelIndex&, int first, int last) {
            for (int row = first; row <= last; ++row)
                rows.insert(row, read(row));
            ++inserts;
        });
        connect(model, &QAbstractItemModel::rowsRemoved, this, [this](const QModelIndex&, int first, int last) {
            rows.remove(first, last - first + 1);
            ++removes;
        });
        connect(model, &QAbstractItemModel::rowsMoved, this,
                [this](const QModelIndex&, int first, int last, const QModelIndex&, int destination) {
                    QCOMPARE(first, last); // DiffListModel moves one row at a time.
                    rows.move(first, destination > first ? destination - 1 : destination);
                    ++moves;
                });
        connect(model, &QAbstractItemModel::dataChanged, this,
                [this](const QModelIndex& topLeft, const QModelIndex& bottomRight) {
                    for (int row = topLeft.row(); row <= bottomRight.row(); ++row)
                        rows[row] = read(row);
                    ++changes;
                });
        connect(model, &QAbstractItemModel::modelReset, this, [this] { ++resets; });
    }

    void resetCounters() { inserts = removes = moves = changes = resets = 0; }

    QList<Row> rows;
    int        inserts = 0, removes = 0, moves = 0, changes = 0, resets = 0;

  private:
    Row read(int row) const {
        const QModelIndex index = m_model->index(row);
        return {index.data(TestModel::KeyRole).toString(), index.data(TestModel::ValueRole).toString()};
    }
    TestModel* m_model;
};

/// Rows with the given keys; every value is "v".
QList<Row> rowsFor(const QString& keys, const QString& value = QStringLiteral("v")) {
    QList<Row> result;
    for (const QChar c : keys)
        result.append({QString(c), value});
    return result;
}

} // namespace

class DiffListModelTest : public QObject {
    Q_OBJECT

  private slots:
    void init();
    void cleanup();

    void populate();
    void unchanged_emitsNothing();
    void clear();
    void insertRun_isOneSignal();
    void removeRun_isOneSignal();
    void removeScattered();
    void moveOneRowForward();
    void moveOneRowBack_isOneMove();
    void reverse_movesAllButOne();
    void changedValue_onlyDataChanged();
    void duplicateKeys_data();
    void duplicateKeys();
    void mixed_data();
    void mixed();
    void random();
    void large();

  private:
    /// Applies `next`, then checks that the model and the shadow view both equal `next`.
    void apply(const QList<Row>& next);

    std::unique_ptr<TestModel>                m_model;
    std::unique_ptr<QAbstractItemModelTester> m_tester;
    std::unique_ptr<ShadowView>               m_view;
};

void DiffListModelTest::init() {
    m_model  = std::make_unique<TestModel>();
    m_tester = std::make_unique<QAbstractItemModelTester>(m_model.get(),
                                                          QAbstractItemModelTester::FailureReportingMode::QtTest);
    m_view   = std::make_unique<ShadowView>(m_model.get());
}

void DiffListModelTest::cleanup() {
    m_view.reset();
    m_tester.reset();
    m_model.reset();
}

void DiffListModelTest::apply(const QList<Row>& next) {
    m_view->resetCounters();
    m_model->setRows(next);
    QCOMPARE(m_model->rows(), next);
    QCOMPARE(m_view->rows, next);
    QCOMPARE(m_view->resets, 0);
}

void DiffListModelTest::populate() {
    apply(rowsFor("abcde"));
    QCOMPARE(m_view->inserts, 1);
}

void DiffListModelTest::unchanged_emitsNothing() {
    apply(rowsFor("abcde"));
    apply(rowsFor("abcde"));
    QCOMPARE(m_view->inserts + m_view->removes + m_view->moves + m_view->changes, 0);
}

void DiffListModelTest::clear() {
    apply(rowsFor("abcde"));
    apply({});
    QCOMPARE(m_view->removes, 1);
}

void DiffListModelTest::insertRun_isOneSignal() {
    apply(rowsFor("ae"));
    apply(rowsFor("abcde"));
    QCOMPARE(m_view->inserts, 1);
    QCOMPARE(m_view->moves, 0);
}

void DiffListModelTest::removeRun_isOneSignal() {
    apply(rowsFor("abcde"));
    apply(rowsFor("ae"));
    QCOMPARE(m_view->removes, 1);
    QCOMPARE(m_view->moves, 0);
}

void DiffListModelTest::removeScattered() {
    apply(rowsFor("abcdefg"));
    apply(rowsFor("bdf"));
    QCOMPARE(m_view->removes, 4);
    QCOMPARE(m_view->moves, 0);
}

void DiffListModelTest::moveOneRowForward() {
    apply(rowsFor("abcde"));
    apply(rowsFor("eabcd"));
    QCOMPARE(m_view->moves, 1);
}

void DiffListModelTest::moveOneRowBack_isOneMove() {
    // Pulling every row forward would take four moves; only "a" has to move.
    apply(rowsFor("abcde"));
    apply(rowsFor("bcdea"));
    QCOMPARE(m_view->moves, 1);
}

void DiffListModelTest::reverse_movesAllButOne() {
    apply(rowsFor("abcdef"));
    apply(rowsFor("fedcba"));
    QCOMPARE(m_view->moves, 5);
    QCOMPARE(m_view->inserts + m_view->removes, 0);
}

void DiffListModelTest::changedValue_onlyDataChanged() {
    apply(rowsFor("abc"));
    QList<Row> next = rowsFor("abc");
    next[1].value   = "changed";
    QSignalSpy spy(m_model.get(), &QAbstractItemModel::dataChanged);
    apply(next);
    QCOMPARE(m_view->changes, 1);
    QCOMPARE(m_view->inserts + m_view->removes + m_view->moves, 0);
    QCOMPARE(spy.first().at(0).toModelIndex().row(), 1);
    QCOMPARE(spy.first().at(2).value<QList<int>>(), QList<int>{TestModel::ValueRole});
}

void DiffListModelTest::duplicateKeys_data() {
    QTest::addColumn<QString>("from");
    QTest::addColumn<QString>("to");
    QTest::newRow("same") << "aab" << "aab";
    QTest::newRow("add a duplicate") << "ab" << "aab";
    QTest::newRow("remove a duplicate") << "aab" << "ab";
    QTest::newRow("duplicates around others") << "abab" << "baba";
    QTest::newRow("all the same") << "aaaa" << "aa";
    QTest::newRow("grow") << "a" << "aaaaa";
}

void DiffListModelTest::duplicateKeys() {
    QFETCH(QString, from);
    QFETCH(QString, to);
    apply(rowsFor(from));
    apply(rowsFor(to, "w")); // Different values, so every kept row also gets a dataChanged.
}

void DiffListModelTest::mixed_data() {
    QTest::addColumn<QString>("from");
    QTest::addColumn<QString>("to");
    QTest::newRow("insert, remove and move") << "abcdef" << "xbfdyc";
    QTest::newRow("everything new") << "abc" << "xyz";
    QTest::newRow("interleave") << "aceg" << "abcdefgh";
    QTest::newRow("rotate") << "abcdefgh" << "efghabcd";
    QTest::newRow("swap ends") << "abcdefgh" << "hbcdefga";
}

void DiffListModelTest::mixed() {
    QFETCH(QString, from);
    QFETCH(QString, to);
    apply(rowsFor(from));
    apply(rowsFor(to));
}

void DiffListModelTest::random() {
    // Keys from a small alphabet, so lists contain duplicates, inserts, removals and moves.
    QRandomGenerator rng(20261021);
    auto             randomRows = [&rng] {
        QList<Row> rows;
        const int  size = rng.bounded(0, 25);
        for (int i = 0; i < size; ++i)
            rows.append({QString(QChar('a' + rng.bounded(0, 12))), QString::number(rng.bounded(0, 3))});
        return rows;
    };
    for (int round = 0; round < 2000; ++round) {
        apply(randomRows());
        if (QTest::currentTestFailed()) {
            qWarning() << "failed in round" << round;
            return;
        }
    }
}

void DiffListModelTest::large() {
    // 2000 unique rows: shuffle, then drop and add some. Mainly guards against quadratic matching. (Most of the time
    // here is QAbstractItemModelTester, which checks the whole model after every signal.)
    QList<Row> rows;
    for (int i = 0; i < 2000; ++i)
        rows.append({QString::number(i), "v"});
    apply(rows);

    QRandomGenerator rng(42);
    QList<Row>       shuffled = rows;
    std::shuffle(shuffled.begin(), shuffled.end(), rng);
    shuffled.remove(100, 200);
    for (int i = 0; i < 300; ++i)
        shuffled.insert(rng.bounded(0, int(shuffled.size())), {QStringLiteral("new%1").arg(i), "v"});

    QElapsedTimer timer;
    timer.start();
    apply(shuffled);
    qInfo() << "large diff took" << timer.elapsed() << "ms," << m_view->moves << "moves";
}

QTEST_MAIN(DiffListModelTest)
#include "tst_difflistmodel.moc"
