// La pantalla a color de la MPC HYBRID: todas sus paginas. Coordenadas: 418 x 260 (las del diseno). Cada cosa que se dibuja deja su zona, y el raton la usa
#pragma once
#include "HybridProcessor.h"

class HybridScreen final : public juce::Component, private juce::Timer
{
public:
    enum Page { Grid = 0, Wave, Steps, Notes, Disk, Mixer, Effects, ProgramPage, Tracks, SongPage, SamplePage, Classic, System, kPages };
    explicit HybridScreen (HybridProcessor&); ~HybridScreen() override; void paint (juce::Graphics&) override; void go (int p); void showEq (int which) { eqOf = which; repaint(); } int page() const { return now; }
    void dial (int steps); void arrow (int dir); void enter(); void menu(); void say (const juce::String& s) { note = s; noteAt = juce::Time::getMillisecondCounter(); repaint(); }
    void mouseDown (const juce::MouseEvent&) override; void mouseDrag (const juce::MouseEvent&) override; void mouseUp (const juce::MouseEvent&) override; void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override; void mouseDoubleClick (const juce::MouseEvent&) override; void mouseMove (const juce::MouseEvent&) override;
    void padMenu (int pad); void trackMenu (int track); void fxPluginMenu (int slot); void vstMenu (int track); void quantizeNow(); void chopMenu(); void timingMenu(); void saveMenu(); void faderMenu(); void levelsMenu(); void sequenceMenu(); void stems (const juce::File& song); int mutePage = 0;
private:
    using R = juce::Rectangle<float>; using P = juce::Point<float>; HybridProcessor& d; hybrid::Machine& m; int now = Grid; float k = 2; juce::String note; juce::uint32 noteAt = 0;
    struct Zone { R r; std::function<void (P, const juce::MouseEvent&)> down; std::function<void (P from, P at, const juce::MouseEvent&)> drag; std::function<void (float)> wheel; std::function<void()> twice, up; }; std::vector<Zone> zones; Zone held; P from; bool holding = false;
    juce::Graphics* g = nullptr; R S (R r) const { return { r.getX() * k, r.getY() * k, r.getWidth() * k, r.getHeight() * k }; }
    void box (R, juce::Colour, float round = 0); void text (R, const juce::String&, float size, juce::Colour = juce::Colour (0xffdce2ec), juce::Justification = juce::Justification::centredLeft, bool bold = false); void line (float x0, float y0, float x1, float y1, juce::Colour, float w = 0.5f);
    Zone& zone (R r) { zones.push_back ({}); zones.back().r = r; return zones.back(); } void button (R, const juce::String&, bool on, std::function<void()>, float size = 6.2f, juce::Colour onColour = juce::Colour (0xffde4854)); void knob (float cx, float cy, float r, const juce::String& name, const juce::String& value, float at, std::function<void (float)> set, juce::Colour = juce::Colour (0xfffa8c3c), float home = -1, float size = 5); void fader (R, float at, float meter, float meter2, std::function<void (float)> set, juce::Colour cap = juce::Colour (0xffcdd2da)); void choices (const juce::StringArray&, int now, std::function<void (int)>, R at); void popup (juce::PopupMenu&, R at);
    void header(); void menus(); void gridPage(); void stepGrid (R, int rows, bool velocities); void wave (R, bool big); void wavePage(); void notesPage(); void diskPage(); void mixerPage(); void effectsPage(); void programPage(); void tracksPage(); void songPage(); void samplePage(); void classicPage(); void systemPage();
    struct Row { int track, pad; juce::String name; juce::Colour c; }; std::vector<Row> rowsOf (int most); juce::String padName (int p) const; static juce::Colour colourOf (const juce::String& name, int i);
    // lo que se ve de la onda
    float viewA = 0, viewB = 1; const void* peakOf = nullptr; int peakW = 0; float peakA = -1, peakB = -1; std::vector<std::array<float, 4>> peaks; int eqOf = -1; hybrid::Eq3 eqGet() const; void eqSet (const hybrid::Eq3&); void eqPage(); int barShown = 0; bool follow = true; int rowTop = 0, mixerMode = 0, trackTop = 0, songTop = 0, fxTop = 0, noteLow = 48, field = 1;
    struct Level { HybridLibrary::Node node; std::vector<HybridLibrary::Node> items; int top = 0, pick = 0; }; std::vector<Level> path; juce::File extra; void openNode (const HybridLibrary::Node&, bool load); std::array<float, hybrid::kPads> meter {}; std::array<float, hybrid::kSlots> slotMeter {}; float mL = 0, mR = 0, mIn = 0; void timerCallback() override; juce::uint32 lastPaint = 0;
};
