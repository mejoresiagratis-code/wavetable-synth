#pragma once
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_data_structures/juce_data_structures.h>
#include <memory>
#include "PatternPlayer.h"
#include "UserWavetable.h"

// Una tabla propia con su nombre. No se modifica después de crearla: al editar se hace una copia,
// y así el sonido puede seguir usando la anterior mientras tanto.
struct UserTable
{
    using Ptr = std::shared_ptr<const UserTable>;
    juce::String name;
    UserWavetable wave;
};

// Conversión a lo que se guarda en presets y proyectos.
extern const juce::Identifier patternsType, tableType;
juce::ValueTree patternsToTree (const pattern::Bank&);
pattern::Bank patternsFromTree (const juce::ValueTree&);
juce::ValueTree tableToTree (const UserTable&);
UserTable::Ptr tableFromTree (const juce::ValueTree&);    // nullptr si está dañada

// Tablas del usuario en Documentos/Wavetable Synth/Wavetables. Son archivos WAV normales con las
// formas de onda de 2048 muestras una detrás de otra, el formato que usan muchos sintetizadores.
namespace WavetableFiles
{
    juce::File folder();
    juce::Array<juce::File> list();
    UserTable::Ptr load (const juce::File&);              // nullptr si no se puede leer
    bool save (const UserTable&, const juce::File&);
    UserTable::Ptr fromFactory (const WavetableBank&, int table);
}
