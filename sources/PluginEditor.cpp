#include "PluginEditor.h"
#include "InstrumentImageLoader.h"

namespace
{
constexpr int kHeaderH = 32;
constexpr int kKeyboardStripH = 108;
constexpr float kBottomControlPanelFraction = 0.15f;

// Bottom strip: dark navy panel + teal accent (see reference UI)
static juce::Colour bottomPanelColour() { return juce::Colour(0xff1a1f26); }
static juce::Colour accentTeal() { return juce::Colour(0xff008b94); }
static juce::Colour accentTealBright() { return juce::Colour(0xff00b5c0); }

// =============================================================================
// Control panel layout helpers
// =============================================================================

struct CtrlLayout
{
    // Three panels: left (6 knobs), right-top (waveform), right-bottom (FX)
    juce::Rectangle<int> leftPanel;
    juce::Rectangle<int> waveformPanel;
    juce::Rectangle<int> effectsPanel;

    std::array<juce::Rectangle<int>, 6> mainKnobs; // 0-3: ADSR, 4: Cutoff, 5: Res
    std::array<juce::Rectangle<int>, 2> fxKnobs;   // 0: Delay, 1: Reverb

    // Legacy aliases kept for any remaining references
    juce::Rectangle<int> envPanel, filterPanel;
    std::array<juce::Rectangle<int>, 4> adsrKnobs;
    std::array<juce::Rectangle<int>, 2> filterKnobs;
};

static CtrlLayout computeCtrlLayout(juce::Rectangle<int> ctrl)
{
    CtrlLayout L;
    const int outerPad = 16, hGap = 10, vGap = 8, hdrH = 22, kPadY = 4;
    auto inner = ctrl.reduced(outerPad, outerPad);

    const int leftW  = (int)std::round(inner.getWidth() * 0.56f);
    const int rightW = juce::jmax(0, inner.getWidth() - leftW - hGap);
    L.leftPanel = inner.withWidth(leftW);
    auto rightR = inner.withX(inner.getX() + leftW + hGap).withWidth(rightW);

    const int waveH = (int)std::round(rightR.getHeight() * 0.55f);
    const int fxH   = juce::jmax(0, rightR.getHeight() - waveH - vGap);
    L.waveformPanel = rightR.withHeight(waveH);
    L.effectsPanel  = rightR.withY(rightR.getY() + waveH + vGap).withHeight(fxH);

    // 6 main knobs in leftPanel (single centred row)
    {
        auto cont    = L.leftPanel.withTrimmedTop(hdrH).reduced(6, kPadY);
        const int colW   = cont.getWidth() / 6;
        const int kSz    = juce::jmin(56, colW - 8);
        const int lblH   = 13;
        const int totalH = kSz + 3 + lblH;
        const int ky     = cont.getCentreY() - totalH / 2;
        for (int i = 0; i < 6; ++i)
        {
            const int cx = cont.getX() + i * colW + (colW - kSz) / 2;
            L.mainKnobs[(size_t)i] = { cx, ky, kSz, kSz };
        }
    }

    // 2 FX knobs in effectsPanel
    {
        auto cont   = L.effectsPanel.withTrimmedTop(hdrH).reduced(6, kPadY);
        const int halfW = cont.getWidth() / 2;
        const int lblH  = 13;
        const int kSz   = juce::jmin(46, juce::jmin(halfW - 10, cont.getHeight() - lblH - 4));
        if (kSz > 0)
        {
            const int cy0 = cont.getCentreY() - (kSz + 3 + lblH) / 2;
            L.fxKnobs[0] = { cont.getX() + (halfW - kSz) / 2,         cy0, kSz, kSz };
            L.fxKnobs[1] = { cont.getX() + halfW + (halfW - kSz) / 2, cy0, kSz, kSz };
        }
    }

    // Legacy aliases
    for (int i = 0; i < 4; ++i) L.adsrKnobs[(size_t)i]   = L.mainKnobs[(size_t)i];
    for (int i = 0; i < 2; ++i) L.filterKnobs[(size_t)i] = L.mainKnobs[(size_t)(4 + i)];
    L.envPanel    = L.leftPanel;
    L.filterPanel = L.leftPanel;

    return L;
}

static void drawSectionPanel(juce::Graphics& g, juce::Rectangle<int> panel, const juce::String& title)
{
    constexpr float radius = 8.0f;
    constexpr int   hdrH   = 28;

    // Drop shadow
    g.setColour(juce::Colour(0x35000000));
    g.fillRoundedRectangle(panel.toFloat().translated(1.5f, 2.5f), radius);

    // Body
    g.setColour(juce::Colour(0xff1e232c));
    g.fillRoundedRectangle(panel.toFloat(), radius);

    // Header (rounded top only)
    auto headerF = panel.toFloat().withHeight((float)hdrH);
    juce::Path hPath;
    hPath.addRoundedRectangle(headerF.getX(), headerF.getY(),
                               headerF.getWidth(), headerF.getHeight(),
                               radius, radius, true, true, false, false);
    g.setColour(juce::Colour(0xff151921));
    g.fillPath(hPath);

    // Teal accent bar under header text
    g.setColour(accentTeal());
    g.fillRoundedRectangle(headerF.getX() + 10.0f, headerF.getBottom() - 2.5f, 26.0f, 2.0f, 1.0f);

    // Title text
    g.setColour(juce::Colour(0xffc8d4de));
    g.setFont(juce::Font(juce::FontOptions(11.0f).withStyle("Bold")));
    g.drawText(title, headerF.withTrimmedLeft(10.0f), juce::Justification::centredLeft);

    // Border
    g.setColour(juce::Colour(0x22ffffff));
    g.drawRoundedRectangle(panel.toFloat().reduced(0.5f), radius, 0.6f);
}

static int bottomStripControlPanelW(int fullStripW)
{
    if (fullStripW <= 0) return 0;
    // Only volume + pitch sliders remain: 2×32px + 6px gap + 12px outer padding = 82px
    constexpr int kNeeded = 32 + 6 + 32 + 12;
    return juce::jmin(kNeeded, juce::jmax(0, fullStripW - 180));
}

constexpr int kNavBarH = 54;

// Navigation helpers
static int getGroupFirst(int packIndex)
{
    if (packIndex == 0) return 0;
    if (packIndex >= 1 && packIndex < 1 + SamplerAudioProcessor::numUdTypes) return 1;
    if (packIndex == 7) return 7;
    if (packIndex >= 8 && packIndex < 8 + SamplerAudioProcessor::numBaglamaTypes) return 8;
    return packIndex;
}
static int getGroupLast(int packIndex)
{
    if (packIndex == 0) return 0;
    if (packIndex >= 1 && packIndex < 1 + SamplerAudioProcessor::numUdTypes)
        return SamplerAudioProcessor::numUdTypes;
    if (packIndex == 7) return 7;
    if (packIndex >= 8 && packIndex < 8 + SamplerAudioProcessor::numBaglamaTypes)
        return 8 + SamplerAudioProcessor::numBaglamaTypes - 1;
    return packIndex;
}
static juce::String getPackDisplayName(int packIndex)
{
    if (packIndex == 0) return "Kanun";
    if (packIndex >= 1 && packIndex < 1 + SamplerAudioProcessor::numUdTypes)
        return SamplerAudioProcessor::getUdTypeName(packIndex - 1);
    if (packIndex == 7) return "Percussion";
    if (packIndex >= 8 && packIndex < 8 + SamplerAudioProcessor::numBaglamaTypes)
        return SamplerAudioProcessor::getBaglamaTypeName(packIndex - 8);
    return {};
}
constexpr int kSidebarW = 230;
constexpr int kMyPacksTitleH = 48;
constexpr int kPackTitleH = 55;
constexpr int kSidebarCardH = 96;
constexpr int kSidebarCardGap = 6;
constexpr int kSidebarPad = 6;

struct PluginLayoutRects
{
    juce::Rectangle<int> sidebar;
    juce::Rectangle<int> myPacksTitle;
    juce::Rectangle<int> viewport;
    juce::Rectangle<int> keyboardStrip;
    juce::Rectangle<int> packTitle;
    juce::Rectangle<int> controls;
};

PluginLayoutRects computePluginLayout(juce::Rectangle<int> b)
{
    PluginLayoutRects L;
    b.removeFromTop(kHeaderH);
    L.keyboardStrip = b.removeFromBottom(kKeyboardStripH);

    auto sidebarR = b.removeFromLeft(kSidebarW);
    L.sidebar = sidebarR;
    L.myPacksTitle = sidebarR.removeFromTop(kMyPacksTitleH);
    L.viewport = sidebarR.reduced(12, 5);

    auto mainR = b;
    L.packTitle = mainR.removeFromTop(kPackTitleH);
    L.controls = mainR;
    return L;
}
} // namespace

// =============================================================================
// NeumorphicLookAndFeel
// =============================================================================

void NeumorphicLookAndFeel::drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height,
                                              float sliderPos, float rotaryStartAngle, float rotaryEndAngle,
                                              juce::Slider&)
{
    auto bounds = juce::Rectangle<float>((float)x, (float)y, (float)width, (float)height).reduced(4.0f, 2.0f);
    const float radius = juce::jmin(bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const float centreX = bounds.getCentreX();
    const float centreY = bounds.getCentreY();
    const auto body = juce::Colour(0xff2a2f35);

    juce::Path knobPath;
    knobPath.addEllipse(centreX - radius, centreY - radius, radius * 2.0f, radius * 2.0f);
    g.setColour(body);
    g.fillPath(knobPath);
    g.setColour(juce::Colour(0x50000000));
    g.drawEllipse(centreX - radius, centreY - radius, radius * 2.0f, radius * 2.0f, 0.8f);
    g.setColour(juce::Colour(0xff1a1d22));
    g.drawEllipse(centreX - radius + 1.0f, centreY - radius + 1.0f, (radius * 2.0f) - 2.0f, (radius * 2.0f) - 2.0f, 0.5f);

    // Value only: small teal dot (no sweep arc; avoids the stray stroke segment when turning)
    const float t = sliderPos;
    const float angle = rotaryStartAngle + t * (rotaryEndAngle - rotaryStartAngle);
    const float dotR = juce::jmax(2.2f, radius * 0.1f);
    const float dotOrbit = radius * 0.64f;
    g.setColour(accentTealBright());
    g.fillEllipse(centreX + std::sin(angle) * dotOrbit - dotR,
                  centreY - std::cos(angle) * dotOrbit - dotR, dotR * 2.0f, dotR * 2.0f);
    g.setColour(juce::Colour(0x40000000));
    g.drawEllipse(centreX + std::sin(angle) * dotOrbit - dotR + 0.25f,
                  centreY - std::cos(angle) * dotOrbit - dotR + 0.25f, dotR * 2.0f, dotR * 2.0f, 0.45f);
}

void NeumorphicLookAndFeel::drawButtonBackground(juce::Graphics& g, juce::Button& btn,
                                                  const juce::Colour&, bool isHighlighted, bool isDown)
{
    if (isHighlighted || isDown)
    {
        g.setColour(accentTeal().withAlpha(isDown ? 0.28f : 0.14f));
        g.fillRoundedRectangle(btn.getLocalBounds().toFloat().reduced(2.0f), 5.0f);
    }
}

juce::Font NeumorphicLookAndFeel::getTextButtonFont(juce::TextButton&, int /*buttonHeight*/)
{
    return juce::Font(juce::FontOptions(20.0f).withStyle("Bold"));
}

void NeumorphicLookAndFeel::drawLinearSlider(juce::Graphics& g, int x, int y, int width, int height,
                                              float sliderPos, float, float,
                                              const juce::Slider::SliderStyle style, juce::Slider& slider)
{
    if (style == juce::Slider::LinearHorizontal)
    { LookAndFeel_V4::drawLinearSlider(g, x, y, width, height, sliderPos, 0, 0, style, slider); return; }

    if (style != juce::Slider::LinearVertical)
    { LookAndFeel_V4::drawLinearSlider(g, x, y, width, height, sliderPos, 0, 0, style, slider); return; }

    const auto bounds = juce::Rectangle<float>((float) x, (float) y, (float) width, (float) height);
    // Track + value ticks: leave margin on the right for ruler marks
    const float marginR = 10.0f;
    const float trackRegionW = juce::jmax(18.0f, bounds.getWidth() - marginR);
    const float trackW = 9.0f;
    const float trackX = bounds.getX() + (trackRegionW - trackW) * 0.5f;
    const float trackY = bounds.getY() + 2.0f;
    const float trackH = juce::jmax(1.0f, bounds.getBottom() - 2.0f - trackY);
    const auto recess = juce::Colour(0xff0a0c10);
    const auto recessHi = juce::Colour(0xff151920);
    const auto teal = accentTeal();
    const auto tealHi = accentTealBright();

    juce::Path outerRecess;
    outerRecess.addRoundedRectangle(trackX - 1.0f, trackY - 1.0f, trackW + 2.0f, trackH + 2.0f, trackW * 0.5f + 1.0f);
    g.setColour(recess);
    g.fillPath(outerRecess);
    g.setColour(recessHi.withAlpha(0.35f));
    g.strokePath(outerRecess, juce::PathStrokeType(0.5f));

    g.setColour(recess);
    g.fillRoundedRectangle(trackX, trackY, trackW, trackH, trackW * 0.5f);

    // Glowing value fill: below handle to bottom. sliderPos = thumb center Y in JUCE.
    const float thumbH = 10.0f;
    const float fillTop = juce::jlimit(trackY, trackY + trackH, sliderPos + thumbH * 0.5f);
    if (fillTop < trackY + trackH)
    {
        juce::ColourGradient gFill(tealHi.withAlpha(0.95f), trackX, fillTop, teal.withAlpha(0.55f), trackX, trackY + trackH, false);
        g.setGradientFill(gFill);
        g.fillRoundedRectangle(trackX, fillTop, trackW, (trackY + trackH) - fillTop, trackW * 0.5f);
        g.setColour(tealHi.withAlpha(0.2f));
        g.fillRoundedRectangle(trackX, fillTop, trackW, (trackY + trackH) - fillTop, trackW * 0.5f);
    }

    // Ruler: horizontal ticks to the right of the track
    const float tickL = bounds.getRight() - marginR;
    const int numSteps = 11;
    for (int i = 0; i < numSteps; ++i)
    {
        const float t = (float) i / (float) (numSteps - 1);
        const float ty = trackY + t * (trackH - 1.0f);
        const bool major = (i == 0 || i == numSteps - 1 || i == numSteps / 2);
        const float len = major ? 7.0f : 3.0f;
        g.setColour(juce::Colour(0xff2e3440).withMultipliedAlpha(0.6f + (major ? 0.2f : 0.0f)));
        g.drawLine(tickL, ty, tickL + len, ty, 0.6f);
    }

    // Rectangular thumb
    const float thumbW = trackW + 6.0f;
    const float thumbX = (float) x + (trackRegionW - thumbW) * 0.5f;
    const float thumbY = juce::jlimit(trackY, trackY + trackH - thumbH, sliderPos - thumbH * 0.5f);
    g.setColour(juce::Colour(0x4c000000));
    g.fillRoundedRectangle(thumbX + 0.5f, thumbY + 1.0f, thumbW, thumbH, 2.0f);
    g.setColour(juce::Colour(0xff1e2329));
    g.fillRoundedRectangle(thumbX, thumbY, thumbW, thumbH, 2.0f);
    g.setColour(recessHi.withAlpha(0.4f));
    g.drawRoundedRectangle(thumbX, thumbY, thumbW, thumbH, 2.0f, 0.4f);
    g.setColour(tealHi);
    g.drawLine(thumbX + 3.0f, thumbY + thumbH * 0.5f, thumbX + thumbW - 3.0f, thumbY + thumbH * 0.5f, 1.0f);
}

// =============================================================================
// SoundPackButton
// =============================================================================

void SoundPackButton::paint(juce::Graphics& g)
{
    auto bounds = getLocalBounds().reduced(4).toFloat();

    if (subItem)
    {
        g.setColour(selected ? juce::Colour(0xff4a9090) : juce::Colour(0xff2e3236));
        g.fillRoundedRectangle(bounds, 6.0f);
        g.setColour(juce::Colour(0xffe8e8e8));
        g.setFont(13.0f);
        g.drawText(packName, getLocalBounds().withTrimmedLeft(22), juce::Justification::centredLeft);
        return;
    }

    if (selected)
    {
        g.setColour(juce::Colour(0xff5aafaf));
        g.fillRoundedRectangle(bounds, 10.0f);
        g.setColour(juce::Colours::white);
    }
    else
    {
        g.setColour(juce::Colour(0x14000000));
        g.fillRoundedRectangle(bounds.translated(2, 2), 10.0f);
        g.setColour(juce::Colour(0xffffffff));
        g.fillRoundedRectangle(bounds, 10.0f);
        g.setColour(juce::Colour(0xffe0e0e0));
        g.drawRoundedRectangle(bounds, 10.0f, 1.0f);
        g.setColour(juce::Colour(0xff444444));
    }

    g.setFont(14.0f);
    g.drawText(packName, getLocalBounds(), juce::Justification::centred);
}

// =============================================================================
// InstrumentPackCard (reference layout: thumbnail + title + sound count)
// =============================================================================

InstrumentPackCard::InstrumentPackCard(juce::Image image,
                                       const juce::String& instrumentTitle,
                                       int numSounds,
                                       int soundPackIndex,
                                       std::function<void(int)> onSelectPack,
                                       std::function<void()> onOudExpand)
    : thumb(std::move(image)),
      title(instrumentTitle),
      sounds(numSounds),
      packIndex(soundPackIndex),
      onSelect(std::move(onSelectPack)),
      onOudExpandClick(std::move(onOudExpand))
{
    setMouseCursor(juce::MouseCursor::PointingHandCursor);
}

void InstrumentPackCard::paint(juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat().reduced(2.0f);
    const float radius = 8.0f;
    const float thumbFrac = 0.4f;

    juce::Path outer;
    outer.addRoundedRectangle(bounds, radius);
    g.setColour(juce::Colour(0xff1c2233));
    g.fillPath(outer);
    if (selected)
    {
        g.setColour(juce::Colour(0xff5aafaf));
        g.strokePath(outer, juce::PathStrokeType(2.5f));
    }
    else
    {
        g.setColour(juce::Colour(0xff2d3a50));
        g.strokePath(outer, juce::PathStrokeType(1.0f));
    }

    auto thumbArea = bounds.removeFromLeft(bounds.getWidth() * thumbFrac).reduced(5.0f, 5.0f);
    {
        juce::Path clip;
        clip.addRoundedRectangle(thumbArea, 6.0f);
        g.saveState();
        g.reduceClipRegion(clip);
        g.setImageResamplingQuality(juce::Graphics::ResamplingQuality::highResamplingQuality);
        if (thumb.isValid())
            g.drawImage(thumb, thumbArea, juce::RectanglePlacement::fillDestination);
        else
        {
            g.setColour(juce::Colour(0xff2a3040));
            g.fillRect(thumbArea);
        }
        g.restoreState();
    }

    auto info = bounds.reduced(10.0f, 8.0f);
    g.setColour(juce::Colour(0xffe8f0f8));
    g.setFont(juce::Font(juce::FontOptions(16.0f).withStyle("Bold")));
    g.drawText(title, info.removeFromTop(24.0f), juce::Justification::centredLeft);

    g.setColour(juce::Colour(0xff7a96a8));
    g.setFont(juce::Font(juce::FontOptions(13.0f)));
    const juce::String countLine =
        juce::String(sounds) + (sounds == 1 ? " Sound" : " Sounds");
    g.drawText(countLine, info.removeFromTop(20.0f), juce::Justification::centredLeft);
}

void InstrumentPackCard::mouseDown(const juce::MouseEvent&)
{
    if (onOudExpandClick)
        onOudExpandClick();
    else if (onSelect)
        onSelect(packIndex);
}

void InstrumentPackCard::syncSelection(int currentPackIndex)
{
    const bool isOud     = (packIndex >= 1 && packIndex < 1 + SamplerAudioProcessor::numUdTypes);
    const bool isBaglama = (packIndex >= 8 && packIndex < 8 + SamplerAudioProcessor::numBaglamaTypes);

    bool sel;
    if (isOud)
        sel = (currentPackIndex >= 1 && currentPackIndex < 1 + SamplerAudioProcessor::numUdTypes);
    else if (isBaglama)
        sel = (currentPackIndex >= 8 && currentPackIndex < 8 + SamplerAudioProcessor::numBaglamaTypes);
    else
        sel = (currentPackIndex == packIndex);

    if (sel != selected)
    {
        selected = sel;
        repaint();
    }
}

// =============================================================================
// WaveformDisplay
// =============================================================================

WaveformDisplay::WaveformDisplay()
{
    circBuf.fill(0.0f);
    snapDisplay.fill(0.0f);
    startTimerHz(30);
}

WaveformDisplay::~WaveformDisplay()
{
    stopTimer();
}

void WaveformDisplay::pushAudioFeed(const juce::AudioBuffer<float>& buf)
{
    const int n  = buf.getNumSamples();
    const int ch = juce::jmin(buf.getNumChannels(), 2);
    if (ch == 0) return;

    unsigned w = writeIdx.load(std::memory_order_relaxed);
    for (int i = 0; i < n; ++i)
    {
        float s = 0.0f;
        for (int c = 0; c < ch; ++c) s += buf.getSample(c, i);
        circBuf[w & kMask] = s / (float) ch;
        ++w;
    }
    writeIdx.store(w, std::memory_order_release);
}

void WaveformDisplay::paint(juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    g.setColour(juce::Colour(0xff0d1118));
    g.fillRoundedRectangle(b, 5.0f);

    if (b.getWidth() < 4.0f || currentDecay < 0.002f)
        return;

    const float cy    = b.getCentreY();
    const float hw    = b.getWidth();
    const float amp   = b.getHeight() * 0.44f;
    const float stepX = hw / (float) (kDispSamples - 1);

    juce::Path topPath, botPath;
    for (int i = 0; i < kDispSamples; ++i)
    {
        const float x  = (float) i * stepX;
        const float dy = snapDisplay[(size_t) i] * amp * currentDecay;
        if (i == 0)
        {
            topPath.startNewSubPath(x, cy - dy);
            botPath.startNewSubPath(x, cy + dy);
        }
        else
        {
            topPath.lineTo(x, cy - dy);
            botPath.lineTo(x, cy + dy);
        }
    }

    // Outer glow
    g.setColour(juce::Colour(0xff20d8e0).withAlpha(0.22f * currentDecay));
    g.strokePath(topPath, juce::PathStrokeType(4.5f));
    g.strokePath(botPath, juce::PathStrokeType(4.5f));
    // Sharp line
    g.setColour(juce::Colour(0xff20d8e0).withAlpha(0.88f * currentDecay));
    g.strokePath(topPath, juce::PathStrokeType(1.5f));
    g.strokePath(botPath, juce::PathStrokeType(1.5f));
}

void WaveformDisplay::timerCallback()
{
    const unsigned w = writeIdx.load(std::memory_order_acquire);

    // Compute RMS of the most recent 256 samples to detect activity
    float rms = 0.0f;
    for (int i = 0; i < 256; ++i)
    {
        const float s = circBuf[(w - 1u - (unsigned) i) & kMask];
        rms += s * s;
    }
    rms = std::sqrt(rms / 256.0f);

    if (rms > 0.0005f)
    {
        // Snapshot the latest kDispSamples into snapDisplay
        for (int i = 0; i < kDispSamples; ++i)
            snapDisplay[(size_t) i] = circBuf[(w - (unsigned) kDispSamples + (unsigned) i) & kMask];
        currentDecay = 1.0f;
    }
    else
    {
        // Fade out over ~1 s (30 fps × 33 frames)
        currentDecay = juce::jmax(0.0f, currentDecay - 0.03f);
    }

    repaint();
}

// =============================================================================
// PlayableMidiKeyboardComponent (full 88-key strip, LABS-style inactive keys)
// =============================================================================

namespace
{
constexpr int kPianoRangeLow = 21;   // A0
constexpr int kPianoRangeHigh = 108; // C8

int countWhiteKeysInRange(int low, int high)
{
    int n = 0;
    for (int i = low; i <= high; ++i)
        if (!juce::MidiMessage::isMidiNoteBlack(i))
            ++n;
    return n;
}
} // namespace

PlayableMidiKeyboardComponent::PlayableMidiKeyboardComponent(juce::MidiKeyboardState& state, Orientation o)
    : juce::MidiKeyboardComponent(state, o)
{
    setAvailableRange(kPianoRangeLow, kPianoRangeHigh);
    setScrollButtonsVisible(false);
    setLowestVisibleKey(kPianoRangeLow);
    setBlackNoteWidthProportion(0.62f);
    setBlackNoteLengthProportion(0.55f);
    setColour(juce::MidiKeyboardComponent::whiteNoteColourId, juce::Colour(0xfff8f8f8));
    setColour(juce::MidiKeyboardComponent::blackNoteColourId, juce::Colour(0xff0a0a0a));
    setColour(juce::MidiKeyboardComponent::keySeparatorLineColourId, juce::Colour(0xffb8b8b8));
    setColour(juce::MidiKeyboardComponent::keyDownOverlayColourId, juce::Colour(0x7050a0a0));
    setColour(juce::MidiKeyboardComponent::mouseOverKeyOverlayColourId, juce::Colour(0x28ffffff));
    setColour(juce::MidiKeyboardComponent::textLabelColourId, juce::Colours::transparentBlack);
}

void PlayableMidiKeyboardComponent::updateKeyWidthToFit()
{
    const int whites = countWhiteKeysInRange(getRangeStart(), getRangeEnd());
    if (whites <= 0 || getWidth() <= 0)
        return;
    setKeyWidth((float) getWidth() / (float) whites);
}

void PlayableMidiKeyboardComponent::resized()
{
    juce::MidiKeyboardComponent::resized();
    updateKeyWidthToFit();
}

void PlayableMidiKeyboardComponent::paint(juce::Graphics& g)
{
    // Tray fill is mostly drawn by the editor; keep subtle base for gaps between keys
    g.fillAll(juce::Colour(0xff121212));
    juce::MidiKeyboardComponent::paint(g);
}

void PlayableMidiKeyboardComponent::drawWhiteNote(int midiNoteNumber, juce::Graphics& g, juce::Rectangle<float> area,
                                                 bool isDown, bool isOver, juce::Colour lineColour, juce::Colour textColour)
{
    const bool playable = midiNoteNumber >= 0 && midiNoteNumber < 128 && playableNotes[(size_t)midiNoteNumber];
    if (!playable)
    {
        g.setColour(juce::Colour(0xff9ca0a4));
        g.fillRect(area);
        g.setColour(juce::Colour(0xff7a7e82));
        g.drawRect(area, 0.6f);
        return;
    }

    juce::MidiKeyboardComponent::drawWhiteNote(
        midiNoteNumber, g, area, isDown, isOver, lineColour, textColour);
}

void PlayableMidiKeyboardComponent::drawBlackNote(int midiNoteNumber, juce::Graphics& g, juce::Rectangle<float> area,
                                                  bool isDown, bool isOver, juce::Colour noteFillColour)
{
    const bool playable = midiNoteNumber >= 0 && midiNoteNumber < 128 && playableNotes[(size_t)midiNoteNumber];
    if (!playable)
    {
        g.setColour(juce::Colour(0xff686c70));
        g.fillRect(area);
        g.setColour(juce::Colour(0xff52565a));
        g.drawRect(area, 0.5f);
        return;
    }

    juce::MidiKeyboardComponent::drawBlackNote(
        midiNoteNumber, g, area, isDown, isOver, noteFillColour);
}

bool PlayableMidiKeyboardComponent::mouseDownOnKey(int midiNoteNumber, const juce::MouseEvent& e)
{
    if (midiNoteNumber < 0 || midiNoteNumber >= 128 || !playableNotes[(size_t)midiNoteNumber])
        return false;
    return juce::MidiKeyboardComponent::mouseDownOnKey(midiNoteNumber, e);
}

bool PlayableMidiKeyboardComponent::mouseDraggedToKey(int midiNoteNumber, const juce::MouseEvent& e)
{
    if (midiNoteNumber < 0 || midiNoteNumber >= 128 || !playableNotes[(size_t)midiNoteNumber])
        return false;
    return juce::MidiKeyboardComponent::mouseDraggedToKey(midiNoteNumber, e);
}

// =============================================================================
// SamplerAudioProcessorEditor
// =============================================================================

SamplerAudioProcessorEditor::SamplerAudioProcessorEditor(SamplerAudioProcessor& p)
    : AudioProcessorEditor(&p),
      audioProcessor(p),
      keyboardComponent(p.keyboardState, juce::MidiKeyboardComponent::horizontalKeyboard)
{
    setOpaque(true);

    reverbKnob.setLookAndFeel(&neumorphicLnF);
    delayKnob.setLookAndFeel(&neumorphicLnF);
    volumeSlider.setLookAndFeel(&neumorphicLnF);
    pitchSlider.setLookAndFeel(&neumorphicLnF);

    reverbKnob.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    reverbKnob.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    reverbKnob.setRange(0.0, 1.0, 0.01);
    reverbKnob.setValue(0.0);
    addAndMakeVisible(reverbKnob);

    delayKnob.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    delayKnob.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    delayKnob.setRange(0.0, 1.0, 0.01);
    delayKnob.setValue(0.0);
    addAndMakeVisible(delayKnob);

    reverbLabel.setText("Reverb", juce::NotificationType::dontSendNotification);
    reverbLabel.setJustificationType(juce::Justification::centred);
    reverbLabel.setColour(juce::Label::textColourId, juce::Colour(0xff8a92a0));
    reverbLabel.setFont(juce::Font(juce::FontOptions(10.0f)));
    addAndMakeVisible(reverbLabel);

    delayLabel.setText("Delay", juce::NotificationType::dontSendNotification);
    delayLabel.setJustificationType(juce::Justification::centred);
    delayLabel.setColour(juce::Label::textColourId, juce::Colour(0xff8a92a0));
    delayLabel.setFont(juce::Font(juce::FontOptions(10.0f)));
    addAndMakeVisible(delayLabel);

    // Left strip: volume
    volumeSlider.setSliderStyle(juce::Slider::LinearVertical);
    volumeSlider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    volumeSlider.setRange(0.0, 1.0, 0.01);
    volumeSlider.setValue(0.8);
    addAndMakeVisible(volumeSlider);

    // Keyboard-side pitch slider (real-time pitch bend)
    pitchSlider.setSliderStyle(juce::Slider::LinearVertical);
    pitchSlider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    pitchSlider.setRange(-1.0, 1.0, 0.001);
    pitchSlider.setValue(0.0);
    pitchSlider.setDoubleClickReturnValue(true, 0.0);
    addAndMakeVisible(pitchSlider);

    // Attachments (1 control -> 1 parameter)
    volumeAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        audioProcessor.apvts, "masterGain", volumeSlider);
    reverbAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        audioProcessor.apvts, "reverbMix", reverbKnob);
    delayAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        audioProcessor.apvts, "delayMix", delayKnob);
    pitchAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        audioProcessor.apvts, "pitchBend", pitchSlider);

    // Envelope + Filter knobs
    auto setupKnob = [&](juce::Slider& k, double lo, double hi, double def)
    {
        k.setLookAndFeel(&neumorphicLnF);
        k.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        k.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        k.setRange(lo, hi);
        k.setValue(def);
        addAndMakeVisible(k);
    };
    setupKnob(envAttackKnob,  0.001, 3.0,   0.01);
    setupKnob(envDecayKnob,   0.001, 3.0,   0.3);
    setupKnob(envSustainKnob, 0.0,   1.0,   0.8);
    setupKnob(envReleaseKnob, 0.001, 5.0,   0.5);
    setupKnob(filterCutoffKnob, 80.0, 18000.0, 18000.0);
    setupKnob(filterResKnob, 0.1, 4.0, 0.5);

    envAttackAttachment  = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(audioProcessor.apvts, "envAttack",    envAttackKnob);
    envDecayAttachment   = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(audioProcessor.apvts, "envDecay",     envDecayKnob);
    envSustainAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(audioProcessor.apvts, "envSustain",   envSustainKnob);
    envReleaseAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(audioProcessor.apvts, "envRelease",   envReleaseKnob);
    filterCutoffAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(audioProcessor.apvts, "filterCutoff", filterCutoffKnob);
    filterResAttachment    = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(audioProcessor.apvts, "filterRes",    filterResKnob);

    // Navigation bar
    for (auto* btn : { &prevSoundBtn, &nextSoundBtn })
    {
        btn->setLookAndFeel(&neumorphicLnF);
        btn->setColour(juce::TextButton::buttonColourId,  juce::Colours::transparentBlack);
        btn->setColour(juce::TextButton::buttonOnColourId, juce::Colours::transparentBlack);
        btn->setColour(juce::TextButton::textColourOffId, juce::Colour(0xff8ab4cc));
        btn->setColour(juce::TextButton::textColourOnId,  accentTealBright());
        addAndMakeVisible(btn);
    }

    currentSoundLabel.setJustificationType(juce::Justification::centred);
    currentSoundLabel.setColour(juce::Label::textColourId, juce::Colour(0xffdce8f0));
    currentSoundLabel.setFont(juce::Font(juce::FontOptions(15.0f).withStyle("Bold")));
    currentSoundLabel.setColour(juce::Label::backgroundColourId, juce::Colours::transparentBlack);
    addAndMakeVisible(currentSoundLabel);

    prevSoundBtn.onClick = [this]
    {
        const int first = getGroupFirst(currentPackIndex);
        const int last  = getGroupLast(currentPackIndex);
        if (first == last) return;
        const int newIdx = (currentPackIndex > first) ? currentPackIndex - 1 : last;
        selectSoundPack(newIdx);
    };
    nextSoundBtn.onClick = [this]
    {
        const int first = getGroupFirst(currentPackIndex);
        const int last  = getGroupLast(currentPackIndex);
        if (first == last) return;
        const int newIdx = (currentPackIndex < last) ? currentPackIndex + 1 : first;
        selectSoundPack(newIdx);
    };

    keyboardComponent.setPlayableNotes(audioProcessor.getPlayableNotes());
    addAndMakeVisible(keyboardComponent);

    soundPackViewport.setViewedComponent(&soundPackContainer, false);
    soundPackViewport.setScrollBarsShown(true, false);
    addAndMakeVisible(soundPackViewport);

    auto addInstrumentCard = [&](const char* resourceName, const juce::String& label, int packIdx, int displaySounds)
    {
        juce::Image img = loadInstrumentImageByResourceName(resourceName);
        auto card = std::make_unique<InstrumentPackCard>(
            std::move(img), label, displaySounds, packIdx,
            [this](int p) { selectPackFromCard(p); });
        soundPackContainer.addAndMakeVisible(*card);
        instrumentCards.push_back(std::move(card));
    };

    // Vertical order: Kanun, Percussion, Baglama, Oud (display counts: 1,1,1,6)
    addInstrumentCard("instrument_kanun_png", "Kanun", 0, 1);
    addInstrumentCard("instrument_percussion_png", "Percussion", 7, 1);
    {
        juce::Image img = loadInstrumentImageByResourceName("instrument_baglama_png");
        auto baglamaCard = std::make_unique<InstrumentPackCard>(
            std::move(img), "Baglama", 2, 8,
            [this](int p) { selectPackFromCard(p); },
            [this] { toggleBaglamaSidebarExpand(); });
        soundPackContainer.addAndMakeVisible(*baglamaCard);
        instrumentCards.push_back(std::move(baglamaCard));
    }
    {
        juce::Image img = loadInstrumentImageByResourceName("instrument_oud_png");
        auto oudCard = std::make_unique<InstrumentPackCard>(
            std::move(img), "Oud", 6, 1,
            [this](int p) { selectPackFromCard(p); },
            [this] { toggleOudSidebarExpand(); });
        soundPackContainer.addAndMakeVisible(*oudCard);
        instrumentCards.push_back(std::move(oudCard));
    }

    // Waveform visualiser
    addAndMakeVisible(waveformDisplay);
    audioProcessor.visualiserPtr.store(&waveformDisplay, std::memory_order_release);

    currentPackIndex = audioProcessor.getCurrentSoundPack();
    udExpanded = (currentPackIndex >= 1 && currentPackIndex < 1 + SamplerAudioProcessor::numUdTypes);
    baglamaExpanded = (currentPackIndex >= 8 && currentPackIndex < 8 + SamplerAudioProcessor::numBaglamaTypes);
    rebuildPackList();
    syncInstrumentCards();
    updateNavBar();
    startTimerHz(15);

    // setSize() was previously at the start of the ctor; that called resized() before instrumentCards
    // existed, so cards never received setBounds. Size once after all children exist.
    setSize(1000, 600);

    // Allow resizing from the bottom-right corner (and host window resize where supported)
    setResizable(true, true);
    setResizeLimits(780, 440, 2800, 1600);
}

void SamplerAudioProcessorEditor::rebuildPackList()
{
    for (auto& btn : soundPackButtons)
        btn->removeMouseListener(this);
    soundPackButtons.clear();
    buttonPackIndex.clear();

    auto addBtn = [&](const juce::String& name, int packIdx, bool isSub)
    {
        auto btn = std::make_unique<SoundPackButton>(name, packIdx == currentPackIndex, isSub);
        btn->addMouseListener(this, false);
        soundPackContainer.addAndMakeVisible(btn.get());
        soundPackButtons.push_back(std::move(btn));
        buttonPackIndex.push_back(packIdx);
    };

    if (baglamaExpanded)
    {
        for (int i = 0; i < SamplerAudioProcessor::numBaglamaTypes; ++i)
            addBtn(SamplerAudioProcessor::getBaglamaTypeName(i), 8 + i, true);
    }

    if (udExpanded)
    {
        for (int i = 0; i < SamplerAudioProcessor::numUdTypes; ++i)
            addBtn(SamplerAudioProcessor::getUdTypeName(i), 1 + i, true);
    }

    layoutSidebarContents();
}

void SamplerAudioProcessorEditor::layoutSidebarContents()
{
    int vw = soundPackViewport.getWidth();
    if (vw <= 0)
        vw = 200;
    const int innerW   = juce::jmax(140, vw - 20);
    constexpr int subH = 40;
    const int leftPad  = 18;
    const int bw       = juce::jmax(100, innerW + kSidebarPad * 2 - leftPad - 6);

    // Helper: place sub-buttons whose packIndex is in [first, last]
    auto placeSubBtns = [&](int& y, int first, int last)
    {
        y += 2;
        for (size_t bi = 0; bi < soundPackButtons.size(); ++bi)
        {
            int pi = buttonPackIndex[bi];
            if (pi >= first && pi <= last)
            {
                soundPackButtons[bi]->setBounds(leftPad, y, bw, subH);
                y += subH + 4;
            }
        }
    };

    int y = kSidebarPad;

    // Kanun (0)
    instrumentCards[0]->setBounds(kSidebarPad, y, innerW, kSidebarCardH);
    y += kSidebarCardH + kSidebarCardGap;

    // Percussion (1)
    instrumentCards[1]->setBounds(kSidebarPad, y, innerW, kSidebarCardH);
    y += kSidebarCardH + kSidebarCardGap;

    // Baglama (2) + sub-buttons
    instrumentCards[2]->setBounds(kSidebarPad, y, innerW, kSidebarCardH);
    y += kSidebarCardH + kSidebarCardGap;
    if (baglamaExpanded)
        placeSubBtns(y, 8, 8 + SamplerAudioProcessor::numBaglamaTypes - 1);

    // Oud (3) + sub-buttons
    instrumentCards[3]->setBounds(kSidebarPad, y, innerW, kSidebarCardH);
    y += kSidebarCardH + kSidebarCardGap;
    if (udExpanded)
        placeSubBtns(y, 1, SamplerAudioProcessor::numUdTypes);

    soundPackContainer.setSize(kSidebarPad * 2 + innerW, y + kSidebarPad);
}

void SamplerAudioProcessorEditor::toggleOudSidebarExpand()
{
    udExpanded = !udExpanded;
    rebuildPackList();
    syncInstrumentCards();
    repaint();
}

void SamplerAudioProcessorEditor::toggleBaglamaSidebarExpand()
{
    baglamaExpanded = !baglamaExpanded;
    rebuildPackList();
    syncInstrumentCards();
    repaint();
}

SamplerAudioProcessorEditor::~SamplerAudioProcessorEditor()
{
    audioProcessor.visualiserPtr.store(nullptr, std::memory_order_release);
    stopTimer();
    reverbKnob.setLookAndFeel(nullptr);
    delayKnob.setLookAndFeel(nullptr);
    volumeSlider.setLookAndFeel(nullptr);
    pitchSlider.setLookAndFeel(nullptr);
    envAttackKnob.setLookAndFeel(nullptr);
    envDecayKnob.setLookAndFeel(nullptr);
    envSustainKnob.setLookAndFeel(nullptr);
    envReleaseKnob.setLookAndFeel(nullptr);
    filterCutoffKnob.setLookAndFeel(nullptr);
    filterResKnob.setLookAndFeel(nullptr);
    prevSoundBtn.setLookAndFeel(nullptr);
    nextSoundBtn.setLookAndFeel(nullptr);
}

// =============================================================================
// Paint
// =============================================================================

void SamplerAudioProcessorEditor::paint(juce::Graphics& g)
{
    const auto lay = computePluginLayout(getLocalBounds());

    auto full = getLocalBounds();
    auto headerArea = full.removeFromTop(kHeaderH);
    drawHeader(g, headerArea);

    // Sidebar gradient: light at top, dark at bottom
    {
        juce::ColourGradient sideGrad(juce::Colour(0xff8ec8c6), (float)lay.sidebar.getX(), (float)lay.sidebar.getY(),
                                      juce::Colour(0xff5a9ea0), (float)lay.sidebar.getX(), (float)lay.sidebar.getBottom(), false);
        g.setGradientFill(sideGrad);
        g.fillRect(lay.sidebar);
    }

    g.setColour(juce::Colours::white);
    g.setFont(juce::Font(juce::FontOptions(18.0f).withStyle("Bold")));
    g.drawText("My Packs", lay.myPacksTitle.reduced(16, 0), juce::Justification::centredLeft);

    // Main content area: unified dark navy background
    const auto darkBg = juce::Colour(0xff1e2330);
    g.setColour(darkBg);
    g.fillRect(lay.packTitle);
    g.fillRect(lay.controls);

    // Pack instrument name
    g.setColour(juce::Colour(0xff55c8c8));
    g.setFont(juce::Font(juce::FontOptions(26.0f).withStyle("Bold")));
    {
        juce::String displayName;
        if (currentPackIndex >= 1 && currentPackIndex < 1 + SamplerAudioProcessor::numUdTypes)
            displayName = juce::String(SamplerAudioProcessor::getUdTypeName(currentPackIndex - 1)).toUpperCase();
        else
        {
            switch (currentPackIndex)
            {
                case 0: displayName = "KANUN"; break;
                case 7: displayName = "PERCUSSION"; break;
                default: displayName = getPackDisplayName(currentPackIndex).toUpperCase(); break;
            }
        }
        g.drawText(displayName, lay.packTitle, juce::Justification::centred);
    }

    // Navigation bar background (only drawn if multiple sounds in group)
    {
        const bool multi = (getGroupFirst(currentPackIndex) != getGroupLast(currentPackIndex));
        auto ctrlForNav = lay.controls;
        const int navBarW = juce::jmin(520, ctrlForNav.getWidth() - 40);
        auto navBand = ctrlForNav.withHeight(kNavBarH);
        auto navBar  = navBand.withSizeKeepingCentre(navBarW, 38);
        g.setColour(juce::Colour(0xff252c3a));
        g.fillRoundedRectangle(navBar.toFloat(), 6.0f);
        g.setColour(juce::Colour(0xff344056).withAlpha(multi ? 0.9f : 0.4f));
        g.drawRoundedRectangle(navBar.toFloat().reduced(0.5f), 6.0f, 0.8f);
    }

    // 3-panel layout: left (6 knobs), right-top (waveform), right-bottom (FX)
    {
        auto ctrlForKnobs = lay.controls;
        ctrlForKnobs.removeFromTop(kNavBarH);
        const auto cL = computeCtrlLayout(ctrlForKnobs);

        // ---- Left panel: 6 knobs ----
        {
            g.setColour(juce::Colour(0xff181e29));
            g.fillRoundedRectangle(cL.leftPanel.toFloat(), 6.0f);
            g.setColour(juce::Colour(0xff2d3a50).withAlpha(0.55f));
            g.drawRoundedRectangle(cL.leftPanel.toFloat().reduced(0.5f), 6.0f, 0.7f);

            // ENVELOPE / FILTER sub-labels with separator
            const auto& k = cL.mainKnobs;
            const float sepX = (float)((k[3].getRight() + k[4].getX()) / 2);

            auto drawSectionLbl = [&](const char* txt, float lx, float ly, float lw)
            {
                g.setColour(juce::Colour(0xff4a7a8a));
                g.setFont(juce::Font(juce::FontOptions(9.5f).withStyle("Bold")));
                g.drawText(txt, juce::Rectangle<float>(lx, ly, lw, 18.0f), juce::Justification::centredLeft);
                g.setColour(accentTeal().withAlpha(0.75f));
                g.fillRoundedRectangle(lx, ly + 14.0f, 22.0f, 1.5f, 0.7f);
            };
            drawSectionLbl("ENVELOPE",
                           (float)(cL.leftPanel.getX() + 8), (float)(cL.leftPanel.getY() + 4),
                           sepX - (float)(cL.leftPanel.getX() + 8));
            drawSectionLbl("FILTER",
                           sepX + 6.0f, (float)(cL.leftPanel.getY() + 4),
                           (float)(cL.leftPanel.getRight()) - sepX - 14.0f);

            g.setColour(juce::Colour(0xff3a4860).withAlpha(0.5f));
            g.drawLine(sepX, (float)(cL.leftPanel.getY() + 22),
                       sepX, (float)(cL.leftPanel.getBottom() - 8), 0.7f);
        }

        // Knob labels (6)
        static const char* knobLbls[] = { "Attack", "Decay", "Sustain", "Release", "Cutoff", "Res" };
        for (int i = 0; i < 6; ++i)
        {
            auto lr = cL.mainKnobs[(size_t)i]
                          .translated(0, cL.mainKnobs[(size_t)i].getHeight() + 3)
                          .withHeight(13);
            g.setColour(juce::Colour(0xff5a7080));
            g.setFont(juce::Font(juce::FontOptions(9.5f)));
            g.drawText(knobLbls[i], lr, juce::Justification::centred);
        }

        // ---- Right-top: waveform border (component paints its own content) ----
        g.setColour(juce::Colour(0xff2d3a50).withAlpha(0.6f));
        g.drawRoundedRectangle(cL.waveformPanel.toFloat().reduced(0.5f), 6.0f, 0.7f);

        // ---- Right-bottom: FX panel ----
        {
            g.setColour(juce::Colour(0xff181e29));
            g.fillRoundedRectangle(cL.effectsPanel.toFloat(), 6.0f);
            g.setColour(juce::Colour(0xff2d3a50).withAlpha(0.55f));
            g.drawRoundedRectangle(cL.effectsPanel.toFloat().reduced(0.5f), 6.0f, 0.7f);

            auto eFr = cL.effectsPanel.toFloat().withHeight(18.0f).withTrimmedLeft(10.0f);
            g.setColour(juce::Colour(0xff4a7a8a));
            g.setFont(juce::Font(juce::FontOptions(9.5f).withStyle("Bold")));
            g.drawText("EFFECTS", eFr, juce::Justification::centredLeft);
            g.setColour(accentTeal().withAlpha(0.75f));
            g.fillRoundedRectangle(eFr.getX(), eFr.getBottom() - 2.5f, 22.0f, 1.5f, 0.7f);
        }

        // FX knob labels
        static const char* fxLbls[] = { "Delay", "Reverb" };
        for (int i = 0; i < 2; ++i)
        {
            auto lr = cL.fxKnobs[(size_t)i]
                          .translated(0, cL.fxKnobs[(size_t)i].getHeight() + 3)
                          .withHeight(13);
            g.setColour(juce::Colour(0xff5a7080));
            g.setFont(juce::Font(juce::FontOptions(9.5f)));
            g.drawText(fxLbls[i], lr, juce::Justification::centred);
        }
    }

    // Separator after middle section is painted (full width, not covered by sidebar)
    const float sepY = (float) lay.keyboardStrip.getY();
    g.setColour(juce::Colours::black);
    g.drawLine(0.f, sepY, (float) getWidth(), sepY, 2.0f);
    g.setColour(juce::Colour(0xff3a3a3a));
    g.drawLine(0.f, sepY + 1.f, (float) getWidth(), sepY + 1.f, 1.0f);

    // Bottom tray: left control panel (navy) + keyboard well (charcoal)
    {
        const auto fullStrip = lay.keyboardStrip;
        int pw = bottomStripControlPanelW(fullStrip.getWidth());
        const auto panelR = fullStrip.withWidth(pw);
        const auto keyR = fullStrip.withX(fullStrip.getX() + pw).withWidth(juce::jmax(0, fullStrip.getWidth() - pw));
        g.setColour(bottomPanelColour());
        g.fillRect(panelR);
        g.setColour(juce::Colour(0xff121212));
        g.fillRect(keyR);
        g.setColour(juce::Colour(0x48000000));
        g.drawLine((float) panelR.getRight(), (float) fullStrip.getY(), (float) panelR.getRight(), (float) fullStrip.getBottom(), 1.0f);
    }
    g.setColour(juce::Colours::black);
    g.drawRect(lay.keyboardStrip.toFloat().reduced(0.5f), 2.0f);
}

void SamplerAudioProcessorEditor::drawHeader(juce::Graphics& g, juce::Rectangle<int> area)
{
    g.setColour(juce::Colour(0xff181c23));
    g.fillRect(area);
    g.setColour(juce::Colour(0xff2a3040));
    g.drawLine((float) area.getX(), (float) area.getBottom(),
               (float) area.getRight(), (float) area.getBottom(), 1.0f);

    g.setColour(juce::Colour(0xff7a8c9e));
    g.setFont(12.0f);
    g.drawText("Turenst Sampler", area.reduced(12, 0), juce::Justification::centredLeft);
}

// =============================================================================
// Layout
// =============================================================================

void SamplerAudioProcessorEditor::resized()
{
    const auto lay = computePluginLayout(getLocalBounds());

    auto strip = lay.keyboardStrip;
    const int panelW = bottomStripControlPanelW(strip.getWidth());
    auto leftBar = strip.removeFromLeft(panelW).reduced(6, 4);

    const int sliW = 32;
    const int gapS = 6;
    {
        juce::Rectangle r = leftBar;
        if (r.getWidth() >= sliW)
        {
            auto vb = r.removeFromLeft(sliW);
            volumeSlider.setBounds(vb.reduced(0, 4));
        }
        if (r.getWidth() >= gapS) r.removeFromLeft(juce::jmin(gapS, r.getWidth()));
        if (r.getWidth() >= sliW)
        {
            auto pb = r.removeFromLeft(sliW);
            pitchSlider.setBounds(pb.reduced(0, 4));
        }
        // Reverb and Delay knobs moved to main controls area
        reverbLabel.setBounds(0, 0, 0, 0);
        delayLabel .setBounds(0, 0, 0, 0);
    }

    keyboardComponent.setBounds(strip);

    soundPackViewport.setBounds(lay.viewport);
    layoutSidebarContents();

    // Navigation bar + 3-panel controls layout
    {
        auto ctrlArea = lay.controls;

        // Nav bar
        {
            auto navBand = ctrlArea.removeFromTop(kNavBarH);
            const int navBarW = juce::jmin(520, navBand.getWidth() - 40);
            auto navBar  = navBand.withSizeKeepingCentre(navBarW, 38);
            const int arrW = 44;
            auto navInner = navBar.reduced(4, 0);
            prevSoundBtn.setBounds(navInner.removeFromLeft(arrW));
            nextSoundBtn.setBounds(navInner.removeFromRight(arrW));
            currentSoundLabel.setBounds(navInner);
        }

        // 3-panel layout below nav bar
        const auto cL = computeCtrlLayout(ctrlArea);

        // 6 main knobs in left panel
        envAttackKnob   .setBounds(cL.mainKnobs[0]);
        envDecayKnob    .setBounds(cL.mainKnobs[1]);
        envSustainKnob  .setBounds(cL.mainKnobs[2]);
        envReleaseKnob  .setBounds(cL.mainKnobs[3]);
        filterCutoffKnob.setBounds(cL.mainKnobs[4]);
        filterResKnob   .setBounds(cL.mainKnobs[5]);

        // FX knobs in effects panel
        delayKnob .setBounds(cL.fxKnobs[0]);
        reverbKnob.setBounds(cL.fxKnobs[1]);

        // Waveform visualiser
        waveformDisplay.setBounds(cL.waveformPanel.reduced(4));
    }

    reverbKnob.toFront(false);
    delayKnob.toFront(false);
    volumeSlider.toFront(false);
    pitchSlider.toFront(false);
    envAttackKnob .toFront(false);
    envDecayKnob  .toFront(false);
    envSustainKnob.toFront(false);
    envReleaseKnob.toFront(false);
    filterCutoffKnob.toFront(false);
    filterResKnob   .toFront(false);
    waveformDisplay.toFront(false);
    prevSoundBtn.toFront(false);
    nextSoundBtn.toFront(false);
    currentSoundLabel.toFront(false);
    keyboardComponent.toFront(false);
    soundPackViewport.toFront(false);
}

// =============================================================================
// Timer / interaction
// =============================================================================

void SamplerAudioProcessorEditor::timerCallback()
{
    const int procPack = audioProcessor.getCurrentSoundPack();
    if (procPack != currentPackIndex)
    {
        currentPackIndex = procPack;
        udExpanded      = (currentPackIndex >= 1 && currentPackIndex < 1 + SamplerAudioProcessor::numUdTypes);
        baglamaExpanded = (currentPackIndex >= 8 && currentPackIndex < 8 + SamplerAudioProcessor::numBaglamaTypes);
        rebuildPackList();
        keyboardComponent.setPlayableNotes(audioProcessor.getPlayableNotes());
        syncInstrumentCards();
        updateNavBar();
    }
}

void SamplerAudioProcessorEditor::mouseDown(const juce::MouseEvent& event)
{
    for (int i = 0; i < (int)soundPackButtons.size(); ++i)
    {
        if (event.eventComponent == soundPackButtons[(size_t)i].get())
        {
            selectSoundPack(buttonPackIndex[(size_t)i]);
            break;
        }
    }
}

void SamplerAudioProcessorEditor::selectSoundPack(int packIndex)
{
    if (packIndex == currentPackIndex) return;

    udExpanded = (packIndex >= 1 && packIndex < 1 + SamplerAudioProcessor::numUdTypes);
    baglamaExpanded = (packIndex >= 8 && packIndex < 8 + SamplerAudioProcessor::numBaglamaTypes);

    audioProcessor.requestSoundPack(packIndex);
    currentPackIndex = audioProcessor.getCurrentSoundPack();

    rebuildPackList();

    keyboardComponent.setPlayableNotes(audioProcessor.getPlayableNotes());
    syncInstrumentCards();
    updateNavBar();
}

void SamplerAudioProcessorEditor::selectPackFromCard(int packIndex)
{
    const bool isUd     = (packIndex >= 1 && packIndex < 1 + SamplerAudioProcessor::numUdTypes);
    const bool isBaglama = (packIndex >= 8 && packIndex < 8 + SamplerAudioProcessor::numBaglamaTypes);
    if (!isUd)      udExpanded = false;
    if (!isBaglama) baglamaExpanded = false;

    if (packIndex == currentPackIndex)
    {
        rebuildPackList();
        syncInstrumentCards();
        repaint();
        return;
    }

    audioProcessor.requestSoundPack(packIndex);
    currentPackIndex = audioProcessor.getCurrentSoundPack();

    rebuildPackList();
    keyboardComponent.setPlayableNotes(audioProcessor.getPlayableNotes());
    syncInstrumentCards();
    updateNavBar();
}

void SamplerAudioProcessorEditor::syncInstrumentCards()
{
    for (auto& c : instrumentCards)
        c->syncSelection(currentPackIndex);
}

void SamplerAudioProcessorEditor::updateNavBar()
{
    const bool multi = (getGroupFirst(currentPackIndex) != getGroupLast(currentPackIndex));
    currentSoundLabel.setText(getPackDisplayName(currentPackIndex), juce::dontSendNotification);
    prevSoundBtn.setEnabled(multi);
    nextSoundBtn.setEnabled(multi);
    prevSoundBtn.setAlpha(multi ? 1.0f : 0.35f);
    nextSoundBtn.setAlpha(multi ? 1.0f : 0.35f);
    repaint();
}
