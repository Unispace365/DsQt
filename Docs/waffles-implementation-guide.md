# Implementing an application with Waffles

This guide walks a developer who knows Qt/QML through integrating the current
Waffles components into an application. It distinguishes **DsQt library work**
from **application work**, using AssetViewer and ECPresenter as references.
Read the [overview](waffles-overview.md) first for terminology and responsibilities.

This guide follows the `af/waffle-glass` working branch and the locally committed
ECPresenter integration, reviewed October 12, 2026. For application setup, use
a published package through ProjectCloner; the registry instructions below use
`0.3.0-dev.224.af-waffle-glass` as a verified package example. See the
[backlog validation record](waffles-backlog.md#validation-record) for completed
checks and remaining application/device acceptance.

## 1. Start with ProjectCloner or an existing DsQt project

There are two integration paths:

| Your situation | Required starting point |
| --- | --- |
| **New application** | Always create the project with **ProjectCloner**, then add the Waffles features it needs. |
| **Existing DsQt application** | Integrate Waffles into that project, preserving its existing application behavior. |

### New application: use ProjectCloner

1. Complete the [Windows setup and ProjectCloner instructions](../README.md#getting-started).
   A separate DsQt library build/install is unnecessary for a registry consumer.
2. Run ProjectCloner, choose **Published vcpkg package**, and click **Refresh**.
   Select a supported published version; development packages require an explicit
   choice. `0.3.0-dev.224.af-waffle-glass` is a published Waffles example.
3. Select **Waffles** alongside required **Core**. Add **Bridge** for CMS content
   and any other modules the application needs. Review the Qt requirements and
   select a compatible installed kit; this package requires Qt 6.12.0 or newer
   compatible SDK, including Canvas Painter.
4. Select a destination folder and application name, then click **Clone**.
   ProjectCloner uses [ClonerSource](../Examples/ClonerSource/) to create the
   startup code, settings, assets, exact package pins, and source-specific presets.
5. Work in the generated application. Inspect its configure/build presets and
   follow section 2, then add the product features described in the remaining sections.

### Existing DsQt application: integrate in place

1. Establish the application's current build and runtime behavior. Identify its
   DsQt modules, entry point, main view, settings, content sources, and deployment
   rules before extending them.
2. Check compatibility with the current Waffles SDK requirements. Keep the
   application's existing dependencies and add any missing Core/Waffles module
   links, static QML plugin imports, and runtime resources. Include Bridge when
   the application needs the Bridge content workflow.
3. Add the Waffles stage to the intended application view. Connect content,
   navigation, input, and lifecycle handling to the application's existing
   services, initializing shared services only once.
4. Merge the required Waffles settings and assets into the existing deployment.
   Preserve application-specific values and choose which menu, presentation,
   whiteboard, and idle behaviors the product needs.
5. Verify both the added Waffles features and the existing application workflows
   using section 9.

### Reference implementations for either path

AssetViewer and ECPresenter are references only. Use their individual integration
patterns within the project selected above.

| Reference | What it demonstrates | Files to read first |
| --- | --- | --- |
| [AssetViewer](../Examples/AssetViewer/) | Local/sample media, controls, and styling without a live Bridge workflow. | `main.cpp`, `Main.qml`, `qml/MainView.qml`, `settings/` |
| [ECPresenter](https://github.com/Unispace365/ECPresenter) | Live Bridge content, presentations, custom-layout navigation, quick-menu actions, and idle/resume behavior. | Local `main.cpp` and `qml/MainView.qml` |

Keep product behavior in the application. Add or change a DsQt component when
the capability should be reusable by multiple applications. ECPresenter's action
names, content schema, platform IDs, and asset paths are examples to adapt.

## 2. Prepare the build and runtime

Use Windows x64 with the MSVC 2022 toolchain, CMake 3.29 or newer, Ninja, Git LFS,
and vcpkg as described in the [repository setup](../README.md). Build the library
and application with matching Qt SDKs, architecture, and Debug/Release configuration.

| Dependency | Requirement for the current Waffles implementation |
| --- | --- |
| Qt | **6.12 or newer compatible SDK**; Core and Waffles request Qt 6.12 in CMake. Older presets are not sufficient for this branch. |
| Canvas Painter | Required by the C++ whiteboard and Core's quick-menu dependency. |
| QtCanvas2D | Required at runtime for `DsQuickMenuSegment`. This QML API is a technology preview; verify that the SDK and deployed imports include it. |
| Multimedia | Required for media playback and camera/capture inputs. |
| WebEngineQuick, PDF, Virtual Keyboard | Optional discovery in the Waffles build, but necessary when the application uses those features. Verify the installed SDK modules and deployed runtime. |

The API names are **Canvas2D** (`import QtCanvas2D`) and **Qt Canvas Painter**,
not “QCanvas.” See [Qt's module documentation](https://doc-snapshots.qt.io/qt6-6.12/qtcanvas2d-qmlmodule.html)
and [the API introduction](https://www.qt.io/blog/canvas2d-new-qml-canvas-element-using-qt-canvas-painter).

### Use the published package by default

The generated registry preset lets vcpkg build DsQt against the selected Qt kit
or restore compatible binaries from its cache. It does not use a separately
installed `Documents/DsQt` library. In a matching x64 MSVC developer shell:

```bat
set "VCPKG_ROOT=C:\vcpkg"
cmake --preset ninja-vcpkg-6.12.0
cmake --build --preset ninja-vcpkg-6.12.0-release
cmake --install build/ninja-vcpkg-6.12.0 --config Release
```

These names apply to a generated Ninja/Qt 6.12.0 registry selection. Use the
actual names listed in your app. For another published version, Qt kit, or
source mode, follow [Switching DsQt packages, versions, and Qt kits](articles/switching_dsqt_packages.md).
Existing applications can adopt these helpers and pins without being recreated.

### Local library development alternatives

When changing DsQt itself, use `Library/build_and_install.bat -vcpkg -qt 6.12.0`
and select its completed local package in ProjectCloner. This uses a local source
snapshot and binary cache; it does not publish to the registry. See [local package
setup](vcpkg.md#build-a-local-package-and-use-it-in-a-new-application).

An ordinary installed library remains available through
`Library/build_and_install.bat -qt 6.12.0`. It builds Debug and Release and installs
to `%USERPROFILE%\Documents\DsQt` by default. Select **Installed library** in
ProjectCloner and match its exact Qt kit. Rebuild/reinstall after library changes.
For local paths, see [CMake user presets](articles/cmake_user_presets.md).

### Configure the application

For either integration path, ensure the application requests `Core` and `Waffles`
from the selected package, for example with
`find_package(Dsqt REQUIRED COMPONENTS Core Waffles)`, and links `Dsqt::Core`
and `Dsqt::Waffles`. Preserve other components the project already uses. For a
Bridge application, also request `Bridge` and link `Dsqt::Bridge`.
Registry and local-package helpers set the package paths automatically. Only the
ordinary installed-library mode needs both Qt and DsQt prefixes in
`CMAKE_PREFIX_PATH`. Follow the [library integration guide](articles/migration_subdirectory_to_library.md)
for plugin imports, QML import paths, and deployment scaffolding.

From your generated or existing application directory, use its actual presets
and build directory in these commands:

| Step | Command |
| --- | --- |
| Inspect available configure/build presets | `cmake --list-presets` / `cmake --list-presets=build` |
| Configure with the required Qt SDK and selected DsQt package | `cmake --preset <configure-preset>` |
| Build Release | `cmake --build --preset <release-build-preset>` |
| Install the runnable package | `cmake --install <build-directory> --config Release` |
| Run the deployed app | Run your executable from the installed `bin` directory reported by CMake. |

Replace the angle-bracket placeholders with values from your project. Use
`CMakeUserPresets.json` for local SDK and installation paths. The generated
template or an existing application may still name older Qt SDKs; check that the
selected configuration resolves the required version before building.

To run ECPresenter as a reference, use its
[README](https://github.com/Unispace365/ECPresenter#readme). Its local
`ninja-multi-6.12` presets and `appECPresenter.exe` executable are specific to that
reference application.

### Bootstrap services and graphics

Review the generated or existing entry point for static QML plugin imports,
`DsGuiApplication`, `DsQmlApplicationEngine`, settings initialization, and QML
loading. Add missing initialization while preserving the application's existing
services. Consult the reference entry points for individual integration patterns.
A Bridge app also creates `DsBridgeSqlQuery` with the engine; reuse that service
if the application already initializes it.
Set the virtual-keyboard environment before creating the application;
the references use `QT_IM_MODULE=qtvirtualkeyboard` and
`QT_VIRTUALKEYBOARD_STYLE=waffles`.

The reference graphics configurations differ: AssetViewer initializes WebEngine
and uses D3D11/8-bit color; the current local ECPresenter uses D3D12/10-bit color
and initializes WebEngine when the installed DsQt package includes it. Treat graphics/backend choice
as an application integration decision. Validate web rendering and color on the
chosen combination; do not assume the ECPresenter entry point proves web support.

## 3. Create a stage and connect content

`DsWaffleStage` is the reusable host. The application supplies its background,
launcher, launcher model, and template mapping. It calls stage methods rather
than constructing and destroying internal viewers itself.

### Integration properties

These are the main application-facing properties, not an exhaustive API listing.

| Property | Type | Default | Required | Purpose |
| --- | --- | --- | --- | --- |
| `backgroundContent` | alias to `background.data` | Empty | No | Items shown beneath presentations and included in the glass backdrop. |
| `launcher` | `Component` | `DsTestLauncher` | No | Replace with `DsContentLauncher` for the production browsing panel. Keep a valid component; the current stage assumes one exists. |
| `launcherModel` | `var` | `null` | For content browsing | Adapter supplied to the launcher when it is created. |
| `launcherLayer` | `string` | `"modal1"` | No | Named layer containing the launcher. `"modal3"` places it above fullscreen content. |
| `viewer` | `Component` | `TitledMediaViewer` | No | Replaceable media-window appearance and controls. |
| `playlistTemplateByTypeUid` | `var` | Empty object | For custom slide types | Maps CMS type IDs to QML `Component` objects. Unmapped types use `DsMediaTemplate`. |
| `whiteboard` | `Component` | `Whiteboard` | No | Replaceable board derived from `DsWhiteboard`. |
| `activeWhiteboard` | read-only `DsWhiteboard` | `null` until created | No | Retained drawing instance. |
| `whiteboardShown` | read-only `bool` | `false` | No | Lets the application suppress conflicting menus or input while drawing. |

The stage has six named layers, ordered bottom to top: `background`,
`presentation`, `viewer`, `modal1`, `modal2`, and `modal3`. The fullscreen scrim,
fullscreen viewer, and its controller occupy `modal2`. The floating keyboard
uses `modal3`. The whiteboard is a separate retained overlay above those layers.
Use `getLayer(name)` for supported named-layer access; adding arbitrary layers is
not an implemented public API.

### Usage example: a reusable media surface

Place this component inside the application's initialized DsQt window. Set its
required `imageUrl` to an existing local image or a reachable URL. This small
example opens one viewer; it does not configure Bridge or application lifecycle.

```qml
import QtQuick
import Dsqt.Waffles

Item {
    id: root
    required property url imageUrl

    DsWaffleStage {
        id: stage
        anchors.fill: parent
        launcherButtonVisible: false
        launcher: Component {
            DsContentLauncher { shown: false }
        }
        backgroundContent: [
            Rectangle { anchors.fill: parent; color: DsTheme.surface }
        ]
    }

    Component.onCompleted: stage.openViewer({
        "model": {
            "title": "Example image",
            "media": { "filepath": root.imageUrl.toString(), "type": "image" }
        },
        "matchAspectRatio": true,
        "stage": stage
    })
}
```

`openViewer(properties)` is the application entry point and currently delegates
to `createViewer(properties)`; neither returns a viewer instance. Include `stage`
when using the default Waffles viewer. Preserve the full media descriptor where
available, including dimensions and crop information. Use `closeViewer(viewer)`
for an existing instance so exit animation and stage bookkeeping run.

## 4. Connect Bridge and route selections

Use this section when the application uses Bridge content. Applications with
local or other content sources can keep their existing content services and
supply the stage with the corresponding viewer and playlist data.

### Prepare the application schema

A Bridge **schema** defines the content types, fields, and relationships authors
can use in the CMS. A **trait** is a reusable group of fields attached to a type.
An **appKey** is the field key read by application code; type and frame **UIDs**
are identifiers used to select and interpret content.

Prepare this schema before wiring the runtime adapter. ProjectCloner generates
the application project; schema integration is a separate part of adopting the
Bridge content workflow. For a new application, identify its target schema after
creating the project. For an existing application, extend its current schema
while preserving existing content and relationships.

The reviewed reference is
[schema-downstreamdemo](https://github.com/Unispace365/schema-downstreamdemo).
ECPresenter uses its definitions, and
[`DsContentLauncherModel`](../Library/DsQt/Bridge/qml/DsContentLauncherModel.qml)
contains defaults that match them. The reusable **version 0.1.0 package** is
published as a development candidate in the private
[schema-waffles-dsqt repository](https://github.com/Unispace365/schema-waffles-dsqt),
checked out at `C:\dev\schema-waffles-dsqt` on `main`. Start with its
[README](https://github.com/Unispace365/schema-waffles-dsqt/blob/main/README.md) and
[field contract](https://github.com/Unispace365/schema-waffles-dsqt/blob/main/contract.md).
At the repository root, `schema.json` is canonical,
[waffles.blueprint-export.json](https://github.com/Unispace365/schema-waffles-dsqt/blob/main/waffles.blueprint-export.json)
is the importable type/trait set, and
[manifest.json](https://github.com/Unispace365/schema-waffles-dsqt/blob/main/manifest.json)
records versions, assets, IDs, and adapter/template mappings. Copy its referenced
icons when adopting it. Native Bridge validation and deployment remain pending;
DsQt does not automatically load the manifest. Integration remains
tracked in the [schema backlog task](waffles-backlog.md#bridge-schema-integration).

Use the following inventory when comparing an application's schema. These are
current adapter expectations, not a complete portable schema specification.

| Feature | Schema definitions and application mappings to check |
| --- | --- |
| Library browsing and media | Media records and descriptors, folder/container relationships, titles and thumbnails; map types using `typeKindByUid` / `typeKindByName` and fields using `mediaField`, `titleFields`, and `thumbnailFields`. |
| Platform content defaults | Links under `default_content`, `default_interactive_playlist`, and `default_ambient_playlist` for the features used. Match the adapter's platform field properties. The application's `platform.id` selects an actual content record in the target environment. |
| Scheduled event overrides, when used | Event types and schedules with `content`, `interactive_playlist`, and `ambient_playlist` links. Match `interactiveEventTypes` and the adapter's event field configuration. |
| Playlists and slides | Ambient/interactive playlist types, permitted slide children, their order, and template/media fields. Align actual slide type IDs with `playlistTemplateByTypeUid`. |
| Timing and transitions | `ambient_hold_time` and `disable_transition`, including the appropriate type/trait placement. Package 0.1.0 adds the optional `transition` selector for cut/fade/slide transitions; the reviewed application schema lacks it until integrated. Empty selection uses the application's default transition. |
| Custom layouts, when used | Custom-layout, composite-media, and frame definitions; align `customLayoutTypeUid` and `customLayoutFrames`. The adapter reads frame geometry from `<frame UID>_x/y/w/h` and uses fixed fields such as `background_media`. |
| Hotspots, when used | Hotspot geometry, allowed destination links, and parent/child relationships. The current adapter reads `destination` and `hotspot_x/y/w/h` directly; these names are fixed assumptions to preserve or address in adapter work. |

1. Compare the target schema with the definitions needed for the selected
   features. Record missing types/traits, incompatible field values, link targets,
   and ID differences. Schema types for additional templates do not establish
   that those templates are implemented in DsQt.
2. Use the package's `schema.json` as the initial definitions for a new target
   schema, or merge the required definitions into an existing one. From the
   `schema-waffles-dsqt` checkout, run
   `python -B tools/schema_package.py compare <application-schema.json>` for a
   read-only difference report; exit code 2 means review is needed. Attach shared
   traits to the application's platform/event types where appropriate. Configure
   actual locations, platform instances, and allowed events in the target schema.
3. Use [Bridge Blueprint](https://github.com/Unispace365/bridge-blueprint#export-and-import)
   to export/import type groups and referenced traits where appropriate. Check
   all required references. For an empty target without ID collisions, turn off
   **Generate new IDs**. For overlapping definitions, merge deliberately: the
   reviewed importer can regenerate conflicting IDs and does not remap every
   dependent reference. Preserve existing IDs where content depends on them; if
   IDs change, update all schema references and application mappings together.
4. Run native Bridge/Blueprint schema validation and Bridge's existing-content
   validation, then apply the integrated schema to the intended environment using
   the project's deployment process. Author representative records and links,
   then verify that Bridge Sync exposes them with the expected keys and IDs.
5. Complete the runtime wiring below and validate both the selected Waffles
   features and existing content workflows. Keep the schema revision, mappings,
   and adoption instructions with the application so later updates are repeatable.

The package's `interactiveEventTypes` mapping uses **Scheduled Content**. An
existing application such as ECPresenter can retain its own event types and
configure their names instead. The older root schema in `schema-waffles` also
assigns different aspect ratios to two frame IDs shared with the current DsQt
demo. Follow the package's frame migration notes before merging that schema;
the schema comparison tool reports these conflicts. Package checks do not
replace native schema/content or runtime acceptance checks.

### Wire Bridge content into the application

**DsQt provides the adapter; the application owns the wiring.**

1. Run Bridge Sync and confirm that its database and resources match the
   application's `engine.resource.location` and `engine.resource.resource_db`.
   ECPresenter currently sets `engine.bridgesync.launch_bridgesync=false`, so it
   expects synchronization to run separately.
2. Set `platform.id` in `app_settings.toml` to the intended platform record.
   Apply the field, type, event, and frame mappings in `settings/waffles_content.toml`
   as described below. Without that configuration, adapter defaults continue to
   match `schema-downstreamdemo`.
3. Import `Dsqt.Bridge`, create `DsContentLauncherModel`, and assign that object to
   `stage.launcherModel`. ECPresenter's content settings give folders
   `tapAction = "browse"` and playlists `tapAction = "open"`.
4. Supply a `DsContentLauncher` component and handle `openRequested(item)` in
   application code. The stage supplies its required `stage` property and model.
5. Route launcher requests and the stage's `contentRequested(target)` and
   `playlistRequested(target)` signals through one destination handler.

`DsContentLauncherModel` is an exported QML type in `Dsqt.Bridge`. Link
`Dsqt::Bridge`, declare the `Dsqt.Bridge` QML dependency, and use
`import Dsqt.Bridge`. Remove any application-side copy of the adapter and its
CMake `configure_file` workaround when upgrading; ECPresenter now uses the
module directly. Rebuild/install DsQt and reconfigure/rebuild the application.

| Adapter operation | Result and application action |
| --- | --- |
| `navigationFor(target)` | Returns `null`, `{ playlist, slideUid }`, or `{ item }`. Show an application error for an unresolved target. |
| `playlistFor(target)` | Returns a playlist item or `null`; use it when the requested destination must be a playlist. |
| `slidesFor(playlist.record)` | Produces ordered slide descriptors, including `uid`, `typeUid`, `media`, `holdTime`, transitions, raw record, and custom `layout`. |
| `selectPlaylist(item)` | Tracks the chosen interactive presentation. Call after successful opening; ambient playback should not replace the interactive return destination. |

For an asset, pass its title and media descriptor to `stage.openViewer`. Convert
Bridge's `weblink` kind to the viewer's `web` media type. For a playlist or slide,
call `stage.openPlaylist` with `playlistItem`, `slides`, `ambient`, and
`initialIndex`. Resolve a requested slide UID to its current index first.

Search is over loaded menu content and its descendants, not an unrestricted
search of every CMS record. The [content-launcher tour](waffles-tour/content-launcher.html)
details the model contract and schema overrides.

ECPresenter and ProjectCloner both supply `settings/bridgesync.toml`, loaded by
`engine.extra.engine`. The template keeps Bridge connection settings in that
file and launch policy in `engine.toml`. Configure the server, sync directory,
resource database, and platform ID together. If the expected platform is absent,
correct the configuration or connect to the correct Bridge; do not modify the
schema or author duplicate platform content to accommodate the mismatch.

### Presentation controls and slide typography

Playlists open with the controller hidden. Press **Ctrl+Shift+P** during an
interactive presentation to show or hide it. Apps can also call
`stage.showPresentationController()` or `stage.togglePresentationController()`
from their own controls. The controller's Close button ends the playlist.

Playback controls follow stage sizing and optional canvas-fit compensation.
Set authored overrides in `[waffles.sizing.metrics]` or in a custom
`PresentationController.metrics` map. Examples include
`presentationBarWidth`, `presentationCounterFontSize`, and
`presentationNextButtonSize` or `presentationNextIconSize`. The per-button
roles are `Previous`, `Play`, `Next`, and `Close`. The bar scrolls if the
controls cannot all fit at their resolved sizes.

Slide text uses its existing composition sizing by default. To opt in, set
`adjustFontSize: true` on a slide descriptor or on the QML template instance.
The template adds the effective stage font +/− in slide pixels. Its text
keeps the authored scale from the template, including any existing text fit
or elision. Custom templates derived from `DsTemplateFrame` can use
`font.pixelSize: root.authoredFontSize(baseSize)` for each label that should
participate. For a custom particle `textFont` binding, call the same function
when setting its pixel size.

### Stage and launcher sizing

The sizing hierarchy is global defaults → stage → component → named element
metrics. Migrated components are the launcher and its visuals, viewer title and
corner buttons, media controls, media fullscreen controller, and stage launcher
button. Other components retain their existing sizing; see the
[delivery plan](waffles-sizing-plan.md).

`[waffles.theme]` supplies `uiScale = 1`, `fontScale = 1` and
`fontSizeOffset = 0`. Each `DsWaffleStage` owns a `DsSizing` context exposed as
`stage.sizing`. Its `uiScale`, `fontScale` and `fontSizeOffset` initially follow
the global defaults. `[waffles.sizing]` can replace those defaults for stages;
ordinary QML assignments override them independently per stage.

For child contexts, UI/font scales multiply inherited values and font offsets
add. Geometry resolves as `round(authoredSize * effectiveUiScale)`. Fonts resolve
as `max(1, round(max(1, authoredSize * effectiveFontScale + effectiveFontSizeOffset)
* effectiveUiScale))`. Offsets are signed authored logical pixels, before UI
scaling. Invalid nonpositive/nonfinite scale inputs fall back to `1`; nonfinite
offsets fall back to `0`. Round only the final result.

Canvas-fit compensation is optional and defaults off. The host supplies a
positive uniform `canvasScale`; enabling `compensateCanvasScale` divides stage
interface metrics by that factor. Supply only canvas fitting, excluding OS
device pixel ratio and deliberate user zoom. For a fixed-size canvas:

```qml
DsWaffleStage {
    id: stage
    uiScale: 1.1
    fontScale: 1.0
    fontSizeOffset: 2
    canvasScale: Math.min(fit.width / fit.preferredWidth,
                         fit.height / fit.preferredHeight)
    compensateCanvasScale: true
}
```

Here `fit` is the host application's `DsFitView`; this expression assumes its
normal fitting mode. Hosts supporting fit toggles must supply `1` when fitting
is disabled or original-size mode is active. At a fit factor of `0.5`, a 40-unit
control with UI scale `1` resolves to 80 canvas units and displays at 40 window
logical pixels. This does not resize media or authored slide composition.
Allocate enough canvas space for compensated panels. There is no OS display
detection or automatic physical sizing.

### Viewer chrome and stage buttons

`stage.sizingMetrics` (or `[waffles.sizing.metrics]`) supplies named authored
defaults for viewer chrome and the stage launcher-reopen button. A viewer adds
`chromeScale`, `chromeTextScale`, `chromeFontSizeOffset` and `chromeMetrics`.
Their settings defaults come from `[waffles.viewer.chrome]` (`uiScale`,
`textScale`, `fontSizeOffset`, and a `metrics` table). Each control set can add
its own `uiScale`, `textScale`, `fontSizeOffset` and `metrics`. Numeric overrides
must be finite and nonnegative; invalid or absent metrics inherit from the base
context. Use `sizing.metric()` for geometry and `sizing.fontMetric()` for fonts.

```qml
DsWaffleStage {
    sizingMetrics: ({ viewerButtonSize: 44, launcherButtonSize: 88 })
    viewer: Component {
        TitledMediaViewer {
            chromeFontSizeOffset: 2
            chromeMetrics: ({ closeButtonSize: 48, viewerTitleFontSize: 18 })
        }
    }
}
```

Assign a new metrics object when changing overrides. `IconButton` also accepts
`sizing` and its own `metrics` for custom individual buttons. Its `metricPrefix`
selects specific names, e.g. `closeButtonSize` and `closeIconSize`, falling back
to common viewer metrics. Button hit regions follow the resolved dimensions;
minimum targets and glyph padding can require a larger size than requested.

| Named metrics | Authored defaults |
| --- | --- |
| `viewerButtonSize`, `viewerMinimumButtonSize`, `viewerIconSize`, `viewerIconPadding`, `viewerButtonRadius` | `37`, `24`, `16`, `6`, `20` |
| `closeButtonSize`, `fullscreenButtonSize`; `closeIconSize`, `fullscreenIconSize` | Common viewer defaults; media fullscreen controller uses its own defaults below |
| `viewerButtonSpacing` | `-1` shared-edge overlap; supplied overrides must be nonnegative |
| `viewerTitleHeight`, `viewerTitleFontSize`, `viewerTitlePadding`, `viewerTitleVerticalPadding` | `43`, `16`, `20`, `16` |
| `mediaControlsHeight`, `mediaControlsOffset`, `mediaHorizontalPadding`, `mediaVerticalPadding`, `mediaSpacing` | `37`, `40`, `12`, `13`, `8` |
| `mediaButtonSize`, `mediaMinimumButtonSize`, `mediaIconSize` | `24`, `24`, `16` |
| `videoControlsWidth`, `pdfControlsWidth`, `webControlsWidth` | `356`, `268`, `172` minimum requested pill widths |
| `sliderTrackHeight`, `sliderHandleSize`, `mediaSliderHeight`, `mediaSliderPadding`, `scrubberMinimumWidth`, `volumeSliderWidth` | `4`, `12`, `24`, `6`, `24`, `80` |
| `pageCountWidth`, `pageCountFontSize` | `48`, `12` (counter can grow for its text) |
| `launcherButtonSize`, `launcherButtonMinimumSize`, `launcherButtonIconSize`, `launcherButtonPadding`, `launcherButtonRadius` | `80`, `44`, `36`, `12`, `14` |
| `launcherButtonLeftMargin`, `launcherButtonBottomMargin` | `48`, `48` |
| `fullscreenTabSize`, `fullscreenBarWidth`, `fullscreenBarHeight`, `fullscreenBarRadius`, `fullscreenTabRadius` | `30`, `444`, `99`, `20`, `8` |
| `fullscreenButtonSize`, `fullscreenIconSize` within the media fullscreen controller | `24`, `16` |
| `fullscreenPadding`, `fullscreenLeftPadding`, `fullscreenTabGap`, `fullscreenSpacing`, `fullscreenRowSpacing`, `fullscreenTitleHeight` | `10`, `28`, `8`, `8`, `6`, `24` |

Individual media actions accept `<action>ButtonSize` and `<action>IconSize`:
`play`, `loop`, `mute`, `previousPage`, `nextPage`, `resetPdf`, `lockPdf`,
`keyboard`, `back`, `forward`, `reload`, and `lockWeb`.

The title strip and media rows grow with fonts. Corner buttons scroll vertically
in short viewers; media controls scroll horizontally in narrow viewers. Pill
widths grow to accommodate minimum targets (the default web row needs 184 units
with its five buttons and padding). Media opening size, aspect fitting, resize
bounds and fullscreen media geometry retain their existing policy.

`FullscreenController` follows the current viewer's context and can add its own
`uiScale`, `textScale`, `fontSizeOffset` and `metrics`. Existing `barWidth`,
`barHeight`, `tabSize`, `barRadius` and `tabRadius` properties remain resolved
logical pixels. Default bar height grows with its contents; default bar width
is bounded by available parent width while retaining space for window buttons.
Media controls can scroll inside the bar. The host must still provide enough
space for the controller's minimum window-button area. Presentation controllers
and authored presentation text remain a later migration.

### Configure and replace launcher visuals

`DsContentLauncher` owns browsing, search, row activation, scrolling, dragging,
the docked keyboard, close/reopen, and blocking input to underlying content.
Its default header and row are exported as `DsLauncherHeader` and
`DsLauncherRow`; `DsLauncherIcon` supplies the tinted SVG visual.

Appearance defaults come from `app_settings`, under `[waffles.launcher]`.
Load the containing TOML file through `engine.extra.app_settings`, as with the
other Waffles settings. Set values before creating the launcher; restart the
application after editing TOML. Ordinary QML property assignments override them.

| TOML key | Launcher property | Default |
| --- | --- | --- |
| `title` | `title` | `"Content Launcher"` |
| `width`, `height` | `viewerWidth`, `viewerHeight` | `453`, `762` design units |
| `fontFamily` | `fontFamily` | `"Roboto"` |
| `textScale` | `textScale` | `1.0` |
| `uiScale` | `uiScale` | `1.0`, relative to stage sizing |
| `fontSizeOffset` | `fontSizeOffset` | `0`, added to stage font offset |
| `rowHeight` | `rowHeight` | `52` design units, minimum requested row height |
| `metrics` table | `metrics` | Empty map of named authored dimensions/font sizes |
| `contentTabVisible`, `searchTabVisible` | Same names | `true`, `true` |
| `iconDirectory` | `iconDirectory` | Empty: use bundled SVGs |
| `icons` table | `iconOverrides` | Empty map of icon name to URL |

TOML dimensions pass through the launcher's sizing context. Existing QML
properties `viewerWidth`, `viewerHeight` and `rowHeight` remain **resolved logical
pixels**; use `launcher.dp(value)` when assigning authored dimensions to them.
`textScale` multiplies inherited font scaling (minimum local multiplier `0.5`).
Headers and rows grow for text; long labels elide within the available width.
Shared loading/empty-state messages follow the launcher context. The docked
keyboard follows its host width. The bundled Waffles keyboard style also uses
the host's `DsSizing` for typography. Provide enough panel height for results
and the keyboard.

`launcher.metric(name, fallback)` resolves a named geometry override;
`launcher.fontMetric(name, fallback)` resolves a named font override. These and
`launcher.dp()` / `launcher.fontSize()` are also available to replacement visuals.
All values in `metrics` are unscaled authored units. Assign a new metrics object
when changing overrides at runtime so bindings update.

| Named metrics | Defaults |
| --- | --- |
| `horizontalPadding`, `rowSpacing`, `rowVerticalPadding` | `24`, `12`, `16` |
| `rowMinimumHeight` | `rowHeight` setting, otherwise `52` |
| `thumbnailSize`, `leadingIconSize`, `trailingIconSize` | `34`, `20`, `16` |
| `tabMinimumWidth`, `tabMinimumHeight`, `tabIconSize` | `130`, `46`, `22` |
| `closeButtonSize`, `closeIconSize`, `scrollbarWidth` | `44`, `24`, `6` |
| `titleFontSize`, `tabFontSize`, `rowFontSize` | `32`, `16`, `14` |
| `sectionFontSize`, `filterFontSize`, `searchFontSize` | `10`, `13`, `15` |

Tab visibility controls the buttons only. `viewMode`, including its default
`"content"`, and `stage.showLauncher("content" | "search")` remain available.
Hiding a tab does not restrict content or disable that mode.

```toml
[waffles.launcher]
title = "Explore"
width = 520
height = 820
textScale = 1.25
rowHeight = 64
icons.search = "%APP%/data/images/brand/search.svg"

[waffles.launcher.metrics]
closeButtonSize = 52
rowFontSize = 16
horizontalPadding = 28
```

All 19 standard launcher SVGs are bundled with Waffles. Individual icon
overrides take precedence, then `iconDirectory`, then the bundled directory.
A custom directory should contain the complete set; a missing custom asset
does not silently fall back. `iconSource(name)` resolves these sources,
including environment tokens. The stage's separate reopen button uses the
bundled Content icon; override `stage.launcherButtonIcon` with a URL if needed.

For a different design, set `headerComponent` and/or `rowComponent` on the
launcher. Each must create an `Item` with an `implicitHeight`; the launcher
assigns its width and height. Declare the following properties with defaults,
**not `required`**, because the loader supplies bindings after creation:

| Visual | Properties supplied by the launcher | Behavior contract |
| --- | --- | --- |
| Header | `property var launcher: null` | Emit `viewModeRequested(string mode)` with `"content"` or `"search"`. The host retains header dragging. |
| Row | `property var launcher: null`, `property var entry: null`, `property bool selected: false` | Draw the item. The host handles taps for library, current-playlist, and search rows; custom rows need no tap handler. |

These properties are optional for a purely decorative visual. Bindings stay
current when launcher properties or row data change. Guard the initial null
values. Header buttons may handle input to emit mode requests; keep row
visuals free of input-grabbing controls to preserve the host's row gestures.

```qml
DsContentLauncher {
    // stage/model/openRequested are wired as in the standard integration above.
    title: qsTr("Explore")
    textScale: 1.25
    headerComponent: Component {
        DsLauncherHeader {} // Or an Item implementing the header contract above.
    }
    rowComponent: Component {
        Rectangle {
            id: row
            property var launcher: null
            property var entry: null
            property bool selected: false
            function dp(value) { return row.launcher ? row.launcher.dp(value) : DsTheme.dp(value); }
            implicitHeight: Math.max(row.dp(64), label.implicitHeight + row.dp(24))
            color: selected ? DsTheme.selectedSurface : "transparent"
            Text {
                id: label
                anchors.fill: parent
                anchors.margins: row.dp(12)
                text: row.entry ? row.entry.title : ""
                color: row.selected ? DsTheme.selectedSurfaceText : DsTheme.surfaceText
                font.family: row.launcher ? row.launcher.fontFamily : "Roboto"
                font.pixelSize: row.launcher ? row.launcher.fontSize(18) : DsTheme.dp(18)
                verticalAlignment: Text.AlignVCenter
                elide: Text.ElideRight
            }
        }
    }
}
```

Appearance settings do not change the Bridge content contract. Configure
content types, search filters, browse/open policy, and routing in
`waffles_content.toml` and the application adapter.

### Keyboard typography

The search keyboard inherits launcher sizing and the floating keyboard inherits
stage sizing. The floating frame also uses the stage context for its width and
title and close label. The bundled style applies the host's font scale and
signed font offset before scaling the result to the keyboard's actual width.
That width already includes any UI scale and canvas-fit compensation. Keys and
previews fit larger text into their layout, and the word candidate row can grow.

Use `[waffles.keyboard]` for an optional keyboard-wide `textScale` or
`fontSizeOffset`. Set named overrides in `[waffles.keyboard.metrics]`,
`[waffles.sizing.metrics]`, or a keyboard component's `metrics` map. For example:

```toml
[waffles.keyboard.metrics]
keyboardKeyFontSize = 20
keyboardHintFontSize = 14
keyboardPreviewFontSize = 26
keyboardCandidateFontSize = 16
keyboardAlternateFontSize = 20
```

Font values are authored pixels at the default 437-unit keyboard width. The
bundled style also recognizes the roles `Action`, `Mode`, `Locale`,
`FlickPreview`, `PopupCandidate`, `Language`, `Handwriting`, and
`FullScreenInput` in the same `keyboard<Role>FontSize` pattern. For the floating
frame, use `keyboardTitleFontSize`, `keyboardCloseFontSize`, and
`keyboardFloatingWidth`. The E-menu sizing window can preview inherited stage
values and named metrics. Keyboard-specific metrics take precedence.
Third-party Qt Virtual Keyboard styles use their own typography.

## 5. Register templates and handle hotspots

Register the application's QML Components by renderer name, then let the adapter
map configured Bridge type IDs to those Components:

```qml
Component { id: mediaTemplate; DsMediaTemplate {} }
Component { id: customLayoutTemplate; DsCustomLayoutTemplate {} }
Component { id: particleTextTemplate; DsParticleTextTemplate {} }

DsWaffleStage {
    playlistTemplateByTypeUid: contentModel.templateComponents({
        media: mediaTemplate,
        customLayout: customLayoutTemplate,
        particleText: particleTextTemplate
    })
}
```

The `[waffles.content.templates."TYPE_UID"]` tables select `renderer = "media"`
or `"customLayout"`; the existing Particle Text type can select `"particleText"`.
Additional renderer names need a corresponding application
Component. The settings do not load arbitrary QML filenames. Existing applications
can still assign `playlistTemplateByTypeUid` directly.

The Bridge adapter builds layout frames and normalized media rectangles.
`DsCustomLayoutTemplate` uses `[waffles.content.layout].frameUid`, carried in
the adapter's layout descriptor. A specified ID must have authored content on
the slide: a missing frame logs a warning and displays “Layout unavailable,” without
silently substituting a different frame. An empty ID selects the authored frame
closest to the stage aspect ratio. An explicit QML `frameUid` assignment can
override the descriptor. The application still resolves hotspot destinations.

A custom template receives `slide` and may expose separate `active` and `paused`
booleans. Play time-based content only while `active && !paused`, honoring its
autoplay setting. Suspend playback with pause/resume, preserving the current
position; do not use `active = false` to implement pause, because active also
gates input. Templates can emit
`contentRequested(target)` or `playlistRequested(target)`; the playlist viewer
forwards requests only from the active slot to the stage.

The current Waffles path uses the QML component registry. ECPresenter's older
`[playlist.templateMap]` settings are not automatically consumed by that registry.
Do not assume adding a URL to that table registers a Waffles template.

Ambient playlists advance automatically; interactive playlists wait for user
navigation. The controller's `paused` flag stops ambient advancement and is
forwarded to both loaded slide templates. The built-in media and custom-layout
templates pause video and animated images, including layout backgrounds.
Manual navigation, drag/pinch, and hotspots remain available. A slide entered
while paused stays paused. Resume honors autoplay and starts a fresh ambient
hold interval. Web-page scripts and external capture feeds are not controlled
by this media transport contract. Custom templates must implement their own
`paused` behavior. See [playlists and transitions](waffles-tour/playlists.html).

When `stage.showAmbient()` succeeds, the stage suspends foreground video and
animated images until ambient has finished closing, including its wake-gesture
shield. Media that was playing resumes from its paused position or frame; media
already paused or stopped stays that way. Replacing the ambient playlist does
not briefly resume foreground playback. Foreground media that loads while
ambient is open is held until ambient closes. Ambient media itself remains free
to play. A failed ambient creation does not suspend foreground playback.

This uses a separate `playbackSuspended` property, preserving the playlist's
user-controlled `paused` setting. `DsWaffleStage.foregroundPlaybackSuspended`
exposes the current stage state. Stage-created viewers that expose
`playbackSuspended` are bound automatically, including fullscreen viewers.
`DsPlaylistViewer` forwards the property to loaded templates; built-in media
and custom-layout templates forward it to every nested `DsMediaViewer`.
Application-provided templates should expose a `playbackSuspended` boolean
(default `false`) and forward it to their `DsMediaViewer` instances, or implement equivalent
pause-and-restore behavior for their own backend. Do not overwrite the user's
pause setting to implement this temporary suspension. Web-page scripts and
external capture feeds still require an application-specific transport policy.

## 6. Add quick-menu actions and whiteboarding

### Add the standard Waffles menu

Import `Dsqt.Waffles` and place the host above the stage in the visual stack.
The application supplies its stage and ambient-content callback:

```qml
DsWaffleQuickMenu {
    id: quickMenu
    anchors.fill: parent
    stage: waffleStage
    ambientAvailable: contentModel.ready && !!contentModel.currentAmbientPlaylist
    onAmbientRequested: mainView.playAmbient(true)
}
```

The host handles right-click and five-finger activation (including Shift+mouse
simulation), placement, selection forwarding, and closing. It disables activation
while the stage's whiteboard or ambient view is shown. Hidden or disabled hosts
close their menus. `closeMenus()` explicitly closes all menus; `openAt(point)`
opens a menu at a point **local to the host**.

The default order is `presentation_controller`, `whiteboard`, `forward`,
`arrange`, `close_assets`, `gather`, `back`, `asset_browsing`, and `ambient`.
Presentation Controller appears only during an interactive presentation and
toggles the playback bar. Asset Browsing opens the launcher's search view.
Ambient emits `ambientRequested()` for the app to handle.

### Change entries, order, and actions

Set `actionIds` to add, remove, or reorder wedges. Set `actionOverrides` by ID
to replace `iconText`, icons (`iconSource`, or `icon` and `iconPath`),
`available`, or `trigger(position)`. A custom ID needs a callback; an explicit
`available: false` prevents dispatch. Use bindings or replace override objects
when changing them at runtime.

Apps can explicitly include the legacy `content` action to open the launcher's
content view.

```qml
DsWaffleQuickMenu {
    anchors.fill: parent
    stage: waffleStage
    actionIds: ["content", "whiteboard", "help", "ambient"]
    actionOverrides: ({
        content: { iconText: qsTr("Browse") },
        help: {
            iconText: qsTr("Help"),
            iconSource: "qrc:/images/help.svg",
            available: true,
            trigger: position => helpPanel.openAt(waffleStage.mapFromGlobal(position))
        }
    })
    ambientAvailable: true
    onAmbientRequested: mainView.playAmbient(true)
}
```

Here `helpPanel` is an application-defined panel. Callbacks and
`itemSelected(index, position)` receive **global** positions; convert with
`stage.mapFromGlobal(position)` before calling stage methods.
A `trigger` override replaces the standard action's behavior.

### Appearance and activation

Waffles defaults to bundled Roboto at 16 px and `DsTheme.accent`.
Use `metrics: ({quickMenuFontSize: 20})` for larger labels while retaining the shared sizing configuration.
The circular visual wraps to two lines and fits text inside padded wedge bounds;
long labels can shrink or elide. Standard action icons are bundled in Waffles,
and close/selection icons in Core. Applications need no `quick_menu` directory
for the defaults. `config.closeIcon`, `config.closePressedIcon`, and
`config.selectionArrow` override the control icons.

The center close button has a contrasting circular 72 × 72 target, a centered 40 × 40 normal icon,
and a 64 × 64 pressed visual. `DsWaffleQuickMenu` exposes `closeButtonSize`,
`closeIconSize` and `closePressedIconSize`; Core's `DsQuickMenu` also accepts
them through `config`. The target always contains both icon states and does
not depend on image loading. Public close dimensions remain resolved menu-canvas
units; their default bindings use the shared stage sizing context.
`config.closeBackgroundColor` and `config.closeBorderColor` customize the disc;
Waffles defaults follow its theme surface and stroke.

Core's build rejects SVGs that are still Git LFS pointers. Materialize the
checkout's LFS assets before rebuilding. The menu regression tests also decode
the bundled close/selection SVGs and check both mouse and touch closing.

Use `rightClickEnabled` and `touchEnabled` to choose activation methods.
`minimumTouchCount` defaults to 5, `minimumClusterSeparation` to 300,
`clusterSize` to 300, and `triggerTime` to 0.1 seconds; configure these at creation.
`edgeMargin` defaults to 8. `[quickMenu] closeDelay` is in milliseconds:
`0` disables automatic closing, and pointer interaction pauses the countdown.

Set `menuComponent` to change the visual for both mouse and touch. This example
also needs `import Dsqt.Core`:

```qml
menuComponent: Component {
    DsQuickMenu {
        innerRadius: 140
        outerRadius: 260
        startAngle: 20
        closeTimer: 10000
    }
}
```

A completely different visual must be an `Item` centered on its local origin
and expose:

- Properties `model`, `config`, `highlightColor`, and `outerRadius` (placement radius).
- Methods `openMenu(touch)`, `closeMenu()`, `updatePoint(localPoint)`, and `releaseGesture()`.
- Signals `itemSelected(int index, point globalPosition)` and `closed()`.

The host binds model/config/color, forwards input, and unloads the visual after
`closed()`. Emit `closed()` after dismissal completes. The visual owns its hit
areas, underlying-input blocking, and availability checks. `DsQuickMenu`
implements this contract, including label fitting.

### Reuse the pieces independently

**Core** exports `DsQuickMenuHost` for activation/lifetime without Waffles.
Supply `model` entries with `iconText`, optional icons and `available`, plus
`config` and an `onItemSelected` handler.

**Waffles** exports `DsQuickMenuActions` for the standard entry model and
`trigger(index, globalPosition)`. `DsWaffleQuickMenu` combines it with the host;
`actionController` exposes the controller.

Public stage properties are `activeLauncher`, `activePlaylist`, `canNavigate`,
`mediaViewers`, `hasMedia`, and `mediaLayoutPending`. Operations are
`showLauncher(mode, stagePosition)`, `nextSlide()`, `previousSlide()`,
`arrangeMedia()`, `gatherMedia(stagePosition)`, and `closeMedia()`.
Arrange/gather wait for leaving fullscreen before positioning windows.
Closing media preserves the presentation; whiteboard lifecycle is separate.

ECPresenter demonstrates the integrated menu in `qml/MainView.qml`.
Validate animation and interaction against the
[Figma quick-menu motion](https://www.figma.com/design/fjxsTDEKzJ7Xs50BQyptGE/White-Label-Waffles-DD?node-id=454-1302&m=dev).

### Whiteboard lifecycle

Call `stage.openWhiteboard()` to create or reopen the board. It returns the
retained instance when available. `closeWhiteboard()` hides and preserves the
drawing; `closeWhiteboard(true)` clears it. The default toolbar saves a PNG
through a file dialog and reports save errors. A transparent export contains the
drawing, not a screenshot of application content behind it.

The Waffles menu closes before dispatch and disables activation while
`whiteboardShown` is true. ECPresenter retains the drawing and foreground session
under the ambient overlay. Choose reset versus retention deliberately.
For custom toolbars, drawing properties, and save signals, use the
[whiteboard reference](articles/whiteboard.md) and
[whiteboard Figma design](https://www.figma.com/design/fjxsTDEKzJ7Xs50BQyptGE/White-Label-Waffles-DD?node-id=715-1584).

## 7. Implement startup, resume, and idle policy

These are **application responsibilities**. Creating a stage does not configure
an attract loop or remember a user's chosen presentation automatically.
The following workflow describes the ambient/interactive behavior demonstrated
by ECPresenter. Apply the steps your product needs, integrating them with any
existing startup and idle handlers.

1. Wait until the content model is ready and an ambient playlist is available
   before auto-starting it. Honor the application's `autoStartAmbient` setting.
2. When interaction ends idle mode, open the selected interactive playlist,
   falling back to the configured default when necessary.
3. Remember the current slide UID per presentation. Resolve it against refreshed
   slides when reopening; retain an index fallback for removed/reordered content.
4. When returning to idle, close menus and show ambient content over the retained
   foreground session. Reset the foreground only when that is the desired policy.
5. Update current-presentation tracking from `playlistOpened(item, ambient)` so
   launcher selections and hotspot navigation follow the same lifecycle.

`stage.clearForeground()` helps clear stage-owned viewers, drawing, keyboard,
and launcher; it leaves the presentation layer alone. It does not close
separate menu hosts or choose an ambient playlist. Use `quickMenu.closeMenus()`
for explicit dismissal. ECPresenter retains its foreground session under ambient.

Use public stage properties such as `activePlaylist` for integration.
Underscore-prefixed members remain implementation details; the shared menu does
not require application code to inspect them.

## 8. Configure appearance and behavior

### Configure Bridge content types and the application frame

New projects start with **ProjectCloner**, which includes
[settings/waffles_content.toml](../Examples/ClonerSource/settings/waffles_content.toml)
and lists it in `engine.toml`. Existing DsQt projects can copy that file into
their settings directory and append its name to the existing
`[engine.extra].app_settings` array. Preserve other extra settings entries.
This configures the adapter; it does not add Bridge schema definitions, create
content, or automatically instantiate a Waffles stage in a cloned application.

```toml
[engine.extra]
app_settings = ["waffles_settings.toml", "waffles_content.toml"]
```

All values in `waffles_content.toml` live under `waffles.content` in the merged
`app_settings` collection. The starter matches `schema-waffles-dsqt` and uses
the event type `Scheduled Content`. ECPresenter supplies its own copy using
`Connect Wall Event` and `Explore Room Event` for its existing schema.

| Table / key under `waffles.content` | Meaning |
| --- | --- |
| `types."TYPE_UID"` | Registers a Bridge **type ID**, with `kind` (`media`, `folder`, `playlist`, or an app-handled kind), `tapAction` (`open` or `browse`), and optional descriptive `label`. Multiple IDs can share one kind. Labels document the type; filter labels are configured separately. |
| Per-type `mediaField`, `titleFields`, `thumbnailFields` | Override global field defaults for that type. Media descriptors determine image/video/PDF/web behavior. |
| Per-type `playlistMode` | `interactive` or `ambient`; the app passes the resolved item's mode to playlist playback. |
| `unknownTypePolicy` | `hide` limits launcher rows/search matches to entries in `types`; `show` retains legacy behavior. Per-type `launcherVisible = false` hides an explicitly registered type too. |
| `platform` / `events` | Content and ambient/interactive playlist link fields; `events.typeNames` identifies the scheduled event types. Optional `fieldOverrides` retains the adapter's per-type-name content/playlist field overrides. |
| `launcher.filters` | Ordered search buttons with `label`, optional `kinds`, and optional `typeUids`. Both selectors must match when both are supplied; a label-only button clears them. |
| `playback` | Hold-time/transition field keys and `defaultHoldTimeSeconds`. |
| `templates."TYPE_UID"` | Renderer name; custom layouts also declare a `frames` array containing each frame UID and aspect geometry. |
| `layout.frameUid` | The frame this application uses. `t1bv0BSfh7g6` is 16:9 and `nDpUGKOMJHUr` is 80:27 in the current package. Empty enables automatic aspect selection. Verify IDs against the target schema before using them. |

For example, an additional document type can use a different media field:

```toml
[waffles.content.types."YOUR_DOCUMENT_TYPE_UID"]
kind = "media"
mediaField = "document"
titleFields = ["document_title", "record_name"]
thumbnailFields = ["cover_image"]
tapAction = "open"

[waffles.content.layout]
frameUid = "t1bv0BSfh7g6"
```

Replace the placeholder with the application's actual type ID. Registering a
type does not add its records to the menu: platform/event content links still
select the loaded library. Hiding a type only filters launcher rows and search
matches. Playlist slides, composite media, and hotspots remain available to
renderers; the starter need not expose those internal records as launcher rows.

Public adapter properties remain writable from QML. Direct assignments override
their settings-backed defaults; per-type field and tap-action rules are more
specific than the global fallbacks. With no content settings, previous defaults
remain available. The adapter observes settings rebuilds; an already-open playlist
retains its slide descriptors, so reopen it after editing layout configuration.
Native schema and content validation remain separate steps.

### Controller opening position

`waffles.controllerPosition` sets the opening position for fullscreen media,
presentation, and whiteboard controllers (default: `"bottom"`). Override it with
`waffles.fullscreen.controllerPosition`, `waffles.presentation.controllerPosition`,
or `waffles.whiteboard.controllerPosition`.

Values are `top`, `bottom`, `left`, `right`, `top-left`, `top-right`, `bottom-left`,
and `bottom-right`. A single edge centers the controller along that edge. Omitted
or invalid overrides inherit the global value; an invalid global value falls back
to `bottom`. Placement includes the controller's full bar and collapse tab, uses
the existing scaled edge margins, and stays within the available stage bounds.
Each reopen reapplies the configured position; controllers remain draggable while
open. Standalone whiteboards retain their default right-edge placement unless
`controllerPosition` is supplied.

`waffles.controllerCenterBias` moves the controller from its configured opening
position toward the stage center: `0` keeps the normal position, `0.5` moves
halfway, and `1` centers the complete controller. The default is `0` and values
are clamped to `0–1`. Override it independently of position using
`waffles.fullscreen.controllerCenterBias`,
`waffles.presentation.controllerCenterBias`, or
`waffles.whiteboard.controllerCenterBias`; omitted overrides inherit the global
value. Standalone controllers expose `openingCenterBias`, and standalone
whiteboards expose `controllerCenterBias`. Changes take effect on the next open.

### Configure appearance

Load `waffles_settings.toml` through `[engine.extra].app_settings`. Waffles reads
the resulting `app_settings` collection; a separate collection called `waffles`
does not replace this connection.

| Setting or property | Consumer | Purpose / status |
| --- | --- | --- |
| `[waffles.launcher]` | DsQt | Launcher title, dimensions, typography, tab visibility, and icons. |
| `[waffles.theme]` | DsQt | Colors, glass, and `uiScale` for interface controls. |
| `[waffles.viewer]` | DsQt | Viewer size limits, initial dimensions, and open/close animation. |
| `[waffles.fullscreen]` | DsQt | Fullscreen margins and scrim appearance. |
| `[waffles.keyboard]` | DsQt | Keyboard style, locales, and typography overrides for the bundled Waffles style. |
| `[waffles] controlsIdleSeconds` | DsQt | Delay before eligible viewer controls hide; `0` disables. |
| `[waffles.playlist] defaultTransition`, `transitionDuration`, `crossfadeMs` | DsQt | Per-slide transitions and whole-playlist crossfade. |
| `[waffles.playlist] autoStartAmbient` | ECPresenter | Whether the application auto-starts/returns automatically to ambient playback. |
| `[engine] idle_timeout` | Engine, handled by app | Inactivity threshold in seconds. |
| `[quickMenu] closeDelay` | DsQt Core menu | Menu close delay in milliseconds, outside the `waffles` table. |
| Launcher tap policy | Bridge adapter / app | Per-type `tapAction` in `waffles_content.toml`; `drillableKinds` remains the fallback for types without a rule. |
| Fallback slide duration | Bridge adapter | `[waffles.content.playback].defaultHoldTimeSeconds`; positive slide timing takes priority, followed by platform timing. |

Use [theming and settings](waffles-tour/glass-and-theming.html) for detailed
values. Deploy the application's required icons and fonts as well as the QML
modules. Standard media/window controls, launcher and quick-menu icons, and Roboto
are bundled with DsQt; custom overrides and legacy assets may still use `%APP%`.

## 9. Verify the integrated application

### Content state and recovery

Core's `DsMediaViewer` exposes `loadState` (`empty`, `loading`, `ready`, or
`error`), `loading`, `errorString`, `mediaLoaded()`, `mediaFailed(detail)`, and
`retry()`. Retry recreates the backend at the same URL, allowing a missing file
to load after synchronization completes. It does not start Bridge Sync or
change the source record. Diagnostic details go to the log.

Waffles' `DsContentState` supplies the themed loading/empty/error treatment used
by media windows and built-in slide templates. It follows the
[missing-content design](https://www.figma.com/design/fjxsTDEKzJ7Xs50BQyptGE/White-Label-Waffles-DD?node-id=47-1217)
using the bundled document icon, Waffles typography, and a retry action. A custom
renderer can place `DsContentState { anchors.fill: parent; viewer: mediaViewer }`
over its Core media viewer. Leave navigation and relevant hotspots available.

Application resolvers must handle missing destinations. Call
`stage.showContentError(qsTr("Content unavailable"), qsTr("Please choose another item."))`
when a link cannot be resolved. ECPresenter also handles empty presentations and
removed linked slides; a failed request leaves the current presentation running.
The launcher distinguishes loading content, an empty library, and an empty
folder; the folder state offers Go back. A missing explicit layout frame never
silently selects another frame.

### Installed file check

After building and installing the app, run the read-only
[deployment validator](../Tools/ValidateWafflesDeployment.ps1):

```powershell
& C:\dev\DsQt\Tools\ValidateWafflesDeployment.ps1 `
  -BuildDirectory C:\dev\ECPresenter\build\ninja-multi-6.12 `
  -DeployBin C:\dev\ECPresenter\build\ninja-multi-6.12\DEPLOY\Release\bin `
  -Configuration Release
```

Use your own build/deployment paths. `-Features Web,Pdf,Keyboard,Touch` is the
default; list only features required by that application. `-AssetGroups` names
the app's icon directories (defaults: `quick_menu,content_launcher,window`). Legacy
`qml/ux` window controls still use app-provided icons; other window controls bundle
their icons in Waffles. The script
checks deployed Qt versions and x64 binaries against the CMake cache, Canvas2D,
media backends, optional modules, MSVC runtime availability, source/deployed
icons, and standard settings filenames. It warns about missing extra settings
hooks and developer environment overrides. It does not parse every TOML override,
verify static plugin registration, or contact Bridge.

The template and ECPresenter link/import `Dsqt.Touch` when available so the
Core shell's optional touch-debug controls resolve. This is separate from
TouchEngine and does not activate touch filtering. The installed DsQt package
exports its WebEngine/PDF/Virtual Keyboard feature dependencies; consumer entry
points initialize WebEngine conditionally before constructing the application.

Prepare a matching runtime before launching: use the build's Qt version,
compiler, x64 architecture and Debug/Release configuration; verify DLLs and QML
imports, and set any child-process PATH in the same invocation as the launch.
For installed acceptance, remove developer QML/plugin overrides and use the
deployed files. Debug additionally requires the matching non-redistributable
compiler runtime. Do not change the machine-wide PATH.

### Application and device acceptance

| Check | Expected evidence |
| --- | --- |
| Build and deployment | Library and app use the same SDK/configuration; run from the installed package, with Canvas2D and optional feature imports present. |
| Existing application workflows | Startup, content access, navigation, settings, input, idle behavior, and deployment still work after adding Waffles; shared services initialize once. |
| Bridge schema integration, when used | Required definitions are deployed; authored records synchronize with the expected keys, types, frame IDs, and links; existing content remains valid and application mappings match the integrated schema. |
| Content startup | Correct platform/database; nonempty content where expected; startup with missing or delayed content behaves visibly. |
| Navigation | Folder drill-down, search, asset opening, presentation changes, and hotspot links all resolve correctly. |
| Presentations | Interactive navigation and hotspots while paused, media pause/resume without position reset, ambient timing, template registration, slide resume after switching, and content reorder/removal behavior. |
| Touch and menus | Five-touch/right-click activation, disabled actions, coordinate mapping, close timing, and physical target sizes on the actual display. |
| Whiteboard | Concurrent strokes, history, close/reopen, PNG save failure/success, transparent export, and idle reset. |
| Media and focus | Video/audio, PDF page/reset/lock, web input, keyboard focus, fullscreen, and capture-device disconnect/retry where used. |
| Lifecycle | Repeated interactive/ambient transitions leave no stale windows, drawing, menus, or keyboards. |
| Graphics and design | Working GPU rendering, stable memory/frame timing, correct colors, and agreement with the Figma design. |

Use QML tooling and behavior tests for the paths you change. A passing test run
with “No QRhi found” does not validate Canvas2D/Canvas Painter appearance or GPU
performance. Record software checks and physical-device acceptance separately.

## Troubleshooting and remaining limitations

| Symptom | First checks |
| --- | --- |
| `QtCanvas2D` or CanvasPainter missing | SDK is 6.12+ with the module installed; rebuild/reinstall DsQt and check deployed QML imports. |
| DsQt types unavailable or stale | Installed library matches the app build; static plugins and import paths are present; new QML files are listed in `QML_FILES`. |
| Empty launcher | Bridge Sync is running; configured settings filename exists; database path, platform ID, schema fields, and adapter `ready` state are correct. |
| Custom layout uses the basic media template | Actual slide `typeUid` matches `playlistTemplateByTypeUid`; adapter frame/layout configuration matches the schema. |
| Hotspot does nothing | Destination exists and both navigation signals are connected to the application resolver. |
| Menu has missing icons | Rebuild/install Core and Waffles for bundled defaults; verify any custom icon URLs in overrides/config. |
| Settings seem ignored | File is merged into `app_settings`; property reads use the right prefix; the setting is actually wired in code. |
| Web viewer is unavailable or blank | WebEngine module, initialization, deployed resources, and chosen graphics backend have been validated together. |

Additional template families and the proposed new schema demonstration app are
on hold. Application-schema adoption and device acceptance remain delivery work.
Consult the reconciled [backlog](waffles-backlog.md) for ownership and status. Use the
[Source Tour](waffles-tour/index.html) for deeper component details and the
[installer guide](articles/installer_guide.md) for packaging.

## Fluid particles and Particle Text

`DsFluidParticleField` is a reusable native Qt Quick item. A periodic 2D fluid grid
uses semi-Lagrangian velocity advection and pressure projection; particles follow
the field. Batched scene-graph geometry renders small, colored particles. The
solver has no per-particle QML objects or JavaScript updates and uses Qt Quick's
default hardware backend. Stop `running` to freeze progress. Hidden/minimized
windows stop the simulation clock automatically.

`DsParticleBackground` uses `DsShaderParticleField`, a separate GPU renderer.
Static seed buffers are uploaded on creation and changes to count or item size; each frame
updates time and appearance uniforms. Seeds fill one connected 3D volume, weighted toward periodic currents with a populated background;
shader advection and domain warping gather particles into dense curling currents
with wisps between them. The overscanned domain recirculates continuously, with
boundary fades hiding individual particle recycling. Indexed quads use four
vertices and six 16-bit indices per particle, reducing repeated vertex work.
A fixed camera projects near/far movement with perspective, particle-size changes,
and distance shading. The fragment shader keeps the individual specks small.
This is procedural murmuration motion, rather than a neighbour-based boids or
physical fluid simulation. Qt Shader Tools
compiles the shaders for Qt Quick's hardware backends. A software backend displays
only the flat base. Hidden/minimized windows and `running: false` freeze the clock.

`DsParticleBackground` reads `[waffles.particles]` from app settings:
`backgroundColor`, `colors` (a list of QColor strings), `particleCount`,
`particleSize` (stage design pixels), `flowSpeed`, `brightness`, and
`colorTransitionSeconds`, `depthStrength`, and `swarmScale`. Defaults are 450,000
particles, size 1.2, speed 0.12, brightness 1.0, eight seconds per colour step,
depth strength 1.35, and swarm scale 1.15. `flowSpeed` controls collective travel
and local motion: 0 freezes it, 0.12 is the slow default, 0.25 is quarter speed,
and 1.0 is the original pace. The range is 0–4 and non-finite values
are ignored. Colour-transition timing is independent. `depthStrength` (0–2) controls perspective and distance shading;
zero gives an orthographic view. `swarmScale` (0.25–2.5) controls flow-structure
size. Counts clamp to 100–1,000,000;
transition times clamp to 0.05–3,600 seconds. Invalid/empty palettes use white.
Periodic material colours travel with the deforming volume, keeping moving regions
coherent through the connected currents and smooth transitions through the
palette in list order. Colour timing is independent of motion speed. A single
colour stays constant. `animated: false` hides/stops particles and preserves the
flat base. Particle Text uses the same `DsShaderParticleField` renderer, palette,
particle size, speed and depth settings. Gathering and release curve along the
native current before settling into filled, crisp glyphs.

`DsParticleTextTemplate` forms text in an opaque particle field and reads
`slide.record.particle_text`. Register its Component against the application's
Particle Text type ID; the downstream-demo type is `ScCWZMV8UNbx`.
Appearance comes from `[waffles.particles]`. Settings under
`[waffles.particleText]` include `textColor`, `fontFamily`, `fontPixelSize` (maximum size),
`formationDelaySeconds` (0), `formationSeconds`,
`dissolveSeconds`, `dissolveLeadSeconds`, `solidFillEnabled` (true),
`solidFillStart` (0.75), `solidFillEnd` (1.0), and `particleDensity` (1.0). Properties can override settings
per instance. Text wraps and shrinks to fit. Shaped glyph clusters preserve
ligatures/combining marks. By default, a display-resolution glyph mask fades in
between 75% and 100% of each letter's formation, with the recruited particles
fading out by the same amount. Set `solidFillEnabled = false` to keep the letters
made of particles throughout their hold. The thresholds are fractions of each
letter's progress, clamped to 0-1; reversed values are used in ascending order,
and equal values switch instantly. Non-finite values are ignored. These settings
can change while paused without restarting formation, the flow clock or recruitment.
They do not change the formation deadline or dissolve duration. Formation borrows existing seeds from
near the letters. The budget is 1.25 times `particleDensity` times glyph ink area
divided by particle size squared, capped at 65,536 and half the field for very
small particle counts. `particleDensity` is a letter-only multiplier: 0.5 recruits
half the particles, 2 doubles them, and 4 quadruples them until a cap is reached.
The range is 0.1-16; non-finite values are ignored. Changing density rebuilds
recruitment once, including while paused, without restarting formation or the
flow clock. It does not increase total field count or alter sprite size. It is
independent of field density above that safety limit. The remaining seeds retain
their native paths, palette, size and clock throughout formation and hold. Only
borrowed seeds gather and dissolve; no second particle population is spawned.
Each recruited seed receives a destination from spatially stratified glyph ink.
Small regions receive slightly randomized points inside the outline, including
subpixel positions at high densities. Balanced spatial matching pairs nearby
borrowers and destinations without reusing a small set of landing points. Thin
strokes and counters retain their shaped outlines. Target generation and matching
run only when recruitment changes; gathering and release retain the native GPU current.
`textParticleBudget` and `recruitedParticleCount` expose the budget and active
assignment count on `DsShaderParticleField`; `meanRecruitmentDistance` reports
the average pickup-to-target distance in design pixels. Recruitment runs once when geometry
changes in C++; per-frame flow and gathering remain on the GPU.

Particle setup reuses deterministic seed data (at most one million four-float
seeds, about 16 MB), up to 64 MiB of prepared glyph payloads and up to 16 MiB
of destination templates. Layout/destination caches also have entry limits and
use least-recently-used eviction. Live fields retain their own referenced data;
transient copies and GPU geometry are additional to these CPU cache budgets.
Keys include text, font, text colour, item dimensions, device pixel ratio and
font-database generation; destination keys also include the glyph and effective
quota. Font-database changes invalidate cached text data. The caches are
process-local and synchronized; graphics resources are not shared across windows.

Nearby particle selection and spatial matching always use the current flow.
Existing meshes are reused when only recruitment changes, updating old/new
borrower targets rather than regenerating the full field. `form()` refreshes
random letter timings while reusing prepared outlines/masks. `setupStatistics()`
reports layout/seed/destination hits, stage timings, mesh reuse and cache payload
sizes for diagnostics. `clearSetupCaches()` clears shared CPU entries; active
fields keep their referenced data until the next invalidation or activation.

Set `DsWaffleStage.particleBackground` to the background component and bind that
component's `suspended` to the stage's `particleBackgroundSuspended`. With
`DsParticleBackground`, the stage leases the actual persistent field and its
isolated render layer to one Particle Text instance at a time. Its visual parent
moves into the template while object ownership stays with the background; after
the letters dissolve, the same field returns home. Motion/palette clocks and
native particle buffers remain intact. Entry and close do not fade that shared
field to black. The template stays opaque while releasing its letters.
Consecutive Particle Text slides in one playlist reuse the renderer, dissolve
old letters, and form the latest requested text. Other incoming templates retain
their normal transitions. Idle dismissal waits for release and the wake gesture.
Standalone Particle Text also works without a stage; stages with a custom
background that lacks shared-field support retain the clock-handoff fallback.

`formationDelaySeconds` adds a flow-only wait before the random letter timing
begins. It defaults to 0 and clamps to 0-300 seconds; direct C++ non-finite
values are ignored (the template normalizes non-finite settings to 0). No
particles gather and no solid glyph mask appears during the wait. The wait is
captured when `form()` runs, so changing this setting affects the next activation.
Pause, playback suspension and hidden/minimized playback freeze the wait. A
flow-clock handoff does not consume the remaining wait. Navigating away during
the wait cancels it immediately, without a letter dissolve.

Every activation randomizes glyph start/completion times. `formationSeconds`
is the entire message's gathering duration after the delay, never multiplied by
character count. Pause and playback suspension freeze progress. Ambient hold
reserves at least delay plus formation plus the configured lead. A positive `dissolveLeadSeconds` starts release that
many seconds before scheduled advancement; zero waits for exit/navigation.

Playlist templates may optionally implement `beginExit()` returning remaining
exit milliseconds, `remainingSeconds` for ambient timing (-1 for manual/paused),
and `minimumHoldSeconds`. `DsPlaylistViewer` reveals the incoming slide
immediately and retains an outgoing template for at least its requested exit
time, crossfading it on top. Particle Text therefore dissolves into its own
fluid scene while the next slide appears. Its background is opaque while active;
the entire outgoing layer fades during transition. Rapid navigation completes
the old handoff before starting the next one. Templates without these optional
hooks retain their existing transition and hold behavior.

Particle text is implemented independently from the canonical CMS package:
registering it does not add fields/types to a deployed Bridge schema.

Consuming applications must use a DsQt build containing these components. An
older registry package cannot supply newly added QML types; publish a matching
package before switching an application from a local development prefix back
to a registry preset.


## Figma template renderers and particle media

The Waffles module supplies `DsGalleryGridTemplate`, `DsCarouselTemplate`,
`DsBaseballCardsTemplate`, `DsCaseStudyTemplate`, `DsAgendaTemplate`,
`DsCollectionsTemplate`, `DsMessageTemplate`, and `DsLogoMediaTemplate`.
Register Components by renderer name in `DsContentLauncherModel.templateComponents()`;
map schema type IDs in `[waffles.content.templates."TYPE_UID"]`. Type IDs stay in the
application settings, not the renderer implementation. Existing Media, Custom Layout
and Particle Text registrations continue to work.

`slidesFor()` adds a `templateData` descriptor containing the header, ordered `items`,
and, for Case Study, independent `cards` and `mediaItems` arrays. Each entry carries
its UID, title, raw record, media descriptor, local thumbnail, destination, and optional
`assets`. Configure `slots = { items = "SLOT_UID" }` (or `cards`, `collections`, and
`media` as appropriate); `assetSlot` selects nested supporting media. This keeps
record-slot resolution in the Bridge adapter and all visuals independent of Bridge.

All new renderers honor `active`, `paused`, and `playbackSuspended`.
`DsPlaylistViewer` supplies the optional `stage` context and routes `mediaRequested`
through the stage to existing floating media viewers. `contentRequested` continues
through the application's destination resolver. Collections group the viewers they
open, allowing the collection close control to close that group.

The shared frame, cards, media tiles and asset panel use the Waffles theme. Template
fonts can be configured with `[waffles.templates] fontFamily = "Roboto"`.
Missing renderers still use the application's fallback component.

### Particle images and live video

Set the Logo / Media record's `effect` to `particles`. `DsParticleMedia` captures its
media surface into a bounded GPU texture and `DsParticleMediaField` samples that
texture in a scene-graph shader. It does not read decoded video frames back to the CPU
or move individual particles in JavaScript. Geometry changes only when density changes.
Static images form into a solid image; video remains a moving particle representation.
Navigation triggers dissolution while the incoming slide appears.

```toml
[waffles.particleMedia]
particleCount = 135000
particleSize = 0.8
flockStrength = 1.0
formationSeconds = 2.5
dissolveSeconds = 1.5
dissolveLeadSeconds = 1.5
```

`particleCount` is clamped to 1–1,000,000. `particleSize` is a relative diameter in
reference units at the 616-pixel preview width (range 0.1–8); it scales with the media
surface. `flockStrength` ranges from 0 (faithful placement) to 1 (full flock motion).
These settings are independent of background particles and Particle Text. The source
texture is capped at 2048 pixels per dimension. Playback/animation suspension retains
the media position and particle phase. GPU rendering requires a hardware scene-graph
backend; software-backend tests cover the non-rendering contract separately.

### Per-stage quick-menu sizing

`DsWaffleQuickMenu.sizing` inherits `stage.sizing`, including optional canvas-fit
compensation. Local `uiScale`, `textScale`, `fontSizeOffset`, and `metrics` come
from `[waffles.quickMenu]` and `[waffles.quickMenu.metrics]`. The hierarchy is
stage defaults → menu adjustments → named metrics / action overrides. Core
receives resolved dimensions and has no Waffles dependency.

Named metrics (authored pixels) include `quickMenuInnerRadius` (125),
`quickMenuOuterRadius` (230), `quickMenuMinimumRingWidth` (105),
`quickMenuCloseClearance` (12), `quickMenuIconSize` (28), `quickMenuFontSize` (16),
`quickMenuMinimumFontSize` (8), `quickMenuLabelInset` (6), `quickMenuLabelSpacing`
(4), `quickMenuArrowSize` (24), `quickMenuBorderWidth` (4),
`quickMenuHighlightWidth` (8), `quickMenuHighlightInset` (2),
`quickMenuPaintPadding` (24), `quickMenuCloseBorderWidth` (1),
`quickMenuCloseButtonSize` (72), `quickMenuCloseIconSize` (40),
`quickMenuClosePressedIconSize` (64), `quickMenuEdgeMargin` (8),
`quickMenuClusterSeparation` (300), and `quickMenuClusterSize` (300).
Radii are minimum requests: the hole grows to clear the close control, and the
ring grows for icons and typography. Long labels can still fit or elide within
wedge bounds. A menu larger than its host is centered; it is not silently shrunk.
Cluster count and hold time remain independent of sizing.

For individual actions, `actionOverrides: ({content: {iconWidth: 36,
iconHeight: 32, fontSize: 20}})` supplies authored dimensions, resolved once
through the same menu context. `closeButtonSize`, `closeIconSize`, and
`closePressedIconSize` remain resolved public properties for compatibility;
prefer named metrics for new authored-unit overrides.

### Sizing debug window in the E menu

Apps connect a stage explicitly; Core keeps the Waffles module optional:

```qml
DsAppBase {
    sizingDebugView: Component {
        DsSizingDebugWindow { stage: waffleStage }
    }
    DsWaffleStage { id: waffleStage }
}
```

Press **E → Tools → Waffles Sizing**. The independent window previews stage UI
scale, font scale, signed font size offset, canvas-fit compensation, and named
element metrics. It shows the current host fit factor and effective scale.
The debug controls use ordinary window sizing so stage compensation cannot make
them unusable. Changes live in `stage.sizing.debugOverrides`, persist when the
window is closed, and are session-only. **Reset stage preview** clears them and
restores the original bindings; it does not write TOML files. Component-local
metrics retain their normal precedence over inherited stage metrics. OS-based
automatic sizing remains excluded.
