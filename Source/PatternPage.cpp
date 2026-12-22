#include "Pages.h"
#include <optional>

using namespace look;
using juce::Justification;
using juce::Rectangle;
using pattern::Pattern;

int currentSlot (const Ui& ui) { return juce::jlimit (0, pattern::numSlots - 1, ui.intValue ("pt_slot") - 1); }
Pattern currentPattern (const Ui& ui) { return ui.synth.getPatterns()[(size_t) currentSlot (ui)]; }
void setCurrentPattern (Ui& ui, const Pattern& p) { ui.synth.setPattern (currentSlot (ui), p); }

ShownSteps::ShownSteps (const Ui& ui) : pattern (currentPattern (ui)), arp (ui.intValue ("pt_mode") == 0), gate (ui.value ("pt_gate"))
{
    if (! arp)
    {
        for (size_t i = 0; i < notes.size(); ++i)
            if (pattern.step[i].on) { notes[i].count = 1; notes[i].pitch[0] = pattern.step[i].pitch; }
        return;
    }

    std::vector<int> keys;
    for (int n = 0; n < 128 && keys.size() < 8; ++n)
        if (ui.synth.keyboard.isNoteOnForChannels (0xffff, n)) keys.push_back (n);
    if (keys.empty()) keys = { 60, 64, 67 };       // sin teclas pulsadas, un acorde de ejemplo
    const int root = keys.front(), octaves = ui.intValue ("pt_oct"), total = (int) keys.size() * octaves;
    const auto direction = (pattern::Direction) ui.intValue ("pt_dir");
    juce::Random random (7);
    for (int i = 0; i < pattern::maxSteps; ++i)
    {
        pattern.step[(size_t) i] = { true, 0, 0.8f, 1.0f, false };
        auto& out = notes[(size_t) i];
        if (direction == pattern::Direction::chord)
        {
            for (int k : keys) out.pitch[(size_t) out.count++] = k - root + 12 * (i % octaves);
            continue;
        }
        int at = i % total;
        if (direction == pattern::Direction::down) at = total - 1 - at;
        if (direction == pattern::Direction::random) at = random.nextInt (total);
        if (direction == pattern::Direction::upDown)
        {
            at = i % juce::jmax (1, 2 * total - 2);
            if (at >= total) at = 2 * total - 2 - at;
        }
        out.count = 1;
        out.pitch[0] = keys[(size_t) at % keys.size()] - root + 12 * (at / (int) keys.size());
    }
}

double patternVersion (const Ui& ui)
{
    double h = ui.synth.getPlayingStep() + 2.0;
    auto mix = [&h] (double x) { h = std::fmod (h * 131.0 + x + 1.0, 1.0e12); };
    const auto p = currentPattern (ui);
    mix (p.steps);
    for (const auto& s : p.step) { mix (s.on); mix (s.pitch + 24); mix (s.velocity * 1000.0); mix (s.length * 1000.0); mix (s.tie); }
    for (auto* id : { "pt_mode", "pt_gate", "pt_oct", "pt_dir" }) mix (ui.value (id) * 1000.0);
    if (ui.intValue ("pt_mode") == 0)
        for (int n = 0; n < 128; ++n) if (ui.synth.keyboard.isNoteOnForChannels (0xffff, n)) mix (n);
    return h;
}

namespace
{
    std::optional<Pattern> clipboard;     // sobrevive al cambio de preset, y sirve entre copias del plugin

    // La rejilla: altura, encendido, velocidad, duración y ligadura de cada paso.
    struct StepEditor : Live
    {
        enum Lane { pitch, on, velocity, length, tie, none };

        explicit StepEditor (Ui& u) : Live (u) { watch ([this] { return patternVersion (ui); }); }

        // Zonas en coordenadas de la ventana, relativas a este componente (70, 116).
        static Rectangle<float> lane (Lane l)
        {
            switch (l)
            {
                case pitch:    return { 0, 0, 968, 318 };
                case on:       return { 0, 324, 968, 28 };
                case velocity: return { 0, 358, 968, 96 };
                case length:   return { 0, 460, 968, 62 };
                case tie:      return { 0, 528, 968, 24 };
                case none:     break;
            }
            return {};
        }

        void paint (juce::Graphics& g) override
        {
            const ShownSteps s (ui);
            const int n = s.pattern.steps, now = ui.synth.getPlayingStep();
            const float w = 968.0f / (float) n, faded = s.arp ? 0.35f : 1.0f;
            for (auto l : { pitch, velocity, length })
            {
                g.setColour (stage);
                g.fillRect (lane (l));
            }
            for (int i = 0; i < n; ++i)
            {
                const auto& step = s.pattern.step[(size_t) i];
                const float x = (float) i * w;
                const bool playing = i == now;
                if (playing || i % 4 == 0)
                    for (auto l : { pitch, velocity, length })
                    {
                        g.setColour (playing ? field : beat);
                        g.fillRect (lane (l).withX (x + 1.0f).withWidth (w - 2.0f));
                    }

                const auto front = playing ? ink : coral;
                const auto button = Rectangle<float> (x + 1.0f, 324.0f, w - 3.0f, 28.0f);
                g.setColour (step.on ? front : field);
                g.fillRoundedRectangle (button, 3.0f);
                text (g, juce::String (i + 1), button, n > 24 ? 11.0f : 12.0f, step.on ? stage : mute, Justification::centred, look::Weight::semibold);

                const float dim = faded * (step.on ? 1.0f : 0.25f);
                bar (g, lane (velocity), x, w, step.velocity, front.withMultipliedAlpha (dim));
                bar (g, lane (length), x, w, step.length, (playing ? ink : blue).withMultipliedAlpha (dim));
                g.setColour ((step.tie ? blue : field).withMultipliedAlpha (faded));
                g.fillRoundedRectangle (x + 1.0f, 528.0f, w - 3.0f, 24.0f, 3.0f);
            }

            g.setColour (track);
            g.fillRect (0.0f, 158.5f, 968.0f, 1.0f);
            for (float y : { yFor (12), yFor (-12) })
            {
                const float dashes[] { 2.0f, 6.0f };
                g.drawDashedLine ({ 0.0f, y, 968.0f, y }, dashes, 2);
            }
            g.saveState();
            g.reduceClipRegion (lane (pitch).toNearestInt());
            for (int i = 0; i < n; ++i)
            {
                const auto& note = s.notes[(size_t) i];
                g.setColour ((i == now ? ink : coral).withAlpha (0.35f + 0.65f * s.pattern.step[(size_t) i].velocity));
                const bool tied = s.pattern.step[(size_t) i].tie;
                for (int k = 0; k < note.count; ++k)
                    g.fillRoundedRectangle ((float) i * w + 2.0f, yFor (note.pitch[(size_t) k]) - 6.0f,
                                            juce::jmax (4.0f, s.width (i) * w - (tied ? 0.0f : 3.0f)), 12.0f, 3.0f);
            }
            g.restoreState();
        }

        static float yFor (int semitones) { return 159.0f - (float) semitones * 6.1f; }

        static void bar (juce::Graphics& g, Rectangle<float> area, float x, float w, float value, juce::Colour c)
        {
            const float h = value * (area.getHeight() - 8.0f);
            g.setColour (c);
            g.fillRoundedRectangle (x + 1.5f, area.getBottom() - h, w - 3.0f, h, 2.0f);
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            active = none;
            if (ui.intValue ("pt_mode") == 0) return;      // el arpegio no se dibuja: se elige
            for (auto l : { pitch, on, velocity, length, tie })
                if (lane (l).expanded (0.0f, 2.0f).contains (e.position)) active = l;
            const auto p = currentPattern (ui);
            const auto& s = p.step[(size_t) stepAt (e.position.x, p)];
            turnOn = active == tie ? ! s.tie : ! s.on;
            last = e.position;
            draw (e.position);
        }
        void mouseDrag (const juce::MouseEvent& e) override { draw (e.position); }

        static int stepAt (float x, const Pattern& p) { return juce::jlimit (0, p.steps - 1, (int) std::floor (x * (float) p.steps / 968.0f)); }

        // Rellena también los pasos que el ratón se haya saltado al moverse deprisa.
        void draw (juce::Point<float> to)
        {
            if (active == none) return;
            auto p = currentPattern (ui);
            const int from = stepAt (last.x, p), end = stepAt (to.x, p), direction = end >= from ? 1 : -1;
            const auto area = lane (active);
            for (int i = from;; i += direction)
            {
                const float t = from == end ? 1.0f : (float) (i - from) / (float) (end - from);
                const float y = last.y + (to.y - last.y) * t;
                auto& s = p.step[(size_t) i];
                const float level = juce::jlimit (0.05f, 1.0f, (area.getBottom() - y) / (area.getHeight() - 8.0f));
                if (active == pitch)    { s.pitch = juce::jlimit (-24, 24, juce::roundToInt ((159.0f - y) / 6.1f)); s.on = true; }
                if (active == on)       s.on = turnOn;
                if (active == tie)      s.tie = turnOn;
                if (active == velocity) s.velocity = level;
                if (active == length)   s.length = level;
                if (i == end) break;
            }
            last = to;
            setCurrentPattern (ui, p);
        }

        Lane active = none;
        bool turnOn = false;
        juce::Point<float> last;
    };

    // Número de pasos: va en cada patrón, no es un mando que FL Studio pueda automatizar.
    struct StepsKnob : Live
    {
        explicit StepsKnob (Ui& u) : Live (u) { watch ([this] { return currentPattern (ui).steps; }); }
        void paint (juce::Graphics& g) override
        {
            const int steps = currentPattern (ui).steps;
            drawKnob (g, { (float) (getWidth() - 50) * 0.5f, 0.0f, 50.0f, 50.0f }, (float) (steps - 1) / 31.0f, 0.0f, coral);
            drawKnobText (g, getLocalBounds().toFloat().withTrimmedTop (51.0f), "Steps", juce::String (steps));
        }
        void set (int steps) { auto p = currentPattern (ui); p.steps = juce::jlimit (1, pattern::maxSteps, steps); setCurrentPattern (ui, p); }
        void mouseDown (const juce::MouseEvent&) override { start = currentPattern (ui).steps; }
        void mouseDrag (const juce::MouseEvent& e) override { set (start - juce::roundToInt ((float) e.getDistanceFromDragStartY() * 31.0f / 170.0f)); }
        void mouseDoubleClick (const juce::MouseEvent&) override { set (16); }
        void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override
        {
            if (w.deltaY != 0.0f) set (currentPattern (ui).steps + ((w.deltaY > 0.0f) != w.isReversed ? 1 : -1));
        }
        int start = 16;
    };

    struct PatternPage : Page
    {
        explicit PatternPage (Ui& u) : Page (u)
        {
            setBounds (pages::area);
            add<Toggle> ({ 24, 63, 32, 28 }, "pt_on", "", coral);
            segments ({ 70, 63, 166, 28 }, "pt_mode", { 83, 83 });
            for (int i = 0; i < pattern::numSlots; ++i)
                add<Button> ({ 250 + 38 * i, 61, 34, 32 }, juce::String (i + 1), Button::Style::slot,
                             [this, i] { ui.set ("pt_slot", (float) (i + 1)); }).on ([this, i] { return currentSlot (ui) == i; });

            add<Chooser> ({ 796, 60, 170, 34 }, [] { return juce::String ("Factory patterns"); }, [this] (Chooser& self)
            {
                juce::PopupMenu menu;
                for (int i = 0; i < pattern::numSlots; ++i) menu.addItem (i + 1, pattern::factoryPatterns()[(size_t) i].name);
                ui.showMenu (menu, self, [this] (int r) { change (pattern::factoryPatterns()[(size_t) (r - 1)].pattern); });
            });
            using Style = Button::Style;
            add<Button> ({ 978, 60, 55, 34 }, "Copy", Style::field, [this] { clipboard = currentPattern (ui); });
            add<Button> ({ 1045, 60, 58, 34 }, "Paste", Style::field, [this] { change (*clipboard); }).enabledWhen ([] { return clipboard.has_value(); });
            add<Button> ({ 1114, 60, 55, 34 }, "Clear", Style::field, [this] { Pattern p; p.steps = currentPattern (ui).steps; change (p); });
            add<Button> ({ 1182, 60, 74, 34 }, "Random", Style::field, [this] { randomize(); });

            add<StepEditor> ({ 70, 116, 968, 552 });
            add<Chooser> ({ 1066, 162, 190, 34 }, "pt_rate");
            add<StepsKnob> ({ 1064, 214, 60, 84 });
            knob (1136, 214, 50, "pt_swing", "Swing", coral);
            knob (1203, 214, 50, "pt_gate", "Gate", coral);
            add<Toggle> ({ 1066, 311, 160, 28 }, "pt_hold", "Hold after release", coral);
            add<Toggle> ({ 1066, 343, 160, 28 }, "pt_trig", "Restart on note", coral);

            const auto names = ui.choices ("pt_dir");
            for (int i = 0; i < names.size(); ++i)
                add<Button> ({ i % 2 == 0 ? 1066 : 1163, 464 + 34 * (i / 2), 93, 30 }, names[i], Style::field,
                             [this, i] { ui.set ("pt_dir", (float) i); ui.set ("pt_mode", 0.0f); })
                    .on ([this, i] { return ui.intValue ("pt_mode") == 0 && ui.intValue ("pt_dir") == i; });
            knob (1138, 572, 46, "pt_oct", "Octaves", coral);
        }

        void change (const Pattern& p) { setCurrentPattern (ui, p); ui.set ("pt_mode", 1.0f); }

        void randomize()
        {
            static constexpr int scale[] { 0, 0, 0, 3, 7, 10, 12, -2, -5 };
            auto& r = juce::Random::getSystemRandom();
            auto p = currentPattern (ui);
            for (auto& s : p.step)
                s = { r.nextFloat() < 0.7f, scale[r.nextInt ((int) std::size (scale))], 0.4f + 0.6f * r.nextFloat(),
                      0.3f + 0.7f * r.nextFloat(), r.nextFloat() < 0.12f };
            change (p);
        }

        void paint (juce::Graphics& g) override
        {
            g.addTransform (toPage());
            for (Rectangle<int> r : { Rectangle<int> { 12, 54, 1256, 46 }, { 12, 106, 1036, 580 }, { 1054, 106, 214, 580 } }) panelBox (g, r.toFloat());
            g.setColour (stage);
            g.fillRoundedRectangle (68.0f, 61.0f, 170.0f, 32.0f, 4.0f);

            for (auto [s, name] : { std::pair { 24, "+24" }, { 12, "+12" }, { 0, "Note" }, { -12, "-12" }, { -24, "-24" } })
                text (g, name, { 22.0f, 116.0f + StepEditor::yFor (s) - 8.0f, 46.0f, 16.0f }, 12.0f, mute);
            for (auto [l, name] : { std::pair { StepEditor::on, "Step" }, { StepEditor::velocity, "Velocity" }, { StepEditor::length, "Length" }, { StepEditor::tie, "Tie" } })
                text (g, name, StepEditor::lane (l).withX (22.0f).withWidth (47.0f).translated (0.0f, 116.0f), 12.0f, mute);

            head (g, { 1054, 106, 214, 32 }, "Playback");
            text (g, "Rate", { 1066.0f, 140.0f, 100.0f, 18.0f }, 12.0f, mute);
            g.setColour (field);
            g.fillRect (1054.0f, 383.0f, 214.0f, 1.0f);
            head (g, { 1054, 384, 214, 32 }, "Arp");
            g.setColour (mute);
            g.setFont (font (12.0f));
            g.drawMultiLineText ("Plays the notes of your chord one by one.", 1066, 429, 190);
        }
    };
}

std::unique_ptr<Page> pages::patterns (Ui& ui) { return std::make_unique<PatternPage> (ui); }
