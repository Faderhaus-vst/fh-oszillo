#include "Look.h"
#include "OszilloAssets.h"

namespace oz::look
{
    namespace
    {
        // Schriften und Bilder gehören JUCE und müssen weg sein, bevor es sich abmeldet. Als gewöhnliche statische Variable
        // würden sie erst beim Entladen der DLL gelöscht: Dort legt JUCE für die Bilder noch einmal ein Grafikgerät an, und
        // Windows bleibt dabei für immer stehen (oder das Programm stürzt beim Beenden ab).
        struct Assets : juce::DeletedAtShutdown
        {
            juce::Typeface::Ptr face[4], monoFace;
            juce::Image plateTex[3], panelTex;          // Bürstung für helle, dunkle und rote Flächen

            static juce::Image overlay (const juce::Image& src, float base)
            {
                // CSS "overlay" auf einer Fläche der Helligkeit base, als Weiß/Schwarz mit Deckkraft
                juce::Image out (juce::Image::ARGB, src.getWidth(), src.getHeight(), true);
                juce::Image::BitmapData d (out, juce::Image::BitmapData::writeOnly), s (src, juce::Image::BitmapData::readOnly);
                for (int y = 0; y < out.getHeight(); ++y)
                    for (int x = 0; x < out.getWidth(); ++x)
                    {
                        const float t = 2.0f * s.getPixelColour (x, y).getBrightness() - 1.0f;
                        const float up = base >= 0.5f ? 1.0f : base / (1.0f - base), down = base >= 0.5f ? (1.0f - base) / base : 1.0f;
                        d.setPixelColour (x, y, t > 0 ? juce::Colours::white.withAlpha (t * up) : juce::Colours::black.withAlpha (-t * down));
                    }
                return out;
            }
            static Assets* current;
            ~Assets() override                      { current = nullptr; }
            Assets()
            {
                using namespace OszilloAssets;
                face[0] = juce::Typeface::createSystemTypefaceFor (BarlowSemiCondensedMedium_ttf, BarlowSemiCondensedMedium_ttfSize);
                face[1] = juce::Typeface::createSystemTypefaceFor (BarlowSemiCondensedSemiBold_ttf, BarlowSemiCondensedSemiBold_ttfSize);
                face[2] = juce::Typeface::createSystemTypefaceFor (BarlowSemiCondensedBold_ttf, BarlowSemiCondensedBold_ttfSize);
                face[3] = juce::Typeface::createSystemTypefaceFor (BarlowSemiCondensedExtraBold_ttf, BarlowSemiCondensedExtraBold_ttfSize);
                monoFace = juce::Typeface::createSystemTypefaceFor (ShareTechMonoRegular_ttf, ShareTechMonoRegular_ttfSize);
                const auto h = juce::ImageFileFormat::loadFrom (texturh_png, texturh_pngSize), v = juce::ImageFileFormat::loadFrom (texturv_png, texturv_pngSize);
                plateTex[0] = overlay (h, 0.72f); plateTex[1] = overlay (h, 0.2f); plateTex[2] = overlay (h, 0.36f); panelTex = overlay (v, 0.66f);
            }
        };
        Assets* Assets::current = nullptr;
        /** Nur im Message-Thread. Nach dem Aufräumen durch JUCE legt die nächste Instanz sie neu an. */
        const Assets& assets()                      { if (Assets::current == nullptr) Assets::current = new Assets(); return *Assets::current; }

        juce::Path rounded (Rect r, float radius)   { juce::Path p; p.addRoundedRectangle (r, radius); return p; }
        juce::ColourGradient vertical (Rect r, Colour a, Colour b) { return { a, 0, r.getY(), b, 0, r.getBottom(), false }; }
        void shadow (Graphics& g, Rect r, float radius, float blur, float dy, float alpha)
        {
            for (int i = 3; i >= 1; --i)
            {
                const float e = blur * (float) i / 3.0f;
                g.setColour (juce::Colours::black.withAlpha (alpha * 0.3f));
                g.fillRoundedRectangle (r.expanded (e * 0.5f).translated (0, dy), radius + e * 0.5f);
            }
        }
        void texture (Graphics& g, const juce::Path& p, const juce::Image& t, float w, float h, juce::Point<int> o)
        {
            g.setFillType (juce::FillType (t, juce::AffineTransform::scale (w / (float) t.getWidth(), h / (float) t.getHeight()).translated (o.toFloat())));
            g.fillPath (p);
        }
    }

    juce::Font font (float px, Weight w, float spacing)
    {
        juce::Font f (juce::FontOptions (assets().face[w]).withPointHeight (px));
        return spacing > 0 ? f.withExtraKerningFactor (spacing * px / f.getHeight()) : f;
    }
    juce::Font mono (float px)                      { return juce::Font (juce::FontOptions (assets().monoFace).withPointHeight (px)); }
    float width (const juce::Font& f, const String& s) { return juce::GlyphArrangement::getStringWidth (f, s); }

    String upper (const String& s)
    {
        auto t = s.toUpperCase();
        for (juce::juce_wchar c : { 0xe4, 0xf6, 0xfc }) t = t.replaceCharacter (c, c - 32);
        return t;
    }

    void text (Graphics& g, const String& s, Rect r, const juce::Font& f, Colour c, juce::Justification j)
    {
        g.setColour (c); g.setFont (f);
        g.drawText (s, r, j, true);
    }
    void engraved (Graphics& g, const String& s, Rect r, float px, Colour c, juce::Justification j, float spacing, bool light)
    {
        const auto f = font (px, bold, spacing); const auto t = upper (s);
        g.setFont (f);
        g.setColour (light ? juce::Colours::white.withAlpha (0.45f) : juce::Colours::black.withAlpha (0.6f));
        g.drawText (t, r.translated (0, 1), j, false);
        g.setColour (c); g.drawText (t, r, j, false);
    }

    void metal (Graphics& g, Rect r, float radius, Metal m, juce::Point<int> o)
    {
        const auto p = rounded (r, radius);
        const auto fill = [&] (Colour a, Colour b) { g.setGradientFill (vertical (r, a, b)); g.fillPath (p); };
        const auto radial = [&] (float cx, float cy, float rad, Colour c, float alpha)
        {
            juce::ColourGradient q (c.withAlpha (alpha), r.getX() + r.getWidth() * cx, r.getY() + r.getHeight() * cy, c.withAlpha (0.0f), r.getX() + r.getWidth() * cx + rad, r.getY() + r.getHeight() * cy, true);
            g.setGradientFill (q); g.fillPath (p);
        };
        const float size = juce::jmax (r.getWidth(), r.getHeight());
        const auto white = juce::Colours::white, black = juce::Colours::black;
        switch (m)
        {
            case Metal::silver: fill (Colour (0xffc4c8cd), Colour (0xffa9aeb4)); radial (.18f, 0, size * .5f, white, .28f); radial (.92f, 1, size * .4f, black, .14f); texture (g, p, assets().panelTex, 512, 512, o); break;
            case Metal::steel:  fill (Colour (0xffa3a8af), Colour (0xff8b9198)); radial (.85f, 0, size * .4f, white, .2f); radial (.05f, 1, size * .35f, black, .18f); texture (g, p, assets().panelTex, 512, 512, o + juce::Point<int> (211, 37)); break;
            case Metal::dark:   fill (Colour (0xff3a3d43), Colour (0xff25282d)); radial (.3f, 0, size * .45f, white, .1f); texture (g, p, assets().plateTex[1], 512, 256, o); break;
            case Metal::red:    fill (Colour (0xff962519), Colour (0xff5e140d)); radial (.25f, 0, size * .6f, white, .16f); texture (g, p, assets().plateTex[2], 512, 256, o + juce::Point<int> (90, 300)); break;
            case Metal::plate:
            {
                juce::ColourGradient q (Colour (0xffd6d9dd), 0, r.getY(), Colour (0xffb7bbc1), 0, r.getBottom(), false); q.addColour (0.6, Colour (0xffc5c9ce));
                g.setGradientFill (q); g.fillPath (p); radial (.3f, 0, size * .6f, white, .35f); texture (g, p, assets().plateTex[0], 512, 384, o); break;
            }
        }
    }

    static void screw (Graphics& g, juce::Point<float> c)
    {
        const Rect r (c.x - 4, c.y - 4, 8, 8);
        g.setColour (juce::Colours::black.withAlpha (0.35f)); g.fillEllipse (r.expanded (0.8f).translated (0, 0.5f));
        juce::ColourGradient q (Colour (0xfffafbfc), r.getX() + 2.8f, r.getY() + 2.4f, Colour (0xff555b63), r.getX() + 8, r.getBottom(), true); q.addColour (0.55, Colour (0xff9097a0));
        g.setGradientFill (q); g.fillEllipse (r);
        g.setColour (juce::Colours::black.withAlpha (0.6f)); g.drawLine (c.x - 2.4f, c.y - 2.4f, c.x + 2.4f, c.y + 2.4f, 1.0f); g.drawLine (c.x - 2.4f, c.y + 2.4f, c.x + 2.4f, c.y - 2.4f, 1.0f);
    }

    void panel (Graphics& g, Rect r, Metal m, juce::Point<int> o)
    {
        shadow (g, r, 3, 4, 3, 0.5f);
        g.setColour (Colour (0xff0b0c0e)); g.fillRoundedRectangle (r.expanded (1), 4);
        metal (g, r, 3, m, o);
        g.setColour (juce::Colours::white.withAlpha (m == Metal::dark ? 0.3f : 0.55f)); g.fillRect (r.getX() + 2, r.getY(), r.getWidth() - 4, 1.0f);
        g.setColour (juce::Colours::black.withAlpha (0.4f)); g.fillRect (r.getX() + 2, r.getBottom() - 1, r.getWidth() - 4, 1.0f);
        for (float x : { r.getX() + 9, r.getRight() - 9 }) for (float y : { r.getY() + 9, r.getBottom() - 9 }) screw (g, { x, y });
    }

    void title (Graphics& g, juce::Point<float> p, const String& s, Colour accent, bool light)
    {
        g.setColour (accent.withAlpha (0.35f)); g.fillRoundedRectangle (p.x - 1.5f, p.y - 1.0f, 7, 15, 2);
        g.setColour (accent); g.fillRoundedRectangle (p.x, p.y + 0.5f, 4, 12, 1);
        engraved (g, s, { p.x + 11, p.y - 1, 700, 15 }, 10.5f, light ? Colour (0xfff2f3f5) : ink, juce::Justification::centredLeft, 0.12f, ! light);
    }

    void plate (Graphics& g, Rect r, const String& t, Colour accent, juce::Point<int> o, bool isRed)
    {
        shadow (g, r, 5, 5, 2, 0.2f);
        metal (g, r, 5, isRed ? Metal::red : Metal::plate, o);
        g.setColour (juce::Colours::white.withAlpha (isRed ? 0.25f : 0.75f)); g.fillRect (r.getX() + 4, r.getY() + 1, r.getWidth() - 8, 1.0f);
        g.setColour (isRed ? Colour (0xff3e0c08) : Colour (0xff7e848c)); g.drawRoundedRectangle (r.reduced (0.5f), 5, 1);
        if (t.isNotEmpty()) title (g, { r.getX() + 12, r.getY() + 6 }, t, accent, isRed);
    }

    void cheek (Graphics& g, Rect r, bool left)
    {
        const Colour c[] { Colour (0xff4a0f0a), Colour (0xff9a2518), Colour (0xff7a1c12), Colour (0xff3e0c08) };
        juce::ColourGradient q (left ? c[0] : c[3], r.getX(), 0, left ? c[3] : c[0], r.getRight(), 0, false);
        if (left) { q.addColour (.45, c[1]); q.addColour (.75, c[2]); } else { q.addColour (.25, c[2]); q.addColour (.55, c[1]); }
        g.setGradientFill (q); g.fillRect (r);
    }

    void key (Graphics& g, Rect r, bool on, bool hover, float radius)
    {
        if (! on) shadow (g, r, radius, 2, 1.5f, 0.35f);
        const auto p = rounded (r, radius);
        if (on) g.setGradientFill (vertical (r, Colour (0xffb5bac0), Colour (0xffcdd1d6)));
        else { juce::ColourGradient q (Colour (0xffeef0f2), 0, r.getY(), Colour (0xffb7bcc2), 0, r.getBottom(), false); q.addColour (.5, Colour (0xffd3d7dc)); g.setGradientFill (q); }
        g.fillPath (p);
        if (! on) texture (g, p, assets().plateTex[0], 256, 128, {});
        if (hover) { g.setColour (juce::Colours::white.withAlpha (0.18f)); g.fillPath (p); }
        if (on) { g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (.28f), 0, r.getY(), juce::Colours::transparentBlack, 0, r.getY() + 5, false)); g.fillPath (p); }
        else { g.setColour (juce::Colours::white.withAlpha (0.8f)); g.fillRect (r.getX() + 2, r.getY() + 1, r.getWidth() - 4, 1.0f); }
        g.setColour (Colour (0xff6f757e)); g.drawRoundedRectangle (r.reduced (0.5f), radius, 1);
    }

    void screen (Graphics& g, Rect r)
    {
        g.setColour (juce::Colours::white.withAlpha (0.45f)); g.fillRoundedRectangle (r.expanded (4).translated (0, 1), 7);
        g.setColour (Colour (0xff6f757e)); g.fillRoundedRectangle (r.expanded (4), 7);
        g.setColour (Colour (0xffa3a8af)); g.fillRoundedRectangle (r.expanded (3), 6);
        g.setColour (Colour (0xff3a3f46)); g.fillRoundedRectangle (r, 4);
        g.setColour (Colour (0xff050608)); g.fillRoundedRectangle (r.reduced (1), 3.5f);
    }
    void glass (Graphics& g, Rect r)
    {
        juce::ColourGradient q (juce::Colours::white.withAlpha (.08f), r.getX(), r.getY(), juce::Colours::transparentWhite, r.getX() + r.getHeight() * 0.12f, r.getY() + r.getHeight() * 0.45f, false);
        g.setGradientFill (q); g.fillRoundedRectangle (r.reduced (1), 3.5f);
    }
    void digits (Graphics& g, Rect r)
    {
        g.setColour (juce::Colours::white.withAlpha (0.45f)); g.fillRoundedRectangle (r.translated (0, 1), 3);
        g.setGradientFill (vertical (r, Colour (0xff07080a), Colour (0xff16191e))); g.fillRoundedRectangle (r, 3);
        g.setColour (Colour (0xff4a4f56)); g.drawRoundedRectangle (r.reduced (.5f), 3, 1);
    }
    void led (Graphics& g, juce::Point<float> c, float d, Colour col, bool on)
    {
        if (on) { juce::ColourGradient q (col.withAlpha (.6f), c.x, c.y, col.withAlpha (0.0f), c.x + d * 1.25f, c.y, true); g.setGradientFill (q); g.fillEllipse (Rect (d * 2.5f, d * 2.5f).withCentre (c)); }
        g.setColour (on ? col : ledOff); g.fillEllipse (Rect (d, d).withCentre (c));
    }
    void glow (Graphics& g, const juce::Path& p, Colour c, float t)
    {
        const auto j = juce::PathStrokeType::curved; const auto e = juce::PathStrokeType::rounded;
        g.setColour (c.withMultipliedAlpha (0.13f)); g.strokePath (p, juce::PathStrokeType (t * 3.6f, j, e));
        g.setColour (c.withMultipliedAlpha (0.22f)); g.strokePath (p, juce::PathStrokeType (t * 2.0f, j, e));
        g.setColour (c); g.strokePath (p, juce::PathStrokeType (t, j, e));
    }
    void arrow (Graphics& g, juce::Point<float> c, float s, int d, Colour col)
    {
        juce::Path p; p.addTriangle (-s * .5f, -s * .3f, s * .5f, -s * .3f, 0, s * .35f);
        const float turn[] { 0, -juce::MathConstants<float>::halfPi, juce::MathConstants<float>::pi, juce::MathConstants<float>::halfPi };
        g.setColour (col); g.fillPath (p, juce::AffineTransform::rotation (turn[d & 3]).translated (c));
    }

    void knob (Graphics& g, juce::Point<float> c, float size, float v, Colour ring, Face face, bool hover, float modTo, Colour modColour, float live)
    {
        const float R = size * .5f - 1, fR = R * .74f, rr = size * .5f + 4, sw = size < 26 ? 2.5f : 3.0f;
        const float a0 = juce::degreesToRadians (-135.0f), span = juce::degreesToRadians (270.0f);
        const auto arc = [&] (float r, float from, float to, float w, Colour col)
        {
            juce::Path p; p.addCentredArc (c.x, c.y, r, r, 0, from, to, true);
            g.setColour (col); g.strokePath (p, juce::PathStrokeType (w, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        };
        const float av = a0 + span * v;
        arc (rr, a0, a0 + span, sw, Colour (0x40141a1a)); arc (rr, a0, juce::jmax (a0 + 0.01f, av), sw, ring);
        if (modTo >= 0) { const float am = a0 + span * modTo; arc (rr + 4, juce::jmin (av, am), juce::jmax (av, am) + 0.01f, 2, modColour); }
        if (live >= 0) { const auto q = c.getPointOnCircumference (rr + (modTo >= 0 ? 4.0f : 0.0f), a0 + span * live); g.setColour (juce::Colours::white); g.fillEllipse (Rect (3.6f, 3.6f).withCentre (q)); }

        for (int i = 3; i >= 1; --i) { g.setColour (Colour (0xff0a0c10).withAlpha (.17f)); g.fillEllipse (Rect (2 * R + i * 1.4f, 2 * R + i * 1.4f).withCentre (c.translated (0, size * .08f + 0.8f))); }
        const Rect body = Rect (2 * R, 2 * R).withCentre (c);
        juce::ColourGradient b (Colour (0xff5c626b), 0, body.getY(), Colour (0xff101216), 0, body.getBottom(), false); b.addColour (.5, Colour (0xff2c3037));
        g.setGradientFill (b); g.fillEllipse (body);
        juce::ColourGradient rim (Colour (0xffd0d4da), 0, body.getY(), Colour (0xff16191d), 0, body.getBottom(), false); rim.addColour (.45, Colour (0xff5b616b));
        g.setGradientFill (rim); g.drawEllipse (body, 1.2f);
        const Rect f = Rect (2 * fR, 2 * fR).withCentre (c);
        const Colour tone[3][3] { { Colour (0xff4a5059), Colour (0xff22262c), Colour (0xff16191d) }, { Colour (0xfff0705f), Colour (0xffc2321f), Colour (0xff8c1f12) }, { Colour (0xfff4f5f7), Colour (0xffc4c8ce), Colour (0xff8d939b) } };
        const auto& t = tone[(int) face];
        juce::ColourGradient q (t[0], c.x, f.getY() + f.getHeight() * .29f, t[2], c.x, f.getY() + f.getHeight() * 1.09f, true); q.addColour (.67, t[1]);
        g.setGradientFill (q); g.fillEllipse (f);
        g.setColour (juce::Colours::white.withAlpha (hover ? .34f : .14f)); g.drawEllipse (f, 1);
        g.setColour (juce::Colours::white.withAlpha (.14f)); g.fillEllipse (Rect (fR * 1.24f, fR * .64f).withCentre ({ c.x, c.y - fR * .45f }));
        g.setColour (face == Face::alu ? ink : Colour (0xfff6f7f9));
        g.drawLine (juce::Line<float> (c.getPointOnCircumference (fR * .2f, av), c.getPointOnCircumference (fR - 1.5f, av)), 2);
    }
}
