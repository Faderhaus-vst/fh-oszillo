// Werks-Presets von FH Oszillo. Alle Klänge selbst gebaut; Namen und Nummern aus dem freigegebenen Entwurf.
// Schreibweise: s ("a_pos", 0.4) setzt einen Parameter in seiner Einheit (stufenlos 0..1), c (...) eine Auswahl nach Namen,
// ms/hz/db rechnen Zeiten, Frequenzen und Pegel um, mod (...) legt einen Platz der Mod-Matrix an.

#include "Processor.h"

using juce::String;

namespace oz
{
    const juce::StringArray& presetCategories()  { static const juce::StringArray a { "Pads", "Bass", "Keys", "Leads", "Plucks", "Sequences", "FX" }; return a; }
    const juce::StringArray& presetTags()        { static const juce::StringArray a { "Bright", "Dark", "Warm", "Soft", "Wide", "Mono", "Gritty", "Evolving", "Arp", "Vocal", "Sub" }; return a; }

    /** Unbekannte Namen in den Presets (Tippfehler) - der Messtest prüft, dass die Liste leer bleibt. */
    juce::StringArray& presetErrors()            { static juce::StringArray a; return a; }

    namespace
    {
        struct Build
        {
            Patch p = defaultPatch();
            int fxCount[numChain] {};

            static int id (const char* n)                { const int i = indexOf (n); if (i < 0) fail (n); return juce::jmax (0, i); }
            static void fail (const char* what)          { presetErrors().add (String::fromUTF8 (what)); }
            Build& s (const char* n, double v)           { const auto& d = defs()[(size_t) id (n)]; p.v[(size_t) id (n)] = juce::jlimit (d.lo, d.hi, (float) v); return *this; }
            Build& c (const char* n, const char* choice) { const int k = defs()[(size_t) id (n)].choices.indexOf (String::fromUTF8 (choice)); if (k < 0) fail (choice); return s (n, juce::jmax (0, k)); }
            Build& ms (const char* n, double t)          { return s (n, conv::msInv ((float) t)); }
            Build& hz (const char* n, double f)          { return s (n, conv::hzInv ((float) f)); }
            Build& db (const char* n, double x)          { return s (n, 0.75 * std::pow (10.0, x / 64.0)); }

            Build& osc (const char* o, const char* table, double pos, double level, int oct = 0, int uni = 1, double det = .2, double blend = .75)
            {
                const auto k = [o] (const char* f) { return String (o) + "_" + f; };
                s (k ("on").toRawUTF8(), 1); c (k ("tbl").toRawUTF8(), table); s (k ("pos").toRawUTF8(), pos); db (k ("lvl").toRawUTF8(), level);
                s (k ("oct").toRawUTF8(), oct); s (k ("uni").toRawUTF8(), uni); s (k ("det").toRawUTF8(), det); return s (k ("bld").toRawUTF8(), blend);
            }
            Build& warp (const char* o, int n, const char* type, double amount)
            {
                const auto k = String (o) + "_w" + String (n);
                c (k.toRawUTF8(), type); return s ((k + "a").toRawUTF8(), amount);
            }
            Build& sub (const char* shape, double level, int oct = -1)   { s ("sub_on", 1); c ("sub_shape", shape); s ("sub_oct", oct); return db ("sub_lvl", level); }
            Build& noise (const char* type, double level)                { s ("noi_on", 1); c ("noi_type", type); return db ("noi_lvl", level); }
            Build& filter (int f, const char* type, double cutoff, double res, double drive = 0, double env = 0)
            {
                const auto k = [f] (const char* x) { return "f" + String (f) + "_" + x; };
                s (k ("on").toRawUTF8(), 1); c (k ("type").toRawUTF8(), type); hz (k ("cut").toRawUTF8(), cutoff); s (k ("res").toRawUTF8(), res);
                s (k ("drv").toRawUTF8(), drive); return s (k ("env").toRawUTF8(), env);
            }
            Build& env (int e, double a, double d, double sus, double r)
            {
                const auto k = [e] (const char* x) { return "e" + String (e) + "_" + x; };
                ms (k ("a").toRawUTF8(), a); ms (k ("d").toRawUTF8(), d); s (k ("s").toRawUTF8(), sus); return ms (k ("r").toRawUTF8(), r);
            }
            /** rate: Teilung ("1/8", "2 bars") oder Hertz ("0.3"). */
            Build& lfo (int n, const char* shape, const char* rate, const char* trig = "Retrig")
            {
                const auto k = [n] (const char* x) { return "l" + String (n) + "_" + x; };
                p.x.lfo[(size_t) (n - 1)] = lfoShape (shape); if (lfoShape (shape).empty()) fail (shape); p.x.lfoName[(size_t) (n - 1)] = shape;
                c (k ("trig").toRawUTF8(), trig);
                for (int d = 0; d < conv::numDivs; ++d) if (String (conv::divName (d)) == rate) return s (k ("rate").toRawUTF8(), (d + .5) / conv::numDivs);
                c (k ("sync").toRawUTF8(), "Hertz");
                return s (k ("rate").toRawUTF8(), std::log2 (String (rate).getFloatValue() / .02f) / 11.0f);
            }
            Build& mod (int src, const char* dst, double amount, bool bipolar = false, int via = -1)
            {
                Mod m; m.src = src; m.dst = id (dst); if (! defs()[(size_t) m.dst].mod) fail (dst); m.amount = (float) amount; m.bipolar = bipolar; m.via = via;
                p.x.mods.push_back (m); return *this;
            }
            Build& macro (int n, const char* name, double value = 0)     { p.x.macroName[(size_t) (n - 1)] = name; return s (("mac" + String (n)).toRawUTF8(), value); }
            Build& fx (int chain, int type, int var, std::initializer_list<double> k)
            {
                const int slot = fxCount[chain]++, base = fxP (chain, slot, 0);
                p.v[(size_t) (base + X::type)] = (float) type; p.v[(size_t) (base + X::var)] = (float) var;
                int i = 0; for (double x : k) p.v[(size_t) (base + X::p1 + i++)] = (float) x;
                return *this;
            }
            Build& mono (double glideMs, const char* mode = "Legato")    { c ("g_mode", mode); return s ("g_glide", std::sqrt (glideMs / 2000.0)); }
            Build& vary (double pitch, double pan, double cut, double level) { s ("g_vc1", pitch); s ("g_vc2", pan); s ("g_vc3", cut); return s ("g_vc4", level); }
        };
        constexpr int E2 = Src::env + 1, E3 = Src::env + 2, L1 = Src::lfo, L2 = Src::lfo + 1, L3 = Src::lfo + 2, M1 = Src::macro, M2 = M1 + 1, M3 = M1 + 2, M4 = M1 + 3, M5 = M1 + 4,
                      VEL = Src::velocity, WHEEL = Src::modWheel, AT = Src::aftertouch, SEQ = Src::voiceSeq, RND = Src::random;

        //--- Pads ---------------------------------------------------------------------
        void glassHorizon (Build& b)
        {
            b.osc ("a", "Glass Partials", .2, -9, 0, 5, .16, .6).osc ("b", "Spectral Pad", .3, -8, 0, 7, .2, .7).osc ("c", "Warm Square", .15, -13, -1, 2, .1);
            b.filter (1, "Low 12", 1900, .15, .05).filter (2, "High 12", 120, 0).env (1, 900, 2500, .8, 2600).vary (.06, .25, .2, .1);
            b.lfo (1, "Sine", "0.13", "Free").lfo (2, "Smooth random", "4 bars", "Free");
            b.mod (L1, "a_pos", .35, true).mod (L2, "b_pos", .3).mod (L2, "f1_cut", .08, true).mod (AT, "f1_cut", .2).mod (WHEEL, "a_w1a", .5).warp ("a", 1, "Bend +", 0);
            b.macro (1, "Bright", .35).macro (2, "Width", .4).macro (3, "Shimmer").macro (4, "Space", .5);
            b.mod (M1, "f1_cut", .4).mod (M2, "a_det", .3).mod (M2, "b_det", .3).mod (M3, "a_lvl", .2).mod (M4, "x02_p4", .5);
            b.fx (0, FX::chorus, 1, { .15, .4, .3, .3 }).fx (0, FX::delay, 0, { .45, .4, .4, .15 }).fx (0, FX::reverb, 0, { .85, .62, .14, .2 }).fx (0, FX::eq, 0, { .47, .49, .54, .8 });
        }
        void slowTide (Build& b)
        {
            b.osc ("a", "Soft Saw", .45, -8, 0, 7, .22, .8).osc ("b", "Notch Sweep", .1, -10, -1, 4, .15).sub ("Sine", -12);
            b.filter (1, "Ladder 24", 520, .2, .15).env (1, 1800, 3000, .85, 3200).lfo (1, "Breath", "8 bars", "Free").lfo (2, "Sine", "0.09", "Free");
            b.mod (L1, "f1_cut", .22).mod (L1, "b_pos", .8).mod (L2, "a_pan", .15, true).mod (WHEEL, "f1_cut", .25);
            b.macro (1, "Tide", .3).macro (2, "Drift", .2).macro (3, "Depth", .4).macro (4, "Space", .5);
            b.mod (M1, "f1_cut", .35).mod (M2, "a_det", .4).mod (M3, "sub_lvl", .3).mod (M4, "x01_p4", .5).vary (.1, .3, .25, .1);
            b.fx (0, FX::phaser, 1, { .1, .5, .45, .25 }).fx (0, FX::reverb, 3, { .8, .55, .15, .15 });
        }
        void paperClouds (Build& b)
        {
            b.osc ("a", "Flute Breath", .5, -7, 0, 3, .14).osc ("b", "Cluster Air", .4, -14, 1, 5, .3, .8).noise ("Breath", -26);
            b.filter (1, "Low 12", 3200, .05).env (1, 700, 2000, .75, 1900).lfo (1, "Smooth random", "2 bars", "Free").mod (L1, "b_pos", .5).mod (L1, "a_pos", .2).mod (VEL, "f1_cut", .1);
            b.macro (1, "Air", .3).macro (2, "Width", .5).macro (3, "Breath", .2).macro (4, "Space", .45).mod (M1, "b_lvl", .2).mod (M2, "b_wid", .5).mod (M3, "noi_lvl", .3).mod (M4, "x01_p4", .5);
            b.s ("b_wid", .5).vary (.05, .4, .2, .15).fx (0, FX::hyper, 1, { .3, .3, .5, .35 }).fx (0, FX::reverb, 1, { .75, .55, .1, .15 });
        }
        void copperChoir (Build& b)
        {
            b.osc ("a", "Choir Ahh", .2, -7, 0, 6, .2, .8).osc ("b", "Alto Morph", .3, -9, 0, 4, .16).osc ("c", "Bass Choir", .4, -12, -1, 2, .1);
            b.filter (1, "Low 12", 2600, .1).env (1, 420, 1500, .85, 1100).lfo (1, "Sine", "4.8").lfo (2, "Breath", "4 bars", "Free");
            b.s ("l1_rise", conv::msInv (900)).mod (L1, "a_pit", .003, true).mod (L1, "b_pit", .0025, true).mod (L2, "b_pos", .6).mod (L2, "a_pos", .4).mod (AT, "f1_cut", .2);
            b.macro (1, "Vowel", .2).macro (2, "Ensemble", .4).macro (3, "Low voices", .4).macro (4, "Space", .4).mod (M1, "a_pos", .6).mod (M1, "b_pos", .5).mod (M2, "a_det", .35).mod (M3, "c_lvl", .2).mod (M4, "x01_p4", .5);
            b.vary (.12, .35, .1, .15).fx (0, FX::chorus, 2, { .2, .35, .3, .3 }).fx (0, FX::reverb, 0, { .8, .55, .12, .12 });
        }

        //--- Bass ---------------------------------------------------------------------
        void rustBelt (Build& b)
        {
            b.osc ("a", "FM Growl", .35, -6, -1).osc ("b", "Reese Grit", .3, -10, -1, 3, .14).sub ("Sine", -8, -1);
            b.warp ("a", 1, "FM ← Osc B", .18).warp ("a", 2, "Tube", .35).filter (1, "Dirty ladder", 420, .3, .35, .45).env (1, 2, 500, .8, 90).env (2, 1, 260, .15, 120);
            b.mono (45).macro (1, "Open", .25).macro (2, "Rust", .3).macro (3, "Growl").macro (4, "Dirt", .3);
            b.mod (M1, "f1_cut", .4).mod (M2, "a_w1a", .5).mod (M3, "a_pos", .5).mod (M4, "x00_p1", .5).mod (WHEEL, "a_pos", .4).mod (VEL, "f1_cut", .12);
            b.s ("sub_direct", 1).fx (0, FX::dist, 0, { .2, .6, .55, .5 }).fx (0, FX::multi, 0, { .52, .5, .5, .4 });
        }
        void concreteSub (Build& b)
        {
            b.osc ("a", "Sub Blend", .12, -5, -1).s ("a_uni", 1).sub ("Triangle", -7, -1).filter (1, "Low 24", 300, .1, .2, .25).env (1, 3, 700, .9, 110).env (2, 1, 180, 0, 100);
            b.mono (60).macro (1, "Tone", .2).macro (2, "Punch", .3).macro (3, "Drive", .2).macro (4, "Harmonics", .1).mod (M1, "f1_cut", .35).mod (M2, "f1_env", .5).mod (M3, "x00_p1", .5).mod (M4, "a_pos", .6);
            b.fx (0, FX::od, 0, { .15, .5, .75, .5 }).fx (0, FX::util, 1, { .5, .75, .5, 0 });
        }
        void reeseAlloy (Build& b)
        {
            b.osc ("a", "Soft Saw", 1, -7, -1, 4, .32, .9).osc ("b", "Saw Stack", .5, -8, -1, 2, .35).s ("b_fin", 9).sub ("Sine", -9, -1);
            b.filter (1, "Ladder 24", 700, .25, .3).lfo (1, "Sine", "0.21", "Free").mod (L1, "f1_cut", .12, true).mod (L1, "b_pos", .3, true).env (1, 4, 800, .9, 140).mono (70);
            b.macro (1, "Open", .3).macro (2, "Beat", .3).macro (3, "Metal").macro (4, "Dirt", .25).warp ("a", 1, "RM ← Osc B", 0);
            b.mod (M1, "f1_cut", .4).mod (M2, "a_det", .4).mod (M3, "a_w1a", .8).mod (M4, "x00_p1", .5).mod (WHEEL, "f1_cut", .3).s ("sub_direct", 1);
            b.fx (0, FX::dist, 2, { .2, .65, .5, .4 }).fx (0, FX::phaser, 0, { .08, .4, .4, .2 }).fx (0, FX::multi, 1, { .5, .5, .5, .25 });
        }
        void nightBus (Build& b)
        {
            b.osc ("a", "Pulse Width", .3, -6, -1).osc ("b", "Warm Square", .4, -10, 0).sub ("Square", -13, -1).filter (1, "Acid ladder", 260, .45, .2, .4).env (1, 2, 420, .55, 120).env (2, 1, 240, .1, 120).mono (50, "Mono");
            b.lfo (1, "Triangle", "0.4", "Free").mod (L1, "a_pos", .25, true).macro (1, "Open", .3).macro (2, "Squelch", .3).macro (3, "Pluck", .3).macro (4, "Dirt", .1);
            b.mod (M1, "f1_cut", .4).mod (M2, "f1_res", .5).mod (M3, "f1_env", .4).mod (M4, "x00_p1", .6).mod (VEL, "f1_cut", .1).fx (0, FX::od, 1, { .12, .5, .75, .5 });
        }

        //--- Keys ---------------------------------------------------------------------
        void feltMorning (Build& b)
        {
            b.osc ("a", "Plucked String", .7, -5).osc ("b", "Sine to Saw", .02, -10, 0).noise ("Breath", -28).filter (1, "Low 12", 900, .05, 0, .35).env (1, 4, 2600, 0, 350).env (2, 1, 700, 0, 300);
            b.mod (VEL, "f1_cut", .3).mod (E3, "noi_lvl", .25).env (3, 1, 70, 0, 60).mod (RND, "a_pos", .1, true).macro (1, "Tone", .3).macro (2, "Hammer", .2).macro (3, "Tremble").macro (4, "Room", .35);
            b.lfo (1, "Sine", "5").mod (M1, "f1_cut", .35).mod (M2, "noi_lvl", .3).mod (L1, "a_lvl", .12, true, M3).mod (M4, "x01_p4", .5).vary (.03, .15, .1, .1);
            b.fx (0, FX::eq, 0, { .54, .48, .49, .75 }).fx (0, FX::reverb, 1, { .45, .35, .05, .08 });
        }
        void velvetTine (Build& b)
        {
            b.osc ("a", "Tine Keys", .3, -5).osc ("b", "FM Bells", .12, -16, 1).filter (1, "Low 6", 4200, 0).env (1, 1, 3200, 0, 300).env (2, 1, 900, 0, 200);
            b.mod (VEL, "a_pos", .45).mod (E2, "b_lvl", .25).mod (E2, "a_pos", .25).lfo (1, "Sine", "4.5", "Free").mod (L1, "a_pan", .3, true, M3).mod (L1, "b_pan", -.3, true, M3).mod (AT, "a_pit", .004);
            b.macro (1, "Bell", .3).macro (2, "Bark", .2).macro (3, "Auto-pan", .3).macro (4, "Room", .3).mod (M1, "b_lvl", .25).mod (M2, "x00_p1", .5).mod (M4, "x02_p4", .4).vary (.02, .1, 0, .08);
            b.fx (0, FX::od, 0, { .1, .6, .75, .4 }).fx (0, FX::chorus, 0, { .2, .35, .2, .3 }).fx (0, FX::reverb, 1, { .5, .4, .08, .08 });
        }

        //--- Leads --------------------------------------------------------------------
        void redWire (Build& b)
        {
            b.osc ("a", "Sync Saw", .25, -5).osc ("b", "Saw to Square", .2, -9, 0).s ("b_fin", 7).filter (1, "Low 24", 5200, .2, .2, .15).env (1, 3, 500, .85, 160).env (2, 1, 350, .3, 150).mono (65);
            b.lfo (1, "Sine", "5.4").s ("l1_rise", conv::msInv (700)).mod (L1, "a_pit", .006, true).mod (L1, "b_pit", .006, true).mod (E2, "a_pos", .4).macro (1, "Bite", .3).macro (2, "Sync", .2).macro (3, "Dirt", .3).macro (4, "Echo", .35);
            b.mod (M1, "f1_cut", .2).mod (M2, "a_pos", .6).mod (M3, "x00_p1", .5).mod (M4, "x01_p4", .5).mod (WHEEL, "a_pos", .4).fx (0, FX::dist, 0, { .15, .8, .5, .5 }).fx (0, FX::delay, 0, { .35, .4, .45, .08 }).fx (0, FX::reverb, 1, { .5, .4, .1, .1 });
        }
        void solderSpark (Build& b)
        {
            b.osc ("a", "Feedback Sine", .6, -5).osc ("b", "Bit Grid", .3, -13, 1).warp ("a", 1, "PD ← Osc B", .15).warp ("a", 2, "Linear fold", .15).filter (1, "Scream", 2600, .35, .2, .2).env (1, 2, 600, .8, 180).env (2, 1, 300, .2, 200).mono (40);
            b.lfo (1, "Triangle", "6").mod (L1, "a_pit", .008, true, WHEEL).macro (1, "Fold", .2).macro (2, "Spark", .25).macro (3, "Scream", .3).macro (4, "Echo", .3);
            b.mod (M1, "a_w2a", .6).mod (M2, "a_w1a", .5).mod (M3, "f1_res", .5).mod (M4, "x01_p4", .5).fx (0, FX::dist, 9, { .25, .75, .5, .4 }).fx (0, FX::delay, 2, { .35, .45, .4, .08 });
        }
        void neonThread (Build& b)
        {
            b.osc ("a", "Saw Stack", .35, -6, 0, 9, .26, .8).osc ("b", "Octave Saw", .6, -9, 0, 5, .2).osc ("c", "Pulse Width", .4, -14, 1, 3, .18).filter (1, "Low 12", 9000, .1).filter (2, "High 12", 180, 0).env (1, 3, 900, .8, 260);
            b.macro (1, "Bright", .4).macro (2, "Width", .4).macro (3, "Octave", .2).macro (4, "Space", .35).mod (M1, "f1_cut", .2).mod (M2, "a_det", .4).mod (M2, "b_det", .3).mod (M3, "c_lvl", .25).mod (M4, "x02_p4", .45).mod (VEL, "f1_cut", .06);
            b.vary (.04, .15, 0, .05).fx (0, FX::hyper, 0, { .4, .3, .5, .25 }).fx (0, FX::delay, 0, { .35, .35, .45, .15 }).fx (0, FX::reverb, 0, { .7, .45, .12, .1 }).fx (0, FX::multi, 1, { .5, .5, .5, .2 });
        }

        //--- Plucks -------------------------------------------------------------------
        void glassRain (Build& b)
        {
            b.osc ("a", "Glass Partials", .5, -6).osc ("b", "Church Bell", .5, -13, 1).filter (1, "Low 12", 2400, .1, 0, .3).filter (2, "High 12", 200, 0).env (1, 1, 700, 0, 700).env (2, 1, 300, 0, 300);
            b.mod (RND, "a_pos", .3, true).mod (RND, "a_pan", .25, true).mod (VEL, "f1_cut", .2).macro (1, "Bright", .3).macro (2, "Ice", .3).macro (3, "Length", .3).macro (4, "Rain", .5);
            b.mod (M1, "f1_cut", .3).mod (M2, "b_lvl", .25).mod (M3, "e1_d", .3).mod (M4, "x00_p4", .35).mod (M4, "x01_p4", .35).vary (.03, .4, .15, .2).fx (0, FX::delay, 0, { .35, .55, .45, .15 }).fx (0, FX::reverb, 4, { .75, .55, .1, .1 });
        }
        void copperPluck (Build& b)
        {
            b.osc ("a", "Plucked String", .3, -5, 0, 2, .08).osc ("b", "Warm Square", .5, -10, -1).filter (1, "Ladder 24", 500, .25, .1, .5).env (1, 1, 520, 0, 260).env (2, 1, 260, 0, 200);
            b.mod (VEL, "f1_env", .3).mod (SEQ, "f1_cut", .12, true).macro (1, "Open", .3).macro (2, "Snap", .3).macro (3, "Length", .25).macro (4, "Echo", .4).mod (M1, "f1_cut", .35).mod (M2, "f1_env", .4).mod (M3, "e1_d", .3).mod (M4, "x01_p4", .5);
            b.vary (.03, .2, .1, .1).fx (0, FX::chorus, 0, { .2, .3, .2, .25 }).fx (0, FX::delay, 1, { .35, .4, .4, .08 }).fx (0, FX::reverb, 1, { .5, .4, .08, .12 });
            const float steps[] { .5f, .8f, .3f, .65f, .45f, .9f, .2f, .6f };
            std::copy (std::begin (steps), std::end (steps), b.p.x.voiceSeq.begin());
        }

        //--- Sequences (Takt aus den LFOs) ----------------------------------------------
        void nightDrive (Build& b)
        {
            b.osc ("a", "Saw to Square", .3, -6, 0, 3, .15).osc ("b", "Pulse Width", .5, -10, -1).sub ("Sine", -10).filter (1, "Ladder 24", 380, .3, .2).env (1, 3, 800, .9, 200);
            b.lfo (1, "Stepped random", "1 bar", "Free").lfo (2, "Quarter pulse", "1/2", "Free").lfo (3, "Pump", "1/2", "Free").s ("l1_smo", .04).s ("l2_smo", .05);
            b.mod (L1, "f1_cut", .35).mod (L2, "f1_cut", .2).mod (L2, "bus3_lvl", -.2).macro (1, "Open", .3).macro (2, "Movement", .5).macro (3, "Dirt", .2).macro (4, "Echo", .4);
            b.mod (M1, "f1_cut", .35).mod (L1, "a_pos", .4, false, M2).mod (M3, "x00_p1", .5).mod (M4, "x01_p4", .5).fx (0, FX::dist, 0, { .1, .7, .5, .5 }).fx (0, FX::delay, 0, { .35, .45, .45, .06 }).fx (0, FX::reverb, 0, { .6, .4, .1, .1 });
        }
        void trainYard (Build& b)
        {
            b.osc ("a", "Wave Crush", .4, -6, -1).osc ("b", "Step Stairs", .3, -9, 0).noise ("Metal Ring", -24).warp ("a", 1, "Sync", .1).filter (1, "Band 12", 900, .35, .4).filter (2, "Comb +", 220, .5).s ("f2_mix", .35);
            b.lfo (1, "Gallop", "1 bar", "Free").lfo (2, "Stepped random", "2 bars", "Free").s ("l1_smo", .04).s ("l2_smo", .03).env (1, 2, 500, .9, 150);
            b.mod (L1, "a_lvl", .3).mod (L1, "b_lvl", .25).mod (L2, "f1_cut", .3).mod (L2, "a_w1a", .4).db ("a_lvl", -20).db ("b_lvl", -22);
            b.macro (1, "Open", .3).macro (2, "Clank", .3).macro (3, "Steam", .2).macro (4, "Yard", .3).mod (M1, "f1_cut", .3).mod (M2, "f2_mix", .6).mod (M3, "noi_lvl", .3).mod (M4, "x02_p4", .5);
            b.fx (0, FX::dist, 6, { .3, .7, .5, .5 }).fx (0, FX::multi, 1, { .52, .5, .5, .35 }).fx (0, FX::reverb, 2, { .4, .35, .06, .08 });
        }
        void pulseGarden (Build& b)
        {
            b.osc ("a", "Moving Peaks", .2, -7, 0, 4, .15).osc ("b", "Organ Drawbars", .4, -11, 1).filter (1, "Low 12", 1600, .2).env (1, 30, 1000, .85, 900);
            b.lfo (1, "Offbeat", "1 bar", "Free").lfo (2, "Triplet stab", "1/2", "Free").lfo (3, "Smooth random", "8 bars", "Free").s ("l1_smo", .06).s ("l2_smo", .06);
            b.mod (L1, "a_lvl", .28).mod (L2, "b_lvl", .3).db ("a_lvl", -20).db ("b_lvl", -26).mod (L3, "a_pos", .7).mod (L3, "f1_cut", .2).mod (L2, "b_pan", .3, true);
            b.macro (1, "Bright", .3).macro (2, "Width", .4).macro (3, "Pulse", .3).macro (4, "Garden", .5).mod (M1, "f1_cut", .35).mod (M2, "a_det", .3).mod (M3, "f1_res", .4).mod (M4, "x01_p4", .5);
            b.vary (.04, .3, .1, 0).fx (0, FX::delay, 0, { .35, .55, .4, .22 }).fx (0, FX::reverb, 0, { .8, .55, .12, .1 });
        }

        //--- FX -----------------------------------------------------------------------
        void signalLoss (Build& b)
        {
            b.osc ("a", "Bit Fall", .4, 0, -1, 3, .5).osc ("b", "Digital Ripple", .6, -3).noise ("Digital Hash", -16).filter (1, "Sample & hold", 3000, .2).filter (2, "Band 24", 1200, .4).env (1, 200, 2000, .9, 1500);
            b.lfo (1, "Triangle", "0.7", "Free").c ("l1_mode", "Chaos Lorenz").lfo (2, "Triangle", "1/8", "Free").c ("l2_mode", "Sample & hold").mod (L1, "f1_cut", .3, true).mod (L1, "f2_cut", .25, true).mod (L2, "a_pit", .2, true).mod (L2, "b_pos", .6).mod (L1, "a_pan", .4, true);
            b.macro (1, "Loss", .4).macro (2, "Static", .3).macro (3, "Chaos", .3).macro (4, "Space", .4).macro (5, "Motion", .3).mod (M1, "f1_cut", -.4).mod (M2, "noi_lvl", .3).mod (M3, "l1_rate", .4).mod (M4, "x02_p4", .5).mod (M5, "l2_rate", -.4);
            b.fx (0, FX::dist, 6, { .4, .7, .5, .6 }).fx (0, FX::shift, 2, { .1, .3, .5, .3 }).fx (0, FX::reverb, 2, { .7, .6, .1, .12 });
        }
        void riser88 (Build& b)
        {
            b.osc ("a", "Saw Stack", .6, -7, 0, 11, .35, .85).osc ("b", "Harmonic Sweep", 0, -10).noise ("White", -20).filter (1, "Low 24", 200, .3).filter (2, "High 12", 60, .1).env (1, 60, 1000, 1, 900).env (2, 7000, 1000, 1, 600).s ("e2_ca", .35);
            b.mod (E2, "f1_cut", .65).mod (E2, "f2_cut", .3).mod (E2, "a_pit", .25).mod (E2, "b_pit", .25).mod (E2, "b_pos", .9).mod (E2, "noi_lvl", .25).lfo (1, "Square", "1/16").mod (L1, "bus3_lvl", -.25, false, E2);
            b.macro (1, "Rise", 0).macro (2, "Width", .5).macro (3, "Noise", .3).macro (4, "Space", .5).macro (5, "Motion", .4).mod (M1, "e2_a", -.35).mod (M2, "a_det", .3).mod (M3, "noi_lvl", .2).mod (M4, "x01_p4", .5);
            b.fx (0, FX::flanger, 0, { .12, .6, .5, .3 }).fx (0, FX::reverb, 3, { .9, .6, .08, .12 });
        }
        void tapeGhost (Build& b)
        {
            b.osc ("a", "Whisper Tone", .5, -8, 0, 4, .4).osc ("b", "Frozen Noise", .3, -16, -1, 2, .3).noise ("Tape Hiss", -24).filter (1, "Formant A·E·I", 1000, .5).filter (2, "Low 12", 2200, .1).env (1, 1200, 2000, .9, 3500);
            b.lfo (1, "Triangle", "0.5", "Free").c ("l1_mode", "Chaos Rossler").lfo (2, "Smooth random", "4 bars", "Free").mod (L1, "a_pit", .012, true).mod (L1, "b_pit", .02, true).mod (L2, "f1_var", .9).mod (L2, "a_pos", .4);
            b.macro (1, "Voice", .3).macro (2, "Wobble", .3).macro (3, "Hiss", .3).macro (4, "Space", .6).macro (5, "Motion", .3).mod (M1, "f1_cut", .3).mod (M2, "a_det", .4).mod (M3, "noi_lvl", .3).mod (M4, "x01_p4", .5).mod (M5, "l2_rate", -.3);
            b.fx (0, FX::delay, 2, { .45, .6, .5, .3 }).fx (0, FX::reverb, 2, { .9, .65, .12, .15 }).fx (0, FX::filter, 0, { .8, .1, .15, 1 });
        }
    }

    std::vector<PresetInfo> factoryPresets()
    {
        std::vector<PresetInfo> all;
        const auto add = [&all] (const char* code, const char* name, const char* cat, juce::StringArray tags, int rating, const char* text, void (*fn) (Build&), double trim = 0.0)
        {
            PresetInfo i;
            i.code = code; i.name = name; i.category = cat; i.tags = std::move (tags); i.rating = rating; i.description = text;
            i.make = [fn, trim] { Build b; fn (b); b.db ("g_master", trim); return b.p; };    // trim: alle Presets etwa gleich laut
            all.push_back (i);
        };
        add ("PAD 014", "Glass Horizon", "Pads", { "Evolving", "Wide", "Bright" }, 5, "Slow glassy pad with a long release. Bright opens the filter, Space adds reverb.", glassHorizon, -2);
        add ("PAD 022", "Slow Tide", "Pads", { "Dark", "Evolving" }, 4, "Dark saw pad that swells over eight bars. Tide opens the filter.", slowTide, -2);
        add ("PAD 031", "Paper Clouds", "Pads", { "Soft", "Wide" }, 4, "Airy flute pad with breath. Air adds the upper layer.", paperClouds, -4);
        add ("PAD 040", "Copper Choir", "Pads", { "Vocal", "Warm" }, 3, "Three choir layers with slow vibrato. Vowel changes the mouth shape.", copperChoir, -1.5);
        add ("BASS 003", "Rust Belt", "Bass", { "Dark", "Mono", "Gritty" }, 5, "Mono FM bass with a clean sub. The mod wheel adds growl.", rustBelt);
        add ("BASS 009", "Concrete Sub", "Bass", { "Mono", "Sub" }, 4, "Plain sub bass. Harmonics makes it audible on small speakers.", concreteSub, 1);
        add ("BASS 017", "Reese Alloy", "Bass", { "Gritty", "Wide" }, 4, "Beating detuned saws over a clean sub. Metal adds ring modulation.", reeseAlloy, 2);
        add ("BASS 021", "Night Bus", "Bass", { "Dark", "Mono" }, 3, "Pulse bass with an acid filter. Squelch raises the resonance.", nightBus, 2);
        add ("KEYS 005", "Felt Morning", "Keys", { "Soft", "Warm" }, 4, "Soft felt keys that react to velocity. Hammer adds key noise.", feltMorning, -5);
        add ("KEYS 021", "Velvet Tine", "Keys", { "Warm", "Bright" }, 5, "Electric tines with auto-pan. Play harder for more bark.", velvetTine, -3);
        add ("LEAD 002", "Red Wire", "Leads", { "Bright", "Mono" }, 4, "Mono sync lead with glide. The mod wheel sweeps the sync.", redWire, 2);
        add ("LEAD 013", "Solder Spark", "Leads", { "Gritty", "Bright" }, 3, "Feedback lead with folding. The mod wheel adds vibrato.", solderSpark, 3);
        add ("LEAD 019", "Neon Thread", "Leads", { "Wide", "Bright" }, 4, "Wide stacked saws for chords and hooks. Width spreads the unison.", neonThread, 0);
        add ("PLK 004", "Glass Rain", "Plucks", { "Bright", "Arp" }, 4, "Short glass drops, each a little different. Rain feeds delay and reverb.", glassRain, 0);
        add ("PLK 011", "Copper Pluck", "Plucks", { "Warm", "Arp" }, 5, "Round pluck, the voice sequence changes the filter from note to note.", copperPluck, 2);
        add ("SEQ 007", "Night Drive", "Sequences", { "Arp", "Dark" }, 5, "Hold a chord: the LFOs play the pattern in time with the song.", nightDrive);
        add ("SEQ 012", "Train Yard", "Sequences", { "Gritty", "Arp" }, 3, "Galloping machine rhythm in time with the song. Clank adds the comb filter.", trainYard, 4);
        add ("SEQ 018", "Pulse Garden", "Sequences", { "Evolving", "Arp" }, 4, "Two pulsing layers against each other, straight and in triplets.", pulseGarden, -5);
        add ("FX 001", "Signal Loss", "FX", { "Gritty", "Evolving" }, 3, "Broken transmission driven by chaos. Motion changes the speed.", signalLoss, 5);
        add ("FX 006", "Riser 88", "FX", { "Wide", "Bright" }, 4, "Hold a note: rises for about seven seconds. Rise makes it faster.", riser88, 6);
        add ("FX 010", "Tape Ghost", "FX", { "Dark", "Soft" }, 3, "Whispering texture on worn tape. Voice moves the formants.", tapeGhost, 5);
        add ("INIT 000", "Init", "Init", {}, 0, "Empty patch: one saw, everything else off.", [] (Build& b) { b.osc ("a", "Basic Morph", .667, -6); });
        return all;
    }
}
