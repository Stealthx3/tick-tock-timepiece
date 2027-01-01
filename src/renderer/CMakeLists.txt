# SPDX-FileCopyrightText: Tick-Tock contributors
# SPDX-License-Identifier: GPL-2.0-or-later

# Renderer layer: QML module org.ticktock.timepiece. Depends on Qt and the core, never on Plasma.
ecm_add_qml_module(TickTockTimepieceQml URI "org.ticktock.timepiece" VERSION 0.1 GENERATE_PLUGIN_SOURCE
    DEPENDENCIES "org.ticktock.themes")
target_sources(TickTockTimepieceQml PRIVATE
    bandiconmodel.cpp bandiconmodel.h
    fingerpress.cpp fingerpress.h
    moduleinfo.cpp moduleinfo.h
    timepiececontroller.cpp timepiececontroller.h
)
# Timepiece.qml imports org.ticktock.pieengine (tick-tock-pie-engine's
# renderer) for its fans and org.ticktock.controls (tick-tock-controls'
# renderer) for the status pie's controls, and org.ticktock.themes
# (tick-tock-themes: ActiveTheme's look for the pies, ThemePalette's colours),
# and org.ticktock.input (tick-tock-input: PieInputArea, and GestureValues from
# matrix format 16), at run time.
ecm_target_qml_sources(TickTockTimepieceQml SOURCES Timepiece.qml ClockFace.qml ClockOutline.qml TimeFormat.qml TrayPeek.qml HotspotCard.qml HotspotQr.qml HoverOutline.qml HoverHint.qml ArrivalHalf.qml ArrivalPicture.qml)
target_link_libraries(TickTockTimepieceQml PRIVATE Qt6::Qml Qt6::Quick TickTock::TimepieceCore)
ecm_finalize_qml_module(TickTockTimepieceQml DESTINATION ${KDE_INSTALL_QMLDIR})
