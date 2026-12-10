#include "PluginEditor.h"

namespace
{
    constexpr int kW = 760;
    constexpr int kH = 560;
    constexpr float kPi = juce::MathConstants<float>::pi;
    constexpr float kStartAngle = kPi * 1.2f;
    constexpr float kEndAngle = kPi * 2.8f;

    const juce::Colour kEmber = juce::Colour::fromRGB(255, 106, 26);
    const juce::Colour kHot = juce::Colour::fromRGB(255, 176, 80);
    const juce::Colour kSteelText = juce::Colour::fromRGB(150, 160, 172);
    const juce::Colour kBrass = juce::Colour::fromRGB(168, 134, 66);

    struct KnobSpec
    {
        const char* id;
        const char* label;
        int cx, cy;
        float ringR;   // radius of the LED ring; the knob itself is ringR / 1.5
    };

    const std::array<KnobSpec, 10> kSpecs = { {
        { "bitcrush",   "BITCRUSH",   82, 226, 40.5f },
        { "distortion", "DISTORTION", 199, 226, 40.5f },
        { "underwater", "UNDERWATER", 316, 226, 40.5f },
        { "ghost",      "GHOST",      444, 226, 40.5f },
        { "reverb",     "REVERB",     561, 226, 40.5f },
        { "delay",      "DELAY",      678, 226, 40.5f },
        { "flanger",    "FLANGER",    80, 430, 40.5f },
        { "pan",        "PAN",        184, 430, 40.5f },
        { "speed",      "SPEED",      288, 430, 40.5f },
        { "mix",        "MIX",        584, 430, 51.0f }
    } };

    juce::Font sansBold(float h)
    {
        return juce::Font(juce::FontOptions(h, juce::Font::bold));
    }

    // Text with extra letter spacing. Returns the arrangement positioned at (0, 0) baseline.
    juce::GlyphArrangement makeSpaced(const juce::Font& f, const juce::String& text, float spacing)
    {
        juce::GlyphArrangement ga;
        ga.addLineOfText(f, text, 0.0f, 0.0f);
        const int n = ga.getNumGlyphs();
        for (int i = 1; i < n; ++i)
            ga.moveRangeOfGlyphs(i, 1, spacing * (float) i, 0.0f);
        return ga;
    }

    float spacedWidth(juce::GlyphArrangement& ga)
    {
        const int n = ga.getNumGlyphs();
        if (n == 0)
            return 0.0f;
        return ga.getGlyph(n - 1).getRight() - ga.getGlyph(0).getLeft();
    }

    // Draws spaced text; the current colour/gradient of g is used.
    void drawSpaced(juce::Graphics& g, const juce::String& text, float x, float baseline,
                    const juce::Font& f, float spacing, bool centred)
    {
        auto ga = makeSpaced(f, text, spacing);
        if (ga.getNumGlyphs() == 0)
            return;
        const float w = spacedWidth(ga);
        const float ox = (centred ? x - w * 0.5f : x) - ga.getGlyph(0).getLeft();
        ga.draw(g, juce::AffineTransform::translation(ox, baseline));
    }

    float measureSpaced(const juce::String& text, const juce::Font& f, float spacing)
    {
        auto ga = makeSpaced(f, text, spacing);
        return spacedWidth(ga);
    }

    // Letters cut into metal: light edge below, dark edge above, paint on top.
    void engraved(juce::Graphics& g, const juce::String& text, float x, float baseline,
                  const juce::Font& f, float spacing, juce::Colour colour, bool centred)
    {
        g.setColour(juce::Colours::white.withAlpha(0.15f));
        drawSpaced(g, text, x, baseline + 1.0f, f, spacing, centred);
        g.setColour(juce::Colours::black.withAlpha(0.63f));
        drawSpaced(g, text, x, baseline - 0.5f, f, spacing, centred);
        g.setColour(colour);
        drawSpaced(g, text, x, baseline, f, spacing, centred);
    }

    void glowDot(juce::Graphics& g, juce::Point<float> p, float radius, juce::Colour c, float alpha)
    {
        juce::ColourGradient gr(c.withAlpha(alpha), p.x, p.y, c.withAlpha(0.0f), p.x + radius, p.y, true);
        g.setGradientFill(gr);
        g.fillEllipse(p.x - radius, p.y - radius, radius * 2.0f, radius * 2.0f);
    }

    void drawRivet(juce::Graphics& g, float cx, float cy, float r, bool brass)
    {
        g.setColour(juce::Colours::black.withAlpha(0.6f));
        g.fillEllipse(cx - r, cy - r + 1.2f, r * 2.0f, r * 2.0f);

        juce::ColourGradient body(brass ? juce::Colour::fromRGB(200, 158, 84) : juce::Colour::fromRGB(160, 166, 174),
                                  cx, cy - r,
                                  brass ? juce::Colour::fromRGB(80, 58, 28) : juce::Colour::fromRGB(48, 51, 56),
                                  cx, cy + r, false);
        g.setGradientFill(body);
        g.fillEllipse(cx - r, cy - r, r * 2.0f, r * 2.0f);
        g.setColour(juce::Colours::black.withAlpha(0.5f));
        g.drawEllipse(cx - r, cy - r, r * 2.0f, r * 2.0f, 0.6f);
    }

    void drawScrew(juce::Graphics& g, float cx, float cy, float angle)
    {
        drawRivet(g, cx, cy, 6.0f, false);
        const float dx = std::cos(angle) * 4.5f;
        const float dy = std::sin(angle) * 4.5f;
        g.setColour(juce::Colour::fromRGB(10, 11, 12));
        g.drawLine(cx - dx, cy - dy, cx + dx, cy + dy, 1.8f);
        g.setColour(juce::Colour::fromRGB(150, 156, 164));
        g.drawLine(cx - dx, cy - dy + 1.0f, cx + dx, cy + dy + 1.0f, 0.5f);
    }

    void drawPanel(juce::Graphics& g, float x, float y, float w, float h, const juce::String& title)
    {
        const juce::Rectangle<float> r(x, y, w, h);

        g.setColour(juce::Colours::white.withAlpha(0.04f));
        g.fillRoundedRectangle(r.translated(0.0f, 1.5f), 10.0f);
        g.setColour(juce::Colour::fromRGB(12, 14, 17));
        g.fillRoundedRectangle(r, 10.0f);

        // shadow cast by the raised edge at the top of the recess
        {
            juce::Graphics::ScopedSaveState ss(g);
            juce::Path clip;
            clip.addRoundedRectangle(r.getX(), r.getY(), r.getWidth(), r.getHeight(), 10.0f);
            g.reduceClipRegion(clip);
            juce::ColourGradient sh(juce::Colours::black.withAlpha(0.55f), x, y,
                                    juce::Colours::black.withAlpha(0.0f), x, y + 26.0f, false);
            g.setGradientFill(sh);
            g.fillRect(r);
        }

        g.setColour(juce::Colour::fromRGB(4, 5, 6));
        g.drawRoundedRectangle(r.expanded(1.5f), 11.0f, 1.5f);
        g.setColour(juce::Colour::fromRGB(76, 82, 90));
        g.drawLine(x + 10.0f, y - 2.5f, x + w - 10.0f, y - 2.5f, 1.0f);
        g.setColour(juce::Colour::fromRGB(66, 72, 80));
        g.drawLine(x - 2.5f, y + 10.0f, x - 2.5f, y + h - 10.0f, 1.0f);

        drawRivet(g, x + 8.0f, y + 8.0f, 2.6f, true);
        drawRivet(g, x + w - 8.0f, y + 8.0f, 2.6f, true);
        drawRivet(g, x + 8.0f, y + h - 8.0f, 2.6f, true);
        drawRivet(g, x + w - 8.0f, y + h - 8.0f, 2.6f, true);

        const auto font = sansBold(14.0f);
        engraved(g, title, x + 16.0f, y + 19.0f, font, 3.2f, kSteelText, false);
        const float tw = measureSpaced(title, font, 3.2f);
        const float lx0 = x + 16.0f + tw + 10.0f;
        const float lx1 = x + w - 16.0f;
        const float ly = y + 15.0f;
        g.setColour(juce::Colour::fromRGB(40, 44, 50));
        g.drawLine(lx0, ly, lx1, ly, 1.0f);
        g.setColour(juce::Colour::fromRGB(70, 76, 84));
        g.drawLine(lx0, ly + 1.2f, lx1, ly + 1.2f, 1.0f);
    }
}

//==============================================================================
void BaradLookAndFeel::drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height,
                                        float sliderPos, float startAngle, float endAngle,
                                        juce::Slider&)
{
    const float cx = (float) x + (float) width * 0.5f;
    const float cy = (float) y + (float) height * 0.5f;
    const float ringR = (float) juce::jmin(width, height) * 0.5f - 8.0f;
    const float R = ringR / 1.5f;

    auto pt = [&](float r, float a) { return juce::Point<float>(cx + r * std::sin(a), cy - r * std::cos(a)); };

    // LED ring
    const int dots = 21;
    for (int i = 0; i < dots; ++i)
    {
        const float t = (float) i / (float) (dots - 1);
        const auto p = pt(ringR, startAngle + t * (endAngle - startAngle));
        if (t <= sliderPos + 0.0001f)
        {
            glowDot(g, p, 5.5f, kEmber, 0.55f);
            g.setColour(kHot);
            g.fillEllipse(p.x - 1.7f, p.y - 1.7f, 3.4f, 3.4f);
        }
        else
        {
            g.setColour(juce::Colour::fromRGB(46, 50, 56));
            g.fillEllipse(p.x - 1.7f, p.y - 1.7f, 3.4f, 3.4f);
            g.setColour(juce::Colour::fromRGB(12, 13, 15));
            g.drawEllipse(p.x - 1.7f, p.y - 1.7f, 3.4f, 3.4f, 0.5f);
        }
    }

    // drop shadow
    {
        juce::Path circ;
        circ.addEllipse(cx - R, cy - R, R * 2.0f, R * 2.0f);
        juce::DropShadow(juce::Colours::black.withAlpha(0.8f), 7, juce::Point<int>(0, 4)).drawForPath(g, circ);
    }

    // bezel
    {
        juce::ColourGradient bez(juce::Colour::fromRGB(104, 108, 116), cx, cy - R,
                                 juce::Colour::fromRGB(20, 22, 25), cx, cy + R, false);
        g.setGradientFill(bez);
        g.fillEllipse(cx - R, cy - R, R * 2.0f, R * 2.0f);
    }

    // knurled edge
    for (int i = 0; i < 72; ++i)
    {
        const float a = (float) i / 72.0f * 2.0f * kPi;
        const auto p1 = pt(R * 0.86f, a);
        const auto p2 = pt(R * 0.985f, a);
        g.setColour((i % 2 == 0) ? juce::Colour::fromRGB(14, 15, 17) : juce::Colour::fromRGB(88, 94, 102));
        g.drawLine(p1.x, p1.y, p2.x, p2.y, 0.8f);
    }

    // machined face
    const float fr = R * 0.78f;
    {
        juce::ColourGradient face(juce::Colour::fromRGB(84, 88, 95), cx, cy,
                                  juce::Colour::fromRGB(34, 36, 40), cx + fr, cy, true);
        g.setGradientFill(face);
        g.fillEllipse(cx - fr, cy - fr, fr * 2.0f, fr * 2.0f);

        juce::Graphics::ScopedSaveState ss(g);
        juce::Path clip;
        clip.addEllipse(cx - fr, cy - fr, fr * 2.0f, fr * 2.0f);
        g.reduceClipRegion(clip);

        // soft "conic" light reflections: stacked wedges, narrower = brighter
        const float halfWidths[4] = { 0.60f, 0.40f, 0.24f, 0.11f };
        const juce::Rectangle<float> big(cx - fr * 1.2f, cy - fr * 1.2f, fr * 2.4f, fr * 2.4f);
        for (int side = 0; side < 2; ++side)
        {
            const float centre = 0.75f + (float) side * kPi;
            for (float hw : halfWidths)
            {
                juce::Path wedge;
                wedge.addPieSegment(big, centre - hw, centre + hw, 0.0f);
                g.setColour(juce::Colours::white.withAlpha(side == 0 ? 0.075f : 0.035f));
                g.fillPath(wedge);
            }
        }

        // fine concentric machining rings
        for (int j = 1; j <= 8; ++j)
        {
            const float rr = fr * (float) j / 9.0f;
            g.setColour((j % 2 == 0 ? juce::Colours::white : juce::Colours::black).withAlpha(0.05f));
            g.drawEllipse(cx - rr, cy - rr, rr * 2.0f, rr * 2.0f, 0.5f);
        }
    }

    g.setColour(juce::Colour::fromRGB(8, 9, 10));
    g.drawEllipse(cx - fr, cy - fr, fr * 2.0f, fr * 2.0f, 1.0f);
    g.setColour(kBrass);
    g.drawEllipse(cx - R * 0.8f, cy - R * 0.8f, R * 1.6f, R * 1.6f, 0.8f);

    // bevel highlight on the upper-left of the bezel
    {
        juce::Path arc;
        arc.addCentredArc(cx, cy, R - 0.6f, R - 0.6f, 0.0f, -1.4f, 0.2f, true);
        g.setColour(juce::Colour::fromRGB(190, 198, 208));
        g.strokePath(arc, juce::PathStrokeType(1.2f));
    }

    // pointer
    {
        const float ang = startAngle + sliderPos * (endAngle - startAngle);
        const auto p1 = pt(R * 0.28f, ang);
        const auto p2 = pt(R * 0.74f, ang);
        juce::Path line;
        line.startNewSubPath(p1);
        line.lineTo(p2);
        g.setColour(kEmber.withAlpha(0.35f));
        g.strokePath(line, juce::PathStrokeType(4.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour(kHot);
        g.strokePath(line, juce::PathStrokeType(2.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
}

void BaradLookAndFeel::drawToggleButton(juce::Graphics& g, juce::ToggleButton& b,
                                        bool highlighted, bool down)
{
    const auto body = b.getLocalBounds().toFloat().reduced(6.0f, 5.0f);
    const bool on = b.getToggleState();

    {
        juce::Path p;
        p.addRoundedRectangle(body, 6.0f);
        juce::DropShadow(juce::Colours::black.withAlpha(0.65f), 6, juce::Point<int>(0, 3)).drawForPath(g, p);
    }

    const float lift = down ? -10.0f : (highlighted ? 8.0f : 0.0f);
    juce::ColourGradient grad(juce::Colour::fromRGB((juce::uint8) (78 + lift), (juce::uint8) (80 + lift), (juce::uint8) (86 + lift)),
                              body.getX(), body.getY(),
                              juce::Colour::fromRGB(34, 36, 40), body.getX(), body.getBottom(), false);
    g.setGradientFill(grad);
    g.fillRoundedRectangle(body, 6.0f);
    g.setColour(juce::Colour::fromRGB(8, 9, 10));
    g.drawRoundedRectangle(body, 6.0f, 1.2f);
    g.setColour(juce::Colour::fromRGB(150, 156, 164));
    g.drawLine(body.getX() + 6.0f, body.getY() + 1.5f, body.getRight() - 6.0f, body.getY() + 1.5f, 0.6f);

    // LED
    const juce::Point<float> led(body.getX() + 16.0f, body.getCentreY());
    g.setColour(kBrass);
    g.drawEllipse(led.x - 6.4f, led.y - 6.4f, 12.8f, 12.8f, 1.0f);
    if (on)
    {
        glowDot(g, led, 11.0f, kEmber, 0.7f);
        g.setColour(kHot);
        g.fillEllipse(led.x - 4.0f, led.y - 4.0f, 8.0f, 8.0f);
    }
    else
    {
        g.setColour(juce::Colour::fromRGB(40, 22, 16));
        g.fillEllipse(led.x - 4.0f, led.y - 4.0f, 8.0f, 8.0f);
        g.setColour(juce::Colour::fromRGB(8, 8, 9));
        g.drawEllipse(led.x - 4.0f, led.y - 4.0f, 8.0f, 8.0f, 0.6f);
    }

    engraved(g, b.getButtonText(), body.getX() + 30.0f, body.getCentreY() + 4.8f, sansBold(14.0f), 0.9f,
             on ? juce::Colour::fromRGB(205, 212, 220) : kSteelText, false);
}

//==============================================================================
LevelMeter::LevelMeter(MangleProcessor& p) : proc(p)
{
    startTimerHz(30);
}

LevelMeter::~LevelMeter()
{
    stopTimer();
}

void LevelMeter::timerCallback()
{
    for (int ch = 0; ch < 2; ++ch)
    {
        const float v = proc.outLevel[ch].exchange(0.0f);
        level[ch] = juce::jmax(v, level[ch] * 0.86f);
    }
    repaint();
}

void LevelMeter::paint(juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    g.setColour(juce::Colour::fromRGB(10, 11, 13));
    g.fillRoundedRectangle(b, 4.0f);

    const int segs = 14;
    for (int ch = 0; ch < 2; ++ch)
    {
        const float db = juce::Decibels::gainToDecibels(level[ch], -60.0f);
        const int lit = juce::jlimit(0, segs, (int) std::floor((db + 45.0f) / 3.0f));
        const float x = 8.0f + (float) ch * 22.0f;

        for (int i = 0; i < segs; ++i)
        {
            const float y = 4.0f + (float) (segs - 1 - i) * 8.6f;
            const juce::Rectangle<float> r(x, y, 14.0f, 5.8f);
            if (i < lit)
            {
                const auto c = (i >= 12) ? juce::Colour::fromRGB(255, 70, 50) : (i >= 9 ? kHot : kEmber);
                g.setColour(c.withAlpha(0.28f));
                g.fillRect(r.expanded(2.0f, 1.5f));
                g.setColour(c);
                g.fillRect(r);
            }
            else
            {
                g.setColour(juce::Colour::fromRGB(32, 20, 16));
                g.fillRect(r);
            }
        }
    }

    // glass gloss
    juce::Path gloss;
    gloss.addTriangle(0.0f, 0.0f, b.getWidth(), 0.0f, 0.0f, b.getHeight() * 0.7f);
    g.setColour(juce::Colours::white.withAlpha(0.07f));
    g.fillPath(gloss);

    g.setColour(juce::Colour::fromRGB(70, 76, 84));
    g.drawRoundedRectangle(b.reduced(0.5f), 4.0f, 1.0f);
}

//==============================================================================
MangleEditor::MangleEditor(MangleProcessor& p)
    : AudioProcessorEditor(&p), mangle(p), meter(p)
{
    setLookAndFeel(&lnf);

    for (size_t i = 0; i < kSpecs.size(); ++i)
    {
        auto& k = knobs[i];
        k.slider.setSliderStyle(juce::Slider::RotaryVerticalDrag);
        k.slider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        k.slider.setRotaryParameters(kStartAngle, kEndAngle, true);
        addAndMakeVisible(k.slider);
        k.attachment = std::make_unique<SliderAttachment>(mangle.apvts, kSpecs[i].id, k.slider);
    }

    addAndMakeVisible(helicopter);
    addAndMakeVisible(stutter);
    heliAttachment = std::make_unique<ButtonAttachment>(mangle.apvts, "helicopter", helicopter);
    stutAttachment = std::make_unique<ButtonAttachment>(mangle.apvts, "stutter", stutter);

    addAndMakeVisible(meter);

    buildCache();
    setSize(kW, kH);
}

MangleEditor::~MangleEditor()
{
    setLookAndFeel(nullptr);
}

void MangleEditor::buildCache()
{
    const int sc = 2;
    const int pw = kW * sc;
    const int ph = kH * sc;
    cache = juce::Image(juce::Image::RGB, pw, ph, true);

    // ---- brushed dark steel, written pixel by pixel ----
    {
        juce::Image::BitmapData bd(cache, juce::Image::BitmapData::writeOnly);
        juce::Random rng(7);

        std::vector<float> rowFine((size_t) ph), rowCoarse((size_t) ph / 3 + 2);
        for (auto& v : rowFine)   v = (rng.nextFloat() - 0.5f) * 2.0f;
        for (auto& v : rowCoarse) v = (rng.nextFloat() - 0.5f) * 2.0f;

        for (int y = 0; y < ph; ++y)
        {
            const float streak = rowFine[(size_t) y] * 0.55f + rowCoarse[(size_t) (y / 3)] * 0.45f;
            const float dy = ((float) y / (float) ph - 0.5f) * 2.0f;
            for (int x = 0; x < pw; ++x)
            {
                const float dx = ((float) x / (float) pw - 0.5f) * 2.0f;
                const float vig = 1.0f - 0.40f * (dx * dx * 0.6f + dy * dy * 0.8f);
                const float sheen = juce::jlimit(0.85f, 1.2f,
                    1.0f + 0.16f * std::sin(((float) x / (float) pw * 1.2f - (float) y / (float) ph * 0.9f) * kPi));
                const float wobble = 0.6f + 0.4f * std::sin((float) x * 0.004f + (float) y * 1.7f);
                const float noise = (rng.nextFloat() - 0.5f) * 4.4f;
                const float k = vig * sheen;
                const float add = streak * 9.0f * wobble + noise;
                bd.setPixelColour(x, y, juce::Colour::fromRGB(
                    (juce::uint8) juce::jlimit(0.0f, 255.0f, (24.0f + add) * k),
                    (juce::uint8) juce::jlimit(0.0f, 255.0f, (27.0f + add) * k),
                    (juce::uint8) juce::jlimit(0.0f, 255.0f, (31.0f + add) * k)));
            }
        }
    }

    juce::Graphics g(cache);
    g.addTransform(juce::AffineTransform::scale((float) sc));
    g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);

    // scratches
    {
        juce::Random rng(11);
        for (int i = 0; i < 180; ++i)
        {
            const float x0 = rng.nextFloat() * (float) kW;
            const float y0 = rng.nextFloat() * (float) kH;
            const float len = 6.0f + rng.nextFloat() * 50.0f;
            const float a = (rng.nextFloat() - 0.5f) * 0.12f;
            g.setColour(juce::Colours::white.withAlpha(0.015f + rng.nextFloat() * 0.05f));
            g.drawLine(x0, y0, x0 + len * std::cos(a), y0 + len * std::sin(a), 0.5f);
        }
    }

    // beveled outer frame
    for (int i = 0; i < 6; ++i)
    {
        const float k = (float) i + 0.5f;
        g.setColour(juce::Colour::greyLevel((120.0f - (float) i * 12.0f) / 255.0f));
        g.drawLine(k, k, (float) kW - k, k, 1.0f);
        g.drawLine(k, k, k, (float) kH - k, 1.0f);
        g.setColour(juce::Colour::greyLevel((10.0f + (float) i * 3.0f) / 255.0f));
        g.drawLine(k, (float) kH - k, (float) kW - k, (float) kH - k, 1.0f);
        g.drawLine((float) kW - k, k, (float) kW - k, (float) kH - k, 1.0f);
    }
    g.setColour(juce::Colour::fromRGB(6, 7, 8));
    g.drawRect(7.0f, 7.0f, (float) kW - 14.0f, (float) kH - 14.0f, 1.2f);
    g.setColour(juce::Colour::fromRGB(62, 68, 76));
    g.drawLine(8.5f, (float) kH - 8.5f, (float) kW - 8.5f, (float) kH - 8.5f, 1.0f);

    drawScrew(g, 16.0f, 16.0f, 0.5f);
    drawScrew(g, 744.0f, 16.0f, 2.1f);
    drawScrew(g, 16.0f, 544.0f, 1.2f);
    drawScrew(g, 744.0f, 544.0f, 0.1f);

    // ---- title ----
    {
        const juce::Font tf(juce::FontOptions("Georgia", 48.0f, juce::Font::bold));
        auto ga = makeSpaced(tf, "BARAD-DUR", 9.0f);
        const float ox = 48.0f - ga.getGlyph(0).getLeft();
        const float base = 65.0f;

        g.setColour(juce::Colours::black.withAlpha(0.8f));
        ga.draw(g, juce::AffineTransform::translation(ox, base + 2.0f));
        g.setColour(juce::Colour::fromRGB(255, 244, 205).withAlpha(0.75f));
        ga.draw(g, juce::AffineTransform::translation(ox, base - 0.9f));

        juce::ColourGradient gold(juce::Colour::fromRGB(238, 204, 140), 0.0f, 34.0f,
                                  juce::Colour::fromRGB(138, 112, 54), 0.0f, 66.0f, false);
        g.setGradientFill(gold);
        ga.draw(g, juce::AffineTransform::translation(ox, base));
    }

    // vent grille
    for (int i = 0; i < 9; ++i)
    {
        const float vx = 452.0f + (float) i * 12.0f;
        g.setColour(juce::Colour::fromRGB(4, 5, 6));
        g.fillRoundedRectangle(vx, 34.0f, 6.0f, 46.0f, 3.0f);
        g.setColour(juce::Colour::fromRGB(70, 76, 84));
        g.drawRoundedRectangle(vx, 34.0f, 6.0f, 46.0f, 3.0f, 0.5f);
        g.setColour(kEmber.withAlpha(0.28f));
        g.fillRoundedRectangle(vx + 2.0f, 46.0f, 2.0f, 22.0f, 1.0f);
    }

    // series plate and power lamp
    {
        const juce::Rectangle<float> plate(640.0f, 34.0f, 90.0f, 40.0f);
        g.setColour(juce::Colour::fromRGB(14, 16, 19));
        g.fillRoundedRectangle(plate, 5.0f);
        g.setColour(juce::Colour::fromRGB(60, 66, 74));
        g.drawRoundedRectangle(plate, 5.0f, 1.0f);
        engraved(g, "SERIES", 685.0f, 49.0f, sansBold(13.0f), 3.0f, kSteelText, true);
        engraved(g, "MK I", 685.0f, 66.0f, sansBold(13.0f), 4.0f, juce::Colour::fromRGB(205, 212, 220), true);

        glowDot(g, { 728.0f, 24.0f }, 11.0f, kEmber, 0.8f);
        g.setColour(kHot);
        g.fillEllipse(724.0f, 20.0f, 8.0f, 8.0f);
    }

    // gold inlay under the header
    g.setColour(juce::Colour::fromRGB(6, 7, 8));
    g.drawLine(24.0f, 115.5f, 736.0f, 115.5f, 1.5f);
    g.setColour(juce::Colour::fromRGB(176, 142, 74));
    g.drawLine(24.0f, 117.5f, 736.0f, 117.5f, 1.0f);
    g.setColour(juce::Colour::fromRGB(64, 50, 24));
    g.drawLine(24.0f, 118.8f, 736.0f, 118.8f, 0.5f);

    // ---- panels ----
    drawPanel(g, 24.0f, 130.0f, 350.0f, 190.0f, "TEXTURE");
    drawPanel(g, 386.0f, 130.0f, 350.0f, 190.0f, "SPACE");
    drawPanel(g, 24.0f, 334.0f, 470.0f, 190.0f, "MOTION");
    drawPanel(g, 506.0f, 334.0f, 230.0f, 190.0f, "OUTPUT");

    // knob labels and printed 0 / 10 marks
    const auto labelFont = sansBold(13.0f);
    const auto tinyFont = sansBold(9.5f);
    for (const auto& s : kSpecs)
    {
        const float cx = (float) s.cx, cy = (float) s.cy;
        engraved(g, s.label, cx, cy + s.ringR + 18.5f, labelFont, 1.6f, kSteelText, true);

        for (int end = 0; end < 2; ++end)
        {
            const float a = end == 0 ? kStartAngle : kEndAngle;
            const float nx = cx + (s.ringR + 7.5f) * std::sin(a);
            const float ny = cy - (s.ringR + 7.5f) * std::cos(a);
            g.setColour(juce::Colours::black.withAlpha(0.6f));
            drawSpaced(g, end == 0 ? "0" : "10", nx, ny + 3.6f, tinyFont, 0.0f, true);
            g.setColour(juce::Colour::fromRGB(120, 128, 138));
            drawSpaced(g, end == 0 ? "0" : "10", nx, ny + 2.8f, tinyFont, 0.0f, true);
        }
    }

    engraved(g, "OUT", 693.0f, 505.0f, labelFont, 2.2f, kSteelText, true);
    engraved(g, "BD-001   -   FORGED IN SOUND", 380.0f, 541.0f, sansBold(13.0f), 3.4f,
             juce::Colour::fromRGB(112, 120, 130), true);
}

void MangleEditor::paint(juce::Graphics& g)
{
    g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
    g.drawImage(cache, getLocalBounds().toFloat());
}

void MangleEditor::resized()
{
    for (size_t i = 0; i < kSpecs.size(); ++i)
    {
        const int half = (int) (kSpecs[i].ringR + 8.0f);
        knobs[i].slider.setBounds(juce::Rectangle<int>(half * 2, half * 2)
                                      .withCentre(juce::Point<int>(kSpecs[i].cx, kSpecs[i].cy)));
    }

    helicopter.setBounds(354, 385, 140, 50);
    stutter.setBounds(354, 435, 140, 50);
    meter.setBounds(666, 366, 54, 122);
}
