#include "Engine.h"

namespace oz
{
    namespace
    {
        constexpr float tau = juce::MathConstants<float>::twoPi, pi = juce::MathConstants<float>::pi;
        constexpr int ringSize = 512;
        inline float clamp01 (float x)              { return x < 0.0f ? 0.0f : x > 1.0f ? 1.0f : x; }
        inline float frac (float x)                 { return x - std::floor (x); }

        inline float curve (int c, float u)
        {
            switch ((ModCurve) c)
            {
                case ModCurve::expo:  return u * u * u;
                case ModCurve::log:   return 1.0f - (1.0f - u) * (1.0f - u) * (1.0f - u);
                case ModCurve::s:     return u * u * (3.0f - 2.0f * u);
                case ModCurve::steps: return juce::jmin (1.0f, std::floor (u * 4.999f) * 0.25f);
                default:              return u;
            }
        }
        bool alwaysBipolar (int src)                { return (src >= Src::oscA && src < Src::velocity) || src == Src::pitchBend; }

        inline float hermite (const float* t, float pos)
        {
            const int i = (int) pos; const float f = pos - (float) i;
            const float a = t[i - 1], b = t[i], c = t[i + 1], d = t[i + 2];
            const float c1 = 0.5f * (c - a), c2 = a - 2.5f * b + 2.0f * c - 0.5f * d, c3 = 0.5f * (d - a) + 1.5f * (b - c);
            return ((c3 * f + c2) * f + c1) * f + b;
        }
        inline float linear (const float* t, float pos)
        {
            const int i = (int) pos; const float f = pos - (float) i;
            return t[i] + f * (t[i + 1] - t[i]);
        }

        /** Phasen-Warps auf p (0..1). factor: um wie viel die Welle dabei schneller laufen kann (für die Bandbegrenzung). */
        float warpSpeed (int w, float a)
        {
            switch ((Warp) w)
            {
                case Warp::sync:   return std::exp2 (4.0f * a);
                case Warp::bendP: case Warp::bendM: case Warp::asymP: case Warp::asymM: return 1.0f + 5.0f * a;
                case Warp::bendPM: case Warp::asymPM: return 1.0f + 10.0f * std::abs (a - 0.5f);
                case Warp::pwm:    return 1.0f / (1.0f - 0.95f * a);
                case Warp::mirror: return 1.0f + a;
                case Warp::remap1: case Warp::remap2: case Warp::remap3: case Warp::remap4: return 1.0f + 2.0f * a;
                default:           return 1.0f;
            }
        }

        void phaseWarp (int w, float a, float* p, float* gain, bool& useGain, int n)
        {
            const auto bias = [] (float x, float c) { return x / (x + c * (1.0f - x) + 1.0e-9f); };
            switch ((Warp) w)
            {
                case Warp::sync:   { const float r = std::exp2 (4.0f * a); for (int i = 0; i < n; ++i) { const float x = p[i] * r; p[i] = x - std::floor (x); } break; }
                case Warp::bendP: case Warp::bendM: case Warp::bendPM:
                {
                    const float amt = w == (int) Warp::bendP ? a : w == (int) Warp::bendM ? -a : 2.0f * a - 1.0f, c = std::exp2 (amt * 4.0f);
                    for (int i = 0; i < n; ++i) p[i] = p[i] < 0.5f ? 0.5f * bias (2.0f * p[i], c) : 1.0f - 0.5f * bias (2.0f - 2.0f * p[i], c);
                    break;
                }
                case Warp::pwm:    { const float r = 1.0f / (1.0f - 0.95f * a); for (int i = 0; i < n; ++i) p[i] = juce::jmin (0.99999f, p[i] * r); break; }
                case Warp::asymP: case Warp::asymM: case Warp::asymPM:
                {
                    const float amt = w == (int) Warp::asymP ? a : w == (int) Warp::asymM ? -a : 2.0f * a - 1.0f, c = std::exp2 (amt * 4.0f);
                    for (int i = 0; i < n; ++i) p[i] = bias (p[i], c);
                    break;
                }
                case Warp::flip:   { useGain = true; const float t = 1.0f - a; for (int i = 0; i < n; ++i) if (p[i] > t) gain[i] = -gain[i]; break; }
                case Warp::mirror: for (int i = 0; i < n; ++i) { const float m = p[i] < 0.5f ? 2.0f * p[i] : 2.0f - 2.0f * p[i]; p[i] = juce::jmin (0.99999f, p[i] + a * (m - p[i])); } break;
                case Warp::remap1: for (int i = 0; i < n; ++i) p[i] = frac (p[i] + a * 0.32f * std::sin (tau * p[i])); break;
                case Warp::remap2: for (int i = 0; i < n; ++i) p[i] = frac (p[i] + a * 0.22f * std::sin (2.0f * tau * p[i])); break;
                case Warp::remap3: for (int i = 0; i < n; ++i) p[i] = frac (p[i] + a * 0.12f * std::sin (4.0f * tau * p[i])); break;
                case Warp::remap4: for (int i = 0; i < n; ++i) { const float s = p[i] * p[i] * (3.0f - 2.0f * p[i]); p[i] += a * (s * s * (3.0f - 2.0f * s) - p[i]); } break;
                case Warp::quantize: { const float q = std::exp2 (7.0f - 6.0f * a), iq = 1.0f / q; if (a > 0.001f) for (int i = 0; i < n; ++i) p[i] = std::floor (p[i] * q) * iq; break; }
                default: break;
            }
        }
        bool isPhaseWarp (int w)                    { return w >= (int) Warp::sync && w <= (int) Warp::quantize; }
    }

    //==============================================================================
    void renderLfo (const LfoShape& s, std::array<std::array<float, Compiled::lfoSize + 2>, 2>& out)
    {
        constexpr int size = Compiled::lfoSize;
        size_t k = 0;
        for (int i = 0; i <= size; ++i)
        {
            const float x = (float) i / (float) size;
            while (k + 2 < s.size() && x >= s[k + 1].x) ++k;
            const auto& a = s[k]; const auto& b = s[k + 1];
            const float u = b.x - a.x > 1.0e-6f ? clamp01 ((x - a.x) / (b.x - a.x)) : 1.0f;
            out[0][(size_t) i] = clamp01 (a.y + (b.y - a.y) * bend (u, a.c));
        }
        out[0][(size_t) size + 1] = out[0][(size_t) size];

        // Path: gleiche Geschwindigkeit entlang der Linie statt entlang der Zeit
        std::vector<float> len (1, 0.0f);
        for (int i = 1; i <= size; ++i) len.push_back (len.back() + std::hypot (1.0f / (float) size, out[0][(size_t) i] - out[0][(size_t) i - 1]));
        int j = 0;
        for (int i = 0; i <= size; ++i)
        {
            const float want = len.back() * (float) i / (float) size;
            while (j < size && len[(size_t) j + 1] < want) ++j;
            out[1][(size_t) i] = out[0][(size_t) juce::jmin (size, j)];
        }
        out[1][(size_t) size + 1] = out[1][(size_t) size];
    }

    //==============================================================================
    struct Engine::Voice
    {
        struct Env { int stage = -1; float t = 0, from = 0, value = 0; };   // -1 aus, 0 A, 1 H, 2 D, 3 S, 4 R

        bool active = false, down = false, sustained = false, fading = false;
        int note = 0, channel = 0, seqStep = 0;
        float velocity = 0, pitch = 0, target = 0, glideFrom = 0, glideT = 1, age = 0, fade = 1, polyAt = 0;
        juce::uint64 order = 0;
        std::array<Env, numEnv> env;
        std::array<Lfo, numLfo> lfo;
        std::array<float, 8> rnd {};
        std::array<float, Src::count> src {};
        std::array<float, numLfo> rise {};
        std::array<float, numParams> mod {};

        double ph[numOsc][16] {}, subPh = 0, noisePos = 0;
        float last[numOsc][16] {};
        Svf warpF[numOsc][2][2];
        OnePole subTone, noiseTone[2];
        float gain[5][2] {}, filGain[2][2] {}, amp = 0;
        bool gainFresh = true, noiseDone = false;
        VoiceFilter filter[numFil];
        float ring[numSources][ringSize] {};
        int ringPos = 0;
        float lastSrc[numSources] {};
    };

    Engine::Engine()
    {
        for (int i = 0; i < numVoices; ++i) voices.push_back (std::make_unique<Voice>());
        for (auto& m : ui.envPos) m = -1.0f;
    }
    Engine::~Engine() = default;

    void Engine::prepare (double sampleRate, int oversampling)
    {
        fs = sampleRate; os = juce::jlimit (1, maxOs, oversampling); fsOs = fs * os;
        for (auto& v : voices) for (auto& f : v->filter) f.prepare (fsOs);
        reset();
    }

    void Engine::reset()
    {
        for (auto& v : voices) { v->active = false; v->fading = false; v->down = false; v->sustained = false; }
        for (auto& b : hb) for (auto& c : b) for (auto& h : c) h.reset();
        numHeld = heldTotal = 0; keyDown.fill (false); sustain.fill (false); bend.fill (0); pressure.fill (0); slide.fill (0);
        leader = nullptr; snapNext = true; silent = 0; lastPitch = -1;
    }

    inline float Engine::vP (const Voice& v, int i) const { return clamp01 (val[(size_t) i] + v.mod[(size_t) i]); }

    //==============================================================================
    float Engine::notePitch (int note) const
    {
        float n = (float) (note + iv (gloP (G::kbTrans)));
        const int key = iv (gloP (G::kbKey));
        if (key > 0)      // Tonleiter: nach unten auf den nächsten Ton der Leiter
        {
            struct Scale { int root; int mask; };
            const auto bits = [] (std::initializer_list<int> l) { int m = 0; for (int x : l) m |= 1 << x; return m; };
            static const int major = bits ({ 0, 2, 4, 5, 7, 9, 11 }), minor = bits ({ 0, 2, 3, 5, 7, 8, 10 });
            static const Scale sc[] { { 0, major }, { 0, minor }, { 2, minor }, { 4, minor }, { 5, major }, { 7, major }, { 9, minor }, { 2, bits ({ 0, 2, 3, 5, 7, 9, 10 }) },
                                      { 4, bits ({ 0, 1, 3, 5, 7, 8, 10 }) }, { 5, bits ({ 0, 2, 4, 6, 7, 9, 11 }) }, { 7, bits ({ 0, 2, 4, 5, 7, 9, 10 }) }, { 0, bits ({ 0, 2, 4, 7, 9 }) }, { 9, bits ({ 0, 3, 5, 6, 7, 10 }) } };
            const auto& s = sc[juce::jlimit (0, 12, key - 1)];
            int k = juce::jmax (0, (int) n);
            while (((s.mask >> (((k - s.root) % 12 + 12) % 12)) & 1) == 0) --k;
            n = (float) k;
        }
        if (iv (gloP (G::tuning)) == 1)
        {
            static const float cents[] { 0, 11.73f, 3.91f, 15.64f, -13.69f, -1.96f, -9.78f, 1.96f, 13.69f, -15.64f, 17.60f, -11.73f };
            n += cents[((int) n % 12 + 12) % 12] * 0.01f;
        }
        return n;
    }

    float Engine::velocityCurve (float v) const
    {
        static const float base[] { 0.6f, 1.0f, 1.7f };
        return std::pow (juce::jlimit (0.0f, 1.0f, v), base[juce::jlimit (0, 2, iv (gloP (G::kbCurve)))] * std::exp2 (-0.4f * val[(size_t) gloP (G::kbVel)]));
    }

    Engine::Voice& Engine::allocate()
    {
        const int limit = juce::jlimit (1, maxPoly, juce::jmin (iv (gloP (G::voices)), iv (gloP (G::cpuLimit))));
        int used = 0;
        Voice* victim = nullptr;
        for (auto& p : voices)
        {
            auto& v = *p;
            if (! v.active || v.fading) continue;
            ++used;
            const auto better = [] (const Voice& a, const Voice& b) { const bool ra = ! a.down && ! a.sustained, rb = ! b.down && ! b.sustained; return ra != rb ? ra : a.order < b.order; };
            if (victim == nullptr || better (v, *victim)) victim = &v;
        }
        if (used >= limit && victim != nullptr)
        {
            if (bv (gloP (G::stealSoft))) victim->fading = true;
            else victim->active = false;
        }
        Voice* oldestFade = nullptr;
        for (auto& p : voices)
        {
            if (! p->active) return *p;
            if (p->fading && (oldestFade == nullptr || p->fade < oldestFade->fade)) oldestFade = p.get();
        }
        return oldestFade != nullptr ? *oldestFade : *voices.front();
    }

    void Engine::trigger (Voice& v, bool legatoNote, bool fresh)
    {
        for (int e = 0; e < numEnv; ++e)
        {
            auto& q = v.env[(size_t) e];
            if (fresh) q = {};
            if (legatoNote && bv (envP (e, E::legato)) && ! fresh) continue;
            if (! legatoNote && bv (envP (e, E::inv))) continue;
            q.from = bv (envP (e, E::retrig)) ? 0.0f : q.value;
            q.stage = 0; q.t = 0; q.value = q.from;
        }
        for (int i = 0; i < numLfo; ++i)
        {
            const float smooth = v.lfo[(size_t) i].smooth;
            v.lfo[(size_t) i] = {};
            v.lfo[(size_t) i].smooth = smooth; v.lfo[(size_t) i].fresh = fresh;
            v.lfo[(size_t) i].sx = 0.1f + rng.nextFloat() * 4.0f;
        }
        v.age = 0;
    }

    void Engine::noteOn (int channel, int note, float velocity)
    {
        const int mode = iv (gloP (G::mode));
        const bool overlapping = heldTotal > 0;
        if (! keyDown[(size_t) note]) { keyDown[(size_t) note] = true; ++heldTotal; }
        for (int i = 0; i < numHeld; ++i) if (held[(size_t) i] == note) { std::copy (held.begin() + i + 1, held.begin() + numHeld, held.begin() + i); --numHeld; break; }
        if (numHeld < 128) held[(size_t) numHeld++] = note;

        const float pitch = notePitch (note);
        const bool glide = val[(size_t) gloP (G::glide)] > 0.0005f && lastPitch >= 0 && (overlapping || bv (gloP (G::glideAlways)));

        Voice* v = nullptr;
        bool fresh = true;
        if (mode != 0)
        {
            for (auto& p : voices) if (p->active && ! p->fading && (v == nullptr || p->order > v->order)) v = p.get();
            if (v != nullptr) { for (auto& p : voices) if (p->active && p.get() != v) p->fading = true; fresh = false; }
        }
        else                    // gleiche Taste noch einmal: alte Stimme loslassen
            for (auto& p : voices) if (p->active && p->note == note && p->channel == channel && (p->down || p->sustained)) { p->down = p->sustained = false; releaseNote (*p); }

        if (v == nullptr) v = &allocate();
        const bool wasReleased = ! fresh && ! v->down;
        if (fresh)
        {
            v->active = true; v->fading = false; v->fade = 1; v->amp = 0; v->gainFresh = true; v->noiseDone = false; v->polyAt = 0;
            for (auto& r : v->rnd) r = rng.nextFloat() * 2.0f - 1.0f;
            const float startRnd = val[(size_t) gloP (G::vcStart)];
            for (int o = 0; o < numOsc; ++o)
            {
                const bool uni = iv (oscP (o, O::uni)) > 1;
                for (auto& x : v->ph[o]) x = uni ? rng.nextFloat() * val[(size_t) oscP (o, O::rnd)] : rng.nextFloat() * startRnd;
                std::fill (std::begin (v->last[o]), std::end (v->last[o]), 0.0f);
                for (auto& a : v->warpF[o]) for (auto& f : a) f.reset();
            }
            v->subPh = frac (val[(size_t) subP (S::phase)] / 360.0f + rng.nextFloat() * val[(size_t) subP (S::rnd)]);
            v->noisePos = frac (val[(size_t) noiP (N::start)] / 100.0f + val[(size_t) noiP (N::phase)] / 360.0f + (iv (noiP (N::play)) == 0 ? 0.0f : rng.nextFloat() * val[(size_t) noiP (N::rnd)] / 100.0f));
            v->subTone.reset(); for (auto& t : v->noiseTone) t.reset();
            for (auto& f : v->filter) f.reset();
            for (auto& r : v->ring) std::fill (std::begin (r), std::end (r), 0.0f);
            std::fill (std::begin (v->lastSrc), std::end (v->lastSrc), 0.0f);
            v->mod.fill (0);
        }
        v->note = note; v->channel = channel; v->down = true; v->sustained = false; v->velocity = velocityCurve (velocity); v->order = ++counter;
        v->seqStep = seqCounter++ & 7;
        v->target = pitch;
        v->glideFrom = glide ? (fresh ? lastPitch : v->pitch) : pitch;
        v->pitch = v->glideFrom; v->glideT = 0;
        lastPitch = pitch;
        if (fresh || mode == 1 || wasReleased || ! overlapping) trigger (*v, overlapping, fresh);
        else                    // Legato: nur Hüllkurven, die ausdrücklich auf Bindung reagieren
            for (int e = 0; e < numEnv; ++e) if (bv (envP (e, E::inv))) { auto& q = v->env[(size_t) e]; q.from = q.value; q.stage = 0; q.t = 0; }
        leader = v;
    }

    void Engine::releaseNote (Voice& v)
    {
        for (auto& e : v.env) if (e.stage >= 0 && e.stage < 4) { e.stage = 4; e.t = 0; e.from = e.value; }
    }

    void Engine::noteOff (int channel, int note)
    {
        if (keyDown[(size_t) note]) { keyDown[(size_t) note] = false; --heldTotal; }
        for (int i = 0; i < numHeld; ++i) if (held[(size_t) i] == note) { std::copy (held.begin() + i + 1, held.begin() + numHeld, held.begin() + i); --numHeld; break; }

        if (iv (gloP (G::mode)) != 0 && numHeld > 0)
        {
            const int back = held[(size_t) numHeld - 1];
            for (auto& p : voices)
                if (p->active && ! p->fading && p->note == note && p->down)
                {
                    p->note = back; p->target = notePitch (back); p->glideT = 0;
                    p->glideFrom = val[(size_t) gloP (G::glide)] > 0.0005f ? p->pitch : p->target; p->pitch = p->glideFrom; lastPitch = p->target;
                }
            return;
        }
        for (auto& p : voices)
            if (p->active && p->down && p->note == note && p->channel == channel)
            {
                p->down = false;
                if (sustain[(size_t) channel]) p->sustained = true;
                else releaseNote (*p);
            }
    }

    void Engine::handle (const juce::MidiMessage& m)
    {
        const int c = juce::jlimit (0, 15, m.getChannel() - 1);
        if (m.isNoteOn())              noteOn (c, m.getNoteNumber(), m.getFloatVelocity());
        else if (m.isNoteOff())        noteOff (c, m.getNoteNumber());
        else if (m.isPitchWheel())     bend[(size_t) c] = juce::jlimit (-1.0f, 1.0f, (float) (m.getPitchWheelValue() - 8192) / 8191.0f);
        else if (m.isChannelPressure()) pressure[(size_t) c] = (float) m.getChannelPressureValue() / 127.0f;
        else if (m.isAftertouch())     { for (auto& v : voices) if (v->active && v->note == m.getNoteNumber()) v->polyAt = (float) m.getAfterTouchValue() / 127.0f; }
        else if (m.isAllNotesOff() || m.isAllSoundOff())
        {
            for (auto& v : voices) if (v->active) { v->down = v->sustained = false; if (m.isAllSoundOff()) v->fading = true; else releaseNote (*v); }
            keyDown.fill (false); numHeld = heldTotal = 0;
        }
        else if (m.isController())
        {
            const float x = (float) m.getControllerValue() / 127.0f;
            if (m.getControllerNumber() == 1) wheel = x;
            else if (m.getControllerNumber() == 74) slide[(size_t) c] = x;
            else if (m.getControllerNumber() == 64)
            {
                sustain[(size_t) c] = x >= 0.5f;
                if (x < 0.5f) for (auto& v : voices) if (v->active && v->sustained && v->channel == c) { v->sustained = false; releaseNote (*v); }
            }
        }
    }

    //==============================================================================
    void Engine::updateValues (int n)
    {
        const float k = snapNext ? 1.0f : 1.0f - std::exp (-(float) n / (0.004f * (float) fs));
        static const auto smooth = [] { std::array<bool, numParams> a {}; for (int i = 0; i < numParams; ++i) a[(size_t) i] = defs()[(size_t) i].kind == Kind::cont; return a; }();
        for (int i = 0; i < numParams; ++i)
        {
            const float r = raw[(size_t) i]->load (std::memory_order_relaxed);
            auto& v = val[(size_t) i];
            v = smooth[(size_t) i] ? v + k * (r - v) : r;
        }
        snapNext = false;
    }

    void Engine::evalMods (const float* src, const float* rise, float* mod)
    {
        for (int d : cp->dests) mod[d] = 0;
        for (auto& m : cp->mods)
        {
            float x = curve (m.curve, src[m.src]);
            if (m.bipolar || alwaysBipolar (m.src)) x = 2.0f * x - 1.0f;
            if (m.via >= 0) x *= src[m.via];
            if (m.src >= Src::lfo && m.src < Src::macro) x *= rise[m.src - Src::lfo];
            mod[m.dst] += x * m.amount;
        }
        if (cp->voiceSeqDst >= 0) mod[cp->voiceSeqDst] += src[Src::voiceSeq] - 0.5f;
    }

    float Engine::lfoStep (Lfo& s, int i, const float* mod, float dt, bool isGlobal)
    {
        const auto P = [&] (int f) { const int k = lfoP (i, f); return clamp01 (val[(size_t) k] + mod[k]); };
        const int mode = iv (lfoP (i, L::mode)), trig = iv (lfoP (i, L::trig)), sync = iv (lfoP (i, L::sync)), dir = iv (lfoP (i, L::dir));
        const float r = P (L::rate);
        double beats = 0, hz;
        if (sync == 3) hz = conv::lfoHz (r);
        else { beats = conv::divBeats (conv::div (r)) * (sync == 1 ? 2.0 / 3.0 : sync == 2 ? 1.5 : 1.0); hz = tp.bpm / 60.0 / beats; }

        if (mode == 2 || mode == 3)            // Chaos: Lorenz / Rössler, Tempo folgt der Rate
        {
            float t = juce::jmin (0.4f, dt * (float) hz * (mode == 2 ? 1.6f : 6.0f));
            while (t > 0)
            {
                const float h = juce::jmin (t, 0.01f); t -= h;
                const float x = s.sx, y = s.sy, z = s.sz;
                if (mode == 2) { s.sx += h * 10.0f * (y - x); s.sy += h * (x * (28.0f - z) - y); s.sz += h * (x * y - 2.6667f * z); }
                else           { s.sx += h * (-y - z); s.sy += h * (x + 0.2f * y); s.sz += h * (0.2f + z * (x - 5.7f)); }
            }
            if (! std::isfinite (s.sx + s.sy + s.sz) || std::abs (s.sx) > 100.0f) { s.sx = 1; s.sy = 1; s.sz = 1; }
            s.out = clamp01 (mode == 2 ? 0.5f + s.sx / 40.0f : 0.5f + s.sx / 24.0f);
        }
        else
        {
            if (isGlobal && sync != 3 && tp.playing) s.ph = ppqNow / beats;       // Free läuft mit dem Song
            const double now = s.ph;
            s.ph += hz * dt;
            double p = now;
            if (trig == 2) { p = juce::jmin (p, 0.99999); }
            const double cycle = std::floor (p);
            float x = (float) (p - cycle);
            if (dir == 1) x = 1.0f - x;
            else if (dir == 2) x = 1.0f - std::abs (2.0f * x - 1.0f);
            x = trig == 2 ? juce::jmin (1.0f, x + P (L::phase)) : frac (x + P (L::phase));
            ui.lfoPhase[(size_t) i].store (x, std::memory_order_relaxed);

            if (mode == 4)
            {
                const int step = (int) std::floor (p * iv (lfoP (i, L::grid)));
                if (step != s.step) { s.step = step; s.hold = rng.nextFloat(); }
                s.out = s.hold;
            }
            else
            {
                const auto& t = cp->lfo[(size_t) i][mode == 1 ? 1 : 0];
                const float pos = x * (float) Compiled::lfoSize; const int k = (int) pos;
                s.out = t[(size_t) k] + (pos - (float) k) * (t[(size_t) k + 1] - t[(size_t) k]);
            }
        }
        const float sm = P (L::smooth);
        if (s.fresh || sm < 0.002f) { s.smooth = s.out; s.fresh = false; }
        else s.smooth += (1.0f - std::exp (-dt / (0.6f * sm * sm))) * (s.out - s.smooth);
        ui.lfoValue[(size_t) i].store (s.smooth, std::memory_order_relaxed);
        return s.smooth;
    }

    //==============================================================================
    void Engine::renderOsc (Voice& v, int o, int n)
    {
        const int w[2] { iv (oscP (o, O::w1)), iv (oscP (o, O::w2)) };
        const float wr = val[(size_t) gloP (G::vcWarp)] * v.rnd[6] * 0.5f;
        const float amt[2] { clamp01 (vP (v, oscP (o, O::w1a)) + (w[0] > 0 ? wr : 0.0f)), clamp01 (vP (v, oscP (o, O::w2a)) + (w[1] > 0 ? wr : 0.0f)) };

        // Quellen für FM, PD, AM, RM: gleicher Abschnitt, wenn schon gerechnet, sonst (Ringschluss, Filter) einen Abschnitt später
        alignas (32) float ext[2][maxOsBlock];
        bool hasExt[2] {}, fm = false, pd = false, self = false;
        for (int k = 0; k < 2; ++k)
        {
            const int c = w[k];
            int base = -1;
            if (c >= (int) Warp::fm0 && c < (int) Warp::fmEnd) { base = (int) Warp::fm0; }
            else if (c >= (int) Warp::pd0 && c < (int) Warp::pdEnd) { base = (int) Warp::pd0; }
            else if (c >= (int) Warp::am0 && c < (int) Warp::amEnd) { base = (int) Warp::am0; }
            else if (c >= (int) Warp::rm0 && c < (int) Warp::rmEnd) { base = (int) Warp::rm0; }
            else if (c == (int) Warp::pdSelf) self = true;
            if (base < 0) continue;
            const int src = warpSource (o, c - base);
            if (src < 5 && (busy & (1 << src)) == 0) renderSource (v, src, n);
            hasExt[k] = true;
            if (src < 5 && (done & (1 << src)) != 0) std::copy (mono[src], mono[src] + n, ext[k]);
            else for (int i = 0; i < n; ++i) ext[k][i] = v.ring[src][(v.ringPos - maxBlock * os + i) & (ringSize - 1)];
            fm = fm || base == (int) Warp::fm0; pd = pd || base == (int) Warp::pd0;
        }

        const int uni = juce::jlimit (1, 16, juce::jmin (iv (oscP (o, O::uni)), iv (gloP (G::uniMax))));
        const float semis = v.pitch + (float) iv (oscP (o, O::oct)) * 12.0f + (float) iv (oscP (o, O::sem)) + (float) iv (oscP (o, O::fin)) * 0.01f
                          + (vP (v, oscP (o, O::pit)) - 0.5f) * 48.0f + v.rnd[0] * val[(size_t) gloP (G::vcPitch)];
        const float freq = val[(size_t) gloP (G::a4)] * std::exp2 ((semis - 69.0f) / 12.0f);
        const float inc = juce::jmin (0.49f, freq / (float) fsOs);

        const auto* table = cp->table[o].get();
        const float speed = juce::jmax (1.0f, warpSpeed (w[0], amt[0]) * warpSpeed (w[1], amt[1]));
        const float allowed = (os > 1 ? 0.5f : 0.6f) / (inc * juce::jmin (speed, 24.0f));
        const int level = juce::jlimit (0, Wavetable::levels - 1, (int) std::ceil (std::log2 (1024.0f / juce::jmax (1.0f, allowed))));

        const float pos = vP (v, oscP (o, O::pos)) * (float) (Wavetable::frames - 1);
        const int interp = iv (gloP (G::interp));
        const int f0 = interp == 2 ? juce::roundToInt (pos) : juce::jmin ((int) pos, Wavetable::frames - 1);
        const float fx = interp == 2 ? 0.0f : pos - (float) f0;
        const float* A = table->get (level, f0);
        const float* C = fx > 0.001f ? table->get (level, f0 + 1) : nullptr;
        if (leader == &v) ui.pos[(size_t) o].store (pos / (float) (Wavetable::frames - 1), std::memory_order_relaxed);

        const bool cubic = interp == 0;
        const auto read = [&] (float x)
        {
            const float q = x * (float) Wavetable::size;
            const float a = cubic ? hermite (A, q) : linear (A, q);
            return C == nullptr ? a : a + fx * ((cubic ? hermite (C, q) : linear (C, q)) - a);
        };

        auto& out = sbuf[(size_t) o];
        std::fill (out.l, out.l + n, 0.0f); std::fill (out.r, out.r + n, 0.0f);

        const float det = vP (v, oscP (o, O::det)) * (1.0f + v.rnd[5] * val[(size_t) gloP (G::vcDetune)]);
        const float cents = 100.0f * std::pow (juce::jmax (0.0f, det), 1.5f), bld = vP (v, oscP (o, O::bld)), wid = vP (v, oscP (o, O::wid));
        const float gc = uni < 3 ? 1.0f : std::cos (bld * pi * 0.5f) + 0.05f, gs = uni < 3 ? 1.0f : std::sin (bld * pi * 0.5f);
        float norm = 0;
        for (int k = 0; k < uni; ++k) { const bool centre = uni % 2 == 1 ? k == uni / 2 : (k == uni / 2 || k == uni / 2 - 1); const float g = centre ? gc : gs; norm += g * g; }
        norm = 1.0f / std::sqrt (juce::jmax (1.0e-6f, norm));

        int odd = -1;
        for (int k = 0; k < 2; ++k) if (w[k] == (int) Warp::oddEven) odd = k;
        const float oe = odd >= 0 ? 2.0f * amt[odd] - 1.0f : 0.0f, oeN = 1.0f / (1.0f + std::abs (oe));

        alignas (32) float p[maxOsBlock], ga[maxOsBlock];
        for (int k = 0; k < uni; ++k)
        {
            const float x = uni == 1 ? 0.0f : 2.0f * (float) k / (float) (uni - 1) - 1.0f;
            const bool centre = uni % 2 == 1 ? k == uni / 2 : (k == uni / 2 || k == uni / 2 - 1);
            const float g = (centre ? gc : gs) * norm, pan = uni == 1 ? 0.0f : ((k & 1) ? 1.0f : -1.0f) * wid * (0.35f + 0.65f * std::abs (x)) * (uni % 2 == 1 && centre ? 0.0f : 1.0f);
            const float gl = g * std::sqrt (1.0f - pan), gr = g * std::sqrt (1.0f + pan);
            const float step = inc * std::exp2 (x * cents / 1200.0f);
            double& phase = v.ph[o][k];

            if (fm)
            {
                double q = phase;
                for (int i = 0; i < n; ++i)
                {
                    p[i] = (float) q;
                    float m = 0;
                    for (int s = 0; s < 2; ++s) if (hasExt[s] && w[s] < (int) Warp::fmEnd) m += amt[s] * amt[s] * 8.0f * ext[s][i];
                    q += step * (1.0f + m); q -= std::floor (q);
                }
                phase = q;
            }
            else
            {
                const float b = (float) phase;
                for (int i = 0; i < n; ++i) { const float q = b + step * (float) i; p[i] = q - (float) (int) q; }
                phase += (double) step * n; phase -= std::floor (phase);
            }
            if (pd) for (int s = 0; s < 2; ++s) if (hasExt[s] && w[s] >= (int) Warp::pd0 && w[s] < (int) Warp::pdEnd) for (int i = 0; i < n; ++i) p[i] = frac (p[i] + amt[s] * ext[s][i]);

            bool useGain = false;
            std::fill (ga, ga + n, 1.0f);
            for (int s = 0; s < 2; ++s) if (isPhaseWarp (w[s])) phaseWarp (w[s], amt[s], p, ga, useGain, n);

            if (self)
            {
                const float a = 0.55f * ((w[0] == (int) Warp::pdSelf ? amt[0] : 0.0f) + (w[1] == (int) Warp::pdSelf ? amt[1] : 0.0f));
                float y = v.last[o][k];
                for (int i = 0; i < n; ++i) { y = 0.5f * (y + read (frac (p[i] + a * y))); p[i] = y * ga[i]; }
                v.last[o][k] = y;
            }
            else if (odd >= 0) for (int i = 0; i < n; ++i) p[i] = (read (p[i]) + oe * read (p[i] >= 0.5f ? p[i] - 0.5f : p[i] + 0.5f)) * oeN * ga[i];
            else if (useGain) for (int i = 0; i < n; ++i) p[i] = read (p[i]) * ga[i];
            else if (cubic && C == nullptr) for (int i = 0; i < n; ++i) p[i] = hermite (A, p[i] * (float) Wavetable::size);
            else for (int i = 0; i < n; ++i) p[i] = read (p[i]);

            for (int i = 0; i < n; ++i) { out.l[i] += gl * p[i]; out.r[i] += gr * p[i]; }
        }

        // Warps auf das fertige Signal
        for (int s = 0; s < 2; ++s)
        {
            const int c = w[s]; const float a = amt[s];
            if (c == (int) Warp::lowpass || c == (int) Warp::highpass)
            {
                const bool lp = c == (int) Warp::lowpass;
                const float g = std::tan (pi * juce::jmin ((float) fsOs * 0.45f, conv::hz (lp ? 1.0f - a : a)) / (float) fsOs);
                float* ch[2] { out.l, out.r };
                for (int e = 0; e < 2; ++e) for (int i = 0; i < n; ++i) { float lo, bd, hi; v.warpF[o][s][e].tick (ch[e][i], g, 1.2f, lo, bd, hi); ch[e][i] = lp ? lo : hi; }
            }
            else if (c >= (int) Warp::dist0 && c <= (int) Warp::distEnd) { shapeBlock (c - (int) Warp::dist0, out.l, n, a); shapeBlock (c - (int) Warp::dist0, out.r, n, a); }
            else if (c >= (int) Warp::am0 && c < (int) Warp::amEnd) for (int i = 0; i < n; ++i) { const float m = 1.0f - a * 0.5f + a * 0.5f * ext[s][i]; out.l[i] *= m; out.r[i] *= m; }
            else if (c >= (int) Warp::rm0 && c < (int) Warp::rmEnd) for (int i = 0; i < n; ++i) { const float m = 1.0f - a + a * ext[s][i]; out.l[i] *= m; out.r[i] *= m; }
        }
    }

    void Engine::renderSub (Voice& v, int n)
    {
        const float semis = v.pitch + (float) iv (subP (S::oct)) * 12.0f + (float) iv (subP (S::sem)) + (float) iv (subP (S::fin)) * 0.01f + v.rnd[0] * val[(size_t) gloP (G::vcPitch)];
        const float inc = juce::jmin (0.49f, val[(size_t) gloP (G::a4)] * std::exp2 ((semis - 69.0f) / 12.0f) / (float) fsOs);
        const int level = juce::jlimit (0, Wavetable::levels - 1, (int) std::ceil (std::log2 (1024.0f * inc / 0.5f)));
        const float* t = cp->sub->get (level, iv (subP (S::shape)));
        const float tone = vP (v, subP (S::tone)), drive = vP (v, subP (S::drive));
        const float g = std::tan (pi * juce::jmin ((float) fsOs * 0.45f, 40.0f * std::exp2 (tone * 9.0f)) / (float) fsOs), G1 = g / (1.0f + g);
        auto& out = sbuf[3];
        const float b = (float) v.subPh;
        for (int i = 0; i < n; ++i) { const float q = b + inc * (float) i; out.l[i] = hermite (t, (q - (float) (int) q) * (float) Wavetable::size); }
        v.subPh += (double) inc * n; v.subPh -= std::floor (v.subPh);
        shapeBlock (0, out.l, n, drive);
        if (tone < 0.995f) for (int i = 0; i < n; ++i) out.l[i] = v.subTone.low (out.l[i], G1);
        std::copy (out.l, out.l + n, out.r);
    }

    void Engine::renderNoise (Voice& v, int n)
    {
        auto& out = sbuf[4];
        const auto& data = *cp->noise; const int len = (int) data.size();
        const int play = iv (noiP (N::play));
        const bool key = play == 2 || bv (noiP (N::key));
        const float semis = (vP (v, noiP (N::pit)) - 0.5f) * 48.0f * 1.5f + (key ? v.pitch - 60.0f : 0.0f);
        const double step = 48000.0 / fsOs * std::exp2 (semis / 12.0f);
        const float wid = vP (v, noiP (N::wid)), tone = vP (v, noiP (N::tone)), drive = vP (v, noiP (N::drive));
        double pos = v.noisePos * len;
        for (int i = 0; i < n; ++i)
        {
            if (v.noiseDone) { out.l[i] = out.r[i] = 0; continue; }
            const int a = (int) pos; const float f = (float) (pos - a);
            const auto at = [&] (int k) { return data[(size_t) (k >= len ? k - len : k)]; };
            const float x = at (a) + f * (at (a + 1) - at (a)), y = at (a + len / 2) + f * (at (a + len / 2 + 1) - at (a + len / 2));
            out.l[i] = x; out.r[i] = x + wid * (y - x);
            pos += step;
            if (pos >= len) { pos -= len; if (play == 0) v.noiseDone = true; }
        }
        v.noisePos = pos / len;
        shapeBlock (12, out.l, n, drive); shapeBlock (12, out.r, n, drive);
        if (tone < 0.995f)
        {
            const float g = std::tan (pi * juce::jmin ((float) fsOs * 0.45f, conv::hz (0.15f + 0.85f * tone)) / (float) fsOs), G1 = g / (1.0f + g);
            for (int i = 0; i < n; ++i) { out.l[i] = v.noiseTone[0].low (out.l[i], G1); out.r[i] = v.noiseTone[1].low (out.r[i], G1); }
        }
    }

    void Engine::renderSource (Voice& v, int k, int n)
    {
        const int bit = 1 << k;
        if ((done & bit) != 0 || (sounding & bit) == 0) return;
        busy |= bit;
        if (k < numOsc) renderOsc (v, k, n);
        else if (k == 3) renderSub (v, n);
        else renderNoise (v, n);
        auto& s = sbuf[(size_t) k];
        for (int i = 0; i < n; ++i) mono[k][i] = 0.5f * (s.l[i] + s.r[i]);
        busy &= ~bit; done |= bit;
    }

    //==============================================================================
    void Engine::renderVoice (Voice& v, int n)
    {
        const float dt = (float) n / (float) fs;
        auto& mod = v.mod;
        const auto P = [&] (int i) { return vP (v, i); };

        //--- Tonhöhe, Hüllkurven, Modulationsquellen ---
        const float glideMs = conv::glideMs (P (gloP (G::glide)));
        if (v.pitch != v.target)
        {
            const float T = juce::jmax (0.001f, glideMs * 0.001f);
            switch (iv (gloP (G::glideCurve)))
            {
                case 1:  { const float s = 12.0f / T * dt; v.pitch += juce::jlimit (-s, s, v.target - v.pitch); break; }
                case 2:  v.glideT = juce::jmin (1.0f, v.glideT + dt / T); v.pitch = v.glideFrom + (v.target - v.glideFrom) * v.glideT; break;
                default: v.pitch += (v.target - v.pitch) * (1.0f - std::exp (-4.0f * dt / T)); if (std::abs (v.target - v.pitch) < 0.005f) v.pitch = v.target; break;
            }
        }
        const float bendIn = bend[(size_t) v.channel];
        const float basePitch = v.pitch;
        v.pitch += bendIn * (bendIn > 0 ? val[(size_t) gloP (G::bendUp)] : val[(size_t) gloP (G::bendDn)]);

        for (int e = 0; e < numEnv; ++e)
        {
            auto& q = v.env[(size_t) e];
            if (q.stage < 0) { q.value = 0; continue; }
            const bool sync = iv (envP (e, E::sync)) == 1;
            const auto time = [&] (int f)
            {
                float p = P (envP (e, f));
                if (f == E::a) p = clamp01 (p + v.rnd[4] * val[(size_t) gloP (G::vcAttack)] * 0.3f);
                if (! sync) return f == E::h ? conv::ms (p) * 0.001f - 0.0005f : conv::ms (p) * 0.001f;
                const int d = (int) (p * 10.99f);           // 0 = sofort, sonst 1/64 .. 8 Takte
                return d == 0 ? 0.0005f : (float) (conv::divBeats (d - 1) * 60.0 / tp.bpm);
            };
            float left = dt;
            for (int guard = 0; guard < 6 && left > 0 && q.stage >= 0; ++guard)
            {
                if (q.stage == 3)
                {
                    if (bv (envP (e, E::loop)) && (v.down || v.sustained)) { q.stage = 0; q.t = 0; q.from = q.value; continue; }
                    q.value += (P (envP (e, E::s)) - q.value) * juce::jmin (1.0f, left * 200.0f); left = 0; break;
                }
                const float T = juce::jmax (1.0e-5f, q.stage == 0 ? time (E::a) : q.stage == 1 ? time (E::h) : q.stage == 2 ? time (E::d) : time (E::r));
                const float room = (1.0f - q.t) * T, use = juce::jmin (room, left);
                q.t += use / T; left -= use;
                const bool end = use >= room;
                const float u = end ? 1.0f : clamp01 (q.t);
                if (q.stage == 0)      q.value = q.from + (1.0f - q.from) * oz::bend (u, val[(size_t) envP (e, E::ca)] * 2.0f - 1.0f);
                else if (q.stage == 1) q.value = 1.0f;
                else if (q.stage == 2) q.value = 1.0f + (P (envP (e, E::s)) - 1.0f) * oz::bend (u, val[(size_t) envP (e, E::cd)] * 2.0f - 1.0f);
                else                   q.value = q.from * (1.0f - oz::bend (u, val[(size_t) envP (e, E::cr)] * 2.0f - 1.0f));
                if (end) { q.stage = q.stage == 4 ? -1 : q.stage + 1; q.t = 0; }
            }
            if (leader == &v) ui.envPos[(size_t) e].store (q.stage < 0 ? -1.0f : (float) q.stage + (q.stage == 3 ? 0.0f : q.t), std::memory_order_relaxed);
        }

        auto& src = v.src;
        for (int e = 0; e < numEnv; ++e) src[(size_t) (Src::env + e)] = v.env[(size_t) e].value;
        v.age += dt;
        for (int i = 0; i < numLfo; ++i)
        {
            if (! cp->lfoUsed[(size_t) i]) continue;
            src[(size_t) (Src::lfo + i)] = iv (lfoP (i, L::trig)) == 0 ? gsrc[(size_t) (Src::lfo + i)] : lfoStep (v.lfo[(size_t) i], i, mod.data(), dt, false);
            const float rise = conv::ms (P (lfoP (i, L::rise))) * 0.001f;
            v.rise[(size_t) i] = rise < 0.002f ? 1.0f : juce::jmin (1.0f, v.age / rise);
        }
        for (int i = 0; i < numMacro; ++i) src[(size_t) (Src::macro + i)] = P (macP (i));
        for (int i = 0; i < numSources; ++i) src[(size_t) (Src::oscA + i)] = clamp01 (0.5f + 0.5f * v.lastSrc[i]);
        src[Src::velocity] = v.velocity; src[Src::note] = clamp01 (v.target / 127.0f); src[Src::aftertouch] = juce::jmax (v.polyAt, pressure[(size_t) v.channel]);
        src[Src::modWheel] = wheel; src[Src::pitchBend] = 0.5f + 0.5f * bendIn; src[Src::mpeSlide] = slide[(size_t) v.channel]; src[Src::mpePress] = pressure[(size_t) v.channel];
        src[Src::random] = 0.5f + 0.5f * v.rnd[7]; src[Src::voiceSeq] = cp->voiceSeq[(size_t) v.seqStep]; src[Src::clipLane] = 0;
        evalMods (src.data(), v.rise.data(), mod.data());

        //--- Quellen ---
        const int no = n * os;
        sounding = 0; done = 0; busy = 0; vbusUsed = 0; finUsed = 0;
        for (int o = 0; o < numOsc; ++o) if (bv (oscP (o, O::on))) sounding |= 1 << o;
        if (bv (subP (S::on))) sounding |= 8;
        if (bv (noiP (N::on)) && cp->noise != nullptr) sounding |= 16;
        for (int k = 0; k < 5; ++k) renderSource (v, k, no);

        const auto target = [&] (auto& set, int& used, int k) -> Stereo&
        {
            if ((used & (1 << k)) == 0) { used |= 1 << k; std::fill (set[(size_t) k].l, set[(size_t) k].l + no, 0.0f); std::fill (set[(size_t) k].r, set[(size_t) k].r + no, 0.0f); }
            return set[(size_t) k];
        };
        const auto mixTo = [no] (Stereo& d, const Stereo& s, float g) { if (g != 0.0f) for (int i = 0; i < no; ++i) { d.l[i] += g * s.l[i]; d.r[i] += g * s.r[i]; } };

        struct Strip { int lvl, pan, route, s1, s2, direct, mute, solo; };
        static const Strip strips[5] {
            { oscP (0, O::lvl), oscP (0, O::pan), oscP (0, O::route), oscP (0, O::s1), oscP (0, O::s2), oscP (0, O::direct), oscP (0, O::mute), oscP (0, O::solo) },
            { oscP (1, O::lvl), oscP (1, O::pan), oscP (1, O::route), oscP (1, O::s1), oscP (1, O::s2), oscP (1, O::direct), oscP (1, O::mute), oscP (1, O::solo) },
            { oscP (2, O::lvl), oscP (2, O::pan), oscP (2, O::route), oscP (2, O::s1), oscP (2, O::s2), oscP (2, O::direct), oscP (2, O::mute), oscP (2, O::solo) },
            { subP (S::lvl), subP (S::pan), subP (S::route), subP (S::s1), subP (S::s2), subP (S::direct), subP (S::mute), subP (S::solo) },
            { noiP (N::lvl), noiP (N::pan), noiP (N::route), noiP (N::s1), noiP (N::s2), noiP (N::direct), noiP (N::mute), noiP (N::solo) } };
        bool anySolo = false;
        for (auto& s : strips) anySolo = anySolo || bv (s.solo);

        const float velGain = 0.2f + 0.8f * v.velocity;
        float amp = v.env[0].value * velGain * std::pow (10.0f, v.rnd[3] * val[(size_t) gloP (G::vcLevel)] * 9.0f / 20.0f);
        if (v.fading) { v.fade -= dt / 0.005f; amp *= juce::jmax (0.0f, v.fade); }

        const auto level = [&] (Stereo& s, float (&last)[2], float g, float pan, int meter)
        {
            const float l = g * std::sqrt (2.0f * (1.0f - pan)), r = g * std::sqrt (2.0f * pan);
            if (v.gainFresh) { last[0] = l; last[1] = r; }
            const float dl = (l - last[0]) / (float) no, dr = (r - last[1]) / (float) no;
            float gl = last[0], gr = last[1], peak = 0;
            for (int i = 0; i < no; ++i) { gl += dl; gr += dr; s.l[i] *= gl; s.r[i] *= gr; peak = juce::jmax (peak, std::abs (s.l[i]), std::abs (s.r[i])); }
            last[0] = l; last[1] = r;
            meterAcc[(size_t) meter] += peak * peak * amp * amp;
        };

        const float panRnd = v.rnd[1] * val[(size_t) gloP (G::vcPan)] * 0.5f;
        for (int k = 0; k < 5; ++k)
        {
            if ((done & (1 << k)) == 0) { v.lastSrc[k] = 0; continue; }
            v.lastSrc[k] = mono[k][no - 1];
            const auto& s = strips[k];
            auto& b = sbuf[(size_t) k];
            const bool on = ! bv (s.mute) && (! anySolo || bv (s.solo));
            level (b, v.gain[k], on ? conv::gain (P (s.lvl)) : 0.0f, clamp01 (P (s.pan) + panRnd), k);
            const float dir = P (s.direct), wet = 1.0f - dir;
            if (dir > 0.0005f) mixTo (target (vbus, vbusUsed, 3), b, dir);
            if (const float g = P (s.s1); g > 0.0005f) mixTo (target (vbus, vbusUsed, 1), b, g * g);
            if (const float g = P (s.s2); g > 0.0005f) mixTo (target (vbus, vbusUsed, 2), b, g * g);
            if (wet < 0.0005f) continue;
            const int route = iv (s.route);
            if (route == 2)
            {
                const float bal = k == 3 ? P (subP (S::bal)) : 0.5f;
                mixTo (target (fin, finUsed, 0), b, wet * juce::jmin (1.0f, 2.0f * (1.0f - bal))); mixTo (target (fin, finUsed, 1), b, wet * juce::jmin (1.0f, 2.0f * bal));
            }
            else if (route < 2) mixTo (target (fin, finUsed, route), b, wet);
            else mixTo (target (vbus, vbusUsed, route - 3), b, wet);
        }

        //--- Filter ---
        const int routing = iv (gloP (G::filRoute));
        const bool f1Solo = bv (filP (0, F::solo)), f2Solo = bv (filP (1, F::solo));
        for (int f = 0; f < numFil; ++f)
        {
            if ((finUsed & (1 << f)) == 0) { v.lastSrc[5 + f] = 0; continue; }
            auto& b = fin[(size_t) f];
            const bool on = bv (filP (f, F::on)) && ! (f == 1 && routing == 2);
            if (on)
            {
                VoiceFilter::Settings s;
                s.type = iv (filP (f, F::type));
                const float c = P (filP (f, F::cut)) + v.env[1].value * P (filP (f, F::env)) * 0.8f + v.rnd[2] * val[(size_t) gloP (G::vcCut)] * 0.15f
                              + val[(size_t) filP (f, F::key)] * 0.01f * (v.pitch - 60.0f) / 119.6f;
                s.hz = conv::hz (juce::jlimit (0.0f, 1.05f, c));
                s.res = P (filP (f, F::res)); s.drive = P (filP (f, F::drive)); s.fat = P (filP (f, F::fat)); s.var = P (filP (f, F::var)); s.mix = P (filP (f, F::mix));
                if (leader == &v) ui.cut[(size_t) f].store (clamp01 (c), std::memory_order_relaxed);
                v.filter[f].process (s, b.l, b.r, no);
                const bool heard = ! bv (filP (f, F::mute)) && (! (f1Solo || f2Solo) || bv (filP (f, F::solo)));
                level (b, v.filGain[f], heard ? conv::gain (P (filP (f, F::lvl))) : 0.0f, P (filP (f, F::pan)), 5 + f);
            }
            for (int i = 0; i < no; ++i) mono[5 + f][i] = 0.5f * (b.l[i] + b.r[i]);
            v.lastSrc[5 + f] = mono[5 + f][no - 1];
            if (on)
            {
                if (const float g = P (filP (f, F::s1)); g > 0.0005f) mixTo (target (vbus, vbusUsed, 1), b, g * g);
                if (const float g = P (filP (f, F::s2)); g > 0.0005f) mixTo (target (vbus, vbusUsed, 2), b, g * g);
            }
            if (f == 0 && routing == 0 && bv (filP (1, F::on))) mixTo (target (fin, finUsed, 1), b, 1.0f);
            else mixTo (target (vbus, vbusUsed, on ? iv (filP (f, F::route)) : 0), b, 1.0f);
        }

        // Signale für FM im nächsten Abschnitt merken
        for (int k = 0; k < numSources; ++k)
        {
            const bool have = k < 5 ? (done & (1 << k)) != 0 : (finUsed & (1 << (k - 5))) != 0;
            for (int i = 0; i < no; ++i) v.ring[k][(v.ringPos + i) & (ringSize - 1)] = have ? mono[k][i] : 0.0f;
        }
        v.ringPos = (v.ringPos + no) & (ringSize - 1);

        //--- Lautstärke, in die Busse ---
        const float da = (amp - v.amp) / (float) no;
        bool finite = true;
        for (int k = 0; k < 4; ++k)
        {
            if ((vbusUsed & (1 << k)) == 0) continue;
            auto& s = vbus[(size_t) k]; auto& d = bus[(size_t) k];
            finite = finite && std::isfinite (s.l[no - 1] + s.r[no - 1]);
            if (! finite) break;
            float a = v.amp;
            for (int i = 0; i < no; ++i) { a += da; d.l[i] += a * s.l[i]; d.r[i] += a * s.r[i]; }
        }
        v.amp = amp; v.gainFresh = false; v.pitch = basePitch;
        if (v.env[0].stage < 0 || (v.fading && v.fade <= 0.0f) || ! finite) { v.active = false; v.fading = false; }
    }

    //==============================================================================
    void Engine::runChain (int c, float* L, float* R, int n)
    {
        for (int s = 0; s < fxPerChain; ++s)
        {
            const int type = iv (fxP (c, s, X::type));
            auto* fx = rack->fx[c][s].get();
            if (type == 0 || fx == nullptr || fx->type != type || ! bv (fxP (c, s, X::on))) continue;
            const float p[4] { gP (fxP (c, s, X::p1)), gP (fxP (c, s, X::p2)), gP (fxP (c, s, X::p3)), gP (fxP (c, s, X::p4)) };
            const int var = juce::jmin (iv (fxP (c, s, X::var)), fxDef (type).variants.size() - 1);
            fx->process (L, R, n, var, p, tp.bpm);
        }
    }

    void Engine::render (float* L, float* R, int n)
    {
        updateValues (n);
        const float dt = (float) n / (float) fs;

        // Freilaufende LFOs und Quellen für Ziele, die es nur einmal gibt (Effekte, Master)
        for (int i = 0; i < numLfo; ++i)
        {
            if (! cp->lfoUsed[(size_t) i]) continue;
            if (iv (lfoP (i, L::trig)) == 0 || leader == nullptr) gsrc[(size_t) (Src::lfo + i)] = lfoStep (glfo[(size_t) i], i, gmod.data(), dt, true);
            grise[(size_t) i] = 1.0f;
        }

        const int no = n * os;
        for (auto& b : bus) { std::fill (b.l, b.l + no, 0.0f); std::fill (b.r, b.r + no, 0.0f); }
        meterAcc.fill (0);
        int active = 0;
        Voice* newest = nullptr;
        for (auto& v : voices)
            if (v->active)
            {
                renderVoice (*v, n);
                if (v->active) { ++active; if (! v->fading && (newest == nullptr || v->order > newest->order)) newest = v.get(); }
            }
        leader = newest;
        ui.voices.store (active, std::memory_order_relaxed);
        if (leader == nullptr) for (auto& e : ui.envPos) e.store (-1.0f, std::memory_order_relaxed);

        if (leader != nullptr) evalMods (leader->src.data(), leader->rise.data(), gmod.data());
        else
        {
            for (int i = 0; i < numEnv; ++i) gsrc[(size_t) i] = 0;
            for (int i = 0; i < numMacro; ++i) gsrc[(size_t) (Src::macro + i)] = gP (macP (i));
            for (int i = Src::oscA; i < Src::velocity; ++i) gsrc[(size_t) i] = 0.5f;
            gsrc[Src::modWheel] = wheel; gsrc[Src::pitchBend] = 0.5f + 0.5f * bend[0]; gsrc[Src::aftertouch] = gsrc[Src::mpePress] = pressure[0]; gsrc[Src::voiceSeq] = 0.5f;
            evalMods (gsrc.data(), grise.data(), gmod.data());
        }

        for (int b = 0; b < 4; ++b)
        {
            float* ch[2] { bus[(size_t) b].l, bus[(size_t) b].r };
            for (int c = 0; c < 2; ++c) { int len = no; for (int s = 0; len > n; ++s) { len /= 2; hb[b][c][s].down (ch[c], ch[c], len); } }
        }

        // Stilles Rack nicht weiter rechnen (6 s: länger als das längste Delay)
        const int hold = (int) (6.0 * fs);
        if (active > 0) silent = 0;
        if (silent > hold)
        {
            std::fill (L, L + n, 0.0f); std::fill (R, R + n, 0.0f);
            for (auto& m : ui.meter) m.store (m.load (std::memory_order_relaxed) * 0.9f, std::memory_order_relaxed);
            return;
        }

        const auto fader = [&] (int b, float* l, float* r, int meter)
        {
            const bool solo = b < 2 && (bv (busP (0, B::solo)) || bv (busP (1, B::solo)));
            const float g = bv (busP (b, B::mute)) || (solo && ! bv (busP (b, B::solo))) ? 0.0f : conv::gain (gP (busP (b, B::lvl))), pan = gP (busP (b, B::pan));
            const float gl = g * std::sqrt (2.0f * (1.0f - pan)), gr = g * std::sqrt (2.0f * pan);
            float peak = 0;
            for (int i = 0; i < n; ++i) { l[i] *= gl; r[i] *= gr; peak = juce::jmax (peak, std::abs (l[i]), std::abs (r[i])); }
            meterAcc[(size_t) meter] = peak * peak;
        };
        auto& m = bus[0]; auto& d = bus[3];
        for (int b = 0; b < 2; ++b)
        {
            auto& s = bus[(size_t) (b + 1)];
            runChain (b + 1, s.l, s.r, n);
            fader (b, s.l, s.r, 7 + b);
            auto& to = iv (busP (b, B::route)) == 1 ? d : m;
            for (int i = 0; i < n; ++i) { to.l[i] += s.l[i]; to.r[i] += s.r[i]; }
        }
        runChain (0, m.l, m.r, n);
        fader (2, m.l, m.r, 9);

        const float master = conv::gain (gP (gloP (G::master))) * 0.4f;     // eine Stimme bei 0 dB liegt bei etwa -8 dBFS
        const float dcK = 1.0f - 30.0f / (float) fs;                       // Gleichanteil aus Verzerrern entfernen (etwa 5 Hz)
        float peak = 0;
        for (int i = 0; i < n; ++i)
        {
            const float l = (m.l[i] + d.l[i]) * master, r = (m.r[i] + d.r[i]) * master;
            L[i] = dcY[0] = l - dcX[0] + dcK * dcY[0]; R[i] = dcY[1] = r - dcX[1] + dcK * dcY[1]; dcX[0] = l; dcX[1] = r;
            peak = juce::jmax (peak, std::abs (L[i]), std::abs (R[i]));
        }
        if (! std::isfinite (peak)) { std::fill (L, L + n, 0.0f); std::fill (R, R + n, 0.0f); dcX[0] = dcX[1] = dcY[0] = dcY[1] = 0; }
        silent = peak < 1.0e-6f ? silent + n : 0;
        for (size_t i = 0; i < 10; ++i)
        {
            const float now = std::sqrt (meterAcc[i]), old = ui.meter[i].load (std::memory_order_relaxed);
            ui.meter[i].store (juce::jmax (now, old * std::exp (-dt * 8.0f)), std::memory_order_relaxed);
        }
    }

    void Engine::process (float* L, float* R, int n, const juce::MidiBuffer& midi, const Transport& t, const Rack& r)
    {
        rack = &r; cp = r.patch.get(); tp = t;
        if (cp == nullptr) { std::fill (L, L + n, 0.0f); std::fill (R, R + n, 0.0f); return; }
        if (snapNext) updateValues (maxBlock);
        // Ziele, die nicht mehr moduliert werden, auf null setzen
        for (int i = 0; i < numParams; ++i) gmod[(size_t) i] = std::binary_search (cp->dests.begin(), cp->dests.end(), i) ? gmod[(size_t) i] : 0.0f;
        for (auto& v : voices) if (v->active) for (int i = 0; i < numParams; ++i) if (v->mod[(size_t) i] != 0.0f && ! std::binary_search (cp->dests.begin(), cp->dests.end(), i)) v->mod[(size_t) i] = 0.0f;

        int pos = 0;
        auto it = midi.begin();
        while (pos < n)
        {
            while (it != midi.end() && (*it).samplePosition <= pos) { handle ((*it).getMessage()); ++it; }
            int len = juce::jmin (maxBlock, n - pos);
            if (it != midi.end()) len = juce::jlimit (1, len, (*it).samplePosition - pos);
            ppqNow = tp.ppq + (double) pos / fs * tp.bpm / 60.0;
            render (L + pos, R + pos, len);
            pos += len;
        }
        while (it != midi.end()) { handle ((*it).getMessage()); ++it; }
    }
}
