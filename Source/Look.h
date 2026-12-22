#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

// Colores, letra y menús de la interfaz.
namespace look
{
    const juce::Colour background { 0xff0d0e11 }, panel { 0xff1e2127 }, stage { 0xff090a0c }, field { 0xff2b2f38 },
                       track { 0xff3c414b }, ink { 0xfff1f2f4 }, mute { 0xffa9aeb8 }, coral { 0xffff7a5c },
                       blue { 0xff6fc8ff }, yellow { 0xffffd45a }, green { 0xffa6e86e }, violet { 0xffbda2ff },
                       pink { 0xffff9ccb }, beat { 0xff13151a };

    juce::Colour source (int modSource);     // color de cada fuente de modulación

    enum class Weight { medium, semibold, logo };
    juce::Font font (float size, Weight = Weight::medium);

    void text (juce::Graphics&, const juce::String&, juce::Rectangle<float>, float size, juce::Colour,
               juce::Justification = juce::Justification::centredLeft, Weight = Weight::medium);
    void panelBox (juce::Graphics&, juce::Rectangle<float>);

    juce::Path arc (juce::Rectangle<float> box, float radius, float from, float to);   // de 0 a 1, en una caja de 48
}

class PluginLook : public juce::LookAndFeel_V4
{
public:
    PluginLook();
    juce::Typeface::Ptr getTypefaceForFont (const juce::Font&) override;
    juce::Font getPopupMenuFont() override { return look::font (14.0f); }
    void drawPopupMenuBackground (juce::Graphics&, int, int) override;
    void drawPopupMenuItem (juce::Graphics&, const juce::Rectangle<int>&, bool, bool, bool, bool, bool, const juce::String&,
                            const juce::String&, const juce::Drawable*, const juce::Colour*) override;
    void drawPopupMenuSectionHeader (juce::Graphics&, const juce::Rectangle<int>&, const juce::String&) override;
    void getIdealPopupMenuItemSize (const juce::String&, bool, int, int&, int&) override;
    void drawTooltip (juce::Graphics&, const juce::String&, int, int) override;
    juce::Rectangle<int> getTooltipBounds (const juce::String&, juce::Point<int>, juce::Rectangle<int>) override;
};
