#pragma once

// FH Oszillo - Aussehen: Farben, Schriften, Metall, Bildschirme, Regler. Maße wie im Entwurf (design/Main.dc.html, 1280 x 800).

#include <juce_gui_basics/juce_gui_basics.h>
#include "PbI18n.h"

namespace oz::look
{
    using juce::Colour;
    using juce::Graphics;
    using juce::String;
    using juce::StringArray;
    using Rect = juce::Rectangle<float>;

    const Colour red { 0xffc2321f }, osc { 0xffd93a2b }, fil { 0xffe8892a }, env { 0xffe9b23a }, lfo { 0xff2bb3a3 }, digit { 0xffff6a55 }, ledOn { 0xffff4a36 },
                 ledOff { 0xff7a7f86 }, ledDead { 0xff5a3530 }, ink { 0xff1e2126 }, soft { 0xff2e3238 }, dim { 0xff3a3e45 }, trace { 0xfffff1e6 }, silverText { 0xffc9cdd2 };

    enum Weight { medium, semi, bold, extra };
    /** Beschriftung (Barlow), px = Schriftgröße wie in CSS, spacing in em. */
    juce::Font font (float px, Weight = bold, float spacing = 0.0f);
    juce::Font mono (float px);
    float width (const juce::Font&, const String&);
    /** Großbuchstaben auch für Umlaute (String::toUpperCase kann nur ASCII). */
    String upper (const String&);

    void text (Graphics&, const String&, Rect, const juce::Font&, Colour, juce::Justification = juce::Justification::centredLeft);
    /** Gravierte Beschriftung: Großbuchstaben, gesperrt, mit heller (hell = true) oder dunkler Kante. */
    void engraved (Graphics&, const String&, Rect, float px, Colour, juce::Justification = juce::Justification::centredLeft, float spacing = 0.12f, bool light = true);

    enum class Metal { silver, steel, dark, red, plate };
    void metal (Graphics&, Rect, float radius, Metal, juce::Point<int> offset);
    void panel (Graphics&, Rect, Metal, juce::Point<int> offset = {});       // große Alu-Platte mit vier Schrauben
    void plate (Graphics&, Rect, const String& title, Colour accent, juce::Point<int> offset = {}, bool redPlate = false);
    void title (Graphics&, juce::Point<float> topLeft, const String&, Colour accent, bool light);
    void cheek (Graphics&, Rect, bool left);
    void key (Graphics&, Rect, bool on, bool hover = false, float radius = 3.0f);
    void screen (Graphics&, Rect);                                            // Rahmen und schwarze Fläche
    void glass (Graphics&, Rect);                                             // Spiegelung darüber
    void digits (Graphics&, Rect);                                            // LED-Ziffernfeld
    void led (Graphics&, juce::Point<float>, float diameter, Colour, bool on);
    void glow (Graphics&, const juce::Path&, Colour, float thickness);
    void arrow (Graphics&, juce::Point<float> centre, float size, int direction, Colour);   // 0 unten, 1 rechts, 2 oben, 3 links

    enum class Face { black, red, alu };
    /** Regler um centre; size = Durchmesser. modFrom/modTo: zusätzlicher Bogen (Modulation), live < 0 = kein Punkt. */
    void knob (Graphics&, juce::Point<float> centre, float size, float value, Colour ring, Face, bool hover, float modTo = -1.0f, Colour modColour = {}, float live = -1.0f);
}

namespace oz { inline juce::String T (const juce::String& s) { return pb::tr (s); } }
