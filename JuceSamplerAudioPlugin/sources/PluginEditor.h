#pragma once

#include "JuceHeader.h"
#include "PluginProcessor.h"

class NeumorphicLookAndFeel : public juce::LookAndFeel_V4
{
public:
    void drawRotarySlider(juce::Graphics&, int x, int y, int width, int height,
                          float sliderPos, float rotaryStartAngle, float rotaryEndAngle,
                          juce::Slider&) override;

    void drawLinearSlider(juce::Graphics&, int x, int y, int width, int height,
                          float sliderPos, float minSliderPos, float maxSliderPos,
                          const juce::Slider::SliderStyle, juce::Slider&) override;
};

class SoundPackButton : public juce::Component
{
public:
    SoundPackButton(const juce::String& name, bool isSelected = false, bool isSubItem = false)
        : packName(name), selected(isSelected), subItem(isSubItem) { setSize(200, 55); }

    void paint(juce::Graphics& g) override;
    void setSelected(bool s) { selected = s; repaint(); }
    bool isSelected() const { return selected; }
    juce::String getName() const { return packName; }
    bool isSubItem() const { return subItem; }

private:
    juce::String packName;
    bool selected;
    bool subItem;
};

class SpringToCenterSlider : public juce::Slider
{
public:
    using juce::Slider::Slider;

    void mouseUp (const juce::MouseEvent& e) override
    {
        juce::Slider::mouseUp(e);
        setValue(0.0, juce::sendNotificationSync);
    }
};

class PlayableMidiKeyboardComponent : public juce::MidiKeyboardComponent
{
public:
    PlayableMidiKeyboardComponent(juce::MidiKeyboardState& state, Orientation o)
        : juce::MidiKeyboardComponent(state, o) {}

    void setPlayableNotes(const juce::BigInteger& notes)
    {
        playableNotes = notes;
        repaint();
    }

    void drawWhiteNote (int midiNoteNumber, juce::Graphics& g, juce::Rectangle<float> area,
                        bool isDown, bool isOver, juce::Colour lineColour, juce::Colour textColour) override
    {
        const bool playable = playableNotes[midiNoteNumber];
        auto fadedLine  = juce::Colour(0xffdddddd);
        juce::MidiKeyboardComponent::drawWhiteNote(
            midiNoteNumber, g, area, isDown, isOver,
            playable ? lineColour : fadedLine,
            playable ? textColour : juce::Colour(0xffbfbfbf));

        if (!playable)
        {
            g.setColour(juce::Colour(0x55ffffff));
            g.fillRect(area);
        }
    }

    void drawBlackNote (int midiNoteNumber, juce::Graphics& g, juce::Rectangle<float> area,
                        bool isDown, bool isOver, juce::Colour noteFillColour) override
    {
        const bool playable = playableNotes[midiNoteNumber];
        juce::MidiKeyboardComponent::drawBlackNote(
            midiNoteNumber, g, area, isDown, isOver,
            playable ? noteFillColour : juce::Colour(0xff4a4a4a));

        if (!playable)
        {
            g.setColour(juce::Colour(0x33000000));
            g.fillRect(area);
        }
    }

private:
    juce::BigInteger playableNotes;
};

class SamplerAudioProcessorEditor : public juce::AudioProcessorEditor,
                                     private juce::Timer
{
public:
    explicit SamplerAudioProcessorEditor(SamplerAudioProcessor&);
    ~SamplerAudioProcessorEditor() override;

    void paint(juce::Graphics&) override;
    void resized() override;
    void timerCallback() override;
    void mouseDown(const juce::MouseEvent& event) override;

private:
    void drawHeader(juce::Graphics& g, juce::Rectangle<int> area);
    void selectSoundPack(int packIndex);
    void rebuildPackList();

    SamplerAudioProcessor& audioProcessor;
    NeumorphicLookAndFeel neumorphicLnF;

    PlayableMidiKeyboardComponent keyboardComponent;

    juce::Slider mainKnob;
    juce::Slider leftSlider;
    juce::Slider rightSlider;
    juce::Slider volumeSlider;
    SpringToCenterSlider pitchSlider;

    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> volumeAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> reverbAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> delayAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> transposeAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> pitchAttachment;

    std::vector<std::unique_ptr<SoundPackButton>> soundPackButtons;
    std::vector<int> buttonPackIndex;
    juce::Viewport soundPackViewport;
    juce::Component soundPackContainer;

    int currentPackIndex = 0;
    bool udExpanded = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SamplerAudioProcessorEditor)
};
