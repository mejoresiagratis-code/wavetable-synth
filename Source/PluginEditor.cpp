#include "PluginEditor.h"
#include "FactoryPresets.h"

namespace
{
    constexpr int barHeight = 44;
    const juce::String extension { ".wtpreset" };
}

WavetableSynthEditor::WavetableSynthEditor (WavetableSynthProcessor& p)
    : AudioProcessorEditor (p), synth (p), controls (p)
{
    for (auto* b : { &previous, &next, &name, &saveButton, &folderButton })
        addAndMakeVisible (b);
    addAndMakeVisible (controls);

    previous.setTooltip ("Previous preset");
    next.setTooltip ("Next preset");
    previous.onClick = [this] { step (-1); };
    next.onClick = [this] { step (1); };
    name.onClick = [this] { showMenu(); };
    saveButton.onClick = [this] { save(); };
    folderButton.onClick = []
    {
        const auto folder = WavetableSynthProcessor::presetFolder();
        folder.createDirectory();
        folder.startAsProcess();
    };

    timerCallback();
    startTimerHz (8);
    setResizable (true, true);
    setResizeLimits (420, 300, 1000, 1600);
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
    previous.setBounds (bar.removeFromLeft (32));
    bar.removeFromLeft (4);
    folderButton.setBounds (bar.removeFromRight (64));
    bar.removeFromRight (4);
    saveButton.setBounds (bar.removeFromRight (56));
    bar.removeFromRight (4);
    next.setBounds (bar.removeFromRight (32));
    bar.removeFromRight (4);
    name.setBounds (bar);
    controls.setBounds (area);
}

void WavetableSynthEditor::timerCallback()
{
    name.setButtonText (synth.getPresetName());
}

juce::Array<juce::File> WavetableSynthEditor::userPresets()
{
    auto files = WavetableSynthProcessor::presetFolder().findChildFiles (juce::File::findFiles, true, "*" + extension);
    files.sort();
    return files;
}

void WavetableSynthEditor::load (int index, const juce::Array<juce::File>& user)
{
    const int factory = (int) factoryPresets().size();
    if (index < factory)
        synth.loadFactoryPreset (index);
    else if (const auto file = user[index - factory]; ! synth.loadPresetFile (file))
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Preset",
                                                "Could not open " + file.getFileName(), {}, this);
    timerCallback();
}

void WavetableSynthEditor::showMenu()
{
    const auto& presets = factoryPresets();
    const auto user = userPresets();
    const auto current = synth.getPresetName();

    juce::PopupMenu menu, category;
    for (int i = 0; i < (int) presets.size(); ++i)
    {
        const auto& p = presets[(size_t) i];
        category.addItem (i + 1, p.name, true, current == p.name);
        if (i + 1 == (int) presets.size() || juce::String (presets[(size_t) i + 1].category) != p.category)
        {
            menu.addSubMenu (p.category, category);
            category.clear();
        }
    }

    for (int i = 0; i < user.size(); ++i)
        category.addItem ((int) presets.size() + i + 1, user[i].getFileNameWithoutExtension(), true,
                          current == user[i].getFileNameWithoutExtension());
    menu.addSeparator();
    menu.addSubMenu ("My presets", category, ! user.isEmpty());

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (name),
                        [safe = SafePointer<WavetableSynthEditor> (this), user] (int result)
                        {
                            if (safe != nullptr && result > 0) safe->load (result - 1, user);
                        });
}

void WavetableSynthEditor::step (int direction)
{
    const auto& presets = factoryPresets();
    const auto user = userPresets();
    const auto current = synth.getPresetName();
    const int total = (int) presets.size() + user.size();

    int index = -1;
    for (int i = 0; i < total && index < 0; ++i)
        if (current == (i < (int) presets.size() ? juce::String (presets[(size_t) i].name)
                                                 : user[i - (int) presets.size()].getFileNameWithoutExtension()))
            index = i;

    load (index < 0 ? 0 : (index + direction + total) % total, user);
}

void WavetableSynthEditor::save()
{
    const auto folder = WavetableSynthProcessor::presetFolder();
    folder.createDirectory();
    chooser = std::make_unique<juce::FileChooser> ("Save preset", folder.getChildFile (synth.getPresetName() + extension),
                                                   "*" + extension);
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::warnAboutOverwriting,
                          [this] (const juce::FileChooser& c)
                          {
                              const auto file = c.getResult();
                              if (file == juce::File()) return;
                              if (! synth.savePresetFile (file.withFileExtension (extension)))
                                  juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Preset",
                                                                          "Could not save the preset", {}, this);
                              timerCallback();
                          });
}
