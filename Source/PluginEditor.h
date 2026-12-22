#pragma once
#include "PluginProcessor.h"

// Ventana provisional: barra de presets arriba y la lista de mandos debajo.
class WavetableSynthEditor : public juce::AudioProcessorEditor,
                             private juce::Timer
{
public:
    explicit WavetableSynthEditor (WavetableSynthProcessor&);
    ~WavetableSynthEditor() override = default;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void showMenu();
    void step (int direction);
    void save();

    // Los presets de fábrica y, detrás, los del usuario por orden alfabético.
    static juce::Array<juce::File> userPresets();
    void load (int index, const juce::Array<juce::File>& user);

    WavetableSynthProcessor& synth;
    juce::GenericAudioProcessorEditor controls;
    juce::TextButton previous { "<" }, next { ">" }, name, saveButton { "Save" }, folderButton { "Folder" };
    std::unique_ptr<juce::FileChooser> chooser;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (WavetableSynthEditor)
};
