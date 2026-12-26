#pragma once
// Bedienung der Oberfläche mit nachgestellten Mausgesten: Regler, Felder, Listen, Kabel, LFO zeichnen, Effekte, Presets.

#include "Ui/Editor.h"
#include "PbTest.h"

namespace uitest
{
    using namespace juce; using oz::Processor;

    struct Mouse
    {
        oz::Root& root;
        MouseEvent event (Component& c, Point<float> at, Point<float> down, int mods, int clicks) const
        {
            const auto now = Time::getCurrentTime();
            return MouseEvent (Desktop::getInstance().getMainMouseSource(), c.getLocalPoint (&root, at), ModifierKeys (mods), 1.0f, 0, 0, 0, 0, &c, &c, now, c.getLocalPoint (&root, down), now, clicks, at != down);
        }
        /** Ziehen in Entwurfs-Pixeln (Root); from == to: Klick. */
        void drag (Point<float> from, Point<float> to, int mods = ModifierKeys::leftButtonModifier, int clicks = 1) const
        {
            auto* c = root.getComponentAt (from); if (c == nullptr) return;
            Component::SafePointer<Component> s (c);
            c->mouseDown (event (*c, from, from, mods, 1));
            if (s != nullptr && from != to) for (int i = 1; i <= 8 && s != nullptr; ++i) s->mouseDrag (event (*s, from + (to - from) * ((float) i / 8.0f), from, mods, 1));
            if (s != nullptr) s->mouseUp (event (*s, to, from, mods, clicks));
            if (s != nullptr && clicks == 2) s->mouseDoubleClick (event (*s, to, from, mods, 2));
        }
        void click (float x, float y) const                      { drag ({ x, y }, { x, y }); }
        void doubleClick (float x, float y) const                { drag ({ x, y }, { x, y }, ModifierKeys::leftButtonModifier, 2); }
    };

    inline void run (pbtest::Report& r)
    {
        Processor p; p.setPlayConfigDetails (0, 2, 48000, 256); p.prepareToPlay (48000, 256);
        for (size_t i = 0; i < p.presets().size(); ++i) if (p.presets()[i].name == "Init") p.loadPreset ((int) i, false);
        std::unique_ptr<AudioProcessorEditor> ed (p.createEditor()); auto& root = static_cast<oz::Editor*> (ed.get())->root; const Mouse m { root };
        const auto v = [&] (const char* id) { return p.value (oz::indexOf (id)); };

        m.drag ({ 1019, 357 }, { 1019, 397 });
        r.check (std::abs (v ("f1_cut") - .75f) < .01f, "Regler Cutoff 40 px nach unten: 100 -> " + String (v ("f1_cut") * 100, 0) + " %");
        r.check (p.undo() && v ("f1_cut") > .99f && p.redo() && v ("f1_cut") < .8f, "Rueckgaengig und Wiederholen fuer die Geste");
        m.doubleClick (1019, 357); r.check (v ("f1_cut") > .99f, "Doppelklick setzt zurueck");
        m.drag ({ 75, 292 }, { 75, 278 }); r.check (v ("a_oct") == 2, "Feld OCT zwei Stufen hoch");
        m.click (653, 98); r.check (v ("b_on") > .5f, "Osc B einschalten");

        // Aufklappliste mit Unterkategorie: Warp 1 -> Distortion -> Hard clip
        m.click (120, 242); r.check (root.dropdown.isVisible() && (int) root.dropdown.rows.size() == 9, "Warp-Liste zeigt 2 Eintraege und 7 Unterkategorien");
        const auto row = root.dropdown.rowRect (4).getCentre(); m.click (row.x, row.y);
        r.check (root.dropdown.isVisible() && ! root.dropdown.sub.isEmpty(), "Unterkategorie klappt auf"); m.click (root.dropdown.sub.getCentreX(), root.dropdown.sub.getY() + 5 + 24 * 2.5f);
        r.check (! root.dropdown.isVisible() && v ("a_w1") == (float) (int) oz::Warp::dist0 + 2, "Hard clip gewaehlt");

        // Kabel: LFO 1 auf Cutoff
        m.drag ({ 540, 668 }, { 1019, 357 });
        r.check (p.extras().mods.size() == 1 && p.extras().mods[0].src == oz::Src::lfo && p.extras().mods[0].dst == oz::indexOf ("f1_cut"), "Buchse LFO 1 auf Cutoff gezogen legt einen Platz an");
        m.drag ({ 1019, 357 }, { 1019, 341 }, ModifierKeys::leftButtonModifier | ModifierKeys::ctrlModifier);
        r.check (p.extras().mods.size() == 1 && std::abs (p.extras().mods[0].amount - .5f) < .01f, "Strg und Ziehen aendert die Menge auf " + String (p.extras().mods.empty() ? 0 : p.extras().mods[0].amount * 100, 0) + " %");

        // LFO zeichnen
        const auto n = p.extras().lfo[0].size(); m.doubleClick (600, 600);
        r.check (p.extras().lfo[0].size() == n + 1 && p.extras().lfoName[0] == "Custom", "Doppelklick setzt einen LFO-Punkt");
        m.click (700, 668); r.check (root.lfoSel == 3, "LFO 4 gewaehlt"); m.click (200, 668); r.check (root.envSel == 2, "Env 3 gewaehlt");
        root.createComponentSnapshot (root.getLocalBounds()); const float a = v ("e3_a"); { const float t = .02f + v ("e3_a") * .28f * .96f; m.drag ({ 55 + 442 * t, 473 }, { 55 + 442 * t + 60, 473 }); } r.check (v ("e3_a") > a + .3f, "Huellkurven-Punkt ziehen verlaengert den Attack");

        // Seiten, Effekte
        m.click (395, 38); r.check (root.page() == 2, "Reiter FX");
        m.click (1035, 145); m.click (1088, 194); r.check (p.chainLength (0) == 2 && p.value (oz::fxP (0, 1, oz::X::type)) == oz::FX::delay, "Distortion und Delay hinzugefuegt");
        m.click (229, 201); r.check (p.value (oz::fxP (0, 0, oz::X::type)) == oz::FX::delay, "Delay nach oben verschoben");
        m.click (275, 166); r.check (p.chainLength (0) == 1 && p.value (oz::fxP (0, 0, oz::X::type)) == oz::FX::dist, "Delay entfernt");
        for (int i = 0; i < 6; ++i) root.showPage (i);
        r.check (true, "alle Seiten geoeffnet");
        m.click (463, 38); m.drag ({ 522, 150 }, { 480, 150 }); r.check (p.extras().mods[0].amount < -.8f, "Mengen-Balken in der Matrix: " + String (p.extras().mods[0].amount * 100, 0) + " %");
        m.click (914, 150); r.check (p.extras().mods.empty(), "Matrix-Platz geloescht");

        // Presets
        m.click (1017, 38); r.check (root.browserOpen(), "Preset-Browser offen");
        m.click (500, 246); r.check (p.presetName() == "Rust Belt", "Klick laedt " + p.presetName());
        m.click (331, 246); r.check (p.isFavourite ("BASS 003"), "Stern setzt Favorit"); m.click (331, 246);
        Component* close = nullptr; juce::ignoreUnused (close); m.click (1199, 104); r.check (! root.browserOpen(), "Browser geschlossen");
        const auto before = p.presets().size(); r.check (p.savePreset ("UI Test", "Bass", { "Dark" }) && p.presets().size() == before + 1 && p.presetName() == "UI Test" && ! p.presetModified(), "eigenes Preset gespeichert");
        const int h = p.makeHybrid (4, 15, .5f); r.check (h >= 0 && p.presetName() == "Rust Drive", "Mischung angelegt: " + p.presetName());
        bool trash = true; while (trash && p.presets().back().user) trash = p.deletePreset ((int) p.presets().size() - 1);
        if (trash) r.check (p.presets().size() == before, "eigene Presets in den Papierkorb gelegt");
        else std::printf ("%s", "  [ -- ] kein Papierkorb auf diesem System");
        // Preset-Pack auf das Fenster ziehen, filtern, wieder entfernen
        {
            p.savePreset ("Drop Me", "Keys", {}); const auto f = Processor::userFolder().getChildFile ("Drop Me.pbpreset"), z = File::getSpecialLocation (File::tempDirectory).getChildFile ("drop.fhpack"); z.deleteFile();
            { ZipFile::Builder b; const String j ("{ \"id\": \"drop\", \"name\": \"Drop Pack\" }"); b.addEntry (new MemoryInputStream (j.toRawUTF8(), j.getNumBytesAsUTF8(), true), 9, "pack.json", Time::getCurrentTime()); b.addFile (f, 9, "presets/Dropped.pbpreset"); FileOutputStream o (z); b.writeToStream (o, nullptr); }
            auto* e = static_cast<oz::Editor*> (ed.get()); r.check (e->isInterestedInFileDrag ({ z.getFullPathName() }) && ! e->isInterestedInFileDrag ({ "x.wav" }), "Fenster nimmt Packs an, WAV nicht");
            e->filesDropped ({ z.getFullPathName() }, 0, 0); r.check (root.browserOpen() && root.packFilter == "drop" && root.message().contains ("Drop Pack"), "abgelegtes Pack ist im Browser gewaehlt: " + root.message());
            m.click (500, 146); r.check (p.presetName() == "Dropped", "Klick laedt das einzige Preset des Packs: " + p.presetName());
            m.click (150, 666); r.check (root.dropdown.isVisible() && root.dropdown.rows.size() == 3, "Pack-Liste: Alle, Eingebaut, Drop Pack"); root.dropdown.close();
            m.click (240, 696); r.check (p.packs().empty() || ! trash, "Pack entfernt: " + root.message()); f.deleteFile(); Processor::packFolder().deleteRecursively(); p.rescan(); root.showBrowser (false);
        }
        // Tastatur
        m.click (330, 780); r.check (p.midiActivity.load() == 0, "Klick auf die Tastatur ohne Audio bleibt folgenlos");
        ed->setSize (1920, 1200); r.check (std::abs (root.getTransform().getScaleFactor() - 1.5f) < .01f, "Fenster auf 1920 x 1200 skaliert");
        p.editorBeingDeleted (ed.get());
    }
}
