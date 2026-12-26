#pragma once

// Schreibhilfe für gebaute Presets (Werks-Presets in Presets.cpp, Preset-Pack in Tools/StarterPack.cpp).

#include "Processor.h"

namespace oz
{
    inline namespace build
    {
        using juce::String;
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
        [[maybe_unused]] constexpr int E2 = Src::env + 1, E3 = Src::env + 2, L1 = Src::lfo, L2 = Src::lfo + 1, L3 = Src::lfo + 2, M1 = Src::macro, M2 = M1 + 1, M3 = M1 + 2, M4 = M1 + 3, M5 = M1 + 4,
                      VEL = Src::velocity, WHEEL = Src::modWheel, AT = Src::aftertouch, SEQ = Src::voiceSeq, RND = Src::random;
    }
}
