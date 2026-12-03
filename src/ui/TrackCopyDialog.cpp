#include "ui/TrackCopyDialog.h"
#include "ui/CreateView.h"
#include "seq/SongTools.h"

namespace syntri
{
using namespace juce;
using namespace syntri::seq;

int TrackCopyDialog::copyTracks (SequencerEngine& eng, int from, int to, const std::vector<int>& channels, bool replace, bool withAutomation)
{
    return seq::copyTracks (eng, from, to, channels, replace, withAutomation);
}

TrackCopyDialog::TrackCopyDialog (SequencerEngine& e, CreateView& o) : engine (e), owner (o)
{
    const auto& seqs = engine.getSequences();
    const auto& cur = seqs[(size_t) engine.getCurrentSequence()];
    title.setText ("Copiar pistas de \"" + cur.name + "\"", dontSendNotification);
    title.setFont (theme::uiFont (14.0f, true));
    addAndMakeVisible (title);
    for (int ch = 0; ch < (int) cur.tracks.size(); ++ch)
    {
        if (cur.tracks[(size_t) ch].notes.empty()) continue;
        auto* t = checks.add (new ToggleButton (owner.channelName (ch) + "   (" + String ((int) cur.tracks[(size_t) ch].notes.size()) + " notas)"));
        t->setToggleState (true, dontSendNotification);
        addAndMakeVisible (t);
        channelOf.push_back (ch);
    }
    for (int i = 0; i < (int) seqs.size(); ++i)
        if (i != engine.getCurrentSequence())
            target.addItem (String (i + 1).paddedLeft ('0', 2) + " - " + seqs[(size_t) i].name, i + 1);
    target.addItem ("Patron nuevo (vacio)", 1000);
    target.setSelectedId (target.getNumItems() > 1 ? target.getItemId (0) : 1000, dontSendNotification);
    mode.addItem ("Anadir a lo que ya tiene", 1);
    mode.addItem ("Reemplazar esas pistas", 2);
    mode.setSelectedId (1, dontSendNotification);
    withAuto.setToggleState (true, dontSendNotification);
    all.onClick = [this] { for (auto* c : checks) c->setToggleState (true, dontSendNotification); };
    none.onClick = [this] { for (auto* c : checks) c->setToggleState (false, dontSendNotification); };
    cancel.onClick = [this] { close(); };
    doCopy.onClick = [this] {
        std::vector<int> chans;
        for (int i = 0; i < checks.size(); ++i) if (checks[i]->getToggleState()) chans.push_back (channelOf[(size_t) i]);
        if (chans.empty()) return;
        const int from = engine.getCurrentSequence();
        int to = target.getSelectedId() - 1;
        if (target.getSelectedId() == 1000)
        {
            auto& v = engine.edit();
            if (v.size() >= 99) return;
            Sequence s;
            s.bars = v[(size_t) from].bars;
            s.beatsPerBar = v[(size_t) from].beatsPerBar;
            s.name = v[(size_t) from].name + " (pistas)";
            v.push_back (s);
            to = (int) v.size() - 1;
        }
        const int n = copyTracks (engine, from, to, chans, mode.getSelectedId() == 2, withAuto.getToggleState());
        owner.edited();
        owner.selectSequence (to); // se abre el patron destino para seguir editando
        owner.notify (String (n) + " NOTAS COPIADAS");
        close();
    };
    for (Component* c : { (Component*) &targetLbl, (Component*) &target, (Component*) &mode, (Component*) &withAuto, (Component*) &all, (Component*) &none,
                          (Component*) &doCopy, (Component*) &cancel })
        addAndMakeVisible (c);
    setSize (520, 220 + checks.size() * 26);
}

void TrackCopyDialog::close()
{
    if (auto* w = findParentComponentOfClass<DocumentWindow>())
        MessageManager::callAsync ([sp = Component::SafePointer<DocumentWindow> (w)] { if (sp != nullptr) sp->closeButtonPressed(); });
}

void TrackCopyDialog::resized()
{
    auto r = getLocalBounds().reduced (12);
    title.setBounds (r.removeFromTop (26));
    auto sel = r.removeFromTop (26);
    all.setBounds (sel.removeFromLeft (80));
    sel.removeFromLeft (6);
    none.setBounds (sel.removeFromLeft (80));
    r.removeFromTop (4);
    for (auto* c : checks) c->setBounds (r.removeFromTop (26));
    r.removeFromTop (8);
    auto t = r.removeFromTop (28);
    targetLbl.setBounds (t.removeFromLeft (70));
    target.setBounds (t);
    r.removeFromTop (4);
    mode.setBounds (r.removeFromTop (28));
    withAuto.setBounds (r.removeFromTop (26));
    auto b = r.removeFromBottom (30);
    cancel.setBounds (b.removeFromRight (100));
    b.removeFromRight (8);
    doCopy.setBounds (b.removeFromRight (120));
}
}
