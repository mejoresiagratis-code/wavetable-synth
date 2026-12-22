#pragma once
#include "Controls.h"

// Las cinco pantallas y el teclado. Medidas en la base de 1280 x 800.
namespace pages
{
    const juce::Rectangle<int> area { 0, 54, 1280, 632 };

    std::unique_ptr<Page> sound (Ui&);
    std::unique_ptr<Page> effects (Ui&);
    std::unique_ptr<Page> matrix (Ui&);
    std::unique_ptr<Page> patterns (Ui&);
    std::unique_ptr<Page> wavetables (Ui&);
    std::unique_ptr<Page> keyboard (Ui&);
}

// Los pasos que se ven: los del patrón, o en modo Arp lo que haría con las teclas pulsadas.
struct ShownSteps
{
    struct Note { std::array<int, 8> pitch {}; int count = 0; };
    pattern::Pattern pattern;
    std::array<Note, pattern::maxSteps> notes;
    bool arp = false;
    float gate = 1.0f;

    explicit ShownSteps (const Ui&);
    float width (int step) const { const auto& s = pattern.step[(size_t) step]; return s.tie ? 1.0f : juce::jmax (0.08f, s.length * gate); }
};
double patternVersion (const Ui&);     // cambia cuando hay que volver a dibujar los pasos

int currentSlot (const Ui&);
pattern::Pattern currentPattern (const Ui&);
void setCurrentPattern (Ui&, const pattern::Pattern&);
