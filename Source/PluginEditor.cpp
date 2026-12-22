#include "PluginEditor.h"

using namespace look;
using juce::Justification;

// Barra de arriba: logo, pantallas, presets y volumen.
struct WavetableSynthEditor::Header : Page
{
    Header (WavetableSynthEditor& e, Ui& u) : Page (u), owner (e)
    {
        setBounds (0, 0, baseWidth, 54);
        using Style = Button::Style;
        struct Tab { const char* name; int x, w; };
        const Tab tabs[] { { "Sound", 168, 62 }, { "Effects", 232, 65 }, { "Matrix", 299, 60 }, { "Patterns", 362, 75 }, { "Wavetables", 438, 95 } };
        for (int i = 0; i < 5; ++i)
            add<Button> ({ tabs[i].x, 13, tabs[i].w, 34 }, tabs[i].name, Style::tab, [this, i] { owner.showScreen ((Screen) i); })
                .on ([this, i] { return owner.screen == (Screen) i && ! owner.browser.isVisible(); });

        add<Button> ({ 547, 13, 34, 34 }, "<", Style::icon, [this] { owner.browser.step (-1); }).setTooltip ("Previous preset");
        add<Button> ({ 863, 13, 34, 34 }, ">", Style::icon, [this] { owner.browser.step (1); }).setTooltip ("Next preset");
        auto& name = add<Chooser> ({ 585, 13, 273, 34 }, [this] { return owner.synth.getPresetName(); }, [this] (Chooser&) { owner.showBrowser (! owner.browser.isVisible()); });
        name.strong = true;
        name.setTooltip ("Show or hide the preset list");
        add<Button> ({ 901, 13, 50, 34 }, "Save", Style::field, [this] { owner.save(); }).setTooltip ("Save this sound. The folder you choose is its category");
        add<Button> ({ 954, 13, 44, 34 }, "Add", Style::field, [this] { owner.add(); }).setTooltip ("Add preset files");
        add<Button> ({ 1003, 13, 58, 34 }, "Folder", Style::field, [this] { owner.library.createFolders(); PresetLibrary::defaultFolder().startAsProcess(); })
            .setTooltip ("Open the presets folder");
        add<Slider> ({ 1066, 13, 214, 34 }, "gain", "Volume", ink, Slider::Layout::row);
        watch ([this] { return (double) owner.synth.getPresetCategory().hashCode(); });
    }

    void paint (juce::Graphics& g) override
    {
        // Logo
        const auto at = juce::AffineTransform::translation (12.0f, 13.0f);
        g.setColour (coral);
        g.fillEllipse (12.0f, 13.0f, 34.0f, 34.0f);
        for (auto [d, c] : { std::pair { "M0.6 21C6 12 11 12 17 18.5C23 25 28 25 33.4 14.5A17 17 0 0 1 0.6 21Z", ink },
                             { "M3 26.4C8 20.5 12 21 17 25C22 29 26 29.5 31.8 24.3A17 17 0 0 1 3 26.4Z", background } })
        {
            g.setColour (c);
            g.fillPath (juce::Drawable::parseSVGPath (d), at);
        }
        text (g, "marea", { 56.0f, 12.0f, 110.0f, 34.0f }, 24.0f, ink, Justification::centredLeft, look::Weight::logo);
    }
    void paintOverChildren (juce::Graphics& g) override
    {
        text (g, owner.synth.getPresetCategory(), { 700.0f, 13.0f, 128.0f, 34.0f }, 13.0f, mute, Justification::centredRight);
    }
    WavetableSynthEditor& owner;
};

//==============================================================================
WavetableSynthEditor::WavetableSynthEditor (WavetableSynthProcessor& p)
    : AudioProcessorEditor (p), synth (p), ui (p), browser (p)
{
    setLookAndFeel (&lookAndFeel);
    ui.canvas = &canvas;
    ui.showMessage = [this] (const juce::String& m) { showMessage (m); };
    ui.editWavetable = [this] (int osc) { ui.editedOscillator = osc; showScreen (Screen::wavetables); };
    ui.editPattern = [this] { showScreen (Screen::patterns); };
    browser.onError = [this] (const juce::String& m) { showMessage (m); };

    addAndMakeVisible (canvas);
    canvas.setBounds (0, 0, baseWidth, baseHeight);
    screens.push_back (pages::sound (ui));
    screens.push_back (pages::effects (ui));
    screens.push_back (pages::matrix (ui));
    screens.push_back (pages::patterns (ui));
    screens.push_back (pages::wavetables (ui));
    for (auto& s : screens) canvas.addChildComponent (*s);
    keyboard = pages::keyboard (ui);
    canvas.addAndMakeVisible (*keyboard);
    header = std::make_unique<Header> (*this, ui);
    canvas.addAndMakeVisible (*header);
    canvas.addChildComponent (browser);
    browser.setBounds (12, 54, 1256, 632);

    showScreen (Screen::sound);
    startTimerHz (30);

    setResizable (true, true);
    setResizeLimits (800, 500, 2560, 1600);
    getConstrainer()->setFixedAspectRatio ((double) baseWidth / baseHeight);

    // La primera vez, un tamaño que quepa con holgura en la pantalla.
    int width = synth.windowWidth;
    if (width <= 0)
    {
        width = baseWidth;
        if (const auto* display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
            width = juce::jmin (width, (int) (display->userArea.getWidth() * 0.85), (int) (display->userArea.getHeight() * 0.8 * baseWidth / baseHeight));
    }
    width = juce::jlimit (800, 2560, width);
    ready = true;
    setSize (width, juce::roundToInt ((double) width * baseHeight / baseWidth));
}

WavetableSynthEditor::~WavetableSynthEditor()
{
    stopTimer();
    juce::PopupMenu::dismissAllActiveMenus();
    setLookAndFeel (nullptr);
}

void WavetableSynthEditor::paint (juce::Graphics& g) { g.fillAll (background); }

void WavetableSynthEditor::resized()
{
    canvas.setTransform (juce::AffineTransform::scale ((float) getWidth() / (float) baseWidth, (float) getHeight() / (float) baseHeight));
    if (ready) synth.windowWidth = getWidth();
}

void WavetableSynthEditor::showScreen (Screen s)
{
    screen = s;
    browser.setVisible (false);
    for (size_t i = 0; i < screens.size(); ++i) screens[i]->setVisible (i == (size_t) s);
    timerCallback();
}

void WavetableSynthEditor::showBrowser (bool shouldShow)
{
    if (shouldShow) browser.refresh();
    browser.setVisible (shouldShow);
    screens[(size_t) screen]->setVisible (! shouldShow);
    timerCallback();
}

void WavetableSynthEditor::timerCallback()
{
    if (header == nullptr) return;
    header->poll();
    keyboard->poll();
    if (browser.isVisible())
    {
        browser.updateSelection();
        if (++ticks % 60 == 0) browser.refresh();   // cada 2 s, por si se han copiado archivos a la carpeta
    }
    else screens[(size_t) screen]->poll();

    if (messageUntil != 0 && juce::Time::getMillisecondCounter() > messageUntil)
    {
        messageUntil = 0;
        canvas.repaint();
    }
}

void WavetableSynthEditor::showMessage (const juce::String& m)
{
    message = m;
    messageUntil = juce::Time::getMillisecondCounter() + 3500;
    canvas.repaint();
}

void WavetableSynthEditor::Canvas::paintOverChildren (juce::Graphics& g)
{
    auto pill = [&g] (const juce::String& s, juce::Rectangle<float> r, juce::Colour fill)
    {
        g.setColour (fill);
        g.fillRoundedRectangle (r, 5.0f);
        text (g, s, r, 13.0f, background, Justification::centred, look::Weight::semibold);
    };
    if (owner.messageUntil != 0)
    {
        const float w = juce::GlyphArrangement::getStringWidth (font (13.0f, look::Weight::semibold), owner.message) + 36.0f;
        pill (owner.message, juce::Rectangle<float> (w, 36.0f).withCentre ({ baseWidth * 0.5f, 652.0f }), yellow);
    }
    if (owner.ui.dragSource != 0)
    {
        const auto name = WavetableSynthProcessor::modSourceNames()[owner.ui.dragSource];
        const float w = juce::GlyphArrangement::getStringWidth (font (13.0f, look::Weight::semibold), name) + 20.0f;
        const auto mouse = getMouseXYRelative().toFloat();
        pill (name, { mouse.x + 12.0f, mouse.y + 8.0f, w, 24.0f }, look::source (owner.ui.dragSource));
    }
}

//==============================================================================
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
                                  showMessage ("Could not save the preset");
                              browser.refresh();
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
