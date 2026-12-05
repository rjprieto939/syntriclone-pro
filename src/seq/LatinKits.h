#pragma once
#include "seq/Sequencer.h"

/** Kits latinos y caribenos nativos: reggaeton, salsa, dancehall, soca y reggae, varios presets por
    genero. Todos los sonidos se sintetizan aqui mismo (membranas de congas, bongos y timbales con sus
    modos, campanas, claves, guiro, maracas, hierro de soca, bombos y cajas del dembow...): no hay
    grabaciones de terceros. */
namespace syntri::seq
{
    juce::StringArray latinKitNames();                       // "REGGAETON - Dembow clasico", ...
    juce::StringArray latinSoundNames (int kit);             // 16 nombres (A01..A16)
    juce::AudioBuffer<float> renderLatinSound (int kit, int slot, double sampleRate);
    /** Carga el kit en 16 pads desde firstPad. */
    void loadLatinKit (SequencerEngine&, int kit, int firstPad);
    /** Carga un solo sonido de un kit en un pad. */
    void loadLatinSound (SequencerEngine&, int kit, int slot, int pad);
}
