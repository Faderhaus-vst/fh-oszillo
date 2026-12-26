#include "Processor.h"
#include "Packs.h"
#include "Ui/Editor.h"

using juce::String;

namespace oz
{
    Processor::Processor()
        : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true))
    {
        std::array<const std::atomic<float>*, numParams> raw {};
        for (int i = 0; i < numParams; ++i)
        {
            auto p = std::make_unique<Param> (i);
            params[(size_t) i] = p.get();
            raw[(size_t) i] = &p->value;
            addParameter (p.release());
        }
        engine.setParameters (raw);
        packCache = packs::hold();
        readBank();
        loadPreset (0, false);
        startTimerHz (30);
    }

    Processor::~Processor()     { stopTimer(); }

    bool Processor::isBusesLayoutSupported (const BusesLayout& l) const
    {
        return l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo() && l.getMainInputChannelSet().isDisabled();
    }

    int Processor::wantedOversampling() const
    {
        const int live = value (gloP (G::eco)) > 0.5f ? 1 : 1 << (int) value (gloP (G::os));
        if (! isNonRealtime()) return live;
        const int off = (int) value (gloP (G::osOffline));
        return off == 0 ? live : juce::jmax (live, off == 1 ? 4 : 8);
    }

    void Processor::prepareToPlay (double rate, int)
    {
        sampleRate = rate;
        engine.prepare (rate, wantedOversampling());
        rebuild (true);
        keyboard.reset();
        snapRequest = true;
    }

    void Processor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
    {
        const juce::ScopedNoDenormals noDenormals;
        const int n = buffer.getNumSamples();
        if (n == 0 || buffer.getNumChannels() < 2) { buffer.clear(); return; }

        if (pendingVersion.load() != currentVersion.load())
        {
            const juce::SpinLock::ScopedLockType sl (rackLock);
            current = pending;                      // die alten Objekte hält "retired" am Leben, hier wird nichts frei
            currentVersion = pendingVersion.load();
        }
        if (isNonRealtime() && wantedOversampling() != engine.oversampling()) engine.prepare (sampleRate, wantedOversampling());
        if (snapRequest.exchange (false)) engine.snap();

        keyboard.processNextMidiBuffer (midi, 0, n, true);
        if (wheelsMoved.exchange (false))
        {
            midi.addEvent (juce::MidiMessage::pitchWheel (1, juce::jlimit (0, 16383, juce::roundToInt (wheelBend.load() * 16383.0f))), 0);
            midi.addEvent (juce::MidiMessage::controllerEvent (1, 1, juce::roundToInt (wheelMod.load() * 127.0f)), 0);
        }
        for (const auto m : midi)
        {
            const auto msg = m.getMessage();
            if (msg.isNoteOn()) midiActivity.fetch_add (1);
            else if (msg.isPitchWheel()) wheelBend = (float) msg.getPitchWheelValue() / 16383.0f;
            else if (msg.isControllerOfType (1)) wheelMod = (float) msg.getControllerValue() / 127.0f;
        }

        Transport t;
        if (auto* head = getPlayHead())
            if (const auto pos = head->getPosition())
            {
                if (const auto bpm = pos->getBpm()) t.bpm = juce::jlimit (20.0, 999.0, *bpm);
                if (const auto ppq = pos->getPpqPosition()) { t.ppq = *ppq; t.playing = pos->getIsPlaying(); }
            }
        engine.process (buffer.getWritePointer (0), buffer.getWritePointer (1), n, midi, t, current);
        for (int c = 2; c < buffer.getNumChannels(); ++c) buffer.clear (c, 0, n);
        midi.clear();
    }

    //==============================================================================
    void Processor::set (int i, float real)         { params[(size_t) i]->setReal (real); }

    void Processor::edit (const std::function<void (Extras&)>& fn)
    {
        { const juce::ScopedLock sl (stateLock); fn (ex); ++extrasVersion; }
        rebuild (false);
    }

    std::shared_ptr<const Compiled> Processor::compiled() const   { const juce::ScopedLock sl (stateLock); return pending.patch; }

    void Processor::rebuild (bool force)
    {
        const juce::ScopedLock sl (stateLock);
        Rack next = pending;
        bool changed = force;

        const int v = extrasVersion.load();
        const auto* old = pending.patch.get();
        bool tables = old == nullptr;
        for (int o = 0; o < numOsc; ++o) tables = tables || old->tableIndex[o] != (int) value (oscP (o, O::tbl));
        tables = tables || old->noiseType != (int) value (noiP (N::type));
        if (force || tables || v != builtVersion)
        {
            auto c = old != nullptr ? std::make_shared<Compiled> (*old) : std::make_shared<Compiled>();
            for (int o = 0; o < numOsc; ++o) { c->tableIndex[o] = (int) value (oscP (o, O::tbl)); c->table[o] = getWavetable (c->tableIndex[o]); }
            c->sub = getSubTable();
            c->noiseType = (int) value (noiP (N::type)); c->noise = getNoise (c->noiseType);
            if (v != builtVersion || old == nullptr)
            {
                c->mods.clear(); c->dests.clear(); c->lfoUsed.fill (false);
                for (auto& m : ex.mods)
                {
                    if (! m.on || m.dst < 0 || ! defs()[(size_t) m.dst].mod) continue;
                    c->mods.push_back (m); c->dests.push_back (m.dst);
                    for (int s : { m.src, m.via }) if (s >= Src::lfo && s < Src::macro) c->lfoUsed[(size_t) (s - Src::lfo)] = true;
                }
                c->voiceSeq = ex.voiceSeq; c->voiceSeqDst = ex.voiceSeqDst;
                if (ex.voiceSeqDst >= 0) c->dests.push_back (ex.voiceSeqDst);
                std::sort (c->dests.begin(), c->dests.end());
                c->dests.erase (std::unique (c->dests.begin(), c->dests.end()), c->dests.end());
                for (int i = 0; i < numLfo; ++i) if (ex.lfo[(size_t) i].size() >= 2) renderLfo (ex.lfo[(size_t) i], c->lfo[(size_t) i]);
            }
            builtVersion = v;
            next.patch = c; changed = true;
        }

        const double rate = sampleRate.load();
        if (rate > 0)
            for (int c = 0; c < numChain; ++c)
                for (int s = 0; s < fxPerChain; ++s)
                {
                    const int type = (int) value (fxP (c, s, X::type));
                    auto& f = next.fx[c][s];
                    if (type == 0 ? f == nullptr : f != nullptr && f->type == type && f->fs == rate) continue;
                    f = type == 0 ? nullptr : std::shared_ptr<Fx> (Fx::create (type, rate));
                    changed = true;
                }
        if (! changed) return;

        retired.push_back (pending);
        { const juce::SpinLock::ScopedLockType rl (rackLock); std::swap (pending, next); ++pendingVersion; }
        retired.push_back (std::move (next));
    }

    void Processor::timerCallback()
    {
        rebuild (false);
        if (sampleRate.load() > 0 && ! isNonRealtime() && wantedOversampling() != engine.oversampling())
        {
            const juce::ScopedLock sl (getCallbackLock());
            engine.prepare (sampleRate, wantedOversampling());
        }
        const juce::ScopedLock sl (stateLock);
        if (currentVersion.load() == pendingVersion.load()) retired.clear();
        else if (retired.size() > 256) retired.erase (retired.begin(), retired.begin() + 128);   // Audio läuft gerade nicht
    }

    bool Processor::addMod (int src, int dst, float amount)
    {
        if (dst < 0 || ! defs()[(size_t) dst].mod || (int) ex.mods.size() >= maxMods) return false;
        edit ([&] (Extras& e)
        {
            for (auto& m : e.mods) if (m.src == src && m.dst == dst) { m.on = true; return; }
            Mod m; m.src = src; m.dst = dst; m.amount = amount; m.bipolar = src >= Src::lfo && src < Src::macro;
            e.mods.push_back (m);
        });
        return true;
    }

    //==============================================================================
    int Processor::chainLength (int c) const
    {
        int n = 0;
        for (int s = 0; s < fxPerChain; ++s) if (value (fxP (c, s, X::type)) > 0.5f) n = s + 1;
        return n;
    }

    void Processor::addFx (int c, int type)
    {
        const int s = chainLength (c);
        if (s >= fxPerChain || type <= 0 || type >= FX::count) return;
        set (fxP (c, s, X::on), 1); set (fxP (c, s, X::var), 0);
        for (int k = 0; k < 4; ++k) set (fxP (c, s, X::p1 + k), fxDef (type).defaults[k]);
        set (fxP (c, s, X::type), (float) type);
        rebuild (false);
    }

    void Processor::moveFx (int c, int slot, int delta)
    {
        const int to = slot + delta;
        if (to < 0 || to >= fxPerChain || slot < 0 || slot >= fxPerChain) return;
        for (int f = 0; f < X::count; ++f)
        {
            const float a = value (fxP (c, slot, f)), b = value (fxP (c, to, f));
            set (fxP (c, slot, f), b); set (fxP (c, to, f), a);
        }
        // Modulationen wandern mit, ebenso die Effekt-Objekte (Hallfahnen laufen weiter)
        const auto map = [&] (int d)
        {
            const int a = fxP (c, slot, 0), b = fxP (c, to, 0);
            return d >= a && d < a + X::count ? d - a + b : d >= b && d < b + X::count ? d - b + a : d;
        };
        {
            const juce::ScopedLock sl (stateLock);
            const juce::SpinLock::ScopedLockType rl (rackLock);
            std::swap (pending.fx[c][slot], pending.fx[c][to]);
            ++pendingVersion;
        }
        edit ([&] (Extras& e) { for (auto& m : e.mods) if (m.dst >= 0) m.dst = map (m.dst); if (e.voiceSeqDst >= 0) e.voiceSeqDst = map (e.voiceSeqDst); });
    }

    void Processor::removeFx (int c, int slot)
    {
        const int len = chainLength (c);
        if (slot < 0 || slot >= len) return;
        for (int s = slot; s + 1 < len; ++s) moveFx (c, s, 1);
        const int gone = fxP (c, len - 1, 0);
        set (fxP (c, len - 1, X::type), 0);
        edit ([&] (Extras& e)
        {
            const auto hit = [&] (int d) { return d >= gone && d < gone + X::count; };
            e.mods.erase (std::remove_if (e.mods.begin(), e.mods.end(), [&] (const Mod& m) { return hit (m.dst); }), e.mods.end());
            if (hit (e.voiceSeqDst)) e.voiceSeqDst = -1;
        });
    }

    void Processor::fxPreset (int c, int slot, int preset)
    {
        const auto& d = fxDef ((int) value (fxP (c, slot, X::type)));
        for (int k = 0; k < 4; ++k) set (fxP (c, slot, X::p1 + k), preset <= 0 ? d.defaults[k] : d.presets[juce::jlimit (0, 3, preset - 1)][k]);
    }

    //==============================================================================
    Patch Processor::patch() const
    {
        Patch p;
        for (int i = 0; i < numParams; ++i) p.v[(size_t) i] = value (i);
        const juce::ScopedLock sl (stateLock);
        p.x = ex;
        return p;
    }

    void Processor::setPatch (const Patch& p, bool soundOnly)
    {
        for (int i = 0; i < numParams; ++i) if (! soundOnly || defs()[(size_t) i].sound) set (i, p.v[(size_t) i]);
        { const juce::ScopedLock sl (stateLock); if (! (ex == p.x)) { ex = p.x; ++extrasVersion; } }
        rebuild (false);
        snapRequest = true;
    }

    void Processor::checkpoint()
    {
        auto p = patch();
        if (! history.empty() && history.back() == p) return;
        history.push_back (std::move (p));
        while ((int) history.size() > undoLimit) history.erase (history.begin());
        future.clear();
    }
    bool Processor::undo()
    {
        const auto now = patch();
        while (! history.empty() && history.back() == now) history.pop_back();
        if (history.empty()) return false;
        future.push_back (now);
        const auto p = std::move (history.back()); history.pop_back();
        setPatch (p, false);
        return true;
    }
    bool Processor::redo()
    {
        if (future.empty()) return false;
        history.push_back (patch());
        const auto p = std::move (future.back()); future.pop_back();
        setPatch (p, false);
        return true;
    }

    //==============================================================================
    juce::File Processor::userFolder()
    {
        const auto test = juce::SystemStats::getEnvironmentVariable ("OSZILLO_USER_DIR", {});
        if (test.isNotEmpty()) return juce::File (test);
        return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Faderhaus/Presets/FH Oszillo");
    }

    void readMeta (const juce::XmlElement& xml, PresetInfo& i)
    {
        i.category = xml.getStringAttribute ("category", "Pads");
        if (! presetCategories().contains (i.category)) i.category = "Pads";
        i.tags.addTokens (xml.getStringAttribute ("tags"), ",", ""); i.tags.trim(); i.tags.removeEmptyStrings();
        i.description = xml.getStringAttribute ("description").substring (0, 300);
    }

    bool Processor::rescan()
    {
        if (packs::signature (userFolder()) == bankSignature) return false;
        readBank();
        return true;
    }

    void Processor::readBank()
    {
        bankSignature = packs::signature (userFolder());
        bank = factoryPresets();
        auto files = userFolder().findChildFiles (juce::File::findFiles, false, "*.pbpreset");
        files.sort();
        int n = 0;
        for (auto& f : files)
            if (const auto xml = packs::parsePreset (f.loadFileAsString()))
            {
                PresetInfo i;
                i.user = true; i.file = f; i.author = "you";
                i.code = "USER " + String (++n).paddedLeft ('0', 3);
                i.name = f.getFileNameWithoutExtension();
                readMeta (*xml, i);
                bank.push_back (i);
            }

        packList.clear();
        juce::StringArray codes; for (auto& p : bank) codes.add (p.code);
        for (auto& pack : packs::scan (packFolder()))
        {
            packList.push_back (pack->info);
            int number = 0;
            for (auto i : pack->presets)
            {
                do i.code = pack->info.code + " " + String (++number).paddedLeft ('0', 3); while (codes.contains (i.code));
                codes.add (i.code);
                bank.push_back (std::move (i));
            }
        }
        favourites.clear(); ratings.clear();
        if (const auto xml = juce::parseXML (userFolder().getChildFile ("browser.xml")))
        {
            tooltips = xml->getBoolAttribute ("tooltips", true); mouseWheel = xml->getBoolAttribute ("wheel", true); undoLimit = juce::jlimit (10, 500, xml->getIntAttribute ("undo", 100));
            for (auto* e : xml->getChildWithTagNameIterator ("FAV")) favourites.addIfNotAlreadyThere (e->getStringAttribute ("id"));
            for (auto* e : xml->getChildWithTagNameIterator ("RATE")) ratings[e->getStringAttribute ("id")] = juce::jlimit (0, 5, e->getIntAttribute ("n"));
        }
    }

    void Processor::writeMeta() const
    {
        juce::XmlElement xml ("BROWSER");
        xml.setAttribute ("tooltips", tooltips ? 1 : 0); xml.setAttribute ("wheel", mouseWheel ? 1 : 0); xml.setAttribute ("undo", undoLimit);
        for (auto& f : favourites) xml.createNewChildElement ("FAV")->setAttribute ("id", f);
        for (auto& r : ratings) { auto* e = xml.createNewChildElement ("RATE"); e->setAttribute ("id", r.first); e->setAttribute ("n", r.second); }
        userFolder().createDirectory();
        xml.writeTo (userFolder().getChildFile ("browser.xml"));
    }

    // Eigene und Pack-Presets über den Namen merken, die Nummer kann sich ändern
    static String metaId (const std::vector<PresetInfo>& bank, const String& code)
    {
        for (auto& p : bank) if (p.code == code) return p.user ? "user:" + p.name : p.pack.isNotEmpty() ? "pack:" + p.pack + "/" + p.name : code;
        return code;
    }
    bool Processor::isFavourite (const String& code) const     { return favourites.contains (metaId (bank, code)); }
    void Processor::setFavourite (const String& code, bool on)
    {
        const auto id = metaId (bank, code);
        if (on) favourites.addIfNotAlreadyThere (id); else favourites.removeString (id);
        writeMeta();
    }
    int Processor::rating (const PresetInfo& p) const
    {
        const auto it = ratings.find (metaId (bank, p.code));
        return it != ratings.end() ? it->second : p.rating;
    }
    void Processor::setRating (const String& code, int n)      { ratings[metaId (bank, code)] = juce::jlimit (0, 5, n); writeMeta(); }

    int Processor::currentPreset() const
    {
        for (size_t i = 0; i < bank.size(); ++i) if (bank[i].code == curCode && bank[i].name == curName) return (int) i;
        for (size_t i = 0; i < bank.size(); ++i) if ((bank[i].user || bank[i].pack.isNotEmpty()) && bank[i].name == curName && bank[i].code.upToFirstOccurrenceOf (" ", false, false) == curCode.upToFirstOccurrenceOf (" ", false, false)) return (int) i;
        return -1;
    }

    void Processor::setCurrent (const String& code, const String& name)
    {
        curCode = code; curName = name;
        loaded = patch();
    }

    void Processor::loadPreset (int index, bool withUndo)
    {
        if (index < 0 || index >= (int) bank.size()) return;
        const auto& p = bank[(size_t) index];
        Patch next;
        if (p.make != nullptr) next = p.make();
        else if (const auto xml = packs::parsePreset (p.file.loadFileAsString())) next = patchFromXml (*xml);
        else return;
        if (withUndo) checkpoint();
        setPatch (next, true);
        setCurrent (p.code, p.name);
    }

    void Processor::stepPreset (int delta)
    {
        const int n = (int) bank.size(), now = currentPreset();
        loadPreset (now < 0 ? 0 : ((now + delta) % n + n) % n);
    }

    bool Processor::savePreset (const String& name, const String& category, const juce::StringArray& tags, const String& description)
    {
        const auto clean = juce::File::createLegalFileName (name.trim());
        if (clean.isEmpty()) return false;
        auto p = patch();
        for (int i = 0; i < numParams; ++i) if (! defs()[(size_t) i].sound) p.v[(size_t) i] = defs()[(size_t) i].def;
        const auto xml = toXml (p);
        xml->setAttribute ("category", category); xml->setAttribute ("tags", tags.joinIntoString (","));
        if (description.trim().isNotEmpty()) xml->setAttribute ("description", description.trim());
        userFolder().createDirectory();
        const auto file = userFolder().getChildFile (clean + ".pbpreset");
        juce::TemporaryFile temp (file);
        if (! xml->writeTo (temp.getFile())) return false;
        if (file.existsAsFile()) file.moveToTrash();
        if (! temp.overwriteTargetFileWithTemporary()) return false;
        readBank();
        for (auto& b : bank) if (b.user && b.name == clean) setCurrent (b.code, b.name);
        return true;
    }

    int Processor::findUserPreset (const String& name) const
    {
        const auto clean = juce::File::createLegalFileName (name.trim());
        for (size_t i = 0; i < bank.size(); ++i) if (bank[i].user && bank[i].name.equalsIgnoreCase (clean)) return (int) i;
        return -1;
    }

    Processor::Installed Processor::install (const juce::File& source)
    {
        if (source.hasFileExtension ("pbpreset"))
        {
            if (source.getSize() > 512 * 1024 || packs::parsePreset (source.loadFileAsString()) == nullptr) return {};
            userFolder().createDirectory();
            const auto to = source.getParentDirectory() == userFolder() ? source : userFolder().getNonexistentChildFile (source.getFileNameWithoutExtension(), ".pbpreset", false);
            const bool ok = to == source || source.copyFileTo (to);
            readBank();
            return { ok, {}, to.getFileNameWithoutExtension() };
        }
        const auto pack = source.isDirectory() ? nullptr : packs::read (source);
        if (pack == nullptr) return {};
        packFolder().createDirectory();
        const auto to = packFolder().getChildFile (pack->info.id + ".fhpack");
        const bool ok = to == source || source.copyFileTo (to);
        // Dasselbe Pack unter anderem Dateinamen würde sonst weiter gelten
        if (ok) for (auto& p : packList) if (p.id == pack->info.id && p.file != to && p.file != source && ! p.file.isDirectory()) p.file.moveToTrash();
        readBank();
        return { ok, pack->info.id, pack->info.name };
    }

    bool Processor::removePack (const String& id)
    {
        bool ok = false;
        for (auto& p : packList) if (p.id == id) ok = p.file.moveToTrash();
        readBank();
        return ok;
    }

    bool Processor::deletePreset (int index)
    {
        if (index < 0 || index >= (int) bank.size() || ! bank[(size_t) index].user) return false;
        const bool ok = bank[(size_t) index].file.moveToTrash();
        readBank();
        return ok;
    }

    int Processor::makeHybrid (int a, int b, float amount)
    {
        const auto load = [this] (int i) -> Patch
        {
            const auto& p = bank[(size_t) i];
            if (p.make != nullptr) return p.make();
            const auto xml = packs::parsePreset (p.file.loadFileAsString());
            return xml != nullptr ? patchFromXml (*xml) : defaultPatch();
        };
        if (a < 0 || b < 0 || a >= (int) bank.size() || b >= (int) bank.size()) return -1;
        const auto A = load (a), B = load (b);
        auto out = amount < 0.5f ? A : B;       // Schalter, Tabellen, Matrix und Effekte vom stärkeren Teil
        for (int i = 0; i < numParams; ++i)
        {
            const bool fx = i >= fxBase && i < busBase;
            if (defs()[(size_t) i].kind == Kind::cont && ! fx) out.v[(size_t) i] = A.v[(size_t) i] + (B.v[(size_t) i] - A.v[(size_t) i]) * amount;
        }
        auto tags = bank[(size_t) a].tags; tags.mergeArray (bank[(size_t) b].tags);
        while (tags.size() > 3) tags.remove (tags.size() - 1);
        const auto base = bank[(size_t) a].name.upToFirstOccurrenceOf (" ", false, false) + " " + bank[(size_t) b].name.fromLastOccurrenceOf (" ", false, false);
        auto name = base;
        for (int k = 2; userFolder().getChildFile (name + ".pbpreset").existsAsFile(); ++k) name = base + " " + String (k);
        const auto category = bank[(size_t) a].category;
        checkpoint();
        setPatch (out, true);
        return savePreset (name, category, tags) ? currentPreset() : -1;
    }

    //==============================================================================
    void Processor::getStateInformation (juce::MemoryBlock& m)
    {
        const auto xml = toXml (patch());
        xml->setAttribute ("presetCode", curCode); xml->setAttribute ("presetName", curName);
        xml->setAttribute ("modified", presetModified() ? 1 : 0);
        xml->setAttribute ("page", uiPage); xml->setAttribute ("width", uiWidth); xml->setAttribute ("octave", octave);
        copyXmlToBinary (*xml, m);
    }

    void Processor::setStateInformation (const void* data, int size)
    {
        const auto xml = getXmlFromBinary (data, size);
        if (xml == nullptr || ! xml->hasTagName ("OSZILLO")) return;
        const auto p = patchFromXml (*xml);
        setPatch (p, false);
        const juce::ScopedLock sl (stateLock);
        curCode = xml->getStringAttribute ("presetCode"); curName = xml->getStringAttribute ("presetName", "Init");
        loaded = p;
        if (xml->getBoolAttribute ("modified")) loaded.v[0] = -1.0f;      // bleibt als geändert markiert
        history.clear(); future.clear();
        uiPage = juce::jlimit (0, 5, xml->getIntAttribute ("page")); uiWidth = juce::jlimit (800, 2560, xml->getIntAttribute ("width", 1280)); octave = juce::jlimit (0, 6, xml->getIntAttribute ("octave", 3));
    }

    //==============================================================================
    void Processor::drawWave (int o, float pos, float* out, int n, bool) const
    {
        const auto c = compiled();
        std::fill (out, out + n, 0.0f);
        if (c == nullptr || c->table[o] == nullptr) return;
        const float f = juce::jlimit (0.0f, 1.0f, pos) * (float) (Wavetable::frames - 1);
        const int a = juce::jmin ((int) f, Wavetable::frames - 2); const float t = f - (float) a;
        const float *A = c->table[o]->get (3, a), *B = c->table[o]->get (3, a + 1);
        for (int i = 0; i < n; ++i)
        {
            const int k = juce::jmin (Wavetable::size - 1, i * Wavetable::size / juce::jmax (1, n - 1));
            out[i] = A[k] + t * (B[k] - A[k]);
        }
    }

    juce::AudioProcessorEditor* Processor::createEditor()   { return new Editor (*this); }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()    { return new oz::Processor(); }
