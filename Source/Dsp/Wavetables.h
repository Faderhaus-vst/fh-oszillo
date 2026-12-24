#pragma once

// Wavetables von FH Oszillo: alle selbst gerechnet (Obertöne oder Formeln), nichts aus fremden Quellen.
// Je Tabelle 32 Einzelwellen mit 2048 Punkten und 11 bandbegrenzte Stufen (höchster Oberton 1024, 512, ... 1).

#include <juce_core/juce_core.h>
#include <memory>
#include <vector>

namespace oz
{
    class Wavetable
    {
    public:
        static constexpr int frames = 32, size = 2048, levels = 11, stride = size + 4;   // 1 Punkt davor, 3 danach (Interpolation)

        /** Zeiger auf Punkt 0; gültig für -1 .. size + 2. */
        const float* get (int level, int frame) const { return data.data() + (size_t) ((level * frames + frame) * stride + 1); }

        std::vector<float> data;
    };
    using WavetablePtr = std::shared_ptr<const Wavetable>;

    int numWavetables();
    /** Tabelle in der Reihenfolge von tableGroups(); wird beim ersten Mal gerechnet und dann von allen Instanzen geteilt.
        Nicht aus dem Audio-Thread aufrufen. */
    WavetablePtr getWavetable (int index);
    /** Grundformen des Sub-Oszillators (Einzelwelle n = Form n). */
    WavetablePtr getSubTable();

    /** Rausch-Schleifen (mono, noiseLength Punkte bei 48 kHz), Reihenfolge von noiseGroups(). */
    constexpr int noiseLength = 1 << 17;
    using NoisePtr = std::shared_ptr<const std::vector<float>>;
    NoisePtr getNoise (int index);
}
