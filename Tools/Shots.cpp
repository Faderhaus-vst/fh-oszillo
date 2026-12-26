// Bilder aller Seiten:  PbOszilloShots.exe <Ordner> [Breite]
#include "Ui/Editor.h"

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const auto dir = juce::File::getCurrentWorkingDirectory().getChildFile (juce::String::fromUTF8 (argc > 1 ? argv[1] : "shots"));
    dir.createDirectory();
    oz::Processor p;
    p.setPlayConfigDetails (0, 2, 48000, 512); p.prepareToPlay (48000, 512);
    if (argc > 2) p.uiWidth = juce::String (argv[2]).getIntValue();
    std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
    auto& root = static_cast<oz::Editor*> (ed.get())->root;
    juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer m;
    for (int n : { 48, 55, 60, 63 }) m.addEvent (juce::MidiMessage::noteOn (1, n, .8f), 0);
    for (int i = 0; i < 90; ++i) { b.clear(); p.processBlock (b, m); m.clear(); }
    const auto shot = [&] (const juce::String& name)
    {
        root.pollNow();
        const auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
        const auto f = dir.getChildFile (name + ".png"); f.deleteFile(); juce::FileOutputStream o (f); juce::PNGImageFormat().writeImageToStream (img, o);
        std::printf ("%s\n", f.getFullPathName().toRawUTF8());
    };
    static const char* names[] { "osc", "mix", "fx", "mod", "arp-seq", "global" };
    for (int i = 0; i < 6; ++i) { root.showPage (i); shot (names[i]); }
    root.showPage (0); root.filterView = 3; root.rebuildPage(); shot ("osc-noise"); root.filterView = 2; root.rebuildPage(); shot ("osc-sub"); root.filterView = 0; root.rebuildPage();
    // Aufklappliste mit offener Unterkategorie und Modulationskabel
    root.dropdown.setBounds (root.getLocalBounds()); root.dropdown.open ({ 54, 229, 138, 26 }, oz::warpGroups (0), 5, [] (int) {}, {}); root.dropdown.showGroup (3); shot ("dropdown"); root.dropdown.close();
    root.cableStart (oz::Src::lfo, { 540, 668 }); root.cableMove ({ 1019, 345 }); shot ("kabel"); root.cableEnd ({ 0, 0 });
    root.showBrowser (true); shot ("preset-browser");
    if (! p.packs().empty()) { root.packFilter = p.packs()[0].id; root.showBrowser (true); shot ("preset-pack"); root.packFilter.clear(); }
    root.showBrowser (false); root.dropdown.open ({ 54, 88, 210, 20 }, { { {}, { "Wavetable", "Multisample", "Sample", "Granular", "Spectral" } } }, 0, [] (int) {}, [] (int i) { return i == 0; }); shot ("bald-verfuegbar"); root.dropdown.close();
    // Zeichenlast: 60 Bilder der OSC-Seite mit laufender Note
    root.showBrowser (false); root.showPage (0);
    juce::Image img (juce::Image::ARGB, ed->getWidth(), ed->getHeight(), true); { juce::Graphics g (img); ed->paintEntireComponent (g, true); }
    double t = 0; for (int i = 0; i < 60; ++i) { for (int k = 0; k < 3; ++k) { b.clear(); p.processBlock (b, m); } const auto t0 = juce::Time::getMillisecondCounterHiRes(); root.pollNow(); juce::Graphics g (img); ed->paintEntireComponent (g, true); t += juce::Time::getMillisecondCounterHiRes() - t0; }
    std::printf ("ganzes Fenster zeichnen: %.1f ms\n", t / 60);
    p.editorBeingDeleted (ed.get());
    return 0;
}
