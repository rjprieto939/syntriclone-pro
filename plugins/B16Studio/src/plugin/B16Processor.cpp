#include "plugin/B16Processor.h"
using namespace b16;
namespace
{
    enum { iDrive, iSat, iWow, iFlut, iWear, iHiss, iNr, iCal, iFormula, iSlow, iBias, iTrim, iMix, iPitch, iPitchOn, iMonitor, iInput, iBypass, iAuto, iCue, iFollow, iOuts, iCount };
    const char* const kIds[iCount] { "drive", "sat", "wow", "flutter", "wear", "hiss", "nr", "cal", "formula", "slow", "bias", "trim", "mix", "pitch", "pitchOn", "monitorAll", "input", "bypass", "autoPlay", "cue", "follow", "outs" };
    struct Preset { const char* name; float drive, sat, wow, flutter, wear, hiss; int nr; float cal; int formula, slow; float bias; };
    const Preset kPresets[] {
        { "INITIAL", 0, 0.5f, 0.2f, 0.2f, 0, 0, 1, 0, 0, 0, 0 },
        { "Dancehall 456 caliente", 6, 0.6f, 0.2f, 0.2f, 0.05f, 0, 1, 0, 0, 0, 0 },
        { "Dub 7,5 ips gordo", 5, 0.62f, 0.32f, 0.28f, 0.15f, 0, 1, 0, 0, 1, 0.15f },
        { "Limpia GP9", -2, 0.42f, 0.1f, 0.1f, 0, -6, 1, 0, 2, 0, 0 },
        { "499 con pegada", 4, 0.55f, 0.18f, 0.18f, 0, -3, 1, 0, 1, 0, 0 },
        { "Baterias apretadas", 9, 0.68f, 0.18f, 0.2f, 0.05f, -6, 1, 0, 0, 0, 0.2f },
        { "Dolby sin decodificar bien", 2, 0.5f, 0.2f, 0.2f, 0.1f, 0, 1, -4, 0, 0, 0 },
        { "Sin Dolby, con soplido", 2, 0.55f, 0.22f, 0.22f, 0.1f, 0, 0, 0, 0, 0, 0 },
        { "Cinta gastada", 3, 0.6f, 0.48f, 0.42f, 0.7f, 3, 1, 1, 0, 0, 0.3f } };
}
juce::AudioProcessorValueTreeState::ParameterLayout B16Processor::layout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l; using R = juce::NormalisableRange<float>;
    auto f = [&] (const juce::String& id, const juce::String& name, float lo, float hi, float def, const char* unit) { const juce::String u (unit); l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID (id, 1), name, R (lo, hi), def, juce::AudioParameterFloatAttributes().withStringFromValueFunction ([u] (float v, int) { return u == "%" ? juce::String (juce::roundToInt (v * 100)) + " %" : juce::String (v, 1) + " " + u; }))); };
    auto b = [&] (const juce::String& id, const juce::String& name, bool def) { l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID (id, 1), name, def)); };
    f ("drive", "Input Drive", -12, 15, 0, "dB"); f ("sat", "Saturation", 0, 1, 0.5f, "%"); f ("wow", "Wow", 0, 1, 0.2f, "%"); f ("flutter", "Flutter", 0, 1, 0.2f, "%"); f ("wear", "Tape Wear", 0, 1, 0, "%"); f ("hiss", "Tape Hiss", -60, 6, 0, "dB"); b ("nr", "Dolby C NR", true); f ("cal", "Dolby Calibrate", -6, 6, 0, "dB");
    l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID ("formula", 1), "Tape Formula", juce::StringArray { "456", "499", "GP9" }, 0)); b ("slow", "7,5 ips", false); f ("bias", "Bias", -1, 1, 0, "%"); f ("trim", "Output Trim", -10, 12, 0, "dB"); f ("mix", "Mix / Wet", 0, 1, 1, "%"); f ("pitch", "Pitch", -0.15f, 0.15f, 0, "%"); b ("pitchOn", "Pitch On", false);
    b ("monitorAll", "Input Monitor ALL", true); b ("input", "Input", true); b ("bypass", "Bypass", false); b ("autoPlay", "Auto Play", false); b ("cue", "Cue", false); b ("follow", "Seguir al DAW", true); l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID ("outs", 1), "Salidas", juce::StringArray { "Mezcla", "Directas" }, 1));
    for (int t = 1; t <= kTracks; ++t) { const juce::String n (t), p = "Pista " + n + " "; b ("arm" + n, p + "Rec Ready", false); f ("vol" + n, p + "Volumen", 0, 1.5f, 1, "%"); f ("pan" + n, p + "Pan", -1, 1, 0, "%"); b ("mute" + n, p + "Mute", false); b ("solo" + n, p + "Solo", false); } return l;
}
juce::AudioProcessor::BusesProperties B16Processor::buses (bool all)
{
    BusesProperties b; for (int i = 0; i < 8; ++i) { const auto n = "Pistas " + juce::String (i * 2 + 1) + "-" + juce::String (i * 2 + 2); b = b.withInput (n, juce::AudioChannelSet::stereo(), all || i == 0).withOutput (n, juce::AudioChannelSet::stereo(), i == 0); } return b;
}
B16Processor::B16Processor (bool inside, std::shared_ptr<xstudio::CableData> own) : AudioProcessor (buses (juce::PluginHostType::getPluginLoadedAs() == wrapperType_Standalone && ! inside)), juce::Thread ("B-16 cinta"), apvts (*this, nullptr, "B16", layout()), embedded (inside), tape (std::make_shared<Tape>()), mac (std::make_unique<Machine> (tape)), line (true, std::move (own))
{
    for (int i = 0; i < iCount; ++i) raw[i] = apvts.getRawParameterValue (kIds[i]); for (int t = 0; t < kTracks; ++t) { const juce::String n (t + 1); arm[t] = apvts.getRawParameterValue ("arm" + n); vol[t] = apvts.getRawParameterValue ("vol" + n); pan[t] = apvts.getRawParameterValue ("pan" + n); mute[t] = apvts.getRawParameterValue ("mute" + n); solo[t] = apvts.getRawParameterValue ("solo" + n); }
    if (inside || wrapperType == wrapperType_Standalone) { put ("monitorAll", 0); put ("follow", 0); put ("outs", 0); } tapeId = juce::Uuid().toString(); startThread();
}
B16Processor::~B16Processor() { cancelPendingUpdate(); signalThreadShouldExit(); wake.signal(); stopThread (60000); }
bool B16Processor::isBusesLayoutSupported (const BusesLayout& l) const
{
    for (const auto* list : { &l.inputBuses, &l.outputBuses }) for (int i = 0; i < list->size(); ++i) { const auto& s = list->getReference (i); if (i == 0 ? s != juce::AudioChannelSet::stereo() && ! (list == &l.inputBuses && s.isDisabled()) : ! s.isDisabled() && s != juce::AudioChannelSet::stereo()) return false; } return true;
}
void B16Processor::put (const juce::String& id, float v) { if (auto* p = apvts.getParameter (id)) p->setValueNotifyingHost (p->convertTo0to1 (v)); }
void B16Processor::prepareToPlay (double sr, int n)
{
    const juce::ScopedLock l (audioLock); block = juce::jmax (n, 64); mac->prepare (sr, block); returns.setSize (kTracks, block); outs.setSize (kTracks, block); ins.setSize (kTracks, block); card.setSize (kTracks, block); cardReady = 0; std::fill_n (cardOn, 16, false); recorder.prepare (sr); setLatencySamples (mac->latency());
}
Controls B16Processor::controls() const
{
    auto f = [this] (int i) { return raw[i]->load(); }; auto b = [&f] (int i) { return f (i) > 0.5f; }; Controls c; auto& s = c.tape; s.drive = f (iDrive); s.saturation = f (iSat); s.wow = f (iWow); s.flutter = f (iFlut); s.wear = f (iWear); s.hiss = f (iHiss); s.nr = b (iNr); s.calibrate = f (iCal); s.formula = (int) f (iFormula); s.slow = b (iSlow); s.bias = f (iBias); s.trim = f (iTrim); s.mix = f (iMix); s.pitch = f (iPitch); s.pitchOn = b (iPitchOn);
    c.monitorAll = b (iMonitor); c.input = b (iInput); c.bypass = b (iBypass); c.autoPlay = b (iAuto); c.cue = b (iCue); c.follow = b (iFollow);
    for (size_t t = 0; t < kTracks; ++t) c.track[t] = { arm[t]->load() > 0.5f }; return c;
}
void B16Processor::hostInput (const float* const* in, int channels, int n) { const int size = card.getNumSamples(); for (int c = 0; c < kTracks; ++c) { cardOn[c] = n <= size && c < channels && in[c] != nullptr; if (cardOn[c]) card.copyFrom (c, 0, in[c], n); } cardReady = n; }
void B16Processor::processBlock (juce::AudioBuffer<float>& io, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals nd; const int total = io.getNumSamples();
    for (const auto m : midi) { const auto g = m.getMessage(); if (g.isSysEx() && g.getSysExDataSize() >= 4) { const auto* d = g.getSysExData(); if (d[0] == 0x7f && d[2] == 6) { mmc = d[3]; triggerAsyncUpdate(); } } } midi.clear();
    const juce::ScopedTryLock l (audioLock); if (! l.isLocked() || ! power.load() || total == 0) { if (! power.load() || embedded) io.clear(); return; }
    auto c = controls(); const bool wire = line.ready (getSampleRate()); c.desk = wire; mac->set (c); const int inCh = embedded ? 0 : getTotalNumInputChannels(); double seconds = 0; bool playing = false; const bool direct = raw[iOuts]->load() > 0.5f;
    line.orders ([&] (xstudio::TapeCable::Order k, double v) { orderIn[orderAt.load() % 16] = { (int) k, (int) v }; ++orderAt; triggerAsyncUpdate(); });
    if (c.follow) if (auto* ph = getPlayHead()) if (const auto p = ph->getPosition()) { if (const auto s = p->getTimeInSeconds()) seconds = *s; playing = p->getIsPlaying(); }
    auto onset = [&] (const float* const* in, int n) { int first = n; for (int t = 0; t < kTracks; ++t) if (in[t] != nullptr && c.track[(size_t) t].armed) for (int i = 0; i < first; ++i) if (std::abs (in[t][i]) > 0.004f) first = i; return first; };
    for (int at = 0; at < total; at += block)
    {
        const int n = juce::jmin (block, total - at); const float* in[kTracks] {}; float *out[kTracks], *tmp[kTracks]; for (int t = 0; t < kTracks; ++t) { out[t] = returns.getWritePointer (t); tmp[t] = ins.getWritePointer (t); } mac->host (playing, seconds + at / getSampleRate());
        if (wire)
        {
            // enchufada a la consola: entra lo que ella manda y le vuelve la cinta; por aqui no suena nada, se oye alli
            bool on[kTracks] {}; const auto from = line.read (tmp, on, n); const auto now = (juce::int64) line.written(); const double late = from < 0 ? 0 : juce::jlimit (0.0, 24000.0, (double) (now - (from + line.data()->mixedFrom.load()))); for (int t = 0; t < kTracks; ++t) if (from >= 0 && on[t]) in[t] = tmp[t];
            if (waiting.load()) if (const int first = onset (in, n); first < n) { waiting = false; mac->startAt (mac->zero() + kPreRoll + (mac->latency() + late - first) / getSampleRate(), true); }
            const float* none[kTracks] {}; mac->process (none, out, n); const float* back[kTracks]; for (int t = 0; t < kTracks; ++t) back[t] = mac->sounding (t) && ! (mac->recording() && c.track[(size_t) t].armed) ? out[t] : nullptr; line.write (back, n); mac->record (in, n, late); for (int ch = 0; ch < io.getNumChannels(); ++ch) io.clear (ch, at, n); continue;
        }
        for (int t = 0; t < kTracks; ++t)
        {
            const float* s = nullptr; if (embedded) { if (cardOn[t] && at + n <= cardReady) s = card.getReadPointer (t, at); }
            else { int ch = -1; if (t / 2 < getBusCount (true)) if (const auto* b = getBus (true, t / 2); b != nullptr && b->isEnabled()) ch = getChannelIndexInProcessBlockBuffer (true, t / 2, t % 2); if (ch < 0 && c.track[(size_t) t].armed && inCh > 0) ch = inCh > 1 ? t % 2 : 0; if (ch >= 0 && ch < io.getNumChannels()) s = io.getReadPointer (ch, at); }      // sin entrada propia, las armadas toman la 1 (impares) o la 2 (pares)
            if (s != nullptr) { ins.copyFrom (t, 0, s, n); in[t] = ins.getReadPointer (t); }
        }
        if (waiting.load()) if (const int first = onset (in, n); first < n) { waiting = false; mac->startAt (mac->zero() + kPreRoll - first / getSampleRate(), true); }
        mac->process (in, out, n); for (int ch = 0; ch < io.getNumChannels(); ++ch) io.clear (ch, at, n); blend (returns, io, at, n, direct);
    }
    cardReady = 0; recorder.process (io); const bool take = mac->recording() && mac->mode() == Mode::play; if (tookTape && ! take) { mmc = 101; triggerAsyncUpdate(); } tookTape = take;
    if (auto* d = line.data(); d != nullptr && wire) { d->counter = mac->counter(); d->mode = (int) mac->mode(); d->flags = (mac->recording() ? 1 : 0) | (tape->empty() ? 2 : 0) | (waiting.load() ? 4 : 0); juce::uint32 a = 0, h = 0; for (int t = 0; t < kTracks; ++t) { a |= c.track[(size_t) t].armed ? 1u << t : 0u; h |= tape->has (t) ? 1u << t : 0u; d->meter[t] = mac->meter (t); } d->armed = a; d->has = h; }
}
// la mezcla sencilla de la propia maquina (sin consola): volumen, panorama, mute y solo, o cada pista por su salida
void B16Processor::blend (const juce::AudioBuffer<float>& tracks, juce::AudioBuffer<float>& io, int at, int n, bool direct)
{
    bool soloed = false; for (auto* s : solo) soloed = soloed || s->load() > 0.5f;
    for (int t = 0; t < kTracks; ++t)
    {
        int ch = -1; if (direct && t / 2 < getBusCount (false)) if (const auto* b = getBus (false, t / 2); b != nullptr && b->isEnabled()) ch = getChannelIndexInProcessBlockBuffer (false, t / 2, t % 2); const float g = mute[t]->load() > 0.5f || (soloed && solo[t]->load() < 0.5f) ? 0 : vol[t]->load();
        if (ch >= 0 && ch < io.getNumChannels()) { io.addFromWithRamp (ch, at, tracks.getReadPointer (t), n, gl[t], g); gl[t] = gr[t] = g; continue; }
        const float p = (pan[t]->load() + 1) * 0.785398f, l = g * std::cos (p) * 1.41421f, r = g * std::sin (p) * 1.41421f; io.addFromWithRamp (0, at, tracks.getReadPointer (t), n, gl[t], l); if (io.getNumChannels() > 1) io.addFromWithRamp (1, at, tracks.getReadPointer (t), n, gr[t], r); gl[t] = l; gr[t] = r;
    }
}
// al acabar una toma se desarman las pistas y, si esta la consola, sus canales pasan a escuchar la cinta
void B16Processor::afterTake()
{
    juce::StringArray done; juce::uint32 mask = 0; for (int t = 0; t < kTracks; ++t) { const juce::String n (t + 1); if (! on ("arm" + n) || ! tape->has (t)) continue; put ("arm" + n, 0); done.add (n); mask |= 1u << t; } if (done.isEmpty()) return; tell (mask); say ("Grabado en " + juce::String (done.size() == 1 ? "la pista " : "las pistas ") + done.joinIntoString (", ") + ". Vuelve al cero y pulsa PLAY");
}
void B16Processor::tell (juce::uint32 mask) { if (auto* d = line.data()) { d->takeMask = mask; d->takes = d->takes.load() + 1; } }
void B16Processor::setPowered (bool b) { power = b; if (! b) { recorder.stopWav(); press (Command::stop); } }
void B16Processor::handleAsyncUpdate()
{
    for (; orderDone != orderAt.load(); ++orderDone) { using O = xstudio::TapeCable; const auto o = orderIn[orderDone % 16]; switch (o.first) { case O::stop: waitForSound (false); press (Command::stop); break; case O::play: press (Command::play); break; case O::forward: press (Command::forward); break; case O::rewind: press (Command::rewind); break; case O::pause: press (Command::pause); break; case O::record: press (Command::record); break; case O::zero: press (Command::zero); break; case O::arm: if (o.second >= 1 && o.second <= kTracks) flip ("arm" + juce::String (o.second)); break; default: break; } }      // desde la consola
    switch (mmc.exchange (0)) { case 1: press (Command::stop); break; case 2: case 3: press (Command::play); break; case 4: press (Command::forward); break; case 5: press (Command::rewind); break; case 6: if (! mac->recording()) press (Command::record); break; case 7: if (mac->recording()) press (Command::record); break; case 9: press (Command::pause); break; case 100: press (Command::locate, locate[0].load()); break; case 101: afterTake(); break; default: break; }
}
int B16Processor::getNumPrograms() { return (int) std::size (kPresets); }
const juce::String B16Processor::getProgramName (int i) { return juce::isPositiveAndBelow (i, getNumPrograms()) ? juce::String (kPresets[i].name) : juce::String(); }
void B16Processor::setCurrentProgram (int i)
{
    if (! juce::isPositiveAndBelow (i, getNumPrograms())) return; preset = i; const auto& p = kPresets[i]; const std::pair<const char*, float> all[] { { "drive", p.drive }, { "sat", p.sat }, { "wow", p.wow }, { "flutter", p.flutter }, { "wear", p.wear }, { "hiss", p.hiss }, { "nr", (float) p.nr }, { "cal", p.cal }, { "formula", (float) p.formula }, { "slow", (float) p.slow }, { "bias", p.bias } }; for (auto& [id, v] : all) put (id, v);
}
//============================================================ segundo plano: reservar cinta y trabajos largos
void B16Processor::say (const juce::String& s) { const juce::ScopedLock l (textLock); text = s; }
void B16Processor::later (std::function<void()> f) { { const juce::ScopedLock l (jobLock); jobs.push_back (std::move (f)); } working = true; wake.signal(); }
void B16Processor::run()
{
    while (! threadShouldExit() || pendingJobs())
    {
        mac->feed(); if (autoReturn.load() && mac->mode() == Mode::play && locate[0].load() >= 0 && locate[1].load() > locate[0].load() && mac->seconds() >= locate[1].load() && ! mac->returning()) { mmc = 100; triggerAsyncUpdate(); } std::function<void()> f; { const juce::ScopedLock l (jobLock); if (! jobs.empty()) { f = std::move (jobs.front()); jobs.pop_front(); } }
        if (f) { f(); const juce::ScopedLock l (jobLock); working = ! jobs.empty(); } else wake.wait (60);
    }
}
bool B16Processor::pendingJobs() { const juce::ScopedLock l (jobLock); return ! jobs.empty(); }      // al cerrar, antes se acaba de guardar la cinta
static bool readAudio (const juce::File& f, juce::AudioBuffer<float>& b, double& rate) { juce::AudioFormatManager m; m.registerBasicFormats(); std::unique_ptr<juce::AudioFormatReader> r (m.createReaderFor (f)); if (r == nullptr || r->lengthInSamples < 1) return false; const auto n = (int) std::min<juce::int64> (r->lengthInSamples, (juce::int64) (kReelSeconds * r->sampleRate)); b.setSize (juce::jlimit (1, 2, (int) r->numChannels), n); rate = r->sampleRate; return r->read (&b, 0, n, 0, true, true); }
void B16Processor::place (std::vector<std::pair<juce::String, juce::AudioBuffer<float>>>& list, double rate, int first)
{
    int need = 0; for (auto& [n, b] : list) need += b.getNumChannels(); int t = first; if (t < 0) { t = 0; for (int k = kTracks - 1; k >= 0; --k) if (tape->has (k)) { t = k + 1; break; } if (t + (int) list.size() > kTracks) t = 0; }
    juce::uint32 loaded = 0; const bool wide = t + need <= kTracks; Shared sh; sh.set (tape->rate(), controls().tape); int done = 0;
    for (auto& [name, b] : list)
    {
        if (t >= kTracks || threadShouldExit()) break; if (! wide && b.getNumChannels() > 1) { b.applyGain (0.5f); b.addFrom (0, 0, b, 1, 0, b.getNumSamples()); b.setSize (1, b.getNumSamples(), true); } const bool pair = b.getNumChannels() > 1;
        for (int ch = 0; ch < b.getNumChannels() && t < kTracks; ++ch, ++t)
        {
            say ("Pasando a la cinta " + name + "..."); const double k = rate / tape->rate(); const auto n = (int) (b.getNumSamples() / k); juce::AudioBuffer<float> s (1, n + 8); s.clear(); if (std::abs (k - 1) < 1e-9) s.copyFrom (0, 0, b, ch, 0, juce::jmin (n, b.getNumSamples())); else { juce::WindowedSincInterpolator w; w.process (k, b.getReadPointer (ch), s.getWritePointer (0), juce::jmax (0, n - 128), b.getNumSamples(), 0); }
            if (tape->has (t)) { const juce::ScopedLock l (audioLock); tape->erase (t); } if (! Machine::lay (*tape, t, s.getReadPointer (0), n, 0, sh)) { say ("No hay memoria para mas cinta: cierra otros programas"); return; } put ("pan" + juce::String (t + 1), pair ? ch == 0 ? -1.0f : 1.0f : 0.0f); put ("arm" + juce::String (t + 1), 0); loaded |= 1u << t; if (auto* d = line.data()) d->takePan[t] = pair ? ch == 0 ? 0.0f : 1.0f : 0.5f;
        }
        ++done;
    }
    put ("monitorAll", 0); if (loaded != 0) tell (loaded | 0x10000u); say (juce::String (done) + (done == 1 ? " archivo en la cinta" : " archivos en la cinta") + ": pulsa PLAY");
}
void B16Processor::loadFiles (juce::Array<juce::File> files, int first)
{
    juce::Array<juce::File> all; for (auto& f : files) if (f.isDirectory()) all.addArray (f.findChildFiles (juce::File::findFiles, false, "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg")); else all.add (f); std::sort (all.begin(), all.end(), [] (const juce::File& a, const juce::File& b) { return a.getFileName().compareNatural (b.getFileName()) < 0; });
    press (Command::stop); press (Command::locate, 0);
    later ([this, all, first] { int t = first, n = 0; for (auto& f : all) { if (n >= kTracks || (first >= 0 && t >= kTracks)) break; say ("Leyendo " + f.getFileName() + "..."); std::vector<std::pair<juce::String, juce::AudioBuffer<float>>> one (1); double r = 48000; one[0].first = f.getFileName(); if (! readAudio (f, one[0].second, r)) { say ("No pude leer " + f.getFileName()); continue; } if (all.size() > 8 || t + 1 >= kTracks) if (one[0].second.getNumChannels() > 1) { auto& b = one[0].second; b.applyGain (0.5f); b.addFrom (0, 0, b, 1, 0, b.getNumSamples()); b.setSize (1, b.getNumSamples(), true); } const int ch = one[0].second.getNumChannels(); place (one, r, t); if (t >= 0) t += ch; ++n; } if (n > 1) say (juce::String (n) + " archivos en la cinta: pulsa PLAY"); });
}
void B16Processor::loadBuffers (std::vector<std::pair<juce::String, juce::AudioBuffer<float>>> list, double rate) { press (Command::stop); press (Command::locate, 0); auto p = std::make_shared<decltype (list)> (std::move (list)); later ([this, p, rate] { { const juce::ScopedLock l (audioLock); tape->erase(); } place (*p, rate, 0); }); }
void B16Processor::render (const std::function<void (const juce::AudioBuffer<float>&, const juce::AudioBuffer<float>&)>& give)
{
    Machine m (tape); const double r = tape->rate(); constexpr int B = 512; m.prepare (r, B); auto c = controls(); c.input = c.follow = c.bypass = c.autoPlay = false; for (auto& t : c.track) t.armed = false; m.set (c); m.send ({ Command::play, 0 }); juce::AudioBuffer<float> t (kTracks, B), x (2, B); const float* none[kTracks] {}; const auto end = tape->end() + (juce::int64) (r * (deskMix ? 2.0 : 0.1)); juce::int64 skip = m.latency(); auto mixer = deskMix ? deskMix() : nullptr;
    while (m.seconds() * r < (double) end && ! threadShouldExit())
    {
        m.set (c); m.process (none, t.getArrayOfWritePointers(), B); x.clear(); bool has[kTracks]; for (int k = 0; k < kTracks; ++k) has[k] = tape->has (k); if (mixer) mixer (t, has, x); else { bool soloed = false; for (auto* s : solo) soloed = soloed || s->load() > 0.5f; for (int k = 0; k < kTracks; ++k) { const float g = mute[k]->load() > 0.5f || (soloed && solo[k]->load() < 0.5f) ? 0 : vol[k]->load(), p = (pan[k]->load() + 1) * 0.785398f; x.addFrom (0, 0, t, k, 0, B, g * std::cos (p) * 1.41421f); x.addFrom (1, 0, t, k, 0, B, g * std::sin (p) * 1.41421f); } }
        if (skip >= B) { skip -= B; continue; } if (skip > 0) { const int k = (int) skip; skip = 0; juce::AudioBuffer<float> tv (t.getArrayOfWritePointers(), kTracks, k, B - k), xv (x.getArrayOfWritePointers(), 2, k, B - k); give (tv, xv); continue; } give (t, x);
    }
}
void B16Processor::exportTo (const juce::File& folder, bool tracks, bool mix)
{
    if (tape->empty()) { say ("La cinta esta virgen: no hay nada que exportar"); return; }
    later ([this, folder, tracks, mix]
    {
        folder.createDirectory(); say ("Exportando..."); juce::WavAudioFormat wav; std::array<std::unique_ptr<juce::AudioFormatWriter>, kTracks + 1> w; bool good = true;
        auto open = [&] (const juce::String& name, int ch) { auto f = folder.getNonexistentChildFile (name, ".wav", false); std::unique_ptr<juce::OutputStream> o = f.createOutputStream(); std::unique_ptr<juce::AudioFormatWriter> r; if (o != nullptr) r = wav.createWriterFor (o, juce::AudioFormatWriterOptions().withSampleRate (tape->rate()).withNumChannels (ch).withBitsPerSample (24)); good = good && r != nullptr; return r; };
        if (tracks) for (int t = 0; t < kTracks; ++t) if (tape->has (t)) w[(size_t) t] = open ("Pista " + juce::String (t + 1).paddedLeft ('0', 2), 1); if (mix) w[kTracks] = open ("Mezcla B-16", 2);
        if (good) render ([&] (const juce::AudioBuffer<float>& t, const juce::AudioBuffer<float>& x) { for (int k = 0; k < kTracks; ++k) if (w[(size_t) k] != nullptr) { const float* p[1] { t.getReadPointer (k) }; good = w[(size_t) k]->writeFromFloatArrays (p, 1, t.getNumSamples()) && good; } if (w[kTracks] != nullptr) good = w[kTracks]->writeFromAudioSampleBuffer (x, 0, x.getNumSamples()) && good; });
        say (good ? "Exportado en " + folder.getFullPathName() : "No pude escribir en " + folder.getFullPathName() + " (mira si queda sitio en el disco)");
    });
}
void B16Processor::renderMix (std::function<void (juce::AudioBuffer<float>, double)> done)
{
    if (tape->empty()) { say ("La cinta esta virgen"); return; }
    later ([this, done] { say ("Mezclando la cinta..."); auto b = std::make_shared<juce::AudioBuffer<float>> (2, (int) ((double) (tape->end() + (juce::int64) (tape->rate() * 2)) / juce::jmax (0.4, (controls().tape.slow ? 0.5 : 1.0) * (controls().tape.pitchOn ? 1.0 + controls().tape.pitch : 1.0))) + 2048); b->clear(); int at = 0; render ([&] (const juce::AudioBuffer<float>&, const juce::AudioBuffer<float>& x) { const int n = juce::jmin (x.getNumSamples(), b->getNumSamples() - at); if (n > 0) for (int ch = 0; ch < 2; ++ch) b->copyFrom (ch, at, x, ch, 0, n); at += n; }); b->setSize (2, at, true); say ("Mezcla enviada a XStudio"); const double r = tape->rate(); juce::MessageManager::callAsync ([b, r, done] { done (std::move (*b), r); }); });
}
void B16Processor::eraseTape() { press (Command::stop); later ([this] { { const juce::ScopedLock l (audioLock); tape->erase(); } tapeId = juce::Uuid().toString(); say ("Cinta virgen"); }); }
void B16Processor::eraseTrack (int t) { later ([this, t] { { const juce::ScopedLock l (audioLock); tape->erase (t); } say ("Pista " + juce::String (t + 1) + " borrada"); }); }
//============================================================ la cinta en disco
juce::File B16Processor::tapeFile() { return xstudio::bridgeFolder ("B-16").getChildFile ("Cintas").getChildFile (tapeId + ".b16cinta"); }
bool B16Processor::writeTape (const juce::File& f)
{
    f.getParentDirectory().createDirectory(); juce::TemporaryFile tmp (f); { juce::FileOutputStream o (tmp.getFile()); if (! o.openedOk()) return false; o.write ("B16C", 4); o.writeInt (1); o.writeDouble (tape->rate()); o.writeInt (kTracks); std::vector<juce::int16> v (4096);
        for (int t = 0; t < kTracks; ++t) { const auto n = tape->end (t); o.writeInt64 (n); for (juce::int64 i = 0; i < n; i += 4096) { const auto m = (size_t) std::min<juce::int64> (4096, n - i); for (size_t k = 0; k < m; ++k) v[k] = (juce::int16) std::lrint (juce::jlimit (-32767.0f, 32767.0f, tape->at (t, i + (juce::int64) k) * Tape::kScale)); if (! o.write (v.data(), m * 2)) return false; } } o.flush(); if (o.getStatus().failed()) return false; }
    return tmp.overwriteTargetFileWithTemporary();
}
bool B16Processor::readTape (const juce::File& f)
{
    juce::FileInputStream s (f); if (! s.openedOk()) return false; juce::BufferedInputStream i (s, 1 << 16); char id[4]; if (i.read (id, 4) != 4 || std::memcmp (id, "B16C", 4) != 0 || i.readInt() != 1) return false; const double r = i.readDouble(); if (! (r >= 8000 && r <= 96000) || i.readInt() != kTracks) return false;
    const juce::ScopedLock l (audioLock); tape->erase(); tape->setRate (r); std::vector<juce::int16> v (4096); for (int t = 0; t < kTracks; ++t) { const auto n = i.readInt64(); if (n < 0 || n > tape->length() || ! tape->reserve (t, 0, n)) return false; for (juce::int64 p = 0; p < n; p += 4096) { const int m = (int) std::min<juce::int64> (4096, n - p); if (i.read (v.data(), m * 2) != m * 2) return false; for (int k = 0; k < m; ++k) tape->put (t, p + k, (float) v[(size_t) k] / Tape::kScale); } } tape->changed = false; return true;
}
void B16Processor::saveTape (const juce::File& f) { later ([this, f] { say ("Guardando la cinta..."); say (writeTape (f) ? "Cinta guardada: " + f.getFileName() : "No pude guardar la cinta (mira si queda sitio en el disco)"); }); }
void B16Processor::openTape (const juce::File& f) { press (Command::stop); press (Command::locate, 0); later ([this, f] { say ("Abriendo la cinta..."); const bool k = readTape (f); if (k) { put ("monitorAll", 0); tapeId = juce::Uuid().toString(); tape->changed = true; } say (k ? "Cinta puesta: " + f.getFileName() : "No es una cinta de la B-16"); }); }
void B16Processor::getStateInformation (juce::MemoryBlock& d)
{
    auto s = apvts.copyState(); s.setProperty ("preset", preset, nullptr); s.setProperty ("zero", mac->zero(), nullptr); s.setProperty ("loc1", locate[0].load(), nullptr); s.setProperty ("loc2", locate[1].load(), nullptr);
    if (! tape->empty()) { s.setProperty ("cinta", tapeId, nullptr); if (tape->changed.exchange (false)) { const auto f = tapeFile(); later ([this, f] { if (! writeTape (f)) { tape->changed = true; say ("No pude guardar la cinta (mira si queda sitio en el disco)"); } }); } } if (auto x = s.createXml()) copyXmlToBinary (*x, d);
}
void B16Processor::setStateInformation (const void* d, int n)
{
    auto x = getXmlFromBinary (d, n); if (x == nullptr || ! x->hasTagName (apvts.state.getType())) return; const auto s = juce::ValueTree::fromXml (*x); apvts.replaceState (s); preset = s.getProperty ("preset", 0); mac->setZero (s.getProperty ("zero", 0.0)); locate[0] = (double) s.getProperty ("loc1", -1.0); locate[1] = (double) s.getProperty ("loc2", -1.0);
    if (const auto id = s.getProperty ("cinta").toString(); id.isNotEmpty() && juce::File::createLegalFileName (id) == id) { tapeId = id; const auto f = tapeFile(); if (f.existsAsFile()) later ([this, f] { say (readTape (f) ? "Cinta puesta" : "No pude leer la cinta de este proyecto"); }); else say ("Falta la cinta de este proyecto: " + f.getFullPathName()); }
}
juce::AudioProcessorEditor* B16Processor::createEditor() { return makeB16Editor (*this); }
#if ! defined (B16_EMBEDDED)
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new B16Processor(); }
#endif
