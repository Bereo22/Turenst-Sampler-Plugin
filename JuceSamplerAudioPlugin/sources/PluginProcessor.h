#pragma once

#include "JuceHeader.h"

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
    
    // packIndex: 0=Oykum, 1=Default, 2=Kanun, 3-8=Ud types, 9=Percussion
    void loadSoundPack(int packIndex);
    void requestSoundPack(int packIndex);
    int getCurrentSoundPack() const { return currentSoundPack; }
    int getActiveVoiceCount() const;
    const juce::BigInteger& getPlayableNotes() const { return playableNotes; }

    static constexpr int numUdTypes = 6;
    static const char* getUdTypeName(int udType);

private:
    void loadSamples();
    void loadOykumSounds();
    void loadDefaultSounds();
    void loadKanunSounds();
    void loadUdSounds(int udType);
    void loadPercussionSounds();
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
    void clearUnusedOutputChannels(juce::AudioBuffer<float>& buffer) const;
    void parameterChanged(const juce::String& parameterID, float newValue) override;
    void syncSoundPackFromParameter();

    juce::Synthesiser sampler;
    static constexpr int maxVoices = 8;
    int currentSoundPack = 0;
    juce::BigInteger playableNotes;
    int lastPitchWheelValue = 8192; // 0..16383, 8192 is center
    int lastModWheelValue = -1;     // 0..127

    juce::dsp::Reverb reverb;
    juce::dsp::Reverb::Parameters reverbParams;
    juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::Linear> delayLine { 48000 };
    float delayFeedback = 0.35f;
    float lastDelayTimeMs = 250.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SamplerAudioProcessor)
};
