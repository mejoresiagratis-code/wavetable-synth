// Pruebas del plugin completo: carga, guarda, y abre proyectos de la versión 0.1.
#include "../Source/FactoryPresets.h"
#include "../Source/PluginEditor.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <iostream>
#include <set>

static int failures = 0;
static void check (bool ok, const juce::String& what)
{
    std::cout << (ok ? "OK     " : "FALLO  ") << what << std::endl;
    if (! ok) ++failures;
}

static float value (WavetableSynthProcessor& p, const char* id) { return p.apvts.getRawParameterValue (id)->load(); }

static void set (WavetableSynthProcessor& p, const char* id, float v)
{
    auto* param = p.apvts.getParameter (id);
    param->setValueNotifyingHost (param->convertTo0to1 (v));
}

static float playNote (WavetableSynthProcessor& p, int channels)
{
    p.setPlayConfigDetails (0, channels, 48000.0, 256);
    p.prepareToPlay (48000.0, 256);
    juce::AudioBuffer<float> buffer (channels, 256);
    float peak = 0.0f;
    for (int i = 0; i < 40; ++i)
    {
        juce::MidiBuffer midi;
        if (i == 0) midi.addEvent (juce::MidiMessage::noteOn (1, 60, 1.0f), 100);
        p.processBlock (buffer, midi);
        if (i == 0) check (buffer.getMagnitude (0, 100) == 0.0f, "La nota empieza en su sitio exacto");
        peak = juce::jmax (peak, buffer.getMagnitude (0, 256));
    }
    return peak;
}

// Sonoridad percibida (ponderación K de ITU-R BS.1770, coeficientes para 48 kHz): la ventana de 400 ms más fuerte.
static float loudness (const juce::AudioBuffer<float>& audio)
{
    std::vector<double> power ((size_t) audio.getNumSamples());
    for (int ch = 0; ch < audio.getNumChannels(); ++ch)
    {
        double a1 = 0, a2 = 0, b1 = 0, b2 = 0;
        for (int i = 0; i < audio.getNumSamples(); ++i)
        {
            const double x = audio.getSample (ch, i);
            const double y = 1.53512485958697 * x + a1;
            a1 = -2.69169618940638 * x + 1.69065929318241 * y + a2;
            a2 = 1.19839281085285 * x - 0.73248077421585 * y;
            const double z = y + b1;
            b1 = -2.0 * y + 1.99004745483398 * z + b2;
            b2 = y - 0.99007225036621 * z;
            power[(size_t) i] += z * z;
        }
    }
    const size_t window = 19200;
    double sum = 0, best = 0;
    for (size_t i = 0; i < power.size(); ++i)
    {
        sum += power[i];
        if (i >= window) sum -= power[i - window];
        best = juce::jmax (best, sum);
    }
    return (float) (-0.691 + 10.0 * std::log10 (best / (double) window + 1e-12));
}

// Toca el preset en su registro: una nota los graves y los solos, y un acorde el resto.
static juce::AudioBuffer<float> playPreset (WavetableSynthProcessor& p, const juce::String& category, bool chord, double& tail)
{
    constexpr int block = 256;
    p.setPlayConfigDetails (0, 2, 48000.0, block);
    p.prepareToPlay (48000.0, block);
    const juce::Array<int> notes = category == "Bass" ? juce::Array<int> { 36 }
                                 : chord ? juce::Array<int> { 57, 60, 64, 67 } : juce::Array<int> { 60 };
    const int held = 750, total = 1100;   // 4 s pulsada
    juce::AudioBuffer<float> all (2, total * block), buffer (2, block);
    for (int i = 0; i < total; ++i)
    {
        juce::MidiBuffer midi;
        for (int n : notes)
        {
            if (i == 0)    midi.addEvent (juce::MidiMessage::noteOn (1, n, 0.8f), 0);
            if (i == held) midi.addEvent (juce::MidiMessage::noteOff (1, n), 0);
        }
        p.processBlock (buffer, midi);
        for (int ch = 0; ch < 2; ++ch) all.copyFrom (ch, i * block, buffer, ch, 0, block);
    }
    tail = 0;
    juce::MidiBuffer none;
    for (int i = 0; i < (int) (p.getTailLengthSeconds() * 48000.0 / block) + 200; ++i) p.processBlock (buffer, none);
    tail = buffer.getMagnitude (0, block);
    return all;
}

static void testPresets (bool calibrate)
{
    constexpr float target = -20.0f;
    std::set<juce::String> names;
    for (int i = 0; i < (int) factoryPresets().size(); ++i)
    {
        const auto& preset = factoryPresets()[(size_t) i];
        const juce::String category (preset.category);
        WavetableSynthProcessor p;

        bool valid = names.insert (preset.name).second;
        std::set<juce::String> ids;
        for (const auto& [id, v] : preset.values)
        {
            auto* param = p.apvts.getParameter (id);
            valid = valid && param != nullptr && ids.insert (id).second
                    && std::abs (param->convertFrom0to1 (param->convertTo0to1 (v)) - v) <= 0.02f * std::abs (v) + 0.001f;
            if (! valid) { std::cout << "       mando incorrecto: " << id << std::endl; break; }
        }

        const Preset entry { category, preset.name, i, {} };
        valid = p.loadPreset (entry) && p.isCurrentPreset (entry) && valid;
        double tail = 0;
        const auto audio = playPreset (p, category, category != "Lead", tail);
        const float level = loudness (audio), peak = audio.getMagnitude (0, audio.getNumSamples());

        if (const auto folder = juce::SystemStats::getEnvironmentVariable ("RENDER_FOLDER", {}); folder.isNotEmpty())
        {
            const auto wav = juce::File (folder).getChildFile (juce::String (preset.name) + ".wav");
            wav.deleteFile();
            std::unique_ptr<juce::AudioFormatWriter> writer (juce::WavAudioFormat().createWriterFor (new juce::FileOutputStream (wav), 48000.0, 2, 16, {}, 0));
            if (writer != nullptr) writer->writeFromAudioSampleBuffer (audio, 0, audio.getNumSamples());
        }

        if (calibrate)
        {
            // Volumen que lo lleva al objetivo sin pasar de -1 dB de pico.
            const float now = value (p, "gain"), room = -1.0f - juce::Decibels::gainToDecibels (peak);
            std::cout << "GAIN|" << preset.name << "|" << now + juce::jmin (target - level, room) << "|" << level << "|" << peak << std::endl;
            continue;
        }
        const bool ok = valid && p.getPresetName() == preset.name && peak < 0.95f && tail < 0.002
                        && (i == 0 || std::abs (level - target) < 4.0f);
        check (ok, juce::String (preset.name).paddedRight (' ', 18) + " sonoridad " + juce::String (level, 1)
                       + ", pico " + juce::String (peak, 2) + ", al final " + juce::String (tail, 5));
    }
}

static void testLibrary (WavetableSynthProcessor& a, WavetableSynthProcessor& b)
{
    const auto root = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("wt-presets", {});
    const PresetLibrary library (root);
    library.createFolders();
    check (root.getChildFile ("Bass").isDirectory() && root.getChildFile ("Rhythm & FX").isDirectory(), "Crea una carpeta por categoria");

    set (a, "rv_mix", 0.77f);
    const auto file = root.getChildFile ("Bass").getChildFile ("Zeta.wtpreset");
    check (a.savePreset (file, library) && b.loadPreset (library.describe (file)) && std::abs (value (b, "rv_mix") - 0.77f) < 0.002f
           && b.getPresetName() == "Zeta", "Guardar y abrir un preset en un archivo");

    const auto bad = root.getChildFile ("Bass").getChildFile ("Malo.wtpreset");
    bad.replaceWithText ("esto no es un preset");
    check (! b.loadPreset (library.describe (bad)) && std::abs (value (b, "rv_mix") - 0.77f) < 0.002f
           && b.getPresetName() == "Zeta", "Un archivo malo no cambia nada");
    check (library.import (bad, "Lead") == juce::File(), "Un archivo malo no se puede anadir");
    bad.deleteFile();

    library.import (file, "Lead");
    library.import (file, "Lead");
    library.import (file, "Mi Techno");
    file.copyFileTo (root.getChildFile ("Suelto.wtpreset"));
    root.getChildFile ("Pad/Amigo").createDirectory();
    file.copyFileTo (root.getChildFile ("Pad/Amigo/Zeta.wtpreset"));
    juce::StringArray order;
    int factory = 0;
    for (const auto& p : library.scan())
        if (p.isFactory()) { ++factory; order.addIfNotAlreadyThere (p.category + "*"); }
        else order.add (p.category + "/" + p.name);
    check (factory == (int) factoryPresets().size()
           && order.joinIntoString (" ") == "Basic* Bass* Bass/Zeta Lead* Lead/Zeta Lead/Zeta(2) Pad* Pad/Amigo - Zeta Pluck* Keys* Rhythm & FX* Mi Techno/Zeta Other/Suelto",
           "Los del usuario salen en su categoria: " + order.joinIntoString (" "));

    check (library.import (root.getChildFile ("Suelto.wtpreset")) == root.getChildFile ("Bass").getChildFile ("Suelto.wtpreset"),
           "Al anadir sin elegir, usa la categoria que trae el archivo");
    root.deleteRecursively();
}

void testUi (WavetableSynthProcessor&, WavetableSynthEditor&, void (*check) (bool, const juce::String&));   // UiTests.cpp

static void savePictures (WavetableSynthProcessor& p, WavetableSynthEditor& editor, const juce::File& folder)
{
    folder.createDirectory();
    juce::Thread::sleep (3600);        // que se vaya el aviso de la prueba anterior
    auto picture = [&] (const juce::String& name)
    {
        for (int i = 0; i < 3; ++i) editor.timerCallback();
        const auto file = folder.getChildFile (name + ".png");
        file.deleteFile();
        juce::FileOutputStream out (file);
        juce::PNGImageFormat().writeImageToStream (editor.createComponentSnapshot (editor.getLocalBounds(), true, 1.5f), out);
    };
    editor.setSize (1280, 800);
    for (int i = 0; i < (int) factoryPresets().size(); ++i)
        if (juce::String (factoryPresets()[(size_t) i].name) == "Wobble Machine") p.loadPreset ({ "Bass", "Wobble Machine", i, {} });
    set (p, "pt_on", 1.0f);
    using Screen = WavetableSynthEditor::Screen;
    editor.showScreen (Screen::sound);      picture ("1-sound");
    {
        set (p, "pt_on", 0.0f);
        p.setPlayConfigDetails (0, 2, 48000.0, 256);
        p.prepareToPlay (48000.0, 256);
        juce::AudioBuffer<float> audio (2, 256);
        juce::MidiBuffer note;
        note.addEvent (juce::MidiMessage::noteOn (1, 48, 0.9f), 0);
        for (int i = 0; i < 58; ++i) { p.processBlock (audio, note); note.clear(); }
        picture ("1-sound-playing");
        p.prepareToPlay (48000.0, 256);
        set (p, "pt_on", 1.0f);
    }
    editor.showScreen (Screen::effects);    picture ("2-effects");
    editor.showScreen (Screen::matrix);     picture ("3-matrix");
    editor.showScreen (Screen::patterns);   picture ("4-patterns");
    editor.showScreen (Screen::wavetables); picture ("5-wavetables");
    editor.showBrowser (true);              picture ("6-presets");
    editor.setSize (800, 500);
    editor.showScreen (Screen::sound);      picture ("7-small");
}

// Los patrones y las tablas propias: suenan, y se guardan con el proyecto y con el preset.
static void testPatternsAndTables (WavetableSynthProcessor& unused)
{
    juce::ignoreUnused (unused);
    WavetableSynthProcessor a, b;
    auto pattern = pattern::Pattern();
    pattern.steps = 7;
    pattern.step[2] = { true, -5, 0.635f, 0.333f, true };
    a.setPattern (3, pattern);
    set (a, "pt_slot", 4.0f); set (a, "mc2", 0.4f);

    auto table = std::make_shared<UserTable>();
    table->name = "Mi onda";
    juce::Random random (5);
    for (int f = 0; f < UserWavetable::frames; ++f)
    {
        UserWavetable::Shape s;
        const int harmonic = 1 + f % 5;
        for (size_t i = 0; i < s.size(); ++i) s[i] = 0.8f * (float) std::sin (juce::MathConstants<double>::twoPi * harmonic * (double) i / UserWavetable::size) + 0.02f * random.nextFloat();
        table->wave.setShape (f, s);
    }
    a.setUserTable (1, table);
    set (a, "b_table", (float) WavetableSynthProcessor::userTableIndex);

    juce::MemoryBlock state;
    a.getStateInformation (state);
    b.setStateInformation (state.getData(), (int) state.getSize());
    const auto bank = b.getPatterns();
    const auto& step = bank[3].step[2];
    check (bank[3].steps == 7 && step.on && step.pitch == -5 && std::abs (step.velocity - 0.635f) < 0.001f && std::abs (step.length - 0.333f) < 0.001f
           && step.tie && bank[0] == pattern::defaultBank()[0] && value (b, "pt_slot") == 4.0f && std::abs (value (b, "mc2") - 0.4f) < 0.001f, "Los patrones se guardan con el proyecto");

    auto difference = [] (const UserTable& x, const UserTable& y)
    {
        float worst = 0.0f;
        for (int f = 0; f < UserWavetable::frames; ++f)
            for (size_t i = 0; i < x.wave.shape (f).size(); ++i) worst = juce::jmax (worst, std::abs (x.wave.shape (f)[i] - y.wave.shape (f)[i]));
        return worst;
    };
    const auto back = b.getUserTable (1);
    check (back != nullptr && back->name == "Mi onda" && difference (*table, *back) < 1.0e-4f && b.getUserTable (0) == nullptr,
           "La wavetable propia se guarda con el proyecto (" + juce::String (state.getSize() / 1024) + " KB)");

    const auto file = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("onda", ".wav");
    const bool saved = WavetableFiles::save (*table, file);
    const auto loaded = WavetableFiles::load (file);
    // Al abrir se iguala el volumen, así que se compara la forma.
    float scale = 0.0f, peak = 0.0f, worst = 0.0f;
    if (loaded != nullptr)
    {
        for (int f = 0; f < UserWavetable::frames; ++f) for (float x : table->wave.shape (f)) peak = juce::jmax (peak, std::abs (x));
        scale = 0.9f / peak;
        for (int f = 0; f < UserWavetable::frames; ++f)
            for (size_t i = 0; i < loaded->wave.shape (f).size(); ++i) worst = juce::jmax (worst, std::abs (loaded->wave.shape (f)[i] - table->wave.shape (f)[i] * scale));
    }
    check (saved && loaded != nullptr && worst < 1.0e-4f, "La wavetable se guarda y se abre como WAV");
    file.replaceWithText ("no es un wav");
    check (WavetableFiles::load (file) == nullptr, "Un WAV malo no se abre");
    file.deleteFile();

    // La misma tabla, de fábrica y como copia propia, tiene que sonar igual.
    WavetableSynthProcessor c, d;
    set (c, "position", 0.7f); set (d, "position", 0.7f);
    d.setUserTable (0, WavetableFiles::fromFactory (d.getBank(), 0));
    set (d, "table", (float) WavetableSynthProcessor::userTableIndex);
    double gap = 0;
    juce::AudioBuffer<float> x (2, 256), y (2, 256);
    for (auto* p : { &c, &d }) { p->setPlayConfigDetails (0, 2, 48000.0, 256); p->prepareToPlay (48000.0, 256); }
    for (int i = 0; i < 100; ++i)
    {
        juce::MidiBuffer m1, m2;
        if (i % 20 == 0) { m1.addEvent (juce::MidiMessage::noteOn (1, 40 + i / 2, 0.9f), 0); m2 = m1; }
        c.processBlock (x, m1); d.processBlock (y, m2);
        for (int k = 0; k < 256; ++k) gap = juce::jmax (gap, (double) std::abs (x.getSample (0, k) - y.getSample (0, k)));
    }
    check (gap < 1.0e-3 && x.getMagnitude (0, 256) > 0.05f, "Una copia de una tabla suena igual que la original, " + juce::String (gap, 6));

    // LFO 1 se oye en los 17 destinos.
    juce::StringArray silent;
    const auto names = WavetableSynthProcessor::modDestNames();
    for (int dest = 1; dest < names.size(); ++dest)
    {
        WavetableSynthProcessor still, moved;
        double change = 0;
        for (auto* q : { &still, &moved })
        {
            for (auto [id, v] : { std::pair { "position", 0.5f }, { "b_position", 0.5f }, { "a_unison", 4.0f }, { "b_unison", 4.0f }, { "a_level", 0.5f }, { "b_level", 0.5f },
                                  { "sub_level", 0.4f }, { "noise_level", 0.0f }, { "f_on", 1.0f }, { "f_cutoff", 900.0f }, { "f_reso", 0.4f }, { "m2_src", 4.0f }, { "m2_dst", 14.0f }, { "m2_amt", 0.3f } })
                set (*q, id, v);
            // LFO 1 no puede cambiar su propia velocidad sin que se oiga en otro sitio
            if (dest == 16) { set (*q, "m3_src", 3.0f); set (*q, "m3_dst", 14.0f); set (*q, "m3_amt", 0.3f); }
            q->setPlayConfigDetails (0, 2, 48000.0, 256); q->prepareToPlay (48000.0, 256);
        }
        set (moved, "m1_src", 3.0f); set (moved, "m1_dst", (float) dest); set (moved, "m1_amt", 0.3f);
        for (int i = 0; i < 90; ++i)
        {
            juce::MidiBuffer m1, m2;
            if (i == 0) { m1.addEvent (juce::MidiMessage::noteOn (1, 48, 0.9f), 0); m2 = m1; }
            still.processBlock (x, m1); moved.processBlock (y, m2);
            for (int k = 0; k < 256; ++k) change = juce::jmax (change, (double) std::abs (x.getSample (0, k) - y.getSample (0, k)));
        }
        if (change < 0.01) silent.add (names[dest]);
    }
    check (silent.isEmpty(), "LFO 1 se oye en todos los destinos" + (silent.isEmpty() ? juce::String() : ": falta " + silent.joinIntoString (", ")));

    // El patrón arranca con la nota y calla al soltarla.
    WavetableSynthProcessor e;
    set (e, "pt_on", 1.0f); set (e, "release", 0.01f);
    e.setPlayConfigDetails (0, 2, 48000.0, 256); e.prepareToPlay (48000.0, 256);
    int sounding = 0; bool stepsSeen = false;
    for (int i = 0; i < 400; ++i)
    {
        juce::MidiBuffer m;
        if (i == 0)   m.addEvent (juce::MidiMessage::noteOn (1, 48, 0.9f), 0);
        if (i == 300) m.addEvent (juce::MidiMessage::noteOff (1, 48), 0);
        e.processBlock (x, m);
        sounding += i < 300 && x.getMagnitude (0, 256) > 0.02f ? 1 : 0;
        stepsSeen = stepsSeen || e.getPlayingStep() == 5;
    }
    check (sounding > 60 && sounding < 220 && stepsSeen && x.getMagnitude (0, 256) < 1.0e-4f && e.getPlayingStep() == -1, "El patron toca por pasos y para al soltar");
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    if (argc > 1 && juce::String (argv[1]) == "--calibrate") { testPresets (true); return 0; }

    WavetableSynthProcessor a;
    const auto stereo = playNote (a, 2);
    check (stereo > 0.2f && stereo < 1.0f, "Suena en estereo, pico " + juce::String (stereo));
    const auto mono = playNote (a, 1);
    check (std::abs (mono - stereo) < 0.02f, "Suena igual de fuerte en mono, pico " + juce::String (mono));

    set (a, "b_level", 0.6f); set (a, "f_cutoff", 1234.0f); set (a, "m3_src", 4.0f); set (a, "m3_dst", 14.0f);
    juce::MemoryBlock state;
    a.getStateInformation (state);
    WavetableSynthProcessor b;
    b.setStateInformation (state.getData(), (int) state.getSize());
    check (std::abs (value (b, "b_level") - 0.6f) < 0.001f && std::abs (value (b, "f_cutoff") - 1234.0f) < 1.0f
           && value (b, "m3_src") == 4.0f && value (b, "m3_dst") == 14.0f, "Guardar y abrir recupera los mandos");

    // Estado tal como lo guardaba la versión 0.1.
    juce::XmlElement old ("STATE");
    for (auto [id, v] : { std::pair { "table", 2.0 }, { "position", 0.5 }, { "tune", 0.0 }, { "gain", -12.0 },
                          { "attack", 0.1 }, { "decay", 0.3 }, { "sustain", 0.5 }, { "release", 1.0 } })
    {
        auto* e = old.createNewChildElement ("PARAM");
        e->setAttribute ("id", id);
        e->setAttribute ("value", v);
    }
    juce::MemoryBlock oldState;
    juce::AudioProcessor::copyXmlToBinary (old, oldState);
    b.setStateInformation (oldState.getData(), (int) oldState.getSize());
    check (value (b, "table") == 2.0f && std::abs (value (b, "position") - 0.5f) < 0.001f
           && std::abs (value (b, "gain") + 12.0f) < 0.05f, "Abre un proyecto de la 0.1 con sus valores");
    check (value (b, "b_level") == 0.0f && value (b, "f_on") == 0.0f && value (b, "m3_src") == 0.0f
           && value (b, "a_level") == 1.0f, "Los mandos nuevos quedan en su valor inicial");

    testLibrary (a, b);
    testPresets (false);

    std::unique_ptr<juce::AudioProcessorEditor> editor (b.createEditor());
    check (editor != nullptr && editor->getWidth() > 0, "Se crea la ventana");
    if (editor != nullptr) testUi (b, dynamic_cast<WavetableSynthEditor&> (*editor), check);
    testPatternsAndTables (a);

    // Con una carpeta como argumento, guarda una imagen de cada pantalla.
    if (argc > 1 && editor != nullptr) savePictures (b, dynamic_cast<WavetableSynthEditor&> (*editor), juce::File (juce::String (argv[1])));

    return failures == 0 ? 0 : 1;
}
