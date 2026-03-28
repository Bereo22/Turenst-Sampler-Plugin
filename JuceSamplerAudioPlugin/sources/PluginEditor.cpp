#include "PluginEditor.h"

// =============================================================================
// NeumorphicLookAndFeel
// =============================================================================

void NeumorphicLookAndFeel::drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height,
                                              float sliderPos, float rotaryStartAngle, float rotaryEndAngle,
                                              juce::Slider&)
{
    auto bounds = juce::Rectangle<float>((float)x, (float)y, (float)width, (float)height).reduced(10.0f);
    auto radius = juce::jmin(bounds.getWidth(), bounds.getHeight()) / 2.0f;
    auto centreX = bounds.getCentreX();
    auto centreY = bounds.getCentreY();

    juce::Path knobPath;
    knobPath.addEllipse(centreX - radius, centreY - radius, radius * 2.0f, radius * 2.0f);
    juce::DropShadow(juce::Colour(0x44000000), 14, {4, 4}).drawForPath(g, knobPath);
    juce::DropShadow(juce::Colour(0x30ffffff), 10, {-3, -3}).drawForPath(g, knobPath);

    juce::ColourGradient bodyGrad(juce::Colour(0xfffcfcfc), centreX, centreY - radius,
                                   juce::Colour(0xffe2e2e2), centreX, centreY + radius, false);
    g.setGradientFill(bodyGrad);
    g.fillEllipse(centreX - radius, centreY - radius, radius * 2.0f, radius * 2.0f);

    g.setColour(juce::Colour(0xffcacaca));
    g.drawEllipse(centreX - radius, centreY - radius, radius * 2.0f, radius * 2.0f, 2.0f);

    int numTicks = 48;
    for (int i = 0; i <= numTicks; ++i)
    {
        float tickAngle = rotaryStartAngle + (float)i / (float)numTicks * (rotaryEndAngle - rotaryStartAngle);
        bool isMajor = (i % 6 == 0);
        float innerR = isMajor ? radius - 18.0f : radius - 12.0f;
        float outerR = radius - 5.0f;
        g.setColour(isMajor ? juce::Colour(0xff5aafaf) : juce::Colour(0xffb0b0b0));
        g.drawLine(centreX + innerR * std::sin(tickAngle), centreY - innerR * std::cos(tickAngle),
                   centreX + outerR * std::sin(tickAngle), centreY - outerR * std::cos(tickAngle),
                   isMajor ? 2.0f : 1.0f);
    }

    float innerRingR = radius * 0.72f;
    g.setColour(juce::Colour(0xffe0e0e0));
    g.drawEllipse(centreX - innerRingR, centreY - innerRingR, innerRingR * 2.0f, innerRingR * 2.0f, 1.5f);

    {
        juce::Path spiral;
        float spiralR = radius * 0.58f;
        for (int i = 0; i < 350; ++i)
        {
            float t = (float)i / 350.0f;
            float a = t * 3.5f * juce::MathConstants<float>::twoPi;
            float r = spiralR * (1.0f - t * 0.85f);
            float px = centreX + r * std::cos(a), py = centreY + r * std::sin(a);
            if (i == 0) spiral.startNewSubPath(px, py); else spiral.lineTo(px, py);
        }
        g.setColour(juce::Colour(0x1c5aafaf));
        g.strokePath(spiral, juce::PathStrokeType(2.5f));
    }

    float dotR = radius * 0.09f;
    g.setColour(juce::Colour(0xffffffff));
    g.fillEllipse(centreX - dotR, centreY - dotR, dotR * 2.0f, dotR * 2.0f);
    g.setColour(juce::Colour(0xffc0c0c0));
    g.drawEllipse(centreX - dotR, centreY - dotR, dotR * 2.0f, dotR * 2.0f, 1.0f);

    float angle = rotaryStartAngle + sliderPos * (rotaryEndAngle - rotaryStartAngle);
    float indR = radius * 0.62f, indSize = radius * 0.07f;
    g.setColour(juce::Colour(0xff5aafaf));
    g.fillEllipse(centreX + indR * std::sin(angle) - indSize,
                  centreY - indR * std::cos(angle) - indSize, indSize * 2.0f, indSize * 2.0f);
}

void NeumorphicLookAndFeel::drawLinearSlider(juce::Graphics& g, int x, int y, int width, int height,
                                              float sliderPos, float, float,
                                              const juce::Slider::SliderStyle style, juce::Slider& slider)
{
    if (style != juce::Slider::LinearVertical)
    { LookAndFeel_V4::drawLinearSlider(g, x, y, width, height, sliderPos, 0, 0, style, slider); return; }

    float trackW = 8.0f;
    float trackX = (float)x + (float)width * 0.5f - trackW * 0.5f;
    float trackY = (float)y, trackH = (float)height;

    g.setColour(juce::Colour(0xffbcbcbc));
    g.fillRoundedRectangle(trackX - 1, trackY - 1, trackW + 2, trackH + 2, trackW * 0.5f + 1);
    g.setColour(juce::Colour(0xffe5e5e5));
    g.fillRoundedRectangle(trackX, trackY, trackW, trackH, trackW * 0.5f);

    if (trackY + trackH > sliderPos)
    { g.setColour(juce::Colour(0x405aafaf));
      g.fillRoundedRectangle(trackX, sliderPos, trackW, trackY + trackH - sliderPos, trackW * 0.5f); }

    float thumbSz = 20.0f;
    float thumbX = (float)x + (float)width * 0.5f - thumbSz * 0.5f, thumbY = sliderPos - thumbSz * 0.5f;
    g.setColour(juce::Colour(0x30000000)); g.fillEllipse(thumbX + 2, thumbY + 2, thumbSz, thumbSz);
    g.setColour(juce::Colour(0xff5aafaf)); g.fillEllipse(thumbX, thumbY, thumbSz, thumbSz);
    g.setColour(juce::Colour(0x40ffffff)); g.fillEllipse(thumbX + 4, thumbY + 3, thumbSz * 0.55f, thumbSz * 0.35f);
}

// =============================================================================
// SoundPackButton
// =============================================================================

void SoundPackButton::paint(juce::Graphics& g)
{
    auto bounds = getLocalBounds().reduced(4).toFloat();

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

    g.setFont(subItem ? 12.0f : 14.0f);
    int leftPad = subItem ? 20 : 0;
    g.drawText(packName, getLocalBounds().withTrimmedLeft(leftPad), juce::Justification::centred);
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
    setSize(1000, 600);

    mainKnob.setLookAndFeel(&neumorphicLnF);
    leftSlider.setLookAndFeel(&neumorphicLnF);
    rightSlider.setLookAndFeel(&neumorphicLnF);
    volumeSlider.setLookAndFeel(&neumorphicLnF);
    pitchSlider.setLookAndFeel(&neumorphicLnF);

    mainKnob.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    mainKnob.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    addAndMakeVisible(mainKnob);

    leftSlider.setSliderStyle(juce::Slider::LinearVertical);
    leftSlider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    // Sound up-down (coarse transpose)
    leftSlider.setRange(-24.0, 24.0, 1.0);
    leftSlider.setValue(0.0);
    leftSlider.setDoubleClickReturnValue(true, 0.0);
    addAndMakeVisible(leftSlider);

    rightSlider.setSliderStyle(juce::Slider::LinearVertical);
    rightSlider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    // Delay mix
    rightSlider.setRange(0.0, 1.0, 0.01);
    rightSlider.setValue(0.0);
    addAndMakeVisible(rightSlider);

    // Keyboard-side volume slider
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
        audioProcessor.apvts, "reverbMix", mainKnob);
    delayAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        audioProcessor.apvts, "delayMix", rightSlider);
    transposeAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        audioProcessor.apvts, "transposeSemis", leftSlider);
    pitchAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        audioProcessor.apvts, "pitchBend", pitchSlider);

    keyboardComponent.setBlackNoteWidthProportion(0.65f);
    keyboardComponent.setColour(juce::MidiKeyboardComponent::whiteNoteColourId, juce::Colours::white);
    keyboardComponent.setColour(juce::MidiKeyboardComponent::blackNoteColourId, juce::Colour(0xff2a2a2a));
    keyboardComponent.setColour(juce::MidiKeyboardComponent::keySeparatorLineColourId, juce::Colour(0xffcccccc));
    keyboardComponent.setColour(juce::MidiKeyboardComponent::keyDownOverlayColourId, juce::Colour(0x605aafaf));
    keyboardComponent.setColour(juce::MidiKeyboardComponent::upDownButtonBackgroundColourId, juce::Colour(0xfff0f0f0));
    keyboardComponent.setColour(juce::MidiKeyboardComponent::upDownButtonArrowColourId, juce::Colour(0xff666666));
    keyboardComponent.setPlayableNotes(audioProcessor.getPlayableNotes());
    addAndMakeVisible(keyboardComponent);

    soundPackViewport.setViewedComponent(&soundPackContainer, false);
    soundPackViewport.setScrollBarsShown(true, false);
    addAndMakeVisible(soundPackViewport);

    currentPackIndex = audioProcessor.getCurrentSoundPack();
    udExpanded = (currentPackIndex >= 3 && currentPackIndex < 3 + SamplerAudioProcessor::numUdTypes);
    rebuildPackList();
    startTimerHz(15);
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

    addBtn("Oykum Sounds", 0, false);
    addBtn("Default Sounds", 1, false);
    addBtn("Kanun Sounds", 2, false);
    addBtn("Percussion Sounds", 9, false);

    // Ud parent — packIndex -1 means "toggle expand" (ASCII only — avoids broken glyphs in some hosts)
    addBtn(udExpanded ? "Ud Sounds  ^" : "Ud Sounds  v", -1, false);

    if (udExpanded)
    {
        for (int i = 0; i < SamplerAudioProcessor::numUdTypes; ++i)
            addBtn(SamplerAudioProcessor::getUdTypeName(i), 3 + i, true);
    }

    int yPos = 5;
    for (auto& btn : soundPackButtons)
    {
        int h = btn->isSubItem() ? 42 : 55;
        int leftPad = btn->isSubItem() ? 18 : 5;
        int w = btn->isSubItem() ? 177 : 195;
        btn->setBounds(leftPad, yPos, w, h);
        yPos += h + 5;
    }
    soundPackContainer.setSize(210, yPos + 5);
}

SamplerAudioProcessorEditor::~SamplerAudioProcessorEditor()
{
    stopTimer();
    mainKnob.setLookAndFeel(nullptr);
    leftSlider.setLookAndFeel(nullptr);
    rightSlider.setLookAndFeel(nullptr);
    volumeSlider.setLookAndFeel(nullptr);
    pitchSlider.setLookAndFeel(nullptr);
}

// =============================================================================
// Paint
// =============================================================================

void SamplerAudioProcessorEditor::paint(juce::Graphics& g)
{
    auto bounds = getLocalBounds();

    auto headerArea = bounds.removeFromTop(32);
    drawHeader(g, headerArea);

    int sidebarW = 230;
    auto sidebarArea = bounds.removeFromLeft(sidebarW);
    g.setColour(juce::Colour(0xff8ec8c6));
    g.fillRect(sidebarArea);

    auto titleArea = sidebarArea.removeFromTop(48);
    g.setColour(juce::Colour(0xff1a5050));
    g.setFont(juce::Font(juce::FontOptions(18.0f).withStyle("Bold")));
    g.drawText("My Packs", titleArea.reduced(16, 0), juce::Justification::centredLeft);

    g.setColour(juce::Colour(0xfff5f5f5));
    g.fillRect(bounds);

    auto mainArea = bounds.withTrimmedBottom(100);
    auto packTitleArea = mainArea.removeFromTop(55);
    g.setColour(juce::Colour(0xff2a8888));
    g.setFont(juce::Font(juce::FontOptions(28.0f).withStyle("Bold")));

    juce::String displayName;
    if (currentPackIndex >= 3 && currentPackIndex < 3 + SamplerAudioProcessor::numUdTypes)
        displayName = juce::String(SamplerAudioProcessor::getUdTypeName(currentPackIndex - 3)).toUpperCase();
    else if (currentPackIndex < (int)soundPackButtons.size())
    {
        for (size_t i = 0; i < buttonPackIndex.size(); ++i)
            if (buttonPackIndex[i] == currentPackIndex)
            { displayName = soundPackButtons[i]->getName().toUpperCase(); break; }
    }
    if (displayName.isEmpty()) displayName = "OYKUM SOUNDS";
    g.drawText(displayName, packTitleArea, juce::Justification::centred);
}

void SamplerAudioProcessorEditor::drawHeader(juce::Graphics& g, juce::Rectangle<int> area)
{
    g.setColour(juce::Colour(0xffececec)); g.fillRect(area);
    g.setColour(juce::Colour(0xffd0d0d0));
    g.drawLine((float)area.getX(), (float)area.getBottom(),
               (float)area.getRight(), (float)area.getBottom(), 1.0f);

    g.setColour(juce::Colour(0xff555555)); g.setFont(12.0f);
    g.drawText("Oykum Sampler", area.reduced(12, 0).removeFromLeft(130), juce::Justification::centredLeft);

    int voices = audioProcessor.getActiveVoiceCount();
    g.setColour(juce::Colour(0xff2a8888)); g.setFont(11.0f);
    juce::String stats;
    stats << "CPU --% | DISK --% | MEM -- MB | VOICES " << voices;
    g.drawText(stats, area.reduced(160, 0), juce::Justification::centred);

    g.setColour(juce::Colour(0xff555555)); g.setFont(12.0f);
    g.drawText("Presets  <  >", area.reduced(10, 0).removeFromRight(120), juce::Justification::centredRight);
}

// =============================================================================
// Layout
// =============================================================================

void SamplerAudioProcessorEditor::resized()
{
    auto bounds = getLocalBounds();
    bounds.removeFromTop(32);

    int sidebarW = 230;
    auto sidebarArea = bounds.removeFromLeft(sidebarW);
    sidebarArea.removeFromTop(48);
    soundPackViewport.setBounds(sidebarArea.reduced(12, 5));

    auto keyboardArea = bounds.removeFromBottom(100);

    auto volArea = keyboardArea.removeFromLeft(32);
    volumeSlider.setBounds(volArea.reduced(4, 8));

    auto pitchArea = keyboardArea.removeFromLeft(32);
    pitchSlider.setBounds(pitchArea.reduced(4, 8));

    keyboardComponent.setBounds(keyboardArea);

    auto mainArea = bounds;
    int sliderW = 35, sliderH = 210, knobSize = 230, gapSS = 22, gapSK = 38;
    int groupW = sliderW * 2 + gapSS + gapSK + knobSize;
    int groupH = juce::jmax(sliderH, knobSize);
    int startX = mainArea.getX() + (mainArea.getWidth() - groupW) / 2;
    int startY = mainArea.getY() + (mainArea.getHeight() - groupH) / 2 + 15;

    leftSlider.setBounds(startX, startY + (groupH - sliderH) / 2, sliderW, sliderH);
    rightSlider.setBounds(startX + sliderW + gapSS, startY + (groupH - sliderH) / 2, sliderW, sliderH);
    mainKnob.setBounds(startX + sliderW * 2 + gapSS + gapSK, startY + (groupH - knobSize) / 2, knobSize, knobSize);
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
        udExpanded = (currentPackIndex >= 3 && currentPackIndex < 3 + SamplerAudioProcessor::numUdTypes);
        rebuildPackList();
        keyboardComponent.setPlayableNotes(audioProcessor.getPlayableNotes());
        repaint();
    }
    repaint(0, 0, getWidth(), 32);
}

void SamplerAudioProcessorEditor::mouseDown(const juce::MouseEvent& event)
{
    for (int i = 0; i < (int)soundPackButtons.size(); ++i)
    {
        if (event.eventComponent == soundPackButtons[(size_t)i].get())
        {
            int idx = buttonPackIndex[(size_t)i];
            if (idx == -1)
            {
                udExpanded = !udExpanded;
                rebuildPackList();
            }
            else
            {
                selectSoundPack(idx);
            }
            break;
        }
    }
}

void SamplerAudioProcessorEditor::selectSoundPack(int packIndex)
{
    if (packIndex == currentPackIndex) return;

    audioProcessor.requestSoundPack(packIndex);
    currentPackIndex = audioProcessor.getCurrentSoundPack();

    for (size_t i = 0; i < soundPackButtons.size(); ++i)
        soundPackButtons[i]->setSelected(buttonPackIndex[i] == currentPackIndex);

    keyboardComponent.setPlayableNotes(audioProcessor.getPlayableNotes());
    repaint();
}
