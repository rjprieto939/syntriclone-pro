#include "SamplerRiddims.h"
#include "MpcDisk.h"
#include "RomWaves.h"
#include "../../../RomStudio/src/plugin/Emulators.h"
#include <set>
namespace romwaves
{
bool samplerRiddim (int index, int rate, int most, double seconds, double longest, SamplerRiddim& o)
{
    if (! riddim (index, o.score)) return false; const auto kit = riddimKit (o.score, xstudio::userBank, rate, longest); o.chops = rid::chop (o.score, kit, rate, most, seconds); return ! o.chops.chops.empty();
}
bool mpc3000Riddim (int index, const juce::File& disk, juce::String& message)
{
    SamplerRiddim r; if (! samplerRiddim (index, 44100, 64, 60, 4.0, r)) { message = "No pude preparar el riddim"; return false; } const auto& s = r.score; const auto& c = r.chops; const juce::String title (juce::CharPointer_UTF8 (s.name.c_str()));
    // cada sonido en su pad: los de bateria en su nota de siempre, el resto por orden en los bancos A-D
    std::vector<int> pad (c.chops.size(), -1); std::array<bool, 64> used {}; const auto padOf = [] (int note) { for (int p = 0; p < 64; ++p) if (mpcdisk::MpcDisk::noteForPad (p) == note) return p; return -1; };
    for (size_t i = 0; i < pad.size(); ++i) { const int ch = c.chops[i].channel, want = ch == rid::Kick ? 36 : ch == rid::Snare ? 38 : ch == rid::Clap ? 39 : ch == rid::Hat ? 42 : ch == rid::OpenHat ? 46 : -1; if (want > 0) if (const int p = padOf (want); p >= 0 && ! used[(size_t) p]) { pad[i] = p; used[(size_t) p] = true; } } int next = 0; for (auto& p : pad) if (p < 0) { while (next < 64 && used[(size_t) next]) ++next; if (next < 64) { p = next; used[(size_t) next] = true; } }
    mpcdisk::MpcProgram g; g.name = "RIDDIM"; float top = 0.0001f; for (const auto& x : c.chops) top = std::max (top, x.gain); std::array<int, 64> level; level.fill (100); std::set<juce::String> names;
    for (size_t i = 0; i < c.chops.size(); ++i) { if (pad[i] < 0) continue; const auto& x = c.chops[i]; mpcdisk::MpcSound z; z.name = mpcdisk::MpcDisk::cleanName (x.name); z.pcm.assign (x.s.l.begin(), x.s.l.end()); z.volume = 100; for (auto& v : z.pcm) v = (int16_t) juce::roundToInt ((float) v * 0.95f * x.gain / top); level[(size_t) (mpcdisk::MpcDisk::noteForPad (pad[i]) - 35)] = 100; g.pads.push_back ({ pad[i], (int) g.sounds.size() }); g.sounds.push_back (std::move (z)); }
    std::vector<rid::Mpc60Seq> seqs; std::array<int, rid::kChannels> track; track.fill (-1); std::vector<std::string> tracks; for (int ch = 0; ch < rid::kChannels; ++ch) for (const auto& x : c.chops) if (x.channel == ch && track[(size_t) ch] < 0) { track[(size_t) ch] = (int) tracks.size(); tracks.push_back (rid::channelName (ch)); }
    const auto fill = [&] (rid::Mpc60Seq& q, size_t p, int from) { for (const auto& h : c.parts[p]) { const auto& x = c.chops[(size_t) h.chop]; if (pad[(size_t) h.chop] < 0) continue; const int step = rid::grid (s, s.parts[p], x.channel, 96); q.hits.push_back ({ from * 384 + rid::place (s, h.tick, 96, step), track[(size_t) x.channel], mpcdisk::MpcDisk::noteForPad (pad[(size_t) h.chop]), h.vel, 64, h.len / 2 }); } };
    rid::Mpc60Seq all; all.name = s.name; all.bpm = s.bpm; all.bars = 0; all.tracks = tracks; std::vector<std::pair<int, int>> song; for (auto [a, times] : s.song) if (a >= 0 && a < (int) s.parts.size()) { for (int k = 0; k < times; ++k) { fill (all, (size_t) a, all.bars); all.bars += s.parts[(size_t) a].bars; } song.push_back ({ a + 1, times }); } seqs.push_back (std::move (all));
    for (size_t p = 0; p < s.parts.size(); ++p) { rid::Mpc60Seq q; q.name = s.parts[p].name; q.bars = s.parts[p].bars; q.bpm = s.bpm; q.tracks = tracks; fill (q, p, 0); seqs.push_back (std::move (q)); }
    mpcdisk::MpcDisk d; disk.deleteFile(); if (! d.open (disk, message) || ! d.addProgram (g, true, message)) return false; if (! d.addFile ("STARTUP", "ALL", rid::mpc3000All (seqs, song, level))) { message = "No cabe en el disco de la MPC3000"; return false; } if (! d.save (message)) return false;
    message = "Riddim " + title + ": secuencia 1, la cancion entera; 2 a " + juce::String ((int) seqs.size()) + ", cada parte; " + juce::String ((int) g.sounds.size()) + " sonidos en los pads"; return true;
}
}
