#include "VSHosting.h"

namespace vs
{
using namespace juce;

namespace
{
    struct PluginWindow : public DocumentWindow
    {
        PluginWindow (const String& name, AudioProcessorEditor* ed, std::function<void()> onClose)
            : DocumentWindow (name, Colour (0xff202124), DocumentWindow::closeButton), closed (std::move (onClose))
        {
            setUsingNativeTitleBar (true);
            setContentOwned (ed, true);
            setResizable (ed->isResizable(), false);
            centreWithSize (getWidth(), getHeight());
            setVisible (true);
        }
        void closeButtonPressed() override { if (closed) closed(); }
        std::function<void()> closed;
    };
}

SlotHost::SlotHost()
{
   #if JUCE_PLUGINHOST_VST3
    formats.addFormat (std::make_unique<VST3PluginFormat>());
   #endif
    if (auto x = parseXML (listFile())) list.recreateFromXml (*x);
}

SlotHost::~SlotHost()
{
    for (auto& w : windows) w.reset();
    const SpinLock::ScopedLockType sl (lock);
    for (auto& p : inst) p.reset();
}

File SlotHost::listFile() const
{
    return File::getSpecialLocation (File::userApplicationDataDirectory).getChildFile ("VocalStudio").getChildFile ("plugins.xml");
}

void SlotHost::prepare (double s, int b)
{
    sr = s; block = b;
    const SpinLock::ScopedLockType sl (lock);
    for (int i = 0; i < 2; ++i)
        if (inst[(size_t) i])
        {
            inst[(size_t) i]->prepareToPlay (sr, block);
            scratch[(size_t) i].setSize (jmax (2, inst[(size_t) i]->getTotalNumInputChannels(), inst[(size_t) i]->getTotalNumOutputChannels()), block);
        }
}

void SlotHost::processSlot (int slot, AudioBuffer<float>& b, int n)
{
    const SpinLock::ScopedTryLockType sl (lock);
    if (! sl.isLocked()) return;
    auto& p = inst[(size_t) jlimit (0, 1, slot)];
    if (p == nullptr) return;
    auto& s = scratch[(size_t) jlimit (0, 1, slot)];
    if (n > s.getNumSamples()) return;
    for (int c = 0; c < s.getNumChannels(); ++c)
        if (c < b.getNumChannels()) s.copyFrom (c, 0, b, c, 0, n); else s.clear (c, 0, n);
    AudioBuffer<float> view (s.getArrayOfWritePointers(), s.getNumChannels(), n);
    midi.clear();
    p->processBlock (view, midi);
    for (int c = 0; c < b.getNumChannels(); ++c) b.copyFrom (c, 0, s, jmin (c, s.getNumChannels() - 1), 0, n);
}

int SlotHost::scan (std::function<void (const String&)> progress)
{
    for (auto* f : formats.getFormats())
    {
        auto dead = listFile().getSiblingFile ("scan_en_curso.txt");
        PluginDirectoryScanner scanner (list, *f, f->getDefaultLocationsToSearch(), true, dead, true);
        String name;
        while (scanner.scanNextFile (true, name))
            if (progress) progress (name);
    }
    listFile().getParentDirectory().createDirectory();
    if (auto x = list.createXml()) x->writeTo (listFile());
    return list.getNumTypes();
}

bool SlotHost::load (int slot, const PluginDescription& d, String& error)
{
    slot = jlimit (0, 1, slot);
    auto p = formats.createPluginInstance (d, sr, block, error);
    if (p == nullptr) return false;
    p->enableAllBuses();
    p->prepareToPlay (sr, block);
    AudioBuffer<float> s (jmax (2, p->getTotalNumInputChannels(), p->getTotalNumOutputChannels()), jmax (block, 4096));
    windows[(size_t) slot].reset();
    std::unique_ptr<AudioPluginInstance> old;
    {
        const SpinLock::ScopedLockType sl (lock);
        old = std::move (inst[(size_t) slot]);
        inst[(size_t) slot] = std::move (p);
        scratch[(size_t) slot] = std::move (s);
    }
    old.reset();
    return true;
}

void SlotHost::unload (int slot)
{
    slot = jlimit (0, 1, slot);
    windows[(size_t) slot].reset();
    std::unique_ptr<AudioPluginInstance> old;
    { const SpinLock::ScopedLockType sl (lock); old = std::move (inst[(size_t) slot]); }
}

String SlotHost::slotName (int slot) const
{
    auto* p = instance (slot);
    return p != nullptr ? p->getName() : String();
}

void SlotHost::showEditor (int slot)
{
    slot = jlimit (0, 1, slot);
    auto* p = instance (slot);
    if (p == nullptr) return;
    if (windows[(size_t) slot] != nullptr) { windows[(size_t) slot]->toFront (true); return; }
    auto* ed = p->hasEditor() ? p->createEditorIfNeeded() : new GenericAudioProcessorEditor (*p);
    if (ed == nullptr) ed = new GenericAudioProcessorEditor (*p);
    windows[(size_t) slot] = std::make_unique<PluginWindow> ("INSERT " + String::charToString ((juce_wchar) ('A' + slot)) + " - " + p->getName(), ed,
                                                             [this, slot] { MessageManager::callAsync ([this, slot] { windows[(size_t) slot].reset(); }); });
}

String SlotHost::getState() const
{
    XmlElement root ("SLOTS");
    for (int i = 0; i < 2; ++i)
        if (auto* p = instance (i))
        {
            auto* e = root.createNewChildElement ("SLOT");
            e->setAttribute ("index", i);
            PluginDescription d; p->fillInPluginDescription (d);
            e->addChildElement (d.createXml().release());
            MemoryBlock mb; p->getStateInformation (mb);
            e->setAttribute ("state", mb.toBase64Encoding());
        }
    return root.toString();
}

void SlotHost::setState (const String& s)
{
    auto x = parseXML (s);
    if (x == nullptr) return;
    for (auto* e : x->getChildWithTagNameIterator ("SLOT"))
    {
        PluginDescription d;
        if (auto* de = e->getFirstChildElement(); de != nullptr && d.loadFromXml (*de))
        {
            String err;
            const int i = e->getIntAttribute ("index");
            if (load (i, d, err))
            {
                MemoryBlock mb;
                if (mb.fromBase64Encoding (e->getStringAttribute ("state"))) instance (i)->setStateInformation (mb.getData(), (int) mb.getSize());
            }
        }
    }
}
}
