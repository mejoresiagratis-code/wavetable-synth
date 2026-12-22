#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "SynthEngine.h"

class WavetableSynthProcessor : public juce::AudioProcessor
{
public:
    WavetableSynthProcessor();
    ~WavetableSynthProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    void reset() override { engine.reset(); }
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
    void handleMidi (const juce::MidiMessage&);

    std::array<OscValues, 2> osc {};
    std::array<EnvValues, 2> env {};
    std::array<LfoValues, synth::numLfos> lfo {};
    std::array<ModValues, synth::numSlots> mod {};
    Value subShape {}, subOctave {}, subLevel {}, noiseLevel {}, noiseColor {};
    Value filterOn {}, filterType {}, cutoff {}, resonance {}, drive {}, keytrack {}, filterEnv {};
    Value voiceMode {}, glide {}, bendRange {}, gain {};

    // Las wavetables se calculan una vez y las comparten todas las copias del plugin.
    juce::SharedResourcePointer<WavetableBank> bank;
    synth::Engine engine { bank.get() };
    juce::AudioBuffer<float> scratch;
    double bpm = 120.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (WavetableSynthProcessor)
};
