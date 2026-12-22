#include "Pages.h"

using namespace look;
using juce::Justification;
using juce::Rectangle;
using Shape = UserWavetable::Shape;

namespace
{
    constexpr int size = UserWavetable::size, frames = UserWavetable::frames;
    constexpr float full = 0.9f;                   // pico de las tablas de fábrica
    using Spectrum = std::array<std::complex<double>, (size_t) size>;

    Spectrum analyse (const Shape& s)
    {
        Spectrum x;
        for (size_t i = 0; i < s.size(); ++i) x[i] = (double) s[i];
        UserWavetable::fft (x, false);
        return x;
    }
    float level (const Spectrum& x, int harmonic) { return (float) (2.0 * std::abs (x[(size_t) harmonic]) / size); }

    void normalise (Shape& s)
    {
        float mean = 0.0f, peak = 0.0f;
        for (float x : s) mean += x / (float) size;
        for (float x : s) peak = juce::jmax (peak, std::abs (x - mean));
        if (peak > 1.0e-5f) for (float& x : s) x = (x - mean) * full / peak;
    }

    // Suma de armónicos en seno: sin esquinas que den aliasing.
    Shape additive (const std::function<double (int)>& amplitude)
    {
        Spectrum x {};
        for (int h = 1; h <= WavetableBank::maxHarmonics; ++h)
        {
            x[(size_t) h] = { 0.0, -amplitude (h) };
            x[(size_t) (size - h)] = { 0.0, amplitude (h) };
        }
        UserWavetable::fft (x, true);
        Shape s;
        for (size_t i = 0; i < s.size(); ++i) s[i] = (float) x[i].real();
        normalise (s);
        return s;
    }

    // La tabla del oscilador elegido, la forma que se edita y el historial.
    struct Editor
    {
        explicit Editor (Ui& u) : ui (u) {}
        Ui& ui;
        int frame = 0;
        struct Step { int frame; Shape shape; };
        std::vector<Step> history;
        UserTable::Ptr mine;                       // la última que ha puesto el editor

        int osc() const { return ui.editedOscillator; }
        juce::String id() const { return osc() == 0 ? "table" : "b_table"; }
        UserTable::Ptr own() const
        {
            return ui.intValue (id()) == WavetableSynthProcessor::userTableIndex ? ui.synth.getUserTable (osc()) : nullptr;
        }
        Shape shape (int f) const
        {
            if (const auto t = own()) return t->wave.shape (f);
            Shape s;
            const int index = ui.intValue (id());
            std::copy_n (ui.synth.getBank().frame (index < WavetableBank::numTables ? index : 0, 0, f), s.size(), s.begin());
            return s;
        }
        double version() const { return (double) (juce::pointer_sized_int) own().get() + ui.intValue (id()) * 7.0 + osc() * 3.0; }

        void use (UserTable::Ptr t)
        {
            mine = t;
            ui.synth.setUserTable (osc(), t);
            if (ui.intValue (id()) != WavetableSynthProcessor::userTableIndex) ui.set (id(), (float) WavetableSynthProcessor::userTableIndex);
        }
        void checkHistory() { if (own() != mine) { history.clear(); mine = own(); } }
        void remember()
        {
            checkHistory();
            if (history.size() >= 100) history.erase (history.begin());
            history.push_back ({ frame, shape (frame) });
        }
        void put (int f, const Shape& s)
        {
            // Editar una tabla de fábrica hace una copia: la original no cambia nunca.
            const auto now = own();
            const int index = ui.intValue (id());
            auto copy = now != nullptr ? std::make_shared<UserTable> (*now)
                                       : std::make_shared<UserTable> (*WavetableFiles::fromFactory (ui.synth.getBank(), index < WavetableBank::numTables ? index : 0));
            if (now == nullptr) copy->name << " edit";
            copy->wave.setShape (f, s);
            use (copy);
        }
        void undo()
        {
            if (history.empty()) return;
            const auto last = history.back();
            history.pop_back();
            frame = last.frame;
            put (frame, last.shape);
        }
    };

    struct WaveEditor : Live
    {
        WaveEditor (Ui& u, Editor& e) : Live (u), editor (e)
        {
            watch ([this] { return editor.version(); });
            watch ([this] { return editor.frame; });
            setMouseCursor (juce::MouseCursor::CrosshairCursor);
        }
        float xFor (int i) const { return 12.0f + 808.0f * (float) i / (float) (size - 1); }

        void paint (juce::Graphics& g) override
        {
            const float h = (float) getHeight(), w = (float) getWidth();
            g.setColour (stage);
            g.fillRoundedRectangle (getLocalBounds().toFloat(), 5.0f);
            g.setColour (track);
            g.fillRect (0.0f, h * 0.5f, w, 1.0f);
            const float dashes[] { 4.0f, 5.0f };
            for (float x : { 0.25f, 0.5f, 0.75f }) g.drawDashedLine ({ 12.0f + 808.0f * x, 0.0f, 12.0f + 808.0f * x, h }, dashes, 2);

            const auto s = editor.shape (editor.frame);
            juce::Path p;
            for (int i = 0; i < size; i += 2)
            {
                const juce::Point<float> q { xFor (i), h * 0.5f - s[(size_t) i] / full * 150.0f };
                if (i == 0) p.startNewSubPath (q); else p.lineTo (q);
            }
            auto fill = p;
            fill.lineTo (820.0f, h * 0.5f); fill.lineTo (12.0f, h * 0.5f); fill.closeSubPath();
            g.setColour (coral.withAlpha (0.25f));
            g.fillPath (fill);
            g.setColour (coral);
            g.strokePath (p, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved));
        }

        void mouseDown (const juce::MouseEvent& e) override { editor.remember(); last = at (e); draw (last); }
        void mouseDrag (const juce::MouseEvent& e) override { draw (at (e)); }

        struct Point { int index; float value; };
        Point at (const juce::MouseEvent& e) const
        {
            return { juce::jlimit (0, size - 1, juce::roundToInt ((e.position.x - 12.0f) / 808.0f * (float) (size - 1))),
                     juce::jlimit (-1.0f, 1.0f, ((float) getHeight() * 0.5f - e.position.y) / 150.0f) * full };
        }
        void draw (Point to)
        {
            auto s = editor.shape (editor.frame);
            const auto a = to.index < last.index ? to : last, b = to.index < last.index ? last : to;
            for (int i = a.index; i <= b.index; ++i)
                s[(size_t) i] = a.index == b.index ? to.value : a.value + (b.value - a.value) * (float) (i - a.index) / (float) (b.index - a.index);
            last = to;
            editor.put (editor.frame, s);
        }
        Editor& editor;
        Point last {};
    };

    struct HarmonicEditor : Live
    {
        HarmonicEditor (Ui& u, Editor& e) : Live (u), editor (e)
        {
            watch ([this] { return editor.version(); });
            watch ([this] { return editor.frame; });
        }
        static constexpr float left = 6.0f, step = 12.75f, floorY = 316.0f, tall = 292.0f;
        static constexpr float top = 1.1f * full;       // nivel de una barra entera

        void paint (juce::Graphics& g) override
        {
            g.setColour (stage);
            g.fillRoundedRectangle (getLocalBounds().toFloat(), 5.0f);
            const auto x = analyse (editor.shape (editor.frame));
            for (int i = 0; i < 32; ++i)
            {
                const float m = level (x, i + 1), h = std::sqrt (juce::jlimit (0.0f, 1.0f, m / top)) * tall + 2.0f;
                g.setColour (blue.withAlpha (m > 0.002f ? 1.0f : 0.35f));
                g.fillRoundedRectangle (left + (float) i * step, floorY - h, 9.8f, h, 1.5f);
                if (i == 0 || (i + 1) % 8 == 0)
                    text (g, juce::String (i + 1), { left + (float) i * step - 10.0f, 319.0f, 30.0f, 16.0f }, 11.0f, mute, Justification::centred);
            }
        }
        void mouseDown (const juce::MouseEvent& e) override { editor.remember(); mouseDrag (e); }
        void mouseDrag (const juce::MouseEvent& e) override
        {
            const int harmonic = 1 + juce::jlimit (0, 31, (int) ((e.position.x - left) / step));
            const float n = juce::jlimit (0.0f, 1.0f, (floorY - e.position.y) / tall);
            const double wanted = n * n * top;
            const auto s = editor.shape (editor.frame);
            auto x = analyse (s);
            const auto old = x[(size_t) harmonic] * 2.0 / (double) size;
            // Conserva la fase del armónico; si no existía, entra como un seno.
            const auto direction = std::abs (old) > 1.0e-4 ? old / std::abs (old) : std::complex<double> (0.0, -1.0);
            const auto change = direction * wanted - old;
            Shape out;
            for (int i = 0; i < size; ++i)
                out[(size_t) i] = juce::jlimit (-1.5f, 1.5f, s[(size_t) i] + (float) (change * std::polar (1.0, 6.283185307179586 * harmonic * i / size)).real());
            editor.put (editor.frame, out);
        }
        Editor& editor;
    };

    struct FrameStrip : Live
    {
        FrameStrip (Ui& u, Editor& e) : Live (u), editor (e)
        {
            watch ([this] { return editor.version(); });
            watch ([this] { return editor.frame; });
        }
        static Rectangle<float> cell (int i) { return { (float) (i % 16) * 77.4f, (float) (i / 16) * 82.0f, 71.0f, 76.0f }; }
        void paint (juce::Graphics& g) override
        {
            for (int f = 0; f < frames; ++f)
            {
                const auto r = cell (f);
                const bool on = f == editor.frame;
                g.setColour (on ? coral : stage);
                g.fillRoundedRectangle (r, 4.0f);
                const auto s = editor.shape (f);
                juce::Path p;
                for (int i = 0; i <= 64; ++i)
                {
                    const juce::Point<float> q { r.getX() + 6.0f + 59.0f * (float) i / 64.0f, r.getY() + 30.0f - juce::jlimit (-1.2f, 1.2f, s[(size_t) juce::jmin (size - 1, i * 32)] / full) * 20.0f };
                    if (i == 0) p.startNewSubPath (q); else p.lineTo (q);
                }
                g.setColour (on ? stage : blue);
                g.strokePath (p, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved));
                text (g, juce::String (f + 1), r.withTop (r.getBottom() - 19.0f), 12.0f, on ? stage : mute, Justification::centred, look::Weight::semibold);
            }
        }
        void mouseDown (const juce::MouseEvent& e) override
        {
            for (int i = 0; i < frames; ++i) if (cell (i).contains (e.position)) editor.frame = i;
        }
        Editor& editor;
    };

    struct WavetablePage : Page, juce::FileDragAndDropTarget
    {
        explicit WavetablePage (Ui& u) : Page (u), editor (u)
        {
            setBounds (pages::area);
            using Style = Button::Style;
            auto& name = add<Chooser> ({ 24, 60, 190, 34 }, [this] { return ui.tableName (editor.osc()); }, [this] (Chooser& self) { ui.showTableMenu (self, editor.osc()); });
            name.strong = true;
            for (int o = 0; o < 2; ++o)
                add<Button> ({ 228 + 38 * o, 60, 34, 34 }, o == 0 ? "A" : "B", Style::slot, [this, o] { ui.editedOscillator = o; })
                    .on ([this, o] { return ui.editedOscillator == o; }).setTooltip (o == 0 ? "Edit the table of oscillator A" : "Edit the table of oscillator B");

            auto tool = [this] (Rectangle<int> r, const char* label, std::function<void (Shape&)> change)
            {
                add<Button> (r, label, Style::field, [this, change = std::move (change)]
                {
                    editor.remember();
                    auto s = editor.shape (editor.frame);
                    change (s);
                    editor.put (editor.frame, s);
                });
            };
            tool ({ 346, 60, 50, 34 }, "Sine",     [] (Shape& s) { s = additive ([] (int h) { return h == 1 ? 1.0 : 0.0; }); });
            tool ({ 400, 60, 71, 34 }, "Triangle", [] (Shape& s) { s = additive ([] (int h) { return h % 2 == 0 ? 0.0 : (h % 4 == 1 ? 1.0 : -1.0) / ((double) h * h); }); });
            tool ({ 475, 60, 49, 34 }, "Saw",      [] (Shape& s) { s = additive ([] (int h) { return 1.0 / h; }); });
            tool ({ 529, 60, 66, 34 }, "Square",   [] (Shape& s) { s = additive ([] (int h) { return h % 2 == 0 ? 0.0 : 1.0 / h; }); });
            tool ({ 599, 60, 70, 34 }, "Smooth", [] (Shape& s)
            {
                const auto old = s;
                constexpr int reach = 24;
                float sum = 0.0f;
                for (int i = -reach; i <= reach; ++i) sum += old[(size_t) ((i + size) % size)];
                for (int i = 0; i < size; ++i)
                {
                    s[(size_t) i] = sum / (float) (2 * reach + 1);
                    sum += old[(size_t) ((i + reach + 1) % size)] - old[(size_t) ((i - reach + size) % size)];
                }
            });
            tool ({ 674, 60, 84, 34 }, "Normalize", normalise);
            tool ({ 761, 60, 57, 34 }, "Invert", [] (Shape& s) { for (float& x : s) x = -x; });

            add<Button> ({ 1001, 60, 56, 34 }, "Undo", Style::field, [this] { editor.undo(); }).enabledWhen ([this] { return ! editor.history.empty(); });
            add<Button> ({ 1063, 60, 94, 34 }, "Import WAV", Style::field, [this] { import(); });
            add<Button> ({ 1163, 60, 93, 34 }, "Save table", Style::accent, [this] { save(); });

            add<WaveEditor> ({ 12, 138, 832, 340 }, editor);
            add<HarmonicEditor> ({ 850, 138, 418, 340 }, editor);
            add<FrameStrip> ({ 24, 518, 1232, 160 }, editor);
        }

        void open (const juce::File& file)
        {
            if (const auto t = WavetableFiles::load (file)) { editor.use (t); editor.history.clear(); }
            else ui.showMessage ("Could not read " + file.getFileName() + ". Use a WAV file.");
        }
        void import()
        {
            chooser = std::make_unique<juce::FileChooser> ("Import a wavetable", juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Downloads"), "*.wav");
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                  [this] (const juce::FileChooser& c) { if (c.getResult() != juce::File()) open (c.getResult()); });
        }
        void save()
        {
            WavetableFiles::folder().createDirectory();
            const auto name = juce::File::createLegalFileName (ui.tableName (editor.osc()));
            chooser = std::make_unique<juce::FileChooser> ("Save wavetable", WavetableFiles::folder().getChildFile (name + ".wav"), "*.wav");
            chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
                                  [this] (const juce::FileChooser& c)
                                  {
                                      if (c.getResult() == juce::File()) return;
                                      const auto file = c.getResult().withFileExtension ("wav");
                                      const int index = juce::jmin (ui.intValue (editor.id()), WavetableBank::numTables - 1);
                                      const auto now = editor.own();
                                      auto copy = std::make_shared<UserTable> (now != nullptr ? *now : *WavetableFiles::fromFactory (ui.synth.getBank(), index));
                                      copy->name = file.getFileNameWithoutExtension();
                                      if (WavetableFiles::save (*copy, file)) editor.use (copy);
                                      else ui.showMessage ("Could not save " + file.getFileName());
                                  });
        }

        bool isInterestedInFileDrag (const juce::StringArray& files) override { return files.size() == 1 && files[0].endsWithIgnoreCase (".wav"); }
        void filesDropped (const juce::StringArray& files, int, int) override { open (juce::File (files[0])); }

        void poll() override
        {
            editor.checkHistory();
            if (editor.frame != shownFrame) { shownFrame = editor.frame; repaint(); }
            Page::poll();
        }

        void paint (juce::Graphics& g) override
        {
            g.addTransform (toPage());
            for (Rectangle<int> r : { Rectangle<int> { 12, 54, 1256, 46 }, { 12, 106, 832, 372 }, { 850, 106, 418, 372 }, { 12, 484, 1256, 202 } }) panelBox (g, r.toFloat());
            head (g, { 12, 106, 300, 32 }, "Waveform");
            head (g, { 850, 106, 300, 32 }, "Harmonics");
            head (g, { 12, 484, 300, 32 }, "Frames");
            text (g, "Drag to draw", { 600.0f, 106.0f, 232.0f, 32.0f }, 12.0f, mute, Justification::centredRight);
            text (g, "Drag a bar", { 1000.0f, 106.0f, 256.0f, 32.0f }, 12.0f, mute, Justification::centredRight);
            text (g, "Frame " + juce::String (editor.frame + 1) + " of 32. Position moves through these 32 shapes", { 700.0f, 484.0f, 556.0f, 32.0f }, 12.0f, mute, Justification::centredRight);
        }

        Editor editor;
        int shownFrame = -1;
        std::unique_ptr<juce::FileChooser> chooser;
    };
}

std::unique_ptr<Page> pages::wavetables (Ui& ui) { return std::make_unique<WavetablePage> (ui); }
