# Changelog

## 0.2.0 (milestone 2, finished 2026-12-22)

- Tested in Logic on the Intel Mac: works, and sounds great. The test covered installing over 0.1.0, a project saved with 0.1.0, all
  twelve presets while playing, a preset leaving the Scale alone, Lone Voice, Swing from 0 to 100%, Glide moving a filter cutoff
  through the mapper, and a changed preset coming back with a saved project. Not tested by hand on the M4 Mac.
- Automatic checks (GitHub run 51071096242), none failed: engine test 2,221,140 checks (Linux, Intel Mac, Apple Silicon), 384,211
  messages identical to the 0.1.0 engine, mapper test 54, plugin-layer check 830; auval passed on macOS 15 (Intel) and macOS 26
  (Apple Silicon); pluginval passed at strictness 5 (AU and VST3); universal binary.

- **The melody**: one more voice; on each step Top half, Bottom half or Whole grid picks a note of the scale. When it changes or
  On every step, lowest note, 1 to 4 octaves, its own channel (2). A dark half or grid is a rest. The panel shows its note.
- **Presets**: Init and twelve. They never change Scale, Key, the channels, the CV switches or Keys you play.
- **Swing**: every second step late by up to a third of a step. **Glide**: the three values move to the next step's in a straight
  line over 10 to 100% of a step; the scopes show it.
- Songs made with 0.1.0 sound the same: checked message by message against a frozen copy of the 0.1.0 engine. The control list is
  unchanged. The mapper is unchanged.
- The melody's settings are dimmed while it is off. The milestone labels are gone from the panel.

## 0.1.0 (milestone 1, finished 2026-12-22)

- Tested in Logic on both Macs (M4 Mac mini and Intel Mac): works. The test covered install, notes on the first Play with nothing
  touched, Stop and the same notes again from bar 1, drawing a start pattern, the seed buttons and keys, the pads, Scale and
  Every step, the mapper moving a filter cutoff, and zoom and settings coming back with a saved project.
- Automatic checks (GitHub run 51058873416), none failed: engine test 2,220,826 checks (Linux, Intel Mac, Apple Silicon), mapper
  test 54, plugin-layer check 430; auval passed on macOS 15 (Intel) and macOS 26 (Apple Silicon); pluginval passed at
  strictness 5 (AU and VST3); universal binary.

- First build. AU MIDI effect (type `aumi`) and VST3, no audio buses, no latency. Codes `Clma` / `Pdot`.
- The 16 cells, wired as in the circuit drawing on page 4 of the module's build guide (corners rule 90 plus a seed input,
  the other cells rule 150, no wrap-round). Two cell orders: Ripple (2047 steps before a repeat) and Together.
- The clock is Logic's tempo and song position: 12 step lengths, Restart every 1 to 32 bars or Off. The same place in a
  song plays the same notes from any start, after any jump and at any block size.
- Seeds: four corner buttons, the keys you play, automatic seeds with 99 variations. Clicks on the grid draw the start
  pattern (stopped) or flip a running cell (playing).
- 16 notes, one per cell, on a scale (28 scales, Key, lowest note), each adjustable and with its own switch; Held or Every
  step with Length; New notes limits how many begin on one step; Velocity; channel.
- Three values as 14-bit CC on channel 5 (24 + 56, 25 + 57, 26 + 58), and the CELLOMATA Mapper for Scripter (8 lanes).
- The window as in the approved draft (gold sections look, 960 x 716 units, zoom 75 to 200%), live cells, notes, seeds and
  scopes. The controls that arrive in milestone 2 are there, dimmed.
- The complete control list for both milestones (64 controls), with a golden list and a saved state in `check/golden/`.
