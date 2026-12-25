# SPDX-FileCopyrightText: Tick-Tock contributors
# SPDX-License-Identifier: GPL-2.0-or-later

# Host layer: Plasma-facing code, versioned with Plasma (KDE foundations p. 10).

# The exported host library: still the M0 placeholder (it reports the host's
# dependencies); The Timepiece's host is the program below.
add_library(tick_tock_timepiece_host STATIC hostinfo.cpp)
add_library(TickTock::TimepieceHost ALIAS tick_tock_timepiece_host)
set_target_properties(tick_tock_timepiece_host PROPERTIES EXPORT_NAME TimepieceHost POSITION_INDEPENDENT_CODE ON)
target_include_directories(tick_tock_timepiece_host PUBLIC
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>"
    "$<INSTALL_INTERFACE:${KDE_INSTALL_INCLUDEDIR}/TickTock/Timepiece>"
)
target_link_libraries(tick_tock_timepiece_host PUBLIC TickTock::TimepieceCore PRIVATE LayerShellQt::Interface)
install(TARGETS tick_tock_timepiece_host EXPORT TickTockTimepieceTargets ${KDE_INSTALL_TARGETS_DEFAULT_ARGS})
install(FILES ticktock_timepiece_host.h DESTINATION "${KDE_INSTALL_INCLUDEDIR}/TickTock/Timepiece")

# tick-tock-timepiece: The Timepiece on a layer-shell surface (main.cpp). It
# loads the QML modules org.ticktock.timepiece, org.ticktock.pieengine and
# org.ticktock.controls at run time, and org.ticktock.controls.desktop (the
# volume and brightness bindings) when it is installed.
add_executable(tick-tock-timepiece
    main.cpp
    mediawatcher.cpp mediawatcher.h
    playermatch.cpp playermatch.h
    windowwatcher.cpp windowwatcher.h
    trayhost.cpp trayhost.h
    dbusmenu.cpp dbusmenu.h
    statusbindings.cpp statusbindings.h
    statussources.cpp statussources.h keyboardlayouts.cpp keyboardlayouts.h
    onscreenkeyboard.cpp onscreenkeyboard.h vaults.cpp vaults.h
    homelink.cpp homelink.h
    homemusic.cpp homemusic.h
    windowslink.cpp windowslink.h dbusintrospection.h
    animationspeed.cpp animationspeed.h
    plasmatime.cpp plasmatime.h
    plasmatray.cpp plasmatray.h
    outputorder.cpp outputorder.h
    unlockarrival.cpp unlockarrival.h
    lockoverlay.cpp lockoverlay.h
)
# Plasma's order of outputs (kde_output_order_v1): The Timepiece goes on
# Plasma's primary output. The generated protocol code includes C.
enable_language(C)
qt6_generate_wayland_protocol_client_sources(tick-tock-timepiece
    FILES ${PLASMA_WAYLAND_PROTOCOLS_DIR}/kde-output-order-v1.xml
    # The picture and the halves over the lock screen, until the desktop's first
    # frame after unlocking (TimepieceHost::onOverlay).
          ${PLASMA_WAYLAND_PROTOCOLS_DIR}/kde-lockscreen-overlay-v1.xml)
# Its settings: a KConfigXT class over [Timepiece] in ticktockrc (decision 18).
kconfig_target_kcfg_file(tick-tock-timepiece FILE timepiecesettings.kcfg CLASS_NAME TimepieceSettings
    MUTATORS DEFAULT_VALUE_GETTERS INHERITS KCoreConfigSkeleton)
# Installed too, so Tick-Tock's System Settings modules read the [Timepiece]
# schema at run time and write through it (tick-tock-themes'
# docs/settings-conventions.md and docs/settings-map.md).
install(FILES timepiecesettings.kcfg DESTINATION ${KDE_INSTALL_KCFGDIR})
# The static pies System Settings can edit (tick-tock-themes' docs/pie-layouts.md).
install(FILES pies/timepiece-status.json pies/timepiece.json DESTINATION ${KDE_INSTALL_DATADIR}/tick-tock/pies)
qt_add_resources(tick-tock-timepiece timepiecehost_qml
    PREFIX "/qt/qml/org/ticktock/timepiecehost"
    FILES TimepieceSurface.qml)
target_link_libraries(tick-tock-timepiece PRIVATE TickTock::TimepieceCore
    Qt6::Gui Qt6::Quick Qt6::Qml Qt6::DBus
    PW::LibTaskManager LayerShellQt::Interface Wayland::Client Qt6::WaylandClient KF6::ConfigCore KF6::WindowSystem)
# LayerShellQt 6.6 and later take a layer surface's output directly
# (bindToScreen in main.cpp); before, it follows the window's screen
# (Debian 13's Plasma 6.3, outside the supported range, still builds).
if(LayerShellQt_VERSION VERSION_GREATER_EQUAL 6.6)
    target_compile_definitions(tick-tock-timepiece PRIVATE TICKTOCK_TIMEPIECE_LAYERSHELL_SCREEN)
endif()
if(TARGET KF6::Crash)
    target_link_libraries(tick-tock-timepiece PRIVATE KF6::Crash)
    target_compile_definitions(tick-tock-timepiece PRIVATE TICKTOCK_TIMEPIECE_HAS_KCRASH)
    set(TICKTOCK_TIMEPIECE_HAS_KCRASH ON PARENT_SCOPE)
    # The one crash-loop guard of every Tick-Tock program (SH-C2,
    # tick-tock-pie-engine#79): a target in tick-tock-shell's build or with
    # TICKTOCK_PIEENGINE_SOURCE_DIR, else from an installed engine. Without
    # it, main.cpp keeps the same rule and file.
    if(NOT TARGET TickTock::CrashGuard)
        find_package(TickTockPieEngine 0.1 QUIET)
    endif()
    if(TARGET TickTock::CrashGuard)
        target_link_libraries(tick-tock-timepiece PRIVATE TickTock::CrashGuard)
        target_compile_definitions(tick-tock-timepiece PRIVATE TICKTOCK_TIMEPIECE_HAS_CRASHGUARD)
    else()
        message(STATUS "tick-tock-timepiece: no TickTock::CrashGuard (tick-tock-pie-engine); its own copy of the crash-loop rule")
    endif()
else()
    message(STATUS "tick-tock-timepiece: no KF6Crash; The Timepiece will not restart after a crash")
endif()
if(TARGET Qt6::GuiPrivate)
    target_link_libraries(tick-tock-timepiece PRIVATE Qt6::GuiPrivate)
    target_compile_definitions(tick-tock-timepiece PRIVATE TICKTOCK_TIMEPIECE_CAN_COMMIT_STATE=1)
    set(TICKTOCK_TIMEPIECE_CAN_COMMIT_STATE ON PARENT_SCOPE)
else()
    message(STATUS "tick-tock-timepiece: no Qt private Gui headers; the test-only state commit is left out")
    set(TICKTOCK_TIMEPIECE_CAN_COMMIT_STATE OFF PARENT_SCOPE)
endif()
# The microphone glyph (maintainer decision 32) reads PipeWire through
# WirePlumber; without its development files the glyph never shows.
find_package(PkgConfig)
if(PKG_CONFIG_FOUND)
    pkg_check_modules(WIREPLUMBER IMPORTED_TARGET GLOBAL wireplumber-0.5) # GLOBAL: its test links it too
endif()
add_feature_info(WirePlumber WIREPLUMBER_FOUND "the microphone-in-use glyph (libwireplumber-0.5 development files)")
if(WIREPLUMBER_FOUND)
    target_sources(tick-tock-timepiece PRIVATE microphonestatus.cpp microphonestatus.h audiodevices.cpp audiodevices.h
        capturestatus.cpp capturestatus.h) # the camera and screen glyphs (missing tools 9, 10)
    target_link_libraries(tick-tock-timepiece PRIVATE PkgConfig::WIREPLUMBER)
    target_compile_definitions(tick-tock-timepiece PRIVATE TICKTOCK_TIMEPIECE_HAVE_MICROPHONE=1)
else()
    message(STATUS "tick-tock-timepiece: libwireplumber-0.5 not found; the microphone glyph is left out")
endif()
set(TICKTOCK_TIMEPIECE_HAVE_MICROPHONE ${WIREPLUMBER_FOUND} PARENT_SCOPE)
# The removable devices glyph and pie (the maintainer, 2026-12-22), on Solid
# as Plasma's Disks & Devices applet is; without it the glyph never shows.
add_feature_info(KF6Solid KF6Solid_FOUND "the removable devices glyph and pie (KF6 Solid)")
if(KF6Solid_FOUND)
    target_sources(tick-tock-timepiece PRIVATE removabledevices.cpp removabledevices.h)
    target_link_libraries(tick-tock-timepiece PRIVATE KF6::Solid Qt6::DBus)
    target_compile_definitions(tick-tock-timepiece PRIVATE TICKTOCK_TIMEPIECE_HAVE_DEVICES=1)
else()
    message(STATUS "tick-tock-timepiece: KF6Solid not found; the removable devices glyph is left out")
endif()
set(TICKTOCK_TIMEPIECE_HAVE_DEVICES ${KF6Solid_FOUND} PARENT_SCOPE)
# The Display list a held Brightness opens (missing tools 14, the maintainer
# approved 2026-12-22): libkscreen, Plasma's own; without it, no list.
add_feature_info(KF6Screen KF6Screen_FOUND "the Display list: Extend, Mirror, one screen, rotation lock (libkscreen)")
if(KF6Screen_FOUND)
    target_sources(tick-tock-timepiece PRIVATE displaylayout.cpp displaylayout.h)
    target_link_libraries(tick-tock-timepiece PRIVATE KF6::Screen)
    target_compile_definitions(tick-tock-timepiece PRIVATE TICKTOCK_TIMEPIECE_HAVE_DISPLAY=1)
endif()
set(TICKTOCK_TIMEPIECE_HAVE_DISPLAY ${KF6Screen_FOUND} PARENT_SCOPE)
# The printer glyph (missing tools 17, the maintainer approved 2026-12-22):
# libcups, as Plasma's printer applet; without it, no glyph.
find_package(Cups QUIET)
add_feature_info(Cups Cups_FOUND "the printer glyph: one's own print jobs (libcups)")
if(Cups_FOUND)
    target_sources(tick-tock-timepiece PRIVATE printjobs.cpp printjobs.h)
    target_link_libraries(tick-tock-timepiece PRIVATE Cups::Cups)
    target_compile_definitions(tick-tock-timepiece PRIVATE TICKTOCK_TIMEPIECE_HAVE_PRINTING=1)
endif()
set(TICKTOCK_TIMEPIECE_HAVE_PRINTING ${Cups_FOUND} PARENT_SCOPE)
if(TARGET TickTock::ContextPiesHost)
    target_link_libraries(tick-tock-timepiece PRIVATE TickTock::ContextPiesHost)
    target_compile_definitions(tick-tock-timepiece PRIVATE TICKTOCK_TIMEPIECE_HAVE_CONTEXTPIES=1)
    message(STATUS "tick-tock-timepiece: the tray app pie uses tick-tock-context-pies' menu readers")
else()
    message(STATUS "tick-tock-timepiece: no TickTock::ContextPiesHost; the tray app pie uses its own DBusMenu reader")
endif()
if(TARGET TickTock::PieEngineCore)
    target_sources(tick-tock-timepiece PRIVATE formlayouts.h)
    target_link_libraries(tick-tock-timepiece PRIVATE TickTock::PieEngineCore)
    target_compile_definitions(tick-tock-timepiece PRIVATE TICKTOCK_TIMEPIECE_HAVE_FORMLAYOUTS=1)
else()
    message(STATUS "tick-tock-timepiece: no TickTock::PieEngineCore; per-form pie layouts are left out")
endif()
target_compile_definitions(tick-tock-timepiece PRIVATE TICKTOCK_TIMEPIECE_VERSION="${PROJECT_VERSION}")
install(TARGETS tick-tock-timepiece ${KDE_INSTALL_TARGETS_DEFAULT_ARGS})
# KWin hands privileged Wayland interfaces only to programs whose desktop file
# lists them (here, the window-management protocol libtaskmanager uses).
# KWin matches the program's path against the first word of Exec, so it must
# be the installed binary's full path; a bare name never matches.
configure_file(org.ticktock.Timepiece.desktop.in ${CMAKE_CURRENT_BINARY_DIR}/org.ticktock.Timepiece.desktop @ONLY)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/org.ticktock.Timepiece.desktop DESTINATION ${KDE_INSTALL_APPDIR})

# Meta+Alt+T opens the status pie (TP-15): a KWin script, as tick-tock-home's
# Meta, not a compiled KWin plugin.
install(DIRECTORY kwinscript/ DESTINATION ${KDE_INSTALL_DATADIR}/kwin/scripts/tick-tock-timepiece)
