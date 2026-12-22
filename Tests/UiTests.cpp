// Pruebas de la ventana: se usa el ratón como lo haría una persona, sobre las medidas de la maqueta.
#include "../Source/PluginEditor.h"
#include "../Source/FactoryPresets.h"

using Screen = WavetableSynthEditor::Screen;

namespace
{
    struct Mouse
    {
        juce::Component& canvas;
        static juce::MouseEvent event (juce::Component& target, juce::Point<float> at, juce::Point<float> down, bool dragged, int clicks = 1)
        {
            const auto now = juce::Time::getCurrentTime();
            return { juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys::leftButtonModifier,
                     1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &target, &target, now, down, now, clicks, dragged };
        }
        juce::Component* drag (juce::Point<float> from, juce::Point<float> to, int moves = 8) const
        {
            auto* c = canvas.getComponentAt (from);
            if (c == nullptr) return nullptr;
            const auto a = c->getLocalPoint (&canvas, from), b = c->getLocalPoint (&canvas, to);
            c->mouseDown (event (*c, a, a, false));
            for (int i = 1; i <= moves && a != b; ++i) c->mouseDrag (event (*c, a + (b - a) * ((float) i / (float) moves), a, true));
            c->mouseUp (event (*c, b, a, a != b));
            return c;
        }
        void click (float x, float y) const { drag ({ x, y }, { x, y }); }
    };
}

void testUi (WavetableSynthProcessor& p, WavetableSynthEditor& editor, void (*check) (bool, const juce::String&))
{
    auto value = [&p] (const char* id) { return p.apvts.getRawParameterValue (id)->load(); };
    auto update = [&editor] { for (int i = 0; i < 3; ++i) editor.timerCallback(); };
    p.loadPreset ({ "Basic", "Init", 0, {} });
    editor.setSize (1600, 1000);      // con la ventana ampliada, las medidas de la base siguen valiendo
    Mouse mouse { *editor.getChildComponent (0) };
    editor.showScreen (Screen::sound);
    update();

    bool focus = false;
    std::function<void (juce::Component&)> visit = [&] (juce::Component& c) { focus = focus || c.getWantsKeyboardFocus(); for (auto* child : c.getChildren()) visit (*child); };
    visit (editor);
    check (! focus, "Nada en la ventana le quita el teclado a FL Studio");

    mouse.drag ({ 293, 314 }, { 293, 144 });              // Unison: 170 píxeles son todo el recorrido
    check (value ("a_unison") == 16.0f, "Arrastrar un mando lo mueve");
    mouse.drag ({ 293, 314 }, { 293, 324 }, 40);
    check (value ("a_unison") == 15.0f, "Un arrastre lento tambien cuenta en un mando de pasos");
    mouse.drag ({ 350, 277 }, { 330, 277 });
    check (value ("position") > 0.2f && value ("position") < 0.7f, "El deslizador va a donde se pulsa");

    mouse.click (120, 395);  update();                    // Env 2
    mouse.drag ({ 79, 534 }, { 79, 464 }); update();
    check (value ("e2_attack") > 0.05f && value ("attack") < 0.01f, "La pestana Env 2 cambia los mandos");

    // LFO 1 (470, 395) hasta Pan de A (462, 314)
    mouse.drag ({ 480, 395 }, { 462, 314 });
    check (value ("m1_src") == 3.0f && value ("m1_dst") == 8.0f && std::abs (value ("m1_amt") - 0.3f) < 0.001f, "Arrastrar LFO 1 a Pan crea la modulacion");
    mouse.drag ({ 480, 395 }, { 462, 314 });
    check (value ("m2_src") == 0.0f, "Repetirlo no la duplica");
    mouse.drag ({ 480, 395 }, { 500, 640 });
    check (value ("m2_src") == 0.0f, "Soltar fuera de un mando no hace nada");
    for (int i = 2; i <= 8; ++i)
    {
        auto set = [&] (const char* what, float v) { auto* q = p.apvts.getParameter ("m" + juce::String (i) + "_" + what); q->setValueNotifyingHost (q->convertTo0to1 (v)); };
        set ("src", 5.0f); set ("dst", 1.0f);
    }
    mouse.drag ({ 480, 395 }, { 519, 314 });
    check (value ("m8_src") == 5.0f && value ("m1_dst") == 8.0f, "Con la matriz llena no borra ninguna fila");

    mouse.click (1242, 71);
    mouse.drag ({ 1100, 170 }, { 1120, 120 });
    check (value ("f_on") == 1.0f && value ("f_cutoff") > 300.0f && value ("f_cutoff") < 2000.0f && value ("f_reso") > 0.3f, "El filtro se mueve arrastrando su curva");
    mouse.click (1234, 429);
    check (value ("mode") == 2.0f, "Elegir Legato");

    // Teclado de la ventana
    p.setPlayConfigDetails (0, 2, 48000.0, 256); p.prepareToPlay (48000.0, 256);
    auto* keys = mouse.canvas.getComponentAt (juce::Point<float> (600.0f, 770.0f));
    const auto at = keys->getLocalPoint (&mouse.canvas, juce::Point<float> (600.0f, 770.0f));
    keys->mouseDown (Mouse::event (*keys, at, at, false));
    juce::AudioBuffer<float> audio (2, 256);
    float peak = 0.0f;
    for (int i = 0; i < 40; ++i) { juce::MidiBuffer m; p.processBlock (audio, m); peak = juce::jmax (peak, audio.getMagnitude (0, 256)); }
    keys->mouseUp (Mouse::event (*keys, at, at, false));
    check (peak > 0.01f, "El teclado de la ventana suena");

    // Lo modulado se ve moverse mientras suena, y se para al soltar.
    {
        p.loadPreset ({ "Basic", "Init", 0, {} });
        mouse.drag ({ 480, 395 }, { 462, 314 });          // LFO 1 a Pan
        mouse.drag ({ 480, 395 }, { 350, 277 });          // y a Position
        p.apvts.getParameter ("position")->setValueNotifyingHost (0.5f);
        const juce::Rectangle<float> wave { 146, 88, 407, 172 }, slider { 146, 260, 407, 34 }, pan { 440, 294, 44, 44 }, lfo { 433, 412, 415, 98 };
        auto picture = [&] (juce::Rectangle<float> area)
        {
            update();
            return editor.createComponentSnapshot ((area * 1.25f).toNearestInt());
        };
        auto differ = [] (const juce::Image& x, const juce::Image& y)
        {
            for (int j = 0; j < x.getHeight(); ++j) for (int i = 0; i < x.getWidth(); ++i) if (x.getPixelAt (i, j) != y.getPixelAt (i, j)) return true;
            return false;
        };
        auto play = [&] (int blocks, const juce::MidiMessage* message)
        {
            for (int i = 0; i < blocks; ++i) { juce::MidiBuffer m; if (i == 0 && message != nullptr) m.addEvent (*message, 0); p.processBlock (audio, m); }
        };
        const auto on = juce::MidiMessage::noteOn (1, 60, 0.9f), off = juce::MidiMessage::noteOff (1, 60);
        for (auto [area, name] : { std::pair { wave, "la onda" }, { slider, "Position" }, { pan, "el mando Pan" }, { lfo, "el dibujo del LFO" } })
        {
            const auto still = picture (area);
            play (20, &on);  const auto first = picture (area);
            play (24, nullptr); const auto second = picture (area);
            play (400, &off); const auto after = picture (area);
            check (differ (first, second) && differ (still, first) && ! differ (still, after), juce::String ("Con una nota, el LFO mueve ") + name + " en pantalla, y al soltar vuelve");
        }
        auto set = [&] (const char* id, float v) { auto* q = p.apvts.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (v)); };
        const auto slow = picture (lfo);
        set ("l1_rate", 6.0f);
        check (differ (slow, picture (lfo)), "El dibujo del LFO cambia con su velocidad");

        // Al pasar de un preset a otro, la ventana queda igual que una recién abierta.
        int stale = 0, sameLfo = 0;
        juce::Image last;
        const auto& list = factoryPresets();
        for (int i = 0; i < (int) list.size(); ++i)
        {
            p.loadPreset ({ list[(size_t) i].category, list[(size_t) i].name, i, {} });
            const auto shown = picture ({ 0, 54, 1280, 575 });
            WavetableSynthEditor fresh (p);
            fresh.setSize (1600, 1000);
            fresh.timerCallback();
            Mouse { *fresh.getChildComponent (0) }.click (120, 395);      // Env 2, como en la otra
            fresh.timerCallback();
            stale += differ (shown, fresh.createComponentSnapshot ((juce::Rectangle<float> (0, 54, 1280, 575) * 1.25f).toNearestInt())) ? 1 : 0;
            const auto now = picture (lfo);
            sameLfo += last.isValid() && ! differ (last, now) ? 1 : 0;
            last = now;
        }
        check (stale == 0, "Al cambiar de preset se actualiza todo el dibujo, " + juce::String (stale) + " sin actualizar");
        std::cout << "INFO   Presets seguidos con el mismo dibujo de LFO 1: " << sameLfo << " de " << list.size() << std::endl;
        p.loadPreset ({ "Basic", "Init", 0, {} });
    }

    // Patrones
    editor.showScreen (Screen::patterns); update();
    mouse.click (267 + 38, 77);                           // patrón 2
    mouse.drag ({ 70 + 60.5f * 1.5f, 116 + 159 - 6.1f * 7 }, { 70 + 60.5f * 3.5f, 116 + 159 - 6.1f * 7 }, 1);
    auto bank = p.getPatterns();
    check (value ("pt_slot") == 2.0f && bank[1].step[1].on && bank[1].step[1].pitch == 7 && bank[1].step[2].pitch == 7 && bank[1].step[3].pitch == 7
           && bank[0] == pattern::defaultBank()[0], "Dibujar notas en el patron 2, sin saltarse pasos");
    mouse.click (70 + 30, 454);
    check (! p.getPatterns()[1].step[0].on, "Apagar un paso");
    mouse.click (1005, 77); mouse.click (267 + 76, 77); mouse.click (1074, 77);
    check (p.getPatterns()[2] == p.getPatterns()[1], "Copiar un patron y pegarlo en otro");
    mouse.click (1112, 479); update();
    check (value ("pt_mode") == 0.0f && value ("pt_dir") == 0.0f, "Elegir Up pasa a modo Arp");
    bank = p.getPatterns();
    mouse.click (300, 200);
    check (p.getPatterns() == bank, "En modo Arp la rejilla no se edita");

    // Editor de ondas
    editor.showScreen (Screen::wavetables); update();
    const float factory = p.getBank().frame (0, 0, 0)[512];
    mouse.drag ({ 200, 200 }, { 600, 200 }, 3); update();
    const auto drawn = p.getUserTable (0);
    check (drawn != nullptr && value ("table") == (float) WavetableSynthProcessor::userTableIndex && drawn->name == "Basic Morph edit"
           && std::abs (drawn->wave.shape (0)[900] - drawn->wave.shape (0)[600]) < 0.01f && drawn->wave.shape (0)[900] > 0.5f
           && p.getBank().frame (0, 0, 0)[512] == factory, "Dibujar una onda hace una copia y no toca la de fabrica");
    mouse.click (1029, 77); update();
    check (std::abs (p.getUserTable (0)->wave.shape (0)[512] - factory) < 0.001f, "Undo recupera la onda");
    mouse.click (500, 77); update();                      // Saw
    mouse.drag ({ 850.0f + 6.0f + 12.75f * 2.4f, 440 }, { 850.0f + 6.0f + 12.75f * 2.4f, 200 }); update();
    const auto& s = p.getUserTable (0)->wave.shape (0);
    double re = 0, im = 0;
    for (size_t i = 0; i < s.size(); ++i) { const double a = juce::MathConstants<double>::twoPi * 3.0 * (double) i / 2048.0; re += s[i] * std::cos (a) / 1024.0; im += s[i] * std::sin (a) / 1024.0; }
    const double wanted = std::pow ((138 + 316 - 200) / 292.0, 2.0) * 0.99;
    check (std::abs (std::hypot (re, im) - wanted) < 0.01, "Arrastrar una barra fija ese armonico, " + juce::String (std::hypot (re, im), 3) + " de " + juce::String (wanted, 3));

    // Menús dentro de la propia ventana
    editor.showScreen (Screen::sound); update();
    const int before = mouse.canvas.getNumChildComponents();
    mouse.click (330, 71);
    check (mouse.canvas.getNumChildComponents() == before + 1, "Los menus se abren dentro de la ventana");
    if (const auto folder = juce::SystemStats::getEnvironmentVariable ("UI_PICTURES", {}); folder.isNotEmpty())
    {
        const auto file = juce::File (folder).getChildFile ("menu.png");
        file.deleteFile();
        juce::FileOutputStream out (file);
        juce::PNGImageFormat().writeImageToStream (editor.createComponentSnapshot (editor.getLocalBounds()), out);
    }
    juce::PopupMenu::dismissAllActiveMenus();

    const auto start = juce::Time::getMillisecondCounterHiRes();
    for (int i = 0; i < 10; ++i) editor.createComponentSnapshot (editor.getLocalBounds());
    std::cout << "INFO   Dibujar la ventana entera: " << juce::String ((juce::Time::getMillisecondCounterHiRes() - start) / 10.0, 1) << " ms" << std::endl;

    // Todas las pantallas aguantan cualquier valor de los mandos.
    juce::Random random (11);
    for (int round = 0; round < 12; ++round)
    {
        for (auto* q : p.getParameters()) q->setValueNotifyingHost (round == 0 ? 0.0f : round == 1 ? 1.0f : random.nextFloat());
        editor.showScreen ((Screen) (round % 5));
        editor.setSize (round % 2 == 0 ? 800 : 1280, round % 2 == 0 ? 500 : 800);
        update();
        editor.createComponentSnapshot (editor.getLocalBounds());
    }
    check (true, "Todas las pantallas se dibujan con valores al azar");
    p.loadPreset ({ "Basic", "Init", 0, {} });
}
