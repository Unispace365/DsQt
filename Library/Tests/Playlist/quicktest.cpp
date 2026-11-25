#include <QtTest>
#include <QApplication>
#include <QFile>
#include <QImage>
#include <QPainter>
#include <QTextLayout>
#include <QFontDatabase>
#include <QInputMethod>
#include <QJSValue>
#include <QMediaPlayer>
#include <QQmlComponent>
#include <QQmlAbstractUrlInterceptor>
#include <QQuickItem>
#include <QQuickWindow>
#include <QScreen>
#include <QSGRendererInterface>
#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QTemporaryFile>
#include <QtQml/qqmlextensionplugin.h>
#include <core/dsQmlApplicationEngine.h>
#include <core/dsQmlEnvironment.h>
#include <ui/dsQmlClusterManager.h>
#include <settings/dsSettings.h>
#include <particles/dsFluidParticleField.h>
#include <particles/dsShaderParticleField.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <memory>

#include <QScopeGuard>
#include <QSGTextureProvider>
#include <QSGTexture>
#include <atomic>
Q_IMPORT_QML_PLUGIN(Dsqt_WafflesPlugin)
Q_IMPORT_QML_PLUGIN(Dsqt_CorePlugin)

// Real media URL resolution requires the application's DsQt engine, which the
// stock Qt Quick Test runner does not construct. Only initialize its local
// environment service; these tests must not start app settings or networking.
class PlaylistEngine : public dsqt::DsQmlApplicationEngine {
public:
    PlaylistEngine() {
        mQmlEnv = new dsqt::DsQmlEnvironment(this);
        idle()->setIdleTimeout(60000);
    }
};

class PlaylistTest : public QObject {
    Q_OBJECT
    // Resolve menu icons from the existing test assets without initializing app settings.
    class AssetUrls : public QQmlAbstractUrlInterceptor {
        QUrl intercept(const QUrl &url, DataType) override {
            const QString prefix = QStringLiteral("file:///data/");
            const QString path = url.toString();
            return path.startsWith(prefix)
                ? QUrl::fromLocalFile(QStringLiteral(DSQT_TEST_ASSET_DIR) + "/" + path.mid(prefix.size()))
                : url;
        }
    } assetUrls;
    PlaylistEngine engine;
    QQuickWindow window;
    std::unique_ptr<QQuickItem> view;
    bool pdfAvailable = false;
    QString pdfUnavailableReason;

    QJSValue evaluate(const QString &script) {
        auto result = engine.evaluate(script);
        if (result.isError()) QTest::qFail(qPrintable(result.toString()), __FILE__, __LINE__);
        return result;
    }
    QByteArray menuFixture(QByteArray source) {
        // Replay the pre-change visual for controlled comparison without changing the library.
        const QString legacy = qEnvironmentVariable("DSQT_MENU_LEGACY_DIR");
        if (!legacy.isEmpty()) {
            source.replace("import Dsqt.Core", QByteArray("import Dsqt.Core\nimport \"")
                + QUrl::fromLocalFile(legacy).toEncoded() + "\" as Legacy");
            source.replace("DsQuickMenu {", "Legacy.DsQuickMenu {");
        }
        return source;
    }
    void createView(const QString &type, const QString &properties) {
        QQmlComponent component(&engine);
        component.loadFromModule("Dsqt.Waffles", type);
        QVERIFY2(component.isReady(), qPrintable(component.errorString()));
        view.reset(qobject_cast<QQuickItem *>(component.createWithInitialProperties(evaluate(properties).toVariant().toMap())));
        QVERIFY2(view, qPrintable(component.errorString()));
        QQmlEngine::setObjectOwnership(view.get(), QQmlEngine::CppOwnership);
        view->setParentItem(window.contentItem());
        view->setSize(QSizeF(640, 480));
        engine.globalObject().setProperty("view", engine.newQObject(view.get()));
    }
    QQuickItem *visualChild(QQuickItem *parent, const QString &name) {
        for (auto child : parent->childItems()) {
            if (child->objectName() == name) return child;
            if (auto match = visualChild(child, name)) return match;
        }
        return nullptr;
    }
    QObject *video(const char *name) {
        auto viewer = visualChild(view.get(), QString::fromLatin1(name));
        return viewer ? qvariant_cast<QObject *>(viewer->property("videoItem")) : nullptr;
    }
    int state(QObject *player) { return player->property("playbackState").toInt(); }
    QPointingDevice *touchDevice = QTest::createTouchDevice();

    void createAmbientWakeScene() {
        QQmlComponent component(&engine);
        component.setData(R"(
            import QtQuick
            import Dsqt.Core
            import Dsqt.Waffles
            DsWaffleStage {
                id: stage
                width: 640; height: 480
                required property var inputWindow
                required property url asset
                launcher: null; launcherButtonVisible: false; glassEnabled: false
                playlistFadeMs: 20
                property int actions: 0
                property int hotspots: 0
                property int mousePresses: 0
                property int touchPresses: 0
                property int wheels: 0
                DsIdle {
                    areaItemTarget: stage.inputWindow
                    idleTimeout: 60000
                    onIdleEnded: stage.hideAmbient()
                }
                // Exercise a retained foreground above the normal viewer/modal layers.
                Item {
                    anchors.fill: parent; z: 150
                    MouseArea {
                        anchors.fill: parent; acceptedButtons: Qt.AllButtons
                        onPressed: stage.mousePresses++
                        onWheel: stage.wheels++
                    }
                    MultiPointTouchArea {
                        anchors.fill: parent; mouseEnabled: false
                        onPressed: points => stage.touchPresses += points.length
                    }
                    DsCustomLayoutMedia {
                        anchors.fill: parent
                        item: ({uid: "background", media: {type: "image", filepath: stage.asset},
                            hotspots: [{uid: "link", x: 0, y: 0, w: 0.5, h: 1, target: "destination"}]})
                        onContentRequested: stage.hotspots++
                    }
                    MouseArea {
                        x: 400; y: 160; width: 160; height: 160
                        acceptedButtons: Qt.AllButtons
                        onPressed: stage.mousePresses++
                        onClicked: stage.actions++
                    }
                }
            }
        )", QUrl("qrc:/ambient-wake-regression.qml"));
        QVERIFY2(component.isReady(), qPrintable(component.errorString()));
        view.reset(qobject_cast<QQuickItem *>(component.createWithInitialProperties({
            {"inputWindow", QVariant::fromValue(&window)},
            {"asset", QUrl::fromLocalFile(QStringLiteral(DSQT_TEST_ASSET_DIR) + "/media/earth.gif")}
        })));
        QVERIFY2(view, qPrintable(component.errorString()));
        QQmlEngine::setObjectOwnership(view.get(), QQmlEngine::CppOwnership);
        view->setParentItem(window.contentItem());
        engine.globalObject().setProperty("view", engine.newQObject(view.get()));
        evaluate("view.showAmbient({ambient:true,slides:[{uid:'ambient'}]})");
        QVERIFY(view->property("ambientShown").toBool());
        QTest::qWait(100);
    }

    void createInputScene(bool menu) {
        const QByteArray foreground = menu ? R"(
            DsQuickMenu {
                id: overlay
                objectName: "overlay"
                x: 320; y: 240
                innerRadius: 60; outerRadius: 120
                revealDuration: 0; segmentStagger: 0; closeTimer: 0
                model: [{iconText: "Open"}, {iconText: "Unavailable", available: false}]
                state: "On"
                onItemSelected: scene.actions++
            }
        )" : R"(
            DsTitledMediaViewer {
                id: overlay
                objectName: "overlay"
                x: 160; y: 140
                viewerWidth: 300; viewerHeight: 200
                minWidth: 50; minHeight: 50
                selected: true; controlsIdleMs: 0
                glassEnabled: false; pinchEnabled: true
                model: ({title: "Viewer", media: {type: "image", filepath: scene.asset}})
                controls: [
                    DsControlSet {
                        edge: DsControlSet.TopOuter
                        height: 44
                        Rectangle { anchors.fill: parent; color: "gray" }
                        DragHandler { target: overlay }
                        Button {
                            objectName: "viewerButton"
                            anchors.right: parent.right
                            width: 44; height: 44
                            onClicked: scene.actions++
                        }
                    }
                ]
            }
        )";
        QQmlComponent component(&engine);
        component.setData(R"(
            import QtQuick
            import QtQuick.Controls.Basic
            import Dsqt.Core
            import Dsqt.Waffles
            Item {
                id: scene
                width: 640; height: 480
                required property url asset
                property int underneath: 0
                property int actions: 0
                DsCustomLayoutMedia {
                    anchors.fill: parent
                    item: ({uid: "background", media: {type: "image", filepath: scene.asset},
                        hotspots: [{uid: "link", x: 0, y: 0, w: 1, h: 1, target: "destination"}]})
                    onContentRequested: scene.underneath++
                }
        )" + foreground + "\n}", QUrl("qrc:/input-regression.qml"));
        QVERIFY2(component.isReady(), qPrintable(component.errorString()));
        view.reset(qobject_cast<QQuickItem *>(component.createWithInitialProperties({
            {"asset", QUrl::fromLocalFile(QStringLiteral(DSQT_TEST_ASSET_DIR) + "/media/earth.gif")}
        })));
        QVERIFY2(view, qPrintable(component.errorString()));
        QQmlEngine::setObjectOwnership(view.get(), QQmlEngine::CppOwnership);
        view->setParentItem(window.contentItem());
        QTest::qWait(300); // Settle control/reveal animations before hit testing.
    }

    void createMediaScene(const QString &overlayType = {}, const QUrl &pdfUrl = {}, bool usePdf = true) {
        QQmlComponent component(&engine);
        component.setData(R"(
            import QtQuick
            import Dsqt.Core
            import Dsqt.Waffles
            Item {
                id: scene
                width: 640; height: 480
                required property url pdfUrl
                required property url imageUrl
                required property string overlayType
                required property bool usePdf
                property int underneath: 0
                property int underneathWheels: 0
                MouseArea {
                    anchors.fill: parent
                    onWheel: scene.underneathWheels++
                }
                DsCustomLayoutMedia {
                    anchors.fill: parent
                    item: ({uid: "background", media: {type: "image", filepath: scene.imageUrl},
                        hotspots: [{uid: "link", x: 0, y: 0, w: 1, h: 1, target: "destination"}]})
                    onContentRequested: scene.underneath++
                }
                TitledMediaViewer {
                    objectName: "pdfViewer"
                    x: 80; y: 90
                    viewerWidth: 480; viewerHeight: 340
                    minWidth: 50; minHeight: 50
                    selected: true; controlsIdleMs: 0
                    glassEnabled: false; pinchEnabled: true
                    mediaFillMode: Image.PreserveAspectFit
                    model: ({title: "Background", media: {type: scene.usePdf ? "pdf" : "image",
                        filepath: scene.usePdf ? scene.pdfUrl : scene.imageUrl}})
                }
                DsQuickMenu {
                    objectName: "menuOverlay"
                    visible: scene.overlayType === "menu"
                    x: 320; y: 220
                    innerRadius: 60; outerRadius: 120
                    revealDuration: 0; segmentStagger: 0; closeTimer: 0
                    model: [{iconText: "Open"}, {iconText: "Unavailable", available: false}]
                    state: scene.overlayType === "menu" ? "On" : "Off"
                }
                TitledMediaViewer {
                    objectName: "viewerOverlay"
                    visible: scene.overlayType === "viewer"
                    x: 160; y: 140
                    viewerWidth: 300; viewerHeight: 200
                    minWidth: 50; minHeight: 50
                    selected: true; controlsIdleMs: 0
                    glassEnabled: false; pinchEnabled: true
                    model: ({title: "Overlay", media: {type: "image", filepath: scene.imageUrl}})
                }
            }
        )", QUrl("qrc:/pdf-input-regression.qml"));
        QVERIFY2(component.isReady(), qPrintable(component.errorString()));
        const QString assets = QStringLiteral(DSQT_TEST_ASSET_DIR);
        view.reset(qobject_cast<QQuickItem *>(component.createWithInitialProperties({
            {"pdfUrl", pdfUrl.isEmpty() ? QUrl::fromLocalFile(assets + "/media/sample.pdf") : pdfUrl},
            {"imageUrl", QUrl::fromLocalFile(assets + "/media/earth.gif")},
            {"overlayType", overlayType}, {"usePdf", usePdf}
        })));
        QVERIFY2(view, qPrintable(component.errorString()));
        QQmlEngine::setObjectOwnership(view.get(), QQmlEngine::CppOwnership);
        view->setParentItem(window.contentItem());
        if (usePdf) {
            QTRY_VERIFY_WITH_TIMEOUT(pdfPageView(), 10000);
            QTRY_COMPARE_WITH_TIMEOUT(pdfPageView()->property("status").toInt(), 1, 10000);
        }
        QTest::qWait(300);
    }

    void createPanelScene(const QString &type, bool overPdf = false, bool customLauncher = false) {
        createMediaScene({}, {}, overPdf); QVERIFY(view);
        auto mediaViewer = visualChild(view.get(), "pdfViewer"); QVERIFY(mediaViewer);
        mediaViewer->setProperty("contentLocked", true);
        mediaViewer->setVisible(overPdf);
        const QString panelType = type == "launcher-custom" ? "launcher" : type;
        QByteArray launcherVisuals;
        if (customLauncher || type == "launcher-custom") launcherVisuals = R"(
            headerComponent: Component {
                Item {
                    id: customHeader; objectName: "customLauncherHeader"
                    property var launcher: null
                    signal viewModeRequested(string mode)
                    implicitHeight: 130
                    Text {
                        anchors.top: parent.top; anchors.topMargin: 28
                        anchors.left: parent.left; anchors.leftMargin: 24
                        text: customHeader.launcher ? customHeader.launcher.title : ""
                        color: "white"
                    }
                    Row {
                        x: 24; y: 80; spacing: 14
                        Repeater {
                            model: ["Content", "Search"]
                            delegate: Rectangle {
                                required property string modelData
                                property string label: modelData
                                width: 130; height: 46; color: "#31556b"
                                Text { anchors.centerIn: parent; text: parent.label; color: "white" }
                                TapHandler {
                                    gesturePolicy: TapHandler.ReleaseWithinBounds
                                    onTapped: customHeader.viewModeRequested(parent.label.toLowerCase())
                                }
                            }
                        }
                    }
                }
            }
            rowComponent: Component {
                Rectangle {
                    id: customRow; objectName: "customLauncherRow"
                    property var launcher: null
                    property var entry: null
                    property bool selected: false
                    implicitHeight: 64; color: "#253848"
                    Text {
                        anchors.fill: parent; anchors.margins: 12
                        text: customRow.entry ? customRow.entry.title : ""
                        font.pixelSize: customRow.launcher ? customRow.launcher.fontSize(14) : 14
                        color: "white"; verticalAlignment: Text.AlignVCenter; elide: Text.ElideRight
                    }
                    // No input handler: activation must remain in DsContentLauncher.
                }
            }
        )";
        const QMap<QString, QByteArray> panels = {
            {"launcher", R"(
                DsContentLauncher {
                    id: overlay; objectName: "panel"
                    x: 100; y: 20; viewerWidth: 400; viewerHeight: 400
                    stage: null; model: adapter; glassEnabled: false
                    Component.onCompleted: { x = 100; y = 20 }
                    onOpenRequested: host.actions++
        )" + launcherVisuals + R"(
                }
            )"},
            {"presentation", R"(
                PresentationController {
                    id: overlay; objectName: "panel"
                    _placed: true; x: 150; y: 220; shown: true
                    playlist: playlistStub
                    onCloseRequested: { host.actions++; shown = false }
                }
            )"},
            {"fullscreen", R"(
                FullscreenController {
                    id: overlay; objectName: "panel"
                    _placed: true; x: 100; y: 220; shown: true
                    viewer: host.mediaViewer
                }
            )"},
            {"keyboard", R"(
                DsFloatingKeyboard {
                    id: overlay; objectName: "panel"
                    x: 100; y: 100; kbWidth: 400
                    onCloseRequested: { host.actions++; visible = false }
                }
            )"},
            {"viewer", R"(
                TitledMediaViewer {
                    id: overlay; objectName: "panel"
                    x: 160; y: 140; viewerWidth: 300; viewerHeight: 200
                    minWidth: 50; minHeight: 50; selected: true; controlsIdleMs: 0
                    glassEnabled: false; pinchEnabled: true
                    model: ({title:"Overlay",media:{type:"image",filepath:host.asset}})
                }
            )"},
            {"menu", R"(
                DsQuickMenu {
                    id: overlay; objectName: "panel"
                    x: 320; y: 220; innerRadius: 60; outerRadius: 120
                    revealDuration: 0; segmentStagger: 0; closeTimer: 0
                    model: [{iconText:"Open"},{iconText:"Unavailable",available:false}]
                    state: "On"
                    onItemSelected: host.actions++
                }
            )"},
            {"whiteboard", R"(
                DsWhiteboard {
                    id: overlay; objectName: "panel"
                    x: 100; y: 60; width: 440; height: 340; solidBackground: false
                    controls: [WhiteboardControls {}]
                }
            )"},
            {"fullscreen-stage", R"(
                DsWaffleStage {
                    id: overlay; objectName: "panel"
                    anchors.fill: parent; launcher: null; glassEnabled: false
                    fullscreenMargin: 150; fullscreenDuration: 0
                    viewerEnterAnimation: 0; viewerExitAnimation: 0
                    Component.onCompleted: Qt.callLater(() => {
                        overlay.openViewer({stage:overlay,model:{title:"Fullscreen",
                            media:{type:"image",filepath:host.asset}}});
                        overlay.setFullscreen(overlay._selectedViewer, true);
                    })
                }
            )"},
            {"launcher-button", R"(
                DsWaffleStage {
                    id: overlay; objectName: "panel"
                    anchors.fill: parent; glassEnabled: false
                    launcher: Component { DsContentLauncher { shown: false; glassEnabled: false } }
                    launcherModel: adapter
                }
            )"}
        };
        QVERIFY(panels.contains(panelType));
        QQmlComponent component(&engine);
        component.setData(R"(
            import QtQuick
            import Dsqt.Core
            import Dsqt.Waffles
            Item {
                id: host; objectName: "panelHost"
                anchors.fill: parent
                required property url asset
                required property Item mediaViewer
                property int actions: 0
                QtObject {
                    id: playlistStub; objectName: "playlistStub"
                    property int index: 1
                    property int count: 3
                    property bool paused: false
                    function prev() { index--; host.actions++ }
                    function next() { index++; host.actions++ }
                }
                QtObject {
                    id: adapter; objectName: "launcherAdapter"
                    property var displayedItems: Array.from({length:20}, (_, i) => ({
                        uid:"item"+i,title:"Item "+i,kind:"image",hasChildren:false,
                        thumbnail:"",media:{type:"image",filepath:host.asset}}))
                    property var currentPlaylist: null
                    property var path: []
                    property bool atRoot: true
                    property string searchQuery: ""
                    property var searchKinds: []
                    property var searchTypeUids: []
                    property var searchResults: displayedItems
                    function enter(item) { host.actions++ }
                    function back() { host.actions++ }
                    function setSearchFilter(filter) { searchKinds = filter.kinds; searchTypeUids = filter.typeUids }
                }
        )" + panels.value(panelType) + "\n}", QUrl("qrc:/panel-input-regression.qml"));
        QVERIFY2(component.isReady(), qPrintable(component.errorString()));
        auto host = qobject_cast<QQuickItem *>(component.createWithInitialProperties({
            {"asset", QUrl::fromLocalFile(QStringLiteral(DSQT_TEST_ASSET_DIR) + "/media/earth.gif")},
            {"mediaViewer", QVariant::fromValue(mediaViewer)}
        }));
        QVERIFY2(host, qPrintable(component.errorString()));
        host->setParent(view.get());
        host->setParentItem(view.get());
        QTest::qWait(300);
    }

    QQuickItem *itemWithProperty(QQuickItem *parent, const char *name, const QVariant &value) {
        for (auto child : parent->childItems()) {
            if (child->isVisible() && child->property(name) == value) return child;
            if (auto found = itemWithProperty(child, name, value)) return found;
        }
        return nullptr;
    }
    QPoint centerOf(QQuickItem *item) {
        return item->mapToScene(QPointF(item->width()/2, item->height()/2)).toPoint();
    }

    QObject *hotspotHover() {
        auto hotspot = visualChild(view.get(), "hotspot:link");
        if (hotspot)
            for (auto child : hotspot->children())
                if (child->property("hovered").isValid()) return child;
        return nullptr;
    }

    void createStageScene(bool pdfCreatedLast, bool locked, bool pdfForeground = false,
                          const QString &backgroundType = "pdf") {
        createView("DsWaffleStage", R"(({launcher:null,launcherButtonVisible:false,
            glassEnabled:false,controlsIdleMs:0,viewerEnterAnimation:0,viewerExitAnimation:0}))");
        QVERIFY(view);
        QQmlComponent backdropComponent(&engine);
        backdropComponent.loadFromModule("Dsqt.Waffles", "DsCustomLayoutMedia");
        QVERIFY2(backdropComponent.isReady(), qPrintable(backdropComponent.errorString()));
        auto backdrop = qobject_cast<QQuickItem *>(backdropComponent.createWithInitialProperties({
            {"objectName", "hotspotBackdrop"}, {"width", 640}, {"height", 480},
            {"item", evaluate(R"(({uid:"backdrop",media:{type:"image",filepath:imageUrl},
                hotspots:[{uid:"link",x:0,y:0,w:1,h:1,target:"destination"}]}))").toVariant()}
        }));
        QVERIFY(backdrop);
        backdrop->setParent(view.get());
        backdrop->setParentItem(qobject_cast<QQuickItem *>(evaluate("view.getLayer('presentation')").toQObject()));
        engine.globalObject().setProperty("pdfUrl", QUrl::fromLocalFile(
            QStringLiteral(DSQT_TEST_ASSET_DIR) + "/media/sample.pdf").toString());
        engine.globalObject().setProperty("pdfCreatedLast", pdfCreatedLast);
        engine.globalObject().setProperty("pdfLocked", locked);
        engine.globalObject().setProperty("pdfForeground", pdfForeground);
        engine.globalObject().setProperty("backgroundType", backgroundType);
        evaluate(R"(
            {
                const common = {stage:view, minWidth:50, minHeight:50,
                    mediaFillMode:1, pinchEnabled:true};
                const image = Object.assign({}, common, {objectName:"viewerOverlay",
                    x:160,y:140,viewerWidth:300,viewerHeight:200,contentLocked:pdfForeground,
                    model:{title:"Foreground",media:{type:pdfForeground ? "pdf" : "image",
                        filepath:pdfForeground ? pdfUrl : imageUrl}}});
                const pdf = Object.assign({}, common, {objectName:"pdfViewer",
                    x:80,y:90,viewerWidth:480,viewerHeight:340,contentLocked:pdfLocked,
                    model:{title:"Background",media:{type:backgroundType,
                        filepath:backgroundType === "pdf" ? pdfUrl : imageUrl}}});
                view.openViewer(pdfCreatedLast ? image : pdf);
                view.openViewer(pdfCreatedLast ? pdf : image);
                view.selectViewer(view.getLayer("viewer").children.find(
                    child => child.objectName === "viewerOverlay"));
            }
        )");
        if (backgroundType == "pdf") {
            QTRY_VERIFY_WITH_TIMEOUT(pdfPageView(), 10000);
            QTRY_COMPARE_WITH_TIMEOUT(pdfPageView()->property("status").toInt(), 1, 10000);
        }
        if (pdfForeground) {
            QTRY_VERIFY_WITH_TIMEOUT(pdfPageView("viewerOverlay"), 10000);
            QTRY_COMPARE_WITH_TIMEOUT(pdfPageView("viewerOverlay")->property("status").toInt(), 1, 10000);
        }
        QTest::qWait(300);
    }

    QQuickItem *pdfPageView(const QString &viewerName = "pdfViewer") {
        auto viewer = visualChild(view.get(), viewerName);
        if (!viewer) return nullptr;
        auto media = qvariant_cast<QObject *>(viewer->property("mediaViewer"));
        if (!media) return nullptr;
        auto pdf = qobject_cast<QQuickItem *>(qvariant_cast<QObject *>(media->property("mediaItem")));
        if (!pdf) return nullptr;
        // PdfScrollablePageView is the direct visual child of DsPdfViewer.
        for (auto child : pdf->childItems())
            if (child->property("renderScale").isValid()) return child;
        return nullptr;
    }

    void createClusterScene(const QString &receiver) {
        QQmlComponent component(&engine);
        const QByteArray input = receiver == "button" ? R"(
            Button { anchors.fill: parent; onClicked: scene.actions++ }
        )" : receiver == "handler" ? R"(
            TapHandler { onTapped: scene.actions++ }
        )" : R"(
            MouseArea { anchors.fill: parent; onClicked: scene.actions++ }
        )";
        component.setData(R"(
            import QtQuick
            import QtQuick.Controls
            import Dsqt.Core
            Item {
                id: scene
                width: 640; height: 480
                property int actions: 0
                property int menus: 0
                property int releases: 0
                Item {
                    width: 640; height: 480
        )" + input + R"(
                }
                DsClusterManager {
                    id: clusterInput
                    objectName: "clusterInput"
                    anchors.fill: parent
                    minClusterTouchCount: 5
                    minClusterSeperation: 150
                    boundingBoxSize: 200
                    triggerTime: 0.01
                    onTriggerableChanged: (ready, cluster) => { if (ready) scene.menus++; }
                    onTriggered: cluster => scene.releases++
                }
            }
        )", QUrl("qrc:/cluster-input-regression.qml"));
        QVERIFY2(component.isReady(), qPrintable(component.errorString()));
        view.reset(qobject_cast<QQuickItem *>(component.create()));
        QVERIFY2(view, qPrintable(component.errorString()));
        QQmlEngine::setObjectOwnership(view.get(), QQmlEngine::CppOwnership);
        view->setParentItem(window.contentItem());
        QTest::qWait(50);
    }

    void createIdleControlsScene(bool fullscreen, const QString &mediaType = "image") {
        createView("DsWaffleStage", R"(({launcher:null,launcherButtonVisible:false,glassEnabled:false,
            controlsIdleMs:0,fullscreenDuration:0,fullscreenMargin:0,
            viewerEnterAnimation:0,viewerExitAnimation:0}))");
        QVERIFY(view);
        const QString file = mediaType == "pdf" ? "/media/sample.pdf" : "/media/earth.gif";
        engine.globalObject().setProperty("idleAsset", QUrl::fromLocalFile(
            QStringLiteral(DSQT_TEST_ASSET_DIR) + file).toString());
        engine.globalObject().setProperty("idleMediaType", mediaType);
        evaluate(R"(
            view.openViewer({stage:view,objectName:"pdfViewer",x:140,y:140,
                viewerWidth:320,viewerHeight:230,minWidth:50,minHeight:50,
                contentLocked:true,matchAspectRatio:false,
                model:{title:"Idle controls",media:{type:idleMediaType,filepath:idleAsset}}});
        )");
        auto viewer = visualChild(view.get(), "pdfViewer"); QVERIFY(viewer);
        engine.globalObject().setProperty("idleViewer", engine.newQObject(viewer));
        if (mediaType == "pdf") {
            QTRY_VERIFY_WITH_TIMEOUT(pdfPageView(), 10000);
            QTRY_COMPARE_WITH_TIMEOUT(pdfPageView()->property("status").toInt(), 1, 10000);
        }
        if (fullscreen) evaluate("view.setFullscreen(idleViewer, true)");
        QTest::qWait(300);
        QTest::mouseMove(&window, QPoint(5,5));
    }

    void dragAt(const QPoint &position, const QPoint &delta, bool touch) {
        auto sequence = QTest::touchEvent(&window, touchDevice, false);
        if (touch) sequence.press(0, position, &window).commit();
        else QTest::mousePress(&window, Qt::LeftButton, Qt::NoModifier, position);
        for (int step = 1; step <= 4; ++step) {
            const QPoint next = position + delta * step / 4;
            if (touch) {
                sequence.move(0, next, &window).commit();
                QTest::qWait(20);
            } else QTest::mouseMove(&window, next, 20);
        }
        if (touch) sequence.release(0, position + delta, &window).commit();
        else QTest::mouseRelease(&window, Qt::LeftButton, Qt::NoModifier, position + delta);
        QCoreApplication::processEvents();
    }

    void pinchAt(const QPoint &center) {
        auto sequence = QTest::touchEvent(&window, touchDevice, false);
        sequence.press(0, center - QPoint(20, 0), &window)
                .press(1, center + QPoint(20, 0), &window).commit();
        for (int offset : {30, 40, 50, 60}) {
            sequence.move(0, center - QPoint(offset, 0), &window)
                    .move(1, center + QPoint(offset, 0), &window).commit();
            QTest::qWait(20);
        }
        sequence.release(0, center - QPoint(60, 0), &window)
                .release(1, center + QPoint(60, 0), &window).commit();
        QCoreApplication::processEvents();
    }

    void wheelAt(const QPoint &position, Qt::KeyboardModifiers modifiers = Qt::NoModifier) {
        QTest::mouseMove(&window, position, 20);
        QWheelEvent event(position, window.mapToGlobal(position), QPoint(), QPoint(0, -120),
                          Qt::NoButton, modifiers, Qt::NoScrollPhase, false);
        // Keep synthetic wheel time after preceding QTest mouse events.
        event.setTimestamp(QTest::lastMouseTimestamp += 20);
        QCoreApplication::sendEvent(&window, &event);
        QTest::qWait(250);
    }

    void clickAt(const QPoint &position, bool touch) {
        if (touch) {
            auto sequence = QTest::touchEvent(&window, touchDevice, false);
            sequence.press(0, position, &window).commit();
            QTest::qWait(20);
            sequence.release(0, position, &window).commit();
        } else {
            QTest::mouseClick(&window, Qt::LeftButton, Qt::NoModifier, position);
        }
        QCoreApplication::processEvents();
    }


    void createQuickMenuHostScene(bool customVisual = false) {
        QQmlComponent component(&engine);
        component.setData(R"(
            import QtQuick
            import Dsqt.Core
            Item {
                id: scene
                width: 640; height: 480
                property bool customVisual: false
                property int actions: 0
                property int underneath: 0
                property int timeout: 0
                property point selectedPosition
                property alias host: host
                TapHandler { onTapped: scene.underneath++ }
                DsQuickMenuHost {
                    id: host
                    anchors.fill: parent
                    triggerTime: 0.01
                    model: [{iconText:"Open"}, {iconText:"Disabled", available:false}]
                    menuComponent: scene.customVisual ? alternate : standard
                    onItemSelected: (index, position) => {
                        scene.actions++;
                        scene.selectedPosition = position;
                    }
                }
                Component {
                    id: standard
                    DsQuickMenu {
                        objectName: "hostVisual"
                        innerRadius: 60; outerRadius: 120
                        closeTimer: scene.timeout
                        revealDuration: 0; segmentStagger: 0
                    }
                }
                Component {
                    id: alternate
                    Rectangle {
                        id: visual
                        objectName: "hostVisual"
                        property list<var> model
                        property var config
                        property color highlightColor
                        property real outerRadius: 70
                        signal itemSelected(int index, point position)
                        signal closed()
                        width: 140; height: 140; color: highlightColor
                        transform: Translate { x:-70; y:-70 }
                        visible: false
                        function openMenu(touch) { visible = true; }
                        function closeMenu() {
                            if (!visible) return;
                            visible = false;
                            Qt.callLater(visual.closed);
                        }
                        function updatePoint(point) {}
                        function releaseGesture() {}
                        MouseArea {
                            anchors.fill: parent
                            onClicked: visual.itemSelected(0, visual.mapToGlobal(width/2, height/2))
                        }
                    }
                }
            }
        )", QUrl("qrc:/menu-host-regression.qml"));
        QVERIFY2(component.isReady(), qPrintable(component.errorString()));
        view.reset(qobject_cast<QQuickItem *>(component.createWithInitialProperties({{"customVisual",customVisual}})));
        QVERIFY2(view, qPrintable(component.errorString()));
        QQmlEngine::setObjectOwnership(view.get(), QQmlEngine::CppOwnership);
        view->setParentItem(window.contentItem());
        engine.globalObject().setProperty("view", engine.newQObject(view.get()));
        QTest::qWait(30);
    }

    void createWaffleMenuScene() {
        QQmlComponent component(&engine);
        component.setData(R"(
            import QtQuick
            import Dsqt.Core
            import Dsqt.Waffles
            Item {
                id: scene
                width: 640; height: 480
                property alias stage: stage
                property alias menu: menu
                property int customActions: 0
                property int ambientRequests: 0
                property bool customAvailable: true
                property point customPosition
                DsWaffleStage {
                    id: stage
                    anchors.fill: parent
                    glassEnabled: false; controlsIdleMs: 0
                    launcherButtonVisible: false
                    fullscreenDuration: 0
                    viewerAnimationDuration: 0
                    viewerEnterAnimation: 0; viewerExitAnimation: 0
                    launcher: Component {
                        Item {
                            property var stage
                            property var model
                            property string viewMode: "content"
                            property bool shown: false
                            width: 100; height: 60
                        }
                    }
                }
                DsWaffleQuickMenu {
                    id: menu
                    anchors.fill: parent
                    stage: scene.stage
                    ambientAvailable: true
                    actionOverrides: ({
                        help: {iconText:"Help",available:scene.customAvailable,
                            trigger: position => {scene.customActions++;scene.customPosition=position;}}
                    })
                    onAmbientRequested: scene.ambientRequests++
                }
            }
        )", QUrl("qrc:/waffle-menu-regression.qml"));
        QVERIFY2(component.isReady(), qPrintable(component.errorString()));
        view.reset(qobject_cast<QQuickItem *>(component.create()));
        QVERIFY2(view, qPrintable(component.errorString()));
        QQmlEngine::setObjectOwnership(view.get(), QQmlEngine::CppOwnership);
        view->setParentItem(window.contentItem());
        engine.globalObject().setProperty("view", engine.newQObject(view.get()));
        evaluate(R"(
            function menuAction(id) {
                const index=view.menu.actionController.entries.findIndex(entry=>entry.action===id);
                view.menu.actionController.trigger(index,view.stage.mapToGlobal(320,240));
            }
        )");
        QTest::qWait(30);
    }


    void createParticlePlaylistScene(bool ambient = false) {
        QQmlComponent component(&engine);
        component.setData(R"(
            import QtQuick
            import Dsqt.Waffles
            DsPlaylistViewer {
                id: playlist
                width: 640; height: 480
                fadeMs: 0; transitionDuration: 0
                templateByTypeUid: ({"particle": particleTemplate})
                Component {
                    id: particleTemplate
                    DsParticleTextTemplate {
                        particleCount: 500
                        formationSeconds: 0.2
                        dissolveSeconds: 0.4
                        dissolveLeadSeconds: 0.25
                    }
                }
                fallbackTemplate: Component {
                    Rectangle {
                        objectName: "incomingPlainSlide"
                        property var slide
                        color: Qt.rgba(0.07, 0.2, 0.34, 1)
                    }
                }
                slides: [
                    {uid:"first",typeUid:"particle",holdTime:1,record:{particle_text:"RANDOM LETTERS"}},
                    {uid:"second",typeUid:"plain",holdTime:1},
                    {uid:"third",typeUid:"particle",holdTime:1,record:{particle_text:"ANOTHER MESSAGE"}}
                ]
            }
        )", QUrl());
        QVERIFY2(component.isReady(),qPrintable(component.errorString()));
        view.reset(qobject_cast<QQuickItem *>(component.create()));
        QVERIFY2(view,qPrintable(component.errorString()));
        QQmlEngine::setObjectOwnership(view.get(),QQmlEngine::CppOwnership);
        view->setParentItem(window.contentItem());
        engine.globalObject().setProperty("view",engine.newQObject(view.get()));
        view->setProperty("ambient",ambient);
    }

private slots:
    void initTestCase() {
        engine.addUrlInterceptor(&assetUrls);
        // Probe once. CI requires a working PDF plugin; local kits may omit this optional module.
        QQmlComponent pdfModule(&engine);
        pdfModule.setData("import QtQuick.Pdf\nPdfDocument {}", QUrl());
        QTRY_VERIFY_WITH_TIMEOUT(pdfModule.status() != QQmlComponent::Loading, 10000);
        pdfAvailable = pdfModule.isReady();
        pdfUnavailableReason = "Qt Quick PDF is unavailable: " + pdfModule.errorString();
        // An installed but broken plugin is a setup failure, not an optional-feature skip.
        QVERIFY2(pdfAvailable || pdfModule.errorString().contains("module \"QtQuick.Pdf\" is not installed"),
                 qPrintable(pdfUnavailableReason));
        if (qEnvironmentVariableIntValue("DSQT_TEST_REQUIRE_PDF") != 0)
            QVERIFY2(pdfAvailable, qPrintable(pdfUnavailableReason));
        window.resize(640, 480);
        if(!qEnvironmentVariableIsEmpty("DSQT_FLASH_DIR")) window.setColor(Qt::black);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        engine.globalObject().setProperty("videoUrl", QUrl::fromLocalFile(
            QStringLiteral(DSQT_TEST_ASSET_DIR) + "/videos/big_buck_bunny.mp4").toString());
        engine.globalObject().setProperty("imageUrl", QUrl::fromLocalFile(
            QStringLiteral(DSQT_TEST_ASSET_DIR) + "/media/earth.gif").toString());
        evaluate(R"(
            function videoSlide(uid, autoplay) {
                return {uid:uid,holdTime:1,record:{autoplay:autoplay,loop:true},
                    media:{type:'video',filepath:videoUrl}};
            }
            function layoutSlide() {
                return {uid:'layout',layout:{frameUid:'test',headline:'',subHeadline:'',tagline:'',
                    background:videoSlide('background',true).media,
                    frames:[{uid:'test',width:640,height:480,items:[{
                        uid:'tile',x:0,y:0,w:1,h:1,media:videoSlide('tile',true).media,
                        autoplay:true,loop:true,volume:0,touchEvents:true,
                        hotspots:[{uid:'link',x:0.2,y:0.2,w:0.2,h:0.2,title:'Open content',target:'destination'}]
                    }]}]}};
            }
        )");
    }
    void cleanup() {
        // Virtual keyboards share the window's input context across test fixtures.
        window.contentItem()->forceActiveFocus();
        QGuiApplication::inputMethod()->hide();
        QCoreApplication::processEvents();
        engine.globalObject().setProperty("view", QJSValue());
        view.reset();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        window.resize(640, 480);
    }
    void mediaPausesAndResumesAtSamePosition() {
        createView("DsMediaTemplate", "({slide:videoSlide('video',true)})"); QVERIFY(view);
        QTRY_VERIFY_WITH_TIMEOUT(video("mv"), 10000);
        auto player = video("mv"); player->setProperty("volume", 0);
        QTRY_COMPARE_WITH_TIMEOUT(state(player), QMediaPlayer::PlayingState, 10000);
        QTRY_VERIFY_WITH_TIMEOUT(player->property("position").toInt() > 200, 10000);
        view->setProperty("paused", true);
        QTRY_COMPARE(state(player), QMediaPlayer::PausedState);
        const int position = player->property("position").toInt();
        QTest::qWait(250);
        QCOMPARE(player->property("position").toInt(), position);
        view->setProperty("paused", false);
        QTRY_COMPARE(state(player), QMediaPlayer::PlayingState);
        QTRY_VERIFY(player->property("position").toInt() > position);
    }
    void ambientRestoresStandalonePlayback_data() {
        QTest::addColumn<int>("initialState");
        QTest::newRow("playing") << int(QMediaPlayer::PlayingState);
        QTest::newRow("paused") << int(QMediaPlayer::PausedState);
        QTest::newRow("stopped") << int(QMediaPlayer::StoppedState);
    }
    void ambientRestoresStandalonePlayback() {
        QFETCH(int,initialState);
        createView("DsWaffleStage","({launcher:null,launcherButtonVisible:false,glassEnabled:false,playlistFadeMs:0})");
        QVERIFY(view);
        evaluate("view.openViewer({objectName:'foreground',model:{media:videoSlide('v',true).media}})");
        auto foreground=visualChild(view.get(),"foreground"); QVERIFY(foreground);
        auto media=foreground->property("mediaViewer").value<QObject *>(); QVERIFY(media);
        QTRY_VERIFY_WITH_TIMEOUT(media->property("videoItem").value<QObject *>(),10000);
        auto player=media->property("videoItem").value<QObject *>();
        player->setProperty("volume",0);
        QTRY_COMPARE_WITH_TIMEOUT(state(player),QMediaPlayer::PlayingState,10000);
        QTRY_VERIFY(player->property("position").toInt()>100);
        if(initialState!=QMediaPlayer::PlayingState)
            QVERIFY(QMetaObject::invokeMethod(player,initialState==QMediaPlayer::PausedState?"pause":"stop"));
        QTRY_COMPARE(state(player),initialState);
        evaluate("view.showAmbient({ambient:true,slides:[]})");
        QVERIFY(view->property("foregroundPlaybackSuspended").toBool());
        QTRY_COMPARE(state(player),initialState==QMediaPlayer::PlayingState?int(QMediaPlayer::PausedState):initialState);
        const auto position=player->property("position").toInt();
        QTest::qWait(200);
        QCOMPARE(player->property("position").toInt(),position);
        // Replacing ambient must not briefly restore foreground playback.
        QSignalSpy changes(player,SIGNAL(playbackStateChanged()));
        QVERIFY(changes.isValid());
        evaluate("view.showAmbient({ambient:true,slides:[]})");
        QTest::qWait(100);
        QCOMPARE(changes.count(),0);
        evaluate("view.hideAmbient()");
        QTRY_VERIFY(!view->property("ambientShown").toBool());
        QTRY_COMPARE(state(player),initialState);
        if(initialState!=QMediaPlayer::PlayingState) {
            QTest::qWait(100);
            QCOMPARE(player->property("position").toInt(),position);
        }
    }

    void suspensionPreservesTemplatePlayback_data() {
        QTest::addColumn<QString>("type");
        QTest::addColumn<int>("initialState");
        for(const QString &type:{"DsMediaTemplate","DsCustomLayoutTemplate"})
            for(int state:{int(QMediaPlayer::PlayingState),int(QMediaPlayer::PausedState),int(QMediaPlayer::StoppedState)})
                QTest::newRow(qPrintable(type+QString::number(state))) << type << state;
    }
    void suspensionPreservesTemplatePlayback() {
        QFETCH(QString,type); QFETCH(int,initialState);
        createView(type,type=="DsMediaTemplate"?"({slide:videoSlide('v',true)})":"({slide:layoutSlide()})");
        QVERIFY(view);
        QList<QObject *> players;
        for(const char *name:type=="DsMediaTemplate"?QList<const char *>{"mv"}:QList<const char *>{"background","viewer"}) {
            QTRY_VERIFY_WITH_TIMEOUT(video(name),10000);
            auto player=video(name); player->setProperty("volume",0);
            QTRY_COMPARE_WITH_TIMEOUT(state(player),QMediaPlayer::PlayingState,10000);
            if(initialState!=QMediaPlayer::PlayingState)
                QVERIFY(QMetaObject::invokeMethod(player,initialState==QMediaPlayer::PausedState?"pause":"stop"));
            QTRY_COMPARE(state(player),initialState);
            players.append(player);
        }
        view->setProperty("playbackSuspended",true);
        for(auto player:players)
            QTRY_COMPARE(state(player),initialState==QMediaPlayer::PlayingState?int(QMediaPlayer::PausedState):initialState);
        view->setProperty("playbackSuspended",false);
        for(auto player:players) QTRY_COMPARE(state(player),initialState);
    }

    void suspensionPreservesAnimatedFrame() {
        createView("DsMediaTemplate","({slide:{media:{type:'image',filepath:imageUrl},record:{autoplay:true}}})");
        QVERIFY(view);
        auto media=visualChild(view.get(),"mv"); QVERIFY(media);
        QTRY_VERIFY(media->property("mediaItem").value<QObject *>());
        auto animation=media->property("mediaItem").value<QObject *>();
        QTRY_VERIFY(animation->property("currentFrame").toInt()>0);
        view->setProperty("playbackSuspended",true);
        QTRY_VERIFY(animation->property("paused").toBool());
        const int frame=animation->property("currentFrame").toInt();
        QTest::qWait(200); QCOMPARE(animation->property("currentFrame").toInt(),frame);
        view->setProperty("playbackSuspended",false);
        QTRY_VERIFY(animation->property("currentFrame").toInt()!=frame);
        animation->setProperty("paused",true);
        view->setProperty("playbackSuspended",true);
        view->setProperty("playbackSuspended",false);
        QVERIFY(animation->property("paused").toBool());
    }

    void ambientSuspendsNewForegroundAndPlaylist() {
        createView("DsWaffleStage","({launcher:null,launcherButtonVisible:false,glassEnabled:false,playlistFadeMs:0})");
        QVERIFY(view);
        evaluate("view.showAmbient({ambient:true,slides:[]}); view.openViewer({objectName:'foreground',model:{media:videoSlide('v',true).media}})");
        auto foreground=visualChild(view.get(),"foreground"); QVERIFY(foreground);
        auto media=foreground->property("mediaViewer").value<QObject *>(); QVERIFY(media);
        QTRY_VERIFY_WITH_TIMEOUT(media->property("videoItem").value<QObject *>(),10000);
        auto player=media->property("videoItem").value<QObject *>(); player->setProperty("volume",0);
        QTRY_COMPARE_WITH_TIMEOUT(state(player),QMediaPlayer::PausedState,10000);
        QTest::qWait(200); QCOMPARE(player->property("position").toInt(),0);
        evaluate("view.openPlaylist({slides:[videoSlide('slide',true)],ambient:false})");
        QTRY_VERIFY_WITH_TIMEOUT(video("mv"),10000);
        auto slidePlayer=video("mv"); slidePlayer->setProperty("volume",0);
        QTRY_COMPARE_WITH_TIMEOUT(state(slidePlayer),QMediaPlayer::PausedState,10000);
        evaluate("view.hideAmbient()");
        QTRY_VERIFY(!view->property("ambientShown").toBool());
        QTRY_COMPARE(state(player),QMediaPlayer::PlayingState);
        QTRY_COMPARE(state(slidePlayer),QMediaPlayer::PlayingState);
    }

    void ambientPreservesPlaylistPause_data() {
        QTest::addColumn<bool>("initiallyPaused");
        QTest::newRow("playing") << false;
        QTest::newRow("paused") << true;
    }
    void ambientPreservesPlaylistPause() {
        QFETCH(bool,initiallyPaused);
        createView("DsWaffleStage","({launcher:null,launcherButtonVisible:false,glassEnabled:false,playlistFadeMs:0})");
        QVERIFY(view);
        evaluate("view.openPlaylist({slides:[videoSlide('slide',true)],ambient:false})");
        auto playlist=view->property("activePlaylist").value<QObject *>(); QVERIFY(playlist);
        QTRY_VERIFY_WITH_TIMEOUT(video("mv"),10000);
        auto player=video("mv"); player->setProperty("volume",0);
        QTRY_COMPARE_WITH_TIMEOUT(state(player),QMediaPlayer::PlayingState,10000);
        playlist->setProperty("paused",initiallyPaused);
        QTRY_COMPARE(state(player),initiallyPaused?QMediaPlayer::PausedState:QMediaPlayer::PlayingState);
        evaluate("view.showAmbient({ambient:true,slides:[]})");
        QTRY_COMPARE(state(player),QMediaPlayer::PausedState);
        QCOMPARE(playlist->property("paused").toBool(),initiallyPaused);
        evaluate("view.hideAmbient()");
        QTRY_VERIFY(!view->property("ambientShown").toBool());
        QCOMPARE(playlist->property("paused").toBool(),initiallyPaused);
        QTRY_COMPARE(state(player),initiallyPaused?QMediaPlayer::PausedState:QMediaPlayer::PlayingState);
    }

    void pauseDuringSuspensionIsRespected() {
        createView("DsMediaTemplate","({slide:videoSlide('v',true)})"); QVERIFY(view);
        QTRY_VERIFY_WITH_TIMEOUT(video("mv"),10000);
        auto player=video("mv"); player->setProperty("volume",0);
        QTRY_COMPARE_WITH_TIMEOUT(state(player),QMediaPlayer::PlayingState,10000);
        view->setProperty("playbackSuspended",true);
        QTRY_COMPARE(state(player),QMediaPlayer::PausedState);
        view->setProperty("paused",true);
        QTest::qWait(50);
        view->setProperty("playbackSuspended",false);
        QTest::qWait(100);
        QCOMPARE(state(player),QMediaPlayer::PausedState);
        view->setProperty("paused",false);
        QTRY_COMPARE(state(player),QMediaPlayer::PlayingState);
    }

    void failedAmbientDoesNotSuspendForeground() {
        createView("DsWaffleStage","({launcher:null,launcherButtonVisible:false,glassEnabled:false})"); QVERIFY(view);
        QQmlComponent invalidPlaylist(&engine);
        invalidPlaylist.setData("import QtQuick\nItem { required property int missing }",QUrl());
        QVERIFY(invalidPlaylist.isReady());
        QVERIFY(view->setProperty("playlistViewer",QVariant::fromValue(&invalidPlaylist)));
        evaluate("view.showAmbient({ambient:true,slides:[]})");
        QVERIFY(!view->property("ambientShown").toBool());
        QVERIFY(!view->property("foregroundPlaybackSuspended").toBool());
    }

    void initiallyPausedMediaWaitsForResume() {
        createView("DsMediaTemplate", "({slide:videoSlide('video',true),paused:true})"); QVERIFY(view);
        QTRY_VERIFY_WITH_TIMEOUT(video("mv"), 10000);
        auto player = video("mv"); player->setProperty("volume", 0);
        QTest::qWait(250);
        QVERIFY(state(player) != QMediaPlayer::PlayingState);
        QCOMPARE(player->property("position").toInt(), 0);
        view->setProperty("paused", false);
        QTRY_COMPARE_WITH_TIMEOUT(state(player), QMediaPlayer::PlayingState, 10000);
    }
    void resumeHonorsAutoplayFalse() {
        createView("DsMediaTemplate", "({slide:videoSlide('video',false),paused:true})"); QVERIFY(view);
        QTRY_VERIFY_WITH_TIMEOUT(video("mv"), 10000);
        auto player = video("mv");
        QTRY_VERIFY_WITH_TIMEOUT(player->property("duration").toInt() > 0, 10000);
        view->setProperty("paused", false);
        QTest::qWait(250);
        QVERIFY(state(player) != QMediaPlayer::PlayingState);
        QCOMPARE(player->property("position").toInt(), 0);
    }
    void inactiveSlideStopsPlaying() {
        createView("DsMediaTemplate", "({slide:videoSlide('video',true)})"); QVERIFY(view);
        QTRY_VERIFY_WITH_TIMEOUT(video("mv"), 10000);
        auto player = video("mv"); player->setProperty("volume", 0);
        QTRY_COMPARE_WITH_TIMEOUT(state(player), QMediaPlayer::PlayingState, 10000);
        view->setProperty("active", false);
        QTRY_COMPARE(state(player), QMediaPlayer::PausedState);
        view->setProperty("paused", true);
        view->setProperty("paused", false);
        QTest::qWait(250);
        QCOMPARE(state(player), QMediaPlayer::PausedState);
    }
    void animatedImageKeepsItsFrameWhilePaused() {
        createView("DsMediaTemplate", "({slide:{uid:'gif',record:{autoplay:true},media:{type:'image',filepath:imageUrl}}})");
        QVERIFY(view);
        auto viewer = view->findChild<QObject *>("mv"); QVERIFY(viewer);
        QTRY_VERIFY(qvariant_cast<QObject *>(viewer->property("mediaItem")));
        auto animation = qvariant_cast<QObject *>(viewer->property("mediaItem"));
        QTRY_VERIFY(animation->property("playing").toBool());
        QTRY_VERIFY(animation->property("currentFrame").toInt() > 0);
        view->setProperty("paused", true);
        QTRY_COMPARE(animation->property("paused").toBool(), true);
        const auto frame = animation->property("currentFrame").toInt();
        QTest::qWait(250);
        QCOMPARE(animation->property("currentFrame").toInt(), frame);
        view->setProperty("paused", false);
        QTRY_VERIFY(animation->property("currentFrame").toInt() != frame);
    }
    void layoutPausesBackgroundAndMedia() {
        createView("DsCustomLayoutTemplate", "({slide:layoutSlide()})"); QVERIFY(view);
        QTRY_VERIFY_WITH_TIMEOUT(video("background") && video("viewer"), 10000);
        auto background = video("background"); auto media = video("viewer");
        QTRY_COMPARE_WITH_TIMEOUT(state(background), QMediaPlayer::PlayingState, 10000);
        QTRY_COMPARE_WITH_TIMEOUT(state(media), QMediaPlayer::PlayingState, 10000);
        view->setProperty("paused", true);
        QTRY_COMPARE(state(background), QMediaPlayer::PausedState);
        QTRY_COMPARE(state(media), QMediaPlayer::PausedState);
        view->setProperty("paused", false);
        QTRY_COMPARE(state(background), QMediaPlayer::PlayingState);
        QTRY_COMPARE(state(media), QMediaPlayer::PlayingState);
    }
    void pausedLayoutStillOpensHotspots() {
        createView("DsCustomLayoutTemplate", "({slide:layoutSlide(),paused:true})"); QVERIFY(view);
        auto hotspot = visualChild(view.get(), "hotspot:link"); QVERIFY(hotspot);
        QSignalSpy spy(view.get(), SIGNAL(contentRequested(QVariant))); QVERIFY(spy.isValid());
        QTest::mouseClick(&window, Qt::LeftButton, Qt::NoModifier,
            hotspot->mapToScene(QPointF(hotspot->width()/2,hotspot->height()/2)).toPoint());
        QTRY_COMPARE(spy.count(), 1);
        QCOMPARE(spy.first().first().toString(), "destination");
    }
    void pausedPlaylistStillNavigatesAndKeepsNewMediaPaused() {
        createView("DsPlaylistViewer", "({slides:[videoSlide('first',true),videoSlide('second',true)],paused:true,fadeMs:0,transitionDuration:0})");
        QVERIFY(view);
        view->forceActiveFocus();
        QTest::keyClick(&window, Qt::Key_Right);
        QTRY_COMPARE(view->property("index").toInt(), 1);
        QCOMPARE(evaluate("view.currentSlide.uid").toString(), "second");
        QTRY_VERIFY_WITH_TIMEOUT(video("mv"), 10000);
        auto player = video("mv"); player->setProperty("volume", 0);
        QTest::qWait(250);
        QVERIFY(state(player) != QMediaPlayer::PlayingState);
        view->setProperty("paused", false);
        QTRY_COMPARE_WITH_TIMEOUT(state(player), QMediaPlayer::PlayingState, 10000);
    }
    void ambientAdvanceWaitsForResume() {
        createView("DsPlaylistViewer", "({slides:[{uid:'first',holdTime:1},{uid:'second',holdTime:1}],ambient:true,paused:true,fadeMs:0,transitionDuration:0})");
        QVERIFY(view);
        QTest::qWait(1200);
        QCOMPARE(evaluate("view.currentSlide.uid").toString(), "first");
        view->setProperty("paused", false);
        QTRY_COMPARE_WITH_TIMEOUT(view->property("index").toInt(), 1, 2500);
    }
    void ambientWakeConsumesGesture_data() {
        QTest::addColumn<bool>("touch");
        QTest::addColumn<bool>("hold");
        QTest::addColumn<bool>("hotspot");
        for (bool touch : {false, true})
            for (bool hold : {false, true})
                for (bool hotspot : {false, true}) {
                    const QByteArray name = QByteArray(touch ? "touch" : "mouse")
                        + (hold ? "-held" : "-tap") + (hotspot ? "-hotspot" : "-button");
                    QTest::newRow(name.constData()) << touch << hold << hotspot;
                }
    }
    void ambientWakeConsumesGesture() {
        QFETCH(bool, touch); QFETCH(bool, hold); QFETCH(bool, hotspot);
        createAmbientWakeScene(); QVERIFY(view);
        const QPoint position = hotspot ? QPoint(160, 240) : QPoint(480, 240);
        auto sequence = QTest::touchEvent(&window, touchDevice, false);
        if (touch) sequence.press(0, position, &window).commit();
        else QTest::mousePress(&window, Qt::LeftButton, Qt::NoModifier, position);
        QTRY_VERIFY(view->property("_ambientClosing").toBool());
        // Always release the synthetic input, even if the held-gesture check fails.
        if (hold) QTest::qWait(200);
        const bool shieldRetained = view->property("ambientShown").toBool();
        if (touch) sequence.release(0, position, &window).commit();
        else QTest::mouseRelease(&window, Qt::LeftButton, Qt::NoModifier, position);
        QVERIFY(shieldRetained);
        QTRY_VERIFY(!view->property("ambientShown").toBool());
        QCOMPARE(view->property("actions").toInt(), 0);
        QCOMPARE(view->property("hotspots").toInt(), 0);
        QCOMPARE(view->property("mousePresses").toInt(), 0);
        QCOMPARE(view->property("touchPresses").toInt(), 0);
        clickAt(position, touch);
        QCOMPARE(view->property(hotspot ? "hotspots" : "actions").toInt(), 1);
    }
    void ambientWakeHoldsUntilLastTouch() {
        createAmbientWakeScene(); QVERIFY(view);
        auto sequence = QTest::touchEvent(&window, touchDevice, false);
        sequence.press(0, QPoint(160, 240), &window).commit();
        QTest::qWait(200);
        sequence.stationary(0).press(1, QPoint(480, 240), &window).commit();
        sequence.release(0, QPoint(160, 240), &window).stationary(1).commit();
        QTest::qWait(30);
        const bool shieldRetained = view->property("ambientShown").toBool();
        sequence.move(1, QPoint(500, 260), &window).commit();
        sequence.release(1, QPoint(500, 260), &window).commit();
        QVERIFY(shieldRetained);
        QTRY_VERIFY(!view->property("ambientShown").toBool());
        QCOMPARE(view->property("actions").toInt(), 0);
        QCOMPARE(view->property("hotspots").toInt(), 0);
        QCOMPARE(view->property("touchPresses").toInt(), 0);
        clickAt(QPoint(480, 240), true);
        QCOMPARE(view->property("actions").toInt(), 1);
    }
    void ambientWakeCancellationReleasesShield() {
        createAmbientWakeScene(); QVERIFY(view);
        auto sequence = QTest::touchEvent(&window, touchDevice, false);
        sequence.press(0, QPoint(160, 240), &window).commit();
        QTest::qWait(200);
        QTouchEvent cancel(QEvent::TouchCancel, touchDevice);
        QCoreApplication::sendEvent(&window, &cancel);
        QTest::qWait(30);
        const bool shieldReleased = !view->property("ambientShown").toBool();
        sequence.release(0, QPoint(160, 240), &window).commit();
        QVERIFY(shieldReleased);
        QCOMPARE(view->property("hotspots").toInt(), 0);
        QCOMPARE(view->property("touchPresses").toInt(), 0);
        clickAt(QPoint(160, 240), true);
        QCOMPARE(view->property("hotspots").toInt(), 1);
    }
    void ambientWakeConsumesOtherMouseButtons_data() {
        QTest::addColumn<Qt::MouseButton>("button");
        QTest::newRow("right") << Qt::RightButton;
        QTest::newRow("middle") << Qt::MiddleButton;
    }
    void ambientWakeConsumesOtherMouseButtons() {
        QFETCH(Qt::MouseButton, button);
        createAmbientWakeScene(); QVERIFY(view);
        const QPoint position(480, 240);
        QTest::mousePress(&window, button, Qt::NoModifier, position);
        QTest::qWait(200);
        const bool shieldRetained = view->property("ambientShown").toBool();
        QTest::mouseRelease(&window, button, Qt::NoModifier, position);
        QVERIFY(shieldRetained);
        QTRY_VERIFY(!view->property("ambientShown").toBool());
        QCOMPARE(view->property("actions").toInt(), 0);
        QCOMPARE(view->property("mousePresses").toInt(), 0);
        QTest::mouseClick(&window, button, Qt::NoModifier, position);
        QCOMPARE(view->property("actions").toInt(), 1);
    }
    void ambientBlocksWheelInput() {
        createAmbientWakeScene(); QVERIFY(view);
        wheelAt(QPoint(600, 400));
        QCOMPARE(view->property("wheels").toInt(), 0);
        evaluate("view.hideAmbient()");
        QTRY_VERIFY(!view->property("ambientShown").toBool());
        wheelAt(QPoint(600, 400));
        QCOMPARE(view->property("wheels").toInt(), 1);
    }
    void overlaysBlockUnderlyingHotspots_data() {
        QTest::addColumn<bool>("menu");
        QTest::addColumn<bool>("touch");
        QTest::addColumn<QPoint>("position");
        QTest::addColumn<int>("actions");
        QTest::addColumn<int>("underneath");
        for (bool touch : {false, true}) {
            const QByteArray suffix = touch ? "-touch" : "-mouse";
            QTest::newRow(("menu-action" + suffix).constData()) << true << touch << QPoint(410, 240) << 1 << 0;
            QTest::newRow(("menu-disabled" + suffix).constData()) << true << touch << QPoint(230, 240) << 0 << 0;
            QTest::newRow(("menu-center" + suffix).constData()) << true << touch << QPoint(350, 240) << 0 << 0;
            QTest::newRow(("outside-menu" + suffix).constData()) << true << touch << QPoint(470, 240) << 0 << 1;
            QTest::newRow(("menu-corner" + suffix).constData()) << true << touch << QPoint(430, 350) << 0 << 1;
            QTest::newRow(("viewer-body" + suffix).constData()) << false << touch << QPoint(260, 250) << 0 << 0;
            QTest::newRow(("viewer-title" + suffix).constData()) << false << touch << QPoint(200, 118) << 0 << 0;
            QTest::newRow(("viewer-button" + suffix).constData()) << false << touch << QPoint(440, 118) << 1 << 0;
            QTest::newRow(("outside-viewer" + suffix).constData()) << false << touch << QPoint(100, 250) << 0 << 1;
        }
    }
    void overlaysBlockUnderlyingHotspots() {
        QFETCH(bool, menu); QFETCH(bool, touch); QFETCH(QPoint, position);
        QFETCH(int, actions); QFETCH(int, underneath);
        createInputScene(menu); QVERIFY(view);
        clickAt(position, touch);
        QCOMPARE(view->property("actions").toInt(), actions);
        QCOMPARE(view->property("underneath").toInt(), underneath);
    }

    void quickMenuHostLifecycle_data() {
        QTest::addColumn<bool>("customVisual");
        QTest::newRow("radial") << false;
        QTest::newRow("replacement") << true;
    }
    void quickMenuHostLifecycle() {
        QFETCH(bool, customVisual);
        createQuickMenuHostScene(customVisual); QVERIFY(view);
        QTest::mouseClick(&window,Qt::RightButton,Qt::NoModifier,QPoint(635,475));
        QTRY_VERIFY(visualChild(view.get(),"hostVisual"));
        auto menu=visualChild(view.get(),"hostVisual");
        const int radius=customVisual ? 70 : 120;
        const QPointF center=menu->mapToScene(QPointF(radius+(!customVisual),radius+(!customVisual)));
        QVERIFY(center.x() <= 640-radius-7);
        QVERIFY(center.y() <= 480-radius-7);
        evaluate("view.host.model=[{iconText:'Changed'}, {iconText:'Disabled',available:false}]");
        auto menuJs=engine.newQObject(menu);
        QCOMPARE(menuJs.property("model").property(0).property("iconText").toString(),QString("Changed"));
        const QPoint select=(center+QPointF(customVisual?0:85,0)).toPoint();
        clickAt(select,false);
        QCOMPARE(view->property("actions").toInt(),1);
        QCOMPARE(view->property("underneath").toInt(),0);
        QTRY_VERIFY(!visualChild(view.get(),"hostVisual"));
        // Global selection position can be mapped back into the application.
        const auto global=view->property("selectedPosition").toPointF();
        QVERIFY(qAbs(window.mapFromGlobal(global.toPoint()).x()-select.x())<2);
        evaluate("view.host.openAt(Qt.point(320,240))");
        QTRY_VERIFY(visualChild(view.get(),"hostVisual"));
        evaluate("view.host.enabled=false");
        QTRY_VERIFY(!visualChild(view.get(),"hostVisual"));
        clickAt(QPoint(320,240),false);
        QCOMPARE(view->property("underneath").toInt(),1);
        evaluate("view.host.enabled=true;view.host.rightClickEnabled=false");
        QTest::mouseClick(&window,Qt::RightButton,Qt::NoModifier,QPoint(320,240));
        QVERIFY(!visualChild(view.get(),"hostVisual"));
    }

    void quickMenuHostTimeout() {
        createQuickMenuHostScene(); QVERIFY(view);
        view->setProperty("timeout",60);
        evaluate("view.host.openAt(Qt.point(320,240))");
        QTRY_VERIFY(visualChild(view.get(),"hostVisual"));
        QTest::mouseMove(&window,QPoint(10,10));
        QTRY_VERIFY(!visualChild(view.get(),"hostVisual"));
    }

    void quickMenuHostTouchReopens_data() {
        QTest::addColumn<bool>("simulated");
        QTest::newRow("five-finger") << false;
        QTest::newRow("shift-mouse") << true;
    }
    void quickMenuHostTouchReopens() {
        QFETCH(bool,simulated);
        createQuickMenuHostScene(); QVERIFY(view);
        auto sequence=QTest::touchEvent(&window,touchDevice,false);
        const QPoint center(320,240);
        for(int cycle=0;cycle<3;++cycle) {
            if(simulated) {
                QTest::mousePress(&window,Qt::LeftButton,Qt::ShiftModifier,center);
                QTest::qWait(30);
                QTest::mouseMove(&window,center+QPoint(2,0));
            } else {
                for(int i=0;i<5;++i) sequence.press(i,center+QPoint((i-2)*10,0),&window);
                sequence.commit();
                QTest::qWait(30);
                for(int i=0;i<5;++i) sequence.move(i,center+QPoint((i-2)*10+2,0),&window);
                sequence.commit();
            }
            QTRY_VERIFY(visualChild(view.get(),"hostVisual"));
            auto menu=visualChild(view.get(),"hostVisual");
            evaluate("view.host.model=[{iconText:'Touch update'}, {iconText:'Disabled',available:false}]");
            QCOMPARE(engine.newQObject(menu).property("model").property(0).property("iconText").toString(),
                     QString("Touch update"));
            if(simulated) QTest::mouseRelease(&window,Qt::LeftButton,Qt::NoModifier,center+QPoint(2,0));
            else {
                for(int i=4;i>=0;--i) {
                    for(int j=0;j<i;++j) sequence.stationary(j);
                    sequence.release(i,center+QPoint((i-2)*10+2,0),&window).commit();
                }
            }
            QCOMPARE(view->property("underneath").toInt(),0);
            QCOMPARE(view->property("actions").toInt(),0);
            clickAt(QPoint(405,240),false);
            QCOMPARE(view->property("actions").toInt(),1);
            QTRY_VERIFY(!visualChild(view.get(),"hostVisual"));
            view->setProperty("actions",0);
        }
    }


    void quickMenuCancellationNeverSelects_data() { quickMenuHostTouchReopens_data(); }
    void quickMenuCancellationNeverSelects() {
        QFETCH(bool,simulated);
        createQuickMenuHostScene(); QVERIFY(view);
        auto sequence=QTest::touchEvent(&window,touchDevice,false);
        const QPoint center(320,240);
        if(simulated) QTest::mousePress(&window,Qt::LeftButton,Qt::ShiftModifier,center);
        else {
            for(int i=0;i<5;++i) sequence.press(i,center+QPoint((i-2)*10,0),&window);
            sequence.commit();
        }
        QTest::qWait(30);
        if(simulated) QTest::mouseMove(&window,center+QPoint(90,0));
        else {
            for(int i=0;i<5;++i) sequence.move(i,center+QPoint((i-2)*10+90,0),&window);
            sequence.commit();
        }
        QTRY_VERIFY(visualChild(view.get(),"hostVisual"));
        engine.globalObject().setProperty("cancelMenu",engine.newQObject(visualChild(view.get(),"hostVisual")));
        evaluate("cancelMenu.updatePoint(Qt.point(cancelMenu.width/2+90,cancelMenu.height/2))");
        QCOMPARE(visualChild(view.get(),"hostVisual")->property("_clusterIndex").toInt(),0);
        if(simulated) {
            auto manager=view->findChild<dsqt::ui::DsQmlClusterManager *>();
            QVERIFY(manager); manager->ungrabMouse();
            QTest::mouseRelease(&window,Qt::LeftButton,Qt::NoModifier,center+QPoint(90,0));
        } else {
            QTouchEvent cancel(QEvent::TouchCancel,touchDevice);
            QCoreApplication::sendEvent(&window,&cancel);
            for(int i=0;i<5;++i) sequence.release(i,center+QPoint((i-2)*10+90,0),&window);
            sequence.commit();
        }
        QCOMPARE(view->property("actions").toInt(),0);
        QTRY_VERIFY(!visualChild(view.get(),"hostVisual"));
        evaluate("view.host.openAt(Qt.point(320,240))");
        clickAt(QPoint(405,240),false);
        QCOMPARE(view->property("actions").toInt(),1);
    }

    void ambientBackgroundCoversForegroundOnlyWhileShown() {
        createAmbientWakeScene(); QVERIFY(view);
        auto background=visualChild(view.get(),"ambientBackground"); QVERIFY(background);
        QVERIFY(background->isVisible());
        QVERIFY(background->z()>150);
        QVERIFY(background->z()<evaluate("view.getLayer('ambient').z").toNumber());
        evaluate("view.hideAmbient()");
        QTRY_VERIFY(!view->property("ambientShown").toBool());
        QVERIFY(!background->isVisible());
    }

    void quickMenuHostGestureSelection_data() { quickMenuHostTouchReopens_data(); }
    void quickMenuHostGestureSelection() {
        QFETCH(bool,simulated);
        createQuickMenuHostScene(); QVERIFY(view);
        const QPoint center(320,240), delta(90,0);
        auto sequence=QTest::touchEvent(&window,touchDevice,false);
        if(simulated) QTest::mousePress(&window,Qt::LeftButton,Qt::ShiftModifier,center);
        else {
            for(int i=0;i<5;++i) sequence.press(i,center+QPoint((i-2)*10,0),&window);
            sequence.commit();
        }
        QTest::qWait(30);
        if(simulated) QTest::mouseMove(&window,center+QPoint(2,0));
        else {
            for(int i=0;i<5;++i) sequence.move(i,center+QPoint((i-2)*10+2,0),&window);
            sequence.commit();
        }
        QTRY_VERIFY(visualChild(view.get(),"hostVisual"));
        if(simulated) {
            QTest::mouseMove(&window,center+delta);
            QTest::mouseRelease(&window,Qt::LeftButton,Qt::NoModifier,center+delta);
        } else {
            for(int i=0;i<5;++i) sequence.move(i,center+QPoint((i-2)*10,0)+delta,&window);
            sequence.commit();
            for(int i=0;i<5;++i) sequence.release(i,center+QPoint((i-2)*10,0)+delta,&window);
            sequence.commit();
        }
        QCOMPARE(view->property("actions").toInt(),1);
        QCOMPARE(view->property("underneath").toInt(),0);
        QTRY_VERIFY(!visualChild(view.get(),"hostVisual"));
    }

    void waffleMenuBundledVisual() {
        createWaffleMenuScene(); QVERIFY(view);
        evaluate("view.menu.openAt(Qt.point(320,240))");
        QTRY_VERIFY(visualChild(view.get(),"quickMenuLabelIcon"));
        QList<QQuickItem *> icons;
        std::function<void(QQuickItem *)> collect=[&](QQuickItem *item) {
            if(item->objectName()=="quickMenuLabelIcon") icons.append(item);
            for(auto child:item->childItems()) collect(child);
        };
        collect(view.get());
        QCOMPARE(icons.size(),9);
        for(auto icon:icons) {
            QTRY_COMPARE(icon->property("status").toInt(),1);
            QVERIFY(icon->property("source").toUrl().toString().startsWith("qrc:/qt/qml/Dsqt/Waffles/"));
        }
        for(const QString &name:{"close.svg","close_pressed.svg","quickMenuSelectionArrowwt.svg"})
            QVERIFY(QFile::exists(":/qt/qml/Dsqt/Core/res/quick_menu/"+name));
        const auto snapshot=qEnvironmentVariable("DSQT_MENU_INTEGRATION_SNAPSHOT");
        if(!snapshot.isEmpty()) {
            QTest::qWait(650);
            QVERIFY(window.grabWindow().save(snapshot));
        }
    }

    void waffleMenuStandardAndCustomActions() {
        createWaffleMenuScene(); QVERIFY(view);
        QCOMPARE(evaluate("view.menu.model.length").toInt(),9);
        QVERIFY(evaluate("view.stage.activeLauncher !== null").toBool());
        QVERIFY(!evaluate("view.menu.model.find(e=>e.action==='forward').available").toBool());
        QVERIFY(!evaluate("view.menu.model.find(e=>e.action==='arrange').available").toBool());
        evaluate("menuAction('content')");
        QCOMPARE(evaluate("view.stage.activeLauncher.viewMode").toString(),QString("content"));
        QVERIFY(evaluate("view.stage.activeLauncher.shown").toBool());
        evaluate("menuAction('asset_browsing')");
        QCOMPARE(evaluate("view.stage.activeLauncher.viewMode").toString(),QString("search"));
        evaluate("menuAction('ambient')");
        QCOMPARE(view->property("ambientRequests").toInt(),1);
        evaluate(R"(
            view.menu.actionIds=["help","content"];
            view.menu.actionController.trigger(0,view.stage.mapToGlobal(123,145));
        )");
        QCOMPARE(view->property("customActions").toInt(),1);
        QCOMPARE(evaluate("view.menu.model[0].iconText").toString(),QString("Help"));
        const auto position=view->property("customPosition").toPointF();
        QCOMPARE(window.mapFromGlobal(position.toPoint()),QPoint(123,145));
        view->setProperty("customAvailable",false);
        evaluate("view.menu.actionController.trigger(0,Qt.point(0,0))");
        QCOMPARE(view->property("customActions").toInt(),1);
        // A standard action can also be replaced without changing the menu's dispatch code.
        evaluate(R"(
            view.menu.actionOverrides={content:{iconText:"Browse",trigger:()=>view.customActions++}};
            view.stage.activeLauncher.shown=false;
            menuAction("content");
        )");
        QCOMPARE(view->property("customActions").toInt(),2);
        QVERIFY(!evaluate("view.stage.activeLauncher.shown").toBool());
        evaluate("view.menu.actionIds=['whiteboard'];menuAction('whiteboard')");
        QVERIFY(evaluate("view.stage.whiteboardShown").toBool());
        QVERIFY(!evaluate("view.menu.enabled").toBool());
        evaluate("view.stage.closeWhiteboard()");
        QVERIFY(evaluate("view.menu.enabled").toBool());
    }

    void waffleMenuStageOperations() {
        createWaffleMenuScene(); QVERIFY(view);
        evaluate(R"(
            for(let i=0;i<2;i++) view.stage.openViewer({
                objectName:"menuMedia"+i,stage:view.stage,x:10,y:10,
                viewerWidth:200,viewerHeight:140,minWidth:40,minHeight:40,
                model:{title:"Media",media:{type:"image",filepath:imageUrl}}
            });
        )");
        QTRY_COMPARE(evaluate("view.stage.mediaViewers.length").toInt(),2);
        QTest::qWait(50); // Finish the media loaders before testing immediate close/layout.
        QVERIFY(evaluate("view.menu.model.find(e=>e.action==='arrange').available").toBool());
        evaluate("menuAction('arrange')");
        QVERIFY(evaluate("view.stage.mediaViewers[0].x !== view.stage.mediaViewers[1].x").toBool());
        evaluate("menuAction('gather')");
        QVERIFY(evaluate("Math.abs(view.stage.mediaViewers[1].x-view.stage.mediaViewers[0].x)===36").toBool());
        evaluate("view.stage.setFullscreen(view.stage.mediaViewers[0],true);menuAction('arrange')");
        QTRY_VERIFY(!evaluate("view.stage.mediaLayoutPending").toBool());
        QTRY_VERIFY(evaluate("view.stage.mediaViewers.every(v=>!v.fullscreen)").toBool());
        evaluate("menuAction('close_assets')");
        QTRY_COMPARE(evaluate("view.stage.mediaViewers.length").toInt(),0);
        QVERIFY(!evaluate("view.menu.model.find(e=>e.action==='close_assets').available").toBool());
        evaluate(R"(
            view.stage.openPlaylist({slides:[
                {uid:"a",media:{type:"image",filepath:imageUrl}},
                {uid:"b",media:{type:"image",filepath:imageUrl}}
            ]});
        )");
        QTRY_VERIFY(evaluate("view.stage.canNavigate").toBool());
        QTest::qWait(50);
        evaluate("menuAction('forward')");
        QCOMPARE(evaluate("view.stage.activePlaylist.index").toInt(),1);
        QTest::qWait(50);
        evaluate("menuAction('back')");
        QCOMPARE(evaluate("view.stage.activePlaylist.index").toInt(),0);
        QTest::qWait(50); // Drain the last slide loader before fixture teardown.
    }

    void quickMenuLabelsStayInWedges_data() {
        QTest::addColumn<int>("fontSize");
        QTest::addColumn<int>("itemCount");
        QTest::addColumn<qreal>("angle");
        QTest::addColumn<qreal>("inner");
        QTest::addColumn<qreal>("outer");
        QTest::addColumn<bool>("longLabels");
        QTest::newRow("presenter-nine-labels") << 16 << 9 << 0.0 << 125.0 << 230.0 << false;
        QTest::newRow("rotated") << 16 << 9 << 73.0 << 125.0 << 230.0 << false;
        QTest::newRow("larger-font") << 32 << 9 << 0.0 << 125.0 << 230.0 << false;
        QTest::newRow("compact-long-labels") << 16 << 9 << 13.0 << 60.0 << 120.0 << true;
        QTest::newRow("more-wedges") << 16 << 18 << 0.0 << 125.0 << 230.0 << true;
        QTest::newRow("single-wedge") << 16 << 1 << 0.0 << 125.0 << 230.0 << false;
        QTest::newRow("two-wedges") << 16 << 2 << 0.0 << 125.0 << 230.0 << false;
    }
    void quickMenuLabelsStayInWedges() {
        QFETCH(int,fontSize); QFETCH(int,itemCount); QFETCH(qreal,angle);
        QFETCH(qreal,inner); QFETCH(qreal,outer); QFETCH(bool,longLabels);
        QQmlComponent component(&engine);
        component.setData(R"(
            import QtQuick
            import Dsqt.Core
            DsQuickMenu {
                id: menu
                required property url fontAsset
                required property string iconBase
                required property int testFontSize
                required property int itemCount
                required property bool longLabels
                x: 320; y: 240
                revealDuration: 0; segmentStagger: 0; closeTimer: 0
                state: "On"
                FontLoader { id: menuFont; objectName: "menuFont"; source: menu.fontAsset }
                config: ({fontSize:menu.testFontSize,fontFamily:menuFont.name,
                    iconPath:menu.iconBase})
                readonly property var labels: ["Content","Whiteboard","Forward","Arrange","Close Assets",
                    "Gather","Back","Asset Browsing","Ambient"]
                readonly property var icons: ["content","whiteboard","forward","arrange","close_assets",
                    "gather","back","asset_browsing","ambient"]
                model: Array.from({length:itemCount}, (_,i) => ({
                    icon:icons[i%9]+".svg",
                    iconText:longLabels ? "An extremely long Asset Browsing label with extra words" : labels[i%9]
                }))
            }
        )",QUrl("qrc:/quick-menu-label-regression.qml"));
        QVERIFY2(component.isReady(),qPrintable(component.errorString()));
        view.reset(qobject_cast<QQuickItem *>(component.createWithInitialProperties({
            {"fontAsset",QUrl::fromLocalFile(QStringLiteral(DSQT_TEST_ASSET_DIR)
                + "/fonts/Roboto/Roboto-VariableFont_wdth,wght.ttf")},
            {"iconBase",QStringLiteral("file:///data/images/waffles/quick_menu/")},
            {"testFontSize",fontSize},{"itemCount",itemCount},{"longLabels",longLabels},
            {"startAngle",angle},{"innerRadius",inner},{"outerRadius",outer}
        })));
        QVERIFY2(view,qPrintable(component.errorString()));
        QQmlEngine::setObjectOwnership(view.get(),QQmlEngine::CppOwnership);
        view->setParentItem(window.contentItem());
        auto font=view->findChild<QObject *>("menuFont"); QVERIFY(font);
        QTRY_COMPARE(font->property("status").toInt(),1);
        QList<QQuickItem *> labels;
        QList<QQuickItem *> pending{view.get()};
        while (!pending.isEmpty()) {
            auto item=pending.takeLast();
            if (item->objectName()=="quickMenuLabel") labels.append(item);
            pending.append(item->childItems());
        }
        QCOMPARE(labels.size(),itemCount);
        for (auto label : labels) {
            auto text=label->findChild<QQuickItem *>("quickMenuLabelText"); QVERIFY(text);
            auto icon=label->findChild<QQuickItem *>("quickMenuLabelIcon"); QVERIFY(icon);
            QTRY_COMPARE(icon->property("status").toInt(),1);
            QVERIFY(QMetaObject::invokeMethod(text,"forceLayout"));
            QVERIFY(label->isVisible());
            QVERIFY(label->clip());
            QVERIFY(text->property("lineCount").toInt()<=2);
            QVERIFY(text->property("contentWidth").toReal()<=text->width()+0.1);
            QVERIFY(text->property("contentHeight").toReal()<=text->height()+0.1);
            if (!longLabels) QVERIFY(!text->property("truncated").toBool());
            engine.globalObject().setProperty("menuLabelText",engine.newQObject(text));
            const int fittedSize=evaluate("menuLabelText.fontInfo.pixelSize").toInt();
            QVERIFY(fittedSize<=fontSize);
            if (fontSize==16 && itemCount==9 && !longLabels)
                QVERIFY2(fittedSize>=12,qPrintable(text->property("text").toString()));
            if (text->property("text").toString()=="Asset Browsing" && itemCount==9)
                QCOMPARE(text->property("lineCount").toInt(),2);

            // Sample the complete clipped label area, not just the text's anchor or corners:
            // the inner circular boundary can cut through the middle of a rectangle edge.
            auto segment=label->parentItem();
            const QPointF center(segment->width()/2,segment->height()/2);
            const qreal start=segment->property("startAngle").toReal();
            const qreal sweep=segment->property("sweepAngle").toReal();
            for (int row=0; row<=16; ++row) {
                for (int column=0; column<=16; ++column) {
                    const QPointF point=label->mapToItem(segment,
                        QPointF(label->width()*column/16,label->height()*row/16))-center;
                    const qreal radius=std::hypot(point.x(),point.y());
                    QVERIFY(radius>=inner+5.9);
                    QVERIFY(radius<=outer-5.9);
                    const qreal degrees=qRadiansToDegrees(std::atan2(point.y(),point.x()))+90-start;
                    const qreal localAngle=std::fmod(std::fmod(degrees,360.0)+360.0,360.0);
                    QVERIFY2(localAngle<=sweep,qPrintable(text->property("text").toString()));
                }
            }
        }
        engine.globalObject().setProperty("menuLabelText",QJSValue());
        const QString snapshot=qEnvironmentVariable("DSQT_MENU_LABEL_SNAPSHOT");
        if (!snapshot.isEmpty()) {
            QTest::qWait(100);
            QVERIFY(window.grabWindow().save(snapshot));
        }
    }

    void menuCloseDoesNotClickThrough_data() {
        QTest::addColumn<bool>("touch");
        QTest::newRow("mouse") << false;
        QTest::newRow("touch") << true;
    }
    void menuCloseDoesNotClickThrough() {
        QFETCH(bool, touch);
        createInputScene(true); QVERIFY(view);
        auto overlay = visualChild(view.get(), "overlay"); QVERIFY(overlay);
        auto close = visualChild(overlay, "quickMenuCloseButton"); QVERIFY(close);
        QVERIFY(close->width() > 0 && close->height() > 0);
        clickAt(close->mapToScene(QPointF(close->width()/2, close->height()/2)).toPoint(), touch);
        QCOMPARE(overlay->property("state").toString(), "Off");
        QCOMPARE(view->property("underneath").toInt(), 0);
    }
    void overlaysBlockMultipleTouches_data() {
        QTest::addColumn<bool>("menu");
        QTest::newRow("menu-center") << true;
        QTest::newRow("viewer-body") << false;
    }
    void overlaysBlockMultipleTouches() {
        QFETCH(bool, menu);
        createInputScene(menu); QVERIFY(view);
        const QPoint first = menu ? QPoint(290, 240) : QPoint(240, 220);
        const QPoint second = menu ? QPoint(350, 240) : QPoint(340, 260);
        auto sequence = QTest::touchEvent(&window, touchDevice, false);
        sequence.press(0, first, &window).press(1, second, &window).commit();
        sequence.release(0, first, &window).stationary(1).commit();
        sequence.release(1, second, &window).commit();
        QCoreApplication::processEvents();
        QCOMPARE(view->property("underneath").toInt(), 0);
        QCOMPARE(view->property("actions").toInt(), 0);
    }
    void viewerStillDrags_data() {
        QTest::addColumn<bool>("touch");
        QTest::addColumn<QPoint>("position");
        for (bool touch : {false, true}) {
            const QByteArray suffix = touch ? "-touch" : "-mouse";
            QTest::newRow(("body" + suffix).constData()) << touch << QPoint(260, 250);
            QTest::newRow(("title" + suffix).constData()) << touch << QPoint(200, 118);
        }
    }
    void viewerStillDrags() {
        QFETCH(bool, touch); QFETCH(QPoint, position);
        createInputScene(false); QVERIFY(view);
        auto overlay = visualChild(view.get(), "overlay"); QVERIFY(overlay);
        const auto initial = overlay->position();
        auto sequence = QTest::touchEvent(&window, touchDevice, false);
        if (touch) sequence.press(0, position, &window).commit();
        else QTest::mousePress(&window, Qt::LeftButton, Qt::NoModifier, position);
        for (int offset : {20, 40, 70}) {
            const QPoint next = position + QPoint(offset, 0);
            if (touch) {
                sequence.move(0, next, &window).commit();
                QTest::qWait(20);
            } else QTest::mouseMove(&window, next, 20);
        }
        if (touch) sequence.release(0, position + QPoint(70, 0), &window).commit();
        else QTest::mouseRelease(&window, Qt::LeftButton, Qt::NoModifier, position + QPoint(70, 0));
        QVERIFY(overlay->x() > initial.x() + 20);
        QCOMPARE(view->property("underneath").toInt(), 0);
    }
    void viewerStillPinches() {
        createInputScene(false); QVERIFY(view);
        auto overlay = visualChild(view.get(), "overlay"); QVERIFY(overlay);
        const auto initial = overlay->property("viewerWidth").toReal();
        auto sequence = QTest::touchEvent(&window, touchDevice, false);
        sequence.press(0, QPoint(260, 250), &window).press(1, QPoint(340, 250), &window).commit();
        for (int offset : {20, 40, 60}) {
            sequence.move(0, QPoint(260 - offset, 250), &window)
                    .move(1, QPoint(340 + offset, 250), &window).commit();
            QTest::qWait(20);
        }
        sequence.release(0, QPoint(200, 250), &window).release(1, QPoint(400, 250), &window).commit();
        QVERIFY(overlay->property("viewerWidth").toReal() > initial);
        QCOMPARE(view->property("underneath").toInt(), 0);
    }
    void pdfTapRequiresLock_data() {
        QTest::addColumn<bool>("locked");
        QTest::addColumn<bool>("touch");
        for (bool locked : {false, true})
            for (bool touch : {false, true})
                QTest::newRow(qPrintable(QString("%1-%2").arg(locked ? "locked" : "unlocked",
                    touch ? "touch" : "mouse"))) << locked << touch;
    }
    void pdfTapRequiresLock() {
        QFETCH(bool, locked); QFETCH(bool, touch);
        if (!pdfAvailable) QSKIP(qPrintable(pdfUnavailableReason));
        createMediaScene(); QVERIFY(view); QVERIFY(pdfPageView());
        auto viewer = visualChild(view.get(), "pdfViewer");
        viewer->setProperty("contentLocked", locked);
        auto pdf = pdfPageView();
        QVERIFY(QMetaObject::invokeMethod(pdf, "selectAll"));
        QTRY_VERIFY(!pdf->property("selectedText").toString().isEmpty());
        const auto selected = pdf->property("selectedText").toString();
        clickAt(QPoint(320, 220), touch);
        if (locked) QTRY_VERIFY_WITH_TIMEOUT(pdf->property("selectedText").toString() != selected, 1000);
        else QCOMPARE(pdf->property("selectedText").toString(), selected);
        QCOMPARE(view->property("underneath").toInt(), 0);
    }
    void pdfLinksRequireLock_data() { pdfTapRequiresLock_data(); }
    void pdfLinksRequireLock() {
        QFETCH(bool, locked); QFETCH(bool, touch);
        // Two local pages with an internal link: test real PDF link dispatch without
        // opening a browser or depending on annotations in an external fixture.
        const auto stream = [](const QByteArray &text) {
            const QByteArray content = "BT /F1 20 Tf 220 220 Td (" + text + ") Tj ET\n";
            return "<< /Length " + QByteArray::number(content.size()) + " >>\nstream\n"
                   + content + "endstream";
        };
        const QList<QByteArray> objects = {
            "<< /Type /Catalog /Pages 2 0 R >>",
            "<< /Type /Pages /Kids [3 0 R 4 0 R] /Count 2 >>",
            "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 600 400] /Contents 5 0 R "
                "/Resources << /Font << /F1 7 0 R >> >> /Annots [8 0 R] >>",
            "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 600 400] /Contents 6 0 R "
                "/Resources << /Font << /F1 7 0 R >> >> >>",
            stream("Go to page two"), stream("Second page"),
            "<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>",
            "<< /Type /Annot /Subtype /Link /Rect [220 200 380 240] /Border [0 0 0] "
                "/Dest [4 0 R /Fit] >>"
        };
        QByteArray document = "%PDF-1.4\n";
        QList<qsizetype> offsets;
        for (const auto &object : objects) {
            offsets.append(document.size());
            document += QByteArray::number(offsets.size()) + " 0 obj\n" + object + "\nendobj\n";
        }
        const auto xref = document.size();
        document += "xref\n0 9\n0000000000 65535 f \n";
        for (auto offset : offsets)
            document += QByteArray::number(offset).rightJustified(10, '0') + " 00000 n \n";
        document += "trailer\n<< /Size 9 /Root 1 0 R >>\nstartxref\n"
                    + QByteArray::number(xref) + "\n%%EOF\n";
        QTemporaryFile file;
        QVERIFY(file.open());
        QCOMPARE(file.write(document), document.size());
        QVERIFY(file.flush());
        if (!pdfAvailable) QSKIP(qPrintable(pdfUnavailableReason));
        createMediaScene({}, QUrl::fromLocalFile(file.fileName())); QVERIFY(view); QVERIFY(pdfPageView());
        visualChild(view.get(), "pdfViewer")->setProperty("contentLocked", locked);
        QCOMPARE(pdfPageView()->property("currentPage").toInt(), 0);
        clickAt(QPoint(320, 240), touch);
        QTRY_COMPARE_WITH_TIMEOUT(pdfPageView()->property("currentPage").toInt(), locked ? 1 : 0, 1000);
        QCOMPARE(view->property("underneath").toInt(), 0);
        view.reset(); // Release the PDF before its temporary file is removed on Windows.
    }

    void pdfLockControlsDragging_data() {
        QTest::addColumn<bool>("locked");
        QTest::addColumn<bool>("touch");
        QTest::addColumn<bool>("title");
        for (bool locked : {false, true})
            for (bool touch : {false, true})
                for (bool title : {false, true})
                    QTest::newRow(qPrintable(QString("%1-%2-%3").arg(locked ? "locked" : "unlocked",
                        touch ? "touch" : "mouse", title ? "title" : "body"))) << locked << touch << title;
    }
    void pdfLockControlsDragging() {
        QFETCH(bool, locked); QFETCH(bool, touch); QFETCH(bool, title);
        if (!pdfAvailable) QSKIP(qPrintable(pdfUnavailableReason));
        createMediaScene(); QVERIFY(view); QVERIFY(pdfPageView());
        auto viewer = visualChild(view.get(), "pdfViewer");
        viewer->setProperty("contentLocked", locked);
        const auto initial = viewer->position();
        dragAt(title ? QPoint(220, 70) : QPoint(320, 220), QPoint(80, 0), touch);
        if (locked) QCOMPARE(viewer->position(), initial);
        else QVERIFY(viewer->x() > initial.x() + 20);
        QCOMPARE(view->property("underneath").toInt(), 0);
    }
    void pdfLockControlsPinching_data() {
        QTest::addColumn<bool>("locked");
        QTest::newRow("unlocked") << false;
        QTest::newRow("locked") << true;
    }
    void pdfLockControlsPinching() {
        QFETCH(bool, locked);
        if (!pdfAvailable) QSKIP(qPrintable(pdfUnavailableReason));
        createMediaScene(); QVERIFY(view); QVERIFY(pdfPageView());
        auto viewer = visualChild(view.get(), "pdfViewer");
        viewer->setProperty("contentLocked", locked);
        auto pdf = pdfPageView();
        const auto initialPosition = viewer->position();
        const auto initialWidth = viewer->property("viewerWidth").toReal();
        const auto initialScale = pdf->property("renderScale").toReal();
        pinchAt(QPoint(320, 220));
        if (locked) {
            QCOMPARE(viewer->position(), initialPosition);
            QCOMPARE(viewer->property("viewerWidth").toReal(), initialWidth);
            QTRY_VERIFY(pdf->property("renderScale").toReal() > initialScale);
        } else {
            QVERIFY(viewer->property("viewerWidth").toReal() > initialWidth);
        }
        QCOMPARE(view->property("underneath").toInt(), 0);
    }
    void pdfLockControlsWheel_data() {
        QTest::addColumn<bool>("locked");
        QTest::addColumn<bool>("alt");
        for (bool locked : {false, true})
            for (bool alt : {false, true})
                QTest::newRow(qPrintable(QString("%1-%2").arg(locked ? "locked" : "unlocked",
                    alt ? "alt-wheel" : "wheel"))) << locked << alt;
    }
    void pdfLockControlsWheel() {
        QFETCH(bool, locked); QFETCH(bool, alt);
        if (!pdfAvailable) QSKIP(qPrintable(pdfUnavailableReason));
        createMediaScene(); QVERIFY(view); QVERIFY(pdfPageView());
        auto viewer = visualChild(view.get(), "pdfViewer");
        viewer->setProperty("contentLocked", locked);
        auto pdf = pdfPageView();
        pdf->setProperty("renderScale", 2.0); // Make scrolling possible in either lock state.
        QTest::qWait(100);
        const auto initialWidth = viewer->property("viewerWidth").toReal();
        const auto initialY = pdf->property("contentY").toReal();
        wheelAt(QPoint(320, 220), alt ? Qt::AltModifier : Qt::NoModifier);
        if (locked) {
            QCOMPARE(viewer->property("viewerWidth").toReal(), initialWidth);
            QVERIFY(pdf->property("contentY").toReal() > initialY);
        } else if (alt) {
            QVERIFY(viewer->property("viewerWidth").toReal() < initialWidth);
        } else {
            QCOMPARE(viewer->property("viewerWidth").toReal(), initialWidth);
            QCOMPARE(pdf->property("contentY").toReal(), initialY);
        }
        QCOMPARE(view->property("underneathWheels").toInt(), 0);
    }
    void overlaysBlockPdfTaps_data() {
        QTest::addColumn<QString>("overlayType");
        QTest::addColumn<bool>("touch");
        for (const QString &type : {"menu", "viewer"})
            for (bool touch : {false, true})
                QTest::newRow(qPrintable(type + (touch ? "-touch" : "-mouse"))) << type << touch;
    }
    void overlaysBlockPdfTaps() {
        QFETCH(QString, overlayType); QFETCH(bool, touch);
        if (!pdfAvailable) QSKIP(qPrintable(pdfUnavailableReason));
        createMediaScene(overlayType); QVERIFY(view); QVERIFY(pdfPageView());
        visualChild(view.get(), "pdfViewer")->setProperty("contentLocked", true);
        auto pdf = pdfPageView();
        QVERIFY(QMetaObject::invokeMethod(pdf, "selectAll"));
        QTRY_VERIFY(!pdf->property("selectedText").toString().isEmpty());
        const auto selected = pdf->property("selectedText").toString();
        clickAt(QPoint(340, 220), touch);
        QCOMPARE(pdf->property("selectedText").toString(), selected);
        QCOMPARE(view->property("underneath").toInt(), 0);
        // Positive control: the same point must reach the PDF once the overlay is hidden.
        visualChild(view.get(), overlayType + "Overlay")->setVisible(false);
        clickAt(QPoint(340, 220), touch);
        QTRY_VERIFY_WITH_TIMEOUT(pdf->property("selectedText").toString() != selected, 1000);
    }
    void overlaysBlockPdfGestures_data() {
        QTest::addColumn<QString>("overlayType");
        QTest::newRow("menu") << QString("menu");
        QTest::newRow("viewer") << QString("viewer");
    }
    void overlaysBlockPdfGestures() {
        QFETCH(QString, overlayType);
        if (!pdfAvailable) QSKIP(qPrintable(pdfUnavailableReason));
        createMediaScene(overlayType); QVERIFY(view); QVERIFY(pdfPageView());
        visualChild(view.get(), "pdfViewer")->setProperty("contentLocked", true);
        auto pdf = pdfPageView();
        pdf->setProperty("renderScale", 2.0);
        QTest::qWait(100);
        const auto initialY = pdf->property("contentY").toReal();
        const auto initialScale = pdf->property("renderScale").toReal();
        wheelAt(QPoint(320, 220));
        QCOMPARE(pdf->property("contentY").toReal(), initialY);
        auto foreground = visualChild(view.get(), overlayType + "Overlay");
        const auto initialWidth = foreground->width();
        pinchAt(QPoint(320, 220));
        if (overlayType == "viewer") QVERIFY(foreground->width() > initialWidth);
        QCOMPARE(pdf->property("renderScale").toReal(), initialScale);
        QCOMPARE(pdf->property("contentY").toReal(), initialY);
        QCOMPARE(view->property("underneath").toInt(), 0);
        QCOMPARE(view->property("underneathWheels").toInt(), 0);
        visualChild(view.get(), overlayType + "Overlay")->setVisible(false);
        wheelAt(QPoint(320, 220));
        QVERIFY(pdf->property("contentY").toReal() > initialY);
    }

    void stageOverlapKeepsFrontViewer_data() {
        QTest::addColumn<bool>("pdfCreatedLast");
        QTest::addColumn<bool>("locked");
        QTest::addColumn<bool>("touch");
        QTest::addColumn<bool>("title");
        for (bool pdfCreatedLast : {false, true})
            for (bool locked : {false, true})
                for (bool touch : {false, true})
                    for (bool title : {false, true})
                        QTest::newRow(qPrintable(QString("%1-%2-%3-%4").arg(
                            pdfCreatedLast ? "pdf-newer" : "pdf-older", locked ? "locked" : "unlocked",
                            touch ? "touch" : "mouse", title ? "title" : "body")))
                            << pdfCreatedLast << locked << touch << title;
    }
    void stageOverlapKeepsFrontViewer() {
        QFETCH(bool, pdfCreatedLast); QFETCH(bool, locked); QFETCH(bool, touch); QFETCH(bool, title);
        if (!pdfAvailable) QSKIP(qPrintable(pdfUnavailableReason));
        createStageScene(pdfCreatedLast, locked); QVERIFY(view); QVERIFY(pdfPageView());
        auto foreground = visualChild(view.get(), "viewerOverlay"); QVERIFY(foreground);
        auto background = visualChild(view.get(), "pdfViewer"); QVERIFY(background);
        QVERIFY(foreground->z() > background->z());
        QVERIFY(!background->property("selected").toBool());
        auto pdf = pdfPageView();
        QVERIFY(QMetaObject::invokeMethod(pdf, "selectAll"));
        QTRY_VERIFY(!pdf->property("selectedText").toString().isEmpty());
        const auto selectedText = pdf->property("selectedText").toString();
        const auto pdfZ = background->z();
        QSignalSpy underneath(visualChild(view.get(), "hotspotBackdrop"), SIGNAL(contentRequested(QVariant)));
        QVERIFY(underneath.isValid());
        const auto point = title ? QPoint(220, 118) : QPoint(320, 220);
        engine.globalObject().setProperty("hitPoint", engine.toScriptValue(window.mapToGlobal(point)));
        QCOMPARE(evaluate("view.viewerAt(hitPoint)").toQObject(), foreground);
        clickAt(point, touch);
        QCOMPARE(underneath.count(), 0);
        QCOMPARE(qvariant_cast<QObject *>(view->property("_selectedViewer")), foreground);
        QCOMPARE(background->z(), pdfZ);
        QVERIFY(!background->property("selected").toBool());
        QCOMPARE(pdf->property("selectedText").toString(), selectedText);
    }
    void stageOverlappingPdfs_data() { stageOverlapKeepsFrontViewer_data(); }
    void stageOverlappingPdfs() {
        QFETCH(bool, pdfCreatedLast); QFETCH(bool, locked); QFETCH(bool, touch); QFETCH(bool, title);
        if (!pdfAvailable) QSKIP(qPrintable(pdfUnavailableReason));
        createStageScene(pdfCreatedLast, locked, true); QVERIFY(view); QVERIFY(pdfPageView());
        auto foreground = visualChild(view.get(), "viewerOverlay"); QVERIFY(foreground);
        auto background = visualChild(view.get(), "pdfViewer"); QVERIFY(background);
        auto pdf = pdfPageView();
        QVERIFY(QMetaObject::invokeMethod(pdf, "selectAll"));
        QTRY_VERIFY(!pdf->property("selectedText").toString().isEmpty());
        const auto selectedText = pdf->property("selectedText").toString();
        clickAt(title ? QPoint(220, 118) : QPoint(320, 220), touch);
        QCOMPARE(qvariant_cast<QObject *>(view->property("_selectedViewer")), foreground);
        QVERIFY(!background->property("selected").toBool());
        QCOMPARE(pdf->property("selectedText").toString(), selectedText);
    }

    void stageCanSelectExposedPdf_data() { pdfTapRequiresLock_data(); }
    void stageCanSelectExposedPdf() {
        QFETCH(bool, touch); QFETCH(bool, locked);
        if (!pdfAvailable) QSKIP(qPrintable(pdfUnavailableReason));
        createStageScene(true, locked); QVERIFY(view); QVERIFY(pdfPageView());
        auto pdf = visualChild(view.get(), "pdfViewer");
        auto image = visualChild(view.get(), "viewerOverlay");
        QSignalSpy underneath(visualChild(view.get(), "hotspotBackdrop"), SIGNAL(contentRequested(QVariant)));
        QVERIFY(underneath.isValid());
        clickAt(QPoint(110, 240), touch);
        QCOMPARE(qvariant_cast<QObject *>(view->property("_selectedViewer")), pdf);
        QVERIFY(pdf->z() > image->z());
        QCOMPARE(underneath.count(), 0);
    }
    void stageSelectsCustomViewerByStackingOrder_data() {
        QTest::addColumn<bool>("touch");
        QTest::newRow("mouse") << false;
        QTest::newRow("touch") << true;
    }
    void stageSelectsCustomViewerByStackingOrder() {
        QFETCH(bool, touch);
        createView("DsWaffleStage", R"(({launcher:null,launcherButtonVisible:false,
            glassEnabled:false,viewerEnterAnimation:0}))"); QVERIFY(view);
        // Pluggable viewers can leave selection to the stage's tap handler.
        QQmlComponent component(&engine);
        component.setData(R"(
            import QtQuick
            import Dsqt.Waffles
            DsViewer {
                width: viewerWidth; height: viewerHeight
                enterAnimation: DsViewer.None
                property bool selected: false
                Rectangle { anchors.fill: parent; color: "gray" }
            }
        )", QUrl("qrc:/stage-custom-viewer.qml"));
        QVERIFY2(component.isReady(), qPrintable(component.errorString()));
        view->setProperty("viewer", QVariant::fromValue(&component));
        evaluate(R"(
            view.openViewer({objectName:"front",x:100,y:100,viewerWidth:300,viewerHeight:200});
            view.openViewer({objectName:"rear",x:100,y:100,viewerWidth:300,viewerHeight:200});
            view.selectViewer(view.getLayer("viewer").children[0]);
        )");
        auto front = visualChild(view.get(), "front"); QVERIFY(front);
        auto rear = visualChild(view.get(), "rear"); QVERIFY(rear);
        QVERIFY(front->z() > rear->z());
        clickAt(QPoint(200, 200), touch);
        QCOMPARE(qvariant_cast<QObject *>(view->property("_selectedViewer")), front);
        // Equal z values use sibling order; empty space still clears selection.
        front->setZ(rear->z());
        clickAt(QPoint(200, 200), touch);
        QCOMPARE(qvariant_cast<QObject *>(view->property("_selectedViewer")), rear);
        clickAt(QPoint(50, 400), touch);
        QVERIFY(!qvariant_cast<QObject *>(view->property("_selectedViewer")));
    }

    void stageIgnoresUnavailableViewers_data() {
        QTest::addColumn<bool>("touch");
        QTest::addColumn<QString>("property");
        for (bool touch : {false, true})
            for (const QString &property : {"visible", "enabled"})
                QTest::newRow(qPrintable(property + (touch ? "-touch" : "-mouse"))) << touch << property;
    }
    void stageIgnoresUnavailableViewers() {
        QFETCH(bool, touch); QFETCH(QString, property);
        createStageScene(true, true, false, "image"); QVERIFY(view);
        auto pdf = visualChild(view.get(), "pdfViewer"); QVERIFY(pdf);
        auto image = visualChild(view.get(), "viewerOverlay"); QVERIFY(image);
        pdf->setZ(image->z() + 1);
        pdf->setProperty(qPrintable(property), false);
        QCOMPARE(evaluate("view.viewerAt(view.mapToGlobal(320,220))").toQObject(), image);
        clickAt(QPoint(320, 220), touch);
        QCOMPARE(qvariant_cast<QObject *>(view->property("_selectedViewer")), image);
        QVERIFY(!pdf->property("selected").toBool());
    }

    void stageSelectAtUsesRequestedLayer_data() {
        QTest::addColumn<QString>("layer");
        QTest::addColumn<bool>("touch");
        for (const QString &layer : {"viewer", "modal1", "modal3"})
            for (bool touch : {false, true})
                QTest::newRow(qPrintable(layer + (touch ? "-touch" : "-mouse"))) << layer << touch;
    }
    void stageSelectAtUsesRequestedLayer() {
        QFETCH(QString, layer); QFETCH(bool, touch);
        createIdleControlsScene(false); QVERIFY(view);
        auto rear = visualChild(view.get(), "pdfViewer"); QVERIFY(rear);
        engine.globalObject().setProperty("selectionLayer", layer);
        evaluate(R"(
            idleViewer.parent = view.getLayer(selectionLayer);
            view.openViewer({stage:view,layer:selectionLayer,objectName:"front",
                x:140,y:140,viewerWidth:320,viewerHeight:230,
                model:{title:"Front",media:{type:"image",filepath:idleAsset}}});
        )");
        auto front = visualChild(view.get(), "front"); QVERIFY(front);
        engine.globalObject().setProperty("selectionPoint", engine.toScriptValue(
            rear->mapToGlobal(QPointF(100, 100))));
        QCOMPARE(evaluate("view.viewerAt(selectionPoint, idleViewer.parent)").toQObject(), front);
        if (layer != "viewer") QVERIFY(evaluate("view.viewerAt(selectionPoint)").isNull());

        rear->setProperty("controlsAwake", false);
        QSignalSpy rearActivity(rear, SIGNAL(controlsAwakeChanged()));
        QVERIFY(rearActivity.isValid());
        evaluate("idleViewer.selectAt(selectionPoint)");
        QCOMPARE(qvariant_cast<QObject *>(view->property("_selectedViewer")), front);
        QVERIFY(front->property("selected").toBool());
        QVERIFY(!rear->property("selected").toBool());
        QCOMPARE(rearActivity.count(), 0);

        front->setVisible(false);
        evaluate("idleViewer.selectAt(selectionPoint)");
        QCOMPARE(qvariant_cast<QObject *>(view->property("_selectedViewer")), rear);
        QVERIFY(rear->property("selected").toBool());
        QVERIFY(!front->property("selected").toBool());
        QVERIFY(rearActivity.count() > 0);
        evaluate("view.selectViewer(null)");
        QVERIFY(!rear->property("selected").toBool());
        rear->setProperty("controlsAwake", false);
        rearActivity.clear();
        evaluate("idleViewer.selectAt(view.mapToGlobal(5, 5))");
        QVERIFY(!qvariant_cast<QObject *>(view->property("_selectedViewer")));
        QCOMPARE(rearActivity.count(), 0);
        clickAt(centerOf(rear), touch);
        QCOMPARE(qvariant_cast<QObject *>(view->property("_selectedViewer")), rear);
        QVERIFY(rear->property("selected").toBool());
    }

    void stageOpacityDoesNotDisableSelection_data() { stageSelectsCustomViewerByStackingOrder_data(); }
    void stageOpacityDoesNotDisableSelection() {
        QFETCH(bool, touch);
        createIdleControlsScene(false); QVERIFY(view);
        auto viewer = visualChild(view.get(), "pdfViewer"); QVERIFY(viewer);
        evaluate("view.selectViewer(null); idleViewer.opacity = 0");
        const QPoint point(300, 230);
        engine.globalObject().setProperty("selectionPoint", engine.toScriptValue(window.mapToGlobal(point)));
        QCOMPARE(evaluate("view.viewerAt(selectionPoint)").toQObject(), viewer);
        clickAt(point, touch);
        QCOMPARE(qvariant_cast<QObject *>(view->property("_selectedViewer")), viewer);
        QVERIFY(viewer->property("selected").toBool());
    }

    void stageFullscreenSelectionPreservesStacking_data() {
        QTest::addColumn<bool>("touch");
        QTest::addColumn<QString>("mediaType");
        for (bool touch : {false, true})
            for (const QString &media : {"image", "pdf"})
                QTest::newRow(qPrintable(media + (touch ? "-touch" : "-mouse"))) << touch << media;
    }
    void stageFullscreenSelectionPreservesStacking() {
        QFETCH(bool, touch); QFETCH(QString, mediaType);
        if (mediaType == "pdf" && !pdfAvailable) QSKIP(qPrintable(pdfUnavailableReason));
        createIdleControlsScene(false, mediaType); QVERIFY(view);
        auto fullscreen = visualChild(view.get(), "pdfViewer"); QVERIFY(fullscreen);
        evaluate(R"(
            view.openViewer({stage:view,objectName:"backgroundViewer",
                x:140,y:140,viewerWidth:320,viewerHeight:230,
                model:{title:"Background",media:{type:"image",filepath:idleAsset}}});
            view.selectViewer(null);
            view.setFullscreen(idleViewer, true);
        )");
        auto background = visualChild(view.get(), "backgroundViewer"); QVERIFY(background);
        engine.globalObject().setProperty("backgroundViewer", engine.newQObject(background));
        QTest::qWait(300);
        const qreal fullscreenZ = fullscreen->z();
        QVERIFY(fullscreenZ > view->property("_scrimZ").toReal());
        engine.globalObject().setProperty("selectionPoint", engine.toScriptValue(
            fullscreen->mapToGlobal(QPointF(fullscreen->width() / 2, fullscreen->height() / 2))));
        fullscreen->setProperty("controlsAwake", false);
        QSignalSpy activity(fullscreen, SIGNAL(controlsAwakeChanged()));
        QVERIFY(activity.isValid());
        evaluate("idleViewer.selectAt(selectionPoint)");
        QVERIFY(activity.count() > 0);
        QVERIFY(!qvariant_cast<QObject *>(view->property("_selectedViewer")));
        QCOMPARE(fullscreen->z(), fullscreenZ);

        // Background passive handlers and direct press-selection paths must both be harmless.
        background->setProperty("controlsAwake", false);
        QSignalSpy backgroundActivity(background, SIGNAL(controlsAwakeChanged()));
        QVERIFY(backgroundActivity.isValid());
        evaluate(R"(
            backgroundViewer.selectAt(backgroundViewer.mapToGlobal(100, 100));
            view.selectViewer(backgroundViewer);
        )");
        QCOMPARE(backgroundActivity.count(), 0);
        QVERIFY(!qvariant_cast<QObject *>(view->property("_selectedViewer")));
        QVERIFY(!background->property("selected").toBool());

        clickAt(centerOf(fullscreen), touch);
        QCOMPARE(fullscreen->z(), fullscreenZ);
        QCOMPARE(qvariant_cast<QObject *>(view->property("_fullscreenViewer")), fullscreen);
        QVERIFY(!background->property("selected").toBool());
        // Explicit selection must also keep the fullscreen viewer above its backdrop.
        evaluate("view.selectViewer(idleViewer)");
        QCOMPARE(qvariant_cast<QObject *>(view->property("_selectedViewer")), fullscreen);
        QVERIFY(fullscreen->property("selected").toBool());
        QCOMPARE(fullscreen->z(), fullscreenZ);
    }

    void pdfZoomCannotShrinkBelowFit() {
        if (!pdfAvailable) QSKIP(qPrintable(pdfUnavailableReason));
        createMediaScene(); QVERIFY(view); QVERIFY(pdfPageView());
        auto viewer = visualChild(view.get(), "pdfViewer");
        viewer->setProperty("contentLocked", true);
        auto pdf = pdfPageView();
        const qreal minimum = pdf->property("minimumRenderScale").toReal();
        QVERIFY(minimum > 0);
        pdf->setProperty("renderScale", minimum / 2);
        QCOMPARE(pdf->property("renderScale").toReal(), minimum);
        auto sequence = QTest::touchEvent(&window, touchDevice, false);
        const QPoint center(320, 220);
        sequence.press(0, center-QPoint(90,0), &window).press(1, center+QPoint(90,0), &window).commit();
        for (int distance : {70,50,30,10}) {
            sequence.move(0,center-QPoint(distance,0),&window).move(1,center+QPoint(distance,0),&window).commit();
            QTest::qWait(30);
            QVERIFY(pdf->property("renderScale").toReal() >= minimum - 0.001);
        }
        sequence.release(0,center-QPoint(10,0),&window).release(1,center+QPoint(10,0),&window).commit();
        QVERIFY(pdf->property("renderScale").toReal() >= minimum - 0.001);
        pinchAt(center);
        QVERIFY(pdf->property("renderScale").toReal() > minimum);
    }

    void lockedPdfFrameBlocksInput_data() {
        QTest::addColumn<bool>("touch");
        QTest::newRow("mouse") << false;
        QTest::newRow("touch") << true;
    }
    void lockedPdfFrameBlocksInput() {
        QFETCH(bool, touch);
        if (!pdfAvailable) QSKIP(qPrintable(pdfUnavailableReason));
        createMediaScene(); QVERIFY(view); QVERIFY(pdfPageView());
        auto viewer = visualChild(view.get(), "pdfViewer");
        viewer->setProperty("contentLocked", true);
        // The portrait page is fitted inside a wider content frame.
        const QPoint margin(90,240);
        clickAt(margin,touch);
        dragAt(margin,QPoint(25,20),touch);
        wheelAt(margin);
        QCOMPARE(view->property("underneath").toInt(),0);
        QCOMPARE(view->property("underneathWheels").toInt(),0);
    }

    void customMenuSurvivesHostReattachment() {
        createQuickMenuHostScene(true); QVERIFY(view);
        evaluate("view.host.openAt(Qt.point(320,240))");
        auto host = qobject_cast<QQuickItem *>(view->property("host").value<QObject *>());
        QVERIFY(host);
        QVERIFY(host->property("mouseMenu").value<QObject *>());
        host->setParentItem(nullptr);
        QVERIFY(!host->property("mouseMenu").value<QObject *>());
        host->setParentItem(view.get());
        evaluate("view.host.openAt(Qt.point(320,240))");
        QTest::qWait(50); // Deliver any delayed closed signal from the previous visual.
        QVERIFY(host->property("mouseMenu").value<QObject *>());
        clickAt(QPoint(320,240),false);
        QCOMPARE(view->property("actions").toInt(),1);
    }

    void panelsBlockHover_data() {
        QTest::addColumn<QString>("type");
        QTest::addColumn<QPoint>("position");
        QTest::newRow("launcher-header") << QString("launcher") << QPoint(120,35);
        QTest::newRow("launcher-custom-header") << QString("launcher-custom") << QPoint(120,35);
        QTest::newRow("launcher-custom-row") << QString("launcher-custom") << QPoint(280,220);
        QTest::newRow("launcher-row") << QString("launcher") << QPoint(280,220);
        QTest::newRow("launcher-close") << QString("launcher") << QPoint(300,430);
        QTest::newRow("presentation-bar") << QString("presentation") << QPoint(300,220);
        QTest::newRow("presentation-tab") << QString("presentation") << QPoint(150,220);
        QTest::newRow("fullscreen-title") << QString("fullscreen") << QPoint(320,190);
        QTest::newRow("fullscreen-tab") << QString("fullscreen") << QPoint(100,220);
        QTest::newRow("keyboard-header") << QString("keyboard") << QPoint(180,120);
        QTest::newRow("keyboard-close") << QString("keyboard") << QPoint(474,122);
        QTest::newRow("viewer-body") << QString("viewer") << QPoint(320,220);
        QTest::newRow("viewer-title") << QString("viewer") << QPoint(220,118);
        QTest::newRow("menu") << QString("menu") << QPoint(340,220);
        QTest::newRow("whiteboard") << QString("whiteboard") << QPoint(320,200);
        QTest::newRow("whiteboard-toolbar") << QString("whiteboard") << QPoint(320,230);
        QTest::newRow("launcher-button") << QString("launcher-button") << QPoint(88,392);
        QTest::newRow("fullscreen-scrim") << QString("fullscreen-stage") << QPoint(110,240);
    }
    void panelsBlockHover() {
        QFETCH(QString, type); QFETCH(QPoint, position);
        createPanelScene(type); QVERIFY(view); QVERIFY(hotspotHover());
        QTest::mouseMove(&window, QPoint(2,2));
        QTest::mouseMove(&window, position, 20);
        QTest::qWait(30);
        QVERIFY(!hotspotHover()->property("hovered").toBool());
        visualChild(view.get(), "panelHost")->setVisible(false);
        QTest::mouseMove(&window, QPoint(2,2));
        QTest::mouseMove(&window, position, 20);
        QTRY_VERIFY(hotspotHover()->property("hovered").toBool());
    }
    void panelsBlockClicks_data() {
        QTest::addColumn<QString>("type");
        QTest::addColumn<QPoint>("position");
        QTest::addColumn<bool>("touch");
        const QList<QPair<QString,QPoint>> targets = {
            {"launcher",{120,35}}, {"launcher",{280,220}}, {"launcher",{300,430}},
            {"launcher-custom",{120,35}}, {"launcher-custom",{280,220}}, {"launcher-custom",{300,430}},
            {"presentation",{300,220}}, {"presentation",{150,220}},
            {"fullscreen",{320,190}}, {"fullscreen",{100,220}},
            {"keyboard",{180,120}}, {"keyboard",{474,122}},
            {"launcher-button",{88,392}}, {"whiteboard",{320,200}}, {"fullscreen-stage",{110,240}}
        };
        for (auto target : targets)
            for (bool touch : {false,true})
                QTest::newRow(qPrintable(QString("%1-%2-%3-%4").arg(target.first)
                    .arg(target.second.x()).arg(target.second.y()).arg(touch ? "touch" : "mouse")))
                    << target.first << target.second << touch;
    }
    void panelsBlockClicks() {
        QFETCH(QString, type); QFETCH(QPoint, position); QFETCH(bool, touch);
        createPanelScene(type); QVERIFY(view);
        clickAt(position, touch);
        QCOMPARE(view->property("underneath").toInt(), 0);
        visualChild(view.get(), "panelHost")->setVisible(false);
        clickAt(position, touch);
        QCOMPARE(view->property("underneath").toInt(), 1);
    }
    void panelsBlockPdfGestures_data() {
        QTest::addColumn<QString>("type");
        QTest::addColumn<QPoint>("position");
        QTest::newRow("launcher") << QString("launcher") << QPoint(250,110);
        QTest::newRow("launcher-custom") << QString("launcher-custom") << QPoint(250,110);
        QTest::newRow("presentation") << QString("presentation") << QPoint(300,220);
        QTest::newRow("fullscreen") << QString("fullscreen") << QPoint(320,190);
        QTest::newRow("keyboard") << QString("keyboard") << QPoint(260,120);
        QTest::newRow("viewer-controls") << QString("viewer") << QPoint(320,118);
        QTest::newRow("whiteboard") << QString("whiteboard") << QPoint(320,200);
        QTest::newRow("whiteboard-toolbar") << QString("whiteboard") << QPoint(320,230);
        QTest::newRow("fullscreen-scrim") << QString("fullscreen-stage") << QPoint(110,240);
    }
    void panelsBlockPdfGestures() {
        QFETCH(QString, type); QFETCH(QPoint, position);
        if (!pdfAvailable) QSKIP(qPrintable(pdfUnavailableReason));
        createPanelScene(type, true); QVERIFY(view); QVERIFY(pdfPageView());
        auto pdf = pdfPageView();
        pdf->setProperty("renderScale", 2.0);
        QTest::qWait(100);
        QTRY_VERIFY(!pdf->property("moving").toBool());
        if (type == "fullscreen-stage") {
            auto stage = visualChild(view.get(), "panel"); QVERIFY(stage);
            QTRY_VERIFY(stage->property("_fullscreenViewer").value<QObject *>());
            auto fullscreen = qobject_cast<QQuickItem *>(stage->property("_fullscreenViewer").value<QObject *>());
            QVERIFY(fullscreen);
            // This row targets the scrim outside the viewer, not the controller bar.
            QVERIFY(!fullscreen->contains(fullscreen->mapFromItem(view.get(),position)));
        }
        const auto scale = pdf->property("renderScale").toReal();
        const auto scroll = pdf->property("contentY").toReal();
        wheelAt(position);
        QCOMPARE(pdf->property("contentY").toReal(), scroll);
        pinchAt(position);
        QCOMPARE(pdf->property("renderScale").toReal(), scale);
        QCOMPARE(view->property("underneath").toInt(), 0);
        if (type == "fullscreen-stage") {
            auto stage = visualChild(view.get(), "panel"); QVERIFY(stage);
            QVERIFY(stage->property("_fullscreenViewer").value<QObject *>());
            engine.globalObject().setProperty("scrimStage",engine.newQObject(stage));
            evaluate("scrimStage.closeViewer(scrimStage._fullscreenViewer)");
            QTRY_VERIFY(!stage->property("_fullscreenViewer").value<QObject *>());
            QTest::qWait(100);
            wheelAt(position);
            QVERIFY(pdf->property("contentY").toReal() > scroll);
        }
    }

    void fullscreenScrimTouchTapDismisses() {
        createPanelScene("fullscreen-stage"); QVERIFY(view);
        auto stage=visualChild(view.get(),"panel"); QVERIFY(stage);
        QTRY_VERIFY(stage->property("_fullscreenViewer").value<QObject *>());
        clickAt(QPoint(110,240),true);
        QTRY_VERIFY(!stage->property("_fullscreenViewer").value<QObject *>());
        QCOMPARE(view->property("underneath").toInt(),0);
    }

    void panelsStillDrag_data() {
        QTest::addColumn<QString>("type");
        QTest::addColumn<QPoint>("position");
        QTest::addColumn<bool>("touch");
        const QList<QPair<QString,QPoint>> targets = {
            {"launcher",{120,35}}, {"presentation",{300,220}},
            {"fullscreen",{320,190}}, {"keyboard",{180,120}}
        };
        for (auto target : targets)
            for (bool touch : {false,true})
                QTest::newRow(qPrintable(target.first + (touch ? "-touch" : "-mouse")))
                    << target.first << target.second << touch;
    }
    void panelsStillDrag() {
        QFETCH(QString, type); QFETCH(QPoint, position); QFETCH(bool, touch);
        createPanelScene(type); QVERIFY(view);
        auto panel = visualChild(view.get(), "panel"); QVERIFY(panel);
        const auto initial = panel->position();
        dragAt(position, QPoint(50,0), touch);
        QVERIFY(panel->x() > initial.x()+20);
        QCOMPARE(view->property("underneath").toInt(), 0);
    }

    void launcherConfigurationFromToml() {
        QTemporaryFile settingsFile(QCoreApplication::applicationDirPath() + "/launcher-XXXXXX.toml");
        QVERIFY(settingsFile.open());
        QVERIFY(settingsFile.write(R"(
[waffles.launcher]
title = "Configured library"
width = 510
height = 820
fontFamily = "Segoe UI"
textScale = 1.5
rowHeight = 70
contentTabVisible = false
searchTabVisible = true
iconDirectory = "qrc:/qt/qml/Dsqt/Waffles/data/images/waffles/content_launcher/"
[waffles.launcher.icons]
search = "qrc:/qt/qml/Dsqt/Waffles/data/images/waffles/content_launcher/content.svg"
)") > 0);
        settingsFile.close();
        dsqt::Settings::add("app_settings");
        auto settings = dsqt::Settings::instance().settingsFile("app_settings");
        QVERIFY(settings);
        struct RestoreSettings {
            dsqt::SettingsFile *settings;
            QStringList previousFiles;
            QStringList previousPaths;
            ~RestoreSettings() {
                settings->setExtraFiles(previousFiles);
                dsqt::Settings::instance().setSearchPaths(previousPaths);
                settings->reload();
            }
        } restore{settings, settings->extraFiles(), dsqt::Settings::instance().searchPaths()};
        dsqt::Settings::instance().setSearchPaths({QCoreApplication::applicationDirPath()});
        settings->setExtraFiles({settingsFile.fileName()});
        settings->reload();
        QCOMPARE(settings->getString("waffles.launcher.title").toString(), "Configured library");

        createView("DsContentLauncher", "({stage:null,glassEnabled:false})"); QVERIFY(view);
        QCOMPARE(view->property("title").toString(), "Configured library");
        QCOMPARE(view->property("viewerWidth").toReal(), 510);
        QCOMPARE(view->property("viewerHeight").toReal(), 820);
        QCOMPARE(view->property("fontFamily").toString(), "Segoe UI");
        QCOMPARE(view->property("textScale").toReal(), 1.5);
        QCOMPARE(view->property("rowHeight").toReal(), 70);
        QVERIFY(!view->property("contentTabVisible").toBool());
        QVERIFY(view->property("searchTabVisible").toBool());
        QVERIFY(!itemWithProperty(view.get(), "label", "Content"));
        QVERIFY(itemWithProperty(view.get(), "label", "Search"));
        QCOMPARE(evaluate("view.iconSource('search')").toString(),
                 "qrc:/qt/qml/Dsqt/Waffles/data/images/waffles/content_launcher/content.svg");
        QCOMPARE(evaluate("view.iconSource('folder')").toString(),
                 "qrc:/qt/qml/Dsqt/Waffles/data/images/waffles/content_launcher/folder.svg");
        // Instance values override settings and continue to update the loaded visual.
        evaluate("view.title='Instance library'; view.textScale=2; view.contentTabVisible=true; view.searchTabVisible=false");
        QTRY_COMPARE(visualChild(view.get(), "launcherTitle")->property("text").toString(), "Instance library");
        QTRY_VERIFY(itemWithProperty(view.get(), "label", "Content"));
        QVERIFY(!itemWithProperty(view.get(), "label", "Search"));
        QCOMPARE(evaluate("view.fontSize(14)").toInt(), 28);
        evaluate("view.searchTabVisible=true");
        QTRY_VERIFY(itemWithProperty(view.get(), "label", "Search"));
    }

    void launcherBundledAssetsAndTextBounds_data() {
        QTest::addColumn<double>("textScale");
        QTest::newRow("default") << 1.0;
        QTest::newRow("large") << 1.75;
    }
    void launcherBundledAssetsAndTextBounds() {
        QFETCH(double, textScale);
        createPanelScene("launcher"); QVERIFY(view);
        window.resize(640, 940); view->setHeight(940);
        auto panel = visualChild(view.get(), "panel"); QVERIFY(panel);
        panel->setProperty("viewerWidth", 453);
        panel->setProperty("viewerHeight", 840);
        panel->setProperty("textScale", textScale);
        engine.globalObject().setProperty("launcher", engine.newQObject(panel));
        QCOMPARE(panel->property("title").toString(), "Content Launcher");
        for (const QString &name : {"back", "back_pressed", "close", "content", "content_selected",
                "folder", "image", "image_selected", "next", "next_selected", "pdf", "pdf_selected",
                "playlist", "search", "search_selected", "video", "video_selected", "weblink", "weblink_selected"}) {
            const auto source = evaluate("launcher.iconSource('" + name + "')").toString();
            QVERIFY(source.startsWith("qrc:/qt/qml/Dsqt/Waffles/"));
            QVERIFY2(QFile::exists(source.mid(3)), qPrintable(source));
        }
        QTest::qWait(100);
        auto title = visualChild(panel, "launcherTitle"); QVERIFY(title);
        auto rowTitle = visualChild(panel, "launcherRowTitle"); QVERIFY(rowTitle);
        auto contentTab = itemWithProperty(panel, "label", "Content"); QVERIFY(contentTab);
        auto searchTab = itemWithProperty(panel, "label", "Search"); QVERIFY(searchTab);
        for (auto item : {title, rowTitle, contentTab, searchTab}) {
            const auto bounds = item->mapRectToItem(panel, item->boundingRect());
            QVERIFY2(bounds.left() >= 0 && bounds.right() <= panel->width() + 1, qPrintable(item->objectName()));
            QVERIFY(bounds.top() >= 0 && bounds.bottom() <= panel->height());
        }
        QCOMPARE(title->property("font").value<QFont>().pixelSize(), qRound(32 * textScale));
        QCOMPARE(rowTitle->property("font").value<QFont>().pixelSize(), qRound(14 * textScale));
        const auto snapshots = qEnvironmentVariable("DSQT_LAUNCHER_SNAPSHOT_DIR");
        if (!snapshots.isEmpty()) {
            QTest::qWait(500);
            QVERIFY(window.grabWindow().save(snapshots + "/launcher-" + QTest::currentDataTag() + ".png"));
        }
        clickAt(centerOf(searchTab), false);
        QTRY_COMPARE(panel->property("viewMode").toString(), "search");
        QTest::qWait(350);
        auto field = visualChild(panel, "launcherSearchField"); QVERIFY(field);
        QVERIFY(field->height() >= field->property("font").value<QFont>().pixelSize());
        const auto fieldBounds = field->mapRectToItem(panel, field->boundingRect());
        QVERIFY(fieldBounds.left() >= 0 && fieldBounds.right() <= panel->width());
        if (!snapshots.isEmpty())
            QVERIFY(window.grabWindow().save(snapshots + "/launcher-search-" + QTest::currentDataTag() + ".png"));
        engine.globalObject().setProperty("launcher", QJSValue());
    }

    void launcherReplacementRowsKeepNavigation_data() { launcherStillOpensRowsAndScrolls_data(); }
    void launcherReplacementRowsKeepNavigation() {
        QFETCH(bool, touch); QFETCH(bool, custom);
        createPanelScene("launcher", false, custom); QVERIFY(view);
        auto panel = visualChild(view.get(), "panel"); QVERIFY(panel);
        window.resize(640, 900); view->setHeight(900);
        panel->setProperty("viewerHeight", 762);
        auto host = visualChild(view.get(), "panelHost"); QVERIFY(host);
        auto adapter = host->findChild<QObject *>("launcherAdapter"); QVERIFY(adapter);
        engine.globalObject().setProperty("adapter", engine.newQObject(adapter));
        engine.globalObject().setProperty("launcher", engine.newQObject(panel));
        evaluate("adapter.displayedItems=[{title:'Folder',kind:'folder',hasChildren:true,thumbnail:''}]");
        QTest::qWait(50);
        auto row = itemWithProperty(panel, "text", "Folder"); QVERIFY(row);
        clickAt(centerOf(row), touch);
        QCOMPARE(host->property("actions").toInt(), 1);
        // Current playlist uses the same row contract.
        evaluate("adapter.currentPlaylist={title:'Current',kind:'playlist',hasChildren:true,thumbnail:''}");
        QTest::qWait(50);
        row = itemWithProperty(panel, "text", "Current"); QVERIFY(row);
        clickAt(centerOf(row), touch);
        QCOMPARE(host->property("actions").toInt(), 2);
        // Search-folder activation switches to content and calls the same adapter.
        evaluate("launcher.viewMode='search'");
        QTest::qWait(350);
        row = itemWithProperty(panel, "text", "Folder"); QVERIFY(row);
        clickAt(centerOf(row), touch);
        QTRY_COMPARE(panel->property("viewMode").toString(), "content");
        QCOMPARE(host->property("actions").toInt(), 3);
        QCOMPARE(view->property("underneath").toInt(), 0);
        engine.globalObject().setProperty("adapter", QJSValue());
        engine.globalObject().setProperty("launcher", QJSValue());
    }

    void launcherStillOpensRowsAndScrolls_data() {
        QTest::addColumn<bool>("touch");
        QTest::addColumn<bool>("custom");
        for (bool touch : {false, true})
            for (bool custom : {false, true})
                QTest::newRow(qPrintable(QString("%1-%2").arg(touch ? "touch" : "mouse")
                    .arg(custom ? "custom" : "default"))) << touch << custom;
    }
    void launcherStillOpensRowsAndScrolls() {
        QFETCH(bool, touch); QFETCH(bool, custom);
        createPanelScene("launcher", false, custom); QVERIFY(view);
        auto host = visualChild(view.get(), "panelHost"); QVERIFY(host);
        auto panel = visualChild(view.get(), "panel"); QVERIFY(panel);
        clickAt(QPoint(280,220), touch);
        QCOMPARE(host->property("actions").toInt(), 1);
        auto list = itemWithProperty(panel, "count", 20); QVERIFY(list);
        const auto y = list->property("contentY").toReal();
        const auto panelPosition = panel->position();
        if (touch) dragAt(QPoint(280,310), QPoint(0,-70), true);
        else wheelAt(QPoint(280,310));
        QTRY_VERIFY(list->property("contentY").toReal() > y);
        QCOMPARE(panel->position(), panelPosition);
        QCOMPARE(host->property("actions").toInt(), 1);
        QCOMPARE(view->property("underneath").toInt(), 0);
    }
    void launcherSearchStillWorks_data() { launcherStillOpensRowsAndScrolls_data(); }
    void launcherSearchStillWorks() {
        QFETCH(bool, touch); QFETCH(bool, custom);
        createPanelScene("launcher", false, custom); QVERIFY(view);
        window.resize(640,900); view->setHeight(900);
        auto panel = visualChild(view.get(), "panel"); QVERIFY(panel);
        panel->setProperty("viewerHeight", 762);
        auto tab = itemWithProperty(panel, "label", "Search"); QVERIFY(tab);
        clickAt(centerOf(tab), touch);
        QCOMPARE(panel->property("viewMode").toString(), "search");
        QTRY_VERIFY(visualChild(panel, "launcherSearchField"));
        auto field = visualChild(panel, "launcherSearchField");
        QTRY_VERIFY(field->hasActiveFocus());
        for (char key : QByteArray("test")) QTest::keyClick(&window, key);
        QCOMPARE(field->property("text").toString(), "test");
        auto adapter = visualChild(view.get(), "panelHost")->findChild<QObject *>("launcherAdapter");
        QVERIFY(adapter);
        QCOMPARE(adapter->property("searchQuery").toString(), "test");
        QTRY_VERIFY_WITH_TIMEOUT(itemWithProperty(panel, "key", int(Qt::Key_A)), 3000);
        QTest::qWait(300); // Wait for the docked keyboard's height animation.
        clickAt(centerOf(itemWithProperty(panel, "key", int(Qt::Key_A))), touch);
        QTRY_COMPARE(field->property("text").toString().toLower(), "testa");
        auto chip = itemWithProperty(panel, "label", "Images"); QVERIFY(chip);
        clickAt(centerOf(chip), touch);
        QCOMPARE(engine.newQObject(adapter).property("searchKinds").property(0).toString(), "image");
        const auto start = panel->position();
        dragAt(QPoint(120,35), QPoint(50,0), touch);
        QVERIFY(panel->x() > start.x()+20);
        QCOMPARE(view->property("underneath").toInt(), 0);
    }
    void controllerButtonsStillWork_data() { stageSelectsCustomViewerByStackingOrder_data(); }
    void controllerButtonsStillWork() {
        QFETCH(bool, touch);
        createPanelScene("presentation"); QVERIFY(view);
        auto panel = visualChild(view.get(), "panel"); QVERIFY(panel);
        auto button = itemWithProperty(panel, "icon", QUrl("qrc:/qt/qml/Dsqt/Waffles/data/images/waffles/media/arrow_right.svg"));
        QVERIFY(button);
        clickAt(centerOf(button), touch);
        auto host = visualChild(view.get(), "panelHost");
        QCOMPARE(host->property("actions").toInt(), 1);
        QCOMPARE(host->findChild<QObject *>("playlistStub")->property("index").toInt(), 2);
        clickAt(QPoint(150,220), touch);
        QVERIFY(panel->property("collapsed").toBool());
        // The hidden bar must release its old footprint to the presentation.
        clickAt(QPoint(300,220), touch);
        QCOMPARE(view->property("underneath").toInt(), 1);
    }

    void launcherCloseButtonWorks_data() {
        QTest::addColumn<bool>("touch");
        QTest::addColumn<bool>("search");
        QTest::addColumn<int>("part");
        QTest::addColumn<bool>("custom");
        for (bool touch : {false, true})
            for (bool search : {false, true})
                for (int part : {-1, 0, 1})
                    for (bool custom : {false, true})
                    QTest::newRow(qPrintable(QString("%1-%2-%3-%4").arg(touch ? "touch" : "mouse")
                        .arg(search ? "search" : "content").arg(part).arg(custom ? "custom" : "default")))
                        << touch << search << part << custom;
    }
    void launcherCloseButtonWorks() {
        QFETCH(bool, touch); QFETCH(bool, search); QFETCH(int, part); QFETCH(bool, custom);
        createPanelScene("launcher", false, custom); QVERIFY(view);
        auto panel = visualChild(view.get(), "panel"); QVERIFY(panel);
        if (search) {
            auto tab = itemWithProperty(panel, "label", "Search"); QVERIFY(tab);
            clickAt(centerOf(tab), touch);
            QTRY_COMPARE(panel->property("viewMode").toString(), "search");
            QTest::qWait(300);
        }
        auto button = visualChild(panel, "launcherCloseButton"); QVERIFY(button);
        clickAt(centerOf(button) + QPoint(0, part * 10), touch);
        QVERIFY(!panel->property("shown").toBool());
        QTRY_VERIFY(!panel->isVisible());
        QCOMPARE(view->property("underneath").toInt(), 0);
        panel->setProperty("shown", true);
        QTRY_VERIFY(panel->isVisible());
    }

    void whiteboardToolbarMoves_data() { stageSelectsCustomViewerByStackingOrder_data(); }
    void whiteboardToolbarMoves() {
        QFETCH(bool, touch);
        createPanelScene("whiteboard"); QVERIFY(view);
        auto board = visualChild(view.get(), "panel"); QVERIFY(board);
        // Exercise the fit-to-window transform used by ECPresenter.
        board->setTransformOrigin(QQuickItem::TopLeft);
        board->setScale(0.25);
        board->setSize(QSizeF(1600, 1000));
        auto toolbar = visualChild(board, "whiteboardToolbar"); QVERIFY(toolbar);
        auto handle = visualChild(toolbar, "whiteboardDragHandle"); QVERIFY(handle);
        QTRY_VERIFY(qAbs(toolbar->x() + toolbar->width() + 32 - board->width()) < 1);
        QTRY_VERIFY(qAbs(toolbar->y() + toolbar->height()/2 - board->height()/2) < 1);
        auto handleBackground = qvariant_cast<QObject *>(handle->property("background"));
        QVERIFY(handleBackground);
        const QColor restingFill = handleBackground->property("color").value<QColor>();
        const auto initial = toolbar->position();
        dragAt(centerOf(handle), QPoint(-50,-20), touch);
        QVERIFY(qAbs(toolbar->x() - (initial.x() - 200)) < 5);
        QVERIFY(qAbs(toolbar->y() - (initial.y() - 80)) < 5);
        QVERIFY(!board->property("hasDrawing").toBool());
        QVERIFY(!board->property("drawing").toBool());
        QTRY_VERIFY(!handle->property("down").toBool());
        if (!touch) QTest::mouseMove(&window, centerOf(handle), 20);
        QCOMPARE(handleBackground->property("color").value<QColor>(), restingFill);
        const auto moved = toolbar->position();
        board->setProperty("shown", false);
        board->setProperty("shown", true);
        QCOMPARE(toolbar->position(), moved);
        auto highlighter = visualChild(toolbar, "highlighterButton"); QVERIFY(highlighter);
        const auto previousTool = board->property("tool");
        clickAt(centerOf(highlighter), touch);
        QVERIFY(board->property("tool") != previousTool);
        QCOMPARE(toolbar->position(), moved);
        QVERIFY(!board->property("hasDrawing").toBool());
        dragAt(centerOf(handle), QPoint(70,40) - centerOf(handle), touch);
        QVERIFY(qAbs(toolbar->x()) < 1);
        QVERIFY(qAbs(toolbar->y()) < 1);
        dragAt(centerOf(handle), QPoint(620,440) - centerOf(handle), touch);
        QVERIFY(qAbs(toolbar->x() + toolbar->width() - board->width()) < 1);
        QVERIFY(qAbs(toolbar->y() + toolbar->height() - board->height()) < 1);
        board->setSize(QSizeF(1200,700));
        QTRY_VERIFY(toolbar->x() >= 0 && toolbar->x() + toolbar->width() <= board->width() + 1);
        QTRY_VERIFY(toolbar->y() >= 0 && toolbar->y() + toolbar->height() <= board->height() + 1);
        QVERIFY(!board->property("hasDrawing").toBool());
        QCOMPARE(view->property("underneath").toInt(), 0);
    }

    void whiteboardStillDraws_data() { stageSelectsCustomViewerByStackingOrder_data(); }
    void whiteboardStillDraws() {
        QFETCH(bool, touch);
        createPanelScene("whiteboard"); QVERIFY(view);
        auto panel = visualChild(view.get(), "panel"); QVERIFY(panel);
        dragAt(QPoint(320,150), QPoint(50,30), touch);
        QVERIFY(panel->property("hasDrawing").toBool());
        QVERIFY(panel->property("canUndo").toBool());
        QVERIFY(!panel->property("drawing").toBool());
        QCOMPARE(view->property("underneath").toInt(), 0);
        QVERIFY(QMetaObject::invokeMethod(panel, "undo"));
        QVERIFY(!panel->property("hasDrawing").toBool());
    }

    void simulatedClusterConsumesInput_data() {
        QTest::addColumn<QString>("receiver");
        QTest::addColumn<bool>("releaseShift");
        for (const QString &receiver : {"button", "handler", "mouseArea"})
            for (bool releaseShift : {false, true})
                QTest::newRow(qPrintable(receiver + (releaseShift ? "-release-shift" : "-hold-shift")))
                    << receiver << releaseShift;
    }
    void simulatedClusterConsumesInput() {
        QFETCH(QString, receiver); QFETCH(bool, releaseShift);
        createClusterScene(receiver); QVERIFY(view);
        const QPoint position(250, 200);
        clickAt(position, false);
        QCOMPARE(view->property("actions").toInt(), 1);
        view->setProperty("actions", 0);
        QTest::mousePress(&window, Qt::LeftButton, Qt::ShiftModifier, position);
        QTest::qWait(30);
        QTest::mouseMove(&window, position + QPoint(2, 0));
        QTRY_COMPARE(view->property("menus").toInt(), 1);
        QTest::mouseRelease(&window, Qt::LeftButton,
            releaseShift ? Qt::NoModifier : Qt::ShiftModifier, position + QPoint(2, 0));
        QCOMPARE(view->property("releases").toInt(), 1);
        QCOMPARE(view->property("actions").toInt(), 0);
        clickAt(position, false);
        QCOMPARE(view->property("actions").toInt(), 1);
    }

    void touchClusterConsumesInput_data() {
        QTest::addColumn<QString>("receiver");
        QTest::addColumn<bool>("staggered");
        for (const QString &receiver : {"button", "handler", "mouseArea"})
            for (bool staggered : {false, true})
                QTest::newRow(qPrintable(receiver + (staggered ? "-staggered" : "-together")))
                    << receiver << staggered;
    }
    void touchClusterConsumesInput() {
        QFETCH(QString, receiver); QFETCH(bool, staggered);
        createClusterScene(receiver); QVERIFY(view);
        const QPoint center(250, 200);
        clickAt(center, true);
        QCOMPARE(view->property("actions").toInt(), 1);
        view->setProperty("actions", 0);
        auto sequence = QTest::touchEvent(&window, touchDevice, false);
        const QList<QPoint> points{center, center+QPoint(30,0), center+QPoint(0,30),
                                  center+QPoint(30,30), center+QPoint(15,15)};
        if (staggered) {
            for (int i=0; i<5; ++i) {
                for (int j=0; j<i; ++j) sequence.stationary(j);
                sequence.press(i, points[i], &window).commit();
                QTest::qWait(10);
            }
        } else {
            for (int i=0; i<5; ++i) sequence.press(i, points[i], &window);
            sequence.commit();
        }
        QTest::qWait(30);
        for (int i=0; i<5; ++i) sequence.move(i, points[i]+QPoint(2,0), &window);
        sequence.commit();
        QTRY_COMPARE(view->property("menus").toInt(), 1);
        // Releasing one at a time must not turn the last finger into a normal tap.
        for (int i=4; i>=0; --i) {
            for (int j=0; j<i; ++j) sequence.stationary(j);
            sequence.release(i, points[i]+QPoint(2,0), &window).commit();
            QTest::qWait(10);
        }
        QCOMPARE(view->property("releases").toInt(), 1);
        QCOMPARE(view->property("actions").toInt(), 0);
        clickAt(center, true);
        QCOMPARE(view->property("actions").toInt(), 1);
    }

    void touchClusterKeepsUnrelatedInput() {
        createClusterScene("handler"); QVERIFY(view);
        auto sequence=QTest::touchEvent(&window,touchDevice,false);
        const QPoint center(100,100), other(550,400);
        for (int i=0; i<5; ++i) sequence.press(i,center+QPoint(i*10,0),&window);
        sequence.commit();
        for (int i=0; i<5; ++i) sequence.stationary(i);
        sequence.press(5,other,&window).commit();
        for (int i=0; i<5; ++i) sequence.stationary(i);
        sequence.release(5,other,&window).commit();
        QCOMPARE(view->property("actions").toInt(),1);
        for (int i=0; i<5; ++i) sequence.release(i,center+QPoint(i*10,0),&window);
        sequence.commit();
        QCOMPARE(view->property("actions").toInt(),1);
    }

    void touchClusterBlocksPdfGestures() {
        if (!pdfAvailable) QSKIP(qPrintable(pdfUnavailableReason));
        createMediaScene(); QVERIFY(view); QVERIFY(pdfPageView());
        visualChild(view.get(), "pdfViewer")->setProperty("contentLocked", true);
        auto manager = new dsqt::ui::DsQmlClusterManager(view.get());
        manager->setSize(view->size());
        manager->setMinClusterTouchCount(5);
        manager->setMinClusterSeperation(150);
        manager->setBoundingBoxSize(250);
        manager->setTriggerTime(0);
        auto pdf = pdfPageView();
        QVERIFY(QMetaObject::invokeMethod(pdf, "selectAll"));
        const auto selected = pdf->property("selectedText").toString();
        QVERIFY(!selected.isEmpty());
        const auto initialScale = pdf->property("renderScale").toReal();
        auto sequence = QTest::touchEvent(&window, touchDevice, false);
        const QPoint center(320,220);
        for (int i=0; i<5; ++i) sequence.press(i,center+QPoint((i-2)*15,0),&window);
        sequence.commit();
        for (int distance : {20,30,40}) {
            for (int i=0; i<5; ++i) sequence.move(i,center+QPoint((i-2)*distance,0),&window);
            sequence.commit();
            QTest::qWait(20);
        }
        for (int i=0; i<5; ++i) sequence.release(i,center+QPoint((i-2)*40,0),&window);
        sequence.commit();
        QCOMPARE(pdf->property("renderScale").toReal(),initialScale);
        QCOMPARE(pdf->property("selectedText").toString(),selected);
        QCOMPARE(view->property("underneath").toInt(),0);
        // Two-finger PDF zoom remains available.
        pinchAt(center);
        QVERIFY(pdf->property("renderScale").toReal()>initialScale);
    }

    void clusterCancellationReleasesInput_data() {
        QTest::addColumn<bool>("touch");
        QTest::newRow("mouse") << false;
        QTest::newRow("touch") << true;
    }
    void clusterCancellationReleasesInput() {
        QFETCH(bool,touch);
        createClusterScene("button"); QVERIFY(view);
        auto manager=view->findChild<dsqt::ui::DsQmlClusterManager *>("clusterInput");
        QVERIFY(manager);
        auto sequence=QTest::touchEvent(&window,touchDevice,false);
        const QPoint point(250,200);
        if (touch) {
            for (int i=0; i<5; ++i) sequence.press(i,point+QPoint(i*10,0),&window);
            sequence.commit();
        } else QTest::mousePress(&window,Qt::LeftButton,Qt::ShiftModifier,point);
        QCOMPARE(manager->clusters()->rowCount(),1);
        if (touch) {
            QTouchEvent cancel(QEvent::TouchCancel,touchDevice);
            QCoreApplication::sendEvent(&window,&cancel);
            // Finish the synthetic device's sequence after the platform cancellation.
            for (int i=0; i<5; ++i) sequence.release(i,point+QPoint(i*10,0),&window);
            sequence.commit();
        } else {
            manager->ungrabMouse();
            QTest::mouseRelease(&window,Qt::LeftButton,Qt::NoModifier,point);
        }
        QCOMPARE(manager->clusters()->rowCount(),0);
        QCOMPARE(view->property("releases").toInt(),0);
        QCOMPARE(view->property("actions").toInt(),0);
        clickAt(point,touch);
        QCOMPARE(view->property("actions").toInt(),1);
    }

    void allMediaControlsTimeout_data() {
        QTest::addColumn<bool>("fullscreen");
        QTest::addColumn<bool>("touch");
        QTest::addColumn<QString>("mediaType");
        for (bool fullscreen : {false,true})
            for (bool touch : {false,true})
                for (const QString &media : {"image","pdf"})
                    QTest::newRow(qPrintable(QString("%1-%2-%3").arg(fullscreen ? "fullscreen" : "windowed",
                        touch ? "touch" : "mouse",media))) << fullscreen << touch << media;
    }
    void allMediaControlsTimeout() {
        QFETCH(bool, fullscreen); QFETCH(bool, touch); QFETCH(QString, mediaType);
        if (mediaType == "pdf" && !pdfAvailable) QSKIP(qPrintable(pdfUnavailableReason));
        createIdleControlsScene(fullscreen,mediaType); QVERIFY(view);
        auto viewer = visualChild(view.get(),"pdfViewer"); QVERIFY(viewer);
        auto controller = qobject_cast<QQuickItem *>(qvariant_cast<QObject *>(view->property("_fsController")));
        const QPoint point = fullscreen ? QPoint(320,170) : QPoint(300,230);
        // Leave a stationary mouse over the media: timeout must still work.
        QTest::mouseMove(&window,point);
        QString selection;
        if (mediaType == "pdf") {
            QVERIFY(QMetaObject::invokeMethod(pdfPageView(),"selectAll"));
            QTRY_VERIFY(!pdfPageView()->property("selectedText").toString().isEmpty());
            selection=pdfPageView()->property("selectedText").toString();
        }
        view->setProperty("controlsIdleMs",100);
        QTRY_VERIFY(viewer->property("controlsHidden").toBool());
        if (fullscreen) {
            QVERIFY(controller);
            QTRY_VERIFY(!controller->isVisible());
        } else {
            QTRY_VERIFY(evaluate("idleViewer.controls.every(c => c.opacity === 0 && !c.visible)").toBool());
        }
        clickAt(point,touch);
        QTRY_VERIFY(!viewer->property("controlsHidden").toBool());
        // Disable timeout after reveal so assertions cannot race the short test timer.
        view->setProperty("controlsIdleMs",0);
        if (fullscreen) QTRY_COMPARE(controller->opacity(),1.0);
        else QTRY_VERIFY(evaluate("idleViewer.controls.every(c => c.opacity === 1)").toBool());
        if (mediaType == "pdf") {
            QCOMPARE(pdfPageView()->property("selectedText").toString(),selection);
            clickAt(point,touch);
            QTRY_VERIFY(pdfPageView()->property("selectedText").toString()!=selection);
        }
    }

    void fullscreenIdleModes_data() {
        QTest::addColumn<QString>("mode");
        QTest::addColumn<int>("timeout");
        QTest::newRow("hide") << QString("hide") << 100;
        QTest::newRow("collapse") << QString("collapse") << 100;
        QTest::newRow("none") << QString("none") << 100;
        QTest::newRow("disabled") << QString("hide") << 0;
        QTest::newRow("invalid-stays-visible") << QString("invalid") << 100;
    }
    void fullscreenIdleModes() {
        QFETCH(QString,mode); QFETCH(int,timeout);
        createIdleControlsScene(true); QVERIFY(view);
        auto controller=qobject_cast<QQuickItem *>(qvariant_cast<QObject *>(view->property("_fsController")));
        QVERIFY(controller);
        view->setProperty("fullscreenControllerIdleBehavior",mode);
        view->setProperty("controlsIdleMs",timeout);
        QTest::qWait(500);
        QCOMPARE(controller->property("controlsHidden").toBool(),mode=="hide" && timeout>0);
        QCOMPARE(controller->property("collapsed").toBool(),mode=="collapse");
        if (mode=="collapse") {
            view->setProperty("controlsIdleMs",0);
            auto tab=itemWithProperty(controller,"icon",
                QUrl("qrc:/qt/qml/Dsqt/Waffles/data/images/waffles/window/controller_expand.svg"));
            QVERIFY(tab);
            clickAt(centerOf(tab),false);
            QVERIFY(!controller->property("collapsed").toBool());
        }
        // Changing settings wakes existing controllers and updates their timeout binding.
        view->setProperty("controlsIdleMs",0);
        QTRY_COMPARE(controller->opacity(),1.0);
        QCOMPARE(controller->property("controlsIdleMs").toInt(),0);
        evaluate("view.setFullscreen(idleViewer,false)");
        QTRY_VERIFY(!controller->isVisible());
        evaluate("view.setFullscreen(idleViewer,true)");
        QTRY_COMPARE(controller->opacity(),1.0);
        QVERIFY(!controller->property("collapsed").toBool());
    }

    void controlsStayAwakeDuringPress_data() {
        QTest::addColumn<bool>("fullscreen");
        QTest::addColumn<bool>("touch");
        for (bool fullscreen : {false,true})
            for (bool touch : {false,true})
                QTest::newRow(qPrintable(QString("%1-%2").arg(fullscreen?"fullscreen":"windowed",
                    touch?"touch":"mouse"))) << fullscreen << touch;
    }
    void controlsStayAwakeDuringPress() {
        QFETCH(bool,fullscreen); QFETCH(bool,touch);
        createIdleControlsScene(fullscreen); QVERIFY(view);
        auto viewer=visualChild(view.get(),"pdfViewer"); QVERIFY(viewer);
        const QPoint point = fullscreen ? QPoint(290,290) : QPoint(270,120);
        QTest::mouseMove(&window,point);
        view->setProperty("controlsIdleMs",150);
        auto sequence=QTest::touchEvent(&window,touchDevice,false);
        if (touch) sequence.press(0,point,&window).commit();
        else QTest::mousePress(&window,Qt::LeftButton,Qt::NoModifier,point);
        QTest::qWait(450);
        QVERIFY(!viewer->property("controlsHidden").toBool());
        if (touch) sequence.release(0,point,&window).commit();
        else QTest::mouseRelease(&window,Qt::LeftButton,Qt::NoModifier,point);
        QTRY_VERIFY(viewer->property("controlsHidden").toBool());
        // Moving the mouse must restore controls; a stationary pointer must not keep them alive.
        QTest::mouseMove(&window,QPoint(5,5),20);
        QTest::mouseMove(&window,QPoint(330,210),20);
        QTRY_VERIFY(!viewer->property("controlsHidden").toBool());
        QTRY_VERIFY(viewer->property("controlsHidden").toBool());
    }

    void fullscreenControllerStaysHiddenUnderStationaryMouse() {
        createIdleControlsScene(true); QVERIFY(view);
        auto viewer=visualChild(view.get(),"pdfViewer"); QVERIFY(viewer);
        QTest::mouseMove(&window,QPoint(290,290));
        view->setProperty("controlsIdleMs",100);
        QSignalSpy hiddenChanges(viewer,SIGNAL(controlsHiddenChanged()));
        QVERIFY(hiddenChanges.isValid());
        QTest::qWait(800);
        QVERIFY(viewer->property("controlsHidden").toBool());
        QCOMPARE(hiddenChanges.count(),1);
    }

    void windowedControlsDisabledTimeout() {
        createIdleControlsScene(false); QVERIFY(view);
        view->setProperty("controlsIdleMs",100);
        QTRY_VERIFY(evaluate("idleViewer.controlsHidden").toBool());
        view->setProperty("controlsIdleMs",0);
        QTRY_VERIFY(evaluate("idleViewer.controls.every(c => c.opacity === 1)").toBool());
        QTest::qWait(500);
        QVERIFY(!evaluate("idleViewer.controlsHidden").toBool());
    }


    void shaderParticlePauseVisibilityAndResize() {
        createView("DsShaderParticleField", "({particleCount:500})"); QVERIFY(view);
        auto *field = qobject_cast<DsShaderParticleField *>(view.get()); QVERIFY(field);
        QTRY_VERIFY(field->elapsedSeconds() > .03);
        field->setRunning(false);
        const qreal paused = field->elapsedSeconds();
        QTest::qWait(120); QCOMPARE(field->elapsedSeconds(), paused);
        field->setSize({1200, 300}); field->setRunning(true);
        QTRY_VERIFY(field->elapsedSeconds() > paused + .03);
        field->setVisible(false);
        const qreal hidden = field->elapsedSeconds();
        QTest::qWait(120); QCOMPARE(field->elapsedSeconds(), hidden);
        field->setVisible(true); QTRY_VERIFY(field->elapsedSeconds() > hidden + .03);
        window.hide();
        const qreal hiddenWindow = field->elapsedSeconds();
        QTest::qWait(120); QCOMPARE(field->elapsedSeconds(), hiddenWindow);
        window.show(); QVERIFY(QTest::qWaitForWindowExposed(&window));
        QTRY_VERIFY(field->elapsedSeconds() > hiddenWindow + .03);
        field->setSize({0, 0});
        const qreal zeroSize = field->elapsedSeconds();
        QTest::qWait(120); QCOMPARE(field->elapsedSeconds(), zeroSize);
        field->setSize({300, 1200}); QTRY_VERIFY(field->elapsedSeconds() > zeroSize + .03);
    }
    void shaderParticleSettingsAndBackgroundWiring() {
        createView("DsShaderParticleField", "({running:false})"); QVERIFY(view);
        auto *field = qobject_cast<DsShaderParticleField *>(view.get()); QVERIFY(field);
        field->setColors({"invalid", "transparent"}); QCOMPARE(field->colors(), QStringList{"#ffffff"});
        field->setColors({"#ff0000", "invalid", "#0000ff"});
        QCOMPARE(field->colors(), (QStringList{"#ff0000", "#0000ff"}));
        field->setParticleCount(-1); QCOMPARE(field->particleCount(), 100);
        field->setParticleCount(1000000); QCOMPARE(field->particleCount(), 1000000);
        field->setParticleCount(1500000); QCOMPARE(field->particleCount(), 1000000);
        QCOMPARE(field->flowSpeed(), .12);
        field->setFlowSpeed(.25); QCOMPARE(field->flowSpeed(), .25);
        field->setFlowSpeed(-1); QCOMPARE(field->flowSpeed(), 0.);
        field->setFlowSpeed(10); QCOMPARE(field->flowSpeed(), 4.);
        field->setFlowSpeed(std::numeric_limits<qreal>::quiet_NaN()); QCOMPARE(field->flowSpeed(), 4.);
        field->setColorTransitionSeconds(-5); QCOMPARE(field->colorTransitionSeconds(), .05);
        field->setColorTransitionSeconds(5000); QCOMPARE(field->colorTransitionSeconds(), 3600.);
        field->setColorTransitionSeconds(std::numeric_limits<qreal>::quiet_NaN());
        QCOMPARE(field->colorTransitionSeconds(), 3600.);
        field->setDepthStrength(-1); QCOMPARE(field->depthStrength(), 0.);
        field->setDepthStrength(10); QCOMPARE(field->depthStrength(), 2.);
        field->setSwarmScale(-1); QCOMPARE(field->swarmScale(), .25);
        field->setSwarmScale(10); QCOMPARE(field->swarmScale(), 2.5);
        field->setDepthStrength(std::numeric_limits<qreal>::quiet_NaN());
        QCOMPARE(field->depthStrength(), 2.);
        createView("DsParticleBackground",
            "({animated:false,colors:['#00ff00','#0000ff'],colorTransitionSeconds:2.5,depthStrength:1.6,swarmScale:1.3,flowSpeed:0.25,particleCount:700})");
        QVERIFY(view);
        field = qobject_cast<DsShaderParticleField *>(visualChild(view.get(), "shaderParticleField"));
        QVERIFY(field); QVERIFY(!field->running()); QCOMPARE(field->particleCount(), 700);
        QVERIFY(!evaluate("view.layer.enabled").toBool());
        QVERIFY(evaluate("view.layer.smooth").toBool());
        QCOMPARE(field->colorTransitionSeconds(), 2.5);
        QCOMPARE(field->flowSpeed(), .25);
        QCOMPARE(field->depthStrength(), 1.6);
        QCOMPARE(field->swarmScale(), 1.3);
        QCOMPARE(field->colors(), (QStringList{"#00ff00", "#0000ff"}));
        view->setProperty("animated", true); QTRY_VERIFY(field->elapsedSeconds() > .03);
        QVERIFY(evaluate("view.layer.enabled").toBool());
        QVERIFY(evaluate("view.layer.smooth").toBool());
    }

    void shaderTextMatchesNormalFont_data() {
        QTest::addColumn<QString>("message");
        QTest::newRow("diagonal-joins") << QStringLiteral("AV");
        QTest::newRow("crossing-strokes") << QStringLiteral("MW");
        QTest::newRow("genuine-counters") << QStringLiteral("B8O");
        QTest::newRow("combining-mark") << QString::fromUtf8("e\u0301");
        QTest::newRow("ligature") << QStringLiteral("ffi");
        QTest::newRow("explicit-lf") << QStringLiteral("AV\nMW");
        QTest::newRow("explicit-crlf") << QStringLiteral("AV\r\nMW");
        QTest::newRow("explicit-cr") << QStringLiteral("AV\rMW");
        QTest::newRow("blank-line") << QStringLiteral("AV\n\nMW");
    }
    void shaderTextMatchesNormalFont() {
        QFETCH(QString,message);
        static const int fontId=QFontDatabase::addApplicationFont(
            QStringLiteral(":/qt/qml/Dsqt/Waffles/data/fonts/Roboto/Roboto-VariableFont_wdth,wght.ttf"));
        QVERIFY(fontId>=0);
        const auto families=QFontDatabase::applicationFontFamilies(fontId);QVERIFY(!families.isEmpty());
        QFont font(families.first());font.setPixelSize(180);font.setWeight(QFont::Bold);
        font.setHintingPreference(QFont::PreferNoHinting);
        window.setColor(Qt::black);
        createView("DsShaderParticleField","({particleCount:100,brightness:0,formationSeconds:0.05})");
        auto *field=qobject_cast<DsShaderParticleField *>(view.get());QVERIFY(field);
        field->setFont(font);field->setText(message);field->form();
        QTRY_COMPARE_WITH_TIMEOUT(field->phase(),DsShaderParticleField::Formed,500);
        field->setRunning(false);QTest::qWait(50);
        const auto actual=window.grabWindow().convertToFormat(QImage::Format_RGB32);QVERIFY(!actual.isNull());
        QImage reference(actual.size(),QImage::Format_RGB32);reference.fill(Qt::black);
        QString layoutText=message;
        layoutText.replace(QStringLiteral("\r\n"),QStringLiteral("\n"));
        layoutText.replace(QChar('\r'),QChar('\n'));
        layoutText.replace(QChar('\n'),QChar::LineSeparator);
        if(message.contains(QChar('\n')) || message.contains(QChar('\r'))) {
            int low=4,high=font.pixelSize();
            while(low<high) {
                const int mid=(low+high+1)/2;QFont candidate=font;candidate.setPixelSize(mid);
                QTextLayout probe(layoutText,candidate);QTextOption wrap;
                wrap.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);probe.setTextOption(wrap);
                probe.beginLayout();qreal h=0;
                while(true){auto line=probe.createLine();if(!line.isValid())break;
                    line.setLineWidth(field->width()*.86);h+=line.height();}
                probe.endLayout();if(h<=field->height()*.72)low=mid;else high=mid-1;
            }
            font.setPixelSize(low);
        }
        QTextLayout layout(layoutText,font);
        QTextOption option;option.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
        option.setAlignment(Qt::AlignHCenter);layout.setTextOption(option);
        const qreal maxWidth=field->width()*.86;
        layout.beginLayout();qreal height=0;
        while(true) {
            auto line=layout.createLine();if(!line.isValid())break;
            line.setLineWidth(maxWidth);line.setPosition({0,height});height+=line.height();
        }
        layout.endLayout();
        QVERIFY(height<=field->height()*.72);
        QPainter painter(&reference);painter.setRenderHint(QPainter::TextAntialiasing);
        painter.scale(qreal(actual.width())/window.width(),qreal(actual.height())/window.height());
        painter.setPen(Qt::white);layout.draw(&painter,{(field->width()-maxWidth)/2,(field->height()-height)/2});painter.end();
        int interior=0,missing=0,extra=0;
        // Ignore antialiasing/hinting edges. Interior stroke gaps and filled counters remain errors.
        for(int y=3;y<actual.height()-3;++y)for(int x=3;x<actual.width()-3;++x) {
            const int expected=qRed(reference.pixel(x,y));
            bool solid=expected>245,clear=expected<10;
            if(!solid&&!clear)continue;
            for(int dy=-3;dy<=3&&(solid||clear);++dy)for(int dx=-3;dx<=3;++dx) {
                const int neighbour=qRed(reference.pixel(x+dx,y+dy));
                solid&=neighbour>245;clear&=neighbour<10;
            }
            if(solid){++interior;if(qRed(actual.pixel(x,y))<128)++missing;}
            if(clear&&qRed(actual.pixel(x,y))>128)++extra;
        }
        const QString folder=qEnvironmentVariable("DSQT_TEXT_FILL_DIR");
        if(!folder.isEmpty()) {
            QVERIFY(QDir().mkpath(folder));const QString tag=QString::fromLatin1(QTest::currentDataTag());
            QVERIFY(actual.save(folder+"/"+tag+"-actual.png"));QVERIFY(reference.save(folder+"/"+tag+"-reference.png"));
            QFile metrics(folder+"/"+tag+"-metrics.json");QVERIFY(metrics.open(QIODevice::WriteOnly));
            metrics.write(QJsonDocument(QJsonObject{{"interiorPixels",interior},{"missingStrokePixels",missing},
                {"extraFilledPixels",extra},{"backend",int(window.rendererInterface()->graphicsApi())}}).toJson());
        }
        qInfo()<<"Font overlap comparison"<<message<<"interior"<<interior<<"missing"<<missing<<"extra"<<extra;
        QVERIFY(interior>500);
        QVERIFY2(missing<=std::max(8,interior/200),qPrintable(QString("%1 stroke interior pixels missing (of %2)").arg(missing).arg(interior)));
        QVERIFY2(extra<=std::max(8,interior/200),qPrintable(QString("%1 unexpected filled pixels, including counter interiors").arg(extra)));
    }


    void shaderTextFormationAndPause() {
        createView("DsShaderParticleField",
            "({text:'ABCDEFGHIJKLMNOPQRSTUVWXYZ',particleCount:500,formationSeconds:0.8,dissolveSeconds:0.3})");
        QVERIFY(view);
        auto *field=qobject_cast<DsShaderParticleField *>(view.get());QVERIFY(field);
        field->form();
        QTest::qWait(250);
        const auto progress=field->glyphCompletion();QVERIFY(!progress.isEmpty());
        QVERIFY(progress.size()>1);
        QVERIFY(std::any_of(progress.begin(),progress.end(),[](const QVariant &v){return v.toReal()>0 && v.toReal()<1;}));
        bool outOfOrder=false;
        for(int i=1;i<progress.size();++i)outOfOrder|=progress[i].toReal()>progress[i-1].toReal()+.01;
        QVERIFY2(outOfOrder,"Glyph timing must be randomized rather than reading order");
        field->setRunning(false);
        const auto frozen=field->glyphCompletion();const auto alpha=field->glyphOpacity();
        QTest::qWait(120);QCOMPARE(field->glyphCompletion(),frozen);QCOMPARE(field->glyphOpacity(),alpha);
        view->setSize({900,300});QCOMPARE(field->glyphCompletion(),frozen);
        field->setRunning(true);
        QTRY_COMPARE_WITH_TIMEOUT(field->phase(),DsShaderParticleField::Formed,1300);
        for(const auto &value:field->glyphCompletion())QCOMPARE(value.toReal(),1.0);
        for(const auto &value:field->glyphOpacity())QCOMPARE(value.toReal(),1.0);
        QCOMPARE(field->dissolve(),0.3);
        QTRY_COMPARE_WITH_TIMEOUT(field->phase(),DsShaderParticleField::Flow,600);
        for(const auto &value:field->glyphOpacity())QCOMPARE(value.toReal(),0.0);
    }
    void shaderTextSolidStartsAtSeventyFivePercent() {
        window.setColor(Qt::black);
        createView("DsShaderParticleField","({text:'SMOOTH',particleCount:500,formationSeconds:2})");
        auto *field=qobject_cast<DsShaderParticleField *>(view.get());QVERIFY(field);
        field->form();
        QElapsedTimer deadline;deadline.start();
        while(field->glyphCompletion().value(0).toReal()<.60 && deadline.elapsed()<3000)QTest::qWait(10);
        field->setRunning(false);
        const auto before=field->glyphCompletion().value(0).toReal();
        QVERIFY2(before>=.60 && before<.75,"Capture a partially formed letter before its solid fade starts");
        QVERIFY(field->glyphCompletion().size()>1);
        QCOMPARE(field->glyphOpacity().value(0).toReal(),0.0);
        field->setRunning(true);
        while(field->glyphCompletion().value(0).toReal()<.83 && deadline.elapsed()<4000)QTest::qWait(10);
        field->setRunning(false);
        const auto during=field->glyphOpacity().value(0).toReal();
        QVERIFY(during>0 && during<1);

        field->setRunning(true);
        QTRY_COMPARE_WITH_TIMEOUT(field->phase(),DsShaderParticleField::Formed,1500);
        QCOMPARE(field->glyphOpacity().value(0).toReal(),1.0);
        if(window.rendererInterface()->graphicsApi()==QSGRendererInterface::Software) {
            QTest::qWait(50);const auto image=window.grabWindow();QVERIFY(!image.isNull());
            int solid=0;
            for(int y=0;y<image.height();++y)for(int x=0;x<image.width();++x)
                if(image.pixelColor(x,y).red()>240)++solid;
            QVERIFY2(solid>500,"The software fallback must retain visible solid text");
        }
        field->dissolve();QTest::qWait(70);
        const auto releasing=field->glyphCompletion();
        field->setRunning(false);QTest::qWait(100);QCOMPARE(field->glyphCompletion(),releasing);
    }
    void shaderTextSolidFillSettings() {
        createView("DsShaderParticleField","({text:'A',particleCount:1000,formationSeconds:2,dissolveSeconds:0.25})");
        auto *field=qobject_cast<DsShaderParticleField *>(view.get());QVERIFY(field);
        QVERIFY(field->solidFillEnabled());QCOMPARE(field->solidFillStart(),.75);QCOMPARE(field->solidFillEnd(),1.);
        field->setSolidFillStart(0);field->setSolidFillEnd(0);
        for(const auto &a:field->glyphOpacity())QCOMPARE(a.toReal(),0.); // Flow is never filled.
        field->form();
        QTRY_VERIFY_WITH_TIMEOUT(field->glyphCompletion().value(0).toReal()>=.4,3500);
        field->setRunning(false);
        const qreal progress=field->glyphCompletion().value(0).toReal();QVERIFY(progress<.8);
        const auto frozen=field->flowState();const int budget=field->textParticleBudget();
        QSignalSpy updates(field,&DsShaderParticleField::frameAdvanced);
        field->setSolidFillStart(.2);field->setSolidFillEnd(.8);
        const double x=std::clamp((progress-.2)/.6,0.,1.);
        QVERIFY(std::abs(field->glyphOpacity().value(0).toReal()-x*x*(3-2*x))<.0001);
        field->setSolidFillStart(.8);field->setSolidFillEnd(.2);
        QVERIFY(std::abs(field->glyphOpacity().value(0).toReal()-x*x*(3-2*x))<.0001);
        field->setSolidFillStart(progress+.05);field->setSolidFillEnd(progress+.05);
        QCOMPARE(field->glyphOpacity().value(0).toReal(),0.);
        field->setSolidFillStart(progress-.05);field->setSolidFillEnd(progress-.05);
        QCOMPARE(field->glyphOpacity().value(0).toReal(),1.);
        field->setSolidFillEnabled(false);QCOMPARE(field->glyphOpacity().value(0).toReal(),0.);
        QVERIFY(updates.count()>0);QTest::qWait(60);
        QCOMPARE(field->flowState(),frozen);QCOMPARE(field->phase(),DsShaderParticleField::Forming);
        QCOMPARE(field->textParticleBudget(),budget);
        field->setSolidFillStart(-2);field->setSolidFillEnd(4);
        QCOMPARE(field->solidFillStart(),0.);QCOMPARE(field->solidFillEnd(),1.);
        field->setSolidFillStart(std::numeric_limits<double>::quiet_NaN());
        field->setSolidFillEnd(std::numeric_limits<double>::infinity());
        QCOMPARE(field->solidFillStart(),0.);QCOMPARE(field->solidFillEnd(),1.);
        field->setRunning(true);QTRY_COMPARE_WITH_TIMEOUT(field->phase(),DsShaderParticleField::Formed,2500);
        QCOMPARE(field->glyphOpacity().value(0).toReal(),0.);
        field->setSolidFillEnabled(true);QCOMPARE(field->glyphOpacity().value(0).toReal(),1.);
        field->dissolve();QTRY_COMPARE_WITH_TIMEOUT(field->phase(),DsShaderParticleField::Flow,1000);
        QCOMPARE(field->glyphOpacity().value(0).toReal(),0.);
    }

    void shaderTextShapingDeadline_data() {
        QTest::addColumn<QString>("message");
        QTest::newRow("short") << QStringLiteral("HELLO");
        QTest::newRow("wrapped") << QStringLiteral("ABCDEFGHIJKLMNOPQRSTUVWXYZ ABCDEFGHIJKLMNOPQRSTUVWXYZ");
        QTest::newRow("shaped") << QString::fromUtf8("office e\u0301 ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¾Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¦ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â¹Ãƒâ€¦Ã¢â‚¬Å“ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â±ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â¹Ãƒâ€¦Ã¢â‚¬Å“ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â­ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â¹Ãƒâ€¦Ã¢â‚¬Å“ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¨ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â¹Ãƒâ€¦Ã¢â‚¬Å“ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â§");
    }
    void shaderTextShapingDeadline() {
        QFETCH(QString,message);
        createView("DsShaderParticleField","({particleCount:500,formationSeconds:0.35})");
        auto *field=qobject_cast<DsShaderParticleField *>(view.get());QVERIFY(field);
        field->setText(message);field->form();
        QTRY_COMPARE_WITH_TIMEOUT(field->phase(),DsShaderParticleField::Formed,900);
        QVERIFY(!field->glyphCompletion().isEmpty());
        for(const auto &p:field->glyphCompletion())QCOMPARE(p.toReal(),1.0);
        field->dissolve();QTest::qWait(25);field->form();
        QCOMPARE(field->phase(),DsShaderParticleField::Forming);
        for(const auto &p:field->glyphOpacity())QCOMPARE(p.toReal(),0.0);
    }
    void particleFlowClockAndSlowMotion() {
        createView("DsShaderParticleField","({particleCount:100})");
        auto *field=qobject_cast<DsShaderParticleField *>(view.get());QVERIFY(field);
        QCOMPARE(field->flowSpeed(),.12);
        const auto start=field->flowState(); QTest::qWait(250); const auto end=field->flowState();
        const double elapsed=end["elapsed"].toDouble()-start["elapsed"].toDouble();
        QVERIFY(elapsed>.1);
        QVERIFY(std::abs((end["motion"].toDouble()-start["motion"].toDouble())/elapsed-.12)<.001);
        field->setRunning(false); const auto frozen=field->flowState();
        QTest::qWait(80);QCOMPARE(field->flowState(),frozen);
        field->restoreFlowState({{"elapsed",17.0},{"motion",2.04}});
        QCOMPARE(field->flowState().value("motion").toDouble(),2.04);
        field->restoreFlowState({{"elapsed",-1.0},{"motion",0.0}});
        QCOMPARE(field->flowState().value("elapsed").toDouble(),17.0);
        field->restoreFlowState({{"elapsed",1.0},{"motion",std::numeric_limits<double>::infinity()}});
        QCOMPARE(field->flowState().value("motion").toDouble(),2.04);
    }

    void particleBorrowingBudgetUsesInkAndSize() {
        const int fontId=QFontDatabase::addApplicationFont(
            QStringLiteral(":/qt/qml/Dsqt/Waffles/data/fonts/Roboto/Roboto-VariableFont_wdth,wght.ttf"));
        QVERIFY(fontId>=0);const auto families=QFontDatabase::applicationFontFamilies(fontId);QVERIFY(!families.isEmpty());
        createView("DsShaderParticleField","({running:false,text:'FLOW',particleCount:400000,particleSize:3.4})");
        auto *field=qobject_cast<DsShaderParticleField *>(view.get());QVERIFY(field);
        QFont font=field->font();font.setFamily(families.first());font.setPixelSize(64);field->setFont(font);
        const int small=field->textParticleBudget();QVERIFY(small>0);
        field->setParticleCount(1000000);QCOMPARE(field->textParticleBudget(),small);
        field->setParticleSize(1.7);const int fine=field->textParticleBudget();
        QVERIFY(fine>=small*3 && fine<=small*4+1);
        field->setParticleSize(3.4);font.setPixelSize(128);field->setFont(font);
        QVERIFY(field->textParticleBudget()>small*3);
        field->setParticleCount(100);QVERIFY(field->textParticleBudget()<=50);
        field->setText("");QCOMPARE(field->textParticleBudget(),0);
    }

    void shaderTextUniformFade() {
        if(window.rendererInterface()->graphicsApi()==QSGRendererInterface::Software)
            QSKIP("Uniform-driven mask fade requires a hardware renderer");
        window.setColor(Qt::black);
        createView("DsShaderParticleField",
            "({text:'O',particleCount:100,brightness:0,formationSeconds:2,solidFillStart:0,solidFillEnd:1})");
        auto *field=qobject_cast<DsShaderParticleField *>(view.get());QVERIFY(field);
        field->setTextColor(QColor(80,160,240,200));field->form();
        QTRY_VERIFY_WITH_TIMEOUT(field->glyphOpacity().value(0).toReal()>.3,3000);
        field->setRunning(false);const qreal fill=field->glyphOpacity().value(0).toReal();
        QVERIFY(fill>.3 && fill<.9);
        auto maxBlue=[&] {
            const auto image=window.grabWindow().convertToFormat(QImage::Format_RGB32);int blue=0;
            for(int y=0;y<image.height();++y)for(int x=0;x<image.width();++x)blue=std::max(blue,qBlue(image.pixel(x,y)));
            return blue;
        };
        QTest::qWait(50);const double expected=240.*(200./255.)*fill;
        QVERIFY2(std::abs(maxBlue()-expected)<3,"Partial glyph alpha must match its colored premultiplied mask");
        view->setOpacity(.5);QTest::qWait(50);
        QVERIFY2(std::abs(maxBlue()-expected*.5)<3,"The shader fade must preserve inherited item opacity");
        field->setSolidFillEnabled(false);QTest::qWait(50);QCOMPARE(maxBlue(),0);
    }

    void particleAsyncPreparationLifecycle() {
        if(window.rendererInterface()->graphicsApi()==QSGRendererInterface::Software)
            QSKIP("Asynchronous recruitment is used by the hardware field");
        window.resize(960,540);
        createView("DsShaderParticleField","({particleCount:400000,particleSize:3.4,formationDelaySeconds:1.5,formationSeconds:0.3})");
        auto *field=qobject_cast<DsShaderParticleField *>(view.get());QVERIFY(field);
        view->setSize({1920,1080});view->setScale(.5);view->setTransformOrigin(QQuickItem::TopLeft);
        QTest::qWait(250);field->setText("FLOW");field->form();
        auto ready=[&] {const auto stats=field->setupStatistics();return !stats["preparing"].toBool()
            && stats["appliedRevision"].toInt()==stats["requestedRevision"].toInt();};
        QTRY_VERIFY_WITH_TIMEOUT(ready(),15000);
        auto stats=field->setupStatistics();QVERIFY(stats["preparationError"].toString().isEmpty());
        QCOMPARE(stats["nativeVertexUploadBytes"].toLongLong(),0);
        QVERIFY(stats["targetUploadBytes"].toLongLong()<6000000);
        QVERIFY(stats["waiting"].toBool());QCOMPARE(field->recruitedParticleCount(),0);
        field->setRunning(false);const auto frozen=field->flowState();
        for(int change=0;change<6;++change) {
            field->setText(QString("NEW %1\nTEXT").arg(change));field->form();
            field->setParticleDensity(1.+change);QTest::qWait(12);
        }
        QTRY_VERIFY_WITH_TIMEOUT(ready(),15000);QCOMPARE(field->text(),QString("NEW 5\nTEXT"));
        QCOMPARE(field->flowState(),frozen);QVERIFY(field->setupStatistics()["waiting"].toBool());
        QCOMPARE(field->dissolve(),0.);QCOMPARE(field->phase(),DsShaderParticleField::Flow);
        QTest::qWait(250);QCOMPARE(field->phase(),DsShaderParticleField::Flow);
        QCOMPARE(field->recruitedParticleCount(),0);
        // Destruction and navigation must not wait for a job or let it publish to the next item.
        field->setFormationDelaySeconds(0);field->setParticleCount(1000000);field->setRunning(true);
        field->form();QTest::qWait(20);view.reset();
        createView("DsShaderParticleField","({text:'NEXT',particleCount:100,formationSeconds:0.1})");
        auto *next=qobject_cast<DsShaderParticleField *>(view.get());QVERIFY(next);next->form();
        QTRY_COMPARE_WITH_TIMEOUT(next->phase(),DsShaderParticleField::Formed,3000);
        QTest::qWait(500);QCOMPARE(next->text(),QString("NEXT"));QCOMPARE(next->particleCount(),100);
    }

    void particleTargetDataLimits() {
        if(window.rendererInterface()->graphicsApi()==QSGRendererInterface::Software)QSKIP("GPU target data");
        createView("DsShaderParticleField","({text:'FLOW',particleCount:400000,particleSize:0.3,particleDensity:16,formationSeconds:0.2})");
        auto *field=qobject_cast<DsShaderParticleField *>(view.get());QVERIFY(field);
        field->form();QTRY_COMPARE_WITH_TIMEOUT(field->phase(),DsShaderParticleField::Formed,15000);
        QTRY_COMPARE_WITH_TIMEOUT(field->recruitedParticleCount(),65536,15000);
        QVERIFY(field->setupStatistics()["preparationError"].toString().isEmpty());
        QVERIFY(field->setupStatistics()["targetUploadBytes"].toLongLong()<6000000);
        field->setRunning(false);const auto still=window.grabWindow();QTest::qWait(50);QCOMPARE(window.grabWindow(),still);
    }

    void particleFormationDelayClock() {
        createView("DsShaderParticleField","({text:'WAIT',particleCount:100,formationDelaySeconds:0.45,formationSeconds:0.2,solidFillStart:0,solidFillEnd:0})");
        auto *field=qobject_cast<DsShaderParticleField *>(view.get());QVERIFY(field);field->form();
        const auto start=field->elapsedSeconds();QTest::qWait(120);
        QVERIFY(field->elapsedSeconds()>start);QVERIFY(field->setupStatistics()["waiting"].toBool());
        QCOMPARE(field->recruitedParticleCount(),0);
        for(const auto &v:field->glyphCompletion())QCOMPARE(v.toReal(),0.);
        for(const auto &v:field->glyphOpacity())QCOMPARE(v.toReal(),0.);
        field->setRunning(false);const auto frozen=field->flowState();QTest::qWait(180);
        QCOMPARE(field->flowState(),frozen);QVERIFY(field->setupStatistics()["waiting"].toBool());
        field->restoreFlowState({{"elapsed",100.},{"motion",12.}});
        QVERIFY(field->setupStatistics()["waiting"].toBool());
        field->setRunning(true);QTRY_VERIFY_WITH_TIMEOUT(!field->setupStatistics()["waiting"].toBool(),1000);
        QTRY_COMPARE_WITH_TIMEOUT(field->phase(),DsShaderParticleField::Formed,700);
        field->setFormationDelaySeconds(-1);QCOMPARE(field->formationDelaySeconds(),0.);
        field->setFormationDelaySeconds(1000);QCOMPARE(field->formationDelaySeconds(),300.);
        field->setFormationDelaySeconds(std::numeric_limits<double>::quiet_NaN());
        field->setFormationDelaySeconds(std::numeric_limits<double>::infinity());QCOMPARE(field->formationDelaySeconds(),300.);
        field->setFormationDelaySeconds(.4);field->form();QTest::qWait(40);
        QCOMPARE(field->dissolve(),0.);QCOMPARE(field->phase(),DsShaderParticleField::Flow);
        QTest::qWait(500);QCOMPARE(field->phase(),DsShaderParticleField::Flow);
    }

    void particleSetupCacheReuse_data() {
        QTest::addColumn<int>("count");QTest::newRow("400000")<<400000;QTest::newRow("1000000")<<1000000;
    }

    void particleSetupCacheReuse() {
        if(window.rendererInterface()->graphicsApi()==QSGRendererInterface::Software)QSKIP("Native setup requires GPU rendering");
        QFETCH(int,count);window.resize(960,540);window.setColor(Qt::black);
        const int fontId=QFontDatabase::addApplicationFont(QStringLiteral(":/qt/qml/Dsqt/Waffles/data/fonts/Roboto/Roboto-VariableFont_wdth,wght.ttf"));
        QVERIFY(fontId>=0);QFont font(QFontDatabase::applicationFontFamilies(fontId).first());font.setPixelSize(240);font.setWeight(QFont::Bold);
        QJsonArray results;QImage coldImage;
        for(int pass=0;pass<2;++pass) {
            createView("DsShaderParticleField","({running:false,particleSize:3.4})");
            auto *field=qobject_cast<DsShaderParticleField *>(view.get());QVERIFY(field);
            view->setSize({1920,1080});view->setTransformOrigin(QQuickItem::TopLeft);view->setScale(.5);
            field->setParticleCount(count);field->setFont(font);if(pass==0)field->clearSetupCaches();
            QSignalSpy frames(&window,&QQuickWindow::frameSwapped);QElapsedTimer elapsed;elapsed.start();
            field->setText("FLOW CACHE");field->form();
            QTRY_VERIFY_WITH_TIMEOUT(frames.count()>0,15000);
            QTRY_VERIFY_WITH_TIMEOUT(!field->setupStatistics()["preparing"].toBool()
                && field->setupStatistics()["appliedRevision"]==field->setupStatistics()["requestedRevision"],15000);
            QTRY_COMPARE_WITH_TIMEOUT(field->recruitedParticleCount(),field->textParticleBudget(),15000);
            const auto stats=field->setupStatistics();
            results.append(QJsonObject{{"kind",pass?"warm":"cold"},{"entryMs",double(elapsed.elapsed())},{"stages",QJsonObject::fromVariantMap(stats)}});
            qInfo()<<"Setup cache"<<count<<(pass?"warm":"cold")<<stats;
            QCOMPARE(stats["seedCacheHit"].toBool(),pass==1);
            QCOMPARE(stats["layoutMisses"].toInt(),pass?0:1);
            if(pass==1){QVERIFY(stats["destinationHits"].toInt()>0);QCOMPARE(stats["destinationMisses"].toInt(),0);}
            else {QCOMPARE(stats["generatedSeeds"].toInt(),count);QVERIFY(stats["destinationMisses"].toInt()>0);}
            QVERIFY(stats["seedBytes"].toULongLong()<=16000000ULL);
            QVERIFY(stats["layoutBytes"].toULongLong()<=64*1024*1024ULL);
            QVERIFY(stats["destinationBytes"].toULongLong()<=16*1024*1024ULL);
            const auto image=window.grabWindow();if(!pass)coldImage=image;else QCOMPARE(image,coldImage);
            if(pass) {
                field->restoreFlowState({{"elapsed",50.},{"motion",6.}});frames.clear();elapsed.restart();field->form();
                QTRY_VERIFY_WITH_TIMEOUT(frames.count()>0,15000);
            QTRY_VERIFY_WITH_TIMEOUT(!field->setupStatistics()["preparing"].toBool()
                && field->setupStatistics()["appliedRevision"]==field->setupStatistics()["requestedRevision"],15000);
                const auto replay=field->setupStatistics();QVERIFY(replay["geometryReused"].toBool());
                QVERIFY(replay["seedCacheHit"].toBool());QCOMPARE(replay["generatedSeeds"].toInt(),0);
                QCOMPARE(replay["pickupMotion"].toReal(),6.);QCOMPARE(replay["destinationMisses"].toInt(),0);
                results.append(QJsonObject{{"kind","replay"},{"entryMs",double(elapsed.elapsed())},{"stages",QJsonObject::fromVariantMap(replay)}});
                const int misses=replay["layoutMisses"].toInt();field->setParticleDensity(2);frames.clear();window.requestUpdate();
                QTRY_VERIFY_WITH_TIMEOUT(frames.count()>0,15000);
            QTRY_VERIFY_WITH_TIMEOUT(!field->setupStatistics()["preparing"].toBool()
                && field->setupStatistics()["appliedRevision"]==field->setupStatistics()["requestedRevision"],15000);
                auto changed=field->setupStatistics();QCOMPARE(changed["layoutMisses"].toInt(),misses);
                QVERIFY(changed["destinationMisses"].toInt()>0);QVERIFY(changed["geometryReused"].toBool());
                font.setPixelSize(220);field->setFont(font);frames.clear();window.requestUpdate();
                QTRY_VERIFY_WITH_TIMEOUT(frames.count()>0,15000);
            QTRY_VERIFY_WITH_TIMEOUT(!field->setupStatistics()["preparing"].toBool()
                && field->setupStatistics()["appliedRevision"]==field->setupStatistics()["requestedRevision"],15000);
                changed=field->setupStatistics();QCOMPARE(changed["layoutMisses"].toInt(),misses+1);
                QVERIFY(changed["destinationMisses"].toInt()>0);
            }
        }
        const QString dir=qEnvironmentVariable("DSQT_FLOW_VISUAL_DIR");QVERIFY(QDir().mkpath(dir));
        QFile file(dir+QString("/setup-cache-%1.json").arg(count));QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(QJsonDocument(QJsonObject{{"count",count},{"passes",results}}).toJson());
    }

    void particleGlyphCacheInvalidation() {
        createView("DsShaderParticleField","({running:false,particleCount:100})");
        auto *field=qobject_cast<DsShaderParticleField *>(view.get());QVERIFY(field);field->clearSetupCaches();
        QFont font=field->font();font.setPixelSize(32);field->setFont(font);field->setText("CACHE ENTRY");field->form();
        const int first=field->setupStatistics()["layoutMisses"].toInt();QCOMPARE(first,1);
        field->form();QCOMPARE(field->setupStatistics()["layoutMisses"].toInt(),first);
        view->setSize({700,500});QCOMPARE(field->setupStatistics()["layoutMisses"].toInt(),first+1);
        field->setTextColor(Qt::yellow);QCOMPARE(field->setupStatistics()["layoutMisses"].toInt(),first+2);
        const int before=field->setupStatistics()["layoutMisses"].toInt();
        QVERIFY(QMetaObject::invokeMethod(qGuiApp,"fontDatabaseChanged",Qt::DirectConnection));
        QVERIFY(field->setupStatistics()["layoutMisses"].toInt()>before);
        for(int i=0;i<40;++i)field->setText(QString("CACHE ENTRY %1").arg(i));
        QVERIFY(field->setupStatistics()["layoutEntries"].toUInt()<=32);
        const int end=field->setupStatistics()["layoutMisses"].toInt();field->setText("CACHE ENTRY 0");
        QCOMPARE(field->setupStatistics()["layoutMisses"].toInt(),end+1);
    }

    void particleTextSharesBackgroundDefaults() {
        createView("DsParticleBackground","({})");QVERIFY(view);
        QVariantMap settings;
        for(const char *name:{"backgroundColor","colors","particleCount","particleSize","flowSpeed","brightness","colorTransitionSeconds","depthStrength","swarmScale"})settings[name]=view->property(name);
        createView("DsParticleTextTemplate","({active:false})");QVERIFY(view);
        for(auto it=settings.cbegin();it!=settings.cend();++it)QCOMPARE(view->property(it.key().toUtf8()),it.value());
        QVERIFY(qobject_cast<DsShaderParticleField *>(visualChild(view.get(),"particleTextField")));
        QVERIFY(evaluate("view.layer.enabled && view.layer.smooth").toBool());
    }
    void shaderTextHardwareMorph() {
        const QString dir=qEnvironmentVariable("DSQT_PARTICLE_TEXT_DIR");
        if(dir.isEmpty()||window.rendererInterface()->graphicsApi()==QSGRendererInterface::Software)
            QSKIP("GPU particle-text visual comparison is run separately");
        QVERIFY(QDir().mkpath(dir));window.resize(1280,720);window.setColor(Qt::black);
        createView("DsParticleBackground","({particleCount:400000,particleSize:3.4,depthStrength:1.35,colors:['white']})");QVERIFY(view);
        view->setSize({3840,2160});view->setTransformOrigin(QQuickItem::TopLeft);view->setScale(1.0/3);
        auto *background=qobject_cast<DsShaderParticleField *>(visualChild(view.get(),"shaderParticleField"));QVERIFY(background);
        background->setRunning(false);QTest::qWait(100);
        const auto initial=window.grabWindow();QVERIFY(!initial.isNull());QVERIFY(initial.save(dir+"/background.png"));
        createView("DsParticleTextTemplate",
            "({active:false,slide:{record:{particle_text:'PARTICLE TEXT'}},particleCount:400000,particleSize:3.4,"
            "depthStrength:1.35,colors:['white'],formationSeconds:4})");QVERIFY(view);
        view->setSize({3840,2160});view->setTransformOrigin(QQuickItem::TopLeft);view->setScale(1.0/3);
        auto *field=qobject_cast<DsShaderParticleField *>(visualChild(view.get(),"particleTextField"));QVERIFY(field);
        QTest::qWait(100);const auto flow=window.grabWindow();QVERIFY(flow.save(dir+"/text-flow.png"));
        QCOMPARE(flow,initial);
        view->setProperty("active",true);
        QJsonArray frames;
        for(int i=0;i<4;++i) {
            QTest::qWait(850);
            const auto image=window.grabWindow();QVERIFY(!image.isNull());
            QVERIFY(image.save(dir+QString("/text-forming-%1.png").arg(i+1)));
            frames.append(QJsonObject{{"sample",i+1},{"progress",QJsonArray::fromVariantList(field->glyphCompletion())},
                                     {"solidOpacity",QJsonArray::fromVariantList(field->glyphOpacity())}});
        }
        QTRY_COMPARE_WITH_TIMEOUT(field->phase(),DsShaderParticleField::Formed,1800);
        const auto formed=window.grabWindow();QVERIFY(formed.save(dir+"/text-formed.png"));
        QVERIFY(formed!=flow);
        field->setRunning(false);QTest::qWait(60);const auto still=window.grabWindow();
        QTest::qWait(100);QCOMPARE(window.grabWindow(),still);
        field->setRunning(true);evaluate("view.beginExit()");QTest::qWait(400);
        QVERIFY(window.grabWindow().save(dir+"/text-dissolving.png"));
        QTRY_COMPARE_WITH_TIMEOUT(field->phase(),DsShaderParticleField::Flow,1800);
        field->setParticleCount(1000000);QCOMPARE(field->particleCount(),1000000);
        QTest::qWait(150);QVERIFY(window.grabWindow().save(dir+"/text-million-particles.png"));
        QFile output(dir+"/morph-metrics.json");QVERIFY(output.open(QIODevice::WriteOnly));
        output.write(QJsonDocument(QJsonObject{{"matchingInitialPixels",flow==initial},{"samples",frames},
            {"physicalWidth",flow.width()},{"physicalHeight",flow.height()},
            {"backend",int(window.rendererInterface()->graphicsApi())}}).toJson());
        window.resize(640,480);
    }


    void particleFormationDeadline_data() {
        QTest::addColumn<QString>("message");
        QTest::newRow("short") << QStringLiteral("HELLO");
        QTest::newRow("long-wrapped") << QStringLiteral("ABCDEFGHIJKLMNOPQRSTUVWXYZ ABCDEFGHIJKLMNOPQRSTUVWXYZ");
        QTest::newRow("shaping") << QString::fromUtf8("office e\u0301 مرحبا");
    }
    void particleFormationDeadline() {
        QFETCH(QString,message);
        createView("DsFluidParticleField","({particleCount:500,formationSeconds:0.6,dissolveSeconds:0.2})");
        QVERIFY(view);
        view->setProperty("text",message);
        QVERIFY(QMetaObject::invokeMethod(view.get(),"form"));
        QElapsedTimer clock;clock.start();
        QTRY_VERIFY(!view->property("glyphCompletion").toList().isEmpty());
        QTest::qWait(240);
        const auto intermediate=view->property("glyphCompletion").toList();
        bool unfinished=false;
        for(const auto &value:intermediate)unfinished|=value.toReal()<1;
        QVERIFY(unfinished);
        QTRY_COMPARE_WITH_TIMEOUT(view->property("phase").toInt(),2,900);
        QVERIFY2(clock.elapsed()<1000,"Formation exceeded the same fixed deadline budget");
        for(const auto &value:view->property("glyphCompletion").toList())QCOMPARE(value.toReal(),1.0);
        QVERIFY(view->property("simulationHealthy").toBool());
    }
    void particleOrderIsRandomAndPausePreservesProgress() {
        createView("DsFluidParticleField","({particleCount:500,text:'ABCDEFGHIJKLMNOPQRSTUVWXYZ',formationSeconds:0.8})");
        QVERIFY(view);
        QVERIFY(QMetaObject::invokeMethod(view.get(),"form"));
        QTest::qWait(350);
        const auto first=view->property("glyphCompletion").toList();
        bool outOfOrder=false;
        for(int i=1;i<first.size();++i)outOfOrder|=first[i].toReal()>first[i-1].toReal()+0.02;
        QVERIFY2(outOfOrder,"Letters must not always arrive in reading order");
        view->setProperty("running",false);
        const auto frozen=view->property("glyphCompletion").toList();
        const auto elapsed=view->property("elapsedSeconds").toReal();
        QTest::qWait(160);
        QCOMPARE(view->property("glyphCompletion").toList(),frozen);
        QCOMPARE(view->property("elapsedSeconds").toReal(),elapsed);
        view->setSize({900,300});
        QCOMPARE(view->property("glyphCompletion").toList(),frozen);
        view->setProperty("running",true);
        QVERIFY(QMetaObject::invokeMethod(view.get(),"form"));
        QTest::qWait(350);
        QVERIFY(view->property("glyphCompletion").toList()!=first);
        view->setProperty("colors",QStringList{"#ff4000","#00aaff","invalid"});
        QCOMPARE(view->property("colors").toStringList(),(QStringList{"#ff4000","#00aaff"}));
        view->setProperty("colors",QStringList{});
        QCOMPARE(view->property("colors").toStringList(),QStringList{"#ffffff"});
        QVERIFY(view->property("simulationHealthy").toBool());
    }
    void particleTemplateIsOpaqueAndDissolvesBeforeEnd() {
        createView("DsParticleTextTemplate",
            "({slide:{record:{particle_text:'OPAQUE'}},particleCount:500,formationSeconds:0.2,"
            "dissolveSeconds:0.2,dissolveLeadSeconds:0.2,backgroundColor:'#22000000'})");
        QVERIFY(view);
        auto background=visualChild(view.get(),"particleTextBackground");QVERIFY(background);
        QCOMPARE(background->property("color").value<QColor>().alpha(),255);
        QTRY_VERIFY(view->property("formed").toBool());
        view->setProperty("paused",true);
        view->setProperty("remainingSeconds",0.1);
        auto field=visualChild(view.get(),"particleTextField");QVERIFY(field);
        QCOMPARE(field->property("phase").toInt(),2);
        view->setProperty("paused",false);
        view->setProperty("remainingSeconds",0.09);
        QTRY_COMPARE(field->property("phase").toInt(),3);
        QTRY_COMPARE(field->property("phase").toInt(),0);
    }
    void particleNavigationKeepsOutgoingAndShowsIncomingImmediately() {
        createParticlePlaylistScene();QVERIFY(view);
        QTRY_VERIFY(evaluate("view._front.templateItem.formed").toBool());
        QPointer<QObject> outgoing=evaluate("view._front.templateItem").toQObject();
        QVERIFY(outgoing);
        evaluate("view.next()");
        QCOMPARE(view->property("index").toInt(),1);
        QVERIFY(evaluate("view._back.templateItem.objectName === 'incomingPlainSlide' && view._back.opacity === 1").toBool());
        QVERIFY(outgoing);
        QVERIFY(view->property("_transitioning").toBool());
        QTRY_VERIFY_WITH_TIMEOUT(!outgoing,900);
        QVERIFY(!view->property("_transitioning").toBool());
        evaluate("view.next(); view.prev(); view.next()");
        QTRY_VERIFY_WITH_TIMEOUT(!view->property("_transitioning").toBool(),1000);
        QCOMPARE(evaluate("view.currentSlide.uid").toString(),"third");
    }
    void particleEarlyNavigationAndScheduledDissolve() {
        createParticlePlaylistScene();QVERIFY(view);
        QTest::qWait(50);
        evaluate("view.next()");
        QVERIFY(view->property("_transitioning").toBool());
        QTRY_VERIFY_WITH_TIMEOUT(!view->property("_transitioning").toBool(),900);
        createParticlePlaylistScene(true);QVERIFY(view);
        QTRY_VERIFY_WITH_TIMEOUT(evaluate("view._front.templateItem.remainingSeconds >= 0").toBool(),300);
        QTRY_VERIFY_WITH_TIMEOUT(evaluate(
            "view._front.templateItem.children.some(c => c.objectName === 'particleTextField' && c.phase === 3)"
        ).toBool(),950);
        QTRY_COMPARE_WITH_TIMEOUT(view->property("index").toInt(),1,800);
    }


    void particleShortHoldReservesFormation() {
        createParticlePlaylistScene(true);QVERIFY(view);
        auto *field=qobject_cast<DsShaderParticleField *>(visualChild(view.get(),"particleTextField"));
        QVERIFY(field);
        auto releasedComplete=std::make_shared<bool>(false);
        connect(field,&DsShaderParticleField::phaseChanged,field,[field,releasedComplete]{
            if(field->phase()!=DsShaderParticleField::Dissolving)return;
            const auto values=field->glyphCompletion();
            *releasedComplete=!values.isEmpty() && std::all_of(values.begin(),values.end(),
                [](const QVariant &value){return value.toReal()==1;});
        });
        evaluate("view._front.templateItem.formationSeconds=1.4; view._front.templateItem.dissolveLeadSeconds=0.4");
        QTest::qWait(1150);
        QCOMPARE(view->property("index").toInt(),0);
        QTRY_COMPARE_WITH_TIMEOUT(view->property("index").toInt(),1,1200);
        QVERIFY2(*releasedComplete,"Scheduled release must wait for every letter to finish");
    }

    void particleHardwareRendering() {
        const QString dir=qEnvironmentVariable("DSQT_PARTICLE_VISUAL_DIR");
        if(dir.isEmpty()||window.rendererInterface()->graphicsApi()==QSGRendererInterface::Software)
            QSKIP("Hardware visual capture is run separately with DSQT_PARTICLE_VISUAL_DIR");
        QDir().mkpath(dir);
        window.resize(1280,720);
        createView("DsParticleBackground","({particleCount:450000})");QVERIFY(view);
        view->setSize({3840,2160});view->setTransformOrigin(QQuickItem::TopLeft);view->setScale(1.0/3);
        auto *field=qobject_cast<DsShaderParticleField *>(visualChild(view.get(),"shaderParticleField"));QVERIFY(field);
        QSignalSpy frames(&window,&QQuickWindow::frameSwapped);
        QElapsedTimer clock;clock.start();
        QTest::qWait(8000);
        const double elapsed=clock.elapsed()/1000.0;
        const int swaps=frames.count();
        const auto background=window.grabWindow();QVERIFY(!background.isNull());
        QVERIFY(background.save(dir+"/background-white.png"));
        auto difference = [](const QImage &a, const QImage &b) {
            qint64 sum = 0;
            if (a.size() != b.size()) return qint64(-1);
            for (int y=0;y<a.height();++y) for (int x=0;x<a.width();++x) {
                const auto ca=a.pixelColor(x,y), cb=b.pixelColor(x,y);
                sum+=qAbs(ca.red()-cb.red())+qAbs(ca.green()-cb.green())+qAbs(ca.blue()-cb.blue());
            }
            return sum;
        };
        int visiblePixels=0;
        for(int y=0;y<background.height();++y)for(int x=0;x<background.width();++x)
            if(background.pixelColor(x,y).red()>10)++visiblePixels;
        QVERIFY2(visiblePixels>5000,"Shader must render a visible particle cloud");
        QTest::qWait(350);
        const auto moved=window.grabWindow();
        QVERIFY2(difference(background,moved)>20000,"Particle positions must change over time");
        field->setFlowSpeed(0);
        QTest::qWait(100); const auto whiteStill=window.grabWindow();
        QTest::qWait(150); QCOMPARE(difference(whiteStill,window.grabWindow()),qint64(0));
        view->setProperty("colors",QStringList{"#ff3030","#30ff30","#3030ff"});
        view->setProperty("colorTransitionSeconds",.7);
        QTest::qWait(100); const auto palette=window.grabWindow();
        QVERIFY(palette.save(dir+"/background-palette.png"));
        QTest::qWait(350); const auto transitioned=window.grabWindow();
        QVERIFY(transitioned.save(dir+"/background-palette-transition.png"));
        QVERIFY2(difference(palette,transitioned)>20000,"Colour transitions must continue with motion speed zero");
        field->setRunning(false);
        QTest::qWait(100); const auto paused=window.grabWindow();
        QTest::qWait(150); QCOMPARE(difference(paused,window.grabWindow()),qint64(0));
        view->setProperty("depthStrength",0);
        QTest::qWait(100); const auto flat=window.grabWindow();
        QVERIFY(flat.save(dir+"/background-orthographic.png"));
        QVERIFY2(difference(paused,flat)>20000,"Depth control must change the rendered projection");
        view->setProperty("depthStrength",1.35);
        view->setProperty("swarmScale",.4);
        QTest::qWait(100); const auto compact=window.grabWindow();
        QVERIFY(compact.save(dir+"/background-compact.png"));
        QVERIFY2(difference(paused,compact)>20000,"Current scale must change rendered flow structures");
        view->setProperty("swarmScale",1.15);
        view->setSize({2160,3840}); view->setScale(.1875);
        QTest::qWait(100); QVERIFY(window.grabWindow().save(dir+"/background-portrait.png"));
        field->setParticleCount(1000000);
        QCOMPARE(field->particleCount(),1000000);
        QTest::qWait(100); QVERIFY(window.grabWindow().save(dir+"/background-max-count.png"));
        createView("DsParticleTextTemplate",
            "({slide:{record:{particle_text:'Welcome to Downstream'}},particleCount:36000,"
            "formationSeconds:2,dissolveSeconds:1.5})");QVERIFY(view);
        view->setSize({3840,2160});view->setTransformOrigin(QQuickItem::TopLeft);view->setScale(1.0/3);
        QTest::qWait(600);
        QVERIFY(window.grabWindow().save(dir+"/text-forming.png"));
        QTRY_VERIFY_WITH_TIMEOUT(view->property("formed").toBool(),2800);
        const auto formed=window.grabWindow();QVERIFY(formed.save(dir+"/text-formed.png"));
        int filled=0;
        for(int y=0;y<formed.height();++y)for(int x=0;x<formed.width();++x){
            const auto c=formed.pixelColor(x,y);
            if(c.red()>245&&c.green()>245&&c.blue()>245)++filled;
        }
        QVERIFY2(filled>10000 && filled<formed.width()*formed.height()/2,
            "Completed glyphs must have bright interiors on a dark background");
        QVERIFY(formed.pixelColor(0,0).lightness()<20);
        evaluate("view.beginExit()");
        QTest::qWait(700);
        QVERIFY(window.grabWindow().save(dir+"/text-dissolving.png"));
        QFile metrics(dir+"/hardware-metrics.json");
        QVERIFY(metrics.open(QIODevice::WriteOnly));
        metrics.write(QJsonDocument(QJsonObject{
            {"captureSeconds",elapsed},{"frameSwaps",swaps},{"framesPerSecond",swaps/elapsed},
            {"particleCount",450000},{"designWidth",3840},{"designHeight",2160},
            {"physicalWidth",background.width()},{"physicalHeight",background.height()},{"visibleBackgroundPixels",visiblePixels},{"solidTextPixels",filled},{"backend",int(window.rendererInterface()->graphicsApi())}
        }).toJson());
        window.resize(640,480);
    }



    void particleLayerSampling_data() {
        QTest::addColumn<bool>("smooth");
        QTest::newRow("nearest") << false;
        QTest::newRow("linear") << true;
    }
    void particleLayerSampling() {
        QFETCH(bool,smooth);
        const QString output=qEnvironmentVariable("DSQT_FLASH_DIR");
        if(output.isEmpty() || window.rendererInterface()->graphicsApi()==QSGRendererInterface::Software)
            QSKIP("Sampling diagnostics require hardware rendering and an output directory");
        QVERIFY(QDir().mkpath(output));
        window.resize(1280,720);
        createView("DsParticleBackground",
            "({particleCount:450000,particleSize:2.4,flowSpeed:0,depthStrength:2,colors:['#ffffff']})");
        QVERIFY(view);
        view->setSize({3840,2160}); view->setTransformOrigin(QQuickItem::TopLeft); view->setScale(1.0/3);
        auto *field=qobject_cast<DsShaderParticleField *>(visualChild(view.get(),"shaderParticleField")); QVERIFY(field);
        QTRY_VERIFY(field->elapsedSeconds()>.05);
        field->setRunning(false);
        evaluate(QString("view.layer.smooth = %1").arg(smooth ? "true" : "false"));
        QTest::qWait(100);
        QImage previous;
        QJsonArray samples;
        double maximumChange=0,minimumMean=255,maximumMean=0;
        int identical=0;
        // The frozen image moves by exactly one physical pixel over 40 steps.
        // This isolates sampling discontinuities from flow, colour and exposure changes.
        for(int frame=0;frame<=40;++frame) {
            view->setX(frame/40.0/window.devicePixelRatio());
            QTest::qWait(15);
            const auto image=window.grabWindow().convertToFormat(QImage::Format_RGB32);
            QVERIFY(!image.isNull());
            double total=0,delta=0; int count=0;
            for(int y=8;y<image.height()-8;y+=2) {
                const auto *row=reinterpret_cast<const QRgb *>(image.constScanLine(y));
                const auto *old=previous.isNull() ? nullptr : reinterpret_cast<const QRgb *>(previous.constScanLine(y));
                for(int x=8;x<image.width()-8;x+=2) {
                    total+=qRed(row[x]); ++count;
                    if(old) delta+=std::abs(qRed(row[x])-qRed(old[x]));
                }
            }
            const double mean=total/count,change=delta/count;
            minimumMean=std::min(minimumMean,mean); maximumMean=std::max(maximumMean,mean);
            maximumChange=std::max(maximumChange,change);
            identical+=frame>0 && image==previous;
            samples.append(QJsonObject{{"frame",frame},{"physicalOffset",frame/40.0},
                {"mean",mean},{"meanAbsoluteChangeFromPrevious",change}});
            if(frame==0 || frame==20 || frame==40)
                QVERIFY(image.save(output+QString("/sampling-%1-%2.png").arg(smooth?"linear":"nearest").arg(frame)));
            previous=image;
        }
        QFile metrics(output+QString("/sampling-%1.json").arg(smooth?"linear":"nearest"));
        QVERIFY(metrics.open(QIODevice::WriteOnly));
        metrics.write(QJsonDocument(QJsonObject{{"smooth",smooth},{"frozen",!field->running()},
            {"physicalWidth",previous.width()},{"physicalHeight",previous.height()},
            {"identicalAdjacentFrames",identical},{"maximumAdjacentMeanAbsoluteChange",maximumChange},
            {"minimumMean",minimumMean},{"maximumMean",maximumMean},{"samples",samples}}).toJson());
        qInfo()<<"Frozen-layer sampling"<<(smooth?"linear":"nearest")<<"maximum adjacent change"<<maximumChange
               <<"identical adjacent frames"<<identical;
        if(smooth) {
            QVERIFY2(identical<5,"Linear filtering must preserve gradual subpixel movement");
            QVERIFY2(maximumChange<2.0,"Linear filtering must avoid large whole-field sampling steps");
        } else {
            QVERIFY2(identical>0,"The nearest-filter control must exercise discrete sampling steps");
        }
    }

    void particleFrameStability_data() {
        QTest::addColumn<bool>("isolated");
        QTest::addColumn<bool>("coloured");
        QTest::newRow("layer-on-white") << true << false;
        QTest::newRow("layer-off-white") << false << false;
        QTest::newRow("layer-on-colour") << true << true;
        QTest::newRow("layer-off-colour") << false << true;
    }
    void particleFrameStability() {
        QFETCH(bool,isolated); QFETCH(bool,coloured);
        const QString output=qEnvironmentVariable("DSQT_FLASH_DIR");
        if (output.isEmpty() || window.rendererInterface()->graphicsApi()==QSGRendererInterface::Software)
            QSKIP("Frame stability capture requires a hardware backend and output directory");
        const QString requested=qEnvironmentVariable("QSG_RHI_BACKEND");
        const auto expected=requested=="d3d12" ? QSGRendererInterface::Direct3D12 : QSGRendererInterface::Direct3D11;
        QCOMPARE(window.rendererInterface()->graphicsApi(),expected);
        const bool linearFiltering=qEnvironmentVariableIntValue("DSQT_FLASH_SMOOTH")!=0;
        const QString name=QString::fromLatin1(QTest::currentDataTag());
        const QString dir=output+"/"+name;
        QVERIFY(QDir().mkpath(dir));
        const int seconds=std::clamp(qEnvironmentVariableIntValue("DSQT_FLASH_SECONDS"),10,90);
        const QString captureMode=qEnvironmentVariable("DSQT_FLASH_CAPTURE_MODE","rendered");
        const bool presented=captureMode=="desktop";
        window.setTitle(QString("Particle diagnostic | %1 | %2 | %3 | %4").arg(requested,name,captureMode,
            linearFiltering ? "LINEAR" : "NEAREST"));
        const int interval=presented ? 16 : 100;
        const int sampleCount=seconds*1000/interval;
        window.resize(1280,720);
        if(presented) {
            window.setFlag(Qt::WindowStaysOnTopHint,true);
            window.show();
            const QRect available=window.screen()->availableGeometry().adjusted(24,48,-24,-24);
            const qreal fit=std::min({qreal(1),available.width()/1280.,available.height()/720.});
            window.resize(qRound(1280*fit),qRound(720*fit));
            window.setPosition(available.topLeft());
            window.raise(); window.requestActivate();
        }
        QQmlComponent component(&engine);
        component.setData(R"(
            import QtQuick
            import Dsqt.Core
            import Dsqt.Waffles
            Item {
                id: scene
                width: 3840; height: 2160
                required property bool isolateParticles
                required property bool linearFiltering
                required property var palette
                property alias menu: menu
                DsParticleBackground {
                    anchors.fill: parent
                    particleCount: 450000; particleSize: 2.4; flowSpeed: 0.5
                    depthStrength: 2; colors: scene.palette; colorTransitionSeconds: 8
                    layer.enabled: scene.isolateParticles
                    layer.smooth: scene.linearFiltering
                }
                DsQuickMenu {
                    id: menu
                    x: scene.width/2; y: scene.height/2; closeTimer: 0
                    config: ({fontSize:16})
                    model: [{iconText:"Content"},{iconText:"Whiteboard"},{iconText:"Forward"},
                        {iconText:"Arrange"},{iconText:"Close Assets"},{iconText:"Gather"},
                        {iconText:"Back"},{iconText:"Asset Browsing"},{iconText:"Ambient"}]
                }
                // Outside the particle layer: distinguish its loss from a whole-window loss.
                Rectangle { width: 48; height: 48; color: Qt.rgba(0,1,0,1); z: 100 }
            }
        )",QUrl("qrc:/particle-frame-stability.qml"));
        QVERIFY2(component.isReady(),qPrintable(component.errorString()));
        view.reset(qobject_cast<QQuickItem *>(component.createWithInitialProperties({
            {"isolateParticles",isolated},{"linearFiltering",linearFiltering},
            {"palette",coloured ? QStringList{"#ffffff","#ff0000"} : QStringList{"#ffffff"}}
        })));
        QVERIFY2(view,qPrintable(component.errorString()));
        QQmlEngine::setObjectOwnership(view.get(),QQmlEngine::CppOwnership);
        view->setParentItem(window.contentItem());
        view->setTransformOrigin(QQuickItem::TopLeft); view->setScale(window.width()/3840.);
        engine.globalObject().setProperty("view",engine.newQObject(view.get()));
        auto *field=qobject_cast<DsShaderParticleField *>(visualChild(view.get(),"shaderParticleField"));
        QVERIFY(field); QTRY_VERIFY(field->elapsedSeconds()>.1);
        QTest::qWait(400);
        QTest::mouseMove(&window,QPoint(40,40));
        if(captureMode=="observe") {
            QSignalSpy frames(&window,&QQuickWindow::frameSwapped);
            QElapsedTimer observation; observation.start();
            QTest::qWait(seconds*1000);
            QFile result(dir+"/metrics.json"); QVERIFY(result.open(QIODevice::WriteOnly));
            result.write(QJsonDocument(QJsonObject{{"requestedBackend",requested},
                {"actualBackend",int(window.rendererInterface()->graphicsApi())},
                {"isolated",isolated},{"linearFiltering",linearFiltering},{"coloured",coloured},{"captureMode",captureMode},
                {"seconds",observation.elapsed()/1000.},{"frameSwaps",frames.count()},
                {"particleSeconds",field->elapsedSeconds()},{"noFrameReadbacks",true}}).toJson());
            qInfo()<<"Observation without frame capture completed:"<<requested<<name;
            return;
        }
        QElapsedTimer clock; clock.start();
        qint64 lastFrame=0;
        int swapped=0;
        QList<double> frameIntervals;
        // Queued frame callbacks must not outlive their captured local statistics.
        QObject frameCollector;
        auto connection=connect(&window,&QQuickWindow::frameSwapped,&frameCollector,[&] {
            const qint64 now=clock.nsecsElapsed();
            if(lastFrame) frameIntervals.append((now-lastFrame)/1.e6);
            lastFrame=now; ++swapped;
        });
        QJsonArray samples;
        QImage previous;
        double previousMean=0;
        std::array<double,48> previousTiles{};
        int anomalies=0,blank=0,missingMarker=0,saved=0,pendingAfter=-1,identicalCaptures=0,inactiveSamples=0;
        QSize physical;
        for(int index=0;index<sampleCount;++index) {
            const qint64 target=index*interval;
            if(clock.elapsed()<target) QTest::qWait(int(target-clock.elapsed()));
            else QTest::qWait(1);
            if(index==10000/interval || index==20000/interval) evaluate("view.menu.openMenu(false)");
            if(index==13000/interval) evaluate("view.menu.closeMenu()");
            if(index>=20000/interval) evaluate(QString("view.menu.selection = 1 << %1").arg((index*interval/100)%9));
            if(presented && !window.isActive()) {
                // Never capture another application's foreground pixels.
                ++inactiveSamples;
                samples.append(QJsonObject{{"sample",index},{"wallMs",double(clock.elapsed())},
                    {"captureSkipped",true},{"reason","diagnostic window inactive"}});
                continue;
            }
            const qint64 captureStart=clock.nsecsElapsed();
            // Screen capture observes the presented window without forcing a fresh Qt frame.
            QImage captured;
            if(captureMode=="desktop") {
                // On Windows, window-DC captures can return cached/invalid swapchain pixels.
                // Read only this client's desktop rectangle; never grab the full desktop.
                const QPoint origin=window.mapToGlobal(QPoint(0,0))-window.screen()->geometry().topLeft();
                captured=window.screen()->grabWindow(0,origin.x(),origin.y(),window.width(),window.height()).toImage();
            }
            else captured=window.grabWindow();
            const auto image=captured.convertToFormat(QImage::Format_RGB32);
            QVERIFY(!image.isNull()); physical=image.size();
            const double captureMs=(clock.nsecsElapsed()-captureStart)/1.e6;
            std::array<double,48> tiles{};
            std::array<int,48> tileCounts{};
            double red=0,green=0,blue=0,maximum=0;
            int pixels=0,lit=0,white=0;
            for(int y=32;y<image.height();y+=4) {
                const auto *line=reinterpret_cast<const QRgb *>(image.constScanLine(y));
                for(int x=0;x<image.width();x+=4) {
                    // Exclude the menu's screen area from field brightness statistics.
                    if(std::abs(x-image.width()/2)<image.width()*.085
                        && std::abs(y-image.height()/2)<image.height()*.15) continue;
                    const QRgb c=line[x];
                    const int r=qRed(c),g=qGreen(c),b=qBlue(c),m=std::max({r,g,b});
                    red+=r; green+=g; blue+=b; maximum+=m; ++pixels;
                    lit+=m>10; white+=r>240&&g>240&&b>240;
                    const int tile=(y*6/image.height())*8+x*8/image.width();
                    tiles[tile]+=m; ++tileCounts[tile];
                }
            }
            const double mean=maximum/pixels;
            identicalCaptures+=index>0 && image==previous;
            int rising=0,falling=0,available=0;
            for(int t=0;t<48;++t) if(tileCounts[t]) {
                tiles[t]/=tileCounts[t]; ++available;
                rising+=tiles[t]>previousTiles[t]*1.5+.2;
                falling+=tiles[t]<previousTiles[t]*.65-.2;
            }
            const QColor marker=image.pixelColor(3,3);
            const bool markerLost=marker.green()<200 || marker.red()>50 || marker.blue()>50;
            const bool empty=mean<.015 || lit<5;
            const bool jump=index>0 && std::abs(mean-previousMean)>.75
                && (mean>previousMean*1.8 || mean<previousMean*.55)
                && std::max(rising,falling)>available*2/3;
            const bool suspicious=markerLost || empty || jump;
            blank+=empty; missingMarker+=markerLost; anomalies+=suspicious;
            QJsonArray tileMeans; for(double value:tiles) tileMeans.append(value);
            samples.append(QJsonObject{{"sample",index},{"wallMs",double(clock.elapsed())},
                {"particleSeconds",field->elapsedSeconds()},{"captureMs",captureMs},{"frameSwaps",swapped},
                {"activeWindow",window.isActive()},{"exposedWindow",window.isExposed()},
                {"meanMaxChannel",mean},{"meanRed",red/pixels},{"meanGreen",green/pixels},
                {"meanBlue",blue/pixels},{"litSamples",lit},{"whiteSamples",white},
                {"blank",empty},{"markerLost",markerLost},{"abruptGlobalChange",jump},{"tileMeans",tileMeans}});
            if(pendingAfter>=0) {
                QVERIFY(image.save(dir+QString("/event-%1-after.png").arg(pendingAfter,4,10,QChar('0'))));
                pendingAfter=-1;
            }
            if(suspicious && saved<12) {
                const QString prefix=dir+QString("/event-%1").arg(index,4,10,QChar('0'));
                if(!previous.isNull()) QVERIFY(previous.save(prefix+"-before.png"));
                QVERIFY(image.save(prefix+".png")); pendingAfter=index; ++saved;
            }
            if(index==0 || (index*interval)%8000==0 || index==sampleCount-1)
                QVERIFY(image.save(dir+QString("/sample-%1.png").arg(index,4,10,QChar('0'))));
            if(index%std::max(1,2000/interval)==0) {
                QFile progress(dir+"/progress.json"); QVERIFY(progress.open(QIODevice::WriteOnly));
                progress.write(QJsonDocument(QJsonObject{{"samples",index+1},{"anomalies",anomalies},
                    {"blank",blank},{"markerLost",missingMarker}}).toJson());
            }
            previous=image; previousMean=mean; previousTiles=tiles;
        }
        disconnect(connection);
        const double duration=clock.nsecsElapsed()/1.e9;
        QJsonArray intervals; for(double interval:frameIntervals) intervals.append(interval);
        QFile result(dir+"/metrics.json"); QVERIFY(result.open(QIODevice::WriteOnly));
        result.write(QJsonDocument(QJsonObject{{"requestedBackend",requested},
            {"actualBackend",int(window.rendererInterface()->graphicsApi())},{"isolated",isolated},{"linearFiltering",linearFiltering},
            {"captureMode",captureMode},{"identicalCaptures",identicalCaptures},
            {"inactiveCaptureSkips",inactiveSamples},
            {"dynamicCapture",sampleCount-inactiveSamples-identicalCaptures>10},{"captureIntervalMs",interval},
            {"coloured",coloured},{"particleCount",450000},{"seconds",duration},{"frameSwaps",swapped},
            {"physicalWidth",physical.width()},{"physicalHeight",physical.height()},
            {"anomalies",anomalies},{"blankCaptures",blank},{"markerLossCaptures",missingMarker},
            {"samples",samples},{"frameCallbackIntervalsMs",intervals}}).toJson());
        qInfo().noquote()<<QString("Frame capture %1 / %2: %3 samples, %4 flagged, %5 blank, %6 marker loss")
            .arg(requested,name).arg(samples.size()).arg(anomalies).arg(blank).arg(missingMarker);
        // A completed diagnostic is not an assertion that no presentation flicker exists.
        QCOMPARE(samples.size(),sampleCount);
    }

    void particleBatchBoundaryRendering() {
        if(window.rendererInterface()->graphicsApi()==QSGRendererInterface::Software)
            QSKIP("Batch geometry requires hardware rendering");
        const QString output=qEnvironmentVariable("DSQT_MENU_PERF_DIR");
        if(output.isEmpty()) QSKIP("Boundary captures require an explicit output directory");
        for(int count:{7999,8000,8001,15999,16000,16001,1000000}) {
            createView("DsShaderParticleField",QString("({running:false,particleCount:%1,particleSize:2.4})").arg(count));
            QVERIFY(view); QTest::qWait(150);
            const auto image=window.grabWindow(); QVERIFY(!image.isNull());
            int lit=0;
            for(int y=0;y<image.height();y+=4)
                for(int x=0;x<image.width();x+=4)
                    if(image.pixelColor(x,y).red()>10) ++lit;
            QVERIFY2(lit>50,"Batch boundary must retain a populated particle field");
            QVERIFY(image.save(output+QString("/boundary-%1.png").arg(count)));
        }
    }

    void quickMenuParticlePerformance() {
        const QString output = qEnvironmentVariable("DSQT_MENU_PERF_DIR");
        if (output.isEmpty() || window.rendererInterface()->graphicsApi() == QSGRendererInterface::Software)
            QSKIP("Menu measurements require a hardware backend and an output directory");
        QVERIFY(QDir().mkpath(output));
        window.resize(1280, 720);
        QQmlComponent component(&engine);
        component.setData(menuFixture(R"(
            import QtQuick
            import Dsqt.Core
            import Dsqt.Waffles
            Item {
                id: scene
                width: 3840; height: 2160
                property alias particleCount: background.particleCount
                property alias animated: background.animated
                property bool isolateParticles: false
                property string iconBase
                DsParticleBackground { id: background; anchors.fill: parent; particleSize: 2.4; layer.enabled: scene.isolateParticles }
                DsQuickMenu {
                    id: menu; objectName: "benchmarkMenu"
                    x: scene.width / 2; y: scene.height / 2
                    closeTimer: 0
                    config: ({fontSize:16, iconPath:scene.iconBase})
                    model: [
                        {iconText:"Content",icon:"content.svg"},
                        {iconText:"Whiteboard",icon:"whiteboard.svg"},
                        {iconText:"Forward",icon:"forward.svg"},
                        {iconText:"Arrange",icon:"arrange.svg"},
                        {iconText:"Close Assets",icon:"close_assets.svg"},
                        {iconText:"Gather",icon:"gather.svg"},
                        {iconText:"Back",icon:"back.svg"},
                        {iconText:"Asset Browsing",icon:"asset_browsing.svg"},
                        {iconText:"Ambient",icon:"ambient.svg"}
                    ]
                }
            }
        )"), QUrl("qrc:/quick-menu-performance.qml"));
        QVERIFY2(component.isReady(), qPrintable(component.errorString()));
        view.reset(qobject_cast<QQuickItem *>(component.createWithInitialProperties({
            {"iconBase",QStringLiteral("file:///data/images/waffles/quick_menu/")},
            {"isolateParticles",qEnvironmentVariableIntValue("DSQT_MENU_PERF_LAYER")!=0}})));
        QVERIFY2(view, qPrintable(component.errorString()));
        QQmlEngine::setObjectOwnership(view.get(), QQmlEngine::CppOwnership);
        view->setParentItem(window.contentItem());
        view->setTransformOrigin(QQuickItem::TopLeft);
        view->setScale(1.0 / 3);
        auto menu = visualChild(view.get(), "benchmarkMenu"); QVERIFY(menu);
        auto *particle=visualChild(view.get(),"shaderParticleField"); QVERIFY(particle);
        engine.globalObject().setProperty("perfBackground",engine.newQObject(particle->parentItem()));
        if(qEnvironmentVariableIntValue("DSQT_MENU_PERF_NEAREST")!=0)
            evaluate("perfBackground.layer.smooth = false");
        const bool linearFiltering=evaluate("perfBackground.layer.smooth").toBool();
        engine.globalObject().setProperty("view", engine.newQObject(view.get()));
        engine.globalObject().setProperty("perfMenu", engine.newQObject(menu));
        QTest::mouseMove(&window, QPoint(10, 10));
        const QString revision = qEnvironmentVariable("DSQT_MENU_PERF_REVISION", "unknown");
        const QSize physical = window.grabWindow().size();
        QJsonArray results;
        auto distribution = [](QList<double> values) {
            QJsonObject stats;
            if (values.isEmpty()) return stats;
            std::sort(values.begin(), values.end());
            double total = 0;
            for (double v : values) total += v;
            stats["samples"] = values.size();
            stats["meanMs"] = total / values.size();
            stats["p50Ms"] = values[values.size() / 2];
            stats["p95Ms"] = values[std::min(values.size() - 1, values.size() * 95 / 100)];
            stats["maxMs"] = values.back();
            return stats;
        };
        for (int round = 0; round < 3; ++round) {
            // Alternate density order to reduce warm-up/thermal ordering bias.
            const QList<int> counts = round % 2 ? QList<int>{1000000,450000,0} : QList<int>{0,450000,1000000};
            for (int count : counts) {
                view->setProperty("animated", count > 0);
                view->setProperty("particleCount", std::max(100, count));
                evaluate("perfMenu.closeMenu()");
                QTest::qWait(800);
                if(count>0 && round==0) {
                    // These readbacks run outside the timed FPS phases.
                    const auto before=window.grabWindow();
                    QTest::qWait(150);
                    const auto after=window.grabWindow();
                    QVERIFY(!before.isNull()); QVERIFY(!after.isNull());
                    QVERIFY2(before!=after,"The live field must continue moving at each tested particle count");
                    QVERIFY(before.save(output+QString("/%1-live-%2-before.png").arg(revision).arg(count)));
                    QVERIFY(after.save(output+QString("/%1-live-%2-after.png").arg(revision).arg(count)));
                }
                for (const QString phase : {QStringLiteral("closed"), QStringLiteral("opening"),
                                             QStringLiteral("stationary"), QStringLiteral("highlight")}) {
                    if (phase == "opening") evaluate("perfMenu.openMenu(false)");
                    if (phase == "stationary") {
                        QTRY_VERIFY(menu->property("fullyOpen").toBool());
                        QTest::qWait(300);
                    }
                    QList<double> frameIntervals, heartbeatIntervals;
                    QElapsedTimer elapsed; elapsed.start();
                    qint64 lastFrame = 0, lastHeartbeat = 0;
                    int frames = 0;
                    // A phase-local context removes pending cross-thread deliveries before
                    // captured phase-local statistics are destroyed.
                    QObject frameCollector;
                    auto frameConnection = connect(&window, &QQuickWindow::frameSwapped, &frameCollector, [&] {
                        const qint64 now = elapsed.nsecsElapsed();
                        if (lastFrame) frameIntervals.append((now - lastFrame) / 1.e6);
                        lastFrame = now; ++frames;
                    });
                    QTimer heartbeat; heartbeat.setTimerType(Qt::PreciseTimer); heartbeat.setInterval(5);
                    connect(&heartbeat, &QTimer::timeout, this, [&] {
                        const qint64 now = elapsed.nsecsElapsed();
                        if (lastHeartbeat) heartbeatIntervals.append((now - lastHeartbeat) / 1.e6);
                        lastHeartbeat = now;
                    });
                    heartbeat.start();
                    QTimer interaction;
                    int highlight = 0;
                    if (phase == "highlight") {
                        interaction.setInterval(120);
                        connect(&interaction, &QTimer::timeout, this, [&] {
                            const double angle = (++highlight % 9 * 40.0 + 20.0 - 90.0) * 3.141592653589793 / 180;
                            const QPointF local(menu->width()/2 + std::cos(angle)*177.5,
                                                menu->height()/2 + std::sin(angle)*177.5);
                            QTest::mouseMove(&window, menu->mapToScene(local).toPoint());
                        });
                        interaction.start();
                    }
                    const int duration = phase == "opening" ? 650 : 3000;
                    // Force window frames for the zero-particle control too.
                    QTimer repaint; repaint.setInterval(16);
                    connect(&repaint, &QTimer::timeout, &window, &QQuickWindow::update);
                    repaint.start();
                    QTest::qWait(duration);
                    const double seconds = elapsed.nsecsElapsed() / 1.e9;
                    disconnect(frameConnection);
                    interaction.stop(); heartbeat.stop(); repaint.stop();
                    results.append(QJsonObject{{"round",round},{"particleCount",count},{"phase",phase},
                        {"seconds",seconds},{"frames",frames},{"fps",frames/seconds},
                        {"frameCallbackIntervals",distribution(frameIntervals)},
                        {"guiHeartbeatIntervals",distribution(heartbeatIntervals)}});
                    if (phase == "stationary" && round == 0) {
                        const auto image = window.grabWindow(); QVERIFY(!image.isNull());
                        QVERIFY(image.save(output + QString("/%1-%2-stationary.png").arg(revision).arg(count)));
                    }
                    if (phase == "highlight") QTest::mouseMove(&window, QPoint(10,10));
                }
            }
        }
        QFile metrics(output + "/" + revision + "-metrics.json");
        QVERIFY(metrics.open(QIODevice::WriteOnly));
        metrics.write(QJsonDocument(QJsonObject{{"revision",revision},
            {"physicalWidth",physical.width()},{"physicalHeight",physical.height()},
            {"designWidth",3840},{"designHeight",2160},{"devicePixelRatio",window.devicePixelRatio()},
            {"isolatedParticles",view->property("isolateParticles").toBool()},
            {"linearFiltering",linearFiltering},
            {"legacyMenu",!qEnvironmentVariable("DSQT_MENU_LEGACY_DIR").isEmpty()},
            {"results",results}}).toJson());
        window.resize(640,480);
    }

    void continuousParticleDensityBenchmarks() {
        const QString dir=qEnvironmentVariable("DSQT_PARTICLE_VISUAL_DIR");
        if(dir.isEmpty()||window.rendererInterface()->graphicsApi()==QSGRendererInterface::Software)
            QSKIP("Density measurements require a hardware backend and an output directory");
        QVERIFY(QDir().mkpath(dir));
        window.resize(1280,720);
        createView("DsParticleBackground","({particleCount:150000})");QVERIFY(view);
        view->setSize({3840,2160});view->setTransformOrigin(QQuickItem::TopLeft);view->setScale(1.0/3);
        auto *field=qobject_cast<DsShaderParticleField *>(visualChild(view.get(),"shaderParticleField"));QVERIFY(field);
        QJsonArray results;
        for(int count:{450000,1000000}) {
            view->setProperty("particleCount",count);
            QCOMPARE(field->particleCount(),count);
            QTest::qWait(700);
            const auto physical=window.grabWindow().size();
            QSignalSpy frames(&window,&QQuickWindow::frameSwapped);
            QElapsedTimer clock;clock.start();QTest::qWait(5000);
            const double seconds=clock.elapsed()/1000.0;
            results.append(QJsonObject{{"particleCount",count},{"frameSwaps",frames.count()},
                {"seconds",seconds},{"physicalWidth",physical.width()},{"physicalHeight",physical.height()},{"framesPerSecond",frames.count()/seconds}});
        }
        QFile metrics(dir+"/density-benchmarks.json");QVERIFY(metrics.open(QIODevice::WriteOnly));
        metrics.write(QJsonDocument(results).toJson());
        window.resize(640,480);
    }
    void continuousParticleCoverage() {
        const QString dir=qEnvironmentVariable("DSQT_PARTICLE_VISUAL_DIR");
        if(dir.isEmpty()||window.rendererInterface()->graphicsApi()==QSGRendererInterface::Software)
            QSKIP("Coverage checks require a hardware backend and an output directory");
        QVERIFY(QDir().mkpath(dir));
        createView("DsParticleBackground","({particleCount:450000})");QVERIFY(view);
        QJsonArray results;
        for(bool portrait:{false,true}) {
            window.resize(portrait?QSize(720,1280):QSize(1280,720));
            view->setSize(portrait?QSizeF(2160,3840):QSizeF(3840,2160));
            view->setTransformOrigin(QQuickItem::TopLeft);view->setScale(1.0/3);
            for(int sample=0;sample<4;++sample) {
                QTest::qWait(700);
                const auto image=window.grabWindow();QVERIFY(!image.isNull());
                int occupied=0;
                for(int row=0;row<8;++row)for(int column=0;column<12;++column) {
                    int specks=0;
                    for(int y=row*image.height()/8;y<(row+1)*image.height()/8;y+=4)
                        for(int x=column*image.width()/12;x<(column+1)*image.width()/12;x+=4)
                            if(image.pixelColor(x,y).red()>10)++specks;
                    if(specks>=4)++occupied;
                }
                const QString orientation=portrait?"portrait":"landscape";
                QVERIFY(image.save(dir+QString("/coverage-%1-%2.png").arg(orientation).arg(sample)));
                results.append(QJsonObject{{"orientation",orientation},{"sample",sample},
                    {"occupiedTiles",occupied},{"totalTiles",96},{"physicalWidth",image.width()},{"physicalHeight",image.height()}});
                QVERIFY2(occupied>=90,"Continuous particle field must populate at least 90 of 96 screen tiles");
            }
        }
        QFile coverage(dir+"/coverage.json");QVERIFY(coverage.open(QIODevice::WriteOnly));
        coverage.write(QJsonDocument(results).toJson());
        window.resize(640,480);
    }

    void swarmParticlePreview_data() {
        QTest::addColumn<bool>("coloured");
        QTest::newRow("white") << false;
        QTest::newRow("colour") << true;
    }
    void swarmParticlePreview() {
        QFETCH(bool,coloured);
        const QString output=qEnvironmentVariable("DSQT_PARTICLE_VISUAL_DIR");
        if(output.isEmpty()||window.rendererInterface()->graphicsApi()==QSGRendererInterface::Software)
            QSKIP("Swarm animation capture requires a hardware backend and an output directory");
        const QString name=coloured?"colour":"white";
        const QString dir=output+"/preview-"+name;
        QVERIFY(QDir().mkpath(dir));
        window.resize(800,450);
        createView("DsParticleBackground","({particleCount:450000})"); QVERIFY(view);
        if(coloured) view->setProperty("colors",QStringList{"#ff9a5c","#71cdff","#c794ff"});
        view->setSize({3840,2160});view->setTransformOrigin(QQuickItem::TopLeft);view->setScale(800.0/3840);
        auto *field=qobject_cast<DsShaderParticleField *>(visualChild(view.get(),"shaderParticleField"));QVERIFY(field);
        QTRY_VERIFY(field->elapsedSeconds() > .03);
        const qreal started=field->elapsedSeconds();
        QElapsedTimer clock;clock.start();
        QJsonArray timing;
        for(int frame=0;frame<160;++frame) {
            const int wait=frame*100-int(clock.elapsed());
            QTest::qWait(std::max(1,wait)); // Pump timers even when image saving misses the capture target.
            const QString file=QString("frame-%1.png").arg(frame,3,10,QChar('0'));
            const auto image=window.grabWindow();QVERIFY(!image.isNull());
            QVERIFY(image.save(dir+"/"+file));
            timing.append(QJsonObject{{"file",file},{"sceneMs",field->elapsedSeconds()*1000},
                                      {"wallMs",double(clock.elapsed())}});
        }
        QVERIFY2(field->elapsedSeconds()-started>12.0,"Preview capture must advance the animation clock");
        QFile metadata(dir+"/timing.json");QVERIFY(metadata.open(QIODevice::WriteOnly));
        metadata.write(QJsonDocument(timing).toJson());
        window.resize(640,480);
    }

    void bundledWindowIcons_data() {
        QTest::addColumn<QString>("name");
        for (const QString &base : {"close", "collapse", "controller_collapse", "controller_expand", "fullscreen", "lock", "locked"})
            for (const QString &suffix : {"", "_pressed"}) {
                const QString name = base + suffix + ".svg";
                QTest::newRow(qPrintable(name)) << name;
            }
    }
    void bundledWindowIcons() {
        QFETCH(QString, name);
        const QString path = ":/qt/qml/Dsqt/Waffles/data/images/waffles/window/" + name;
        QVERIFY(QFile::exists(path));
        QVERIFY(!QImage(path).isNull());
    }
};

QTEST_MAIN(PlaylistTest)
#include "quicktest.moc"
