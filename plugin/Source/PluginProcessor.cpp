#include "PluginProcessor.h"
#include "PluginEditor.h"

CelloProcessor::CelloProcessor()
    : AudioProcessor (BusesProperties()),   // a MIDI effect: no audio buses
      apvts (*this, nullptr, "Cellomata1015", CelloParams::createLayout())
{
    events.reserve (4096);
    messages.reserve (4096);
    out.ensureSize (65536);
    apvts.addParameterListener (CelloParams::preset, this);
}

CelloProcessor::~CelloProcessor()
{
    apvts.removeParameterListener (CelloParams::preset, this);
    cancelPendingUpdate();
}

void CelloProcessor::parameterChanged (const juce::String&, float)
{
    if (opening.load()) return;
    if (juce::MessageManager::existsAndIsCurrentThread()) loadPreset();
    else triggerAsyncUpdate();                               // automation: the controls are moved from the message thread
}

void CelloProcessor::loadPreset()
{
    const auto* p = apvts.getRawParameterValue (CelloParams::preset);
    CelloParams::write (apvts, cello::presets::apply (juce::roundToInt (p->load()), reader.read()));
}

bool CelloProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.getMainOutputChannelSet().isDisabled() && layouts.getMainInputChannelSet().isDisabled();
}

// Logic may call these when it stops, resets or rebuilds the plugin. A MIDI effect cannot send MIDI from here, so the
// next block starts by ending every note the plugin has on.
void CelloProcessor::prepareToPlay (double sampleRate, int)
{
    rate = sampleRate > 0.0 ? sampleRate : 48000.0;
    engine.prepare (rate);
    out.ensureSize (65536);
}
void CelloProcessor::releaseResources() { pendingReset = true; }
void CelloProcessor::reset()            { pendingReset = true; }

void CelloProcessor::processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer& m)          { process (m, b.getNumSamples(), false); }
void CelloProcessor::processBlock (juce::AudioBuffer<double>& b, juce::MidiBuffer& m)         { process (m, b.getNumSamples(), false); }
void CelloProcessor::processBlockBypassed (juce::AudioBuffer<float>& b, juce::MidiBuffer& m)  { process (m, b.getNumSamples(), true); }
void CelloProcessor::processBlockBypassed (juce::AudioBuffer<double>& b, juce::MidiBuffer& m) { process (m, b.getNumSamples(), true); }

namespace
{
    struct BufferSink final : cello::Sink
    {
        juce::MidiBuffer& out;
        const std::vector<juce::MidiMessageMetadata>& messages;
        const std::vector<cello::InputEvent>& events;
        const int last;
        BufferSink (juce::MidiBuffer& o, const std::vector<juce::MidiMessageMetadata>& m, const std::vector<cello::InputEvent>& e, int l)
            : out (o), messages (m), events (e), last (l) {}
        void cc (int offset, int channel, int number, int value) override
        {
            out.addEvent (juce::MidiMessage::controllerEvent (channel, number, value), juce::jlimit (0, last, offset));
        }
        void note (int offset, int channel, int number, int velocity) override
        {
            out.addEvent (velocity > 0 ? juce::MidiMessage::noteOn (channel, number, (juce::uint8) velocity)
                                       : juce::MidiMessage::noteOff (channel, number), juce::jlimit (0, last, offset));
        }
        void pass (int i) override { const auto& m = messages[(size_t) i]; out.addEvent (m.data, m.numBytes, events[(size_t) i].offset); }
    };
}

void CelloProcessor::process (juce::MidiBuffer& midi, int numSamples, bool bypassed)
{
    const double now = clock();
    if (lastCall >= 0.0 && now - lastCall > kGapMs) pendingReset = true;
    lastCall = now;
    if (pendingReset.exchange (false)) engine.requestReset();

    out.clear();
    events.clear();
    messages.clear();
    const int last = juce::jmax (0, numSamples - 1);
    for (const auto meta : midi)
    {
        cello::InputEvent e;
        e.offset = juce::jlimit (0, last, meta.samplePosition);
        messages.push_back (meta);                             // the bytes stay in `midi` until this block is done
        if (meta.numBytes > 3) { events.push_back (e); continue; }                 // sysex: only passes through
        const auto m = meta.getMessage();
        e.channel = (std::uint8_t) juce::jlimit (0, 15, m.getChannel() - 1);
        if (m.isNoteOn())                                   { e.type = cello::InputEvent::noteOn;  e.note = (std::uint8_t) m.getNoteNumber(); }
        else if (m.isNoteOff())                             { e.type = cello::InputEvent::noteOff; e.note = (std::uint8_t) m.getNoteNumber(); }   // includes velocity 0
        else if (m.isAllNotesOff() || m.isAllSoundOff())    e.type = cello::InputEvent::allNotesOff;
        events.push_back (e);
    }

    BufferSink sink (out, messages, events, last);
    cello::Block b;
    b.numSamples = numSamples;
    b.sampleRate = rate;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            b.playing = pos->getIsPlaying();
            if (auto bpm = pos->getBpm()) lastBpm = *bpm;
            if (auto ppq = pos->getPpqPosition()) { b.ppq = *ppq; b.havePosition = true; }
            if (auto sig = pos->getTimeSignature()) { b.beats = sig->numerator; b.beatUnit = sig->denominator; }
            if (auto loop = pos->getLoopPoints())
            {
                b.looping = pos->getIsLooping();
                b.loopStart = loop->ppqStart;
                b.loopEnd = loop->ppqEnd;
            }
        }
    b.bpm = lastBpm;

    const auto settings = reader.read();
    const auto clicked = (std::uint16_t) flips.exchange (0);
    if (bypassed) engine.bypass (events.data(), (int) events.size(), sink);
    else          engine.process (settings, b, events.data(), (int) events.size(), clicked, sink);
    midi.swapWith (out);

    publish (juce::jmax ((cello::Tick) 75, (cello::Tick) cello::kTicksPerQuarter * 4 * juce::jmax (1, b.beats) / juce::jmax (1, b.beatUnit)), settings.step);
}

void CelloProcessor::publish (cello::Tick bar, int step)
{
    display.cells.store (engine.cells());
    display.sounding.store (engine.sounding());
    display.seeds.store ((int) engine.seedsNow());
    display.melody.store (engine.melodyNote());
    if (engine.running() && engine.stepsPlayed() != stepsSeen)
    {
        stepsSeen = engine.stepsPlayed();
        const auto at = engine.lastStepTick();
        auto barNumber = at / bar;
        if (at < 0 && barNumber * bar != at) --barNumber;
        const auto length = cello::stepTicks (step, bar);
        display.bar.store ((int) barNumber + 1);
        display.step.store ((int) ((at - barNumber * bar) / length) + 1);
        display.stepsInBar.store ((int) ((bar + length - 1) / length));
        std::uint64_t packed = 0;
        for (int i = 0; i < cello::kNumValues; ++i)
            packed |= (std::uint64_t) cello::toFourteenBit (cello::valueOf (engine.cells(), i)) << (14 * i);
        const unsigned n = display.count.load();
        display.history[n % CelloDisplay::kHistory].store (packed);
        display.count.store (n + 1);
    }
    display.running.store (engine.running());
}

void CelloProcessor::clickCell (int cell)
{
    if (cell < 0 || cell >= cello::kCells) return;
    if (display.running.load())
    {
        flips.fetch_xor (1u << cell);
        return;
    }
    if (auto* p = apvts.getParameter (CelloParams::startCells))
    {
        const int now = reader.start() ^ (1 << cell);
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 ((float) now));
        p->endChangeGesture();
    }
}

void CelloProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("zoom", zoom.load(), nullptr);
    if (auto xml = state.createXml())
    {
        xml->setAttribute ("pluginVersion", JucePlugin_VersionString);
        copyXmlToBinary (*xml, destData);
    }
}

void CelloProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto tree = juce::ValueTree::fromXml (*xml);
            if (tree.hasProperty ("zoom")) setZoom ((int) tree["zoom"]);
            cancelPendingUpdate();
            opening = true;                                  // the saved settings, not the preset they once came from
            apvts.replaceState (tree);
            opening = false;
            // The seed buttons are momentary: a project never opens with one held.
            for (auto* id : CelloParams::seedIds)
                if (auto* p = apvts.getParameter (id)) p->setValueNotifyingHost (0.0f);
        }
}

juce::AudioProcessorEditor* CelloProcessor::createEditor() { return new CelloEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new CelloProcessor(); }
