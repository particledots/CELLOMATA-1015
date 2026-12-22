# Changelog

## 0.1.0 (milestone 1; not yet tested in Logic)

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
