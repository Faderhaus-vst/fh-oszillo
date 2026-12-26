#pragma once

#include "Widgets.h"

namespace oz
{
    /** Seite des Hauptbereichs (unter der Kopfzeile, 1224 x 656). */
    struct Page : juce::Component
    {
        explicit Page (Root& r) : root (r)                   { addAndMakeVisible (back); }
        void resized() override                              { back.setBounds (getLocalBounds()); layout(); }
        virtual void layout() {}
        Root& root; Back back;
        juce::OwnedArray<juce::Component> items;
        template <typename C> C& own (C* c)                  { items.add (c); addAndMakeVisible (c); return *c; }
        template <typename C> C& own (std::unique_ptr<C> c)  { return own (c.release()); }
        template <typename C> C& at (C& c, float x, float y, float w, float h) { c.setBounds (Rect (x, y, w, h).toNearestInt()); return c; }
        Knob& knob (int param, const juce::String& label, float size, juce::Colour ring, float cx, float top, look::Face = look::Face::black);
    };
    std::unique_ptr<Page> makeOscPage (Root&), makeMixPage (Root&), makeFxPage (Root&), makeModPage (Root&), makeArpPage (Root&), makeGlobalPage (Root&), makeBrowser (Root&);

    /** Aufklappliste mit Unterkategorien; liegt über allem. */
    struct Menu : juce::Component
    {
        explicit Menu (Root& r) : root (r)                   { setWantsKeyboardFocus (true); }
        void open (Rect anchor, Groups, int current, std::function<void (int)> pick, std::function<bool (int)> enabled);
        void close();
        void paint (juce::Graphics&) override;
        void mouseMove (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent& e) override  { mouseMove (e); }
        void mouseDown (const juce::MouseEvent&) override;
        bool keyPressed (const juce::KeyPress&) override;
        struct Row { int group = -1, item = -1; juce::String text; bool has = false; };
        Root& root; Groups groups; std::vector<Row> rows; std::vector<int> first;
        std::function<void (int)> pick; std::function<bool (int)> enabled;
        int cur = -1, cols = 1, openGroup = -1, hoverMain = -1, hoverSub = -1; float colW = 150; Rect main, sub;
        int perCol() const                                   { return ((int) rows.size() + cols - 1) / cols; }
        Rect rowRect (int i) const;
        void showGroup (int);
    };

    class Root : public juce::Component, private juce::Timer, private pb::i18n::Listener
    {
    public:
        explicit Root (Processor&);
        ~Root() override;
        Processor& proc;

        void menu (juce::Component& anchor, Groups, int current, std::function<void (int)> pick, std::function<bool (int)> enabled = {});
        void showPage (int);
        void showBrowser (bool);
        int page() const                                     { return pageIndex; }
        bool browserOpen() const                             { return browser != nullptr; }
        /** Packs und Presets übernehmen und im Browser zeigen. */
        void install (const juce::StringArray& files);
        void say (const juce::String& text)                  { notice = text; noticeEnd = juce::Time::getMillisecondCounter() + 8000; }
        juce::String message() const                         { return juce::Time::getMillisecondCounter() < noticeEnd ? notice : juce::String(); }
        juce::String packFilter;                             // Browser: leer = alles, "-" = Werk, sonst die id
        void rebuildPage();                                  // Inhalt hat sich grundlegend geändert

        // Modulationskabel
        void cableStart (int source, juce::Point<float> from);
        void cableMove (juce::Point<float>);
        void cableEnd (juce::Point<float>);

        void paint (juce::Graphics&) override;
        void paintOverChildren (juce::Graphics&) override;
        void resized() override;
        bool keyPressed (const juce::KeyPress&) override;
        void pollNow()                                       { timerCallback(); }

        // Auswahl, gemeinsam von den Seiten benutzt
        int filterView = 0, envSel = 0, lfoSel = 0, fxBus = 0, fxSel[numChain] {};
        static constexpr int width = 1280, height = 800;

        struct Cable { bool on = false; int src = 0; juce::Point<float> from, to; } cable;
        Menu dropdown;
    private:
        void timerCallback() override;
        void languageChanged() override;
        void buildHeader();
        Knob* knobAt (juce::Point<float>);
        Back back; juce::OwnedArray<juce::Component> header;
        std::unique_ptr<Page> current, browser;
        int pageIndex = 0; juce::String notice; juce::uint32 noticeEnd = 0;
        juce::Component::SafePointer<Knob> hot;
    };

    /** Liste der Presets für eine Aufklappliste: Kategorien, eigene, Packs. index bekommt zu jedem Eintrag die Preset-Nummer. */
    Groups presetGroups (const Processor&, bool withCodes, std::vector<int>& index);

    struct Editor : juce::AudioProcessorEditor, juce::FileDragAndDropTarget
    {
        explicit Editor (Processor&);
        ~Editor() override;
        void resized() override;
        void paint (juce::Graphics& g) override              { g.fillAll (juce::Colour (0xff141517)); }
        // Preset-Packs und Presets auf das Fenster ziehen
        bool isInterestedInFileDrag (const juce::StringArray&) override;
        void filesDropped (const juce::StringArray&, int, int) override;
        struct Lnf; std::unique_ptr<Lnf> lnf;
        Processor& proc; Root root;
        std::unique_ptr<juce::TooltipWindow> tips;
    };
}
