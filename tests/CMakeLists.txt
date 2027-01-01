# SPDX-FileCopyrightText: Tick-Tock contributors
# SPDX-License-Identifier: GPL-2.0-or-later

# No char data in QString::arg(): Qt 6.8 does not build it (see the top-level
# CMakeLists.txt). The second test checks that the check finds each kind.
add_test(NAME tick-tock-timepiece.source.no-char-arg COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/no-char-arg.sh ${PROJECT_SOURCE_DIR})
add_test(NAME tick-tock-timepiece.source.no-char-arg-finds
    COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/no-char-arg.sh -f ${CMAKE_CURRENT_SOURCE_DIR}/data/char-arg-bad.cpp.txt)
set_tests_properties(tick-tock-timepiece.source.no-char-arg-finds PROPERTIES
    PASS_REGULAR_EXPRESSION "txt:4:.*txt:5:.*txt:6:.*txt:7:")

# Milestone M0 placeholder test: the core reports the project version.
add_executable(timepiece_core_version_test core_version_test.cpp)
target_link_libraries(timepiece_core_version_test PRIVATE TickTock::TimepieceCore)
target_compile_definitions(timepiece_core_version_test PRIVATE EXPECTED_VERSION="${PROJECT_VERSION}")
add_test(NAME tick-tock-timepiece.core.version COMMAND timepiece_core_version_test)

if(TICKTOCK_BUILD_HOST)
    # --version answers with no display at all.
    add_test(NAME tick-tock-timepiece.host.version
        COMMAND ${CMAKE_COMMAND} -E env --unset=DISPLAY --unset=WAYLAND_DISPLAY --unset=QT_QPA_PLATFORM
            $<TARGET_FILE:tick-tock-timepiece> --version)
    set_tests_properties(tick-tock-timepiece.host.version PROPERTIES
        PASS_REGULAR_EXPRESSION "tick-tock-timepiece ${PROJECT_VERSION}")
    add_test(NAME tick-tock-timepiece.host.desktop-file
        COMMAND ${CMAKE_COMMAND} -DHOST_BUILD=${PROJECT_BINARY_DIR}/src/host -DSTAGE=${CMAKE_CURRENT_BINARY_DIR}/desktop-stage
            -P ${CMAKE_CURRENT_SOURCE_DIR}/desktopfile_test.cmake)
endif()

# Core tests use Qt Test as a harness only; the core itself stays standard C++.
find_package(Qt6 ${QT_MIN_VERSION} REQUIRED COMPONENTS Test)
include(ECMAddTests)
foreach(_test placement outofway tray)
    ecm_add_test(${_test}_test.cpp
        TEST_NAME tick-tock-timepiece.core.${_test}
        LINK_LIBRARIES TickTock::TimepieceCore Qt6::Test)
endforeach()

# The bands' icon model on its own: keyed, updated in place (no QML needed).
if(TICKTOCK_BUILD_RENDERER)
    find_package(Qt6 ${QT_MIN_VERSION} REQUIRED COMPONENTS Qml)
    ecm_add_test(bandiconmodel_test.cpp ${PROJECT_SOURCE_DIR}/src/renderer/bandiconmodel.cpp
        TEST_NAME tick-tock-timepiece.renderer.bandiconmodel
        LINK_LIBRARIES Qt6::Core Qt6::Qml Qt6::Test)
    target_include_directories(tick-tock-timepiece.renderer.bandiconmodel PRIVATE ${PROJECT_SOURCE_DIR}/src/renderer)
endif()

# The renderer and end-to-end tests need tick-tock-pie-engine's and
# tick-tock-controls' QML modules: in the same build (the tick-tock-shell
# integration build) or at TICKTOCK_PIEENGINE_QML_DIR and
# TICKTOCK_CONTROLS_QML_DIR (each a folder holding the module's folder tree,
# such as a build's bin). The controls' folder also gives the host
# org.ticktock.controls.desktop (volume and brightness), when built there.
set(TICKTOCK_PIEENGINE_QML_DIR "" CACHE PATH "Folder holding the org.ticktock.pieengine QML module, for the renderer and end-to-end tests")
set(TICKTOCK_CONTROLS_QML_DIR "" CACHE PATH "Folder holding the org.ticktock.controls QML modules, for the renderer and end-to-end tests")
# And tick-tock-themes' org.ticktock.themes (the active theme), and
# tick-tock-input's org.ticktock.input (PieInputArea) with its matrix data.
set(TICKTOCK_THEMES_QML_DIR "" CACHE PATH "Folder holding the org.ticktock.themes QML module, for the renderer and end-to-end tests")
set(TICKTOCK_INPUT_QML_DIR "" CACHE PATH "Folder holding the org.ticktock.input QML module, for the renderer and end-to-end tests")
set(TICKTOCK_INPUT_MATRIX "" CACHE FILEPATH "tick-tock-input's data/desktop-release1.json, for the renderer and end-to-end tests")
if(NOT TICKTOCK_INPUT_MATRIX AND ticktockinput_SOURCE_DIR)
    set(TICKTOCK_INPUT_MATRIX "${ticktockinput_SOURCE_DIR}/data/desktop-release1.json")
endif()
set(_qml_path "${CMAKE_BINARY_DIR}/bin")
foreach(_dir TICKTOCK_PIEENGINE_QML_DIR TICKTOCK_CONTROLS_QML_DIR TICKTOCK_INPUT_QML_DIR TICKTOCK_THEMES_QML_DIR)
    if(${_dir})
        set(_qml_path "${_qml_path}:${${_dir}}")
    endif()
endforeach()
set(_have_engine_qml OFF)
if((TARGET TickTockPieEngineQml OR TICKTOCK_PIEENGINE_QML_DIR) AND (TARGET TickTockControlsQml OR TICKTOCK_CONTROLS_QML_DIR)
   AND (TARGET TickTockInputQml OR TICKTOCK_INPUT_QML_DIR) AND TICKTOCK_INPUT_MATRIX
   AND (TARGET TickTockThemesQml OR TICKTOCK_THEMES_QML_DIR))
    set(_have_engine_qml ON)
endif()

if(TICKTOCK_BUILD_RENDERER AND _have_engine_qml)
    find_package(Qt6 ${QT_MIN_VERSION} REQUIRED COMPONENTS Quick QuickTest)
    ecm_add_test(renderer_test.cpp
        TEST_NAME tick-tock-timepiece.renderer.timepiece
        LINK_LIBRARIES Qt6::Quick Qt6::QuickTest Qt6::Test)
    if(TARGET TickTock::PieEngineCore)
        set(_t tick-tock-timepiece.renderer.timepiece)
        target_sources(${_t} PRIVATE ${PROJECT_SOURCE_DIR}/src/host/formlayouts.h)
        target_include_directories(${_t} PRIVATE ${PROJECT_SOURCE_DIR}/src/host)
        target_link_libraries(${_t} TickTock::PieEngineCore)
        target_compile_definitions(${_t} PRIVATE TICKTOCK_TIMEPIECE_HAVE_FORMLAYOUTS=1)
    endif()
    set_tests_properties(tick-tock-timepiece.renderer.timepiece PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QML_IMPORT_PATH=${_qml_path};TICKTOCK_INPUT_MATRIX=${TICKTOCK_INPUT_MATRIX};XDG_CONFIG_HOME=${CMAKE_CURRENT_BINARY_DIR}/renderer-config;XDG_DATA_HOME=${CMAKE_CURRENT_BINARY_DIR}/renderer-data;XDG_STATE_HOME=${CMAKE_CURRENT_BINARY_DIR}/renderer-state")
    # The same fans with a PC handheld's rows of the input matrix (2026-12-31):
    # a finger's submenus are child rings there.
    add_test(NAME tick-tock-timepiece.renderer.handheld
        COMMAND tick-tock-timepiece.renderer.timepiece fansFollowTheInput aPieOpenedAgainKeepsItsMode fingerRingsStayOnTheScreen fingerHoldOpensTheLists fingerHoldOnATrayApp
            fingerHoldInTheTrayAppsRing fingerHoldOnTheBandAndRecall aSecondFingerOrALostTouchCancels)
    set_tests_properties(tick-tock-timepiece.renderer.handheld PROPERTIES
        ENVIRONMENT "TICKTOCK_HANDHELD=1;TICKTOCK_INPUT_DEVICE=auto;QT_QPA_PLATFORM=offscreen;QML_IMPORT_PATH=${_qml_path};TICKTOCK_INPUT_MATRIX=${TICKTOCK_INPUT_MATRIX};XDG_CONFIG_HOME=${CMAKE_CURRENT_BINARY_DIR}/renderer-config-handheld;XDG_DATA_HOME=${CMAKE_CURRENT_BINARY_DIR}/renderer-data-handheld;XDG_STATE_HOME=${CMAKE_CURRENT_BINARY_DIR}/renderer-state-handheld")
    # The faces' texts inside their plates, at a ratio of 1.25 too (2026-12-16).
    add_test(NAME tick-tock-timepiece.renderer.text-inside-125
        COMMAND tick-tock-timepiece.renderer.timepiece textInsideThePlate beadFollowsTheFace)
    set_tests_properties(tick-tock-timepiece.renderer.text-inside-125 PROPERTIES
        ENVIRONMENT "QT_SCALE_FACTOR=1.25;QT_QPA_PLATFORM=offscreen;QML_IMPORT_PATH=${_qml_path};TICKTOCK_INPUT_MATRIX=${TICKTOCK_INPUT_MATRIX};XDG_CONFIG_HOME=${CMAKE_CURRENT_BINARY_DIR}/renderer-config-125;XDG_DATA_HOME=${CMAKE_CURRENT_BINARY_DIR}/renderer-data-125;XDG_STATE_HOME=${CMAKE_CURRENT_BINARY_DIR}/renderer-state-125")
    # The tray rules in the control style Plasma gives the host.
    include(ECMQueryQt)
    ecm_query_qt(_qt_qml_dir QT_INSTALL_QML)
    if(EXISTS "${_qt_qml_dir}/org/kde/breeze/qmldir")
        add_test(NAME tick-tock-timepiece.renderer.settings-breeze
            COMMAND tick-tock-timepiece.renderer.timepiece trayScheduleAndScreens trayAppsAndConfigure)
        set_tests_properties(tick-tock-timepiece.renderer.settings-breeze PROPERTIES
            ENVIRONMENT "QT_QUICK_CONTROLS_STYLE=org.kde.breeze;QT_QPA_PLATFORM=offscreen;QML_IMPORT_PATH=${_qml_path};TICKTOCK_INPUT_MATRIX=${TICKTOCK_INPUT_MATRIX};XDG_CONFIG_HOME=${CMAKE_CURRENT_BINARY_DIR}/renderer-config-breeze;XDG_DATA_HOME=${CMAKE_CURRENT_BINARY_DIR}/renderer-data-breeze;XDG_STATE_HOME=${CMAKE_CURRENT_BINARY_DIR}/renderer-state-breeze")
    endif()
elseif(TICKTOCK_BUILD_RENDERER)
    message(STATUS "tick-tock-timepiece: the renderer test needs the org.ticktock.pieengine, org.ticktock.controls and org.ticktock.input QML modules and the input matrix; skipped")
endif()

# Host: the status sources against stand-in NetworkManager and BlueZ services,
# and the link to tick-tock-home against stand-in org.ticktock.Home services,
# on a private session bus.
find_program(DBUS_RUN_SESSION_EXECUTABLE dbus-run-session)
if(TICKTOCK_BUILD_HOST AND DBUS_RUN_SESSION_EXECUTABLE)
    find_package(Qt6 ${QT_MIN_VERSION} REQUIRED COMPONENTS DBus)
    add_executable(timepiece_statussources_test host/statussources_test.cpp ${PROJECT_SOURCE_DIR}/src/host/statussources.cpp
        ${PROJECT_SOURCE_DIR}/src/host/statusbindings.cpp)
    target_include_directories(timepiece_statussources_test PRIVATE ${PROJECT_SOURCE_DIR}/src/host)
    target_link_libraries(timepiece_statussources_test PRIVATE Qt6::DBus Qt6::Test KF6::ConfigCore)
    add_test(NAME tick-tock-timepiece.host.status-sources
        COMMAND ${DBUS_RUN_SESSION_EXECUTABLE} -- $<TARGET_FILE:timepiece_statussources_test>)
    add_executable(timepiece_statusbindings_test host/statusbindings_test.cpp
        ${PROJECT_SOURCE_DIR}/src/host/statusbindings.cpp ${PROJECT_SOURCE_DIR}/src/host/statussources.cpp)
    target_include_directories(timepiece_statusbindings_test PRIVATE ${PROJECT_SOURCE_DIR}/src/host)
    target_link_libraries(timepiece_statusbindings_test PRIVATE Qt6::DBus Qt6::Test KF6::ConfigCore)
    add_test(NAME tick-tock-timepiece.host.status-bindings
        COMMAND ${DBUS_RUN_SESSION_EXECUTABLE} -- $<TARGET_FILE:timepiece_statusbindings_test>)
    add_executable(timepiece_keyboardlayouts_test host/keyboardlayouts_test.cpp ${PROJECT_SOURCE_DIR}/src/host/keyboardlayouts.cpp)
    target_include_directories(timepiece_keyboardlayouts_test PRIVATE ${PROJECT_SOURCE_DIR}/src/host)
    target_link_libraries(timepiece_keyboardlayouts_test PRIVATE Qt6::DBus Qt6::Test)
    add_test(NAME tick-tock-timepiece.host.keyboard-layouts
        COMMAND ${DBUS_RUN_SESSION_EXECUTABLE} -- $<TARGET_FILE:timepiece_keyboardlayouts_test>)
    add_executable(timepiece_onscreenkeyboard_test host/onscreenkeyboard_test.cpp ${PROJECT_SOURCE_DIR}/src/host/onscreenkeyboard.cpp)
    target_include_directories(timepiece_onscreenkeyboard_test PRIVATE ${PROJECT_SOURCE_DIR}/src/host)
    target_link_libraries(timepiece_onscreenkeyboard_test PRIVATE Qt6::DBus Qt6::Gui Qt6::Test)
    add_test(NAME tick-tock-timepiece.host.onscreen-keyboard
        COMMAND ${DBUS_RUN_SESSION_EXECUTABLE} -- $<TARGET_FILE:timepiece_onscreenkeyboard_test>)
    # Show waits for the pie to give the keyboard back (Qt's private Gui API
    # stands in for the compositor's focus changes).
    if(TARGET Qt6::GuiPrivate)
        add_executable(timepiece_keyboardleft_test host/keyboardleft_test.cpp ${PROJECT_SOURCE_DIR}/src/host/onscreenkeyboard.cpp)
        target_include_directories(timepiece_keyboardleft_test PRIVATE ${PROJECT_SOURCE_DIR}/src/host)
        target_link_libraries(timepiece_keyboardleft_test PRIVATE Qt6::DBus Qt6::Gui Qt6::GuiPrivate)
        add_test(NAME tick-tock-timepiece.host.keyboard-left COMMAND timepiece_keyboardleft_test)
        set_tests_properties(tick-tock-timepiece.host.keyboard-left PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    endif()
    if(TICKTOCK_TIMEPIECE_HAVE_DISPLAY)
        # The Display list's layouts (missing tools 14).
        add_executable(timepiece_displaylayout_test host/displaylayout_test.cpp ${PROJECT_SOURCE_DIR}/src/host/displaylayout.cpp)
        target_include_directories(timepiece_displaylayout_test PRIVATE ${PROJECT_SOURCE_DIR}/src/host)
        target_link_libraries(timepiece_displaylayout_test PRIVATE Qt6::Test KF6::Screen)
        add_test(NAME tick-tock-timepiece.host.display-layout COMMAND timepiece_displaylayout_test)
    endif()
    # Plasma Vaults and the print jobs (missing tools 17, 18).
    set(_vault_sources host/vaults_test.cpp ${PROJECT_SOURCE_DIR}/src/host/vaults.cpp)
    if(TICKTOCK_TIMEPIECE_HAVE_PRINTING)
        list(APPEND _vault_sources ${PROJECT_SOURCE_DIR}/src/host/printjobs.cpp)
    endif()
    add_executable(timepiece_vaults_test ${_vault_sources})
    target_include_directories(timepiece_vaults_test PRIVATE ${PROJECT_SOURCE_DIR}/src/host)
    target_link_libraries(timepiece_vaults_test PRIVATE Qt6::DBus Qt6::Test)
    if(TICKTOCK_TIMEPIECE_HAVE_PRINTING)
        find_package(Cups REQUIRED) # its imported target is the host directory's
        target_link_libraries(timepiece_vaults_test PRIVATE Cups::Cups)
        target_compile_definitions(timepiece_vaults_test PRIVATE TT_HAVE_PRINTING=1)
    endif()
    add_test(NAME tick-tock-timepiece.host.vaults-and-printing
        COMMAND ${DBUS_RUN_SESSION_EXECUTABLE} -- $<TARGET_FILE:timepiece_vaults_test>)
    add_executable(timepiece_plasmatray_test host/plasmatray_test.cpp ${PROJECT_SOURCE_DIR}/src/host/plasmatray.cpp)
    target_include_directories(timepiece_plasmatray_test PRIVATE ${PROJECT_SOURCE_DIR}/src/host)
    target_link_libraries(timepiece_plasmatray_test PRIVATE Qt6::Test KF6::ConfigCore)
    add_test(NAME tick-tock-timepiece.host.plasma-tray COMMAND timepiece_plasmatray_test)
    set_tests_properties(tick-tock-timepiece.host.plasma-tray PROPERTIES ENVIRONMENT "XDG_CONFIG_HOME=${CMAKE_CURRENT_BINARY_DIR}/plasmatray-config")
    add_executable(timepiece_plasmatime_test host/plasmatime_test.cpp
        ${PROJECT_SOURCE_DIR}/src/host/plasmatime.cpp ${PROJECT_SOURCE_DIR}/src/host/plasmatray.cpp)
    target_include_directories(timepiece_plasmatime_test PRIVATE ${PROJECT_SOURCE_DIR}/src/host)
    target_link_libraries(timepiece_plasmatime_test PRIVATE Qt6::Test KF6::ConfigCore)
    add_test(NAME tick-tock-timepiece.host.plasma-time COMMAND timepiece_plasmatime_test)
    # Plasma's global animation speed against the older AllEffects key; XDG_CONFIG_HOME stays private.
    add_executable(timepiece_animationspeed_test host/animationspeed_test.cpp ${PROJECT_SOURCE_DIR}/src/host/animationspeed.cpp)
    target_include_directories(timepiece_animationspeed_test PRIVATE ${PROJECT_SOURCE_DIR}/src/host)
    target_link_libraries(timepiece_animationspeed_test PRIVATE Qt6::Test KF6::ConfigCore)
    add_test(NAME tick-tock-timepiece.host.animation-speed COMMAND timepiece_animationspeed_test)
    set_tests_properties(tick-tock-timepiece.host.animation-speed PROPERTIES ENVIRONMENT "XDG_CONFIG_HOME=${CMAKE_CURRENT_BINARY_DIR}/animationspeed-config")
    add_executable(timepiece_playermatch_test host/playermatch_test.cpp ${PROJECT_SOURCE_DIR}/src/host/playermatch.cpp)
    target_include_directories(timepiece_playermatch_test PRIVATE ${PROJECT_SOURCE_DIR}/src/host)
    target_link_libraries(timepiece_playermatch_test PRIVATE Qt6::Test)
    add_test(NAME tick-tock-timepiece.host.player-match COMMAND timepiece_playermatch_test)
    add_executable(timepiece_homelink_test host/homelink_test.cpp ${PROJECT_SOURCE_DIR}/src/host/homelink.cpp)
    target_include_directories(timepiece_homelink_test PRIVATE ${PROJECT_SOURCE_DIR}/src/host)
    target_link_libraries(timepiece_homelink_test PRIVATE Qt6::DBus Qt6::Test)
    add_test(NAME tick-tock-timepiece.host.home-link
        COMMAND ${DBUS_RUN_SESSION_EXECUTABLE} -- $<TARGET_FILE:timepiece_homelink_test>)
    find_package(Qt6 ${QT_MIN_VERSION} REQUIRED COMPONENTS Gui)
    add_executable(timepiece_trayhost_test host/trayhost_test.cpp ${PROJECT_SOURCE_DIR}/src/host/trayhost.cpp ${PROJECT_SOURCE_DIR}/src/host/dbusmenu.cpp)
    target_include_directories(timepiece_trayhost_test PRIVATE ${PROJECT_SOURCE_DIR}/src/host)
    target_link_libraries(timepiece_trayhost_test PRIVATE Qt6::DBus Qt6::Gui Qt6::Test)
    add_test(NAME tick-tock-timepiece.host.tray-host
        COMMAND ${DBUS_RUN_SESSION_EXECUTABLE} -- $<TARGET_FILE:timepiece_trayhost_test>)
    set_tests_properties(tick-tock-timepiece.host.tray-host PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    add_executable(timepiece_windowslink_test host/windowslink_test.cpp ${PROJECT_SOURCE_DIR}/src/host/windowslink.cpp)
    target_include_directories(timepiece_windowslink_test PRIVATE ${PROJECT_SOURCE_DIR}/src/host)
    target_link_libraries(timepiece_windowslink_test PRIVATE Qt6::DBus Qt6::Test)
    add_test(NAME tick-tock-timepiece.host.windows-link
        COMMAND ${DBUS_RUN_SESSION_EXECUTABLE} -- $<TARGET_FILE:timepiece_windowslink_test>)
    if(TICKTOCK_TIMEPIECE_HAVE_DEVICES)
        # Removable devices on Solid's fake backend (e2e/devices.xml): no real
        # disk is read or mounted.
        add_executable(timepiece_removabledevices_test host/removabledevices_test.cpp ${PROJECT_SOURCE_DIR}/src/host/removabledevices.cpp)
        target_include_directories(timepiece_removabledevices_test PRIVATE ${PROJECT_SOURCE_DIR}/src/host)
        target_link_libraries(timepiece_removabledevices_test PRIVATE KF6::Solid Qt6::DBus Qt6::Gui Qt6::Test)
        target_compile_definitions(timepiece_removabledevices_test PRIVATE TT_DEVICES_XML="${CMAKE_CURRENT_SOURCE_DIR}/e2e/devices.xml")
        add_test(NAME tick-tock-timepiece.host.removable-devices
            COMMAND ${DBUS_RUN_SESSION_EXECUTABLE} -- $<TARGET_FILE:timepiece_removabledevices_test>)
        set_tests_properties(tick-tock-timepiece.host.removable-devices PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    endif()
    add_executable(timepiece_unlockarrival_test host/unlockarrival_test.cpp ${PROJECT_SOURCE_DIR}/src/host/unlockarrival.cpp)
    target_include_directories(timepiece_unlockarrival_test PRIVATE ${PROJECT_SOURCE_DIR}/src/host)
    target_link_libraries(timepiece_unlockarrival_test PRIVATE Qt6::DBus Qt6::Gui Qt6::Test)
    add_test(NAME tick-tock-timepiece.host.unlock-arrival
        COMMAND ${DBUS_RUN_SESSION_EXECUTABLE} -- $<TARGET_FILE:timepiece_unlockarrival_test>)
    if(TICKTOCK_TIMEPIECE_HAVE_MICROPHONE)
        # The camera and screen glyphs' reading of PipeWire's graph (missing tools 9, 10).
        add_executable(timepiece_capturestatus_test host/capturestatus_test.cpp ${PROJECT_SOURCE_DIR}/src/host/capturestatus.cpp)
        target_include_directories(timepiece_capturestatus_test PRIVATE ${PROJECT_SOURCE_DIR}/src/host)
        target_link_libraries(timepiece_capturestatus_test PRIVATE Qt6::Test PkgConfig::WIREPLUMBER)
        add_test(NAME tick-tock-timepiece.host.capture-status COMMAND timepiece_capturestatus_test)
        # A real PipeWire and WirePlumber of its own; skips without them.
        add_executable(timepiece_microphonestatus_test host/microphonestatus_test.cpp ${PROJECT_SOURCE_DIR}/src/host/microphonestatus.cpp)
        target_include_directories(timepiece_microphonestatus_test PRIVATE ${PROJECT_SOURCE_DIR}/src/host)
        pkg_check_modules(PIPEWIRE REQUIRED IMPORTED_TARGET libpipewire-0.3) # the test's own capture streams
        target_link_libraries(timepiece_microphonestatus_test PRIVATE Qt6::Test PkgConfig::WIREPLUMBER PkgConfig::PIPEWIRE)
        add_test(NAME tick-tock-timepiece.host.microphone
            COMMAND ${DBUS_RUN_SESSION_EXECUTABLE} -- $<TARGET_FILE:timepiece_microphonestatus_test>)
        set_tests_properties(tick-tock-timepiece.host.microphone PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120)
        # The Volume pie's devices and Mute flip, against a real PipeWire and
        # WirePlumber of its own; its faults (reads the mixer misses, and
        # connections where it never reads) compiled into it alone.
        add_executable(timepiece_audiodevices_test host/audiodevices_test.cpp ${PROJECT_SOURCE_DIR}/src/host/audiodevices.cpp
            ${PROJECT_SOURCE_DIR}/src/host/statusbindings.cpp ${PROJECT_SOURCE_DIR}/src/host/statussources.cpp)
        target_include_directories(timepiece_audiodevices_test PRIVATE ${PROJECT_SOURCE_DIR}/src/host)
        target_compile_definitions(timepiece_audiodevices_test PRIVATE TICKTOCK_TIMEPIECE_AUDIO_FAULTS)
        target_link_libraries(timepiece_audiodevices_test PRIVATE Qt6::DBus Qt6::Test KF6::ConfigCore PkgConfig::WIREPLUMBER PkgConfig::PIPEWIRE TickTock::TimepieceCore)
        add_test(NAME tick-tock-timepiece.host.audio-devices
            COMMAND ${DBUS_RUN_SESSION_EXECUTABLE} -- $<TARGET_FILE:timepiece_audiodevices_test>)
        set_tests_properties(tick-tock-timepiece.host.audio-devices PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120)
    endif()
elseif(TICKTOCK_BUILD_HOST)
    message(STATUS "tick-tock-timepiece: the status sources test needs dbus-run-session; skipped")
endif()

# Milestone M4's exit check, end to end, in a headless nested kwin_wayland.
# Input comes from tick-tock-input's test driver, ticktock-fake-input (KWin's
# fake-input protocol): its target in the integration build, else
# TICKTOCK_FAKE_INPUT_EXECUTABLE, else the one beside TICKTOCK_INPUT_QML_DIR
# (tick-tock-input's build bin, built with BUILD_TESTING).
find_program(KWIN_WAYLAND_EXECUTABLE kwin_wayland)
set(TICKTOCK_FAKE_INPUT_EXECUTABLE "" CACHE FILEPATH "tick-tock-input's ticktock-fake-input, for the end-to-end tests")
if(TARGET ticktock-fake-input)
    set(_fake_input $<TARGET_FILE:ticktock-fake-input>)
elseif(TICKTOCK_FAKE_INPUT_EXECUTABLE)
    set(_fake_input ${TICKTOCK_FAKE_INPUT_EXECUTABLE})
elseif(TICKTOCK_INPUT_QML_DIR AND EXISTS "${TICKTOCK_INPUT_QML_DIR}/ticktock-fake-input")
    set(_fake_input "${TICKTOCK_INPUT_QML_DIR}/ticktock-fake-input")
else()
    set(_fake_input "")
endif()
if(TICKTOCK_BUILD_HOST AND KWIN_WAYLAND_EXECUTABLE AND _have_engine_qml AND _fake_input)
    find_package(Qt6 ${QT_MIN_VERSION} REQUIRED COMPONENTS Gui DBus)

    add_executable(timepiece-test-window e2e/testwindow.cpp)
    target_link_libraries(timepiece-test-window PRIVATE Qt6::Gui Qt6::DBus)
    # Measures a band tip's edges in a Snapshot (TP-01, the case bandedges).
    add_executable(timepiece-test-edges e2e/edges.cpp)
    target_link_libraries(timepiece-test-edges PRIVATE Qt6::Gui)

    # show, statuspie and sliver change the surface's input region or
    # keyboard mode after its first frame, which needs the host's test-only
    # state commit while the lab's nested KWin cannot composite (docs/status.md).
    set(_cases dodge covering zoom bead behind recall bandedges textaa)
    if(TICKTOCK_TIMEPIECE_HAS_KCRASH)
        list(APPEND _cases crash)
        # Preloaded into the process the case crash crashes on purpose, and
        # its restarts: no core, no systemd-coredump entry, no DrKonqi
        # (as tick-tock-table#114).
        enable_language(C)
        add_library(timepiece-no-core MODULE e2e/no-core.c)
        set_target_properties(timepiece-no-core PROPERTIES AUTOMOC OFF LINKER_LANGUAGE C PREFIX "")
    endif()
    # Output scales and layouts (handaa, screens): Plasma's kscreen-doctor.
    find_program(_kscreen_doctor kscreen-doctor)
    find_program(_python3 python3)
    if(_python3)
        execute_process(COMMAND ${_python3} -c "import gi; gi.require_version('Atspi', '2.0')" RESULT_VARIABLE _atspi_rc OUTPUT_QUIET ERROR_QUIET)
        if(_atspi_rc EQUAL 0)
            list(APPEND _cases a11y)
        endif()
        if(_kscreen_doctor AND TICKTOCK_TIMEPIECE_CAN_COMMIT_STATE)
            list(APPEND _cases screens)
        endif()
    endif()
    if(TICKTOCK_TIMEPIECE_CAN_COMMIT_STATE)
        list(PREPEND _cases show statuspie sliver flatpakplayer)
    else()
        message(STATUS "tick-tock-timepiece: e2e cases show, statuspie and sliver need Qt's private Gui headers here; left out")
    endif()
    # The tray cases need a real tray app (KStatusNotifierItem) and change the
    # input region after the first frame too.
    find_package(KF6StatusNotifierItem QUIET)
    find_package(Qt6 ${QT_MIN_VERSION} QUIET COMPONENTS Widgets)
    if(TICKTOCK_TIMEPIECE_CAN_COMMIT_STATE AND TARGET KF6::StatusNotifierItem AND TARGET Qt6::Widgets)
        add_executable(timepiece-test-trayapp e2e/trayapp.cpp)
        target_link_libraries(timepiece-test-trayapp PRIVATE Qt6::Widgets Qt6::DBus KF6::StatusNotifierItem)
        list(APPEND _cases tray touch traylive peek trayrules trayband plasmatray)
        set(_trayapp $<TARGET_FILE:timepiece-test-trayapp>)
    else()
        set(_trayapp none)
        message(STATUS "tick-tock-timepiece: the e2e case tray needs KF6StatusNotifierItem and Qt Widgets; left out")
    endif()
    if(TICKTOCK_TIMEPIECE_CAN_COMMIT_STATE)
        list(APPEND _cases traypie drag modifierdrag statuskey keyboardshow aim motion arrival announce parts facebeads timeformat idle)
        if(TICKTOCK_TIMEPIECE_HAVE_DEVICES)
            list(APPEND _cases devices) # Solid's fake backend stands in for the devices
        endif()
        # Stand-ins for UPower and PowerDevil, in Python with Gio.
        find_program(_python3_gio python3)
        if(_python3_gio)
            execute_process(COMMAND ${_python3_gio} -c "from gi.repository import Gio" RESULT_VARIABLE _gio_rc OUTPUT_QUIET ERROR_QUIET)
            if(_gio_rc EQUAL 0)
                list(APPEND _cases batterypie)
            endif()
        endif()
    endif()
    # The clock's home pie from the real tick-tock-home (integration decision
    # 42), when the build is given one: TICKTOCK_HOME_EXECUTABLE (its build's
    # bin also holds org.ticktock.homesearch) and TICKTOCK_INPUT_QML_DIR.
    set(TICKTOCK_HOME_EXECUTABLE "" CACHE FILEPATH "tick-tock-home, for the e2e case home")
    if(TARGET tick-tock-home)
        set(_home_app $<TARGET_FILE:tick-tock-home>)
    elseif(TICKTOCK_HOME_EXECUTABLE)
        set(_home_app ${TICKTOCK_HOME_EXECUTABLE})
    endif()
    if(TICKTOCK_TIMEPIECE_CAN_COMMIT_STATE AND _home_app)
        list(APPEND _cases home homemusic)
    else()
        message(STATUS "tick-tock-timepiece: the e2e case home needs tick-tock-home (TICKTOCK_HOME_EXECUTABLE) and org.ticktock.input; left out")
    endif()
    foreach(_case ${_cases})
        add_test(NAME tick-tock-timepiece.e2e.${_case}
            COMMAND sh "${CMAKE_CURRENT_SOURCE_DIR}/e2e/run-e2e.sh" ${_case}
                $<TARGET_FILE:tick-tock-timepiece> "${_qml_path}"
                ${_fake_input} $<TARGET_FILE:timepiece-test-window>
                "${CMAKE_CURRENT_SOURCE_DIR}/e2e" ${_trayapp})
        set_tests_properties(tick-tock-timepiece.e2e.${_case} PROPERTIES LABELS e2e TIMEOUT 180
            ENVIRONMENT "TICKTOCK_INPUT_MATRIX=${TICKTOCK_INPUT_MATRIX}")
    endforeach()
    # The band tips on the GPU path, at the live Dell's screen size, where
    # the clock's scale is fractional (TP-01).
    set_tests_properties(tick-tock-timepiece.e2e.bandedges PROPERTIES ENVIRONMENT
        "TICKTOCK_INPUT_MATRIX=${TICKTOCK_INPUT_MATRIX};TICKTOCK_TEST_SIZE=1366x768;TICKTOCK_TEST_EDGES=$<TARGET_FILE:timepiece-test-edges>")
    # Text without colour fringes on the translucent surface (TP-13).
    set_tests_properties(tick-tock-timepiece.e2e.textaa PROPERTIES ENVIRONMENT
        "TICKTOCK_INPUT_MATRIX=${TICKTOCK_INPUT_MATRIX};TICKTOCK_TEST_EDGES=$<TARGET_FILE:timepiece-test-edges>")
    # The hands at the fractional-scale workstation's 1.25, and 1.5, on an
    # output of 1366x768 logical (2026-12-13).
    if(_kscreen_doctor)
        # The band tips and ticks on whole device pixels at 1.25.
        add_test(NAME tick-tock-timepiece.e2e.bandedges-125
            COMMAND sh "${CMAKE_CURRENT_SOURCE_DIR}/e2e/run-e2e.sh" bandedges
                $<TARGET_FILE:tick-tock-timepiece> "${_qml_path}"
                ${_fake_input} $<TARGET_FILE:timepiece-test-window>
                "${CMAKE_CURRENT_SOURCE_DIR}/e2e" ${_trayapp})
        set_tests_properties(tick-tock-timepiece.e2e.bandedges-125 PROPERTIES LABELS e2e TIMEOUT 180
            ENVIRONMENT "TICKTOCK_INPUT_MATRIX=${TICKTOCK_INPUT_MATRIX};TICKTOCK_TEST_SIZE=1708x960;TICKTOCK_TEST_SCALE=1.25;TICKTOCK_TEST_EDGES=$<TARGET_FILE:timepiece-test-edges>")
        foreach(_scale 1.25 1.5)
            string(REPLACE "." "" _tag ${_scale})
            if(_scale STREQUAL "1.25")
                set(_size 1708x960)
            else()
                set(_size 2049x1152)
            endif()
            add_test(NAME tick-tock-timepiece.e2e.handaa-${_tag}
                COMMAND sh "${CMAKE_CURRENT_SOURCE_DIR}/e2e/run-e2e.sh" handaa
                    $<TARGET_FILE:tick-tock-timepiece> "${_qml_path}"
                    ${_fake_input} $<TARGET_FILE:timepiece-test-window>
                    "${CMAKE_CURRENT_SOURCE_DIR}/e2e" ${_trayapp})
            set_tests_properties(tick-tock-timepiece.e2e.handaa-${_tag} PROPERTIES LABELS e2e TIMEOUT 180
                ENVIRONMENT "TICKTOCK_INPUT_MATRIX=${TICKTOCK_INPUT_MATRIX};TICKTOCK_TEST_SIZE=${_size};TICKTOCK_TEST_SCALE=${_scale};TICKTOCK_TEST_EDGES=$<TARGET_FILE:timepiece-test-edges>")
        endforeach()
    endif()
    if(screens IN_LIST _cases)
        # The fractional-scale workstation's two outputs (2026-12-13).
        set_tests_properties(tick-tock-timepiece.e2e.screens PROPERTIES ENVIRONMENT
            "TICKTOCK_INPUT_MATRIX=${TICKTOCK_INPUT_MATRIX};TICKTOCK_TEST_SIZE=1920x1080;TICKTOCK_TEST_OUTPUTS=2")
    endif()
    if(arrival IN_LIST _cases)
        # Over the lock screen: The Timepiece draws only for the greeter's own
        # call, KWin's child kscreenlocker_greet. A stand-in by that name runs
        # the case's session, as KWin's child (run-e2e.sh).
        add_executable(timepiece-test-greeter e2e/greeter.cpp)
        target_link_libraries(timepiece-test-greeter PRIVATE Qt6::Core Qt6::DBus)
        set_target_properties(timepiece-test-greeter PROPERTIES OUTPUT_NAME kscreenlocker_greet
            RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/standin-greeter)
        add_test(NAME tick-tock-timepiece.e2e.lockoverlay
            COMMAND sh "${CMAKE_CURRENT_SOURCE_DIR}/e2e/run-e2e.sh" lockoverlay
                $<TARGET_FILE:tick-tock-timepiece> "${_qml_path}"
                ${_fake_input} $<TARGET_FILE:timepiece-test-window>
                "${CMAKE_CURRENT_SOURCE_DIR}/e2e" ${_trayapp})
        set_tests_properties(tick-tock-timepiece.e2e.lockoverlay PROPERTIES LABELS e2e TIMEOUT 180
            ENVIRONMENT "TICKTOCK_INPUT_MATRIX=${TICKTOCK_INPUT_MATRIX};TICKTOCK_TEST_GREETER=$<TARGET_FILE:timepiece-test-greeter>")
    endif()
    if(arrival IN_LIST _cases AND _kscreen_doctor AND _python3)
        # With the lock screen's login on the second of two outputs.
        add_test(NAME tick-tock-timepiece.e2e.arrival-two
            COMMAND sh "${CMAKE_CURRENT_SOURCE_DIR}/e2e/run-e2e.sh" arrival
                $<TARGET_FILE:tick-tock-timepiece> "${_qml_path}"
                ${_fake_input} $<TARGET_FILE:timepiece-test-window>
                "${CMAKE_CURRENT_SOURCE_DIR}/e2e" ${_trayapp})
        set_tests_properties(tick-tock-timepiece.e2e.arrival-two PROPERTIES LABELS e2e TIMEOUT 180
            ENVIRONMENT "TICKTOCK_INPUT_MATRIX=${TICKTOCK_INPUT_MATRIX};TICKTOCK_TEST_OUTPUTS=2")
    endif()
    if(motion IN_LIST _cases)
        # The presence transitions sampled at the workstation's 1.25 too:
        # 1600x1000, 1280x800 logical, as the case's window spots expect.
        add_test(NAME tick-tock-timepiece.e2e.motion-scaled
            COMMAND sh "${CMAKE_CURRENT_SOURCE_DIR}/e2e/run-e2e.sh" motion
                $<TARGET_FILE:tick-tock-timepiece> "${_qml_path}"
                ${_fake_input} $<TARGET_FILE:timepiece-test-window>
                "${CMAKE_CURRENT_SOURCE_DIR}/e2e" ${_trayapp})
        set_tests_properties(tick-tock-timepiece.e2e.motion-scaled PROPERTIES LABELS e2e TIMEOUT 180
            ENVIRONMENT "TICKTOCK_INPUT_MATRIX=${TICKTOCK_INPUT_MATRIX};TICKTOCK_TEST_SIZE=1600x1000;TICKTOCK_TEST_SCALE=1.25")
    endif()
    if(aim IN_LIST _cases)
        # The aim again at the workstation's fractional scale: 1.25 on a
        # 1708x960 output, 1366x768 logical.
        add_test(NAME tick-tock-timepiece.e2e.aim-scaled
            COMMAND sh "${CMAKE_CURRENT_SOURCE_DIR}/e2e/run-e2e.sh" aim
                $<TARGET_FILE:tick-tock-timepiece> "${_qml_path}"
                ${_fake_input} $<TARGET_FILE:timepiece-test-window>
                "${CMAKE_CURRENT_SOURCE_DIR}/e2e" ${_trayapp})
        set_tests_properties(tick-tock-timepiece.e2e.aim-scaled PROPERTIES LABELS e2e TIMEOUT 180
            ENVIRONMENT "TICKTOCK_INPUT_MATRIX=${TICKTOCK_INPUT_MATRIX};TICKTOCK_TEST_SIZE=1708x960;TICKTOCK_TEST_SCALE=1.25;TICKTOCK_TEST_PLACEMENTS=bottom-center left-bottom bottom-right")
    endif()
    if(parts IN_LIST _cases AND _kscreen_doctor)
        # The wide clock and its buttons as on the workstation it was seen on.
        add_test(NAME tick-tock-timepiece.e2e.parts-125
            COMMAND sh "${CMAKE_CURRENT_SOURCE_DIR}/e2e/run-e2e.sh" parts
                $<TARGET_FILE:tick-tock-timepiece> "${_qml_path}"
                ${_fake_input} $<TARGET_FILE:timepiece-test-window>
                "${CMAKE_CURRENT_SOURCE_DIR}/e2e" ${_trayapp})
        set_tests_properties(tick-tock-timepiece.e2e.parts-125 PROPERTIES LABELS e2e TIMEOUT 180
            ENVIRONMENT "TICKTOCK_INPUT_MATRIX=${TICKTOCK_INPUT_MATRIX};TICKTOCK_TEST_SIZE=1708x960;TICKTOCK_TEST_SCALE=1.25")
    endif()
    if(facebeads IN_LIST _cases AND _kscreen_doctor)
        # And the beads of the faces.
        add_test(NAME tick-tock-timepiece.e2e.facebeads-125
            COMMAND sh "${CMAKE_CURRENT_SOURCE_DIR}/e2e/run-e2e.sh" facebeads
                $<TARGET_FILE:tick-tock-timepiece> "${_qml_path}"
                ${_fake_input} $<TARGET_FILE:timepiece-test-window>
                "${CMAKE_CURRENT_SOURCE_DIR}/e2e" ${_trayapp})
        set_tests_properties(tick-tock-timepiece.e2e.facebeads-125 PROPERTIES LABELS e2e TIMEOUT 180
            ENVIRONMENT "TICKTOCK_INPUT_MATRIX=${TICKTOCK_INPUT_MATRIX};TICKTOCK_TEST_SIZE=1708x960;TICKTOCK_TEST_SCALE=1.25")
    endif()
    if(crash IN_LIST _cases)
        set_tests_properties(tick-tock-timepiece.e2e.crash PROPERTIES ENVIRONMENT
            "TICKTOCK_INPUT_MATRIX=${TICKTOCK_INPUT_MATRIX};TICKTOCK_TEST_NOCORE=$<TARGET_FILE:timepiece-no-core>")
    endif()
    if(home IN_LIST _cases)
        if(TICKTOCK_HOME_EXECUTABLE)
            get_filename_component(_home_bin "${TICKTOCK_HOME_EXECUTABLE}" DIRECTORY)
            set(_qml_path_home "${_qml_path}:${_home_bin}")
        else()
            set(_qml_path_home "${_qml_path}")
        endif()
        set_tests_properties(tick-tock-timepiece.e2e.home tick-tock-timepiece.e2e.homemusic PROPERTIES
            ENVIRONMENT "TICKTOCK_INPUT_MATRIX=${TICKTOCK_INPUT_MATRIX};TICKTOCK_HOME_APP=${_home_app};TICKTOCK_HOME_QMLPATH=${_qml_path_home}")
    endif()
else()
    message(STATUS "tick-tock-timepiece: the end-to-end tests need the host layer, kwin_wayland, the org.ticktock.pieengine, org.ticktock.controls and org.ticktock.input QML modules, the input matrix and tick-tock-input's ticktock-fake-input; skipped")
endif()
