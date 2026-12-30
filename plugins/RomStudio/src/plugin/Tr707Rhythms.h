// 64 ritmos de muestra para la TR-707, escritos para XStudio. Cada letra es un sonido y sus 4 cifras los 16 pasos (el primero, el bit alto):
// b bombo 1, B bombo 2, s caja 1, S caja 2, l m h toms, r aro, w cencerro, p palmas, t pandereta, c charles cerrado, o abierto, x plato, d ride, a acento
#pragma once
#include <cstddef>
#include <cstdint>

namespace tr707
{
struct Rhythm { const char* name; int bpm; const char* steps; };
constexpr struct { char letter; int plane; uint8_t bit; const char* name; int key; } kSounds[16] = {
    { 'a', 2, 0x01, "ACENTO", -1 }, { 'b', 0, 0x01, "BASS DRUM 1", 0 }, { 'B', 1, 0x01, "BASS DRUM 2", 1 }, { 's', 0, 0x02, "SNARE 1", 2 }, { 'S', 1, 0x02, "SNARE 2", 3 }, { 'l', 0, 0x04, "LOW TOM", 4 }, { 'm', 0, 0x08, "MID TOM", 5 }, { 'h', 0, 0x10, "HI TOM", 6 },
    { 'r', 0, 0x40, "RIM SHOT", 7 }, { 'w', 1, 0x40, "COWBELL", 8 }, { 'p', 0, 0x80, "HAND CLAP", 9 }, { 't', 1, 0x80, "TAMBOURINE", 10 }, { 'c', 0, 0x20, "HI-HAT CERRADO", 11 }, { 'o', 1, 0x20, "HI-HAT ABIERTO", 13 }, { 'x', 2, 0x04, "CRASH", 14 }, { 'd', 2, 0x08, "RIDE", 15 } };
// donde guarda la maquina el paso s del patron p (0-63) de cada sonido: acento, plato y ride de C y D comparten octeto con los de A y B
struct Cell { size_t at; uint8_t bit; };
inline Cell cell (int p, int s, int sound) { const auto& k = kSounds[sound]; const int g = p >> 4; return k.plane < 2 ? Cell { size_t (g * 0x200 + k.plane * 0x100 + (p & 15) * 16 + s), k.bit } : Cell { size_t (0x800 + (g & 1) * 0x100 + (p & 15) * 16 + s), uint8_t (g > 1 ? k.bit << 4 : k.bit) }; }
constexpr const char* kGroups[4] = { "A  Reggae y dancehall", "B  Pop, rock, funk y hip hop", "C  House, electro y techno", "D  Latinos, tambores y remates" };
constexpr Rhythm kRhythms[64] = {
    { "One drop", 76, "b0080 r0080 cAAAA" }, { "One drop 2", 78, "b0081 r0880 cBABA o0002" }, { "Steppers", 140, "b8888 r0080 cAAAA" }, { "Rockers", 80, "b8080 s0080 cAAA8 o0002" }, { "Dancehall digital", 92, "b8200 r1208 cAAAA" }, { "Dancehall 90", 96, "b9048 p1208 cAAAA" }, { "Dancehall rapido", 104, "b9294 s0202 cFFFF" }, { "Bogle", 98, "b8888 p1212 c2222" },
    { "Hip hop reggae", 90, "b80A0 s0808 cAAAA" }, { "Lovers hop", 88, "b90A8 s0809 p0008 cAEAA o0200" }, { "Reggae house", 118, "b8888 p0808 cDDDD o2222" }, { "Soca", 120, "b8888 s0809 r2492 c2222" }, { "Funky ragga", 100, "bA224 s094A cAAAA" }, { "Lento con aro", 84, "b82A0 s0808 r2424 cFFFF" }, { "Dub", 72, "b8000 s0080 r1228 c2222" }, { "Remate reggae", 90, "bAAAF s00AF c8888 x8000" },
    { "Pop 1", 120, "b8080 s0808 cAAAA" }, { "Pop 2", 116, "b80A0 s0808 p0808 cAAAA o0002" }, { "Pop con pandereta", 122, "b8280 s0808 cAAAA t2222" }, { "Balada", 74, "b8020 s0808 cAAAA d0000 a8080" }, { "Rock 1", 118, "bA0A0 S0808 cAAAA x8000" }, { "Rock 2", 126, "b8220 S0808 d8888 cAAAA" }, { "Rock medio tiempo", 92, "b82A2 S0080 cAAAA" }, { "New wave", 138, "b8888 s0808 c2222 oAAAA" },
    { "Funk 1", 104, "bA120 s0849 cAAAA o0008" }, { "Funk 2", 100, "b9024 s0908 cFFFF o0200 w2222" }, { "Hip hop viejo", 94, "b8120 s0808 cAAAA w8A28" }, { "Hip hop 2", 90, "bA090 S0808 cBABA" }, { "Hip hop roto", 86, "b9142 S0809 cAAAA o0002" }, { "Go-go", 98, "b90A0 s0808 w8924 cAAAA t2222" }, { "R&B", 96, "b8124 s0808 p0808 cEEEE" }, { "Remate rock", 118, "b8888 S00F0 h0F00 l000F x8000" },
    { "House 1", 122, "b8888 p0808 c2222 o2222" }, { "House 2", 124, "b8888 p0808 cFFFF o2222 r2494" }, { "House profundo", 118, "b8888 p0808 c5555 o2222 r0912" }, { "House con vaquera", 126, "b8888 s0808 o2222 w9292" }, { "Garage", 126, "b8888 s0808 c4545 o2222 t1111" }, { "Techno 1", 130, "b8888 c2222 r9249" }, { "Techno 2", 134, "B8888 cFFFF o2222 p0800" }, { "Acid", 126, "b8888 p0808 cBBBB o2222 lA014" },
    { "Electro 1", 112, "b8024 s0808 cAAAA w0A05" }, { "Electro 2", 118, "b8122 S0808 p0808 cFFFF" }, { "Freestyle", 116, "b8092 s0808 p0808 cAAAA w9254" }, { "Italo disco", 124, "b8888 s0808 p0808 oAAAA h0003 l0C00" }, { "Hi-NRG", 132, "b8888 s0808 o2222 cDDDD w8888" }, { "New beat", 110, "b8888 S0808 c2222 p0002" }, { "Break", 132, "bA030 s0849 cAAAA" }, { "Remate dance", 124, "b8888 sAAFF pAAFF x8000" },
    { "Reggaeton", 92, "b8888 s1212 cAAAA" }, { "Dembow", 112, "b8888 S1212 r1212 cFFFF" }, { "Reggaeton 2", 94, "b8898 s1213 p1212 cAAAA o0002" }, { "Merengue house", 126, "b8888 s0A0F tFFFF w8888" }, { "Salsa campana", 96, "r9228 w8AAA l0003 h0008" }, { "Cha cha", 120, "w8888 r9000 h000C l0003 cAAAA b8080" }, { "Bossa nova", 128, "bB3B3 r9124 cFFFF" }, { "Samba", 104, "bB9B9 tFFFF r9492 s2B2B" },
    { "Bomba", 100, "b8208 l2492 r8888 h0100" }, { "Plena", 104, "h9228 l0820 t8888 b8080" }, { "Songo", 100, "b1212 s0828 w8888 h0045 cAAAA" }, { "Afro 6 (12 pasos)", 110, "bA490 wAD50 r0820" }, { "Tambores 1", 100, "b8888 h3000 m0300 l0033 r8080" }, { "Tambores 2", 116, "bA0A0 hF000 m0F00 l00F0 S000F" }, { "Redoble", 100, "s8AFF a8888 x8000" }, { "Final", 100, "b8080 x8080 S0F0F l00F0" } };
}
