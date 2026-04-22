#pragma once

#include <array>
#include <atomic>

#include "JuceHeader.h"

// Minimal interface implemented by the editor's WaveformDisplay.
// Keeps PluginProcessor independent of editor classes.
struct AudioVisualFeed
{
    virtual ~AudioVisualFeed() = default;
    virtual void pushAudioFeed(const juce::AudioBuffer<float>&) = 0;
};

class SamplerAudioProcessor final : public juce::AudioProcessor,
                                     private juce::AudioProcessorValueTreeState::Listener
{
public:
    SamplerAudioProcessor();
    ~SamplerAudioProcessor() override;

    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override { }
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override { }

    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override { }
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;
    juce::AudioProcessorEditor* createEditor() override;

    juce::AudioProcessorValueTreeState apvts;
    juce::MidiKeyboardState keyboardState;

    // Set by editor; used to feed audio data to WaveformDisplay (audio-thread safe).
    std::atomic<AudioVisualFeed*> visualiserPtr { nullptr };
    
    // packIndex: 0=Kanun, 1-6=Oud types, 7=Percussion, 8-9=Baglama types
    void loadSoundPack(int packIndex);
    void requestSoundPack(int packIndex);
    int getCurrentSoundPack() const { return currentSoundPack; }
    int getActiveVoiceCount() const;
    const std::array<bool, 128>& getPlayableNotes() const { return playableNotes; }

    static constexpr int numUdTypes = 6;
    static const char* getUdTypeName(int udType);

    static constexpr int numBaglamaTypes = 2;
    static const char* getBaglamaTypeName(int baglamaType);

    /** Sample count shown in UI for each pack index. */
    static int getPackSoundCount(int packIndex);

private:
    void loadSamples();
    void loadKanunSounds();
    void loadUdSounds(int udType);
    void loadPercussionSounds();
    void loadBaglamaSounds(int baglamaType);
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
    void clearUnusedOutputChannels(juce::AudioBuffer<float>& buffer) const;
    void parameterChanged(const juce::String& parameterID, float newValue) override;
    void syncSoundPackFromParameter();

    juce::Synthesiser sampler;
    static constexpr int maxVoices = 8;
    int currentSoundPack = 0;
    std::array<bool, 128> playableNotes{};
    int lastPitchWheelValue = 8192; // 0..16383, 8192 is center
    int lastModWheelValue = -1;     // 0..127

    juce::dsp::Reverb reverb;
    juce::dsp::Reverb::Parameters reverbParams;
    juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::Linear> delayLine { 48000 };
    float delayFeedback = 0.35f;
    float lastDelayTimeMs = 250.0f;

    juce::dsp::StateVariableTPTFilter<float> svFilter;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SamplerAudioProcessor)
};
