# 2026-12-23 · Printing and Vaults glyphs (feat/printers-vaults)

**Status:** ready for review. Missing tools lines 17 and 18 (`Planning phase/Timepiece-missing-tools-2026-12-22.md`; the maintainer approved, 2026-12-22). Batch 8 of the missing tools.

## What it does

- **Printing (line 17):** `src/host/printjobs.{h,cpp}`, CUPS through libcups, as Plasma's printer applet.
  - Only one's own active jobs, read off the GUI thread: every 2 s while there are jobs, every 10 s otherwise.
  - Glyph `printer` shows while any job waits or prints.
  - Pie: one slice per job (title, then printer and state), each opening Cancel. One job: Cancel at once. Then Printers settings… (`kcm_printer_manager`).
  - Cancel is destructive, so it is pulled past the rim (rule 2.14).
  - Built when CMake finds Cups; without it, no glyph.
- **Vaults (line 18):** `src/host/vaults.{h,cpp}`, Plasma Vaults' kded module (`/modules/plasmavault`), as Plasma's Vaults applet.
  - Glyph `vault` shows while a vault is open.
  - Pie: each vault. An open one opens Show files and Lock; a locked one unlocks, the vault asking for its password in its own dialog. Lock all while more than one is open.
  - Lock is pulled, as the maintainer made Unmount a pull (2026-12-22): it closes something in use.
- Neither is offered in Always show.
- Wording is PLACEHOLDER.

## Tests

- `host.vaults-and-printing`: the vaults from a stand-in kded module (open, locked, an error), open, lock, show files, lock all, and a change elsewhere; the print jobs' states.
- `renderer.timepiece` `printerAndVaultGlyphs`: both glyphs come and go; the printer pie and Cancel; the vault pie, unlocking, Show files and Lock. It saves the pictures.
- Both pass in a whole-shell build in `ticktock-dev:arch-plasma` (2026-12-23; the Dell was unreachable).

## Open points

- **Decisions:** Lock as a pull is my call by analogy with Unmount, and so is Lock all. A plain slice is the other choice.
- **Not tried against a real cupsd or real vaults:** a hand check on the Dell is still to do.
- **Icons:** Ember has none for these. Breeze stands in: `printer` and `plasmavault`, for the glyphs and slices. For the icon thread.
