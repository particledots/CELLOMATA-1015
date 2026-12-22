// What Logic sees: a MIDI effect (AU type aumi) with no audio. The grid follows Logic's song position; its notes and CC are
// added to the MIDI stream at their exact samples. Keys can seed the grid; everything else passes through unchanged.
// Adapted from Func Tione 0.2.0.

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <cello/Engine.h>
#include "Parameters.h"

#include <atomic>
#include <functional>
#include <vector>

// What the panel shows (written by the audio thread after every block, read by the panel).
struct CelloDisplay
{
    std::atomic<bool> running { false };
    std::atomic<int> cells { 0 }, sounding { 0 }, seeds { 0 };       // one bit per cell / corner
    std::atomic<int> melody { -1 };                                  // the melody's note, -1 = none
    std::atomic<int> bar { 1 }, step { 1 }, stepsInBar { 8 };        // where the last step was
    // The three values (14 bits each) at the last steps, for the scopes: a ring, the newest at count - 1.
    static constexpr int kHistory = 32;
    std::atomic<std::uint64_t> history[kHistory] {};
    std::atomic<unsigned> count { 0 };
};

class CelloProcessor final : public juce::AudioProcessor, private juce::AudioProcessorValueTreeState::Listener, private juce::AsyncUpdater
{
public:
    CelloProcessor();
    ~CelloProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    void reset() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlock (juce::AudioBuffer<double>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<double>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override  { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return true; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState& getValueTreeState() { return apvts; }
    const CelloDisplay& getDisplay() const { return display; }
    const CelloParams::Reader& getReader() const { return reader; }

    // A click on a cell. While Logic plays it flips the running cell; while stopped it changes the start pattern.
    void clickCell (int cell);

    // Loads the preset the Preset control names. Also happens by itself whenever that control changes (on the panel or by
    // automation), but never when a project is opened: then the saved settings count.
    void loadPreset();

    // The panel's zoom (saved with the project). Index into kZooms.
    static constexpr int kNumZooms = 5;
    static constexpr float kZooms[kNumZooms] = { 0.75f, 1.0f, 1.25f, 1.5f, 2.0f };
    static constexpr int kDefaultZoom = 1;
    int getZoom() const { return zoom.load(); }
    void setZoom (int z) { zoom = juce::jlimit (0, kNumZooms - 1, z); }

    // If Logic stops calling the plugin for this long and then calls again, it starts afresh (a key released while the
    // plugin was not being run can never stay held). Replaceable for the checks.
    static constexpr double kGapMs = 1000.0;
    std::function<double()> clock = [] { return juce::Time::getMillisecondCounterHiRes(); };

private:
    void process (juce::MidiBuffer& midi, int numSamples, bool bypassed);
    void publish (cello::Tick barTicks, int step);
    void parameterChanged (const juce::String&, float) override;
    void handleAsyncUpdate() override { loadPreset(); }

    juce::AudioProcessorValueTreeState apvts;
    CelloParams::Reader reader { apvts };
    cello::Engine engine;            // used by the audio thread only
    std::vector<cello::InputEvent> events;
    std::vector<juce::MidiMessageMetadata> messages;
    juce::MidiBuffer out;
    std::atomic<bool> pendingReset { false }, opening { false };
    std::atomic<unsigned> flips { 0 };
    std::atomic<int> zoom { kDefaultZoom };
    double rate = 48000.0, lastBpm = 120.0, lastCall = -1.0;
    unsigned stepsSeen = 0;
    CelloDisplay display;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CelloProcessor)
};
