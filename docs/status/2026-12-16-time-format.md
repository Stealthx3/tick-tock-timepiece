# 12 or 24 hours, as Plasma writes the time (2026-12-16, branch `feat/time-format`)

## Done

The maintainer, 2026-12-16: the digital faces "follow Plasma", 12 or 24 hours.

- **Where it comes from** (`src/host/plasmatime.h`), both read live from the user's config folder:
  1. Plasma's digital clock, when it has a choice of its own: `use24hFormat` of the applet in `plasma-org.kde.plasma.desktop-appletsrc` (0: 12 hours, 2: 24 hours; 1 or nothing: the region's). With several digital clocks the first that made a choice counts, by containment and applet number.
  2. Else the region: `plasma-localerc`, `[Formats]` `LC_TIME`, else `LANG` (System Settings, Region & Language), else the environment. Plasma itself applies a new region at the next login; The Timepiece follows the file at once.
  - 12 hours is told from 24 by the test Plasma's digital clock uses: "ap" in the locale's short time format.
- **How it is written** (`src/renderer/TimeFormat.qml`, one object for everything that says the time): 24 hours "09:05", as before; 12 hours "9:05", no leading zero, and AM or PM in the region's own words.
- **The faces.** AM or PM is small and muted:
  - wide digital, lying: on the time's line, after it, or before it where the language says it first (Korean);
  - wide digital, standing: on a line of its own under the minutes;
  - round digital: over the digits, as large as the day under them. In the day's line all of it would shrink past reading;
  - the beads show the digits alone, and so does a clock too small for it (under 30 px across, as with the round face's day).
- **The wide bead's steady length** comes from the widest time of the format in use.
- **The screen reader** says the same text ("9:05 AM"). The clock's tooltip names the home pie and its key, and says no time.
- **The tray apps' schedules** (Tray settings) show and take times in the format in use: "9:00 AM", typed also as "9 pm" or "21:05". Stored as before, "HH:MM".
- Tests:
  - renderer: `timeFormat` (seven regions and choices: the digits, the screen reader, the bead's steady length, stored times there and back), `scheduleInTwelveHours`, and `textInsideThePlate` (also at 1.25) with 12 hours, long words and a word before the time;
  - host: `plasma-time` (the clock's choice, the region, changes while it runs);
  - e2e: `timeformat`, with Plasma's files changed while The Timepiece runs.

## Open points

- The artbook's plates do not show AM and PM yet. Their place and size are decided (the maintainer, 2026-12-16, from pictures). A word that would have to shrink below 70 % to fit is left off the face (the integration session, 2026-12-16); the screen reader still says it. In some languages it is a sentence: "e pasdites" in Albanian fits standing, not lying.
- With 24 hours, a time in Tray settings cannot be typed over as a whole: its field (TP-25's mask and check) refuses the first digit. Older than this change.

## Interface needs

- None.
