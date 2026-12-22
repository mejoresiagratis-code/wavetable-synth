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

    // Con la ruta de un archivo como argumento, guarda una imagen de la ventana.
    if (argc > 1 && editor != nullptr)
    {
        const juce::File image { juce::String (argv[1]) };
        image.deleteFile();
        juce::FileOutputStream out { image };
        if (argc > 2)
            dynamic_cast<WavetableSynthEditor&> (*editor).showBrowser (true);   // con un segundo argumento, la lista
        juce::PNGImageFormat().writeImageToStream (editor->createComponentSnapshot (editor->getLocalBounds()), out);
    }

    return failures == 0 ? 0 : 1;
}
