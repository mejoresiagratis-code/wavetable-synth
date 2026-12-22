#pragma once
#include <juce_data_structures/juce_data_structures.h>
#include <vector>

struct Preset
{
    juce::String category, name;
    int factoryIndex = -1;    // -1: es del usuario y está en file
    juce::File file;

    bool isFactory() const { return factoryIndex >= 0; }
    bool operator== (const Preset& o) const
    {
        return category == o.category && name == o.name && factoryIndex == o.factoryIndex && file == o.file;
    }

    // Con estos nombres se guardan dentro del proyecto y de los archivos de preset.
    static const juce::Identifier nameProperty, categoryProperty, factoryProperty;
};

// Todos los presets, los de fábrica y los del usuario, ordenados por categorías.
// La categoría de un preset del usuario es la carpeta en la que está.
class PresetLibrary
{
public:
    static const juce::String extension;       // ".wtpreset"
    static const juce::String looseCategory;   // la de los archivos sueltos, sin carpeta

    explicit PresetLibrary (juce::File folderToUse = defaultFolder()) : folder (std::move (folderToUse)) {}
    static juce::File defaultFolder();

    // Las categorías de fábrica en su orden, y detrás las que haya creado el usuario.
    // Dentro de cada una: primero los de fábrica y luego los del usuario, por orden alfabético.
    std::vector<Preset> scan() const;

    // Crea la carpeta con una subcarpeta por categoría, para que sea fácil añadir presets.
    void createFolders() const;

    juce::File folderFor (const juce::String& category) const;
    Preset describe (const juce::File&) const;

    // Copia un archivo a la biblioteca. Sin categoría, usa la que trae el archivo.
    // Nunca sustituye a otro preset. Devuelve el archivo nuevo, o File() si no es un preset.
    juce::File import (const juce::File& source, const juce::String& category = {}) const;

private:
    juce::File folder;
};
