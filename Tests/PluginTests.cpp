// Pruebas del plugin completo: carga, guarda, y abre proyectos de la versión 0.1.
#include "../Source/PluginProcessor.h"
#include <iostream>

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

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;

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

    std::unique_ptr<juce::AudioProcessorEditor> editor (b.createEditor());
    check (editor != nullptr && editor->getWidth() > 0, "Se crea la ventana");

    // Con la ruta de un archivo como argumento, guarda una imagen de la ventana.
    if (argc > 1 && editor != nullptr)
    {
        juce::FileOutputStream out { juce::File { juce::String (argv[1]) } };
        juce::PNGImageFormat().writeImageToStream (editor->createComponentSnapshot (editor->getLocalBounds()), out);
    }

    return failures == 0 ? 0 : 1;
}
