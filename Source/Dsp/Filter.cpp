#include "Filter.h"

namespace oz
{
    namespace
    {
        constexpr float pi = juce::MathConstants<float>::pi;
        inline float fold (float x)              // Dreiecksfaltung auf -1..1
        {
            const float y = x * 0.25f + 0.25f, f = y - std::floor (y);
            return 1.0f - 4.0f * std::abs (f - 0.5f);
        }
    }

    //==============================================================================
    float shape (int kind, float x, float a)
    {
        const float d = 1.0f + a * a * 24.0f;
        switch (kind)
        {
            case 0:  { const float y = x * (1.0f + a * a * 12.0f) + 0.25f * a; return (softTanh (y) - softTanh (0.25f * a)) * 1.05f; }     // Tube
            case 1:  return softTanh (x * d);                                                                                             // Soft clip
            case 2:  return juce::jlimit (-1.0f, 1.0f, x * d);                                                                            // Hard clip
            case 3:  { const float y = x * d; return y > 0 ? 1.0f - 1.0f / (1.0f + y) : -softTanh (-y * 0.5f) * 0.6f; }                   // Diode 1
            case 4:  { const float y = std::abs (x * d) - 0.25f * a; return y <= 0 ? 0.0f : std::copysign (1.0f - 1.0f / (1.0f + y * 1.5f), x); } // Diode 2
            case 5:  return fold (x * (1.0f + a * 9.0f));                                                                                 // Linear fold
            case 6:  return std::sin (x * (1.0f + a * 9.0f) * pi * 0.5f);                                                                 // Sine fold
            case 7:  { const float z = std::copysign (juce::jmin (1.0f, std::pow (std::abs (x), 1.0f / (1.0f + 6.0f * a))), x); return std::abs (x) < 0.02f * a ? 0.0f : z; } // Zero-square
            case 8:  { const float y = x + a * 0.8f * x * x; return softTanh (y * (1.0f + 3.0f * a)); }                                   // Asym
            case 9:  return x + a * (std::abs (x) * 2.0f - 0.8f - x);                                                                     // Rectify
            case 10: return x + a * std::sin (x * pi * 2.0f) * 0.7f;                                                                      // Sine shaper
            case 11: { const float y = x * d * 1.5f; const float s = y / (1.0f + std::abs (y)); return juce::jlimit (-0.8f, 0.7f, s * 1.3f); } // Stomp box
            case 12: { const float y = x * (1.0f + a * 5.0f); return (y / std::sqrt (1.0f + y * y)) * (1.0f + 0.2f * (1.0f - a)); }        // Tape sat
            default: { const float y = juce::jlimit (-1.5f, 1.5f, x * (1.0f + 2.0f * a)); return y - y * y * y * (4.0f / 27.0f); }         // Soft sat
        }
    }

    void shapeBlock (int kind, float* x, int n, float amt)
    {
        if (amt <= 0.0005f) return;
        // Bei kleiner Menge weich einblenden, damit der Regler ohne Sprung beginnt
        const float w = juce::jmin (1.0f, amt * 12.0f);
        for (int i = 0; i < n; ++i) x[i] += w * (shape (kind, x[i], amt) - x[i]);
    }

    //==============================================================================
    void VoiceFilter::prepare (double sampleRate)
    {
        fs = sampleRate;
        const int size = juce::nextPowerOfTwo ((int) (fs / 28.0) + 8);
        for (auto& d : delay) d.assign ((size_t) size, 0.0f);
        mask = size - 1;
        reset();
    }

    void VoiceFilter::reset()
    {
        for (auto& c : ch) c = {};
        for (auto& d : delay) std::fill (d.begin(), d.end(), 0.0f);
        write = 0; gLast = -1; typeLast = -1; phase = 0;
    }

    void VoiceFilter::process (const Settings& s, float* L, float* R, int n)
    {
        const float hz = juce::jlimit (16.0f, (float) fs * 0.45f, s.hz);
        const float g1 = std::tan (pi * hz / (float) fs);
        const float res = juce::jlimit (0.0f, 1.0f, s.res);
        const float k1 = 2.0f - 1.94f * std::sqrt (res);                 // 1/Q: 2 .. 0.06
        if (gLast < 0 || typeLast != s.type)
        {
            if (typeLast >= 0) for (auto& c : ch) c = {};
            gLast = g1; kLast = k1; typeLast = s.type;
        }
        const float dg = (g1 - gLast) / (float) n, dk = (k1 - kLast) / (float) n;

        const float drive = std::pow (10.0f, s.drive * 30.0f / 20.0f), comp = 1.0f / (1.0f + (std::pow (drive, 0.65f) - 1.0f));
        const float fat = s.fat, var = s.var, mix = s.mix;
        const float lowG = [&] { const float g = std::tan (pi * 150.0f / (float) fs); return g / (1.0f + g); }();
        float* io[2] { L, R };

        // Werte, die je Block reichen
        const float delayLen = juce::jlimit (2.0f, (float) mask - 4.0f, (float) fs / hz);
        const int bufferMask = mask;
        const float combFb = 0.985f * std::pow (res, 0.5f), damp = 1.0f - 0.85f * var;
        struct Form { float g[3], a[3], k; } form {};
        if (s.type == FT::formantAEI || s.type == FT::formantOU)
        {
            static const float v[5][6] { { 730, 1090, 2440, 1, .5f, .25f }, { 530, 1840, 2480, 1, .45f, .25f }, { 280, 2250, 2900, 1, .35f, .25f }, { 480, 850, 2400, 1, .45f, .12f }, { 320, 700, 2250, 1, .3f, .08f } };
            const bool aei = s.type == FT::formantAEI;
            const float p = aei ? var * 2.0f : 3.0f + var;
            const int i = juce::jmin ((int) p, aei ? 1 : 3);
            const float f = p - (float) i, shift = std::pow (hz / 1000.0f, 0.5f);
            for (int b = 0; b < 3; ++b)
            {
                const float c = (v[i][b] + f * (v[i + 1][b] - v[i][b])) * shift;
                form.g[b] = std::tan (pi * juce::jmin ((float) fs * 0.45f, c) / (float) fs);
                form.a[b] = v[i][b + 3] + f * (v[i + 1][b + 3] - v[i][b + 3]);
            }
            form.k = 0.35f - 0.3f * res;
        }

        for (int c = 0; c < 2; ++c)
        {
            auto& q = ch[c];
            auto* x = io[c];
            auto* buf = delay[c].data();
            float g = gLast, k = kLast;
            int w = write;
            double ph = phase;
            const float apDepth = juce::jlimit (-0.999f, 0.999f, (g1 - 1.0f) / (g1 + 1.0f));

            for (int i = 0; i < n; ++i)
            {
                g += dg; k += dk;
                const float dry = x[i];
                float in = dry;
                if (s.drive > 0.001f) in = softTanh (in * drive) * comp * 1.2f;
                float lo, bd, hi, y = 0;

                switch (s.type)
                {
                    case FT::low6:   y = q.p[0].low (in, g / (1.0f + g)); break;
                    case FT::high6:  y = in - q.p[0].low (in, g / (1.0f + g)); break;
                    case FT::low12:  q.a.tick (in, g, k, lo, bd, hi); y = lo; break;
                    case FT::high12: q.a.tick (in, g, k, lo, bd, hi); y = hi; break;
                    case FT::low18:  q.a.tick (in, g, k, lo, bd, hi); y = q.p[0].low (lo, g / (1.0f + g)); break;
                    case FT::high18: q.a.tick (in, g, k, lo, bd, hi); y = hi - q.p[0].low (hi, g / (1.0f + g)); break;
                    case FT::low24:  q.a.tick (in, g, 1.3f, lo, bd, hi); q.b.tick (lo, g, k, lo, bd, hi); y = lo; break;
                    case FT::high24: q.a.tick (in, g, 1.3f, lo, bd, hi); q.b.tick (hi, g, k, lo, bd, hi); y = hi; break;
                    case FT::band12: q.a.tick (in, g, k, lo, bd, hi); y = bd * juce::jmax (0.6f, k); break;
                    case FT::band24: q.a.tick (in, g, k, lo, bd, hi); q.b.tick (bd * juce::jmax (0.6f, k), g, k, lo, bd, hi); y = bd * juce::jmax (0.6f, k); break;
                    case FT::peak:   q.a.tick (in, g, k, lo, bd, hi); y = in + bd * k * (2.0f / juce::jmax (0.25f, k) - 1.0f); break;
                    case FT::notch:  q.a.tick (in, g, k, lo, bd, hi); y = lo + hi; break;

                    case FT::ladder: case FT::acid: case FT::diode: case FT::dirty:
                    {
                        // Vier Einpole mit Rückführung; der Gleichungsteil wird linear gelöst, tanh begrenzt die Summe
                        const float G = g / (1.0f + g), h = 1.0f / (1.0f + g);
                        const bool isAcid = s.type == FT::acid, isDiode = s.type == FT::diode, isDirty = s.type == FT::dirty;
                        const float r = res * (isAcid ? 4.6f : isDiode ? 4.3f : isDirty ? 4.8f : 4.05f);
                        const float S = h * (q.p[3].z + G * (q.p[2].z + G * (q.p[1].z + G * q.p[0].z)));
                        const float G4 = G * G * G * G;
                        const float input = in * (1.0f + r * (0.25f + 0.35f * var));        // verlorenen Bass zum Teil ausgleichen
                        float fb = (S + G4 * input) / (1.0f + r * G4);
                        if (isAcid || isDiode) fb -= q.hp.low (fb, juce::jmin (0.3f, G * (isAcid ? 0.12f : 0.05f)));   // Rückführung ohne Tiefbass
                        float u = input - r * fb;
                        u = isDirty ? softTanh (u * 1.8f + 0.12f) - 0.119f : isDiode ? u / (1.0f + 0.7f * std::abs (u)) * 1.25f : softTanh (u);
                        float v = q.p[0].low (u, G);
                        if (isDirty) v = softTanh (v * 1.3f) * 0.85f;
                        v = q.p[1].low (v, G);
                        const float three = v = q.p[2].low (v, G);
                        v = q.p[3].low (v, G);
                        y = isAcid ? 0.5f * (v + three) : v;
                        y *= isDirty ? 1.0f : 1.1f;
                        break;
                    }

                    case FT::lowHigh:  { q.a.tick (in, g * (1.0f - 0.7f * var), k, lo, bd, hi); float l2, b2, h2; q.b.tick (in, juce::jmin (8.0f, g * (1.0f + 5.0f * var)), k, l2, b2, h2); y = lo + h2; break; }
                    case FT::lowBand:  { q.a.tick (in, g, k, lo, bd, hi); float l2, b2, h2; q.b.tick (in, juce::jmin (8.0f, g * (1.5f + 6.0f * var)), k, l2, b2, h2); y = lo + b2 * juce::jmax (0.5f, k); break; }
                    case FT::bandHigh: { q.a.tick (in, g, k, lo, bd, hi); float l2, b2, h2; q.b.tick (in, juce::jmin (8.0f, g * (1.5f + 6.0f * var)), k, l2, b2, h2); y = bd * juce::jmax (0.5f, k) + h2; break; }
                    case FT::lbh12: case FT::lbh24: case FT::morph:
                    {
                        const float nk = juce::jmax (0.6f, k);
                        const auto blend = [&] (float l, float b, float h) { return var < 0.5f ? l + (b * nk - l) * var * 2.0f : b * nk + (h - b * nk) * (var * 2.0f - 1.0f); };
                        q.a.tick (in, g, s.type == FT::lbh24 ? 1.3f : k, lo, bd, hi);
                        if (s.type == FT::morph)       // Tief, Band, Hoch, Kerbe im Kreis
                        {
                            const float p = var * 3.0f;
                            y = p < 1.0f ? lo + (bd * nk - lo) * p : p < 2.0f ? bd * nk + (hi - bd * nk) * (p - 1.0f) : hi + lo * (p - 2.0f);
                        }
                        else y = blend (lo, bd, hi);
                        if (s.type == FT::lbh24) { q.b.tick (y, g, k, lo, bd, hi); y = blend (lo, bd, hi); }
                        break;
                    }

                    case FT::combP: case FT::combM: case FT::flanger:
                    {
                        const float pos = (float) (w & bufferMask) - delayLen + (float) bufferMask + 1.0f;
                        const int ip = (int) pos; const float f = pos - (float) ip;
                        const float d = buf[ip & bufferMask] + f * (buf[(ip + 1) & bufferMask] - buf[ip & bufferMask]);
                        q.fb += (damp * damp + 0.02f) / 1.02f * (d - q.fb);
                        const float sign = s.type == FT::combM ? -1.0f : 1.0f;
                        const float fb = s.type == FT::flanger ? 0.6f * combFb : combFb;
                        buf[w & bufferMask] = softTanh ((in + sign * fb * q.fb) * 0.5f) * 2.0f;
                        y = s.type == FT::flanger ? 0.6f * (in + d) : (in + sign * d) * (1.0f - 0.45f * res);
                        ++w;
                        break;
                    }
                    case FT::phaser4: case FT::phaser8: case FT::allpass:
                    {
                        const int stages = s.type == FT::phaser8 ? 8 : 4;
                        float v = in + (s.type == FT::allpass ? 0.0f : 0.9f * res * q.fb);
                        for (int a = 0; a < stages; ++a)
                        {
                            const float cf = juce::jlimit (-0.999f, 0.999f, apDepth + (float) a * 0.06f * var);
                            const float o = cf * v + q.ap[a]; q.ap[a] = v - cf * o; v = o;
                        }
                        q.fb = softTanh (v);
                        y = s.type == FT::allpass ? v : 0.6f * (in + v);
                        break;
                    }

                    case FT::formantAEI: case FT::formantOU:
                    {
                        float l2, b2, h2;
                        q.a.tick (in, form.g[0], form.k, lo, bd, hi); q.b.tick (in, form.g[1], form.k * 0.8f, lo, b2, hi); q.c.tick (in, form.g[2], form.k * 0.6f, l2, lo, h2);
                        y = (bd * form.a[0] + b2 * form.a[1] + lo * form.a[2]) * (0.35f + form.k);
                        break;
                    }
                    case FT::ring:
                    {
                        ph += hz / fs; if (ph >= 1.0) ph -= 1.0;
                        const float m = std::sin (juce::MathConstants<float>::twoPi * (float) ph);
                        y = in * (m * (1.0f + res) + var);
                        break;
                    }
                    case FT::sampleHold:
                    {
                        ph += hz * 2.0 / fs; if (ph >= 1.0) { ph -= std::floor (ph); q.held = in; }
                        q.fb += (1.0f - 0.95f * var) * (q.held - q.fb); y = q.fb + res * (q.fb - q.held) * 0.5f;
                        break;
                    }
                    case FT::warm:
                    {
                        q.a.tick (softTanh (in * 1.4f), g, juce::jmax (0.35f, k), lo, bd, hi);
                        q.b.tick (softTanh (lo * 1.2f), g, 1.5f, lo, bd, hi); y = lo * 0.9f;
                        break;
                    }
                    case FT::bright:
                    {
                        q.a.tick (in, g, k, lo, bd, hi);
                        y = lo + (0.12f + 0.4f * var) * bd; q.p[0].low (y, 0.5f);
                        break;
                    }
                    case FT::scream:
                    {
                        const float u = softTanh (in * (1.5f + 4.0f * var) - q.fb * res * 1.7f);
                        q.a.tick (u, g, 1.2f - 1.05f * res, lo, bd, hi); q.fb = softTanh (hi * 1.5f); y = softTanh (lo + 0.35f * bd) * 0.95f;
                        break;
                    }
                    case FT::addBass:
                    {
                        q.a.tick (in, g, juce::jmax (0.4f, k), lo, bd, hi);
                        y = in + softTanh (lo * (1.5f + 2.0f * var)) * 0.9f;
                        break;
                    }
                    default: y = in; break;
                }

                const float body = q.low.low (dry, lowG);
                if (fat > 0.001f) y += fat * (body * 0.9f + 0.25f * (softTanh (y * 1.5f) - y));
                x[i] = dry + mix * (y - dry);
            }
            if (c == 1) { write = w & mask; phase = ph; }

            // Schutz gegen entgleiste Zustände (NaN aus extremen Einstellungen)
            if (! std::isfinite (x[n - 1])) { q = {}; std::fill (delay[c].begin(), delay[c].end(), 0.0f); std::fill (x, x + n, 0.0f); }
        }
        gLast = g1; kLast = k1;
    }

    //==============================================================================
    namespace
    {
        /** Koeffizienten eines elliptischen Halbband-Filters (Übergangsbreite in fs), Reihenentwicklung der Theta-Funktionen. */
        std::array<float, HalfBand::coefs> halfBandCoefs (double transition)
        {
            const int nc = HalfBand::coefs, order = nc * 2 + 1;
            const double dpi = juce::MathConstants<double>::pi;
            double k = std::tan ((1.0 - transition * 2.0) * dpi / 4.0); k *= k;
            const double kk = std::pow (1.0 - k * k, 0.25), e = 0.5 * (1.0 - kk) / (1.0 + kk), e4 = e * e * e * e;
            const double q = e * (1.0 + e4 * (2.0 + e4 * (15.0 + 150.0 * e4)));
            std::array<float, HalfBand::coefs> out {};
            for (int i = 0; i < nc; ++i)
            {
                const int c = i + 1;
                double num = 0, den = 0;
                for (int j = 0, sign = 1; j < 8; ++j, sign = -sign) num += std::pow (q, j * (j + 1.0)) * std::sin ((j * 2 + 1) * c * dpi / order) * sign;
                for (int j = 1, sign = -1; j < 8; ++j, sign = -sign) den += std::pow (q, (double) j * j) * std::cos (j * 2 * c * dpi / order) * sign;
                const double ww = num * std::pow (q, 0.25) / (den + 0.5), w2 = ww * ww;
                const double x = std::sqrt ((1.0 - w2 * k) * (1.0 - w2 / k)) / (1.0 + w2);
                out[(size_t) i] = (float) ((1.0 - x) / (1.0 + x));
            }
            return out;
        }
        const std::array<float, HalfBand::coefs>& hbc()   { static const auto c = halfBandCoefs (0.02); return c; }
    }

    HalfBand::HalfBand() { hbc(); }
    void HalfBand::reset() { for (auto& a : x) for (auto& v : a) v = 0; for (auto& a : y) for (auto& v : a) v = 0; }

    inline float HalfBand::path (int p, float v)
    {
        const auto& c = hbc();
        for (int s = 0; s < coefs / 2; ++s)
        {
            const float o = x[p][s] + c[(size_t) (s * 2 + p)] * (v - y[p][s]);
            x[p][s] = v; y[p][s] = o; v = o;
        }
        return v;
    }

    void HalfBand::down (const float* in, float* out, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            const float a = in[2 * i], b = in[2 * i + 1];
            out[i] = 0.5f * (path (0, b) + path (1, a));
        }
    }

    void HalfBand::up (const float* in, float* out, int n)
    {
        for (int i = 0; i < n; ++i) { const float v = in[i]; out[2 * i] = path (0, v); out[2 * i + 1] = path (1, v); }
    }
}
