<!-- SPDX-FileCopyrightText: Tick-Tock contributors -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->

# 2026-12-22: the Volume pie's devices recover after audio devices come and go (branch fix/volume-after-device-churn)

## The fault

Seen twice on the maintainer's machine (Plasma 6.6, PipeWire 1.6.2, WirePlumber 0.5.13), some time after login, while audio devices were being removed and made again (monitors waking, a USB device): in the Volume pie, Volume and Mute were greyed out and the hub said "Volume: …", while the list of outputs worked. A freshly started Timepiece worked.

Volume (the dial, and Mute's switch through `toggleBindingId`) is tick-tock-controls' `OutputVolume`, fixed in its own pull request. `AudioDevices` here had the same gap: when the default output's mute could not be read (the mixer's `get-volume` gave nothing), `outputMuted` read false, the `output-mute` flip stayed available on it, and nothing read it again until a WirePlumber signal came. In WirePlumber 0.5 none need come: the default-nodes API signals only its metadata, and the mixer only nodes in its own object manager, which never takes again a node whose activation there was aborted.

## Done

- **`hasOutput`**: a default output whose mute can be read. `MuteBinding` (`output-mute`) is available only with it, as `input-mute` already was with `hasInput`.
- **Reads again until it can.** While WirePlumber names a default output or input (its `default` metadata) that cannot be read here, `AudioDevices` reads again after 100 ms, doubling up to 30 s, and every sixth try (first after some 6 s) connects to PipeWire afresh: a new core, mixer and default-nodes API, as a newly started Timepiece has. No default named is not a fault.
- **A new node for the default output** (the device made again) is read once more 250 ms later.
- **Logged once.** A cause that lasts three tries (some 700 ms) is logged once as a warning (`org.ticktock.timepiece.audio`), then "connecting to PipeWire afresh" and "readable again". A device that only comes and goes leaves nothing in the journal.

## Reproduction

Not reproduced by device churn alone (details in tick-tock-controls' entry of the same name): the default sink destroyed and made again many times, with and without gaps, beside another sink, with a stream playing, with the event loop held up, in the ubuntu-plasma image (PipeWire 1.6.2, WirePlumber 0.5.13). The gap was found in WirePlumber 0.5.13's sources.

## Tests

`tests/host/audiodevices_test.cpp` (`tick-tock-timepiece.host.audio-devices`), with its own PipeWire and WirePlumber, `AudioDevices` with `MuteBinding("output-mute")` as `main.cpp` makes them:

- `followsTheDefaultOutput`: the default output, current in the list, Mute available and turning.
- `aMissedReadIsReadAgain`: the mixer gives nothing for 1.5 s: the outputs are listed while Mute is unavailable (the fault's picture), then it is read again and Mute is available.
- `aMixerThatNeverReadsIsReplaced`: a connection whose mixer never reads: after six tries it connects afresh, and Mute works.
- `survivesDeviceChurn` (alone; beside another output, playing, busy): 30 rounds of the default output going and coming back, with one starting meanwhile.

The two faults are compiled into the test program only (`TICKTOCK_TIMEPIECE_AUDIO_FAULTS`).

## Open

- Independent of tick-tock-controls' pull request; either can merge first.
