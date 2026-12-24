#include "Fx.h"

namespace oz
{
    namespace
    {
        constexpr float pi = juce::MathConstants<float>::pi, tau = juce::MathConstants<float>::twoPi;
        constexpr int maxN = 64;

        inline float dbGain (float db)                       { return std::pow (10.0f, db / 20.0f); }
        inline float coef (float ms, double fs)              { return 1.0f - std::exp (-1000.0f / (juce::jmax (0.01f, ms) * (float) fs)); }
        inline float lpG (float hz, double fs)               { const float g = std::tan (pi * juce::jlimit (5.0f, (float) fs * 0.45f, hz) / (float) fs); return g / (1.0f + g); }
        inline float svfG (float hz, double fs)              { return std::tan (pi * juce::jlimit (5.0f, (float) fs * 0.45f, hz) / (float) fs); }

        /** Ringpuffer mit gebrochener Verzögerung. */
        struct Line
        {
            std::vector<float> b; int m = 0, w = 0;
            void size (int n)                                { const int s = juce::nextPowerOfTwo (n + 4); b.assign ((size_t) s, 0.0f); m = s - 1; w = 0; }
            void push (float x)                              { b[(size_t) (w & m)] = x; ++w; }
            /** d >= 1: Wert vor d Schritten (nach push ist d = 1 der jüngste). */
            float read (float d) const
            {
                d = juce::jlimit (1.0f, (float) m - 2.0f, d);
                const int i = (int) d; const float f = d - (float) i;
                const float a = b[(size_t) ((w - i) & m)], c = b[(size_t) ((w - i - 1) & m)];
                return a + f * (c - a);
            }
        };
        struct Dc { float x = 0, y = 0; float tick (float v) { y = v - x + 0.9995f * y; x = v; return y; } };

        //==============================================================================
        struct Dist : Fx
        {
            HalfBand up[2], down[2]; OnePole tone[2]; Dc dc[2]; float held[2] {}, count = 0, d = -1;
            void settle() override { d = -1; }
            void process (float* L, float* R, int n, int var, const float* p, double) override
            {
                static const int kinds[] { 0, 3, 4, 5, 6, 7, -1, 8, 9, 10 };
                const bool od = type == FX::od;
                const int kind = od ? (var == 0 ? 12 : var == 1 ? 11 : 2) : kinds[juce::jlimit (0, 9, var)];
                if (d < 0) d = p[0];
                const float tG = lpG (conv::hz (0.45f + 0.55f * p[1]), fs), bias = od ? 0.0f : (p[2] - 0.5f) * 0.8f, mix = p[3], level = od ? conv::gain (p[2]) : 1.0f;
                float* io[2] { L, R };
                const float d0 = d, step = (p[0] - d) / (float) n;
                const float c0 = count;
                for (int c = 0; c < 2; ++c)
                {
                    float wet[2 * maxN];
                    if (kind < 0)                              // Downsample
                    {
                        const float ratio = std::exp2 (p[0] * 6.0f), q = std::exp2 (14.0f - 9.0f * p[0]);
                        float k = c0;
                        for (int i = 0; i < n; ++i) { k += 1.0f; if (k >= ratio) { k -= ratio; held[c] = std::round ((io[c][i] + bias * 0.1f) * q) / q; } wet[i] = held[c]; }
                        if (c == 1) count = juce::jmin (k, 64.0f);
                    }
                    else
                    {
                        float hi[2 * maxN];
                        up[c].up (io[c], hi, n);
                        for (int i = 0; i < 2 * n; ++i)
                        {
                            const float a = d0 + step * 0.5f * (float) i, x = hi[i] * (1.0f + 2.0f * a) + bias;
                            hi[i] = shape (kind, x, od ? 0.15f + 0.85f * a : a) / (1.0f + 0.9f * a);
                        }
                        down[c].down (hi, wet, n);
                    }
                    for (int i = 0; i < n; ++i) io[c][i] += mix * (tone[c].low (dc[c].tick (wet[i]), tG) * level - io[c][i]);
                }
                d = p[0];
            }
        };

        //==============================================================================
        struct Comp : Fx
        {
            float env = 0;
            void process (float* L, float* R, int n, int var, const float* p, double) override
            {
                const float th = -48.0f + p[0] * 48.0f, ratio = 1.0f + p[1] * p[1] * 19.0f, knee = var == 0 ? 6.0f : var == 1 ? 12.0f : 2.0f;
                const float at = coef (juce::jmax (0.05f, conv::ms (p[2]) * (var == 2 ? 0.5f : 1.0f)), fs), re = coef (juce::jmax (5.0f, conv::ms (p[3])), fs);
                const float slope = 1.0f / ratio - 1.0f, makeup = -th * 0.5f * -slope;
                for (int i = 0; i < n; ++i)
                {
                    const float x = juce::jmax (std::abs (L[i]), std::abs (R[i]));
                    const float over = juce::Decibels::gainToDecibels (x, -100.0f) - th;
                    const float gr = over < -knee * 0.5f ? 0.0f : over > knee * 0.5f ? slope * over : slope * (over + knee * 0.5f) * (over + knee * 0.5f) / (2.0f * knee);
                    env += (gr < env ? at : re) * (gr - env);
                    const float g = dbGain (env + makeup);
                    L[i] *= g; R[i] *= g;
                    if (var == 2) { L[i] = softTanh (L[i] * 1.2f); R[i] = softTanh (R[i] * 1.2f); }
                }
            }
        };

        /** Linkwitz-Riley-Weiche 24 dB. */
        struct Lr4
        {
            Svf a, b, c;
            void split (float x, float g, float& lo, float& hi)
            {
                constexpr float k = 1.41421356f;
                float l, m, h, l2, m2, h2;
                a.tick (x, g, k, l, m, h); b.tick (l, g, k, l2, m2, h2); lo = l2;
                c.tick (h, g, k, l2, m2, h2); hi = h2;
            }
        };

        struct Multi : Fx
        {
            Lr4 x1[2], x2[2], ap[2]; float env[3] {};
            void process (float* L, float* R, int n, int var, const float* p, double) override
            {
                const float g1 = svfG (140.0f, fs), g2 = svfG (2600.0f, fs), depth = p[3];
                const float at[3] { coef (15, fs), coef (6, fs), coef (2, fs) }, re[3] { coef (180, fs), coef (120, fs), coef (80, fs) };
                const float gain[3] { dbGain ((p[0] - 0.5f) * 48.0f), dbGain ((p[1] - 0.5f) * 48.0f), dbGain ((p[2] - 0.5f) * 48.0f) };
                const float th = var == 0 ? -20.0f : -26.0f, lowTh = -44.0f;
                for (int i = 0; i < n; ++i)
                {
                    float b[2][3], in[2] { L[i], R[i] };
                    for (int c = 0; c < 2; ++c)
                    {
                        float lo, hi, m, h, l2, h2;
                        x1[c].split (in[c], g1, lo, hi); x2[c].split (hi, g2, m, h); ap[c].split (lo, g2, l2, h2);
                        b[c][0] = l2 + h2; b[c][1] = m; b[c][2] = h;
                    }
                    L[i] = R[i] = 0;
                    for (int k = 0; k < 3; ++k)
                    {
                        const float x = juce::jmax (std::abs (b[0][k]), std::abs (b[1][k])), db = juce::Decibels::gainToDecibels (x, -90.0f);
                        float gr = 0;
                        if (db > th) gr = (var == 0 ? -0.6f : -0.85f) * (db - th);
                        else if (var == 1 && db < lowTh && db > -80.0f) gr = juce::jmin (18.0f, (lowTh - db) * 0.6f);
                        env[k] += (gr < env[k] ? at[k] : re[k]) * (gr - env[k]);
                        const float g = dbGain (env[k] * depth + (var == 1 ? 9.0f : 4.0f) * depth) * gain[k];
                        L[i] += b[0][k] * g; R[i] += b[1][k] * g;
                    }
                }
            }
        };

        //==============================================================================
        struct Eq : Fx
        {
            Svf f[2][3];
            void process (float* L, float* R, int n, int var, const float* p, double) override
            {
                float db[3]; for (int k = 0; k < 3; ++k) db[k] = (p[k] - 0.5f) * 48.0f;
                if (var == 1) { const float t = juce::jlimit (-24.0f, 24.0f, db[2] - db[0]) * 0.5f; db[0] = -t; db[2] = t; }
                const float gLo = svfG (var == 1 ? 650.0f : 110.0f, fs), gMid = svfG (900.0f, fs), gHi = svfG (var == 1 ? 650.0f : 6500.0f, fs), out = conv::gain (p[3]);
                const float aLo = std::pow (10.0f, db[0] / 40.0f), aMid = std::pow (10.0f, db[1] / 40.0f), aHi = std::pow (10.0f, db[2] / 40.0f);
                float* io[2] { L, R };
                for (int c = 0; c < 2; ++c)
                    for (int i = 0; i < n; ++i)
                    {
                        float x = io[c][i], lo, bd, hi;
                        constexpr float k = 1.41421356f;
                        f[c][0].tick (x, gLo / std::sqrt (aLo), k, lo, bd, hi); x = x + k * (aLo - 1.0f) * bd + (aLo * aLo - 1.0f) * lo;
                        const float km = 1.2f / aMid; f[c][1].tick (x, gMid, km, lo, bd, hi); x = x + km * (aMid * aMid - 1.0f) * bd;
                        f[c][2].tick (x, gHi * std::sqrt (aHi), k, lo, bd, hi); x = aHi * aHi * x + k * (1.0f - aHi) * aHi * bd + (1.0f - aHi * aHi) * lo;
                        io[c][i] = x * out;
                    }
            }
        };

        struct Filt : Fx
        {
            VoiceFilter f; bool ready = false;
            void process (float* L, float* R, int n, int var, const float* p, double) override
            {
                if (! ready) { f.prepare (fs); ready = true; }
                static const int types[] { FT::low24, FT::high12, FT::band12, FT::combP };
                f.process ({ types[juce::jlimit (0, 3, var)], conv::hz (p[0]), p[1], p[2], 0.0f, 0.2f, p[3] }, L, R, n);
            }
        };

        //==============================================================================
        /** Chorus, Flanger und Hyper / Dimension: modulierte kurze Verzögerungen. */
        struct ModDelay : Fx
        {
            Line line[2]; float ph = 0, fb[2] {}, depthNow = -1, baseNow = -1;
            void settle() override { baseNow = -1; }
            void process (float* L, float* R, int n, int var, const float* p, double) override
            {
                if (line[0].b.empty()) for (auto& l : line) l.size ((int) (fs * 0.09));
                const float ms = (float) fs * 0.001f, mix = p[3];
                const bool flange = type == FX::flanger, hyper = type == FX::hyper;
                const float rate = hyper ? 0.05f + 2.0f * p[0] * p[0] : 0.03f + 6.0f * p[0] * p[0];
                const float depth = (hyper ? (var == 1 ? 0.35f : 0.3f + 2.2f * p[1]) : flange ? 0.05f + 4.5f * p[1] : 0.2f + 6.0f * p[1] * p[1]) * ms;
                const float base = (hyper ? 4.0f + 14.0f * p[2] : flange ? (var == 1 ? 3.0f : 0.4f) : 3.0f + 22.0f * p[2]) * ms;
                if (baseNow < 0) { baseNow = base; depthNow = depth; }
                const int voices = hyper ? (var == 1 ? 2 : 4) : flange ? 1 : var + 1;
                const float fbk = flange ? (p[2] * 2.0f - 0.0f) * 0.47f : 0.0f, inc = rate / (float) fs;
                for (int i = 0; i < n; ++i)
                {
                    baseNow += 0.0008f * (base - baseNow); depthNow += 0.0008f * (depth - depthNow);
                    ph += inc; if (ph >= 1.0f) ph -= 1.0f;
                    const float in[2] { L[i], R[i] };
                    line[0].push (in[0] + softTanh (fb[0] * fbk)); line[1].push (in[1] + softTanh (fb[1] * fbk));
                    float out[2];
                    for (int c = 0; c < 2; ++c)
                    {
                        float s = 0;
                        for (int v = 0; v < voices; ++v)
                        {
                            const float o = ph + (float) c * 0.25f + (float) v / (float) voices, sweep = 0.5f + 0.5f * std::sin (tau * o);
                            const float spread = 1.0f + 0.27f * (float) v;
                            s += line[(hyper || voices > 1) && (v & 1) ? 1 - c : c].read (1.0f + baseNow * (hyper ? spread * 0.6f : spread) + depthNow * sweep);
                        }
                        fb[c] = s;
                        out[c] = s / std::sqrt ((float) voices);
                    }
                    if (flange && var == 1)      // durch Null: das trockene Signal liegt in der Mitte des Wegs
                    {
                        const float mid = 1.0f + baseNow + depthNow * 0.5f;
                        L[i] = line[0].read (mid) * (1.0f - mix * 0.5f) - out[0] * mix; R[i] = line[1].read (mid) * (1.0f - mix * 0.5f) - out[1] * mix;
                    }
                    else if (hyper && var == 1) { L[i] = in[0] + mix * (out[0] - 0.6f * out[1]); R[i] = in[1] + mix * (out[1] - 0.6f * out[0]); }
                    else { L[i] = in[0] + mix * (out[0] - (flange ? 0.3f : 0.7f) * in[0]); R[i] = in[1] + mix * (out[1] - (flange ? 0.3f : 0.7f) * in[1]); }
                }
            }
        };

        struct Phaser : Fx
        {
            float ap[2][12] {}, fb[2] {}, ph = 0;
            void process (float* L, float* R, int n, int var, const float* p, double) override
            {
                const int stages = var == 0 ? 4 : var == 1 ? 8 : 12;
                const float inc = (0.02f + 5.0f * p[0] * p[0]) / (float) fs, mix = p[3];
                float* io[2] { L, R };
                float a[2][2];
                for (int c = 0; c < 2; ++c)
                    for (int e = 0; e < 2; ++e)
                    {
                        const float s = std::sin (tau * (ph + inc * (float) (e * n) + (float) c * 0.2f));
                        const float g = svfG (conv::hz (juce::jlimit (0.05f, 0.98f, p[2] + s * 0.3f * p[1])), fs);
                        a[c][e] = (g - 1.0f) / (g + 1.0f);
                    }
                for (int c = 0; c < 2; ++c)
                    for (int i = 0; i < n; ++i)
                    {
                        const float k = a[c][0] + (a[c][1] - a[c][0]) * (float) i / (float) n, x = io[c][i];
                        float v = x + 0.55f * fb[c];
                        for (int s = 0; s < stages; ++s) { const float o = k * v + ap[c][s]; ap[c][s] = v - k * o; v = o; }
                        fb[c] = softTanh (v);
                        io[c][i] = x + mix * (v - 0.35f * x * mix);
                    }
                ph += inc * (float) n; ph -= std::floor (ph);
            }
        };

        /** Frequenzverschieber: 90-Grad-Netzwerk aus zwei Allpassketten. */
        struct Shift : Fx
        {
            float xz[2][2][4][2] {}, yz[2][2][4][2] {}, last[2] {}, fb[2] {}; double ph[2] {};
            float chain (int c, int k, float v)
            {
                static const float co[2][4] { { 0.6923878f, 0.9360654322959f, 0.9882295226860f, 0.9987488452737f }, { 0.4021921162426f, 0.8561710882420f, 0.9722909545651f, 0.9952884791278f } };
                for (int s = 0; s < 4; ++s)
                {
                    const float q = co[k][s] * co[k][s], o = q * (v + yz[c][k][s][1]) - xz[c][k][s][1];
                    xz[c][k][s][1] = xz[c][k][s][0]; xz[c][k][s][0] = v; yz[c][k][s][1] = yz[c][k][s][0]; yz[c][k][s][0] = o; v = o;
                }
                return v;
            }
            void process (float* L, float* R, int n, int var, const float* p, double) override
            {
                const float hz = 2000.0f * p[0] * p[0] * p[0], mix = p[3]; float* io[2] { L, R };
                for (int c = 0; c < 2; ++c)
                {
                    const float dir = var == 1 ? -1.0f : var == 2 && c == 1 ? -1.0f : 1.0f;
                    const double inc = dir * hz * (c == 1 && var != 2 ? 1.0f + 0.5f * p[2] : 1.0f) / fs;
                    for (int i = 0; i < n; ++i)
                    {
                        const float x = io[c][i] + 0.9f * p[1] * softTanh (fb[c]);
                        const float re = last[c], im = chain (c, 1, x);
                        last[c] = chain (c, 0, x);
                        ph[c] += inc; ph[c] -= std::floor (ph[c]);
                        const float a = tau * (float) ph[c], y = re * std::cos (a) - im * std::sin (a);
                        fb[c] = y; io[c][i] += mix * (y - io[c][i]);
                    }
                }
            }
        };

        //==============================================================================
        struct Delay : Fx
        {
            Line line[2]; OnePole hp[2], lp[2]; float t[2] { -1, -1 }, wow = 0;
            void settle() override { t[0] = t[1] = -1; }
            void process (float* L, float* R, int n, int var, const float* p, double bpm) override
            {
                if (line[0].b.empty()) for (auto& l : line) l.size ((int) (fs * 5.4));
                const float beats = conv::divBeats (conv::div (p[0]));
                float target = juce::jmin ((float) (beats * 60.0 / juce::jmax (20.0, bpm)), 5.3f) * (float) fs;
                const float fbk = p[1] * 1.02f, hG = lpG (conv::hz (p[2] * 0.7f), fs), lG = lpG (var == 2 ? 3800.0f : 11000.0f, fs), mix = p[3];
                const float want[2] { target, var == 1 ? target * 0.75f : target };
                for (int c = 0; c < 2; ++c) if (t[c] < 0) t[c] = want[c];
                const float glide = var == 2 ? 0.00008f : 0.0004f;
                for (int i = 0; i < n; ++i)
                {
                    float mod = 0;
                    if (var == 2) { wow += 0.7f / (float) fs; if (wow >= 1) wow -= 1; mod = (std::sin (tau * wow) + 0.3f * std::sin (tau * wow * 7.0f)) * (float) fs * 0.0006f; }
                    float d[2];
                    for (int c = 0; c < 2; ++c) { t[c] += glide * (want[c] - t[c]); d[c] = line[c].read (t[c] + mod); d[c] = lp[c].low (d[c], lG); d[c] -= hp[c].low (d[c], hG); }
                    if (var == 0) { const float in = 0.5f * (L[i] + R[i]); line[0].push (in + softTanh (d[1] * fbk)); line[1].push (d[0]); }
                    else for (int c = 0; c < 2; ++c) { const float x = (c == 0 ? L[i] : R[i]) + d[c] * fbk; line[c].push (var == 2 ? softTanh (x * 1.2f) * 0.85f : softTanh (x * 0.5f) * 2.0f); }
                    L[i] += mix * (d[0] * 1.2f - L[i] * mix * 0.5f); R[i] += mix * (d[1] * 1.2f - R[i] * mix * 0.5f);
                }
            }
        };

        //==============================================================================
        /** Hall: vier Verteil-Allpässe je Seite, dann acht rückgekoppelte Leitungen (Householder). */
        struct Reverb : Fx
        {
            Line pre[2], diff[2][4], line[8]; OnePole damp[8], low[8], band[2]; float ph = 0, size = -1; int lastVar = -1;
            void settle() override { size = -1; }
            void process (float* L, float* R, int n, int var, const float* p, double) override
            {
                struct Voicing { float ms[8]; float hiHz, decay, modMs, modHz, diffusion, bandHz; };
                static const Voicing v[5] {
                    { { 41.1f, 47.3f, 53.9f, 59.3f, 67.1f, 73.7f, 79.9f, 89.3f }, 6200, 1.0f, .25f, .5f, .62f, 14000 },      // Hall
                    { { 17.3f, 21.1f, 24.7f, 28.9f, 32.3f, 36.7f, 41.9f, 46.1f }, 11000, .8f, .15f, .9f, .72f, 17000 },      // Plate
                    { { 31.7f, 37.9f, 43.1f, 49.9f, 56.3f, 61.7f, 68.9f, 74.3f }, 3600, .9f, .7f, .8f, .55f, 7000 },         // Vintage
                    { { 83.1f, 97.7f, 109.3f, 121.9f, 131.7f, 139.3f, 149.9f, 163.1f }, 4800, 1.8f, .5f, .23f, .68f, 12000 }, // Basin
                    { { 23.9f, 31.1f, 37.3f, 43.9f, 51.7f, 60.1f, 66.7f, 77.3f }, 14000, 1.3f, 1.4f, 1.7f, .7f, 18000 } };   // Nitrous
                if (line[0].b.empty())
                {
                    for (auto& l : pre) l.size ((int) (fs * 0.55));
                    for (auto& a : diff) for (auto& l : a) l.size ((int) (fs * 0.03));
                    for (auto& l : line) l.size ((int) (fs * 0.26));
                }
                const auto& q = v[juce::jlimit (0, 4, var)];
                const float want = 0.35f + 1.1f * p[0];
                if (size < 0 || lastVar != var) { size = want; lastVar = var; }
                const float rt = 0.25f * std::pow (60.0f, p[1]) * q.decay, preLen = juce::jmin (0.5f, conv::ms (p[2]) * 0.001f) * (float) fs, mix = p[3];
                const float ms = (float) fs * 0.001f, inc = q.modHz / (float) fs, hiG = lpG (q.hiHz, fs), loG = lpG (90.0f, fs), bG = lpG (q.bandHz, fs);
                static const float dms[2][4] { { 4.77f, 3.59f, 12.73f, 9.31f }, { 4.21f, 3.97f, 13.11f, 8.87f } };
                float gain[8]; for (int k = 0; k < 8; ++k) gain[k] = std::pow (10.0f, -3.0f * q.ms[k] * size * 0.001f / rt);
                const float wetGain = 0.62f;
                for (int i = 0; i < n; ++i)
                {
                    size += 0.0002f * (want - size);
                    ph += inc; if (ph >= 1) ph -= 1;
                    pre[0].push (L[i]); pre[1].push (R[i]);
                    float in[2];
                    for (int c = 0; c < 2; ++c)
                    {
                        float x = band[c].low (pre[c].read (1.0f + preLen), bG);
                        for (int k = 0; k < 4; ++k) { auto& l = diff[c][k]; const float d = l.read (dms[c][k] * ms), y = d - q.diffusion * x; l.push (x + q.diffusion * y); x = y; }
                        in[c] = x;
                    }
                    float d[8], sum = 0;
                    for (int k = 0; k < 8; ++k)
                    {
                        const float m = std::sin (tau * (ph + 0.125f * (float) k)) * q.modMs * ms;
                        float x = line[k].read (1.0f + q.ms[k] * size * ms + (1.0f + m));
                        x = damp[k].low (x, hiG); x -= low[k].low (x, loG) * 0.35f;
                        d[k] = x * gain[k]; sum += d[k];
                    }
                    sum *= 0.25f;
                    for (int k = 0; k < 8; ++k) line[k].push (in[k & 1] * 0.5f + d[k] - sum);
                    const float wl = d[0] + d[2] - d[4] + d[6] + 0.4f * (d[1] - d[3]), wr = d[1] + d[3] - d[5] + d[7] + 0.4f * (d[0] - d[2]);
                    L[i] += mix * (wl * wetGain - L[i] * mix * 0.6f); R[i] += mix * (wr * wetGain - R[i] * mix * 0.6f);
                }
            }
        };

        //==============================================================================
        struct Util : Fx
        {
            Lr4 bass; float w = -1, g = 0, pn = 0.5f;
            void settle() override { w = -1; }
            void process (float* L, float* R, int n, int var, const float* p, double) override
            {
                const float width = var == 1 ? 0.0f : p[0] * 2.0f, gain = conv::gain (p[1]);
                if (w < 0) { w = width; g = gain; pn = p[2]; }
                const bool mono = p[3] > 0.002f; const float bg = svfG (conv::hz (p[3]), fs);
                for (int i = 0; i < n; ++i)
                {
                    w += 0.002f * (width - w); g += 0.002f * (gain - g); pn += 0.002f * (p[2] - pn);
                    const float m = 0.5f * (L[i] + R[i]); float s = 0.5f * (L[i] - R[i]) * w;
                    if (mono) { float lo, hi; bass.split (s, bg, lo, hi); s = hi; }
                    L[i] = (m + s) * g * juce::jmin (1.0f, 2.0f * (1.0f - pn)); R[i] = (m - s) * g * juce::jmin (1.0f, 2.0f * pn);
                }
            }
        };

        struct Split : Fx
        {
            Lr4 a[2], b[2], ap[2];
            void process (float* L, float* R, int n, int var, const float* p, double) override
            {
                const float g1 = conv::gain (p[2]), g2 = conv::gain (p[3]);
                if (var == 2) { for (int i = 0; i < n; ++i) { const float m = 0.5f * (L[i] + R[i]) * g1, s = 0.5f * (L[i] - R[i]) * g2; L[i] = m + s; R[i] = m - s; } return; }
                const float lo = svfG (conv::hz (juce::jmin (p[0], p[1])), fs), hi = svfG (conv::hz (juce::jmax (p[0], p[1])), fs);
                float* io[2] { L, R };
                for (int c = 0; c < 2; ++c)
                    for (int i = 0; i < n; ++i)
                    {
                        float l, h; a[c].split (io[c][i], lo, l, h);
                        if (var == 0) { io[c][i] = l * g1 + h * g2; continue; }
                        float m, t, l2, h2; b[c].split (h, hi, m, t); ap[c].split (l, hi, l2, h2);
                        io[c][i] = (l2 + h2) * g1 + m + t * g2;
                    }
            }
        };
    }

    std::unique_ptr<Fx> Fx::create (int type, double sampleRate)
    {
        std::unique_ptr<Fx> f;
        switch (type)
        {
            case FX::dist: case FX::od:                        f = std::make_unique<Dist>(); break;
            case FX::comp:                                     f = std::make_unique<Comp>(); break;
            case FX::multi:                                    f = std::make_unique<Multi>(); break;
            case FX::eq:                                       f = std::make_unique<Eq>(); break;
            case FX::filter:                                   f = std::make_unique<Filt>(); break;
            case FX::chorus: case FX::flanger: case FX::hyper: f = std::make_unique<ModDelay>(); break;
            case FX::phaser:                                   f = std::make_unique<Phaser>(); break;
            case FX::shift:                                    f = std::make_unique<Shift>(); break;
            case FX::delay:                                    f = std::make_unique<Delay>(); break;
            case FX::reverb:                                   f = std::make_unique<Reverb>(); break;
            case FX::util:                                     f = std::make_unique<Util>(); break;
            case FX::split:                                    f = std::make_unique<Split>(); break;
            default: return {};
        }
        f->type = type; f->fs = sampleRate;
        // Einmal mit Stille laufen lassen: legt alle Puffer hier an, nicht im Audio-Thread
        float l[maxN] {}, r[maxN] {};
        const auto& d = fxDef (type);
        f->process (l, r, maxN, 0, d.defaults, 120.0);
        f->settle();
        return f;
    }
}
