#include "Controls.h"

using namespace look;
using juce::Justification;
using Weight = look::Weight;

namespace
{
    // Mandos que corresponden a cada destino de la matriz, en su mismo orden.
    const char* const destParams[] { "", "position", "b_position", "", "tune", "b_tune", "a_level", "b_level", "a_pan", "b_pan",
                                     "a_detune", "b_detune", "sub_level", "noise_level", "f_cutoff", "f_reso", "l1_rate", "l2_rate" };
    static_assert (std::size (destParams) == (size_t) synth::ModDest::count);

    juce::String row (int i, const char* what) { return "m" + juce::String (i) + "_" + what; }

    void chevron (juce::Graphics& g, juce::Point<float> c, juce::Colour colour)
    {
        juce::Path p;
        p.startNewSubPath (c.x - 4.0f, c.y - 2.0f);
        p.lineTo (c.x, c.y + 2.0f);
        p.lineTo (c.x + 4.0f, c.y - 2.0f);
        g.setColour (colour);
        g.strokePath (p, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
}

//==============================================================================
void Live::poll()
{
    bool changed = false;
    for (auto& w : watched)
        if (const double now = w.read(); now != w.last) { w.last = now; changed = true; }
    if (changed) repaint();
}

void Live::watch (const juce::String& id)
{
    const auto* v = ui.synth.apvts.getRawParameterValue (id);
    jassert (v != nullptr);
    watch ([v] { return (double) v->load (std::memory_order_relaxed); });
}

//==============================================================================
juce::RangedAudioParameter& Ui::param (const juce::String& id) const
{
    auto* p = synth.apvts.getParameter (id);
    jassert (p != nullptr);
    return *p;
}

void Ui::set (const juce::String& id, float v) const
{
    auto& p = param (id);
    p.beginChangeGesture();
    p.setValueNotifyingHost (p.convertTo0to1 (v));
    p.endChangeGesture();
}

juce::StringArray Ui::choices (const juce::String& id) const
{
    return dynamic_cast<juce::AudioParameterChoice&> (param (id)).choices;
}

int Ui::destFor (const juce::String& id)
{
    for (int i = 1; i < (int) std::size (destParams); ++i) if (id == destParams[i]) return i;
    return 0;
}

Ui::Mod Ui::modulation (int dest) const
{
    Mod m;
    if (dest == 0) return m;
    for (int i = 1; i <= synth::numSlots; ++i)
        if (const int source = intValue (row (i, "src")); source > 0 && intValue (row (i, "dst")) == dest)
        {
            m.amount += value (row (i, "amt"));
            m.swings = m.swings || source == (int) synth::ModSource::lfo1 || source == (int) synth::ModSource::lfo2
                                || source == (int) synth::ModSource::random;
            if (m.source == 0) m.source = source;
        }
    return m;
}

float Ui::modulatedPosition (const juce::String& id, int dest, float mod) const
{
    using D = synth::ModDest;
    const auto d = (D) dest;
    float v = value (id);
    if (d == D::cutoff)                               v *= std::exp2 (7.0f * mod);
    else if (d == D::lfo1Rate || d == D::lfo2Rate)    v *= std::exp2 (4.0f * juce::jlimit (-2.0f, 2.0f, mod));
    else                                              v += mod;
    const auto& range = param (id).getNormalisableRange();
    return range.convertTo0to1 (juce::jlimit (range.start, range.end, v));
}

float Ui::livePosition (const juce::String& id, int dest) const
{
    if (const auto m = synth.getMonitor(); dest > 0 && m.active) return modulatedPosition (id, dest, m.mod[(size_t) dest]);
    return param (id).getValue();
}

ModRange modRange (const Ui& ui, const juce::String& id, int dest, float position)
{
    using D = synth::ModDest;
    const auto m = ui.modulation (dest);
    if (m.source == 0 || m.amount == 0.0f) return {};
    const bool pitch = dest == (int) D::pitchA || dest == (int) D::pitchB;
    const float amount = pitch ? m.amount * std::abs (m.amount) * 24.0f : m.amount;     // como en el motor
    ModRange r;
    r.source = m.source;
    r.to = ui.modulatedPosition (id, dest, amount);
    r.from = m.swings ? ui.modulatedPosition (id, dest, -amount) : position;
    if (ui.synth.getMonitor().active) r.live = ui.livePosition (id, dest);
    return r;
}

int Ui::rowsUsing (int source) const
{
    int n = 0;
    for (int i = 1; i <= synth::numSlots; ++i)
        n += intValue (row (i, "src")) == source && intValue (row (i, "dst")) > 0 ? 1 : 0;
    return n;
}

void Ui::assign (int source, int dest)
{
    int freeRow = 0;
    for (int i = synth::numSlots; i >= 1; --i)
    {
        const int s = intValue (row (i, "src")), d = intValue (row (i, "dst"));
        if (s == source && d == dest) return;          // ya está conectada
        if (s == 0 || d == 0) freeRow = i;
    }
    if (freeRow == 0)
    {
        if (showMessage != nullptr) showMessage ("All 8 modulation rows are in use. Clear one in Matrix first.");
        return;
    }
    set (row (freeRow, "amt"), 0.3f);
    set (row (freeRow, "src"), (float) source);
    set (row (freeRow, "dst"), (float) dest);
}

juce::String Ui::format (const juce::String& id, float v)
{
    using S = juce::String;
    auto sign = [] (float x, int d, const char* unit) { return (x > 0.0f ? "+" : "") + S (x, d) + unit; };
    auto is = [&id] (std::initializer_list<const char*> list) { for (auto* s : list) if (id == s) return true; return false; };
    auto ends = [&id] (const char* s) { return id.endsWith (s); };

    if (is ({ "tune", "b_tune" }))     return sign (v, std::abs (v - std::round (v)) < 0.005f ? 0 : 2, " st");
    if (ends ("_fine"))                return sign (v, 0, " ct");
    if (ends ("_pan"))                 return std::abs (v) < 0.005f ? S ("Center") : (v < 0 ? "L " : "R ") + S (juce::roundToInt (std::abs (v) * 100.0f));
    if (id == "f_env" || ends ("_amt")) return sign (v * 100.0f, 0, " %");
    if (is ({ "attack", "decay", "release", "e2_attack", "e2_decay", "e2_release", "rv_decay", "glide" }))
        return v < 0.9995f ? S (juce::roundToInt (v * 1000.0f)) + " ms" : S (v, 2) + " s";
    if (is ({ "f_cutoff", "l1_rate", "l2_rate", "eq_midf", "ch_rate" }))
        return v >= 999.5f ? S (v / 1000.0f, 1) + " kHz" : v < 20.0f ? S (v, 2) + " Hz" : S (juce::roundToInt (v)) + " Hz";
    if (is ({ "gain", "eq_low", "eq_mid", "eq_high", "cp_thr", "cp_gain" })) return sign (v, 1, " dB");
    if (id == "cp_ratio")              return S (v, 1) + " : 1";
    if (is ({ "cp_att", "cp_rel", "dl_time", "rv_pre" })) return S (v, id == "cp_att" && v < 10.0f ? 1 : 0) + " ms";
    if (id == "bend")                  return S (juce::roundToInt (v)) + " st";
    if (is ({ "a_unison", "b_unison", "sub_octave", "pt_oct" })) return S (juce::roundToInt (v));
    return S (juce::roundToInt (v * 100.0f)) + " %";
}

void Ui::showMenu (juce::PopupMenu menu, juce::Component& near, std::function<void (int)> chosen) const
{
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (near).withParentComponent (canvas)
                            .withMinimumWidth (near.getWidth()).withStandardItemHeight (26),
                        [chosen = std::move (chosen)] (int result) { if (result > 0) chosen (result); });
}

juce::String Ui::tableName (int oscillator) const
{
    const auto id = oscillator == 0 ? "table" : "b_table";
    const int table = intValue (id);
    if (table != WavetableSynthProcessor::userTableIndex) return choices (id)[table];
    const auto user = synth.getUserTable (oscillator);
    return user != nullptr ? user->name : juce::String ("User");
}

void Ui::showTableMenu (juce::Component& near, int oscillator)
{
    const juce::String id = oscillator == 0 ? "table" : "b_table";
    const int now = intValue (id);
    const auto files = WavetableFiles::list();
    const auto user = synth.getUserTable (oscillator);
    juce::PopupMenu menu;
    for (int i = 0; i < WavetableBank::numTables; ++i)
        menu.addItem (i + 1, WavetableBank::tableName (i), true, i == now);
    if (! files.isEmpty()) menu.addSectionHeader ("Your wavetables");
    for (int i = 0; i < files.size(); ++i)
        menu.addItem (100 + i, files[i].getFileNameWithoutExtension(), true,
                      now == WavetableSynthProcessor::userTableIndex && user != nullptr && user->name == files[i].getFileNameWithoutExtension());

    showMenu (menu, near, [this, id, oscillator, files] (int result)
    {
        if (result < 100) { set (id, (float) (result - 1)); return; }
        const auto table = WavetableFiles::load (files[result - 100]);
        if (table == nullptr)
        {
            if (showMessage != nullptr) showMessage ("Could not open " + files[result - 100].getFileName());
            return;
        }
        synth.setUserTable (oscillator, table);
        set (id, (float) WavetableSynthProcessor::userTableIndex);
    });
}

//==============================================================================
ParamControl::ParamControl (Ui& u, const juce::String& i, const juce::String& name, juce::Colour c)
    : Live (u), id (i), parameter (u.param (i)), label (name), colour (c),
      bipolar (parameter.getNormalisableRange().start < 0.0f && parameter.getNormalisableRange().end > 0.0f && i != "gain")
{
    modDest = Ui::destFor (id);
    watch (id);
    if (modDest > 0)
    {
        watch ([this] { const auto m = ui.modulation (modDest); return (double) m.amount * 1000.0 + m.source; });
        watch ([this] { return isDropTarget() ? 1.0 : 0.0; });
        watch ([this] { return ui.modulation (modDest).source == 0 ? -1.0 : ! ui.synth.getMonitor().active ? -2.0 : (double) ui.livePosition (id, modDest); });
    }
}

void ParamControl::setProportion (float v) const
{
    v = juce::jlimit (0.0f, 1.0f, v);
    v = parameter.convertTo0to1 (parameter.convertFrom0to1 (v));     // a un valor permitido
    if (v != parameter.getValue()) parameter.setValueNotifyingHost (v);
}

void ParamControl::mouseDown (const juce::MouseEvent& e)
{
    parameter.beginChangeGesture();
    last = e.position;
    position = proportion();
    pressed (e);
}

void ParamControl::mouseDrag (const juce::MouseEvent& e)
{
    const float fine = e.mods.isShiftDown() ? 0.15f : 1.0f;
    position = juce::jlimit (0.0f, 1.0f, position + dragAmount (e, e.position - last) * fine);
    last = e.position;
    setProportion (position);
}

void ParamControl::mouseUp (const juce::MouseEvent&) { parameter.endChangeGesture(); }

void ParamControl::mouseDoubleClick (const juce::MouseEvent&) { setProportion (parameter.getDefaultValue()); }

void ParamControl::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    if (e.mods.isAnyMouseButtonDown()) return;
    const int steps = parameter.getNumSteps();
    const float delta = w.deltaY * (w.isReversed ? -1.0f : 1.0f);
    if (delta == 0.0f) return;
    // En los mandos de pocos valores, cada muesca de la rueda es un paso.
    const float move = steps <= 64 ? (delta > 0 ? 1.0f : -1.0f) / (float) (steps - 1) : delta * (e.mods.isShiftDown() ? 0.02f : 0.12f);
    parameter.beginChangeGesture();
    setProportion (proportion() + move);
    parameter.endChangeGesture();
}

//==============================================================================
Knob::Knob (Ui& u, const juce::String& i, const juce::String& name, juce::Colour c, int s)
    : ParamControl (u, i, name, c), size (s), width (juce::jmax (s, s > 50 ? 94 : s == 40 ? 66 : 60)) {}

void Knob::paint (juce::Graphics& g)
{
    drawKnob (g, { (float) (width - size) * 0.5f, 0.0f, (float) size, (float) size }, proportion(),
              bipolar ? parameter.convertTo0to1 (0.0f) : 0.0f, colour, modRange (ui, id, modDest, proportion()), isDropTarget(), source (ui.dragSource));
    drawKnobText (g, getLocalBounds().toFloat().withTrimmedTop ((float) size + 1.0f), label, Ui::format (id, ui.value (id)));
}

void drawKnobText (juce::Graphics& g, juce::Rectangle<float> area, const juce::String& label, const juce::String& value)
{
    text (g, label, area.removeFromTop (15.0f), 12.0f, mute, Justification::centred);
    text (g, value, area.removeFromTop (16.0f), 12.0f, ink, Justification::centred, Weight::semibold);
}

void drawKnob (juce::Graphics& g, juce::Rectangle<float> box, float n, float zero, juce::Colour colour,
               const ModRange& mod, bool highlighted, juce::Colour highlight)
{
    const float k = box.getWidth() / 48.0f;
    auto stroke = [k] (float w) { return juce::PathStrokeType (w * k, juce::PathStrokeType::curved, juce::PathStrokeType::rounded); };

    g.setColour (track);
    g.strokePath (arc (box, 19.0f, 0.0f, 1.0f), stroke (3.4f));
    g.setColour (colour);
    g.strokePath (arc (box, 19.0f, zero, n), stroke (3.4f));
    if (mod.source != 0)
    {
        g.setColour (source (mod.source));
        g.strokePath (arc (box, 22.5f, juce::jmin (mod.from, mod.to), juce::jmax (mod.from, mod.to)), stroke (2.4f));
        if (mod.live >= 0.0f)
        {
            const float at = juce::degreesToRadians (-135.0f + 270.0f * mod.live);
            g.setColour (ink);
            g.fillEllipse (juce::Rectangle<float> (6.5f * k, 6.5f * k).withCentre (box.getCentre().getPointOnCircumference (22.5f * k, at)));
        }
    }

    const auto cap = box.withSizeKeepingCentre (30.0f * k, 30.0f * k);
    g.setGradientFill ({ juce::Colour (0xff4a505c), 0.0f, cap.getY(), juce::Colour (0xff23262d), 0.0f, cap.getBottom(), false });
    g.fillEllipse (cap);
    g.setColour (highlighted ? highlight : stage);
    g.drawEllipse (cap, highlighted ? 3.0f : 1.0f);

    const float a = juce::degreesToRadians (-135.0f + 270.0f * n);
    juce::Path needle;
    needle.startNewSubPath (box.getCentre().getPointOnCircumference (6.0f * k, a));
    needle.lineTo (box.getCentre().getPointOnCircumference (13.5f * k, a));
    g.setColour (ink);
    g.strokePath (needle, stroke (2.6f));
}

//==============================================================================
Slider::Slider (Ui& u, const juce::String& i, const juce::String& name, juce::Colour c, Layout l)
    : ParamControl (u, i, name, c), layout (l) {}

juce::Rectangle<float> Slider::bar() const
{
    auto r = getLocalBounds().toFloat();
    if (layout == Layout::row)
    {
        r.reduce (12.0f, 0.0f);
        r.removeFromLeft ((float) juce::GlyphArrangement::getStringWidth (font (13.0f), label) + 10.0f);
        r.removeFromRight (66.0f);
    }
    else if (layout == Layout::stacked) r = r.reduced (14.0f, 0.0f).removeFromBottom (24.0f);
    return r.withSizeKeepingCentre (r.getWidth() - 12.0f, 6.0f);     // el tirador no se sale
}

void Slider::pressed (const juce::MouseEvent& e)
{
    // Un clic en la barra lleva el tirador ahí; sobre el tirador, no salta.
    const auto b = bar();
    if (! b.expanded (6.0f, 12.0f).contains (e.position)) return;
    const float at = (e.position.x - b.getX()) / b.getWidth();
    if (std::abs (at - proportion()) * b.getWidth() > 8.0f && e.getNumberOfClicks() == 1)
    {
        position = juce::jlimit (0.0f, 1.0f, at);
        setProportion (position);
    }
}

void Slider::paint (juce::Graphics& g)
{
    const auto b = bar();
    const auto whole = b.expanded (6.0f, 0.0f);
    const float n = proportion();
    auto x = [&b] (float p) { return b.getX() + b.getWidth() * p; };

    g.setColour (track);
    g.fillRoundedRectangle (whole, 3.0f);
    g.setColour (colour);
    if (bipolar) g.fillRect (juce::Rectangle<float>::leftTopRightBottom (x (juce::jmin (0.5f, n)), b.getY(), x (juce::jmax (0.5f, n)), b.getBottom()));
    else         g.fillRoundedRectangle (whole.withRight (x (n)), 3.0f);

    const auto mod = modRange (ui, id, modDest, n);
    if (mod.source != 0)
    {
        g.setColour (source (mod.source));
        g.fillRect (juce::Rectangle<float>::leftTopRightBottom (x (juce::jmin (mod.from, mod.to)), b.getY(), x (juce::jmax (mod.from, mod.to)), b.getBottom()));
    }

    const auto thumb = juce::Rectangle<float> (12.0f, 22.0f).withCentre ({ x (n), b.getCentreY() });
    g.setColour (isDropTarget() ? source (ui.dragSource) : panel);
    g.fillRoundedRectangle (thumb.expanded (3.0f), 3.0f);
    g.setColour (ink);
    g.fillRoundedRectangle (thumb, 2.0f);
    if (mod.live >= 0.0f)
    {
        const auto dot = juce::Rectangle<float> (9.0f, 9.0f).withCentre ({ x (mod.live), b.getCentreY() });
        g.setColour (stage);
        g.fillEllipse (dot.expanded (1.5f));
        g.setColour (source (mod.source));
        g.fillEllipse (dot);
    }

    const auto shown = Ui::format (id, ui.value (id));
    auto r = getLocalBounds().toFloat();
    if (layout == Layout::row)
    {
        r.reduce (12.0f, 0.0f);
        text (g, label, r, 13.0f, mute);
        text (g, shown, r, 13.0f, ink, Justification::centredRight, Weight::semibold);
    }
    else if (layout == Layout::stacked)
    {
        r = r.reduced (14.0f, 0.0f).removeFromTop (16.0f);
        text (g, label, r, 13.0f, mute);
        text (g, shown, r, 13.0f, ink, Justification::centredRight, Weight::semibold);
    }
}

//==============================================================================
Toggle::Toggle (Ui& u, const juce::String& i, const juce::String& t, juce::Colour c) : Live (u), id (i), text (t), colour (c) { watch (id); }

void Toggle::paint (juce::Graphics& g)
{
    const bool on = ui.isOn (id);
    auto r = getLocalBounds().toFloat();
    const auto pill = r.removeFromLeft (32.0f).withSizeKeepingCentre (30.0f, 18.0f);
    g.setColour (on ? colour : track);
    g.fillRoundedRectangle (pill, 9.0f);
    g.setColour (on ? panel : mute);
    g.fillEllipse (juce::Rectangle<float> (12.0f, 12.0f).withCentre ({ pill.getX() + (on ? 21.0f : 9.0f), pill.getCentreY() }));
    look::text (g, text, r.withTrimmedLeft (6.0f), 12.0f, ink);
}

void Toggle::mouseUp (const juce::MouseEvent& e)
{
    if (getLocalBounds().contains (e.getPosition())) ui.set (id, ui.isOn (id) ? 0.0f : 1.0f);
}

//==============================================================================
Chooser::Chooser (Ui& u, const juce::String& id)
    : Chooser (u, [&u, id] { return u.choices (id)[u.intValue (id)]; },
               [&u, id] (Chooser& self)
               {
                   juce::PopupMenu menu;
                   const auto names = u.choices (id);
                   for (int i = 0; i < names.size(); ++i) menu.addItem (i + 1, names[i], true, i == u.intValue (id));
                   u.showMenu (menu, self, [&u, id] (int r) { u.set (id, (float) (r - 1)); });
               }) {}

Chooser::Chooser (Ui& u, std::function<juce::String()> t, std::function<void (Chooser&)> o)
    : Live (u), text (std::move (t)), open (std::move (o))
{
    watch ([this] { return (double) text().hashCode(); });
}

void Chooser::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (field);
    g.fillRoundedRectangle (r, 4.0f);
    chevron (g, { r.getRight() - 14.0f, r.getCentreY() }, ink);
    look::text (g, text(), r.withTrimmedLeft (10.0f).withTrimmedRight (26.0f), strong ? 14.0f : 13.0f, ink,
                Justification::centredLeft, strong ? Weight::semibold : Weight::medium);
}

void Chooser::mouseDown (const juce::MouseEvent&) { open (*this); }

//==============================================================================
Button::Button (Ui& u, const juce::String& t, Style s, std::function<void()> c) : Live (u), text (t), style (s), click (std::move (c)) {}

Button& Button::on (std::function<bool()> f)
{
    isOn = std::move (f);
    watch ([this] { return isOn() ? 1.0 : 0.0; });
    return *this;
}

Button& Button::enabledWhen (std::function<bool()> f)
{
    usable = std::move (f);
    watch ([this] { return usable() ? 1.0 : 0.0; });
    return *this;
}

void Button::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    const bool active = isOn != nullptr && isOn(), enabled = usable == nullptr || usable();
    const bool hover = enabled && isMouseOver();
    const float alpha = enabled ? 1.0f : 0.45f;

    juce::Colour fill = field, front = ink;
    if (style == Style::tab || style == Style::segment) { fill = juce::Colours::transparentBlack; front = mute; }
    if (style == Style::accent) { fill = coral; front = background; }
    if (active) { fill = style == Style::slot ? coral : ink; front = background; }
    if (hover && ! active) { if (style == Style::tab || style == Style::segment) front = ink; else fill = fill.brighter (0.15f); }

    g.setColour (fill.withMultipliedAlpha (alpha));
    g.fillRoundedRectangle (r, style == Style::segment ? 3.0f : 4.0f);
    front = front.withMultipliedAlpha (alpha);

    if (style == Style::icon)     // "<", ">" o "x"
    {
        const auto c = r.getCentre();
        juce::Path p;
        if (text == "x")
        {
            p.startNewSubPath (c.x - 4.5f, c.y - 4.5f); p.lineTo (c.x + 4.5f, c.y + 4.5f);
            p.startNewSubPath (c.x + 4.5f, c.y - 4.5f); p.lineTo (c.x - 4.5f, c.y + 4.5f);
        }
        else
        {
            const float d = text == "<" ? 1.0f : -1.0f;
            p.startNewSubPath (c.x + 2.5f * d, c.y - 5.0f); p.lineTo (c.x - 2.5f * d, c.y); p.lineTo (c.x + 2.5f * d, c.y + 5.0f);
        }
        g.setColour (text == "x" ? mute : front);
        g.strokePath (p, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        return;
    }
    const float size = style == Style::tab ? 14.0f : style == Style::segment ? 12.0f : 13.0f;
    look::text (g, text, r, size, front, Justification::centred, style == Style::field ? Weight::medium : Weight::semibold);
}

void Button::mouseUp (const juce::MouseEvent& e)
{
    if (getLocalBounds().contains (e.getPosition()) && (usable == nullptr || usable())) click();
}

//==============================================================================
SourceChip::SourceChip (Ui& u, int s, std::function<void()> p, std::function<bool()> on)
    : Live (u), name (WavetableSynthProcessor::modSourceNames()[s]), source (s), pick (std::move (p)), isOn (std::move (on))
{
    watch ([this] { return ui.rowsUsing (source); });
    if (isOn != nullptr) watch ([this] { return isOn() ? 1.0 : 0.0; });
    setMouseCursor (juce::MouseCursor::DraggingHandCursor);
    setTooltip ("Drag onto a knob to modulate it");
}

int SourceChip::idealWidth() const
{
    const int used = ui.rowsUsing (source);
    const auto shown = name + (used > 0 ? "  " + juce::String (used) : juce::String());
    return juce::GlyphArrangement::getStringWidthInt (font (12.0f, Weight::semibold), shown) + 32;
}

void SourceChip::poll()
{
    Live::poll();
    if (const int w = idealWidth(); w != shownWidth)
    {
        shownWidth = w;
        if (auto* parent = getParentComponent()) parent->resized();     // la fila se recoloca
    }
}

void SourceChip::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    const bool active = isOn != nullptr && isOn();
    const auto c = look::source (source);
    g.setColour (active ? stage : field);
    g.fillRoundedRectangle (r, 4.0f);
    g.setColour (c);
    for (int y = -1; y <= 1; ++y)
        for (int x = 0; x < 2; ++x)
            g.fillEllipse (juce::Rectangle<float> (3.2f, 3.2f).withCentre ({ 10.0f + 5.0f * (float) x, r.getCentreY() + 4.0f * (float) y }));
    r = r.withTrimmedLeft (23.0f).withTrimmedRight (6.0f);
    text (g, name, r, 12.0f, active ? ink : mute, Justification::centredLeft, Weight::semibold);
    if (const int used = ui.rowsUsing (source); used > 0)
        text (g, juce::String (used), r, 12.0f, c, Justification::centredRight, Weight::semibold);
}

void SourceChip::mouseDrag (const juce::MouseEvent& e)
{
    if (! e.mouseWasDraggedSinceMouseDown() || ui.canvas == nullptr) return;
    ui.dragSource = source;
    ModTarget* found = nullptr;
    for (auto* c = ui.canvas->getComponentAt (e.getEventRelativeTo (ui.canvas).getPosition()); c != nullptr && found == nullptr; c = c->getParentComponent())
        if (auto* t = dynamic_cast<ModTarget*> (c); t != nullptr && t->modDest > 0) found = t;
    ui.dropTarget = found;
    ui.canvas->repaint();      // la etiqueta que sigue al ratón
}

void SourceChip::mouseUp (const juce::MouseEvent& e)
{
    if (ui.dragSource != 0)
    {
        if (ui.dropTarget != nullptr) ui.assign (source, ui.dropTarget->modDest);
        else if (ui.showMessage != nullptr)
            for (auto* c = ui.canvas->getComponentAt (e.getEventRelativeTo (ui.canvas).getPosition()); c != nullptr; c = c->getParentComponent())
                if (dynamic_cast<ParamControl*> (c) != nullptr) { ui.showMessage ("This knob can't be modulated yet. Matrix lists the ones that can."); break; }
        ui.dragSource = 0;
        ui.dropTarget = nullptr;
        ui.canvas->repaint();
    }
    else if (pick != nullptr && getLocalBounds().contains (e.getPosition())) pick();
}

//==============================================================================
void Page::poll()
{
    Live::poll();
    for (auto& r : rules) r();
    for (auto& i : items) if (i->isVisible()) i->poll();
}

Knob& Page::knob (int x, int y, int size, const juce::String& id, const juce::String& label, juce::Colour c)
{
    auto& k = add<Knob> ({}, id, label, c, size);
    k.place (x - getX(), y - getY());
    return k;
}

void Page::segments (juce::Rectangle<int> area, const juce::String& id, std::vector<int> widths)
{
    const auto names = ui.choices (id);
    for (int i = 0; i < names.size(); ++i)
        add<Button> (area.removeFromLeft (widths[(size_t) i]), names[i], Button::Style::segment,
                     [this, id, i] { ui.set (id, (float) i); }).on ([this, id, i] { return ui.intValue (id) == i; });
}

void Page::dimWhen (std::initializer_list<juce::Component*> list, std::function<bool()> dim, float alpha)
{
    rules.push_back ([targets = std::vector<juce::Component*> (list), dim = std::move (dim), alpha]
    {
        const float a = dim() ? alpha : 1.0f;
        for (auto* c : targets) if (std::abs (c->getAlpha() - a) > 0.01f) c->setAlpha (a);
    });
}

void Page::showWhen (juce::Component& c, std::function<bool()> visible)
{
    rules.push_back ([&c, visible = std::move (visible)] { c.setVisible (visible()); });
}

void Page::head (juce::Graphics& g, juce::Rectangle<int> r, const juce::String& title, float inset) const
{
    text (g, title, r.withHeight (32).toFloat().withTrimmedLeft (inset), 14.0f, ink, Justification::centredLeft, Weight::semibold);
}
