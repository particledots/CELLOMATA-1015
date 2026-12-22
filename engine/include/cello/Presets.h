// The factory presets: Init and twelve of our own. Their names and order were fixed in 0.1.0 (the Preset control's menu).
//
// A preset sets how the grid runs, what the cells and the melody play, and the feel. It never touches Scale or Key, nor
// what belongs to the track: the three channels, the three CV switches, Keys you play, the seed buttons, the zoom.
// The cells' notes are scale steps, so every preset works in every scale.

#pragma once

#include "cello/Engine.h"

namespace cello
{
namespace presets
{
    inline constexpr int kNum = 13;
    inline constexpr const char* kNames[kNum] = { "Init", "Slow Cloud", "Pluck Rain", "Two Halves", "Bass Cells", "High Sparks", "Settling",
                                                  "Long Run", "Bar Machine", "Triplet Drift", "Corner Dance", "Wide Chords", "Lone Voice" };

    // Cells by their numbers on the panel's rows, top to bottom: '#' = on.
    constexpr std::uint16_t cells (const char* rows)
    {
        unsigned m = 0;
        int i = 0;
        for (const char* c = rows; *c != 0 && i < kCells; ++c)
            if (*c == '#' || *c == '.') { if (*c == '#') m |= 1u << i; ++i; }
        return (std::uint16_t) m;
    }

    inline Settings make (int preset)
    {
        Settings s;                                              // Init: every default
        auto notes = [&s] (std::initializer_list<int> l) { int i = 0; for (int n : l) s.noteStep[i++] = n; };
        switch (preset)
        {
            case 1:  // Slow Cloud: half notes that melt into each other
                s.step = step2; s.restart = restart16; s.autoSeed = auto2Bars; s.variation = 4; s.startCells = cells (".... .##. .... ....");
                s.octave = 3; s.velocity = 62; s.newNotes = 2; s.glide = 5;
                notes ({ 0, 2, 4, 6, 1, 3, 5, 7, 2, 4, 6, 8, 3, 5, 7, 9 });
                break;
            case 2:  // Pluck Rain: single short notes on sixteenths
                s.step = step16; s.restart = restart4; s.autoSeed = autoBar; s.variation = 7; s.startCells = cells ("...# .... .#.. ....");
                s.octave = 3; s.velocity = 88; s.noteMode = noteEveryStep; s.lengthPercent = 25; s.newNotes = 1;
                break;
            case 3:  // Two Halves: the top half plays low, the bottom half high
                s.step = step8; s.restart = restart8; s.autoSeed = autoBar; s.variation = 12; s.startCells = cells ("#... .... .... ...#");
                s.octave = 1; s.velocity = 90; s.newNotes = 2; s.cellsOn = cells ("#..# .#.. #### ####");
                notes ({ 0, 1, 2, 3, 4, 5, 2, 0, 15, 16, 17, 18, 19, 20, 21, 22 });
                break;
            case 4:  // Bass Cells: one low note at a time, with some swing
                s.step = step8; s.restart = restart2; s.autoSeed = autoHalf; s.variation = 3; s.startCells = cells (".#.. #... .... ....");
                s.octave = 1; s.velocity = 104; s.noteMode = noteEveryStep; s.lengthPercent = 70; s.newNotes = 1; s.swing = 50;
                s.cellsOn = cells ("#... .#.# .... ....");
                notes ({ 0, 0, 2, 0, 3, 3, 4, 4, 0, 1, 2, 3, 4, 5, 6, 7 });
                break;
            case 5:  // High Sparks: fast, short, high and scattered
                s.step = step16T; s.restart = restart4; s.autoSeed = autoHalf; s.variation = 21; s.startCells = cells ("#..# .... .... #..#");
                s.octave = 5; s.velocity = 70; s.newNotes = 1; s.cellsOn = cells ("#... ..#. #... .#.#");
                notes ({ 0, 1, 2, 3, 4, 5, 6, 7, 1, 3, 5, 7, 2, 4, 6, 8 });
                break;
            case 6:  // Settling: every seed is a ripple that comes to rest
                s.step = step8; s.order = orderTogether; s.restart = restart4; s.autoSeed = autoBar; s.variation = 5; s.startCells = cells ("#... .... .... ....");
                s.velocity = 84; s.newNotes = 3;
                break;
            case 7:  // Long Run: from bar 1, no seeds, no restarts: 2047 steps before it repeats
                s.step = step8; s.restart = restartOff; s.autoSeed = autoOff; s.startCells = cells (".... ..#. .... ....");
                s.velocity = 88; s.newNotes = 2;
                break;
            case 8:  // Bar Machine: the same bar over and over; draw another start pattern for another bar
                s.step = step16; s.restart = restart1; s.autoSeed = autoOff; s.startCells = cells (".#.. .... .##. ....");
                s.velocity = 98; s.newNotes = 2; s.cellsOn = cells ("#.#. .#.# #.#. .#..");
                notes ({ 0, 5, 7, 10, 2, 0, 5, 9, 4, 7, 0, 12, 5, 10, 3, 14 });
                break;
            case 9:  // Triplet Drift: held notes over eighth-note triplets
                s.step = step8T; s.restart = restart8; s.autoSeed = auto2Bars; s.variation = 9; s.startCells = cells (".... #... ...# ....");
                s.octave = 3; s.velocity = 78; s.newNotes = 1; s.glide = 3;
                break;
            case 10: // Corner Dance: only the four corners sound, seeded on every beat
                s.step = step16; s.restart = restart2; s.autoSeed = autoQuarter; s.variation = 14; s.startCells = cells ("#... .... .... ...#");
                s.velocity = 100; s.newNotes = 2; s.swing = 60;
                s.cellsOn = cells ("#..# .... .... #..#");
                notes ({ 0, 1, 2, 5, 4, 5, 6, 7, 8, 9, 10, 11, 7, 13, 14, 10 });
                break;
            case 11: // Wide Chords: a new chord on every bar, over three octaves and more
                s.step = stepBar; s.restart = restart8; s.autoSeed = autoBar; s.variation = 2; s.startCells = cells ("#... ..#. .#.. ...#");
                s.octave = 1; s.velocity = 74; s.noteMode = noteEveryStep; s.lengthPercent = 100; s.newNotes = 4; s.glide = 5;
                notes ({ 0, 5, 7, 9, 2, 11, 12, 14, 4, 13, 15, 10, 5, 16, 17, 19 });
                break;
            case 12: // Lone Voice: only the melody
                s.step = step8; s.restart = restart8; s.autoSeed = autoBar; s.variation = 6; s.startCells = cells (".... .#.. .... ..#.");
                s.cellsOn = 0; s.velocity = 92; s.swing = 30; s.melodyOn = true; s.melodyFrom = valueWhole; s.melodyPlays = melodyOnChange;
                s.melodyOctave = 2; s.melodyRange = 3;
                break;
            default: break;
        }
        return s;
    }

    // These settings with the preset in them; what a preset leaves alone stays as it is.
    inline Settings apply (int preset, const Settings& now)
    {
        Settings s = make (preset);
        s.scale = now.scale;
        s.key = now.key;
        s.noteChannel = now.noteChannel;
        s.melodyChannel = now.melodyChannel;
        s.ccChannel = now.ccChannel;
        s.keys = now.keys;
        for (int i = 0; i < kNumValues; ++i) s.valueOn[i] = now.valueOn[i];
        for (int i = 0; i < kCorners; ++i) s.seedButton[i] = now.seedButton[i];
        return s;
    }
}
}
