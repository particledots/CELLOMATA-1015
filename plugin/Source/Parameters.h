// Every control of CELLOMATA 1015, as Logic sees it.
//
// IMPORTANT: these ids, their order, ranges and menu lists were fixed in the first build (0.1.0) and must never change.
// Saved projects and automation refer to them. The controls marked M2 did nothing in 0.1.0 and work since 0.2.0.
// If something must be added one day, add it at the END with ParameterID version 2.

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <cello/Engine.h>
#include <cello/Presets.h>

namespace CelloParams
{
    inline constexpr const char* step        = "step";
    inline constexpr const char* order       = "order";
    inline constexpr const char* restart     = "restart";
    inline constexpr const char* seedIds[4]  = { "seed1", "seed2", "seed3", "seed4" };     // momentary; never saved as held
    inline constexpr const char* keys        = "keys";
    inline constexpr const char* autoSeed    = "autoSeed";
    inline constexpr const char* variation   = "variation";
    inline constexpr const char* startCells  = "startCells";      // bit 0 = cell 1 .. bit 15 = cell 16
    juce::String noteId (int cell);                               // note1 .. note16: scale steps above the lowest note
    juce::String onId (int cell);                                 // on1 .. on16
    inline constexpr const char* scale       = "scale";
    inline constexpr const char* key         = "key";
    inline constexpr const char* octave      = "octave";          // the lowest note: Key in this octave
    inline constexpr const char* velocity    = "velocity";
    inline constexpr const char* noteMode    = "noteMode";
    inline constexpr const char* length      = "length";
    inline constexpr const char* newNotes    = "newNotes";
    inline constexpr const char* noteChannel = "noteChannel";
    inline constexpr const char* valueOnIds[3] = { "topOn", "bottomOn", "wholeOn" };
    inline constexpr const char* ccChannel   = "ccChannel";
    // M2
    inline constexpr const char* swing         = "swing";
    inline constexpr const char* glide         = "glide";
    inline constexpr const char* melodyOn      = "melodyOn";
    inline constexpr const char* melodyFrom    = "melodyFrom";
    inline constexpr const char* melodyPlays   = "melodyPlays";
    inline constexpr const char* melodyOctave  = "melodyOctave";
    inline constexpr const char* melodyRange   = "melodyRange";
    inline constexpr const char* melodyChannel = "melodyChannel";
    inline constexpr const char* preset        = "preset";

    inline constexpr int kNumControls = 64;

    extern const juce::StringArray stepNames, orderNames, restartNames, keysNames, autoSeedNames, keyNames, noteModeNames,
                                   glideNames, melodyFromNames, melodyPlaysNames, melodyRangeNames, presetNames;
    juce::StringArray scaleNames();

    juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    // Reads every control the engine uses, without looking anything up by name while audio runs.
    class Reader
    {
    public:
        explicit Reader (juce::AudioProcessorValueTreeState&);
        cello::Settings read() const;
        int glideNow() const { return get (iGlide); }
        std::uint16_t start() const { return (std::uint16_t) get (iStart); }
    private:
        enum { iStep, iOrder, iRestart, iSeed1, iKeys = iSeed1 + 4, iAuto, iVariation, iStart, iNote1, iOn1 = iNote1 + 16, iScale = iOn1 + 16,
               iKey, iOctave, iVelocity, iNoteMode, iLength, iNewNotes, iNoteChannel, iValue1, iCcChannel = iValue1 + 3,
               iSwing, iGlide, iMelodyOn, iMelodyFrom, iMelodyPlays, iMelodyOctave, iMelodyRange, iMelodyChannel, kNum };
        int get (int i) const { return juce::roundToInt (v[i]->load()); }
        std::atomic<float>* v[kNum] {};
    };

    // Moves the controls to these settings (message thread). Only those that differ are touched.
    void write (juce::AudioProcessorValueTreeState&, const cello::Settings&);

    juce::String noteName (int pitch);      // "C2" = 48, as Logic writes it
}
