#include "PluginEditor.h"
#include <cello/Scales.h>

using namespace CelloStyle;
using namespace CelloDraw;

// ------------------------------------------------------------------------------------------------ the layout (units)

namespace
{
    struct Frame { float x, y, w, h; const char* title; };
    constexpr Frame kClock  { 20, 96, 212, 288, "CLOCK" },  kSeed { 20, 404, 212, 292, "SEED" },
                    kGrid   { 266, 96, 300, 318, "GRID" },   kCv   { 266, 434, 300, 262, "CV OUTPUTS" },
                    kNotes  { 600, 96, 340, 424, "GATES AND NOTES" }, kMelody { 600, 540, 340, 156, "MELODY" };

    constexpr float kRing = 31.0f;                              // the gold range arc's radius
    constexpr int kLeft = 36, kRight = 618;                     // where the left and right columns' texts begin
    constexpr int kPill = 22;

    // The cells, and the ring that takes the seeds to the four corner buttons
    constexpr float kCellsX = 316.0f, kCellsY = 152.0f, kCellsR = kCellsX + CelloGrid::side, kCellsB = kCellsY + CelloGrid::side;
    constexpr float kRingL = kCellsX - 26.0f, kRingR = kCellsR + 26.0f, kRingT = kCellsY - 26.0f, kRingB = kCellsB + 26.0f;
    constexpr float kMidX = (kCellsX + kCellsR) * 0.5f, kMidY = (kCellsY + kCellsB) * 0.5f;
    constexpr float kMelodyLine = 600.0f;
    constexpr int kMelodyNowX = 862, kMelodyNowW = 60;            // the melody's note, set into the frame's top line

    constexpr int kPadW = 70, kPadH = 34, kPadGap = 8, kPadsX = 618, kPadsY = 122;
    constexpr int kScopeX = 402, kScopeW = 112, kScopeH = 38;
    constexpr int kKnobY = 436, kLengthX = 752, kNewNotesX = 826, kVelocityX = 900, kSwingX = 70, kSwingY = 298;
    int scopeY (int i) { return 460 + 56 * i; }

    // A path with softly rounded corners through the given points (as Anamnesis).
    juce::Path run (std::initializer_list<juce::Point<float>> pts)
    {
        juce::Path p;
        std::vector<juce::Point<float>> v (pts);
        p.startNewSubPath (v[0]);
        for (size_t i = 1; i < v.size(); ++i) p.lineTo (v[i]);
        return p.createPathWithRoundedCorners (4.0f);
    }
    void stroke (juce::Graphics& g, const juce::Path& p, float w = 0.9f)
    {
        g.setColour (gold());
        g.strokePath (p, juce::PathStrokeType (w));
    }
    void node (juce::Graphics& g, float x, float y)
    {
        g.setColour (panel());
        g.fillEllipse (x - 2.6f, y - 2.6f, 5.2f, 5.2f);
        g.setColour (gold());
        g.drawEllipse (x - 2.6f, y - 2.6f, 5.2f, 5.2f, 0.9f);
    }
    // A straight line that hops over another one at `over`.
    juce::Path hopAcross (float x0, float x1, float y, float over)
    {
        juce::Path p;
        p.startNewSubPath (x0, y);
        p.lineTo (over - 6.0f, y);
        p.quadraticTo (over, y - 10.0f, over + 6.0f, y);
        p.lineTo (x1, y);
        return p;
    }
    juce::Path hopDown (float x, float y0, float y1, float over)
    {
        juce::Path p;
        p.startNewSubPath (x, y0);
        p.lineTo (x, over - 6.0f);
        p.quadraticTo (x + 10.0f, over, x, over + 6.0f);
        p.lineTo (x, y1);
        return p;
    }

    juce::StringArray numbers (int lo, int hi)
    {
        juce::StringArray a;
        for (int i = lo; i <= hi; ++i) a.add (juce::String (i));
        return a;
    }
    juce::StringArray lowestNotes (int key)
    {
        juce::StringArray a;
        for (int o = 0; o <= 6; ++o) a.add (CelloParams::noteName (24 + 12 * o + key));
        return a;
    }
}

// ------------------------------------------------------------------------------------------------ building the panel

juce::RangedAudioParameter& CelloPanel::param (const juce::String& id)
{
    auto* p = proc.getValueTreeState().getParameter (id);
    jassert (p != nullptr);
    return *p;
}

template <typename T> T& CelloPanel::own (T* c, const juce::String& id, juce::Rectangle<int> r)
{
    parts.emplace_back (c);
    c->setBounds (r);
    c->setComponentID (id);
    c->setName (id);
    addAndMakeVisible (*c);
    if (auto* l = dynamic_cast<Live*> (c)) live.push_back (l);
    return *c;
}

CelloKnob& CelloPanel::knob (const char* id, int cx, int cy)
{
    return own (new CelloKnob (proc.getValueTreeState(), id), id, { cx - 31, cy - 31, 62, 62 });
}
CelloMenu& CelloPanel::menu (const char* id, const juce::StringArray& items, int x, int y, int w)
{
    return own (new CelloMenu (param (id), items), id, { x, y, w, kPill });
}
CelloLamp& CelloPanel::lamp (const juce::String& id, const juce::String& label, int value, int cx, int cy)
{
    return own (new CelloLamp (param (id), label, value), value < 0 ? id : id + ":" + juce::String (value),
                { cx - 8, cy - 10, CelloLamp::widthFor (label), 20 });
}
CelloText& CelloPanel::text (std::function<juce::String()> source, juce::Rectangle<int> r, juce::Colour c, juce::Justification j)
{
    return own (new CelloText (std::move (source), c, j), "text", r);
}
// A piece of artwork behind the controls that dims with them.
CelloPanel::Piece& CelloPanel::piece (const juce::String& name, juce::Rectangle<int> r, std::function<void (Piece&, juce::Graphics&)> draw)
{
    auto& c = own (new Piece, "piece " + name, r);
    c.setInterceptsMouseClicks (false, false);
    c.draw = std::move (draw);
    return c;
}

CelloPanel::CelloPanel (CelloProcessor& p) : proc (p)
{
    setLookAndFeel (&lnf);
    using namespace CelloParams;

    // The fixed artwork, drawn once into a stored picture
    backdrop.setBounds (0, 0, panelW, panelH);
    backdrop.setInterceptsMouseClicks (false, false);
    backdrop.setBufferedToImage (true);
    addAndMakeVisible (backdrop);

    // ---- header
    for (int i = 0; i < CelloProcessor::kNumZooms; ++i)
        zoomMenu.addItem ("ZOOM " + juce::String (juce::roundToInt (CelloProcessor::kZooms[i] * 100.0f)) + "%", i + 1);
    zoomMenu.setSelectedId (proc.getZoom() + 1, juce::dontSendNotification);
    zoomMenu.setBounds (836, 14, 104, kPill);
    zoomMenu.setName ("zoom");
    zoomMenu.setComponentID ("zoom");
    zoomMenu.onChange = [this]
    {
        const int z = zoomMenu.getSelectedId() - 1;
        if (z >= 0 && onZoomChosen) onZoomChosen (z);
    };
    addAndMakeVisible (zoomMenu);
    {
        auto& m = own (new CelloPresetMenu (param (preset), presetNames), preset, { 76, 51, 156, kPill });
        m.onSameAgain = [this] { proc.loadPreset(); };
    }
    place = &text ([this]() -> juce::String
    {
        const auto& d = proc.getDisplay();
        if (! d.running.load()) return "Stopped";
        const int n = d.stepsInBar.load();
        const juce::String bar = "Bar " + juce::String (d.bar.load());
        return n > 1 ? bar + ", step " + juce::String (d.step.load()) + " of " + juce::String (n) : bar;
    }, { 800, 56, 140, 14 }, CelloStyle::text(), juce::Justification::centredRight);

    // ---- clock
    menu (step, stepNames, 108, 111, 108);
    menu (restart, restartNames, 108, 145, 108);
    lamp (order, "Ripple (long runs)", 0, kLeft + 5, 214);
    lamp (order, "Together (settles)", 1, kLeft + 5, 234);
    knob (swing, kSwingX, kSwingY);

    // ---- seed
    menu (autoSeed, autoSeedNames, 124, 421, 92);
    variationParts.push_back (&menu (variation, numbers (1, 99), 124, 455, 92));
    for (int i = 0; i < 3; ++i) lamp (keys, keysNames[i], i, kLeft + 5, 527 + 20 * i);

    // ---- grid
    grid = &own (new CelloGrid (proc), "grid", { (int) kCellsX - CelloGrid::margin, (int) kCellsY - CelloGrid::margin,
                                                 CelloGrid::side + 2 * CelloGrid::margin, CelloGrid::side + 2 * CelloGrid::margin });
    const juce::Point<float> corners[4] = { { kRingL, kRingT }, { kRingR, kRingT }, { kRingL, kRingB }, { kRingR, kRingB } };
    for (int i = 0; i < 4; ++i)
        seedButtons.push_back (&own (new CelloSeedButton (proc, i), seedIds[i], juce::Rectangle<int> (36, 36).withCentre (corners[i].toInt())));

    // ---- gates and notes
    for (int i = 0; i < 16; ++i)
        pads.push_back (&own (new CelloPad (proc, i), noteId (i), { kPadsX + (i % 4) * (kPadW + kPadGap), kPadsY + (i / 4) * (kPadH + kPadGap), kPadW, kPadH }));
    menu (scale, scaleNames(), 668, 321, 158);
    menu (key, keyNames, 868, 321, 54);
    octaveMenu = &menu (octave, lowestNotes (0), 714, 355, 70);
    menu (noteChannel, numbers (1, 16), 868, 355, 54);
    lamp (noteMode, noteModeNames[0], 0, kRight + 5, 428);
    lamp (noteMode, noteModeNames[1], 1, kRight + 5, 450);
    lengthParts.push_back (&piece ("length ring", { kLengthX - 34, kKnobY - 34, 68, 84 },
                                   [] (Piece& c, juce::Graphics& g) { drawKnobRing (c, g, 34.0f, 34.0f, "LENGTH", c.isEnabled() ? 1.0f : dimAlpha); }));
    auto value = [this] (const char* id, const char* unit, int cx)
    {
        auto* prm = &param (id);
        return &text ([prm, unit] { return juce::String (juce::roundToInt (prm->convertFrom0to1 (prm->getValue()))) + unit; },
                      { cx - 34, kKnobY + 50, 68, 14 }, muted(), juce::Justification::centred);
    };
    lengthParts.push_back (&knob (length, kLengthX, kKnobY));
    knob (newNotes, kNewNotesX, kKnobY);
    knob (velocity, kVelocityX, kKnobY);
    lengthParts.push_back (value (length, "%", kLengthX));
    value (newNotes, " a step", kNewNotesX);
    value (velocity, "", kVelocityX);
    variationParts.push_back (&piece ("variation label", { kLeft, 458, 80, 16 },
                                      [] (Piece& c, juce::Graphics& g) { put (c, g, "VARIATION", rowFont(), 0.0f, 12.0f, shade (c, goldText())); }));
    {
        auto* sw = &param (swing);
        text ([sw] { return juce::String (juce::roundToInt (sw->convertFrom0to1 (sw->getValue()))) + "%"; }, { kLeft + 82, 297, 40, 14 }, muted(), juce::Justification::centredLeft);
    }

    // ---- CV outputs
    for (int i = 0; i < 3; ++i)
    {
        own (new CelloScope (proc, i), "scope" + juce::String (i + 1), { kScopeX, scopeY (i), kScopeW, kScopeH }).setInterceptsMouseClicks (false, false);
        lamp (valueOnIds[i], "On", -1, 526, scopeY (i) + 19);
    }
    menu (ccChannel, numbers (1, 16), 348, 637, 54);
    menu (glide, glideNames, 464, 637, 86);

    // ---- melody. Everything but its switch is dimmed while it is off.
    melodyParts.push_back (&piece ("melody labels", { kRight, 556, 310, 128 }, [] (Piece& c, juce::Graphics& g)
    {
        auto row = [&] (const char* t, float x, float y) { put (c, g, t, rowFont(), x, y, shade (c, goldText())); };
        row ("FROM", 96.0f, 16.0f);
        row ("PLAYS", 0.0f, 50.0f);
        row ("LOWEST", 0.0f, 84.0f);
        row ("RANGE", 146.0f, 84.0f);
        row ("CHANNEL", 0.0f, 116.0f);
        put (c, g, "Uses the Scale and Key above", plainFont(), 146.0f, 116.0f, shade (c, muted()));
    }));
    lamp (melodyOn, "Melody on", -1, kRight + 5, 568);
    const int fromX[3] = { kRight + 146, kRight + 190, kRight + 257 };
    for (int i = 0; i < 3; ++i) melodyParts.push_back (&lamp (melodyFrom, melodyFromNames[i], i, fromX[i], 568));
    melodyParts.push_back (&lamp (melodyPlays, melodyPlaysNames[0], 0, kRight + 58, 602));
    melodyParts.push_back (&lamp (melodyPlays, melodyPlaysNames[1], 1, kRight + 176, 602));
    melodyParts.push_back (melodyOctaveMenu = &menu (melodyOctave, lowestNotes (0), kRight + 62, 625, 64));
    melodyParts.push_back (&menu (melodyRange, melodyRangeNames, kRight + 196, 625, 108));
    melodyParts.push_back (&menu (melodyChannel, numbers (1, 16), kRight + 70, 657, 56));
    melodyNow = &text ([this]() -> juce::String
    {
        const auto& d = proc.getDisplay();
        if (! proc.getReader().read().melodyOn) return "Off";
        if (! d.running.load()) return "Stopped";
        return d.melody.load() < 0 ? juce::String ("Rest") : noteName (d.melody.load());
    }, { kMelodyNowX, (int) kMelody.y - 6, kMelodyNowW, 14 }, CelloStyle::text(), juce::Justification::centred);

    updateDims();
    startTimerHz (30);
}

CelloPanel::~CelloPanel()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

// A control that does nothing at the moment is dimmed: Length in Held, Variation without automatic seeds, the melody's
// settings while it is off.
void CelloPanel::updateDims()
{
    const auto s = proc.getReader().read();
    auto set = [] (std::vector<juce::Component*>& parts_, bool on)
    {
        for (auto* c : parts_) c->setEnabled (on);            // a disabled control draws itself dimmed
    };
    set (lengthParts, s.noteMode == cello::noteEveryStep);
    set (variationParts, s.autoSeed != cello::autoOff);
    set (melodyParts, s.melodyOn);
    if (s.key != shownKey)
    {
        shownKey = s.key;
        octaveMenu->rename (lowestNotes (s.key));
        melodyOctaveMenu->rename (lowestNotes (s.key));
    }
}

int CelloPanel::tick()
{
    updateDims();
    int n = 0;
    for (auto* l : live) n += l->look() ? 1 : 0;
    return n;
}

juce::Array<juce::Rectangle<int>> CelloPanel::liveAreas() const
{
    juce::Array<juce::Rectangle<int>> a;
    for (auto* l : live) a.add (dynamic_cast<juce::Component*> (l)->getBounds());
    return a;
}

// ------------------------------------------------------------------------------------------------ fixed artwork

void CelloPanel::drawKnobRing (const juce::Component& c, juce::Graphics& g, float cx, float cy, const juce::String& name, float alpha)
{
    // The range arc (7:30 round to 4:30) with a dot at each end, and the name
    juce::Path arc;
    arc.addCentredArc (cx, cy, kRing, kRing, 0.0f, juce::degreesToRadians (-135.0f), juce::degreesToRadians (135.0f), true);
    g.setColour (gold().withMultipliedAlpha (alpha));
    g.strokePath (arc, juce::PathStrokeType (0.9f));
    const float d = kRing * 0.70710678f;
    g.fillEllipse (cx - d - 1.8f, cy + d - 1.8f, 3.6f, 3.6f);
    g.fillEllipse (cx + d - 1.8f, cy + d - 1.8f, 3.6f, 3.6f);
    if (name.isNotEmpty())
    {
        static const juce::Font f = font (11.0f, false, 1.4f);
        put (c, g, name, f, cx, cy + 46.0f, CelloStyle::text().withMultipliedAlpha (alpha), juce::Justification::centred);
    }
}

void CelloPanel::paintBackdrop (juce::Graphics& g)
{
    const auto& c = backdrop;
    const auto left = juce::Justification::centredLeft, mid = juce::Justification::centred;
    auto row   = [&] (const char* s, int x, int y) { put (c, g, s, rowFont(), (float) x, (float) y, goldText()); };
    auto note  = [&] (const juce::String& s, float x, float y, juce::Justification j) { put (c, g, s, plainFont(), x, y, muted(), j); };

    g.setColour (panel());
    g.fillRoundedRectangle (backdrop.getLocalBounds().toFloat(), 12.0f);

    // ---- header
    put (c, g, JucePlugin_Name, titleFont(), 480.0f, titleBaseline, goldText(), mid);
    g.setColour (gold());
    g.fillRect (228.0f, 24.6f, ornamentLeftEnd - 228.0f, 0.8f);
    g.fillRect (ornamentRightStart, 24.6f, 732.0f - ornamentRightStart, 0.8f);
    g.fillEllipse (226.2f, 23.2f, 3.6f, 3.6f);
    g.fillEllipse (730.2f, 23.2f, 3.6f, 3.6f);
    put (c, g, "PARTICLEDOTS", font (11.0f, false, 2.5f), 22.0f, 29.0f, muted());
    row ("PRESET", 22, 66);
    note ("Keeps Scale and Key", 242.0f, 66.0f, left);
    note ("Stopped: a click draws the start pattern.  Playing: a click flips a cell.", 372.0f, 66.0f, left);

    // ---- section frames, each with its title set into the top line
    for (const auto& f : { kClock, kSeed, kGrid, kCv, kNotes, kMelody })
    {
        g.setColour (gold());
        g.drawRoundedRectangle (f.x + 0.5f, f.y + 0.5f, f.w, f.h, 10.0f, 0.9f);
        const float tw = widthOf (f.title, capsFont()), tx = f.x + 18.0f;
        g.setColour (panel());
        g.fillRect (tx - 6.0f, f.y - 5.0f, tw + 12.0f, 10.0f);
        put (c, g, f.title, capsFont(), tx, f.y + 4.5f, goldText());
    }
    g.setColour (panel());                                       // room for the melody's note
    g.fillRect ((float) kMelodyNowX, kMelody.y - 5.0f, (float) kMelodyNowW, 10.0f);

    // ---- flow lines. Clock: a step for every cell. Seed: round to the four corners. The cells: to the notes and the values.
    // The values: to the melody.
    {
        const float b = CelloSeedButton::radius;
        stroke (g, run ({ { kRingL + b, kRingT }, { kRingR - b, kRingT } }));
        stroke (g, run ({ { kRingL + b, kRingB }, { kRingR - b, kRingB } }));
        stroke (g, run ({ { kRingL, kRingT + b }, { kRingL, kRingB - b } }));
        stroke (g, run ({ { kRingR, kRingT + b }, { kRingR, kRingB - b } }));
        const float d = 9.2f;
        stroke (g, run ({ { kRingL + d, kRingT + d }, { kCellsX - 2.0f, kCellsY - 2.0f } }));
        stroke (g, run ({ { kRingR - d, kRingT + d }, { kCellsR + 2.0f, kCellsY - 2.0f } }));
        stroke (g, run ({ { kRingL + d, kRingB - d }, { kCellsX - 2.0f, kCellsB + 2.0f } }));
        stroke (g, run ({ { kRingR - d, kRingB - d }, { kCellsR + 2.0f, kCellsB + 2.0f } }));

        const float seedOut = kSeed.x + kSeed.w + 0.5f, seedY = kSeed.y + 40.0f, join = kCellsB - 30.0f;
        stroke (g, run ({ { seedOut, seedY }, { 249.0f, seedY }, { 249.0f, join }, { kRingL, join } }));
        node (g, seedOut, seedY);
        g.setColour (gold());
        g.fillEllipse (kRingL - 2.0f, join - 2.0f, 4.0f, 4.0f);

        const float clockOut = kClock.x + kClock.w + 0.5f;
        stroke (g, hopAcross (clockOut, kCellsX - 4.0f, kMidY, kRingL));
        node (g, clockOut, kMidY);
        node (g, kCellsX - 4.0f, kMidY);
        stroke (g, hopAcross (kCellsR + 4.0f, kNotes.x + 0.5f, kMidY, kRingR));
        node (g, kCellsR + 4.0f, kMidY);
        node (g, kNotes.x + 0.5f, kMidY);
        stroke (g, hopDown (kMidX, kCellsB + 4.0f, kCv.y + 0.5f, kRingB));
        node (g, kMidX, kCellsB + 4.0f);
        node (g, kMidX, kCv.y + 0.5f);
        stroke (g, run ({ { kCv.x + kCv.w + 0.5f, kMelodyLine }, { kMelody.x + 0.5f, kMelodyLine } }));
        node (g, kCv.x + kCv.w + 0.5f, kMelodyLine);
        node (g, kMelody.x + 0.5f, kMelodyLine);
    }

    // ---- clock
    row ("STEP", kLeft, 126);
    row ("RESTART", kLeft, 160);
    row ("CELL ORDER", kLeft, 196);
    drawKnobRing (c, g, (float) kSwingX, (float) kSwingY, {}, 1.0f);
    row ("SWING", kLeft + 82, 292);
    note (juce::String::fromUTF8 ("Follows Logic\xe2\x80\x99s tempo and bars"), kClock.x + kClock.w * 0.5f, 358.0f, mid);

    // ---- seed
    row ("AUTO SEED", kLeft, 436);
    row ("KEYS YOU PLAY", kLeft, 508);
    row ("WHICH CORNER", kLeft, 602);
    for (int k = 0; k < 4; ++k)
    {
        const float y = 620.0f + 17.0f * (float) k;
        for (int j = 0; j < 3; ++j)
            put (c, g, CelloParams::keyNames[k + 4 * j], plainFont(), (float) (kLeft + 24 * j), y, CelloStyle::text());
        note ("corner " + juce::String (k + 1), (float) kLeft + 82.0f, y, left);
    }

    // ---- grid
    note ("Dot: the start pattern", 280.0f, 405.0f, left);

    // ---- gates and notes
    note ("Drag a pad: another note of the scale. Its lamp: on or off.", kNotes.x + kNotes.w * 0.5f, 306.0f, mid);
    row ("SCALE", kRight, 336);
    row ("KEY", kRight + 220, 336);
    row ("LOWEST NOTE", kRight, 370);
    row ("CHANNEL", kRight + 182, 370);
    put (c, g, juce::String::fromUTF8 ("A CELL\xe2\x80\x99S NOTE"), rowFont(), (float) kRight, 408.0f, goldText());
    note ("Held: until the", (float) kRight, 476.0f, left);
    note ("cell goes dark", (float) kRight, 491.0f, left);
    drawKnobRing (c, g, (float) kNewNotesX, (float) kKnobY, "NEW NOTES", 1.0f);
    drawKnobRing (c, g, (float) kVelocityX, (float) kKnobY, "VELOCITY", 1.0f);

    // ---- CV outputs
    static const char* const names[3] = { "Top half", "Bottom half", "Whole grid" };
    static const juce::Font nameFont = font (11.0f, false, 0.6f);
    for (int k = 0; k < 3; ++k)
    {
        const float y = (float) scopeY (k);
        for (int i = 0; i < 16; ++i)
        {
            const juce::Rectangle<float> r (282.0f + (float) (i % 4) * 7.0f, y + 6.0f + (float) (i / 4) * 7.0f, 5.0f, 5.0f);
            g.setColour (gold());
            if (k == cello::valueWhole || (i / 8) == k) g.fillRoundedRectangle (r, 1.0f);
            else g.drawRoundedRectangle (r.reduced (0.3f), 1.0f, 0.6f);
        }
        put (c, g, names[k], nameFont, 320.0f, y + 16.0f, CelloStyle::text());
        note ("CC " + juce::String (cello::kCoarseCc[k]) + " + " + juce::String (cello::kFineCc[k]), 320.0f, y + 32.0f, left);
        g.setColour (gold());
        g.drawRoundedRectangle ((float) kScopeX + 0.5f, y + 0.5f, (float) kScopeW - 1.0f, (float) kScopeH - 1.0f, 5.0f, 0.6f);
    }
    row ("CHANNEL", 282, 652);
    row ("GLIDE", 420, 652);
}

// ================================================================================================ editor

CelloEditor::CelloEditor (CelloProcessor& p) : juce::AudioProcessorEditor (p), proc (p), panel (p)
{
    addAndMakeVisible (panel);
    panel.setBounds (0, 0, panelW, panelH);
    panel.onZoomChosen = [this] (int z) { applyZoom (z); };
    setResizable (false, false);
    applyZoom (proc.getZoom());
}

void CelloEditor::applyZoom (int z)
{
    proc.setZoom (z);
    const float s = CelloProcessor::kZooms[proc.getZoom()];
    setSize (juce::roundToInt ((float) panelW * s), juce::roundToInt ((float) panelH * s));
}

void CelloEditor::paint (juce::Graphics& g) { g.fillAll (window()); }

void CelloEditor::resized()
{
    panel.setTransform (juce::AffineTransform::scale ((float) getWidth() / (float) panelW));
}
