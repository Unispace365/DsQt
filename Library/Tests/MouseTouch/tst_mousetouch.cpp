#include <QtTest>
#include <QQuickWindow>
#include <QQuickItem>
#include <QtQml/qqmlextensionplugin.h>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QTouchEvent>
#include <ui/dsQmlMouseTouch.h>
#include <memory>

Q_IMPORT_QML_PLUGIN(Dsqt_CorePlugin)

class TouchRecorder : public QObject {
public:
    QList<QList<QEventPoint>> packets;
    int cancels = 0;
    bool eventFilter(QObject *, QEvent *event) override {
        if (event->type() == QEvent::TouchBegin || event->type() == QEvent::TouchUpdate || event->type() == QEvent::TouchEnd)
            packets.append(static_cast<QTouchEvent *>(event)->points());
        if (event->type() == QEvent::TouchCancel) ++cancels;
        return false;
    }
};

class MouseTouchTest : public QObject {
    Q_OBJECT
private slots:
    void qmlWindowBinding() {
        QQmlEngine engine; QQmlComponent component(&engine);
        component.setData(R"(
            import QtQuick
            import Dsqt.Core
            import QtQuick.Controls
            ApplicationWindow {
                id: window
                width: 640; height: 480; visible: true
                property int clicks: 0
                menuBar: Item { implicitHeight: 24 }
                TapHandler { acceptedDevices: PointerDevice.Mouse; onTapped: window.clicks++ }
                DsMouseTouch { id: input; objectName: "input"; window: window }
                DsMouseTouchOverlay {
                    objectName: "overlay"
                    parent: window.Overlay.overlay
                    x: 20; y: 30; width: 620; height: 450
                    points: input.touchPoints
                }
            }
        )", QUrl());
        QVERIFY2(component.isReady(), qPrintable(component.errorString()));
        std::unique_ptr<QQuickWindow> window(qobject_cast<QQuickWindow *>(component.create()));
        QVERIFY2(window, qPrintable(component.errorString()));
        auto *input = window->findChild<dsqt::ui::DsQmlMouseTouch *>("input");
        QVERIFY(input); QCOMPARE(input->window(), window.get());
        QVERIFY(QTest::qWaitForWindowExposed(window.get()));
        TouchRecorder recorder; window->installEventFilter(&recorder);
        auto *overlay = window->findChild<QQuickItem *>("overlay"); QVERIFY(overlay);
        auto markers = [overlay] {
            QList<QQuickItem *> result;
            for (auto *child : overlay->childItems())
                if (child->objectName().startsWith("mouseTouchPoint")) result.append(child);
            return result;
        };
        QTest::mouseClick(window.get(), Qt::LeftButton, Qt::NoModifier, QPoint(200,200));
        QCOMPARE(window->property("clicks").toInt(),1);
        QTest::mousePress(window.get(), Qt::LeftButton, Qt::ShiftModifier, QPoint(200,200));
        QTRY_COMPARE(markers().size(),5);
        for (auto *marker : markers()) {
            QVERIFY(marker->isVisible());
            const int index = marker->property("index").toInt();
            QCOMPARE(marker->mapToScene(marker->boundingRect().center()), input->touchPoints()[index].toPointF());
        }
        const auto snapshot = qEnvironmentVariable("DSQT_MOUSE_TOUCH_SNAPSHOT");
        if (!snapshot.isEmpty()) {
            QTest::qWait(40);
            QVERIFY(window->grabWindow().save(snapshot));
        }
        QTest::mouseMove(window.get(),QPoint(230,220));
        for (auto *marker : markers()) {
            QVERIFY(marker->isVisible());
            const int index = marker->property("index").toInt();
            QCOMPARE(marker->mapToScene(marker->boundingRect().center()), input->touchPoints()[index].toPointF());
        }
        QTest::mouseRelease(window.get(), Qt::LeftButton, Qt::NoModifier, QPoint(230,220));
        QTRY_VERIFY(markers().isEmpty());
        QTest::mousePress(window.get(), Qt::LeftButton, Qt::ControlModifier, QPoint(200,200));
        QTRY_COMPARE(markers().size(),2);
        input->cancel();
        QTRY_VERIFY(markers().isEmpty());
        QTest::mouseRelease(window.get(), Qt::LeftButton, Qt::NoModifier, QPoint(200,200));
        QVERIFY(!recorder.packets.isEmpty()); QCOMPARE(recorder.packets.first().size(),5);
    }
    void gestures_data() {
        QTest::addColumn<Qt::KeyboardModifiers>("modifiers");
        QTest::addColumn<int>("count");
        QTest::newRow("shift-five") << Qt::KeyboardModifiers(Qt::ShiftModifier) << 5;
        QTest::newRow("ctrl-pinch") << Qt::KeyboardModifiers(Qt::ControlModifier) << 2;
        QTest::newRow("ctrl-shift-pinch") << Qt::KeyboardModifiers(Qt::ControlModifier | Qt::ShiftModifier) << 2;
    }
    void gestures() {
        QFETCH(Qt::KeyboardModifiers, modifiers); QFETCH(int, count);
        QQuickWindow window; window.resize(640,480); window.setPosition(75,90); window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        dsqt::ui::DsQmlMouseTouch input; input.setWindow(&window);
        TouchRecorder recorder; window.installEventFilter(&recorder);
        QTest::mousePress(&window, Qt::LeftButton, modifiers, QPoint(200,200));
        QVERIFY(!recorder.packets.isEmpty());
        const auto first = recorder.packets.last(); QCOMPARE(first.size(),count);
        QCOMPARE(input.touchPoints().size(),count);
        for (int i=0;i<count;++i) QCOMPARE(input.touchPoints()[i].toPointF(),first[i].position());
        for (int i=0;i<count;++i) {
            QCOMPARE(first[i].id(),i); QCOMPARE(first[i].state(),QEventPoint::Pressed);
            QVERIFY(QLineF(first[i].globalPosition(), window.mapToGlobal(first[i].position())).length()<1);
        }
        const QPointF center = (first[0].position()+first[1].position())/2;
        if (count==2) QCOMPARE(center, QPointF(200,200)+QPointF(modifiers.testFlag(Qt::ShiftModifier)?80:40,modifiers.testFlag(Qt::ShiftModifier)?80:40));
        QTest::mouseMove(&window,QPoint(160,160));
        const auto moved=recorder.packets.last(); QCOMPARE(moved.size(),count);
        for (int i=0;i<count;++i) QCOMPARE(input.touchPoints()[i].toPointF(),moved[i].position());
        for (int i=0;i<count;++i) QCOMPARE(moved[i].id(),first[i].id());
        if(count==2) {
            QCOMPARE((moved[0].position()+moved[1].position())/2,center);
            QVERIFY(QLineF(moved[0].position(),moved[1].position()).length()>QLineF(first[0].position(),first[1].position()).length());
        } else for (int i=0;i<count;++i) QCOMPARE(moved[i].position()-first[i].position(),QPointF(-40,-40));
        QTest::mouseRelease(&window,Qt::LeftButton,Qt::NoModifier,QPoint(160,160));
        QCOMPARE(recorder.packets.last().size(),count);
        QVERIFY(input.touchPoints().isEmpty());
        for(const auto &point:recorder.packets.last()) QCOMPARE(point.state(),QEventPoint::Released);
    }
    void pinchHandlerAndOrdinaryMouse() {
        QQmlEngine engine; QQmlComponent component(&engine);
        component.setData(R"(
            import QtQuick
            Item {
                width: 640; height: 480
                property real pinchScale: pinch.activeScale
                property bool pinching: pinch.active
                property int clicks: 0
                PinchHandler { id: pinch; target: null }
                TapHandler { acceptedDevices: PointerDevice.Mouse; onTapped: parent.clicks++ }
            }
        )",QUrl());
        QVERIFY2(component.isReady(),qPrintable(component.errorString()));
        QQuickWindow window; window.resize(640,480);
        std::unique_ptr<QQuickItem> item(qobject_cast<QQuickItem *>(component.create())); QVERIFY(item);
        item->setParentItem(window.contentItem());
        dsqt::ui::DsQmlMouseTouch input; input.setWindow(&window);
        window.show(); QVERIFY(QTest::qWaitForWindowExposed(&window));
        QTest::mouseClick(&window,Qt::LeftButton,Qt::NoModifier,QPoint(200,200)); QCOMPARE(item->property("clicks").toInt(),1);
        QTest::mousePress(&window,Qt::LeftButton,Qt::ControlModifier,QPoint(200,200));
        QTest::mouseMove(&window,QPoint(175,175));
        QTest::mouseMove(&window,QPoint(140,140));
        QTRY_VERIFY(item->property("pinching").toBool());
        QTest::mouseMove(&window,QPoint(100,100));
        QTRY_VERIFY(item->property("pinchScale").toReal()>1);
        QTest::mouseRelease(&window,Qt::LeftButton,Qt::NoModifier,QPoint(100,100));
        QVERIFY(!item->property("pinching").toBool()); QCOMPARE(item->property("clicks").toInt(),1);
        input.setEnabled(false);
        QTest::mouseClick(&window,Qt::LeftButton,Qt::ShiftModifier,QPoint(200,200)); QCOMPARE(item->property("clicks").toInt(),2);
    }
    void cancellation_data() {
        QTest::addColumn<QString>("reason");
        for (const auto &reason : {"focus", "hide", "disable", "detach", "ungrab"}) QTest::newRow(reason)<<QString(reason);
    }
    void cancellation() {
        QFETCH(QString,reason);
        QQuickWindow window; window.resize(640,480); window.show(); QVERIFY(QTest::qWaitForWindowExposed(&window));
        dsqt::ui::DsQmlMouseTouch input; input.setWindow(&window);
        TouchRecorder recorder; window.installEventFilter(&recorder);
        QTest::mousePress(&window,Qt::LeftButton,Qt::ShiftModifier,QPoint(200,200));
        if(reason=="disable") input.setEnabled(false);
        else if(reason=="detach") input.setWindow(nullptr);
        else {
            QEvent event(reason=="focus"?QEvent::WindowDeactivate:reason=="hide"?QEvent::Hide:QEvent::UngrabMouse);
            QCoreApplication::sendEvent(&window,&event);
        }
        QCOMPARE(recorder.cancels,1);
        QVERIFY(input.touchPoints().isEmpty());
        QTest::mouseRelease(&window,Qt::LeftButton,Qt::NoModifier,QPoint(200,200));
        input.setWindow(&window); input.setEnabled(true);
        const auto previous=recorder.packets.size();
        QTest::mousePress(&window,Qt::LeftButton,Qt::ControlModifier,QPoint(200,200));
        QVERIFY(recorder.packets.size()>previous); QCOMPARE(recorder.packets.last().size(),2);
        QTest::mouseRelease(&window,Qt::LeftButton,Qt::NoModifier,QPoint(200,200));
    }
};
QTEST_MAIN(MouseTouchTest)
#include "tst_mousetouch.moc"
