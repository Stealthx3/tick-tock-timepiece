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
ask() { # method [args...]: its string reply
    m="$1"; shift
    dbus-send --session --print-reply=literal --dest=org.ticktock.Timepiece /Timepiece "org.ticktock.Timepiece.$m" "$@" 2>/dev/null | sed 's/^ *//; s/ *$//'
}
outward() { # cx cy x y: fake-input moves from (x, y) straight away from (cx, cy), past the rim and the notch (rule 2.14)
    awk -v cx="$1" -v cy="$2" -v x="$3" -v y="$4" 'BEGIN {
        r = sqrt((x - cx) ^ 2 + (y - cy) ^ 2)
        for (d = 20; d <= 300; d += 20)
            printf " move %d %d sleep 20", x + (x - cx) / r * d, y + (y - cy) / r * d
    }'
}
outward_room() { # cx cy x y: as outward, but where that runs off the screen it turns, by up to 90°, to where there is room
    # A pull is measured from the center in any direction (tick-tock-controls'
    # PullModel), so a user near an edge pulls aside. Straight on, the pull of
    # a slice that faces a near edge stops at the edge short of the notch
    # (the devices case: the USB stick's Safely remove, the lower half of a
    # round pie 235 px above the bottom edge, its notch 320 px out).
    _s=${TICKTOCK_TEST_SIZE:-1280x800}
    awk -v cx="$1" -v cy="$2" -v x="$3" -v y="$4" -v w="${_s%x*}" -v h="${_s#*x}" 'BEGIN {
        pi = atan2(0, -1); r = sqrt((x - cx) ^ 2 + (y - cy) ^ 2); far = r + 300
        base = atan2(y - cy, x - cx)
        for (k = 0; k <= 36; k++) {
            a = base + (k % 2 ? 1 : -1) * int((k + 1) / 2) * 5 * pi / 180
            tx = cx + far * cos(a); ty = cy + far * sin(a)
            if (tx >= 2 && tx <= w - 3 && ty >= 2 && ty <= h - 3) break
        }
        for (i = 1; i <= 15; i++)
            printf " move %d %d sleep 20", x + (tx - x) * i / 15, y + (ty - y) * i / 15
    }'
}
px() { echo "$1" | cut -d, -f1; }
py() { echo "$1" | cut -d, -f2; }
# Every line of the result ends in the time since the session started, so a run
# that stops shows where the time went (homemusic, 2026-12-16: see run-e2e.sh).
now_cs() { read -r _up _ </proc/uptime; echo "${_up%.*}${_up#*.}"; } # hundredths of a second
started=$(now_cs)
say() {
    _cs=$(($(now_cs) - started))
    printf '%s [%d.%02d s]\n' "$*" $((_cs / 100)) $((_cs % 100)) >>"$r"
}
check() { # name expected actual
    if [ "$3" = "$2" ]; then say "check $1 ok $3"; else say "check $1 FAIL want '$2' got '$3'"; fi
}
checkmatch() { # name pattern actual
    case "$3" in
        $2) say "check $1 ok $3" ;;
        *) say "check $1 FAIL want '$2' got '$3'" ;;
    esac
}
info() { say "info $*"; }
step() { say "step $*"; } # what the case does next, where that can take long
waitprop() { # name value [tenths of a second]
    i=0
    while [ "$i" -lt "${3:-40}" ]; do
        [ "$(prop "$1")" = "$2" ] && return 0
        sleep 0.1; i=$((i + 1))
    done
    return 1
}
setting() { # group key value|--delete: written as System Settings writes it
    # Not `kwriteconfig6 --notify`: it can exit before its signal leaves
    # (about 1 in 8 lost on the Dell), so the signal is sent with gdbus,
    # which waits until it is out.
    g="$1"; k="$2"; shift 2
    kwriteconfig6 --file ticktockrc --group "$g" --key "$k" "$@"
    gdbus emit --session --object-path /ticktockrc --signal org.kde.kconfig.notify.ConfigChanged "{'$g': [b'$k']}"
}
# No system bus: the machine's own NetworkManager, BlueZ and UPower stay out.
export DBUS_SYSTEM_BUS_ADDRESS=unix:path=/nonexistent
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
# Stand-ins for the settings programs the Timepiece starts (Configure…, the
# Notifications slice): they only record how they were called.
mkdir -p "$h/stubs"
for stub in systemsettings kcmshell6; do
    printf '#!/bin/sh\necho "%s $*" >>"%s/launch.log"\n' "$stub" "$h" >"$h/stubs/$stub"
    chmod +x "$h/stubs/$stub"
done
start_app() {
    set -- "$TT_APP" ${TT_MOTION_ARGS---motion 0} "$@"
    if [ -n "${no_core:-}" ]; then
        # A run the case crashes on purpose (and so its restarts, which
        # inherit the environment): no core limit, and timepiece-no-core
        # preloaded, which makes it undumpable before main. Under
        # systemd-coredump the kernel ignores RLIMIT_CORE, and every entry
        # there starts DrKonqi's notification in the real session. KDE_DEBUG:
        # KCrash starts no DrKonqi itself. env execs: $! stays the app.
        ulimit -c 0
        set -- env LD_PRELOAD="$TT_NOCORE${LD_PRELOAD:+:$LD_PRELOAD}" TICKTOCK_NO_CORE_LOG=1 KDE_DEBUG=1 "$@"
    fi
    PATH="$h/stubs:$PATH" QML_IMPORT_PATH="$TT_QMLPATH" QT_FORCE_STDERR_LOGGING=1 QT_LOGGING_RULES="org.ticktock.timepiece.host.debug=true" \
        WAYLAND_DEBUG="${TT_WAYLAND_DEBUG:-0}" \
        TICKTOCK_TIMEPIECE_COMMIT_STATE=1 "$@" >>"$h/app.log" 2>&1 &
    app_pid=$!
    i=0
    while [ "$i" -lt 50 ]; do
        dbus-send --session --print-reply --dest=org.freedesktop.DBus / org.freedesktop.DBus.NameHasOwner \
            string:org.ticktock.Timepiece 2>/dev/null | grep -q 'boolean true' && break
        sleep 0.2; i=$((i + 1))
    done
    sleep 1
}
stop_app() { # stops the app start_app started, and waits until its name is gone
    kill "$app_pid" 2>/dev/null
    i=0
    while [ "$i" -lt 50 ] && dbus-send --session --print-reply --dest=org.freedesktop.DBus / org.freedesktop.DBus.NameHasOwner \
        string:org.ticktock.Timepiece 2>/dev/null | grep -q 'boolean true'; do
        sleep 0.1; i=$((i + 1))
    done
}
clear_spot() { # moves a window to the top of the screen, out of the way
    win "$1" "w.setMaximize(false, false); w.fullScreen = false; w.frameGeometry = {x: $2, y: 40, width: 400, height: 300};"
}

# One fake input device for the whole session, as a computer keeps its
# mouse: the nested KWin has none of its own, and each $TT_FAKE call adds one
# and takes it away again, so the seat would gain and lose its pointer with
# every call (tick-tock-table#141, tick-tock-home-search#130). Every case
# starts its programs after it.
"$TT_FAKE" sleep 600000 &
input_holder=$!
trap 'kill $input_holder 2>/dev/null' EXIT

case "$TT_CASE" in
show)
    # The controls' speed: [Animation] AllEffects in ticktockrc, through
    # tick-tock-controls' AnimationSpeed (slower is 2).
    mkdir -p "$XDG_CONFIG_HOME"
    printf '[Animation]\nAllEffects=slower\n' >>"$XDG_CONFIG_HOME/ticktockrc"
    start_app
    check presence placed "$(prop Presence)"
    # The time comes from Plasma's clock: the session's time, to the minute
    # (either side of a minute boundary).
    now=$(date +%H:%M); before=$(date -d '1 minute ago' +%H:%M); shown=$(prop ClockTime)
    [ "$shown" = "$before" ] && now="$before"
    check clock-time "$now" "$shown"
    check placement bottom-center "$(prop Placement)"
    check mapped "boolean true" "$(prop Mapped)"
    checkmatch controls-speed-from-ticktockrc "* 2" "$(prop ControlsMotionScale)"
    # [Timepiece] Size and IconOrder, written elsewhere, apply live.
    w=$(prop ClockRect | cut -d, -f3)
    setting Timepiece Size large
    setting Timepiece IconOrder "battery,volume"
    sleep 1
    check size-live large "$(prop Size)"
    check size-scales-the-clock $((w * 5 / 4)) "$(prop ClockRect | cut -d, -f3)"
    check order-live "battery|volume" "$(prop IconOrder)"
    setting Timepiece Size --delete
    setting Timepiece IconOrder --delete
    sleep 1
    check size-back theme "$(prop Size)"
    # [Layouts], as System Settings writes it, applies at the next open.
    setting Layouts timepiece-status "item:battery,item:wifi"
    sleep 1
    call OpenFan string:status
    sleep 0.5
    check stored-layout "Battery|Wi-Fi" "$(prop Slices)"
    "$TT_FAKE" key 1 sleep 500
    setting Layouts timepiece-status --delete
    sleep 0.5
    # A change whose notification never came: kwriteconfig6 --notify can exit
    # before its signal leaves (tick-tock-table#117). Written here with no
    # notification at all, it shows nowhere until a fan is about to open,
    # which reads the file again: what the pie shows and writes back starts
    # from the file. Exactly one reread finds something: a second fan, and
    # the earlier ones, find nothing new.
    kwriteconfig6 --file ticktockrc --group Timepiece --key Face detailed
    kwriteconfig6 --file ticktockrc --group Timepiece --key AlwaysShow "battery,volume"
    sleep 1
    check unnotified-not-yet-shown "classic volume" "$(prop Face) $(prop AlwaysShown)"
    call OpenFan string:tray
    sleep 0.5
    check unnotified-read-at-open "detailed battery,volume" "$(prop Face) $(prop AlwaysShown)"
    "$TT_FAKE" key 1 sleep 500
    call OpenFan string:status
    sleep 0.5
    "$TT_FAKE" key 1 sleep 500
    check unnotified-reread-once 1 "$(grep -c 'ticktockrc changed with no notification heard: face alwaysShown$' "$h/app.log")"
    check reread-finds-nothing-else 1 "$(grep -c 'ticktockrc changed with no notification heard' "$h/app.log")"
    setting Timepiece Face --delete
    setting Timepiece AlwaysShow --delete
    sleep 1
    check notified-back "classic volume" "$(prop Face) $(prop AlwaysShown)"
    # Decision 19: the output it is on, for tick-tock-notifications, and its change signal.
    checkmatch screen-named "?*" "$(prop Screen)"
    info "screen=$(prop Screen)"
    check screen-changed-signal 'signal name="ScreenChanged"' "$(dbus-send --session --print-reply=literal --dest=org.ticktock.Timepiece /Timepiece org.freedesktop.DBus.Introspectable.Introspect 2>/dev/null | grep -o 'signal name="ScreenChanged"')"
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
    # No tick-tock-home here (or not yet with SummonAnchored): the placeholder
    # home pie opens in The Timepiece itself.
    check home-pie-here "boolean false" "$(prop HomeExternal)"
    shape=$(prop PieShape); info "home fan: $shape"
    # Rule 4.2: no hub; the clock takes its place.
    checkmatch fan-from-the-clock "edge-fan 270 $x,* hubless" "$shape"
    "$TT_FAKE" move $((x - 60)) $((y - 160)) sleep 300
    call Snapshot "string:$h/show-home.png"
    # The first slice is at the far left; a click there chooses it.
    "$TT_FAKE" move $((x - 300)) $((y - 20)) sleep 200 click left sleep 500
    check home-closed "boolean false" "$(prop PieOpen)"
    checkmatch chose-apps "home:apps:*" "$(prop LastActivated)"
    # The Timepiece's speed without --motion: [Animation] AllEffects (slower,
    # seeded above; the older key, read while Plasma's kdeglobals
    # AnimationDurationFactor is absent and MovedToPlasma is not true), then its own [Timepiece] TimepieceSpeed over it.
    stop_app
    TT_MOTION_ARGS= start_app
    checkmatch speed-from-all-effects "* 2" "$(prop MotionScale)"
    stop_app
    printf '[Timepiece]\nTimepieceSpeed=fast\n' >>"$XDG_CONFIG_HOME/ticktockrc"
    TT_MOTION_ARGS= start_app
    checkmatch speed-of-its-own "* 0.666*" "$(prop MotionScale)"
    checkmatch controls-keep-their-speed "* 2" "$(prop ControlsMotionScale)"
    # Each step the settings page offers, changed while it runs, and an old
    # stored slow (no longer offered: half speed).
    for step in "off 0" "slower 2" "standard 1" "slow 2" "faster 0.5" "fast 0.666*"; do
        setting Timepiece TimepieceSpeed "${step% *}"
        for _ in $(seq 1 30); do
            case "$(prop MotionScale)" in "double ${step#* }") break ;; esac
            sleep 0.1
        done
        checkmatch "live-speed-${step% *}" "double ${step#* }" "$(prop MotionScale)"
    done
    ;;
statuspie)
    window Notifications --notifications 0 # Do not disturb's source (a stand-in)
    start_app
    band=$(prop StatusBandRect); x=$(cx "$band"); y=$(cy "$band")
    info "band=$band"
    # Rule 4.12: with no NetworkManager, BlueZ or UPower here nothing is off
    # or in use, so only what always shows (Volume).
    check glyphs-only-always-shown volume "$(prop StatusGlyphs)"
    # Rule 4.13: clicking the status band opens the status pie from the band,
    # beside the icons: an icon opens its own pie.
    ex=$(echo "$band" | awk -F, '{ print $1 + 3 }')
    "$TT_FAKE" move "$ex" "$y" sleep 150 click left sleep 500
    check indicator-or-status status "$(prop OpenPie)"
    "$TT_FAKE" key 1 sleep 500
    "$TT_FAKE" move "$x" "$y" sleep 150 click left sleep 500
    check indicator-pie ind:volume "$(prop OpenPie)"
    call Snapshot "string:$h/indicator-pie.png"
    "$TT_FAKE" key 1 sleep 500
    "$TT_FAKE" move "$ex" "$y" sleep 150 click left sleep 500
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
    # Live values (rule 4.13). Do not disturb is a flip slice: a click flips
    # it over org.ticktock.Notifications (SetDoNotDisturb), and the pie stays open.
    "$TT_FAKE" move "$ex" "$y" sleep 150 click left sleep 500
    info "status values: $(prop StatusValues)"
    p=$(ask SlicePoint "string:Do not disturb")
    "$TT_FAKE" move "$(px "$p")" "$(py "$p")" sleep 150 click left sleep 600
    checkmatch dnd-on "*do-not-disturb=1.00*" "$(prop StatusValues)"
    check flip-stays-open "boolean true" "$(prop PieOpen)"
    checkmatch dnd-reached-notifications "*boolean true*" "$(dbus-send --session --print-reply=literal --dest=org.ticktock.Notifications /Notifications org.freedesktop.DBus.Properties.Get string:org.ticktock.Notifications string:DoNotDisturb 2>/dev/null)"
    check dnd-not-written-here no "$(grep -qs DoNotDisturb "$XDG_CONFIG_HOME/tick-tock-notificationsrc" "$XDG_CONFIG_HOME/ticktockrc" && echo yes || echo no)"
    # Switched elsewhere (DoNotDisturbChanged): the flip follows.
    dbus-send --session --type=method_call --dest=org.ticktock.Notifications /Notifications org.ticktock.Notifications.SetDoNotDisturb boolean:false
    sleep 0.5
    checkmatch dnd-follows "*do-not-disturb=0.00*" "$(prop StatusValues)"
    # Volume holds one of the two top slots and opens the dial in the pie's
    # place (tick-tock-controls); Esc brings the status pie back.
    # Without tick-tock-controls' desktop bindings (org.ticktock.controls.desktop
    # not built), Volume stays a placeholder slice that only reports its choice.
    p=$(ask SlicePoint "string:Volume")
    "$TT_FAKE" move "$(px "$p")" "$(py "$p")" sleep 150 click left sleep 600
    case "$(prop StatusValues)" in
    *output-volume*)
        check volume-opens-the-dial dial "$(prop ActiveControl)"
        checkmatch dial-in-place "control *" "$(prop PieShape)"
        call Snapshot "string:$h/statuspie-dial.png"
        "$TT_FAKE" key 1 sleep 500
        check back-to-the-status-pie "" "$(prop ActiveControl)"
        check eight-again "Wi-Fi|Bluetooth|Brightness|Volume|Do not disturb|Night light|Battery|Tray apps" "$(prop Slices)"
        "$TT_FAKE" key 1 sleep 500
        check esc-closes-again "boolean false" "$(prop PieOpen)"
        ;;
    *)
        info "no output-volume binding: Volume is a placeholder"
        checkmatch chose-volume "status:volume:status.open" "$(prop LastActivated)"
        ;;
    esac
    # Rule 4.13 (artbook 5.12): holding Night light opens its hub pad, the
    # NightLight pair binding of tick-tock-controls, in the pie's place.
    case "$(prop StatusValues)" in
    *night-light=*)
        "$TT_FAKE" move "$ex" "$y" sleep 150 click left sleep 500
        p=$(ask SlicePoint "string:Night light")
        "$TT_FAKE" move "$(px "$p")" "$(py "$p")" sleep 150 down left sleep 900 up left sleep 400
        check night-light-hold-opens-the-pad hub-pad "$(prop ActiveControl)"
        call Snapshot "string:$h/statuspie-pad.png"
        "$TT_FAKE" key 1 sleep 500
        ;;
    *)
        info "no night-light pair binding: the hold has no pad to open"
        ;;
    esac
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
    # TP-17: SIGTERM ends the app cleanly (the exit order: the QML goes before
    # what it binds to); no TypeError from bindings re-evaluated at exit.
    kill "$app_pid"
    wait "$app_pid"
    check sigterm-exit-clean 0 "$?"
    check no-errors-at-exit 0 "$(grep -c -E 'TypeError|Cannot read property' "$h/app.log")"
    ;;
covering)
    # Rule 4.17 (artbook 5.12): a dialog counts as its parent window; an
    # overlap of 8 px or less does not cover.
    window Alpha --dialog
    start_app
    clear_spot Alpha 60; clear_spot "Alpha dialog" 700
    waitprop Placement bottom-center
    info "windows: $(prop Windows)"
    check rests bottom-center "$(prop Placement)"
    win "Alpha dialog" "w.frameGeometry = {x: 500, y: 600, width: 300, height: 190};"
    waitprop Placement bottom-right
    info "windows: $(prop Windows)"
    check dialog-covers bottom-right "$(prop Placement)"
    clear_spot "Alpha dialog" 700
    waitprop Placement bottom-center 60
    check back bottom-center "$(prop Placement)"
    f=$(prop Footprint); fy=$(echo "$f" | cut -d, -f2)
    win Alpha "w.frameGeometry = {x: 400, y: $((fy + 8 - 300)), width: 480, height: 300};"
    sleep 1
    check eight-px-does-not-cover bottom-center "$(prop Placement)"
    win Alpha "w.frameGeometry = {x: 400, y: $((fy + 20 - 300)), width: 480, height: 300};"
    waitprop Placement bottom-right
    check more-covers bottom-right "$(prop Placement)"
    ;;
zoom)
    # Rule 1.15 on The Timepiece (maintainer decisions, 2026-11-30): Ctrl and
    # the wheel over the bare clock zoom the clock, and it is saved as the
    # person's setting; each fan keeps its own zoom; at a fan zoom where the
    # fan would be cut off it moves to fit.
    # The clock takes the keyboard only while the pointer is over it
    # (maintainer decision, 2026-12-01), and typing goes back to the active
    # app once it leaves.
    # A clock zoom saved by an earlier version, in [Timepiece] Zoom, moves once
    # to the pie engine's [Pie][Zoom] timepiece/clock (integration decision,
    # 2026-12-01) and is never lost.
    mkdir -p "$XDG_CONFIG_HOME"
    # Decision 18: the rest of ticktock-timepiecerc moves into [Timepiece] of
    # ticktockrc, its tray apps into [Timepiece][TrayApps], and the older file
    # is renamed to .migrated, never deleted.
    printf '[Timepiece]\nZoom=1.5\nMoveModifier=alt\n\n[TrayApps][an-app]\nVisibility=never\n' >>"$XDG_CONFIG_HOME/ticktock-timepiecerc"
    window Typer
    start_app
    checkmatch old-zoom-kept "* 1.5" "$(prop Zoom)"
    checkmatch old-zoom-moved "*timepiece/clock=1.5*" "$(cat "$XDG_CONFIG_HOME/ticktockrc" 2>/dev/null | tr '\n' ' ')"
    checkmatch old-zoom-entry-gone "no" "$(grep -q '^Zoom=' "$XDG_CONFIG_HOME/ticktock-timepiecerc.migrated" && echo yes || echo no)"
    checkmatch settings-moved "*\[Timepiece\]*MoveModifier=alt*" "$(cat "$XDG_CONFIG_HOME/ticktockrc" 2>/dev/null | tr '\n' ' ')"
    checkmatch tray-settings-moved "*\[Timepiece\]\[TrayApps\]\[an-app\] Visibility=never*" "$(cat "$XDG_CONFIG_HOME/ticktockrc" 2>/dev/null | tr '\n' ' ')"
    check older-file-set-aside yes "$([ -f "$XDG_CONFIG_HOME/ticktock-timepiecerc.migrated" ] && [ ! -e "$XDG_CONFIG_HOME/ticktock-timepiecerc" ] && echo yes || echo no)"
    call SetZoom double:1 # shown, not saved: the steps below start at zoom 1
    win Typer "w.frameGeometry = {x: 60, y: 40, width: 400, height: 300};"
    "$TT_FAKE" move 260 190 sleep 150 click left sleep 500 key 48 sleep 300
    checkmatch the-app-has-the-keyboard "*key b*" "$(cat "$h/window-Typer.log" 2>/dev/null | tr '\n' ' ')"
    # Typing comes back to the app after a pie opens and closes.
    call OpenFan string:home
    sleep 0.3
    check a-pie-opened "boolean true" "$(prop PieOpen)"
    "$TT_FAKE" sleep 100 key 1 sleep 600 key 46 sleep 400
    checkmatch typing-comes-back-after-a-pie "*key c*" "$(cat "$h/window-Typer.log" 2>/dev/null | tr '\n' ' ')"
    check no-keyboard-at-rest "boolean false" "$(prop ClockKeyboard)"
    clock=$(prop ClockRect); x=$(cx "$clock"); y=$(cy "$clock")
    info "clock at zoom 1: $clock"
    "$TT_FAKE" move "$x" "$y" sleep 500
    check keyboard-over-the-clock "boolean true" "$(prop ClockKeyboard)"
    # Ctrl and = (Ctrl and plus, unshifted). The fake-input driver's scroll is
    # continuous, which PieInputArea counts as a touchpad's (a touchpad zooms
    # with a pinch); a mouse wheel's Ctrl and scroll is the renderer test's.
    "$TT_FAKE" keydown 29 sleep 100 key 13 sleep 100 keyup 29 sleep 300
    info "zoom after Ctrl and =: $(prop Zoom)"
    checkmatch ctrl-plus-zooms "*1.1*" "$(prop Zoom)"
    checkmatch zoom-saved "*timepiece/clock=1.1*" "$(cat "$XDG_CONFIG_HOME/ticktockrc" 2>/dev/null | tr '\n' ' ')"
    # Given back on leave. In the nested KWin a modifier from the fake-input
    # driver re-creates the seat's pointer, and a leave right after it can be
    # lost; a second's pause first (to check on real hardware: Dell).
    "$TT_FAKE" sleep 1000 move 260 190 sleep 500
    check keyboard-given-back "boolean false" "$(prop ClockKeyboard)"
    "$TT_FAKE" key 30 sleep 500
    checkmatch typing-reaches-the-app "*key a*" "$(cat "$h/window-Typer.log" 2>/dev/null | tr '\n' ' ')"
    call SetZoom double:2
    sleep 0.5
    check clock-twice-as-big 96 "$(prop ClockRect | cut -d, -f3)"
    call OpenFan string:home
    sleep 0.5
    info "home fan with the clock at zoom 2: $(prop FanLevel)"
    checkmatch fan-keeps-its-own-zoom "* 150" "$(prop FanLevel)"
    call Snapshot "string:$h/zoom-2.png"
    "$TT_FAKE" key 1 sleep 400
    # The home fan at its own zoom 3, from the top-right corner: whole on screen.
    call SetDefaultPlacement string:top-right
    call SetFanZoom string:home double:3
    sleep 1
    call OpenFan string:home
    sleep 0.5
    info "home fan at zoom 3, top right: $(prop FanLevel)"
    call Snapshot "string:$h/zoom-3-top-right.png"
    "$TT_FAKE" key 1 sleep 400
    ;;
recall)
    # The recall button's count from tick-tock-notifications (a stand-in
    # here), read without blocking at start and followed on WaitingChanged;
    # a click reaches it; when it goes, the count is 0.
    window Notifications --notifications 3
    start_app
    waitprop RecallCount "int32 3" 20 || true
    check count-at-start 3 "$(prop RecallCount | awk '{ print $NF }')"
    dbus-send --session --type=method_call --dest=org.ticktock.Notifications /Notifications org.ticktock.Notifications.SetWaiting int32:5
    sleep 0.5
    check count-follows 5 "$(prop RecallCount | awk '{ print $NF }')"
    rb=$(prop RecallRect); info "recall button: $rb"
    "$TT_FAKE" move "$(cx "$rb")" "$(cy "$rb")" sleep 150 click left sleep 600
    checkmatch click-reaches-it "*ToggleRecall*" "$(cat "$h/window-Notifications.log" 2>/dev/null | tr '\n' ' ')"
    pkill -f "timepiece-test-window Notifications" 2>/dev/null
    sleep 1
    check gone-is-zero 0 "$(prop RecallCount | awk '{ print $NF }')"
    ;;
bead)
    window Alpha
    start_app --rebead-ms 1500
    win Alpha "w.setMaximize(true, true);"
    waitprop Presence bead
    info "windows: $(prop Windows)"
    check bead bead "$(prop Presence)"
    check bead-is-the-clock-only yes "$(prop InputRegion | awk -F, '{ print ($3 == 36 && $4 == 36) ? "yes" : "no" }')"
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
    # At the sliver's own spot: after the bead it is at a bottom corner (LW-77).
    "$TT_FAKE" move "$(cx "$fp")" 799 sleep 1800 move 640 300 sleep 1000 &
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
flatpakplayer)
    # A player in another process than its window, as a Flatpak app's (the
    # maintainer's workstation, 2026-12-13: the bus name belonged to
    # xdg-dbus-proxy, the window's app_id was the binary's name, and the
    # Timepiece never slivered). The window, maximized, plays media by the
    # player's DesktopEntry against its desktop id, and failing that by the
    # bus name's stem against its app_id; a player for no window changes
    # nothing. Each reason is in the log.
    play() { dbus-send --session --print-reply --dest="org.ticktock.TestWindow_$1" /Window org.ticktock.TestWindow.SetPlaying "boolean:$2" >/dev/null 2>&1; }
    # 1. A desktop file resolves the window (StartupWMClass is its app_id):
    # libtaskmanager up to Plasma 6.8 gives the window that desktop id; from
    # 6.9 it leaves the app_id, and the player's desktop file's
    # StartupWMClass matches it.
    mkdir -p "$XDG_DATA_HOME/applications"
    printf '[Desktop Entry]\nType=Application\nName=Fake Player\nExec=true\nStartupWMClass=fake-player-window\n' \
        >"$XDG_DATA_HOME/applications/org.ticktock.FakePlayer.desktop"
    # A KService cache of this run's own, built with the desktop file in it:
    # Debian and Ubuntu keep kbuildsycoca6 in libexec, not on PATH. And the
    # menu a Plasma session reads (startplasma sets XDG_MENU_PREFIX): where
    # plasma-workspace installs only plasma-applications.menu (Ubuntu
    # 26.04), libtaskmanager resolves no window to a desktop file without it.
    export XDG_CACHE_HOME="$h/cache"
    [ -f /etc/xdg/menus/plasma-applications.menu ] && export XDG_MENU_PREFIX=plasma-
    sycoca=$(command -v kbuildsycoca6 || ls /usr/lib/*/libexec/kf6/kbuildsycoca6 /usr/libexec/kf6/kbuildsycoca6 /usr/lib/libexec/kf6/kbuildsycoca6 2>/dev/null | head -n 1)
    info "kbuildsycoca6: ${sycoca:-none}"
    [ -n "$sycoca" ] && "$sycoca" --noincremental >"$h/sycoca.log" 2>&1
    window Gamma --app-id fake-player-window; gamma=$!
    "$TT_TESTWIN" GammaPlayer --player-only FakePlayer.instance_7 org.ticktock.FakePlayer >"$h/player-gamma.log" 2>&1 &
    gammaPlayer=$!
    start_app
    win Gamma "w.setMaximize(true, true);"
    waitprop Presence bead
    check bead-while-silent bead "$(prop Presence)"
    play GammaPlayer true
    waitprop Presence sliver 40
    info "windows: $(prop Windows) players: $(prop Players)"
    check sliver-by-desktop-entry sliver "$(prop Presence)"
    checkmatch logged-desktop-entry "*\"Gamma\"*plays media: org.mpris.MediaPlayer2.FakePlayer.instance_7 (by desktop entry)*" \
        "$(grep 'plays media: org.mpris.MediaPlayer2.FakePlayer' "$h/app.log" | tail -n 1)"
    play GammaPlayer false
    waitprop Presence bead 40
    check bead-when-stopped bead "$(prop Presence)"
    kill "$gamma" "$gammaPlayer" 2>/dev/null
    sleep 1
    # 2. No desktop file, and a DesktopEntry that names nothing: the bus
    # name's stem names the window's program (libtaskmanager reports an
    # app_id it cannot resolve by its program, as the Flatpak player's
    # "icefin-player").
    window Delta --app-id fake-tube; delta=$!
    "$TT_TESTWIN" DeltaPlayer --player-only TimepieceTestWindow.profile_61651c69 io.example.Unrelated >"$h/player-delta.log" 2>&1 &
    deltaPlayer=$!
    sleep 1
    win Delta "w.setMaximize(true, true);"
    waitprop Presence bead 40
    play DeltaPlayer true
    waitprop Presence sliver 40
    info "windows: $(prop Windows) players: $(prop Players)"
    check sliver-by-bus-name sliver "$(prop Presence)"
    checkmatch logged-bus-name "*\"Delta\"*plays media: org.mpris.MediaPlayer2.TimepieceTestWindow.profile_61651c69 (by bus name)*" \
        "$(grep 'plays media: org.mpris.MediaPlayer2.TimepieceTestWindow' "$h/app.log" | tail -n 1)"
    play DeltaPlayer false
    waitprop Presence bead 40
    # 3. A player for no window here: no sliver, and the log says why.
    "$TT_TESTWIN" NobodyPlayer --player-only Nobody.instance_1 org.example.Nobody >"$h/player-nobody.log" 2>&1 &
    nobody=$!
    sleep 1
    play NobodyPlayer true
    sleep 2
    check no-sliver-for-another-player bead "$(prop Presence)"
    checkmatch logged-no-match "*\"Delta\"*plays no media; playing: org.mpris.MediaPlayer2.Nobody.instance_1*" \
        "$(grep 'plays no media' "$h/app.log" | tail -n 1)"
    kill "$delta" "$deltaPlayer" "$nobody" 2>/dev/null
    ;;
behind)
    window Alpha
    start_app
    win Alpha "w.fullScreen = true;"
    waitprop Presence behind
    info "windows: $(prop Windows)"
    check behind-fullscreen behind "$(prop Presence)"
    check reason fullscreen "$(prop Reason)"
    waitprop Mapped "boolean false"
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
    waitprop Mapped "boolean false"
    check unmapped-borderless "boolean false" "$(prop Mapped)"
    # "Show desktop" (the home pie's Table) keeps The Timepiece, a dock, and
    # the windows it hides no longer cover it. Hovering and clicking the
    # clock leave the desktop shown. (Toggled by script: over D-Bus KWin ends
    # it when the caller leaves the bus.)
    showing() { dbus-send --session --print-reply=literal --dest=org.kde.KWin /KWin org.freedesktop.DBus.Properties.Get string:org.kde.KWin string:showingDesktop 2>/dev/null | awk '{ print $NF }'; }
    clear_spot Alpha 60
    waitprop Presence placed
    win Alpha "w.noBorder = false; w.setMaximize(true, true);"
    waitprop Presence bead
    check bead-before-show-desktop bead "$(prop Presence)"
    kwin_js "workspace.slotToggleShowDesktop();"
    waitprop Presence placed
    check show-desktop-placed placed "$(prop Presence)"
    clock=$(prop ClockRect)
    "$TT_FAKE" move "$(cx "$clock")" "$(cy "$clock")" sleep 600 click left sleep 600
    check show-desktop-clickable "boolean true" "$(prop PieOpen)"
    check desktop-still-shown true "$(showing)"
    "$TT_FAKE" key 1 sleep 400
    kwin_js "workspace.slotToggleShowDesktop();"
    waitprop Presence bead
    check bead-after-show-desktop bead "$(prop Presence)"
    ;;
crash)
    # A real fault (CrashForTests, test-gated; a signal sent with kill is not
    # one: without DrKonqi the crash handler returns from it). KCrash restarts
    # it (the autostart unit has Restart=no) within 5 s, on the same
    # placement, still working; after 3 restarts within 60 s it stays down.
    export TICKTOCK_TIMEPIECE_TEST_CRASH=1
    # Every run this case crashes leaves no core, no systemd-coredump entry
    # and no DrKonqi notification in the real session (start_app).
    no_core=1
    check no-core-library yes "$( [ -f "$TT_NOCORE" ] && echo yes || echo no)"
    # Before each fault: the run about to crash took the preload and is
    # undumpable, so the kernel made the files in its /proc entry root's
    # (when the test is not run as root, which owns them anyway).
    crashed=""
    before_fault() { # pid name
        check "no-core-$2" 1 "$(grep -c "tick-tock-no-core: pid $1 core limit 0, undumpable" "$h/app.log")"
        [ "$(id -u)" = 0 ] || check "undumpable-$2" 0 "$(stat -c %u "/proc/$1/status" 2>/dev/null)"
        crashed="$crashed $1"
    }
    # The process that owns the bus name: the one that is up and answering,
    # not a crashed one still unwinding or a restart still starting.
    owner() { dbus-send --session --print-reply=literal --dest=org.freedesktop.DBus / org.freedesktop.DBus.GetConnectionUnixProcessID \
        string:org.ticktock.Timepiece 2>/dev/null | awk '{ print $NF }' | grep -E '^[0-9]+$'; }
    # Waits (tenths of a second) for another owner than $1 that answers.
    next_owner() {
        i=0
        while [ "$i" -lt "$2" ]; do
            o=$(owner)
            if [ -n "$o" ] && [ "$o" != "$1" ] && [ -n "$(prop Placement)" ]; then echo "$o"; return 0; fi
            sleep 0.1; i=$((i + 1))
        done
        return 1
    }
    start_app
    call SetDefaultPlacement string:left-top
    sleep 1
    since=$(date '+%Y-%m-%d %H:%M:%S')
    old=$(owner)
    info "pid before: $old placement=$(prop Placement)"
    before_fault "$old" first
    t0=$(date +%s.%N)
    call CrashForTests
    new=$(next_owner "$old" 100)
    t1=$(date +%s.%N)
    info "pid after: $new in $(echo "$t0 $t1" | awk '{ printf "%.1f", $2 - $1 }') s"
    check restarted yes "$( [ -n "$new" ] && echo yes || echo no)"
    # 2.6 to 3 s idle; 5.2 s with 4 busy loops on the Dell: the bound is 8 s.
    check restarted-in-8s yes "$(echo "$t0 $t1" | awk '{ print ($2 - $1 < 8) ? "yes" : "no" }')"
    check same-placement left-top "$(prop Placement)"
    sleep 1
    check mapped-again "boolean true" "$(prop Mapped)"
    clock=$(prop ClockRect); x=$(cx "$clock"); y=$(cy "$clock")
    "$TT_FAKE" move "$x" "$y" sleep 150 click left sleep 600
    check works-after "boolean true" "$(prop PieOpen)"
    # The restart-loop guard: the third restart within 60 s starts without
    # AutoRestart, so its crash stays down.
    "$TT_FAKE" key 1 sleep 400
    cur=$new; n=1
    while [ "$n" -le 2 ]; do
        # Without DrKonqi, KCrash itself does not restart a run that crashes
        # within some seconds of starting; give each run time, so the guard
        # under test is ours (the 3 restarts still come within 60 s).
        sleep 11
        before_fault "$cur" "restart-$n"
        call CrashForTests
        nxt=$(next_owner "$cur" 150)
        info "restart $((n + 1)): ${nxt:-none}"
        [ -n "$nxt" ] || break
        cur=$nxt; n=$((n + 1))
    done
    sleep 11
    before_fault "$cur" last
    call CrashForTests
    sleep 8
    final=$(owner)
    check stays-down-after-the-guard none "${final:-none}"
    check no-process-left none "$(pgrep -n -f "^$TT_APP( |\$)" | while read -r q; do [ "$(awk '{ print $3 }' "/proc/$q/stat" 2>/dev/null)" != Z ] && echo "$q"; done | head -1 | grep . || echo none)"
    check guard-logged 1 "$(grep -c "not restarting again" "$h/app.log")"
    # Where systemd-coredump runs, it has no entry for any crashed run, by
    # pid or by this build's executable: an entry, even one with no core
    # stored, starts DrKonqi in a logged-in session (LW-32). Elsewhere (CI
    # containers) there is nothing to ask.
    info "crashed:$crashed"
    if command -v coredumpctl >/dev/null 2>&1 && [ -d /run/systemd/system ] && grep -q systemd-coredump /proc/sys/kernel/core_pattern; then
        check no-coredump-entries 0 "$( { for p in $crashed; do coredumpctl --no-pager --no-legend list --since "$since" "$p" 2>/dev/null; done
            coredumpctl --no-pager --no-legend list --since "$since" "$TT_APP" 2>/dev/null; } | grep -c .)"
    else
        info "no systemd-coredump here: no entries to look for"
    fi
    # DrKonqi instances of this build's crashes are left behind: clear them.
    pkill -f "drkonqi.*--apppath $(dirname "$TT_APP")" 2>/dev/null
    ;;
a11y)
    # Phase 7.1: the clock, the core buttons and the band icons on the
    # accessibility bus with roles, names and values.
    export QT_LINUX_ACCESSIBILITY_ALWAYS_ON=1
    for l in /usr/lib/at-spi-bus-launcher /usr/libexec/at-spi-bus-launcher; do
        [ -x "$l" ] && { "$l" --launch-immediately >"$h/atspi.log" 2>&1 & break; }
    done
    sleep 1
    start_app
    sleep 2
    python3 "$TT_E2E/atspi-surface.py" --app tick-tock-timepiece \
        --expect 'button:Clock, opens the home pie:^[0-9]{1,2}:[0-9]{2}( [^ ].*)?$' \
        --expect 'button:Notifications:waiting' \
        --expect 'button:Window overview' \
        --expect 'button:Volume:.' \
        --expect 'panel:Status' \
        --press 'button:Clock, opens the home pie' >"$h/atspi.out" 2>&1
    st=$?
    sed 's/^/info /' "$h/atspi.out" >>"$r"
    check atspi-surface 0 "$st"
    # TP-15: the screen reader's press opened the home pie, as a click does.
    waitprop PieOpen "boolean true" 20 || true
    check press-opens-home home "$(prop OpenPie)"
    "$TT_FAKE" key 1 sleep 600
    # Phase 7.1, second pass: what changed after 12-06.
    # The band icons are kept by key (#140): an icon a setting adds is on
    # the bus with its name, and one it takes out is gone from the tree.
    setting Timepiece AlwaysShow "battery,volume"
    python3 "$TT_E2E/atspi-surface.py" --app tick-tock-timepiece \
        --expect 'button:Battery' --expect 'button:Volume' >"$h/atspi-keyed.out" 2>&1
    st=$?
    sed 's/^/info keyed: /' "$h/atspi-keyed.out" >>"$r"
    check atspi-icon-added 0 "$st"
    setting Timepiece AlwaysShow "battery"
    python3 "$TT_E2E/atspi-surface.py" --app tick-tock-timepiece \
        --expect 'button:Battery' --absent 'button:Volume' >"$h/atspi-removed.out" 2>&1
    st=$?
    sed 's/^/info removed: /' "$h/atspi-removed.out" >>"$r"
    check atspi-icon-removed 0 "$st"
    setting Timepiece AlwaysShow --delete
    # The status pie (opened as input's shortcut does, TP-15): the engine's
    # convention, a named popup menu of named menu items.
    call OpenFan string:status
    waitprop PieOpen "boolean true" 20 || true
    python3 "$TT_E2E/atspi-surface.py" --app tick-tock-timepiece \
        --expect 'popup menu:Status' --expect 'menu item:Volume' >"$h/atspi-status.out" 2>&1
    st=$?
    sed 's/^/info status: /' "$h/atspi-status.out" >>"$r"
    check atspi-status-pie 0 "$st"
    "$TT_FAKE" key 1 sleep 600
    # The Timepiece pie's Notifications ring (rule 4.15, TP-20): Do not
    # disturb and the hide delay, each a named menu item.
    call OpenFan string:tray
    waitprop PieOpen "boolean true" 20 || true
    p=$(ask SlicePoint "string:Notifications")
    "$TT_FAKE" move "$(px "$p")" "$(py "$p")" sleep 150 click left sleep 600
    python3 "$TT_E2E/atspi-surface.py" --app tick-tock-timepiece \
        --expect 'popup menu:Notifications' --expect 'menu item:Do not disturb' --expect 'menu item:Hide delay' \
        >"$h/atspi-ring.out" 2>&1
    st=$?
    sed 's/^/info ring: /' "$h/atspi-ring.out" >>"$r"
    check atspi-notifications-ring 0 "$st"
    "$TT_FAKE" key 1 sleep 300 key 1 sleep 600
    ;;
trayband)
    # TP-02: a left click on the padding of a band that holds only tray apps
    # does nothing: no carry, so the screen stays the apps' (the input region
    # is The Timepiece's own) and the keyboard goes back. Then a real carry
    # from the clock: Esc puts it back where it was.
    start_app
    "$TT_TRAYAPP" "$h/trayapp.log" >"$h/trayapp-out.log" 2>&1 &
    i=0
    while [ "$i" -lt 50 ] && [ -z "$(ask TrayItemId "string:Test tray")" ]; do sleep 0.1; i=$((i + 1)); done
    sleep 0.5
    id=$(ask TrayItemId "string:Test tray")
    icon=$(ask IconRect "string:$id")
    info "icon=$icon glyphs=$(prop StatusGlyphs) region=$(prop InputRegion) status-band=$(prop StatusBandRect)"
    full() { awk -F, '{ print ($3 >= 1280 && $4 >= 800) ? "full" : "not-full" }'; }
    check region-at-rest not-full "$(prop InputRegion | full)"
    # Right of the icon: the band's padding, away from the clock.
    bx=$(echo "$icon" | awk -F, '{ printf "%d", $1 + $3 + 4 }'); by=$(cy "$icon")
    "$TT_FAKE" move "$bx" "$by" sleep 150 click left sleep 1500
    info "after a click on the tray band at $bx,$by: region=$(prop InputRegion) pie=$(prop PieOpen)"
    check region-after-tray-band-click not-full "$(prop InputRegion | full)"
    check no-pie-after-tray-band-click "boolean false" "$(prop PieOpen)"
    "$TT_FAKE" move 640 300 sleep 600
    check keyboard-given-back "boolean false" "$(prop ClockKeyboard)"
    # Carried from the clock, then Esc (evdev 1) before the release.
    place=$(prop Placement); clock=$(prop ClockRect); x=$(cx "$clock"); y=$(cy "$clock")
    "$TT_FAKE" move "$x" "$y" sleep 150 down left sleep 900 move $((x - 150)) $((y - 150)) sleep 150 move $((x - 300)) $((y - 300)) sleep 300
    check carried full "$(prop InputRegion | full)"
    "$TT_FAKE" key 1 sleep 400
    check esc-ends-the-carry not-full "$(prop InputRegion | full)"
    "$TT_FAKE" up left sleep 800
    check esc-puts-it-back "$place" "$(prop Placement)"
    check default-unchanged "$place" "$(prop DefaultPlacement)"
    call Snapshot "string:$h/trayband.png"
    ;;
tray)
    start_app
    "$TT_TRAYAPP" "$h/trayapp.log" >"$h/trayapp-out.log" 2>&1 &
    i=0
    while [ "$i" -lt 50 ] && [ -z "$(ask TrayItemId "string:Test tray")" ]; do sleep 0.1; i=$((i + 1)); done
    sleep 0.5
    id=$(ask TrayItemId "string:Test tray")
    info "tray: $(prop TrayItems) id=$id"
    checkmatch registered "*Test tray NeedsAttention*" "$(prop TrayItems)"
    icon=$(ask IconRect "string:$id"); info "icon=$icon"
    check shows-in-a-band yes "$(echo "$icon" | awk -F, '{ print ($3 > 0) ? "yes" : "no" }')"
    # An app that sends its icon only as a pixmap (IconPixmap) shows that
    # pixmap, not its title's first letter (former open point 17).
    "$TT_TRAYAPP" "$h/trayapp-pixmap.log" --pixmap >"$h/trayapp-pixmap-out.log" 2>&1 &
    pixapp=$!
    i=0
    while [ "$i" -lt 50 ] && [ -z "$(ask TrayItemId "string:Pixmap tray")" ]; do sleep 0.1; i=$((i + 1)); done
    sleep 0.5
    pid=$(ask TrayItemId "string:Pixmap tray")
    info "pixmap tray icon: $(ask TrayIcon "string:$pid")"
    checkmatch shows-its-pixmap "tray-pixmap/* #ff0000" "$(ask TrayIcon "string:$pid")"
    check pixmap-icon-in-a-band yes "$(ask IconRect "string:$pid" | awk -F, '{ print ($3 > 0) ? "yes" : "no" }')"
    call Snapshot "string:$h/tray-pixmap.png"
    kill "$pixapp" 2>/dev/null
    wait "$pixapp" 2>/dev/null
    i=0
    while [ "$i" -lt 50 ] && [ -n "$(ask TrayItemId "string:Pixmap tray")" ]; do sleep 0.1; i=$((i + 1)); done
    # An app that ships its icon in its own folder (IconThemePath, or an
    # absolute file): that icon, the largest size of it.
    "$TT_TRAYAPP" "$h/trayapp-own.log" --theme-path "$h/own-icons" >"$h/trayapp-own-out.log" 2>&1 &
    ownapp=$!
    i=0
    while [ "$i" -lt 50 ] && [ -z "$(ask TrayItemId "string:Own icon tray")" ]; do sleep 0.1; i=$((i + 1)); done
    sleep 0.5
    oid=$(ask TrayItemId "string:Own icon tray")
    info "own icon tray icon: $(ask TrayIcon "string:$oid")"
    checkmatch shows-its-own-icon "tray-pixmap/* 48x48 #0000ff" "$(ask TrayIcon "string:$oid")"
    kill "$ownapp" 2>/dev/null
    wait "$ownapp" 2>/dev/null
    i=0
    while [ "$i" -lt 50 ] && [ -n "$(ask TrayItemId "string:Own icon tray")" ]; do sleep 0.1; i=$((i + 1)); done
    icon=$(ask IconRect "string:$id")
    # Rule 4.14: a right-click opens the app's own menu as a fan from the icon, its hub naming the app.
    "$TT_FAKE" move "$(cx "$icon")" "$(cy "$icon")" sleep 150 click right sleep 600
    check app-pie-open "boolean true" "$(prop PieOpen)"
    check which-pie "app:$id" "$(prop OpenPie)"
    shape=$(prop PieShape); info "app fan: $shape slices: $(prop Slices)"
    checkmatch fan-from-the-icon "edge-fan 270 $(cx "$icon"),* hub" "$shape"
    checkmatch its-menu "*Open*Mute*" "$(prop Slices)"
    check hub-names-the-app "Test tray" "$(prop HubLabel)"
    call Snapshot "string:$h/tray-app-pie.png"
    # Choosing Open reaches the app over DBusMenu.
    p=$(ask SlicePoint "string:Open")
    "$TT_FAKE" move "$(px "$p")" "$(py "$p")" sleep 150 click left sleep 800
    checkmatch chose-open "app:$id:*:tray.menu" "$(prop LastActivated)"
    checkmatch app-got-open "*open*" "$(cat "$h/trayapp.log" 2>/dev/null | tr '\n' ' ')"
    # With tick-tock-context-pies' readers in the build, its translator gives
    # the slices stable ids and remembers them per app (rule 2.30).
    if [ "$(prop TrayMenuReader)" = tick-tock-context-pies ]; then
        checkmatch slots-remembered "*|tray|]*" "$(cat "$XDG_STATE_HOME/tick-tock/context-pie-slots" 2>/dev/null | tr '\n\t' '  ')"
    else
        info "tray menus read by this project's own reader"
    fi
    # Rule 2.29: an app's own "Quit <its name>", with no icon and first in its
    # menu, is pulled past the rim at the fan's far end; "Exit Nodes" is not.
    "$TT_TRAYAPP" "$h/trayapp-quit.log" --named-quit >"$h/trayapp-quit-out.log" 2>&1 &
    quitapp=$!
    i=0
    while [ "$i" -lt 50 ] && [ -z "$(ask TrayItemId "string:Sample Player")" ]; do sleep 0.1; i=$((i + 1)); done
    sleep 0.5
    qid=$(ask TrayItemId "string:Sample Player")
    qicon=$(ask IconRect "string:$qid"); info "Sample Player's icon=$qicon"
    "$TT_FAKE" move "$(cx "$qicon")" "$(cy "$qicon")" sleep 150 click right sleep 600
    check quit-pie "app:$qid" "$(prop OpenPie)"
    check quit-at-the-far-end "Open|Exit Nodes|Quit Sample Player" "$(prop Slices)"
    call Snapshot "string:$h/tray-quit-pie.png"
    p=$(ask SlicePoint "string:Quit Sample Player"); info "Quit at $p"
    "$TT_FAKE" move "$(px "$p")" "$(py "$p")" sleep 200 click left sleep 800
    check click-does-not-quit "" "$(grep -x quit "$h/trayapp-quit.log")"
    check pie-still-open "boolean true" "$(prop PieOpen)"
    "$TT_FAKE" move "$(px "$p")" "$(py "$p")" sleep 200 down left sleep 150 $(outward "$(cx "$qicon")" "$(cy "$qicon")" "$(px "$p")" "$(py "$p")") \
        sleep 400 up left sleep 800
    check pull-quits quit "$(grep -x quit "$h/trayapp-quit.log")"
    check pulled-pie-closed "boolean false" "$(prop PieOpen)"
    kill "$quitapp" 2>/dev/null
    wait "$quitapp" 2>/dev/null
    i=0
    while [ "$i" -lt 50 ] && [ -n "$(ask TrayItemId "string:Sample Player")" ]; do sleep 0.1; i=$((i + 1)); done
    sleep 0.5
    icon=$(ask IconRect "string:$id")
    # A click activates the app. KStatusNotifierItem then turns NeedsAttention
    # into Active; an app shows by default (the maintainer, 2026-12-13: "all
    # non-system tray apps"), so its icon stays in the band, without the dot.
    "$TT_FAKE" move "$(cx "$icon")" "$(cy "$icon")" sleep 150 click left sleep 800
    check click-activates "$id" "$(prop LastTrayActivated)"
    checkmatch app-was-activated "*activated*" "$(cat "$h/trayapp.log" 2>/dev/null | tr '\n' ' ')"
    checkmatch now-active "*Test tray Active*" "$(prop TrayItems)"
    check icon-stays-in-the-band yes "$([ "$(ask IconRect "string:$id" | cut -d, -f3)" -gt 0 ] && echo yes || echo no)"
    ;;
touch)
    # Fingers on the nested KWin's touch screen (the gesture vocabulary; rules
    # 1.15, 2.17, 2.18): a hold opens what a right-click opens and is no tap,
    # hold, slide and lift chooses, and a pinch on the clock zooms it.
    down() { echo "touch-down 0 $1 $2 touch-frame"; }
    up="touch-up 0 touch-frame sleep 400"
    slide() { # x y x2 y2: the finger's way there
        awk -v x="$1" -v y="$2" -v a="$3" -v b="$4" 'BEGIN { for (i = 1; i <= 8; i++) printf " touch-move 0 %d %d touch-frame sleep 20", x + (a - x) * i / 8, y + (b - y) * i / 8 }'
    }
    # shellcheck disable=SC2046,SC2086
    finger() { "$TT_FAKE" $* ; }
    # On a busy computer The Timepiece runs behind the finger by a second or
    # more, so what should come is waited for, and no pie is left open under
    # the next finger: there its press is that pie's.
    soon() { # name pattern command...: checkmatch, once it is so or after 8 s
        name=$1 pattern=$2; shift 2
        i=0
        while [ "$i" -lt 80 ]; do
            # shellcheck disable=SC2254
            case "$("$@")" in $pattern) break ;; esac
            sleep 0.1; i=$((i + 1))
        done
        checkmatch "$name" "$pattern" "$("$@")"
    }
    shut() { # Esc until no pie is open
        for _ in 1 2 3 4 5 6 7 8; do # waitprop counts in i
            "$TT_FAKE" key 1 sleep 400
            waitprop PieOpen "boolean false" 5 && break
        done
        sleep 0.3
    }
    window Notifications --notifications 3
    start_app
    "$TT_TRAYAPP" "$h/trayapp.log" >"$h/trayapp-out.log" 2>&1 &
    i=0
    while [ "$i" -lt 50 ] && [ -z "$(ask TrayItemId "string:Test tray")" ]; do sleep 0.1; i=$((i + 1)); done
    sleep 0.5
    id=$(ask TrayItemId "string:Test tray")
    clock=$(prop ClockRect); x=$(cx "$clock"); y=$(cy "$clock")
    zoom() { prop Zoom | awk '{ print $NF }'; }
    fans() { prop FansOpened | awk '{ print $NF }'; }
    between() { zoom | awk -v a="$1" -v b="$2" '{ print ($1 > a && $1 < b) ? "yes" : "no: " $1 }'; }

    # The clock: a tap opens home, and two fingers zoom it, landing one after
    # the other and both at once. Home does not open, nothing moves.
    finger $(down "$x" "$y") sleep 60 $up
    soon tap-opens-home home prop OpenPie
    shut
    check zoom-at-start 1 "$(zoom)"
    # The second finger lands on The Timepiece: beside it, KWin gives it to
    # the window there until the surface takes the whole screen, a frame or
    # more after the first has opened the pie.
    apart=$(awk -v x="$x" -v y="$y" 'BEGIN { for (i = 1; i <= 10; i++) printf " touch-move 1 %d %d touch-frame sleep 20", x + 90 + 10 * i, y }')
    finger $(down "$x" "$y") sleep 60 touch-down 1 $((x + 90)) "$y" touch-frame sleep 60 $apart sleep 700 touch-up 1 touch-frame $up
    soon pinch-zooms-the-clock yes between 1.8 2.1
    check pinch-opens-no-home "boolean false" "$(prop PieOpen)"
    check pinch-moves-nothing bottom-center "$(prop Placement)"
    # Both at once, with the clock between them.
    call SetZoom double:1
    sleep 0.5
    n=$(fans)
    aside=$(awk -v x="$x" -v y="$y" 'BEGIN { for (i = 1; i <= 10; i++) printf " touch-move 0 %d %d touch-move 1 %d %d touch-frame sleep 20", x - 40 - 5 * i, y, x + 40 + 5 * i, y }')
    finger touch-down 0 $((x - 40)) "$y" touch-down 1 $((x + 40)) "$y" touch-frame sleep 60 $aside touch-up 1 touch-frame $up
    soon pinch-around-the-clock yes between 2.1 2.3
    check both-at-once-open-nothing "$n" "$(fans)"
    check neither-is-a-tap "0 0" "$(grep -c ToggleRecall "$h/window-Notifications.log") $(grep -c '^activated' "$h/trayapp.log")"
    call SetZoom double:1
    sleep 0.5

    # A tray app: a tap activates it, a hold opens its menu and does not.
    icon=$(ask IconRect "string:$id"); ix=$(cx "$icon"); iy=$(cy "$icon"); info "tray icon=$icon"
    finger $(down "$ix" "$iy") sleep 60 $up
    soon tray-tap-activates "$id" prop LastTrayActivated
    activations() { grep -c '^activate' "$h/trayapp.log" 2>/dev/null; }
    soon tray-tap-is-one 1 activations
    n=1
    finger $(down "$ix" "$iy") sleep 900 $up
    soon tray-hold-opens-its-menu "app:$id" prop OpenPie
    check tray-hold-is-no-tap "$n" "$(activations)"
    call Snapshot "string:$h/touch-tray-menu.png"
    p=$(ask SlicePoint "string:Open")
    shut
    check menu-closed "boolean false" "$(prop PieOpen)"
    finger $(down "$ix" "$iy") sleep 900 $(slide "$ix" "$iy" "$(px "$p")" "$(py "$p")") sleep 60 $up
    soon tray-one-stroke "app:$id:*:tray.menu" prop LastActivated
    trayapp_said() { tr '\n' ' ' <"$h/trayapp.log"; }
    soon app-got-open "*open*" trayapp_said
    check one-stroke-is-no-tap "$n" "$(activations)"

    # The same app in the Tray apps ring.
    band=$(prop StatusBandRect); ex=$(echo "$band" | awk -F, '{ print $1 + 3 }'); ey=$(cy "$band")
    finger $(down "$ex" "$ey") sleep 60 $up
    soon band-tap status prop OpenPie
    p=$(ask SlicePoint "string:Tray apps")
    finger $(down "$(px "$p")" "$(py "$p")") sleep 60 $up
    soon ring-opens "*Test tray*" prop Slices
    p=$(ask SlicePoint "string:Test tray"); info "the app in the ring: $p"
    finger $(down "$(px "$p")" "$(py "$p")") sleep 900 $up
    soon ring-hold-opens-its-menu "app:$id" prop OpenPie
    check ring-hold-is-no-tap "$n" "$(activations)"
    shut

    # A status icon: its own pie on a tap, the status pie on a hold, and The
    # Timepiece is not carried off by it.
    icon=$(ask IconRect string:volume); ix=$(cx "$icon"); iy=$(cy "$icon")
    finger $(down "$ix" "$iy") sleep 60 $up
    soon icon-tap ind:volume prop OpenPie
    shut
    finger $(down "$ix" "$iy") sleep 900 $up
    soon icon-hold status prop OpenPie
    p=$(ask SlicePoint "string:Do not disturb")
    shut
    finger $(down "$ix" "$iy") sleep 900 $(slide "$ix" "$iy" "$(px "$p")" "$(py "$p")") sleep 60 $up
    soon icon-one-stroke "*do-not-disturb=1.00*" prop StatusValues
    shut

    # Recall: the history on a hold, the list on a tap, one each.
    rb=$(prop RecallRect)
    said() { grep -c "$1" "$h/window-Notifications.log" 2>/dev/null; }
    both() { echo "$(said OpenHistory) $(said ToggleRecall)"; }
    finger $(down "$(cx "$rb")" "$(cy "$rb")") sleep 900 $up
    soon recall-hold "1 0" both
    finger $(down "$(cx "$rb")" "$(cy "$rb")") sleep 60 $up
    soon recall-tap "1 1" both

    # Night light's pad, on a hold (KWin's own; a build of the controls
    # without their desktop bindings has none).
    case "$(prop StatusValues)" in
    *night-light=*)
        finger $(down "$ex" "$ey") sleep 60 $up
        waitprop OpenPie status
        p=$(ask SlicePoint "string:Night light")
        finger $(down "$(px "$p")" "$(py "$p")") sleep 900 $up
        soon night-light-hold hub-pad prop ActiveControl
        shut
        ;;
    *) info "no night-light pair binding: the hold has no pad to open" ;;
    esac

    # The clock's own hold is still the move.
    finger $(down "$x" "$y") sleep 900 $(slide "$x" "$y" 640 30) sleep 60 $up
    soon clock-hold-moves-it top-center prop Placement
    ;;
traylive)
    # A tray app changes its menu while its pie is open (rule 2.23): the pie
    # follows, and no slice moves, comes or goes.
    start_app
    "$TT_TRAYAPP" "$h/trayapp.log" --live >"$h/trayapp-out.log" 2>&1 &
    i=0
    while [ "$i" -lt 50 ] && [ -z "$(ask TrayItemId "string:Sample Sync")" ]; do sleep 0.1; i=$((i + 1)); done
    sleep 0.5
    id=$(ask TrayItemId "string:Sample Sync")
    icon=$(ask IconRect "string:$id"); info "icon=$icon"
    ix=$(cx "$icon"); iy=$(cy "$icon")
    tell() { # what: the app changes its menu; then the pie has had time
        dbus-send --session --print-reply --dest=org.ticktock.TestTray /Test org.ticktock.TestTray.Do "string:$1" >/dev/null 2>&1
        sleep "${2:-0.8}"
    }
    logged() { grep -cx "$1" "$h/trayapp.log"; }
    # Every reading of the menu, from here on.
    dbus-monitor --session "type='method_call',interface='com.canonical.dbusmenu',member='GetLayout'" >"$h/reads.log" 2>/dev/null &
    monitor=$!
    reads() { grep -c 'member=GetLayout' "$h/reads.log"; }
    sleep 0.5
    "$TT_FAKE" move "$ix" "$iy" sleep 150 click right sleep 800
    check which-pie "app:$id" "$(prop OpenPie)"
    if [ "$(prop TrayMenuReader)" != tick-tock-context-pies ]; then
        # This project's own reader: the pie stays as it opened.
        before=$(reads); opened=$(prop Slices)
        tell label
        check own-reader-stays "$opened" "$(prop Slices)"
        check own-reader-reads-once 0 "$(($(reads) - before))"
    else
        opened=$(prop SliceStates); info "opened: $opened"
        dimmed() { echo "$opened" | sed 's/\(action:settings@[0-9]*\)/\1 dim/'; }
        check opens-with "Clear history|Notifications|Open|Quit Sample Sync|Settings|Sync now|" "$(prop Slices | tr '|' '\n' | LC_ALL=C sort | tr '\n' '|')"
        # A label, with the pointer on its slice: the aim stays, the hub says it.
        p=$(ask SlicePoint "string:Sync now")
        "$TT_FAKE" move "$(px "$p")" "$(py "$p")" sleep 300
        tell label
        check label-in-the-hub "Sync 3 files" "$(prop HubLabel)"
        checkmatch label-aimed-still "Sync 3 files@*" "$(prop Aim)"
        check label-moves-nothing "$opened" "$(prop SliceStates)"
        # A check, an entry disabled, an icon.
        old=$(ask SliceIcon string:Open)
        tell state
        check states-follow "$(dimmed | sed 's/\(action:notifications@[0-9]*\)/\1 on/')" "$(prop SliceStates)"
        info "Open's icon: '$old', then '$(ask SliceIcon string:Open)'"
        check icon-follows ticktock-test-own-icon "$(ask SliceIcon string:Open)"
        # An entry goes and another comes: the first is dimmed, the second waits.
        tell swap
        check gone-is-dimmed-new-waits "$(dimmed | sed 's/\(action:notifications@[0-9]*\)/\1 on/')" "$(prop SliceStates)"
        call Snapshot "string:$h/traylive.png"
        # The person's own flip, and the app's answer: one state.
        p=$(ask SlicePoint string:Notifications)
        "$TT_FAKE" move "$(px "$p")" "$(py "$p")" sleep 200 click left sleep 900
        check flip-reaches-the-app 1 "$(logged 'notifications off')"
        check flip-stays-flipped "$(dimmed)" "$(prop SliceStates)"
        # Quit and Clear history say something else now: still pulled.
        tell rename
        for label in "Finishing 2 uploads" "History, 12 entries"; do
            p=$(ask SlicePoint "string:$label"); info "$label at $p"
            "$TT_FAKE" move "$(px "$p")" "$(py "$p")" sleep 200 click left sleep 600
            check "click-on-$(echo "$label" | cut -c1-7 | tr -d ,)-aims-it" "$label" "$(prop HubLabel)"
        done
        check renamed-click-runs-nothing 00 "$(logged quit)$(logged clear)"
        check renamed-pie-stays "boolean true" "$(prop PieOpen)"
        # A hundred changes a second: a few readings a second, and the aim stays.
        p=$(ask SlicePoint "string:Sync 3 files")
        "$TT_FAKE" move "$(px "$p")" "$(py "$p")" sleep 300
        before=$(reads)
        tell fast 3
        during=$(($(reads) - before))
        info "read $during times in 3 s"
        check fast-is-collected yes "$([ "$during" -ge 4 ] && [ "$during" -le 13 ] && echo yes || echo "$during")"
        checkmatch fast-follows "Sync [0-9]*" "$(prop HubLabel)"
        check fast-moves-nothing "$(dimmed)" "$(prop SliceStates)"
        # Pulled while the app goes on changing: what was pulled is what runs.
        p=$(ask SlicePoint "string:Finishing 2 uploads")
        "$TT_FAKE" move "$(px "$p")" "$(py "$p")" sleep 200 down left sleep 900 $(outward "$ix" "$iy" "$(px "$p")" "$(py "$p")") \
            sleep 400 up left sleep 800
        check pull-through-the-changes 1 "$(logged quit)"
        check pulled-pie-closed "boolean false" "$(prop PieOpen)"
        # Closed: the app goes on, and nothing reads it.
        before=$(reads)
        sleep 1.5
        check closed-reads-nothing 0 "$(($(reads) - before))"
        # One press from the icon to a slice that changes under it, held there,
        # and let go: it runs.
        "$TT_FAKE" move "$ix" "$iy" sleep 150 click right sleep 800
        checkmatch new-one-next-time "*Pair a device*" "$(prop Slices)"
        s=$(prop Slices | tr '|' '\n' | grep '^Sync [0-9]*$')
        p=$(ask SlicePoint "string:$s")
        [ -n "$p" ] || p=$(ask SlicePoint "string:$(prop Slices | tr '|' '\n' | grep '^Sync [0-9]*$')")
        "$TT_FAKE" key 1 sleep 500
        check esc-closes "boolean false" "$(prop PieOpen)"
        "$TT_FAKE" move "$ix" "$iy" sleep 150 down right sleep 700 move "$(px "$p")" "$(py "$p")" sleep 1200 up right sleep 800
        check held-through-the-changes 1 "$(logged sync)"
        check held-pie-closed "boolean false" "$(prop PieOpen)"
        before=$(reads)
        sleep 1
        check closed-again-reads-nothing 0 "$(($(reads) - before))"
        tell still
        info "$(grep changed "$h/trayapp.log")"
        check changed-all-the-time yes "$([ "$(sed -n 's/^changed //p' "$h/trayapp.log")" -gt 300 ] && echo yes)"
    fi
    kill "$monitor"
    ;;
traypie)
    # A layout stored under the pie's old id moves to the new one.
    printf '[Layouts]\ntimepiece-tray=item:configure,item:move\n' >>"$XDG_CONFIG_HOME/ticktockrc"
    start_app
    check layout-moved "timepiece=item:configure,item:move" "$(grep '^timepiece' "$XDG_CONFIG_HOME/ticktockrc")"
    check layout-used "Configure…|Move" "$(clock=$(prop ClockRect); "$TT_FAKE" move "$(cx "$clock")" "$(cy "$clock")" sleep 150 click right sleep 600; prop Slices)"
    stop_app
    sed -i '/^timepiece=/d' "$XDG_CONFIG_HOME/ticktockrc"
    start_app
    clock=$(prop ClockRect); x=$(cx "$clock"); y=$(cy "$clock")
    # Rule 4.15: a right-click on the clock opens the Timepiece pie.
    "$TT_FAKE" move "$x" "$y" sleep 150 click right sleep 600
    check tray-pie-open "boolean true" "$(prop PieOpen)"
    check which-pie tray "$(prop OpenPie)"
    check eight-slices "Move|Clock face|Calendar|Always show|Order|Notifications|Accessibility|Configure…" "$(prop Slices)"
    checkmatch from-the-clock "edge-fan 270 $x,* hubless" "$(prop PieShape)"
    call Snapshot "string:$h/traypie.png"
    # Clock face opens its options; Digital changes the face (rule 4.3).
    p=$(ask SlicePoint "string:Clock face")
    "$TT_FAKE" move "$(px "$p")" "$(py "$p")" sleep 150 click left sleep 600
    info "face options: $(prop Slices)"
    check face-options "Minimal|Classic|Detailed|Digital|Wide digital" "$(prop Slices)"
    p=$(ask SlicePoint "string:Digital")
    "$TT_FAKE" move "$(px "$p")" "$(py "$p")" sleep 150 click left sleep 600
    check face-is-digital digital "$(prop Face)"
    check closed "boolean false" "$(prop PieOpen)"
    # Move, Position: Top center (rule 4.15). Move holds Position and Size
    # (the maintainer, 2026-12-24).
    "$TT_FAKE" move "$x" "$y" sleep 150 click right sleep 600
    p=$(ask SlicePoint "string:Move")
    "$TT_FAKE" move "$(px "$p")" "$(py "$p")" sleep 150 click left sleep 600
    check move-holds-size "Position|Size" "$(prop Slices)"
    p=$(ask SlicePoint "string:Position")
    "$TT_FAKE" move "$(px "$p")" "$(py "$p")" sleep 150 click left sleep 600
    # Ten placements open as the A to Z reel (rule 2.15): Down turns it a
    # name toward Z, Enter picks the name at the marker.
    check placements-reel reel "$(prop ActiveControl)"
    i=0
    while [ "$i" -lt 12 ] && [ "$(prop ReelMarker)" != "Top center" ]; do
        "$TT_FAKE" key 108 sleep 300; i=$((i + 1))
    done
    check reel-at-top-center "Top center" "$(prop ReelMarker)"
    "$TT_FAKE" key 28 sleep 600
    check moved-default top-center "$(prop DefaultPlacement)"
    waitprop Placement top-center
    check moved top-center "$(prop Placement)"
    call Snapshot "string:$h/top-center.png"
    checkmatch saved "*Placement=top-center*" "$(cat "$XDG_CONFIG_HOME/ticktockrc" 2>/dev/null | tr '\n' ' ')"
    checkmatch saved-face "*Face=digital*" "$(cat "$XDG_CONFIG_HOME/ticktockrc" 2>/dev/null | tr '\n' ' ')"
    # Configure… opens System Settings at the Tray apps page (rule 4.15): the
    # Timepiece page, with "tray-apps" as the module's argument.
    clock=$(prop ClockRect); x=$(cx "$clock"); y=$(cy "$clock")
    "$TT_FAKE" move "$x" "$y" sleep 150 click right sleep 600
    p=$(ask SlicePoint "string:Configure…")
    "$TT_FAKE" move "$(px "$p")" "$(py "$p")" sleep 150 click left sleep 1000
    i=0
    while [ "$i" -lt 30 ] && ! grep -q "tray-apps" "$h/launch.log" 2>/dev/null; do sleep 0.1; i=$((i + 1)); done
    check settings-opened "systemsettings --args tray-apps kcm_ticktock_timepiece" "$(tail -n 1 "$h/launch.log" 2>/dev/null)"
    check pie-closed "boolean false" "$(prop PieOpen)"
    ;;
home)
    # Integration decision 42, with the real tick-tock-home: the clock's fan
    # shows home's own menu, drawn here, and what is chosen runs there.
    QML_IMPORT_PATH="$TT_QMLPATH" QT_FORCE_STDERR_LOGGING=1 "$TT_HOMEAPP" >"$h/home.log" 2>&1 &
    i=0
    while [ "$i" -lt 50 ] && ! dbus-send --session --print-reply --dest=org.freedesktop.DBus / org.freedesktop.DBus.NameHasOwner \
        string:org.ticktock.Home 2>/dev/null | grep -q 'boolean true'; do sleep 0.2; i=$((i + 1)); done
    start_app
    sleep 1
    clock=$(prop ClockRect); x=$(cx "$clock"); y=$(cy "$clock")
    "$TT_FAKE" move "$x" "$y" sleep 150 click left sleep 800
    check home-pie-open "boolean true" "$(prop PieOpen)"
    check from-tick-tock-home tick-tock-home "$(prop HomeSource)"
    check drawn-here "boolean false" "$(prop HomeExternal)"
    checkmatch no-hub "* hubless" "$(prop PieShape)" # rule 4.2, home's menu drawn here
    info "home slices: $(prop Slices)"
    # home owns the menu and its order (Power actions first since its slice order changed): only that Apps is in it.
    checkmatch home-menu "*Apps*" "$(prop Slices)"
    # Choose a leaf: the first enabled top-level one that is not a submenu.
    leaf=$(dbus-send --session --print-reply=literal --dest=org.ticktock.Home /Home org.ticktock.Home.Menu 2>/dev/null \
        | python3 -c 'import json,sys; m=json.loads(sys.stdin.read()); print(next((i["label"] for i in m["menu"]["items"] if not i.get("items") and i.get("enabled", True)), ""))')
    info "leaf: $leaf"
    p=$(ask SlicePoint "string:$leaf")
    "$TT_FAKE" move "$(px "$p")" "$(py "$p")" sleep 150 click left sleep 800
    check closed-after-choosing "boolean false" "$(prop PieOpen)"
    lastaction=$(dbus-send --session --print-reply=literal --dest=org.ticktock.Home /Home org.freedesktop.DBus.Properties.Get \
        string:org.ticktock.Home string:LastAction 2>/dev/null | sed 's/^ *variant *//; s/^ *//')
    info "home ran: $lastaction"
    check home-ran-it yes "$( [ -n "$lastaction" ] && echo yes || echo no)"
    call Snapshot "string:$h/home.png"
    ;;
homemusic)
    # Music in the home fan from the clock, with the real tick-tock-home
    # (homemusic.h): as in home's own pie, and the music control whole on
    # screen at every placement.
    homeprop() {
        dbus-send --session --print-reply=literal --dest=org.ticktock.Home /Home org.freedesktop.DBus.Properties.Get \
            string:org.ticktock.Home "string:$1" 2>/dev/null | sed 's/^ *variant *//; s/^ *//; s/ *$//'
    }
    homeis() { # property value
        i=0
        while [ "$i" -lt 60 ] && [ "$(homeprop "$1")" != "$2" ]; do sleep 0.2; i=$((i + 1)); done
        step "waited for home's $1 to be '$2': it is '$(homeprop "$1")'"
    }
    music_app() { # Exec
        mkdir -p "$XDG_DATA_HOME/applications"
        printf '[Desktop Entry]\nType=Application\nName=Tunewright\nExec=%s\nCategories=AudioVideo;\nMimeType=audio/mpeg;\nStartupNotify=false\n' "$1" \
            >"$XDG_DATA_HOME/applications/org.ticktock.Tunewright.desktop"
        step "kbuildsycoca6, for an app that runs $1"
        kbuildsycoca6 >>"$h/sycoca.log" 2>&1
        step "kbuildsycoca6 returned $?"
    }
    choose() {
        p=$(ask SlicePoint "string:$1")
        step "click on $1 at '$p'"
        "$TT_FAKE" move "$(px "$p")" "$(py "$p")" sleep 150 click left sleep 700
    }
    player() { "$TT_TESTWIN" "$1" --player-only "$2" "" >"$h/player-$2.log" 2>&1 & eval "player_$2=$!"; }
    music_app /nowhere/tunewright
    printf '[Default Applications]\naudio/mpeg=org.ticktock.Tunewright.desktop\n' >"$XDG_CONFIG_HOME/mimeapps.list"
    QML_IMPORT_PATH="$TT_QMLPATH" QT_FORCE_STDERR_LOGGING=1 "$TT_HOMEAPP" >"$h/home.log" 2>&1 &
    homeis Music "app Tunewright"
    start_app
    # Until The Timepiece has heard what home offers, the clock opens its own
    # placeholder pie. A cold start (a fresh container, a slow runner) can take
    # longer than start_app waits.
    i=0
    while [ "$i" -lt 100 ] && ! grep -q "tick-tock-home's Menu and Activate are available" "$h/app.log"; do sleep 0.1; i=$((i + 1)); done
    step "The Timepiece knows what home offers"
    # Nothing here watches players before the home fan has opened.
    check no-source-yet 0 "$(grep -c 'has the music control' "$h/app.log")"
    clock=$(prop ClockRect); x=$(cx "$clock"); y=$(cy "$clock")
    "$TT_FAKE" move "$x" "$y" sleep 150 click left sleep 800
    check fan-from-home tick-tock-home "$(prop HomeSource)"
    check source-made 1 "$(grep -c 'has the music control' "$h/app.log")"
    # 1. No player, and an app that can't start: the fan stays and says so.
    choose Music
    sleep 0.5
    check ran-there music.open "$(homeprop LastAction)"
    check stays "boolean true" "$(prop PieOpen)"
    check says-why "Music: Tunewright did not start" "$(prop HubText)"
    # 2. A player opens under the open fan: the slice changes in its place.
    shape=$(prop PieShape)
    player Elisa one
    homeis Music player
    sleep 0.5
    check still-open "boolean true $shape" "$(prop PieOpen) $(prop PieShape)"
    choose Music
    check the-control music "$(prop ActiveControl)"
    "$TT_FAKE" key 1 sleep 500
    check back-to-the-fan "|boolean true" "$(prop ActiveControl)|$(prop PieOpen)"
    # 3. The last player goes while the control is open: the fan again.
    choose Music
    kill "$player_one"
    homeis Music "app Tunewright"
    sleep 0.5
    check player-gone "|boolean true" "$(prop ActiveControl)|$(prop PieOpen)"
    # 4. The app can start now: the fan closes once it has.
    music_app true
    sleep 2
    choose Music
    waitprop PieOpen "boolean false" 50
    check app-started "boolean false" "$(prop PieOpen)"
    # 5. The pills, both beads and the ring on screen at every placement.
    player Elisa one; player Firefox two; player Phone three
    homeis Music player
    w=${TICKTOCK_TEST_SIZE:-1280x800}
    for place in bottom-center bottom-left bottom-right top-center top-left top-right left-top left-bottom right-top right-bottom; do
        call SetDefaultPlacement "string:$place"
        waitprop Placement "$place" 30 || true
        sleep 1
        call OpenFan string:home
        sleep 0.8
        choose Music
        sleep 0.3
        area=$(prop MusicArea)
        info "$place: $area"
        check "on-screen-$place" "music yes" "$(prop ActiveControl) $(echo "$area ${w%x*} ${w#*x}" | awk '{ print (NF == 6 && $1 >= -0.5 && $2 >= -0.5 && $3 <= $5 + 0.5 && $4 <= $6 + 0.5) ? "yes" : "no" }')"
        call Snapshot "string:$h/music-$place.png"
        "$TT_FAKE" key 1 sleep 400 key 1 sleep 500
        check "closed-$place" "boolean false" "$(prop PieOpen)"
    done
    ;;
plasmatray)
    # The maintainer, 2026-12-12 and 2026-12-13: a tray item with no
    # Tick-Tock setting shows as Plasma's system tray has it, read live from
    # Plasma's appletsrc: shown there, it shows; hidden there, only when it
    # needs attention. In neither list, or with no Plasma tray at all, an
    # app shows ("all non-system tray apps"), a system item keeps Plasma's
    # own rule (while active) or, with no Plasma tray, the shell's default.
    # Plasma's file is written as Plasma 6.6 writes it (the maintainer's
    # workstation): the lists in the system tray applet in the panel; once
    # also as before, in the system tray's own containment. The test item
    # is passive throughout.
    key=timepiece-test-trayapp_ticktock-test-tray
    rc="$XDG_CONFIG_HOME/plasma-org.kde.plasma.desktop-appletsrc"
    tray_rc() { # shownItems hiddenItems [showAllItems]: the applet layout
        printf '[Containments][365]\nplugin=org.kde.panel\n\n[Containments][365][Applets][370]\nplugin=org.kde.plasma.systemtray\n\n[Containments][365][Applets][370][General]\nhiddenItems=%s\nshownItems=%s\n%b' \
            "$2" "$1" "${3:+showAllItems=$3\n}" >"$rc.new"
        mv "$rc.new" "$rc"
    }
    tray_rc_containment() { # shownItems hiddenItems: the system tray's own containment
        printf '[Containments][2]\nplugin=org.kde.panel\n\n[Containments][8]\nplugin=org.kde.plasma.private.systemtray\n\n[Containments][8][General]\nhiddenItems=%s\nshownItems=%s\n' \
            "$2" "$1" >"$rc.new"
        mv "$rc.new" "$rc"
    }
    band_is() { # expected BandTray: waits up to 3 s for it
        i=0; while [ "$i" -lt 30 ] && [ "$(prop BandTray)" != "$1" ]; do sleep 0.1; i=$((i + 1)); done
    }
    start_tray() { # [category]
        TICKTOCK_TEST_TRAY_STATUS=Passive TICKTOCK_TEST_TRAY_CATEGORY="${1:-}" "$TT_TRAYAPP" "$h/trayapp.log" >>"$h/trayapp-out.log" 2>&1 &
        trayapp=$!
        i=0
        while [ "$i" -lt 50 ] && [ -z "$(ask TrayItemId "string:Test tray")" ]; do sleep 0.1; i=$((i + 1)); done
        sleep 0.5
    }
    mkdir -p "$XDG_CONFIG_HOME"
    tray_rc "KeePassXC" "spotify-client,$key"
    start_app
    start_tray
    info "tray: $(prop TrayItems)"
    checkmatch read-at-start "*Plasma's system tray: shown 1, hidden 2 (applet 370)*" "$(grep "Plasma's system tray" "$h/app.log" | head -1)"
    # An app (ApplicationStatus).
    check app-hidden-in-plasma "" "$(prop BandTray)"
    tray_rc "KeePassXC,$key" "spotify-client"
    band_is "$key"; check app-shown-in-plasma "$key" "$(prop BandTray)"
    tray_rc "" "spotify-client"
    band_is "$key"; check app-in-neither-shows "$key" "$(prop BandTray)"
    tray_rc "" "$key" true
    band_is "$key"; check app-show-all "$key" "$(prop BandTray)"
    tray_rc_containment "" "$key"
    band_is ""; check app-hidden-in-the-containment "" "$(prop BandTray)"
    checkmatch logged-the-containment "*Plasma's system tray: shown 0, hidden 1 (containment 8)*" "$(grep "Plasma's system tray" "$h/app.log" | tail -n 1)"
    tray_rc_containment "$key" ""
    band_is "$key"; check app-shown-in-the-containment "$key" "$(prop BandTray)"
    rm -f "$rc"
    band_is "$key"; check app-no-plasma-file-shows "$key" "$(prop BandTray)"
    # A system item (SystemServices): today's rules.
    kill "$trayapp" 2>/dev/null
    band_is ""
    tray_rc "" ""
    start_tray SystemServices
    info "tray: $(prop TrayItems)"
    check system-in-neither-passive "" "$(prop BandTray)"
    tray_rc "$key" ""
    band_is "$key"; check system-shown-in-plasma "$key" "$(prop BandTray)"
    rm -f "$rc"
    band_is ""; check system-no-plasma-file "" "$(prop BandTray)"
    check nothing-saved-as-a-setting "" "$(grep -c "$key" "$XDG_CONFIG_HOME/ticktockrc" 2>/dev/null | grep -v '^0$')"
    kill "$trayapp" 2>/dev/null
    ;;
peek)
    # Decision 39: the test tray app is set to show in full screen. Behind a
    # full-screen window only its icon peeks, at its usual spot, on the
    # overlay layer; a click activates it, its attention ends, and it fades.
    # (Not `id`: kwin_js sets that.)
    mkdir -p "$XDG_CONFIG_HOME"
    # KStatusNotifierItem's Id is "<application name>_<item id>".
    printf '[Timepiece][TrayApps][timepiece-test-trayapp_ticktock-test-tray]\nFullScreen=true\n' >"$XDG_CONFIG_HOME/ticktockrc"
    start_app
    "$TT_TRAYAPP" "$h/trayapp.log" >"$h/trayapp-out.log" 2>&1 &
    i=0
    while [ "$i" -lt 50 ] && [ -z "$(ask TrayItemId "string:Test tray")" ]; do sleep 0.1; i=$((i + 1)); done
    sleep 0.5
    trayid=$(ask TrayItemId "string:Test tray")
    usual=$(ask IconRect "string:$trayid"); info "icon in its band: $usual"
    check settings-loaded "timepiece-test-trayapp_ticktock-test-tray=attention full-screen" "$(prop TraySettings)"
    check no-peek-when-shown "boolean false" "$(prop PeekShowing)"
    window Game
    win Game "w.fullScreen = true;"
    waitprop Presence behind
    check behind behind "$(prop Presence)"
    waitprop Mapped "boolean false"
    check main-surface-unmapped "boolean false" "$(prop Mapped)"
    info "peek candidates: $(prop PeekCandidates); tray: $(prop TrayItems)"
    check should-peek "$trayid" "$(prop PeekCandidates)"
    waitprop PeekShowing "boolean true"
    check peeks "boolean true" "$(prop PeekShowing)"
    check only-that-icon "$trayid" "$(prop PeekIcons)"
    check at-its-usual-spot "$usual" "$(prop PeekRect)"
    p=$(prop PeekRect)
    "$TT_FAKE" move "$(cx "$p")" "$(cy "$p")" sleep 150 click left sleep 800
    checkmatch app-activated "*activated*" "$(cat "$h/trayapp.log" 2>/dev/null | tr '\n' ' ')"
    waitprop PeekShowing "boolean false" 40
    check fades-after-the-attention "boolean false" "$(prop PeekShowing)"
    check still-behind behind "$(prop Presence)"
    ;;
trayrules)
    # Decision 40: Schedule and Screens load from ticktockrc and
    # govern the band. The test tray app asks for attention throughout.
    mkdir -p "$XDG_CONFIG_HOME"
    key=timepiece-test-trayapp_ticktock-test-tray
    # As in a Plasma session, kded6 holds the tray's watcher before The
    # Timepiece starts, which then only shows its items. Else kded6, started
    # on demand during the run, takes the watcher's name over when the first
    # Timepiece quits, and the test app's item is lost to the next one.
    # kded6 gets startplasma's KDE_FULL_SESSION and KDE_SESSION_VERSION: before
    # KDE Frameworks 6.26 (Ubuntu 26.04 has 6.24) it autoloads its modules,
    # the watcher among them, only in a Plasma session. Without them it still
    # owns the watcher's name, which it announces for the module, but nothing
    # answers at /StatusNotifierWatcher, so no item reaches any host. The wait
    # is for the watcher itself, not its name.
    if command -v kded6 >/dev/null; then
        KDE_FULL_SESSION=true KDE_SESSION_VERSION=6 kded6 >"$h/kded.log" 2>&1 &
        i=0
        while [ "$i" -lt 50 ] && ! dbus-send --session --print-reply --dest=org.kde.StatusNotifierWatcher /StatusNotifierWatcher \
            org.freedesktop.DBus.Properties.Get string:org.kde.StatusNotifierWatcher string:ProtocolVersion >/dev/null 2>&1; do
            sleep 0.1; i=$((i + 1))
        done
        info "kded6's watcher after $i tenths"
    fi
    "$TT_TRAYAPP" "$h/trayapp.log" >"$h/trayapp-out.log" 2>&1 &
    # 1. Never, on a schedule that covers every day all day: hidden.
    printf '[Timepiece][TrayApps][%s]\nVisibility=never\nSchedule=Mon-Sun 00:00-00:00\n' "$key" >"$XDG_CONFIG_HOME/ticktockrc"
    start_app
    i=0
    while [ "$i" -lt 50 ] && [ -z "$(ask TrayItemId "string:Test tray")" ]; do sleep 0.1; i=$((i + 1)); done
    sleep 0.5
    trayid=$(ask TrayItemId "string:Test tray")
    # Without the item every IconRect below is 0,0,0,0, and the two hidden
    # checks would pass for nothing.
    check item-known yes "$([ -n "$trayid" ] && echo yes || echo no)"
    check schedule-loaded "$key=never schedule[Mon-Sun 00:00-00:00]" "$(prop TraySettings)"
    check never-in-its-hours 0 "$(ask IconRect "string:$trayid" | cut -d, -f3)"
    stop_app
    # 2. Only on a screen that is not this one: hidden, though it needs attention.
    printf '[Timepiece][TrayApps][%s]\nScreens=nowhere\n' "$key" >"$XDG_CONFIG_HOME/ticktockrc"
    start_app
    sleep 1
    check screens-loaded "$key=attention screens[nowhere]" "$(prop TraySettings)"
    check not-on-this-screen 0 "$(ask IconRect "string:$trayid" | cut -d, -f3)"
    stop_app
    # 3. With neither: it shows, as it needs attention.
    printf '[Timepiece][TrayApps][%s]\nFullScreen=true\n' "$key" >"$XDG_CONFIG_HOME/ticktockrc"
    start_app
    # The tray app's item may come a moment after the band, as in 1.
    i=0
    while [ "$i" -lt 50 ] && [ "$(ask IconRect "string:$trayid" | cut -d, -f3)" = 0 ]; do sleep 0.1; i=$((i + 1)); done
    icon=$(ask IconRect "string:$trayid"); info "icon=$icon"
    check shows-without-them yes "$(echo "$icon" | awk -F, '{ print ($3 > 0) ? "yes" : "no" }')"
    # 4. Changed by another process while it runs (the Tray apps page of
    # System Settings writes the group with Notify): applied at once.
    tray_setting() { # key entry value
        kwriteconfig6 --file ticktockrc --group Timepiece --group TrayApps --group "$1" --key "$2" "$3"
        g=$(printf 'Timepiece\035TrayApps\035%s' "$1")
        gdbus emit --session --object-path /ticktockrc --signal org.kde.kconfig.notify.ConfigChanged "{'$g': [b'$2']}"
    }
    tray_setting "$key" Screens nowhere
    i=0
    while [ "$i" -lt 50 ] && ! echo "$(prop TraySettings)" | grep -q 'screens\[nowhere\]'; do sleep 0.1; i=$((i + 1)); done
    check live-screens-applied "$key=attention full-screen screens[nowhere]" "$(prop TraySettings)"
    check live-hidden-here 0 "$(ask IconRect "string:$trayid" | cut -d, -f3)"
    # The D-Bus lists for the page: the app is in TrayApps, and Screens has this output.
    checkmatch tray-apps-lists-it "*\"key\":\"$key\"*\"running\":true*" "$(ask TrayApps | tr -d '\n')"
    ;;
modifierdrag)
    # Decision 35, way 2: the modifier with a press-drag moves The Timepiece
    # at once. Meta is the default: KWin's own Meta-drag window move does not
    # take a press on a layer surface (checked here, Plasma 6.8 and 6.6).
    # Alt, the fallback setting, works too.
    for mod in meta alt; do
        key=125; [ "$mod" = alt ] && key=56
        start_app --move-modifier "$mod"
        clock=$(prop ClockRect); x=$(cx "$clock"); y=$(cy "$clock")
        steps=""
        i=1
        while [ "$i" -le 12 ]; do
            steps="$steps move $((x + (1200 - x) * i / 12)) $((y + (200 - y) * i / 12)) sleep 30"
            i=$((i + 1))
        done
        fans=$(prop FansOpened)
        "$TT_FAKE" move "$x" "$y" sleep 150 keydown "$key" sleep 100 down left sleep 150 $steps sleep 200 up left sleep 100 keyup "$key" sleep 600
        info "$mod-drag: default $(prop DefaultPlacement), placement $(prop Placement), pie $(prop PieOpen), chosen '$(prop LastActivated)'"
        # Open point 45: the clock has the keyboard under the pointer, so the
        # press knows the modifier and no pie opens at all.
        check "$mod-drag-no-pie-flash" "$fans" "$(prop FansOpened)"
        check "$mod-drag-moves" right-top "$(prop DefaultPlacement)"
        check "$mod-drag-no-pie" "boolean false" "$(prop PieOpen)"
        check "$mod-drag-chose-nothing" "" "$(prop LastActivated)"
        call Snapshot "string:$h/modifierdrag-$mod.png"
        # The modifier with a click (no move): the home pie opens, as after a click.
        clock=$(prop ClockRect); x=$(cx "$clock"); y=$(cy "$clock")
        "$TT_FAKE" move "$x" "$y" sleep 150 keydown "$key" sleep 100 click left sleep 100 keyup "$key" sleep 400
        check "$mod-click-opens-home" "boolean true" "$(prop PieOpen)"
        check "$mod-click-which-pie" home "$(prop OpenPie)"
        "$TT_FAKE" key 1 sleep 300
        # From the status band (open point 45, maintainer decision
        # 2026-12-01): the band takes the keyboard on hover too, so the
        # modifier's drag moves The Timepiece and no status pie flashes.
        band=$(prop StatusBandRect); bx=$(cx "$band"); by=$(cy "$band")
        # From elsewhere, as a person would, arriving in two steps: Qt Quick
        # updates hover on a motion, not on the surface's enter. A second's
        # pause first: in the nested KWin a fake-input modifier re-creates
        # the seat's pointer, and a leave right after it can be lost (see zoom).
        "$TT_FAKE" sleep 1000 move 640 400 sleep 200 move "$bx" $((by - 6)) sleep 100 move "$bx" "$by" sleep 300
        check "$mod-keyboard-over-the-band" "boolean true" "$(prop ClockKeyboard)"
        fans=$(prop FansOpened)
        steps=""
        i=1
        while [ "$i" -le 12 ]; do
            steps="$steps move $((bx + (80 - bx) * i / 12)) $((by + (780 - by) * i / 12)) sleep 30"
            i=$((i + 1))
        done
        "$TT_FAKE" keydown "$key" sleep 100 down left sleep 150 $steps sleep 200 up left sleep 100 keyup "$key" sleep 600
        info "$mod-band-drag: default $(prop DefaultPlacement), pie $(prop PieOpen)"
        check "$mod-band-drag-no-pie-flash" "$fans" "$(prop FansOpened)"
        check "$mod-band-drag-moves" yes "$([ "$(prop DefaultPlacement)" != right-top ] && echo yes || echo no)"
        check "$mod-band-drag-no-pie" "boolean false" "$(prop PieOpen)"
        stop_app
        rm -f "$XDG_CONFIG_HOME/ticktockrc"
    done
    # The setting applies live (plan task 6.3).
    start_app
    check modifier-default meta "$(prop MoveModifier)"
    setting Timepiece MoveModifier alt
    sleep 1
    check modifier-live alt "$(prop MoveModifier)"
    stop_app
    ;;
drag)
    start_app
    clock=$(prop ClockRect); x=$(cx "$clock"); y=$(cy "$clock")
    # Rule 4.15: press and hold the clock (the home pie opens, then closes as
    # the move starts), drag to the upper left, let go: it lands at the
    # nearest placement, which becomes the default and is saved.
    steps=""
    i=1
    while [ "$i" -le 12 ]; do
        steps="$steps move $((x + (60 - x) * i / 12)) $((y + (200 - y) * i / 12)) sleep 30"
        i=$((i + 1))
    done
    "$TT_FAKE" move "$x" "$y" sleep 150 down left sleep 1000 $steps sleep 200 up left sleep 600
    check dropped-default left-top "$(prop DefaultPlacement)"
    waitprop Placement left-top
    check moved left-top "$(prop Placement)"
    check no-pie "boolean false" "$(prop PieOpen)"
    check nothing-chosen "" "$(prop LastActivated)"
    checkmatch saved "*Placement=left-top*" "$(cat "$XDG_CONFIG_HOME/ticktockrc" 2>/dev/null | tr '\n' ' ')"
    call Snapshot "string:$h/dragged.png"
    # Rule 4.18: with no room the bead; click, hold and drag moves it to any
    # edge, where it stays.
    window Alpha
    win Alpha "w.setMaximize(true, true);"
    waitprop Presence bead
    check bead bead "$(prop Presence)"
    clock=$(prop ClockRect); x=$(cx "$clock"); y=$(cy "$clock")
    steps=""
    i=1
    while [ "$i" -le 12 ]; do
        steps="$steps move $((x + (1270 - x) * i / 12)) $((y + (300 - y) * i / 12)) sleep 30"
        i=$((i + 1))
    done
    "$TT_FAKE" move "$x" "$y" sleep 150 down left sleep 100 $steps sleep 200 up left sleep 600
    check still-a-bead bead "$(prop Presence)"
    check bead-on-the-right right-top "$(prop Placement)"
    check bead-where-dropped "1250,300" "$(cx "$(prop ClockRect)"),$(cy "$(prop ClockRect)")"
    check default-unchanged left-top "$(prop DefaultPlacement)"
    call Snapshot "string:$h/bead-dragged.png"
    ;;
bandedges)
    # TP-01: the band's outer end as drawn on the GPU path (the curve
    # renderer), at the live Dell's 1366x768 where the clock's scale is
    # fractional; five placements (both tick sides, both side edges, a
    # corner) at three zooms. The end is round (the maintainer, 2026-12-12). timepiece-test-edges measures each Snapshot's alpha and
    # leaves the tip over a light background at 8x beside it.
    # TICKTOCK_TEST_SCALE sets the output's scale (bandedges-125: 1.25, the
    # fractional-scale workstation, 2026-12-13); the Snapshot is in device
    # pixels, so the band's rectangle is too.
    s="${TICKTOCK_TEST_SCALE:-1}"
    if [ "$s" != 1 ]; then
        kscreen-doctor "output.1.scale.$s" >"$h/kscreen.log" 2>&1
        sleep 1.5
    fi
    start_app
    checkmatch device-pixel-ratio "* $s" "$(prop DevicePixelRatio)"
    checkmatch band-curve-renderer "*rendererType 4 curve*" "$(grep -m1 'band shape rendererType' "$h/app.log")"
    for place in bottom-center top-center left-bottom right-top bottom-right; do
        call SetDefaultPlacement "string:$place"
        sleep 1
        for z in 1.0 1.12 1.25; do
            call SetZoom "double:$z"
            sleep 0.6
            band=$(prop StatusBandRect); clock=$(prop ClockRect)
            if [ "$(echo "$band" | cut -d, -f4)" -gt "$(echo "$band" | cut -d, -f3)" ]; then
                if [ "$(cy "$band")" -lt "$(cy "$clock")" ]; then side=top; else side=bottom; fi
            elif [ "$(cx "$band")" -lt "$(cx "$clock")" ]; then side=left; else side=right; fi
            info "$place zoom $z: band=$band clock=$clock outer=$side"
            call Snapshot "string:$h/edges-$place-$z.png"
            dband=$(echo "$band" | awk -F, -v s="$s" '{ printf "%d,%d,%d,%d", $1 * s + 0.5, $2 * s + 0.5, $3 * s + 0.5, $4 * s + 0.5 }')
            "$TT_EDGES" "$h/edges-$place-$z.png" "$dband" "$side" "$place-z$z" "$h/tip-$place-$z" >>"$r" 2>>"$h/edges.log" \
                || echo "check $place-z$z-measured FAIL timepiece-test-edges exited $?" >>"$r"
        done
    done
    ;;
screens)
    # Two outputs as on the fractional-scale workstation (2026-12-13): one
    # at scale 1, one at 1.25 to its right. The Timepiece goes on Plasma's
    # primary output (kde_output_order_v1), not Qt's first screen, and
    # follows it when it changes; wherever it is it draws at that output's
    # ratio, 1.25 through wp_fractional_scale_v1 (not the output's buffer
    # scale of 2), and says so in its log. When its output goes, every
    # surface is made again on the one left, and back again when that one
    # returns as the primary (there and back: a reused surface keeps its
    # first scale, home-search#103).
    outputs() { kscreen-doctor -j 2>/dev/null | python3 -c '
import json, sys
for o in json.load(sys.stdin)["outputs"]:
    if not o.get("enabled", True):
        continue
    m = [x for x in o.get("modes", []) if x["id"] == o.get("currentModeId")]
    w = m[0]["size"]["width"] if m else 0
    print(o["id"], o["name"], o["pos"]["x"], o["pos"]["y"], w, o["scale"], o.get("priority", 0))'; }
    outputs >"$h/outputs-before"
    o1=$(sed -n 1p "$h/outputs-before"); o2=$(sed -n 2p "$h/outputs-before")
    id1=${o1%% *}; id2=${o2%% *}
    n1=$(echo "$o1" | cut -d' ' -f2); n2=$(echo "$o2" | cut -d' ' -f2)
    w1=$(echo "$o1" | cut -d' ' -f5)
    # The scale 1 output is Plasma's primary.
    kscreen-doctor "output.$id1.scale.1" "output.$id1.position.0,72" "output.$id2.scale.1.25" "output.$id2.position.$w1,0" \
        >"$h/kscreen-set.log" 2>&1
    sleep 1
    # Primary on its own: set with a layout change it does not hold.
    kscreen-doctor "output.$id1.primary" >>"$h/kscreen-set.log" 2>&1
    sleep 1.5
    outputs >"$h/outputs-after"
    info "outputs (id name x y width scale priority): $(tr '\n' ';' <"$h/outputs-after")"
    on() { # name scale step: The Timepiece on that output, at that ratio, mapped, logged
        i=0
        while [ "$i" -lt 50 ] && [ "$(prop Screen)" != "$1" ]; do sleep 0.1; i=$((i + 1)); done
        sleep 1.5
        check "$3-output" "$1" "$(prop Screen)"
        checkmatch "$3-ratio" "* $2" "$(prop DevicePixelRatio)"
        check "$3-mapped" "boolean true" "$(prop Mapped)"
        checkmatch "$3-logged" "*The Timepiece on $1 at device pixel ratio $2*" "$(grep "The Timepiece on" "$h/app.log" | tail -n 1)"
    }
    # At twice the standard speed, so a new surface's entrance can be sampled.
    TT_MOTION_ARGS="--motion 2" start_app
    checkmatch order-logged "*Plasma's output order: $n1, $n2*" "$(grep -m1 "output order" "$h/app.log")"
    on "$n1" 1 starts-on-plasmas-primary
    # Plasma's primary changes: it follows, at the new output's ratio.
    # Made anew on the other output, it fades in where it belongs there,
    # never sliding across from the old output's coordinates (the audit of
    # 2026-12-13): sampled from before the change.
    : >"$h/frames-entrance"
    (end=$(( $(date +%s%N) + 2500000000 ))
     while [ "$(date +%s%N)" -lt "$end" ]; do printf '%s\n' "$(prop Frame)" >>"$h/frames-entrance"; done) &
    sampler=$!
    sleep 0.15
    kscreen-doctor "output.$id2.primary" >>"$h/kscreen-set.log" 2>&1
    wait "$sampler"
    on "$n2" 1.25 follows-the-new-primary
    target=$(prop ClockRect); tc=$(echo "$target" | awk -F, '{ printf "%.1f,%.1f", $1 + $3 / 2, $2 + $4 / 2 }')
    res=$(awk -F'[|,]' -v t="$tc" 'BEGIN { split(t, c, ",") }
        NF >= 6 { n++; o = $5 + 0; if (o > 0.05 && o < 0.95) mid++; if (o > 0.05 && seen) { d = sqrt(($1 - c[1]) ^ 2 + ($2 - c[2]) ^ 2); if (d > m) m = d } if (o < 0.05) seen = 1 }
        END { printf "%s faded-between=%d max-off=%.1f frames=%d", (mid >= 1 && m <= 2) ? "ok" : "bad", mid, m, n }' "$h/frames-entrance")
    info "entrance on $n2: $res"
    checkmatch new-surface-fades-in-in-place "ok *" "$res"
    call OpenFan string:tray
    sleep 0.8
    check pie-opens "boolean true" "$(prop PieOpen)"
    "$TT_FAKE" key 1 sleep 500
    # Its output goes: made again on the one left.
    kscreen-doctor "output.$id2.disable" >>"$h/kscreen-set.log" 2>&1
    on "$n1" 1 moved-off-the-gone-output
    # It returns as the primary: back there, at 1.25 again.
    kscreen-doctor "output.$id2.enable" "output.$id2.scale.1.25" >>"$h/kscreen-set.log" 2>&1
    sleep 1
    kscreen-doctor "output.$id2.primary" >>"$h/kscreen-set.log" 2>&1
    on "$n2" 1.25 back-on-the-returned-primary
    ;;
handaa)
    # The hands at a fractional scale (the maintainer's workstation at 1.25,
    # 2026-12-13): TICKTOCK_TEST_SCALE sets the output's scale
    # (kscreen-doctor); the clock stopped at 10:08 (hour hand at 304
    # degrees, minute hand at 48), at zoom 1 and 2, timepiece-test-edges
    # --hand measures both hands' long edges in device pixels.
    s="${TICKTOCK_TEST_SCALE:-1}"
    if [ "$s" != 1 ]; then
        kscreen-doctor "output.1.scale.$s" >"$h/kscreen.log" 2>&1
        sleep 1.5
    fi
    start_app
    checkmatch device-pixel-ratio "* $s" "$(prop DevicePixelRatio)"
    call SetNow "string:2026-12-13T10:08:00"
    sleep 0.5
    for z in 1.0 2.0; do
        call SetZoom "double:$z"
        sleep 0.8
        clock=$(prop ClockRect)
        info "scale $s zoom $z: clock=$clock"
        call Snapshot "string:$h/hands-$s-$z.png"
        # Centre and unit (the face's 44th) in device pixels; the spans keep
        # clear of the hub (2.5 units) and the tips.
        set -- $(echo "$clock" | awk -F, -v s="$s" '{ u = $3 / 44 * s; printf "%.2f,%.2f %.3f", ($1 + $3 / 2) * s, ($2 + $4 / 2) * s, u }')
        c="$1"; u="$2"
        "$TT_EDGES" --hand "$h/hands-$s-$z.png" "$c" 304 "$(echo "$u" | awk '{ print 3 * $1 }')" \
            "$(echo "$u" | awk '{ printf "%.2f,%.2f", 4 * $1, 10 * $1 }')" "hour-s$s-z$z" "$h/hour-$s-$z" >>"$r" 2>>"$h/edges.log" \
            || echo "check hour-s$s-z$z-measured FAIL timepiece-test-edges exited $?" >>"$r"
        "$TT_EDGES" --hand "$h/hands-$s-$z.png" "$c" 48 "$(echo "$u" | awk '{ print 2 * $1 }')" \
            "$(echo "$u" | awk '{ printf "%.2f,%.2f", 4 * $1, 15 * $1 }')" "minute-s$s-z$z" "$h/minute-$s-$z" >>"$r" 2>>"$h/edges.log" \
            || echo "check minute-s$s-z$z-measured FAIL timepiece-test-edges exited $?" >>"$r"
    done
    ;;
aim)
    # The aim follows the pointer (the maintainer, 2026-12-13): at each
    # placement, corner fans included, the pointer anywhere in a drawn slice
    # (its middle, SlicePoint, and four points off it, AimPoints) aims that
    # slice (a dimmed one aims nothing). On a pie from the clock (the home
    # pie, the Timepiece pie) the clock's hand points at the pointer itself,
    # never snapping to a slice; a key aims with no pointer, and the hand
    # points at the aimed slice's centre. A band's fan leaves the hand
    # alone. The home menu carries its own fan and corner orders, so the
    # drawn order is not the items' order (the engine's slotOrder());
    # TICKTOCK_TEST_SCALE runs it at a fractional output scale.
    if [ "${TICKTOCK_TEST_SCALE:-1}" != 1 ]; then
        kscreen-doctor "output.1.scale.$TICKTOCK_TEST_SCALE" >"$h/kscreen.log" 2>&1
        sleep 1.5
    fi
    start_app
    info "window $(grep -m1 'window QSize' "$h/app.log" | sed 's/.*window //') at scale ${TICKTOCK_TEST_SCALE:-1}"
    call SetHomeMenu "string:{\"format\":\"org.ticktock.menu\",\"version\":2,\"menu\":{\"id\":\"home\",\"label\":\"Home\",\"layouts\":{\"fan\":[\"item:favorites\",\"item:music\",\"item:settings\",\"item:power\",\"item:table\",\"item:context\",\"item:windows\",\"item:apps\"],\"corner\":[\"item:table\",\"item:apps\",\"item:music\",\"item:windows\",\"item:favorites\",\"item:context\",\"item:power\",\"item:settings\"]},\"items\":[{\"id\":\"apps\",\"label\":\"Apps\"},{\"id\":\"windows\",\"label\":\"Windows\"},{\"id\":\"context\",\"label\":\"Context\"},{\"id\":\"table\",\"label\":\"Table\"},{\"id\":\"power\",\"label\":\"Power actions\"},{\"id\":\"settings\",\"label\":\"Settings\"},{\"id\":\"music\",\"label\":\"Music\"},{\"id\":\"favorites\",\"label\":\"Favorites\"}]}}"
    reordered=0
    # TICKTOCK_TEST_PLACEMENTS narrows them (aim-scaled: an edge, a side, a corner).
    for place in ${TICKTOCK_TEST_PLACEMENTS:-bottom-center top-center left-bottom right-top bottom-right top-left}; do
        call SetDefaultPlacement "string:$place"
        waitprop Placement "$place" 30 || true
        sleep 1
        for kind in home tray status; do
            call OpenFan "string:$kind"
            sleep 0.8
            slices=$(prop Slices); order=$(prop SliceOrder); dimmed=$(prop DimmedSlices)
            info "$place $kind: $(prop PieShape) | $slices | order $order | dimmed $dimmed"
            [ "$kind" = home ] && [ -n "$order" ] && [ "$order" != "0,1,2,3,4,5,6,7" ] && reordered=$((reordered + 1))
            bad=""
            clock=$(prop ClockRect)
            IFS='|'; set -- $slices; unset IFS
            for label in "$@"; do
                p=$(ask SlicePoint "string:$label")
                [ -n "$p" ] || { bad="$bad $label:no-point"; continue; }
                more=""; [ "$kind" = status ] || more=$(ask AimPoints "string:$label")
                for q in $p $more; do
                    "$TT_FAKE" move "$(px "$q")" "$(py "$q")" sleep 150
                    a=$(prop Aim)
                    aimed=${a%%@*}; hand=${a#*|}
                    # A dimmed slice takes no aim (the engine); any other is aimed.
                    case "|$dimmed|" in
                        *"|$label|"*) [ "$aimed" = - ] || bad="$bad $label@$q:dimmed-but-aimed=$aimed" ;;
                        *) [ "$aimed" = "$label" ] || bad="$bad $label@$q:aimed=$aimed" ;;
                    esac
                    if [ "$kind" = status ]; then
                        # A band's fan has its own hub: the clock's hand keeps the time.
                        [ "$hand" = - ] || bad="$bad $label@$q:hand-aims=$hand"
                        continue
                    fi
                    # A pie from the clock: the hand points at the pointer, from
                    # the clock's centre, within 2 degrees (none while the
                    # pointer is on the clock face).
                    want=$(printf '%s %s\n' "$clock" "$q" | awk '{ split($1, c, ","); split($2, p, ",");
                        cx = c[1] + c[3] / 2; cy = c[2] + c[4] / 2; dx = p[1] - cx; dy = p[2] - cy;
                        if (sqrt(dx * dx + dy * dy) <= c[3] / 2) { print "-"; exit }
                        a = atan2(dx, -dy) * 180 / 3.14159265; if (a < 0) a += 360; printf "%.1f", a }')
                    if [ "$want" = - ]; then
                        [ "$hand" = - ] || bad="$bad $label@$q:hand-on-the-clock=$hand"
                    elif [ "$hand" = - ]; then
                        bad="$bad $label@$q:no-hand(want=$want)"
                    else
                        off=$(awk -v a="$hand" -v b="$want" 'BEGIN { d = a - b; if (d < 0) d = -d; if (d > 180) d = 360 - d; print (d <= 2) ? "ok" : d }')
                        [ "$off" = ok ] || bad="$bad $label@$q:hand=$hand,pointer=$want"
                    fi
                done
            done
            if [ "$kind" = home ] && [ -z "$bad" ]; then
                # Keys aim with no pointer: the hand points at the aimed
                # slice's centre (evdev 106: Right).
                "$TT_FAKE" key 106 sleep 400
                a=$(prop Aim); centre=${a#*@}; centre=${centre%|*}; hand=${a#*|}
                info "$place home after a key: $a"
                [ "${a%%@*}" = - ] || [ "$hand" = "$centre" ] || bad="$bad key:hand=$hand,slice=$centre"
            fi
            check "$place-$kind-aims-under-pointer" "" "$bad"
            "$TT_FAKE" key 1 sleep 600
            [ "$(prop PieOpen)" = "boolean false" ] || { "$TT_FAKE" key 1 sleep 600; }
        done
    done
    # The test means something only if the drawn order differed somewhere.
    check home-drawn-order-differs yes "$([ "$reordered" -gt 0 ] && echo yes || echo no)"
    ;;
announce)
    # notifications#73: the rectangles are announced when they change on
    # their own too (icons coming and going, a zoom, the bead dragged along
    # its edge), in one PropertiesChanged per frame at most, each with the
    # move it belongs to (MoveMs, MoveEasing), so a listener needs no
    # polling. Read as they go out, one signal a line.
    window Alpha
    gdbus monitor --session --dest org.ticktock.Timepiece --object-path /Timepiece >"$h/signals.log" 2>&1 &
    monitor=$!
    TT_MOTION_ARGS="--motion 1" start_app
    clear_spot Alpha 60
    waitprop Placement bottom-center
    sleep 2
    signals() { grep 'PropertiesChanged' "$h/signals.log"; }
    mark() { seen=$(signals | wc -l); }
    since() { signals | tail -n "+$((seen + 1))"; }
    # one name has... -- lacks...: one signal since the mark has all of these
    # and none of those.
    one() {
        name="$1"; shift
        left=$(since); without=""
        for want in "$@"; do
            [ "$want" = -- ] && { without=1; continue; }
            if [ -n "$without" ]; then left=$(printf '%s\n' "$left" | grep -vF -- "$want")
            else left=$(printf '%s\n' "$left" | grep -F -- "$want"); fi
        done
        if [ -n "$left" ]; then say "check $name ok $(printf '%s\n' "$left" | head -n 1)"
        else say "check $name FAIL no one signal with: $* in: $(since | tr '\n' ' ')"; fi
    }
    # An icon comes, then goes: the band's length, at once, nothing else moved.
    mark; before=$(prop Footprint)
    setting Timepiece AlwaysShow "battery,volume"
    sleep 1
    check icon-changes-the-footprint yes "$([ "$(prop Footprint)" != "$before" ] && echo yes || echo no)"
    one icon-comes "'Footprint': <'$(prop Footprint)'>" "'MoveMs': <0>" -- "'Presence'" "'Placement'"
    mark
    setting Timepiece AlwaysShow --delete
    sleep 1
    one icon-goes "'Footprint': <'$before'>" "'MoveMs': <0>" -- "'Presence'" "'Placement'"
    # A zoom: the clock and the recall button, with no change of place.
    mark
    call SetZoom double:1.2
    sleep 1
    one zoom "'ClockRect': <'$(prop ClockRect)'>" "'RecallRect': <'$(prop RecallRect)'>" "'Footprint': <'$(prop Footprint)'>" "'MoveMs': <0>" -- "'Presence'" "'Placement'"
    # A burst of changes: at most one signal per frame, the last one true.
    mark; t0=$(date +%s%N)
    z=0; calls=""
    while [ "$z" -lt 60 ]; do call SetZoom "double:1.$((10 + z))" & calls="$calls $!"; z=$((z + 1)); done
    for c in $calls; do wait "$c"; done
    ms=$(( ($(date +%s%N) - t0) / 1000000 ))
    call SetZoom double:1
    sleep 1
    sent=$(since | wc -l)
    info "burst: 60 zooms in $ms ms, $sent signals"
    check burst-is-coalesced yes "$([ "$sent" -ge 1 ] && [ "$sent" -le $((ms / 16 + 3)) ] && [ "$sent" -lt 50 ] && echo yes || echo "no: $sent in $ms ms")"
    checkmatch burst-ends-true "*'ClockRect': <'$(prop ClockRect)'>*" "$(since | tail -n 1)"
    # The bead: its place and the move's own time in the same signal.
    mark
    win Alpha "w.setMaximize(true, true);"
    waitprop Presence bead; sleep 1
    one bead "'Presence': <'bead'>" "'ClockRect': <'$(prop ClockRect)'>" "'MoveMs': <320>" "'MoveEasing': <'InOutCubic'>"
    # Dragged along its edge and let go still: only its place changes.
    clock=$(prop ClockRect); x=$(cx "$clock"); y=$(cy "$clock"); was=$(prop Placement)
    steps=""; i=1
    while [ "$i" -le 10 ]; do steps="$steps move $((x - 12 * i)) $y sleep 30"; i=$((i + 1)); done
    mark
    "$TT_FAKE" move "$x" "$y" sleep 150 down left sleep 100 $steps sleep 200 up left sleep 800
    info "dragged: $clock to $(prop ClockRect), $(prop Presence) $was $(prop Placement)"
    check bead-dragged-along "$((x - 120))" "$(cx "$(prop ClockRect)")"
    one bead-drag "'ClockRect': <'$(prop ClockRect)'>" "'MoveMs': <320>" "'MoveEasing': <'InOutCubic'>" -- "'Presence'" "'Placement'"
    # Flicked along it (rule 4.23): it coasts, OutQuad, for its own time. The
    # drag and the release are real; the release's velocity is set, since a
    # busy machine spaces the moves out until they are no flick. 1400 px/s
    # against 2500 px/s²: 560 ms, 392 px past the drop.
    clock=$(prop ClockRect); x=$(cx "$clock"); y=$(cy "$clock")
    steps=""; i=1
    while [ "$i" -le 12 ]; do steps="$steps move $((x - 14 * i)) $y sleep 10"; i=$((i + 1)); done
    mark
    call SetReleaseVelocity double:-1400 double:0
    "$TT_FAKE" move "$x" "$y" sleep 150 down left sleep 100 $steps up left sleep 1500
    info "flicked: $clock to $(prop ClockRect), $(prop MoveMs) $(prop MoveEasing)"
    check bead-coasts-past-the-drop "$((x - 168 - 392))" "$(cx "$(prop ClockRect)")"
    one bead-flick "'ClockRect': <'$(prop ClockRect)'>" "'MoveEasing': <'OutQuad'>" "'MoveMs': <560>" -- "'MoveMs': <0>"
    # Every signal says how the move goes.
    check each-with-its-move "" "$(signals | grep -v "'MoveMs'.*'MoveEasing'\|'MoveEasing'.*'MoveMs'")"
    kill "$monitor" 2>/dev/null
    ;;
parts)
    # The maintainer, 2026-12-16: dragged from right-top to bottom-left, the
    # wide digital clock lay over the notification and overview buttons, as
    # the segments kept the side edge's clock length (a binding loop). Every
    # app log is searched for one too (run-e2e.sh).
    # As there: several icons, zoom 1.24, TICKTOCK_TEST_SCALE 1.25, and real
    # motion (parts-125; parts is the same at 1).
    if [ "${TICKTOCK_TEST_SCALE:-1}" != 1 ]; then
        kscreen-doctor "output.1.scale.$TICKTOCK_TEST_SCALE" >"$h/kscreen.log" 2>&1
        sleep 1.5
    fi
    mkdir -p "$XDG_CONFIG_HOME"
    printf '[Timepiece]\nFace=wide-digital\nPlacement=right-top\nAlwaysShow=volume,brightness,battery,network,bluetooth,dnd,nightlight\n' >>"$XDG_CONFIG_HOME/ticktockrc"
    TT_MOTION_ARGS="--motion 1" start_app
    call SetZoom double:1.24
    sleep 0.5
    info "parts: $(prop ClockRect) $(prop RecallRect) $(prop OverviewRect) $(prop Footprint)"
    rows() { # the parts in order along the edge, each within 1 px of the next
        printf '%s %s %s %s %s\n' "$(prop Placement)" "$(prop ClockRect)" "$(prop RecallRect)" "$(prop OverviewRect)" "$(prop Footprint)" | awk '{
            side = $1 ~ /^(left|right)-/
            for (i = 2; i <= 5; i++) { split($i, a, ","); s[i] = side ? a[2] : a[1]; e[i] = s[i] + (side ? a[4] : a[3]) }
            bad = ""
            far = $1 ~ /^(left|right)-bottom$|^(top|bottom)-right$/
            if ($1 ~ /center$/) { if (s[2] - e[3] > 1 || e[3] - s[2] > 1 || s[4] - e[2] > 1 || e[2] - s[4] > 1) bad = "not side by side" }
            else if (far) { if (e[5] - e[2] > 1 || s[2] - e[3] > 1 || e[3] - s[2] > 1 || s[3] - e[4] > 1 || e[4] - s[3] > 1) bad = "not side by side" }
            else if (s[2] - s[5] > 1 || s[3] - e[2] > 1 || e[2] - s[3] > 1 || s[4] - e[3] > 1 || e[3] - s[4] > 1) bad = "not side by side"
            for (i = 2; i <= 4; i++) if (s[i] < s[5] - 1 || e[i] > e[5] + 1) bad = bad " outside the footprint"
            print $1, bad == "" ? "ok" : bad ": " $0 }'
    }
    check starts "right-top ok" "$(rows)"
    for p in bottom-left left-bottom bottom-right right-bottom top-left left-top top-right right-top bottom-right left-top bottom-left right-bottom top-right bottom-center right-top top-left; do
        was=$(prop Placement)
        call SetDefaultPlacement "string:$p"; waitprop Placement "$p"
        sleep 0.2
        check "$was-to-$p" "$p ok" "$(rows)"
    done
    size=$(grep -m1 'window QSize' "$h/app.log" | sed 's/.*QSize(\([0-9]*\), \([0-9]*\)).*/\1 \2/'); sw=${size% *}; sh=${size#* }
    carry() { # from x y: held, carried there, let go
        call SetDefaultPlacement "string:$1"; waitprop Placement "$1"; sleep 2.5
        c=$(prop ClockRect); x=$(cx "$c"); y=$(cy "$c"); steps=""; i=1
        while [ "$i" -le 12 ]; do steps="$steps move $((x + ($2 - x) * i / 12)) $((y + ($3 - y) * i / 12)) sleep 30"; i=$((i + 1)); done
        "$TT_FAKE" move "$x" "$y" sleep 150 down left sleep 1000 $steps sleep 200 up left sleep 600
        check "carried-from-$1" "$4 ok" "$(rows)"
    }
    for again in 1 2; do
        carry right-top 70 $((sh - 20)) bottom-left
        carry left-bottom $((sw - 70)) 20 top-right
        carry bottom-left $((sw - 20)) 40 right-top
        carry top-right 20 $((sh - 40)) left-bottom
    done
    ;;
timeformat)
    # The maintainer, 2026-12-16: the digital faces "follow Plasma", 12 or 24
    # hours. Both of Plasma's files are written as it writes them, renamed
    # into place, while The Timepiece runs.
    unset LC_ALL LC_TIME; export LANG=C.UTF-8
    mkdir -p "$XDG_CONFIG_HOME"
    region() { printf '[Formats]\nLANG=%s\n%b' "$1" "${2:+LC_TIME=$2\n}" >"$XDG_CONFIG_HOME/lrc.new"; mv "$XDG_CONFIG_HOME/lrc.new" "$XDG_CONFIG_HOME/plasma-localerc"; }
    applet() { # use24hFormat, or nothing: a digital clock never configured
        rc="$XDG_CONFIG_HOME/plasma-org.kde.plasma.desktop-appletsrc"
        printf '[Containments][2]\nplugin=org.kde.panel\n\n[Containments][2][Applets][20]\nplugin=org.kde.plasma.digitalclock\n%b' \
            "${1:+\n[Containments][2][Applets][20][Configuration][Appearance]\nuse24hFormat=$1\n}" >"$rc.new"
        mv "$rc.new" "$rc"; }
    printf '[Timepiece]\nFace=wide-digital\nPlacement=bottom-center\n' >>"$XDG_CONFIG_HOME/ticktockrc"
    region en_US.UTF-8; applet
    start_app
    at() { # name expected: the same morning and evening
        call SetNow string:2026-12-16T09:05:00; waitprop ClockText "${2%%|*}"; check "$1-morning" "${2%%|*}" "$(prop ClockText)"
        call Snapshot "string:$h/$1.png"
        call SetNow string:2026-12-16T22:58:00; waitprop ClockText "${2#*|}"; check "$1-evening" "${2#*|}" "$(prop ClockText)"
    }
    at region-12 "9:05 AM|10:58 PM"
    region en_US.UTF-8 de_DE.UTF-8; at lc-time-wins "09:05|22:58"
    region en_US.UTF-8; at lc-time-taken-out "9:05 AM|10:58 PM"
    applet 2; at clock-says-24 "09:05|22:58"
    applet 1; at clock-says-region "9:05 AM|10:58 PM"
    region de_DE.UTF-8; at region-24 "09:05|22:58"
    applet 0; at clock-says-12 "9:05 AM|10:58 PM"
    ;;
idle)
    # The animations thread, 2026-12-16: the detailed face drew about 50
    # frames a second with nothing happening. Counted over 10 s, at the
    # usual speed: a swing with no duration would hide it.
    mkdir -p "$XDG_CONFIG_HOME"
    printf '[Timepiece]\nFace=classic\nPlacement=bottom-center\n' >>"$XDG_CONFIG_HOME/ticktockrc"
    TT_MOTION_ARGS="--motion 1" start_app
    drawn() { prop FramesDrawn | awk '{ print $NF }'; }
    in_ten() { # frames drawn in 10 s within one minute (the minute hand moves at its end)
        s=$(date +%S); s=${s#0}; [ "$s" -le 47 ] && [ "$s" -ge 1 ] || sleep $((s == 0 ? 1 : 61 - s))
        a=$(drawn); sleep 10; echo $(($(drawn) - a)); }
    between() { [ "$1" -ge "$2" ] && [ "$1" -le "$3" ] && echo yes || echo "no: $1"; }
    "$TT_FAKE" move 300 200 sleep 100; sleep 4
    n_=$(in_ten); info "classic: $n_ frames in 10 s"; check classic-draws-nothing yes "$(between "$n_" 0 1)"
    setting Timepiece Face detailed; sleep 2
    n_=$(in_ten); info "detailed: $n_ frames in 10 s"; check detailed-once-a-second yes "$(between "$n_" 9 12)"
    window Alpha; win Alpha "w.setMaximize(true, true);"; waitprop Presence bead; sleep 3
    n_=$(in_ten); info "detailed bead: $n_ frames in 10 s"; check bead-once-a-second yes "$(between "$n_" 9 12)"
    win Alpha "w.fullScreen = true;"; waitprop Presence behind; sleep 2
    n_=$(in_ten); info "detailed behind a full screen: $n_ frames in 10 s"; check behind-draws-nothing 0 "$n_"
    win Alpha "w.fullScreen = false;"; waitprop Presence bead; sleep 3
    n_=$(in_ten); info "detailed bead again: $n_ frames in 10 s"; check back-once-a-second yes "$(between "$n_" 9 12)"
    # A screen that is off: KWin stops its render loop, so no surface is
    # asked for a frame (Plasma 6.6, drm_output.cpp). Its virtual screen
    # cannot turn off, so this session's own KWin is paused instead.
    kwin_=$PPID; while [ "$(cat "/proc/$kwin_/comm")" != kwin_wayland ] && [ "$kwin_" -gt 1 ]; do kwin_=$(awk '{ print $4 }' "/proc/$kwin_/stat"); done
    if [ "$kwin_" -gt 1 ]; then
        kill -STOP "$kwin_"; sleep 3; n_=$(in_ten); kill -CONT "$kwin_"
        info "detailed, no frames asked for: $n_ frames in 10 s"; check off-draws-nothing 0 "$n_"
        sleep 3
        n_=$(in_ten); info "detailed, on again: $n_ frames in 10 s"; check on-once-a-second yes "$(between "$n_" 9 12)"
    else
        check found-kwin yes no
    fi
    ;;
facebeads)
    # The maintainer, 2026-12-16: the wide digital face stands along a side
    # edge, and every face folds into a bead of its own shape. ClockRect, the
    # footprint and the input region agree, at TICKTOCK_TEST_SCALE.
    if [ "${TICKTOCK_TEST_SCALE:-1}" != 1 ]; then
        kscreen-doctor "output.1.scale.$TICKTOCK_TEST_SCALE" >"$h/kscreen.log" 2>&1
        sleep 1.5
    fi
    mkdir -p "$XDG_CONFIG_HOME"
    printf '[Timepiece]\nFace=wide-digital\nPlacement=right-top\n' >>"$XDG_CONFIG_HOME/ticktockrc"
    start_app
    checkmatch device-pixel-ratio "* ${TICKTOCK_TEST_SCALE:-1}" "$(prop DevicePixelRatio)"
    # wide, tall or round, from the rectangle: the wide face is 104 by 44,
    # its bead about 59 by 33 (as long as its time needs, by the font).
    shape() { echo "$1" | awk -F, '{ r = $3 / $4; print (r > 1.6 && r < 2.5) ? "wide" : (r > 0.4 && r < 0.625) ? "tall" : (r > 0.97 && r < 1.03) ? "round" : "other " r }'; }
    size=$(grep -m1 'window QSize' "$h/app.log" | sed 's/.*QSize(\([0-9]*\), \([0-9]*\)).*/\1 \2/'); sw=${size% *}; sh=${size#* }
    check stands-on-the-right tall "$(shape "$(prop ClockRect)")"
    thick=$(prop ClockRect | cut -d, -f3)
    call SetDefaultPlacement string:left-bottom; waitprop Placement left-bottom
    check stands-on-the-left tall "$(shape "$(prop ClockRect)")"
    call SetDefaultPlacement string:top-center; waitprop Placement top-center
    check lies-on-the-top wide "$(shape "$(prop ClockRect)")"
    call SetDefaultPlacement string:bottom-center; waitprop Placement bottom-center
    check lies-on-the-bottom wide "$(shape "$(prop ClockRect)")"
    window Alpha
    win Alpha "w.setMaximize(true, true);"
    waitprop Presence bead; sleep 0.3
    drag_to() { # x y: the bead, let go still
        c=$(prop ClockRect); x=$(cx "$c"); y=$(cy "$c"); steps=""; i=1
        while [ "$i" -le 10 ]; do steps="$steps move $((x + ($1 - x) * i / 10)) $((y + ($2 - y) * i / 10)) sleep 30"; i=$((i + 1)); done
        "$TT_FAKE" move "$x" "$y" sleep 150 down left sleep 100 $steps sleep 250 up left sleep 600 move $((sw / 2)) $((sh / 2)) sleep 300
    }
    for edge in right top left bottom; do
        case "$edge" in
            right) tx=$((sw - 6)); ty=$((sh / 3)); want=tall ;;
            top) tx=$((sw / 3)); ty=6; want=wide ;;
            left) tx=6; ty=$((sh / 2)); want=tall ;;
            bottom) tx=$((sw / 2)); ty=$((sh - 6)); want=wide ;;
        esac
        drag_to "$tx" "$ty"
        rect=$(prop ClockRect)
        info "$edge: $(prop Presence) $(prop Placement) $rect"
        check "$edge-bead" "bead $want" "$(prop Presence) $(shape "$rect")"
        checkmatch "$edge-on-its-edge" "$edge-*" "$(prop Placement)"
        check "$edge-footprint" "$rect" "$(prop Footprint)"
        check "$edge-input" "$rect" "$(prop InputRegion)"
        check "$edge-on-screen" yes "$(echo "$rect" | awk -F, -v w="$sw" -v h="$sh" '{ print ($1 >= 0 && $2 >= 0 && $1 + $3 <= w && $2 + $4 <= h) ? "yes" : "no" }')"
        check "$edge-three-quarters" yes "$(echo "$rect" | awk -F, -v f="$thick" '{ l = $3 < $4 ? $3 : $4; d = l - 0.75 * f; print (d < 1.5 && d > -1.5) ? "yes" : "no " l }')"
        call Snapshot "string:$h/bead-$edge.png"
    done
    # As long as the widest time needs, whatever the time.
    for at in 01:11 20:48; do
        call SetNow "string:2026-12-16T$at:00"; sleep 0.3
        check "steady-at-$at" "$rect" "$(prop ClockRect)"
    done
    # Another face while folded: its own bead at once, in the same spot.
    at="$(cx "$rect"),$(cy "$rect")"
    for face in minimal classic detailed digital; do
        setting Timepiece Face "$face"
        sleep 0.6
        rect=$(prop ClockRect)
        check "$face-bead" "bead round $face" "$(prop Presence) $(shape "$rect") $(prop Face)"
        off=$(echo "$at,$(cx "$rect"),$(cy "$rect")" | awk -F, '{ d = ($1 - $3) ^ 2 + ($2 - $4) ^ 2; print d <= 2 ? "same" : "moved" }')
        check "$face-same-spot" same "$off"
    done
    setting Timepiece Face wide-digital
    sleep 0.6
    check wide-again wide "$(shape "$(prop ClockRect)")"
    # A click near its end opens it: the whole capsule is the bead.
    rect=$(prop ClockRect)
    "$TT_FAKE" move $(($(px "$rect") + 8)) "$(cy "$rect")" sleep 200 down left sleep 60 up left sleep 600
    check end-click-opens "open-bead wide" "$(prop Presence) $(shape "$(prop ClockRect)")"
    ;;
motion)
    # The audit of 2026-12-13 ("Some of the Dodge animations are currently
    # missing or render from weird places"): each presence transition is
    # sampled frame by frame (D-Bus Frame, as fast as it answers) at twice
    # the standard durations (--motion 2), and checked: an animation runs
    # (several distinct frames of the clock's place or size), its first
    # frame is where The Timepiece was drawn before (within 6 px), and its
    # last is where it belongs, at its size (ClockRect, within 2 px). Coming back from behind a fullscreen app it
    # fades in where it now belongs, after a dodge that happened unseen,
    # never sliding from its old spot. TICKTOCK_TEST_SCALE runs it at a
    # fractional output scale.
    if [ "${TICKTOCK_TEST_SCALE:-1}" != 1 ]; then
        kscreen-doctor "output.1.scale.$TICKTOCK_TEST_SCALE" >"$h/kscreen.log" 2>&1
        sleep 1.5
    fi
    window Alpha; window Beta
    # The move as published (MoveMs, MoveEasing; notifications#72), with
    # PropertiesChanged for it.
    dbus-monitor --session "type='signal',interface='org.freedesktop.DBus.Properties',path='/Timepiece'" >"$h/props.log" 2>&1 &
    monitor=$!
    TT_MOTION_ARGS="--motion 2" start_app --rebead-ms 1500
    clear_spot Alpha 60; clear_spot Beta 700
    waitprop Placement bottom-center
    settle() { i=0; while [ "$i" -lt 60 ] && [ "$(prop Morphing)" = "boolean true" ]; do sleep 0.1; i=$((i + 1)); done; sleep 0.3; }
    settle
    centre() { prop Frame | cut -d'|' -f1 | cut -d, -f1,2; }
    # A busy machine may start or draw a transition late: one still running
    # at the end is recorded to its own end (6 s more at most).
    sample() { # tenths name: frames into $h/frames-<name>, one per line
        f="$h/frames-$2"; : >"$f"
        end=$(( $(date +%s%N) + $1 * 100000000 )); last=$((end + 6000000000))
        while [ "$(date +%s%N)" -lt "$end" ]; do printf '%s\n' "$(prop Frame)" >>"$f"; done
        while [ "$(date +%s%N)" -lt "$last" ] && [ "$(prop Morphing)" = "boolean true" ]; do printf '%s\n' "$(prop Frame)" >>"$f"; done
        printf '%s\n' "$(prop Frame)" >>"$f"
    }
    # during tenths name command...: sampling starts before the command, so
    # the first frame is from before the move.
    during() {
        dtenths="$1"; dname="$2"; shift 2
        sample "$dtenths" "$dname" & sampler=$!
        sleep 0.15
        "$@"
        wait "$sampler"
    }
    # moved name from-centre: animated, from there, to ClockRect. A frame
    # is the drawn clock's centre and size: a woken bead opens and refolds
    # with its clock on the bead's spot when the layout of its zone fits
    # there (the maintainer, 2026-12-18), so only its size changes, the
    # bead's growing to the open clock's and back, while the parts unfold
    # (folded). The last frame is the clock as it now belongs, size too.
    moved() {
        target=$(prop ClockRect)
        res=$(awk -F'[|,]' -v from="$2" -v t="$target" '
            BEGIN { split(from, f, ","); split(t, c, ","); tx = c[1] + c[3] / 2; ty = c[2] + c[4] / 2 }
            NF >= 6 { n++; x[n] = $1; y[n] = $2; w[n] = $3; hh[n] = $4; k = sprintf("%.0f,%.0f,%.0f,%.0f", $1, $2, $3, $4); if (!(k in seen)) { seen[k] = 1; d++ } }
            END {
                if (n == 0) { print "no-frames"; exit }
                d0 = sqrt((x[1] - f[1]) ^ 2 + (y[1] - f[2]) ^ 2); d1 = sqrt((x[n] - tx) ^ 2 + (y[n] - ty) ^ 2)
                s1 = w[n] - c[3]; if (s1 < 0) s1 = -s1; s = hh[n] - c[4]; if (s < 0) s = -s; if (s > s1) s1 = s
                printf "%s first-off=%.1f last-off=%.1f last-size-off=%.1f distinct=%d frames=%d", (d0 <= 6 && d1 <= 2 && s1 <= 2 && d >= 4) ? "ok" : "bad", d0, d1, s1, d, n }' "$h/frames-$1")
        info "$1: from $2 to $target: $res"
        checkmatch "$1-animates-from-where-it-was" "ok *" "$res"
    }
    # faded name dir(in|out): the body's opacity passes between 0 and 1.
    faded() {
        res=$(awk -F'|' -v dir="$2" '
            NF >= 3 { n++; o[n] = $2 + 0; if ($2 > 0.05 && $2 < 0.95) mid++ }
            END { if (n == 0) { print "no-frames"; exit }
                  ok = mid >= 2 && ((dir == "out" && o[n] <= 0.01) || (dir == "in" && o[n] >= 0.99))
                  printf "%s between=%d last=%.3f frames=%d", ok ? "ok" : "bad", mid, o[n], n }' "$h/frames-$1")
        info "$1: fade $2: $res"
        checkmatch "$1-fades-$2" "ok *" "$res"
    }
    # folded name dir(in|out): the parts fold into the clock (unfold 1 to 0) or out.
    folded() {
        res=$(awk -F'|' -v dir="$2" '
            NF >= 3 { n++; u[n] = $3 + 0; if ($3 > 0.05 && $3 < 0.95) mid++ }
            END { if (n == 0) { print "no-frames"; exit }
                  ok = mid >= 2 && ((dir == "in" && u[n] <= 0.01) || (dir == "out" && u[n] >= 0.99))
                  printf "%s between=%d last=%.3f frames=%d", ok ? "ok" : "bad", mid, u[n], n }' "$h/frames-$1")
        info "$1: fold $2: $res"
        checkmatch "$1-folds-$2" "ok *" "$res"
    }
    # 1. Dodge: a window over the spot; it slides along the edge (rule 4.17).
    c=$(centre)
    during 24 dodge win Alpha "w.frameGeometry = {x: 400, y: 450, width: 480, height: 340};"
    moved dodge "$c"
    check dodge-published-ms "int32 1200" "$(prop MoveMs)"
    check dodge-published-easing InOutCubic "$(prop MoveEasing)"
    settle
    # 2. The space clears: back home, slower (motion studies).
    c=$(centre)
    during 36 home clear_spot Alpha 60
    moved home "$c"; settle
    # 3. No room: it folds into the bead (rules 4.18, 4.22).
    c=$(centre)
    during 16 bead win Alpha "w.setMaximize(true, true);"
    moved bead "$c"; folded bead in
    check bead-published-ms "int32 640" "$(prop MoveMs)"
    settle
    # 4. A click opens it where the bead sits.
    c=$(centre)
    during 20 open-bead "$TT_FAKE" move "$(echo "$c" | cut -d, -f1 | cut -d. -f1)" "$(echo "$c" | cut -d, -f2 | cut -d. -f1)" sleep 100 click left
    moved open-bead "$c"; folded open-bead out; settle
    "$TT_FAKE" move 640 300 sleep 100
    # 5. Left alone, it folds back into the bead (--rebead-ms 1500).
    c=$(centre)
    sample 40 refold
    moved refold "$c"; folded refold in; settle
    # 6. The window unmaximizes: back home from the bead.
    c=$(centre)
    unmax() { win Alpha "w.setMaximize(false, false);"; clear_spot Alpha 60; }
    during 40 bead-home unmax
    moved bead-home "$c"; folded bead-home out; settle
    # 7. Behind a fullscreen app: the whole Timepiece fades away (rule 4.20).
    # On top, as behind needs (TP-21: only while the fullscreen window is on top).
    during 16 behind win Alpha "workspace.activeWindow = w; w.fullScreen = true;"
    faded behind out
    check behind-reached behind "$(prop Presence)"
    settle
    # 8. Unseen, a window takes the spot; the fullscreen app goes: The
    # Timepiece fades in at the dodged spot, never sliding from home.
    win Beta "w.frameGeometry = {x: 400, y: 450, width: 480, height: 340};"
    sleep 0.5
    unfull() { win Alpha "w.fullScreen = false;"; clear_spot Alpha 60; }
    during 20 unbehind unfull
    faded unbehind in
    target=$(prop ClockRect); tc=$(echo "$target" | awk -F, '{ printf "%.1f,%.1f", $1 + $3 / 2, $2 + $4 / 2 }')
    res=$(awk -F'[|,]' -v t="$tc" 'BEGIN { split(t, c, ",") } NF >= 6 && $5 > 0.05 { d = sqrt(($1 - c[1]) ^ 2 + ($2 - c[2]) ^ 2); if (d > m) m = d } END { printf "%s max-off=%.1f", (m <= 2) ? "ok" : "bad", m }' "$h/frames-unbehind")
    info "unbehind: seen only at $target: $res"
    checkmatch unbehind-no-slide-from-the-old-spot "ok *" "$res"
    check unbehind-dodged bottom-right "$(prop Placement)"
    settle
    clear_spot Beta 700
    waitprop Placement bottom-center 60; settle
    # 9. A maximized window playing media: the sliver (rule 4.19).
    # Playing first, then maximized: straight from shown into the sliver.
    window Gamma --player
    dbus-send --session --print-reply --dest=org.ticktock.TestWindow_Gamma /Window org.ticktock.TestWindow.SetPlaying boolean:true >/dev/null 2>&1
    sleep 0.5
    during 16 sliver win Gamma "w.setMaximize(true, true);"
    folded sliver in
    waitprop Presence sliver 30; settle
    check sliver-reached sliver "$(prop Presence)"
    # It stops playing: the bead (the window is still maximized).
    c=$(centre)
    during 16 unsliver dbus-send --session --print-reply --dest=org.ticktock.TestWindow_Gamma /Window org.ticktock.TestWindow.SetPlaying boolean:false
    moved unsliver "$c"
    info "unsliver: presence $(prop Presence)"
    kill "$monitor" 2>/dev/null
    checkmatch properties-changed-announced "*MoveMs*Presence*" "$(grep -o '"MoveMs"\|"Presence"' "$h/props.log" | sort -u | tr '\n' ' ')"
    ;;
arrival)
    # After unlocking (the maintainer, 2026-12-20): the lock screen's UnlockFrom
    # call, then the lock's end, from a stand-in org.freedesktop.ScreenSaver on
    # this session's own bus (nothing is really locked). Sampled through D-Bus
    # (Arrival) at twice the standard speed: the first frame is where the call
    # says, the last The Timepiece as it belongs; it takes input only there all
    # along. No call, an old one, one that cannot be read, Ember Still, a click
    # and a new lock on the way; with a second output, the lock screen on that.
    window Saver --screensaver
    window Alpha; clear_spot Alpha 60
    TT_MOTION_ARGS="--motion 2" start_app
    waitprop Placement bottom-center
    lock() {
        dbus-send --session --print-reply --dest=org.freedesktop.ScreenSaver /ScreenSaver org.freedesktop.ScreenSaver.SetActive "boolean:$1" >/dev/null 2>&1
    }
    out=$(prop Screen)
    unlockfrom() { # [output [still]]
        call UnlockFrom "string:{\"v\":1,\"screen\":\"${1:-$out}\",\"picture\":{\"x\":640,\"y\":348,\"d\":96,\"file\":\"\"},\"left\":{\"x\":18,\"y\":739,\"w\":118,\"h\":36},\"right\":{\"x\":1114,\"y\":739,\"w\":148,\"h\":36},\"still\":${2:-false}}"
    }
    waitarrival() { # value [tenths]: "" for none, "any" for any
        i=0
        while [ "$i" -lt "${2:-40}" ]; do
            a=$(prop Arrival)
            if [ "$1" = any ]; then [ -n "$a" ] && return 0; else [ "$a" = "$1" ] && return 0; fi
            sleep 0.1; i=$((i + 1))
        done
        return 1
    }
    region=$(prop InputRegion); clock=$(prop ClockRect)
    # No call: nothing, as ever.
    lock true; sleep 0.3; lock false; sleep 0.3
    check no-call-no-arrival "" "$(prop Arrival)"
    # The whole way.
    lock true; sleep 0.3
    unlockfrom
    waitarrival any 20
    start="0.000|592,300,96,96|18,739,118,36|1114,739,148,36"
    check ready-while-locked "$start" "$(prop Arrival)"
    check ready-mapped "boolean true" "$(prop Mapped)"
    sleep 0.5
    check waits-for-the-unlock "$start" "$(prop Arrival)"
    call Snapshot "string:$h/arrival-first.png"
    f="$h/frames-arrival"; : >"$f"
    lock false
    end=$(( $(date +%s%N) + 8000000000 ))
    while [ "$(date +%s%N)" -lt "$end" ]; do
        a=$(prop Arrival); [ -n "$a" ] || break
        printf '%s|%s\n' "$a" "$(prop InputRegion)" >>"$f"
    done
    check arrives "" "$(prop Arrival)"
    # Further on in every frame, the picture nearer the clock, input nowhere else.
    res=$(awk -F'|' -v c="$clock" -v region="$region" '
        BEGIN { split(c, k, ","); cx = k[1] + k[3] / 2; cy = k[2] + k[4] / 2; away = 1e9 }
        NF == 5 { n++; split($2, p, ","); d = sqrt((p[1] + p[3] / 2 - cx) ^ 2 + (p[2] + p[4] / 2 - cy) ^ 2)
                  if (d > away + 1.5 || $1 + 0 < t) back++; away = d; t = $1 + 0; if (!($1 in seen)) { seen[$1] = 1; steps++ }; if ($5 != region) other++ }
        END { printf "%s steps=%d back=%d last=%.3f off=%.1f input-elsewhere=%d frames=%d", (steps >= 8 && !back && t > 0.8 && away <= 2 && !other) ? "ok" : "bad", steps, back, t, away, other, n }' "$f")
    info "arrival: $res"
    checkmatch arrives-in-one-movement "ok *" "$res"
    check clock-where-it-was "$clock" "$(prop ClockRect)"
    check input-where-it-was "$region" "$(prop InputRegion)"
    call Snapshot "string:$h/arrival-last.png"
    # The call is used up.
    lock true; sleep 0.2; lock false; sleep 0.3
    check call-used-once "" "$(prop Arrival)"
    # An old call: forgotten after 3 s, and The Timepiece is there as ever.
    lock true; sleep 0.2
    unlockfrom; sleep 3.5
    check old-call-forgotten "" "$(prop Arrival)"
    lock false; sleep 0.3
    check old-call-no-arrival "" "$(prop Arrival)"
    check old-call-still-there "boolean true" "$(prop Mapped)"
    # One that cannot be read, or is about places that are not here.
    lock true; sleep 0.2
    call UnlockFrom 'string:{"v":1,"screen":'
    lock false; sleep 0.3
    check broken-call-no-arrival "" "$(prop Arrival)"
    lock true; sleep 0.2
    unlockfrom NOWHERE-1
    lock false; sleep 0.3
    check unknown-screen-no-arrival "" "$(prop Arrival)"
    check unknown-screen-still-there "boolean true" "$(prop Mapped)"
    # Ember Still: a fade, nothing moves.
    lock true; sleep 0.2
    unlockfrom "$out" true
    waitarrival any 20
    check still-fades fade "$(prop Arrival)"
    checkmatch still-starts-unseen "*|0.000|*" "$(prop Frame)"
    lock false
    waitarrival "" 40
    checkmatch still-ends-seen "*|1.000|*" "$(prop Frame)"
    # A click where the clock belongs, while the picture is still on its way:
    # it counts, and the arrival is over.
    lock true; sleep 0.2
    unlockfrom; waitarrival any 20
    "$TT_FAKE" move 640 400 sleep 50
    lock false; sleep 0.3
    "$TT_FAKE" move "$(cx "$clock")" "$(cy "$clock")" sleep 30 click left
    waitprop PieOpen "boolean true"
    check click-on-the-way-opens-the-pie home "$(prop OpenPie)"
    check click-ends-it "" "$(prop Arrival)"
    "$TT_FAKE" key 1 sleep 400 move 640 300 sleep 100
    check pie-closed "boolean false" "$(prop PieOpen)"
    # Clicks and keys beside it go to the app: a window under the picture has
    # them while the picture is still over it.
    win Alpha "w.frameGeometry = {x: 440, y: 200, width: 400, height: 300}; workspace.activeWindow = w;"
    lock true; sleep 0.2
    unlockfrom; waitarrival any 20
    lock false
    "$TT_FAKE" move 640 348 click left key 30
    checkmatch app-typed-in-on-the-way "?*" "$(prop Arrival)"
    sleep 0.3
    checkmatch app-has-the-key "*key a*" "$(cat "$h/window-Alpha.log")"
    waitarrival "" 60
    # A new lock on the way: over at once.
    lock true; sleep 0.2
    unlockfrom; waitarrival any 20
    lock false; sleep 0.3
    checkmatch on-its-way "?*" "$(prop Arrival)"
    lock true; sleep 0.2
    check new-lock-ends-it "" "$(prop Arrival)"
    lock false; sleep 0.2
    check new-lock-no-arrival "" "$(prop Arrival)"
    # A bead: the picture goes to it.
    win Alpha "w.setMaximize(true, true);"
    waitprop Presence bead; sleep 1
    lock true; sleep 0.2
    unlockfrom; waitarrival any 20
    lock false; sleep 0.2
    checkmatch arrives-at-the-bead "?*" "$(prop Arrival)"
    waitarrival "" 60
    check bead-after-it bead "$(prop Presence)"
    # Behind a fullscreen app: nothing over it.
    win Alpha "workspace.activeWindow = w; w.fullScreen = true;"
    waitprop Mapped "boolean false"
    lock true; sleep 0.2
    unlockfrom; sleep 0.3
    lock false; sleep 0.2
    check behind-no-arrival "" "$(prop Arrival)"
    check behind-stays-unmapped "boolean false" "$(prop Mapped)"
    clear_spot Alpha 60
    waitprop Presence placed
    # The lock screen's login was on the other output: from there, through a
    # surface of its own that is gone with it.
    if [ "${TICKTOCK_TEST_OUTPUTS:-1}" != 1 ]; then
        other=$(kscreen-doctor -j 2>/dev/null | python3 -c '
import json, sys
print(next((o["name"] for o in json.load(sys.stdin)["outputs"] if o["name"] != sys.argv[1]), ""))' "$out")
        lock true; sleep 0.2
        unlockfrom "$other"; waitarrival any 20
        info "from $other to $out: $(prop Arrival)"
        # Its place there, in this output's coordinates: one output's width on.
        check other-output-starts-there "0.000|1872,300,96,96|1298,739,118,36|2394,739,148,36" "$(prop Arrival)"
        check other-output-mapped "$other" "$(prop ArrivalScreen)"
        lock false
        waitarrival "" 60
        check other-output-arrives "" "$(prop Arrival)"
        check other-output-gone "" "$(prop ArrivalScreen)"
    fi
    ;;
lockoverlay)
    # Over the lock screen (the maintainer, 2026-12-20: "Remove the blink"):
    # from the lock screen's call until the arrival's first frame, the picture
    # and the halves on surfaces allowed over it. Only the greeter's own call
    # while locked, as Ember's lock screen has it; never any input; gone after
    # 400 ms at the latest. The greeter is a stand-in by its name that KWin
    # started (tests/e2e/greeter.cpp); the lock is the stand-in
    # org.freedesktop.ScreenSaver (nothing is really locked). Other calls
    # come from this script, which is no greeter.
    window Saver --screensaver
    window Alpha
    window Beta
    TT_MOTION_ARGS="--motion 1" start_app
    waitprop Placement bottom-center
    lock() {
        dbus-send --session --print-reply --dest=org.freedesktop.ScreenSaver /ScreenSaver org.freedesktop.ScreenSaver.SetActive "boolean:$1" >/dev/null 2>&1
    }
    out=$(prop Screen)
    # Ember's lock screen at 1280x800, scale 1: where it has the picture and the halves.
    ember() { # [picture y [diameter [still]]]
        printf '{"v":1,"screen":"%s","picture":{"x":640,"y":%s,"d":%s,"file":""},"left":{"x":17.8,"y":739.2,"w":118.5,"h":35.6},"right":{"x":1143.7,"y":739.2,"w":118.5,"h":35.6},"still":%s}' \
            "$out" "${1:-340.8}" "${2:-118.5}" "${3:-false}"
    }
    greeter() { # json: from the stand-in greeter, as the lock screen sends it
        dbus-send --session --print-reply --dest=org.ticktock.test.Greeter /Greeter org.ticktock.test.Greeter.Send "string:$1" >/dev/null 2>&1
    }
    gone() { # tenths of a second to wait for no overlay
        i=0
        while [ "$i" -lt "$1" ]; do [ -z "$(prop Overlay)" ] && return 0; sleep 0.1; i=$((i + 1)); done
        return 1
    }
    # Not locked: nothing, even from the greeter.
    greeter "$(ember)"; sleep 0.2
    check unlocked-no-overlay "" "$(prop Overlay)"
    check unlocked-why "refused: the screen is not locked" "$(prop OverlayNote)"
    # Locked, and as the lock screen has it, but from another program.
    lock true; sleep 0.5
    call UnlockFrom "string:$(ember)"
    check other-program-no-overlay "" "$(prop Overlay)"
    check other-program-why "refused: not from the lock screen" "$(prop OverlayNote)"
    # From the greeter, but not where the lock screen has it.
    greeter "$(ember 340.8 300)"; sleep 0.2
    check oversized-no-overlay "" "$(prop Overlay)"
    check oversized-why "refused: the picture is larger than the login's" "$(prop OverlayNote)"
    greeter "$(ember 520)"; sleep 0.2
    check over-the-field-no-overlay "" "$(prop Overlay)"
    check over-the-field-why "refused: the picture is lower than the lock screen has it" "$(prop OverlayNote)"
    greeter "$(ember 340.8 118.5 true)"; sleep 0.2
    check still-no-overlay "" "$(prop Overlay)"
    # Many in a row from another program: none.
    seen=""
    for i in 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18 19 20; do
        call UnlockFrom "string:$(ember)"
        seen="$seen$(prop Overlay)"
    done
    check many-no-overlay "" "$seen"
    # The greeter's own call: drawn over the lock screen, with no input at all.
    # A press and a key where the picture is go to the window under it.
    # Beta has the keyboard; a press on the picture gives it to Alpha under it.
    win Alpha "w.frameGeometry = {x: 440, y: 200, width: 400, height: 300};"
    win Beta "w.frameGeometry = {x: 900, y: 40, width: 300, height: 200}; workspace.activeWindow = w;"
    sleep 0.3
    t0=$(date +%s%N)
    greeter "$(ember)"
    shown=$(prop Overlay)
    "$TT_FAKE" move 640 341 click left key 30
    t1=$(date +%s%N)
    still=$(prop Overlay)
    info "the press and the key $(( (t1 - t0) / 1000000 )) ms after the call, overlay then: '$still'"
    check overlay-shown "$out|none" "$shown"
    check overlay-takes-no-input "$out|none" "$still"
    sleep 0.3
    checkmatch app-under-it-has-the-key "*key a*" "$(cat "$h/window-Alpha.log")"
    # Nothing more comes (still locked): gone after 400 ms.
    gone 20
    t2=$(date +%s%N)
    info "gone $(( (t2 - t0) / 1000000 )) ms after the call: $(prop OverlayNote)"
    checkmatch overlay-limit "ended: its time is up, after 4[01][0-9] ms" "$(prop OverlayNote)"
    # One for each lock.
    greeter "$(ember)"; sleep 0.1
    check once-a-lock "refused: one for each lock" "$(prop OverlayNote)"
    check once-a-lock-no-overlay "" "$(prop Overlay)"
    # A new lock, and the lock ends: handed over to the arrival.
    lock false; sleep 0.3; lock true; sleep 0.5
    greeter "$(ember)"; sleep 0.05
    lock false
    gone 20
    checkmatch handed-over "ended: handed over to the arrival, after * ms" "$(prop OverlayNote)"
    checkmatch arrival-plays "?*" "$(prop Arrival)"
    ;;
textaa)
    # TP-13: the recall badge's count, drawn on the translucent surface, has
    # gray anti-aliasing: no subpixel colour fringes. Measured in a Snapshot
    # by timepiece-test-edges --fringe, which keeps the badge at 8x.
    window Notifications --notifications 7
    start_app
    waitprop RecallCount "int32 7" 20 || true
    for z in 1.0 2.0; do
        call SetZoom "double:$z"
        sleep 0.6
        rb=$(prop RecallRect); clock=$(prop ClockRect)
        # The badge: a circle 12 px across at the clock's scale (44 px) in
        # the recall button's top-right corner (one digit). Measured inside
        # it, on the square inscribed in the circle, so its own rim and the
        # pill behind stay out.
        badge=$(printf '%s %s\n' "$rb" "$clock" | awk '{ split($1, b, ","); split($2, c, ","); s = c[3] / 44; d = 12 * s;
            cx = b[1] + b[3] - d / 2; cy = b[2] + d / 2; h = 0.7 * d / 2;
            printf "%d,%d,%d,%d", cx - h + 0.5, cy - h + 0.5, 2 * h, 2 * h }')
        info "zoom $z: recall=$rb badge=$badge"
        call Snapshot "string:$h/textaa-$z.png"
        "$TT_EDGES" --fringe "$h/textaa-$z.png" "$badge" "badge-z$z" "$h/badge-$z" >>"$r" 2>>"$h/edges.log" \
            || echo "check badge-z$z-measured FAIL timepiece-test-edges exited $?" >>"$r"
    done
    ;;
devices)
    # The removable devices glyph and pie (the maintainer, 2026-12-22), on
    # Solid's fake backend: devices.xml stands in for UDisks, so no real disk
    # is read, mounted or ejected (a fake mount only flips a property).
    mkdir -p "$h/media/TRAVEL" "$h/media/PHOTOS" "$h/media/Backups" "$h/media/Media"
    sed "s|@MEDIA@|$h/media|g" "$TT_E2E/devices.xml" >"$h/devices.xml"
    export SOLID_FAKEHW="$h/devices.xml"
    start_app
    # Qt names the fake backend's D-Bus interfaces after the app
    # (<domain>.<app>.Solid.Backends.Fake.FakeManager): read them.
    iface() { # path class
        dbus-send --session --print-reply=literal --dest=org.ticktock.Timepiece "$1" org.freedesktop.DBus.Introspectable.Introspect 2>/dev/null \
            | grep -o "interface name=\"[^\"]*\.$2\"" | head -1 | sed 's/.*="//; s/"$//'
    }
    manager_iface=$(iface /org/kde/solid/fakehw FakeManager)
    device_iface=$(iface /org/kde/solid/fakehw/stick FakeDevice)
    info "fakehw interfaces: $manager_iface $device_iface"
    fakehw() { # method udi [args]: the fake backend's manager (plug, unplug) or a device (setBroken)
        _m="$1"; _u="/org/kde/solid/fakehw/$2"; shift 2
        if [ "$_m" = setBroken ]; then
            dbus-send --session --print-reply --dest=org.ticktock.Timepiece "$_u" "$device_iface.setBroken" "$@"
        else
            dbus-send --session --print-reply --dest=org.ticktock.Timepiece /org/kde/solid/fakehw "$manager_iface.$_m" "string:$_u"
        fi >/dev/null 2>>"$h/fakehw.log" || info "fakehw $_m $_u failed: $(tail -1 "$h/fakehw.log")"
    }
    glyph() { # opens the devices glyph's pie
        g=$(ask IconRect "string:devices")
        "$TT_FAKE" move "$(cx "$g")" "$(cy "$g")" sleep 150 click left sleep 600
    }
    choose() { # label: clicks that slice of the open pie
        p=$(ask SlicePoint "string:$1")
        "$TT_FAKE" move "$(px "$p")" "$(py "$p")" sleep 150 click left sleep 600
    }
    pull() { # label [picture]: presses that pull slice, pulls it past the notch and lets go (rule 2.14)
        c=$(prop PieShape | awk '{ print $3 }'); p=$(ask SlicePoint "string:$1")
        snap=
        if [ -n "${2:-}" ]; then (sleep 1.0; call Snapshot "string:$h/$2") & snap=$!; fi
        # Aside where the edge is near: the stick's actions are a round pie
        # whose Safely remove faces the bottom edge (outward_room).
        "$TT_FAKE" move "$(px "$p")" "$(py "$p")" sleep 200 down left sleep 150 $(outward_room "$(px "$c")" "$(py "$c")" "$(px "$p")" "$(py "$p")") \
            sleep 900 up left sleep 800
        [ -z "$snap" ] || wait "$snap"
    }
    # Only the USB stick at first: the rest are unplugged, children first.
    for u in phone drive_2 drive_1 drive sdcard_1 sdcard; do fakehw unplug "$u"; done
    sleep 0.5
    checkmatch glyph-with-a-stick "*devices*" "$(prop StatusGlyphs)"
    call Snapshot "string:$h/devices-glyph.png"
    glyph
    check one-device-pie ind:devices "$(prop OpenPie)"
    # The internal disk never shows; one device opens its actions at once.
    # Safely remove is pulled past the rim, at the far end (rules 2.14 and
    # 2.29; the maintainer, 2026-12-22); a click only aims it.
    check one-device-actions "Open|Removable devices settings…|Safely remove" "$(prop Slices)"
    check one-device-hub "Acme USB Stick" "$(prop HubLabel)"
    # The hub's second line, also in a fan (the maintainer, 2026-12-22).
    checkmatch one-device-state "*% full" "$(prop HubDescription)"
    call Snapshot "string:$h/devices-one-pull.png"
    choose "Safely remove"
    check click-does-not-remove "boolean true|0" "$(prop PieOpen)|$(grep -c 'safely remove' "$h/app.log")"
    "$TT_FAKE" key 1 sleep 500
    # Several devices, one with two partitions, and a phone.
    for u in sdcard sdcard_1 drive drive_1 drive_2 phone; do fakehw plug "$u"; done
    sleep 0.5
    glyph
    check several-devices "Acme USB Stick|SD Card|Acme Portable Drive|Acme Phone|Removable devices settings…" "$(prop Slices)"
    # Never opened reads its size, not "Safe to remove".
    checkmatch several-states "*% full|64 GB|2 TB|Connected|" "$(prop SliceDescriptions)"
    check several-hub Devices "$(prop HubLabel)"
    call Snapshot "string:$h/devices-several.png"
    choose "Acme Portable Drive"
    check partitions "Backups|Media|Safely remove" "$(prop Slices)"
    call Snapshot "string:$h/devices-partitions-pull.png"
    choose "Media"
    check partition-actions "Open|Mount" "$(prop Slices)"
    choose "Mount"
    check mount-closes "boolean false" "$(prop PieOpen)"
    # A failed mount: the SD card's volume refuses (setBroken).
    fakehw setBroken sdcard_1 boolean:true
    glyph
    choose "SD Card"
    choose "Mount"
    sleep 0.5
    glyph
    checkmatch mount-error "*|Couldn't open|*" "$(prop SliceDescriptions)"
    p=$(ask SlicePoint "string:SD Card"); "$TT_FAKE" move "$(px "$p")" "$(py "$p")" sleep 300 # aimed: the hub reads it
    check error-in-the-hub "Couldn't open" "$(prop HubDescription)"
    call Snapshot "string:$h/fan-second-line-short.png"
    call Snapshot "string:$h/devices-error.png"
    # Safely remove the stick, pulled: it reads Safe to remove until it is
    # pulled out.
    choose "Acme USB Stick"
    pull "Safely remove" devices-pull.png
    check pull-removes "boolean false|1" "$(prop PieOpen)|$(grep -c 'safely remove' "$h/app.log")"
    sleep 0.5
    glyph
    checkmatch safe-to-remove "Safe to remove|*" "$(prop SliceDescriptions)"
    p=$(ask SlicePoint "string:Acme USB Stick"); "$TT_FAKE" move "$(px "$p")" "$(py "$p")" sleep 300
    call Snapshot "string:$h/devices-safe-pull.png"
    # A pull that fails (the drive's Media refuses: setBroken) ends in the
    # same error and notice as any removal.
    "$TT_FAKE" key 1 sleep 400
    fakehw setBroken drive_2 boolean:true
    glyph
    choose "Acme Portable Drive"
    pull "Safely remove"
    check failed-pull-reported 1 "$(grep -c 'unmount" failed for.*drive_2' "$h/app.log")"
    glyph
    checkmatch failed-pull-on-the-drive "*|Couldn't remove|*" "$(prop SliceDescriptions)"
    "$TT_FAKE" key 1 sleep 400
    "$TT_FAKE" key 1 sleep 400
    # The stick, removed safely, goes without a word; the drive, pulled out
    # with Media still mounted, leaves a notice.
    fakehw unplug stick_1; fakehw unplug stick
    for u in drive_2 drive_1 drive; do fakehw unplug "$u"; done
    sleep 0.5
    check pulled-notice-once 1 "$(grep -c 'pulled out while mounted' "$h/app.log")"
    for u in phone sdcard_1 sdcard; do fakehw unplug "$u"; done
    sleep 0.8
    case "$(prop StatusGlyphs)" in *devices*) say "check glyph-gone FAIL still shown" ;; *) say "check glyph-gone ok" ;; esac
    ;;
batterypie)
    # Missing tools 1, 11 and 12 (the maintainer approved, 2026-12-22): the
    # Battery pie on stand-ins for UPower and PowerDevil (fakepower.py). The
    # app's system bus is this session bus, so the machine's own stay out.
    python3 "$TT_E2E/fakepower.py" "$h/fakepower.log" &
    fakepower=$!
    i=0
    while [ "$i" -lt 50 ] && [ "$(grep -c '^owned' "$h/fakepower.log" 2>/dev/null)" != 5 ]; do sleep 0.1; i=$((i + 1)); done
    check fakes-up 5 "$(grep -c '^owned' "$h/fakepower.log" 2>/dev/null)"
    export DBUS_SYSTEM_BUS_ADDRESS="$DBUS_SESSION_BUS_ADDRESS"
    start_app
    checkmatch battery-glyph "*battery*" "$(prop StatusGlyphs)"
    g=$(ask IconRect "string:battery")
    "$TT_FAKE" move "$(cx "$g")" "$(cy "$g")" sleep 150 click left sleep 800
    check battery-pie ind:battery "$(prop OpenPie)"
    check battery-slices "Power save|Balanced|Performance|Brightness|Keyboard light|Keep awake|Other batteries|Power settings…" "$(prop Slices)"
    checkmatch battery-states "*|Video Player|2 devices|Battery health 87%" "$(prop SliceDescriptions)"
    call Snapshot "string:$h/battery-pie.png"
    p=$(ask SlicePoint "string:Keep awake")
    "$TT_FAKE" move "$(px "$p")" "$(py "$p")" sleep 300
    check keep-awake-hub "Video Player" "$(prop HubDescription)"
    call Snapshot "string:$h/battery-keep-awake.png"
    # Keep awake holds sleep and screen locking (a click flips it, rule 2.26).
    "$TT_FAKE" move "$(px "$p")" "$(py "$p")" sleep 150 click left sleep 800
    check keep-awake-holds 2 "$(grep -c ' Inhibit (' "$h/fakepower.log")"
    p=$(ask SlicePoint "string:Other batteries")
    "$TT_FAKE" move "$(px "$p")" "$(py "$p")" sleep 150 click left sleep 700
    check other-batteries "Mouse|Headset" "$(prop Slices)"
    check other-states "40%|75%" "$(prop SliceDescriptions)"
    call Snapshot "string:$h/battery-others.png"
    "$TT_FAKE" key 1 sleep 400 key 1 sleep 400
    kill "$fakepower" 2>/dev/null
    ;;
keyboardshow)
    # KWin shows the on-screen keyboard for the window with the keyboard focus
    # as it is asked, and drops the request when the focus moves on. On the
    # bus: whom KWin gives the focus and when (its script calls a name nobody
    # has, App_<ms> or Other_<ms>), and Show's forceActivate().
    dbus-monitor --session --profile "interface='org.kde.kwin.VirtualKeyboard',member='forceActivate'" "interface='org.ticktock.test.Focus'" >"$h/focus.log" 2>/dev/null &
    kwin_js 'workspace.windowActivated.connect(w => callDBus("org.ticktock.test", "/", "org.ticktock.test.Focus", (w && w.caption === "Field" ? "App_" : "Other_") + Date.now()));'
    said() { awk -F '\t' '$1 == "mc" { print $8 }' "$h/focus.log"; }
    # What was said after the first $1 lines, in the order it happened, not the
    # order it reached the bus: a thread of its own writes KWin's calls, and
    # when that ran late the request overtook the focus change that had led to
    # it. So a move goes by KWin's own time, the request by the time the monitor
    # read it, never before it was made; both are the wall clock.
    # Date.now() has whole milliseconds, rounded to the nearest: a move can be
    # stamped up to 0.5 ms late, in the same millisecond as the request that
    # followed it or in the next. So a move counts 0.5 ms earlier, and equal
    # milliseconds are in order. A request less than 0.5 ms too early, or read
    # late by the monitor, can pass; the case asks four times. A move to another
    # window fails the check wherever it is sorted.
    in_order() {
        awk -F '\t' -v skip="$1" '$1 == "mc" && ++n > skip {
            what = $8; us = $2 * 1000000
            if (split($8, stamped, "_") == 2) { what = stamped[1]; us = stamped[2] * 1000 - 500 }
            printf "%.0f %s\n", us, what }' "$h/focus.log" | sort -s -n -k 1,1 | cut -d ' ' -f 2 | paste -sd '|'
    }
    window Field
    clear_spot Field 40
    for motion in 1 2; do
        TT_MOTION_ARGS="--motion $motion" start_app
        check "glyph-$motion" "volume|keyboard" "$(prop StatusGlyphs)"
        clock=$(prop ClockRect); x=$(cx "$clock"); y=$(cy "$clock")
        for pointer in away clock; do
            win Field "workspace.activeWindow = w;"
            g=$(ask IconRect "string:keyboard")
            "$TT_FAKE" move "$(cx "$g")" "$(cy "$g")" sleep 300 click left
            waitprop OpenPie ind:keyboard
            sleep 1
            before=$(said | wc -l)
            if [ "$pointer" = away ]; then
                p=$(ask SlicePoint "string:Show keyboard")
                "$TT_FAKE" move "$(px "$p")" "$(py "$p")" sleep 300 click left
            else # chosen with the keys, there and back to the first slice
                "$TT_FAKE" move "$x" "$y" sleep 300 key 106 sleep 100 key 105 sleep 100 key 28
            fi
            i=0
            while [ "$i" -lt 80 ] && ! said | tail -n +$((before + 1)) | grep -q forceActivate; do sleep 0.1; i=$((i + 1)); done
            sleep 1 # for the focus to move once more, if it does
            check "chose-$pointer-$motion" "ind:keyboard:show:timepiece.keyboard-show" "$(prop LastActivated)"
            check "app-has-the-keyboard-$pointer-$motion" "App|forceActivate" "$(in_order "$before")"
            "$TT_FAKE" move 900 300 sleep 500
        done
        "$TT_FAKE" move "$x" "$y" sleep 500
        check "clock-keyboard-again-$motion" "boolean true" "$(prop ClockKeyboard)"
        "$TT_FAKE" move 900 300 sleep 300
        stop_app
    done
    ;;
statuskey)
    # TP-15: Meta+Alt+T, through the KWin script this project installs,
    # opens the status pie; with a pie open it opens nothing over it.
    start_app
    kwin_js "$(cat "$TT_E2E/../../src/host/kwinscript/contents/code/main.js")"
    sleep 0.5
    # evdev: Meta 125, Alt 56, T 20.
    "$TT_FAKE" move 640 300 sleep 200 keydown 125 keydown 56 key 20 keyup 56 keyup 125 sleep 800
    check meta-alt-t-opens-status status "$(prop OpenPie)"
    "$TT_FAKE" key 1 sleep 500
    check esc-closes "boolean false" "$(prop PieOpen)"
    ;;
*)
    echo "check case FAIL unknown case $TT_CASE" >>"$r"
    ;;
esac
echo done >>"$r"
# Everything this session started in the background. Not `kill $(jobs -p)`:
# under dash the command substitution runs in a subshell that has no jobs,
# so it killed nothing. The job list is written from this shell, and any
# other child of this shell goes too.
jobs -p >"$h/jobs.pids"
kill $(cat "$h/jobs.pids") 2>/dev/null
pkill -P $$ 2>/dev/null
exit 0
