#pragma once
#include <utility>
#include <vector>

struct FactoryPreset
{
    const char* category;
    const char* name;
    // Mandos que cambian respecto al valor inicial, en sus unidades reales.
    std::vector<std::pair<const char*, float>> values;
};

// Banco inicial. El primero es "Init"; los de una misma categoría van seguidos.
const std::vector<FactoryPreset>& factoryPresets();
