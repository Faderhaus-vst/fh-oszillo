#pragma once

// FH Oszillo - Preset-Packs: eine Datei "<id>.fhpack" (ZIP) mit pack.json und .pbpreset-Dateien.
//
// Packs liegen in <Dokumente>/Faderhaus/Presets/FH Oszillo/Packs und werden direkt aus der Datei gelesen, nichts wird
// ausgepackt. Ein Ordner mit pack.json gilt ebenso als Pack (praktisch beim Bauen eines Packs). Format: docs/preset-packs.md.
// Packs kommen aus dem Netz: Größe, Anzahl und Verschachtelung sind begrenzt, Unlesbares wird übersprungen.

#include "Processor.h"

namespace oz::packs
{
    struct Pack
    {
        PackInfo info;
        std::vector<PresetInfo> presets;            // ohne code, den vergibt der Processor
    };

    /** Liest eine Pack-Datei oder einen Pack-Ordner; nullptr = kein gültiges Pack. */
    std::shared_ptr<const Pack> read (const juce::File&);

    /** Text eines Presets prüfen und lesen; nullptr = kein Oszillo-Preset. */
    std::unique_ptr<juce::XmlElement> parsePreset (const juce::String& text);

    /** Alle Packs eines Ordners, nach Namen sortiert; bei gleicher id gewinnt die höhere Version. Unveränderte Dateien
        werden nicht noch einmal gelesen (gilt für alle Instanzen im Host). */
    std::vector<std::shared_ptr<const Pack>> scan (const juce::File& folder);

    /** Kennzeichen des Ordnerinhalts: ändert sich, sobald Packs oder Presets dazukommen, sich ändern oder verschwinden. */
    juce::String signature (const juce::File& userFolder);

    /** Hält den Zwischenspeicher von scan() am Leben (jeder Processor einen). */
    std::shared_ptr<void> hold();

    /** < 0, 0, > 0 wie bei einem Vergleich; "1.10" ist neuer als "1.9". */
    int compareVersions (const juce::String&, const juce::String&);
}
