#pragma once
#include "PresetBrowser.h"

// Ventana provisional: barra de presets arriba y, debajo, la lista de mandos o la de presets.
class WavetableSynthEditor : public juce::AudioProcessorEditor,
                             private juce::Timer
{
public:
    explicit WavetableSynthEditor (WavetableSynthProcessor&);
    ~WavetableSynthEditor() override = default;

    void paint (juce::Graphics&) override;
    void resized() override;
    void showBrowser (bool);

private:
    void timerCallback() override;
    void save();
    void add();
    void showError (const juce::String&);

    WavetableSynthProcessor& synth;
    PresetLibrary library;
    juce::GenericAudioProcessorEditor controls;
    PresetBrowser browser;
    juce::TextButton previous { "<" }, next { ">" }, name, saveButton { "Save" }, addButton { "Add" }, folderButton { "Folder" };
    juce::TooltipWindow tooltips { this };
    std::unique_ptr<juce::FileChooser> chooser;
    int ticks = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (WavetableSynthEditor)
};
