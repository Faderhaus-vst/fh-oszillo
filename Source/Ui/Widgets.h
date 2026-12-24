#pragma once

// FH Oszillo - Bedienelemente. Alle arbeiten in Entwurfs-Pixeln; Root wird als Ganzes skaliert.

#include "Look.h"
#include "../Processor.h"

namespace oz
{
    using look::Rect;
    class Root;

    /** Grundlage: kennt Processor und Root und wird 30-mal je Sekunde gefragt, ob sich etwas geändert hat. */
    struct Live : juce::Component, juce::SettableTooltipClient
    {
        explicit Live (Root&);
        virtual void poll() {}
        Root& root;
        Processor& proc;
    protected:
        bool hover = false;
        void mouseEnter (const juce::MouseEvent&) override   { hover = true; repaint(); }
        void mouseExit (const juce::MouseEvent&) override    { hover = false; repaint(); }
    };

    /** Unbewegter Hintergrund einer Seite, einmal gezeichnet und als Bild gehalten. */
    struct Back : juce::Component
    {
        std::function<void (juce::Graphics&)> draw;
        Back()                                               { setBufferedToImage (true); setInterceptsMouseClicks (false, false); }
        void paint (juce::Graphics& g) override              { if (draw) draw (g); }
    };

    /** Regler mit Beschriftung oben und Wert unten. Ziel für Modulationskabel. */
    struct Knob : Live
    {
        Knob (Root&, int param, const juce::String& label, float size, juce::Colour ring, look::Face = look::Face::black);
        void setParam (int p, const juce::String& newLabel);
        void centreOn (float cx, float top);                 // top = Oberkante der Beschriftung
        float boxW() const                                   { return size < 20 ? size + 26 : juce::jmax (size + 24, 48.0f); }
        float boxH() const                                   { return size + 16 + 23; }
        void paint (juce::Graphics&) override;
        void poll() override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseDoubleClick (const juce::MouseEvent&) override;
        void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
        int firstMod() const;                                // Platz der ersten Modulation auf diesen Regler, -1 = keine

        int param; juce::String label; float size; juce::Colour ring; look::Face face;
        bool light = false, plainLabel = false, target = false;                  // target: Kabel schwebt darüber
        std::function<juce::String (float)> format;
        std::function<juce::Colour()> ringFn;
    private:
        juce::String shown; float shownValue = -1, start = 0, startY = 0; int shownVersion = -1; bool amount = false, dragging = false; double lastWheel = 0;
    };

    /** LED-Ziffernfeld: senkrecht ziehen, Doppelklick = Standard. */
    struct Field : Live
    {
        Field (Root&, const juce::String& label, std::function<juce::String()> text);
        /** Feld für einen Parameter; step in Einheit des Parameters. */
        Field (Root&, const juce::String& label, int param, float step = 1.0f, std::function<juce::String (float)> format = {});
        void paint (juce::Graphics&) override;
        void poll() override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseDoubleClick (const juce::MouseEvent&) override;

        juce::String label;
        std::function<juce::String()> text;
        std::function<float()> get; std::function<void (float)> set;   // get liefert den Startwert, set bekommt Start + n * step
        float step = 1, lo = 0, hi = 1, def = 0;
        bool light = false, labelled = true, undoable = true, left = false;
        int param = -1;
    private:
        juce::String shown; float start = 0, startY = 0;
    };

    /** Metalltaste: Knopf, LED-Schalter oder Auswahl (mit Pfeil). */
    struct Key : Live
    {
        enum class Style { plain, led, menu, tab, name };    // menu: kleine Beschriftung + Wert + Pfeil; name: großer Text links
        Key (Root&, Style, const juce::String& label);
        void paint (juce::Graphics&) override;
        void poll() override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;

        Style style; juce::String label;
        std::function<juce::String()> value;                 // menu: angezeigter Wert, led/name: Text statt label
        std::function<bool()> on;                            // LED an / Taste gedrückt
        std::function<void()> click;
        std::function<juce::String()> sub;                   // name: zweite Zeile
        juce::Colour colour = look::ledOn;
        float px = 9.0f, labelW = 0;
        bool chevron = false, pressedLook = true, ledAlways = false; float indent = 0;
        juce::Justification just = juce::Justification::centred;
    private:
        juce::String state;
    };

    /** Auswahl eines Parameters als Metalltaste mit Aufklappliste. */
    std::unique_ptr<Key> paramMenu (Root&, const juce::String& label, int param, std::function<Groups()> groups = {}, std::function<bool (int)> enabled = {});
    std::unique_ptr<Key> paramToggle (Root&, const juce::String& label, int param, juce::Colour);

    /** Ausgabe-Regler der MIX-Seite mit Pegelanzeige. */
    struct Fader : Live
    {
        Fader (Root& r, int p, int m) : Live (r), param (p), meter (m) {}
        void paint (juce::Graphics&) override;
        void poll() override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseDoubleClick (const juce::MouseEvent&) override;
        int param, meter; float shownV = -1, shownM = -1;
    };

    /** Balkenreihe (Voice SEQ). */
    struct Bars : Live
    {
        Bars (Root& r, int count) : Live (r), n (count) {}
        void paint (juce::Graphics&) override;
        void poll() override                                 { if (shown != proc.version()) { shown = proc.version(); repaint(); } }
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        std::function<float (int)> get; std::function<void (int, float)> set;
        int n, shown = -1;
    };

    /** Buchse: herausziehen und auf einen Regler fallen lassen. */
    struct Socket : Live
    {
        Socket (Root& r, std::function<int()> s) : Live (r), source (std::move (s)) { setMouseCursor (juce::MouseCursor::DraggingHandCursor); setTooltip (T ("Drag onto any knob to modulate it")); }
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        std::function<int()> source; std::function<juce::Colour()> ring; std::function<void()> click;   // click: ohne Ziehen
    };
}
