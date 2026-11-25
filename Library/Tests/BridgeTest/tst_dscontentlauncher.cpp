#include <QtTest>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QJSValue>
#include <QFile>
#include <QTemporaryDir>
#include <QQuickWindow>
#include <QQuickItem>
#include <QJsonDocument>
#include <QDir>
#include <core/dsQmlApplicationEngine.h>
#include <core/dsQmlEnvironment.h>
#include <settings/dsSettings.h>
#include <settings/dsSettingsFile.h>
#include <memory>

class TemplateEngine : public dsqt::DsQmlApplicationEngine {
public:
    TemplateEngine() { mQmlEnv = new dsqt::DsQmlEnvironment(this); }
};

class ContentLauncherTest : public QObject
{
    Q_OBJECT
private:
    QTemporaryDir settingsDir;
    std::unique_ptr<QQmlEngine> engine;
    std::unique_ptr<QObject> model;
    dsqt::SettingsFile *settings = nullptr;

    QString source(const char *relative) const {
        return QStringLiteral(DSQT_SOURCE_DIR) + QString::fromUtf8(relative);
    }

    QJSValue evaluate(const QString &script) {
        QJSValue result = engine->evaluate(script);
        if (result.isError())
            QTest::qFail(qPrintable(result.toString()), __FILE__, __LINE__);
        return result;
    }

    void createModel(const QVariantMap &properties = {}) {
        QQmlComponent component(engine.get());
        component.loadFromModule("Dsqt.Bridge", "DsContentLauncherModel");
        if (component.isError()) {
            QTest::qFail(qPrintable(component.errorString()), __FILE__, __LINE__);
            return;
        }
        QVariantMap initial = properties;
        // Tests supply records directly and never query a real event schedule or database.
        initial.insert("interactiveEventTypes", QStringList{});
        model.reset(component.createWithInitialProperties(initial));
        QVERIFY2(model, qPrintable(component.errorString()));
        engine->globalObject().setProperty("model", engine->newQObject(model.get()));
    }

private slots:
    // Opt-in local CMS fixtures: ordinary CI remains independent of machine content.
    void figmaLocalCmsVisuals() {
        const auto fixturePath=qEnvironmentVariable("DSQT_FIGMA_FIXTURES");
        if(fixturePath.isEmpty()) QSKIP("Set DSQT_FIGMA_FIXTURES for the local CMS visual run");
        QFile file(fixturePath); QVERIFY(file.open(QIODevice::ReadOnly));
        const auto document=QJsonDocument::fromJson(file.readAll()); QVERIFY(document.isObject());
        settings->setExtraFiles({qEnvironmentVariable("DSQT_FIGMA_CONTENT"),qEnvironmentVariable("DSQT_FIGMA_SETTINGS")});
        createModel(); QVERIFY(model);
        engine->globalObject().setProperty("fixture",engine->toScriptValue(document.toVariant()));
        evaluate("var slides=model.slidesFor(fixture.playlists[0]).concat(model.slidesFor(fixture.playlists[1]));");
        QCOMPARE(evaluate("slides.length").toInt(),12);
        evaluate("slides.push({uid:'particle-video',typeUid:'Fa904b832fe1',media:fixture.video,record:{effect:'particles',autoplay:true,loop:true,volume:0}});");
        const QMap<QString,QString> types={{"galleryGrid","DsGalleryGridTemplate"},{"carousel","DsCarouselTemplate"},
            {"baseballCards","DsBaseballCardsTemplate"},{"caseStudy","DsCaseStudyTemplate"},{"agenda","DsAgendaTemplate"},
            {"collections","DsCollectionsTemplate"},{"message","DsMessageTemplate"},{"logoMedia","DsLogoMediaTemplate"},
            {"customLayout","DsCustomLayoutTemplate"},{"media","DsMediaTemplate"},{"particleText","DsParticleTextTemplate"}};
        QQuickWindow window; window.setColor(Qt::black); window.resize(1280,720); window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        const auto output=qEnvironmentVariable("DSQT_FIGMA_VISUAL_DIR"); QVERIFY(QDir().mkpath(output));
        for(const auto size : {QSize(1280,720),QSize(1600,540)}) {
            window.resize(size);
            for(int i=0;i<13;++i) {
                const auto slide=evaluate(QString("slides[%1]").arg(i));
                const auto renderer=evaluate(QString("(model.templateDefinitions[slides[%1].typeUid]||{}).renderer").arg(i)).toString();
                QVERIFY2(types.contains(renderer),qPrintable(renderer));
                QQmlComponent component(engine.get()); component.loadFromModule("Dsqt.Waffles",types[renderer]);
                QVERIFY2(component.isReady(),qPrintable(component.errorString()));
                std::unique_ptr<QQuickItem> item(qobject_cast<QQuickItem *>(component.createWithInitialProperties({{"slide",slide.toVariant()}})));
                QVERIFY2(item,qPrintable(component.errorString()));
                QQmlEngine::setObjectOwnership(item.get(),QQmlEngine::CppOwnership);
                item->setParentItem(window.contentItem()); item->setSize(size);
                engine->globalObject().setProperty("templateView",engine->newQObject(item.get()));
                QTest::qWait(renderer=="logoMedia" ? 3300 : 450);
                const auto image=window.grabWindow(); QVERIFY(!image.isNull());
                const auto name=QString("%1-%2-%3.png").arg(size.width()).arg(i,2,10,QChar('0')).arg(renderer);
                QVERIFY(image.save(QDir(output).filePath(name)));
                if(renderer=="logoMedia" && i==12) {
                    auto field=item->findChild<QObject *>("particleMediaField"); QVERIFY(field);
                    QCOMPARE(field->property("phase").toInt(),2);
                    item->setProperty("paused",true); QTest::qWait(120);
                    QVERIFY(!field->property("running").toBool());
                    item->setProperty("paused",false); QTRY_VERIFY(field->property("running").toBool());
                    QVERIFY(QMetaObject::invokeMethod(item.get(),"beginExit"));
                    QCOMPARE(field->property("phase").toInt(),3);
                }
                if(renderer=="collections") {
                    evaluate("templateView.toggleCollection(templateView.items[0],0)");
                    // The renderer emits requests; stage integration is covered separately.
                }
                engine->globalObject().setProperty("templateView",QJSValue());
                item.reset(); QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
            }
        }
    }
    void figmaTemplateSlotsAndSupportingAssets() {
        createModel(); QVERIFY(model);
        evaluate(R"(
            model.contentConfig={templates:{caseType:{renderer:'caseStudy',slots:{cards:'copySlot',media:'mediaSlot'}},
                agendaType:{renderer:'agenda',slots:{items:'agendaSlot'},assetSlot:'assetsSlot'}}};
            var media={type:'image',filepath:'photo.png'};
            var source={type_uid:'caseType',headline:'Case',children:[
                {uid:'media',parent_slot:'mediaSlot',record_name:'Photo',media:media},
                {uid:'copy',parent_slot:'copySlot',headline:'Copy',body_text:'**Body**'}]};
            var data=model.templateDataFor(source);
        )");
        QCOMPARE(evaluate("data.cards.length").toInt(),1);
        QCOMPARE(evaluate("data.mediaItems.length").toInt(),1);
        QCOMPARE(evaluate("data.cards[0].record.headline").toString(),"Copy");
        evaluate(R"(
            var agenda=model.templateDataFor({type_uid:'agendaType',children:[
                {uid:'one',parent_slot:'agendaSlot',headline:'One',destination:['target'],children:[
                    {uid:'asset',parent_slot:'assetsSlot',record_name:'Asset',media:media}]},
                {uid:'two',parent_slot:'agendaSlot',headline:'Two'}]});
        )");
        QCOMPARE(evaluate("agenda.items.length").toInt(),2);
        QCOMPARE(evaluate("agenda.items[0].destination").toString(),"target");
        QCOMPARE(evaluate("agenda.items[0].assets.length").toInt(),1);
        QCOMPARE(evaluate("agenda.items[0].assets[0].media.filepath").toString(),"photo.png");
        QCOMPARE(evaluate("agenda.items[1].uid").toString(),"two");
    }

    void initTestCase() {
        QVERIFY(settingsDir.isValid());
        dsqt::Settings::instance().setSearchPaths({settingsDir.path()});
        dsqt::Settings::add("app_settings");
        settings = dsqt::Settings::instance().settingsFile("app_settings");
        QVERIFY(settings);
        engine = std::make_unique<TemplateEngine>();
    }

    void init() {
        settings->setExtraFiles({});
        settings->resetOverrides();
    }

    void cleanup() {
        model.reset();
        engine->globalObject().setProperty("model", QJSValue());
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    }

    void legacyDefaultsAndQmlOverrides() {
        createModel({{"mediaField", "asset"}, {"platformContentField", "app_menu"}});
        QVERIFY(model);
        QCOMPARE(model->property("platformContentField").toString(), "app_menu");
        QCOMPARE(model->property("eventContentField").toString(), "content");
        QCOMPARE(model->property("unknownTypePolicy").toString(), "show");
        const auto item = evaluate(R"(model.itemFor({uid:'a', type_name:'Media',
            asset:{type:'pdf',filepath:'document.pdf'}}))");
        QCOMPARE(item.property("kind").toString(), "pdf");
        QVERIFY(item.property("launcherVisible").toBool());
        QVERIFY(evaluate("model.itemFor({uid:'p',type_name:'Interactive Playlist'}).hasChildren").toBool());
    }

    void starterLoadsAsExtraAppSettings() {
        settings->setExtraFiles({source("/Examples/ClonerSource/settings/waffles_content.toml")});
        QCOMPARE(settings->getObj("waffles.content").value("unknownTypePolicy").toString(), "hide");
        createModel();
        QVERIFY(model);
        QCOMPARE(model->property("frameUid").toString(), "t1bv0BSfh7g6");
        QCOMPARE(evaluate("model.contentConfig.events.typeNames[0]").toString(), "Scheduled Content");
        QCOMPARE(evaluate("model.searchFilters.length").toInt(), 7);
        QVERIFY(evaluate("model.itemFor({uid:'a',type_uid:'YhPdk0XdFnRD'}).hasChildren").toBool());
        QVERIFY(!evaluate("model.itemFor({uid:'p',type_uid:'bweKU2WOurPH'}).hasChildren").toBool());
        QCOMPARE(evaluate("model.itemFor({uid:'p',type_uid:'TybD4YgiVHB3'}).playlistMode").toString(), "ambient");
    }

    void multipleTypesAndIndependentFields() {
        QFile file(settingsDir.filePath("multiple-types.toml"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(R"(
[waffles.content]
unknownTypePolicy = "hide"
[waffles.content.types.photo]
kind = "media"
mediaField = "picture"
titleFields = ["caption"]
tapAction = "open"
[waffles.content.types.document]
kind = "media"
mediaField = "document"
titleFields = ["document_title"]
thumbnailFields = ["cover"]
tapAction = "open"
[waffles.content.types.collection]
kind = "folder"
tapAction = "browse"
[waffles.content.types.presentation]
kind = "playlist"
tapAction = "open"
playlistMode = "ambient"
[waffles.content.platform]
contentField = "custom_menu"
[waffles.content.playback]
defaultHoldTimeSeconds = 12
)");
        file.close();
        settings->setExtraFiles({"multiple-types.toml"});
        createModel();
        QVERIFY(model);
        QCOMPARE(model->property("platformContentField").toString(), "custom_menu");
        QCOMPARE(model->property("defaultHoldTimeSeconds").toDouble(), 12.0);
        auto photo = evaluate(R"(model.itemFor({uid:'1',type_uid:'photo',caption:'Lake',
            picture:{type:'image',filepath:'lake.jpg'}}))");
        QCOMPARE(photo.property("kind").toString(), "image");
        QCOMPARE(photo.property("title").toString(), "Lake");
        QCOMPARE(photo.property("media").property("filepath").toString(), "lake.jpg");
        auto document = evaluate(R"(model.itemFor({uid:'2',type_uid:'document',document_title:'Guide',
            document:{type:'pdf'},cover:{filepath:'cover.jpg'}}))");
        QCOMPARE(document.property("kind").toString(), "pdf");
        QCOMPARE(document.property("title").toString(), "Guide");
        QCOMPARE(document.property("thumbnail").toString(), "cover.jpg");
        QVERIFY(!document.property("hasChildren").toBool());
        QVERIFY(evaluate("model.itemFor({uid:'3',type_uid:'collection'}).hasChildren").toBool());
        auto playlist = evaluate("model.playlistFor({uid:'4',type_uid:'presentation'})");
        QVERIFY(!playlist.property("hasChildren").toBool());
        QCOMPARE(playlist.property("playlistMode").toString(), "ambient");
    }

    void searchByExactTypeAndHiddenChildren() {
        createModel();
        QVERIFY(model);
        evaluate(R"(
            model.contentConfig = {unknownTypePolicy:'hide', types:{
                first:{kind:'media'}, second:{kind:'media'}, folder:{kind:'folder'}}};
            const children = [
                {uid:'one',type_uid:'first',record_name:'One',media:{type:'image'}},
                {uid:'two',type_uid:'second',record_name:'Two',media:{type:'image'}},
                {uid:'hidden',type_uid:'unregistered',record_name:'Hidden',media:{type:'pdf'}}];
            const folder = model.itemFor({uid:'root',type_uid:'folder',children:children});
            model._libraryItems = [folder];
            model.library = model._launcherItems([folder]);
            model.enter(folder);
        )");
        QCOMPARE(evaluate("model.displayedItems.length").toInt(), 2);
        evaluate("model.setSearchFilter({typeUids:['second']})");
        QCOMPARE(evaluate("model.searchResults.length").toInt(), 1);
        QCOMPARE(evaluate("model.searchResults[0].uid").toString(), "two");
        evaluate("model.setSearchFilter({kinds:['image']})");
        QCOMPARE(evaluate("model.searchResults.length").toInt(), 2);
        evaluate("model.setSearchFilter({})");
        QCOMPARE(evaluate("model.searchResults.length").toInt(), 0);
        evaluate("model.searchQuery = 'Hidden'");
        QCOMPARE(evaluate("model.searchResults.length").toInt(), 0);
        // Unregistered structural records remain available to playlists and layouts.
        QCOMPARE(evaluate("model._resolveChildren(model._libraryItems[0].record).length").toInt(), 3);
    }

    void layoutUsesConfiguredTypesAndKeepsUnlistedMedia() {
        createModel();
        QVERIFY(model);
        auto layout = evaluate(R"(
            model.contentConfig = {unknownTypePolicy:'hide', layout:{frameUid:'wide'},
                templates:{custom:{renderer:'customLayout',frames:[{uid:'wide',width:80,height:27}]}}};
            model.layoutFor({uid:'slide',type_uid:'custom',children:[
                {uid:'part',type_uid:'internal',media:{type:'image',filepath:'a.png'},
                 wide_x:0,wide_y:0,wide_w:1,wide_h:1,children:[
                    {uid:'hotspot',destination:'target',hotspot_x:0,hotspot_y:0,hotspot_w:1,hotspot_h:1}]}]})
        )");
        QCOMPARE(layout.property("frameUid").toString(), "wide");
        QCOMPARE(layout.property("frames").property("length").toInt(), 1);
        QCOMPARE(layout.property("frames").property(0).property("items").property("length").toInt(), 1);
        QCOMPARE(layout.property("frames").property(0).property("items").property(0)
                     .property("hotspots").property("length").toInt(), 1);
    }

    void settingsReloadAndExplicitOverrides() {
        createModel({{"platformContentField", "qml_override"}});
        QVERIFY(model);
        settings->setOverride("waffles.content.platform.contentField", "settings_menu");
        settings->setOverride("waffles.content.layout.frameUid", "wide");
        settings->setOverride("waffles.content.playback.defaultHoldTimeSeconds", 17);
        QTRY_COMPARE(model->property("frameUid").toString(), "wide");
        QCOMPARE(model->property("platformContentField").toString(), "qml_override");
        QCOMPARE(model->property("defaultHoldTimeSeconds").toDouble(), 17.0);
    }

    void rendererRegistration() {
        createModel();
        QVERIFY(model);
        QVERIFY(evaluate(R"(
            model.contentConfig = {templates:{typeA:{renderer:'media'},typeB:{renderer:'customLayout'}}};
            const mediaRenderer = {}; const layoutRenderer = {};
            const registry = model.templateComponents({media:mediaRenderer,customLayout:layoutRenderer});
            registry.typeA === mediaRenderer && registry.typeB === layoutRenderer
        )").toBool());
    }

    void explicitFrameNeverFallsBack() {
        QQmlComponent component(engine.get(), QUrl::fromLocalFile(source(
            "/Library/DsQt/Waffles/qml/waffles/playlist/DsCustomLayoutTemplate.qml")));
        QVERIFY2(!component.isError(), qPrintable(component.errorString()));
        std::unique_ptr<QObject> view(component.create());
        QVERIFY2(view, qPrintable(component.errorString()));
        engine->globalObject().setProperty("layoutView", engine->newQObject(view.get()));
        evaluate(R"(
            layoutView.width = 1600; layoutView.height = 900;
            layoutView.slide = {uid:'test',layout:{frameUid:'wide',headline:'',subHeadline:'',tagline:'',frames:[
                {uid:'normal',width:16,height:9,items:[]},
                {uid:'wide',width:80,height:27,items:[]}]}};
        )");
        QCOMPARE(evaluate("layoutView.frame.uid").toString(), "wide");
        evaluate("layoutView.frameUid = ''");
        QCOMPARE(evaluate("layoutView.frame.uid").toString(), "normal");
        QTest::ignoreMessage(QtWarningMsg,
            "[DsCustomLayoutTemplate] No authored content for frame missing on slide test");
        evaluate("layoutView.frameUid = 'missing'");
        QVERIFY(evaluate("layoutView.frame === null").toBool());
        QVERIFY(evaluate("layoutView.missingFrame").toBool());
        const auto canvas = view->findChild<QObject *>("customLayoutCanvas");
        QVERIFY(canvas);
        QVERIFY(!canvas->property("visible").toBool());
        QCoreApplication::processEvents();
        engine->globalObject().setProperty("layoutView", QJSValue());
    }
};

QTEST_MAIN(ContentLauncherTest)
#include "tst_dscontentlauncher.moc"
