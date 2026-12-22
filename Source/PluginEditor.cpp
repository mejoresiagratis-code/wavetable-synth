#include "PluginEditor.h"

namespace { constexpr int barHeight = 44; }

WavetableSynthEditor::WavetableSynthEditor (WavetableSynthProcessor& p)
    : AudioProcessorEditor (p), synth (p), controls (p), browser (p)
{
    for (auto* b : { &previous, &next, &name, &saveButton, &addButton, &folderButton })
    {
        b->setMouseClickGrabsKeyboardFocus (false);   // el teclado sigue siendo de FL Studio
        b->setWantsKeyboardFocus (false);
        addAndMakeVisible (b);
    }
    addAndMakeVisible (controls);
    addChildComponent (browser);

    previous.setTooltip ("Previous preset");
    next.setTooltip ("Next preset");
    name.setTooltip ("Show or hide the preset list");
    saveButton.setTooltip ("Save this sound. The folder you choose is its category");
    addButton.setTooltip ("Add preset files");
    folderButton.setTooltip ("Open the presets folder");

    previous.onClick = [this] { browser.step (-1); timerCallback(); };
    next.onClick = [this] { browser.step (1); timerCallback(); };
    name.onClick = [this] { showBrowser (! browser.isVisible()); };
    saveButton.onClick = [this] { save(); };
    addButton.onClick = [this] { add(); };
    folderButton.onClick = [this] { library.createFolders(); PresetLibrary::defaultFolder().startAsProcess(); };
    browser.onError = [this] (const juce::String& message) { showError (message); };

    timerCallback();
    startTimerHz (8);
    setResizable (true, true);
    setResizeLimits (460, 300, 1000, 1600);
    setSize (560, 760);
}

void WavetableSynthEditor::paint (juce::Graphics& g)
{
    g.fillAll (getLookAndFeel().findColour (juce::ResizableWindow::backgroundColourId));
}

void WavetableSynthEditor::resized()
{
    auto area = getLocalBounds();
    auto bar = area.removeFromTop (barHeight).reduced (8);
    auto right = [&bar] (juce::Component& c, int width)
    {
        c.setBounds (bar.removeFromRight (width));
        bar.removeFromRight (4);
    };
    previous.setBounds (bar.removeFromLeft (32));
    bar.removeFromLeft (4);
    right (folderButton, 60);
    right (addButton, 48);
    right (saveButton, 52);
    right (next, 32);
    name.setBounds (bar);
    controls.setBounds (area);
    browser.setBounds (area);
}

void WavetableSynthEditor::showBrowser (bool shouldShow)
{
    if (shouldShow) browser.refresh();
    browser.setVisible (shouldShow);
    controls.setVisible (! shouldShow);
    timerCallback();
}

void WavetableSynthEditor::timerCallback()
{
    name.setButtonText (synth.getPresetName() + (browser.isVisible() ? "   (close list)" : ""));
    if (! browser.isVisible()) return;
    browser.updateSelection();
    if (++ticks % 16 == 0) browser.refresh();   // cada 2 s, por si se han copiado archivos a la carpeta
}

void WavetableSynthEditor::showError (const juce::String& message)
{
    juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Presets", message, {}, this);
}

void WavetableSynthEditor::save()
{
    library.createFolders();
    const auto suggested = library.folderFor (synth.getPresetCategory()).getChildFile (juce::File::createLegalFileName (synth.getPresetName()) + PresetLibrary::extension);
    chooser = std::make_unique<juce::FileChooser> ("Save preset (the folder is its category)", suggested, "*" + PresetLibrary::extension);
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::warnAboutOverwriting,
                          [this] (const juce::FileChooser& c)
                          {
                              const auto file = c.getResult();
                              if (file == juce::File()) return;
                              if (! synth.savePreset (file.withFileExtension (PresetLibrary::extension)))
                                  showError ("Could not save the preset");
                              browser.refresh();
                              timerCallback();
                          });
}

void WavetableSynthEditor::add()
{
    chooser = std::make_unique<juce::FileChooser> ("Add presets", juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Downloads"),
                                                   "*" + PresetLibrary::extension);
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::canSelectMultipleItems,
                          [this] (const juce::FileChooser& c)
                          {
                              juce::StringArray files;
                              for (const auto& f : c.getResults()) files.add (f.getFullPathName());
                              if (files.isEmpty()) return;
                              browser.importFiles (files, {});
                              showBrowser (true);
                          });
}
