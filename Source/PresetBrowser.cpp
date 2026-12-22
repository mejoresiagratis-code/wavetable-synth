#include "PresetBrowser.h"

namespace
{
    constexpr int rowHeight = 26, headerHeight = 30, gap = 12, minColumnWidth = 160, footerHeight = 28;
    const juce::Colour accent { 0xff42a2c8 }, ownPreset { 0xffeed95a };
}

PresetBrowser::PresetBrowser (WavetableSynthProcessor& p) : synth (p)
{
    setMouseClickGrabsKeyboardFocus (false);
    viewport.setViewedComponent (&list, false);
    viewport.setScrollBarsShown (true, false);
    addAndMakeVisible (viewport);
    refresh();
}

void PresetBrowser::refresh()
{
    auto found = library.scan();
    if (found != presets)
    {
        presets = std::move (found);
        hovered = -1;
        layout();
    }
    updateSelection();
}

void PresetBrowser::updateSelection()
{
    int now = -1;
    for (int i = 0; i < (int) presets.size() && now < 0; ++i)
        if (synth.isCurrentPreset (presets[(size_t) i])) now = i;
    if (now != selected) { selected = now; list.repaint(); }
}

void PresetBrowser::load (int index)
{
    if (! juce::isPositiveAndBelow (index, (int) presets.size())) return;
    const auto preset = presets[(size_t) index];
    if (! synth.loadPreset (preset) && onError != nullptr)
        onError ("Could not open " + preset.name);
    updateSelection();
}

void PresetBrowser::step (int direction)
{
    refresh();
    const int total = (int) presets.size();
    load (selected < 0 ? 0 : (selected + direction + total) % total);

    for (const auto& r : rows)      // que el elegido quede siempre a la vista
        if (r.index == selected)
        {
            const auto view = viewport.getViewArea();
            if (r.area.getY() < view.getY()) viewport.setViewPosition (0, juce::jmax (0, r.area.getY() - headerHeight));
            else if (r.area.getBottom() > view.getBottom()) viewport.setViewPosition (0, r.area.getBottom() - view.getHeight());
        }
}

//==============================================================================
void PresetBrowser::resized()
{
    viewport.setBounds (getLocalBounds().withTrimmedBottom (footerHeight));
    layout();
}

void PresetBrowser::layout()
{
    rows.clear();
    sections.clear();
    const int width = viewport.getMaximumVisibleWidth();
    if (width <= 0) return;

    const int columns = juce::jmax (1, (width - gap) / (minColumnWidth + gap));
    const int columnWidth = (width - gap * (columns + 1)) / columns;
    std::vector<int> bottom ((size_t) columns, gap);

    for (int i = 0; i < (int) presets.size();)
    {
        // Cada categoría va entera a la columna más corta.
        const auto column = (size_t) (std::min_element (bottom.begin(), bottom.end()) - bottom.begin());
        const int x = gap + (int) column * (columnWidth + gap), top = bottom[column];
        const auto category = presets[(size_t) i].category;

        int y = top + headerHeight;
        for (; i < (int) presets.size() && presets[(size_t) i].category == category; ++i, y += rowHeight)
            rows.push_back ({ { x, y, columnWidth, rowHeight }, i });
        sections.push_back ({ { x, top, columnWidth, y - top }, category });
        bottom[column] = y + gap;
    }

    list.setSize (width, juce::jmax (viewport.getHeight(), *std::max_element (bottom.begin(), bottom.end())));
    list.repaint();
}

int PresetBrowser::rowAt (juce::Point<int> p) const
{
    for (const auto& r : rows) if (r.area.contains (p)) return r.index;
    return -1;
}

//==============================================================================
void PresetBrowser::paint (juce::Graphics& g)
{
    g.fillAll (findColour (juce::ResizableWindow::backgroundColourId));
    auto footer = getLocalBounds().removeFromBottom (footerHeight).reduced (gap, 0);
    g.setColour (findColour (juce::Label::textColourId).withAlpha (0.65f));
    g.setFont (juce::FontOptions (13.0f));
    g.drawFittedText (dragging ? (dropCategory.isEmpty() ? "Drop to add" : "Drop to add to " + dropCategory)
                               : "Drag preset files here to add them. Yours have a yellow dot.",
                      footer, juce::Justification::centredLeft, 1);
}

void PresetBrowser::List::paint (juce::Graphics& g)
{
    const auto text = owner.findColour (juce::Label::textColourId);
    for (const auto& s : owner.sections)
    {
        if (owner.dragging && s.category == owner.dropCategory)
        {
            g.setColour (accent.withAlpha (0.25f));
            g.fillRoundedRectangle (s.area.toFloat(), 5.0f);
        }
        g.setColour (text.withAlpha (0.65f));
        g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
        g.drawText (s.category, s.area.withHeight (headerHeight).reduced (8, 0), juce::Justification::centredLeft);
    }

    g.setFont (juce::FontOptions (15.0f));
    for (const auto& r : owner.rows)
    {
        const auto& p = owner.presets[(size_t) r.index];
        const bool on = r.index == owner.selected;
        if (on || r.index == owner.hovered)
        {
            g.setColour (on ? accent : text.withAlpha (0.12f));
            g.fillRoundedRectangle (r.area.toFloat().reduced (0.0f, 1.0f), 5.0f);
        }
        auto area = r.area.reduced (8, 0);
        if (! p.isFactory())
        {
            g.setColour (ownPreset);
            g.fillEllipse (area.removeFromLeft (12).withSizeKeepingCentre (6, 6).toFloat());
        }
        g.setColour (on ? juce::Colours::black : text);
        g.drawText (p.name, area, juce::Justification::centredLeft);
    }
}

void PresetBrowser::List::mouseMove (const juce::MouseEvent& e)
{
    const int now = owner.rowAt (e.getPosition());
    if (now != owner.hovered) { owner.hovered = now; repaint(); }
}

void PresetBrowser::List::mouseExit (const juce::MouseEvent&) { owner.hovered = -1; repaint(); }

void PresetBrowser::List::mouseUp (const juce::MouseEvent& e)
{
    if (e.mouseWasClicked()) owner.load (owner.rowAt (e.getPosition()));
}

//==============================================================================
bool PresetBrowser::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (const auto& f : files) if (f.endsWithIgnoreCase (PresetLibrary::extension)) return true;
    return false;
}

juce::String PresetBrowser::categoryAt (int x, int y) const
{
    const auto p = list.getLocalPoint (this, juce::Point<int> (x, y));
    for (const auto& s : sections) if (s.area.contains (p)) return s.category;
    return {};
}

void PresetBrowser::fileDragMove (const juce::StringArray&, int x, int y)
{
    const auto category = categoryAt (x, y);
    if (! dragging || category != dropCategory) { dragging = true; dropCategory = category; repaint(); }
}

void PresetBrowser::fileDragExit (const juce::StringArray&) { dragging = false; dropCategory.clear(); repaint(); }

void PresetBrowser::filesDropped (const juce::StringArray& files, int x, int y)
{
    fileDragExit (files);
    importFiles (files, categoryAt (x, y));
}

void PresetBrowser::importFiles (const juce::StringArray& files, const juce::String& category)
{
    juce::StringArray failed;
    juce::File last;
    for (const auto& path : files)
    {
        const juce::File source (path);
        if (! source.hasFileExtension (PresetLibrary::extension)) continue;
        const auto added = library.import (source, category);
        if (added == juce::File()) failed.add (source.getFileName());
        else last = added;
    }
    refresh();
    if (last != juce::File())
        for (int i = 0; i < (int) presets.size(); ++i)
            if (presets[(size_t) i].file == last) load (i);
    if (! failed.isEmpty() && onError != nullptr)
        onError ("These files are not presets: " + failed.joinIntoString (", "));
}
