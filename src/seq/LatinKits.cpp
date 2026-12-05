#include "seq/LatinKits.h"

namespace syntri::seq
{
using namespace juce;

namespace
{
    enum class T { kick, snare, rim, clap, hat, conga, timbal, cowbell, clave, woodblock, guiro, shaker, iron, tom, cymbal, bass808, cascara };

    struct V
    {
        T type;
        const char* name;
        float f = 0;        // frecuencia principal (Hz)
        float decay = 0.2f; // s
        float tone = 0.5f;  // brillo / caracter 0..1
        float noise = 0.3f; // ruido / chasquido 0..1
        float gain = 0.8f;
        float extra = 0.0f; // parametro especifico (sweep del bombo, slap de conga, apertura del charles...)
    };

    struct Kit { const char* name; std::array<V, 16> v; };

    // Orden de pads como el kit nativo: A01 bombo, A02 caja/rim, A03 charles cerrado, A04 charles abierto,
    // A05 palmada, A06..A16 percusion propia del genero.
    const Kit kits[] = {
        { "REGGAETON - Dembow clasico", { {
            { T::kick, "Bombo dembow", 52, 0.42f, 0.4f, 0.25f, 1.0f, 0.55f }, { T::rim, "Rim dembow", 1650, 0.07f, 0.6f, 0.5f, 0.85f },
            { T::hat, "Charles cerr.", 0, 0.045f, 0.6f, 0, 0.5f }, { T::hat, "Charles abierto", 0, 0.32f, 0.6f, 0, 0.45f, 1 },
            { T::clap, "Palmada", 1200, 0.22f, 0.5f, 1, 0.8f }, { T::snare, "Caja", 205, 0.18f, 0.55f, 0.6f, 0.8f },
            { T::timbal, "Timbal agudo", 620, 0.35f, 0.6f, 0.4f, 0.75f }, { T::timbal, "Timbal grave", 430, 0.4f, 0.5f, 0.35f, 0.75f },
            { T::conga, "Conga abierta", 330, 0.28f, 0.5f, 0.25f, 0.8f }, { T::conga, "Conga slap", 360, 0.12f, 0.75f, 0.8f, 0.75f, 1 },
            { T::shaker, "Shaker", 0, 0.09f, 0.6f, 1, 0.55f }, { T::guiro, "Guiro", 0, 0.24f, 0.6f, 1, 0.55f },
            { T::cowbell, "Cencerro", 560, 0.28f, 0.5f, 0, 0.6f }, { T::clave, "Clave", 2400, 0.05f, 0.5f, 0, 0.7f },
            { T::cymbal, "Crash", 0, 1.4f, 0.6f, 1, 0.5f }, { T::bass808, "Bajo 808", 49, 1.1f, 0.4f, 0, 0.9f } } } },
        { "REGGAETON - Perreo moderno", { {
            { T::kick, "Bombo perreo", 48, 0.55f, 0.55f, 0.35f, 1.0f, 0.7f }, { T::rim, "Rim seco", 1800, 0.05f, 0.75f, 0.6f, 0.85f },
            { T::hat, "Charles cerr.", 0, 0.035f, 0.8f, 0, 0.45f }, { T::hat, "Charles abierto", 0, 0.25f, 0.8f, 0, 0.4f, 1 },
            { T::clap, "Clap trap", 1500, 0.3f, 0.7f, 1, 0.85f }, { T::snare, "Snare corta", 230, 0.12f, 0.7f, 0.7f, 0.8f },
            { T::timbal, "Timbal agudo", 680, 0.3f, 0.7f, 0.45f, 0.7f }, { T::timbal, "Timbal grave", 470, 0.35f, 0.6f, 0.4f, 0.7f },
            { T::conga, "Bongo", 520, 0.16f, 0.65f, 0.4f, 0.7f }, { T::woodblock, "Bloque", 1250, 0.07f, 0.5f, 0.2f, 0.6f },
            { T::shaker, "Shaker corto", 0, 0.06f, 0.75f, 1, 0.5f }, { T::guiro, "Guiro corto", 0, 0.14f, 0.7f, 1, 0.5f },
            { T::cowbell, "Cencerro", 600, 0.2f, 0.6f, 0, 0.55f }, { T::clave, "Clave", 2600, 0.04f, 0.6f, 0, 0.65f },
            { T::cymbal, "Crash", 0, 1.6f, 0.7f, 1, 0.45f }, { T::bass808, "808 largo", 46, 1.8f, 0.6f, 0, 0.95f, 1 } } } },
        { "REGGAETON - Old school (MPC)", { {
            { T::kick, "Bombo duro", 58, 0.32f, 0.35f, 0.45f, 1.0f, 0.4f }, { T::snare, "Caja dembow", 195, 0.16f, 0.45f, 0.55f, 0.85f },
            { T::hat, "Charles cerr.", 0, 0.05f, 0.45f, 0, 0.5f }, { T::hat, "Charles abierto", 0, 0.35f, 0.45f, 0, 0.45f, 1 },
            { T::clap, "Palmada", 1100, 0.2f, 0.4f, 1, 0.8f }, { T::rim, "Rim", 1550, 0.06f, 0.5f, 0.5f, 0.8f },
            { T::timbal, "Timbal agudo", 590, 0.38f, 0.5f, 0.35f, 0.75f }, { T::timbal, "Timbal grave", 410, 0.42f, 0.45f, 0.35f, 0.75f },
            { T::conga, "Conga", 320, 0.3f, 0.45f, 0.25f, 0.8f }, { T::conga, "Tumba", 240, 0.35f, 0.4f, 0.25f, 0.8f },
            { T::shaker, "Maracas", 0, 0.1f, 0.5f, 1, 0.55f }, { T::guiro, "Guiro largo", 0, 0.32f, 0.5f, 1, 0.55f },
            { T::cowbell, "Cencerro", 540, 0.3f, 0.45f, 0, 0.6f }, { T::clave, "Clave", 2300, 0.05f, 0.45f, 0, 0.7f },
            { T::cymbal, "Crash", 0, 1.2f, 0.5f, 1, 0.5f }, { T::tom, "Tom", 140, 0.35f, 0.4f, 0.2f, 0.8f } } } },
        { "SALSA - Salsa brava", { {
            { T::kick, "Bombo", 62, 0.25f, 0.35f, 0.3f, 0.8f, 0.3f }, { T::cascara, "Cascara", 1300, 0.06f, 0.6f, 0.3f, 0.7f },
            { T::cowbell, "Campana mano", 700, 0.22f, 0.65f, 0, 0.65f }, { T::cowbell, "Campana timbal", 900, 0.18f, 0.7f, 0, 0.6f },
            { T::clave, "Clave 2-3", 2450, 0.06f, 0.5f, 0, 0.75f }, { T::timbal, "Timbal macho", 700, 0.3f, 0.7f, 0.4f, 0.75f },
            { T::timbal, "Timbal hembra", 480, 0.36f, 0.6f, 0.4f, 0.75f }, { T::timbal, "Paila (rim)", 900, 0.08f, 0.9f, 0.9f, 0.6f, 1 },
            { T::conga, "Quinto", 410, 0.25f, 0.6f, 0.3f, 0.8f }, { T::conga, "Conga abierta", 330, 0.3f, 0.5f, 0.25f, 0.8f },
            { T::conga, "Conga slap", 350, 0.12f, 0.8f, 0.85f, 0.75f, 1 }, { T::conga, "Tumbadora", 245, 0.38f, 0.45f, 0.25f, 0.85f },
            { T::conga, "Bongo macho", 560, 0.14f, 0.7f, 0.4f, 0.7f }, { T::conga, "Bongo hembra", 420, 0.18f, 0.6f, 0.35f, 0.7f },
            { T::guiro, "Guiro", 0, 0.26f, 0.6f, 1, 0.55f }, { T::shaker, "Maracas", 0, 0.08f, 0.6f, 1, 0.5f } } } },
        { "SALSA - Romantica", { {
            { T::kick, "Bombo suave", 60, 0.28f, 0.3f, 0.15f, 0.7f, 0.25f }, { T::rim, "Rim suave", 1500, 0.05f, 0.4f, 0.3f, 0.6f },
            { T::cowbell, "Campana", 680, 0.25f, 0.5f, 0, 0.55f }, { T::cymbal, "Ride", 0, 1.1f, 0.4f, 1, 0.35f, 1 },
            { T::clave, "Clave", 2350, 0.06f, 0.4f, 0, 0.65f }, { T::timbal, "Timbal agudo", 650, 0.32f, 0.5f, 0.3f, 0.7f },
            { T::timbal, "Timbal grave", 460, 0.38f, 0.45f, 0.3f, 0.7f }, { T::cascara, "Cascara", 1250, 0.06f, 0.45f, 0.25f, 0.6f },
            { T::conga, "Quinto", 400, 0.26f, 0.45f, 0.2f, 0.75f }, { T::conga, "Conga", 320, 0.32f, 0.4f, 0.2f, 0.75f },
            { T::conga, "Conga tapada", 330, 0.08f, 0.4f, 0.2f, 0.7f, 2 }, { T::conga, "Tumba", 240, 0.4f, 0.35f, 0.2f, 0.8f },
            { T::conga, "Bongo macho", 540, 0.15f, 0.55f, 0.3f, 0.65f }, { T::conga, "Bongo hembra", 410, 0.2f, 0.5f, 0.3f, 0.65f },
            { T::guiro, "Guiro", 0, 0.3f, 0.45f, 1, 0.5f }, { T::shaker, "Maracas", 0, 0.1f, 0.45f, 1, 0.45f } } } },
        { "SALSA - Timba / son", { {
            { T::kick, "Bombo timba", 56, 0.3f, 0.45f, 0.35f, 0.9f, 0.45f }, { T::snare, "Caja", 215, 0.15f, 0.6f, 0.6f, 0.8f },
            { T::hat, "Charles", 0, 0.04f, 0.6f, 0, 0.45f }, { T::cowbell, "Campana mambo", 760, 0.2f, 0.7f, 0, 0.6f },
            { T::clave, "Clave", 2500, 0.05f, 0.55f, 0, 0.7f }, { T::timbal, "Timbal macho", 720, 0.28f, 0.75f, 0.45f, 0.75f },
            { T::timbal, "Timbal hembra", 500, 0.34f, 0.65f, 0.45f, 0.75f }, { T::cascara, "Cascara", 1350, 0.05f, 0.65f, 0.35f, 0.65f },
            { T::conga, "Quinto", 430, 0.22f, 0.65f, 0.35f, 0.8f }, { T::conga, "Conga slap", 360, 0.11f, 0.85f, 0.9f, 0.75f, 1 },
            { T::conga, "Conga abierta", 335, 0.3f, 0.55f, 0.25f, 0.8f }, { T::conga, "Tumba", 250, 0.36f, 0.5f, 0.25f, 0.85f },
            { T::conga, "Bongo macho", 580, 0.13f, 0.75f, 0.45f, 0.7f }, { T::conga, "Bongo hembra", 430, 0.17f, 0.65f, 0.4f, 0.7f },
            { T::guiro, "Guiro", 0, 0.22f, 0.65f, 1, 0.55f }, { T::shaker, "Chekere", 0, 0.14f, 0.55f, 1, 0.55f, 1 } } } },
        { "DANCEHALL - Clasico", { {
            { T::kick, "Bombo", 55, 0.35f, 0.4f, 0.3f, 1.0f, 0.5f }, { T::rim, "Rim dancehall", 1700, 0.06f, 0.65f, 0.55f, 0.85f },
            { T::hat, "Charles cerr.", 0, 0.04f, 0.55f, 0, 0.5f }, { T::hat, "Charles abierto", 0, 0.28f, 0.55f, 0, 0.45f, 1 },
            { T::clap, "Palmada", 1300, 0.24f, 0.55f, 1, 0.8f }, { T::snare, "Caja", 220, 0.16f, 0.6f, 0.6f, 0.8f },
            { T::woodblock, "Bloque", 1100, 0.07f, 0.5f, 0.2f, 0.65f }, { T::tom, "Tom", 150, 0.3f, 0.5f, 0.2f, 0.8f },
            { T::conga, "Bongo", 500, 0.15f, 0.6f, 0.3f, 0.7f }, { T::cowbell, "Cencerro", 560, 0.22f, 0.55f, 0, 0.55f },
            { T::shaker, "Shaker", 0, 0.08f, 0.55f, 1, 0.5f }, { T::clave, "Clave", 2400, 0.05f, 0.5f, 0, 0.65f },
            { T::iron, "Hierro", 950, 0.2f, 0.5f, 0, 0.55f }, { T::cymbal, "Crash", 0, 1.3f, 0.55f, 1, 0.45f },
            { T::snare, "Caja larga", 190, 0.3f, 0.5f, 0.7f, 0.75f }, { T::bass808, "Sub", 44, 0.9f, 0.3f, 0, 0.9f } } } },
        { "DANCEHALL - Moderno", { {
            { T::kick, "Bombo pesado", 50, 0.5f, 0.5f, 0.4f, 1.0f, 0.65f }, { T::rim, "Rim", 1850, 0.05f, 0.8f, 0.65f, 0.85f },
            { T::hat, "Charles cerr.", 0, 0.03f, 0.8f, 0, 0.45f }, { T::hat, "Charles abierto", 0, 0.22f, 0.8f, 0, 0.4f, 1 },
            { T::clap, "Clap", 1600, 0.28f, 0.75f, 1, 0.85f }, { T::snare, "Snare", 240, 0.12f, 0.75f, 0.7f, 0.8f },
            { T::woodblock, "Bloque", 1300, 0.06f, 0.6f, 0.2f, 0.6f }, { T::tom, "Tom grave", 110, 0.4f, 0.5f, 0.2f, 0.8f },
            { T::conga, "Perc", 600, 0.12f, 0.7f, 0.4f, 0.65f }, { T::cowbell, "Cencerro", 620, 0.18f, 0.7f, 0, 0.5f },
            { T::shaker, "Shaker", 0, 0.06f, 0.75f, 1, 0.5f }, { T::clave, "Click", 3200, 0.03f, 0.7f, 0, 0.55f },
            { T::iron, "Metal", 1050, 0.15f, 0.7f, 0, 0.5f }, { T::cymbal, "Crash", 0, 1.5f, 0.7f, 1, 0.4f },
            { T::clap, "Clap doble", 1400, 0.35f, 0.6f, 1, 0.8f, 1 }, { T::bass808, "808", 47, 1.4f, 0.55f, 0, 0.95f, 1 } } } },
        { "DANCEHALL - Digital riddim", { {
            { T::kick, "Bombo digital", 60, 0.22f, 0.3f, 0.5f, 1.0f, 0.3f }, { T::rim, "Rim digital", 1600, 0.04f, 0.5f, 0.4f, 0.8f },
            { T::hat, "Charles", 0, 0.03f, 0.4f, 0, 0.5f }, { T::hat, "Charles abierto", 0, 0.18f, 0.4f, 0, 0.45f, 1 },
            { T::clap, "Palmada", 1000, 0.18f, 0.35f, 1, 0.8f }, { T::snare, "Caja", 250, 0.1f, 0.4f, 0.5f, 0.8f },
            { T::woodblock, "Bloque", 900, 0.06f, 0.4f, 0.15f, 0.65f }, { T::tom, "Tom", 170, 0.25f, 0.4f, 0.2f, 0.8f },
            { T::conga, "Conga", 380, 0.18f, 0.5f, 0.3f, 0.7f }, { T::cowbell, "Cencerro", 540, 0.2f, 0.4f, 0, 0.55f },
            { T::shaker, "Shaker", 0, 0.07f, 0.4f, 1, 0.5f }, { T::clave, "Clave", 2200, 0.04f, 0.4f, 0, 0.65f },
            { T::iron, "Hierro", 880, 0.18f, 0.4f, 0, 0.55f }, { T::cymbal, "Crash", 0, 1.0f, 0.4f, 1, 0.45f },
            { T::tom, "Tom agudo", 240, 0.2f, 0.45f, 0.2f, 0.75f }, { T::bass808, "Sub digital", 50, 0.7f, 0.2f, 0, 0.9f } } } },
        { "SOCA - Power soca", { {
            { T::kick, "Bombo 4x4", 54, 0.32f, 0.5f, 0.45f, 1.0f, 0.5f }, { T::snare, "Caja", 225, 0.14f, 0.65f, 0.65f, 0.85f },
            { T::hat, "Charles cerr.", 0, 0.04f, 0.65f, 0, 0.5f }, { T::hat, "Charles abierto", 0, 0.24f, 0.65f, 0, 0.45f, 1 },
            { T::clap, "Palmada", 1350, 0.22f, 0.6f, 1, 0.85f }, { T::iron, "Hierro (iron)", 980, 0.22f, 0.6f, 0, 0.7f },
            { T::iron, "Hierro grave", 720, 0.26f, 0.5f, 0, 0.65f }, { T::cowbell, "Cencerro", 600, 0.22f, 0.6f, 0, 0.6f },
            { T::conga, "Conga", 340, 0.25f, 0.6f, 0.3f, 0.8f }, { T::conga, "Bongo", 520, 0.14f, 0.65f, 0.4f, 0.7f },
            { T::shaker, "Shaker", 0, 0.07f, 0.65f, 1, 0.55f }, { T::tom, "Tom", 140, 0.3f, 0.55f, 0.2f, 0.8f },
            { T::rim, "Rim", 1700, 0.05f, 0.6f, 0.5f, 0.8f }, { T::cymbal, "Crash", 0, 1.4f, 0.65f, 1, 0.45f },
            { T::woodblock, "Bloque", 1200, 0.06f, 0.55f, 0.2f, 0.6f }, { T::bass808, "Bajo", 52, 0.6f, 0.4f, 0, 0.85f } } } },
        { "SOCA - Groovy soca", { {
            { T::kick, "Bombo", 57, 0.28f, 0.4f, 0.3f, 0.95f, 0.4f }, { T::rim, "Rim", 1650, 0.05f, 0.5f, 0.45f, 0.8f },
            { T::hat, "Charles cerr.", 0, 0.045f, 0.5f, 0, 0.5f }, { T::hat, "Charles abierto", 0, 0.28f, 0.5f, 0, 0.45f, 1 },
            { T::clap, "Palmada", 1250, 0.2f, 0.5f, 1, 0.8f }, { T::iron, "Hierro", 940, 0.2f, 0.5f, 0, 0.65f },
            { T::conga, "Conga abierta", 330, 0.28f, 0.5f, 0.25f, 0.8f }, { T::conga, "Conga slap", 355, 0.12f, 0.75f, 0.8f, 0.75f, 1 },
            { T::conga, "Bongo", 510, 0.15f, 0.6f, 0.35f, 0.7f }, { T::cowbell, "Cencerro", 580, 0.24f, 0.5f, 0, 0.55f },
            { T::shaker, "Shaker", 0, 0.08f, 0.5f, 1, 0.55f }, { T::guiro, "Guiro", 0, 0.2f, 0.5f, 1, 0.5f },
            { T::tom, "Tom", 150, 0.3f, 0.45f, 0.2f, 0.8f }, { T::cymbal, "Crash", 0, 1.3f, 0.5f, 1, 0.45f },
            { T::snare, "Caja", 210, 0.15f, 0.5f, 0.55f, 0.8f }, { T::bass808, "Sub", 48, 0.8f, 0.35f, 0, 0.85f } } } },
        { "REGGAE - Roots one drop", { {
            { T::kick, "Bombo one drop", 62, 0.3f, 0.3f, 0.2f, 0.9f, 0.3f }, { T::rim, "Cross-stick", 1450, 0.07f, 0.45f, 0.4f, 0.8f },
            { T::hat, "Charles cerr.", 0, 0.05f, 0.4f, 0, 0.45f }, { T::hat, "Charles abierto", 0, 0.38f, 0.4f, 0, 0.4f, 1 },
            { T::snare, "Caja timbal", 245, 0.22f, 0.4f, 0.45f, 0.8f }, { T::snare, "Caja rimshot", 260, 0.14f, 0.6f, 0.6f, 0.8f, 1 },
            { T::tom, "Tom agudo", 200, 0.3f, 0.4f, 0.15f, 0.8f }, { T::tom, "Tom grave", 120, 0.4f, 0.35f, 0.15f, 0.85f },
            { T::conga, "Nyabinghi", 280, 0.35f, 0.4f, 0.2f, 0.8f }, { T::conga, "Bongo", 480, 0.16f, 0.5f, 0.3f, 0.7f },
            { T::shaker, "Shaker", 0, 0.1f, 0.4f, 1, 0.5f }, { T::cowbell, "Cencerro", 540, 0.25f, 0.4f, 0, 0.5f },
            { T::woodblock, "Bloque", 1000, 0.07f, 0.4f, 0.15f, 0.6f }, { T::cymbal, "Ride", 0, 1.2f, 0.4f, 1, 0.35f, 1 },
            { T::cymbal, "Crash", 0, 1.5f, 0.45f, 1, 0.4f }, { T::clap, "Palmada", 1100, 0.2f, 0.4f, 1, 0.7f } } } },
        { "REGGAE - Steppers", { {
            { T::kick, "Bombo steppers", 58, 0.28f, 0.4f, 0.3f, 1.0f, 0.4f }, { T::rim, "Rim", 1500, 0.06f, 0.5f, 0.45f, 0.8f },
            { T::hat, "Charles cerr.", 0, 0.045f, 0.5f, 0, 0.5f }, { T::hat, "Charles abierto", 0, 0.3f, 0.5f, 0, 0.45f, 1 },
            { T::snare, "Caja", 235, 0.18f, 0.5f, 0.55f, 0.85f }, { T::clap, "Palmada", 1150, 0.22f, 0.45f, 1, 0.75f },
            { T::tom, "Tom agudo", 210, 0.28f, 0.45f, 0.2f, 0.8f }, { T::tom, "Tom grave", 125, 0.38f, 0.4f, 0.2f, 0.85f },
            { T::conga, "Conga", 320, 0.28f, 0.45f, 0.25f, 0.8f }, { T::conga, "Bongo", 490, 0.15f, 0.55f, 0.3f, 0.7f },
            { T::shaker, "Shaker", 0, 0.08f, 0.5f, 1, 0.5f }, { T::cowbell, "Cencerro", 560, 0.22f, 0.5f, 0, 0.5f },
            { T::woodblock, "Bloque", 1050, 0.06f, 0.45f, 0.15f, 0.6f }, { T::cymbal, "Ride", 0, 1.1f, 0.45f, 1, 0.35f, 1 },
            { T::cymbal, "Crash", 0, 1.4f, 0.5f, 1, 0.4f }, { T::bass808, "Sub dub", 45, 1.0f, 0.2f, 0, 0.85f } } } },
        { "REGGAE - Rockers / lovers rock", { {
            { T::kick, "Bombo", 60, 0.26f, 0.35f, 0.25f, 0.9f, 0.35f }, { T::rim, "Cross-stick", 1400, 0.07f, 0.4f, 0.35f, 0.8f },
            { T::hat, "Charles cerr.", 0, 0.05f, 0.4f, 0, 0.45f }, { T::hat, "Charles abierto", 0, 0.34f, 0.4f, 0, 0.4f, 1 },
            { T::snare, "Caja", 230, 0.2f, 0.45f, 0.5f, 0.8f }, { T::snare, "Caja con eco", 230, 0.35f, 0.45f, 0.5f, 0.75f },
            { T::tom, "Tom agudo", 190, 0.3f, 0.4f, 0.15f, 0.8f }, { T::tom, "Tom grave", 115, 0.42f, 0.35f, 0.15f, 0.85f },
            { T::conga, "Conga", 310, 0.3f, 0.4f, 0.2f, 0.8f }, { T::conga, "Bongo", 470, 0.17f, 0.5f, 0.25f, 0.7f },
            { T::shaker, "Shaker", 0, 0.1f, 0.4f, 1, 0.5f }, { T::cowbell, "Cencerro", 520, 0.26f, 0.4f, 0, 0.5f },
            { T::clave, "Clave", 2200, 0.05f, 0.4f, 0, 0.65f }, { T::cymbal, "Ride", 0, 1.2f, 0.4f, 1, 0.35f, 1 },
            { T::cymbal, "Crash", 0, 1.4f, 0.45f, 1, 0.4f }, { T::clap, "Palmada", 1100, 0.2f, 0.4f, 1, 0.7f } } } },
    };
    constexpr int numKits = (int) std::size (kits);

    float sat (float x, float d) { return d <= 0.0f ? x : std::tanh (x * (1.0f + d * 4.0f)) / std::tanh (1.0f + d * 4.0f); }

    // biquad simple (RBJ)
    struct BQ
    {
        float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
        void bp (double sr, double f, double q)
        {
            const double w = MathConstants<double>::twoPi * jlimit (20.0, sr * 0.45, f) / sr, al = std::sin (w) / (2.0 * q), a0 = 1.0 + al;
            b0 = (float) (al / a0); b1 = 0; b2 = (float) (-al / a0); a1 = (float) (-2.0 * std::cos (w) / a0); a2 = (float) ((1.0 - al) / a0);
        }
        void hp (double sr, double f, double q = 0.707)
        {
            const double w = MathConstants<double>::twoPi * jlimit (20.0, sr * 0.45, f) / sr, al = std::sin (w) / (2.0 * q), c = std::cos (w), a0 = 1.0 + al;
            b0 = (float) ((1 + c) / 2 / a0); b1 = (float) (-(1 + c) / a0); b2 = b0; a1 = (float) (-2 * c / a0); a2 = (float) ((1 - al) / a0);
        }
        void lp (double sr, double f, double q = 0.707)
        {
            const double w = MathConstants<double>::twoPi * jlimit (20.0, sr * 0.45, f) / sr, al = std::sin (w) / (2.0 * q), c = std::cos (w), a0 = 1.0 + al;
            b0 = (float) ((1 - c) / 2 / a0); b1 = (float) ((1 - c) / a0); b2 = b0; a1 = (float) (-2 * c / a0); a2 = (float) ((1 - al) / a0);
        }
        float operator() (float x) { const float y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
    };

    AudioBuffer<float> render (const V& v, double sr, uint32 seed)
    {
        const float len = jlimit (0.05f, 4.0f, v.decay * (v.type == T::bass808 || v.type == T::cymbal ? 1.3f : 2.6f) + 0.05f);
        const int n = (int) (len * sr);
        AudioBuffer<float> out (1, n);
        out.clear();
        float* y = out.getWritePointer (0);
        Random rng ((int64) seed);
        auto white = [&rng] { return rng.nextFloat() * 2.0f - 1.0f; };
        auto envAt = [&] (double t, double d) { return (float) std::exp (-t / jmax (1.0e-3, (double) d)); };
        const double dt = 1.0 / sr;
        switch (v.type)
        {
            case T::kick:
            case T::bass808:
            case T::tom:
            {
                // seno con barrido de tono (bombo dembow: corto y redondo; 808: largo)
                const double f0 = v.f, sweep = v.type == T::tom ? 1.6 : 2.5 + v.extra * 4.0, sweepT = v.type == T::bass808 ? 0.06 : 0.03 + v.extra * 0.02;
                double ph = 0;
                BQ click; click.hp (sr, 2500);
                for (int i = 0; i < n; ++i)
                {
                    const double t = i * dt;
                    const double f = f0 * (1.0 + (sweep - 1.0) * std::exp (-t / sweepT));
                    ph += f * dt;
                    float s = (float) std::sin (MathConstants<double>::twoPi * ph) * envAt (t, v.decay);
                    if (v.type != T::bass808) s += click (white()) * v.noise * envAt (t, 0.004) * 0.8f;
                    if (v.type == T::tom) s += white() * 0.05f * envAt (t, 0.03);
                    y[i] = sat (s, v.tone * (v.type == T::bass808 ? 0.8f : 0.5f));
                }
                break;
            }
            case T::snare:
            {
                double p1 = 0, p2 = 0;
                BQ hp; hp.hp (sr, 1200 + v.tone * 2500);
                BQ bp; bp.bp (sr, 4000 + v.tone * 3000, 0.6);
                for (int i = 0; i < n; ++i)
                {
                    const double t = i * dt;
                    p1 += v.f * (1.0 + 0.5 * std::exp (-t / 0.01)) * dt;
                    p2 += v.f * 1.6 * dt;
                    const float tone = (float) (std::sin (MathConstants<double>::twoPi * p1) * 0.7 + std::sin (MathConstants<double>::twoPi * p2) * 0.3) * envAt (t, v.decay * 0.35);
                    const float nz = (hp (white()) * 0.7f + bp (white()) * 0.3f) * envAt (t, v.decay * (v.extra > 0 ? 0.6 : 1.0));
                    y[i] = sat (tone * (1.0f - v.noise * 0.5f) + nz * v.noise * 1.4f, 0.2f);
                }
                break;
            }
            case T::rim:
            {
                // golpe de aro / cross-stick: dos resonancias muy cortas y un clic de madera
                BQ r1, r2; r1.bp (sr, v.f, 8); r2.bp (sr, v.f * 0.38, 6);
                for (int i = 0; i < n; ++i)
                {
                    const double t = i * dt;
                    const float ex = (i < 40 ? white() : 0.0f) + (i == 0 ? 1.0f : 0.0f);
                    y[i] = (r1 (ex) * 5.0f + r2 (ex) * 3.0f * (1.0f - v.tone * 0.5f)) * envAt (t, v.decay) + white() * v.noise * 0.3f * envAt (t, 0.006);
                }
                break;
            }
            case T::clap:
            {
                BQ bp; bp.bp (sr, v.f + v.tone * 600, 1.2);
                const double bursts[] = { 0.0, 0.009, 0.019, 0.031 };
                for (int i = 0; i < n; ++i)
                {
                    const double t = i * dt;
                    float e = 0;
                    for (double b : bursts) if (t >= b) e = jmax (e, (float) std::exp (-(t - b) / 0.007));
                    e = jmax (e, t >= 0.031 ? (float) std::exp (-(t - 0.031) / v.decay) * 0.7f : 0.0f);
                    if (v.extra > 0 && t > 0.09) e = jmax (e, (float) std::exp (-(t - 0.09) / (v.decay * 0.6)) * 0.6f);
                    y[i] = bp (white()) * e * 2.2f;
                }
                break;
            }
            case T::hat:
            case T::cymbal:
            {
                // seis osciladores cuadrados inarmonicos + filtros (charles metalico)
                const double fr[] = { 205.3, 304.4, 369.6, 522.7, 540.0, 800.0 };
                double ph[6] {};
                const double mul = v.type == T::cymbal ? 1.15 : 1.0 + v.tone * 0.25;
                BQ bp; bp.bp (sr, v.type == T::cymbal ? 7000 : 9000 + v.tone * 2000, 0.8);
                BQ hp; hp.hp (sr, v.type == T::cymbal ? 4000 : 6500);
                const double d = v.extra > 0 && v.type == T::hat ? v.decay : v.decay;
                for (int i = 0; i < n; ++i)
                {
                    const double t = i * dt;
                    float s = 0;
                    for (int k = 0; k < 6; ++k) { ph[k] += fr[k] * mul * dt; s += (ph[k] - std::floor (ph[k])) < 0.5 ? 1.0f : -1.0f; }
                    s = s / 6.0f + white() * (v.type == T::cymbal ? 0.6f : 0.25f);
                    y[i] = hp (bp (s)) * 3.0f * envAt (t, d) * (v.type == T::cymbal ? (float) (1.0 - std::exp (-t / 0.002)) : 1.0f);
                }
                break;
            }
            case T::conga:
            {
                // membrana: modos (1, 1.59, 2.14) con caida de tono inicial; slap = chasquido agudo; tapada = muy corta
                const double ratios[] = { 1.0, 1.59, 2.14, 2.65 };
                const float amps[] = { 1.0f, 0.45f * v.tone, 0.25f * v.tone, 0.12f * v.tone };
                double ph[4] {};
                const bool slap = v.extra >= 1 && v.extra < 2, muted = v.extra >= 2;
                BQ hp; hp.hp (sr, 2500);
                for (int i = 0; i < n; ++i)
                {
                    const double t = i * dt;
                    const double bend = 1.0 + 0.12 * std::exp (-t / 0.012);
                    float s = 0;
                    for (int k = 0; k < 4; ++k)
                    {
                        ph[k] += v.f * ratios[k] * bend * dt;
                        s += (float) std::sin (MathConstants<double>::twoPi * ph[k]) * amps[k] * envAt (t, v.decay / (1.0 + k * (slap ? 1.8 : 0.9)));
                    }
                    if (muted) s *= envAt (t, 0.03);
                    s += hp (white()) * v.noise * (slap ? 1.5f : 0.5f) * envAt (t, slap ? 0.02 : 0.006);
                    y[i] = sat (s, 0.15f);
                }
                break;
            }
            case T::timbal:
            {
                // timbal: membrana tensa y cuerpo metalico que suena (o el golpe en la paila)
                const double part[] = { 1.0, 1.51, 2.08, 2.81, 3.47 };
                double ph[5] {};
                BQ hp; hp.hp (sr, 3000);
                const bool paila = v.extra >= 1;
                for (int i = 0; i < n; ++i)
                {
                    const double t = i * dt;
                    float s = 0;
                    for (int k = 0; k < 5; ++k)
                    {
                        ph[k] += v.f * part[k] * (1.0 + 0.05 * std::exp (-t / 0.01)) * dt;
                        s += (float) std::sin (MathConstants<double>::twoPi * ph[k]) * (k == 0 ? 1.0f : v.tone * 0.5f / k) * envAt (t, v.decay / (1.0 + k * 0.5));
                    }
                    if (paila) s = s * 0.3f * envAt (t, 0.02);
                    s += hp (white()) * v.noise * envAt (t, paila ? 0.03 : 0.01) * (paila ? 1.2f : 0.6f);
                    y[i] = sat (s, 0.2f);
                }
                break;
            }
            case T::cowbell:
            {
                double p1 = 0, p2 = 0;
                BQ bp; bp.bp (sr, v.f * 1.6, 1.6);
                for (int i = 0; i < n; ++i)
                {
                    const double t = i * dt;
                    p1 += v.f * dt; p2 += v.f * 1.48 * dt;
                    const float s = ((p1 - std::floor (p1)) < 0.5 ? 1.0f : -1.0f) * 0.5f + ((p2 - std::floor (p2)) < 0.5 ? 1.0f : -1.0f) * 0.5f;
                    y[i] = bp (s) * 1.8f * (0.6f * envAt (t, 0.015) + 0.4f * envAt (t, v.decay));
                }
                break;
            }
            case T::clave:
            case T::woodblock:
            case T::cascara:
            {
                // madera: resonancia aguda muy corta (clave) o media (bloque / cascara del timbal)
                BQ r1, r2; r1.bp (sr, v.f, v.type == T::clave ? 30 : 12); r2.bp (sr, v.f * 2.7, 10);
                for (int i = 0; i < n; ++i)
                {
                    const double t = i * dt;
                    const float ex = i < 12 ? white() + (i == 0 ? 2.0f : 0.0f) : 0.0f;
                    y[i] = (r1 (ex) * 6.0f + r2 (ex) * 2.0f * v.tone) * envAt (t, v.decay) + white() * v.noise * 0.2f * envAt (t, 0.004);
                }
                break;
            }
            case T::guiro:
            {
                // guiro: raspado = rafaga de micro-golpes filtrados cada vez mas rapidos
                BQ bp; bp.bp (sr, 3500 + v.tone * 2000, 2.0);
                double next = 0, rate = 70;
                for (int i = 0; i < n; ++i)
                {
                    const double t = i * dt;
                    float ex = 0;
                    if (t >= next && t < v.decay) { ex = 1.0f; next = t + 1.0 / rate; rate *= 1.03; }
                    const float body = bp (ex + white() * 0.15f) * 3.0f;
                    y[i] = body * (t < v.decay ? 1.0f : envAt (t - v.decay, 0.01));
                }
                break;
            }
            case T::shaker:
            {
                BQ hp; hp.hp (sr, 4500 + v.tone * 3000);
                BQ bp; bp.bp (sr, 8000, 1.0);
                for (int i = 0; i < n; ++i)
                {
                    const double t = i * dt;
                    float e = (float) (1.0 - std::exp (-t / 0.008)) * envAt (t, v.decay);
                    if (v.extra > 0) e = jmax (e, t > 0.07 ? (float) (envAt (t - 0.07, v.decay) * 0.6) : 0.0f);   // chekere: dos sacudidas
                    y[i] = (hp (white()) * 0.7f + bp (white()) * 0.5f) * e * 1.4f;
                }
                break;
            }
            case T::iron:
            {
                // "iron" de la soca (tambor de freno): parciales inarmonicos brillantes
                const double part[] = { 1.0, 2.29, 3.41, 4.17, 5.43 };
                double ph[5] {};
                for (int i = 0; i < n; ++i)
                {
                    const double t = i * dt;
                    float s = 0;
                    for (int k = 0; k < 5; ++k) { ph[k] += v.f * part[k] * dt; s += (float) std::sin (MathConstants<double>::twoPi * ph[k]) / (1.0f + k * (1.0f - v.tone)) * envAt (t, v.decay / (1.0 + k * 0.3)); }
                    s += white() * 0.2f * envAt (t, 0.005);
                    y[i] = s * 0.6f;
                }
                break;
            }
        }
        // normaliza al nivel del sonido y suaviza el final
        const float pk = out.getMagnitude (0, n);
        if (pk > 0.0f) out.applyGain (v.gain * 0.95f / pk);
        const int fade = jmin (n, (int) (sr * 0.01));
        out.applyGainRamp (n - fade, fade, 1.0f, 0.0f);
        return out;
    }
}

StringArray latinKitNames()
{
    StringArray s;
    for (auto& k : kits) s.add (k.name);
    return s;
}

StringArray latinSoundNames (int kit)
{
    StringArray s;
    const auto& k = kits[(size_t) jlimit (0, numKits - 1, kit)];
    for (auto& v : k.v) s.add (v.name);
    return s;
}

AudioBuffer<float> renderLatinSound (int kit, int slot, double sr)
{
    const auto& k = kits[(size_t) jlimit (0, numKits - 1, kit)];
    auto mono = render (k.v[(size_t) jlimit (0, 15, slot)], sr, (uint32) (kit * 97 + slot * 13 + 1));
    AudioBuffer<float> st (2, mono.getNumSamples());
    st.copyFrom (0, 0, mono, 0, 0, mono.getNumSamples());
    st.copyFrom (1, 0, mono, 0, 0, mono.getNumSamples());
    return st;
}

void loadLatinSound (SequencerEngine& eng, int kit, int slot, int pad)
{
    if (! isPositiveAndBelow (pad, PadSampler::numPads)) return;
    auto& s = eng.getDrumSampler();
    const auto& k = kits[(size_t) jlimit (0, numKits - 1, kit)];
    const auto& v = k.v[(size_t) jlimit (0, 15, slot)];
    s.setPadSample (pad, renderLatinSound (kit, slot, 44100.0), 44100.0, v.name);
    auto p = s.getPad (pad);
    p.sourcePath = {};
    // charles cerrado corta al abierto (como el kit nativo)
    p.muteGroup = v.type == T::hat ? 1 : 0;
    s.setPad (pad, p);
}

void loadLatinKit (SequencerEngine& eng, int kit, int firstPad)
{
    for (int i = 0; i < 16 && firstPad + i < PadSampler::numPads; ++i)
        loadLatinSound (eng, kit, i, firstPad + i);
}
}
