#include "seq/DawExport.h"

namespace syntri::seq
{
using namespace juce;

std::map<int, std::vector<Note>> flattenArrangement (const SequencerEngine& eng, bool songMode)
{
    std::map<int, std::vector<Note>> out;
    const auto& seqs = eng.getSequences();
    const auto& song = eng.getSong();
    auto addFrom = [&] (const Sequence& sq, int64 clipStart, int clipLen, int offset, int onlyCh, int onlyNote) {
        const int L = (int) jmax ((int64) 1, sq.lengthTicks());
        for (auto& t : sq.tracks)
        {
            if (t.mute || (onlyCh >= 0 && t.program != onlyCh)) continue;
            for (auto& n : t.notes)
            {
                if (n.muted || (onlyNote >= 0 && n.note != onlyNote)) continue;
                // el patron se repite dentro del bloque desde 'offset'
                int64 x = n.tick - offset;
                while (x < 0) x += L;
                for (; x < clipLen; x += L)
                {
                    Note m = n;
                    m.tick = clipStart + x;
                    m.length = (int) jmin ((int64) n.length, (int64) clipLen - x);
                    if (m.length > 0) out[t.program].push_back (m);
                }
            }
        }
    };
    if (songMode && song.lengthTicks() > 0)
    {
        for (auto& c : song.clips)
        {
            if (! isPositiveAndBelow (c.sequence, (int) seqs.size())) continue;
            if (! song.audible (c.track)) continue;
            // una pista con bucle propio sale ya desplegada: su zona, repetida hasta el final de la cancion
            auto part = [&] (int from, int to, int shift) { if (to > from) addFrom (seqs[(size_t) c.sequence], from + shift, to - from, c.offset + from - c.start, c.channel, c.note); };
            const auto l = song.loopOf (c.track);
            if (! l.active()) { part (c.start, c.end(), 0); continue; }
            const int length = song.lengthBars() * ticksPerBar4_4;
            part (c.start, jmin (c.end(), l.end), 0);
            for (int k = l.len(); l.start + k < length; k += l.len()) part (jmax (c.start, l.start), jmin (c.end(), l.end, length - k), k);
        }
    }
    else
    {
        const auto& cur = seqs[(size_t) eng.getCurrentSequence()];
        addFrom (cur, 0, (int) cur.lengthTicks(), 0, -1, -1);
    }
    for (auto& [ch, v] : out) std::stable_sort (v.begin(), v.end(), [] (const Note& a, const Note& b) { return a.tick < b.tick; });
    return out;
}

bool writeArrangementMidi (const File& f, const DawProjectInfo& info, String& error)
{
    MidiFile mf;
    mf.setTicksPerQuarterNote (PPQ);
    MidiMessageSequence meta;
    meta.addEvent (MidiMessage::textMetaEvent (3, info.title), 0);
    meta.addEvent (MidiMessage::tempoMetaEvent ((int) std::round (60000000.0 / info.bpm)), 0);
    meta.addEvent (MidiMessage::timeSignatureMetaEvent (info.beatsPerBar, 4), 0);
    mf.addTrack (meta);
    int midiCh = 1;
    for (auto& [ch, notes] : info.notes)
    {
        MidiMessageSequence s;
        const int mc = ch == 0 ? 10 : (midiCh == 10 ? ++midiCh : midiCh);   // bateria en el canal 10 (GM)
        const auto nm = info.channelNames.count (ch) ? info.channelNames.at (ch) : "Canal " + String (ch);
        s.addEvent (MidiMessage::textMetaEvent (3, nm), 0);
        for (auto& n : notes)
        {
            s.addEvent (MidiMessage::noteOn (mc, jlimit (0, 127, n.note), (uint8) jlimit (1, 127, n.velocity)), (double) n.tick);
            s.addEvent (MidiMessage::noteOff (mc, jlimit (0, 127, n.note)), (double) (n.tick + jmax (1, n.length)));
        }
        s.updateMatchedPairs();
        mf.addTrack (s);
        if (ch != 0 && ++midiCh > 16) midiCh = 1;
    }
    f.deleteFile();
    FileOutputStream out (f);
    if (! out.openedOk()) { error = "No se puede escribir " + f.getFullPathName(); return false; }
    if (! mf.writeTo (out, 1)) { error = "Error al escribir el MIDI"; return false; }
    return true;
}

String makeReaperProject (const DawProjectInfo& info)
{
    String r;
    r << "<REAPER_PROJECT 0.1 \"6.0/x64\" 0\n";
    r << "  TEMPO " << String (info.bpm, 3) << " " << info.beatsPerBar << " 4\n";
    r << "  SAMPLERATE " << (int) info.sampleRate << " 0 0\n";
    for (auto& s : info.stems)
    {
        if (s.audioFile.isEmpty()) continue;
        const auto c = s.colour;
        r << "  <TRACK\n";
        r << "    NAME \"" << s.name.replaceCharacter ('"', '\'') << "\"\n";
        r << "    PEAKCOL " << (int) (0x1000000 | (c.getBlue() << 16) | (c.getGreen() << 8) | c.getRed()) << "\n";
        r << "    VOLPAN " << String (s.volume, 4) << " " << String (s.pan, 4) << " -1 -1 1\n";
        r << "    <ITEM\n";
        r << "      POSITION 0\n";
        r << "      LENGTH " << String (s.seconds, 6) << "\n";
        r << "      NAME \"" << s.name.replaceCharacter ('"', '\'') << "\"\n";
        r << "      <SOURCE WAVE\n";
        r << "        FILE \"" << s.audioFile << "\"\n";
        r << "      >\n";
        r << "    >\n";
        r << "  >\n";
    }
    r << ">\n";
    return r;
}

namespace
{
    String hexColour (Colour c) { return "#" + c.toDisplayString (false).toLowerCase(); }
    struct Ids { int n = 0; String next() { return "id" + String (n++); } };
    XmlElement* realParam (XmlElement& parent, const char* tag, const String& id, double value, double mn, double mx, const char* unit, const char* name)
    {
        auto* p = parent.createNewChildElement (tag);
        p->setAttribute ("id", id);
        p->setAttribute ("name", name);
        p->setAttribute ("max", mx);
        p->setAttribute ("min", mn);
        p->setAttribute ("unit", unit);
        p->setAttribute ("value", value);
        return p;
    }
}

String makeDawProjectXml (const DawProjectInfo& info)
{
    Ids ids;
    XmlElement project ("Project");
    project.setAttribute ("version", "1.0");
    auto* app = project.createNewChildElement ("Application");
    app->setAttribute ("name", "XStudio Suite");
    app->setAttribute ("version", "1.0");
    auto* tr = project.createNewChildElement ("Transport");
    auto* tempo = tr->createNewChildElement ("Tempo");
    tempo->setAttribute ("id", ids.next()); tempo->setAttribute ("name", "Tempo");
    tempo->setAttribute ("max", 999.0); tempo->setAttribute ("min", 20.0); tempo->setAttribute ("unit", "bpm"); tempo->setAttribute ("value", info.bpm);
    auto* ts = tr->createNewChildElement ("TimeSignature");
    ts->setAttribute ("id", ids.next()); ts->setAttribute ("denominator", 4); ts->setAttribute ("numerator", info.beatsPerBar);

    auto* structure = project.createNewChildElement ("Structure");
    // maestro primero (las pistas lo usan como destino)
    auto* masterTrack = new XmlElement ("Track");
    const String masterTrackId = ids.next(), masterChId = ids.next();
    masterTrack->setAttribute ("id", masterTrackId);
    masterTrack->setAttribute ("name", "Master");
    masterTrack->setAttribute ("color", "#808080");
    masterTrack->setAttribute ("contentType", "audio notes");
    masterTrack->setAttribute ("loaded", "true");
    {
        auto* mc = masterTrack->createNewChildElement ("Channel");
        mc->setAttribute ("id", masterChId); mc->setAttribute ("name", "Master");
        mc->setAttribute ("audioChannels", 2); mc->setAttribute ("role", "master"); mc->setAttribute ("solo", "false");
        auto* m = mc->createNewChildElement ("Mute"); m->setAttribute ("id", ids.next()); m->setAttribute ("name", "Mute"); m->setAttribute ("value", "false");
        realParam (*mc, "Pan", ids.next(), 0.5, 0, 1, "normalized", "Pan");
        realParam (*mc, "Volume", ids.next(), 1.0, 0, 2, "linear", "Volume");
    }
    struct Lane { String trackId; const DawStem* stem; int noteCh; };
    std::vector<Lane> lanes;
    auto addTrack = [&] (const String& name, Colour col, const char* content, float vol, float pan, const DawStem* stem, int noteCh) {
        auto* t = structure->createNewChildElement ("Track");
        const String tid = ids.next();
        t->setAttribute ("id", tid);
        t->setAttribute ("name", name);
        t->setAttribute ("color", hexColour (col));
        t->setAttribute ("contentType", content);
        t->setAttribute ("loaded", "true");
        auto* c = t->createNewChildElement ("Channel");
        c->setAttribute ("id", ids.next()); c->setAttribute ("name", name);
        c->setAttribute ("audioChannels", 2); c->setAttribute ("destination", masterChId); c->setAttribute ("role", "regular"); c->setAttribute ("solo", "false");
        auto* m = c->createNewChildElement ("Mute"); m->setAttribute ("id", ids.next()); m->setAttribute ("name", "Mute"); m->setAttribute ("value", "false");
        realParam (*c, "Pan", ids.next(), jlimit (0.0, 1.0, 0.5 + pan * 0.5), 0, 1, "normalized", "Pan");
        realParam (*c, "Volume", ids.next(), jlimit (0.0, 2.0, (double) vol), 0, 2, "linear", "Volume");
        lanes.push_back ({ tid, stem, noteCh });
    };
    for (auto& s : info.stems)
        if (s.audioFile.isNotEmpty()) addTrack (s.name, s.colour, "audio", 1.0f, 0.0f, &s, -1);   // el audio ya lleva volumen y paneo
    for (auto& [ch, notes] : info.notes)
        if (! notes.empty())
            addTrack ("MIDI - " + (info.channelNames.count (ch) ? info.channelNames.at (ch) : "Canal " + String (ch)), Colour (0xff9f8fe0), "notes", 1.0f, 0.0f, nullptr, ch);
    structure->addChildElement (masterTrack);

    auto* arr = project.createNewChildElement ("Arrangement");
    arr->setAttribute ("id", ids.next());
    auto* lanesEl = arr->createNewChildElement ("Lanes");
    lanesEl->setAttribute ("id", ids.next());
    lanesEl->setAttribute ("timeUnit", "beats");
    const double beatsPerSec = info.bpm / 60.0;
    for (auto& l : lanes)
    {
        auto* tl = lanesEl->createNewChildElement ("Lanes");
        tl->setAttribute ("id", ids.next());
        tl->setAttribute ("track", l.trackId);
        auto* clips = tl->createNewChildElement ("Clips");
        clips->setAttribute ("id", ids.next());
        if (l.stem != nullptr)
        {
            const double durBeats = l.stem->seconds * beatsPerSec;
            auto* clip = clips->createNewChildElement ("Clip");
            clip->setAttribute ("time", 0.0);
            clip->setAttribute ("duration", durBeats);
            clip->setAttribute ("playStart", 0.0);
            clip->setAttribute ("name", l.stem->name);
            auto* warps = clip->createNewChildElement ("Warps");
            warps->setAttribute ("id", ids.next());
            warps->setAttribute ("timeUnit", "beats");
            warps->setAttribute ("contentTimeUnit", "seconds");
            auto* audio = warps->createNewChildElement ("Audio");
            audio->setAttribute ("id", ids.next());
            audio->setAttribute ("algorithm", "stretch");
            audio->setAttribute ("channels", 2);
            audio->setAttribute ("duration", l.stem->seconds);
            audio->setAttribute ("sampleRate", (int) info.sampleRate);
            auto* file = audio->createNewChildElement ("File");
            file->setAttribute ("path", l.stem->audioFile);
            auto* w0 = warps->createNewChildElement ("Warp"); w0->setAttribute ("time", 0.0); w0->setAttribute ("contentTime", 0.0);
            auto* w1 = warps->createNewChildElement ("Warp"); w1->setAttribute ("time", durBeats); w1->setAttribute ("contentTime", l.stem->seconds);
        }
        else
        {
            auto* clip = clips->createNewChildElement ("Clip");
            clip->setAttribute ("time", 0.0);
            clip->setAttribute ("duration", info.lengthBeats);
            clip->setAttribute ("playStart", 0.0);
            auto* notesEl = clip->createNewChildElement ("Notes");
            notesEl->setAttribute ("id", ids.next());
            for (auto& n : info.notes.at (l.noteCh))
            {
                auto* ne = notesEl->createNewChildElement ("Note");
                ne->setAttribute ("time", (double) n.tick / PPQ);
                ne->setAttribute ("duration", (double) jmax (1, n.length) / PPQ);
                ne->setAttribute ("channel", l.noteCh == 0 ? 9 : 0);
                ne->setAttribute ("key", jlimit (0, 127, n.note));
                ne->setAttribute ("vel", jlimit (0.0, 1.0, n.velocity / 127.0));
                ne->setAttribute ("rel", 0.5);
            }
        }
    }
    project.createNewChildElement ("Scenes");
    XmlElement::TextFormat fmt;
    fmt.customEncoding = "UTF-8";
    return project.toString (fmt);
}

String makeDawProjectMetadata (const DawProjectInfo& info)
{
    XmlElement md ("MetaData");
    md.createNewChildElement ("Title")->addTextElement (info.title);
    md.createNewChildElement ("Comment")->addTextElement ("Exportado con XStudio Suite");
    XmlElement::TextFormat fmt;
    fmt.customEncoding = "UTF-8";
    return md.toString (fmt);
}

bool writeDawProject (const File& target, const File& folder, const DawProjectInfo& info, String& error)
{
    ZipFile::Builder zip;
    const auto tmp = File::createTempFile ("dawproject");
    tmp.createDirectory();
    const auto px = tmp.getChildFile ("project.xml"), mx = tmp.getChildFile ("metadata.xml");
    px.replaceWithText (makeDawProjectXml (info), false, false, "\n");
    mx.replaceWithText (makeDawProjectMetadata (info), false, false, "\n");
    zip.addFile (px, 9, "project.xml");
    zip.addFile (mx, 9, "metadata.xml");
    for (auto& s : info.stems)
        if (s.audioFile.isNotEmpty())
            zip.addFile (folder.getChildFile (s.audioFile), 0, s.audioFile);   // el audio sin comprimir (ya es WAV)
    target.deleteFile();
    bool ok = false;
    {
        FileOutputStream out (target);
        if (out.openedOk()) ok = zip.writeToStream (out, nullptr);
    }
    tmp.deleteRecursively();
    if (! ok) error = "No se pudo escribir " + target.getFullPathName();
    return ok;
}

String makeReadme (const DawProjectInfo& info, const String& folderName)
{
    String t;
    t << "XStudio Suite - exportacion para otro DAW\n"
      << "=========================================\n\n"
      << "Proyecto: " << info.title << "\n"
      << "Tempo: " << String (info.bpm, 2) << " BPM   Compas: " << info.beatsPerBar << "/4   Frecuencia: " << (int) info.sampleRate << " Hz\n\n"
      << "Contenido de la carpeta \"" << folderName << "\":\n"
      << "  Audio\\      una pista WAV de 24 bits por canal, todas empiezan en 0:00 (alineadas)\n"
      << "  MIDI\\       la cancion en MIDI, una pista por canal (la bateria en el canal 10)\n"
      << "  *.dawproject  proyecto abierto (audio + MIDI, tempo y nombres)\n"
      << "  *.rpp         proyecto de REAPER\n\n"
      << "Como abrirlo:\n"
      << "  - Studio One (5.5 o nuevo), Bitwig (5 o nuevo), Cubase (14 o nuevo): Archivo > Abrir / Importar el .dawproject.\n"
      << "  - REAPER: abre el .rpp (las rutas del audio son relativas: no muevas la carpeta Audio).\n"
      << "  - Ableton Live, FL Studio, Logic, Pro Tools y el resto: pon el tempo en " << String (info.bpm, 2)
      << " BPM y arrastra todos los WAV de la carpeta Audio al inicio del proyecto (compas 1);\n"
      << "    arrastra el .mid de la carpeta MIDI si quieres las notas para tus propios instrumentos.\n\n"
      << "Las pistas de audio ya llevan el volumen, el paneo y los efectos de cada canal tal como sonaban en XStudio.\n";
    return t;
}
}
