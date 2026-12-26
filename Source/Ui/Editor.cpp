#include "Editor.h"

namespace oz
{
    using namespace look;
    using juce::Graphics;
    using juce::MouseEvent;
    using C = juce::Justification;

    //==============================================================================
    // Aufklappliste
    void Menu::open (Rect a, Groups g, int current, std::function<void (int)> p, std::function<bool (int)> en)
    {
        groups = std::move (g); cur = current; pick = std::move (p); enabled = std::move (en);
        rows.clear(); first.clear(); openGroup = hoverMain = hoverSub = -1;
        int named = 0, n = 0;
        for (auto& q : groups) named += q.name.isNotEmpty();
        const bool cascade = named > 1 || (named == 1 && groups.size() > 1);
        for (int i = 0; i < (int) groups.size(); ++i)
        {
            const auto& q = groups[(size_t) i]; first.push_back (n);
            if (cascade && q.name.isNotEmpty()) rows.push_back ({ i, -1, q.name, cur >= n && cur < n + q.items.size() });
            else for (int k = 0; k < q.items.size(); ++k) rows.push_back ({ -1, n + k, q.items[k], false });
            n += q.items.size();
        }
        if (rows.empty()) return;
        cols = juce::jlimit (1, 3, ((int) rows.size() + 19) / 20);
        float widest = 0; for (auto& r : rows) widest = juce::jmax (widest, look::width (font (12.5f, semi), T (r.text)) + (r.item >= 0 && enabled && ! enabled (r.item) ? 64.0f : 40.0f));
        colW = juce::jlimit (110.0f, 260.0f, juce::jmax (widest, juce::jmin (240.0f, a.getWidth())));
        const float h = (float) perCol() * 24 + 10, w = colW * (float) cols;
        float x = juce::jlimit (32.0f, 1248.0f - w, a.getX()), y = a.getBottom() + 3;
        if (y + h > 786) y = a.getY() - h - 3 >= 4 ? a.getY() - h - 3 : juce::jmax (4.0f, 786 - h);
        main = { x, y, w, h }; sub = {};
        setVisible (true); toFront (true); repaint();
    }
    void Menu::close()                                       { setVisible (false); pick = nullptr; }
    Rect Menu::rowRect (int i) const                         { const int n = perCol(); return { main.getX() + colW * (float) (i / n), main.getY() + 5 + 24.0f * (float) (i % n), colW, 24 }; }

    void Menu::showGroup (int row)
    {
        const int g = row >= 0 ? rows[(size_t) row].group : -1; if (g == openGroup) return;
        openGroup = g; hoverSub = -1;
        if (g < 0) { sub = {}; repaint(); return; }
        const auto& items = groups[(size_t) g].items; float w = 120; for (int i = 0; i < items.size(); ++i) w = juce::jmax (w, look::width (font (12.5f, semi), T (items[i])) + (enabled && ! enabled (first[(size_t) g] + i) ? 60.0f : 30.0f));
        w = juce::jmin (300.0f, w); const float h = (float) items.size() * 24 + 10; float x = rowRect (row).getRight() - 3, y = rowRect (row).getY() - 5;
        if (y + h > 786) y = juce::jmax (4.0f, 786 - h);
        if (x + w > 1250) x = rowRect (row).getX() - w + 3;
        sub = { x, y, w, h }; repaint();
    }

    void Menu::paint (Graphics& g)
    {
        const auto box = [&] (Rect r)
        {
            for (int i = 8; i > 0; --i) { g.setColour (juce::Colours::black.withAlpha (.07f)); g.fillRoundedRectangle (r.expanded ((float) i * 1.6f).translated (0, 6), 8); }
            g.setGradientFill (juce::ColourGradient (Colour (0xff202227), 0, r.getY(), Colour (0xff141518), 0, r.getBottom(), false)); g.fillRoundedRectangle (r, 5);
            g.setColour (Colour (0xff4a4f57)); g.drawRoundedRectangle (r.reduced (.5f), 5, 1);
        };
        const auto item = [&] (Rect r, const String& t, bool on, bool hot, bool group, bool en)
        {
            if (on || hot) { g.setColour (on && ! group ? digit.withAlpha (hot ? .24f : .14f) : juce::Colours::white.withAlpha (.12f)); g.fillRect (r.reduced (1, 0)); }
            text (g, T (t), r.withTrimmedLeft (12).withTrimmedRight (group ? 20.0f : 6.0f), font (12.5f, semi), (on ? digit : Colour (0xffe6e8eb)).withMultipliedAlpha (en ? 1.0f : .35f));
            if (group) arrow (g, { r.getRight() - 12, r.getCentreY() }, 7, 1, Colour (0xff8e949c));
            if (! en) text (g, upper (T ("Soon")), r.withTrimmedRight (9), font (9, bold, .12f), Colour (0xff8e949c), C::centredRight);
        };
        box (main);
        for (int i = 0; i < (int) rows.size(); ++i)
        {
            const auto& r = rows[(size_t) i]; const bool grp = r.group >= 0;
            item (rowRect (i), r.text, grp ? r.has : r.item == cur, i == hoverMain || (grp && r.group == openGroup), grp, grp || ! enabled || enabled (r.item));
        }
        if (openGroup < 0) return;
        box (sub); const auto& items = groups[(size_t) openGroup].items; const int base = first[(size_t) openGroup];
        for (int k = 0; k < items.size(); ++k) item ({ sub.getX(), sub.getY() + 5 + 24.0f * (float) k, sub.getWidth(), 24 }, items[k], base + k == cur, k == hoverSub, false, ! enabled || enabled (base + k));
    }
    void Menu::mouseMove (const MouseEvent& e)
    {
        int m = -1, s = -1;
        if (openGroup >= 0 && sub.contains (e.position)) s = juce::jlimit (0, groups[(size_t) openGroup].items.size() - 1, (int) ((e.position.y - sub.getY() - 5) / 24));
        else if (main.contains (e.position)) for (int i = 0; i < (int) rows.size(); ++i) if (rowRect (i).contains (e.position)) m = i;
        if (m >= 0) showGroup (m);
        if (m != hoverMain || s != hoverSub) { hoverMain = m; hoverSub = s; repaint(); }
    }
    void Menu::mouseDown (const MouseEvent& e)
    {
        mouseMove (e); int i = -1;
        if (hoverSub >= 0) i = first[(size_t) openGroup] + hoverSub;
        else if (hoverMain >= 0) { if (rows[(size_t) hoverMain].group >= 0) return; i = rows[(size_t) hoverMain].item; }
        if (i >= 0 && enabled && ! enabled (i)) return;
        const auto fn = pick; close();
        if (i >= 0 && fn) fn (i);
    }
    bool Menu::keyPressed (const juce::KeyPress& k)          { if (k == juce::KeyPress::escapeKey) { close(); return true; } return false; }

    //==============================================================================
    namespace
    {
        struct Icon : Live                                    // Pfeile, Rückgängig, Liste
        {
            enum Kind { undo, redo, list, prev, next };
            Icon (Root& r, Kind k, std::function<void()> c) : Live (r), kind (k), click (std::move (c)) {}
            void poll() override                              { const bool v = ! active || active(); if (v != lit) { lit = v; repaint(); } }
            void paint (Graphics& g) override
            {
                const auto r = getLocalBounds().toFloat(); const auto c = r.getCentre();
                if (kind <= redo)
                {
                    g.setOpacity (1); const float a = lit ? 1.0f : .45f; g.beginTransparencyLayer (a); look::key (g, r.reduced (1).withTrimmedBottom (1), false, hover && lit);
                    juce::Path p; const float s = kind == undo ? 1.0f : -1.0f; p.addCentredArc (c.x, c.y + .5f, 5, 5, 0, -1.9f * s, 1.9f * s, true); g.setColour (ink); g.strokePath (p, juce::PathStrokeType (1.6f));
                    const auto tip = c.translated (0, .5f).getPointOnCircumference (5, -1.9f * s); arrow (g, tip.translated (-.3f * s, .6f), 6.5f, kind == undo ? 0 : 0, ink); g.endTransparencyLayer(); return;
                }
                const Colour col = hover ? juce::Colours::white : kind == list ? Colour (0xffb8bdc4) : Colour (0xff8a8f97);
                if (kind == list) { g.setColour (col); for (int i = -1; i <= 1; ++i) g.fillRect (Rect (11, 1.6f).withCentre ({ c.x, c.y + 4.0f * (float) i })); }
                else arrow (g, c, 9, kind == prev ? 3 : 1, col);
            }
            void mouseUp (const MouseEvent& e) override       { if (getLocalBounds().contains (e.getPosition())) { auto f = click; f(); } }
            Kind kind; std::function<void()> click; std::function<bool()> active; bool lit = true;
        };

        struct PresetName : Live
        {
            using Live::Live;
            void poll() override                              { if (++tick % 8 == 1) dirty = proc.presetModified(); const auto t = proc.presetCode() + "|" + proc.presetName() + (dirty ? "*" : ""); if (t != shown) { shown = t; repaint(); } }
            void paint (Graphics& g) override
            {
                const auto r = getLocalBounds().toFloat(); const auto c = proc.presetCode(); const float w = look::width (mono (12), c);
                text (g, c, r, mono (12), digit.withAlpha (.8f)); const auto n = proc.presetName().toUpperCase() + (dirty ? " *" : ""); const auto a = r.withTrimmedLeft (w + 8);
                g.setColour (digit.withAlpha (.12f)); g.setFont (mono (18)); for (auto d : { juce::Point<float> (0, 1), juce::Point<float> (1, 0), juce::Point<float> (-1, 0), juce::Point<float> (0, -1) }) g.drawText (n, a.translated (d.x, d.y), C::centredLeft, true);
                text (g, n, a, mono (18), hover ? digit.brighter (.3f) : digit); arrow (g, { juce::jmin (r.getRight() - 6, a.getX() + look::width (mono (18), n) + 10), r.getCentreY() + 1 }, 7, 0, digit.withAlpha (.7f));
            }
            void mouseDown (const MouseEvent&) override
            {
                proc.rescan(); auto idx = std::make_shared<std::vector<int>>(); const auto g = presetGroups (proc, true, *idx);
                const auto it = std::find (idx->begin(), idx->end(), proc.currentPreset()); const int cur = it == idx->end() ? -1 : (int) (it - idx->begin());
                auto& p = proc; root.menu (*this, g, cur, [&p, idx] (int i) { p.loadPreset ((*idx)[(size_t) i]); });
            }
            String shown; bool dirty = false; int tick = 0;
        };

        struct MidiLed : Live
        {
            using Live::Live;
            void poll() override                              { const int n = proc.midiActivity.load(); bool held = false; for (int i = 0; i < 128 && ! held; ++i) held = proc.keyboard.isNoteOnForChannels (0xffff, i); const bool v = held || n != count; count = n; if (v != lit) { lit = v; repaint(); } }
            void paint (Graphics& g) override                 { const auto c = getLocalBounds().toFloat().getCentre(); if (lit) led (g, { c.x, 12 }, 10, ledOn, true); else { g.setColour (ledDead); g.fillEllipse (Rect (10, 10).withCentre ({ c.x, 12 })); } engraved (g, "MIDI", { 0, 20, (float) getWidth(), 12 }, 9.5f, silverText, C::centred, .12f, false); }
            int count = 0; bool lit = false;
        };

        struct Wheel : Live
        {
            Wheel (Root& r, bool b) : Live (r), isBend (b)    { setMouseCursor (juce::MouseCursor::UpDownResizeCursor); }
            std::atomic<float>& v()                           { return isBend ? proc.wheelBend : proc.wheelMod; }
            void poll() override                              { if (v().load() != shown) { shown = v().load(); repaint(); } }
            void paint (Graphics& g) override
            {
                const Rect r ((float) getWidth() * .5f - 8, 0, 16, 34); g.setColour (juce::Colours::white.withAlpha (.4f)); g.fillRoundedRectangle (r.translated (0, 1), 4);
                juce::ColourGradient q (Colour (0xff0b0d10), r.getX(), 0, Colour (0xff0b0d10), r.getRight(), 0, false); q.addColour (.5, Colour (0xff2a2e35)); g.setGradientFill (q); g.fillRoundedRectangle (r, 4);
                const Rect k (r.getX() + 2, 2 + (1 - v().load()) * 24, 12, 6); g.setGradientFill (juce::ColourGradient (juce::Colours::white, 0, k.getY(), Colour (0xffaeb3ba), 0, k.getBottom(), false)); g.fillRoundedRectangle (k, 2);
                engraved (g, isBend ? "Bend" : "Mod", { 0, 36, (float) getWidth(), 11 }, 8.5f, silverText, C::centred, .1f, false);
            }
            void put (float x)                                { v() = juce::jlimit (0.0f, 1.0f, x); proc.wheelsMoved = true; poll(); }
            void mouseDown (const MouseEvent& e) override     { start = v().load(); y0 = e.position.y; }
            void mouseDrag (const MouseEvent& e) override     { put (start + (y0 - e.position.y) / 60); }
            void mouseUp (const MouseEvent&) override         { if (isBend) put (.5f); }
            bool isBend; float shown = -1, start = 0, y0 = 0;
        };

        struct Keys : Live                                    // drei Oktaven und etwas mehr: 36 weiße Tasten
        {
            using Live::Live;
            int base() const                                  { return 12 * proc.octave; }
            static int white (int i)                          { static const int s[] { 0, 2, 4, 5, 7, 9, 11 }; return i / 7 * 12 + s[i % 7]; }
            void poll() override
            {
                juce::uint64 a = 0, b = 0; for (int i = 0; i < 64; ++i) { if (proc.keyboard.isNoteOnForChannels (0xffff, i)) a |= 1ull << i; if (proc.keyboard.isNoteOnForChannels (0xffff, i + 64)) b |= 1ull << i; }
                if (a != lo || b != hi || base() != shownBase) { lo = a; hi = b; shownBase = base(); repaint(); }
            }
            bool down (int n) const                           { return n >= 0 && n < 128 && ((n < 64 ? lo >> n : hi >> (n - 64)) & 1) != 0; }
            Rect body() const                                 { return getLocalBounds().toFloat().reduced (1).withTrimmedTop (3); }
            void paint (Graphics& g) override
            {
                const auto all = getLocalBounds().toFloat(); g.setColour (Colour (0xff5a6068)); g.fillRoundedRectangle (all, 3); g.setColour (Colour (0xff7a1c12)); g.fillRoundedRectangle (all.withHeight (6), 3);
                const auto r = body(); const float w = r.getWidth() / 36; g.setColour (Colour (0xff1a1d22)); g.fillRect (r);
                for (int i = 0; i < 36; ++i)
                {
                    const int n = base() + white (i); const bool on = down (n), ok = n < 128; const Rect k (r.getX() + w * (float) i, r.getY(), w - 1, r.getHeight());
                    juce::ColourGradient q (on ? Colour (0xffffd9d2) : Colour (0xffedeff1), 0, k.getY(), on ? Colour (0xfff4a397) : Colour (0xffe3e6e9), 0, k.getBottom(), false); if (! on) q.addColour (.7, juce::Colours::white);
                    g.setGradientFill (q); g.setOpacity (ok ? 1.0f : .4f); g.fillRect (k); g.setColour (on ? osc : silverText); g.fillRect (k.withTop (k.getBottom() - 3));
                }
                for (int i = 0; i < 35; ++i) if (i % 7 != 2 && i % 7 != 6)
                {
                    const bool on = down (base() + white (i) + 1); const Rect k = black (i); g.setColour (juce::Colours::black.withAlpha (.3f)); g.fillRoundedRectangle (k.translated (0, 2), 2);
                    juce::ColourGradient q (on ? Colour (0xff8c1f12) : Colour (0xff2a2e35), 0, k.getY(), on ? osc : Colour (0xff3a3f47), 0, k.getBottom(), false); if (! on) q.addColour (.85, Colour (0xff0e1014)); g.setGradientFill (q); g.fillRoundedRectangle (k, 2);
                }
            }
            Rect black (int i) const                          { const auto r = body(); const float w = r.getWidth() / 36; return { r.getX() + w * (float) (i + 1) - w * .31f, r.getY(), w * .61f, r.getHeight() * .6f }; }
            int noteAt (juce::Point<float> p) const           { for (int i = 0; i < 35; ++i) if (i % 7 != 2 && i % 7 != 6 && black (i).contains (p)) return base() + white (i) + 1; const auto r = body(); return base() + white (juce::jlimit (0, 35, (int) ((p.x - r.getX()) / r.getWidth() * 36))); }
            void play (int n, float v)                        { if (n == held) return; if (held >= 0) proc.keyboard.noteOff (1, held, 0); held = n >= 0 && n < 128 ? n : -1; if (held >= 0) proc.keyboard.noteOn (1, held, v); }
            void mouseDown (const MouseEvent& e) override     { play (noteAt (e.position), juce::jlimit (.25f, 1.0f, .35f + .65f * e.position.y / (float) getHeight())); }
            void mouseDrag (const MouseEvent& e) override     { play (noteAt (e.position), .8f); }
            void mouseUp (const MouseEvent&) override         { play (-1, 0); }
            ~Keys() override                                  { if (held >= 0) proc.keyboard.noteOff (1, held, 0); }
            juce::uint64 lo = 0, hi = 0; int shownBase = -1, held = -1;
        };
    }

    Groups presetGroups (const Processor& p, bool withCodes, std::vector<int>& index)
    {
        constexpr int most = 30;                              // mehr passt nicht untereinander: "User 1-30", "User 31-60"
        Groups g; const auto& b = p.presets();
        const auto add = [&] (const String& name, const std::function<bool (const PresetInfo&)>& ok)
        {
            std::vector<int> hits; for (size_t i = 0; i < b.size(); ++i) if (ok (b[i])) hits.push_back ((int) i);
            const int n = (int) hits.size();
            for (int from = 0; from < n; from += most)
            {
                const int to = juce::jmin (n, from + most); Group q { n > most ? name + " " + String (from + 1) + "-" + String (to) : name, {} };
                for (int k = from; k < to; ++k) { const auto& i = b[(size_t) hits[(size_t) k]]; q.items.add (withCodes ? i.code + "   " + i.name : i.name); index.push_back (hits[(size_t) k]); }
                g.push_back (q);
            }
        };
        auto cats = presetCategories(); if (withCodes) cats.add ("Init");
        for (auto& c : cats) add (T (c), [&] (const PresetInfo& i) { return ! i.user && i.pack.isEmpty() && i.category == c; });
        add (T ("User"), [] (const PresetInfo& i) { return i.user; });
        for (auto& k : p.packs()) add (k.name, [&] (const PresetInfo& i) { return i.pack == k.id; });
        return g;
    }

    //==============================================================================
    Root::Root (Processor& p) : proc (p), dropdown (*this)
    {
        setWantsKeyboardFocus (true);
        back.draw = [] (Graphics& g)
        {
            g.fillAll (Colour (0xff141517)); cheek (g, { 0, 0, 22, 800 }, true); cheek (g, { 1258, 0, 22, 800 }, false);
            panel (g, { 28, 6, 1224, 64 }, Metal::dark); panel (g, { 28, 736, 1224, 58 }, Metal::dark, { 233, 140 });
            engraved (g, "Faderhaus", { 50, 14, 120, 12 }, 10, Colour (0xffd0d4d9), C::centredLeft, .12f, false);
            const auto f = font (30, extra, .06f); const float w = look::width (f, "FH ");
            for (float dy : { 1.0f, 0.0f }) { const bool s = dy > 0; text (g, "FH", { 50, 25 + dy, 60, 36 }, f, s ? juce::Colours::black.withAlpha (.6f) : Colour (0xffe8473a)); text (g, "OSZILLO", { 50 + w, 25 + dy, 160, 36 }, f, s ? juce::Colours::black.withAlpha (.6f) : Colour (0xffeef0f2)); }
            screen (g, { 766, 18, 310, 40 }); glass (g, { 766, 18, 310, 40 });
        };
        addAndMakeVisible (back);
        buildHeader();
        addChildComponent (dropdown);
        setSize (width, height);
        showPage (proc.uiPage);
        startTimerHz (30);
    }
    Root::~Root()                                            { stopTimer(); }

    void Root::buildHeader()
    {
        const auto add = [this] (auto* c, float x, float y, float w, float h) -> auto& { header.add (c); addAndMakeVisible (c); c->setBounds (Rect (x, y, w, h).toNearestInt()); return *c; };
        static const char* tabs[] { "OSC", "MIX", "FX", "MOD", "ARP/SEQ", "GLOBAL" };
        for (int i = 0; i < 6; ++i) { auto& k = add (new Key (*this, Key::Style::tab, tabs[i]), 227 + 68.0f * (float) i, 18, 64, 41); k.on = [this, i] { return pageIndex == i; }; k.click = [this, i] { showBrowser (false); showPage (i); }; }
        auto& u = add (new Icon (*this, Icon::undo, [this] { proc.undo(); rebuildPage(); }), 698, 25, 28, 28); u.active = [this] { return proc.canUndo(); }; u.setTooltip (T ("Undo"));
        auto& r = add (new Icon (*this, Icon::redo, [this] { proc.redo(); rebuildPage(); }), 728, 25, 28, 28); r.active = [this] { return proc.canRedo(); }; r.setTooltip (T ("Redo"));
        add (new PresetName (*this), 778, 20, 226, 36).setTooltip (T ("Browse presets"));
        add (new Icon (*this, Icon::list, [this] { showBrowser (browser == nullptr); }), 1006, 24, 22, 28).setTooltip (T ("Preset browser"));
        add (new Icon (*this, Icon::prev, [this] { proc.stepPreset (-1); rebuildPage(); }), 1029, 24, 20, 28).setTooltip (T ("Previous preset"));
        add (new Icon (*this, Icon::next, [this] { proc.stepPreset (1); rebuildPage(); }), 1050, 24, 20, 28).setTooltip (T ("Next preset"));
        add (new MidiLed (*this), 1138, 20, 40, 34);
        auto& m = add (new Knob (*this, gloP (G::master), "Master", 20, Colour (0xff9aa0a8), Face::alu), 0, 0, 10, 10); m.light = true; m.centreOn (1206, 8);

        add (new Wheel (*this, true), 46, 742, 28, 48); add (new Wheel (*this, false), 72, 742, 28, 48);
        auto& po = add (new Field (*this, "POLY", gloP (G::voices)), 104, 746, 52, 37); po.light = true;
        auto& gl = add (new Field (*this, "GLIDE", [this] { return String (juce::roundToInt (conv::glideMs (proc.value (gloP (G::glide))))) + "ms"; }), 162, 746, 52, 37); gl.light = true;
        gl.param = gloP (G::glide); gl.get = [this] { return conv::glideMs (proc.value (gloP (G::glide))); }; gl.set = [this] (float v) { proc.set (gloP (G::glide), std::sqrt (v / 2000)); }; gl.hi = 2000; gl.step = 10;
        auto& oc = add (new Field (*this, "OCTAVE", [this] { return "- C" + String (proc.octave) + " +"; }), 224, 746, 78, 37); oc.light = true; oc.undoable = false;
        oc.get = [this] { return (float) proc.octave; }; oc.set = [this] (float v) { proc.octave = (int) v; }; oc.lo = 0; oc.hi = 6; oc.def = 3;
        // Klick auf die Hälften: eine Oktave tiefer oder höher
        struct Half : juce::Component { std::function<void()> f; void mouseDown (const MouseEvent&) override { f(); } };
        for (int i = 0; i < 2; ++i) { auto& h = add (new Half(), 224 + 52.0f * (float) i, 760, 26, 23); h.f = [this, i] { proc.octave = juce::jlimit (0, 6, proc.octave + (i == 0 ? -1 : 1)); }; h.setMouseCursor (juce::MouseCursor::PointingHandCursor); }
        add (new Keys (*this), 312, 741, 918, 48);
    }

    void Root::showPage (int i)
    {
        pageIndex = proc.uiPage = juce::jlimit (0, 5, i); current.reset();
        current = i == 1 ? makeMixPage (*this) : i == 2 ? makeFxPage (*this) : i == 3 ? makeModPage (*this) : i == 4 ? makeArpPage (*this) : i == 5 ? makeGlobalPage (*this) : makeOscPage (*this);
        addAndMakeVisible (*current); current->setBounds (28, 75, 1224, 656);
        if (browser != nullptr) browser->toFront (false);
        dropdown.toFront (false); timerCallback();
    }
    void Root::rebuildPage()                                 { if (current != nullptr) { current->layout(); current->back.repaint(); timerCallback(); } }
    void Root::showBrowser (bool on)
    {
        browser.reset(); if (! on) { rebuildPage(); return; }
        proc.rescan();
        browser = makeBrowser (*this); addAndMakeVisible (*browser); browser->setBounds (28, 75, 1224, 656); dropdown.toFront (false); timerCallback();
    }

    void Root::install (const juce::StringArray& files)
    {
        int presets = 0; juce::StringArray names; String last, bad;
        for (auto& f : files)
        {
            const auto r = proc.install (juce::File (f));
            if (! r.ok) { bad = juce::File (f).getFileName(); continue; }
            if (r.pack.isNotEmpty()) { names.add (r.name); last = r.pack; } else ++presets;
        }
        if (! names.isEmpty()) packFilter = last; else if (presets > 0) packFilter = {};
        showBrowser (true);
        say (bad.isNotEmpty() ? T ("Not a preset pack: {0}").replace ("{0}", bad) : ! names.isEmpty() ? T ("Added: {0}").replace ("{0}", names.joinIntoString (", ")) : T ("{0} presets added").replace ("{0}", String (presets)));
    }

    void Root::menu (juce::Component& a, Groups g, int cur, std::function<void (int)> p, std::function<bool (int)> en)
    {
        dropdown.setBounds (getLocalBounds());
        dropdown.open (getLocalArea (&a, a.getLocalBounds()).toFloat(), std::move (g), cur, std::move (p), std::move (en));
    }

    void Root::timerCallback()
    {
        std::function<void (juce::Component&)> walk = [&] (juce::Component& c) { for (auto* k : c.getChildren()) { if (! k->isVisible()) continue; if (auto* l = dynamic_cast<Live*> (k)) l->poll(); walk (*k); } };
        walk (*this);
    }
    void Root::languageChanged()                             { showPage (pageIndex); if (browser != nullptr) showBrowser (true); back.repaint(); }

    //==============================================================================
    Knob* Root::knobAt (juce::Point<float> p)
    {
        for (auto* c = getComponentAt (p); c != nullptr && c != this; c = c->getParentComponent())
            if (auto* k = dynamic_cast<Knob*> (c)) return defs()[(size_t) k->param].mod ? k : nullptr;
        return nullptr;
    }
    void Root::cableStart (int src, juce::Point<float> p)    { cable = { true, src, p, p }; repaint(); }
    void Root::cableMove (juce::Point<float> p)
    {
        cable.to = p; auto* k = knobAt (p);
        if (k != hot.getComponent()) { if (hot != nullptr) { hot->target = false; hot->repaint(); } hot = k; if (k != nullptr) { k->target = true; k->repaint(); } }
        repaint();
    }
    void Root::cableEnd (juce::Point<float> p)
    {
        cable.on = false; if (hot != nullptr) { hot->target = false; hot->repaint(); } hot = nullptr;
        if (auto* k = knobAt (p); k != nullptr && ! (cable.src >= Src::macro && cable.src < Src::oscA && k->param == macP (cable.src - Src::macro))) { proc.checkpoint(); proc.addMod (cable.src, k->param); }
        repaint();
    }

    void Root::paint (Graphics&) {}
    void Root::paintOverChildren (Graphics& g)
    {
        if (! cable.on) return;
        const Colour c (sourceColour (cable.src)); juce::Path p; p.startNewSubPath (cable.from); p.quadraticTo ({ (cable.from.x + cable.to.x) * .5f, juce::jmax (cable.from.y, cable.to.y) + 60 }, cable.to);
        const auto st = [] (float w) { return juce::PathStrokeType (w, juce::PathStrokeType::curved, juce::PathStrokeType::rounded); };
        g.setColour (juce::Colours::black.withAlpha (.45f)); g.strokePath (p, st (6)); g.setColour (c); g.strokePath (p, st (3.5f));
        g.setColour (Colour (0xff0b0c0e)); g.fillEllipse (Rect (14, 14).withCentre (cable.to)); g.setColour (c); g.drawEllipse (Rect (13, 13).withCentre (cable.to), 3);
        const auto f = font (12); const auto t = sourceName (cable.src) + (hot != nullptr ? juce::String::fromUTF8 (" → ") + T (hot->label) : String()); const Rect r (cable.to.x + 12, cable.to.y - 24, look::width (f, t) + 12, 18);
        g.setColour (Colour (0xe0141518)); g.fillRoundedRectangle (r, 3); text (g, t, r, f, Colour (0xfff2f3f5), C::centred);
    }
    void Root::resized()                                     { back.setBounds (getLocalBounds()); dropdown.setBounds (getLocalBounds()); }

    bool Root::keyPressed (const juce::KeyPress& k)
    {
        const bool cmd = k.getModifiers().isCommandDown();
        if (cmd && k.getKeyCode() == 'Z') { if (k.getModifiers().isShiftDown()) proc.redo(); else proc.undo(); rebuildPage(); return true; }
        if (cmd && k.getKeyCode() == 'Y') { proc.redo(); rebuildPage(); return true; }
        if (cmd && k.getKeyCode() == 'S') { showBrowser (true); return true; }
        if (k == juce::KeyPress::escapeKey && browser != nullptr) { showBrowser (false); return true; }
        return false;
    }

    //==============================================================================
    struct Editor::Lnf : juce::LookAndFeel_V4
    {
        juce::Rectangle<int> getTooltipBounds (const String& t, juce::Point<int> p, juce::Rectangle<int> area) override
        { const int w = (int) look::width (font (13, semi), t) + 20; return juce::Rectangle<int> (p.x + 12, p.y + 16, w, 24).constrainedWithin (area); }
        void drawTooltip (Graphics& g, const String& t, int w, int h) override
        { const Rect r (0, 0, (float) w, (float) h); g.fillAll (Colour (0xff1b1d21)); g.setColour (Colour (0xff4a4f57)); g.drawRect (r, 1); text (g, t, r, font (13, semi), Colour (0xffe6e8eb), C::centred); }
        void drawScrollbar (Graphics& g, juce::ScrollBar&, int x, int y, int w, int h, bool, int start, int size, bool over, bool) override
        { g.setColour (juce::Colours::black.withAlpha (.25f)); g.fillRoundedRectangle (Rect ((float) x, (float) y, (float) w, (float) h), 4); g.setColour (over ? Colour (0xff3a3f46) : Colour (0xff5a6068)); g.fillRoundedRectangle (Rect ((float) x + 1, (float) (y + start), (float) w - 2, (float) size), 3); }
    };

    struct Tips : juce::TooltipWindow
    {
        explicit Tips (Processor& p) : TooltipWindow (nullptr, 600), proc (p) {}
        juce::String getTipFor (juce::Component& c) override  { return proc.tooltips ? TooltipWindow::getTipFor (c) : juce::String(); }
        Processor& proc;
    };

    Editor::Editor (Processor& p) : AudioProcessorEditor (p), lnf (std::make_unique<Lnf>()), proc (p), root (p)
    {
        setLookAndFeel (lnf.get()); setOpaque (true); addAndMakeVisible (root);
        tips = std::make_unique<Tips> (p); tips->setLookAndFeel (lnf.get());
        setResizable (true, true);
        getConstrainer()->setFixedAspectRatio ((double) Root::width / Root::height); getConstrainer()->setSizeLimits (800, 500, 2560, 1600);
        setSize (juce::jlimit (800, 2560, proc.uiWidth), juce::jlimit (500, 1600, juce::roundToInt (proc.uiWidth * (double) Root::height / Root::width)));
    }
    Editor::~Editor()                                        { tips->setLookAndFeel (nullptr); tips.reset(); setLookAndFeel (nullptr); }
    bool Editor::isInterestedInFileDrag (const juce::StringArray& files)
    {
        for (auto& f : files) if (juce::File::createFileWithoutCheckingPath (f).hasFileExtension ("fhpack;zip;pbpreset")) return true;
        return false;
    }
    void Editor::filesDropped (const juce::StringArray& files, int, int) { root.install (files); }
    void Editor::resized()
    {
        root.setTransform (juce::AffineTransform::scale ((float) getWidth() / (float) Root::width));
        proc.uiWidth = getWidth();
    }
}
