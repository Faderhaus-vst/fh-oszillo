// FH Oszillo - Messprogramm: Tabellen, Oszillator-Tonhöhe und Aliasing, alle Warps/Filter/Effekte, Modulation, Spielweisen,
// Zustand, Rückgängig und alle Presets.   PbOszilloTest.exe [Ordner]  schreibt zusätzlich jedes Preset als WAV.

#include "Processor.h"
#include "Packs.h"
#include "PbTest.h"
#include "UiTest.h"
#include <juce_dsp/juce_dsp.h>
#include <juce_audio_formats/juce_audio_formats.h>

using namespace juce;
using oz::Processor;

namespace
{
    constexpr double fs = 48000.0;
    using Notes = std::vector<std::tuple<double, int, float>>;       // Zeit s, Note, Velocity (0 = aus)

    AudioBuffer<float> play (Processor& p, double seconds, const Notes& notes, int block = 256)
    {
        const int total = (int) (seconds * fs);
        AudioBuffer<float> out (2, total);
        for (int pos = 0; pos < total; pos += block)
        {
            const int n = jmin (block, total - pos);
            AudioBuffer<float> b (2, n); b.clear();
            MidiBuffer m;
            for (auto& [t, note, v] : notes)
            {
                const int at = (int) (t * fs) - pos;
                if (at >= 0 && at < n) m.addEvent (v > 0 ? MidiMessage::noteOn (1, note, v) : MidiMessage::noteOff (1, note), at);
            }
            p.processBlock (b, m);
            for (int c = 0; c < 2; ++c) out.copyFrom (c, pos, b, c, 0, n);
        }
        return out;
    }

    std::unique_ptr<Processor> fresh()
    {
        auto p = std::make_unique<Processor>();
        for (size_t i = 0; i < p->presets().size(); ++i) if (p->presets()[i].name == "Init") p->loadPreset ((int) i, false);
        p->setPlayConfigDetails (0, 2, fs, 256);
        p->prepareToPlay (fs, 256);
        return p;
    }
    void set (Processor& p, const char* id, float v)     { const int i = oz::indexOf (id); jassert (i >= 0); p.set (i, v); }

    struct Level { float peak = 0, rms = 0; bool finite = true; };
    Level level (const AudioBuffer<float>& b, int from = 0, int len = -1)
    {
        Level l; double s = 0; if (len < 0) len = b.getNumSamples() - from;
        for (int c = 0; c < 2; ++c) for (int i = from; i < from + len; ++i) { const float x = b.getSample (c, i); if (! std::isfinite (x)) { l.finite = false; continue; } l.peak = jmax (l.peak, std::abs (x)); s += x * x; }
        l.rms = (float) std::sqrt (s / (2.0 * len)); return l;
    }
    float db (float x)                                   { return Decibels::gainToDecibels (x, -160.0f); }

    /** Betragsspektrum (Blackman-Harris, 32768 Punkte). */
    std::vector<float> spectrum (const AudioBuffer<float>& b, int from, int order = 15)
    {
        const int n = 1 << order; dsp::FFT f (order); std::vector<float> d ((size_t) (2 * n));
        dsp::WindowingFunction<float> w ((size_t) n, dsp::WindowingFunction<float>::blackmanHarris, false);
        for (int i = 0; i < n; ++i) d[(size_t) i] = b.getSample (0, from + i);
        w.multiplyWithWindowingTable (d.data(), (size_t) n); f.performFrequencyOnlyForwardTransform (d.data()); d.resize ((size_t) n / 2); return d;
    }
    double peakHz (const std::vector<float>& s)
    {
        const auto k = (int) std::distance (s.begin(), std::max_element (s.begin(), s.end()));
        const double a = std::log (s[(size_t) k - 1] + 1e-12), b = std::log (s[(size_t) k] + 1e-12), c = std::log (s[(size_t) k + 1] + 1e-12);
        return (k + 0.5 * (a - c) / (a - 2 * b + c)) * fs / (2.0 * (double) s.size());
    }
}

int main (int argc, char** argv)
{
    // Eigener Ordner für Presets und Einstellungen, damit der Test nichts in den Dokumenten ablegt
    const auto userDir = File::getSpecialLocation (File::tempDirectory).getChildFile ("fh-oszillo-test"); userDir.deleteRecursively();
   #ifdef _WIN32
    _putenv_s ("OSZILLO_USER_DIR", userDir.getFullPathName().toRawUTF8());
   #else
    setenv ("OSZILLO_USER_DIR", userDir.getFullPathName().toRawUTF8(), 1);
   #endif
    ScopedJuceInitialiser_GUI gui;
    pbtest::Report r ("FH Oszillo");

    //--- Tabellen ---
    {
        const auto names = oz::flatten (oz::tableGroups());
        r.check (names.size() == 60 && oz::numWavetables() == 60, "60 Wavetables: " + String (names.size()) + " Namen, " + String (oz::numWavetables()) + " Tabellen");
        const auto t0 = Time::getMillisecondCounterHiRes();
        bool ok = true; float worst = 0; StringArray bad;
        for (int i = 0; i < oz::numWavetables(); ++i)
        {
            const auto t = oz::getWavetable (i); bool good = true; float lo = 9, hi = 0;
            for (int f = 0; f < oz::Wavetable::frames; ++f)
            {
                double s = 0; float pk = 0;
                for (int k = -1; k < oz::Wavetable::size + 3; ++k) { const float x = t->get (0, f)[k]; good = good && std::isfinite (x); s += x * x; pk = jmax (pk, std::abs (x)); }
                const float rms = (float) std::sqrt (s / oz::Wavetable::size); lo = jmin (lo, rms); hi = jmax (hi, rms); worst = jmax (worst, pk);
            }
            good = good && lo > 0.08f && hi < 1.1f;
            if (! good) bad.add (names[i] + " " + String (lo, 2) + ".." + String (hi, 2));
            ok = ok && good;
        }
        r.check (ok, "alle Wellen endlich und hoerbar, Spitze " + String (worst, 2) + ", " + String ((Time::getMillisecondCounterHiRes() - t0) / 60.0, 1) + " ms je Tabelle " + bad.joinIntoString (", "));
        ok = true;
        for (int i = 0; i < 11; ++i) for (float x : *oz::getNoise (i)) ok = ok && std::isfinite (x) && std::abs (x) <= 1.001f;
        r.check (ok, "11 Rausch-Schleifen endlich");
    }

    //--- Halbband ---
    {
        oz::HalfBand h; std::vector<float> in (8192), out (4096);
        for (int i = 0; i < 8192; ++i) in[(size_t) i] = (float) std::sin (MathConstants<double>::twoPi * 0.31 * i);      // 29.8 kHz bei 96 kHz
        h.down (in.data(), out.data(), 4096); float pk = 0; for (int i = 1000; i < 4096; ++i) pk = jmax (pk, std::abs (out[(size_t) i]));
        oz::HalfBand g; for (int i = 0; i < 8192; ++i) in[(size_t) i] = (float) std::sin (MathConstants<double>::twoPi * 0.1 * i);
        g.down (in.data(), out.data(), 4096); float pass = 0; for (int i = 1000; i < 4000; ++i) pass += 2.0f * out[(size_t) i] * out[(size_t) i] / 3000.0f; pass = std::sqrt (pass);
        r.check (db (pk) < -80.0f && std::abs (db (pass)) < 0.1f, "Oversampling-Filter: Sperre " + String (db (pk), 1) + " dB, Durchlass " + String (db (pass), 2) + " dB");
    }

    //--- Tonhöhe und Aliasing ---
    {
        auto p = fresh();
        for (int note : { 33, 69, 93 })
        {
            const auto b = play (*p, 1.2, { { 0.0, note, 0.8f }, { 1.15, note, 0.0f } });
            const auto s = spectrum (b, 8000);
            const double f0 = 440.0 * std::pow (2.0, (note - 69) / 12.0), got = peakHz (s);
            r.check (std::abs (1200.0 * std::log2 (got / f0)) < 1.0, "Tonhoehe Note " + String (note) + ": " + String (got, 2) + " Hz (soll " + String (f0, 2) + ")");
            float harmonic = 0, other = 0; const double bin = fs / 32768.0;
            for (int k = 20; k * bin < 20000.0; ++k) { const double n = k * bin / f0; const bool h = std::abs (n - std::round (n)) * f0 < 8 * bin && n > 0.5; (h ? harmonic : other) = jmax (h ? harmonic : other, s[(size_t) k]); }
            r.check (db (other / harmonic) < -60.0f, "Saege Note " + String (note) + ": groesster Fremdton " + String (db (other / harmonic), 1) + " dB");
        }
        const auto rel = play (*p, 1.0, { { 0.0, 60, 1.0f }, { 0.3, 60, 0.0f } });
        r.check (level (rel, (int) (0.75 * fs)).peak < 1e-5f && p->ui().voices.load() == 0, "Ton endet nach dem Loslassen");
    }

    //--- Warps ---
    {
        auto p = fresh();
        set (*p, "b_on", 1); set (*p, "sub_on", 1); set (*p, "noi_on", 1); set (*p, "a_uni", 5);
        String bad; float worst = 0;
        const auto warps = oz::flatten (oz::warpGroups (0));
        for (int w = 0; w < warps.size(); ++w)
            for (float a : { 0.0f, 0.5f, 1.0f })
            {
                set (*p, "a_w1", (float) w); set (*p, "a_w1a", a); set (*p, "a_w2", (float) ((w * 7 + 3) % warps.size())); set (*p, "a_w2a", 1.0f - a);
                const auto l = level (play (*p, 0.12, { { 0.0, 50, 1.0f }, { 0.1, 50, 0.0f } })); worst = jmax (worst, l.peak);
                if (! l.finite || l.peak > 4.0f || l.peak < 1e-3f) bad << warps[w] << "@" << a << "=" << String (l.peak, 2) << " ";
            }
        r.check (bad.isEmpty(), String (warps.size()) + " Warps je 3 Mengen, Spitze " + String (worst, 2) + " " + bad);
        // Ringschluss: A moduliert B, B moduliert A
        set (*p, "a_w1", (float) warps.indexOf (String::fromUTF8 ("FM ← Osc B"))); set (*p, "a_w1a", 0.6f); set (*p, "b_w1", (float) oz::flatten (oz::warpGroups (1)).indexOf (String::fromUTF8 ("FM ← Osc A"))); set (*p, "b_w1a", 0.6f); set (*p, "a_w2", 0);
        const auto l = level (play (*p, 0.5, { { 0.0, 45, 1.0f } }));
        r.check (l.finite && l.peak < 4.0f, "FM im Kreis (A und B) bleibt stabil: " + String (l.peak, 2));
    }

    //--- Filter ---
    {
        auto p = fresh();
        String bad; const auto types = oz::flatten (oz::filterGroups());
        r.check (types.size() == oz::FT::count, String (types.size()) + " Filtertypen");
        for (int t = 0; t < types.size(); ++t)
            for (float cut : { 0.05f, 0.5f, 1.0f })
                for (float res : { 0.0f, 1.0f })
                {
                    set (*p, "f1_type", (float) t); set (*p, "f1_cut", cut); set (*p, "f1_res", res); set (*p, "f1_var", res); set (*p, "f1_drv", cut); set (*p, "f1_fat", 1.0f - cut);
                    const auto l = level (play (*p, 0.15, { { 0.0, 40, 1.0f }, { 0.12, 40, 0.0f } }));
                    if (! l.finite || l.peak > 6.0f) bad << types[t] << "@" << cut << "/" << res << "=" << String (l.peak, 2) << " ";
                }
        r.check (bad.isEmpty(), "alle Filter stabil bei Reso 0 und 100 % " + bad);

        // Flankensteilheit: Rauschen durch Low 24 bei 1 kHz
        oz::VoiceFilter f; f.prepare (96000); Random rnd (1); AudioBuffer<float> n (2, 1 << 17);
        for (int i = 0; i < n.getNumSamples(); ++i) { const float x = rnd.nextFloat() - 0.5f; n.setSample (0, i, x); n.setSample (1, i, x); }
        for (int i = 0; i + 64 <= n.getNumSamples(); i += 64) f.process ({ oz::FT::low24, 1000.0f, 0.1f, 0, 0, 0, 1 }, n.getWritePointer (0, i), n.getWritePointer (1, i), 64);
        const auto s = spectrum (n, 20000, 16); const auto band = [&] (double hz) { double e = 0; const int k = (int) (hz / 96000.0 * 65536.0); for (int i = -k / 8; i <= k / 8; ++i) e += s[(size_t) (k + i)] * s[(size_t) (k + i)]; return 10.0 * std::log10 (e / (k / 4 + 1)); };
        const double slope = band (4000) - band (8000);
        r.check (std::abs (slope - 24.0) < 3.0, "Low 24: " + String (slope, 1) + " dB je Oktave");
    }

    //--- Effekte ---
    {
        String bad; double worstMs = 0; String slow;
        for (int t = 1; t < oz::FX::count; ++t)
        {
            const auto& d = oz::fxDef (t);
            for (int v = 0; v < d.variants.size(); ++v)
                for (float k : { -1.0f, 0.0f, 1.0f })
                {
                    auto fx = oz::Fx::create (t, fs); Random rnd (5); float pk = 0; bool fin = true; float p[4]; for (int i = 0; i < 4; ++i) p[i] = k < 0 ? d.defaults[i] : k;
                    const auto t0 = Time::getMillisecondCounterHiRes();
                    for (int b = 0; b < 1500; ++b)
                    {
                        float l[32], q[32]; for (int i = 0; i < 32; ++i) { const float e = b < 700 ? 0.5f : 0.0f; l[i] = e * (float) std::sin ((b * 32 + i) * 0.03) + e * 0.2f * (rnd.nextFloat() - 0.5f); q[i] = l[i] * 0.8f; }
                        fx->process (l, q, 32, v, p, 120.0);
                        for (int i = 0; i < 32; ++i) { fin = fin && std::isfinite (l[i]) && std::isfinite (q[i]); pk = jmax (pk, std::abs (l[i]), std::abs (q[i])); }
                    }
                    const double ms = Time::getMillisecondCounterHiRes() - t0; if (ms > worstMs) { worstMs = ms; slow = d.name; }
                    const float limit = k > 0.5f ? 40.0f : 4.0f;
                    if (! fin || pk > limit) bad << d.name << "/" << d.variants[v] << "@" << k << "=" << String (pk, 1) << " ";
                }
        }
        r.check (bad.isEmpty(), "alle Effekte und Varianten stabil " + bad + "(langsamster: " + slow + " " + String (worstMs / 10.0, 2) + " % Last)");
    }

    //--- Modulation ---
    {
        auto p = fresh();
        set (*p, "l1_sync", 3); set (*p, "l1_rate", std::log2 (4.0f / 0.02f) / 11.0f);    // 4 Hz
        p->edit ([] (oz::Extras& e) { e.lfo[0] = oz::lfoShape ("Square"); });
        r.check (p->addMod (oz::Src::lfo, oz::indexOf ("a_lvl"), -1.0f), "Modulation LFO 1 -> Osc A Level angelegt");
        p->edit ([] (oz::Extras& e) { e.mods[0].bipolar = false; });
        const auto b = play (*p, 1.0, { { 0.0, 57, 1.0f } });
        const float off = level (b, (int) (0.05 * fs), 2400).rms, on = level (b, (int) (0.17 * fs), 2400).rms, off2 = level (b, (int) (0.30 * fs), 2400).rms;
        r.check (off < 0.02f * on && off2 < 0.02f * on && on > 0.01f, "LFO mit 4 Hz schaltet den Pegel: " + String (db (off), 0) + " / " + String (db (on), 0) + " / " + String (db (off2), 0) + " dB");

        auto q = fresh();
        set (*q, "mac1", 0.5f); q->addMod (oz::Src::macro, oz::indexOf ("a_pit"), 0.5f);    // +12 Halbtöne
        const double hz = peakHz (spectrum (play (*q, 1.0, { { 0.0, 57, 1.0f } }), 8000));
        r.check (std::abs (hz - 440.0) < 0.5, "Makro 50 % x 50 % auf Pitch = eine Oktave: " + String (hz, 2) + " Hz");
    }

    //--- Spielweisen ---
    {
        auto p = fresh();
        set (*p, "g_voices", 4);
        Notes chord; for (int i = 0; i < 8; ++i) chord.push_back ({ 0.02 * i, 48 + i * 3, 0.8f });
        play (*p, 0.5, chord);
        r.check (p->ui().voices.load() == 4, "Stimmenzahl begrenzt: " + String (p->ui().voices.load()) + " von 4");

        auto m = fresh();
        set (*m, "g_mode", 2); set (*m, "g_glide", std::sqrt (200.0f / 2000.0f)); set (*m, "g_gcurve", 2);
        const auto b = play (*m, 1.6, { { 0.0, 57, 1.0f }, { 0.5, 69, 1.0f }, { 1.55, 69, 0.0f } });
        r.check (m->ui().voices.load() == 1 && std::abs (peakHz (spectrum (b, (int) (0.8 * fs))) - 440.0) < 1.0, "Legato mit Glide: eine Stimme, kommt auf 440 Hz an");
        const double mid = peakHz (spectrum (b, (int) (0.6 * fs) - 1024, 11));
        r.check (mid > 270 && mid < 350, "Glide auf halbem Weg bei etwa 311 Hz: " + String (mid, 0) + " Hz");
        const auto back = play (*m, 1.0, { { 0.0, 57, 1.0f }, { 0.1, 64, 1.0f }, { 0.2, 64, 0.0f } });
        r.check (std::abs (peakHz (spectrum (back, (int) (0.3 * fs), 14)) - 220.0) < 1.5, "Mono: Loslassen kehrt zur gehaltenen Taste zurueck");
    }

    //--- Zustand, Rückgängig, Rack ---
    {
        auto p = fresh();
        p->checkpoint(); set (*p, "f1_cut", 0.33f); p->addMod (oz::Src::env + 1, oz::indexOf ("f1_cut"), 0.4f);
        p->checkpoint(); p->addFx (0, oz::FX::delay); p->addFx (0, oz::FX::reverb); p->addMod (oz::Src::macro, oz::fxP (0, 1, oz::X::p4), 0.5f);
        p->moveFx (0, 1, -1);
        r.check (p->value (oz::fxP (0, 0, oz::X::type)) == oz::FX::reverb && p->extras().mods.back().dst == oz::fxP (0, 0, oz::X::p4), "Effekt verschieben nimmt die Modulation mit");
        MemoryBlock mb; p->getStateInformation (mb);
        auto q = fresh(); q->setStateInformation (mb.getData(), (int) mb.getSize());
        bool same = q->patch().x == p->patch().x; for (int i = 0; i < oz::numParams; ++i) same = same && std::abs (p->value (i) - q->value (i)) < 1e-5f;
        r.check (same && q->presetName() == "Init" && q->presetModified(), "Zustand gespeichert und geladen (" + String ((int) mb.getSize()) + " Bytes)");
        const auto after = p->patch();
        r.check (p->undo() && p->chainLength (0) == 0 && p->extras().mods.size() == 1 && p->undo() && p->extras().mods.empty() && p->value (oz::indexOf ("f1_cut")) > 0.9f, "Zweimal rueckgaengig");
        r.check (p->redo() && p->redo() && p->patch() == after && ! p->canRedo(), "Zweimal wiederholen");
        const char junk[] = "<OSZILLO><P id='f1_cut' v='nan'/><P id='nope' v='3'/><MOD src='999' dst='x' amt='1e99'/><LFO n='77'/></OSZILLO>";
        const auto xml = parseXML (String (junk)); const auto bad = oz::patchFromXml (*xml);
        r.check (std::isfinite (bad.v[(size_t) oz::indexOf ("f1_cut")]) && bad.x.mods.size() == 1 && bad.x.mods[0].dst == -1, "kaputter Zustand wird abgefangen");
    }

    //--- Presets ---
    {
        const File dir = argc > 1 ? File::getCurrentWorkingDirectory().getChildFile (String::fromUTF8 (argv[1])) : File();
        auto p = std::make_unique<Processor>(); p->setPlayConfigDetails (0, 2, fs, 256); p->prepareToPlay (fs, 256);
        int n = 0;
        for (size_t i = 0; i < p->presets().size(); ++i)
        {
            const auto info = p->presets()[i]; if (info.user) continue;
            p->loadPreset ((int) i, false); ++n;
            const bool bass = info.category == "Bass", mono = p->value (oz::gloP (oz::G::mode)) > 0.5f, fx = info.category == "FX";
            Notes notes; const int root = bass ? 36 : fx ? 48 : 57;
            const std::vector<int> chord = mono || fx ? std::vector<int> { root } : std::vector<int> { root - 12, root, root + 3, root + 7 };
            for (int k : chord) { notes.push_back ({ 0.0, k, 0.85f }); notes.push_back ({ 3.0, k, 0.0f }); }
            if (mono) { notes.push_back ({ 1.0, root + 7, 0.85f }); notes.push_back ({ 2.0, root + 7, 0.0f }); }
            const auto t0 = Time::getMillisecondCounterHiRes();
            const auto b = play (*p, 6.0, notes);
            const double load = (Time::getMillisecondCounterHiRes() - t0) / 60.0;
            const auto l = level (b, 0, (int) (3.0 * fs));
            float dc = 0; for (int s = 0; s < b.getNumSamples(); ++s) dc += b.getSample (0, s); dc /= (float) b.getNumSamples();
            r.check (l.finite && l.peak < 1.0f && l.rms > 0.02f && std::abs (dc) < 0.01f && load < 60.0,
                     (p->value (oz::oscP (0, oz::O::on)) > .5f ? "" : "A AUS ") + info.code.paddedRight (' ', 9) + info.name.paddedRight (' ', 15) + " Spitze " + String (db (l.peak), 1).paddedLeft (' ', 6) + " dB, RMS " + String (db (l.rms), 1).paddedLeft (' ', 6) + " dB, Last " + String (load, 1) + " %");
            if (dir != File())
            {
                dir.createDirectory(); auto f = dir.getChildFile (info.code + " " + info.name + ".wav"); f.deleteFile();
                std::unique_ptr<OutputStream> os = f.createOutputStream(); WavAudioFormat wav;
                if (auto w = wav.createWriterFor (os, AudioFormatWriterOptions{}.withSampleRate (fs).withNumChannels (2).withBitsPerSample (24))) w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
            }
        }
        r.check (oz::presetErrors().isEmpty(), "keine unbekannten Namen in den Presets " + oz::presetErrors().joinIntoString (", "));
        r.check (n == 22, String (n) + " Werks-Presets (21 und Init)");
    }

    //--- Preset-Packs ---
    {
        auto p = fresh(); p->savePreset ("Pack Source", "Leads", { "Bright" }, "Text <&> \"mit\" Sonderzeichen");
        const auto file = Processor::userFolder().getChildFile ("Pack Source.pbpreset"); const auto text = file.loadFileAsString();
        const auto zip = [] (const String& name, const std::vector<std::pair<String, String>>& files)
        {
            const auto f = File::getSpecialLocation (File::tempDirectory).getChildFile (name); f.deleteFile();
            ZipFile::Builder b; for (auto& [path, content] : files) b.addEntry (new MemoryInputStream (content.toRawUTF8(), content.getNumBytesAsUTF8(), true), 9, path, Time::getCurrentTime());
            FileOutputStream o (f); b.writeToStream (o, nullptr); return f;
        };
        const auto info = [] (const String& v, const String& extra = {}) { return "{ \"id\": \"test-pack\", \"name\": \"Test Pack\", \"author\": \"Tester\", \"code\": \"TST\", \"version\": \"" + v + "\"" + extra + " }"; };
        const auto count = [&] { int n = 0; for (auto& i : p->presets()) n += i.pack == "test-pack"; return n; };
        const auto one = zip ("Test Pack.zip", { { "ordner/pack.json", info ("1.9") }, { "ordner/presets/One.pbpreset", text }, { "ordner/presets/Two.pbpreset", text }, { "ordner/presets/kaputt.pbpreset", "<OSZILLO><P" }, { "fremd.pbpreset", text } });
        const auto res = p->install (one);
        r.check (res.ok && res.pack == "test-pack" && count() == 2 && p->packs().size() == 1 && Processor::packFolder().getChildFile ("test-pack.fhpack").existsAsFile(), "Pack uebernommen: " + String (count()) + " Presets, kaputtes und fremdes uebersprungen");
        int at = -1; for (size_t i = 0; i < p->presets().size(); ++i) if (p->presets()[i].name == "Two") at = (int) i;
        const auto x = at >= 0 ? p->presets()[(size_t) at] : oz::PresetInfo(); p->loadPreset (at);
        r.check (x.code == "TST 002" && x.category == "Leads" && x.author == "Tester" && x.tags.contains ("Bright") && x.description.contains ("<&>") && p->presetName() == "Two" && ! p->presetModified(), "Pack-Preset geladen: " + x.code + " " + x.name);
        p->setFavourite (x.code, true); r.check (! p->deletePreset (at), "Pack-Preset laesst sich nicht einzeln loeschen");
        auto q = fresh(); int n = 0; for (auto& i : q->presets()) n += i.pack == "test-pack" && (i.name != "Two" || q->isFavourite (i.code)); r.check (n == 2, "neue Instanz zeigt das Pack und den Favoriten");
        MemoryBlock mb; p->getStateInformation (mb); q->setStateInformation (mb.getData(), (int) mb.getSize()); r.check (q->currentPreset() >= 0 && q->presets()[(size_t) q->currentPreset()].name == "Two", "Projekt findet das Pack-Preset wieder");

        // Datei von Hand (oder durch die App) in den Ordner gelegt
        zip ("neu.fhpack", { { "pack.json", info ("1.10", ", \"requires\": \"99.0\"") }, { "presets/Three.pbpreset", text } }).copyFileTo (Processor::packFolder().getChildFile ("anders.fhpack"));
        r.check (p->rescan() && count() == 1 && p->packs().size() == 1 && p->packs()[0].version == "1.10" && ! p->rescan(), "abgelegte neuere Version erscheint von selbst, 1.10 schlaegt 1.9");
        const auto t0 = Time::getMillisecondCounterHiRes(); for (int i = 0; i < 20; ++i) p->rescan(); r.check (true, "Nachsehen kostet " + String ((Time::getMillisecondCounterHiRes() - t0) / 20, 2) + " ms");

        // Unbrauchbares
        String deep; for (int i = 0; i < 40000; ++i) deep << "<a x='/>'>"; String json; for (int i = 0; i < 5000; ++i) json << "[";
        const auto user = [&] { int k = 0; for (auto& i : p->presets()) k += i.user; return k; }; const int before = user();
        const auto junk = File::getSpecialLocation (File::tempDirectory).getChildFile ("junk.fhpack"); junk.replaceWithText ("kein Archiv");
        r.check (! p->install (junk).ok && ! p->install (zip ("a.fhpack", { { "pack.json", json }, { "x.pbpreset", text } })).ok && ! p->install (zip ("b.fhpack", { { "pack.json", info ("1") }, { "x.pbpreset", "<OSZILLO>" + deep } })).ok
                 && ! p->install (zip ("c.fhpack", { { "pack.json", info ("1").replace ("test-pack", "../boese") }, { "x.pbpreset", text } })).ok && oz::packs::parsePreset ("<!DOCTYPE a [<!ENTITY b 'c'>]><OSZILLO/>") == nullptr && user() == before, "Kein Archiv, verschachteltes JSON und XML, falsche id: abgelehnt");
        r.check (p->install (file).ok && user() == before, "eigene Datei noch einmal uebernehmen legt nichts doppelt an");
        r.check (p->savePreset ("Pack Source", "Bass", {}, "neu") && user() == before && p->presets()[(size_t) p->currentPreset()].category == "Bass" && p->presets()[(size_t) p->currentPreset()].description == "neu", "eigenes Preset ersetzt");

        // Ordner als Pack
        const auto dir = Processor::packFolder().getChildFile ("offen"); dir.getChildFile ("presets").createDirectory(); dir.getChildFile ("pack.json").replaceWithText (info ("2").replace ("test-pack", "offen").replace ("Test Pack", "Offen")); file.copyFileTo (dir.getChildFile ("presets/Four.pbpreset"));
        r.check (p->rescan() && p->packs().size() == 2, "Ordner mit pack.json gilt als Pack");
        Processor::packFolder().deleteRecursively(); file.deleteFile(); r.check (p->rescan() && p->packs().empty() && count() == 0, "geloeschte Packs verschwinden");
    }
    uitest::run (r);
    return r.finish();
}
