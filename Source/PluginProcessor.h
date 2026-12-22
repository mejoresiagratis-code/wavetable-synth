#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Effects.h"
#include "PatternPlayer.h"
#include "PresetLibrary.h"
#include "SynthEngine.h"
#include "WavetableFiles.h"

class WavetableSynthProcessor : public juce::AudioProcessor
{
public:
    WavetableSynthProcessor();
    ~WavetableSynthProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    void reset() override { player.reset(); engine.reset(); effects.reset(); }
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override;

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // Presets. El nombre se guarda con el proyecto.
    bool loadPreset (const Preset&);
    bool savePreset (const juce::File&, const PresetLibrary& = PresetLibrary());
    juce::String getPresetName() const;
    juce::String getPresetCategory() const;
    bool isCurrentPreset (const Preset&) const;

    // Los 8 patrones del sonido actual. Se guardan con el preset y con el proyecto.
    pattern::Bank getPatterns() const;
    void setPattern (int slot, const pattern::Pattern&);
    int getPlayingStep() const { return playingStep.load (std::memory_order_relaxed); }

    // Lo que mueve la modulación en este momento, y cuánto dura un ciclo de LFO en beats.
    synth::Monitor getMonitor() const;
    static float divisionLength (int division);

    // Wavetable propia de cada oscilador (0 = A, 1 = B). Puede no haberla.
    UserTable::Ptr getUserTable (int oscillator) const;
    void setUserTable (int oscillator, UserTable::Ptr);
    static constexpr int userTableIndex = WavetableBank::numTables;   // la última opción del mando Wavetable
    const WavetableBank& getBank() const { return bank.get(); }

    // Ruedas y teclado de la ventana.
    void moveWheel (bool pitch, float value);
    float getWheel (bool pitch) const { return (pitch ? pitchWheel : modWheel).load (std::memory_order_relaxed); }
    juce::MidiKeyboardState keyboard;

    static juce::StringArray modSourceNames();
    static juce::StringArray modDestNames();

    int windowWidth = 0;   // 0: todavía no se ha elegido
    juce::AudioProcessorValueTreeState apvts;

private:
    using Value = std::atomic<float>*;
    struct OscValues { Value table, position, tune, fine, level, pan, unison, detune, width; };
    struct EnvValues { Value attack, decay, sustain, release; };
    struct LfoValues { Value shape, rate, sync, division, trigger; };
    struct ModValues { Value source, dest, amount; };

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void connectParameters();
    synth::Params readParameters() const;
    fx::Params readEffects() const;
    void setAllToDefault();
    juce::ValueTree createState();
    void setPatterns (const pattern::Bank&);
    bool restoreState (const juce::XmlElement&);
    void loadFactoryValues (int index);
    void setCurrentPreset (const Preset&);
    void handleMidi (const juce::MidiMessage&);
    pattern::Params readPattern() const;
    void takeEdits();      // en el hilo de audio: recoge lo que haya cambiado la ventana
    void markEdited();
    void releaseKeys();

    std::array<OscValues, 2> osc {};
    std::array<EnvValues, 2> env {};
    std::array<LfoValues, synth::numLfos> lfo {};
    std::array<ModValues, synth::numSlots> mod {};
    Value subShape {}, subOctave {}, subLevel {}, noiseLevel {}, noiseColor {};
    Value filterOn {}, filterType {}, cutoff {}, resonance {}, drive {}, keytrack {}, filterEnv {};
    std::array<Value, synth::numMacros> macros {};
    struct { Value on, mode, slot, rate, direction, octaves, swing, gate, hold, restart; } pat {};
    Value voiceMode {}, glide {}, bendRange {}, gain {};

    struct { Value on, mode, drive, tone, mix; } dist {};
    struct { Value on, low, midHz, mid, high; } eq {};
    struct { Value on, threshold, ratio, attack, release, makeup; } comp {};
    struct { Value on, rate, depth, mix; } chorus {};
    struct { Value on, sync, division, time, feedback, tone, pingPong, mix; } delay {};
    struct { Value on, size, decay, damping, preDelay, mix; } reverb {};

    // Las wavetables se calculan una vez y las comparten todas las copias del plugin.
    juce::SharedResourcePointer<WavetableBank> bank;
    synth::Engine engine { bank.get() };
    fx::Chain effects;
    juce::AudioBuffer<float> scratch;
    double bpm = 120.0;

    // Lo que comparten la ventana y el hilo de audio. El hilo de audio nunca espera ni libera memoria:
    // si no consigue el cerrojo, recoge el cambio en el bloque siguiente.
    mutable juce::SpinLock editLock;
    pattern::Bank patterns = pattern::defaultBank();
    std::array<UserTable::Ptr, 2> userTables, pendingTables;
    std::array<bool, 2> tableChanged {};
    bool patternsChanged = true;

    pattern::Bank livePatterns = pattern::defaultBank();       // copias del hilo de audio
    std::array<UserTable::Ptr, 2> liveTables;
    pattern::Player player;
    std::atomic<int> playingStep { -1 };
    struct
    {
        std::atomic<bool> active { false };
        std::array<std::atomic<float>, (size_t) synth::ModDest::count> mod {};
        std::array<std::atomic<float>, synth::numLfos> lfoPhase {}, lfoValue {};
        std::atomic<float> cutoffHz { 0.0f }, resonance { 0.0f };
    } shown;
    void publishMonitor();
    std::atomic<float> pitchWheel { 0.0f }, modWheel { 0.0f };
    std::atomic<bool> pitchMoved { false }, modMoved { false };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (WavetableSynthProcessor)
};
