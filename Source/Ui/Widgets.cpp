#include "Editor.h"

namespace oz
{
    using namespace look;
    using juce::MouseEvent;
    using C = juce::Justification;

    Live::Live (Root& r) : root (r), proc (r.proc) {}

    //==============================================================================
    Knob::Knob (Root& r, int p, const String& l, float s, Colour c, Face f) : Live (r), param (p), label (l), size (s), ring (c), face (f)
    {
        setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
        setRepaintsOnMouseActivity (false);
    }
    void Knob::setParam (int p, const String& l)             { if (p != param || l != label) { param = p; label = l; shownValue = -1; repaint(); } }
    void Knob::centreOn (float cx, float top)                { setBounds (Rect (cx - boxW() * .5f - 4, top, boxW() + 8, boxH()).toNearestInt()); }

    int Knob::firstMod() const
    {
        const auto& m = proc.extras().mods;
        for (size_t i = 0; i < m.size(); ++i) if (m[i].dst == param && m[i].on) return (int) i;
        return -1;
    }

    void Knob::poll()
    {
        const float v = proc.value (param);
        const auto t = format ? format (v) : valueText (param, v);
        if (v == shownValue && t == shown && shownVersion == proc.version()) return;
        shownValue = v; shown = t; shownVersion = proc.version(); repaint();
    }

    void Knob::paint (juce::Graphics& g)
    {
        const float w = (float) getWidth(), cx = w * .5f, cy = 11 + (size + 16) * .5f;
        const Colour ink = light ? Colour (0xffeceef1) : Colour (0xff23262b);
        const float v = juce::jlimit (0.0f, 1.0f, shownValue < 0 ? proc.value (param) : shownValue);
        float modTo = -1; Colour mc;
        if (const int m = firstMod(); m >= 0) { const auto& q = proc.extras().mods[(size_t) m]; modTo = juce::jlimit (0.0f, 1.0f, v + q.amount); mc = Colour (sourceColour (q.src)); }
        const Colour rc = ringFn ? ringFn() : ring;
        if (target) { g.setColour (Colour (0xff2bb3a3).withAlpha (.3f)); g.fillEllipse (Rect (size + 22, size + 22).withCentre ({ cx, cy })); }
        engraved (g, plainLabel ? label : T (label), { 0, 0, w, 12 }, 9.5f, ink, C::centred, .08f, ! light);
        look::knob (g, { cx, cy }, size, v, rc, face, hover || dragging, modTo, mc);
        text (g, shown.isEmpty() ? (format ? format (v) : valueText (param, v)) : shown, { 0, 11 + size + 14, w, 12 }, font (10.5f, semi), ink, C::centred);
    }

    void Knob::mouseDown (const MouseEvent& e)
    {
        if (e.mods.isPopupMenu())
        {
            StringArray items { T ("Reset to default") }; std::vector<int> slots;
            const auto& m = proc.extras().mods;
            for (size_t i = 0; i < m.size(); ++i) if (m[i].dst == param) { items.add (T ("Remove modulation") + ": " + sourceName (m[i].src)); slots.push_back ((int) i); }
            juce::Component::SafePointer<Knob> self (this);
            root.menu (*this, { { {}, items } }, -1, [self, slots] (int i)
            {
                if (self == nullptr) return;
                self->proc.checkpoint();
                if (i == 0) self->proc.set (self->param, defs()[(size_t) self->param].def);
                else self->proc.edit ([&] (Extras& x) { const int s = slots[(size_t) i - 1]; if (s < (int) x.mods.size()) x.mods.erase (x.mods.begin() + s); });
            });
            return;
        }
        proc.checkpoint();
        startY = e.position.y; amount = (e.mods.isCtrlDown() || e.mods.isAltDown()) && firstMod() >= 0;
        start = amount ? proc.extras().mods[(size_t) firstMod()].amount : proc.value (param);
        dragging = true;
        if (! amount) proc.param (param).beginChangeGesture();
    }
    void Knob::mouseDrag (const MouseEvent& e)
    {
        if (! dragging) return;
        const float d = (startY - e.position.y) / (e.mods.isShiftDown() ? 900.0f : 160.0f);
        if (amount)
        {
            const int m = firstMod(); if (m < 0) return;
            const float a = juce::jlimit (-1.0f, 1.0f, start + d * 2.0f);
            proc.edit ([&] (Extras& x) { x.mods[(size_t) m].amount = std::round (a * 1000.0f) / 1000.0f; });
        }
        else proc.set (param, juce::jlimit (0.0f, 1.0f, start + d));
        poll();
    }
    void Knob::mouseUp (const MouseEvent&)
    {
        if (dragging && ! amount) proc.param (param).endChangeGesture();
        dragging = false; repaint();
    }
    void Knob::mouseDoubleClick (const MouseEvent& e)
    {
        if (e.mods.isPopupMenu()) return;
        proc.checkpoint(); proc.set (param, defs()[(size_t) param].def); poll();
    }
    void Knob::mouseWheelMove (const MouseEvent& e, const juce::MouseWheelDetails& w)
    {
        if (! proc.mouseWheel || w.isInertial) return;
        const double now = juce::Time::getMillisecondCounterHiRes();
        if (now - lastWheel > 600) proc.checkpoint();
        lastWheel = now;
        proc.set (param, juce::jlimit (0.0f, 1.0f, proc.value (param) + (w.isReversed ? -w.deltaY : w.deltaY) * (e.mods.isShiftDown() ? .02f : .1f)));
        poll();
    }

    //==============================================================================
    Field::Field (Root& r, const String& l, std::function<String()> t) : Live (r), label (l), text (std::move (t))
    {
        setMouseCursor (juce::MouseCursor::UpDownResizeCursor); setTooltip (T ("Drag up or down, double-click resets"));
    }
    Field::Field (Root& r, const String& l, int p, float s, std::function<String (float)> f) : Field (r, l, nullptr)
    {
        param = p; step = s;
        const auto& d = defs()[(size_t) p]; lo = d.lo; hi = d.hi; def = d.def;
        text = [this, f] { const float v = proc.value (param); return f ? f (v) : (defs()[(size_t) param].lo < 0 && v > 0 ? "+" : "") + String (juce::roundToInt (v)); };
        get = [this] { return proc.value (param); };
        set = [this] (float v) { proc.set (param, v); };
    }
    void Field::poll()                                       { const auto t = text(); if (t != shown) { shown = t; repaint(); } }
    void Field::paint (juce::Graphics& g)
    {
        const auto r = getLocalBounds().toFloat();
        const float h = 22;
        if (labelled) engraved (g, T (label), { 0, 0, r.getWidth(), 11 }, 9, light ? Colour (0xffeceef1) : soft, C::centred, .1f, ! light);
        const Rect d (0, r.getHeight() - h - 1, r.getWidth(), h);
        digits (g, d);
        const auto t = shown.isEmpty() ? text() : shown;
        const auto f = mono (juce::jmin (13.0f, 13.0f * (d.getWidth() - 4) / juce::jmax (1.0f, look::width (mono (13), t))));
        for (float a : { .25f, 1.0f }) look::text (g, t, left ? d.withTrimmedLeft (10) : d, f, (hover ? digit.brighter (.3f) : digit).withAlpha (a), left ? C::centredLeft : C::centred);
    }
    void Field::mouseDown (const MouseEvent& e)
    {
        if (! get) return;
        if (undoable) proc.checkpoint();
        start = get(); startY = e.position.y;
        if (param >= 0) proc.param (param).beginChangeGesture();
    }
    void Field::mouseDrag (const MouseEvent& e)              { if (get) { set (juce::jlimit (lo, hi, start + step * (float) juce::roundToInt ((startY - e.position.y) / 7.0f))); poll(); } }
    void Field::mouseUp (const MouseEvent&)                  { if (get && param >= 0) proc.param (param).endChangeGesture(); }
    void Field::mouseDoubleClick (const MouseEvent&)         { if (get) { set (def); poll(); } }

    //==============================================================================
    Key::Key (Root& r, Style s, const String& l) : Live (r), style (s), label (l) {}

    void Key::poll()
    {
        const auto s = (value ? value() : String()) + "|" + (on && on() ? "1" : "0") + (sub ? sub() : String()) + (isEnabled() ? "" : "x");
        if (s != state) { state = s; repaint(); }
    }
    void Key::paint (juce::Graphics& g)
    {
        const auto r = getLocalBounds().toFloat().reduced (1, 0).withTrimmedTop (1).withTrimmedBottom (2);
        const bool lit = on && on();
        g.setOpacity (1);
        look::key (g, r, lit && pressedLook, hover && isEnabled());
        const Colour tone = isEnabled() ? ink : ink.withAlpha (.42f), small = isEnabled() ? dim : dim.withAlpha (.42f);
        const float cy = r.getCentreY();
        switch (style)
        {
            case Style::tab:
                led (g, { r.getCentreX(), r.getY() + 9 }, 8, ledOn, lit);
                engraved (g, T (label), { r.getX(), r.getY() + 15, r.getWidth(), 14 }, 10.5f, tone, C::centred);
                break;
            case Style::led:
            {
                const auto t = upper (value ? value() : T (label)); const auto f = font (px, bold, .12f);
                const float d = px < 9 ? 5.0f : 6.0f, tw = look::width (f, t), total = d + 5 + tw + (chevron ? 9 : 0); float x = r.getCentreX() - total * .5f;
                led (g, { x + d * .5f, cy }, d, colour, lit || ledAlways); x += d + 5;
                look::text (g, t, { x, r.getY(), tw + 4, r.getHeight() }, f, tone);
                if (chevron) arrow (g, { x + tw + 5, cy }, 6, 0, small);
                break;
            }
            case Style::menu:
            {
                const float pad = r.getHeight() > 26 ? 10.0f : 8.0f; const auto lf = font (r.getHeight() > 26 ? 9.0f : 8.8f, bold, .12f);
                const auto l = upper (T (label)); const float lw = labelW > 0 ? labelW : look::width (lf, l);
                look::text (g, l, { r.getX() + pad, r.getY(), lw + 2, r.getHeight() }, lf, small);
                look::text (g, value ? value() : String(), { r.getX() + pad + lw + 7, r.getY(), r.getWidth() - pad - lw - 24, r.getHeight() }, font (r.getHeight() > 24 ? 13.0f : 12.0f), tone);
                if (isEnabled()) arrow (g, { r.getRight() - 11, cy }, 7, 0, small);
                else look::text (g, upper (T ("Soon")), r.withTrimmedRight (9), font (9, bold, .12f), dim, C::centredRight);
                break;
            }
            case Style::name:
            {
                const auto t = value ? value() : T (label); float x = r.getX() + 8;
                if (on && ! pressedLook) { led (g, { x + 4, cy }, 8, colour, lit); x += 14; }
                if (sub) { look::text (g, t, { x, r.getY() + 2, r.getRight() - x - 4, 14 }, font (12.5f), tone); engraved (g, sub(), { x, r.getY() + 15, r.getRight() - x - 4, 11 }, 8.5f, small); }
                else look::text (g, t, { x, r.getY(), r.getRight() - x - 4, r.getHeight() }, font (px < 10 ? 12.0f : px), tone);
                break;
            }
            case Style::plain:
                if (indent > 0) { engraved (g, label, r.withTrimmedLeft (indent), 9, tone); if (chevron) arrow (g, { r.getRight() - 8, cy }, 6, 0, small); }
                else look::text (g, value ? value() : T (label), r, font (px < 10 ? 12.0f : px), tone, just);
                break;
        }
    }
    void Key::mouseDown (const MouseEvent&)                  { if (isEnabled() && (chevron || style == Style::menu) && click) click(); }
    void Key::mouseUp (const MouseEvent& e)                  { if (isEnabled() && ! chevron && style != Style::menu && click && getLocalBounds().contains (e.getPosition())) { auto f = click; f(); } }

    std::unique_ptr<Key> paramMenu (Root& root, const String& label, int param, std::function<Groups()> groups, std::function<bool (int)> enabled)
    {
        auto k = std::make_unique<Key> (root, Key::Style::menu, label); auto* self = k.get(); auto& p = root.proc;
        k->value = [&p, param] { return T (defs()[(size_t) param].choices[(int) p.value (param)]); };
        k->click = [self, &p, &root, param, groups, enabled]
        {
            Groups g = groups ? groups() : Groups { { {}, defs()[(size_t) param].choices } };
            root.menu (*self, std::move (g), (int) p.value (param), [&p, param] (int i) { p.checkpoint(); p.set (param, (float) i); }, enabled);
        };
        return k;
    }
    std::unique_ptr<Key> paramToggle (Root& root, const String& label, int param, Colour c)
    {
        auto k = std::make_unique<Key> (root, Key::Style::led, label); auto& p = root.proc;
        k->colour = c;
        k->on = [&p, param] { return p.value (param) > 0.5f; };
        k->click = [&p, param] { p.checkpoint(); p.set (param, p.value (param) > 0.5f ? 0.0f : 1.0f); };
        return k;
    }

    //==============================================================================
    void Fader::poll()
    {
        const float v = proc.value (param), m = proc.ui().meter[(size_t) meter].load();
        const float show = m < 1e-4f ? 0.0f : juce::jlimit (0.0f, 1.0f, .75f * std::pow (m, 1.0f / 3.2f));
        if (v != shownV || std::abs (show - shownM) > .002f) { shownV = v; shownM = show; repaint(); }
    }
    void Fader::paint (juce::Graphics& g)
    {
        const float h = (float) getHeight(), cx = (float) getWidth() * .5f;
        const Rect m (cx - 22, 0, 6, h - 2), t (cx + 5, 4, 4, h - 10);
        g.setColour (juce::Colours::white.withAlpha (.5f)); g.fillRoundedRectangle (m.translated (0, 1), 2); g.fillRoundedRectangle (t.translated (0, 1), 2);
        g.setColour (Colour (0xff0b0c0e)); g.fillRoundedRectangle (m, 2); g.fillRoundedRectangle (t, 2);
        if (shownM > .005f)
        {
            juce::ColourGradient q (lfo, 0, m.getBottom(), osc, 0, m.getY(), false); q.addColour (.72, env);
            g.setGradientFill (q); g.fillRoundedRectangle (m.withTop (m.getBottom() - m.getHeight() * shownM), 2);
        }
        const float y = h * (.04f + (1 - proc.value (param)) * .92f);
        const Rect k = Rect (30, 16).withCentre ({ cx + 7, y });
        for (int i = 3; i > 0; --i) { g.setColour (juce::Colours::black.withAlpha (.14f)); g.fillRoundedRectangle (k.expanded ((float) i * .8f).translated (0, 2.5f), 4); }
        juce::ColourGradient q (Colour (0xfff4f5f7), 0, k.getY(), Colour (0xff8d939b), 0, k.getBottom(), false);
        q.addColour (.44, Colour (0xffa9aeb5)); q.addColour (.48, Colour (0xff2a2d33)); q.addColour (.52, Colour (0xff2a2d33)); q.addColour (.56, Colour (0xffc9cdd2));
        g.setGradientFill (q); g.fillRoundedRectangle (k, 3); g.setColour (Colour (0xff3a3f46)); g.drawRoundedRectangle (k.reduced (.5f), 3, 1);
    }
    void Fader::mouseDown (const MouseEvent& e)              { proc.checkpoint(); mouseDrag (e); }
    void Fader::mouseDrag (const MouseEvent& e)              { proc.set (param, juce::jlimit (0.0f, 1.0f, 1 - (e.position.y / (float) getHeight() - .04f) / .92f)); poll(); }
    void Fader::mouseDoubleClick (const MouseEvent&)         { proc.set (param, .75f); poll(); }

    //==============================================================================
    void Bars::paint (juce::Graphics& g)
    {
        const float w = ((float) getWidth() - 6.0f * (float) (n - 1)) / (float) n, h = (float) getHeight() - 16;
        for (int i = 0; i < n; ++i)
        {
            const Rect lane ((float) i * (w + 6), 0, w, h);
            g.setColour (trace.withAlpha (.05f)); g.fillRoundedRectangle (lane, 2);
            const float v = get (i); const auto b = lane.reduced (2, 0).withTop (lane.getBottom() - h * v);
            g.setColour (env.withAlpha (.18f)); g.fillRoundedRectangle (b.expanded (2.5f), 4);
            g.setGradientFill (juce::ColourGradient (env, 0, b.getY(), Colour (0xff8e5f12), 0, b.getBottom(), false)); g.fillRoundedRectangle (b, 2);
            look::text (g, "V" + String (i + 1), { lane.getX(), h + 3, w, 12 }, mono (10), trace.withAlpha (.6f), C::centred);
        }
    }
    void Bars::mouseDown (const MouseEvent& e)               { proc.checkpoint(); mouseDrag (e); }
    void Bars::mouseDrag (const MouseEvent& e)
    {
        const int i = juce::jlimit (0, n - 1, (int) (e.position.x / (float) getWidth() * (float) n));
        set (i, juce::jlimit (0.0f, 1.0f, 1 - e.position.y / ((float) getHeight() - 16)));
    }

    //==============================================================================
    void Socket::paint (juce::Graphics& g)
    {
        const auto r = Rect (12, 12).withCentre (getLocalBounds().toFloat().getCentre());
        const Colour c = ring ? ring() : Colour (0xffbfc4ca);
        g.setColour (juce::Colours::black.withAlpha (.4f)); g.fillEllipse (r.translated (0, 1));
        g.setColour (Colour (0xff5a6068)); g.fillEllipse (r);
        g.setColour (hover ? c.brighter (.4f) : c); g.fillEllipse (r.reduced (1.3f));
        g.setColour (Colour (0xff050505)); g.fillEllipse (r.reduced (3.9f));
    }
    void Socket::mouseDown (const MouseEvent& e)             { root.cableStart (source(), e.getEventRelativeTo (&root).position); }
    void Socket::mouseDrag (const MouseEvent& e)             { root.cableMove (e.getEventRelativeTo (&root).position); }
    void Socket::mouseUp (const MouseEvent& e)               { root.cableEnd (e.getEventRelativeTo (&root).position); if (click && e.getDistanceFromDragStart() < 4) { auto f = click; f(); } }
}
