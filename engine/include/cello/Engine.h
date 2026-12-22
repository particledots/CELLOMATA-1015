// The CELLOMATA engine: the host's song position and incoming MIDI in; notes and CC out. Plain C++17, no JUCE, no
// memory allocation while it runs.
//
// Rules (also in the README):
//   - Time is counted in ticks, 4800 to a quarter note, from bar 1. Every step length is a whole number of ticks.
//   - The song is cut into stretches by Restart. A stretch begins with the start pattern (its step 0); every later step
//     is one step of the grid. So the grid at any place is worked out from the start of its stretch: any start, jump or
//     cycle lands on the same notes.
//   - Automatic seeds depend only on Variation and the place in the song.
//   - Keys and seed buttons act on the steps after them, until the next restart. A key counts for a step if it was
//     struck earlier than kSeedLead before it: keys exactly on a step act on the next one, whichever side of the step the
//     host's rounding puts them.
//   - Cells flipped by hand change the running grid at once, until the next restart.
//   - Swing delays every second step, counted from the start of the stretch, by up to a third of a step. A new Swing
//     setting counts from the next step on, so no step is lost or doubled.
//   - Glide moves the three values to the next step's in a straight line over part of the step.
//   - The melody is one more voice: each step's value picks a note of the scale. A half (or grid) that is all dark is a rest.
//   - Every note-on is remembered with its channel and pitch and ended from that record, so changing a control can never
//     leave a note on.

#pragma once

#include "cello/CcStream.h"
#include "cello/Grid.h"

#include <array>
#include <cstdint>

namespace cello
{
    using Tick = std::int64_t;
    inline constexpr int kTicksPerQuarter = 4800;

    // ---- the menus -------------------------------------------------------------------------------------------------
    enum Step { step4Bars, step2Bars, stepBar, step2, step2T, step4, step4T, step8, step8T, step16, step16T, step32, kNumSteps };
    enum Restart { restartOff, restart1, restart2, restart4, restart8, restart16, restart32, kNumRestarts };
    enum AutoSeed { autoOff, autoQuarter, autoHalf, autoBar, auto2Bars, auto4Bars, auto8Bars, kNumAutoSeeds };
    enum Keys { keysSeed, keysSeedAndPass, keysPass };
    enum NoteMode { noteHeld, noteEveryStep };
    enum MelodyPlays { melodyEveryStep, melodyOnChange };
    inline constexpr int kNumGlides = 6;
    inline constexpr double kGlides[kNumGlides] = { 0.0, 0.10, 0.25, 0.50, 0.75, 1.0 };      // parts of a step

    Tick stepTicks (int step, Tick barTicks);
    Tick restartTicks (int restart, Tick barTicks);      // 0 = Off
    Tick autoTicks (int autoSeed, Tick barTicks);        // 0 = Off

    // ---- fixed MIDI numbers ------------------------------------------------------------------------------------------
    inline constexpr int kDefaultCcChannel = 5;
    inline constexpr int kCoarseCc[kNumValues] = { 24, 25, 26 };
    inline constexpr int kFineCc[kNumValues]   = { 56, 57, 58 };

    inline constexpr int kMaxNoteStep = 47;              // a cell's note: 0..47 scale steps above the lowest note
    // The MIDI note of a scale step. octave 2 = C2 = 48 (Logic's names). Too high for MIDI: brought down by octaves.
    int pitchOf (int noteStep, int scale, int key, int octave);

    struct Settings
    {
        int step = step8, order = orderRipple, restart = restart4;
        bool seedButton[kCorners] = {};
        int keys = keysSeed, autoSeed = autoBar, variation = 1;
        std::uint16_t startCells = 0x0020;               // cell 6
        int noteStep[kCells] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15 };
        std::uint16_t cellsOn = 0xFFFF;
        int scale = 17, key = 0, octave = 2;             // Minor Pentatonic, C, C2
        int velocity = 96, noteMode = noteHeld, lengthPercent = 50, newNotes = 3, noteChannel = 1;
        bool valueOn[kNumValues] = { true, true, true };
        int ccChannel = kDefaultCcChannel;
        int swing = 0;                                   // 0..100 (100 = a third of a step: triplet swing)
        int glide = 0;                                   // an entry of kGlides
        bool melodyOn = false;
        int melodyFrom = valueWhole, melodyPlays = melodyOnChange, melodyOctave = 3, melodyRange = 2, melodyChannel = 2;
    };

    // The melody's note for this grid, or -1 for a rest.
    int melodyPitch (std::uint16_t cells, const Settings&);

    // What the host says at the start of an audio block.
    struct Block
    {
        bool playing = false, havePosition = false, looping = false;
        double ppq = 0.0;                                // quarter notes; bar 1 beat 1 = 0
        double bpm = 120.0, sampleRate = 48000.0;
        double loopStart = 0.0, loopEnd = 0.0;
        int beats = 4, beatUnit = 4;                     // the time signature
        int numSamples = 0;
    };

    // One incoming MIDI message, in time order. Everything that is not a note is "other".
    struct InputEvent
    {
        enum Type : std::uint8_t { noteOn, noteOff, allNotesOff, other };
        int offset = 0;
        Type type = other;
        std::uint8_t channel = 0;                        // 0..15
        std::uint8_t note = 0;
    };

    // Everything that goes out. Notes and passed messages come in time order, the CC after them (each has its own offset).
    struct Sink : MidiSink
    {
        virtual void pass (int eventIndex) = 0;          // the incoming message goes on unchanged
    };

    inline constexpr double kJumpTolerance  = 0.02;      // quarter notes: a bigger surprise in the position is a jump
    inline constexpr double kStartTolerance = 0.002;     // a step this far behind the start position still plays
    inline constexpr double kSeedLead       = 0.01;      // see the rules above
    inline constexpr Tick   kChaseRoom      = 48;        // starting this close before a step: wait for it

    class Engine
    {
    public:
        Engine();
        void prepare (double sampleRate);                // the next block ends every note and starts afresh

        // events: every incoming message of the block. flips: cells clicked since the last block (bit i = cell i).
        void process (const Settings&, const Block&, const InputEvent* events, int numEvents, std::uint16_t flips, Sink&);
        // Bypassed: ends every note; messages pass untouched. Afterwards it starts afresh from the song position.
        void bypass (const InputEvent* events, int numEvents, Sink&);
        void requestReset() { resetPending = true; }

        // For the panel and the tests.
        bool running() const { return isRunning; }
        std::uint16_t cells() const { return grid; }
        std::uint16_t sounding() const;                  // cells whose note is on
        int melodyNote() const { return voices[kMelodyVoice].on ? voices[kMelodyVoice].pitch : -1; }
        unsigned seedsNow() const { return seedsShown; } // the seeds that went into the last step
        Tick lastStepTick() const { return stepShown; }
        unsigned stepsPlayed() const { return stepCount; }
        const CcStream& ccStream() const { return stream; }

        // The grid at a place, worked out from the start of its stretch, with no keys or clicks (also used by the tests).
        std::uint16_t gridAt (const Settings&, Tick barTicks, Tick at) const;

        static int autoCorner (int variation, Tick index);      // which corner automatic seed number `index` goes to

    private:
        struct Stretch { Tick start, length; };                 // length 0 = no end
        struct Clock { Tick step = 1, restart = 0, autoSeed = 0, bar = 19200; };
        struct Key                                              // what the grid depends on; a change works it out again
        {
            Clock c; int order = 0, variation = 1; std::uint16_t start = 0;
            bool operator== (const Key& o) const
            {
                return c.step == o.c.step && c.restart == o.c.restart && c.autoSeed == o.c.autoSeed && c.bar == o.c.bar
                    && order == o.order && variation == o.variation && start == o.start;
            }
        };
        struct Voice { bool on = false; int channel = 1, pitch = 0; double off = -1.0; };    // off < 0: until the cell dies
        struct Segment { double from, to, qps; int offset, last; };
        struct SeedEvent { double at; std::uint8_t id; bool down; };                         // id: 0..127 note, 128.. button

        static Clock clockFor (const Settings&, Tick bar);
        static Stretch stretchAt (const Clock&, Tick t);
        static Tick nextStep (const Clock&, Tick from);                                      // the first step at or after
        static double swungTicks (const Clock&, Tick at, double swing);                      // when the step at `at` is heard
        std::uint16_t cellsBefore (const Key&, const Settings&, Tick at) const;              // the grid of the step before
        unsigned autoSeedsAt (const Key&, Tick at) const;
        static std::uint16_t pick (std::uint16_t from, int most, Tick n);
        void workOut (const Key&, const Settings&, Stretch, Tick n, std::uint16_t& cellsOut, std::uint16_t& chosenOut) const;

        static int offsetOf (double q, const Segment&);
        static constexpr int kMelodyVoice = kCells;
        void startVoice (int voice, int pitch, int channel, int offset, double off, const Settings&, Sink&);
        void startNote (int cell, int offset, double off, const Settings&, Sink&);
        void startMelody (int offset, const Settings&, Sink&);
        void endNote (int voice, int offset, Sink&);
        void endAll (int offset, Sink&);
        void playStep (const Settings&, Tick at, int offset, Sink&);
        void jumpTo (const Settings&, double q, const Segment&, Sink&);
        void render (const Settings&, const Segment&, const InputEvent*, int numEvents, int upTo, Sink&);
        void takeEvent (const InputEvent&, int index, double q, bool seeds, int keysMode, Sink&);
        void considerValues (int offset, double q, bool exactly = false);
        double valueNow (int which, double q) const;
        void glideFrom (const double (&from)[kNumValues], double start, double end);
        void queueSeed (double at, int id, bool down);
        void applySeed (const SeedEvent&);
        void forgetSeeds (bool keysToo);

        Stepper stepper;
        CcStream stream;

        // the grid
        std::uint16_t grid = 0, chosen = 0;              // chosen: cells whose note is (meant to be) held
        Key key;
        bool keyValid = false;
        Tick curStretch = 0, curN = -1, lastTick = 0, stepShown = 0;
        unsigned seedsShown = 0, stepCount = 0;

        // notes
        std::array<Voice, kCells + 1> voices {};         // the cells', then the melody's
        std::uint8_t voiceCount[17][128] {};             // our notes on, per channel (1..16) and pitch
        bool passedOn[16][128] {};                       // keys passed on and still down

        // the values: from .. to between two places in the song (quarter notes)
        double fromValue[kNumValues] = {}, toValue[kNumValues] = {}, glideStart = 0.0, glideEnd = 0.0;
        double swingNow = 0.0;                           // the part of a step the next off-beat step is late by

        // seeds
        static constexpr int kMaxSeedEvents = 512;
        std::array<SeedEvent, kMaxSeedEvents> seedQueue {};
        int seedCount = 0;
        bool keyDown[128] {};                            // by note number (all channels together)
        int cornerDown[kCorners] {};                     // keys and button holding each corner
        bool buttonDown[kCorners] {}, buttonSeen[kCorners] {};
        unsigned latched = 0;                            // struck since the last step

        // the position
        bool isRunning = false, resetPending = true;
        double expected = 0.0, overshoot = -1.0, previousQps = 0.0;
        int previousSamples = 0, eventIndex = 0;
        long long absSample = 0;
        double rate = 48000.0;
        int ccChannel = kDefaultCcChannel;
    };
}
