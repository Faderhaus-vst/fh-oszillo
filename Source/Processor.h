#pragma once

// FH Oszillo - Processor: Host-Parameter, Klangzustand (Extras), Presets, Rückgängig und die Übergabe an die Engine.
//
// Threads: Der Message-Thread baut "Rack" (Mod-Matrix, LFO-Tabellen, Wavetables, Effekt-Objekte) und legt es unter einem
// SpinLock ab; der Audio-Thread übernimmt es am Blockanfang. Alte Stände gibt nur der Message-Thread frei.

#include "Dsp/Engine.h"
#include "PbI18n.h"

namespace oz
{
    struct PresetInfo
    {
        juce::String code, name, category, description, author { "Faderhaus" };
        juce::StringArray tags;
        int rating = 0;
        bool user = false;
        juce::String pack, packName;               // id und Name des Preset-Packs, leer = Werk oder eigenes
        juce::File file;
        std::function<Patch()> make;               // Werks- und Pack-Presets
    };
    /** Kopfdaten eines Preset-Packs (pack.json), siehe Packs.h und docs/preset-packs.md. */
    struct PackInfo { juce::String id, name, author, description, version, needs, code; juce::File file; };
    /** Kategorie, Tags und Beschreibung aus einem gespeicherten Preset. */
    void readMeta (const juce::XmlElement&, PresetInfo&);
    std::vector<PresetInfo> factoryPresets();
    const juce::StringArray& presetCategories();
    const juce::StringArray& presetTags();
    juce::StringArray& presetErrors();

    class Processor : public juce::AudioProcessor, private juce::Timer
    {
    public:
        Processor();
        ~Processor() override;

        void prepareToPlay (double sampleRate, int samplesPerBlock) override;
        void releaseResources() override {}
        bool isBusesLayoutSupported (const BusesLayout&) const override;
        void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
        using AudioProcessor::processBlock;
        juce::AudioProcessorEditor* createEditor() override;
        bool hasEditor() const override                                { return true; }
        const juce::String getName() const override                    { return JucePlugin_Name; }
        bool acceptsMidi() const override                              { return true; }
        bool producesMidi() const override                             { return false; }
        double getTailLengthSeconds() const override                   { return 8.0; }
        int getNumPrograms() override                                  { return 1; }
        int getCurrentProgram() override                               { return 0; }
        void setCurrentProgram (int) override                          {}
        const juce::String getProgramName (int) override               { return {}; }
        void changeProgramName (int, const juce::String&) override     {}
        void getStateInformation (juce::MemoryBlock&) override;
        void setStateInformation (const void*, int) override;

        //==============================================================================
        Param& param (int i) const                  { return *params[(size_t) i]; }
        float value (int i) const                   { return params[(size_t) i]->get(); }
        /** Eine Änderung aus der Oberfläche: vorher checkpoint() für Rückgängig. */
        void set (int i, float real);

        const Extras& extras() const                { return ex; }
        /** Ändert Matrix, LFO-Formen, Makronamen ... und übergibt sie an die Engine. */
        void edit (const std::function<void (Extras&)>&);
        /** Zählt bei jeder Änderung an extras() hoch. */
        int version() const                         { return extrasVersion.load(); }
        /** Modulation anlegen; false = Matrix voll oder kein Ziel. */
        bool addMod (int src, int dst, float amount = 0.3f);

        // Effekt-Rack
        int chainLength (int chain) const;
        void addFx (int chain, int type);
        void moveFx (int chain, int slot, int delta);
        void removeFx (int chain, int slot);
        void fxPreset (int chain, int slot, int preset);       // 0 = Init, 1..4

        // Rückgängig
        void checkpoint();                          // vor einer Änderung (eine Mausgeste = ein Schritt)
        bool undo();
        bool redo();
        bool canUndo() const                        { return ! history.empty(); }
        bool canRedo() const                        { return ! future.empty(); }

        // Presets
        const std::vector<PresetInfo>& presets() const { return bank; }
        int currentPreset() const;                  // -1 = nicht in der Liste
        juce::String presetCode() const             { return curCode; }
        juce::String presetName() const             { return curName; }
        bool presetModified() const                 { return ! (patch() == loaded); }
        void loadPreset (int index, bool withUndo = true);
        void stepPreset (int delta);
        /** Speichert den Klang; ein eigenes Preset gleichen Namens wird ersetzt (das alte landet im Papierkorb). */
        bool savePreset (const juce::String& name, const juce::String& category, const juce::StringArray& tags, const juce::String& description = {});
        int findUserPreset (const juce::String& name) const;       // -1 = gibt es noch nicht
        bool deletePreset (int index);              // eigenes Preset in den Papierkorb
        int makeHybrid (int a, int b, float amount);    // neues eigenes Preset, liefert den Index
        bool isFavourite (const juce::String& code) const;
        void setFavourite (const juce::String& code, bool);
        int rating (const PresetInfo&) const;
        void setRating (const juce::String& code, int);
        static juce::File userFolder();

        // Preset-Packs
        static juce::File packFolder()              { return userFolder().getChildFile ("Packs"); }
        const std::vector<PackInfo>& packs() const  { return packList; }
        /** Liest Presets und Packs neu, wenn sich in den Ordnern etwas geändert hat. */
        bool rescan();
        struct Installed { bool ok = false; juce::String pack, name; };
        /** Pack (.fhpack, .zip) oder einzelnes Preset (.pbpreset) in den Presets-Ordner übernehmen. */
        Installed install (const juce::File&);
        bool removePack (const juce::String& id);   // in den Papierkorb

        Patch patch() const;
        void setPatch (const Patch&, bool soundOnly);

        juce::MidiKeyboardState keyboard;
        std::atomic<float> wheelBend { 0.5f }, wheelMod { 0.0f };      // Räder der Oberfläche
        std::atomic<bool> wheelsMoved { false };
        std::atomic<int> midiActivity { 0 };
        UiState& ui()                               { return engine.ui; }
        std::shared_ptr<const Compiled> compiled() const;
        /** Welle eines Oszillators an der Stelle pos (0..1) mit Phasen-Warps, für die Anzeige (n Punkte). */
        void drawWave (int osc, float pos, float* out, int n, bool warped) const;

        // Oberfläche: gilt für alle Instanzen (browser.xml) bzw. je Projekt (Seite, Fensterbreite, Oktave)
        bool tooltips = true, mouseWheel = true;
        int undoLimit = 100;
        void saveSettings() const                   { writeMeta(); }
        int uiPage = 0, uiWidth = 1280, octave = 3;

        /** Für Tests: alles sofort übernehmen, was sonst der Timer macht. */
        void flush()                                { timerCallback(); }

    private:
        void timerCallback() override;
        void rebuild (bool force);
        void readBank();
        void writeMeta() const;
        int wantedOversampling() const;
        void setCurrent (const juce::String& code, const juce::String& name);

        std::array<Param*, numParams> params {};
        Extras ex;
        std::atomic<int> extrasVersion { 1 };
        mutable juce::CriticalSection stateLock;

        Engine engine;
        juce::SpinLock rackLock;
        Rack pending, current;                      // pending: Message-Thread, current: Audio-Thread
        std::atomic<int> pendingVersion { 0 }, currentVersion { 0 };
        std::vector<Rack> retired;
        int builtVersion = -1;
        std::atomic<double> sampleRate { 0.0 };
        std::atomic<bool> snapRequest { true };

        std::vector<Patch> history, future;
        std::vector<PresetInfo> bank;
        std::vector<PackInfo> packList;
        std::shared_ptr<void> packCache;
        juce::String bankSignature;
        juce::StringArray favourites;
        std::map<juce::String, int> ratings;
        juce::String curCode, curName;
        Patch loaded;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Processor)
    };
}
