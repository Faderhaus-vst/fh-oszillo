// FH Oszillo - Host-Prüfung: lädt die gebaute .vst3 über JUCEs VST3-Host (Busse, Noten in mehreren Raten und Blockgrößen,
// Zustand, Editor).   PbOszilloHostCheck.exe "<Pfad>\FH Oszillo (test).vst3"
#include <juce_audio_processors/juce_audio_processors.h>
#include "PbTest.h"
using namespace juce;

int main (int argc, char** argv)
{
    ScopedJuceInitialiser_GUI gui;
    pbtest::Report r ("FH Oszillo - Host-Pruefung (VST3)");
    if (argc < 2) return 2;
    AudioPluginFormatManager fm;
    fm.addFormat (std::make_unique<VST3PluginFormat>());
    OwnedArray<PluginDescription> found;
    VST3PluginFormat vst3;
    vst3.findAllTypesForFile (found, String::fromUTF8 (argv[1]));
    if (! r.check (found.size() == 1, "VST3 gefunden")) return r.finish();
    const auto& d = *found[0];
    r.check (d.name.startsWith ("FH Oszillo") && d.manufacturerName == "Faderhaus" && d.isInstrument, d.name + " / " + d.manufacturerName + " / " + d.category);

    for (double rate : { 44100.0, 96000.0 })
        for (int bs : { 17, 256, 1024 })
        {
            String err;
            auto p = fm.createPluginInstance (d, rate, bs, err);
            if (! r.check (p != nullptr, "Instanz " + String (rate) + " / " + String (bs) + " " + err)) continue;
            r.check (p->acceptsMidi() && p->getTotalNumOutputChannels() == 2, "MIDI rein, Stereo raus");
            p->prepareToPlay (rate, bs);
            AudioBuffer<float> buf (2, bs); MidiBuffer midi; Random rnd (3);
            bool finite = true; float peak = 0;
            for (int i = 0; i < (int) (rate / bs); ++i)
            {
                midi.clear(); buf.clear();
                if (rnd.nextInt (10) == 0) midi.addEvent (MidiMessage::noteOn (1, 40 + rnd.nextInt (32), (uint8) 100), rnd.nextInt (bs));
                if (rnd.nextInt (12) == 0) midi.addEvent (MidiMessage::noteOff (1, 40 + rnd.nextInt (32)), rnd.nextInt (bs));
                p->processBlock (buf, midi);
                for (int c = 0; c < 2; ++c) for (int k = 0; k < bs; ++k) { finite = finite && std::isfinite (buf.getSample (c, k)); peak = jmax (peak, std::abs (buf.getSample (c, k))); }
            }
            r.check (finite && peak > 0.01f && peak < 3.0f, "1 s Noten: Spitze " + String (peak, 2));
            p->releaseResources();
        }
    String err;
    auto p = fm.createPluginInstance (d, 48000.0, 512, err);
    p->prepareToPlay (48000.0, 512);
    r.check (p->getParameters().size() > 500, "Parameter: " + String (p->getParameters().size()));
    MemoryBlock state; p->getStateInformation (state); p->setStateInformation (state.getData(), (int) state.getSize());
    r.check (state.getSize() > 0, "Zustand " + String ((int) state.getSize()) + " Bytes");
    for (int i = 0; i < 3; ++i)
    {
        std::unique_ptr<AudioProcessorEditor> ed (p->createEditorIfNeeded());
        r.check (ed != nullptr && ed->getWidth() >= 640, "Editor oeffnen/schliessen #" + String (i + 1) + " " + (ed ? String (ed->getWidth()) + "x" + String (ed->getHeight()) : String()));
        if (ed != nullptr) p->editorBeingDeleted (ed.get());
    }
    return r.finish();
}
