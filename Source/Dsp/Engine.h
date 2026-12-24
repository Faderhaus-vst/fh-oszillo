#pragma once

// Klangerzeugung von FH Oszillo: Stimmen (3 Wavetable-Oszillatoren, Sub, Rauschen, 2 Filter, 4 Hüllkurven, 10 LFOs),
// Mod-Matrix, Busse und Effekt-Rack.
//
// Gerechnet wird in Abschnitten von höchstens 32 Samples; Modulation und Hüllkurven laufen mit dieser Rate, Pegel werden
// innerhalb des Abschnitts gerade verbunden. Oszillatoren und Filter laufen überabgetastet (1x bis 8x), die Effekte nicht.

#include "Filter.h"
#include "Fx.h"
#include "Wavetables.h"

namespace oz
{
    /** Alles, was der Message-Thread vorbereitet: Mod-Matrix, LFO-Tabellen, Wavetables. Wird nur als Ganzes getauscht. */
    struct Compiled
    {
        static constexpr int lfoSize = 1024;
        std::vector<Mod> mods;                  // nur aktive Plätze mit Ziel
        std::vector<int> dests;                 // Ziele ohne Doppelte
        std::array<bool, numLfo> lfoUsed {};
        std::array<std::array<std::array<float, lfoSize + 2>, 2>, numLfo> lfo {};   // [LFO][0 = Normal, 1 = Path]
        std::array<float, 8> voiceSeq {};
        int voiceSeqDst = -1;
        WavetablePtr table[numOsc], sub;
        NoisePtr noise;
        int noiseType = -1, tableIndex[numOsc] { -1, -1, -1 };
    };
    void renderLfo (const LfoShape&, std::array<std::array<float, Compiled::lfoSize + 2>, 2>&);

    struct Rack
    {
        std::shared_ptr<const Compiled> patch;
        std::shared_ptr<Fx> fx[numChain][fxPerChain];
    };

    struct Transport { double bpm = 120.0, ppq = 0.0; bool playing = false; };

    /** Was die Oberfläche anzeigt (ein Thread schreibt, der andere liest). */
    struct UiState
    {
        std::array<std::atomic<float>, 10> meter {};      // Osc A B C, Sub, Noise, F1, F2, Bus 1, Bus 2, Main
        std::array<std::atomic<float>, numOsc> pos {};
        std::array<std::atomic<float>, numLfo> lfoPhase {}, lfoValue {};
        std::array<std::atomic<float>, numEnv> envPos {};  // Stufe + Anteil (0..1 A, 1..2 H, 2..3 D, 3 S, 4..5 R), -1 aus
        std::array<std::atomic<float>, numFil> cut {};
        std::atomic<int> voices { 0 };
    };

    class Engine
    {
    public:
        static constexpr int maxBlock = 32, maxOs = 8, maxPoly = 64, numVoices = maxPoly + 12, numSources = 7;

        Engine();
        ~Engine();
        /** Werte der Host-Parameter (Einheiten wie Param::value). */
        void setParameters (const std::array<const std::atomic<float>*, numParams>& p) { raw = p; }
        void prepare (double sampleRate, int oversampling);
        void reset();
        /** Nach dem Laden eines Klangs: Werte ohne Glätten übernehmen. */
        void snap()                          { snapNext = true; }
        void process (float* L, float* R, int n, const juce::MidiBuffer&, const Transport&, const Rack&);
        int oversampling() const             { return os; }
        double sampleRate() const            { return fs; }

        UiState ui;

    private:
        struct Voice;
        struct Lfo { double ph = 0; float hold = 0.5f, sx = .1f, sy = .1f, sz = 20.0f, smooth = 0, out = 0; int step = -1; bool fresh = true; };

        // MIDI
        void handle (const juce::MidiMessage&);
        void noteOn (int channel, int note, float velocity);
        void noteOff (int channel, int note);
        void releaseNote (Voice&);
        void trigger (Voice&, bool legatoNote, bool fresh);
        Voice& allocate();
        float notePitch (int note) const;
        float velocityCurve (float) const;

        // Klang
        void render (float* L, float* R, int n);
        void updateValues (int n);
        void evalMods (const float* src, const float* rise, float* mod);
        float lfoStep (Lfo&, int i, const float* mod, float dt, bool isGlobal);
        void renderVoice (Voice&, int n);
        void renderSource (Voice&, int k, int n);
        void renderOsc (Voice&, int o, int n);
        void renderSub (Voice&, int n);
        void renderNoise (Voice&, int n);
        void runChain (int chain, float* L, float* R, int n);
        float vP (const Voice&, int i) const;
        float gP (int i) const               { return juce::jlimit (0.0f, 1.0f, val[(size_t) i] + gmod[(size_t) i]); }
        int iv (int i) const                 { return (int) val[(size_t) i]; }
        bool bv (int i) const                { return val[(size_t) i] > 0.5f; }

        std::array<const std::atomic<float>*, numParams> raw {};
        std::array<float, numParams> val {}, gmod {};
        std::array<float, Src::count> gsrc {};
        std::array<float, numLfo> grise {};
        std::array<Lfo, numLfo> glfo;
        std::vector<std::unique_ptr<Voice>> voices;
        const Rack* rack = nullptr;
        const Compiled* cp = nullptr;
        Transport tp;
        double fs = 48000, fsOs = 96000, ppqNow = 0;
        int os = 2;
        bool snapNext = true;
        juce::uint64 counter = 0;
        int seqCounter = 0;
        Voice* leader = nullptr;
        juce::Random rng;

        // Spielhilfen
        std::array<float, 16> bend {}, pressure {}, slide {};
        std::array<bool, 16> sustain {};
        float wheel = 0, lastPitch = -1;
        std::array<int, 128> held {};              // gedrückte Tasten in Reihenfolge (Mono)
        int numHeld = 0, heldTotal = 0;
        std::array<bool, 128> keyDown {};

        // Arbeitspuffer (überabgetastet)
        static constexpr int maxOsBlock = maxBlock * maxOs;
        struct Stereo { alignas (32) float l[maxOsBlock], r[maxOsBlock]; };
        std::array<Stereo, 4> bus;                 // Main, Bus 1, Bus 2, Direct
        std::array<Stereo, 4> vbus; int vbusUsed = 0;
        std::array<Stereo, 2> fin; int finUsed = 0;
        std::array<Stereo, 5> sbuf;                // Ausgang der Quellen nach Pegel und Pan
        alignas (32) float mono[numSources][maxOsBlock];
        int done = 0, busy = 0, sounding = 0;
        std::array<float, 10> meterAcc {};
        HalfBand hb[4][2][3];
        int silent = 0;
        float dcX[2] {}, dcY[2] {};
    };
}
