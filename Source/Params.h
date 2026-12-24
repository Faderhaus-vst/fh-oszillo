#pragma once

// FH Oszillo - Parameter, Listen (Warps, Filtertypen, Effekte, Modulationsquellen) und der Klangzustand.
//
// Alle Parameter liegen in fester Reihenfolge hintereinander; die Klangerzeugung greift über den Index zu
// (oscP (0, O::pos), filP (1, F::cut) ...). Stufenlose Parameter sind immer 0..1, die Umrechnung in Hz, ms, dB
// steht in conv:: und wird von DSP und Anzeige gemeinsam benutzt. IDs und Reihenfolge der Auswahl nie ändern.

#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include <atomic>
#include <cmath>
#include <vector>

namespace oz
{
    constexpr int numOsc = 3, numEnv = 4, numLfo = 10, numMacro = 8, numFil = 2, numChain = 3, fxPerChain = 8, maxMods = 64;

    namespace O { enum { on, type, oct, sem, fin, uni, det, bld, wid, pit, tbl, w1, w2, pos, w1a, w2a, pan, lvl, rnd,
                         route, s1, s2, direct, mute, solo, count }; }
    namespace S { enum { on, shape, oct, sem, fin, phase, rnd, lvl, pan, tone, drive, bal, route, s1, s2, direct, mute, solo, count }; }
    namespace N { enum { on, type, play, phase, rnd, start, key, drive, pit, lvl, pan, tone, wid, route, s1, s2, direct, mute, solo, count }; }
    namespace F { enum { on, type, key, var, pan, drive, fat, cut, res, env, mix, lvl, route, s1, s2, mute, solo, count }; }
    namespace E { enum { a, h, d, s, r, ca, cd, cr, legato, inv, loop, retrig, sync, count }; }
    namespace L { enum { rate, rise, smooth, phase, mode, trig, sync, dir, snap, grid, count }; }
    namespace X { enum { type, on, var, p1, p2, p3, p4, count }; }
    namespace B { enum { lvl, pan, route, mute, solo, count }; }
    namespace G { enum { master, voices, glide, uniMax, mode, glideCurve, glideAlways, stealSoft, cpuLimit, os, osOffline, interp, view, eco,
                         a4, bendUp, bendDn, tuning, filRoute, vcPitch, vcPan, vcCut, vcLevel, vcAttack, vcDetune, vcWarp, vcStart,
                         kbTrans, kbVel, kbKey, kbCurve, count }; }

    constexpr int oscBase = 0, subBase = oscBase + numOsc * O::count, noiBase = subBase + S::count, filBase = noiBase + N::count,
                  envBase = filBase + numFil * F::count, lfoBase = envBase + numEnv * E::count, macBase = lfoBase + numLfo * L::count,
                  fxBase = macBase + numMacro, busBase = fxBase + numChain * fxPerChain * X::count,
                  gloBase = busBase + 3 * B::count, numParams = gloBase + G::count;

    constexpr int oscP (int i, int f)            { return oscBase + i * O::count + f; }
    constexpr int subP (int f)                   { return subBase + f; }
    constexpr int noiP (int f)                   { return noiBase + f; }
    constexpr int filP (int i, int f)            { return filBase + i * F::count + f; }
    constexpr int envP (int i, int f)            { return envBase + i * E::count + f; }
    constexpr int lfoP (int i, int f)            { return lfoBase + i * L::count + f; }
    constexpr int macP (int i)                   { return macBase + i; }
    constexpr int fxP (int chain, int slot, int f) { return fxBase + (chain * fxPerChain + slot) * X::count + f; }
    constexpr int busP (int i, int f)            { return busBase + i * B::count + f; }   // 0 = Bus 1, 1 = Bus 2, 2 = Main
    constexpr int gloP (int f)                   { return gloBase + f; }

    //==============================================================================
    enum class Fmt { pct, biPct, db, pan, ms, hz, rate, deg, semis, gain, count };

    /** Umrechnung 0..1 -> Einheit. */
    namespace conv
    {
        /** Pegel: 0 dB bei 0.75, +8 dB bei 1, stumm bei 0. */
        inline float gain (float p)      { return p <= 0.001f ? 0.0f : std::pow (p * (1.0f / 0.75f), 3.2f); }
        inline float gainDb (float p)    { return 64.0f * std::log10 (p * (1.0f / 0.75f)); }
        /** Feste Skala +-24 dB für Effekt-Gains (0.75 = 0 dB): (p - 0.75) * 32. */
        inline float ms (float p)        { return 0.5f + 10000.0f * p * p * p; }
        inline float msInv (float t)     { return std::cbrt (juce::jmax (0.0f, t - 0.5f) / 10000.0f); }
        inline float hz (float p)        { return 20.0f * std::exp2 (p * 9.965784f); }          // 20 Hz .. 20 kHz
        inline float hzInv (float f)     { return std::log2 (f / 20.0f) / 9.965784f; }
        inline float lfoHz (float p)     { return 0.02f * std::exp2 (p * 11.0f); }              // 0.02 .. 41 Hz
        inline float glideMs (float p)   { return p <= 0.0005f ? 0.0f : 2000.0f * p * p; }
        constexpr int numDivs = 10;
        inline int div (float p)         { return juce::jlimit (0, numDivs - 1, (int) (p * (float) numDivs)); }
        inline float divBeats (int d)    { static const float b[] { 0.0625f, 0.125f, 0.25f, 0.5f, 1.0f, 2.0f, 4.0f, 8.0f, 16.0f, 32.0f }; return b[d]; }
        const char* divName (int d);
        juce::String text (Fmt, float p);
    }

    //==============================================================================
    /** Auswahl mit Unterkategorien: { "Shape", { "Bend +", ... } }, Name leer = direkt in der Liste. */
    struct Group { juce::String name; juce::StringArray items; };
    using Groups = std::vector<Group>;
    juce::StringArray flatten (const Groups&);

    enum class Warp { off, sync, bendP, bendM, bendPM, pwm, asymP, asymM, asymPM, flip, mirror, remap1, remap2, remap3, remap4, quantize, oddEven,
                      lowpass, highpass, dist0, distEnd = dist0 + 13,
                      fm0, fmEnd = fm0 + 6, pdSelf, pd0, pdEnd = pd0 + 6, am0, amEnd = am0 + 6, rm0, rmEnd = rm0 + 6, count };
    /** Quelle von FM/PD/AM/RM (n = 0..5) aus Sicht von Oszillator osc: 0..2 Osc, 3 Sub, 4 Noise, 5/6 Filter. */
    int warpSource (int osc, int n);
    const Groups& warpGroups (int osc);
    const Groups& tableGroups();
    const Groups& filterGroups();
    const Groups& noiseGroups();
    const Groups& scaleGroups();
    const juce::StringArray& subShapes();

    // Filtertypen (Reihenfolge von filterGroups())
    namespace FT { enum { low6, low12, low18, low24, high6, high12, high18, high24, band12, band24, peak, notch,
                          ladder, acid, diode, dirty, lowHigh, lowBand, bandHigh, lbh12, lbh24, morph,
                          combP, combM, flanger, phaser4, phaser8, allpass, formantAEI, formantOU, ring, sampleHold, warm, bright, scream, addBass, count }; }

    //==============================================================================
    // Effekte
    namespace FX { enum { none, dist, od, comp, multi, eq, filter, chorus, flanger, phaser, hyper, shift, delay, reverb, util, split, count }; }
    struct FxDef
    {
        const char* id; const char* name; juce::uint32 colour;
        juce::StringArray variants;
        const char* knobs[4]; float defaults[4]; Fmt fmts[4];
        const char* screen;
        float presets[4][4];      // Subtle, Wide, Extreme, Lo-fi
    };
    const FxDef& fxDef (int type);

    //==============================================================================
    // Modulation
    namespace Src { enum { env = 0, lfo = 4, macro = 14, oscA = 22, sub = 25, noise = 26, fil = 27, velocity = 29, note, aftertouch, modWheel, pitchBend,
                           mpeSlide, mpePress, random, voiceSeq, clipLane, count }; }
    const Groups& sourceGroups();
    juce::String sourceName (int);
    juce::uint32 sourceColour (int);
    enum class ModCurve { linear, expo, log, s, steps, count };

    struct Mod
    {
        int src = Src::lfo, dst = -1;      // dst = Parameterindex
        float amount = 0.25f;
        int curve = 0, via = -1;
        bool on = true, bipolar = false;
        bool operator== (const Mod& o) const
        { return src == o.src && dst == o.dst && amount == o.amount && curve == o.curve && via == o.via && on == o.on && bipolar == o.bipolar; }
    };
    struct LfoPoint
    {
        float x, y, c;                     // c = Biegung des Abschnitts bis zum nächsten Punkt, -1..1
        bool operator== (const LfoPoint& o) const { return x == o.x && y == o.y && c == o.c; }
    };
    using LfoShape = std::vector<LfoPoint>;
    constexpr int maxLfoPoints = 64;

    /** Verlauf eines gebogenen Abschnitts 0..1 -> 0..1 (quadratische Bezier-Kurve wie im Entwurf). */
    inline float bend (float u, float c)
    {
        if (std::abs (c) < 0.01f) return u;
        const float b = 1.0f - c;
        const float t = (std::sqrt (juce::jmax (0.0f, b * b + 4.0f * c * u)) - b) / (2.0f * c);
        return t * (1.0f - t) * (1.0f + c) + t * t;
    }

    const Groups& lfoShapeGroups();
    /** Punkte einer Werksform; leer bei "Custom" und den Oszillator-Formen (die baut der Processor). */
    LfoShape lfoShape (const juce::String& name);

    //==============================================================================
    /** Alles, was kein Host-Parameter ist. */
    struct Extras
    {
        std::vector<Mod> mods;
        std::array<LfoShape, numLfo> lfo;
        std::array<juce::String, numLfo> lfoName;
        std::array<juce::String, numMacro> macroName;
        std::array<float, 8> voiceSeq;
        int voiceSeqDst = -1;
        Extras();
        bool operator== (const Extras& o) const
        { return mods == o.mods && lfo == o.lfo && lfoName == o.lfoName && macroName == o.macroName && voiceSeq == o.voiceSeq && voiceSeqDst == o.voiceSeqDst; }
    };

    /** Vollständiger Klang (für Presets, Rückgängig, Projekt): Werte in Einheit des Parameters. */
    struct Patch
    {
        std::array<float, numParams> v {};
        Extras x;
        bool operator== (const Patch& o) const { return v == o.v && x == o.x; }
    };
    Patch defaultPatch();
    std::unique_ptr<juce::XmlElement> toXml (const Patch&);
    Patch patchFromXml (const juce::XmlElement&);

    //==============================================================================
    enum class Kind { cont, integer, choice, toggle };
    struct Def
    {
        juce::String id, name;             // name: für den Host, z.B. "Osc A Position"
        juce::String group, label;         // für die Mod-Matrix, z.B. "Osc A" / "Position"
        Kind kind = Kind::cont;
        float def = 0.0f, lo = 0.0f, hi = 1.0f;
        juce::StringArray choices;
        Fmt fmt = Fmt::pct;
        bool mod = false;                  // Ziel der Modulation
        bool sound = true;                 // gehört zum Preset (sonst nur Projekt)
        juce::String unit;                 // integer
        float toNorm (float x) const       { return juce::jlimit (0.0f, 1.0f, (x - lo) / juce::jmax (1.0e-6f, hi - lo)); }
        float fromNorm (float n) const     { const float x = lo + juce::jlimit (0.0f, 1.0f, n) * (hi - lo); return kind == Kind::cont ? x : std::round (x); }
    };
    const std::vector<Def>& defs();
    int indexOf (const juce::String& id);  // -1 = unbekannt

    /** Host-Parameter: hält den Wert in Einheit (0..1 bei stufenlosen). */
    class Param : public juce::AudioProcessorParameterWithID
    {
    public:
        explicit Param (int index);
        const int index;
        const Def& def;
        std::atomic<float> value;

        float get() const                               { return value.load (std::memory_order_relaxed); }
        float getValue() const override                 { return def.toNorm (get()); }
        void setValue (float n) override                { value.store (def.fromNorm (n), std::memory_order_relaxed); }
        float getDefaultValue() const override          { return def.toNorm (def.def); }
        int getNumSteps() const override                { return def.kind == Kind::cont ? AudioProcessorParameter::getNumSteps() : (int) (def.hi - def.lo) + 1; }
        bool isDiscrete() const override                { return def.kind != Kind::cont; }
        bool isBoolean() const override                 { return def.kind == Kind::toggle; }
        juce::String getText (float n, int) const override;
        float getValueForText (const juce::String&) const override;
        void setReal (float x)                          { const float n = def.toNorm (x); if (n != getValue()) setValueNotifyingHost (n); }
    };
    juce::String valueText (int index, float value);
}
