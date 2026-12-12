#include "PluginProcessor.h"
#include "PluginEditor.h"

// Layout budget (window 760 x 500, padding 16 -> inner 728 x 468):
//  Vertical: title 30 + gap 6 + selector 28 + gap 10 + row1 (VCO/SLF)
//  150 + gap 8 + row2 (NOISE/ENVELOPE) 170 + gap 8 + output strip 54
//  = 464 <= 468. Version label sits in the output strip's right end.
//  Title row: title 360 + gap 8 + "One-Shot" label 70 + lamp 18 + gap 8
//  + Trigger 90 + gap 8 + PANIC 90 = 652 <= 728.
//  Selector row: Preset label 50 + menu button 250 + gap 10 + A 26 + gap 4
//  + copy 28 + gap 4 + B 26 (=88) + gap 10 + Drone 110 + gap 10
//  + Velocity toggle 150 = 678 <= 728.
//  Rows are two cells of 360 with an 8 px gap: 360 + 8 + 360 = 728.
//  VCO cell (150): header 18 + Pitch row 26 + Control row 26 + knob row
//  86 (label 16 + slider 70, textbox inside) = 156 -> knobs are 80 high
//  (label 16 + slider 64) giving 18+26+26+80 = 150 exactly.
//  SLF cell (150): header 18 + knob row 80 + info label 20 + Mod
//  Wheel row 24 (label 80 + combo 200) = 142 <= 150 (v1.1.0).
//  NOISE cell (170): header 18 + knob row 80 + info label 20 = 118 <= 170.
//  ENVELOPE cell (170): header 18 + Mixer row 24 + Env row 24 + knob row
//  80 (3 knobs x 120) = 146 <= 170.
//  Output strip (54): "Master" label 60 + slider (with 80 px textbox)
//  480 + version label 120 at the right = 660 <= 728.
ReviChip77AudioProcessorEditor::ReviChip77AudioProcessorEditor (ReviChip77AudioProcessor& p)
    : AudioProcessorEditor (&p), audioProcessor (p)
{
    auto& apvts = audioProcessor.getValueTreeState();

    titleLabel.setText ("ReviChip 77", juce::dontSendNotification);
    titleLabel.setFont (juce::FontOptions (20.0f, juce::Font::bold));
    titleLabel.setColour (juce::Label::textColourId, juce::Colours::whitesmoke);
    addAndMakeVisible (titleLabel);

    lampLabel.setText ("One-Shot", juce::dontSendNotification);
    lampLabel.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
    lampLabel.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (lampLabel);
    addAndMakeVisible (lamp);

    for (auto* b : { &triggerButton, &panicButton })
    {
        b->setColour (juce::TextButton::buttonColourId, juce::Colour (0xff3a3a40));
        b->setColour (juce::TextButton::textColourOffId, juce::Colours::lightgrey);
        addAndMakeVisible (*b);
    }
    triggerButton.onClick = [this] { audioProcessor.requestTrigger(); };
    panicButton.onClick = [this] { audioProcessor.requestPanic(); };

    presetLabel.setText ("Preset", juce::dontSendNotification);
    presetLabel.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
    presetLabel.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (presetLabel);
    addAndMakeVisible (presetBox);
    rebuildPresetMenu();
    // Plain-button trigger: onClick -> openPresetMenu(), no latched
    // ComboBox popup state, so the menu opens on every click.
    presetBox.onClick = [this] { openPresetMenu(); };

    for (auto* b : { &abButtonA, &abButtonB })
    {
        b->setClickingTogglesState (false);
        b->setColour (juce::TextButton::buttonColourId, juce::Colour (0xff3a3a40));
        b->setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff4da3ff));
        b->setColour (juce::TextButton::textColourOffId, juce::Colours::lightgrey);
        b->setColour (juce::TextButton::textColourOnId, juce::Colours::white);
        addAndMakeVisible (*b);
    }
    abButtonA.onClick = [this] { audioProcessor.setActiveABSlot (0); updateABButtons(); };
    abButtonB.onClick = [this] { audioProcessor.setActiveABSlot (1); updateABButtons(); };
    abCopyButton.setButtonText (">");
    abCopyButton.setTitle ("Copy A to B");
    abCopyButton.setTooltip ("Copy A to B");
    abCopyButton.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff3a3a40));
    abCopyButton.setColour (juce::TextButton::textColourOffId, juce::Colours::lightgrey);
    abCopyButton.onClick = [this] { audioProcessor.copyABSlotAToB(); updateABButtons(); };
    addAndMakeVisible (abCopyButton);
    updateABButtons();

    droneToggle.setColour (juce::ToggleButton::textColourId, juce::Colours::whitesmoke);
    droneToggle.setColour (juce::ToggleButton::tickColourId, juce::Colour (0xff4da3ff));
    addAndMakeVisible (droneToggle);
    velocityToggle.setColour (juce::ToggleButton::textColourId, juce::Colours::whitesmoke);
    velocityToggle.setColour (juce::ToggleButton::tickColourId, juce::Colour (0xff4da3ff));
    addAndMakeVisible (velocityToggle);
    droneAtt = std::make_unique<ButtonAttachment> (apvts, ReviChip77AudioProcessor::droneParameterID, droneToggle);
    velocityAtt = std::make_unique<ButtonAttachment> (apvts, ReviChip77AudioProcessor::velocityParameterID, velocityToggle);

    static const char* sectionNames[6] = { "VCO", "SLF", "NOISE", "ENVELOPE", "", "" };
    for (int i = 0; i < 4; ++i)
    {
        sectionLabels[i].setText (sectionNames[i], juce::dontSendNotification);
        sectionLabels[i].setFont (juce::FontOptions (13.0f, juce::Font::bold));
        sectionLabels[i].setColour (juce::Label::textColourId, juce::Colour (0xff4da3ff));
        addAndMakeVisible (sectionLabels[i]);
    }

    // VCO segmented selectors
    pitchSourceLabel.setText ("Pitch", juce::dontSendNotification);
    vcoControlLabel.setText ("Control", juce::dontSendNotification);
    for (auto* l : { &pitchSourceLabel, &vcoControlLabel, &mixerLabel, &envLabel, &masterLabel, &modWheelLabel })
    {
        l->setColour (juce::Label::textColourId, juce::Colours::lightgrey);
        l->setJustificationType (juce::Justification::centredRight);
        addAndMakeVisible (*l);
    }
    {
        static const char* pitchNames[2] = { "MIDI", "Free" };
        setupSegmented (pitchButtons, 2, pitchNames, 2001);
        for (int i = 0; i < 2; ++i)
            pitchButtons[i].onClick = [this, i] { setChoiceParam (ReviChip77AudioProcessor::pitchSourceParameterID, i); };
        static const char* controlNames[2] = { "External", "SLF" };
        setupSegmented (controlButtons, 2, controlNames, 2002);
        for (int i = 0; i < 2; ++i)
            controlButtons[i].onClick = [this, i] { setChoiceParam (ReviChip77AudioProcessor::vcoControlParameterID, i); };
    }

    setupRotarySlider (freqSlider.slider, freqSlider.label, "Freq");
    setupRotarySlider (dutySlider.slider, dutySlider.label, "Duty");
    setupRotarySlider (slfRateSlider.slider, slfRateSlider.label, "Rate");
    setupRotarySlider (slfDepthSlider.slider, slfDepthSlider.label, "Depth");
    setupRotarySlider (noiseClockSlider.slider, noiseClockSlider.label, "Clock");
    setupRotarySlider (noiseFilterSlider.slider, noiseFilterSlider.label, "Filter");
    setupRotarySlider (attackSlider.slider, attackSlider.label, "Attack");
    setupRotarySlider (decaySlider.slider, decaySlider.label, "Decay");
    setupRotarySlider (oneShotSlider.slider, oneShotSlider.label, "One-Shot");

    freqAtt = std::make_unique<SliderAttachment> (apvts, ReviChip77AudioProcessor::freeFreqParameterID, freqSlider.slider);
    dutyAtt = std::make_unique<SliderAttachment> (apvts, ReviChip77AudioProcessor::dutyParameterID, dutySlider.slider);
    slfRateAtt = std::make_unique<SliderAttachment> (apvts, ReviChip77AudioProcessor::slfRateParameterID, slfRateSlider.slider);
    slfDepthAtt = std::make_unique<SliderAttachment> (apvts, ReviChip77AudioProcessor::slfDepthParameterID, slfDepthSlider.slider);
    noiseClockAtt = std::make_unique<SliderAttachment> (apvts, ReviChip77AudioProcessor::noiseClockParameterID, noiseClockSlider.slider);
    noiseFilterAtt = std::make_unique<SliderAttachment> (apvts, ReviChip77AudioProcessor::noiseFilterParameterID, noiseFilterSlider.slider);
    attackAtt = std::make_unique<SliderAttachment> (apvts, ReviChip77AudioProcessor::attackParameterID, attackSlider.slider);
    decayAtt = std::make_unique<SliderAttachment> (apvts, ReviChip77AudioProcessor::decayParameterID, decaySlider.slider);
    oneShotAtt = std::make_unique<SliderAttachment> (apvts, ReviChip77AudioProcessor::oneShotParameterID, oneShotSlider.slider);

    infoLabels[0].setText ("Square to mixer, triangle to VCO", juce::dontSendNotification);
    infoLabels[1].setText ("Shift-register noise, one-pole filter", juce::dontSendNotification);
    for (auto& l : infoLabels)
    {
        l.setFont (juce::FontOptions (11.0f));
        l.setColour (juce::Label::textColourId, juce::Colours::grey);
        addAndMakeVisible (l);
    }

    mixerLabel.setText ("Mixer", juce::dontSendNotification);
    envLabel.setText ("Env", juce::dontSendNotification);
    mixerBox.addItemList (rch7::mixerNames(), 1);
    envBox.addItemList (rch7::envelopeNames(), 1);
    addAndMakeVisible (mixerBox);
    addAndMakeVisible (envBox);
    mixerAtt = std::make_unique<ComboBoxAttachment> (apvts, ReviChip77AudioProcessor::mixerParameterID, mixerBox);
    envAtt = std::make_unique<ComboBoxAttachment> (apvts, ReviChip77AudioProcessor::envSelectParameterID, envBox);

    // Mod wheel destination (v1.1.0), in the SLF cell's spare space.
    modWheelLabel.setText ("Mod Wheel", juce::dontSendNotification);
    modWheelBox.addItemList (rch7::modWheelDestinationNames(), 1);
    addAndMakeVisible (modWheelBox);
    modWheelAtt = std::make_unique<ComboBoxAttachment> (apvts, ReviChip77AudioProcessor::modWheelDestParameterID, modWheelBox);

    masterLabel.setText ("Master", juce::dontSendNotification);
    masterSlider.setSliderStyle (juce::Slider::LinearHorizontal);
    masterSlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 80, 20);
    masterSlider.setColour (juce::Slider::trackColourId, juce::Colour (0xff4da3ff));
    masterSlider.setColour (juce::Slider::textBoxTextColourId, juce::Colours::lightgrey);
    addAndMakeVisible (masterSlider);
    masterAtt = std::make_unique<SliderAttachment> (apvts, ReviChip77AudioProcessor::masterParameterID, masterSlider);

    versionLabel.setText ("v" + juce::String (ProjectInfo::versionString), juce::dontSendNotification);
    versionLabel.setFont (juce::FontOptions (11.0f));
    versionLabel.setJustificationType (juce::Justification::bottomRight);
    versionLabel.setColour (juce::Label::textColourId, juce::Colours::grey);
    addAndMakeVisible (versionLabel);

    setSize (760, 500);
    startTimerHz (15);
}

ReviChip77AudioProcessorEditor::~ReviChip77AudioProcessorEditor() { stopTimer(); }

void ReviChip77AudioProcessorEditor::setupRotarySlider (juce::Slider& slider, juce::Label& label, const juce::String& name)
{
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 90, 16);
    slider.setColour (juce::Slider::rotarySliderFillColourId, juce::Colour (0xff4da3ff));
    slider.setColour (juce::Slider::rotarySliderOutlineColourId, juce::Colour (0xff3a3a3a));
    slider.setColour (juce::Slider::thumbColourId, juce::Colours::whitesmoke);
    slider.setColour (juce::Slider::textBoxTextColourId, juce::Colours::lightgrey);
    addAndMakeVisible (slider);
    label.setText (name, juce::dontSendNotification);
    label.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
    label.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (label);
}

void ReviChip77AudioProcessorEditor::setupSegmented (juce::TextButton* buttons, int count, const char* const* names, int radioGroup)
{
    for (int i = 0; i < count; ++i)
    {
        buttons[i].setButtonText (names[i]);
        buttons[i].setClickingTogglesState (true);
        buttons[i].setRadioGroupId (radioGroup);
        buttons[i].setColour (juce::TextButton::buttonColourId, juce::Colour (0xff3a3a40));
        buttons[i].setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff4da3ff));
        buttons[i].setColour (juce::TextButton::textColourOffId, juce::Colours::lightgrey);
        buttons[i].setColour (juce::TextButton::textColourOnId, juce::Colours::white);
        addAndMakeVisible (buttons[i]);
    }
    updateSegmentedButtons();
}

void ReviChip77AudioProcessorEditor::setChoiceParam (const char* parameterID, int index)
{
    if (auto* param = audioProcessor.getValueTreeState().getParameter (parameterID))
    {
        param->beginChangeGesture();
        param->setValueNotifyingHost (param->convertTo0to1 ((float) index));
        param->endChangeGesture();
    }
}

int ReviChip77AudioProcessorEditor::getChoiceParam (const char* parameterID)
{
    return (int) audioProcessor.getValueTreeState().getRawParameterValue (parameterID)->load();
}

void ReviChip77AudioProcessorEditor::updateSegmentedButtons()
{
    const int pitch = getChoiceParam (ReviChip77AudioProcessor::pitchSourceParameterID);
    for (int i = 0; i < 2; ++i)
        if (pitchButtons[i].getToggleState() != (i == pitch))
            pitchButtons[i].setToggleState (i == pitch, juce::dontSendNotification);
    const int ctrl = getChoiceParam (ReviChip77AudioProcessor::vcoControlParameterID);
    for (int i = 0; i < 2; ++i)
        if (controlButtons[i].getToggleState() != (i == ctrl))
            controlButtons[i].setToggleState (i == ctrl, juce::dontSendNotification);
}

void ReviChip77AudioProcessorEditor::timerCallback()
{
    updateSegmentedButtons();
    updateABButtons();
    // The processor owns the shown user-preset name (program
    // changes update it on the message thread, v1.1.0); poll it so
    // the preset button follows MIDI preset changes too.
    if (currentUserPresetName != audioProcessor.getCurrentUserPresetName())
    {
        currentUserPresetName = audioProcessor.getCurrentUserPresetName();
        if (currentUserPresetName.isNotEmpty()
            && ! userPresetNames.contains (currentUserPresetName))
            userPresetNames = audioProcessor.getUserPresetNames();
    }
    refreshPresetSelectionDisplay();
    lamp.setVisible (true);
    // Lamp: bright orange while a one-shot is running, dark otherwise.
    // (Painted as a plain filled component via its background colour in paint().)
    lampActive = audioProcessor.isOneShotActive();
    repaint (lamp.getBounds());
}

void ReviChip77AudioProcessorEditor::updateABButtons()
{
    const bool aActive = audioProcessor.getActiveABSlot() == 0;
    if (abButtonA.getToggleState() != aActive) abButtonA.setToggleState (aActive, juce::dontSendNotification);
    if (abButtonB.getToggleState() == aActive) abButtonB.setToggleState (! aActive, juce::dontSendNotification);
}

namespace
{
constexpr int userPresetIdBase = 1000;
constexpr int saveActionId = 9001;
constexpr int deleteActionId = 9002;
} // namespace

void ReviChip77AudioProcessorEditor::openPresetMenu()
{
    // The editor's own preset menu, current item ticked. PopupMenu
    // reports every chosen id (including the current preset) and 0
    // on dismiss, so re-selecting applies and cancelling changes
    // nothing. Reached from a plain button with no ComboBox
    // menuActive latch in between, so it runs on every click.
    currentUserPresetName = audioProcessor.getCurrentUserPresetName();
    userPresetNames = audioProcessor.getUserPresetNames();
    juce::PopupMenu menu;
    const int currentId = currentPresetMenuId();
    const auto& factory = ReviChip77AudioProcessor::factoryPresetNames();
    for (int i = 0; i < factory.size(); ++i)
        menu.addItem (i + 1, factory[i], true, currentId == i + 1);
    if (! userPresetNames.isEmpty())
    {
        menu.addSeparator();
        menu.addSectionHeader ("User Presets");
        for (int i = 0; i < userPresetNames.size(); ++i)
            menu.addItem (userPresetIdBase + i, "User: " + userPresetNames[i], true,
                          currentId == userPresetIdBase + i);
    }
    menu.addSeparator();
    menu.addItem (saveActionId, "Save Current as User Preset...");
    menu.addItem (deleteActionId, "Delete User Preset...");
    ++presetMenuOpenCount;
    juce::Component::SafePointer<ReviChip77AudioProcessorEditor> safeThis (this);
    auto callback = [safeThis] (int result)
    {
        if (auto* self = safeThis.getComponent())
            self->handlePresetMenuResult (result);
    };
    if (presetMenuPresenter != nullptr)
        presetMenuPresenter (menu, callback);   // test hook only
    else
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&presetBox), callback);
}

void ReviChip77AudioProcessorEditor::handlePresetMenuResult (int result)
{
    if (result == 0) return;   // dismissed: change nothing
    displayedPresetId = result;
    applyPresetMenuChoice (result);
    refreshPresetSelectionDisplay();
}

int ReviChip77AudioProcessorEditor::currentPresetMenuId()
{
    const auto& factory = ReviChip77AudioProcessor::factoryPresetNames();
    if (currentUserPresetName.isNotEmpty())
    {
        const int idx = userPresetNames.indexOf (currentUserPresetName);
        if (idx >= 0) return userPresetIdBase + idx;
        currentUserPresetName.clear();
        audioProcessor.clearCurrentUserPresetName();
    }
    const int fi = (int) audioProcessor.getValueTreeState()
                       .getRawParameterValue (ReviChip77AudioProcessor::presetParameterID)->load();
    return juce::jlimit (0, factory.size() - 1, fi) + 1;
}

void ReviChip77AudioProcessorEditor::rebuildPresetMenu()
{
    // Menu items live only in openPresetMenu()'s PopupMenu (the
    // trigger button holds no item list); refresh names + display.
    userPresetNames = audioProcessor.getUserPresetNames();
    refreshPresetSelectionDisplay();
}

void ReviChip77AudioProcessorEditor::refreshPresetSelectionDisplay()
{
    displayedPresetId = currentPresetMenuId();
    const auto& factory = ReviChip77AudioProcessor::factoryPresetNames();
    juce::String text;
    if (displayedPresetId >= userPresetIdBase
        && displayedPresetId < userPresetIdBase + userPresetNames.size())
        text = "User: " + userPresetNames[displayedPresetId - userPresetIdBase];
    else if (displayedPresetId >= 1 && displayedPresetId <= factory.size())
        text = factory[displayedPresetId - 1];
    presetBox.setDisplayedText (text);
}

void ReviChip77AudioProcessorEditor::applyPresetMenuChoice (int id)
{
    const auto& factory = ReviChip77AudioProcessor::factoryPresetNames();
    if (id >= 1 && id <= factory.size())
    {
        currentUserPresetName.clear();
        audioProcessor.clearCurrentUserPresetName();
        setChoiceParam (ReviChip77AudioProcessor::presetParameterID, id - 1);
        // If this preset was already current, setting the parameter
        // changed nothing; requestPresetReapply makes the apply poll
        // re-apply it. If it did change, the request is harmless and
        // the preset is still applied exactly once.
        audioProcessor.requestPresetReapply (id - 1);
        return;
    }
    if (id >= userPresetIdBase && id < userPresetIdBase + userPresetNames.size())
    {
        const auto name = userPresetNames[id - userPresetIdBase];
        if (audioProcessor.loadUserPreset (name))
            currentUserPresetName = audioProcessor.getCurrentUserPresetName();
        refreshPresetSelectionDisplay();
        return;
    }
    if (id == saveActionId) { saveUserPresetFlow(); return; }
    if (id == deleteActionId) { deleteUserPresetFlow(); return; }
}

void ReviChip77AudioProcessorEditor::saveUserPresetFlow()
{
    auto* window = new juce::AlertWindow ("Save User Preset", "Enter a name for the current settings:", juce::AlertWindow::NoIcon);
    window->addTextEditor ("name", currentUserPresetName);
    window->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
    window->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    window->enterModalState (true, juce::ModalCallbackFunction::create ([this, window] (int result)
    {
        if (result != 1) { refreshPresetSelectionDisplay(); return; }
        const auto name = rch7::sanitiseUserPresetName (window->getTextEditorContents ("name"));
        if (name.isEmpty()) { refreshPresetSelectionDisplay(); return; }
        auto doSave = [this, name] { if (audioProcessor.saveUserPreset (name)) currentUserPresetName = audioProcessor.getCurrentUserPresetName(); rebuildPresetMenu(); };
        if (audioProcessor.userPresetExists (name) && name != currentUserPresetName)
            juce::AlertWindow::showOkCancelBox (juce::AlertWindow::QuestionIcon, "Overwrite User Preset?",
                "A user preset named \"" + name + "\" already exists. Overwrite it?", "Overwrite", "Cancel", nullptr,
                juce::ModalCallbackFunction::create ([this, doSave] (int c) { if (c == 1) doSave(); else refreshPresetSelectionDisplay(); }));
        else doSave();
    }), true);
}

void ReviChip77AudioProcessorEditor::deleteUserPresetFlow()
{
    if (userPresetNames.isEmpty())
    {
        juce::AlertWindow::showMessageBoxAsync (juce::AlertWindow::InfoIcon, "Delete User Preset", "There are no user presets to delete.");
        refreshPresetSelectionDisplay();
        return;
    }
    auto* window = new juce::AlertWindow ("Delete User Preset", "Choose the user preset to delete:", juce::AlertWindow::NoIcon);
    window->addComboBox ("presetList", userPresetNames);
    if (currentUserPresetName.isNotEmpty())
        if (auto* box = window->getComboBoxComponent ("presetList"))
            box->setSelectedItemIndex (userPresetNames.indexOf (currentUserPresetName), juce::dontSendNotification);
    window->addButton ("Delete", 1, juce::KeyPress (juce::KeyPress::returnKey));
    window->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    window->enterModalState (true, juce::ModalCallbackFunction::create ([this, window] (int result)
    {
        if (result != 1) { refreshPresetSelectionDisplay(); return; }
        juce::String name;
        if (auto* box = window->getComboBoxComponent ("presetList"))
        {
            const int idx = box->getSelectedItemIndex();
            if (idx >= 0 && idx < userPresetNames.size()) name = userPresetNames[idx];
        }
        if (name.isEmpty()) { refreshPresetSelectionDisplay(); return; }
        juce::AlertWindow::showOkCancelBox (juce::AlertWindow::WarningIcon, "Delete User Preset?",
            "Delete the user preset \"" + name + "\"? This cannot be undone.", "Delete", "Cancel", nullptr,
            juce::ModalCallbackFunction::create ([this, name] (int c)
            {
                if (c == 1)
                {
                    audioProcessor.deleteUserPreset (name);
                    currentUserPresetName = audioProcessor.getCurrentUserPresetName();
                }
                rebuildPresetMenu();
            }));
    }), true);
}

void ReviChip77AudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff202024));
    // One-shot lamp (drawn here so its state colour is always current).
    auto lampBounds = lamp.getBounds();
    g.setColour (lampActive ? juce::Colour (0xffffb74d) : juce::Colour (0xff3a3a40));
    g.fillEllipse (lampBounds.toFloat().reduced (2.0f));
}

void ReviChip77AudioProcessorEditor::resized()
{
    auto area = getLocalBounds().reduced (16); // 728 x 468

    // Title row (30)
    auto titleRow = area.removeFromTop (30);
    panicButton.setBounds (titleRow.removeFromRight (90)); titleRow.removeFromRight (8);
    triggerButton.setBounds (titleRow.removeFromRight (90)); titleRow.removeFromRight (8);
    lamp.setBounds (titleRow.removeFromRight (18).withSizeKeepingCentre (18, 18));
    lampLabel.setBounds (titleRow.removeFromRight (70));
    titleLabel.setBounds (titleRow.removeFromLeft (360));
    area.removeFromTop (6);

    // Selector row (28)
    auto selectorRow = area.removeFromTop (28);
    velocityToggle.setBounds (selectorRow.removeFromRight (150)); selectorRow.removeFromRight (10);
    droneToggle.setBounds (selectorRow.removeFromRight (110)); selectorRow.removeFromRight (10);
    abButtonB.setBounds (selectorRow.removeFromRight (26)); selectorRow.removeFromRight (4);
    abCopyButton.setBounds (selectorRow.removeFromRight (28)); selectorRow.removeFromRight (4);
    abButtonA.setBounds (selectorRow.removeFromRight (26)); selectorRow.removeFromRight (10);
    presetLabel.setBounds (selectorRow.removeFromLeft (50));
    presetBox.setBounds (selectorRow.removeFromLeft (250));
    area.removeFromTop (10);

    // Row 1 (150): VCO | SLF
    auto row1 = area.removeFromTop (150);
    auto vcoCell = row1.removeFromLeft (360);
    row1.removeFromLeft (8);
    auto slfCell = row1;
    {
        sectionLabels[0].setBounds (vcoCell.removeFromTop (18));
        auto pitchRow = vcoCell.removeFromTop (26);
        pitchButtons[1].setBounds (pitchRow.removeFromRight (80));
        pitchButtons[0].setBounds (pitchRow.removeFromRight (80));
        pitchSourceLabel.setBounds (pitchRow.removeFromLeft (70));
        auto ctrlRow = vcoCell.removeFromTop (26);
        controlButtons[1].setBounds (ctrlRow.removeFromRight (80));
        controlButtons[0].setBounds (ctrlRow.removeFromRight (80));
        vcoControlLabel.setBounds (ctrlRow.removeFromLeft (70));
        auto knobRow = vcoCell; // 80 high
        auto c1 = knobRow.removeFromLeft (180);
        freqSlider.label.setBounds (c1.removeFromTop (16));
        freqSlider.slider.setBounds (c1.removeFromTop (64));
        auto c2 = knobRow;
        dutySlider.label.setBounds (c2.removeFromTop (16));
        dutySlider.slider.setBounds (c2.removeFromTop (64));
    }
    {
        sectionLabels[1].setBounds (slfCell.removeFromTop (18));
        auto knobRow = slfCell.removeFromTop (80);
        auto c1 = knobRow.removeFromLeft (180);
        slfRateSlider.label.setBounds (c1.removeFromTop (16));
        slfRateSlider.slider.setBounds (c1.removeFromTop (64));
        auto c2 = knobRow;
        slfDepthSlider.label.setBounds (c2.removeFromTop (16));
        slfDepthSlider.slider.setBounds (c2.removeFromTop (64));
        infoLabels[0].setBounds (slfCell.removeFromTop (20));
        auto wheelRow = slfCell.removeFromTop (24);
        modWheelLabel.setBounds (wheelRow.removeFromLeft (80));
        modWheelBox.setBounds (wheelRow.removeFromLeft (200));
    }
    area.removeFromTop (8);

    // Row 2 (170): NOISE | ENVELOPE
    auto row2 = area.removeFromTop (170);
    auto noiseCell = row2.removeFromLeft (360);
    row2.removeFromLeft (8);
    auto envCell = row2;
    {
        sectionLabels[2].setBounds (noiseCell.removeFromTop (18));
        auto knobRow = noiseCell.removeFromTop (80);
        auto c1 = knobRow.removeFromLeft (180);
        noiseClockSlider.label.setBounds (c1.removeFromTop (16));
        noiseClockSlider.slider.setBounds (c1.removeFromTop (64));
        auto c2 = knobRow;
        noiseFilterSlider.label.setBounds (c2.removeFromTop (16));
        noiseFilterSlider.slider.setBounds (c2.removeFromTop (64));
        infoLabels[1].setBounds (noiseCell.removeFromTop (20));
    }
    {
        sectionLabels[3].setBounds (envCell.removeFromTop (18));
        auto mixerRow = envCell.removeFromTop (24);
        mixerLabel.setBounds (mixerRow.removeFromLeft (60));
        mixerBox.setBounds (mixerRow.removeFromLeft (280));
        auto envRow = envCell.removeFromTop (24);
        envLabel.setBounds (envRow.removeFromLeft (60));
        envBox.setBounds (envRow.removeFromLeft (280));
        auto knobRow = envCell; // 80 high, 3 knobs x 120
        SliderWithLabel* knobs[3] = { &attackSlider, &decaySlider, &oneShotSlider };
        for (auto* k : knobs)
        {
            auto c = knobRow.removeFromLeft (120);
            k->label.setBounds (c.removeFromTop (16));
            k->slider.setBounds (c.removeFromTop (64));
        }
    }
    area.removeFromTop (8);

    // Output strip (54)
    auto outRow = area.removeFromTop (54);
    versionLabel.setBounds (outRow.removeFromRight (120).removeFromBottom (16));
    masterLabel.setBounds (outRow.removeFromLeft (60));
    masterSlider.setBounds (outRow.removeFromLeft (480).withSizeKeepingCentre (480, 30));
}
