// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// A crash a test causes on purpose leaves no core and starts no DrKonqi.
// Load it into the process the test crashes with LD_PRELOAD (it runs before
// main, after execve, which would reset a dumpable flag set by a wrapper).
//
// - RLIMIT_CORE 0: a core_pattern that writes a file writes none.
// - Not dumpable: the kernel skips the dump before any core_pattern, so a
//   pipe to systemd-coredump, which the kernel feeds whatever RLIMIT_CORE
//   says, is never run. With no systemd-coredump entry,
//   drkonqi-coredump-processor never starts and the user's real session gets
//   no "crashed" notification.
//
// KCrash in coredumpd mode only re-raises the signal, so this covers it; set
// KDE_DEBUG=1 as well, which stops KCrash from starting DrKonqi itself when
// core_pattern is a file.
//
// When TICKTOCK_NO_CORE_LOG is set, it says on stderr that it took effect.

#include <stdio.h>
#include <stdlib.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <unistd.h>

__attribute__((constructor)) static void ticktock_no_core(void)
{
    const struct rlimit none = {0, 0};
    const int limited = setrlimit(RLIMIT_CORE, &none) == 0;
    const int undumpable = prctl(PR_SET_DUMPABLE, 0, 0, 0, 0) == 0 && prctl(PR_GET_DUMPABLE, 0, 0, 0, 0) == 0;
    if (getenv("TICKTOCK_NO_CORE_LOG"))
        fprintf(stderr, "tick-tock-no-core: pid %d core limit %s, %s\n", (int)getpid(),
                limited ? "0" : "unchanged", undumpable ? "undumpable" : "STILL DUMPABLE");
}
