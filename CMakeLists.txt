# SPDX-FileCopyrightText: Tick-Tock contributors
# SPDX-License-Identifier: GPL-2.0-or-later

cmake_minimum_required(VERSION 3.24)

project(TickTockTimepiece VERSION 0.1.0 LANGUAGES CXX)

# Minimums: the oldest stack the supported Plasma range can bring (see
# tick-tock-shell/docs/status.md, "Toolchain minimums", an open point).
set(QT_MIN_VERSION "6.8.0")
set(KF_MIN_VERSION "6.13.0")

find_package(ECM ${KF_MIN_VERSION} REQUIRED NO_MODULE)
list(APPEND CMAKE_MODULE_PATH ${ECM_MODULE_PATH})

include(KDEInstallDirs6)
include(KDECompilerSettings NO_POLICY_SCOPE)
# Qt's string casts stay explicit in every target, tests included: no char
# array where a QString is wanted (u""_s, QStringLiteral or QLatin1StringView
# instead). KDECompilerSettings sets these too at this ECM level; they are
# named here so they hold however the project is included. Qt from 6.9 still
# takes a char array in QString::arg() with them (through QAnyStringView),
# where Qt 6.8 (Debian 13, Plasma 6.6 LTS) does not (timepiece#125), so
# tests/no-char-arg.sh checks the sources for that.
add_compile_definitions(QT_NO_CAST_FROM_ASCII QT_NO_CAST_TO_ASCII QT_NO_URL_CAST_FROM_STRING)
if(PROJECT_IS_TOP_LEVEL)
    # Global settings (uninstall target, output folders) belong to the top level
    # only; tick-tock-shell includes this project with FetchContent.
    include(KDECMakeSettings)
endif()
include(ECMSetupVersion)
include(ECMQmlModule)
include(CMakePackageConfigHelpers)
include(FeatureSummary)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(TICKTOCK_BUILD_RENDERER "Build the renderer layer (QML module on Qt Quick)" ON)
option(TICKTOCK_BUILD_HOST "Build the Plasma host layer where a component has one" ON)

ecm_setup_version(PROJECT
    VARIABLE_PREFIX TICKTOCK_TIMEPIECE
    VERSION_HEADER "${CMAKE_CURRENT_BINARY_DIR}/src/core/ticktock_timepiece_version.h"
    PACKAGE_VERSION_FILE "${CMAKE_CURRENT_BINARY_DIR}/TickTockTimepieceConfigVersion.cmake"
    COMPATIBILITY SameMinorVersion
)

# Core layer: C++ standard library only, no Qt GUI and no Plasma.
add_subdirectory(src/core)

# Renderer layer: a QML module on Qt 6 (KDE Frameworks join as they are needed).
if(TICKTOCK_BUILD_RENDERER)
    find_package(Qt6 ${QT_MIN_VERSION} REQUIRED COMPONENTS Core Qml Quick)
    add_subdirectory(src/renderer)
endif()

# Host layer: needs Plasma's own libraries (layer-shell-qt and plasma-wayland-protocols (the window-management protocol) are released with Plasma).
# Off in the Plasma-free CI job, which proves core and renderer need no Plasma.
if(TICKTOCK_BUILD_HOST)
    find_package(Qt6 ${QT_MIN_VERSION} REQUIRED COMPONENTS Gui Qml Quick DBus)
    # Optional: the host's test-only state commit (src/host/main.cpp,
    # commitStateForTests) reaches the wl_surface through Qt's platform
    # native interface, a private API. Private modules are separate packages
    # from Qt 6.9, and not every distribution installs them.
    if(Qt6_VERSION VERSION_GREATER_EQUAL 6.9)
        find_package(Qt6 ${QT_MIN_VERSION} QUIET COMPONENTS GuiPrivate)
    endif()
    find_package(KF6 ${KF_MIN_VERSION} REQUIRED COMPONENTS Config WindowSystem) # LibTaskManager's config needs Config too
    find_package(LibTaskManager REQUIRED)
    # Restart after a crash (KCrash's AutoRestart, as tick-tock-home does):
    # optional, without it a crash leaves The Timepiece gone.
    find_package(KF6Crash ${KF_MIN_VERSION} QUIET)
    # The removable devices glyph and pie: Plasma's Disks & Devices backend.
    find_package(KF6Solid ${KF_MIN_VERSION} QUIET)
    # The Display list on a held Brightness (missing tools 14): libkscreen.
    find_package(KF6Screen QUIET)
    find_package(LayerShellQt REQUIRED)
    find_package(Wayland REQUIRED COMPONENTS Client)
    find_package(PlasmaWaylandProtocols REQUIRED)
    find_package(Qt6 ${QT_MIN_VERSION} REQUIRED COMPONENTS WaylandClient)
    # The tray app pie reads and translates menus with tick-tock-context-pies'
    # readers (TickTock::ContextPiesHost; rule 2.30's stable ids and slot
    # memory) when that target is in the build: in tick-tock-shell's
    # integration build it is. For a build of this project alone (the lab),
    # TICKTOCK_CONTEXTPIES_SOURCE_DIR names a tick-tock-context-pies
    # checkout to build its core and readers from, as the integration build
    # does. Without either, the tray pie uses this project's own DBusMenu
    # reader (src/host/dbusmenu.*).
    set(TICKTOCK_CONTEXTPIES_SOURCE_DIR "" CACHE PATH "A tick-tock-context-pies checkout, for its menu readers (builds of this project alone)")
    if(TICKTOCK_CONTEXTPIES_SOURCE_DIR AND NOT TARGET TickTock::ContextPiesHost)
        set(_testing ${BUILD_TESTING})
        set(_renderer ${TICKTOCK_BUILD_RENDERER})
        set(BUILD_TESTING OFF)
        set(TICKTOCK_BUILD_RENDERER OFF)
        add_subdirectory(${TICKTOCK_CONTEXTPIES_SOURCE_DIR} tick-tock-context-pies EXCLUDE_FROM_ALL)
        set(BUILD_TESTING ${_testing})
        set(TICKTOCK_BUILD_RENDERER ${_renderer})
    endif()
    # Per-form pie layouts need the pie engine's core (TickTock::PieEngineCore,
    # applyPieLayouts): in tick-tock-shell's build it is a target. A build of
    # this project alone names a tick-tock-pie-engine checkout.
    set(TICKTOCK_PIEENGINE_SOURCE_DIR "" CACHE PATH "A tick-tock-pie-engine checkout, for its core (builds of this project alone)")
    if(TICKTOCK_PIEENGINE_SOURCE_DIR AND NOT TARGET TickTock::PieEngineCore)
        block()
            set(BUILD_TESTING OFF)
            set(TICKTOCK_BUILD_RENDERER OFF)
            set(TICKTOCK_BUILD_HOST OFF)
            add_subdirectory(${TICKTOCK_PIEENGINE_SOURCE_DIR} tick-tock-pie-engine EXCLUDE_FROM_ALL)
        endblock()
    endif()
    add_subdirectory(src/host)
endif()

if(BUILD_TESTING)
    add_subdirectory(tests)
endif()

# Exported, versioned CMake package: find_package(TickTockTimepiece 0.1 REQUIRED)
set(CMAKECONFIG_INSTALL_DIR "${KDE_INSTALL_CMAKEPACKAGEDIR}/TickTockTimepiece")
configure_package_config_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/cmake/TickTockTimepieceConfig.cmake.in"
    "${CMAKE_CURRENT_BINARY_DIR}/TickTockTimepieceConfig.cmake"
    INSTALL_DESTINATION "${CMAKECONFIG_INSTALL_DIR}"
)
install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/TickTockTimepieceConfig.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/TickTockTimepieceConfigVersion.cmake"
    DESTINATION "${CMAKECONFIG_INSTALL_DIR}"
)
install(EXPORT TickTockTimepieceTargets
    NAMESPACE TickTock::
    FILE TickTockTimepieceTargets.cmake
    DESTINATION "${CMAKECONFIG_INSTALL_DIR}"
)

if(PROJECT_IS_TOP_LEVEL)
    feature_summary(WHAT ALL INCLUDE_QUIET_PACKAGES FATAL_ON_MISSING_REQUIRED_PACKAGES)
endif()
