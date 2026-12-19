#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "WavetableBank.h"

class WavetableSynthProcessor : public juce::AudioProcessor
{
public:
    WavetableSynthProcessor();
    ~WavetableSynthProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Wavetable Synth"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    struct Voice
    {
        bool active = false;
        int note = -1;
        float velocity = 0.0f;
        double phase = 0.0;
        double phaseInc = 0.0;
        int level = 0;
        juce::ADSR adsr;
        unsigned long long age = 0;
    };

    static constexpr int numVoices = 16;
    Voice voices[numVoices];
    unsigned long long ageCounter = 0;

    WavetableBank bank;
    double sampleRate = 44100.0;
    float pitchBendSemis = 0.0f;
    juce::SmoothedValue<float> smoothPos, smoothGain;

    void noteOn (int note, float velocity);
    void noteOff (int note);
    void allNotesOff();
    void updateVoiceFrequencies (int table, float tuneSemis);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (WavetableSynthProcessor)
};
