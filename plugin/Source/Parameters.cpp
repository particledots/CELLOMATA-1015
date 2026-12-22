#include "Parameters.h"
#include <cello/Scales.h>

namespace CelloParams
{
const juce::StringArray stepNames     { "4 bars", "2 bars", "1 bar", "1/2", "1/2T", "1/4", "1/4T", "1/8", "1/8T", "1/16", "1/16T", "1/32" };
const juce::StringArray orderNames    { "Ripple", "Together" };
const juce::StringArray restartNames  { "Off", "1 bar", "2 bars", "4 bars", "8 bars", "16 bars", "32 bars" };
const juce::StringArray keysNames     { "Seed a corner", "Seed, and pass through", "Pass through only" };
const juce::StringArray autoSeedNames { "Off", "1/4", "1/2", "1 bar", "2 bars", "4 bars", "8 bars" };
const juce::StringArray keyNames      { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
const juce::StringArray noteModeNames { "Held", "Every step" };
const juce::StringArray glideNames    { "Off", "10%", "25%", "50%", "75%", "100%" };
const juce::StringArray melodyFromNames  { "Top", "Bottom", "Whole" };
const juce::StringArray melodyPlaysNames { "On every step", "When it changes" };
const juce::StringArray melodyRangeNames { "1 octave", "2 octaves", "3 octaves", "4 octaves" };
const juce::StringArray presetNames   { "Init", "Slow Cloud", "Pluck Rain", "Two Halves", "Bass Cells", "High Sparks", "Settling",
                                        "Long Run", "Bar Machine", "Triplet Drift", "Corner Dance", "Wide Chords", "Lone Voice" };

juce::StringArray scaleNames()
{
    juce::StringArray a;
    for (const auto& s : cello::scales::kScales) a.add (s.name);
    return a;
}
juce::String noteId (int cell) { return "note" + juce::String (cell + 1); }
juce::String onId (int cell)   { return "on" + juce::String (cell + 1); }
juce::String noteName (int pitch) { return juce::MidiMessage::getMidiNoteName (pitch, true, true, 3); }

using Layout = juce::AudioProcessorValueTreeState::ParameterLayout;

static void addChoice (Layout& l, const juce::String& id, const juce::String& name, const juce::StringArray& items, int def)
{
    l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { id, 1 }, name, items, def));
}
static void addBool (Layout& l, const juce::String& id, const juce::String& name, bool def)
{
    l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { id, 1 }, name, def));
}
static void addInt (Layout& l, const juce::String& id, const juce::String& name, int lo, int hi, int def, const juce::String& unit = {})
{
    l.add (std::make_unique<juce::AudioParameterInt> (juce::ParameterID { id, 1 }, name, lo, hi, def,
                                                      juce::AudioParameterIntAttributes().withLabel (unit)));
}

Layout createLayout()
{
    const cello::Settings d;
    Layout l;
    addChoice (l, step, "Step", stepNames, d.step);
    addChoice (l, order, "Cell order", orderNames, d.order);
    addChoice (l, restart, "Restart", restartNames, d.restart);
    for (int i = 0; i < 4; ++i) addBool (l, seedIds[i], "Seed " + juce::String (i + 1), false);
    addChoice (l, keys, "Keys you play", keysNames, d.keys);
    addChoice (l, autoSeed, "Auto seed", autoSeedNames, d.autoSeed);
    addInt (l, variation, "Variation", 1, 99, d.variation);
    addInt (l, startCells, "Start pattern", 0, 65535, d.startCells);
    for (int i = 0; i < 16; ++i) addInt (l, noteId (i), "Cell " + juce::String (i + 1) + " note", 0, cello::kMaxNoteStep, d.noteStep[i]);
    for (int i = 0; i < 16; ++i) addBool (l, onId (i), "Cell " + juce::String (i + 1) + " on", true);
    addChoice (l, scale, "Scale", scaleNames(), d.scale);
    addChoice (l, key, "Key", keyNames, d.key);
    addInt (l, octave, "Lowest octave", 0, 6, d.octave);
    addInt (l, velocity, "Velocity", 1, 127, d.velocity);
    addChoice (l, noteMode, "A cell's note", noteModeNames, d.noteMode);
    addInt (l, length, "Length", 5, 100, d.lengthPercent, "%");
    addInt (l, newNotes, "New notes", 1, 16, d.newNotes);
    addInt (l, noteChannel, "Note channel", 1, 16, d.noteChannel);
    static const char* const valueNames[3] = { "Top half out", "Bottom half out", "Whole grid out" };
    for (int i = 0; i < 3; ++i) addBool (l, valueOnIds[i], valueNames[i], true);
    addInt (l, ccChannel, "CC channel", 1, 16, d.ccChannel);
    // Milestone 2
    addInt (l, swing, "Swing", 0, 100, 0, "%");
    addChoice (l, glide, "Glide", glideNames, 0);
    addBool (l, melodyOn, "Melody on", false);
    addChoice (l, melodyFrom, "Melody from", melodyFromNames, 2);
    addChoice (l, melodyPlays, "Melody plays", melodyPlaysNames, 1);
    addInt (l, melodyOctave, "Melody lowest octave", 0, 6, 3);
    addChoice (l, melodyRange, "Melody range", melodyRangeNames, 1);
    addInt (l, melodyChannel, "Melody channel", 1, 16, 2);
    // "Meta": it moves other controls. Apple's validator insists that such a control says so.
    l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { preset, 1 }, "Preset", presetNames, 0,
                                                         juce::AudioParameterChoiceAttributes().withMeta (true)));
    return l;
}

Reader::Reader (juce::AudioProcessorValueTreeState& a)
{
    auto at = [&] (int i, const juce::String& id) { v[i] = a.getRawParameterValue (id); jassert (v[i] != nullptr); };
    at (iStep, step); at (iOrder, order); at (iRestart, restart);
    for (int i = 0; i < 4; ++i) at (iSeed1 + i, seedIds[i]);
    at (iKeys, keys); at (iAuto, autoSeed); at (iVariation, variation); at (iStart, startCells);
    for (int i = 0; i < 16; ++i) { at (iNote1 + i, noteId (i)); at (iOn1 + i, onId (i)); }
    at (iScale, scale); at (iKey, key); at (iOctave, octave); at (iVelocity, velocity); at (iNoteMode, noteMode);
    at (iLength, length); at (iNewNotes, newNotes); at (iNoteChannel, noteChannel);
    for (int i = 0; i < 3; ++i) at (iValue1 + i, valueOnIds[i]);
    at (iCcChannel, ccChannel);
    at (iSwing, swing); at (iGlide, glide); at (iMelodyOn, melodyOn); at (iMelodyFrom, melodyFrom); at (iMelodyPlays, melodyPlays);
    at (iMelodyOctave, melodyOctave); at (iMelodyRange, melodyRange); at (iMelodyChannel, melodyChannel);
}

cello::Settings Reader::read() const
{
    cello::Settings s;
    s.step = get (iStep); s.order = get (iOrder); s.restart = get (iRestart);
    for (int i = 0; i < 4; ++i) s.seedButton[i] = v[iSeed1 + i]->load() >= 0.5f;
    s.keys = get (iKeys); s.autoSeed = get (iAuto); s.variation = get (iVariation); s.startCells = start();
    unsigned on = 0;
    for (int i = 0; i < 16; ++i)
    {
        s.noteStep[i] = get (iNote1 + i);
        if (v[iOn1 + i]->load() >= 0.5f) on |= 1u << i;
    }
    s.cellsOn = (std::uint16_t) on;
    s.scale = get (iScale); s.key = get (iKey); s.octave = get (iOctave); s.velocity = get (iVelocity); s.noteMode = get (iNoteMode);
    s.lengthPercent = get (iLength); s.newNotes = get (iNewNotes); s.noteChannel = get (iNoteChannel);
    for (int i = 0; i < 3; ++i) s.valueOn[i] = v[iValue1 + i]->load() >= 0.5f;
    s.ccChannel = get (iCcChannel);
    s.swing = get (iSwing); s.glide = get (iGlide); s.melodyOn = v[iMelodyOn]->load() >= 0.5f; s.melodyFrom = get (iMelodyFrom);
    s.melodyPlays = get (iMelodyPlays); s.melodyOctave = get (iMelodyOctave); s.melodyRange = get (iMelodyRange) + 1; s.melodyChannel = get (iMelodyChannel);
    return s;
}

void write (juce::AudioProcessorValueTreeState& a, const cello::Settings& s)
{
    auto set = [&a] (const juce::String& id, int value)
    {
        auto* p = a.getParameter (id);
        if (p == nullptr || juce::roundToInt (p->convertFrom0to1 (p->getValue())) == value) return;
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 ((float) value));
        p->endChangeGesture();
    };
    set (step, s.step); set (order, s.order); set (restart, s.restart); set (keys, s.keys); set (autoSeed, s.autoSeed);
    set (variation, s.variation); set (startCells, s.startCells);
    for (int i = 0; i < 16; ++i) { set (noteId (i), s.noteStep[i]); set (onId (i), (s.cellsOn >> i) & 1); }
    set (scale, s.scale); set (key, s.key); set (octave, s.octave); set (velocity, s.velocity); set (noteMode, s.noteMode);
    set (length, s.lengthPercent); set (newNotes, s.newNotes); set (noteChannel, s.noteChannel);
    for (int i = 0; i < 3; ++i) set (valueOnIds[i], s.valueOn[i] ? 1 : 0);
    set (ccChannel, s.ccChannel);
    set (swing, s.swing); set (glide, s.glide); set (melodyOn, s.melodyOn ? 1 : 0); set (melodyFrom, s.melodyFrom); set (melodyPlays, s.melodyPlays);
    set (melodyOctave, s.melodyOctave); set (melodyRange, s.melodyRange - 1); set (melodyChannel, s.melodyChannel);
}
}
