# SPDX-FileCopyrightText: Tick-Tock contributors
# SPDX-License-Identifier: GPL-2.0-or-later

add_library(tick_tock_timepiece_core STATIC
    version.cpp
    placement.cpp
    outofway.cpp
    tray.cpp
)
add_library(TickTock::TimepieceCore ALIAS tick_tock_timepiece_core)
set_target_properties(tick_tock_timepiece_core PROPERTIES
    EXPORT_NAME TimepieceCore
    POSITION_INDEPENDENT_CODE ON
)
target_include_directories(tick_tock_timepiece_core PUBLIC
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>"
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}>"
    "$<INSTALL_INTERFACE:${KDE_INSTALL_INCLUDEDIR}/TickTock/Timepiece>"
)
target_compile_features(tick_tock_timepiece_core PUBLIC cxx_std_20)

install(TARGETS tick_tock_timepiece_core EXPORT TickTockTimepieceTargets ${KDE_INSTALL_TARGETS_DEFAULT_ARGS})
install(FILES
    ticktock_timepiece.h
    placement.h
    outofway.h
    outputkind.h
    tray.h
    "${CMAKE_CURRENT_BINARY_DIR}/ticktock_timepiece_version.h"
    DESTINATION "${KDE_INSTALL_INCLUDEDIR}/TickTock/Timepiece"
)
