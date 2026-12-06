#include "PluginProcessor.h"
#include "PluginEditor.h"

YTSamplerProcessor::YTSamplerProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
}

YTSamplerProcessor::~YTSamplerProcessor()
{
    worker.reset();   // stops + joins any running download first
}

bool YTSamplerProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void YTSamplerProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();

    {
        const juce::SpinLock::ScopedTryLockType l (sampleLock);
        if (l.isLocked() && active != sample)
            active = sample;
    }

    if (previewRequested.exchange (false))
    {
        playPos = 0.0;
        pitchRatio = 1.0;
        playing = true;
    }

    const int numSamples = buffer.getNumSamples();

    auto render = [&] (int from, int to)
    {
        if (! playing || active == nullptr || to <= from || active->data.getNumChannels() == 0)
            return;

        auto& d = active->data;
        const int len = d.getNumSamples();
        const int srcCh = d.getNumChannels();
        const double step = (active->sampleRate / currentSampleRate) * pitchRatio;
        auto* outL = buffer.getWritePointer (0);
        auto* outR = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : nullptr;

        for (int i = from; i < to; ++i)
        {
            const int idx = (int) playPos;
            if (idx >= len - 1)
            {
                playing = false;
                break;
            }
            const float frac = (float) (playPos - idx);
            auto at = [&] (int ch)
            {
                auto* s = d.getReadPointer (juce::jmin (ch, srcCh - 1));
                return s[idx] + (s[idx + 1] - s[idx]) * frac;
            };
            outL[i] = at (0);
            if (outR != nullptr)
                outR[i] = at (1);
            playPos += step;
        }
    };

    int start = 0;
    for (const auto meta : midi)
    {
        const auto msg = meta.getMessage();
        const int pos = juce::jlimit (0, numSamples, meta.samplePosition);
        render (start, pos);
        start = pos;

        if (msg.isNoteOn())
        {
            playPos = 0.0;
            pitchRatio = std::pow (2.0, (msg.getNoteNumber() - 60) / 12.0);   // C5 (note 60) = original pitch
            playing = true;
        }
        else if (msg.isAllNotesOff() || msg.isAllSoundOff())
        {
            playing = false;
        }
    }
    render (start, numSamples);
}

bool YTSamplerProcessor::loadSampleFromFile (const juce::File& f)
{
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();

    std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (f));
    if (reader == nullptr || reader->numChannels == 0)
        return false;
    if (reader->lengthInSamples > (juce::int64) (reader->sampleRate * 900.0))   // skip > 15 min
        return false;

    auto s = std::make_shared<Sample>();
    s->data.setSize ((int) reader->numChannels, (int) reader->lengthInSamples);
    reader->read (&s->data, 0, (int) reader->lengthInSamples, 0, true, true);
    s->sampleRate = reader->sampleRate;
    s->file = f;

    const juce::SpinLock::ScopedLockType l (sampleLock);
    sample = s;
    return true;
}

juce::File YTSamplerProcessor::getLoadedFile() const
{
    const juce::SpinLock::ScopedLockType l (sampleLock);
    return sample != nullptr ? sample->file : juce::File();
}

void YTSamplerProcessor::startDownload (const juce::String& url)
{
    if (jobState.busy.exchange (true))
        return;

    const bool wav = wavFormat.load();
    worker.reset();
    worker = std::make_unique<ytsampler::Worker> ("download", [this, url, wav] (ytsampler::Worker& w)
    {
        ytsampler::runDownload (w, jobState, url, wav, [this] (const juce::File& f) { loadSampleFromFile (f); });
    });
    worker->startThread();
}

void YTSamplerProcessor::updateTools()
{
    if (jobState.busy.exchange (true))
        return;

    worker.reset();
    worker = std::make_unique<ytsampler::Worker> ("tools", [this] (ytsampler::Worker& w)
    {
        ytsampler::runToolUpdate (w, jobState);
    });
    worker->startThread();
}

void YTSamplerProcessor::cancelJob()
{
    if (worker != nullptr)
        worker->cancel();
}

void YTSamplerProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    juce::XmlElement xml ("YTSAMPLER");
    xml.setAttribute ("wav", wavFormat.load());
    xml.setAttribute ("loaded", getLoadedFile().getFullPathName());
    for (auto& f : jobState.getFiles())
        xml.createNewChildElement ("FILE")->setAttribute ("path", f.getFullPathName());
    copyXmlToBinary (xml, dest);
}

void YTSamplerProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
    {
        if (xml->hasTagName ("YTSAMPLER"))
        {
            wavFormat = xml->getBoolAttribute ("wav", true);

            juce::Array<juce::File> files;
            for (auto* e : xml->getChildWithTagNameIterator ("FILE"))
            {
                juce::File f (e->getStringAttribute ("path"));
                if (f.existsAsFile())
                    files.add (f);
            }
            jobState.setFiles (files);

            juce::File loaded (xml->getStringAttribute ("loaded"));
            if (loaded.existsAsFile())
                loadSampleFromFile (loaded);
        }
    }
}

juce::AudioProcessorEditor* YTSamplerProcessor::createEditor()
{
    return new YTSamplerEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new YTSamplerProcessor();
}
