#pragma once
#include "Pages.h"
#include "PresetBrowser.h"

// La ventana. Todo está dentro de un lienzo de 1280 x 800 que se escala al tamaño que elija el usuario.
class WavetableSynthEditor : public juce::AudioProcessorEditor,
                             private juce::Timer
{
public:
    explicit WavetableSynthEditor (WavetableSynthProcessor&);
    ~WavetableSynthEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    enum class Screen { sound, effects, matrix, patterns, wavetables };
    void showScreen (Screen);
    void showBrowser (bool);
    void timerCallback() override;

private:
    static constexpr int baseWidth = 1280, baseHeight = 800;
    struct Header;
    struct Canvas : juce::Component
    {
        explicit Canvas (WavetableSynthEditor& e) : owner (e) {}
        void paint (juce::Graphics& g) override { g.fillAll (look::background); }
        void paintOverChildren (juce::Graphics&) override;
        WavetableSynthEditor& owner;
    };

    void showMessage (const juce::String&);
    void save();
    void add();

    WavetableSynthProcessor& synth;
    Ui ui;
    PluginLook lookAndFeel;
    PresetLibrary library;
    Canvas canvas { *this };
    std::vector<std::unique_ptr<Page>> screens;
    std::unique_ptr<Page> keyboard;
    std::unique_ptr<Header> header;
    PresetBrowser browser;
    Screen screen = Screen::sound;
    juce::TooltipWindow tooltips { &canvas, 900 };
    std::unique_ptr<juce::FileChooser> chooser;
    juce::String message;
    juce::uint32 messageUntil = 0;
    int ticks = 0;
    bool ready = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (WavetableSynthEditor)
};
