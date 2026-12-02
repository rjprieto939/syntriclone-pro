#include "core/WaveDocument.h"

namespace syntri
{
using namespace juce;

// ============================================================================
// DiskAudioStore
// ============================================================================
File DiskAudioStore::getDirectory()
{
    static const File dir = [] {
        auto d = File::getSpecialLocation (File::tempDirectory)
                     .getChildFile ("SyntriClonePro")
                     .getChildFile ("undo-" + String (Time::currentTimeMillis()) + "-"
                                    + String (Random::getSystemRandom().nextInt (99999)));
        d.createDirectory();
        return d;
    }();
    return dir;
}

File DiskAudioStore::write (const AudioBuffer<float>& b)
{
    auto f = getDirectory().getNonexistentChildFile ("blk", ".sfb", false);
    FileOutputStream out (f);
    if (! out.openedOk())
        return {};
    out.writeInt (b.getNumChannels());
    out.writeInt64 (b.getNumSamples());
    for (int ch = 0; ch < b.getNumChannels(); ++ch)
        out.write (b.getReadPointer (ch), sizeof (float) * (size_t) b.getNumSamples());
    out.flush();
    return f;
}

AudioBuffer<float> DiskAudioStore::read (const File& f)
{
    FileInputStream in (f);
    if (! in.openedOk())
        return {};
    const int chans = in.readInt();
    const auto len = (int) in.readInt64();
    AudioBuffer<float> b (jmax (1, chans), jmax (0, len));
    for (int ch = 0; ch < chans; ++ch)
        in.read (b.getWritePointer (ch), (int) (sizeof (float) * (size_t) len));
    return b;
}

void DiskAudioStore::cleanup()
{
    getDirectory().deleteRecursively();
}

// ============================================================================
AudioBuffer<float> adaptChannels (const AudioBuffer<float>& src, int numChannels)
{
    if (src.getNumChannels() == numChannels || numChannels <= 0)
        return src;

    AudioBuffer<float> out (numChannels, src.getNumSamples());
    out.clear();
    const int n = src.getNumSamples();
    if (src.getNumChannels() == 1)
    {
        for (int ch = 0; ch < numChannels; ++ch)
            out.copyFrom (ch, 0, src, 0, 0, n);
    }
    else if (numChannels == 1)
    {
        const float g = 1.0f / (float) src.getNumChannels();
        for (int ch = 0; ch < src.getNumChannels(); ++ch)
            out.addFrom (0, 0, src, ch, 0, n, g);
    }
    else
    {
        for (int ch = 0; ch < numChannels; ++ch)
            out.copyFrom (ch, 0, src, ch % src.getNumChannels(), 0, n);
    }
    return out;
}

// ============================================================================
// Accion de deshacer: reemplaza [start, start+removeLen) por un bloque.
// Ambos bloques (el eliminado y el insertado) viven en disco.
// ============================================================================
namespace
{
    class ReplaceAction : public UndoableAction
    {
    public:
        ReplaceAction (WaveDocument& d, int64 s, int64 removeLen, const AudioBuffer<float>& ins)
            : doc (d), start (s), removedLength (removeLen), insertedLength (ins.getNumSamples())
        {
            pending.makeCopyOf (ins);
        }

        ~ReplaceAction() override
        {
            removedFile.deleteFile();
            insertedFile.deleteFile();
        }

        bool perform() override
        {
            if (! stored)
            {
                removedFile = DiskAudioStore::write (doc.copyRange (start, removedLength));
                insertedFile = DiskAudioStore::write (pending);
                doc.applyReplace (start, removedLength, pending);
                pending.setSize (0, 0);
                stored = true;
            }
            else
            {
                doc.applyReplace (start, removedLength, DiskAudioStore::read (insertedFile));
            }
            doc.setSelection (start, start + insertedLength);
            return true;
        }

        bool undo() override
        {
            doc.applyReplace (start, insertedLength, DiskAudioStore::read (removedFile));
            doc.setSelection (start, start + removedLength);
            return true;
        }

        int getSizeInUnits() override { return 1; }

    private:
        WaveDocument& doc;
        int64 start, removedLength, insertedLength;
        AudioBuffer<float> pending;
        File removedFile, insertedFile;
        bool stored = false;
    };
}

// ============================================================================
WaveDocument::WaveDocument()
{
    newDocument (44100.0, 2);
}

WaveDocument::~WaveDocument()
{
    undoManager.clearUndoHistory();
}

void WaveDocument::newDocument (double sr, int numChannels)
{
    AudioBuffer<float> empty (jmax (1, numChannels), 0);
    setContent (std::move (empty), sr, {});
}

void WaveDocument::setContent (AudioBuffer<float>&& newData, double newSampleRate, const File& f)
{
    {
        const ScopedLock sl (lock);
        buffer = std::move (newData);
        if (buffer.getNumChannels() == 0)
            buffer.setSize (2, 0);
        sampleRate = newSampleRate;
    }
    file = f;
    changed = false;
    selStart = selEnd = cursor = 0;
    markers.clear();
    undoManager.clearUndoHistory();
    notifyDataChanged();
    changed = false;
}

bool WaveDocument::loadFromFile (const File& f, AudioFormatManager& fm, String& error)
{
    std::unique_ptr<AudioFormatReader> reader (fm.createReaderFor (f));
    if (reader == nullptr)
    {
        error = "Formato de archivo no soportado: " + f.getFileName();
        return false;
    }
    if (reader->lengthInSamples > (int64) std::numeric_limits<int>::max() - 1)
    {
        error = "El archivo es demasiado largo.";
        return false;
    }

    AudioBuffer<float> data ((int) jmax (1u, reader->numChannels), (int) reader->lengthInSamples);
    reader->read (&data, 0, (int) reader->lengthInSamples, 0, true, true);
    sourceBitDepth = (int) reader->bitsPerSample;
    setContent (std::move (data), reader->sampleRate, f);

    // Marcadores (cue points) de archivos WAV
    const auto& meta = reader->metadataValues;
    const int numCues = meta.getValue ("NumCuePoints", "0").getIntValue();
    for (int i = 0; i < numCues; ++i)
    {
        const auto pos = meta.getValue ("Cue" + String (i) + "Offset", "0").getLargeIntValue();
        const auto id = meta.getValue ("Cue" + String (i) + "Identifier", String (i + 1));
        String label;
        const int numLabels = meta.getValue ("NumCueLabels", "0").getIntValue();
        for (int l = 0; l < numLabels; ++l)
            if (meta.getValue ("CueLabel" + String (l) + "Identifier", {}) == id)
                label = meta.getValue ("CueLabel" + String (l) + "Text", {});
        markers.push_back ({ pos, label.isNotEmpty() ? label : "Marca " + String (i + 1) });
    }
    return true;
}

bool WaveDocument::saveToFile (const File& f, AudioFormatManager& fm, int bitDepth, String& error)
{
    auto* format = fm.findFormatForFileExtension (f.getFileExtension());
    if (format == nullptr)
    {
        error = "No hay codificador para la extension " + f.getFileExtension();
        return false;
    }

    // Ajustar la profundidad de bits a las soportadas por el formato
    auto depths = format->getPossibleBitDepths();
    if (! depths.isEmpty() && ! depths.contains (bitDepth))
        bitDepth = depths.getLast() >= 24 && depths.contains (24) ? 24 : depths.getFirst();

    std::unordered_map<String, String> meta;
    if (format->getFormatName().containsIgnoreCase ("wav") && ! markers.empty())
    {
        meta.insert_or_assign ("NumCuePoints", String ((int) markers.size()));
        meta.insert_or_assign ("NumCueLabels", String ((int) markers.size()));
        for (int i = 0; i < (int) markers.size(); ++i)
        {
            meta.insert_or_assign ("Cue" + String (i) + "Identifier", String (i + 1));
            meta.insert_or_assign ("Cue" + String (i) + "Offset", String (markers[(size_t) i].position));
            meta.insert_or_assign ("CueLabel" + String (i) + "Identifier", String (i + 1));
            meta.insert_or_assign ("CueLabel" + String (i) + "Text", markers[(size_t) i].name);
        }
    }

    auto tmp = f.getSiblingFile (f.getFileNameWithoutExtension() + ".syntri-tmp" + f.getFileExtension());
    tmp.deleteFile();
    {
        std::unique_ptr<OutputStream> out = std::make_unique<FileOutputStream> (tmp);
        if (! static_cast<FileOutputStream*> (out.get())->openedOk())
        {
            error = "No se puede escribir en " + f.getFullPathName();
            return false;
        }

        const int quality = format->getQualityOptions().isEmpty() ? 0 : jmin (format->getQualityOptions().size() - 1, 8);
        auto options = AudioFormatWriterOptions{}
                           .withSampleRate (sampleRate)
                           .withNumChannels (getNumChannels())
                           .withBitsPerSample (bitDepth)
                           .withMetadataValues (meta)
                           .withQualityOptionIndex (quality)
                           .withSampleFormat (bitDepth == 32 && format->getFormatName().containsIgnoreCase ("wav")
                                                  ? AudioFormatWriterOptions::SampleFormat::floatingPoint
                                                  : AudioFormatWriterOptions::SampleFormat::integral);
        auto writer = format->createWriterFor (out, options);
        if (writer == nullptr)
        {
            error = "El formato no admite esta configuracion (" + String (getNumChannels()) + " canales, "
                    + String (bitDepth) + " bits, " + String (sampleRate) + " Hz).";
            tmp.deleteFile();
            return false;
        }
        const ScopedLock sl (lock);
        if (! writer->writeFromAudioSampleBuffer (buffer, 0, buffer.getNumSamples()))
        {
            error = "Error de escritura en disco.";
            return false;
        }
    }

    if (! tmp.moveFileTo (f))
    {
        error = "No se pudo reemplazar " + f.getFullPathName();
        return false;
    }
    file = f;
    changed = false;
    sendChangeMessage();
    return true;
}

void WaveDocument::convertFormat (AudioBuffer<float>&& converted, double newRate, int bitDepth)
{
    const double ratio = newRate / sampleRate;
    {
        const ScopedLock sl (lock);
        buffer = std::move (converted);
        sampleRate = newRate;
    }
    sourceBitDepth = bitDepth;
    for (auto& m : markers)
        m.position = (int64) ((double) m.position * ratio);
    selStart = selEnd = cursor = 0;
    undoManager.clearUndoHistory();
    changed = true;
    notifyDataChanged();
}

String WaveDocument::getTitle() const
{
    return file == File() ? String ("(sin titulo)") : file.getFileName();
}

// ============================================================================
void WaveDocument::setSelection (int64 start, int64 end)
{
    const auto len = getLength();
    start = jlimit<int64> (0, len, start);
    end = jlimit<int64> (0, len, end);
    if (end < start)
        std::swap (start, end);
    selStart = start;
    selEnd = end;
    cursor = start;
    sendChangeMessage();
}

void WaveDocument::setCursor (int64 pos)
{
    cursor = jlimit<int64> (0, getLength(), pos);
    selStart = selEnd = cursor;
    sendChangeMessage();
}

Range<int64> WaveDocument::getWorkRange() const
{
    return hasSelection() ? Range<int64> (selStart, selEnd) : Range<int64> (0, getLength());
}

// ============================================================================
AudioBuffer<float> WaveDocument::copyRange (int64 start, int64 length) const
{
    start = jlimit<int64> (0, getLength(), start);
    length = jlimit<int64> (0, getLength() - start, length);
    AudioBuffer<float> out (getNumChannels(), (int) length);
    const ScopedLock sl (lock);
    for (int ch = 0; ch < getNumChannels(); ++ch)
        out.copyFrom (ch, 0, buffer, ch, (int) start, (int) length);
    return out;
}

void WaveDocument::replaceRange (int64 start, int64 removeLength, const AudioBuffer<float>& insert,
                                 const String& actionName)
{
    start = jlimit<int64> (0, getLength(), start);
    removeLength = jlimit<int64> (0, getLength() - start, removeLength);
    const int chans = isEmpty() ? insert.getNumChannels() : getNumChannels();
    auto adapted = adaptChannels (insert, chans);
    undoManager.beginNewTransaction (actionName);
    undoManager.perform (new ReplaceAction (*this, start, removeLength, adapted), actionName);
}

void WaveDocument::processRange (Range<int64> range, const String& actionName,
                                 const std::function<void (AudioBuffer<float>&)>& fn)
{
    if (range.isEmpty())
        return;
    auto data = copyRange (range.getStart(), range.getLength());
    fn (data);
    replaceRange (range.getStart(), range.getLength(), data, actionName);
}

void WaveDocument::applyReplace (int64 start, int64 removeLength, const AudioBuffer<float>& insertRaw)
{
    {
        const ScopedLock sl (lock);
        const int oldLen = buffer.getNumSamples();
        const int s = (int) jlimit<int64> (0, oldLen, start);
        const int rem = (int) jlimit<int64> (0, oldLen - s, removeLength);
        const int chans = oldLen == 0 ? jmax (1, insertRaw.getNumChannels()) : buffer.getNumChannels();
        auto insert = adaptChannels (insertRaw, chans);
        const int ins = insert.getNumSamples();

        if (rem == ins && chans == buffer.getNumChannels())
        {
            for (int ch = 0; ch < chans; ++ch)
                buffer.copyFrom (ch, s, insert, ch, 0, ins);
        }
        else
        {
            const int newLen = oldLen - rem + ins;
            AudioBuffer<float> nb (chans, newLen);
            for (int ch = 0; ch < chans; ++ch)
            {
                const int srcCh = jmin (ch, buffer.getNumChannels() - 1);
                if (s > 0 && oldLen > 0)
                    nb.copyFrom (ch, 0, buffer, srcCh, 0, s);
                if (ins > 0)
                    nb.copyFrom (ch, s, insert, ch, 0, ins);
                const int tail = oldLen - s - rem;
                if (tail > 0)
                    nb.copyFrom (ch, s + ins, buffer, srcCh, s + rem, tail);
            }
            buffer = std::move (nb);
        }

        // Desplazar marcadores posteriores al punto de edicion
        const int64 delta = (int64) ins - rem;
        if (delta != 0)
            for (auto& m : markers)
                if (m.position >= s + rem)
                    m.position += delta;
                else if (m.position > s + ins)
                    m.position = s + ins;
    }
    changed = true;
    notifyDataChanged();
}

void WaveDocument::notifyDataChanged()
{
    ++dataVersion;
    sendChangeMessage();
}

// ============================================================================
void WaveDocument::addMarker (int64 pos, const String& name)
{
    markers.push_back ({ jlimit<int64> (0, getLength(), pos),
                         name.isNotEmpty() ? name : "Marca " + String ((int) markers.size() + 1) });
    std::sort (markers.begin(), markers.end(), [] (auto& a, auto& b) { return a.position < b.position; });
    changed = true;
    sendChangeMessage();
}

void WaveDocument::removeMarker (int index)
{
    if (isPositiveAndBelow (index, (int) markers.size()))
        markers.erase (markers.begin() + index);
    sendChangeMessage();
}

void WaveDocument::clearMarkers()
{
    markers.clear();
    sendChangeMessage();
}

// ============================================================================
void WaveDocument::renderBlock (AudioBuffer<float>& dest, int numSamples, int64 startSample)
{
    const ScopedTryLock sl (lock);
    if (! sl.isLocked())
    {
        dest.clear (0, numSamples);
        return;
    }
    const int len = buffer.getNumSamples();
    const int srcChans = buffer.getNumChannels();
    for (int ch = 0; ch < dest.getNumChannels(); ++ch)
    {
        auto* d = dest.getWritePointer (ch);
        if (srcChans == 0)
        {
            FloatVectorOperations::clear (d, numSamples);
            continue;
        }
        const auto* s = buffer.getReadPointer (jmin (ch, srcChans - 1));
        for (int i = 0; i < numSamples; ++i)
        {
            const auto p = startSample + i;
            d[i] = (p >= 0 && p < len) ? s[p] : 0.0f;
        }
    }
}
}
