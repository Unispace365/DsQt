cmake_minimum_required(VERSION 3.29)

# A pointer file is valid resource input to rcc but cannot render as an SVG.
file(GLOB_RECURSE _core_svg_assets CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/res/*.svg")
foreach(_asset IN LISTS _core_svg_assets)
    file(STRINGS "${_asset}" _first_line LIMIT_COUNT 1)
    if(_first_line STREQUAL "version https://git-lfs.github.com/spec/v1")
        message(FATAL_ERROR "Git LFS asset is not materialized: ${_asset}. Run git lfs pull before building DsQt.")
    endif()
endforeach()

configure_file(
    ${CMAKE_CURRENT_SOURCE_DIR}/core/dsVersion.h.in
    ${CMAKE_CURRENT_BINARY_DIR}/core/dsVersion.h
)

# DsQuickMenuSegment uses the Qt 6.12 Canvas2D QML technology preview.
find_package(Qt6 6.12 REQUIRED COMPONENTS CanvasPainter ShaderTools)
qt_standard_project_setup(REQUIRES 6.12)

add_library(Core)
add_library(Dsqt::Core ALIAS Core)

qt_add_qml_module(Core
    PLUGIN_TARGET DsqtCoreplugin
    URI Dsqt.Core
    VERSION 1.0
    OUTPUT_TARGETS CoreTargets
    QML_FILES
        qml/ui/DsMouseTouchOverlay.qml
        qml/ui/DsQuickMenuHost.qml
        qml/ui/DsQuickMenuTouchHost.qml
        #qml/bridge/DsBridgeQueryControls.qml
        qml/DsAppBase.qml
        qml/DsAppMenuBar.qml
        qml/DsAppMenuItem.qml
        qml/DsCrossFadingLoader.qml
        qml/DsFitView.qml
        qml/DsLoader.qml
        qml/DsMultiEffect.qml
        qml/DsShortcut.qml
        qml/DsScaleLoader.qml
        qml/DsTextFileViewer.qml
        qml/ui/DsAnimateOnOffItem.qml
        qml/ui/DsMediaViewer.qml
        qml/ui/DsPlaylistView.qml
        qml/ui/DsQuickMenu.qml
        qml/ui/DsQuickMenuSegment.qml

    SOURCES
        core/dsEnvironment.cpp core/dsEnvironment.h
        core/dsFontManager.h core/dsFontManager.cpp
        core/dsGuiApplication.cpp core/dsGuiApplication.h
        core/dsQmlApplicationEngine.cpp core/dsQmlApplicationEngine.h
        core/dsQmlEditableSource.h
        core/dsQmlEnvironment.h core/dsQmlEnvironment.cpp
        core/dsQmlIdle.h core/dsQmlIdle.cpp
        core/dsQmlIdlePreventer.h core/dsQmlIdlePreventer.cpp
        core/dsQmlObj.h core/dsQmlObj.cpp
        core/dsQmlPathHelper.h
        core/dsQmlTextMeasurer.h
        core/dsReloadUrlInterceptor.h core/dsReloadUrlInterceptor.cpp
        core/dsToolWindow.h core/dsToolWindow.cpp
        model/dsContentModel.cpp model/dsContentModel.h
        model/dsQmlTextFileModel.cpp model/dsQmlTextFileModel.h
        model/dsResource.cpp model/dsResource.h
        model/qJsonModel.cpp model/qJsonModel.h
        network/dsNodeWatcher.cpp network/dsNodeWatcher.h
        settings/dsSettings.cpp settings/dsSettings.h
        settings/dsSettingsFile.cpp settings/dsSettingsFile.h
        settings/dsSettingsTreeModel.cpp settings/dsSettingsTreeModel.h
        settings/dsSettingsUtils.h
        settings/dsSettingsViewerWidget.cpp settings/dsSettingsViewerWidget.h
        settings/dsTomlEditor.cpp settings/dsTomlEditor.h
        settings/dsQmlSettingsProxy.cpp settings/dsQmlSettingsProxy.h
        settings/dsQmlSettingsViewerHelper.cpp settings/dsQmlSettingsViewerHelper.h
        ui/dsQmlMouseTouch.h ui/dsQmlMouseTouch.cpp
        ui/dsQmlClock.h ui/dsQmlClock.cpp
        ui/dsQmlClusterManager.h ui/dsQmlClusterManager.cpp
        ui/dsQmlClusterView.h ui/dsQmlClusterView.cpp
        ui/dsQmlFpsMonitor.h ui/dsQmlFpsMonitor.cpp
        ui/dsQmlShortcutManager.h ui/dsQmlShortcutManager.cpp
        ui/dsQmlTouchCluster.h ui/dsQmlTouchCluster.cpp
        utility/dsFileMetaData.cpp utility/dsFileMetaData.h
        utility/dsStringUtils.cpp utility/dsStringUtils.h
        utility/dsUrlImageLoader.cpp utility/dsUrlImageLoader.h
        utility/WindowHelper.h

    #DEPENDENCIES
    #     QtQuick
    #     Dsqtplugin
    
    RESOURCES
        res/quick_menu/close.svg
        res/quick_menu/close_pressed.svg
        res/quick_menu/quickMenuSelectionArrowwt.svg
        # Bundled Qt Virtual Keyboard "waffles" style — listed as INDIVIDUAL files, NOT via a .qrc.
        # A .qrc compiles to a separate resource object whose initializer the linker dead-strips
        # from this STATIC lib (so the style was missing at runtime → VK fell back to "default").
        # Individual files merge into the module's QML resource, which is always linked via the
        # module registration. These land at qrc:/qt/qml/Dsqt/Core/res/QtQuick/VirtualKeyboard/
        # Styles/waffles/...; DsQmlApplicationEngine adds qrc:/qt/qml/Dsqt/Core/res to the import
        # path and QT_VIRTUALKEYBOARD_STYLE=waffles selects it.
        res/QtQuick/VirtualKeyboard/Styles/waffles/style.qml
        res/QtQuick/VirtualKeyboard/Styles/waffles/images/backspace-fff.svg
        res/QtQuick/VirtualKeyboard/Styles/waffles/images/check-fff.svg
        res/QtQuick/VirtualKeyboard/Styles/waffles/images/enter-fff.svg
        res/QtQuick/VirtualKeyboard/Styles/waffles/images/globe-fff.svg
        res/QtQuick/VirtualKeyboard/Styles/waffles/images/handwriting-fff.svg
        res/QtQuick/VirtualKeyboard/Styles/waffles/images/hidekeyboard-fff.svg
        res/QtQuick/VirtualKeyboard/Styles/waffles/images/search-fff.svg
        res/QtQuick/VirtualKeyboard/Styles/waffles/images/selectionhandle-bottom.svg
        res/QtQuick/VirtualKeyboard/Styles/waffles/images/settings-fff.svg
        res/QtQuick/VirtualKeyboard/Styles/waffles/images/shift-fff.svg
        res/QtQuick/VirtualKeyboard/Styles/waffles/images/textmode-fff.svg
        res/data.qrc

        QML_FILES
        SOURCES core/dsQmlAppHost.h core/dsQmlAppHost.cpp
)

# qsb tracks shader changes and generates all of Qt Quick's usual RHI variants.
qt_add_shaders(Core "dsqt_core_effects"
    PREFIX
        "/dsqt/core"
    FILES
        shaders/dsMultiEffect.frag
)

# Keep the shader in the QML module resource too. The generated plugin retains
# that resource when consumers link the installed static Core archives.
qt_target_qml_sources(Core
    RESOURCES
        "${CMAKE_CURRENT_BINARY_DIR}/.qsb/shaders/dsMultiEffect.frag.qsb"
)

# Settings viewer schema for the settings this module reads (see
# SettingsFile::librarySchemaPaths): served at :/qt/qml/Dsqt/Core/schema/.
qt_target_qml_sources(Core
    RESOURCES
        schema/engine.schema.toml
        schema/configuration.schema.toml
)
set(CoreTargets ${CoreTargets} PARENT_SCOPE)

target_link_libraries(Core PUBLIC 
    Qt6::Core 
    Qt6::Quick 
    Qt6::Gui 
    Qt6::Qml 
    Qt6::Widgets
    DsqtCoreplugin
    $<$<PLATFORM_ID:Windows>:user32> # For WindowHelper
)

target_include_directories(Core
    PUBLIC
        # During build: use source-tree headers
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
        # Generated headers (dsVersion.h)
        $<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}>
        # Subdirectories needed for Qt's metatype system to find headers
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/core>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/model>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/network>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/settings>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/ui>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/utility>
        # After installation: use installed location
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
)

target_link_libraries(Core PRIVATE tomlplusplus::tomlplusplus Qt6::GuiPrivate)


# Prefix the installed library file so it cannot collide with another port in
# vcpkg's shared prefix. The CMake target name and the Dsqt:: alias are
# unchanged, so consumer code is unaffected.
# NOTE: the QML plugin target must NOT use OUTPUT_NAME -- Qt writes the plugin
# target name into the generated qmldir. It is renamed via PLUGIN_TARGET in
# qt_add_qml_module() instead.
set_target_properties(Core PROPERTIES OUTPUT_NAME DsqtCore)

# ----------------------------------------------------------------------
# Installation rules (headers only - target install is in main CMakeLists.txt)
# ----------------------------------

include(GNUInstallDirs)

# Install public header files
install(DIRECTORY .
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
    FILES_MATCHING
        PATTERN "*.h" 
        PATTERN "*.hpp"
    # Optional: exclude internal/private headers if needed
    # PATTERN "internal/*" EXCLUDE
)

# NOTE: We intentionally do NOT install toml++ headers into the Dsqt install
# prefix. With find_package(tomlplusplus CONFIG), tomlplusplus_SOURCE_DIR is
# empty, so the old install() block was silently doing nothing anyway.
# Downstream consumers are instead expected to locate tomlplusplus themselves,
# which DsqtConfig.cmake handles via find_dependency(tomlplusplus). This keeps
# the build and install sides of the toml++ ABI consistent (critical: if the
# vcpkg port is dynamic, its headers mark symbols __declspec(dllimport), and
# both Dsqt and the consumer must see the same config to avoid LNK4217/LNK2019).
