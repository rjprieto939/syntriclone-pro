#include "ui/rtconsole/RtOffline.h"

namespace syntri::rtui
{
using namespace juce;

AudioBuffer<float> renderMix (const ConsoleModel& model, const std::vector<std::shared_ptr<AudioBuffer<float>>>& stems,
                              const std::vector<bool>& mono, double sr, int onlyChannel, std::function<bool (float)> progress)
{
    int64 len = 0;
    for (auto& s : stems) if (s != nullptr) len = std::max<int64> (len, s->getNumSamples());
    len += (int64) (sr * 2.5);   // colas de reverb y eco
    rtc::Console con;
    const int blk = 512;
    con.setBpm (model.bpm);
    con.prepare (sr, blk);
    const int n = (int) stems.size();
    con.setNumChannels (n);
    for (int i = 0; i < n; ++i)
    {
        auto s = i < (int) model.ch.size() ? model.ch[(size_t) i].s : rtc::ChannelSettings();
        if (onlyChannel >= 0)
        {
            if (i != onlyChannel) s.mute = true;
            else { s.mute = false; s.solo = false; s.pfl = false; }
        }
        s.pfl = false;
        con.setChannel (i, s);
    }
    // automatizacion: copia del modelo con los valores de cada momento (como el render de Retracker)
    ConsoleModel am = model;
    const bool automated = ! model.autoEv.empty();
    size_t nextEv = 0;
    auto applyChannels = [&] (const ConsoleModel& src) {
        for (int i = 0; i < n; ++i)
        {
            auto s = i < (int) src.ch.size() ? src.ch[(size_t) i].s : rtc::ChannelSettings();
            if (onlyChannel >= 0) { if (i != onlyChannel) s.mute = true; else { s.mute = false; s.solo = false; } }
            s.pfl = false;
            con.setChannel (i, s);
        }
        auto m = src.m;
        if (onlyChannel >= 0) m.vol = 0;
        m.mon = "stereo";
        con.setMaster (m);
    };
    if (automated)
    {
        autoSetValues (am, autoStateAt (model.autoEv, 0.0));
        while (nextEv < model.autoEv.size() && model.autoEv[nextEv].t <= 0.0) ++nextEv;
    }
    applyChannels (am);
    Thread::sleep (700);   // las respuestas de las reverbs se cargan en segundo plano
    con.snapNextBlock();
    AudioBuffer<float> out (2, (int) len);
    out.clear();
    std::vector<const float*> L ((size_t) n), R ((size_t) n);
    std::unique_ptr<bool[]> mb (new bool[(size_t) jmax (1, n)]);
    for (int i = 0; i < n; ++i) mb[(size_t) i] = i < (int) mono.size() && mono[(size_t) i];
    AudioBuffer<float> pad (2 * jmax (1, n), blk);
    for (int64 p = 0; p < len; p += blk)
    {
        const int m2 = (int) std::min<int64> (blk, len - p);
        for (int i = 0; i < n; ++i)
        {
            L[(size_t) i] = R[(size_t) i] = nullptr;
            auto& s = stems[(size_t) i];
            if (s == nullptr) continue;
            const int avail = (int) jlimit<int64> (0, m2, s->getNumSamples() - p);
            if (avail == m2) { L[(size_t) i] = s->getReadPointer (0, (int) p); R[(size_t) i] = s->getReadPointer (jmin (1, s->getNumChannels() - 1), (int) p); }
            else if (avail > 0)
            {
                pad.clear (2 * i, 0, m2); pad.clear (2 * i + 1, 0, m2);
                pad.copyFrom (2 * i, 0, *s, 0, (int) p, avail);
                pad.copyFrom (2 * i + 1, 0, *s, jmin (1, s->getNumChannels() - 1), (int) p, avail);
                L[(size_t) i] = pad.getReadPointer (2 * i); R[(size_t) i] = pad.getReadPointer (2 * i + 1);
            }
        }
        if (automated && nextEv < model.autoEv.size())
        {
            const double t = (double) (p + m2) / sr;
            std::map<String, var> ch;
            while (nextEv < model.autoEv.size() && model.autoEv[nextEv].t <= t) { ch[model.autoEv[nextEv].p] = model.autoEv[nextEv].v; ++nextEv; }
            if (! ch.empty()) { autoSetValues (am, ch); applyChannels (am); }
        }
        con.process (L.data(), R.data(), mb.get(), m2, out.getWritePointer (0, (int) p), out.getWritePointer (1, (int) p));
        if (progress && (p / blk) % 200 == 0 && ! progress ((float) p / (float) len)) return {};
    }
    // recorta el silencio final de las colas
    int end = out.getNumSamples();
    while (end > 1 && std::abs (out.getSample (0, end - 1)) < 1.0e-5f && std::abs (out.getSample (1, end - 1)) < 1.0e-5f) --end;
    out.setSize (2, jmax (1, end), true);
    return out;
}

namespace
{
    std::vector<double> bandLevels (const AudioBuffer<float>& a, double sr, double& loud)
    {
        static const double bands[10] = { 31.5, 63, 125, 250, 500, 1000, 2000, 4000, 8000, 16000 };
        const int total = a.getNumSamples();
        std::vector<double> y ((size_t) total);
        for (int i = 0; i < total; ++i)
        {
            double s = 0;
            for (int c = 0; c < a.getNumChannels(); ++c) s += a.getSample (c, i);
            y[(size_t) i] = s / jmax (1, a.getNumChannels());
        }
        if (y.size() > (size_t) (sr * 150))
        {
            const size_t st = (y.size() - (size_t) (sr * 150)) / 2;
            y = std::vector<double> (y.begin() + (long) st, y.begin() + (long) st + (long) (sr * 150));
        }
        const int n = 8192;
        dsp::FFT fft (13);
        std::vector<float> buf ((size_t) n * 2);
        std::vector<double> acc ((size_t) n / 2 + 1, 0.0);
        int used = 0;
        const int frames = jmax (1, ((int) y.size() - n) / (n / 2));
        for (int f = 0; f < frames; ++f)
        {
            const size_t off = (size_t) f * (n / 2);
            if (off + n > y.size()) break;
            double ms = 0;
            for (int i = 0; i < n; ++i) ms += y[off + (size_t) i] * y[off + (size_t) i];
            if (std::sqrt (ms / n) < 1e-4) continue;
            std::fill (buf.begin(), buf.end(), 0.0f);
            for (int i = 0; i < n; ++i) buf[(size_t) i] = (float) (y[off + (size_t) i] * (0.5 - 0.5 * std::cos (2 * MathConstants<double>::pi * i / (n - 1))));
            fft.performFrequencyOnlyForwardTransform (buf.data(), true);
            for (int k = 0; k <= n / 2; ++k) acc[(size_t) k] += (double) buf[(size_t) k] * buf[(size_t) k];
            ++used;
        }
        for (auto& v : acc) v /= jmax (1, used);
        std::vector<double> lv;
        for (double fc : bands)
        {
            double s = 0; int c = 0;
            for (int k = 0; k <= n / 2; ++k)
            {
                const double f = k * sr / n;
                if (f >= fc / std::sqrt (2.0) && f < jmin (fc * std::sqrt (2.0), sr / 2)) { s += acc[(size_t) k]; ++c; }
            }
            lv.push_back (c > 0 ? 10 * std::log10 (s / c + 1e-20) : -200.0);
        }
        // sonoridad: paso alto Butterworth 2o orden a 60 Hz + 0,6 x paso alto 1er orden a 1500 Hz
        auto hp2 = IIRCoefficients::makeHighPass (sr, 60.0, 1.0 / std::sqrt (2.0));
        IIRFilter f60; f60.setCoefficients (hp2);
        const double wc = std::tan (MathConstants<double>::pi * 1500.0 / sr);
        const double b0 = 1.0 / (1.0 + wc), a1 = (wc - 1.0) / (wc + 1.0);
        double x1 = 0, y1 = 0, ms = 0;
        for (auto v : y)
        {
            const double h = f60.processSingleSampleRaw ((float) v);
            const double hh = b0 * (h - x1) - a1 * y1; x1 = h; y1 = hh;
            const double k = hh * 0.6 + h;
            ms += k * k;
        }
        loud = 20 * std::log10 (std::sqrt (ms / jmax<size_t> (1, y.size()) + 1e-20));
        return lv;
    }
}

MatchResult matchReference (const AudioBuffer<float>& mix, double mixSr, const AudioBuffer<float>& ref, double refSr, float strength)
{
    MatchResult r;
    double lm = 0, lr = 0;
    const auto bm = bandLevels (mix, mixSr, lm), br = bandLevels (ref, refSr, lr);
    std::vector<double> diff;
    for (size_t i = 0; i < bm.size(); ++i) diff.push_back ((br[i] - lr) - (bm[i] - lm));
    auto sorted = diff; std::sort (sorted.begin(), sorted.end());
    const double med = (sorted[4] + sorted[5]) / 2;
    static const float bands[10] = { 31.5f, 63, 125, 250, 500, 1000, 2000, 4000, 8000, 16000 };
    for (size_t i = 0; i < diff.size(); ++i)
        r.bands.push_back ({ bands[i], (float) jlimit (-6.0, 6.0, (diff[i] - med) * jlimit (0.0f, 1.0f, strength)) });
    r.mixLoud = (float) lm; r.refLoud = (float) lr;
    r.gainDb = (float) jlimit (-18.0, 18.0, lr - lm);
    return r;
}

bool writeWav24 (const AudioBuffer<float>& b, double sr, const File& f)
{
    f.deleteFile();
    f.getParentDirectory().createDirectory();
    WavAudioFormat wav;
    std::unique_ptr<AudioFormatWriter> w (wav.createWriterFor (new FileOutputStream (f), sr, (unsigned int) b.getNumChannels(), 24, {}, 0));
    return w != nullptr && w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
}
}
