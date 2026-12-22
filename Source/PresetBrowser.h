#pragma once
#include "PluginProcessor.h"

// Lista de presets por categorías, dentro de la propia ventana. No se cierra al elegir uno:
// así se pueden ir probando seguidos, y FL Studio no pierde el teclado como con un menú aparte.
// También acepta archivos de preset arrastrados desde Windows.
class PresetBrowser : public juce::Component,
                      public juce::FileDragAndDropTarget
{
public:
    explicit PresetBrowser (WavetableSynthProcessor&);

    void refresh();                 // vuelve a leer la carpeta
    void step (int direction);      // preset anterior o siguiente, en el orden de la lista
    void updateSelection();
    void importFiles (const juce::StringArray& files, const juce::String& category);

    std::function<void (const juce::String&)> onError;

    void resized() override;
    void paint (juce::Graphics&) override;

    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void fileDragEnter (const juce::StringArray& files, int x, int y) override { fileDragMove (files, x, y); }
    void fileDragMove (const juce::StringArray&, int x, int y) override;
    void fileDragExit (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int x, int y) override;

private:
    struct List : juce::Component
    {
        explicit List (PresetBrowser& b) : owner (b) { setMouseClickGrabsKeyboardFocus (false); }
        void paint (juce::Graphics&) override;
        void mouseMove (const juce::MouseEvent&) override;
        void mouseExit (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        PresetBrowser& owner;
    };

    struct Row { juce::Rectangle<int> area; int index; };                       // índice en presets
    struct Section { juce::Rectangle<int> area; juce::String category; };

    void layout();
    void load (int index);
    int rowAt (juce::Point<int>) const;
    juce::String categoryAt (int x, int y) const;     // en coordenadas de este componente

    WavetableSynthProcessor& synth;
    PresetLibrary library;
    std::vector<Preset> presets;
    std::vector<Row> rows;
    std::vector<Section> sections;
    int hovered = -1, selected = -1;
    bool dragging = false;
    juce::String dropCategory;

    juce::Viewport viewport;
    List list { *this };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PresetBrowser)
};
