# The Timepiece's D-Bus object

`org.ticktock.Timepiece` at `/Timepiece`, on the session bus, interface `org.ticktock.Timepiece`. Most of it reports state for tests (see `docs/status.md`); this file documents what other components rely on.

## The Tray apps page of System Settings (2026-12-25)

Configure… in the Timepiece pie opens System Settings → Workspace → Timepiece at its Tray apps sub-page (`systemsettings --args tray-apps kcm_ticktock_timepiece`, else `kcmshell6 --args tray-apps kcm_ticktock_timepiece`: `--args` is one space-separated value, before the module name). The page, in tick-tock-themes, lists apps with two read-only methods and writes the settings itself.

### `TrayApps() -> s`

A JSON array (compact, UTF-8) in the order the old Tray settings window listed them: the hardware status glyphs (`status:<id>`) first, then the tray apps running now, then apps that have settings kept in `ticktockrc` but are not running. Each element:

```json
{"defaultSource": "app-shown", "defaultVisibility": "always", "icon": "chat-icon", "key": "chat", "label": "Chat", "running": true, "status": false}
```

- `key` (string): the app's stable key, the group name under `[Timepiece][TrayApps]`. For a tray app its Id (`<application name>_<item id>`, else the item's id); for a status glyph `status:<id>` (`volume`, `network`, `bluetooth`, `battery`, ...).
- `label` (string): the name to show. The app's title, or the key when it has none (an app not running: its key).
- `icon` (string): an icon-theme name when there is one, else `""` (an app that sends a picture, or is not running, has none).
- `running` (bool): the item is on the tray now; status glyphs are always `true`.
- `status` (bool): a hardware status glyph (`key` starts with `status:`), not a tray app.
- `defaultVisibility` (`always` | `attention` | `never`): what the app shows as when it has no `Visibility` of its own (the box shows it without picking a choice).
- `defaultSource` (string): why, as the old "Shows" box worded it: tray apps: `plasma-shown` ("Shown (Plasma's tray)"), `plasma-hidden` ("Hidden (Plasma's tray)"), `app-shown` ("Shown (default)"), `plasma-rule` ("While active (Plasma's tray)"), anything else (`default`): "When it needs attention (default)"; status glyphs: `hardware` ("Shown (hardware present)"), `no-hardware` ("Hidden (no hardware)"), `plasma-hidden` ("Hidden (Plasma's tray)"), anything else: "When it needs attention (default)".

### `Screens() -> as`

The names of the outputs connected now (connector names such as `DP-1`), the ones the Screens choice offers. A name kept in an app's `Screens` setting that is not connected now is not listed; the page adds those from the settings it reads.

### Stored settings

Per app, in `ticktockrc` under `[Timepiece][TrayApps][<key>]` (KConfig nested group, written by the page with `KConfigGroup`, `KConfig::Notify`). Every key is optional; an app with none shows as Plasma's system tray has it (`Shows` default).

| Key | Type | Meaning |
| --- | --- | --- |
| `Visibility` | `always` \| `attention` \| `never` | Shows always, only while it needs attention, or never. Absent: the app's default (Plasma's tray rule, else attention). |
| `FullScreen` | bool, `true` | Its icon peeks over full-screen windows. Absent or `false`: it does not. |
| `Screens` | string list, KConfig list form (`DP-1,eDP-1`) | The outputs its icon may show or peek on. Absent: every screen. Present and empty: none. |
| `Schedule` | string | When `Visibility` applies; outside the ranges the default does. Ranges separated by `; `, each `<days> HH:MM-HH:MM`, days a comma-separated list of `Mon Tue Wed Thu Fri Sat Sun` or spans (`Mon-Fri`); written as a plain list: `Mon,Tue,Wed,Thu,Fri 09:00-17:00; Sat,Sun 10:00-12:00`. Times are always 24-hour `HH:MM` whatever the clock format (the old window's fields showed and parsed the region's 12 or 24 hours but stored `HH:MM`; `24:00` is stored as `00:00`); a range whose end is not after its start runs past midnight; equal times (`00:00-00:00`) are the whole day. Absent: no schedule. |

The page treats Screens and Schedule as one choice ("When": Always, Per screen, On a schedule) and removes the other key; the Timepiece honours both if both are present. `status:<id>` groups hold `Visibility` only.

### Live

The Timepiece watches `ticktockrc` (KConfigWatcher): a change to `[Timepiece][TrayApps]` or to one app's group in it, announced with `KConfig::Notify`, is applied at once. The Timepiece itself never writes these keys. The read-only property `TraySettings` (tests) shows what it applied: `key=visibility[ full-screen][ screens[a,b]][ schedule[...]]`, `; `-separated.
