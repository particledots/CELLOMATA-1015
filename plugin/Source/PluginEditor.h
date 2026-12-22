// The CELLOMATA panel. Laid out at 960 x 716 units like the approved draft (2026-12-22) and scaled to the window by the
// Zoom menu (75% to 200%).
//
// Drawing is split so the panel stays light to draw:
//   - the fixed artwork (frames, titles, labels, knob arcs, flow lines) is a child component drawn once into a stored
//     picture (redrawn only when the window opens or the zoom changes);
//   - 30 times a second the live parts (cells, seed buttons, note pads, scopes, values, the place in the song) look at
//     the plugin, and each redraws itself only if what it shows has changed.

#pragma once

#include "PluginProcessor.h"
#include "Controls.h"

class CelloPanel : public juce::Component, private juce::Timer
{
public:
    explicit CelloPanel (CelloProcessor&);
    ~CelloPanel() override;

    std::function<void (int)> onZoomChosen;
    juce::ComboBox& getZoomMenu() { return zoomMenu; }

    // For the check program.
    juce::Component& getBackdrop() { return backdrop; }
    CelloGrid& getGrid() { return *grid; }
    CelloPad& getPad (int i) { return *pads[(size_t) i]; }
    CelloSeedButton& getSeedButton (int i) { return *seedButtons[(size_t) i]; }
    juce::String placeText() const { return place->shown(); }
    juce::String melodyText() const { return melodyNow->shown(); }
    juce::Array<juce::Rectangle<int>> liveAreas() const;       // everything that can change by itself
    int tick();                                                // what the timer does; returns how many parts were redrawn

private:
    struct Backdrop : public juce::Component
    {
        explicit Backdrop (CelloPanel& p) : owner (p) { setName ("artwork"); }
        void paint (juce::Graphics& g) override { owner.paintBackdrop (g); }
        CelloPanel& owner;
    };
    // A piece of artwork that dims together with its control.
    struct Piece : public juce::Component
    {
        std::function<void (Piece&, juce::Graphics&)> draw;
        void paint (juce::Graphics& g) override { draw (*this, g); }
        void enablementChanged() override { repaint(); }
    };

    void timerCallback() override { tick(); }
    juce::RangedAudioParameter& param (const juce::String& id);
    template <typename T> T& own (T* c, const juce::String& id, juce::Rectangle<int> r);
    CelloKnob& knob (const char* id, int cx, int cy);
    CelloMenu& menu (const char* id, const juce::StringArray& items, int x, int y, int w);
    CelloLamp& lamp (const juce::String& id, const juce::String& label, int value, int cx, int cy);
    Piece& piece (const juce::String& name, juce::Rectangle<int>, std::function<void (Piece&, juce::Graphics&)>);
    CelloText& text (std::function<juce::String()>, juce::Rectangle<int>, juce::Colour, juce::Justification);
    void updateDims();
    void paintBackdrop (juce::Graphics&);
    static void drawKnobRing (const juce::Component&, juce::Graphics&, float cx, float cy, const juce::String& name, float alpha);

    CelloProcessor& proc;
    CelloLookAndFeel lnf;
    Backdrop backdrop { *this };
    std::vector<std::unique_ptr<juce::Component>> parts;
    std::vector<Live*> live;
    juce::ComboBox zoomMenu;
    CelloGrid* grid = nullptr;
    std::vector<CelloPad*> pads;
    std::vector<CelloSeedButton*> seedButtons;
    CelloText *place = nullptr, *melodyNow = nullptr;
    CelloMenu *octaveMenu = nullptr, *melodyOctaveMenu = nullptr;
    std::vector<juce::Component*> lengthParts, variationParts, melodyParts;
    int shownKey = -1;
};

class CelloEditor : public juce::AudioProcessorEditor
{
public:
    explicit CelloEditor (CelloProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    CelloPanel& getPanel() { return panel; }
    void applyZoom (int zoomIndex);

private:
    CelloProcessor& proc;
    CelloPanel panel;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CelloEditor)
};
