#include "ui/SynthEditor.h"
#include "ui/InAppWindow.h"
#include "ui/ToolWindow.h"
#include "seq/Synth.h"

namespace syntri
{
using namespace juce;

namespace
{
    bool nameIs (const String& n, std::initializer_list<const char*> words)
    {
        const auto l = n.toLowerCase();
        for (auto* w : words) if (l == w || l.startsWith (String (w) + " ")) return true;
        return false;
    }
    String shortLabel (const String& name)
    {
        // etiquetas tipo serigrafia: sin parentesis y abreviando palabras largas
        auto s = name.upToFirstOccurrenceOf ("(", false, false).trim().toUpperCase();
        if (s.isEmpty()) s = name.toUpperCase();
        if (s.length() <= 12) return s;
        StringArray words = StringArray::fromTokens (s, " ", "");
        words.removeString ("DE"); words.removeString ("LA"); words.removeString ("DEL"); words.removeString ("EL");
        for (auto& w : words) if (w.length() > 7) w = w.substring (0, 6) + ".";
        return words.joinIntoString (" ");
    }
    bool isEnvelopeStage (const String& name)
    {
        const auto l = name.toLowerCase().trim();
        for (auto* st : { "ataque", "attack", "caida", "decai", "decay", "sosten", "sustain", "liber", "relaj", "release", "hold", "mantener" })
            if (l.startsWith (st)) return ! l.contains (" al ") && ! l.contains ("acento");
        return l == "a" || l == "d" || l == "s" || l == "r";
    }
}

namespace
{
    SynthEditor::Model modelFor (seq::ParamInstrument* s)
    {
        SynthEditor::Model m;
        m.typeId = s->getTypeId();
        m.typeName = s->getTypeName();
        m.params = s->getParamInfo();
        m.get = [s] (int i) { return s->get (i); };
        m.set = [s] (int i, float v) { s->set (i, v); };
        m.presets = [s] { std::vector<String> v; for (auto& p : s->allPresets()) v.push_back (p.name); return v; };
        m.applyPreset = [s] (const String& n) { s->applyPreset (n); };
        m.presetName = [s] { return s->presetName; };
        m.init = [s] { s->resetToDefaults(); s->presetName = "Init"; };
        m.savePreset = [s] (const String& n) { return s->saveUserPreset (n); };
        m.deletePreset = [s] (const String& n) { s->deleteUserPreset (n); s->presetName = n.substring (seq::ParamInstrument::userPrefix().length()); };
        m.isUserPreset = [] (const String& n) { return seq::ParamInstrument::isUserPreset (n); };
        m.identity = s;
        return m;
    }
}

SynthEditor::SynthEditor (seq::SequencerEngine& e, int ch)
    : SynthEditor (&e, ch, modelFor (dynamic_cast<seq::ParamInstrument*> (e.getInstrument (ch))))
{
}

SynthEditor* SynthEditor::forInstrument (seq::ParamInstrument& s, std::function<void (int, int)> playNote)
{
    auto m = modelFor (&s);
    m.playNote = std::move (playNote);
    return new SynthEditor (nullptr, seq::SequencerEngine::maxChannels, std::move (m));
}

void SynthEditor::key (int note, int velocity)
{
    if (model.playNote) { model.playNote (note, velocity); return; }
    if (engine == nullptr) return;
    engine->selectedChannel = channel;
    engine->keyInput (note, velocity);
}

bool SynthEditor::sequencerPlaying() const { return engine != nullptr && engine->isPlaying(); }

SynthEditor* SynthEditor::forSubSynth (seq::SequencerEngine& e, int ch, seq::SubSynth& sub)
{
    // el sinte clasico expone sus parametros como una lista para el mismo panel
    Model m;
    m.typeId = "analog";
    m.typeName = "Sintetizador analogico";
    auto P = [] (const char* id, const char* name, float mn, float mx, float def, const char* unit, const char* group, StringArray ch = {}) {
        seq::SynthParamInfo p; p.id = id; p.name = name; p.min = mn; p.max = mx; p.def = def; p.unit = unit; p.group = group; p.choices = ch;
        p.decimals = (mx - mn) > 50 ? 0 : 2;
        return p;
    };
    const StringArray waves { "Seno", "Sierra", "Cuadrada", "Triangulo", "Ruido" };
    m.params = {
        P ("wave1", "Forma", 0, 4, 1, "", "OSC 1", waves),
        P ("wave2", "Forma", 0, 4, 2, "", "OSC 2", waves), P ("octave2", "Octava", -2, 2, 0, "", "OSC 2"), P ("detune2", "Desafinacion", -50, 50, 7, "ct", "OSC 2"),
        P ("mix2", "Mezcla", 0, 1, 0.5f, "", "OSC 2"),
        P ("cutoff", "Corte", 20, 18000, 2500, "Hz", "Filtro"), P ("resonance", "Resonancia", 0, 1, 0.2f, "", "Filtro"),
        P ("filterEnvAmt", "Envolvente", 0, 1, 0.5f, "", "Filtro"), P ("keyTrack", "Teclado", 0, 1, 0.3f, "", "Filtro"), P ("drive", "Saturacion", 0, 1, 0, "", "Filtro"),
        P ("fAttack", "Ataque", 0.001f, 5, 0.005f, "s", "Env. filtro"), P ("fDecay", "Caida", 0.001f, 5, 0.25f, "s", "Env. filtro"),
        P ("fSustain", "Sostenido", 0, 1, 0.3f, "", "Env. filtro"), P ("fRelease", "Liberacion", 0.001f, 5, 0.3f, "s", "Env. filtro"),
        P ("attack", "Ataque", 0.001f, 5, 0.005f, "s", "Env. volumen"), P ("decay", "Caida", 0.001f, 5, 0.3f, "s", "Env. volumen"),
        P ("sustain", "Sostenido", 0, 1, 0.7f, "", "Env. volumen"), P ("release", "Liberacion", 0.001f, 5, 0.3f, "s", "Env. volumen"),
        P ("lfoRate", "Velocidad", 0.05f, 20, 5, "Hz", "LFO"), P ("lfoPitch", "-> Tono", 0, 1, 0, "", "LFO"), P ("lfoFilter", "-> Filtro", 0, 1, 0, "", "LFO"),
        P ("mono", "Mono", 0, 1, 0, "", "Salida", { "Poli", "Mono" }), P ("glide", "Portamento", 0, 1, 0, "s", "Salida"), P ("level", "Volumen", 0, 1, 0.6f, "", "Salida"),
    };
    for (auto& p : m.params)
        if (p.id == "cutoff") p.skewMid = 1200; else if (p.unit == "s") p.skewMid = 0.4f; else if (p.id == "lfoRate") p.skewMid = 3;
    auto* s = &sub;
    auto field = [] (seq::SynthParams& p, int i) -> float* {
        float* f[] = { nullptr, nullptr, nullptr, &p.detune2, &p.mix2, &p.cutoff, &p.resonance, &p.filterEnvAmt, &p.keyTrack, &p.drive,
                       &p.fAttack, &p.fDecay, &p.fSustain, &p.fRelease, &p.attack, &p.decay, &p.sustain, &p.release,
                       &p.lfoRate, &p.lfoPitch, &p.lfoFilter, nullptr, &p.glide, &p.level };
        return isPositiveAndBelow (i, 24) ? f[i] : nullptr;
    };
    m.get = [s, field] (int i) {
        auto p = s->getParams();
        if (i == 0) return (float) p.wave1;
        if (i == 1) return (float) p.wave2;
        if (i == 2) return (float) p.octave2;
        if (i == 21) return p.mono ? 1.0f : 0.0f;
        auto* f = field (p, i);
        return f != nullptr ? *f : 0.0f;
    };
    m.set = [s, field] (int i, float v) {
        auto p = s->getParams();
        if (i == 0) p.wave1 = (int) v;
        else if (i == 1) p.wave2 = (int) v;
        else if (i == 2) p.octave2 = (int) std::round (v);
        else if (i == 21) p.mono = v > 0.5f;
        else if (auto* f = field (p, i)) *f = v;
        s->setParams (p);
    };
    // presets propios del sinte analogico (mismo formato que los demas nativos)
    auto userDir = [] { return seq::ParamInstrument::userPresetDir ("analog"); };
    m.presets = [userDir] {
        std::vector<String> v;
        for (auto& p : seq::synthPresets()) v.push_back (p.name);
        for (auto& f : userDir().findChildFiles (File::findFiles, false, "*.scpreset"))
            if (auto x = parseXML (f)) v.push_back (seq::ParamInstrument::userPrefix() + x->getStringAttribute ("name", f.getFileNameWithoutExtension()));
        return v;
    };
    const auto params = m.params;
    auto setFn = m.set;
    m.applyPreset = [s, userDir, params, setFn] (const String& n) {
        if (seq::ParamInstrument::isUserPreset (n))
        {
            const auto plain = n.substring (seq::ParamInstrument::userPrefix().length());
            if (auto x = parseXML (userDir().getChildFile (File::createLegalFileName (plain) + ".scpreset")))
            {
                for (auto* e : x->getChildWithTagNameIterator ("P"))
                    for (int i = 0; i < (int) params.size(); ++i)
                        if (params[(size_t) i].id == e->getStringAttribute ("id")) setFn (i, (float) e->getDoubleAttribute ("v"));
                s->presetName = n;
            }
            return;
        }
        for (auto& p : seq::synthPresets()) if (p.name == n) { s->setParams (p.p); s->presetName = p.name; }
    };
    auto getFn = m.get;
    m.savePreset = [s, userDir, params, getFn] (const String& raw) -> String {
        String name = raw.trim();
        if (seq::ParamInstrument::isUserPreset (name)) name = name.substring (seq::ParamInstrument::userPrefix().length());
        if (name.isEmpty()) name = "Preset";
        XmlElement x ("SYNTRIPRESET");
        x.setAttribute ("type", "analog");
        x.setAttribute ("name", name);
        for (int i = 0; i < (int) params.size(); ++i)
        {
            auto* e = x.createNewChildElement ("P");
            e->setAttribute ("id", params[(size_t) i].id);
            e->setAttribute ("v", getFn (i));
        }
        userDir().createDirectory();
        if (! x.writeTo (userDir().getChildFile (File::createLegalFileName (name) + ".scpreset"))) return {};
        s->presetName = seq::ParamInstrument::userPrefix() + name;
        return s->presetName;
    };
    m.deletePreset = [s, userDir] (const String& n) {
        if (! seq::ParamInstrument::isUserPreset (n)) return;
        const auto plain = n.substring (seq::ParamInstrument::userPrefix().length());
        userDir().getChildFile (File::createLegalFileName (plain) + ".scpreset").deleteFile();
        s->presetName = plain;
    };
    m.isUserPreset = [] (const String& n) { return seq::ParamInstrument::isUserPreset (n); };
    m.presetName = [s] { return s->presetName; };
    m.init = [s] { s->setParams (seq::SynthParams()); s->presetName = "Init"; };
    m.identity = s;
    return new SynthEditor (&e, ch, std::move (m));
}

SynthEditor::SynthEditor (seq::SequencerEngine* e, int ch, Model m)
    : engine (e), channel (ch), model (std::move (m)), skin (hw::skinFor (model.typeId)), look (skin)
{
    setLookAndFeel (&look);
    build();
}

SynthEditor::~SynthEditor()
{
    keyState.removeListener (this);
    setLookAndFeel (nullptr);
}

SynthEditor::Kind SynthEditor::classify (const seq::SynthParamInfo& p)
{
    if (p.choices.size() == 2) return Kind::ledSwitch;
    if (p.choices.size() > 2) return Kind::combo;
    // etapas de envolvente y niveles: faders, como en los paneles reales
    if (isEnvelopeStage (p.name) || p.name.containsIgnoreCase ("nivel") || p.name.containsIgnoreCase ("volumen") || nameIs (p.name, { "mezcla", "mix", "level" }))
        return Kind::fader;
    return Kind::knob;
}

void SynthEditor::build()
{
    for (int i = 0; i < (int) model.params.size(); ++i)
    {
        const auto& pi = model.params[(size_t) i];
        auto c = std::make_unique<Ctl>();
        c->index = i;
        c->kind = classify (pi);
        c->label = shortLabel (pi.name.startsWith ("-> ") ? pi.name.substring (3) : pi.name);
        switch (c->kind)
        {
            case Kind::ledSwitch:
            {
                // "Apagado/Encendido": el nombre del parametro; si no, la opcion que enciende el LED (p. ej. "4 POLOS")
                const auto off = pi.choices[0].toLowerCase();
                const bool onOff = off.startsWith ("apag") || off == "no" || off == "off" || off.startsWith ("desact");
                c->sw = std::make_unique<TextButton> (onOff ? shortLabel (pi.name) : shortLabel (pi.choices[1]));
                hw::makeLedSwitch (*c->sw);
                c->sw->setTooltip (pi.group + ": " + pi.name + " (" + pi.choices.joinIntoString (" / ") + ")");
                c->sw->onClick = [this, i, b = c->sw.get()] { moved (i, b->getToggleState() ? 1.0f : 0.0f, true); audition(); };
                addAndMakeVisible (*c->sw);
                break;
            }
            case Kind::combo:
            {
                c->combo = std::make_unique<ComboBox>();
                c->combo->addItemList (pi.choices, 1);
                c->combo->setTooltip (pi.group + ": " + pi.name);
                c->combo->onChange = [this, i, cb = c->combo.get()] { moved (i, (float) cb->getSelectedItemIndex(), true); audition(); };
                addAndMakeVisible (*c->combo);
                break;
            }
            default:
            {
                const bool fader = c->kind == Kind::fader;
                c->slider = std::make_unique<Slider> (fader ? Slider::LinearVertical : Slider::RotaryHorizontalVerticalDrag, Slider::TextBoxBelow);
                auto& s = *c->slider;
                s.setRange (pi.min, pi.max, pi.decimals == 0 && pi.max - pi.min >= 2 ? 1.0 : 0.0);
                if (pi.skewMid > pi.min && pi.skewMid < pi.max) s.setSkewFactorFromMidPoint (pi.skewMid);
                s.setRotaryParameters (MathConstants<float>::pi * 1.2f, MathConstants<float>::pi * 2.8f, true);
                s.setNumDecimalPlacesToDisplay (pi.decimals);
                s.setTextValueSuffix (pi.unit.isEmpty() ? String() : " " + pi.unit);
                s.setTextBoxStyle (Slider::TextBoxBelow, false, fader ? 50 : 62, 15);
                s.setDoubleClickReturnValue (true, pi.def);
                s.setColour (Slider::textBoxTextColourId, hw::displayInk (skin.display));
                s.setColour (Slider::textBoxBackgroundColourId, hw::displayBack (skin.display));
                s.setColour (Slider::textBoxOutlineColourId, Colours::black);
                s.setTooltip (pi.group + ": " + pi.name + " (doble clic = valor por defecto)");
                s.onValueChange = [this, i, sp = &s] { moved (i, (float) sp->getValue(), sp->isMouseButtonDown()); };
                s.onDragStart = [this] { if (engine != nullptr && channel < seq::SequencerEngine::maxChannels) engine->autoTouched[(size_t) channel] = 4; };
                s.onDragEnd = [this] {
                    if (engine != nullptr && channel < seq::SequencerEngine::maxChannels) engine->autoTouched[(size_t) channel] = 0;
                    audition();   // escucha en tiempo real al soltar el control
                };
                addAndMakeVisible (s);
                break;
            }
        }
        const String g = pi.group.isEmpty() ? String ("Controles") : pi.group;
        auto it = std::find_if (sections.begin(), sections.end(), [&] (const Section& x) { return x.name == g; });
        if (it == sections.end()) { sections.push_back ({ g, {}, {} }); it = sections.end() - 1; }
        it->ctls.push_back ((int) ctls.size());
        ctls.push_back (std::move (c));
    }

    rebuildPresetList();
    presetBox.setTextWhenNothingSelected ("(personalizado)");
    presetBox.onChange = [this] { selectPreset (presetBox.getSelectedItemIndex()); };
    prevBtn.onClick = [this] { selectPreset (jmax (0, presetBox.getSelectedItemIndex() - 1)); };
    nextBtn.onClick = [this] { selectPreset (jmin (presetBox.getNumItems() - 1, presetBox.getSelectedItemIndex() + 1)); };
    initBtn.onClick = [this] { if (model.init) model.init(); refreshFromSynth(); if (onChanged) onChanged(); };
    saveBtn.setTooltip ("Guarda el sonido actual como preset propio (aparece como 'Mio: ...' en todos los proyectos)");
    saveBtn.setVisible ((bool) model.savePreset);
    deleteBtn.setVisible ((bool) model.deletePreset);
    saveBtn.onClick = [this] {
        auto* w = new InAppAlert ("Guardar preset", "Nombre del preset:", MessageBoxIconType::NoIcon);
        const auto cur = model.presetName();
        w->addTextEditor ("name", model.isUserPreset && model.isUserPreset (cur) ? cur.substring (seq::ParamInstrument::userPrefix().length()) : cur + " (mio)");
        w->addButton ("Guardar", 1, KeyPress (KeyPress::returnKey));
        w->addButton ("Cancelar", 0, KeyPress (KeyPress::escapeKey));
        w->enterModalState (true, ModalCallbackFunction::create ([this, w] (int r) {
            if (r != 1) return;
            if (model.savePreset (w->getTextEditorContents ("name")).isEmpty())
            {
                AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "Guardar preset", "No se pudo guardar el preset.", {}, this);
                return;
            }
            rebuildPresetList();
            refreshFromSynth();
            if (onChanged) onChanged();
        }), true);
    };
    deleteBtn.onClick = [this] {
        const auto cur = model.presetName();
        if (! model.isUserPreset || ! model.isUserPreset (cur)) return;
        model.deletePreset (cur);
        rebuildPresetList();
        refreshFromSynth();
    };
    for (Component* c : { (Component*) &presetBox, (Component*) &prevBtn, (Component*) &nextBtn, (Component*) &initBtn,
                          (Component*) &saveBtn, (Component*) &deleteBtn, (Component*) &playBtn, (Component*) &noteBox })
        addAndMakeVisible (c);
    for (int oct = 1; oct <= 6; ++oct)
        for (int n : { 0, 7 })
            noteBox.addItem ((n == 0 ? "DO" : "SOL") + String (oct), 12 * (oct + 1) + n + 1);
    const auto pn = model.presetName();
    noteBox.setSelectedId (model.typeId == "bass303" || pn.containsIgnoreCase ("bajo") || pn.containsIgnoreCase ("sub") ? 36 + 1 : 60 + 1, dontSendNotification);
    noteBox.setTooltip ("Nota para el boton PROBAR y para la escucha al mover controles");
    playBtn.onPress = [this] (bool down) {
        key (noteBox.getSelectedId() - 1, down ? 100 : 0);
    };
    // teclado para tocar (como el de los ajustes de canal)
    keyboard = std::make_unique<MidiKeyboardComponent> (keyState, MidiKeyboardComponent::horizontalKeyboard);
    keyboard->setAvailableRange (model.typeId.startsWith ("dm") ? 36 : 36, 96);
    keyboard->setLowestVisibleKey (36);
    keyboard->setKeyWidth (16.0f);
    keyboard->setColour (MidiKeyboardComponent::whiteNoteColourId, Colour (0xfff4f1ea));
    keyboard->setColour (MidiKeyboardComponent::blackNoteColourId, Colour (0xff141414));
    keyboard->setColour (MidiKeyboardComponent::keyDownOverlayColourId, skin.accent.withAlpha (0.7f));
    keyboard->setColour (MidiKeyboardComponent::mouseOverKeyOverlayColourId, skin.accent.withAlpha (0.25f));
    keyboard->setColour (MidiKeyboardComponent::keySeparatorLineColourId, Colour (0xff6a6a6a));
    keyboard->setColour (MidiKeyboardComponent::shadowColourId, Colours::black.withAlpha (0.4f));
    keyboard->setWantsKeyboardFocus (false);
    keyState.addListener (this);
    addAndMakeVisible (*keyboard);
    refreshFromSynth();

    // tamano: el cuerpo se reparte en filas de secciones
    const int bodyH = layoutBody ({ 0, 0, maxBodyW, 10000 }, false);
    int bodyW = 0;
    for (auto& s : sections) bodyW = jmax (bodyW, s.area.getRight());
    const int cheeks = skin.cheeks == hw::Cheeks::none ? 0 : 2 * cheekW;
    setSize (jmax (760, bodyW + cheeks + 24), headerH + bodyH + keysH + 28);
    startTimerHz (15);
}

String SynthEditor::valueText (int index) const
{
    const auto& p = model.params[(size_t) index];
    const float v = model.get (index);
    if (! p.choices.isEmpty()) return p.choices[jlimit (0, p.choices.size() - 1, (int) std::round (v))];
    return String (v, p.decimals) + (p.unit.isEmpty() ? String() : " " + p.unit);
}

void SynthEditor::moved (int index, float value, bool byUser)
{
    model.set (index, value);
    lastParamIndex = index;
    if (onChanged) onChanged();
    if (onParamMoved && byUser)
    {
        const auto& info = model.params[(size_t) index];
        onParamMoved (index, (value - info.min) / jmax (1.0e-6f, info.max - info.min));
    }
    repaint (displayArea);
}

void SynthEditor::audition()
{
    if (sequencerPlaying()) return;   // si el patron suena ya se oye el cambio
    const int note = noteBox.getSelectedId() - 1;
    key (note, 100);
    SafePointer<SynthEditor> safe (this);
    Timer::callAfterDelay (500, [safe, note] { if (safe != nullptr) safe->key (note, 0); });
}

void SynthEditor::handleNoteOn (MidiKeyboardState*, int, int note, float vel)
{
    MessageManager::callAsync ([sp = SafePointer<SynthEditor> (this), note, vel] {
        if (sp == nullptr) return;
        sp->key (note, jlimit (1, 127, roundToInt (vel * 127.0f)));
    });
}

void SynthEditor::handleNoteOff (MidiKeyboardState*, int, int note, float)
{
    MessageManager::callAsync ([sp = SafePointer<SynthEditor> (this), note] { if (sp != nullptr) sp->key (note, 0); });
}

void SynthEditor::rebuildPresetList()
{
    presetBox.clear (dontSendNotification);
    int id = 1;
    for (auto& n : model.presets()) presetBox.addItem (n, id++);
}

void SynthEditor::refreshFromSynth()
{
    for (auto& c : ctls)
    {
        const float v = model.get (c->index);
        if (c->slider) c->slider->setValue (v, dontSendNotification);
        if (c->combo) c->combo->setSelectedItemIndex ((int) std::round (v), dontSendNotification);
        if (c->sw) c->sw->setToggleState (v > 0.5f, dontSendNotification);
    }
    const auto names = model.presets();
    const auto cur = model.presetName();
    int sel = -1;
    for (size_t i = 0; i < names.size(); ++i) if (names[i] == cur) sel = (int) i;
    presetBox.setSelectedItemIndex (sel, dontSendNotification);
    deleteBtn.setEnabled (model.isUserPreset && model.isUserPreset (cur));
    repaint();
}

void SynthEditor::selectPreset (int idx)
{
    const auto names = model.presets();
    if (! isPositiveAndBelow (idx, (int) names.size())) return;
    model.applyPreset (names[(size_t) idx]);
    refreshFromSynth();
    if (onChanged) onChanged();
}

void SynthEditor::timerCallback()
{
    // los controles siguen a la automatizacion y a los cambios de preset desde el rack
    bool changed = false;
    for (auto& c : ctls)
    {
        const float v = model.get (c->index);
        if (c->slider && ! c->slider->isMouseButtonDown() && std::abs (c->slider->getValue() - v) > 1.0e-5) { c->slider->setValue (v, dontSendNotification); changed = true; }
        if (c->sw && c->sw->getToggleState() != (v > 0.5f)) { c->sw->setToggleState (v > 0.5f, dontSendNotification); changed = true; }
        if (c->combo && c->combo->getSelectedItemIndex() != (int) std::round (v)) { c->combo->setSelectedItemIndex ((int) std::round (v), dontSendNotification); changed = true; }
    }
    if (changed) repaint (displayArea);
    // si el canal desaparece (proyecto nuevo o cambio de instrumento), cierra el panel
    if (engine == nullptr) return;   // en un rack: el panel se cierra con el rack
    auto* inst = engine->getInstrument (channel);
    if ((const void*) inst != model.identity && dynamic_cast<const void*> (inst) != model.identity)
    {
        stopTimer();
        InAppWindow::closeWindowContaining (this);
    }
}

// ----------------------------------------------------------------------------
int SynthEditor::layoutBody (Rectangle<int> area, bool apply)
{
    // ancho de cada tipo de control
    auto cellW = [] (Kind k) { return k == Kind::fader ? 54 : k == Kind::ledSwitch ? 70 : k == Kind::combo ? 136 : 78; };
    const int pad = 10, titleH = 18;
    int x = area.getX(), y = area.getY(), lineH = 0, bottom = area.getY();
    for (auto& sec : sections)
    {
        int w = pad * 2;
        for (int idx : sec.ctls) w += cellW (ctls[(size_t) idx]->kind);
        // seccion demasiado ancha: varias lineas dentro de la seccion
        const int maxW = area.getWidth();
        int lines = 1, lineW = w;
        if (w > maxW)
        {
            lines = (w - pad * 2 + (maxW - pad * 2) - 1) / (maxW - pad * 2);
            lineW = maxW;
        }
        const int h = titleH + lines * (rowH - titleH) + 6;
        if (x + lineW > area.getRight() && x > area.getX()) { x = area.getX(); y += lineH + 8; lineH = 0; }
        sec.area = { x, y, lineW, h };
        if (apply)
        {
            int cx = x + pad, cy = y + titleH + 2;
            for (int idx : sec.ctls)
            {
                auto& c = *ctls[(size_t) idx];
                const int cw = cellW (c.kind);
                if (cx + cw > x + lineW - pad + 1) { cx = x + pad; cy += rowH - titleH; }
                auto cell = Rectangle<int> (cx, cy, cw, rowH - titleH - 6);
                c.labelArea = cell.removeFromTop (24);
                switch (c.kind)
                {
                    case Kind::knob:      c.slider->setBounds (cell.withSizeKeepingCentre (cw - 4, jmin (cell.getHeight(), 92))); break;
                    case Kind::fader:     c.slider->setBounds (cell.reduced (2, 0)); break;
                    case Kind::ledSwitch: c.sw->setBounds (cell.withSizeKeepingCentre (cw - 10, 44)); c.labelArea = {}; break;
                    case Kind::combo:     c.combo->setBounds (cell.withSizeKeepingCentre (cw - 10, 26)); break;
                }
                cx += cw;
            }
        }
        x += lineW + 8;
        lineH = jmax (lineH, h);
        bottom = jmax (bottom, y + h);
    }
    return bottom - area.getY();
}

void SynthEditor::resized()
{
    auto r = getLocalBounds();
    if (skin.cheeks != hw::Cheeks::none)
    {
        leftCheek = r.removeFromLeft (cheekW);
        rightCheek = r.removeFromRight (cheekW);
    }
    else leftCheek = rightCheek = {};
    headerArea = r.removeFromTop (headerH);
    keysArea = r.removeFromBottom (keysH).reduced (10, 6);
    bodyArea = r.reduced (12, 6);

    auto h = headerArea.reduced (14, 12);
    logoArea = h.removeFromLeft (jmin (330, h.getWidth() / 3)).withTrimmedTop (4);
    auto right = h.removeFromRight (jmin (420, h.getWidth() / 2));
    displayArea = h.reduced (10, 0);
    // botonera a la derecha: dos filas, como los pulsadores de un panel
    auto row1 = right.removeFromTop (right.getHeight() / 2).reduced (0, 2);
    auto row2 = right.reduced (0, 2);
    prevBtn.setBounds (row1.removeFromLeft (30)); row1.removeFromLeft (3);
    presetBox.setBounds (row1.removeFromLeft (row1.getWidth() - 34)); row1.removeFromLeft (3);
    nextBtn.setBounds (row1);
    const int bw = row2.getWidth() / 6;
    initBtn.setBounds (row2.removeFromLeft (bw).reduced (2, 0));
    saveBtn.setBounds (row2.removeFromLeft (bw + 10).reduced (2, 0));
    deleteBtn.setBounds (row2.removeFromLeft (bw).reduced (2, 0));
    noteBox.setBounds (row2.removeFromLeft (bw + 8).reduced (2, 2));
    playBtn.setBounds (row2.reduced (2, 0));

    layoutBody (bodyArea, true);
    keyboard->setBounds (keysArea);
    keyboard->setKeyWidth (jmax (12.0f, keysArea.getWidth() / 36.0f));
}

void SynthEditor::paint (Graphics& g)
{
    auto all = getLocalBounds();
    hw::drawPanel (g, all, skin);
    if (! leftCheek.isEmpty())
    {
        hw::drawCheek (g, leftCheek, skin.cheeks, skin);
        hw::drawCheek (g, rightCheek, skin.cheeks, skin);
    }
    // franja superior algo mas oscura con el logo
    g.setColour (Colours::black.withAlpha (0.18f));
    g.fillRect (headerArea);
    g.setColour (Colours::black.withAlpha (0.5f));
    g.drawHorizontalLine (headerArea.getBottom(), (float) headerArea.getX(), (float) headerArea.getRight());
    hw::drawLogo (g, logoArea, skin);
    // pantalla: preset y ultimo parametro tocado
    String line2;
    if (isPositiveAndBelow (lastParamIndex, (int) model.params.size()))
    {
        const auto& p = model.params[(size_t) lastParamIndex];
        line2 = (p.group.isNotEmpty() ? p.group.toUpperCase() + " " : String()) + shortLabel (p.name) + " = " + valueText (lastParamIndex);
    }
    else line2 = (engine == nullptr ? String ("PISTA MIDI") : "CANAL " + String (channel)) + "   " + model.typeName.toUpperCase();
    const auto pn = model.presetName();
    hw::drawDisplay (g, displayArea, skin.display, (pn.isEmpty() ? String ("INIT") : pn).toUpperCase(), line2);
    // secciones serigrafiadas
    for (auto& s : sections) hw::drawSection (g, s.area, s.name, skin);
    // marco del teclado
    auto kb = keysArea.expanded (4);
    g.setColour (Colours::black);
    g.fillRoundedRectangle (kb.toFloat(), 3.0f);
    g.setColour (skin.accent.withAlpha (0.8f));
    g.fillRect (kb.getX(), kb.getY(), kb.getWidth(), 3);
}

void SynthEditor::paintOverChildren (Graphics& g)
{
    // etiquetas serigrafiadas sobre los controles y tornillos en las esquinas
    g.setFont (Font (FontOptions ("Arial", 10.0f, Font::bold)).withExtraKerningFactor (0.05f));
    g.setColour (skin.silk);
    for (auto& c : ctls)
        if (! c->labelArea.isEmpty())
            g.drawFittedText (c->label, c->labelArea.reduced (1, 0), Justification::centredBottom, 2, 0.85f);
    auto inner = getLocalBounds().reduced (skin.cheeks == hw::Cheeks::none ? 0 : cheekW, 0).toFloat();
    for (auto p : { Point<float> (inner.getX() + 9, inner.getY() + 9), Point<float> (inner.getRight() - 9, inner.getY() + 9),
                    Point<float> (inner.getX() + 9, (float) headerArea.getBottom() - 9), Point<float> (inner.getRight() - 9, (float) headerArea.getBottom() - 9) })
        hw::drawScrew (g, p, 4.5f);
}
}
