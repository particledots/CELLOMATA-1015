// CelloCheck: runs the plugin layer without a host. The build workflow runs it on every push and fails if any check
// fails. Built like Func Tione's and Anamnesis's checks.
//
//   1. The control list is exactly what each earlier version shipped (golden/layout-<version>.txt).
//   2. Projects saved by each earlier version load unchanged; the seed buttons never open held.
//   3. It is a MIDI effect: no audio buses, MIDI in and out, no latency, no tail, 64 controls.
//   4. The MIDI path: first load makes notes on Play; keys, controllers and sysex pass or stop as Keys you play says; CC on
//      channel 5. The presets: each loads what it should and leaves Scale, Key and the track's settings alone; opening a
//      project never loads one.
//   5. Heavy automation of every control, Stop, reset, bypass, a pause in Logic's calls: no note is left on.
//   6. The panel at five zooms: the title inside its ornaments (in the drawn pixels), every text fits and none touches
//      another or a control, no controls overlap, every menu entry fits, every control moves only its own parameter.
//   7. The panel shows what the plugin does: cells, seeds, notes, place; clicks draw or flip.
//   8. The fixed artwork is a stored picture; the live update is much lighter than drawing the whole panel; nothing is
//      redrawn when nothing changed.
//   --write-golden writes this version's golden files; --snapshot <folder> writes pictures of the panel.

#include "PluginEditor.h"
#include "PluginProcessor.h"
#include "Parameters.h"

#include <chrono>
#include <cstdio>
#include <functional>
#include <map>
#include <random>
#include <vector>

static int checks = 0, failures = 0;
#define CHECK(cond, ...)                                                   \
    do {                                                                   \
        ++checks;                                                          \
        if (! (cond)) {                                                    \
            std::printf ("FAIL line %d: %s   ", __LINE__, #cond);          \
            std::printf (__VA_ARGS__);                                     \
            std::printf ("\n");                                            \
            ++failures;                                                    \
        }                                                                  \
    } while (0)

using namespace CelloParams;
static const char* const kVersions[] = { "0.1.0", "0.2.0" };   // every version that shipped a golden list and state

static std::vector<juce::RangedAudioParameter*> allParams (CelloProcessor& proc)
{
    std::vector<juce::RangedAudioParameter*> v;
    for (auto* base : proc.getParameters())
        if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (base)) v.push_back (p);
    return v;
}
static juce::RangedAudioParameter* P (CelloProcessor& proc, const juce::String& id) { return proc.getValueTreeState().getParameter (id); }
static float realOf (CelloProcessor& proc, const juce::String& id) { return P (proc, id)->convertFrom0to1 (P (proc, id)->getValue()); }
static void setReal (CelloProcessor& proc, const juce::String& id, float v) { P (proc, id)->setValueNotifyingHost (P (proc, id)->convertTo0to1 (v)); }

struct Out { int pos; juce::MidiMessage m; };

// The plugin with a play head we can start, stop and move.
struct Runner final : juce::AudioPlayHead
{
    CelloProcessor proc;
    bool playing = false, looping = false;
    double ppq = 0.0, bpm = 120.0, sr = 48000.0, now = 0.0, loopStart = 0.0, loopEnd = 4.0;
    int beats = 4, unit = 4;
    std::map<std::pair<int, int>, bool> on;                     // what a synth has on
    std::vector<Out> last;

    Runner()
    {
        proc.clock = [this] { return now; };
        proc.setPlayHead (this);
        proc.setRateAndBufferSizeDetails (sr, 512);
        proc.prepareToPlay (sr, 512);
    }
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo i;
        i.setIsPlaying (playing);
        i.setPpqPosition (ppq);
        i.setBpm (bpm);
        i.setTimeSignature (TimeSignature { beats, unit });
        i.setIsLooping (looping);
        i.setLoopPoints (LoopPoints { loopStart, loopEnd });
        return i;
    }
    std::vector<Out>& block (juce::MidiBuffer midi = {}, int n = 512, bool bypassed = false)
    {
        juce::AudioBuffer<float> audio (0, n);
        if (bypassed) proc.processBlockBypassed (audio, midi); else proc.processBlock (audio, midi);
        last.clear();
        for (const auto meta : midi)
        {
            const auto m = meta.getMessage();
            last.push_back ({ meta.samplePosition, m });
            if (m.isNoteOn()) on[{ m.getChannel(), m.getNoteNumber() }] = true;
            if (m.isNoteOff()) on[{ m.getChannel(), m.getNoteNumber() }] = false;
            if (m.isAllNotesOff()) for (auto& k : on) if (k.first.first == m.getChannel()) k.second = false;
        }
        now += 1000.0 * n / sr;
        if (playing) { ppq += n * bpm / 60.0 / sr; if (looping && ppq >= loopEnd) ppq -= loopEnd - loopStart; }
        return last;
    }
    int notesOn() const { int n = 0; for (auto& k : on) n += k.second ? 1 : 0; return n; }
    void playTo (double q) { playing = true; while (ppq < q) block(); }
};
static juce::MidiBuffer one (const juce::MidiMessage& m, int pos = 0) { juce::MidiBuffer b; b.addEvent (m, pos); return b; }

// ------------------------------------------------------------------------------------------------ 1, 2. control list, old projects

static juce::StringArray dumpLayout (CelloProcessor& proc)
{
    juce::StringArray lines;
    int i = 0;
    for (auto* p : allParams (proc))
    {
        const auto& r = p->getNormalisableRange();
        juce::String line;
        line << i++ << " " << p->paramID << " v" << p->getVersionHint() << " | " << p->getName (100)
             << " | range " << juce::String (r.start, 3) << ".." << juce::String (r.end, 3) << " step " << juce::String (r.interval, 3)
             << " | default " << juce::String (p->convertFrom0to1 (p->getDefaultValue()), 3);
        if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (p)) line << " | choices " << c->choices.joinIntoString (";");
        if (dynamic_cast<juce::AudioParameterBool*> (p) != nullptr) line << " | switch";
        lines.add (line);
    }
    return lines;
}

// The value every control gets in a golden project: away from its default. Never change this for a shipped version.
static float goldenValue (juce::RangedAudioParameter* p, int i, const juce::String& version)
{
    const int n = juce::jmin (p->getNumSteps(), 1000);
    int k = version == "0.1.0" ? (i * 7 + 3) % n : (i * 5 + 2) % n;
    float v = (float) k / (float) (n - 1);
    if (std::abs (v - p->getDefaultValue()) < 1.0e-3f) v = (float) ((k + 1) % n) / (float) (n - 1);
    return p->convertTo0to1 (p->convertFrom0to1 (v));
}
static bool isSeed (juce::RangedAudioParameter* p) { return p->paramID.startsWith ("seed"); }

static void testControlList (const juce::File& dir, bool write)
{
    CelloProcessor proc;
    const auto now = dumpLayout (proc);
    if (write)
    {   // writes the golden files of THIS version only, and never overwrites a version that already shipped
        const juce::String version (JucePlugin_VersionString);
        const auto golden = dir.getChildFile ("layout-" + version + ".txt"), state = dir.getChildFile ("state-" + version + ".xml");
        if (golden.existsAsFile() || state.existsAsFile()) { std::printf ("golden files for %s already exist: not touched\n", version.toRawUTF8()); return; }
        golden.replaceWithText (now.joinIntoString ("\n") + "\n", false, false, "\n");
        auto params = allParams (proc);
        // the preset first: it moves other controls, which then get their own values
        for (int i = (int) params.size(); --i >= 0;) params[(size_t) i]->setValueNotifyingHost (goldenValue (params[(size_t) i], i, version));
        proc.setZoom (3);
        juce::MemoryBlock mb;
        proc.getStateInformation (mb);
        state.replaceWithText (juce::AudioProcessor::getXmlFromBinary (mb.getData(), (int) mb.getSize())->toString(), false, false, "\n");
        std::printf ("wrote %s (%d controls) and %s\n", golden.getFileName().toRawUTF8(), now.size(), state.getFileName().toRawUTF8());
        return;
    }
    for (const char* version : kVersions)
    {
        juce::StringArray old;
        old.addLines (dir.getChildFile (juce::String ("layout-") + version + ".txt").loadFileAsString());
        old.removeEmptyStrings();
        CHECK (old.size() >= kNumControls && now.size() >= old.size(), "%s shipped %d controls, now %d", version, old.size(), now.size());
        int same = 0;
        for (int i = 0; i < old.size() && i < now.size(); ++i)
        {
            if (old[i] == now[i]) ++same;
            else std::printf ("control %d differs from %s:\n   shipped: %s\n   now:     %s\n", i, version, old[i].toRawUTF8(), now[i].toRawUTF8());
        }
        CHECK (same == old.size(), "%d of %d controls identical to %s", same, old.size(), version);
        std::printf ("control list: %d controls, first %d identical to %s\n", now.size(), same, version);
    }
    for (int i = kNumControls; i < now.size(); ++i) CHECK (now[i].contains (" v2 "), "a control added after 0.1.0 must be version 2: %s", now[i].toRawUTF8());
}

static void testOldProjects (const juce::File& dir)
{
    for (const char* version : kVersions)
    {
        const auto xml = juce::parseXML (dir.getChildFile (juce::String ("state-") + version + ".xml"));
        CHECK (xml != nullptr, "golden state %s readable", version);
        if (xml == nullptr) continue;
        CHECK (xml->getStringAttribute ("pluginVersion") == version, "golden state is from %s", version);
        juce::MemoryBlock mb;
        juce::AudioProcessor::copyXmlToBinary (*xml, mb);
        Runner r;
        r.proc.setStateInformation (mb.getData(), (int) mb.getSize());
        auto params = allParams (r.proc);
        int same = 0;
        for (int i = 0; i < kNumControls; ++i)
        {
            auto* p = params[(size_t) i];
            const float want = isSeed (p) ? 0.0f : goldenValue (p, i, version);
            if (std::abs (p->convertFrom0to1 (p->getValue()) - p->convertFrom0to1 (want)) < 0.01f) ++same;
            else std::printf ("  %s: %f, saved %f\n", p->paramID.toRawUTF8(), p->getValue(), want);
        }
        CHECK (same == kNumControls, "project saved by %s: %d of %d controls restored (the seed buttons released)", version, same, kNumControls);
        CHECK (r.proc.getZoom() == 3, "its zoom too (%d)", r.proc.getZoom());
        juce::MemoryBlock again;
        r.proc.getStateInformation (again);
        CelloProcessor second;
        second.setStateInformation (again.getData(), (int) again.getSize());
        auto p2 = allParams (second);
        int same2 = 0;
        for (int i = 0; i < kNumControls; ++i) same2 += juce::approximatelyEqual (p2[(size_t) i]->convertFrom0to1 (p2[(size_t) i]->getValue()), params[(size_t) i]->convertFrom0to1 (params[(size_t) i]->getValue())) ? 1 : 0;
        CHECK (same2 == kNumControls, "save and reopen: %d of %d", same2, kNumControls);
        r.playTo (32.0); r.playing = false; r.block();
        CHECK (r.notesOn() == 0, "it plays and stops with nothing left on");
        std::printf ("old projects: %s restored (%d controls)\n", version, same);
    }
    CelloProcessor proc;
    const char junk[] = "not a saved state";
    proc.setStateInformation (junk, (int) sizeof (junk));
    for (auto* p : allParams (proc)) CHECK (juce::approximatelyEqual (p->getValue(), p->getDefaultValue()), "a junk state is ignored (%s)", p->paramID.toRawUTF8());
    // Every start pattern survives saving.
    int wrong = 0;
    for (int x = 0; x < 65536; x += 257)
    {
        CelloProcessor a, b;
        setReal (a, startCells, (float) x);
        juce::MemoryBlock mb; a.getStateInformation (mb); b.setStateInformation (mb.getData(), (int) mb.getSize());
        wrong += b.getReader().start() != x ? 1 : 0;
    }
    for (int x = 0; x < 65536; ++x) wrong += juce::roundToInt (P (proc, startCells)->convertFrom0to1 (P (proc, startCells)->convertTo0to1 ((float) x))) != x ? 1 : 0;
    CHECK (wrong == 0, "every start pattern survives Logic's 0 to 1 values and saving (%d wrong)", wrong);
}

// ------------------------------------------------------------------------------------------------ 3. flags

static void testFlags()
{
    CelloProcessor proc;
    CHECK (proc.isMidiEffect() && proc.acceptsMidi() && proc.producesMidi(), "MIDI effect, MIDI in and out");
    CHECK (proc.getBusCount (true) == 0 && proc.getBusCount (false) == 0, "no audio buses");
    CHECK (proc.getLatencySamples() == 0 && proc.getTailLengthSeconds() <= 0.0, "no latency, no tail");
    CHECK (proc.getName() == "CELLOMATA 1015", "name: %s", proc.getName().toRawUTF8());
    CHECK ((int) allParams (proc).size() == kNumControls, "%d controls", (int) allParams (proc).size());
    std::map<juce::String, int> names;
    for (auto* p : allParams (proc)) { ++names[p->getName (100)]; CHECK (! p->paramID.containsAnyOf ("- ."), "plain id %s", p->paramID.toRawUTF8()); }
    CHECK ((int) names.size() == kNumControls, "every control has its own name");
    // Apple's validator fails a plugin whose control moves others without saying so ("meta"). Try every control.
    for (auto* p : allParams (proc))
    {
        CelloProcessor fresh;
        auto* own = P (fresh, p->paramID);
        int others = 0;
        for (float v : { 1.0f, 0.0f, 0.5f })
        {
            std::vector<float> before; for (auto* q : allParams (fresh)) before.push_back (q->getValue());
            own->setValueNotifyingHost (v);
            size_t i = 0; for (auto* q : allParams (fresh)) { others += q != own && ! juce::approximatelyEqual (q->getValue(), before[i]) ? 1 : 0; ++i; }
        }
        CHECK ((others > 0) == own->isMetaParameter(), "%s moves %d other controls and is %sdeclared as a control that does", p->paramID.toRawUTF8(), others, own->isMetaParameter() ? "" : "not ");
    }
    // The controls' defaults are the engine's.
    const auto s = proc.getReader().read();
    const cello::Settings d;
    CHECK (s.step == d.step && s.order == d.order && s.restart == d.restart && s.keys == d.keys && s.autoSeed == d.autoSeed && s.variation == d.variation
           && s.startCells == d.startCells && s.cellsOn == d.cellsOn && s.scale == d.scale && s.key == d.key && s.octave == d.octave && s.velocity == d.velocity
           && s.noteMode == d.noteMode && s.lengthPercent == d.lengthPercent && s.newNotes == d.newNotes && s.noteChannel == d.noteChannel && s.ccChannel == 5, "the defaults");
    CHECK (noteName (48) == "C2" && noteName (60) == "C3" && noteName (51) == "D#2", "Logic's note names");
}

// ------------------------------------------------------------------------------------------------ 4. the MIDI path

static void testMidiPath()
{
    {   // first load, stopped: silent. Play: notes at once.
        Runner r;
        int n = 0;
        for (int i = 0; i < 50; ++i) n += (int) r.block().size();
        CHECK (n == 0, "nothing is sent before Play (%d)", n);
        r.playing = true;
        r.block();
        int notes = 0, cc = 0;
        for (auto& o : r.last) { notes += o.m.isNoteOn() ? 1 : 0; cc += o.m.isController() && o.m.getChannel() == 5 ? 1 : 0; }
        CHECK (notes == 1 && cc >= 3, "first load: Play makes a note at once (%d notes, %d CC)", notes, cc);
        int ons = 0, wrong = 0;
        while (r.ppq < 64.0) for (auto& o : r.block()) { ons += o.m.isNoteOn() ? 1 : 0; if (o.m.isNoteOnOrOff()) wrong += o.m.getChannel() != 1; else wrong += ! (o.m.isController() && o.m.getChannel() == 5); }
        CHECK (ons > 200 && wrong == 0, "and goes on: %d notes in 16 bars, all on channel 1, the CC on channel 5 (%d wrong)", ons, wrong);
        r.playing = false; r.block();
        CHECK (r.notesOn() == 0, "Stop ends every note");
        std::printf ("first load: %d notes in 16 bars\n", ons);
    }
    for (int mode = 0; mode < 3; ++mode) for (int playing = 0; playing < 2; ++playing)
    {
        Runner r;
        setReal (r.proc, keys, (float) mode);
        for (int i = 0; i < 16; ++i) setReal (r.proc, onId (i), 0.0f);
        for (auto* id : valueOnIds) setReal (r.proc, id, 0.0f);
        r.playing = playing != 0;
        r.block();
        const juce::uint8 sys[] = { 0x43, 1, 2, 3, 4, 5, 6, 7, 8, 9 };
        juce::MidiBuffer in;
        in.addEvent (juce::MidiMessage::noteOn (3, 60, (juce::uint8) 77), 5);
        in.addEvent (juce::MidiMessage::controllerEvent (1, 1, 64), 5);
        in.addEvent (juce::MidiMessage::pitchWheel (2, 9000), 6);
        in.addEvent (juce::MidiMessage::createSysExMessage (sys, 10), 7);
        in.addEvent (juce::MidiMessage::channelPressureChange (1, 40), 8);
        in.addEvent (juce::MidiMessage::controllerEvent (5, 24, 3), 9);
        in.addEvent (juce::MidiMessage::programChange (1, 4), 400);
        in.addEvent (juce::MidiMessage::noteOff (3, 60), 500);
        std::vector<Out> want;
        for (const auto meta : in) { const auto m = meta.getMessage(); if (mode > 0 || ! m.isNoteOnOrOff()) want.push_back ({ meta.samplePosition, m }); }
        const auto got = r.block (in);
        bool same = got.size() == want.size();
        for (size_t i = 0; same && i < got.size(); ++i)
            same = got[i].pos == want[i].pos && got[i].m.getRawDataSize() == want[i].m.getRawDataSize() && std::memcmp (got[i].m.getRawData(), want[i].m.getRawData(), (size_t) want[i].m.getRawDataSize()) == 0;
        CHECK (same, "%s, %s: messages pass byte for byte, at their place and in order (%d of %d)", keysNames[mode].toRawUTF8(), playing ? "playing" : "stopped", (int) got.size(), (int) want.size());
    }
    for (const char* id : { swing, glide, melodyOn })
    {   // the milestone 2 controls are heard
        Runner a, b;
        P (b.proc, id)->setValueNotifyingHost (1.0f);
        a.playing = b.playing = true;
        bool same = true;
        for (int i = 0; i < 400; ++i) { a.block(); b.block(); same = same && a.last.size() == b.last.size(); for (size_t k = 0; same && k < a.last.size(); ++k) same = a.last[k].pos == b.last[k].pos && a.last[k].m.getDescription() == b.last[k].m.getDescription(); }
        CHECK (! same, "%s is heard", id);
    }
    {   // a key reaches the grid through the plugin
        Runner a, b;
        a.playTo (0.3); b.playTo (0.3);
        a.block (one (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 90))); b.block();
        a.block (one (juce::MidiMessage::noteOff (1, 60))); b.block();
        a.playTo (3.0); b.playTo (3.0);
        CHECK (a.proc.getDisplay().cells.load() != b.proc.getDisplay().cells.load(), "a key changes the grid");
    }
}

static void testPresets()
{
    CHECK (presetNames.size() == cello::presets::kNum, "%d presets", presetNames.size());
    for (int i = 0; i < cello::presets::kNum; ++i) CHECK (presetNames[i] == cello::presets::kNames[i], "preset %d is %s in the menu and in the engine", i, cello::presets::kNames[i]);
    const juce::StringArray kept { scale, key, keys, noteChannel, melodyChannel, ccChannel, "topOn", "bottomOn", "wholeOn" };
    std::vector<std::vector<float>> all;
    for (int i = 0; i < cello::presets::kNum; ++i)
    {
        Runner r;
        r.proc.setZoom (3);
        std::map<juce::String, float> own;
        for (auto* p : allParams (r.proc)) if (p->paramID != preset && ! isSeed (p)) { p->setValueNotifyingHost (goldenValue (p, 5, "0.2.0")); own[p->paramID] = p->getValue(); }
        setReal (r.proc, preset, i == 0 ? 1.0f : 0.0f);
        setReal (r.proc, preset, (float) i);
        std::vector<float> v;
        for (auto* p : allParams (r.proc))
        {
            if (kept.contains (p->paramID)) CHECK (juce::approximatelyEqual (p->getValue(), own[p->paramID]), "%s leaves %s alone", cello::presets::kNames[i], p->paramID.toRawUTF8());
            else if (p->paramID != preset) v.push_back (p->getValue());
        }
        all.push_back (v);
        CHECK (juce::roundToInt (realOf (r.proc, preset)) == i && r.proc.getZoom() == 3, "the menu names it, the zoom stays");
        // the controls now say exactly what the engine's preset says
        const auto want = cello::presets::apply (i, r.proc.getReader().read()), got = r.proc.getReader().read();
        bool same = want.step == got.step && want.order == got.order && want.restart == got.restart && want.autoSeed == got.autoSeed && want.variation == got.variation && want.startCells == got.startCells
                    && want.cellsOn == got.cellsOn && want.octave == got.octave && want.velocity == got.velocity && want.noteMode == got.noteMode && want.lengthPercent == got.lengthPercent && want.newNotes == got.newNotes
                    && want.swing == got.swing && want.glide == got.glide && want.melodyOn == got.melodyOn && want.melodyFrom == got.melodyFrom && want.melodyPlays == got.melodyPlays && want.melodyOctave == got.melodyOctave && want.melodyRange == got.melodyRange;
        for (int k = 0; k < 16; ++k) same = same && want.noteStep[k] == got.noteStep[k];
        CHECK (same, "%s sets every control", cello::presets::kNames[i]);
        // A change after loading survives saving and reopening (opening never loads the preset again).
        setReal (r.proc, velocity, 11.0f);
        juce::MemoryBlock mb; r.proc.getStateInformation (mb);
        CelloProcessor reopened; reopened.setStateInformation (mb.getData(), (int) mb.getSize());
        CHECK (juce::roundToInt (realOf (reopened, velocity)) == 11 && juce::roundToInt (realOf (reopened, preset)) == i, "%s: a changed control reopens as saved", cello::presets::kNames[i]);
        r.proc.loadPreset();
        CHECK (juce::roundToInt (realOf (r.proc, velocity)) == cello::presets::make (i).velocity, "loading it again brings it back");
    }
    for (size_t i = 0; i < all.size(); ++i) for (size_t k = i + 1; k < all.size(); ++k) CHECK (all[i] != all[k], "presets %d and %d differ", (int) i, (int) k);
    for (int i = 0; i < cello::presets::kNum; ++i)
    {   // from a fresh track: notes in the first bar and in every one of 32 bars, nothing left on
        Runner r;
        setReal (r.proc, preset, (float) i);
        std::vector<int> bars (32, 0);
        r.playing = true;
        while (r.ppq < 127.9) { const double from = r.ppq; for (auto& o : r.block()) if (o.m.isNoteOn()) ++bars[(size_t) juce::jlimit (0, 31, (int) ((from + (o.pos + 1) * r.bpm / 60.0 / r.sr) / 4.0))]; }
        r.playing = false; r.block();
        CHECK (*std::min_element (bars.begin(), bars.end()) > 0 && r.notesOn() == 0, "%s plays in every bar and stops clean", cello::presets::kNames[i]);
    }
    std::printf ("presets: %d, each loads, keeps Scale and Key, plays in every bar\n", cello::presets::kNum);
}

// ------------------------------------------------------------------------------------------------ 5. rough treatment

static void testAutomation()
{
    std::mt19937 g (11);
    int messages = 0, blocks = 0, stuck = 0, bypassLeft = 0;
    for (int round = 0; round < 24; ++round)
    {
        Runner r;
        auto params = allParams (r.proc);
        r.playing = true;
        std::map<int, bool> down;
        for (int i = 0; i < 1500; ++i)
        {
            // every control moving all the time
            for (auto* p : params) if (g() % 6 == 0) p->setValueNotifyingHost ((float) (g() % 1001) / 1000.0f);
            juce::MidiBuffer in;
            if (g() % 5 == 0) { const int k = 36 + (int) (g() % 48); in.addEvent (down[k] ? juce::MidiMessage::noteOff (1, k) : juce::MidiMessage::noteOn (1, k, (juce::uint8) 80), 0); down[k] = ! down[k]; }
            if (g() % 60 == 0) r.playing = ! r.playing;
            if (g() % 60 == 0) r.ppq = (double) (g() % 4000) / 10.0;
            if (g() % 80 == 0) r.proc.reset();
            if (g() % 150 == 0) { r.proc.releaseResources(); r.proc.prepareToPlay (r.sr, 512); }
            if (g() % 100 == 0) r.now += 5000.0;
            if (g() % 40 == 0) r.proc.clickCell ((int) (g() % 16));
            const bool bypass = g() % 50 == 0;
            messages += (int) r.block (in, g() % 20 == 0 ? (int) (g() % 3) : 512, bypass).size();
            ++blocks;
            if (bypass) bypassLeft += r.proc.getDisplay().sounding.load() != 0 ? 1 : 0;
        }
        juce::MidiBuffer in;
        for (auto& k : down) if (k.second) in.addEvent (juce::MidiMessage::noteOff (1, k.first), 0);
        r.playing = false;
        r.block (in); r.block();
        stuck += r.notesOn();
    }
    CHECK (stuck == 0 && bypassLeft == 0, "every control automated in %d blocks, with stops, jumps, resets and bypass: %d notes left on", blocks, stuck);
    std::printf ("automation: %d blocks with every control moving, %d messages, %d notes left on\n", blocks, messages, stuck);
}

// ------------------------------------------------------------------------------------------------ 6. the panel

static juce::Component* findById (juce::Component& c, const juce::String& id)
{
    if (c.getComponentID() == id) return &c;
    for (auto* child : c.getChildren())
        if (auto* f = findById (*child, id)) return f;
    return nullptr;
}
static std::unique_ptr<CelloEditor> open (CelloProcessor& proc)
{
    std::unique_ptr<CelloEditor> ed (dynamic_cast<CelloEditor*> (proc.createEditor()));
    return ed;
}
static juce::MouseEvent mouse (juce::Component& c, float x, float y, juce::Point<float> from)
{
    const auto t = juce::Time::getCurrentTime();
    return { juce::Desktop::getInstance().getMainMouseSource(), { x, y }, juce::ModifierKeys::leftButtonModifier, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, &c, &c, t, from, t, 1, false };
}
static void click (juce::Component& c, float x, float y) { const auto e = mouse (c, x, y, { x, y }); c.mouseDown (e); c.mouseUp (e); }

static void testTexts (CelloProcessor& proc, const char* what)
{
    auto ed = open (proc);
    auto& panel = ed->getPanel();
    std::vector<CelloDraw::Drawn> texts;
    panel.getBackdrop().setBufferedToImage (false);
    CelloDraw::recorder = &texts;
    ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
    CelloDraw::recorder = nullptr;
    CHECK (texts.size() > 100, "%s: %d texts drawn", what, (int) texts.size());
    int bad = 0;
    auto say = [&] (const char* why, const juce::String& a, const juce::String& b) { if (++bad <= 12) std::printf ("   %s: %s: \"%s\" / \"%s\"\n", what, why, a.toRawUTF8(), b.toRawUTF8()); };
    const juce::Rectangle<float> all (8.0f, 6.0f, CelloStyle::panelW - 16.0f, CelloStyle::panelH - 12.0f);
    for (size_t i = 0; i < texts.size(); ++i)
    {
        if (! all.contains (texts[i].area)) say ("outside the panel", texts[i].text, {});
        for (size_t k = i + 1; k < texts.size(); ++k)
            if (texts[i].area.expanded (1.5f, 0.0f).intersects (texts[k].area.expanded (1.5f, 0.0f))) say ("two texts touch", texts[i].text, texts[k].text);
        for (auto* c : panel.getChildren())
        {
            if (c == &panel.getBackdrop()) continue;
            const bool own = c->getName() == texts[i].where;
            const bool control = dynamic_cast<CelloMenu*> (c) || dynamic_cast<CelloKnob*> (c) || dynamic_cast<CelloLamp*> (c) || dynamic_cast<CelloSeedButton*> (c)
                                 || dynamic_cast<CelloGrid*> (c) || dynamic_cast<CelloPad*> (c) || dynamic_cast<CelloScope*> (c) || dynamic_cast<juce::ComboBox*> (c);
            auto area = c->getBounds().toFloat();
            if (dynamic_cast<CelloKnob*> (c)) area = area.withTrimmedBottom (8.0f);           // the ring is open at the bottom
            if (own && dynamic_cast<CelloText*> (c) == nullptr)
            {
                if (dynamic_cast<juce::ComboBox*> (c)) area = area.withTrimmedLeft (6.0f).withTrimmedRight (20.0f);
                if (control && ! area.contains (texts[i].area)) say ("does not fit its control", texts[i].text, c->getName());
            }
            else if (control && ! own && area.intersects (texts[i].area)) say ("text on a control", texts[i].text, c->getName());
        }
    }
    CHECK (bad == 0, "%s: every text fits and none touches another or a control (%d problems)", what, bad);
}

static void testPanel()
{
    using namespace CelloStyle;
    const float w = titleWidth();
    CHECK (w > 60.0f && w <= titleRight - titleLeft, "title width %.1f fits the title area (%.0f)", w, titleRight - titleLeft);
    for (int z = 0; z < CelloProcessor::kNumZooms; ++z)
    {
        CelloProcessor proc;
        proc.setZoom (z);
        auto ed = open (proc);
        const float s = CelloProcessor::kZooms[z];
        CHECK (ed != nullptr && ed->getWidth() == juce::roundToInt (panelW * s) && ed->getHeight() == juce::roundToInt (panelH * s), "zoom %.0f%%: window %d x %d", s * 100.0f, ed->getWidth(), ed->getHeight());
        const auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
        // in the drawn pixels: the title inside its area, nothing in the gaps between it and the ornament lines
        int spill = 0, inside = 0, first = 100000, final = 0;
        for (int y = (int) (10 * s); y < (int) (40 * s); ++y)
        {
            for (int x = (int) std::ceil (titleLeft * s); x < (int) (titleRight * s); ++x)
                if (img.getPixelAt (x, y).getBrightness() > 0.6f) { ++inside; first = juce::jmin (first, x); final = juce::jmax (final, x); }
            for (int x = (int) std::ceil ((ornamentLeftEnd + 1.5f) * s); x < (int) ((titleLeft - 0.5f) * s); ++x) spill += img.getPixelAt (x, y).getBrightness() > 0.3f ? 1 : 0;
            for (int x = (int) std::ceil ((titleRight + 0.5f) * s); x < (int) ((ornamentRightStart - 1.5f) * s); ++x) spill += img.getPixelAt (x, y).getBrightness() > 0.3f ? 1 : 0;
        }
        CHECK (inside > 60 && spill == 0, "zoom %.0f%%: title drawn inside its area (%d lit pixels inside, %d outside)", s * 100.0f, inside, spill);
        std::printf ("title at zoom %.0f%%: from %.1f to %.1f, between the ornaments at %.0f and %.0f\n", s * 100.0f, first / s, final / s, ornamentLeftEnd, ornamentRightStart);
    }

    {   // the texts: first load, playing, and with the widest values
        CelloProcessor first; first.setZoom (1); testTexts (first, "first load");
        Runner r; r.playTo (4.0 * 999 + 2.1); testTexts (r.proc, "bar 1000");
        Runner wide;
        setReal (wide.proc, step, (float) cello::step32); setReal (wide.proc, scale, 12.0f); setReal (wide.proc, key, 6.0f); setReal (wide.proc, noteMode, 1.0f);
        setReal (wide.proc, length, 100.0f); setReal (wide.proc, newNotes, 16.0f); setReal (wide.proc, velocity, 127.0f); setReal (wide.proc, noteChannel, 16.0f);
        setReal (wide.proc, ccChannel, 16.0f); setReal (wide.proc, variation, 99.0f); setReal (wide.proc, restart, 6.0f); setReal (wide.proc, octave, 6.0f);
        wide.beats = 12; wide.unit = 4;
        wide.ppq = 12.0 * 9998; wide.playTo (12.0 * 9999 - 0.2);
        testTexts (wide.proc, "widest values");
        Runner m; setReal (m.proc, melodyOn, 1.0f); setReal (m.proc, key, 1.0f); setReal (m.proc, melodyOctave, 6.0f); setReal (m.proc, melodyRange, 3.0f); setReal (m.proc, melodyChannel, 16.0f); setReal (m.proc, swing, 100.0f); setReal (m.proc, glide, 5.0f);
        testTexts (m.proc, "melody on, stopped"); m.playTo (5.1); testTexts (m.proc, "melody playing");
        for (int i = 0; i < cello::presets::kNum; ++i) { CelloProcessor p; setReal (p, preset, (float) i); testTexts (p, cello::presets::kNames[i]); }
    }

    CelloProcessor proc;
    auto ed = open (proc);
    auto& panel = ed->getPanel();

    // Every menu entry fits its menu, for every key.
    int menus = 0, tooWide = 0;
    for (int k = 0; k < 12; ++k)
    {
        setReal (proc, key, (float) k);
        panel.tick();
        for (auto* c : panel.getChildren())
            if (auto* m = dynamic_cast<juce::ComboBox*> (c))
            {
                ++menus;
                for (int i = 0; i < m->getNumItems(); ++i)
                    if (widthOf (CelloMenu::shortName (m->getItemText (i)), CelloDraw::choiceFont()) > CelloMenu::textRoom ((float) m->getWidth()))
                    { if (k == 0) std::printf ("   too wide for its menu (%s): %s\n", m->getName().toRawUTF8(), m->getItemText (i).toRawUTF8()); ++tooWide; }
            }
    }
    setReal (proc, key, 0.0f);
    panel.tick();
    CHECK (tooWide == 0 && menus == 12 * 15, "every entry of the 15 menus fits (%d do not, %d menus)", tooWide, menus / 12);

    // No two controls overlap, and all are inside the panel.
    std::vector<juce::Component*> controls;
    for (auto* c : panel.getChildren())
        if (c->getComponentID().isNotEmpty() && ! c->getComponentID().startsWith ("piece ") && c->getComponentID() != "text") controls.push_back (c);
    int overlaps = 0;
    for (size_t i = 0; i < controls.size(); ++i)
    {
        CHECK (panel.getLocalBounds().contains (controls[i]->getBounds()), "%s is inside the panel", controls[i]->getName().toRawUTF8());
        for (size_t k = i + 1; k < controls.size(); ++k)
        {
            auto a = controls[i]->getBounds(), b = controls[k]->getBounds();
            if (! a.intersects (b)) continue;
            ++overlaps; std::printf ("   overlap: %s / %s\n", controls[i]->getName().toRawUTF8(), controls[k]->getName().toRawUTF8());
        }
    }
    CHECK (overlaps == 0 && controls.size() == 59, "no controls overlap (%d of %d)", overlaps, (int) controls.size());

    // Every control on the panel moves its own parameter and no other.
    setReal (proc, noteMode, 1.0f);                                    // Length is live in Every step
    setReal (proc, melodyOn, 1.0f);                                    // and the melody's settings with the melody on
    panel.tick();
    auto snapshot = [&] { std::vector<float> v; for (auto* p : allParams (proc)) v.push_back (p->getValue()); return v; };
    const auto params = allParams (proc);
    std::map<juce::String, int> moved;
    for (auto* c : controls)
    {
        const auto id = c->getComponentID().upToFirstOccurrenceOf (":", false, false);
        if (id == "zoom" || id == "grid" || id.startsWith ("scope")) continue;
        if (id == preset) { moved[id] = 1; continue; }                 // checked in testPresets and below
        CHECK (c->isEnabled(), "%s is live", id.toRawUTF8());
        const auto before = snapshot();
        std::vector<float> after;
        if (auto* m = dynamic_cast<CelloMenu*> (c)) { m->setSelectedItemIndex (m->getSelectedItemIndex() == 0 ? 1 : 0, juce::sendNotificationSync); after = snapshot(); }
        else if (auto* k = dynamic_cast<CelloKnob*> (c)) { k->setValue (k->getValue() > k->getMinimum() ? k->getMinimum() : k->getMaximum(), juce::sendNotificationSync); after = snapshot(); }
        else if (auto* b = dynamic_cast<CelloSeedButton*> (c)) { const auto e = mouse (*c, 15, 15, { 15, 15 }); b->mouseDown (e); after = snapshot(); CHECK (b->isLit(), "%s glows while held", id.toRawUTF8()); b->mouseUp (e); CHECK (P (proc, id)->getValue() < 0.5f && ! b->isLit(), "%s lets go", id.toRawUTF8()); }
        else if (auto* p = dynamic_cast<CelloPad*> (c)) { p->mouseDown (mouse (*c, 45, 17, { 45, 17 })); p->mouseDrag (mouse (*c, 45, 17 - 6 * 5, { 45, 17 })); after = snapshot(); p->mouseUp (mouse (*c, 45, 17 - 30, { 45, 17 })); }
        else if (dynamic_cast<CelloLamp*> (c)) { if (static_cast<CelloLamp*> (c)->isLit() && c->getComponentID().contains (":")) continue; click (*c, 8.0f, 10.0f); after = snapshot(); }
        else { CHECK (false, "unknown control %s", id.toRawUTF8()); continue; }
        int own = 0, others = 0;
        for (size_t i = 0; i < params.size(); ++i) if (! juce::approximatelyEqual (before[i], after[i])) (params[i]->paramID == id ? own : others)++;
        CHECK (own == 1 && others == 0, "%s moves its own parameter only (%d, %d others)", c->getComponentID().toRawUTF8(), own, others);
        moved[id] += own;
    }
    for (int i = 0; i < 16; ++i)
    {
        auto& pad = panel.getPad (i);
        CHECK (juce::roundToInt (realOf (proc, noteId (i))) == i + 5, "pad %d: a drag of 30 up is 5 notes up", i + 1);
        pad.mouseDoubleClick (mouse (pad, 45, 17, { 45, 17 }));
        CHECK (juce::roundToInt (realOf (proc, noteId (i))) == i, "pad %d: a double-click brings back its own note", i + 1);
        click (pad, 12.0f, 17.0f);
        CHECK (realOf (proc, onId (i)) < 0.5f, "pad %d: its lamp switches the cell off", i + 1);
        click (pad, 12.0f, 17.0f);
        CHECK (realOf (proc, onId (i)) > 0.5f, "and on");
        moved[onId (i)] = 1;
    }
    click (panel.getGrid(), 10.0f, 10.0f); moved[startCells] = 1;
    int missing = 0;
    for (auto* p : params) if (moved[p->paramID] == 0) { ++missing; std::printf ("   not on the panel: %s\n", p->paramID.toRawUTF8()); }
    CHECK (missing == 0, "all 64 controls are on the panel (%d missing)", missing);

    {   // the Preset menu: another entry loads it, the same entry again brings it back
        auto* m = dynamic_cast<CelloPresetMenu*> (findById (panel, preset));
        CHECK (m != nullptr && m->isEnabled(), "the Preset menu is live");
        m->chosen (4);
        CHECK (proc.getReader().read().octave == 1 && proc.getReader().read().swing == 50 && m->getSelectedItemIndex() == 4, "choosing Bass Cells loads it");
        setReal (proc, swing, 3.0f); m->chosen (4);
        CHECK (proc.getReader().read().swing == 50, "choosing it again brings back what was changed");
        m->chosen (0);
        const cello::Settings d; const auto now = proc.getReader().read();
        CHECK (now.octave == d.octave && now.swing == 0 && now.cellsOn == d.cellsOn && ! now.melodyOn, "Init brings back the defaults");
    }
    for (int on = 0; on < 2; ++on)
    {
        setReal (proc, melodyOn, (float) on); panel.tick();
        for (const char* id : { "melodyFrom:0", "melodyFrom:2", "melodyPlays:1", melodyOctave, melodyRange, melodyChannel }) CHECK (findById (panel, id)->isEnabled() == (on == 1), "%s is %s", id, on ? "live" : "dimmed");
    }
    // Dimming: Length only works in Every step, Variation only with automatic seeds.
    for (int on = 0; on < 2; ++on)
    {
        setReal (proc, noteMode, (float) on); setReal (proc, autoSeed, (float) on); panel.tick();
        CHECK (findById (panel, length)->isEnabled() == (on == 1), "Length is %s", on ? "live" : "dimmed");
        CHECK (findById (panel, variation)->isEnabled() == (on == 1), "Variation is %s", on ? "live" : "dimmed");
    }
    {   // and it shows: the Length knob's cap is much darker while it does nothing
        auto cap = [&] (int on) { setReal (proc, noteMode, (float) on); panel.tick(); auto* k = findById (panel, length); const auto c = k->createComponentSnapshot (k->getLocalBounds(), true, 1.0f).getPixelAt (31, 42); return c.getBrightness() * c.getFloatAlpha(); };
        const float dark = cap (0), bright = cap (1);
        CHECK (dark < 0.6f * bright && dark > 0.1f, "a dimmed knob is drawn darker (%.2f against %.2f)", dark, bright);
    }
    auto& zoom = panel.getZoomMenu();
    CHECK (zoom.getNumItems() == 5 && zoom.getItemText (1) == "ZOOM 100%", "Zoom menu");
    zoom.setSelectedId (4, juce::sendNotificationSync);
    CHECK (proc.getZoom() == 3 && ed->getWidth() == juce::roundToInt (panelW * 1.5f), "choosing Zoom 150%% resizes the window (%d)", ed->getWidth());
}

// ------------------------------------------------------------------------------------------------ 7. the panel shows what happens

static void testLive()
{
    Runner r;
    auto ed = open (r.proc);
    auto& panel = ed->getPanel();
    panel.tick();
    CHECK (panel.getGrid().shownCells() == 0x0020 && panel.placeText() == "Stopped", "stopped: the start pattern");
    const auto c0 = CelloGrid::cellArea (15).getCentre();
    click (panel.getGrid(), c0.x, c0.y);
    CHECK (r.proc.getReader().start() == 0x8020 && panel.getGrid().shownCells() == 0x8020, "stopped: a click draws the start pattern (%04x)", r.proc.getReader().start());
    click (panel.getGrid(), c0.x, c0.y);
    int wrong = 0, seedsSeen = 0;
    r.playing = true;
    while (r.ppq < 40.0)
    {
        r.block();
        panel.tick();
        const auto& d = r.proc.getDisplay();
        wrong += panel.getGrid().shownCells() != d.cells.load() ? 1 : 0;
        int heard = 0;
        for (int i = 0; i < 16; ++i)
        {
            wrong += panel.getPad (i).isSounding() != (((d.sounding.load() >> i) & 1) != 0) ? 1 : 0;
            heard += panel.getPad (i).isSounding() ? 1 : 0;
        }
        wrong += heard != r.notesOn() ? 1 : 0;                              // 16 different notes: as many pads lit as notes on
        for (int k = 0; k < 4; ++k) seedsSeen |= panel.getSeedButton (k).isLit() ? 1 << k : 0;
    }
    CHECK (wrong == 0, "playing: cells and note pads show exactly what plays (%d wrong)", wrong);
    CHECK (seedsSeen != 0, "automatic seeds light their corner");
    CHECK (panel.melodyText() == "Off", "the melody's note: %s", panel.melodyText().toRawUTF8());
    setReal (r.proc, melodyOn, 1.0f);
    int wrongMelody = 0;
    std::map<juce::String, int> shown;
    for (int i = 0; i < 600; ++i)
    {
        r.block(); panel.tick();
        juce::String want ("Rest");
        for (auto& k : r.on) if (k.second && k.first.first == 2) want = noteName (k.first.second);
        if (i > 60) { wrongMelody += panel.melodyText() != want ? 1 : 0; ++shown[want]; }
    }
    CHECK (wrongMelody == 0 && shown.size() > 3, "the panel shows the melody's note (%d wrong, %d different)", wrongMelody, (int) shown.size());
    setReal (r.proc, melodyOn, 0.0f); r.ppq = 39.9; while (r.ppq < 40.0) r.block();
    panel.tick();
    CHECK (panel.placeText().startsWith ("Bar "), "the place: %s", panel.placeText().toRawUTF8());
    const int was = r.proc.getDisplay().cells.load(), startWas = r.proc.getReader().start();
    r.ppq = 40.3; r.block(); const int before = r.proc.getDisplay().cells.load();
    click (panel.getGrid(), c0.x, c0.y); r.block (); panel.tick();
    CHECK (r.proc.getDisplay().cells.load() == (before ^ 0x8000) && r.proc.getReader().start() == startWas && was >= 0, "playing: a click flips the running cell, not the start pattern");
    r.playing = false; r.block(); panel.tick();
    CHECK (panel.getGrid().shownCells() == startWas && panel.placeText() == "Stopped" && r.notesOn() == 0, "stopped again");
    panel.tick();
    CHECK (panel.tick() == 0, "nothing is redrawn while nothing changes");
}

// ------------------------------------------------------------------------------------------------ 8. drawing cost

static void testDrawingCost()
{
    Runner r;
    r.playTo (6.2);
    for (int z : { 1, 4 })
    {
        r.proc.setZoom (z);
        auto ed = open (r.proc);
        const float s = CelloProcessor::kZooms[z];
        juce::Image img (juce::Image::ARGB, ed->getWidth(), ed->getHeight(), true);
        juce::RectangleList<int> live;
        for (const auto& a : ed->getPanel().liveAreas())
            live.add (a.toFloat().transformedBy (juce::AffineTransform::scale (s)).getSmallestIntegerContainer());
        auto timeIt = [&] (bool liveOnly, int n)
        {
            const auto t0 = std::chrono::steady_clock::now();
            for (int i = 0; i < n; ++i)
            {
                juce::Graphics g (img);
                if (liveOnly) g.reduceClipRegion (live);
                ed->paintEntireComponent (g, true);
            }
            return std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count() / n;
        };
        auto& backdrop = ed->getPanel().getBackdrop();
        CHECK (backdrop.getCachedComponentImage() != nullptr, "the fixed artwork is stored as a picture");
        backdrop.setBufferedToImage (false);
        timeIt (false, 3);
        const double whole = timeIt (false, 20);
        backdrop.setBufferedToImage (true);
        timeIt (true, 3);
        const double tick = timeIt (true, 60);
        std::printf ("drawing at zoom %.0f%%: live update with everything changed %.2f ms, whole panel %.2f ms\n", s * 100.0f, tick, whole);
        CHECK (tick < 0.5 * whole, "zoom %.0f%%: the live update (%.2f ms) is much lighter than drawing the whole panel (%.2f ms)", s * 100.0f, tick, whole);
        CHECK (tick < 8.0, "zoom %.0f%%: the live update takes %.2f ms", s * 100.0f, tick);
    }
}

// ------------------------------------------------------------------------------------------------ pictures

static void writeSnapshots (const juce::File& dir)
{
    dir.createDirectory();
    auto shoot = [&] (CelloProcessor& proc, const juce::String& name)
    {
        auto ed = open (proc);
        ed->getPanel().tick();
        const auto image = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
        juce::PNGImageFormat png;
        juce::FileOutputStream out (dir.getChildFile (name));
        out.setPosition (0);
        out.truncate();
        png.writeImageToStream (image, out);
    };
    { Runner r; shoot (r.proc, "panel-first-load-100.png"); }
    {
        Runner r;
        r.playTo (6.2);
        for (int z = 0; z < CelloProcessor::kNumZooms; ++z)
        {
            r.proc.setZoom (z);
            shoot (r.proc, "panel-playing-" + juce::String (juce::roundToInt (CelloProcessor::kZooms[z] * 100.0f)) + ".png");
        }
    }
    for (int i : { 1, 4, 12 })
    {
        Runner r;
        setReal (r.proc, preset, (float) i);
        r.playTo (6.2);
        shoot (r.proc, "preset-" + presetNames[i].replaceCharacter (' ', '-').toLowerCase() + "-100.png");
    }
    { Runner r; setReal (r.proc, preset, 12.0f); r.proc.setZoom (4); r.playTo (9.1); shoot (r.proc, "preset-lone-voice-200.png"); }
    {
        Runner r;
        for (auto p : { std::pair<const char*, float> { step, 9.0f }, { order, 1.0f }, { restart, 2.0f }, { noteMode, 1.0f }, { newNotes, 16.0f }, { scale, 12.0f }, { key, 6.0f }, { startCells, 0x8421 }, { seedIds[2], 1.0f } })
            setReal (r.proc, p.first, p.second);
        for (int i : { 0, 5, 10 }) setReal (r.proc, onId (i), 0.0f);
        r.proc.setZoom (4);
        r.playTo (5.1);
        shoot (r.proc, "panel-other-settings-200.png");
    }
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    bool writeGolden = false;
    const juce::File goldenDir (CELLO_GOLDEN_DIR);
    for (int i = 1; i < argc; ++i)
    {
        if (juce::String (argv[i]) == "--write-golden") writeGolden = true;
        if (juce::String (argv[i]) == "--snapshot" && i + 1 < argc) { writeSnapshots (juce::File::getCurrentWorkingDirectory().getChildFile (argv[i + 1])); return 0; }
    }
    testControlList (goldenDir, writeGolden);
    if (writeGolden) return 0;
    testOldProjects (goldenDir);
    testFlags();
    testMidiPath();
    testPresets();
    testAutomation();
    testPanel();
    testLive();
    testDrawingCost();
    std::printf ("plugin checks: %d checks, %d failed\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
