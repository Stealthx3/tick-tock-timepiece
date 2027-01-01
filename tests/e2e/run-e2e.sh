#!/bin/sh
# SPDX-FileCopyrightText: Tick-Tock contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Milestone M4's exit check for The Timepiece, end to end in a headless nested
# KWin (kwin_wayland --virtual, 1280x800), with no KWin plugin. One case per run:
#   show       the clock and a status band at bottom center; the clock opens
#              the home pie as a hubless fan, and one click chooses in it
#   statuspie  the status band opens the status pie (eight statuses, left to
#              right); Esc closes it; a click chooses Volume
#   dodge      a window moved over The Timepiece makes it dodge to the nearest
#              free placement (bottom right), a second window sends it to the
#              bottom left (plate p. 94), and it returns when the space clears;
#              SIGTERM then ends it with exit code 0 and no TypeError (TP-17)
#   bead       a maximized window: the bead; a click opens it; left alone it
#              folds back; unmaximized it returns
#   sliver     a maximized window playing media (MPRIS): the sliver; a push into
#              the edge brings it back, and it leaves when the pointer goes
#   flatpakplayer  a player in another process than its window (a Flatpak
#              app's): the maximized window slivers by the player's DesktopEntry
#              against its desktop id, else by the bus name's stem against its
#              program; a player for no window changes nothing; each reason logged
#   behind     a fullscreen window, then a borderless fullscreen one: the
#              surface is unmapped; windowed again, it returns
#   tray       a tray app asking for attention shows in a band; a click
#              activates it; a right-click opens its own menu as a fan with a
#              hub naming it; choosing Open reaches the app (DBusMenu)
#   traylive   a tray app changes its menu while its pie is open: a label under
#              the pointer, an icon, a check, an entry disabled, gone or new,
#              many times a second; the pie follows with no slice moved, reads
#              the menu a few times a second, and not at all once closed
#   touch      fingers on KWin's touch screen: a pinch on the clock zooms it and
#              opens nothing; a hold opens a tray app's menu (in the band and
#              in the Tray apps ring), the status pie from a status icon, the
#              notifications' history from recall and Night light's pad, and is
#              no tap; held, slid and lifted it chooses; the clock's moves it
#   plasmatray a passive tray item with no setting shows as Plasma's system tray
#              has it (appletsrc, read live, in the tray applet of Plasma 6.6
#              and in the tray's own containment); in neither list or with no
#              file an app shows, a system item does not
#   trayband   a left click on a band of tray apps only starts no carry (the
#              input region stays The Timepiece's); Esc ends a carry
#   devices    removable devices on Solid's fake backend (devices.xml; no real
#              disk is touched): the glyph shows with a device; one device's pie
#              holds its actions, several one slice each, a drive's partitions
#              a slice each; Mount, a failed mount, Safely remove, and a drive
#              pulled out while mounted (one notice); the glyph goes with the last
#   batterypie the Battery pie on stand-ins for UPower and PowerDevil
#              (fakepower.py): Keyboard light, Keep awake naming the app that
#              blocks sleep and holding sleep and screen locking, the other
#              batteries and the battery's health
#   keyboardshow  the keyboard pie's Show keyboard, at standard and half
#              animation speed, with the pointer away from The Timepiece and
#              resting on the clock: KWin is asked (forceActivate) once it has
#              given the app the keyboard back, and the app keeps it; the clock
#              takes it again only once the pointer has left and comes back
#   statuskey  Meta+Alt+T (the KWin script) opens the status pie (TP-15)
#   handaa     the clock's hands anti-aliased in device pixels at scale
#              TICKTOCK_TEST_SCALE (handaa-125, handaa-150: 1.25, 1.5)
#   screens    two outputs, at scale 1 and 1.25: The Timepiece is on Plasma's
#              primary (kde_output_order_v1) and follows it, at each output's
#              ratio; when its output goes it is made again on the other, and
#              back when it returns (kscreen-doctor, python3)
#   announce   PropertiesChanged for the rectangles on their own (an icon, a
#              zoom, the bead dragged and flicked along its edge), one per frame
#              at most, each with its move's MoveMs and MoveEasing
#   parts      the wide digital face moved between side edges and corners, by
#              D-Bus and by dragging: the clock, the recall and the overview
#              buttons follow each other, whole, inside the footprint
#              (parts-125: the same at scale 1.25)
#   timeformat 12 or 24 hours as Plasma writes the time: its digital clock's
#              own choice, else the region's, both changed while it runs
#   idle       frames drawn while nothing happens: none for the classic face,
#              one a second for the detailed one, none while it cannot be seen
#   facebeads  the wide digital face standing on side edges, and each face's own
#              bead: its shape, 75 %, footprint and input region on all four
#              edges, another face while folded, a click at its end
#              (facebeads-125: the same at scale 1.25)
#   motion     each presence transition (dodge, home, bead, open bead, refold,
#              behind and back, sliver) sampled frame by frame at --motion 2:
#              it animates, from where it was drawn, to where it belongs
#              (motion-scaled: the same at 1.25)
#   arrival    after unlocking (a stand-in org.freedesktop.ScreenSaver): from
#              where the UnlockFrom call says to The Timepiece as it belongs, with
#              no input taken on the way; no call, an old one, one that cannot
#              be read, Ember Still, a click, a new lock, the bead, behind a
#              fullscreen app; from the second output (arrival-two)
#   aim        at six placements, the pointer on each drawn slice of the home,
#              Timepiece and status fans aims that slice, and the clock's hand
#              points at it, with the drawn order not the items' (aim-scaled:
#              the same at scale 1.25)
#   a11y       the clock, core buttons and band icons on the accessibility bus, an
#              icon Always show adds or removes, the status pie and the
#              Notifications ring (phase 7.1)
#   homemusic  with the real tick-tock-home: Music in the fan from the clock
#              starts the default music app, or says that it can't; is the
#              music control once a player opens under the open fan, whole on
#              screen at all ten placements; and the fan again when it goes
#   traypie    a right-click on the clock opens the Timepiece pie (eight slices);
#              Clock face, Digital changes the face; Move, Position, Top center moves it
#   bandedges  at 1366x768 (TICKTOCK_TEST_SIZE), five placements and three
#              zooms: the band's outer end is round (a semicircle) and
#              anti-aliased, its straight edges whole pixels, its ticks evenly spaced
#              (timepiece-test-edges, TICKTOCK_TEST_EDGES); bandedges-125: the
#              same at scale 1.25, in whole device pixels
#   textaa     the recall badge's count has no subpixel colour fringes (TP-13)
#   crash      a real fault: KCrash restarts it, the restart-loop guard stops it;
#              every crashed run is preloaded with timepiece-no-core
#              (TICKTOCK_TEST_NOCORE), so it leaves no core and no DrKonqi
# Windows are moved, maximized and made fullscreen through KWin scripting, and
# the pointer is driven through KWin's fake-input protocol. The Timepiece's
# state is read from its D-Bus object (org.ticktock.Timepiece).
#
# Usage: run-e2e.sh <case> <tick-tock-timepiece> <qml import path>
#                   <ticktock-fake-input (tick-tock-input)> <timepiece-test-window> <e2e folder>
#                   [<timepiece-test-trayapp>]
# TICKTOCK_TEST_SIZE=<w>x<h> sets the screen (1280x800; for looking, the checks
# expect the default); TICKTOCK_TEST_OUTPUTS=<n> starts n outputs (1);
# TICKTOCK_TEST_SCALE=<s> is read by the cases that set the output's scale
# (kscreen-doctor; the size is then in device pixels);
# TICKTOCK_TEST_KEEP=<dir> keeps the logs and snapshots there;
# TICKTOCK_WAYLAND_DEBUG=1 traces the app's Wayland requests into app.log;
# TICKTOCK_KWIN_LOGGING=<rules> sets KWin's logging rules (kwin.log).
set -u
CASE="$1"; APP="$2"; QMLPATH="$3"; FAKE="$4"; TESTWIN="$5"; E2E="$6"; TRAYAPP="${7:-none}"
# The home case: tick-tock-home (tick-tock-home-search) and its QML path.
HOMEAPP="${TICKTOCK_HOME_APP:-}"
QMLPATH="${TICKTOCK_HOME_QMLPATH:-$QMLPATH}"

if [ -n "${TICKTOCK_TEST_KEEP:-}" ]; then
    home="$TICKTOCK_TEST_KEEP/$CASE"; rm -rf "$home"; mkdir -p "$home"
else
    home=$(mktemp -d); trap 'rm -rf "$home"' EXIT
fi
mkdir -p "$home/config" "$home/runtime" "$home/data"
chmod 700 "$home/runtime"

# A session that stands still says nothing about where. Shortly before the limit
# its processes are listed, each with its age, its state, what it waits for in
# the kernel and its command line, and the result so far shows the last thing
# that was done (a time with every line).
LIMIT=150
stalled() {
    read -r up _ </proc/uptime
    hz=$(getconf CLK_TCK)
    for e in $(grep -lsz "^XDG_RUNTIME_DIR=$home/runtime\$" /proc/[0-9]*/environ); do
        p="${e%/environ}"
        # Fields after the name, which may hold spaces: state, parent, ..., start time.
        rest=$(sed 's/^.*) //' "$p/stat" 2>/dev/null) || continue
        # shellcheck disable=SC2086
        set -- $rest
        [ $# -ge 20 ] || continue
        printf '%6s parent %6s  %5s s  %s  %-24s %s\n' "${p#/proc/}" "$2" $((${up%.*} - ${20} / hz)) "$1" \
            "$(cat "$p/wchan" 2>/dev/null)" "$(tr '\0\n' '  ' <"$p/cmdline" 2>/dev/null | cut -c1-300)"
    done
}
( # No output of the test's own held open, and no sleep left behind.
    sleep $((LIMIT - 5)) & nap=$!
    trap 'kill "$nap" 2>/dev/null; exit 0' TERM
    wait "$nap" && stalled >"$home/stalled"
) >/dev/null 2>&1 &
watchdog=$!

# One desktop for KWin and every program the case starts, as startplasma sets
# it. KWin and tick-tock-home share KService's database, and which
# mimeapps.list files belong in it depends on XDG_CURRENT_DESKTOP. Set for home
# alone, each took the other's database for out of date and built it again,
# over and over, and kbuildsycoca6 in the case waited for its lock for minutes
# (2026-12-16). Not for the bus: the services it starts stay as they were (with
# it, Arch's KDE portal held The Timepiece's start).
desktop=""
[ "$CASE" = homemusic ] && desktop="XDG_CURRENT_DESKTOP=KDE XDG_MENU_PREFIX=plasma-"

# keyboardshow: KWin's own /VirtualKeyboard, with an input method set up (one
# that shows nothing), in tablet mode, which shows the keyboard's glyph.
if [ "$CASE" = keyboardshow ]; then
    printf '#!/bin/sh\nexec sleep 600\n' >"$home/input-method"; chmod +x "$home/input-method"
    printf '[Desktop Entry]\nType=Application\nName=Test input method\nExec=%s\n' "$home/input-method" >"$home/input-method.desktop"
    printf '[Wayland]\nInputMethod=%s\n\n[Input]\nTabletMode=on\n' "$home/input-method.desktop" >"$home/config/kwinrc"
fi

# lockoverlay: the session runs under a stand-in for the lock screen's
# greeter, which KWin starts as its child (tests/e2e/greeter.cpp).
session="$E2E/session.sh"
[ "$CASE" = lockoverlay ] && session="${TICKTOCK_TEST_GREETER:?the stand-in greeter} $E2E/session.sh"

SIZE="${TICKTOCK_TEST_SIZE:-1280x800}"
OUTPUTS="${TICKTOCK_TEST_OUTPUTS:-1}"
TT_WAYLAND_DEBUG="${TICKTOCK_WAYLAND_DEBUG:-0}" TT_E2E="$E2E" TT_HOME="$home" TT_CASE="$CASE" TT_APP="$APP" TT_QMLPATH="$QMLPATH" TT_FAKE="$FAKE" TT_TESTWIN="$TESTWIN" TT_TRAYAPP="$TRAYAPP" TT_HOMEAPP="$HOMEAPP" TT_EDGES="${TICKTOCK_TEST_EDGES:-}" TT_NOCORE="${TICKTOCK_TEST_NOCORE:-}" \
XDG_CONFIG_HOME="$home/config" XDG_DATA_HOME="$home/data" XDG_STATE_HOME="$home/state" XDG_RUNTIME_DIR="$home/runtime" KWIN_WAYLAND_NO_PERMISSION_CHECKS=1 LIBGL_ALWAYS_SOFTWARE=1 \
    QT_FORCE_STDERR_LOGGING=1 QT_LOGGING_RULES="${TICKTOCK_KWIN_LOGGING:-}" timeout "$LIMIT" dbus-run-session -- env $desktop kwin_wayland --virtual --width "${SIZE%x*}" --height "${SIZE#*x}" --output-count "$OUTPUTS" --no-lockscreen \
    --exit-with-session "$session" >"$home/kwin.log" 2>&1
kill "$watchdog" 2>/dev/null

echo "--- result ($CASE)"; cat "$home/result" 2>/dev/null
# A binding loop leaves values that are no longer true (2026-12-16).
loops=$(grep 'Binding loop detected' "$home/app.log" 2>/dev/null)
if [ -n "$loops" ]; then
    echo "--- a binding loop in the app:"; echo "$loops" | sort | uniq -c | head
    exit 1
fi
# Every check the session made is a line "check <name> ok|FAIL <detail>".
if [ -s "$home/result" ] && ! grep -q '^check .* FAIL' "$home/result" && grep -q '^done' "$home/result"; then
    echo "ok: $CASE"
    exit 0
fi
if [ -s "$home/stalled" ]; then
    echo "--- still running after $((LIMIT - 5)) s of $LIMIT"; sort -n "$home/stalled"
fi
echo "--- app"; tail -n 30 "$home/app.log" 2>/dev/null
for log in home sycoca kded trayapp-out; do # homemusic's: tick-tock-home, kbuildsycoca6; trayrules': kded6, the tray app
    if [ -s "$home/$log.log" ]; then echo "--- $log"; tail -n 40 "$home/$log.log"; fi
done
echo "--- kwin"; grep -v '^dbus-daemon' "$home/kwin.log" | tail -n 15
exit 1
