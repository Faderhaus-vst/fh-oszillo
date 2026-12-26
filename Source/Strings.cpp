// Wörterbuch von FH Oszillo. Der englische Text ist zugleich der Schlüssel (oz::T). Fachbegriffe (Cutoff, Warp, Drive,
// Attack ...) bleiben in beiden Sprachen gleich und stehen deshalb nicht hier. Tools/check-strings.py prüft T ("...").

#include "PbI18n.h"

const pb::i18n::Table& pb::i18n::pluginStrings()
{
    static const Table table {
        // Allgemein
        { "On", "On", "An" }, { "Off", "Off", "Aus" }, { "Close", "Close", "Schließen" }, { "Delete", "Delete", "Löschen" }, { "Remove", "Remove", "Entfernen" }, { "Name", "Name", "Name" },
        { "User", "User", "Eigene" }, { "you", "you", "dir" }, { "By", "By", "Von" }, { "Custom", "Custom", "Eigen" }, { "Global", "Global", "Global" },
        { "Undo", "Undo", "Rückgängig" }, { "Redo", "Redo", "Wiederholen" },
        { "Coming soon", "Coming soon", "Bald verfügbar" }, { "Soon", "Soon", "Bald" }, { "soon", "soon", "bald" },
        { "Greyed-out controls are coming soon.", "Greyed-out controls are coming soon.", "Graue Bedienelemente sind bald verfügbar." },

        // Regler und Felder
        { "Drag up or down, double-click resets", "Drag up or down, double-click resets", "Hoch oder runter ziehen, Doppelklick setzt zurück" },
        { "Double-click resets, right-click for more", "Double-click resets, right-click for more", "Doppelklick setzt zurück, Rechtsklick für mehr" },
        { "Reset to default", "Reset to default", "Auf Standard zurücksetzen" },
        { "Remove modulation", "Remove modulation", "Modulation entfernen" },
        { "Drag onto any knob to modulate it", "Drag onto any knob to modulate it", "Auf einen Regler ziehen, um ihn zu modulieren" },
        { "Master", "Master", "Master" }, { "MASTER", "MASTER", "MASTER" }, { "TRANSPOSE", "TRANSPOSE", "TRANSPONIEREN" }, { "OCTAVE", "OCTAVE", "OKTAVE" }, { "LATENCY", "LATENCY", "LATENZ" },
        { "CURVE", "CURVE", "KURVE" }, { "GRID", "GRID", "RASTER" }, { "SNAP", "SNAP", "FANGEN" }, { "AMOUNT", "AMOUNT", "MENGE" }, { "CPU LIMIT", "CPU LIMIT", "CPU-GRENZE" }, { "UNDO", "UNDO", "RÜCKGÄNGIG" },
        { "VEL CURVE", "VEL CURVE", "VEL-KURVE" }, { "RANGE OCT", "RANGE OCT", "UMFANG OKT" }, { "REPEATS", "REPEATS", "WIEDERH." }, { "CHANCE", "CHANCE", "CHANCE" },
        { "Level", "Level", "Pegel" }, { "Width", "Width", "Breite" }, { "Noise", "Noise", "Rauschen" }, { "Smooth", "Smooth", "Glatt" }, { "Depth", "Depth", "Tiefe" }, { "Time", "Time", "Zeit" },
        { "Size", "Size", "Größe" }, { "Type", "Type", "Typ" }, { "Shape", "Shape", "Form" }, { "Phase", "Phase", "Phase" },

        // OSC
        { "Wavetable", "Wavetable", "Wavetable" }, { "Choose wavetable", "Choose wavetable", "Wavetable wählen" },
        { "Show Filter 1, Filter 2, Sub or Noise", "Show Filter 1, Filter 2, Sub or Noise", "Filter 1, Filter 2, Sub oder Rauschen zeigen" },
        { "Filter routing", "Filter routing", "Filter-Verschaltung" }, { "Serial", "Serial", "Seriell" }, { "Parallel", "Parallel", "Parallel" }, { "Filter 1 only", "Filter 1 only", "Nur Filter 1" },
        { "Switches a source on or off for this filter", "Switches a source on or off for this filter", "Schaltet eine Quelle für diesen Filter an oder aus" },
        { "Macros", "Macros", "Makros" }, { "Distortion", "Distortion", "Verzerrung" }, { "Phase distortion", "Phase distortion", "Phasenverzerrung" }, { "Ring mod", "Ring mod", "Ringmodulation" },
        { "Classic", "Classic", "Klassisch" }, { "Comb and phase", "Comb and phase", "Kamm und Phase" }, { "Special", "Special", "Spezial" }, { "Texture", "Texture", "Textur" }, { "Tonal", "Tonal", "Tonal" },
        { "Digital", "Digital", "Digital" }, { "Vocal", "Vocal", "Stimme" }, { "Spectral", "Spectral", "Spektral" }, { "Acoustic", "Acoustic", "Akustisch" },
        { "DRAG POINTS", "DRAG POINTS", "PUNKTE ZIEHEN" }, { "DIAMOND BENDS THE CURVE", "DIAMOND BENDS THE CURVE", "RAUTE BIEGT DIE KURVE" }, { "TEMPO SYNC", "TEMPO SYNC", "TEMPO-SYNC" },
        { "DOUBLE-CLICK ADDS OR REMOVES A POINT", "DOUBLE-CLICK ADDS OR REMOVES A POINT", "DOPPELKLICK: PUNKT DAZU ODER WEG" }, { "LIVE OUTPUT", "LIVE OUTPUT", "LIVE-AUSGABE" },
        { "Basic", "Basic", "Grundformen" }, { "Rhythmic", "Rhythmic", "Rhythmisch" }, { "Random", "Random", "Zufall" }, { "From oscillator", "From oscillator", "Vom Oszillator" }, { "Library", "Library", "Bibliothek" },
        { "Sine", "Sine", "Sinus" }, { "Triangle", "Triangle", "Dreieck" }, { "Saw up", "Saw up", "Säge aufwärts" }, { "Saw down", "Saw down", "Säge abwärts" }, { "Square", "Square", "Rechteck" }, { "Flat", "Flat", "Gerade" }, { "Saw", "Saw", "Säge" },
        { "Smooth random", "Smooth random", "Zufall, gleitend" }, { "Stepped random", "Stepped random", "Zufall, gestuft" },
        { "Tempo", "Tempo", "Tempo" }, { "Free", "Free", "Frei" }, { "Straight", "Straight", "Gerade Noten" }, { "Triplet", "Triplet", "Triolen" }, { "Dotted", "Dotted", "Punktiert" },
        { "Forward", "Forward", "Vorwärts" }, { "Reverse", "Reverse", "Rückwärts" }, { "Envelope", "Envelope", "Hüllkurve" },

        // MIX und FX
        { "No effects", "No effects", "Keine Effekte" }, { "{0} effects", "{0} effects", "{0} Effekte" },
        { "Straight to the output, past filters and effects", "Straight to the output, past filters and effects", "Direkt zum Ausgang, an Filtern und Effekten vorbei" },
        { "Effect chain", "Effect chain", "Effektkette" }, { "Add effect", "Add effect", "Effekt hinzufügen" }, { "Bypass", "Bypass", "Bypass" }, { "bypassed", "bypassed", "umgangen" }, { "BYPASSED", "BYPASSED", "UMGANGEN" }, { "ACTIVE", "ACTIVE", "AKTIV" },
        { "ADD AN EFFECT ON THE RIGHT", "ADD AN EFFECT ON THE RIGHT", "RECHTS EINEN EFFEKT HINZUFÜGEN" },
        { "Change the order with the arrows, the LED bypasses", "Change the order with the arrows, the LED bypasses", "Pfeile ändern die Reihenfolge, die LED umgeht" },
        { "Move up", "Move up", "Nach oben" }, { "Move down", "Move down", "Nach unten" }, { "Space", "Space", "Raum" }, { "Motion", "Motion", "Bewegung" }, { "Dynamics", "Dynamics", "Dynamik" }, { "Tone", "Tone", "Klang" }, { "Tools", "Tools", "Werkzeuge" }, { "Drive", "Drive", "Drive" },

        // MOD
        { "Mod matrix", "Mod matrix", "Mod-Matrix" }, { "{0} of 64 slots", "{0} of 64 slots", "{0} von 64 Plätzen" }, { "Sources", "Sources", "Quellen" }, { "Source", "Source", "Quelle" }, { "Destination", "Destination", "Ziel" },
        { "Amount", "Amount", "Menge" }, { "Curve", "Curve", "Kurve" }, { "+ Add slot", "+ Add slot", "+ Platz" }, { "Envelopes", "Envelopes", "Hüllkurven" }, { "Oscillators and filters", "Oscillators and filters", "Oszillatoren und Filter" }, { "Performance", "Performance", "Spielhilfen" },
        { "Linear", "Linear", "Linear" }, { "Exponential", "Exponential", "Exponentiell" }, { "Logarithmic", "Logarithmic", "Logarithmisch" }, { "S-curve", "S-curve", "S-Kurve" }, { "Steps", "Steps", "Stufen" },
        { "Drag a socket (Env, LFO, Macro) onto any knob to add a slot. Ctrl-drag a knob to change its amount.", "Drag a socket (Env, LFO, Macro) onto any knob to add a slot. Ctrl-drag a knob to change its amount.",
          "Buchse (Env, LFO, Makro) auf einen Regler ziehen legt einen Platz an. Strg und Ziehen am Regler ändert die Menge." },
        { "Click a source to add a slot. A lit LED means it is in use.", "Click a source to add a slot. A lit LED means it is in use.", "Klick legt einen Platz an. LED an: in Benutzung." },

        // GLOBAL
        { "Voicing", "Voicing", "Stimmen" }, { "Quality", "Quality", "Qualität" }, { "Tuning and MPE", "Tuning and MPE", "Stimmung und MPE" }, { "Voice control", "Voice control", "Stimmen-Streuung" },
        { "per-voice random and voice sequence", "per-voice random and voice sequence", "Zufall und Folge je Stimme" }, { "Keyboard and scale", "Keyboard and scale", "Tastatur und Tonleiter" },
        { "Plugin language is set in the Faderhaus app.", "Plugin language is set in the Faderhaus app.", "Die Sprache stellst du in der Faderhaus-App ein." },
        { "Mode", "Mode", "Modus" }, { "Glide curve", "Glide curve", "Glide-Kurve" }, { "Constant time", "Constant time", "Feste Zeit" }, { "Always glide", "Always glide", "Immer gleiten" }, { "Voice steal soft", "Voice steal soft", "Weich ablösen" },
        { "Offline render", "Offline render", "Beim Rendern" }, { "Same as live", "Same as live", "Wie live" }, { "Wavetable interp", "Wavetable interp", "Interpolation" }, { "Wavetable view", "Wavetable view", "Ansicht" }, { "Eco mode", "Eco mode", "Sparmodus" },
        { "Tooltips", "Tooltips", "Hilfetexte" }, { "Mouse wheel", "Mouse wheel", "Mausrad" }, { "Tuning", "Tuning", "Stimmung" }, { "Built in", "Built in", "Eingebaut" }, { "External", "External", "Extern" }, { "Just intonation", "Just intonation", "Reine Stimmung" }, { "Load .tun or .scl", "Load .tun or .scl", ".tun oder .scl laden" },
        { "Voice SEQ target", "Voice SEQ target", "Ziel der Folge" }, { "Key and scale", "Key and scale", "Tonleiter" }, { "Scale applies to", "Scale applies to", "Gilt für" }, { "Velocity curve", "Velocity curve", "Anschlagkurve" },
        { "Major and minor", "Major and minor", "Dur und Moll" }, { "Modes", "Modes", "Kirchentonarten" }, { "Other", "Other", "Andere" }, { "Soft", "Soft", "Weich" }, { "Hard", "Hard", "Hart" },

        // Presets
        { "Preset browser", "Preset browser", "Preset-Browser" }, { "Browse presets", "Browse presets", "Presets durchsehen" }, { "Previous preset", "Previous preset", "Voriges Preset" }, { "Next preset", "Next preset", "Nächstes Preset" },
        { "Selected", "Selected", "Ausgewählt" }, { "Folders", "Folders", "Ordner" }, { "All presets", "All presets", "Alle Presets" }, { "Favorites", "Favorites", "Favoriten" }, { "{0} found", "{0} found", "{0} gefunden" }, { "Fav", "Fav", "Fav" }, { "Tags", "Tags", "Tags" }, { "Category", "Category", "Kategorie" }, { "Rating", "Rating", "Wertung" },
        { "Search name, category or tag", "Search name, category or tag", "Name, Kategorie, Tag" }, { "Load preset", "Load preset", "Preset laden" }, { "Auto-load", "Auto-load", "Sofort laden" },
        { "Moves your own preset to the recycle bin", "Moves your own preset to the recycle bin", "Verschiebt dein Preset in den Papierkorb" }, { "Your own preset.", "Your own preset.", "Dein eigenes Preset." },
        { "Hybridize", "Hybridize", "Mischen" }, { "mix two presets into a new one", "mix two presets into a new one", "zwei Presets zu einem neuen" }, { "Mix with", "Mix with", "Mischen mit" }, { "Create hybrid", "Create hybrid", "Mischung anlegen" },
        { "Save the current sound", "Save the current sound", "Aktuellen Klang speichern" }, { "Save preset", "Save preset", "Speichern" }, { "The lit tags on the left are saved with it", "The lit tags on the left are saved with it", "Die leuchtenden Tags links werden mitgespeichert" },
        { "{0} presets, {1} favorites, {2} of your own", "{0} presets, {1} favorites, {2} of your own", "{0} Presets, {1} Favoriten, {2} eigene" },
        { "Pads", "Pads", "Pads" }, { "Leads", "Leads", "Leads" }, { "Sequences", "Sequences", "Sequenzen" }, { "Bright", "Bright", "Hell" }, { "Dark", "Dark", "Dunkel" }, { "Warm", "Warm", "Warm" }, { "Wide", "Wide", "Breit" }, { "Gritty", "Gritty", "Rau" }, { "Evolving", "Evolving", "Bewegt" },

        { "Preset packs", "Preset packs", "Preset-Packs" },
        { "Pack", "Pack", "Pack" },
        { "All", "All", "Alle" },
        { "Add pack", "Add pack", "Pack hinzufügen" },
        { "Add preset pack", "Add preset pack", "Preset-Pack hinzufügen" },
        { "Or drop the .fhpack file onto the window", "Or drop the .fhpack file onto the window", "Oder die .fhpack-Datei auf das Fenster ziehen" },
        { "Moves the chosen pack to the recycle bin", "Moves the chosen pack to the recycle bin", "Verschiebt das gewählte Pack in den Papierkorb" },
        { "Not a preset pack: {0}", "Not a preset pack: {0}", "Kein Preset-Pack: {0}" },
        { "Added: {0}", "Added: {0}", "Hinzugefügt: {0}" },
        { "{0} presets added", "{0} presets added", "{0} Presets hinzugefügt" },
        { "Removed: {0}", "Removed: {0}", "Entfernt: {0}" },
        { "Could not remove: {0}", "Could not remove: {0}", "Nicht entfernt: {0}" },
        { "Could not save the preset", "Could not save the preset", "Preset nicht gespeichert" },
        { "This pack needs FH Oszillo {0} or newer.", "This pack needs FH Oszillo {0} or newer.", "Dieses Pack braucht FH Oszillo {0} oder neuer." },
        { "Description", "Description", "Beschreibung" },
        { "Replace", "Replace", "Ersetzen" },
        { "Open preset folder", "Open preset folder", "Preset-Ordner öffnen" },
        { "Your presets are files you can copy, share or put into a pack", "Your presets are files you can copy, share or put into a pack", "Deine Presets sind Dateien zum Kopieren, Teilen oder für ein Pack" },

        // Beschreibungen der Presets
        { "Slow glassy pad with a long release. Bright opens the filter, Space adds reverb.", "Slow glassy pad with a long release. Bright opens the filter, Space adds reverb.", "Langsames, gläsernes Pad mit langem Ausklang. Bright öffnet den Filter, Space gibt Hall." },
        { "Dark saw pad that swells over eight bars. Tide opens the filter.", "Dark saw pad that swells over eight bars. Tide opens the filter.", "Dunkles Säge-Pad, das über acht Takte schwillt. Tide öffnet den Filter." },
        { "Airy flute pad with breath. Air adds the upper layer.", "Airy flute pad with breath. Air adds the upper layer.", "Luftiges Flöten-Pad mit Atem. Air holt die obere Schicht dazu." },
        { "Three choir layers with slow vibrato. Vowel changes the mouth shape.", "Three choir layers with slow vibrato. Vowel changes the mouth shape.", "Drei Chorschichten mit langsamem Vibrato. Vowel ändert den Vokal." },
        { "Mono FM bass with a clean sub. The mod wheel adds growl.", "Mono FM bass with a clean sub. The mod wheel adds growl.", "Mono-FM-Bass mit sauberem Sub. Das Modrad macht ihn knurrig." },
        { "Plain sub bass. Harmonics makes it audible on small speakers.", "Plain sub bass. Harmonics makes it audible on small speakers.", "Schlichter Subbass. Harmonics macht ihn auf kleinen Boxen hörbar." },
        { "Beating detuned saws over a clean sub. Metal adds ring modulation.", "Beating detuned saws over a clean sub. Metal adds ring modulation.", "Schwebende, verstimmte Sägen über sauberem Sub. Metal gibt Ringmodulation." },
        { "Pulse bass with an acid filter. Squelch raises the resonance.", "Pulse bass with an acid filter. Squelch raises the resonance.", "Puls-Bass mit Acid-Filter. Squelch erhöht die Resonanz." },
        { "Soft felt keys that react to velocity. Hammer adds key noise.", "Soft felt keys that react to velocity. Hammer adds key noise.", "Weiche Filz-Tasten, die auf den Anschlag reagieren. Hammer gibt Tastengeräusch." },
        { "Electric tines with auto-pan. Play harder for more bark.", "Electric tines with auto-pan. Play harder for more bark.", "E-Piano mit Auto-Pan. Fester gespielt klingt es bissiger." },
        { "Mono sync lead with glide. The mod wheel sweeps the sync.", "Mono sync lead with glide. The mod wheel sweeps the sync.", "Mono-Sync-Lead mit Glide. Das Modrad fährt den Sync durch." },
        { "Feedback lead with folding. The mod wheel adds vibrato.", "Feedback lead with folding. The mod wheel adds vibrato.", "Feedback-Lead mit Faltung. Das Modrad gibt Vibrato." },
        { "Wide stacked saws for chords and hooks. Width spreads the unison.", "Wide stacked saws for chords and hooks. Width spreads the unison.", "Breit gestapelte Sägen für Akkorde und Hooks. Width spreizt das Unison." },
        { "Short glass drops, each a little different. Rain feeds delay and reverb.", "Short glass drops, each a little different. Rain feeds delay and reverb.", "Kurze Glastropfen, jeder etwas anders. Rain füttert Delay und Hall." },
        { "Round pluck, the voice sequence changes the filter from note to note.", "Round pluck, the voice sequence changes the filter from note to note.", "Runder Pluck, der Filter ändert sich von Note zu Note." },
        { "Hold a chord: the LFOs play the pattern in time with the song.", "Hold a chord: the LFOs play the pattern in time with the song.", "Akkord halten: Die LFOs spielen das Muster im Takt des Songs." },
        { "Galloping machine rhythm in time with the song. Clank adds the comb filter.", "Galloping machine rhythm in time with the song. Clank adds the comb filter.", "Galoppierender Maschinenrhythmus im Takt des Songs. Clank gibt den Kammfilter dazu." },
        { "Two pulsing layers against each other, straight and in triplets.", "Two pulsing layers against each other, straight and in triplets.", "Zwei pulsierende Schichten gegeneinander, gerade und in Triolen." },
        { "Broken transmission driven by chaos. Motion changes the speed.", "Broken transmission driven by chaos. Motion changes the speed.", "Gestörte Übertragung, vom Chaos gesteuert. Motion ändert das Tempo." },
        { "Hold a note: rises for about seven seconds. Rise makes it faster.", "Hold a note: rises for about seven seconds. Rise makes it faster.", "Note halten: steigt etwa sieben Sekunden an. Rise macht es schneller." },
        { "Whispering texture on worn tape. Voice moves the formants.", "Whispering texture on worn tape. Voice moves the formants.", "Flüsternde Textur auf altem Band. Voice bewegt die Formanten." },
        { "Empty patch: one saw, everything else off.", "Empty patch: one saw, everything else off.", "Leerer Klang: eine Säge, alles andere aus." }
    };
    return table;
}
