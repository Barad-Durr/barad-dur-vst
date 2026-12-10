#pragma once

#include <array>
#include <atomic>
#include <vector>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>

// Simple circular delay line with linear interpolation.
// read(d) returns the sample that was pushed d samples ago (d >= 1).
struct DelayBuf
{
    std::vector<float> data;
    int w = 0;

    void prepare(int size)
    {
        data.assign((size_t) juce::jmax(8, size), 0.0f);
        w = 0;
    }

    void push(float x)
    {
        data[(size_t) w] = x;
        w = (w + 1) % (int) data.size();
    }

    float read(float d) const
    {
        const int size = (int) data.size();
        d = juce::jlimit(1.0f, (float) (size - 2), d);
        float p = (float) w - d;
        while (p < 0.0f) p += (float) size;
        const int i0 = (int) p;
        const float f = p - (float) i0;
        const int i1 = (i0 + 1) % size;
        return data[(size_t) i0] * (1.0f - f) + data[(size_t) i1] * f;
    }
};

class MangleProcessor : public juce::AudioProcessor
{
public:
    enum { Bit, Flg, Gho, Und, Rev, Dst, Dly, Spd, Pan, Mix, NumFloat };

    static constexpr const char* ids[NumFloat] = {
        "bitcrush", "flanger", "ghost", "underwater", "reverb",
        "distortion", "delay", "speed", "pan", "mix"
    };

    MangleProcessor();
    ~MangleProcessor() override = default;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Barad-Dur"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 4.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    juce::AudioProcessorValueTreeState apvts;

    // output peak levels (written by the audio thread, read by the meter in the editor)
    std::atomic<float> outLevel[2] { { 0.0f }, { 0.0f } };

private:
    double sr = 44100.0;

    std::array<std::atomic<float>*, NumFloat> raw {};
    std::atomic<float>* heliRaw = nullptr;
    std::atomic<float>* stutRaw = nullptr;
    std::array<juce::SmoothedValue<float>, NumFloat> sm;

    DelayBuf flgBuf[2], ghoPre[2], dlyBuf[2];
    float ghoLP[2] = { 0.0f, 0.0f };

    float held[2] = { 0.0f, 0.0f };
    int crushCount = 0;

    std::vector<float> stutBuf[2];
    int stutPos = 0, stutLen = 1;
    bool stutRec = false, stutWasOn = false;

    float helPhase = 0.0f, panPhase = 0.0f, uwPhase = 0.0f, flgPhase = 0.0f;
    float env = 0.0f, relCoef = 0.999f;

    juce::dsp::StateVariableTPTFilter<float> uwFilter;
    juce::Reverb reverb, ghoReverb;

    juce::AudioBuffer<float> dryBuf, revBuf, ghoBuf;
    std::vector<float> duck, revGain, mixGain, ghoGain;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MangleProcessor)
};
