# CELLOMATA 1015

An original AU MIDI effect for Logic Pro: 16 cells in a 4 x 4 grid that switch each other on and off, step by step, and
play a note each. Inspired by the Nonlinearcircuits Cellular Automata (NLC1015). It is not a copy, contains no
Nonlinearcircuits artwork, and is not affiliated with Nonlinearcircuits. The module has no firmware; its published build
guide was used to understand how it behaves.

In Logic: a MIDI FX slot of a Software Instrument track, **Audio Units > particledots > CELLOMATA 1015**.

Status: **version 0.2.0, finished.** Both planned milestones are done. Milestone 1 (0.1.0) was tested in Logic on 2026-12-22 on both Macs
(M4 Mac mini and Intel Mac); milestone 2 (0.2.0: the melody, presets, Swing and Glide) on 2026-12-22 on the Intel Mac. Everything
worked.

## What it does

Put it above an instrument and press Play. On every step each cell looks at its neighbours above, below, left and right and
decides whether to be alive or not. A cell that comes alive starts its note; the note ends when the cell dies. Three values
that follow the pattern go out as MIDI CC, which a Scripter mapper moves onto any knob on the same track. It runs only while
Logic plays.

## The controls

| Control | What it does |
|---|---|
| Step | How long a step is: 4 bars to 1/32, triplets included. |
| Restart | The grid begins again from the start pattern every 1 to 32 bars. Off: only at bar 1. |
| Cell order | *Ripple*: the cells are worked out one after another; almost every start runs 2047 steps before it repeats (over 8 minutes at 1/8 and 120 bpm). *Together*: all at the same instant; every start settles to a still pattern within 6 steps, until the next seed. |
| Swing | Makes every second step late, by up to a third of a step (100% = triplet swing). Counted from the last restart. |
| Auto seed | A seed into one corner every 1/4 to 8 bars. Which corner depends only on Variation and the place in the song. |
| Variation | 1 to 99: other corners. Dimmed when Auto seed is Off. |
| Keys you play | *Seed a corner* (your notes are not heard themselves), *Seed, and pass through*, or *Pass through only*. C, E, G# seed corner 1; C#, F, A corner 2; D, F#, A# corner 3; D#, G, B corner 4. |
| Buttons 1 to 4 | Seed a corner while held. They glow whenever their corner is seeded. |
| The grid | Lit = alive. Logic stopped: a click draws the start pattern (marked with dots, saved with the project). Playing: a click flips the cell at once. |
| The 16 pads | Each cell's note. Drag up or down for another note of the scale (0 to 47 steps above the lowest note); double-click for its own; click the lamp to switch the cell's note off or on. |
| Scale, Key, Lowest note | The 28 scales of the other particledots plugins. The pads climb the scale from the lowest note. |
| A cell's note | *Held*: until the cell goes dark. *Every step*: struck again on every step while alive; Length sets how long. |
| New notes | At most this many notes begin on one step (1 to 16; which cells come first goes round). 16 = every cell, as on the module. |
| Velocity, Channel | For all notes. |
| Top half, Bottom half, Whole grid | The three values, each with its switch, a scope of the last 13 steps, and the CC channel. |
| Glide | How much of a step the three values take to get to the next one, in a straight line: Off (they jump, as on the module) to 100%. |
| Melody on | One more voice. On each step one of the three values (From: Top, Bottom or Whole) picks a note of the scale: 0 = the lowest note, 100% = the top of the Range. |
| Plays | *When it changes*: a new note only when the note is another one. *On every step*: struck on every step. Either way it is held until the next. A half (or grid) that is all dark is a rest. |
| Lowest, Range, Channel | The melody's lowest note (the Key in that octave), 1 to 4 octaves, and its MIDI channel (2). Its note is shown in the frame's top line. |
| Preset | Init and twelve presets, below. |
| Zoom | 75% to 200%, saved with the project. |

An instrument that listens to all channels plays the melody together with the cells. To hear it alone, switch the cells' lamps off or
load the preset Lone Voice.

### The presets

A preset sets the clock, the seeds, the start pattern, the notes, the melody, Swing and Glide. It never changes Scale, Key, the three
channels, the three CV switches or Keys you play. Choosing the same one again undoes your changes to it. Opening a project never
loads one: the saved settings count. (If the Preset control is automated, the other controls follow a moment later.)

| Preset | What it is |
|---|---|
| Init | The defaults. |
| Slow Cloud | Half notes that melt into each other; the values glide all the way. Pads. |
| Pluck Rain | Single short notes on every sixteenth. |
| Two Halves | The top half plays low, the bottom half high. |
| Bass Cells | One low note at a time, with some swing and rests. |
| High Sparks | Fast, high and scattered, on sixteenth triplets. |
| Settling | Cell order Together: every seed is a ripple that comes to rest. |
| Long Run | From bar 1 with no seeds and no restarts: 2047 steps before it repeats. |
| Bar Machine | The same bar over and over; draw another start pattern for another bar. |
| Triplet Drift | Held notes over eighth-note triplets. |
| Corner Dance | Only the four corners sound, seeded on every beat, with swing. |
| Wide Chords | A new four-note chord on every bar, spread wide. |
| Lone Voice | Only the melody. |

## The same place plays the same notes

- The grid at any place is worked out from the last restart: the start pattern, then one step after another with the automatic
  seeds. So any start, jump or cycle lands on the same notes, at any buffer size. Changing Step, Restart, Cell order, Auto
  seed, Variation or the start pattern while playing works it out afresh from the next step.
- In Held, starting in the middle of a step starts the notes that would be sounding there.
- Keys and buttons act on the steps that follow them, until the next restart. A key exactly on a step acts on the next step (so
  a sample of rounding in Logic cannot change the result). If you start playing between two restarts, keys recorded earlier in
  that stretch have not been heard, so that stretch can differ until the next restart.
- Cells flipped by hand while playing last until the next restart and are not saved. The start pattern is saved.
- Swing and Glide are part of it: a start halfway lands on the same late steps, the same values and the same melody note.
- Bars are counted in the time signature at the playhead, as if the whole song were in it.

## Notes and other MIDI

- Every note-on is remembered with its channel and pitch and ended from that record. Changing the scale, a pad, the channel or
  the velocity acts from each cell's next note; switching a cell off ends its note at once.
- Stop, a jump, the end of the cycle, a restart, bypass, a reset and All Notes Off end every note CELLOMATA has on.
- Two voices on the same note and channel: the second strikes it again; it ends when both have let go. A key passed through on the same note
  keeps it until the key is released.
- Everything that is not a key passes through unchanged, at its own sample. No latency.

## The three values in Logic

| Value | Top half (cells 1 to 8) | Bottom half (9 to 16) | Whole grid |
|---|---|---|---|
| coarse CC + fine CC | 24 + 56 | 25 + 57 | 26 + 58 |

On MIDI channel 5, which no other particledots plugin uses. Each cell adds its own share to its half: 3.3, 4.9, 7.1, 4.1 % for
the outer row and 10.1, 33.3, 22.2, 15.1 % for the inner one (in the bottom half the inner row runs 15.1, 33.3, 22.2, 10.1 %), from
the resistors in the build guide. A value is sent when it
has moved by 0.2% or after 100 ms, and stays where it is on Stop. With Glide on it is sent all the way, at most once
every 6 ms and once per audio block, and lands exactly. An output switched off sends 0 once.

The **CELLOMATA Mapper** (a Scripter script, in the download as `CELLOMATA Mapper (paste into Scripter).txt`, source in
`tools/mapper/`) sits in a MIDI FX slot below. It has 8 lanes: a Source, a Target (*Learn plug-in parameter*), Min % and Max %.
`INSTALL.txt` has the steps. Two particledots plugins on one track must be set to different MIDI channels.

## From the module to the plugin

| Module | Plugin |
|---|---|
| Clock input | Logic's tempo and song position, Step |
| Seed 1 to 4 (corners) | The four buttons, the keys you play, Auto seed |
| 16 gate outputs | 16 notes |
| CV1, CV2, CV ALL | Top half, Bottom half, Whole grid |

**From the build guide** (the circuit drawing on its page 4): which cells feed which; the corners follow rule 90 and add the seed,
the others rule 150; nothing beyond the edges; a seed is a level (held, it flips its corner on every step); the weights of the
three values.

**This version's own choices, not the module's:**
- *Ripple.* Worked out all at once per clock, the drawn circuit freezes within 6 steps, yet the guide says a run lasts minutes to
  hours. The likely reason is that the chips go on reacting to each other during each clock pulse; that is not published. Ripple
  keeps the drawn wiring and works out the cells in a fixed order (2 3 7 4 6 8 10 12 16 15 14 13 11 9 5 1).
- Restart, the start pattern, Auto seed and Variation; which key seeds which corner; a short key waits for the next step.
- Notes, New notes, Every step and Length; the melody, Swing, Glide and the presets; the values run from 0 to 100% without flattening at the top.

## Left out

- Pitch Snap: every pitch is already a scale step. The Scale menu has no Off for the same reason (Chromatic is in it).

## Later (ideas, not built unless asked)

- Running while Logic is stopped.
- A grid that wraps round at its edges.
- Velocity following the pattern.
- One click to switch all sixteen cells off or on.

## The panel

The "gold sections" look of Anamnesis 0.3.1 (`Style.h` copied; only the panel's size and the title's text and place differ), 960 x 716
units. Blue lamps are the only colour and mean "on" or "chosen". Gold flow lines show how it works: the clock steps the cells, seeds go
round to the four corners, the cells feed the notes and the three values, and the values feed the melody. The fixed artwork is
drawn once into a stored picture; 30 times a second each live part looks at the plugin and redraws itself only if it changed.

## Folders

| Folder | What it is |
|---|---|
| `engine/` | The engine, plain C++: `Grid.h` (the cells), `Engine` (place, seeds, notes, melody, values), `Presets.h`, `Scales.h` (from COMPLICATOR), `CcStream` (from Func Tione, unchanged except the namespace). |
| `plugin/` | What Logic sees, the control list (`Parameters`) and the panel (`PluginEditor`, `Controls`, `Style`; fonts with their licences). |
| `check/` | `CelloCheck`: tests the plugin layer without a host; `golden/` holds the control list and a saved state of each version. |
| `tools/` | The mapper, the shared installer, `INSTALL.txt`. |

## Checks run on every push (each one can turn the build red)

- **Engine test** (Linux, Apple Silicon and Intel): the wiring against the drawing and all 65,536 grids; the same place plays the same notes for
  260 random settings from 780 random starts, at four block sizes and three sample rates; cycles, jumps, tempo changes; keys on the grid with
  rounding either way; seeds, clicks, passing through; Swing, Glide, the melody; New notes, Length, muting; the CC values; a stuck-note fuzz; CPU (limit 0.5% of
  one core at the busiest settings).
- **Unchanged test**: with the milestone 2 controls off, every message is identical to a frozen copy of the 0.1.0 engine
  (`engine/tests/frozen-0.1.0/`) over 400 rough random sessions.
- **Mapper test**: the real script on the engine's real stream, also chained with the Func Tione and Ogdoad mappers in every order.
- **Plugin-layer check**: golden control list and a saved state of every version; the presets (what each sets, what it leaves alone, notes in every bar); the MIDI path byte for byte; every control automated at once with stops,
  jumps, resets and bypass; the panel at five zooms (title in the drawn pixels, every text and menu entry fits, nothing touches or overlaps,
  every control moves only its own parameter); drawing cost. Pictures: artifact **CELLOMATA1015-panel-pictures**.
- **macOS build**: universal, macOS 11 or newer, ad-hoc signed; `auval -v aumi Clma Pdot` on Apple Silicon and on Intel; pluginval at strictness 5
  (AU and VST3); the name as macOS reads it; the package.

## Fixed names

Plugin code `Clma`, manufacturer `Pdot`, bundle id `com.particledots.cellomata1015`, AU type `aumi`, bundle `Cellomata1015`. The 64
controls (ids, order, ranges, menu lists) are in `check/golden/layout-0.1.0.txt` and never change; new ones are only added at the end.
