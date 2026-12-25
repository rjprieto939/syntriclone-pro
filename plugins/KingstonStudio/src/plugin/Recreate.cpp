#include "plugin/Recreate.h"
#include "plugin/EmuSounds.h"
#include "core/FromRecord.h"
#include "core/RealSounds.h"
#include "../../../../src/core/XtrakerEngine.h"
using namespace kingston;

bool Recreator::read (const juce::File& f, std::vector<float>& o, double& r, double seconds)
{
    std::unique_ptr<juce::AudioFormatReader> rd (formats.createReaderFor (f)); if (rd == nullptr || rd->sampleRate <= 0 || rd->lengthInSamples < 64) return false; const int n = (int) juce::jmin (rd->lengthInSamples, (juce::int64) (seconds * rd->sampleRate)), c = juce::jlimit (1, 2, (int) rd->numChannels);
    juce::AudioBuffer<float> b (c, n); if (! rd->read (&b, 0, n, 0, true, c > 1)) return false; o.resize ((size_t) n); for (int i = 0; i < n; ++i) o[(size_t) i] = c > 1 ? 0.5f * (b.getSample (0, i) + b.getSample (1, i)) : b.getSample (0, i); r = rd->sampleRate; return true;
}
// el motor de Xtraker se usa desde el hilo de mensajes, como en XStudio; aqui se espera
juce::var Recreator::ask (const juce::String& method, const juce::var& params, juce::String& err)
{
    struct State { juce::WaitableEvent* wake; juce::CriticalSection cs; juce::var result; juce::String error; std::atomic<bool> done { false }; Recreator* owner; std::atomic<int> id { -1 }; }; auto st = std::make_shared<State>(); st->owner = this; std::weak_ptr<State> weak = st;
    juce::MessageManager::callAsync ([weak, method, params]
    {
        auto s = weak.lock(); if (s == nullptr) return;
        s->id = syntri::xtk::Engine::get().call (method, params, [weak] (const juce::var& r, const juce::String& e) { if (auto q = weak.lock()) { { const juce::ScopedLock l (q->cs); q->result = r; q->error = e; } q->done = true; } },
            [weak] (const juce::var& d) { if (auto q = weak.lock()) { auto m = d["message"].toString(); if (d["stage"].toString() == "download") m = "Descargando " + d["model"].toString() + " (solo la primera vez)"; const int pct = (int) (double) d.getProperty ("pct", 0.0); if (m.isNotEmpty() || pct > 0) q->owner->tell ("Recrear: separando pistas, " + juce::String (pct) + " %  " + m); } });
    });
    while (! st->done && ! threadShouldExit()) wait (100); if (! st->done) { const int id = st->id; juce::MessageManager::callAsync ([id] { syntri::xtk::Engine::get().cancel (id); }); err = "Cancelado"; return {}; } const juce::ScopedLock l (st->cs); err = st->error; return st->result;
}
bool Recreator::separate (juce::Array<juce::File>& stems)
{
    if (! syntri::xtk::Engine::locate().valid()) { error = "Para separar la cancion hace falta el motor de Xtraker, que viene con XStudio Suite. Separala alli y elige su carpeta de pistas"; return false; }
    tell ("Recrear: separando la cancion en pistas (varios minutos)..."); const auto dir = out.getChildFile ("pistas"); dir.createDirectory(); auto* o = new juce::DynamicObject(); o->setProperty ("input", input.getFullPathName()); o->setProperty ("outDir", dir.getFullPathName()); o->setProperty ("preset", "balanced"); o->setProperty ("cleanup", juce::var (new juce::DynamicObject()));
    juce::String err; const auto r = ask ("separate", juce::var (o), err); if (err.isNotEmpty()) { error = "No se pudo separar: " + err.substring (0, 200); return false; }
    if (auto* a = r["stems"].getArray()) for (auto& s : *a) { const juce::File f (s["path"].toString()); if (! f.existsAsFile() || (double) s.getProperty ("rmsDb", -90.0) < -55) continue; const auto t = dir.getChildFile (title + "_" + s["id"].toString() + ".wav"); if (f != t) f.copyFileTo (t); stems.add (t); } if (stems.isEmpty()) error = "La separacion no dio pistas"; return ! stems.isEmpty();
}
std::vector<SongNote> Recreator::fromMidi (const juce::File& f)
{
    std::vector<SongNote> v; juce::FileInputStream in (f); juce::MidiFile m; if (! in.openedOk() || ! m.readFrom (in)) return v; m.convertTimestampTicksToSeconds(); for (int t = 0; t < m.getNumTracks(); ++t) { juce::MidiMessageSequence s (*m.getTrack (t)); s.updateMatchedPairs(); for (auto* e : s) if (e->message.isNoteOn() && e->message.getChannel() != 10) v.push_back ({ e->message.getTimeStamp(), e->noteOffObject ? e->noteOffObject->message.getTimeStamp() : e->message.getTimeStamp() + 0.1, e->message.getNoteNumber(), e->message.getFloatVelocity() }); }
    std::sort (v.begin(), v.end(), [] (auto& a, auto& b) { return a.start < b.start; }); return v;
}
void Recreator::run()
{
    formats.registerBasicFormats(); const bool folder = input.isDirectory(); title = juce::File::createLegalFileName (folder ? input.getFileName() : input.getFileNameWithoutExtension()).substring (0, 48).trim(); auto finish = [this] { tell ({}); done = true; };
    juce::Array<juce::File> stems; if (folder) { input.findChildFiles (stems, juce::File::findFiles, false, "*.wav;*.mp3;*.flac;*.aif;*.aiff"); stems.sort(); }
    auto tag = [] (const juce::File& f) { return f.getFileNameWithoutExtension().fromLastOccurrenceOf ("_", false, false).toLowerCase(); }; auto isDrums = [&] (const juce::File& f) { const auto t = tag (f); return t.contains ("drum") || t.contains ("bater"); };
    if (folder) for (auto& f : stems) if (isDrums (f) && f.getFileNameWithoutExtension().containsChar ('_')) title = juce::File::createLegalFileName (f.getFileNameWithoutExtension().upToLastOccurrenceOf ("_", false, false)).substring (0, 48).trim();
    out = library.getChildFile (title); out.createDirectory(); if (! folder && ! separate (stems)) { finish(); return; } if (threadShouldExit()) return;
    // las pistas: bateria, bajo, voz (solo para saber donde canta) y todo lo demas
    tell ("Recrear: leyendo las pistas..."); RecordStems st; st.rate = 0; std::vector<float> voice; struct Stem { juce::File f; std::vector<float> x; bool bass; }; std::vector<Stem> tonal; bool parts = false; for (auto& f : stems) { const auto t = tag (f); parts = parts || t.contains ("guit") || t.contains ("piano"); }
    for (auto& f : stems)
    {
        const auto t = tag (f); if (t.contains ("original") || t == "mix" || t.contains ("instrumental") || t.contains ("rest")) continue; std::vector<float> d; double r = 0; if (! read (f, d, r, 420)) continue; if (st.rate == 0) st.rate = r; if (std::abs (r - st.rate) > 1) { std::vector<float> q ((size_t) ((double) d.size() * st.rate / r)); for (size_t i = 0; i < q.size(); ++i) { const double p = (double) i * r / st.rate; const auto k = (size_t) p; q[i] = k + 1 < d.size() ? d[k] + (d[k + 1] - d[k]) * (float) (p - (double) k) : 0; } d = std::move (q); }
        auto add = [&] (std::vector<float>& to) { if (to.size() < d.size()) to.resize (d.size()); for (size_t i = 0; i < d.size(); ++i) to[i] += d[i]; }; double e = 0; for (float v : d) e += v * v; if (std::sqrt (e / (double) d.size()) < 0.0015) continue;
        if (t.contains ("vocal") || t.contains ("voz") || t.contains ("vox")) add (voice); else if (isDrums (f) || t == "kick" || t == "snare" || t == "toms" || t == "cymbals" || t == "hihat") add (st.drums); else if (t.contains ("bass") || t.contains ("bajo")) { add (st.bass); tonal.push_back ({ f, d, true }); } else { add (st.other); tonal.push_back ({ f, std::move (d), false }); }
    }
    if (st.drums.empty()) { error = "No hay pista de bateria (tiene que acabar en _drums)"; finish(); return; } if (threadShouldExit()) return;
    tell ("Recrear: tempo, golpes y tonalidad..."); auto rr = riddimFromRecord (st); if (rr.bpm <= 0 || (! rr.error.empty() && rr.start <= 0)) { error = rr.error.empty() ? "No encuentro el tempo" : juce::String (rr.error); finish(); return; } map = mapSong (st.drums, st.bass, st.other, voice, st.rate, rr.bpm, rr.start); if (! map.error.empty()) { error = map.error; finish(); return; }
    tell ("Recrear: buscando los golpes mas parecidos..."); matchHits (st.drums, st.rate); if (threadShouldExit()) return;
    for (auto& s : tonal)
    {
        if (threadShouldExit()) return; if (tracks.size() >= 7) break; Track t; t.bass = s.bass; const auto g = tag (s.f); t.name = s.bass ? "Bajo" : g.contains ("guit") ? "Guitarra" : g.contains ("piano") || g.contains ("key") ? "Teclas" : parts ? "Otros" : "Instrumentos"; tell ("Recrear: notas de " + t.name.toLowerCase() + "...");
        // si la separacion ya trae su MIDI (Retracker), manda; el bajo se escucha siempre aqui
        if (! s.bass) if (const auto m = s.f.withFileExtension ("mid"); m.existsAsFile()) t.notes = fromMidi (m); if (t.notes.empty()) t.notes = s.bass ? hearBass (s.x, st.rate) : hearChords (s.x, st.rate); if (t.notes.empty()) continue; int over = 0; for (size_t i = 1; i < t.notes.size(); ++i) over += t.notes[i].start < t.notes[i - 1].start + 0.03; t.chords = over * 10 > (int) t.notes.size();
        double e = 0; size_t n = 0; for (auto& q : t.notes) for (size_t i = (size_t) (q.start * st.rate); i < (size_t) (juce::jmin (q.end, q.start + 0.3) * st.rate) && i < s.x.size(); i += 3) { e += s.x[i] * s.x[i]; ++n; } t.rms = n ? (float) std::sqrt (e / (double) n) : 0; tell ("Recrear: sonidos para " + t.name.toLowerCase() + "..."); matchTone (t, s.x, st.rate); tracks.push_back (std::move (t));
    }
    write(); finish();
}
//------------------------------------------------------------------------------ parecidos
void Recreator::matchHits (const std::vector<float>& drums, double rate)
{
    HitPrint ref[kHitKinds]; for (int k = 0; k < kHitKinds; ++k) { const auto x = songHitRef (drums, rate, map, k, ref[k], hitPeak[k]); if (ref[k].good) { juce::AudioBuffer<float> b (1, (int) x.size()); b.copyFrom (0, 0, x.data(), (int) x.size()); syntri::xtk::writeWav32 (out.getChildFile ("sonidos").getChildFile (juce::String ("Original ") + kindName (k) + ".wav"), b, rate); } }
    auto offer = [&] (const juce::String& label, const std::string& source, const juce::File& file, const HitPrint& p, auto sample) { if (! p.good) return; for (int k = 0; k < kHitKinds; ++k) { if (! ref[k].good) continue; const float d = distance (ref[k], p); auto& t = hits[k]; if (t.size() == 3 && d >= t.back().score) continue; const auto same = std::find_if (t.begin(), t.end(), [&] (auto& x) { return std::abs (x.score - d) < 1e-5f || (x.label == label && x.file == file); }); if (same != t.end()) { if (d >= same->score) continue; t.erase (same); } Match m; m.label = label; m.source = source; m.file = file; m.score = d; m.sample = sample(); t.push_back (std::move (m)); std::sort (t.begin(), t.end(), [] (auto& a, auto& b) { return a.score < b.score; }); if (t.size() > 3) t.pop_back(); } };
    auto zones = [&] (const juce::String& label, const std::string& source, const Sample& s) { if (s.zones.empty()) return; const Zone* z = &s.zones[0]; for (auto& q : s.zones) if (q.velHi >= 100 && std::abs (q.root - 60) < std::abs (z->root - 60)) z = &q; if ((double) z->data.size() / z->rate > 4) return; const double r = z->rate * std::exp2 ((60 - z->root) / 12.0); offer (label, source, {}, printHit (z->data.data(), z->data.size(), juce::jlimit (4000.0, 96000.0, z->fixed ? (double) z->rate : r)), [] { return Sample(); }); };
    // las maquinas emuladas, golpe a golpe
    for (auto& s : emu::sounds()) if (s.role == emu::Kit) { Sample q; if (emu::load (std::string ("EMU/") + s.name, q)) for (auto& z : q.zones) { const auto src = std::string ("EMU/") + s.name + "#" + std::to_string (juce::roundToInt (z.root)); offer (juce::String (s.name) + " (emulada), nota " + juce::String (juce::roundToInt (z.root)), src, {}, printHit (z.data.data(), z.data.size(), z.rate), [] { return Sample(); }); } }
    if (bank) for (auto& n : bank->names()) { if (threadShouldExit()) return; if (n.rfind ("USER/", 0) == 0) continue; for (auto* w : { "DMX/", "SP1200/", "SP12/", "HR16", "TR707/", "MPC60/" }) if (n.rfind (w, 0) == 0) { if (auto s = bank->find (n)) zones (n, n, *s); break; } }
    for (auto& n : realNames()) if (n.find ("/Kit ") == std::string::npos) if (auto s = realSound (n); s && ! s->zones.empty() && ! s->zones[0].loop) zones (juce::String (n) + " (grabacion)", n, *s);
    if (pack) for (auto& [n, e] : pack->entries()) { if (threadShouldExit()) return; if (! e.oneShot || e.bytes > 200000 || n.find ('|') != std::string::npos || n.find ('@') != std::string::npos || n.find ("VOX") != std::string::npos) continue; Sample s; if (pack->load (n, s)) zones (n, n, s); }
    // las carpetas del usuario
    juce::StringArray seen; int looked = 0; const auto limit = juce::Time::getMillisecondCounter() + 8 * 60000u;
    for (auto& f : folders) for (const auto& e : juce::RangedDirectoryIterator (f, true, "*.wav;*.aif;*.aiff;*.flac;*.mp3", juce::File::findFiles))
    {
        if (threadShouldExit()) return; if (looked > 12000 || juce::Time::getMillisecondCounter() > limit) break; const auto x = e.getFile(); if (x.getSize() < 1500 || x.getSize() > 3000000 || x.isAChildOf (library) || ! seen.addIfNotAlreadyThere (x.getFileName() + juce::String (x.getSize()))) continue; if (++looked % 50 == 0) tell ("Recrear: comparando tus sonidos (" + juce::String (looked) + ")...");
        std::vector<float> d; double r = 0; if (! read (x, d, r, 2.0)) continue; offer (x.getFileName(), {}, x, printHit (d.data(), d.size(), r), [&] { Sample s; s.user = true; Zone z; z.rate = (float) r; z.root = 60; float pk = 1e-6f; size_t a = 0; for (float v : d) pk = juce::jmax (pk, std::abs (v)); while (a < d.size() && std::abs (d[a]) < pk * 0.03f) ++a; a = a > 40 ? a - 40 : 0; z.data.assign (d.begin() + (long) a, d.end()); s.zones.push_back (std::move (z)); return s; });
    }
    report << "Sonidos tuyos comparados: " << looked << "\n";
}
void Recreator::matchTone (Track& t, const std::vector<float>& x, double rate)
{
    // la nota mas repetida, tocada sola
    std::map<int, int> count; for (auto& n : t.notes) if (n.end - n.start > 0.14) ++count[n.note]; std::vector<std::pair<int, int>> order; for (auto& [n, c] : count) order.push_back ({ c, n }); std::sort (order.rbegin(), order.rend()); std::vector<TonePrint> ref; std::vector<double> at;
    for (size_t o = 0; o < order.size() && o < 3; ++o) for (auto& n : t.notes) { if (n.note != order[o].second || n.end - n.start < 0.14 || ref.size() >= 24) continue; bool alone = true; for (auto& q : t.notes) if (&q != &n && q.start < n.start + 0.14 && q.end > n.start + 0.02) alone = false; if (! alone) continue; const auto a = (size_t) (n.start * rate), z = juce::jmin (x.size(), a + (size_t) (0.4 * rate)); if (z < a + 2000) continue; const auto p = printTone (x.data() + a, z - a, rate, 440 * std::exp2 ((n.note - 69) / 12.0)); if (p.good) { ref.push_back (p); at.push_back (n.note); } }
    const auto bands = printBands (x.data(), x.size(), rate);
    auto offer = [&] (const juce::String& label, const std::string& source, const Sample& s)
    {
        if (s.zones.empty()) return; const double want = order.empty() ? (t.bass ? 36 : 60) : order[0].second; const Zone* z = nullptr; double off = 0; // la zona que suena mas cerca de esa nota
        for (int oct : { 0, 12, -12, 24 }) { for (auto& q : s.zones) if (std::abs (q.root - want - oct) < 7 && (z == nullptr || std::abs (q.root - want - oct) < off)) { z = &q; off = std::abs (q.root - want - oct); } if (z) break; } if (z == nullptr) z = &s.zones[s.zones.size() / 2]; if (z->data.size() < 6000) return;
        float d; if (! ref.empty()) { const double hz = pitchOf (z->data.data() + (size_t) (0.05 * z->rate), juce::jmin<size_t> (z->data.size() - (size_t) (0.05 * z->rate), (size_t) (0.12 * z->rate)), z->rate, 27, 1400); if (hz <= 0) return; const auto p = printTone (z->data.data(), z->data.size(), z->rate, hz); if (! p.good) return; std::vector<float> all; for (auto& r : ref) all.push_back (distance (r, p)); std::nth_element (all.begin(), all.begin() + (long) (all.size() / 2), all.end()); d = all[all.size() / 2]; }
        else { std::vector<float> mix; for (auto& q : s.zones) mix.insert (mix.end(), q.data.begin(), q.data.begin() + (long) juce::jmin<size_t> (q.data.size(), (size_t) q.rate)); d = distance (bands, printBands (mix.data(), mix.size(), z->rate)); }
        Match m; m.label = label; m.source = source; m.score = d; t.top.push_back (std::move (m)); std::sort (t.top.begin(), t.top.end(), [] (auto& a, auto& b) { return a.score < b.score; }); if (t.top.size() > 3) t.top.pop_back();
    };
    for (auto& s : emu::sounds()) { if (threadShouldExit()) return; if (s.role == emu::Kit || s.role == emu::Hit || (t.bass ? s.role != emu::Bass : s.role == emu::Bass)) continue; Sample q; if (emu::load (std::string ("EMU/") + s.name, q)) offer (juce::String (s.name) + " (emulada)", std::string ("EMU/") + s.name, q); }
    for (auto& n : realNames()) { if (threadShouldExit()) return; const juce::String l (n); const bool low = l.containsIgnoreCase ("bajo") || l.containsIgnoreCase ("contrabajo"); if (l.contains ("Kit") || low != t.bass) continue; bool tonal = false; for (auto* w : { "piano", "guitarra", "wurlitzer", "metales", "vientos", "saxo", "cuerdas", "pizzicato", "trompeta", "trombon", "flauta", "bajo", "organo" }) tonal = tonal || l.containsIgnoreCase (w); if (! tonal || l.containsIgnoreCase ("tom")) continue; if (auto s = realSound (n)) offer (l.fromFirstOccurrenceOf ("/", false, false) + " (grabacion)", n, *s); }
}
//------------------------------------------------------------------------------ informe, MIDI y sonidos
void Recreator::write()
{
    static const char* const names[12] = { "Do", "Do#", "Re", "Re#", "Mi", "Fa", "Fa#", "Sol", "Sol#", "La", "La#", "Si" }; const juce::String nl ("\r\n"); juce::String s; s << "RECREAR: " << title << nl << nl << "Tempo: " << juce::String (map.bpm, 2) << " BPM, 4/4" << nl << "Tonalidad: " << names[map.tonic] << (map.minor ? " menor" : " mayor") << (map.keySure < 0.06f ? "  (dudosa: comprueba con el oido)" : "") << nl << "Swing: " << juce::String (map.swing, 0) << " %" << (map.swing <= 50 ? " (recto)" : "") << nl << "Compases: " << map.bars << ". El primero empieza en " << juce::String (map.start, 2) << " s" << nl << nl << "ESTRUCTURA (que suena en cada tramo)" << nl;
    for (auto& p : map.parts) { const int t = juce::roundToInt (map.start + p.bar * 240 / map.bpm); s << "  compas " << juce::String (p.bar + 1).paddedLeft (' ', 3) << "  (" << t / 60 << ":" << juce::String (t % 60).paddedLeft ('0', 2) << ")  " << p.bars << " compases  " << p.name << nl; }
    s << nl << "GOLPES: los tres mas parecidos (0 = identico; por debajo de 0.6, muy cerca)" << nl; const auto dir = out.getChildFile ("sonidos"); int found[kHitKinds] {}; for (auto& h : map.hits) ++found[h.kind];
    for (int k = 0; k < kHitKinds; ++k) { s << "  " << kindName (k) << ": " << found[k] << " golpes" << nl; int i = 0; for (auto& m : hits[k]) { ++i; s << "     " << i << ". " << m.label << "   " << juce::String (m.score, 2) << (m.file.existsAsFile() ? "   " + m.file.getFullPathName() : juce::String()) << nl; if (m.file.existsAsFile()) m.file.copyFileTo (dir.getChildFile (juce::String (kindName (k)) + " " + juce::String (i) + " - " + m.file.getFileName())); } }
    s << nl << "INSTRUMENTOS: los tres sonidos mas parecidos" << nl; for (auto& t : tracks) { s << "  " << t.name << ": " << (int) t.notes.size() << " notas" << nl; int i = 0; for (auto& m : t.top) s << "     " << ++i << ". " << m.label << "   " << juce::String (m.score, 2) << nl; }
    s << nl << report.replace ("\n", nl) << nl << "En la Kingston cada canal ya tiene puesto el primero de su lista, al volumen de la grabacion. Los MIDI estan en la carpeta midi" << nl << "y los sonidos en la carpeta sonidos. Las notas salen de escuchar la grabacion: revisalas, sobre todo los acordes." << nl; out.getChildFile ("informe.txt").replaceWithText (s, false, false, nullptr);
    // un MIDI por instrumento, con el momento exacto de cada nota contado desde el primer compas
    const auto mdir = out.getChildFile ("midi"); mdir.createDirectory(); auto tick = [&] (double sec) { return juce::jmax (0.0, (sec - map.start) * map.bpm / 60 * 960); }; auto save = [&] (const juce::String& n, juce::MidiMessageSequence q) { juce::MidiFile f; f.setTicksPerQuarterNote (960); juce::MidiMessageSequence m; m.addEvent (juce::MidiMessage::tempoMetaEvent (juce::roundToInt (60000000 / map.bpm)), 0); f.addTrack (m); q.updateMatchedPairs(); f.addTrack (q); const auto file = mdir.getChildFile (n + ".mid"); file.deleteFile(); juce::FileOutputStream o (file); if (o.openedOk()) f.writeTo (o); };
    static constexpr int gm[kHitKinds] = { 36, 38, 42, 46, 45 }; juce::MidiMessageSequence d; for (auto& h : map.hits) { const double t = tick (h.time); d.addEvent (juce::MidiMessage::noteOn (10, gm[h.kind], h.level), t); d.addEvent (juce::MidiMessage::noteOff (10, gm[h.kind]), t + 60); } save ("Bateria", d);
    for (auto& t : tracks) { juce::MidiMessageSequence q; for (auto& n : t.notes) { q.addEvent (juce::MidiMessage::noteOn (1, n.note, juce::jlimit (0.05f, 1.0f, n.level)), tick (n.start)); q.addEvent (juce::MidiMessage::noteOff (1, n.note), juce::jmax (tick (n.start) + 20, tick (n.end))); } save (t.name, q); }
}
