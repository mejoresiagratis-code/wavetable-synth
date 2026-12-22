#include "Pages.h"

using namespace look;
using juce::Justification;
using juce::Rectangle;

//==============================================================================
// Efectos
namespace
{
    // Dibujo de cada efecto con sus valores. Se dibuja en 200 x 300 y se ajusta al hueco.
    struct EffectView : Live
    {
        EffectView (Ui& u, juce::String prefix, std::initializer_list<const char*> ids) : Live (u), kind (std::move (prefix)) { for (auto* id : ids) watch (id); }

        void curve (juce::Graphics& g, int points, float from, float to, float alpha, const std::function<float (float)>& y) const
        {
            juce::Path p;
            for (int i = 0; i <= points; ++i)
            {
                const float t = (float) i / (float) points;
                const juce::Point<float> q { from + (to - from) * t, y (t) };
                if (i == 0) p.startNewSubPath (q); else p.lineTo (q);
            }
            stroke (g, p, alpha);
        }
        void stroke (juce::Graphics& g, juce::Path p, float alpha) const
        {
            p.applyTransform (juce::AffineTransform::scale (sx, sy));
            g.setColour (coral.withAlpha (alpha));
            g.strokePath (p, juce::PathStrokeType (2.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        void stick (juce::Graphics& g, float x, float y1, float y2, float w, float alpha) const
        {
            g.setColour (coral.withAlpha (alpha));
            g.fillRoundedRectangle (x * sx - w * 0.5f, juce::jmin (y1, y2) * sy - w * 0.5f, w, std::abs (y2 - y1) * sy + w, w * 0.5f);
        }

        void paint (juce::Graphics& g) override
        {
            g.fillAll (stage);
            sx = (float) getWidth() / 200.0f;
            sy = (float) getHeight() / 300.0f;
            constexpr float mid = 150.0f;
            auto v = [this] (const char* id) { return ui.value (id); };
            auto axis = [&] (float x, float y, float w, float h) { g.setColour (track); g.fillRect (x * sx, y * sy, juce::jmax (1.0f, w * sx), juce::jmax (1.0f, h * sy)); };
            auto sq = [] (float x) { return x * x; };

            if (kind == "ds")
            {
                axis (0, mid, 200, 0); axis (100, 0, 0, 300);
                const float drive = v ("ds_drive"), gain = 1.0f + drive * 12.0f, steps = 12.0f - drive * 9.0f;
                const int mode = ui.intValue ("ds_mode");
                curve (g, 240, 14, 186, 1.0f, [&] (float t)
                {
                    const float x = t * 2.0f - 1.0f;
                    const float y = mode == 0 ? std::tanh (x * gain) / std::tanh (gain) : mode == 1 ? juce::jlimit (-1.0f, 1.0f, x * gain)
                                  : mode == 2 ? std::sin (x * gain * 1.2f) : std::round (x * steps) / steps;
                    return mid - y * 105.0f;
                });
            }
            else if (kind == "eq")
            {
                axis (0, mid, 200, 0);
                const float mf = std::log (v ("eq_midf") / 20.0f) / std::log (1000.0f);
                curve (g, 160, 0, 200, 1.0f, [&] (float x)
                {
                    return mid - 6.0f * (v ("eq_low") / (1.0f + std::exp ((x - 0.3f) * 22.0f)) + v ("eq_mid") * std::exp (-sq ((x - mf) / 0.13f))
                                         + v ("eq_high") / (1.0f + std::exp ((0.74f - x) * 22.0f)));
                });
            }
            else if (kind == "cp")
            {
                const float t = 1.0f + v ("cp_thr") / 60.0f, x = 14.0f + 172.0f * t;
                g.setColour (track);
                const float dashes[] { 3.0f, 4.0f };
                g.drawDashedLine ({ x * sx, 0.0f, x * sx, (float) getHeight() }, dashes, 2);
                juce::Path p;
                p.startNewSubPath (14.0f, 236.0f);
                p.lineTo (x, 236.0f - 172.0f * t);
                p.lineTo (186.0f, 236.0f - 172.0f * (t + (1.0f - t) / v ("cp_ratio")));
                stroke (g, p, 1.0f);
            }
            else if (kind == "ch")
            {
                for (int i = 2; i >= 0; --i)
                    curve (g, 160, 0, 200, i == 0 ? 1.0f : i == 1 ? 0.6f : 0.35f, [&] (float x)
                    { return mid - std::sin (juce::MathConstants<float>::twoPi * (x * 2.2f + (float) i * 0.5f * v ("ch_depth"))) * (40.0f + (float) i * 26.0f); });
            }
            else if (kind == "dl")
            {
                axis (0, mid, 200, 0);
                const float gap = ui.isOn ("dl_sync") ? 26.0f : 12.0f + ui.param ("dl_time").getValue() * 36.0f;
                float level = 1.0f;
                for (int i = 0; i < 14 && 14.0f + (float) i * gap < 190.0f && level > 0.03f; ++i, level *= v ("dl_fb") * 0.9f + 0.08f)
                    stick (g, 14.0f + (float) i * gap, mid, mid - (ui.isOn ("dl_pp") && i % 2 == 1 ? -1.0f : 1.0f) * level * 118.0f, 7.0f, 0.35f + 0.65f * level);
            }
            else
            {
                const float decay = ui.param ("rv_decay").getValue() * 0.9f + 0.12f, start = 8.0f + ui.param ("rv_pre").getValue() * 30.0f;
                juce::Random random (3);
                for (float x = start; x < 192.0f; x += 4.0f)
                {
                    const float a = std::exp (-(x - start) / 184.0f / decay * 2.6f) * (0.45f + 0.55f * random.nextFloat()) * 118.0f;
                    if (a > 1.0f) stick (g, x, mid - a, mid + a, 2.6f, 0.4f + 0.6f * std::exp (-(x - start) / 150.0f));
                }
            }
        }
        juce::String kind;
        float sx = 1.0f, sy = 1.0f;
    };

    struct EffectsPage : Page
    {
        struct Item { const char* id; const char* label; int column, row; };   // columna 2 = centrado; fila 1 = entre las dos

        explicit EffectsPage (Ui& u) : Page (u)
        {
            setBounds (pages::area);
            strip (0, "Distortion", "ds", { "ds_mode", "ds_drive" }, { { "ds_drive", "Drive", 0, 1 }, { "ds_tone", "Tone", 1, 1 } }, "ds_mix", "Mix");
            strip (1, "EQ", "eq", { "eq_low", "eq_mid", "eq_high", "eq_midf" }, { { "eq_low", "Low", 0, 0 }, { "eq_mid", "Mid", 1, 0 }, { "eq_high", "High", 2, 2 } }, "eq_midf", "Mid freq");
            strip (2, "Compressor", "cp", { "cp_thr", "cp_ratio" }, { { "cp_thr", "Threshold", 0, 0 }, { "cp_ratio", "Ratio", 1, 0 }, { "cp_att", "Attack", 0, 2 }, { "cp_rel", "Release", 1, 2 } }, "cp_gain", "Makeup");
            strip (3, "Chorus", "ch", { "ch_depth" }, { { "ch_rate", "Rate", 0, 1 }, { "ch_depth", "Depth", 1, 1 } }, "ch_mix", "Mix");
            strip (4, "Delay", "dl", { "dl_sync", "dl_time", "dl_fb", "dl_pp" }, { { "dl_fb", "Feedback", 0, 1 }, { "dl_tone", "Tone", 1, 1 } }, "dl_mix", "Mix");
            strip (5, "Reverb", "rv", { "rv_decay", "rv_pre" }, { { "rv_size", "Size", 0, 0 }, { "rv_decay", "Decay", 1, 0 }, { "rv_damp", "Damping", 0, 2 }, { "rv_pre", "Pre-delay", 1, 2 } }, "rv_mix", "Mix");

            dim (0, add<Chooser> ({ left (0) + 27, 327, 150, 34 }, "ds_mode"));
            const int d = left (4);
            dim (4, add<Toggle> ({ d + 17, 315, 72, 28 }, "dl_sync", "Sync", coral));
            dim (4, add<Toggle> ({ d + 94, 315, 104, 28 }, "dl_pp", "Ping-pong", coral));
            auto& division = add<Chooser> ({ d + 27, 345, 150, 28 }, "dl_div");
            dim (4, division);
            showWhen (division, [this] { return ui.isOn ("dl_sync"); });
            auto& time = knob (d + 71, 372, 62, "dl_time", "Time", coral);
            dim (4, time);
            showWhen (time, [this] { return ! ui.isOn ("dl_sync"); });
        }

        static int left (int i) { return 12 + (i * 2104) / 10; }
        void dim (int i, juce::Component& c) { dimWhen ({ &c }, [this, id = ids[(size_t) i]] { return ! ui.isOn (id); }); }

        void strip (int i, const char* title, const juce::String& pre, std::initializer_list<const char*> drawn,
                    std::initializer_list<Item> knobs, const char* slider, const char* sliderName)
        {
            const int x = left (i);
            titles[(size_t) i] = title;
            ids[(size_t) i] = pre + "_on";
            add<Toggle> ({ x + 160, 63, 32, 28 }, pre + "_on", "", coral);
            dim (i, add<EffectView> ({ x, 100, 204, 214 }, pre, drawn));
            for (const auto& k : knobs)
                dim (i, knob (x + (k.column == 0 ? 24 : k.column == 1 ? 118 : 71), 408 + (k.row == 1 ? 50 : k.row == 2 ? 101 : 0), 62, k.id, k.label, coral));
            dim (i, add<Slider> ({ x, 634, 204, 44 }, slider, sliderName, coral, Slider::Layout::stacked));
        }

        void paint (juce::Graphics& g) override
        {
            g.addTransform (toPage());
            const char* const captions[] { "", "Three bands", "Output against input", "Three moving voices", "", "Decay over time" };
            for (int i = 0; i < 6; ++i)
            {
                const auto r = Rectangle<int> (left (i), 54, 204, 632).toFloat();
                panelBox (g, r);
                text (g, titles[(size_t) i], r.withHeight (46.0f).withTrimmedLeft (12.0f), 16.0f, ink, Justification::centredLeft, look::Weight::semibold);
                text (g, captions[i], { r.getX(), 334.0f, 204.0f, 20.0f }, 13.0f, mute.withAlpha (ui.isOn (ids[(size_t) i]) ? 1.0f : 0.6f), Justification::centred);
            }
        }
        void poll() override
        {
            int state = 0;
            for (const auto& id : ids) state = state * 2 + (ui.isOn (id) ? 1 : 0);
            if (state != shown) { shown = state; repaint(); }
            Page::poll();
        }
        std::array<juce::String, 6> titles, ids;
        int shown = -1;
    };
}
std::unique_ptr<Page> pages::effects (Ui& ui) { return std::make_unique<EffectsPage> (ui); }

//==============================================================================
// Matriz de modulación
namespace
{
    struct MatrixPage : Page
    {
        explicit MatrixPage (Ui& u) : Page (u)
        {
            setBounds (pages::area);
            for (int s = 1; s < (int) synth::ModSource::count; ++s) chips.push_back (&add<SourceChip> ({}, s));
            for (int i = 0; i < synth::numSlots; ++i)
            {
                const int y = 160 + 67 * i;
                const auto id = "m" + juce::String (i + 1) + "_";
                auto& from = add<Chooser> ({ 68, y, 210, 36 }, id + "src");
                auto& amount = add<Slider> ({ 296, y, 592, 36 }, id + "amt", "", mute, Slider::Layout::bare);
                auto& to = add<Chooser> ({ 988, y, 210, 36 }, id + "dst");
                add<Button> ({ 1216, y, 34, 36 }, "x", Button::Style::icon, [this, id]
                {
                    for (auto* what : { "src", "dst", "amt" }) ui.set (id + what, 0.0f);
                }).setTooltip ("Clear this row");
                sliders[(size_t) i] = &amount;
                dimWhen ({ &from, &amount, &to }, [this, i] { return ! used (i); });
            }
            resized();
        }

        bool used (int i) const
        {
            const auto id = "m" + juce::String (i + 1) + "_";
            return ui.intValue (id + "src") > 0 && ui.intValue (id + "dst") > 0;
        }
        juce::Colour rowColour (int i) const { return used (i) ? look::source (ui.intValue ("m" + juce::String (i + 1) + "_src")) : mute; }

        void resized() override
        {
            int x = 22;
            for (auto* c : chips)
            {
                c->setBounds (x, 62 - getY(), c->idealWidth(), 30);
                x += c->getWidth() + 5;
            }
        }

        void paint (juce::Graphics& g) override
        {
            g.addTransform (toPage());
            panelBox (g, { 12.0f, 54.0f, 1256.0f, 46.0f });
            panelBox (g, { 12.0f, 106.0f, 1256.0f, 580.0f });
            text (g, "Source", { 68.0f, 112.0f, 200.0f, 26.0f }, 13.0f, mute);
            text (g, "Amount", { 296.0f, 112.0f, 200.0f, 26.0f }, 13.0f, mute);
            text (g, "Destination", { 988.0f, 112.0f, 200.0f, 26.0f }, 13.0f, mute);
            for (int i = 0; i < synth::numSlots; ++i)
            {
                const float y = 144.0f + 67.0f * (float) i;
                g.setColour (field);
                g.fillRect (30.0f, y, 1220.0f, 1.0f);
                text (g, juce::String (i + 1), { 30.0f, y + 16.0f, 30.0f, 36.0f }, 16.0f, rowColour (i), Justification::centredLeft, look::Weight::semibold);
                text (g, Ui::format ("m1_amt", ui.value ("m" + juce::String (i + 1) + "_amt")), { 896.0f, y + 16.0f, 73.0f, 36.0f }, 14.0f, ink,
                      Justification::centredRight, look::Weight::semibold);
            }
        }

        void poll() override
        {
            double state = 0;
            for (int i = 0; i < synth::numSlots; ++i)
            {
                const auto id = "m" + juce::String (i + 1) + "_";
                state = std::fmod (state * 137.0 + ui.value (id + "src") * 40.0 + ui.value (id + "dst") + ui.value (id + "amt") * 1000.0, 1.0e12);
                sliders[(size_t) i]->setColour (rowColour (i));
            }
            if (state != shown) { shown = state; repaint(); }
            Page::poll();
        }
        std::vector<SourceChip*> chips;
        std::array<Slider*, synth::numSlots> sliders {};
        double shown = -1.0;
    };
}
std::unique_ptr<Page> pages::matrix (Ui& ui) { return std::make_unique<MatrixPage> (ui); }

//==============================================================================
// Teclado y ruedas
namespace
{
    struct Keys : Live
    {
        static constexpr int first = 36, whites = 36;      // C3 a C8, como los nombra FL Studio
        explicit Keys (Ui& u) : Live (u)
        {
            watch ([this]
            {
                double h = 0;
                for (int n = first; n <= first + 60; ++n) h = std::fmod (h * 2.0 + (down (n) ? 1.0 : 0.0), 1.0e14 + 7.0);
                return h;
            });
        }
        bool down (int n) const { return ui.synth.keyboard.isNoteOnForChannels (0xffff, n); }
        static int whiteNote (int i) { static constexpr int scale[] { 0, 2, 4, 5, 7, 9, 11 }; return first + 12 * (i / 7) + scale[i % 7]; }
        static bool blackAfter (int i) { return i % 7 != 2 && i % 7 != 6 && i < whites - 1; }
        float step() const { return (float) getWidth() / (float) whites; }
        Rectangle<float> black (int i) const { return { (float) (i + 1) * step() - 9.5f, 0.0f, 19.0f, (float) getHeight() * 0.59f }; }

        void paint (juce::Graphics& g) override
        {
            const float h = (float) getHeight();
            for (int i = 0; i < whites; ++i)
            {
                const auto r = Rectangle<float> ((float) i * step() + 0.5f, 0.0f, step() - 1.0f, h);
                g.setColour (down (whiteNote (i)) ? coral : juce::Colour (0xffd9dbdf));
                g.fillRoundedRectangle (r, 3.0f);
                if (i % 7 == 0) text (g, "C" + juce::String (3 + i / 7), r.withTop (h - 20.0f), 11.0f, juce::Colour (0xff4a505c), Justification::centred);
            }
            for (int i = 0; i < whites; ++i)
                if (blackAfter (i))
                {
                    g.setColour (down (whiteNote (i) + 1) ? coral : juce::Colour (0xff15171b));
                    g.fillRoundedRectangle (black (i).withTop (-3.0f), 3.0f);
                }
        }

        int noteAt (juce::Point<float> p) const
        {
            if (! getLocalBounds().toFloat().contains (p)) return -1;
            for (int i = 0; i < whites; ++i) if (blackAfter (i) && black (i).contains (p)) return whiteNote (i) + 1;
            return whiteNote (juce::jlimit (0, whites - 1, (int) (p.x / step())));
        }
        void play (int note)
        {
            if (note == playing) return;
            if (playing >= 0) ui.synth.keyboard.noteOff (1, playing, 0.0f);
            playing = note;
            if (playing >= 0) ui.synth.keyboard.noteOn (1, playing, 0.8f);
        }
        void mouseDown (const juce::MouseEvent& e) override { play (noteAt (e.position)); }
        void mouseDrag (const juce::MouseEvent& e) override { play (noteAt (e.position)); }
        void mouseUp (const juce::MouseEvent&) override { play (-1); }
        ~Keys() override { play (-1); }
        int playing = -1;
    };

    struct Wheel : Live
    {
        Wheel (Ui& u, bool p) : Live (u), pitch (p) { watch ([this] { return (double) ui.synth.getWheel (pitch); }); }
        void paint (juce::Graphics& g) override
        {
            const auto r = getLocalBounds().toFloat();
            g.setColour (stage);
            g.fillRoundedRectangle (r, 4.0f);
            const float v = ui.synth.getWheel (pitch), n = pitch ? v * 0.5f + 0.5f : v;
            g.setColour (ink);
            g.fillRoundedRectangle (Rectangle<float> (20.0f, 14.0f).withCentre ({ r.getCentreX(), r.getBottom() - 10.0f - n * (r.getHeight() - 20.0f) }), 3.0f);
        }
        void mouseDown (const juce::MouseEvent& e) override { mouseDrag (e); }
        void mouseDrag (const juce::MouseEvent& e) override
        {
            const float n = juce::jlimit (0.0f, 1.0f, ((float) getHeight() - 10.0f - e.position.y) / ((float) getHeight() - 20.0f));
            ui.synth.moveWheel (pitch, pitch ? n * 2.0f - 1.0f : n);
        }
        void mouseUp (const juce::MouseEvent&) override { if (pitch) ui.synth.moveWheel (true, 0.0f); }     // vuelve al centro
        bool pitch;
    };

    struct KeyboardPage : Page
    {
        explicit KeyboardPage (Ui& u) : Page (u)
        {
            setBounds (0, 692, 1280, 108);
            add<Wheel> ({ 32, 694, 26, 76 }, true);
            add<Wheel> ({ 71, 694, 26, 76 }, false);
            add<Keys> ({ 118, 694, 1136, 90 });
        }
        void paint (juce::Graphics& g) override
        {
            g.addTransform (toPage());
            panelBox (g, { 12.0f, 692.0f, 1256.0f, 96.0f });
            text (g, "Pitch", { 25.0f, 771.0f, 40.0f, 16.0f }, 12.0f, mute, Justification::centred);
            text (g, "Mod", { 64.0f, 771.0f, 40.0f, 16.0f }, 12.0f, mute, Justification::centred);
        }
    };
}
std::unique_ptr<Page> pages::keyboard (Ui& ui) { return std::make_unique<KeyboardPage> (ui); }
