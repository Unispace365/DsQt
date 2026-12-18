#include <QElapsedTimer>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include "model/dsQmlTextFileModel.h"

using dsqt::model::DsQmlTextFileModel;

namespace {

void writeFile(const QString& path, const QByteArray& data, QIODevice::OpenMode mode = QIODevice::WriteOnly) {
    QFile file(path);
    QVERIFY(file.open(mode));
    QCOMPARE(file.write(data), data.size());
}

QString rowText(const DsQmlTextFileModel& model, int row) {
    return model.data(model.index(row, 0)).toString();
}

int rowLevel(const DsQmlTextFileModel& model, int row) {
    return model.data(model.index(row, 0), DsQmlTextFileModel::LevelRole).toInt();
}

// Sets the file and waits for the worker thread to finish reading it.
bool load(DsQmlTextFileModel& model, const QString& path) {
    model.setFile(path);
    return QTest::qWaitFor([&] { return !model.loading(); }, 10000);
}

} // namespace

class DsTextFileModelTest : public QObject {
    Q_OBJECT

  private slots:
    void levelOf_data();
    void levelOf();

    void load_keepsLastLines();
    void load_stripsCarriageReturnsAndBom();
    void load_missingFile();
    void poll_appendsCompleteLinesOnly();
    void poll_reloadsWhenFileShrinks();
    void poll_trimsOldLines();

    void filter_levels();
    void filter_matchesOnly();
    void findNext_wrapsAround();
    void textBetween_spansRowsAndSkipsHidden();

    void largeFile_loadsWithoutBlocking();
};

void DsTextFileModelTest::levelOf_data() {
    QTest::addColumn<QString>("line");
    QTest::addColumn<int>("previous");
    QTest::addColumn<int>("expected");

    const int D = DsQmlTextFileModel::Debug, I = DsQmlTextFileModel::Info, W = DsQmlTextFileModel::Warning,
              E = DsQmlTextFileModel::Error;

    // DsQt (QtLogger): the debug letter is a space.
    QTest::newRow("dsqt debug") << "30.11.2026 16:37:57   [engine] connecting" << I << D;
    QTest::newRow("dsqt info") << "30.11.2026 16:37:57 I [engine] connecting" << D << I;
    QTest::newRow("dsqt warning") << "30.11.2026 16:37:57 W something" << I << W;
    QTest::newRow("dsqt critical") << "30.11.2026 16:37:57 E something" << I << E;
    QTest::newRow("dsqt fatal") << "30.11.2026 16:37:57 F something" << I << E;
    QTest::newRow("dsqt millis") << "30.11.2026 16:37:57.123 W something" << I << W;

    // BridgeSync (spdlog).
    QTest::newRow("spdlog info") << "[2026-11-25 16:48:27.799] [bridge::sync] [info] Sync Stopping" << E << I;
    QTest::newRow("spdlog warning") << "[2026-11-25 16:48:27.799] [bridge::sync] [warning] Disconnecting" << I << W;
    QTest::newRow("spdlog debug") << "[2026-11-25 16:48:27.799] [bridge::sync] [debug] Removed" << I << D;
    QTest::newRow("spdlog error") << "[2026-11-25 16:48:27.799] [bridge::sync] [error] Failed" << I << E;
    QTest::newRow("spdlog no logger") << "[2026-11-25 16:48:27.799] [critical] Failed" << I << E;

    // DsAppHost (log4net).
    QTest::newRow("log4net info") << "[DSAppHostLib.HostedApp] INFO  2026-11-19 07:08:12 - Running checks" << E << I;
    QTest::newRow("log4net warn") << "[DSAppHostLib.HostedApp] WARN  2026-11-19 07:08:12 - Slow" << I << W;
    QTest::newRow("log4net error") << "[DSAppHostLib.HostedApp] ERROR 2026-11-19 07:08:12 - Failed" << I << E;
    QTest::newRow("log4net debug") << "[DSAppHostLib.HostedApp] DEBUG 2026-11-19 07:08:12 - Detail" << I << D;

    // Other formats with a level word near the start.
    QTest::newRow("generic") << "2026-11-19 07:08:12 ERROR something" << I << E;

    // Lines without a header continue the line above.
    QTest::newRow("continuation") << "Load Settings >>>>>>>>" << W << W;
    QTest::newRow("indented") << "    at Foo.Bar()" << E << E;
    QTest::newRow("empty") << "" << D << D;
    QTest::newRow("word later in line") << "[engine] nothing went wrong at all, but an ERROR shows up late" << W << W;
}

void DsTextFileModelTest::levelOf() {
    QFETCH(QString, line);
    QFETCH(int, previous);
    QFETCH(int, expected);
    QCOMPARE(int(DsQmlTextFileModel::levelOf(line, DsQmlTextFileModel::Level(previous))), expected);
}

void DsTextFileModelTest::load_keepsLastLines() {
    QTemporaryDir dir;
    const QString path = dir.filePath("log.txt");
    QByteArray    data;
    for (int i = 0; i < 100; ++i) data += "line " + QByteArray::number(i) + "\n";
    writeFile(path, data);

    DsQmlTextFileModel model;
    model.setMaximumLineCount(10);
    QVERIFY(load(model, path));
    QVERIFY(model.fileExists());
    QCOMPARE(model.rowCount(), 10);
    QCOMPARE(rowText(model, 0), "line 90");
    QCOMPARE(rowText(model, 9), "line 99");
}

void DsTextFileModelTest::load_stripsCarriageReturnsAndBom() {
    QTemporaryDir dir;
    const QString path = dir.filePath("log.txt");
    writeFile(path, "\xEF\xBB\xBF" "first\r\nsecond\r\npartial");

    DsQmlTextFileModel model;
    QVERIFY(load(model, path));
    QCOMPARE(model.rowCount(), 2);
    QCOMPARE(rowText(model, 0), "first");
    QCOMPARE(rowText(model, 1), "second");
}

void DsTextFileModelTest::load_missingFile() {
    QTemporaryDir dir;
    DsQmlTextFileModel model;
    QVERIFY(load(model, dir.filePath("missing.txt")));
    QVERIFY(!model.fileExists());
    QCOMPARE(model.rowCount(), 0);

    // The file appearing later is picked up.
    writeFile(dir.filePath("missing.txt"), "hello\n");
    QTRY_COMPARE_WITH_TIMEOUT(model.rowCount(), 1, 5000);
    QVERIFY(model.fileExists());
}

void DsTextFileModelTest::poll_appendsCompleteLinesOnly() {
    QTemporaryDir dir;
    const QString path = dir.filePath("log.txt");
    writeFile(path, "one\n");

    DsQmlTextFileModel model;
    QVERIFY(load(model, path));
    QCOMPARE(model.rowCount(), 1);

    writeFile(path, "two\nthr", QIODevice::Append);
    QTRY_COMPARE_WITH_TIMEOUT(model.rowCount(), 2, 5000);
    QTest::qWait(700);
    QCOMPARE(model.rowCount(), 2);

    writeFile(path, "ee\n", QIODevice::Append);
    QTRY_COMPARE_WITH_TIMEOUT(model.rowCount(), 3, 5000);
    QCOMPARE(rowText(model, 2), "three");
}

void DsTextFileModelTest::poll_reloadsWhenFileShrinks() {
    QTemporaryDir dir;
    const QString path = dir.filePath("log.txt");
    writeFile(path, "a long first line\nanother line\n");

    DsQmlTextFileModel model;
    QVERIFY(load(model, path));
    QCOMPARE(model.rowCount(), 2);

    writeFile(path, "new\n");
    QTRY_VERIFY_WITH_TIMEOUT(model.rowCount() == 1 && !model.loading(), 5000);
    QCOMPARE(rowText(model, 0), "new");
}

void DsTextFileModelTest::poll_trimsOldLines() {
    QTemporaryDir dir;
    const QString path = dir.filePath("log.txt");
    writeFile(path, "30.11.2026 16:37:57 W w0\n30.11.2026 16:37:57 I i1\n30.11.2026 16:37:57 I i2\n");

    DsQmlTextFileModel model;
    model.setMaximumLineCount(3);
    QVERIFY(load(model, path));
    const int firstId = model.lineIdAt(0);

    writeFile(path, "30.11.2026 16:37:57 E e3\n30.11.2026 16:37:57 I i4\n", QIODevice::Append);
    QTRY_COMPARE_WITH_TIMEOUT(rowText(model, 2), QStringLiteral("30.11.2026 16:37:57 I i4"), 5000);
    QCOMPARE(model.rowCount(), 3);
    QCOMPARE(model.lineCount(), 3);
    QCOMPARE(model.lineIdAt(0), firstId + 2);
    QCOMPARE(model.levelCounts(), (QList<int>{0, 2, 0, 1}));
}

void DsTextFileModelTest::filter_levels() {
    QTemporaryDir dir;
    const QString path = dir.filePath("log.txt");
    writeFile(path, "30.11.2026 16:37:57   debug\n"
                    "30.11.2026 16:37:57 I info\n"
                    "30.11.2026 16:37:57 W warning\n"
                    "  continued warning\n"
                    "30.11.2026 16:37:57 E error\n");

    DsQmlTextFileModel model;
    QVERIFY(load(model, path));
    QCOMPARE(model.levelCounts(), (QList<int>{1, 1, 2, 1}));
    QCOMPARE(rowLevel(model, 3), int(DsQmlTextFileModel::Warning));

    model.setLevels(DsQmlTextFileModel::Warning | DsQmlTextFileModel::Error);
    QCOMPARE(model.rowCount(), 3);
    QCOMPARE(rowText(model, 1), "  continued warning");

    // New lines respect the filter.
    writeFile(path, "30.11.2026 16:37:57 I more info\n30.11.2026 16:37:57 E more error\n", QIODevice::Append);
    QTRY_COMPARE_WITH_TIMEOUT(model.lineCount(), 7, 5000);
    QCOMPARE(model.rowCount(), 4);
    QCOMPARE(rowText(model, 3), "30.11.2026 16:37:57 E more error");
}

void DsTextFileModelTest::filter_matchesOnly() {
    QTemporaryDir dir;
    const QString path = dir.filePath("log.txt");
    writeFile(path, "alpha\nBeta\ngamma beta\ndelta\n");

    DsQmlTextFileModel model;
    QVERIFY(load(model, path));

    model.setSearchText("beta");
    QCOMPARE(model.rowCount(), 4);
    QCOMPARE(model.matchCount(), 2);

    model.setCaseSensitive(true);
    QCOMPARE(model.matchCount(), 1);

    model.setMatchesOnly(true);
    QCOMPARE(model.rowCount(), 1);
    QCOMPARE(rowText(model, 0), "gamma beta");

    model.setSearchText("");
    QCOMPARE(model.rowCount(), 4);
}

void DsTextFileModelTest::findNext_wrapsAround() {
    QTemporaryDir dir;
    const QString path = dir.filePath("log.txt");
    writeFile(path, "x\nhit\ny\nhit\nz\n");

    DsQmlTextFileModel model;
    QVERIFY(load(model, path));
    QCOMPARE(model.findNext(0), -1);

    model.setSearchText("hit");
    QCOMPARE(model.findNext(-1), 1);
    QCOMPARE(model.findNext(1), 3);
    QCOMPARE(model.findNext(3), 1);
    QCOMPARE(model.findNext(1, true), 3);
    QCOMPARE(model.findNext(-1, true), 3);

    QCOMPARE(model.matchOrdinal(1), 1);
    QCOMPARE(model.matchOrdinal(3), 2);
    QCOMPARE(model.matchOrdinal(2), 0);
}

void DsTextFileModelTest::textBetween_spansRowsAndSkipsHidden() {
    QTemporaryDir dir;
    const QString path = dir.filePath("log.txt");
    writeFile(path, "30.11.2026 16:37:57 I first\n"
                    "30.11.2026 16:37:57   hidden\n"
                    "30.11.2026 16:37:57 I third\n");

    DsQmlTextFileModel model;
    QVERIFY(load(model, path));
    const int first = model.lineIdAt(0);
    const int third = model.lineIdAt(2);

    QCOMPARE(model.textBetween(first, 22, first, 27), "first");
    // Either order, end column exclusive and clamped.
    QCOMPARE(model.textBetween(third, 3, first, 22), "first\n30.11.2026 16:37:57   hidden\n30.");
    QCOMPARE(model.textBetween(first, 22, third, 1000).count('\n'), 2);

    model.setLevels(DsQmlTextFileModel::Info);
    QCOMPARE(model.textBetween(first, 22, third, 3), "first\n30.");
    QCOMPARE(model.allText(), "30.11.2026 16:37:57 I first\n30.11.2026 16:37:57 I third");
    QCOMPARE(model.rowForLineId(first + 1), 1);
}

void DsTextFileModelTest::largeFile_loadsWithoutBlocking() {
    QTemporaryDir dir;
    const QString path = dir.filePath("big.log");
    {
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        const QByteArray info = "30.11.2026 16:37:57 I [bridge.sync] Synchronising a record with a fairly long message\n";
        const QByteArray warn = "30.11.2026 16:37:57 W [bridge.sync] Something to look at, needle in here\n";
        for (int i = 0; i < 150000; ++i) file.write(i % 100 == 0 ? warn : info);
        QVERIFY(file.size() > 10 * 1024 * 1024);
    }

    DsQmlTextFileModel model;
    model.setMaximumLineCount(200000);

    // setFile() hands the read to a worker thread and returns at once.
    QElapsedTimer timer;
    timer.start();
    model.setFile(path);
    QVERIFY2(timer.elapsed() < 100, qPrintable(QString("setFile took %1 ms").arg(timer.elapsed())));
    QVERIFY(model.loading());
    QVERIFY(QTest::qWaitFor([&] { return !model.loading(); }, 20000));
    QCOMPARE(model.rowCount(), 150000);
    qInfo() << "load took" << timer.elapsed() << "ms";

    // Filtering and searching the whole log stays well within a frame or two.
    timer.restart();
    model.setLevels(DsQmlTextFileModel::Warning);
    QCOMPARE(model.rowCount(), 1500);
    model.setLevels(DsQmlTextFileModel::AllLevels);
    model.setSearchText("needle");
    QCOMPARE(model.matchCount(), 1500);
    QCOMPARE(model.findNext(149999), 0);
    const qint64 filterMs = timer.elapsed();
    qInfo() << "filter and search took" << filterMs << "ms";
#ifdef QT_NO_DEBUG
    const qint64 limitMs = 500;
#else
    const qint64 limitMs = 5000; // Debug containers are many times slower.
#endif
    QVERIFY2(filterMs < limitMs, qPrintable(QString("filter and search took %1 ms").arg(filterMs)));
}

QTEST_GUILESS_MAIN(DsTextFileModelTest)
#include "tst_dstextfilemodeltest.moc"
