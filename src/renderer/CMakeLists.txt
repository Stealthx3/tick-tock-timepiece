# SPDX-FileCopyrightText: Tick-Tock contributors
# SPDX-License-Identifier: GPL-2.0-or-later

# Renderer layer: QML module org.ticktock.timepiece. Depends on Qt and the core, never on Plasma.
ecm_add_qml_module(TickTockTimepieceQml URI "org.ticktock.timepiece" VERSION 0.1 GENERATE_PLUGIN_SOURCE)
target_sources(TickTockTimepieceQml PRIVATE moduleinfo.cpp moduleinfo.h)
target_link_libraries(TickTockTimepieceQml PRIVATE Qt6::Qml Qt6::Quick TickTock::TimepieceCore)
ecm_finalize_qml_module(TickTockTimepieceQml DESTINATION ${KDE_INSTALL_QMLDIR})
