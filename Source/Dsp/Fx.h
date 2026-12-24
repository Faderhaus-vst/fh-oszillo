#pragma once

// Effekte des Racks (Main, Bus 1, Bus 2). Ein Fx-Objekt gehört zu einem Platz im Rack; es wird auf dem Message-Thread
// angelegt (Speicher für Hall und Delay) und dann an die Klangerzeugung übergeben.

#include "Filter.h"

namespace oz
{
    class Fx
    {
    public:
        virtual ~Fx() = default;
        /** p: vier Regler 0..1, var: Variante; n <= 64. */
        virtual void process (float* L, float* R, int n, int var, const float* p, double bpm) = 0;
        /** Geglättete Werte beim nächsten Block direkt übernehmen. */
        virtual void settle() {}

        static std::unique_ptr<Fx> create (int type, double sampleRate);
        int type = 0;
        double fs = 48000;
    };
}
