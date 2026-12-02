cmake_minimum_required(VERSION 3.21)

project(KettlePlayer
    VERSION 0.1.1
    DESCRIPTION "A media player for Linux with PotPlayer-style controls"
    LANGUAGES CXX)

# ---- Options ----------------------------------------------------------------
option(KP_BUILD_TESTS "Build unit tests" ON)
# Test-only hooks driven by KP_* environment variables (scripted commands, key
# presses, snapshots, API/binary overrides). Never in release builds.
option(KP_DEV_HOOKS "Build test-only KP_* environment hooks" OFF)

# ---- C++ standard -----------------------------------------------------------
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE RelWithDebInfo CACHE STRING "" FORCE)
endif()

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

# ---- Dependencies -----------------------------------------------------------
find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets OpenGL OpenGLWidgets DBus Network)

find_package(PkgConfig REQUIRED)
pkg_check_modules(MPV REQUIRED IMPORTED_TARGET mpv)

qt_standard_project_setup()

# ---- Core library (everything except main, so tests can link it) ------------
add_library(kettle_core STATIC
    src/app/CommandLine.cpp
    src/app/CommandDispatcher.cpp
    src/app/ConfigStore.cpp
    src/app/FolderScan.cpp
    src/app/PlaylistOps.cpp
    src/app/MouseActions.cpp
    src/app/NaturalCompare.cpp
    src/app/EndAction.cpp
    src/subs/SubtitleSearch.cpp
    src/subs/OpenSubtitlesClient.cpp
    src/subs/SrtCues.cpp
    src/subs/WhisperModels.cpp
    src/subs/WhisperService.cpp
    src/engine/MpvWidget.cpp
    src/engine/PlayerController.cpp
    src/engine/Thumbnailer.cpp
    src/ui/MainWindow.cpp
    src/ui/PlaylistPanel.cpp
    src/ui/PreferencesDialog.cpp
    src/ui/ControlPanel.cpp
    src/ui/Theme.cpp
    src/ui/Osd.cpp
    src/ui/IdleScreen.cpp
    src/ui/ThumbnailPopup.cpp
    src/ui/SubtitleDownloadDialog.cpp
    src/ui/Glyphs.cpp
    src/ui/GlyphButton.cpp
    src/ui/SeekBar.cpp
    src/ui/VolumeBar.cpp
    src/ui/TitleBar.cpp
    src/ui/BottomPanel.cpp
    src/input/Hotkeys.cpp
    src/input/KeymapDefault.cpp
    src/platform/Mpris.cpp
    src/platform/SingleInstance.cpp
    src/platform/Trash.cpp
    src/platform/ScreenSaverInhibitor.cpp
)

target_include_directories(kettle_core PUBLIC src)

target_link_libraries(kettle_core PUBLIC
    Qt6::Core Qt6::Gui Qt6::Widgets Qt6::OpenGL Qt6::OpenGLWidgets Qt6::DBus Qt6::Network
    PkgConfig::MPV
)

if(KP_DEV_HOOKS)
    target_compile_definitions(kettle_core PUBLIC KP_DEV_HOOKS=1)
endif()
target_compile_definitions(kettle_core PUBLIC
    KP_VERSION="${PROJECT_VERSION}"
)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(kettle_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

# ---- Executable -------------------------------------------------------------
qt_add_executable(kettleplayer src/main.cpp)
target_link_libraries(kettleplayer PRIVATE kettle_core)
set_target_properties(kettleplayer PROPERTIES WIN32_EXECUTABLE OFF)

# App icon (window icon via resources; hicolor theme for launchers/taskbars)
set(KP_ICON_SIZES 16 24 32 48 64 128 256)
set(KP_ICON_FILES "")
foreach(sz IN LISTS KP_ICON_SIZES)
    list(APPEND KP_ICON_FILES "packaging/icons/hicolor/${sz}x${sz}/apps/kettleplayer.png")
endforeach()
qt_add_resources(kettleplayer "appicons" PREFIX "/icons" BASE "packaging/icons/hicolor"
    FILES ${KP_ICON_FILES})
# First-run intro sound; copied to the data folder so it can sit in the playlist.
qt_add_resources(kettleplayer "sounds" PREFIX "/sounds" BASE "resources/sounds"
    FILES resources/sounds/kettleplayer.mp3)

install(TARGETS kettleplayer RUNTIME DESTINATION bin)
install(FILES packaging/io.github.NikosTsiligaridis.KettlePlayer.desktop DESTINATION share/applications)
install(FILES packaging/io.github.NikosTsiligaridis.KettlePlayer.metainfo.xml DESTINATION share/metainfo)
# Outside /usr and /app (Flatpak), e.g. a per-user install into ~/.local, the
# launcher names the program by its full path: KDE's session PATH has no
# ~/.local/bin, so "Exec=kettleplayer" can't be found from the app menu.
install(CODE [[
    if(NOT CMAKE_INSTALL_PREFIX MATCHES "^/(usr|app)/?$")
        set(_kp_desktop "$ENV{DESTDIR}${CMAKE_INSTALL_PREFIX}/share/applications/io.github.NikosTsiligaridis.KettlePlayer.desktop")
        file(READ "${_kp_desktop}" _kp_text)
        string(REPLACE "Exec=kettleplayer " "Exec=${CMAKE_INSTALL_PREFIX}/bin/kettleplayer " _kp_text "${_kp_text}")
        file(WRITE "${_kp_desktop}" "${_kp_text}")
    endif()
]])
install(DIRECTORY packaging/icons/hicolor DESTINATION share/icons)

# ---- Tools ------------------------------------------------------------------
# kp-render-probe: headless libmpv→OpenGL render of one frame to PNG (verifies
# rendering without a visible window/compositor; used in render regression checks).
option(KP_BUILD_TOOLS "Build developer tools" ON)
if(KP_BUILD_TOOLS)
    qt_add_executable(kp-render-probe tools/render_probe.cpp)
    target_link_libraries(kp-render-probe PRIVATE Qt6::Gui Qt6::OpenGL PkgConfig::MPV)
    qt_add_executable(kp-svg-render tools/svg_render.cpp)
    target_link_libraries(kp-svg-render PRIVATE Qt6::Gui)
endif()

# ---- Tests ------------------------------------------------------------------
if(KP_BUILD_TESTS)
    enable_testing()
    find_package(Qt6 QUIET COMPONENTS Test)
    if(Qt6Test_FOUND)
        qt_add_executable(test_commandline tests/test_commandline.cpp)
        target_link_libraries(test_commandline PRIVATE kettle_core Qt6::Test)
        add_test(NAME commandline COMMAND test_commandline)

        qt_add_executable(test_config tests/test_config.cpp)
        target_link_libraries(test_config PRIVATE kettle_core Qt6::Test)
        add_test(NAME config COMMAND test_config)

        qt_add_executable(test_hotkeys tests/test_hotkeys.cpp)
        target_link_libraries(test_hotkeys PRIVATE kettle_core Qt6::Test)
        add_test(NAME hotkeys COMMAND test_hotkeys)

        qt_add_executable(test_seekbar tests/test_seekbar.cpp)
        target_link_libraries(test_seekbar PRIVATE kettle_core Qt6::Test)
        add_test(NAME seekbar COMMAND test_seekbar)
        set_tests_properties(seekbar PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

        qt_add_executable(test_platform tests/test_platform.cpp)
        target_link_libraries(test_platform PRIVATE kettle_core Qt6::Test)
        add_test(NAME platform COMMAND test_platform)

        qt_add_executable(test_folderscan tests/test_folderscan.cpp)
        target_link_libraries(test_folderscan PRIVATE kettle_core Qt6::Test)
        add_test(NAME folderscan COMMAND test_folderscan)

        qt_add_executable(test_playlistops tests/test_playlistops.cpp)
        target_link_libraries(test_playlistops PRIVATE kettle_core Qt6::Test)
        add_test(NAME playlistops COMMAND test_playlistops)

        qt_add_executable(test_subtitles tests/test_subtitles.cpp)
        target_link_libraries(test_subtitles PRIVATE kettle_core Qt6::Test)
        add_test(NAME subtitles COMMAND test_subtitles)
    else()
        message(STATUS "Qt6::Test not found — skipping unit tests")
    endif()
endif()

# ---- Packaging (.deb) ---------------------------------------------------------
option(KP_PACKAGE_DEB "Configure CPack to build a .deb" OFF)
if(KP_PACKAGE_DEB)
    include(cmake/Packaging.cmake)
endif()
