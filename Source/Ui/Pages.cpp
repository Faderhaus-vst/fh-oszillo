#include "Editor.h"
#include "../Packs.h"
#include <juce_dsp/juce_dsp.h>

namespace oz
{
    using namespace look;
    using juce::Graphics;
    using juce::MouseEvent;
    using juce::Path;
    using C = juce::Justification;

    Knob& Page::knob (int param, const String& label, float size, Colour ring, float cx, float top, Face f)
    {
        auto& k = own (new Knob (root, param, label, size, ring, f));
        k.centreOn (cx, top);
        return k;
    }

    namespace
    {
        String U (const char* s)                             { return String::fromUTF8 (s); }
        const String dot = U (" · ");
        const Colour faint = trace.withAlpha (.07f);

        //==============================================================================
        /** Kleiner Text-Knopf auf einem Bildschirm oder in einer Titelzeile. */
        struct TextBtn : Live
        {
            TextBtn (Root& r, std::function<String()> t, std::function<void()> c) : Live (r), text (std::move (t)), click (std::move (c)) {}
            void poll() override                             { const auto t = text(); if (t != shown) { shown = t; repaint(); } }
            void paint (Graphics& g) override
            {
                auto r = getLocalBounds().toFloat(); const bool en = isEnabled();
                const auto t = shown.isEmpty() ? text() : shown;
                const auto f = screen ? mono (px) : font (px, bold, .12f);
                if (right) r = r.withTrimmedLeft (juce::jmax (0.0f, r.getWidth() - look::width (f, t) - 2 * pad));
                if (screen) { g.setColour (trace.withAlpha (hover && en ? .16f : .07f)); g.fillRoundedRectangle (r.withWidth (juce::jmin (r.getWidth(), look::width (f, t) + 2 * pad + (chevron ? 11.0f : 0.0f))), 3); } const Colour c = colour.withMultipliedAlpha (en ? (hover ? 1.0f : .85f) : .4f);
                const float tw = look::width (f, t);
                look::text (g, t, r.withTrimmedLeft (pad), f, c);
                if (chevron) arrow (g, { pad + tw + 9, r.getCentreY() }, 6, 0, c.withMultipliedAlpha (.8f));
            }
            void mouseDown (const MouseEvent&) override      { if (isEnabled() && click) click(); }
            std::function<String()> text; std::function<void()> click; String shown; Colour colour = trace; bool screen = true, chevron = true, right = false; float px = 11, pad = 5;
        };

        /** "ON" mit LED rechts oben in einer Platte. */
        struct Power : Live
        {
            Power (Root& r, int p) : Live (r), param (p) {}
            void poll() override                             { const int v = proc.value (param) > .5f; if (v != shown) { shown = v; repaint(); } }
            void paint (Graphics& g) override
            {
                const bool v = proc.value (param) > .5f; const auto r = getLocalBounds().toFloat();
                engraved (g, v ? T ("On") : T ("Off"), r.withTrimmedRight (17), 9, soft, C::centredRight, .12f);
                if (v) led (g, { r.getRight() - 8, r.getCentreY() }, 9, ledOn, true);
                else { g.setColour (ledDead); g.fillEllipse (Rect (9, 9).withCentre ({ r.getRight() - 8, r.getCentreY() })); }
            }
            void mouseDown (const MouseEvent&) override      { proc.checkpoint(); proc.set (param, proc.value (param) > .5f ? 0.0f : 1.0f); poll(); }
            int param, shown = -1;
        };

        /** Bildschirm mit Raster; Unterklassen zeichnen hinein. */
        struct Screen : Live
        {
            using Live::Live;
            int vlines = 4;
            void paint (Graphics& g) override
            {
                const auto r = getLocalBounds().toFloat().reduced (4);
                look::screen (g, r);
                {
                    juce::Graphics::ScopedSaveState s (g);
                    g.reduceClipRegion (r.reduced (1).toNearestInt());
                    g.setColour (faint);
                    for (int i = 1; i <= vlines; ++i) g.fillRect (r.getX() + r.getWidth() * (float) i / (float) (vlines + 1), r.getY(), 1.0f, r.getHeight());
                    draw (g, r);
                }
                glass (g, r);
            }
            Rect area() const                                { return getLocalBounds().toFloat().reduced (4); }
            virtual void draw (Graphics&, Rect) = 0;
            static void hline (Graphics& g, Rect r, float f) { g.setColour (faint); g.fillRect (r.getX(), r.getY() + r.getHeight() * f, r.getWidth(), 1.0f); }
        };

        Path waveform (const float* w, int n, Rect r, float amp)
        {
            Path p;
            for (int i = 0; i < n; ++i)
            {
                const float x = r.getX() + r.getWidth() * (float) i / (float) (n - 1), y = r.getCentreY() - juce::jlimit (-1.4f, 1.4f, w[i]) * amp * r.getHeight();
                if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
            }
            return p;
        }

        //==============================================================================
        struct OscScreen : Screen
        {
            OscScreen (Root& r, int i) : Screen (r), o (i) {}
            float position() const
            {
                const bool live = proc.ui().voices.load() > 0 && proc.value (oscP (o, O::on)) > .5f;
                return live ? proc.ui().pos[(size_t) o].load() : proc.value (oscP (o, O::pos));
            }
            void poll() override
            {
                const float p = position(); const int t = (int) proc.value (oscP (o, O::tbl)), v = (int) proc.value (gloP (G::view)); const bool on = proc.value (oscP (o, O::on)) > .5f;
                if (std::abs (p - pos) < .0015f && t == table && on == lit && v == view) return;
                pos = p; table = t; lit = on; view = v; repaint();
            }
            void draw (Graphics& g, Rect r) override
            {
                hline (g, r, .5f);
                const float dimmed = proc.value (oscP (o, O::on)) > .5f ? 1.0f : .35f; const float p = position();
                float w[181];
                if (proc.value (gloP (G::view)) < .5f)        // 3D: Tabelle als Gebirge, aktuelle Stelle hell
                {
                    const Rect a = r.reduced (14, 0).withTrimmedRight (46);
                    for (int i = 15; i >= 0; --i)
                    {
                        const float t = (float) i / 15.0f; proc.drawWave (o, t, w, 91, false);
                        g.setColour (trace.withAlpha ((.12f + .22f * (1 - std::abs (t - p))) * dimmed));
                        g.strokePath (waveform (w, 91, a.translated (t * 46, 22 - t * 46), .16f), juce::PathStrokeType (1));
                    }
                    proc.drawWave (o, p, w, 91, false);
                    look::glow (g, waveform (w, 91, a.translated (p * 46, 22 - p * 46), .16f), digit.withMultipliedAlpha (dimmed), 1.8f);
                }
                else
                {
                    g.setColour (trace.withAlpha (.28f * dimmed));
                    for (float t : { .05f, .95f }) { proc.drawWave (o, t, w, 181, false); g.strokePath (waveform (w, 181, r, .3f), juce::PathStrokeType (1)); }
                    proc.drawWave (o, p, w, 181, false);
                    look::glow (g, waveform (w, 181, r, .3f), trace.withMultipliedAlpha (dimmed), 1.8f);
                }
                look::text (g, "POS " + String (juce::roundToInt (p * 255)).paddedLeft ('0', 3), r.withTrimmedRight (8).withTop (r.getBottom() - 18), mono (11), trace.withMultipliedAlpha (dimmed), C::centredRight);
            }
            int o, table = -1, view = -1; float pos = -1; bool lit = false;
        };

        //==============================================================================
        /** Frequenzgang in dB aus der Impulsantwort des echten Filters; n Punkte von 20 Hz bis 20 kHz. */
        std::vector<float> filterCurve (int type, float cut, float res, float var, float mix, int n)
        {
            constexpr int size = 8192; constexpr double rate = 96000;
            static juce::dsp::FFT fft (13);
            VoiceFilter f; f.prepare (rate);
            std::vector<float> l ((size_t) (2 * size)), r ((size_t) size);
            l[0] = r[0] = .01f;
            for (int i = 0; i < size; i += 64) f.process ({ type, conv::hz (cut), res, 0, 0, var, mix }, l.data() + i, r.data() + i, 64);
            fft.performFrequencyOnlyForwardTransform (l.data(), true);
            std::vector<float> out ((size_t) n);
            for (int i = 0; i < n; ++i)
            {
                const float b = conv::hz ((float) i / (float) (n - 1)) / (float) rate * size; const int k = (int) b; const float t = b - (float) k;
                out[(size_t) i] = juce::Decibels::gainToDecibels ((l[(size_t) k] + t * (l[(size_t) k + 1] - l[(size_t) k])) * 100.0f, -80.0f);
            }
            return out;
        }
        Path curvePath (const std::vector<float>& db, Rect r, float range = 36.0f)
        {
            Path p; const int n = (int) db.size();
            for (int i = 0; i < n; ++i)
            {
                const float x = r.getX() + r.getWidth() * (float) i / (float) (n - 1), y = r.getY() + r.getHeight() * .4f - db[(size_t) i] / range * r.getHeight() * .55f;
                const float c = juce::jlimit (r.getY() - 4, r.getBottom() + 4, y); if (i == 0) p.startNewSubPath (x, c); else p.lineTo (x, c);
            }
            return p;
        }

        struct FilterScreen : Screen
        {
            FilterScreen (Root& r, int i) : Screen (r), f (i) {}
            void poll() override
            {
                const bool live = proc.ui().voices.load() > 0 && proc.value (filP (f, F::on)) > .5f;
                std::array<float, 6> now { proc.value (filP (f, F::type)), live ? proc.ui().cut[(size_t) f].load() : proc.value (filP (f, F::cut)), proc.value (filP (f, F::res)), proc.value (filP (f, F::var)), proc.value (filP (f, F::mix)), proc.value (filP (f, F::on)) };
                if (now == key) return;
                key = now; curve = filterCurve ((int) now[0], now[1], now[2], now[3], now[4], 160); repaint();
            }
            void draw (Graphics& g, Rect r) override
            {
                hline (g, r, .4f);
                if (curve.empty()) poll();
                const float a = key[5] > .5f ? 1.0f : .35f; const Colour c = Colour (0xffffc58a).withMultipliedAlpha (a);
                look::glow (g, curvePath (curve, r), c, 1.8f);
                look::text (g, conv::text (Fmt::hz, key[1]), r.withTrimmedRight (8).withTop (r.getBottom() - 18), mono (11), c, C::centredRight);
            }
            int f; std::array<float, 6> key { -1 }; std::vector<float> curve;
        };

        struct SourceScreen : Screen                          // Sub (0) und Noise (1)
        {
            SourceScreen (Root& r, bool n) : Screen (r), noise (n) {}
            int kind() const                                 { return (int) proc.value (noise ? noiP (N::type) : subP (S::shape)); }
            bool on() const                                  { return proc.value (noise ? noiP (N::on) : subP (S::on)) > .5f; }
            void poll() override                             { const int k = kind() * 2 + on(); if (k != shown) { shown = k; repaint(); } }
            void draw (Graphics& g, Rect r) override
            {
                hline (g, r, .5f); float w[240]; const auto c = proc.compiled(); if (c == nullptr || c->noise == nullptr) return;
                for (int i = 0; i < 240; ++i) w[i] = noise ? (*c->noise)[(size_t) (i * 97) % c->noise->size()] * 1.1f : c->sub->get (3, kind())[juce::jmin (2047, i * 2048 / 239)] * .95f;
                look::glow (g, waveform (w, 240, r, .32f), trace.withMultipliedAlpha (on() ? 1.0f : .35f), noise ? 1.2f : 1.8f);
            }
            bool noise; int shown = -1;
        };

        //==============================================================================
        /** Gemeinsam für Hüllkurve und LFO: Punkte und Biegungen. */
        struct CurveScreen : Screen
        {
            using Screen::Screen;
            struct Handle { juce::Point<float> p; bool bend; int index; };
            static juce::Point<float> control (juce::Point<float> a, juce::Point<float> b, float c)
            {
                const auto m = (a + b) * .5f; const juce::Point<float> k = c >= 0 ? juce::Point<float> (a.x, b.y) : juce::Point<float> (b.x, a.y);
                return m + (k - m) * std::abs (c);
            }
            static juce::Point<float> middle (juce::Point<float> a, juce::Point<float> b, float c)   { return a * .25f + control (a, b, c) * .5f + b * .25f; }
            static void drawHandle (Graphics& g, juce::Point<float> p, bool bend, bool sel, Colour c)
            {
                if (bend)
                {
                    Path d; d.addRectangle (Rect (7.5f, 7.5f).withCentre (p)); const auto t = juce::AffineTransform::rotation (juce::MathConstants<float>::pi / 4, p.x, p.y);
                    g.setColour (Colour (0xff07090c)); g.fillPath (d, t); g.setColour (c); g.strokePath (d, juce::PathStrokeType (1.4f), t); return;
                }
                const float s = sel ? 13.0f : 11.0f;
                g.setColour (c.withAlpha (.3f)); g.fillEllipse (Rect (s + 7, s + 7).withCentre (p));
                g.setColour (sel ? juce::Colours::white : c); g.fillEllipse (Rect (s, s).withCentre (p)); g.setColour (sel ? c : juce::Colours::white); g.drawEllipse (Rect (s, s).withCentre (p).reduced (.7f), 1.5f);
            }
            int hit (juce::Point<float> p) const
            {
                int best = -1; float d = 11;
                for (size_t i = 0; i < handles.size(); ++i) { const float q = handles[i].p.getDistanceFrom (p) + (handles[i].bend ? 2.0f : 0.0f); if (q < d) { d = q; best = (int) i; } }
                return best;
            }
            void mouseMove (const MouseEvent& e) override    { setMouseCursor (hit (e.position) >= 0 ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor); }
            void info (Graphics& g, Rect r, const String& a, const String& b)
            {
                look::text (g, a, r.withTrimmedLeft (8).withHeight (20), mono (10.5f), trace.withAlpha (.5f)); look::text (g, b, r.withTrimmedRight (8).withHeight (20), mono (10.5f), trace.withAlpha (.8f), C::centredRight);
            }
            std::vector<Handle> handles; int grab = -1, selected = -1; float startC = 0, startY = 0;
        };

        struct EnvScreen : CurveScreen
        {
            EnvScreen (Root& r) : CurveScreen (r)            { vlines = 9; selected = 1; }
            int e() const                                    { return root.envSel; }
            float v (int f) const                            { return proc.value (envP (e(), f)); }
            void poll() override
            {
                std::array<float, 11> now { (float) e(), v (E::a), v (E::h), v (E::d), v (E::s), v (E::r), v (E::ca), v (E::cd), v (E::cr), proc.ui().envPos[(size_t) e()].load(), v (E::sync) };
                if (now != key) { key = now; repaint(); }
            }
            void draw (Graphics& g, Rect r) override
            {
                for (float f : { .25f, .5f, .75f }) hline (g, r, f);
                const auto X = [&] (float t) { return r.getX() + r.getWidth() * (.02f + t * .96f); }; const auto Y = [&] (float t) { return r.getY() + r.getHeight() * (.1f + (1 - t) * .84f); };
                const float t1 = v (E::a) * .28f, t2 = t1 + v (E::h) * .12f, t3 = t2 + v (E::d) * .3f, t5 = .78f + v (E::r) * .22f, s = v (E::s);
                const juce::Point<float> P[] { { X (0), Y (0) }, { X (t1), Y (1) }, { X (t2), Y (1) }, { X (t3), Y (s) }, { X (.78f), Y (s) }, { X (t5), Y (0) } };
                const float c[] { v (E::ca) * 2 - 1, 0, v (E::cd) * 2 - 1, 0, v (E::cr) * 2 - 1 };
                Path p; p.startNewSubPath (P[0]); for (int i = 0; i < 5; ++i) p.quadraticTo (control (P[i], P[i + 1], c[i]), P[i + 1]);
                Path a (p); a.closeSubPath(); g.setColour (env.withAlpha (.16f)); g.fillPath (a); g.setColour (env); g.strokePath (p, juce::PathStrokeType (2));
                const float pos = proc.ui().envPos[(size_t) e()].load();
                if (pos >= 0)
                {
                    const int st = juce::jmin (4, (int) pos); const float x = P[st].x + (P[st + 1].x - P[st].x) * (st == 3 ? .0f : pos - (float) st);
                    g.setColour (trace.withAlpha (.5f)); g.fillRect (x, r.getY(), 1.2f, r.getHeight());
                }
                handles.clear();
                for (int i = 0; i < 6; ++i) handles.push_back ({ P[i], false, i });
                handles.push_back ({ middle (P[0], P[1], c[0]), true, E::ca }); handles.push_back ({ middle (P[2], P[3], c[2]), true, E::cd }); handles.push_back ({ middle (P[4], P[5], c[4]), true, E::cr });
                for (auto& h : handles) drawHandle (g, h.p, h.bend, ! h.bend && h.index == selected, env);
                const bool sync = v (E::sync) > .5f;
                info (g, r, T ("DRAG POINTS") + dot + T ("DIAMOND BENDS THE CURVE"), (sync ? T ("TEMPO SYNC") : "A " + conv::text (Fmt::ms, v (E::a))) + dot + "S " + String (juce::roundToInt (s * 100)) + "%");
            }
            void mouseDown (const MouseEvent& ev) override
            {
                grab = hit (ev.position); if (grab < 0) return;
                proc.checkpoint(); const auto& h = handles[(size_t) grab]; startY = ev.position.y;
                if (h.bend) startC = v (h.index); else selected = h.index;
                repaint();
            }
            void mouseDrag (const MouseEvent& ev) override
            {
                if (grab < 0) return;
                const auto r = area(); const auto h = handles[(size_t) grab]; const auto lim = [] (float x) { return juce::jlimit (0.0f, 1.0f, x); };
                const float x = ((ev.position.x - r.getX()) / r.getWidth() - .02f) / .96f, y = lim (1 - ((ev.position.y - r.getY()) / r.getHeight() - .1f) / .84f);
                const auto put = [&] (int f, float a) { proc.set (envP (e(), f), lim (a)); };
                if (h.bend) put (h.index, startC + (startY - ev.position.y) / 140.0f);
                else if (h.index == 1) put (E::a, x / .28f);
                else if (h.index == 2) put (E::h, (x - v (E::a) * .28f) / .12f);
                else if (h.index == 3) { put (E::d, (x - v (E::a) * .28f - v (E::h) * .12f) / .3f); put (E::s, y); }
                else if (h.index == 4) put (E::s, y);
                else if (h.index == 5) put (E::r, (x - .78f) / .22f);
                poll();
            }
            std::array<float, 11> key {};
        };

        struct LfoScreen : CurveScreen
        {
            LfoScreen (Root& r) : CurveScreen (r)            { trail.resize (150, .5f); }
            int l() const                                    { return root.lfoSel; }
            float v (int f) const                            { return proc.value (lfoP (l(), f)); }
            const LfoShape& shape() const                    { return proc.extras().lfo[(size_t) l()]; }
            bool drawn() const                               { return v (L::mode) < 1.5f; }
            void poll() override
            {
                if (! drawn()) { trail.erase (trail.begin()); trail.push_back (proc.ui().lfoValue[(size_t) l()].load()); repaint(); return; }
                std::array<float, 6> now { (float) l(), (float) proc.version(), v (L::grid), v (L::snap), proc.ui().lfoPhase[(size_t) l()].load(), v (L::mode) };
                if (now != key) { key = now; repaint(); }
            }
            void draw (Graphics& g, Rect r) override
            {
                const int grid = (int) v (L::grid); vlines = grid - 1;
                for (float f : { .25f, .5f, .75f }) hline (g, r, f);
                const auto P = [&] (float x, float y) { return juce::Point<float> (r.getX() + r.getWidth() * x, r.getY() + r.getHeight() * (.1f + (1 - y) * .82f)); };
                handles.clear();
                if (! drawn())                                // Chaos, Sample & hold: laufende Spur
                {
                    Path p; for (size_t i = 0; i < trail.size(); ++i) { const auto q = P ((float) i / (float) (trail.size() - 1), trail[i]); if (i == 0) p.startNewSubPath (q); else p.lineTo (q); }
                    look::glow (g, p, lfo, 1.8f);
                    info (g, r, T ("LIVE OUTPUT"), upper (T (defs()[(size_t) lfoP (l(), L::mode)].choices[(int) v (L::mode)]))); return;
                }
                const auto& s = shape();
                Path p; p.startNewSubPath (P (s[0].x, s[0].y));
                for (size_t i = 0; i + 1 < s.size(); ++i) { const auto a = P (s[i].x, s[i].y), b = P (s[i + 1].x, s[i + 1].y); p.quadraticTo (control (a, b, s[i].c), b); }
                Path a (p); a.lineTo (r.getRight(), r.getBottom()); a.lineTo (r.getX(), r.getBottom()); a.closeSubPath();
                g.setColour (lfo.withAlpha (.17f)); g.fillPath (a); g.setColour (lfo); g.strokePath (p, juce::PathStrokeType (2));
                if (proc.ui().voices.load() > 0) { g.setColour (trace.withAlpha (.5f)); g.fillRect (r.getX() + r.getWidth() * proc.ui().lfoPhase[(size_t) l()].load(), r.getY(), 1.2f, r.getHeight()); }
                for (size_t i = 0; i < s.size(); ++i) handles.push_back ({ P (s[i].x, s[i].y), false, (int) i });
                for (size_t i = 0; i + 1 < s.size(); ++i) if (s[i + 1].x - s[i].x > .035f) handles.push_back ({ middle (P (s[i].x, s[i].y), P (s[i + 1].x, s[i + 1].y), s[i].c), true, (int) i });
                for (auto& h : handles) drawHandle (g, h.p, h.bend, ! h.bend && h.index == selected, lfo);
                info (g, r, T ("DOUBLE-CLICK ADDS OR REMOVES A POINT"), "GRID " + String (grid) + dot + "SNAP " + (v (L::snap) > .5f ? "ON" : "OFF") + dot + String ((int) s.size()) + " PTS");
            }
            void change (std::function<void (LfoShape&)> fn) { proc.edit ([&] (Extras& x) { fn (x.lfo[(size_t) l()]); x.lfoName[(size_t) l()] = "Custom"; }); }
            juce::Point<float> toUnit (juce::Point<float> p) const { const auto r = area(); return { juce::jlimit (0.0f, 1.0f, (p.x - r.getX()) / r.getWidth()), juce::jlimit (0.0f, 1.0f, 1 - ((p.y - r.getY()) / r.getHeight() - .1f) / .82f) }; }
            void mouseDown (const MouseEvent& ev) override
            {
                grab = hit (ev.position); if (grab < 0) return;
                proc.checkpoint(); const auto& h = handles[(size_t) grab]; startY = ev.position.y;
                if (h.bend) startC = shape()[(size_t) h.index].c; else selected = h.index;
                repaint();
            }
            void mouseDrag (const MouseEvent& ev) override
            {
                if (grab < 0 || grab >= (int) handles.size()) return;
                const auto h = handles[(size_t) grab]; const int last = (int) shape().size() - 1; const float grid = v (L::grid); const bool snap = v (L::snap) > .5f && ! ev.mods.isAltDown();
                auto u = toUnit (ev.position);
                change ([&] (LfoShape& s)
                {
                    if (h.index > last) return;
                    auto& q = s[(size_t) h.index];
                    if (h.bend) { q.c = juce::jlimit (-1.0f, 1.0f, startC + (startY - ev.position.y) / 70.0f); return; }
                    if (snap) { u.x = std::round (u.x * grid) / grid; if (std::abs (u.y - .5f) < .02f) u.y = .5f; }
                    q.x = h.index == 0 ? 0.0f : h.index == last ? 1.0f : juce::jlimit (s[(size_t) h.index - 1].x + .0005f, s[(size_t) h.index + 1].x - .0005f, u.x);
                    q.y = u.y;
                });
                poll();
            }
            void mouseUp (const MouseEvent&) override        { grab = -1; }
            void mouseDoubleClick (const MouseEvent& ev) override
            {
                if (! drawn()) return;
                const int k = hit (ev.position); grab = -1; proc.checkpoint();
                if (k >= 0)
                {
                    const auto h = handles[(size_t) k]; const int last = (int) shape().size() - 1;
                    if (h.bend) change ([&] (LfoShape& s) { s[(size_t) h.index].c = 0; });
                    else if (h.index > 0 && h.index < last) change ([&] (LfoShape& s) { s.erase (s.begin() + h.index); });
                }
                else if ((int) shape().size() < maxLfoPoints)
                {
                    const auto u = toUnit (ev.position);
                    change ([&] (LfoShape& s) { size_t i = 1; while (i + 1 < s.size() && s[i].x < u.x) ++i; s.insert (s.begin() + (int) i, { juce::jlimit (.001f, .999f, u.x), u.y, 0 }); selected = (int) i; });
                }
                poll();
            }
            std::array<float, 6> key {}; std::vector<float> trail;
        };

        //==============================================================================
        String shortName (int f, const char* extra = "")     { return defs()[(size_t) f].label + extra; }

        String srcName (Processor& p, int s)                 { return s >= Src::macro && s < Src::oscA ? p.extras().macroName[(size_t) (s - Src::macro)] : sourceName (s); }

        /** Kurze Beschriftung eines Modulationsziels, mit dem Namen des Effekts, der gerade auf dem Platz liegt. */
        String destName (Processor& p, int d)
        {
            if (d < 0) return U ("—");
            if (d >= fxBase && d < busBase)
            {
                const int i = (d - fxBase) / X::count, k = (d - fxBase) % X::count - X::p1, c = i / fxPerChain, s = i % fxPerChain; const auto& def = fxDef ((int) p.value (fxP (c, s, X::type)));
                static const char* chain[] { "Main", "Bus 1", "Bus 2" };
                return String (chain[c]) + " " + String (s + 1) + dot + def.name + " " + def.knobs[juce::jlimit (0, 3, k)];
            }
            if (d >= macBase && d < fxBase) return p.extras().macroName[(size_t) (d - macBase)];
            const auto& q = defs()[(size_t) d];
            return q.group == "Global" ? q.label : q.group + dot + q.label;
        }
        /** Ziele nach Gruppen; index[n] = Parameter des n-ten Eintrags. */
        Groups destGroups (Processor& p, std::vector<int>& index)
        {
            Groups g; index.clear();
            const auto add = [&] (const String& name, int from, int to)
            {
                Group q { name, {} };
                for (int i = from; i < to; ++i) if (defs()[(size_t) i].mod) { q.items.add (destName (p, i)); index.push_back (i); }
                if (! q.items.isEmpty()) g.push_back (q);
            };
            for (int o = 0; o < numOsc; ++o) add ("Osc " + String::charToString ((juce::juce_wchar) ('A' + o)), oscP (o, 0), oscP (o + 1, 0));
            add ("Sub", subBase, noiBase); add ("Noise", noiBase, filBase); add ("Filter 1", filP (0, 0), filP (1, 0)); add ("Filter 2", filP (1, 0), envBase);
            add (T ("Envelopes"), envBase, lfoBase); add ("LFO 1-5", lfoP (0, 0), lfoP (5, 0)); add ("LFO 6-10", lfoP (5, 0), macBase); add (T ("Macros"), macBase, fxBase);
            static const char* chain[] { "FX Main", "FX Bus 1", "FX Bus 2" };
            for (int c = 0; c < numChain; ++c)
            {
                Group q { chain[c], {} };
                for (int s = 0; s < p.chainLength (c); ++s) for (int k = 0; k < 4; ++k) if (p.value (fxP (c, s, X::type)) > .5f) { q.items.add (destName (p, fxP (c, s, X::p1 + k))); index.push_back (fxP (c, s, X::p1 + k)); }
                if (! q.items.isEmpty()) g.push_back (q);
            }
            add ("Mix", busBase, gloBase); add ("Global", gloBase, numParams);
            return g;
        }

        String routeText (Processor& p, int f)               // welche Quellen in Filter f laufen
        {
            StringArray a; const int r[] { oscP (0, O::route), oscP (1, O::route), oscP (2, O::route), subP (S::route), noiP (N::route) }, on[] { oscP (0, O::on), oscP (1, O::on), oscP (2, O::on), subP (S::on), noiP (N::on) }; static const char* n[] { "A", "B", "C", "S", "N" };
            for (int i = 0; i < 5; ++i) { const int v = (int) p.value (r[i]); if (p.value (on[i]) > .5f && (v == f || v == 2)) a.add (n[i]); }
            return a.isEmpty() ? U ("—") : a.joinIntoString (" ");
        }

        //==============================================================================
        struct OscPage : Page
        {
            explicit OscPage (Root& r) : Page (r)
            {
                back.draw = [this] (Graphics& g)
                {
                    panel (g, { 0, 0, 1224, 336 }, Metal::silver);
                    const juce::Point<int> off[] { { 0, 0 }, { 173, 91 }, { 341, 207 } };
                    for (int o = 0; o < 3; ++o) plate (g, { 16.0f + 314.0f * (float) o, 10, 302, 316 }, {}, osc, off[o]);
                    static const char* names[] { "Filter 1", "Filter 2", "Sub", "Noise" }; juce::ignoreUnused (names);
                    plate (g, { 958, 10, 250, 316 }, {}, fil, { 59, 318 });
                    panel (g, { 0, 341, 1224, 315 }, Metal::steel);
                    plate (g, { 16, 351, 462, 295 }, {}, env, { 127, 44 }); plate (g, { 490, 351, 500, 295 }, {}, lfo, { 402, 260 });
                    plate (g, { 1002, 351, 206, 295 }, T ("Macros"), digit, {}, true);
                };
            }
            struct Head : Live                                // Titelzeile einer Platte mit wechselndem Text
            {
                Head (Root& r, std::function<String()> t, Colour c, std::function<void()> f = {}) : Live (r), text (std::move (t)), colour (c), click (std::move (f)) {}
                void poll() override                          { const auto t = text(); if (t != shown) { shown = t; repaint(); } }
                void paint (Graphics& g) override
                {
                    const auto t = shown.isEmpty() ? text() : shown; look::title (g, { 1, 2 }, t, colour, false);
                    if (click) arrow (g, { 1 + 11 + look::width (font (10.5f, bold, .12f), upper (t)) + 9, 9.5f }, 6, 0, hover ? ink : dim);
                }
                void mouseDown (const MouseEvent&) override   { if (click) click(); }
                std::function<String()> text; Colour colour; std::function<void()> click; String shown;
            };

            void layout() override
            {
                items.clear();
                for (int o = 0; o < 3; ++o) oscillator (o, 16.0f + 314.0f * (float) o);
                if (root.filterView < 2) filter (root.filterView, 958); else source (root.filterView == 3, 958);
                envelope(); lfos();
                for (int i = 0; i < numMacro; ++i)
                {
                    const float cx = 1002 + 10 + 46.5f * ((float) (i % 4) + .5f), top = i < 4 ? 394.0f : 520.0f;
                    auto& k = knob (macP (i), proc().extras().macroName[(size_t) i], 24, red, cx, top, Face::red); k.light = true; k.plainLabel = true;
                    auto& s = own (new Socket (root, [i] { return Src::macro + i; })); s.setBounds (Rect (16, 16).withCentre ({ cx + 21, top + 19 }).toNearestInt());
                    // Name ändern: Doppelklick auf die Beschriftung
                    k.setTooltip (T ("Double-click resets, right-click for more"));
                }
            }
            Processor& proc()                                 { return root.proc; }

            void warpMenu (Key& k, int o, int n)
            {
                k.click = [this, &k, o, n] { root.menu (k, warpGroups (o), (int) proc().value (oscP (o, O::w1 + n)), [this, o, n] (int i)
                {
                    proc().checkpoint(); const int was = (int) proc().value (oscP (o, O::w1 + n)); proc().set (oscP (o, O::w1 + n), (float) i);
                    // Zweiseitige Warps haben ihre Ruhelage in der Mitte
                    const auto mid = [] (int w) { return w == (int) Warp::bendPM || w == (int) Warp::asymPM || w == (int) Warp::oddEven; };
                    if (mid (i) != mid (was)) proc().set (oscP (o, O::w1a + n), mid (i) ? .5f : 0.0f);
                }); };
            }

            void oscillator (int o, float x)
            {
                const auto letter = String::charToString ((juce::juce_wchar) ('A' + o));
                auto& h = own (new Head (root, [letter] { return "Osc " + letter + dot + T ("Wavetable"); }, osc)); at (h, x + 11, 14, 210, 20);
                h.click = [this, &h, o] { root.menu (h, { { {}, defs()[(size_t) oscP (o, O::type)].choices } }, 0, [] (int) {}, [] (int i) { return i == 0; }); };
                at (own (new Power (root, oscP (o, O::on))), x + 232, 13, 66, 20);
                at (own (new OscScreen (root, o)), x + 6, 32, 290, 118);
                auto& name = own (new TextBtn (root, [this, o] { return defs()[(size_t) oscP (o, O::tbl)].choices[(int) proc().value (oscP (o, O::tbl))].toUpperCase(); }, {}));
                name.click = [this, &name, o] { root.menu (name, tableGroups(), (int) proc().value (oscP (o, O::tbl)), [this, o] (int i) { proc().checkpoint(); proc().set (oscP (o, O::tbl), (float) i); }); };
                name.setTooltip (T ("Choose wavetable")); at (name, x + 14, 126, 150, 17);
                auto& ed = own (new TextBtn (root, [] { return "EDIT" + dot + upper (T ("Soon")); }, {})); ed.chevron = false; ed.px = 10; ed.setEnabled (false); ed.setTooltip (T ("Coming soon")); at (ed, x + 210, 39, 80, 15); ed.right = true;

                for (int n = 0; n < 2; ++n)
                {
                    auto& k = own (paramMenu (root, "Warp " + String (n + 1), oscP (o, O::w1 + n))); warpMenu (k, o, n);
                    at (k, x + 10 + 144.0f * (float) n, 154, 138, 26);
                }
                const std::pair<const char*, int> f[] { { "OCT", O::oct }, { "SEM", O::sem }, { "FIN", O::fin }, { "UNISON", O::uni } };
                for (int i = 0; i < 4; ++i) at (own (new Field (root, f[i].first, oscP (o, f[i].second))), x + 10 + 46.8f * (float) i, 193, 42, 36);
                knob (oscP (o, O::det), "Detune", 16, osc, x + 218, 184); knob (oscP (o, O::bld), "Blend", 16, osc, x + 266, 184);
                const std::pair<const char*, int> kn[] { { "Position", O::pos }, { "Warp 1", O::w1a }, { "Warp 2", O::w2a }, { "Pan", O::pan }, { "Level", O::lvl } };
                for (int i = 0; i < 5; ++i) knob (oscP (o, kn[i].second), kn[i].first, 22, osc, x + 10 + 56.4f * ((float) i + .5f), 252);
            }

            void view (Head& h)                               { h.click = [this, &h] { root.menu (h, { { {}, { "Filter 1", "Filter 2", "Sub", "Noise" } } }, root.filterView, [this] (int i) { root.filterView = i; root.rebuildPage(); }); }; }

            void filter (int f, float x)
            {
                auto& h = own (new Head (root, [f] { return "Filter " + String (f + 1); }, fil)); view (h); at (h, x + 11, 14, 170, 20); h.setTooltip (T ("Show Filter 1, Filter 2, Sub or Noise"));
                at (own (new Power (root, filP (f, F::on))), x + 180, 13, 66, 20);
                at (own (new FilterScreen (root, f)), x + 6, 32, 238, 118);
                auto& name = own (new TextBtn (root, [this] { return upper (T (defs()[(size_t) gloP (G::filRoute)].choices[(int) proc().value (gloP (G::filRoute))])); }, {}));
                name.click = [this, &name] { root.menu (name, { { {}, defs()[(size_t) gloP (G::filRoute)].choices } }, (int) proc().value (gloP (G::filRoute)), [this] (int i) { proc().checkpoint(); proc().set (gloP (G::filRoute), (float) i); }); };
                name.setTooltip (T ("Filter routing")); at (name, x + 14, 126, 110, 17);
                at (own (paramMenu (root, "Type", filP (f, F::type), [] { return filterGroups(); })), x + 10, 154, 136, 26);
                auto& in = own (new Key (root, Key::Style::menu, "In")); at (in, x + 150, 154, 90, 26);
                in.value = [this, f] { return routeText (proc(), f); };
                in.click = [this, &in, f] { root.menu (in, { { {}, { "Osc A", "Osc B", "Osc C", "Sub", "Noise" } } }, -1, [this, f] (int i)
                {
                    const int r[] { oscP (0, O::route), oscP (1, O::route), oscP (2, O::route), subP (S::route), noiP (N::route) };
                    const int v = (int) proc().value (r[i]); const bool a = v == 0 || v == 2, b = v == 1 || v == 2, na = f == 0 ? ! a : a, nb = f == 1 ? ! b : b;
                    proc().checkpoint(); proc().set (r[i], na && nb ? 2.0f : na ? 0.0f : nb ? 1.0f : 3.0f);
                }); };
                in.setTooltip (T ("Switches a source on or off for this filter"));

                at (own (new Field (root, "KEY", filP (f, F::key), 5, [] (float v) { return String ((int) v) + "%"; })), x + 10, 193, 34, 36);
                auto& sl = own (new Field (root, "SLOPE", [this, f] { const int t = (int) proc().value (filP (f, F::type)); return t < 8 ? String (6 * (t % 4 + 1)) : t == FT::band12 ? "12" : t == FT::band24 || t == FT::ladder ? "24" : U ("—"); }));
                sl.get = [this, f] { const int t = (int) proc().value (filP (f, F::type)); return t < 8 ? (float) (t % 4) : t == FT::band24 ? 1.0f : 0.0f; };
                sl.set = [this, f] (float v) { const int t = (int) proc().value (filP (f, F::type)); if (t < 8) proc().set (filP (f, F::type), (float) (t / 4 * 4) + std::round (v)); else if (t == FT::band12 || t == FT::band24) proc().set (filP (f, F::type), v > .5f ? (float) FT::band24 : (float) FT::band12); };
                sl.lo = 0; sl.hi = 3; sl.def = 3; at (sl, x + 48, 193, 34, 36);
                const auto unit = [this] (Field& q, int p, float def) { q.get = [this, p] { return proc().value (p); }; q.set = [this, p] (float v) { proc().set (p, v); }; q.step = .05f; q.def = def; q.param = p; };
                auto& va = own (new Field (root, "VAR", [this, f] { return String (juce::roundToInt (proc().value (filP (f, F::var)) * 100)); })); unit (va, filP (f, F::var), 0); at (va, x + 86, 193, 34, 36);
                auto& pa = own (new Field (root, "PAN", [this, f] { return conv::text (Fmt::pan, proc().value (filP (f, F::pan))); })); unit (pa, filP (f, F::pan), .5f); at (pa, x + 124, 193, 34, 36);
                knob (filP (f, F::drive), "Drive", 16, fil, x + 181, 184); knob (filP (f, F::fat), "Fat", 16, fil, x + 222, 184);
                const std::tuple<const char*, int, Face> kn[] { { "Cutoff", F::cut, Face::red }, { "Reso", F::res, Face::red }, { "Env", F::env, Face::black }, { "Mix", F::mix, Face::black }, { "Level", F::lvl, Face::black } };
                for (int i = 0; i < 5; ++i) knob (filP (f, std::get<1> (kn[i])), std::get<0> (kn[i]), 22, fil, x + 10 + 46 * ((float) i + .5f), 252, std::get<2> (kn[i]));
            }

            void source (bool noise, float x)
            {
                auto& h = own (new Head (root, [noise] { return String (noise ? "Noise" : "Sub"); }, osc)); view (h); at (h, x + 11, 14, 170, 20);
                at (own (new Power (root, noise ? noiP (N::on) : subP (S::on))), x + 180, 13, 66, 20);
                at (own (new SourceScreen (root, noise)), x + 6, 32, 238, 118);
                const int mini = 16;
                if (! noise)
                {
                    at (own (paramMenu (root, "Shape", subP (S::shape))), x + 10, 154, 113, 26); at (own (paramMenu (root, "Out", subP (S::route))), x + 127, 154, 113, 26);
                    const std::pair<const char*, int> f[] { { "OCT", S::oct }, { "SEM", S::sem }, { "FIN", S::fin }, { "PHASE", S::phase } };
                    for (int i = 0; i < 4; ++i) at (own (new Field (root, f[i].first, subP (f[i].second), i == 3 ? 15.0f : 1.0f)), x + 10 + 38.0f * (float) i, 193, 34, 36);
                    knob (subP (S::rnd), "Rand", (float) mini, osc, x + 181, 184); knob (subP (S::direct), "Direct", (float) mini, osc, x + 222, 184);
                    const std::pair<const char*, int> kn[] { { "Level", S::lvl }, { "Pan", S::pan }, { "Tone", S::tone }, { "Drive", S::drive }, { "F1 / F2", S::bal } };
                    for (int i = 0; i < 5; ++i) knob (subP (kn[i].second), kn[i].first, 22, osc, x + 10 + 46 * ((float) i + .5f), 252);
                    return;
                }
                at (own (paramMenu (root, "Type", noiP (N::type), [] { return noiseGroups(); })), x + 10, 154, 126, 26); at (own (paramMenu (root, "Play", noiP (N::play))), x + 140, 154, 100, 26);
                at (own (new Field (root, "PHASE", noiP (N::phase), 15)), x + 10, 193, 34, 36); at (own (new Field (root, "RAND", noiP (N::rnd), 5)), x + 48, 193, 34, 36); at (own (new Field (root, "START", noiP (N::start), 5)), x + 86, 193, 34, 36);
                at (own (new Field (root, "KEY", noiP (N::key), 1, [] (float v) { return upper (T (v > .5f ? "On" : "Off")); })), x + 124, 193, 34, 36);
                knob (noiP (N::drive), "Drive", (float) mini, osc, x + 181, 184); knob (noiP (N::direct), "Direct", (float) mini, osc, x + 222, 184);
                const std::pair<const char*, int> kn[] { { "Pitch", N::pit }, { "Level", N::lvl }, { "Pan", N::pan }, { "Tone", N::tone }, { "Width", N::wid } };
                for (int i = 0; i < 5; ++i) knob (noiP (kn[i].second), kn[i].first, 22, osc, x + 10 + 46 * ((float) i + .5f), 252);
            }

            Key& jack (const String& text, int index, bool isLfo, float x, float y, float w)
            {
                auto& k = own (new Key (root, Key::Style::plain, text)); k.just = C::centredLeft; k.px = 10.5f;
                k.on = [this, index, isLfo] { return (isLfo ? root.lfoSel : root.envSel) == index; };
                k.click = [this, index, isLfo] { (isLfo ? root.lfoSel : root.envSel) = index; root.rebuildPage(); };
                k.indent = 21;
                at (k, x, y, w, 23);
                auto& s = own (new Socket (root, [index, isLfo] { return (isLfo ? Src::lfo : Src::env) + index; })); s.setBounds ((int) x + 3, (int) y + 2, 18, 18);
                s.click = k.click;
                s.ring = [this, index, isLfo] { return (isLfo ? root.lfoSel : root.envSel) == index ? (isLfo ? lfo : env) : Colour (0xff9aa0a8); };
                return k;
            }

            void envelope()
            {
                const int e = root.envSel; const float x = 16, y = 351;
                at (own (new Head (root, [e] { return "Env " + String (e + 1) + (e == 0 ? dot + "Amp" : e == 1 ? dot + "Filter" : String()); }, env)), x + 11, y + 4, 180, 20);
                const std::pair<const char*, int> m[] { { "Legato", E::legato }, { "Inv. legato", E::inv }, { "Loop", E::loop }, { "Retrig", E::retrig } }; const float mw[] { 57, 80, 47, 56 };
                float mx = x + 462 - 8 - 47;
                auto& sy = own (paramToggle (root, "ms", envP (e, E::sync), env)); sy.px = 8.5f; sy.pressedLook = false; sy.ledAlways = true; sy.value = [this, e] { return proc().value (envP (e, E::sync)) > .5f ? String ("Sync") : String ("ms"); }; at (sy, mx, y + 3, 47, 21);
                for (int i = 3; i >= 0; --i) { mx -= mw[i] + 3; auto& k = own (paramToggle (root, m[i].first, envP (e, m[i].second), env)); k.px = 8.5f; at (k, mx, y + 3, mw[i], 21); }
                at (own (new EnvScreen (root)), x + 6, y + 22, 450, 205);
                for (int i = 0; i < 4; ++i) jack ("ENV " + String (i + 1), i, false, x + 10 + 56.0f * (float) i, y + 231, 54);
                auto& hold = own (new Field (root, "HOLD", [this, e] { return conv::text (Fmt::ms, proc().value (envP (e, E::h)) < .002f ? .0f : proc().value (envP (e, E::h))).replace ("0.5 ms", "0 ms"); }));
                hold.param = envP (e, E::h); hold.get = [this, e] { return proc().value (envP (e, E::h)); }; hold.set = [this, e] (float v) { proc().set (envP (e, E::h), v); }; hold.step = .02f; hold.def = 0; at (hold, x + 10, y + 253, 62, 35);
                auto& cu = own (new Field (root, "CURVE", [this, e] { const float c = proc().value (envP (e, E::cd)); return String (std::abs (c - .5f) < .02f ? "LIN" : c > .5f ? "EXP" : "LOG"); }));
                cu.get = [this, e] { const float c = proc().value (envP (e, E::cd)); return std::abs (c - .5f) < .02f ? 1.0f : c > .5f ? 0.0f : 2.0f; };
                cu.set = [this, e] (float v) { const float c = v < .5f ? .8f : v < 1.5f ? .5f : .2f; for (int k : { E::ca, E::cd, E::cr }) proc().set (envP (e, k), c); }; cu.hi = 2; cu.def = 0; at (cu, x + 76, y + 253, 62, 35);
                const std::pair<const char*, int> kn[] { { "Attack", E::a }, { "Decay", E::d }, { "Sustain", E::s }, { "Release", E::r } };
                for (int i = 0; i < 4; ++i)
                {
                    auto& k = knob (envP (e, kn[i].second), kn[i].first, 20, env, x + 276 + 50.0f * (float) i, y + 230); const int f = kn[i].second;
                    if (f != E::s) k.format = [this, e] (float v) { if (proc().value (envP (e, E::sync)) < .5f) return conv::text (Fmt::ms, v); const int d = (int) (v * 10.99f); return d == 0 ? String ("0") : String (conv::divName (d - 1)); };
                }
            }

            void lfos()
            {
                const int l = root.lfoSel; const float x = 490, y = 351;
                at (own (new Head (root, [this, l] { return "LFO " + String (l + 1) + dot + T (proc().extras().lfoName[(size_t) l]); }, lfo)), x + 11, y + 4, 190, 20);
                float mx = x + 500 - 8;
                const auto drop = [&] (std::function<String()> value, float w, std::function<void (Key&)> open)
                {
                    mx -= w; auto& k = own (new Key (root, Key::Style::led, {})); k.px = 8.5f; k.colour = lfo; k.ledAlways = true; k.chevron = true; k.value = std::move (value); auto* self = &k; k.click = [self, open] { open (*self); };
                    at (k, mx, y + 3, w - 3, 21);
                };
                const auto choice = [&] (int f, float w, std::function<String (String)> brief, Groups g = {})
                {
                    const int p = lfoP (l, f);
                    drop ([this, p, brief] { return brief (defs()[(size_t) p].choices[(int) proc().value (p)]); }, w,
                          [this, p, g] (Key& k) { root.menu (k, g.empty() ? Groups { { {}, defs()[(size_t) p].choices } } : g, (int) proc().value (p), [this, p] (int i) { proc().checkpoint(); proc().set (p, (float) i); }); });
                };
                drop ([] { return T ("Shape"); }, 56, [this, l] (Key& k)
                {
                    root.menu (k, lfoShapeGroups(), flatten (lfoShapeGroups()).indexOf (proc().extras().lfoName[(size_t) l]), [this, l] (int i)
                    {
                        const auto name = flatten (lfoShapeGroups())[i]; auto s = lfoShape (name);
                        if (name.endsWith ("table"))              // aktuelle Welle eines Oszillators als LFO-Form
                        {
                            const int o = name[4] - 'A'; float w[33]; proc().drawWave (o, proc().value (oscP (o, O::pos)), w, 33, false); s.clear();
                            for (int k = 0; k <= 32; ++k) s.push_back ({ (float) k / 32.0f, juce::jlimit (0.0f, 1.0f, .5f + .5f * w[k]), 0 });
                        }
                        if (s.empty()) return;
                        proc().checkpoint(); proc().edit ([&] (Extras& e) { e.lfo[(size_t) l] = s; e.lfoName[(size_t) l] = name; });
                    });
                });
                choice (L::dir, 46, [] (String s) { return s.startsWith ("F") ? String ("Fwd") : s.startsWith ("R") ? String ("Rev") : String ("Ping"); });
                choice (L::sync, 68, [] (String s) { return s; }, { { T ("Tempo"), { "Straight", "Triplet", "Dotted" } }, { T ("Free"), { "Hertz" } } });
                choice (L::trig, 66, [] (String s) { return s; });
                choice (L::mode, 66, [] (String s) { return s.replace ("Chaos ", "").replace ("Sample & hold", "S&H"); });

                at (own (new LfoScreen (root)), x + 6, y + 22, 488, 205);
                for (int i = 0; i < 4; ++i) jack ("LFO " + String (i + 1), i, true, x + 10 + 56.0f * (float) i, y + 231, 54);
                auto& more = jack (l >= 4 ? "LFO " + String (l + 1) : U ("5–10"), juce::jmax (4, l), true, x + 234, y + 231, 60);
                more.click = [this, &more, l] { root.menu (more, { { {}, { "LFO 5", "LFO 6", "LFO 7", "LFO 8", "LFO 9", "LFO 10" } } }, l - 4, [this] (int i) { root.lfoSel = i + 4; root.rebuildPage(); }); };
                more.chevron = true;
                at (own (new Field (root, "SNAP", lfoP (l, L::snap), 1, [] (float v) { return upper (T (v > .5f ? "On" : "Off")); })), x + 10, y + 253, 62, 35); at (own (new Field (root, "GRID", lfoP (l, L::grid))), x + 76, y + 253, 62, 35);
                const std::pair<const char*, int> kn[] { { "Rate", L::rate }, { "Rise", L::rise }, { "Smooth", L::smooth }, { "Phase", L::phase } };
                for (int i = 0; i < 4; ++i)
                {
                    auto& k = knob (lfoP (l, kn[i].second), kn[i].first, 20, lfo, x + 318 + 50.0f * (float) i, y + 230);
                    if (i == 0) k.format = [this, l] (float v)
                    {
                        const int s = (int) proc().value (lfoP (l, L::sync));
                        return s == 3 ? String (conv::lfoHz (v), conv::lfoHz (v) < 10 ? 2 : 1) + " Hz" : String (conv::divName (conv::div (v))) + (s == 1 ? " T" : s == 2 ? " D" : "");
                    };
                }
            }
        };

        //==============================================================================
        struct MixPage : Page
        {
            struct Strip { const char* name; Colour col; int lvl, pan, route, mute, solo, s1, s2, direct, meter; };
            static std::vector<Strip> strips()
            {
                std::vector<Strip> s;
                static const char* n[] { "Osc A", "Osc B", "Osc C" };
                for (int o = 0; o < 3; ++o) s.push_back ({ n[o], osc, oscP (o, O::lvl), oscP (o, O::pan), oscP (o, O::route), oscP (o, O::mute), oscP (o, O::solo), oscP (o, O::s1), oscP (o, O::s2), oscP (o, O::direct), o });
                s.push_back ({ "Sub", osc, subP (S::lvl), subP (S::pan), subP (S::route), subP (S::mute), subP (S::solo), subP (S::s1), subP (S::s2), subP (S::direct), 3 });
                s.push_back ({ "Noise", osc, noiP (N::lvl), noiP (N::pan), noiP (N::route), noiP (N::mute), noiP (N::solo), noiP (N::s1), noiP (N::s2), noiP (N::direct), 4 });
                for (int f = 0; f < 2; ++f) s.push_back ({ f == 0 ? "Filter 1" : "Filter 2", fil, filP (f, F::lvl), filP (f, F::pan), filP (f, F::route), filP (f, F::mute), filP (f, F::solo), filP (f, F::s1), filP (f, F::s2), -1, 5 + f });
                static const char* b[] { "Bus 1", "Bus 2", "Main" };
                for (int i = 0; i < 3; ++i) s.push_back ({ b[i], i < 2 ? lfo : red, busP (i, B::lvl), busP (i, B::pan), busP (i, B::route), busP (i, B::mute), busP (i, B::solo), -1, -1, -1, 7 + i });
                return s;
            }
            explicit MixPage (Root& r) : Page (r)
            {
                back.draw = [] (Graphics& g)
                {
                    panel (g, { 0, 0, 1224, 656 }, Metal::silver);
                    int i = 0; for (auto& s : strips()) { plate (g, { 16 + 120.0f * (float) i, 14, 112, 628 }, s.name, s.col, { i * 97 % 400, i * 53 % 300 }); ++i; }
                };
            }
            struct Sub : Live
            {
                Sub (Root& r, std::function<String()> t) : Live (r), text (std::move (t)) {}
                void poll() override                          { const auto t = text(); if (t != shown) { shown = t; repaint(); } }
                void paint (Graphics& g) override             { look::text (g, shown, getLocalBounds().toFloat(), font (10.5f, semi), soft, C::centred); }
                std::function<String()> text; String shown;
            };
            String describe (int i) const
            {
                auto& p = root.proc; const auto pick = [&] (int q) { return defs()[(size_t) q].choices[(int) p.value (q)]; };
                if (i < 3) return p.value (oscP (i, O::on)) > .5f ? pick (oscP (i, O::tbl)) : T ("Off");
                if (i == 3) return p.value (subP (S::on)) > .5f ? pick (subP (S::shape)) + U (" ") + String ((int) p.value (subP (S::oct))) + " oct" : T ("Off");
                if (i == 4) return p.value (noiP (N::on)) > .5f ? pick (noiP (N::type)) : T ("Off");
                if (i < 7) return p.value (filP (i - 5, F::on)) > .5f ? pick (filP (i - 5, F::type)) : T ("Off");
                const int c = i == 9 ? 0 : i - 6, n = p.chainLength (c);
                return n == 0 ? T ("No effects") : n == 1 ? String (fxDef ((int) p.value (fxP (c, 0, X::type))).name) : T ("{0} effects").replace ("{0}", String (n));
            }
            void layout() override
            {
                items.clear(); int i = 0;
                for (auto& s : strips())
                {
                    const float x = 16 + 120.0f * (float) i, cx = x + 56;
                    at (own (new Sub (root, [this, i] { return describe (i); })), x + 4, 38, 104, 14);
                    auto& r = own (new Key (root, Key::Style::led, {})); r.colour = s.col; r.ledAlways = true; r.chevron = true; const int rp = s.route; auto* self = &r;
                    r.value = [this, rp] { return "Out " + defs()[(size_t) rp].choices[(int) root.proc.value (rp)]; };
                    r.click = [this, self, rp, i] { root.menu (*self, { { {}, defs()[(size_t) rp].choices } }, (int) root.proc.value (rp), [this, rp] (int k) { root.proc.checkpoint(); root.proc.set (rp, (float) k); }, [i] (int k) { return i != 9 || k == 0; }); };
                    at (r, x + 6, 56, 100, 23);
                    if (s.direct >= 0) { auto& d = own (paramToggle (root, "Direct", s.direct, s.col)); d.setTooltip (T ("Straight to the output, past filters and effects")); at (d, x + 6, 80, 100, 23); }
                    if (s.s1 >= 0) { knob (s.s1, "Bus 1", 18, lfo, cx - 23, 133); knob (s.s2, "Bus 2", 18, lfo, cx + 23, 133); }
                    knob (s.pan, "Pan", 20, s.col, cx, 197);
                    at (own (new Fader (root, s.lvl, s.meter)), cx - 30, 264, 60, 312);
                    auto& f = own (new Field (root, {}, [this, p = s.lvl] { return conv::text (Fmt::db, root.proc.value (p)); })); f.labelled = false; f.param = s.lvl; f.get = [this, p = s.lvl] { return root.proc.value (p); };
                    f.set = [this, p = s.lvl] (float v) { root.proc.set (p, v); }; f.step = .01f; f.def = .75f; at (f, x + 6, 582, 100, 24);
                    auto& m = own (paramToggle (root, "M", s.mute, env)); at (m, cx - 33, 610, 32, 23);
                    if (i != 9) at (own (paramToggle (root, "S", s.solo, lfo)), cx + 1, 610, 32, 23); else at (m, cx - 16, 610, 32, 23);
                    ++i;
                }
            }
        };

        //==============================================================================
        struct FxScreen : Screen
        {
            using Screen::Screen;
            int slot() const                                 { return root.fxSel[root.fxBus]; }
            int P (int f) const                              { return fxP (root.fxBus, slot(), f); }
            void poll() override
            {
                std::array<float, 8> now { (float) root.fxBus, (float) slot() }; for (int k = 0; k < 6; ++k) now[(size_t) k + 2] = proc.value (P (k == 0 ? (int) X::type : k == 1 ? (int) X::on : X::p1 + k - 2)) + (k == 0 ? proc.value (P (X::var)) * .01f : 0.0f);
                if (now != key) { key = now; repaint(); }
            }
            void draw (Graphics& g, Rect r) override
            {
                for (float f : { .25f, .5f, .75f }) hline (g, r, f);
                const int type = (int) proc.value (P (X::type)), var = (int) proc.value (P (X::var)); const auto& d = fxDef (type); const Colour c (d.colour);
                if (type == 0) { look::text (g, T ("ADD AN EFFECT ON THE RIGHT"), r, mono (12), trace.withAlpha (.5f), C::centred); return; }
                const float p[] { proc.value (P (X::p1)), proc.value (P (X::p2)), proc.value (P (X::p3)), proc.value (P (X::p4)) }; const bool on = proc.value (P (X::on)) > .5f;
                Path q; const String kind (d.screen); bool area = false;
                bool begun = false;
                const auto pt = [&] (float x, float y) { const juce::Point<float> a (r.getX() + r.getWidth() * x / 300, r.getY() + r.getHeight() * y / 120); if (! std::exchange (begun, true)) q.startNewSubPath (a); else q.lineTo (a); };
                const auto bar = [&] (float x, float y0, float y1) { q.addLineSegment ({ r.getX() + r.getWidth() * x / 300, r.getY() + r.getHeight() * y0 / 120, r.getX() + r.getWidth() * x / 300, r.getY() + r.getHeight() * y1 / 120 }, .1f); };
                if (kind == "curve")
                {
                    static const int kinds[] { 0, 3, 4, 5, 6, 7, -1, 8, 9, 10 }; const bool od = type == FX::od; const int k = od ? (var == 0 ? 12 : var == 1 ? 11 : 2) : kinds[juce::jlimit (0, 9, var)];
                    for (int i = 0; i <= 200; ++i)
                    {
                        const float x = -1 + (float) i / 100; float y;
                        if (k < 0) { const float s = std::exp2 (6 - 4.5f * p[0]) * .5f; y = std::round (x * s) / s; } else y = shape (k, x * (1 + 2 * p[0]) + (od ? 0 : (p[2] - .5f) * .8f), od ? .15f + .85f * p[0] : p[0]);
                        pt (150 + x * 140, 60 - juce::jlimit (-1.2f, 1.2f, y) * 46);
                    }
                }
                else if (kind == "comp") for (int i = 0; i <= 60; ++i) { const float in = -60 + (float) i, th = -48 + p[0] * 48, ra = 1 + p[1] * p[1] * 19, o = in < th ? in : th + (in - th) / ra; pt ((in + 60) * 5, 116 - (o + 60) / 60 * 110); }
                else if (kind == "eq") for (int i = 0; i <= 120; ++i)
                {
                    const float f = conv::hz ((float) i / 120), lo = (p[0] - .5f) * 48, mi = (p[1] - .5f) * 48, hi = (p[2] - .5f) * 48;
                    const auto shelf = [] (float x) { return 1 / (1 + x * x * x * x); };
                    const float db = var == 1 ? (hi - lo) * .5f * (1 - 2 * shelf (f / 650)) + mi / (1 + std::pow (std::log2 (f / 900) * 1.1f, 2.0f)) : lo * shelf (f / 130) + hi * shelf (5500 / f) + mi / (1 + std::pow (std::log2 (f / 900) * 1.1f, 2.0f));
                    pt ((float) i * 2.5f, 60 - (db + conv::gainDb (juce::jmax (.05f, p[3]))) * 2);
                }
                else if (kind == "filter") { static const int t[] { FT::low24, FT::high12, FT::band12, FT::combP }; q = curvePath (filterCurve (t[juce::jlimit (0, 3, var)], p[0], p[1], .2f, p[3], 220), r); }
                else if (kind == "lfo") for (int i = 0; i <= 200; ++i) { const float x = (float) i / 200; pt (x * 300, 60 - 44 * (.2f + p[1] * .8f) * std::sin (juce::MathConstants<float>::twoPi * (1 + p[0] * 6) * x)); }
                else if (kind == "taps") { const float sp = 10 + (float) conv::div (p[0]) * 9, fb = p[1]; for (int i = 0; i < 28; ++i) { const float x = 12 + (float) i * sp, h = 100 * std::pow (fb, (float) i); if (x > 292 || h < 1) break; bar (x, 116, 116 - h); } }
                else if (kind == "decay")
                {
                    const float pre = 6 + p[2] * 50, len = 14 + p[1] * p[1] * 200; area = true; pt (0, 116);
                    for (int i = 0; i <= 200; ++i) { const float x = (float) i * 1.5f; pt (x, x < pre ? 116 : 116 - 100 * std::exp (-(x - pre) / len) * (.72f + .28f * std::abs (std::sin ((float) i * 1.9f)))); }
                }
                else if (kind == "bands" || kind == "split")
                {
                    area = true; const bool split = kind == "split"; const float a = split ? p[0] * 300 : 95, b = split && var == 1 ? p[1] * 300 : split ? 300 : 205;
                    const float h[] { 116 - (split ? p[2] : p[0]) * 96, 116 - (split ? (var == 1 ? .75f : p[3]) : p[1]) * 96, 116 - (split ? p[3] : p[2]) * 96 };
                    pt (0, 116); pt (0, h[0]); pt (a - 4, h[0]); pt (a + 4, h[1]); pt (b - 4, h[1]); pt (juce::jmin (300.0f, b + 4), h[2]); pt (300, h[2]); pt (300, 116);
                }
                else { const float w = p[0] * 60, pan = (p[2] - .5f) * 200; pt (150 + pan - 2 * w, 100); pt (150 + pan, 24); pt (150 + pan + 2 * w, 100); pt (150 + pan - 2 * w, 100); }
                const Colour cc = on ? c : c.withMultipliedAlpha (.35f);
                if (area) { Path a (q); a.lineTo (r.getRight(), r.getBottom()); a.lineTo (r.getX(), r.getBottom()); a.closeSubPath(); g.setColour (cc.withMultipliedAlpha (.14f)); g.fillPath (a); }
                look::glow (g, q, cc, 1.8f);
                look::text (g, (String (d.name) + dot + d.variants[var]).toUpperCase(), r.withTrimmedLeft (10).withHeight (24), mono (11), trace.withAlpha (.6f)); look::text (g, on ? T ("ACTIVE") : T ("BYPASSED"), r.withTrimmedRight (10).withHeight (24), mono (11), cc, C::centredRight);
            }
            std::array<float, 8> key { -1 };
        };

        struct FxPage : Page
        {
            explicit FxPage (Root& r) : Page (r)
            {
                back.draw = [this] (Graphics& g)
                {
                    panel (g, { 0, 0, 1224, 656 }, Metal::silver); plate (g, { 16, 14, 250, 628 }, T ("Effect chain"), red, { 40, 120 }); plate (g, { 278, 14, 668, 628 }, current().name, Colour (current().colour), { 300, 60 }); plate (g, { 958, 14, 250, 628 }, T ("Add effect"), red, { 150, 210 });
                    look::text (g, T ("Change the order with the arrows, the LED bypasses"), { 26, 614, 236, 18 }, font (11, medium), soft);
                    float y = 42; for (auto& l : library()) { engraved (g, T (l.first), { 968, y, 220, 12 }, 9, dim); y += 18 + 31 * (float) rows (l.second); }
                };
            }
            const FxDef& current() const                     { return fxDef ((int) root.proc.value (fxP (root.fxBus, root.fxSel[root.fxBus], X::type))); }
            using Lib = std::vector<std::pair<const char*, std::vector<int>>>;                    // -1 = kommt später
            static const Lib& library()                      { static const Lib l { { "Drive", { FX::dist, FX::od } }, { "Space", { FX::reverb, FX::delay, -1 } }, { "Motion", { FX::chorus, FX::flanger, FX::phaser, FX::hyper, FX::shift } }, { "Dynamics", { FX::comp, FX::multi } }, { "Tone", { FX::eq, FX::filter } }, { "Tools", { FX::util, FX::split } } }; return l; }
            static String libName (int t)                    { return t < 0 ? "+ Convolve (" + T ("soon") + ")" : "+ " + String (fxDef (t).name); }
            static float libW (int t)                        { return look::width (font (12), libName (t)) + 20; }
            static int rows (const std::vector<int>& v)      { float x = 0; int n = 1; for (int t : v) { if (x + libW (t) > 230) { x = 0; ++n; } x += libW (t) + 3; } return n; }

            void select (int s)                              { root.fxSel[root.fxBus] = juce::jmax (0, s); root.rebuildPage(); }
            void layout() override
            {
                items.clear(); auto& p = root.proc; const int b = root.fxBus, len = p.chainLength (b);
                if (root.fxSel[b] >= juce::jmax (1, len)) root.fxSel[b] = juce::jmax (0, len - 1);
                const int sel = root.fxSel[b];
                static const char* bn[] { "Main", "Bus 1", "Bus 2" };
                for (int i = 0; i < 3; ++i) { auto& k = own (new Key (root, Key::Style::led, bn[i])); k.px = 9.5f; k.colour = osc; k.on = [this, i] { return root.fxBus == i; }; k.click = [this, i] { root.fxBus = i; root.rebuildPage(); }; at (k, 26 + 77.5f * (float) i, 41, 75, 27); }
                for (int s = 0; s < len; ++s)
                {
                    const float y = 75 + 35.0f * (float) s; const int t = (int) p.value (fxP (b, s, X::type));
                    auto& on = own (paramToggle (root, " ", fxP (b, s, X::on), ledOn)); on.pressedLook = false; on.value = [] { return String(); }; on.setTooltip (T ("Bypass")); at (on, 26, y, 26, 33);
                    auto& n = own (new Key (root, Key::Style::name, {})); n.value = [t] { return String (fxDef (t).name); }; n.on = [this, s, b] { return root.fxSel[b] == s; }; n.click = [this, s] { select (s); };
                    n.sub = [&p, b, s, t] { return fxDef (t).variants[(int) p.value (fxP (b, s, X::var))] + (p.value (fxP (b, s, X::on)) > .5f ? String() : dot + T ("bypassed")); }; at (n, 54, y, 134, 33);
                    static const char* tip[] { "Move up", "Move down", "Remove" };
                    for (int k = 0; k < 3; ++k)
                    {
                        struct Small : Key { using Key::Key; int kind = 0; void paint (Graphics& g) override { Key::paint (g); const auto c = getLocalBounds().toFloat().getCentre(); if (kind < 2) arrow (g, c, 8, kind == 0 ? 2 : 0, ink); else { g.setColour (ink); g.drawLine (c.x - 3, c.y - 3, c.x + 3, c.y + 3, 1.6f); g.drawLine (c.x - 3, c.y + 3, c.x + 3, c.y - 3, 1.6f); } } };
                        auto& a = own (new Small (root, Key::Style::plain, " ")); a.kind = k; a.setTooltip (T (tip[k])); a.value = [] { return String(); };
                        a.click = [this, &p, b, s, k] { p.checkpoint(); if (k == 2) { p.removeFx (b, s); select (juce::jmin (root.fxSel[b], p.chainLength (b) - 1)); } else { const int d = k == 0 ? -1 : 1; if (s + d >= 0 && s + d < p.chainLength (b)) { p.moveFx (b, s, d); select (root.fxSel[b] == s ? s + d : root.fxSel[b] == s + d ? s : root.fxSel[b]); } } };
                        at (a, 190 + 22.5f * (float) k, y, 22, 33);
                    }
                }
                at (own (new FxScreen (root)), 286, 38, 652, 484);
                if (len > 0)
                {
                    const int t = (int) p.value (fxP (b, sel, X::type)), vp = fxP (b, sel, X::var);
                    auto& ty = own (new Key (root, Key::Style::menu, "Type")); auto* self = &ty; ty.value = [&p, t, vp] { return fxDef (t).variants[(int) p.value (vp)]; };
                    ty.click = [this, self, &p, t, vp] { root.menu (*self, { { {}, fxDef (t).variants } }, (int) p.value (vp), [&p, vp] (int i) { p.checkpoint(); p.set (vp, (float) i); }); }; at (ty, 290, 551, 190, 31);
                    auto& pr = own (new Key (root, Key::Style::menu, "Preset")); auto* ps = &pr;
                    pr.value = [&p, t, b, sel] { static const char* n[] { "Init", "Subtle", "Wide", "Extreme", "Lo-fi" }; for (int k = 0; k < 5; ++k) { bool same = true; for (int q = 0; q < 4; ++q) same = same && std::abs (p.value (fxP (b, sel, X::p1 + q)) - (k == 0 ? fxDef (t).defaults[q] : fxDef (t).presets[k - 1][q])) < .0005f; if (same) return String (n[k]); } return T ("Custom"); };
                    pr.click = [this, ps, &p, b, sel] { root.menu (*ps, { { {}, { "Init", "Subtle", "Wide", "Extreme", "Lo-fi" } } }, -1, [&p, b, sel] (int i) { p.checkpoint(); p.fxPreset (b, sel, i); }); }; at (pr, 490, 551, 150, 31);
                    for (int k = 0; k < 4; ++k)
                    {
                        auto& kn = knob (fxP (b, sel, X::p1 + k), fxDef (t).knobs[k], 28, Colour (fxDef (t).colour), 712 + 62.0f * (float) k, 533, k == 0 ? Face::red : Face::black); const auto f = fxDef (t).fmts[k];
                        kn.format = [f] (float v) { return conv::text (f, v); };
                    }
                }
                auto& sig = own (new Field (root, {}, [&p, b] { StringArray a { "IN" }; for (int s = 0; s < p.chainLength (b); ++s) if (p.value (fxP (b, s, X::on)) > .5f) a.add (String (fxDef ((int) p.value (fxP (b, s, X::type))).name).toUpperCase()); a.add ("OUT"); return String (b == 0 ? "MAIN" : b == 1 ? "BUS 1" : "BUS 2") + ": " + a.joinIntoString (U (" → ")); }));
                sig.labelled = false; sig.left = true; sig.setMouseCursor (juce::MouseCursor::NormalCursor); sig.setTooltip ({}); at (sig, 290, 606, 644, 24);

                float y = 56;
                for (auto& l : library())
                {
                    float x = 0;
                    for (int t : l.second)
                    {
                        if (x + libW (t) > 230) { x = 0; y += 31; }
                        auto& k = own (new Key (root, Key::Style::plain, libName (t))); k.value = [t] { return libName (t); };
                        if (t < 0) { k.setEnabled (false); k.setTooltip (T ("Coming soon")); }
                        k.click = [this, &p, b, t] { if (p.chainLength (b) >= fxPerChain) return; p.checkpoint(); p.addFx (b, t); select (p.chainLength (b) - 1); };
                        at (k, 968 + x, y, libW (t), 27); x += libW (t) + 3;
                    }
                    y += 31 + 18;
                }
            }
        };

        //==============================================================================
        /** Zeilen der Mod-Matrix, von Hand gezeichnet (bis zu 64 Plätze in einer Rollansicht). */
        struct Matrix : Live
        {
            explicit Matrix (Root& r) : Live (r)             { setMouseCursor (juce::MouseCursor::NormalCursor); }
            static constexpr float rowH = 35;
            enum Col { num, src, arrowC, dst, amount, value, pol, curveC, via, on, del, cols };
            static Rect cell (int c, int row)
            {
                static const float w[] { 24, 150, 18, 200, 100, 64, 34, 56, 110, 30, 24 }; float x = 0; for (int i = 0; i < c; ++i) x += w[i] + 6;
                return { x, rowH * (float) row, w[c], rowH };
            }
            void poll() override
            {
                String fx; for (int c = 0; c < numChain; ++c) for (int s = 0; s < fxPerChain; ++s) fx << (int) proc.value (fxP (c, s, X::type));
                if (shown == proc.version() && fx == fxKey) return;
                shown = proc.version(); fxKey = fx; setSize (880, juce::jmax (1, (int) (rowH * (float) proc.extras().mods.size()) + 2)); repaint();
            }
            static Path curvePathFor (int c, Rect r)
            {
                Path p; for (int i = 0; i <= 24; ++i)
                {
                    const float u = (float) i / 24; float v = u; switch ((ModCurve) c) { case ModCurve::expo: v = u * u * u; break; case ModCurve::log: v = 1 - (1 - u) * (1 - u) * (1 - u); break; case ModCurve::s: v = u * u * (3 - 2 * u); break; case ModCurve::steps: v = juce::jmin (1.0f, std::floor (u * 4.999f) * .25f); break; default: break; }
                    const juce::Point<float> q (r.getX() + r.getWidth() * u, r.getBottom() - r.getHeight() * v); if (i == 0) p.startNewSubPath (q); else p.lineTo (q);
                }
                return p;
            }
            void paint (Graphics& g) override
            {
                const auto& m = proc.extras().mods; const auto clip = g.getClipBounds();
                for (int i = 0; i < (int) m.size(); ++i)
                {
                    if (rowH * (float) (i + 1) < (float) clip.getY() || rowH * (float) i > (float) clip.getBottom()) continue;
                    const auto& q = m[(size_t) i]; const Colour c = q.on ? Colour (sourceColour (q.src)) : ledOff; const float cy = rowH * ((float) i + .5f);
                    g.setColour (juce::Colours::black.withAlpha (.12f)); g.fillRect (0.0f, rowH * (float) i, 876.0f, 1.0f); g.setColour (juce::Colours::white.withAlpha (.35f)); g.fillRect (0.0f, rowH * (float) i + 1, 876.0f, 1.0f);
                    const auto box = [&] (Col k, float h) { return cell (k, i).withSizeKeepingCentre (cell (k, i).getWidth(), h); };
                    const auto keyText = [&] (Col k, const String& t, float indent, C j = C::centredLeft) { const auto b = box (k, 24); look::key (g, b, false, hotRow == i && hotCol == k); look::text (g, t, b.withTrimmedLeft (indent).withTrimmedRight (4), font (12), ink, j); };
                    look::text (g, String (i + 1), cell (num, i), mono (12), dim);
                    keyText (src, srcName (proc, q.src), 22); led (g, { box (src, 24).getX() + 12, cy }, 8, c, q.on);
                    arrow (g, cell (arrowC, i).getCentre(), 8, 1, dim);
                    keyText (dst, destName (proc, q.dst), 8);
                    const auto a = box (amount, 14); g.setColour (juce::Colours::white.withAlpha (.5f)); g.fillRoundedRectangle (a.translated (0, 1), 7); g.setColour (Colour (0xff0b0c0e)); g.fillRoundedRectangle (a, 7);
                    const float mid = a.getCentreX(), end = mid + q.amount * (a.getWidth() * .5f - 3); const Rect fill (juce::jmin (mid, end), a.getY() + 3, std::abs (end - mid), 8);
                    if (fill.getWidth() > .5f) { g.setColour (c.withAlpha (.3f)); g.fillRoundedRectangle (fill.expanded (2), 5); g.setColour (c); g.fillRoundedRectangle (fill, 3); }
                    g.setColour (juce::Colours::white.withAlpha (.35f)); g.fillRect (mid, a.getY() + 1, 1.0f, 12.0f);
                    const float pc = q.amount * 100; look::text (g, String (pc > 0 ? "+" : pc < 0 ? "-" : "") + String (std::abs (pc), std::abs (pc) < 10 ? 1 : 0) + " %", cell (value, i), mono (12.5f), ink, C::centredRight);
                    keyText (pol, q.bipolar ? U ("±") : "+", 4, C::centred);
                    const auto s = box (curveC, 20).reduced (3, 0); look::screen (g, s); g.setColour (c); g.strokePath (curvePathFor (q.curve, s.reduced (6, 4)), juce::PathStrokeType (1.6f));
                    keyText (via, q.via < 0 ? U ("—") : srcName (proc, q.via), 8);
                    look::key (g, box (on, 22), false, hotRow == i && hotCol == on); if (q.on) led (g, box (on, 22).getCentre(), 8, ledOn, true); else { g.setColour (ledDead); g.fillEllipse (Rect (8, 8).withCentre (box (on, 22).getCentre())); }
                    look::key (g, box (del, 22), false, hotRow == i && hotCol == del); const auto x = box (del, 22).getCentre(); g.setColour (ink); g.drawLine (x.x - 3, x.y - 3, x.x + 3, x.y + 3, 1.5f); g.drawLine (x.x - 3, x.y + 3, x.x + 3, x.y - 3, 1.5f);
                }
            }
            void locate (juce::Point<float> p, int& row, int& col) const { row = (int) (p.y / rowH); col = -1; for (int c = 0; c < cols; ++c) if (cell (c, row).contains (p)) col = c; if (row >= (int) proc.extras().mods.size()) row = -1; }
            void mouseMove (const MouseEvent& e) override    { int r, c; locate (e.position, r, c); if (r != hotRow || c != hotCol) { hotRow = r; hotCol = c; repaint(); } }
            void mouseExit (const MouseEvent&) override      { hotRow = -1; repaint(); }
            template <typename Fn> void change (int row, Fn fn) { proc.checkpoint(); proc.edit ([&] (Extras& x) { if (row < (int) x.mods.size()) fn (x.mods[(size_t) row]); }); poll(); }
            struct Anchor : juce::Component {};
            void drop (int row, int col, Groups g, int cur, std::function<void (int)> pick, std::function<bool (int)> enabled = {})
            {
                anchor.setBounds (cell (col, row).withSizeKeepingCentre (cell (col, row).getWidth(), 24).toNearestInt()); addChildComponent (anchor); root.menu (anchor, std::move (g), cur, std::move (pick), std::move (enabled));
            }
            void mouseDown (const MouseEvent& e) override
            {
                locate (e.position, dragRow, dragCol); if (dragRow < 0) return;
                const int r = dragRow; const auto m = proc.extras().mods[(size_t) r];
                switch (dragCol)
                {
                    case src:    drop (r, src, sourceGroups(), m.src, [this, r] (int i) { change (r, [i] (Mod& q) { q.src = i; }); }, [] (int i) { return i != Src::clipLane; }); break;
                    case dst:    { auto idx = std::make_shared<std::vector<int>>(); auto g = destGroups (proc, *idx); const auto it = std::find (idx->begin(), idx->end(), m.dst); drop (r, dst, g, it == idx->end() ? -1 : (int) (it - idx->begin()), [this, r, idx] (int i) { change (r, [&] (Mod& q) { q.dst = (*idx)[(size_t) i]; }); }); break; }
                    case amount: proc.checkpoint(); mouseDrag (e); break;
                    case pol:    change (r, [] (Mod& q) { q.bipolar = ! q.bipolar; }); break;
                    case curveC: drop (r, curveC, { { {}, { "Linear", "Exponential", "Logarithmic", "S-curve", "Steps" } } }, m.curve, [this, r] (int i) { change (r, [i] (Mod& q) { q.curve = i; }); }); break;
                    case via:    { Groups g { { {}, { U ("—") } } }; for (auto& s : sourceGroups()) g.push_back (s); drop (r, via, g, m.via + 1, [this, r] (int i) { change (r, [i] (Mod& q) { q.via = i - 1; }); }, [] (int i) { return i - 1 != Src::clipLane; }); break; }
                    case on:     change (r, [] (Mod& q) { q.on = ! q.on; }); break;
                    case del:    proc.checkpoint(); proc.edit ([r] (Extras& x) { x.mods.erase (x.mods.begin() + r); }); poll(); break;
                    default: break;
                }
            }
            void mouseDrag (const MouseEvent& e) override
            {
                if (dragRow < 0 || dragCol != amount) return;
                const auto a = cell (amount, dragRow); float v = juce::jlimit (-1.0f, 1.0f, (e.position.x - a.getCentreX()) / (a.getWidth() * .5f - 3)); if (std::abs (v) < .03f) v = 0;
                proc.edit ([&] (Extras& x) { x.mods[(size_t) dragRow].amount = std::round (v * 100) / 100; }); poll();
            }
            void mouseDoubleClick (const MouseEvent&) override { if (dragRow >= 0 && dragCol == amount) change (dragRow, [] (Mod& q) { q.amount = 0; }); }
            int shown = -1, hotRow = -1, hotCol = -1, dragRow = -1, dragCol = -1; String fxKey; Anchor anchor;
        };

        struct Scroll : juce::Viewport                       // schlanke Rolleiste im Metall-Look
        {
            Scroll()                                         { setScrollBarsShown (true, false); setScrollBarThickness (8); getVerticalScrollBar().setColour (juce::ScrollBar::thumbColourId, Colour (0xff5a6068)); }
        };

        struct ModPage : Page
        {
            explicit ModPage (Root& r) : Page (r), rows (r)
            {
                back.draw = [] (Graphics& g)
                {
                    panel (g, { 0, 0, 1224, 656 }, Metal::silver); plate (g, { 16, 14, 900, 628 }, {}, red, { 210, 30 }); plate (g, { 928, 14, 280, 628 }, T ("Sources"), red, { 60, 260 });
                    const std::pair<int, const char*> h[] { { Matrix::num, "#" }, { Matrix::src, "Source" }, { Matrix::dst, "Destination" }, { Matrix::amount, "Amount" }, { Matrix::pol, "Pol." }, { Matrix::curveC, "Curve" }, { Matrix::via, "Via" }, { Matrix::on, "On" } };
                    for (auto& q : h) engraved (g, T (q.second), { 28 + Matrix::cell (q.first, 0).getX(), 42, 150, 13 }, 8.5f, dim);
                    look::text (g, T ("Drag a socket (Env, LFO, Macro) onto any knob to add a slot. Ctrl-drag a knob to change its amount."), { 28, 616, 870, 18 }, font (11, medium), soft);
                    look::text (g, T ("Click a source to add a slot. A lit LED means it is in use."), { 938, 40, 262, 18 }, font (11, medium), soft);
                };
                view.setViewedComponent (&rows, false); addAndMakeVisible (view);
            }
            void add (int src)
            {
                root.proc.checkpoint(); root.proc.edit ([src] (Extras& e) { if ((int) e.mods.size() < maxMods) { Mod m; m.src = src; m.dst = oscP (0, O::pos); m.bipolar = src >= Src::lfo && src < Src::macro; e.mods.push_back (m); } });
                rows.poll(); view.setViewPosition (0, rows.getHeight());
            }
            void layout() override
            {
                items.clear(); view.setBounds (28, 58, 886, 552); rows.poll(); auto& p = root.proc;
                at (own (new OscPage::Head (root, [&p] { return T ("Mod matrix") + dot + T ("{0} of 64 slots").replace ("{0}", String ((int) p.extras().mods.size())); }, red)), 27, 18, 400, 20);
                auto& a = own (new Key (root, Key::Style::plain, "+ Add slot")); a.px = 10.5f; a.click = [this] { add (Src::lfo); }; at (a, 816, 18, 92, 23);
                const int list[] { 0, 1, 2, 3, 4, 5, 6, 7, 14, 15, 16, 17, Src::velocity, Src::note, Src::aftertouch, Src::modWheel, Src::mpeSlide, Src::mpePress, Src::random, Src::oscA, Src::fil, Src::voiceSeq };
                for (int i = 0; i < 22; ++i)
                {
                    const int s = list[i]; auto& k = own (new Key (root, Key::Style::name, sourceName (s))); k.pressedLook = false; k.colour = Colour (sourceColour (s));
                    k.value = [&p, s] { return srcName (p, s); };
                    k.on = [&p, s] { for (auto& m : p.extras().mods) if (m.on && (m.src == s || m.via == s)) return true; return false; }; k.click = [this, s] { add (s); };
                    at (k, 938 + 131.0f * (float) (i % 2), 62 + 29.0f * (float) (i / 2), 129, 27);
                }
                at (own (new Field (root, "BEND UP", gloP (G::bendUp), 1, [] (float v) { return "+" + String ((int) v); })), 938, 592, 84, 38); at (own (new Field (root, "BEND DN", gloP (G::bendDn), 1, [] (float v) { return "-" + String ((int) v); })), 1026, 592, 84, 38);
                auto& mpe = own (new Field (root, "MPE BEND", [] { return upper (T ("Soon")); })); mpe.setAlpha (.45f); mpe.setTooltip (T ("Coming soon")); at (mpe, 1114, 592, 84, 38);
            }
            ~ModPage() override                               { view.setViewedComponent (nullptr, false); }
            Matrix rows; Scroll view;
        };

        //==============================================================================
        /** ARP/SEQ kommt in einer späteren Stufe: Aussehen wie im Entwurf, ohne Funktion. */
        struct ArpPage : Page
        {
            explicit ArpPage (Root& r) : Page (r)
            {
                back.draw = [] (Graphics& g)
                {
                    panel (g, { 0, 0, 1224, 300 }, Metal::silver); plate (g, { 16, 12, 1192, 276 }, "Arpeggiator", red, { 90, 140 });
                    panel (g, { 0, 305, 1224, 351 }, Metal::steel); plate (g, { 16, 317, 300, 327 }, "Clips", red, { 20, 300 }); plate (g, { 328, 317, 880, 327 }, "Clip", red, { 330, 90 });
                    const Rect a (254, 42, 940, 234), b (340, 347, 856, 285); look::screen (g, a); look::screen (g, b);
                    static const float v[] { .9f, .45f, .7f, .3f, .8f, .5f, 1, .35f, .95f, .4f, .7f, .3f, .85f, .55f, .6f, .75f }; const float w = (a.getWidth() - 16 - 60) / 16;
                    for (int i = 0; i < 16; ++i)
                    {
                        const Rect lane (a.getX() + 8 + (w + 4) * (float) i, a.getY() + 10, w, 184); g.setColour (trace.withAlpha (i % 4 == 0 ? .08f : .04f)); g.fillRoundedRectangle (lane, 2);
                        g.setColour (digit.withAlpha (.16f)); g.fillRoundedRectangle (lane.withTop (lane.getBottom() - 184 * v[i]).reduced (1, 0), 2);
                        look::text (g, String (i + 1), { lane.getX(), lane.getBottom() + 18, w, 12 }, mono (10), trace.withAlpha (.4f), C::centred);
                    }
                    static const char* rn[] { "B", "A#", "A", "G#", "G", "F#", "F", "E", "D#", "D", "C#", "C" }; const float rh = (b.getHeight() - 8) / 12, cw = (b.getWidth() - 45) / 16;
                    for (int r = 0; r < 12; ++r)
                    {
                        const bool black = String (rn[r]).endsWith ("#"); const Rect k (b.getX() + 4, b.getY() + 4 + rh * (float) r, 34, rh - 1); g.setColour (black ? Colour (0xff16191e) : Colour (0xffe9ecef).withAlpha (.7f)); g.fillRoundedRectangle (k, 2); look::text (g, String (rn[r]) + "3", k, mono (10), black ? silverText : ink, C::centred);
                        for (int c = 0; c < 16; ++c) { g.setColour (trace.withAlpha (black ? .025f : c % 4 == 0 ? .09f : .055f)); g.fillRect (k.getRight() + 3 + cw * (float) c, k.getY(), cw - 1, rh - 1); }
                    }
                    for (auto& s : { a, b }) { const Rect t = Rect (400, 40).withCentre (s.getCentre()); g.setColour (Colour (0xe0050608)); g.fillRoundedRectangle (t, 4); look::text (g, upper (T ("Coming soon")), t, mono (16), digit, C::centred); glass (g, s); }
                };
            }
            void layout() override
            {
                items.clear();
                const auto off = [] (juce::Component& c) { c.setEnabled (false); c.setAlpha (.6f); };
                const std::pair<const char*, const char*> f[] { { "TRANSPOSE", "+12" }, { "RANGE OCT", "2" }, { "REPEATS", "1" }, { "CHANCE", "85%" } };
                for (int i = 0; i < 4; ++i) { const char* t = f[i].second; auto& q = own (new Field (root, f[i].first, [t] { return String (t); })); off (q); q.setTooltip ({}); at (q, 28 + 108.0f * (float) (i % 2), 42 + 41.0f * (float) (i / 2), 102, 37); }
                const char* m[] { "Latch", "Thru", "MIDI out", "Arp on" }; for (int i = 0; i < 4; ++i) { auto& k = own (new Key (root, Key::Style::led, m[i])); off (k); at (k, 890 + 77.0f * (float) i, 15, 75, 23); }
                for (int i = 0; i < 12; ++i) { auto& k = own (new Key (root, Key::Style::name, "Empty")); static const char* n[] { "C1", "C#1", "D1", "D#1", "E1", "F1", "F#1", "G1", "G#1", "A1", "A#1", "B1" }; const char* s = n[i]; k.sub = [s] { return String (s); }; off (k); at (k, 26 + 94.0f * (float) (i % 3), 344 + 41.0f * (float) (i / 3), 91, 38); }
                const char* tr[] { "Play", "Record", "Loop" }; for (int i = 0; i < 3; ++i) { auto& k = own (new Key (root, Key::Style::led, tr[i])); off (k); at (k, 960 + 80.0f * (float) i, 320, 78, 23); }
            }
        };

        //==============================================================================
        struct GlobalPage : Page
        {
            explicit GlobalPage (Root& r) : Page (r)
            {
                back.draw = [] (Graphics& g)
                {
                    panel (g, { 0, 0, 1224, 656 }, Metal::silver);
                    plate (g, { 16, 14, 389, 300 }, T ("Voicing"), red, { 30, 70 }); plate (g, { 417, 14, 390, 300 }, T ("Quality"), fil, { 220, 160 }); plate (g, { 819, 14, 389, 300 }, T ("Tuning and MPE"), lfo, { 120, 260 });
                    plate (g, { 16, 326, 791, 316 }, T ("Voice control") + dot + T ("per-voice random and voice sequence"), env, { 250, 180 }); plate (g, { 819, 326, 389, 316 }, T ("Keyboard and scale"), lfo, { 400, 20 });
                    look::text (g, T ("Greyed-out controls are coming soon."), { 831, 200, 365, 18 }, font (11, medium), soft);
                    look::screen (g, { 346, 392, 449, 238 });
                    look::text (g, T ("Plugin language is set in the Faderhaus app."), { 831, 510, 365, 18 }, font (11, medium), soft);
                };
            }
            void layout() override
            {
                items.clear(); auto& p = root.proc;
                const auto fields = [&] (float x, float y, std::vector<Field*> f) { int i = 0; for (auto* q : f) at (own (q), x + 124.5f * (float) i++, y, 116, 38); };
                const auto menu = [&] (float x, float y, const char* label, int param, std::function<Groups()> g = {}, std::function<bool (int)> en = {}) -> Key& { auto& k = own (paramMenu (root, label, param, g, en)); k.labelW = 112; at (k, x, y, 365, 31); return k; };
                const auto later = [] (juce::Component& c) { c.setEnabled (false); c.setAlpha (.55f); if (auto* t = dynamic_cast<juce::SettableTooltipClient*> (&c)) t->setTooltip (T ("Coming soon")); };
                const auto P = [&] (const char* l, int f, float s = 1, std::function<String (float)> fmt = {}) { return new Field (root, l, gloP (f), s, fmt); };
                const auto unit = [] (const char* u) { return [u] (float v) { return String ((int) v) + u; }; };

                auto* gl = new Field (root, "GLIDE", [&p] { return String (juce::roundToInt (conv::glideMs (p.value (gloP (G::glide))))) + "ms"; });
                gl->param = gloP (G::glide); gl->get = [&p] { return conv::glideMs (p.value (gloP (G::glide))); }; gl->set = [&p] (float v) { p.set (gloP (G::glide), std::sqrt (v / 2000)); }; gl->hi = 2000; gl->step = 10;
                fields (28, 44, { P ("POLY", G::voices), gl, P ("UNI MAX", G::uniMax) });
                menu (28, 88, "Mode", gloP (G::mode)); menu (28, 126, "Glide curve", gloP (G::glideCurve));
                at (own (paramToggle (root, "Always glide", gloP (G::glideAlways), red)), 28, 164, 106, 27); at (own (paramToggle (root, "Voice steal soft", gloP (G::stealSoft), red)), 138, 164, 126, 27);

                auto* un = new Field (root, "UNDO", [&p] { return String (p.undoLimit); }); un->get = [&p] { return (float) p.undoLimit; }; un->set = [&p] (float v) { p.undoLimit = (int) v; p.saveSettings(); }; un->lo = 10; un->hi = 500; un->step = 10; un->def = 100; un->undoable = false;
                auto* la = new Field (root, "LATENCY", [&p] { return String (p.getLatencySamples()) + "smp"; }); la->setMouseCursor (juce::MouseCursor::NormalCursor); la->setTooltip ({});
                fields (429, 44, { un, P ("CPU LIMIT", G::cpuLimit, 4, unit ("v")), la });
                menu (429, 88, "Oversampling", gloP (G::os)); menu (429, 126, "Offline render", gloP (G::osOffline)); menu (429, 164, "Wavetable interp", gloP (G::interp)); menu (429, 202, "Wavetable view", gloP (G::view));
                at (own (paramToggle (root, "Eco mode", gloP (G::eco), fil)), 429, 240, 88, 27);
                const auto option = [&] (const char* n, bool& flag, float x, float w) { auto& k = own (new Key (root, Key::Style::led, n)); k.colour = fil; k.on = [&flag] { return flag; }; k.click = [&flag, &p] { flag = ! flag; p.saveSettings(); }; at (k, x, 240, w, 27); };
                option ("Tooltips", p.tooltips, 521, 84); option ("Mouse wheel", p.mouseWheel, 609, 100);

                auto* mb = new Field (root, "MPE BEND", [] { return upper (T ("Soon")); }); fields (831, 44, { P ("A4", G::a4, 1, unit ("Hz")), P ("BEND UP", G::bendUp, 1, [] (float v) { return "+" + String ((int) v); }), mb }); later (*mb);
                menu (831, 88, "Tuning", gloP (G::tuning), [] { return Groups { { T ("Built in"), { "12-TET", "Just intonation" } }, { T ("External"), { "MTS-ESP", "Load .tun or .scl" } } }; }, [] (int i) { return i < 2; });
                auto& my = own (new Key (root, Key::Style::menu, "MPE slide (Y)")); my.labelW = 112; my.value = [] { return String ("CC 74"); }; at (my, 831, 126, 365, 31); later (my);
                auto& m1 = own (new Key (root, Key::Style::led, "MPE on")); at (m1, 831, 164, 80, 27); later (m1); auto& m2 = own (new Key (root, Key::Style::led, "Pitch bend per note")); at (m2, 915, 164, 142, 27); later (m2);

                static const char* vc[] { "Pitch", "Pan", "Cutoff", "Level", "Attack", "Detune", "Warp", "Start" };
                for (int i = 0; i < 8; ++i) knob (gloP (G::vcPitch + i), vc[i], 22, env, 28 + 75 * ((float) (i % 4) + .5f), 430 + 72.0f * (float) (i / 4));
                auto& vt = own (new Key (root, Key::Style::menu, "Voice SEQ target")); auto* self = &vt; at (vt, 342, 353, 457, 29);
                vt.value = [&p] { return p.extras().voiceSeqDst < 0 ? T ("Off") : destName (p, p.extras().voiceSeqDst); };
                vt.click = [this, self, &p]
                {
                    auto idx = std::make_shared<std::vector<int>>(); auto g = destGroups (p, *idx); idx->insert (idx->begin(), -1); g.insert (g.begin(), { {}, { T ("Off") } }); const auto it = std::find (idx->begin(), idx->end(), p.extras().voiceSeqDst);
                    root.menu (*self, g, it == idx->end() ? 0 : (int) (it - idx->begin()), [&p, idx] (int i) { p.checkpoint(); p.edit ([&] (Extras& e) { e.voiceSeqDst = (*idx)[(size_t) i]; }); });
                };
                auto& bars = own (new Bars (root, 8)); bars.get = [&p] (int i) { return p.extras().voiceSeq[(size_t) i]; }; bars.set = [&p] (int i, float v) { p.edit ([&] (Extras& e) { e.voiceSeq[(size_t) i] = v; }); }; at (bars, 356, 402, 429, 222);

                auto* sw = new Field (root, "SWING", [] { return upper (T ("Soon")); });
                fields (831, 356, { P ("TRANSPOSE", G::kbTrans), sw, P ("VEL CURVE", G::kbVel) }); later (*sw);
                menu (831, 400, "Key and scale", gloP (G::kbKey), [] { return scaleGroups(); });
                auto& ap = own (new Key (root, Key::Style::menu, "Scale applies to")); ap.labelW = 112; ap.value = [] { return String ("Input"); }; at (ap, 831, 438, 365, 31); later (ap);
                menu (831, 476, "Velocity curve", gloP (G::kbCurve));
            }
        };

        //==============================================================================
        struct Browser : Page
        {
            struct List : Live
            {
                List (Root& r, Browser& b) : Live (r), browser (b) {}
                static constexpr float rowH = 25;
                static float col (int i)                      { static const float x[] { 8, 38, 116, 300, 392, 524 }; return x[i]; }
                void paint (Graphics& g) override
                {
                    const auto& bank = proc.presets(); const auto clip = g.getClipBounds();
                    for (size_t i = 0; i < browser.found.size(); ++i)
                    {
                        const float y = rowH * (float) i; if (y + rowH < (float) clip.getY() || y > (float) clip.getBottom()) continue;
                        const auto& p = bank[(size_t) browser.found[i]]; const bool sel = browser.found[i] == browser.sel; const Rect r (0, y, 596, 24);
                        if (sel) { g.setGradientFill (juce::ColourGradient (Colour (0xff2a2d33), 0, y, Colour (0xff17191c), 0, y + 25, false)); g.fillRoundedRectangle (r, 3); } else if (hot == (int) i) { g.setColour (juce::Colours::white.withAlpha (.28f)); g.fillRoundedRectangle (r, 3); }
                        const Colour c = sel ? Colour (0xfff2f3f5) : ink, s = sel ? Colour (0xffb8bdc4) : dim;
                        Path star; star.addStar ({ col (0) + 7, y + 12.5f }, 5, 3, 6.6f); g.setColour (proc.isFavourite (p.code) ? env : sel ? Colour (0xff5a5f66) : Colour (0xff9aa0a8)); g.fillPath (star);
                        const auto cell = [&] (int k, float w) { return Rect (col (k), y, w, 24); };
                        look::text (g, p.code, cell (1, 80), mono (11), c); look::text (g, p.name, cell (2, 180), font (12.5f), c); look::text (g, p.category, cell (3, 92), font (11.5f, medium), c); look::text (g, p.tags.joinIntoString (", "), cell (4, 130), font (11, medium), s);
                        const int n = proc.rating (p); for (int k = 0; k < 5; ++k) { g.setColour (k < n ? ledOn : sel ? Colour (0xff3a3f46) : ink.withAlpha (.25f)); g.fillEllipse (col (5) + 13.0f * (float) k, y + 7.5f, 10, 10); }
                    }
                }
                void mouseMove (const MouseEvent& e) override { const int r = (int) (e.position.y / rowH); if (r != hot) { hot = r; repaint(); } }
                void mouseDown (const MouseEvent& e) override
                {
                    const int r = (int) (e.position.y / rowH); if (r < 0 || r >= (int) browser.found.size()) return;
                    const int i = browser.found[(size_t) r]; const auto code = proc.presets()[(size_t) i].code; const float x = e.position.x;
                    if (x < col (1)) proc.setFavourite (code, ! proc.isFavourite (code));
                    else if (x >= col (5) - 3) proc.setRating (code, juce::jlimit (1, 5, 1 + (int) ((x - col (5)) / 13)));
                    else { browser.sel = i; if (browser.autoPlay) browser.load(); }
                    browser.refresh();
                }
                void mouseDoubleClick (const MouseEvent& e) override { if (e.position.x >= col (1) && e.position.x < col (5) - 3) browser.load(); }
                Browser& browser; int hot = -1;
            };

            explicit Browser (Root& r) : Page (r), list (r, *this)
            {
                sel = juce::jmax (0, r.proc.currentPreset()); category = T ("All presets");
                back.draw = [this] (Graphics& g)
                {
                    panel (g, { 0, 0, 1224, 656 }, Metal::silver); plate (g, { 16, 14, 250, 628 }, T ("Preset browser"), red, { 20, 100 }); plate (g, { 278, 14, 618, 628 }, {}, red, { 260, 30 }); plate (g, { 908, 14, 300, 628 }, T ("Selected"), red, { 90, 220 });
                    look::screen (g, { 30, 46, 222, 30 }); g.setColour (trace.withAlpha (.55f)); g.drawEllipse (38, 54, 9, 9, 1.5f); g.drawLine (46, 62, 50, 66, 1.5f);
                    engraved (g, T ("Folders"), { 26, 84, 200, 12 }, 9, dim); engraved (g, T ("Tags"), { 26, 432, 200, 12 }, 9, dim);
                    static const char* h[] { "Fav", "Code", "Name", "Category", "Tags", "Rating" }; for (int i = 0; i < 6; ++i) engraved (g, T (h[i]), { 288 + List::col (i), 42, 100, 13 }, 8.5f, dim);
                    look::screen (g, { 924, 46, 268, 74 });
                    engraved (g, T ("Hybridize") + dot + T ("mix two presets into a new one"), { 920, 262, 280, 12 }, 9, dim); engraved (g, T ("Save the current sound"), { 920, 382, 280, 12 }, 9, dim);
                    look::screen (g, { 924, 402, 268, 28 }); look::screen (g, { 924, 480, 268, 28 }); engraved (g, T ("Preset packs"), { 26, 562, 200, 12 }, 9, dim);
                };
                view.setViewedComponent (&list, false); addAndMakeVisible (view);
                for (auto* e : { &search, &name, &text })
                {
                    addAndMakeVisible (e); e->setFont (mono (13)); e->setColour (juce::TextEditor::backgroundColourId, juce::Colours::transparentBlack); e->setColour (juce::TextEditor::outlineColourId, juce::Colours::transparentBlack); e->setColour (juce::TextEditor::focusedOutlineColourId, juce::Colours::transparentBlack);
                    e->setColour (juce::TextEditor::textColourId, digit); e->setColour (juce::CaretComponent::caretColourId, digit); e->setColour (juce::TextEditor::highlightColourId, digit.withAlpha (.3f)); e->applyColourToAllText (digit); e->setIndents (2, 6);
                    e->onEscapeKey = [this] { root.showBrowser (false); };
                }
                search.setTextToShowWhenEmpty (T ("Search name, category or tag"), digit.withAlpha (.5f)); search.onTextChange = [this] { refresh(); };
                name.setTextToShowWhenEmpty (T ("Name"), digit.withAlpha (.5f)); name.onReturnKey = [this] { save(); };
                text.setTextToShowWhenEmpty (T ("Description"), digit.withAlpha (.5f)); text.setInputRestrictions (300); text.onReturnKey = [this] { save(); };
                fill();
            }
            ~Browser() override                               { view.setViewedComponent (nullptr, false); }
            const PresetInfo& selected() const                { return root.proc.presets()[(size_t) juce::jlimit (0, (int) root.proc.presets().size() - 1, sel)]; }
            bool inFolder (const PresetInfo& p, const String& f) const { return f == T ("All presets") || (f == T ("Favorites") ? root.proc.isFavourite (p.code) : f == T ("User") ? p.user : p.category == f); }
            bool inPack (const PresetInfo& p) const           { const auto& f = root.packFilter; return f.isEmpty() || (f == "-" ? p.pack.isEmpty() && ! p.user : p.pack == f); }
            const PackInfo* pack() const                      { for (auto& k : root.proc.packs()) if (k.id == root.packFilter) return &k; return nullptr; }
            String packText (const String& id) const          { if (id.isEmpty()) return T ("All"); if (id == "-") return T ("Built in"); for (auto& k : root.proc.packs()) if (k.id == id) return k.name; return {}; }
            /** Presets und Packs, die inzwischen dazugekommen sind; die Auswahl bleibt. */
            void rescan()
            {
                const auto a = selected(); const auto b = root.proc.presets()[(size_t) juce::jlimit (0, (int) root.proc.presets().size() - 1, other)];
                if (! root.proc.rescan()) return;
                const auto find = [this] (const PresetInfo& p) { const auto& l = root.proc.presets(); for (size_t i = 0; i < l.size(); ++i) if (l[i].name == p.name && l[i].pack == p.pack && l[i].user == p.user) return (int) i; return 0; };
                sel = find (a); other = find (b); if (root.packFilter.length() > 1 && pack() == nullptr) root.packFilter.clear();
                refresh();
            }
            /** Name, Kategorie und Beschreibung des gewählten eigenen Presets zum Weiterbearbeiten eintragen. */
            void fill()
            {
                const auto& p = selected();
                if (p.user) { name.setText (p.name, false); text.setText (p.description, false); saveCategory = p.category; filled = p.name; }
                else if (filled.isNotEmpty() && name.getText() == filled) { name.clear(); text.clear(); filled.clear(); }
            }
            void addPack()
            {
                chooser = std::make_unique<juce::FileChooser> (T ("Add preset pack"), juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Downloads"), "*.fhpack;*.zip;*.pbpreset");
                chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::canSelectMultipleItems, [r = juce::Component::SafePointer<Root> (&root)] (const juce::FileChooser& c)
                {
                    juce::StringArray f; for (auto& x : c.getResults()) f.add (x.getFullPathName());
                    if (r != nullptr && ! f.isEmpty()) juce::MessageManager::callAsync ([r, f] { if (r != nullptr) r->install (f); });   // erst danach: install baut den Browser neu
                });
            }
            void refresh()
            {
                found.clear(); const auto q = search.getText().trim();
                const auto& bank = root.proc.presets();
                for (size_t i = 0; i < bank.size(); ++i)
                {
                    const auto& p = bank[i]; bool ok = inFolder (p, category) && inPack (p) && (q.isEmpty() || (p.code + " " + p.name + " " + p.category + " " + p.packName + " " + p.tags.joinIntoString (" ")).containsIgnoreCase (q));
                    for (auto& t : tags) ok = ok && p.tags.contains (t);
                    if (ok) found.push_back ((int) i);
                }
                list.setSize (600, juce::jmax (1, (int) (List::rowH * (float) found.size()))); list.repaint(); repaint();
            }
            void load()                                       { root.proc.loadPreset (sel); fill(); }
            void save()
            {
                if (name.getText().trim().isEmpty()) { name.grabKeyboardFocus(); return; }
                juce::StringArray t (tags); const int old = root.proc.findUserPreset (name.getText()); if (old >= 0 && t.isEmpty()) t = root.proc.presets()[(size_t) old].tags;
                if (! root.proc.savePreset (name.getText(), saveCategory, t, text.getText())) { root.say (T ("Could not save the preset")); return; }
                sel = juce::jmax (0, root.proc.currentPreset()); category = T ("User"); root.packFilter.clear(); search.clear(); fill(); refresh();
            }
            struct Info : Live
            {
                Info (Root& r, Browser& x) : Live (r), b (x) {}
                void poll() override                          { if (++tick % 30 == 0) b.rescan(); const auto& p = b.selected(); const auto k = p.code + p.name + p.pack + p.description + p.tags.joinIntoString (","); if (k != shown) { shown = k; repaint(); } }
                void paint (Graphics& g) override
                {
                    const auto& p = b.selected();
                    look::text (g, p.code + dot + p.category, { 16, 14, 250, 16 }, mono (12), digit.withAlpha (.8f)); for (float a : { .25f, 1.0f }) look::text (g, p.name.toUpperCase(), { 16, 34, 256, 24 }, mono (20), digit.withAlpha (a));
                    g.setColour (ink); g.setFont (font (12.5f, medium)); g.drawFittedText (describe (p), { 4, 90, 276, 52 }, C::topLeft, 3, 1.0f);
                    look::text (g, T ("By") + " " + (p.user ? T ("you") : p.author) + (p.packName.isEmpty() ? String() : dot + p.packName) + (p.tags.isEmpty() ? String() : dot + p.tags.joinIntoString (", ")), { 4, 144, 276, 16 }, font (11.5f, medium), soft);
                }
                String describe (const PresetInfo& p) const
                {
                    if (p.user) return p.description.isEmpty() ? T ("Your own preset.") : p.description;
                    if (p.pack.isEmpty()) return T (p.description);
                    for (auto& k : proc.packs()) if (k.id == p.pack && packs::compareVersions (k.needs, JucePlugin_VersionString) > 0) return T ("This pack needs FH Oszillo {0} or newer.").replace ("{0}", k.needs);
                    return p.description;
                }
                Browser& b; String shown; int tick = 0;
            };
            void layout() override
            {
                items.clear(); auto& p = root.proc;
                search.setBounds (52, 48, 198, 27); name.setBounds (930, 403, 256, 27); text.setBounds (930, 481, 256, 27); view.setBounds (288, 58, 606, 556);
                StringArray f { T ("All presets"), T ("Favorites"), T ("User") }; f.addArray (presetCategories()); f.add ("Init");
                for (int i = 0; i < f.size(); ++i)
                {
                    const auto n = f[i]; const float ind = i < 3 ? 0.0f : 12.0f; auto& k = own (new Key (root, Key::Style::name, n)); k.pressedLook = true; k.on = [this, n] { return category == n; }; k.click = [this, n] { category = n; refresh(); };
                    k.value = [this, n] { int c = 0; for (auto& q : root.proc.presets()) c += inFolder (q, n) && inPack (q); return n + "  (" + String (c) + ")"; }; at (k, 26 + ind, 100 + 29.5f * (float) i, 230 - ind, 28);
                }
                float x = 0, y = 448;
                for (auto& t : presetTags()) { const float w = look::width (font (9, bold, .12f), upper (T (t))) + 26; if (x + w > 232) { x = 0; y += 27; } auto& k = own (new Key (root, Key::Style::led, t)); k.colour = lfo; k.on = [this, t] { return tags.contains (t); }; k.click = [this, t] { if (tags.contains (t)) tags.removeString (t); else tags.add (t); refresh(); }; at (k, 26 + x, y, w, 25); x += w + 2; }

                at (own (new OscPage::Head (root, [this] { return category + (tags.isEmpty() ? String() : dot + tags.joinIntoString (" + ")) + dot + T ("{0} found").replace ("{0}", String ((int) found.size())); }, red)), 289, 18, 560, 20);
                at (own (new Info (root, *this)), 920, 46, 284, 164);
                auto& pk = own (new Key (root, Key::Style::menu, "Pack")); auto* pks = &pk; pk.value = [this] { return packText (root.packFilter); }; at (pk, 26, 577, 230, 28);
                pk.click = [this, pks]
                {
                    auto ids = std::make_shared<StringArray> (StringArray { "", "-" }); for (auto& k : root.proc.packs()) ids->add (k.id);
                    StringArray t; for (auto& id : *ids) { int c = 0; for (auto& q : root.proc.presets()) c += id.isEmpty() || (id == "-" ? q.pack.isEmpty() && ! q.user : q.pack == id); t.add (packText (id) + "  (" + String (c) + ")"); }
                    root.menu (*pks, { { {}, t } }, ids->indexOf (root.packFilter), [this, ids] (int i) { root.packFilter = (*ids)[i]; category = T ("All presets"); refresh(); });
                };
                auto& ad = own (new Key (root, Key::Style::plain, "Add pack")); ad.setTooltip (T ("Or drop the .fhpack file onto the window")); ad.click = [this] { addPack(); }; at (ad, 26, 607, 140, 28);
                auto& rm = own (new Key (root, Key::Style::plain, "Remove")); rm.setTooltip (T ("Moves the chosen pack to the recycle bin")); rm.value = [this, &rm] { rm.setEnabled (pack() != nullptr); return T ("Remove"); }; at (rm, 168, 607, 88, 28);
                rm.click = [this] { if (pack() == nullptr) return; const auto id = root.packFilter; const auto n = pack()->name; root.packFilter.clear(); const bool ok = root.proc.removePack (id); root.say ((ok ? T ("Removed: {0}") : T ("Could not remove: {0}")).replace ("{0}", n)); sel = juce::jmax (0, root.proc.currentPreset()); other = 0; refresh(); };

                auto& close = own (new Key (root, Key::Style::plain, "Close")); close.px = 10.5f; close.click = [this] { root.showBrowser (false); }; at (close, 1140, 17, 62, 24);
                auto& lo = own (new Key (root, Key::Style::plain, "Load preset")); lo.px = 12.5f; lo.click = [this] { load(); }; at (lo, 920, 218, 104, 31);
                auto& au = own (new Key (root, Key::Style::led, "Auto-load")); au.colour = lfo; au.on = [this] { return autoPlay; }; au.click = [this] { autoPlay = ! autoPlay; }; at (au, 1028, 220, 92, 27);
                auto& de = own (new Key (root, Key::Style::plain, "Delete")); de.setTooltip (T ("Moves your own preset to the recycle bin")); de.click = [this] { if (selected().user && root.proc.deletePreset (sel)) { sel = 0; refresh(); } }; de.setEnabled (true); at (de, 1130, 218, 66, 31); de.value = [this, &de] { de.setEnabled (selected().user); return T ("Delete"); };
                auto& mw = own (new Key (root, Key::Style::menu, "Mix with")); auto* self = &mw; at (mw, 920, 278, 276, 31); mw.value = [this] { const auto& b = root.proc.presets(); return b[(size_t) juce::jlimit (0, (int) b.size() - 1, other)].name; };
                mw.click = [this, self]
                {
                    auto idx = std::make_shared<std::vector<int>>(); const auto g = presetGroups (root.proc, false, *idx);
                    const auto it = std::find (idx->begin(), idx->end(), other); const int cur = it == idx->end() ? -1 : (int) (it - idx->begin());
                    root.menu (*self, g, cur, [this, idx] (int i) { other = (*idx)[(size_t) i]; });
                };
                auto& am = own (new Field (root, "AMOUNT", [this] { return String (juce::roundToInt (amount * 100)) + "%"; })); am.get = [this] { return amount; }; am.set = [this] (float v) { amount = v; }; am.step = .05f; am.def = .5f; am.undoable = false; at (am, 920, 312, 90, 38);
                auto& mk = own (new Key (root, Key::Style::plain, "Create hybrid")); mk.px = 12.5f; mk.click = [this] { const int i = root.proc.makeHybrid (sel, other, amount); if (i >= 0) { sel = i; category = T ("User"); root.packFilter.clear(); fill(); refresh(); } }; at (mk, 1016, 321, 180, 31);
                auto& sc = own (new Key (root, Key::Style::menu, "Category")); auto* ss = &sc; sc.value = [this] { return saveCategory; }; sc.click = [this, ss] { root.menu (*ss, { { {}, presetCategories() } }, presetCategories().indexOf (saveCategory), [this] (int i) { saveCategory = presetCategories()[i]; }); }; at (sc, 920, 438, 160, 31);
                auto& sv = own (new Key (root, Key::Style::plain, "Save preset")); sv.px = 12.5f; sv.setTooltip (T ("The lit tags on the left are saved with it")); sv.click = [this] { save(); }; at (sv, 1084, 438, 112, 31);
                sv.value = [this] { return root.proc.findUserPreset (name.getText()) >= 0 ? T ("Replace") : T ("Save preset"); };
                auto& of = own (new Key (root, Key::Style::plain, "Open preset folder")); of.setTooltip (T ("Your presets are files you can copy, share or put into a pack")); of.click = [] { auto f = Processor::userFolder(); f.createDirectory(); f.startAsProcess(); }; at (of, 920, 518, 276, 31);
                at (own (new MixPage::Sub (root, [this, &p] { if (const auto m = root.message(); m.isNotEmpty()) return m; int u = 0, fv = 0; for (auto& q : p.presets()) { u += q.user; fv += p.isFavourite (q.code); } return T ("{0} presets, {1} favorites, {2} of your own").replace ("{0}", String ((int) p.presets().size())).replace ("{1}", String (fv)).replace ("{2}", String (u)); })), 920, 614, 276, 16);
                if (list.getHeight() <= 1) refresh();
            }
            List list; Scroll view; juce::TextEditor search, name, text; std::unique_ptr<juce::FileChooser> chooser;
            String category, saveCategory { "Pads" }, filled; StringArray tags; std::vector<int> found; int sel = 0, other = 15; bool autoPlay = true; float amount = .5f;
        };
    }

    std::unique_ptr<Page> makeOscPage (Root& r)              { return std::make_unique<OscPage> (r); }
    std::unique_ptr<Page> makeMixPage (Root& r)              { return std::make_unique<MixPage> (r); }
    std::unique_ptr<Page> makeFxPage (Root& r)               { return std::make_unique<FxPage> (r); }
    std::unique_ptr<Page> makeModPage (Root& r)              { return std::make_unique<ModPage> (r); }
    std::unique_ptr<Page> makeArpPage (Root& r)              { return std::make_unique<ArpPage> (r); }
    std::unique_ptr<Page> makeGlobalPage (Root& r)           { return std::make_unique<GlobalPage> (r); }
    std::unique_ptr<Page> makeBrowser (Root& r)              { return std::make_unique<Browser> (r); }
}
