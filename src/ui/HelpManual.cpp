#include "ui/HelpManual.h"
#include "ManualData.h"

namespace syntri
{
using namespace juce;

// sin acentos y en minusculas, para que "seccion" encuentre "sección"
String HelpManual::fold (const String& s) { return s.toLowerCase().replaceCharacters (String::fromUTF8 ("\xc3\xa1\xc3\xa9\xc3\xad\xc3\xb3\xc3\xba\xc3\xbc\xc3\xb1"), "aeiouun"); }

namespace
{
    const Colour kInk (0xffe4e7eb), kSoft (0xffa7aeb8), kPaper (0xff15181c), kSide (0xff101216), kCard (0xff20242a), kCyan (0xff56cdf0), kAmber (0xffffb03a), kRed (0xffff7a66);
    // sin los margenes de un solo color que rodean algunas fotos
    Image trimmed (const Image& im)
    {
        if (! im.isValid()) return im; const Image::BitmapData d (im, Image::BitmapData::readOnly); const auto base = d.getPixelColour (2, 2); auto same = [&] (int x, int y) { const auto c = d.getPixelColour (x, y); return std::abs (c.getRed() - base.getRed()) + std::abs (c.getGreen() - base.getGreen()) + std::abs (c.getBlue() - base.getBlue()) < 24; };
        auto row = [&] (int y) { int n = 0; for (int i = 0; i < 64; ++i) n += same (i * (d.width - 1) / 63, y); return n >= 62; }; auto col = [&] (int x) { int n = 0; for (int i = 0; i < 64; ++i) n += same (x, i * (d.height - 1) / 63); return n >= 62; };
        int t = 0, b = d.height, l = 0, r = d.width; while (t < b - 40 && row (t)) ++t; while (b > t + 40 && row (b - 1)) --b; while (l < r - 40 && col (l)) ++l; while (r > l + 40 && col (r - 1)) --r; return im.getClippedImage ({ l, t, r - l, b - t });
    }
    // texto con **negrita**
    AttributedString rich (const String& s, float size, Colour ink, const String& query, bool bold = false)
    {
        AttributedString a; a.setWordWrap (AttributedString::byWord); a.setLineSpacing (3.0f); bool b = bold; auto rest = s;
        while (rest.isNotEmpty()) { const int i = rest.indexOf ("**"); const auto part = i < 0 ? rest : rest.substring (0, i); if (part.isNotEmpty()) a.append (part, theme::uiFont (size, b), b && ! bold ? Colours::white : ink); if (i < 0) break; rest = rest.substring (i + 2); b = ! b; }
        if (query.length() > 1) { const auto plain = a.getText(), low = plain.toLowerCase(); juce::ignoreUnused (low); }
        return a;
    }
}

//============================================================================== la pagina
struct HelpManual::Page : public Component
{
    HelpManual& o; explicit Page (HelpManual& m) : o (m) {}
    struct Laid { const Block* b; Rectangle<float> r; TextLayout t; std::vector<TextLayout> cells; std::vector<float> widths; bool hit = false; Image im; };
    std::vector<Laid> laid; String query; int firstHit = -1;
    static constexpr float margin = 34;
    void build (const Chapter& c, int width)
    {
        laid.clear(); firstHit = -1; const float w = jmin (820.0f, (float) width - margin * 2); float y = 22;
        for (auto& b : c.blocks)
        {
            Laid l; l.b = &b; float x = margin, inner = w, gap = 9;
            auto put = [&] (const AttributedString& a, float width2) { l.t.createLayout (a, width2); return l.t.getHeight(); };
            float h = 0; l.hit = query.length() > 1 && fold (b.body + b.cells.joinIntoString (" ")).contains (query);
            switch (b.kind)
            {
                case Block::title: h = put (rich (b.body, 27, Colours::white, query, true), inner); gap = 14; break;
                case Block::heading: y += 12; h = put (rich (b.body, 18.5f, kCyan, query, true), inner); gap = 7; break;
                case Block::text: h = put (rich (b.body, 15.5f, kInk, query), inner); break;
                case Block::bullet: x += 18; h = put (rich (b.body, 15.5f, kInk, query), inner - 18); gap = 7; break;
                case Block::step: x += 34; h = jmax (24.0f, put (rich (b.body, 15.5f, kInk, query), inner - 34)); gap = 8; break;
                case Block::tip: case Block::warning: x += 16; h = put (rich (b.body, 15.0f, kInk, query), inner - 32) + 20; gap = 12; break;
                case Block::picture: { l.im = o.data.picture ? trimmed (o.data.picture (b.number)) : Image(); if (! l.im.isValid()) continue; h = jmin (400.0f, inner * (float) l.im.getHeight() / (float) l.im.getWidth()); gap = 14; break; }
                case Block::knobs: h = 2 * 58 + 8; gap = 14; break;
                case Block::table:
                {
                    const int n = b.cells.size(); const float first = n == 2 ? 0.30f : 0.27f;
                    for (int i = 0; i < n; ++i) { const float cw = i == 0 ? inner * first : inner * (1 - first) / (float) (n - 1); l.widths.push_back (cw); TextLayout t; t.createLayout (rich (b.cells[i], 14.5f, b.head ? kCyan : i == 0 ? Colours::white : kInk, query, b.head || i == 0), cw - 20); h = jmax (h, t.getHeight() + 14); l.cells.push_back (std::move (t)); }
                    gap = 2; break;
                }
            }
            l.r = { x, y, margin + w - x, h }; y += h + gap; if (l.hit && firstHit < 0) firstHit = (int) laid.size(); laid.push_back (std::move (l));
        }
        setSize (width, (int) y + 40); repaint();
    }
    void paint (Graphics& g) override
    {
        const auto clip = g.getClipBounds().toFloat();
        for (auto& l : laid)
        {
            const auto r = l.r; if (! r.expanded (40, 20).intersects (clip)) continue;
            if (l.hit) { g.setColour (kAmber.withAlpha (0.16f)); g.fillRoundedRectangle (r.withLeft (margin).expanded (8, 3), 4); g.setColour (kAmber); g.fillRect (margin - 12, r.getY(), 3.0f, r.getHeight()); }
            switch (l.b->kind)
            {
                case Block::bullet: g.setColour (kCyan); g.fillEllipse (r.getX() - 15, r.getY() + 7, 6, 6); l.t.draw (g, r); break;
                case Block::step: g.setColour (kCyan.withAlpha (0.18f)); g.fillEllipse (r.getX() - 34, r.getY() - 2, 24, 24); g.setColour (kCyan); g.setFont (theme::uiFont (14.0f, true)); g.drawText (String (l.b->number), Rectangle<float> (r.getX() - 34, r.getY() - 2, 24, 24), Justification::centred); l.t.draw (g, r); break;
                case Block::tip: case Block::warning: { const auto c = l.b->kind == Block::tip ? kCyan : kRed; g.setColour (c.withAlpha (0.10f)); g.fillRoundedRectangle (r.withLeft (margin), 5); g.setColour (c); g.fillRoundedRectangle (margin, r.getY(), 4, r.getHeight(), 2); l.t.draw (g, r.reduced (0, 10).withTrimmedRight (16)); break; }
                case Block::picture: { const float s = r.getHeight() / (float) l.im.getHeight(); g.setImageResamplingQuality (Graphics::highResamplingQuality); g.drawImage (l.im, r.withWidth (jmin (r.getWidth(), (float) l.im.getWidth() * s)), RectanglePlacement::xLeft); break; }
                case Block::knobs:
                {
                    const auto* n = o.data.knobs ? o.data.knobs (l.b->number) : nullptr; if (n == nullptr) break; const float cw = (r.getWidth() - 24) / 4;
                    for (int i = 0; i < 8; ++i) { const Rectangle<float> c (r.getX() + (float) (i % 4) * (cw + 8), r.getY() + (float) (i / 4) * 66, cw, 58); g.setColour (kCard); g.fillRoundedRectangle (c, 5); g.setColour (kCyan); g.setFont (theme::uiFont (13.0f, true)); g.drawText ("K" + String (i + 1), c.reduced (10, 7), Justification::topLeft); g.setColour (kInk); g.setFont (theme::uiFont (14.0f)); g.drawFittedText (n[i], c.reduced (10, 6).withTrimmedTop (17).toNearestInt(), Justification::centredLeft, 2, 0.8f); }
                    break;
                }
                case Block::table: { g.setColour (l.b->head ? kCard.brighter (0.08f) : kCard); g.fillRect (r); float x = r.getX() + 10; for (size_t i = 0; i < l.cells.size(); ++i) { l.cells[i].draw (g, { x, r.getY() + 7, l.widths[i] - 20, r.getHeight() - 7 }); x += l.widths[i]; } break; }
                default: l.t.draw (g, r); break;
            }
        }
    }
};
//============================================================================== el indice
struct HelpManual::Index : public Component
{
    HelpManual& o; std::vector<int> rows; int hover = -1; explicit Index (HelpManual& m) : o (m) {}
    static constexpr int rowH = 27;
    void fill (const String& q) { rows.clear(); for (int i = 0; i < (int) o.chapters.size(); ++i) if (q.length() < 2 || o.chapters[(size_t) i].plain.contains (q)) rows.push_back (i); setSize (jmax (10, getWidth()), jmax (rowH, (int) rows.size() * rowH + 8)); repaint(); }
    void paint (Graphics& g) override
    {
        if (rows.empty()) { g.setColour (kSoft); g.setFont (theme::uiFont (13.5f)); g.drawText ("Nada con ese texto", getLocalBounds().reduced (14, 4), Justification::centredLeft); return; }
        for (int i = 0; i < (int) rows.size(); ++i) { const Rectangle<int> r (0, 4 + i * rowH, getWidth(), rowH); const bool on = rows[(size_t) i] == o.current; if (on || i == hover) { g.setColour (kCyan.withAlpha (on ? 0.16f : 0.07f)); g.fillRect (r); } if (on) { g.setColour (kCyan); g.fillRect (r.withWidth (3)); } const auto& c = o.chapters[(size_t) rows[(size_t) i]]; g.setColour (on ? Colours::white : c.machine >= 0 ? kSoft.brighter (0.15f) : kInk); g.setFont (theme::uiFont (14.0f, on)); g.drawFittedText (c.name, r.withTrimmedLeft (c.machine >= 0 ? 30 : 16).withTrimmedRight (6), Justification::centredLeft, 1, 0.8f); }
    }
    int at (Point<int> p) const { const int i = (p.y - 4) / rowH; return p.y >= 4 && i < (int) rows.size() ? i : -1; }
    void mouseMove (const MouseEvent& e) override { if (const int i = at (e.getPosition()); i != hover) { hover = i; repaint(); } } void mouseExit (const MouseEvent&) override { hover = -1; repaint(); }
    void mouseDown (const MouseEvent& e) override { if (const int i = at (e.getPosition()); i >= 0) o.show (rows[(size_t) i]); }
};
//==============================================================================
HelpManual::HelpManual (Data d) : data (std::move (d))
{
    parse (String::fromUTF8 (ManualData::manual_txt, ManualData::manual_txtSize)); index = std::make_unique<Index> (*this); page = std::make_unique<Page> (*this);
    addAndMakeVisible (find); addAndMakeVisible (indexPort); addAndMakeVisible (pagePort); addAndMakeVisible (previous); addAndMakeVisible (next); indexPort.setViewedComponent (index.get(), false); pagePort.setViewedComponent (page.get(), false); indexPort.setScrollBarsShown (true, false); pagePort.setScrollBarsShown (true, false); pagePort.setScrollBarThickness (12);
    find.setTextToShowWhenEmpty ("Buscar: cuantizar, bucle, samplear...", kSoft); find.setFont (theme::uiFont (14.0f)); find.onTextChange = [this] { const auto q = fold (find.getText().trim()); page->query = q; index->fill (q); show (q.length() > 1 && ! index->rows.empty() && ! chapters[(size_t) current].plain.contains (q) ? index->rows.front() : current); };
    previous.onClick = [this] { show (current - 1); }; next.onClick = [this] { show (current + 1); }; setSize (1040, 680); index->fill ({}); show (0);
}
HelpManual::~HelpManual() { indexPort.setViewedComponent (nullptr, false); pagePort.setViewedComponent (nullptr, false); }

void HelpManual::parse (const String& text)
{
    bool wasTable = false;
    for (auto line : StringArray::fromLines (text))
    {
        line = line.trimEnd(); const bool isTable = line.startsWithChar ('|'); if (line.isEmpty()) { wasTable = false; continue; }
        if (line.startsWith ("# ")) { chapters.push_back ({ line.substring (2), {}, -1, {} }); chapters.back().blocks.push_back ({ Block::title, line.substring (2) }); wasTable = false; continue; } if (chapters.empty()) continue; auto& c = chapters.back(); auto& b = c.blocks;
        if (line.startsWith ("%maquina ")) { c.machine = line.substring (9).getIntValue(); b.push_back ({ Block::picture, {}, c.machine }); continue; }
        if (line.startsWith ("%mpk ")) { b.push_back ({ Block::heading, "Perillas de la MPK" }); const int n = line.substring (5).getIntValue(); Block k { Block::knobs, {}, n }; if (const auto* q = data.knobs ? data.knobs (n) : nullptr) for (int i = 0; i < 8; ++i) k.cells.add (q[i]); b.push_back (k); continue; }
        if (line == "%atajos") { Block h { Block::table, {}, 0, { "Orden", "Tecla" }, true }; b.push_back (h); for (auto& s : StringArray::fromLines (data.shortcuts)) if (s.contains ("|")) b.push_back ({ Block::table, {}, 0, { s.upToFirstOccurrenceOf ("|", false, false), s.fromFirstOccurrenceOf ("|", false, false) } }); continue; }
        if (isTable) { Block t { Block::table, {}, 0, StringArray::fromTokens (line.substring (1), "|", {}), ! wasTable }; b.push_back (t); wasTable = true; continue; } wasTable = false;
        if (line.startsWith ("## ")) b.push_back ({ Block::heading, line.substring (3) }); else if (line.startsWith ("- ")) b.push_back ({ Block::bullet, line.substring (2) }); else if (line.startsWith ("> ")) b.push_back ({ Block::tip, line.substring (2) }); else if (line.startsWith ("! ")) b.push_back ({ Block::warning, line.substring (2) });
        else if (CharacterFunctions::isDigit (line[0]) && line.substring (1, 4).contains (". ")) b.push_back ({ Block::step, line.fromFirstOccurrenceOf (". ", false, false), line.getIntValue() }); else b.push_back ({ Block::text, line });
    }
    for (auto& c : chapters) { String all; for (auto& b : c.blocks) all << b.body << " " << b.cells.joinIntoString (" ") << " "; c.plain = fold (all.replace ("**", "")); }
}
void HelpManual::show (int c)
{
    const bool moved = c != current; current = jlimit (0, (int) chapters.size() - 1, c); page->build (chapters[(size_t) current], jmax (200, pagePort.getWidth() - 14)); if (page->firstHit >= 0) pagePort.setViewPosition (0, jmax (0, (int) page->laid[(size_t) page->firstHit].r.getY() - 60)); else if (moved || page->query.isEmpty()) pagePort.setViewPosition (0, 0);
    previous.setEnabled (current > 0); next.setEnabled (current + 1 < (int) chapters.size()); index->repaint(); for (int i = 0; i < (int) index->rows.size(); ++i) if (index->rows[(size_t) i] == current) { const int y = 4 + i * Index::rowH; if (y < indexPort.getViewPositionY() || y + Index::rowH > indexPort.getViewPositionY() + indexPort.getHeight()) indexPort.setViewPosition (0, jmax (0, y - indexPort.getHeight() / 2)); }
}
void HelpManual::open (const String& name) { for (int i = 0; i < (int) chapters.size(); ++i) if (chapters[(size_t) i].name.startsWithIgnoreCase (name)) { show (i); return; } }
void HelpManual::openMachine (int n) { for (int i = 0; i < (int) chapters.size(); ++i) if (chapters[(size_t) i].machine == n) { show (i); return; } }
void HelpManual::resized()
{
    auto r = getLocalBounds(); auto side = r.removeFromLeft (250); find.setBounds (side.removeFromTop (48).reduced (10, 9)); indexPort.setBounds (side); index->setSize (indexPort.getWidth() - indexPort.getScrollBarThickness(), index->getHeight()); auto foot = r.removeFromBottom (44).reduced (20, 8); previous.setBounds (foot.removeFromLeft (110)); next.setBounds (foot.removeFromRight (110)); pagePort.setBounds (r.withTrimmedLeft (1)); if (page != nullptr) show (current);
}
void HelpManual::paint (Graphics& g) { g.fillAll (kPaper); g.setColour (kSide); g.fillRect (0, 0, 250, getHeight()); g.setColour (Colours::white.withAlpha (0.08f)); g.fillRect (250, 0, 1, getHeight()); g.fillRect (251, getHeight() - 44, getWidth() - 251, 1); }
}
