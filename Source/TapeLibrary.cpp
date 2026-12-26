#include "TapeLibrary.h"

namespace
{
    const juce::String jsonName = "tape.json";

    juce::String toJson (const juce::var& v) { return juce::JSON::toString (v, false); }

    juce::var getOr (const juce::var& obj, const char* key, juce::var fallback)
    {
        return obj.hasProperty (key) ? obj[key] : fallback;
    }
}

TapeLibrary::TapeLibrary (juce::File rootFolder) : root (std::move (rootFolder))
{
    root.createDirectory();
    formats.registerBasicFormats();
}

juce::File TapeLibrary::defaultRoot()
{
    // Dev aid: point the app at another library (e.g. for screenshots or testing).
    if (auto custom = juce::SystemStats::getEnvironmentVariable ("PORTERSTUDIO_LIBRARY", {}); custom.isNotEmpty())
        return juce::File (custom);

    return juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("PorterStudio").getChildFile ("Tapes");
}

juce::File TapeLibrary::trackFile (const juce::File& folder, int track)
{
    return folder.getChildFile ("track" + juce::String (track + 1) + ".wav");
}

juce::var TapeLibrary::readJson (const juce::File& folder)
{
    return juce::JSON::parse (folder.getChildFile (jsonName));
}

TapeLibrary::TapeInfo TapeLibrary::readInfo (const juce::File& folder)
{
    auto json = readJson (folder);
    TapeInfo info;
    info.folder = folder;
    info.name = getOr (json, "name", folder.getFileName()).toString();
    info.created = juce::Time ((juce::int64) getOr (json, "created", folder.getCreationTime().toMilliseconds()));
    info.modified = juce::Time ((juce::int64) getOr (json, "modified", info.created.toMilliseconds()));
    info.lengthSeconds = (double) getOr (json, "lengthSeconds", 0.0);
    info.flipped = (bool) getOr (json, "flipped", false);
    info.stripe = getOr (json, "stripe", juce::String()).toString();
    return info;
}

juce::Array<TapeLibrary::TapeInfo> TapeLibrary::listTapes() const    { return listIn (root); }

juce::Array<TapeLibrary::TapeInfo> TapeLibrary::listDrawer (int drawer) const
{
    // tapes archived loose in Archive (by the one-drawer version) go in the top drawer
    if (drawer == 0)
        for (const auto& t : listIn (archiveFolder()))
            moveTapeInto (t.folder, drawerFolder (0));
    return listIn (drawerFolder (drawer));
}

int TapeLibrary::drawerOf (const juce::File& folder) const
{
    for (int d = 0; d < numDrawers; ++d)
        if (folder.getParentDirectory() == drawerFolder (d))
            return d;
    return -1;
}

juce::StringArray TapeLibrary::drawerLabels() const
{
    juce::StringArray labels { "Demos", "Keepers", "Ideas", "Old" };
    const auto json = juce::JSON::parse (archiveFolder().getChildFile ("drawers.json"));
    if (auto* list = json["labels"].getArray())
        for (int d = 0; d < juce::jmin (numDrawers, list->size()); ++d)
            if (const auto s = (*list)[d].toString().trim(); s.isNotEmpty())
                labels.set (d, s);
    return labels;
}

void TapeLibrary::setDrawerLabel (int drawer, const juce::String& label)
{
    auto labels = drawerLabels();
    labels.set (drawer, label.trim());
    juce::Array<juce::var> list;
    for (const auto& l : labels)
        list.add (l);
    auto* obj = new juce::DynamicObject();
    obj->setProperty ("labels", list);
    archiveFolder().createDirectory();
    archiveFolder().getChildFile ("drawers.json").replaceWithText (toJson (juce::var (obj)));
}

juce::Result TapeLibrary::moveTapeInto (const juce::File& folder, const juce::File& dir)
{
    if (! folder.getChildFile (jsonName).existsAsFile())
        return juce::Result::fail ("That isn't a tape folder.");
    if (! dir.createDirectory())
        return juce::Result::fail ("Couldn't create " + dir.getFullPathName());

    auto dest = dir.getChildFile (folder.getFileName());
    if (dest.exists())
        dest = dir.getNonexistentChildFile (folder.getFileName(), {}, false);
    return folder.moveFileTo (dest) ? juce::Result::ok()
                                    : juce::Result::fail ("Couldn't move " + folder.getFullPathName());
}

juce::String TapeLibrary::audioToken (TapeEngine& e, int track) const
{
    if (! e.trackHasAudio (track))
        return "empty";
    if (e.track (track).audioGeneration.load() != savedGenerations[(size_t) track])
        return "unsaved";
    const auto f = trackFile (loaded, track);
    if (! f.existsAsFile())
        return "unsaved";
    return f.getFileName() + "@" + juce::String (f.getLastModificationTime().toMilliseconds()) + "#" + juce::String (f.getSize());
}

juce::String TapeLibrary::masterFingerprint (const juce::File& folder)
{
    if (! masterFile (folder).existsAsFile())
        return {};
    return juce::JSON::parse (folder.getChildFile ("master.json"))["fingerprint"].toString();
}

void TapeLibrary::setMasterFingerprint (const juce::File& folder, const juce::String& fingerprint)
{
    auto* obj = new juce::DynamicObject();
    obj->setProperty ("fingerprint", fingerprint);
    folder.getChildFile ("master.json").replaceWithText (toJson (juce::var (obj)));
}

juce::Result TapeLibrary::archiveTape (const juce::File& folder, int drawer)
{
    if (folder == loaded)
        return juce::Result::fail ("The tape in the machine can't be archived.");
    if (! juce::isPositiveAndBelow (drawer, numDrawers))
        return juce::Result::fail ("There's no such drawer.");
    if (folder.getParentDirectory() == drawerFolder (drawer))
        return juce::Result::ok();   // already there
    if (folder.getParentDirectory() != root && drawerOf (folder) < 0)
        return juce::Result::fail ("That tape isn't in the rack.");
    return moveTapeInto (folder, drawerFolder (drawer));
}

juce::Result TapeLibrary::restoreTape (const juce::File& folder)
{
    if (drawerOf (folder) < 0)
        return juce::Result::fail ("That tape isn't in the archive.");
    return moveTapeInto (folder, root);
}

juce::Array<TapeLibrary::TapeInfo> TapeLibrary::listIn (const juce::File& dir)
{
    juce::Array<TapeInfo> tapes;
    if (! dir.isDirectory())
        return tapes;
    for (const auto& entry : juce::RangedDirectoryIterator (dir, false, "*", juce::File::findDirectories))
        if (entry.getFile().getChildFile (jsonName).existsAsFile())
            tapes.add (readInfo (entry.getFile()));

    std::sort (tapes.begin(), tapes.end(), [] (const TapeInfo& a, const TapeInfo& b) { return a.created > b.created; });
    return tapes;
}

juce::File TapeLibrary::createTape (const juce::String& name)
{
    const auto now = juce::Time::getCurrentTime();
    auto folder = root.getNonexistentChildFile ("tape-" + now.formatted ("%Y%m%d-%H%M%S"), {}, false);
    folder.createDirectory();

    auto* obj = new juce::DynamicObject();
    if (hasNewTapeDefault())
        if (const auto preset = juce::JSON::parse (newTapeDefaultFile()); auto* p = preset.getDynamicObject())
            for (const auto& prop : p->getProperties())
                obj->setProperty (prop.name, prop.value);
    obj->setProperty ("name", name);
    obj->setProperty ("created", now.toMilliseconds());
    obj->setProperty ("modified", now.toMilliseconds());
    folder.getChildFile (jsonName).replaceWithText (toJson (juce::var (obj)));
    return folder;
}

juce::Result TapeLibrary::setNewTapeDefault (const juce::File& tapeFolder, TapeEngine& e, const UiState& ui)
{
    // the loaded tape's settings come from the machine (they may not be saved yet)
    const auto settings = tapeFolder == loaded ? buildSettings (e, ui) : readJson (tapeFolder);
    if (settings.getDynamicObject() == nullptr)
        return juce::Result::fail ("Couldn't read that tape's settings.");

    auto* preset = new juce::DynamicObject();
    for (auto key : { "tracks", "click", "soundOnSound", "keep" })
        if (settings.hasProperty (key))
            preset->setProperty (key, settings[key]);

    // takes belong to the recording, not the setup
    if (auto* trackList = preset->getProperty ("tracks").getArray())
    {
        juce::Array<juce::var> stripped;
        for (const auto& to : *trackList)
        {
            auto copy = to.clone();
            if (auto* obj = copy.getDynamicObject())
                obj->removeProperty ("takes");
            stripped.add (copy);
        }
        preset->setProperty ("tracks", stripped);
    }

    if (! newTapeDefaultFile().replaceWithText (toJson (juce::var (preset))))
        return juce::Result::fail ("Couldn't write " + newTapeDefaultFile().getFullPathName());
    return juce::Result::ok();
}

juce::Result TapeLibrary::renameTape (const juce::File& folder, const juce::String& newName)
{
    if (folder == loaded)
    {
        loadedJson.getDynamicObject()->setProperty ("name", newName);
        savedSettingsJson = {};   // force the next save to write
    }

    auto json = readJson (folder);
    if (auto* obj = json.getDynamicObject())
    {
        obj->setProperty ("name", newName);
        return folder.getChildFile (jsonName).replaceWithText (toJson (json))
                   ? juce::Result::ok() : juce::Result::fail ("Couldn't write " + folder.getFullPathName());
    }
    return juce::Result::fail ("That tape's info file is missing or damaged.");
}

// The label stripe is just a look: it is written straight to tape.json, and kept in the
// loaded tape's copy so the next save doesn't drop it.
juce::Result TapeLibrary::setStripe (const juce::File& folder, const juce::String& stripeHex)
{
    if (folder == loaded)
        if (auto* obj = loadedJson.getDynamicObject())
            obj->setProperty ("stripe", stripeHex);

    auto json = readJson (folder);
    if (auto* obj = json.getDynamicObject())
    {
        obj->setProperty ("stripe", stripeHex);
        if (! folder.getChildFile (jsonName).replaceWithText (toJson (json)))
            return juce::Result::fail ("Couldn't write " + folder.getFullPathName());
        if (folder == loaded && savedSettingsJson.isNotEmpty())
            if (auto saved = juce::JSON::parse (savedSettingsJson); auto* so = saved.getDynamicObject())
            {
                so->setProperty ("stripe", stripeHex);   // already on disk: not an unsaved change
                savedSettingsJson = toJson (saved);
            }
        return juce::Result::ok();
    }
    return juce::Result::fail ("That tape's info file is missing or damaged.");
}

juce::File TapeLibrary::duplicateTape (const juce::File& folder)
{
    const auto now = juce::Time::getCurrentTime();
    auto copy = root.getNonexistentChildFile ("tape-" + now.formatted ("%Y%m%d-%H%M%S"), {}, false);
    if (! folder.copyDirectoryTo (copy))
        return {};

    auto json = readJson (copy);
    if (auto* obj = json.getDynamicObject())
    {
        obj->setProperty ("name", json["name"].toString() + " (copy)");
        obj->setProperty ("created", now.toMilliseconds());
        obj->setProperty ("modified", now.toMilliseconds());
        copy.getChildFile (jsonName).replaceWithText (toJson (json));
    }
    return copy;
}

juce::Result TapeLibrary::deleteTape (const juce::File& folder)
{
    if (! folder.isAChildOf (root))
        return juce::Result::fail ("Not a tape folder.");
    if (folder == loaded)
        loaded = juce::File();
    return folder.moveToTrash() ? juce::Result::ok() : juce::Result::fail ("Couldn't move the tape to the Trash.");
}

//==============================================================================
juce::var TapeLibrary::buildSettings (TapeEngine& e, const UiState& ui) const
{
    auto* obj = new juce::DynamicObject();
    obj->setProperty ("name", loadedJson["name"]);
    obj->setProperty ("created", loadedJson["created"]);
    if (loadedJson.hasProperty ("stripe"))
        obj->setProperty ("stripe", loadedJson["stripe"]);
    obj->setProperty ("lengthSeconds", e.getRecordedSeconds());
    obj->setProperty ("varispeed", e.getVarispeed());
    obj->setProperty ("position", e.getPositionSamples());
    obj->setProperty ("zero", e.getZeroSamples());
    obj->setProperty ("loopIn", (juce::int64) e.getLoopInSample());
    obj->setProperty ("loopOut", (juce::int64) e.getLoopOutSample());
    obj->setProperty ("loopEnabled", e.isLoopEnabled());
    obj->setProperty ("soundOnSound", e.soundOnSound.load());
    obj->setProperty ("keep", e.overdubKeep.load());
    obj->setProperty ("flipped", e.isFlipped());
    obj->setProperty ("clickOrigin", e.getClickOrigin());

    auto* click = new juce::DynamicObject();
    click->setProperty ("on", e.metronome.enabled.load());
    click->setProperty ("bpm", e.metronome.bpm.load());
    click->setProperty ("groove", e.metronome.groove.load());
    click->setProperty ("level", e.metronome.level.load());
    obj->setProperty ("click", juce::var (click));

    juce::Array<juce::var> trackList;
    for (int t = 0; t < TapeEngine::numTracks; ++t)
    {
        auto& tr = e.track (t);
        auto* to = new juce::DynamicObject();
        to->setProperty ("stereo", tr.stereo.load());
        to->setProperty ("level", tr.level.load());
        to->setProperty ("pan", tr.pan.load());
        to->setProperty ("muted", tr.muted.load());
        to->setProperty ("soloed", tr.soloed.load());
        to->setProperty ("input", tr.inputChannel.load());
        to->setProperty ("name", ui.trackNames[(size_t) t]);
        to->setProperty ("gain", tr.gainDb.load());
        to->setProperty ("tone", tr.tone.load());
        to->setProperty ("tonePivot", tr.tonePivot.load());
        to->setProperty ("loCut", tr.loCut.load());
        to->setProperty ("comp", tr.comp.load());
        if (e.takesKnown[(size_t) t])
        {
            juce::Array<juce::var> takeList;   // [start, end) pairs in tape samples
            for (const auto& take : e.takes[(size_t) t])
                takeList.add (juce::Array<juce::var> { (juce::int64) take.start, (juce::int64) take.end });
            to->setProperty ("takes", takeList);
        }
        trackList.add (juce::var (to));
    }
    obj->setProperty ("tracks", trackList);
    return juce::var (obj);
}

bool TapeLibrary::needsSave (TapeEngine& e, const UiState& ui) const
{
    if (loaded == juce::File())
        return false;
    for (int t = 0; t < TapeEngine::numTracks; ++t)
        if (e.track (t).audioGeneration.load() != savedGenerations[(size_t) t])
            return true;
    return toJson (buildSettings (e, ui)) != savedSettingsJson;
}

juce::Result TapeLibrary::save (TapeEngine& e, const UiState& ui)
{
    if (loaded == juce::File() || ! loaded.isDirectory())
        return juce::Result::ok();

    bool changed = false;

    for (int t = 0; t < TapeEngine::numTracks; ++t)
    {
        const auto gen = e.track (t).audioGeneration.load();
        if (gen == savedGenerations[(size_t) t])
            continue;

        const auto file = trackFile (loaded, t);
        const auto extent = e.track (t).extent.load();

        if (extent <= 0)
        {
            file.deleteFile();
        }
        else
        {
            const int numCh = e.track (t).stereo.load() ? 2 : 1;
            juce::TemporaryFile temp (file);
            {
                std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::FileOutputStream> (temp.getFile());
                auto writer = juce::WavAudioFormat().createWriterFor (stream, juce::AudioFormatWriterOptions{}
                                    .withSampleRate (TapeEngine::tapeRate)
                                    .withNumChannels (numCh)
                                    .withBitsPerSample (32)
                                    .withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint));
                if (writer == nullptr)
                    return juce::Result::fail ("Couldn't write " + file.getFullPathName());

                const auto total = extent + 1;
                constexpr int chunk = 1 << 16;
                for (int64_t start = 0; start < total; start += chunk)
                {
                    const int n = (int) std::min<int64_t> (chunk, total - start);
                    const float* chans[2] = { e.trackData (t, 0) + start, e.trackData (t, 1) + start };
                    if (! writer->writeFromFloatArrays (chans, numCh, n))
                        return juce::Result::fail ("Disk write failed for " + file.getFullPathName());
                }
            }
            if (! temp.overwriteTargetFileWithTemporary())
                return juce::Result::fail ("Couldn't replace " + file.getFullPathName());
        }

        savedGenerations[(size_t) t] = gen;
        changed = true;
    }

    const auto settings = buildSettings (e, ui);
    const auto settingsJson = toJson (settings);
    if (changed || settingsJson != savedSettingsJson)
    {
        settings.getDynamicObject()->setProperty ("modified", juce::Time::getCurrentTime().toMilliseconds());
        if (! loaded.getChildFile (jsonName).replaceWithText (toJson (settings)))
            return juce::Result::fail ("Couldn't write the tape's info file.");
        savedSettingsJson = settingsJson;
    }

    return juce::Result::ok();
}

juce::Result TapeLibrary::load (TapeEngine& e, const juce::File& folder, UiState& ui)
{
    auto json = readJson (folder);
    if (! json.isObject())
        return juce::Result::fail ("That tape's info file is missing or damaged.");

    e.beginSwap();
    e.clearAllAudio();
    e.resetMixer();

    juce::String problems;
    const auto tapeLen = e.getTapeLength();

    ui.trackNames = {};
    if (auto* trackList = json["tracks"].getArray())
    {
        for (int t = 0; t < juce::jmin (TapeEngine::numTracks, trackList->size()); ++t)
        {
            const auto& to = trackList->getReference (t);
            auto& tr = e.track (t);
            e.setStereoDirect (t, (bool) getOr (to, "stereo", false));
            tr.level = (float) (double) getOr (to, "level", 0.8);
            tr.pan = (float) (double) getOr (to, "pan", 0.0);
            tr.muted = (bool) getOr (to, "muted", false);
            tr.soloed = (bool) getOr (to, "soloed", false);
            tr.inputChannel = (int) getOr (to, "input", t);
            ui.trackNames[(size_t) t] = getOr (to, "name", juce::String()).toString();
            tr.gainDb = (float) juce::jlimit (-20.0, 20.0, (double) getOr (to, "gain", 0.0));
            tr.tone = (float) juce::jlimit (-1.0, 1.0, (double) getOr (to, "tone", 0.0));
            tr.tonePivot = juce::jlimit (0, 2, (int) getOr (to, "tonePivot", 1));
            tr.loCut = (bool) getOr (to, "loCut", false);
            tr.comp = (float) juce::jlimit (0.0, 1.0, (double) getOr (to, "comp", 0.0));
            if (auto* takeList = to["takes"].getArray())
            {
                auto& list = e.takes[(size_t) t];
                for (const auto& pair : *takeList)   // as saved: takes that touch stay separate
                    if (pair.isArray() && pair.size() == 2 && (juce::int64) pair[1] > (juce::int64) pair[0])
                        list.push_back ({ (int64_t) (juce::int64) pair[0], (int64_t) (juce::int64) pair[1] });
                std::sort (list.begin(), list.end(), [] (const auto& a, const auto& b) { return a.start < b.start; });
                e.takesKnown[(size_t) t] = true;
            }
        }
    }

    for (int t = 0; t < TapeEngine::numTracks; ++t)
    {
        const auto file = trackFile (folder, t);
        if (! file.existsAsFile())
            continue;

        std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
        if (reader == nullptr)
        {
            problems << "Track " << (t + 1) << " couldn't be read.\n";
            continue;
        }

        const int numCh = juce::jmin (e.track (t).stereo.load() ? 2 : 1, (int) reader->numChannels);
        const auto total = std::min<int64_t> (reader->lengthInSamples, tapeLen - 4);
        constexpr int chunk = 1 << 16;
        for (int64_t start = 0; start < total; start += chunk)
        {
            const int n = (int) std::min<int64_t> (chunk, total - start);
            float* dest[2] = { e.trackData (t, 0) + start, e.trackData (t, 1) + start };
            reader->read (dest, numCh, start, n);
        }
        // a mono file on a stereo track: mirror it so both sides play
        if (e.track (t).stereo.load() && reader->numChannels == 1)
            std::copy (e.trackData (t, 0), e.trackData (t, 0) + total, e.trackData (t, 1));

        e.setTrackExtent (t, total > 0 ? total - 1 : 0);
    }

    for (int t = 0; t < TapeEngine::numTracks; ++t)
        if (e.track (t).extent.load() <= 0)
            e.takes[(size_t) t].clear();   // takes listed for a track whose audio is missing

    e.setVarispeed ((double) getOr (json, "varispeed", 0.0));
    e.setLoopEnabled ((bool) getOr (json, "loopEnabled", false));
    e.soundOnSound = (bool) getOr (json, "soundOnSound", false);
    e.overdubKeep = (float) (double) getOr (json, "keep", 1.0);
    e.setFlipStateDirect ((bool) getOr (json, "flipped", false), (double) getOr (json, "clickOrigin", 0.0));

    const auto click = json["click"];
    e.metronome.enabled = (bool) getOr (click, "on", false);
    e.metronome.bpm = juce::jlimit (Metronome::minBpm, Metronome::maxBpm, (double) getOr (click, "bpm", 120.0));
    e.metronome.groove = juce::jlimit (0, Metronome::numGrooves - 1, (int) getOr (click, "groove", 0));
    e.metronome.level = (float) juce::jlimit (0.0, 1.0, (double) getOr (click, "level", 0.5));
    e.setTransportDirect ((double) getOr (json, "position", 0.0), (double) getOr (json, "zero", 0.0),
                          (juce::int64) getOr (json, "loopIn", -1), (juce::int64) getOr (json, "loopOut", -1));

    loaded = folder;
    loadedJson = json;
    for (int t = 0; t < TapeEngine::numTracks; ++t)
        savedGenerations[(size_t) t] = e.track (t).audioGeneration.load();
    savedSettingsJson = toJson (buildSettings (e, ui));

    e.endSwap();

    return problems.isEmpty() ? juce::Result::ok() : juce::Result::fail (problems.trim());
}
