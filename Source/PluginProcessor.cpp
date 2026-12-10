#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
    constexpr float kTwoPi = juce::MathConstants<float>::twoPi;

    inline void advance(float& phase, float inc)
    {
        phase += inc;
        if (phase >= 1.0f)
            phase -= std::floor(phase);
    }
}

juce::AudioProcessorValueTreeState::ParameterLayout MangleProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    const char* names[NumFloat] = {
        "Bitcrush", "Flanger", "Ghost", "Underwater", "Reverb",
        "Distortion", "Delay", "Speed", "Pan", "Mix"
    };
    const float defaults[NumFloat] = { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.5f, 0.0f, 1.0f };

    for (int i = 0; i < NumFloat; ++i)
        layout.add(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID { ids[i], 1 }, names[i],
            juce::NormalisableRange<float>(0.0f, 1.0f, 0.001f), defaults[i]));

    layout.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID { "helicopter", 1 }, "Helicopter", false));
    layout.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID { "stutter", 1 }, "Stutter", false));

    return layout;
}

MangleProcessor::MangleProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "STATE", createLayout())
{
    for (int i = 0; i < NumFloat; ++i)
        raw[(size_t) i] = apvts.getRawParameterValue(ids[i]);

    heliRaw = apvts.getRawParameterValue("helicopter");
    stutRaw = apvts.getRawParameterValue("stutter");
}

bool MangleProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    return layouts.getMainInputChannelSet() == juce::AudioChannelSet::stereo()
        && layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void MangleProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    sr = sampleRate;

    for (int ch = 0; ch < 2; ++ch)
    {
        flgBuf[ch].prepare((int) (sr * 0.02) + 8);
        ghoPre[ch].prepare((int) (sr * 0.2) + 8);
        dlyBuf[ch].prepare((int) (sr * 1.5) + 8);
        stutBuf[ch].assign((size_t) sr, 0.0f);
        ghoLP[ch] = 0.0f;
        held[ch] = 0.0f;
    }

    crushCount = 0;
    stutPos = 0;
    stutLen = 1;
    stutRec = false;
    stutWasOn = false;
    env = 0.0f;
    relCoef = std::exp(-1.0f / (0.25f * (float) sr));

    juce::dsp::ProcessSpec spec { sampleRate, (juce::uint32) samplesPerBlock, 2 };
    uwFilter.prepare(spec);
    uwFilter.setType(juce::dsp::StateVariableTPTFilterType::lowpass);
    uwFilter.setResonance(0.9f);
    uwFilter.reset();

    reverb.setSampleRate(sampleRate);
    juce::Reverb::Parameters rp;
    rp.roomSize = 0.82f;
    rp.damping = 0.45f;
    rp.wetLevel = 1.0f;
    rp.dryLevel = 0.0f;
    rp.width = 1.0f;
    rp.freezeMode = 0.0f;
    reverb.setParameters(rp);
    reverb.reset();

    // "Ghost": very long, dark reverb that blooms out of the words
    ghoReverb.setSampleRate(sampleRate);
    juce::Reverb::Parameters gp;
    gp.roomSize = 0.97f;
    gp.damping = 0.7f;
    gp.wetLevel = 1.0f;
    gp.dryLevel = 0.0f;
    gp.width = 1.0f;
    gp.freezeMode = 0.0f;
    ghoReverb.setParameters(gp);
    ghoReverb.reset();

    dryBuf.setSize(2, samplesPerBlock);
    revBuf.setSize(2, samplesPerBlock);
    ghoBuf.setSize(2, samplesPerBlock);
    duck.assign((size_t) samplesPerBlock, 1.0f);
    revGain.assign((size_t) samplesPerBlock, 0.0f);
    mixGain.assign((size_t) samplesPerBlock, 1.0f);
    ghoGain.assign((size_t) samplesPerBlock, 0.0f);

    for (int i = 0; i < NumFloat; ++i)
    {
        sm[(size_t) i].reset(sampleRate, 0.05);
        sm[(size_t) i].setCurrentAndTargetValue(raw[(size_t) i]->load());
    }
}

void MangleProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int n = buffer.getNumSamples();
    if (buffer.getNumChannels() < 2 || n == 0)
        return;

    if (dryBuf.getNumSamples() < n)
    {
        dryBuf.setSize(2, n, false, false, true);
        revBuf.setSize(2, n, false, false, true);
        ghoBuf.setSize(2, n, false, false, true);
    }
    if ((int) duck.size() < n)
    {
        duck.resize((size_t) n);
        revGain.resize((size_t) n);
        mixGain.resize((size_t) n);
        ghoGain.resize((size_t) n);
    }

    for (int ch = 0; ch < 2; ++ch)
        dryBuf.copyFrom(ch, 0, buffer, ch, 0, n);

    for (int i = 0; i < NumFloat; ++i)
        sm[(size_t) i].setTargetValue(raw[(size_t) i]->load());

    const bool heliOn = heliRaw->load() > 0.5f;
    const bool stutOn = stutRaw->load() > 0.5f;

    const float* dry[2] = { dryBuf.getReadPointer(0), dryBuf.getReadPointer(1) };
    float* io[2] = { buffer.getWritePointer(0), buffer.getWritePointer(1) };
    float* gb[2] = { ghoBuf.getWritePointer(0), ghoBuf.getWritePointer(1) };
    const float fs = (float) sr;

    for (int s = 0; s < n; ++s)
    {
        const float bit = sm[Bit].getNextValue();
        const float flg = sm[Flg].getNextValue();
        const float gho = sm[Gho].getNextValue();
        const float und = sm[Und].getNextValue();
        const float rev = sm[Rev].getNextValue();
        const float dst = sm[Dst].getNextValue();
        const float dly = sm[Dly].getNextValue();
        const float spd = sm[Spd].getNextValue();
        const float pan = sm[Pan].getNextValue();
        const float mix = sm[Mix].getNextValue();

        // Speed: 0.5 Hz .. 16 Hz, drives helicopter, stutter, pan and underwater wobble
        const float speedHz = 0.5f * std::pow(32.0f, spd);

        advance(helPhase, speedHz / fs);
        advance(panPhase, speedHz * 0.25f / fs);
        advance(uwPhase, (0.3f + speedHz * 0.1f) / fs);
        advance(flgPhase, 0.35f / fs);

        // envelope follower on the dry input, used to duck reverb and delay
        const float inLevel = juce::jmax(std::abs(dry[0][s]), std::abs(dry[1][s]));
        env = juce::jmax(inLevel, env * relCoef);
        const float duckGain = 1.0f - juce::jmin(1.0f, env * 4.0f) * 0.85f;
        duck[(size_t) s] = duckGain;
        revGain[(size_t) s] = rev * 0.35f * duckGain;
        // ghost tail is quiet while the word is sounding and swells out of it afterwards
        ghoGain[(size_t) s] = gho * 0.7f * duckGain;
        mixGain[(size_t) s] = mix;

        // underwater: low pass with slow wobble
        if (und > 0.001f)
        {
            float cutoff = 20000.0f * std::pow(0.02f, und);
            cutoff *= std::pow(2.0f, 0.6f * und * std::sin(kTwoPi * uwPhase));
            uwFilter.setCutoffFrequency(juce::jlimit(100.0f, 18000.0f, cutoff));
        }

        // bitcrush parameters
        const float bits = 16.0f - 13.0f * bit;
        const float levels = std::pow(2.0f, bits - 1.0f);
        const int crushFactor = 1 + (int) (bit * bit * 30.0f);
        if (crushCount >= crushFactor)
            crushCount = 0;

        // distortion parameters
        const float drive = 1.0f + 30.0f * dst * dst;
        const float distBlend = juce::jmin(1.0f, dst * 5.0f);
        const float distComp = 1.0f / (1.0f + dst * 2.0f);

        // pan gains (equal power)
        const float panPos = pan * std::sin(kTwoPi * panPhase);
        const float panAngle = (panPos + 1.0f) * juce::MathConstants<float>::pi * 0.25f;
        const float panGain[2] = { std::cos(panAngle) * 1.41421356f, std::sin(panAngle) * 1.41421356f };

        // stutter slice length
        const int sliceLen = juce::jlimit(64, (int) sr - 1, (int) (fs / (speedHz * 2.0f)));
        if (stutOn && !stutWasOn)
        {
            stutPos = 0;
            stutLen = sliceLen;
            stutRec = true;
        }
        stutWasOn = stutOn;

        // helicopter gate
        const float heliShape = std::pow(0.5f + 0.5f * std::sin(kTwoPi * helPhase), 2.0f);
        const float heliGain = 0.1f + 0.9f * heliShape;

        for (int ch = 0; ch < 2; ++ch)
        {
            float v = dry[ch][s];

            // 1. bitcrush
            if (bit > 0.001f)
            {
                if (crushCount == 0)
                    held[ch] = std::round(v * levels) / levels;
                v = held[ch];
            }

            // 2. distortion
            if (dst > 0.001f)
            {
                const float d = std::tanh(v * drive) * distComp;
                v = v + (d - v) * distBlend;
            }

            // 3. underwater
            if (und > 0.001f)
                v = uwFilter.processSample(ch, v);

            // 4. flanger
            {
                const float lfo = 0.5f + 0.5f * std::sin(kTwoPi * (flgPhase + 0.25f * (float) ch));
                const float d = (0.0008f + 0.0035f * lfo) * fs;
                const float delayed = flgBuf[ch].read(d);
                flgBuf[ch].push(v + delayed * 0.6f * flg);
                v = (v + delayed * flg * 0.9f) / (1.0f + 0.45f * flg);
            }

            // 5. ghost send: darkened signal with 60 ms pre-delay goes into a long reverb (added after the loop)
            {
                ghoLP[ch] += 0.2f * (v - ghoLP[ch]);
                gb[ch][s] = ghoPre[ch].read(0.06f * fs);
                ghoPre[ch].push(ghoLP[ch]);
            }

            // 6. helicopter
            if (heliOn)
                v *= heliGain;

            // 7. stutter
            if (stutOn)
            {
                if (stutRec)
                    stutBuf[ch][(size_t) stutPos] = v;
                else
                    v = stutBuf[ch][(size_t) stutPos];
            }

            // 8. pan
            if (pan > 0.001f)
                v *= panGain[ch];

            // 9. delay (ducked by the input)
            {
                const float delayed = dlyBuf[ch].read(0.34f * fs);
                dlyBuf[ch].push(v + delayed * 0.45f);
                v += delayed * dly * duckGain;
            }

            io[ch][s] = v;
        }

        // stutter and crush counters advance once per sample (after both channels)
        if (stutOn)
        {
            ++stutPos;
            if (stutPos >= stutLen)
            {
                stutPos = 0;
                stutRec = false;
            }
        }
        if (bit > 0.001f)
            crushCount = (crushCount + 1) % crushFactor;
    }

    // reverb (wet only), added with ducking
    for (int ch = 0; ch < 2; ++ch)
        revBuf.copyFrom(ch, 0, buffer, ch, 0, n);

    reverb.processStereo(revBuf.getWritePointer(0), revBuf.getWritePointer(1), n);
    ghoReverb.processStereo(gb[0], gb[1], n);

    for (int ch = 0; ch < 2; ++ch)
    {
        const float* r = revBuf.getReadPointer(ch);
        const float* g = ghoBuf.getReadPointer(ch);
        for (int s = 0; s < n; ++s)
        {
            const float wet = io[ch][s] + r[s] * revGain[(size_t) s] + g[s] * ghoGain[(size_t) s];
            const float m = mixGain[(size_t) s];
            io[ch][s] = dry[ch][s] * (1.0f - m) + wet * m;
        }

        const float peak = buffer.getMagnitude(ch, 0, n);
        outLevel[ch].store(juce::jmax(outLevel[ch].load(), peak));
    }
}

juce::AudioProcessorEditor* MangleProcessor::createEditor()
{
    return new MangleEditor(*this);
}

void MangleProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary(*xml, destData);
}

void MangleProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary(data, sizeInBytes))
        if (xml->hasTagName(apvts.state.getType()))
            apvts.replaceState(juce::ValueTree::fromXml(*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new MangleProcessor();
}
