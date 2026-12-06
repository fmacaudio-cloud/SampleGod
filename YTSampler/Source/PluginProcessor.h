#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include "Jobs.h"

struct Sample
{
    juce::AudioBuffer<float> data;
    double sampleRate = 44100.0;
    juce::File file;
};

class YTSamplerProcessor : public juce::AudioProcessor
{
public:
    YTSamplerProcessor();
    ~YTSamplerProcessor() override;

    void prepareToPlay (double sampleRate, int) override { currentSampleRate = sampleRate; }
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "YT Sampler"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // ---- used by the editor (message thread)
    ytsampler::JobState& getJobState() { return jobState; }
    void startDownload (const juce::String& url);
    void updateTools();
    void cancelJob();
    bool loadSampleFromFile (const juce::File&);   // safe from any non-audio thread
    void triggerPreview() { previewRequested = true; }
    juce::File getLoadedFile() const;

    std::atomic<bool> wavFormat { true };

private:
    ytsampler::JobState jobState;
    std::unique_ptr<ytsampler::Worker> worker;

    mutable juce::SpinLock sampleLock;
    std::shared_ptr<Sample> sample;     // written by loader threads
    std::shared_ptr<Sample> active;     // audio thread's copy

    double currentSampleRate = 44100.0;
    double playPos = 0.0, pitchRatio = 1.0;
    bool playing = false;
    std::atomic<bool> previewRequested { false };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (YTSamplerProcessor)
};
