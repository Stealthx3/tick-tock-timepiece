// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The Timepiece: the clock button, the core (notification recall, window
// overview) and the status and tray bands, at one of the ten placements, and
// the fans it opens. It fills the surface it is given; where it takes input is
// `inputRegion`, which the host turns into the surface's input region.
//
// The shapes follow the artbook's plates (rules 4.6, 4.7; pp. 87, 92, 103):
// the clock bulging past the pills; a raised core pill with round ends
// holding the recall and overview buttons; dark outer bands with a round
// outer end (the maintainer, 2026-12-12, over the plates' angled end) and the
// clock's ticks, running on under the core to the clock. Colours
// are the active theme's (tick-tock-themes' ThemePalette), and its look draws
// the pies (ActiveTheme.look). Sizes, curves and glyphs are still
// PLACEHOLDERS (docs/status.md, open point 13): the look belongs to
// tick-tock-themes (rule 4.9). The amber of the minute hand is rule 4.1's aim
// hand; its shade is a placeholder.
//
// Timings are the motion studies' guesses doubled (the half-speed look is the
// default, motion brief "Timing"): dodge slide 300 -> 600 ms; return to the
// default spot 640 -> 1280 ms; fold into the bead 160 -> 320 ms; open the bead
// 300 -> 600 ms; fold back 380 -> 760 ms; sliver 200 -> 400 ms; the minute
// hand swinging back 200 -> 400 ms.

import QtQuick
import QtQuick.Shapes
import QtQuick.Effects
import org.ticktock.themes
import org.ticktock.pieengine
import org.ticktock.controls
import org.ticktock.input

Item {
    id: root

    required property TimepieceController controller
    /// The Timepiece's own speed: 1 is the standard look, 0 turns animation
    /// off. The host sets it from [Timepiece] TimepieceSpeed, else Plasma's
    /// global animation speed (kdeglobals [KDE] AnimationDurationFactor, or
    /// the older [Animation] AllEffects until MovedToPlasma). The pies and the controls have speeds of their own
    /// (motionOverride sets all three, for tests).
    property real motionScale: 1
    /// The controls' own speed setting (tick-tock-controls' AnimationSpeed:
    /// [Controls] ControlsSpeed, else the global animation speed),
    /// set by the host; 1 is standard, today's look. It scales the controls
    /// opened in a pie's place, on top of motionScale.
    property real controlsMotionScale: 1
    /// Overrides the pies' and the controls' own speeds when 0 or more (the
    /// host's --motion, for tests); below 0, the default, each follows its
    /// own setting.
    property real motionOverride: -1
    onMotionOverrideChanged: if (motionOverride >= 0) pieView.motionScale = motionOverride

    /// The time shown. The host drives it from Plasma's clock and sets
    /// ownTimer false; standalone (tests, Plasma-free) a minute-aligned timer
    /// of its own keeps it.
    property date now: new Date()
    /// For tests (SetNow): the time the clock shows instead of `now`, which
    /// the host binds to Plasma's clock; null: `now`.
    property var nowOverride: null
    readonly property date shownNow: nowOverride ? nowOverride : now
    /// How the time is written (the maintainer, 2026-12-16: "follow Plasma").
    /// The host gives the region Plasma formats the time for, and the choice
    /// of 12 or 24 hours made in Plasma's digital clock; standalone it is the
    /// process's own locale.
    property alias timeLocale: clockFormat.locale
    property alias hourChoice: clockFormat.choice
    readonly property TimeFormat timeFormat: TimeFormat { id: clockFormat }
    /// The time as text: what the screen reader says.
    readonly property string timeText: timeFormat.text(shownNow.getHours(), shownNow.getMinutes())
    property bool ownTimer: true
    /// Whether the surface can be seen at all (the host: not while it is
    /// unmapped or the screen is off).
    property bool exposed: true
    /// Whether the time is needed to the second: for the detailed face's
    /// second hand, while anyone can see it. Otherwise the minute is enough,
    /// and the clock draws nothing in between.
    readonly property bool secondsSeen: face === "detailed" && exposed && presence !== "behind"
        && !(presence === "sliver" && !controller.revealed)

    /// Status glyphs that can show. Volume, Network, Bluetooth and Battery
    /// show while their hardware exists (the maintainer, 2026-12-13;
    /// statusShows, hardwareGlyphs), unless Plasma's tray hides their
    /// plasmoid or Configure… says otherwise. Otherwise, and for the others,
    /// rule 4.12: only what is off, in use or needs attention, plus what
    /// people chose to always show: Volume while muted, the microphone while
    /// an app captures audio (maintainer decision 32, right after Volume),
    /// Network while offline, VPN while in use, Battery while low.
    /// PLACEHOLDER glyphs (letters).
    property var statusItems: [
        { id: "volume", label: "Volume", glyph: "V" },
        { id: "microphone", label: "Microphone", glyph: "M" },
        // In amber while an app records from a camera or captures the screen,
        // as the microphone (missing tools 9 and 10, the maintainer approved
        // 2026-12-22).
        { id: "camera", label: "Camera", glyph: "C" },
        { id: "screen", label: "Screen sharing", glyph: "S" },
        { id: "network", label: "Network", glyph: "N" },
        { id: "bluetooth", label: "Bluetooth", glyph: "T" },
        { id: "vpn", label: "VPN", glyph: "P" },
        // While more than one layout is set, its code ("us"), as Plasma's
        // keyboard layout applet shows it (missing tools 5, the maintainer
        // approved 2026-12-22).
        { id: "layout", label: "Keyboard layout", glyph: "" },
        // In tablet mode, or while it is up: the way to type on a touch-only
        // machine (missing tools 13, the maintainer approved 2026-12-22).
        { id: "keyboard", label: "On-screen keyboard", glyph: "K" },
        // Only while one's own print jobs wait or print, and while a vault is
        // open (missing tools 17 and 18, the maintainer approved 2026-12-22).
        { id: "printer", label: "Printing", glyph: "R" },
        { id: "vault", label: "Vaults", glyph: "L" },
        // Shows only while a removable device is connected (the maintainer,
        // 2026-12-22; rule 4.12, "in use").
        { id: "devices", label: "Removable devices", glyph: "D" },
        { id: "battery", label: "Battery", glyph: "B" }
    ]
    /// Icons people chose to always show (Always show in the Timepiece pie, rule
    /// 4.15): status glyph ids and tray app ids. PLACEHOLDER default: Volume.
    property var alwaysShown: ["volume"]

    /// The tray (rule 4.14), from the host: an object with `items` (a list of
    /// { id, appId, title, icon, status ("Passive", "Active",
    /// "NeedsAttention"), itemIsMenu }), `menuJson(id)` (the app's own menu as a menu document,
    /// or "" without one), `activate(id, x, y)` (global coordinates) and
    /// `menuEvent(id, menuItemId)`. Optionally `requestMenu(id)` with a
    /// `menuReady(id, json)` signal, the same menu without blocking (open
    /// point 23), used when offered. And, for an app that changes its menu
    /// while its pie is open (rule 2.23), `followMenu(id)` once the pie is open,
    /// `menuSwitched(args, checked)`, `unfollowMenu()` once it is closed, and a
    /// `menuChanged(id, json, slices)` signal. Null: no tray.
    property var tray: null
    readonly property var trayItems: tray ? tray.items : []
    /// What settings keep a tray app by: its own Id (appId), which stays the
    /// same when it restarts; its "service/path" only when it has none.
    function trayKey(t) { return t.appId || t.id }
    /// Per tray app key: "always", "attention" or "never" (Configure… in the
    /// Timepiece pie, rule 4.15). An app with no key takes its visibility
    /// from Plasma's system tray (trayDefaultVisibility).
    property var trayVisibility: ({})
    /// Plasma's system tray settings, as the host reads them live from
    /// plasma-org.kde.plasma.desktop-appletsrc: { showAll, shown: [Ids],
    /// hidden: [Ids], sources }, or empty when Plasma has none (no system tray).
    property var plasmaTray: ({})
    /// A tray item's StatusNotifierItem Category, by its key ("" when it is
    /// not running or has none).
    function trayCategory(key) {
        const t = trayItems.find(x => trayKey(x) === key)
        return t ? (t.category || "") : ""
    }
    /// What a tray item with no Tick-Tock setting takes, and from where (the
    /// maintainer, 2026-12-12 and 2026-12-13; controller.trayDefault): Plasma's
    /// system tray first, by its Id (shown: "always"; hidden: "attention");
    /// otherwise an app shows "always", a system item keeps Plasma's own
    /// rule ("active"), or without Plasma's tray "attention".
    function trayDefault(key) {
        return controller.trayDefault(plasmaTray, key, trayCategory(key))
    }
    function trayDefaultVisibility(key) {
        return trayDefault(key).visibility
    }

    // ---- Status glyphs backed by hardware (the maintainer, 2026-12-13) ----
    // "System tray apps like bluetooth, wifi, etc, should show in the band
    // when hardware is present, by default, unless otherwise configured."
    /// The glyphs shown while their hardware exists, with the Plasma
    /// plasmoid each stands for in Plasma's tray settings.
    readonly property var hardwareGlyphs: ({ volume: "org.kde.plasma.volume", network: "org.kde.plasma.networkmanagement",
                                             bluetooth: "org.kde.plasma.bluetooth", battery: "org.kde.plasma.battery" })
    /// Whether a glyph's hardware exists now: an audio output, any network
    /// device (wired or Wi-Fi), a Bluetooth adapter, a battery. Follows the
    /// host's sources live.
    function statusHardware(id) {
        if (id === "volume") return !!audio && !!audio.available && !!audio.outputs && audio.outputs.length > 0
        if (id === "network") return !!network && !!network.available && (!!network.hasWifi || !!network.hasWired)
        if (id === "bluetooth") return !!bluetooth && !!bluetooth.available
        if (id === "battery") return !!power && power.percentage >= 0
        return false
    }
    /// What a status glyph with no Tick-Tock setting takes, and from where:
    /// Plasma's tray hiding its plasmoid ("plasma-hidden": today's rule,
    /// shown while off, low or in use); else, for a hardware glyph, shown
    /// while the hardware exists ("hardware"), hidden without it
    /// ("no-hardware"); for the others today's rule ("default").
    function statusDefault(id) {
        const plasmoid = hardwareGlyphs[id]
        if (plasmoid === undefined) return { visibility: "attention", source: "default" }
        const p = plasmaTray || {}
        if (!p.showAll && (p.hidden || []).indexOf(plasmoid) >= 0) return { visibility: "attention", source: "plasma-hidden" }
        return statusHardware(id) ? { visibility: "always", source: "hardware" } : { visibility: "attention", source: "no-hardware" }
    }
    /// A status glyph's own setting from Configure… ("always", "attention",
    /// "never"), kept by the key "status:<id>"; undefined without one.
    function statusOwn(id) { return trayVisibility["status:" + id] }
    /// Whether a status glyph shows: its own setting, else its default;
    /// Always show in the Timepiece pie brings it in too, except Never.
    function statusShows(id) {
        const own = statusOwn(id)
        if (own === "never") return false
        if (alwaysShown.indexOf(id) >= 0) return true
        return (own || statusDefault(id).visibility) === "always" || statusOff(id)
    }
    /// Per tray app key: true when it peeks over full-screen apps (rule 4.15,
    /// "in full screen"; the exception to rule 4.20). Kept, not acted on yet
    /// (open point).
    property var trayFullScreen: ({})
    /// Per tray app key (maintainer decision 40, "On a schedule"): when its
    /// visibility applies, in the stored form of tray.h's parseTraySchedule,
    /// such as "Mon,Tue,Wed,Thu,Fri 09:00-17:00; Sat 10:00-12:00". Outside
    /// the ranges the default (When it needs attention) applies. No key: no
    /// schedule.
    property var traySchedule: ({})
    /// Per tray app key (maintainer decision 40, "Per screen"): the screens
    /// (connector names, such as "DP-1") on which its icon may show or peek.
    /// No key: every screen. An empty list: none.
    property var trayScreens: ({})
    /// The screen The Timepiece is on (open point 15: the primary one), by
    /// connector name.
    property string screenName: Screen.name
    /// The visibility in effect for a tray app now (its schedule applied).
    function trayVisibilityNow(key) {
        const v = trayVisibility[key] || trayDefaultVisibility(key)
        const s = traySchedule[key]
        return s ? controller.effectiveTrayVisibility(v, s, now) : v
    }
    /// Whether a tray app may show or peek on The Timepiece's screen.
    function trayOnThisScreen(key) {
        const list = trayScreens[key]
        return list === undefined || list.indexOf(screenName) >= 0
    }
    /// Configure… was chosen in the Timepiece pie: the host opens System
    /// Settings at the Tray apps page (rule 4.15).
    signal configureRequested()
    /// The tray apps System Settings' Tray apps page lists (the host's
    /// TrayApps over D-Bus): { key, label, icon, running, status } for the
    /// status glyphs backed by hardware ("status:<id>", the maintainer,
    /// 2026-12-13) first, then every tray app running now, then those with
    /// settings kept from before, by their stable key (trayKey).
    /// Each also says what an app with no setting of its own shows as:
    /// defaultVisibility (always, attention, never) and defaultSource (why:
    /// plasma-shown, plasma-hidden, app-shown, plasma-rule, default for a tray
    /// app, from trayDefault; hardware, no-hardware, plasma-hidden, default
    /// for a status glyph, from statusDefault).
    readonly property var trayAppList: {
        const out = []
        const entry = (key, label, icon, running, status) => {
            const d = status ? statusDefault(key.slice(7)) : trayDefault(key)
            return { key: key, label: label, icon: icon, running: running, status: status,
                     defaultVisibility: d.visibility, defaultSource: d.source }
        }
        const seen = {}
        for (const s of statusItems) {
            if (hardwareGlyphs[s.id] === undefined) continue
            const key = "status:" + s.id
            seen[key] = true
            out.push(entry(key, s.label, bandIcon({ kind: "status", id: s.id }) || "", true, true))
        }
        for (const t of trayItems) {
            const key = trayKey(t)
            if (seen[key]) continue
            seen[key] = true
            out.push(entry(key, t.title || key, pieIcon(t), true, false))
        }
        const kept = Object.keys(trayVisibility).concat(Object.keys(trayFullScreen),
                     Object.keys(trayScreens), Object.keys(traySchedule)).sort()
        for (const key of kept) {
            if (seen[key] || key.startsWith("status:")) continue
            seen[key] = true
            out.push(entry(key, key, "", false, false))
        }
        return out
    }
    /// Hotspot details (missing tools 7): the host shows them in a window.
    signal hotspotDetailsRequested()
    /// "Notification settings…": the host opens System Settings there.
    signal notificationSettingsRequested()
    /// An indicator pie asks for a System Settings page (a KCM's name).
    signal settingsRequested(string page)

    /// The status pie's live values (rule 4.13), from the host: bindings with
    /// tick-tock-controls' interface (docs/bindings.md there), read by
    /// bindingId: "output-volume" (its switch "output-mute") and
    /// "screen-brightness" for the dial, "do-not-disturb" and "night-light-on"
    /// for the flip slices, and "night-light" (tick-tock-controls' NightLight
    /// pair) for Night light's pad. A missing one leaves its slice a
    /// placeholder (a missing pad: the hold does nothing).
    property var bindings: []
    function bindingFor(id) {
        for (let i = 0; i < bindings.length; ++i) {
            if (bindings[i].bindingId === id) return bindings[i]
        }
        return null
    }
    /// What Battery opens (rule 4.13: power profiles, never power actions),
    /// from the host: an object with `profiles` (names such as "power-saver",
    /// "balanced", "performance"), `activeProfile`, `percentage` (-1 with no
    /// battery), `charging` and `setProfile(name)`. Null: Battery is a
    /// placeholder.
    property var power: null
    /// NetworkManager, from the host: `available`, `wifiEnabled`, `wifiName`,
    /// `wifiStrength` (0 to 100, -1 unknown), `offline`, `vpn`, `vpnName`.
    /// Null: Wi-Fi shows "…".
    property var network: null
    /// BlueZ, from the host: `available`, `powered`, `connected` (device
    /// names). Null: Bluetooth shows "…".
    property var bluetooth: null
    /// The microphone, from the host (microphonestatus.h, PipeWire):
    /// `available`, `inUse` (an app captures audio) and `apps` (their names).
    /// Null: its glyph never shows.
    property var microphone: null
    /// The camera in use and the screen shared, from the host
    /// (capturestatus.h, PipeWire): `available`, `cameraApps`, `screenApps`.
    /// Null: their glyphs never show.
    property var capture: null
    function captureApps(id) {
        if (!capture || !capture.available) return []
        return (id === "camera" ? capture.cameraApps : capture.screenApps) || []
    }
    /// The keyboard layouts, from the host (keyboardlayouts.h, KWin's
    /// org.kde.keyboard): `available`, `layouts` ({ code, name }), `current`,
    /// `setLayout(index)`, `next()`. Null: its glyph never shows.
    property var keyboardLayouts: null
    readonly property var layoutList: keyboardLayouts && keyboardLayouts.available && keyboardLayouts.layouts ? keyboardLayouts.layouts : []
    readonly property int layoutCurrent: keyboardLayouts ? keyboardLayouts.current : -1
    readonly property string layoutCode: layoutCurrent >= 0 && layoutCurrent < layoutList.length ? layoutList[layoutCurrent].code : ""
    /// The on-screen keyboard, from the host (onscreenkeyboard.h, KWin's
    /// /VirtualKeyboard): `available`, `visible`, `mode` (0 never, 1 touch,
    /// 2 any input), `tabletMode`, `show()`, `hide()`, `setMode(mode)`.
    /// Null: its glyph never shows.
    property var onScreenKeyboard: null
    /// The screens' layout, from the host (displaylayout.h, libkscreen):
    /// `available`, `screens`, `mode` ("extend", "mirror", "only-this",
    /// "only-other"), `canRotate`, `rotationLocked`, `setMode(mode)`,
    /// `setRotationLocked(on)`. Null: holding Brightness opens nothing.
    property var display: null
    /// Holding Brightness opens the Display list (missing tools 14, the
    /// maintainer approved 2026-12-22) while there is something to choose:
    /// two screens or more, or a built-in screen that turns by itself.
    readonly property bool displayList: !!display && display.available && (display.screens > 1 || display.canRotate)
    /// One's own print jobs, from the host (printjobs.h, libcups):
    /// `available`, `jobs` ({ id, title, printer, state }), `cancel(id,
    /// printer)`. Null: its glyph never shows.
    property var printJobs: null
    readonly property var printJobList: printJobs && printJobs.available && printJobs.jobs ? printJobs.jobs : []
    /// Plasma Vaults, from the host (vaults.h): `available`, `vaults`
    /// ({ device, name, open, busy, error }), `openCount`, `open(device)`,
    /// `lock(device)`, `lockAll()`, `showInFileManager(device)`. Null: its
    /// glyph never shows.
    property var vaults: null
    readonly property var vaultList: vaults && vaults.available && vaults.vaults ? vaults.vaults : []
    readonly property int vaultsOpen: vaultList.filter(v => v.open).length
    /// Removable devices, from the host (removabledevices.h, Solid, as
    /// Plasma's Disks & Devices): `devices` (a list of { id, label, kind,
    /// icon, ejectable, busy, error, usedPercent, fullness, volumes: [{ id,
    /// label, mounted, busy, error, fullness, size, locked, canMount }] }),
    /// `open(id)`, `mount(id)`, `unmount(id)`, `safelyRemove(id)` and
    /// `refresh()`. Null: its glyph never shows.
    property var devices: null
    readonly property var deviceList: devices && devices.devices ? devices.devices : []
    /// The audio devices, from the host (audiodevices.h): `available`,
    /// `outputs` ({name, label, current, headphones}), `setOutput(name)`;
    /// `hasOutput` and `outputMuted` feed the "output-mute" flip. Null: the Volume
    /// pie lists no outputs.
    property var audio: null
    /// tick-tock-home, from the host (homelink.h; integration decision 42):
    /// `menuAvailable`, `menu()` (its home menu document) and
    /// `activate(path)`; `available` and `summon(x, y, anchor)` (the fan's apex
    /// in this item's coordinates, and the direction it opens), with a
    /// `summonFailed()` signal. The clock's home pie is, in this order: home's
    /// menu drawn here (so a stroke works) and run there; home's own pie
    /// (summon); the placeholder home menu here.
    property var home: null
    /// The home pie was last opened by tick-tock-home (for tests and the host).
    property bool homeExternal: false
    /// Where the open home pie's menu came from: "tick-tock-home" (drawn here,
    /// run there) or "placeholder".
    property string homeSource: "placeholder"
    Connections {
        target: root.home || null
        ignoreUnknownSignals: true
        function onSummonFailed() {
            root.homeExternal = false
            root.openFan("home", false, undefined, true)
        }
    }

    /// The clock face (rule 4.3): minimal, classic, detailed, digital or
    /// wide-digital. PLACEHOLDER default: classic, the one the plates draw.
    property string face: "classic"

    /// The home pie, as a menu document. PLACEHOLDER: the home pie belongs to
    /// tick-tock-home-search; these are the shell settings list's default
    /// slices, in their order, with no actions of their own.
    property string homeMenu: JSON.stringify({
        format: "org.ticktock.menu", version: 1,
        menu: { id: "home", label: "Home", items: [
            { id: "apps", label: "Apps", action: { type: "home.slice", args: { slice: "apps" } } },
            { id: "windows", label: "Windows", action: { type: "home.slice", args: { slice: "windows" } } },
            { id: "context", label: "Context", action: { type: "home.slice", args: { slice: "context" } } },
            { id: "table", label: "Table", action: { type: "home.slice", args: { slice: "table" } } },
            { id: "power", label: "Power actions", action: { type: "home.slice", args: { slice: "power" } } },
            { id: "settings", label: "Settings", action: { type: "home.slice", args: { slice: "settings" } } },
            { id: "music", label: "Music", action: { type: "home.slice", args: { slice: "music" } } },
            { id: "favorites", label: "Favorites", action: { type: "home.slice", args: { slice: "favorites" } } }
        ] }
    })

    /// The status pie (rule 4.13): eight statuses, left to right as drawn
    /// along the bottom edge, Volume and Do not disturb in the two top slots.
    /// Volume and Brightness open tick-tock-controls' dial in the pie's place;
    /// Wi-Fi, Bluetooth, Do not disturb and Night light are flip slices;
    /// holding Wi-Fi or Bluetooth opens its list, holding Night light its hub
    /// pad (rule 4.13, artbook 5.12); Battery opens the power profiles; Tray
    /// apps lists every tray app. Live values are read when the pie opens
    /// (open point 24).
    readonly property var statusSlices: [
        { id: "wifi", label: "Wi-Fi", flip: "wifi", list: true },
        { id: "bluetooth", label: "Bluetooth", flip: "bluetooth", list: true },
        { id: "brightness", label: "Brightness", dial: "screen-brightness" },
        { id: "volume", label: "Volume", dial: "output-volume" },
        { id: "dnd", label: "Do not disturb", flip: "do-not-disturb" },
        { id: "nightlight", label: "Night light", flip: "night-light-on", pad: "night-light" },
        { id: "battery", label: "Battery" },
        { id: "trayapps", label: "Tray apps" }
    ]
    /// Scrolling over the volume glyph (the maintainer, 2026-12-13, as
    /// Plasma's volume applet does): one step per wheel notch, of
    /// `volumeStep` percent (Plasma's VolumeStep, from the host; default 5)
    /// in whole steps of the binding's grid,
    /// up to 100 %, or 150 % with Plasma's "raise maximum volume"
    /// (`volumeRaiseMaximum`). A touchpad's small deltas add up to a notch
    /// (120) before a step, so it does not jump.
    property int volumeStep: 5
    property bool volumeRaiseMaximum: false
    /// The binding a glyph's scroll turns: Volume the output, the microphone
    /// the input (tick-tock-controls' InputVolume, from controls#81; absent
    /// with an older tick-tock-controls, when the microphone does not scroll).
    function levelBindingOf(glyph) {
        return glyph === "volume" ? bindingFor("output-volume") : glyph === "microphone" ? bindingFor("input-volume") : null
    }
    property var levelWheel: ({})
    function scrollLevel(glyph, angleDeltaX, angleDeltaY, inverted) {
        const b = levelBindingOf(glyph)
        if (!b || !b.available) return false
        let acc = (levelWheel[glyph] || 0) + (inverted ? -1 : 1) * (angleDeltaY !== 0 ? angleDeltaY : -angleDeltaX)
        const notches = acc > 0 ? Math.floor(acc / 120) : Math.ceil(acc / 120)
        acc -= notches * 120
        const w = Object.assign({}, levelWheel)
        w[glyph] = acc
        levelWheel = w
        if (notches === 0) return true
        // Plasma's step exactly where the binding takes requests off its own
        // grid (requestExact, controls#81); with an older binding, which keeps
        // values on its 2 % grid (rule 2.10), the nearest whole grid steps
        // (5 % is 6 %): an even walk, not 50, 56, 60, 66.
        const exact = typeof b.requestExact === "function"
        const grid = b.step > 0 ? b.step : 0.01
        const step = exact ? volumeStep / 100 : Math.max(grid, Math.round(volumeStep / 100 / grid) * grid)
        const top = volumeRaiseMaximum ? 1.5 : 1
        const v = b.value
        // Up stops at the top (or where a volume raised elsewhere already is);
        // down at zero.
        const target = notches > 0 ? Math.min(v + notches * step, Math.max(top, v)) : Math.max(v + notches * step, 0)
        if (Math.abs(target - v) > 1e-9) {
            if (exact) b.requestExact(target)
            else b.request(target)
            volumeFeedback.play("detent")
        }
        volumePeekGlyph = glyph
        volumePeekAt = Date.now()
        volumePeekShown = true
        volumePeekTimer.restart()
        return true
    }
    function scrollVolume(angleDeltaX, angleDeltaY, inverted) { return scrollLevel("volume", angleDeltaX, angleDeltaY, inverted) }
    /// A middle click on the volume or microphone glyph mutes or unmutes, as
    /// Plasma's do.
    function toggleMute(glyph) {
        const b = levelBindingOf(glyph || "volume")
        if (b && b.available && b.hasToggle) {
            b.requestSwitch(!b.toggled)
            return
        }
        // The microphone with an older tick-tock-controls: the host's input mute.
        const m = glyph === "microphone" ? bindingFor("input-mute") : null
        if (m && m.available) m.requestSwitch(!m.on)
    }
    /// Which glyph's level the peek shows.
    property string volumePeekGlyph: "volume"
    /// The volume's value, shown over its glyph a moment after a scroll.
    property bool volumePeekShown: false
    property real volumePeekAt: 0
    Timer { id: volumePeekTimer; interval: 1200; onTriggered: root.volumePeekShown = false } // PLACEHOLDER duration
    FeedbackSounds { id: volumeFeedback; theme: ActiveTheme.theme }
    /// The value peek: a small plate with the volume over its glyph, on the
    /// side away from the edge. PLACEHOLDER look (the status pie's hub plate
    /// colours).
    Rectangle {
        id: volumePeek
        objectName: "volumePeek"
        readonly property rect at: root.iconRect(root.volumePeekGlyph)
        readonly property var b: root.levelBindingOf(root.volumePeekGlyph)
        visible: root.volumePeekShown && at.width > 0 && !!b
        z: 10
        antialiasing: true
        radius: height / 2
        color: themePalette.window
        border.color: root.withAlpha(themePalette.text, 0.14)
        border.width: root.devicePixel
        width: peekText.implicitWidth + 16 * root.drawScale
        height: peekText.implicitHeight + 8 * root.drawScale
        x: root.vertical ? (root.controller.edge === "left" ? at.x + at.width + 6 * root.drawScale : at.x - width - 6 * root.drawScale)
                         : at.x + at.width / 2 - width / 2
        y: root.vertical ? at.y + at.height / 2 - height / 2
                         : (root.controller.edge === "top" ? at.y + at.height + 6 * root.drawScale : at.y - height - 6 * root.drawScale)
        Text {
            id: peekText
            objectName: "volumePeekText"
            renderType: Text.QtRendering // distance-field, gray in the host: no colour fringes (TP-13)
            anchors.centerIn: parent
            text: volumePeek.b ? (volumePeek.b.hasToggle && volumePeek.b.toggled ? (volumePeek.b.toggleLabel || "Muted") : root.percentOf(volumePeek.b)) : ""
            color: themePalette.text
            font.pixelSize: Math.round(12 * root.drawScale)
        }
    }
    function percentOf(b) {
        const span = b.maximum - b.minimum
        return Math.round(span > 0 ? (b.value - b.minimum) / span * 100 : 0) + "%"
    }
    /// A glyph per power profile, each its own (LW-38). tt-balanced and
    /// tt-performance are Ember's placeholders until the artbook draws them.
    function profileIcon(name) {
        return name === "power-saver" ? "tt-saver" : name === "performance" ? "tt-performance" : "tt-balanced"
    }
    /// PLACEHOLDER names for power-profiles-daemon's profiles (English).
    function profileLabel(name) {
        return name === "power-saver" ? "Power save" : name === "balanced" ? "Balanced"
             : name === "performance" ? "Performance" : name
    }
    /// Live values of Wi-Fi, Bluetooth and Tray apps: the wording of rule 4.13
    /// (artbook 5.12; final). "…" while a source is missing.
    function liveValue(id) {
        if (id === "wifi") {
            if (!network || !network.available) return "…"
            return !network.wifiEnabled ? "Off" : network.wifiName || "Not connected"
        }
        if (id === "bluetooth") {
            if (!bluetooth || !bluetooth.available) return "…"
            const n = bluetooth.connected.length
            return !bluetooth.powered ? "Off" : n === 1 ? bluetooth.connected[0] : n > 1 ? n + " connected" : "On"
        }
        if (id === "trayapps") {
            const n = trayItems.length
            return n === 0 ? "None" : n === 1 ? "1 app" : n + " apps"
        }
        return "…"
    }
    /// Each status slice's icon (rule 1.13: icon first; the status pie's
    /// 22.5° slices have no room for a label, which stays as the slice's name
    /// for the aimed text). PLACEHOLDER: Breeze icon names, as the plates draw
    /// no glyphs for the status pie; some follow the state (muted, off).
    /// The artbook's icon for a status glyph in the band, or "" (no glyph in
    /// the theme's set).
    /// A tray app's icon in a pie, which draws icon theme names only: a
    /// picture the app sends ("tray-pixmap/<n>") has none, so the name the
    /// theme has for the app instead (LW-36), else none (its label shows).
    function pieIcon(t) {
        if (t.themeIcon) return t.themeIcon
        const icon = t.icon || ""
        return icon.startsWith("tray-pixmap/") || icon.startsWith("/") ? "" : icon
    }
    /// Whether a tray icon is a picture the app sends or ships, not a name.
    function ownPicture(icon) { return !icon || icon.startsWith("tray-pixmap/") || icon.startsWith("/") }
    /// The pictures of a level (tick-tock-themes' docs/icons.md, "Levels"):
    /// a reading between two takes the nearer one, as its icon names do.
    /// An unknown strength draws the full one.
    function wifiGlyph(strength) {
        return strength === undefined || strength < 0 || strength >= 70 ? "tt-wifi" : strength >= 30 ? "tt-wifi-2" : strength >= 10 ? "tt-wifi-1" : "tt-wifi-0"
    }
    /// Plasma's steps: up to a quarter is low, up to three quarters medium;
    /// nothing at all is the muted speaker.
    function volumeGlyph(b) {
        if (!b || !b.available) return "tt-volume"
        if (b.hasToggle && b.toggled) return "tt-mute"
        return b.value <= 0 ? "tt-mute" : b.value <= 0.25 ? "tt-volume-low" : b.value <= 0.75 ? "tt-volume" : "tt-volume-high"
    }
    function batteryGlyph(p) {
        if (!p) return "tt-battery"
        if (p.charging) return "tt-charging"
        if (p.low) return "tt-batlow"
        const n = p.percentage
        return n === undefined || n < 0 ? "tt-battery" : n <= 5 ? "tt-battery-empty" : n < 38 ? "tt-battery-25" : n < 63 ? "tt-battery-50" : n < 88 ? "tt-battery" : "tt-battery-full"
    }
    function bandIcon(i) {
        if (i.kind !== "status") return ""
        if (i.id === "volume") return volumeGlyph(bindingFor("output-volume"))
        if (i.id === "network" && airplaneOn) return "network-flightmode-on" // missing tools 6
        if (i.id === "network") {
            if (!network || !network.available || network.offline) return "tt-offline"
            // On a wired connection with no Wi-Fi one: Ember's placeholder
            // glyph, until the artbook draws it.
            return network.wired && !network.wifiName ? "tt-wired" : wifiGlyph(network.wifiName ? network.wifiStrength : -1)
        }
        if (i.id === "battery") return batteryGlyph(power)
        if (i.id === "bluetooth") return bluetoothIcon()
        // The newest device's kind (USB stick, SD card, disc, phone…).
        if (i.id === "devices") return deviceList.length ? deviceList[deviceList.length - 1].icon : ""
        return ({ microphone: "tt-mic", vpn: "tt-vpn", camera: "tt-camera", screen: "tt-cast", keyboard: "tt-keyboard", printer: "printer", vault: "plasmavault" })[i.id] || ""
    }
    function bluetoothIcon() {
        if (bluetooth && bluetooth.available && !bluetooth.powered) return "tt-bluetooth-off"
        return bluetooth && bluetooth.available && bluetooth.connected.length > 0 ? "tt-bluetooth-connected" : "tt-bluetooth"
    }
    function statusIcon(id, slice) {
        const off = slice.control && slice.control.type === "flip" && !slice.checked
        // The icon set's glyphs (artbook edition 5.17, p. 19, "Status and
        // tray"): Wi-Fi switched off is the band's own offline glyph, and Night
        // light has one glyph, dimmed with its switch.
        if (id === "wifi") return off ? "tt-offline" : wifiGlyph(network && network.wifiName ? network.wifiStrength : -1)
        if (id === "bluetooth") return off ? "tt-bluetooth-off" : bluetoothIcon()
        if (id === "brightness") return "tt-sun"
        if (id === "volume") return volumeGlyph(bindingFor("output-volume"))
        if (id === "dnd") return "tt-dnd"
        if (id === "nightlight") return "tt-nightlight"
        if (id === "battery") return batteryGlyph(power)
        if (id === "trayapps") return "tt-tray"
        return ""
    }
    function statusSlice(s) {
        const slice = statusSliceBase(s)
        slice.icon = statusIcon(s.id, slice)
        // An unknown value draws as "…" but is not read aloud ("ellipsis"):
        // tick-tock-pie-engine#43's accessibleDescription.
        if (slice.description === unknownValue) slice.accessibleDescription = ""
        return slice
    }
    /// What a live value shows while its source is missing or not yet read.
    readonly property string unknownValue: "…"
    function statusSliceBase(s) {
        // Without its source, a slice only reports that it was chosen.
        const placeholder = { id: s.id, label: s.label, description: liveValue(s.id),
                              action: { type: "status.open", args: { status: s.id } } }
        if (s.dial) {
            const b = bindingFor(s.dial)
            if (!b) return placeholder
            return { id: s.id, label: s.label, control: { type: "dial", binding: s.dial },
                     description: !b.available ? "…" : b.hasToggle && b.toggled ? (b.toggleLabel || "Off") : percentOf(b) }
        }
        if (s.flip) {
            const b = bindingFor(s.flip)
            if (!b) return placeholder
            const flip = { id: s.id, label: s.label, control: { type: "flip", binding: s.flip },
                           checked: b.available && b.value >= b.maximum, enabled: b.available,
                           action: { type: "status.flip", args: { status: s.id } } }
            // Wi-Fi and Bluetooth: choosing flips; holding opens the list of
            // networks or devices (maintainer decision 31, listHold).
            if (s.list) flip.description = liveValue(s.id)
            return flip
        }
        if (s.id === "trayapps" && trayItems.length > 0) {
            // Every tray app, hidden ones included (maintainer decision 31);
            // choosing one activates it, as a click on its icon does.
            return { id: s.id, label: s.label, description: liveValue(s.id),
                     items: trayItems.map((t, i) => ({ id: "tray-" + i, label: t.title || t.id,
                         kind: "app", // the hub previews its icon (rule 1.3)
                         icon: root.pieIcon(t), description: t.status === "NeedsAttention" ? "Needs attention" : "",
                         action: { type: "tray.activate", args: { item: t.id } } })) }
        }
        if (s.id === "battery" && power && power.profiles.length > 0) {
            const charge = power.percentage >= 0 ? power.percentage + "%" + (power.charging ? " charging" : "") : ""
            return { id: s.id, label: s.label, description: charge || profileLabel(power.activeProfile),
                     // The current profile is the radio group's checked choice
                     // (tick-tock-pie-engine#93; LW-38).
                     items: power.profiles.map(p => ({ id: p, label: profileLabel(p), icon: profileIcon(p),
                         checked: p === power.activeProfile,
                         action: { type: "timepiece.power-profile", args: { profile: p } } })) }
        }
        if (s.id === "battery" && power && power.percentage >= 0) {
            placeholder.description = power.percentage + "%"
        }
        return placeholder
    }
    /// Open point 24: while the status pie is open, each slice's description
    /// ("56%", the network's name) follows its source, through the engine's
    /// setDescription (tick-tock-pie-engine#18). The same code builds the
    /// menu, so an open slice reads as a freshly opened one would.
    readonly property var liveStatusDescriptions: openPie === "status" && pie.open
        ? statusSlices.map(s => [s.id, statusSliceBase(s).description || ""]) : []
    // Sent after the binding settles: setDescription changes the pie, which
    // the binding reads (pie.open), and sending it from inside the change
    // made a binding loop.
    onLiveStatusDescriptionsChanged: Qt.callLater(sendLiveStatusDescriptions)
    function sendLiveStatusDescriptions() {
        if (typeof pie.setDescription !== "function") return // an engine from before #18
        // From tick-tock-pie-engine#43 an unknown value is sent with an empty
        // accessible description, so screen readers say nothing for it.
        const spoken = "hubAccessibleDescription" in pie
        for (const [id, text] of liveStatusDescriptions) {
            if (spoken && text === unknownValue) pie.setDescription([id], text, "")
            else pie.setDescription([id], text)
        }
    }
    /// The list a hold on Wi-Fi or Bluetooth opens in the status pie's place
    /// (maintainer decision 31): networks in range, or paired devices.
    /// Choosing one connects to it (a connected device: disconnects).
    /// Wording of rule 4.13 and plate p. 95 (artbook 5.12; final).
    function listMenuJson(which) {
        let items = []
        let label = ""
        if (which === "wifi" && network && network.scanning) {
            // Maintainer decision 46 (2026-12-01): while the scan is on its
            // way, an empty list with a spinner; never the older list. A busy
            // item (tick-tock-pie-engine#32): a spinner, dimmed, never aimed
            // or chosen. An older engine shows it as a dimmed slice. The
            // label "Searching…" is PLACEHOLDER wording.
            return JSON.stringify({ format: "org.ticktock.menu", version: 2, menu: { id: which, label: "Wi-Fi",
                items: [{ id: "searching", label: "Searching…", busy: true, enabled: false,
                          action: { type: "status.none", args: {} } }] } })
        } else if (which === "wifi" && network) {
            label = "Wi-Fi"
            items = network.networks.map((n, i) => ({ id: "n" + i, label: n.ssid,
                description: n.active ? "Connected" : n.strength + "%" + (n.secured && !n.known ? " · password" : ""),
                action: { type: "wifi.connect", args: { ssid: n.ssid } } }))
        } else if (which === "display" && display) {
            // Extend, Mirror and one screen as Plasma's Meta+P, the one in
            // use checked (a radio group); rotation lock on a convertible.
            // PLACEHOLDER wording.
            label = "Display"
            if (display.screens > 1)
                items = [["extend", "Extend", "tt-extend"], ["mirror", "Mirror", "tt-mirror"], ["only-this", "This screen only", "tt-onlythis"],
                         ["only-other", "Other screen only", "tt-otherscreen"]].map(([m, l, icon]) => ({ id: m, label: l, icon: icon,
                    checked: display.mode === m, action: { type: "timepiece.display-mode", args: { mode: m } } }))
            if (display.canRotate)
                items.push({ id: "rotation", label: "Rotation lock", icon: "tt-rotatelock", description: display.rotationLocked ? "On" : "Off",
                             action: { type: "timepiece.rotation-lock", args: {} } })
            items.push({ id: "settings", label: "Display settings…", icon: "tt-settings",
                         action: { type: "timepiece.settings", args: { page: "kcm_kscreen" } } })
            return JSON.stringify({ format: "org.ticktock.menu", version: 2, menu: { id: which, label: label, items: items } })
        } else if (which === "bluetooth" && bluetooth) {
            label = "Bluetooth"
            items = bluetooth.devices.map((d, i) => ({ id: "d" + i, label: d.name,
                description: d.connected ? "Connected" : "",
                action: { type: "bluetooth.device", args: { path: d.path } } }))
        }
        if (items.length === 0) {
            items = [{ id: "none", label: which === "wifi" ? "No networks" : "No devices", enabled: false,
                       action: { type: "status.none", args: {} } }]
        }
        return JSON.stringify({ format: "org.ticktock.menu", version: 2, menu: { id: which, label: label, items: items } })
    }

    /// Holding Night light opens its hub pad (rule 4.13, artbook 5.12):
    /// tick-tock-controls' NightLight pair binding (brightness up, warmth
    /// right, its four presets), in the status pie's place. Opened as a fan
    /// of that one control slice, chosen at once.
    function padMenuJson(which) {
        const s = statusSlices.find(x => x.id === which)
        if (!s || !s.pad || !bindingFor(s.pad)) return ""
        return JSON.stringify({ format: "org.ticktock.menu", version: 2, menu: { id: "pad-" + which, label: s.label,
            items: [{ id: which, label: s.label, control: { type: "hub-pad", binding: s.pad } }] } })
    }
    function openPad(which) {
        if (!openFan("pad:" + which, false, statusBandRect)) return false
        pie.chooseItem(0)
        return true
    }

    // Holding still on the Wi-Fi, Bluetooth or Night light slice opens its
    // list or pad (decision 31, rule 4.13); a click or a stroke still flips it. TEMPORARY: The Timepiece
    // detects the hold itself (the shared list hold; a finger's through
    // `finger`, below). The menu format
    // change "a flip slice may carry items, which open on hold" is accepted
    // in principle (integration, 2026-11-30) and on tick-tock-pie-engine's
    // follow-up list (docs/status.md, interface needs). When the engine ships
    // it, put the lists in the flip slices' items and remove listHold.
    property int listHoldMs: GestureValues.listHoldMs
    property string listHoldSlice: ""
    property bool listHoldFired: false
    property point listHoldAt
    /// The engine has seen the hold's press (held). The hold is started on
    /// the press before the input layer hands it to the engine, and the pie
    /// changes in between (the input layer reports the device in use), so
    /// only `held` dropping after it was seen ends the hold early.
    property bool listHoldPressed: false
    Timer {
        id: listHold
        interval: root.listHoldMs
        onTriggered: {
            root.listHoldFired = true
            root.openHeldList(root.listHoldSlice, false)
        }
    }
    /// The list or pad of a held status slice, in the status pie's place.
    /// `held`: the press goes on into the list (a finger's: it slides to an
    /// entry and lifts there, rule 2.17). The pad is a control, not a pie: it
    /// takes the next press.
    function openHeldList(which, held) {
        pie.dismiss()
        const opened = which === "nightlight" ? openPad("nightlight")
            : openFan("list:" + (which === "brightness" ? "display" : which), held, statusBandRect)
        // Back from it returns to the status fan, its slice aimed (LW-15).
        backToStatus = opened ? which : ""
    }
    /// The status slice whose hold opened the list or pad now open, or "":
    /// Back (Esc, a right-click) from there returns to the status fan with
    /// that slice aimed, instead of closing everything (LW-15).
    property string backToStatus: ""
    function returnToStatus() {
        const id = backToStatus
        backToStatus = ""
        if (pie.open) pie.dismiss()
        if (!openFan("status", false)) return
        const slices = pie.levels.length ? pie.levels[0].slices : []
        const slot = slices.findIndex(x => x.id === id)
        // From no aim, each step aims the next enabled slot.
        if (slot >= 0) pie.step(slices.slice(0, slot + 1).filter(x => x.enabled !== false).length)
    }
    Connections {
        target: pie
        function onRestored() {
            // The pad's control closed back to its one-slice level.
            if (root.backToStatus !== "" && root.openPie.startsWith("pad:")) Qt.callLater(root.returnToStatus)
        }
    }
    // The Wi-Fi list open while its scan was on its way fills in when the
    // networks are in (decision 46).
    Connections {
        target: root.network
        ignoreUnknownSignals: true
        function onNetworksChanged() {
            const kind = root.openPie
            if ((kind !== "list:wifi" && kind !== "ind:network") || !pie.open || root.network.scanning) return
            const held = pie.held
            pie.dismiss()
            root.openFan(kind, held, kind === "list:wifi" ? root.statusBandRect : root.iconRect("network"))
        }
    }
    // ---- One pie per indicator (maintainer decision 2026-12-04) ----------
    // A click or a press-drag-release on an indicator opens its own pie,
    // titled by it. A right-click there, and the band beside the icons,
    // still open the status pie (rule 4.13).
    function menuItem(id, label, icon, type, args, more) {
        return Object.assign({ id: id, label: label, icon: icon, action: { type: type, args: args || {} } }, more || {})
    }
    function settingsItem(label, page) { return menuItem("settings", label, "tt-settings", "timepiece.settings", { page: page }) }
    /// A flip slice over a binding; without one, dimmed in its slot.
    function flipItem(id, label, icon, binding) {
        const b = bindingFor(binding)
        if (!b) return menuItem(id, label, icon, "status.none", {}, { enabled: false })
        return menuItem(id, label, icon, "status.flip", { status: id },
                        { control: { type: "flip", binding: binding }, checked: b.available && b.value >= b.maximum, enabled: b.available })
    }
    function dialItem(id, label, icon, binding) {
        const b = bindingFor(binding)
        if (!b) return menuItem(id, label, icon, "status.none", {}, { enabled: false })
        // A dial slice has no action (the engine refuses one).
        return { id: id, label: label, icon: icon, control: { type: "dial", binding: binding },
                 description: b.available ? percentOf(b) : unknownValue, enabled: b.available }
    }
    /// What the indicator says: the hub's second line.
    function indicatorState(id) {
        if (id === "network") return airplaneOn ? "Airplane mode" : liveValue("wifi")
        if (id === "bluetooth") return liveValue("bluetooth")
        if (id === "volume") {
            const b = bindingFor("output-volume")
            return !b || !b.available ? unknownValue : b.hasToggle && b.toggled ? (b.toggleLabel || "Off") : percentOf(b)
        }
        if (id === "microphone") return microphone && microphone.apps && microphone.apps.length ? microphone.apps.join(", ") : "In use"
        if (id === "camera" || id === "screen") return captureApps(id).length ? captureApps(id).join(", ") : "In use"
        if (id === "vpn") return network && network.vpnName ? network.vpnName : "Off"
        if (id === "layout") return layoutCurrent >= 0 && layoutCurrent < layoutList.length ? layoutList[layoutCurrent].name : unknownValue
        if (id === "keyboard") return !onScreenKeyboard || !onScreenKeyboard.available ? "Not set up" : onScreenKeyboard.visible ? "Showing" : "Hidden"
        if (id === "printer") return printJobList.length === 1 ? printJobList[0].state : printJobList.length + " jobs"
        if (id === "vault") return vaultsOpen === 1 ? "1 open" : vaultsOpen + " open"
        if (id === "devices") return deviceList.length === 1 ? deviceState(deviceList[0]) : deviceList.length + " devices"
        if (id === "battery") {
            if (power && power.percentage >= 0) return power.percentage + "%" + (power.charging ? " charging" : "")
            // No battery, but something keeps the machine awake (missing tools 11).
            if (power && (power.keepAwake || (power.inhibitors && power.inhibitors.length))) return "Kept awake"
            return unknownValue
        }
        return ""
    }
    /// A status icon's hint (the maintainer, 2026-12-18): its name, its state
    /// as its pie's hub says it, and what a click does. PLACEHOLDER wording.
    function statusHint(id) {
        const s = statusItems.find(x => x.id === id)
        if (!s) return ""
        const state = indicatorState(id)
        return [id === "network" ? "Wi-Fi" : s.label, state, "click opens its pie"].filter(t => t !== "").join(" · ")
    }
    /// The core buttons' hints (the maintainer, 2026-12-18). PLACEHOLDER wording.
    function coreHint(name) {
        if (name === "recall")
            return "Notifications · " + (recallCount > 0 ? recallCount + " waiting" : "none waiting") + " · click shows them"
        return overviewAvailable ? "Window overview · click shows every window" : "Window overview · not available"
    }
    function indicatorItems(id) {
        if (id === "network") {
            // Missing tools 6 to 8 (the maintainer approved, 2026-12-22):
            // Airplane mode, the hotspot and the saved VPNs, beside Wi-Fi and
            // the networks. Eight slots at most (more becomes a reel, rule
            // 2.21): up to three networks, else two and the rest in a
            // submenu. PLACEHOLDER wording.
            const tail = [flipItem("airplane", "Airplane mode", "network-flightmode-on", "airplane-mode")]
            tail.push(flipItem("hotspot", "Hotspot", "tt-hotspot", "hotspot"))
            // While it is up: its details, the whole password and a QR code
            // to join, in a window of their own (the maintainer, 2026-12-22).
            if (network && network.hotspot)
                tail.push(menuItem("hotspot-details", "Hotspot details", "tt-hotspot", "timepiece.hotspot-details", {},
                                   { description: network.hotspotName }))
            const vpns = network && network.vpnConnections ? network.vpnConnections : []
            if (vpns.length)
                tail.push({ id: "vpns", label: "VPN", icon: "tt-vpn", description: network.vpn ? network.vpnName : "Off",
                            items: vpns.map((v, i) => v.active
                                ? menuItem("v" + i, v.name, "tt-vpn", "timepiece.vpn-disconnect", {}, { description: "Connected" })
                                : menuItem("v" + i, v.name, "tt-vpn", "timepiece.vpn-connect", { path: v.path })) })
            tail.push(settingsItem("Network settings…", "kcm_networkmanagement"))
            const room = 8 - 1 - tail.length
            let found = []
            if (network && network.scanning)
                found = [menuItem("searching", "Searching…", "tt-wifi", "status.none", {}, { busy: true, enabled: false })]
            else if (network && network.wifiEnabled) {
                const all = network.networks.map((n, i) => menuItem("n" + i, n.ssid, wifiGlyph(n.strength), "wifi.connect", { ssid: n.ssid },
                    { description: n.active ? "Connected" : n.strength + "%" + (n.secured && !n.known ? " · password" : "") }))
                found = all.length <= room ? all
                      : all.slice(0, room - 1).concat([{ id: "more-networks", label: "More networks", icon: "tt-wifi",
                                                         description: (all.length - room + 1) + " more", items: all.slice(room - 1) }])
            }
            return [flipItem("wifi", "Wi-Fi", "tt-wifi", "wifi")].concat(found, tail)
        }
        if (id === "bluetooth") {
            const devices = !bluetooth || !bluetooth.devices ? [] : bluetooth.devices.slice(0, 6).map((d, i) =>
                menuItem("d" + i, d.name, "tt-bluetooth", "bluetooth.device", { path: d.path }, { description: d.connected ? "Connected" : "" }))
            return [flipItem("bluetooth", "Bluetooth", "tt-bluetooth", "bluetooth")].concat(devices, [settingsItem("Bluetooth settings…", "kcm_bluetooth")])
        }
        if (id === "volume") {
            const outputs = outputList.map((o, i) =>
                menuItem("o" + i, o.label, o.headphones ? "tt-headphones" : "tt-audio", "timepiece.output", { name: o.name }, { description: o.current ? "Current" : "" }))
            return [dialItem("volume", "Volume", "tt-volume", "output-volume"), flipItem("mute", "Mute", "tt-mute", "output-mute")]
                .concat(outputs, [settingsItem("Sound settings…", "kcm_pulseaudio")])
        }
        if (id === "microphone")
            return [flipItem("mute", "Mute microphone", "tt-mic", "input-mute"), settingsItem("Sound settings…", "kcm_pulseaudio")]
        if (id === "camera" || id === "screen")
            // Who records or captures, by name; nothing to stop from here
            // (the portal offers no way). PLACEHOLDER wording.
            return captureApps(id).slice(0, 8).map((a, i) => menuItem("a" + i, a, id === "camera" ? "tt-camera" : "tt-cast", "status.none", {},
                { description: id === "camera" ? "Using the camera" : "Sharing the screen" }))
        if (id === "layout")
            // Each layout, the one in use checked (a radio group), then the
            // settings; more than seven becomes a reel (rule 2.21).
            return layoutList.map((l, i) => menuItem("l" + i, l.name, "tt-keyboard", "timepiece.layout", { index: String(i) },
                                                     { checked: i === layoutCurrent, description: l.code }))
                .concat([settingsItem("Keyboard settings…", "kcm_keyboard")])
        if (id === "keyboard") {
            // Show or hide it at once (Plasma's applet's click), when it
            // comes by itself (a radio group), and its settings. PLACEHOLDER
            // wording.
            const k = onScreenKeyboard
            const ok = !!k && k.available
            const modes = [["0", "Never by itself"], ["1", "With touch"], ["2", "Always"]].map(([m, label]) =>
                menuItem("mode-" + m, label, "tt-keyboard", "timepiece.keyboard-mode", { mode: m }, { checked: ok && k.mode === Number(m), enabled: ok }))
            return [ok && k.visible ? menuItem("hide", "Hide keyboard", "tt-hide", "timepiece.keyboard-hide", {})
                                    : menuItem("show", "Show keyboard", "tt-keyboard", "timepiece.keyboard-show", {}, { enabled: ok })]
                .concat(modes, [settingsItem("On-screen keyboard settings…", "kcm_virtualkeyboard")])
        }
        if (id === "printer") {
            // Each job by its title, its printer and state as the second
            // line; Cancel is pulled past the rim (rule 2.14). One job: its
            // actions at once. PLACEHOLDER wording.
            const cancel = j => menuItem("cancel", "Cancel", "tt-delete", "timepiece.print-cancel", { id: String(j.id), printer: j.printer },
                                         { control: { type: "pull" } })
            const settings = settingsItem("Printers settings…", "kcm_printer_manager")
            if (printJobList.length === 1)
                return [settings, cancel(printJobList[0])]
            return printJobList.slice(0, 7).map((j, i) => ({ id: "j" + i, label: j.title || "Untitled", icon: "printer",
                                                             description: j.printer + " · " + j.state, items: [cancel(j)] }))
                .concat([settings])
        }
        if (id === "vault") {
            // Each vault: an open one shows its files or is locked (pulled,
            // as Unmount is); a closed one unlocks (the vault asks for its
            // password). Lock all while more than one is open.
            const items = vaultList.slice(0, 7).map((v, i) => v.open
                ? { id: "v" + i, label: v.name, icon: "plasmavault", description: "Open",
                    items: [menuItem("files", "Show files", "tt-files", "timepiece.vault-files", { device: v.device }),
                            menuItem("lock", "Lock", "tt-lock", "timepiece.vault-lock", { device: v.device }, { control: { type: "pull" } })] }
                : menuItem("v" + i, v.name, "plasmavault", "timepiece.vault-open", { device: v.device },
                           { description: v.error ? v.error : v.busy ? "Busy…" : "Locked", enabled: !v.busy }))
            if (vaultsOpen > 1)
                items.push(menuItem("lock-all", "Lock all", "tt-lock", "timepiece.vault-lock-all", {}, { control: { type: "pull" } }))
            return items
        }
        if (id === "vpn")
            return [menuItem("disconnect", "Disconnect", "tt-off", "timepiece.vpn-disconnect", {},
                             { enabled: !!network && network.vpn }),
                    settingsItem("Network settings…", "kcm_networkmanagement")]
        if (id === "battery") {
            // The current profile is checked, a radio choice (pie-engine#93; LW-38).
            const profiles = !power ? [] : power.profiles.map(p => menuItem(p, profileLabel(p), profileIcon(p),
                "timepiece.power-profile", { profile: p }, { checked: p === power.activeProfile }))
            // Missing tools 1, 11, 12 (the maintainer approved, 2026-12-22):
            // the keyboard's backlight, Keep awake naming the apps that block
            // sleep, the other batteries, and the battery's health. PLACEHOLDER
            // wording.
            const more = []
            if (bindingFor("keyboard-brightness") && bindingFor("keyboard-brightness").available)
                more.push(dialItem("keyboard", "Keyboard light", "tt-keyboard", "keyboard-brightness"))
            const awake = flipItem("keep-awake", "Keep awake", "tt-sun", "keep-awake")
            const apps = power && power.inhibitors ? power.inhibitors : []
            // The apps by name: short enough for a fan's hub ("Keep awake /
            // Video Player").
            if (apps.length) awake.description = apps.join(", ")
            more.push(awake)
            const others = power && power.batteries ? power.batteries : []
            if (others.length)
                more.push({ id: "batteries", label: "Other batteries", icon: batteryKindIcon(others[0].kind),
                            description: others.length === 1 ? others[0].name + " " + others[0].percentage + "%" : others.length + " devices",
                            items: others.slice(0, 8).map((b, i) => menuItem("b" + i, b.name, batteryKindIcon(b.kind), "status.none", {},
                                                                              { description: b.percentage + "%" })) })
            const settings = settingsItem("Power settings…", "kcm_powerdevilprofilesconfig")
            if (power && power.health >= 0) settings.description = "Battery health " + power.health + "%"
            return profiles.concat([dialItem("brightness", "Brightness", "tt-sun", "screen-brightness")], more, [settings])
        }
        if (id === "devices") return devicesItems()
        return []
    }
    // ---- Removable devices (the maintainer, 2026-12-22) ----------------
    // Plasma's Disks & Devices, as a pie. One device: its actions at once,
    // the hub naming it. Several: one slice per device, each opening its
    // actions. A device with several partitions: one slice per partition
    // (Open, Mount or Unmount) and Safely remove for all of it. Safely
    // remove, Eject and Unmount are pulled past the rim like Delete (rule
    // 2.14; the maintainer, 2026-12-22), at the far end (rule 2.29); Open
    // and Mount are plain. A pull on a busy device ends in the same "in use"
    // notice as Plasma's. PLACEHOLDER wording.
    function pullItem(id, label, icon, type, args, more) {
        return menuItem(id, label, icon, type, args, Object.assign({ control: { type: "pull" } }, more || {}))
    }
    function deviceState(d) {
        if (d.error) return d.error
        if (d.busy === "unmounting") return "Removing…"
        if (d.busy === "mounting") return "Opening…"
        if (d.safe) return "Safe to remove"
        if (d.volumes.length && !d.volumes.some(v => v.mounted)) return d.size || "Not opened"
        return d.fullness || "Connected"
    }
    function volumeState(v) {
        if (v.error) return v.error
        if (v.busy === "unmounting") return "Unmounting…"
        if (v.busy === "mounting") return "Mounting…"
        if (v.locked) return "Locked"
        return v.mounted ? (v.fullness || "Mounted") : "Not mounted"
    }
    function volumeItems(v, prefix) {
        const busy = v.busy !== ""
        return [menuItem(prefix + "open", "Open", "tt-open", "devices.open", { id: v.id }, { enabled: !busy }),
                v.mounted ? pullItem(prefix + "unmount", "Unmount", "media-eject", "devices.unmount", { id: v.id }, { enabled: !busy })
                          : menuItem(prefix + "mount", "Mount", "drive-removable-media", "devices.mount", { id: v.id }, { enabled: !busy && v.canMount })]
    }
    /// A device's actions; `more` goes before the pull, which stays last.
    function deviceItems(d, more) {
        if (!d.volumes.length) // a phone, a camera: the file manager's way in
            return [menuItem("open", "Open", "tt-open", "devices.open", { id: d.id })].concat(more || [])
        const busy = d.busy !== ""
        const remove = pullItem("remove", d.ejectable ? "Eject" : "Safely remove", "media-eject", "devices.remove", { id: d.id },
            { enabled: !busy && (d.ejectable || d.volumes.some(v => v.mounted)),
              description: d.busy === "unmounting" ? "Removing…" : "" })
        if (d.volumes.length === 1) {
            const v = d.volumes[0]
            // Unmount and Safely remove are the same for one partition.
            const items = [menuItem("open", "Open", "tt-open", "devices.open", { id: v.id }, { enabled: !busy })]
            if (!v.mounted && v.canMount)
                items.push(menuItem("mount", "Mount", "drive-removable-media", "devices.mount", { id: v.id }, { enabled: !busy }))
            return items.concat(more || [], [remove])
        }
        return d.volumes.map((v, i) => ({ id: "v" + i, label: v.label, icon: "drive-partition", description: volumeState(v),
                                          items: volumeItems(v, "") }))
            .concat(more || [], [remove])
    }
    function devicesItems() {
        const list = deviceList
        const settings = settingsItem("Removable devices settings…", "kcm_device_automounter")
        if (list.length === 0)
            return [menuItem("none", "No devices", "drive-removable-media", "status.none", {}, { enabled: false }), settings]
        if (list.length === 1) return deviceItems(list[0], [settings])
        return list.slice(0, 7).map((d, i) => ({ id: "d" + i, label: d.label, icon: d.icon, description: deviceState(d),
                                                 items: deviceItems(d) }))
            .concat([settings])
    }
    /// The Volume pie follows the outputs while it is open, as the devices'
    /// pie does: one plugged in or unplugged opens it again (not under the
    /// hand on its dial: after it), the current one changes in place.
    readonly property var outputList: !audio || !audio.available ? [] : (audio.outputs || []).slice(0, 5)
    readonly property string outputsShape: outputList.map(o => o.name).join("\n")
    property string outputsShapeOpen: ""
    readonly property bool outputsStale: openPie === "ind:volume" && pie.open && !controls.controlActive && outputsShape !== outputsShapeOpen
    onOutputsStaleChanged: Qt.callLater(followOutputs)
    onOutputListChanged: Qt.callLater(followOutputs)
    function followOutputs() {
        if (openPie !== "ind:volume" || !pie.open) return
        if (outputsStale) {
            reopenIndicator("volume")
        } else if (outputsShape === outputsShapeOpen && typeof pie.setDescription === "function") {
            outputList.forEach((o, i) => pie.setDescription(["o" + i], o.current ? "Current" : ""))
        }
    }
    /// The devices' pie follows them while it is open: a device or a
    /// partition coming or going opens it again; a state (Removing…, an
    /// error, how full) changes in place.
    readonly property string devicesShape: deviceList.map(d => d.id + ":" + d.volumes.map(v => v.id + (v.mounted ? "+" : "-")).join(",")).join(";")
    onDevicesShapeChanged: Qt.callLater(followDevices)
    onDeviceListChanged: Qt.callLater(followDevices)
    property string devicesShapeOpen: ""
    function followDevices() {
        if (openPie !== "ind:devices" || !pie.open) return
        if (devicesShape !== devicesShapeOpen) {
            reopenIndicator("devices")
            return
        }
        if (typeof pie.setDescription !== "function") return
        const list = deviceList
        if (list.length > 1) {
            list.slice(0, 7).forEach((d, i) => {
                pie.setDescription(["d" + i], deviceState(d))
                d.volumes.forEach((v, j) => { if (d.volumes.length > 1) pie.setDescription(["d" + i, "v" + j], volumeState(v)) })
            })
        } else if (list.length === 1 && list[0].volumes.length > 1) {
            list[0].volumes.forEach((v, j) => pie.setDescription(["v" + j], volumeState(v)))
        }
    }

    /// Airplane mode is on (missing tools 6): the Network glyph shows, as an airplane.
    readonly property bool airplaneOn: { const b = bindingFor("airplane-mode"); return !!b && b.available && b.value >= b.maximum }
    /// Another battery's icon by its kind (PowerStatus.batteries). Ember
    /// draws some; Breeze stands in for the rest (the icon thread's list).
    function batteryKindIcon(kind) {
        return ({ phone: "tt-phone", tablet: "tt-tablet", controller: "tt-gamepad", headset: "tt-headphones",
                  headphones: "tt-headphones", keyboard: "tt-keyboard", watch: "tt-watch", speakers: "tt-audio",
                  mouse: "input-mouse", pen: "input-tablet", touchpad: "input-touchpad", remote: "input-remote" })[kind] || "battery"
    }
    function indicatorMenuJson(id) {
        const s = statusItems.find(x => x.id === id)
        const items = indicatorItems(id)
        if (!s || !items.length) return ""
        return JSON.stringify({ format: "org.ticktock.menu", version: 2,
            menu: { id: "indicator-" + id, label: indicatorTitle(id, s), description: indicatorState(id), items: items } })
    }
    /// The hub's name: Wi-Fi for the network; the device itself when only
    /// one is connected.
    function indicatorTitle(id, s) {
        if (id === "network") return "Wi-Fi"
        if (id === "devices") return deviceList.length === 1 ? deviceList[0].label : "Devices"
        return s.label
    }
    /// The indicator at a point of this item, or "".
    function indicatorAt(x, y) {
        const hit = visibleStatus.find(s => {
            const r = iconRect(s.id)
            return x >= r.x && x < r.x + r.width && y >= r.y && y < r.y + r.height
        })
        return hit && shown ? hit.id : ""
    }
    // What a click on the clock, a core button or a band icon does, for a
    // screen reader's press action (maintainer decision, TP-15).
    function pressClock() {
        controller.noteActivity()
        finger.forget()
        if (presence === "bead") controller.openBead()
        else openFan("home", false)
    }
    function pressCore(which) {
        controller.noteActivity()
        if (which === "overview") {
            if (!overviewAvailable || !windows.showOverview("timepiece")) overviewUnavailable()
        } else {
            recallClicked()
        }
    }
    function pressIcon(icon) {
        controller.noteActivity()
        finger.forget()
        if (icon.kind === "status") {
            openIndicator(icon.id, false)
        } else if (icon.itemIsMenu) {
            openFan("app:" + icon.id, false, iconRect(icon.id))
        } else if (tray) {
            const r = iconRect(icon.id)
            const g = mapToGlobal(r.x + r.width / 2, r.y + r.height / 2) // as a click gives it
            tray.activate(icon.id, Math.round(g.x), Math.round(g.y))
            trayActivated(icon.id)
        }
    }
    function openIndicator(id, held, from) {
        // The networks fill in when the scan is done.
        if (id === "network" && network && network.wifiEnabled) network.scan()
        if (id === "network" && network && typeof network.readVpns === "function") network.readVpns()
        if (id === "battery" && power && typeof power.refresh === "function") power.refresh()
        if (id === "volume") outputsShapeOpen = outputsShape
        if (id === "devices") {
            if (devices && typeof devices.refresh === "function") devices.refresh()
            devicesShapeOpen = devicesShape
        }
        return openFan("ind:" + id, held, from || iconRect(id))
    }

    /// The open indicator's pie again, for what it lists now: in the mode it
    /// was opened in, whichever input was used in it meanwhile.
    function reopenIndicator(id) {
        const held = pie.held
        reopenMode = pie.mode
        pie.dismiss()
        openIndicator(id, held)
        reopenMode = -1
    }
    property int reopenMode: -1

    /// The tray app whose slice is aimed in the newest level (Tray apps), by
    /// its tray id, or "".
    function trayItemAimed() {
        const levels = pie.levels
        if (levels.length === 0 || pie.aimedIndex < 0) return ""
        const s = aimedSlice()
        if (!s || !String(s.id).startsWith("tray-")) return ""
        const t = trayItems[Number(s.id.slice(5))]
        return t ? t.id : ""
    }
    /// The aimed slice of the newest level, or null. aimedIndex is the
    /// item's index; `slices` are in the drawn order, which a person's
    /// arrangement or a placement can change, so it is found by its index,
    /// never by its place in the list.
    function aimedSlice() {
        const levels = pie.levels
        if (levels.length === 0 || pie.aimedIndex < 0) return null
        return levels[levels.length - 1].slices.find(x => x.index === pie.aimedIndex) ?? null
    }
    /// The pointer aims the open pie: the clock's hand follows it (clock.aimsAtPointer).
    /// An aim that changes with no pointer move (keys, a stick) ends it.
    property bool handFollowsPointer: false
    property real handPointerAt: 0
    Connections {
        target: pie
        ignoreUnknownSignals: true
        function onPointerChanged() {
            root.handFollowsPointer = true
            root.handPointerAt = Date.now()
        }
    }
    readonly property int aimedForHand: pie.aimedIndex
    onAimedForHandChanged: if (Date.now() - handPointerAt > 30) handFollowsPointer = false
    function aimedSliceId() {
        const s = aimedSlice()
        return s ? s.id : ""
    }

    /// The person's arrangement of the static pies, from System Settings
    /// ([Layouts] in ticktockrc, tick-tock-themes' docs/pie-layouts.md): a
    /// list of "item:<id>" and "empty" per pie id, slot i the i-th from the
    /// fan's start. No key: the default.
    property var layouts: ({})
    /// The orders per fan form ([Layouts] <id>@fan, <id>@corner), from the
    /// host: `apply(json, pieId)`. Null without it.
    property var formLayouts: null
    /// Slices a layout must keep, per pie (the descriptors' "fixed").
    readonly property var fixedSlices: ({ "timepiece": ["configure"] })
    /// `items` in the pie's stored layout. A gap is an empty, disabled slot
    /// (PLACEHOLDER: the engine has no true gap). Unknown entries are
    /// ignored; a layout with no slice or lacking a fixed one is not used.
    function arranged(pieId, items) {
        const stored = layouts[pieId]
        if (!stored || !stored.length) return items
        const out = []
        const used = []
        for (const entry of stored) {
            if (entry === "empty") {
                out.push({ id: "empty-" + out.length, label: " ", enabled: false, action: { type: "timepiece.empty", args: {} } })
                continue
            }
            const item = items.find(x => "item:" + x.id === entry)
            if (item && used.indexOf(item.id) < 0) {
                out.push(item)
                used.push(item.id)
            }
        }
        if (!used.length || (fixedSlices[pieId] || []).some(id => used.indexOf(id) < 0)) return items
        return out.slice(0, 8)
    }
    function statusMenuJson() {
        return JSON.stringify({
            format: "org.ticktock.menu", version: 2,
            menu: { id: "status", label: "Status", description: Qt.formatDate(now, "dddd d MMMM"),
                    items: arranged("timepiece-status", statusSlices.map(s => statusSlice(s))) }
        })
    }

    /// The Timepiece pie (rule 4.15, plate p. 93): eight slices, left to right.
    /// Size is inside Move, and Calendar is after Clock face (missing tools
    /// 24; the maintainer, 2026-12-22 and 2026-12-24).
    /// Move's Position and Size, and Clock face, are radio groups: one slice showing the current
    /// choice, its options opening from it (rule 2.27). Always show holds one
    /// flip slice per icon. Configure… opens the tray settings window
    /// (configureRequested). PLACEHOLDERS, dimmed in their slots (rule 2.30):
    /// Size, Order and Notifications are the maintainer's decisions of
    /// 2026-12-04: Size is a
    /// radio group; Order holds one slice per shown icon, with Move earlier
    /// and Move later; Notifications is below (notificationItems).
    /// The Timepiece pie's Notifications ring (maintainer decision 2026-12-04):
    /// Do not disturb (a flip over org.ticktock.Notifications), the hide
    /// delay (a dial on [Notifications] HideDelay) and the settings page.
    /// Without their bindings the first two are dimmed in their slots.
    function notificationItems() {
        const dnd = bindingFor("do-not-disturb")
        const delay = bindingFor("notification-hide-delay")
        return [
            dnd ? { id: "dnd", label: "Do not disturb", control: { type: "flip", binding: "do-not-disturb" },
                    checked: dnd.available && dnd.value >= dnd.maximum, enabled: dnd.available,
                    action: { type: "status.flip", args: { status: "dnd" } } }
                : { id: "dnd", label: "Do not disturb", enabled: false, action: { type: "status.none", args: {} } },
            delay ? { id: "delay", label: "Hide delay", control: { type: "dial", binding: "notification-hide-delay" },
                      description: delay.untilDismissed ? "Until dismissed" : delay.value + " s", enabled: delay.available }
                  : { id: "delay", label: "Hide delay", enabled: false, action: { type: "status.none", args: {} } },
            { id: "settings", label: "Notification settings…",
              action: { type: "timepiece.notification-settings", args: {} } }
        ]
    }
    /// The Timepiece pie's Accessibility ring (missing tools 19, the
    /// maintainer approved 2026-12-22), like Notifications: Screen reader,
    /// Zoom, Invert colors and Sticky keys as flips, and Accessibility
    /// settings…. Without their bindings they are dimmed in their slots.
    /// PLACEHOLDER wording.
    function accessibilityItems() {
        const flip = (id, label, binding) => {
            const b = bindingFor(binding)
            return b ? { id: id, label: label, control: { type: "flip", binding: binding }, checked: b.available && b.value >= b.maximum,
                         enabled: b.available, action: { type: "status.flip", args: { status: id } } }
                     : { id: id, label: label, enabled: false, action: { type: "status.none", args: {} } }
        }
        return [flip("screen-reader", "Screen reader", "screen-reader"), flip("zoom", "Zoom", "zoom"),
                flip("invert", "Invert colors", "invert-colors"), flip("sticky", "Sticky keys", "sticky-keys"),
                { id: "settings", label: "Accessibility settings…", icon: "tt-settings",
                  action: { type: "timepiece.settings", args: { page: "kcm_access" } } }]
    }
    function placementLabel(name) {
        const t = name.replace("-", " ")
        return t.charAt(0).toUpperCase() + t.slice(1)
    }
    readonly property var alwaysCandidates: statusItems.filter(s => ["bluetooth", "devices", "camera", "screen", "layout", "printer", "vault"].indexOf(s.id) < 0).map(s => ({ id: s.id, label: s.label }))
        .concat(trayItems.map(t => ({ id: trayKey(t), label: t.title || t.id })))
    /// The Timepiece's size (maintainer decision 2026-12-04): "theme" (the
    /// theme's own), "small", "large" or "larger". It scales the clock, the
    /// bands and the core on top of zoom; the fans keep their own zoom.
    property string size: "theme"
    readonly property var sizeFactors: ({ theme: 1, small: 0.85, large: 1.25, larger: 1.5 })
    readonly property var sizeLabels: ({ theme: "Theme size", small: "Small", large: "Large", larger: "Larger" })
    /// Size's options smallest first (the maintainer, 2026-12-24), not by
    /// name: a `var` property holds sizeFactors as a map, whose keys come A to Z.
    readonly property var sizeOrder: ["small", "theme", "large", "larger"]
    readonly property string sizeName: sizeFactors[size] !== undefined ? size : "theme"
    /// The size the screen asks for, over the 44 px clock the sizes below are
    /// written for (the core's clockForScreen).
    readonly property real screenScale: controller.clockForScreen(width, height) / 44
    readonly property real drawScale: zoomScale * sizeFactors[sizeName] * screenScale
    /// The order of the band icons (same decision): status ids and tray app
    /// keys. Listed icons come first, in this order; the others follow in
    /// their usual order. Empty: today's order.
    property var iconOrder: []
    function ordered(list) {
        const rank = i => { const n = iconOrder.indexOf(i.key); return n < 0 ? iconOrder.length : n }
        return list.map((i, n) => [i, n]).sort((a, b) => rank(a[0]) - rank(b[0]) || a[1] - b[1]).map(x => x[0])
    }
    /// Moves a shown icon one place among the shown ones (-1 earlier, +1
    /// later). Icons not showing now keep their places in the saved list.
    function moveIcon(key, by) {
        const shownKeys = icons.map(i => i.key)
        const at = shownKeys.indexOf(key)
        const other = shownKeys[at + by]
        if (at < 0 || other === undefined) return
        const all = iconOrder.slice()
        for (const k of shownKeys) if (all.indexOf(k) < 0) all.push(k)
        const a = all.indexOf(key), b = all.indexOf(other)
        all[a] = other
        all[b] = key
        iconOrder = all
    }
    readonly property string trayPieMenu: JSON.stringify({
        format: "org.ticktock.menu", version: 2,
        menu: { id: "tray", label: "Timepiece", description: "Settings", items: arranged("timepiece", [
            // Move holds Size too, both being layout (the maintainer,
            // 2026-12-24), so that Calendar has a slot of its own.
            { id: "move", label: "Move", icon: "tt-resize", description: placementLabel(controller.defaultPlacement),
              items: [
                { id: "position", label: "Position", icon: "tt-resize", description: placementLabel(controller.defaultPlacement),
                  items: controller.placements().map(p => ({ id: p, label: placementLabel(p),
                      description: p === controller.defaultPlacement ? "Current" : "",
                      action: { type: "timepiece.move", args: { placement: p } } })) },
                { id: "size", label: "Size", icon: "tt-fullscreen", description: sizeLabels[sizeName],
                  items: sizeOrder.map(k => ({ id: k, label: sizeLabels[k],
                      description: k === sizeName ? "Current" : "",
                      action: { type: "timepiece.size", args: { size: k } } })) } ] },
            { id: "face", label: "Clock face", icon: "tt-recent", description: controller.faceLabel(face),
              items: controller.faces().map(f => ({ id: f, label: controller.faceLabel(f),
                  description: f === face ? "Current" : "",
                  action: { type: "timepiece.face", args: { face: f } } })) },
            // The month, in the pie's place (missing tools 24; the maintainer,
            // 2026-12-22): tick-tock-controls' calendar, with the desktop's
            // holidays and events (controls.calendarSource, from the host).
            { id: "calendar", label: "Calendar", icon: "tt-calendar", description: Qt.formatDate(now, "dddd d MMMM"),
              control: { type: "calendar" } },
            { id: "always", label: "Always show", icon: "tt-favorite",
              items: alwaysCandidates.map(c => ({ id: c.id, label: c.label, control: { type: "flip" },
                  checked: alwaysShown.indexOf(c.id) >= 0,
                  action: { type: "timepiece.always-show", args: { icon: c.id } } })) },
            icons.length > 1
              ? { id: "order", label: "Order", icon: "tt-queue",
                  items: icons.map((c, n) => ({ id: c.key, label: c.label, items: [
                      { id: "earlier", label: "Move earlier", enabled: n > 0,
                        action: { type: "timepiece.order", args: { icon: c.key, by: "-1" } } },
                      { id: "later", label: "Move later", enabled: n < icons.length - 1,
                        action: { type: "timepiece.order", args: { icon: c.key, by: "1" } } } ] })) }
              : { id: "order", label: "Order", icon: "tt-queue", enabled: false, action: { type: "timepiece.order", args: {} } },
            { id: "notifications", label: "Notifications", icon: "tt-bell", items: notificationItems() },
            { id: "accessibility", label: "Accessibility", icon: "preferences-desktop-accessibility", items: accessibilityItems() },
            { id: "configure", label: "Configure…", icon: "tt-settings", action: { type: "timepiece.configure", args: {} } }
        ]) }
    })

    /// Which of its pies is open: "", "home", "status", "tray" (the Tray
    /// pie) or "app:<id>" (a tray app's own menu).
    property string openPie: ""
    readonly property alias pie: pie
    readonly property alias controls: controls
    readonly property bool pieOpen: pie.open
    /// Where The Timepiece takes pointer input: everything while one of its
    /// pies is open (targets reach the screen edge, rule 1.12).
    readonly property rect inputRegion: pie.open || dragging !== "" || keepRegion ? Qt.rect(0, 0, width, height) : controller.inputRegion
    /// A pie closed while a button pressed on it was still down (a right
    /// press that went back out of the pie, a choice made on the press): the
    /// whole screen stays The Timepiece's until it is let go, so the release
    /// does not reach the app or the Table below (LW-13).
    property bool keepRegion: false
    // On an item of its own over everything: a handler is offered a press
    // only before an item takes it, and the pie's input layer takes it.
    // Passive, so every press goes on as before; it still sees the release.
    Item {
        anchors.fill: parent
        z: 3
        PointHandler {
            id: buttonsDown
            target: null
            acceptedButtons: Qt.LeftButton | Qt.RightButton | Qt.MiddleButton
            onActiveChanged: if (!active) root.keepRegion = false
        }
    }

    signal activated(string pieName, var path, string actionType, var args)
    /// Just before a fan opens, before it reads any setting: the host reads
    /// its settings file again here, so a change whose notification never
    /// came is shown, and acted on, before the user picks (tick-tock-table#117).
    signal fanOpening(string kind)
    /// A tray app was activated with a click (rule 4.14).
    signal trayActivated(string id)

    /// The recall button (rule 4.7): its count and what clicking it does
    /// belong to tick-tock-notifications. The host feeds `recallCount` (how
    /// many notifications wait, rule 6.3) and passes the clicks on: a click
    /// brings the recall list (rule 6.6), a right-click the history pie (6.7).
    property int recallCount: 0
    /// tick-tock-windows, from the host (windowslink.h): `available`,
    /// `overviewOpen` and `showOverview(source)`. The overview button opens
    /// the window overview (rule 4.7; rule 5.15: every way in opens the same
    /// one), lit while it is open; dimmed while tick-tock-windows is missing.
    property var windows: null
    readonly property bool overviewAvailable: !!windows && windows.available
    readonly property bool overviewLit: overviewAvailable && windows.overviewOpen
    /// A click on the overview button when tick-tock-windows is missing.
    signal overviewUnavailable()
    signal recallClicked()
    signal recallMenuRequested()

    // Sizes: the clock is a PLACEHOLDER (open point 13); the pills' and the
    // core's thickness follow it in the plates' proportions (pp. 92, 103):
    // the core pill about 0.70 of the clock, the bands about 0.56.
    /// The Timepiece's zoom (rule 1.15: zoom changes only size). Every size
    /// below is scaled by it: the clock, the bands, the core pill, their
    /// glyphs and ticks; the layout and the order stay. Within the pie
    /// engine's limits (Metrics::minZoom, maxZoom: 0.5 to 3.0). The person's
    /// setting is the pie engine's remembered zoom for `clockZoomKey`: read
    /// when The Timepiece starts, followed live when it changes elsewhere
    /// (a settings page), and written by zoomBy(). Setting `zoom` directly
    /// shows a zoom without saving it.
    property real zoom: RememberedZoom.zoomFor(clockZoomKey)
    /// The clock's key in the pie engine's RememberedZoom, beside its fans'
    /// (integration decision, 2026-12-01: every element's zoom in one place
    /// for the settings page).
    readonly property string clockZoomKey: "timepiece/clock"
    Connections {
        target: RememberedZoom
        function onZoomChanged(key) { if (key === root.clockZoomKey) root.zoom = RememberedZoom.zoomFor(key) }
    }
    /// The pie engine's sizes at zoom 1 (PieController.metrics,
    /// tick-tock-pie-engine#16). The values after `||` are FALLBACKS for an
    /// engine from before it, which does not expose them.
    readonly property var engineMetrics: pie.metrics || ({})
    readonly property real minZoom: engineMetrics.minZoom || 0.5
    readonly property real maxZoom: engineMetrics.maxZoom || 3.0
    readonly property real zoomScale: Math.max(minZoom, Math.min(maxZoom, zoom))
    /// One zoom notch: the engine's zoomStep (×1.12, the motion studies' 12%).
    readonly property real zoomStep: engineMetrics.zoomStep || 1.12
    /// The fans' rim at zoom 1: the engine's radius. A fan's rim is this
    /// times its own zoom (the fit-or-flip check, rule 4.2).
    readonly property real fanRadius: engineMetrics.radius || 150
    /// Zooms The Timepiece by `notches` (Ctrl and the wheel, a pinch), as a
    /// pie zooms (rule 1.15).
    function zoomBy(notches) {
        const z = Math.max(minZoom, Math.min(maxZoom, zoomScale * Math.pow(zoomStep, notches)))
        if (z === zoomScale) return
        zoom = z
        RememberedZoom.setZoomFor(clockZoomKey, z)
        zoomChangedByUser(z)
    }
    /// The clock takes the keyboard while the pointer is over it (maintainer
    /// decision, 2026-12-01): a Wayland wheel carries no modifiers, so Ctrl and
    /// the wheel, and Ctrl with plus or minus, need the keyboard. Only over the
    /// clock itself (and the status bands, below), with no pie open and nothing dragged; given back on leave,
    /// when a pie opens, and on any focus loss (revoked until the pointer
    /// leaves and comes back). Trade-off: keys typed while the pointer rests
    /// on the clock go to the clock. See open point 45.
    readonly property bool pointerOnClock: clockArea.containsMouse && !pie.open && shown && dragging === ""
    /// The status bands take the keyboard on hover too (open point 45,
    /// maintainer decision 2026-12-01): a press there knows the move
    /// modifier, so a Meta-drag never flashes the status pie. Keys typed
    /// while the pointer rests on a band go to The Timepiece (accepted).
    property int statusBandsHovered: 0
    readonly property bool pointerOnStatusBand: statusBandsHovered > 0 && !pie.open && shown && dragging === ""
    readonly property bool pointerTakesKeyboard: pointerOnClock || pointerOnStatusBand
    property bool clockKeyboardRevoked: false
    onPointerTakesKeyboardChanged: if (!pointerTakesKeyboard) clockKeyboardRevoked = false
    readonly property bool wantsClockKeyboard: pointerTakesKeyboard && !clockKeyboardRevoked
    /// An optional safety net, off by default (0): give the keyboard back
    /// after this long without a zoom from the clock. The integration session
    /// asked for no keyboard hold by default; kept for a missed leave.
    property int clockKeyboardIdleMs: 0
    onWantsClockKeyboardChanged: if (wantsClockKeyboard && clockKeyboardIdleMs > 0) clockKeyboardIdle.restart(); else clockKeyboardIdle.stop()
    Timer {
        id: clockKeyboardIdle
        interval: root.clockKeyboardIdleMs
        onTriggered: if (root.wantsClockKeyboard) root.clockKeyboardRevoked = true
    }

    /// The person zoomed the clock (not a setting read back); already saved
    /// under `clockZoomKey` (maintainer: an accessibility setting, persisted
    /// reliably, never reset silently).
    signal zoomChangedByUser(real zoom)
    // ---- Each element's own zoom (maintainer decision, 2026-11-30: every
    // pie and The Timepiece remember their own zoom, per device; an
    // accessibility setting), all in the pie engine's RememberedZoom
    // (tick-tock-pie-engine#10, docs/zoom.md there): the clock's under
    // "timepiece/clock" (`zoom` above), each of its fans under its own key:
    // the summon passes it, and the engine opens the fan at it and keeps its
    // zoom input.
    function fanZoomKey(kind) {
        return "timepiece/" + (kind.startsWith("app:") ? "app" : kind === "home" || kind === "tray" ? kind : "status")
    }
    function fanZoom(kind) { return RememberedZoom.zoomFor(fanZoomKey(kind)) }
    /// Sets a fan's remembered zoom (tests, the host's test hooks).
    function setFanZoom(kind, zoom) { RememberedZoom.setZoomFor(fanZoomKey(kind), zoom) }
    /// Back to the default for The Timepiece's clock and every one of its
    /// fans (tests).
    function resetZooms() {
        for (const k of ["clock", "home", "status", "tray", "app"]) RememberedZoom.reset("timepiece/" + k)
    }
    readonly property real clockSize: 44 * drawScale
    /// The wide digital face spells out the time, day and date in a capsule
    /// (plate p. 85), so its clock is longer along the edge, on every edge
    /// (the maintainer, 2026-12-16).
    readonly property real clockLength: face === "wide-digital" ? 104 * drawScale : clockSize
    /// The bead's length along the edge: 75 % of the clock (rule 4.22), but
    /// the wide digital face's bead only as long as its time needs (the
    /// maintainer's exception, 2026-12-16), lying or standing. Steady: by the
    /// widest time of the day in the face's format, not the time it is. In
    /// the capsule's units, 44 across, as ClockFace lays it out.
    readonly property real wideBeadUnits: {
        let hours = 0, minutes = 0
        if (timeMetrics.height <= 0) return 78 // (read, so that another font measures again)
        for (let i = 0; i < 24; ++i) hours = Math.max(hours, timeMetrics.advanceWidth(timeFormat.hours(i)))
        for (let i = 0; i < 60; ++i) minutes = Math.max(minutes, timeMetrics.advanceWidth(timeFormat.two(i)))
        // Its digits are 22 high (ClockFace), with 11 at each end. Standing,
        // hours over minutes with the bar need 76.
        return Math.max(76, Math.min(104, 22 + 22 * (hours + timeMetrics.advanceWidth(":") + minutes) / 100))
    }
    readonly property real beadLength: 0.75 * clockSize * (face === "wide-digital" ? wideBeadUnits / 44 : 1)
    FontMetrics { id: timeMetrics; font.pixelSize: 100 }
    /// The outer bands' thickness (plates: about 0.6 of the clock).
    readonly property real pillThickness: 26.4 * drawScale
    /// The core pill's thickness (plates: 0.70 of the clock), raised above the bands.
    readonly property real coreThickness: 31 * drawScale
    /// The surface's device pixel ratio (the host sets it from its window;
    /// 1.25 on a 1.25 output). Edges, rims and ticks are put on whole device
    /// pixels, not whole logical ones: at a fractional ratio a logical pixel
    /// is 1.25 device pixels, and a 1 px rim or tick drawn on it lands on
    /// changing fractions, soft in places and hard in others (the
    /// maintainer's workstation at 1.25, 2026-12-13).
    property real devicePixelRatio: 1
    /// One device pixel, in the logical units everything is laid out in.
    readonly property real devicePixel: 1 / devicePixelRatio
    /// `v` on the nearest whole device pixel.
    function snapPx(v) { return Math.round(v * devicePixelRatio) / devicePixelRatio }
    /// The ratio along each axis as drawn: the buffer is whole device pixels
    /// (1366 logical px at 1.25 is 1707.5, drawn as 1708), so far from the
    /// origin a position is put on the buffer's pixels with these, or it
    /// drifts by up to half a pixel across the screen.
    readonly property real ratioX: width > 0 ? Math.round(width * devicePixelRatio) / width : devicePixelRatio
    readonly property real ratioY: height > 0 ? Math.round(height * devicePixelRatio) / height : devicePixelRatio
    function snapTo(v, ratio) { return Math.round(v * ratio) / ratio }
    /// The pills as drawn: whole device pixels, and the two differ by an even
    /// number of them so both centre on the same whole-pixel line (TP-01).
    readonly property real pillDrawThickness: Math.max(1, Math.round(pillThickness * devicePixelRatio)) / devicePixelRatio
    readonly property real coreDrawThickness: pillDrawThickness + 2 * Math.round((coreThickness - pillDrawThickness) * devicePixelRatio / 2) / devicePixelRatio
    /// The band Shape's renderer in effect (Shape.rendererType: 1 geometry,
    /// 3 software, 4 curve), logged once at start so the live journal
    /// shows it (TP-01, TH-24).
    property int bandRendererType: 0
    function noteBandRenderer(type) {
        if (type === 0 || type === bandRendererType) return
        bandRendererType = type
        const names = { 1: "geometry", 2: "nvpr", 3: "software", 4: "curve" }
        console.info(rendererLog, "band shape rendererType", type, names[type] || "unknown")
    }
    LoggingCategory { id: rendererLog; name: "org.ticktock.timepiece.renderer"; defaultLogLevel: LoggingCategory.Info }
    /// Each core button's length along the edge (PLACEHOLDER).
    readonly property real buttonSize: 32 * drawScale
    readonly property real iconSize: 28 * drawScale
    /// A band glyph's box, from the pill: the line icons draw about three
    /// quarters of their box, so they fill some 42 % of the pill, as on the
    /// bird's-eye plate (36 to 42 %, measured). Tray apps' own pictures reach
    /// nearer their edges. Whole pixels, for sharpness.
    readonly property int glyphSize: Math.round(pillThickness * 0.56)
    readonly property int pictureSize: Math.round(pillThickness * 0.46)
    readonly property real bandPadding: 10 * drawScale // clear of the round end

    readonly property int slideMs: 600 * motionScale
    readonly property int returnMs: 1280 * motionScale
    readonly property int beadMs: 320 * motionScale
    /// Motion studies, shown at double: left alone, the opened bead folds back
    /// in 760 ms; every other fold stays at beadMs.
    readonly property int foldMs: wasOpenBead ? 760 * motionScale : beadMs
    property bool wasOpenBead: false
    /// A dragged bead settles onto its edge in 320 ms (same studies).
    property bool beadSettling: false
    Timer { id: beadSettle; interval: Math.max(1, root.beadMs); onTriggered: root.beadSettling = false }
    Timer { id: refoldDone; interval: Math.max(1, 760 * root.motionScale); onTriggered: root.wasOpenBead = false }
    onPresenceChanged: {
        if (presence === "open-bead") { refoldDone.stop(); wasOpenBead = true }
        else if (wasOpenBead) refoldDone.restart()
    }
    readonly property int beadOpenMs: 600 * motionScale
    readonly property int sliverMs: 400 * motionScale
    readonly property int handMs: 400 * motionScale
    /// The hover rings, the clock's and the tray icons', and the clock's hint.
    readonly property int hoverMs: 240 * motionScale

    // The active theme's colours (tick-tock-themes' ThemePalette, Ember
    // until the shell's Theme setting exists). Not `id: palette`: every Item
    // has a `palette` property of its own, which would win inside it.
    ThemePalette { id: themePalette }
    // The pills: the bands are the theme's surface (window); the core pill is
    // raised above them (coreColor); rims and ticks are its text, faint.
    function withAlpha(c, a) { return Qt.rgba(c.r, c.g, c.b, a) }
    /// The core pill's colour: the theme's raised fill (ThemePalette.raised,
    /// tick-tock-themes#14; Ember's is the plates' #1d232e, pp. 92, 103;
    /// themes without it fall back to the button colour).
    readonly property color coreColor: themePalette.raised
    // The amber aim hand's shade (rule 4.1), deeper than the accent: the
    // theme's accentFill (tick-tock-themes#102; Ember's #f2a516; TP-24).
    readonly property color amber: themePalette.accentFill
    /// The attention dot's amber (artbook 5.13, plate p. 103; final). The
    /// themes thread will expose it; kept here until then.
    readonly property color attentionAmber: themePalette.accent // the theme's accent (TP-24)

    // ---- Layout along the edge (rule 4.8) --------------------------------
    // Centered: [band][recall][clock][overview][band], the icons split evenly
    // across both sides, at most one apart, the extra one before the clock.
    // Aligned: [clock][recall][overview][band] from the corner end, mirrored
    // at the right or bottom end. PLACEHOLDER: the core's two buttons sit one
    // each side of the clock when centered (open point).
    // Status glyphs first, then tray apps; one list split across the bands.
    readonly property var visibleStatus: statusItems.filter(s => statusShows(s.id))
        .map(s => ({ kind: "status", id: s.id, key: s.id, label: s.label, glyph: s.id === "layout" ? layoutCode : s.glyph, icon: "", attention: false,
                     // Rule 4.12 (artbook 5.13): the microphone is amber while any app records.
                     live: (s.id === "microphone" || s.id === "camera" || s.id === "screen") && statusOff(s.id) }))
    readonly property var visibleTray: trayItems.filter(t => trayOnThisScreen(trayKey(t))
            && controller.trayItemShows(t.status, trayVisibilityNow(trayKey(t)), alwaysShown.indexOf(trayKey(t)) >= 0))
        .map(t => ({ kind: "tray", id: t.id, key: trayKey(t), label: t.title || t.id, glyph: (t.title || t.id || "?").charAt(0),
                     icon: t.icon || "", attention: t.status === "NeedsAttention", itemIsMenu: !!t.itemIsMenu }))
    readonly property var icons: ordered(visibleStatus.concat(visibleTray))
    readonly property bool centered: controller.centeredLayout
    readonly property int splitAt: centered ? Math.ceil(icons.length / 2) : 0
    readonly property var beforeIcons: icons.slice(0, splitAt)
    readonly property var afterIcons: icons.slice(splitAt)
    function bandLength(n) { return n > 0 ? n * iconSize + 2 * bandPadding : 0 }
    readonly property var segments: {
        const s = centered
            ? [{ name: "before", len: bandLength(beforeIcons.length) },
               { name: "recall", len: buttonSize },
               { name: "clock", len: clockLength },
               { name: "overview", len: buttonSize },
               { name: "after", len: bandLength(afterIcons.length) }]
            : [{ name: "clock", len: clockLength },
               { name: "recall", len: buttonSize },
               { name: "overview", len: buttonSize },
               { name: "after", len: bandLength(afterIcons.length) }]
        return controller.orderDirection < 0 ? s.reverse() : s
    }
    // What the core works out every placement's length from, in one write.
    // Only what was measured: nothing here may read what the controller
    // answers (vertical, centeredLayout, orderDirection, the presence), nor
    // segments, which do. It used to, and went round in a
    // circle: the segments could keep the length of the edge it had just
    // left, with the clock over the buttons (the maintainer, 2026-12-16).
    Binding {
        target: root.controller
        property: "parts"
        value: {
            const n = root.icons.length
            return { thickness: root.clockSize, clock: root.clockLength,
                     before: root.bandLength(Math.ceil(n / 2)) + root.buttonSize,
                     after: root.buttonSize + root.bandLength(Math.floor(n / 2)),
                     aligned: 2 * root.buttonSize + root.bandLength(n),
                     bead: root.beadLength }
        }
    }
    Binding { target: root.controller; property: "pillThickness"; value: root.pillThickness }
    Binding { target: root.controller; property: "screen"; value: Qt.rect(0, 0, root.width, root.height) }

    readonly property rect fp: controller.footprint
    readonly property bool vertical: controller.vertical
    readonly property string presence: controller.presence
    readonly property bool folded: presence === "bead" || presence === "behind" || (presence === "sliver" && !controller.revealed)
    readonly property bool shown: !folded
    /// Behind, and faded out: nothing left to show (the host unmaps).
    readonly property bool gone: presence === "behind" && body.opacity === 0

    // A segment's rectangle in this item's coordinates, `thick` across.
    function segmentRect(name, thick) {
        let off = 0, len = 0
        for (const s of segments) {
            if (s.name === name) { len = s.len; break }
            off += s.len
        }
        if (presence === "open-bead" || presence === "placed" || (presence === "sliver" && controller.revealed)) {
            const start = vertical ? fp.y : fp.x
            const cross = vertical ? fp.x + fp.width / 2 : fp.y + fp.height / 2
            return vertical ? Qt.rect(cross - thick / 2, start + off, thick, len)
                            : Qt.rect(start + off, cross - thick / 2, len, thick)
        }
        // Folded: everything gathers into the clock's spot (rule 4.18).
        const c = controller.clock
        return Qt.rect(c.x - thick / 2, c.y - thick / 2, vertical ? thick : 0, vertical ? 0 : thick)
    }
    function segmentLength(name) {
        for (const s of segments) if (s.name === name) return s.len
        return 0
    }

    readonly property rect clockRect: {
        const r = segmentRect("clock", clockSize)
        // The bead is the clock in its own shape (round, or the wide face's
        // capsule along the edge: the maintainer, 2026-12-16), at 75 % (rule
        // 4.22; its length is beadLength).
        const bead = presence === "bead"
        const along = bead ? beadLength : clockLength, across = bead ? 0.75 * clockSize : clockSize
        const w = vertical ? across : along, h = vertical ? along : across
        return folded ? Qt.rect(controller.clock.x - w / 2, controller.clock.y - h / 2, w, h)
                      : Qt.rect(r.x, r.y, w, h)
    }
    /// Is this point on the clock itself: its disc, or the wide face's capsule?
    function onClockPlate(x, y) {
        const c = clockRect, rad = Math.min(c.width, c.height) / 2
        const nx = Math.max(c.x + rad, Math.min(c.x + c.width - rad, x))
        const ny = Math.max(c.y + rad, Math.min(c.y + c.height - rad, y))
        return Math.hypot(x - nx, y - ny) <= rad
    }
    /// All of The Timepiece on screen, for the pie engine (Anchor::hostRect):
    /// the footprint, and the clock where it bulges past the pills.
    readonly property rect hostRect: {
        const c = clockRect
        if (!shown) return c
        const x = Math.min(fp.x, c.x), y = Math.min(fp.y, c.y)
        return Qt.rect(x, y, Math.max(fp.x + fp.width, c.x + c.width) - x, Math.max(fp.y + fp.height, c.y + c.height) - y)
    }
    readonly property rect beforeBandRect: segmentLength("before") > 0 && shown ? segmentRect("before", pillThickness) : Qt.rect(0, 0, 0, 0)
    readonly property rect afterBandRect: segmentLength("after") > 0 && shown ? segmentRect("after", pillThickness) : Qt.rect(0, 0, 0, 0)
    /// The recall button, where notifications dock (for the host and tick-tock-notifications).
    readonly property rect recallRect: shown ? segmentRect("recall", buttonSize) : Qt.rect(0, 0, 0, 0)
    /// The overview button (for the host and tests).
    readonly property rect overviewRect: shown ? segmentRect("overview", buttonSize) : Qt.rect(0, 0, 0, 0)
    /// Rule 4.12: a status glyph shows while something is off (muted,
    /// offline, low battery) or in use (a VPN, the microphone).
    function statusOff(id) {
        if (id === "volume") {
            const b = bindingFor("output-volume")
            return !!b && b.available && b.hasToggle && b.toggled
        }
        if (id === "microphone") return !!microphone && microphone.available && microphone.inUse
        if (id === "camera" || id === "screen") return captureApps(id).length > 0
        if (id === "network") return (!!network && network.available && network.offline) || airplaneOn
        if (id === "vpn") return !!network && network.available && network.vpn
        if (id === "layout") return layoutList.length > 1
        if (id === "keyboard") return !!onScreenKeyboard && onScreenKeyboard.available && (onScreenKeyboard.tabletMode || onScreenKeyboard.visible)
        if (id === "printer") return printJobList.length > 0
        if (id === "vault") return vaultsOpen > 0
        if (id === "devices") return deviceList.length > 0
        // Low, or something keeps the machine awake: an app blocking sleep,
        // or Keep awake (missing tools 11, the maintainer approved 2026-12-22).
        if (id === "battery") return !!power && ((power.percentage >= 0 && !!power.low) || !!power.keepAwake
                                                 || (!!power.inhibitors && power.inhibitors.length > 0))
        return false
    }
    function hasStatus(list) { return list.some(i => i.kind === "status") }
    /// The first band holding a status glyph (for tests and the host).
    readonly property rect statusBandRect: hasStatus(beforeIcons) ? beforeBandRect : (hasStatus(afterIcons) ? afterBandRect : Qt.rect(0, 0, 0, 0))
    /// Where each icon is, by id: { x, y, width, height } (for tests and fans).
    function iconRect(id) {
        for (const [list, band] of [[beforeIcons, beforeBandRect], [afterIcons, afterBandRect]]) {
            const i = list.findIndex(x => x.id === id)
            if (i >= 0) {
                return vertical ? Qt.rect(band.x + (band.width - iconSize) / 2, band.y + bandPadding + i * iconSize, iconSize, iconSize)
                                : Qt.rect(band.x + bandPadding + i * iconSize, band.y + (band.height - iconSize) / 2, iconSize, iconSize)
            }
        }
        return Qt.rect(0, 0, 0, 0)
    }
    function along(r) { return vertical ? r.y + r.height / 2 : r.x + r.width / 2 }

    /// Where a band icon sits when The Timepiece is shown in full at its
    /// placement, even while it is not (behind a full-screen app).
    function usualIconRect(id) {
        const f = controller.footprintAt(controller.placement)
        for (const [list, name] of [[beforeIcons, "before"], [afterIcons, "after"]]) {
            const i = list.findIndex(x => x.id === id)
            if (i < 0) continue
            let off = 0, len = 0
            for (const s of segments) {
                if (s.name === name) { len = s.len; break }
                off += s.len
            }
            const start = vertical ? f.y : f.x
            const cross = vertical ? f.x + f.width / 2 : f.y + f.height / 2
            const band = vertical ? Qt.rect(cross - pillThickness / 2, start + off, pillThickness, len)
                                  : Qt.rect(start + off, cross - pillThickness / 2, len, pillThickness)
            return vertical ? Qt.rect(band.x + (band.width - iconSize) / 2, band.y + bandPadding + i * iconSize, iconSize, iconSize)
                            : Qt.rect(band.x + bandPadding + i * iconSize, band.y + (band.height - iconSize) / 2, iconSize, iconSize)
        }
        return Qt.rect(0, 0, 0, 0)
    }

    /// Maintainer decision 39 (the exception to rule 4.20): behind a
    /// full-screen app, a tray app set to show in full screen that needs
    /// attention peeks over it: only its icon, at its usual spot in the band.
    /// The host draws TrayPeek on an overlay-layer surface; it fades once the
    /// attention ends. Each: { id, icon, glyph, rect }.
    readonly property var peekItems: presence !== "behind" ? []
        : trayItems.filter(t => !!trayFullScreen[trayKey(t)] && t.status === "NeedsAttention"
                                && trayVisibilityNow(trayKey(t)) !== "never" && trayOnThisScreen(trayKey(t)))
            .map(t => ({ id: t.id, icon: t.icon || "", glyph: (t.title || t.id || "?").charAt(0), rect: usualIconRect(t.id) }))

    // ---- Turning a corner (motion study "dodge") -------------------------
    // Dodging or returning between a horizontal and a vertical placement,
    // The Timepiece first slides to the clock's new spot still lying along
    // its old edge, then only the pills turn 90° about the clock (680 ms,
    // shown), the clock and icons staying upright. While it does, the new
    // layout is placed at once and `body` carries the motion.
    readonly property int turnMs: 680 * motionScale
    property real turnAngle: 0
    property real turnShiftX: 0
    property real turnShiftY: 0
    /// The wide face's capsule, still lying along its old edge, reaches past
    /// the clock's new spot in the corner: kept as far from the screen's
    /// edges as it comes to rest, less and less as it turns.
    readonly property point turnKeep: {
        if (!turning || clockLength <= clockSize) return Qt.point(0, 0)
        const r = clockRect, t = clockSize / 2, s = (clockLength - clockSize) / 2
        const m = Math.min(r.x, r.y, width - r.x - r.width, height - r.y - r.height)
        const a = turnAngle * Math.PI / 180, on = s * Math.abs(Math.cos(a)) + t, off = s * Math.abs(Math.sin(a)) + t
        const hx = m + (vertical ? off : on), hy = m + (vertical ? on : off)
        const x = controller.clock.x + turnShiftX, y = controller.clock.y + turnShiftY
        return Qt.point(Math.max(hx, Math.min(width - hx, x)) - x, Math.max(hy, Math.min(height - hy, y)) - y)
    }
    property bool wasVertical: controller.vertical
    property point clockWas
    property string presenceWas: ""
    readonly property bool turning: turn.running
    readonly property bool cornerChange: controller.vertical !== wasVertical
    function noteSpot() {
        wasVertical = controller.vertical
        presenceWas = controller.presence
        clockWas = Qt.point(controller.clock.x, controller.clock.y)
    }
    function maybeTurn() {
        const corner = cornerChange && presence === "placed" && presenceWas === "placed"
                       && dragging === "" && !gliding && motionScale > 0
        if (corner) {
            const c = controller.clock
            const fp = controller.footprint
            // From the new clock: toward the screen's middle along the old
            // edge, and where the pills lie now.
            const was = wasVertical ? Math.atan2(c.y < height / 2 ? 1 : -1, 0) : Math.atan2(0, c.x < width / 2 ? 1 : -1)
            const dx = fp.x + fp.width / 2 - c.x, dy = fp.y + fp.height / 2 - c.y
            let angle = Math.hypot(dx, dy) < 1 ? 90 : (was - Math.atan2(dy, dx)) * 180 / Math.PI
            angle = ((angle + 540) % 360) - 180
            turn.stop()
            turnFrom = angle
            turnAngle = angle
            turnShiftX = clockWas.x - c.x
            turnShiftY = clockWas.y - c.y
            turn.start()
        }
        Qt.callLater(noteSpot)
    }
    property real turnFrom: 0
    Connections {
        target: root.controller
        function onChanged() { root.maybeTurn(); root.moveSound() }
    }

    // ---- Moving aside, and back (the maintainer, 2026-12-17) -------------
    // The theme's timepieceDodge as The Timepiece goes out of the way by
    // itself (a dodge to another placement, the fold into its bead or the
    // sliver), timepieceWake as it comes back (home, or unfolding). Nothing
    // when the person moves it (a drag, a flick, Move to), opens the bead,
    // or a fullscreen app hides it (the shell is silent there).
    FeedbackSounds {
        id: moveFeedback
        theme: ActiveTheme.theme
        onPlayed: (event, url, volume, audible) => { root.lastMoveSound = event; ++root.moveSounds }
    }
    /// The last move sound and how many played (tests).
    property string lastMoveSound: ""
    property int moveSounds: 0
    property string soundPresence: ""
    property string soundPlacement: ""
    property string soundDefault: ""
    property string soundScreen: ""
    function moveSound() {
        const presence = controller.presence, placement = controller.placement
        const from = soundPresence, wasAt = soundPlacement
        const byHand = dragging !== "" || gliding || flickMs > 0 || controller.defaultPlacement !== soundDefault
        const newScreen = width + "x" + height !== soundScreen
        soundPresence = presence
        soundPlacement = placement
        soundDefault = controller.defaultPlacement
        soundScreen = width + "x" + height
        if (from === "" || (presence === from && placement === wasAt) || byHand || newScreen) return
        if (from === "behind" || presence === "behind" || presence === "open-bead") return
        const back = presence === "placed" && (controller.reason === "default free" || from !== "placed")
        moveFeedback.play(back ? "timepieceWake" : "timepieceDodge")
    }
    Component.onCompleted: {
        retarget()
        Qt.callLater(noteSpot)
        soundPresence = controller.presence
        soundPlacement = controller.placement
        soundDefault = controller.defaultPlacement
        soundScreen = width + "x" + height
    }
    SequentialAnimation {
        id: turn
        ParallelAnimation {
            NumberAnimation { target: root; property: "turnShiftX"; to: 0; duration: root.slideMs; easing.type: Easing.InOutCubic }
            NumberAnimation { target: root; property: "turnShiftY"; to: 0; duration: root.slideMs; easing.type: Easing.InOutCubic }
        }
        NumberAnimation { target: root; property: "turnAngle"; to: 0; duration: root.turnMs; easing.type: Easing.InOutCubic }
    }

    // Move durations: back home is slower than a dodge (motion studies).
    readonly property int moveMs: zoomSettling || iconsSettling || turning ? 0 : flickMs > 0 ? flickMs : beadSettling ? beadMs : gliding ? glideMs : faceSettling ? faceMs : controller.reason === "default free" ? returnMs : slideMs
    /// Another face, placed or folded: the outline goes from the one's shape
    /// to the other's as the look changes (the maintainer, 2026-12-16).
    /// PLACEHOLDER 400 ms, as the hand's swing: no motion study covers it.
    readonly property int faceMs: 400 * motionScale
    property bool faceSettling: false
    Timer { id: faceSettle; interval: 50; onTriggered: root.faceSettling = false }
    /// A flicked bead decelerates evenly (rule 4.23).
    readonly property int moveEasing: flickMs > 0 ? Easing.OutQuad : Easing.InOutCubic
    // ---- One object ------------------------------------------------------
    // Everything drawn follows one transition (maintainer, 2026-12-04): the
    // clock's spot and size, and each part's rectangle relative to the clock,
    // go from where they are to where they belong on one clock, duration and
    // easing. Folded, the parts shrink into the clock and fade. The public
    // rects above are the destination (input region, host and tests).
    readonly property var pose: {
        const c = clockRect
        const cx = c.x + c.width / 2, cy = c.y + c.height / 2
        const rel = r => folded || r.width <= 0 || r.height <= 0 ? [0, 0, 0, 0] : [r.x - cx, r.y - cy, r.width, r.height]
        return { clock: [cx, cy, c.width, c.height], before: rel(beforeBandRect), after: rel(afterBandRect),
                 recall: rel(recallRect), overview: rel(overviewRect), unfold: [shown ? 1 : 0],
                 // The clock's look goes with its outline: folded into the
                 // bead, and which face it shows (ClockFace's order).
                 bead: [presence === "bead" ? 1 : 0],
                 faces: ["minimal", "classic", "detailed", "digital", "wide-digital"].map(f => f === face ? 1 : 0) }
    }
    property var poseFrom: null
    property var poseTo: null
    property real poseT: 1
    property string poseScreen
    function poseNow(key) {
        // pose first: reading it can run onPoseChanged, which writes poseTo,
        // so a binding must not have read poseTo yet (a binding loop).
        const now = pose[key]
        const to = poseTo ? poseTo[key] : now
        if (!poseFrom || poseT >= 1) return to
        return to.map((v, i) => poseFrom[key][i] + (v - poseFrom[key][i]) * poseT)
    }
    /// The presence the pose last moved for, so each transition takes its
    /// own duration (presenceMs).
    property string posePresence: presence
    /// A transition's duration, by where it comes from and goes (motion
    /// studies, shown at double; the audit of 2026-12-13): the fold into the
    /// bead 320 ms (beadMs), opening the bead 600 (beadOpenMs), the open
    /// bead refolding 760 (foldMs), into and out of the sliver 400
    /// (sliverMs), back home 1280 (returnMs), any other dodge 600
    /// (slideMs). The special moves (a drag, a flick, a glide, a turn, a
    /// zoom, icons coming and going) keep moveMs. Behind a fullscreen app
    /// nothing is seen: no move at all.
    function presenceMs(from, to) {
        // A flick keeps its own time, even when it coasts as long as a slide.
        if (flickMs > 0 || moveMs !== slideMs) return moveMs
        if (from === "behind" || to === "behind") return 0
        if (to === "bead") return from === "open-bead" ? foldMs : beadMs
        if (from === "bead" && to === "open-bead") return beadOpenMs
        if (from === "sliver" || to === "sliver") return sliverMs
        return moveMs
    }
    function retarget() {
        if (poseTo && JSON.stringify(pose) === JSON.stringify(poseTo)) return
        const from = {}
        for (const key in pose) from[key] = poseNow(key)
        // Back from behind a fullscreen app (seen again only as it fades
        // in), or on a surface made anew: The Timepiece shows up where it
        // now belongs, unfolding there, never sliding in from a spot it had
        // while unseen.
        if (posePresence === "behind" && presence !== "behind") from.clock = pose.clock
        // A new screen size (the first one too) is not a move.
        const screen = width + "x" + height
        const ms = poseTo && screen === poseScreen ? presenceMs(posePresence, presence) : 0
        posePresence = presence
        poseScreen = screen
        lastMoveEasing = moveEasing === Easing.OutQuad ? "OutQuad" : "InOutCubic"
        lastMoveMs = ms
        poseAnimation.stop()
        poseFrom = from
        poseT = ms > 0 ? 0 : 1
        poseTo = pose
        if (ms > 0) {
            poseAnimation.duration = ms
            poseAnimation.start()
        }
    }
    // Without motion the parts follow at once; a move waits for every part
    // of the new layout first.
    onPoseChanged: if (moveMs === 0 || width + "x" + height !== poseScreen) retarget(); else Qt.callLater(retarget)
    NumberAnimation { id: poseAnimation; target: root; property: "poseT"; from: 0; to: 1; easing.type: root.moveEasing }

    readonly property var drawnClock: poseNow("clock")
    function drawn(key) {
        const r = poseNow(key)
        // Arriving, the two buttons grow out of the clock, as from the bead.
        const g = key === "recall" || key === "overview" ? arrivalCore : 1
        return Qt.rect(drawnClock[0] + r[0] * g, drawnClock[1] + r[1] * g, r[2] * g, r[3] * g)
    }
    readonly property rect drawnBefore: drawn("before")
    readonly property rect drawnAfter: drawn("after")
    readonly property real unfold: poseNow("unfold")[0]
    /// Still on its way to its pose (for tests).
    readonly property bool morphing: poseAnimation.running
    /// The move in progress or just started: its duration (the effects speed
    /// applied; 0 when it applies at once) and easing, as the host
    /// publishes them (MoveMs, MoveEasing) for notifications#72's pills to
    /// follow in lockstep. Set as the move starts, from the same values
    /// that drive it (presenceMs).
    property int lastMoveMs: 0
    property string lastMoveEasing: "InOutCubic"
    /// A surface made anew on another output (the host, after bindToScreen;
    /// PR 150): The Timepiece takes its place there at once and fades in
    /// (entranceMs, PLACEHOLDER 320 ms shown), never sliding across from the
    /// old output's coordinates.
    property real entrance: 1
    readonly property int entranceMs: 320 * motionScale
    NumberAnimation { id: entranceFade; target: root; property: "entrance"; from: 0; to: 1; duration: Math.max(1, root.entranceMs); easing.type: Easing.OutCubic }
    function enterSurface() {
        endArrival()
        lastMoveMs = 0 // the pose snaps; only the body fades in
        poseAnimation.stop()
        poseFrom = null
        poseT = 1
        poseTo = pose
        posePresence = presence
        poseScreen = width + "x" + height
        if (entranceMs > 0) entranceFade.restart()
        else entrance = 1
    }
    // ---- Arriving after unlocking (the maintainer, 2026-12-20) -------------
    // The lock screen's last picture is the start: the person's picture goes
    // to the clock's place and turns into the clock, the core's buttons grow
    // out of it, and the two halves of the band come in from the corners, take
    // the bands' look and attach (tick-tock-shell's docs/lock-screen.md, "The
    // handover"). Only the drawing: the pose, the input region and what the
    // host publishes are The Timepiece's as it belongs, from the first frame,
    // so ending it at any time leaves nothing to put right.
    // The host calls prepareArrival() while the screen is still locked,
    // playArrival() when the lock ends, and endArrival() for anything that
    // should not wait for it.
    /// Where it starts, in this item's coordinates: { picture: { x, y, d }
    /// (its middle and diameter), left, right: rects, still }; null: no arrival.
    property var arrivalFrom: null
    /// The person's picture, already round; "" draws a figure.
    property string arrivalPicture: ""
    /// 0: as on the lock screen; 1: The Timepiece as it belongs.
    property real arrivalT: 1
    readonly property bool arriving: arrivalFrom !== null
    /// Ember Still, or no animations: The Timepiece fades in where it belongs.
    readonly property bool arrivalFades: arriving && (!!arrivalFrom.still || motionScale <= 0)
    readonly property bool arrivalMoves: arriving && !arrivalFades
    /// PLACEHOLDER 900 ms (the maintainer: about 0.8 to 1.0 s in all), which
    /// makes the picture's way as long as a slide (slideMs, 600) and the
    /// core's unfolding as the bead's (beadMs, 320).
    readonly property int arrivalMs: 900 * motionScale
    /// Without motion there is still a fade. PLACEHOLDER: as a new surface's
    /// (entranceMs at the standard speed).
    readonly property int arrivalFadeMs: 320
    function arrivalPhase(from, to) {
        const t = Math.max(0, Math.min(1, (arrivalT - from) / (to - from)))
        return t < 0.5 ? 4 * t * t * t : 1 - Math.pow(2 - 2 * t, 3) / 2 // InOutCubic, as every move
    }
    /// Each part's way, 0 to 1. PLACEHOLDER shares of the whole.
    readonly property real arrivalTravel: arrivalMoves ? arrivalPhase(0, 0.66) : 1
    readonly property real arrivalClose: arrivalMoves ? arrivalPhase(0.2, 0.6) : 1 // the ring of ticks
    readonly property real arrivalShape: arrivalMoves ? arrivalPhase(0.3, 0.6) : 1 // round, then the wide face's capsule
    readonly property real arrivalMorph: arrivalMoves ? arrivalPhase(0.62, 0.86) : 1 // the picture into the clock under it
    readonly property real arrivalCore: arrivalMoves ? arrivalPhase(0.52, 0.84) : 1
    readonly property real arrivalHalves: arrivalMoves ? arrivalPhase(0.08, 0.88) : 1
    readonly property real arrivalLook: arrivalMoves ? arrivalPhase(0.88, 1) : 1 // the halves into the bands under them
    /// The clock is drawn once the picture covers all of it.
    readonly property real arrivalClock: arrivalMoves ? arrivalPhase(0.6, 0.66) : 1
    function arrivalBetween(a, b, t) {
        return Qt.rect(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.width + (b.width - a.width) * t, a.height + (b.height - a.height) * t)
    }
    /// The picture as drawn now, and the scale the clock is drawn at under it.
    readonly property real arrivalAcross: {
        const base = Math.min(drawnClock[2], drawnClock[3])
        return arrivalMoves ? arrivalFrom.picture.d + (base - arrivalFrom.picture.d) * arrivalTravel : base
    }
    readonly property rect arrivalDisc: {
        if (!arrivalMoves) return drawnClockRect
        const p = arrivalFrom.picture, c = drawnClock, base = Math.max(1, Math.min(c[2], c[3]))
        const w = arrivalAcross * (1 + (c[2] / base - 1) * arrivalShape), h = arrivalAcross * (1 + (c[3] / base - 1) * arrivalShape)
        return Qt.rect(p.x + (c[0] - p.x) * arrivalTravel - w / 2, p.y + (c[1] - p.y) * arrivalTravel - h / 2, w, h)
    }
    /// Where a half attaches: the band on its side, on to the clock; with one
    /// band (an aligned placement) its half of that; with none, under the core;
    /// folded, the clock.
    function arrivalHome(low) {
        const thick = pillDrawThickness
        const at = vertical ? drawnClock[1] : drawnClock[0], cross = vertical ? drawnClock[0] : drawnClock[1]
        let a = at, b = at
        for (const name of ["before", "after"]) {
            const r = name === "before" ? drawnBefore : drawnAfter
            if (r.width <= 0 || r.height <= 0 || (centered && bandSide(name) !== (low ? -1 : 1))) continue
            a = Math.min(a, vertical ? r.y : r.x)
            b = Math.max(b, vertical ? r.y + r.height : r.x + r.width)
        }
        if (a === b) {
            const reach = centered && !folded ? coreReach - thick / 2 : thick / 2
            a = low || !centered ? at - reach : at
            b = !low || !centered ? at + reach : at
        } else if (!centered) {
            const middle = (a + b) / 2
            if (low) b = middle + thick / 2; else a = middle - thick / 2
        }
        const lo = snapTo(a, vertical ? ratioY : ratioX), hi = snapTo(b, vertical ? ratioY : ratioX)
        const c = snapTo(cross - thick / 2, vertical ? ratioX : ratioY)
        return vertical ? Qt.rect(c, lo, thick, hi - lo) : Qt.rect(lo, c, hi - lo, thick)
    }
    function arrivalHalfRect(low) {
        if (!arrivalMoves) return Qt.rect(0, 0, 0, 0)
        return arrivalBetween(low ? arrivalFrom.left : arrivalFrom.right, arrivalHome(low), arrivalHalves)
    }
    /// What the lock screen shows on the halves, as far as The Timepiece knows it.
    readonly property var arrivalGlyphs: {
        const b = bindingFor("output-volume"), out = []
        if (network && network.available) out.push(bandIcon({ kind: "status", id: "network" }))
        if (b && b.available) out.push(volumeGlyph(b))
        return out
    }
    readonly property string arrivalBattery: power && power.percentage >= 0 ? Math.round(power.percentage) + "%" : ""

    /// Puts The Timepiece where the lock screen has it. False, with nothing
    /// changed, where there is no clock to arrive at: behind a fullscreen app
    /// and as the sliver it is as it would be without (the host).
    function prepareArrival(from) {
        endArrival()
        if (presence === "behind" || (presence === "sliver" && !controller.revealed) || pie.open || dragging !== "" || turning) return false
        entranceFade.stop()
        arrivalT = 0
        arrivalFrom = from
        entrance = arrivalFades ? 0 : 1
        return true
    }
    function playArrival() {
        if (!arriving) return
        if (arrivalFades) arrivalFade.restart(); else arrivalMove.restart()
    }
    /// The Timepiece as it belongs, at once.
    function endArrival() {
        if (!arriving) return
        arrivalMove.stop()
        arrivalFade.stop()
        arrivalFrom = null
        arrivalT = 1
        entrance = 1
        arrivalPicture = ""
    }
    NumberAnimation { id: arrivalMove; target: root; property: "arrivalT"; from: 0; to: 1; duration: Math.max(1, root.arrivalMs); onFinished: root.endArrival() }
    NumberAnimation { id: arrivalFade; target: root; property: "entrance"; from: 0; to: 1; duration: root.arrivalFadeMs; easing.type: Easing.OutCubic; onFinished: root.endArrival() }
    // Another place or presence, a pie or a press: that comes first. (The host
    // ends it before Qt Quick looks for what is under the press.)
    PointHandler {
        enabled: root.arriving
        acceptedButtons: Qt.AllButtons
        onActiveChanged: if (active) root.endArrival()
    }
    Connections {
        target: root.arriving ? root.controller : null
        function onChanged() { if (root.arrivalSpot !== root.arrivalSpotNow) root.endArrival() }
    }
    readonly property string arrivalSpotNow: controller.placement + presence
    property string arrivalSpot
    onArrivalFromChanged: arrivalSpot = arrivalSpotNow

    /// For tests: the clock as drawn now ("x,y,w,h", this item's coordinates).
    readonly property rect drawnClockRect: Qt.rect(drawnClock[0] - drawnClock[2] / 2, drawnClock[1] - drawnClock[3] / 2, drawnClock[2], drawnClock[3])

    /// A zoom applies at once, not as a slide: zoom changes only size (rule
    /// 1.15), and a moving input region under the pointer loses the
    /// pointer's leave on Wayland, which would keep the clock's keyboard.
    /// A glyph or tray icon comes or goes: the bands take their new length
    /// at once, as the glyphs do, so no band is left wider than its icons
    /// for a pose (LW-35). The clock stays put either way (rule 4.8).
    property bool iconsSettling: false
    readonly property int iconCount: icons.length
    onIconCountChanged: { iconsSettling = true; iconsSettle.restart() }
    Timer { id: iconsSettle; interval: 50; onTriggered: root.iconsSettling = false }
    property bool zoomSettling: false
    onZoomScaleChanged: { zoomSettling = true; zoomSettle.restart() }
    Timer { id: zoomSettle; interval: 50; onTriggered: root.zoomSettling = false }

    // ---- An icon leaves (motion study 5 of 2026-12-16), arrives or crosses
    // the clock (the maintainer, 2026-12-17, round 33) -------------------
    // Where the icons belong and how long the bands are changes at once
    // (LW-35, above), and with it what takes input and what the host
    // publishes. Only the drawing catches up:
    // - one that left fades where it was, and from closeDelayMs on the
    //   others close the gap and the bands get shorter;
    // - for one that arrives, the others slide apart and the bands get longer
    //   at once (closeMs, as they close a gap), and the new one fades in, in
    //   the gap, from closeDelayMs on (its delegate): the leave in reverse;
    // - one that has to go to the other side of the clock fades out where it
    //   was, and fades in at its new place once the others have made room
    //   (crossingAt). It never slides across the clock.
    readonly property int iconFadeMs: 240 * motionScale
    readonly property int closeDelayMs: 120 * motionScale
    readonly property int closeMs: 240 * motionScale
    /// 0: drawn where they were; 1: where they belong.
    property real closeT: 1
    /// The bands are getting shorter (for tests).
    readonly property bool closing: closeAnimation.running
    /// Along the edge, from the clock's middle: where each leaving icon
    /// stays, by key.
    property var leavingAt: ({})
    /// Along the edge, from the clock's middle: where each icon that goes to
    /// the other band fades out, by key. It leaves the list once it has
    /// faded out and the others have made room.
    property var crossingAt: ({})
    /// Those of them that have faded out.
    property var crossedOut: []
    /// settleBands() is done: every icon that stays is fully shown at once.
    signal bandsSettled()
    /// How far each icon's old place is from where it belongs, by key.
    property var closeFrom: ({})
    /// How much further out the bands reached.
    property var reachFrom: ({ before: 0, after: 0 })
    /// bandLayout() of the icons as they are now.
    property var bandsNow: null
    /// Where the core pill ends, and the bands begin.
    readonly property real coreReach: clockLength / 2 + (centered ? 1 : 2) * buttonSize
    /// The side of the clock a band is on along the edge: -1 or 1.
    function bandSide(name) { return (name === "before") === (controller.orderDirection < 0) ? 1 : -1 }
    function half(v) { const w = Math.floor(v); return w % 2 ? (w + 1) / 2 : w / 2 }
    /// The middle of the icon at `place` of `places`, in a band `len` long:
    /// the row is centred there on whole pixels (as anchors.centerIn does),
    /// and gathered to its middle.
    function iconAlong(len, places, place, gathered) {
        const row = places * iconSize
        return half(len) - half(row) + row / 2 + (place + 0.5 - places / 2) * iconSize * gathered
    }
    /// Where the layout has each icon, by key, and how far the bands reach,
    /// along the edge from the clock's middle. Worked out from `list` alone:
    /// what else follows from it may not have been told yet.
    function bandLayout(list) {
        const split = centered ? Math.ceil(list.length / 2) : 0
        const layout = { at: {}, before: 0, after: 0 }
        for (const [name, part] of [["before", list.slice(0, split)], ["after", list.slice(split)]]) {
            const side = bandSide(name), len = bandLength(part.length)
            const start = side < 0 ? -coreReach - len : coreReach
            part.forEach((icon, i) => layout.at[icon.key] = start + iconAlong(len, part.length, i, 1))
            layout[name] = coreReach + len
        }
        return layout
    }
    /// How far an icon is still drawn from where it belongs.
    function closeShift(key) {
        const from = closeFrom[key]
        return from ? from.by * (1 - closeT) : 0
    }
    function closeReach(name) { return reachFrom[name] * (1 - closeT) }
    function closeBands() {
        const was = bandsNow, now = bandLayout(icons)
        bandsNow = now
        if (!was || JSON.stringify(was) === JSON.stringify(now)) return
        const gone = Object.keys(was.at).filter(key => !(key in now.at))
        if (motionScale <= 0 || !shown) { settleBands(); return }
        // From where each is drawn now, which may be half-way already. One
        // that arrives is drawn where it belongs from the start.
        const drawnAt = key => key in leavingAt ? leavingAt[key]
                             : key in crossingAt ? crossingAt[key]
                             : key in was.at ? was.at[key] + closeShift(key) : undefined
        const leaving = {}, from = {}, crossing = {}
        for (const key in leavingAt) if (!(key in now.at)) leaving[key] = leavingAt[key]
        for (const key of gone) leaving[key] = drawnAt(key)
        for (const key in now.at) {
            const drawn = drawnAt(key)
            if (drawn === undefined || drawn === now.at[key]) continue
            // The other side of the clock: it fades across, from where it is.
            if (drawn < 0 !== now.at[key] < 0) crossing[key] = drawn
            else from[key] = { by: drawn - now.at[key] }
        }
        // Negative: the band is still shorter than it belongs.
        const reach = name => was[name] + closeReach(name) - now[name]
        const reaches = { before: reach("before"), after: reach("after") }
        const waits = closing && closeT === 0 // it goes on from there, with one more
        const moves = closing && closeT > 0
        leavingAt = leaving
        crossingAt = crossing
        crossedOut = crossedOut.filter(key => key in crossing)
        closeFrom = from
        reachFrom = reaches
        if (waits) return
        closeAnimation.stop()
        closeT = 0
        // The others wait for one that leaves to fade a little, and make room
        // for one that arrives at once.
        closeDelay.duration = moves || gone.length === 0 ? 0 : closeDelayMs
        closeAnimation.start()
    }
    /// An icon that crosses the clock has faded out: it comes in at its new
    /// place once the others have made room.
    function crossedOver(key) {
        if (!(key in crossingAt) || crossedOut.indexOf(key) >= 0) return
        crossedOut = crossedOut.concat([key])
        releaseCrossed()
    }
    function releaseCrossed() {
        if (closing || crossedOut.length === 0) return
        const rest = Object.assign({}, crossingAt)
        for (const key of crossedOut) delete rest[key]
        crossedOut = []
        crossingAt = rest
    }
    /// The others are where they belong; an icon that leaves goes on fading.
    function finishClosing() {
        if (!closing) return
        closeAnimation.stop()
        closeT = 1
    }
    /// Everything at once, the leaving and crossing icons too.
    function settleBands() {
        closeAnimation.stop()
        closeT = 1
        leavingAt = {}
        crossingAt = {}
        crossedOut = []
        closeFrom = {}
        reachFrom = { before: 0, after: 0 }
        bandsNow = bandLayout(icons)
        bandsSettled()
    }
    onIconsChanged: closeBands()
    /// Another edge, size or face, or no motion: what was measured is void.
    readonly property string bandMetrics: [vertical, centered, controller.orderDirection, clockLength, buttonSize, iconSize, bandPadding, motionScale > 0].join()
    onBandMetricsChanged: settleBands()
    SequentialAnimation {
        id: closeAnimation
        PauseAnimation { id: closeDelay }
        NumberAnimation { target: root; property: "closeT"; from: 0; to: 1; duration: root.closeMs; easing.type: Easing.InOutCubic }
        // Later: a restart stops it and starts it again in one go.
        onRunningChanged: if (!running) Qt.callLater(root.releaseCrossed)
    }

    /// Rule 4.15 (artbook 5.13, plate p. 92): let go, it glides into the lit
    /// placement in 280 ms.
    readonly property int glideMs: 280 * motionScale
    property bool gliding: false
    Timer { id: glideEnd; interval: Math.max(1, root.glideMs); onTriggered: root.gliding = false }

    // ---- Opening fans (rules 4.2, 4.13 to 4.15) -----------------------------
    // kind: "home" (from the clock), "status" (from a status band), "tray"
    // (the Timepiece pie, from the clock or a tray band) or "app:<id>" (a tray
    // app's own menu, from its icon). `from` is the rectangle it radiates from;
    // `here` opens the home pie here even when tick-tock-home offers it.
    // `given`: a tray app's menu already read (requestMenu), for "app:<id>".
    //
    // By a finger it opens in the touch screen's mode (fanMode()).
    function openFan(kind, held, from, here, given) {
        // A fan radiates from where the clock and bands are drawn: a move
        // still on its way ends first, so the fan never opens at the
        // destination while the clock is drawn elsewhere (the audit of
        // 2026-12-13).
        if (poseAnimation.running) poseAnimation.complete()
        finishClosing()
        fanOpening(kind)
        // The home pie and the Timepiece pie ("tray") radiate from the clock,
        // whatever asked for them (rule 4.15).
        const clockPie = kind === "home" || kind === "tray"
        const r = clockPie ? clockRect : from || (kind === "status" ? statusBandRect : clockRect)
        const fromClock = r === clockRect || (r.x === clockRect.x && r.y === clockRect.y && r.width === clockRect.width)
        // 1. tick-tock-home's menu, drawn here (decision 42).
        let homeJson = ""
        if (kind === "home" && !here && home && home.menuAvailable) homeJson = home.menu()
        if (kind === "home") homeSource = homeJson ? "tick-tock-home" : "placeholder"
        // 2. tick-tock-home's own pie, anchored at the clock. The anchor is
        // the direction the fan opens: away from the edge, or on the
        // diagonal away from the corner.
        if (kind === "home" && !here && !homeJson && home && home.available) {
            const h = controller.fanAt(along(r))
            const away = { top: "bottom", bottom: "top", left: "right", right: "left" }
            const anchor = h.corner ? (h.y > height / 2 ? "top" : "bottom") + "-" + (h.x > width / 2 ? "left" : "right")
                                    : away[controller.edge]
            if (home.summon(h.x, h.y, anchor)) {
                homeExternal = true
                return true
            }
        }
        if (kind === "home") homeExternal = false
        const isApp = kind.startsWith("app:")
        // A tray app's menu is read without blocking when the tray offers it
        // (open point 23): its pie opens when the menu arrives (menuReady).
        if (isApp && given === undefined && tray && typeof tray.requestMenu === "function") {
            pendingAppMenu = { kind: kind, held: held, from: r }
            tray.requestMenu(kind.slice(4))
            return true
        }
        pendingAppMenu = null
        // 3. The placeholder home menu.
        let json = kind === "home" ? (homeJson || homeMenu)
                   : kind === "status" ? statusMenuJson()
                   : kind === "tray" ? trayPieMenu
                   : kind.startsWith("list:") ? listMenuJson(kind.slice(5))
                   : kind.startsWith("pad:") ? padMenuJson(kind.slice(4))
                   : kind.startsWith("ind:") ? indicatorMenuJson(kind.slice(4))
                   : isApp && given !== undefined ? given
                   : (tray && isApp ? tray.menuJson(kind.slice(4)) : "")
        const editable = kind === "status" ? "timepiece-status" : kind === "tray" ? "timepiece" : ""
        if (json && editable && formLayouts) json = formLayouts.apply(json, editable)
        if (!json) {
            console.info("Timepiece: nothing to open for", kind)
            return false
        }
        // At this zoom; shifted or flipped if it would be cut off (rule 4.2
        // and the maintainer's decision of 2026-11-30).
        // How many slices it opens with: from a band in a corner, more than
        // a quarter fan gives the engine's minimum slice arc open it as a
        // half fan along the band (LW-11, pie-engine#99's fanFormFor).
        let rootSlices = 0
        try { rootSlices = (JSON.parse(json).menu.items || []).length } catch (e) { rootSlices = 0 }
        const quarterHolds = pie.fanFormFor(rootSlices) === PieController.CornerFan
        const f = controller.fanAt(along(r), fanRadius * fanZoom(kind), quarterHolds, fromClock)
        // A pie opened from the clock has no hub: the clock takes its place,
        // with a dead zone that covers it, so a click on it leaves the fan
        // open (rule 4.2). No rule makes a fan from a band hubless, so it
        // keeps a hub with its title, as plate ct-status draws it
        // (maintainer: rules win, else follow the plate); a tray app's hub
        // names the app and its status (rule 4.14).
        const hubless = !isApp && fromClock
        const dead = !hubless ? -1
                   : fromClock ? clockSize / 2 + (clockSize - pillThickness) / 2 + 2
                   : Math.max(pillThickness, (vertical ? r.height : r.width) / 2) + 4
        openPie = kind
        appMenu = isApp ? json : ""
        handFollowsPointer = false // until the pointer moves in this pie
        // The clock's two pies sit under The Timepiece; every other pie is
        // drawn above it, its hub whole (rules 4.13, 4.14).
        pieAbove = !clockPie
        pieOnTop = pieAbove
        controller.held = true
        unfollowAppMenu() // a pie summoned over an open one closes it silently
        // What it draws dimmed is recorded for the Pies settings preview
        // (LW-40, pie-engine#111) under the id System Settings knows it by:
        // the status menu (root "status") as timepiece-status, the Timepiece
        // pie (root "tray") as timepiece; other menus under their root id,
        // which the engine records only where a descriptor has it. The
        // placeholder home menu never replaces the home pie's record.
        // (An engine before #111 has neither property.)
        if ("pieId" in pie) {
            pie.pieId = editable
            pie.recordDims = !(kind === "home" && !homeJson)
        }
        const mode = fanMode()
        let ok
        if (typeof pie.summonFanJson === "function") {
            ok = pie.summonFanJson(json, f.x, f.y, f.corner ? PieController.CornerFan : PieController.EdgeFan,
                                   f.spanStart, hubless, dead, mode, kind === "home", held, fanZoomKey(kind),
                                   // A fan from the clock (rule 4.2): its slices reach in
                                   // under the clock at any pie zoom (pie-engine#64; an
                                   // older engine ignores this and uses `dead`). The
                                   // dead zone reaches the clock's far edge from the
                                   // apex, which sits off the clock's centre: all of
                                   // the clock stays dead.
                                   hubless ? Math.hypot(f.x - clockRect.x - clockRect.width / 2, f.y - clockRect.y - clockRect.height / 2)
                                             + clockSize / 2 : -1,
                                   true,
                                   // Its submenus open as whole pies clear of all of
                                   // The Timepiece, band and clock (LW-70,
                                   // pie-engine#102), never over the band.
                                   hostRect)
        } else {
            // FALLBACK for an engine without the anchored fan: an edge fan
            // with a hub, placed by the engine's edge rule.
            ok = pie.summonJson(json, f.x, f.y, mode, kind === "home", held)
        }
        if (ok) fansOpened++
        if (ok && isApp && tray && typeof tray.followMenu === "function" && typeof pie.setItem === "function") tray.followMenu(kind.slice(4))
        if (!ok) {
            console.warn("Timepiece: the", kind, "pie was refused:", pie.lastError)
            openPie = ""
            controller.held = false
        }
        return ok
    }
    /// The mode a fan opens in. By a finger, the touch screen's in the input
    /// matrix: child rings on a PC handheld, a node chain elsewhere. By
    /// anything else, or with an input module that does not say, the node
    /// chain; the input layer changes it when another input goes on with it.
    function fanMode() {
        const mode = typeof input.modeFor === "function" ? input.modeFor("touch-screen") : -1
        if (mode !== PieController.ChildRing) return PieController.NodeChain
        if (reopenMode >= 0) return reopenMode
        if (!finger.byFinger) return PieController.NodeChain
        // The press stays with what it opened the fan from, so the input
        // layer does not see the finger: the pie is told here. And a mouse
        // left alone under it says nothing until it moves.
        if ("input" in pie) pie.input = "touch"
        if (typeof input.openedByKey === "function") input.openedByKey()
        return mode
    }
    /// A fan nobody pressed for: a shortcut, a call over D-Bus, a screen reader.
    function openFanUnpressed(kind) {
        finger.forget()
        return openFan(kind, false)
    }
    function closePie() { if (pie.open) pie.dismiss() }
    /// The open tray app's pie is gone: the host stops reading its menu.
    function unfollowAppMenu() { if (tray && typeof tray.unfollowMenu === "function") tray.unfollowMenu() }
    /// The open tray app's menu document.
    property string appMenu: ""
    /// The open tray menu has more than eight entries: the common ones are on
    /// its pie and again in More (rule 2.21). A switch flipped in one place
    /// shows its new state in the other.
    function showSwitchEverywhere(path, args, checked) {
        if (!appMenu) return
        const same = a => Object.keys(a).length === Object.keys(args).length && Object.keys(a).every(k => a[k] === args[k])
        const walk = (items, at) => {
            for (const item of items || []) {
                const here = at.concat([item.id])
                if (item.control && item.control.type === "flip" && item.action && same(item.action.args || {}) && here.join("/") !== path.join("/"))
                    pie.setChecked(here, checked)
                walk(item.items, here)
            }
        }
        walk(JSON.parse(appMenu).menu.items, [])
    }
    /// A tray app's menu being read (open point 23): { kind, held, from }.
    property var pendingAppMenu: null
    /// A tray icon is held down: a menu that arrives before the release
    /// opens held, so press, drag and release still chooses. (A finger whose
    /// hold asked for the menu is `finger.taken` instead.)
    property bool trayIconPressed: false
    Connections {
        target: root.tray
        ignoreUnknownSignals: true
        function onMenuReady(id, json) {
            const p = root.pendingAppMenu
            if (!p || p.kind !== "app:" + id) return
            root.pendingAppMenu = null
            // The person moved on meanwhile: nothing opens over it.
            if (pie.open || root.dragging !== "" || !root.shown) return
            if (!json) {
                console.info("Timepiece: nothing to open for", p.kind)
                return
            }
            root.openFan(p.kind, p.held && (root.trayIconPressed || finger.taken), p.from, false, json)
        }
        // The app changed its menu while its pie is open (rule 2.23): each
        // slice is replaced where it is. The engine keeps the aim, and lets
        // one that is open or being pulled wait.
        function onMenuChanged(id, json, slices) {
            if (!pie.open || root.openPie !== "app:" + id) return
            root.appMenu = json
            for (const slice of slices) pie.setItem(slice.path, slice.item)
        }
    }

    // ---- Dragging (rules 4.15, 4.18) -----------------------------------------
    // The Timepiece: press and hold still on the clock or a band, then drag;
    // the clock follows the pointer, and on release it goes to the nearest
    // placement, which becomes the default (rule 4.15, like Move).
    // Maintainer decision 35 (2026-11-30): a press on the clock opens the
    // home pie (rule 4.2), so a move starts after holding still for 600 ms,
    // the same for touch and pen; the pie that opened on the press closes
    // when the move starts. (Way 2, a modifier and press-drag, is next.)
    // A finger moves it from the clock only: its hold on a band opens what a
    // right-click there opens (rule 2.18; `finger`, below).
    // The look and timings are plate p. 92's (artbook 5.13): the clock's ring
    // fills during the 600 ms hold; while carried the ten placements show as
    // faint dashed outlines (400 × 80 px), the nearest lit amber; let go, it
    // glides there in 280 ms.
    // The bead: click, hold and drag (rule 4.18): pressed and moved past the
    // drag distance it follows the pointer, and on release it settles onto
    // the nearest edge there. A click without a drag still opens it.
    /// "", "timepiece" or "bead": what is being dragged.
    property string dragging: ""
    property int holdMs: GestureValues.timepieceMoveHoldMs
    /// Past this a press is a stroke, with every pointer, pen and finger (the
    /// gesture vocabulary's press and hold).
    readonly property real pressSlop: GestureValues.pressHoldDistance
    property bool pressing: false
    property string pressKind: ""
    property point pressAt
    property point dragAt
    /// Where the clock's center would be let go.
    readonly property point dropClock: Qt.point(controller.clock.x + dragAt.x - pressAt.x, controller.clock.y + dragAt.y - pressAt.y)
    /// While dragging The Timepiece: the placement it would land at.
    readonly property string dropPlacement: dragging === "timepiece" ? controller.placementNear(dropClock.x, dropClock.y) : ""
    /// The body's shift under the pointer; after a drop it glides back to
    /// zero as the body moves to where it landed, so it never jumps.
    /// With the same easing and time as the body's move, the two add up to a
    /// glide from where it was let go to where it lands.
    property real dragShiftX: dragging !== "" ? dragAt.x - pressAt.x : 0
    property real dragShiftY: dragging !== "" ? dragAt.y - pressAt.y : 0
    property bool carrying: false
    Behavior on dragShiftX { enabled: !root.carrying; NumberAnimation { duration: root.moveMs; easing.type: root.moveEasing } }
    Behavior on dragShiftY { enabled: !root.carrying; NumberAnimation { duration: root.moveMs; easing.type: root.moveEasing } }
    /// Moved: the new default placement (dragged), or "bead" with its spot.
    signal dragged(string what, string placement)

    Timer {
        id: holdTimer
        interval: root.holdMs
        onTriggered: root.startMove()
    }
    /// `still`: holding it does not move The Timepiece.
    function pressOn(kind, p, still) {
        pressing = true
        pressKind = kind
        trail = []
        flickMs = 0
        pressAt = p
        dragAt = p
        if (kind === "timepiece" && !still) holdTimer.restart()
    }
    /// The hold ring (plate p. 92): 0 to 1 over the hold, while it runs.
    property real holdProgress: 0
    NumberAnimation on holdProgress {
        running: holdTimer.running
        from: 0; to: 1
        duration: root.holdMs
    }
    /// Maintainer decision 35, way 2: this modifier with a press-drag moves
    /// The Timepiece at once, while a plain press still opens the pie. Meta,
    /// or Alt where KWin's own Meta-drag takes the press (the host decides).
    property int moveModifier: Qt.MetaModifier
    /// A press held the move modifier, so its fan did not open (open point
    /// 45: no pie flashes under a modifier drag). The clock takes the
    /// keyboard on hover, so the press knows the modifier there. If the
    /// press ends without a move, it was a click: this fan opens then.
    /// { kind, from }, or null.
    property var fanOnClick: null
    /// Fans opened so far (tests).
    property int fansOpened: 0
    /// The pointer moved while pressed (with the keyboard modifiers held);
    /// true while something is dragged.
    function pressMoved(p, modifiers) {
        if (!pressing) return false
        dragAt = p
        if (pressKind === "bead") noteTrail(p)
        if (dragging === "" && Math.hypot(p.x - pressAt.x, p.y - pressAt.y) > pressSlop) {
            holdTimer.stop() // moved before the hold: a stroke into the pie
            if (pressKind === "bead") {
                carrying = true
                dragging = "bead"
            } else if (pressKind === "timepiece" && ((modifiers || 0) & moveModifier)) {
                // Read again on the first move: over a band the surface may
                // learn the modifier only once the press's pie gives it the
                // keyboard; then the pie that opened closes.
                startMove(true)
            }
        }
        return dragging !== ""
    }
    /// The release of a press on a band or a status icon that opened a fan
    /// held (LW-12). Moved past the drag distance, it is a stroke and chooses
    /// where it ends. Otherwise it was a click: the fan stays open and
    /// nothing is chosen, even when a slice lies under the press point (in a
    /// corner the fan's apex is away from it). The engine takes a release
    /// with no position as the press's end with nothing chosen.
    function releaseToPie(p) {
        const stroke = Math.hypot(p.x - pressAt.x, p.y - pressAt.y) > pressSlop
        if (stroke) controls.pointerReleased(p.x, p.y)
        else releaseAsClick()
    }
    /// The press ends with nothing chosen and its fan open: the engine's own
    /// way (tick-tock-pie-engine#77); before it, a release with no position.
    function releaseAsClick() {
        if (typeof pie.pointerCancelled === "function") pie.pointerCancelled()
        else controls.pointerReleased(NaN, NaN)
    }
    function startMove(fromPress) {
        if (!pressing || dragging !== "") return
        fanOnClick = null
        closePie()
        controller.held = true // hold still while it is carried
        if (!fromPress) pressAt = dragAt // after a hold, it follows from here
        carrying = true
        dragging = "timepiece"
    }
    /// Esc while The Timepiece is carried: it goes back where it was, and
    /// the screen and the keyboard are given back (TP-02). True when it
    /// cancelled a carry.
    function cancelCarry() {
        if (dragging !== "timepiece") return false
        holdTimer.stop()
        pressing = false
        fanOnClick = null
        gliding = true
        glideEnd.restart()
        carrying = false // the shift glides back to zero: back where it was
        dragging = ""
        controller.held = false
        return true
    }
    // ---- Flicking the bead (rule 4.23) ----------------------------------
    // The threshold is the shared flick speed (px/s). PLACEHOLDER: the
    // friction (px/s²), near a Flickable's.
    readonly property real flickThreshold: GestureValues.flickSpeed
    readonly property real flickDeceleration: 2500
    /// The drag's recent points ({ t, x, y }), for the release velocity.
    property var trail: []
    function noteTrail(p) {
        const t = Date.now()
        trail = trail.filter(s => t - s.t <= 80).concat([{ t: t, x: p.x, y: p.y }])
    }
    /// For tests (SetReleaseVelocity): the next release's velocity instead of
    /// the measured one, which depends on how fast the machine handles the
    /// moves; null: measured.
    property var releaseVelocityOverride: null
    /// px/s over the last 80 ms; zero for a release that was still.
    function releaseVelocity(p) {
        if (releaseVelocityOverride) {
            const v = releaseVelocityOverride
            releaseVelocityOverride = null
            return v
        }
        noteTrail(p)
        const a = trail[0], b = trail[trail.length - 1]
        const dt = (b.t - a.t) / 1000
        return dt < 0.016 ? Qt.point(0, 0) : Qt.point((b.x - a.x) / dt, (b.y - a.y) / dt)
    }
    /// While a flicked bead coasts: how long, in ms.
    property int flickMs: 0
    Timer { id: flickEnd; interval: Math.max(1, root.flickMs); onTriggered: root.flickMs = 0 }
    /// Where a bead let go at `drop` with velocity `v` comes to rest: it
    /// never leaves the screen.
    function flickRest(drop, v) {
        const speed = Math.hypot(v.x, v.y)
        if (speed < flickThreshold) return drop
        const far = speed / (2 * flickDeceleration) // distance / speed
        const half = clockSize / 2
        return Qt.point(Math.max(half, Math.min(width - half, drop.x + v.x * far)),
                        Math.max(half, Math.min(height - half, drop.y + v.y * far)))
    }
    /// The press ended; true when it ended a drag.
    function pressReleased(p) {
        holdTimer.stop()
        if (!pressing) return false
        pressing = false
        dragAt = p
        const what = dragging
        // A press with the move modifier that did not move: a click, so its
        // fan opens as after a click (open point 45).
        const click = fanOnClick
        fanOnClick = null
        if (what === "" && click) {
            openFan(click.kind, false, click.from)
            return true
        }
        if (what === "timepiece") {
            const target = dropPlacement
            gliding = true
            glideEnd.restart()
            carrying = false // the shift now glides back to zero
            dragging = ""
            controller.defaultPlacement = target
            controller.held = false
            dragged("timepiece", target)
        } else if (what === "bead") {
            const velocity = releaseVelocity(p)
            const rest = flickRest(dropClock, velocity)
            // Coasting takes as long as the friction needs; its easing
            // (moveEasing) starts at the release velocity.
            const speed = Math.hypot(velocity.x, velocity.y)
            flickMs = speed < flickThreshold ? 0 : Math.round(speed / flickDeceleration * 1000 * motionScale)
            if (flickMs > 0) flickEnd.restart()
            beadSettling = true
            beadSettle.restart()
            carrying = false
            dragging = ""
            controller.moveBead(rest.x, rest.y)
            dragged("bead", controller.placement)
        }
        return what !== ""
    }

    // ---- Fingers (rules 2.17, 2.18; the gesture vocabulary) --------------
    // A finger never makes a right-click: holding it still for the shared
    // press and hold opens what a right-click there opens, and the same
    // finger then slides to a slice and lifts to choose it, or lifts where it
    // is and leaves the pie open. One press gives one result: a hold is never
    // also a tap, and a second finger ends the first one's press with none.
    // Not on the clock: its hold moves The Timepiece (startMove).
    property int pressHoldMs: GestureValues.pressHoldMs
    /// What the finger is down on: "" (nothing of The Timepiece's own),
    /// "clock", "bead", "band", "status", "tray", "core", or "over": The
    /// Timepiece, with a pie open.
    property string fingerOn: ""
    /// What its hold does: { kind, from } opens a fan, { list } a status
    /// slice's list, { recall: true } the notifications' history; { move: true }
    /// picks The Timepiece up, as holdTimer does; or null.
    property var fingerHold: null
    /// The input area a pinch of two fingers goes to, or null.
    property var pinchOn: null
    /// The pinch's change in log scale that is not yet a whole zoom notch.
    /// Counted here, because the input area drops its own after a pause
    /// (touchPinch), and two fingers that rest are still in their pinch.
    property real pinchRest: 0
    function pinchBy(change) {
        if (!pinchOn) return
        const notch = Math.log1p(GestureValues.pinchNotch)
        pinchRest += Math.log1p(change)
        const whole = Math.trunc(pinchRest / notch)
        if (whole === 0) return
        pinchRest -= whole * notch
        // A hair over, so that rounding takes none of them away.
        pinchOn.touchPinch(Math.expm1(whole * (notch + 1e-9)))
    }
    /// This press is a finger's, not the mouse's or the pen's (for the
    /// handlers of the MouseAreas, which get all three).
    function byFinger(mouse) { return finger.byFinger && mouse.source !== Qt.MouseEventNotSynthesized }
    function armHold(what, ms) {
        fingerHold = what
        finger.arm(ms)
    }
    /// The finger's press ends with nothing chosen, and a pie it opened goes
    /// (the vocabulary's rule 4).
    function cancelFinger() {
        holdTimer.stop()
        fingerHold = null
        fanOnClick = null
        pendingAppMenu = null
        if (dragging === "timepiece") {
            cancelCarry()
        } else if (dragging === "bead") {
            beadSettling = true
            beadSettle.restart()
            carrying = false // glides back to where it was
            dragging = ""
        }
        pressing = false
        if (fingerOn !== "") closePie()
        fingerOn = ""
    }
    FingerPress {
        id: finger
        objectName: "finger"
        anchors.fill: parent
        z: 4 // over everything; it passes on what it has not taken
        distance: root.pressSlop
        onBegan: {
            root.fingerOn = ""
            root.fingerHold = null
            root.pinchOn = null
            root.pinchRest = 0
        }
        onHeld: {
            const hold = root.fingerHold
            root.fingerHold = null
            if (!hold) return
            if (hold.move) { // the clock keeps the press, and carries on with it
                root.startMove()
                return
            }
            root.pressing = false // before take(), whose cancel would end it as a click or a drop
            root.fanOnClick = null
            take() // whatever it pressed: no tap too
            if (hold.recall) {
                root.recallMenuRequested()
            } else if (hold.list) {
                root.openHeldList(hold.list, true)
            } else {
                root.closePie()
                root.openFan(hold.kind, true, hold.from)
            }
        }
        // The pie the hold opened. A control in its place (the Night light
        // pad) takes the next press, not this one.
        onMoved: (x, y) => { if (pie.open && !controls.controlActive) controls.pointerMoved(x, y) }
        onLifted: (x, y) => {
            if (!pie.open || controls.controlActive) return
            if (strayed) controls.pointerReleased(x, y)
            else root.releaseAsClick()
        }
        onSecondFinger: (first, second) => {
            if (taken) {
                // In the pie its hold opened: the pie stays, and is zoomed.
                root.pendingAppMenu = null
                if (pie.open) root.releaseAsClick()
                root.pinchOn = input
                return
            }
            if (pie.open && root.fingerOn === "") return // the input layer's own two fingers
            // On the bare clock, with either finger or between them (the clock
            // is smaller than two fingertips), they zoom it. Not once the
            // first one has moved on: a stroke, or a carry.
            const middle = Qt.point((first.x + second.x) / 2, (first.y + second.y) / 2)
            const onClock = root.shown && !strayed && root.dragging === "" && root.fingerOn !== "over"
                && [first, second, middle].some(p => root.onClockPlate(p.x, p.y))
            root.cancelFinger()
            take()
            if (onClock) root.pinchOn = clockZoomInput
        }
        onPinched: (change) => root.pinchBy(change)
        onLost: {
            root.fingerHold = null
            if (taken) {
                root.pendingAppMenu = null
                if (pie.open && !controls.controlActive) root.releaseAsClick()
            } else if (root.fingerOn !== "") {
                root.cancelFinger()
            }
        }
    }

    // What The Timepiece runs itself; everything is also reported (activated).
    function runAction(pieName, path, actionType, args, checked) {
        if (pieName === "home" && homeSource === "tick-tock-home" && home) {
            home.activate(path.join("/")) // tick-tock-home runs its own leaves
            activated(pieName, path, actionType, args)
            return
        }
        if (actionType === "timepiece.move") {
            controller.defaultPlacement = args.placement // rule 4.15: Move
        } else if (actionType === "timepiece.size") {
            size = args.size
        } else if (actionType === "timepiece.order") {
            moveIcon(args.icon, Number(args.by))
        } else if (actionType === "timepiece.face") {
            face = args.face // rule 4.3
        } else if (actionType === "timepiece.always-show") {
            const on = checked === undefined ? alwaysShown.indexOf(args.icon) < 0 : checked
            const rest = alwaysShown.filter(x => x !== args.icon)
            alwaysShown = on ? rest.concat([args.icon]) : rest
        } else if (actionType === "timepiece.notification-settings") {
            notificationSettingsRequested()
        } else if (actionType === "timepiece.settings") {
            settingsRequested(args.page)
        } else if (actionType === "timepiece.output" && audio) {
            audio.setOutput(args.name)
        } else if (actionType === "devices.open" && devices) {
            devices.open(args.id)
        } else if (actionType === "devices.mount" && devices) {
            devices.mount(args.id)
        } else if (actionType === "devices.unmount" && devices) {
            devices.unmount(args.id)
        } else if (actionType === "devices.remove" && devices) {
            devices.safelyRemove(args.id)
        } else if (actionType === "timepiece.layout" && keyboardLayouts) {
            keyboardLayouts.setLayout(Number(args.index)) // menu arguments are strings
        } else if (actionType === "timepiece.hotspot-details") {
            hotspotDetailsRequested()
        } else if (actionType === "timepiece.vpn-connect" && network) {
            network.activate(args.path)
        } else if (actionType === "timepiece.keyboard-show" && onScreenKeyboard) {
            // The app keeps the keyboard that Show gives it back: should the
            // pointer rest on the clock or a status band as the pie closes,
            // they would take it again at once, and KWin drops the request
            // when the focus moves on. They take it again once the pointer
            // has left them and comes back, as after any focus loss.
            clockKeyboardRevoked = true
            onScreenKeyboard.show()
        } else if (actionType === "timepiece.keyboard-hide" && onScreenKeyboard) {
            onScreenKeyboard.hide()
        } else if (actionType === "timepiece.keyboard-mode" && onScreenKeyboard) {
            onScreenKeyboard.setMode(Number(args.mode)) // menu arguments are strings
        } else if (actionType === "timepiece.display-mode" && display) {
            display.setMode(args.mode)
        } else if (actionType === "timepiece.rotation-lock" && display) {
            display.setRotationLocked(!display.rotationLocked)
        } else if (actionType === "timepiece.print-cancel" && printJobs) {
            printJobs.cancel(Number(args.id), args.printer) // menu arguments are strings
        } else if (actionType === "timepiece.vault-open" && vaults) {
            vaults.open(args.device)
        } else if (actionType === "timepiece.vault-lock" && vaults) {
            vaults.lock(args.device)
        } else if (actionType === "timepiece.vault-lock-all" && vaults) {
            vaults.lockAll()
        } else if (actionType === "timepiece.vault-files" && vaults) {
            vaults.showInFileManager(args.device)
        } else if (actionType === "timepiece.vpn-disconnect" && network) {
            network.disconnectVpn()
        } else if (actionType === "timepiece.configure") {
            configureRequested() // rule 4.15: Configure…
        } else if (actionType === "wifi.connect" && network) {
            network.connectTo(args.ssid)
        } else if (actionType === "bluetooth.device" && bluetooth) {
            bluetooth.toggleDevice(args.path)
        } else if (actionType === "tray.activate" && tray) {
            const r = iconRect(args.item)
            const g = mapToGlobal(r.x + r.width / 2, r.y + r.height / 2)
            tray.activate(args.item, Math.round(g.x), Math.round(g.y))
            trayActivated(args.item)
        } else if (actionType === "timepiece.power-profile" && power) {
            power.setProfile(args.profile) // rule 4.13: Battery's power profiles
        } else if (actionType === "tray.menu" && tray) {
            // `id` from the own reader, `ref` from tick-tock-context-pies' translator.
            tray.menuEvent(args.item, parseInt(args.id !== undefined ? args.id : args.ref))
        }
        activated(pieName, path, actionType, args)
    }

    PieController {
        id: pie
        screen: Qt.rect(0, 0, root.width, root.height)
        onClosed: (reason) => {
            const was = root.openPie
            root.openPie = ""
            root.unfollowAppMenu()
            root.controller.held = false
            if (root.backToStatus !== "" && reason === PieController.Cancelled && (was.startsWith("list:") || was.startsWith("pad:")))
                Qt.callLater(root.returnToStatus)
            else if (reason !== PieController.Dismissed)
                root.backToStatus = ""
        }
        onActivated: (path, actionType, args) => root.runAction(root.openPie, path, actionType, args)
        // Flip slices (rule 2.26): Always show in the Timepiece pie, check items in a tray app's menu.
        onToggled: (path, checked, binding, actionType, args) => {
            root.runAction(root.openPie, path, actionType, args, checked)
            if (root.openPie.startsWith("app:")) {
                root.showSwitchEverywhere(path, args, checked)
                if (root.tray && typeof root.tray.menuSwitched === "function") root.tray.menuSwitched(args, checked)
            }
        }
    }

    // A deliberate click on the hub of a status, indicator, Timepiece or tray
    // app pie leads home: the home pie opens from the clock (LW-14). With
    // tick-tock-pie-engine#80 the hub offers Home only where a host handles
    // this; before it, the hub offered Home and the click did nothing here.
    Connections {
        target: pie
        function onHomeRequested(x, y) {
            if (root.openPie === "home") return
            pie.dismiss()
            Qt.callLater(root.openFan, "home", false)
        }
    }

    // tick-tock-controls between the input and the pie: the dial opens in the
    // pie's place and runs its own input until a selection or Back (rule 2.7),
    // and flip slices stay in step with their bindings (rule 2.12).
    ControlHost {
        id: controls
        pie: pie
        bindings: root.bindings || []
    }

    // The clock's pies sit under The Timepiece, their slices reaching behind
    // the clock (rule 4.2); other pies sit above all of it. It keeps its place
    // while the pie closes.
    property bool pieAbove: false
    /// The pie is drawn over The Timepiece: a band's pie always; a clock's
    /// pie once a submenu is open, as its child rings would otherwise lie
    /// under the bands and the clock (LW-70). It keeps its place while the
    /// pie closes.
    property bool pieOnTop: false
    readonly property bool pieWantsTop: pieAbove || (pie.open && pie.levels.length > 1)
    onPieWantsTopChanged: if (pie.open || pieWantsTop) pieOnTop = pieWantsTop
    /// Whether the open pie, drawn above, covers this spot: nothing of The
    /// Timepiece under it takes a click.
    function pieCovers(x, y) {
        if (!pie.open || !pieOnTop) return false
        return pie.levels.some(l => {
            const d = Math.hypot(x - l.x, y - l.y)
            const turn = ((Math.atan2(x - l.x, l.y - y) * 180 / Math.PI - l.spanStart) % 360 + 360) % 360
            return !l.hidden && (d <= l.hubRadius || (d <= l.radius && turn <= l.span))
        })
    }
    PieView {
        id: pieView
        anchors.fill: parent
        controller: pie
        // motionScale is left alone: the engine's default follows the pies'
        // own speed setting ([Pie] keys, else the global animation speed) from
        // tick-tock-pie-engine#36, and is 1 before it. Only motionOverride
        // (the tests' --motion) sets it; never -1, which an engine from
        // before #36 would take as a scale.
        look: ActiveTheme.look // the active theme draws the pies (tick-tock-themes)
        z: root.pieOnTop ? 1.45 : 0 // over the body (1) and its hold ring, under a control
    }

    // ---- The Timepiece itself ---------------------------------------------
    Item {
        id: body
        anchors.fill: parent
        z: 1
        transform: [
            Rotation { origin.x: root.controller.clock.x; origin.y: root.controller.clock.y; angle: root.turnAngle },
            Translate { x: root.turnShiftX + root.turnKeep.x + root.dragShiftX; y: root.turnShiftY + root.turnKeep.y + root.dragShiftY }
        ]
        // Going behind a fullscreen app is a fade of the whole Timepiece
        // (maintainer, 2026-12-04); the host unmaps when it ends (gone).
        objectName: "body"
        opacity: behindFade * root.entrance
        // The fade into and out of behind (no timing in the studies:
        // PLACEHOLDER, as the bead's fold, foldMs).
        property real behindFade: root.presence === "behind" ? 0 : 1
        Behavior on behindFade { NumberAnimation { duration: root.foldMs; easing.type: Easing.InOutCubic } }

        // The pills (rules 4.6, 4.7; plates pp. 87, 92, 103): two outer bands,
        // dark, as long as what they hold, with a round outer end (the
        // maintainer, 2026-12-12, over the plates' angled end) and the
        // clock's ticks along the edge that faces into the screen; they run
        // on under the core to the clock, so the pills are unbroken behind
        // the face. Over them, the core pill: raised and lighter, with
        // round ends (maintainer decision), holding the recall and overview buttons, the clock
        // in its middle when centered and at its end when aligned.
        // Each is drawn along a horizontal axis and turned for a side edge.
        function axisStart(r) { return root.vertical ? r.y : r.x }
        function axisEnd(r) { return root.vertical ? r.y + r.height : r.x + r.width }
        readonly property real clockAt: root.vertical ? root.drawnClock[1] : root.drawnClock[0]
        readonly property real crossAt: root.vertical ? root.drawnClock[0] : root.drawnClock[1]
        // The ticks run along the side that faces into the screen (plates:
        // the upper edge for a bottom placement). Rotated a quarter turn, a
        // side edge's inward side is local top on the left edge and local
        // bottom on the right one.
        readonly property bool ticksBelow: root.controller.edge === "top" || root.controller.edge === "right"
        /// Where a pill from `lo` to `hi` along the axis, `thick` across, is
        /// put: drawn horizontally, turned a quarter (local +x down) on a side edge.
        /// At rest its edges are on whole device pixels (TP-01), so a straight edge
        /// and the 1 px rim are one crisp row; on the way to a pose it is not
        /// rounded, which would judder. `thick` is whole device pixels (pillDrawThickness,
        /// coreDrawThickness). Turned a quarter about its centre, the item's
        /// own rectangle may be on half pixels; its drawn edges are not.
        function pillRect(lo, hi, thick) {
            const snap = !root.morphing && root.arrivalCore >= 1
            const along = root.vertical ? root.ratioY : root.ratioX
            const across = root.vertical ? root.ratioX : root.ratioY
            const a = snap ? root.snapTo(lo, along) : lo
            const b = Math.max(a, snap ? root.snapTo(hi, along) : hi)
            const c = snap ? root.snapTo(crossAt - thick / 2, across) : crossAt - thick / 2
            const w = b - a
            return root.vertical ? Qt.rect(c + thick / 2 - w / 2, (a + b) / 2 - thick / 2, w, thick)
                                 : Qt.rect(a, c, w, thick)
        }

        Repeater {
            model: [{ key: "before" }, { key: "after" }]
            delegate: Item {
                id: bandPill
                required property var modelData
                readonly property rect band: modelData.key === "before" ? root.drawnBefore : root.drawnAfter
                /// An icon has left: still this much longer than it belongs;
                /// one has come: shorter (negative). Not rounded to pixels,
                /// as it moves; the other edges stay.
                readonly property real more: root.closeReach(modelData.key) * root.unfold
                readonly property bool holds: band.width > 0 && band.height > 0
                readonly property bool has: holds || more > 0
                /// Its last icon has left: it goes in under the core pill's end.
                readonly property real gone: body.clockAt + root.bandSide(modelData.key) * root.coreReach * root.unfold
                readonly property real s: holds ? body.axisStart(band) : gone
                readonly property real e: holds ? body.axisEnd(band) : gone
                /// The outer end is the one away from the clock.
                readonly property bool outerAtStart: (s + e) / 2 < body.clockAt
                readonly property rect r: {
                    if (!has) return Qt.rect(0, 0, 0, 0)
                    const p = body.pillRect(outerAtStart ? s : body.clockAt, outerAtStart ? body.clockAt : e, root.pillDrawThickness)
                    if (more === 0) return p
                    const out = outerAtStart ? -more : more // the outer end's way
                    return root.vertical ? Qt.rect(p.x - more / 2, p.y + out / 2, p.width + more, p.height)
                                         : Qt.rect(p.x + (outerAtStart ? out : 0), p.y, p.width + more, p.height)
                }
                /// The round outer end's length: half the thickness, a semicircle.
                readonly property real cap: Math.min(height / 2, width)
                objectName: "bandPill-" + modelData.key
                x: r.x; y: r.y; width: r.width; height: r.height
                rotation: root.vertical ? 90 : 0
                visible: has
                // Arriving, it is there once the halves are home, under them.
                opacity: root.arrivalHalves < 1 ? 0 : root.unfold
                z: 0.1
                Item {
                    anchors.fill: parent
                    // Drawn with its outer end on the right; mirrored when it is on the left.
                    transform: Scale { origin.x: bandPill.width / 2; xScale: bandPill.outerAtStart ? -1 : 1 }
                    // The fill on the pill's own (whole-pixel) bounds, and the
                    // 1 px rim as a separate stroke inset half a pixel inside
                    // it, so the straight edges are one crisp row and the
                    // round end keeps its analytic anti-aliasing (TP-01). One
                    // path for both put the fill's edge on the rim's centre
                    // line: half a pixel, a soft row.
                    Shape {
                        id: bandShape
                        objectName: "bandShape-" + bandPill.modelData.key
                        anchors.fill: parent
                        preferredRendererType: Shape.CurveRenderer
                        onRendererTypeChanged: root.noteBandRenderer(rendererType)
                        Component.onCompleted: root.noteBandRenderer(rendererType)
                        ShapePath {
                            id: bandPath
                            readonly property real w: bandPill.width
                            readonly property real t: bandPill.height
                            readonly property real k: bandPill.cap
                            fillColor: themePalette.window
                            strokeColor: "transparent"
                            strokeWidth: -1
                            startX: 0; startY: 0
                            PathLine { x: bandPath.w - bandPath.k; y: 0 }
                            // A round end, like the core pill's (the
                            // maintainer, 2026-12-12): not angled.
                            PathArc {
                                x: bandPath.w - bandPath.k; y: bandPath.t
                                radiusX: bandPath.k; radiusY: bandPath.t / 2
                                direction: PathArc.Clockwise
                            }
                            PathLine { x: 0; y: bandPath.t }
                        }
                        ShapePath {
                            id: rimPath
                            // The same outline, every side moved in by half
                            // the stroke (one device pixel): the round end's
                            // radii shrink by it.
                            readonly property real h: root.devicePixel / 2
                            readonly property real w: bandPath.w
                            readonly property real t: bandPath.t
                            readonly property real k: Math.max(root.devicePixel, bandPath.k)
                            fillColor: "transparent"
                            strokeColor: root.withAlpha(themePalette.text, 0.14)
                            strokeWidth: root.devicePixel
                            startX: 0; startY: rimPath.h
                            PathLine { x: rimPath.w - rimPath.k; y: rimPath.h }
                            PathArc {
                                x: rimPath.w - rimPath.k; y: rimPath.t - rimPath.h
                                radiusX: rimPath.k - rimPath.h; radiusY: rimPath.t / 2 - rimPath.h
                                direction: PathArc.Clockwise
                            }
                            PathLine { x: 0; y: rimPath.t - rimPath.h }
                        }
                    }
                    // The clock's ticks along the whole inner edge, up to the round end,
                    // counted from the clock outwards, a long one every fifth
                    // (PLACEHOLDER step). A whole-device-pixel step, so the gaps are even.
                    Repeater {
                        id: ticks
                        readonly property real step: Math.max(2, Math.round(6 * root.drawScale * root.devicePixelRatio)) / root.devicePixelRatio
                        readonly property real inset: root.snapPx(2 * root.drawScale)
                        model: Math.max(0, Math.floor((bandPill.width - bandPill.cap - ticks.inset) / step))
                        delegate: Rectangle {
                            required property int index
                            readonly property bool major: index % 5 === 4
                            objectName: "tick"
                            width: root.devicePixel
                            height: root.snapPx((major ? 6 : 3) * root.drawScale)
                            x: root.snapPx(3 * root.drawScale) + index * ticks.step
                            y: body.ticksBelow ? bandPill.height - height - ticks.inset : ticks.inset
                            color: root.withAlpha(themePalette.text, 0.28)
                        }
                    }
                }
            }
        }

        Item {
            id: corePill
            objectName: "corePill"
            readonly property real lo: Math.min(body.axisStart(root.drawn("recall")), body.axisStart(root.drawn("overview")), body.clockAt)
            readonly property real hi: Math.max(body.axisEnd(root.drawn("recall")), body.axisEnd(root.drawn("overview")), body.clockAt)
            readonly property rect r: body.pillRect(lo, hi, root.coreDrawThickness)
            x: r.x; y: r.y; width: r.width; height: r.height
            rotation: root.vertical ? 90 : 0
            visible: root.drawn("recall").width > 0
            opacity: root.unfold * Math.min(1, 2 * root.arrivalCore)
            z: 0.2
            // A true pill with round ends (maintainer decision on the Dell,
            // 2026-11-30, over the plates' pointed ends), raised over the bands.
            Rectangle {
                antialiasing: true
                anchors.fill: parent
                radius: height / 2
                color: root.coreColor
                border.color: root.withAlpha(themePalette.text, 0.14)
                border.width: root.devicePixel
            }
        }

        // The lock screen's halves and its picture, on their way here.
        Repeater {
            model: root.arrivalMoves ? [true, false] : []
            delegate: ArrivalHalf {
                required property bool modelData
                timepiece: root
                low: modelData
                z: 0.15 // over the bands, under the core pill
            }
        }
        Loader {
            active: root.arrivalMoves
            z: 0.55 // over the clock
            sourceComponent: ArrivalPicture { timepiece: root }
        }

        // Bands: status glyphs and tray icons (rule 4.7). PLACEHOLDER glyphs.
        // The model is the two sides only, never the icon lists: a model
        // built from them would destroy and rebuild both bands, and anything
        // in them (a press, a hover, a reference held to them), whenever any
        // status, tray app or visibility rule changes.
        Repeater {
            model: ["before", "after"]
            delegate: Item {
                id: band
                required property string modelData
                readonly property var bandIcons: modelData === "before" ? root.beforeIcons : root.afterIcons
                readonly property rect r: modelData === "before" ? root.drawnBefore : root.drawnAfter
                /// How far its icons are gathered into the clock (1: in place).
                readonly property real gathered: Math.min(1, (root.vertical ? r.height : r.width) / Math.max(1, root.bandLength(bandIcons.length)))
                readonly property bool holdsStatus: root.hasStatus(bandIcons)
                Component.onCompleted: if (modelData === "before") body.beforeBand = band; else body.afterBand = band
                objectName: "band-" + modelData
                // For screen readers (phase 7.1): a group naming what it holds.
                Accessible.role: Accessible.Grouping
                Accessible.name: holdsStatus ? "Status" : "Tray apps"
                z: 0.3 // over the pills
                visible: bandIcons.length > 0
                x: r.x; y: r.y; width: r.width; height: r.height
                opacity: root.unfold * root.arrivalLook
                // A status band takes the keyboard on hover, like the clock
                // (open point 45, maintainer decision 2026-12-01), so a press
                // there knows the move modifier. A handler, so the icons'
                // own hover still works.
                HoverHandler {
                    id: bandHover
                    enabled: band.holdsStatus && band.visible
                    onHoveredChanged: root.statusBandsHovered += hovered ? 1 : -1
                }
                Component.onDestruction: if (bandHover.hovered) root.statusBandsHovered--
                // The band itself: a status band opens the status pie on a click
                // or a right-click (rule 4.13); a band of tray icons only opens
                // the Timepiece pie on a right-click (rule 4.15).
                MouseArea {
                    anchors.fill: parent
                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                    enabled: root.shown
                    onPressed: (mouse) => {
                        root.controller.noteActivity()
                        // A band of tray icons only takes a right-click. A left
                        // press it refuses must not start the hold either: with
                        // no grab, no release would ever end it, and the carry
                        // would keep the whole screen and the keyboard (TP-02).
                        if (!band.holdsStatus && mouse.button === Qt.LeftButton) {
                            mouse.accepted = false
                            return
                        }
                        const r = mapToItem(root, 0, 0, width, height)
                        // A finger's press opens what its hold would: the
                        // status pie, which stays open past the hold.
                        const touch = root.byFinger(mouse)
                        if (touch) root.fingerOn = "band"
                        if (mouse.button === Qt.LeftButton) root.pressOn("timepiece", mapToItem(root, mouse.x, mouse.y), touch)
                        if (band.holdsStatus && mouse.button === Qt.LeftButton && (mouse.modifiers & root.moveModifier)) {
                            root.fanOnClick = { kind: "status", from: r } // a move, or a click (open point 45)
                        } else if (band.holdsStatus) {
                            root.openFan("status", mouse.button === Qt.LeftButton, r)
                        } else {
                            root.openFan("tray", false)
                        }
                    }
                    onPositionChanged: (mouse) => {
                        const p = mapToItem(root, mouse.x, mouse.y)
                        if (!root.pressMoved(p, mouse.modifiers) && pie.open) controls.pointerMoved(p.x, p.y)
                    }
                    onReleased: (mouse) => {
                        const p = mapToItem(root, mouse.x, mouse.y)
                        if (mouse.button === Qt.LeftButton && root.pressReleased(p)) return
                        if (pie.open && mouse.button === Qt.LeftButton) root.releaseToPie(p)
                    }
                    onCanceled: root.pressReleased(root.dragAt)
                }
            }
        }

        // The icons, one set for both bands, kept by key (BandIconModel): a
        // change to one, or one that comes or goes, leaves the others' items,
        // their hover and their animations alone. Centered, the icons are
        // split evenly (rule 4.8), so one that goes can send another across
        // the clock: it only moves to the other band, it is not a new one.
        // One that has left keeps its item until it has faded.
        property Item beforeBand: null
        property Item afterBand: null
        /// The icons of the start are there: those created after it arrive.
        property bool iconsShown: false
        Component.onCompleted: Qt.callLater(() => { iconsShown = true })
        /// Each icon's number in the list, by key: the rows also hold the
        /// icons that are leaving.
        readonly property var iconOrder: {
            const order = {}
            root.icons.forEach((icon, i) => order[icon.key] = i)
            return order
        }
        BandIconModel {
            id: bandIconModel
            keepsLeaving: root.motionScale > 0 && root.shown
            items: root.icons
        }
        /// Icons that have faded out, by key. Their rows go, unless they are
        /// back meanwhile.
        property var fadedIcons: []
        function dropFaded() {
            const rest = Object.assign({}, root.leavingAt)
            for (const key of fadedIcons) {
                bandIconModel.drop(key)
                delete rest[key]
            }
            fadedIcons = []
            root.leavingAt = rest
        }
        // Icons that are leaving, over the pills as in their band.
        Item {
            id: leavingIcons
            objectName: "leavingIcons"
            anchors.fill: parent
            z: 0.29
            opacity: root.unfold * root.arrivalLook
        }
        Repeater {
            model: bandIconModel
            delegate: Item {
                id: slot
                required property var entry
                required property int index
                required property bool leaving
                /// On its way to the other band: fading out where it was.
                readonly property bool crossing: entry.key in root.crossingAt
                /// Drawn over the pills, out of its band: leaving or crossing.
                readonly property bool away: leaving || crossing
                readonly property int order: body.iconOrder[entry.key] ?? 0
                readonly property bool before: order < root.splitAt
                readonly property Item band: before ? body.beforeBand : body.afterBand
                readonly property int place: before ? order : order - root.splitAt
                readonly property int places: before ? root.splitAt : root.icons.length - root.splitAt
                readonly property real gathered: band && !away ? band.gathered : root.unfold
                /// Its middle in what it is drawn in: its band, or, leaving or
                /// crossing, the whole body.
                readonly property point middle: {
                    if (!band) return Qt.point(0, 0)
                    const size = root.iconSize, thick = root.vertical ? band.width : band.height
                    let along = 0, across = root.half(away ? root.pillThickness : thick) - root.half(size) + size / 2
                    if (away) {
                        along = body.clockAt + ((leaving ? root.leavingAt[entry.key] : root.crossingAt[entry.key]) ?? 0) * gathered
                        across += body.crossAt - root.pillThickness / 2
                    } else {
                        along = root.iconAlong(root.vertical ? band.height : band.width, places, place, gathered)
                                + root.closeShift(entry.key) * gathered
                    }
                    return root.vertical ? Qt.point(across, along) : Qt.point(along, across)
                }
                // Out as it leaves or crosses, in again from where it is.
                onAwayChanged: fade.restartTo(away ? 0 : 1, 0)
                // Settled (another edge, no motion): there at once.
                Connections {
                    target: root
                    function onBandsSettled() {
                        if (slot.away) return
                        fade.stop()
                        icon.opacity = 1
                    }
                }
                Item {
                    id: icon
                    readonly property var entry: slot.entry
                    objectName: "icon-" + entry.id
                    // Drawn in its band (its place, its hover and, for screen
                    // readers, its group), and in the band's order there.
                    parent: slot.away ? leavingIcons : slot.band || slot
                    z: slot.index / 1000
                    x: slot.middle.x - width / 2; y: slot.middle.y - height / 2
                    scale: slot.gathered
                    // With nothing to measure it by (the layout changed), gone at once.
                    visible: !slot.leaving || entry.key in root.leavingAt
                    // A status icon reads its state; a tray app says when it needs attention.
                    Accessible.ignored: slot.leaving // gone, for a screen reader
                    Accessible.role: Accessible.Button
                    Accessible.name: entry.label
                    Accessible.description: entry.kind === "status" ? root.indicatorState(entry.id)
                                            : entry.attention ? "Needs attention" : ""
                    // A screen reader's press does what a click does (TP-15).
                    Accessible.onPressAction: root.pressIcon(entry)
                    rotation: -root.turnAngle // upright while the pills turn
                    // One that leaves fades out where it was (motion study 5
                    // of 2026-12-16). One that comes while the bands are
                    // shown fades in, in the gap the others make, from
                    // closeDelayMs on, as a leave in reverse; one that
                    // crosses the clock fades out and in again (the
                    // maintainer, 2026-12-17, round 33; the times are those
                    // of the leave). From where it is: one that comes back
                    // while it fades lights up again. The others stay as
                    // they are.
                    SequentialAnimation {
                        id: fade
                        function restartTo(opacity, wait) {
                            stop()
                            fadeWait.duration = wait
                            fadeTo.to = opacity
                            start()
                        }
                        PauseAnimation { id: fadeWait }
                        NumberAnimation { id: fadeTo; target: icon; property: "opacity"; duration: root.iconFadeMs }
                        // Later: its row holds this very animation.
                        onFinished: {
                            if (slot.crossing && fadeTo.to === 0) root.crossedOver(slot.entry.key)
                            if (!slot.leaving) return
                            body.fadedIcons.push(slot.entry.key)
                            Qt.callLater(body.dropFaded)
                        }
                    }
                    Component.onCompleted: if (body.iconsShown) { opacity = 0; fade.restartTo(1, root.closeDelayMs) }
                    width: root.iconSize; height: root.iconSize
                    // In use (the microphone, rule 4.12): an amber disc
                    // under a dark glyph (plate p. 103).
                    Rectangle {
                        antialiasing: true
                        objectName: "live"
                        visible: !!icon.entry.live
                        anchors.centerIn: parent
                        width: root.iconSize; height: root.iconSize; radius: width / 2
                        color: root.attentionAmber
                    }
                    Image {
                        smooth: true; mipmap: true
                        id: image
                        anchors.centerIn: parent
                        width: root.pictureSize; height: width
                        sourceSize: Qt.size(width, height)
                        // The host provides "image://icon/<name>" (the icon theme).
                        source: icon.entry.icon && !themed.valid ? "image://icon/" + icon.entry.icon : ""
                        visible: status === Image.Ready
                    }
                    // An icon the app names, not one it draws itself: the theme's
                    // own for the app where it has one (Ember's app icons).
                    ThemeIcon {
                        id: themed
                        anchors.centerIn: parent
                        width: root.pictureSize; height: width
                        name: root.ownPicture(icon.entry.icon) ? "" : (icon.entry.icon || "")
                        color: icon.entry.live ? themePalette.highlightedText : themePalette.windowText
                        visible: valid
                    }
                    // The artbook's line icons (tick-tock-themes' tt-<key>).
                    ThemeIcon {
                        id: line
                        anchors.centerIn: parent
                        objectName: "glyph"
                        width: root.glyphSize; height: width
                        name: root.bandIcon(icon.entry)
                        color: icon.entry.live ? themePalette.highlightedText : themePalette.windowText
                        visible: !image.visible && !themed.visible && name !== "" && valid
                    }
                    Text {
                        renderType: Text.QtRendering // distance-field, gray in the host: no colour fringes (TP-13)
                        anchors.centerIn: parent
                        visible: !image.visible && !themed.visible && !line.visible
                        text: icon.entry.glyph
                        color: icon.entry.live ? themePalette.highlightedText : themePalette.windowText
                        font.pixelSize: Math.round(14 * root.drawScale)
                    }
                    // A tray app asking for attention: its icon with an amber dot (rule 4.12).
                    Rectangle {
                        antialiasing: true
                        visible: icon.entry.attention
                        width: 7 * root.drawScale; height: width; radius: width / 2
                        anchors.right: parent.right; anchors.top: parent.top
                        anchors.margins: 2
                        color: root.attentionAmber
                    }
                    // Hovering a tray icon lights an amber outline round it
                    // (motion study "A tray app's pie": 120 ms, shown doubled);
                    // a status icon too (the maintainer, 2026-12-18).
                    HoverOutline {
                        timepiece: root
                        lit: iconArea.containsMouse || statusArea.containsMouse
                    }
                    // A status icon names itself and its state (the
                    // maintainer, 2026-12-18), drawn over the bands.
                    HoverHint {
                        id: iconHint
                        objectName: "iconHint-" + icon.entry.id
                        parent: hintLayer
                        timepiece: root
                        over: statusArea.containsMouse && !pie.open && !root.folded && root.dragging === ""
                        onOverChanged: if (over) target = icon.mapToItem(hintLayer, 0, 0, icon.width, icon.height)
                        bounds: Qt.rect(0, 0, hintLayer.width, hintLayer.height)
                        text: root.statusHint(icon.entry.id)
                    }
                    // The number of connected Bluetooth devices.
                    Text {
                        renderType: Text.QtRendering // distance-field, gray in the host: no colour fringes (TP-13)
                        objectName: "count"
                        visible: icon.entry.id === "bluetooth" && !!root.bluetooth && root.bluetooth.powered && root.bluetooth.connected.length > 0
                        anchors.right: parent.right; anchors.bottom: parent.bottom
                        text: visible ? root.bluetooth.connected.length : ""
                        color: root.attentionAmber
                        font.pixelSize: Math.round(10 * root.drawScale); font.bold: true
                    }
                    // An indicator opens its own pie (openIndicator); a
                    // press with the move modifier still moves.
                    MouseArea {
                        id: statusArea
                        anchors.fill: parent
                        enabled: icon.entry.kind === "status" && root.shown && !slot.away
                        hoverEnabled: true
                        readonly property bool level: icon.entry.id === "volume" || icon.entry.id === "microphone"
                        acceptedButtons: level ? Qt.LeftButton | Qt.MiddleButton : Qt.LeftButton
                        onWheel: (wheel) => {
                            wheel.accepted = level && root.scrollLevel(icon.entry.id, wheel.angleDelta.x, wheel.angleDelta.y, wheel.inverted)
                        }
                        onPressed: (mouse) => {
                            root.controller.noteActivity()
                            iconHint.dismiss()
                            if (mouse.button === Qt.MiddleButton) {
                                root.toggleMute(icon.entry.id)
                                return
                            }
                            root.finishClosing() // its pie opens from where it belongs
                            const r = mapToItem(root, 0, 0, width, height)
                            const id = icon.entry.id
                            const touch = root.byFinger(mouse)
                            root.pressOn("timepiece", mapToItem(root, mouse.x, mouse.y), touch)
                            if (touch) {
                                // As a right-click, which the band below takes.
                                root.fingerOn = "status"
                                root.armHold({ kind: "status", from: root.statusBandRect }, root.pressHoldMs)
                            }
                            if (mouse.modifiers & root.moveModifier) root.fanOnClick = { kind: "ind:" + id, from: r }
                            else root.openIndicator(id, true, r)
                        }
                        onPositionChanged: (mouse) => {
                            const p = mapToItem(root, mouse.x, mouse.y)
                            if (!root.pressMoved(p, mouse.modifiers) && pie.open) controls.pointerMoved(p.x, p.y)
                        }
                        onReleased: (mouse) => {
                            if (mouse.button === Qt.MiddleButton) return
                            const p = mapToItem(root, mouse.x, mouse.y)
                            if (root.pressReleased(p)) return
                            if (pie.open) root.releaseToPie(p)
                        }
                        onCanceled: root.pressReleased(root.dragAt)
                    }
                    // Tray apps (rule 4.14): a click activates the app; a
                    // right-click, or a finger held on it, opens its own menu
                    // as a fan from the icon. So a finger activates as it
                    // lifts, where the mouse does on the press.
                    MouseArea {
                        id: iconArea
                        anchors.fill: parent
                        enabled: icon.entry.kind === "tray" && root.shown && !slot.away
                        hoverEnabled: true
                        acceptedButtons: Qt.LeftButton | Qt.RightButton
                        function activate(mouse) {
                            if (!root.tray) return
                            const g = mapToGlobal(mouse.x, mouse.y)
                            root.tray.activate(icon.entry.id, Math.round(g.x), Math.round(g.y))
                            root.trayActivated(icon.entry.id)
                        }
                        onPressed: (mouse) => {
                            root.controller.noteActivity()
                            root.finishClosing()
                            const r = mapToItem(root, 0, 0, width, height)
                            const touch = root.byFinger(mouse)
                            if (touch) {
                                root.fingerOn = "tray"
                                root.pressAt = mapToItem(root, mouse.x, mouse.y)
                            }
                            if (mouse.button === Qt.RightButton || icon.entry.itemIsMenu) {
                                root.openFan("app:" + icon.entry.id, mouse.button === Qt.RightButton || touch, r)
                            } else if (touch) {
                                root.armHold({ kind: "app:" + icon.entry.id, from: r }, root.pressHoldMs)
                            } else {
                                activate(mouse)
                            }
                        }
                        onPressedChanged: root.trayIconPressed = pressed
                        onPositionChanged: (mouse) => { if (pie.open) { const p = mapToItem(root, mouse.x, mouse.y); controls.pointerMoved(p.x, p.y) } }
                        onReleased: (mouse) => {
                            const p = mapToItem(root, mouse.x, mouse.y)
                            if (root.byFinger(mouse)) {
                                if (pie.open) root.releaseToPie(p)
                                else if (!icon.entry.itemIsMenu && !finger.strayed) activate(mouse)
                            } else if (pie.open && mouse.button === Qt.RightButton) {
                                controls.pointerReleased(p.x, p.y)
                            }
                        }
                    }
                }
            }
        }

        // The core: notification recall and window overview (rule 4.7).
        // PLACEHOLDER look. The overview button opens tick-tock-windows'
        // overview; lit (amber ring) while it is open, dimmed without it.
        Repeater {
            model: ["recall", "overview"]
            delegate: Item {
                id: coreButton
                required property string modelData
                readonly property bool isRecall: modelData === "recall"
                readonly property rect r: root.drawn(modelData)
                objectName: "core-" + modelData
                Accessible.role: Accessible.Button
                Accessible.name: isRecall ? "Notifications" : "Window overview"
                Accessible.description: isRecall ? (root.recallCount > 0 ? root.recallCount + " waiting" : "None waiting")
                                                 : (root.overviewAvailable ? "" : "Not available")
                Accessible.onPressAction: root.pressCore(modelData) // as a click (TP-15)
                rotation: -root.turnAngle
                z: 0.4 // on the core pill
                x: r.x + r.width / 2 - width / 2; y: r.y + r.height / 2 - height / 2
                width: root.buttonSize; height: root.buttonSize
                scale: Math.min(1, r.width / root.buttonSize)
                // PLACEHOLDER dimming of an overview button with no overview.
                opacity: root.unfold * root.arrivalCore * (!isRecall && !root.overviewAvailable ? 0.4 : 1)
                // The overview button wears an amber ring while the overview is
                // open. Recall has none, only its amber count (rule 6.3; the
                // plate keeps a ring for the notification bead).
                Rectangle {
                    antialiasing: true
                    objectName: "coreRing"
                    // Inside the core pill: about half the clock across (plates).
                    anchors.centerIn: parent
                    width: root.coreThickness - 6 * root.drawScale; height: width
                    radius: width / 2
                    color: "transparent"
                    border.color: root.amber
                    border.width: 2
                    visible: !coreButton.isRecall && root.overviewLit
                }
                // The artbook's icons (ct-anatomy): a speech bubble for recall,
                // three windows for the overview (themes' tt-expose); the waiting count is a badge.
                ThemeIcon {
                    id: coreIcon
                    anchors.centerIn: parent
                    width: 14 * root.drawScale; height: width
                    name: coreButton.isRecall ? "tt-messages" : "tt-expose"
                    color: themePalette.windowText
                    visible: valid
                }
                Text {
                    renderType: Text.QtRendering // distance-field, gray in the host: no colour fringes (TP-13)
                    anchors.centerIn: parent
                    visible: !coreIcon.visible
                    text: coreButton.isRecall ? "R" : "O"
                    color: themePalette.windowText
                    font.pixelSize: Math.round(13 * root.drawScale)
                }
                Rectangle {
                    antialiasing: true
                    objectName: "recallBadge"
                    visible: coreButton.isRecall && root.recallCount > 0
                    height: 12 * root.drawScale; width: Math.max(height, count.implicitWidth + 5 * root.drawScale)
                    radius: height / 2
                    anchors.right: parent.right; anchors.top: parent.top
                    color: root.attentionAmber
                    Text {
                        renderType: Text.QtRendering // distance-field, gray in the host: no colour fringes (TP-13)
                        id: count
                        anchors.centerIn: parent
                        text: root.recallCount
                        color: themePalette.highlightedText
                        font.pixelSize: Math.round(9 * root.drawScale)
                        font.bold: true
                    }
                }
                // Lit and named under the pointer, as the icons in the bands
                // (the maintainer, 2026-12-18).
                HoverOutline {
                    timepiece: root
                    lit: coreArea.containsMouse
                    // Inside the core pill, as the overview's own ring.
                    anchors.fill: undefined
                    anchors.centerIn: parent
                    width: root.coreThickness - 6 * root.drawScale; height: width
                }
                HoverHint {
                    id: coreHint
                    objectName: "coreHint-" + coreButton.modelData
                    parent: hintLayer
                    timepiece: root
                    over: coreArea.containsMouse && !pie.open && !root.folded && root.dragging === ""
                    onOverChanged: if (over) target = coreButton.mapToItem(hintLayer, 0, 0, coreButton.width, coreButton.height)
                    bounds: Qt.rect(0, 0, hintLayer.width, hintLayer.height)
                    text: root.coreHint(coreButton.modelData)
                }
                MouseArea {
                    id: coreArea
                    anchors.fill: parent
                    enabled: root.shown
                    hoverEnabled: true
                    acceptedButtons: coreButton.isRecall ? Qt.LeftButton | Qt.RightButton : Qt.LeftButton
                    onPressed: (mouse) => {
                        coreHint.dismiss()
                        if (!root.byFinger(mouse)) return
                        root.fingerOn = "core"
                        if (coreButton.isRecall) root.armHold({ recall: true }, root.pressHoldMs)
                    }
                    onClicked: (mouse) => {
                        root.controller.noteActivity()
                        if (!coreButton.isRecall) {
                            if (!root.overviewAvailable || !root.windows.showOverview("timepiece"))
                                root.overviewUnavailable()
                        } else if (mouse.button === Qt.RightButton) {
                            root.recallMenuRequested()
                        } else {
                            root.recallClicked()
                        }
                    }
                }
            }
        }

        // The clock: the pie button (rules 4.1, 4.6), in the chosen face
        // (rule 4.3). Folded into the bead it is that face alone, reduced to
        // what is readable there.
        Item {
            id: clock
            objectName: "clock"
            // The clock reads the time; it is the home pie's button (rule 4.2),
            // and folded into the bead it says so.
            Accessible.role: Accessible.Button
            Accessible.name: root.presence === "bead" || root.presence === "open-bead" ? "The Timepiece, folded" : "Clock, opens the home pie"
            Accessible.description: root.timeText
            Accessible.onPressAction: root.pressClock() // as a click (TP-15)
            z: 0.5 // bulging past the pills (rule 4.6)
            // The aim hand (rule 4.1) on a pie opened from the clock, which
            // takes the hub's place (rule 4.2): the home pie and the
            // Timepiece pie. It points at the pointer, as the Meta pie's aim
            // does, never snapping to a slice; the aimed slice (the engine's
            // hit test) shows by its highlight alone (the maintainer,
            // 2026-12-13). With the pointer on the clock it keeps the time.
            // With no pointer aim (keys, a stick) it points at the aimed
            // slice's centre.
            readonly property bool clockPieOpen: pie.open && (root.openPie === "home" || root.openPie === "tray")
            readonly property point clockCentre: Qt.point(root.clockRect.x + root.clockRect.width / 2, root.clockRect.y + root.clockRect.height / 2)
            readonly property bool aimsAtPointer: clockPieOpen && root.handFollowsPointer
                && !root.onClockPlate(pie.pointer.x, pie.pointer.y)
            readonly property bool aiming: aimsAtPointer || (clockPieOpen && !root.handFollowsPointer && pie.aimedIndex >= 0)
            readonly property real aimAngle: {
                if (aimsAtPointer) {
                    const a = Math.atan2(pie.pointer.x - clockCentre.x, -(pie.pointer.y - clockCentre.y)) * 180 / Math.PI
                    return (a + 360) % 360
                }
                if (!aiming) return 0
                const s = root.aimedSlice()
                return s ? s.center : 0
            }
            x: root.drawnClock[0] - width / 2; y: root.drawnClock[1] - height / 2
            width: root.drawnClock[2]; height: root.drawnClock[3]
            // Arriving, it comes with the picture, under it.
            transform: [
                Scale {
                    origin.x: clock.width / 2; origin.y: clock.height / 2
                    xScale: root.arrivalMoves ? root.arrivalAcross / Math.max(1, clock.thickness) : 1
                    yScale: xScale
                },
                Translate {
                    x: root.arrivalMoves ? root.arrivalDisc.x + root.arrivalDisc.width / 2 - root.drawnClock[0] : 0
                    y: root.arrivalMoves ? root.arrivalDisc.y + root.arrivalDisc.height / 2 - root.drawnClock[1] : 0
                }
            ]
            // The bead stays faint until hovered (rule 4.18). PLACEHOLDER opacity.
            opacity: root.presence === "sliver" && !root.controller.revealed ? 0
                   : root.presence === "bead" ? (beadHover.hovered ? 1 : 0.4) : 1
            Behavior on opacity { NumberAnimation { duration: root.foldMs } }

            // The clock's drop shadow (plate ct-states): a soft dark disc a
            // little below the face, blurred once into a layer; the clock
            // moves its hands without touching it, and the bead's and the
            // fade's opacity are applied to the finished texture. Colour: the
            // theme's `shadow` (ThemePalette.shadow); blur and offset, as
            // fractions of the clock's size, from the theme's
            // shape.clockShadow (tick-tock-themes), else 0.22 and 0.06.
            readonly property real thickness: Math.min(width, height)
            readonly property var shadowToken: ActiveTheme.theme.shape.clockShadow ?? null
            Rectangle {
                id: clockShadowSource
                anchors.fill: parent
                radius: clock.thickness / 2
                antialiasing: true
                color: themePalette.shadow
                visible: false
                layer.enabled: true
                layer.smooth: true
            }
            MultiEffect {
                objectName: "clockShadow"
                opacity: root.arrivalClock
                source: clockShadowSource
                anchors.fill: clockShadowSource
                anchors.topMargin: clock.thickness * (clock.shadowToken ? clock.shadowToken.offsetY : 0.06)
                anchors.bottomMargin: -anchors.topMargin
                blurEnabled: true
                blur: 1.0
                blurMax: Math.max(8, Math.round(clock.thickness * (clock.shadowToken ? clock.shadowToken.blur : 0.22)))
                autoPaddingEnabled: true
                z: -1
            }

            ClockFace {
                objectName: "clockFace"
                anchors.fill: parent
                opacity: root.arrivalClock
                rotation: -root.turnAngle // upright while the pills turn
                plateAngle: root.turnAngle // its capsule turns with them
                face: root.face
                fold: root.poseNow("bead")[0]
                weights: root.poseNow("faces")
                beadUnits: root.wideBeadUnits
                now: root.shownNow
                format: root.timeFormat
                aiming: clock.aiming
                aimAngle: clock.aimAngle
                aimTracks: clock.aimsAtPointer
                pressed: root.openPie === "home"
                hovered: clockArea.containsMouse
                amber: root.amber
                handMs: root.handMs
                ringMs: root.hoverMs
            }

            // Hover or focus (ct-states): a plate names the home pie and its
            // key. A click on the clock puts it away at once (the maintainer,
            // 2026-12-17, round 33).
            HoverHint {
                id: clockTip
                objectName: "clockTip"
                timepiece: root
                over: clockArea.containsMouse && !pie.open && !root.folded && root.dragging === ""
                target: Qt.rect(0, 0, clock.width, clock.height)
                bounds: Qt.rect(-clock.x, -clock.y, root.width, root.height)
                text: "Home pie · Meta opens it at the pointer" // PLACEHOLDER (ct-states)
            }

            HoverHandler { id: beadHover; enabled: root.presence === "bead" }
            // Zoom on the bare clock (maintainer decision, 2026-11-30; rule
            // 1.15): through tick-tock-input's matrix (format 5, `when:
            // timepiece`): Ctrl and the wheel, a pinch, Ctrl with plus, = or
            // minus, with no pie open. Under the clock's MouseArea, so clicks
            // and presses stay the clock's; the wheel and gestures, which the
            // MouseArea does not take, reach it.
            PieInputArea {
                id: clockZoomInput
                objectName: "clockZoomInput"
                anchors.fill: parent
                onTimepiece: true
                enabled: !pie.open && root.shown
                focus: true // the keyboard rows need it (when the surface has the keyboard)
                // Esc puts a carried Timepiece back (TP-02).
                Keys.onEscapePressed: (event) => { event.accepted = root.cancelCarry() }
                onTimepieceZoomRequested: (delta) => { if (root.clockKeyboardIdleMs > 0) clockKeyboardIdle.restart(); root.zoomBy(delta) }
                // Meta+Alt+T while the clock holds the keyboard (matrix format
                // 12, summon-status; TP-15): the status pie, as the KWin
                // script's shortcut opens it elsewhere.
                onSummonRequested: (kind, x, y, held, mode) => { if (kind === "status") root.openFanUnpressed("status") }
            }
            MouseArea {
                id: clockArea
                anchors.fill: parent
                hoverEnabled: true
                acceptedButtons: Qt.LeftButton | Qt.RightButton
                enabled: root.presence !== "behind" && !(root.presence === "sliver" && !root.controller.revealed)
                onPressed: (mouse) => {
                    root.controller.noteActivity()
                    clockTip.dismiss()
                    const at = mapToItem(root, mouse.x, mouse.y)
                    if (root.byFinger(mouse)) root.fingerOn = root.presence === "bead" ? "bead" : "clock"
                    if (root.presence === "bead") {
                        // Click opens it, click, hold and drag moves it (rule 4.18);
                        // a right-click opens the Timepiece pie, as on the clock
                        // (rule 4.15; LW-45).
                        if (mouse.button === Qt.LeftButton) root.pressOn("bead", at)
                        else root.openFan("tray", false)
                        return
                    }
                    if (mouse.button === Qt.LeftButton) {
                        root.pressOn("timepiece", at)
                        // By the touch's own times too: a slide that is
                        // handled before the timer is no stroke into home.
                        if (root.byFinger(mouse)) root.armHold({ move: true }, root.holdMs)
                        if (mouse.modifiers & root.moveModifier) root.fanOnClick = { kind: "home" } // a move, or a click (open point 45)
                        else root.openFan("home", true) // rule 4.2: press, drag and release chooses
                    } else {
                        root.openFan("tray", false) // rule 4.15: right-click the clock
                    }
                }
                onPositionChanged: (mouse) => {
                    const p = mapToItem(root, mouse.x, mouse.y)
                    if (!root.pressMoved(p, mouse.modifiers) && pie.open) controls.pointerMoved(p.x, p.y)
                }
                onReleased: (mouse) => {
                    const p = mapToItem(root, mouse.x, mouse.y)
                    const wasBead = root.pressing && root.pressKind === "bead"
                    if (mouse.button === Qt.LeftButton && root.pressReleased(p)) return
                    if (wasBead) { root.controller.openBead(); return } // a click: rule 4.18
                    if (!pie.open || mouse.button !== Qt.LeftButton) return
                    // Let go on the clock: a click, so its pie stays open
                    // with nothing chosen (rule 4.2). The engine's dead zone
                    // is round; the wide face's ends reach past it.
                    if (root.clockLength > root.clockSize && root.onClockPlate(p.x, p.y)) root.releaseAsClick()
                    else controls.pointerReleased(p.x, p.y)
                }
                onCanceled: { root.fanOnClick = null; root.pressReleased(root.dragAt) }
            }
        }

        // The sliver: a thin line on its edge, amber at the clock (rule 4.19).
        Rectangle {
            antialiasing: true
            id: sliver
            objectName: "sliver"
            readonly property bool on: root.presence === "sliver" && !root.controller.revealed
            x: root.fp.x; y: root.fp.y; width: root.fp.width; height: root.fp.height
            visible: on
            opacity: 1 - root.unfold // in as the rest folds away
            color: themePalette.mid
            Rectangle {
                antialiasing: true
                color: root.amber
                readonly property real at: root.vertical ? root.controller.clock.y - root.fp.y : root.controller.clock.x - root.fp.x
                x: root.vertical ? 0 : at - root.clockLength / 2
                y: root.vertical ? at - root.clockLength / 2 : 0
                width: root.vertical ? parent.width : root.clockLength
                height: root.vertical ? root.clockLength : parent.height
            }
            // Amber where a tray app asks for attention too (rule 4.19:
            // "amber marking the clock and anything asking for attention"),
            // at the spot its icon has when shown (TP-19).
            Repeater {
                model: sliver.on ? root.trayItems.filter(t => t.status === "NeedsAttention") : []
                delegate: Rectangle {
                    required property var modelData
                    readonly property rect icon: root.usualIconRect(modelData.id)
                    readonly property real at: root.vertical ? icon.y - root.fp.y : icon.x - root.fp.x
                    objectName: "sliverAttention"
                    antialiasing: true
                    visible: icon.width > 0
                    color: root.attentionAmber
                    x: root.vertical ? 0 : at
                    y: root.vertical ? at : 0
                    width: root.vertical ? sliver.width : icon.width
                    height: root.vertical ? icon.height : sliver.height
                }
            }
            // A push into the edge brings it back (plate p. 96).
            HoverHandler { onHoveredChanged: if (hovered) root.controller.setSliverRevealed(true) }
        }

        // The status icons' and the core buttons' hints, over everything else.
        Item {
            id: hintLayer
            objectName: "hintLayer"
            anchors.fill: parent
            z: 0.9
        }

        // Activity on an opened bead, and the pointer leaving a revealed sliver.
        HoverHandler {
            id: bodyHover
            target: null
            enabled: root.shown
            // Only over The Timepiece itself: the surface is the whole screen.
            property bool over: hovered && point.position.x >= root.fp.x && point.position.x < root.fp.x + root.fp.width
                                && point.position.y >= root.fp.y && point.position.y < root.fp.y + root.fp.height
            onPointChanged: if (over) root.controller.noteActivity()
            onHoveredChanged: {
                if (!hovered && root.presence === "sliver" && root.controller.revealed && !pie.open && !touchFold.running)
                    root.controller.setSliverRevealed(false)
            }
        }
    }

    /// Plate p. 92's outline of a placement: 400 × 80 px (80 × 400 on a side
    /// edge), at the placement's end of its edge, across its middle line.
    readonly property size outlineSize: Qt.size(400, 80)
    /// PLACEHOLDER: how far inside the screen's edges the outlines stay (the
    /// plate draws them close to the edges; no value is given).
    readonly property real outlineInset: 8
    function placementOutline(name) {
        const f = controller.footprintAt(name)
        const side = name.startsWith("left") || name.startsWith("right")
        const w = side ? outlineSize.height : outlineSize.width
        const h = side ? outlineSize.width : outlineSize.height
        const cx = f.x + f.width / 2, cy = f.y + f.height / 2
        const x = side ? cx - w / 2 : name.endsWith("left") ? f.x : name.endsWith("right") ? f.x + f.width - w : cx - w / 2
        const y = !side ? cy - h / 2 : name.endsWith("top") ? f.y : f.y + f.height - h
        // Kept on screen, just inside its edges, as the plate draws them.
        const m = outlineInset
        return Qt.rect(Math.max(m, Math.min(x, width - w - m)), Math.max(m, Math.min(y, height - h - m)), w, h)
    }
    // While The Timepiece is carried: the ten placements as faint dashed
    // outlines, the one it would land at lit amber (rule 4.15, plate p. 92).
    Repeater {
        model: root.dragging === "timepiece" ? root.controller.placements() : []
        delegate: Shape {
            id: outline
            required property string modelData
            readonly property bool lit: modelData === root.dropPlacement
            readonly property rect r: root.placementOutline(modelData)
            objectName: lit ? "dropTarget" : "outline-" + modelData
            x: r.x; y: r.y; width: r.width; height: r.height
            z: 0.5
            preferredRendererType: Shape.CurveRenderer
            ShapePath {
                strokeColor: outline.lit ? root.attentionAmber : root.withAlpha(themePalette.text, 0.28)
                strokeWidth: outline.lit ? 2.5 : 1.5
                strokeStyle: outline.lit ? ShapePath.SolidLine : ShapePath.DashLine
                dashPattern: [4, 4]
                fillColor: outline.lit ? root.withAlpha(root.attentionAmber, 0.14) : "transparent"
                PathRectangle {
                    x: 1; y: 1
                    width: outline.width - 2; height: outline.height - 2
                    radius: Math.min(width, height) / 2
                }
            }
        }
    }
    // The hold ring: a line round the clock fills in amber during the 600 ms
    // hold (plate p. 92), along the clock's own outline in any face.
    ClockOutline {
        objectName: "holdRing"
        visible: holdTimer.running && root.holdProgress > 0
        outline: root.drawnClockRect
        progress: root.holdProgress
        color: root.attentionAmber
        z: 1.4
    }

    // The control open in the pie's place (the dial), over The Timepiece:
    // near the edge it moves just far enough to stay whole on screen
    // (tick-tock-controls), so it can cover the bands. PLACEHOLDER look.
    ControlLayer {
        anchors.fill: parent
        host: controls
        motionScale: root.motionOverride >= 0 ? root.motionOverride : root.controlsMotionScale
        z: 1.5
    }

    // While a pie is open, tick-tock-input's PieInputArea takes every input
    // over the whole surface (pointer, touch, pen, keys, the wheel) through
    // the matrix rows, and drives the pie, or a control open in its place,
    // through ControlHost (rule 1.11). A press that opened a fan from the
    // clock or a band stays with that clock or band until it is released,
    // which forwards it the same way (rule 4.2's stroke).
    PieInputArea {
        id: input
        objectName: "pieInput"
        anchors.fill: parent
        z: 2
        enabled: pie.open
        visible: pie.open
        controller: controls
    }
    onPieOpenChanged: if (pieOpen) { endArrival(); input.forceActiveFocus() }
    // Only a pie that the press itself closed (Back out of it, a choice)
    // keeps the screen; one dismissed (a carry starting, another program's
    // pie, the app menu replacing the ring, which sets it itself) does not.
    Connections {
        target: pie
        function onClosed(reason) {
            if (reason !== PieController.Dismissed && buttonsDown.active && root.dragging === "") root.keepRegion = true
        }
    }
    onActiveFocusChanged: if (activeFocus && pieOpen) input.forceActiveFocus()

    // The sliver comes back on a swipe in from the edge, with a finger or a
    // pen (rule 4.19), as a push into the edge does with the pointer (TP-19).
    // An item of its own over everything, so the touch reaches it first.
    Item {
        id: sliverSwipeArea
        objectName: "sliverSwipeArea"
        z: 2.2
        enabled: root.presence === "sliver" && !root.controller.revealed
        // The strip, reaching inward far enough to follow a swipe: a
        // handler lets go of a point that leaves its item. Only a press on
        // the strip itself counts (fromStrip), and the surface takes input
        // on the strip alone, so a press beside it still reaches the app.
        readonly property real reach: 48 * root.drawScale
        readonly property string edge: root.controller.edge
        x: root.fp.x - (edge === "right" ? reach : 0)
        y: root.fp.y - (edge === "bottom" ? reach : 0)
        width: root.fp.width + (edge === "left" || edge === "right" ? reach : 0)
        height: root.fp.height + (edge === "top" || edge === "bottom" ? reach : 0)
        // A point handler sees the whole stroke from the press on (a drag
        // handler took it only at the lift); inward past the drag distance
        // is a swipe.
        PointHandler {
            id: sliverSwipe
            target: null
            acceptedDevices: PointerDevice.TouchScreen | PointerDevice.Stylus
            /// Where the stroke began, in The Timepiece's coordinates, while
            /// it began on the strip itself; null otherwise.
            property var start: null
            onActiveChanged: {
                if (!active) { start = null; return }
                const p = root.mapFromItem(null, point.scenePosition.x, point.scenePosition.y)
                const f = root.fp
                start = p.x >= f.x - 1 && p.x <= f.x + f.width + 1 && p.y >= f.y - 1 && p.y <= f.y + f.height + 1 ? p : null
            }
            onPointChanged: {
                if (!start) return
                const p = root.mapFromItem(null, point.scenePosition.x, point.scenePosition.y)
                const e = root.controller.edge
                const inward = e === "bottom" ? start.y - p.y : e === "top" ? p.y - start.y : e === "left" ? p.x - start.x : start.x - p.x
                if (inward > root.pressSlop) {
                    root.controller.setSliverRevealed(true)
                    touchFold.restart()
                }
            }
        }
        // A touch has no hover to leave: revealed by a swipe, the sliver
        // folds again after a while with no pie open (PLACEHOLDER 6 s, the
        // opened bead's), not when the finger's lift ends a hover.
        Timer {
            id: touchFold
            interval: 6000
            onTriggered: {
                if (pie.open) { restart(); return }
                if (root.presence === "sliver" && root.controller.revealed) root.controller.setSliverRevealed(false)
            }
        }
    }

    // The Timepiece's own rules over the input layer; every other press falls
    // through to it (accepted false), and so do hover, keys and the wheel.
    MouseArea {
        id: catcher
        anchors.fill: parent
        z: 2.1
        enabled: pie.open
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        function onTimepiece(x, y, r) { return x >= r.x && x < r.x + r.width && y >= r.y && y < r.y + r.height }
        onPressed: (mouse) => {
            // A slide round a reel's letters keeps the pointer until it is let
            // go (the maintainer, 2026-12-18; tick-tock-controls' ownsPointer):
            // another button, or a second finger on the clock, is the input
            // layer's, which does nothing with it.
            if (controls.ownsPointer === true) {
                mouse.accepted = false
                return
            }
            if (mouse.button === Qt.RightButton) {
                // LW-13: a right press on a tray app's slice (Tray apps)
                // opens the app's own menu, as a right-click on its icon
                // does (rule 4.14). Taken here, its release stays here too.
                // Any other right press is the input layer's (Back).
                controls.pointerMoved(mouse.x, mouse.y) // aim where it is pressed
                const app = root.trayItemAimed()
                if (app === "") {
                    mouse.accepted = false
                    return
                }
                const r = root.iconRect(app)
                // The ring closes first: a menu that arrives over an open pie
                // is not opened (the person moved on). keepRegion holds the
                // screen until this button is let go.
                root.keepRegion = true // the right button is down: its release stays here
                pie.dismiss()
                root.openFan("app:" + app, false, r.width > 0 ? r : root.statusBandRect)
                return
            }
            // PLACEHOLDER (open point 11): a click on the clock or the band
            // whose pie is open closes it, like a Start button; a click on
            // the other one switches to its pie. Where the pie covers them,
            // the click is the pie's.
            const touch = root.byFinger(mouse)
            const covered = root.pieCovers(mouse.x, mouse.y)
            const onClock = !covered && onTimepiece(mouse.x, mouse.y, root.clockRect)
            const indicator = covered ? "" : root.indicatorAt(mouse.x, mouse.y)
            if (indicator !== "") {
                const same = root.openPie === "ind:" + indicator
                if (touch) pressedBy(mouse)
                pie.dismiss()
                if (!same) root.openIndicator(indicator, true)
                return
            }
            const onBand = !covered && onTimepiece(mouse.x, mouse.y, root.statusBandRect)
            if (onClock || onBand) {
                const kind = onClock ? "home" : "status"
                const same = kind === root.openPie
                if (touch) pressedBy(mouse)
                pie.dismiss()
                if (!same) root.openFan(kind, true)
                return
            }
            // A hold on Wi-Fi or Bluetooth opens its list (decision 31): the
            // press goes on to the input layer, and the hold is watched on
            // the pie (listHold).
            root.listHoldFired = false
            // A finger aims nothing before it presses, as a mouse does by
            // pointing. Aimed where it is, its hold also opens the menu of an
            // app in the Tray apps ring, as a right press there does (LW-13).
            if (touch && !controls.controlActive) {
                controls.pointerMoved(mouse.x, mouse.y)
                const app = root.trayItemAimed()
                if (app !== "") {
                    const r = root.iconRect(app)
                    root.armHold({ kind: "app:" + app, from: r.width > 0 ? r : root.statusBandRect }, root.pressHoldMs)
                }
            }
            const aimed = root.openPie === "status" && pie.levels.length === 1 && !controls.controlActive ? root.aimedSliceId() : ""
            if (aimed === "wifi" || aimed === "bluetooth" || aimed === "nightlight" || (aimed === "brightness" && root.displayList)) {
                // The networks are read from the press on, so the list is
                // often in by the time the hold opens it (open point 46).
                if (aimed === "wifi" && root.network) root.network.scan()
                if (touch) {
                    root.armHold({ list: aimed }, root.listHoldMs)
                } else {
                    root.listHoldSlice = aimed
                    root.listHoldAt = Qt.point(mouse.x, mouse.y)
                    root.listHoldPressed = false
                    listHold.restart()
                }
            }
            mouse.accepted = false
        }
        // A finger that switched to another pie chooses there in the same
        // stroke. (The mouse's stroke ends with its press here, as before.)
        function pressedBy(mouse) {
            root.fingerOn = "over"
            root.pressAt = Qt.point(mouse.x, mouse.y)
        }
        onPositionChanged: (mouse) => { if (root.fingerOn === "over" && root.byFinger(mouse) && pie.open) controls.pointerMoved(mouse.x, mouse.y) }
        onReleased: (mouse) => { if (root.fingerOn === "over" && root.byFinger(mouse) && pie.open) root.releaseToPie(Qt.point(mouse.x, mouse.y)) }
    }
    // The hold ends early when the press is let go or the pointer moves away.
    Connections {
        target: pie
        function onPointerChanged() {
            if (listHold.running && Math.hypot(pie.pointer.x - root.listHoldAt.x, pie.pointer.y - root.listHoldAt.y) > root.pressSlop)
                listHold.stop()
        }
        function onChanged() {
            if (!listHold.running) return
            if (pie.held) root.listHoldPressed = true
            else if (root.listHoldPressed) listHold.stop() // let go before the hold
        }
    }

    Timer {
        id: ownTick
        running: root.ownTimer
        repeat: true
        interval: 1000
        triggeredOnStart: true
        onTriggered: {
            root.now = new Date()
            // The next minute, or the next second for the detailed face's second hand.
            interval = root.secondsSeen ? 1000 - (Date.now() % 1000) + 5 : 60000 - (Date.now() % 60000) + 20
        }
    }
    // The second hand takes its pace at once, not after a minute's interval
    // (TP-26).
    onSecondsSeenChanged: if (ownTimer) { ownTick.interval = 1; ownTick.restart() }
    onFaceChanged: {
        faceSettling = true
        faceSettle.restart()
    }
}
