#pragma once
#include "ui/Theme.h"

namespace syntri
{
    using ParamValues = std::map<juce::String, double>;

    /** Descripcion de un parametro de dialogo (deslizador, lista o casilla). */
    struct ParamSpec
    {
        juce::String id, label, unit;
        double min = 0.0, max = 1.0, def = 0.0, step = 0.0;
        double skewMid = 0.0;          // si > 0, el centro visual del deslizador
        juce::StringArray choices;     // si no esta vacio -> ComboBox (valor = indice)
        bool toggle = false;           // casilla de verificacion (0/1)
        int decimals = 2;
        bool hidden = false;           // valor gestionado por un control grafico, sin fila visible

        ParamSpec asHidden() const { auto c = *this; c.hidden = true; return c; }

        static ParamSpec slider (juce::String id, juce::String label, double mn, double mx, double def,
                                 juce::String unit = {}, double skewMid = 0.0, int decimals = 2, double step = 0.0)
        {
            ParamSpec p;
            p.id = id; p.label = label; p.min = mn; p.max = mx; p.def = def; p.unit = unit;
            p.skewMid = skewMid; p.decimals = decimals; p.step = step;
            return p;
        }
        static ParamSpec choice (juce::String id, juce::String label, juce::StringArray items, int def = 0)
        {
            ParamSpec p;
            p.id = id; p.label = label; p.choices = items; p.def = def; p.max = items.size() - 1;
            return p;
        }
        static ParamSpec check (juce::String id, juce::String label, bool def)
        {
            ParamSpec p;
            p.id = id; p.label = label; p.toggle = true; p.def = def ? 1.0 : 0.0; p.max = 1.0;
            return p;
        }
    };

    /** Preajuste de un efecto (valores parciales: el resto toma el valor por defecto). */
    struct Preset
    {
        juce::String name;
        ParamValues values;
    };

    /** Almacen de preajustes de usuario (lo provee la ventana principal). */
    struct PresetStore
    {
        std::function<std::vector<Preset>()> load;
        std::function<void (const Preset&)> save;
        std::function<void (const juce::String&)> remove;
    };

    /** Dialogo generico de proceso con preajustes, reproduccion en vivo, Bypass, Aceptar y Cancelar (estilo Cool Edit). */
    class ParamDialog : public juce::Component, private juce::Timer
    {
    public:
        struct Callbacks
        {
            std::function<void (const ParamValues&)> onApply;
            std::function<void (const ParamValues&)> onPreviewStart;   // empieza a sonar
            std::function<void (const ParamValues&)> onPreviewUpdate;  // parametros cambiados mientras suena
            std::function<void()> onPreviewStop;
            std::function<void (bool)> onBypass;
            std::function<void (const ParamValues&)> onChange;
        };

        ParamDialog (const std::vector<ParamSpec>& specs, const ParamValues& initial, Callbacks cb,
                     std::unique_ptr<juce::Component> extra = nullptr, int extraHeight = 0, bool showPreview = true);
        /** El primer cambio de un parametro empieza a sonar (escucha en tiempo real). */
        void setAutoPreview (bool on) { autoPreview = on; }
        ~ParamDialog() override;

        ParamValues getValues() const;
        double get (const juce::String& id) const;
        void setValue (const juce::String& id, double v, bool notify = true);
        juce::Component* getExtra() const noexcept { return extra.get(); }
        void setExtraLeft (bool b) { extraLeft = b; updateSize(); }
        void setExtra (std::unique_ptr<juce::Component> c, int height, bool left)
        {
            extra = std::move (c);
            extraH = height;
            extraLeft = left;
            if (extra != nullptr)
                addAndMakeVisible (*extra);
            updateSize();
            resized();
        }
        void updateSize();
        void setPresets (std::vector<Preset> factory, PresetStore store);
        void applyPreset (const ParamValues&);
        bool keyPressed (const juce::KeyPress&) override;

        /** Abre el dialogo como ventana modal asincrona. */
        static void launch (juce::Component* parent, const juce::String& title, std::unique_ptr<ParamDialog> dlg);

        void resized() override;
        void paint (juce::Graphics&) override;
        void notifyChanged();

    private:
        struct Row
        {
            ParamSpec spec;
            std::unique_ptr<juce::Label> label;
            std::unique_ptr<juce::Slider> slider;
            std::unique_ptr<juce::ComboBox> combo;
            std::unique_ptr<juce::ToggleButton> toggle;
        };
        std::vector<std::unique_ptr<Row>> rows;
        std::unique_ptr<juce::Component> extra;
        int extraH = 0;
        bool extraLeft = false;
        Callbacks callbacks;
        juce::TextButton okBtn { "Aceptar" }, cancelBtn { "Cancelar" }, previewBtn, resetBtn { "Por defecto" };
        juce::ToggleButton bypassBtn { "Bypass (original)" };
        juce::Label presetLabel { {}, "Preajuste:" };
        juce::ComboBox presetBox;
        juce::TextButton savePresetBtn { "Guardar..." }, deletePresetBtn { "Borrar" };
        std::vector<Preset> factoryPresets, userPresets;
        PresetStore presetStore;
        bool hasPresets = false;
        bool previewing = false;
        int rowH = 30;

        void close();
        void timerCallback() override;
        void refreshPresetBox (const juce::String& select = {});
        void setPreviewing (bool);
        Row* find (const juce::String& id) const;
        bool autoPreview = true;
    };
}
