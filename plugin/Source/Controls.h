// The panel's own controls: knobs, menus, lamps, the seed buttons, the grid, the note pads and the scopes, and the look
// of menus and pop-ups. The knobs, menus and lamps are drawn as in Anamnesis 0.3.1.

#pragma once

#include "PluginProcessor.h"
#include "Style.h"

#include <functional>
#include <vector>

namespace CelloDraw
{
    // Every text on the panel is drawn through here, so the check program can list them and prove that each fits and none
    // touches another. x, y are inside `c`; the list holds panel units.
    struct Drawn { juce::String text; juce::Rectangle<float> area; juce::String where; };
    extern std::vector<Drawn>* recorder;                    // null except in the check program
    void put (const juce::Component& c, juce::Graphics&, const juce::String&, const juce::Font&, float x, float y, juce::Colour,
              juce::Justification = juce::Justification::centredLeft);

    // A disabled control is drawn in dimmed colours (not through a transparency layer, which costs far more to draw).
    inline juce::Colour shade (const juce::Component& c, juce::Colour colour) { return c.isEnabled() ? colour : colour.withMultipliedAlpha (CelloStyle::dimAlpha); }
    void lampFor (const juce::Component& c, juce::Graphics&, float cx, float cy, bool lit, float r);

    const juce::Font& capsFont();       // section titles, knob names
    const juce::Font& rowFont();        // row titles
    const juce::Font& choiceFont();     // lamps
    const juce::Font& plainFont();      // values and notes
}

class CelloLookAndFeel : public juce::LookAndFeel_V4
{
public:
    CelloLookAndFeel();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override;
    void drawComboBox (juce::Graphics&, int w, int h, bool down, int bx, int by, int bw, int bh, juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override { return CelloStyle::font (11.0f, false, 1.0f); }
    juce::Font getPopupMenuFont() override { return CelloStyle::font (13.0f); }
    juce::Font getSliderPopupFont (juce::Slider&) override { return CelloStyle::font (13.0f); }
    juce::Font getLabelFont (juce::Label&) override { return CelloStyle::font (11.0f, false, 1.0f); }
    void drawLabel (juce::Graphics&, juce::Label&) override;
};

// Anything that looks at the plugin 30 times a second and redraws itself only when what it shows has changed.
struct Live
{
    virtual ~Live() = default;
    virtual bool look() = 0;            // true: something changed (and it has asked to be redrawn)
};

// A knob bound to one parameter. Its gold range arc is part of the panel's fixed artwork.
class CelloKnob : public juce::Slider
{
public:
    CelloKnob (juce::AudioProcessorValueTreeState&, const juce::String& paramId);
private:
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

// A menu in a gold pill, bound to one parameter: item i is the parameter's lowest value + i.
class CelloMenu : public juce::ComboBox
{
public:
    CelloMenu (juce::RangedAudioParameter&, const juce::StringArray& items);
    void rename (const juce::StringArray& items);           // the same entries under other names
    static constexpr float textRoom (float width) { return width - 26.0f; }
    // What the pill shows: the long scale names in short ("Double Harmonic"); the open menu has them in full.
    static juce::String shortName (const juce::String&);
private:
    juce::RangedAudioParameter& param;
    const float lowest;
    juce::ParameterAttachment attachment;
};

// The Preset menu: choosing the entry already shown loads it again (to undo changes).
class CelloPresetMenu : public CelloMenu
{
public:
    CelloPresetMenu (juce::RangedAudioParameter& p, const juce::StringArray& items) : CelloMenu (p, items) {}
    std::function<void()> onSameAgain;
    void showPopup() override;
    void chosen (int itemIndex);                            // what picking an entry does
};

// A lamp with its label. value >= 0: one choice of a parameter (lit while the parameter has that value).
// value < 0: an on / off switch.
class CelloLamp : public juce::Component
{
public:
    CelloLamp (juce::RangedAudioParameter&, juce::String label, int value);
    void paint (juce::Graphics&) override;
    void enablementChanged() override { repaint(); }
    void mouseDown (const juce::MouseEvent&) override;
    bool isLit() const { return lit; }
    static int widthFor (const juce::String& label);
private:
    juce::String label;
    const int value;
    bool lit = false;
    juce::ParameterAttachment attachment;
};

// One of the four corner buttons: on while held. Glows whenever its seed goes into the grid.
class CelloSeedButton : public juce::Component, public Live
{
public:
    CelloSeedButton (CelloProcessor&, int corner);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    bool look() override;
    bool isLit() const { return lit; }
    static constexpr float radius = 13.0f;
private:
    CelloProcessor& proc;
    const int corner;
    bool held = false, down = false, lit = false;
    juce::ParameterAttachment attachment;
};

// The 16 cells. A click flips one.
class CelloGrid : public juce::Component, public Live
{
public:
    explicit CelloGrid (CelloProcessor&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    bool look() override;
    int shownCells() const { return cells; }
    static constexpr int cell = 44, gap = 8, margin = 5;                    // units; the glow needs the margin
    static constexpr int side = 4 * cell + 3 * gap;
    static juce::Rectangle<float> cellArea (int i);
private:
    CelloProcessor& proc;
    int cells = 0, start = 0;
};

// One cell's note: drag up or down for another note of the scale, double-click for the default, click the lamp to switch
// the cell's note off or on. Lit while it sounds.
class CelloPad : public juce::Component, public Live
{
public:
    CelloPad (CelloProcessor&, int cell);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    bool look() override;
    const juce::String& shownNote() const { return note; }
    bool isSounding() const { return sounding; }
    static constexpr float lampZone = 24.0f, pixelsPerStep = 6.0f;
private:
    CelloProcessor& proc;
    const int cell;
    juce::RangedAudioParameter &noteParam, &onParam;
    juce::String note;
    bool sounding = false, on = true, dragging = false;
    int dragFrom = 0;
};

// The last steps of one of the three values.
class CelloScope : public juce::Component, public Live
{
public:
    CelloScope (CelloProcessor&, int which);
    void paint (juce::Graphics&) override;
    bool look() override;
    static constexpr int kSteps = 13;
private:
    CelloProcessor& proc;
    const int which;
    unsigned seen = 0;
    int glide = 0;
};

// A text that follows the plugin (knob values, the place in the song).
class CelloText : public juce::Component, public Live
{
public:
    CelloText (std::function<juce::String()>, juce::Colour, juce::Justification);
    void paint (juce::Graphics&) override;
    void enablementChanged() override { repaint(); }
    bool look() override;
    const juce::String& shown() const { return text; }
private:
    std::function<juce::String()> source;
    juce::Colour colour;
    juce::Justification just;
    juce::String text;
};
