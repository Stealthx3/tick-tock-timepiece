# SPDX-FileCopyrightText: Tick-Tock contributors
# SPDX-License-Identifier: GPL-2.0-or-later
# KWin grants the window-management protocol only when the desktop file's Exec
# is the running binary's full path. Installs the host into a scratch DESTDIR
# and checks that. Variables: HOST_BUILD (the host's build dir), STAGE.
file(REMOVE_RECURSE "${STAGE}")
set(ENV{DESTDIR} "${STAGE}")
execute_process(COMMAND "${CMAKE_COMMAND}" -P "${HOST_BUILD}/cmake_install.cmake"
    RESULT_VARIABLE result OUTPUT_QUIET)
if(result)
    message(FATAL_ERROR "install failed: ${result}")
endif()
file(GLOB_RECURSE desktop "${STAGE}/*org.ticktock.Timepiece.desktop")
if(NOT desktop)
    message(FATAL_ERROR "no desktop file installed")
endif()
file(STRINGS "${desktop}" exec REGEX "^Exec=")
string(REPLACE "Exec=" "" exec "${exec}")
if(NOT IS_ABSOLUTE "${exec}")
    message(FATAL_ERROR "Exec is not absolute: ${exec}")
endif()
if(NOT EXISTS "${STAGE}${exec}")
    message(FATAL_ERROR "Exec is not the installed binary: ${exec}")
endif()
