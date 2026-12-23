# 2026-12-23 · The Calendar slice (feat/calendar-slice)

**Status:** ready for review once the pictures are approved. The Timepiece's missing tools, line 24 (decided by the maintainer, 2026-12-22): "a Calendar slice in the Timepiece pie opens a month view in the pie's place, as the dial does, with events from KDE's calendar where one is set up."

## What changed

- **The Timepiece pie** (right-click on the clock) has Calendar after Clock face: `control: {type: "calendar"}`, with today's date as its description. Choosing it opens tick-tock-controls' month in the pie's place. Back returns to the pie.
- **Events:** the host makes tick-tock-controls' `PlasmaCalendarEvents` and sets it as the ControlHost's `calendarSource`. Its plugins are those Plasma's Digital Clock shows (`enabledCalendarPlugins` in the appletsrc, read by `PlasmaTime::calendarPlugins()`), read again each time a pie of the Timepiece opens. Without a clock that chose any, it uses holidays and KDE PIM's events where installed.
- An older tick-tock-controls has no source or calendar: the month shows without events, or the slice is dimmed.

## Open point

- After timepiece#202 the Timepiece pie has eight slices, and a ninth would turn it into a list (rule 2.21). Where Calendar goes then is asked of the maintainer (recommended: Size folds into Move). Until then it is the eighth slice on main's seven.

## Tests

- `renderer.timepiece`: `trayPie` (the eight labels); `trayPieCalendar` (it opens the calendar with a stand-in source, shows the source's holiday for today, and Back returns to the pie). `TICKTOCK_TEST_KEEP` keeps `calendar-slice` and `calendar-open`.
- `host.plasma-time`: `calendarPlugins` (no file, no choice, a list, an empty list, Plasma 5's paths, several clocks, another applet).
- e2e `traypie`: the eight labels.
- All 26 non-e2e Timepiece tests pass in the whole-shell build in `ticktock-dev:arch-plasma`, with tick-tock-controls' and the engine's calendar branches, after merging main (#197, #198).

## Interface needs

- tick-tock-pie-engine#135 (`calendar` control type) and the tick-tock-controls calendar pull request, both before this one.
