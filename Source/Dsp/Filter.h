#pragma once

// Filter der Stimmen und des Filter-Effekts: 36 Typen (FT in Params.h), stereo.
// Außerdem: Wellenformer (Warps, Verzerrer-Effekte) und Halbband-Filter fürs Oversampling.

#include "../Params.h"

namespace oz
{
    /** Zustandsvariablen-Filter (TPT), 12 dB/Okt. */
    struct Svf
    {
        float ic1 = 0, ic2 = 0;
        void reset() { ic1 = ic2 = 0; }
        /** g = tan (pi f / fs), k = 1/Q */
        inline void tick (float x, float g, float k, float& low, float& band, float& high)
        {
            const float a1 = 1.0f / (1.0f + g * (g + k)), v3 = x - ic2;
            const float v1 = a1 * ic1 + g * a1 * v3, v2 = ic2 + g * v1;
            ic1 = 2.0f * v1 - ic1; ic2 = 2.0f * v2 - ic2;
            low = v2; band = v1; high = x - k * v1 - v2;
        }
    };
    struct OnePole
    {
        float z = 0;
        void reset() { z = 0; }
        /** G = g / (1 + g) */
        inline float low (float x, float G) { const float v = (x - z) * G, y = v + z; z = y + v; return y; }
    };

    /** Rationale tanh-Näherung, glatt begrenzt auf +-1. */
    inline float softTanh (float x)
    {
        x = juce::jlimit (-3.0f, 3.0f, x);
        return x * (27.0f + x * x) / (27.0f + 9.0f * x * x);
    }

    /** Wellenformer: kind in der Reihenfolge der Warp-Verzerrungen (0 Tube .. 13 Soft sat), amt 0..1. */
    float shape (int kind, float x, float amt);
    void shapeBlock (int kind, float* x, int n, float amt);

    class VoiceFilter
    {
    public:
        struct Settings { int type = 0; float hz = 1000, res = 0, drive = 0, fat = 0, var = 0, mix = 1; };

        void prepare (double sampleRate);
        void reset();
        void process (const Settings&, float* L, float* R, int n);

    private:
        double fs = 96000;
        float gLast = -1, kLast = 0;
        int typeLast = -1;
        struct Channel
        {
            Svf a, b, c, d;
            OnePole p[4], hp, low;
            float fb = 0, held = 0, ap[8] {};
        };
        Channel ch[2];
        std::vector<float> delay[2];
        int write = 0, mask = 0;
        double phase = 0;
    };

    /** Halbband-Filter aus Allpässen (Polyphase, elliptisch), 8 Koeffizienten: über 90 dB Sperrdämpfung ab 0.27 fs. */
    class HalfBand
    {
    public:
        HalfBand();
        void reset();
        /** 2n -> n Werte, darf am Platz arbeiten. */
        void down (const float* in, float* out, int n);
        /** n -> 2n Werte (nicht am Platz). */
        void up (const float* in, float* out, int n);
        static constexpr int coefs = 8;
    private:
        float x[2][coefs / 2] {}, y[2][coefs / 2] {};
        inline float path (int p, float v);
    };
}
