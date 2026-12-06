#include "PluginEditor.h"

// One row of the results list. Drag it onto FL Studio's playlist / Channel Rack,
// double-click to load it into the built-in sampler.
class YTSamplerEditor::Row : public juce::Component
{
public:
    explicit Row (YTSamplerEditor& o) : owner (o) {}

    void set (int r, bool sel) { row = r; selected = sel; repaint(); }

    void paint (juce::Graphics& g) override
    {
        if (selected)
            g.fillAll (juce::Colours::white.withAlpha (0.12f));
        if (row >= 0 && row < owner.files.size())
        {
            g.setColour (juce::Colours::white);
            g.setFont (juce::FontOptions (14.0f));
            g.drawText (juce::String (juce::CharPointer_UTF8 ("\xE2\x99\xAA  ")) + owner.files[row].getFileName(),
                        8, 0, getWidth() - 16, getHeight(), juce::Justification::centredLeft, true);
        }
    }

    void mouseDown (const juce::MouseEvent&) override { owner.list.selectRow (row); }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (e.getDistanceFromDragStart() > 6 && row >= 0 && row < owner.files.size())
            juce::DragAndDropContainer::performExternalDragDropOfFiles ({ owner.files[row].getFullPathName() }, false, this);
    }

    void mouseDoubleClick (const juce::MouseEvent&) override
    {
        if (row >= 0 && row < owner.files.size())
            owner.proc.loadSampleFromFile (owner.files[row]);
    }

private:
    YTSamplerEditor& owner;
    int row = -1;
    bool selected = false;
};

YTSamplerEditor::YTSamplerEditor (YTSamplerProcessor& p)
    : juce::AudioProcessorEditor (&p), proc (p)
{
    urlBox.setTextToShowWhenEmpty ("Paste a YouTube, SoundCloud or Spotify link...", juce::Colours::grey);
    urlBox.setReturnKeyStartsNewLine (false);
    urlBox.onReturnKey = [this] { startDownload(); };
    addAndMakeVisible (urlBox);

    formatBox.addItem ("WAV", 1);
    formatBox.addItem ("MP3 320k", 2);
    formatBox.setSelectedId (proc.wavFormat.load() ? 1 : 2, juce::dontSendNotification);
    formatBox.onChange = [this] { proc.wavFormat = (formatBox.getSelectedId() == 1); };
    addAndMakeVisible (formatBox);

    pasteButton.onClick = [this] { urlBox.setText (juce::SystemClipboard::getTextFromClipboard().trim()); };
    goButton.onClick = [this] { startDownload(); };
    cancelButton.onClick = [this] { proc.cancelJob(); };
    previewButton.onClick = [this] { proc.triggerPreview(); };
    toolsButton.onClick = [this] { proc.updateTools(); };
    folderButton.onClick = [] { tools::outputDir().startAsProcess(); };
    for (auto* b : { &pasteButton, &goButton, &cancelButton, &previewButton, &toolsButton, &folderButton })
        addAndMakeVisible (b);
    cancelButton.setEnabled (false);

    statusLabel.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
    addAndMakeVisible (statusLabel);
    addAndMakeVisible (progressBar);

    listTitle.setText ("Downloads  (drag into the playlist / Channel Rack, double-click to load into the sampler)",
                       juce::dontSendNotification);
    listTitle.setFont (juce::FontOptions (12.0f));
    listTitle.setColour (juce::Label::textColourId, juce::Colours::grey);
    addAndMakeVisible (listTitle);

    list.setRowHeight (26);
    list.setColour (juce::ListBox::backgroundColourId, juce::Colour (0xff14171c));
    addAndMakeVisible (list);

    hintLabel.setText ("Only download audio you own or have permission to use.", juce::dontSendNotification);
    hintLabel.setFont (juce::FontOptions (11.0f));
    hintLabel.setColour (juce::Label::textColourId, juce::Colours::grey);
    addAndMakeVisible (hintLabel);

    setSize (600, 440);
    startTimerHz (10);
    timerCallback();
}

YTSamplerEditor::~YTSamplerEditor()
{
    stopTimer();
    list.setModel (nullptr);
}

void YTSamplerEditor::startDownload()
{
    auto url = urlBox.getText().trim();
    if (url.isEmpty())
        return;
    proc.startDownload (url);
    timerCallback();
}

juce::Component* YTSamplerEditor::refreshComponentForRow (int row, bool selected, juce::Component* existing)
{
    auto* r = dynamic_cast<Row*> (existing);
    if (r == nullptr)
    {
        delete existing;
        r = new Row (*this);
    }
    r->set (row, selected);
    return r;
}

void YTSamplerEditor::timerCallback()
{
    auto& st = proc.getJobState();
    const bool busy = st.busy.load();

    progressValue = (busy && st.progress.load() <= 0.0f) ? -1.0 : (double) st.progress.load();
    statusLabel.setText (st.getStatus(), juce::dontSendNotification);

    goButton.setEnabled (! busy);
    toolsButton.setEnabled (! busy);
    cancelButton.setEnabled (busy);

    auto latest = st.getFiles();
    if (latest != files)
    {
        const bool grew = latest.size() > files.size();
        files = latest;
        list.updateContent();
        list.repaint();
        if (grew)
            list.scrollToEnsureRowIsOnscreen (files.size() - 1);
    }
}

void YTSamplerEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff1e2228));
    g.setColour (juce::Colours::white);
    g.setFont (juce::FontOptions (20.0f, juce::Font::bold));
    g.drawText ("YT Sampler", 16, 10, 300, 28, juce::Justification::centredLeft);
}

void YTSamplerEditor::resized()
{
    auto area = getLocalBounds().reduced (16);
    area.removeFromTop (30);   // title

    auto row = area.removeFromTop (30);
    pasteButton.setBounds (row.removeFromRight (60));
    row.removeFromRight (6);
    urlBox.setBounds (row);

    area.removeFromTop (8);
    row = area.removeFromTop (30);
    formatBox.setBounds (row.removeFromLeft (110));
    row.removeFromLeft (8);
    goButton.setBounds (row.removeFromLeft (110));
    row.removeFromLeft (8);
    cancelButton.setBounds (row.removeFromLeft (80));
    row.removeFromLeft (8);
    previewButton.setBounds (row.removeFromRight (150));

    area.removeFromTop (10);
    progressBar.setBounds (area.removeFromTop (18));
    statusLabel.setBounds (area.removeFromTop (24));

    area.removeFromTop (6);
    listTitle.setBounds (area.removeFromTop (18));

    auto bottom = area.removeFromBottom (28);
    toolsButton.setBounds (bottom.removeFromLeft (170));
    bottom.removeFromLeft (8);
    folderButton.setBounds (bottom.removeFromLeft (110));
    hintLabel.setBounds (bottom);
    area.removeFromBottom (8);

    list.setBounds (area);
}
