#include "seq/SongTools.h"
#include "seq/NativeSynths.h"
#include <set>

namespace syntri::seq
{
using namespace juce;

int splitClipByChannels (SequencerEngine& eng, int clipId, bool splitPads)
{
    auto& song = eng.editSong();
    auto it = std::find_if (song.clips.begin(), song.clips.end(), [clipId] (auto& x) { return x.id == clipId; });
    if (it == song.clips.end() || it->channel >= 0) return 0;
    const auto src = *it;
    const auto& seqs = eng.getSequences();
    if (! isPositiveAndBelow (src.sequence, (int) seqs.size())) return 0;
    const auto& sq = seqs[(size_t) src.sequence];
    struct Part { int channel, note; };
    std::vector<Part> parts;
    std::set<int> chans, notes;
    for (auto& t : sq.tracks)
        if (! t.notes.empty())
        {
            chans.insert (t.program);
            if (t.program == 0) for (auto& n : t.notes) notes.insert (n.note);
        }
    for (int ch : chans)
    {
        if (ch == 0 && splitPads) for (int n : notes) parts.push_back ({ 0, n });
        else parts.push_back ({ ch, -1 });
    }
    if (parts.size() <= 1)
    {
        if (parts.size() == 1) { it->channel = parts[0].channel; it->note = parts[0].note; }
        return (int) parts.size();
    }
    song.clips.erase (it);
    // pista libre (sin bloques en ese tramo), empezando por la del bloque original
    auto isFree = [&song] (int track, int s, int e) {
        for (auto& c : song.clips)
            if (c.track == track && c.start < e && c.end() > s) return false;
        return true;
    };
    int created = 0, t = src.track;
    for (auto& p : parts)
    {
        while (t < song.numTracks && ! isFree (t, src.start, src.end())) ++t;
        if (t >= song.numTracks)
        {
            if (song.numTracks >= 64) break;
            t = song.numTracks++;
        }
        auto c = src;
        c.channel = p.channel;
        c.note = p.note;
        c.track = t;
        c.id = eng.nextClipId();
        song.clips.push_back (c);
        if (isPositiveAndBelow (t, (int) song.trackNames.size()) && song.trackNames[(size_t) t].isEmpty())
        {
            String nm;
            if (p.note >= 0) nm = "Pad " + String::charToString ((juce_wchar) ('A' + (p.note - PadSampler::baseNote) / 16)) + String ((p.note - PadSampler::baseNote) % 16 + 1).paddedLeft ('0', 2) + " " + eng.getDrumSampler().getPad (p.note - PadSampler::baseNote).name;
            else if (p.channel == 0) nm = "Bateria (pads)";
            else if (auto* inst = eng.getInstrument (p.channel))
            {
                nm = inst->getTypeName();
                if (auto* pi = dynamic_cast<ParamInstrument*> (inst)) nm = pi->presetName;
            }
            song.trackNames[(size_t) t] = nm;
        }
        ++created;
        ++t;
    }
    return created;
}

void quantizeSong (Song& song, int grid)
{
    if (grid <= 1) return;
    auto q = [grid] (int64 t) { return (int64) (std::floor ((double) t / grid + 0.5) * grid); };
    for (auto& c : song.clips)
    {
        const int64 st = jmax ((int64) 0, q (c.start));
        const int64 e = jmax (st + grid, q (c.end()));
        c.start = (int) st;
        c.length = (int) (e - st);
    }
    for (auto& a : song.automation)
    {
        for (auto& p : a.points) p.first = jmax ((int64) 0, q (p.first));
        std::stable_sort (a.points.begin(), a.points.end(), [] (auto& x, auto& y) { return x.first < y.first; });
        // un solo punto por posicion (se queda el ultimo)
        std::vector<std::pair<int64, float>> out;
        for (auto& p : a.points)
        {
            if (! out.empty() && out.back().first == p.first) out.back() = p;
            else out.push_back (p);
        }
        a.points = std::move (out);
    }
}
int copyTracks (SequencerEngine& eng, int from, int to, const std::vector<int>& channels, bool replace, bool withAutomation)
{
    auto& v = eng.edit();
    if (! isPositiveAndBelow (from, (int) v.size()) || ! isPositiveAndBelow (to, (int) v.size()) || from == to) return 0;
    eng.ensureTracks();
    const auto src = v[(size_t) from]; // copia: el destino puede crecer
    auto& dst = v[(size_t) to];
    const int64 dstLen = std::max<int64> (1, dst.lengthTicks());
    int copied = 0;
    for (int ch : channels)
    {
        if (! isPositiveAndBelow (ch, (int) src.tracks.size()) || ! isPositiveAndBelow (ch, (int) dst.tracks.size())) continue;
        auto& dt = dst.tracks[(size_t) ch];
        if (replace) dt.notes.clear();
        for (auto n : src.tracks[(size_t) ch].notes)
        {
            if (n.tick >= dstLen) continue; // el patron destino es mas corto
            n.id = eng.nextNoteId();
            dt.notes.push_back (n);
            ++copied;
        }
        dt.sort();
        if (withAutomation)
        {
            if (replace)
                dst.automation.erase (std::remove_if (dst.automation.begin(), dst.automation.end(), [ch] (const SeqAutomation& a) { return a.channel == ch; }),
                                      dst.automation.end());
            for (auto& a : src.automation)
                if (a.channel == ch) dst.automation.push_back (a);
        }
    }
    eng.commit();
    return copied;
}

}
