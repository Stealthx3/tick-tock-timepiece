# 2026-12-23 · The Calendar slice (feat/calendar-slice)

**Status:** ready for review once the pictures are approved. The Timepiece's missing tools, line 24 (decided by the maintainer, 2026-12-22): "a Calendar slice in the Timepiece pie opens a month view in the pie's place, as the dial does, with events from KDE's calendar where one is set up."

## What changed

- **The Timepiece pie** (right-click on the clock) has eight slices: Move, Clock face, Calendar, Always show, Order, Notifications, Accessibility, Configure…. Calendar (`control: {type: "calendar"}`, today's date as its description) opens tick-tock-controls' month in the pie's place; Back returns to the pie.
- **Move holds Size** (the maintainer, 2026-12-24: "fold Size into Move", both being layout): Move opens a small pie, Position (the ten placements, as the reel) and Size. That frees the slot for Calendar, since a ninth slice would make the pie a list (rule 2.21).
  - Position's placements are the third level now, still the A to Z reel. Size's four options are a third level of four, which the engine lists A to Z: Large, Larger, Small, Theme size.
  - While the reel is up, the node chain's first node lies over the clock, and the reel takes the pointer: a click on the clock then does nothing, where it used to switch to the home pie. Back or Esc leaves the reel.
- **Events:** the host makes tick-tock-controls' `PlasmaCalendarEvents` and sets it as the ControlHost's `calendarSource`. Its plugins are those Plasma's Digital Clock shows (`enabledCalendarPlugins` in the appletsrc, read by `PlasmaTime::calendarPlugins()`), read again each time a pie of the Timepiece opens. Without a clock that chose any, it uses holidays and KDE PIM's events where installed.
- An older tick-tock-controls has no source or calendar: the month shows without events, or the slice is dimmed.

## Tests

- `renderer.timepiece`: `trayPie` (the eight labels; Move's Position and Size; Size, Large; Move, Position, Top left); `aReelSlideKeepsThePointer` (after the slide the reel's Back answers, then the clock with the pie closed); `trayPieCalendar` (it opens the calendar with a stand-in source, shows the source's holiday for today, and Back returns to the pie). `TICKTOCK_TEST_KEEP` keeps `calendar-slice`, `traypie-move` and `calendar-open`.
- `host.plasma-time`: `calendarPlugins` (no file, no choice, a list, an empty list, Plasma 5's paths, several clocks, another applet).
- e2e `traypie`: the eight labels; Move's two; Move, Position, Top center.
- All 29 non-e2e Timepiece tests pass in the whole-shell build in `ticktock-dev:arch-plasma`, with tick-tock-controls' and the engine's calendar branches, after merging main (#197 to #202).

## Interface needs

- tick-tock-pie-engine#135 (`calendar` control type) and the tick-tock-controls calendar pull request, both before this one.
