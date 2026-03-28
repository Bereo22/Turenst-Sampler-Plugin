#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "BinaryData.h"

namespace UdBinaryData
{
    extern const char* getNamedResource(const char*, int&);
}
namespace PercBinaryData
{
    extern const char* getNamedResource(const char*, int&);
}
namespace KanunBinaryData
{
    extern const char* getNamedResource(const char*, int&);
}

// =============================================================================
// Simple sampler with pitch bend support (JUCE SamplerVoice doesn't implement pitchWheelMoved)
// =============================================================================

class SimpleSamplerSound : public juce::SynthesiserSound
{
public:
    SimpleSamplerSound(const juce::String& name,
                       juce::AudioFormatReader& source,
                       const juce::BigInteger& midiNotes,
                       int midiNoteForNormalPitch,
                       double attackTimeSecs,
                       double releaseTimeSecs,
                       double maxSampleLengthSeconds)
        : soundName(name),
          sourceSampleRate(source.sampleRate),
          notes(midiNotes),
          midiRootNote(midiNoteForNormalPitch)
    {
        if (sourceSampleRate > 0 && source.lengthInSamples > 0)
        {
            length = juce::jmin((int) source.lengthInSamples,
                                (int) (maxSampleLengthSeconds * sourceSampleRate));

            data.reset(new juce::AudioBuffer<float>(juce::jmin(2, (int) source.numChannels), length + 4));
            source.read(data.get(), 0, length + 4, 0, true, true);

            adsrParams.attack  = (float) attackTimeSecs;
            adsrParams.release = (float) releaseTimeSecs;
        }
    }

    bool appliesToNote(int midiNoteNumber) override { return notes[midiNoteNumber]; }
    bool appliesToChannel(int /*midiChannel*/) override { return true; }

    juce::String soundName;
    std::unique_ptr<juce::AudioBuffer<float>> data;
    double sourceSampleRate = 0.0;
    juce::BigInteger notes;
    int length = 0;
    int midiRootNote = 0;
    juce::ADSR::Parameters adsrParams;
};

class SimpleSamplerVoice : public juce::SynthesiserVoice
{
public:
    bool canPlaySound(juce::SynthesiserSound* s) override
    {
        return dynamic_cast<SimpleSamplerSound*>(s) != nullptr;
    }

    void startNote(int midiNoteNumber, float velocity, juce::SynthesiserSound* s, int pitchWheel) override
    {
        if (auto* sound = dynamic_cast<SimpleSamplerSound*>(s))
        {
            playingSound = sound;
            basePitchRatio = std::pow(2.0, (midiNoteNumber - sound->midiRootNote) / 12.0)
                             * sound->sourceSampleRate / getSampleRate();

            sourceSamplePosition = 0.0;
            lgain = velocity;
            rgain = velocity;

            adsr.setSampleRate(sound->sourceSampleRate);
            adsr.setParameters(sound->adsrParams);
            adsr.noteOn();

            pitchWheelMoved(pitchWheel);
        }
    }

    void stopNote(float /*velocity*/, bool allowTailOff) override
    {
        if (allowTailOff) adsr.noteOff();
        else { clearCurrentNote(); adsr.reset(); playingSound = nullptr; }
    }

    void pitchWheelMoved(int newValue) override
    {
        // 0..16383, 8192 center
        const int delta = newValue - 8192;
        const double norm = (double) delta / 8192.0;
        const double semis = norm * pitchBendRangeSemis;
        const double factor = std::pow(2.0, semis / 12.0);
        pitchRatio = basePitchRatio * factor;
    }

    void controllerMoved(int, int) override {}

    void renderNextBlock(juce::AudioBuffer<float>& outputBuffer, int startSample, int numSamples) override
    {
        if (playingSound == nullptr || playingSound->data == nullptr)
            return;

        auto& dataBuf = *playingSound->data;
        const float* inL = dataBuf.getReadPointer(0);
        const float* inR = dataBuf.getNumChannels() > 1 ? dataBuf.getReadPointer(1) : nullptr;

        float* outL = outputBuffer.getWritePointer(0, startSample);
        float* outR = outputBuffer.getNumChannels() > 1 ? outputBuffer.getWritePointer(1, startSample) : nullptr;

        int remaining = numSamples;
        while (--remaining >= 0)
        {
            const int pos = (int) sourceSamplePosition;
            const float alpha = (float) (sourceSamplePosition - pos);
            const float invAlpha = 1.0f - alpha;

            const float l = (inL[pos] * invAlpha + inL[pos + 1] * alpha);
            const float r = (inR != nullptr) ? (inR[pos] * invAlpha + inR[pos + 1] * alpha) : l;

            const float env = adsr.getNextSample();
            const float sl = l * lgain * env;
            const float sr = r * rgain * env;

            if (outR != nullptr)
            {
                *outL++ += sl;
                *outR++ += sr;
            }
            else
            {
                *outL++ += (sl + sr) * 0.5f;
            }

            sourceSamplePosition += pitchRatio;

            if (sourceSamplePosition > playingSound->length)
            {
                stopNote(0.0f, false);
                break;
            }
        }
    }

private:
    SimpleSamplerSound* playingSound = nullptr;
    double basePitchRatio = 0.0;
    double pitchRatio = 0.0;
    double sourceSamplePosition = 0.0;
    float lgain = 0.0f, rgain = 0.0f;
    juce::ADSR adsr;
    static constexpr double pitchBendRangeSemis = 12.0;
};

SamplerAudioProcessor::SamplerAudioProcessor() :
    AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
    apvts(*this, nullptr, "Parameters", createParameterLayout())
{
    for (int i = 0; i < maxVoices; ++i)
        sampler.addVoice(new SimpleSamplerVoice());

    loadSamples();
    apvts.addParameterListener("soundPackIndex", this);
    syncSoundPackFromParameter();
}

SamplerAudioProcessor::~SamplerAudioProcessor()
{
    apvts.removeParameterListener("soundPackIndex", this);
}

bool SamplerAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void SamplerAudioProcessor::prepareToPlay(double newSampleRate, int maximumBlockSize)
{
    sampler.setCurrentPlaybackSampleRate(newSampleRate);

    juce::dsp::ProcessSpec spec;
    spec.sampleRate = newSampleRate;
    spec.maximumBlockSize = (juce::uint32) maximumBlockSize;
    spec.numChannels = (juce::uint32) getTotalNumOutputChannels();

    reverb.reset();
    reverb.prepare(spec);

    delayLine.reset();
    delayLine.prepare(spec);
    delayLine.setMaximumDelayInSamples((int) (newSampleRate * 1.0)); // 1s max
    lastDelayTimeMs = 250.0f;
}

void SamplerAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;
    clearUnusedOutputChannels(buffer);
    buffer.clear();

    keyboardState.processNextMidiBuffer(midiMessages, 0, buffer.getNumSamples(), true);

    // --- Map common MIDI CCs to parameters (Minilab3-friendly) ---
    // CC7  -> Master volume
    // CC91 -> Reverb send (mix)
    // CC94 -> Delay send (mix)
    // CC74 -> Transpose (mapped -24..+24)
    // CC2  -> Pitch bend fallback (-1..+1) if device sends CC instead of pitch wheel
    for (const auto meta : midiMessages)
    {
        const auto& m = meta.getMessage();
        if (! m.isController())
            continue;

        const int cc = m.getControllerNumber();
        const float v01 = juce::jlimit(0.0f, 1.0f, (float) m.getControllerValue() / 127.0f);

        auto setParam01 = [&](const char* id, float norm01)
        {
            if (auto* p = apvts.getParameter(id))
                p->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, norm01));
        };

        if (cc == 7)   setParam01("masterGain", v01);
        if (cc == 91)  setParam01("reverbMix", v01);
        if (cc == 94)  setParam01("delayMix", v01);

        if (cc == 74)
        {
            // -24..+24 mapped into parameter normalised 0..1
            const float semis = (v01 * 48.0f) - 24.0f;
            const float norm01 = (semis + 24.0f) / 48.0f;
            setParam01("transposeSemis", norm01);
        }

        if (cc == 2)
        {
            // CC2 as pitch-bend fallback: 0..1 -> -1..+1 -> 0..1
            setParam01("pitchBend", v01);
        }
    }

    // Coarse transpose (voice up-down) for note events (affects new notes).
    {
        const int semis = (int) std::lround(apvts.getRawParameterValue("transposeSemis")->load());
        if (semis != 0)
        {
            juce::MidiBuffer shifted;
            for (const auto meta : midiMessages)
            {
                auto m = meta.getMessage();
                if (m.isNoteOnOrOff())
                {
                    const int newNote = juce::jlimit(0, 127, m.getNoteNumber() + semis);
                    m.setNoteNumber(newNote);
                }
                shifted.addEvent(m, meta.samplePosition);
            }
            midiMessages.swapWith(shifted);
        }
    }

    // --- Real-time Pitch Bend + Mod Wheel injection (only if not already present) ---
    bool hasPitchWheel = false;
    bool hasModWheel = false;
    for (const auto meta : midiMessages)
    {
        const auto& m = meta.getMessage();
        if (m.isPitchWheel())
        {
            hasPitchWheel = true;

            // Keep UI/parameter in sync with incoming hardware pitch wheel.
            // MIDI wheel: 0..16383 (8192 center) -> bendNorm -1..+1 -> parameter normalised 0..1.
            const int wheel = m.getPitchWheelValue();
            const float bendNorm = (float) (wheel - 8192) / 8192.0f;
            const float paramNorm01 = juce::jlimit(0.0f, 1.0f, bendNorm * 0.5f + 0.5f);
            if (auto* p = apvts.getParameter("pitchBend"))
                p->setValueNotifyingHost(paramNorm01);
        }
        if (m.isController() && m.getControllerNumber() == 1) hasModWheel = true;
        if (hasPitchWheel && hasModWheel) break;
    }

    // Pitch Bend parameter: -1..+1 mapped to 0..16383 (8192 center)
    if (!hasPitchWheel)
    {
        const float bendNorm = apvts.getRawParameterValue("pitchBend")->load(); // -1..+1
        const int wheel = juce::jlimit(0, 16383, (int)std::lround((bendNorm * 0.5f + 0.5f) * 16383.0f));
        if (wheel != lastPitchWheelValue)
        {
            midiMessages.addEvent(juce::MidiMessage::pitchWheel(1, wheel), 0);
            lastPitchWheelValue = wheel;
        }
    }

    // Mod Wheel parameter: 0..1 mapped to 0..127
    if (!hasModWheel)
    {
        const float modNorm = apvts.getRawParameterValue("modWheel")->load();
        const int modVal = juce::jlimit(0, 127, (int)std::lround(modNorm * 127.0f));
        if (modVal != lastModWheelValue)
        {
            midiMessages.addEvent(juce::MidiMessage::controllerEvent(1, 1, modVal), 0);
            lastModWheelValue = modVal;
        }
    }

    sampler.renderNextBlock(buffer, midiMessages, 0, buffer.getNumSamples());

    // --- Delay + Reverb ---
    const float delayMix = apvts.getRawParameterValue("delayMix")->load();
    const float delayTimeMs = apvts.getRawParameterValue("delayTimeMs")->load();
    const float reverbMix = apvts.getRawParameterValue("reverbMix")->load();

    const double sr = getSampleRate() > 0.0 ? getSampleRate() : 44100.0;
    if (std::abs(delayTimeMs - lastDelayTimeMs) > 0.5f)
    {
        const float delaySamples = (float) (sr * (delayTimeMs / 1000.0f));
        delayLine.setDelay(delaySamples);
        lastDelayTimeMs = delayTimeMs;
    }

    if (delayMix > 0.0001f)
    {
        for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
        {
            auto* data = buffer.getWritePointer(ch);
            for (int i = 0; i < buffer.getNumSamples(); ++i)
            {
                const float in = data[i];
                const float delayed = delayLine.popSample(ch);
                delayLine.pushSample(ch, in + delayed * delayFeedback);
                data[i] = in * (1.0f - delayMix) + delayed * delayMix;
            }
        }
    }

    reverbParams.wetLevel = reverbMix;
    reverbParams.dryLevel = 1.0f - reverbMix;
    reverbParams.roomSize = 0.55f;
    reverbParams.damping = 0.4f;
    reverbParams.width = 1.0f;
    reverb.setParameters(reverbParams);
    juce::dsp::AudioBlock<float> block(buffer);
    juce::dsp::ProcessContextReplacing<float> ctx(block);
    reverb.process(ctx);

    auto gain = apvts.getRawParameterValue("masterGain")->load();
    buffer.applyGain(gain);
}

void SamplerAudioProcessor::clearUnusedOutputChannels(juce::AudioBuffer<float>& buffer) const
{
    for (auto i = getTotalNumInputChannels(); i < getTotalNumOutputChannels(); ++i)
        buffer.clear(i, 0, buffer.getNumSamples());
}

void SamplerAudioProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    copyXmlToBinary(*apvts.copyState().createXml(), destData);
}

void SamplerAudioProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xml(getXmlFromBinary(data, sizeInBytes));
    if (xml.get() != nullptr && xml->hasTagName(apvts.state.getType()))
    {
        apvts.replaceState(juce::ValueTree::fromXml(*xml));
        syncSoundPackFromParameter();
    }
}

juce::AudioProcessorEditor* SamplerAudioProcessor::createEditor()
{
    return new SamplerAudioProcessorEditor(*this);
}

juce::AudioProcessorValueTreeState::ParameterLayout SamplerAudioProcessor::createParameterLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"masterGain", 1}, "Master Gain",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.8f));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"pitchBend", 1}, "Pitch Bend",
        juce::NormalisableRange<float>(-1.0f, 1.0f, 0.001f), 0.0f));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"modWheel", 1}, "Mod Wheel",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.0f));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"reverbMix", 1}, "Reverb Mix",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.25f));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"delayMix", 1}, "Delay Mix",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.0f));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"delayTimeMs", 1}, "Delay Time (ms)",
        juce::NormalisableRange<float>(1.0f, 800.0f, 1.0f), 250.0f));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"transposeSemis", 1}, "Transpose (Semis)",
        juce::NormalisableRange<float>(-24.0f, 24.0f, 1.0f), 0.0f));

    layout.add(std::make_unique<juce::AudioParameterInt>(
        juce::ParameterID{"soundPackIndex", 1}, "Sound Pack",
        0, 9, 0));

    return layout;
}

void SamplerAudioProcessor::parameterChanged(const juce::String& parameterID, float newValue)
{
    juce::ignoreUnused(newValue);
    if (parameterID != "soundPackIndex")
        return;
    if (auto* p = dynamic_cast<juce::AudioParameterInt*>(apvts.getParameter("soundPackIndex")))
        loadSoundPack(p->get());
}

void SamplerAudioProcessor::syncSoundPackFromParameter()
{
    if (auto* p = dynamic_cast<juce::AudioParameterInt*>(apvts.getParameter("soundPackIndex")))
        loadSoundPack(p->get());
}

void SamplerAudioProcessor::requestSoundPack(int packIndex)
{
    packIndex = juce::jlimit(0, 9, packIndex);
    if (auto* p = dynamic_cast<juce::AudioParameterInt*>(apvts.getParameter("soundPackIndex")))
    {
        p->beginChangeGesture();
        *p = packIndex;
        p->endChangeGesture();
    }
}

int SamplerAudioProcessor::getActiveVoiceCount() const
{
    int count = 0;
    for (int i = 0; i < sampler.getNumVoices(); ++i)
        if (sampler.getVoice(i)->isVoiceActive())
            ++count;
    return count;
}

const char* SamplerAudioProcessor::getUdTypeName(int udType)
{
    static const char* names[] = {
        "Clean Ud", "Geleneksel Ud", "Hard Ud",
        "Soft Ud", "Trimolo Ud", "Turk Ud"
    };
    if (udType >= 0 && udType < numUdTypes) return names[udType];
    return "Ud";
}

void SamplerAudioProcessor::loadSamples() { loadOykumSounds(); }

// =========================================================================
// Oykum / Default / Kanun loaders (unchanged from before)
// =========================================================================

void SamplerAudioProcessor::loadOykumSounds()
{
    struct S { const char* data; size_t size; int note; };
    S samples[] = {
        {BinaryData::oykum_c5_wav, BinaryData::oykum_c5_wavSize, 60},
        {BinaryData::oykum_d5_wav, BinaryData::oykum_d5_wavSize, 62},
        {BinaryData::oykum_e5_wav, BinaryData::oykum_e5_wavSize, 64},
        {BinaryData::oykum_f5_wav, BinaryData::oykum_f5_wavSize, 65},
        {BinaryData::oykum_g5_wav, BinaryData::oykum_g5_wavSize, 67},
        {BinaryData::oykum_a5_wav, BinaryData::oykum_a5_wavSize, 69},
        {BinaryData::oykum_b5_wav, BinaryData::oykum_b5_wavSize, 71},
        {BinaryData::oykum_c6_wav, BinaryData::oykum_c6_wavSize, 72}
    };
    juce::AudioFormatManager fm; fm.registerBasicFormats();
    for (const auto& s : samples)
    {
        auto is = std::make_unique<juce::MemoryInputStream>(s.data, s.size, false);
        auto r = std::unique_ptr<juce::AudioFormatReader>(fm.createReaderFor(std::move(is)));
        if (r) { juce::BigInteger n; n.setRange(s.note,1,true);
            sampler.addSound(new SimpleSamplerSound("Oykum",*r,n,s.note,0.01,0.1,10.0));
            playableNotes.setBit(s.note, true); }
    }
}

void SamplerAudioProcessor::loadDefaultSounds()
{
    struct S { const char* data; size_t size; int note; };
    S samples[] = {
        {BinaryData::default_c5_wav, BinaryData::default_c5_wavSize, 60},
        {BinaryData::default_d5_wav, BinaryData::default_d5_wavSize, 62},
        {BinaryData::default_e5_wav, BinaryData::default_e5_wavSize, 64},
        {BinaryData::default_f5_wav, BinaryData::default_f5_wavSize, 65},
        {BinaryData::default_g5_wav, BinaryData::default_g5_wavSize, 67},
        {BinaryData::default_a5_wav, BinaryData::default_a5_wavSize, 69},
        {BinaryData::default_b5_wav, BinaryData::default_b5_wavSize, 71},
        {BinaryData::default_c6_wav, BinaryData::default_c6_wavSize, 72}
    };
    juce::AudioFormatManager fm; fm.registerBasicFormats();
    for (const auto& s : samples)
    {
        auto is = std::make_unique<juce::MemoryInputStream>(s.data, s.size, false);
        auto r = std::unique_ptr<juce::AudioFormatReader>(fm.createReaderFor(std::move(is)));
        if (r) { juce::BigInteger n; n.setRange(s.note,1,true);
            sampler.addSound(new SimpleSamplerSound("Default",*r,n,s.note,0.01,0.1,10.0));
            playableNotes.setBit(s.note, true); }
    }
}

void SamplerAudioProcessor::loadKanunSounds()
{
    // Embedded names come from JuceBinaryData (kanun_*.wav). Duplicate stems get _wav / _wav2;
    // order matches the pack from Desktop (sharp before natural where both exist).
    struct Entry { const char* resourceName; int midi; };
    static const Entry entries[] = {
        { "kanun_a2_wav", 46 },   { "kanun_a2_wav2", 45 },
        { "kanun_a3_wav", 58 },   { "kanun_a3_wav2", 57 },
        { "kanun_a4_wav", 70 },   { "kanun_a4_wav2", 69 },
        { "kanun_a5_wav", 82 },   { "kanun_a5_wav2", 81 },
        { "kanun_b2_wav", 47 },
        { "kanun_b3_wav", 59 },
        { "kanun_b4_wav", 71 },
        { "kanun_b5_wav", 83 },
        { "kanun_c3_wav", 49 },   { "kanun_c3_wav2", 48 },
        { "kanun_c4_wav", 61 },   { "kanun_c4_wav2", 60 },
        { "kanun_c5_wav", 73 },   { "kanun_c5_wav2", 72 },
        { "kanun_c6_wav", 84 },
        { "kanun_d3_wav", 51 },   { "kanun_d3_wav2", 50 },
        { "kanun_d4_wav", 63 },   { "kanun_d4_wav2", 62 },
        { "kanun_d5_wav", 75 },   { "kanun_d5_wav2", 74 },
        { "kanun_e3_wav", 52 },
        { "kanun_e4_wav", 64 },
        { "kanun_e5_wav", 76 },
        { "kanun_f3_wav", 54 },   { "kanun_f3_wav2", 53 },
        { "kanun_f4_wav", 66 },   { "kanun_f4_wav2", 65 },
        { "kanun_f5_wav", 78 },   { "kanun_f5_wav2", 77 },
        { "kanun_g3_wav", 56 },   { "kanun_g3_wav2", 55 },
        { "kanun_g4_wav", 68 },   { "kanun_g4_wav2", 67 },
        { "kanun_g5_wav", 80 },   { "kanun_g5_wav2", 79 },
    };

    juce::AudioFormatManager fm;
    fm.registerBasicFormats();

    for (const auto& e : entries)
    {
        int dataSize = 0;
        const char* data = KanunBinaryData::getNamedResource(e.resourceName, dataSize);
        if (data == nullptr || dataSize <= 0)
            continue;

        auto is = std::make_unique<juce::MemoryInputStream>(data, (size_t) dataSize, false);
        auto r = std::unique_ptr<juce::AudioFormatReader>(fm.createReaderFor(std::move(is)));
        if (r)
        {
            juce::BigInteger n;
            n.setRange(e.midi, 1, true);
            sampler.addSound(new SimpleSamplerSound("Kanun", *r, n, e.midi, 0.01, 0.5, 10.0));
            playableNotes.setBit(e.midi, true);
        }
    }
}

// =========================================================================
// Ud loader — runtime lookup via UdBinaryData::getNamedResource
// =========================================================================

void SamplerAudioProcessor::loadUdSounds(int udType)
{
    static const char* prefixes[] = {
        "ud_clean_", "ud_geleneksel_", "ud_hard_", "ud_soft_", "ud_trimolo_", "ud_turk_"
    };
    if (udType < 0 || udType >= numUdTypes) return;

    struct NoteMap { const char* suffix; int midi; };
    static const NoteMap allNotes[] = {
        {"c1",24},{"c1sharp",25},{"d1",26},{"d1sharp",27},{"e1",28},
        {"f1",29},{"f1sharp",30},{"g1",31},{"g1sharp",32},
        {"a1",33},{"a1sharp",34},{"b1",35},
        {"c2",36},{"c2sharp",37},{"d2",38},{"d2sharp",39},{"e2",40},
        {"f2",41},{"f2sharp",42},{"g2",43},{"g2sharp",44},
        {"a2",45},{"a2sharp",46},{"b2",47},
        {"c3",48},{"c3sharp",49},{"d3",50},{"d3sharp",51},{"e3",52},
        {"f3",53},{"f3sharp",54},{"g3",55},{"g3sharp",56},
        {"a3",57},{"a3sharp",58},{"b3",59},
        {"c4",60},{"c4sharp",61},{"d4",62},{"d4sharp",63},{"e4",64},
        {"f4",65},{"f4sharp",66},{"g4",67},{"g4sharp",68},
        {"a4",69},{"a4sharp",70},{"b4",71},
        {"c5",72},{"c5sharp",73},{"d5",74},{"d5sharp",75},{"e5",76},
        {"f5",77},{"f5sharp",78},{"g5",79},{"g5sharp",80},
        {"a5",81},{"a5sharp",82},{"b5",83},
        {"c6",84},{"c6sharp",85},{"d6",86},{"d6sharp",87},{"e6",88},
        {"f6",89},{"f6sharp",90},{"g6",91},{"g6sharp",92}
    };

    juce::AudioFormatManager fm;
    fm.registerBasicFormats();

    for (const auto& note : allNotes)
    {
        juce::String resName = juce::String(prefixes[udType]) + note.suffix + "_wav";
        int dataSize = 0;
        const char* data = UdBinaryData::getNamedResource(resName.toRawUTF8(), dataSize);

        if (data != nullptr && dataSize > 0)
        {
            auto is = std::make_unique<juce::MemoryInputStream>(data, (size_t)dataSize, false);
            auto reader = std::unique_ptr<juce::AudioFormatReader>(fm.createReaderFor(std::move(is)));
            if (reader)
            {
                juce::BigInteger nr;
                nr.setRange(note.midi, 1, true);
                sampler.addSound(new SimpleSamplerSound(
                    "Ud Sample", *reader, nr, note.midi, 0.01, 0.3, 10.0));
                playableNotes.setBit(note.midi, true);
            }
        }
    }
}

void SamplerAudioProcessor::loadPercussionSounds()
{
    // Turkish percussion set mapped contiguously from C2 (36):
    // kicks -> snares -> trimolos -> hats, with no note gaps.
    static const char* stems[] = {
        "turk_arabesk_darbuka_hat","turk_arabesk_darbuka_hat2","turk_arabesk_darbuka_hat3","turk_arabesk_darbuka_kick","turk_arabesk_darbuka_snare","turk_arabesk_darbuka_trimolo","turk_arabesk_darbuka_trimolo2",
        "turk_bendir_hat","turk_bendir_hat2","turk_bendir_kick","turk_bendir_snare","turk_bendir_trimolo",
        "turk_darbuka_hat","turk_darbuka_hat2","turk_darbuka_hat3","turk_darbuka_kick","turk_darbuka_snare","turk_darbuka_trimolo","turk_darbuka_trimolo2",
        "turk_deep_darbuka_hat","turk_deep_darbuka_hat2","turk_deep_darbuka_hat3","turk_deep_darbuka_kick","turk_deep_darbuka_snare","turk_deep_darbuka_trimolo","turk_deep_darbuka_trimolo2",
        "turk_istanbul_darbuka_hat","turk_istanbul_darbuka_hat2","turk_istanbul_darbuka_kick","turk_istanbul_darbuka_trimolo","turk_istanbul_darbuka_trimolo2",
        "turk_klasik_darbuka_hat","turk_klasik_darbuka_hat2","turk_klasik_darbuka_hat3","turk_klasik_darbuka_kick","turk_klasik_darbuka_snare","turk_klasik_darbuka_trimolo","turk_klasik_darbuka_trimolo2",
        "turk_perkusyon_grup_kick","turk_perkusyon_grup_snare","turk_perkusyon_grup_snare2",
        "turk_tef_hat","turk_tef_hat2","turk_tef_hat3","turk_tef_kick","turk_tef_snare","turk_tef_trimolo","turk_tef_trimolo2"
    };

    juce::AudioFormatManager fm;
    fm.registerBasicFormats();

    std::vector<juce::String> kicks, snares, trimolos, hats;

    for (auto* stem : stems)
    {
        juce::String stemName(stem);
        juce::String resName = stemName + "_wav";
        int dataSize = 0;
        const char* data = PercBinaryData::getNamedResource(resName.toRawUTF8(), dataSize);
        if (data == nullptr || dataSize <= 0)
            continue;

        if (stemName.contains("kick"))       kicks.push_back(stemName);
        else if (stemName.contains("snare")) snares.push_back(stemName);
        else if (stemName.contains("trimolo")) trimolos.push_back(stemName);
        else if (stemName.contains("hat"))   hats.push_back(stemName);
    }

    std::vector<juce::String> ordered;
    ordered.reserve(kicks.size() + snares.size() + trimolos.size() + hats.size());
    for (const auto& s : kicks)    ordered.push_back(s);
    for (const auto& s : snares)   ordered.push_back(s);
    for (const auto& s : trimolos) ordered.push_back(s);
    for (const auto& s : hats)     ordered.push_back(s);

    int midiNote = 36; // C2
    for (const auto& stemName : ordered)
    {
        const juce::String resName = stemName + "_wav";
        int dataSize = 0;
        const char* data = PercBinaryData::getNamedResource(resName.toRawUTF8(), dataSize);
        if (data == nullptr || dataSize <= 0)
            continue;

        auto is = std::make_unique<juce::MemoryInputStream>(data, (size_t) dataSize, false);
        auto reader = std::unique_ptr<juce::AudioFormatReader>(fm.createReaderFor(std::move(is)));
        if (!reader)
            continue;

        juce::BigInteger nr;
        nr.setRange(midiNote, 1, true);
        sampler.addSound(new SimpleSamplerSound("Perc", *reader, nr, midiNote, 0.001, 0.05, 8.0));
        playableNotes.setBit(midiNote, true);
        ++midiNote;
    }
}

// =========================================================================

void SamplerAudioProcessor::loadSoundPack(int packIndex)
{
    if (packIndex == currentSoundPack)
        return;

    currentSoundPack = packIndex;
    sampler.clearSounds();
    playableNotes.clear();

    switch (packIndex)
    {
        case 0: loadOykumSounds();   break;
        case 1: loadDefaultSounds(); break;
        case 2: loadKanunSounds();   break;
        case 9: loadPercussionSounds(); break;
        default:
            if (packIndex >= 3 && packIndex < 3 + numUdTypes)
                loadUdSounds(packIndex - 3);
            break;
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new SamplerAudioProcessor();
}
