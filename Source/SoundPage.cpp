#include "Pages.h"

using namespace look;
using juce::Justification;
using juce::Rectangle;

namespace
{
    juce::PathStrokeType line (float w) { return { w, juce::PathStrokeType::curved, juce::PathStrokeType::rounded }; }

    // La wavetable en perspectiva: 22 formas de atrás hacia delante, y encima la posición actual.
    struct WaveView : Live
    {
        WaveView (Ui& u, int o) : Live (u), osc (o), table (o == 0 ? "table" : "b_table"), position (o == 0 ? "position" : "b_position")
        {
            watch ([this] { return (double) ui.livePosition (position, Ui::destFor (position)); });
            // El fondo solo cambia con la tabla: se guarda dibujado, y al sonar solo se redibuja la onda de delante.
            back.watch (table);
            back.watch ([this] { return (double) (juce::pointer_sized_int) ui.synth.getUserTable (osc).get(); });
            back.setBufferedToImage (true);
            back.setInterceptsMouseClicks (false, false);
            addAndMakeVisible (back);
        }
        void poll() override
        {
            back.poll();
            Live::poll();
        }
        void resized() override { back.setBounds (getLocalBounds()); }

        struct Back : Live
        {
            explicit Back (WaveView& v) : Live (v.ui), view (v) {}
            using Live::watch;
            void paint (juce::Graphics& g) override { view.draw (g, false); }
            WaveView& view;
        };
        void paintOverChildren (juce::Graphics& g) override { draw (g, true); }

        void draw (juce::Graphics& g, bool front)
        {
            constexpr int points = 160, rows = 22;
            const float w = (float) getWidth(), h = (float) getHeight();
            const auto colour = osc == 0 ? coral : blue;
            const auto user = ui.synth.getUserTable (osc);
            const int index = ui.intValue (table);
            const bool own = index == WavetableSynthProcessor::userTableIndex && user != nullptr;
            auto frame = [&] (int f)
            {
                return own ? user->wave.frame (0, f) : ui.synth.getBank().frame (index < WavetableBank::numTables ? index : 0, 0, f);
            };
            auto wave = [&] (float z, juce::Rectangle<float>& base)
            {
                base = { 20.0f + z * 78.0f, h - 44.0f - z * 98.0f, w - 118.0f, 0.0f };
                const float height = (27.0f - z * 7.0f) / 0.9f, at = z * (WavetableBank::numFrames - 1);
                const int f = juce::jlimit (0, WavetableBank::numFrames - 2, (int) at);
                const float mix = at - (float) f;
                const float* a = frame (f), * b = frame (f + 1);
                juce::Path p;
                for (int i = 0; i <= points; ++i)
                {
                    const auto k = (size_t) (i * WavetableBank::tableSize / points);
                    const juce::Point<float> q { base.getX() + base.getWidth() * (float) i / points, base.getY() - (a[k] + (b[k] - a[k]) * mix) * height };
                    if (i == 0) p.startNewSubPath (q); else p.lineTo (q);
                }
                return p;
            };
            auto closed = [] (juce::Path p, Rectangle<float> base, float bottom)
            {
                p.lineTo (base.getRight(), bottom);
                p.lineTo (base.getX(), bottom);
                p.closeSubPath();
                return p;
            };

            Rectangle<float> base;
            if (! front) g.fillAll (stage);
            for (int i = front ? 0 : rows; --i >= 0;)
            {
                const float z = (float) i / (float) (rows - 1);
                const auto p = wave (z, base);
                g.setColour (stage);
                g.fillPath (closed (p, base, h));
                g.setColour (colour.withAlpha (0.75f - 0.5f * z));
                g.strokePath (p, line (1.1f));
            }
            if (! front) return;
            const auto p = wave (ui.livePosition (position, Ui::destFor (position)), base);
            const auto bounds = p.getBounds();
            g.setGradientFill ({ colour.withAlpha (0.75f), 0.0f, bounds.getY(), colour.withAlpha (0.15f), 0.0f, bounds.getBottom() + 1.0f, false });
            g.fillPath (closed (p, base, base.getY()));
            g.setColour (colour);
            g.strokePath (p, line (2.6f));
        }

        int osc;
        juce::String table, position;
        Back back { *this };
    };

    // Respuesta real del filtro. Se arrastra: a los lados mueve el corte, y arriba o abajo la resonancia.
    struct FilterView : Live
    {
        explicit FilterView (Ui& u) : Live (u)
        {
            for (auto* id : { "f_type", "f_cutoff", "f_reso" }) watch (id);
            watch ([this] { return (double) now().first; });
            watch ([this] { return (double) now().second; });
            setMouseCursor (juce::MouseCursor::PointingHandCursor);
        }

        // Corte y resonancia que suenan ahora, con Env 2, seguimiento de teclado y modulación.
        std::pair<float, float> now() const
        {
            if (const auto m = ui.synth.getMonitor(); m.active && m.cutoffHz > 0.0f && ui.isOn ("f_on")) return { m.cutoffHz, m.resonance };
            return { ui.value ("f_cutoff"), ui.value ("f_reso") };
        }

        float decibels (float hz, float cutoff, float reso) const
        {
            using Complex = std::complex<float>;
            const int type = ui.intValue ("f_type");
            const float w = hz / cutoff;
            const bool steep = type == 1 || type == 3;
            const float k = (steep ? 0.7654f : 1.4142f) * (1.0f - reso) + 0.1f * reso;
            auto stageOf = [w] (float q) { return Complex (1.0f - w * w, w * q); };
            Complex y = 1.0f / stageOf (k);
            if (type == 2 || type == 3) y *= -w * w;
            if (type == 4) y *= Complex (0.0f, w * k);
            if (type == 5) y *= 1.0f - w * w;
            if (steep) y *= (type == 3 ? -w * w : 1.0f) / stageOf (1.8478f);
            return 20.0f * std::log10 (std::abs (y) + 1.0e-5f);
        }

        void paint (juce::Graphics& g) override
        {
            const float w = (float) getWidth(), h = (float) getHeight();
            g.fillAll (stage);
            for (auto [x, name] : { std::pair { 0.233f, "100" }, { 0.5663f, "1k" }, { 0.8997f, "10k" } })
            {
                g.setColour (field);
                g.fillRect (x * w, 0.0f, 1.0f, h);
                text (g, name, { x * w + 4.0f, h - 20.0f, 40.0f, 16.0f }, 11.0f, mute);
            }
            const auto [cutoff, reso] = now();
            juce::Path p;
            const int points = 260;
            for (int i = 0; i <= points; ++i)
            {
                const float x = (float) i / points;
                const float y = juce::jlimit (4.0f, h + 6.0f, h * 0.36f - decibels (20.0f * std::pow (1000.0f, x), cutoff, reso) * h / 62.0f);
                if (i == 0) p.startNewSubPath (x * w, y); else p.lineTo (x * w, y);
            }
            auto fill = p;
            fill.lineTo (w, h + 6.0f); fill.lineTo (0.0f, h + 6.0f); fill.closeSubPath();
            g.setGradientFill ({ ink.withAlpha (0.32f), 0.0f, h * 0.2f, ink.withAlpha (0.03f), 0.0f, h, false });
            g.fillPath (fill);
            g.setColour (ink);
            g.strokePath (p, line (2.6f));

            const auto dot = Rectangle<float> (12.0f, 12.0f).withCentre ({ ui.param ("f_cutoff").getValue() * w, h * 0.36f });
            g.setColour (stage);
            g.fillEllipse (dot);
            g.setColour (yellow);
            g.drawEllipse (dot, 2.6f);
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            for (auto* id : { "f_cutoff", "f_reso" }) ui.param (id).beginChangeGesture();
            resoAtStart = ui.value ("f_reso");
            move (e);
        }
        void mouseDrag (const juce::MouseEvent& e) override { move (e); }
        void mouseUp (const juce::MouseEvent&) override { for (auto* id : { "f_cutoff", "f_reso" }) ui.param (id).endChangeGesture(); }
        void move (const juce::MouseEvent& e)
        {
            ui.param ("f_cutoff").setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, e.position.x / (float) getWidth()));
            ui.param ("f_reso").setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, resoAtStart - (float) e.getDistanceFromDragStartY() / 130.0f));
        }
        float resoAtStart = 0.0f;
    };

    // Envolvente con puntos que se arrastran.
    struct EnvelopeView : Live
    {
        EnvelopeView (Ui& u, juce::String prefix, juce::Colour c) : Live (u), pre (std::move (prefix)), colour (c)
        {
            for (auto* n : names) watch (pre + n);
        }

        struct Shape { juce::Point<float> start, attack, decay, sustain, end; };
        Shape shape() const
        {
            const float w = (float) getWidth() - 16.0f, u = w * 0.27f, bottom = (float) getHeight() - 6.0f, top = 8.0f;
            auto n = [this] (const char* id) { return ui.param (pre + id).getValue(); };
            const float x1 = 8.0f + n ("attack") * u, x2 = x1 + n ("decay") * u, x3 = x2 + w * 0.18f, x4 = x3 + n ("release") * u;
            const float y = bottom - (bottom - top) * n ("sustain");
            return { { 8.0f, bottom }, { x1, top }, { x2, y }, { x3, y }, { x4, bottom } };
        }

        void paint (juce::Graphics& g) override
        {
            g.fillAll (stage);
            const auto s = shape();
            juce::Path p;
            p.startNewSubPath (s.start);
            p.quadraticTo (s.start.x + (s.attack.x - s.start.x) * 0.35f, s.attack.y + 4.0f, s.attack.x, s.attack.y);
            p.quadraticTo (s.attack.x + (s.decay.x - s.attack.x) * 0.3f, s.decay.y, s.decay.x, s.decay.y);
            p.lineTo (s.sustain);
            p.quadraticTo (s.sustain.x + (s.end.x - s.sustain.x) * 0.3f, s.end.y, s.end.x, s.end.y);
            auto fill = p;
            fill.closeSubPath();
            g.setColour (colour.withAlpha (0.2f));
            g.fillPath (fill);
            g.setColour (colour);
            g.strokePath (p, line (2.4f));
            for (auto q : { s.attack, s.decay, s.sustain, s.end })
            {
                const auto dot = Rectangle<float> (9.0f, 9.0f).withCentre (q);
                g.setColour (stage);
                g.fillEllipse (dot);
                g.setColour (colour);
                g.drawEllipse (dot, 2.2f);
            }
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            const auto s = shape();
            const juce::Point<float> points[] { s.attack, s.decay, s.sustain, s.end };
            grabbed = 0;
            for (int i = 1; i < 4; ++i)
                if (points[i].getDistanceFrom (e.position) <= points[grabbed].getDistanceFrom (e.position)) grabbed = i;
            for (auto* n : names) { auto& p = ui.param (pre + n); p.beginChangeGesture(); start[(size_t) (&n - &*std::begin (names))] = p.getValue(); }
        }
        void mouseDrag (const juce::MouseEvent& e) override
        {
            const float u = ((float) getWidth() - 16.0f) * 0.27f, h = (float) getHeight() - 14.0f;
            const float dx = (float) e.getDistanceFromDragStartX() / u, dy = -(float) e.getDistanceFromDragStartY() / h;
            auto move = [this] (int i, float by) { ui.param (pre + names[(size_t) i]).setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, start[(size_t) i] + by)); };
            if (grabbed == 0) move (0, dx);
            if (grabbed == 1) { move (1, dx); move (2, dy); }
            if (grabbed == 2) move (2, dy);
            if (grabbed == 3) move (3, dx);
        }
        void mouseUp (const juce::MouseEvent&) override { for (auto* n : names) ui.param (pre + n).endChangeGesture(); }

        static constexpr std::array<const char*, 4> names { "attack", "decay", "sustain", "release" };
        juce::String pre;
        juce::Colour colour;
        std::array<float, 4> start {};
        int grabbed = 0;
    };

    struct LfoView : Live
    {
        LfoView (Ui& u, int n) : Live (u), number (n), pre ("l" + juce::String (n) + "_"), colour (look::source (2 + n))
        {
            for (auto* id : { "shape", "rate", "sync", "div" }) watch (pre + id);
            watch ([this] { return ui.rowsUsing (2 + number); });
            watch ([this] { return playing ? (double) phase + turn : -1.0; });
        }

        // Tramo que se ve: un compás si va al tempo, dos segundos si va en Hz; siempre entre 1 y 16 ciclos.
        struct Span { float cycles; juce::String name; };
        Span span() const
        {
            if (ui.isOn (pre + "sync"))
            {
                const float beats = WavetableSynthProcessor::divisionLength (ui.intValue (pre + "div"));
                const float cycles = juce::jlimit (1.0f, 16.0f, 4.0f / beats), bars = cycles * beats / 4.0f;
                return { cycles, bars > 1.5f ? juce::String (juce::roundToInt (bars)) + " bars" : bars > 0.9f ? juce::String ("1 bar") : juce::String ("1/2 bar") };
            }
            const float hz = ui.value (pre + "rate"), cycles = juce::jlimit (1.0f, 16.0f, hz * 2.0f);
            return { cycles, juce::String (cycles / hz, 1) + " s" };
        }

        void poll() override
        {
            const auto m = ui.synth.getMonitor();
            const float now = m.lfoPhase[(size_t) (number - 1)];
            level = m.lfoValue[(size_t) (number - 1)];
            if (! m.active) turn = 0;
            else if (now < phase && ++turn >= juce::roundToInt (std::ceil (span().cycles))) turn = 0;
            playing = m.active;
            phase = now;
            Live::poll();
        }

        void paint (juce::Graphics& g) override
        {
            const float w = (float) getWidth(), h = (float) getHeight(), mid = h * 0.5f;
            const auto view = span();
            const bool connected = ui.rowsUsing (2 + number) > 0;
            g.fillAll (stage);
            g.setColour (field);
            g.fillRect (0.0f, mid, w, 1.0f);
            for (float x : { 0.25f, 0.5f, 0.75f }) g.fillRect (8.0f + (w - 16.0f) * x, 0.0f, 1.0f, h);
            const int shape = ui.intValue (pre + "shape");
            juce::Path p;
            const int points = 960;
            for (int i = 0; i <= points; ++i)
            {
                const float t = juce::jmin ((float) i / (float) points * view.cycles, view.cycles - 1.0e-4f), ph = t - std::floor (t);
                static constexpr float steps[] { 0.2f, -0.7f, 0.9f, -0.2f, 0.55f, -0.95f, 0.35f, -0.4f };
                const float v = shape == 0 ? std::sin (juce::MathConstants<float>::twoPi * ph)
                              : shape == 1 ? (ph < 0.25f ? 4 * ph : ph < 0.75f ? 2 - 4 * ph : 4 * ph - 4)
                              : shape == 2 ? 2 * ph - 1 : shape == 3 ? 1 - 2 * ph : shape == 4 ? (ph < 0.5f ? 1.0f : -1.0f)
                              : steps[(size_t) t % std::size (steps)];
                const juce::Point<float> q { 8.0f + (w - 16.0f) * (float) i / (float) points, mid - v * (mid - 9.0f) };
                if (i == 0) p.startNewSubPath (q); else p.lineTo (q);
            }
            g.setColour (colour.withAlpha (connected ? 1.0f : 0.45f));
            g.strokePath (p, line (view.cycles > 9.0f ? 1.8f : 2.6f));
            const float labelWidth = juce::GlyphArrangement::getStringWidth (font (11.0f), view.name) + 10.0f;
            const Rectangle<float> label { w - labelWidth - 3.0f, h - 19.0f, labelWidth, 16.0f };
            g.setColour (stage.withAlpha (0.85f));
            g.fillRoundedRectangle (label, 3.0f);
            text (g, view.name, label, 11.0f, mute, Justification::centred);

            if (! connected)
            {
                const auto box = Rectangle<float> (290.0f, 26.0f).withCentre ({ w * 0.5f, mid });
                g.setColour (panel);
                g.fillRoundedRectangle (box, 4.0f);
                text (g, "Not connected. Drag LFO " + juce::String (number) + " onto a knob", box, 12.0f, ink, Justification::centred);
            }
            else if (playing)
            {
                const float x = 8.0f + (w - 16.0f) * juce::jmin (1.0f, ((float) turn + phase) / view.cycles);
                g.setColour (ink.withAlpha (0.35f));
                g.fillRect (x - 0.5f, 0.0f, 1.0f, h);
                g.setColour (ink);
                g.fillEllipse (Rectangle<float> (10.0f, 10.0f).withCentre ({ x, mid - level * (mid - 9.0f) }));
            }
        }
        int number, turn = 0;
        juce::String pre;
        juce::Colour colour;
        float phase = 0.0f, level = 0.0f;
        bool playing = false;
    };

    // El patrón actual, en pequeño.
    struct PatternStrip : Live
    {
        explicit PatternStrip (Ui& u) : Live (u) { watch ([this] { return patternVersion (ui); }); }
        void paint (juce::Graphics& g) override
        {
            const ShownSteps s (ui);
            const float h = (float) getHeight(), w = (float) getWidth() / (float) s.pattern.steps;
            const int now = ui.synth.getPlayingStep();
            g.fillAll (stage);
            for (int i = 0; i < s.pattern.steps; ++i)
            {
                const float x = (float) i * w;
                if (i == now || i % 4 == 0)
                {
                    g.setColour (i == now ? field : beat);
                    g.fillRect (x, 0.0f, w - 1.0f, h);
                }
                g.setColour ((i == now ? ink : coral).withAlpha (0.35f + 0.65f * s.pattern.step[(size_t) i].velocity));
                const auto& n = s.notes[(size_t) i];
                for (int k = 0; k < n.count; ++k)
                    g.fillRoundedRectangle (x + 1.5f, h * 0.5f - (float) n.pitch[(size_t) k] * 1.6f - 3.5f, juce::jmax (3.0f, s.width (i) * w - 3.0f), 7.0f, 2.0f);
            }
        }
        void mouseUp (const juce::MouseEvent&) override { ui.editPattern(); }
    };

    //==========================================================================
    struct SoundPage : Page
    {
        explicit SoundPage (Ui& u) : Page (u)
        {
            setBounds (pages::area);
            add<Chooser> ({ 22, 90, 108, 28 }, "sub_shape");
            knob (24, 132, 44, "sub_level", "Sub", ink);
            knob (84, 132, 44, "sub_octave", "Octave", ink);
            knob (24, 278, 44, "noise_level", "Noise", ink);
            knob (84, 278, 44, "noise_color", "Color", ink);
            oscillator (0, 146, "a_", "table", "position", "tune");
            oscillator (1, 559, "b_", "b_table", "b_position", "b_tune");

            add<Chooser> ({ 1023, 57, 195, 28 }, "f_type");
            add<Toggle> ({ 1226, 57, 32, 28 }, "f_on", "", ink);
            auto& view = add<FilterView> ({ 972, 88, 296, 172 });
            auto& cutoff = add<Slider> ({ 972, 260, 296, 34 }, "f_cutoff", "Cutoff", ink, Slider::Layout::row);
            auto off = [this] { return ! ui.isOn ("f_on"); };
            dimWhen ({ &view, &cutoff, &knob (994, 294, 40, "f_reso", "Resonance", ink), &knob (1065, 294, 40, "f_drive", "Drive", ink),
                       &knob (1136, 294, 40, "f_env", "Env 2", ink), &knob (1207, 294, 40, "f_key", "Key track", ink) }, off);

            for (int e = 0; e < 2; ++e)
            {
                auto shown = [this, e] { return envelope == e; };
                envelopeChips[(size_t) e] = &add<SourceChip> ({ 18 + 72 * e, 382, 68, 26 }, 1 + e, [this, e] { envelope = e; }, shown);
                const juce::String pre = e == 0 ? "" : "e2_";
                const auto c = e == 0 ? ink : yellow;
                showWhen (add<EnvelopeView> ({ 12, 412, 415, 98 }, pre, c), shown);
                showWhen (knob (59, 514, 40, pre + "attack", "Attack", c), shown);
                showWhen (knob (153, 514, 40, pre + "decay", "Decay", c), shown);
                showWhen (knob (246, 514, 40, pre + "sustain", "Sustain", c), shown);
                showWhen (knob (340, 514, 40, pre + "release", "Release", c), shown);
            }
            for (int l = 0; l < 2; ++l)
            {
                auto shown = [this, l] { return lfo == l; };
                const auto id = "l" + juce::String (l + 1) + "_";
                const auto c = look::source (3 + l);
                lfoChips[(size_t) l] = &add<SourceChip> ({ 439 + 81 * l, 382, 76, 26 }, 3 + l, [this, l] { lfo = l; }, shown);
                showWhen (add<Chooser> ({ 718, 381, 124, 28 }, id + "shape"), shown);
                showWhen (add<LfoView> ({ 433, 412, 415, 98 }, l + 1), shown);
                showWhen (add<Chooser> ({ 453, 545, 96, 28 }, id + "div"), [this, shown, id] { return shown() && ui.isOn (id + "sync"); });
                showWhen (knob (481, 514, 40, id + "rate", "Rate", c), [this, shown, id] { return shown() && ! ui.isOn (id + "sync"); });
                showWhen (add<Toggle> ({ 567, 536, 104, 28 }, id + "sync", "Tempo sync", c), shown);
                showWhen (add<Toggle> ({ 689, 536, 130, 28 }, id + "trig", "Restart on note", c), shown);
            }

            for (int i = 0; i < 4; ++i)
                knob (866 + (i * 178 + 1) / 3, 412, 44, "mc" + juce::String (i + 1), "Macro " + juce::String (i + 1), pink);
            for (int s : { 10, 11, 12, 13, 5, 6, 7, 8, 9 })
            {
                otherChips.push_back (&add<SourceChip> ({}, s));
                if (s >= 10) otherChips.back()->name = "M" + juce::String (s - 9);
            }

            segments ({ 1116, 416, 142, 26 }, "mode", { 47, 47, 48 });
            knob (1132, 466, 44, "glide", "Glide", ink);
            knob (1199, 466, 44, "bend", "Bend", ink);

            add<Toggle> ({ 79, 607, 32, 28 }, "pt_on", "", coral);
            segments ({ 230, 610, 100, 22 }, "pt_mode", { 40, 60 });
            for (int i = 0; i < pattern::numSlots; ++i)
                add<Button> ({ 22 + (i * 277 + 3) / 7, 643, 33, 30 }, juce::String (i + 1), Button::Style::slot,
                             [this, i] { ui.set ("pt_slot", (float) (i + 1)); }).on ([this, i] { return currentSlot (ui) == i; });
            dimWhen ({ &add<PatternStrip> ({ 342, 594, 756, 92 }) }, [this] { return ! ui.isOn ("pt_on"); });
            add<Chooser> ({ 1108, 607, 150, 28 }, "pt_rate");
            add<Button> ({ 1108, 643, 150, 30 }, "Edit pattern", Button::Style::field, [this] { ui.editPattern(); });
            resized();
        }

        void oscillator (int o, int x, const juce::String& pre, const char* table, const char* position, const char* tune)
        {
            const auto c = o == 0 ? coral : blue;
            auto& name = add<Chooser> ({ x + 48, 57, 290, 28 }, [this, o] { return ui.tableName (o); }, [this, o] (Chooser& self) { ui.showTableMenu (self, o); });
            name.strong = true;
            add<Button> ({ x + 348, 57, 47, 28 }, "Edit", Button::Style::field, [this, o] { ui.editWavetable (o); });
            auto& view = add<WaveView> ({ x, 88, 407, 172 }, o);
            add<Slider> ({ x, 260, 407, 34 }, position, "Position", c, Slider::Layout::row);
            const char* const labels[] { "Tune", "Fine", "Unison", "Detune", "Width", "Pan", "Level" };
            const juce::String ids[] { tune, pre + "fine", pre + "unison", pre + "detune", pre + "width", pre + "pan", pre + "level" };
            for (int i = 0; i < 7; ++i) knob (x + 14 + (i * 339 + 3) / 6, 294, 40, ids[i], labels[i], c);
            const int dest = Ui::destFor (pre + "level");
            dimWhen ({ &view }, [this, pre, dest] { return ui.value (pre + "level") <= 0.0f && ui.modulation (dest).amount == 0.0f; }, 0.5f);
            juce::ignoreUnused (table);
        }

        void resized() override
        {
            // Las fuentes cambian de ancho al usarse: se colocan una tras otra.
            auto flow = [this] (const auto& chips, int left, int right, int y, int h, int step)
            {
                int x = left;
                for (auto* c : chips)
                {
                    if (c == nullptr) continue;
                    const int w = c->idealWidth();
                    if (x + w > right && x > left) { x = left; y += step; }
                    c->setBounds (x, y - getY(), w, h);
                    x += w + 4;
                }
            };
            flow (envelopeChips, 18, 260, 382, 26, 30);
            flow (lfoChips, 439, 700, 382, 26, 30);
            flow (otherChips, 862, 1096, 496, 20, 23);
        }

        void paint (juce::Graphics& g) override
        {
            g.addTransform (toPage());
            for (Rectangle<int> r : { Rectangle<int> { 12, 54, 128, 176 }, { 12, 236, 128, 136 }, { 146, 54, 407, 318 }, { 559, 54, 407, 318 },
                                      { 972, 54, 296, 318 }, { 12, 378, 415, 210 }, { 433, 378, 415, 210 }, { 854, 378, 246, 210 },
                                      { 1106, 378, 162, 210 }, { 12, 594, 1256, 92 } })
                panelBox (g, r.toFloat());
            head (g, { 12, 54, 128, 176 }, "Sub");
            head (g, { 12, 236, 128, 136 }, "Noise");
            head (g, { 972, 55, 60, 32 }, "Filter", 10.0f);
            head (g, { 854, 378, 246, 210 }, "Macros");
            head (g, { 1106, 378, 162, 210 }, "Voices");
            head (g, { 12, 605, 80, 32 }, "Pattern", 10.0f);
            for (int o = 0; o < 2; ++o)
            {
                const auto disc = Rectangle<float> (26.0f, 26.0f).withPosition (o == 0 ? 158.0f : 571.0f, 58.0f);
                g.setColour (o == 0 ? coral : blue);
                g.fillEllipse (disc);
                text (g, o == 0 ? "A" : "B", disc, 15.0f, stage, Justification::centred, Weight::semibold);
            }
            g.setColour (stage);
            g.fillRoundedRectangle (1114.0f, 414.0f, 146.0f, 30.0f, 4.0f);
            g.fillRoundedRectangle (228.0f, 608.0f, 104.0f, 26.0f, 4.0f);
            text (g, "Drag a name onto any knob", { 220.0f, 382.0f, 195.0f, 26.0f }, 12.0f, mute, Justification::centredRight);
            if (ui.isOn ("l" + juce::String (lfo + 1) + "_sync"))
                text (g, "Division", { 453.0f, 526.0f, 96.0f, 16.0f }, 12.0f, mute);
        }

        void poll() override
        {
            const int state = lfo * 2 + (ui.isOn ("l" + juce::String (lfo + 1) + "_sync") ? 1 : 0);
            if (state != shownLfo) { shownLfo = state; repaint(); }
            Page::poll();
        }

        int envelope = 0, lfo = 0, shownLfo = -1;
        std::array<SourceChip*, 2> envelopeChips {}, lfoChips {};
        std::vector<SourceChip*> otherChips;
        using Weight = look::Weight;
    };
}

std::unique_ptr<Page> pages::sound (Ui& ui) { return std::make_unique<SoundPage> (ui); }
