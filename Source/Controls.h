#pragma once
#include "Look.h"
#include "PluginProcessor.h"

// Piezas de la interfaz. Todas se dibujan en la base de 1280 x 800, y la ventana entera se escala.
// Cada una se entera de los cambios (del ratón, de FL Studio o de un preset) mirando sus valores
// 30 veces por segundo, solo mientras está a la vista.
class Ui;

class Live : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit Live (Ui& u) : ui (u) { setMouseClickGrabsKeyboardFocus (false); setWantsKeyboardFocus (false); }

    // Repinta si ha cambiado alguno de los valores vigilados.
    virtual void poll();

protected:
    void watch (const juce::String& id);
    void watch (std::function<double()> value) { watched.push_back ({ std::move (value), 0.0 }); }

    Ui& ui;

private:
    struct Watched { std::function<double()> read; double last; };
    std::vector<Watched> watched;
};

// Un mando que puede recibir una fuente de modulación.
struct ModTarget
{
    virtual ~ModTarget() = default;
    int modDest = 0;             // índice en la lista de destinos; 0 = ninguno
};

// Lo que comparten todas las piezas: el sintetizador, la modulación y los avisos.
class Ui
{
public:
    explicit Ui (WavetableSynthProcessor& p) : synth (p) {}

    WavetableSynthProcessor& synth;
    juce::Component* canvas = nullptr;            // los menús se abren dentro de él, sin quitar el teclado a FL Studio
    std::function<void (const juce::String&)> showMessage;
    std::function<void (int)> editWavetable;      // abre el editor con el oscilador 0 o 1
    std::function<void()> editPattern;
    int editedOscillator = 0;
    int dragSource = 0;                           // fuente que se está arrastrando
    ModTarget* dropTarget = nullptr;

    float value (const juce::String& id) const { return synth.apvts.getRawParameterValue (id)->load(); }
    int intValue (const juce::String& id) const { return juce::roundToInt (value (id)); }
    bool isOn (const juce::String& id) const { return value (id) > 0.5f; }
    juce::RangedAudioParameter& param (const juce::String& id) const;
    void set (const juce::String& id, float value) const;
    juce::StringArray choices (const juce::String& id) const;

    // Suma de las filas que van a ese destino. swings: la fuente mueve hacia los dos lados (LFO, Random).
    struct Mod { float amount = 0.0f; int source = 0; bool swings = false; };
    Mod modulation (int dest) const;
    // Dónde queda el mando, de 0 a 1, con esa modulación sumada.
    float modulatedPosition (const juce::String& id, int dest, float mod) const;
    // Dónde está sonando ahora mismo; sin notas o sin modulación, donde está el mando.
    float livePosition (const juce::String& id, int dest) const;
    int rowsUsing (int source) const;
    void assign (int source, int dest);           // crea una fila al 30 %

    juce::String tableName (int oscillator) const;
    void showTableMenu (juce::Component& near, int oscillator);
    void showMenu (juce::PopupMenu, juce::Component& near, std::function<void (int)>) const;

    static int destFor (const juce::String& paramId);
    static juce::String format (const juce::String& paramId, float value);
};

//==============================================================================
// Mando con arrastre: el giratorio y el deslizador solo cambian el dibujo y la dirección.
class ParamControl : public Live, public ModTarget
{
public:
    ParamControl (Ui&, const juce::String& id, const juce::String& label, juce::Colour);
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    const juce::String id;

protected:
    virtual float dragAmount (const juce::MouseEvent&, juce::Point<float> moved) const = 0;    // de 0 a 1
    virtual void pressed (const juce::MouseEvent&) {}
    float proportion() const { return parameter.getValue(); }
    void setProportion (float) const;
    bool isDropTarget() const { return ui.dropTarget == static_cast<const ModTarget*> (this); }

    juce::RangedAudioParameter& parameter;
    juce::String label;
    juce::Colour colour;
    bool bipolar;
    float position = 0.0f;      // sin redondear, para que los mandos de pasos no se atasquen

private:
    juce::Point<float> last;
};

class Knob : public ParamControl
{
public:
    // x, y, size: la caja del mando; el nombre y el valor van debajo.
    Knob (Ui&, const juce::String& id, const juce::String& label, juce::Colour, int size);
    void place (int x, int y) { setBounds (x + size / 2 - width / 2, y, width, size + 34); }
    void paint (juce::Graphics&) override;
private:
    float dragAmount (const juce::MouseEvent&, juce::Point<float> moved) const override { return -moved.y / 170.0f; }
    int size, width;
};

// Recorrido de la modulación, y el punto por el que va.
struct ModRange { float from = 0.0f, to = 0.0f, live = -1.0f; int source = 0; };    // de 0 a 1; live < 0: no suena
ModRange modRange (const Ui&, const juce::String& id, int dest, float position);

// El dibujo del mando, con valores de 0 a 1. zero: desde dónde se pinta el arco.
void drawKnob (juce::Graphics&, juce::Rectangle<float> box, float value, float zero, juce::Colour,
               const ModRange& = {}, bool highlighted = false, juce::Colour highlight = {});
void drawKnobText (juce::Graphics&, juce::Rectangle<float> area, const juce::String& label, const juce::String& value);

class Slider : public ParamControl
{
public:
    enum class Layout { row, stacked, bare };   // nombre a la izquierda, nombre encima, o solo la barra
    Slider (Ui&, const juce::String& id, const juce::String& label, juce::Colour, Layout);
    void paint (juce::Graphics&) override;
    void setColour (juce::Colour c) { if (c != colour) { colour = c; repaint(); } }
private:
    juce::Rectangle<float> bar() const;
    float dragAmount (const juce::MouseEvent&, juce::Point<float> moved) const override { return moved.x / bar().getWidth(); }
    void pressed (const juce::MouseEvent&) override;
    Layout layout;
};

class Toggle : public Live
{
public:
    Toggle (Ui&, const juce::String& id, const juce::String& text, juce::Colour);
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;
private:
    juce::String id, text;
    juce::Colour colour;
};

// Campo que abre un menú.
class Chooser : public Live
{
public:
    Chooser (Ui&, const juce::String& id);                                          // opciones de un mando
    Chooser (Ui&, std::function<juce::String()> text, std::function<void (Chooser&)> open);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    bool strong = false;
private:
    std::function<juce::String()> text;
    std::function<void (Chooser&)> open;
};

class Button : public Live
{
public:
    enum class Style { field, tab, segment, slot, accent, icon };
    Button (Ui&, const juce::String& text, Style, std::function<void()> onClick);
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    Button& on (std::function<bool()> isOn);
    Button& enabledWhen (std::function<bool()>);
private:
    juce::String text;
    Style style;
    std::function<void()> click;
    std::function<bool()> isOn, usable;
};

// Fuente de modulación: se pulsa para elegirla y se arrastra hasta un mando para conectarla.
class SourceChip : public Live
{
public:
    SourceChip (Ui&, int source, std::function<void()> pick = {}, std::function<bool()> isOn = {});
    void paint (juce::Graphics&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void poll() override;
    int idealWidth() const;
    juce::String name;           // el de la fuente, salvo que haga falta uno más corto
private:
    int source;
    std::function<void()> pick;
    std::function<bool()> isOn;
    int shownWidth = 0;
};

//==============================================================================
// Página: crea piezas en coordenadas de la ventana y las mantiene vivas.
class Page : public Live
{
public:
    explicit Page (Ui& u) : Live (u) { setInterceptsMouseClicks (false, true); }
    void poll() override;

protected:
    template <typename T, typename... Args>
    T& add (juce::Rectangle<int> area, Args&&... args)
    {
        auto item = std::make_unique<T> (ui, std::forward<Args> (args)...);
        auto& ref = *item;
        ref.setBounds (area - getPosition());
        addAndMakeVisible (ref);
        items.push_back (std::move (item));
        return ref;
    }
    Knob& knob (int x, int y, int size, const juce::String& id, const juce::String& label, juce::Colour);
    void segments (juce::Rectangle<int> area, const juce::String& id, std::vector<int> widths);
    // Atenúa un componente mientras un interruptor está apagado.
    void dimWhen (std::initializer_list<juce::Component*>, std::function<bool()> dim, float alpha = 0.6f);
    void showWhen (juce::Component&, std::function<bool()>);
    void head (juce::Graphics&, juce::Rectangle<int> panel, const juce::String& title, float inset = 12.0f) const;
    juce::AffineTransform toPage() const { return juce::AffineTransform::translation ((float) -getX(), (float) -getY()); }

private:
    std::vector<std::unique_ptr<Live>> items;
    std::vector<std::function<void()>> rules;
};
