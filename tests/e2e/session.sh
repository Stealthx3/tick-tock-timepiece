#!/bin/sh
# SPDX-FileCopyrightText: Tick-Tock contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# The nested session of run-e2e.sh: static text that reads its settings from
# the environment KWin passes down (TT_*). Writes "check <name> ok|FAIL ..."
# and "info ..." lines to $TT_HOME/result, then "done".
export QT_QPA_PLATFORM=wayland
dbus-update-activation-environment WAYLAND_DISPLAY QT_QPA_PLATFORM XDG_RUNTIME_DIR XDG_CONFIG_HOME XDG_DATA_HOME 2>/dev/null
h="$TT_HOME"; r="$h/result"; : >"$r"

prop() {
    dbus-send --session --print-reply=literal --dest=org.ticktock.Timepiece /Timepiece org.freedesktop.DBus.Properties.Get \
        string:org.ticktock.Timepiece "string:$1" 2>/dev/null | sed 's/^ *variant *//; s/^ *//; s/ *$//'
}
call() { # method [args...]
    m="$1"; shift
    dbus-send --session --print-reply --dest=org.ticktock.Timepiece /Timepiece "org.ticktock.Timepiece.$m" "$@" >/dev/null 2>&1
}
check() { # name expected actual
    if [ "$3" = "$2" ]; then echo "check $1 ok $3" >>"$r"; else echo "check $1 FAIL want '$2' got '$3'" >>"$r"; fi
}
checkmatch() { # name pattern actual
    case "$3" in
        $2) echo "check $1 ok $3" >>"$r" ;;
        *) echo "check $1 FAIL want '$2' got '$3'" >>"$r" ;;
    esac
}
info() { echo "info $*" >>"$r"; }
waitprop() { # name value [tenths of a second]
    i=0
    while [ "$i" -lt "${3:-40}" ]; do
        [ "$(prop "$1")" = "$2" ] && return 0
        sleep 0.1; i=$((i + 1))
    done
    return 1
}
cx() { echo "$1" | awk -F, '{ printf "%d", $1 + $3 / 2 }'; }
cy() { echo "$1" | awk -F, '{ printf "%d", $2 + $4 / 2 }'; }
# Do two "x,y,w,h" rectangles overlap?
overlaps() { printf '%s %s\n' "$1" "$2" | awk '{ split($1, a, ","); split($2, b, ","); print (a[1] < b[1] + b[3] && b[1] < a[1] + a[3] && a[2] < b[2] + b[4] && b[2] < a[2] + a[4]) ? "yes" : "no" }'; }

n=0
kwin_js() { # run a KWin script (the same API a person's scripts use)
    n=$((n + 1)); f="$h/script$n.js"; printf '%s\n' "$1" >"$f"
    id=$(dbus-send --session --print-reply=literal --dest=org.kde.KWin /Scripting org.kde.kwin.Scripting.loadScript \
        "string:$f" "string:tt-e2e-$n" 2>>"$h/scripting.log" | awk '{ print $NF }')
    dbus-send --session --print-reply --dest=org.kde.KWin "/Scripting/Script$id" org.kde.kwin.Script.run >/dev/null 2>>"$h/scripting.log" \
        || dbus-send --session --print-reply --dest=org.kde.KWin "/$id" org.kde.kwin.Script.run >/dev/null 2>>"$h/scripting.log"
    sleep 0.5
}
win() { # title, then JavaScript acting on w
    kwin_js "for (const w of workspace.windowList()) { if (w.caption === \"$1\") { $2 } }"
}
window() { # title [--player]
    "$TT_TESTWIN" "$@" >"$h/window-$1.log" 2>&1 &
    sleep 1.2
}
start_app() {
    QML_IMPORT_PATH="$TT_QMLPATH" QT_FORCE_STDERR_LOGGING=1 QT_LOGGING_RULES="org.ticktock.timepiece.host.debug=true" \
        WAYLAND_DEBUG="${TT_WAYLAND_DEBUG:-0}" \
        TICKTOCK_TIMEPIECE_COMMIT_STATE=1 "$TT_APP" --motion 0 "$@" >"$h/app.log" 2>&1 &
    i=0
    while [ "$i" -lt 50 ]; do
        dbus-send --session --print-reply --dest=org.freedesktop.DBus / org.freedesktop.DBus.NameHasOwner \
            string:org.ticktock.Timepiece 2>/dev/null | grep -q 'boolean true' && break
        sleep 0.2; i=$((i + 1))
    done
    sleep 1
}
clear_spot() { # moves a window to the top of the screen, out of the way
    win "$1" "w.setMaximize(false, false); w.fullScreen = false; w.frameGeometry = {x: $2, y: 40, width: 400, height: 300};"
}

case "$TT_CASE" in
show)
    start_app
    check presence placed "$(prop Presence)"
    check placement bottom-center "$(prop Placement)"
    check mapped "boolean true" "$(prop Mapped)"
    fp=$(prop Footprint); clock=$(prop ClockRect); band=$(prop StatusBandRect)
    info "footprint=$fp clock=$clock band=$band input=$(prop InputRegion)"
    check clock-in-the-middle 640 "$(cx "$clock")"
    check on-the-bottom-edge yes "$(echo "$fp" | awk -F, '{ print ($2 + $4 >= 790 && $2 + $4 <= 800) ? "yes" : "no" }')"
    check status-band-beside-the-clock yes "$(printf '%s %s\n' "$band" "$clock" | awk '{ split($1, b, ","); split($2, c, ","); print (b[3] > 0 && b[1] + b[3] <= c[1]) ? "yes" : "no" }')"
    check input-only-there "$fp" "$(prop InputRegion)"
    call Snapshot "string:$h/show-rest.png"
    # Rule 4.2: a click on the clock opens the home pie, a fan from the clock, and it stays open.
    x=$(cx "$clock"); y=$(cy "$clock")
    "$TT_FAKE" move "$x" "$y" sleep 150 click left sleep 500
    check home-open "boolean true" "$(prop PieOpen)"
    check which-pie home "$(prop OpenPie)"
    shape=$(prop PieShape); info "home fan: $shape"
    checkmatch fan-from-the-clock "edge-fan 270 $x,*" "$shape"
    "$TT_FAKE" move $((x - 60)) $((y - 160)) sleep 300
    call Snapshot "string:$h/show-home.png"
    # The first slice is at the far left; a click there chooses it.
    "$TT_FAKE" move $((x - 300)) $((y - 20)) sleep 200 click left sleep 500
    check home-closed "boolean false" "$(prop PieOpen)"
    checkmatch chose-apps "home:apps:*" "$(prop LastActivated)"
    ;;
statuspie)
    start_app
    band=$(prop StatusBandRect); x=$(cx "$band"); y=$(cy "$band")
    info "band=$band"
    # Rule 4.13: clicking the status band opens the status pie from the band.
    "$TT_FAKE" move "$x" "$y" sleep 150 click left sleep 500
    check status-open "boolean true" "$(prop PieOpen)"
    check which-pie status "$(prop OpenPie)"
    check eight-statuses "Wi-Fi|Bluetooth|Brightness|Volume|Do not disturb|Night light|Battery|Tray apps" "$(prop Slices)"
    shape=$(prop PieShape); info "status fan: $shape"
    checkmatch fan-from-the-band "edge-fan 270 $x,*" "$shape"
    "$TT_FAKE" move $((x - 12)) $((y - 230)) sleep 300
    call Snapshot "string:$h/statuspie.png"
    # Esc closes it.
    "$TT_FAKE" key 1 sleep 500
    check esc-closes "boolean false" "$(prop PieOpen)"
    # Volume holds one of the two top slots: just left of straight up.
    "$TT_FAKE" move "$x" "$y" sleep 150 click left sleep 400 move $((x - 12)) $((y - 250)) sleep 200 click left sleep 500
    checkmatch chose-volume "status:volume:status.open" "$(prop LastActivated)"
    ;;
dodge)
    window Alpha; window Beta
    start_app
    clear_spot Alpha 60; clear_spot Beta 700
    waitprop Placement bottom-center
    check rests-at-bottom-center bottom-center "$(prop Placement)"
    info "windows: $(prop Windows)"
    # A window over The Timepiece's spot: the nearest free placement.
    win Alpha "w.frameGeometry = {x: 400, y: 450, width: 480, height: 340};"
    waitprop Placement bottom-right
    info "windows: $(prop Windows)"
    check dodged-to-bottom-right bottom-right "$(prop Placement)"
    check reason dodged "$(prop Reason)"
    check covers-no-window no "$(overlaps "$(prop Footprint)" 400,450,480,340)"
    call Snapshot "string:$h/dodge-right.png"
    clear_spot Alpha 60
    waitprop Placement bottom-center 60
    check back-home bottom-center "$(prop Placement)"
    # Plate p. 94: with a browser at the bottom right, a window dragged over
    # the spot sends it past the bottom-right corner to the bottom left.
    win Beta "w.frameGeometry = {x: 950, y: 400, width: 330, height: 390};"
    sleep 0.3
    check browser-leaves-the-spot-free bottom-center "$(prop Placement)"
    win Alpha "w.frameGeometry = {x: 400, y: 450, width: 480, height: 340};"
    waitprop Placement bottom-left
    check dodged-to-bottom-left bottom-left "$(prop Placement)"
    check aligned-clock-at-the-corner yes "$(prop ClockRect | awk -F, '{ print ($1 <= 12) ? "yes" : "no" }')"
    call Snapshot "string:$h/dodge-left.png"
    # The space clears: it returns.
    clear_spot Alpha 60; clear_spot Beta 700
    waitprop Placement bottom-center 60
    check returns bottom-center "$(prop Placement)"
    check reason-home "default free" "$(prop Reason)"
    ;;
bead)
    window Alpha
    start_app --rebead-ms 1500
    win Alpha "w.setMaximize(true, true);"
    waitprop Presence bead
    info "windows: $(prop Windows)"
    check bead bead "$(prop Presence)"
    check bead-is-the-clock-only yes "$(prop InputRegion | awk -F, '{ print ($3 == 44 && $4 == 44) ? "yes" : "no" }')"
    call Snapshot "string:$h/bead.png"
    clock=$(prop ClockRect)
    "$TT_FAKE" move "$(cx "$clock")" "$(cy "$clock")" sleep 150 click left sleep 300 move 640 300 sleep 100
    check opened open-bead "$(prop Presence)"
    call Snapshot "string:$h/bead-open.png"
    waitprop Presence bead 40
    check folds-back bead "$(prop Presence)"
    clear_spot Alpha 60
    waitprop Presence placed
    check returns placed "$(prop Presence)"
    check returns-home bottom-center "$(prop Placement)"
    ;;
sliver)
    window Alpha --player
    start_app
    win Alpha "w.setMaximize(true, true);"
    waitprop Presence bead
    check bead-while-silent bead "$(prop Presence)"
    dbus-send --session --print-reply --dest=org.ticktock.TestWindow_Alpha /Window org.ticktock.TestWindow.SetPlaying boolean:true >/dev/null 2>&1
    waitprop Presence sliver
    info "windows: $(prop Windows) players: $(prop Players)"
    check sliver sliver "$(prop Presence)"
    fp=$(prop Footprint); info "sliver=$fp"
    check a-thin-line-on-the-edge yes "$(echo "$fp" | awk -F, '{ print ($4 <= 4 && $2 + $4 == 800) ? "yes" : "no" }')"
    call Snapshot "string:$h/sliver.png"
    # A push into the edge brings it back; it leaves when the pointer goes.
    # One fake-input connection for both moves: each new connection replugs
    # the pointer device, and the old pointer never sends a leave.
    "$TT_FAKE" move 640 799 sleep 1800 move 640 300 sleep 1000 &
    fake=$!
    waitprop Revealed "boolean true" 15
    check push-reveals "boolean true" "$(prop Revealed)"
    call Snapshot "string:$h/sliver-revealed.png"
    wait "$fake"
    waitprop Revealed "boolean false" 20
    check pointer-goes "boolean false" "$(prop Revealed)"
    dbus-send --session --print-reply --dest=org.ticktock.TestWindow_Alpha /Window org.ticktock.TestWindow.SetPlaying boolean:false >/dev/null 2>&1
    waitprop Presence bead
    check paused-bead bead "$(prop Presence)"
    ;;
behind)
    window Alpha
    start_app
    win Alpha "w.fullScreen = true;"
    waitprop Presence behind
    info "windows: $(prop Windows)"
    check behind-fullscreen behind "$(prop Presence)"
    check reason fullscreen "$(prop Reason)"
    check unmapped "boolean false" "$(prop Mapped)"
    clear_spot Alpha 60
    waitprop Presence placed
    check windowed-again placed "$(prop Presence)"
    check mapped-again "boolean true" "$(prop Mapped)"
    win Alpha "w.noBorder = true; w.frameGeometry = {x: 0, y: 0, width: 1280, height: 800};"
    waitprop Presence behind
    info "windows: $(prop Windows)"
    check behind-borderless behind "$(prop Presence)"
    check reason-borderless "borderless fullscreen" "$(prop Reason)"
    check unmapped-borderless "boolean false" "$(prop Mapped)"
    ;;
*)
    echo "check case FAIL unknown case $TT_CASE" >>"$r"
    ;;
esac
echo done >>"$r"
kill $(jobs -p) 2>/dev/null
exit 0
