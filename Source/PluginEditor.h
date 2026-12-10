#pragma once

#include <array>
#include <memory>
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"

// Dark steel + ember look of Barad-Dur: all custom drawing, no image files.
class BaradLookAndFeel : public juce::LookAndFeel_V4
{
public:
    void drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height,
                          float sliderPos, float startAngle, float endAngle,
                          juce::Slider&) override;
    void drawToggleButton(juce::Graphics& g, juce::ToggleButton& b,
                          bool highlighted, bool down) override;
};

// Two-column LED level meter fed from the processor's output peaks.
class LevelMeter : public juce::Component, private juce::Timer
{
public:
    explicit LevelMeter(MangleProcessor& p);
    ~LevelMeter() override;
    void paint(juce::Graphics&) override;

private:
    void timerCallback() override;

    MangleProcessor& proc;
    float level[2] = { 0.0f, 0.0f };
};

class MangleEditor : public juce::AudioProcessorEditor
{
public:
    explicit MangleEditor(MangleProcessor&);
    ~MangleEditor() override;

    void paint(juce::Graphics&) override;
    void resized() override;

private:
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;

    struct Knob
    {
        juce::Slider slider;
        std::unique_ptr<SliderAttachment> attachment;
    };

    void buildCache();

    MangleProcessor& mangle;
    BaradLookAndFeel lnf;

    std::array<Knob, 10> knobs;

    juce::ToggleButton helicopter { "HELICOPTER" }, stutter { "STUTTER" };
    std::unique_ptr<ButtonAttachment> heliAttachment, stutAttachment;

    LevelMeter meter;

    juce::Image cache;   // all the static artwork, drawn once at 2x

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MangleEditor)
};
