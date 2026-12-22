#include "Controls.h"
#include <CelloFontData.h>

using namespace CelloStyle;

// ------------------------------------------------------------------------------------------------ fonts (as Anamnesis)

namespace
{
    juce::Typeface::Ptr load (const char* data, int size)
    {
        return juce::Typeface::createSystemTypefaceFor (data, (size_t) size);
    }
    struct Faces
    {
        juce::Typeface::Ptr regular = load (CelloFontData::SpaceGroteskRegular_ttf, CelloFontData::SpaceGroteskRegular_ttfSize);
        juce::Typeface::Ptr medium  = load (CelloFontData::SpaceGroteskMedium_ttf, CelloFontData::SpaceGroteskMedium_ttfSize);
        juce::Typeface::Ptr title   = load (CelloFontData::MarcellusRegular_ttf, CelloFontData::MarcellusRegular_ttfSize);
    };
    Faces& faces() { static Faces f; return f; }

    juce::Font make (juce::Typeface::Ptr face, float size, float spacing)
    {
        // If a font could not be read for any reason, fall back to the system font rather than draw nothing.
        juce::FontOptions o = face != nullptr ? juce::FontOptions (face) : juce::FontOptions();
        juce::Font f (o.withPointHeight (size));
        if (spacing > 0.0f)
            f = f.withExtraKerningFactor (spacing / f.getHeight());
        return f;
    }
}

juce::Font CelloStyle::font (float size, bool medium, float spacing) { return make (medium ? faces().medium : faces().regular, size, spacing); }
juce::Font CelloStyle::titleFont() { return make (faces().title, titleSize, 6.0f); }

namespace CelloDraw
{
    std::vector<Drawn>* recorder = nullptr;

    void put (const juce::Component& c, juce::Graphics& g, const juce::String& s, const juce::Font& f, float x, float y, juce::Colour colour,
              juce::Justification just)
    {
        textIn (g, s, f, x, y, colour, just);
        if (recorder == nullptr || s.isEmpty()) return;
        juce::GlyphArrangement ga;
        ga.addLineOfText (f, s, 0.0f, 0.0f);
        const auto ink = ga.getBoundingBox (0, -1, true);
        const float w = ink.getWidth();
        const float left = just == juce::Justification::centredLeft ? x : (just == juce::Justification::centredRight ? x - w : x - w * 0.5f);
        const float cap = f.getHeight() * 0.56f;                  // the height of the capitals
        juce::Rectangle<float> r (left, y - cap, w, cap + 1.0f);
        if (c.getParentComponent() != nullptr) r = r.translated ((float) c.getX(), (float) c.getY());
        recorder->push_back ({ s, r, c.getName() });
    }

    void lampFor (const juce::Component& c, juce::Graphics& g, float cx, float cy, bool lit, float r)
    {
        if (c.isEnabled()) { drawLamp (g, cx, cy, lit, r); return; }
        if (lit)
        {
            g.setColour (shade (c, lamp().withAlpha (0.22f)));
            g.fillEllipse (cx - r * 2.2f, cy - r * 2.2f, r * 4.4f, r * 4.4f);
            g.setColour (shade (c, lamp()));
            g.fillEllipse (cx - r, cy - r, r * 2.0f, r * 2.0f);
        }
        else
        {
            g.setColour (shade (c, muted()));
            g.drawEllipse (cx - r + 0.3f, cy - r + 0.3f, r * 2.0f - 0.6f, r * 2.0f - 0.6f, 0.9f);
        }
    }

    const juce::Font& capsFont()   { static const juce::Font f = font (11.0f, false, 2.0f); return f; }
    const juce::Font& rowFont()    { static const juce::Font f = font (11.0f, false, 1.5f); return f; }
    const juce::Font& choiceFont() { static const juce::Font f = font (11.0f, false, 1.0f); return f; }
    const juce::Font& plainFont()  { static const juce::Font f = font (11.0f); return f; }
}

// ------------------------------------------------------------------------------------------------ look (as Anamnesis)

CelloLookAndFeel::CelloLookAndFeel()
{
    setColour (juce::PopupMenu::backgroundColourId, menu());
    setColour (juce::PopupMenu::textColourId, text());
    setColour (juce::PopupMenu::highlightedBackgroundColourId, lampFill());
    setColour (juce::PopupMenu::highlightedTextColourId, text());
    setColour (juce::ComboBox::textColourId, text());
    setColour (juce::ComboBox::backgroundColourId, panel());
    setColour (juce::ComboBox::outlineColourId, gold());
    setColour (juce::ComboBox::arrowColourId, gold());
    setColour (juce::BubbleComponent::backgroundColourId, menu());
    setColour (juce::BubbleComponent::outlineColourId, gold());
    setColour (juce::TooltipWindow::textColourId, text());
    setColour (juce::Label::textColourId, text());
}

void CelloLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float start, float end,
                                         juce::Slider& slider)
{
    const auto r = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h);
    const float u = juce::jmin (r.getWidth(), r.getHeight()) / 62.0f;     // one panel unit
    const auto c = r.getCentre();
    auto disc = [&] (float radius, juce::Colour fill, juce::Colour line, float lw)
    {
        g.setColour (CelloDraw::shade (slider, fill));
        g.fillEllipse (c.x - radius, c.y - radius, radius * 2.0f, radius * 2.0f);
        g.setColour (CelloDraw::shade (slider, line));
        g.drawEllipse (c.x - radius, c.y - radius, radius * 2.0f, radius * 2.0f, lw);
    };
    disc (22.0f * u, skirt(), skirtLine(), 1.2f * u);
    disc (16.0f * u, cap(), capLine(), 0.8f * u);

    const float a = start + pos * (end - start);
    const float sx = std::sin (a), sy = -std::cos (a);
    juce::Path p;
    p.startNewSubPath (c.x + 5.0f * u * sx, c.y + 5.0f * u * sy);
    p.lineTo (c.x + 15.0f * u * sx, c.y + 15.0f * u * sy);
    g.setColour (CelloDraw::shade (slider, pointer()));
    g.strokePath (p, juce::PathStrokeType (2.0f * u, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void CelloLookAndFeel::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box)
{
    const auto r = juce::Rectangle<float> (0.0f, 0.0f, (float) w, (float) h).reduced (0.5f);
    g.setColour (CelloDraw::shade (box, gold()));
    g.drawRoundedRectangle (r, r.getHeight() * 0.5f, 0.8f);
    juce::Path chevron;
    const float cx = (float) w - 13.0f, cy = (float) h * 0.5f;
    chevron.startNewSubPath (cx - 4.0f, cy - 2.5f);
    chevron.lineTo (cx, cy + 2.5f);
    chevron.lineTo (cx + 4.0f, cy - 2.5f);
    g.strokePath (chevron, juce::PathStrokeType (0.9f));
}

void CelloLookAndFeel::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    label.setBorderSize (juce::BorderSize<int> (0));
    label.setBounds (0, 0, box.getWidth() - 14, box.getHeight());
    label.setJustificationType (juce::Justification::centred);
    label.setFont (font (11.0f, false, 1.0f));
}

// The text of a menu, on the same baseline as every other text of the panel.
void CelloLookAndFeel::drawLabel (juce::Graphics& g, juce::Label& label)
{
    auto* box = dynamic_cast<juce::ComboBox*> (label.getParentComponent());
    if (box == nullptr) { LookAndFeel_V4::drawLabel (g, label); return; }
    CelloDraw::put (*box, g, CelloMenu::shortName (label.getText()), CelloDraw::choiceFont(), (float) label.getWidth() * 0.5f, (float) label.getHeight() * 0.5f + 4.0f,
                    CelloDraw::shade (*box, text()), juce::Justification::centred);
}

// ------------------------------------------------------------------------------------------------ knob, menu, lamp

CelloKnob::CelloKnob (juce::AudioProcessorValueTreeState& state, const juce::String& paramId)
    : juce::Slider (juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox)
{
    setRotaryParameters (juce::degreesToRadians (-135.0f), juce::degreesToRadians (135.0f), true);
    setPopupDisplayEnabled (true, true, nullptr);
    setVelocityModeParameters (0.6, 1, 0.0, true, juce::ModifierKeys::shiftModifier);   // hold Shift for fine moves
    attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, paramId, *this);
    if (auto* p = state.getParameter (paramId))
        setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));     // double-click: back to default
}

CelloMenu::CelloMenu (juce::RangedAudioParameter& p, const juce::StringArray& items)
    : param (p), lowest (p.getNormalisableRange().start),
      attachment (p, [this] (float v) { setSelectedItemIndex (juce::roundToInt (v - lowest), juce::dontSendNotification); }, nullptr)
{
    addItemList (items, 1);
    onChange = [this] { if (getSelectedItemIndex() >= 0) attachment.setValueAsCompleteGesture (lowest + (float) getSelectedItemIndex()); };
    attachment.sendInitialUpdate();
}

juce::String CelloMenu::shortName (const juce::String& s)
{
    if (s.startsWith ("Octatonic")) return s.contains ("Whole-Half") ? "Octatonic W-H" : "Octatonic H-W";
    return s.upToFirstOccurrenceOf (" (", false, false);
}

void CelloMenu::rename (const juce::StringArray& items)
{
    const int now = getSelectedItemIndex();
    for (int i = 0; i < items.size(); ++i) changeItemText (i + 1, items[i]);
    setSelectedItemIndex (-1, juce::dontSendNotification);
    setSelectedItemIndex (now, juce::dontSendNotification);
}

void CelloPresetMenu::showPopup()
{
    juce::PopupMenu m;
    for (int i = 0; i < getNumItems(); ++i) m.addItem (i + 1, getItemText (i), true, i == getSelectedItemIndex());
    m.setLookAndFeel (&getLookAndFeel());
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withItemThatMustBeVisible (getSelectedId())
                         .withInitiallySelectedItem (getSelectedId()).withMinimumWidth (getWidth()).withMaximumNumColumns (1),
                     [safe = juce::Component::SafePointer<CelloPresetMenu> (this)] (int result)
                     {
                         if (safe == nullptr) return;
                         safe->hidePopup();
                         if (result > 0) safe->chosen (result - 1);
                     });
}

void CelloPresetMenu::chosen (int i)
{
    if (i != getSelectedItemIndex()) setSelectedItemIndex (i, juce::sendNotificationSync);
    else if (onSameAgain) onSameAgain();
}

CelloLamp::CelloLamp (juce::RangedAudioParameter& p, juce::String l, int v)
    : label (std::move (l)), value (v),
      attachment (p, [this] (float x)
      {
          const bool on = value < 0 ? x >= 0.5f : juce::roundToInt (x) == value;
          if (on != lit) { lit = on; repaint(); }
      }, nullptr)
{
    attachment.sendInitialUpdate();
}

int CelloLamp::widthFor (const juce::String& l) { return (int) std::ceil (18.0f + widthOf (l, CelloDraw::choiceFont()) + 2.0f); }

void CelloLamp::paint (juce::Graphics& g)
{
    const float cy = (float) getHeight() * 0.5f;
    CelloDraw::lampFor (*this, g, 8.0f, cy, lit, lit ? 3.2f : 3.0f);
    CelloDraw::put (*this, g, label, CelloDraw::choiceFont(), 18.0f, cy + 4.0f, CelloDraw::shade (*this, lit ? text() : muted()));
}

void CelloLamp::mouseDown (const juce::MouseEvent&)
{
    if (! isEnabled()) return;
    if (value < 0) attachment.setValueAsCompleteGesture (lit ? 0.0f : 1.0f);
    else if (! lit) attachment.setValueAsCompleteGesture ((float) value);
}

// ------------------------------------------------------------------------------------------------ seed button

CelloSeedButton::CelloSeedButton (CelloProcessor& p, int c)
    : proc (p), corner (c),
      attachment (*p.getValueTreeState().getParameter (CelloParams::seedIds[c]), [this] (float v) { held = v >= 0.5f; look(); }, nullptr)
{
    attachment.sendInitialUpdate();
}

bool CelloSeedButton::look()
{
    const auto& d = proc.getDisplay();
    const bool now = held || (d.running.load() && ((d.seeds.load() >> corner) & 1) != 0);
    if (now == lit) return false;
    lit = now;
    repaint();
    return true;
}

void CelloSeedButton::paint (juce::Graphics& g)
{
    const float cx = (float) getWidth() * 0.5f, cy = (float) getHeight() * 0.5f, r = radius;
    if (lit)
    {
        g.setColour (lamp().withAlpha (0.18f));
        g.fillEllipse (cx - 18.0f, cy - 18.0f, 36.0f, 36.0f);
    }
    g.setColour (lit ? lampFill() : skirt());
    g.fillEllipse (cx - r, cy - r, r * 2.0f, r * 2.0f);
    g.setColour (lit ? lamp() : gold());
    g.drawEllipse (cx - r, cy - r, r * 2.0f, r * 2.0f, lit ? 1.4f : 1.1f);
    CelloDraw::put (*this, g, juce::String (corner + 1), CelloDraw::plainFont(), cx, cy + 4.0f, text(), juce::Justification::centred);
}

void CelloSeedButton::mouseDown (const juce::MouseEvent&)
{
    if (down) return;
    down = true;
    attachment.beginGesture();
    attachment.setValueAsPartOfGesture (1.0f);
}
void CelloSeedButton::mouseUp (const juce::MouseEvent&)
{
    if (! down) return;
    down = false;
    attachment.setValueAsPartOfGesture (0.0f);
    attachment.endGesture();
}

// ------------------------------------------------------------------------------------------------ grid

CelloGrid::CelloGrid (CelloProcessor& p) : proc (p) { look(); }

juce::Rectangle<float> CelloGrid::cellArea (int i)
{
    return { (float) (margin + (i % 4) * (cell + gap)), (float) (margin + (i / 4) * (cell + gap)), (float) cell, (float) cell };
}

bool CelloGrid::look()
{
    const auto& d = proc.getDisplay();
    const int s = proc.getReader().start();
    const int now = d.running.load() ? d.cells.load() : s;             // stopped: the start pattern
    if (now == cells && s == start) return false;
    cells = now;
    start = s;
    repaint();
    return true;
}

void CelloGrid::paint (juce::Graphics& g)
{
    for (int i = 0; i < 16; ++i)
    {
        const auto r = cellArea (i);
        const bool alive = ((cells >> i) & 1) != 0;
        if (alive)
        {
            g.setColour (lamp().withAlpha (0.18f));
            g.fillRoundedRectangle (r.expanded (4.0f), 9.0f);
            g.setColour (lamp());
            g.fillRoundedRectangle (r, 6.0f);
        }
        else
        {
            g.setColour (skirt());
            g.fillRoundedRectangle (r.reduced (0.5f), 6.0f);
            g.setColour (gold());
            g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, 0.7f);
        }
        if (((start >> i) & 1) != 0)
        {
            g.setColour (alive ? pointer() : gold());
            g.fillEllipse (r.getX() + 5.4f, r.getY() + 5.4f, 5.2f, 5.2f);
        }
    }
}

void CelloGrid::mouseDown (const juce::MouseEvent& e)
{
    for (int i = 0; i < 16; ++i)
        if (cellArea (i).expanded ((float) gap * 0.5f).contains (e.position)) { proc.clickCell (i); break; }
    look();
}

// ------------------------------------------------------------------------------------------------ pad

CelloPad::CelloPad (CelloProcessor& p, int c)
    : proc (p), cell (c), noteParam (*p.getValueTreeState().getParameter (CelloParams::noteId (c))),
      onParam (*p.getValueTreeState().getParameter (CelloParams::onId (c)))
{
    look();
}

bool CelloPad::look()
{
    const auto s = proc.getReader().read();
    const juce::String n = CelloParams::noteName (cello::pitchOf (s.noteStep[cell], s.scale, s.key, s.octave));
    const bool o = ((s.cellsOn >> cell) & 1) != 0, now = ((proc.getDisplay().sounding.load() >> cell) & 1) != 0;
    if (n == note && o == on && now == sounding) return false;
    note = n; on = o; sounding = now;
    repaint();
    return true;
}

void CelloPad::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat().reduced (0.6f);
    g.setColour (sounding ? lampFill() : skirt());
    g.fillRoundedRectangle (r, 8.0f);
    g.setColour (sounding ? lamp() : gold());
    g.drawRoundedRectangle (r, 8.0f, sounding ? 1.2f : 0.7f);
    drawLamp (g, 13.0f, (float) getHeight() * 0.5f, on, 2.6f);
    static const juce::Font f = font (12.0f);
    CelloDraw::put (*this, g, note, f, 42.0f, (float) getHeight() * 0.5f + 4.0f, on ? text() : muted(), juce::Justification::centred);
}

void CelloPad::mouseDown (const juce::MouseEvent& e)
{
    if (e.position.x < lampZone)
    {
        onParam.beginChangeGesture();
        onParam.setValueNotifyingHost (on ? 0.0f : 1.0f);
        onParam.endChangeGesture();
        look();
        return;
    }
    dragging = true;
    dragFrom = juce::roundToInt (noteParam.convertFrom0to1 (noteParam.getValue()));
    noteParam.beginChangeGesture();
}
void CelloPad::mouseDrag (const juce::MouseEvent& e)
{
    if (! dragging) return;
    const float to = (float) juce::jlimit (0, cello::kMaxNoteStep, dragFrom + juce::roundToInt ((e.mouseDownPosition.y - e.position.y) / pixelsPerStep));
    if (std::abs (to - noteParam.convertFrom0to1 (noteParam.getValue())) > 0.4f) noteParam.setValueNotifyingHost (noteParam.convertTo0to1 (to));
    look();
}
void CelloPad::mouseUp (const juce::MouseEvent&)
{
    if (! dragging) return;
    dragging = false;
    noteParam.endChangeGesture();
}
void CelloPad::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (e.position.x < lampZone) return;
    noteParam.setValueNotifyingHost (noteParam.getDefaultValue());
    look();
}

// ------------------------------------------------------------------------------------------------ scope

CelloScope::CelloScope (CelloProcessor& p, int w) : proc (p), which (w) {}

bool CelloScope::look()
{
    const unsigned n = proc.getDisplay().count.load();
    const int gl = proc.getReader().glideNow();
    if (n == seen && gl == glide) return false;
    seen = n;
    glide = gl;
    repaint();
    return true;
}

void CelloScope::paint (juce::Graphics& g)
{
    const auto& d = proc.getDisplay();
    const int have = (int) juce::jmin ((unsigned) kSteps, seen);
    if (have == 0) return;
    const float w = (float) getWidth() - 8.0f, h = (float) getHeight() - 8.0f, stepW = w / (float) kSteps;
    juce::Path p;
    float x = 4.0f + stepW * (float) (kSteps - have), y = 0.0f;
    for (int i = 0; i < have; ++i)
    {
        const auto packed = d.history[(seen - (unsigned) (have - i)) % CelloDisplay::kHistory].load();
        y = 4.0f + h * (1.0f - (float) ((packed >> (14 * which)) & 16383u) / 16383.0f);
        // with Glide the value takes part of the step to get there
        if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x + stepW * (float) cello::kGlides[juce::jlimit (0, cello::kNumGlides - 1, glide)], y);
        x += stepW;
        p.lineTo (x, y);
    }
    g.setColour (text());
    g.strokePath (p, juce::PathStrokeType (1.2f));
    g.setColour (lamp());
    g.fillEllipse (x - 2.6f, y - 2.6f, 5.2f, 5.2f);
}

// ------------------------------------------------------------------------------------------------ text

CelloText::CelloText (std::function<juce::String()> s, juce::Colour c, juce::Justification j)
    : source (std::move (s)), colour (c), just (j)
{
    setInterceptsMouseClicks (false, false);
    look();
}
bool CelloText::look()
{
    const auto now = source();
    if (now == text) return false;
    text = now;
    repaint();
    return true;
}
void CelloText::paint (juce::Graphics& g)
{
    const float x = just == juce::Justification::centredLeft ? 0.0f : (just == juce::Justification::centredRight ? (float) getWidth() : (float) getWidth() * 0.5f);
    CelloDraw::put (*this, g, text, CelloDraw::plainFont(), x, (float) getHeight() - 4.0f, CelloDraw::shade (*this, colour), just);
}
