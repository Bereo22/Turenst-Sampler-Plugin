#pragma once

#include <array>
#include <functional>
#include <memory>
#include <vector>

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

    void drawButtonBackground(juce::Graphics&, juce::Button&, const juce::Colour&,
                               bool isHighlighted, bool isDown) override;
    juce::Font getTextButtonFont(juce::TextButton&, int buttonHeight) override;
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

class InstrumentPackCard : public juce::Component
{
public:
    InstrumentPackCard(juce::Image image,
                       const juce::String& instrumentTitle,
                       int numSounds,
                       int soundPackIndex,
                       std::function<void(int)> onSelectPack,
                       std::function<void()> onOudExpandClick = {});

    void paint(juce::Graphics& g) override;
    void mouseDown(const juce::MouseEvent& e) override;
    void syncSelection(int currentPackIndex);

private:
    juce::Image thumb;
    juce::String title;
    int sounds = 0;
    int packIndex = 0;
    bool selected = false;
    std::function<void(int)> onSelect;
    std::function<void()> onOudExpandClick;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(InstrumentPackCard)
};

// FLEX-style waveform visualiser: captures audio, fades out when silent.
class WaveformDisplay : public juce::Component,
                        public AudioVisualFeed,
                        private juce::Timer
{
public:
    WaveformDisplay();
    ~WaveformDisplay() override;

    // AudioVisualFeed — called from audio thread (lock-free ring buffer)
    void pushAudioFeed(const juce::AudioBuffer<float>&) override;

    void paint(juce::Graphics& g) override;

private:
    void timerCallback() override;

    static constexpr int      kBufSize    = 8192;
    static constexpr unsigned kMask       = kBufSize - 1u;
    static constexpr int      kDispSamples = 1024;

    std::array<float, kBufSize>     circBuf{};
    std::array<float, kDispSamples> snapDisplay{};
    std::atomic<unsigned>           writeIdx { 0u };
    float currentDecay = 0.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(WaveformDisplay)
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
    PlayableMidiKeyboardComponent(juce::MidiKeyboardState& state, Orientation o);

    void setPlayableNotes(const std::array<bool, 128>& notes)
    {
        playableNotes = notes;
        repaint();
    }

    void resized() override;
    void paint (juce::Graphics& g) override;

    void drawWhiteNote (int midiNoteNumber, juce::Graphics& g, juce::Rectangle<float> area,
                        bool isDown, bool isOver, juce::Colour lineColour, juce::Colour textColour) override;
    void drawBlackNote (int midiNoteNumber, juce::Graphics& g, juce::Rectangle<float> area,
                        bool isDown, bool isOver, juce::Colour noteFillColour) override;
    bool mouseDownOnKey (int midiNoteNumber, const juce::MouseEvent& e) override;
    bool mouseDraggedToKey (int midiNoteNumber, const juce::MouseEvent& e) override;

private:
    void updateKeyWidthToFit();

    std::array<bool, 128> playableNotes{};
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
    void selectPackFromCard(int packIndex);
    void syncInstrumentCards();
    void rebuildPackList();
    void layoutSidebarContents();
    void toggleOudSidebarExpand();
    void toggleBaglamaSidebarExpand();
    void updateNavBar();

    SamplerAudioProcessor& audioProcessor;
    NeumorphicLookAndFeel neumorphicLnF;

    PlayableMidiKeyboardComponent keyboardComponent;

    juce::Slider reverbKnob;
    juce::Slider delayKnob;
    juce::Slider volumeSlider;
    SpringToCenterSlider pitchSlider;

    // Envelope + Filter knobs (centre controls area)
    juce::Slider envAttackKnob, envDecayKnob, envSustainKnob, envReleaseKnob;
    juce::Slider filterCutoffKnob, filterResKnob;

    juce::Label reverbLabel;
    juce::Label delayLabel;

    // Sound navigation bar
    juce::TextButton prevSoundBtn { "<" };
    juce::TextButton nextSoundBtn { ">" };
    juce::Label      currentSoundLabel;

    // Waveform visualiser (right-top panel)
    WaveformDisplay waveformDisplay;

    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> volumeAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> reverbAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> delayAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> pitchAttachment;

    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> envAttackAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> envDecayAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> envSustainAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> envReleaseAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> filterCutoffAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> filterResAttachment;

    std::vector<std::unique_ptr<SoundPackButton>> soundPackButtons;
    std::vector<int> buttonPackIndex;
    juce::Viewport soundPackViewport;
    juce::Component soundPackContainer;

    std::vector<std::unique_ptr<InstrumentPackCard>> instrumentCards;

    int currentPackIndex = 0;
    bool udExpanded = false;
    bool baglamaExpanded = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SamplerAudioProcessorEditor)
};
