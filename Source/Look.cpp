#include "Look.h"
#include <BinaryData.h>

namespace
{
    juce::Typeface::Ptr typeface (look::Weight weight)
    {
        // Compartidas entre ventanas, y liberadas con la última.
        struct Faces
        {
            juce::Typeface::Ptr medium = juce::Typeface::createSystemTypefaceFor (BinaryData::ArchivoMedium_ttf, BinaryData::ArchivoMedium_ttfSize),
                                semibold = juce::Typeface::createSystemTypefaceFor (BinaryData::ArchivoSemiBold_ttf, BinaryData::ArchivoSemiBold_ttfSize),
                                logo = juce::Typeface::createSystemTypefaceFor (BinaryData::ArchivoLogo_ttf, BinaryData::ArchivoLogo_ttfSize);
        };
        static juce::SharedResourcePointer<Faces> faces;
        return weight == look::Weight::logo ? faces->logo : weight == look::Weight::semibold ? faces->semibold : faces->medium;
    }
}

juce::Colour look::source (int s)
{
    switch (s)
    {
        case 0:  return mute;
        case 1:  return ink;
        case 2:  return yellow;
        case 3:  return green;
        case 4:  return violet;
        default: return pink;
    }
}

juce::Font look::font (float size, Weight weight)
{
    // Las medidas de la maqueta son en píxeles por cuadratín, no de altura total.
    return juce::Font (juce::FontOptions (typeface (weight)).withPointHeight (size));
}

void look::text (juce::Graphics& g, const juce::String& s, juce::Rectangle<float> area, float size, juce::Colour c,
                 juce::Justification j, Weight weight)
{
    g.setColour (c);
    g.setFont (font (size, weight));
    g.drawText (s, area, j, true);
}

void look::panelBox (juce::Graphics& g, juce::Rectangle<float> r)
{
    g.setColour (panel);
    g.fillRoundedRectangle (r, 5.0f);
}

juce::Path look::arc (juce::Rectangle<float> box, float radius, float from, float to)
{
    if (to < from) std::swap (from, to);
    juce::Path p;
    if (to - from < 0.004f) return p;
    const float r = radius * box.getWidth() / 48.0f;
    auto angle = [] (float n) { return juce::degreesToRadians (-135.0f + 270.0f * n); };
    p.addCentredArc (box.getCentreX(), box.getCentreY(), r, r, 0.0f, angle (from), angle (to), true);
    return p;
}

//==============================================================================
PluginLook::PluginLook()
{
    setColour (juce::PopupMenu::backgroundColourId, look::field);
    setColour (juce::PopupMenu::textColourId, look::ink);
    setColour (juce::ScrollBar::thumbColourId, look::track);
    setColour (juce::ResizableWindow::backgroundColourId, look::background);
}

juce::Typeface::Ptr PluginLook::getTypefaceForFont (const juce::Font& f)
{
    if (f.getTypefaceName() == juce::Font::getDefaultSansSerifFontName())
        return typeface (f.isBold() ? look::Weight::semibold : look::Weight::medium);
    return LookAndFeel_V4::getTypefaceForFont (f);
}

void PluginLook::drawPopupMenuBackground (juce::Graphics& g, int w, int h)
{
    g.fillAll (look::field);
    g.setColour (look::track);
    g.drawRect (0, 0, w, h);
}

void PluginLook::drawPopupMenuItem (juce::Graphics& g, const juce::Rectangle<int>& area, bool isSeparator, bool isActive,
                                    bool isHighlighted, bool isTicked, bool, const juce::String& text, const juce::String&,
                                    const juce::Drawable*, const juce::Colour*)
{
    const auto r = area.toFloat();
    if (isSeparator)
    {
        g.setColour (look::track);
        g.fillRect (r.reduced (8.0f, 0.0f).withSizeKeepingCentre (r.getWidth() - 16.0f, 1.0f));
        return;
    }
    if (isHighlighted && isActive)
    {
        g.setColour (look::ink);
        g.fillRect (r.reduced (1.0f, 0.0f));
    }
    const auto colour = isHighlighted && isActive ? look::background : isTicked ? look::coral : look::ink;
    look::text (g, text, r.reduced (12.0f, 0.0f), 14.0f, colour.withMultipliedAlpha (isActive ? 1.0f : 0.45f),
                juce::Justification::centredLeft, isTicked ? look::Weight::semibold : look::Weight::medium);
}

void PluginLook::drawPopupMenuSectionHeader (juce::Graphics& g, const juce::Rectangle<int>& area, const juce::String& name)
{
    look::text (g, name, area.toFloat().reduced (12.0f, 0.0f), 12.0f, look::mute);
}

void PluginLook::getIdealPopupMenuItemSize (const juce::String& text, bool isSeparator, int, int& w, int& h)
{
    w = juce::GlyphArrangement::getStringWidthInt (look::font (14.0f, look::Weight::semibold), text) + 30;
    h = isSeparator ? 9 : 26;
}

void PluginLook::drawTooltip (juce::Graphics& g, const juce::String& text, int w, int h)
{
    g.fillAll (look::ink);
    look::text (g, text, juce::Rectangle<int> (w, h).toFloat(), 13.0f, look::background, juce::Justification::centred);
}

juce::Rectangle<int> PluginLook::getTooltipBounds (const juce::String& text, juce::Point<int> p, juce::Rectangle<int> parent)
{
    const int w = juce::GlyphArrangement::getStringWidthInt (look::font (13.0f), text) + 20, h = 26;
    return juce::Rectangle<int> (p.x > parent.getCentreX() ? p.x - w : p.x, p.y > parent.getCentreY() ? p.y - h - 6 : p.y + 20, w, h).constrainedWithin (parent);
}
