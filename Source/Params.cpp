#include "Params.h"
#include <unordered_map>

using juce::String;
using juce::StringArray;

namespace oz
{
    namespace
    {
        String U (const char* s)                    { return String::fromUTF8 (s); }
        StringArray list (const char* text)         { StringArray a; a.addTokens (U (text), "|", ""); return a; }
        Group group (const char* name, const char* items) { return { U (name), list (items) }; }
    }

    const char* conv::divName (int d)
    {
        static const char* n[] { "1/64", "1/32", "1/16", "1/8", "1/4", "1/2", "1 bar", "2 bars", "4 bars", "8 bars" };
        return n[juce::jlimit (0, numDivs - 1, d)];
    }

    String conv::text (Fmt f, float p)
    {
        const auto timeText = [] (float t) { return t >= 1000.0f ? String (t / 1000.0f, 2) + " s" : t < 10.0f ? String (t, 1) + " ms" : String (juce::roundToInt (t)) + " ms"; };
        const auto dbText = [] (float db) { const float r = std::round (db * 10.0f) / 10.0f; return (r > 0.0f ? String ("+") : r < 0.0f ? U ("−") : String()) + String (std::abs (r), 1) + " dB"; };
        switch (f)
        {
            case Fmt::pct:   return String (juce::roundToInt (p * 100.0f)) + " %";
            case Fmt::biPct: { const int v = juce::roundToInt ((p - 0.5f) * 200.0f); return (v > 0 ? String ("+") : v < 0 ? U ("−") : String()) + String (std::abs (v)) + " %"; }
            case Fmt::db:    return p <= 0.001f ? U ("−inf") : dbText (gainDb (p));
            case Fmt::gain:  return dbText ((p - 0.5f) * 48.0f);
            case Fmt::pan:   { const int v = juce::roundToInt (std::abs (p - 0.5f) * 100.0f); return v == 0 ? String ("C") : String (p < 0.5f ? "L" : "R") + String (v); }
            case Fmt::ms:    return timeText (ms (p));
            case Fmt::hz:    { const float h = hz (p); return h >= 1000.0f ? String (h / 1000.0f, 2) + " kHz" : String (juce::roundToInt (h)) + " Hz"; }
            case Fmt::rate:  return divName (div (p));
            case Fmt::deg:   return String (juce::roundToInt (p * 360.0f)) + U ("°");
            case Fmt::semis: { const float s = (p - 0.5f) * 48.0f; return (s > 0.005f ? String ("+") : s < -0.005f ? U ("−") : String()) + String (std::abs (s), 2) + " st"; }
            case Fmt::count: break;
        }
        return {};
    }

    //==============================================================================
    StringArray flatten (const Groups& g)
    {
        StringArray all;
        for (auto& x : g) all.addArray (x.items);
        return all;
    }

    int warpSource (int osc, int n)
    {
        if (n < 2) { int k = 0; for (int i = 0; i < numOsc; ++i) if (i != osc && k++ == n) return i; }
        static const int rest[] { 4, 3, 5, 6 };      // Noise, Sub, Filter 1, Filter 2
        return rest[juce::jlimit (0, 3, n - 2)];
    }

    static Groups makeWarps (int o)
    {
        StringArray src;
        for (int i = 0; i < numOsc; ++i)
            if (i != o) src.add ("Osc " + String::charToString ((juce::juce_wchar) ('A' + i)));
        src.addArray (list ("Noise|Sub|Filter 1|Filter 2"));
        const auto with = [&] (const char* p, bool self)
        {
            StringArray a;
            if (self) a.add (U (p) + U (" ← self"));
            for (auto& s : src) a.add (U (p) + U (" ← ") + s);
            return a;
        };
        return { group ("", "Off|Sync"),
                 group ("Shape", "Bend +|Bend −|Bend ±|PWM|Asym +|Asym −|Asym ±|Flip|Mirror|Remap 1|Remap 2|Remap 3|Remap 4|Quantize|Odd / Even"),
                 group ("Filter", "Low pass|High pass"),
                 group ("Distortion", "Tube|Soft clip|Hard clip|Diode 1|Diode 2|Linear fold|Sine fold|Zero-square|Asym|Rectify|Sine shaper|Stomp box|Tape sat|Soft sat"),
                 { "FM", with ("FM", false) }, { "Phase distortion", with ("PD", true) }, { "AM", with ("AM", false) }, { "Ring mod", with ("RM", false) } };
    }

    const Groups& warpGroups (int osc)
    {
        static const Groups g[numOsc] { makeWarps (0), makeWarps (1), makeWarps (2) };
        return g[osc];
    }

    const Groups& tableGroups()
    {
        static const Groups g {
            group ("Analog", "Basic Morph|Saw Stack|Pulse Width|Tri Fold|Warm Square|Saw to Square|Soft Saw|Octave Saw|Fifth Saw|Sine to Saw|Hollow Pulse|Rounded Ramp|Double Pulse|Sub Blend|Sync Saw"),
            group ("Digital", "FM Bells|Harmonic Sweep|Reese Grit|Bit Fall|Phase Steps|FM Two Op|FM Growl|Phase Twist|Step Stairs|Bit Grid|Chirp Spin|Feedback Sine|Walsh Blocks|Digital Ripple|Wave Crush"),
            group ("Vocal", "Vowel Formants|Choir Ahh|Talk Box|Oo to Ee|Throat Song|Robot Vowels|Nasal Sweep|Whisper Tone|Alto Morph|Bass Choir"),
            group ("Spectral", "Glass Partials|Noise Comb|Spectral Pad|Odd Drift|Prime Partials|Comb Sweep|Notch Sweep|Spectral Tilt|Cluster Air|Shimmer Stack|Frozen Noise|Moving Peaks"),
            group ("Acoustic", "Organ Drawbars|Reed Pipe|Plucked String|Bowed String|Brass Swell|Tine Keys|Flute Breath|Church Bell") };
        return g;
    }

    const Groups& filterGroups()
    {
        static const Groups g {
            group ("Classic", "Low 6|Low 12|Low 18|Low 24|High 6|High 12|High 18|High 24|Band 12|Band 24|Peak|Notch"),
            group ("Ladder", "Ladder 24|Acid ladder|Diode ladder|Dirty ladder"),
            group ("Multi", "Low + High|Low + Band|Band + High|L / B / H 12|L / B / H 24|Morph SVF"),
            group ("Comb and phase", "Comb +|Comb −|Flanger|Phaser 4|Phaser 8|Allpass"),
            group ("Special", "Formant A·E·I|Formant O·U|Ring mod|Sample & hold|Warm LP|Bright LP|Scream|Add bass") };
        return g;
    }

    const Groups& noiseGroups()
    {
        static const Groups g { group ("Analog", "White|Pink|Brown"), group ("Texture", "Vinyl Dust|Tape Hiss|Rain|Crackle|Wind"),
                                group ("Tonal", "Metal Ring|Breath|Digital Hash") };
        return g;
    }

    const Groups& scaleGroups()
    {
        static const Groups g { group ("", "Off"), group ("Major and minor", "C major|C minor|D minor|E minor|F major|G major|A minor"),
                                group ("Modes", "D dorian|E phrygian|F lydian|G mixolydian"), group ("Other", "C pentatonic|A blues") };
        return g;
    }

    const StringArray& subShapes()
    {
        static const StringArray a = list ("Sine|Triangle|Saw|Square|Pulse 25 %|Pulse 12 %");
        return a;
    }

    //==============================================================================
    const FxDef& fxDef (int type)
    {
        constexpr juce::uint32 red = 0xffd93a2b, amber = 0xffe9b23a, teal = 0xff2bb3a3, blue = 0xff9bd3ff, grey = 0xffc9cdd2;
        static const FxDef d[FX::count] {
            { "none", "No effect", red, list ("-"), { "", "", "", "" }, { 0, 0, 0, 0 }, { Fmt::pct, Fmt::pct, Fmt::pct, Fmt::pct }, "none", {} },
            { "dist", "Distortion", red, list ("Tube|Diode 1|Diode 2|Lin Fold|Sin Fold|Zero-Square|Downsample|Asym|Rectify|X-Shaper"),
              { "Drive", "Tone", "Bias", "Mix" }, { .34f, .7f, .5f, .6f }, { Fmt::pct, Fmt::pct, Fmt::biPct, Fmt::pct }, "curve",
              { { .15f, .7f, .5f, .4f }, { .4f, .8f, .55f, .7f }, { .85f, .75f, .5f, 1.f }, { .6f, .35f, .65f, .9f } } },
            { "od", "Overdrive", red, list ("Warm|Crunch|Fuzz"), { "Drive", "Tone", "Level", "Mix" }, { .5f, .6f, .75f, 1.f }, { Fmt::pct, Fmt::pct, Fmt::db, Fmt::pct }, "curve",
              { { .2f, .6f, .75f, .6f }, { .5f, .8f, .75f, .8f }, { .95f, .7f, .7f, 1.f }, { .7f, .3f, .75f, 1.f } } },
            { "comp", "Compressor", amber, list ("Clean|Glue|Smash"), { "Thresh", "Ratio", "Attack", "Release" }, { .5f, .3f, .1f, .25f }, { Fmt::pct, Fmt::pct, Fmt::ms, Fmt::ms }, "comp",
              { { .65f, .15f, .15f, .28f }, { .5f, .3f, .15f, .3f }, { .2f, .9f, .06f, .2f }, { .35f, .6f, .05f, .16f } } },
            { "multi", "Multiband", amber, list ("3 bands|Up + down"), { "Low", "Mid", "High", "Depth" }, { .5f, .5f, .5f, .4f }, { Fmt::gain, Fmt::gain, Fmt::gain, Fmt::pct }, "bands",
              { { .5f, .5f, .52f, .2f }, { .54f, .48f, .56f, .45f }, { .55f, .5f, .6f, 1.f }, { .42f, .6f, .4f, .7f } } },
            { "eq", "EQ", 0xffffc58a, list ("Parametric|Tilt"), { "Low", "Mid", "High", "Gain" }, { .5f, .5f, .5f, .75f }, { Fmt::gain, Fmt::gain, Fmt::gain, Fmt::db }, "eq",
              { { .54f, .48f, .54f, .75f }, { .58f, .44f, .6f, .75f }, { .75f, .3f, .75f, .7f }, { .3f, .65f, .25f, .8f } } },
            { "filter", "Filter", 0xffe8892a, list ("Low 24|High 12|Band 12|Comb +"), { "Cutoff", "Reso", "Drive", "Mix" }, { .75f, .3f, .1f, 1.f }, { Fmt::hz, Fmt::pct, Fmt::pct, Fmt::pct }, "filter",
              { { .85f, .1f, 0.f, 1.f }, { .75f, .3f, .1f, .6f }, { .5f, .8f, .6f, 1.f }, { .6f, .35f, .5f, 1.f } } },
            { "chorus", "Chorus", teal, list ("Stereo|Dual|Tri"), { "Rate", "Depth", "Delay", "Mix" }, { .3f, .45f, .2f, .35f }, { Fmt::pct, Fmt::pct, Fmt::pct, Fmt::pct }, "lfo",
              { { .2f, .3f, .2f, .2f }, { .25f, .6f, .5f, .5f }, { .5f, 1.f, .7f, .6f }, { .55f, .7f, .1f, .5f } } },
            { "flanger", "Flanger", teal, list ("Classic|Through-zero"), { "Rate", "Depth", "Feedback", "Mix" }, { .2f, .6f, .4f, .5f }, { Fmt::pct, Fmt::pct, Fmt::pct, Fmt::pct }, "lfo",
              { { .15f, .4f, .2f, .3f }, { .12f, .8f, .45f, .5f }, { .3f, 1.f, .9f, .5f }, { .5f, .5f, .7f, .5f } } },
            { "phaser", "Phaser", teal, list ("4 stage|8 stage|12 stage"), { "Rate", "Depth", "Freq", "Mix" }, { .25f, .7f, .5f, .5f }, { Fmt::pct, Fmt::pct, Fmt::hz, Fmt::pct }, "lfo",
              { { .2f, .4f, .5f, .3f }, { .15f, .8f, .55f, .5f }, { .45f, 1.f, .5f, .5f }, { .5f, .5f, .35f, .5f } } },
            { "hyper", "Hyper / Dimension", teal, list ("Hyper|Dimension"), { "Rate", "Detune", "Size", "Mix" }, { .4f, .3f, .5f, .3f }, { Fmt::pct, Fmt::pct, Fmt::pct, Fmt::pct }, "lfo",
              { { .3f, .2f, .4f, .2f }, { .3f, .4f, .8f, .5f }, { .7f, 1.f, 1.f, .8f }, { .6f, .6f, .2f, .5f } } },
            { "shift", "Frequency Shift", teal, list ("Up|Down|Stereo"), { "Shift", "Feedback", "Spread", "Mix" }, { .2f, .2f, .3f, .5f }, { Fmt::pct, Fmt::pct, Fmt::pct, Fmt::pct }, "lfo",
              { { .05f, 0.f, .2f, .3f }, { .06f, .3f, 1.f, .5f }, { .6f, .8f, .6f, .8f }, { .3f, .5f, 0.f, .7f } } },
            { "delay", "Delay", blue, list ("Ping-Pong|Stereo|Tape|Normal"), { "Time", "Feedback", "Low cut", "Mix" }, { .35f, .42f, .3f, .22f }, { Fmt::rate, Fmt::pct, Fmt::hz, Fmt::pct }, "taps",
              { { .35f, .25f, .4f, .12f }, { .45f, .5f, .35f, .3f }, { .25f, .9f, .3f, .5f }, { .35f, .6f, .55f, .35f } } },
            { "reverb", "Reverb", blue, list ("Hall|Plate|Vintage|Basin|Nitrous"), { "Size", "Decay", "Pre-delay", "Mix" }, { .7f, .5f, .12f, .28f }, { Fmt::pct, Fmt::pct, Fmt::ms, Fmt::pct }, "decay",
              { { .4f, .3f, .1f, .12f }, { .8f, .55f, .13f, .35f }, { 1.f, .9f, .15f, .6f }, { .3f, .45f, .05f, .4f } } },
            { "util", "Utility", grey, list ("Stereo|Mono"), { "Width", "Gain", "Pan", "Bass mono" }, { .5f, .75f, .5f, 0.f }, { Fmt::biPct, Fmt::db, Fmt::pan, Fmt::hz }, "none",
              { { .55f, .75f, .5f, 0.f }, { .8f, .75f, .5f, .27f }, { 1.f, .75f, .5f, .3f }, { .2f, .75f, .5f, 0.f } } },
            { "split", "Splitter", grey, list ("Low / High|Low / Mid / High|Mid / Side"), { "Low x-over", "High x-over", "Low gain", "High gain" }, { .3f, .7f, .75f, .75f }, { Fmt::hz, Fmt::hz, Fmt::db, Fmt::db }, "split",
              { { .3f, .7f, .72f, .78f }, { .3f, .7f, .7f, .85f }, { .4f, .6f, .95f, .95f }, { .45f, .5f, .5f, .4f } } }
        };
        return d[juce::jlimit (0, FX::count - 1, type)];
    }

    //==============================================================================
    const Groups& sourceGroups()
    {
        static const Groups g { group ("Envelopes", "Env 1|Env 2|Env 3|Env 4"), group ("LFOs", "LFO 1|LFO 2|LFO 3|LFO 4|LFO 5|LFO 6|LFO 7|LFO 8|LFO 9|LFO 10"),
                                group ("Macros", "Macro 1|Macro 2|Macro 3|Macro 4|Macro 5|Macro 6|Macro 7|Macro 8"),
                                group ("Oscillators and filters", "Osc A|Osc B|Osc C|Sub|Noise|Filter 1|Filter 2"),
                                group ("Performance", "Velocity|Note|Aftertouch|Mod wheel|Pitch bend|MPE Slide|MPE Press|Random|Voice SEQ|Clip lane") };
        return g;
    }

    String sourceName (int i)            { static const auto a = flatten (sourceGroups()); return a[i]; }

    juce::uint32 sourceColour (int i)
    {
        if (i < Src::lfo) return 0xffe9b23a;
        if (i < Src::macro) return 0xff2bb3a3;
        if (i < Src::oscA) return 0xffff6a55;
        if (i < Src::fil) return 0xffd93a2b;
        if (i < Src::velocity) return 0xffe8892a;
        return 0xff8fb4d9;
    }

    const Groups& lfoShapeGroups()
    {
        static const Groups g { group ("Basic", "Sine|Triangle|Saw up|Saw down|Square|Flat"), group ("Rhythmic", "Quarter pulse|Gallop|Offbeat|Triplet stab|Stutter"),
                                group ("Sidechain", "Duck soft|Duck hard|Pump|Breath"), group ("Random", "Smooth random|Stepped random"),
                                group ("From oscillator", "Osc A table|Osc B table|Osc C table"), group ("Library", "Custom") };
        return g;
    }

    LfoShape lfoShape (const String& n)
    {
        const auto steps = [] (const std::vector<float>& pat, float lo)
        {
            LfoShape P;
            const float k = (float) pat.size();
            for (size_t i = 0; i < pat.size(); ++i)
            {
                const float v = lo + (1.0f - lo) * pat[i];
                P.push_back ({ (float) i / k + (i > 0 ? 0.0005f : 0.0f), v, 0.0f });
                P.push_back ({ ((float) i + 1.0f) / k, v, 0.0f });
            }
            P.back().x = 1.0f;
            return P;
        };
        const auto hash = [] (int i) { const double s = std::sin (i * 12.9898) * 43758.5453; return (float) std::abs (s - std::trunc (s)); };

        if (n == "Sine")           return { { 0, .5f, .2f }, { .125f, .8536f, .4f }, { .25f, 1, -.4f }, { .375f, .8536f, -.2f }, { .5f, .5f, .2f }, { .625f, .1464f, .4f }, { .75f, 0, -.4f }, { .875f, .1464f, -.2f }, { 1, .5f, 0 } };
        if (n == "Triangle")       return { { 0, 0, 0 }, { .5f, 1, 0 }, { 1, 0, 0 } };
        if (n == "Saw up")         return { { 0, 0, 0 }, { .995f, 1, 0 }, { 1, 0, 0 } };
        if (n == "Saw down")       return { { 0, 1, 0 }, { 1, 0, 0 } };
        if (n == "Square")         return { { 0, 1, 0 }, { .4975f, 1, 0 }, { .5f, 0, 0 }, { 1, 0, 0 } };
        if (n == "Flat")           return { { 0, .5f, 0 }, { 1, .5f, 0 } };
        if (n == "Quarter pulse")  return steps ({ 1, 0, 1, 0, 1, 0, 1, 0 }, .1f);
        if (n == "Gallop")         return steps ({ 1, 0, 1, 1, 1, 0, 1, 1 }, .1f);
        if (n == "Offbeat")        return steps ({ 0, 1, 0, 1, 0, 1, 0, 1 }, .1f);
        if (n == "Triplet stab")   return steps ({ 1, 0, 0, 1, 0, 0 }, .15f);
        if (n == "Stutter")        return steps ({ 1, 1, 1, 1, 0, 0, 1, 0, 1, 0, 0, 0, 1, 1, 0, 1 }, .1f);
        if (n == "Duck soft")      return { { 0, 0, .3f }, { .35f, .85f, .2f }, { 1, 1, 0 } };
        if (n == "Duck hard")      return { { 0, 0, 0 }, { .12f, .2f, 0 }, { .22f, 1, 0 }, { 1, 1, 0 } };
        if (n == "Pump")           return { { 0, 0, .4f }, { .25f, .9f, 0 }, { .5f, 0, .4f }, { .75f, .9f, 0 }, { 1, 0, 0 } };
        if (n == "Breath")         return { { 0, .2f, .2f }, { .4f, 1, .2f }, { .7f, .6f, 0 }, { 1, .2f, 0 } };
        if (n == "Smooth random")  { LfoShape P; for (int i = 0; i <= 8; ++i) P.push_back ({ (float) i / 8.0f, i == 8 ? hash (7) : hash (i + 7), 0 }); return P; }
        if (n == "Stepped random") { std::vector<float> v; for (int i = 0; i < 8; ++i) v.push_back (hash (i + 21)); return steps (v, 0.0f); }
        return {};
    }

    //==============================================================================
    Extras::Extras()
    {
        const auto tri = lfoShape ("Triangle");
        for (auto& l : lfo) l = tri;
        for (auto& n : lfoName) n = "Triangle";
        for (int i = 0; i < numMacro; ++i) macroName[(size_t) i] = "Macro " + String (i + 1);
        voiceSeq.fill (0.5f);
    }

    //==============================================================================
    /** Baut die Liste; die Reihenfolge entspricht genau den Aufzählungen in Params.h. */
    struct DefBuilder
    {
        std::vector<Def> d;
        String pre, grp;

        Def base (const String& id, const String& label) const
        {
            Def x;
            x.id = pre + id; x.label = label; x.group = grp; x.name = (grp + " " + label).trim();
            return x;
        }
        void cont (const String& id, const String& label, float def, Fmt f = Fmt::pct, bool mod = true)
        {
            auto x = base (id, label); x.def = def; x.fmt = f; x.mod = mod; d.push_back (x);
        }
        void num (const String& id, const String& label, int def, int lo, int hi, const char* unit = "")
        {
            auto x = base (id, label); x.kind = Kind::integer; x.def = (float) def; x.lo = (float) lo; x.hi = (float) hi; x.unit = U (unit); d.push_back (x);
        }
        void choice (const String& id, const String& label, const StringArray& c, int def = 0)
        {
            auto x = base (id, label); x.kind = Kind::choice; x.choices = c; x.def = (float) def; x.hi = (float) (c.size() - 1); d.push_back (x);
        }
        void flag (const String& id, const String& label, bool def)
        {
            auto x = base (id, label); x.kind = Kind::toggle; x.def = def ? 1.0f : 0.0f; d.push_back (x);
        }
        void project()  { d.back().sound = false; }          // gehört zum Projekt, nicht zum Preset
        void global()   { d.back().group = "Global"; }
        void mixer()
        {
            choice ("route", "Output", list ("F1|F2|F1 + F2|Main|Bus 1|Bus 2")); cont ("s1", "Bus 1 Send", 0); cont ("s2", "Bus 2 Send", 0);
            cont ("direct", "Direct", 0); flag ("mute", "Mute", false); flag ("solo", "Solo", false);
        }

        void build()
        {
            d.reserve ((size_t) numParams);
            for (int i = 0; i < numOsc; ++i)
            {
                const auto letter = String::charToString ((juce::juce_wchar) ('a' + i));
                pre = letter + "_"; grp = "Osc " + letter.toUpperCase();
                const auto warps = flatten (warpGroups (i));
                flag ("on", "On", i == 0); choice ("type", "Type", list ("Wavetable|Multisample|Sample|Granular|Spectral"));
                num ("oct", "Octave", 0, -4, 4); num ("sem", "Semitones", 0, -12, 12); num ("fin", "Fine", 0, -100, 100, "ct"); num ("uni", "Unison", 1, 1, 16);
                cont ("det", "Detune", .25f); cont ("bld", "Blend", .75f); cont ("wid", "Width", 1.f); cont ("pit", "Pitch", .5f, Fmt::semis);
                choice ("tbl", "Wavetable", flatten (tableGroups()));
                choice ("w1", "Warp 1 Type", warps); choice ("w2", "Warp 2 Type", warps);
                cont ("pos", "Position", 0); cont ("w1a", "Warp 1", 0); cont ("w2a", "Warp 2", 0);
                cont ("pan", "Pan", .5f, Fmt::pan); cont ("lvl", "Level", .62f, Fmt::db); cont ("rnd", "Random phase", 1.f);
                mixer();
            }

            pre = "sub_"; grp = "Sub";
            flag ("on", "On", false); choice ("shape", "Shape", subShapes()); num ("oct", "Octave", -1, -3, 0); num ("sem", "Semitones", 0, -12, 12);
            num ("fin", "Fine", 0, -100, 100, "ct"); num ("phase", "Phase", 0, 0, 360, "°"); cont ("rnd", "Random phase", 0);
            cont ("lvl", "Level", .5f, Fmt::db); cont ("pan", "Pan", .5f, Fmt::pan); cont ("tone", "Tone", 1.f); cont ("drv", "Drive", 0); cont ("bal", "F1/F2 Balance", .5f);
            mixer();

            pre = "noi_"; grp = "Noise";
            flag ("on", "On", false); choice ("type", "Type", flatten (noiseGroups())); choice ("play", "Play", list ("One-shot|Loop|Key track"), 1);
            num ("phase", "Phase", 0, 0, 360, "°"); num ("rnd", "Random", 100, 0, 100, "%"); num ("start", "Start", 0, 0, 100, "%"); flag ("key", "Key track", false);
            cont ("drv", "Drive", 0); cont ("pit", "Pitch", .5f, Fmt::semis); cont ("lvl", "Level", .4f, Fmt::db); cont ("pan", "Pan", .5f, Fmt::pan);
            cont ("tone", "Tone", 1.f); cont ("wid", "Width", 1.f);
            mixer();

            for (int i = 0; i < numFil; ++i)
            {
                pre = "f" + String (i + 1) + "_"; grp = "F" + String (i + 1);
                flag ("on", "On", i == 0); choice ("type", "Type", flatten (filterGroups()), i == 0 ? (int) FT::low24 : (int) FT::high12); num ("key", "Key track", 0, 0, 100, "%");
                cont ("var", "Var", 0); cont ("pan", "Pan", .5f, Fmt::pan); cont ("drv", "Drive", 0); cont ("fat", "Fat", 0);
                cont ("cut", "Cutoff", i == 0 ? 1.f : 0.f, Fmt::hz); cont ("res", "Reso", .1f); cont ("env", "Env", 0); cont ("mix", "Mix", 1.f); cont ("lvl", "Level", .75f, Fmt::db);
                choice ("route", "Output", list ("Main|Bus 1|Bus 2|Direct")); cont ("s1", "Bus 1 Send", 0); cont ("s2", "Bus 2 Send", 0); flag ("mute", "Mute", false); flag ("solo", "Solo", false);
            }

            for (int i = 0; i < numEnv; ++i)
            {
                pre = "e" + String (i + 1) + "_"; grp = "Env " + String (i + 1);
                cont ("a", "Attack", conv::msInv (1.f), Fmt::ms); cont ("h", "Hold", 0, Fmt::ms); cont ("d", "Decay", conv::msInv (600.f), Fmt::ms);
                cont ("s", "Sustain", i == 0 ? .8f : 0.f); cont ("r", "Release", conv::msInv (i == 0 ? 60.f : 300.f), Fmt::ms);
                cont ("ca", "Attack Curve", .775f, Fmt::biPct, false); cont ("cd", "Decay Curve", .8f, Fmt::biPct, false); cont ("cr", "Release Curve", .8f, Fmt::biPct, false);
                flag ("leg", "Legato", false); flag ("inv", "Inverse Legato", false); flag ("loop", "Loop", false); flag ("ret", "Retrigger", false);
                choice ("sync", "Time", list ("Time (ms)|Tempo sync"));
            }

            for (int i = 0; i < numLfo; ++i)
            {
                pre = "l" + String (i + 1) + "_"; grp = "LFO " + String (i + 1);
                cont ("rate", "Rate", .45f, Fmt::rate); cont ("rise", "Rise", 0, Fmt::ms); cont ("smo", "Smooth", 0); cont ("pha", "Phase", 0, Fmt::deg);
                choice ("mode", "Mode", list ("Normal|Path|Chaos Lorenz|Chaos Rossler|Sample & hold")); choice ("trig", "Trigger", list ("Free|Retrig|Envelope"), 1);
                choice ("sync", "Rate Mode", list ("Straight|Triplet|Dotted|Hertz")); choice ("dir", "Direction", list ("Forward|Reverse|Ping-pong"));
                flag ("snap", "Snap", true); num ("grid", "Grid", 8, 2, 16);
            }

            pre = "mac"; grp = {};
            for (int i = 0; i < numMacro; ++i) { cont (String (i + 1), "Macro " + String (i + 1), 0); d.back().group = "Macros"; }

            static const char* chainName[] { "Main", "Bus 1", "Bus 2" };
            StringArray fxNames;
            for (int t = 0; t < FX::count; ++t) fxNames.add (fxDef (t).name);
            for (int c = 0; c < numChain; ++c)
                for (int s = 0; s < fxPerChain; ++s)
                {
                    pre = "x" + String (c) + String (s) + "_"; grp = String (chainName[c]) + " FX " + String (s + 1);
                    choice ("type", "Type", fxNames); flag ("on", "On", true); num ("var", "Variant", 0, 0, 9);
                    for (int k = 1; k <= 4; ++k) cont ("p" + String (k), "Knob " + String (k), .5f);
                }

            static const char* busName[] { "Bus 1", "Bus 2", "Main" };
            for (int i = 0; i < 3; ++i)
            {
                pre = "bus" + String (i + 1) + "_"; grp = busName[i];
                cont ("lvl", "Level", .75f, Fmt::db); cont ("pan", "Pan", .5f, Fmt::pan); choice ("route", "Output", i < 2 ? list ("Main|Direct") : list ("1/2|3/4"));
                flag ("mute", "Mute", false); flag ("solo", "Solo", false);
            }

            pre = "g_"; grp = {};
            cont ("master", "Master level", .75f, Fmt::db); global(); num ("voices", "Voices", 16, 1, 64); cont ("glide", "Glide", 0); global(); num ("unimax", "Unison Max", 16, 1, 16); project();
            choice ("mode", "Voice Mode", list ("Poly|Mono|Legato")); choice ("gcurve", "Glide Curve", list ("Exponential|Linear|Constant time")); flag ("galways", "Always Glide", false);
            flag ("soft", "Soft Voice Steal", true); project(); num ("cpu", "CPU Limit", 32, 4, 64, "v"); project();
            choice ("os", "Oversampling", list ("Off|2x|4x|8x"), 1); project(); choice ("osoff", "Offline Render", list ("Same as live|4x|8x"), 1); project();
            choice ("interp", "Wavetable Interpolation", list ("Smooth|Linear|Off")); project(); choice ("view", "Wavetable View", list ("3D|2D"), 1); project(); flag ("eco", "Eco Mode", false); project();
            num ("a4", "A4", 440, 415, 466, "Hz"); project(); num ("bup", "Bend Up", 2, 0, 48); num ("bdn", "Bend Down", 2, 0, 48); choice ("tuning", "Tuning", list ("12-TET|Just intonation")); project();
            choice ("froute", "Filter Routing", list ("Serial|Parallel|Filter 1 only"));
            static const char* vc[] { "Pitch", "Pan", "Cutoff", "Level", "Attack", "Detune", "Warp", "Start" };
            for (int i = 0; i < 8; ++i) cont ("vc" + String (i + 1), "Random " + String (vc[i]), 0, Fmt::pct, false);
            num ("ktr", "Transpose", 0, -24, 24); project(); num ("kvel", "Velocity Bend", 0, -3, 3); project();
            choice ("kkey", "Key and Scale", flatten (scaleGroups())); project(); choice ("kvc", "Velocity Curve", list ("Soft|Linear|Hard"), 1); project();

            jassert ((int) d.size() == numParams);
        }
    };

    const std::vector<Def>& defs()
    {
        static const auto d = [] { DefBuilder b; b.build(); return std::move (b.d); }();
        return d;
    }

    int indexOf (const String& id)
    {
        static const auto map = [] { std::unordered_map<std::string, int> m; int i = 0; for (auto& d : defs()) m[d.id.toStdString()] = i++; return m; }();
        const auto it = map.find (id.toStdString());
        return it == map.end() ? -1 : it->second;
    }

    String valueText (int index, float v)
    {
        const auto& d = defs()[(size_t) index];
        switch (d.kind)
        {
            case Kind::cont:    return conv::text (d.fmt, v);
            case Kind::toggle:  return v > 0.5f ? "On" : "Off";
            case Kind::choice:  return d.choices[juce::roundToInt (v)];
            case Kind::integer: { const int n = juce::roundToInt (v); return String (d.lo < 0 && n > 0 ? "+" : "") + String (n) + (d.unit.isEmpty() ? String() : " " + d.unit); }
        }
        return {};
    }

    Param::Param (int i)
        : AudioProcessorParameterWithID (juce::ParameterID (defs()[(size_t) i].id, 1), defs()[(size_t) i].name),
          index (i), def (defs()[(size_t) i]), value (defs()[(size_t) i].def) {}

    String Param::getText (float n, int maxLen) const
    {
        const auto t = valueText (index, def.fromNorm (n));
        return maxLen > 0 ? t.substring (0, maxLen) : t;
    }

    float Param::getValueForText (const String& t) const
    {
        if (def.kind == Kind::choice) { const int i = def.choices.indexOf (t.trim(), true); return i >= 0 ? def.toNorm ((float) i) : getDefaultValue(); }
        if (def.kind == Kind::toggle) return t.trim().equalsIgnoreCase ("on") || t.getIntValue() > 0 ? 1.0f : 0.0f;
        const float x = t.replace (U ("−"), "-").getFloatValue();
        if (def.kind == Kind::integer) return def.toNorm (std::round (x));
        const bool kilo = t.containsIgnoreCase ("k") || (def.fmt == Fmt::ms && t.trim().endsWithIgnoreCase ("s") && ! t.containsIgnoreCase ("ms"));
        const float y = kilo ? x * 1000.0f : x;
        const auto clip = [] (float v) { return juce::jlimit (0.0f, 1.0f, v); };
        switch (def.fmt)
        {
            case Fmt::pct:   return clip (x / 100.0f);
            case Fmt::biPct: return clip (.5f + x / 200.0f);
            case Fmt::db:    return t.containsIgnoreCase ("inf") ? 0.0f : clip (.75f * std::pow (10.0f, x / 64.0f));
            case Fmt::gain:  return clip (.5f + x / 48.0f);
            case Fmt::pan:   return t.containsIgnoreCase ("c") ? .5f : clip (.5f + (t.containsIgnoreCase ("l") ? -1.0f : 1.0f) * std::abs (t.retainCharacters ("0123456789.").getFloatValue()) / 100.0f);
            case Fmt::ms:    return clip (conv::msInv (y));
            case Fmt::hz:    return clip (conv::hzInv (juce::jmax (20.0f, y)));
            case Fmt::deg:   return clip (x / 360.0f);
            case Fmt::semis: return clip (.5f + x / 48.0f);
            case Fmt::rate:  for (int i = 0; i < conv::numDivs; ++i) if (t.trim() == conv::divName (i)) return ((float) i + .5f) / (float) conv::numDivs; return getDefaultValue();
            case Fmt::count: break;
        }
        return getDefaultValue();
    }

    //==============================================================================
    Patch defaultPatch()
    {
        Patch p;
        for (int i = 0; i < numParams; ++i) p.v[(size_t) i] = defs()[(size_t) i].def;
        return p;
    }

    std::unique_ptr<juce::XmlElement> toXml (const Patch& p)
    {
        auto xml = std::make_unique<juce::XmlElement> ("OSZILLO");
        xml->setAttribute ("version", 1);
        for (int i = 0; i < numParams; ++i)
        {
            const auto& d = defs()[(size_t) i];
            if (p.v[(size_t) i] == d.def) continue;     // nur Abweichungen vom Standard
            auto* e = xml->createNewChildElement ("P");
            e->setAttribute ("id", d.id);
            e->setAttribute ("v", (double) p.v[(size_t) i]);
        }
        const auto destId = [] (int i) { return i >= 0 ? defs()[(size_t) i].id : String(); };
        for (auto& m : p.x.mods)
        {
            auto* e = xml->createNewChildElement ("MOD");
            e->setAttribute ("src", m.src); e->setAttribute ("dst", destId (m.dst));
            e->setAttribute ("amt", (double) m.amount); e->setAttribute ("curve", m.curve); e->setAttribute ("via", m.via);
            e->setAttribute ("on", m.on ? 1 : 0); e->setAttribute ("bi", m.bipolar ? 1 : 0);
        }
        for (int i = 0; i < numLfo; ++i)
        {
            auto* e = xml->createNewChildElement ("LFO");
            e->setAttribute ("n", i); e->setAttribute ("name", p.x.lfoName[(size_t) i]);
            StringArray pts;
            for (auto& q : p.x.lfo[(size_t) i]) pts.add (String (q.x, 5) + " " + String (q.y, 5) + " " + String (q.c, 4));
            e->setAttribute ("points", pts.joinIntoString (";"));
        }
        for (int i = 0; i < numMacro; ++i)
        {
            auto* e = xml->createNewChildElement ("MACRO");
            e->setAttribute ("n", i); e->setAttribute ("name", p.x.macroName[(size_t) i]);
        }
        auto* s = xml->createNewChildElement ("VSEQ");
        StringArray vs;
        for (float f : p.x.voiceSeq) vs.add (String (f, 4));
        s->setAttribute ("steps", vs.joinIntoString (" ")); s->setAttribute ("dst", destId (p.x.voiceSeqDst));
        return xml;
    }

    Patch patchFromXml (const juce::XmlElement& xml)
    {
        const auto finite = [] (double v, float lo, float hi, float def) { return std::isfinite (v) ? juce::jlimit (lo, hi, (float) v) : def; };
        const auto dest = [] (const String& id) { const int i = indexOf (id); return i >= 0 && defs()[(size_t) i].mod ? i : -1; };
        auto p = defaultPatch();
        for (auto* e : xml.getChildIterator())
        {
            if (e->hasTagName ("P"))
            {
                const int i = indexOf (e->getStringAttribute ("id"));
                if (i < 0) continue;
                const auto& d = defs()[(size_t) i];
                p.v[(size_t) i] = finite (e->getDoubleAttribute ("v", d.def), d.lo, d.hi, d.def);
                if (d.kind != Kind::cont) p.v[(size_t) i] = std::round (p.v[(size_t) i]);
            }
            else if (e->hasTagName ("MOD") && (int) p.x.mods.size() < maxMods)
            {
                Mod m;
                m.src = juce::jlimit (0, Src::count - 1, e->getIntAttribute ("src")); m.dst = dest (e->getStringAttribute ("dst"));
                m.amount = finite (e->getDoubleAttribute ("amt"), -1.0f, 1.0f, 0.0f); m.curve = juce::jlimit (0, (int) ModCurve::count - 1, e->getIntAttribute ("curve"));
                m.via = juce::jlimit (-1, Src::count - 1, e->getIntAttribute ("via", -1)); m.on = e->getBoolAttribute ("on", true); m.bipolar = e->getBoolAttribute ("bi");
                p.x.mods.push_back (m);
            }
            else if (e->hasTagName ("LFO"))
            {
                const int n = e->getIntAttribute ("n", -1);
                if (n < 0 || n >= numLfo) continue;
                LfoShape shape;
                StringArray pts;
                pts.addTokens (e->getStringAttribute ("points"), ";", "");
                float last = 0.0f;
                for (auto& t : pts)
                {
                    StringArray q;
                    q.addTokens (t, " ", "");
                    if (q.size() != 3 || (int) shape.size() >= maxLfoPoints) continue;
                    const LfoPoint pt { finite (q[0].getDoubleValue(), last, 1.0f, last), finite (q[1].getDoubleValue(), 0.0f, 1.0f, 0.0f), finite (q[2].getDoubleValue(), -1.0f, 1.0f, 0.0f) };
                    last = pt.x;
                    shape.push_back (pt);
                }
                if (shape.size() < 2) continue;
                shape.front().x = 0.0f; shape.back().x = 1.0f;
                p.x.lfo[(size_t) n] = shape;
                p.x.lfoName[(size_t) n] = e->getStringAttribute ("name", "Custom");
            }
            else if (e->hasTagName ("MACRO"))
            {
                const int n = e->getIntAttribute ("n", -1);
                if (n >= 0 && n < numMacro) p.x.macroName[(size_t) n] = e->getStringAttribute ("name").substring (0, 24);
            }
            else if (e->hasTagName ("VSEQ"))
            {
                StringArray q;
                q.addTokens (e->getStringAttribute ("steps"), " ", "");
                for (int i = 0; i < juce::jmin (8, q.size()); ++i) p.x.voiceSeq[(size_t) i] = finite (q[i].getDoubleValue(), 0.0f, 1.0f, 0.5f);
                p.x.voiceSeqDst = dest (e->getStringAttribute ("dst"));
            }
        }
        return p;
    }
}
