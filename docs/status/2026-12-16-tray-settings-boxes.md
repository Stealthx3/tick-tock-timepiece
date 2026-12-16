# Tray settings: the boxes can be read, the times typed over (2026-12-16, branch `fix/tray-settings-boxes`)

## Done

- **"When" was broken in Plasma's control styles.** Its amber background replaced the style's own. Breeze's style, which Plasma gives the host, then wrote its dark text on our dark box; the desktop style draws the text in the background, so the box was a thin empty line. "Shows" and "When" are now one `ChoiceBox`, drawn whole here as on plate p. 98: our surface, our text colour, a chevron, amber while "When" narrows.
- **A time can be typed over.** The fields had an input mask with a check at every key, which refused the first key of a new time (TP-25). What is typed is judged once it is finished: a real time is taken ("23:00", "2300", "9:05 pm"), anything else puts the old one back. "24:00" is midnight, stored as 00:00, which a range reads the same; before, entering it lost the range.
- Tests: renderer `settingsBoxesAreReadable` and more in `scheduleInTwelveHours`; `renderer.settings-breeze` runs the settings tests in Breeze's style.

## Open points

- The "In full screen" switch still has the style's colours; the plate's is amber when on.

## Interface needs

- None.
