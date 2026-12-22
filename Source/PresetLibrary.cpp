#include "PresetLibrary.h"
#include "FactoryPresets.h"

const juce::Identifier Preset::nameProperty { "presetName" };
const juce::Identifier Preset::categoryProperty { "presetCategory" };
const juce::Identifier Preset::factoryProperty { "presetFactory" };

const juce::String PresetLibrary::extension { ".wtpreset" };
const juce::String PresetLibrary::looseCategory { "Other" };

static juce::StringArray factoryCategories()
{
    juce::StringArray result;
    for (const auto& p : factoryPresets()) result.addIfNotAlreadyThere (p.category);
    return result;
}

juce::File PresetLibrary::defaultFolder()
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
               .getChildFile ("Wavetable Synth").getChildFile ("Presets");
}

juce::File PresetLibrary::folderFor (const juce::String& category) const
{
    if (category.isEmpty() || category == looseCategory) return folder;
    const auto name = juce::File::createLegalFileName (category).trim().trimCharactersAtEnd (".");
    return name.isEmpty() ? folder : folder.getChildFile (name);
}

void PresetLibrary::createFolders() const
{
    folder.createDirectory();
    for (const auto& c : factoryCategories()) folderFor (c).createDirectory();
}

Preset PresetLibrary::describe (const juce::File& file) const
{
    // Vale la primera carpeta: Presets/Bass/Mine/x.wtpreset es "Mine - x", en "Bass".
    juce::String category = looseCategory, name = file.getFileNameWithoutExtension();
    if (file.isAChildOf (folder))
    {
        const auto parts = juce::StringArray::fromTokens (file.getRelativePathFrom (folder), "/\\", {});
        if (parts.size() > 1) category = parts[0];
        for (int i = parts.size() - 2; i > 0; --i) name = parts[i] + " - " + name;
    }
    for (const auto& c : factoryCategories())     // en Windows da igual mayúsculas que minúsculas
        if (c.equalsIgnoreCase (category)) category = c;
    return { category, name, -1, file };
}

std::vector<Preset> PresetLibrary::scan() const
{
    std::vector<Preset> user;
    for (const auto& f : folder.findChildFiles (juce::File::findFiles, true, "*" + extension))
        user.push_back (describe (f));
    std::sort (user.begin(), user.end(), [] (const Preset& a, const Preset& b)
    {
        const int order = a.name.compareNatural (b.name);
        return order != 0 ? order < 0 : a.file.getFullPathName() < b.file.getFullPathName();
    });

    auto categories = factoryCategories();
    juce::StringArray extra;
    for (const auto& p : user)
        if (! categories.contains (p.category) && p.category != looseCategory) extra.addIfNotAlreadyThere (p.category);
    extra.sortNatural();
    categories.addArray (extra);
    categories.add (looseCategory);

    std::vector<Preset> all;
    const auto& factory = factoryPresets();
    for (const auto& c : categories)
    {
        for (int i = 0; i < (int) factory.size(); ++i)
            if (c == factory[(size_t) i].category) all.push_back ({ c, factory[(size_t) i].name, i, {} });
        for (const auto& p : user)
            if (p.category == c) all.push_back (p);
    }
    return all;
}

juce::File PresetLibrary::import (const juce::File& source, const juce::String& category) const
{
    const auto xml = juce::parseXML (source);
    if (xml == nullptr || ! xml->hasTagName ("STATE")) return {};

    const auto target = folderFor (category.isNotEmpty() ? category
                                                         : xml->getStringAttribute (Preset::categoryProperty.toString()));
    if (source.getParentDirectory() == target) return source;   // ya estaba ahí
    if (! target.createDirectory().wasOk()) return {};

    const auto file = target.getNonexistentChildFile (source.getFileNameWithoutExtension(), extension);
    return source.copyFileTo (file) ? file : juce::File();
}
