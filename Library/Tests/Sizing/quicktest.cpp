#include <QtTest>
#include <QApplication>
#include <QFont>
#include <QJSValue>
#include <QQmlComponent>
#include <QQmlAbstractUrlInterceptor>
#include <QQuickItem>
#include <QQuickWindow>
#include <QtQml/qqmlextensionplugin.h>
#include <core/dsQmlApplicationEngine.h>
#include <core/dsQmlEnvironment.h>
#include <settings/dsSettings.h>
#include <memory>

Q_IMPORT_QML_PLUGIN(Dsqt_WafflesPlugin)
Q_IMPORT_QML_PLUGIN(Dsqt_CorePlugin)

class SizingEngine : public dsqt::DsQmlApplicationEngine {
public:
    SizingEngine() {
        mQmlEnv = new dsqt::DsQmlEnvironment(this);
        idle()->setIdleTimeout(60000);
    }
};

class SizingTest : public QObject {
    Q_OBJECT
    class FixtureUrls : public QQmlAbstractUrlInterceptor {
        QUrl intercept(const QUrl &url, DataType) override {
            const QString prefix = "file:///data/images/waffles/window/";
            const auto path = url.toString();
            return path.startsWith(prefix)
                ? QUrl("qrc:/qt/qml/Dsqt/Waffles/data/images/waffles/window/" + path.mid(prefix.size())) : url;
        }
    } fixtureUrls;
    SizingEngine engine;
    QQuickWindow window;
    std::unique_ptr<QObject> fixture;

    QJSValue evaluate(const QString &script) {
        const auto result = engine.evaluate(script);
        if (result.isError()) QTest::qFail(qPrintable(result.toString()), __FILE__, __LINE__);
        return result;
    }
    void create(const QByteArray &body) {
        QQmlComponent component(&engine);
        component.setData("import QtQuick\nimport Dsqt.Waffles\n" + body, QUrl());
        QVERIFY2(component.isReady(), qPrintable(component.errorString()));
        fixture.reset(component.create());
        QVERIFY2(fixture, qPrintable(component.errorString()));
        engine.globalObject().setProperty("fixture", engine.newQObject(fixture.get()));
        if (auto item = qobject_cast<QQuickItem *>(fixture.get()))
            item->setParentItem(window.contentItem());
    }
    static QQuickItem *visualChild(QQuickItem *parent, const QString &name) {
        if (parent->objectName() == name) return parent;
        for (auto child : parent->childItems())
            if (auto found = visualChild(child, name)) return found;
        return nullptr;
    }
    QQuickItem *find(const QString &name) {
        return visualChild(qobject_cast<QQuickItem *>(fixture.get()), name);
    }
    void snapshot(const QString &name) {
        const auto directory = qEnvironmentVariable("DSQT_CHROME_SNAPSHOT_DIR");
        if (directory.isEmpty()) return;
        QTest::qWait(100);
        const auto image = window.grabWindow();
        QVERIFY(!image.isNull());
        QVERIFY(image.save(directory + "/" + name + ".png"));
    }

private slots:
    void initTestCase() {
        dsqt::Settings::add("engine");
        dsqt::Settings::instance().settingsFile("engine")->setOverride("engine.window",
            QVariantMap{{"mode", "window"}, {"width", 800}, {"height", 600}});
        engine.addUrlInterceptor(&fixtureUrls);
        window.resize(1600, 1200);
        window.show();
    }
    void cleanup() {
        evaluate("if (fixture && fixture.resetDefaults) fixture.resetDefaults()");
        fixture.reset();
        evaluate("fixture = null");
    }
    void contextComposition() {
        create(R"(QtObject {
            id: contexts
            property DsSizing first: DsSizing { uiScale: 1.25; fontScale: 1.5; fontSizeOffset: 2 }
            property DsSizing local: DsSizing { baseSizing: contexts.first; uiScale: 1.2; fontScale: 2; fontSizeOffset: -1 }
        })");
        QVERIFY(fixture);
        QCOMPARE(evaluate("fixture.local.dp(10)").toInt(), 15);
        QCOMPARE(evaluate("fixture.local.dp(5)").toInt(), 8);
        evaluate("fixture.first.metrics = ({target: 20, inherited: 12}); fixture.local.metrics = ({target: 30, inherited: -1})");
        QCOMPARE(evaluate("fixture.local.metric('target', 1)").toInt(), 45);
        QCOMPARE(evaluate("fixture.local.metric('inherited', 1)").toInt(), 18);
        QCOMPARE(evaluate("fixture.local.fontSize(10)").toInt(), 47);
        evaluate("fixture.first.uiScale = 2");
        QCOMPARE(evaluate("fixture.local.dp(10)").toInt(), 24);
        evaluate("fixture.local.fontSizeOffset = -1000");
        QCOMPARE(evaluate("fixture.local.fontSize(10)").toInt(), 2);
    }
    void quickMenuUsesStageSizing() {
        create(R"(Item {
            width: 1600; height: 1200
            property alias stage: stage
            property alias menu: menu
            DsWaffleStage { id: stage; launcher: null; canvasScale: 0.5; compensateCanvasScale: true }
            DsWaffleQuickMenu { id: menu; anchors.fill: parent; stage: stage }
        })");
        QVERIFY(fixture);
        QCOMPARE(evaluate("fixture.menu.closeButtonSize").toInt(), 144);
        QCOMPARE(evaluate("fixture.menu.innerRadius").toInt(), 250);
        QCOMPARE(evaluate("fixture.menu.outerRadius").toInt(), 460);
        QCOMPARE(evaluate("fixture.menu.config.fontSize").toInt(), 32);
        evaluate("fixture.menu.openAt(Qt.point(400, 400))");
        QTRY_VERIFY(evaluate("fixture.menu.mouseMenu !== null").toBool());
        QTRY_COMPARE(evaluate("fixture.menu.mouseMenu.outerRadius").toInt(), 460);
        auto close = find("quickMenuCloseButton");
        QVERIFY(close);
        QCOMPARE(close->width(), 144);
        evaluate("fixture.stage.uiScale = 1.5; fixture.stage.fontSizeOffset = 4");
        QCOMPARE(evaluate("fixture.menu.config.fontSize").toInt(), 60);
        QCOMPARE(close->width(), 216);
        evaluate("fixture.menu.metrics = ({quickMenuCloseButtonSize: 100, quickMenuFontSize: 20}); fixture.menu.actionOverrides = ({whiteboard: {iconWidth: 36, fontSize: 22}})");
        QCOMPARE(close->width(), 300);
        QCOMPARE(evaluate("fixture.menu.config.fontSize").toInt(), 72);
        QCOMPARE(evaluate("fixture.menu.model[0].iconWidth").toInt(), 108);
        QCOMPARE(evaluate("fixture.menu.model[0].fontSize").toInt(), 78);
        // A larger close target grows the hole and ring together, preserving hit geometry.
        evaluate("fixture.menu.closeButtonSize = 900");
        QVERIFY(evaluate("fixture.menu.innerRadius > 450 && fixture.menu.outerRadius > fixture.menu.innerRadius").toBool());
        evaluate("fixture.menu.closeMenus()");
    }
    void debugPreviewRestoresBindings() {
        create(R"(Item {
            property alias stage: stage
            property alias panel: panel
            DsWaffleStage { id: stage; launcher: null; uiScale: 1.25; fontSizeOffset: 2 }
            DsSizingDebugWindow { id: panel; stage: stage }
        })");
        QVERIFY(fixture);
        evaluate("fixture.panel.preview('uiScale', 2); fixture.panel.preview('fontSizeOffset', 6); fixture.panel.preview('metrics', {quickMenuCloseButtonSize: 96})");
        QCOMPARE(evaluate("fixture.stage.sizing.dp(10)").toInt(), 20);
        QCOMPARE(evaluate("fixture.stage.sizing.fontSize(16)").toInt(), 44);
        QCOMPARE(evaluate("fixture.stage.sizing.metric('quickMenuCloseButtonSize', 72)").toInt(), 192);
        auto panel = qobject_cast<QQuickWindow *>(fixture->property("panel").value<QObject *>());
        QVERIFY(panel);
        const auto directory = qEnvironmentVariable("DSQT_CHROME_SNAPSHOT_DIR");
        if (!directory.isEmpty()) {
            QTest::qWait(100);
            QVERIFY(panel->grabWindow().save(directory + "/sizing-debug.png"));
        }
        evaluate("fixture.stage.uiScale = 1.5");
        auto reset = visualChild(panel->contentItem(), "sizingReset");
        QVERIFY(reset);
        QTest::mouseClick(panel, Qt::LeftButton, Qt::NoModifier,
            reset->mapToScene(QPointF(reset->width() / 2, reset->height() / 2)).toPoint());
        QCOMPARE(evaluate("fixture.stage.sizing.dp(10)").toInt(), 15);
        QCOMPARE(evaluate("fixture.stage.sizing.fontSize(16)").toInt(), 27);
        QCOMPARE(evaluate("fixture.stage.sizing.metric('quickMenuCloseButtonSize', 72)").toInt(), 108);
        evaluate("fixture.panel.close()");
    }
    void whiteboardToolbarSizing() {
        create(R"(DsWaffleStage {
            width: 1600; height: 800
            launcher: null
            canvasScale: 0.5
            compensateCanvasScale: true
        })");
        QVERIFY(fixture);
        QVERIFY(evaluate("fixture.openWhiteboard() !== null").toBool());
        auto toolbar = find("whiteboardToolbar");
        auto viewport = find("whiteboardToolsViewport");
        auto pen = find("penButton");
        auto save = find("saveButton");
        auto close = find("closeButton");
        QVERIFY(toolbar && viewport && pen && save && close);
        QCOMPARE(pen->width(), 116);
        QCOMPARE(close->width(), 88);
        QTRY_VERIFY(viewport->property("contentWidth").toReal() > viewport->width());
        QVERIFY(toolbar->property("pinEnds").toBool());

        evaluate("fixture.activeWhiteboard.strokeWidth = 18; fixture.sizingMetrics = ({whiteboardCloseButtonSize: 58})");
        QCOMPARE(close->width(), 116);
        evaluate("fixture.activeWhiteboard.controls[0].metrics = ({whiteboardCloseButtonSize: 70, whiteboardPenIconSize: 60})");
        QCOMPARE(close->width(), 140);
        QCOMPARE(pen->width(), 136);
        QCOMPARE(evaluate("fixture.activeWhiteboard.strokeWidth").toInt(), 18);

        const auto swipeStart = viewport->mapToScene(QPointF(viewport->width() * 0.75, viewport->height() / 2)).toPoint();
        auto swipe = QTest::touchEvent(&window, QTest::createTouchDevice(), false);
        swipe.press(0, swipeStart, &window).commit();
        for (int distance : {30, 60, 90}) {
            swipe.move(0, swipeStart - QPoint(distance, 0), &window).commit();
            QTest::qWait(20);
        }
        swipe.release(0, swipeStart - QPoint(90, 0), &window).commit();
        QTRY_VERIFY(viewport->property("contentX").toReal() > 0);
        QVERIFY(!evaluate("fixture.activeWhiteboard.hasDrawing").toBool());
        QVERIFY(QMetaObject::invokeMethod(viewport, "cancelFlick"));
        viewport->setProperty("contentX", 0);

        save->forceActiveFocus(Qt::TabFocusReason);
        QTRY_VERIFY(viewport->property("contentX").toReal() > 0);
        auto savePosition = save->mapToItem(viewport, QPointF(save->width() / 2, save->height() / 2));
        QVERIFY(viewport->contains(savePosition));

        fixture->setProperty("width", 430);
        QTRY_VERIFY(!toolbar->property("pinEnds").toBool());
        QTRY_COMPARE(toolbar->x(), 0);
        auto content = viewport->property("contentItem").value<QQuickItem *>();
        QVERIFY(content);
        // The row positions its newly visible end slots on the next polish pass.
        QTRY_VERIFY(close->mapToItem(content, QPointF()).x() > viewport->width());
        close->forceActiveFocus(Qt::TabFocusReason);
        const QPointF closeCenter(close->width() / 2, close->height() / 2);
        QTRY_VERIFY(viewport->contains(close->mapToItem(viewport, closeCenter)));
        snapshot("whiteboard-toolbar-overflow");
        QTest::mouseClick(&window, Qt::LeftButton, Qt::NoModifier,
            close->mapToScene(closeCenter).toPoint());
        QTRY_VERIFY(!evaluate("fixture.whiteboardShown").toBool());
        QVERIFY(evaluate("fixture.openWhiteboard().strokeWidth === 18").toBool());
    }
    void keyboardTypographyFollowsHost() {
        if (qEnvironmentVariable("QT_IM_MODULE") != "qtvirtualkeyboard"
            || qEnvironmentVariable("QT_VIRTUALKEYBOARD_DESKTOP_DISABLE") != "1")
            QSKIP("Run with the embedded Qt Virtual Keyboard input plugin enabled.");
        create(R"(DsWaffleStage {
            width: 1600; height: 1200
            uiScale: 1; fontScale: 1; fontSizeOffset: 0
            canvasScale: 0.5; compensateCanvasScale: true
            launcher: Component { DsContentLauncher { textScale: 1.25 } }
        })");
        QVERIFY(fixture);
        evaluate("fixture.showLauncher('search')");
        QTRY_VERIFY(find("wafflesVirtualKeyboard"));
        auto panel = find("wafflesVirtualKeyboard");
        engine.globalObject().setProperty("keyboardProbe", engine.newQObject(panel));
        QTRY_VERIFY(evaluate("keyboardProbe.keyboardStyleItem && keyboardProbe.keyboardStyleItem.wafflesSizing === keyboardProbe.sizing").toBool());
        QTRY_COMPARE(panel->width(), 874);
        QCOMPARE(evaluate("keyboardProbe.keyboardStyleItem.keyFontSize").toInt(), 46);

        evaluate("fixture.fontSizeOffset = 4; fixture.sizingMetrics = ({keyboardKeyFontSize: 24, keyboardCandidateFontSize: 20})");
        QCOMPARE(evaluate("keyboardProbe.keyboardStyleItem.keyFontSize").toInt(), 68);
        QCOMPARE(evaluate("keyboardProbe.keyboardStyleItem.candidateFontSize").toInt(), 58);
        evaluate("keyboardProbe.metrics = ({keyboardKeyFontSize: 20, keyboardAlternateFontSize: 16, keyboardPreviewFontSize: 28})");
        QCOMPARE(evaluate("keyboardProbe.keyboardStyleItem.keyFontSize").toInt(), 58);
        QCOMPARE(evaluate("keyboardProbe.keyboardStyleItem.previewFontSize").toInt(), 78);
        QCOMPARE(evaluate("keyboardProbe.keyboardStyleItem.alternateFontSize").toInt(), 48);
        evaluate("fixture.fontSizeOffset = -4");
        QCOMPARE(evaluate("keyboardProbe.keyboardStyleItem.keyFontSize").toInt(), 42);

        QTRY_VERIFY(find("wafflesKeyLabel"));
        evaluate("keyboardProbe.metrics = ({keyboardKeyFontSize: 180})");
        auto label = find("wafflesKeyLabel");
        QTRY_VERIFY(label->property("contentHeight").toReal() <= label->height());
        QTRY_VERIFY(label->property("contentWidth").toReal() <= label->width());

        QPointer<QQuickItem> docked = panel;
        evaluate("fixture.floatingKeyboardShown = true");
        QTRY_VERIFY(docked.isNull());
        QTRY_VERIFY(find("wafflesVirtualKeyboard"));
        panel = find("wafflesVirtualKeyboard");
        engine.globalObject().setProperty("keyboardProbe", engine.newQObject(panel));
        QTRY_VERIFY(evaluate("keyboardProbe.keyboardStyleItem && keyboardProbe.keyboardStyleItem.wafflesSizing === keyboardProbe.sizing").toBool());
        QTRY_COMPARE(panel->width(), 874);
        QCOMPARE(evaluate("keyboardProbe.keyboardStyleItem.keyFontSize").toInt(), 40);
        evaluate("fixture.sizing.debugOverrides = ({fontSizeOffset: 3})");
        QCOMPARE(evaluate("keyboardProbe.keyboardStyleItem.keyFontSize").toInt(), 54);
        QPointer<QQuickItem> floating = panel;
        evaluate("fixture.sizing.debugOverrides = ({}); fixture.floatingKeyboardShown = false");
        QTRY_VERIFY(floating.isNull());
        QTRY_VERIFY(find("wafflesVirtualKeyboard"));
        engine.globalObject().setProperty("keyboardProbe", engine.newQObject(find("wafflesVirtualKeyboard")));
        QTRY_VERIFY(evaluate("keyboardProbe.keyboardStyleItem && keyboardProbe.keyboardStyleItem.wafflesSizing === keyboardProbe.sizing").toBool());
        QCOMPARE(evaluate("keyboardProbe.keyboardStyleItem.keyFontSize").toInt(), 52);
        evaluate("keyboardProbe = null");
    }
    void presentationSizingAndVisibility() {
        create(R"(DsWaffleStage {
            width: 1600; height: 900
            launcher: null
            canvasScale: 0.5; compensateCanvasScale: true
            uiScale: 1; fontScale: 1
            playlistFadeMs: 0
            playlistTemplateByTypeUid: ({text: textTemplate})
            Component {
                id: textTemplate
                DsTemplateFrame { headlinePixelSize: 70 }
            }
            function play(ambient) {
                return openPlaylist({ambient, defaultTransition: "none", slides: [
                    {uid: "fixed", typeUid: "text", templateData: {headline: "Fixed sizing"}},
                    {uid: "adjustable", typeUid: "text", adjustFontSize: true, templateData: {headline: "Adjustable"}}
                ]});
            }
        })");
        QVERIFY(fixture);
        QVERIFY(evaluate("fixture.play(false) !== null").toBool());
        QTRY_VERIFY(find("templateHeadline"));
        auto headline = find("templateHeadline");
        auto area = find("templateContentArea");
        QVERIFY(area);
        const QRectF baseArea(area->position(), area->size());
        evaluate("fixture.fontSizeOffset = 8; fixture.fontScale = 1.5");
        QCOMPARE(headline->property("font").value<QFont>().pixelSize(), 70);
        QCOMPARE(QRectF(area->position(), area->size()), baseArea);
        QVERIFY(!find("presentationController"));

        window.requestActivate();
        QTRY_VERIFY(window.isActive());
        const auto toggleController = [&] {
            QTest::keyClick(&window, Qt::Key_P, Qt::ControlModifier | Qt::ShiftModifier);
        };
        toggleController();
        QTRY_VERIFY(find("presentationController"));
        auto controller = find("presentationController");
        auto counter = find("presentationCounter");
        auto next = find("presentationNextButton");
        auto viewport = find("presentationControlsViewport");
        QVERIFY(counter && next && viewport);
        QTRY_VERIFY(controller->isVisible() && controller->opacity() >= 0.99);
        QCOMPARE(controller->property("tabSize").toInt(), 60);
        QCOMPARE(counter->property("font").value<QFont>().pixelSize(), 58);
        evaluate("fixture.sizingMetrics = ({presentationNextButtonSize: 50, presentationCounterFontSize: 18})");
        QTRY_COMPARE(next->width(), 100);
        QCOMPARE(counter->property("font").value<QFont>().pixelSize(), 70);
        evaluate("fixture.width = 420");
        QTRY_VERIFY(viewport->property("contentWidth").toReal() > viewport->width());
        evaluate("fixture.width = 1600");
        QTRY_VERIFY(!viewport->property("interactive").toBool());

        const QPointF nextCenter(next->width() / 2, next->height() / 2);
        QTRY_VERIFY(viewport->contains(next->mapToItem(viewport, nextCenter)));
        snapshot("presentation-controls");
        QTest::mouseClick(&window, Qt::LeftButton, Qt::NoModifier,
            next->mapToScene(nextCenter).toPoint());
        QTRY_COMPARE(evaluate("fixture.activePlaylist.index").toInt(), 1);
        QTRY_COMPARE(find("templateHeadline")->property("font").value<QFont>().pixelSize(), 78);
        evaluate("fixture.fontSizeOffset = -6");
        QCOMPARE(find("templateHeadline")->property("font").value<QFont>().pixelSize(), 64);
        toggleController();
        QTRY_VERIFY(!controller->property("shown").toBool());
        QVERIFY(evaluate("fixture.activePlaylist !== null").toBool());

        evaluate("fixture.play(false)");
        QTRY_VERIFY(!find("presentationController"));
        evaluate("fixture.play(true)");
        QVERIFY(evaluate("fixture.showPresentationController() === null").toBool());
    }
    void eMenuSizingAction() {
        create(R"(import Dsqt.Core
            DsAppBase {
                sizingDebugView: Component { DsSizingDebugWindow { stage: debugStage } }
                DsWaffleStage { id: debugStage; launcher: null }
            })");
        QVERIFY(fixture);
        auto action = fixture->findChild<QObject *>("wafflesSizingAction");
        QVERIFY(action);
        QVERIFY(action->property("enabled").toBool());
        QVERIFY(QMetaObject::invokeMethod(action, "trigger"));
        QTRY_VERIFY(fixture->property("sizingDebugVisible").toBool());
        auto panel = fixture->findChild<QQuickWindow *>();
        QVERIFY(panel);
        QVERIFY(panel->isVisible());
        QVERIFY(panel->property("stage").value<QObject *>());
        panel->close();
        QTRY_VERIFY(!fixture->property("sizingDebugVisible").toBool());
        QTRY_VERIFY(!action->property("checked").toBool());
        QVERIFY(QMetaObject::invokeMethod(action, "trigger"));
        QTRY_VERIFY(fixture->property("sizingDebugVisible").toBool());
        QVERIFY(QMetaObject::invokeMethod(action, "trigger"));
        QTRY_VERIFY(!fixture->property("sizingDebugVisible").toBool());
    }
    void fitCompensationAndInvalidInput() {
        create("DsSizing { uiScale: 1; fontScale: 1; fontSizeOffset: 0; canvasScale: 0.5 }");
        QVERIFY(fixture);
        QCOMPARE(evaluate("fixture.dp(40)").toInt(), 40);
        evaluate("fixture.compensateCanvasScale = true");
        QCOMPARE(evaluate("fixture.dp(40)").toInt(), 80);
        QCOMPARE(evaluate("fixture.fontSize(16)").toInt(), 32);
        evaluate("fixture.canvasScale = 2");
        QCOMPARE(evaluate("fixture.dp(40)").toInt(), 20);
        for (const auto value : {"0", "-1", "NaN", "Infinity"}) {
            evaluate(QString("fixture.canvasScale = %1").arg(value));
            QCOMPARE(evaluate("fixture.dp(40)").toInt(), 40);
        }
    }
    void stageIsolationAndGlobalDefaults() {
        create(R"(Item {
            property alias first: first
            property alias second: second
            DsWaffleStage { id: first; launcher: null; width: 1000; height: 1000 }
            DsWaffleStage { id: second; launcher: null; width: 1000; height: 1000 }
            function globalScale(value) { DsTheme.uiScale = value; }
            function globalTypography(scale, offset) { DsTheme.fontScale = scale; DsTheme.fontSizeOffset = offset; }
            function resetDefaults() { DsTheme.uiScale = 1; DsTheme.fontScale = 1; DsTheme.fontSizeOffset = 0; }
        })");
        QVERIFY(fixture);
        evaluate("fixture.globalScale(1.25)");
        QCOMPARE(evaluate("fixture.first.sizing.dp(40)").toInt(), 50);
        QCOMPARE(evaluate("fixture.second.sizing.dp(40)").toInt(), 50);
        evaluate("fixture.globalTypography(1.5, -2)");
        QCOMPARE(evaluate("fixture.second.sizing.fontSize(16)").toInt(), 28);
        evaluate("fixture.first.uiScale = 2; fixture.first.canvasScale = 0.5; fixture.first.compensateCanvasScale = true");
        QCOMPARE(evaluate("fixture.first.sizing.dp(40)").toInt(), 160);
        QCOMPARE(evaluate("fixture.second.sizing.dp(40)").toInt(), 50);
        evaluate("fixture.globalScale(1)");
    }
    void launcherTypographyAndMetrics() {
        create(R"(DsWaffleStage {
            width: 1600; height: 1200; glassEnabled: false; launcherButtonVisible: false
            launcher: Component { DsContentLauncher {} }
        })");
        QVERIFY(fixture);
        QTRY_VERIFY(evaluate("fixture.activeLauncher !== null").toBool());
        evaluate("var launcher = fixture.activeLauncher");
        QCOMPARE(evaluate("launcher.viewerWidth").toInt(), 453);
        QCOMPARE(evaluate("launcher.viewerHeight").toInt(), 762);
        QCOMPARE(evaluate("launcher.fontSize(14)").toInt(), 14);
        QQuickItem *title = nullptr;
        QTRY_VERIFY((title = find("launcherTitle")));
        auto close = find("launcherCloseButton");
        QVERIFY(close);
        QCOMPARE(close->width(), 44.0);
        evaluate("fixture.fontScale = 1.25; fixture.fontSizeOffset = 2; launcher.textScale = 1.2; launcher.fontSizeOffset = -1");
        QCOMPARE(evaluate("launcher.fontSize(14)").toInt(), 22);
        QCOMPARE(title->property("font").value<QFont>().pixelSize(), 49);
        QCOMPARE(close->width(), 44.0);
        evaluate("fixture.canvasScale = 0.5; fixture.compensateCanvasScale = true; launcher.metrics = ({closeButtonSize: 50, titleFontSize: 20, horizontalPadding: 30})");
        QCOMPARE(evaluate("launcher.viewerWidth").toInt(), 906);
        QCOMPARE(close->width(), 100.0);
        QCOMPARE(title->property("font").value<QFont>().pixelSize(), 62);
        evaluate("launcher.rowHeight = 77");
        QCOMPARE(evaluate("launcher.rowHeight").toInt(), 77);
        evaluate("launcher.shown = false");
        QTRY_VERIFY(!evaluate("launcher.visible").toBool());
        evaluate("launcher.shown = true");
        QTRY_VERIFY(evaluate("launcher.visible").toBool());
    }
    void launcherRowsGrowWithFonts() {
        create(R"(DsWaffleStage {
            width: 1600; height: 1200; glassEnabled: false; launcherButtonVisible: false
            launcherModel: ({ ready: true, atRoot: true, currentPlaylist: null, path: [],
                displayedItems: [{ title: "A long folder title that must remain inside its row", kind: "folder", hasChildren: true, thumbnail: "" }] })
            launcher: Component { DsContentLauncher {} }
        })");
        QVERIFY(fixture);
        QQuickItem *label = nullptr;
        QTRY_VERIFY((label = find("launcherRowTitle")));
        auto row = label->parentItem()->parentItem();
        QCOMPARE(row->implicitHeight(), 52.0);
        evaluate("fixture.fontSizeOffset = 40");
        QTRY_VERIFY(row->implicitHeight() > 52);
        QVERIFY(row->implicitHeight() >= label->implicitHeight() + 16);
        evaluate("fixture.activeLauncher.metrics = ({thumbnailSize: 100})");
        QTRY_VERIFY(row->implicitHeight() >= 100);
        evaluate("fixture.activeLauncher.uiScale = 1.5");
        QTRY_VERIFY(row->implicitHeight() >= 150);
    }
    void viewerChromeSizingAndActions() {
        create(R"(Item {
            property alias first: first
            property alias second: second
            property alias media: media
            DsWaffleStage {
                id: first; launcher: null; width: 800; height: 1000; glassEnabled: false
                TitledMediaViewer {
                    id: media; stage: first; x: 50; y: 180; selected: true; controlsIdleMs: 0
                    viewerWidth: 600; viewerHeight: 300; glassEnabled: false
                    model: ({title: "A very long media title that should elide inside the title strip", media: {type: "image", filepath: ""}})
                }
            }
            DsWaffleStage { id: second; x: 900; launcher: null; width: 700; height: 1000 }
        })");
        QVERIFY(fixture);
        auto title = find("viewerTitle");
        auto close = find("viewerCloseButton");
        auto fullscreen = find("viewerFullscreenButton");
        QVERIFY(title); QVERIFY(close); QVERIFY(fullscreen);
        QCOMPARE(close->width(), 37.0);
        QCOMPARE(title->property("font").value<QFont>().pixelSize(), 16);
        snapshot("viewer-chrome-default");
        evaluate("fixture.first.uiScale = 1.5");
        QTRY_COMPARE(close->width(), 56.0);
        QCOMPARE(evaluate("fixture.media.viewerWidth").toInt(), 600);
        QCOMPARE(evaluate("fixture.media.viewerHeight").toInt(), 300);
        QCOMPARE(evaluate("fixture.second.sizing.dp(37)").toInt(), 37);
        evaluate("fixture.first.fontSizeOffset = 24");
        QCOMPARE(title->property("font").value<QFont>().pixelSize(), 60);
        QVERIFY(title->parentItem()->height() >= title->implicitHeight() + 24);
        QCOMPARE(close->width(), 56.0);
        snapshot("viewer-chrome-large-font");
        evaluate("fixture.first.canvasScale = 0.5; fixture.first.compensateCanvasScale = true");
        QTRY_COMPARE(close->width(), 111.0);
        evaluate("fixture.first.sizingMetrics = ({closeButtonSize: 50}); fixture.media.chromeMetrics = ({fullscreenButtonSize: 45})");
        QTRY_COMPARE(close->width(), 150.0);
        QTRY_COMPARE(fullscreen->width(), 135.0);
        auto media = evaluate("fixture.media").toQObject();
        QVERIFY(media);
        QSignalSpy closed(media, SIGNAL(closeRequested()));
        QSignalSpy toggled(media, SIGNAL(fullscreenRequested(bool)));
        QVERIFY(closed.isValid()); QVERIFY(toggled.isValid());
        QTest::qWait(250);
        QTest::mouseClick(&window, Qt::LeftButton, Qt::NoModifier,
            fullscreen->mapToScene(QPointF(fullscreen->width()/2, fullscreen->height()/2)).toPoint());
        QTRY_COMPARE(toggled.count(), 1);
        QTest::mouseClick(&window, Qt::LeftButton, Qt::NoModifier,
            close->mapToScene(QPointF(close->width()/2, close->height()/2)).toPoint());
        QTRY_COMPARE(closed.count(), 1);
        evaluate("fixture.media.viewerHeight = 100");
        auto viewport = find("viewerButtonsViewport");
        QVERIFY(viewport);
        QTRY_VERIFY(viewport->property("contentHeight").toReal() > viewport->height());
        engine.globalObject().setProperty("buttonViewport", engine.newQObject(viewport));
        evaluate("buttonViewport.contentY = buttonViewport.contentHeight - buttonViewport.height");
        QTest::mouseClick(&window, Qt::LeftButton, Qt::NoModifier,
            close->mapToScene(QPointF(close->width()/2, close->height()/2)).toPoint());
        QTRY_COMPARE(closed.count(), 2);
    }
    void mediaControlsKeepTargetsAndScroll() {
        create(R"(Item {
            property alias context: context
            property alias controls: controls
            property alias pages: pages
            DsSizing { id: context; uiScale: 1; fontScale: 1; fontSizeOffset: 0 }
            QtObject {
                id: pages
                property int currentPage: 2
                property int pageCount: 12
                signal reset()
                function resetView() { reset(); }
                function goToPage(value) { currentPage = value; }
            }
            QtObject {
                id: stub
                property bool contentLocked: false
                property QtObject mediaViewer: QtObject {
                    property string mediaType: "pdf"
                    property QtObject mediaItem: pages
                }
            }
            DsMediaControls {
                id: controls; x: 40; y: 200; width: 180; opacity: 1
                baseSizing: context; signalObject: stub
            }
        })");
        QVERIFY(fixture);
        QQuickItem *viewport = nullptr;
        QTRY_VERIFY((viewport = find("mediaControlsViewport")));
        auto counter = find("mediaPageCounter");
        auto reset = find("pdfResetControl");
        QVERIFY(counter); QVERIFY(reset);
        QCOMPARE(reset->width(), 24.0);
        QVERIFY(viewport->property("contentWidth").toReal() > viewport->width());
        evaluate("fixture.context.fontSizeOffset = 30; fixture.controls.metrics = ({resetPdfButtonSize: 50, resetPdfIconSize: 30})");
        QTRY_COMPARE(reset->width(), 50.0);
        QCOMPARE(counter->property("font").value<QFont>().pixelSize(), 42);
        QTRY_VERIFY(evaluate("fixture.controls.height").toNumber() > 37);
        engine.globalObject().setProperty("viewport", engine.newQObject(viewport));
        evaluate("viewport.contentX = viewport.contentWidth - viewport.width");
        QSignalSpy resetSpy(evaluate("fixture.pages").toQObject(), SIGNAL(reset()));
        QVERIFY(resetSpy.isValid());
        QTest::mouseClick(&window, Qt::LeftButton, Qt::NoModifier,
            reset->mapToScene(QPointF(reset->width()/2, reset->height()/2)).toPoint());
        QTRY_COMPARE(resetSpy.count(), 1);
    }
    void stageButtonSizingAndAction() {
        create(R"(DsWaffleStage {
            width: 1200; height: 1000; glassEnabled: false
            launcher: Component { Item { property var stage; property var model; property bool shown: false } }
        })");
        QVERIFY(fixture);
        auto button = find("launcherButton");
        QVERIFY(button);
        QTRY_VERIFY(button->isVisible());
        QCOMPARE(button->width(), 80.0);
        evaluate("fixture.uiScale = 1.5; fixture.canvasScale = 0.5; fixture.compensateCanvasScale = true");
        QTRY_COMPARE(button->width(), 240.0);
        evaluate("fixture.sizingMetrics = ({launcherButtonSize: 100, launcherButtonIconSize: 40, launcherButtonLeftMargin: 20})");
        QTRY_COMPARE(button->width(), 300.0);
        QCOMPARE(button->x(), 60.0);
        QTest::mouseClick(&window, Qt::LeftButton, Qt::NoModifier,
            button->mapToScene(QPointF(button->width()/2, button->height()/2)).toPoint());
        QTRY_VERIFY(evaluate("fixture.activeLauncher.shown").toBool());
    }
    void fullscreenChromeFollowsViewer() {
        create(R"(DsWaffleStage {
            id: scene; width: 1600; height: 1000; launcher: null; glassEnabled: false
            property alias controller: controller
            property alias media: media
            TitledMediaViewer {
                id: media; stage: scene; viewerWidth: 600; viewerHeight: 300
                model: ({title: "Fullscreen title", media: {type: "image", filepath: ""}})
            }
            FullscreenController { id: controller; viewer: media; shown: true; _placed: true; x: 100; y: 200 }
        })");
        QVERIFY(fixture);
        auto title = find("fullscreenViewerTitle");
        QVERIFY(title);
        QCOMPARE(evaluate("fixture.controller.barWidth").toInt(), 444);
        QCOMPARE(evaluate("fixture.controller.barHeight").toInt(), 99);
        evaluate("fixture.uiScale = 2");
        QCOMPARE(evaluate("fixture.controller.barWidth").toInt(), 888);
        QCOMPARE(evaluate("fixture.controller.tabSize").toInt(), 60);
        evaluate("fixture.fontScale = 3; fixture.fontSizeOffset = 20");
        QCOMPARE(title->property("font").value<QFont>().pixelSize(), 136);
        QTRY_VERIFY(evaluate("fixture.controller.barHeight > 198").toBool());
        evaluate("fixture.media.chromeMetrics = ({fullscreenTabSize: 40})");
        QCOMPARE(evaluate("fixture.controller.tabSize").toInt(), 80);
        QCOMPARE(evaluate("fixture.media.viewerWidth").toInt(), 600);
        snapshot("fullscreen-chrome-large-font");
    }
};

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    QCoreApplication::setOrganizationName("Downstream");
    QCoreApplication::setApplicationName("DsQtSizingTests");
    SizingTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "quicktest.moc"
