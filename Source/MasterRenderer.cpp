#include "MasterRenderer.h"
#include "TapeLibrary.h"

void MasterRenderer::start (const juce::File& tapeFolder, TapeEngine::MixSnapshot newMix, const juce::String& newFingerprint)
{
    cancelAndWait();
    folder = tapeFolder;
    mix = std::move (newMix);
    fingerprint = newFingerprint;
    abort = false;
    startThread (juce::Thread::Priority::low);
}

void MasterRenderer::run()
{
    const auto target = TapeLibrary::masterFile (folder);

    // nothing recorded: no master
    if (mix.length <= 0)
    {
        target.deleteFile();
        TapeLibrary::setMasterFingerprint (folder, fingerprint);
        return;
    }

    juce::TemporaryFile temp (target);
    {
        std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::FileOutputStream> (temp.getFile());
        if (static_cast<juce::FileOutputStream*> (stream.get())->failedToOpen())
            return;

        juce::WavAudioFormat wav;
        auto writer = wav.createWriterFor (stream, juce::AudioFormatWriterOptions{}
                                                       .withSampleRate (TapeEngine::tapeRate)
                                                       .withNumChannels (2)
                                                       .withBitsPerSample (24));
        if (writer == nullptr || engine.renderMix (mix, *writer, &abort).failed())
            return;   // stopped or failed: the temporary goes, master.wav stays as it was
    }

    if (! abort && ! threadShouldExit() && temp.overwriteTargetFileWithTemporary())
        TapeLibrary::setMasterFingerprint (folder, fingerprint);
}
