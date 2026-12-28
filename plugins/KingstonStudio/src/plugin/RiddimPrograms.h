// Que programa de la M1 y de la Triton hace de cada sonido de los riddims (por su nombre y midiendo lo fuerte que suena)
#pragma once
#include <string>
#include "../../../RomStudio/src/core/RiddimKit.h"
namespace romwaves
{
struct Program { int bank, number; float loud; int shift; };      // loud: energia medida tocando fuerte su nota; shift: octavas
enum class Role { Drums, Percussion, Shout, BassFinger, BassShort, BassUpright, BassDeep, BassDigital, BassMoog, BassFretless, BassSlap, Piano, HousePiano, ElectricGrand, Guitar, MutedGuitar, ReverseGuitar, Organ, Bubble, Wurli, Pizzicato, Clavi, Stab, Brass, LongBrass, Alto, Tenor, Trumpet, MutedTrumpet, Trombone, Clarinet, Harmonica, Flute, Strings, Mellotron, Bell, Marimba, Spring, Agogo, Count };
inline Role roleOf (const rid::Score& s, int c)
{
    const auto &src = s.source[(size_t) c], &l = s.label[(size_t) c]; const auto has = [] (const std::string& a, const char* b) { return a.find (b) != std::string::npos; }; if (c == rid::Perc) return Role::Percussion; if (c == rid::Shout) return Role::Shout; if (c < rid::Bass) return Role::Drums;
    if (c == rid::Bass) return has (l, "Digital") ? Role::BassDigital : has (l, "Moog") ? Role::BassMoog : has (l, "Fretless") ? Role::BassFretless : has (l, "Slap") ? Role::BassSlap : has (l, "Sub") || has (l, "Profundo") || has (l, "Oscuro") || has (l, "Redondo") ? Role::BassDeep : has (src, "Contrabajo") ? Role::BassUpright : has (src, "Corto") ? Role::BassShort : Role::BassFinger;
    if (has (l, "Bubble")) return Role::Bubble; if (has (l, "House")) return Role::HousePiano; if (has (l, "Clavi")) return Role::Clavi; if (has (l, "Stab") || has (l, "Golpe")) return Role::Stab; struct K { const char* s; Role r; };
    static const K k[] = { { "Piano de Cola", Role::Piano }, { "CP80", Role::ElectricGrand }, { "Guitarra Limpia", Role::Guitar }, { "Guitarra Tapada", Role::MutedGuitar }, { "Guitarra al", Role::ReverseGuitar }, { "Organ", Role::Organ }, { "Wurl", Role::Wurli }, { "Pizz", Role::Pizzicato }, { "Metales C", Role::Brass }, { "Metales L", Role::LongBrass }, { "Saxo A", Role::Alto }, { "Saxo T", Role::Tenor }, { "Sordina", Role::MutedTrumpet }, { "Trompeta", Role::Trumpet }, { "Trombon", Role::Trombone }, { "Clarinete", Role::Clarinet }, { "Armonica", Role::Harmonica }, { "Flauta", Role::Flute }, { "Mellotron", Role::Mellotron }, { "Cuerdas", Role::Strings }, { "Campana", Role::Bell }, { "Marimba", Role::Marimba }, { "Muelle", Role::Spring }, { "Agogo", Role::Agogo } }; for (const auto& x : k) if (has (src, x.s)) return x.r; return Role::Piano;
}
struct Drum { int program, note; float loud; }; const Drum* drumOf (bool m1, const std::string& sound); std::string drumSound (const rid::Score&, int channel, int note, float& gain);      // que golpe es (los juegos de percusion y redobles van por nota)
float soundLoudness (const std::string& source, float note);
extern const Program kTritonPrograms[(int) Role::Count]; extern const Program kM1Programs[(int) Role::Count];
}
