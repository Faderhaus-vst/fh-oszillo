// Presets des Packs "Night Shift" (dunkler, melodischer Techno und Synthwave) als .pbpreset-Dateien schreiben:
//   PbOszilloStarterPack.exe <Ordner> [WAV-Ordner]
// Die Lautheit wird je Preset gemessen und über den Master-Regler angeglichen, die Spitze bleibt unter -3 dB.
#include "PresetBuild.h"
#include "Packs.h"
#include <juce_audio_formats/juce_audio_formats.h>

using namespace oz;

namespace
{
    constexpr double fs = 48000.0;
    struct Item { const char* name; const char* category; juce::StringArray tags; const char* text; void (*make) (Build&); float loudness; };

    void steps (Build& b, std::array<float, 8> v) { b.p.x.voiceSeq = v; }

    void afterHours (Build& b)
    {
        b.osc ("a", "Soft Saw", .6, -8, 0, 7, .2, .8).osc ("b", "Moving Peaks", .2, -12, 0, 3, .15).sub ("Sine", -14, -1).filter (1, "Ladder 24", 640, .18, .15).filter (2, "High 12", 90, 0);
        b.env (1, 700, 2500, .85, 2400).lfo (1, "Breath", "4 bars", "Free").lfo (2, "Sine", "0.11", "Free").mod (L1, "f1_cut", .2).mod (L1, "b_pos", .7).mod (L2, "a_pan", .15, true).mod (WHEEL, "f1_cut", .3).mod (AT, "f1_cut", .15);
        b.macro (1, "Open", .3).macro (2, "Width", .4).macro (3, "Peaks", .3).macro (4, "Space", .5).mod (M1, "f1_cut", .4).mod (M2, "a_det", .35).mod (M3, "b_lvl", .25).mod (M4, "x01_p4", .5).vary (.08, .3, .2, .1);
        b.fx (0, FX::chorus, 1, { .15, .4, .3, .3 }).fx (0, FX::reverb, 0, { .8, .55, .13, .16 });
    }
    void sodiumLight (Build& b)
    {
        b.osc ("a", "Fifth Saw", .25, -9, 0, 5, .16, .7).osc ("b", "Shimmer Stack", .3, -15, 0, 5, .25, .8).noise ("Tape Hiss", -34).filter (1, "Warm LP", 1500, .1, .1);
        b.env (1, 1100, 2500, .8, 3000).lfo (1, "Smooth random", "4 bars", "Free").lfo (2, "Sine", "0.35", "Free").mod (L1, "b_pos", .5).mod (L1, "f1_cut", .1, true).mod (L2, "a_pit", .002, true).mod (WHEEL, "b_lvl", .25);
        b.macro (1, "Glow", .3).macro (2, "Shimmer", .3).macro (3, "Tape", .25).macro (4, "Space", .5).mod (M1, "f1_cut", .35).mod (M2, "b_lvl", .25).mod (M3, "noi_lvl", .25).mod (M3, "l2_rate", .15).mod (M4, "x02_p4", .5).vary (.12, .35, .2, .1);
        b.fx (0, FX::chorus, 2, { .2, .45, .3, .35 }).fx (0, FX::delay, 2, { .45, .4, .4, .12 }).fx (0, FX::reverb, 2, { .85, .6, .12, .15 });
    }
    void basement (Build& b)
    {
        b.osc ("a", "Saw to Square", .35, -6, -1).osc ("b", "Pulse Width", .25, -11, -1).s ("b_fin", 6).sub ("Sine", -7, -1).filter (1, "Ladder 24", 300, .3, .3, .45).env (1, 2, 500, .75, 90).env (2, 1, 210, .05, 100);
        b.mono (45).macro (1, "Open", .25).macro (2, "Pluck", .3).macro (3, "Dirt", .25).macro (4, "Squeal").mod (M1, "f1_cut", .4).mod (M2, "f1_env", .4).mod (M3, "x00_p1", .5).mod (M4, "f1_res", .5).mod (VEL, "f1_cut", .1).mod (WHEEL, "f1_cut", .35);
        b.s ("sub_direct", 1).fx (0, FX::dist, 0, { .18, .65, .5, .45 }).fx (0, FX::comp, 1, { .6, .25, .12, .28 });
    }
    void turbineBass (Build& b)
    {
        b.osc ("a", "FM Two Op", .3, -6, -1).osc ("b", "Soft Saw", .8, -11, -1, 3, .2, .8).sub ("Sine", -7, -1).warp ("a", 1, "FM ← Osc B", .1).filter (1, "Low 24", 520, .25, .25, .3).env (1, 3, 600, .85, 120).env (2, 1, 300, .2, 140);
        b.lfo (1, "Triangle", "1/8").mod (L1, "a_pos", .2, true, M3).mod (L1, "f1_cut", .2, true, M3).mono (55).macro (1, "Open", .3).macro (2, "FM", .2).macro (3, "Wobble").macro (4, "Dirt", .2);
        b.mod (M1, "f1_cut", .4).mod (M2, "a_w1a", .5).mod (M4, "x00_p1", .5).mod (WHEEL, "a_pos", .4).mod (VEL, "f1_cut", .1).s ("sub_direct", 1).fx (0, FX::od, 1, { .2, .55, .75, .6 });
    }
    void lastTrain (Build& b)
    {
        b.osc ("a", "Basic Morph", .7, -7, -1).osc ("b", "Octave Saw", .4, -10, -1, 2, .1).sub ("Sine", -11, -1).filter (1, "Acid ladder", 330, .35, .2, .4).env (1, 1, 180, .1, 70).env (2, 1, 130, 0, 80);
        b.lfo (1, "Quarter pulse", "1/2").mod (L1, "bus3_lvl", -.3, false, M4).macro (1, "Open", .3).macro (2, "Snap", .3).macro (3, "Echo", .25).macro (4, "Chop").mod (M1, "f1_cut", .4).mod (M2, "f1_env", .4).mod (M3, "x01_p4", .5).mod (SEQ, "f1_cut", .15).mod (VEL, "f1_cut", .15); steps (b, { .3f, .3f, .9f, .4f, .3f, .7f, .2f, .6f });
        b.fx (0, FX::od, 0, { .15, .6, .75, .5 }).fx (0, FX::delay, 0, { .25, .35, .5, .08 });
    }
    void skylineLead (Build& b)
    {
        b.osc ("a", "Saw Stack", .5, -7, 0, 7, .24, .8).osc ("b", "Saw to Square", .3, -12, 1, 3, .15).filter (1, "Low 24", 4800, .12, .1, .12).env (1, 6, 700, .8, 260).env (2, 1, 400, .3, 200);
        b.lfo (1, "Sine", "5.2").s ("l1_rise", conv::msInv (800)).mod (L1, "a_pit", .004, true).mod (L1, "b_pit", .004, true).macro (1, "Bright", .3).macro (2, "Width", .4).macro (3, "Echo", .35).macro (4, "Space", .35);
        b.mod (M1, "f1_cut", .2).mod (M2, "a_det", .3).mod (M3, "x01_p4", .5).mod (M4, "x02_p4", .5).mod (WHEEL, "a_pit", .02, true, L1).mod (VEL, "f1_cut", .1);
        b.fx (0, FX::chorus, 0, { .2, .35, .2, .25 }).fx (0, FX::delay, 0, { .45, .4, .45, .1 }).fx (0, FX::reverb, 1, { .65, .5, .1, .1 });
    }
    void warningSign (Build& b)
    {
        b.osc ("a", "Sync Saw", .35, -6).osc ("b", "Phase Twist", .3, -11, 0).s ("b_fin", -8).filter (1, "Bright LP", 3000, .3, .25, .2).env (1, 2, 500, .8, 140).env (2, 1, 300, .25, 150).mono (70);
        b.lfo (1, "Sine", "5.6").s ("l1_rise", conv::msInv (600)).mod (L1, "a_pit", .005, true).mod (L1, "b_pit", .005, true).mod (E2, "a_pos", .35).macro (1, "Open", .3).macro (2, "Sync", .2).macro (3, "Dirt", .3).macro (4, "Echo", .3);
        b.mod (M1, "f1_cut", .25).mod (M2, "a_pos", .5).mod (M3, "x00_p1", .5).mod (M4, "x01_p4", .5).mod (WHEEL, "b_pos", .5).fx (0, FX::dist, 1, { .18, .7, .5, .5 }).fx (0, FX::delay, 2, { .35, .4, .5, .08 }).fx (0, FX::reverb, 1, { .5, .4, .08, .08 });
    }
    void streetlight (Build& b)
    {
        b.osc ("a", "Tri Fold", .25, -6, 0, 2, .08).osc ("b", "Glass Partials", .35, -14, 1).filter (1, "Low 12", 1000, .2, .05, .5).env (1, 1, 420, 0, 320).env (2, 1, 220, 0, 200);
        b.macro (1, "Open", .3).macro (2, "Glass", .3).macro (3, "Length", .2).macro (4, "Echo", .45).mod (M1, "f1_cut", .35).mod (M2, "b_lvl", .25).mod (M3, "e1_d", .3).mod (M3, "e1_r", .2).mod (M4, "x00_p4", .5).mod (VEL, "f1_cut", .2).mod (RND, "f1_cut", .06, true).vary (.03, .3, .15, .1);
        b.fx (0, FX::delay, 0, { .35, .5, .4, .18 }).fx (0, FX::reverb, 1, { .6, .5, .08, .12 });
    }
    void voltagePluck (Build& b)
    {
        b.osc ("a", "Double Pulse", .3, -7, 0, 3, .12).osc ("b", "Soft Saw", .5, -10, -1).filter (1, "Diode ladder", 620, .35, .2, .5).env (1, 1, 300, 0, 160).env (2, 1, 150, 0, 120);
        b.macro (1, "Open", .3).macro (2, "Squelch", .25).macro (3, "Length", .2).macro (4, "Echo", .35).mod (M1, "f1_cut", .4).mod (M2, "f1_res", .45).mod (M3, "e1_d", .3).mod (M3, "e2_d", .2).mod (M4, "x01_p4", .5).mod (VEL, "f1_env", .25).mod (SEQ, "a_pos", .3); steps (b, { .2f, .6f, .35f, .9f, .1f, .7f, .45f, .8f });
        b.fx (0, FX::od, 0, { .15, .65, .75, .4 }).fx (0, FX::delay, 1, { .35, .45, .45, .12 }).fx (0, FX::reverb, 0, { .6, .45, .1, .08 });
    }
    void motorway (Build& b)
    {
        b.osc ("a", "Saw Stack", .3, -8, 0, 5, .18, .75).osc ("b", "Hollow Pulse", .3, -11, -1, 2, .1).filter (1, "Ladder 24", 700, .28, .2).env (1, 4, 800, .9, 220);
        b.lfo (1, "Gallop", "1/2").lfo (2, "Triangle", "8 bars", "Free").mod (L1, "f1_cut", .3).mod (L2, "f1_cut", .15).mod (L2, "b_pos", .4).macro (1, "Open", .3).macro (2, "Accent", .3).macro (3, "Width", .3).macro (4, "Echo", .35);
        b.mod (M1, "f1_cut", .35).mod (M2, "f1_res", .4).mod (M3, "a_det", .3).mod (M4, "x01_p4", .5).mod (WHEEL, "f1_cut", .25).fx (0, FX::dist, 0, { .12, .7, .5, .35 }).fx (0, FX::delay, 0, { .35, .45, .45, .1 }).fx (0, FX::reverb, 1, { .5, .45, .08, .08 });
    }
    void shutterSequence (Build& b)
    {
        b.osc ("a", "Harmonic Sweep", .25, -6, 0, 2, .1).osc ("b", "Walsh Blocks", .3, -13, 0).filter (1, "Band 12", 1100, .3, .15).env (1, 3, 600, .9, 180);
        b.lfo (1, "Stepped random", "1/2").lfo (2, "Stutter", "1 bar").mod (L1, "a_pos", .5).mod (L1, "f1_cut", .3, true).mod (L2, "a_lvl", .3).mod (L2, "b_lvl", .25).macro (1, "Tone", .3).macro (2, "Reso", .2).macro (3, "Grit", .15).macro (4, "Space", .35);
        b.mod (M1, "f1_cut", .35).mod (M2, "f1_res", .45).mod (M3, "x00_p4", .5).mod (M4, "x02_p4", .5).fx (0, FX::dist, 6, { .3, .7, .5, .2 }).fx (0, FX::delay, 0, { .25, .45, .45, .15 }).fx (0, FX::reverb, 0, { .7, .5, .1, .1 });
    }
    void tunnelWind (Build& b)
    {
        b.osc ("a", "Comb Sweep", .3, -10, -1, 4, .3, .8).osc ("b", "Whisper Tone", .4, -14, 0, 3, .2).noise ("Wind", -14).filter (1, "Low + Band", 900, .35).env (1, 1500, 2500, .9, 3500);
        b.lfo (1, "Triangle", "0.3", "Free").c ("l1_mode", "Chaos Lorenz").lfo (2, "Smooth random", "4 bars", "Free").mod (L1, "f1_cut", .2, true).mod (L1, "a_pan", .3, true).mod (L2, "a_pos", .6).mod (L2, "b_pos", .5);
        b.macro (1, "Open", .3).macro (2, "Wind", .3).macro (3, "Chaos", .3).macro (4, "Space", .55).mod (M1, "f1_cut", .35).mod (M2, "noi_lvl", .25).mod (M3, "l1_rate", .3).mod (M4, "x01_p4", .5).mod (WHEEL, "f1_res", .4);
        b.fx (0, FX::phaser, 2, { .1, .6, .45, .3 }).fx (0, FX::reverb, 3, { .95, .7, .12, .25 });
    }

    const std::vector<Item>& items()
    {
        static const std::vector<Item> a {
            { "After Hours",      "Pads",      { "Warm", "Evolving", "Wide" }, "Warm analog pad that opens and closes over four bars. Peaks adds the moving upper layer.", afterHours, -19 },
            { "Sodium Light",     "Pads",      { "Dark", "Soft", "Wide" },     "Slow pad on worn tape with a shimmer on top. Tape adds hiss and wobble.", sodiumLight, -20 },
            { "Basement",         "Bass",      { "Dark", "Mono", "Sub" },      "Round ladder bass with a clean sub. Pluck makes it shorter and snappier.", basement, -14 },
            { "Turbine",          "Bass",      { "Gritty", "Mono", "Sub" },    "FM bass over a clean sub. Wobble moves it in eighths with the song.", turbineBass, -14.5f },
            { "Last Train",       "Bass",      { "Arp", "Dark" },              "Short bass for running sixteenths, the filter changes from note to note.", lastTrain, -18 },
            { "Skyline",          "Leads",     { "Bright", "Wide" },           "Wide saw lead for hooks and chords. The mod wheel adds vibrato.", skylineLead, -18 },
            { "Warning Sign",     "Leads",     { "Gritty", "Mono" },           "Mono sync lead with glide. Sync sweeps the bite.", warningSign, -15 },
            { "Streetlight",      "Plucks",    { "Soft", "Arp" },              "Soft pluck with a glass edge and long echoes. Length turns it into keys.", streetlight, -25 },
            { "Voltage",          "Plucks",    { "Gritty", "Arp" },            "Diode ladder pluck. Squelch raises the resonance.", voltagePluck, -24 },
            { "Motorway",         "Sequences", { "Arp", "Dark", "Evolving" },  "Hold a chord: the filter gallops in time with the song.", motorway, -18 },
            { "Shutter",          "Sequences", { "Gritty", "Arp" },            "Hold a chord: chopped steps with a new color on every one.", shutterSequence, -21 },
            { "Tunnel Wind",      "FX",        { "Dark", "Evolving", "Wide" }, "Drifting tunnel atmosphere driven by chaos. Wind raises the noise.", tunnelWind, -19 }
        };
        return a;
    }

    juce::AudioBuffer<float> render (Processor& p, const Item& it)
    {
        const bool mono = p.value (gloP (G::mode)) > .5f, bass = juce::String (it.category) == "Bass", keys = juce::String (it.category) == "Plucks" || bass; const int root = bass ? 36 : 57;
        std::vector<std::tuple<double, int, float>> n;
        if (keys && ! mono)
            for (int i = 0; i < 12; ++i) { const int k = root + (bass ? 0 : std::array<int, 4> { 0, 3, 7, 12 }[(size_t) (i % 4)]); n.push_back ({ i * .25, k, .85f }); n.push_back ({ i * .25 + .2, k, 0.f }); }
        else for (int k : { root, root - 12, root + 3, root + 7 }) if (k == root || ! (mono || juce::String (it.category) == "FX")) { n.push_back ({ 0., k, .85f }); n.push_back ({ 3., k, 0.f }); }
        juce::AudioBuffer<float> out (2, (int) (6 * fs));
        for (int pos = 0; pos < out.getNumSamples(); pos += 256)
        {
            const int c = juce::jmin (256, out.getNumSamples() - pos); juce::AudioBuffer<float> b (2, c); b.clear(); juce::MidiBuffer m;
            for (auto& [t, k, v] : n) if (const int at = (int) (t * fs) - pos; at >= 0 && at < c) m.addEvent (v > 0 ? juce::MidiMessage::noteOn (1, k, v) : juce::MidiMessage::noteOff (1, k), at);
            p.processBlock (b, m); for (int ch = 0; ch < 2; ++ch) out.copyFrom (ch, pos, b, ch, 0, c);
        }
        return out;
    }
    float rmsDb (const juce::AudioBuffer<float>& b) { const int n = (int) (3 * fs); return juce::Decibels::gainToDecibels (std::sqrt ((juce::square (b.getRMSLevel (0, 0, n)) + juce::square (b.getRMSLevel (1, 0, n))) * .5f)); }
    float peakDb (const juce::AudioBuffer<float>& b) { return juce::Decibels::gainToDecibels (b.getMagnitude (0, b.getNumSamples())); }
}

int main (int argc, char** argv)
{
    if (argc < 2) { std::puts ("PbOszilloStarterPack <Ordner> [WAV-Ordner]"); return 1; }
    juce::ScopedJuceInitialiser_GUI gui;
    const auto path = [&] (int i) { return juce::File::getCurrentWorkingDirectory().getChildFile (juce::String::fromUTF8 (argv[i])); };
    const auto dir = path (1); dir.createDirectory(); int bad = 0;
    for (auto& it : items())
    {
        Build b; it.make (b); float trim = 0;
        const auto measure = [&] (Patch& patch) { Processor p; p.setPlayConfigDetails (0, 2, fs, 256); p.prepareToPlay (fs, 256); p.setPatch (patch, true); return render (p, it); };
        auto audio = measure (b.p);
        for (int k = 0; k < 2; ++k)
        {
            trim += juce::jmin (it.loudness - rmsDb (audio), -3.5f - peakDb (audio)); trim = juce::jlimit (-24.0f, 7.5f, trim);
            b.db ("g_master", trim); audio = measure (b.p);
        }
        const auto xml = toXml (b.p); xml->setAttribute ("category", it.category); xml->setAttribute ("tags", it.tags.joinIntoString (",")); xml->setAttribute ("description", it.text);
        const auto f = dir.getChildFile (juce::String (it.name) + ".pbpreset"); const bool ok = xml->writeTo (f) && packs::parsePreset (f.loadFileAsString()) != nullptr && patchFromXml (*packs::parsePreset (f.loadFileAsString())).x == patchFromXml (*xml).x && peakDb (audio) < -2 && rmsDb (audio) > -35;
        bad += ! ok; std::printf ("%s %-14s Master %+5.1f dB, Spitze %5.1f dB, RMS %5.1f dB\n", ok ? "ok    " : "FEHLER", it.name, trim, peakDb (audio), rmsDb (audio));
        if (argc > 2)
        {
            path (2).createDirectory(); auto w = path (2).getChildFile (juce::String (it.name) + ".wav"); w.deleteFile(); std::unique_ptr<juce::OutputStream> os = w.createOutputStream(); juce::WavAudioFormat wav;
            if (auto o = wav.createWriterFor (os, juce::AudioFormatWriterOptions{}.withSampleRate (fs).withNumChannels (2).withBitsPerSample (24))) o->writeFromAudioSampleBuffer (audio, 0, audio.getNumSamples());
        }
    }
    if (! presetErrors().isEmpty()) { std::printf ("Unbekannt: %s\n", presetErrors().joinIntoString (", ").toRawUTF8()); return 1; }
    return bad;
}
