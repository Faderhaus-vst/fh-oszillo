#include "Wavetables.h"
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <functional>

namespace oz
{
    namespace
    {
        constexpr int N = Wavetable::size, H = N / 2;
        constexpr double tau = juce::MathConstants<double>::twoPi;

        double fract (double x)                         { return x - std::floor (x); }
        double hash (int i)                             { return fract (std::abs (std::sin (i * 12.9898 + 4.1414) * 43758.5453)); }
        double lerp (double a, double b, double t)      { return a + (b - a) * t; }
        double bell (double x, double c, double w)      { const double d = (x - c) / w; return std::exp (-0.5 * d * d); }

        /** Eine Einzelwelle: entweder als Obertöne (sinus/cosinus) oder als Formel x -> y, beides wird addiert. */
        struct Frame
        {
            std::array<double, H + 1> s {}, c {};
            std::vector<float> time;

            void add (int n, double amp, double phase = 0.0)
            {
                if (n < 1 || n >= H) return;
                s[(size_t) n] += amp * std::cos (phase); c[(size_t) n] += amp * std::sin (phase);
            }
            template <typename Fn> void wave (Fn&& f)
            {
                // vierfach abgetastet und gemittelt: weniger Rauigkeit an Sprungstellen
                time.assign ((size_t) N, 0.0f);
                for (int i = 0; i < N; ++i)
                {
                    double v = 0.0;
                    for (int k = 0; k < 4; ++k) v += f ((i + (k + 0.5) * 0.25) / N);
                    time[(size_t) i] = (float) (v * 0.25);
                }
            }
        };
        using Gen = std::function<void (double t, Frame&)>;

        juce::dsp::FFT& fft()                           { static juce::dsp::FFT f (11); return f; }

        std::shared_ptr<Wavetable> render (const Gen& gen)
        {
            auto table = std::make_shared<Wavetable>();
            table->data.assign ((size_t) (Wavetable::levels * Wavetable::frames * Wavetable::stride), 0.0f);
            std::vector<float> spec ((size_t) (2 * N)), work ((size_t) (2 * N));

            for (int f = 0; f < Wavetable::frames; ++f)
            {
                auto frame = std::make_unique<Frame>();
                gen ((double) f / (Wavetable::frames - 1), *frame);

                std::fill (spec.begin(), spec.end(), 0.0f);
                if (! frame->time.empty())
                {
                    std::copy (frame->time.begin(), frame->time.end(), spec.begin());
                    fft().performRealOnlyForwardTransform (spec.data(), true);
                }
                for (int n = 1; n < H; ++n)      // s sin + c cos  ->  X[n] = N/2 (c - i s)
                {
                    spec[(size_t) (2 * n)]     += (float) (frame->c[(size_t) n] * H);
                    spec[(size_t) (2 * n + 1)] -= (float) (frame->s[(size_t) n] * H);
                }
                spec[0] = spec[1] = 0.0f;          // kein Gleichanteil
                spec[(size_t) N] = spec[(size_t) N + 1] = 0.0f;

                float gain = 1.0f;
                for (int level = 0; level < Wavetable::levels; ++level)
                {
                    const int top = juce::jmin (H - 1, H >> level);
                    std::copy (spec.begin(), spec.end(), work.begin());
                    for (int n = top + 1; n <= H; ++n) work[(size_t) (2 * n)] = work[(size_t) (2 * n + 1)] = 0.0f;
                    fft().performRealOnlyInverseTransform (work.data());

                    if (level == 0)
                    {
                        float peak = 1.0e-9f;
                        double sum = 0.0;
                        for (int i = 0; i < N; ++i) { peak = juce::jmax (peak, std::abs (work[(size_t) i])); sum += work[(size_t) i] * work[(size_t) i]; }
                        // Spitze auf 1; sehr spitze Wellen dürfen etwas darüber, damit sie nicht zu leise sind
                        const float rms = (float) std::sqrt (sum / N);
                        gain = juce::jmin (1.0f / peak * 1.6f, juce::jmax (1.0f / peak, 0.4f / juce::jmax (1.0e-9f, rms)));
                    }
                    auto* dest = const_cast<float*> (table->get (level, f));
                    for (int i = 0; i < N; ++i) dest[i] = work[(size_t) i] * gain;
                    dest[-1] = dest[N - 1]; dest[N] = dest[0]; dest[N + 1] = dest[1]; dest[N + 2] = dest[2];
                }
            }
            return table;
        }

        //--- Bausteine ----------------------------------------------------------------
        double saw (double x)                           { return 1.0 - 2.0 * fract (x); }
        double tri (double x)                           { return 1.0 - 4.0 * std::abs (fract (x + 0.25) - 0.5); }
        double pulse (double x, double w)               { return fract (x) < w ? 1.0 : -1.0; }
        double sine (double x)                          { return std::sin (tau * x); }

        /** Vokal-Formanten (Hz, bezogen auf einen Grundton von f0). */
        struct Vowel { double f1, f2, f3, a2, a3; };
        const Vowel vowA { 730, 1090, 2440, .55, .30 }, vowE { 530, 1840, 2480, .40, .30 }, vowI { 280, 2250, 2900, .30, .28 },
                    vowO { 480, 850, 2400, .45, .12 }, vowU { 320, 700, 2250, .28, .08 }, vowN { 260, 1250, 2300, .16, .14 };
        Vowel mix (const Vowel& a, const Vowel& b, double t)
        { return { lerp (a.f1, b.f1, t), lerp (a.f2, b.f2, t), lerp (a.f3, b.f3, t), lerp (a.a2, b.a2, t), lerp (a.a3, b.a3, t) }; }
        Vowel path (std::initializer_list<Vowel> v, double t)
        {
            const double p = t * ((double) v.size() - 1.0);
            const int i = juce::jmin ((int) p, (int) v.size() - 2);
            return mix (*(v.begin() + i), *(v.begin() + i + 1), p - i);
        }
        void voice (Frame& f, const Vowel& v, double f0, double width, double slope, double phases, double breath = 0.0)
        {
            for (int n = 1; n < 220; ++n)
            {
                const double hz = n * f0;
                double a = bell (hz, v.f1, width * 1.0) + v.a2 * bell (hz, v.f2, width * 1.3) + v.a3 * bell (hz, v.f3, width * 1.7) + 0.02;
                a *= std::pow (n, -slope);
                if (breath > 0.0) a *= lerp (1.0, 0.2 + 1.6 * hash (n * 7), breath);
                f.add (n, a, phases * tau * hash (n));
            }
        }

        std::vector<Gen> generators()
        {
            std::vector<Gen> g;
            const auto time = [&g] (std::function<double (double, double)> fn) { g.push_back ([fn] (double t, Frame& f) { f.wave ([&] (double x) { return fn (x, t); }); }); };
            const auto add = [&g] (Gen fn) { g.push_back (std::move (fn)); };

            //--- Analog (15) ---
            time ([] (double x, double t) { const double p = t * 3.0;            // Basic Morph: Sinus, Dreieck, Säge, Rechteck
                                            return p < 1.0 ? lerp (sine (x), tri (x), p) : p < 2.0 ? lerp (tri (x), saw (x), p - 1.0) : lerp (saw (x), pulse (x, 0.5), p - 2.0); });
            add ([] (double t, Frame& f) { for (int k = 0; k < 7; ++k) for (int n = 1; n < 400; ++n) f.add (n, 1.0 / n, n * t * tau * (hash (k) - 0.5) * 0.35); });   // Saw Stack
            time ([] (double x, double t) { return pulse (x, 0.5 - 0.47 * t); });
            time ([] (double x, double t) { const double v = tri (x) * (1.0 + 4.0 * t); return 4.0 * std::abs (fract (v * 0.25 + 0.25) - 0.5) * -1.0 + 1.0; });         // Tri Fold
            add ([] (double t, Frame& f) { for (int n = 1; n < 600; n += 2) f.add (n, 1.0 / n / std::sqrt (1.0 + std::pow (n / (3.0 + 90.0 * t * t), 4.0))); });         // Warm Square
            time ([] (double x, double t) { return lerp (saw (x), pulse (x, 0.5), t); });
            add ([] (double t, Frame& f) { for (int n = 1; n < 1000; ++n) f.add (n, std::pow (n, -(2.4 - 1.4 * t))); });                                                 // Soft Saw
            time ([] (double x, double t) { return saw (x) + t * saw (2.0 * x); });
            time ([] (double x, double t) { return lerp (saw (2.0 * x), saw (3.0 * x), t) + 0.35 * saw (x); });                                                          // Fifth Saw
            add ([] (double t, Frame& f) { for (int n = 1; n < 1000; ++n) f.add (n, 1.0 / n * (n == 1 ? 1.0 : juce::jlimit (0.0, 1.0, std::pow (t, 1.6) * 1000.0 - (n - 2.0)))); });
            time ([] (double x, double t) { return pulse (x, 0.5 - 0.2 * t) - (0.3 + 0.5 * t) * sine (x); });                                                             // Hollow Pulse
            time ([] (double x, double t) { const double r = 0.02 + 0.46 * (1.0 - t), y = fract (x); return y < 1.0 - r ? -1.0 + 2.0 * y / (1.0 - r) : std::cos (juce::MathConstants<double>::pi * (y - 1.0 + r) / r); });
            time ([] (double x, double t) { return 0.5 * (pulse (x, 0.12 + 0.1 * t) + pulse (x + 0.5 - 0.35 * t, 0.12)); });                                             // Double Pulse
            time ([] (double x, double t) { return sine (x) + 0.7 * t * saw (2.0 * x) + 0.25 * t * pulse (4.0 * x, 0.5); });                                             // Sub Blend
            time ([] (double x, double t) { return saw (fract (x) * (1.0 + 7.0 * t)) * (1.0 - 0.6 * fract (x) * t); });                                                  // Sync Saw

            //--- Digital (15) ---
            time ([] (double x, double t) { return std::sin (tau * x + 6.0 * t * std::sin (tau * 7.0 * x)) * 0.8 + 0.2 * std::sin (tau * 3.0 * x + 3.0 * t * std::sin (tau * 11.0 * x)); });
            add ([] (double t, Frame& f) { const double p = 1.0 + 31.0 * t; for (int n = 1; n < 48; ++n) f.add (n, std::max (0.0, 1.0 - std::abs (n - p)) + 0.25 / n); });  // Harmonic Sweep
            add ([] (double t, Frame& f) { for (int n = 1; n < 300; ++n) f.add (n, 1.0 / std::pow (n, 0.8) * std::abs (std::cos (n * (0.15 + 2.6 * t)) + 0.3 * std::sin (n * 5.1 * t)), hash (n) * t * 3.0); });
            time ([] (double x, double t) { const double q = std::pow (2.0, 5.0 - 4.3 * t); return std::round (saw (x) * q) / q; });                                     // Bit Fall
            time ([] (double x, double t) { const double k = 1.0 + std::floor (t * 7.99); return sine (fract (x) + std::floor (fract (x) * 8.0) / 8.0 * k); });           // Phase Steps
            time ([] (double x, double t) { return std::sin (tau * x + 8.0 * t * std::sin (tau * 2.0 * x)); });                                                            // FM Two Op
            time ([] (double x, double t) { return std::sin (tau * x + (1.0 + 5.0 * t) * std::sin (tau * x + 4.0 * t * std::sin (tau * 3.0 * x))); });                    // FM Growl
            time ([] (double x, double t) { const double m = 0.5 - 0.47 * t, y = fract (x); return -std::cos (tau * (y < m ? 0.5 * y / m : 0.5 + 0.5 * (y - m) / (1.0 - m))); });
            time ([] (double x, double t) { const double k = 2.0 + 14.0 * (1.0 - t); return std::floor (fract (x) * k) / std::max (1.0, k - 1.0) * 2.0 - 1.0; });         // Step Stairs
            time ([] (double x, double t) { const int i = (int) (fract (x) * 32.0), m = 1 + (int) (t * 30.0); return ((i & m) * 2.0 / 31.0 - 1.0) + 0.3 * ((i ^ m) & 1); }); // Bit Grid
            time ([] (double x, double t) { const double y = fract (x); return std::sin (tau * y * (1.0 + 18.0 * t * y)) * (1.0 - 0.7 * t * y); });                        // Chirp Spin
            time ([] (double x, double t) { double y = 0.0; for (int k = 0; k < 24; ++k) y = 0.5 * y + 0.5 * std::sin (tau * x + 1.5 * t * y * 1.6); return y; });         // Feedback Sine
            time ([] (double x, double t) { const int i = (int) (fract (x) * 16.0); double v = 0.0;                                                                       // Walsh Blocks
                                            for (int k = 1; k <= 8; ++k) { int b = i & k, par = 0; while (b != 0) { par ^= b & 1; b >>= 1; } v += (par != 0 ? -1.0 : 1.0) * bell (k, 1.0 + 7.0 * t, 1.1); } return v; });
            time ([] (double x, double t) { return sine (x) + 0.45 * t * sine (17.0 * x) * std::pow (std::abs (sine (x)), 2.0) + 0.3 * t * pulse (9.0 * x, 0.5) * bell (fract (x), 0.75, 0.12); });
            time ([] (double x, double t) { const double hold = 64.0 - 58.0 * t; return std::tanh (3.0 * t * sine (std::floor (fract (x) * hold) / hold) + sine (x)); });  // Wave Crush

            //--- Vocal (10) ---
            add ([] (double t, Frame& f) { voice (f, path ({ vowA, vowE, vowI, vowO, vowU }, t), 90.0, 90.0, 0.25, 0.0); });
            add ([] (double t, Frame& f) { voice (f, mix (vowA, vowO, t * 0.4), 130.0, 160.0 + 120.0 * t, 0.35, 1.0); });
            add ([] (double t, Frame& f) { voice (f, path ({ vowU, vowA, vowU, vowI }, t), 75.0, 55.0, 0.0, 0.0); });
            add ([] (double t, Frame& f) { voice (f, path ({ vowU, vowI, vowE }, t), 110.0, 80.0, 0.2, 0.0); });
            add ([] (double t, Frame& f) { const double c = 500.0 + 1900.0 * t; for (int n = 1; n < 100; ++n) f.add (n, 0.5 / n + 0.9 * bell (n * 70.0, c, 45.0)); });    // Throat Song
            time ([] (double x, double t) { const auto v = path ({ vowA, vowI, vowO, vowE }, t); const double y = fract (x), e = 1.0 - y;                                // Robot Vowels
                                            return e * e * (std::sin (tau * y * v.f1 / 100.0) + v.a2 * std::sin (tau * y * v.f2 / 100.0)) + 0.2 * pulse (y, 0.5); });
            add ([] (double t, Frame& f) { voice (f, mix (vowN, vowE, t), 100.0, 60.0 + 50.0 * t, 0.1, 0.0); });
            add ([] (double t, Frame& f) { voice (f, mix (vowA, vowU, t), 120.0, 260.0, 0.1, 1.0, 1.0); });
            add ([] (double t, Frame& f) { voice (f, path ({ vowO, vowE, vowA }, t), 220.0, 170.0, 0.4, 0.3); });
            add ([] (double t, Frame& f) { voice (f, path ({ vowO, vowA }, t), 55.0, 110.0, 0.45, 0.8); });

            //--- Spectral (12) ---
            add ([] (double t, Frame& f) { static const int p[] { 1, 3, 7, 12, 18, 26, 35, 46, 58 }; for (int k = 0; k < 9; ++k) f.add (p[k], std::exp (-k * (0.75 - 0.6 * t)) * (0.6 + 0.4 * std::cos (k * 1.7 + t * 6.0)), k * 1.3); });
            add ([] (double t, Frame& f) { for (int n = 1; n < 500; ++n) f.add (n, (0.15 + hash (n)) / std::sqrt (n) * std::pow (std::abs (std::cos (n * lerp (0.08, 0.6, t))), 3.0), tau * hash (n + 900)); });
            add ([] (double t, Frame& f) { for (int n = 1; n < 160; ++n) f.add (n, std::pow (n, -1.1) * (0.5 + 0.5 * std::sin (n * 0.7 + t * tau * (1 + n % 3))), tau * hash (n * 3)); });
            add ([] (double t, Frame& f) { for (int n = 1; n < 400; n += 2) f.add (n, std::pow (n, -1.0 - 0.5 * std::sin (t * tau)), t * n * 0.4); f.add (2, 0.4 * t); f.add (4, 0.3 * t); });
            add ([] (double t, Frame& f) { int k = 0; for (int n = 1; n < 200; ++n) { bool prime = n > 1; for (int d = 2; d * d <= n; ++d) if (n % d == 0) { prime = false; break; }
                                             if (prime || n == 1) f.add (n, std::exp (-k++ * lerp (0.6, 0.06, t))); } });
            add ([] (double t, Frame& f) { for (int n = 1; n < 600; ++n) f.add (n, 1.0 / n * std::abs (std::cos (juce::MathConstants<double>::pi * n * lerp (0.02, 0.5, t)))); });
            add ([] (double t, Frame& f) { const double c = std::pow (2.0, 1.0 + 6.0 * t); for (int n = 1; n < 600; ++n) f.add (n, 1.0 / n * (1.0 - 0.97 * bell (std::log2 (n), std::log2 (c), 0.45))); });
            add ([] (double t, Frame& f) { for (int n = 1; n < 700; ++n) f.add (n, std::pow (n, lerp (-2.2, -0.35, t))); });
            add ([] (double t, Frame& f) { for (int n = 1; n < 320; ++n) f.add (n, std::pow (n, -0.6) * bell (std::fmod (n, 16.0), 8.0, lerp (1.0, 6.0, t)), tau * hash (n + 77)); });
            add ([] (double t, Frame& f) { for (int o = 0; o < 8; ++o) for (int k : { 1, 3 }) f.add (k << o, std::exp (-std::pow ((o - 6.0 * t) / 2.4, 2.0)) * (k == 1 ? 1.0 : 0.45) + (o == 0 && k == 1 ? 0.5 : 0.0), o * 0.9); });
            add ([] (double t, Frame& f) { for (int n = 1; n < 700; ++n) f.add (n, lerp (hash (n), hash (n + 2000), t) * std::pow (n, -0.45), tau * hash (n + 4000)); });
            add ([] (double t, Frame& f) { for (int n = 1; n < 260; ++n) { const double l = std::log2 (n); f.add (n, 0.12 / n + bell (l, 1.0 + 5.0 * t, 0.35) + 0.8 * bell (l, 6.5 - 4.5 * t, 0.3) + (n == 1 ? 0.5 : 0.0)); } });

            //--- Acoustic (8) ---
            add ([] (double t, Frame& f) { static const int p[] { 1, 3, 2, 4, 6, 8, 10, 12, 16 }; for (int k = 0; k < 9; ++k) f.add (p[k], juce::jlimit (0.0, 1.0, 1.0 + 8.0 * t - k) * (k == 1 ? 0.6 : 0.8 / std::sqrt (1.0 + k * 0.5))); });
            add ([] (double t, Frame& f) { for (int n = 1; n < 200; ++n) f.add (n, (n % 2 == 1 ? 1.0 : 0.15 + 0.6 * t) * std::pow (n, -1.1) * (0.35 + bell (n, 5.0 + 6.0 * t, 3.0))); });
            add ([] (double t, Frame& f) { const double p = 0.08 + 0.22 * t; for (int n = 1; n < 300; ++n) f.add (n, std::abs (std::sin (juce::MathConstants<double>::pi * n * p)) / n * std::exp (-n * 0.06 * t)); });
            add ([] (double t, Frame& f) { for (int n = 1; n < 400; ++n) f.add (n, 1.0 / n * (0.35 + bell (n, 3.0, 1.5) + 0.8 * bell (n, 9.0 + 8.0 * t, 4.0) + 0.5 * bell (n, 24.0, 6.0) * t), 0.25 * hash (n)); });
            add ([] (double t, Frame& f) { const double c = 1.5 + 26.0 * t * t; for (int n = 1; n < 300; ++n) f.add (n, std::pow (n, -0.55) / (1.0 + std::pow (n / c, 3.0))); });
            time ([] (double x, double t) { return std::sin (tau * x + 1.6 * t * std::sin (tau * x)) + (0.12 + 0.4 * t) * std::sin (tau * 14.0 * x) * bell (fract (x), 0.25, 0.2); });
            add ([] (double t, Frame& f) { f.add (1, 1.0); f.add (2, 0.35 * t + 0.08); f.add (3, 0.16 * t + 0.04); f.add (4, 0.06 * t); for (int n = 5; n < 260; ++n) f.add (n, 0.02 * (0.2 + t) * hash (n) / std::sqrt (n * 0.1), tau * hash (n + 50)); });
            add ([] (double t, Frame& f) { static const int p[] { 1, 2, 3, 4, 5, 7, 9, 11, 14, 18, 22 }; static const double a[] { .5, 1, .75, .5, .8, .35, .4, .3, .2, .15, .12 };
                                             for (int k = 0; k < 11; ++k) f.add (p[k], a[k] * std::exp (-k * lerp (0.02, 0.45, t)), k * 0.8); });
            return g;
        }

        const std::vector<Gen>& allGenerators()         { static const auto g = generators(); return g; }

        std::vector<float> makeNoise (int type)
        {
            const int n = noiseLength;
            std::vector<float> v ((size_t) n);
            juce::Random r (1234 + type);
            const auto white = [&r] { return r.nextFloat() * 2.0f - 1.0f; };
            // Resonator, Klicks: Grundbausteine der Texturen. Zwei Durchläufe, damit die Schleife nahtlos ist.
            float a = 0, b = 0, c = 0, d = 0, e = 0, env = 0, held = 0;
            float p[7] {};
            for (int pass = 0; pass < 2; ++pass)
            {
                for (int i = 0; i < n; ++i)
                {
                    float y = 0;
                    const float w = white();
                    const float cyc = (float) i / (float) n * juce::MathConstants<float>::twoPi;
                    switch (type)
                    {
                        case 0: y = w; break;
                        case 1: p[0] = .99886f * p[0] + w * .0555179f; p[1] = .99332f * p[1] + w * .0750759f; p[2] = .969f * p[2] + w * .153852f; p[3] = .8665f * p[3] + w * .3104856f;
                                p[4] = .55f * p[4] + w * .5329522f; p[5] = -.7616f * p[5] - w * .016898f; y = (p[0] + p[1] + p[2] + p[3] + p[4] + p[5] + p[6] + w * .5362f); p[6] = w * .115926f; break;
                        case 2: a = .998f * a + w * .04f; y = a; break;
                        case 3: { if (r.nextFloat() < .0006f) env = .3f + .7f * r.nextFloat(); env *= .93f; a += .3f * (w - a); y = env * w * 2.0f + a * .05f; break; }                    // Vinyl Dust
                        case 4: a += .5f * (w - a); y = w - a * .6f; y *= .9f + .1f * std::sin (cyc * 3.0f); break;                                                                 // Tape Hiss
                        case 5: { if (r.nextFloat() < .012f) { env = r.nextFloat(); c = .1f + .35f * r.nextFloat(); } env *= .985f; a += c * (w * env - a); b += .25f * (w - b); y = a * 2.5f + b * .12f; break; }
                        case 6: { if (r.nextFloat() < .0012f) env = (r.nextBool() ? 1.0f : -1.0f) * (.3f + .7f * r.nextFloat()); y = env; env *= .55f; break; }                       // Crackle
                        case 7: { const float fc = .02f + .018f * std::sin (cyc * 2.0f) + .008f * std::sin (cyc * 7.0f); c += fc * (w - .35f * c - d); d += fc * c; y = d * 2.0f + c * .3f; break; }
                        case 8: { static const float hz[] { 1130, 1870, 2710, 3490, 5210 }; for (int k = 0; k < 5; ++k) y += std::sin (juce::MathConstants<float>::twoPi * std::round (hz[k] * (float) n / 48000.0f) * (float) i / (float) n + (float) k) * (.8f + .2f * std::sin (cyc * (float) (k + 1))) / (float) (k + 1); y += w * .03f; break; }
                        case 9: { const float fc = .16f; c += fc * (w - .9f * c - d); d += fc * c; a += .1f * (w - a); y = c * .9f + (w - a) * .12f; break; }                       // Breath
                        default: { if (i % 24 == 0) held = std::round (white() * 4.0f) / 4.0f; if ((i / 3000) % 3 == 1 && i % 7 == 0) held = -held; y = held; e = held; break; }     // Digital Hash
                    }
                    v[(size_t) i] = y;
                }
            }
            double sum = 0.0;
            for (float x : v) sum += x;
            const float dc = (float) (sum / n);
            float peak = 1.0e-6f;
            sum = 0.0;
            for (auto& x : v) { x -= dc; peak = juce::jmax (peak, std::abs (x)); sum += x * x; }
            const float g = juce::jmin (1.0f / peak, 0.35f / (float) std::sqrt (sum / n));
            for (auto& x : v) x *= g;
            // Naht der Schleife überblenden
            for (int i = 0; i < 512; ++i) { const float t = (float) i / 512.0f; v[(size_t) i] = v[(size_t) i] * t + v[(size_t) (n - 512 + i)] * (1.0f - t); }
            juce::ignoreUnused (e);
            v.resize ((size_t) (n - 512));
            v.shrink_to_fit();
            return v;
        }

        juce::CriticalSection& cacheLock()              { static juce::CriticalSection l; return l; }
    }

    int numWavetables()                                 { return (int) allGenerators().size(); }

    WavetablePtr getWavetable (int index)
    {
        const juce::ScopedLock sl (cacheLock());
        static std::vector<WavetablePtr> cache ((size_t) numWavetables());
        index = juce::jlimit (0, numWavetables() - 1, index);
        auto& t = cache[(size_t) index];
        if (t == nullptr) t = render (allGenerators()[(size_t) index]);
        return t;
    }

    WavetablePtr getSubTable()
    {
        const juce::ScopedLock sl (cacheLock());
        static const WavetablePtr t = render ([] (double p, Frame& f)
        {
            const int shape = juce::roundToInt (p * (Wavetable::frames - 1));
            f.wave ([shape] (double x) { switch (shape) { case 0: return sine (x); case 1: return tri (x); case 2: return saw (x); case 3: return pulse (x, .5); case 4: return pulse (x, .25); case 5: return pulse (x, .125); default: return sine (x); } });
        });
        return t;
    }

    NoisePtr getNoise (int index)
    {
        const juce::ScopedLock sl (cacheLock());
        static std::array<NoisePtr, 11> cache;
        auto& t = cache[(size_t) juce::jlimit (0, 10, index)];
        if (t == nullptr) t = std::make_shared<const std::vector<float>> (makeNoise (juce::jlimit (0, 10, index)));
        return t;
    }
}
