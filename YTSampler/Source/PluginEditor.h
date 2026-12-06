#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"

class YTSamplerEditor : public juce::AudioProcessorEditor,
                        private juce::Timer,
                        private juce::ListBoxModel
{
public:
    explicit YTSamplerEditor (YTSamplerProcessor&);
    ~YTSamplerEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    class Row;

    void timerCallback() override;
    int getNumRows() override { return files.size(); }
    void paintListBoxItem (int, juce::Graphics&, int, int, bool) override {}
    juce::Component* refreshComponentForRow (int row, bool selected, juce::Component* existing) override;

    void startDownload();

    YTSamplerProcessor& proc;

    juce::TextEditor urlBox;
    juce::ComboBox formatBox;
    juce::TextButton pasteButton   { "Paste" },
                     goButton      { "Download" },
                     cancelButton  { "Cancel" },
                     previewButton { "Play loaded sample" },
                     toolsButton   { "Install / update tools" },
                     folderButton  { "Open folder" };
    juce::Label statusLabel, hintLabel, listTitle;
    double progressValue = 0.0;
    juce::ProgressBar progressBar { progressValue };
    juce::ListBox list { "results", this };
    juce::Array<juce::File> files;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (YTSamplerEditor)
};
