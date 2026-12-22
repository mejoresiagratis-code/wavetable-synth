// Pruebas de la ventana: se usa el ratón como lo haría una persona, sobre las medidas de la maqueta.
#include "../Source/PluginEditor.h"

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
