#pragma once
#include "seq/Sequencer.h"

/** Baterias acusticas sintetizadas (rock, metal, punk / ska, funk, balada, jazz / bossa...).
    Cada pieza se modela aqui mismo: parche del bombo con barrido y golpe del mazo, caja con los
    modos del parche y la bordonera, toms con caida de afinacion, platos y charles con bancos de
    osciladores inarmonicos y ruido filtrado, y una sala corta. No hay grabaciones de terceros.
    Orden de pads como el kit nativo: A01 bombo, A02 caja, A03 charles cerrado, A04 charles abierto,
    A05 palmas, A06 aro (cross-stick), A07-A09 toms, A10 crash, A11 ride... */
namespace syntri::seq
{
    juce::StringArray acousticKitNames();                       // "ROCK - Estudio", ...
    juce::StringArray acousticSoundNames();                     // 16 nombres (igual en todos los kits)
    juce::AudioBuffer<float> renderAcousticSound (int kit, int slot, double sampleRate);
    /** Carga el kit en 16 pads desde firstPad. */
    void loadAcousticKit (SequencerEngine&, int kit, int firstPad);
}
